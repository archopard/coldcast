//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#include <string.h>
#include <sys/stat.h>

#include <cmath>
#include <cstring>
#include <iostream>
#include <algorithm>

#include "library.hpp"
#include "util.hpp"

int check_if_bad(std::filesystem::path path, std::vector<std::string> accepted_extensions) {
	if (accepted_extensions.empty())
		return 0;
	std::string ext = path.extension();
	for (auto s : accepted_extensions)
		if (s == ext)
			return 0;
	return 1;
}

void Library::_ProcessFile(const std::filesystem::directory_entry &entry, bool dont_exclude, bool ignore_bad_extensions, bool force_refresh) {
	if (!entry.is_regular_file())
		return;

	std::filesystem::path path = entry.path();
	std::filesystem::path real_path;
	try {
		real_path = std::filesystem::canonical(path);
	} catch (const std::exception &err) {
		std::cerr << "[warn] Failed to resolve song path " << path << ":" << err.what() << std::endl;
		return;
	}
	if (!dont_exclude) {
		std::string real_path_str = real_path.string();
		if (std::any_of(
			_excluded_paths.cbegin(),
			_excluded_paths.cend(),
			[&real_path_str](std::string excl) {
				return (excl.back() == '/') ? (real_path_str.find(excl) == 0) : (real_path_str == excl);
			}
		))
			return;
	}
	if (ignore_bad_extensions && check_if_bad(real_path, _accepted_extensions))
		return;

	// file_time_type is inconsistent with c++17 and i don't wanna require
	// c++20 when clocks were stabilized so good old rock stable libc is used here
	double modified = get_last_modified_via_libc(real_path);

	Song song(
		real_path,
		_db,
		_song_existence_check,
		force_refresh ? -2.0 : modified,
		_artist_splitters
	);
	if (!song.is_loaded())
		return;
	song.CommitToDB(_db, modified, _song_insertion);
	if (!song.energeticScore()) {
		if (_treat_null_energy_as_0)
			song.set_energeticScore(0.0);
		else if (_only_energy_configured_songs)
			return;
	}

	auto known_index = _known_song_paths.find(real_path);
	if (known_index == _known_song_paths.end()) {
		_known_song_paths[real_path] = _songs.size();
		_songs.push_back(song);
	} else {
		_songs[known_index->second] = song;
	}
}

void Library::RefreshPath(std::string path, bool ignore_bad_extensions, bool force_refresh) {
	const std::filesystem::path libpath{path};
	if (!libpath.is_absolute()) {
		std::cerr << "[warn] Ignoring non-absolute path: " << path << std::endl;
		return;
	}
	if (std::filesystem::is_regular_file(libpath)) {
		std::error_code ec;
		const std::filesystem::directory_entry fakeent(libpath, ec);
		if (ec)
			return;
		_ProcessFile(fakeent, true, ignore_bad_extensions, force_refresh);
	} else {
		for (auto const &entry : std::filesystem::recursive_directory_iterator{libpath}) {
			_ProcessFile(entry, false, ignore_bad_extensions, force_refresh);
		}
	}
}

void Library::AddDirectory(std::string path, bool ignore_bad_extensions, bool force_refresh) {
	_paths.push_back(path);
	RefreshPath(path, ignore_bad_extensions, force_refresh);
}
void Library::AddDirectories(std::vector<std::string> paths, bool ignore_bad_extensions, bool force_refresh) {
	for (auto s : paths)
		AddDirectory(s, ignore_bad_extensions, force_refresh);
}

void Library::Refresh(bool force_refresh) {
	for (auto path : _paths)
		RefreshPath(path, true, force_refresh);
}

bool is_this_repeating(std::deque<long> &last_played, std::deque<long> &upcoming, long picked, long unsigned int prevent_repeating_for) {
	bool repeat_detect_for_upcoming = std::any_of(
		upcoming.crbegin(),
		upcoming.size() > prevent_repeating_for
			? (upcoming.crbegin() + prevent_repeating_for)
			: upcoming.crend(),
		[&picked](int n) { return n == picked; }
	);
	if (repeat_detect_for_upcoming || prevent_repeating_for <= upcoming.size())
		return repeat_detect_for_upcoming;
	prevent_repeating_for -= upcoming.size();
	return std::any_of(
		last_played.cbegin(),
		last_played.size() > prevent_repeating_for
			? (last_played.cbegin() + prevent_repeating_for)
			: last_played.cend(),
		[&picked](int n) { return n == picked; }
	);
}

void Library::PreflightChecks() {
	std::cout << "Running preflight checks, please wait..." << std::endl;

	int sqret = sqlite3_reset(_song_existence_check);
	if (sqret != SQLITE_OK)
		std::cerr << "Failed to finalize database changes! Database might stay locked." << std::endl;
	sqret = sqlite3_reset(_song_insertion);
	if (sqret != SQLITE_OK)
		std::cerr << "Failed to finalize database changes! Database might stay locked." << std::endl;

	double lowest_selection_score = 0.0;
	for (auto &s : _songs) {
		double curr_score = s.selectionScore();
		if (curr_score < lowest_selection_score)
			lowest_selection_score = curr_score;
	}
	if (lowest_selection_score < 0.0) {
		lowest_selection_score *= -1.0;
		std::cout << "[warn] Normalizing song weights by adding " << lowest_selection_score << " to all weights. Please edit your configured song selection scores to avoid negative values." << std::endl;
		for (auto &s : _songs) {
			double target = s.selectionScore() + lowest_selection_score;
			s.set_selectionScore(target);
		}
	}

	// check if unrepeat values can be respected
	// and cache sum of song weights
	_total_weight_sum = 0.0;
	bool warned_unrepeat_disrespect = false;
	for (long unsigned int n = 0; n < _songs.size(); n++) {
		Song &lhs = _songs[n];
		_total_weight_sum += lhs.selectionScore();
		_precompiled_weight_values[n] = 0.0;

		std::optional<double> lhs_energetic_score = lhs.energeticScore();
		if (!lhs_energetic_score && _treat_null_energy_as_0)
			lhs_energetic_score = std::optional{0.0};
		long reachable = 0;
		for (long unsigned int x = 0; x < _songs.size(); x++) {
			if (x == n)
				continue;
			Song &rhs = _songs[x];
			std::optional<double> rhs_energetic_score = rhs.energeticScore();
			if (!rhs_energetic_score && _treat_null_energy_as_0)
				rhs_energetic_score = std::optional{0.0};
			if (lhs_energetic_score && rhs_energetic_score) {
				double delta = std::abs(*lhs.energeticScore() - *rhs.energeticScore());
				if (delta < _max_energy_delta) {
					_precompiled_weight_values[n] += rhs.selectionScore();
					reachable++;
				}
			} else if (lhs_energetic_score && !rhs_energetic_score && !_only_energy_configured_songs) {
				_precompiled_weight_values[n] += rhs.selectionScore();
				reachable++;
			} else if (!lhs_energetic_score) {
				_precompiled_weight_values[n] += rhs.selectionScore();
				reachable++;
			}
		}
		if (_prevent_repeating_for < 1)
			_precompiled_unrepeat_values[n] = -1;
		else if (_prevent_repeating_for < reachable)
			_precompiled_unrepeat_values[n] = _prevent_repeating_for;
		else {
			if (!warned_unrepeat_disrespect) {
				std::cerr << "[warn] Will not be able to truly respect configured unrepeat values: Reachable songs from some tracks is fewer." << std::endl;
				warned_unrepeat_disrespect = true;
			}
			if (_prevent_repeating_for > 12 && (_prevent_repeating_for - 10) < reachable)
				_precompiled_unrepeat_values[n] = _prevent_repeating_for - 12;
			else if (reachable > 8)
				_precompiled_unrepeat_values[n] = reachable - 5;
			else if (reachable > 1)
				_precompiled_unrepeat_values[n] = 1;
			else
				_precompiled_unrepeat_values[n] = -1;
		}
	}

	_preflight_checklist_checked = true;
}

void Library::PrepareUpcomingTracks(long number, bool wipe_queue) {
	if (wipe_queue)
		_upcoming_songs.clear();
	for (long _ = 0; _ < number; _++)
		_upcoming_songs.push_back(GetNextSongIndex(true, false));
}

long Library::DropUpcomingTrack(long index) {
	if (index < 0 || (unsigned long)index >= _upcoming_songs.size())
		return -1;
	long song = _upcoming_songs[index];
	_upcoming_songs.erase(_upcoming_songs.begin() + index);
	return song;
}

long Library::_PickWeightedSongFromList(std::vector<long> *from_list, long last_played) {
	double weight_sum = from_list ? _precompiled_weight_values[last_played] : _total_weight_sum;
	long unsigned max = from_list ? from_list->size() : _songs.size();

	std::uniform_real_distribution<double> weightPoint(0, weight_sum);
	std::uniform_int_distribution<long> songselector(0, max - 1);
	std::vector<long> _looked_at_songs;

	if (weight_sum > 0.0) {
		double pickedPoint = weight_sum;
		while (pickedPoint == weight_sum)
			pickedPoint = weightPoint(_randeng);
		while (_looked_at_songs.size() != max) {
			long i = songselector(_randeng);
			if (std::find(_looked_at_songs.begin(), _looked_at_songs.end(), i) != _looked_at_songs.end())
				continue;
			_looked_at_songs.push_back(i);
			long n = from_list ? (*from_list)[i] : i;
			Song &song = _songs[n];
			if (pickedPoint < song.selectionScore())
				return n;
			pickedPoint -= song.selectionScore();
		}

		std::cerr << "[err] Random selection failed! Ignoring weights..." << std::endl;
	}

	long picked = songselector(_randeng);
	if (from_list)
		picked = (*from_list)[picked];
	return picked;
}

void Library::ManualRecordNextSong(long index) {
	_last_played.push_front(index);
}

long Library::GetNextSongIndex(bool ignore_upcoming, bool record_as_played) {
	if (_songs.size() < 1)
		return -1;

	if (!ignore_upcoming && !_upcoming_songs.empty()) {
		if (_upcoming_songs.size() < 51)
			PrepareUpcomingTracks(100);
		long picked = _upcoming_songs.front();
		_upcoming_songs.pop_front();
		if (record_as_played)
			_last_played.push_front(picked);
		return picked;
	}

	if (!_preflight_checklist_checked)
		PreflightChecks();

	if (_last_played.empty() && _upcoming_songs.empty()) {
		long picked = _PickWeightedSongFromList(nullptr, -1);
		if (record_as_played)
			_last_played.push_front(picked);
		return picked;
	}

	long last_picked = _upcoming_songs.empty() ? _last_played.front() : _upcoming_songs.back();
	Song &last_played = _songs[last_picked];
	long no_repeating_for = _precompiled_unrepeat_values[last_picked];
	std::optional<double> last_energetic_score = last_played.energeticScore();
	if (!last_energetic_score && _treat_null_energy_as_0)
		last_energetic_score = std::optional{0.0};

	std::vector<long> possible_songs;

	for (long unsigned int n = 0; n < _songs.size(); n++) {
		Song &song = _songs[n];
		std::optional<double> curr_energetic_score = song.energeticScore();
		if (!curr_energetic_score && _treat_null_energy_as_0)
			curr_energetic_score = std::optional{0.0};
		if (last_energetic_score && curr_energetic_score) {
			double delta = std::abs(*last_energetic_score - *curr_energetic_score);
			if (delta < _max_energy_delta)
				possible_songs.push_back(n);
		} else if (last_energetic_score && !curr_energetic_score && !_only_energy_configured_songs) {
			possible_songs.push_back(n);
		} else if (!last_energetic_score)
			possible_songs.push_back(n);
	}


	long unsigned int possible_length = possible_songs.size();

	while (true) {
		long picked = _PickWeightedSongFromList(&possible_songs, last_picked);
		if (no_repeating_for == -1 || (possible_length <= (long unsigned int)no_repeating_for)) {
			if (record_as_played)
				_last_played.push_front(picked);
			return picked;
		}

		if (is_this_repeating(_last_played, _upcoming_songs, picked, no_repeating_for))
			continue;

		if (record_as_played)
			_last_played.push_front(picked);
		return picked;
	}
}

Library::Library(
	sqlite3 *db,
	long prevent_repeating_for,
	bool only_energy_configured_songs,
	bool treat_null_energy_as_0,
	double max_energy_delta,
	std::vector<std::string> excluded_paths,
	std::vector<std::string> accepted_extensions,
	std::string artist_splitters
) :
	_db(db),
	_empty_song(Song()),
	_max_energy_delta(max_energy_delta),
	_artist_splitters(artist_splitters),
	_accepted_extensions(accepted_extensions),
	_preflight_checklist_checked(false),
	_only_energy_configured_songs(only_energy_configured_songs),
	_treat_null_energy_as_0(treat_null_energy_as_0),
	_prevent_repeating_for(prevent_repeating_for > 0 ? prevent_repeating_for : -1),
	_song_insertion(prepare_song_insertion(db, true)),
	_song_existence_check(prepare_song_existence_check(db, true))
{
	for (auto s : excluded_paths) {
		std::filesystem::path canonpath = std::filesystem::canonical(std::filesystem::path{s});
		if (std::filesystem::is_directory(canonpath))
			canonpath /= "";
		std::string finalpath = canonpath;
		_excluded_paths.push_back(finalpath);
	}
	std::random_device dev;
	_randeng = std::mt19937(dev());
}
Library::~Library() {
	std::cerr << "Destroying library..." << std::endl;
	if (_song_insertion)
		sqlite3_finalize(_song_insertion);
	if (_song_existence_check)
		sqlite3_finalize(_song_existence_check);
	_song_insertion = NULL;
	_song_existence_check = NULL;
}

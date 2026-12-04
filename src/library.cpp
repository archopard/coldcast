#include <string.h>
#include <sys/stat.h>

#include <cmath>
#include <cstring>
#include <iostream>
#include <algorithm>

#include "library.hpp"
#include "util.hpp"

int check_if_bad(std::filesystem::path path) {
	std::string ext = path.extension();
	// FIXME this list should be configurable
	for (auto s : {".flac", ".ogg", ".opus", ".mp3", ".m4a", ".wav", ".wv", ".aac", ".mp2", ".aiff", ".alac"})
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
	for (auto excl : _excluded_paths) {
		if (!dont_exclude && real_path.string().find(excl) == 0)
			return;
	}
	if (ignore_bad_extensions && check_if_bad(real_path))
		return;

	// file_time_type is inconsistent with c++17 and i don't wanna require
	// c++20 when clocks were stabilized so good old rock stable libc is used here
	struct stat sb;
	double modified = 0.0;
	if (stat(real_path.c_str(), &sb) != 0) {
		perror("[warn] Failed to resolve song modification date (using UNIX epoch)");
	} else {
		modified = (double)sb.st_mtim.tv_sec + ((double)sb.st_mtim.tv_nsec / 1000000000.0);
	}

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

bool is_this_repeating(std::deque<long> &last_played, long picked, long unsigned int prevent_repeating_for) {
	return std::any_of(
		last_played.cbegin(),
		last_played.size() > prevent_repeating_for
			? (last_played.cbegin() + prevent_repeating_for)
			: last_played.cend(),
		[&picked](int n) { return n == picked; }
	);
}

#define MAX_ENERGY_DELTA 0.2

void Library::PreflightChecks() {
	std::cout << "Running preflight checks, please wait..." << std::endl;
}

long Library::GetRandomSongIndex() {
	if (_songs.size() < 1)
		return -1;

	std::vector<long> possible_songs;

	long last_picked = _last_played.empty() ? -1 : _last_played[0];
	Song &last_played = last_picked == -1 ? _empty_song : _songs[last_picked];
	double last_energetic_score = last_played.energeticScore() ? *last_played.energeticScore() : _last_known_energetic_score;

	for (long unsigned int n = 0; n < _songs.size(); n++) {
		if (!_only_energy_configured_songs || _last_played.empty()) {
			possible_songs.push_back(n);
			continue;
		}
		Song &song = _songs[n];
		double energeticScore;
		if (song.energeticScore())
			energeticScore = *song.energeticScore();
		else if (_treat_null_energy_as_0)
			energeticScore = 0.0;
		else
			continue;
		double delta = std::abs(energeticScore - last_energetic_score);
		if (delta > MAX_ENERGY_DELTA)
			continue;
		possible_songs.push_back(n);
	}

	long unsigned int possible_length = possible_songs.size();
	if (_prevent_repeating_for > 0 && possible_length <= (long unsigned int)_prevent_repeating_for) {
		if (!_unrepeat_underrun_reported) {
			//  FIXME
			std::cerr << "[warn] Refusing to honor prevent_repeating_for config: Possible track list has fewer tracks." << std::endl;
			_prevent_repeating_for = (possible_length > 8) ? (possible_length - 6) : -1;
			if (possible_length > 8)
				std::cerr << "[warn] Setting the parameter to " << _prevent_repeating_for << " instead to prevent repeating to an extent." << std::endl;
		}
		_unrepeat_underrun_reported = true;
	}

	std::uniform_int_distribution<std::mt19937::result_type> songselector(0, possible_length - 1);
	while (true) {
		long picked = possible_songs[songselector(_randeng)];
		if (_prevent_repeating_for == -1 || _last_played.empty() || (possible_length <= (long unsigned int)_prevent_repeating_for)) {
			_last_played.push_front(picked);
			return picked;
		}

		if (is_this_repeating(_last_played, picked, _prevent_repeating_for))
			continue;

		_last_played.push_front(picked);
		return picked;
	}
}

Library::Library(
	sqlite3 *db,
	long prevent_repeating_for,
	bool only_energy_configured_songs,
	bool treat_null_energy_as_0,
	std::vector<std::string> excluded_paths,
	std::string artist_splitters
) :
	_db(db),
	_empty_song(Song()),
	_last_known_energetic_score(0.0),
	_unrepeat_underrun_reported(false),
	_artist_splitters(artist_splitters),
	_only_energy_configured_songs(only_energy_configured_songs),
	_treat_null_energy_as_0(treat_null_energy_as_0),
	_prevent_repeating_for(prevent_repeating_for > 0 ? prevent_repeating_for : -1),
	_song_insertion(prepare_song_insertion(db, true)),
	_song_existence_check(prepare_song_existence_check(db, true))
{
	for (auto s : excluded_paths) {
		std::string finalpath = std::filesystem::canonical(std::filesystem::path{s}) / "";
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

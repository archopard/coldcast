#include <string.h>
#include <sys/stat.h>

#include <cstring>
#include <iostream>
#include <algorithm>
#include <filesystem>
#include <taglib/fileref.h>
#include <nlohmann/json.hpp>

#include "song.hpp"

std::vector<std::string> split_by_char(std::string str, std::string delims) {
	if (delims == "") {
		return { str };
	}

	std::vector out = { std::string() };
	bool no_white = false;
	for (auto chr : str) {
		if (delims.find(chr) != std::string::npos) {
			std::string last = out.back();
			while (!last.empty() && std::isspace(last.back())) {
				last.erase(last.end() - 1);
			}
			if (!last.empty()) {
				out.back() = last;
				out.push_back(std::string());
			}
			no_white = true;
			continue;
		}
		if (std::isspace(chr) && no_white)
			continue;
		no_white = false;
		out.back() += chr;
	}
	return out;
}

std::string emptyelse(std::string str, std::string fallback) {
	if (str.empty())
		return fallback;
	return str;
}

sqlite3_stmt *prepare_song_insertion(sqlite3 *db, bool will_be_persistent) {
	sqlite3_stmt *stmt = NULL;
	int sqret = sqlite3_prepare_v3(
		db,
		"INSERT INTO song "
		" (path, title, artists, album, track, year, duration, bitrate, sampleRate, channels, lastModify, origArtists, commaSepArtists) "
		"VALUES "
		" (?,    ?,     ?,       ?,     ?,     ?,    ?,        ?,       ?,          ?,        ?,          ?,            ?) "
		"ON CONFLICT(path) DO UPDATE SET "
		" title     =excluded.title     , "
		" artists   =excluded.artists   , "
		" origArtists=excluded.origArtists, "
		" commaSepArtists=excluded.commaSepArtists, "
		" album     =excluded.album     , "
		" track     =excluded.track     , "
		" year      =excluded.year      , "
		" duration  =excluded.duration  , "
		" bitrate   =excluded.bitrate   , "
		" sampleRate=excluded.sampleRate, "
		" channels  =excluded.channels  , "
		" lastModify=excluded.lastModify  "
		"RETURNING "
		" mainStart, realStart, mainEnd, realEnd",
		-1,
		will_be_persistent ? SQLITE_PREPARE_PERSISTENT : 0,
		&stmt,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw sqlite3_errmsg(db);
	return stmt;
}

sqlite3_stmt *prepare_song_existence_check(sqlite3 *db, bool will_be_persistent) {
	sqlite3_stmt *stmt = NULL;
	int sqret = sqlite3_prepare_v3(
		db,
		"SELECT "
		" duration, bitrate, sampleRate, channels,"
		" title, artists, album, track, year, "
		" mainStart, realStart, mainEnd, realEnd, "
		" origArtists, commaSepArtists "
		"FROM song "
		"WHERE "
		" path = ? AND lastModify = ?",
		-1,
		will_be_persistent ? SQLITE_PREPARE_PERSISTENT : 0,
		&stmt,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw sqlite3_errmsg(db);
	return stmt;
}

void Song::LoadDetails() {
	_is_loaded = false;
	_fromDB = false;

	TagLib::FileRef fileref(_path.c_str());
	TagLib::AudioProperties* audioprops = fileref.audioProperties();
	if (audioprops == nullptr) {
		std::cerr << "[warn] Failed to load song file: " << _path << std::endl;
		return;
	}

	_duration = (float)audioprops->lengthInMilliseconds() / 1000.0;
	_bitrate = audioprops->bitrate();
	_sampleRate = audioprops->sampleRate();
	_channels = audioprops->channels();
	if (_channels < 1 || _sampleRate < 1 || _duration < 0.01f) {
		std::cerr << "[warn] Refusing to load song with unknown channels, sample rate or duration: " << _path << std::endl;
		return;
	}

	TagLib::Tag* tag = fileref.tag();

	_origArtists = emptyelse(tag->artist().to8Bit(true), "[no artist]");
	_artists = split_by_char(_origArtists, _artist_splitters);
	for (auto s : _artists)
		_commaSepArtists += s + ", ";
	_commaSepArtists.erase(_commaSepArtists.end() - 2, _commaSepArtists.end());
	_title = emptyelse(tag->title().to8Bit(true), "[no title]");
	_album = emptyelse(tag->album().to8Bit(true), "[no album]");

	_track = tag->track();
	_year = tag->year();

	_is_loaded = true;
}

#define TEXTBIND(idx, str) \
	if (sqlite3_bind_text(stmt, idx, str.c_str(), -1, NULL) != SQLITE_OK) \
		throw sqlite3_errmsg(db)
#define INTBIND(idx, num) \
	if (sqlite3_bind_int(stmt, idx, num) != SQLITE_OK) \
		throw sqlite3_errmsg(db)

void Song::LoadDetailsFromDB(
	sqlite3 *db,
	sqlite3_stmt *song_existence_check,
	double modify_check
) {
	_is_loaded = false;
	_fromDB = false;

	int is_cached = !!song_existence_check;
	sqlite3_stmt *stmt = is_cached ? song_existence_check : prepare_song_existence_check(db, false);
	int sqret = 0;
	if (sqlite3_reset(stmt) != SQLITE_OK)
		throw sqlite3_errmsg(db);

	TEXTBIND(1, _path);
	if (sqlite3_bind_double(stmt, 2, modify_check) != SQLITE_OK)
		throw sqlite3_errmsg(db);
	sqret = sqlite3_step(stmt);

	if (sqret == SQLITE_ROW) {
		_duration = sqlite3_column_double(stmt, 0);
		_bitrate = sqlite3_column_int(stmt, 1);
		_sampleRate = sqlite3_column_int(stmt, 2);
		_channels = sqlite3_column_int(stmt, 3);
		_title = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4)));
		nlohmann::json artists = nlohmann::json::parse(
			std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5)))
		);
		_artists = artists;
		// artists
		_album = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6)));
		_track = sqlite3_column_int(stmt, 7);
		_year = sqlite3_column_int(stmt, 8);
		_mainStart = sqlite3_column_double(stmt, 9);
		_realStart = sqlite3_column_double(stmt, 10);
		_mainEnd = sqlite3_column_double(stmt, 11);
		_realEnd = sqlite3_column_double(stmt, 12);
		_origArtists = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 13)));
		_commaSepArtists = std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 14)));
		_is_loaded = _fromDB = true;
	} else if (sqret == SQLITE_DONE) {
		if (!is_cached)
			sqlite3_finalize(stmt);
		return LoadDetails();
	} else
		throw sqlite3_errmsg(db);

	if (!is_cached)
		sqlite3_finalize(stmt);
}

Song::Song(const char *path, std::string artist_splitters) :
	_artist_splitters(artist_splitters),
	_path(std::string(path)),
	_fromDB(false),
	_is_loaded(false)
{
	LoadDetails();
}

Song::Song(const std::string path, std::string artist_splitters) :
	_artist_splitters(artist_splitters),
	_path(path),
	_fromDB(false),
	_is_loaded(false)
{
	LoadDetails();
}

Song::Song(
	const char *path,
	sqlite3 *db,
	sqlite3_stmt *song_existence_check,
	double cached_modify,
	std::string artist_splitters
) :
	_artist_splitters(artist_splitters),
	_path(std::string(path)),
	_fromDB(false),
	_is_loaded(false)
{
	LoadDetailsFromDB(db, song_existence_check, cached_modify);
}

Song::Song(
	const std::string path,
	sqlite3 *db,
	sqlite3_stmt *song_existence_check,
	double cached_modify,
	std::string artist_splitters
) :
	_artist_splitters(artist_splitters),
	_path(path),
	_fromDB(false),
	_is_loaded(false)
{
	LoadDetailsFromDB(db, song_existence_check, cached_modify);
}

void Song::Load(const char *path) {
	_path = std::string(path);
	LoadDetails();
}

void Song::Load(const std::string path) {
	_path = path;
	LoadDetails();
}

void Song::CommitToDB(sqlite3 *db, double lastModify, sqlite3_stmt *song_insertion) {
	if (_fromDB)
		return;

	int is_cached = !!song_insertion;
	sqlite3_stmt *stmt = is_cached ? song_insertion : prepare_song_insertion(db, false);
	int sqret = 0;
	if (sqlite3_reset(stmt) != SQLITE_OK)
		throw sqlite3_errmsg(db);

	TEXTBIND(1, _path);
	TEXTBIND(2, _title);
	nlohmann::json artist_json = _artists;
	std::string artist_str = artist_json.dump();
	TEXTBIND(3, artist_str);
	TEXTBIND(4, _album);
	INTBIND(5, _track);
	INTBIND(6, _year);
	if (sqlite3_bind_double(stmt, 7, _duration) != SQLITE_OK)
		throw sqlite3_errmsg(db);
	INTBIND(8, _bitrate);
	INTBIND(9, _sampleRate);
	INTBIND(10, _channels);
	if (sqlite3_bind_double(stmt, 11, lastModify) != SQLITE_OK)
		throw sqlite3_errmsg(db);
	TEXTBIND(12, _origArtists);
	TEXTBIND(13, _commaSepArtists);

	sqret = sqlite3_step(stmt);
	if (sqret == SQLITE_ROW) {
		_mainStart = sqlite3_column_double(stmt, 0);
		_realStart = sqlite3_column_double(stmt, 1);
		_mainEnd = sqlite3_column_double(stmt, 2);
		_realEnd = sqlite3_column_double(stmt, 3);
	}
	if (sqlite3_step(stmt) != SQLITE_DONE)
		throw sqlite3_errmsg(db);

	if (!is_cached)
		sqlite3_finalize(stmt);
}

SndfileHandle Song::Open() {
	return SndfileHandle(_path);
}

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

long Library::GetRandomSongIndex() {
	if (_songs.size() < 1)
		return -1;
	std::uniform_int_distribution<std::mt19937::result_type> songselector(0, _songs.size() - 1);
	while (true) {
		long picked = songselector(_randeng);
		if (_prevent_repating_for == -1 || _last_played.empty()) {
			_last_played.push_front(picked);
			return picked;
		}
		if (_songs.size() <= _prevent_repating_for) {
			if (!_unrepeat_underrun_reported)
				std::cerr << "[warn] Refusing to honor prevent_repating_for config: Song library has fewer tracks." << std::endl;
			_unrepeat_underrun_reported = true;
			_last_played.push_front(picked);
			return picked;
		}

		if (std::any_of(
			_last_played.cbegin(),
			_last_played.size() > _prevent_repating_for
				? (_last_played.cbegin() + _prevent_repating_for)
				: _last_played.cend(),
			[&picked](int n) { return n == picked; }
		))
			continue;

		_last_played.push_front(picked);
		return picked;
	}
}

Library::Library(
	sqlite3 *db,
	long prevent_repating_for,
	std::vector<std::string> excluded_paths,
	std::string artist_splitters
) :
	_db(db),
	_unrepeat_underrun_reported(false),
	_artist_splitters(artist_splitters),
	_prevent_repating_for(prevent_repating_for > 0 ? prevent_repating_for : -1),
	_song_insertion(prepare_song_insertion(db, true)),
	_song_existence_check(prepare_song_existence_check(db, true))
{
	for (auto s : excluded_paths) {
		std::string finalpath = std::filesystem::canonical(std::filesystem::path{s});
		_excluded_paths.push_back(finalpath + "/");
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

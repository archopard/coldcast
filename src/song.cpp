#include <cstring>
#include <iostream>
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

void Song::LoadDetails(std::string artist_splitters) {
	_is_loaded = false;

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

	_artists = split_by_char(emptyelse(tag->artist().to8Bit(true), "[no artist]"), artist_splitters);
	_title = emptyelse(tag->title().to8Bit(true), "[no title]");
	_album = emptyelse(tag->album().to8Bit(true), "[no album]");

	_track = tag->track();
	_year = tag->year();

	_is_loaded = true;
}

void Song::LoadDetailsFromDB(
	std::string artist_splitters,
	sqlite3 *db,
	std::filesystem::file_time_type modify_check
) {
	_is_loaded = false;

	sqlite3_stmt *stmt = NULL;
	int sqret = sqlite3_prepare_v3(
		db,
		"SELECT rowid FROM song WHERE path = ? AND last_modify = ?",
		-1,
		0,
		&stmt,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw sqlite3_errmsg(db);

	if (sqlite3_finalize(stmt) != SQLITE_OK)
		throw sqlite3_errmsg(db);
}

Song::Song(const char *path, std::string artist_splitters) :
	_path(std::string(path)),
	_is_loaded(false)
{
	LoadDetails(artist_splitters);
}

Song::Song(const std::string path, std::string artist_splitters) :
	_path(path),
	_is_loaded(false)
{
	LoadDetails(artist_splitters);
}

void Song::Load(const char *path, std::string artist_splitters) {
	_path = std::string(path);
	LoadDetails(artist_splitters);
}

void Song::Load(const std::string path, std::string artist_splitters) {
	_path = path;
	LoadDetails(artist_splitters);
}

void Song::CommitToDB(sqlite3 *db) {
	sqlite3_stmt *stmt = NULL;
	int sqret = sqlite3_prepare_v3(
		db,
		"INSERT INTO song "
		" (path, title, artists, album, track, year, duration, bitrate, sampleRate, channels) "
		"VALUES "
		" (?,    ?,     ?,       ?,     ?,     ?,    ?,        ?,       ?,          ?) "
		"ON CONFLICT(path) DO UPDATE SET "
		" title     =excluded.title     , "
		" artists   =excluded.artists   , "
		" album     =excluded.album     , "
		" track     =excluded.track     , "
		" year      =excluded.year      , "
		" duration  =excluded.duration  , "
		" bitrate   =excluded.bitrate   , "
		" sampleRate=excluded.sampleRate, "
		" channels  =excluded.channels "
		"RETURNING "
		" mainStart, realStart, mainEnd, realEnd",
		-1,
		0,
		&stmt,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw sqlite3_errmsg(db);

#define TEXTBIND(idx, str) \
	if (sqlite3_bind_text(stmt, idx, str.c_str(), -1, NULL) != SQLITE_OK) \
		throw sqlite3_errmsg(db)
#define INTBIND(idx, num) \
	if (sqlite3_bind_int(stmt, idx, num) != SQLITE_OK) \
		throw sqlite3_errmsg(db)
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

	sqret = sqlite3_step(stmt);
	if (sqret == SQLITE_ROW) {
		_mainStart = sqlite3_column_double(stmt, 1);
		_realStart = sqlite3_column_double(stmt, 1);
		_mainEnd = sqlite3_column_double(stmt, 1);
		_realEnd = sqlite3_column_double(stmt, 1);
	}
	if (sqlite3_step(stmt) != SQLITE_DONE)
		throw sqlite3_errmsg(db);

	if (sqlite3_finalize(stmt) != SQLITE_OK)
		throw sqlite3_errmsg(db);
}

SndfileHandle Song::Open() {
	return SndfileHandle(_path);
}

void Library::RefreshPath(std::string path) {
	const std::filesystem::path libpath{path};
	if (!libpath.is_absolute()) {
		std::cerr << "[warn] Ignoring non-absolute path: " << path << std::endl;
		return;
	}
	for (auto const &entry : std::filesystem::recursive_directory_iterator{libpath}) {
		if (!entry.is_regular_file())
			continue;

		std::filesystem::path path = entry.path();
		std::filesystem::path real_path;
		try {
			real_path = std::filesystem::canonical(path);
		} catch (const std::exception &err) {
			std::cerr << "[warn] Failed to resolve song path " << path << ":" << err.what() << std::endl;
			continue;
		}
		Song song(real_path, _artist_splitters);
		if (!song.is_loaded())
			continue;
		song.CommitToDB(_db);

		auto known_index = _known_song_paths.find(real_path);
		if (known_index == _known_song_paths.end()) {
			_known_song_paths[real_path] = _songs.size();
			_songs.push_back(song);
		} else {
			_songs[known_index->second] = song;
		}
	}
}

void Library::AddDirectory(std::string path) {
	_paths.push_back(path);
	RefreshPath(path);
}

void Library::Refresh() {
	for (auto path : _paths)
		RefreshPath(path);
}

long Library::GetRandomSongIndex() {
	if (_songs.size() < 1)
		return -1;
	std::uniform_int_distribution<std::mt19937::result_type> songselector(0, _songs.size() - 1);
	return songselector(_randeng);
}

Library::Library() :
	_db(nullptr),
	_artist_splitters(",;&/")
{
	std::random_device dev;
	_randeng = std::mt19937(dev());
}
Library::Library(sqlite3 *db) :
	_db(db),
	_artist_splitters(",;&/")
{
	std::random_device dev;
	_randeng = std::mt19937(dev());
}
Library::Library(std::vector<std::string> paths, sqlite3 *db, std::string artist_splitters) :
	_db(db),
	_artist_splitters(artist_splitters)
{
	std::random_device dev;
	_randeng = std::mt19937(dev());
	for (auto path : paths)
		AddDirectory(path);
}

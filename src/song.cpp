//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#include <iostream>
#include <filesystem>
#include <taglib/fileref.h>
#include <nlohmann/json.hpp>
#include <taglib/tpropertymap.h>

#include "song.hpp"
#include "util.hpp"

void Song::LoadDetails() {
	_is_loaded = false;
	_fromDB = false;

	TagLib::FileRef fileref(_path.c_str());
	if (fileref.isNull()) {
		std::cerr << "[warn] Failed to load song file: " << _path << std::endl;
		return;
	}
	TagLib::AudioProperties* audioprops = fileref.audioProperties();
	if (audioprops == nullptr) {
		std::cerr << "[warn] Failed to load song file: " << _path << std::endl;
		return;
	}

	_duration = (double)audioprops->lengthInMilliseconds() / 1000.0;
	_bitrate = audioprops->bitrate();
	_sampleRate = audioprops->sampleRate();
	_channels = audioprops->channels();
	if (_channels < 1 || _sampleRate < 1 || _duration < 0.01) {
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

#define TAGPUSH(chk, vec) if (tag->first == chk) { vec.push_back((*value).to8Bit(true)); continue; }
#define TAGCHECK(chk, val) \
	if (tag->first == chk) { \
		if (!val.empty()) { \
			throw "Tag " #chk " appears multiple times!"; \
		} \
		val = (*value).to8Bit(true); \
	}
	TagLib::PropertyMap tags = fileref.properties();
	if(!tags.isEmpty()) {
		for (auto tag = tags.cbegin(); tag != tags.cend(); ++tag) {
			auto values = tag->second;
			for (auto value = values.begin(); value != values.end(); ++value) {
				TAGPUSH("MUSICBRAINZ_ALBUMARTISTID", _mbAlbumArtists);
				TAGCHECK("MUSICBRAINZ_ALBUMID", _mbAlbum);
				TAGPUSH("MUSICBRAINZ_ARTISTID", _mbArtists);
				TAGCHECK("MUSICBRAINZ_RELEASEGROUPID", _mbReleaseGroup);
				TAGCHECK("MUSICBRAINZ_RELEASETRACKID", _mbReleaseInnerTrack);
				TAGCHECK("MUSICBRAINZ_TRACKID", _mbRecording);
				TAGCHECK("MUSICBRAINZ_WORKID", _mbWork);
				if (tag->first == "DATE")
					_date = (*value).to8Bit(true);
			}
		}
	}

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
		_title = load_text_from_stmt(stmt, 4);
		_artists = std::vector<std::string>(nlohmann::json::parse(load_text_from_stmt(stmt, 5)));
		_album = load_text_from_stmt(stmt, 6);
		_track = sqlite3_column_int(stmt, 7);
		_year = sqlite3_column_int(stmt, 8);
		_mainStart = sqlite3_column_double(stmt, 9);
		_realStart = sqlite3_column_double(stmt, 10);
		_mainEnd = sqlite3_column_double(stmt, 11);
		_realEnd = sqlite3_column_double(stmt, 12);
		_origArtists = load_text_from_stmt(stmt, 13);
		_commaSepArtists = load_text_from_stmt(stmt, 14);
		_mbAlbum = load_text_from_stmt(stmt, 15);
		_mbAlbumArtists = std::vector<std::string>(nlohmann::json::parse(load_text_from_stmt(stmt, 16)));
		_mbReleaseInnerTrack = load_text_from_stmt(stmt, 17);
		_mbArtists = std::vector<std::string>(nlohmann::json::parse(load_text_from_stmt(stmt, 18)));
		_mbReleaseGroup = load_text_from_stmt(stmt, 19);
		_mbRecording = load_text_from_stmt(stmt, 20);
		_mbWork = load_text_from_stmt(stmt, 21);
		_energeticScore = std::optional{sqlite3_column_double(stmt, 22)};
		if ((sqlite3_column_type(stmt, 22) & SQLITE_NULL) != 0)
			_energeticScore = std::nullopt;
		_dbRowid = sqlite3_column_int(stmt, 23);
		_date = load_text_from_stmt(stmt, 24);
		_selectionScore = sqlite3_column_double(stmt, 25);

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
	_energeticScore(std::nullopt),
	_fromDB(false),
	_is_loaded(false)
{
	LoadDetails();
}

Song::Song(const std::string path, std::string artist_splitters) :
	_artist_splitters(artist_splitters),
	_energeticScore(std::nullopt),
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
	_energeticScore(std::nullopt),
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
	_energeticScore(std::nullopt),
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
#define JSONIZE(out, in) \
	nlohmann::json __##out = in; \
	std::string out = __##out.dump();
	JSONIZE(artist_str, _artists);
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
	TEXTBIND(14, _mbAlbum);
	JSONIZE(album_artists, _mbAlbumArtists);
	TEXTBIND(15, album_artists);
	TEXTBIND(16, _mbReleaseInnerTrack);
	JSONIZE(artists_j, _mbArtists);
	TEXTBIND(17, artists_j);
	TEXTBIND(18, _mbReleaseGroup);
	TEXTBIND(19, _mbRecording);
	TEXTBIND(20, _mbWork);
	TEXTBIND(21, _date);

	sqret = sqlite3_step(stmt);
	if (sqret == SQLITE_ROW) {
		_mainStart = sqlite3_column_double(stmt, 0);
		_realStart = sqlite3_column_double(stmt, 1);
		_mainEnd = sqlite3_column_double(stmt, 2);
		_realEnd = sqlite3_column_double(stmt, 3);
		_energeticScore = std::optional{sqlite3_column_double(stmt, 4)};
		if ((sqlite3_column_type(stmt, 4) & SQLITE_NULL) != 0)
			_energeticScore = std::nullopt;
		_dbRowid = sqlite3_column_int(stmt, 5);
		_selectionScore = sqlite3_column_double(stmt, 6);
	}
	if (sqlite3_step(stmt) != SQLITE_DONE)
		throw sqlite3_errmsg(db);

	if (!is_cached)
		sqlite3_finalize(stmt);
}

SndfileHandle Song::Open() {
	return SndfileHandle(_path);
}

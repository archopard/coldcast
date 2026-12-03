#include "util.hpp"

std::string httpEscape(std::string str) {
	std::string newstr;
	for (char c : str) {
		if (c == '&')
			newstr += "&amp;";
		else if (c == '<')
			newstr += "&lt;";
		else if (c == '>')
			newstr += "&gt;";
		else if (c == '"')
			newstr += "&quot;";
		else if (c == '\'')
			newstr += "&#39;";
		else
			newstr += c;
	}
	return newstr;
}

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

sqlite3_stmt *prepare_song_insertion(sqlite3 *db, bool will_be_persistent) {
	sqlite3_stmt *stmt = NULL;
	int sqret = sqlite3_prepare_v3(
		db,
		"INSERT INTO song "
		" (path, title, artists, album, "
		"  track, year, duration, bitrate, "
		"  sampleRate, channels, lastModify, "
		"  origArtists, commaSepArtists, "
		"  musicBrainzAlbum, musicBrainzAlbumArtists, "
		"  musicBrainzReleaseInnerTrack, musicBrainzArtists, "
		"  musicBrainzReleaseGroup, musicBrainzRecording, musicBrainzWork"
		" ) "
		"VALUES "
		" (?, ?, ?, ?, "
		"  ?, ?, ?, ?, "
		"  ?, ?, ?, "
		"  ?, ?, "
		"  ?, ?, "
		"  ?, ?, "
		"  ?, ?, ? "
		" ) "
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
#define MBRESET(field) " musicBrainz" # field "=excluded.musicBrainz" # field ", "
		MBRESET(Album) MBRESET(AlbumArtists) MBRESET(ReleaseInnerTrack)
		MBRESET(Artists) MBRESET(ReleaseGroup) MBRESET(Recording) MBRESET(Work)
		" lastModify=excluded.lastModify "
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
		" origArtists, commaSepArtists, "
		" musicBrainzAlbum, musicBrainzAlbumArtists, "
		" musicBrainzReleaseInnerTrack, musicBrainzArtists, "
		" musicBrainzReleaseGroup, musicBrainzRecording, musicBrainzWork "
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

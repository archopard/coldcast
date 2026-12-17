//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#include <cmath>
#include <ctime>
#include <string>
#include <sstream>
#include <iomanip>
#include <sys/stat.h>

#include "util.hpp"

std::string quote(std::string str) {
	std::stringstream ss;
	ss << std::quoted(str);
	return ss.str();
}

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

std::string format_timestamp(double timestamp) {
	double _second;
	double _millsecond = std::modf(timestamp, &_second);
	long unsigned second = (long unsigned)_second;
	int millisecond = (int)(_millsecond * 1000);
	long unsigned days = second / 86400;
	second %= 86400;
	long unsigned hours = second / 3600;
	second %= 3600;
	long unsigned minutes = second / 60;
	second %= 60;

	std::string str = std::to_string(second);
	if (str.size() == 1)
		str = "0" + str;
	str = std::to_string(minutes) + ":" + str;
	if (hours) {
		if (str.size() == 4)
			str = "0" + str;
		str = std::to_string(hours) + ":" + str;
	}
	if (days) {
		str = ", " + str;
		if (days != 1)
			str = "s" + str;
		str = std::to_string(days) + " day" + str;
	}
	if (millisecond) {
		str += "." + std::to_string(millisecond);
	}
	return str;
}

std::string format_date_time(std::chrono::time_point<std::chrono::system_clock> timestamp) {
	std::time_t now = std::chrono::system_clock::to_time_t(timestamp);
	std::tm *tm = std::gmtime(&now);
	char datetime[128];
	datetime[127] = 0;
	std::strftime(datetime, 127, "%Y-%m-%d %H:%M:%S UTC", tm);
	return std::string(datetime);
}

double get_last_modified_via_libc(std::string path) {
	struct stat sb;
	if (stat(path.c_str(), &sb) == 0)
		return (double)sb.st_mtim.tv_sec + ((double)sb.st_mtim.tv_nsec / 1000000000.0);
	perror("[warn] Failed to resolve file modification date (using UNIX epoch)");
	return 0.0;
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

void create_song_table(sqlite3 *db) {
	int sqret = sqlite3_exec(
		db,
		"CREATE TABLE IF NOT EXISTS song (\n"
		"	path TEXT NOT NULL,\n"
		"	title TEXT, album TEXT,\n"
		"	artists TEXT, commaSepArtists TEXT, origArtists TEXT,\n"
		"	track INTEGER, year INTEGER, date TEXT,\n"

		"	duration REAL, bitrate INTEGER,\n"
		"	sampleRate INTEGER, channels INTEGER,\n"

		"	mainStart REAL, realStart REAL,\n"
		"	mainEnd REAL, realEnd REAL,\n"
		"	energeticScore REAL,\n"
		"       selectionScore REAL DEFAULT 0.0,\n"

		"	musicBrainzAlbum TEXT,\n"
		"	musicBrainzAlbumArtists TEXT,\n"
		"	musicBrainzReleaseGroup TEXT,\n"
		"	musicBrainzReleaseInnerTrack TEXT,\n"
		"	musicBrainzArtists TEXT,\n"
		"	musicBrainzRecording TEXT,\n"
		"	musicBrainzWork TEXT,\n"

		"	lastModify REAL,\n"
		"	PRIMARY KEY (path)\n"
		")",
		NULL,
		NULL,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw "SQLite database failed to open!";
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
		"  musicBrainzReleaseGroup, musicBrainzRecording, musicBrainzWork, date"
		" ) "
		"VALUES "
		" (?, ?, ?, ?, "
		"  ?, ?, ?, ?, "
		"  ?, ?, ?, "
		"  ?, ?, "
		"  ?, ?, "
		"  ?, ?, "
		"  ?, ?, ?, ? "
		" ) "
		"ON CONFLICT(path) DO UPDATE SET "
		" title     =excluded.title     , "
		" artists   =excluded.artists   , "
		" origArtists=excluded.origArtists, "
		" commaSepArtists=excluded.commaSepArtists, "
		" album     =excluded.album     , "
		" track     =excluded.track     , "
		" year      =excluded.year      , "
		" date      =excluded.date      , "
		" duration  =excluded.duration  , "
		" bitrate   =excluded.bitrate   , "
		" sampleRate=excluded.sampleRate, "
		" channels  =excluded.channels  , "
#define MBRESET(field) " musicBrainz" # field "=excluded.musicBrainz" # field ", "
		MBRESET(Album) MBRESET(AlbumArtists) MBRESET(ReleaseInnerTrack)
		MBRESET(Artists) MBRESET(ReleaseGroup) MBRESET(Recording) MBRESET(Work)
		" lastModify=excluded.lastModify "
		"RETURNING "
		" mainStart, realStart, mainEnd, realEnd, energeticScore, rowid, selectionScore ",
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
		" musicBrainzReleaseGroup, musicBrainzRecording, musicBrainzWork, "
		" energeticScore, rowid, date, selectionScore "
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

//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#ifndef UTIL_HPP
#define UTIL_HPP

#include <chrono>
#include <string>
#include <vector>

#include <sqlite3.h>

#define PROTO(type, field) type field() const { return _##field; }
#define SETPROTO(type, field) \
	PROTO(type, field) \
	void set_##field(type value) { _##field = value; }
#define OSETPROTO(type, field) \
	OPROTO(type, field) \
	void set_##field(type value) { _##field = std::optional{value}; }
#define VPROTO(type, field) PROTO(const std::vector<type>&, field)
#define OPROTO(type, field) PROTO(std::optional<type>, field)

#define OPTSET(cond, value) (cond ? std::optional{value} : std::nullopt)

std::string quote(std::string str);
std::vector<std::string> split_by_char(std::string str, std::string delims);
#define emptyelse(str, fallback) (str.empty() ? fallback : str)
std::string httpEscape(std::string str);
std::string format_timestamp(double timestamp);
std::string format_date_time(std::chrono::time_point<std::chrono::system_clock> timestamp);

double get_last_modified_via_libc(std::string path);

void create_song_table(sqlite3 *db);
sqlite3_stmt *prepare_song_insertion(sqlite3 *db, bool will_be_persistent);
sqlite3_stmt *prepare_song_existence_check(sqlite3 *db, bool will_be_persistent);

#define load_text_from_stmt(stmt, field) \
	std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, field)))

#endif

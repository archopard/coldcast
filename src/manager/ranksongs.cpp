#include "ranksongs.hpp"

#include <iostream>
#include <sqlite3.h>

#include "../library.hpp"
#include "../util.hpp"

void dblog(void *, int error, char *err) {
	std::cerr << "[err] SQLite Error: (" << error << ") " << err << std::endl;
}

int command_ranksongs(std::string database, std::vector<std::string> paths, bool is_selection) {
	sqlite3 *db;
	if (sqlite3_config(SQLITE_CONFIG_LOG, dblog, NULL) != SQLITE_OK)
		throw "SQLite database failed to open!";
	int sqret = sqlite3_open_v2(
		std::string(database).c_str(),
		&db,
		SQLITE_OPEN_FULLMUTEX | SQLITE_OPEN_EXRESCODE
		| SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw "SQLite database failed to open!";
	if (sqlite3_busy_timeout(db, 5000) != SQLITE_OK)
		throw "SQLite database failed to open!";
	create_song_table(db);

	Library library(db, -1, false, false, 0.2, {});
	library.AddDirectories(paths, false, false);
	if (library.songs().size() < 1) {
		std::cerr << "[warn] All paths defined has no usable tracks. Cannot operate." << std::endl;
		return 1;
	}

	return 0;
}

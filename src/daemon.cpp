#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

#include "daemon.hpp"

void dblog(void *_, int error, char *err) {
	std::cerr << "sqlite error " << error << ": " << err << std::endl;
}

Daemon::Daemon(std::string config_path) {
	nlohmann::json jsonfile = nlohmann::json::parse(std::ifstream(config_path));

	int sqret = sqlite3_open_v2(
		std::string(jsonfile["database"]).c_str(),
		&_db,
		SQLITE_OPEN_FULLMUTEX | SQLITE_OPEN_EXRESCODE
		| SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw "SQLite database failed to open!";
	if (sqlite3_config(SQLITE_CONFIG_LOG, dblog, NULL) != SQLITE_OK)
		throw "SQLite database failed to open!";

	char *sqerr = NULL;
	sqret = sqlite3_exec(
		_db,
		"CREATE TABLE IF NOT EXISTS song (\n"
		"	path TEXT NOT NULL,\n"
		"	title TEXT, artists TEXT, album TEXT,\n"
		"	track INTEGER, year INTEGER,\n"
		"	duration REAL, bitrate INTEGER,\n"
		"	sampleRate INTEGER, channels INTEGER,\n"
		"	PRIMARY KEY (path)\n"
		")",
		NULL,
		NULL,
		&sqerr
	);
	if (sqret != SQLITE_OK)
		throw sqerr;

	for (std::string libpath : jsonfile["libraries"])
		_libraries.push_back(libpath);

	_host = jsonfile["host"];
	_port = jsonfile["port"];
	_user = OPTSET(jsonfile.count("user") > 0, jsonfile["user"]);
	_pass = jsonfile["pass"];
	_stream_name = jsonfile["stream_name"];
	_stream_desc = OPTSET(jsonfile.count("stream_desc") > 0, jsonfile["stream_desc"]);
}

Daemon::~Daemon() {
	std::cerr << "Destroying daemon..." << std::endl;
	Stop();
	sqlite3_close_v2(_db);
}

int Daemon::Start() {
	if (_is_running)
		return 1;

	_icy = shout_new();
	if (_icy == NULL)
		return 0;

	_is_running = 1;
	return 1;
}

int Daemon::Stop() {
	if (!_is_running)
		return 1;

	shout_close(_icy);

	_is_running = 0;
	return 1;
}

int Daemon::Pause() {
	if (_is_paused)
		return 1;

	_is_paused = 1;
	return 1;
}

int Daemon::Resume() {
	if (!_is_paused)
		return 1;

	_is_paused = 0;
	return 1;
}

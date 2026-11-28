#include <fstream>
#include <nlohmann/json.hpp>

#include "daemon.hpp"

Daemon::Daemon(std::string config_path) {
	nlohmann::json jsonfile = nlohmann::json::parse(std::ifstream(config_path));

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
	Stop();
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

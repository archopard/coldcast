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

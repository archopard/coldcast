#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <string>
#include <vector>

#include "util.hpp"

class Daemon {
	public:
		Daemon() {}
		Daemon(std::string config_path);

		VPROTO(std::string, libraries);

		PROTO(std::string, host);
		PROTO(int, port);

		OPROTO(std::string, user);
		PROTO(std::string, pass);

		PROTO(std::string, path);

		PROTO(std::string, stream_name);
		OPROTO(std::string, stream_desc);

	private:
		std::vector<std::string> _libraries;

		std::string _host;
		int _port;

		std::optional<std::string> _user;
		std::string _pass;

		std::string _path;

		std::string _stream_name;
		std::optional<std::string> _stream_desc;
};

#endif

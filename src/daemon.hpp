#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <string>
#include <vector>
#include <shout/shout.h>

#include <sqlite3.h>

#include "song.hpp"
#include "util.hpp"

class Daemon {
	public:
		Daemon() : _is_running(0) {}
		Daemon(std::string config_path);
		~Daemon();

		int Reconnect();

		int Start();
		int Pause();
		int TogglePause();
		int Resume();
		int Stop();

		int SendToIcecast(const void *audio, sf_count_t length);

		PROTO(int, is_running);
		PROTO(int, is_paused);

		PROTO(Library, library);

		PROTO(std::string, host);
		PROTO(int, port);

		OPROTO(std::string, user);
		PROTO(std::string, pass);

		PROTO(std::string, path);

		PROTO(std::string, stream_name);
		OPROTO(std::string, stream_desc);
		OPROTO(std::string, stream_url);
		OPROTO(std::string, stream_genre);

		PROTO(sqlite3*, db);

		bool stop_signalled = false;

	private:
		int ServerLoop();

		int _is_running;
		int _is_paused;

		Library _library;

		std::string _host;
		int _port;

		std::optional<std::string> _user;
		std::string _pass;

		std::string _path;

		std::string _stream_name;
		std::optional<std::string> _stream_desc;
		std::optional<std::string> _stream_genre;
		std::optional<std::string> _stream_url;

		shout_t *_icy;
		sqlite3* _db;
};

#endif

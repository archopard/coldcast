//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <chrono>
#include <string>
#include <vector>
#include <thread>
#include <optional>
#include <functional>

#include <shout/shout.h>
#include <sqlite3.h>

#include "song.hpp"
#include "library.hpp"
#include "util.hpp"

enum StreamFormat {
	Vorbis,
	Opus,
	MP3
};

class Daemon {
	static bool _global_stop_signalled;
	static bool _global_post_track_stop_signalled;
	static bool _global_switch_signalled;
	static bool _global_pause_signalled;
	static bool _global_repeat_signalled;
	static bool _global_rewind_signalled;
	static bool _global_dont_stop_signalled;
	static int _pending_stop_signals;

	public:
		Daemon() : _icy(nullptr), _is_paused(0), _http_thread(std::nullopt), _is_running(0) {}
		Daemon(std::string config_path, bool force_refresh = false);
		~Daemon();

		int Reconnect();

		int Start();
		int TogglePause();
		int Stop();

		int SendToIcecast(const void *audio, sf_count_t length);
		void SignalSwitch();
		void SignalPause();
		void SignalStop();
		void SignalStopPostTrack(bool dont_stop = false);
		void SignalRepeatCurrent();
		void SignalRepeatCurrentNow();
		void RequestThisSong(long index, bool wipe_upcoming = false);

		PROTO(int, is_running);
		PROTO(int, is_paused);

		PROTO(Library*, library);
		PROTO(Library*, jingle_library);
		PROTO(long, min_tracks_before_jingle);

		PROTO(bool, respect_real_start_ends);
		PROTO(bool, respect_main_start_ends);

		PROTO(bool, only_energy_configured_songs);
		PROTO(bool, treat_null_energy_as_0);

		PROTO(bool, broadcast_database_metadata);

		OPROTO(int, http_port);
		OPROTO(std::string, http_admin_pass);

		PROTO(std::string, host);
		PROTO(int, port);

		OPROTO(std::string, user);
		PROTO(std::string, pass);

		PROTO(std::string, path);

		PROTO(std::string, stream_name);
		PROTO(enum StreamFormat, stream_fmt);
		OPROTO(std::string, stream_desc);
		OPROTO(std::string, stream_url);
		OPROTO(std::string, stream_genre);
		OPROTO(std::string, stream_lang);
		PROTO(long, stream_rate);
		PROTO(int, stream_fmt_sf);
		PROTO(bool, is_stream_public);

		OPROTO(std::string, stream_public_link);

		PROTO(long, play_this_after_current_song);

		PROTO(std::string, tagline);
		OPROTO(std::string, pidfile);
		PROTO(sqlite3*, db);
		PROTO(long, tracks_since_last_jingle);
		PROTO(bool, playing_jingle);
		PROTO(std::chrono::time_point<std::chrono::system_clock>, launchedAt);
		std::chrono::duration<double> getUptime() { return std::chrono::system_clock::now() - _launchedAt; };
		PROTO(bool, acknowledged_post_track_stop);

	private:
		static void SignalHandler(int signumber);

		int ServerLoop();
		void HTTPServerLoop(std::string tagline);

		std::optional<std::thread> _http_thread;
		std::function<void()> _http_server_stop;

		int _is_running;
		int _is_paused;

		Library *_library;

		Library *_jingle_library;
		long _min_tracks_before_jingle;

		bool _respect_real_start_ends;
		bool _respect_main_start_ends;

		bool _only_energy_configured_songs;
		bool _treat_null_energy_as_0;

		bool _broadcast_database_metadata;
		long _connection_failures;
		bool _writer_restart_needed;

		std::optional<int> _http_port;
		std::optional<std::string> _http_admin_pass;

		std::string _host;
		int _port;

		std::optional<std::string> _user;
		std::string _pass;

		std::string _path;

		std::string _stream_name;
		enum StreamFormat _stream_fmt;
		std::optional<std::string> _stream_desc;
		std::optional<std::string> _stream_genre;
		std::optional<std::string> _stream_url;
		std::optional<std::string> _stream_lang;
		long _stream_rate;
		int _stream_fmt_sf;
		bool _stream_is_https;
		bool _is_stream_public;

		std::optional<Song> _song_to_play_when_paused;

		long _play_this_after_current_song;
		long _jump_at_this_queue;
		long _song_representation_of_queue_jump;
		bool _jump_is_delayed_until_ending;

		std::optional<std::string> _stream_public_link;
		std::string _tagline;

		std::optional<std::string> _pidfile;

		Song *_current_song;
		long _current_song_index;
		double _current_pos;
		long _tracks_since_last_jingle;
		bool _playing_jingle;
		shout_t *_icy;
		sqlite3* _db;
		std::chrono::time_point<std::chrono::system_clock> _launchedAt;
		bool _acknowledged_post_track_stop;

		void CopyMetadataToWriter(std::string mbTrack, SndfileHandle &reader, SndfileHandle &writer, bool is_jingle);
		void CopyDatabaseToWriter(Song &song, SndfileHandle &writer, bool is_jingle);
};

#endif

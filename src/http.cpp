//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#ifdef ZLIB_READY
#define CPPHTTPLIB_ZLIB_SUPPORT
#endif
#ifdef BROTLI_READY
#define CPPHTTPLIB_BROTLI_SUPPORT
#endif
#ifdef ZSTD_READY
#define CPPHTTPLIB_ZSTD_SUPPORT
#endif

#include <string>
#include <httplib.h>
#include <algorithm>
#include <inja/inja.hpp>

#include "daemon.hpp"
#include "html_default_pages.hpp"
#include "util.hpp"

#include "tobiaslocker_base64.hpp"

const std::array<std::string, 9> PROTECTED_PAGES = {"/stop", "/switch", "/pause", "/repeat_current", "/next_song/:libidx", "/drop_upcoming/:quidx", "/clear_next_song", "/jump_here/:quidx", "/clear_queue_jump"};

nlohmann::json format_song(long index, const Song &song, unsigned long queue_index = -1) {
	return {
		{"queue_index", queue_index},
		{"library_index", index},
		{"path", song.path()},
		{"track", song.track()},
		{"title", song.title()},
		{"title_quoted", quote(song.title())},
		{"artist", song.commaSepArtists()},
		{"album", song.album()},
		{"duration", format_timestamp(song.duration())},
		{"mb_track", song.mbReleaseInnerTrack().empty() ? "" : song.mbReleaseInnerTrack()}
	};
}

void Daemon::HTTPServerLoop(std::string tagline) {
	httplib::Server srv;
	srv.set_compress(true);
	_http_server_stop = [&srv]() {
		srv.stop();
	};
	inja::Environment httpenv;
	httpenv.set_html_autoescape(true);

	inja::Template index_page = httpenv.parse(INDEX_PAGE_TEMPLATE);
	inja::Template tracklist_page = httpenv.parse(TRACKLIST_TEMPLATE);
	inja::Template redirect_page = httpenv.parse(REDIRECT_TEMPLATE);
	inja::Template failure_page = httpenv.parse(FAILURE_TEMPLATE);

	if (_http_admin_pass) {
		std::string wanted_auth_header = "Basic " + base64::to_base64("admin:" + *_http_admin_pass);
		srv.set_pre_request_handler([wanted_auth_header](const auto& req, auto& res) {
			auto route = req.matched_route;
			if (std::none_of(
				PROTECTED_PAGES.cbegin(),
				PROTECTED_PAGES.cend(),
				[&route](std::string protpage) { return protpage == route; }
			))
				return httplib::Server::HandlerResponse::Unhandled;
			std::string auth_head = req.get_header_value("Authorization");
			if (auth_head == wanted_auth_header)
				return httplib::Server::HandlerResponse::Unhandled;
			res.status = httplib::StatusCode::Unauthorized_401;
			res.set_header("WWW-Authenticate", "Basic realm=\"coldcast admin\"");
			res.set_content("Authentication required for admin operation.", "text/plain");
			return httplib::Server::HandlerResponse::Handled;
		});
	}

	srv.set_exception_handler([this, &httpenv, &failure_page, &tagline](const httplib::Request&, httplib::Response& res, std::exception_ptr pex) {
		res.status = httplib::StatusCode::InternalServerError_500;
		try {
			nlohmann::json args = {
				{"uptime", format_timestamp(getUptime().count())},
				{"launch_date", format_date_time(launchedAt())},
				{"tagline", tagline}
			};
			try {
				std::rethrow_exception(pex);
			} catch (const std::exception &e) {
				args["error_details"] = e.what();
			} catch (const std::string &e) {
				args["error_details"] = e;
			} catch (const char *e) {
				args["error_details"] = e;
			} catch (...) {
				args["error_details"] = "[unknown exception type! can't extract!]";
			}
			res.set_content(httpenv.render(failure_page, args), "text/html");
		} catch (...) {
			res.set_content("An exception was hit while rendering this page and another exception was hit while trying to describe the first exception. This seems very bad.", "text/plain");
		}
	});

	srv.Get("/switch", [this, &httpenv, &redirect_page, &tagline](const httplib::Request&, httplib::Response& res) {
		SignalSwitch();
		std::string contents = httpenv.render(redirect_page, {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", "2"},
			{"redirect_target", "/"},
			{"redirect_status", "song switching is signalled. refreshing in 2 seconds..."}
		});
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/pause", [this, &httpenv, &redirect_page, &tagline](const httplib::Request&, httplib::Response& res) {
		SignalPause();
		std::string contents = httpenv.render(redirect_page, {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", "2"},
			{"redirect_target", "/"},
			{"redirect_status", "stream pause toggling is signalled. refreshing in 2 seconds..."}
		});
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/repeat_current", [this, &httpenv, &redirect_page, &tagline](const httplib::Request& req, httplib::Response& res) {
		bool act_now = req.get_param_value("now") == "1";
		if (act_now)
			SignalRepeatCurrentNow();
		else
			SignalRepeatCurrent();
		std::string contents = httpenv.render(redirect_page, {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", "2"},
			{"redirect_target", "/"},
			{"redirect_status", act_now ? "current song will repeat now. refreshing in 2 seconds..." : "current song will repeat after it ends. refreshing in 2 seconds..."}
		});
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/stop", [this, &httpenv, &redirect_page, &tagline](const httplib::Request& req, httplib::Response& res) {
		bool post_track = req.get_param_value("post_track") == "1";
		bool dont_stop = req.get_param_value("dont_stop") == "1";
		const char *retmsg;
		if (dont_stop) {
			retmsg = "the server will keep on after current track. refreshing in 2 seconds...";
			SignalStopPostTrack(true);
		} else if (post_track) {
			retmsg = "server stop after current track is signalled. refreshing in 2 seconds...";
			SignalStopPostTrack();
		} else {
			retmsg = "server stop is signalled. refreshing to a blank page in 5 seconds...";
			SignalStop();
		}
		std::string contents = httpenv.render(redirect_page, {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", (post_track || dont_stop) ? "2" : "5"},
			{"redirect_target", "/"},
			{"redirect_status", retmsg}
		});
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/main.js", [](const httplib::Request&, httplib::Response& res) {
		res.set_header("Cache-Control", "public, max-age=3600");
		res.set_content(MAIN_JS, "text/javascript");
	});
	srv.Get("/main.css", [](const httplib::Request&, httplib::Response& res) {
		res.set_header("Cache-Control", "public, max-age=3600");
		res.set_content(MAIN_CSS, "text/css");
	});
	srv.Get("/musicbrainz.svg", [](const httplib::Request&, httplib::Response& res) {
		res.set_header("Cache-Control", "public, max-age=86400");
		res.set_content(MUSICBRAINZ_LOGO, "image/svg+xml");
	});
	srv.Get("/drop_upcoming/:quidx", [this, &httpenv, &redirect_page, &tagline](const httplib::Request& req, httplib::Response& res) {
		long quidx = -1;
		try {
			quidx = std::stol(req.path_params.at("quidx"));
		} catch (...) {
			quidx = -1;
		}
		long song_details = _library->DropUpcomingTrack(quidx);
		nlohmann::json args = {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", 2},
			{"redirect_target", "/"},
			{"redirect_status", "song is dropped from the upcoming queue. refreshing in 2 seconds..."}
		};
		if (song_details < 0) {
			res.status = httplib::StatusCode::BadRequest_400;
			args["redirect_status"] = "queue invalid song index. can't process. refreshing in 10 seconds...";
			args["redirect_seconds"] = 10;
			args["affected_song"] = false;
		} else {
			args["affected_song"] = { format_song(song_details, _library->songs()[song_details]) };
		}
		std::string contents = httpenv.render(redirect_page, args);
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/jump_here/:quidx", [this, &httpenv, &redirect_page, &tagline](const httplib::Request& req, httplib::Response& res) {
		long quidx = -1;
		try {
			quidx = std::stol(req.path_params.at("quidx"));
		} catch (...) {
			quidx = -1;
		}
		nlohmann::json args = {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", 2},
			{"redirect_target", "/"},
			{"redirect_status", "jumping to given point in queue. refreshing in 2 seconds..."}
		};
		if (quidx < 0 || (unsigned long)quidx > _library->upcoming_songs().size() - 1) {
			res.status = httplib::StatusCode::BadRequest_400;
			args["redirect_status"] = "queue invalid song index. can't process. refreshing in 10 seconds...";
			args["redirect_seconds"] = 10;
			args["affected_song"] = false;
		} else {
			_jump_is_delayed_until_ending = req.get_param_value("delayed") == "1";
			if (_jump_is_delayed_until_ending) {
				args["redirect_status"] = "will jump to given point in queue. refreshing in 2 seconds...";
			}
			_song_representation_of_queue_jump = _library->upcoming_songs()[quidx];
			_jump_at_this_queue = quidx;
			args["affected_song"] = { format_song(_song_representation_of_queue_jump, _library->songs()[_song_representation_of_queue_jump]) };
		}
		std::string contents = httpenv.render(redirect_page, args);
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/clear_queue_jump", [this, &httpenv, &redirect_page, &tagline](const httplib::Request&, httplib::Response& res) {
		long requested = _jump_at_this_queue;
		_jump_at_this_queue = -1;

		nlohmann::json args = {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", 2},
			{"redirect_target", "/"},
			{"redirect_status", requested == -1 ? "a jump was not planned so nothing is done. refreshing in 2 seconds..." : "planned queue jump is cancelled. stream will continue from the top of the queue. refreshing in 2 seconds..."},
			{"affected_song", false},
		};
		if (requested != -1) {
			_song_representation_of_queue_jump = _library->upcoming_songs()[requested];
			args["affected_song"] = { format_song(_song_representation_of_queue_jump, _library->songs()[_song_representation_of_queue_jump]) };
		}
		std::string contents = httpenv.render(redirect_page, args);
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/clear_next_song", [this, &httpenv, &redirect_page, &tagline](const httplib::Request&, httplib::Response& res) {
		long requested = _play_this_after_current_song;
		_play_this_after_current_song = -1;

		nlohmann::json args = {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", 2},
			{"redirect_target", "/"},
			{"redirect_status", requested == -1 ? "the next song slot was empty so nothing is done. refreshing in 2 seconds..." : "the next song slot is emptied. stream will continue from the queue. refreshing in 2 seconds..."},
			{"affected_song", false},
		};
		if (requested != -1) {
			args["affected_song"] = { format_song(requested, _library->songs()[requested]) };
		}
		std::string contents = httpenv.render(redirect_page, args);
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/next_song/:libidx", [this, &httpenv, &redirect_page, &tagline](const httplib::Request& req, httplib::Response& res) {
		long libidx = -1;
		try {
			libidx = std::stol(req.path_params.at("libidx"));
		} catch (...) {
			libidx = -1;
		}
		std::string rettext = "that song will play after current song. refreshing in 2 seconds...";
		long retsecs = 2;
		nlohmann::json args = {
			{"uptime", format_timestamp(getUptime().count())},
			{"launch_date", format_date_time(launchedAt())},
			{"tagline", tagline},
			{"redirect_seconds", retsecs},
			{"redirect_target", "/"},
			{"redirect_status", rettext}
		};
		if (libidx < 0 || (unsigned long)libidx > _library->songs().size() - 1) {
			res.status = httplib::StatusCode::BadRequest_400;
			args["redirect_status"] = "invalid song index. can't process. refreshing in 10 seconds...";
			args["redirect_seconds"] = 10;
			args["affected_song"] = false;
		} else {
			RequestThisSong(libidx, req.get_param_value("wipe_queue") == "1");
			args["affected_song"] = { format_song(libidx, _library->songs()[libidx]) };
		}
		std::string contents = httpenv.render(redirect_page, args);
		res.set_header("Cache-Control", "must-understand, no-store, max-age=0");
		res.set_header("Expires", "Thu, 01 Jan 1970 00:00:00 GMT");
		res.set_content(contents, "text/html");
	});
	srv.Get("/tracklist", [this, &httpenv, &tracklist_page, &tagline](const httplib::Request&, httplib::Response& res) {
		nlohmann::json args;
		args["uptime"] = format_timestamp(getUptime().count());
		args["launch_date"] = format_date_time(launchedAt());
		args["tagline"] = tagline;
		args["songs"] = nlohmann::json{};
		long index = 0;
		for (const Song &song : _library->songs()) {
			args["songs"].push_back(format_song(index++, song));
		}
		args["songs_length"] = _library->songs().size();
		std::string contents = httpenv.render(tracklist_page, args);
		res.set_content(contents, "text/html");
	});
	srv.Get("/", [this, &httpenv, &index_page, &tagline](const httplib::Request& req, httplib::Response& res) {
		Song *current_song = _current_song;
		nlohmann::json args;
		args["status"] = "";
		args["uptime"] = format_timestamp(getUptime().count());
		args["launch_date"] = format_date_time(launchedAt());
		args["tagline"] = tagline;
		args["connfails"] = _connection_failures;

		if (current_song) {
			args["library_index"] = _current_song_index;
			args["songs_length"] = _library->songs().size();
			args["is_premature"] = false;
			args["stop_post_track"] = _acknowledged_post_track_stop;
			args["path"] = current_song->path();
			args["is_paused"] = _is_paused;
			args["will_repeat"] = _global_repeat_signalled;
			args["title"] = current_song->title();
			args["quoted_title"] = quote(current_song->title());
			args["artist"] = current_song->commaSepArtists();
			args["album"] = current_song->album();
			args["path"] = current_song->path();
			args["track"] = current_song->track();
			args["position"] = format_timestamp(_current_pos);
			args["duration"] = format_timestamp(current_song->duration());
			args["proto"] = _stream_is_https ? "https" : "http";
			args["port"] = _port;
			args["host"] = _host;
			args["stream_path"] = _path;
			args["stream_format"] = _stream_fmt == MP3 ? "mp3" : "ogg";
			args["stream_link"] = NULL;
			args["next_song"] = _play_this_after_current_song;
			if (_play_this_after_current_song > -1) {
				const Song &next_song = _library->songs()[_play_this_after_current_song];
				args["next_song_title_quoted"] = quote(next_song.title());
				args["next_song_details"] = format_song(_play_this_after_current_song, next_song);
			}
			if (_stream_public_link)
				args["stream_link"] = *_stream_public_link;
			if (!current_song->mbReleaseInnerTrack().empty()) {
				args["mb_track"] = (current_song->mbReleaseInnerTrack());
			} else {
				args["mb_track"] = NULL;
			}

			args["about_to_jump"] = _jump_at_this_queue > -1;
			if (args["about_to_jump"]) {
				args["jump_index"] = _jump_at_this_queue;
				args["jump_details"] = format_song(_song_representation_of_queue_jump, _library->songs()[_song_representation_of_queue_jump]);
			}

			// for the progress bar we first need to map current position to n/105
			// 0-5: "lightgray 0%, white [n]%"
			// 5-100: "lightgray [n - 5]%, white [n]%"
			// 100-105: "lightgray [n - 5]%, white 100%"
			double current = std::clamp((_current_pos / current_song->duration()) * 105.0, 0.0, 105.0);
			args["progress_bar_left"] = (current < 5.0) ? 0 : (current - 5.0);
			args["progress_bar_right"] = (current < 100.0) ? current : 100.0;

			long unsigned last_played = _library->last_played().size();
			long unsigned jingle_factor = _playing_jingle ? 0 : 1;
			bool dont_trim_previous = req.get_param_value("full_previous_list") == "1";
			args["trimmed_previous"] = !dont_trim_previous && last_played > 20ul + jingle_factor;
			if (args["trimmed_previous"])
				last_played = 20ul + jingle_factor;
			// this '1' here carefully skips the first entry in the deque being the current entry if it's not a jingle
			if (last_played > 1) {
				args["last_played_count"] = _library->last_played().size() - jingle_factor;
				args["more_present"] = true;
				nlohmann::json last_played_details;
				for (long unsigned n = jingle_factor; n < last_played; n++) {
					long song_index = _library->last_played()[n];
					const Song &song = _library->songs()[song_index];
					last_played_details.push_back(format_song(song_index, song));
				}
				args["last_played"] = last_played_details;
			} else {
				args["last_played_count"] = 0;
				args["more_present"] = false;
			}

			long unsigned upcoming = _library->upcoming_songs().size();
			bool dont_trim_upcoming = req.get_param_value("full_upcoming_list") == "1";
			args["trimmed_upcoming"] = !dont_trim_upcoming && upcoming > 20;
			if (args["trimmed_upcoming"])
				upcoming = 20;
			if (upcoming > 0) {
				args["upcoming_present"] = true;
				nlohmann::json upcoming_details;
				for (long unsigned n = 0; n < upcoming; n++) {
					long song_index = _library->upcoming_songs()[n];
					const Song &song = _library->songs()[song_index];
					upcoming_details.push_back(format_song(song_index, song, n));
				}
				args["upcoming"] = upcoming_details;
			} else {
				args["upcoming_present"] = false;
			}
		} else {
			args["is_premature"] = true;
		}
		std::string contents = httpenv.render(index_page, args);
		res.set_content(contents, "text/html");
	});

	srv.listen("127.0.0.1", (*_http_port));
}

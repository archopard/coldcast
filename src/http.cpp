#include <string>
#include <inja/inja.hpp>

#include "daemon.hpp"
#include "html_default_pages.hpp"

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

void Daemon::HTTPServerLoop() {
	httplib::Server srv;
	inja::Environment httpenv;
	httpenv.set_html_autoescape(true);

	inja::Template index_page = httpenv.parse(INDEX_PAGE_TEMPLATE);

	srv.Get("/switch", [this](const httplib::Request& req, httplib::Response& res) {
		SignalSwitch();
		res.set_header("Location", "/?switchsignal=1");
		res.status = httplib::StatusCode::Found_302;
		res.set_content("Redirecting...", "text/plain");
	});
	srv.Get("/pause", [this](const httplib::Request& req, httplib::Response& res) {
		SignalPause();
		res.set_header("Location", "/?pausesignal=1");
		res.status = httplib::StatusCode::Found_302;
		res.set_content("Redirecting...", "text/plain");
	});
	srv.Get("/stop", [this](const httplib::Request& req, httplib::Response& res) {
		SignalStop();
		res.set_content("Server stop signalled.", "text/plain");
	});
	srv.Get("/", [this, &httpenv, &index_page](const httplib::Request& req, httplib::Response& res) {
		std::string status = "";
		if (req.has_param("switchsignal")) {
			status = "song switching is signalled. refresh to see any changes.";
		} else if (req.has_param("pausesignal")) {
			status = "stream pause toggling is signalled. refresh to see any changes.";
		}

		Song *current_song = _current_song;
		nlohmann::json args;
		args["status"] = status;
		args["path"] = current_song->path();
		args["is_paused"] = _is_paused ? "yes" : "no";
		args["title"] = current_song->title();
		args["artist"] = current_song->commaSepArtists();
		args["album"] = current_song->album();
		args["track"] = current_song->track();
		args["position"] = _current_pos;
		args["duration"] = current_song->duration();
		args["proto"] = "http"; // FIXME support https streaming
		args["port"] = _port;
		args["host"] = _host;
		args["stream_path"] = _path;
		args["stream_format"] = _stream_fmt == MP3 ? "mp3" : "ogg";
		std::string contents = httpenv.render(index_page, args);
		res.set_content(contents, "text/html");
	});

	_http_server = &srv;
	srv.listen("127.0.0.1", (*_http_port));
}

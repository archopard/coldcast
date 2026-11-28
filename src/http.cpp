#include "daemon.hpp"
#include <string>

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
	srv.Get("/", [this](const httplib::Request& req, httplib::Response& res) {
		std::string status = "";
		if (req.has_param("switchsignal")) {
			status = "<p>song switching is signalled. refresh to see any changes.</p>";
		} else if (req.has_param("pausesignal")) {
			status = "<p>stream pause toggling is signalled. refresh to see any changes.</p>";
		}
		Song *current_song = _current_song;
		auto artists = current_song->artists();
		std::string artist = "";
		std::vector<std::string>::iterator iter;
		for (iter = artists.begin(); iter != artists.end(); iter++)
			artist += *iter + ", ";
		artist.erase(artist.end() - 2);

		std::string contents = "<!DOCTYPE html><html lang=\"en\">"
		"<head>"
		"<title>coldcast page</title>"
		"<meta charset=\"UTF-8\">"
		"<meta http-equiv=\"refresh\" content=\"5; url=/\">"
		"</head>"
		"<body>"
		"<h1>coldcast status page</h1>" + status +
		"<h3>now streaming: " + httpEscape(current_song->path()) + "</h3>"
		"<p>"
		"stream paused: " + (_is_paused ? "yes" : "no") + "<br>"
		"title: " + httpEscape(current_song->title()) + "<br>"
		"artist: " + httpEscape(artist) + "<br>"
		"album: " + httpEscape(current_song->album()) + "<br>"
		"track number: ";
		contents += std::to_string(current_song->track());
		contents += "<br>position: ";
		contents += std::to_string(_current_pos);
		contents += " / ";
		contents += std::to_string(current_song->duration());
		contents += "</p><p>"
			"<a href=\"/switch\">click to signal song switching</a><br><br>"
			"<a href=\"/pause\">click to signal stream pause toggling</a><br><br>"
			"<a href=\"/stop\">click to signal server stop</a><br><br>"
			"</body></html>";
		res.set_content(contents, "text/html");
	});

	_http_server = &srv;
	srv.listen("127.0.0.1", (*_http_port));
}

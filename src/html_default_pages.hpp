#ifndef HTML_DEFAULT_PAGES_HPP
#define HTML_DEFAULT_PAGES_HPP

static const char MAIN_JS[] =
"const audio = document.querySelector(\"#icecast_link\");\n"
"var can_refresh = true;\n"
"function toggle_refresh(before) {\n"
"	if (before !== null) { can_refresh = before; }\n"
"	can_refresh = !can_refresh;\n"
"	document.querySelector(\"#warn_disabled_refresh\").innerHTML = can_refresh ? \"\" : \" (auto refresh disabled)\";\n"
"}\n"
"audio.addEventListener(\"play\", function() { toggle_refresh(true); });\n"
"audio.addEventListener(\"pause\", function() { toggle_refresh(false); });\n"
"setInterval(function() { if (can_refresh) { window.location = \"/\"; } }, 5000);\n";

static const char MAIN_CSS[] =
"#page { margin: 0 auto; width: 60%; } "
"#page, #header { font-family: Arial, Helvetica, sans-serif; } "
"#header { width: 55%; background-color: #333; padding: 0.4em 22.5%; color: white; font-size: 1.3em; display: flex; justify-content: space-between; } "
"#footer { text-align: right; } "
"td { font-size: 1.2em; font-family: \"Times New Roman\", Times, Georgia, serif; } "
"#details { width: 100%; text-align: center; } "
"#controls { display: grid; grid-template-columns: auto auto; } "
"#controls > a { margin: 10px; } "
"body { margin: 0; }";

static const char INDEX_PAGE_TEMPLATE[] = 
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		"<title>coldcast page</title>"
		"<meta charset=\"UTF-8\">"
		"<link rel=\"stylesheet\" href=\"/main.css\">"
	"</head>"
	"<body>"
	"<div id=\"header\">"
		"<span style=\"text-align: left\">coldcast status page</span>"
		"<span style=\"text-align: right\">running for: {{ uptime }}<br><sup>running since: {{ launch_date }}</sup></span>"
	"</div>"
	"<div id=\"page\">"
	"{% if status != \"\" %}<p>{{ status }}</p>{% endif %}"
	"{% if is_premature %}"
	"<p style=\"font-weight: bold; font-size: 1.25em\">the server is still starting...</p>"
	"{% else %}"
	"<p style=\"font-weight: bold; font-size: 1.25em\">now streaming: {{ path }}</p>"
	"<p>"
		"icecast link being streamed to{% if not stream_link %} (might be unreachable){% endif %}:<span id=\"warn_disabled_refresh\" style=\"color: gray\"></span><br>"
		"<audio id=\"icecast_link\" controls=\"controls\" preload=\"none\"><source src=\"{% if stream_link %}{{ stream_link }}{% else %}{{ proto }}://{{ host }}:{{ port }}{{ stream_path }}{% endif %}\" type=\"audio/{{ stream_format }}\"></audio>"
	"</p>"
	"<table id=\"details\">"
		"<tr><th>paused</th><th>track#</th><th>title</th><th>artist(s)</th><th>album</th><th>position</th></tr>"
		"<tr><td>{{ is_paused }}</td><td>{{ track }}</td><td>{% if mb_track %}<a target=\"_blank\" href=\"https://musicbrainz.org/track/{{ mb_track }}\">{{ title }}</a>{% else %}{{ title }}{% endif %}</td><td>{{ artist }}</td><td>{{ album }}</td><td>{{ position }} / {{ duration }}</td></tr>"
	"</table>"
	"<p id=\"controls\">"
		"<a href=\"/switch\">click to signal song switching</a>"
		"<a href=\"/pause\">click to signal stream pause toggling</a>"
		"<a href=\"/stop\">click to signal server stop</a>"
		"<a href=\"#\" onclick=\"toggle_refresh(null)\">toggle auto refresh</a>"
	"</p>"
	"<div id=\"footer\">"
		"stream by <a target=\"_blank\" href=\"https://github.com/archopard/coldcast\">coldcast</a>"
	"</div>"
	"{% endif %}"
	"</div>"
	"<script src=\"/main.js\"></script>"
	"</body>"
"</html>";

#endif

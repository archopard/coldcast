#ifndef HTML_DEFAULT_PAGES_HPP
#define HTML_DEFAULT_PAGES_HPP

static const char INDEX_PAGE_TEMPLATE[] = 
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		"<title>coldcast page</title>"
		"<meta charset=\"UTF-8\">"
		"<meta http-equiv=\"refresh\" content=\"5; url=/\">"
		"<style>"
		"#page { margin: 0 auto; width: 60%; font-family: Arial, Helvetica, sans-serif; } "
		"td { font-size: 1.2em; font-family: \"Times New Roman\", Times, Georgia, serif; } "
		"#details { width: 100%; text-align: center; } "
		"</style>"
	"</head>"
	"<body>"
	"<div id=\"page\">"
	"<h1>coldcast status page</h1>"
	"{% if status != \"\" %}<p>{{ status }}</p>{% endif %}"
	"<h3>now streaming: {{ path }}</h3>"
	"<p>"
		"icecast link being streamed to:<br>"
		"<audio controls=\"controls\" preload=\"none\"><source src=\"{{ proto }}://{{ host }}:{{ port }}{{ stream_path }}\" type=\"audio/{{ stream_format }}\"></audio>"
	"</p>"
	"<table id=\"details\">"
		"<tr><th>paused</th><th>track#</th><th>title</th><th>artist(s)</th><th>album</th><th>position</th></tr>"
		"<tr><td>{{ is_paused }}</td><td>{{ track }}</td><td>{% if mb_track %}<a href=\"https://musicbrainz.org/track/{{ mb_track }}\">{{ title }}</a>{% else %}{{ title }}{% endif %}</td><td>{{ artist }}</td><td>{{ album }}</td><td>{{ round(position, 2) }} / {{ round(duration, 2) }}</td></tr>"
	"</table>"
	"<p>"
		"<a href=\"/switch\">click to signal song switching</a><br><br>"
		"<a href=\"/pause\">click to signal stream pause toggling</a><br><br>"
		"<a href=\"/stop\">click to signal server stop</a><br><br>"
	"</p>"
	"</div>"
	"</body>"
"</html>";

#endif

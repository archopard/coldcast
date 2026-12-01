#ifndef HTML_DEFAULT_PAGES_HPP
#define HTML_DEFAULT_PAGES_HPP

static const char INDEX_PAGE_TEMPLATE[] = 
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		"<title>coldcast page</title>"
		"<meta charset=\"UTF-8\">"
		"<meta http-equiv=\"refresh\" content=\"5; url=/\">"
	"</head>"
	"<body>"
	"<h1>coldcast status page</h1>"
	"{% if status != \"\" %}<p>{{ status }}</p>{% endif %}"
	"<h3>now streaming: {{ path }}</h3>"
	"<p>"
		"stream paused: {{ is_paused }}<br>"
		"title: {{ title }}<br>"
		"artist: {{ artist }}<br>"
		"album: {{ album }}<br>"
		"track number: {{ track }}<br>"
		"position: {{ round(position, 2) }} / {{ round(duration, 2) }}<br>"
	"</p>"
	"<p>"
		"<a href=\"/switch\">click to signal song switching</a><br><br>"
		"<a href=\"/pause\">click to signal stream pause toggling</a><br><br>"
		"<a href=\"/stop\">click to signal server stop</a><br><br>"
	"</p>"
	"</body>"
"</html>";

#endif

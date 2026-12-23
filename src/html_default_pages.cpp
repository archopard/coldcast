//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#include "html_default_pages.hpp"

const char *MUSICBRAINZ_LOGO =
"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 25 28\">"
"<!-- this logo is copied and trimmed from https://static.metabrainz.org/MB/header-logo-1f7dc2a.svg -->"
"<defs><style>.a{fill:#ba478f;}.b{fill:#eb743b;}</style></defs>"
"<polygon class=\"a\" points=\"12 0 0 7 0 21 12 28 12 0\"/>"
"<polygon class=\"b\" points=\"13 0 25 7 25 21 13 28 13 0\"/>"
"</svg>";

const char *MAIN_JS =
"const params = new URLSearchParams(window.location.search);\n"
"const nextup_link = document.getElementById(\"see_entire_upcoming_list\");\n"
"const previously_link = document.getElementById(\"see_entire_previous_list\");\n"
"if (params.get(\"full_previous_list\") === \"1\" && nextup_link !== null) {\n"
"	nextup_link.href += \"&full_previous_list=1\";\n"
"}\n"
"if (params.get(\"full_upcoming_list\") === \"1\" && previously_link !== null) {\n"
"	previously_link.href += \"&full_upcoming_list=1\";\n"
"}\n"
"if (window.location.pathname === '/') {\n"
"	document.getElementById(\"refresh_toggler\").style.display = \"\";\n"
"	var can_refresh = true;\n"
"	function toggle_refresh(before) {\n"
"		if (before !== null) { can_refresh = before; }\n"
"		can_refresh = !can_refresh;\n"
"		document.querySelector(\"#warn_disabled_refresh\").innerHTML = can_refresh ? \"\" : \" (auto refresh disabled)\";\n"
"	}\n"
"	const audio = document.querySelector(\"#icecast_link\");\n"
"	if (audio !== null) {\n"
"		audio.addEventListener(\"play\", function() { toggle_refresh(true); });\n"
"		audio.addEventListener(\"pause\", function() { toggle_refresh(false); });\n"
"	}\n"
"	for (elem_a of document.querySelectorAll(\"a.admin_link\")) {\n"
"		elem_a.addEventListener(\"click\", function() { toggle_refresh(true); });\n"
"	}\n"
"	setInterval(function() { if (can_refresh) { window.location.reload(); } }, 5000);\n"
"}";

const char *MAIN_CSS =
"#page { margin: 0 auto; width: 65%; } "
"#page, #header { font-family: Arial, Helvetica, sans-serif; } "
"#header { width: 55%; background-color: #333; padding: 0.4em 22.5%; color: white; } "
"#navbar > a { color: white; } "
".danger_link, .danger_link > a { color: #f88; } "
"#header_flex { display: flex; justify-content: space-between; font-size: 1.3em; } "
"#footer { text-align: right; } "
"#controls { display: grid; grid-template-columns: auto auto auto; } "
"#controls > a { margin: 10px; } "
"body { margin: 0; }"
"td { font-size: 1.2em; font-family: \"Times New Roman\", Times, Georgia, serif; } "
".italic-serif { font-size: 1.15em; font-style: italic; font-family: \"Times New Roman\", Times, Georgia, serif; } "
".details { width: 100%; text-align: center; border: 2px solid black; border-radius: 1em; } "
".details_bottom_border > th, .details_bottom_border > td { border-bottom: 2px dotted black; } "
".details_previous { font-size: 0.75em; } "
".details_wanted_hover:nth-child(2n+3) { background-color: lightgray; } "
".details_wanted_hover:hover { background-color: #999; } "
".details_wanted_hover:target, .details_wanted_aqua { background-color: aqua; } "
".upcoming_previously { margin: 0 0.5em; } "
"@media (min-width: 1000px) { "
	"#upcoming_and_previously { display: flex; flex-direction: row; } "
	".upcoming_previously { flex: 1; } "
"} "
"img[src=\"/musicbrainz.svg\"] { width: 1em; height: 1em; vertical-align: middle; } "
".underlined { text-decoration: underline dotted 0.1em; } "
;

#define COMMON_HEAD(title) \
	"<title>" title "</title>" \
	"<meta charset=\"UTF-8\">" \
	"<link rel=\"stylesheet\" href=\"/main.css\">" \
	"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">" \
	"<link rel=\"preload\" href=\"/musicbrainz.svg\" as=\"image\" type=\"image/svg+xml\">"

#define COMMON_HEADER(navbar) \
	"<div id=\"header\">" \
		"<div id=\"header_flex\">" \
			"<span style=\"text-align: left\"><a href=\"/\" style=\"color: white\">coldcast</a> status page{% if tagline != \"\" %}<br><sup>{{ tagline }}</sup>{% endif %}</span>" \
			"<span style=\"text-align: right\">running for: {{ uptime }}<br><sup>running since: {{ launch_date }}</sup></span>" \
		"</div>" \
		"<div id=\"navbar\">" navbar " | <a href=\"/switch\" class=\"admin_link\">switch</a> | <a href=\"/pause\" class=\"admin_link\">pause/resume</a> | <a href=\"/repeat_current\" class=\"admin_link\">repeat current</a> (<a href=\"/repeat_current?now=1\" class=\"admin_link\">now</a>) | <span class=\"danger_link\"><a href=\"/stop?post_track=1\" class=\"admin_link\">stop stream gracefully</a> (<a href=\"/stop\" class=\"admin_link\">or right now</a>)</span></div>" \
	"</div>"

#define COMMON_FOOTER \
	"<div id=\"footer\" style=\"margin: 1.5em 0\">" \
		"stream by <a target=\"_blank\" href=\"https://github.com/archopard/coldcast\">coldcast v" VERSION "</a>. musicbrainz logo copied from <a href=\"https://static.metabrainz.org/MB/header-logo-1f7dc2a.svg\">here</a>." \
	"</div>"

#define FORMAT_SONGS_FROM_LIST(list, extra, class, id) \
	"{% for song in " list " %}" \
	"<tr class=\"" class " details_wanted_hover\" " id " >" \
		"<td>{% if song.mb_track != \"\" %}<a target=\"_blank\" href=\"https://musicbrainz.org/track/{{ song.mb_track }}\"><img src=\"/musicbrainz.svg\" alt=\"MB logo\"></a>{% endif %}</td>" \
		"{% if song.title == \"[no title]\" %}" \
			"<td colspan=\"4\" style=\"text-align: left; padding-left: 0.75em\"><code>{{ song.path }}</code></td>" \
		"{% else %}" \
			"<td>{{ song.track }}</td>" \
			"<td class=\"underlined\" title=\"Full path on server: {{ song.path }}\">{{ song.title }}</td>" \
			"<td>{{ song.artist }}</td>" \
			"<td>{{ song.album }}</td>" \
		"{% endif %}" \
		"<td>{{ song.duration }}</td>" \
		extra \
	"</tr>" \
	"{% endfor %}"

#define FORMAT_SONGS_FROM_LIST_SHORTER(list, firstlink, secondfield, class, id, qid) \
	"{% for song in " list " %}" \
	"<tr class=\"" class "\">" \
		"<td><a class=\"admin_link\" href=\"" firstlink "/{{ song." qid " }}\">go</a></td>" \
		secondfield \
		"{% if song.title == \"[no title]\" %}" \
			"<td colspan=\"2\" style=\"text-align: left; padding-left: 0.75em\"><code>{{ song.path }}</code></td>" \
		"{% else %}" \
			"<td style=\"text-decoration: underline dotted\" title=\"Full path on server: {{ song.path }}\">{{ song.title }}</td>" \
			"<td>{{ song.artist }}</td>" \
		"{% endif %}" \
		"<td><a href=\"/tracklist#tracklist_song_{{ song." id " }}\">go</a></td>" \
	"</tr>" \
	"{% endfor %}"

const char *FAILURE_TEMPLATE =
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		COMMON_HEAD("internal coldcast error")
	"</head>"
	"<body>"
	COMMON_HEADER("<a href=\"/\">index</a> | <a href=\"/tracklist\">tracklist</a>")
	"<div id=\"page\">"
	"<p style=\"font-weight: bold; color: red; font-size: 1.25em\">an exception was hit whilst rendering this request or page.</p>"
	"<p>error details:<br><pre style=\"padding: 1em; border: 2px dotted black\">{{ error_details }}</pre><p>"
	COMMON_FOOTER
	"</div>"
	"</body>"
"</html>";

const char *REDIRECT_TEMPLATE =
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		COMMON_HEAD("redirecting...")
		"<meta http-equiv=\"Refresh\" content=\"{{ redirect_seconds }}; URL={{ redirect_target }}\">"
	"</head>"
	"<body>"
	COMMON_HEADER("<a href=\"/\">index</a> | <a href=\"/tracklist\">tracklist</a>")
	"<div id=\"page\">"
	"<p style=\"font-weight: bold; font-size: 1.25em\">{{ redirect_status }} <a href=\"{{ redirect_target }}\">[click if impatient]</a></p>"
	"{% if exists(\"affected_song\") and affected_song %}"
	"<p style=\"font-size: 1.25em\">the song's details were:</p>"
	"<table class=\"details\">"
		"<tr id=\"details_headers\" class=\"details_bottom_border\"><th title=\"MusicBrainz\">MB*</th><th>track#</th><th style=\"width: 30%\">title</th><th style=\"width: 20%\">artist(s)</th><th style=\"width: 22.5%\">album</th><th>duration</th></tr>"
		FORMAT_SONGS_FROM_LIST("affected_song", "", "", "id=\"tracklist_song_{{ song.library_index }}\"")
	"</table>"
	"{% endif %}"
	COMMON_FOOTER
	"</div>"
	"</body>"
"</html>";

const char *TRACKLIST_TEMPLATE =
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		COMMON_HEAD("tracks of this coldcast server")
	"</head>"
	"<body>"
	COMMON_HEADER("<a href=\"/\">index</a> | <span style=\"font-weight: bold\">tracklist</span>")
	"<div id=\"page\">"
	"<p style=\"font-size: 1.25em\">this coldcast server has <span style=\"font-weight: bold\">{{ songs_length }}</span> track(s) ready to go.</p>"
	"<table class=\"details\">"
		"<tr id=\"details_headers\" class=\"details_bottom_border\"><th title=\"MusicBrainz\">MB*</th><th>track#</th><th style=\"width: 30%\">title</th><th style=\"width: 20%\">artist(s)</th><th style=\"width: 22.5%\">album</th><th>duration</th><th>enqueue</th></tr>"
		FORMAT_SONGS_FROM_LIST("songs", "<td><a href=\"/next_song/{{ song.library_index }}\">go</a></td>", "", "id=\"tracklist_song_{{ song.library_index }}\"")
	"</table>"
	COMMON_FOOTER
	"</div>"
	"<script src=\"/main.js\"></script>"
	"</body>"
"</html>";

const char *INDEX_PAGE_TEMPLATE =
"<!DOCTYPE html>"
"<html lang=\"en\">"
	"<head>"
		COMMON_HEAD("{% if is_premature %}coldcast is starting...{% else if title == \"[no title]\" %}coldcast is online{% else %}{{ quoted_title }} streaming on coldcast{% endif %}")
	"</head>"
	"<body>"
	COMMON_HEADER("<span style=\"font-weight: bold\">index</span> | <a href=\"/tracklist\">tracklist</a>")
	"<div id=\"page\">"
	"{% if status != \"\" %}<p>{{ status }}</p>{% endif %}"
	"{% if is_premature %}"
	"<p style=\"font-weight: bold; font-size: 1.25em\">the server is still starting...</p>"
	"{% else %}"
	"<p style=\"display: flex; justify-content: space-between; margin-bottom: 0.5em\">"
		"<span style=\"font-weight: bold; font-size: 1.25em\">now streaming (<a href=\"/tracklist{% if library_index > -1 %}#tracklist_song_{{ library_index }}{% endif %}\">out of {{ songs_length }} tracks</a>):</span>"
		"<span><a href=\"#\" id=\"refresh_toggler\" style=\"display: none\" onclick=\"toggle_refresh(null)\">toggle page auto refresh</a></span>"
	"</p>"
	"<table class=\"details\">"
		"<tr class=\"details_headers details_bottom_border\"><th style=\"width: 4%\" title=\"MusicBrainz\">MB*</th><th style=\"width: 5.5%\">track#</th><th style=\"width: 30%\">title</th><th style=\"width: 25%\">artist(s)</th><th style=\"width: 20%\">album</th><th style=\"width: 15.5%\">position</th></tr>"
		"<tr class=\"details_current\" style=\"background: linear-gradient(90deg, lightgray {{ progress_bar_left }}%, white {{ progress_bar_right }}%)\"><td>{% if mb_track %}<a target=\"_blank\" href=\"https://musicbrainz.org/track/{{ mb_track }}\"><img style=\"width: 1em; height: 1em; vertical-align: middle\" src=\"/musicbrainz.svg\" alt=\"MB logo\"></a>{% endif %}</td>{% if title == \"[no title]\" %}<td colspan=\"4\" style=\"text-align: left; padding-left: 0.75em\"><code>{{ path }}</code></td>{% else %}<td>{{ track }}</td><td class=\"underlined\" title=\"Full path on server: {{ path }}\">{{ title }}</td><td>{{ artist }}</td><td>{{ album }}</td>{% endif %}<td>{{ position }} / {{ duration }}</td></tr>"
	"</table>"
	"{% if is_paused or stop_post_track or will_repeat or next_song > -1 or connfails > 10 or about_to_jump %}"
	"<p style=\"margin-bottom: 0\">active notices:</p>"
	"<ul style=\"margin-top: 0\">"
		"{% if next_song > -1 %}<li>the song <a href=\"/tracklist#tracklist_song_{{ next_song }}\" class=\"italic-serif\">{{ next_song_title_quoted }}</a> by artist(s) <span class=\"italic-serif\">{{ next_song_details.artist }}</span> from <span class=\"italic-serif\">{{ next_song_details.album }}</span> will play next. <a class=\"admin_link\" href=\"/clear_next_song\">click here to not play this.</a></li>{% endif %}"
		"{% if will_repeat %}<li>the current song will repeat after it ends.</li>{% endif %}"
		"{% if about_to_jump %}<li>unless a repeat or specific play is planned above, the stream will jump to the given position in the queue. <a class=\"admin_link\" href=\"/clear_queue_jump\">click here to cancel.</a><br><a href=\"/tracklist#tracklist_song_{{ jump_details.library_index }}\" class=\"italic-serif\">{{ jump_details.title_quoted }}</a> by artist(s) <span class=\"italic-serif\">{{ jump_details.artist }}</span> from <span class=\"italic-serif\">{{ jump_details.album }}</span></li>{% endif %}"
		"{% if is_paused %}<li>the stream is currently paused.</li>{% endif %}"
		"{% if stop_post_track %}<li>the stream will stop after the current track finishes without being switched. <a href=\"/stop?dont_stop=1\" class=\"admin_link\">click here to not stop.</a></li>{% endif %}"
		"{% if connfails > 10 %}<li>connection to upstream Icecast is lost and {{ connfails }} attempts so far have failed. please inspect if Icecast is running.</li>{% endif %}"
	"</ul>"
	"{% endif %}"
	"<p style=\"display: flex; flex-flow: row wrap\">"
		"<span style=\"flex: 1\">listen to the stream right here{% if not stream_link %} (might be unreachable){% endif %}:<span id=\"warn_disabled_refresh\" style=\"color: gray\"><noscript> (won't auto refresh)</noscript></span></span>"
		"<audio id=\"icecast_link\" controls=\"controls\" preload=\"none\" style=\"flex: 3\"><source src=\"{% if stream_link %}{{ stream_link }}{% else %}{{ proto }}://{{ host }}:{{ port }}{{ stream_path }}{% endif %}\" type=\"audio/{{ stream_format }}\"></audio>"
	"</p>"
	"<br>"
	"<div id=\"upcoming_and_previously\">"
	"{% if upcoming_present %}"
	"<div class=\"upcoming_previously\">"
	"<p style=\"margin-bottom: 0.5em; font-style: italic\">next up:</p>"
	"<table class=\"details\">"
		"<tr class=\"details_headers details_bottom_border\"><th style=\"width: 5%\">drop</th><th style=\"width: 5%\">jump</th><th style=\"width: 45%\">title</th><th style=\"width: 40%\">artist(s)</th><th title=\"tracklist\">tl*</th></tr>"
		FORMAT_SONGS_FROM_LIST_SHORTER("upcoming", "/drop_upcoming", "<td><a class=\"admin_link\" href=\"/jump_here/{{ song.queue_index }}\">go</a> (<a class=\"admin_link\" href=\"/jump_here/{{ song.queue_index }}?delayed=1\" title=\"delayed\">d</a>)</td>", "details_previous {% if about_to_jump and song.queue_index == jump_index %}details_wanted_aqua{% else %}details_wanted_hover{% endif %}", "library_index", "queue_index")
	"</table>"
	"{% if trimmed_upcoming %}<div style=\"margin-top: 0.2em; text-align: right\"><a id=\"see_entire_upcoming_list\" style=\"color: gray\" href=\"?full_upcoming_list=1\">...click here to see the entire list.</a></div>{% endif %}"
	"</div>"
	"{% endif %}"
	"{% if more_present %}"
	"<div class=\"upcoming_previously\">"
	"<p style=\"margin-bottom: 0.5em; font-style: italic\">so far these tracks played here on coldcast:</p>"
	"<table class=\"details\">"
		"<tr class=\"details_headers details_bottom_border\"><th style=\"width: 5%\">replay</th><th style=\"width: 45%\">title</th><th style=\"width: 40%\">artist(s)</th><th>tracklist</th></tr>"
		FORMAT_SONGS_FROM_LIST_SHORTER("last_played", "/next_song", "", "details_previous details_wanted_hover", "library_index", "library_index")
	"</table>"
	"{% if trimmed_previous %}<div style=\"margin-top: 0.2em; text-align: right; color: gray\">...plus {{ last_played_count - 20 }} more. <a id=\"see_entire_previous_list\" style=\"color: gray\" href=\"?full_previous_list=1\">click here to see the entire list.</a></div>{% endif %}"
	"</div>"
	"{% endif %}"
	"</div>"
	"{% endif %}"
	COMMON_FOOTER
	"</div>"
	"<script src=\"/main.js\"></script>"
	"</body>"
"</html>";

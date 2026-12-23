//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unistd.h>
#include <sys/stat.h>

#include <samplerate.h>
#include <nlohmann/json.hpp>

#include "daemon.hpp"

void dblog(void *, int error, char *err) {
	std::cerr << "[err] SQLite Error: (" << error << ") " << err << std::endl;
}

bool Daemon::_global_stop_signalled = false;
bool Daemon::_global_post_track_stop_signalled = false;
bool Daemon::_global_pause_signalled = false;
bool Daemon::_global_switch_signalled = false;
bool Daemon::_global_repeat_signalled = false;
bool Daemon::_global_rewind_signalled = false;
bool Daemon::_global_dont_stop_signalled = false;
int Daemon::_pending_stop_signals = 0;

void Daemon::SignalHandler(int signumber) {
	_global_stop_signalled |= signumber == SIGTERM || (signumber == SIGINT && _global_post_track_stop_signalled);
	_global_post_track_stop_signalled |= signumber == SIGINT;
	if (_global_stop_signalled)
		_pending_stop_signals++;
	if (_pending_stop_signals > 2) {
		std::cerr << "[err] Detected multiple SIGINT/SIGTERM signals, exiting..." << std::endl;
		std::abort();
	}
	_global_switch_signalled |= signumber == SIGUSR1;
	_global_pause_signalled |= signumber == SIGUSR2;
}

Daemon::Daemon(std::string config_path, bool force_refresh) :
	_song_to_play_when_paused(std::nullopt),
	_acknowledged_post_track_stop(false),
	_http_thread(std::nullopt),
	_play_this_after_current_song(-1),
	_jump_at_this_queue(-1),
	_tracks_since_last_jingle(0),
	_playing_jingle(false),
	_jingle_library(nullptr),
	_jump_is_delayed_until_ending(false),
	_current_song_index(-1),
	_current_song(NULL),
	_current_pos(0.0),
	_song_representation_of_queue_jump(0),
	_writer_restart_needed(false),
	_connection_failures(0),
	_icy(nullptr),
	_is_running(0),
	_is_paused(0)
{
	nlohmann::json jsonfile = nlohmann::json::parse(std::ifstream(config_path));

	if (sqlite3_config(SQLITE_CONFIG_LOG, dblog, NULL) != SQLITE_OK)
		throw "SQLite database failed to open!";
	int sqret = sqlite3_open_v2(
		std::string(jsonfile["database"]).c_str(),
		&_db,
		SQLITE_OPEN_FULLMUTEX | SQLITE_OPEN_EXRESCODE
		| SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
		NULL
	);
	if (sqret != SQLITE_OK)
		throw "SQLite database failed to open!";
	if (sqlite3_busy_timeout(_db, 5000) != SQLITE_OK)
		throw "SQLite database failed to open!";
	create_song_table(_db);

#define GETJSONOPT(x) OPTSET(jsonfile.count(x) > 0, jsonfile[x])
#define GETJSONOPTBOOL(x) (jsonfile.count(x) ? !!jsonfile[x] : false)
	_respect_main_start_ends = GETJSONOPTBOOL("respect_main_start_ends");
	_respect_real_start_ends = GETJSONOPTBOOL("respect_real_start_ends");

	_only_energy_configured_songs = GETJSONOPTBOOL("only_energy_configured_songs");
	_treat_null_energy_as_0 = GETJSONOPTBOOL("treat_null_energy_as_0");
	_broadcast_database_metadata = GETJSONOPTBOOL("broadcast_database_metadata");
	_stream_is_https = GETJSONOPTBOOL("stream_is_over_https");
#if !defined(SHOUT_TLS) || !SHOUT_TLS
	if (_stream_is_https)
		throw "Linked libshout doesn't support HTTPS but config mandates an HTTPS stream. Please inspect your libshout installation.";
#endif
#define ENSUREFILL(s) if (_##s.empty()) throw "Config key " #s " is empty!"

	_host = jsonfile["host"];
	ENSUREFILL(host);
	_port = jsonfile["port"];
	if (_port < 1 || _port > 65535)
		throw "Port is invalid!";
	_user = GETJSONOPT("user");
	_http_port = GETJSONOPT("http_port");
	_http_admin_pass = GETJSONOPT("http_admin_pass");
	_pass = jsonfile["pass"];
	ENSUREFILL(pass);
	_path = jsonfile["path"];
	ENSUREFILL(path);
	_pidfile = GETJSONOPT("pidfile");
	_stream_name = jsonfile["stream_name"];
	ENSUREFILL(stream_name);
	_stream_desc = GETJSONOPT("stream_desc");
	_stream_url = GETJSONOPT("stream_url");
	_stream_genre = GETJSONOPT("stream_genre");
	_stream_lang = GETJSONOPT("stream_lang");
	_stream_public_link = GETJSONOPT("stream_public_link");
	_is_stream_public = GETJSONOPTBOOL("is_stream_public");
	_tagline = jsonfile.count("stream_tagline") ? jsonfile["stream_tagline"] : "";
	_stream_rate = jsonfile.count("stream_rate") ? (long)jsonfile["stream_rate"] : 48000;
	if (_stream_rate < 1200)
		throw "Denying improper stream sample rate!";

	_stream_fmt = Vorbis;
	_stream_fmt_sf = SF_FORMAT_OGG | SF_FORMAT_VORBIS;
	if (jsonfile.count("stream_fmt") > 0) {
		auto stream = jsonfile["stream_fmt"];
		if (stream == "vorbis") {
			_stream_fmt = Vorbis;
			_stream_fmt_sf = SF_FORMAT_OGG | SF_FORMAT_VORBIS;
		} else if (stream == "opus") {
			if (
				_stream_rate != 48000
				&& _stream_rate != 8000 && _stream_rate != 12000
				&& _stream_rate != 16000 && _stream_rate != 24000
			)
				throw "Opus only supports sample rates of 8k, 12k, 16k, 24k and 48k!";
			_stream_fmt = Opus;
			_stream_fmt_sf = SF_FORMAT_OGG | SF_FORMAT_OPUS;
		} else if (stream == "mp3") {
			_stream_fmt = MP3;
			_stream_fmt_sf = SF_FORMAT_MPEG | SF_FORMAT_MPEG_LAYER_III;
		} else
			throw "Unsupported stream format!";
	}

	if (GETJSONOPTBOOL("start_as_paused"))
		SignalPause();

	if (jsonfile.count("pause_jingle")) {
		try {
			std::filesystem::path real_path = std::filesystem::canonical(jsonfile["pause_jingle"]);
			double modified = get_last_modified_via_libc(real_path);
			_song_to_play_when_paused = std::optional{Song(real_path, _db, nullptr, force_refresh ? -2.0 : modified, ",;&/")};
			if ((*_song_to_play_when_paused).is_loaded())
				(*_song_to_play_when_paused).CommitToDB(_db, modified, nullptr);
			else
				throw "Song refused to load, see above.";
		} catch (const std::exception &err) {
			std::cerr << "[warn] Failed to load pause jingle path " << jsonfile["pause_jingle"] << ":" << err.what() << std::endl;
			return;
		} catch (const std::string &err) {
			std::cerr << "[warn] Failed to load pause jingle path " << jsonfile["pause_jingle"] << ":" << err << std::endl;
			return;
		}
	}

	std::cerr << "Scanning library..." << std::endl;
	std::vector<std::string> excluded_paths;
	std::vector<std::string> accepted_extensions = {
		".flac", ".ogg", ".opus", ".mp3",
		".m4a", ".wav", ".wv", ".aac",
		".mp2", ".aiff", ".alac"
	};
	if (jsonfile.count("accepted_extensions"))
		accepted_extensions = jsonfile["accepted_extensions"];
	if (jsonfile.count("excluded_paths"))
		excluded_paths = jsonfile["excluded_paths"];
	_library = new Library(
		_db,
		jsonfile.count("prevent_repeating_for") ? (long)jsonfile["prevent_repeating_for"] : -1,
		_only_energy_configured_songs,
		_treat_null_energy_as_0,
		jsonfile.count("max_energy_delta") ? std::abs((double)jsonfile["max_energy_delta"]) : 0.2,
		excluded_paths, accepted_extensions
	);
	_library->AddDirectories(jsonfile["libraries"], !GETJSONOPTBOOL("accept_bad_extensions"), force_refresh);

	if (jsonfile.count("jingles")) {
		_jingle_library = new Library(_db, -1, false, true, 1.0, {}, accepted_extensions);
		_jingle_library->AddDirectory(jsonfile["jingles"], !GETJSONOPTBOOL("accept_bad_extensions"), force_refresh);
		if (_jingle_library->songs().size() < 1) {
			std::cerr << "[warn] Defined jingle library has no suitable jingles; empty folder? Ignoring the folder and not playing any jingles." << std::endl;
			delete _jingle_library;
			_jingle_library = nullptr;
		} else {
			_jingle_library->PreflightChecks();
			_min_tracks_before_jingle = jsonfile.count("min_tracks_before_jingle") ? std::abs((long)jsonfile["min_tracks_before_jingle"]) : 3;
			_max_tracks_before_jingle = jsonfile.count("max_tracks_before_jingle") ? std::abs((long)jsonfile["max_tracks_before_jingle"]) : 8;
			if (_min_tracks_before_jingle > _max_tracks_before_jingle)
				throw "Minimum tracks before jingles is higher than maximum tracks. Did you set something clashing with the defaults (min:3, max:8)?";
			if (_max_tracks_before_jingle < 1)
				throw "Maximum tracks before jingles is less than one.";
		}
	}

	_library->PreflightChecks();
	_library->PrepareUpcomingTracks(100);

	std::cerr << "Config successfully parsed." << std::endl;
}

Daemon::~Daemon() {
	std::cerr << "Destroying daemon..." << std::endl;
	Stop();
	delete _library;
	if (_jingle_library)
		delete _jingle_library;
	sqlite3_close_v2(_db);
}

int Daemon::Reconnect() {
	// this will be used in the sndfile callback
	// so let's try to avoid sending exceptions outside
	try {
		if (_icy) {
			shout_close(_icy);
			shout_free(_icy);
		}
		_icy = shout_new();
		if (_icy == NULL)
			return 0;

#define DOSHOUT(what, ...) \
	if (shout_set_##what(_icy, __VA_ARGS__) != SHOUTERR_SUCCESS) { \
		std::cerr << "Failed to (re)connect to Icecast: " << shout_get_error(_icy) << std::endl; \
		return 0; \
	}
#define OPTSHOUT(field, ...) \
	if (field) { DOSHOUT(__VA_ARGS__, (*field).c_str()) }

		DOSHOUT(tls, _stream_is_https ? SHOUT_TLS_RFC2818 : SHOUT_TLS_DISABLED);
		DOSHOUT(host, _host.c_str());
		DOSHOUT(port, _port);
		OPTSHOUT(_user, user);
		DOSHOUT(password, _pass.c_str());
		DOSHOUT(mount, _path.c_str());
		DOSHOUT(content_format, _stream_fmt == MP3 ? SHOUT_FORMAT_MP3 : SHOUT_FORMAT_OGG, SHOUT_USAGE_AUDIO, NULL);
		DOSHOUT(meta, SHOUT_META_NAME, _stream_name.c_str());
		OPTSHOUT(_stream_desc, meta, SHOUT_META_DESCRIPTION);
		OPTSHOUT(_stream_url, meta, SHOUT_META_URL);
		OPTSHOUT(_stream_genre, meta, SHOUT_META_GENRE);
		OPTSHOUT(_stream_lang, content_language);
		DOSHOUT(public, _is_stream_public);

		if (shout_open(_icy) != SHOUTERR_SUCCESS) {
			std::cerr << "Failed to (re)connect to Icecast: " << shout_get_error(_icy) << std::endl;
			return 0;
		}
		return 1;
	} catch (...) {
		std::cerr << "Failed to (re)connect to Icecast: [unknown reason]" << std::endl;
		return 0;
	}
}

int Daemon::Start() {
	if (_is_running)
		return 1;

	if (_pidfile) {
		std::fstream pidfd{*_pidfile, pidfd.binary | pidfd.out | pidfd.trunc};
		if (!pidfd.is_open())
			throw "Failed to open configured pidfile!";
		pidfd << getpid() << std::endl;
	}

	_icy = NULL;
	if (!Reconnect())
		throw "Failed to connect!";

	std::signal(SIGINT, SignalHandler);
	std::signal(SIGTERM, SignalHandler);
	std::signal(SIGUSR1, SignalHandler);
	std::signal(SIGUSR2, SignalHandler);

	_launchedAt = std::chrono::system_clock::now();

	if (_http_port) {
		_http_thread = std::thread([this] { HTTPServerLoop(_tagline); });
	}

	_is_running = 1;
	return ServerLoop();
}

int Daemon::Stop() {
	if (!_is_running)
		return 1;

	if (_pidfile) {
		std::filesystem::remove(*_pidfile);
	}

	_global_stop_signalled = true;
	if (_http_thread) {
		_http_server_stop();
		(*_http_thread).join();
	}
	shout_close(_icy);
	shout_free(_icy);

	_is_running = 0;
	return 1;
}

int Daemon::TogglePause() {
	_is_paused = !_is_paused;
	std::cerr << (_is_paused ? "Stream paused." : "Stream resumed.") << std::endl;
	return 1;
}

void Daemon::SignalSwitch() {
	_global_switch_signalled = true;
}
void Daemon::SignalPause() {
	_global_pause_signalled = true;
}
void Daemon::SignalStop() {
	_global_stop_signalled = true;
}
void Daemon::SignalStopPostTrack(bool dont_stop) {
	_global_post_track_stop_signalled = !dont_stop;
	if (dont_stop) {
		_acknowledged_post_track_stop = false;
		_global_dont_stop_signalled = true;
	}
}
void Daemon::SignalRepeatCurrent() {
	_global_repeat_signalled = true;
}
void Daemon::SignalRepeatCurrentNow() {
	_global_rewind_signalled = true;
}
void Daemon::RequestThisSong(long index, bool wipe_upcoming) {
	_play_this_after_current_song = index;
	if (wipe_upcoming)
		_library->PrepareUpcomingTracks(100, true);
}

int Daemon::SendToIcecast(const void *audio, sf_count_t length) {
	if (_writer_restart_needed)
		return length;
	if (_global_stop_signalled)
		return length;
	int ret = shout_send(_icy, (const unsigned char*)audio, length);
	if (ret == SHOUTERR_SUCCESS) {
		int wanted_delay = shout_delay(_icy);
		if (wanted_delay > 1500) {
			std::cerr << "Libshout reports " << wanted_delay << "ms sleep request. Are we spamming song switches? Manually sleeping 750ms less..." << std::endl;
			std::this_thread::sleep_for(std::chrono::milliseconds(wanted_delay - 750));
		} else {
			shout_sync(_icy);
		}
		_connection_failures = 0;
		return length;
	}
	_connection_failures++;
	std::cerr << "Shout failed, reconnecting after 50ms: " << shout_get_error(_icy) << std::endl;
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	Reconnect();
	_writer_restart_needed = true;
	return length;
}

sf_count_t SndfileCallback(const void *audio, sf_count_t length, void *_classhand) {
	Daemon *hand = (Daemon*)_classhand;
	return hand->SendToIcecast(audio, length);
}
sf_count_t _tell(void*) {
	return 0;
}
sf_count_t _seek(sf_count_t, int, void*) {
	return 0;
}

#define COMMON_METADATA_FIELDS(mbTrackField) \
	std::string comment; \
	if (is_jingle) { \
		comment += "You're listening to " + quote(_stream_name); \
		if (_stream_url) \
			comment += " from " + quote(*_stream_url); \
		comment += "."; \
	} \
	if (!mbTrackField.empty()) { \
		if (!comment.empty()) \
			comment += "\n"; \
		comment += "https://musicbrainz.org/track/" + mbTrackField; \
	} \
	if (_acknowledged_post_track_stop) { \
		if (!comment.empty()) \
			comment += "\n\n"; \
		comment += "Warning: The stream will be ending after this track."; \
	} \
	writer.setString(SF_STR_COMMENT, comment.c_str())

void Daemon::CopyMetadataToWriter(std::string mbTrack, SndfileHandle &reader, SndfileHandle &writer, bool is_jingle) {
	const char *acc;
#define COPYSFILE(field) \
	if ((acc = reader.getString(SF_STR_##field))) \
		writer.setString(SF_STR_##field, acc); \
	else \
		writer.setString(SF_STR_##field, "")
	COPYSFILE(TITLE);
	COPYSFILE(ALBUM);
	COPYSFILE(ARTIST);
	COPYSFILE(DATE);
	COPYSFILE(TRACKNUMBER);

	COMMON_METADATA_FIELDS(mbTrack);
}

void Daemon::CopyDatabaseToWriter(Song &song, SndfileHandle &writer, bool is_jingle) {
#define COPYDB(field, dst) \
	if (song.field().empty()) \
		writer.setString(SF_STR_##dst, ""); \
	else \
		writer.setString(SF_STR_##dst, song.field().c_str())
	COPYDB(title, TITLE);
	COPYDB(album, ALBUM);
	COPYDB(origArtists, ARTIST);
	std::string year = song.date().empty() ? (song.year() == 0 ? "" : std::to_string(song.year())) : song.date();
	writer.setString(SF_STR_DATE, year.c_str());
	std::string track = std::to_string(song.track());
	if (song.track() != 0)
		writer.setString(SF_STR_TRACKNUMBER, track.c_str());

	COMMON_METADATA_FIELDS(song.mbReleaseInnerTrack());
}

#define MAX_FRAMES 16384

long resample(
	double *buffer,
	long length,
	long from,
	long to,
	long max_frames,
	long channels,
	int eof,
	SRC_STATE *engine
) {
	std::array<float, MAX_FRAMES> rate_input;
	std::array<float, MAX_FRAMES> rate_output;
	for (long n = 0; n < length * channels; n++)
		rate_input[n] = (float)buffer[n]; // thx libsamplerate
	SRC_DATA sampdata;
	sampdata.data_in = rate_input.data();
	sampdata.data_out = rate_output.data();
	sampdata.input_frames = length;
	sampdata.output_frames = max_frames;
	sampdata.end_of_input = eof;
	sampdata.src_ratio = (double)to / (double)from;
	int rate_error = src_process(engine, &sampdata);
	if (rate_error == 0) {
		// FIXME not all input frames can be consumed, this will skip them
		for (long n = 0; n < sampdata.output_frames_gen * channels; n++)
			buffer[n] = (double)rate_output[n];
		return sampdata.output_frames_gen;
	} else {
		std::cerr << "[err] Failed to process audio via libsamplerate, will send audio in wrong speed: " << src_strerror(rate_error) << std::endl;
		return length;
	}
}

void handleMonoToStereo(double *buffer, long frames) {
	for (long n = frames - 1; n >= 0; n--)
		buffer[2*n] = buffer[(2*n) + 1] = buffer[n];
}

int Daemon::ServerLoop() {
	// we are now interacting with the server

	SF_VIRTUAL_IO virtualsound;
	virtualsound.get_filelen = virtualsound.tell = _tell;
	virtualsound.read = nullptr;
	virtualsound.seek = _seek;
	virtualsound.write = SndfileCallback;

	double remainingRuntime = -1.0;
	_current_song_index = -1;
	_connection_failures = 0;
	bool monoToStereoNeeded = false;
	Song song;
	SndfileHandle reader;
	SndfileHandle writer;

	SndfileHandle jingle_reader;
	bool use_pause_jingle = false;
	bool redo_jingle_channels = false;
	long jingle_restart_remaining = 10;
	try {
		if (_song_to_play_when_paused) {
			jingle_reader = (*_song_to_play_when_paused).Open();
			use_pause_jingle = true;
			redo_jingle_channels = jingle_reader.channels() == 1;
		}
	} catch (...) {
		std::cerr << "[err] Failed to prepare pause jingle. Will stream silence when paused." << std::endl;
	}

	std::array<double, MAX_FRAMES> buffer;
	long available_frames = -1;
	long source_sample_rate = -1;
	long _target_sample_rate = _stream_rate;
	long target_sample_rate = _stream_rate;
	long frame_adjustment = 0;
	long framesToSkip = -1, _framesToSkip = -1;
	std::random_device dev;
	std::mt19937 _randeng(dev());
	std::uniform_real_distribution<> ditherer(-0.0003, 0.0003);
	std::uniform_int_distribution<long> do_a_jingle(0, 100);

	bool respect_main_start_ends;
	bool respect_real_start_ends;

	_jump_is_delayed_until_ending = false;

	int rate_error;
	SRC_STATE *rate_engine = NULL;

#define START_WRITER \
	writer = SndfileHandle( \
		virtualsound,\
		this, \
		SFM_WRITE, \
		_stream_fmt_sf, \
		monoToStereoNeeded ? 2 : reader.channels(), \
		target_sample_rate \
	); \
	int val = SF_BITRATE_MODE_CONSTANT; \
	writer.command(SFC_SET_BITRATE_MODE, &val, sizeof(val)); \
	if (_broadcast_database_metadata) { \
		CopyDatabaseToWriter(song, writer, _playing_jingle); \
	} else { \
		CopyMetadataToWriter(song.mbReleaseInnerTrack(), reader, writer, _playing_jingle); \
	}

	while (!_global_stop_signalled) {
		if (_acknowledged_post_track_stop && _current_song_index == -1)
			break;
		if (_global_post_track_stop_signalled) {
			if (!_acknowledged_post_track_stop) {
				_acknowledged_post_track_stop = true;
				std::cout << "Requested stream stop after current track. Send a signal again to stop now." << std::endl;
				if (_current_song_index != -1) {
					START_WRITER;
				}
			}
		}
		if (_global_dont_stop_signalled) {
			// SignalStopPostTrack set acknowledged_post_track_stop to false, so just report and call the macro
			_global_dont_stop_signalled = false;
			std::cout << "Scheduled stream stop is invalidated. The stream will go on." << std::endl;
			if (_current_song_index != -1) {
				START_WRITER;
			}
		}
		if (_global_pause_signalled) {
			TogglePause();
			_global_pause_signalled = false;
		}
		if (_global_switch_signalled) {
			std::cout << "Song switch requested." << std::endl;
			if (_global_post_track_stop_signalled)
				std::cout << "This will delay the active \"post track server halt\" until this new track ends." << std::endl;
			_current_song_index = -1;
			_global_switch_signalled = false;
		}
		if (_current_song_index == -1 || _global_rewind_signalled || (_jump_at_this_queue > -1 && !_jump_is_delayed_until_ending)) {
			long jump_point = _jump_at_this_queue + 1;
			if (rate_engine) {
				src_delete(rate_engine);
				rate_engine = NULL;
			}
			if (jump_point > 0) {
				_playing_jingle = false;
			}
			if (_playing_jingle) {
				_playing_jingle = _global_repeat_signalled || _global_rewind_signalled;
			} else if (_jingle_library != NULL && jump_point < 1) {
				_playing_jingle = _tracks_since_last_jingle >= _max_tracks_before_jingle;
				if (!_playing_jingle && _tracks_since_last_jingle >= _min_tracks_before_jingle) {
					_playing_jingle = (do_a_jingle(_randeng) < (30 + ((_tracks_since_last_jingle - _min_tracks_before_jingle) * 10)));
				}
			}
			while (true) {
				Library *thislib = _playing_jingle ? _jingle_library : _library;
				if (_global_rewind_signalled) {
					_global_rewind_signalled = false;
					std::cout << "Song rewind signalled." << std::endl;
					_current_song_index = _current_song_index > -1 ? _current_song_index : thislib->last_played()[0];
				} else if (_global_repeat_signalled) {
					if (jump_point > 0)
						_jump_is_delayed_until_ending = true;
					_current_song_index = thislib->last_played()[0];
				} else if (!_playing_jingle && _play_this_after_current_song > -1) {
					_library->ManualRecordNextSong(_play_this_after_current_song);
					_current_song_index = _play_this_after_current_song;
					_play_this_after_current_song = -1;
					if (jump_point > 0)
						_jump_is_delayed_until_ending = true;
				} else {
					if (jump_point > 0)
						_jump_is_delayed_until_ending = false;
					do {
						_current_song_index = thislib->GetNextSongIndex(false, jump_point < 2);
						jump_point--;
					} while (jump_point > 0);
					_jump_at_this_queue = -1;
				}

				_global_repeat_signalled = false;
				song = thislib->songs()[_current_song_index];
				try {
					reader = song.Open();
				} catch (...) {
					continue;
				}
				if (reader.channels() > 0)
					break;
			}
			if (_playing_jingle)
				_tracks_since_last_jingle = 0;
			else
				_tracks_since_last_jingle++;
			respect_real_start_ends = _respect_real_start_ends && !_playing_jingle;
			respect_main_start_ends = _respect_main_start_ends && !_playing_jingle;
			_current_song = &song;
			_current_pos = 0.0;
			_writer_restart_needed = false;
			remainingRuntime = -1.0;
			monoToStereoNeeded = reader.channels() == 1;
			available_frames = buffer.size() / (monoToStereoNeeded ? 2 : reader.channels());
			source_sample_rate = reader.samplerate();
			target_sample_rate = _target_sample_rate;
			frame_adjustment = 0;
			if (source_sample_rate != target_sample_rate) {
				// sample rate conversion is needed here
				rate_engine = src_new(SRC_SINC_MEDIUM_QUALITY, monoToStereoNeeded ? 2 : reader.channels(), &rate_error);
				if (rate_engine) {
					frame_adjustment = available_frames * (1 - (source_sample_rate * 0.9)/target_sample_rate);
					if (frame_adjustment < 0) {
						std::cerr << "[err/internal] Frame size adjustment came out negative. Will stream mismatching sample rates for this song. Report this (source: " << source_sample_rate << ", target: " << target_sample_rate << ")" << std::endl;
						src_delete(rate_engine);
						rate_engine = NULL;
						target_sample_rate = reader.samplerate();
					}
				} else {
					std::cerr << "[err] Failed to initialize libsamplerate engine, will stream mismatching sample rates for this song: " << src_strerror(rate_error) << std::endl;
					target_sample_rate = reader.samplerate();
				}
			}
			START_WRITER;
			double secondsToSkip = respect_main_start_ends ? song.mainStart() : (respect_real_start_ends ? song.realStart() : 0.0);
			if (secondsToSkip > 0.0)
				_framesToSkip = framesToSkip = secondsToSkip * source_sample_rate;
			sf_count_t ret;
			while (framesToSkip > 0) {
				ret = reader.readf(buffer.data(), framesToSkip > available_frames ? available_frames : framesToSkip);
				if (ret < 1) {
					std::cerr
						<< "[warn] Attempted to skip to the defined start point but start point is past the song's length." << std::endl
						<< "[warn] Start point: " << secondsToSkip << ", frames supposed to be skipped: " << _framesToSkip << std::endl
						<< "[warn] Song path: " << song.path() << std::endl;
					_current_song_index = -1;
					break;
				}
				_current_pos += (double)ret / reader.samplerate();
				framesToSkip -= ret;
			}
			if (_current_song_index == -1)
				continue;
			if (respect_main_start_ends && song.mainEnd() > 0.0) {
				remainingRuntime = song.mainEnd() - _current_pos;
			} else if (respect_real_start_ends && song.realEnd() > 0.0) {
				remainingRuntime = song.realEnd() - _current_pos;
			}

			std::cout << "[" << format_date_time(std::chrono::system_clock::now()) << "] Now streaming: [D" << song.dbRowid() << ", L" << _current_song_index;
			if (_playing_jingle)
				std::cout << "!jingle";
			std::cout << "] ";
			if (song.title() == "[no title]") {
				std::cout << song.path();
			} else {
				std::cout << quote(song.title()) << " by " << song.commaSepArtists() << ", from " << quote(song.album());
			}
			std::cout << std::endl;
		}
		sf_count_t ret, remaining;
		if (_is_paused) {
			// fill the buffer with either pause jingle or zeroes
			long framesToRead = available_frames;
			if (use_pause_jingle) {
				ret = jingle_reader.readf(buffer.data(), framesToRead);
				if (ret > 0) {
					jingle_restart_remaining = 10;
					if (redo_jingle_channels)
						handleMonoToStereo(buffer.data(), ret);
				} else if (jingle_restart_remaining == 0) {
					std::cerr << "[err] Failed to rewind pause jingle 10 times in a row. Will stream silence when paused from now on." << std::endl;
					use_pause_jingle = false;
				} else {
					jingle_restart_remaining--;
					try {
						jingle_reader = (*_song_to_play_when_paused).Open();
						redo_jingle_channels = jingle_reader.channels() == 1;
					} catch (...) {
						std::cerr << "[err] Failed to rewind pause jingle. Will stream silence when paused from now on." << std::endl;
						use_pause_jingle = false;
					}
				}
			}
			if (!use_pause_jingle) {
				for (long i = 0; i < 9600; i++)
					buffer[i] = 0;
				ret = 9600 / (monoToStereoNeeded ? 2 : reader.channels());
			}
		} else {
			long framesToRead = available_frames - frame_adjustment;
			double secondsToRead = (double)framesToRead / reader.samplerate();
			if (remainingRuntime > -1.0 && secondsToRead > remainingRuntime) {
				_current_song_index = -1;
				framesToRead = (remainingRuntime * reader.samplerate());
			}
			ret = reader.readf(buffer.data(), framesToRead);
			if (ret < 1) {
				_current_song_index = -1;
				continue;
			}
			if (monoToStereoNeeded) {
				handleMonoToStereo(buffer.data(), ret);
			}
			_current_pos += (double)ret / reader.samplerate();
			remainingRuntime -= (double)ret / reader.samplerate();
			if (rate_engine) {
				// oh no
				ret = resample(
					buffer.data(),
					ret,
					source_sample_rate,
					target_sample_rate,
					available_frames,
					(monoToStereoNeeded ? 2 : reader.channels()),
					ret < (available_frames - frame_adjustment),
					rate_engine
				);
			}
		}
		for (long i = 0; i < ret * (monoToStereoNeeded ? 2 : reader.channels()); i++) {
			if (i <= 0.990 && i >= -0.990)
				buffer[i] += ditherer(_randeng);
		}
		remaining = ret;
		sf_count_t offset = 0;
		while (remaining) {
			ret = writer.writef(buffer.data() + (offset * sizeof(double) * (monoToStereoNeeded ? 2 : reader.channels())), remaining);
			if (_writer_restart_needed) {
				// underlying shout connection got refreshed so we need to force the rewrite of current data at hand
				START_WRITER;
				_writer_restart_needed = false;
				continue;
			}
			if (ret < 0) {
				std::cerr << "Failed to read: " << writer.strError() << std::endl;
				_current_song_index = -1;
			}
			offset += ret;
			remaining -= ret;
		}
	}
	_pending_stop_signals = 0;

	if (rate_engine) {
		src_delete(rate_engine);
		rate_engine = NULL;
	}

	Stop();
	return 0;
}

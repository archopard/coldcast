#include <chrono>
#include <csignal>
#include <fstream>
#include <iostream>

#include <samplerate.h>
#include <nlohmann/json.hpp>

#include "daemon.hpp"

void dblog(void *_, int error, char *err) {
	(void)_;
	std::cerr << "[err] SQLite Error: (" << error << ") " << err << std::endl;
}

static bool global_stop_signalled = false;
static bool global_pause_signalled = false;
static bool global_switch_signalled = false;

void sighand(int signum) {
	if (signum == SIGINT || signum == SIGTERM) {
		global_stop_signalled = true;
	}
	if (signum == SIGUSR1) {
		global_switch_signalled = true;
	}
	if (signum == SIGUSR2) {
		global_pause_signalled = true;
	}
}

Daemon::Daemon(std::string config_path, bool force_refresh) :
	_http_thread(std::nullopt),
	// _http_server_stop(std::nullopt),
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

	char *sqerr = NULL;
	sqret = sqlite3_exec(
		_db,
		"CREATE TABLE IF NOT EXISTS song (\n"
		"	path TEXT NOT NULL,\n"
		"	title TEXT, album TEXT,\n"
		"	artists TEXT, commaSepArtists TEXT, origArtists TEXT,\n"
		"	track INTEGER, year INTEGER, date TEXT,\n"

		"	duration REAL, bitrate INTEGER,\n"
		"	sampleRate INTEGER, channels INTEGER,\n"

		"	mainStart REAL, realStart REAL,\n"
		"	mainEnd REAL, realEnd REAL,\n"
		"	energeticScore REAL,\n"

		"	musicBrainzAlbum TEXT,\n"
		"	musicBrainzAlbumArtists TEXT,\n"
		"	musicBrainzReleaseGroup TEXT,\n"
		"	musicBrainzReleaseInnerTrack TEXT,\n"
		"	musicBrainzArtists TEXT,\n"
		"	musicBrainzRecording TEXT,\n"
		"	musicBrainzWork TEXT,\n"

		"	lastModify REAL,\n"
		"	PRIMARY KEY (path)\n"
		")",
		NULL,
		NULL,
		&sqerr
	);
	if (sqret != SQLITE_OK)
		throw sqerr;

#define GETJSONOPT(x) OPTSET(jsonfile.count(x) > 0, jsonfile[x])
#define GETJSONOPTBOOL(x) (jsonfile.count(x) ? !!jsonfile[x] : false)
	_respect_main_start_ends = GETJSONOPTBOOL("respect_main_start_ends");
	_respect_real_start_ends = GETJSONOPTBOOL("respect_real_start_ends");

	_only_energy_configured_songs = GETJSONOPTBOOL("only_energy_configured_songs");
	_treat_null_energy_as_0 = GETJSONOPTBOOL("treat_null_energy_as_0");
	_broadcast_database_metadata = GETJSONOPTBOOL("broadcast_database_metadata");

	_host = jsonfile["host"];
	_port = jsonfile["port"];
	_user = GETJSONOPT("user");
	_http_port = GETJSONOPT("http_port");
	_pass = jsonfile["pass"];
	_path = jsonfile["path"];
	_stream_name = jsonfile["stream_name"];
	_stream_desc = GETJSONOPT("stream_desc");
	_stream_url = GETJSONOPT("stream_url");
	_stream_genre = GETJSONOPT("stream_genre");
	_stream_lang = GETJSONOPT("stream_lang");
	_stream_public_link = GETJSONOPT("stream_public_link");
	_stream_rate = jsonfile.count("stream_rate") ? (long)jsonfile["stream_rate"] : 48000;
	if (_stream_rate < 1200)
		throw "Denying improper stream sample rate!";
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
	} else {
		_stream_fmt = Vorbis;
		_stream_fmt_sf = SF_FORMAT_OGG | SF_FORMAT_VORBIS;
	}

	std::cerr << "Scanning library..." << std::endl;
	std::vector<std::string> excluded_paths;
	if (jsonfile.count("excluded_paths"))
		excluded_paths = jsonfile["excluded_paths"];
	_library = new Library(
		_db,
		jsonfile.count("prevent_repeating_for") ? (long)jsonfile["prevent_repeating_for"] : -1,
		_only_energy_configured_songs,
		_treat_null_energy_as_0,
		jsonfile.count("max_energy_delta") ? std::abs((double)jsonfile["max_energy_delta"]) : 0.2,
		excluded_paths
	);
	_library->AddDirectories(jsonfile["libraries"], !GETJSONOPTBOOL("accept_bad_extensions"), force_refresh);

	_library->PreflightChecks();

	std::cerr << "Config successfully parsed." << std::endl;
}

Daemon::~Daemon() {
	std::cerr << "Destroying daemon..." << std::endl;
	Stop();
	delete _library;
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

		DOSHOUT(host, _host.c_str());
		DOSHOUT(port, _port);
		if (_user) {
			DOSHOUT(user, (*_user).c_str());
		}
		DOSHOUT(password, _pass.c_str());
		DOSHOUT(mount, _path.c_str());
		DOSHOUT(content_format, _stream_fmt == MP3 ? SHOUT_FORMAT_MP3 : SHOUT_FORMAT_OGG, SHOUT_USAGE_AUDIO, NULL);
		DOSHOUT(meta, SHOUT_META_NAME, _stream_name.c_str());
		if (_stream_desc) {
			DOSHOUT(meta, SHOUT_META_DESCRIPTION, (*_stream_desc).c_str());
		}
		if (_stream_url) {
			DOSHOUT(meta, SHOUT_META_URL, (*_stream_url).c_str());
		}
		if (_stream_genre) {
			DOSHOUT(meta, SHOUT_META_GENRE, (*_stream_genre).c_str());
		}
		if (_stream_lang) {
			DOSHOUT(content_language, (*_stream_lang).c_str());
		}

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

	_icy = NULL;
	if (!Reconnect())
		throw "Failed to connect!";

	std::signal(SIGINT, sighand);
	std::signal(SIGTERM, sighand);
	std::signal(SIGUSR1, sighand);
	std::signal(SIGUSR2, sighand);

	if (_http_port) {
		_http_thread = std::thread([this] { HTTPServerLoop(); });
	}

	_is_running = 1;
	return ServerLoop();
}

int Daemon::Stop() {
	if (!_is_running)
		return 1;

	_stop_signalled = true;
	if (_http_thread) {
		_http_server->stop();
		(*_http_thread).join();
	}
	shout_close(_icy);
	shout_free(_icy);

	_is_running = 0;
	return 1;
}

int Daemon::Pause() {
	_is_paused = 1;
	std::cerr << "Stream paused." << std::endl;
	return 1;
}

int Daemon::Resume() {
	_is_paused = 0;
	std::cerr << "Stream resumed." << std::endl;
	return 1;
}

int Daemon::TogglePause() {
	_is_paused = !_is_paused;
	std::cerr << (_is_paused ? "Stream paused." : "Stream resumed.") << std::endl;
	return 1;
}

void Daemon::SignalSwitch() {
	global_switch_signalled = true;
}
void Daemon::SignalPause() {
	global_pause_signalled = true;
}
void Daemon::SignalStop() {
	_stop_signalled = true;
}

int Daemon::SendToIcecast(const void *audio, sf_count_t length) {
	if (_writer_restart_needed)
		return length;
	if (_stop_signalled)
		return length;
	int ret = shout_send(_icy, (const unsigned char*)audio, length);
	if (ret == SHOUTERR_SUCCESS) {
		shout_sync(_icy);
		return length;
	}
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
sf_count_t _tell(void *_) {
	(void)_;
	return 0;
}
sf_count_t _seek(sf_count_t _a, int _b, void *_) {
	(void)_a;
	(void)_b;
	(void)_;
	return 0;
}

void CopyMetadataToWriter(std::string mbTrack, SndfileHandle &reader, SndfileHandle &writer) {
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
	writer.setString(SF_STR_COMMENT, mbTrack.empty() ? "" : ("https://musicbrainz.org/track/" + mbTrack).c_str());
}

void CopyDatabaseToWriter(Song &song, SndfileHandle &writer) {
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
	writer.setString(SF_STR_COMMENT, song.mbReleaseInnerTrack().empty() ? "" : ("https://musicbrainz.org/track/" + song.mbReleaseInnerTrack()).c_str());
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
	long currentSong = -1;
	bool monoToStereoNeeded = false;
	Song song;
	SndfileHandle reader;
	SndfileHandle writer;

	std::array<double, MAX_FRAMES> buffer;
	long available_frames = -1;
	long source_sample_rate = -1;
	long _target_sample_rate = _stream_rate;
	long target_sample_rate = _stream_rate;
	long frame_adjustment = 0;
	std::random_device dev;
	std::mt19937 _randeng(dev());
	std::uniform_real_distribution<> ditherer(-0.0003, 0.0003);

	int rate_error;
	SRC_STATE *rate_engine = NULL;

	while (!_stop_signalled && !global_stop_signalled) {
		if (global_pause_signalled) {
			TogglePause();
			global_pause_signalled = false;
		}
		if (global_switch_signalled) {
			std::cout << "Song switch requested." << std::endl;
			currentSong = -1;
			global_switch_signalled = false;
		}
		if (currentSong == -1) {
			if (rate_engine) {
				src_delete(rate_engine);
			}
			while (true) {
				currentSong = _library->GetRandomSongIndex();
				song = _library->songs()[currentSong];
				try {
					reader = song.Open();
				} catch (...) {
					continue;
				}
				if (reader.channels() > 0)
					break;
			}
			_current_song = &song;
			_current_pos = 0.0;
			_writer_restart_needed = false;
			remainingRuntime = -1.0;
			monoToStereoNeeded = reader.channels() == 1;
			available_frames = buffer.size() / (monoToStereoNeeded ? 2 : reader.channels());
			source_sample_rate = reader.samplerate();
			target_sample_rate = _target_sample_rate;
			rate_engine = NULL;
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
			writer = SndfileHandle(
				virtualsound,
				this,
				SFM_WRITE,
				_stream_fmt_sf,
				monoToStereoNeeded ? 2 : reader.channels(),
				target_sample_rate
			);
			int val = SF_BITRATE_MODE_CONSTANT;
			writer.command(SFC_SET_BITRATE_MODE, &val, sizeof(val));
			if (_broadcast_database_metadata) {
				CopyDatabaseToWriter(song, writer);
			} else {
				CopyMetadataToWriter(song.mbReleaseInnerTrack(), reader, writer);
			}

			long framesToSkip = -1, _framesToSkip = -1;
			double secondsToSkip = 0.0;
			if (_respect_main_start_ends && song.mainStart() > 0.0) {
				secondsToSkip = song.mainStart();
				_framesToSkip = framesToSkip = song.mainStart() * source_sample_rate;
			} else if (_respect_real_start_ends && song.realStart() > 0.0) {
				secondsToSkip = song.realStart();
				_framesToSkip = framesToSkip = song.realStart() * source_sample_rate;
			}
			sf_count_t ret;
			while (framesToSkip > 0) {
				ret = reader.readf(buffer.data(), framesToSkip > available_frames ? available_frames : framesToSkip);
				if (ret < 1) {
					std::cerr
						<< "[warn] Attempted to skip to the defined start point but start point is past the song's length." << std::endl
						<< "[warn] Start point: " << secondsToSkip << ", frames supposed to be skipped: " << _framesToSkip << std::endl
						<< "[warn] Song path: " << song.path() << std::endl;
					currentSong = -1;
					break;
				}
				_current_pos += (double)ret / reader.samplerate();
				framesToSkip -= ret;
			}
			if (currentSong == -1)
				continue;
			if (_respect_main_start_ends && song.mainEnd() > 0.0) {
				remainingRuntime = song.mainEnd() - _current_pos;
			} else if (_respect_real_start_ends && song.realEnd() > 0.0) {
				remainingRuntime = song.realEnd() - _current_pos;
			}

			std::cout << "Now streaming: [" << song.dbRowid() << "] ";
			if (song.title() == "[no title]") {
				std::cout << song.path();
			} else {
				nlohmann::json title = song.title();
				nlohmann::json album = song.album();
				std::cout << title.dump() << " by " << song.commaSepArtists() << ", from " << album.dump();
			}
			std::cout << std::endl;
		}
		sf_count_t ret;
		double *output_buffer;
		long output_length;
		bool haltPostSend = false;
		if (_is_paused) {
			// fill the buffer with zeroes
			// 100ms for 48k2ch streams, about the same for 44.1k ones
			for (long i = 0; i < 9600; i++)
				buffer[i] = ditherer(_randeng);
			ret = 9600 / (monoToStereoNeeded ? 2 : reader.channels());
			output_buffer = buffer.data();
			output_length = ret;
		} else {
			long framesToRead = available_frames - frame_adjustment;
			double secondsToRead = (double)framesToRead / reader.samplerate();
			if (remainingRuntime > -1.0 && secondsToRead > remainingRuntime) {
				haltPostSend = true;
				framesToRead = (remainingRuntime * reader.samplerate());
			}
			ret = reader.readf(buffer.data(), framesToRead);
			if (ret < 1) {
				currentSong = -1;
				continue;
			}
			if (monoToStereoNeeded) {
				handleMonoToStereo(buffer.data(), ret);
			}
			output_buffer = buffer.data();
			output_length = ret;
			_current_pos += (double)ret / reader.samplerate();
			remainingRuntime -= (double)ret / reader.samplerate();
			for (long i = 0; i < ret * (monoToStereoNeeded ? 2 : reader.channels()); i++) {
				if (i >= 0.990f || i <= -0.990f)
					continue;
				buffer[i] += ditherer(_randeng);
			}
			if (rate_engine) {
				// oh no
				output_length = resample(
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
		sf_count_t offset = 0;
		sf_count_t remaining = output_length;
		while (remaining) {
			ret = writer.writef(output_buffer + (offset * sizeof(double) * (monoToStereoNeeded ? 2 : reader.channels())), remaining);
			if (_writer_restart_needed) {
				// underlying shout connection got refreshed so we need to force the rewrite of current data at hand
				writer = SndfileHandle(
					virtualsound,
					this,
					SFM_WRITE,
					_stream_fmt_sf,
					monoToStereoNeeded ? 2 : reader.channels(),
					target_sample_rate
				);
				int val = SF_BITRATE_MODE_CONSTANT;
				writer.command(SFC_SET_BITRATE_MODE, &val, sizeof(val));
				if (_broadcast_database_metadata) {
					CopyDatabaseToWriter(song, writer);
				} else {
					CopyMetadataToWriter(song.mbReleaseInnerTrack(), reader, writer);
				}
				_writer_restart_needed = false;
				continue;
			}
			if (ret < 0) {
				std::cerr << "Failed to read: " << writer.strError() << std::endl;
				currentSong = -1;
			}
			offset += ret;
			remaining -= ret;
		}
		if (haltPostSend) {
			currentSong = -1;
		}
	}

	Stop();
	return 0;
}

#include <cstring>
#include <iostream>
#include <filesystem>
#include <taglib/fileref.h>

#include "song.hpp"

std::vector<std::string> split_by_char(std::string str, std::string delims) {
	if (delims == "") {
		return { str };
	}

	std::vector out = { std::string() };
	bool no_white = false;
	for (auto chr : str) {
		if (delims.find(chr) != std::string::npos) {
			std::string last = out.back();
			while (std::isspace(last.back())) {
				last.erase(last.end() - 1);
			}
			out.back() = last;
			out.push_back(std::string());
			no_white = true;
			continue;
		}
		if (std::isspace(chr) && no_white)
			continue;
		no_white = false;
		out.back() += chr;
	}
	return out;
}

std::string emptyelse(std::string str, std::string fallback) {
	if (str.empty())
		return fallback;
	return str;
}

void Song::LoadDetails(std::string artist_splitters) {
	_is_loaded = false;

	TagLib::FileRef fileref(_path.c_str());
	TagLib::AudioProperties* audioprops = fileref.audioProperties();
	if (audioprops == nullptr) {
		std::cerr << "[warn] Failed to load song file: " << _path << std::endl;
		return;
	}

	_duration = (float)audioprops->lengthInMilliseconds() / 1000.0;
	_bitrate = audioprops->bitrate();
	_sampleRate = audioprops->sampleRate();
	_channels = audioprops->channels();
	if (_channels < 1 || _sampleRate < 1 || _duration < 0.01f) {
		std::cerr << "[warn] Refusing to load song with unknown channels, sample rate or duration: " << _path << std::endl;
		return;
	}

	TagLib::Tag* tag = fileref.tag();

	_artists = split_by_char(emptyelse(tag->artist().to8Bit(true), "[no artist]"), artist_splitters);
	_title = emptyelse(tag->title().to8Bit(true), "[no title]");
	_album = emptyelse(tag->album().to8Bit(true), "[no album]");

	_track = tag->track();
	_year = tag->year();

	_is_loaded = true;
}

Song::Song(const char *path, std::string artist_splitters) :
	_path(std::string(path)),
	_is_loaded(false)
{
	LoadDetails(artist_splitters);
}

Song::Song(const std::string path, std::string artist_splitters) :
	_path(path),
	_is_loaded(false)
{
	LoadDetails(artist_splitters);
}

void Song::Load(const char *path, std::string artist_splitters) {
	_path = std::string(path);
	LoadDetails(artist_splitters);
}

void Song::Load(const std::string path, std::string artist_splitters) {
	_path = path;
	LoadDetails(artist_splitters);
}

void Library::RefreshPath(std::string path) {
	const std::filesystem::path libpath{path};
	if (!libpath.is_absolute()) {
		std::cerr << "[warn] Ignoring non-absolute path: " << path << std::endl;
		return;
	}
	for (auto const &entry : std::filesystem::recursive_directory_iterator{libpath}) {
		if (!entry.is_regular_file())
			continue;

		std::filesystem::path path = entry.path();
		std::filesystem::path real_path;
		try {
			real_path = std::filesystem::canonical(path);
		} catch (const std::exception &err) {
			std::cerr << "[warn] Failed to resolve song path " << path << ":" << err.what() << std::endl;
			continue;
		}
		Song song(real_path, _artist_splitters);
		if (!song.is_loaded())
			continue;

		auto known_index = _known_song_paths.find(real_path);
		if (known_index == _known_song_paths.end()) {
			_known_song_paths[real_path] = _songs.size();
			_songs.push_back(song);
		} else {
			_songs[known_index->second] = song;
		}
	}
}

void Library::AddDirectory(std::string path) {
	_paths.push_back(path);
	RefreshPath(path);
}

void Library::Refresh() {
	for (auto path : _paths)
		RefreshPath(path);
}

Library::Library(std::vector<std::string> paths, std::string artist_splitters) :
	_artist_splitters(artist_splitters)
{
	for (auto path : paths)
		AddDirectory(path);
}

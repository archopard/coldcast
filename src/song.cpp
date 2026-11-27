#include <cstring>
#include <iostream>
#include <filesystem>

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

void Song::LoadDetails(std::string artist_splitters) {
	TagLib::FileRef _fref = TagLib::FileRef(_path.c_str());
	TagLib::AudioProperties* _audio = _fref.audioProperties();
	if (_audio == nullptr) {
		std::cerr << "[warn] Failed to load song file: " << _path << std::endl;
		return;
	}

	TagLib::Tag* _tag = _fref.tag();

	_duration = (float)_audio->lengthInMilliseconds() / 1000.0;
	_artists = split_by_char(_tag->artist().to8Bit(true), artist_splitters);

	_title = _tag->title().to8Bit(true);
	_album = _tag->album().to8Bit(true);

	_track = _tag->track();
	_year = _tag->year();

	_bitrate = _audio->bitrate();
	_sampleRate = _audio->sampleRate();
	_channels = _audio->channels();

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


void Library::RefreshPath(std::string path) {
	const std::filesystem::path libpath{path};
	if (!libpath.is_absolute()) {
		std::cerr << "[warn] Ignoring non-absolute path: " << path << std::endl;
		return;
	}
	for (auto const &entry : std::filesystem::recursive_directory_iterator{libpath}) {
		if (!entry.is_regular_file())
			continue;
		Song song(entry.path(), _artist_splitters);
		if (!song.is_loaded())
			continue;
		_songs.push_back(song);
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

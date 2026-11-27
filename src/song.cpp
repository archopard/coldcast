#include "song.hpp"
#include <iostream>

void Song::LoadDetails() {
	_fref = TagLib::FileRef(_path.c_str());
	_audio = _fref.audioProperties();
	if (_audio == nullptr) {
		std::cerr << "Failed to load song file: " << _path << std::endl;
		return;
	}

	_tag = _fref.tag();
	_duration = (float)_audio->lengthInMilliseconds() / 1000.0;

	_is_loaded = true;
}

Song::Song(const char *path) :
	_path(std::string(path)),
	_is_loaded(false)
{
	LoadDetails();
}

Song::Song(const std::string path) :
	_path(path),
	_is_loaded(false)
{
	LoadDetails();
}

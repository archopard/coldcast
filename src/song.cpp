#include "song.hpp"
#include <iostream>

void Song::LoadDetails() {
}

Song::Song(const char *path) :
	_path(std::string(path))
{
	LoadDetails();
}

Song::Song(const std::string path) :
	_path(path)
{
	LoadDetails();
}

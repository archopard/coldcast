#ifndef SONG_HPP
#define SONG_HPP

#include <string>
#include <vector>
#include <taglib/fileref.h>

class Song {
	public:
		Song(const char *path, std::string artist_splitters = "");
		Song(const std::string path, std::string artist_splitters = "");

#define PROTO(type, field) type field() const { return _##field; }
#define VPROTO(type, field) PROTO(const std::vector<type>&, field)
#define TPROTO(type, field) type field() const { return _tag->field(); }
#define TAPROTO(type, field) type field() const { return _audio->field(); }
#define TCPROTO(type, field, conv) type field() const { return _tag->field().conv; }
		PROTO(bool, is_loaded);
		PROTO(std::string, path)

		TCPROTO(std::string, title, to8Bit(true))
		VPROTO(std::string, artists)
		TCPROTO(std::string, album, to8Bit(true))
		TPROTO(unsigned int, track)
		TPROTO(unsigned int, year)
		PROTO(float, duration)
		TAPROTO(int, bitrate)
		TAPROTO(int, sampleRate)
		TAPROTO(int, channels)

	private:
		bool _is_loaded;

		TagLib::FileRef _fref;
		TagLib::Tag* _tag;
		TagLib::AudioProperties* _audio;

		std::string _path;
		std::vector<std::string> _artists;
		float _duration;

		void LoadDetails(std::string artist_splitters);
};

class Library {
	public:
		Library(std::vector<std::string> paths, std::string artist_splitters = "");
		void AddDirectory(std::string);
		void RefreshPath(std::string);
		void Refresh();

		VPROTO(std::string, paths);
		VPROTO(Song, songs);

	private:
		std::string _artist_splitters;
		std::vector<std::string> _paths;
		std::vector<Song> _songs;
};
#endif

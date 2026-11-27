#ifndef SONG_HPP
#define SONG_HPP

#include <string>
#include <vector>
#include <taglib/fileref.h>

class Song {
	public:
		Song(const char *path);
		Song(const std::string path);

#define PROTO(type, field) type field() { return _##field; }
#define VPROTO(type, field) std::vector<type> field() { return std::vector(_##field); }
#define TPROTO(type, field) type field() { return _tag->field(); }
#define TAPROTO(type, field) type field() { return _audio->field(); }
#define TCPROTO(type, field, conv) type field() { return _tag->field().conv; }
		PROTO(bool, is_loaded);
		PROTO(std::string, path)

		TCPROTO(std::string, title, to8Bit(true))
		// VPROTO(std::string, artists)
		TCPROTO(std::string, album, to8Bit(true))
		TPROTO(unsigned int, track)
		TPROTO(unsigned int, year)
		PROTO(float, duration)
		TAPROTO(int, bitrate)
		TAPROTO(int, sampleRate)
		TAPROTO(int, channels)
		// std::vector<std::string> artists();

	private:
		bool _is_loaded;

		TagLib::FileRef _fref;
		TagLib::Tag* _tag;
		TagLib::AudioProperties* _audio;

		std::string _path;
		std::vector<std::string> _artists;
		long _disc;

		float _duration;
		float _bitrate;
		long _sample_rate;
		long _channels;

		void LoadDetails();
};

#endif

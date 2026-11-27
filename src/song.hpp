#ifndef SONG_HPP
#define SONG_HPP

#include <string>
#include <vector>

class Song {
	public:
		Song(const char *path);
		Song(const std::string path);

#define PROTO(type, field) type field() { return _##field; }
#define VPROTO(type, field) std::vector<type> field() { return std::vector(_##field); }
		PROTO(std::string, path)
		PROTO(std::string, title)
		VPROTO(std::string, artists)
		PROTO(std::string, album)
		PROTO(long, disc)
		PROTO(long, track)
		PROTO(float, duration)
		PROTO(float, bitrate)
		PROTO(long, sample_rate)
		PROTO(long, channels)

	private:
		std::string _path;
		std::string _title;
		std::vector<std::string> _artists;
		std::string _album;
		long _disc;
		long _track;

		float _duration;
		float _bitrate;
		long _sample_rate;
		long _channels;

		void LoadDetails();
};

#endif

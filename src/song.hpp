#ifndef SONG_HPP
#define SONG_HPP

#include <string>
#include <vector>
#include <optional>

#include <sqlite3.h>
#include <sndfile.hh>
#include <taglib/fileref.h>

#include "util.hpp"

class MusicBrainzData {
	public:
		MusicBrainzData(TagLib::FileRef &file);

		PROTO(bool, isLoaded);

		VPROTO(std::string, albumArtists);
		PROTO(std::string, album);
		VPROTO(std::string, artists);
		PROTO(std::string, releaseGroup);
		PROTO(std::string, releaseInnerTrack);
		PROTO(std::string, recording);
		PROTO(std::string, work);
	private:
		bool _isLoaded;

		// MUSICBRAINZ_ALBUMARTISTID
		// sort via ALBUMARTISTSORT (but can fail with albums like "Me feat. my friend")
		std::vector<std::string> _albumArtists;
		// MUSICBRAINZ_ALBUMID
		std::string _album;
		// MUSICBRAINZ_ARTISTID
		// sort via ARTISTSORT (but can fail with tracks like "Me feat. my friend")
		std::vector<std::string> _artists;
		// MUSICBRAINZ_RELEASEGROUPID
		std::string _releaseGroup;
		// MUSICBRAINZ_RELEASETRACKID
		// https://mb.org/track/{mbid} redirects to /release/{album}#{track}
		std::string _releaseInnerTrack;
		// MUSICBRAINZ_TRACKID
		std::string _recording;
		// MUSICBRAINZ_WORKID
		std::string _work;
};

class Song {
	public:
		Song() :
			_is_loaded(false),
			_artist_splitters(",;&/"),
			_musicbrainz(std::nullopt) {}
		Song(
			const char *path,
			std::string artist_splitters = ",;&/"
		);
		Song(
			const std::string path,
			std::string artist_splitters = ",;&/"
		);
		Song(
			const char *path,
			sqlite3 *db,
			sqlite3_stmt *song_existence_check,
			double cached_modify,
			std::string artist_splitters = ",;&/"
		);
		Song(
			const std::string path,
			sqlite3 *db,
			sqlite3_stmt *song_existence_check,
			double cached_modify,
			std::string artist_splitters = ",;&/"
		);
		void Load(const char *path);
		void Load(const std::string path);

		SndfileHandle Open();

		void CommitToDB(sqlite3 *db, double lastModify, sqlite3_stmt *song_insertion);

		PROTO(bool, is_loaded);
		PROTO(std::string, path)

		PROTO(std::string, title)
		VPROTO(std::string, artists)
		PROTO(std::string, origArtists)
		PROTO(std::string, commaSepArtists)
		PROTO(std::string, album)
		PROTO(unsigned int, track)
		PROTO(unsigned int, year)
		PROTO(double, duration)
		PROTO(int, bitrate)
		PROTO(int, sampleRate)
		PROTO(int, channels)

		PROTO(double, mainStart);
		PROTO(double, realStart);
		PROTO(double, mainEnd);
		PROTO(double, realEnd);
		PROTO(double, lastModify);
	private:
		bool _is_loaded;

		std::string _path;

		std::string _title;
		std::vector<std::string> _artists;
		std::string _commaSepArtists;
		std::string _origArtists;
		std::string _album;
		unsigned int _track;
		unsigned int _year;

		std::optional<MusicBrainzData> _musicbrainz;

		double _duration;
		int _bitrate;
		int _sampleRate;
		int _channels;

		double _mainStart;
		double _realStart;
		double _mainEnd;
		double _realEnd;
		double _lastModify;

		bool _fromDB;

		std::string _artist_splitters;
		void LoadDetails();
		void LoadDetailsFromDB(
			sqlite3 *db,
			sqlite3_stmt *song_existence_check,
			double modify_check
		);
};

#endif

//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#ifndef SONG_HPP
#define SONG_HPP

#include <string>
#include <vector>
#include <optional>

#include <sqlite3.h>
#include <sndfile.hh>
#include <taglib/fileref.h>

#include "util.hpp"

class Song {
	public:
		Song() :
			_is_loaded(false),
			_energeticScore(std::nullopt),
			_artist_splitters(",;&/") {}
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
		PROTO(std::string, date)
		PROTO(double, duration)
		PROTO(int, bitrate)
		PROTO(int, sampleRate)
		PROTO(int, channels)

		VPROTO(std::string, mbAlbumArtists);
		PROTO(std::string, mbAlbum);
		VPROTO(std::string, mbArtists);
		PROTO(std::string, mbReleaseGroup);
		PROTO(std::string, mbReleaseInnerTrack);
		PROTO(std::string, mbRecording);
		PROTO(std::string, mbWork);

		PROTO(double, mainStart);
		PROTO(double, realStart);
		PROTO(double, mainEnd);
		PROTO(double, realEnd);
		PROTO(double, lastModify);
		SETPROTO(double, selectionScore);
		OSETPROTO(double, energeticScore);

		PROTO(int, dbRowid);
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
		std::string _date;

		// MUSICBRAINZ_ALBUMARTISTID
		// sort via ALBUMARTISTSORT (but can fail with albums like "Me feat. my friend")
		std::vector<std::string> _mbAlbumArtists;
		// MUSICBRAINZ_ALBUMID
		std::string _mbAlbum;
		// MUSICBRAINZ_ARTISTID
		// sort via ARTISTSORT (but can fail with tracks like "Me feat. my friend")
		std::vector<std::string> _mbArtists;
		// MUSICBRAINZ_RELEASEGROUPID
		std::string _mbReleaseGroup;
		// MUSICBRAINZ_RELEASETRACKID
		// https://mb.org/track/{mbid} redirects to /release/{album}#{track}
		std::string _mbReleaseInnerTrack;
		// MUSICBRAINZ_TRACKID
		std::string _mbRecording;
		// MUSICBRAINZ_WORKID
		std::string _mbWork;


		double _duration;
		int _bitrate;
		int _sampleRate;
		int _channels;

		double _mainStart;
		double _realStart;
		double _mainEnd;
		double _realEnd;
		double _lastModify;
		double _selectionScore;

		// a value of inclusive range [-1.0, +1.0]
		// closer to -1.0 is slow calm moody songs
		// closer to +1.0 is stuff like https://youtu.be/51tMCy8vhSM
		std::optional<double> _energeticScore;

		bool _fromDB;
		int _dbRowid;

		std::string _artist_splitters;
		void LoadDetails();
		void LoadDetailsFromDB(
			sqlite3 *db,
			sqlite3_stmt *song_existence_check,
			double modify_check
		);
};

#endif

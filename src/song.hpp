#ifndef SONG_HPP
#define SONG_HPP

#include <deque>
#include <random>
#include <string>
#include <vector>
#include <filesystem>
#include <unordered_map>

#include <sqlite3.h>
#include <sndfile.hh>

#include "util.hpp"

class Song {
	public:
		Song() :
			_is_loaded(false),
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

class Library {
	public:
		Library(
			sqlite3 *db,
			long prevent_repating_for,
			std::vector<std::string> excluded_paths,
			std::string artist_splitters = ",;&/"
		);
		~Library();

		void AddDirectories(
			std::vector<std::string> paths,
			bool ignore_bad_extensions = true,
			bool force_refresh = false
		);
		void AddDirectory(
			std::string dir,
			bool ignore_bad_extensions = true,
			bool force_refresh = false
		);
		void RefreshPath(
			std::string dir,
			bool ignore_bad_extensions = true,
			bool force_refresh = false
		);
		void Refresh(bool force_refresh = false);
		long GetRandomSongIndex();

		PROTO(long, prevent_repating_for);
		VPROTO(std::string, excluded_paths);
		VPROTO(std::string, paths);
		VPROTO(Song, songs);

	private:
		std::string _artist_splitters;
		std::vector<std::string> _paths;
		std::vector<std::string> _excluded_paths;
		std::vector<Song> _songs;
		std::unordered_map<std::string, long> _known_song_paths;

		sqlite3 *_db;

		long _prevent_repating_for;
		bool _unrepeat_underrun_reported;
		std::deque<long> _last_played;

		std::mt19937 _randeng;
		sqlite3_stmt *_song_insertion;
		sqlite3_stmt *_song_existence_check;
		void _ProcessFile(
			const std::filesystem::directory_entry &entry,
			bool dont_exclude,
			bool ignore_bad_extensions,
			bool force_refresh
		);
};
#endif

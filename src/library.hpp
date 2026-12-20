//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#ifndef LIBRARY_HPP
#define LIBRARY_HPP

#include <deque>
#include <random>
#include <filesystem>
#include <unordered_map>

#include "song.hpp"

class Library {
	public:
		Library(
			sqlite3 *db,
			long prevent_repeating_for,
			bool only_energy_configured_songs,
			bool treat_null_energy_as_0,
			double max_energy_delta,
			std::vector<std::string> excluded_paths,
			std::vector<std::string> accepted_extensions = {
				".flac", ".ogg", ".opus", ".mp3",
				".m4a", ".wav", ".wv", ".aac",
				".mp2", ".aiff", ".alac"
			},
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

		void PreflightChecks();
		void PrepareUpcomingTracks(long number, bool wipe_queue = false);

		bool DropUpcomingTrack(long index);

		long GetNextSongIndex(bool ignore_upcoming = false, bool record_as_played = true);
		void ManualRecordNextSong(long index);

		PROTO(long, prevent_repeating_for);
		VPROTO(std::string, excluded_paths);
		VPROTO(std::string, paths);
		VPROTO(Song, songs);
		PROTO(const std::deque<long>&, last_played)
		PROTO(const std::deque<long>&, upcoming_songs)

	private:
		std::string _artist_splitters;
		std::vector<std::string> _paths;
		std::vector<std::string> _excluded_paths;
		std::vector<std::string> _accepted_extensions;
		std::vector<Song> _songs;
		std::unordered_map<std::string, long> _known_song_paths;

		sqlite3 *_db;
		Song _empty_song;

		long _prevent_repeating_for;
		std::deque<long> _last_played;
		std::deque<long> _upcoming_songs;

		std::unordered_map<long, long> _precompiled_unrepeat_values;
		std::unordered_map<long, double> _precompiled_weight_values;

		bool _only_energy_configured_songs;
		bool _treat_null_energy_as_0;
		double _max_energy_delta;

		double _total_weight_sum;

		bool _preflight_checklist_checked;

		std::mt19937 _randeng;
		sqlite3_stmt *_song_insertion;
		sqlite3_stmt *_song_existence_check;
		void _ProcessFile(
			const std::filesystem::directory_entry &entry,
			bool dont_exclude,
			bool ignore_bad_extensions,
			bool force_refresh
		);

		long _PickWeightedSongFromList(std::vector<long> *from_list, long last_played);
};

#endif

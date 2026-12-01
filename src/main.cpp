#include <fstream>
#include <iostream>
#include <argparse/argparse.hpp>
#include <shout/shout.h>

#include "daemon.hpp"
#include "song.hpp"

#define VERSION "0.0.2"

int main(int argc, char *argv[]) {
	shout_init();

	argparse::ArgumentParser argparser("coldcast", VERSION);
	argparser.add_argument("-c", "--config")
		.required()
		.help("specify the config file to load");
	argparser.add_argument("-r", "--refresh").flag()
		.help("just exit after refreshing the database (quick)");
	argparser.add_argument("-R", "--full-refresh").flag()
		.help("just exit after refreshing the database (complete)");

	try {
		argparser.parse_args(argc, argv);
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to parse arguments: " << err.what()
			<< std::endl << std::endl << argparser;
		return 1;
	}

	try {
		Daemon daemon(argparser.get("config"), argparser["--full-refresh"] == true);
		std::cout << "Please wait, scanning song directories first..." << std::endl;

		Library *library = daemon.library();
		const std::vector<Song> &songs = library->songs();
		std::cout << "Loaded " << songs.size() << " songs." << std::endl;
		if (argparser["--refresh"] == true || argparser["--full-refresh"] == true)
			return 0;
		if (library->songs().size() < 1)
			return 1;

		std::cout << "Randomly selected first 10 tracks:" << std::endl;
		for (int i = 1; i < 11; i++) {
			std::cout << "#" << i << ": " << songs[library->GetRandomSongIndex()].path() << std::endl;
		}

		int server_status = daemon.Start();
		shout_shutdown();
		return server_status;
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to run daemon: " << err.what() << std::endl;
		shout_shutdown();
		return 1;
	} catch (const char *err) {
		std::cerr << "[err] Failed to run daemon: " << err << std::endl;
		shout_shutdown();
		return 1;
	}
}

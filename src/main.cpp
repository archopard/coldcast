#include <fstream>
#include <iostream>
#include <argparse/argparse.hpp>
#include <shout/shout.h>

#include "daemon.hpp"
#include "song.hpp"

#define VERSION "0.0.0"

int main(int argc, char *argv[]) {
	argparse::ArgumentParser argparser("coldcast", VERSION);
	argparser.add_argument("-c", "--config")
		.required()
		.help("specify the config file to load");

	try {
		argparser.parse_args(argc, argv);
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to parse arguments: " << err.what()
			<< std::endl << std::endl << argparser;
		return 1;
	}

	try {
		Daemon daemon(argparser.get("config"));
		std::cout << "Please wait, scanning song directories first..." << std::endl;
		Library library(daemon.libraries(), daemon.db());

		shout_init();

		std::cout << "Loaded " << library.songs().size() << " songs.";
		if (library.songs().size() > 0) {
			std::cout << " Details of the first one is:" << std::endl;
			Song a = library.songs().back();
			std::cout << "path = " << a.path() << std::endl << "title = " << a.title() << std::endl << "album = " << a.album() << std::endl << "artists = ";
			for (auto artist : a.artists())
				std::cout << artist << ", ";
		}
		std::cout << std::endl << std::endl << "Here is the list of the song paths loaded:" << std::endl;
		for (auto song : library.songs()) {
			std::cout << song.path() << std::endl;
		}
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to run daemon: " << err.what() << std::endl;
		return 1;
	} catch (const char *err) {
		std::cerr << "[err] Failed to run daemon: " << err << std::endl;
		return 1;
	}
}

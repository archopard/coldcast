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

		shout_init();

		Library library = daemon.library();
		std::cout << "Loaded " << library.songs().size() << " songs." << std::endl;
		if (library.songs().size() < 1)
			return 1;
		return daemon.Start();
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to run daemon: " << err.what() << std::endl;
		return 1;
	} catch (const char *err) {
		std::cerr << "[err] Failed to run daemon: " << err << std::endl;
		return 1;
	}
}

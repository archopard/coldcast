#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <argparse/argparse.hpp>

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

	nlohmann::json config;
	try {
		std::ifstream jsonfile(argparser.get("config"));
		config = nlohmann::json::parse(jsonfile);
		auto libs = config["libraries"];
		auto mounts = config["mountpoints"];
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to load configuration: " << err.what() << std::endl;
		return 1;
	}

	std::cout << "Please wait, scanning song directories first..." << std::endl;
	Library library(config["libraries"]);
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
}

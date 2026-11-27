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
	} catch (const std::exception &err) {
		std::cerr << "[err] Failed to load configuration: " << err.what() << std::endl;
		return 1;
	}

	std::cout << "Please wait, scanning song directories first..." << std::endl;
	Song a = Song(config["song"].get<std::string>(), ",;&/");
	std::cout << "title = " << a.title() << std::endl << "album = " << a.album() << std::endl << "artists = ";
	for (auto artist : a.artists())
		std::cout << artist << ", ";
	std::cout << std::endl;
}

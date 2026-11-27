#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <argparse/argparse.hpp>

#define VERSION "0.0.0"

int main(int argc, char *argv[]) {
	std::cout << "Hello world!" << std::endl;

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
		std::cerr << "[err] Failed to load configuration: " << err.what()
			<< std::endl << std::endl << argparser;
		return 1;
	}

	std::cout << "Loaded JSON document of: " << config << std::endl;
}

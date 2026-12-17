//
// coldcast - a simple Icecast streamer written in C++
// SPDX-License-Identifier: AGPL-3.0-or-later
//

#include <iostream>
#include <argparse/argparse.hpp>
#include <shout/shout.h>

#include "daemon.hpp"
#include "song.hpp"

void print_license_info() {
	std::cout
		<< "coldcast is licensed under GNU Affero GPL v3 or later:" << std::endl
		<< std::endl
		<< "    Copyright (C) 2026  Archopard" << std::endl
		<< std::endl
		<< "    This program is free software: you can redistribute it and/or modify" << std::endl
		<< "    it under the terms of the GNU Affero General Public License as published by" << std::endl
		<< "    the Free Software Foundation, either version 3 of the License, or" << std::endl
		<< "    (at your option) any later version." << std::endl
		<< std::endl
		<< "    This program is distributed in the hope that it will be useful," << std::endl
		<< "    but WITHOUT ANY WARRANTY; without even the implied warranty of" << std::endl
		<< "    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the" << std::endl
		<< "    GNU Affero General Public License for more details." << std::endl
		<< std::endl
		<< "    You should have received a copy of the GNU Affero General Public License" << std::endl
		<< "    along with this program.  If not, see <https://www.gnu.org/licenses/>." << std::endl
		<< std::endl
		<< "coldcast uses a Base64 library by tobiaslocker, which is licensed under MIT:" << std::endl
		<< std::endl
		<< "    Copyright (c) 2019 Tobias Locker" << std::endl
		<< std::endl
		<< "    Permission is hereby granted, free of charge, to any person obtaining a copy" << std::endl
		<< "    of this software and associated documentation files (the \"Software\"), to deal" << std::endl
		<< "    in the Software without restriction, including without limitation the rights" << std::endl
		<< "    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell" << std::endl
		<< "    copies of the Software, and to permit persons to whom the Software is" << std::endl
		<< "    furnished to do so, subject to the following conditions:" << std::endl
		<< std::endl
		<< "    The above copyright notice and this permission notice shall be included in all" << std::endl
		<< "    copies or substantial portions of the Software." << std::endl
		<< std::endl
		<< "    THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR" << std::endl
		<< "    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY," << std::endl
		<< "    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE" << std::endl
		<< "    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER" << std::endl
		<< "    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM," << std::endl
		<< "    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE" << std::endl
		<< "    SOFTWARE." << std::endl
		<< std::endl
		<< "(library at: https://github.com/tobiaslocker/base64)" << std::endl;
	std::exit(0);
}

int main(int argc, char *argv[]) {
	shout_init();

	argparse::ArgumentParser argparser("coldcast", VERSION);
	argparser.add_argument("-l", "--license")
		.action([](const auto&){ print_license_info(); })
		.help("print license information")
		.nargs(0);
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

cmake_minimum_required(VERSION 3.15)

project(coldcast LANGUAGES C CXX)

find_package(nlohmann_json 3.12.0 REQUIRED)
find_package(argparse 3.2 REQUIRED)

add_executable(coldcast)
target_sources(coldcast
	PRIVATE
	src/main.cpp
)
target_link_libraries(coldcast
	PRIVATE
	nlohmann_json::nlohmann_json
	argparse::argparse
)

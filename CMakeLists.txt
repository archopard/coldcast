cmake_minimum_required(VERSION 3.10)

project(coldcast LANGUAGES C CXX)


find_package(nlohmann_json 3.12.0 REQUIRED)
find_package(argparse 3.2 REQUIRED)
find_package(taglib 2.3 REQUIRED)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED On)
set(CMAKE_CXX_EXTENSIONS Off)

add_executable(coldcast)
target_sources(coldcast
	PRIVATE
	src/main.cpp
	src/song.cpp
)
target_link_libraries(coldcast
	PRIVATE
	nlohmann_json::nlohmann_json
	argparse::argparse
	TagLib::TagLib
)

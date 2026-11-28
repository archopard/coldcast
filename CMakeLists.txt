cmake_minimum_required(VERSION 3.10)

project(coldcast VERSION 0.0.0 LANGUAGES C CXX)


find_package(nlohmann_json 3.12.0 REQUIRED)
find_package(argparse 3.2 REQUIRED)
find_package(taglib 2.3 REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(SndFile REQUIRED)
pkg_check_modules(LibShout REQUIRED IMPORTED_TARGET shout>=2.4)
pkg_check_modules(SQLite3 REQUIRED IMPORTED_TARGET sqlite3>=3.30)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED On)
set(CMAKE_CXX_EXTENSIONS Off)

add_executable(coldcast)
target_sources(coldcast
	PRIVATE
	src/daemon.cpp
	src/main.cpp
	src/song.cpp
)
target_link_libraries(coldcast
	PRIVATE
	nlohmann_json::nlohmann_json
	argparse::argparse
	TagLib::TagLib
	PkgConfig::LibShout
	PkgConfig::SQLite3
	SndFile::sndfile
)

install(TARGETS coldcast DESTINATION /usr/bin)

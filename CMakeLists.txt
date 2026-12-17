#
# coldcast - a simple Icecast streamer written in C++
# SPDX-License-Identifier: AGPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.10)

project(coldcast VERSION 0.0.5 LANGUAGES C CXX)


find_package(nlohmann_json 3.11 REQUIRED)
find_package(argparse 3.2 REQUIRED)
find_package(taglib 2.3 REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(ZLIB)
pkg_check_modules(ZSTD IMPORTED_TARGET libzstd>=1.5.0)
pkg_check_modules(BrotliEnc IMPORTED_TARGET libbrotlienc>=1.1.0)
pkg_check_modules(SndFile REQUIRED IMPORTED_TARGET sndfile>=1.2)
pkg_check_modules(SampleRate REQUIRED IMPORTED_TARGET samplerate>=0.2)
pkg_check_modules(LibShout REQUIRED IMPORTED_TARGET shout>=2.4)
pkg_check_modules(SQLite3 REQUIRED IMPORTED_TARGET sqlite3>=3.30)

if (BrotliEnc_FOUND)
	pkg_check_modules(BrotliDec REQUIRED IMPORTED_TARGET libbrotlidec>=1.1.0)
	pkg_check_modules(BrotliCommon REQUIRED IMPORTED_TARGET libbrotlicommon>=1.1.0)
endif()

find_package(httplib)
if (NOT HTTPLIB_FOUND)
	pkg_check_modules(CppHTTPLib REQUIRED IMPORTED_TARGET cpp-httplib>=0.41)
endif()
find_package(inja)
if (NOT INJA_FOUND)
	pkg_check_modules(pantor_inja REQUIRED IMPORTED_TARGET inja>=3.5)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED On)
set(CMAKE_CXX_EXTENSIONS Off)

add_executable(coldcast)
target_compile_options(coldcast
	PRIVATE
	-Wall -Wextra -Wpedantic -Wno-reorder
	-DVERSION="${CMAKE_PROJECT_VERSION}"
	-D_FORTIFY_SOURCE=3
	-D_GLIBCXX_ASSERTIONS
	-fstack-protector-strong
	-fPIC -fPIE
	-fstack-clash-protection
)
target_link_options(coldcast
	PRIVATE
	-fstack-protector-strong
	-fPIC -fPIE
	-fstack-clash-protection
)
target_sources(coldcast
	PRIVATE
	src/daemon.cpp
	src/http.cpp
	src/html_default_pages.cpp
	src/library.cpp
	src/main.cpp
	src/song.cpp
	src/util.cpp
)
target_link_libraries(coldcast
	PRIVATE
	nlohmann_json::nlohmann_json
	argparse::argparse
	TagLib::TagLib
	PkgConfig::LibShout
	PkgConfig::SQLite3
	PkgConfig::SndFile
	PkgConfig::SampleRate
)
if (HTTPLIB_FOUND)
	target_link_libraries(coldcast
		PRIVATE
		httplib::httplib
	)
else()
	target_link_libraries(coldcast
		PRIVATE
		PkgConfig::CppHTTPLib
	)
endif()
if (INJA_FOUND)
	target_link_libraries(coldcast
		PRIVATE
		pantor::inja
	)
else()
	target_link_libraries(coldcast
		PRIVATE
		PkgConfig::pantor_inja
	)
endif()
if (ZLIB_FOUND)
	target_link_libraries(coldcast
		PRIVATE
		ZLIB::ZLIB
	)
	target_compile_options(coldcast
		PRIVATE
		-DZLIB_READY
	)
endif()
if (ZSTD_FOUND)
	target_link_libraries(coldcast
		PRIVATE
		PkgConfig::ZSTD
	)
	target_compile_options(coldcast
		PRIVATE
		-DZSTD_READY
	)
endif()
if (BrotliEnc_FOUND)
	target_link_libraries(coldcast
		PRIVATE
		PkgConfig::BrotliEnc
		PkgConfig::BrotliDec
		PkgConfig::BrotliCommon
	)
	target_compile_options(coldcast
		PRIVATE
		-DBROTLI_READY
	)
endif()

install(TARGETS coldcast DESTINATION ${CMAKE_INSTALL_PREFIX}/bin)

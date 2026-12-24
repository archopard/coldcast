#
# coldcast - a simple Icecast streamer written in C++
# SPDX-License-Identifier: AGPL-3.0-or-later
#

cmake_minimum_required(VERSION 3.10)

project(coldcast VERSION 0.0.6 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED On)
set(CMAKE_CXX_EXTENSIONS Off)

find_package(nlohmann_json 3.11 REQUIRED)
find_package(argparse 3.2 REQUIRED)
find_package(taglib 2.3 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SndFile REQUIRED IMPORTED_TARGET sndfile>=1.2)
pkg_check_modules(SampleRate REQUIRED IMPORTED_TARGET samplerate>=0.2)
pkg_check_modules(LibShout REQUIRED IMPORTED_TARGET shout>=2.4)
pkg_check_modules(SQLite3 REQUIRED IMPORTED_TARGET sqlite3>=3.30)

set(COMPRESSOR_MACROS "")
set(COMPRESSOR_LIBS "")

find_package(ZLIB)
if (ZLIB_FOUND)
	set(COMPRESSOR_MACROS "-DZLIB_READY")
	set(COMPRESSOR_LIBS ZLIB::ZLIB)
endif()

pkg_check_modules(ZSTD IMPORTED_TARGET libzstd>=1.5.0)
if (ZSTD_FOUND)
	set(COMPRESSOR_MACROS "${COMPRESSOR_MACROS} -DZSTD_READY")
	set(COMPRESSOR_LIBS  ${COMPRESSOR_LIBS} PkgConfig::ZSTD)
endif()

pkg_check_modules(BrotliEnc IMPORTED_TARGET libbrotlienc>=1.1.0)
if (BrotliEnc_FOUND)
	set(COMPRESSOR_MACROS "${COMPRESSOR_MACROS} -DBROTLI_READY")
	set(COMPRESSOR_LIBS  ${COMPRESSOR_LIBS} PkgConfig::BrotliEnc PkgConfig::BrotliDec PkgConfig::BrotliCommon)
	pkg_check_modules(BrotliDec REQUIRED IMPORTED_TARGET libbrotlidec>=1.1.0)
	pkg_check_modules(BrotliCommon REQUIRED IMPORTED_TARGET libbrotlicommon>=1.1.0)
endif()

find_package(httplib)
set(HTTPLIB_PTR httplib::httplib)
if (NOT HTTPLIB_FOUND)
	pkg_check_modules(CppHTTPLib REQUIRED IMPORTED_TARGET cpp-httplib>=0.41)
	set(HTTPLIB_PTR PkgConfig::CppHTTPLib)
endif()

find_package(inja)
set(INJA_PTR pantor::inja)
if (NOT INJA_FOUND)
	set(INJA_PTR PkgConfig::pantor_inja)
	pkg_check_modules(pantor_inja REQUIRED IMPORTED_TARGET inja>=3.5)
endif()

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
	${COMPRESSOR_MACROS}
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
	${HTTPLIB_PTR}
	${INJA_PTR}
	${COMPRESSOR_LIBS}
)

install(TARGETS coldcast DESTINATION ${CMAKE_INSTALL_PREFIX}/bin)

add_executable(coldcast-manager)
target_compile_options(coldcast-manager
	PRIVATE
	-Wall -Wextra -Wpedantic -Wno-reorder
	-DVERSION="${CMAKE_PROJECT_VERSION}"
	-D_FORTIFY_SOURCE=3
	-D_GLIBCXX_ASSERTIONS
	-fstack-protector-strong
	-fPIC -fPIE
	-fstack-clash-protection
	${COMPRESSOR_MACROS}
)
target_link_options(coldcast-manager
	PRIVATE
	-fstack-protector-strong
	-fPIC -fPIE
	-fstack-clash-protection
)
target_sources(coldcast-manager
	PRIVATE
	src/manager/main.cpp
	src/manager/ranksongs.cpp
	src/library.cpp
	src/song.cpp
	src/util.cpp
)
target_link_libraries(coldcast-manager
	PRIVATE
	nlohmann_json::nlohmann_json
	argparse::argparse
	TagLib::TagLib
	PkgConfig::SQLite3
	PkgConfig::SndFile
)
install(TARGETS coldcast-manager DESTINATION ${CMAKE_INSTALL_PREFIX}/bin)

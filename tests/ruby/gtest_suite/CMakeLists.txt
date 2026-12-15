cmake_minimum_required(VERSION 3.14)
project(ruby_gtest_suite CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# GoogleTest, fetched at configure time and pinned to a release tag. Declared
# inline so this suite is self-contained wherever the directory is copied.
# Offline builds: pre-populate the source once and point CMake at it with
#   -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/path/to/googletest-1.17.0
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP ON
)
# Only gtest is needed; skip GoogleMock and install rules.
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Executable under test: the ruby interpreter. tests.cc runs a link or copy of
# it in a scratch directory that has the layout of an installation, with the
# script library of upstream/lib.
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/ruby (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# upstream/arch/<arch>/rbconfig.rb is the configuration record of the C build
# for one platform. The interpreter loads it as a part of the script library.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
  set(RUBYT_ARCH "x86_64-linux")
else()
  message(FATAL_ERROR "The ruby suite has no rbconfig.rb and no test lists for "
                      "${CMAKE_SYSTEM_NAME} on ${CMAKE_SYSTEM_PROCESSOR}; it has them for x86_64 Linux.")
endif()

# A file's time limit is its C time times the manifest's default_factor.
# tests.txt and bootstrap.txt have the C times. tests.cc takes the factor from
# the manifest, so that the two cannot differ.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json" RUBYT_MANIFEST)
if(NOT RUBYT_MANIFEST MATCHES "\"default_factor\"[ \t\r\n]*:[ \t\r\n]*([0-9.]+)")
  message(FATAL_ERROR "manifest.json has no numeric default_factor")
endif()
set(RUBYT_TIME_FACTOR "${CMAKE_MATCH_1}")

# upstream/ holds the upstream test trees, the test frameworks and the script
# library unchanged. The tests read them in place and write only in the
# scratch directory. glue/ holds the probes that run in the interpreter under
# test. tests.txt and bootstrap.txt list the scored tests.
add_executable(harvest_gtest tests.cc)
target_include_directories(harvest_gtest PRIVATE glue)
target_compile_definitions(harvest_gtest PRIVATE
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}"
    RUBYT_UPSTREAM_DIR="${CMAKE_CURRENT_SOURCE_DIR}/upstream"
    RUBYT_GLUE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/glue"
    RUBYT_LIST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests.txt"
    RUBYT_BOOTSTRAP_PATH="${CMAKE_CURRENT_SOURCE_DIR}/bootstrap.txt"
    RUBYT_ARCH="${RUBYT_ARCH}"
    RUBYT_LIB_VERSION="3.2.0"
    RUBYT_TIME_FACTOR=${RUBYT_TIME_FACTOR})
target_link_libraries(harvest_gtest PRIVATE GTest::gtest)

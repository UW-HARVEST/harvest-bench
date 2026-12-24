cmake_minimum_required(VERSION 3.14)
project(php_large_gtest_suite CXX)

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

# Executable under test: the php command-line program. PHP has no library
# artifact here, so there is no TEST_LIB_PATH.
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/php (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# The upstream .phpt tests are in upstream/, with their paths in the PHP source
# tree. tests.cc copies the test directories that a process uses to a scratch
# directory, so the tests (which write files next to themselves) never touch
# this tree. tests.txt lists the tests that the suite runs, with the time of
# each on the reference C build.

# A test's time limit is its C time times the manifest's default_factor.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json" PHPT_MANIFEST)
if(NOT PHPT_MANIFEST MATCHES "\"default_factor\"[ \t\r\n]*:[ \t\r\n]*([0-9.]+)")
  message(FATAL_ERROR "manifest.json has no numeric default_factor")
endif()
set(PHPT_TIME_FACTOR "${CMAKE_MATCH_1}")

add_executable(harvest_gtest tests.cc)
target_include_directories(harvest_gtest PRIVATE glue)
target_compile_definitions(harvest_gtest PRIVATE
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}"
    PHPT_UPSTREAM_DIR="${CMAKE_CURRENT_SOURCE_DIR}/upstream"
    PHPT_LIST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests.txt"
    PHPT_TIME_FACTOR=${PHPT_TIME_FACTOR})
target_link_libraries(harvest_gtest PRIVATE GTest::gtest)

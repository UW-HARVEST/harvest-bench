cmake_minimum_required(VERSION 3.14)
project(tcl_gtest_suite CXX)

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

# Executable under test: tcltest, the Tcl shell with the test-support commands.
# It loads libtcl9.1.so (found through its own RUNPATH or LD_LIBRARY_PATH) and
# looks for the dltest/ libraries next to itself.
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/tcltest (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# upstream/tests holds the upstream tests/*.test files (and their data files)
# unchanged, upstream/library holds the Tcl script library (init.tcl, tcltest,
# encodings, time zone data) that the shell needs at run time. tests.cc copies
# upstream/tests into a scratch directory for each test, so the tests (which
# write files next to themselves) never touch this tree. tests.txt lists the
# test files that the suite runs.
add_executable(harvest_gtest tests.cc)
target_include_directories(harvest_gtest PRIVATE glue)
target_compile_definitions(harvest_gtest PRIVATE
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}"
    TCLT_UPSTREAM_DIR="${CMAKE_CURRENT_SOURCE_DIR}/upstream"
    TCLT_LIST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests.txt")
target_link_libraries(harvest_gtest PRIVATE GTest::gtest_main)

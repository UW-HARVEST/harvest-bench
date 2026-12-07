cmake_minimum_required(VERSION 3.14)
project(lz4_gtest_suite C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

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

# Library under test: absolute path to the shared library exporting the lz4
# public API (the C build or the translated Rust cdylib).
if(NOT DEFINED TEST_LIB_PATH)
  message(FATAL_ERROR "Pass -DTEST_LIB_PATH=/abs/path/to/liblz4.so (library under test)")
endif()

# Executable under test: the lz4 command-line program.
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/lz4 (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# Upstream lz4 test programs, included verbatim through glue TUs that rename
# main() and expose deterministic entry points (see ../README.md).
set(UPSTREAM_GLUE
    glue/glue_fuzzer.c
    glue/glue_frametest.c
    glue/glue_roundtrip.c
    glue/glue_decompress_partial.c
    glue/glue_decompress_partial_dict.c
)
# The upstream tests check their results with xxhash, which is a helper of
# the tests and not a function under test. The library does not export it
# (upstream never installs xxhash.h), so the suite compiles its own copy, as
# upstream's tests/Makefile does.
set(UPSTREAM_XXHASH upstream/lib/xxhash.c)
# The flags that upstream's tests/Makefile builds the tests with:
# XXH_NAMESPACE gives the xxhash functions their LZ4_ names. -w, because the
# upstream files are not warning-clean under this project's defaults.
set_source_files_properties(${UPSTREAM_GLUE} ${UPSTREAM_XXHASH} PROPERTIES
    COMPILE_DEFINITIONS "XXH_NAMESPACE=LZ4_"
    COMPILE_OPTIONS "-w"
)

# `harvest_gtest` is the target name the benchmark harness expects.
# C++ side of the glue: recording machinery and the scenario table. Kept out
# of the C translation units above, which include upstream sources verbatim.
set(GLUE_CXX
    glue/scenario_record.cc
    glue/fuzzer_scenarios.cc
)

add_executable(harvest_gtest
    upstream_tests.cc
    ${GLUE_CXX}
    ${UPSTREAM_GLUE}
    ${UPSTREAM_XXHASH}
)
target_include_directories(harvest_gtest PRIVATE
    glue
    upstream
    upstream/include
)
target_link_libraries(harvest_gtest PRIVATE GTest::gtest_main ${TEST_LIB_PATH} ${CMAKE_DL_LIBS})

# Test helpers of the upstream command-line tests, built from the unchanged
# upstream sources with the flags of upstream's tests/Makefile. They are C
# programs of the suite, not artifacts under test: datagen generates the
# test data and does not use the lz4 library; checkFrame links a private
# copy of the library sources (upstream/lib), never the library under test.
add_executable(lz4_datagen
    upstream/datagen.c
    upstream/datagencli.c
    upstream/loremOut.c
    upstream/lorem.c
)
target_include_directories(lz4_datagen PRIVATE upstream upstream/include)
target_compile_definitions(lz4_datagen PRIVATE XXH_NAMESPACE=LZ4_ NDEBUG)
target_compile_options(lz4_datagen PRIVATE -w)
set_target_properties(lz4_datagen PROPERTIES OUTPUT_NAME datagen)

add_library(lz4_checkframe_lib STATIC
    upstream/lib/lz4.c
    upstream/lib/lz4hc.c
    upstream/lib/lz4frame.c
    upstream/lib/xxhash.c
)
target_include_directories(lz4_checkframe_lib PRIVATE upstream/include upstream/lib)
target_compile_definitions(lz4_checkframe_lib PRIVATE XXH_NAMESPACE=LZ4_)
target_compile_options(lz4_checkframe_lib PRIVATE -w)

add_executable(lz4_checkframe upstream/checkFrame.c)
target_include_directories(lz4_checkframe PRIVATE upstream upstream/include)
target_compile_definitions(lz4_checkframe PRIVATE XXH_NAMESPACE=LZ4_)
target_compile_options(lz4_checkframe PRIVATE -w)
target_link_libraries(lz4_checkframe PRIVATE lz4_checkframe_lib)
set_target_properties(lz4_checkframe PROPERTIES OUTPUT_NAME checkFrame)

target_sources(harvest_gtest PRIVATE cli_tests.cc)
add_dependencies(harvest_gtest lz4_datagen lz4_checkframe)
target_compile_definitions(harvest_gtest PRIVATE
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}"
    LZ4_DATAGEN_PATH="$<TARGET_FILE:lz4_datagen>"
    LZ4_CHECKFRAME_PATH="$<TARGET_FILE:lz4_checkframe>"
    LZ4_GOLDEN_SKIP_PATH="${CMAKE_CURRENT_SOURCE_DIR}/upstream/goldenSamples/skip.bin")

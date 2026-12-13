cmake_minimum_required(VERSION 3.14)
project(zstd_gtest_suite C CXX)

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

# Library under test: absolute path to the shared library exporting the zstd
# public API (the C build or the translated Rust cdylib).
if(NOT DEFINED TEST_LIB_PATH)
  message(FATAL_ERROR "Pass -DTEST_LIB_PATH=/abs/path/to/libzstd.so (library under test)")
endif()

# Executable under test: the zstd command-line program (C build or
# translation), and its name from the manifest (program.bin.name).
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/zstd (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# Upstream test programs are included verbatim through glue TUs (glue/, 
# see README.md). Support code compiled in per upstream's own *-dll recipes:
# datagen/util/timefn (programs/), seqgen + external_matchfinder (tests/),
# and xxhash.c as the oracle-side checksum implementation.
# NOTE: ZSTD_MULTITHREAD is deliberately NOT defined - the library under test
# is built single-threaded and the MT-only test sections compile out.
set(UPSTREAM_C_SOURCES
    glue/glue_fuzzer.c
    glue/glue_zstream.c
    glue/glue_small_tests.c
    glue/glue_invalid_dicts.c
    glue/glue_mt_shim.c
    upstream/seqgen.c
    upstream/external_matchfinder.c
    upstream/datagen.c
    upstream/util.c
    upstream/timefn.c
    upstream/lib/common/xxhash.c
)
set_source_files_properties(${UPSTREAM_C_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-w"
)

# glue_fuzzer.c and glue_zstream.c include glue/fuzzer_split.c and
# glue/zstreamtest_split.c: the upstream files with a resume point in front of
# each scenario banner (see glue/scenario_record.h), written by
# ../tools/gen_split_sources.py. Stop when upstream/ or a written file no
# longer matches the hashes the generator recorded.
include(glue/split_sources.cmake)
foreach(pair "FUZZER;upstream/fuzzer.c;glue/fuzzer_split.c"
             "ZSTREAMTEST;upstream/zstreamtest.c;glue/zstreamtest_split.c")
  list(GET pair 0 var)
  list(GET pair 1 source)
  list(GET pair 2 split)
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/${source}" source_hash)
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/${split}" split_hash)
  if(NOT source_hash STREQUAL HARVEST_${var}_SHA256 OR NOT split_hash STREQUAL HARVEST_${var}_SPLIT_SHA256)
    message(FATAL_ERROR "${split} does not match ${source}: run tests/zstd/tools/gen_split_sources.py")
  endif()
endforeach()

# C++ side of the glue: recording machinery and the scenario tables. Kept out
# of the C translation units above, which include upstream sources verbatim.
set(GLUE_CXX
    glue/scenario_record.cc
    glue/scenarios.cc
)

add_executable(harvest_gtest
    cli_tests.cc
    golden_tests.cc
    ${GLUE_CXX}
    upstream_tests.cc
    ${UPSTREAM_C_SOURCES}
)
target_include_directories(harvest_gtest PRIVATE
    glue
    upstream
    upstream/lib
    upstream/lib/include
    upstream/lib/common
    upstream/lib/compress
    upstream/lib/decompress
    upstream/lib/legacy
    upstream/lib/dictBuilder
    upstream/lib/deprecated
)
target_compile_definitions(harvest_gtest PRIVATE
    XXH_STATIC_LINKING_ONLY
    ZSTD_STATIC_LINKING_ONLY
    "ZSTD_GTEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/upstream\""
    "ZSTD_DATAGEN_PATH=\"$<TARGET_FILE:zstd_datagen>\""
    "ZSTD_DECODECORPUS_PATH=\"$<TARGET_FILE:zstd_decodecorpus>\""
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}"
)
target_link_libraries(harvest_gtest PRIVATE GTest::gtest_main ${TEST_LIB_PATH} ${CMAKE_DL_LIBS})

# Test helpers of the CLI tests, built in C from the upstream sources in
# upstream/cli/ and upstream/ (programs/ support files shared with the library
# tests). They use neither the library nor the executable under test.
# datagen: tests/Makefile's recipe (programs/datagen.c, programs/lorem.c,
# tests/datagencli.c, tests/loremOut.c).
add_executable(zstd_datagen
    upstream/datagen.c
    upstream/cli/programs/lorem.c
    upstream/cli/tests/datagencli.c
    upstream/cli/tests/loremOut.c
)
set_target_properties(zstd_datagen PROPERTIES OUTPUT_NAME datagen)
# upstream/lib resolves the "../lib/common/mem.h" includes of programs/.
target_include_directories(zstd_datagen PRIVATE
    upstream upstream/cli/programs upstream/cli/tests upstream/lib)
target_compile_options(zstd_datagen PRIVATE -w)

# decodecorpus: tests/Makefile's recipe. It includes compress/zstd_compress.c
# and links the other library sources, so it carries its own copy of the
# library (upstream/lib, the same sources as test_case/lib).
file(GLOB DECODECORPUS_LIB_SOURCES
    upstream/lib/common/*.c
    upstream/lib/compress/*.c
    upstream/lib/decompress/*.c
    upstream/lib/dictBuilder/*.c
)
list(FILTER DECODECORPUS_LIB_SOURCES EXCLUDE REGEX "/compress/zstd_compress\\.c$")
add_executable(zstd_decodecorpus
    ${DECODECORPUS_LIB_SOURCES}
    upstream/util.c
    upstream/timefn.c
    upstream/cli/tests/decodecorpus.c
)
set_target_properties(zstd_decodecorpus PROPERTIES OUTPUT_NAME decodecorpus)
target_include_directories(zstd_decodecorpus PRIVATE
    upstream/lib upstream/lib/common upstream/lib/compress upstream/lib/decompress
    upstream/lib/dictBuilder upstream)
target_compile_definitions(zstd_decodecorpus PRIVATE ZSTD_LEGACY_SUPPORT=0 DYNAMIC_BMI2=0)
target_compile_options(zstd_decodecorpus PRIVATE -w)
target_link_libraries(zstd_decodecorpus PRIVATE m)

add_dependencies(harvest_gtest zstd_datagen zstd_decodecorpus)

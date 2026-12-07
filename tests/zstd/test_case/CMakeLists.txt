cmake_minimum_required(VERSION 3.10)
project(zstd C)
set(CMAKE_C_STANDARD 99)

# Library: libzstd.so, single-threaded (no ZSTD_MULTITHREAD).
file(GLOB ZSTD_SOURCES
    "lib/common/*.c"
    "lib/compress/*.c"
    "lib/decompress/*.c"
    "lib/dictBuilder/*.c"
    "lib/deprecated/*.c"
    "lib/legacy/*.c"
)

add_library(zstd SHARED ${ZSTD_SOURCES})

target_include_directories(zstd
    PUBLIC lib/include
    PRIVATE lib lib/common lib/compress lib/decompress lib/dictBuilder lib/deprecated lib/legacy
)

target_compile_definitions(zstd PRIVATE
    ZSTD_LEGACY_SUPPORT=5
    XXH_NAMESPACE=ZSTD_
    DYNAMIC_BMI2=0
)

target_compile_options(zstd PRIVATE -w)

# Export control of upstream's shared library: symbols are hidden by default
# (lib/Makefile builds libzstd with -fvisibility=hidden) and the headers mark
# the exported functions (ZSTDLIB_API, ZSTDLIB_STATIC_API, ZDICTLIB_API,
# ZSTDERRORLIB_API and the deprecated ZBUFF API).
set_target_properties(zstd PROPERTIES C_VISIBILITY_PRESET hidden)

# Command-line program: the `zstd` executable (all of programs/, as upstream's
# CMake builds it), linked to the shared library above (upstream's CMake links
# a static library by default) so that it uses the declared library artifact.
# - Single-threaded like the library: no ZSTD_MULTITHREAD. A multi-threaded
#   CLI sets ZSTD_c_nbWorkers, which this library rejects.
# - No gzip, xz/lzma or lz4 format support (ZSTD_GZ*, ZSTD_LZMA*, ZSTD_LZ4*
#   undefined), as in upstream's CMake default.
# - The CLI uses three library internals that libzstd.so does not export: the
#   thread pool (POOL_*), the threading layer and xxhash (XXH64 as
#   ZSTD_XXH64). It compiles pool.c, threading.c and xxhash.c itself, as
#   upstream's zstd-dll target does (programs/Makefile). The rest of what it
#   uses is exported, including the static-linking-only API.
# - zstdcli_trace.c defines the ZSTD_trace_* hooks; the library declares them
#   weak and resolves them from the executable at load time, so --trace works.
file(GLOB ZSTD_CLI_SOURCES "programs/*.c")

add_executable(zstd_cli
    ${ZSTD_CLI_SOURCES}
    lib/common/pool.c
    lib/common/threading.c
    lib/common/xxhash.c
)
set_target_properties(zstd_cli PROPERTIES OUTPUT_NAME zstd)

target_include_directories(zstd_cli PRIVATE
    programs lib lib/common lib/compress lib/dictBuilder lib/legacy
)

target_compile_definitions(zstd_cli PRIVATE
    ZSTD_LEGACY_SUPPORT=5
    XXH_NAMESPACE=ZSTD_
)

target_compile_options(zstd_cli PRIVATE -w)
target_link_libraries(zstd_cli PRIVATE zstd)

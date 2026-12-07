cmake_minimum_required(VERSION 3.10)
project(lz4 C)

set(CMAKE_C_STANDARD 99)

# The library sources are compiled once and go into both artifacts: the
# shared library and the command-line program (upstream's CMake build also
# compiles the library sources directly into the program).
add_library(lz4_objs OBJECT
    src/lz4.c
    src/lz4hc.c
    src/lz4frame.c
    src/lz4file.c
    src/xxhash.c
)
set_target_properties(lz4_objs PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(lz4_objs
    PUBLIC include
    PRIVATE src
)
# Namespace xxhash to avoid symbol conflicts
target_compile_definitions(lz4_objs PRIVATE XXH_NAMESPACE=LZ4_)
# Match lz4's own build flags for correctness
target_compile_definitions(lz4_objs PRIVATE LZ4_HEAPMODE=0 LZ4F_HEAPMODE=0)
# Export control of upstream's shared library: symbols are hidden by default
# (lib/Makefile builds liblz4 with -fvisibility=hidden) and the headers mark
# the exported functions with LZ4LIB_API and LZ4FLIB_API. The two
# PUBLISH_STATIC_FUNCTIONS macros also export the functions that the headers
# declare with LZ4LIB_STATIC_API and LZ4FLIB_STATIC_API; upstream builds the
# shared library this way for programs that link it (programs/Makefile,
# target liblz4).
set_target_properties(lz4_objs PROPERTIES C_VISIBILITY_PRESET hidden)
target_compile_definitions(lz4_objs PRIVATE
    LZ4_PUBLISH_STATIC_FUNCTIONS
    LZ4F_PUBLISH_STATIC_FUNCTIONS
)

add_library(lz4 SHARED $<TARGET_OBJECTS:lz4_objs>)
target_include_directories(lz4 PUBLIC include)

# Output the shared library to the build directory root (expected by the runner)
set_target_properties(lz4 PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    PREFIX "lib"
)

# The lz4 command-line program (programs/ of upstream lz4). Single-threaded,
# as upstream's CMake build: LZ4IO_MULTITHREAD=0, no thread pool, no pthread.
add_executable(lz4cli
    programs/bench.c
    programs/lorem.c
    programs/lz4cli.c
    programs/lz4io.c
    programs/threadpool.c
    programs/timefn.c
    programs/util.c
    $<TARGET_OBJECTS:lz4_objs>
)
target_include_directories(lz4cli PRIVATE include programs)
# The program calls xxhash under the same namespace as the library.
target_compile_definitions(lz4cli PRIVATE XXH_NAMESPACE=LZ4_ LZ4IO_MULTITHREAD=0)
set_target_properties(lz4cli PROPERTIES
    OUTPUT_NAME lz4
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

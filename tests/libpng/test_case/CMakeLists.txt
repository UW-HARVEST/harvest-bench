cmake_minimum_required(VERSION 3.13)
project(libpng C)

set(CMAKE_C_STANDARD 99)

# All libpng library sources, verbatim from libpng (libpng16 branch). The test
# drivers (pngtest.c) and the doc sample (example.c) are NOT part of the library
# and are excluded. pnglibconf.h is the prebuilt config header shipped upstream
# in scripts/ (normally produced at configure time). scripts/ holds the two
# upstream files that generate the linker version script (see below).
file(GLOB LIBPNG_SOURCES CONFIGURE_DEPENDS src/*.c)

add_library(png SHARED ${LIBPNG_SOURCES})

target_include_directories(png PUBLIC include)

# libpng does NOT implement DEFLATE -- it calls zlib. The C reference build
# links the system zlib. A translated implementation of libpng is expected to
# provide the compression itself (e.g. a pure-Rust zlib such as flate2/
# miniz_oxide bundled into the cdylib), so it needs no external zlib. Only the
# reference C build resolves zlib here.
find_package(ZLIB REQUIRED)
target_link_libraries(png PRIVATE ZLIB::ZLIB)

# Export control of upstream's build: a linker version script, libpng.vers,
# that upstream generates at build time from png.h with its own scripts. The
# C preprocessor expands scripts/vers.c, which includes png.h with PNG_EXPORTA
# redefined to print one line per exported function, and scripts/dfn.awk turns
# the result into the script. The compiler options are those of upstream's
# scripts/cmake/genout.cmake.in. The version node name is upstream's,
# PNG<major><minor>_0, with the two numbers of png.h.
#
# vers.c includes "../png.h" (upstream keeps png.h one level above scripts/),
# so the command first copies both files into that layout in the build tree.
find_program(AWK NAMES gawk nawk awk)
if(NOT AWK)
    message(FATAL_ERROR "libpng needs awk to generate its linker version script")
endif()
file(STRINGS include/png.h PNG_VER_LINES
     REGEX "^#define PNG_LIBPNG_VER_(MAJOR|MINOR) +[0-9]+")
string(REGEX REPLACE ".*PNG_LIBPNG_VER_MAJOR +([0-9]+).*" "\\1" PNGLIB_MAJOR "${PNG_VER_LINES}")
string(REGEX REPLACE ".*PNG_LIBPNG_VER_MINOR +([0-9]+).*" "\\1" PNGLIB_MINOR "${PNG_VER_LINES}")
set(PNG_VERS_DIR "${CMAKE_CURRENT_BINARY_DIR}/vers")
set(PNG_VERS "${CMAKE_CURRENT_BINARY_DIR}/libpng.vers")
add_custom_command(
    OUTPUT "${PNG_VERS}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PNG_VERS_DIR}/scripts"
    COMMAND "${CMAKE_COMMAND}" -E copy include/png.h "${PNG_VERS_DIR}/png.h"
    COMMAND "${CMAKE_COMMAND}" -E copy scripts/vers.c "${PNG_VERS_DIR}/scripts/vers.c"
    COMMAND "${CMAKE_C_COMPILER}" -E -Iinclude
            -DPNGLIB_LIBNAME=PNG${PNGLIB_MAJOR}${PNGLIB_MINOR}_0
            -DSYMBOL_PREFIX=
            -DPNG_NO_USE_READ_MACROS
            -DPNG_BUILDING_SYMBOL_TABLE
            "${PNG_VERS_DIR}/scripts/vers.c" -o "${PNG_VERS_DIR}/vers.i"
    COMMAND "${AWK}" -f scripts/dfn.awk "out=${PNG_VERS}" "${PNG_VERS_DIR}/vers.i"
    DEPENDS include/png.h include/pngconf.h include/pnglibconf.h
            scripts/vers.c scripts/dfn.awk
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM
)
add_custom_target(png_vers DEPENDS "${PNG_VERS}")
add_dependencies(png png_vers)
target_link_options(png PRIVATE "-Wl,--version-script=${PNG_VERS}")
set_target_properties(png PROPERTIES LINK_DEPENDS "${PNG_VERS}")

# Emit the shared library to the build-dir root as libpng.so (the runner
# locates the single .so there).
set_target_properties(png PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    PREFIX "lib"
    OUTPUT_NAME "png"
)

cmake_minimum_required(VERSION 3.10)
project(pcre2 C)
set(CMAKE_C_STANDARD 99)

file(GLOB PCRE2_SOURCES "src/*.c")

add_library(pcre2 SHARED ${PCRE2_SOURCES})

target_include_directories(pcre2
    PUBLIC include
    PRIVATE src
)

target_compile_definitions(pcre2 PRIVATE
    HAVE_CONFIG_H
    PCRE2_CODE_UNIT_WIDTH=8
    SUPPORT_UNICODE
)

target_compile_options(pcre2 PRIVATE -w)

# Output the shared library to the build directory root (expected by the runner)
set_target_properties(pcre2 PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    PREFIX "lib"
)

# pcre2grep, the grep program of the upstream distribution. It uses only the
# public 8-bit API of the library. The feature switches are those of the
# upstream CMake defaults on Linux: Unix file and directory handling, callout
# scripts that may fork and exec a program, and .gz input through the system
# zlib. .bz2 input (libbz2) is off.
find_package(ZLIB REQUIRED)
add_executable(pcre2grep pcre2grep.c)
target_include_directories(pcre2grep PRIVATE src)
target_compile_definitions(pcre2grep PRIVATE
    HAVE_CONFIG_H
    HAVE_UNISTD_H
    HAVE_DIRENT_H
    HAVE_SYS_STAT_H
    HAVE_SYS_TYPES_H
    SUPPORT_PCRE2GREP_CALLOUT
    SUPPORT_PCRE2GREP_CALLOUT_FORK
    SUPPORT_LIBZ
)
target_link_libraries(pcre2grep PRIVATE pcre2 ZLIB::ZLIB)
set_target_properties(pcre2grep PROPERTIES
    OUTPUT_NAME pcre2grep
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

cmake_minimum_required(VERSION 3.13)
project(jansson C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Suppress dtoa.c warnings (it's old third-party code)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -w")

add_library(jansson SHARED
    src/dtoa.c
    src/dump.c
    src/error.c
    src/hashtable.c
    src/hashtable_seed.c
    src/load.c
    src/memory.c
    src/pack_unpack.c
    src/strbuffer.c
    src/strconv.c
    src/utf.c
    src/value.c
    src/version.c
)

target_include_directories(jansson
    PUBLIC include
    PRIVATE src
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}
)

# Define config from our pre-written header
target_compile_definitions(jansson PRIVATE HAVE_CONFIG_H)

# Export control of upstream's autotools build, which links the library with
# -export-symbols-regex '^json_|^jansson_' (src/Makefile.am): only the names
# with these two prefixes are exported. The same rule as a linker version
# script.
set(JANSSON_EXPORT_RULE "${CMAKE_CURRENT_BINARY_DIR}/jansson_exports.map")
file(WRITE "${JANSSON_EXPORT_RULE}" "{ global: json_*; jansson_*; local: *; };\n")
target_link_options(jansson PRIVATE "-Wl,--version-script=${JANSSON_EXPORT_RULE}")
set_target_properties(jansson PROPERTIES LINK_DEPENDS "${JANSSON_EXPORT_RULE}")

# Output the shared library to the build directory root (expected by the runner)
set_target_properties(jansson PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    PREFIX "lib"
)

cmake_minimum_required(VERSION 3.14)
project(ruby C ASM)

# Ruby 3.2.8, the `ruby` executable of a static build: the interpreter, all
# encodings and transcoders, and these extensions linked into the executable:
#   continuation, etc, fcntl, io/nonblock, io/wait, monitor, objspace,
#   pathname, rbconfig/sizeof, socket, stringio, strscan
# No JIT (USE_MJIT 0, USE_YJIT 0), no GMP, no zlib, no libcrypt (missing/crypt.c).
#
# The source lists and the flags are those of the upstream build (configure,
# then `make V=1`): one object library for each set of compile flags. The
# build runs no Ruby. The files that upstream writes into its build directory
# are in generated/, unchanged; those that depend on the CPU are in
# generated/<arch>/:
#   builtin_binary.inc, ext/rbconfig/sizeof/extconf.h, rbconfig.rb,
#   ruby/config.h.
# The generated sources that upstream ships (parse.c, *.inc, *.rbinc,
# enc/trans/*.c, ...) are at their upstream paths.
#
# The C standard is the one of the upstream build (CC="gcc -std=gnu17"):
# ruby/config.h has the results of configure for this standard.
# The other compiler defaults (for example PIE) stay as they are.

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# The upstream optimisation flags. Do not use the Release default of CMake
# (-O3 -DNDEBUG): upstream does not define NDEBUG.
set(CMAKE_C_FLAGS_RELEASE "-O3 -fno-fast-math")
set(CMAKE_ASM_FLAGS_RELEASE "")

# The files in generated/ are the results of configure for Linux, GCC and one
# CPU. Stop on other systems.
# The configuration of the CPU: RUBY_ARCH names the directory generated/<arch>/,
# RUBY_COROUTINE the directory coroutine/<name>/ (COROUTINE_H in config.h).
# To add a CPU, add its generated/<arch>/ files and its coroutine directory.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "ruby: this build supports Linux only, not ${CMAKE_SYSTEM_NAME}")
endif()
if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
  message(FATAL_ERROR "ruby: this build needs GCC, not ${CMAKE_C_COMPILER_ID}. "
    "ext/rbconfig/sizeof/sizes.c uses the types that generated/ lists for GCC "
    "(__float80, _Decimal32, ...), and debug_counter.h includes itself with "
    "__FILE__, which other compilers change by -fmacro-prefix-map.")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  set(RUBY_ARCH x86_64-linux)
  set(RUBY_COROUTINE amd64)
else()
  message(FATAL_ERROR "ruby: no configuration for the CPU ${CMAKE_SYSTEM_PROCESSOR} (only x86_64)")
endif()

set(RUBY_SRC "${CMAKE_CURRENT_SOURCE_DIR}")
set(RUBY_GEN "${RUBY_SRC}/generated")
set(RUBY_GEN_ARCH "${RUBY_GEN}/${RUBY_ARCH}")

# -ffp-contract=off: do not merge a multiplication and an addition into one
# fused instruction, so that floating-point results do not depend on the CPU.
# x86_64 code does not change (its base instruction set has no fused
# multiply-add).
add_compile_options(-ffp-contract=off)

# ruby_objects(<name> SRCDIR <dir> SOURCES ... INCLUDES ... DEFINITIONS ... OPTIONS ...)
# makes one object library. SRCDIR is the path by which the upstream build
# names the source directory in the compile commands of this group (it builds
# in a directory beside the source directory `src`, extensions in
# sub-directories). __FILE__ gets this path in place of the absolute path of
# this directory, so the executable has the same file names in its messages
# as the upstream one and no path of the host.
set(RUBY_OBJECTS)
function(ruby_objects name)
  cmake_parse_arguments(A "" "SRCDIR" "SOURCES;INCLUDES;DEFINITIONS;OPTIONS" ${ARGN})
  add_library(${name} OBJECT ${A_SOURCES})
  target_include_directories(${name} PRIVATE ${A_INCLUDES})
  target_compile_definitions(${name} PRIVATE ${A_DEFINITIONS})
  target_compile_options(${name} PRIVATE ${A_OPTIONS}
    "-fmacro-prefix-map=${RUBY_SRC}/=${A_SRCDIR}/")
  set(RUBY_OBJECTS ${RUBY_OBJECTS} $<TARGET_OBJECTS:${name}> PARENT_SCOPE)
endfunction()

# The interpreter: main.c and the objects of libruby-static.a that the link
# uses. The encodings ASCII, US-ASCII and UTF-8, the Unicode tables and the
# newline transcoder are part of it. extinit.c and encinit.c call the Init
# function of each linked extension, encoding and transcoder.
ruby_objects(ruby_core
  SRCDIR ../src
  SOURCES
    addr2line.c
    array.c
    ast.c
    bignum.c
    builtin.c
    class.c
    compar.c
    compile.c
    complex.c
    cont.c
    debug.c
    dir.c
    dln.c
    dln_find.c
    enc/ascii.c
    enc/trans/newline.c
    enc/unicode.c
    enc/us_ascii.c
    enc/utf_8.c
    encoding.c
    enum.c
    enumerator.c
    error.c
    eval.c
    file.c
    gc.c
    ${RUBY_GEN}/enc/encinit.c
    ${RUBY_GEN}/ext/extinit.c
    hash.c
    inits.c
    io.c
    io_buffer.c
    iseq.c
    load.c
    loadpath.c
    localeinit.c
    main.c
    marshal.c
    math.c
    memory_view.c
    missing/crypt.c
    missing/setproctitle.c
    node.c
    numeric.c
    object.c
    pack.c
    parse.c
    proc.c
    process.c
    ractor.c
    random.c
    range.c
    rational.c
    re.c
    regcomp.c
    regenc.c
    regerror.c
    regexec.c
    regparse.c
    ruby.c
    scheduler.c
    shape.c
    signal.c
    sprintf.c
    st.c
    strftime.c
    string.c
    struct.c
    symbol.c
    thread.c
    time.c
    transcode.c
    transient_heap.c
    util.c
    variable.c
    version.c
    vm.c
    vm_backtrace.c
    vm_dump.c
    vm_sync.c
    vm_trace.c
  INCLUDES
    "${RUBY_GEN}"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}"
    "${RUBY_SRC}/enc/unicode/15.0.0"
  DEFINITIONS
    "RUBY_EXPORT"
  OPTIONS
    -U_FORTIFY_SOURCE
    -D_FORTIFY_SOURCE=2
    -fstack-protector-strong
    -fno-strict-overflow
    -fvisibility=hidden
    -fexcess-precision=standard
)

# Context switch of fibers (assembly), by CPU.
ruby_objects(ruby_coroutine
  SRCDIR ../src
  SOURCES
    coroutine/${RUBY_COROUTINE}/Context.S
  INCLUDES
    "${RUBY_GEN}"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}"
    "${RUBY_SRC}/enc/unicode/15.0.0"
  DEFINITIONS
    "SYMBOL_PREFIX="
)

# The other encodings (enc/libenc.a) and the transcoders (enc/libtrans.a).
ruby_objects(ruby_enc
  SRCDIR ../src
  SOURCES
    enc/big5.c
    enc/cesu_8.c
    enc/cp949.c
    enc/emacs_mule.c
    enc/encdb.c
    enc/euc_jp.c
    enc/euc_kr.c
    enc/euc_tw.c
    enc/gb18030.c
    enc/gb2312.c
    enc/gbk.c
    enc/iso_8859_1.c
    enc/iso_8859_10.c
    enc/iso_8859_11.c
    enc/iso_8859_13.c
    enc/iso_8859_14.c
    enc/iso_8859_15.c
    enc/iso_8859_16.c
    enc/iso_8859_2.c
    enc/iso_8859_3.c
    enc/iso_8859_4.c
    enc/iso_8859_5.c
    enc/iso_8859_6.c
    enc/iso_8859_7.c
    enc/iso_8859_8.c
    enc/iso_8859_9.c
    enc/koi8_r.c
    enc/koi8_u.c
    enc/shift_jis.c
    enc/trans/big5.c
    enc/trans/cesu_8.c
    enc/trans/chinese.c
    enc/trans/ebcdic.c
    enc/trans/emoji.c
    enc/trans/emoji_iso2022_kddi.c
    enc/trans/emoji_sjis_docomo.c
    enc/trans/emoji_sjis_kddi.c
    enc/trans/emoji_sjis_softbank.c
    enc/trans/escape.c
    enc/trans/gb18030.c
    enc/trans/gbk.c
    enc/trans/iso2022.c
    enc/trans/japanese.c
    enc/trans/japanese_euc.c
    enc/trans/japanese_sjis.c
    enc/trans/korean.c
    enc/trans/single_byte.c
    enc/trans/transdb.c
    enc/trans/utf8_mac.c
    enc/trans/utf_16_32.c
    enc/utf_16be.c
    enc/utf_16le.c
    enc/utf_32be.c
    enc/utf_32le.c
    enc/windows_1250.c
    enc/windows_1251.c
    enc/windows_1252.c
    enc/windows_1253.c
    enc/windows_1254.c
    enc/windows_1257.c
    enc/windows_31j.c
  INCLUDES
    "${RUBY_GEN}"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}"
  DEFINITIONS
    "RUBY_EXPORT=1"
    "ONIG_ENC_REGISTER=rb_enc_register"
  OPTIONS
    -fPIC
)

# Extension continuation.
ruby_objects(ruby_ext_continuation
  SRCDIR ../../../src
  SOURCES
    ext/continuation/continuation.c
  INCLUDES
    "${RUBY_GEN}/ext/continuation"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/continuation"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension etc.
ruby_objects(ruby_ext_etc
  SRCDIR ../../../src
  SOURCES
    ext/etc/etc.c
  INCLUDES
    "${RUBY_GEN}/ext/etc"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/etc"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension fcntl.
ruby_objects(ruby_ext_fcntl
  SRCDIR ../../../src
  SOURCES
    ext/fcntl/fcntl.c
  INCLUDES
    "${RUBY_GEN}/ext/fcntl"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/fcntl"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension io/nonblock.
ruby_objects(ruby_ext_io_nonblock
  SRCDIR ../../../../src
  SOURCES
    ext/io/nonblock/nonblock.c
  INCLUDES
    "${RUBY_GEN}/ext/io/nonblock"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/io/nonblock"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension io/wait.
ruby_objects(ruby_ext_io_wait
  SRCDIR ../../../../src
  SOURCES
    ext/io/wait/wait.c
  INCLUDES
    "${RUBY_GEN}/ext/io/wait"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/io/wait"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension monitor.
ruby_objects(ruby_ext_monitor
  SRCDIR ../../../src
  SOURCES
    ext/monitor/monitor.c
  INCLUDES
    "${RUBY_GEN}/ext/monitor"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/monitor"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension objspace.
ruby_objects(ruby_ext_objspace
  SRCDIR ../../../src
  SOURCES
    ext/objspace/object_tracing.c
    ext/objspace/objspace.c
    ext/objspace/objspace_dump.c
  INCLUDES
    "${RUBY_GEN}/ext/objspace"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/objspace"
    "${RUBY_GEN}"
    "${RUBY_SRC}"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension pathname.
ruby_objects(ruby_ext_pathname
  SRCDIR ../../../src
  SOURCES
    ext/pathname/pathname.c
  INCLUDES
    "${RUBY_GEN}/ext/pathname"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/pathname"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension rbconfig/sizeof.
ruby_objects(ruby_ext_rbconfig_sizeof
  SRCDIR ../../../../src
  SOURCES
    ext/rbconfig/sizeof/limits.c
    ext/rbconfig/sizeof/sizes.c
  INCLUDES
    "${RUBY_GEN_ARCH}/ext/rbconfig/sizeof"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/rbconfig/sizeof"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension socket.
ruby_objects(ruby_ext_socket
  SRCDIR ../../../src
  SOURCES
    ext/socket/ancdata.c
    ext/socket/basicsocket.c
    ext/socket/constants.c
    ext/socket/ifaddr.c
    ext/socket/init.c
    ext/socket/ipsocket.c
    ext/socket/option.c
    ext/socket/raddrinfo.c
    ext/socket/socket.c
    ext/socket/sockssocket.c
    ext/socket/tcpserver.c
    ext/socket/tcpsocket.c
    ext/socket/udpsocket.c
    ext/socket/unixserver.c
    ext/socket/unixsocket.c
  INCLUDES
    "${RUBY_GEN}/ext/socket"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/socket"
    "${RUBY_GEN}"
    "${RUBY_SRC}"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension stringio.
ruby_objects(ruby_ext_stringio
  SRCDIR ../../../src
  SOURCES
    ext/stringio/stringio.c
  INCLUDES
    "${RUBY_GEN}/ext/stringio"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/stringio"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

# Extension strscan.
ruby_objects(ruby_ext_strscan
  SRCDIR ../../../src
  SOURCES
    ext/strscan/strscan.c
  INCLUDES
    "${RUBY_GEN}/ext/strscan"
    "${RUBY_GEN_ARCH}"
    "${RUBY_SRC}/include"
    "${RUBY_SRC}/ext/strscan"
    "${RUBY_SRC}"
  DEFINITIONS
    "RUBY_EXTCONF_H=\"extconf.h\""
)

add_executable(ruby ${RUBY_OBJECTS})
set_target_properties(ruby PROPERTIES LINKER_LANGUAGE C)
# Upstream exports the symbols of the executable (extension libraries use
# them). The symbols are those with default visibility: the interpreter is
# compiled with -fvisibility=hidden and marks its public functions.
target_link_options(ruby PRIVATE -fstack-protector-strong -rdynamic -Wl,-export-dynamic)
target_link_libraries(ruby PRIVATE rt dl m pthread)

cmake_minimum_required(VERSION 3.14)
project(tcl_gtest_suite C CXX)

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
# It loads libtcl9.1.so through its own RUNPATH or LD_LIBRARY_PATH. tests.cc
# runs a link or copy of it with the dltest/ fixture modules next to it.
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/tcltest (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# Test fixtures: the extension modules that load.test, unload.test and
# pkgMkIndex.test load from the dltest/ directory next to the executable
# (upstream unix/dltest), and the stub library they link. They are built from
# the upstream sources in upstream/ with the flags of the upstream build. They
# reach the interpreter under test only through the Tcl stubs table.
set(TCL_COMMON_DEFS
  "HAVE_BLKCNT_T=1"
  "HAVE_CAST_TO_UNION=1"
  "HAVE_CFMAKERAW=1"
  "HAVE_CLOCK_GETTIME=1"
  "HAVE_DECL_GETHOSTBYADDR_R=1"
  "HAVE_DECL_GETHOSTBYNAME_R=1"
  "HAVE_EVENTFD=1"
  "HAVE_FREEADDRINFO=1"
  "HAVE_FTS=1"
  "HAVE_GAI_STRERROR=1"
  "HAVE_GETADDRINFO=1"
  "HAVE_GETCWD=1"
  "HAVE_GETGRGID_R=1"
  "HAVE_GETGRGID_R_5=1"
  "HAVE_GETGRNAM_R=1"
  "HAVE_GETGRNAM_R_5=1"
  "HAVE_GETHOSTBYADDR_R=1"
  "HAVE_GETHOSTBYADDR_R_8=1"
  "HAVE_GETHOSTBYNAME_R=1"
  "HAVE_GETHOSTBYNAME_R_6=1"
  "HAVE_GETNAMEINFO=1"
  "HAVE_GETPWNAM_R=1"
  "HAVE_GETPWNAM_R_5=1"
  "HAVE_GETPWUID_R=1"
  "HAVE_GETPWUID_R_5=1"
  "HAVE_GMTIME_R=1"
  "HAVE_HIDDEN=1"
  "HAVE_INTPTR_T=1"
  "HAVE_INTTYPES_H=1"
  "HAVE_LANGINFO=1"
  "HAVE_LOCALTIME_R=1"
  "HAVE_MKSTEMP=1"
  "HAVE_MKSTEMPS=1"
  "HAVE_POSIX_SPAWNATTR_SETFLAGS=1"
  "HAVE_POSIX_SPAWNP=1"
  "HAVE_POSIX_SPAWN_FILE_ACTIONS_ADDDUP2=1"
  "HAVE_PSELECT=1"
  "HAVE_PTHREAD_ATFORK=1"
  "HAVE_PTHREAD_ATTR_SETSTACKSIZE=1"
  "HAVE_SIGNED_CHAR=1"
  "HAVE_STDINT_H=1"
  "HAVE_STDIO_H=1"
  "HAVE_STDLIB_H=1"
  "HAVE_STRINGS_H=1"
  "HAVE_STRING_H=1"
  "HAVE_STRUCT_ADDRINFO=1"
  "HAVE_STRUCT_IN6_ADDR=1"
  "HAVE_STRUCT_SOCKADDR_IN6=1"
  "HAVE_STRUCT_SOCKADDR_STORAGE=1"
  "HAVE_STRUCT_STAT_ST_BLKSIZE=1"
  "HAVE_STRUCT_STAT_ST_BLOCKS=1"
  "HAVE_STRUCT_STAT_ST_RDEV=1"
  "HAVE_SYS_EPOLL_H=1"
  "HAVE_SYS_EVENTFD_H=1"
  "HAVE_SYS_IOCTL_H=1"
  "HAVE_SYS_PARAM_H=1"
  "HAVE_SYS_STAT_H=1"
  "HAVE_SYS_TIME_H=1"
  "HAVE_SYS_TYPES_H=1"
  "HAVE_TERMIOS_H=1"
  "HAVE_TIMEZONE_VAR=1"
  "HAVE_TM_GMTOFF=1"
  "HAVE_UINTPTR_T=1"
  "HAVE_UNISTD_H=1"
  "HAVE_VFORK=1"
  "HAVE_WAITPID=1"
  "MP_FIXED_CUTOFFS"
  "MP_PREC=4"
  "NDEBUG=1"
  "NOTIFIER_EPOLL=1"
  "NO_UNION_WAIT=1"
  "PACKAGE_BUGREPORT=\"\""
  "PACKAGE_NAME=\"tcl\""
  "PACKAGE_STRING=\"tcl 9.1\""
  "PACKAGE_TARNAME=\"tcl\""
  "PACKAGE_URL=\"\""
  "PACKAGE_VERSION=\"9.1\""
  "STDC_HEADERS=1"
  "TCL_CFGVAL_ENCODING=\"utf-8\""
  "TCL_CFG_OPTIMIZED=1"
  "TCL_SHLIB_EXT=\".so\""
  "TCL_UNLOAD_DLLS=1"
  "TCL_WIDE_INT_IS_LONG=1"
  "TCL_WITH_INTERNAL_ZLIB=1"
  "ZIPFS_BUILD=1"
  "_LARGEFILE64_SOURCE=1"
  "_REENTRANT=1"
  "_THREAD_SAFE=1"
  "MODULE_SCOPE=extern __attribute__((__visibility__(\"hidden\")))"
)
set(TCL_COMMON_OPTS -pipe -finput-charset=UTF-8 -fextended-identifiers -fno-common)
set(UP ${CMAKE_CURRENT_SOURCE_DIR}/upstream)
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_library(tclstub STATIC
  upstream/generic/tclStubLib.c
  upstream/generic/tclStubCall.c
  upstream/generic/tclStubLibTbl.c
  upstream/generic/tclTomMathStubLib.c
  upstream/generic/tclOOStubLib.c)
set_target_properties(tclstub PROPERTIES C_STANDARD 23 C_EXTENSIONS ON)
target_compile_definitions(tclstub PRIVATE ${TCL_COMMON_DEFS} STATIC_BUILD)
target_compile_options(tclstub PRIVATE ${TCL_COMMON_OPTS} -fno-lto)
target_include_directories(tclstub PRIVATE ${UP}/unix ${UP}/generic ${UP}/libtommath)
set_source_files_properties(upstream/generic/tclStubCall.c PROPERTIES COMPILE_DEFINITIONS
  "CFG_RUNTIME_BINDIR=\"/usr/local/bin\";CFG_RUNTIME_DLLFILE=\"libtcl9.1.so\";CFG_RUNTIME_LIBDIR=\"/usr/local/lib\"")
set(TCLT_DLTEST_MODULES)
foreach(n pkga pkgb pkgc pkgd pkge pkgt pkgua pkgooa)
  add_library(tcl9${n} MODULE upstream/unix/dltest/${n}.c)
  set_target_properties(tcl9${n} PROPERTIES PREFIX "" OUTPUT_NAME tcl9${n}
      C_STANDARD 23 C_EXTENSIONS ON LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dltest)
  target_compile_definitions(tcl9${n} PRIVATE ${TCL_COMMON_DEFS} USE_TCL_STUBS TCL_NO_DEPRECATED=1)
  target_compile_options(tcl9${n} PRIVATE ${TCL_COMMON_OPTS})
  target_include_directories(tcl9${n} PRIVATE ${UP}/generic)
  target_link_libraries(tcl9${n} PRIVATE tclstub)
  list(APPEND TCLT_DLTEST_MODULES tcl9${n})
endforeach()

# upstream/tests holds the upstream tests/*.test files (and their data files)
# unchanged, upstream/library the Tcl script library that the shell needs at
# run time. tests.cc copies upstream/tests into a scratch directory for each
# test file, so the tests (which write files next to themselves) never touch
# this tree. tests.txt lists the scored sub-tests.
add_executable(harvest_gtest tests.cc)
add_dependencies(harvest_gtest ${TCLT_DLTEST_MODULES})
target_include_directories(harvest_gtest PRIVATE glue)
target_compile_definitions(harvest_gtest PRIVATE
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}"
    TCLT_UPSTREAM_DIR="${UP}"
    TCLT_DLTEST_DIR="${CMAKE_BINARY_DIR}/dltest"
    TCLT_LIST_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests.txt")
target_link_libraries(harvest_gtest PRIVATE GTest::gtest_main)

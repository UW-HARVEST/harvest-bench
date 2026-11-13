cmake_minimum_required(VERSION 3.21)
project(tcl C)

# Tcl 9.1.0 (verbatim sources in this directory) built into:
#   libtcl9.1.so  the interpreter library
#   tclsh         the command-line shell
#   tcltest       tclsh plus the test-support commands (tclTest*.c) that the
#                 upstream test suite (tests/*.test) needs
# The compiler flags are those of the upstream autotools build (unix/configure,
# then `make -n -B`) on Linux/glibc. -D__CHAR_UNSIGNED__ is not set: the compiler
# defines it itself where char is unsigned (aarch64) and not where it is signed (x86_64).

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(TCL_PREFIX "/usr/local" CACHE STRING "Install prefix compiled into the library")
find_package(Threads REQUIRED)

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
set(TCL_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR}/unix
    ${CMAKE_CURRENT_SOURCE_DIR}/generic ${CMAKE_CURRENT_SOURCE_DIR}/libtommath
    ${CMAKE_CURRENT_SOURCE_DIR}/compat/zlib)

# ---- libtcl9.1.so
set(TCL_SOURCES
  compat/zlib/adler32.c
  compat/zlib/compress.c
  compat/zlib/crc32.c
  compat/zlib/deflate.c
  compat/zlib/infback.c
  compat/zlib/inffast.c
  compat/zlib/inflate.c
  compat/zlib/inftrees.c
  compat/zlib/trees.c
  compat/zlib/uncompr.c
  compat/zlib/zutil.c
  generic/regcomp.c
  generic/regerror.c
  generic/regexec.c
  generic/regfree.c
  generic/tclAlloc.c
  generic/tclArithSeries.c
  generic/tclAssembly.c
  generic/tclAsync.c
  generic/tclBasic.c
  generic/tclBinary.c
  generic/tclCkalloc.c
  generic/tclClock.c
  generic/tclClockFmt.c
  generic/tclCmdAH.c
  generic/tclCmdIL.c
  generic/tclCmdMZ.c
  generic/tclCompCmds.c
  generic/tclCompCmdsGR.c
  generic/tclCompCmdsSZ.c
  generic/tclCompExpr.c
  generic/tclCompile.c
  generic/tclConfig.c
  generic/tclDate.c
  generic/tclDictObj.c
  generic/tclDisassemble.c
  generic/tclEncoding.c
  generic/tclEnsemble.c
  generic/tclEnv.c
  generic/tclEvent.c
  generic/tclExecute.c
  generic/tclFCmd.c
  generic/tclFileName.c
  generic/tclGet.c
  generic/tclGrapheme.c
  generic/tclHash.c
  generic/tclHistory.c
  generic/tclIO.c
  generic/tclIOCmd.c
  generic/tclIOGT.c
  generic/tclIORChan.c
  generic/tclIORTrans.c
  generic/tclIOSock.c
  generic/tclIOUtil.c
  generic/tclIcu.c
  generic/tclIndexObj.c
  generic/tclInterp.c
  generic/tclLink.c
  generic/tclListObj.c
  generic/tclListTypes.c
  generic/tclLiteral.c
  generic/tclLoad.c
  generic/tclMain.c
  generic/tclNamesp.c
  generic/tclNotify.c
  generic/tclOO.c
  generic/tclOOBasic.c
  generic/tclOOCall.c
  generic/tclOODefineCmds.c
  generic/tclOOInfo.c
  generic/tclOOMethod.c
  generic/tclOOProp.c
  generic/tclOOStubInit.c
  generic/tclObj.c
  generic/tclOptimize.c
  generic/tclPanic.c
  generic/tclParse.c
  generic/tclPathObj.c
  generic/tclPipe.c
  generic/tclPkg.c
  generic/tclPkgConfig.c
  generic/tclPosixStr.c
  generic/tclPreserve.c
  generic/tclProc.c
  generic/tclProcess.c
  generic/tclRegexp.c
  generic/tclResolve.c
  generic/tclResult.c
  generic/tclScan.c
  generic/tclStrIdxTree.c
  generic/tclStrToD.c
  generic/tclStringObj.c
  generic/tclStubInit.c
  generic/tclThread.c
  generic/tclThreadAlloc.c
  generic/tclThreadStorage.c
  generic/tclTimer.c
  generic/tclTomMathInterface.c
  generic/tclTrace.c
  generic/tclUtf.c
  generic/tclUtil.c
  generic/tclVar.c
  generic/tclZipfs.c
  generic/tclZlib.c
  libtommath/bn_mp_add.c
  libtommath/bn_mp_add_d.c
  libtommath/bn_mp_and.c
  libtommath/bn_mp_clamp.c
  libtommath/bn_mp_clear.c
  libtommath/bn_mp_clear_multi.c
  libtommath/bn_mp_cmp.c
  libtommath/bn_mp_cmp_d.c
  libtommath/bn_mp_cmp_mag.c
  libtommath/bn_mp_cnt_lsb.c
  libtommath/bn_mp_copy.c
  libtommath/bn_mp_count_bits.c
  libtommath/bn_mp_div.c
  libtommath/bn_mp_div_2.c
  libtommath/bn_mp_div_2d.c
  libtommath/bn_mp_div_d.c
  libtommath/bn_mp_exch.c
  libtommath/bn_mp_expt_n.c
  libtommath/bn_mp_get_mag_u64.c
  libtommath/bn_mp_grow.c
  libtommath/bn_mp_init.c
  libtommath/bn_mp_init_copy.c
  libtommath/bn_mp_init_i64.c
  libtommath/bn_mp_init_multi.c
  libtommath/bn_mp_init_set.c
  libtommath/bn_mp_init_size.c
  libtommath/bn_mp_init_u64.c
  libtommath/bn_mp_lshd.c
  libtommath/bn_mp_mod.c
  libtommath/bn_mp_mod_2d.c
  libtommath/bn_mp_mul.c
  libtommath/bn_mp_mul_2.c
  libtommath/bn_mp_mul_2d.c
  libtommath/bn_mp_mul_d.c
  libtommath/bn_mp_neg.c
  libtommath/bn_mp_or.c
  libtommath/bn_mp_pack.c
  libtommath/bn_mp_pack_count.c
  libtommath/bn_mp_radix_size.c
  libtommath/bn_mp_radix_smap.c
  libtommath/bn_mp_read_radix.c
  libtommath/bn_mp_rshd.c
  libtommath/bn_mp_set_i64.c
  libtommath/bn_mp_set_u64.c
  libtommath/bn_mp_shrink.c
  libtommath/bn_mp_signed_rsh.c
  libtommath/bn_mp_sqr.c
  libtommath/bn_mp_sqrt.c
  libtommath/bn_mp_sub.c
  libtommath/bn_mp_sub_d.c
  libtommath/bn_mp_to_radix.c
  libtommath/bn_mp_to_ubin.c
  libtommath/bn_mp_ubin_size.c
  libtommath/bn_mp_unpack.c
  libtommath/bn_mp_xor.c
  libtommath/bn_mp_zero.c
  libtommath/bn_s_mp_add.c
  libtommath/bn_s_mp_balance_mul.c
  libtommath/bn_s_mp_div_3.c
  libtommath/bn_s_mp_karatsuba_mul.c
  libtommath/bn_s_mp_karatsuba_sqr.c
  libtommath/bn_s_mp_mul_digs.c
  libtommath/bn_s_mp_mul_digs_fast.c
  libtommath/bn_s_mp_reverse.c
  libtommath/bn_s_mp_sqr.c
  libtommath/bn_s_mp_sqr_fast.c
  libtommath/bn_s_mp_sub.c
  libtommath/bn_s_mp_toom_mul.c
  libtommath/bn_s_mp_toom_sqr.c
  unix/tclEpollNotfy.c
  unix/tclKqueueNotfy.c
  unix/tclLoadDl.c
  unix/tclSelectNotfy.c
  unix/tclUnixChan.c
  unix/tclUnixCompat.c
  unix/tclUnixEvent.c
  unix/tclUnixFCmd.c
  unix/tclUnixFile.c
  unix/tclUnixInit.c
  unix/tclUnixPipe.c
  unix/tclUnixSock.c
  unix/tclUnixThrd.c
  unix/tclUnixTime.c
  utf8proc/utf8proc.c
)
add_library(tcl SHARED ${TCL_SOURCES})
set_target_properties(tcl PROPERTIES OUTPUT_NAME tcl9.1)
target_compile_definitions(tcl PRIVATE ${TCL_COMMON_DEFS} BUILD_tcl UTF8PROC_STATIC)
target_compile_options(tcl PRIVATE ${TCL_COMMON_OPTS})
target_include_directories(tcl PRIVATE ${TCL_INCLUDES})
target_link_libraries(tcl PRIVATE Threads::Threads ${CMAKE_DL_LIBS} rt m)
target_link_options(tcl PRIVATE -Wl,--export-dynamic)

# Per-file settings from the upstream Makefile
set(TCL_CFG_DIRS
  CFG_INSTALL_BINDIR="${TCL_PREFIX}/bin" CFG_INSTALL_LIBDIR="${TCL_PREFIX}/lib"
  CFG_INSTALL_SCRDIR="${TCL_PREFIX}/lib/tcl9.1" CFG_RUNTIME_BINDIR="${TCL_PREFIX}/bin"
  CFG_RUNTIME_LIBDIR="${TCL_PREFIX}/lib" CFG_RUNTIME_SCRDIR="${TCL_PREFIX}/lib/tcl9.1")
set_source_files_properties(generic/tclInterp.c PROPERTIES COMPILE_DEFINITIONS
  "${TCL_CFG_DIRS};TCL_BUILDTIME_BINDIR=\"\";TCL_BUILDTIME_SCRDIR=\"\"")
set_source_files_properties(generic/tclPkgConfig.c PROPERTIES COMPILE_DEFINITIONS
  "${TCL_CFG_DIRS};CFG_INSTALL_DOCDIR=\"${TCL_PREFIX}/share/man\";CFG_INSTALL_INCDIR=\"${TCL_PREFIX}/include\";CFG_RUNTIME_DLLFILE=\"libtcl9.1.so\";CFG_RUNTIME_DOCDIR=\"${TCL_PREFIX}/share/man\";CFG_RUNTIME_INCDIR=\"${TCL_PREFIX}/include\"")
set_source_files_properties(generic/tclZipfs.c PROPERTIES COMPILE_DEFINITIONS
  "CFG_RUNTIME_DLLFILE=\"libtcl9.1.so\";CFG_RUNTIME_LIBDIR=\"${TCL_PREFIX}/lib\";_GNU_SOURCE"
  INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/compat/zlib/contrib/minizip")
set_source_files_properties(unix/tclUnixFile.c PROPERTIES COMPILE_DEFINITIONS
  "CFG_RUNTIME_DLLFILE=\"libtcl9.1.so\";CFG_RUNTIME_LIBDIR=\"${TCL_PREFIX}/lib\";_GNU_SOURCE")
set_source_files_properties(unix/tclUnixInit.c PROPERTIES COMPILE_DEFINITIONS
  "TCL_LIBRARY=\"${TCL_PREFIX}/lib/tcl9.1\";TCL_PACKAGE_PATH=\"${TCL_PREFIX}/lib\"")

# ---- libtclstub.a (stub libraries, linked into the shells)
add_library(tclstub STATIC
  generic/tclStubLib.c
  generic/tclStubCall.c
  generic/tclStubLibTbl.c
  generic/tclTomMathStubLib.c
  generic/tclOOStubLib.c
)
set_target_properties(tclstub PROPERTIES OUTPUT_NAME tclstub)
target_compile_definitions(tclstub PRIVATE ${TCL_COMMON_DEFS} STATIC_BUILD)
target_compile_options(tclstub PRIVATE ${TCL_COMMON_OPTS} -fno-lto)
target_include_directories(tclstub PRIVATE ${TCL_INCLUDES})
set_source_files_properties(generic/tclStubCall.c PROPERTIES COMPILE_DEFINITIONS
  "CFG_RUNTIME_BINDIR=\"${TCL_PREFIX}/bin\";CFG_RUNTIME_DLLFILE=\"libtcl9.1.so\";CFG_RUNTIME_LIBDIR=\"${TCL_PREFIX}/lib\"")

# ---- tclsh
add_executable(tclsh unix/tclAppInit.c)
target_compile_definitions(tclsh PRIVATE ${TCL_COMMON_DEFS})
target_compile_options(tclsh PRIVATE ${TCL_COMMON_OPTS})
target_include_directories(tclsh PRIVATE ${TCL_INCLUDES})
target_link_libraries(tclsh PRIVATE tcl tclstub Threads::Threads ${CMAKE_DL_LIBS} rt m)
target_link_options(tclsh PRIVATE -Wl,--export-dynamic)

# ---- tcltest: tclAppInit.c built with -DTCL_TEST, plus the test-support commands
add_executable(tcltest
  generic/tclTest.c generic/tclTestObj.c generic/tclTestProcBodyObj.c generic/tclTestABSList.c
  generic/tclMutexTest.c generic/tclThreadTest.c unix/tclUnixTest.c)
add_library(tcltest_init OBJECT unix/tclAppInit.c)
target_sources(tcltest PRIVATE $<TARGET_OBJECTS:tcltest_init>)
foreach(t tcltest tcltest_init)
  target_compile_definitions(${t} PRIVATE ${TCL_COMMON_DEFS})
  target_compile_options(${t} PRIVATE ${TCL_COMMON_OPTS})
  target_include_directories(${t} PRIVATE ${TCL_INCLUDES})
endforeach()
target_compile_definitions(tcltest_init PRIVATE TCL_TEST TCL_BUILDTIME_LIBRARY=\"\")
target_link_libraries(tcltest PRIVATE tcl tclstub Threads::Threads ${CMAKE_DL_LIBS} rt m)
target_link_options(tcltest PRIVATE -Wl,--export-dynamic)


# ---- dltest: shared libraries that the upstream load/unload/pkgMkIndex tests
# load; the tests look for them in the dltest directory next to the executable.
set(TCL_DLTEST_LIBS)
foreach(n pkga pkgb pkgc pkgd pkge pkgt pkgua pkgooa)
  add_library(tcl9${n} MODULE unix/dltest/${n}.c)
  set_target_properties(tcl9${n} PROPERTIES PREFIX "" OUTPUT_NAME tcl9${n}
      LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dltest)
  target_compile_definitions(tcl9${n} PRIVATE ${TCL_COMMON_DEFS} USE_TCL_STUBS TCL_NO_DEPRECATED=1)
  target_compile_options(tcl9${n} PRIVATE ${TCL_COMMON_OPTS})
  target_include_directories(tcl9${n} PRIVATE ${TCL_INCLUDES})
  target_link_libraries(tcl9${n} PRIVATE tclstub)
  list(APPEND TCL_DLTEST_LIBS tcl9${n})
endforeach()
add_dependencies(tcltest ${TCL_DLTEST_LIBS})

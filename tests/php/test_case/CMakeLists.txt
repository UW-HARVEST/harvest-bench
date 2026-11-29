cmake_minimum_required(VERSION 3.14)
project(php C ASM)

# PHP 8.4.27, the CLI SAPI with the extensions that `./configure --disable-all
# --disable-cgi --disable-phpdbg --without-pear --without-pcre-jit` builds:
# Core, date, hash, json, pcre (bundled PCRE2, no JIT), random, Reflection,
# SPL, standard. NTS (no threads), no external libraries.
#
# The source list and the flags below are what that upstream build uses,
# read from `make -n -B`: one object library per compile group (a directory
# with one set of include paths and flags). Generated files that upstream
# creates during configure are written out once, unchanged, in this tree:
# main/php_config.h, main/build-defs.h, Zend/zend_config.h,
# ext/date/lib/timelib_config.h and main/internal_functions_cli.c. The
# generated parser and scanner sources are the ones in the release tarball.

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Upstream builds with -O2, -ffp-contract=off (below) and -g. Keep -O2 here
# rather than CMake's Release default of -O3.
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_EXTENSIONS ON)

set(PHP_OBJECTS)

add_library(php_ext_date_0 OBJECT
  ext/date/php_date.c
)
target_include_directories(php_ext_date_0 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_date_0 PRIVATE
  HAVE_TIMELIB_CONFIG_H=1
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_date_0 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden -fwrapv)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_date_0>)

add_library(php_ext_date_lib_1 OBJECT
  ext/date/lib/astro.c
  ext/date/lib/dow.c
  ext/date/lib/interval.c
  ext/date/lib/parse_date.c
  ext/date/lib/parse_iso_intervals.c
  ext/date/lib/parse_posix.c
  ext/date/lib/parse_tz.c
  ext/date/lib/timelib.c
  ext/date/lib/tm2unixtime.c
  ext/date/lib/unixtime2tm.c
)
target_include_directories(php_ext_date_lib_1 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_date_lib_1 PRIVATE
  HAVE_TIMELIB_CONFIG_H=1
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_date_lib_1 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden -fwrapv)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_date_lib_1>)

add_library(php_ext_pcre_pcre2lib_2 OBJECT
  ext/pcre/pcre2lib/pcre2_auto_possess.c
  ext/pcre/pcre2lib/pcre2_chartables.c
  ext/pcre/pcre2lib/pcre2_chkdint.c
  ext/pcre/pcre2lib/pcre2_compile.c
  ext/pcre/pcre2lib/pcre2_config.c
  ext/pcre/pcre2lib/pcre2_context.c
  ext/pcre/pcre2lib/pcre2_convert.c
  ext/pcre/pcre2lib/pcre2_dfa_match.c
  ext/pcre/pcre2lib/pcre2_error.c
  ext/pcre/pcre2lib/pcre2_extuni.c
  ext/pcre/pcre2lib/pcre2_find_bracket.c
  ext/pcre/pcre2lib/pcre2_jit_compile.c
  ext/pcre/pcre2lib/pcre2_maketables.c
  ext/pcre/pcre2lib/pcre2_match.c
  ext/pcre/pcre2lib/pcre2_match_data.c
  ext/pcre/pcre2lib/pcre2_newline.c
  ext/pcre/pcre2lib/pcre2_ord2utf.c
  ext/pcre/pcre2lib/pcre2_pattern_info.c
  ext/pcre/pcre2lib/pcre2_script_run.c
  ext/pcre/pcre2lib/pcre2_serialize.c
  ext/pcre/pcre2lib/pcre2_string_utils.c
  ext/pcre/pcre2lib/pcre2_study.c
  ext/pcre/pcre2lib/pcre2_substitute.c
  ext/pcre/pcre2lib/pcre2_substring.c
  ext/pcre/pcre2lib/pcre2_tables.c
  ext/pcre/pcre2lib/pcre2_ucd.c
  ext/pcre/pcre2lib/pcre2_valid_utf.c
  ext/pcre/pcre2lib/pcre2_xclass.c
)
target_include_directories(php_ext_pcre_pcre2lib_2 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/pcre"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/pcre/pcre2lib"
)
target_compile_definitions(php_ext_pcre_pcre2lib_2 PRIVATE
  HAVE_CONFIG_H
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_pcre_pcre2lib_2 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_pcre_pcre2lib_2>)

add_library(php_ext_pcre_3 OBJECT
  ext/pcre/php_pcre.c
)
target_include_directories(php_ext_pcre_3 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/pcre"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/pcre/pcre2lib"
)
target_compile_definitions(php_ext_pcre_3 PRIVATE
  HAVE_CONFIG_H
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_pcre_3 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_pcre_3>)

add_library(php_ext_hash_sha3_generic64lc_4 OBJECT
  ext/hash/sha3/generic64lc/KeccakHash.c
  ext/hash/sha3/generic64lc/KeccakP-1600-opt64.c
  ext/hash/sha3/generic64lc/KeccakSponge.c
)
target_include_directories(php_ext_hash_sha3_generic64lc_4 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/hash"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/hash/sha3/generic64lc"
)
target_compile_definitions(php_ext_hash_sha3_generic64lc_4 PRIVATE
  KeccakP200_excluded
  KeccakP400_excluded
  KeccakP800_excluded
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_hash_sha3_generic64lc_4 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_hash_sha3_generic64lc_4>)

add_library(php_ext_hash_5 OBJECT
  ext/hash/hash.c
  ext/hash/hash_adler32.c
  ext/hash/hash_crc32.c
  ext/hash/hash_fnv.c
  ext/hash/hash_gost.c
  ext/hash/hash_haval.c
  ext/hash/hash_joaat.c
  ext/hash/hash_md.c
  ext/hash/hash_murmur.c
  ext/hash/hash_ripemd.c
  ext/hash/hash_sha.c
  ext/hash/hash_sha3.c
  ext/hash/hash_sha_ni.c
  ext/hash/hash_sha_sse2.c
  ext/hash/hash_snefru.c
  ext/hash/hash_tiger.c
  ext/hash/hash_whirlpool.c
  ext/hash/hash_xxhash.c
)
target_include_directories(php_ext_hash_5 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/hash"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/hash/sha3/generic64lc"
)
target_compile_definitions(php_ext_hash_5 PRIVATE
  KeccakP200_excluded
  KeccakP400_excluded
  KeccakP800_excluded
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_hash_5 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_hash_5>)

add_library(php_ext_hash_murmur_6 OBJECT
  ext/hash/murmur/PMurHash.c
  ext/hash/murmur/PMurHash128.c
)
target_include_directories(php_ext_hash_murmur_6 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/hash"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/hash/sha3/generic64lc"
)
target_compile_definitions(php_ext_hash_murmur_6 PRIVATE
  KeccakP200_excluded
  KeccakP400_excluded
  KeccakP800_excluded
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_hash_murmur_6 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_hash_murmur_6>)

add_library(php_ext_json_7 OBJECT
  ext/json/json.c
  ext/json/json_encoder.c
  ext/json/json_parser.tab.c
  ext/json/json_scanner.c
)
target_include_directories(php_ext_json_7 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/json"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_json_7 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_json_7 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_json_7>)

add_library(php_ext_random_8 OBJECT
  ext/random/csprng.c
  ext/random/engine_mt19937.c
  ext/random/engine_pcgoneseq128xslrr64.c
  ext/random/engine_secure.c
  ext/random/engine_user.c
  ext/random/engine_xoshiro256starstar.c
  ext/random/gammasection.c
  ext/random/random.c
  ext/random/randomizer.c
  ext/random/zend_utils.c
)
target_include_directories(php_ext_random_8 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/random"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_random_8 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_random_8 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_random_8>)

add_library(php_ext_reflection_9 OBJECT
  ext/reflection/php_reflection.c
)
target_include_directories(php_ext_reflection_9 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/reflection"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_reflection_9 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_reflection_9 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_reflection_9>)

add_library(php_ext_spl_10 OBJECT
  ext/spl/php_spl.c
  ext/spl/spl_array.c
  ext/spl/spl_directory.c
  ext/spl/spl_dllist.c
  ext/spl/spl_exceptions.c
  ext/spl/spl_fixedarray.c
  ext/spl/spl_functions.c
  ext/spl/spl_heap.c
  ext/spl/spl_iterators.c
  ext/spl/spl_observer.c
)
target_include_directories(php_ext_spl_10 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/spl"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_spl_10 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_spl_10 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_spl_10>)

add_library(php_ext_standard_11 OBJECT
  ext/standard/array.c
  ext/standard/assert.c
  ext/standard/base64.c
  ext/standard/basic_functions.c
  ext/standard/browscap.c
  ext/standard/crc32.c
  ext/standard/crc32_x86.c
  ext/standard/credits.c
  ext/standard/crypt.c
  ext/standard/crypt_blowfish.c
  ext/standard/crypt_freesec.c
  ext/standard/crypt_sha256.c
  ext/standard/crypt_sha512.c
  ext/standard/css.c
  ext/standard/datetime.c
  ext/standard/dir.c
  ext/standard/dl.c
  ext/standard/dns.c
  ext/standard/exec.c
  ext/standard/file.c
  ext/standard/filestat.c
  ext/standard/filters.c
  ext/standard/flock_compat.c
  ext/standard/formatted_print.c
  ext/standard/fsock.c
  ext/standard/ftok.c
  ext/standard/ftp_fopen_wrapper.c
  ext/standard/head.c
  ext/standard/hrtime.c
  ext/standard/html.c
  ext/standard/http.c
  ext/standard/http_fopen_wrapper.c
  ext/standard/image.c
  ext/standard/incomplete_class.c
  ext/standard/info.c
  ext/standard/iptc.c
  ext/standard/levenshtein.c
  ext/standard/link.c
  ext/standard/mail.c
  ext/standard/math.c
  ext/standard/md5.c
  ext/standard/metaphone.c
  ext/standard/microtime.c
  ext/standard/net.c
  ext/standard/pack.c
  ext/standard/pageinfo.c
  ext/standard/password.c
  ext/standard/php_crypt_r.c
  ext/standard/php_fopen_wrapper.c
  ext/standard/proc_open.c
  ext/standard/quot_print.c
  ext/standard/scanf.c
  ext/standard/sha1.c
  ext/standard/soundex.c
  ext/standard/streamsfuncs.c
  ext/standard/string.c
  ext/standard/strnatcmp.c
  ext/standard/syslog.c
  ext/standard/type.c
  ext/standard/uniqid.c
  ext/standard/url.c
  ext/standard/url_scanner_ex.c
  ext/standard/user_filters.c
  ext/standard/uuencode.c
  ext/standard/var.c
  ext/standard/var_unserializer.c
  ext/standard/versioning.c
)
target_include_directories(php_ext_standard_11 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/standard"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_standard_11 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_standard_11 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_standard_11>)

add_library(php_ext_standard_libavifinfo_12 OBJECT
  ext/standard/libavifinfo/avifinfo.c
)
target_include_directories(php_ext_standard_libavifinfo_12 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/standard"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_ext_standard_libavifinfo_12 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_ext_standard_libavifinfo_12 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_ext_standard_libavifinfo_12>)

# Fiber context switch (assembly): the file pair of the CPU, as Zend/Zend.m4 picks it
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
  set(PHP_FIBER_ASM arm64_aapcs_elf_gas)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  set(PHP_FIBER_ASM x86_64_sysv_elf_gas)
else()
  message(FATAL_ERROR "unsupported CPU for the fiber assembly: ${CMAKE_SYSTEM_PROCESSOR}")
endif()
add_library(php_Zend_asm_13 OBJECT Zend/asm/jump_${PHP_FIBER_ASM}.S Zend/asm/make_${PHP_FIBER_ASM}.S)
target_include_directories(php_Zend_asm_13 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend/asm"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_Zend_asm_13 PRIVATE
  SHADOW_STACK_SYSCALL=0
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_Zend_asm_13 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_Zend_asm_13>)

add_library(php_TSRM_14 OBJECT
  TSRM/TSRM.c
)
target_include_directories(php_TSRM_14 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_TSRM_14 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_TSRM_14 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_TSRM_14>)

add_library(php_main_15 OBJECT
  main/SAPI.c
  main/explicit_bzero.c
  main/fopen_wrappers.c
  main/getopt.c
  main/internal_functions_cli.c
  main/main.c
  main/network.c
  main/output.c
  main/php_content_types.c
  main/php_ini.c
  main/php_ini_builder.c
  main/php_odbc_utils.c
  main/php_open_temporary_file.c
  main/php_scandir.c
  main/php_syslog.c
  main/php_ticks.c
  main/php_variables.c
  main/reentrancy.c
  main/rfc1867.c
  main/safe_bcmp.c
  main/snprintf.c
  main/spprintf.c
  main/strlcat.c
  main/strlcpy.c
)
target_include_directories(php_main_15 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_main_15 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_main_15 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_main_15>)

add_library(php_main_16 OBJECT
  main/debug_gdb_scripts.c
)
target_include_directories(php_main_16 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_main_16 PRIVATE
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_main_16 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_main_16>)

add_library(php_main_streams_17 OBJECT
  main/streams/cast.c
  main/streams/filter.c
  main/streams/glob_wrapper.c
  main/streams/memory.c
  main/streams/mmap.c
  main/streams/plain_wrapper.c
  main/streams/streams.c
  main/streams/transports.c
  main/streams/userspace.c
  main/streams/xp_socket.c
)
target_include_directories(php_main_streams_17 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/main/streams"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_main_streams_17 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_main_streams_17 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_main_streams_17>)

add_library(php_Zend_Optimizer_18 OBJECT
  Zend/Optimizer/block_pass.c
  Zend/Optimizer/compact_literals.c
  Zend/Optimizer/compact_vars.c
  Zend/Optimizer/dce.c
  Zend/Optimizer/dfa_pass.c
  Zend/Optimizer/escape_analysis.c
  Zend/Optimizer/nop_removal.c
  Zend/Optimizer/optimize_func_calls.c
  Zend/Optimizer/optimize_temp_vars_5.c
  Zend/Optimizer/pass1.c
  Zend/Optimizer/pass3.c
  Zend/Optimizer/sccp.c
  Zend/Optimizer/scdf.c
  Zend/Optimizer/zend_call_graph.c
  Zend/Optimizer/zend_cfg.c
  Zend/Optimizer/zend_dfg.c
  Zend/Optimizer/zend_dump.c
  Zend/Optimizer/zend_func_info.c
  Zend/Optimizer/zend_inference.c
  Zend/Optimizer/zend_optimizer.c
  Zend/Optimizer/zend_ssa.c
)
target_include_directories(php_Zend_Optimizer_18 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
)
target_compile_definitions(php_Zend_Optimizer_18 PRIVATE
  SHADOW_STACK_SYSCALL=0
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_Zend_Optimizer_18 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_Zend_Optimizer_18>)

add_library(php_Zend_19 OBJECT
  Zend/zend.c
  Zend/zend_API.c
  Zend/zend_alloc.c
  Zend/zend_ast.c
  Zend/zend_atomic.c
  Zend/zend_attributes.c
  Zend/zend_builtin_functions.c
  Zend/zend_call_stack.c
  Zend/zend_closures.c
  Zend/zend_compile.c
  Zend/zend_constants.c
  Zend/zend_cpuinfo.c
  Zend/zend_default_classes.c
  Zend/zend_dtrace.c
  Zend/zend_enum.c
  Zend/zend_exceptions.c
  Zend/zend_execute.c
  Zend/zend_execute_API.c
  Zend/zend_extensions.c
  Zend/zend_fibers.c
  Zend/zend_float.c
  Zend/zend_frameless_function.c
  Zend/zend_gc.c
  Zend/zend_gdb.c
  Zend/zend_generators.c
  Zend/zend_hash.c
  Zend/zend_highlight.c
  Zend/zend_hrtime.c
  Zend/zend_inheritance.c
  Zend/zend_ini.c
  Zend/zend_ini_parser.c
  Zend/zend_ini_scanner.c
  Zend/zend_interfaces.c
  Zend/zend_iterators.c
  Zend/zend_language_parser.c
  Zend/zend_language_scanner.c
  Zend/zend_lazy_objects.c
  Zend/zend_list.c
  Zend/zend_llist.c
  Zend/zend_max_execution_timer.c
  Zend/zend_multibyte.c
  Zend/zend_object_handlers.c
  Zend/zend_objects.c
  Zend/zend_objects_API.c
  Zend/zend_observer.c
  Zend/zend_opcode.c
  Zend/zend_operators.c
  Zend/zend_property_hooks.c
  Zend/zend_ptr_stack.c
  Zend/zend_signal.c
  Zend/zend_smart_str.c
  Zend/zend_sort.c
  Zend/zend_stack.c
  Zend/zend_stream.c
  Zend/zend_string.c
  Zend/zend_strtod.c
  Zend/zend_system_id.c
  Zend/zend_variables.c
  Zend/zend_virtual_cwd.c
  Zend/zend_vm_opcodes.c
  Zend/zend_weakrefs.c
)
target_include_directories(php_Zend_19 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
)
target_compile_definitions(php_Zend_19 PRIVATE
  SHADOW_STACK_SYSCALL=0
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_Zend_19 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_Zend_19>)

add_library(php_sapi_cli_20 OBJECT
  sapi/cli/php_cli.c
  sapi/cli/php_cli_process_title.c
  sapi/cli/php_cli_server.c
  sapi/cli/php_http_parser.c
  sapi/cli/ps_title.c
)
target_include_directories(php_sapi_cli_20 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/sapi/cli"
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
target_compile_definitions(php_sapi_cli_20 PRIVATE
  ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
  ZEND_SIGNALS
  _GNU_SOURCE
)
target_compile_options(php_sapi_cli_20 PRIVATE -ffp-contract=off -fno-common -fvisibility=hidden)
list(APPEND PHP_OBJECTS $<TARGET_OBJECTS:php_sapi_cli_20>)

add_executable(php ${PHP_OBJECTS})
# Upstream links with -export-dynamic.
set_target_properties(php PROPERTIES ENABLE_EXPORTS ON LINKER_LANGUAGE C)
target_link_libraries(php PRIVATE m)

cmake_minimum_required(VERSION 3.14)
project(php C ASM)

# PHP 8.5.14, the command-line interpreter (CLI SAPI) with the extensions Core,
# bcmath, calendar, ctype, date, dom, exif, filter, hash, json, lexbor, libxml,
# mbstring (without mbregex), pcre (bundled PCRE2, no JIT), random, Reflection,
# session, SimpleXML, SPL, standard, tokenizer, uri, xml, xmlreader, xmlwriter.
# NTS (no threads). libxml2 is the only external library.
#
# The source lists and the flags are those of the upstream build (configure,
# then make): one object library for each directory with one set of flags.
# The configure options are in main/build-defs.h. The files that upstream writes
# during configure and make are in this tree: main/php_config.h,
# main/build-defs.h, main/internal_functions_cli.c, Zend/zend_config.h,
# ext/date/lib/timelib_config.h and ext/mbstring/libmbfl/config.h. The generated
# sources that are in the release (parsers, scanners, the virtual machine,
# *_arginfo.h) are used as they are.

# main/php_config.h has the results of configure for this platform.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  message(FATAL_ERROR "php: this build supports only Linux on x86_64, not "
    "${CMAKE_SYSTEM_NAME} on ${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# The upstream optimisation flag, not the CMake default for Release (-O3).
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_ASM_FLAGS_RELEASE "")
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_EXTENSIONS ON)

find_package(LibXml2 REQUIRED)

# Include directories, definitions and options of every source.
set(PHP_INCLUDES
  "${CMAKE_CURRENT_SOURCE_DIR}/main"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/date/lib"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/lexbor"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/mbstring/libmbfl"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/mbstring/libmbfl/mbfl"
  "${CMAKE_CURRENT_SOURCE_DIR}/ext/uri/uriparser/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/TSRM"
  "${CMAKE_CURRENT_SOURCE_DIR}/Zend"
)
set(PHP_DEFINITIONS _GNU_SOURCE NDEBUG ZEND_SIGNALS)
# -fmacro-prefix-map: __FILE__ is a path relative to this directory.
set(PHP_OPTIONS -fno-common -ffp-contract=off -fvisibility=hidden
  "-fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/=")

# php_objects(<name> SOURCES ... [INCLUDES ...] [DEFINITIONS ...] [OPTIONS ...])
# makes one object library. INCLUDES come before PHP_INCLUDES.
set(PHP_OBJECTS)
function(php_objects name)
  cmake_parse_arguments(A "" "" "SOURCES;INCLUDES;DEFINITIONS;OPTIONS" ${ARGN})
  add_library(${name} OBJECT ${A_SOURCES})
  list(TRANSFORM A_INCLUDES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
  target_include_directories(${name} PRIVATE ${A_INCLUDES} ${PHP_INCLUDES})
  target_compile_definitions(${name} PRIVATE ${PHP_DEFINITIONS} ${A_DEFINITIONS})
  target_compile_options(${name} PRIVATE ${PHP_OPTIONS} ${A_OPTIONS})
  target_link_libraries(${name} PRIVATE LibXml2::LibXml2)
  set(PHP_OBJECTS ${PHP_OBJECTS} $<TARGET_OBJECTS:${name}> PARENT_SCOPE)
endfunction()

php_objects(php_TSRM
  SOURCES
    TSRM/TSRM.c
  INCLUDES TSRM
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_Zend
  SOURCES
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
  INCLUDES Zend
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1 SHADOW_STACK_SYSCALL=0
)

php_objects(php_Zend_Optimizer
  SOURCES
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
  INCLUDES Zend
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1 SHADOW_STACK_SYSCALL=0
)

# Context switch of fibers (assembly) for x86_64.
php_objects(php_Zend_asm
  SOURCES
    Zend/asm/jump_x86_64_sysv_elf_gas.S
    Zend/asm/make_x86_64_sysv_elf_gas.S
  INCLUDES Zend/asm
  DEFINITIONS SHADOW_STACK_SYSCALL=0
)

php_objects(php_ext_bcmath
  SOURCES
    ext/bcmath/bcmath.c
  INCLUDES ext/bcmath
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_bcmath_libbcmath_src
  SOURCES
    ext/bcmath/libbcmath/src/add.c
    ext/bcmath/libbcmath/src/compare.c
    ext/bcmath/libbcmath/src/convert.c
    ext/bcmath/libbcmath/src/div.c
    ext/bcmath/libbcmath/src/divmod.c
    ext/bcmath/libbcmath/src/doaddsub.c
    ext/bcmath/libbcmath/src/floor_or_ceil.c
    ext/bcmath/libbcmath/src/init.c
    ext/bcmath/libbcmath/src/int2num.c
    ext/bcmath/libbcmath/src/long2num.c
    ext/bcmath/libbcmath/src/nearzero.c
    ext/bcmath/libbcmath/src/neg.c
    ext/bcmath/libbcmath/src/num2long.c
    ext/bcmath/libbcmath/src/num2str.c
    ext/bcmath/libbcmath/src/raise.c
    ext/bcmath/libbcmath/src/raisemod.c
    ext/bcmath/libbcmath/src/recmul.c
    ext/bcmath/libbcmath/src/rmzero.c
    ext/bcmath/libbcmath/src/round.c
    ext/bcmath/libbcmath/src/sqrt.c
    ext/bcmath/libbcmath/src/str2num.c
    ext/bcmath/libbcmath/src/sub.c
    ext/bcmath/libbcmath/src/zero.c
  INCLUDES ext/bcmath
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_calendar
  SOURCES
    ext/calendar/cal_unix.c
    ext/calendar/calendar.c
    ext/calendar/dow.c
    ext/calendar/easter.c
    ext/calendar/french.c
    ext/calendar/gregor.c
    ext/calendar/jewish.c
    ext/calendar/julian.c
  INCLUDES ext/calendar
)

php_objects(php_ext_ctype
  SOURCES
    ext/ctype/ctype.c
  INCLUDES ext/ctype
)

php_objects(php_ext_date
  SOURCES
    ext/date/php_date.c
  INCLUDES ext/date
  DEFINITIONS HAVE_TIMELIB_CONFIG_H=1 ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_date_lib
  SOURCES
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
  INCLUDES ext/date
  DEFINITIONS HAVE_TIMELIB_CONFIG_H=1
  OPTIONS -fwrapv
)

php_objects(php_ext_dom
  SOURCES
    ext/dom/attr.c
    ext/dom/cdatasection.c
    ext/dom/characterdata.c
    ext/dom/comment.c
    ext/dom/document.c
    ext/dom/documentfragment.c
    ext/dom/documenttype.c
    ext/dom/dom_iterators.c
    ext/dom/domexception.c
    ext/dom/domimplementation.c
    ext/dom/element.c
    ext/dom/entity.c
    ext/dom/entityreference.c
    ext/dom/html5_parser.c
    ext/dom/html5_serializer.c
    ext/dom/html_collection.c
    ext/dom/html_document.c
    ext/dom/infra.c
    ext/dom/inner_outer_html_mixin.c
    ext/dom/namednodemap.c
    ext/dom/namespace_compat.c
    ext/dom/node.c
    ext/dom/nodelist.c
    ext/dom/notation.c
    ext/dom/obj_map.c
    ext/dom/php_dom.c
    ext/dom/private_data.c
    ext/dom/processinginstruction.c
    ext/dom/text.c
    ext/dom/token_list.c
    ext/dom/xml_document.c
    ext/dom/xml_serializer.c
    ext/dom/xpath.c
    ext/dom/xpath_callbacks.c
  INCLUDES ext/dom
)

php_objects(php_ext_dom_lexbor_selectors_adapted
  SOURCES
    ext/dom/lexbor/selectors-adapted/selectors.c
  INCLUDES ext/dom
)

php_objects(php_ext_dom_parentnode
  SOURCES
    ext/dom/parentnode/css_selectors.c
    ext/dom/parentnode/tree.c
  INCLUDES ext/dom
)

php_objects(php_ext_exif
  SOURCES
    ext/exif/exif.c
  INCLUDES ext/exif
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_filter
  SOURCES
    ext/filter/callback_filter.c
    ext/filter/filter.c
    ext/filter/logical_filters.c
    ext/filter/sanitizing_filters.c
  INCLUDES ext/filter
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_hash
  SOURCES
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
  INCLUDES ext/hash ext/hash/sha3/generic64lc
  DEFINITIONS KeccakP200_excluded KeccakP400_excluded KeccakP800_excluded ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_hash_murmur
  SOURCES
    ext/hash/murmur/PMurHash.c
    ext/hash/murmur/PMurHash128.c
  INCLUDES ext/hash ext/hash/sha3/generic64lc
  DEFINITIONS KeccakP200_excluded KeccakP400_excluded KeccakP800_excluded ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_hash_sha3_generic64lc
  SOURCES
    ext/hash/sha3/generic64lc/KeccakHash.c
    ext/hash/sha3/generic64lc/KeccakP-1600-opt64.c
    ext/hash/sha3/generic64lc/KeccakSponge.c
  INCLUDES ext/hash ext/hash/sha3/generic64lc
  DEFINITIONS KeccakP200_excluded KeccakP400_excluded KeccakP800_excluded ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_json
  SOURCES
    ext/json/json.c
    ext/json/json_encoder.c
    ext/json/json_parser.tab.c
    ext/json/json_scanner.c
  INCLUDES ext/json
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor
  SOURCES
    ext/lexbor/php_lexbor.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_core
  SOURCES
    ext/lexbor/lexbor/core/array.c
    ext/lexbor/lexbor/core/array_obj.c
    ext/lexbor/lexbor/core/avl.c
    ext/lexbor/lexbor/core/bst.c
    ext/lexbor/lexbor/core/conv.c
    ext/lexbor/lexbor/core/diyfp.c
    ext/lexbor/lexbor/core/dobject.c
    ext/lexbor/lexbor/core/dtoa.c
    ext/lexbor/lexbor/core/hash.c
    ext/lexbor/lexbor/core/mem.c
    ext/lexbor/lexbor/core/mraw.c
    ext/lexbor/lexbor/core/plog.c
    ext/lexbor/lexbor/core/print.c
    ext/lexbor/lexbor/core/serialize.c
    ext/lexbor/lexbor/core/shs.c
    ext/lexbor/lexbor/core/str.c
    ext/lexbor/lexbor/core/strtod.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_css
  SOURCES
    ext/lexbor/lexbor/css/at_rule.c
    ext/lexbor/lexbor/css/blank.c
    ext/lexbor/lexbor/css/css.c
    ext/lexbor/lexbor/css/declaration.c
    ext/lexbor/lexbor/css/log.c
    ext/lexbor/lexbor/css/parser.c
    ext/lexbor/lexbor/css/property.c
    ext/lexbor/lexbor/css/rule.c
    ext/lexbor/lexbor/css/state.c
    ext/lexbor/lexbor/css/stylesheet.c
    ext/lexbor/lexbor/css/unit.c
    ext/lexbor/lexbor/css/value.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_css_at_rule
  SOURCES
    ext/lexbor/lexbor/css/at_rule/state.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_css_property
  SOURCES
    ext/lexbor/lexbor/css/property/state.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_css_selectors
  SOURCES
    ext/lexbor/lexbor/css/selectors/pseudo.c
    ext/lexbor/lexbor/css/selectors/pseudo_state.c
    ext/lexbor/lexbor/css/selectors/selector.c
    ext/lexbor/lexbor/css/selectors/selectors.c
    ext/lexbor/lexbor/css/selectors/state.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_css_syntax
  SOURCES
    ext/lexbor/lexbor/css/syntax/anb.c
    ext/lexbor/lexbor/css/syntax/parser.c
    ext/lexbor/lexbor/css/syntax/state.c
    ext/lexbor/lexbor/css/syntax/syntax.c
    ext/lexbor/lexbor/css/syntax/token.c
    ext/lexbor/lexbor/css/syntax/tokenizer.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_css_syntax_tokenizer
  SOURCES
    ext/lexbor/lexbor/css/syntax/tokenizer/error.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_dom
  SOURCES
    ext/lexbor/lexbor/dom/interface.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_dom_interfaces
  SOURCES
    ext/lexbor/lexbor/dom/interfaces/attr.c
    ext/lexbor/lexbor/dom/interfaces/cdata_section.c
    ext/lexbor/lexbor/dom/interfaces/character_data.c
    ext/lexbor/lexbor/dom/interfaces/comment.c
    ext/lexbor/lexbor/dom/interfaces/document.c
    ext/lexbor/lexbor/dom/interfaces/document_fragment.c
    ext/lexbor/lexbor/dom/interfaces/document_type.c
    ext/lexbor/lexbor/dom/interfaces/element.c
    ext/lexbor/lexbor/dom/interfaces/node.c
    ext/lexbor/lexbor/dom/interfaces/processing_instruction.c
    ext/lexbor/lexbor/dom/interfaces/shadow_root.c
    ext/lexbor/lexbor/dom/interfaces/text.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_encoding
  SOURCES
    ext/lexbor/lexbor/encoding/decode.c
    ext/lexbor/lexbor/encoding/encode.c
    ext/lexbor/lexbor/encoding/encoding.c
    ext/lexbor/lexbor/encoding/multi.c
    ext/lexbor/lexbor/encoding/range.c
    ext/lexbor/lexbor/encoding/res.c
    ext/lexbor/lexbor/encoding/single.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_html
  SOURCES
    ext/lexbor/lexbor/html/encoding.c
    ext/lexbor/lexbor/html/interface.c
    ext/lexbor/lexbor/html/parser.c
    ext/lexbor/lexbor/html/tag.c
    ext/lexbor/lexbor/html/token.c
    ext/lexbor/lexbor/html/token_attr.c
    ext/lexbor/lexbor/html/tokenizer.c
    ext/lexbor/lexbor/html/tree.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_html_interfaces
  SOURCES
    ext/lexbor/lexbor/html/interfaces/anchor_element.c
    ext/lexbor/lexbor/html/interfaces/area_element.c
    ext/lexbor/lexbor/html/interfaces/audio_element.c
    ext/lexbor/lexbor/html/interfaces/base_element.c
    ext/lexbor/lexbor/html/interfaces/body_element.c
    ext/lexbor/lexbor/html/interfaces/br_element.c
    ext/lexbor/lexbor/html/interfaces/button_element.c
    ext/lexbor/lexbor/html/interfaces/canvas_element.c
    ext/lexbor/lexbor/html/interfaces/d_list_element.c
    ext/lexbor/lexbor/html/interfaces/data_element.c
    ext/lexbor/lexbor/html/interfaces/data_list_element.c
    ext/lexbor/lexbor/html/interfaces/details_element.c
    ext/lexbor/lexbor/html/interfaces/dialog_element.c
    ext/lexbor/lexbor/html/interfaces/directory_element.c
    ext/lexbor/lexbor/html/interfaces/div_element.c
    ext/lexbor/lexbor/html/interfaces/document.c
    ext/lexbor/lexbor/html/interfaces/element.c
    ext/lexbor/lexbor/html/interfaces/embed_element.c
    ext/lexbor/lexbor/html/interfaces/field_set_element.c
    ext/lexbor/lexbor/html/interfaces/font_element.c
    ext/lexbor/lexbor/html/interfaces/form_element.c
    ext/lexbor/lexbor/html/interfaces/frame_element.c
    ext/lexbor/lexbor/html/interfaces/frame_set_element.c
    ext/lexbor/lexbor/html/interfaces/head_element.c
    ext/lexbor/lexbor/html/interfaces/heading_element.c
    ext/lexbor/lexbor/html/interfaces/hr_element.c
    ext/lexbor/lexbor/html/interfaces/html_element.c
    ext/lexbor/lexbor/html/interfaces/iframe_element.c
    ext/lexbor/lexbor/html/interfaces/image_element.c
    ext/lexbor/lexbor/html/interfaces/input_element.c
    ext/lexbor/lexbor/html/interfaces/label_element.c
    ext/lexbor/lexbor/html/interfaces/legend_element.c
    ext/lexbor/lexbor/html/interfaces/li_element.c
    ext/lexbor/lexbor/html/interfaces/link_element.c
    ext/lexbor/lexbor/html/interfaces/map_element.c
    ext/lexbor/lexbor/html/interfaces/marquee_element.c
    ext/lexbor/lexbor/html/interfaces/media_element.c
    ext/lexbor/lexbor/html/interfaces/menu_element.c
    ext/lexbor/lexbor/html/interfaces/meta_element.c
    ext/lexbor/lexbor/html/interfaces/meter_element.c
    ext/lexbor/lexbor/html/interfaces/mod_element.c
    ext/lexbor/lexbor/html/interfaces/o_list_element.c
    ext/lexbor/lexbor/html/interfaces/object_element.c
    ext/lexbor/lexbor/html/interfaces/opt_group_element.c
    ext/lexbor/lexbor/html/interfaces/option_element.c
    ext/lexbor/lexbor/html/interfaces/output_element.c
    ext/lexbor/lexbor/html/interfaces/paragraph_element.c
    ext/lexbor/lexbor/html/interfaces/param_element.c
    ext/lexbor/lexbor/html/interfaces/picture_element.c
    ext/lexbor/lexbor/html/interfaces/pre_element.c
    ext/lexbor/lexbor/html/interfaces/progress_element.c
    ext/lexbor/lexbor/html/interfaces/quote_element.c
    ext/lexbor/lexbor/html/interfaces/script_element.c
    ext/lexbor/lexbor/html/interfaces/search_element.c
    ext/lexbor/lexbor/html/interfaces/select_element.c
    ext/lexbor/lexbor/html/interfaces/selectedcontent_element.c
    ext/lexbor/lexbor/html/interfaces/slot_element.c
    ext/lexbor/lexbor/html/interfaces/source_element.c
    ext/lexbor/lexbor/html/interfaces/span_element.c
    ext/lexbor/lexbor/html/interfaces/style_element.c
    ext/lexbor/lexbor/html/interfaces/table_caption_element.c
    ext/lexbor/lexbor/html/interfaces/table_cell_element.c
    ext/lexbor/lexbor/html/interfaces/table_col_element.c
    ext/lexbor/lexbor/html/interfaces/table_element.c
    ext/lexbor/lexbor/html/interfaces/table_row_element.c
    ext/lexbor/lexbor/html/interfaces/table_section_element.c
    ext/lexbor/lexbor/html/interfaces/template_element.c
    ext/lexbor/lexbor/html/interfaces/text_area_element.c
    ext/lexbor/lexbor/html/interfaces/time_element.c
    ext/lexbor/lexbor/html/interfaces/title_element.c
    ext/lexbor/lexbor/html/interfaces/track_element.c
    ext/lexbor/lexbor/html/interfaces/u_list_element.c
    ext/lexbor/lexbor/html/interfaces/unknown_element.c
    ext/lexbor/lexbor/html/interfaces/video_element.c
    ext/lexbor/lexbor/html/interfaces/window.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_html_tokenizer
  SOURCES
    ext/lexbor/lexbor/html/tokenizer/error.c
    ext/lexbor/lexbor/html/tokenizer/state.c
    ext/lexbor/lexbor/html/tokenizer/state_comment.c
    ext/lexbor/lexbor/html/tokenizer/state_doctype.c
    ext/lexbor/lexbor/html/tokenizer/state_rawtext.c
    ext/lexbor/lexbor/html/tokenizer/state_rcdata.c
    ext/lexbor/lexbor/html/tokenizer/state_script.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_html_tree
  SOURCES
    ext/lexbor/lexbor/html/tree/active_formatting.c
    ext/lexbor/lexbor/html/tree/error.c
    ext/lexbor/lexbor/html/tree/open_elements.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_html_tree_insertion_mode
  SOURCES
    ext/lexbor/lexbor/html/tree/insertion_mode/after_after_body.c
    ext/lexbor/lexbor/html/tree/insertion_mode/after_after_frameset.c
    ext/lexbor/lexbor/html/tree/insertion_mode/after_body.c
    ext/lexbor/lexbor/html/tree/insertion_mode/after_frameset.c
    ext/lexbor/lexbor/html/tree/insertion_mode/after_head.c
    ext/lexbor/lexbor/html/tree/insertion_mode/before_head.c
    ext/lexbor/lexbor/html/tree/insertion_mode/before_html.c
    ext/lexbor/lexbor/html/tree/insertion_mode/foreign_content.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_body.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_caption.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_cell.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_column_group.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_frameset.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_head.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_head_noscript.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_row.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_table.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_table_body.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_table_text.c
    ext/lexbor/lexbor/html/tree/insertion_mode/in_template.c
    ext/lexbor/lexbor/html/tree/insertion_mode/initial.c
    ext/lexbor/lexbor/html/tree/insertion_mode/text.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_ns
  SOURCES
    ext/lexbor/lexbor/ns/ns.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_ports_posix_lexbor_core
  SOURCES
    ext/lexbor/lexbor/ports/posix/lexbor/core/memory.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_punycode
  SOURCES
    ext/lexbor/lexbor/punycode/punycode.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_tag
  SOURCES
    ext/lexbor/lexbor/tag/tag.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_unicode
  SOURCES
    ext/lexbor/lexbor/unicode/idna.c
    ext/lexbor/lexbor/unicode/unicode.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_lexbor_lexbor_url
  SOURCES
    ext/lexbor/lexbor/url/url.c
  INCLUDES ext/lexbor
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_libxml
  SOURCES
    ext/libxml/image_svg.c
    ext/libxml/libxml.c
    ext/libxml/mime_sniff.c
  INCLUDES ext/libxml
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_mbstring
  SOURCES
    ext/mbstring/mb_gpc.c
    ext/mbstring/mbstring.c
    ext/mbstring/php_unicode.c
  INCLUDES ext/mbstring
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_mbstring_libmbfl_filters
  SOURCES
    ext/mbstring/libmbfl/filters/html_entities.c
    ext/mbstring/libmbfl/filters/mbfilter_7bit.c
    ext/mbstring/libmbfl/filters/mbfilter_base64.c
    ext/mbstring/libmbfl/filters/mbfilter_cjk.c
    ext/mbstring/libmbfl/filters/mbfilter_htmlent.c
    ext/mbstring/libmbfl/filters/mbfilter_qprint.c
    ext/mbstring/libmbfl/filters/mbfilter_singlebyte.c
    ext/mbstring/libmbfl/filters/mbfilter_ucs2.c
    ext/mbstring/libmbfl/filters/mbfilter_ucs4.c
    ext/mbstring/libmbfl/filters/mbfilter_utf16.c
    ext/mbstring/libmbfl/filters/mbfilter_utf32.c
    ext/mbstring/libmbfl/filters/mbfilter_utf7.c
    ext/mbstring/libmbfl/filters/mbfilter_utf7imap.c
    ext/mbstring/libmbfl/filters/mbfilter_utf8.c
    ext/mbstring/libmbfl/filters/mbfilter_uuencode.c
  INCLUDES ext/mbstring
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_mbstring_libmbfl_mbfl
  SOURCES
    ext/mbstring/libmbfl/mbfl/mbfilter.c
    ext/mbstring/libmbfl/mbfl/mbfilter_8bit.c
    ext/mbstring/libmbfl/mbfl/mbfilter_pass.c
    ext/mbstring/libmbfl/mbfl/mbfilter_wchar.c
    ext/mbstring/libmbfl/mbfl/mbfl_convert.c
    ext/mbstring/libmbfl/mbfl/mbfl_encoding.c
    ext/mbstring/libmbfl/mbfl/mbfl_filter_output.c
    ext/mbstring/libmbfl/mbfl/mbfl_language.c
    ext/mbstring/libmbfl/mbfl/mbfl_memory_device.c
    ext/mbstring/libmbfl/mbfl/mbfl_string.c
  INCLUDES ext/mbstring
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_mbstring_libmbfl_nls
  SOURCES
    ext/mbstring/libmbfl/nls/nls_de.c
    ext/mbstring/libmbfl/nls/nls_en.c
    ext/mbstring/libmbfl/nls/nls_hy.c
    ext/mbstring/libmbfl/nls/nls_ja.c
    ext/mbstring/libmbfl/nls/nls_kr.c
    ext/mbstring/libmbfl/nls/nls_neutral.c
    ext/mbstring/libmbfl/nls/nls_ru.c
    ext/mbstring/libmbfl/nls/nls_tr.c
    ext/mbstring/libmbfl/nls/nls_ua.c
    ext/mbstring/libmbfl/nls/nls_uni.c
    ext/mbstring/libmbfl/nls/nls_zh.c
  INCLUDES ext/mbstring
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_pcre
  SOURCES
    ext/pcre/php_pcre.c
  INCLUDES ext/pcre ext/pcre/pcre2lib
  DEFINITIONS HAVE_CONFIG_H HAVE_MEMMOVE ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_pcre_pcre2lib
  SOURCES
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
  INCLUDES ext/pcre ext/pcre/pcre2lib
  DEFINITIONS HAVE_CONFIG_H HAVE_MEMMOVE ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_random
  SOURCES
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
  INCLUDES ext/random
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_reflection
  SOURCES
    ext/reflection/php_reflection.c
  INCLUDES ext/reflection
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_session
  SOURCES
    ext/session/mod_files.c
    ext/session/mod_mm.c
    ext/session/mod_user.c
    ext/session/mod_user_class.c
    ext/session/session.c
  INCLUDES ext/session
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_simplexml
  SOURCES
    ext/simplexml/simplexml.c
  INCLUDES ext/simplexml
)

php_objects(php_ext_spl
  SOURCES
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
  INCLUDES ext/spl
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_standard
  SOURCES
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
  INCLUDES ext/standard
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_standard_libavifinfo
  SOURCES
    ext/standard/libavifinfo/avifinfo.c
  INCLUDES ext/standard
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_tokenizer
  SOURCES
    ext/tokenizer/tokenizer.c
    ext/tokenizer/tokenizer_data.c
  INCLUDES ext/tokenizer
)

php_objects(php_ext_uri
  SOURCES
    ext/uri/php_uri.c
    ext/uri/php_uri_common.c
    ext/uri/uri_parser_php_parse_url.c
    ext/uri/uri_parser_rfc3986.c
    ext/uri/uri_parser_whatwg.c
  INCLUDES ext/uri
  DEFINITIONS URI_STATIC_BUILD ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_uri_uriparser_src
  SOURCES
    ext/uri/uriparser/src/UriCommon.c
    ext/uri/uriparser/src/UriCompare.c
    ext/uri/uriparser/src/UriCopy.c
    ext/uri/uriparser/src/UriEscape.c
    ext/uri/uriparser/src/UriFile.c
    ext/uri/uriparser/src/UriIp4.c
    ext/uri/uriparser/src/UriIp4Base.c
    ext/uri/uriparser/src/UriMemory.c
    ext/uri/uriparser/src/UriNormalize.c
    ext/uri/uriparser/src/UriNormalizeBase.c
    ext/uri/uriparser/src/UriParse.c
    ext/uri/uriparser/src/UriParseBase.c
    ext/uri/uriparser/src/UriQuery.c
    ext/uri/uriparser/src/UriRecompose.c
    ext/uri/uriparser/src/UriResolve.c
    ext/uri/uriparser/src/UriSetFragment.c
    ext/uri/uriparser/src/UriSetHostAuto.c
    ext/uri/uriparser/src/UriSetHostCommon.c
    ext/uri/uriparser/src/UriSetHostIp4.c
    ext/uri/uriparser/src/UriSetHostIp6.c
    ext/uri/uriparser/src/UriSetHostIpFuture.c
    ext/uri/uriparser/src/UriSetHostRegName.c
    ext/uri/uriparser/src/UriSetPath.c
    ext/uri/uriparser/src/UriSetPort.c
    ext/uri/uriparser/src/UriSetQuery.c
    ext/uri/uriparser/src/UriSetScheme.c
    ext/uri/uriparser/src/UriSetUserInfo.c
    ext/uri/uriparser/src/UriShorten.c
    ext/uri/uriparser/src/UriVersion.c
  INCLUDES ext/uri
  DEFINITIONS URI_STATIC_BUILD ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_xml
  SOURCES
    ext/xml/compat.c
    ext/xml/xml.c
  INCLUDES ext/xml
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_ext_xmlreader
  SOURCES
    ext/xmlreader/php_xmlreader.c
  INCLUDES ext/xmlreader
)

php_objects(php_ext_xmlwriter
  SOURCES
    ext/xmlwriter/php_xmlwriter.c
  INCLUDES ext/xmlwriter
)

php_objects(php_main
  SOURCES
    main/debug_gdb_scripts.c
)

php_objects(php_main_2
  SOURCES
    main/SAPI.c
    main/explicit_bzero.c
    main/fopen_wrappers.c
    main/getopt.c
    main/internal_functions_cli.c
    main/main.c
    main/network.c
    main/output.c
    main/php_content_types.c
    main/php_glob.c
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
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_main_streams
  SOURCES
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
  INCLUDES main/streams
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

php_objects(php_sapi_cli
  SOURCES
    sapi/cli/php_cli.c
    sapi/cli/php_cli_process_title.c
    sapi/cli/php_cli_server.c
    sapi/cli/php_http_parser.c
    sapi/cli/ps_title.c
  INCLUDES sapi/cli
  DEFINITIONS ZEND_ENABLE_STATIC_TSRMLS_CACHE=1
)

add_executable(php ${PHP_OBJECTS})
# Upstream links with -export-dynamic.
set_target_properties(php PROPERTIES ENABLE_EXPORTS ON LINKER_LANGUAGE C)
target_link_options(php PRIVATE
  -Wl,-zcommon-page-size=2097152 -Wl,-zmax-page-size=2097152)
target_link_libraries(php PRIVATE LibXml2::LibXml2 m)

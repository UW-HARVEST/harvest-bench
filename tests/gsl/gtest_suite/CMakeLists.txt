cmake_minimum_required(VERSION 3.14)
project(gsl_gtest_suite C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The upstream test programs are C and were built with -O2 (the autoconf
# default). Some compute their reference values in floating point, and CMake's
# Release default (-O3) changes that arithmetic. See test_case/CMakeLists.txt.
set(CMAKE_C_FLAGS_RELEASE "-O2")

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

# Library under test: absolute path to the shared library that exports the GSL
# API (libgsl.so, with CBLAS linked in; the C build or a translation).
if(NOT DEFINED TEST_LIB_PATH)
  message(FATAL_ERROR "Pass -DTEST_LIB_PATH=/abs/path/to/libgsl.so (library under test)")
endif()
# Executable under test: the gsl-histogram command-line program.
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/gsl-histogram (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()

# The upstream test programs (one per check_PROGRAMS entry of the GSL 2.8
# Makefile.am files) are compiled from the unchanged upstream sources in
# upstream/. Each program keeps its own main() and links the library under
# test. They are separate executables because the upstream programs share
# global names. The scoring functions of the upstream harness (gsl_test and
# friends, in test/results.c) are compiled into each program from the
# unchanged upstream file, so the library under test does not decide what
# passes: the executable's own definitions take precedence over the
# library's.
add_library(gsl_test_harness STATIC upstream/test/results.c)
target_include_directories(gsl_test_harness PRIVATE upstream upstream/include)
target_compile_definitions(gsl_test_harness PRIVATE HAVE_CONFIG_H)
set_source_files_properties(upstream/test/results.c PROPERTIES COMPILE_OPTIONS "-w")

function(gsl_upstream_test exe module)
  cmake_parse_arguments(A "" "" "SOURCES;DEFS" ${ARGN})
  list(TRANSFORM A_SOURCES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/upstream/")
  add_executable(${exe} ${A_SOURCES})
  # Upstream test sources are not warning-clean under this project's defaults.
  target_compile_options(${exe} PRIVATE -w)
  target_include_directories(${exe} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/upstream"
    "${CMAKE_CURRENT_SOURCE_DIR}/upstream/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/upstream/${module}")
  target_compile_definitions(${exe} PRIVATE HAVE_CONFIG_H ${A_DEFS})
  target_link_libraries(${exe} PRIVATE gsl_test_harness ${TEST_LIB_PATH} m)
endfunction()

gsl_upstream_test(gsl_test_block block SOURCES block/test.c)
gsl_upstream_test(gsl_test_bspline bspline SOURCES bspline/test.c)
gsl_upstream_test(gsl_test_bst bst SOURCES bst/test.c)
gsl_upstream_test(gsl_test_cblas cblas SOURCES cblas/test.c cblas/test_amax.c cblas/test_asum.c cblas/test_axpy.c cblas/test_copy.c cblas/test_dot.c cblas/test_gbmv.c cblas/test_gemm.c cblas/test_gemv.c cblas/test_ger.c cblas/test_hbmv.c cblas/test_hemm.c cblas/test_hemv.c cblas/test_her.c cblas/test_her2.c cblas/test_her2k.c cblas/test_herk.c cblas/test_hpmv.c cblas/test_hpr.c cblas/test_hpr2.c cblas/test_nrm2.c cblas/test_rot.c cblas/test_rotg.c cblas/test_rotm.c cblas/test_rotmg.c cblas/test_sbmv.c cblas/test_scal.c cblas/test_spmv.c cblas/test_spr.c cblas/test_spr2.c cblas/test_swap.c cblas/test_symm.c cblas/test_symv.c cblas/test_syr.c cblas/test_syr2.c cblas/test_syr2k.c cblas/test_syrk.c cblas/test_tbmv.c cblas/test_tbsv.c cblas/test_tpmv.c cblas/test_tpsv.c cblas/test_trmm.c cblas/test_trmv.c cblas/test_trsm.c cblas/test_trsv.c)
gsl_upstream_test(gsl_test_cdf cdf SOURCES cdf/test.c)
gsl_upstream_test(gsl_test_cheb cheb SOURCES cheb/test.c)
gsl_upstream_test(gsl_test_combination combination SOURCES combination/test.c)
gsl_upstream_test(gsl_test_complex complex SOURCES complex/test.c)
gsl_upstream_test(gsl_test_complex_c11 complex SOURCES complex/test.c DEFS TEST_C11)
gsl_upstream_test(gsl_test_const const SOURCES const/test.c)
gsl_upstream_test(gsl_test_deriv deriv SOURCES deriv/test.c)
gsl_upstream_test(gsl_test_dht dht SOURCES dht/test.c)
gsl_upstream_test(gsl_test_diff diff SOURCES diff/test.c)
gsl_upstream_test(gsl_test_eigen eigen SOURCES eigen/test.c)
gsl_upstream_test(gsl_test_err err SOURCES err/test.c)
gsl_upstream_test(gsl_test_fft fft SOURCES fft/test.c fft/signals.c)
gsl_upstream_test(gsl_test_filter filter SOURCES filter/test.c)
gsl_upstream_test(gsl_test_fit fit SOURCES fit/test.c)
gsl_upstream_test(gsl_test_histogram histogram SOURCES histogram/test.c histogram/test1d.c histogram/test2d.c histogram/test1d_resample.c histogram/test2d_resample.c histogram/test1d_trap.c histogram/test2d_trap.c)
gsl_upstream_test(gsl_test_ieee_utils ieee-utils SOURCES ieee-utils/test.c)
gsl_upstream_test(gsl_test_integration integration SOURCES integration/test.c integration/tests.c)
gsl_upstream_test(gsl_test_interpolation interpolation SOURCES interpolation/test.c)
gsl_upstream_test(gsl_test_linalg linalg SOURCES linalg/test.c)
gsl_upstream_test(gsl_test_matrix matrix SOURCES matrix/test.c)
gsl_upstream_test(gsl_test_matrix_static matrix SOURCES matrix/test_static.c)
gsl_upstream_test(gsl_test_min min SOURCES min/test.c min/test_funcs.c)
gsl_upstream_test(gsl_test_monte monte SOURCES monte/test.c)
gsl_upstream_test(gsl_test_movstat movstat SOURCES movstat/test.c)
gsl_upstream_test(gsl_test_multifit multifit SOURCES multifit/test.c)
gsl_upstream_test(gsl_test_multifit_nlinear multifit_nlinear SOURCES multifit_nlinear/test.c)
gsl_upstream_test(gsl_test_multilarge multilarge SOURCES multilarge/test.c)
gsl_upstream_test(gsl_test_multilarge_nlinear multilarge_nlinear SOURCES multilarge_nlinear/test.c)
gsl_upstream_test(gsl_test_multimin multimin SOURCES multimin/test.c multimin/test_funcs.c)
gsl_upstream_test(gsl_test_multiroots multiroots SOURCES multiroots/test.c multiroots/test_funcs.c)
gsl_upstream_test(gsl_test_multiset multiset SOURCES multiset/test.c)
gsl_upstream_test(gsl_test_ntuple ntuple SOURCES ntuple/test.c)
gsl_upstream_test(gsl_test_ode_initval ode-initval SOURCES ode-initval/test.c)
gsl_upstream_test(gsl_test_ode_initval2 ode-initval2 SOURCES ode-initval2/test.c)
gsl_upstream_test(gsl_test_permutation permutation SOURCES permutation/test.c)
gsl_upstream_test(gsl_test_poly poly SOURCES poly/test.c)
gsl_upstream_test(gsl_test_qrng qrng SOURCES qrng/test.c)
gsl_upstream_test(gsl_test_randist randist SOURCES randist/test.c)
gsl_upstream_test(gsl_test_rng rng SOURCES rng/test.c)
gsl_upstream_test(gsl_test_roots roots SOURCES roots/test.c roots/test_funcs.c)
gsl_upstream_test(gsl_test_rstat rstat SOURCES rstat/test.c)
gsl_upstream_test(gsl_test_siman siman SOURCES siman/test.c)
gsl_upstream_test(gsl_test_sort sort SOURCES sort/test.c)
gsl_upstream_test(gsl_test_spblas spblas SOURCES spblas/test.c)
gsl_upstream_test(gsl_test_specfunc specfunc SOURCES specfunc/test_sf.c specfunc/test_airy.c specfunc/test_alf.c specfunc/test_bessel.c specfunc/test_coulomb.c specfunc/test_dilog.c specfunc/test_gamma.c specfunc/test_hermite.c specfunc/test_hyperg.c specfunc/test_legendre.c specfunc/test_mathieu.c specfunc/test_sincos_pi.c)
gsl_upstream_test(gsl_test_splinalg splinalg SOURCES splinalg/test.c)
gsl_upstream_test(gsl_test_spmatrix spmatrix SOURCES spmatrix/test.c)
gsl_upstream_test(gsl_test_statistics statistics SOURCES statistics/test.c statistics/test_nist.c statistics/test_robust.c)
gsl_upstream_test(gsl_test_sum sum SOURCES sum/test.c)
gsl_upstream_test(gsl_test_sys sys SOURCES sys/test.c)
gsl_upstream_test(gsl_test_vector vector SOURCES vector/test.c)
gsl_upstream_test(gsl_test_vector_static vector SOURCES vector/test_static.c)
gsl_upstream_test(gsl_test_wavelet wavelet SOURCES wavelet/test.c)

set(GSL_TEST_PROGRAMS gsl_test_block gsl_test_bspline gsl_test_bst gsl_test_cblas gsl_test_cdf gsl_test_cheb gsl_test_combination gsl_test_complex gsl_test_complex_c11 gsl_test_const gsl_test_deriv gsl_test_dht gsl_test_diff gsl_test_eigen gsl_test_err gsl_test_fft gsl_test_filter gsl_test_fit gsl_test_histogram gsl_test_ieee_utils gsl_test_integration gsl_test_interpolation gsl_test_linalg gsl_test_matrix gsl_test_matrix_static gsl_test_min gsl_test_monte gsl_test_movstat gsl_test_multifit gsl_test_multifit_nlinear gsl_test_multilarge gsl_test_multilarge_nlinear gsl_test_multimin gsl_test_multiroots gsl_test_multiset gsl_test_ntuple gsl_test_ode_initval gsl_test_ode_initval2 gsl_test_permutation gsl_test_poly gsl_test_qrng gsl_test_randist gsl_test_rng gsl_test_roots gsl_test_rstat gsl_test_siman gsl_test_sort gsl_test_spblas gsl_test_specfunc gsl_test_splinalg gsl_test_spmatrix gsl_test_statistics gsl_test_sum gsl_test_sys gsl_test_vector gsl_test_vector_static gsl_test_wavelet)

add_executable(harvest_gtest tests.cc cli_tests.cc)
add_dependencies(harvest_gtest ${GSL_TEST_PROGRAMS})
target_include_directories(harvest_gtest PRIVATE glue)
target_compile_definitions(harvest_gtest PRIVATE
  GSL_TEST_PROGRAM_DIR="$<TARGET_FILE_DIR:harvest_gtest>"
  HARVEST_BIN_PATH="${TEST_BIN_PATH}"
  HARVEST_BIN_NAME="${TEST_BIN_NAME}")
target_link_libraries(harvest_gtest PRIVATE GTest::gtest_main)

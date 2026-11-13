cmake_minimum_required(VERSION 3.14)
project(gsl C)

# GSL 2.8, built as one shared library. The upstream build makes libgsl and
# libgslcblas separately; here the CBLAS sources are linked into libgsl.so so
# that a suite needs a single library file. The module test harness
# (test/results.c) is part of libgsl upstream too, and stays in.
# The source list is the set of files that the upstream autotools build
# compiles for libgsl.la + libgslcblas.la, in the same per-module order.

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Upstream builds with -O2 (the autoconf default). Several upstream tests
# compare floating-point results exactly or depend on the arithmetic of the
# random number generators, and fail when CMake's Release default (-O3)
# vectorizes or fuses the arithmetic differently.
set(CMAKE_C_FLAGS_RELEASE "-O2")

# Public headers: upstream installs them under <gsl/...>. Gather them into
# one include directory in the build tree, as upstream's gsl/ symlink farm does.
set(GSL_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/include")
file(MAKE_DIRECTORY "${GSL_INCLUDE_DIR}/gsl")
foreach(dir . sys test err bst const complex cheb block vector matrix permutation combination multiset sort ieee-utils cblas blas linalg eigen specfunc dht qrng rng randist fft poly fit multifit multifit_nlinear multilarge multilarge_nlinear filter movstat rstat statistics siman sum integration interpolation histogram ode-initval ode-initval2 roots multiroots min multimin monte ntuple diff deriv cdf wavelet bspline spblas spmatrix splinalg)
  file(GLOB hdrs "${CMAKE_CURRENT_SOURCE_DIR}/${dir}/gsl_*.h")
  foreach(h ${hdrs})
    get_filename_component(name "${h}" NAME)
    configure_file("${h}" "${GSL_INCLUDE_DIR}/gsl/${name}" COPYONLY)
  endforeach()
endforeach()

set(GSL_SOURCES
  # utils
  utils/placeholder.c
  # sys
  sys/coerce.c
  sys/expm1.c
  sys/fcmp.c
  sys/fdiv.c
  sys/hypot.c
  sys/infnan.c
  sys/invhyp.c
  sys/ldfrexp.c
  sys/log1p.c
  sys/minmax.c
  sys/pow_int.c
  sys/prec.c
  # test
  test/results.c
  # err
  err/error.c
  err/message.c
  err/stream.c
  err/strerror.c
  # bst
  bst/avl.c
  bst/bst.c
  bst/rb.c
  bst/trav.c
  # complex
  complex/inline.c
  complex/math.c
  # cheb
  cheb/deriv.c
  cheb/eval.c
  cheb/init.c
  cheb/integ.c
  # block
  block/block.c
  block/file.c
  block/init.c
  # vector
  vector/copy.c
  vector/file.c
  vector/init.c
  vector/minmax.c
  vector/oper.c
  vector/prop.c
  vector/reim.c
  vector/subvector.c
  vector/swap.c
  vector/vector.c
  vector/view.c
  # matrix
  matrix/copy.c
  matrix/file.c
  matrix/getset.c
  matrix/init.c
  matrix/matrix.c
  matrix/minmax.c
  matrix/oper.c
  matrix/prop.c
  matrix/rowcol.c
  matrix/submatrix.c
  matrix/swap.c
  matrix/view.c
  # permutation
  permutation/canonical.c
  permutation/file.c
  permutation/init.c
  permutation/inline.c
  permutation/permutation.c
  permutation/permute.c
  # combination
  combination/combination.c
  combination/file.c
  combination/init.c
  combination/inline.c
  # multiset
  multiset/file.c
  multiset/init.c
  multiset/inline.c
  multiset/multiset.c
  # sort
  sort/sort.c
  sort/sortind.c
  sort/sortvec.c
  sort/sortvecind.c
  sort/subset.c
  sort/subsetind.c
  # ieee-utils
  ieee-utils/env.c
  ieee-utils/fp.c
  ieee-utils/make_rep.c
  ieee-utils/print.c
  ieee-utils/read.c
  # cblas
  cblas/caxpy.c
  cblas/ccopy.c
  cblas/cdotc_sub.c
  cblas/cdotu_sub.c
  cblas/cgbmv.c
  cblas/cgemm.c
  cblas/cgemv.c
  cblas/cgerc.c
  cblas/cgeru.c
  cblas/chbmv.c
  cblas/chemm.c
  cblas/chemv.c
  cblas/cher.c
  cblas/cher2.c
  cblas/cher2k.c
  cblas/cherk.c
  cblas/chpmv.c
  cblas/chpr.c
  cblas/chpr2.c
  cblas/cscal.c
  cblas/csscal.c
  cblas/cswap.c
  cblas/csymm.c
  cblas/csyr2k.c
  cblas/csyrk.c
  cblas/ctbmv.c
  cblas/ctbsv.c
  cblas/ctpmv.c
  cblas/ctpsv.c
  cblas/ctrmm.c
  cblas/ctrmv.c
  cblas/ctrsm.c
  cblas/ctrsv.c
  cblas/dasum.c
  cblas/daxpy.c
  cblas/dcopy.c
  cblas/ddot.c
  cblas/dgbmv.c
  cblas/dgemm.c
  cblas/dgemv.c
  cblas/dger.c
  cblas/dnrm2.c
  cblas/drot.c
  cblas/drotg.c
  cblas/drotm.c
  cblas/drotmg.c
  cblas/dsbmv.c
  cblas/dscal.c
  cblas/dsdot.c
  cblas/dspmv.c
  cblas/dspr.c
  cblas/dspr2.c
  cblas/dswap.c
  cblas/dsymm.c
  cblas/dsymv.c
  cblas/dsyr.c
  cblas/dsyr2.c
  cblas/dsyr2k.c
  cblas/dsyrk.c
  cblas/dtbmv.c
  cblas/dtbsv.c
  cblas/dtpmv.c
  cblas/dtpsv.c
  cblas/dtrmm.c
  cblas/dtrmv.c
  cblas/dtrsm.c
  cblas/dtrsv.c
  cblas/dzasum.c
  cblas/dznrm2.c
  cblas/icamax.c
  cblas/idamax.c
  cblas/isamax.c
  cblas/izamax.c
  cblas/sasum.c
  cblas/saxpy.c
  cblas/scasum.c
  cblas/scnrm2.c
  cblas/scopy.c
  cblas/sdot.c
  cblas/sdsdot.c
  cblas/sgbmv.c
  cblas/sgemm.c
  cblas/sgemv.c
  cblas/sger.c
  cblas/snrm2.c
  cblas/srot.c
  cblas/srotg.c
  cblas/srotm.c
  cblas/srotmg.c
  cblas/ssbmv.c
  cblas/sscal.c
  cblas/sspmv.c
  cblas/sspr.c
  cblas/sspr2.c
  cblas/sswap.c
  cblas/ssymm.c
  cblas/ssymv.c
  cblas/ssyr.c
  cblas/ssyr2.c
  cblas/ssyr2k.c
  cblas/ssyrk.c
  cblas/stbmv.c
  cblas/stbsv.c
  cblas/stpmv.c
  cblas/stpsv.c
  cblas/strmm.c
  cblas/strmv.c
  cblas/strsm.c
  cblas/strsv.c
  cblas/xerbla.c
  cblas/zaxpy.c
  cblas/zcopy.c
  cblas/zdotc_sub.c
  cblas/zdotu_sub.c
  cblas/zdscal.c
  cblas/zgbmv.c
  cblas/zgemm.c
  cblas/zgemv.c
  cblas/zgerc.c
  cblas/zgeru.c
  cblas/zhbmv.c
  cblas/zhemm.c
  cblas/zhemv.c
  cblas/zher.c
  cblas/zher2.c
  cblas/zher2k.c
  cblas/zherk.c
  cblas/zhpmv.c
  cblas/zhpr.c
  cblas/zhpr2.c
  cblas/zscal.c
  cblas/zswap.c
  cblas/zsymm.c
  cblas/zsyr2k.c
  cblas/zsyrk.c
  cblas/ztbmv.c
  cblas/ztbsv.c
  cblas/ztpmv.c
  cblas/ztpsv.c
  cblas/ztrmm.c
  cblas/ztrmv.c
  cblas/ztrsm.c
  cblas/ztrsv.c
  # blas
  blas/blas.c
  # linalg
  linalg/balance.c
  linalg/balancemat.c
  linalg/bidiag.c
  linalg/cholesky.c
  linalg/cholesky_band.c
  linalg/choleskyc.c
  linalg/cod.c
  linalg/condest.c
  linalg/exponential.c
  linalg/hermtd.c
  linalg/hessenberg.c
  linalg/hesstri.c
  linalg/hh.c
  linalg/householder.c
  linalg/householdercomplex.c
  linalg/inline.c
  linalg/invtri.c
  linalg/invtri_complex.c
  linalg/ldlt.c
  linalg/ldlt_band.c
  linalg/lq.c
  linalg/lu.c
  linalg/lu_band.c
  linalg/luc.c
  linalg/mcholesky.c
  linalg/multiply.c
  linalg/pcholesky.c
  linalg/ptlq.c
  linalg/ql.c
  linalg/qr.c
  linalg/qr_band.c
  linalg/qr_ud.c
  linalg/qr_ur.c
  linalg/qr_uu.c
  linalg/qr_uz.c
  linalg/qrc.c
  linalg/qrpt.c
  linalg/rqr.c
  linalg/rqrc.c
  linalg/svd.c
  linalg/symmtd.c
  linalg/tridiag.c
  linalg/trimult.c
  linalg/trimult_complex.c
  # eigen
  eigen/francis.c
  eigen/gen.c
  eigen/genherm.c
  eigen/genhermv.c
  eigen/gensymm.c
  eigen/gensymmv.c
  eigen/genv.c
  eigen/herm.c
  eigen/hermv.c
  eigen/jacobi.c
  eigen/nonsymm.c
  eigen/nonsymmv.c
  eigen/schur.c
  eigen/sort.c
  eigen/symm.c
  eigen/symmv.c
  # specfunc
  specfunc/airy.c
  specfunc/airy_der.c
  specfunc/airy_zero.c
  specfunc/alf_P.c
  specfunc/atanint.c
  specfunc/bessel.c
  specfunc/bessel_I0.c
  specfunc/bessel_I1.c
  specfunc/bessel_In.c
  specfunc/bessel_Inu.c
  specfunc/bessel_J0.c
  specfunc/bessel_J1.c
  specfunc/bessel_Jn.c
  specfunc/bessel_Jnu.c
  specfunc/bessel_K0.c
  specfunc/bessel_K1.c
  specfunc/bessel_Kn.c
  specfunc/bessel_Knu.c
  specfunc/bessel_Y0.c
  specfunc/bessel_Y1.c
  specfunc/bessel_Yn.c
  specfunc/bessel_Ynu.c
  specfunc/bessel_amp_phase.c
  specfunc/bessel_i.c
  specfunc/bessel_j.c
  specfunc/bessel_k.c
  specfunc/bessel_olver.c
  specfunc/bessel_sequence.c
  specfunc/bessel_temme.c
  specfunc/bessel_y.c
  specfunc/bessel_zero.c
  specfunc/beta.c
  specfunc/beta_inc.c
  specfunc/clausen.c
  specfunc/coulomb.c
  specfunc/coulomb_bound.c
  specfunc/coupling.c
  specfunc/dawson.c
  specfunc/debye.c
  specfunc/dilog.c
  specfunc/elementary.c
  specfunc/ellint.c
  specfunc/elljac.c
  specfunc/erfc.c
  specfunc/exp.c
  specfunc/expint.c
  specfunc/expint3.c
  specfunc/fermi_dirac.c
  specfunc/gamma.c
  specfunc/gamma_inc.c
  specfunc/gegenbauer.c
  specfunc/hermite.c
  specfunc/hyperg.c
  specfunc/hyperg_0F1.c
  specfunc/hyperg_1F1.c
  specfunc/hyperg_2F0.c
  specfunc/hyperg_2F1.c
  specfunc/hyperg_U.c
  specfunc/inline.c
  specfunc/laguerre.c
  specfunc/lambert.c
  specfunc/legendre_H3d.c
  specfunc/legendre_P.c
  specfunc/legendre_Qn.c
  specfunc/legendre_con.c
  specfunc/legendre_poly.c
  specfunc/log.c
  specfunc/mathieu_angfunc.c
  specfunc/mathieu_charv.c
  specfunc/mathieu_coeff.c
  specfunc/mathieu_radfunc.c
  specfunc/mathieu_workspace.c
  specfunc/poch.c
  specfunc/pow_int.c
  specfunc/psi.c
  specfunc/result.c
  specfunc/shint.c
  specfunc/sincos_pi.c
  specfunc/sinint.c
  specfunc/synchrotron.c
  specfunc/transport.c
  specfunc/trig.c
  specfunc/zeta.c
  # dht
  dht/dht.c
  # qrng
  qrng/halton.c
  qrng/inline.c
  qrng/niederreiter-2.c
  qrng/qrng.c
  qrng/reversehalton.c
  qrng/sobol.c
  # rng
  rng/borosh13.c
  rng/cmrg.c
  rng/coveyou.c
  rng/default.c
  rng/file.c
  rng/fishman18.c
  rng/fishman20.c
  rng/fishman2x.c
  rng/gfsr4.c
  rng/inline.c
  rng/knuthran.c
  rng/knuthran2.c
  rng/knuthran2002.c
  rng/lecuyer21.c
  rng/minstd.c
  rng/mrg.c
  rng/mt.c
  rng/r250.c
  rng/ran0.c
  rng/ran1.c
  rng/ran2.c
  rng/ran3.c
  rng/rand.c
  rng/rand48.c
  rng/random.c
  rng/randu.c
  rng/ranf.c
  rng/ranlux.c
  rng/ranlxd.c
  rng/ranlxs.c
  rng/ranmar.c
  rng/rng.c
  rng/slatec.c
  rng/taus.c
  rng/taus113.c
  rng/transputer.c
  rng/tt.c
  rng/types.c
  rng/uni.c
  rng/uni32.c
  rng/vax.c
  rng/waterman14.c
  rng/zuf.c
  # randist
  randist/bernoulli.c
  randist/beta.c
  randist/bigauss.c
  randist/binomial.c
  randist/binomial_tpe.c
  randist/cauchy.c
  randist/chisq.c
  randist/dirichlet.c
  randist/discrete.c
  randist/erlang.c
  randist/exponential.c
  randist/exppow.c
  randist/fdist.c
  randist/flat.c
  randist/gamma.c
  randist/gauss.c
  randist/gausstail.c
  randist/gausszig.c
  randist/geometric.c
  randist/gumbel.c
  randist/hyperg.c
  randist/landau.c
  randist/laplace.c
  randist/levy.c
  randist/logarithmic.c
  randist/logistic.c
  randist/lognormal.c
  randist/multinomial.c
  randist/mvgauss.c
  randist/nbinomial.c
  randist/pareto.c
  randist/pascal.c
  randist/poisson.c
  randist/rayleigh.c
  randist/shuffle.c
  randist/sphere.c
  randist/tdist.c
  randist/weibull.c
  randist/wishart.c
  # fft
  fft/dft.c
  fft/fft.c
  # poly
  poly/dd.c
  poly/deriv.c
  poly/eval.c
  poly/solve_cubic.c
  poly/solve_quadratic.c
  poly/zsolve.c
  poly/zsolve_cubic.c
  poly/zsolve_init.c
  poly/zsolve_quadratic.c
  # fit
  fit/linear.c
  # multifit
  multifit/convergence.c
  multifit/covar.c
  multifit/fdfridge.c
  multifit/fdfsolver.c
  multifit/fdjac.c
  multifit/fsolver.c
  multifit/gcv.c
  multifit/gradient.c
  multifit/lmder.c
  multifit/lmniel.c
  multifit/multilinear.c
  multifit/multireg.c
  multifit/multirobust.c
  multifit/multiwlinear.c
  multifit/robust_wfun.c
  multifit/work.c
  # multifit_nlinear
  multifit_nlinear/cholesky.c
  multifit_nlinear/convergence.c
  multifit_nlinear/covar.c
  multifit_nlinear/dogleg.c
  multifit_nlinear/fdf.c
  multifit_nlinear/fdfvv.c
  multifit_nlinear/fdjac.c
  multifit_nlinear/lm.c
  multifit_nlinear/mcholesky.c
  multifit_nlinear/qr.c
  multifit_nlinear/scaling.c
  multifit_nlinear/subspace2D.c
  multifit_nlinear/svd.c
  multifit_nlinear/trust.c
  # multilarge
  multilarge/multilarge.c
  multilarge/normal.c
  multilarge/tsqr.c
  # multilarge_nlinear
  multilarge_nlinear/cgst.c
  multilarge_nlinear/cholesky.c
  multilarge_nlinear/convergence.c
  multilarge_nlinear/dogleg.c
  multilarge_nlinear/dummy.c
  multilarge_nlinear/fdf.c
  multilarge_nlinear/lm.c
  multilarge_nlinear/mcholesky.c
  multilarge_nlinear/scaling.c
  multilarge_nlinear/subspace2D.c
  multilarge_nlinear/trust.c
  # filter
  filter/gaussian.c
  filter/impulse.c
  filter/median.c
  filter/rmedian.c
  # movstat
  movstat/alloc.c
  movstat/apply.c
  movstat/fill.c
  movstat/funcacc.c
  movstat/madacc.c
  movstat/medacc.c
  movstat/mmacc.c
  movstat/movQn.c
  movstat/movSn.c
  movstat/movmad.c
  movstat/movmean.c
  movstat/movmedian.c
  movstat/movminmax.c
  movstat/movqqr.c
  movstat/movsum.c
  movstat/movvariance.c
  movstat/mvacc.c
  movstat/qnacc.c
  movstat/qqracc.c
  movstat/snacc.c
  movstat/sumacc.c
  # rstat
  rstat/rquantile.c
  rstat/rstat.c
  # statistics
  statistics/Qn.c
  statistics/Sn.c
  statistics/absdev.c
  statistics/covariance.c
  statistics/gastwirth.c
  statistics/kurtosis.c
  statistics/lag1.c
  statistics/mad.c
  statistics/mean.c
  statistics/median.c
  statistics/minmax.c
  statistics/p_variance.c
  statistics/quantiles.c
  statistics/select.c
  statistics/skew.c
  statistics/trmean.c
  statistics/ttest.c
  statistics/variance.c
  statistics/wabsdev.c
  statistics/wkurtosis.c
  statistics/wmean.c
  statistics/wskew.c
  statistics/wvariance.c
  # siman
  siman/siman.c
  # sum
  sum/levin_u.c
  sum/levin_utrunc.c
  sum/work_u.c
  sum/work_utrunc.c
  # integration
  integration/chebyshev.c
  integration/chebyshev2.c
  integration/cquad.c
  integration/exponential.c
  integration/fixed.c
  integration/gegenbauer.c
  integration/glfixed.c
  integration/hermite.c
  integration/jacobi.c
  integration/laguerre.c
  integration/lebedev.c
  integration/legendre.c
  integration/qag.c
  integration/qagp.c
  integration/qags.c
  integration/qawc.c
  integration/qawf.c
  integration/qawo.c
  integration/qaws.c
  integration/qcheb.c
  integration/qk.c
  integration/qk15.c
  integration/qk21.c
  integration/qk31.c
  integration/qk41.c
  integration/qk51.c
  integration/qk61.c
  integration/qmomo.c
  integration/qmomof.c
  integration/qng.c
  integration/rational.c
  integration/romberg.c
  integration/workspace.c
  # interpolation
  interpolation/accel.c
  interpolation/akima.c
  interpolation/bicubic.c
  interpolation/bilinear.c
  interpolation/cspline.c
  interpolation/inline.c
  interpolation/interp.c
  interpolation/interp2d.c
  interpolation/linear.c
  interpolation/poly.c
  interpolation/spline.c
  interpolation/spline2d.c
  interpolation/steffen.c
  # histogram
  histogram/add.c
  histogram/add2d.c
  histogram/calloc_range.c
  histogram/calloc_range2d.c
  histogram/copy.c
  histogram/copy2d.c
  histogram/file.c
  histogram/file2d.c
  histogram/get.c
  histogram/get2d.c
  histogram/init.c
  histogram/init2d.c
  histogram/maxval.c
  histogram/maxval2d.c
  histogram/oper.c
  histogram/oper2d.c
  histogram/params.c
  histogram/params2d.c
  histogram/pdf.c
  histogram/pdf2d.c
  histogram/reset.c
  histogram/reset2d.c
  histogram/stat.c
  histogram/stat2d.c
  # ode-initval
  ode-initval/bsimp.c
  ode-initval/control.c
  ode-initval/cscal.c
  ode-initval/cstd.c
  ode-initval/evolve.c
  ode-initval/gear1.c
  ode-initval/gear2.c
  ode-initval/rk2.c
  ode-initval/rk2imp.c
  ode-initval/rk2simp.c
  ode-initval/rk4.c
  ode-initval/rk4imp.c
  ode-initval/rk8pd.c
  ode-initval/rkck.c
  ode-initval/rkf45.c
  ode-initval/step.c
  # ode-initval2
  ode-initval2/bsimp.c
  ode-initval2/control.c
  ode-initval2/cscal.c
  ode-initval2/cstd.c
  ode-initval2/driver.c
  ode-initval2/evolve.c
  ode-initval2/msadams.c
  ode-initval2/msbdf.c
  ode-initval2/rk1imp.c
  ode-initval2/rk2.c
  ode-initval2/rk2imp.c
  ode-initval2/rk4.c
  ode-initval2/rk4imp.c
  ode-initval2/rk8pd.c
  ode-initval2/rkck.c
  ode-initval2/rkf45.c
  ode-initval2/step.c
  # roots
  roots/bisection.c
  roots/brent.c
  roots/convergence.c
  roots/falsepos.c
  roots/fdfsolver.c
  roots/fsolver.c
  roots/newton.c
  roots/secant.c
  roots/steffenson.c
  # multiroots
  multiroots/broyden.c
  multiroots/convergence.c
  multiroots/dnewton.c
  multiroots/fdfsolver.c
  multiroots/fdjac.c
  multiroots/fsolver.c
  multiroots/gnewton.c
  multiroots/hybrid.c
  multiroots/hybridj.c
  multiroots/newton.c
  # min
  min/bracketing.c
  min/brent.c
  min/convergence.c
  min/fsolver.c
  min/golden.c
  min/quad_golden.c
  # multimin
  multimin/conjugate_fr.c
  multimin/conjugate_pr.c
  multimin/convergence.c
  multimin/diff.c
  multimin/fdfminimizer.c
  multimin/fminimizer.c
  multimin/simplex.c
  multimin/simplex2.c
  multimin/steepest_descent.c
  multimin/vector_bfgs.c
  multimin/vector_bfgs2.c
  # monte
  monte/miser.c
  monte/plain.c
  monte/vegas.c
  # ntuple
  ntuple/ntuple.c
  # diff
  diff/diff.c
  # deriv
  deriv/deriv.c
  # cdf
  cdf/beta.c
  cdf/betainv.c
  cdf/binomial.c
  cdf/cauchy.c
  cdf/cauchyinv.c
  cdf/chisq.c
  cdf/chisqinv.c
  cdf/exponential.c
  cdf/exponentialinv.c
  cdf/exppow.c
  cdf/fdist.c
  cdf/fdistinv.c
  cdf/flat.c
  cdf/flatinv.c
  cdf/gamma.c
  cdf/gammainv.c
  cdf/gauss.c
  cdf/gaussinv.c
  cdf/geometric.c
  cdf/gumbel1.c
  cdf/gumbel1inv.c
  cdf/gumbel2.c
  cdf/gumbel2inv.c
  cdf/hypergeometric.c
  cdf/laplace.c
  cdf/laplaceinv.c
  cdf/logistic.c
  cdf/logisticinv.c
  cdf/lognormal.c
  cdf/lognormalinv.c
  cdf/nbinomial.c
  cdf/pareto.c
  cdf/paretoinv.c
  cdf/pascal.c
  cdf/poisson.c
  cdf/rayleigh.c
  cdf/rayleighinv.c
  cdf/tdist.c
  cdf/tdistinv.c
  cdf/weibull.c
  cdf/weibullinv.c
  # wavelet
  wavelet/bspline.c
  wavelet/daubechies.c
  wavelet/dwt.c
  wavelet/haar.c
  wavelet/wavelet.c
  # bspline
  bspline/bspline.c
  bspline/eval.c
  bspline/gram.c
  bspline/greville.c
  bspline/inline.c
  bspline/integ.c
  bspline/interp.c
  bspline/ls.c
  bspline/old.c
  # spblas
  spblas/spdgemm.c
  spblas/spdgemv.c
  # spmatrix
  spmatrix/compress.c
  spmatrix/copy.c
  spmatrix/file.c
  spmatrix/getset.c
  spmatrix/init.c
  spmatrix/minmax.c
  spmatrix/oper.c
  spmatrix/prop.c
  spmatrix/swap.c
  spmatrix/util.c
  # splinalg
  splinalg/gmres.c
  splinalg/itersolve.c
  # top level
  version.c
)

add_library(gsl SHARED ${GSL_SOURCES})
target_include_directories(gsl PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${GSL_INCLUDE_DIR}")
target_compile_definitions(gsl PRIVATE HAVE_CONFIG_H)
target_link_libraries(gsl PRIVATE m)
set_target_properties(gsl PROPERTIES VERSION 28.0.0 SOVERSION 28)
# Upstream does not hide any symbols; neither does this build.

# The two command-line programs of GSL.
foreach(prog gsl-histogram gsl-randist)
  add_executable(${prog} ${prog}.c)
  target_include_directories(${prog} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${GSL_INCLUDE_DIR}")
  target_compile_definitions(${prog} PRIVATE HAVE_CONFIG_H)
  target_link_libraries(${prog} PRIVATE gsl m)
endforeach()

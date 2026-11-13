// Runs the upstream GSL 2.8 test programs against the library under test.
//
// Each upstream test program is a separate executable (built from unchanged
// upstream sources, see CMakeLists.txt). A gtest case runs one program in a
// fresh scratch directory and checks that it exits with status 0 and prints no
// "FAIL:" line. The upstream harness prints a "FAIL:" line for each failed
// assertion and nothing for the passed ones. (GSL_TEST_VERBOSE=1 would also
// print a "PASS:" line per assertion: about 117 million lines in total, which
// makes the three largest programs 20 to 90 times slower.)
#include <gtest/gtest.h>

#include <ftw.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct RunResult {
  int wait_status = -1;
  std::string output;
};

int RemoveEntry(const char* path, const struct stat*, int, struct FTW*) {
  remove(path);
  return 0;
}

std::string MakeScratchDir() {
  const char* base = getenv("HARVEST_TEST_TMPDIR");
  if (!base || !*base) base = getenv("TMPDIR");
  if (!base || !*base) base = "/tmp";
  std::string tmpl = std::string(base) + "/gsl_upstream_XXXXXX";
  std::vector<char> buf(tmpl.begin(), tmpl.end());
  buf.push_back('\0');
  if (!mkdtemp(buf.data())) return std::string();
  return std::string(buf.data());
}

RunResult RunProgram(const std::string& exe) {
  RunResult r;
  std::string dir = MakeScratchDir();
  if (dir.empty()) {
    r.output = "cannot create scratch directory";
    return r;
  }
  int fds[2];
  if (pipe(fds) != 0) {
    r.output = "pipe failed";
    return r;
  }
  pid_t pid = fork();
  if (pid == 0) {
    close(fds[0]);
    dup2(fds[1], 1);
    dup2(fds[1], 2);
    close(fds[1]);
    int null = open("/dev/null", O_RDONLY);
    if (null >= 0) dup2(null, 0);
    if (chdir(dir.c_str()) != 0) _exit(126);
    unsetenv("GSL_TEST_VERBOSE");
    // gsl_rng_env_setup() (used by five programs) reads these two.
    unsetenv("GSL_RNG_TYPE");
    unsetenv("GSL_RNG_SEED");
    setenv("LC_ALL", "C", 1);
    execl(exe.c_str(), exe.c_str(), (char*)nullptr);
    _exit(127);
  }
  close(fds[1]);
  char buf[65536];
  ssize_t n;
  while ((n = read(fds[0], buf, sizeof buf)) > 0) r.output.append(buf, (size_t)n);
  close(fds[0]);
  waitpid(pid, &r.wait_status, 0);
  nftw(dir.c_str(), RemoveEntry, 16, FTW_DEPTH | FTW_PHYS);
  return r;
}

void CheckProgram(const char* exe_name) {
  std::string exe = std::string(GSL_TEST_PROGRAM_DIR) + "/" + exe_name;
  RunResult r = RunProgram(exe);
  size_t fails = 0;
  std::string fail_lines;
  size_t pos = 0;
  while (pos < r.output.size()) {
    size_t eol = r.output.find('\n', pos);
    if (eol == std::string::npos) eol = r.output.size();
    std::string line = r.output.substr(pos, eol - pos);
    pos = eol + 1;
    if (line.compare(0, 6, "FAIL: ") == 0) {
      if (++fails <= 25) fail_lines += line + "\n";
    }
  }
  ::testing::Test::RecordProperty("assertions_failed", (int)fails);
  bool exited = WIFEXITED(r.wait_status);
  EXPECT_TRUE(exited && WEXITSTATUS(r.wait_status) == 0)
      << (exited ? "exit status " + std::to_string(WEXITSTATUS(r.wait_status))
                 : std::string("killed by signal ") +
                       std::to_string(WTERMSIG(r.wait_status)))
      << "\nlast output:\n"
      << r.output.substr(r.output.size() > 2000 ? r.output.size() - 2000 : 0);
  EXPECT_EQ(fails, 0u) << fails << " failed assertions, first ones:\n" << fail_lines;
}

}  // namespace

TEST(GslUpstream, block) { CheckProgram("gsl_test_block"); }
TEST(GslUpstream, bspline) { CheckProgram("gsl_test_bspline"); }
TEST(GslUpstream, bst) { CheckProgram("gsl_test_bst"); }
TEST(GslUpstream, cblas) { CheckProgram("gsl_test_cblas"); }
TEST(GslUpstream, cdf) { CheckProgram("gsl_test_cdf"); }
TEST(GslUpstream, cheb) { CheckProgram("gsl_test_cheb"); }
TEST(GslUpstream, combination) { CheckProgram("gsl_test_combination"); }
TEST(GslUpstream, complex) { CheckProgram("gsl_test_complex"); }
TEST(GslUpstream, complex_c11) { CheckProgram("gsl_test_complex_c11"); }
TEST(GslUpstream, const) { CheckProgram("gsl_test_const"); }
TEST(GslUpstream, deriv) { CheckProgram("gsl_test_deriv"); }
TEST(GslUpstream, dht) { CheckProgram("gsl_test_dht"); }
TEST(GslUpstream, diff) { CheckProgram("gsl_test_diff"); }
TEST(GslUpstream, eigen) { CheckProgram("gsl_test_eigen"); }
TEST(GslUpstream, err) { CheckProgram("gsl_test_err"); }
TEST(GslUpstream, fft) { CheckProgram("gsl_test_fft"); }
TEST(GslUpstream, filter) { CheckProgram("gsl_test_filter"); }
TEST(GslUpstream, fit) { CheckProgram("gsl_test_fit"); }
TEST(GslUpstream, histogram) { CheckProgram("gsl_test_histogram"); }
TEST(GslUpstream, ieee_utils) { CheckProgram("gsl_test_ieee_utils"); }
TEST(GslUpstream, integration) { CheckProgram("gsl_test_integration"); }
TEST(GslUpstream, interpolation) { CheckProgram("gsl_test_interpolation"); }
TEST(GslUpstream, linalg) { CheckProgram("gsl_test_linalg"); }
TEST(GslUpstream, matrix) { CheckProgram("gsl_test_matrix"); }
TEST(GslUpstream, matrix_static) { CheckProgram("gsl_test_matrix_static"); }
TEST(GslUpstream, min) { CheckProgram("gsl_test_min"); }
TEST(GslUpstream, monte) { CheckProgram("gsl_test_monte"); }
TEST(GslUpstream, movstat) { CheckProgram("gsl_test_movstat"); }
TEST(GslUpstream, multifit) { CheckProgram("gsl_test_multifit"); }
TEST(GslUpstream, multifit_nlinear) { CheckProgram("gsl_test_multifit_nlinear"); }
TEST(GslUpstream, multilarge) { CheckProgram("gsl_test_multilarge"); }
TEST(GslUpstream, multilarge_nlinear) { CheckProgram("gsl_test_multilarge_nlinear"); }
TEST(GslUpstream, multimin) { CheckProgram("gsl_test_multimin"); }
TEST(GslUpstream, multiroots) { CheckProgram("gsl_test_multiroots"); }
TEST(GslUpstream, multiset) { CheckProgram("gsl_test_multiset"); }
TEST(GslUpstream, ntuple) { CheckProgram("gsl_test_ntuple"); }
TEST(GslUpstream, ode_initval) { CheckProgram("gsl_test_ode_initval"); }
TEST(GslUpstream, ode_initval2) { CheckProgram("gsl_test_ode_initval2"); }
TEST(GslUpstream, permutation) { CheckProgram("gsl_test_permutation"); }
TEST(GslUpstream, poly) { CheckProgram("gsl_test_poly"); }
TEST(GslUpstream, qrng) { CheckProgram("gsl_test_qrng"); }
TEST(GslUpstream, randist) { CheckProgram("gsl_test_randist"); }
TEST(GslUpstream, rng) { CheckProgram("gsl_test_rng"); }
TEST(GslUpstream, roots) { CheckProgram("gsl_test_roots"); }
TEST(GslUpstream, rstat) { CheckProgram("gsl_test_rstat"); }
TEST(GslUpstream, siman) { CheckProgram("gsl_test_siman"); }
TEST(GslUpstream, sort) { CheckProgram("gsl_test_sort"); }
TEST(GslUpstream, spblas) { CheckProgram("gsl_test_spblas"); }
TEST(GslUpstream, specfunc) { CheckProgram("gsl_test_specfunc"); }
TEST(GslUpstream, splinalg) { CheckProgram("gsl_test_splinalg"); }
TEST(GslUpstream, spmatrix) { CheckProgram("gsl_test_spmatrix"); }
TEST(GslUpstream, statistics) { CheckProgram("gsl_test_statistics"); }
TEST(GslUpstream, sum) { CheckProgram("gsl_test_sum"); }
TEST(GslUpstream, sys) { CheckProgram("gsl_test_sys"); }
TEST(GslUpstream, vector) { CheckProgram("gsl_test_vector"); }
TEST(GslUpstream, vector_static) { CheckProgram("gsl_test_vector_static"); }
TEST(GslUpstream, wavelet) { CheckProgram("gsl_test_wavelet"); }

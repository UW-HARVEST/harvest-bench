// Runs the upstream Tcl test files (tests/*.test, tcltest format) against the
// tcltest shell. One gtest case per test file: the file runs in its own
// process, in a scratch copy of upstream/tests, with its own -tmpdir, and the
// case passes when the file reports no failed test and no error.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

#include "harvest_bin.h"

namespace fs = std::filesystem;

namespace {

std::vector<std::string> LoadList() {
  const char* over = std::getenv("TCLT_LIST");
  std::ifstream in(over && *over ? over : TCLT_LIST_PATH);
  std::vector<std::string> v;
  for (std::string l; std::getline(in, l);)
    if (!l.empty() && l[0] != '#') v.push_back(l);
  return v;
}

std::string ParamName(const ::testing::TestParamInfo<std::string>& i) {
  std::string n = i.param;
  if (n.size() > 5 && n.compare(n.size() - 5, 5, ".test") == 0) n.resize(n.size() - 5);
  for (char& c : n)
    if (!isalnum((unsigned char)c)) c = '_';
  return n;
}

std::string ScratchBase() {
  const char* b = std::getenv("HARVEST_TEST_TMPDIR");
  if (!b || !*b) b = std::getenv("TMPDIR");
  if (!b || !*b) b = "/tmp";
  return b;
}

// First lines of every failed test, as tcltest prints them.
std::string FailureExcerpt(const std::string& out) {
  std::string r;
  size_t pos = 0;
  int shown = 0;
  while (shown < 5) {
    size_t f = out.find("==== ", pos);
    if (f == std::string::npos) break;
    size_t e = out.find("\n==== ", f + 5);
    // from the header line to the next header line, at most 1200 bytes
    size_t end = out.find("FAILED", f);
    if (end == std::string::npos) { pos = f + 5; continue; }
    size_t stop = out.find("\n\n\n", end);
    if (stop == std::string::npos) stop = std::min(out.size(), end + 1200);
    r += out.substr(f, std::min<size_t>(stop - f, 1200)) + "\n...\n";
    pos = stop;
    ++shown;
    (void)e;
  }
  if (r.empty()) r = out.substr(out.size() > 3000 ? out.size() - 3000 : 0);
  return r;
}

class Tcl_Test : public ::testing::TestWithParam<std::string> {};

TEST_P(Tcl_Test, Run) {
  const std::string file = GetParam();
  // A fresh scratch directory for this test file.
  std::string tmpl = ScratchBase() + "/tclt-XXXXXX";
  std::vector<char> b(tmpl.begin(), tmpl.end());
  b.push_back('\0');
  ASSERT_NE(mkdtemp(b.data()), nullptr) << "cannot create scratch directory";
  const std::string dir = b.data();
  const std::string tests = dir + "/tests", tmp = dir + "/tmp", home = dir + "/home";
  std::error_code ec;
  fs::create_directories(tmp, ec);
  fs::create_directories(home, ec);
  fs::copy(fs::path(TCLT_UPSTREAM_DIR) / "tests", tests,
           fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
  ASSERT_FALSE(ec) << "cannot copy the tests: " << ec.message();

  harvest_bin::Request req;
  req.args = {file, "-tmpdir", tmp};
  req.cwd = tests;
  const std::string bindir = fs::path(HARVEST_BIN_PATH).parent_path().string();
  const char* path = std::getenv("PATH");
  req.env["PATH"] = bindir + ":" + (path ? path : "/usr/bin:/bin");  // nameofexecutable
  req.env["HOME"] = home;
  req.env["LC_ALL"] = "C.UTF-8";
  req.env["LANG"] = "C.UTF-8";
  req.env["TCL_LIBRARY"] = std::string(TCLT_UPSTREAM_DIR) + "/library";
  req.env["TMPDIR"] = tmp;
  harvest_bin::Result r = harvest_bin::run(req);

  const std::string all = r.out + r.err;
  const bool ok_run = r.exited(0);
  std::smatch m;
  static const std::regex summary(
      "(^|\n)[^\n]*\\.test:\tTotal\t(\\d+)\tPassed\t(\\d+)\tSkipped\t(\\d+)\tFailed\t(\\d+)");
  bool have = false;
  long total = 0, failed = -1;
  {
    std::string::const_iterator s = all.begin();
    std::smatch mm;
    while (std::regex_search(s, all.end(), mm, summary)) {
      have = true;
      total = std::stol(mm[2]);
      failed = std::stol(mm[5]);
      s = mm.suffix().first;
    }
  }
  const bool errfile = all.find("Test file error") != std::string::npos;
  fs::remove_all(dir, ec);  // this test's own scratch copy

  EXPECT_TRUE(ok_run) << r.describe();
  ASSERT_TRUE(have) << "no summary line in the output of " << file << " ("
                    << r.describe() << ")\n" << all.substr(all.size() > 3000 ? all.size() - 3000 : 0);
  EXPECT_GT(total, 0) << "the file ran no tests";
  EXPECT_EQ(failed, 0) << failed << " of " << total << " tests failed\n" << FailureExcerpt(all);
  EXPECT_FALSE(errfile) << "the test file stopped with an error\n" << FailureExcerpt(all);
}

INSTANTIATE_TEST_SUITE_P(Upstream, Tcl_Test, ::testing::ValuesIn(LoadList()), ParamName);

}  // namespace

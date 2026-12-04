// Tests of the pcre2grep program: the upstream script RunGrepTest, run
// unchanged.
//
// Pcre2GrepRun.ScriptCompletes runs RunGrepTest once per process with the
// executable under test as $pcre2grep, in a scratch copy of upstream/grep/
// (the script and the testdata files it reads). The script collects the
// output of its numbered tests in a file and compares that file with an
// expected file once per section. A stand-in `diff` first in PATH records the
// collected file under the name of the expected file instead of comparing it
// (glue/grep_bin/diff), and a stand-in pcre2test answers the script's
// configuration probes with the test_case build's values
// (glue/grep_bin/pcre2test). Each Blocks/Grep*.Matches/<label> case then
// compares one test, from its "Test <label>" header line up to the next one,
// with the same test in the expected file. Lines compare as `diff -b` compares
// them, the option RunGrepTest uses: a run of white space matches any other
// run, and white space at the end of a line is ignored.
#include <gtest/gtest.h>

#include <harvest_bin.h>

#include <sys/stat.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

const std::string kUpstreamDir = GREP_UPSTREAM_DIR;  // RunGrepTest + testdata/
const std::string kStandInDir = GREP_STANDIN_DIR;    // diff, pcre2test

struct GrepRecord {
  std::string setup_error;                    // nonempty: the script never ran
  harvest_bin::Result run;                    // the run of RunGrepTest
  std::map<std::string, std::string> files;  // expected-file name -> collected output
};

std::string ReadFile(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

std::string Prepare(const fs::path& root) {
  std::error_code ec;
  fs::copy(kUpstreamDir, root / "src", fs::copy_options::recursive, ec);
  if (ec) return "copy " + kUpstreamDir + ": " + ec.message();
  for (const char* d : {"bin", "build", "record"}) {
    fs::create_directory(root / d, ec);
    if (ec) return std::string("mkdir ") + d + ": " + ec.message();
  }
  for (const char* tool : {"diff", "pcre2test"}) {
    fs::copy_file(fs::path(kStandInDir) / tool, root / "bin" / tool, ec);
    if (ec) return std::string("copy ") + tool + ": " + ec.message();
    fs::permissions(root / "bin" / tool,
                    fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                        fs::perms::others_read | fs::perms::others_exec,
                    ec);
    if (ec) return std::string("chmod ") + tool + ": " + ec.message();
  }
  fs::create_symlink(harvest_bin::path(), root / "bin" / harvest_bin::name(), ec);
  if (ec) return "symlink to the executable under test: " + ec.message();
  return "";
}

const GrepRecord& Record() {
  static const GrepRecord record = [] {
    GrepRecord r;
    const std::string dir = harvest_bin::make_scratch_dir("rungreptest");
    if (dir.empty()) {
      r.setup_error = "cannot create a scratch directory";
      return r;
    }
    const fs::path root = dir;
    r.setup_error = Prepare(root);
    if (!r.setup_error.empty()) return r;

    harvest_bin::Request q;
    q.exe = "/bin/sh";
    q.argv0 = "sh";
    q.args = {(root / "src" / "RunGrepTest").string()};
    q.cwd = (root / "build").string();
    q.env = {
        {"PATH", (root / "bin").string() + ":/usr/local/bin:/usr/bin:/bin"},
        {"pcre2grep", (root / "bin" / harvest_bin::name()).string()},
        {"pcre2test", (root / "bin" / "pcre2test").string()},
        {"srcdir", (root / "src").string()},
        {"HARVEST_GREP_RECORD_DIR", (root / "record").string()},
    };
    r.run = harvest_bin::run(q);
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(root / "record", ec))
      r.files[e.path().filename().string()] = ReadFile(e.path());
    return r;
  }();
  return record;
}

std::string RunSummary(const GrepRecord& r) {
  if (!r.setup_error.empty()) return "setup failed: " + r.setup_error;
  return "RunGrepTest " + r.run.describe() + "\nstdout:\n" + r.run.out + "stderr:\n" + r.run.err;
}

// Lines of a file; a final newline does not start another line.
std::vector<std::string> Lines(const std::string& text) {
  std::vector<std::string> lines;
  std::string::size_type start = 0;
  while (start < text.size()) {
    auto nl = text.find('\n', start);
    if (nl == std::string::npos) nl = text.size();
    lines.push_back(text.substr(start, nl - start));
    start = nl + 1;
  }
  return lines;
}

using Blocks = std::vector<std::pair<std::string, std::vector<std::string>>>;

// The tests of a collected or expected file, keyed by the label of their
// header line ("---- Test 12 ----" or "--- Test 1 ---"). Lines before the
// first header belong to the first test. A file without headers is one test,
// labeled "Whole".
Blocks Split(const std::string& text) {
  static const std::regex header("^-+ Test ([A-Za-z0-9]+) -+\r?$");
  Blocks blocks;
  std::vector<std::string> preamble;
  for (auto& line : Lines(text)) {
    std::smatch m;
    if (std::regex_match(line, m, header)) {
      blocks.emplace_back(m[1].str(), std::vector<std::string>{});
      if (blocks.size() == 1) blocks.back().second = std::move(preamble);
    } else if (blocks.empty()) {
      preamble.push_back(line);
      continue;
    }
    if (!blocks.empty()) blocks.back().second.push_back(line);
  }
  if (blocks.empty()) blocks.emplace_back("Whole", std::move(preamble));
  return blocks;
}

// One line as `diff -b` sees it.
std::string IgnoreSpaceChange(const std::string& line) {
  std::string out;
  bool in_space = false;
  for (char c : line) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f') {
      in_space = true;
      continue;
    }
    if (in_space) out += ' ';
    in_space = false;
    out += c;
  }
  return out;
}

std::string Join(const std::vector<std::string>& lines) {
  std::string s;
  for (auto& l : lines) s += l + "\n";
  return s;
}

std::vector<std::string> ExpectedLabels(const char* file) {
  std::vector<std::string> labels;
  for (auto& b : Split(ReadFile(fs::path(kUpstreamDir) / "testdata" / file)))
    labels.push_back(b.first);
  return labels;
}

std::string LabelName(const testing::TestParamInfo<std::string>& info) {
  return info.param == "Whole" ? info.param : "Test" + info.param;
}

class GrepBlockTest : public testing::TestWithParam<std::string> {
 protected:
  void Check(const char* file) {
    const std::string& label = GetParam();
    Blocks expected = Split(ReadFile(fs::path(kUpstreamDir) / "testdata" / file));
    const std::vector<std::string>* want = nullptr;
    for (auto& b : expected)
      if (b.first == label) want = &b.second;
    ASSERT_NE(want, nullptr) << "no test " << label << " in " << file;

    const GrepRecord& r = Record();
    auto it = r.files.find(file);
    if (it == r.files.end())
      FAIL() << "NOT_REACHED: RunGrepTest did not compare its output with " << file << "\n"
             << RunSummary(r);
    Blocks actual = Split(it->second);
    const std::vector<std::string>* got = nullptr;
    int seen = 0;
    for (auto& b : actual)
      if (b.first == label) {
        got = &b.second;
        ++seen;
      }
    if (!got) FAIL() << "NOT_REACHED: the output for " << file << " has no test " << label;
    EXPECT_EQ(seen, 1) << "the output for " << file << " has test " << label << " " << seen
                       << " times";

    bool same = want->size() == got->size();
    for (size_t i = 0; same && i < want->size(); ++i)
      same = IgnoreSpaceChange((*want)[i]) == IgnoreSpaceChange((*got)[i]);
    EXPECT_TRUE(same) << "expected:\n" << Join(*want) << "actual:\n" << Join(*got);
  }
};

}  // namespace

// The whole script ran to its end with exit status 0. Its last section runs
// pcre2grep nine times with unusual arguments and checks only their exit
// statuses; the script exits with 1 when one differs.
TEST(Pcre2GrepRun, ScriptCompletes) {
  const GrepRecord& r = Record();
  ASSERT_TRUE(r.setup_error.empty()) << RunSummary(r);
  EXPECT_TRUE(r.run.exited(0)) << RunSummary(r);
}

#define GREP_FILE_SUITE(Name, file)                                         \
  class Name : public GrepBlockTest {};                                     \
  TEST_P(Name, Matches) { Check(file); }                                    \
  INSTANTIATE_TEST_SUITE_P(Blocks, Name, testing::ValuesIn(ExpectedLabels(file)), \
                           LabelName)

// Main features: tests 1 to 160.
GREP_FILE_SUITE(GrepMain, "grepoutput");
// UTF-8 features: tests U1 to U10.
GREP_FILE_SUITE(GrepUtf8, "grepoutput8");
// Newline settings: tests N1 to N8.
GREP_FILE_SUITE(GrepNewline, "grepoutputN");
// Newline settings with UTF-8 (the script's output keeps only test UN2).
GREP_FILE_SUITE(GrepNewlineUtf8, "grepoutputUN");
// Callout scripts, with fork support: tests 1 to 6.
GREP_FILE_SUITE(GrepCallout, "grepoutputC");
// Callout scripts with UTF-8, with fork support: tests 1 and 2.
GREP_FILE_SUITE(GrepCalloutUtf8, "grepoutputCU");
// Reading a .gz file.
GREP_FILE_SUITE(GrepGzip, "grepoutputCgz");

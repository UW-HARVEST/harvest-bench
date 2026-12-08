// Runs the upstream Tcl test files (tests/*.test, tcltest format) against the
// tcltest shell and scores each sub-test (one tcltest `test` command) on its
// own.
//
// A test file runs once per process, and its record is kept in memory for all
// cases of that file:
//   - The run uses a scratch directory with a copy of upstream/tests, the
//     -tmpdir, HOME, and bin/ with the executable under test and the dltest/
//     fixture modules next to it (Tcl looks for them in
//     [file dirname [info nameofexecutable]]/dltest).
//   - With "-verbose bpste", tcltest prints "---- <name> start" when a
//     sub-test starts, then "++++ <name> PASSED", "==== <name> FAILED", or
//     "++++ <name> SKIPPED: <constraints>".
//   - A sub-test passes when its start line is followed by its PASSED line,
//     and it has no FAILED line. A listed sub-test that is skipped, fails, or
//     is not reported fails.
//   - When the run stops inside a sub-test (a signal, an exit, more output
//     than harvest_bin.h keeps, or no record line for half of the time that
//     is left), that sub-test fails, and the file runs again with tcltest
//     -skip for that sub-test and the sub-tests already reported. This
//     repeats until the file completes or the time runs out; sub-tests that
//     no run reports fail.
//
// Cases (tests.txt lists them; the list comes from the C build):
//   Upstream/TclFile.Run/<file>  the file runs to its end in one run: exit
//       status 0, its summary line, no "Test file error". For a file that is
//       scored as a whole, also: every sub-test that the C build passes
//       passes (compared by count and digest of the sorted names).
//   Upstream/TclSubTest.Passes/<file>__<sub-test>  one scored sub-test.
//
// TCLT_LIST=<file> replaces tests.txt. TCLT_RECORD_DIR=<dir> writes the
// record of each file to <dir>/<file>.rec; ../tools/baseline.py makes
// tests.txt and manifest.json from such records.
#include <gtest/gtest.h>

#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "harvest_bin.h"

namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------------------
// The list (tests.txt):
//   <file>                                  a test file that the suite runs
//   <file> TAB <name>                       a scored sub-test
//   <file> TAB * TAB <count> TAB <digest>   the file is scored as a whole
//   <file> TAB - TAB <name>                 in a file scored as a whole: a
//                                           sub-test that is not scored

struct FileEntry {
  std::string file, id;
  bool whole = false;
  long count = 0;
  std::string digest;
  std::set<std::string> ignored;
};

struct SubEntry {
  std::string file, name, id;
};

void PrintTo(const FileEntry& e, std::ostream* os) { *os << e.file; }
void PrintTo(const SubEntry& e, std::ostream* os) { *os << e.file << ": " << e.name; }

struct List {
  std::vector<FileEntry> files;
  std::vector<SubEntry> subs;
};

std::vector<std::string> SplitTabs(const std::string& l) {
  std::vector<std::string> v;
  size_t s = 0;
  for (;;) {
    size_t t = l.find('\t', s);
    v.push_back(l.substr(s, t == std::string::npos ? std::string::npos : t - s));
    if (t == std::string::npos) return v;
    s = t + 1;
  }
}

std::string Ident(const std::string& s) {
  std::string n = s;
  for (char& c : n)
    if (!isalnum((unsigned char)c)) c = '_';
  return n;
}

const List& GetList() {
  static const List list = [] {
    List l;
    const char* over = std::getenv("TCLT_LIST");
    std::ifstream in(over && *over ? over : TCLT_LIST_PATH);
    std::map<std::string, size_t> file_index;
    std::set<std::string> ids;
    for (std::string line; std::getline(in, line);) {
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> f = SplitTabs(line);
      auto it = file_index.find(f[0]);
      if (it == file_index.end()) {
        FileEntry e;
        e.file = f[0];
        e.id = Ident(f[0].size() > 5 && f[0].compare(f[0].size() - 5, 5, ".test") == 0
                         ? f[0].substr(0, f[0].size() - 5)
                         : f[0]);
        it = file_index.emplace(f[0], l.files.size()).first;
        l.files.push_back(e);
      }
      FileEntry& fe = l.files[it->second];
      if (f.size() == 4 && f[1] == "*") {
        fe.whole = true;
        fe.count = std::stol(f[2]);
        fe.digest = f[3];
      } else if (f.size() == 3 && f[1] == "-") {
        fe.ignored.insert(f[2]);
      } else if (f.size() == 2) {
        // Unique, alphanumeric and underscore only, as gtest requires. Names
        // that differ only in punctuation get a number.
        std::string id = fe.id + "__" + Ident(f[1]), base = id;
        for (int n = 2; !ids.insert(id).second; n++) id = base + "_" + std::to_string(n);
        l.subs.push_back({f[0], f[1], id});
      }
    }
    return l;
  }();
  return list;
}

// ---------------------------------------------------------------------------
// One run of the executable under test over one test file.

double Now() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

const double kProcessStart = Now();

std::string ScratchBase() {
  const char* b = std::getenv("HARVEST_TEST_TMPDIR");
  if (!b || !*b) b = std::getenv("TMPDIR");
  if (!b || !*b) b = "/tmp";
  return b;
}

// The time for one test file: the invocation's granted time less one second
// under the runner, else ten minutes.
double FileSeconds() {
  const char* soft = std::getenv("HARVEST_TEST_SOFT_TIMEOUT_SECS");
  if (!soft || !*soft) return 600;
  double s = std::atof(soft) - 1;
  return s > 1 ? s : 1;
}

struct Run {
  harvest_bin::Result r;
  std::string error;  // the suite could not run the file
  std::string stop;   // why the suite stopped the run
  std::string dir;    // the scratch directory of the run
  std::string Describe() const {
    if (!error.empty()) return error;
    if (r.timed_out) return "the run used all of its time and was stopped";
    if (r.stopped) return stop;
    return r.describe();
  }
  bool Stopped() const { return r.timed_out || r.stopped || r.term_signal; }
};

bool IsRecordLine(const char* p, size_t n) {
  return n >= 5 && (!memcmp(p, "---- ", 5) || !memcmp(p, "++++ ", 5) || !memcmp(p, "==== ", 5));
}

bool CopyTree(const fs::path& from, const fs::path& to, std::string* err) {
  std::error_code ec;
  fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
  if (ec) *err = "cannot copy " + from.string() + ": " + ec.message();
  return !ec;
}

// Makes <dir>/{tests,tmp,home,bin} and puts the executable under test, with
// dltest/ next to it, in bin/.
bool PrepareScratch(const std::string& dir, std::string* err) {
  std::error_code ec;
  for (const char* d : {"tmp", "home", "bin"}) fs::create_directories(dir + "/" + d, ec);
  if (!CopyTree(fs::path(TCLT_UPSTREAM_DIR) / "tests", dir + "/tests", err)) return false;
  if (!CopyTree(TCLT_DLTEST_DIR, dir + "/bin/dltest", err)) return false;
  const std::string exe = dir + "/bin/" + HARVEST_BIN_NAME;
  if (link(HARVEST_BIN_PATH, exe.c_str()) != 0) {
    fs::copy_file(HARVEST_BIN_PATH, exe, ec);
    if (ec) {
      *err = std::string("cannot copy the executable under test ") + HARVEST_BIN_PATH + ": " +
             ec.message();
      return false;
    }
    fs::permissions(exe, fs::perms::owner_all, fs::perm_options::add, ec);
  }
  return true;
}

// Runs the file once through harvest_bin.h. When the suite stops a run
// (stall or output cap), harvest_bin.h kills the executable as at a timeout;
// processes that it started stay in the process group until the runner ends
// the invocation.
Run RunFile(const std::string& file, const std::vector<std::string>& extra, double deadline) {
  Run run;
  std::string tmpl = ScratchBase() + "/tclt-XXXXXX";
  std::vector<char> b(tmpl.begin(), tmpl.end());
  b.push_back('\0');
  if (!mkdtemp(b.data())) {
    run.error = "cannot create a scratch directory";
    return run;
  }
  const std::string dir = b.data();
  run.dir = dir;
  struct Cleanup {
    std::string d;
    ~Cleanup() {
      std::error_code ec;
      // Tests can leave read-only directories behind.
      for (auto it = fs::recursive_directory_iterator(d, ec); !ec && it != fs::end(it);
           it.increment(ec))
        if (it->is_directory(ec) && !it->is_symlink(ec))
          fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
      fs::remove_all(d, ec);
    }
  } cleanup{dir};
  if (!PrepareScratch(dir, &run.error)) return run;

  harvest_bin::Request q;
  q.exe = dir + "/bin/" + HARVEST_BIN_NAME;
  q.cwd = dir + "/tests";
  q.args = {file, "-tmpdir", dir + "/tmp", "-verbose", "bpste"};
  q.args.insert(q.args.end(), extra.begin(), extra.end());
  q.env = {
      // The executable's directory first: Tcl derives [info nameofexecutable]
      // from argv[0] through PATH.
      {"PATH", dir + "/bin:/usr/local/bin:/usr/bin:/bin"},
      {"HOME", dir + "/home"},
      {"TMPDIR", dir + "/tmp"},
      // The upstream tests need a UTF-8 system encoding.
      {"LC_ALL", "C.UTF-8"},
      {"LANG", "C.UTF-8"},
      {"TCL_LIBRARY", std::string(TCLT_UPSTREAM_DIR) + "/library"},
  };
  q.timeout_secs = std::max(0.01, deadline - Now());
  // Each complete record line restarts the stall clock. `line` is where the
  // current line starts, `searched` how far it has been searched for '\n'.
  double stall_at = Now() + (deadline - Now()) / 2;
  size_t line = 0, searched = 0;
  q.watch = [&](const harvest_bin::Result& p) {
    if (p.output_truncated) {
      run.stop = "the run printed more output than the suite keeps and was stopped";
      return false;
    }
    for (size_t nl; (nl = p.out.find('\n', searched)) != std::string::npos;) {
      if (IsRecordLine(p.out.data() + line, nl - line)) stall_at = Now() + (deadline - Now()) / 2;
      line = searched = nl + 1;
    }
    searched = p.out.size();
    if (Now() < stall_at) return true;
    run.stop = "the run printed no record line for half of its remaining time and was stopped";
    return false;
  };
  run.r = harvest_bin::run(q);
  if (!run.r.error.empty()) run.error = run.r.error;
  return run;
}

// ---------------------------------------------------------------------------
// The record of one test file: the results of all runs, by sub-test name.

struct SubResult {
  int passes = 0, fails = 0, skips = 0;
  bool stopped = false;  // a run stopped inside this sub-test
  std::string detail;    // the first failure block, skip reason, or stop
};

struct Record {
  std::map<std::string, SubResult> subs;
  std::vector<std::string> order;  // names in the order of their first result
  int runs = 0;
  std::string health;  // empty: the first run completed cleanly
  std::string end;     // how the last run ended
};

bool EndsWith(const std::string& s, const std::string& t) {
  return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
}

// The failure block of tcltest, from "==== <name> <description> FAILED" to
// the line "==== <name> FAILED", which is out[line, end).
std::string FailureBlock(const std::string& out, const std::string& name, size_t line,
                         size_t end) {
  size_t start = line >= 2 ? out.rfind("\n==== " + name + " ", line - 2) : std::string::npos;
  start = start == std::string::npos ? line : start + 1;
  return out.substr(start, std::min<size_t>(end - start, 4000));
}

// Sub-test names that a file makes at run time can contain the directory of
// the suite or of the run (clock.test names one after a time zone file). The
// record replaces them with fixed text, so that the names do not depend on
// where the suite is and where it runs.
using Substitutions = std::vector<std::pair<std::string, std::string>>;
const char* const kPlaceholders[] = {"<run>", "<upstream>"};

Substitutions LocationSubstitutions(const std::string& scratch) {
  Substitutions subs;
  auto add = [&](const std::string& dir, const char* text) {
    subs.emplace_back(dir, text);
    std::error_code ec;
    std::string canon = fs::canonical(dir, ec).string();
    if (!ec && canon != dir) subs.emplace_back(canon, text);
  };
  add(scratch, kPlaceholders[0]);
  add(TCLT_UPSTREAM_DIR, kPlaceholders[1]);
  // Longest first: a path can be part of another one (a symlink and its
  // target).
  std::stable_sort(subs.begin(), subs.end(),
                   [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
  return subs;
}

std::string LocationFree(std::string name, const Substitutions& subs) {
  for (const auto& [from, to] : subs)
    for (size_t p; (p = name.find(from)) != std::string::npos;) name.replace(p, from.size(), to);
  return name;
}

// Parses one run into the record. Returns the outermost sub-test that the run
// was in when it ended (empty: none). Results of names in `done` are ignored.
// A `test` inside another one prints its start line and, if it fails, its
// FAILED line, but never a PASSED line; the result of the outer one closes
// it.
std::string ParseRun(const std::string& out, const Substitutions& subs,
                     const std::set<std::string>& done, Record* rec) {
  std::vector<std::string> open;  // started, no result yet; outermost first
  auto close_open = [&](const std::string& name) {
    auto it = std::find(open.rbegin(), open.rend(), name);
    if (it == open.rend()) return false;
    open.erase(std::next(it).base(), open.end());
    return true;
  };
  size_t pos = 0;
  while (pos < out.size()) {
    size_t nl = out.find('\n', pos);
    if (nl == std::string::npos) nl = out.size();
    const std::string line = out.substr(pos, nl - pos);
    std::string raw, kind, detail;
    if (line.compare(0, 5, "---- ") == 0 && EndsWith(line, " start")) {
      raw = line.substr(5, line.size() - 11);
      kind = "T";
    } else if (line.compare(0, 5, "++++ ") == 0 && EndsWith(line, " PASSED")) {
      raw = line.substr(5, line.size() - 12);
      kind = "P";
    } else if (line.compare(0, 5, "++++ ") == 0 && line.find(" SKIPPED: ") != std::string::npos) {
      size_t k = line.find(" SKIPPED: ");
      raw = line.substr(5, k - 5);
      kind = "S";
      detail = "SKIPPED: " + line.substr(k + 10);
    } else if (line.compare(0, 5, "==== ") == 0 && EndsWith(line, " FAILED")) {
      raw = line.substr(5, line.size() - 12);
      kind = "F";
      detail = FailureBlock(out, raw, pos, nl);
    }
    const std::string name = kind.empty() ? "" : LocationFree(raw, subs);
    if (kind == "T") {
      open.push_back(name);
      kind.clear();
    } else if ((kind == "P" || kind == "F") && !close_open(name)) {
      kind.clear();
    }
    pos = nl + 1;
    if (kind.empty() || done.count(name)) continue;
    auto [it, fresh] = rec->subs.try_emplace(name);
    if (fresh) rec->order.push_back(name);
    SubResult& s = it->second;
    if (kind == "P") s.passes++;
    if (kind == "F") s.fails++;
    if (kind == "S") s.skips++;
    if (s.detail.empty()) s.detail = detail;
  }
  if (open.empty() || done.count(open.front())) return "";
  return open.front();
}

// The summary line "<file>: Total ..." of tcltest. A file that sources
// another one prints the name of the other one.
bool HasSummary(const std::string& out) {
  for (size_t p = 0; (p = out.find(".test:\tTotal\t", p)) != std::string::npos; p++) {
    size_t bol = out.rfind('\n', p);
    bol = bol == std::string::npos ? 0 : bol + 1;
    if (out.find_first_of(" \t", bol) > p) return true;
  }
  return false;
}

// One element of the -skip list: tcltest matches each element with
// [string match], so glob characters are escaped with a backslash, and the
// result is written as a Tcl list element with backslash escapes.
std::string SkipElement(const std::string& name) {
  std::string pattern, e;
  for (char c : name) {
    if (strchr("*?[]\\", c)) pattern += '\\';
    pattern += c;
  }
  // A placeholder stands for a directory that differs between runs.
  for (const char* ph : kPlaceholders)
    for (size_t p; (p = pattern.find(ph)) != std::string::npos;)
      pattern.replace(p, strlen(ph), "*");
  for (unsigned char c : pattern) {
    if (c == ' ' || c == '{' || c == '}' || c == '"' || c == '\\' || c == ';' || c == '$') {
      e += '\\';
      e += (char)c;
    } else if (c < 0x20 || c == 0x7f) {
      char x[8];
      snprintf(x, sizeof x, "\\x%02x", c);
      e += x;
    } else {
      e += (char)c;
    }
  }
  return e;
}

// A Linux argument string is at most 128 KiB.
const size_t kMaxSkipBytes = 100000;

std::string SkipArg(const std::vector<std::string>& first, const std::set<std::string>& rest) {
  std::string arg;
  auto add = [&](const std::string& n) {
    std::string e = SkipElement(n) + " ";
    if (arg.size() + e.size() <= kMaxSkipBytes) arg += e;
  };
  for (const auto& n : first) add(n);
  for (const auto& n : rest) add(n);
  return arg;
}

void WriteRecord(const std::string& file, const Record& rec) {
  const char* dir = std::getenv("TCLT_RECORD_DIR");
  if (!dir || !*dir) return;
  std::ofstream o(std::string(dir) + "/" + file + ".rec");
  o << "#health\t" << (rec.health.empty() ? "ok" : rec.health) << "\n";
  for (const auto& n : rec.order) {
    const SubResult& s = rec.subs.at(n);
    std::string reason = s.skips ? s.detail.substr(0, s.detail.find('\n')) : "";
    o << s.passes << '\t' << s.fails << '\t' << s.skips << '\t' << s.stopped << '\t' << n << '\t'
      << reason << '\n';
  }
}

const Record& GetRecord(const std::string& file) {
  static std::map<std::string, Record> memo;
  auto it = memo.find(file);
  if (it != memo.end()) return it->second;
  Record rec;
  // The first file of the process counts from the start of the process.
  const double deadline = (memo.empty() ? kProcessStart : Now()) + FileSeconds();
  std::set<std::string> done;
  std::vector<std::string> stopped;
  for (;;) {
    std::vector<std::string> extra;
    if (!done.empty() || !stopped.empty()) extra = {"-skip", SkipArg(stopped, done)};
    Run run = RunFile(file, extra, deadline);
    rec.runs++;
    if (!run.error.empty()) {
      rec.end = run.error;
      if (rec.health.empty()) rec.health = run.error;
      break;
    }
    const std::string& out = run.r.out;
    const std::string in = ParseRun(out, LocationSubstitutions(run.dir), done, &rec);
    const bool summary = HasSummary(out);
    rec.end = run.Describe() + (summary ? "" : ", before the summary line");
    if (rec.health.empty()) {
      const std::string all = out + run.r.err;
      if (!run.r.exited(0) || !summary)
        rec.health = rec.end;
      else if (all.find("Test file error") != std::string::npos)
        rec.health = "tcltest reports a test file error:\n" +
                     all.substr(all.find("Test file error"), 2000);
    }
    if ((summary && !run.Stopped()) || in.empty() || run.r.timed_out || Now() > deadline - 1)
      break;
    // Resume after the sub-test that the run stopped in.
    SubResult& s = rec.subs[in];
    if (std::find(rec.order.begin(), rec.order.end(), in) == rec.order.end())
      rec.order.push_back(in);
    s.stopped = true;
    s.detail = "the run stopped in this sub-test: " + run.Describe();
    stopped.push_back(in);
    for (const auto& n : rec.order) done.insert(n);
  }
  WriteRecord(file, rec);
  return memo.emplace(file, std::move(rec)).first->second;
}

std::string LastRunNote(const Record& rec) {
  return "\n(" + std::to_string(rec.runs) + " run(s) of the file; the last one ended: " + rec.end +
         ")";
}

// ---------------------------------------------------------------------------
// Verdicts

bool Passed(const SubResult& s) { return s.passes > 0 && s.fails == 0 && !s.stopped; }

uint64_t Fnv1a(const std::vector<std::string>& names) {
  uint64_t h = 14695981039346656037ull;
  for (const auto& n : names) {
    for (unsigned char c : n) h = (h ^ c) * 1099511628211ull;
    h = (h ^ '\n') * 1099511628211ull;
  }
  return h;
}

void CheckWholeFile(const FileEntry& fe, const Record& rec) {
  std::vector<std::string> passed, bad;
  for (const auto& n : rec.order) {
    if (fe.ignored.count(n)) continue;
    const SubResult& s = rec.subs.at(n);
    if (Passed(s))
      passed.push_back(n);
    else
      bad.push_back(n + ": " + s.detail);
  }
  std::sort(passed.begin(), passed.end());
  char hex[17];
  snprintf(hex, sizeof hex, "%016llx", (unsigned long long)Fnv1a(passed));
  if ((long)passed.size() == fe.count && fe.digest == hex) return;
  std::ostringstream m;
  m << passed.size() << " sub-tests passed; the C build passes " << fe.count
    << (passed.size() == (size_t)fe.count ? " (same count, different names)" : "") << ".";
  for (size_t i = 0; i < bad.size() && i < 10; i++) m << "\n--- " << bad[i].substr(0, 1500);
  if (bad.size() > 10) m << "\n... and " << bad.size() - 10 << " more";
  ADD_FAILURE() << m.str() << LastRunNote(rec);
}

class TclFile : public ::testing::TestWithParam<FileEntry> {};

TEST_P(TclFile, Run) {
  const FileEntry& fe = GetParam();
  const Record& rec = GetRecord(fe.file);
  EXPECT_TRUE(rec.health.empty()) << fe.file << ": " << rec.health;
  if (fe.whole) CheckWholeFile(fe, rec);
}

class TclSubTest : public ::testing::TestWithParam<SubEntry> {};

TEST_P(TclSubTest, Passes) {
  const SubEntry& se = GetParam();
  const Record& rec = GetRecord(se.file);
  auto it = rec.subs.find(se.name);
  if (it == rec.subs.end()) {
    ADD_FAILURE() << se.file << ": " << se.name << " is not reported" << LastRunNote(rec);
    return;
  }
  if (Passed(it->second)) return;
  ADD_FAILURE() << se.file << ": " << se.name << "\n" << it->second.detail << LastRunNote(rec);
}

// A list can have no sub-tests (record runs over bare file lines).
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(TclSubTest);
INSTANTIATE_TEST_SUITE_P(Upstream, TclFile, ::testing::ValuesIn(GetList().files),
                         [](const auto& i) { return i.param.id; });
INSTANTIATE_TEST_SUITE_P(Upstream, TclSubTest, ::testing::ValuesIn(GetList().subs),
                         [](const auto& i) { return i.param.id; });

}  // namespace

// The list of scored sub-tests is made as a non-root user. Root runs sub-tests
// that the list does not have and skips others that it has, so the suite does
// not run (or list its tests) as root.
int main(int argc, char** argv) {
  if (geteuid() == 0) {
    fprintf(stderr, "harvest_gtest: run the tcl suite as a non-root user: the list of "
                    "scored sub-tests is for a non-root user\n");
    return 1;
  }
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

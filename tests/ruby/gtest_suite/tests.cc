// Runs three upstream Ruby test suites against the ruby executable and
// scores each upstream test on its own.
//
//   RubySpec (upstream/spec/ruby/core and language, run by MSpec): one case
//       per example (`it`).
//   Test::Unit (upstream/test/ruby): one case per test method.
//   bootstraptest (upstream/bootstraptest): one case per assertion.
//
// RubySpec and Test::Unit run inside the interpreter under test. A file runs
// in one process, with a probe (glue/mspec_probe.rb, glue/testunit_probe.rb)
// that writes a start record and an end record for each item to a record
// file. The cases of the file read the record, which is kept in memory.
//   - Only the items of the list run (the probe gets them as a selection).
//   - An item passes when the record has exactly one start record, then
//     exactly one end record with the pass flag. An item that fails, is
//     skipped, has no record, or has more than one, fails. The verdict does
//     not use the summary or the exit status of the test framework.
//   - When the process stops inside an item (a signal, an exit, more output
//     than harvest_bin.h keeps, or no record for half of the time that is
//     left), that item fails, and the file runs again with the items that
//     have no end record yet. When a process stops outside of an item, the
//     file also runs again. This repeats until the file completes, the time
//     of the file runs out, or two processes in a row write no start record.
//
// bootstraptest does not use the interpreter under test as its driver:
// bootstrap.txt holds the program, the expected result and the exit status
// of each assertion, and this file does what upstream bootstraptest/runner.rb
// does with them.
//
// Cases (tests.txt and bootstrap.txt list them; the lists come from the C
// build):
//   Upstream/RubySpecFile.Run/<dir>__<file>      the first process of the
//   Upstream/RubyTestFile.Run/<dir>__<file>      file loads the test
//       framework, starts an item, and comes to its end, and no exception is
//       raised outside of an example. The exit status is not used: it tells
//       if a test failed, which the cases of the tests show.
//   Upstream/RubySpec.Passes/<dir>__<file>__<description>
//   Upstream/RubyTest.Passes/<dir>__<file>__<Class_method>
//   Upstream/RubyBootstrap.Passes/<file>__L<line>
//
// RUBYT_LIST=<file> replaces tests.txt and RUBYT_BOOTSTRAP=<file> replaces
// bootstrap.txt. RUBYT_RECORD_DIR=<dir> writes the results of each file to
// <dir>; a file that the list gives without items then runs all of its
// items. ../tools/baseline.py makes the lists and manifest.json from such
// results.
#include <gtest/gtest.h>

#include <fcntl.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "harvest_bin.h"

namespace fs = std::filesystem;

namespace {

// A file gets its C time times the manifest's default_factor, and at least
// this many seconds. A bootstraptest assertion gets the same.
const double kMinSeconds = 10;
// The file stops after this many processes in a row without a start record.
const int kMaxIdleRuns = 2;

// ---------------------------------------------------------------------------
// Text helpers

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

int HexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// The lists write bytes outside of printable ASCII, the backslash and the tab
// as \\, \n, \t, \r and \xNN.
std::string Unescape(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] != '\\' || i + 1 == s.size()) {
      o += s[i];
      continue;
    }
    char c = s[++i];
    if (c == 'n') o += '\n';
    else if (c == 't') o += '\t';
    else if (c == 'r') o += '\r';
    else if (c == 'x' && i + 2 < s.size() && HexValue(s[i + 1]) >= 0 && HexValue(s[i + 2]) >= 0) {
      o += (char)(HexValue(s[i + 1]) * 16 + HexValue(s[i + 2]));
      i += 2;
    } else o += c;
  }
  return o;
}

std::string Hex(const std::string& s) {
  static const char* d = "0123456789abcdef";
  std::string o;
  for (unsigned char c : s) {
    o += d[c >> 4];
    o += d[c & 15];
  }
  return o;
}

std::string Unhex(const std::string& s) {
  std::string o;
  for (size_t i = 0; i + 1 < s.size(); i += 2) {
    int a = HexValue(s[i]), b = HexValue(s[i + 1]);
    if (a < 0 || b < 0) break;
    o += (char)(a * 16 + b);
  }
  return o;
}

std::string Ident(const std::string& s) {
  std::string n = s;
  for (char& c : n)
    if (!isalnum((unsigned char)c)) c = '_';
  return n;
}

std::string Tail(const std::string& s, size_t n) {
  return s.size() <= n ? s : "..." + s.substr(s.size() - n);
}

// ---------------------------------------------------------------------------
// The lists.
//
// tests.txt, fields separated by a tab:
//   S <file> <seconds>             a RubySpec file under upstream/spec/ruby
//   S <file> <n> <description>     a scored example of that file: the n-th
//                                  example of the file with this description
//   T <file> <seconds>             a Test::Unit file under upstream/test
//   T <file> <Class#method>        a scored test method of that file
// <seconds> is the time of the file on the C build.
//
// bootstrap.txt, one scored assertion per line:
//   file line kind option flags timeout signals status seconds expected source
// (tools/bootstrap_dump.rb describes the fields; status is the exit status
// of the program on the C build, or "s<n>" for the signal n.)

struct FileEntry {
  char kind = 'S';  // 'S' RubySpec, 'T' Test::Unit
  std::string file, id;
  double c_secs = 0;
  std::vector<std::string> items;  // record ids of the scored items
};

struct ItemEntry {
  size_t file_index = 0;
  std::string key;   // the id in the record: "<n> <hex>" or "<hex>"
  std::string text;  // for messages
  std::string id;
};

struct BootEntry {
  std::string file, kind, option, flags, signals, status, expected, source, id;
  int line = 0;
  double timeout = 0, c_secs = 0;
};

void PrintTo(const FileEntry& e, std::ostream* os) { *os << e.file; }
void PrintTo(const ItemEntry& e, std::ostream* os) { *os << e.text; }
void PrintTo(const BootEntry& e, std::ostream* os) { *os << e.file << ":" << e.line; }

struct List {
  std::vector<FileEntry> spec_files, test_files;
  std::vector<ItemEntry> spec_items, test_items;
  std::vector<BootEntry> boot;
  std::vector<FileEntry> files;  // all files; ItemEntry::file_index points here
};

std::string StripSuffix(const std::string& s, const std::string& suffix) {
  if (s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0)
    return s.substr(0, s.size() - suffix.size());
  return s;
}

// "core/array/fill_spec.rb" -> "core_array__fill": the directory, two
// underscores, the file name. A manifest filter "<dir>__*" then selects the
// files of one directory and no file of a directory with a longer name.
std::string FileId(const std::string& file) {
  size_t slash = file.rfind('/');
  std::string dir = slash == std::string::npos ? "" : file.substr(0, slash);
  std::string base = slash == std::string::npos ? file : file.substr(slash + 1);
  base = StripSuffix(StripSuffix(base, ".rb"), "_spec");
  return Ident(dir) + "__" + Ident(base);
}

const List& GetList() {
  static const List list = [] {
    List l;
    std::map<std::string, size_t> index;
    // Names are unique in each gtest suite. Names that differ only in
    // punctuation get a number.
    std::map<char, std::set<std::string>> ids;
    auto unique = [&](char suite, std::string id) {
      std::string base = id;
      for (int n = 2; !ids[suite].insert(id).second; n++) id = base + "_" + std::to_string(n);
      return id;
    };
    const char* over = std::getenv("RUBYT_LIST");
    std::ifstream in(over && *over ? over : RUBYT_LIST_PATH);
    for (std::string line; std::getline(in, line);) {
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> f = SplitTabs(line);
      if (f.size() < 3 || f[0].size() != 1 || (f[0][0] != 'S' && f[0][0] != 'T')) continue;
      const std::string name = f[0] + f[1];
      auto it = index.find(name);
      if (it == index.end()) {
        FileEntry e;
        e.kind = f[0][0];
        e.file = f[1];
        e.id = unique(e.kind, FileId(f[1]));
        it = index.emplace(name, l.files.size()).first;
        l.files.push_back(e);
      }
      FileEntry& fe = l.files[it->second];
      ItemEntry ie;
      ie.file_index = it->second;
      if (fe.kind == 'S' && f.size() == 4) {
        const std::string desc = Unescape(f[3]);
        ie.key = f[2] + " " + Hex(desc);
        ie.text = fe.file + ": " + desc;
        ie.id = unique('s', fe.id + "__" + Ident(desc));
      } else if (fe.kind == 'T' && f.size() == 3 && f[2].find('#') != std::string::npos) {
        ie.key = Hex(f[2]);
        ie.text = fe.file + ": " + f[2];
        ie.id = unique('t', fe.id + "__" + Ident(f[2]));
      } else {
        fe.c_secs = std::atof(f[2].c_str());
        continue;
      }
      fe.items.push_back(ie.key);
      (fe.kind == 'S' ? l.spec_items : l.test_items).push_back(ie);
    }
    for (const auto& fe : l.files) (fe.kind == 'S' ? l.spec_files : l.test_files).push_back(fe);

    const char* bover = std::getenv("RUBYT_BOOTSTRAP");
    std::ifstream bin(bover && *bover ? bover : RUBYT_BOOTSTRAP_PATH);
    for (std::string line; std::getline(bin, line);) {
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> f = SplitTabs(line);
      if (f.size() != 11) continue;
      BootEntry b;
      b.file = f[0];
      b.line = std::atoi(f[1].c_str());
      b.kind = f[2];
      b.option = Unescape(f[3]);
      b.flags = f[4];
      b.timeout = std::atof(f[5].c_str());
      b.signals = f[6];
      b.status = f[7];
      b.c_secs = std::atof(f[8].c_str());
      b.expected = Unescape(f[9]);
      b.source = Unescape(f[10]);
      b.id = unique('b', Ident(StripSuffix(b.file, ".rb")) + "__L" + f[1]);
      l.boot.push_back(b);
    }
    return l;
  }();
  return list;
}

// ---------------------------------------------------------------------------
// Time

double Now() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

const double kProcessStart = Now();

// The end of the time of this process: the invocation's granted time less
// one second under the runner, else none.
double ProcessDeadline() {
  const char* soft = std::getenv("HARVEST_TEST_SOFT_TIMEOUT_SECS");
  if (!soft || !*soft) return 1e18;
  double s = std::atof(soft) - 1;
  return kProcessStart + (s > 1 ? s : 1);
}

double Limit(double c_secs) { return std::max(c_secs * RUBYT_TIME_FACTOR, kMinSeconds); }

// ---------------------------------------------------------------------------
// The installation that the interpreter under test runs in, one per process:
//   <root>/bin/<name>                 the executable under test
//   <root>/lib/ruby/3.2.0/            links to the entries of upstream/lib
//   <root>/lib/ruby/3.2.0/<arch>/rbconfig.rb
// The interpreter finds its script library from the place of its executable
// (the C build is configured with --enable-load-relative), and rbconfig.rb
// derives the installation directory from its own path, so RbConfig.ruby is
// <root>/bin/<name>. PATH starts with <root>/bin, and RUBY and RUBY_EXE
// (which the upstream test helpers read) name the same file: a test that
// starts ruby again starts the executable under test.

std::string ScratchBase() {
  const char* b = std::getenv("HARVEST_TEST_TMPDIR");
  if (!b || !*b) b = std::getenv("TMPDIR");
  if (!b || !*b) b = "/tmp";
  return b;
}

void RemoveTree(const std::string& d) {
  std::error_code ec;
  // Tests can leave directories without write permission behind.
  for (auto it = fs::recursive_directory_iterator(d, ec); !ec && it != fs::end(it);
       it.increment(ec))
    if (it->is_directory(ec) && !it->is_symlink(ec))
      fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
  fs::remove_all(d, ec);
}

std::string MakeTemp(const std::string& base, const char* tag) {
  std::string tmpl = base + "/" + tag + "-XXXXXX";
  std::vector<char> b(tmpl.begin(), tmpl.end());
  b.push_back('\0');
  return mkdtemp(b.data()) ? std::string(b.data()) : std::string();
}

struct Install {
  std::string root, exe, error;
  ~Install() {
    if (!root.empty()) RemoveTree(root);
  }
};

const Install& GetInstall() {
  static const Install install = [] {
    Install in;
    in.root = MakeTemp(ScratchBase(), "rubyt");
    if (in.root.empty()) {
      in.error = "cannot create a scratch directory in " + ScratchBase();
      return in;
    }
    std::error_code ec;
    const std::string libdir = in.root + "/lib/ruby/" RUBYT_LIB_VERSION;
    fs::create_directories(in.root + "/bin", ec);
    fs::create_directories(libdir + "/" RUBYT_ARCH, ec);
    for (const auto& e : fs::directory_iterator(std::string(RUBYT_UPSTREAM_DIR) + "/lib", ec))
      fs::create_symlink(e.path(), libdir + "/" + e.path().filename().string(), ec);
    fs::create_symlink(std::string(RUBYT_UPSTREAM_DIR) + "/arch/" RUBYT_ARCH "/rbconfig.rb",
                       libdir + "/" RUBYT_ARCH "/rbconfig.rb", ec);
    if (ec) {
      in.error = "cannot make the library directory " + libdir + ": " + ec.message();
      return in;
    }
    in.exe = in.root + "/bin/" + HARVEST_BIN_NAME;
    if (link(HARVEST_BIN_PATH, in.exe.c_str()) != 0) {
      fs::copy_file(HARVEST_BIN_PATH, in.exe, ec);
      if (ec) {
        in.error = std::string("cannot copy the executable under test ") + HARVEST_BIN_PATH +
                   ": " + ec.message();
        return in;
      }
      fs::permissions(in.exe, fs::perms::owner_all, fs::perm_options::add, ec);
    }
    return in;
  }();
  return install;
}

// The fixed environment of every run of the interpreter under test.
std::map<std::string, std::string> Environment(const Install& in, const std::string& dir) {
  return {
      {"PATH", in.root + "/bin:/usr/local/bin:/usr/bin:/bin"},
      {"HOME", dir + "/home"},
      {"TMPDIR", dir + "/tmp"},
      // The upstream tests expect UTF-8 as the encoding of the locale.
      {"LC_ALL", "C.UTF-8"},
      {"LANG", "C.UTF-8"},
      // RubyGems reads the home directory and directories of the host.
      {"RUBYOPT", "--disable-gems"},
      {"RUBY", in.exe},
      {"RUBY_EXE", in.exe},
  };
}

// ---------------------------------------------------------------------------
// One run of a RubySpec or Test::Unit file.

struct Run {
  harvest_bin::Result r;
  std::string error;   // the suite could not run the file
  std::string stop;    // why the suite stopped the run
  std::string record;  // the content of the record file
  std::string token;
  std::string Describe() const {
    if (!error.empty()) return error;
    if (r.timed_out) return "the run used all of its time and was stopped";
    if (r.stopped) return stop;
    return r.describe();
  }
  bool Stopped() const { return r.timed_out || r.stopped || r.term_signal; }
};

std::string RandomToken() {
  unsigned char b[8] = {0};
  std::ifstream u("/dev/urandom", std::ios::binary);
  u.read((char*)b, sizeof b);
  return "R" + Hex(std::string((char*)b, sizeof b));
}

// Appends what the record file has after `have` bytes. Returns the number of
// complete lines that were added.
int ReadRecord(int fd, std::string* record) {
  int lines = 0;
  char buf[65536];
  for (;;) {
    ssize_t n = pread(fd, buf, sizeof buf, (off_t)record->size());
    if (n <= 0) break;
    lines += (int)std::count(buf, buf + n, '\n');
    record->append(buf, (size_t)n);
  }
  return lines;
}

Run RunFile(const FileEntry& fe, const std::vector<std::string>* select, double deadline) {
  Run run;
  const Install& in = GetInstall();
  if (!in.error.empty()) {
    run.error = in.error;
    return run;
  }
  const std::string dir = MakeTemp(in.root, "run");
  if (dir.empty()) {
    run.error = "cannot create a scratch directory";
    return run;
  }
  struct Cleanup {
    std::string d;
    ~Cleanup() { RemoveTree(d); }
  } cleanup{dir};
  std::error_code ec;
  for (const char* d : {"work", "home", "tmp"}) fs::create_directories(dir + "/" + d, ec);

  run.token = RandomToken();
  const std::string record_path = dir + "/record";
  int record_fd = open(record_path.c_str(), O_RDONLY | O_CREAT | O_CLOEXEC, 0600);
  if (record_fd < 0) {
    run.error = "cannot create the record file";
    return run;
  }

  harvest_bin::Request q;
  q.exe = in.exe;
  q.cwd = dir + "/work";
  q.args = {std::string(RUBYT_GLUE_DIR) + (fe.kind == 'S' ? "/mspec_probe.rb" : "/testunit_probe.rb"),
            RUBYT_UPSTREAM_DIR, fe.file};
  q.env = Environment(in, dir);
  q.env["HARVEST_RECORD"] = record_path;
  q.env["HARVEST_TOKEN"] = run.token;
  if (select) {
    std::ofstream s(dir + "/select");
    for (const auto& k : *select) s << k << "\n";
    q.env["HARVEST_SELECT"] = dir + "/select";
  }
  q.timeout_secs = std::max(0.01, deadline - Now());
  // Each new record line starts the stall clock again.
  double stall_at = Now() + (deadline - Now()) / 2;
  q.watch = [&](const harvest_bin::Result& p) {
    if (p.output_truncated) {
      run.stop = "the run printed more output than the suite keeps and was stopped";
      return false;
    }
    if (ReadRecord(record_fd, &run.record) > 0) stall_at = Now() + (deadline - Now()) / 2;
    if (Now() < stall_at) return true;
    run.stop = "the run wrote no record for half of its remaining time and was stopped";
    return false;
  };
  run.r = harvest_bin::run(q);
  ReadRecord(record_fd, &run.record);
  close(record_fd);
  if (!run.r.error.empty()) run.error = run.r.error;
  return run;
}

// ---------------------------------------------------------------------------
// The record of one file: the results of all runs, by item.

struct ItemResult {
  int starts = 0, passes = 0, fails = 0;
  bool stopped = false;  // a run stopped inside this item
  bool misplaced = false;  // an end record without its start record
  std::string detail;
};

struct Record {
  std::map<std::string, ItemResult> items;
  std::vector<std::string> order;  // keys in the order of their first record
  int runs = 0;
  double secs = 0;     // the time of all runs
  std::string health;  // empty: the first run completed cleanly
  std::string end;     // how the last run ended
  std::string output;  // the end of the output of the runs
};

struct Parsed {
  bool loaded = false, finished = false;
  int outside = 0;   // exceptions outside of an item
  int starts = 0;    // start records
  std::string open;  // the item that the run was in when it ended
};

// Parses one run into the record. Lines without the token of the run are not
// records.
Parsed ParseRun(const Run& run, Record* rec) {
  Parsed p;
  const std::string& text = run.record;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t nl = text.find('\n', pos);
    if (nl == std::string::npos) break;  // an incomplete line is not a record
    std::string line = text.substr(pos, nl - pos);
    pos = nl + 1;
    if (line.compare(0, run.token.size() + 1, run.token + " ") != 0) continue;
    line.erase(0, run.token.size() + 1);
    if (line == "L") {
      p.loaded = true;
    } else if (line == "Z") {
      p.finished = true;
    } else if (line == "X") {
      p.outside++;
    } else if (line.compare(0, 2, "B ") == 0) {
      const std::string key = line.substr(2);
      auto [it, fresh] = rec->items.try_emplace(key);
      if (fresh) rec->order.push_back(key);
      it->second.starts++;
      p.starts++;
      p.open = key;
    } else if (line.compare(0, 2, "E ") == 0 && line.size() > 4) {
      const std::string key = line.substr(2, line.size() - 4);
      const char flag = line.back();
      auto [it, fresh] = rec->items.try_emplace(key);
      if (fresh) rec->order.push_back(key);
      if (p.open != key) it->second.misplaced = true;
      if (flag == 'P') it->second.passes++;
      else it->second.fails++;
      p.open.clear();
    }
  }
  return p;
}

bool Passed(const ItemResult& s) {
  return s.starts == 1 && s.passes == 1 && s.fails == 0 && !s.stopped && !s.misplaced;
}

void WriteResults(const FileEntry& fe, const Record& rec) {
  const char* dir = std::getenv("RUBYT_RECORD_DIR");
  if (!dir || !*dir) return;
  std::ofstream o(std::string(dir) + "/" + fe.kind + "__" + fe.id + ".rec");
  o << "#file\t" << fe.kind << "\t" << fe.file << "\n";
  o << "#health\t" << (rec.health.empty() ? "ok" : rec.health.substr(0, rec.health.find('\n')))
    << "\n";
  o << "#secs\t" << rec.secs << "\n";
  o << "#runs\t" << rec.runs << "\n";
  for (const auto& k : rec.order) {
    const ItemResult& s = rec.items.at(k);
    o << (Passed(s) ? "P" : "F") << '\t' << s.starts << '\t' << s.passes << '\t' << s.fails << '\t'
      << s.stopped << '\t' << k << '\n';
  }
}

const Record& GetRecord(const FileEntry& fe) {
  static std::map<std::string, Record> memo;
  const std::string name = std::string(1, fe.kind) + fe.file;
  auto it = memo.find(name);
  if (it != memo.end()) return it->second;
  Record rec;
  const double deadline = std::min(Now() + Limit(fe.c_secs), ProcessDeadline());
  // A file without items in the list runs all of its items (record runs).
  const bool all = fe.items.empty() && std::getenv("RUBYT_RECORD_DIR");
  std::vector<std::string> select = fe.items;
  int idle = 0;
  for (;;) {
    Run run = RunFile(fe, all && rec.runs == 0 ? nullptr : &select, deadline);
    rec.runs++;
    rec.secs += run.r.secs;
    if (!run.error.empty()) {
      rec.end = run.error;
      if (rec.health.empty()) rec.health = run.error;
      break;
    }
    const Parsed p = ParseRun(run, &rec);
    const bool complete = p.finished && !run.Stopped() && run.r.error.empty();
    rec.end = run.Describe();
    if (!p.loaded) rec.end += ", before the test framework was loaded";
    else if (!p.finished) rec.end += ", before the end of the file";
    rec.output = "--- stdout (end)\n" + Tail(run.r.out, 3000) + "\n--- stderr (end)\n" +
                 Tail(run.r.err, 3000);
    if (rec.runs == 1) {
      if (!complete || !p.loaded)
        rec.health = rec.end;
      else if (p.outside)
        rec.health = "an exception outside of an example (in a hook or while the file loaded)";
      else if (!p.starts && !select.empty())
        rec.health = "the run started no item";
    }
    if (complete || run.r.timed_out || Now() > deadline - 0.5) break;
    // The run stopped. The item that it was in fails. Run the items that
    // have no end record yet.
    if (!p.open.empty()) {
      ItemResult& s = rec.items[p.open];
      s.stopped = true;
      s.detail = "the run stopped in this item: " + run.Describe();
    }
    idle = p.starts ? 0 : idle + 1;
    if (idle >= kMaxIdleRuns) {
      rec.end += " (" + std::to_string(idle) + " runs in a row started no item)";
      break;
    }
    if (all) {
      // A record run has no list to continue from.
      break;
    }
    std::vector<std::string> rest;
    for (const auto& k : fe.items)
      if (!rec.items.count(k)) rest.push_back(k);
    if (rest.empty()) break;
    select = rest;
  }
  WriteResults(fe, rec);
  return memo.emplace(name, std::move(rec)).first->second;
}

std::string RunNote(const Record& rec) {
  return "\n(" + std::to_string(rec.runs) + " run(s) of the file; the last one ended: " + rec.end +
         ")\n" + rec.output;
}

// ---------------------------------------------------------------------------
// RubySpec and Test::Unit cases

void CheckFile(const FileEntry& fe) {
  const Record& rec = GetRecord(fe);
  EXPECT_TRUE(rec.health.empty()) << fe.file << ": " << rec.health << RunNote(rec);
}

void CheckItem(const ItemEntry& ie) {
  const FileEntry& fe = GetList().files[ie.file_index];
  const Record& rec = GetRecord(fe);
  auto it = rec.items.find(ie.key);
  if (it == rec.items.end()) {
    ADD_FAILURE() << ie.text << "\nhas no record" << RunNote(rec);
    return;
  }
  const ItemResult& s = it->second;
  if (Passed(s)) return;
  ADD_FAILURE() << ie.text << "\n"
                << (!s.detail.empty() ? s.detail
                    : s.fails ? "failed"
                    : s.starts > 1 || s.passes > 1 ? "has more than one record"
                    : "has no end record")
                << RunNote(rec);
}

class RubySpecFile : public ::testing::TestWithParam<FileEntry> {};
class RubyTestFile : public ::testing::TestWithParam<FileEntry> {};
class RubySpec : public ::testing::TestWithParam<ItemEntry> {};
class RubyTest : public ::testing::TestWithParam<ItemEntry> {};

TEST_P(RubySpecFile, Run) { CheckFile(GetParam()); }
TEST_P(RubyTestFile, Run) { CheckFile(GetParam()); }
TEST_P(RubySpec, Passes) { CheckItem(GetParam()); }
TEST_P(RubyTest, Passes) { CheckItem(GetParam()); }

// ---------------------------------------------------------------------------
// bootstraptest: what upstream bootstraptest/runner.rb does for one
// assertion. The program is `print(begin; <source>; end)`. It runs as
// `ruby -W0 [option] <file>` in a new directory.
//   equal      stdout is the expected text
//   match      stdout matches the pattern (not_match: does not match)
//   syntax     stdout of `ruby -c` contains "Syntax OK"
//   exit       no signal ends the program, except a signal of the list
//   finish     the program ends in its time
// Added to upstream: the exit status must be the one of the C build, and
// every kind has a time limit.

// The patterns of the upstream assertions use only syntax that ECMAScript
// has, except the anchors \A and \z, and the escape \' .
bool PatternMatches(const std::string& pattern, const std::string& flags, const std::string& text,
                    std::string* error) {
  std::string p;
  bool anchors = false;
  for (size_t i = 0; i < pattern.size(); i++) {
    if (pattern[i] == '\\' && i + 1 < pattern.size()) {
      char c = pattern[++i];
      if (c == 'A') p += '^', anchors = true;
      else if (c == 'z') p += '$', anchors = true;
      else if (c == '\'' || c == '`') p += c;
      else p += '\\', p += c;
    } else {
      p += pattern[i];
    }
  }
  auto opts = std::regex::ECMAScript;
  if (flags.find('i') != std::string::npos) opts |= std::regex::icase;
  // In Ruby, ^ and $ match at each line.
  if (!anchors) opts |= std::regex::multiline;
  try {
    return std::regex_search(text, std::regex(p, opts));
  } catch (const std::regex_error& e) {
    *error = std::string("the suite cannot use the pattern: ") + e.what();
    return false;
  }
}

std::vector<std::string> SplitWords(const std::string& s) {
  std::vector<std::string> v;
  std::istringstream in(s);
  for (std::string w; in >> w;) v.push_back(w);
  return v;
}

std::string StatusText(const harvest_bin::Result& r) {
  if (r.term_signal) return "s" + std::to_string(r.term_signal);
  return std::to_string(r.exit_code);
}

const char* SignalName(int sig) {
  switch (sig) {
    case SIGINT: return "INT";
    case SIGTERM: return "TERM";
    case SIGKILL: return "KILL";
    case SIGHUP: return "HUP";
    case SIGABRT: return "ABRT";
    case SIGSEGV: return "SEGV";
    case SIGBUS: return "BUS";
    case SIGPIPE: return "PIPE";
    case SIGALRM: return "ALRM";
    case SIGUSR1: return "USR1";
    case SIGUSR2: return "USR2";
    case SIGQUIT: return "QUIT";
    case SIGILL: return "ILL";
    case SIGFPE: return "FPE";
    default: return "";
  }
}

class RubyBootstrap : public ::testing::TestWithParam<BootEntry> {};

TEST_P(RubyBootstrap, Passes) {
  const BootEntry& b = GetParam();
  const Install& in = GetInstall();
  ASSERT_TRUE(in.error.empty()) << in.error;
  const double left = ProcessDeadline() - Now();
  ASSERT_GT(left, 0.5) << "no time is left in this process for the assertion";
  const std::string dir = MakeTemp(in.root, "boot");
  ASSERT_FALSE(dir.empty()) << "cannot create a scratch directory";
  struct Cleanup {
    std::string d;
    ~Cleanup() { RemoveTree(d); }
  } cleanup{dir};
  std::error_code ec;
  for (const char* d : {"work", "home", "tmp"}) fs::create_directories(dir + "/" + d, ec);
  const std::string name =
      "bootstraptest." + b.file + "_" + std::to_string(b.line) + ".rb";
  {
    std::ofstream f(dir + "/work/" + name, std::ios::binary);
    if (b.flags.find('f') != std::string::npos) f << "#frozen_string_literal:true\n";
    f << "print(begin; " << b.source << "; end)\n";
  }
  harvest_bin::Request q;
  q.exe = in.exe;
  q.cwd = dir + "/work";
  q.args = {"-W0"};
  for (const auto& w : SplitWords(b.option)) q.args.push_back(w);
  q.args.push_back(name);
  q.env = Environment(in, dir);
  q.timeout_secs = std::min(Limit(b.c_secs), left);
  const harvest_bin::Result r = harvest_bin::run(q);

  std::ostringstream what;
  what << b.file << ":" << b.line << " (" << b.kind << ")\n" << b.source << "\n--- "
       << r.describe() << " in " << r.secs << " s\n--- stdout\n" << Tail(r.out, 3000)
       << "\n--- stderr\n" << Tail(r.err, 3000);
  ASSERT_TRUE(r.error.empty()) << what.str();
  ASSERT_FALSE(r.timed_out) << what.str();

  std::string error;
  if (b.kind == "equal") {
    EXPECT_EQ(r.out, b.expected) << what.str();
  } else if (b.kind == "match") {
    EXPECT_TRUE(PatternMatches(b.expected, b.flags, r.out, &error))
        << "pattern: " << b.expected << "\n" << error << what.str();
  } else if (b.kind == "not_match") {
    EXPECT_FALSE(PatternMatches(b.expected, b.flags, r.out, &error))
        << "pattern: " << b.expected << "\n" << what.str();
    EXPECT_TRUE(error.empty()) << error;
  } else if (b.kind == "syntax") {
    EXPECT_NE(r.out.find("Syntax OK"), std::string::npos) << what.str();
  } else if (b.kind == "exit") {
    if (r.term_signal) {
      const std::string sig = SignalName(r.term_signal);
      const std::string list = "," + b.signals + ",";
      EXPECT_TRUE(!sig.empty() && list.find("," + sig + ",") != std::string::npos) << what.str();
    }
  } else if (b.kind != "finish") {
    ADD_FAILURE() << "unknown kind of assertion: " << b.kind;
  }
  // "?" is in the table of a record run, which finds the status.
  if (b.status != "?" && !(b.kind == "exit" && r.term_signal))
    EXPECT_EQ(StatusText(r), b.status) << "the exit status is not the one of the C build\n"
                                       << what.str();

  if (const char* rd = std::getenv("RUBYT_RECORD_DIR"); rd && *rd) {
    std::ofstream o(std::string(rd) + "/B__" + b.id + ".rec");
    o << (::testing::Test::HasFailure() ? "F" : "P") << "\t" << StatusText(r) << "\t" << r.secs
      << "\n";
  }
}

// A list can have no cases of a kind (record runs).
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(RubySpecFile);
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(RubyTestFile);
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(RubySpec);
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(RubyTest);
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(RubyBootstrap);
INSTANTIATE_TEST_SUITE_P(Upstream, RubySpecFile, ::testing::ValuesIn(GetList().spec_files),
                         [](const auto& i) { return i.param.id; });
INSTANTIATE_TEST_SUITE_P(Upstream, RubyTestFile, ::testing::ValuesIn(GetList().test_files),
                         [](const auto& i) { return i.param.id; });
INSTANTIATE_TEST_SUITE_P(Upstream, RubySpec, ::testing::ValuesIn(GetList().spec_items),
                         [](const auto& i) { return i.param.id; });
INSTANTIATE_TEST_SUITE_P(Upstream, RubyTest, ::testing::ValuesIn(GetList().test_items),
                         [](const auto& i) { return i.param.id; });
INSTANTIATE_TEST_SUITE_P(Upstream, RubyBootstrap, ::testing::ValuesIn(GetList().boot),
                         [](const auto& i) { return i.param.id; });

}  // namespace

// The lists of scored tests are made as a non-root user. Root passes tests
// that the lists do not have and fails others that they have, so the suite
// does not run (or list its tests) as root.
int main(int argc, char** argv) {
  if (geteuid() == 0) {
    fprintf(stderr, "harvest_gtest: run the ruby suite as a non-root user: the lists of scored "
                    "tests are for a non-root user\n");
    return 1;
  }
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

// Tests of the zstd command-line program (the manifest's program.bin), ported
// from the upstream CLI tests of zstd v1.5.7 (kept in upstream/cli/):
//
//   ZstdPlayTests.Section/*   tests/playTests.sh, one test per section. Each
//                             section runs on its own: the upstream preamble
//                             (helper functions, environment), then the
//                             section's lines, in a fresh copy of the upstream
//                             tests/ and programs/ files that the script reads.
//   ZstdCliTests.Script/*     tests/cli-tests/, one test per script, checked
//                             the way the upstream runner (cli-tests/run.py)
//                             checks it: exit code, and stdout and stderr
//                             against the .exact (byte-exact) or .glob files.
//   ZstdDecodecorpusCli.*     the test-decodecorpus-cli target of
//                             tests/Makefile: decodecorpus (a C test helper)
//                             writes frames and their contents, and the
//                             program under test must decompress them.
//
// The upstream scripts find the program through ZSTD_BIN and PATH. Every test
// makes a private bin directory with links to the executable under test (also
// under the alias names that the scripts start, such as zstdcat and zcat) and
// puts it first in PATH, so a system copy of zstd is never used. The scripts
// run under /bin/sh through harvest_bin, with its fixed environment.
//
// datagen and decodecorpus are built from the upstream sources in C by this
// suite; they do not use the library or the executable under test. See
// README.md for what is excluded and why.
#include <gtest/gtest.h>

#include <harvest_bin.h>

#include <fcntl.h>
#include <fnmatch.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

const std::string kUpstream = ZSTD_GTEST_DATA_DIR;
const std::string kCliTestsDir = kUpstream + "/cli/tests";
const std::string kCliProgramsDir = kUpstream + "/cli/programs";
const std::string kDatagen = ZSTD_DATAGEN_PATH;
const std::string kDecodecorpus = ZSTD_DECODECORPUS_PATH;

// Upstream tests/*.c and programs/*.[ch] files that the library tests also
// use; the suite keeps one copy of each, in upstream/.
const char* const kSharedTestSources[] = {
    "external_matchfinder.c", "fuzzer.c", "invalidDictionaries.c",
    "longmatch.c", "seqgen.c", "zstreamtest.c",
};
const char* const kSharedProgramSources[] = {
    "datagen.c", "datagen.h", "platform.h", "timefn.c", "timefn.h", "util.c", "util.h",
};

const char* const kGoldenDirs[] = {
    "golden-compression", "golden-decompression", "golden-decompression-errors",
    "golden-dictionaries", "dict-files",
};

std::string ReadFile(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

void WriteFile(const fs::path& p, const std::string& data) {
  std::ofstream out(p, std::ios::binary);
  out << data;
}

// The last bytes of a long output, for failure messages.
std::string Tail(const std::string& s, size_t n = 4000) {
  return s.size() <= n ? s : "[...]" + s.substr(s.size() - n);
}

std::string Describe(const harvest_bin::Result& r) {
  return r.describe() + "\n--- stdout (tail) ---\n" + Tail(r.out) +
         "\n--- stderr (tail) ---\n" + Tail(r.err);
}

void MakeWritable(const fs::path& dir) {
  chmod(dir.c_str(), 0700);
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (e.is_directory(ec) && !e.is_symlink(ec)) MakeWritable(e.path());
  }
}

// A fresh directory for one test, removed at the end of the test (also when
// the test made parts of it read-only).
class Stage {
 public:
  explicit Stage(const char* tag) : root_(harvest_bin::make_scratch_dir(tag)) {}
  ~Stage() {
    if (root_.empty()) return;
    MakeWritable(root_);
    std::error_code ec;
    fs::remove_all(root_, ec);
  }
  const fs::path& root() const { return root_; }
  bool ok() const { return !root_.empty(); }

 private:
  fs::path root_;
};

void CopyFilesWithExtensions(const fs::path& from, const fs::path& to,
                             const std::vector<std::string>& exts) {
  fs::create_directories(to);
  for (const auto& e : fs::directory_iterator(from)) {
    if (!e.is_regular_file()) continue;
    for (const auto& ext : exts) {
      if (e.path().extension() == ext) {
        fs::copy_file(e.path(), to / e.path().filename());
        break;
      }
    }
  }
}

void CopyGoldenData(const fs::path& tests_dir) {
  fs::create_directories(tests_dir);
  for (const char* d : kGoldenDirs) {
    fs::copy(kUpstream + "/" + d, tests_dir / d, fs::copy_options::recursive);
  }
}

void CopyExecutable(const fs::path& from, const fs::path& to) {
  fs::copy_file(from, to);
  chmod(to.c_str(), 0755);
}

std::string PathWith(const fs::path& bin) {
  return bin.string() + ":/usr/local/bin:/usr/bin:/bin";
}

// Marks every descriptor of this process above stderr close-on-exec, so the
// programs that a test starts get only stdin, stdout and stderr, as under the
// upstream runners (Python's subprocess closes the others). The file-stat
// traces of cli-tests print descriptor numbers.
void CloseInheritedDescriptors() {
  std::error_code ec;
  std::vector<int> fds;
  for (const auto& e : fs::directory_iterator("/proc/self/fd", ec)) {
    int fd = std::atoi(e.path().filename().c_str());
    if (fd > 2) fds.push_back(fd);
  }
  for (int fd : fds) {
    int flags = fcntl(fd, F_GETFD);
    if (flags >= 0) fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
  }
}

harvest_bin::Result Run(const harvest_bin::Request& q) {
  CloseInheritedDescriptors();
  return harvest_bin::run(q);
}

// Runs a shell script with /bin/sh in `cwd`.
harvest_bin::Result RunScript(const fs::path& script, const fs::path& cwd,
                              const std::map<std::string, std::string>& env) {
  harvest_bin::Request q;
  q.exe = "/bin/sh";
  q.argv0 = "sh";
  q.args = {script.string()};
  q.cwd = cwd.string();
  q.env = env;
  return Run(q);
}

// ---------------------------------------------------------------------------
// tests/playTests.sh
// ---------------------------------------------------------------------------

// Lines 1-185 of playTests.sh: helper functions, tool selection, ZSTD_BIN and
// DATAGEN_BIN checks, and the multi-threading probe (hasMT).
constexpr int kPreambleLastLine = 185;

struct PlaySection {
  const char* name;
  // Inclusive line ranges of playTests.sh, run in this order after the
  // preamble.
  std::vector<std::pair<int, int>> lines;
};

// Line 365 (`datagen > tmp`) and lines 1603-1606 (create tmp1..tmp3 and
// compress them) are the upstream commands that create the files a section
// reads when the whole script runs in one directory.
const std::vector<PlaySection>& PlaySections() {
  static const std::vector<PlaySection> sections = {
      // Lines 319-320 are -b (benchmark mode) runs.
      {"SimpleTests", {{186, 318}, {321, 335}}},
      {"MultipleThreadTest", {{336, 363}}},
      {"FastArgument", {{364, 380}}},
      {"ExcludeCompressed", {{381, 426}}},
      {"NoPromptWithStdinInput", {{427, 442}}},
      {"RecursiveMode", {{365, 365}, {443, 452}}},
      {"FileRemoval", {{365, 365}, {453, 519}}},
      {"DecompressionOnly", {{520, 537}}},
      {"CompressMultipleFiles", {{538, 571}}},
      {"MultipleFilesShellCompletion", {{572, 598}}},
      {"FifoNamedPipe", {{599, 610}}},
      {"CreatedFilePermissions", {{611, 691}}},
      {"CreatedFileTimestamp", {{722, 732}}},
      {"OutputDirFlat", {{733, 755}}},
      {"OutputDirMirrorAndFileList", {{756, 856}}},
      {"ContentSize", {{857, 889}}},
      {"AdvancedCompressionParameters", {{890, 904}}},
      {"PassThrough", {{905, 921}}},
      {"FrameConcatenation", {{922, 960}}},
      {"FlushWriteError", {{961, 971}}},
      {"SymbolicLink", {{972, 994}}},
      {"SparseFiles", {{995, 1021}}},
      {"StreamSize", {{1022, 1037}}},
      {"ZeroWeightDict", {{1038, 1045}}},
      {"ValidZeroWeightDict", {{1046, 1054}}},
      {"SizeHint", {{1055, 1091}}},
      {"DictionaryBuilder", {{1092, 1187}}},
      {"FastCoverDictionaryBuilder", {{1188, 1230}}},
      {"LegacyDictionaryBuilder", {{1231, 1258}}},
      {"Integrity", {{1259, 1286}}},
      {"GoldenFiles", {{1287, 1293}}},
      {"ZstdFormatCompatibility", {{1318, 1325}}},
      // Lines 1328-1329, 1371-1372 and 1432-1433 probe gzip, xz and lz4
      // support (GZIPMODE, LZMAMODE, LZ4MODE), which these sections read.
      {"SuffixList", {{1328, 1329}, {1371, 1372}, {1432, 1433}, {1466, 1486}}},
      {"TarExtension", {{1328, 1329}, {1371, 1372}, {1432, 1433}, {1487, 1525}}},
      {"RoundTrip", {{1526, 1538}}},
      {"LongDistanceMatchingRoundTrip", {{1539, 1549}}},
      {"ListSingleFrame", {{1602, 1611}}},
      {"ListMultipleFrames", {{1603, 1606}, {1612, 1617}}},
      {"ListErrorDetection", {{1618, 1636}}},
      {"ListStdinOrNoFiles", {{1603, 1606}, {1637, 1645}}},
      {"ListNullFiles", {{1646, 1653}}},
      {"ListNoContentSize", {{1654, 1658}}},
      {"ListNoChecksum", {{1603, 1606}, {1659, 1663}}},
      // Lines 1676-1677 are -b (benchmark mode) runs.
      {"Trace", {{1603, 1606}, {1664, 1675}, {1678, 1681}}},
      {"LongDistanceMatching", {{1682, 1711}}},
      {"AsyncIO", {{1328, 1329}, {1371, 1372}, {1432, 1433}, {1712, 1750}}},
      // Lines 1751-1925 run with --test-large-data (upstream `make test`).
      {"PatchFrom", {{1778, 1789}}},
      {"PatchFromRecursive", {{1791, 1797}}},
      {"PatchFromLongModeTrigger", {{1799, 1809}}},
      {"PatchFromVeryLargeDictionary", {{1811, 1817}}},
      {"PatchFromStreamSize", {{1819, 1824}}},
      {"LargeFilesLevels1To3", {{1826, 1830}}},
      {"LargeFilesLevels4To6", {{1832, 1834}}},
      {"LargeFilesLevels7To9", {{1836, 1838}}},
      {"LargeFilesLevels10To12", {{1840, 1842}}},
      {"LargeFilesLevels13To16", {{1844, 1847}}},
      {"LargeFilesLevels17To19", {{1848, 1850}}},
      {"LongRoundTripLevel19", {{1852, 1852}}},
      {"LongDistanceMatchingLargeRoundTrip", {{1860, 1864}}},
      {"LargeWindowLogRoundTrip", {{1865, 1867}}},
      {"CoverDictionaryBuilder", {{1887, 1901}}},
      // One shrink-dict training run (about 26 s on the C build) per test.
      {"CoverShrinkDict", {{1902, 1903}}},
      {"CoverShrinkDict1", {{1904, 1904}}},
      {"CoverShrinkDict5", {{1905, 1905}}},
      {"CoverShrinkDict5ParametersSwapped", {{1906, 1906}}},
      // Lines 1889-1892 create tmpDict, which line 1908 compares against.
      {"CoverShortDictID", {{1889, 1892}, {1907, 1909}}},
      {"CoverSizeLimitSplitAndOutput", {{1910, 1923}}},
  };
  return sections;
}

const std::vector<std::string>& PlayTestsLines() {
  static const std::vector<std::string> lines = [] {
    std::vector<std::string> v;
    std::istringstream in(ReadFile(kCliTestsDir + "/playTests.sh"));
    std::string line;
    while (std::getline(in, line)) v.push_back(line);
    return v;
  }();
  return lines;
}

std::string SectionScript(const PlaySection& s) {
  const auto& all = PlayTestsLines();
  std::string script;
  auto add = [&](int first, int last) {
    for (int i = first; i <= last && i <= (int)all.size(); ++i) script += all[i - 1] + "\n";
  };
  add(1, kPreambleLastLine);
  for (const auto& r : s.lines) add(r.first, r.second);
  // A section may end with `cmd && die ...`, whose status would become the
  // script's exit status; reaching the end under `set -e` means success.
  script += "exit 0\n";
  return script;
}

class ZstdPlayTests : public ::testing::TestWithParam<PlaySection> {};

TEST_P(ZstdPlayTests, Section) {
  ASSERT_GE(PlayTestsLines().size(), 1925u) << "upstream/cli/tests/playTests.sh is missing";
  Stage stage("play");
  ASSERT_TRUE(stage.ok());
  const fs::path bin = stage.root() / "bin";
  const fs::path programs = stage.root() / "programs";
  const fs::path tests = stage.root() / "tests";
  fs::create_directories(bin);
  fs::create_symlink(harvest_bin::path(), bin / harvest_bin::name());
  // The script reads $SCRIPT_DIR/../programs and $SCRIPT_DIR (dictionary
  // training samples, golden files) and works in tests/, as upstream.
  CopyFilesWithExtensions(kCliProgramsDir, programs, {".c", ".h"});
  for (const char* f : kSharedProgramSources) fs::copy_file(kUpstream + "/" + f, programs / f);
  CopyFilesWithExtensions(kCliTestsDir, tests, {".c"});
  for (const char* f : kSharedTestSources) fs::copy_file(kUpstream + "/" + f, tests / f);
  CopyGoldenData(tests);
  WriteFile(tests / "playTests.sh", SectionScript(GetParam()));

  auto r = RunScript(tests / "playTests.sh", tests,
                     {{"PATH", PathWith(bin)},
                      {"ZSTD_BIN", (bin / harvest_bin::name()).string()},
                      {"DATAGEN_BIN", kDatagen},
                      // The library has every compressor, so the size checks
                      // of the optimal parser with long distance matching run.
                      {"ZSTD_LIB_EXCLUDE_COMPRESSORS_DFAST_AND_UP", "0"}});
  EXPECT_TRUE(r.exited(0)) << Describe(r);
}

INSTANTIATE_TEST_SUITE_P(, ZstdPlayTests, ::testing::ValuesIn(PlaySections()),
                         [](const ::testing::TestParamInfo<PlaySection>& info) {
                           return std::string(info.param.name);
                         });

// ---------------------------------------------------------------------------
// tests/cli-tests/
// ---------------------------------------------------------------------------

const std::string kCliTestsRoot = kCliTestsDir + "/cli-tests";

// Upstream cli-tests run.py: names of the links to the program in
// bin/symlinks/, which the bin/ wrapper scripts and some tests start.
const char* const kSymlinkNames[] = {
    "zstd", "zstdmt", "unzstd", "zstdcat", "zcat", "gzip", "gunzip",
    "gzcat", "lzma", "unlzma", "xz", "unxz", "lz4", "unlz4",
};

// The test scripts, as `suite/script`.
const char* const kCliTests[] = {
    "basic/args.sh",
    "basic/help.sh",
    "basic/memlimit.sh",
    "basic/output_dir.sh",
    "basic/version.sh",
    "cltools/zstdgrep.sh",
    "cltools/zstdless.sh",
    "compression/basic.sh",
    "compression/compress-literals.sh",
    "compression/format.sh",
    "compression/golden.sh",
    "compression/long-distance-matcher.sh",
    "compression/multiple-files.sh",
    "compression/row-match-finder.sh",
    "compression/stream-size.sh",
    "compression/verbose-wlog.sh",
    "decompression/detectErrors.sh",
    "decompression/golden.sh",
    "decompression/pass-through.sh",
    "dict-builder/empty-input.sh",
    "dict-builder/no-inputs.sh",
    "dictionaries/dictionary-mismatch.sh",
    "dictionaries/golden.sh",
    "file-handling/directory-mirror.sh",
    "file-stat/compress-file-to-dir-without-write-perm.sh",
    "file-stat/compress-file-to-file.sh",
    "file-stat/compress-file-to-stdout.sh",
    "file-stat/compress-stdin-to-file.sh",
    "file-stat/compress-stdin-to-stdout.sh",
    "file-stat/decompress-file-to-file.sh",
    "file-stat/decompress-file-to-stdout.sh",
    "file-stat/decompress-stdin-to-file.sh",
    "file-stat/decompress-stdin-to-stdout.sh",
    "progress/no-progress.sh",
    "progress/progress.sh",
    "zstd-symlinks/zstdcat.sh",
};

// run.py pop_line: the next line, always ending in '\n'; false at the end.
bool PopLine(std::string& data, std::string& line) {
  if (data.empty()) return false;
  size_t nl = data.find('\n');
  if (nl == std::string::npos) {
    line = data + "\n";
    data.clear();
  } else {
    line = data.substr(0, nl + 1);
    data.erase(0, nl + 1);
  }
  return true;
}

std::string StripWhitespace(const std::string& s) {
  const char* ws = " \t\n\r\x0b\x0c";
  size_t b = s.find_first_not_of(ws);
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(ws);
  return s.substr(b, e - b + 1);
}

// run.py glob_line_matches: fnmatch.fnmatchcase on the stripped lines.
bool GlobLineMatches(const std::string& actual, const std::string& expect) {
  return fnmatch(StripWhitespace(expect).c_str(), StripWhitespace(actual).c_str(),
                 FNM_NOESCAPE) == 0;
}

// run.py glob_diff: empty when `actual` matches the glob lines `expect`, else
// the differing lines. "...\n" skips actual lines up to the next expected one.
std::string GlobDiff(std::string actual, std::string expect) {
  std::string diff, a, e;
  bool has_a = PopLine(actual, a), has_e = PopLine(expect, e);
  for (;;) {
    while (!has_e && has_a && a == "\n") has_a = PopLine(actual, a);
    while (!has_a && has_e && e == "\n") has_e = PopLine(expect, e);
    if (!has_e && !has_a) return diff;
    if (!has_e) {
      diff += "---\n";
      while (has_a) {
        diff += "> " + a;
        has_a = PopLine(actual, a);
      }
      return diff;
    }
    if (!has_a) {
      diff += "---\n";
      while (has_e) {
        diff += "< " + e;
        has_e = PopLine(expect, e);
      }
      return diff;
    }
    if (e == "...\n") {
      std::string next;
      if (!PopLine(expect, next)) return diff;
      while (!GlobLineMatches(a, next)) {
        has_a = PopLine(actual, a);
        if (!has_a) return diff + "---\n< " + next;
      }
      e = next;
      continue;
    }
    if (!GlobLineMatches(a, e)) diff += "---\n< " + e + "> " + a;
    has_a = PopLine(actual, a);
    has_e = PopLine(expect, e);
  }
}

void CheckOutput(const fs::path& test_file, const char* name, const std::string& actual) {
  const fs::path exact = test_file.string() + "." + name + ".exact";
  const fs::path glob = test_file.string() + "." + name + ".glob";
  if (fs::exists(exact)) {
    EXPECT_EQ(actual, ReadFile(exact)) << name << " does not match " << exact.filename();
  } else if (fs::exists(glob)) {
    std::string d = GlobDiff(actual, ReadFile(glob));
    EXPECT_EQ(d, "") << name << " does not match " << glob.filename()
                     << " (< expected, > actual)\n--- actual ---\n" << Tail(actual);
  }
  // Neither file (or a .ignore file): the output is not checked.
}

class ZstdCliTests : public ::testing::TestWithParam<const char*> {};

TEST_P(ZstdCliTests, Script) {
  const std::string rel = GetParam();
  const fs::path test_file = kCliTestsRoot + "/" + rel;
  ASSERT_TRUE(fs::exists(test_file)) << test_file;
  const fs::path suite_dir = test_file.parent_path();

  Stage stage("cli");
  ASSERT_TRUE(stage.ok());
  // bin/: the upstream wrapper scripts, zstdcat and unzstd as links to the
  // zstd wrapper (as in the upstream tree), and bin/symlinks/ with links to
  // the executable under test.
  const fs::path bin = stage.root() / "bin";
  const fs::path links = bin / "symlinks";
  fs::create_directories(links);
  for (const auto& e : fs::directory_iterator(kCliTestsRoot + "/bin")) {
    if (e.is_regular_file()) CopyExecutable(e.path(), bin / e.path().filename());
  }
  fs::create_symlink("zstd", bin / "zstdcat");
  fs::create_symlink("zstd", bin / "unzstd");
  for (const char* n : kSymlinkNames) fs::create_symlink(harvest_bin::path(), links / n);
  // ZSTD_REPO_DIR: golden files under tests/, the zstdgrep and zstdless
  // scripts under programs/.
  const fs::path repo = stage.root() / "repo";
  CopyGoldenData(repo / "tests");
  fs::create_directories(repo / "programs");
  CopyExecutable(kCliProgramsDir + "/zstdgrep", repo / "programs" / "zstdgrep");
  CopyExecutable(kCliProgramsDir + "/zstdless", repo / "programs" / "zstdless");

  const std::map<std::string, std::string> env = {
      {"ZSTD_SYMLINK_DIR", links.string()},
      {"ZSTD_REPO_DIR", repo.string()},
      {"DATAGEN_BIN", kDatagen},
      {"ZSTDGREP_BIN", (repo / "programs" / "zstdgrep").string()},
      {"ZSTDLESS_BIN", (repo / "programs" / "zstdless").string()},
      {"COMMON", kCliTestsRoot + "/common"},
      {"PATH", PathWith(bin)},
      {"LC_ALL", "C"},
  };

  // run.py: setup_once runs in the suite's scratch directory, setup in the
  // test's scratch directory below it, then the test in the same directory.
  const fs::path suite_scratch = stage.root() / "scratch" / suite_dir.filename();
  const fs::path test_scratch = suite_scratch / test_file.filename();
  fs::create_directories(test_scratch);
  for (const char* step : {"setup_once", "setup"}) {
    const fs::path script = suite_dir / step;
    if (!fs::exists(script)) continue;
    auto s = RunScript(script, std::string(step) == "setup" ? test_scratch : suite_scratch, env);
    ASSERT_TRUE(s.exited(0)) << step << ": " << Describe(s);
  }

  auto r = RunScript(test_file, test_scratch, env);
  ASSERT_TRUE(r.error.empty() && !r.timed_out && !r.stopped && r.term_signal == 0) << Describe(r);
  int expected_exit = 0;
  const fs::path exit_file = test_file.string() + ".exit";
  if (fs::exists(exit_file)) expected_exit = std::stoi(ReadFile(exit_file));
  EXPECT_EQ(r.exit_code, expected_exit) << Describe(r);
  CheckOutput(test_file, "stderr", r.err);
  CheckOutput(test_file, "stdout", r.out);
}

INSTANTIATE_TEST_SUITE_P(, ZstdCliTests, ::testing::ValuesIn(kCliTests),
                         [](const ::testing::TestParamInfo<const char*>& info) {
                           std::string n = info.param;
                           n = n.substr(0, n.size() - 3);  // ".sh"
                           for (char& c : n) {
                             if (!isalnum((unsigned char)c)) c = '_';
                           }
                           return n;
                         });

// ---------------------------------------------------------------------------
// tests/Makefile, test-decodecorpus-cli
// ---------------------------------------------------------------------------

// decodecorpus seeds from time() unless -s is given.
constexpr const char* kDecodecorpusSeed = "-s335";

// Generates five frames with decodecorpus (plus a dictionary when `dict_args`
// is not empty) and decompresses each with the program under test, as the
// Makefile target does.
void DecodecorpusRoundTrip(const std::vector<std::string>& dict_args,
                           const std::vector<std::string>& zstd_dict_args) {
  Stage stage("decodecorpus");
  ASSERT_TRUE(stage.ok());
  const std::string dir = (stage.root() / "testdir").string();
  fs::create_directories(dir);

  harvest_bin::Request gen;
  gen.exe = kDecodecorpus;
  gen.argv0 = "decodecorpus";
  gen.args = {"-n5", kDecodecorpusSeed, "-o" + dir, "-p" + dir};
  gen.args.insert(gen.args.end(), dict_args.begin(), dict_args.end());
  gen.cwd = stage.root().string();
  auto g = Run(gen);
  ASSERT_TRUE(g.exited(0)) << "decodecorpus: " << Describe(g);

  for (int i = 0; i < 5; ++i) {
    char name[16];
    std::snprintf(name, sizeof name, "z%06d", i);
    harvest_bin::Request q;
    q.args = {"-d", std::string(name) + ".zst"};
    q.args.insert(q.args.end(), zstd_dict_args.begin(), zstd_dict_args.end());
    q.args.insert(q.args.end(), {"-o", "tmp" + std::to_string(i)});
    q.cwd = dir;
    auto r = Run(q);
    ASSERT_TRUE(r.exited(0)) << name << ".zst: " << Describe(r);
    EXPECT_TRUE(ReadFile(fs::path(dir) / name) ==
                ReadFile(fs::path(dir) / ("tmp" + std::to_string(i))))
        << name << ": decompressed content differs";
  }
}

TEST(ZstdDecodecorpusCli, Frames) { DecodecorpusRoundTrip({}, {}); }

TEST(ZstdDecodecorpusCli, FramesWithDictionary) {
  DecodecorpusRoundTrip({"--use-dict=1MB"}, {"-D", "dictionary"});
}

}  // namespace

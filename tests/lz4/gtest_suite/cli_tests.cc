// Tests of the lz4 command-line program: the upstream lz4 v1.10.0 CLI tests
// (upstream/cli/, from tests/ of upstream lz4) written in C++.
//
// Each shell line becomes one step: `|` passes the captured output on as
// stdin, `< file` and `> file` use harvest_bin's stdin_file and stdout_file
// (the program sees a regular file, as under the shell), `diff`/`cmp`/`test`
// become comparisons in the test. Every step must exit with status 0, and a
// step that upstream marks with `&& exit 1` must exit with a nonzero status.
// The aliases lz4cat, unlz4 and lz4c are the same executable started under
// that name (Request::argv0). datagen and checkFrame are the upstream test
// helpers, built by this suite. Comments name the upstream file and line.
#include <gtest/gtest.h>

#include <harvest_bin.h>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace {

using harvest_bin::Request;
using harvest_bin::Result;

// The largest stream the tests pass between steps is 256 MiB.
constexpr size_t kMaxOutput = 320u << 20;

// stdin of one step: nothing (/dev/null), captured output, or a file.
struct In {
  std::optional<std::string> data;
  std::string file;
};
In Pipe(std::string data) {
  In in;
  in.data = std::move(data);
  return in;
}
In From(std::string file) {
  In in;
  in.file = std::move(file);
  return in;
}

bool Failed(const Result& r) {
  return r.error.empty() && !r.timed_out && !r.stopped && r.term_signal == 0 && r.exit_code != 0;
}

#define OK(r) ASSERT_TRUE((r).exited(0)) << (r).describe() << "\n" << (r).err
#define FAILS(r) ASSERT_TRUE(Failed(r)) << "must fail with an exit status; " << (r).describe()

class Lz4Cli : public ::testing::Test {
 protected:
  void SetUp() override {
    dir_ = harvest_bin::make_scratch_dir("lz4cli");
    ASSERT_FALSE(dir_.empty());
  }

  Result Exec(const std::string& exe, const std::string& argv0, std::vector<std::string> args,
              In in, const std::string& out_file = "", bool append = false) {
    Request q;
    q.cwd = dir_;
    q.exe = exe;
    q.argv0 = argv0;
    q.args = std::move(args);
    q.stdin_data = std::move(in.data);
    q.stdin_file = in.file;
    q.stdout_file = out_file;
    q.stdout_append = append;
    q.max_output = kMaxOutput;
    return harvest_bin::run(q);
  }

  // `lz4 ARGS` (argv0 empty) or an alias such as `lz4cat ARGS`.
  Result Lz4(std::vector<std::string> args, In in = {}, const std::string& argv0 = "") {
    return Exec("", argv0, std::move(args), std::move(in));
  }
  // `lz4 ARGS > out` (or `>> out`).
  Result Lz4To(const std::string& out, std::vector<std::string> args, In in = {},
               const std::string& argv0 = "", bool append = false) {
    return Exec("", argv0, std::move(args), std::move(in), out, append);
  }
  // `datagen ARGS`: its output.
  std::string Datagen(std::vector<std::string> args) {
    Result r = Exec(LZ4_DATAGEN_PATH, "datagen", std::move(args), In{});
    EXPECT_TRUE(r.exited(0)) << "datagen: " << r.describe() << "\n" << r.err;
    return r.out;
  }
  // `datagen ARGS > file [2> err_file]`.
  void DatagenTo(const std::string& file, std::vector<std::string> args,
                 const std::string& err_file = "") {
    Result r = Exec(LZ4_DATAGEN_PATH, "datagen", std::move(args), In{}, file);
    EXPECT_TRUE(r.exited(0)) << "datagen: " << r.describe() << "\n" << r.err;
    if (!err_file.empty()) Write(err_file, r.err);
  }
  Result CheckFrame(std::vector<std::string> args) {
    return Exec(LZ4_CHECKFRAME_PATH, "checkFrame", std::move(args), In{});
  }

  std::string P(const std::string& name) const { return dir_ + "/" + name; }
  void Write(const std::string& name, const std::string& data) {
    FILE* f = std::fopen(P(name).c_str(), "wb");
    ASSERT_NE(f, nullptr) << name;
    if (!data.empty()) ASSERT_EQ(std::fwrite(data.data(), 1, data.size(), f), data.size());
    std::fclose(f);
  }
  std::string Read(const std::string& name) {
    std::string s;
    FILE* f = std::fopen(P(name).c_str(), "rb");
    if (!f) {
      ADD_FAILURE() << "missing file " << name;
      return s;
    }
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    std::fclose(f);
    return s;
  }
  bool Exists(const std::string& name) const {
    struct stat st;
    return stat(P(name).c_str(), &st) == 0 && S_ISREG(st.st_mode);
  }
  void Remove(const std::string& name) { std::remove(P(name).c_str()); }
  void Move(const std::string& from, const std::string& to) {
    ASSERT_EQ(std::rename(P(from).c_str(), P(to).c_str()), 0) << from;
  }
  // The shell's `PREFIX*SUFFIX`: matching names in C-locale order.
  std::vector<std::string> Glob(const std::string& prefix, const std::string& suffix = "") {
    std::vector<std::string> names;
    DIR* d = opendir(dir_.c_str());
    if (!d) return names;
    while (struct dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n[0] == '.' || n.size() < prefix.size() + suffix.size()) continue;
      if (n.compare(0, prefix.size(), prefix) != 0) continue;
      if (n.compare(n.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
      names.push_back(n);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    return names;
  }
  std::vector<std::string> With(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
  }

  std::string dir_;
};

// ---------------------------------------------------------------------------
// `datagen GEN | lz4 COMPRESS | lz4 TEST`: test-lz4-basic.sh,
// test-lz4-opt-parser.sh, and the test-lz4c recipe of tests/Makefile.

struct Pipeline {
  const char* name;
  std::vector<std::string> gen, compress, test;
  const char* argv0;  // empty: lz4
};

void PrintTo(const Pipeline& p, std::ostream* os) { *os << p.name; }

class Lz4CliRoundTrip : public Lz4Cli, public ::testing::WithParamInterface<Pipeline> {};

TEST_P(Lz4CliRoundTrip, Pipeline) {
  const Pipeline& p = GetParam();
  std::string data = Datagen(p.gen);
  Result c = Lz4(p.compress, Pipe(std::move(data)), p.argv0);
  OK(c);
  Result t = Lz4(p.test, Pipe(std::move(c.out)), p.argv0);
  OK(t);
}

const Pipeline kPipelines[] = {
    {"basic_L15", {"-g0"}, {"-v"}, {"-t"}, ""},
    {"basic_L16", {"-g16KB"}, {"-9"}, {"-t"}, ""},
    {"basic_L22", {}, {"-BI"}, {"-t"}, ""},
    {"basic_L23", {}, {"--no-crc"}, {"-t"}, ""},
    {"basic_L24", {"-g6M", "-P99"}, {"-9BD"}, {"-t"}, ""},
    {"basic_L25", {"-g17M"}, {"-9v"}, {"-qt"}, ""},
    {"basic_L26", {"-g33M"}, {"--no-frame-crc"}, {"-t"}, ""},
    {"basic_L27", {"-g256MB"}, {"-vqB4D"}, {"-t", "--no-crc"}, ""},
    {"basic_L75", {"-g16M"}, {"-T2"}, {"-t"}, ""},
    {"basic_L76", {"-g16M"}, {"--threads=2"}, {"-t"}, ""},
    {"opt_parser_L6", {"-g16KB"}, {"-12"}, {"-t"}, ""},
    {"opt_parser_L7", {"-P10"}, {"-12B4"}, {"-t"}, ""},
    {"opt_parser_L8", {"-g256K"}, {"-12B4D"}, {"-t"}, ""},
    {"opt_parser_L9", {"-g512K", "-P25"}, {"-12BD"}, {"-t"}, ""},
    {"opt_parser_L10", {"-g1M"}, {"-12B5"}, {"-t"}, ""},
    {"opt_parser_L11", {"-g1M", "-s2"}, {"-12B4D"}, {"-t"}, ""},
    {"opt_parser_L12", {"-g2M", "-P99"}, {"-11B4D"}, {"-t"}, ""},
    {"opt_parser_L13", {"-g4M"}, {"-11vq"}, {"-qt"}, ""},
    {"opt_parser_L14", {"-g8M"}, {"-11B4"}, {"-t"}, ""},
    {"opt_parser_L15", {"-g16M", "-P90"}, {"-11B5"}, {"-t"}, ""},
    {"opt_parser_L16", {"-g32M", "-P10"}, {"-11B5D"}, {"-t"}, ""},
    // tests/Makefile test-lz4c: datagen -g256MB | lz4c -l -v | lz4c -t
    {"makefile_test_lz4c", {"-g256MB"}, {"-l", "-v"}, {"-t"}, "lz4c"},
};

INSTANTIATE_TEST_SUITE_P(, Lz4CliRoundTrip, ::testing::ValuesIn(kPipelines),
                         [](const ::testing::TestParamInfo<Pipeline>& i) {
                           return std::string(i.param.name);
                         });

// ---------------------------------------------------------------------------
// test-lz4-basic.sh (FPREFIX tmp-tlb)

class Lz4CliBasic : public Lz4Cli {};

TEST_F(Lz4CliBasic, StdinFromFile) {  // L17-21
  DatagenTo("tmp-tlb-dg20k", {"-g20KB"});
  for (std::vector<std::string> args : {std::vector<std::string>{}, {"--no-frame-crc"}}) {
    Result c = Lz4(args, From("tmp-tlb-dg20k"));
    OK(c);
    OK(Lz4To("tmp-tlb-dec", {"-d"}, Pipe(c.out)));
    EXPECT_EQ(Read("tmp-tlb-dg20k"), Read("tmp-tlb-dec"));
  }
}

TEST_F(Lz4CliBasic, RemoveSourceFile) {  // L28-35
  Write("tmp-tlb-hw", "hello world\n");
  OK(Lz4({"--rm", "-f", "tmp-tlb-hw", "tmp-tlb-hw.lz4"}));
  EXPECT_FALSE(Exists("tmp-tlb-hw"));
  EXPECT_TRUE(Exists("tmp-tlb-hw.lz4"));
  OK(Lz4({"-d", "--rm", "-f", "tmp-tlb-hw.lz4"}));
  EXPECT_FALSE(Exists("tmp-tlb-hw.lz4"));
  OK(Lz4To("/dev/null", {"--rm", "-f", "tmp-tlb-hw"}));
  EXPECT_TRUE(Exists("tmp-tlb-hw.lz4"));  // no more implicit stdout
}

TEST_F(Lz4CliBasic, Lz4catAndUnlz4) {  // L28, L34, L36-48
  Write("tmp-tlb-hw", "hello world\n");
  OK(Lz4To("/dev/null", {"--rm", "-f", "tmp-tlb-hw"}));
  Result cat = Lz4({"tmp-tlb-hw.lz4"}, {}, "lz4cat");  // L36 | grep "hello world"
  OK(cat);
  EXPECT_NE(cat.out.find("hello world"), std::string::npos) << cat.out;
  OK(Lz4({"--rm", "tmp-tlb-hw.lz4", "tmp-tlb-hw"}, {}, "unlz4"));
  EXPECT_TRUE(Exists("tmp-tlb-hw"));
  EXPECT_FALSE(Exists("tmp-tlb-hw.lz4"));      // must fail (--rm)
  EXPECT_FALSE(Exists("tmp-tlb-hw.lz4.lz4"));  // must fail (unlz4)
  OK(Lz4({"tmp-tlb-hw"}, {}, "lz4cat"));      // pass-through mode
  EXPECT_TRUE(Exists("tmp-tlb-hw"));
  EXPECT_FALSE(Exists("tmp-tlb-hw.lz4"));  // must fail (lz4cat)
  OK(Lz4({"tmp-tlb-hw", "tmp-tlb-hw.lz4"}));
  OK(Lz4To("tmp-tlb3", {}, From("tmp-tlb-hw.lz4"), "lz4cat"));  // #285
  EXPECT_EQ(Read("tmp-tlb-hw"), Read("tmp-tlb3"));
  OK(Lz4To("tmp-tlb2", {}, From("tmp-tlb-hw"), "lz4cat"));  // pass-through mode
  EXPECT_EQ(Read("tmp-tlb-hw"), Read("tmp-tlb2"));
}

TEST_F(Lz4CliBasic, FileNamesStartingWithDash) {  // L49-56
  Write("tmp-tlb-hw", "hello world\n");
  Write("-d", "hello world\n");
  OK(Lz4({"--rm", "--", "-d", "-d.lz4"}));
  EXPECT_TRUE(Exists("-d.lz4"));
  EXPECT_FALSE(Exists("-d"));
  Move("-d.lz4", "-z");
  OK(Lz4({"-d", "--rm", "--", "-z", "tmp-tlb4"}));
  EXPECT_FALSE(Exists("-z"));
  EXPECT_EQ(Read("tmp-tlb-hw"), Read("tmp-tlb4"));
}

TEST_F(Lz4CliBasic, RefusesThreeFileNames) {  // L57
  for (const char* f : {"tmp-tlb2", "tmp-tlb3", "tmp-tlb4"}) Write(f, "hello world\n");
  FAILS(Lz4({"tmp-tlb2", "tmp-tlb3", "tmp-tlb4"}));
}

TEST_F(Lz4CliBasic, RefusesDirectory) {  // L58-60
  ASSERT_EQ(mkdir(P("tmp-tlb-dir").c_str(), 0755), 0);
  FAILS(Lz4({"tmp-tlb-dir"}));
  EXPECT_FALSE(Exists("tmp-tlb-dir.lz4"));  // #1211
}

TEST_F(Lz4CliBasic, ListAndTrailingGarbage) {  // L61-65
  Write("tmp-tlb-hw", "hello world\n");
  OK(Lz4({"-f", "tmp-tlb-hw"}));
  OK(Lz4({"--list", "tmp-tlb-hw.lz4"}));
  OK(Lz4({"--list"}, From("tmp-tlb-hw.lz4")));  // from stdin (file only)
  Write("tmp-tlb-hw.lz4", Read("tmp-tlb-hw.lz4") + Read("tmp-tlb-hw"));
  FAILS(Lz4({"-f", "tmp-tlb-hw.lz4"}));  // valid frame followed by invalid data
}

TEST_F(Lz4CliBasic, BlockChecksum) {  // L66
  Write("tmp-tlb-hw", "hello world\n");
  Result c = Lz4({"-BX", "tmp-tlb-hw", "-c", "-q"});
  OK(c);
  OK(Lz4({"-tv"}, Pipe(c.out)));
}

TEST_F(Lz4CliBasic, FastLevels) {  // L69-73
  std::string d = Datagen({"-g20KB"});
  auto size = [&](std::vector<std::string> args) -> size_t {
    Result r = Lz4(args, Pipe(d));
    EXPECT_TRUE(r.exited(0)) << r.describe() << "\n" << r.err;
    return r.out.size();
  };
  EXPECT_LT(size({"-c", "--fast"}), size({"-c", "--fast=9"}));    // -1 vs -9
  EXPECT_LT(size({"-c", "-1"}), size({"-c", "--fast=1"}));        // 1 vs -1
  EXPECT_EQ(size({"-c", "--fast=1"}), size({"-c", "--fast"}));    // default fast is -1
  FAILS(Lz4({"-c", "--fast=0", "tmp-tlb-dg20K"}));   // fast=0 must fail
  FAILS(Lz4({"-c", "--fast=-1", "tmp-tlb-dg20K"}));  // fast=-1 must fail
}

TEST_F(Lz4CliBasic, VeryHighFastLevel) {  // L78, #876
  OK(Lz4To("tmp-tlb-trash", {"-c", "--fast=999999999"}, Pipe(Datagen({"-g1M"}))));
}

TEST_F(Lz4CliBasic, MultipleWithOneFile) {  // L80-83, #596
  Write("tmp-tlb-test", "TEST\n");
  OK(Lz4({"-m", "tmp-tlb-test"}));
  OK(Lz4({"tmp-tlb-test.lz4", "tmp-tlb-test2"}));
  EXPECT_EQ(Read("tmp-tlb-test"), Read("tmp-tlb-test2"));
}

TEST_F(Lz4CliBasic, BlockSizeBoundary) {  // L85, #1374
  OK(Lz4To("tmp-tlb-test3", {"-B4", "-c"}, Pipe(Datagen({"-g4194302"}))));
}

// ---------------------------------------------------------------------------
// test-lz4-contentSize.sh (FPREFIX tmp-lzc)

TEST_F(Lz4Cli, ContentSize) {
  const std::string F = "tmp-lzc";
  DatagenTo(F, {"-g15M"});
  Result c = Lz4({"-v", F, "-c"});
  OK(c);
  OK(Lz4({"-t"}, Pipe(c.out)));
  c = Lz4({"-v", "--content-size", F, "-c"});
  OK(c);
  OK(Lz4To(F + "-dup", {"-d"}, Pipe(c.out)));
  EXPECT_EQ(Read(F), Read(F + "-dup"));
  OK(Lz4To(F + ".lz4", {"-f", F, "-c"}));  // compressed with content size
  OK(Lz4To(F + "-wcz.lz4", {"--content-size", F, "-c"}));
  EXPECT_NE(Read(F + ".lz4"), Read(F + "-wcz.lz4"));  // must differ, due to content size
  OK(Lz4To(F + "-wcz2.lz4", {"--content-size"}, From(F)));  // stdin is just a file
  EXPECT_EQ(Read(F + "-wcz.lz4"), Read(F + "-wcz2.lz4"));
  OK(Lz4To(F + "-ncz.lz4", {}, Pipe(Read(F))));  // cat | lz4
  EXPECT_EQ(Read(F + ".lz4"), Read(F + "-ncz.lz4"));
  OK(Lz4To(F + "-ncz2.lz4", {"--content-size"}, Pipe(Read(F))));  // can't determine content size
  EXPECT_EQ(Read(F + ".lz4"), Read(F + "-ncz2.lz4"));
}

// ---------------------------------------------------------------------------
// test-lz4-dict.sh (FPREFIX tmp-dict)

class Lz4CliDict : public Lz4Cli {
 protected:
  // `< in lz4 -D dict | lz4 -dD dict` must reproduce in.
  void RoundTrip(const std::string& in, const std::string& dict) {
    Result c = Lz4({"-D", dict}, From(in));
    OK(c);
    Result d = Lz4({"-dD", dict}, Pipe(c.out));
    OK(d);
    EXPECT_EQ(d.out, Read(in));
  }
};

TEST_F(Lz4CliDict, RoundTrips) {  // L15-19
  DatagenTo("tmp-dict", {"-g16KB"});
  DatagenTo("tmp-dict-sample-32k", {"-g32KB"});
  RoundTrip("tmp-dict-sample-32k", "tmp-dict");
  DatagenTo("tmp-dict-sample-16m", {"-g16MB"});
  Result c = Lz4({"-v", "-B5", "tmp-dict-sample-16m", "-D", "tmp-dict", "-c"});
  OK(c);
  Result d = Lz4({"-d", "-D", "tmp-dict"}, Pipe(c.out));
  OK(d);
  EXPECT_EQ(d.out, Read("tmp-dict-sample-16m"));
}

TEST_F(Lz4CliDict, DictionaryIsEffective) {  // L21-29
  DatagenTo("tmp-dict", {"-g16KB"});
  DatagenTo("tmp-dict-sample-16m", {"-g16MB"});
  Result with = Lz4({"-3", "-B4", "tmp-dict-sample-16m", "-D", "tmp-dict", "-c"});
  OK(with);
  Result without = Lz4({"-3", "-B4", "tmp-dict-sample-16m", "-c"});
  OK(without);
  EXPECT_LT(with.out.size(), without.out.size());
}

TEST_F(Lz4CliDict, EmptyInputAndEmptyDictionary) {  // L31-35
  DatagenTo("tmp-dict", {"-g16KB"});
  DatagenTo("tmp-dict-sample-32k", {"-g32KB"});
  Write("tmp-dict-sample-0", "");
  RoundTrip("tmp-dict-sample-0", "tmp-dict");
  RoundTrip("tmp-dict-sample-32k", "tmp-dict-sample-0");
  RoundTrip("tmp-dict-sample-0", "tmp-dict-sample-0");
}

TEST_F(Lz4CliDict, BenchmarkWithDictionary) {  // L36
  DatagenTo("tmp-dict", {"-g16KB"});
  DatagenTo("tmp-dict-sample-32k", {"-g32KB"});
  OK(Lz4({"-bi0", "-D", "tmp-dict", "tmp-dict-sample-32k", "tmp-dict-sample-32k"}));
}

// L38-46: the dictionary is the last 64 KB of the given file.
class Lz4CliDictLoading : public Lz4Cli, public ::testing::WithParamInterface<int> {};

TEST_P(Lz4CliDictLoading, LastWindowOfDictionaryFile) {
  const int l = GetParam();
  const std::string f = "tmp-dict-" + std::to_string(l);
  DatagenTo("tmp-dict-data-128KB", {"-g128KB"});
  DatagenTo(f, {"-g" + std::to_string(l)});
  std::string full = Read(f);
  Write(f + "-tail", full.substr(full.size() > 65536 ? full.size() - 65536 : 0));
  for (auto [dict_in, dict_out] : {std::pair<std::string, std::string>{f, f + "-tail"},
                                   std::pair<std::string, std::string>{f + "-tail", f}}) {
    Result c = Lz4({"-D", "stdin", "tmp-dict-data-128KB", "-c"}, From(dict_in));
    OK(c);
    Result d = Lz4({"-dD", dict_out}, Pipe(c.out));
    OK(d);
    EXPECT_EQ(d.out, Read("tmp-dict-data-128KB"));
  }
}

INSTANTIATE_TEST_SUITE_P(, Lz4CliDictLoading,
                         ::testing::Values(0, 1, 4, 128, 32767, 32768, 32769, 65535, 65536,
                                           65537, 98303, 98304, 98305, 131071, 131072, 131073),
                         [](const ::testing::TestParamInfo<int>& i) {
                           return "size_" + std::to_string(i.param);
                         });

// ---------------------------------------------------------------------------
// test-lz4-frame-concatenation.sh (FPREFIX tmp-lfc)

TEST_F(Lz4Cli, FrameConcatenation) {
  Write("tmp-lfc-empty", "\n");
  Write("tmp-lfc-nonempty", "hi\n");
  Write("tmp-lfc-src", "hi\n\nhi\n");
  OK(Lz4To("tmp-lfc-empty.lz4", {"-zq", "tmp-lfc-empty", "-c"}));
  OK(Lz4To("tmp-lfc-nonempty.lz4", {"-zq", "tmp-lfc-nonempty", "-c"}));
  Write("tmp-lfc-concat.lz4",
        Read("tmp-lfc-nonempty.lz4") + Read("tmp-lfc-empty.lz4") + Read("tmp-lfc-nonempty.lz4"));
  OK(Lz4To("tmp-lfc-result", {"-d", "tmp-lfc-concat.lz4", "-c"}));
  EXPECT_EQ(Read("tmp-lfc-src"), Read("tmp-lfc-result"));
}

// ---------------------------------------------------------------------------
// test-lz4-multiple.sh (FPREFIX tmp-tml) and test-lz4-multiple-legacy.sh
// (FPREFIX tmp-lml, the same steps with -l)

class Lz4CliMultiple : public Lz4Cli {
 protected:
  void Steps(const std::string& X, const std::vector<std::string>& legacy) {
    const std::vector<std::string> none;
    DatagenTo(X + "1", {"-s1"}, X + "-trash");
    DatagenTo(X + "2", {"-s2", "-g100K"}, X + "-trash");
    DatagenTo(X + "3", {"-s3", "-g200K"}, X + "-trash");
    // compress multiple files: one .lz4 per source file
    OK(Lz4(With(With({"-f"}, legacy), With({"-m"}, Glob(X)))));
    for (const char* n : {"1", "2", "3"}) EXPECT_TRUE(Exists(X + n + ".lz4"));
    // decompress multiple files: one output file per .lz4
    for (const char* n : {"1", "2", "3"}) Move(X + n, X + n + "-orig");
    OK(Lz4(With({"-d", "-f", "-m"}, Glob(X, ".lz4"))));
    if (!legacy.empty()) OK(Lz4(With({"-l", "-d", "-f", "-m"}, Glob(X, ".lz4"))));
    for (const char* n : {"1", "2", "3"}) EXPECT_EQ(Read(X + n), Read(X + n + "-orig"));
    // compress multiple files into stdout
    Write(X + "-concat1", Read(X + "1.lz4") + Read(X + "2.lz4") + Read(X + "3.lz4"));
    for (const std::string& n : Glob(X, ".lz4")) Remove(n);
    OK(Lz4To(X + "-concat2", With(legacy, {"-m", X + "1", X + "2", X + "3", "-c"})));
    EXPECT_FALSE(Exists(X + "1.lz4"));  // must not create .lz4 artefact
    EXPECT_EQ(Read(X + "-concat1"), Read(X + "-concat2"));
    // decompress multiple files into stdout
    Remove(X + "-concat1");
    Remove(X + "-concat2");
    OK(Lz4(With(With(legacy, {"-f", "-m"}), {X + "1", X + "2", X + "3"})));
    Write(X + "-concat1", Read(X + "1") + Read(X + "2") + Read(X + "3"));
    for (const char* n : {"1", "2", "3"}) Remove(X + n);
    const std::vector<std::string> lz4s = {X + "1.lz4", X + "2.lz4", X + "3.lz4", "-c"};
    OK(Lz4To(X + "-concat2", With({"-d", "-m"}, lz4s)));
    if (!legacy.empty()) OK(Lz4To(X + "-concat2", With({"-d", "-l", "-m"}, lz4s)));
    EXPECT_FALSE(Exists(X + "1"));  // must not create file artefact
    EXPECT_EQ(Read(X + "-concat1"), Read(X + "-concat2"));
  }
};

TEST_F(Lz4CliMultiple, Frame) {
  const std::string X = "tmp-tml";
  Steps(X, {});
  if (HasFatalFailure()) return;
  // compress multiple files, one of which is absent (must fail)
  FAILS(Lz4({"-f", "-m", X + "-concat1", "notHere", X + "-concat2"}));
  // test lz4-compressed file
  Remove(X + "-concat1");
  Remove(X + "-concat2");
  OK(Lz4({"-tm", X + "-concat1.lz4"}));
  EXPECT_FALSE(Exists(X + "-concat1"));  // must not create file artefact
  OK(Lz4({"-tm", X + "-concat1.lz4", X + "-concat2.lz4"}));
  EXPECT_FALSE(Exists(X + "-concat1"));
  EXPECT_FALSE(Exists(X + "-concat2"));
  // test multiple lz4 files, one of which is absent (must fail)
  FAILS(Lz4({"-tm", X + "-concat1.lz4", "notHere.lz4", X + "-concat2.lz4"}));
}

TEST_F(Lz4CliMultiple, Legacy) {
  const std::string X = "tmp-lml";
  Steps(X, {"-l"});
  if (HasFatalFailure()) return;
  // compress multiple files, one of which is absent (must fail)
  Remove(X + "-concat2.lz4");
  FAILS(Lz4({"-f", "-l", "-m", X + "-concat1", "notHere-legacy", X + "-concat2"}));
  EXPECT_TRUE(Exists(X + "-concat2.lz4"));  // notHere was a non-blocking error
}

// ---------------------------------------------------------------------------
// test-lz4-opt-parser.sh: Lz4CliRoundTrip above.

// ---------------------------------------------------------------------------
// test-lz4-skippable.sh (FPREFIX tmp-lsk)

std::string GoldenSkip() {
  std::string s;
  FILE* f = std::fopen(LZ4_GOLDEN_SKIP_PATH, "rb");
  if (!f) return s;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  std::fclose(f);
  return s;
}

TEST_F(Lz4Cli, SkippableFrames) {
  const std::string skip = GoldenSkip();
  ASSERT_FALSE(skip.empty()) << LZ4_GOLDEN_SKIP_PATH;
  ASSERT_EQ(mkdir(P("goldenSamples").c_str(), 0755), 0);
  Write("goldenSamples/skip.bin", skip);
  OK(Lz4({"-dc", "goldenSamples/skip.bin"}));
  OK(Lz4({"-dc"}, From("goldenSamples/skip.bin")));
  OK(Lz4To("tmp-lsk.lz4", {"-c"}, Pipe("Hello from Valid Frame!\n")));
  OK(Lz4({"-dc"}, Pipe(skip + Read("tmp-lsk.lz4") + skip)));
}

// ---------------------------------------------------------------------------
// test-lz4-sparse.sh (FPREFIX tmp-tls). The `ls -ls` lines only print block
// usage and are not ported.

class Lz4CliSparse : public Lz4Cli {};

TEST_F(Lz4CliSparse, BlockSizes) {  // L15-25
  DatagenTo("tmp-tlsdg5M", {"-g5M", "-P100"});
  for (const char* b : {"4", "5", "6", "7"}) {
    Result c = Lz4({std::string("-B") + b + "D", "tmp-tlsdg5M", "-c"});
    OK(c);
    const std::string out = std::string("tmp-tlscB") + b;
    OK(Lz4To(out, {"-dv", "--sparse"}, Pipe(c.out)));
    EXPECT_EQ(Read("tmp-tlsdg5M"), Read(out)) << out;
  }
  Result c = Lz4({"tmp-tlsdg5M", "-c"});
  OK(c);
  OK(Lz4To("tmp-tlsnosparse", {"-dv", "--no-sparse"}, Pipe(c.out)));
  EXPECT_EQ(Read("tmp-tlsdg5M"), Read("tmp-tlsnosparse"));
}

TEST_F(Lz4CliSparse, OddSize) {  // L27-28: non-full last block
  std::string d = Datagen({"-s1", "-g1200007", "-P100"});
  Result c = Lz4({}, Pipe(d));
  OK(c);
  OK(Lz4To("tmp-tlsodd", {"-dv", "--sparse"}, Pipe(c.out)));
  EXPECT_EQ(Datagen({"-s1", "-g1200007", "-P100"}), Read("tmp-tlsodd"));
}

TEST_F(Lz4CliSparse, PipesToConsole) {  // L32-34
  Result c = Lz4({}, Pipe("Hello World 1 !\n"));
  OK(c);
  OK(Lz4({"-d", "-c"}, Pipe(c.out)));
  c = Lz4({}, Pipe("Hello World 2 !\n"));
  OK(c);
  OK(Lz4({"-d"}, Pipe(c.out)));  // | cat
  c = Lz4({"--no-frame-crc"}, Pipe("Hello World 3 !\n"));
  OK(c);
  OK(Lz4({"-d", "-c"}, Pipe(c.out)));
}

TEST_F(Lz4CliSparse, AppendToOutput) {  // L36-42
  DatagenTo("tmp-tlsdg1M", {"-P100", "-g1M"});
  Write("tmp-tls2M", Read("tmp-tlsdg1M") + Read("tmp-tlsdg1M"));
  OK(Lz4({"-B5", "-v", "tmp-tlsdg1M", "tmp-tlsc"}));
  OK(Lz4({"-d", "-v", "tmp-tlsc", "tmp-tlsr"}));
  OK(Lz4To("tmp-tlsr", {"-d", "-v", "tmp-tlsc", "-c"}, {}, "", /*append=*/true));
  EXPECT_EQ(Read("tmp-tls2M"), Read("tmp-tlsr"));
}

// ---------------------------------------------------------------------------
// test-lz4-testmode.sh (FPREFIX tmp-ltm)

class Lz4CliTestMode : public Lz4Cli {};

TEST_F(Lz4CliTestMode, BenchmarkMode) {  // L15-19
  OK(Lz4({"-bi0"}));
  DatagenTo("tmp-ltm", {});
  OK(Lz4To("tmp-ltm.lz4", {"-f", "tmp-ltm", "-c"}));
  OK(Lz4({"-bdi0", "tmp-ltm.lz4"}));            // decode-only mode
  OK(Lz4({"-bdi0", "--no-crc", "tmp-ltm.lz4"}));  // decode-only mode
}

TEST_F(Lz4CliTestMode, RejectsUncompressedInput) {  // L21-22
  std::string d = Datagen({});
  FAILS(Lz4({"-t"}, Pipe(d)));
  FAILS(Lz4({"-tf"}, Pipe(d)));
}

TEST_F(Lz4CliTestMode, PassThrough) {  // L24-32
  Write("tmp-ltm2.lz4", "Why hello there \n");
  FAILS(Lz4To("tmp-ltm-trash", {"-f", "tmp-ltm2.lz4"}));
  std::string d = Datagen({});
  FAILS(Lz4To("tmp-ltm-trash", {"-dc"}, Pipe(d)));
  FAILS(Lz4To("tmp-ltm-trash", {"-df"}, Pipe(d)));
  OK(Lz4To("tmp-ltm-trash", {"-dcf"}, Pipe(d)));
  Write("tmp-ltm1", "Hello World !\n");
  OK(Lz4({"-dcf", "tmp-ltm1"}));
  Write("tmp-ltm2", "from underground...\n");
  OK(Lz4({"-dcfm", "tmp-ltm1", "tmp-ltm2"}));
}

TEST_F(Lz4CliTestMode, MissingSourceFailsCleanly) {  // L34-37
  FAILS(Lz4({"file-does-not-exist"}));
  FAILS(Lz4({"-f", "file-does-not-exist"}));
  FAILS(Lz4({"-t", "file-does-not-exist"}));
  FAILS(Lz4({"-fm", "file1-dne", "file2-dne"}));
}

// ---------------------------------------------------------------------------
// test_custom_block_sizes.sh: two copies of a 12,345,678-byte file, each
// compressed with -B<size>, concatenated, and checked by checkFrame.

struct BlockSize {
  long size;     // -B<size> given to lz4
  long check;    // -B<size> given to checkFrame
  int id;        // -b<id> given to checkFrame
};

void PrintTo(const BlockSize& b, std::ostream* os) { *os << "-B" << b.size; }

class Lz4CliBlockSize : public Lz4Cli, public ::testing::WithParamInterface<BlockSize> {};

TEST_P(Lz4CliBlockSize, ConcatenatedFrames) {
  const BlockSize& p = GetParam();
  const std::string data = Datagen({"-g12345678"});
  Write("tmp-cbs1", data);
  Write("tmp-cbs2", data);
  const std::string B = "-B" + std::to_string(p.size);
  OK(Lz4({"-f", B, "tmp-cbs1"}));
  OK(Lz4({"-f", B, "tmp-cbs2"}));
  Write("tmp-cbs.lz4", Read("tmp-cbs1.lz4") + Read("tmp-cbs2.lz4"));
  Result r = CheckFrame(
      {"-B" + std::to_string(p.check), "-b" + std::to_string(p.id), "tmp-cbs.lz4"});
  EXPECT_TRUE(r.exited(0)) << r.describe() << "\n" << r.out << r.err;
}

const BlockSize kBlockSizes[] = {
    {32, 32, 4},           {65535, 65535, 4},     {65536, 65536, 4},
    {65537, 65537, 5},     {262143, 262143, 5},   {262144, 262144, 5},
    {262145, 262145, 6},   {1048575, 1048575, 6}, {1048576, 1048576, 6},
    {1048577, 1048577, 7}, {4194303, 4194303, 7}, {4194304, 4194304, 7},
    {4194305, 4194304, 7}, {10485760, 4194304, 7},
};

INSTANTIATE_TEST_SUITE_P(, Lz4CliBlockSize, ::testing::ValuesIn(kBlockSizes),
                         [](const ::testing::TestParamInfo<BlockSize>& i) {
                           return "B" + std::to_string(i.param.size);
                         });

TEST_F(Lz4Cli, BlockSize31IsRejected) {
  Write("tmp-cbs1", Datagen({"-g12345678"}));
  FAILS(Lz4({"-f", "-B31", "tmp-cbs1"}));
}

// ---------------------------------------------------------------------------
// test-lz4-list.py: `lz4 --list` of single-frame, two-frame and concatenated
// files, checked against the sizes of the files.

constexpr long kMiB = 1048576;
const int kListSizes[] = {3, 11};

std::string ToHuman(double size) {
  const char* units[] = {"", "K", "M", "G", "T", "P", "E", "Z", "Y"};
  const char* unit = "";
  for (const char* u : units) {
    unit = u;
    if (size < 1024.0) break;
    size /= 1024.0;
  }
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.2f%s", size, unit);
  return buf;
}

std::string Percent(double num, double den) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.2f%%", num / den * 100);
  return buf;
}

std::vector<std::string> Split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t b = 0;
  for (size_t i = 0; i <= s.size(); i++) {
    if (i == s.size() || s[i] == sep) {
      out.push_back(s.substr(b, i - b));
      b = i + 1;
    }
  }
  if (!out.empty() && out.back().empty()) out.pop_back();  // Python splitlines()
  return out;
}

std::vector<std::string> Words(const std::string& s) {
  std::vector<std::string> w;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
    size_t b = i;
    while (i < s.size() && !std::isspace((unsigned char)s[i])) i++;
    if (i > b) w.push_back(s.substr(b, i - b));
  }
  return w;
}

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

// Fixed pseudo-random bytes (splitmix64) in place of os.urandom.
std::string FixedBytes(size_t n, uint64_t seed) {
  std::string s;
  s.reserve(n + 8);
  uint64_t x = seed;
  while (s.size() < n) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    z ^= z >> 31;
    for (int k = 0; k < 8; k++) s.push_back((char)(z >> (8 * k)));
  }
  s.resize(n);
  return s;
}

struct ListRow {  // one row of `lz4 --list -m FILE`
  std::string line, frames, type, block, compressed, uncompressed, ratio, filename;
  long exp_unc_size = 0, exp_comp_size = 0;
};

class Lz4CliList : public Lz4Cli {
 protected:
  void SetUp() override {
    Lz4Cli::SetUp();
    ASSERT_NO_FATAL_FAILURE(GenerateFiles());
  }

  long Size(const std::string& name) {
    struct stat st;
    return stat(P(name).c_str(), &st) == 0 ? (long)st.st_size : -1;
  }

  void GenerateFiles() {
    for (int i : kListSizes) {
      const std::string filename = "test_list_" + std::to_string(i) + "M";
      // datagen(): the first half sparse (zeros), the second half random.
      const long size = i * kMiB;
      Write(filename, std::string(size - size / 2, '\0') + FixedBytes(size / 2, 1000 + i));
      for (const char* j : {"--content-size", "-BI", "-BD", "-BX", "--no-frame-crc"})
        OK(Lz4({j, filename, filename + "-lz4f-1f" + j + ".lz4"}));
      // skippable frame
      const uint32_t skipsize = i * 1024;
      std::string skip = {80, 42, 77, 24};
      for (int k = 0; k < 4; k++) skip += (char)(skipsize >> (8 * k));
      Write(filename + "-skip-1f.lz4", skip + FixedBytes(skipsize, 2000 + i));
      // legacy frame
      OK(Lz4({"-l", filename, filename + "-legc-1f.lz4"}));
    }
    std::string two;
    for (const std::string& f : Glob("test_list_", "-lz4f-1f--content-size.lz4")) two += Read(f);
    Write("test_list_14M-lz4f-2f--content-size.lz4", two);
    std::string all;
    for (const std::string& f : Glob("test_list_", ".lz4")) all += Read(f);
    Write("test_list_concat-all.lz4", all);
  }

  // TestNonVerbose.setUpClass
  std::vector<ListRow> NonVerbose() {
    std::vector<ListRow> rows;
    for (const std::string& f : Glob("test_list_", ".lz4")) {
      Result r = Lz4({"--list", "-m", f});
      EXPECT_TRUE(r.exited(0)) << r.describe() << r.err;
      std::vector<std::string> lines = Split(r.out, '\n');
      for (size_t i = 1; i < lines.size(); i++) {
        std::vector<std::string> w = Words(lines[i]);
        if (w.size() != 7) {
          ADD_FAILURE() << "Unexpected line: " << lines[i];
          continue;
        }
        ListRow row{lines[i], w[0], w[1], w[2], w[3], w[4], w[5], w[6]};
        if (Has(row.filename, "concat-all") || Has(row.filename, "2f--content-size")) {
          for (int s : kListSizes) row.exp_unc_size += Size("test_list_" + std::to_string(s) + "M");
        } else {
          row.exp_unc_size = Size(row.filename.substr(0, row.filename.find('-')));
        }
        row.exp_comp_size = Size(row.filename);
        rows.push_back(row);
      }
    }
    EXPECT_FALSE(rows.empty());
    return rows;
  }

  struct Frame {
    std::string line, frame, type, block, checksum, compressed, uncompressed, ratio;
  };
  // TestVerbose.setUpClass: the frames of test_list_concat-all.lz4, and the
  // file that each frame came from.
  void Verbose(std::vector<Frame>* frames, std::vector<std::string>* file_frame_map) {
    std::vector<std::string> two = Glob("test_list_", "M-lz4f-2f--content-size.lz4");
    ASSERT_EQ(two.size(), 1u);
    Result r = Lz4({"--list", "-m", "-v", "test_list_concat-all.lz4", two[0]});
    OK(r);
    std::vector<std::string> lines = Split(r.out, '\n');
    // The block of test_list_concat-all.lz4: its name line, a header, then
    // one line per frame up to an empty line.
    size_t i = 0;
    while (i < lines.size() && lines[i].rfind("test_list_concat-all", 0) != 0) i++;
    ASSERT_LT(i, lines.size()) << r.out;
    for (i += 2; i < lines.size() && !lines[i].empty(); i++) {
      std::vector<std::string> w = Words(lines[i]);
      w.resize(7);
      frames->push_back({lines[i], w[0], w[1], w[2], w[3], w[4], w[5], w[6]});
    }
    // test_list_[!concat]*.lz4, with the two-frame file listed twice.
    for (const std::string& f : Glob("test_list_", ".lz4")) {
      if (std::strchr("concat", f[std::strlen("test_list_")])) continue;
      file_frame_map->push_back(f);
      if (Has(f, "2f--content-size")) file_frame_map->push_back(f);
    }
    ASSERT_EQ(frames->size(), file_frame_map->size()) << r.out;
  }
};

TEST_F(Lz4CliList, NonVerboseFrames) {
  std::vector<ListRow> rows = NonVerbose();
  int all_concat_frames = 0;
  const ListRow* concat = nullptr;
  for (const ListRow& row : rows) {
    if (Has(row.filename, "concat-all")) {
      concat = &row;
    } else if (Has(row.filename, "2f--content-size")) {
      EXPECT_EQ(row.frames, "2") << row.line;
      all_concat_frames += 2;
    } else {
      EXPECT_EQ(row.frames, "1") << row.line;
      all_concat_frames += 1;
    }
  }
  ASSERT_NE(concat, nullptr) << "Couldn't find concat-all file index.";
  EXPECT_EQ(concat->frames, std::to_string(all_concat_frames)) << concat->line;
}

TEST_F(Lz4CliList, NonVerboseFrameTypes) {
  for (const ListRow& row : NonVerbose()) {
    if (Has(row.filename, "-lz4f-"))
      EXPECT_EQ(row.type, "LZ4Frame") << row.line;
    else if (Has(row.filename, "-legc-"))
      EXPECT_EQ(row.type, "LegacyFrame") << row.line;
    else if (Has(row.filename, "-skip-"))
      EXPECT_EQ(row.type, "SkippableFrame") << row.line;
  }
}

TEST_F(Lz4CliList, NonVerboseCompressedSize) {
  for (const ListRow& row : NonVerbose())
    EXPECT_EQ(row.compressed, ToHuman((double)row.exp_comp_size)) << row.line;
}

TEST_F(Lz4CliList, NonVerboseRatio) {
  for (const ListRow& row : NonVerbose())
    if (Has(row.filename, "--content-size"))
      EXPECT_EQ(row.ratio, Percent((double)row.exp_comp_size, (double)row.exp_unc_size))
          << row.line;
}

TEST_F(Lz4CliList, NonVerboseUncompressedSize) {
  for (const ListRow& row : NonVerbose())
    if (Has(row.filename, "--content-size"))
      EXPECT_EQ(row.uncompressed, ToHuman((double)row.exp_unc_size)) << row.line;
}

TEST_F(Lz4CliList, VerboseFrameNumber) {
  std::vector<Frame> frames;
  std::vector<std::string> map;
  ASSERT_NO_FATAL_FAILURE(Verbose(&frames, &map));
  for (size_t i = 0; i < frames.size(); i++)
    EXPECT_EQ(frames[i].frame, std::to_string(i + 1)) << frames[i].line;
}

TEST_F(Lz4CliList, VerboseChecksum) {
  std::vector<Frame> frames;
  std::vector<std::string> map;
  ASSERT_NO_FATAL_FAILURE(Verbose(&frames, &map));
  for (size_t i = 0; i < frames.size(); i++)
    if (Has(map[i], "-lz4f-") && !Has(map[i], "--no-frame-crc"))
      EXPECT_EQ(frames[i].checksum, "XXH32") << frames[i].line;
}

TEST_F(Lz4CliList, VerboseUncompressed) {
  std::vector<Frame> frames;
  std::vector<std::string> map;
  ASSERT_NO_FATAL_FAILURE(Verbose(&frames, &map));
  for (size_t i = 0; i < frames.size(); i++) {
    const std::string& ffm = map[i];
    if (!Has(ffm, "-2f-") && Has(ffm, "--content-size")) {
      const size_t b = ffm.rfind('_') + 1;
      const long expected = std::stol(ffm.substr(b, ffm.find('M') - b)) * kMiB;
      EXPECT_EQ(frames[i].uncompressed, std::to_string(expected)) << frames[i].line;
    }
  }
}

TEST_F(Lz4CliList, VerboseRatio) {
  std::vector<Frame> frames;
  std::vector<std::string> map;
  ASSERT_NO_FATAL_FAILURE(Verbose(&frames, &map));
  for (size_t i = 0; i < frames.size(); i++)
    if (Has(map[i], "--content-size"))
      EXPECT_EQ(frames[i].ratio, Percent(std::stod(frames[i].compressed),
                                         std::stod(frames[i].uncompressed)))
          << frames[i].line;
}

}  // namespace

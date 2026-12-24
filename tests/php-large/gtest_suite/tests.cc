// Runs PHP's upstream .phpt tests against the php executable under test.
//
// A .phpt file is a PHP script (--FILE--) with its expected output (--EXPECT--,
// --EXPECTF--, or --EXPECTREGEX--) and optional settings (--INI--, --ARGS--,
// --ENV--, --STDIN--, --SKIPIF--, --CLEAN--, ...). PHP's own harness is
// run-tests.php, a PHP script. This suite does not use it: the harness would
// run on the executable under test, and a translation that cannot run it
// would then fail every test. This file is a small C++ harness that does what
// run-tests.php does for the tests that the suite selects:
//
//   * The test script is written next to the .phpt file and run as
//       php -n -d <run-tests ini overrides> -d <--INI--> -f test.php -- <--ARGS-->
//     by /bin/sh, with stdout and stderr in one stream (2>&1), in a working
//     directory that is the root of a scratch copy of the upstream test tree.
//   * If a signal ends php, "Termsig=<n>" is added to the output. The output is
//     trimmed and CRLF-normalized, then compared with --EXPECT-- (exact),
//     --EXPECTF-- (with the % wildcards of run-tests.php) or --EXPECTREGEX--.
//   * --SKIPIF-- is run first. The suite selects only tests that the reference
//     build runs, so a skip request from the executable under test is a failure,
//     and so is any other output than an "info" line.
//   * --CLEAN-- is run last. A test whose --CLEAN-- writes output fails.
//   * Before the first test, php runs a script that prints a line. If this
//     fails, every test of the process fails.
//   * Each test has its own time limit (see TestLimit()), so a hung test fails
//     alone and the other tests of the same process still run.
//
// The test list is tests.txt: gtest name, path relative to upstream/, and the
// seconds that the test's php runs take on the reference C build, separated
// by tabs.
#include <gtest/gtest.h>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include <harvest_bin.h>

namespace fs = std::filesystem;

namespace {

// ------------------------------------------------------------ string helpers

std::string PhpTrim(const std::string& s) {
  const char* ws = " \t\n\r\v";
  size_t b = 0, e = s.size();
  auto is_ws = [&](char c) { return c == '\0' || std::strchr(ws, c) != nullptr; };
  while (b < e && is_ws(s[b])) ++b;
  while (e > b && is_ws(s[e - 1])) --e;
  return s.substr(b, e - b);
}

std::string CrlfToLf(const std::string& s) {
  std::string r;
  r.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') continue;
    r += s[i];
  }
  return r;
}

std::string AddSlashes(const std::string& s) {
  std::string r;
  for (char c : s) {
    if (c == '\'' || c == '"' || c == '\\') r += '\\';
    if (c == '\0') {
      r += "\\0";
      continue;
    }
    r += c;
  }
  return r;
}

std::string ReplaceAll(std::string s, const std::string& from, const std::string& to) {
  if (from.empty()) return s;
  size_t p = 0;
  while ((p = s.find(from, p)) != std::string::npos) {
    s.replace(p, from.size(), to);
    p += to.size();
  }
  return s;
}

std::string ShellQuote(const std::string& s) {
  std::string r = "'";
  for (char c : s) {
    if (c == '\'') r += "'\\''";
    else r += c;
  }
  return r + "'";
}

// ---------------------------------------------------------------- phpt files

struct Phpt {
  std::map<std::string, std::string> sections;
  std::string error;  // nonempty: the test file cannot be used
  bool has(const std::string& n) const { return sections.count(n) != 0; }
  bool not_empty(const std::string& n) const {
    auto it = sections.find(n);
    return it != sections.end() && !it->second.empty() && it->second != "0";
  }
  const std::string& get(const std::string& n) const {
    static const std::string empty;
    auto it = sections.find(n);
    return it == sections.end() ? empty : it->second;
  }
};

const std::set<std::string> kAllowedSections = {
    "EXPECT", "EXPECTF", "EXPECTREGEX", "EXPECTREGEX_EXTERNAL", "EXPECT_EXTERNAL",
    "EXPECTF_EXTERNAL", "EXPECTHEADERS", "POST", "POST_RAW", "GZIP_POST", "DEFLATE_POST",
    "PUT", "GET", "COOKIE", "ARGS", "FILE", "FILEEOF", "FILE_EXTERNAL", "REDIRECTTEST",
    "CAPTURE_STDIO", "STDIN", "CGI", "PHPDBG", "INI", "ENV", "EXTENSIONS", "SKIPIF",
    "XFAIL", "XLEAK", "CLEAN", "CREDITS", "DESCRIPTION", "CONFLICTS",
    "WHITESPACE_SENSITIVE", "FLAKY", "TEST"};

bool is_section_marker(const std::string& line, std::string* name) {
  // run-tests.php: preg_match('/^--([_A-Z]+)--/', $line)
  if (line.size() < 5 || line[0] != '-' || line[1] != '-') return false;
  size_t i = 2;
  while (i < line.size() && (line[i] == '_' || (line[i] >= 'A' && line[i] <= 'Z'))) ++i;
  if (i == 2 || i + 1 >= line.size() + 0 || line[i] != '-' || line[i + 1] != '-') return false;
  *name = line.substr(2, i - 2);
  return true;
}

bool ReadFile(const std::string& path, std::string* data) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream o;
  o << in.rdbuf();
  *data = o.str();
  return true;
}

Phpt ParsePhpt(const std::string& path) {
  Phpt t;
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    t.error = "cannot open " + path;
    return t;
  }
  std::string line;
  if (!std::getline(in, line, '\n')) {
    t.error = "empty test";
    return t;
  }
  if (line.compare(0, 8, "--TEST--") != 0) {
    t.error = "tests must start with --TEST--";
    return t;
  }
  t.sections["TEST"] = "";
  std::string section = "TEST";
  bool secfile = false, secdone = false;
  std::string raw;
  while (true) {
    raw.clear();
    if (!std::getline(in, raw, '\n')) break;
    bool had_newline = !in.eof();
    std::string with_nl = raw + (had_newline ? "\n" : "");
    std::string name;
    if (is_section_marker(with_nl, &name)) {
      section = name;
      auto it = t.sections.find(section);
      if (it != t.sections.end() && !it->second.empty()) {
        t.error = "duplicated " + section + " section";
        return t;
      }
      if (!kAllowedSections.count(section)) {
        t.error = "unknown section " + section;
        return t;
      }
      t.sections[section] = "";
      secfile = section == "FILE" || section == "FILEEOF" || section == "FILE_EXTERNAL";
      secdone = false;
      continue;
    }
    if (!secdone) t.sections[section] += with_nl;
    if (secfile) {
      std::string l = with_nl;
      while (!l.empty() && std::isspace((unsigned char)l.back())) l.pop_back();
      if (l == "===DONE===") secdone = true;
    }
  }
  // FILEEOF: the file content without the final newline(s) (run-tests.php).
  if (t.has("FILEEOF")) {
    std::string f = t.sections["FILEEOF"];
    while (!f.empty() && (f.back() == '\n' || f.back() == '\r')) f.pop_back();
    t.sections["FILE"] = f;
    t.sections.erase("FILEEOF");
  }
  // X_EXTERNAL names a file of the test's directory that holds section X.
  for (const std::string name : {"FILE", "EXPECT", "EXPECTF", "EXPECTREGEX"}) {
    if (!t.has(name + "_EXTERNAL")) continue;
    const std::string file = fs::path(path).parent_path().string() + "/" +
                             PhpTrim(ReplaceAll(t.get(name + "_EXTERNAL"), "..", ""));
    if (!ReadFile(file, &t.sections[name])) {
      t.error = "cannot read " + file;
      return t;
    }
  }
  if (!t.has("FILE")) t.error = "no --FILE-- section";
  if (t.has("EXPECT") + t.has("EXPECTF") + t.has("EXPECTREGEX") != 1)
    t.error = "not one --EXPECT--, --EXPECTF-- or --EXPECTREGEX-- section";
  return t;
}

// ------------------------------------------------------- EXPECTF matching

// The tokens of an EXPECTF section: run-tests.php turns it into a regular
// expression (expectf_to_regex()). Here the wildcards are matched directly. A
// %r...%r part and an --EXPECTREGEX-- section are PCRE patterns, which
// PcreToEcma() rewrites for std::regex.
enum class Tok { Lit, S, SS, A, AA, W, I, D, X, F, C, Re };

struct Token {
  Tok type;
  std::string text;  // Lit: the literal; Re: the regular expression
};

// Rewrites a PCRE pattern, matched with the modifier /s, as an ECMAScript
// pattern: `.` matches every character, `{` that starts no quantifier is a
// literal, `\0` is the NUL byte, and an escaped character that has no special
// meaning is that character. Other syntax that only PCRE has (possessive
// quantifiers, (?i), \R, \h, ...) is not handled: no listed test uses it.
std::string PcreToEcma(const std::string& p) {
  std::string r;
  bool in_class = false;
  for (size_t i = 0; i < p.size(); ++i) {
    const char c = p[i];
    if (c == '\0') {
      r += "\\x00";
    } else if (c == '\\' && i + 1 < p.size()) {
      const char e = p[++i];
      if (e == '0') r += "\\x00";
      else if (std::strchr("dDwWsSbBnrtfvx123456789^$\\.*+?()[]{}|/-", e)) r += {'\\', e};
      else r += e;
    } else if (in_class) {
      if (c == ']') in_class = false;
      r += c;
    } else if (c == '[') {
      in_class = true;
      r += c;
    } else if (c == '.') {
      r += "[\\s\\S]";
    } else if (c == '{') {
      size_t k = i + 1;
      while (k < p.size() && (std::isdigit((unsigned char)p[k]) || p[k] == ',')) ++k;
      const bool quantifier = k < p.size() && p[k] == '}' && std::isdigit((unsigned char)p[i + 1]);
      if (quantifier) r += p.substr(i, k - i + 1), i = k;
      else r += "\\{";
    } else if (c == '}') {
      r += "\\}";
    } else {
      r += c;
    }
  }
  return r;
}

// The wildcards of run-tests.php as patterns, for a wildcard in a %r...%r part.
std::string WildcardsToRegex(const std::string& s) {
  static const std::map<char, std::string> kPatterns = {
      {'e', "\\/"}, {'s', "[^\\r\\n]+"}, {'S', "[^\\r\\n]*"}, {'a', ".+?"}, {'A', ".*?"},
      {'w', "\\s*"}, {'i', "[+-]?\\d+"}, {'d', "\\d+"}, {'x', "[0-9a-fA-F]+"},
      {'f', "[+-]?(?:\\d+|(?=\\.\\d))(?:\\.\\d+)?(?:[Ee][+-]?\\d+)?"}, {'c', "."},
      {'0', "\\x00"}};
  std::string r;
  for (size_t i = 0; i < s.size(); ++i) {
    auto it = s[i] == '%' && i + 1 < s.size() ? kPatterns.find(s[i + 1]) : kPatterns.end();
    if (it != kPatterns.end()) r += it->second, ++i;
    else r += s[i];
  }
  return r;
}

std::vector<Token> TokenizeExpectf(const std::string& wanted) {
  std::vector<Token> toks;
  std::string lit;
  auto flush = [&]() {
    if (!lit.empty()) toks.push_back({Tok::Lit, lit});
    lit.clear();
  };
  size_t i = 0, n = wanted.size();
  bool balanced = true;  // false: an opening %r without an end was found
  while (i < n) {
    if (balanced && wanted[i] == '%' && i + 1 < n && wanted[i + 1] == 'r') {
      size_t end = wanted.find("%r", i + 2);
      if (end != std::string::npos) {
        flush();
        const std::string re = wanted.substr(i + 2, end - i - 2);
        if (re == "(.+?)") toks.push_back({Tok::A, ""});
        else if (re == "(.*?)") toks.push_back({Tok::AA, ""});
        else toks.push_back({Tok::Re, PcreToEcma(WildcardsToRegex(re))});
        i = end + 2;
        continue;
      }
      // An opening %r without an end is literal text.
      balanced = false;
    }
    if (wanted[i] == '%' && i + 1 < n) {
      char c = wanted[i + 1];
      Tok t;
      bool known = true;
      switch (c) {
        case 's': t = Tok::S; break;
        case 'S': t = Tok::SS; break;
        case 'a': t = Tok::A; break;
        case 'A': t = Tok::AA; break;
        case 'w': t = Tok::W; break;
        case 'i': t = Tok::I; break;
        case 'd': t = Tok::D; break;
        case 'x': t = Tok::X; break;
        case 'f': t = Tok::F; break;
        case 'c': t = Tok::C; break;
        case 'e': lit += '/'; i += 2; continue;
        case '0': lit += '\0'; i += 2; continue;
        default: known = false; t = Tok::Lit;
      }
      if (known) {
        flush();
        toks.push_back({t, ""});
        i += 2;
        continue;
      }
    }
    lit += wanted[i++];
  }
  flush();
  return toks;
}

// regex: [+-]?(?:\d+|(?=\.\d))(?:\.\d+)?(?:[Ee][+-]?\d+)?  (full match)
bool IsFloatToken(const char* s, size_t n) {
  size_t i = 0;
  auto digit = [&](size_t k) { return k < n && s[k] >= '0' && s[k] <= '9'; };
  if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
  if (digit(i)) {
    while (digit(i)) ++i;
  } else if (!(i < n && s[i] == '.' && digit(i + 1))) {
    return false;
  }
  if (i < n && s[i] == '.' && digit(i + 1)) {
    ++i;
    while (digit(i)) ++i;
  }
  if (i < n && (s[i] == 'e' || s[i] == 'E')) {
    size_t k = i + 1;
    if (k < n && (s[k] == '+' || s[k] == '-')) ++k;
    if (digit(k)) {
      while (digit(k)) ++k;
      i = k;
    }
  }
  return i == n;
}

class ExpectfMatcher {
 public:
  ExpectfMatcher(const std::vector<Token>& toks, const std::string& text)
      : toks_(toks), s_(text) {}
  bool Match() { return Rec(0, 0); }

 private:
  bool Rec(size_t ti, size_t p) {
    if (ti == toks_.size()) return p == s_.size();
    uint64_t key = (uint64_t)ti * (s_.size() + 1) + p;
    if (failed_.count(key)) return false;
    const Token& t = toks_[ti];
    const size_t n = s_.size();
    bool ok = false;
    auto run = [&](auto pred) {
      size_t k = 0;
      while (p + k < n && pred(s_[p + k])) ++k;
      return k;
    };
    auto try_lengths = [&](size_t max_len, size_t min_len) {
      for (size_t l = max_len + 1; l-- > min_len;) {
        if (Rec(ti + 1, p + l)) return true;
        if (l == 0) break;
      }
      return false;
    };
    switch (t.type) {
      case Tok::Lit:
        ok = s_.compare(p, t.text.size(), t.text) == 0 && p + t.text.size() <= n &&
             Rec(ti + 1, p + t.text.size());
        break;
      case Tok::S: {
        size_t k = run([](char c) { return c != '\r' && c != '\n'; });
        ok = k >= 1 && try_lengths(k, 1);
        break;
      }
      case Tok::SS: {
        size_t k = run([](char c) { return c != '\r' && c != '\n'; });
        ok = try_lengths(k, 0);
        break;
      }
      case Tok::A: ok = n - p >= 1 && try_lengths(n - p, 1); break;
      case Tok::AA: ok = try_lengths(n - p, 0); break;
      case Tok::W: {
        size_t k = run([](char c) { return c == ' ' || (c >= '\t' && c <= '\r'); });
        ok = try_lengths(k, 0);
        break;
      }
      case Tok::D: {
        size_t k = run([](char c) { return c >= '0' && c <= '9'; });
        ok = k >= 1 && try_lengths(k, 1);
        break;
      }
      case Tok::X: {
        size_t k = run([](char c) { return std::isxdigit((unsigned char)c) != 0; });
        ok = k >= 1 && try_lengths(k, 1);
        break;
      }
      case Tok::I: {
        size_t sign = (p < n && (s_[p] == '+' || s_[p] == '-')) ? 1 : 0;
        size_t d = 0;
        while (p + sign + d < n && s_[p + sign + d] >= '0' && s_[p + sign + d] <= '9') ++d;
        ok = d >= 1 && try_lengths(sign + d, sign + 1);
        break;
      }
      case Tok::F: {
        for (size_t l = std::min<size_t>(n - p, 64); l >= 1 && !ok; --l)
          if (IsFloatToken(s_.data() + p, l) && Rec(ti + 1, p + l)) ok = true;
        break;
      }
      case Tok::C: ok = p < n && Rec(ti + 1, p + 1); break;
      case Tok::Re: {
        const std::regex re("(?:" + t.text + ")", std::regex::ECMAScript);
        for (size_t l = std::min<size_t>(n - p, 4096) + 1; l-- > 0 && !ok;) {
          std::string sub = s_.substr(p, l);
          if (std::regex_match(sub, re) && Rec(ti + 1, p + l)) ok = true;
        }
        break;
      }
    }
    if (!ok) failed_.insert(key);
    return ok;
  }

  const std::vector<Token>& toks_;
  const std::string& s_;
  std::unordered_set<uint64_t> failed_;
};

// Calls `match` in a child process, and returns false if the child does not
// report a match in 20 seconds. The recursion of std::regex can use up the
// stack, and a match against a large wrong output can take much time and
// memory: only this test must fail then, not the whole process.
template <typename F>
bool MatchInChild(F match) {
  pid_t pid = fork();
  if (pid == 0) {
    struct rlimit core = {0, 0}, mem = {(rlim_t)2 << 30, (rlim_t)2 << 30};
    setrlimit(RLIMIT_CORE, &core);
    setrlimit(RLIMIT_AS, &mem);
    signal(SIGALRM, SIG_DFL);
    alarm(20);
    bool ok = false;
    try {
      ok = match();
    } catch (const std::exception&) {  // regex_error, bad_alloc: no match
    }
    _exit(ok ? 0 : 1);
  }
  int status = -1;
  if (pid > 0)
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
  return pid > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// run-tests.php: preg_match('/^' . $wanted_re . '$/s', $output).
bool MatchExpectf(const std::string& wanted, const std::string& output) {
  const std::vector<Token> toks = TokenizeExpectf(wanted);
  auto match = [&]() { return ExpectfMatcher(toks, output).Match(); };
  const bool regex = std::any_of(toks.begin(), toks.end(),
                                 [](const Token& t) { return t.type == Tok::Re; });
  return regex || output.size() > (256u << 10) ? MatchInChild(match) : match();
}

bool MatchRegex(const std::string& wanted, const std::string& output) {
  return MatchInChild([&]() {
    return std::regex_search(output,
                             std::regex("^" + PcreToEcma(wanted) + "$", std::regex::ECMAScript));
  });
}

// -------------------------------------------------------- running processes

struct ProcResult {
  std::string out;
  int status = -1;
  bool timed_out = false;
};

using Clock = std::chrono::steady_clock;

double SecsUntil(Clock::time_point t) {
  return std::chrono::duration<double>(t - Clock::now()).count();
}

// Runs `sh -c cmd` in `cwd` with the given environment and reads its stdout
// (and its stderr, if `cmd` sends it there with 2>&1). As in run-tests.php, a
// signal that ends the command adds a Termsig line to the output. The process
// group is killed at `deadline`.
ProcResult RunShell(const std::string& cmd, const std::string& cwd,
                    const std::map<std::string, std::string>& env,
                    const std::string* stdin_data, Clock::time_point deadline) {
  ProcResult r;
  if (SecsUntil(deadline) <= 0) {
    r.timed_out = true;
    return r;
  }
  int outp[2], inp[2];
  if (pipe(outp) != 0 || pipe(inp) != 0) return r;
  pid_t pid = fork();
  if (pid == 0) {
    setpgid(0, 0);
    signal(SIGPIPE, SIG_DFL);  // main() ignores it
    dup2(inp[0], 0);
    dup2(outp[1], 1);
    int null = open("/dev/null", O_WRONLY);
    dup2(null, 2);
    if (null > 2) close(null);
    for (int fd : {inp[0], inp[1], outp[0], outp[1]}) close(fd);
    if (chdir(cwd.c_str()) != 0) _exit(126);
    clearenv();
    for (auto& kv : env) setenv(kv.first.c_str(), kv.second.c_str(), 1);
    execl("/bin/sh", "sh", "-c", cmd.c_str(), (char*)nullptr);
    _exit(127);
  }
  setpgid(pid, pid);
  close(inp[0]);
  close(outp[1]);
  if (stdin_data && !stdin_data->empty()) {
    size_t off = 0;
    fcntl(inp[1], F_SETFL, O_NONBLOCK);
    // Test input is small; write it at once (a pipe holds 64 KiB).
    while (off < stdin_data->size()) {
      ssize_t w = write(inp[1], stdin_data->data() + off, stdin_data->size() - off);
      if (w <= 0) break;
      off += (size_t)w;
    }
  }
  close(inp[1]);
  char buf[65536];
  while (true) {
    double left = SecsUntil(deadline);
    if (left <= 0) {
      r.timed_out = true;
      kill(-pid, SIGKILL);
      break;
    }
    struct pollfd pfd = {outp[0], POLLIN, 0};
    int pr = poll(&pfd, 1, (int)std::min(100.0, std::ceil(left * 1000)));
    if (pr > 0) {
      ssize_t n = read(outp[0], buf, sizeof buf);
      if (n > 0) {
        r.out.append(buf, (size_t)n);
        if (r.out.size() > (64u << 20)) {  // runaway output
          kill(-pid, SIGKILL);
          break;
        }
      } else if (n == 0) {
        break;
      }
    }
  }
  // Drain what is left (the child may have exited after the last read).
  fcntl(outp[0], F_SETFL, O_NONBLOCK);
  ssize_t n;
  while ((n = read(outp[0], buf, sizeof buf)) > 0) r.out.append(buf, (size_t)n);
  close(outp[0]);
  waitpid(pid, &r.status, 0);
  kill(-pid, SIGKILL);  // anything the test left in its process group
  const int code = WIFEXITED(r.status) ? WEXITSTATUS(r.status) : 0;
  const int sig = WIFSIGNALED(r.status) ? WTERMSIG(r.status)
                  : code > 128 && code < 160 ? code - 128 : 0;
  if (sig != 0) r.out += "\nTermsig=" + std::to_string(sig) + "\n";
  return r;
}

// ----------------------------------------------------------- the scratch tree

// The test directory of a test: tests, Zend/tests or ext/<name>/tests.
std::string RootOf(const std::string& rel) {
  if (rel.compare(0, 6, "tests/") == 0) return "tests";
  size_t p = rel.find("/tests/");
  return p == std::string::npos ? "" : rel.substr(0, p + 6);
}

class Scratch {
 public:
  static Scratch& Get() {
    static Scratch s;
    return s;
  }
  const std::string& root() const { return root_; }
  const std::string& tmp() const { return tmp_; }
  void EnsureRoot(const std::string& rel_test_path) {
    const std::string root = RootOf(rel_test_path);
    ASSERT_NE(root, "") << "not in a test directory: " << rel_test_path;
    if (copied_.insert(root).second) Copy(root);
  }

 private:
  void Copy(const std::string& r) {
    std::error_code ec;
    fs::create_directories(fs::path(root_) / r, ec);
    fs::copy(fs::path(PHPT_UPSTREAM_DIR) / r, fs::path(root_) / r,
             fs::copy_options::recursive | fs::copy_options::copy_symlinks |
                 fs::copy_options::overwrite_existing,
             ec);
    ASSERT_FALSE(ec) << "cannot copy " << r << ": " << ec.message();
  }

  Scratch() {
    const char* base = std::getenv("HARVEST_TEST_TMPDIR");
    owned_ = !(base && *base);
    if (owned_) base = std::getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    std::string tmpl = std::string(base) + "/phpt-XXXXXX";
    std::vector<char> b(tmpl.begin(), tmpl.end());
    b.push_back('\0');
    if (!mkdtemp(b.data())) {
      fprintf(stderr, "harvest_gtest: cannot make %s: %s\n", b.data(), std::strerror(errno));
      std::exit(1);
    }
    const std::string dir = b.data();
    // The tests look for the tree as the PHP source root.
    root_ = dir + "/src";
    tmp_ = dir + "/tmp";
    fs::create_directories(root_);
    fs::create_directories(tmp_);
    base_ = dir;
  }
  ~Scratch() {
    // A scratch directory under HARVEST_TEST_TMPDIR belongs to the runner.
    if (owned_ && !base_.empty()) {
      std::error_code ec;
      fs::remove_all(base_, ec);
    }
  }
  std::string root_, tmp_, base_;
  bool owned_ = true;
  std::set<std::string> copied_;
};

// ---------------------------------------------------------------- time limits

// A test's limit is its time on the reference C build times the manifest's
// default_factor (PHPT_TIME_FACTOR, which CMakeLists.txt reads from
// manifest.json), and at least kMinTestSecs. It covers all php runs of the
// test (--SKIPIF--, --FILE--, --CLEAN--), except that --CLEAN-- always gets at
// least kMinTestSecs, also after a timeout, so the scratch tree is cleaned as
// run-tests.php does. A test without a recorded time (a list given by
// PHPT_LIST) gets the 60 seconds of run-tests.php.
constexpr double kMinTestSecs = 2.0;
constexpr double kNoBaselineSecs = 60.0;

// The runner gives the whole process HARVEST_TEST_SOFT_TIMEOUT_SECS, which
// the manifest's budgets make large enough for every test to use its whole
// limit. As a safety net, no test runs past that point less a margin, so the
// process always ends in time to write its report: a test that has no time
// left fails without a run.
const Clock::time_point kProcessStart = Clock::now();
constexpr double kProcessMarginSecs = 1.0;

Clock::time_point After(double secs) {
  return Clock::now() +
         std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(secs));
}

Clock::time_point ProcessDeadline() {
  const char* soft = std::getenv("HARVEST_TEST_SOFT_TIMEOUT_SECS");
  if (!soft || !*soft) return Clock::time_point::max();
  auto secs = std::chrono::duration<double>(std::atof(soft) - kProcessMarginSecs);
  return kProcessStart + std::chrono::duration_cast<Clock::duration>(secs);
}

double TestLimit(double c_secs) {
  if (c_secs < 0) return kNoBaselineSecs;
  return std::max(c_secs * PHPT_TIME_FACTOR, kMinTestSecs);
}

// ------------------------------------------------------------- one test run

// $ini_overwrites of run-tests.php 8.5.14.
const char* kIniOverwrites[] = {
    "output_handler=", "open_basedir=", "disable_functions=", "output_buffering=Off",
    "error_reporting=30719",  // E_ALL
    "fatal_error_backtraces=Off", "display_errors=1", "display_startup_errors=1",
    "log_errors=0", "html_errors=0", "track_errors=0", "report_zend_debug=0",
    "docref_root=", "docref_ext=.html", "error_prepend_string=", "error_append_string=",
    "auto_prepend_file=", "auto_append_file=",
    "ignore_repeated_errors=0", "precision=14", "serialize_precision=-1",
    "memory_limit=128M", "opcache.fast_shutdown=0", "opcache.file_update_protection=0",
    "opcache.revalidate_freq=0", "opcache.jit_hot_loop=1", "opcache.jit_hot_func=1",
    "opcache.jit_hot_return=1", "opcache.jit_hot_side_exit=1",
    "opcache.jit_max_root_traces=100000", "opcache.jit_max_side_traces=100000",
    "opcache.jit_max_exit_counters=100000", "opcache.protect_memory=1",
    "zend.assertions=1", "zend.exception_ignore_args=0",
    "zend.exception_string_param_max_len=15", "short_open_tag=0", "date.timezone=UTC"};

// settings2array + settings2params: later settings override earlier ones,
// extension/zend_extension accumulate. Values go through addslashes inside
// double quotes, as in run-tests.php.
struct IniSettings {
  std::vector<std::pair<std::string, std::string>> items;  // insertion order
  void Set(const std::string& name, const std::string& value) {
    const bool accumulates = name == "extension" || name == "zend_extension";
    for (auto& kv : items)
      if (kv.first == name && !accumulates) {
        kv.second = value;
        return;
      }
    items.emplace_back(name, value);
  }
  void AddLine(const std::string& line) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) return;
    Set(PhpTrim(line.substr(0, eq)), PhpTrim(line.substr(eq + 1)));
  }
  std::string Params() const {
    std::string s;
    for (auto& kv : items) s += " -d \"" + kv.first + "=" + AddSlashes(kv.second) + "\"";
    return s;
  }
};

std::vector<std::string> SplitLines(const std::string& s) {
  std::vector<std::string> r;
  std::string cur;
  for (char c : s) {
    if (c == '\n' || c == '\r') {
      if (!cur.empty()) r.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) r.push_back(cur);
  return r;
}

std::string Capped(const std::string& s) {
  const size_t kMax = 8192;
  if (s.size() <= kMax) return s;
  return s.substr(0, kMax) + "\n[... " + std::to_string(s.size() - kMax) + " more bytes]";
}

// The failure message of an output mismatch: where a literal comparison
// first differs, then the whole expected section and the whole output (each
// capped), since with --EXPECTF-- wildcards the first literal difference
// does not show where the match failed.
std::string MismatchReport(const std::string& want, const std::string& got) {
  size_t i = 0;
  while (i < want.size() && i < got.size() && want[i] == got[i]) ++i;
  std::ostringstream o;
  o << "first literal difference at byte " << i << " (expected " << want.size()
    << " bytes, got " << got.size() << ")\n--- expected section:\n"
    << Capped(want) << "\n--- actual output:\n"
    << Capped(got);
  return o.str();
}

// Whether the executable under test runs a script that prints a line. Some
// tests expect no output; an executable that cannot run must not pass them.
bool PhpRunsScripts() {
  const std::string file = Scratch::Get().root() + "/hello.php";
  std::ofstream(file, std::ios::binary) << "<?php echo 'hello, ', 6 * 7, \"\\n\";\n";
  const std::map<std::string, std::string> env = {{"PATH", "/usr/local/bin:/usr/bin:/bin"},
                                                  {"LC_ALL", "C"}};
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok; ++attempt)  // a loaded host can be slow
    ok = RunShell(ShellQuote(harvest_bin::path()) + " -n " + ShellQuote(file),
                  Scratch::Get().root(), env, nullptr, After(kMinTestSecs)).out == "hello, 42\n";
  std::error_code ec;
  fs::remove(file, ec);
  return ok;
}

void RunPhpt(const std::string& rel, double c_secs) {
  const Clock::time_point process_deadline = ProcessDeadline();
  ASSERT_GT(SecsUntil(process_deadline), 0)
      << "no time is left in this process for the test (HARVEST_TEST_SOFT_TIMEOUT_SECS)";
  static const bool php_runs = PhpRunsScripts();
  ASSERT_TRUE(php_runs) << "the executable under test does not run a script that prints a line";
  Scratch& sc = Scratch::Get();
  sc.EnsureRoot(rel);

  const double limit = TestLimit(c_secs);
  const double granted = std::min(limit, SecsUntil(process_deadline));
  const Clock::time_point deadline = std::min(After(limit), process_deadline);
  double php_secs = 0;  // time of the php runs, the quantity that the limit bounds
  auto run = [&](const std::string& cmd, const std::map<std::string, std::string>& env,
                 const std::string* stdin_data, Clock::time_point until) {
    auto t0 = Clock::now();
    ProcResult r = RunShell(cmd, sc.root(), env, stdin_data, until);
    php_secs += std::chrono::duration<double>(Clock::now() - t0).count();
    return r;
  };
  auto timeout_message = [&]() {
    std::ostringstream o;
    o << "the test did not finish in its time limit of " << limit << " s";
    if (granted < limit)
      o << " (cut to the " << granted
        << " s that were left in this process by HARVEST_TEST_SOFT_TIMEOUT_SECS)";
    return o.str();
  };

  const std::string phpt = sc.root() + "/" + rel;
  Phpt t = ParsePhpt(phpt);
  ASSERT_EQ(t.error, "") << "cannot use the test file";

  const std::string php = harvest_bin::path();
  const std::string dir = fs::path(phpt).parent_path().string();
  std::string base = fs::path(phpt).filename().string();
  base = base.substr(0, base.size() - 4);  // basename($file, 'phpt'): keeps the dot
  const std::string test_file = dir + "/" + base + "php";
  const std::string skip_file = dir + "/" + base + "skip.php";
  const std::string clean_file = dir + "/" + base + "clean.php";

  // The environment of run-tests.php, reduced to what tests use.
  std::map<std::string, std::string> env = {
      {"PATH", "/usr/local/bin:/usr/bin:/bin"},
      {"HOME", sc.tmp()},
      {"TMPDIR", sc.tmp()},
      {"TEMP", sc.tmp()},
      {"LC_ALL", "C"},
      {"TZ", ""},
      {"NO_INTERACTION", "1"},
      {"SKIP_ONLINE_TESTS", "1"},
      {"TEST_PHP_EXECUTABLE", php},
      {"TEST_PHP_EXECUTABLE_ESCAPED", ShellQuote(php)},
      {"TEST_PHP_SRCDIR", sc.root()},
      {"TEST_PHP_CGI_EXECUTABLE", ""},
      {"TEST_PHP_CGI_EXECUTABLE_ESCAPED", "''"},
      {"TEST_PHPDBG_EXECUTABLE", ""},
      {"TEST_PHPDBG_EXECUTABLE_ESCAPED", "''"},
      {"REDIRECT_STATUS", "1"},
      {"QUERY_STRING", ""},
      {"PATH_TRANSLATED", test_file},
      {"SCRIPT_FILENAME", test_file},
      {"REQUEST_METHOD", "GET"},
      {"CONTENT_TYPE", ""},
      {"CONTENT_LENGTH", ""},
      {"HTTP_COOKIE", ""}};
  if (t.not_empty("ENV")) {
    std::string e = ReplaceAll(t.get("ENV"), "{PWD}", dir);
    std::istringstream is(e);
    std::string l;
    while (std::getline(is, l)) {
      l = PhpTrim(l);
      size_t eq = l.find('=');
      if (eq != std::string::npos && eq > 0) env[l.substr(0, eq)] = l.substr(eq + 1);
    }
  }

  // run-tests.php starts the test with proc_open(), which does not pass
  // environment entries whose value is empty (so `emptyval=` in --ENV-- leaves
  // the variable unset). Do the same.
  for (auto it = env.begin(); it != env.end();) {
    if (it->second.empty()) it = env.erase(it);
    else ++it;
  }

  IniSettings ini;
  for (const char* o : kIniOverwrites) ini.AddLine(o);
  const std::string orig_ini_params = ini.Params();
  if (t.has("INI")) {
    std::string s = ReplaceAll(t.get("INI"), "{PWD}", dir);
    s = ReplaceAll(s, "{TMP}", sc.tmp());
    s = std::regex_replace(s, std::regex("\\{MAIL:(\\S+)\\}"), "tee $1 >/dev/null");
    ASSERT_EQ(s.find("{ENV:"), std::string::npos) << "--INI-- uses {ENV:}, which is not supported";
    for (auto& l : SplitLines(s)) ini.AddLine(l);
  }
  const std::string ini_params = ini.Params();
  env["TEST_PHP_EXTRA_ARGS"] = " -n " + ini_params;  // as run-tests.php: pass_options + ini

  const std::string php_q = ShellQuote(php);
  const std::string pass_options = " -n";
  const std::string unset = "unset REQUEST_METHOD; unset QUERY_STRING; unset PATH_TRANSLATED; "
                            "unset SCRIPT_FILENAME; ";

  // --SKIPIF--: the reference build runs this test, so a skip is a failure.
  if (t.not_empty("SKIPIF")) {
    {
      std::ofstream f(skip_file, std::ios::binary);
      f << t.get("SKIPIF");
    }
    std::string cmd = unset + php_q + pass_options + " -q" + orig_ini_params +
                      " -d display_errors=1 -d display_startup_errors=0 \"" + skip_file + "\"";
    ProcResult r = run(cmd, env, nullptr, deadline);
    std::error_code ec;
    fs::remove(skip_file, ec);
    ASSERT_FALSE(r.timed_out) << "--SKIPIF-- timed out: " << timeout_message();
    std::string o = PhpTrim(r.out);
    std::string lower = o.substr(0, 5);
    for (auto& c : lower) c = (char)std::tolower((unsigned char)c);
    ASSERT_FALSE(lower.compare(0, 4, "skip") == 0)
        << "--SKIPIF-- asks to skip this test, which the reference build runs: " << o;
    ASSERT_TRUE(o.empty() || lower.compare(0, 4, "info") == 0 || o.compare(0, 7, "nocache") == 0)
        << "invalid output of --SKIPIF--: " << Capped(o);
  }

  {
    std::ofstream f(test_file, std::ios::binary);
    f << t.get("FILE");
  }
  const std::string args = t.has("ARGS") ? " -- " + t.get("ARGS") : "";
  std::string cmd = php_q + pass_options + ini_params + " -f \"" + test_file + "\"" + args +
                    " 2>&1";
  std::string stdin_data = t.get("STDIN");
  ProcResult r = run(cmd, env, t.has("STDIN") ? &stdin_data : nullptr, deadline);

  ProcResult clean;
  if (t.not_empty("CLEAN")) {
    {
      std::ofstream f(clean_file, std::ios::binary);
      f << PhpTrim(t.get("CLEAN"));
    }
    clean = run(unset + php_q + pass_options + " -q" + orig_ini_params + " \"" + clean_file + "\"",
                env, nullptr, std::min(std::max(deadline, After(kMinTestSecs)), process_deadline));
    std::error_code ec;
    fs::remove(clean_file, ec);
  }
  {
    std::error_code ec;
    fs::remove(test_file, ec);
  }

  ::testing::Test::RecordProperty("php_seconds", std::to_string(php_secs));
  ASSERT_FALSE(r.timed_out) << timeout_message();
  const std::string output = CrlfToLf(PhpTrim(r.out));

  bool passed = false;
  std::string wanted;
  if (t.has("EXPECTF")) {
    wanted = CrlfToLf(PhpTrim(t.get("EXPECTF")));
    passed = MatchExpectf(wanted, output);
  } else if (t.has("EXPECTREGEX")) {
    wanted = CrlfToLf(PhpTrim(t.get("EXPECTREGEX")));
    passed = MatchRegex(wanted, output);
  } else {
    wanted = CrlfToLf(PhpTrim(t.get("EXPECT")));
    passed = output == wanted;
  }
  EXPECT_TRUE(passed) << MismatchReport(wanted, output);
  EXPECT_FALSE(clean.timed_out) << "--CLEAN-- did not finish in its time limit";
  EXPECT_TRUE(clean.out.empty() || clean.out == "0")
      << "--CLEAN-- writes output: " << Capped(clean.out);
}

// -------------------------------------------------------------------- list

struct Case {
  std::string name, path;
  double c_secs = -1;  // time on the reference C build; -1: not recorded
};

void PrintTo(const Case& c, std::ostream* os) { *os << c.path; }

std::vector<Case> LoadList() {
  const char* over = std::getenv("PHPT_LIST");
  std::ifstream in(over && *over ? over : PHPT_LIST_PATH);
  std::vector<Case> v;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    size_t tab = line.find('\t');
    if (tab == std::string::npos) continue;
    size_t tab2 = line.find('\t', tab + 1);
    Case c{line.substr(0, tab), line.substr(tab + 1, tab2 - tab - 1)};
    if (tab2 != std::string::npos) c.c_secs = std::atof(line.c_str() + tab2 + 1);
    v.push_back(c);
  }
  return v;
}

class Phpt_Test : public ::testing::TestWithParam<Case> {};

TEST_P(Phpt_Test, Run) { RunPhpt(GetParam().path, GetParam().c_secs); }

INSTANTIATE_TEST_SUITE_P(Upstream, Phpt_Test, ::testing::ValuesIn(LoadList()),
                         [](const ::testing::TestParamInfo<Case>& i) { return i.param.name; });

}  // namespace

// The list holds the tests that the reference build runs as a non-root user.
// As root, the tests that check file permissions skip, which fails them, so
// the suite does not run (or list its tests) as root.
int main(int argc, char** argv) {
  if (geteuid() == 0) {
    fprintf(stderr, "harvest_gtest: run the php-large suite as a non-root user: as root, "
                    "the tests that check file permissions skip and fail\n");
    return 1;
  }
  signal(SIGPIPE, SIG_IGN);  // a php that ends before it reads its --STDIN--
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

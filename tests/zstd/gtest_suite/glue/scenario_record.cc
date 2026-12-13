// See scenario_record.h for the design.
//
// This file is C++ but exports a plain C interface: the translation units that
// include the upstream test sources must stay C. Every entry point is noexcept
// and swallows exceptions, because unwinding through upstream's C frames would
// be undefined behaviour.
//
// Protocol: the processes of a recording run write lines to one pipe.
//   S <id>    scenario <id> starts (from the banner hook)
//   P <pid>   <pid> now runs the upstream function (after a fork or a resume)
//   X <code>  a checkpoint saw its child end inside the current scenario:
//             <code> > 0 is the signal, <code> <= 0 is minus the exit status
//   DONE <rc> the upstream function returned <rc>, outside any checkpoint
// The parent reads the pipe, stops a scenario that exceeds its time limit, and
// keeps the parsed record in process-local memory. Under the HARVEST harness,
// gtest_suite/manifest.json batches a recording test and its per-scenario
// tests into one process invocation; a separate standalone invocation
// records again.
#include "scenario_record.h"

#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace {

using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;

// The harness exports the timeout of the current invocation (from
// manifest.json) as HARVEST_TEST_SOFT_TIMEOUT_SECS; the recording stops there
// and keeps what it has. The fallback applies only to a run by hand.
constexpr std::chrono::seconds kStandaloneFallback{600};

// Exit statuses of the recording processes.
constexpr int kExitDone = 77;      // the upstream function returned 0
constexpr int kExitReturned = 78;  // it returned non-zero (`goto _output_error`)

// Write end of the pipe; valid only in the recording processes.
int g_pipe_wr = -1;
// This process runs after at least one resume point, so a checkpoint waits for it.
bool g_below_checkpoint = false;
// Resume units that a process of this run has entered. Shared by all processes
// of the run (MAP_SHARED), so that no unit runs twice: when a checkpoint
// continues after its unit and a later sibling checkpoint resumes again, units
// that already ran are skipped instead of being run a second time.
unsigned char* g_entered = nullptr;

using BodyFn = int (*)();
using LimitFn = double (*)(int);

void WriteLine(const char* fmt, ...) {
  if (g_pipe_wr < 0) return;
  char line[64];
  va_list ap;
  va_start(ap, fmt);
  const int len = vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  if (len > 0) {
    // Unbuffered: a crash right after this call must not lose the line.
    ssize_t ignored = write(g_pipe_wr, line, static_cast<size_t>(len));
    (void)ignored;
  }
}

bool StartsWith(std::string_view s, std::string_view prefix) {
  return s.substr(0, prefix.size()) == prefix;
}

std::optional<int> ParseInt(std::string_view s) {
  while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
  int value = 0;
  const auto* const first = s.data();
  const auto result = std::from_chars(first, first + s.size(), value);
  if (result.ec != std::errc{} || result.ptr == first) return std::nullopt;
  return value;
}

std::string HowItEnded(int code) {
  if (code > 0) {
    std::string s = "the run died on signal " + std::to_string(code);
    if (code == SIGABRT) s += " (an assert, abort() or a Rust panic)";
    if (code == SIGSEGV || code == SIGBUS) s += " (an invalid memory access)";
    return s;
  }
  if (-code == kExitReturned)
    return "a check failed (the upstream function returned non-zero)";
  return "a check failed (upstream exit status " + std::to_string(-code) + ")";
}

struct Record {
  std::array<sr_verdict_t, SR_MAX_SCENARIOS> verdicts{};
  std::array<std::string, SR_MAX_SCENARIOS> failures{};
};

// Parses the complete stream. `notes` are the parent's own reasons (a
// scenario it stopped at its time limit), which replace the code of the X line.
Record ParseRecord(const std::string& data, const std::map<int, std::string>& notes) {
  Record r;
  r.verdicts.fill(SR_NOT_REACHED);
  std::istringstream in(data);
  std::string line;
  std::optional<int> prev;
  auto fail = [&](int id, const std::string& why) {
    r.verdicts[id] = SR_FAILED;
    const auto n = notes.find(id);
    r.failures[id] = n != notes.end() ? n->second : why;
  };
  while (std::getline(in, line)) {
    const std::string_view v{line};
    if (StartsWith(v, "S ")) {
      if (prev) r.verdicts[*prev] = SR_PASSED;
      prev.reset();
      const auto id = ParseInt(v.substr(2));
      if (id && *id >= 0 && *id < SR_MAX_SCENARIOS) {
        fail(*id, "the recording run ended in this scenario");  // until it is closed
        prev = id;
      }
    } else if (StartsWith(v, "X ")) {
      if (prev) fail(*prev, HowItEnded(ParseInt(v.substr(2)).value_or(0)));
      prev.reset();
    } else if (StartsWith(v, "DONE")) {
      const int rc = ParseInt(v.substr(4)).value_or(1);
      if (prev) {
        if (rc == 0)
          r.verdicts[*prev] = SR_PASSED;
        else
          fail(*prev, "the upstream function returned " + std::to_string(rc));
      }
      prev.reset();
    }
  }
  return r;
}

Clock::duration ChildBudget() {
  if (const char* env = std::getenv("HARVEST_TEST_SOFT_TIMEOUT_SECS")) {
    if (const auto seconds = ParseInt(env)) return std::chrono::seconds{std::max(*seconds, 1)};
  }
  return kStandaloneFallback;
}

// Maintenance: with HARVEST_SCENARIO_TIMES=<file>, the parent appends
// "<tag> <id> <seconds>" for every scenario span it timed (id -1: the set-up).
// tools/scenario_times.py uses it on the C reference to set the time limits.
void AppendTimes(const char* tag, const std::map<int, double>& spans) {
  const char* path = std::getenv("HARVEST_SCENARIO_TIMES");
  if (path == nullptr || *path == '\0') return;
  if (FILE* f = std::fopen(path, "a")) {
    for (const auto& [id, s] : spans) std::fprintf(f, "%s %d %.4f\n", tag, id, s);
    std::fclose(f);
  }
}

// Reads the pipe until EOF. Times each scenario from its S line to the next
// line that ends it, and stops the current runner when the scenario exceeds
// its limit (its checkpoint then continues after it). At the deadline of the
// invocation it stops the whole process group.
void Drain(const char* tag, pid_t top, int rfd, LimitFn limit, std::string* out,
           std::map<int, std::string>* notes) {
  const auto deadline = Clock::now() + ChildBudget();
  pid_t runner = top;
  int scenario = -1;  // -1: the set-up before the first scenario
  auto since = Clock::now();
  bool stopped_here = false;
  std::map<int, double> spans;
  std::string pending;
  bool killed = false;
  char buf[4096];
  for (;;) {
    struct pollfd pfd = {rfd, POLLIN, 0};
    if (poll(&pfd, 1, 20) > 0) {
      const ssize_t n = read(rfd, buf, sizeof(buf));
      if (n <= 0) break;  // EOF: every process of the run has ended
      out->append(buf, static_cast<size_t>(n));
      pending.append(buf, static_cast<size_t>(n));
      for (size_t nl; (nl = pending.find('\n')) != std::string::npos; pending.erase(0, nl + 1)) {
        const std::string_view v{pending.data(), nl};
        const auto now = Clock::now();
        if (StartsWith(v, "P ")) {
          runner = ParseInt(v.substr(2)).value_or(runner);
        } else if (StartsWith(v, "S ") || StartsWith(v, "X ") || StartsWith(v, "DONE")) {
          spans[scenario] += Seconds(now - since).count();
          if (StartsWith(v, "S ")) scenario = ParseInt(v.substr(2)).value_or(scenario);
          since = now;
          stopped_here = false;
        }
      }
      continue;
    }
    const auto now = Clock::now();
    if (!killed && now >= deadline) {
      kill(-top, SIGKILL);  // the runner and every checkpoint
      killed = true;
    } else if (!killed && !stopped_here && now - since > Seconds(limit(scenario))) {
      char why[96];
      snprintf(why, sizeof(why), "exceeded its time limit of %.1f s", limit(scenario));
      (*notes)[scenario] = why;
      kill(runner, SIGKILL);
      stopped_here = true;  // one stop per span; the checkpoint's X line starts the next
    }
  }
  int status = 0;
  while (waitpid(top, &status, 0) < 0 && errno == EINTR) {
  }
  AppendTimes(tag, spans);
}

// Runs `body` in a forked child (its own process group) that writes to a pipe.
// The recording processes leave through _exit() (unless upstream calls exit()
// itself), and every fork is preceded by a flush, so inherited stdio buffers
// are never written twice.
bool RecordInChild(const char* tag, BodyFn body, LimitFn limit, std::string* out,
                   std::map<int, std::string>* notes) {
  int fds[2];
  if (pipe(fds) != 0) return false;
  void* shared = mmap(nullptr, SR_MAX_SCENARIOS, PROT_READ | PROT_WRITE,
                      MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (shared == MAP_FAILED) {
    close(fds[0]);
    close(fds[1]);
    return false;
  }
  std::fflush(nullptr);
  const pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    munmap(shared, SR_MAX_SCENARIOS);
    return false;
  }
  if (pid == 0) {
    setpgid(0, 0);
    close(fds[0]);
    g_pipe_wr = fds[1];
    g_entered = static_cast<unsigned char*>(shared);
    const int rc = body();
    // A non-zero return after a resume point is a failed check in the current
    // scenario: its checkpoint records it and continues after it.
    if (rc != 0 && g_below_checkpoint) _exit(kExitReturned);
    WriteLine("DONE %d\n", rc);
    _exit(kExitDone);
  }
  setpgid(pid, pid);
  close(fds[1]);
  Drain(tag, pid, fds[0], limit, out, notes);
  close(fds[0]);
  munmap(shared, SR_MAX_SCENARIOS);
  return true;
}

// Parsed records by tag, plus the record the sr_* accessors read. Process
// lifetime; gtest runs tests sequentially so no locking is needed.
std::map<std::string, Record>& Memo() {
  static auto* memo = new std::map<std::string, Record>();
  return *memo;
}
const Record* g_current = nullptr;

}  // namespace

extern "C" void sr_scenario_start(int id) noexcept {
  if (id >= 0 && id < SR_MAX_SCENARIOS) WriteLine("S %d\n", id);
}

extern "C" int sr_resume_point(int unit) noexcept {
  if (g_pipe_wr < 0 || unit < 0 || unit >= SR_MAX_SCENARIOS) return 0;
  if (g_entered[unit]) return 1;
  g_entered[unit] = 1;
  std::fflush(nullptr);
  const pid_t runner = fork();
  if (runner < 0) return 0;  // no checkpoint possible: run the unit without one
  if (runner == 0) {
    g_below_checkpoint = true;
    WriteLine("P %d\n", static_cast<int>(getpid()));
    return 0;
  }
  int st = 0;
  while (waitpid(runner, &st, 0) < 0 && errno == EINTR) {
  }
  if (WIFEXITED(st) && WEXITSTATUS(st) == kExitDone) _exit(kExitDone);
  // The child ended inside this unit (or after it, before the next resume
  // point): record it and continue after the unit as the new runner.
  WriteLine("X %d\nP %d\n", WIFSIGNALED(st) ? WTERMSIG(st) : -WEXITSTATUS(st),
            static_cast<int>(getpid()));
  return 1;
}

extern "C" int sr_run_once(const char* tag, int (*body)(void),
                           double (*scenario_limit)(int id)) noexcept try {
  auto& memo = Memo();
  if (const auto it = memo.find(tag); it != memo.end()) {
    g_current = &it->second;
    return 0;
  }
  std::string data;
  std::map<int, std::string> notes;
  if (!RecordInChild(tag, body, scenario_limit, &data, &notes)) return -1;
  g_current = &memo.emplace(tag, ParseRecord(data, notes)).first->second;
  return 0;
} catch (...) {
  return -1;
}

extern "C" sr_verdict_t sr_verdict(int id) noexcept {
  if (g_current == nullptr || id < 0 || id >= SR_MAX_SCENARIOS) return SR_NOT_REACHED;
  return g_current->verdicts[static_cast<std::size_t>(id)];
}

extern "C" const char* sr_failure(int id) noexcept {
  if (g_current == nullptr || id < 0 || id >= SR_MAX_SCENARIOS) return "";
  return g_current->failures[static_cast<std::size_t>(id)].c_str();
}

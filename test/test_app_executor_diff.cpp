// test/test_app_executor_diff.cpp - differential test of the executor (plan 16 §6.11, D15).
// The same seeded stream (boot values, commands of every type including SelectSaved, LoadDsl with
// valid and invalid sources, captures, ticks with clock steps, every engine and storage fault) is
// replayed through the frozen manager and boot text of c16-B5 (test/reference/frozen16/manager.inc
// and boot.inc, behind the shims of ref16_shims.cpp) and through app::execBoot / execCommand /
// execTick (Executor.cpp, G7), each in a fresh forked process, each with the real PatternLibrary
// and the real DSL compiler. The two traces must be equal line for line: serial bytes, every
// outward call with its arguments in order (engine, settings, sweep, capture, UI, bus owner, text
// frees), the registry (keys and table hashes of every user entry) before every step, the published
// table hash and saved list.
//
// Usage: test_app_executor_diff [streams [steps [first_seed]]]   (defaults 2000 200 1; a value below 1
// or one that is not a number ends the test with exit code 2, so a run of zero streams never prints
// mismatches=0). The executor side binds the real lib/app_exec code (plan 16 §20.3, §20.5).
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "exec16_ports.h"

void ref16RunStream(const w16::Scenario& sc);   // test/reference/ref16_manager.cpp

struct Job { const w16::Scenario* sc; };
static void frozenBody(void* a) { ref16RunStream(*static_cast<Job*>(a)->sc); }
static void execBody(void* a) { exec16::runExecStream(*static_cast<Job*>(a)->sc); }

// First differing line of two traces, with a little context, for the failure message.
static std::string firstDiff(const std::string& a, const std::string& b) {
  size_t i = 0, line = 1, ls = 0;
  while (i < a.size() && i < b.size() && a[i] == b[i]) {
    if (a[i] == '\n') { ++line; ls = i + 1; }
    ++i;
  }
  const size_t ea = a.find('\n', i), eb = b.find('\n', i);
  char head[64];
  snprintf(head, sizeof head, "line %zu:\n  frozen:   ", line);
  return std::string(head) + a.substr(ls, (ea == std::string::npos ? a.size() : ea) - ls) +
         "\n  executor: " + b.substr(ls, (eb == std::string::npos ? b.size() : eb) - ls);
}

// A whole decimal number >= 1 that fits an int; false otherwise.
static bool parsePositive(const char* t, int* out) {
  if (!t || !*t) return false;
  char* end = nullptr;
  errno = 0;
  const long v = strtol(t, &end, 10);
  if (errno != 0 || *end != '\0' || v < 1 || v > 1000000000L) return false;
  *out = (int)v;
  return true;
}

int main(int argc, char** argv) {
  int streams = 2000, steps = 200, first = 1;
  int* const dst[3] = {&streams, &steps, &first};
  const char* const names[3] = {"streams", "steps", "first_seed"};
  if (argc > 4) {
    fprintf(stderr, "usage: %s [streams [steps [first_seed]]]\n", argv[0]);
    return 2;
  }
  for (int i = 1; i < argc; ++i) {
    if (!parsePositive(argv[i], dst[i - 1])) {
      fprintf(stderr, "%s: '%s' is not a number >= 1\nusage: %s [streams [steps [first_seed]]]\n", names[i - 1],
              argv[i], argv[0]);
      return 2;
    }
  }
  int mismatches = 0, child_failures = 0;
  size_t lines = 0;
  for (int i = first; i < first + streams; ++i) {
    const w16::Scenario sc = w16::makeScenario((uint64_t)i, steps);
    Job j{&sc};
    bool okf = false, oke = false;
    std::string whyf, whye;
    const std::string tf = w16::runForked(frozenBody, &j, &okf, &whyf);
    const std::string te = w16::runForked(execBody, &j, &oke, &whye);
    if (!okf || !oke) {
      ++child_failures;
      fprintf(stderr, "stream %d: child ended abnormally (frozen: %s, executor: %s)\n", i,
              okf ? "ok" : whyf.c_str(), oke ? "ok" : whye.c_str());
      continue;
    }
    for (size_t k = 0; k < tf.size(); ++k) lines += (tf[k] == '\n');
    if (tf != te) {
      ++mismatches;
      if (mismatches <= 5)
        fprintf(stderr, "stream %d (seed %d): traces differ at %s\n", i, i, firstDiff(tf, te).c_str());
    }
  }
  printf("streams=%d steps=%d trace_lines=%zu mismatches=%d child_failures=%d\n", streams, steps, lines,
         mismatches, child_failures);
  return (mismatches == 0 && child_failures == 0) ? 0 : 1;
}

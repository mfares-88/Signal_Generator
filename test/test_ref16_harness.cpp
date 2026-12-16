// test/test_ref16_harness.cpp - A6 of plan 16: the frozen manager and boot text of c16-B5
// compile against the host shims and a forked stream replays. This test needs no Executor.cpp
// and is green now; it guards the harness that test_app_executor_diff stands on.
//   1. the same stream replayed twice in fresh children gives byte-identical traces;
//   2. a spread of streams ends normally under ASan/UBSan (no crash, no hang);
//   3. the traces contain what the frozen text does: serial text, engine, settings and UI calls,
//      loopback and owner commits, a boot line, and every command type was delivered somewhere.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "reference/frozen16/world16.h"

void ref16RunStream(const w16::Scenario& sc);

static int g_fail = 0;
#define CHECK(c, msg)                                                       \
  do {                                                                      \
    if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); ++g_fail; } \
  } while (0)

struct Job { const w16::Scenario* sc; };
static void body(void* a) { ref16RunStream(*static_cast<Job*>(a)->sc); }

int main() {
  int streams = 60;
  if (const char* e = getenv("REF16_STREAMS")) streams = atoi(e);
  bool seen_cmd[18] = {};
  size_t seen_ser = 0, seen_stat = 0, seen_isr = 0, seen_stall = 0, seen_boot = 0, seen_saved = 0;
  size_t bytes = 0;
  for (int i = 1; i <= streams; ++i) {
    const w16::Scenario sc = w16::makeScenario((uint64_t)i, 200);
    Job j{&sc};
    bool ok1 = false, ok2 = false;
    std::string why1, why2;
    const std::string t1 = w16::runForked(body, &j, &ok1, &why1);
    const std::string t2 = w16::runForked(body, &j, &ok2, &why2);
    if (!ok1 || !ok2) {
      fprintf(stderr, "stream %d: child failed (%s / %s)\n", i, why1.c_str(), why2.c_str());
      ++g_fail;
      continue;
    }
    if (t1 != t2) { fprintf(stderr, "stream %d: replay differs\n", i); ++g_fail; }
    bytes += t1.size();
    for (int c = 0; c < 18; ++c) {
      char k[32];
      snprintf(k, sizeof k, "CMD type=%d\n", c);
      if (t1.find(k) != std::string::npos) seen_cmd[c] = true;
    }
    if (t1.find("SER [boot]") != std::string::npos || t1.find("\nBOOT\n") != std::string::npos) ++seen_boot;
    if (t1.find("SER [gen] apply failed") != std::string::npos) ++seen_ser;
    if (t1.find("SER STAT run=") != std::string::npos) ++seen_stat;
    if (t1.find("SER [gen] ISRCOST") != std::string::npos) ++seen_isr;
    if (t1.find("SER [gen] STALL n=") != std::string::npos) ++seen_stall;
    if (t1.find("O saved n=") != std::string::npos) ++seen_saved;
    if (t1.find("\nEND alloc=") == std::string::npos) { fprintf(stderr, "stream %d: no END line\n", i); ++g_fail; }
  }
  for (int c = 0; c < 18; ++c) {
    if (!seen_cmd[c]) { fprintf(stderr, "command type %d never delivered\n", c); ++g_fail; }
  }
  CHECK(seen_boot > 0, "boot line seen");
  CHECK(seen_ser > 0, "an apply failure printed");
  CHECK(seen_stat > 0, "a STAT line printed");
  CHECK(seen_isr > 0, "an ISRCOST result printed");
  CHECK(seen_stall > 0, "a STALL line printed");
  CHECK(seen_saved > 0, "a saved list committed");
  printf("streams=%d trace_bytes=%zu apply_fail=%zu stat=%zu isrcost=%zu stall=%zu fail=%d\n",
         streams, bytes, seen_ser, seen_stat, seen_isr, seen_stall, g_fail);
  return g_fail ? 1 : 0;
}

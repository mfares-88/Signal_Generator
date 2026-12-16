// test/ref_golden_check.cpp - G1 verification harness (cycle 15, plan 15 A1.1 note).
// Runs every golden row that the frozen 1659031 code can run against that code. A pass proves the
// golden tables state what the old firmware does; it says nothing about the new core.
// Manifest test ref_golden_check (loop C); it needs only the frozen reference code and the shims.
#include <stdio.h>
#include "app_golden.h"
#include "reference/ref_world.h"

int main() {
  int rowsRun = 0, bad = 0;
  for (const golden::Row& r : golden::rows()) {
    if (!r.old_ok) continue;
    ++rowsRun;
    rt::Result got = r.json ? refw::runJson(r.sc, r.line.c_str()) : refw::runSerial(r.sc);
    for (const std::string& d : golden::diff(r, got, false)) {
      ++bad;
      printf("FAIL row [%s]: %s\n", r.name.c_str(), d.c_str());
    }
  }
  printf("ref_golden_check: %d rows on the frozen code, %d difference(s)\n", rowsRun, bad);
  return bad ? 1 : 0;
}

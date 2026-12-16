// test_nvs_schema.cpp - host test for lib/sweep_compression/NvsSchema.h (cycle 14, G1).
// Build (repo root):
//   g++ -std=c++17 -Wall -Wextra -pedantic -Ilib/sweep_compression test/test_nvs_schema.cpp

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <map>
#include <string>

#include "NvsSchema.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond, ...)                                  \
  do {                                                    \
    ++g_checks;                                           \
    if (!(cond)) {                                        \
      ++g_failures;                                       \
      if (g_failures <= 20) {                             \
        printf("FAIL %s:%d: ", __FILE__, __LINE__);       \
        printf(__VA_ARGS__);                              \
        printf("\n");                                     \
      }                                                   \
    }                                                     \
  } while (0)

using namespace nvs_schema;

// Fake store that applies writes at once. fail_key / fail_commit inject one fault.
struct FakeStore {
  std::map<std::string, uint8_t> kv;
  int calls = 0, erases = 0, sets = 0, commits = 0;
  std::string fail_key;     // eraseKey or setU8 on this key fails
  bool fail_commit = false;
  int eraseKey(const char* key) {
    ++calls; ++erases;
    if (fail_key == key) return -1;
    return kv.erase(key) ? 0 : 1;
  }
  bool setU8(const char* key, uint8_t v) {
    ++calls; ++sets;
    if (fail_key == key) return false;
    kv[key] = v;
    return true;
  }
  bool commit() {
    ++calls; ++commits;
    return !fail_commit;
  }
};

static const char* const kData[] = {"pattern_key", "rpm", "invert_mask", "sweep_low",
                                    "sweep_high", "sweep_mode", "sweep_int_us"};

static FakeStore v2Store() {
  FakeStore s;
  s.kv["schema_ver"] = 2;
  s.kv["pattern_key"] = 11; s.kv["rpm"] = 40; s.kv["invert_mask"] = 1;
  s.kv["sweep_low"] = 5; s.kv["sweep_high"] = 60; s.kv["sweep_mode"] = 2; s.kv["sweep_int_us"] = 9;
  for (unsigned i = 0; i < kRetiredKeyCount; ++i) s.kv[kRetiredKeys[i]] = (uint8_t)(100 + i);
  return s;
}

static bool dataSame(const FakeStore& a, const FakeStore& b) {
  for (const char* k : kData) {
    auto x = a.kv.find(k), y = b.kv.find(k);
    if ((x == a.kv.end()) != (y == b.kv.end())) return false;
    if (x != a.kv.end() && x->second != y->second) return false;
  }
  return true;
}
static bool noRetired(const FakeStore& s) {
  for (unsigned i = 0; i < kRetiredKeyCount; ++i) if (s.kv.count(kRetiredKeys[i])) return false;
  return true;
}

// One boot as the firmware does it: read the version, decide, settle.
static SettleResult boot(FakeStore& s) {
  auto it = s.kv.find("schema_ver");
  const VersionRead vr = it == s.kv.end() ? VersionRead::Absent : VersionRead::Ok;
  const uint8_t stored = it == s.kv.end() ? 0 : it->second;
  return settle(s, decide(vr, stored), stored);
}

static void testLists() {
  CHECK(kVersion == 3, "kVersion");
  CHECK(kRetiredKeyCount == 5, "retired count");
  static const char* const want[] = {"comp_en", "comp_cyl", "comp_thresh", "comp_peak", "comp_dyn"};
  for (unsigned i = 0; i < 5; ++i) CHECK(strcmp(kRetiredKeys[i], want[i]) == 0, "retired[%u]", i);
  for (unsigned i = 0; i < kLiveKeyCount; ++i) {
    CHECK(strlen(kLiveKeys[i]) <= 15, "live key too long: %s", kLiveKeys[i]);
    for (unsigned j = 0; j < kRetiredKeyCount; ++j)
      CHECK(strcmp(kLiveKeys[i], kRetiredKeys[j]) != 0, "live key %s is retired", kLiveKeys[i]);
    for (unsigned j = i + 1; j < kLiveKeyCount; ++j)
      CHECK(strcmp(kLiveKeys[i], kLiveKeys[j]) != 0, "duplicate live key %s", kLiveKeys[i]);
  }
  for (unsigned j = 0; j < kRetiredKeyCount; ++j) CHECK(strlen(kRetiredKeys[j]) <= 15, "retired too long");
  CHECK(strcmp(kKeySchemaVersion, "schema_ver") == 0, "schema key name");
  CHECK(strcmp(kKeyMigFrom, "mig_from") == 0, "mig_from key name");
  for (const char* k : kData) {  // I9: the data keys are live keys
    bool found = false;
    for (unsigned i = 0; i < kLiveKeyCount; ++i) found = found || strcmp(kLiveKeys[i], k) == 0;
    CHECK(found, "data key %s missing from live list", k);
  }
}

static void testDecide() {
  for (unsigned v = 0; v < 256; ++v) {
    const uint8_t b = (uint8_t)v;
    const Action want = v == 3 ? Action::Current : v < 3 ? Action::Migrate : Action::Newer;
    CHECK(decide(VersionRead::Ok, b) == want, "decide Ok %u", v);
    CHECK(decide(VersionRead::Absent, b) == Action::Stamp, "decide Absent %u", v);
    CHECK(decide(VersionRead::Error, b) == Action::Untouched, "decide Error %u", v);
  }
}

static void testMigrate() {
  FakeStore s = v2Store();
  const FakeStore before = s;
  const SettleResult r = boot(s);
  CHECK(r.ok && r.wrote && r.erased == 5 && r.missing == 0 && r.failed_step == -1, "migrate result");
  CHECK(noRetired(s), "retired gone");
  CHECK(dataSame(s, before), "data keys unchanged");
  CHECK(s.kv["schema_ver"] == 3, "schema_ver 3");
  CHECK(s.kv.count("mig_from") && s.kv["mig_from"] == 2, "mig_from 2");
  CHECK(s.commits == 1, "one commit, got %d", s.commits);
  CHECK(s.kv.size() == 7 + 2, "no stray keys, size %zu", s.kv.size());
  // second boot: nothing to do
  const int calls = s.calls;
  const SettleResult r2 = boot(s);
  CHECK(r2.ok && !r2.wrote && s.commits == 1 && s.sets == 2 && s.calls == calls + 5,
        "second boot only probes retired keys");
}

static void testCurrent() {
  FakeStore s = v2Store();
  boot(s);
  FakeStore clean = s;
  clean.calls = clean.erases = clean.sets = clean.commits = 0;
  const SettleResult r = settle(clean, Action::Current, 3);
  CHECK(r.ok && !r.wrote && r.erased == 0 && r.missing == 5, "current, no retired: no write");
  CHECK(clean.sets == 0 && clean.commits == 0, "current, no retired: no set, no commit");
  // an older firmware wrote two retired keys back
  FakeStore back = s;
  back.sets = back.commits = back.calls = back.erases = 0;
  back.kv["comp_en"] = 1; back.kv["comp_peak"] = 7;
  const FakeStore ref = back;
  const SettleResult r2 = boot(back);
  CHECK(r2.ok && r2.wrote && r2.erased == 2 && r2.missing == 3, "current, two back: result");
  CHECK(noRetired(back) && dataSame(back, ref), "current, two back: erased, data same");
  CHECK(back.commits == 1 && back.sets == 0, "current, two back: one commit, no set");
  CHECK(back.kv["schema_ver"] == 3 && back.kv["mig_from"] == 2, "version keys untouched");
}

static void testStamp() {
  FakeStore s = v2Store();
  s.kv.erase("schema_ver");
  const FakeStore before = s;
  const SettleResult r = boot(s);
  CHECK(r.ok && r.wrote && r.erased == 5, "stamp result");
  CHECK(noRetired(s) && dataSame(s, before), "stamp: retired erased, data same");
  CHECK(s.kv["schema_ver"] == 3, "stamp: version written");
  CHECK(!s.kv.count("mig_from"), "stamp: no mig_from");
  CHECK(s.commits == 1, "stamp: one commit");
}

static void testNoWrite() {
  for (Action a : {Action::Newer, Action::Untouched}) {
    FakeStore s = v2Store();
    const SettleResult r = settle(s, a, 9);
    CHECK(r.ok && !r.wrote && r.erased == 0 && r.missing == 0 && r.failed_step == -1, "no-write result");
    CHECK(s.calls == 0, "no store call for action %d", (int)a);
  }
  FakeStore s = v2Store();
  s.kv["schema_ver"] = 9;
  boot(s);
  CHECK(s.calls == 0, "Newer from boot: no store call");
  CHECK(decide(VersionRead::Ok, 9) == Action::Newer, "9 is Newer");
}

static void testFaults() {
  for (int step = 0; step <= 7; ++step) {
    FakeStore s = v2Store();
    const FakeStore before = s;
    if (step <= 4) s.fail_key = kRetiredKeys[step];
    else if (step == 5) s.fail_key = kKeyMigFrom;
    else if (step == 6) s.fail_key = kKeySchemaVersion;
    else s.fail_commit = true;
    const SettleResult r = boot(s);
    CHECK(!r.ok && r.failed_step == step, "step %d: ok=%d failed_step=%d", step, (int)r.ok, (int)r.failed_step);
    CHECK(dataSame(s, before), "step %d: data keys unchanged", step);
    if (step <= 6) CHECK(s.kv["schema_ver"] == 2, "step %d: schema_ver unchanged", step);
    else CHECK(s.kv["schema_ver"] == 3, "step 7: version already written, commit failed");
    if (step <= 4) CHECK(s.commits == 0, "step %d: no commit after failure", step);
    // next boot, fault gone
    s.fail_key.clear();
    s.fail_commit = false;
    const SettleResult r2 = boot(s);
    CHECK(r2.ok, "step %d: recovery boot ok", step);
    CHECK(s.kv["schema_ver"] == 3 && noRetired(s) && dataSame(s, before), "step %d: recovered", step);
  }
}

int main() {
  testLists();
  testDecide();
  testMigrate();
  testCurrent();
  testStamp();
  testNoWrite();
  testFaults();
  if (g_failures == 0) {
    printf("test_nvs_schema: %d checks, 0 failure(s)\n", g_checks);
    return 0;
  }
  printf("test_nvs_schema: %d checks, %d failure(s)\n", g_checks, g_failures);
  return 1;
}

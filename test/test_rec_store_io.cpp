// test_rec_store_io.cpp - the failures a flash file system really produces (plan 20 section 6.4, M-1, M-2):
// no space, a failed append with a prefix written, a failed sync, a failed truncate, a failed commit.
// Every failure answers Io and leaves the index, the generation and the file size as they were.
// Prints io_cases, io_index_leaks, io_size_restored, compact_nospace.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "rec_ram_file.h"
#include "sig_test_util.h"

using namespace rec;
using namespace rectest;

static int g_cases = 0, g_leaks = 0, g_notRestored = 0;

struct Snap {
  std::vector<std::string> rows;
  uint32_t gen, records, fileBytes;
  uint32_t fileSize;
};
static Snap snap(Store& st, RamFile& rf) {
  Snap s;
  s.rows = dump(&st.ps);
  const Stats x = stats(&st.ps);
  s.gen = x.generation;
  s.records = x.records;
  s.fileBytes = x.file_bytes;
  s.fileSize = uint32_t(rf.f[0].size());
  return s;
}
static bool sameState(const Snap& a, const Snap& b) {
  return a.rows == b.rows && a.gen == b.gen && a.records == b.records && a.fileBytes == b.fileBytes;
}

static void seed(Store& st) {
  for (int i = 0; i < 5; ++i) {
    char k[64];
    uint32_t c;
    const auto r = smallRec(keyName(unsigned(i)).c_str(), "seed", uint16_t(3 + i));
    CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
  }
}

// One failure case: `arm` programs the failure on the file, `op` runs the operation and returns its result.
// `truncate_ok`: the truncate that undoes the failed write works, so the file must be back to its end offset.
template <class Arm, class Op>
static void failCase(const char* name, bool truncate_ok, Arm arm, Op op) {
  RamFile rf;
  Store st(&rf);
  seed(st);
  const Snap before = snap(st, rf);
  CHECK_EQ(before.fileSize, before.fileBytes);
  rf.resetCounters();
  arm(rf);
  const Err e = op(st);
  ++g_cases;
  if (e != Err::Io) { printf("FAIL io case %s answered %s\n", name, errName(e)); CHECK(false); }
  const Snap after = snap(st, rf);
  if (!sameState(before, after)) { ++g_leaks; printf("FAIL io case %s changed the index or the generation\n", name); CHECK(false); }
  if (truncate_ok && after.fileSize != after.fileBytes) { ++g_notRestored; printf("FAIL io case %s left the file at %u, end %u\n", name, after.fileSize, after.fileBytes); CHECK(false); }
  // after the failure is gone the store works, whatever rubbish a failed truncate left (rule a)
  rf.resetCounters();
  rf.space_limit = 0xFFFFFFFFu;                          // the space is back
  char k[64];
  uint32_t c;
  const auto r = smallRec("after_fail", "x");
  const Err again = put(&st.ps, r.data(), uint16_t(r.size()), k, &c);
  if (again != Err::Ok) printf("FAIL io case %s: the next put answered %s\n", name, errName(again));
  CHECK(again == Err::Ok);
  CHECK_EQ(rf.f[0].size(), stats(&st.ps).file_bytes);
  Store re(&rf);
  CHECK(re.openErr == Err::Ok);
  CHECK_EQ(stats(&re.ps).records, before.records + 1);
}

static Err doPut(Store& st) {
  char k[64];
  uint32_t c;
  const auto r = smallRec("new_key", "n", 9);
  return put(&st.ps, r.data(), uint16_t(r.size()), k, &c);
}
static Err doReplace(Store& st) {
  char k[64];
  uint32_t c;
  const auto r = smallRec("k002", "replaced", 11);
  return put(&st.ps, r.data(), uint16_t(r.size()), k, &c);
}
static Err doDel(Store& st) { return del(&st.ps, "k001"); }

static void testPutFailures() {
  failCase("put/no-space", true, [](RamFile& f) { f.space_limit = f.used() + 10; }, doPut);
  failCase("put/append-fails-nothing", true, [](RamFile& f) { f.fail_append_at = 1; f.fail_append_keep = 0; }, doPut);
  failCase("put/append-fails-prefix", true, [](RamFile& f) { f.fail_append_at = 1; f.fail_append_keep = 23; }, doPut);
  failCase("put/sync-fails", true, [](RamFile& f) { f.fail_sync_at = 1; }, doPut);
  failCase("replace/sync-fails", true, [](RamFile& f) { f.fail_sync_at = 1; }, doReplace);
  failCase("replace/append-fails-prefix", true, [](RamFile& f) { f.fail_append_at = 1; f.fail_append_keep = 40; }, doReplace);
  // the undo itself fails: the answer is still Io, the index unchanged, and rubbish stays until the next put repairs it
  failCase("put/append-prefix+truncate-fails", false, [](RamFile& f) { f.fail_append_at = 1; f.fail_append_keep = 30; f.fail_truncate_at = 1; }, doPut);
  failCase("put/sync-fails+truncate-fails", false, [](RamFile& f) { f.fail_sync_at = 1; f.fail_truncate_at = 1; }, doPut);
}

static void testDeleteFailures() {
  failCase("del/append-fails", true, [](RamFile& f) { f.fail_append_at = 1; f.fail_append_keep = 5; }, doDel);
  failCase("del/sync-fails", true, [](RamFile& f) { f.fail_sync_at = 1; }, doDel);
  failCase("del/no-space", true, [](RamFile& f) { f.space_limit = f.used() + 3; }, doDel);
}

// Rule 1a: rubbish beyond the end offset is cut first; when that fails nothing is written.
static void testRubbishAtPut() {
  RamFile rf;
  Store st(&rf);
  seed(st);
  const uint32_t end = stats(&st.ps).file_bytes;
  rf.f[0].insert(rf.f[0].end(), 37, 0xEE);               // left by an earlier failure
  rf.resetCounters();
  rf.fail_truncate_at = 1;
  const Snap before = snap(st, rf);
  ++g_cases;
  CHECK(doPut(st) == Err::Io);
  CHECK_EQ(rf.writes, 0);                                // nothing was written
  CHECK(sameState(before, snap(st, rf)));
  rf.resetCounters();
  CHECK(doPut(st) == Err::Ok);                           // the repair works now
  CHECK(rf.f[0].size() == stats(&st.ps).file_bytes);
  CHECK(stats(&st.ps).file_bytes > end);
  Store re(&rf);
  CHECK_EQ(stats(&re.ps).records, 6);
  // a file shorter than the end offset is not ours to extend
  RamFile rf2;
  Store s2(&rf2);
  seed(s2);
  rf2.f[0].resize(rf2.f[0].size() - 7);
  ++g_cases;
  CHECK(doPut(s2) == Err::Io);
}

// A compaction that fails anywhere leaves the pack and the index unchanged and removes the temporary.
static void testCompactFailures() {
  struct Prog { const char* name; void (*arm)(RamFile&); };
  const Prog progs[] = {
      {"compact/append-fails", [](RamFile& f) { f.fail_append_at = 3; f.fail_append_keep = 11; }},
      {"compact/header-append-fails", [](RamFile& f) { f.fail_append_at = 1; }},
      {"compact/sync-fails", [](RamFile& f) { f.fail_sync_at = 1; }},
      {"compact/commit-fails", [](RamFile& f) { f.fail_commit = true; }},
  };
  for (const Prog& p : progs) {
    RamFile rf;
    Store st(&rf);
    seed(st);
    char k[64];
    uint32_t c;
    for (int i = 0; i < 4; ++i) {                        // dead entries to reclaim
      const auto r = smallRec("k001", "again", uint16_t(5 + i));
      CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
    }
    const Snap before = snap(st, rf);
    const std::vector<uint8_t> pack = rf.f[0];
    rf.resetCounters();
    p.arm(rf);
    const Err e = compact(&st.ps);
    ++g_cases;
    if (e != Err::Io) { printf("FAIL io case %s answered %s\n", p.name, errName(e)); CHECK(false); }
    const Snap after = snap(st, rf);
    if (!sameState(before, after)) { ++g_leaks; printf("FAIL io case %s changed the index\n", p.name); CHECK(false); }
    CHECK(rf.f[0] == pack);                              // the pack is byte for byte what it was
    CHECK_EQ(rf.f[1].size(), 0);                         // the temporary is removed
    rf.resetCounters();
    CHECK(compact(&st.ps) == Err::Ok);                   // and it works when the fault is gone
    CHECK(dump(&st.ps) == before.rows);
  }
}

static const char* g_compactNoSpace = "NOT-RUN";

static void testCompactNoSpace() {
  RamFile rf;
  Store st(&rf);
  seed(st);
  char k[64];
  uint32_t c;
  for (int i = 0; i < 4; ++i) {
    const auto r = smallRec("k001", "again", uint16_t(5 + i));
    CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
  }
  const Snap before = snap(st, rf);
  rf.space_limit = rf.used() + 20;                       // the temporary cannot be written
  const Err e = compact(&st.ps);
  g_compactNoSpace = errName(e);
  ++g_cases;
  CHECK(e == Err::Io);
  CHECK(sameState(before, snap(st, rf)));
  CHECK_EQ(rf.f[1].size(), 0);
  // a put that needs room again and again: the compaction inside put reclaims the dead entries each time
  RamFile rf2;
  Store s2(&rf2, 1000, 600);
  int ok = 0;
  const auto r = smallRec("same", "n", 5);
  while (put(&s2.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok && ok < 50) ++ok;
  CHECK(ok >= 50);                                       // compaction kept it going
}

// Open failures: the header of a new store cannot be written; a cut header cannot be truncated.
static void testOpenFailures() {
  RamFile rf;
  rf.fail_append_at = 1;
  Store st(&rf);
  ++g_cases;
  CHECK(st.openErr == Err::Io);
  RamFile rf2;
  rf2.f[0] = {'S', 'G', 'P'};
  rf2.fail_truncate_at = 1;
  Store s2(&rf2);
  ++g_cases;
  CHECK(s2.openErr == Err::Io);
  RamFile rf3;
  rf3.fail_sync_at = 1;
  Store s3(&rf3);
  ++g_cases;
  CHECK(s3.openErr == Err::Io);
}

int main() {
  testPutFailures();
  testDeleteFailures();
  testRubbishAtPut();
  testCompactFailures();
  testCompactNoSpace();
  testOpenFailures();
  printf("io_cases=%d\n", g_cases);
  printf("io_index_leaks=%d\n", g_leaks);
  printf("io_size_restored=%d\n", g_notRestored == 0 ? 1 : 0);
  printf("compact_nospace=%s\n", g_compactNoSpace);
  return sigtest::finish("test_rec_store_io");
}

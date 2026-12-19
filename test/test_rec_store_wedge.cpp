// test_rec_store_wedge.cpp - cycle 20 diff-refute FW-storage findings F1, F3, F4, F5.
// F1: a delete must succeed on a full pack, down to a few bytes of room. F3: a full file system answers
// Full, not Io. F4: a commit that renamed but reported failure must not leave the index stale. F5: open
// of many unsorted keys. Prints open_desc_1000_ms.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <chrono>
#include <string>
#include <vector>

#include "rec_ram_file.h"
#include "sig_test_util.h"

using namespace rec;
using namespace rectest;

namespace {

Err putRec(Store& st, const std::vector<uint8_t>& r) {
  char k[64];
  uint32_t c;
  return put(&st.ps, r.data(), uint16_t(r.size()), k, &c);
}

// The pack of the report: 197 largest records, then smaller ones until Full. Returns the small-key count.
unsigned fillFull(RamFile* rf) {
  Store st(rf, 1000, 262144);
  for (unsigned i = 0; i < 197; ++i) CHECK(putRec(st, bigRec(i)) == Err::Ok);
  unsigned small = 0;
  for (unsigned i = 0; i < 500; ++i) {
    if (putRec(st, smallRec(keyName(i).c_str(), "fill", uint16_t(2 + (i % 50)))) != Err::Ok) break;
    ++small;
  }
  return small;
}

void testDeleteOnAFullPack() {                                   // F1, the reproduction
  RamFile rf;
  const unsigned small = fillFull(&rf);
  Store st(&rf, 1000, 262144);
  CHECK(st.openErr == Err::Ok);
  CHECK_EQ(stats(&st.ps).records, 197 + small);
  const std::string bk = bigKey(0);
  CHECK(del(&st.ps, bk.c_str()) == Err::Ok);                     // 63-byte key: a tombstone needs 80 bytes
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, bk.c_str(), d, sizeof d, &n) == Err::NotFound);
  CHECK(get(&st.ps, bigKey(1).c_str(), d, sizeof d, &n) == Err::Ok);
  CHECK(putRec(st, bigRec(500)) == Err::Ok);                     // the freed space is usable
  Store re(&rf, 1000, 262144);
  CHECK(re.openErr == Err::Ok);
  CHECK(get(&re.ps, bk.c_str(), d, sizeof d, &n) == Err::NotFound);
  CHECK(get(&re.ps, bigKey(500).c_str(), d, sizeof d, &n) == Err::Ok);
}

void testDeleteWithUnderTwentyBytesLeft() {                      // F1, the complete wedge
  RamFile rf;
  fillFull(&rf);
  const uint32_t size = uint32_t(rf.f[0].size());
  Store st(&rf, 1000, size + 8);                                 // 8 bytes of room: no tombstone of any key fits
  CHECK(st.openErr == Err::Ok);
  const uint32_t records = stats(&st.ps).records;
  CHECK(putRec(st, smallRec("zz_new", "x")) == Err::Full);
  CHECK(del(&st.ps, keyName(3).c_str()) == Err::Ok);
  CHECK_EQ(stats(&st.ps).records, records - 1);
  CHECK(del(&st.ps, keyName(3).c_str()) == Err::NotFound);
  CHECK(putRec(st, smallRec("zz_new", "x")) == Err::Ok);         // space came back
  Store re(&rf, 1000, size + 8);
  CHECK(re.openErr == Err::Ok);
  CHECK_EQ(stats(&re.ps).records, records);
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&re.ps, keyName(3).c_str(), d, sizeof d, &n) == Err::NotFound);
  // deleting every key down to empty never wedges
  for (unsigned i = 0; i < 197; ++i) CHECK(del(&st.ps, bigKey(i).c_str()) == Err::Ok);
  CHECK(putRec(st, bigRec(900)) == Err::Ok);
}

void testDeleteStillAppendsATombstoneWhenItFits() {
  RamFile rf;
  Store st(&rf, 100, 262144);
  CHECK(putRec(st, smallRec("a1", "x")) == Err::Ok);
  CHECK(putRec(st, smallRec("a2", "x")) == Err::Ok);
  const uint32_t before = stats(&st.ps).file_bytes;
  CHECK(del(&st.ps, "a1") == Err::Ok);
  CHECK(stats(&st.ps).file_bytes > before);                      // a tombstone was appended, no compaction
}

void testFullFileSystemAnswersFull() {                           // F3
  RamFile rf;
  rf.report_space = true;
  Store st(&rf, 100, 262144);
  CHECK(putRec(st, smallRec("a1", "x")) == Err::Ok);
  rf.space_limit = rf.used() + 10;                               // the next entry does not fit the file system
  CHECK(putRec(st, smallRec("a2", "x")) == Err::Full);
  CHECK_EQ(stats(&st.ps).records, 1);
  CHECK_EQ(rf.f[0].size(), stats(&st.ps).file_bytes);            // rolled back
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, "a1", d, sizeof d, &n) == Err::Ok);
  // the compaction temporary does not fit
  RamFile r2;
  r2.report_space = true;
  Store s2(&r2, 100, 262144);
  for (unsigned i = 0; i < 5; ++i) CHECK(putRec(s2, smallRec("a1", "x", uint16_t(3 + i))) == Err::Ok);   // dead entries
  r2.space_limit = r2.used() + 20;
  CHECK(compact(&s2.ps) == Err::Full);
  CHECK(get(&s2.ps, "a1", d, sizeof d, &n) == Err::Ok);
  // without the hook the same failure stays Io
  RamFile r3;
  Store s3(&r3, 100, 262144);
  CHECK(putRec(s3, smallRec("a1", "x")) == Err::Ok);
  r3.space_limit = r3.used() + 10;
  CHECK(putRec(s3, smallRec("a2", "x")) == Err::Io);
}

void testRenamedButReportedFailedCommit() {                      // F4
  RamFile rf;
  Store st(&rf, 100, 262144);
  for (unsigned i = 0; i < 6; ++i) CHECK(putRec(st, smallRec(keyName(i).c_str(), "n", uint16_t(2 + i))) == Err::Ok);
  CHECK(del(&st.ps, keyName(0).c_str()) == Err::Ok);
  CHECK(putRec(st, smallRec(keyName(2).c_str(), "n", 9)) == Err::Ok);       // dead entries: offsets will move
  rf.commit_then_fail = true;
  CHECK(compact(&st.ps) != Err::Ok);
  rf.commit_then_fail = false;
  uint8_t d[1300];
  uint16_t n;
  for (unsigned i = 1; i < 6; ++i) CHECK(get(&st.ps, keyName(i).c_str(), d, sizeof d, &n) == Err::Ok);   // the index follows the file
  CHECK(get(&st.ps, keyName(0).c_str(), d, sizeof d, &n) == Err::NotFound);
  CHECK(putRec(st, smallRec("zz", "x")) == Err::Ok);
  CHECK(del(&st.ps, keyName(4).c_str()) == Err::Ok);
  Store re(&rf, 100, 262144);
  CHECK_EQ(stats(&re.ps).records, 5);                            // 1,2,3,5,zz
}

void testReopenAfterRenameFailsMarksTheStoreFailed() {           // F4, the reopen itself fails
  RamFile rf;
  Store st(&rf, 100, 262144);
  for (unsigned i = 0; i < 4; ++i) CHECK(putRec(st, smallRec(keyName(i).c_str(), "n")) == Err::Ok);
  CHECK(del(&st.ps, keyName(0).c_str()) == Err::Ok);
  rf.commit_then_fail = true;
  rf.die_after_commit = true;
  CHECK(compact(&st.ps) == Err::Io);
  rf.dead = false;                                               // the medium is back, the store must still refuse
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, keyName(1).c_str(), d, sizeof d, &n) == Err::Io);
  CHECK(putRec(st, smallRec("zz", "x")) == Err::Io);
  CHECK(del(&st.ps, keyName(1).c_str()) == Err::Io);
  CHECK(compact(&st.ps) == Err::Io);
  CHECK_EQ(stats(&st.ps).records, 0);
  CHECK_EQ(rf.f[0].size() > 0, true);                            // nothing was erased by the refused compact
  Store re(&rf, 100, 262144);                                    // a reboot rebuilds it
  CHECK_EQ(stats(&re.ps).records, 3);
}

void testOpenThatFailsMidScanLeavesTheStoreFailed() {            // F2
  RamFile rf;
  {
    Store st(&rf, 100, 262144);
    for (unsigned i = 0; i < 6; ++i) CHECK(putRec(st, smallRec(keyName(i).c_str(), "n")) == Err::Ok);
  }
  const size_t before = rf.f[0].size();
  rf.reads = 0;
  rf.fail_read_at = 4;                                           // the header and two entries read, then the medium fails
  Store st(&rf, 100, 262144);
  CHECK(st.openErr == Err::Io);
  rf.fail_read_at = 0;                                           // the medium is back; the half-built store must still refuse
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, keyName(1).c_str(), d, sizeof d, &n) == Err::Io);
  CHECK(putRec(st, smallRec("zz", "x")) == Err::Io);
  CHECK(del(&st.ps, keyName(1).c_str()) == Err::Io);
  CHECK(compact(&st.ps) == Err::Io);
  CHECK_EQ(rf.f[0].size(), before);                              // nothing was truncated or appended
}

void testOpenOfUnsortedKeys() {                                  // F5
  RamFile rf;
  std::vector<std::string> want;
  {
    Store st(&rf, 1000, 262144);
    for (int i = 999; i >= 0; --i) CHECK(putRec(st, smallRec(keyName(unsigned(i)).c_str(), "n", uint16_t(2 + i % 40))) == Err::Ok);
    for (int i = 0; i < 1000; i += 7) CHECK(del(&st.ps, keyName(unsigned(i)).c_str()) == Err::Ok);
    CHECK(putRec(st, smallRec(keyName(14).c_str(), "back", 5)) == Err::Ok);   // a deleted key returns, out of order
    want = dump(&st.ps);
  }
  for (int cache = 0; cache < 2; ++cache) {
    const auto t0 = std::chrono::steady_clock::now();
    Store re(&rf, 1000, 262144, cache == 1);
    const auto t1 = std::chrono::steady_clock::now();
    CHECK(re.openErr == Err::Ok);
    CHECK(dump(&re.ps) == want);
    char k[64];
    uint8_t d[1300];
    uint16_t n;
    CHECK(get(&re.ps, keyName(14).c_str(), d, sizeof d, &n) == Err::Ok);
    CHECK(name(&re.ps, keyName(14).c_str(), k) == Err::Ok && strcmp(k, "back") == 0);
    CHECK(get(&re.ps, keyName(7).c_str(), d, sizeof d, &n) == Err::NotFound);
    if (cache == 1) printf("open_desc_1000_ms=%.2f\n", std::chrono::duration<double, std::milli>(t1 - t0).count());
  }
}

}  // namespace

int main() {
  testDeleteOnAFullPack();
  testDeleteWithUnderTwentyBytesLeft();
  testDeleteStillAppendsATombstoneWhenItFits();
  testFullFileSystemAnswersFull();
  testRenamedButReportedFailedCommit();
  testReopenAfterRenameFailsMarksTheStoreFailed();
  testOpenThatFailsMidScanLeavesTheStoreFailed();
  testOpenOfUnsortedKeys();
  return sigtest::finish("test_rec_store_wedge");
}

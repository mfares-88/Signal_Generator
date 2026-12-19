// test_rec_store_powercut.cpp - a power cut at every byte of the largest write (plan 20 section 6.4, M-2, M-3).
// After any cut the reopened store holds exactly the state before the write or the state after it, never a
// third. Prints powercut_cases, third_state, header_cut_cases, header_bad_with_data, header_bad_no_data,
// header_newer_version, compact_cut_cases.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <fstream>
#include <string>
#include <vector>

#include "rec_ram_file.h"
#include "sig_test_util.h"

using namespace rec;
using namespace rectest;

static int g_cases = 0, g_third = 0;

static std::vector<uint8_t> readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// A base store: a few small records and one big one, as bytes, to be copied into every case.
static std::vector<uint8_t> baseStore() {
  RamFile rf;
  Store st(&rf);
  char k[64];
  uint32_t c;
  for (int i = 0; i < 4; ++i) {
    const auto r = smallRec(keyName(unsigned(i)).c_str(), "base", uint16_t(3 + i));
    CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
  }
  const auto big = bigRec(1);
  CHECK_EQ(big.size(), 1247);
  CHECK(put(&st.ps, big.data(), uint16_t(big.size()), k, &c) == Err::Ok);
  return rf.f[0];
}

struct Outcome { std::vector<std::string> rows; };

static std::vector<std::string> rowsOf(const std::vector<uint8_t>& pack, Err* openErr = nullptr, uint32_t* gen = nullptr) {
  RamFile rf;
  rf.f[0] = pack;
  Store st(&rf);
  if (openErr) *openErr = st.openErr;
  if (gen) *gen = stats(&st.ps).generation;
  return dump(&st.ps);
}

// Cut at every prefix (0 .. len-1) of the one append of `write`; then the reopened store must equal `oldRows`
// (the torn tail is dropped), stay writable, and a complete append with no sync equals `newRows`.
template <class Write>
static void cutEveryPrefix(const char* name, const std::vector<uint8_t>& base, uint32_t entryLen,
                           const std::vector<std::string>& oldRows, const std::vector<std::string>& newRows, Write write) {
  for (uint32_t keep = 0; keep <= entryLen; ++keep) {
    RamFile rf;
    rf.f[0] = base;
    Store st(&rf);
    CHECK(st.openErr == Err::Ok);
    rf.resetCounters();
    rf.cut_at = 1;                    // the append is the first mutating operation
    rf.cut_keep = keep;
    write(st);                        // the answer is not the point: the process is dead
    CHECK(rf.dead);
    RamFile after;
    after.f[0] = rf.f[0];
    Store re(&after);
    ++g_cases;
    const std::vector<std::string> rows = dump(&re.ps);
    const bool isOld = rows == oldRows;
    const bool isNew = rows == newRows;
    if (re.openErr != Err::Ok || (!isOld && !isNew) || (keep < entryLen && !isOld) || stats(&re.ps).damaged) {
      ++g_third;
      printf("FAIL %s cut at %u: open=%s old=%d new=%d\n", name, keep, errName(re.openErr), isOld, isNew);
      CHECK(false);
      continue;
    }
    if (keep < entryLen) {            // a torn tail: truncated back to where the entry started
      CHECK_EQ(after.f[0].size(), base.size());
      CHECK_EQ(stats(&re.ps).truncated_at_open, keep == 0 ? 0 : 1);
    }
    // the store is usable after the cut
    char k[64];
    uint32_t c;
    const auto r = smallRec("after_cut", "x");
    CHECK(put(&re.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
  }
}

static void testPutCuts() {
  const auto base = baseStore();
  const auto oldRows = rowsOf(base);
  // a new key with the largest record: an entry of 1,328 bytes
  {
    RamFile probe;
    probe.f[0] = base;
    Store st(&probe);
    char k[64];
    uint32_t c;
    const auto r = bigRec(2);
    CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
    const uint32_t entry = uint32_t(probe.f[0].size() - base.size());
    CHECK_EQ(entry, 1328);
    const auto newRows = dump(&st.ps);
    cutEveryPrefix("put-new", base, entry, oldRows, newRows, [&](Store& s) {
      char kk[64];
      uint32_t cc;
      put(&s.ps, r.data(), uint16_t(r.size()), kk, &cc);
    });
  }
  // a replace of the existing big record by another one of the same size
  {
    RamFile probe;
    probe.f[0] = base;
    Store st(&probe);
    char k[64];
    uint32_t c;
    auto r = bigRec(1);
    r[10] = 'Z';                                          // a different name byte...
    const uint32_t fix = sig::crc32(r.data(), r.size() - 4);   // ...and a valid record again
    for (int i = 0; i < 4; ++i) r[r.size() - 4 + i] = uint8_t(fix >> (8 * i));
    CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
    const uint32_t entry = uint32_t(probe.f[0].size() - base.size());
    CHECK_EQ(entry, 1328);
    const auto newRows = dump(&st.ps);
    CHECK(newRows != oldRows);
    cutEveryPrefix("put-replace", base, entry, oldRows, newRows, [&](Store& s) {
      char kk[64];
      uint32_t cc;
      put(&s.ps, r.data(), uint16_t(r.size()), kk, &cc);
    });
  }
  // a tombstone, at every prefix
  {
    RamFile probe;
    probe.f[0] = base;
    Store st(&probe);
    CHECK(del(&st.ps, "k001") == Err::Ok);
    const uint32_t entry = uint32_t(probe.f[0].size() - base.size());
    const auto newRows = dump(&st.ps);
    CHECK(newRows != oldRows);
    cutEveryPrefix("delete", base, entry, oldRows, newRows, [&](Store& s) { del(&s.ps, "k001"); });
  }
}

// Cuts at the other mutating operations of a put: the sync that does not happen (the entry is whole but
// not durable: either state is allowed, a third never is), and the truncate that undoes a failed append.
static void testPutCutAtSyncAndUndo() {
  const auto base = baseStore();
  const auto oldRows = rowsOf(base);
  RamFile probe;
  probe.f[0] = base;
  Store st(&probe);
  const auto r = smallRec("new_small", "n", 7);
  char k[64];
  uint32_t c;
  CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
  const auto newRows = dump(&st.ps);
  for (int variant = 0; variant < 2; ++variant) {         // 0: the cut hits the sync; 1: the sync fails, the cut hits the undo
    RamFile rf;
    rf.f[0] = base;
    Store s2(&rf);
    rf.resetCounters();
    if (variant == 0) rf.cut_at = 2;
    else { rf.fail_sync_at = 1; rf.cut_at = 3; }
    put(&s2.ps, r.data(), uint16_t(r.size()), k, &c);
    CHECK(rf.dead);
    RamFile after;
    after.f[0] = rf.f[0];
    Store re(&after);
    ++g_cases;
    const auto rows = dump(&re.ps);
    if (re.openErr != Err::Ok || (rows != oldRows && rows != newRows)) { ++g_third; CHECK(false); }
  }
}

static void testHeaderCuts() {
  RamFile whole;
  Store ws(&whole);
  CHECK(ws.openErr == Err::Ok);
  const std::vector<uint8_t> header = whole.f[0];
  CHECK_EQ(header.size(), 16);
  int hc = 0;
  for (size_t n = 0; n < 16; ++n) {                       // the header cut at every length
    RamFile rf;
    rf.f[0].assign(header.begin(), header.begin() + n);
    Store st(&rf);
    ++hc;
    ++g_cases;
    CHECK(st.openErr == Err::Ok);
    CHECK_EQ(rf.f[0].size(), 16);                         // a new, whole header
    CHECK_EQ(stats(&st.ps).records, 0);
    char k[64];
    uint32_t c;
    const auto r = smallRec("first");
    CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
    Store re(&rf);
    CHECK_EQ(stats(&re.ps).records, 1);
    if (n > 0) CHECK_EQ(stats(&st.ps).truncated_at_open, 1);
  }
  // a power cut while a new store writes its header
  for (uint32_t keep = 0; keep < 16; ++keep) {
    RamFile rf;
    rf.cut_at = 1;
    rf.cut_keep = keep;
    Store st(&rf);
    RamFile after;
    after.f[0] = rf.f[0];
    Store re(&after);
    ++g_cases;
    CHECK(re.openErr == Err::Ok);
    CHECK_EQ(stats(&re.ps).records, 0);
  }
  printf("header_cut_cases=%d\n", hc);
  const char* dir = "contracts/fixtures/profile_store/";
  {
    RamFile rf;
    rf.f[0] = readFile(std::string(dir) + "pack_header_bad_with_data.sgpk");
    Store st(&rf);
    printf("header_bad_with_data=%s\n", st.openErr == Err::Ok && stats(&st.ps).damaged == 1 ? "damaged" : "WRONG");
  }
  {
    RamFile rf;
    rf.f[0] = readFile(std::string(dir) + "pack_header_bad_no_data.sgpk");
    Store st(&rf);
    printf("header_bad_no_data=%s\n", st.openErr == Err::Damaged ? "Damaged" : "WRONG");
  }
  {
    RamFile rf;
    rf.f[0] = readFile(std::string(dir) + "pack_newer_version.sgpk");
    Store st(&rf);
    printf("header_newer_version=%s\n", st.openErr == Err::Version ? "Version" : "WRONG");
  }
}

// A cut at every mutating operation of a compaction: the live set is the same before and after, the pack
// is whole, and the temporary is gone after the next open.
static void testCompactionCuts() {
  RamFile seedFile;
  {
    Store st(&seedFile);
    char k[64];
    uint32_t c;
    for (int i = 0; i < 5; ++i) {
      const auto r = smallRec(keyName(unsigned(i)).c_str(), "n", uint16_t(3 + i));
      CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
    }
    for (int i = 0; i < 3; ++i) {
      const auto r = smallRec("k002", "again", uint16_t(10 + i));
      CHECK(put(&st.ps, r.data(), uint16_t(r.size()), k, &c) == Err::Ok);
    }
    CHECK(del(&st.ps, "k004") == Err::Ok);
  }
  const auto base = seedFile.f[0];
  const auto live = rowsOf(base);
  int ops = 0;
  {
    RamFile rf;
    rf.f[0] = base;
    Store st(&rf);
    rf.resetCounters();
    CHECK(compact(&st.ps) == Err::Ok);
    ops = rf.mutating;
  }
  CHECK(ops >= 4);
  int cases = 0;
  for (int cut = 1; cut <= ops; ++cut) {
    for (uint32_t keep : {0u, 7u, 100u}) {
      RamFile rf;
      rf.f[0] = base;
      Store st(&rf);
      rf.resetCounters();
      rf.cut_at = cut;
      rf.cut_keep = keep;
      const Err e = compact(&st.ps);
      CHECK(rf.dead);
      CHECK(e == Err::Io);
      RamFile after;
      after.f[0] = rf.f[0];
      after.f[1] = rf.f[1];
      Store re(&after);
      ++cases;
      ++g_cases;
      if (re.openErr != Err::Ok || dump(&re.ps) != live || stats(&re.ps).damaged || after.f[1].size() != 0) {
        ++g_third;
        printf("FAIL compaction cut at op %d keep %u\n", cut, keep);
        CHECK(false);
      }
    }
  }
  printf("compact_cut_cases=%d\n", cases);
}

int main() {
  testPutCuts();
  testPutCutAtSyncAndUndo();
  testCompactionCuts();
  testHeaderCuts();
  printf("powercut_cases=%d\n", g_cases);
  printf("third_state=%d\n", g_third);
  return sigtest::finish("test_rec_store_powercut");
}

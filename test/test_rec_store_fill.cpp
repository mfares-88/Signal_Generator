// test_rec_store_fill.cpp - the capacity figures of plan 20 section 6.4 (m-5): 1,000 small records fit 262,144
// bytes; 197 records of the largest entry fit; more live keys than the index holds opens read-only; with a
// row cache, list reads no file (section 21.5, D-L25).
// Prints fill_records, fill_bytes, reopen_equal, overflow_code, fill_large_records, idx_overflow,
// idx_overflow_compact, list_file_reads.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "rec_ram_file.h"
#include "sig_test_util.h"

using namespace rec;
using namespace rectest;

static bool putOne(Store& st, const std::vector<uint8_t>& r, Err* e) {
  char k[64];
  uint32_t c;
  *e = put(&st.ps, r.data(), uint16_t(r.size()), k, &c);
  return *e == Err::Ok;
}

int main() {
  // --- 1,000 small records ---
  RamFile rf;
  uint32_t fillRecords = 0, fillBytes = 0;
  std::vector<std::string> rowsBefore;
  const char* overflow = "NOT-RUN";
  {
    Store st(&rf, 1000, 262144);
    Err e = Err::Ok;
    for (unsigned i = 0; i < 1000; ++i) {
      const auto r = smallRec(keyName(i).c_str(), "fill", uint16_t(2 + (i % 50)));
      CHECK(putOne(st, r, &e));
    }
    fillRecords = stats(&st.ps).records;
    fillBytes = stats(&st.ps).file_bytes;
    CHECK_EQ(rf.f[0].size(), fillBytes);
    Err e2 = Err::Ok;
    putOne(st, smallRec("zz_one_more", "x"), &e2);
    overflow = errName(e2);
    CHECK(e2 == Err::Full);
    CHECK_EQ(stats(&st.ps).records, 1000);               // the failed put changed nothing
    rowsBefore = dump(&st.ps);
  }
  CHECK_EQ(rowsBefore.size(), 1000);
  bool reopenEqual;
  {
    Store re(&rf, 1000, 262144);
    CHECK(re.openErr == Err::Ok);
    reopenEqual = dump(&re.ps) == rowsBefore && stats(&re.ps).records == 1000 && stats(&re.ps).generation == 1000;
    // every record reads back as written
    uint8_t d[1300];
    uint16_t n;
    for (unsigned i = 0; i < 1000; i += 37) {
      const auto want = smallRec(keyName(i).c_str(), "fill", uint16_t(2 + (i % 50)));
      CHECK(get(&re.ps, keyName(i).c_str(), d, sizeof d, &n) == Err::Ok);
      CHECK_EQ(n, want.size());
      CHECK(memcmp(d, want.data(), n) == 0);
    }
  }
  // a deleted key frees a slot for a new one (on a copy: the pack below stays as filled)
  {
    RamFile copy;
    copy.f[0] = rf.f[0];
    Store st(&copy, 1000, 262144);
    CHECK(del(&st.ps, "k500") == Err::Ok);
    Err e = Err::Ok;
    CHECK(putOne(st, smallRec("zz_replaces", "x"), &e));
    CHECK_EQ(stats(&st.ps).records, 1000);
  }

  // --- the largest entries: 63-byte key, 1,247-byte record, an entry of 1,328 bytes ---
  uint32_t large = 0;
  {
    RamFile lf;
    Store st(&lf, 1000, 262144);
    Err e = Err::Ok;
    for (unsigned i = 0; i < 300; ++i) {
      if (!putOne(st, bigRec(i), &e)) break;
      ++large;
    }
    CHECK(e == Err::Full);
    CHECK(stats(&st.ps).file_bytes <= 262144);
    // the capacity is the byte limit: 16 + 197 * 1,328 = 261,632; a 198th would pass 262,144
    CHECK_EQ(stats(&st.ps).file_bytes, 16 + 197 * 1328);
  }

  // --- more live keys than the index: read-only ---
  const char* idxOverflow = "NOT-RUN";
  const char* idxCompact = "NOT-RUN";
  {
    Store st(&rf, 500, 262144);                           // the pack holds 1,000 live keys
    CHECK(st.openErr == Err::Ok);
    const Stats s = stats(&st.ps);
    CHECK_EQ(s.records, 500);
    CHECK_EQ(s.overflow, 1);
    CHECK_EQ(s.dropped, 500);
    const std::vector<uint8_t> pack = rf.f[0];
    Err pe = Err::Ok, de, ce;
    putOne(st, smallRec("zz_new_key", "x"), &pe);
    de = del(&st.ps, "k000");
    ce = compact(&st.ps);
    const bool readOnly = pe == Err::Full && de == Err::Full && rf.f[0] == pack;
    uint8_t d[1300];
    uint16_t n;
    CHECK(get(&st.ps, "k000", d, sizeof d, &n) == Err::Ok);   // reads work
    idxOverflow = readOnly ? "readonly" : "WRONG";
    idxCompact = errName(ce);
    CHECK(rf.f[0] == pack);
  }

  // --- the row cache: listing the whole store reads no file ---
  uint64_t listReads = 0;
  {
    Store st(&rf, 1000, 262144, true);
    CHECK(st.openErr == Err::Ok);
    rf.resetCounters();
    std::vector<Row> rows(32);
    uint32_t from = 0, total = 0;
    for (;;) {
      const uint32_t n = list(&st.ps, from, rows.data(), 32);
      total += n;
      if (n < 32) break;
      from += n;
    }
    CHECK_EQ(total, 1000);
    char nm[64];
    CHECK(name(&st.ps, "k010", nm) == Err::Ok);
    CHECK(strcmp(nm, "fill") == 0);
    listReads = rf.reads;
    // without a cache the same listing reads the file
    Store plain(&rf, 1000, 262144, false);
    rf.resetCounters();
    from = 0;
    for (;;) {
      const uint32_t n = list(&plain.ps, from, rows.data(), 32);
      if (n < 32) break;
      from += n;
    }
    CHECK(rf.reads > 0);
  }

  printf("fill_records=%u\n", unsigned(fillRecords));
  printf("fill_bytes=%u\n", unsigned(fillBytes));
  printf("reopen_equal=%d\n", reopenEqual ? 1 : 0);
  printf("overflow_code=%s\n", overflow);
  printf("fill_large_records=%u\n", unsigned(large));
  printf("idx_overflow=%s\n", idxOverflow);
  printf("idx_overflow_compact=%s\n", idxCompact);
  printf("list_file_reads=%u\n", unsigned(listReads));
  return sigtest::finish("test_rec_store_fill");
}

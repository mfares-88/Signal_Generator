// test_rec_store.cpp - core/rec_store (cycle 20 gate L2, plan 20 section 6.4 and 21.5): put, get, delete, list,
// compaction, the open rules against the pack fixtures of contracts/fixtures/profile_store, the row cache.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "rec_ram_file.h"
#include "sig_test_util.h"

using namespace rec;
using namespace rectest;

static const char* kPacks = "contracts/fixtures/profile_store/";

static std::vector<uint8_t> readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> v((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return v;
}

static Err putRec(Store& st, const std::vector<uint8_t>& r, std::string* key = nullptr) {
  char k[64];
  uint32_t crc = 0;
  const Err e = put(&st.ps, r.data(), uint16_t(r.size()), k, &crc);
  if (e == Err::Ok) {
    CHECK_EQ(crc, recCrc(r));
    if (key) *key = k;
  }
  return e;
}

static void testNewStoreAndBasics() {
  RamFile rf;
  Store st(&rf);
  CHECK(st.openErr == Err::Ok);
  CHECK_EQ(rf.f[0].size(), 16);                       // the header was written
  CHECK(memcmp(rf.f[0].data(), "SGPK", 4) == 0);
  Stats s = stats(&st.ps);
  CHECK_EQ(s.records, 0);
  CHECK_EQ(s.generation, 0);
  CHECK_EQ(s.file_bytes, 16);
  CHECK_EQ(s.damaged, 0);
  CHECK_EQ(s.overflow, 0);

  const auto a = smallRec("alpha", "Alpha", 6);
  const auto b = smallRec("beta", "Beta", 8);
  std::string k;
  CHECK(putRec(st, b, &k) == Err::Ok);
  CHECK(k == "beta");
  CHECK(putRec(st, a, &k) == Err::Ok);
  CHECK(k == "alpha");
  s = stats(&st.ps);
  CHECK_EQ(s.records, 2);
  CHECK_EQ(s.generation, 2);
  CHECK_EQ(s.file_bytes, rf.f[0].size());

  // list is ordered by key bytes, not by arrival
  Row rows[4];
  CHECK_EQ(list(&st.ps, 0, rows, 4), 2);
  CHECK(strcmp(rows[0].key, "alpha") == 0);
  CHECK(strcmp(rows[1].key, "beta") == 0);
  CHECK_EQ(rows[0].rec_len, a.size());
  CHECK_EQ(rows[0].crc, recCrc(a));
  CHECK_EQ(list(&st.ps, 1, rows, 4), 1);
  CHECK(strcmp(rows[0].key, "beta") == 0);
  CHECK_EQ(list(&st.ps, 2, rows, 4), 0);              // past the end
  CHECK_EQ(list(&st.ps, 99, rows, 4), 0);
  CHECK_EQ(list(&st.ps, 0, rows, 1), 1);              // max honoured

  uint8_t dst[1300];
  uint16_t n = 0;
  CHECK(get(&st.ps, "alpha", dst, sizeof dst, &n) == Err::Ok);
  CHECK_EQ(n, a.size());
  CHECK(memcmp(dst, a.data(), a.size()) == 0);
  CHECK(get(&st.ps, "gamma", dst, sizeof dst, &n) == Err::NotFound);
  CHECK(get(&st.ps, "alpha", dst, 10, &n) == Err::TooLarge);   // destination too small

  // replace: the newest wins, the count stays
  const auto a2 = smallRec("alpha", "Alpha two", 12);
  CHECK(putRec(st, a2) == Err::Ok);
  CHECK_EQ(stats(&st.ps).records, 2);
  CHECK_EQ(stats(&st.ps).generation, 3);
  CHECK(get(&st.ps, "alpha", dst, sizeof dst, &n) == Err::Ok);
  CHECK_EQ(n, a2.size());
  CHECK(memcmp(dst, a2.data(), n) == 0);
  // the live bytes: 16 + entry sizes of the two live records
  const uint32_t ea = 16 + ((5 + a2.size() + 3) & ~3u), eb = 16 + ((4 + b.size() + 3) & ~3u);
  CHECK_EQ(stats(&st.ps).live_bytes, 16 + ea + eb);

  // delete: the second delete is NOT_FOUND, the tombstone survives a reopen
  CHECK(del(&st.ps, "beta") == Err::Ok);
  CHECK(del(&st.ps, "beta") == Err::NotFound);
  CHECK_EQ(stats(&st.ps).records, 1);
  CHECK_EQ(stats(&st.ps).generation, 4);
  CHECK(get(&st.ps, "beta", dst, sizeof dst, &n) == Err::NotFound);
  const auto before = dump(&st.ps);
  Store re(&rf);
  CHECK(re.openErr == Err::Ok);
  CHECK(dump(&re.ps) == before);
  CHECK_EQ(stats(&re.ps).generation, 4);     // valid entries at open: 3 puts + 1 tombstone
  CHECK_EQ(stats(&re.ps).records, 1);
}

static void testValidation() {
  RamFile rf;
  Store st(&rf);
  char k[64];
  uint32_t crc;
  const auto good = smallRec("ok1");
  std::vector<uint8_t> bad = good;
  bad[bad.size() / 2] ^= 0x40;
  CHECK(put(&st.ps, bad.data(), uint16_t(bad.size()), k, &crc) == Err::BadRecord);
  CHECK(put(&st.ps, good.data(), 4, k, &crc) == Err::BadRecord);                  // too short
  std::vector<uint8_t> huge(1248, 1);
  CHECK(put(&st.ps, huge.data(), uint16_t(huge.size()), k, &crc) == Err::TooLarge);
  CHECK(put(&st.ps, nullptr, 20, k, &crc) == Err::BadArgs);
  CHECK(put(&st.ps, good.data(), uint16_t(good.size()), nullptr, &crc) == Err::BadArgs);
  CHECK(put(&st.ps, good.data(), uint16_t(good.size()), k, nullptr) == Err::BadArgs);
  CHECK_EQ(rf.f[0].size(), 16);                          // nothing written by any of them
  CHECK_EQ(stats(&st.ps).generation, 0);
  // a record whose key is not a key: the codec says BadKey
  std::vector<uint8_t> bk = good;
  bk[6] = '-';                                           // first key byte: the record CRC is wrong now
  CHECK(put(&st.ps, bk.data(), uint16_t(bk.size()), k, &crc) == Err::BadRecord);
  const uint32_t fix = sig::crc32(bk.data(), bk.size() - 4);   // CRC repaired: the key itself is bad
  for (int i = 0; i < 4; ++i) bk[bk.size() - 4 + i] = uint8_t(fix >> (8 * i));
  CHECK(put(&st.ps, bk.data(), uint16_t(bk.size()), k, &crc) == Err::BadKey);
  uint8_t dst[64];
  uint16_t n;
  CHECK(get(&st.ps, "", dst, sizeof dst, &n) == Err::BadKey);
  CHECK(get(&st.ps, "has-dash", dst, sizeof dst, &n) == Err::BadKey);
  std::string long64(64, 'a');
  CHECK(get(&st.ps, long64.c_str(), dst, sizeof dst, &n) == Err::BadKey);
  CHECK(del(&st.ps, "has space") == Err::BadKey);
  CHECK(get(&st.ps, nullptr, dst, sizeof dst, &n) == Err::BadArgs);
  CHECK(get(&st.ps, "ok1", nullptr, 10, &n) == Err::BadArgs);
  CHECK(get(&st.ps, "ok1", dst, sizeof dst, nullptr) == Err::BadArgs);
  CHECK(del(&st.ps, nullptr) == Err::BadArgs);
  CHECK(open(nullptr, rf.ops(), st.idx.data(), 10, st.buf.data(), uint32_t(st.buf.size()), 1000) == Err::BadArgs);
  PackStore ps2;
  memset(&ps2, 0, sizeof ps2);
  CHECK(open(&ps2, rf.ops(), st.idx.data(), 0, st.buf.data(), uint32_t(st.buf.size()), 1000) == Err::BadArgs);
  CHECK(open(&ps2, rf.ops(), st.idx.data(), 10, st.buf.data(), 100, 1000) == Err::BadArgs);   // buffer < 1,328
  RowCache three[3];
  CHECK(open(&ps2, rf.ops(), st.idx.data(), 10, st.buf.data(), uint32_t(st.buf.size()), 1000, three, 3) == Err::BadArgs);   // cache < index
  CHECK(strcmp(errName(Err::Io), "Io") == 0);
  CHECK(strcmp(errName(Err::Version), "Version") == 0);
}

// Every record of a store is listed with the right row, ordered, over many pages.
static void testOrderAndPaging() {
  RamFile rf;
  Store st(&rf);
  for (unsigned i = 0; i < 70; ++i) {
    const unsigned j = (i * 37) % 70;                   // a permutation: arrival order is not key order
    CHECK(putRec(st, smallRec(keyName(j).c_str(), "n", uint16_t(2 + j))) == Err::Ok);
  }
  const auto d = dump(&st.ps);
  CHECK_EQ(d.size(), 70);
  for (unsigned i = 0; i < d.size(); ++i) CHECK(d[i].compare(0, 4, keyName(i)) == 0);
  Store re(&rf);
  CHECK(dump(&re.ps) == d);
  // binary-search insertion stays correct after replace and delete around the middle
  CHECK(del(&st.ps, "k035") == Err::Ok);
  CHECK(putRec(st, smallRec("k035", "back", 3)) == Err::Ok);
  CHECK(dump(&st.ps).size() == 70);
}

// ---- pack fixtures -------------------------------------------------------------------------------

struct PackRow {
  std::string file, open;
  long long records = -1, entries = -1, damaged = 0, truncated_at = -1, idx_cap = 1000, overflow = 0, dropped = 0;
  bool rewritten = false;
  std::vector<std::string> keys;
  bool hasKeys = false;
};

static std::string valueAfter(const std::string& seg, const char* key) {
  const std::string pat = std::string("\"") + key + "\": ";
  const size_t at = seg.find(pat);
  if (at == std::string::npos) return "";
  size_t b = at + pat.size();
  size_t e = seg.find_first_of(",\n}", b);
  return seg.substr(b, e - b);
}
static std::string unq(const std::string& s) {
  return s.size() >= 2 && s[0] == '"' ? s.substr(1, s.size() - 2) : s;
}
static std::vector<PackRow> parsePacks() {
  std::ifstream in(std::string(kPacks) + "packs.json");
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string all = ss.str();
  std::vector<PackRow> rows;
  size_t at = 0;
  while ((at = all.find("\"file\": ", at)) != std::string::npos) {
    size_t next = all.find("\"file\": ", at + 8);
    const std::string seg = all.substr(at, next == std::string::npos ? std::string::npos : next - at);
    PackRow r;
    r.file = unq(valueAfter(seg, "file"));
    r.open = unq(valueAfter(seg, "open"));
    auto num = [&](const char* k, long long def) {
      const std::string v = valueAfter(seg, k);
      return (v.empty() || v == "null") ? def : atoll(v.c_str());
    };
    r.records = num("records", -1);
    r.entries = num("entries", -1);
    r.damaged = num("damaged", 0);
    r.truncated_at = num("truncated_at", -1);
    r.idx_cap = num("idx_cap", 1000);
    r.overflow = num("overflow", 0);
    r.dropped = num("dropped", 0);
    r.rewritten = valueAfter(seg, "rewritten") == "true";
    const size_t kb = seg.find("\"keys\": [");
    if (kb != std::string::npos) {
      r.hasKeys = true;
      const size_t ke = seg.find(']', kb);
      size_t p = seg.find('[', kb) + 1;
      while (true) {
        const size_t q1 = seg.find('"', p);
        if (q1 == std::string::npos || q1 > ke) break;
        const size_t q2 = seg.find('"', q1 + 1);
        r.keys.push_back(seg.substr(q1 + 1, q2 - q1 - 1));
        p = q2 + 1;
      }
    }
    rows.push_back(r);
    at += 8;
  }
  return rows;
}

static Err parseErr(const std::string& s) {
  if (s == "Ok") return Err::Ok;
  if (s == "Damaged") return Err::Damaged;
  if (s == "Version") return Err::Version;
  return Err::BadArgs;
}

static void testPackFixtures() {
  const auto rows = parsePacks();
  CHECK(rows.size() >= 13);
  int checked = 0;
  for (const PackRow& r : rows) {
    const auto data = readFile(std::string(kPacks) + r.file);
    CHECK(!data.empty());
    RamFile rf;
    rf.f[0] = data;
    Store st(&rf, uint32_t(r.idx_cap));
    char what[96];
    snprintf(what, sizeof what, "%s", r.file.c_str());
    if (st.openErr != parseErr(r.open)) { printf("FAIL %s open=%s\n", what, errName(st.openErr)); CHECK(false); continue; }
    ++checked;
    CHECK(st.openErr == parseErr(r.open));
    if (st.openErr == Err::Version) {
      CHECK(rf.f[0] == data);                       // not touched
      CHECK_EQ(rf.writes, 0);
      uint8_t d[8];
      uint16_t n;
      CHECK(get(&st.ps, "k000", d, sizeof d, &n) == Err::Version);
      char k[64];
      uint32_t c;
      const auto rec = smallRec("zz");
      CHECK(put(&st.ps, rec.data(), uint16_t(rec.size()), k, &c) == Err::Version);
      CHECK(del(&st.ps, "k000") == Err::Version);
      CHECK(compact(&st.ps) == Err::Version);
      CHECK(rf.f[0] == data);
      continue;
    }
    if (st.openErr == Err::Damaged) {               // header bad, no valid entry: untouched, zero records
      CHECK(rf.f[0] == data);
      CHECK_EQ(stats(&st.ps).records, 0);
      continue;
    }
    const Stats s = stats(&st.ps);
    if (r.records >= 0) CHECK_EQ(s.records, r.records);
    if (r.entries >= 0 && r.overflow == 0) CHECK_EQ(s.generation, r.entries);
    CHECK_EQ(s.damaged, r.damaged);
    CHECK_EQ(s.overflow, r.overflow);
    CHECK_EQ(s.dropped, r.dropped);
    if (r.truncated_at >= 0) CHECK_EQ(s.truncated_at_open, 1);
    else CHECK_EQ(s.truncated_at_open, 0);
    if (r.truncated_at >= 0 && !r.rewritten) CHECK_EQ(rf.f[0].size(), r.truncated_at);
    if (r.rewritten) {
      CHECK_EQ(rf.f[0].size(), 16);
      CHECK(memcmp(rf.f[0].data(), "SGPK", 4) == 0);
      CHECK_EQ(s.records, 0);
    }
    if (r.hasKeys && r.overflow == 0) {
      const auto d = dump(&st.ps);
      CHECK_EQ(d.size(), r.keys.size());
      for (size_t i = 0; i < d.size() && i < r.keys.size(); ++i) CHECK(d[i].compare(0, r.keys[i].size() + 1, r.keys[i] + ":") == 0);
    }
    if (s.damaged == 0 && s.overflow == 0) {
      // writable: one put and one reopen
      CHECK(putRec(st, smallRec("zz_new")) == Err::Ok);
      Store re(&rf, uint32_t(r.idx_cap));
      CHECK(re.openErr == Err::Ok);
      CHECK_EQ(stats(&re.ps).records, s.records + 1);
    }
  }
  CHECK_EQ(checked, rows.size());
}

static void testDamagedWritesRefusedUntilCompact() {
  RamFile rf;
  rf.f[0] = readFile(std::string(kPacks) + "pack_damaged_middle.sgpk");
  Store st(&rf);
  CHECK(st.openErr == Err::Ok);
  CHECK_EQ(stats(&st.ps).damaged, 1);
  CHECK_EQ(rf.f[0].size(), 224);                        // nothing truncated, nothing repaired
  char k[64];
  uint32_t c;
  const auto rec = smallRec("zz");
  const uint64_t w0 = rf.writes;
  CHECK(put(&st.ps, rec.data(), uint16_t(rec.size()), k, &c) == Err::Damaged);
  CHECK(del(&st.ps, "k000") == Err::Damaged);
  CHECK_EQ(rf.writes, w0);
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, "k002", d, sizeof d, &n) == Err::Ok);   // reads work
  const auto live = dump(&st.ps);
  CHECK(compact(&st.ps) == Err::Ok);
  CHECK_EQ(stats(&st.ps).damaged, 0);
  CHECK(dump(&st.ps) == live);
  CHECK(putRec(st, rec) == Err::Ok);
  Store re(&rf);
  CHECK_EQ(stats(&re.ps).damaged, 0);
  CHECK_EQ(stats(&re.ps).records, 4);

  // header bad, a valid entry: damaged, compact writes a good header
  RamFile rf2;
  rf2.f[0] = readFile(std::string(kPacks) + "pack_header_bad_with_data.sgpk");
  Store s2(&rf2);
  CHECK_EQ(stats(&s2.ps).damaged, 1);
  CHECK(compact(&s2.ps) == Err::Ok);
  Store r2(&rf2);
  CHECK_EQ(stats(&r2.ps).damaged, 0);
  CHECK_EQ(stats(&r2.ps).records, 4);

  // header bad, no valid entry: Damaged at open; compact starts again, explicitly
  RamFile rf3;
  rf3.f[0] = readFile(std::string(kPacks) + "pack_header_bad_no_data.sgpk");
  Store s3(&rf3);
  CHECK(s3.openErr == Err::Damaged);
  CHECK(put(&s3.ps, rec.data(), uint16_t(rec.size()), k, &c) == Err::Damaged);
  CHECK(compact(&s3.ps) == Err::Ok);
  CHECK_EQ(rf3.f[0].size(), 16);
  CHECK(putRec(s3, rec) == Err::Ok);
  Store r3(&rf3);
  CHECK(r3.openErr == Err::Ok);
  CHECK_EQ(stats(&r3.ps).records, 1);
}

static void testIndexOverflowIsReadOnly() {
  RamFile rf;
  rf.f[0] = readFile(std::string(kPacks) + "pack_70.sgpk");
  const std::vector<uint8_t> orig = rf.f[0];
  Store st(&rf, 50);
  CHECK(st.openErr == Err::Ok);
  const Stats s = stats(&st.ps);
  CHECK_EQ(s.records, 50);
  CHECK_EQ(s.overflow, 1);
  CHECK_EQ(s.dropped, 20);
  char k[64];
  uint32_t c;
  const auto rec = smallRec("zz");
  CHECK(put(&st.ps, rec.data(), uint16_t(rec.size()), k, &c) == Err::Full);
  CHECK(del(&st.ps, "k000") == Err::Full);
  CHECK(compact(&st.ps) == Err::Full);
  CHECK(rf.f[0] == orig);                                // nothing was written
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, "k000", d, sizeof d, &n) == Err::Ok);
}

static void testCompaction() {
  RamFile rf;
  Store st(&rf);
  for (int i = 0; i < 10; ++i) CHECK(putRec(st, smallRec("a", "x", uint16_t(2 + i))) == Err::Ok);   // 10 versions of one key
  CHECK(putRec(st, smallRec("b")) == Err::Ok);
  CHECK(putRec(st, smallRec("c")) == Err::Ok);
  CHECK(del(&st.ps, "c") == Err::Ok);
  const auto live = dump(&st.ps);
  const uint32_t big = stats(&st.ps).file_bytes;
  CHECK_EQ(stats(&st.ps).generation, 13);
  CHECK(compact(&st.ps) == Err::Ok);
  const Stats s = stats(&st.ps);
  CHECK(s.file_bytes < big);
  CHECK_EQ(s.file_bytes, s.live_bytes);                 // nothing dead is left
  CHECK_EQ(s.generation, 2);                            // the live records
  CHECK_EQ(s.records, 2);
  CHECK_EQ(rf.f[1].size(), 0);                          // the temporary is gone
  CHECK(dump(&st.ps) == live);
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, "a", d, sizeof d, &n) == Err::Ok);
  CHECK(putRec(st, smallRec("d")) == Err::Ok);          // seq continues after the compaction
  Store re(&rf);
  CHECK(re.openErr == Err::Ok);
  CHECK_EQ(stats(&re.ps).records, 3);
  CHECK_EQ(stats(&re.ps).generation, 3);

  // a temporary left by an earlier failure is removed at open
  RamFile rf2;
  rf2.f[0] = rf.f[0];
  rf2.f[1] = {1, 2, 3, 4, 5};
  Store st2(&rf2);
  CHECK(st2.openErr == Err::Ok);
  CHECK_EQ(rf2.f[1].size(), 0);
  CHECK(dump(&st2.ps) == dump(&re.ps));
  // compacting an empty store leaves the header
  RamFile rf3;
  Store st3(&rf3);
  CHECK(compact(&st3.ps) == Err::Ok);
  CHECK_EQ(rf3.f[0].size(), 16);
}

// Limits: max_bytes and idx_cap. A put over a limit compacts once, then answers Full.
static void testLimitsCompactOnce() {
  RamFile rf;
  Store st(&rf, 1000, 700);                             // 700 bytes of file
  const auto r = smallRec("key1", "n", 4);              // an entry of about 70 bytes
  int ok = 0;
  for (int i = 0; i < 100; ++i) {                       // the same key over and over: compaction reclaims the dead entries
    if (putRec(st, r) == Err::Ok) ++ok;
  }
  CHECK_EQ(ok, 100);
  CHECK(stats(&st.ps).file_bytes <= 700);
  // distinct keys: the live set fills up, then Full, and the store is still consistent
  int n = 0;
  Err e = Err::Ok;
  for (int i = 0; i < 100 && e == Err::Ok; ++i, ++n) e = putRec(st, smallRec(keyName(unsigned(i)).c_str(), "n", 4));
  CHECK(e == Err::Full);
  CHECK(stats(&st.ps).file_bytes <= 700);
  const auto d = dump(&st.ps);
  Store re(&rf, 1000, 700);
  CHECK(dump(&re.ps) == d);
  // the index limit
  RamFile rf2;
  Store s2(&rf2, 3);
  CHECK(putRec(s2, smallRec("a")) == Err::Ok);
  CHECK(putRec(s2, smallRec("b")) == Err::Ok);
  CHECK(putRec(s2, smallRec("c")) == Err::Ok);
  CHECK(putRec(s2, smallRec("d")) == Err::Full);
  CHECK(putRec(s2, smallRec("c", "again")) == Err::Ok);   // a replace needs no slot
  CHECK(del(&s2.ps, "a") == Err::Ok);
  CHECK(putRec(s2, smallRec("d")) == Err::Ok);
  CHECK_EQ(stats(&s2.ps).records, 3);
}

// With a row cache: list and key lookup read no file; the name comes from the cache; a get is one read.
static void testRowCache() {
  RamFile rf;
  {
    Store st(&rf);
    CHECK(putRec(st, smallRec("zeta", "Zeta name")) == Err::Ok);
    CHECK(putRec(st, smallRec("alpha", "Alpha name")) == Err::Ok);
    CHECK(putRec(st, smallRec("mid", "")) == Err::Ok);
  }
  Store st(&rf, 1000, 262144, true);
  CHECK(st.openErr == Err::Ok);
  rf.resetCounters();
  Row rows[8];
  CHECK_EQ(list(&st.ps, 0, rows, 8), 3);
  CHECK(strcmp(rows[0].key, "alpha") == 0);
  char nm[64];
  CHECK(name(&st.ps, "alpha", nm) == Err::Ok);
  CHECK(strcmp(nm, "Alpha name") == 0);
  CHECK(name(&st.ps, "mid", nm) == Err::Ok);
  CHECK(strcmp(nm, "") == 0);
  CHECK(name(&st.ps, "nope", nm) == Err::NotFound);
  CHECK_EQ(rf.reads, 0);                                // list and name read no file
  uint8_t d[1300];
  uint16_t n;
  CHECK(get(&st.ps, "zeta", d, sizeof d, &n) == Err::Ok);
  CHECK_EQ(rf.reads, 1);                                // a stored record is one read
  CHECK(get(&st.ps, "none", d, sizeof d, &n) == Err::NotFound);
  CHECK_EQ(rf.reads, 1);                                // a miss reads nothing
  // the cache follows put, delete and compaction
  CHECK(putRec(st, smallRec("beta", "Beta name")) == Err::Ok);
  CHECK(putRec(st, smallRec("alpha", "Alpha 2")) == Err::Ok);
  CHECK(del(&st.ps, "zeta") == Err::Ok);
  CHECK(compact(&st.ps) == Err::Ok);
  rf.reads = 0;
  CHECK_EQ(list(&st.ps, 0, rows, 8), 3);
  CHECK(strcmp(rows[0].key, "alpha") == 0 && strcmp(rows[1].key, "beta") == 0 && strcmp(rows[2].key, "mid") == 0);
  CHECK(name(&st.ps, "alpha", nm) == Err::Ok);
  CHECK(strcmp(nm, "Alpha 2") == 0);
  CHECK(name(&st.ps, "beta", nm) == Err::Ok);
  CHECK(strcmp(nm, "Beta name") == 0);
  CHECK_EQ(rf.reads, 0);
  // the cache rows equal the file rows of an uncached store
  Store plain(&rf);
  CHECK(dump(&plain.ps) == dump(&st.ps));
  CHECK(name(&plain.ps, "beta", nm) == Err::Ok);       // without a cache the record is read
  CHECK(strcmp(nm, "Beta name") == 0);
}

int main() {
  testNewStoreAndBasics();
  testValidation();
  testOrderAndPaging();
  testPackFixtures();
  testDamagedWritesRefusedUntilCompact();
  testIndexOverflowIsReadOnly();
  testCompaction();
  testLimitsCompactOnce();
  testRowCache();
  return sigtest::finish("test_rec_store");
}

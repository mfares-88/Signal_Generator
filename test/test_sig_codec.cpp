// test_sig_codec.cpp - host test for core/sig_codec (cycle 13, G2).
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O2 -Icore test/test_sig_codec.cpp
//   core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp
// Usage: test_sig_codec [--fixture <path>]   (default: the committed profile_records.json)
// There is no write mode: the fixture is produced only by contracts/signal_model/reference_model.py.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "sig_codec/Record.h"
#include "sig_model/Profile.h"
#include "sig_golden_profiles.h"
#include "sig_test_util.h"

using namespace sig;
using namespace sigtest;

#define FAILMSG(t) do { ++checks(); fail(__FILE__, __LINE__, t); } while (0)

static const char* kDefaultFixture = "contracts/fixtures/profile_records/profile_records.json";

static void testCrc() {
  const uint8_t d[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK_EQ(crc32(d, 9), 0xCBF43926u);
  CHECK_EQ(crc32(d, 9, 0), 0xCBF43926u);
  CHECK_EQ(crc32(d + 4, 5, crc32(d, 4)), 0xCBF43926u);          // chained in two parts
  for (size_t cut = 0; cut <= 9; ++cut) CHECK_EQ(crc32(d + cut, 9 - cut, crc32(d, cut)), 0xCBF43926u);
  CHECK_EQ(crc32(nullptr, 0), 0);                                // empty input
  CHECK_EQ(crc32(d, 0), 0);
  CHECK_EQ(crc32(d, 0, 0x1234u), 0x1234u);                       // empty input keeps the running value
  const uint8_t z = 0;
  CHECK_EQ(crc32(&z, 1), 0xD202EF8Du);
}

static std::string hexOf(const uint8_t* b, size_t n) {
  static const char* h = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) { s += h[b[i] >> 4]; s += h[b[i] & 15]; }
  return s;
}

static Profile g_p, g_q;                // too large for small stacks: static test storage
static uint8_t g_buf[kMaxRecordBytes + 64];

// X4 (D38): the profile that the negatives, the bit flips and the prefixes are decoded into is
// the first member of this struct; a decoder that writes past the Profile changes the guard and
// the test prints FAIL lines instead of crashing.
static struct Guarded { Profile p; uint8_t guard[2048]; } g_gd;

static Status decodeGuarded(const uint8_t* b, size_t n, const char* name) {
  memset(&g_gd.p, 0x55, sizeof g_gd.p);
  memset(g_gd.guard, 0xC3, sizeof g_gd.guard);
  const Status s = decodeProfile(b, n, &g_gd.p);
  int changed = 0;
  for (uint8_t v : g_gd.guard) changed += v != 0xC3;
  ++checks();
  if (changed != 0) {
    char msg[200];
    snprintf(msg, sizeof msg, "%s: write past the Profile (%d guard bytes changed)", name, changed);
    fail(__FILE__, __LINE__, msg);
  }
  return s;
}

static bool allBytes(const uint8_t* b, size_t n, uint8_t v) {
  for (size_t i = 0; i < n; ++i) if (b[i] != v) return false;
  return true;
}

static int goldenIndex(const std::string& name) {
  for (int i = 0; i < kGoldenCount; ++i) if (name == goldenName(i)) return i;
  return -1;
}

static void testRecords(const RecordFixture& fx) {
  CHECK_EQ(fx.records.size(), kGoldenCount);
  CHECK_EQ(fx.records.size(), 13);                               // X1
  CHECK_EQ(fx.negatives.size(), 57);
  for (const FixtureRecord& r : fx.records) {
    const int gi = goldenIndex(r.name);
    if (gi < 0) { FAILMSG("fixture record has no golden profile"); continue; }
    char msg[160];
    snprintf(msg, sizeof msg, "record %s", r.name.c_str());
    Profile golden;
    CHECK(buildGolden(gi, &golden));
    CHECK_EQ(validateProfile(golden), (int)Status::Ok);
    CHECK_EQ(encodedSize(golden), r.length);
    CHECK_EQ(r.bytes.size(), r.length);
    size_t len = 12345;
    memset(g_buf, 0xAA, sizeof g_buf);
    const Status es = encodeProfile(golden, g_buf, sizeof g_buf, &len);
    CHECK_EQ((int)es, (int)Status::Ok);
    CHECK_EQ(len, r.length);
    ++checks();
    if (len != r.bytes.size() || memcmp(g_buf, r.bytes.data(), r.bytes.size()) != 0) {
      fail(__FILE__, __LINE__, msg);
      printf("  encoded  %s\n  fixture  %s\n", hexOf(g_buf, len < 200 ? len : 200).c_str(),
             hexOf(r.bytes.data(), r.bytes.size()).c_str());
    }
    for (size_t i = len; i < sizeof g_buf; ++i) if (g_buf[i] != 0xAA) { FAILMSG("write past len"); break; }
    // decode, compare with the golden profile, re-encode
    memset(&g_p, 0x55, sizeof g_p);
    const Status ds = decodeProfile(r.bytes.data(), r.bytes.size(), &g_p);
    CHECK_EQ((int)ds, (int)Status::Ok);
    CHECK(profilesEqual(g_p, golden));                  // X2: never memcmp over a Profile
    size_t len2 = 0;
    CHECK_EQ((int)encodeProfile(g_p, g_buf, sizeof g_buf, &len2), (int)Status::Ok);
    CHECK(len2 == r.bytes.size() && memcmp(g_buf, r.bytes.data(), len2) == 0);
  }
}

static void testNegatives(const RecordFixture& fx) {
  for (const FixtureRecord& r : fx.negatives) {
    const Status s = decodeGuarded(r.bytes.data(), r.bytes.size(), r.name.c_str());
    ++checks();
    if ((int)s != (int)r.status) {
      char msg[200];
      snprintf(msg, sizeof msg, "negative %s: status %d (%s), want %lld", r.name.c_str(), (int)s,
               statusName(s), r.status);
      fail(__FILE__, __LINE__, msg);
    }
    ++checks();
    if (!allZero(&g_gd.p, sizeof g_gd.p)) {
      char msg[200];
      snprintf(msg, sizeof msg, "negative %s: output profile not all-zero", r.name.c_str());
      fail(__FILE__, __LINE__, msg);
    }
  }
}

static void testFlipsAndPrefixes(const RecordFixture& fx) {
  long long flips = 0;
  for (const FixtureRecord& r : fx.records) {
    std::vector<uint8_t> b = r.bytes;
    for (size_t i = 0; i < b.size(); ++i)
      for (int bit = 0; bit < 8; ++bit) {
        b[i] ^= uint8_t(1u << bit);
        ++flips;
        ++checks();
        const Status s = decodeGuarded(b.data(), b.size(), r.name.c_str());
        if (s == Status::Ok) {
          char msg[160];
          snprintf(msg, sizeof msg, "bit flip accepted: %s byte %zu bit %d", r.name.c_str(), i, bit);
          fail(__FILE__, __LINE__, msg);
        } else if (!allZero(&g_gd.p, sizeof g_gd.p)) {
          fail(__FILE__, __LINE__, "bit flip: output not all-zero");
        }
        b[i] ^= uint8_t(1u << bit);
      }
    for (size_t n = 0; n < r.bytes.size(); ++n) {          // every proper prefix
      ++checks();
      if (decodeGuarded(r.bytes.data(), n, r.name.c_str()) == Status::Ok) {
        char msg[160];
        snprintf(msg, sizeof msg, "prefix accepted: %s length %zu", r.name.c_str(), n);
        fail(__FILE__, __LINE__, msg);
      }
    }
  }
  CHECK_EQ(flips, 4568);
}

static void testRandomRoundTrip() {
  Xorshift32 r(0x13C0FFEEu);
  for (int i = 0; i < 2000; ++i) {
    randomProfile(r, &g_p);
    if (validateProfile(g_p) != Status::Ok) { FAILMSG("generator made an invalid profile"); continue; }
    const size_t need = encodedSize(g_p);
    CHECK(need >= kMinRecordBytes && need <= kMaxRecordBytes);
    uint8_t a[kMaxRecordBytes], b[kMaxRecordBytes];
    size_t la = 0, lb = 0;
    CHECK_EQ((int)encodeProfile(g_p, a, sizeof a, &la), (int)Status::Ok);
    CHECK_EQ(la, need);
    CHECK_EQ((int)decodeProfile(a, la, &g_q), (int)Status::Ok);
    CHECK(profilesEqual(g_p, g_q));                      // X2
    CHECK_EQ((int)encodeProfile(g_q, b, sizeof b, &lb), (int)Status::Ok);
    CHECK(la == lb && memcmp(a, b, la) == 0);
  }
}

// X3: decode(encode(p)) equals p; a profile with a dirty text tail or a dirty unused pool word
// neither validates nor encodes (I17, D34).
static void checkDirty(const Profile& clean, const char* what) {
  Profile d;
  uint8_t out[kMaxRecordBytes + 16];
  size_t len = 4242;
  for (int f = 0; f < 3; ++f) {
    d = clean;
    char* t = f == 0 ? d.key : f == 1 ? d.name : d.tags;
    const size_t tl = strlen(t);
    if (tl > 62) continue;                                   // no byte after the terminator
    t[tl + 1] = 'x';
    CHECK_EQ((int)validateProfile(d), (int)Status::NotCanonical);
    CHECK_EQ(encodedSize(d), 0);
    memset(out, 0x77, sizeof out);
    CHECK_EQ((int)encodeProfile(d, out, sizeof out, &len), (int)Status::NotCanonical);
    CHECK(allBytes(out, sizeof out, 0x77));
  }
  size_t usedWords = 0;
  for (int i = 0; i < kChannels; ++i) usedWords += clean.ch[i].enabled ? clean.ch[i].word_count : 0;
  if (usedWords < kMaxPoolWords) {
    d = clean;
    d.pool[usedWords] = 1;
    CHECK_EQ((int)validateProfile(d), (int)Status::NotCanonical);
    CHECK_EQ(encodedSize(d), 0);
    memset(out, 0x77, sizeof out);
    CHECK_EQ((int)encodeProfile(d, out, sizeof out, &len), (int)Status::NotCanonical);
    CHECK(allBytes(out, sizeof out, 0x77));
  }
  (void)what;
}

static void testRoundTripAndDirty() {
  Profile golden;
  uint8_t a[kMaxRecordBytes];
  size_t la = 0;
  for (int i = 0; i < kGoldenCount; ++i) {
    CHECK(buildGolden(i, &golden));
    CHECK_EQ((int)encodeProfile(golden, a, sizeof a, &la), (int)Status::Ok);
    CHECK_EQ((int)decodeProfile(a, la, &g_q), (int)Status::Ok);
    CHECK(profilesEqual(g_q, golden));
    checkDirty(golden, goldenName(i));
  }
  Xorshift32 r(0x13C0FFEEu);
  for (int i = 0; i < 2000; ++i) {
    randomProfile(r, &g_p);
    if (validateProfile(g_p) != Status::Ok) { FAILMSG("generator made an invalid profile"); continue; }
    CHECK_EQ((int)encodeProfile(g_p, a, sizeof a, &la), (int)Status::Ok);
    CHECK_EQ((int)decodeProfile(a, la, &g_q), (int)Status::Ok);
    CHECK(profilesEqual(g_q, g_p));
    checkDirty(g_p, "random");
  }
}

static void testCapacityAndInvalid() {
  Profile golden;
  for (int i = 0; i < kGoldenCount; ++i) {
    CHECK(buildGolden(i, &golden));
    const size_t need = encodedSize(golden);
    uint8_t buf[kMaxRecordBytes + 16];
    memset(buf, 0xA5, sizeof buf);
    size_t len = 777;
    CHECK_EQ((int)encodeProfile(golden, buf, need - 1, &len), (int)Status::BadArgument);
    bool guard = true;
    for (size_t k = need - 1; k < sizeof buf; ++k) guard = guard && buf[k] == 0xA5;   // beyond cap
    CHECK(guard);
    memset(buf, 0xA5, sizeof buf);
    CHECK_EQ((int)encodeProfile(golden, buf, need, &len), (int)Status::Ok);   // exact cap fits
    guard = true;
    for (size_t k = need; k < sizeof buf; ++k) guard = guard && buf[k] == 0xA5;
    CHECK(guard);
    CHECK_EQ((int)encodeProfile(golden, buf, 0, &len), (int)Status::BadArgument);
    CHECK_EQ((int)encodeProfile(golden, nullptr, need, &len), (int)Status::BadArgument);
  }
  // an invalid profile does not encode: the validation status comes first
  memset(&g_p, 0, sizeof g_p);
  uint8_t buf[64];
  size_t len = 0;
  CHECK_EQ(encodedSize(g_p), 0);
  CHECK_EQ((int)encodeProfile(g_p, buf, sizeof buf, &len), (int)Status::BadKey);
  CHECK(buildGolden(2, &g_p));
  g_p.ch[0].duty_num = 2;                                    // num == den
  CHECK_EQ(encodedSize(g_p), 0);
  memset(buf, 0x33, sizeof buf);
  CHECK_EQ((int)encodeProfile(g_p, buf, sizeof buf, &len), (int)Status::BadDuty);
  bool untouched = true;
  for (uint8_t v : buf) untouched = untouched && v == 0x33;
  CHECK(untouched);
  CHECK_EQ(kMinRecordBytes, 16);
  CHECK_EQ(kMaxRecordBytes, 1247);
}

int main(int argc, char** argv) {
  const char* path = kDefaultFixture;
  for (int i = 1; i + 1 < argc; ++i)
    if (strcmp(argv[i], "--fixture") == 0) path = argv[i + 1];
  testCrc();
  RecordFixture fx;
  if (!loadRecordFixture(path, &fx)) {
    printf("FAIL %s:%d cannot read fixture %s\n", __FILE__, __LINE__, path);
    ++sigtest::failures();
    return sigtest::finish("test_sig_codec");
  }
  testRecords(fx);
  testNegatives(fx);
  testFlipsAndPrefixes(fx);
  testRandomRoundTrip();
  testRoundTripAndDirty();
  testCapacityAndInvalid();
  return sigtest::finish("test_sig_codec");
}

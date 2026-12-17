// test_sig_json.cpp - host test for core/sig_codec/ProfileJson (cycle 18, G2a).
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined
//   -fno-sanitize-recover=all -Icore -Itest test/test_sig_json.cpp core/sig_model/Profile.cpp
//   core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_codec/ProfileJson.cpp
// Usage: test_sig_json [--fixture <path>]. The fixture is produced only by
// contracts/editor/reference_edit.py; expected values come from it, never from the module.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <memory>
#include <string>
#include <vector>

#include "sig_codec/ProfileJson.h"
#include "sig_codec/Record.h"
#include "sig_model/Profile.h"
#include "sig_json_fixture.h"
#include "sig_test_util.h"

using namespace sig;
using namespace sigtest;

static const char* kDefaultFixture = "contracts/fixtures/profile_json/profile_json.json";
static Profile g_p, g_q;
static char g_txt[kMaxProfileJsonText + 64];
static uint8_t g_rec[kMaxRecordBytes + 64];

static bool allZero(const Profile& p) {
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&p);
  for (size_t i = 0; i < sizeof p; ++i) if (b[i] != 0) return false;
  return true;
}
static std::string bytesStr(const std::vector<uint8_t>& v) { return std::string(v.begin(), v.end()); }

// Parse from an exactly sized heap copy so ASan sees any read outside [0, len).
static Status parseExact(const uint8_t* t, size_t len, Profile* out) {
  std::unique_ptr<char[]> c(new char[len ? len : 1]);
  if (len) memcpy(c.get(), t, len);
  return profileFromJson(c.get(), len, out);
}
static std::string emit(const Profile& p, Status* st) {
  size_t n = 123456;
  *st = profileToJson(p, g_txt, sizeof g_txt, &n);
  return *st == Status::Ok ? std::string(g_txt, n) : std::string();
}

static int g_golden, g_accept, g_reject, g_round;
static bool g_sawA13a, g_sawA13b;
static size_t g_longest;

static void testGolden(const sigjson::Row& r) {
  ++g_golden;
  CHECK_EQ(int(decodeProfile(r.record.data(), r.record.size(), &g_p)), int(Status::Ok));
  Status st;
  const std::string text = emit(g_p, &st);
  CHECK_EQ(int(st), int(Status::Ok));
  CHECK(text == bytesStr(r.json));
  if (text.size() > g_longest) g_longest = text.size();
  CHECK(text.size() <= kMaxProfileJsonText);
  CHECK(!text.empty() && text.back() == '\n');
  CHECK_EQ(int(parseExact(r.json.data(), r.json.size(), &g_q)), int(Status::Ok));
  CHECK(profilesEqual(g_p, g_q));
  size_t n = 0;
  CHECK_EQ(int(encodeProfile(g_q, g_rec, sizeof g_rec, &n)), int(Status::Ok));
  CHECK(std::string(reinterpret_cast<char*>(g_rec), n) == bytesStr(r.record));
  // A strict prefix shorter than len-1 is a syntax error; every prefix must stay in bounds.
  for (size_t k = 0; k < r.json.size(); ++k) {
    const Status s = parseExact(r.json.data(), k, &g_q);
    if (k + 1 < r.json.size()) CHECK_EQ(int(s), int(Status::JsonSyntax));
    CHECK(s == Status::JsonSyntax || k + 1 == r.json.size());
    CHECK(s != Status::Ok || allZero(g_q) == false);
  }
}

static void testAccept(const sigjson::Row& r) {
  ++g_accept;
  const Status s = parseExact(r.json.data(), r.json.size(), &g_p);
  CHECK_EQ(int(s), int(Status::Ok));
  size_t n = 0;
  CHECK_EQ(int(encodeProfile(g_p, g_rec, sizeof g_rec, &n)), int(Status::Ok));
  CHECK(std::string(reinterpret_cast<char*>(g_rec), n) == bytesStr(r.record));
}

static void testReject(const sigjson::Row& r) {
  ++g_reject;
  if (r.name == "syntax_error_after_unknown_member") g_sawA13a = true;
  if (r.name == "nan_phase") g_sawA13b = true;
  memset(&g_p, 0x5A, sizeof g_p);
  const Status s = parseExact(r.json.data(), r.json.size(), &g_p);
  if (int(s) != r.status) {
    ++checks();
    char b[160];
    snprintf(b, sizeof b, "%s: got %d want %d", r.name.c_str(), int(s), r.status);
    fail(__FILE__, __LINE__, b);
  } else ++checks();
  CHECK(r.status_name == statusName(s));
  CHECK(allZero(g_p));
}

// Deterministic generator of valid profiles (I8).
static uint32_t g_rng = 12345;
static uint32_t rnd(uint32_t n) { g_rng = g_rng * 1664525u + 1013904223u; return (g_rng >> 8) % n; }
static const char kAlpha[] = "abcXYZ019_";
static void genText(char* dst, bool key) {
  memset(dst, 0, kMaxTextLen + 1);
  const uint32_t n = key ? 1 + rnd(63) : rnd(64);
  size_t o = 0;
  for (uint32_t i = 0; i < n; ++i) {
    if (key) dst[o++] = kAlpha[rnd(10)];
    else switch (rnd(8)) {
      case 0: if (o + 2 <= kMaxTextLen) { dst[o++] = char(0xC3); dst[o++] = char(0xA9); } break;
      case 1: dst[o++] = '"'; break;
      case 2: dst[o++] = '\\'; break;
      default: dst[o++] = char('a' + rnd(26));
    }
    if (o >= kMaxTextLen) break;
  }
}
static bool genProfile(Profile* p) {
  memset(p, 0, sizeof *p);
  genText(p->key, true); genText(p->name, false); genText(p->tags, false);
  size_t pool = 0;
  for (int i = 0; i < kChannels; ++i) {
    if (i > 0 && rnd(3) == 0) continue;
    Channel& c = p->ch[i];
    c.enabled = true;
    c.mode = Mode(rnd(3));
    c.sensor.type = SensorType(rnd(3));
    c.sensor.polarity = VrPolarity(rnd(2));
    c.invert = rnd(2);
    c.phase = uint16_t(rnd(65536));
    uint16_t* w = p->pool + pool;
    if (c.mode == Mode::Windows) {
      c.initial_high = rnd(2);
      const uint32_t n = 2 * rnd(20);
      uint32_t a = 0;
      for (uint32_t k = 0; k < n && pool + k < kMaxPoolWords; ++k) { a += 1 + rnd(1000); w[k] = uint16_t(a); }
      c.word_count = uint16_t(n);
    } else {
      c.teeth = uint16_t(1 + rnd(120));
      c.duty_den = uint8_t(2 + rnd(6)); c.duty_num = uint8_t(1 + rnd(c.duty_den - 1));
      if (c.mode == Mode::Missing) {
        uint32_t left = c.teeth, k = 0;
        while (left > 0) {
          const uint32_t cnt = 1 + rnd(left);
          if (pool + k >= kMaxPoolWords) return false;
          w[k++] = makeRun(RunType(rnd(3)), uint16_t(cnt)); left -= cnt;
        }
        c.word_count = uint16_t(k);
      }
    }
    pool += c.word_count;
  }
  return validateProfile(*p) == Status::Ok;
}

static void testRoundtrip() {
  for (int i = 0; i < 2000; ++i) {
    if (!genProfile(&g_p)) continue;
    Status st;
    const std::string t = emit(g_p, &st);
    CHECK_EQ(int(st), int(Status::Ok));
    CHECK_EQ(int(parseExact(reinterpret_cast<const uint8_t*>(t.data()), t.size(), &g_q)), int(Status::Ok));
    CHECK(profilesEqual(g_p, g_q));
    const std::string t2 = emit(g_q, &st);
    CHECK(t == t2);
    ++g_round;
  }
  CHECK(g_round > 500);
}

static void testFlips(const std::vector<sigjson::Row>& rows) {
  std::vector<const sigjson::Row*> g;
  for (const auto& r : rows) if (r.section == "golden") g.push_back(&r);
  if (g.empty()) { CHECK(false); return; }
  int done = 0;
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> t = g[rnd(uint32_t(g.size()))]->json;
    const int flips = 1 + int(rnd(3));
    for (int k = 0; k < flips; ++k) t[rnd(uint32_t(t.size()))] ^= uint8_t(1u << rnd(8));
    const Status s = parseExact(t.data(), t.size(), &g_q);
    const bool known = s == Status::Ok || (uint8_t(s) >= 10 && uint8_t(s) <= 49) || (uint8_t(s) >= 50 && uint8_t(s) <= 53);
    CHECK(known);
    if (s != Status::Ok) CHECK(allZero(g_q));
    ++done;
  }
  CHECK_EQ(done, 20000);
}

static void testApi() {
  size_t n = 77;
  CHECK_EQ(int(profileToJson(g_p, nullptr, 10, &n)), int(Status::BadArgument));
  CHECK_EQ(int(profileToJson(g_p, g_txt, sizeof g_txt, nullptr)), int(Status::BadArgument));
  memset(&g_p, 0, sizeof g_p);                       // zeroed: invalid
  n = 77;
  CHECK_EQ(int(profileToJson(g_p, g_txt, sizeof g_txt, &n)), int(Status::BadKey));   // zeroed profile: the key check comes first
  CHECK_EQ(int(n), 0);
  CHECK(genProfile(&g_p) || genProfile(&g_p) || genProfile(&g_p));
  Status st;
  const std::string t = emit(g_p, &st);
  CHECK_EQ(int(st), int(Status::Ok));
  char small[kMaxProfileJsonText];
  memset(small, 0x7E, sizeof small);
  n = 77;
  CHECK_EQ(int(profileToJson(g_p, small, t.size() - 1, &n)), int(Status::BadArgument));
  CHECK_EQ(int(n), 0);
  for (size_t i = 0; i < sizeof small; ++i) if (small[i] != 0x7E) { CHECK(false); break; }
  n = 0;
  CHECK_EQ(int(profileToJson(g_p, small, t.size(), &n)), int(Status::Ok));   // exact fit
  CHECK_EQ(int(n), int(t.size()));
  CHECK(small[t.size()] == 0x7E);                                            // nothing beyond len
  memset(&g_q, 0x33, sizeof g_q);
  CHECK_EQ(int(profileFromJson(nullptr, 0, &g_q)), int(Status::BadArgument));
  CHECK_EQ(int(profileFromJson("{}", 2, nullptr)), int(Status::BadArgument));
  CHECK(reinterpret_cast<uint8_t*>(&g_q)[0] == 0x33);                        // untouched
  CHECK_EQ(int(profileFromJson("{}", 2, &g_q)), int(Status::JsonShape));
  CHECK(allZero(g_q));
}

int main(int argc, char** argv) {
  const char* path = kDefaultFixture;
  for (int i = 1; i + 1 < argc; ++i) if (strcmp(argv[i], "--fixture") == 0) path = argv[i + 1];
  std::vector<sigjson::Row> rows;
  if (!sigjson::loadRows(path, &rows) || rows.empty()) { printf("cannot read fixture %s\n", path); return 2; }
  for (const auto& r : rows) {
    if (r.section == "golden") testGolden(r);
    else if (r.section == "accept") testAccept(r);
    else if (r.section == "reject") testReject(r);
  }
  CHECK_EQ(g_golden, 19); CHECK_EQ(g_accept, 14); CHECK_EQ(g_reject, 168);
  CHECK(g_sawA13a && g_sawA13b);
  CHECK_EQ(int(g_longest), 6680);
  testApi();
  testRoundtrip();
  testFlips(rows);
  printf("sig_json: golden=%d accept=%d reject=%d roundtrip=%d ", g_golden, g_accept, g_reject, g_round);
  printf("failures=%d\n", failures());
  return failures() == 0 ? 0 : 1;
}

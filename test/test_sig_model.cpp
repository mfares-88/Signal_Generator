// test_sig_model.cpp - host test for core/sig_model (cycle 13, G1).
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O2 -Icore test/test_sig_model.cpp core/sig_model/Profile.cpp

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "sig_model/Angle.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
#include "sig_golden_profiles.h"
#include "sig_test_util.h"

using namespace sig;

// ---- Angle -----------------------------------------------------------------------------------

static void testAngleVectors() {
  struct V { uint32_t n, d, want; };
  static const V v[] = {
      {0, 120, 0},      {1, 120, 546},    {60, 120, 32768}, {119, 120, 64990}, {120, 120, 0},
      {1, 3, 21845},    {2, 3, 43691},    {1, 7, 9362},     {3, 14, 14043},    {5, 14, 23406},
      {13, 14, 60855},  {1, 9, 7282},     {1, 240, 273},    {7, 240, 1911},    {1, 1080, 61},
      {539, 1080, 32707}, {1, 2, 32768},  {1, 65536, 1},    {1, 131072, 1},
  };
  for (const V& e : v) CHECK_EQ(bamOfFraction(e.n, e.d), e.want);
  CHECK_EQ(bamOfFraction(5, 0), 0);
  static_assert(bamOfFraction(1, 120) == 546, "constexpr");
  static_assert(bamOfFraction(1, 131072) == 1, "constexpr");
  static_assert(kBamPerCycle == 65536u && kBamHalfCycle == 0x8000u, "constants");
}

static void testAngleProperties() {
  static const uint32_t extra[] = {4096, 24576, 32768};
  for (uint32_t i = 0; i < 2048 + 3; ++i) {
    const uint32_t N = i < 2048 ? i + 1 : extra[i - 2048];
    bool spacing = true, closeness = true, half = true;
    for (uint32_t k = 0; k < N; ++k) {
      const int64_t a = bamOfFraction(k, N);
      const int64_t next = (k + 1 == N) ? 65536 : int64_t(bamOfFraction(k + 1, N));
      if (next - a < 2) spacing = false;
      int64_t err = a * int64_t(N) - int64_t(k) * 65536;
      if (err < 0) err = -err;
      if (err > int64_t(N / 2)) closeness = false;
      const uint16_t lo = bamOfFraction(k, 2 * N);
      const uint16_t hi = bamOfFraction(k + N, 2 * N);
      if (hi != uint16_t(lo + 0x8000u)) half = false;
    }
    CHECK(spacing);
    CHECK(closeness);
    CHECK(half);
  }
}

// ---- layout, status --------------------------------------------------------------------------

static void testLayoutAndStatus() {
  CHECK_EQ(sizeof(EdgeEvent), 4);
  CHECK_EQ(alignof(EdgeEvent), 2);
  CHECK(sizeof(Profile) <= 1280);
  CHECK_EQ(line::kHallMask, 0x07);
  CHECK_EQ(line::kVrMask, 0x78);
  CHECK_EQ(line::kAllMask, 0x7F);
  CHECK_EQ(line::kHallCkp | line::kHallCmp1 | line::kHallCmp2, line::kHallMask);
  CHECK_EQ(line::kVrCkpPos | line::kVrCkpNeg | line::kVrCmpPos | line::kVrCmpNeg, line::kVrMask);

  struct S { Status s; const char* name; int num; };
  static const S all[] = {
      {Status::Ok, "Ok", 0},
      {Status::BadArgument, "BadArgument", 1},
      {Status::BadTable, "BadTable", 2},
      {Status::TooManyEvents, "TooManyEvents", 3},
      {Status::BadEvents, "BadEvents", 4},
      {Status::NoChannel, "NoChannel", 10},
      {Status::BadKey, "BadKey", 11},
      {Status::BadText, "BadText", 12},
      {Status::BadMode, "BadMode", 13},
      {Status::BadSensor, "BadSensor", 14},
      {Status::BadTeeth, "BadTeeth", 15},
      {Status::BadDuty, "BadDuty", 16},
      {Status::TooFine, "TooFine", 17},
      {Status::BadRuns, "BadRuns", 18},
      {Status::BadEdges, "BadEdges", 19},
      {Status::PoolOverflow, "PoolOverflow", 20},
      {Status::NotCanonical, "NotCanonical", 21},
      {Status::VrToothTooNarrow, "VrToothTooNarrow", 30},
      {Status::VrOverlap, "VrOverlap", 31},
      {Status::RecTooShort, "RecTooShort", 40},
      {Status::RecBadMagic, "RecBadMagic", 41},
      {Status::RecBadVersion, "RecBadVersion", 42},
      {Status::RecBadCrc, "RecBadCrc", 43},
      {Status::RecBadLayout, "RecBadLayout", 44},
      {Status::RecTooLong, "RecTooLong", 45},
      {Status::JsonSyntax, "JsonSyntax", 50},
      {Status::JsonShape, "JsonShape", 51},
      {Status::JsonVersion, "JsonVersion", 52},
      {Status::JsonTooLong, "JsonTooLong", 53},
  };
  for (const S& e : all) {
    CHECK(strcmp(statusName(e.s), e.name) == 0);
    CHECK_EQ(uint8_t(e.s), e.num);
  }
  CHECK(strcmp(statusName(static_cast<Status>(99)), "Unknown") == 0);
}

// ---- runs, channelWords, cycleDegrees ---------------------------------------------------------

static void testRuns() {
  static const RunType types[] = {RunType::Teeth, RunType::Missing, RunType::High};
  static const uint16_t counts[] = {1, 2, 58, 255, 256, 16382, 16383};
  for (RunType t : types)
    for (uint16_t c : counts) {
      const uint16_t w = makeRun(t, c);
      CHECK_EQ(runTypeBits(w), uint8_t(t));
      CHECK_EQ(runCount(w), c);
    }
  static_assert(makeRun(RunType::Missing, 2) == 0x4002, "makeRun is (type << 14) | count");
  static_assert(makeRun(RunType::High, 1) == 0x8001, "makeRun high");
  CHECK_EQ(runTypeBits(0xC001), 3);
  CHECK_EQ(runCount(0xC001), 1);
}

static Profile zeroProfile() {
  Profile p;
  memset(&p, 0, sizeof p);
  return p;
}

static Channel symCh(uint16_t teeth, uint8_t n, uint8_t d) {
  Channel c;
  memset(&c, 0, sizeof c);
  c.enabled = true;
  c.mode = Mode::Symmetric;
  c.teeth = teeth;
  c.duty_num = n;
  c.duty_den = d;
  return c;
}

static Channel winCh(uint16_t words) {
  Channel c;
  memset(&c, 0, sizeof c);
  c.enabled = true;
  c.mode = Mode::Windows;
  c.word_count = words;
  return c;
}

static Channel missCh(uint16_t teeth, uint16_t words) {
  Channel c = symCh(teeth, 1, 2);
  c.mode = Mode::Missing;
  c.word_count = words;
  return c;
}

static Profile baseProfile() {
  Profile p = zeroProfile();
  strcpy(p.key, "k1");
  p.ch[0] = symCh(60, 1, 2);
  return p;
}

static void testChannelWordsAndCycle() {
  Profile p = zeroProfile();
  p.ch[0].word_count = 3;
  p.ch[1].word_count = 2;
  p.ch[2].word_count = 4;
  CHECK(channelWords(p, 0) == p.pool);
  CHECK(channelWords(p, 1) == p.pool + 3);
  CHECK(channelWords(p, 2) == p.pool + 5);
  const Profile& cp = p;
  CHECK(channelWords(cp, 0) == cp.pool);
  CHECK(channelWords(cp, 1) == cp.pool + 3);
  CHECK(channelWords(cp, 2) == cp.pool + 5);

  Profile q = baseProfile();
  CHECK_EQ(cycleDegrees(q), 360);
  q.ch[1] = symCh(4, 1, 2);
  CHECK_EQ(cycleDegrees(q), 720);
  q.ch[1].enabled = false;
  q.ch[2] = symCh(4, 1, 2);
  CHECK_EQ(cycleDegrees(q), 720);
  q.ch[0].enabled = false;
  CHECK_EQ(cycleDegrees(q), 720);
  q.ch[2].enabled = false;
  CHECK_EQ(cycleDegrees(q), 360);
}

// ---- UTF-8 and text checks --------------------------------------------------------------------

static bool wf(std::initializer_list<int> bytes) {
  uint8_t b[8];
  size_t n = 0;
  for (int x : bytes) b[n++] = uint8_t(x);
  return utf8WellFormed(b, n);
}
static bool wfs(const char* s) { return utf8WellFormed(reinterpret_cast<const uint8_t*>(s), strlen(s)); }

static void testUtf8() {
  CHECK(utf8WellFormed(nullptr, 0));
  CHECK(wf({}));
  // 00..7F
  CHECK(wf({0x00}));
  CHECK(wf({0x41}));
  CHECK(wf({0x7F}));
  CHECK(!wf({0x80}));
  CHECK(!wf({0xBF}));
  CHECK(!wf({0xC0, 0x80}));
  CHECK(!wf({0xC0, 0xAF}));
  CHECK(!wf({0xC1, 0xBF}));
  // C2..DF, 80..BF
  CHECK(wf({0xC2, 0x80}));
  CHECK(wf({0xDF, 0xBF}));
  CHECK(!wf({0xC2, 0x7F}));
  CHECK(!wf({0xC2, 0xC0}));
  CHECK(!wf({0xC3, 0x28}));
  CHECK(!wf({0xC2}));
  CHECK(!wf({0xDF}));
  // E0, A0..BF, 80..BF
  CHECK(wf({0xE0, 0xA0, 0x80}));
  CHECK(wf({0xE0, 0xBF, 0xBF}));
  CHECK(!wf({0xE0, 0x9F, 0xBF}));
  CHECK(!wf({0xE0, 0xC0, 0x80}));
  CHECK(!wf({0xE0, 0xA0, 0x7F}));
  CHECK(!wf({0xE0, 0xA0, 0xC0}));
  CHECK(!wf({0xE0}));
  CHECK(!wf({0xE0, 0xA0}));
  // E1..EC, EE..EF
  CHECK(wf({0xE1, 0x80, 0x80}));
  CHECK(wf({0xEC, 0xBF, 0xBF}));
  CHECK(wf({0xEE, 0x80, 0x80}));
  CHECK(wf({0xEF, 0xBF, 0xBF}));
  CHECK(!wf({0xE1, 0x7F, 0x80}));
  CHECK(!wf({0xE1, 0xC0, 0x80}));
  CHECK(!wf({0xE1, 0x80, 0x7F}));
  CHECK(!wf({0xE1, 0x80, 0xC0}));
  CHECK(!wf({0xEF, 0xC0, 0x80}));
  CHECK(!wf({0xE1}));
  CHECK(!wf({0xE1, 0x80}));
  CHECK(!wf({0xEF, 0xBF}));
  // ED, 80..9F, 80..BF
  CHECK(wf({0xED, 0x80, 0x80}));
  CHECK(wf({0xED, 0x9F, 0xBF}));
  CHECK(!wf({0xED, 0xA0, 0x80}));
  CHECK(!wf({0xED, 0xBF, 0xBF}));
  CHECK(!wf({0xED, 0x7F, 0x80}));
  CHECK(!wf({0xED, 0x80, 0xC0}));
  CHECK(!wf({0xED}));
  CHECK(!wf({0xED, 0x9F}));
  // F0, 90..BF, 80..BF, 80..BF
  CHECK(wf({0xF0, 0x90, 0x80, 0x80}));
  CHECK(wf({0xF0, 0xBF, 0xBF, 0xBF}));
  CHECK(!wf({0xF0, 0x8F, 0x80, 0x80}));
  CHECK(!wf({0xF0, 0xC0, 0x80, 0x80}));
  CHECK(!wf({0xF0, 0x90, 0x7F, 0x80}));
  CHECK(!wf({0xF0, 0x90, 0x80, 0xC0}));
  CHECK(!wf({0xF0}));
  CHECK(!wf({0xF0, 0x90}));
  CHECK(!wf({0xF0, 0x90, 0x80}));
  // F1..F3
  CHECK(wf({0xF1, 0x80, 0x80, 0x80}));
  CHECK(wf({0xF3, 0xBF, 0xBF, 0xBF}));
  CHECK(!wf({0xF1, 0x7F, 0x80, 0x80}));
  CHECK(!wf({0xF1, 0xC0, 0x80, 0x80}));
  CHECK(!wf({0xF3, 0x80, 0x80, 0xC0}));
  CHECK(!wf({0xF1}));
  CHECK(!wf({0xF1, 0x80}));
  CHECK(!wf({0xF3, 0x80, 0x80}));
  // F4, 80..8F, 80..BF, 80..BF
  CHECK(wf({0xF4, 0x80, 0x80, 0x80}));
  CHECK(wf({0xF4, 0x8F, 0xBF, 0xBF}));
  CHECK(!wf({0xF4, 0x90, 0x80, 0x80}));
  CHECK(!wf({0xF4, 0x7F, 0x80, 0x80}));
  CHECK(!wf({0xF4, 0x80, 0x80, 0xC0}));
  CHECK(!wf({0xF4}));
  CHECK(!wf({0xF4, 0x8F}));
  CHECK(!wf({0xF4, 0x8F, 0xBF}));
  // above F4
  CHECK(!wf({0xF5, 0x80, 0x80, 0x80}));
  CHECK(!wf({0xF8, 0x88, 0x80, 0x80, 0x80}));
  CHECK(!wf({0xFF}));
  // valid samples and a valid sequence followed by a bad one
  CHECK(wfs("Z\xC3\xBC" "ndung 60-2 \xE2\x9C\x93"));
  CHECK(wfs("caf\xC3\xA9"));
  CHECK(wf({0xDF, 0xBF}));                    // U+07FF
  CHECK(wf({0xE0, 0xA0, 0x80}));              // U+0800
  CHECK(wf({0xED, 0x9F, 0xBF}));              // U+D7FF
  CHECK(wf({0xEE, 0x80, 0x80}));              // U+E000
  CHECK(wf({0xEF, 0xBF, 0xBF}));              // U+FFFF
  CHECK(wf({0xF0, 0x90, 0x80, 0x80}));        // U+10000
  CHECK(wf({0xF4, 0x8F, 0xBF, 0xBF}));        // U+10FFFF
  CHECK(!wf({0x41, 0xC3, 0x28}));
  CHECK(!wf({0xC3, 0xA9, 0xC3}));
}

static void testTextBytes() {
  uint8_t b[80];
  memset(b, 'a', sizeof b);
  CHECK(checkKeyBytes(b, 0) == Status::BadKey);
  CHECK(checkKeyBytes(b, 1) == Status::Ok);
  CHECK(checkKeyBytes(b, 63) == Status::Ok);
  CHECK(checkKeyBytes(b, 64) == Status::BadKey);
  const char* good = "Az09_";
  CHECK(checkKeyBytes(reinterpret_cast<const uint8_t*>(good), 5) == Status::Ok);
  static const uint8_t badChars[] = {'-', ' ', '.', 0x00, 0x7F, 0x80, '/', ':', '@', '[', '`', '{'};
  for (uint8_t c : badChars) {
    uint8_t k[3] = {'a', c, 'b'};
    CHECK(checkKeyBytes(k, 3) == Status::BadKey);
  }
  CHECK(checkTextBytes(b, 0) == Status::Ok);
  CHECK(checkTextBytes(nullptr, 0) == Status::Ok);
  CHECK(checkTextBytes(b, 63) == Status::Ok);
  CHECK(checkTextBytes(b, 64) == Status::BadText);
  uint8_t t[3] = {'a', 0x00, 'b'};
  CHECK(checkTextBytes(t, 3) == Status::BadText);
  t[1] = 0x1F;
  CHECK(checkTextBytes(t, 3) == Status::BadText);
  t[1] = 0x20;
  CHECK(checkTextBytes(t, 3) == Status::Ok);
  t[1] = 0x7F;
  CHECK(checkTextBytes(t, 3) == Status::BadText);
  t[1] = 0xC3;
  t[2] = 0x28;
  CHECK(checkTextBytes(t, 3) == Status::BadText);
}

// ---- validateProfile: one defect per status ---------------------------------------------------

static void expectStatus(const Profile& p, Status want, int line) {
  ++sigtest::checks();
  const Status got = validateProfile(p);
  if (got != want) {
    char buf[120];
    snprintf(buf, sizeof buf, "validateProfile gave %s (%d), want %s (%d)", statusName(got),
             int(got), statusName(want), int(want));
    sigtest::fail(__FILE__, line, buf);
  }
}
#define EXPECT(p, st) expectStatus((p), (st), __LINE__)

static void setBytes(char* dst, std::initializer_list<int> bytes) {
  size_t n = 0;
  for (int b : bytes) dst[n++] = char(uint8_t(b));
  dst[n] = 0;
}

static void testValidateOk() {
  Profile p = baseProfile();
  EXPECT(p, Status::Ok);
  // name and tags with UTF-8
  strcpy(p.name, "Z\xC3\xBC" "ndung 60-2 \xE2\x9C\x93");
  strcpy(p.tags, "caf\xC3\xA9");
  EXPECT(p, Status::Ok);
  // empty name and tags are fine; 63-byte texts are fine
  p = baseProfile();
  memset(p.key, 'k', 63);
  memset(p.name, 'n', 63);
  memset(p.tags, 't', 63);
  EXPECT(p, Status::Ok);
  // missing wheel 58 teeth + 2 missing
  p = baseProfile();
  p.ch[0] = missCh(60, 2);
  p.pool[0] = makeRun(RunType::Teeth, 58);
  p.pool[1] = makeRun(RunType::Missing, 2);
  EXPECT(p, Status::Ok);
  // windows: no edges, either level; one window; edges at 0 and 65535
  p = baseProfile();
  p.ch[0] = winCh(0);
  EXPECT(p, Status::Ok);
  p.ch[0].initial_high = true;
  EXPECT(p, Status::Ok);
  p.ch[0] = winCh(2);
  p.pool[0] = 0;
  p.pool[1] = 65535;
  EXPECT(p, Status::Ok);
  // crank + cam, cam only
  p = baseProfile();
  p.ch[1] = symCh(4, 1, 2);
  p.ch[1].phase = 1234;
  p.ch[1].invert = true;
  p.ch[1].sensor.type = SensorType::Vr;
  p.ch[1].sensor.polarity = VrPolarity::Inverted;
  EXPECT(p, Status::Ok);
  p.ch[0] = Channel();
  memset(&p.ch[0], 0, sizeof p.ch[0]);
  EXPECT(p, Status::Ok);
}

static void testValidateTexts() {
  Profile p = zeroProfile();
  EXPECT(p, Status::BadKey);                       // zero-filled profile: nothing enabled, key empty
  p = baseProfile();
  p.key[0] = 0;
  EXPECT(p, Status::BadKey);                       // empty
  p = baseProfile();
  strcpy(p.key, "a-b");
  EXPECT(p, Status::BadKey);                       // bad character
  p = baseProfile();
  memset(p.key, 'a', sizeof p.key);
  EXPECT(p, Status::BadKey);                       // unterminated

  p = baseProfile();
  memset(p.name, 'a', sizeof p.name);
  EXPECT(p, Status::BadText);                      // unterminated name
  p = baseProfile();
  memset(p.tags, 'a', sizeof p.tags);
  EXPECT(p, Status::BadText);                      // unterminated tags
  p = baseProfile();
  setBytes(p.name, {'a', 0x1F});
  EXPECT(p, Status::BadText);                      // control byte
  p = baseProfile();
  setBytes(p.name, {'a', 0x7F});
  EXPECT(p, Status::BadText);                      // DEL
  p = baseProfile();
  setBytes(p.name, {0xC3, 0x28});
  EXPECT(p, Status::BadText);                      // bad continuation
  p = baseProfile();
  setBytes(p.name, {0xC0, 0xAF});
  EXPECT(p, Status::BadText);                      // overlong
  p = baseProfile();
  setBytes(p.name, {0xED, 0xA0, 0x80});
  EXPECT(p, Status::BadText);                      // surrogate
  p = baseProfile();
  setBytes(p.name, {0xF4, 0x90, 0x80, 0x80});
  EXPECT(p, Status::BadText);                      // above U+10FFFF
  p = baseProfile();
  setBytes(p.tags, {0xF4, 0x90, 0x80, 0x80});
  EXPECT(p, Status::BadText);                      // same in tags

  // order: key before text before channel checks
  p = baseProfile();
  strcpy(p.key, "a-b");
  setBytes(p.name, {0x1F});
  p.ch[0].enabled = false;
  EXPECT(p, Status::BadKey);
  p = baseProfile();
  setBytes(p.name, {0x1F});
  p.ch[0].enabled = false;
  EXPECT(p, Status::BadText);
}

static void testValidateChannels() {
  Profile p = baseProfile();
  p.ch[0].enabled = false;
  memset(&p.ch[0], 0, sizeof p.ch[0]);
  EXPECT(p, Status::NoChannel);

  // disabled channel with any other field set
  p = baseProfile();
  p.ch[2].phase = 1;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[1].teeth = 4;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[1].word_count = 1;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[2].duty_num = 1;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[2].sensor.type = SensorType::Vr;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[1].mode = Mode::Windows;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[1].invert = true;
  EXPECT(p, Status::NotCanonical);
  // enabled symmetric / missing / windows with a field that must be zero
  p = baseProfile();
  p.ch[0].initial_high = true;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[0].word_count = 1;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[0] = missCh(60, 2);
  p.pool[0] = makeRun(RunType::Teeth, 58);
  p.pool[1] = makeRun(RunType::Missing, 2);
  p.ch[0].initial_high = true;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[0] = winCh(0);
  p.ch[0].teeth = 1;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[0] = winCh(0);
  p.ch[0].duty_num = 1;
  EXPECT(p, Status::NotCanonical);
  p = baseProfile();
  p.ch[0] = winCh(0);
  p.ch[0].duty_den = 2;
  EXPECT(p, Status::NotCanonical);

  p = baseProfile();
  p.ch[0].mode = static_cast<Mode>(3);
  EXPECT(p, Status::BadMode);
  p = baseProfile();
  p.ch[0].sensor.type = static_cast<SensorType>(3);
  EXPECT(p, Status::BadSensor);
  p = baseProfile();
  p.ch[0].sensor.polarity = static_cast<VrPolarity>(2);
  EXPECT(p, Status::BadSensor);
  for (int r = 1; r <= 3; ++r) {
    p = baseProfile();
    p.ch[0].sensor.ref = static_cast<ToothRef>(r);
    EXPECT(p, Status::BadSensor);
  }

  p = baseProfile();
  p.ch[0].teeth = 0;
  EXPECT(p, Status::BadTeeth);
  p = baseProfile();
  p.ch[0].duty_num = 0;
  EXPECT(p, Status::BadDuty);
  p = baseProfile();
  p.ch[0].duty_num = 2;
  p.ch[0].duty_den = 2;
  EXPECT(p, Status::BadDuty);
  p = baseProfile();
  p.ch[0].duty_num = 1;
  p.ch[0].duty_den = 0;
  EXPECT(p, Status::BadDuty);
  p = baseProfile();
  p.ch[0].duty_num = 3;
  p.ch[0].duty_den = 2;
  EXPECT(p, Status::BadDuty);

  // TooFine: teeth * duty_den; 16384 / 16385 for CKP, 32768 / 32769 for CMP
  p = baseProfile();
  p.ch[0] = symCh(8192, 1, 2);
  EXPECT(p, Status::Ok);
  p.ch[0] = symCh(3277, 1, 5);
  EXPECT(p, Status::TooFine);
  p.ch[0] = symCh(3276, 1, 5);
  EXPECT(p, Status::Ok);
  p.ch[0] = symCh(8193, 1, 2);
  EXPECT(p, Status::TooFine);
  p = baseProfile();
  p.ch[1] = symCh(16384, 1, 2);
  EXPECT(p, Status::Ok);
  p.ch[1] = symCh(10923, 1, 3);
  EXPECT(p, Status::TooFine);
  p.ch[1] = symCh(10922, 1, 3);
  EXPECT(p, Status::Ok);
  p = baseProfile();
  p.ch[2] = symCh(16385, 1, 2);
  EXPECT(p, Status::TooFine);

  // BadRuns
  auto missing = [&]() {
    Profile q = baseProfile();
    q.ch[0] = missCh(60, 2);
    q.pool[0] = makeRun(RunType::Teeth, 58);
    q.pool[1] = makeRun(RunType::Missing, 2);
    return q;
  };
  p = missing();
  p.ch[0].word_count = 0;
  EXPECT(p, Status::BadRuns);
  p = missing();
  p.ch[0].word_count = 256;
  EXPECT(p, Status::BadRuns);
  p = missing();
  p.pool[1] = uint16_t(0xC000u | 2u);              // run type 3
  EXPECT(p, Status::BadRuns);
  p = missing();
  p.pool[1] = 0;                                    // count 0
  EXPECT(p, Status::BadRuns);
  p = missing();
  p.pool[1] = makeRun(RunType::Missing, 3);         // sum 61 != 60
  EXPECT(p, Status::BadRuns);
  p = missing();
  p.pool[0] = makeRun(RunType::Teeth, 57);          // sum 59 != 60
  EXPECT(p, Status::BadRuns);
  p = missing();
  p.pool[0] = makeRun(RunType::Teeth, 10);
  p.pool[1] = makeRun(RunType::High, 50);           // h runs count too
  EXPECT(p, Status::Ok);

  // PoolOverflow
  p = baseProfile();
  p.ch[0] = winCh(514);
  EXPECT(p, Status::PoolOverflow);
  p.ch[0] = winCh(512);
  for (int i = 0; i < 512; ++i) p.pool[i] = uint16_t(i * 100);
  EXPECT(p, Status::Ok);
  p = baseProfile();
  p.ch[0] = winCh(400);
  for (int i = 0; i < 400; ++i) p.pool[i] = uint16_t(i + 1);   // channel 0 itself is valid
  p.ch[1] = winCh(200);
  EXPECT(p, Status::PoolOverflow);
  p = baseProfile();
  p.ch[0] = missCh(255, 255);
  for (int i = 0; i < 255; ++i) p.pool[i] = makeRun(RunType::Teeth, 1);   // channel 0 itself is valid
  p.ch[1] = winCh(258);
  EXPECT(p, Status::PoolOverflow);

  // BadEdges
  p = baseProfile();
  p.ch[0] = winCh(1);
  p.pool[0] = 5;
  EXPECT(p, Status::BadEdges);                      // odd
  p = baseProfile();
  p.ch[0] = winCh(2);
  p.pool[0] = 5;
  p.pool[1] = 5;
  EXPECT(p, Status::BadEdges);                      // equal neighbours
  p = baseProfile();
  p.ch[0] = winCh(2);
  p.pool[0] = 9;
  p.pool[1] = 3;
  EXPECT(p, Status::BadEdges);                      // decreasing
  p = baseProfile();
  p.ch[0] = winCh(4);
  p.pool[0] = 1;
  p.pool[1] = 2;
  p.pool[2] = 3;
  p.pool[3] = 3;
  EXPECT(p, Status::BadEdges);                      // equal in the middle

  // second channel's words are checked against its own offset
  p = baseProfile();
  p.ch[0] = winCh(2);
  p.pool[0] = 10;
  p.pool[1] = 20;
  p.ch[1] = winCh(2);
  p.pool[2] = 30;
  p.pool[3] = 25;
  EXPECT(p, Status::BadEdges);
  p.pool[3] = 40;
  EXPECT(p, Status::Ok);
}

// ---- revision 3: one in-memory form (I17, D34, D35); rows N1-N5 -------------------------------

static Profile goldenH() {                       // H = sixty_minus_two_halfmoon (golden 4), 4 pool words
  Profile h;
  sigtest::buildGolden(4, &h);
  return h;
}

static void testTextTails() {                    // N1
  Profile h = goldenH();
  EXPECT(h, Status::Ok);
  char* const fields[3] = {h.key, h.name, h.tags};
  for (int f = 0; f < 3; ++f) {
    const size_t len = strlen(fields[f]);
    Profile p = goldenH();
    char* const t[3] = {p.key, p.name, p.tags};
    t[f][len + 1] = 'x';
    EXPECT(p, Status::NotCanonical);
    p = goldenH();
    t[f][63] = 0x01;
    EXPECT(p, Status::NotCanonical);
  }
  Profile m;
  sigtest::buildGolden(0, &m);                   // min_record_16: empty name and tags
  EXPECT(m, Status::Ok);
  m.name[1] = 'x';
  EXPECT(m, Status::NotCanonical);
  sigtest::buildGolden(0, &m);
  m.tags[63] = char(0x80);
  EXPECT(m, Status::NotCanonical);
  sigtest::buildGolden(0, &m);                   // 63 bytes each, no tail: valid
  memset(m.key, 'k', 63);
  memset(m.name, 'n', 63);
  memset(m.tags, 't', 63);
  EXPECT(m, Status::Ok);
}

static void testTailCheckOrder() {               // N2
  Profile p = goldenH();
  strcpy(p.key, "a-b");
  memset(p.key + 4, 0, 60);
  p.key[5] = 'x';
  EXPECT(p, Status::BadKey);                     // key content before key tail
  p = goldenH();
  memset(p.name, 0, sizeof p.name);
  setBytes(p.name, {'a', 0x1F});
  p.name[3] = 'x';
  EXPECT(p, Status::BadText);                    // name content before name tail
  p = goldenH();
  p.key[strlen(p.key) + 1] = 'x';
  setBytes(p.name, {'a', 0x1F});
  EXPECT(p, Status::NotCanonical);               // key tail before name content
  p = goldenH();
  p.name[strlen(p.name) + 1] = 'x';
  setBytes(p.tags, {0xC3, 0x28});
  EXPECT(p, Status::NotCanonical);               // name tail before tags content
  p = goldenH();
  p.tags[strlen(p.tags) + 1] = 'x';
  p.ch[0].enabled = p.ch[1].enabled = p.ch[2].enabled = false;
  EXPECT(p, Status::NotCanonical);               // tags tail before NoChannel
  p = goldenH();
  p.tags[strlen(p.tags) + 1] = 'x';
  p.ch[0].mode = static_cast<Mode>(3);
  EXPECT(p, Status::NotCanonical);               // tags tail before BadMode
}

static void testUnusedPool() {                   // N3
  Profile p = goldenH();
  p.pool[4] = 1;
  EXPECT(p, Status::NotCanonical);
  p = goldenH();
  p.pool[511] = 0x8000;
  EXPECT(p, Status::NotCanonical);
  sigtest::buildGolden(2, &p);                   // min_symmetric: no word used
  EXPECT(p, Status::Ok);
  p.pool[0] = 1;
  EXPECT(p, Status::NotCanonical);
  sigtest::buildGolden(0, &p);                   // one windows channel using all 512 words
  p.ch[0].word_count = 512;
  for (int i = 0; i < 512; ++i) p.pool[i] = uint16_t(i * 100);
  EXPECT(p, Status::Ok);
  p = goldenH();                                 // step 4 before step 5
  p.pool[4] = 1;
  p.pool[2] = 40000;                             // cam edges 40000, 32768: not increasing
  EXPECT(p, Status::BadEdges);
}

static bool eqBoth(const Profile& a, const Profile& b) { return profilesEqual(a, b) && profilesEqual(b, a); }
static bool neBoth(const Profile& a, const Profile& b) { return !profilesEqual(a, b) && !profilesEqual(b, a); }

static void testProfilesEqual() {                // N4
  for (int i = 0; i < sigtest::kGoldenCount; ++i) {
    Profile a, b;
    sigtest::buildGolden(i, &a);
    sigtest::buildGolden(i, &b);
    CHECK(eqBoth(a, b));
  }
  const Profile h = goldenH();
  Profile c;
#define DIFFERS(stmt) do { c = h; stmt; CHECK(neBoth(h, c)); } while (0)
  DIFFERS(c.key[0] ^= 1);
  DIFFERS(c.name[0] ^= 1);
  DIFFERS(c.tags[0] ^= 1);
  DIFFERS(c.key[strlen(c.key) + 1] = 1);
  DIFFERS(c.name[strlen(c.name) + 1] = 1);
  DIFFERS(c.tags[strlen(c.tags) + 1] = 1);
  DIFFERS(c.key[63] = 1);
  DIFFERS(c.name[63] = 1);
  DIFFERS(c.tags[63] = 1);
  DIFFERS(c.ch[0].enabled = !c.ch[0].enabled);
  DIFFERS(c.ch[0].mode = Mode::Symmetric);
  DIFFERS(c.ch[0].sensor.type = SensorType::Vr);
  DIFFERS(c.ch[0].sensor.polarity = VrPolarity::Inverted);
  DIFFERS(c.ch[0].sensor.ref = static_cast<ToothRef>(1));
  DIFFERS(c.ch[0].invert = true);
  DIFFERS(c.ch[0].initial_high = true);
  DIFFERS(c.ch[0].phase = 1);
  DIFFERS(c.ch[0].teeth = 61);
  DIFFERS(c.ch[0].duty_num = 2);
  DIFFERS(c.ch[0].duty_den = 3);
  DIFFERS(c.ch[0].word_count = 3);
  DIFFERS(c.ch[1].phase = 1);
  DIFFERS(c.ch[2].enabled = true);
  DIFFERS(c.pool[0] ^= 1);
  DIFFERS(c.pool[511] = 1);
#undef DIFFERS
}

static void testPaddingIgnored() {               // N5
  CHECK_EQ(sizeof(Channel), 16);                 // the named fields take 15 bytes: there is padding
  const Profile h = goldenH();
  Profile q;
  memset(&q, 0xFF, sizeof q);                    // only padding may keep 0xFF
  memcpy(q.key, h.key, sizeof q.key);
  memcpy(q.name, h.name, sizeof q.name);
  memcpy(q.tags, h.tags, sizeof q.tags);
  memcpy(q.pool, h.pool, sizeof q.pool);
  for (int i = 0; i < kChannels; ++i) {
    q.ch[i].enabled = h.ch[i].enabled;
    q.ch[i].mode = h.ch[i].mode;
    q.ch[i].sensor.type = h.ch[i].sensor.type;
    q.ch[i].sensor.polarity = h.ch[i].sensor.polarity;
    q.ch[i].sensor.ref = h.ch[i].sensor.ref;
    q.ch[i].invert = h.ch[i].invert;
    q.ch[i].initial_high = h.ch[i].initial_high;
    q.ch[i].phase = h.ch[i].phase;
    q.ch[i].teeth = h.ch[i].teeth;
    q.ch[i].duty_num = h.ch[i].duty_num;
    q.ch[i].duty_den = h.ch[i].duty_den;
    q.ch[i].word_count = h.ch[i].word_count;
  }
  CHECK(eqBoth(h, q));
  CHECK_EQ(int(validateProfile(q)), int(Status::Ok));
}

static void testFixtureScanner() {
  const std::string line = "{\"name\": \"abc\", \"length\": 42, \"neg\": -7, \"record_hex\": \"0a0b\"}";
  std::string s;
  long long v = 0;
  CHECK(sigtest::lineString(line, "name", &s) && s == "abc");
  CHECK(sigtest::lineString(line, "record_hex", &s) && s == "0a0b");
  CHECK(!sigtest::lineString(line, "missing", &s));
  CHECK(sigtest::lineInt(line, "length", &v) && v == 42);
  CHECK(sigtest::lineInt(line, "neg", &v) && v == -7);
  CHECK(!sigtest::lineInt(line, "name", &v));
}

int main() {
  testAngleVectors();
  testAngleProperties();
  testLayoutAndStatus();
  testRuns();
  testChannelWordsAndCycle();
  testUtf8();
  testTextBytes();
  testValidateOk();
  testValidateTexts();
  testValidateChannels();
  testTextTails();
  testTailCheckOrder();
  testUnusedPool();
  testProfilesEqual();
  testPaddingIgnored();
  testFixtureScanner();
  return sigtest::finish("test_sig_model");
}

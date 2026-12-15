// test_sig_compile.cpp - host test for core/sig_compile/Compile (cycle 13, G4; plan 13 section 8.4).
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O2 -Icore test/test_sig_compile.cpp
//   core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_compile/Events.cpp
//   core/sig_compile/Compile.cpp
// Usage: test_sig_compile [--tables <path>]   (default: the committed builtin_tables.json)
// Hall lines only: the VR options belong to G5 (test_sig_vr). No write mode: expected values are
// the plan's section 6.9 tables, produced by the reference model.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "sig_codec/Crc32.h"
#include "sig_compile/Compile.h"
#include "sig_compile/Events.h"
#include "sig_model/Angle.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_golden_profiles.h"
#include "sig_test_util.h"

using namespace sig;
using namespace sigtest;
using golden_detail::sym;
using golden_detail::miss;
using golden_detail::win;

typedef std::vector<EdgeEvent> EvList;
typedef std::vector<uint8_t> Bytes;

static const char* kDefaultTables = "contracts/fixtures/builtin_tables/builtin_tables.json";

// ---- helpers ------------------------------------------------------------------------------------

static Profile mkp() {
  Profile p;
  golden_detail::texts(&p, "k", "", "");
  return p;
}

static Status comp(const Profile& p, const CompileOptions& o, EvList* ev, CompileInfo* info) {
  const size_t bound = compileWorkBound(p, o);
  ev->assign(bound + 8, EdgeEvent{0, 0, 0});
  const Status s = compileProfile(p, o, ev->data(), ev->size(), info);
  if (s == Status::Ok) ev->resize(info->count); else ev->clear();
  return s;
}
static Status comp(const Profile& p, EvList* ev, CompileInfo* info) {
  return comp(p, CompileOptions(), ev, info);
}

static std::string fmt(const EvList& ev) {
  std::string s;
  char b[32];
  for (size_t i = 0; i < ev.size(); ++i) {
    snprintf(b, sizeof b, "%s%u:%02x", i ? " " : "", unsigned(ev[i].angle), unsigned(ev[i].state));
    s += b;
  }
  return s;
}
static uint32_t eventsCrc(const EvList& ev) {
  Bytes b;
  for (size_t i = 0; i < ev.size(); ++i) {
    b.push_back(uint8_t(ev[i].angle & 0xFF));
    b.push_back(uint8_t(ev[i].angle >> 8));
    b.push_back(ev[i].state);
    b.push_back(ev[i].rsvd);
  }
  return crc32(b.data(), b.size());
}
static bool sameEvents(const EvList& a, const EvList& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i].angle != b[i].angle || a[i].state != b[i].state || a[i].rsvd != b[i].rsvd) return false;
  return true;
}
static uint32_t hex32(const char* s) {
  uint32_t v = 0;
  for (; *s; ++s) v = v * 16 + uint32_t(hexVal(*s));
  return v;
}
static uint8_t at(const EvList& ev, uint16_t a) { return stateAt(ev.data(), ev.size(), a); }

// The two functions agree under `new(a) & mask == old(a - delta) & mask` everywhere: both are
// piecewise constant, so sampling every change point (and the unit before it) covers the circle.
static bool rotMatch(const EvList& nw, const EvList& old, uint16_t delta, uint8_t mask) {
  for (size_t i = 0; i < nw.size() + old.size(); ++i) {
    const uint16_t a = i < nw.size() ? nw[i].angle : uint16_t(old[i - nw.size()].angle + delta);
    for (int k = 0; k < 2; ++k) {
      const uint16_t x = uint16_t(a - k);
      if ((at(nw, x) & mask) != (at(old, uint16_t(x - delta)) & mask)) return false;
    }
  }
  return true;
}
// new(a) ^ old(a) == want at every sample point.
static bool xorMatch(const EvList& nw, const EvList& old, uint8_t want) {
  for (size_t i = 0; i < nw.size() + old.size(); ++i) {
    const uint16_t a = i < nw.size() ? nw[i].angle : old[i - nw.size()].angle;
    for (int k = 0; k < 2; ++k) {
      const uint16_t x = uint16_t(a - k);
      if ((at(nw, x) ^ at(old, x)) != want) return false;
    }
  }
  return true;
}

static void setWin(Profile* p, int ch, const std::vector<uint16_t>& e, bool high, uint16_t phase) {
  size_t at_ = golden_detail::used(*p);
  Channel& c = golden_detail::base(p, ch, Mode::Windows, phase);
  c.initial_high = high;
  for (size_t i = 0; i < e.size(); ++i) p->pool[at_++] = e[i];
  c.word_count = uint16_t(e.size());
}

// ---- the painting oracle: plan section 6.5, level by level --------------------------------------

// Tooth level of channel `ch` at every cycle angle (before the invert), R = 2 for a crank in 720.
static void paintLane(const Profile& p, int ch, std::vector<uint8_t>* lv) {
  const Channel& c = p.ch[ch];
  const int R = (ch == 0 && cycleDegrees(p) == 720) ? 2 : 1;
  lv->assign(65536, 0);
  if (c.mode == Mode::Windows) {
    const uint16_t* w = channelWords(p, ch);
    std::vector<uint8_t> tog(65536, 0), W(65536, 0);
    for (uint16_t i = 0; i < c.word_count; ++i) tog[w[i]] ^= 1;
    uint8_t cur = c.initial_high ? 1 : 0;
    for (uint32_t u = 0; u < 65536; ++u) { cur ^= tog[u]; W[u] = cur; }
    for (uint32_t th = 0; th < 65536; ++th) {
      const uint32_t u = R == 1 ? th : ((2u * th) & 0xFFFFu);
      (*lv)[th] = W[(u - c.phase) & 0xFFFFu];
    }
    return;
  }
  const uint32_t T = c.teeth, d = c.duty_den, n = c.duty_num, M = T * d, S = M * uint32_t(R);
  std::vector<uint8_t> kinds(T, uint8_t(RunType::Teeth));
  if (c.mode == Mode::Missing) {
    const uint16_t* w = channelWords(p, ch);
    uint32_t pos = 0;
    for (uint16_t i = 0; i < c.word_count; ++i)
      for (uint32_t k = 0; k < runCount(w[i]); ++k) kinds[pos++] = runTypeBits(w[i]);
  }
  for (uint32_t s = 0; s < S; ++s) {
    const uint8_t kind = kinds[(s / d) % T];
    const bool high = kind == uint8_t(RunType::High) || (kind == uint8_t(RunType::Teeth) && (s % d) < n);
    if (!high) continue;
    auto B = [&](uint32_t q) -> uint32_t {
      q %= S;
      if (R == 1) return (uint32_t(bamOfFraction(q, M)) + c.phase) & 0xFFFFu;
      return uint32_t((uint64_t(q) * 65536u + uint64_t(c.phase) * M + M) / (2ull * M)) & 0xFFFFu;
    };
    for (uint32_t a = B(s), e = B(s + 1); a != e; a = (a + 1) & 0xFFFFu) (*lv)[a] = 1;
  }
}

// ---- built-in tables ----------------------------------------------------------------------------

struct Table {
  long long legacy = 0;
  std::string name;
  uint32_t slots = 0;
  Bytes bytes;
};

static bool loadTables(const char* path, std::vector<Table>* out) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  std::string text;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
  fclose(f);
  size_t pos = 0;
  while (pos < text.size()) {
    size_t e = text.find('\n', pos);
    if (e == std::string::npos) e = text.size();
    const std::string line = text.substr(pos, e - pos);
    pos = e + 1;
    Table t;
    std::string hex;
    long long slots = 0;
    if (!lineInt(line, "legacy_index", &t.legacy) || !lineString(line, "name_key", &t.name) ||
        !lineInt(line, "slot_count", &slots) || !lineString(line, "table_hex", &hex))
      continue;
    t.slots = uint32_t(slots);
    if (!hexToBytes(hex, &t.bytes)) continue;
    out->push_back(t);
  }
  return true;
}

// ---- C1: the Hall rows of the small-vector table ------------------------------------------------

static void expectRow(const char* label, const Profile& p, uint16_t cycle, const char* want) {
  EvList ev;
  CompileInfo info = {0, 0};
  const Status s = comp(p, &ev, &info);
  ++checks();
  if (s != Status::Ok) {
    char b[160];
    snprintf(b, sizeof b, "C1 %s: status %s", label, statusName(s));
    fail(__FILE__, __LINE__, b);
    return;
  }
  const std::string got = fmt(ev);
  ++checks();
  if (got != want) {
    char b[400];
    snprintf(b, sizeof b, "C1 %s: got [%s] want [%s]", label, got.c_str(), want);
    fail(__FILE__, __LINE__, b);
  }
  CHECK_EQ(info.cycle_deg, cycle);
  CHECK_EQ(info.count, ev.size());
  CHECK(checkEvents(ev.data(), ev.size()) == Status::Ok);
}

static void testSmallVectors() {
  Profile half = mkp();
  Profile p;
  p = mkp(); sym(&p, 0, 1, 1, 2);
  expectRow("one tooth", p, 360, "0:01 32768:00");
  p = mkp(); sym(&p, 0, 3, 1, 3);
  expectRow("odd teeth", p, 360, "0:01 7282:00 21845:01 29127:00 43691:01 50972:00");
  p = mkp();
  miss(&p, 0, 4, 1, 2, {makeRun(RunType::Teeth, 1), makeRun(RunType::Missing, 1),
                        makeRun(RunType::Teeth, 1), makeRun(RunType::High, 1)});
  expectRow("held HIGH across the wrap", p, 360, "8192:00 32768:01 40960:00 49152:01");
  p = mkp(); win(&p, 0, {4096, 61440}, true);
  expectRow("window across the wrap", p, 360, "4096:00 61440:01");
  p = mkp(); sym(&p, 0, 1, 1, 4, 8192);
  expectRow("phase later", p, 360, "8192:01 24576:00");
  p = mkp(); sym(&p, 0, 1, 1, 4, 57344);
  expectRow("phase earlier (wraps)", p, 360, "8192:00 57344:01");
  p = mkp(); sym(&p, 0, 1, 1, 2); win(&p, 1, {0, 32768});
  expectRow("crank duplicated", p, 720, "0:03 16384:02 32768:01 49152:00");
  p = mkp(); sym(&p, 0, 1, 1, 2); win(&p, 1, {0, 32768}, false, 49152);
  expectRow("cam phase across the wrap", p, 720, "0:03 16384:00 32768:01 49152:02");
  p = mkp(); sym(&p, 0, 1, 1, 4, 8192); win(&p, 1, {0, 32768});
  expectRow("crank phase in a 720 cycle", p, 720, "0:02 4096:03 12288:02 32768:00 36864:01 45056:00");
  p = mkp(); sym(&p, 0, 1, 1, 4, 1); win(&p, 1, {0, 32768});
  expectRow("crank odd phase in a 720 cycle", p, 720, "0:02 1:03 8193:02 32768:00 32769:01 40961:00");
  p = mkp(); win(&p, 0, {1000, 1001}); win(&p, 1, {0, 32768});
  expectRow("crank window [1000,1001] in 720", p, 720, "0:02 500:03 501:02 32768:00 33268:01 33269:00");
  p = mkp(); win(&p, 0, {1001, 1002}); win(&p, 1, {0, 32768});
  expectRow("crank window [1001,1002] in 720", p, 720, "0:02 32768:00");
  p = mkp(); win(&p, 0, {65534, 65535}); win(&p, 1, {0, 32768});
  expectRow("crank window at the domain end", p, 720, "0:02 32767:03 32768:00 65535:01");
  p = mkp(); sym(&p, 0, 1, 1, 2); p.ch[0].invert = true;
  expectRow("invert", p, 360, "0:00 32768:01");
  p = mkp(); win(&p, 2, {}, true);
  expectRow("cam only, constant", p, 720, "0:04");
  (void)half;
}

// ---- C2: the compile table (Hall columns, and the VR work-bound column) -------------------------

struct CompileRow {
  const char* name;
  uint16_t cycle;
  size_t hallCount;
  const char* hallCrc;
  size_t bound;
  bool vrCkp;
  uint8_t vrCam;
  size_t vrBound;
};
static const CompileRow kRows[kGoldenCount] = {
    {"min_record_16", 360, 1, "2144df1c", 1, true, 0, 1},
    {"min_record_17", 360, 1, "385fee5d", 1, true, 0, 1},
    {"min_symmetric", 360, 2, "4f4b174c", 2, true, 0, 6},
    {"sixty_minus_two", 360, 116, "c6e80d6a", 116, true, 0, 348},
    {"sixty_minus_two_halfmoon", 720, 232, "44887c58", 234, true, 1, 702},
    {"odd_seven", 360, 14, "2ce98521", 14, true, 0, 42},
    {"ngc_held_high", 720, 132, "08e51366", 136, true, 1, 408},
    {"wrap_window_inverted", 720, 16, "bde4da13", 18, true, 1, 54},
    {"three_channels", 720, 157, "33f08bc2", 158, true, 2, 446},
    {"constant_high_cam", 720, 8, "0f1fc643", 8, true, 2, 24},
    {"crank_windows", 720, 10, "905d17f7", 10, true, 1, 30},
    {"utf8_name", 360, 120, "1375f7aa", 120, true, 0, 360},
    {"vr_wrap_tooth", 360, 2, "35825461", 2, true, 0, 6},
};

static void testCompileTable() {
  for (int i = 0; i < kGoldenCount; ++i) {
    const CompileRow& r = kRows[i];
    Profile p;
    CHECK(buildGolden(i, &p));
    CHECK(strcmp(goldenName(i), r.name) == 0);
    EvList ev;
    CompileInfo info = {0, 0};
    const Status s = comp(p, &ev, &info);
    char b[160];
    snprintf(b, sizeof b, "C2 %s: compile status %s", r.name, statusName(s));
    ++checks();
    if (s != Status::Ok) { fail(__FILE__, __LINE__, b); continue; }
    snprintf(b, sizeof b, "C2 %s cycle", r.name);
    ++checks(); if (info.cycle_deg != r.cycle) fail(__FILE__, __LINE__, b);
    snprintf(b, sizeof b, "C2 %s Hall count (got %zu)", r.name, ev.size());
    ++checks(); if (ev.size() != r.hallCount) fail(__FILE__, __LINE__, b);
    snprintf(b, sizeof b, "C2 %s Hall CRC (got %08x)", r.name, unsigned(eventsCrc(ev)));
    ++checks(); if (eventsCrc(ev) != hex32(r.hallCrc)) fail(__FILE__, __LINE__, b);
    snprintf(b, sizeof b, "C2 %s work bound (got %zu)", r.name, compileWorkBound(p, CompileOptions()));
    ++checks(); if (compileWorkBound(p, CompileOptions()) != r.bound) fail(__FILE__, __LINE__, b);
    CompileOptions vo;
    vo.vr_ckp = r.vrCkp;
    vo.vr_cam = r.vrCam;
    snprintf(b, sizeof b, "C2 %s VR work bound (got %zu)", r.name, compileWorkBound(p, vo));
    ++checks(); if (compileWorkBound(p, vo) != r.vrBound) fail(__FILE__, __LINE__, b);
    CHECK(ev.size() <= r.bound);
  }
}

// ---- C3, C12, C13: anchors against the built-in tables -------------------------------------------

static const Table* findName(const std::vector<Table>& t, const char* name) {
  for (size_t i = 0; i < t.size(); ++i) if (t[i].name == name) return &t[i];
  return nullptr;
}
static const Table* findLegacy(const std::vector<Table>& t, long long idx) {
  for (size_t i = 0; i < t.size(); ++i) if (t[i].legacy == idx) return &t[i];
  return nullptr;
}
static EvList tableEvents(const Table& t) {
  EvList ev(t.bytes.size() + 1);
  size_t n = 0;
  const Status s = tableToEvents(t.bytes.data(), t.slots, ev.data(), ev.size(), &n);
  CHECK(s == Status::Ok);
  ev.resize(n);
  return ev;
}
// Angles at which bit 0 changes, cyclically.
static std::vector<uint16_t> lane0Changes(const EvList& ev) {
  std::vector<uint16_t> a;
  for (size_t i = 0; i < ev.size(); ++i) {
    const uint8_t prev = ev[i == 0 ? ev.size() - 1 : i - 1].state;
    if ((ev[i].state ^ prev) & 1u) a.push_back(ev[i].angle);
  }
  return a;
}

static void testAnchors(const std::vector<Table>& tables) {
  // C3: sixty_minus_two equals tableToEvents of the built-in table of the same name.
  const Table* t60 = findName(tables, "sixty_minus_two");
  CHECK(t60 != nullptr);
  Profile p;
  CHECK(buildGolden(3, &p));
  EvList ev, ref;
  CompileInfo info = {0, 0};
  CHECK(comp(p, &ev, &info) == Status::Ok);
  if (t60) {
    ref = tableEvents(*t60);
    CHECK(sameEvents(ev, ref));
    CHECK_EQ(ev.size(), 116);
  }

  // C12: held-HIGH anchor against the NGC built-ins (bit 0 = crank).
  Profile ngc = mkp();
  miss(&ngc, 0, 36, 1, 2, {makeRun(RunType::Teeth, 16), makeRun(RunType::Missing, 2),
                           makeRun(RunType::Teeth, 16), makeRun(RunType::High, 2)});
  EvList nev;
  CHECK(comp(ngc, &nev, &info) == Status::Ok);
  CHECK_EQ(info.cycle_deg, 360);
  Bytes r360(360);
  CHECK(eventsToTable(nev.data(), nev.size(), 360, r360.data()) == Status::Ok);
  static const struct { long long idx; int k; } kNgc[3] = {{29, 25}, {30, 205}, {31, 205}};
  for (int a = 0; a < 3; ++a) {
    const Table* t = findLegacy(tables, kNgc[a].idx);
    CHECK(t != nullptr);
    if (!t) continue;
    CHECK_EQ(t->slots, 720);
    int bad = 0;
    for (int j = 0; j < 720 && t->slots == 720; ++j)
      if (r360[j % 360] != (t->bytes[(j + kNgc[a].k) % 720] & 1u)) ++bad;
    CHECK_EQ(bad, 0);
  }

  // C13: crank lane of compiled sixty_minus_two_halfmoon equals that of built-in sixty_minus_two_with_cam.
  const Table* tc = findName(tables, "sixty_minus_two_with_cam");
  CHECK(tc != nullptr);
  Profile hm;
  CHECK(buildGolden(4, &hm));
  EvList hev;
  CHECK(comp(hm, &hev, &info) == Status::Ok);
  if (tc) {
    const EvList tev = tableEvents(*tc);
    const std::vector<uint16_t> a = lane0Changes(hev), b = lane0Changes(tev);
    CHECK_EQ(a.size(), 116 * 2);
    CHECK(a == b);
  }
}

// ---- C4: the painting oracle --------------------------------------------------------------------

static void testPaintingOracle() {
  Xorshift32 r(0xC0A11E);
  std::vector<uint8_t> lv;
  for (int iter = 0; iter < 300; ++iter) {
    Profile p;
    randomProfile(r, &p);
    EvList ev;
    CompileInfo info = {0, 0};
    const Status s = comp(p, &ev, &info);
    char b[200];
    snprintf(b, sizeof b, "C4 profile %d compiles (%s)", iter, statusName(s));
    ++checks();
    if (s != Status::Ok) { fail(__FILE__, __LINE__, b); continue; }
    CHECK(checkEvents(ev.data(), ev.size()) == Status::Ok);
    CHECK_EQ(info.cycle_deg, cycleDegrees(p));
    CHECK(ev.size() <= compileWorkBound(p, CompileOptions()));
    std::vector<uint8_t> want(65536, 0);
    for (int ch = 0; ch < kChannels; ++ch) {
      if (!p.ch[ch].enabled) continue;
      paintLane(p, ch, &lv);
      const uint8_t inv = p.ch[ch].invert ? 1 : 0;
      for (uint32_t a = 0; a < 65536; ++a) want[a] = uint8_t(want[a] | ((lv[a] ^ inv) << ch));
    }
    uint32_t bad = 0, first = 0;
    for (uint32_t a = 0; a < 65536; ++a)
      if (stateAt(ev.data(), ev.size(), Bam(a)) != want[a]) { if (!bad) first = a; ++bad; }
    snprintf(b, sizeof b, "C4 profile %d: %u angles differ, first at %u (key %s)", iter, unsigned(bad),
             unsigned(first), p.key);
    ++checks();
    if (bad) fail(__FILE__, __LINE__, b);
  }
}

// ---- C5 / C6 / C7: phase, crank duplication, symmetric versus missing, invert, disabled ---------

static void testPhaseAndLanes() {
  Xorshift32 r(0xC5C6C7);
  for (int iter = 0; iter < 50; ++iter) {
    Profile p;
    randomProfile(r, &p);
    for (int ch = 0; ch < kChannels; ++ch) p.ch[ch].phase = 0;
    EvList e0;
    CompileInfo info = {0, 0};
    CHECK(comp(p, &e0, &info) == Status::Ok);
    const bool is720 = cycleDegrees(p) == 720;
    for (int ch = 0; ch < kChannels; ++ch) {
      if (!p.ch[ch].enabled) continue;
      const bool crank720 = ch == 0 && is720;
      const uint16_t r1[5] = {1, 2, 16384, 32768, 65535};
      const uint16_t r2[4] = {2, 16384, 32768, 65534};
      const int cnt = crank720 ? 4 : 5;
      for (int k = 0; k < cnt; ++k) {
        const uint16_t phi = crank720 ? r2[k] : r1[k];
        const uint16_t delta = crank720 ? uint16_t(phi / 2) : phi;
        Profile q = p;
        q.ch[ch].phase = phi;
        EvList e1;
        CHECK(comp(q, &e1, &info) == Status::Ok);
        const uint8_t lane = uint8_t(1u << ch);
        CHECK(rotMatch(e1, e0, delta, lane));
        CHECK(rotMatch(e1, e0, 0, uint8_t(line::kAllMask & ~lane)));
      }
    }
  }

  // C6: in every 720 result the crank lane repeats after 32768 units.
  for (int iter = 0; iter < 150; ++iter) {
    Profile p;
    if (iter < kGoldenCount) CHECK(buildGolden(iter, &p)); else randomProfile(r, &p);
    if (cycleDegrees(p) != 720 || !p.ch[0].enabled) continue;
    EvList ev;
    CompileInfo info = {0, 0};
    CHECK(comp(p, &ev, &info) == Status::Ok);
    bool ok = true;
    for (size_t i = 0; i < ev.size() && ok; ++i)
      for (int k = 0; k < 2; ++k) {
        const uint16_t a = uint16_t(ev[i].angle - k);
        const uint8_t inv = p.ch[0].invert ? 1 : 0;
        (void)inv;
        if (((at(ev, a) ^ at(ev, uint16_t(a + 0x8000))) & 1u) != 0) ok = false;
      }
    CHECK(ok);
  }

  // C7: symmetric(T, n, d) equals missing(T, n, d, [T t]); invert is the lane XOR; a disabled
  // channel's lane is 0.
  for (int iter = 0; iter < 100; ++iter) {
    const uint16_t T = uint16_t(r.range(1, 200));
    const uint8_t d = uint8_t(r.range(2, 9)), n = uint8_t(r.range(1, d - 1u));
    const uint16_t phi = uint16_t(r.next());
    Profile a = mkp(), b = mkp();
    sym(&a, 0, T, n, d, phi);
    miss(&b, 0, T, n, d, {makeRun(RunType::Teeth, T)}, phi);
    if (iter & 1) { win(&a, 1, {0, 32768}); win(&b, 1, {0, 32768}); }
    EvList ea, eb;
    CompileInfo info = {0, 0};
    CHECK(comp(a, &ea, &info) == Status::Ok);
    CHECK(comp(b, &eb, &info) == Status::Ok);
    CHECK(sameEvents(ea, eb));
  }
  for (int iter = 0; iter < 60; ++iter) {
    Profile p;
    randomProfile(r, &p);
    EvList e0;
    CompileInfo info = {0, 0};
    CHECK(comp(p, &e0, &info) == Status::Ok);
    for (int ch = 0; ch < kChannels; ++ch) {
      if (!p.ch[ch].enabled) {
        for (size_t i = 0; i < e0.size(); ++i) CHECK((e0[i].state & (1u << ch)) == 0);
        continue;
      }
      Profile q = p;
      q.ch[ch].invert = !q.ch[ch].invert;
      EvList e1;
      CHECK(comp(q, &e1, &info) == Status::Ok);
      CHECK(xorMatch(e1, e0, uint8_t(1u << ch)));
    }
  }
}

// ---- C8: held-HIGH runs equal the windows profile computed from the run list --------------------

static void testHeldHigh() {
  Xorshift32 r(0xC8C8);
  for (int iter = 0; iter < 106; ++iter) {
    uint16_t T;
    uint8_t d, n;
    std::vector<uint16_t> runs;
    if (iter == 0) {                       // 1t 1m 1t 1h
      T = 4; d = 2; n = 1;
      runs = {makeRun(RunType::Teeth, 1), makeRun(RunType::Missing, 1), makeRun(RunType::Teeth, 1),
              makeRun(RunType::High, 1)};
    } else if (iter == 1) {                // the NGC run list
      T = 36; d = 2; n = 1;
      runs = {makeRun(RunType::Teeth, 16), makeRun(RunType::Missing, 2), makeRun(RunType::Teeth, 16),
              makeRun(RunType::High, 2)};
    } else if (iter == 2) {                // h first and last: the held run is adjacent to a tooth across the wrap
      T = 6; d = 3; n = 2;
      runs = {makeRun(RunType::High, 1), makeRun(RunType::Teeth, 2), makeRun(RunType::Missing, 1),
              makeRun(RunType::Teeth, 1), makeRun(RunType::High, 1)};
    } else if (iter == 3) {                // everything held HIGH
      T = 5; d = 4; n = 1;
      runs = {makeRun(RunType::High, 5)};
    } else {
      T = uint16_t(r.range(3, 40));
      d = uint8_t(r.range(2, 6));
      n = uint8_t(r.range(1, d - 1u));
      uint32_t left = T;
      while (left > 0) {
        const uint32_t cnt = r.range(1, left < 6 ? left : 6);
        runs.push_back(makeRun(RunType(r.below(3)), uint16_t(cnt)));
        left -= cnt;
      }
    }
    Profile p = mkp();
    miss(&p, 0, T, n, d, std::initializer_list<uint16_t>());   // header only, words appended below
    for (size_t i = 0; i < runs.size(); ++i) p.pool[i] = runs[i];
    p.ch[0].word_count = uint16_t(runs.size());

    // Paint the waveform from the run list (position by position, sub-slot by sub-slot).
    const uint32_t M = uint32_t(T) * d;
    std::vector<uint8_t> lv(65536, 0);
    uint32_t pos = 0;
    for (size_t i = 0; i < runs.size(); ++i)
      for (uint32_t k = 0; k < runCount(runs[i]); ++k, ++pos)
        for (uint32_t j = 0; j < d; ++j) {
          const uint8_t t = runTypeBits(runs[i]);
          const bool high = t == uint8_t(RunType::High) || (t == uint8_t(RunType::Teeth) && j < n);
          if (!high) continue;
          const uint32_t s = pos * d + j;
          for (uint32_t a = bamOfFraction(s, M), e = bamOfFraction(s + 1, M); a != e; a = (a + 1) & 0xFFFFu)
            lv[a] = 1;
        }
    // bamOfFraction(M, M) is 0: the last sub-slot is painted up to angle 65535 and stops at 0.
    std::vector<uint16_t> edges;
    for (uint32_t a = 0; a < 65536; ++a)
      if (lv[a] != lv[(a + 65535) & 0xFFFFu]) edges.push_back(uint16_t(a));
    Profile w = mkp();
    setWin(&w, 0, edges, lv[65535] != 0, 0);

    EvList ep, ew;
    CompileInfo info = {0, 0};
    const Status sp = comp(p, &ep, &info);
    const Status sw = comp(w, &ew, &info);
    CHECK(sp == Status::Ok);
    CHECK(sw == Status::Ok);
    if (!sameEvents(ep, ew)) {
      char b[160];
      snprintf(b, sizeof b, "C8 case %d: missing-with-h differs from its windows form", iter);
      ++checks();
      fail(__FILE__, __LINE__, b);
    } else {
      ++checks();
    }
  }
}

// ---- C9: capacity, errors -----------------------------------------------------------------------

static void testCapacity() {
  Xorshift32 r(0xC9C9);
  for (int iter = 0; iter < 40; ++iter) {
    Profile p;
    if (iter < kGoldenCount) CHECK(buildGolden(iter, &p)); else randomProfile(r, &p);
    const CompileOptions o;
    const size_t bound = compileWorkBound(p, o);
    CHECK(bound >= 1);
    EvList ev(bound), ref;
    CompileInfo info = {7, 7};
    CHECK(compileProfile(p, o, ev.data(), bound, &info) == Status::Ok);
    CHECK(info.count >= 1 && info.count <= bound);
    CHECK_EQ(info.cycle_deg, cycleDegrees(p));
    ev.resize(info.count);
    ref = ev;
    // Pre-filled 0xFF buffer: identical result.
    EvList dirty(bound);
    memset(dirty.data(), 0xFF, dirty.size() * sizeof(EdgeEvent));
    CompileInfo i2 = {0, 0};
    CHECK(compileProfile(p, o, dirty.data(), bound, &i2) == Status::Ok);
    dirty.resize(i2.count);
    CHECK(sameEvents(dirty, ref));
    // One slot short of the result.
    if (ref.size() >= 2) {
      EvList small(ref.size() - 1);
      CompileInfo i3 = {9, 9};
      CHECK(compileProfile(p, o, small.data(), small.size(), &i3) == Status::TooManyEvents);
      CHECK_EQ(i3.count, 0);
      CHECK_EQ(i3.cycle_deg, 0);
    }
  }
  // Arguments.
  Profile p = mkp();
  sym(&p, 0, 4, 1, 2);
  EdgeEvent buf[16];
  CompileInfo info = {5, 5};
  const CompileOptions o;
  CHECK(compileProfile(p, o, nullptr, 16, &info) == Status::BadArgument);
  CHECK(compileProfile(p, o, buf, 0, &info) == Status::BadArgument);
  CHECK(compileProfile(p, o, buf, 16, nullptr) == Status::BadArgument);
  CHECK_EQ(info.count, 0);
  // An invalid profile returns its validation status, and its bound is 0.
  Profile z;
  memset(&z, 0, sizeof z);
  CHECK(compileProfile(z, o, buf, 16, &info) == Status::BadKey);
  CHECK_EQ(compileWorkBound(z, o), 0);
  Profile bad = p;
  bad.ch[0].duty_num = 2;                       // num == den
  CHECK(compileProfile(bad, o, buf, 16, &info) == validateProfile(bad));
  CHECK(validateProfile(bad) == Status::BadDuty);
  bad = p;
  bad.ch[0].teeth = 0;
  CHECK(compileProfile(bad, o, buf, 16, &info) == Status::BadTeeth);
  // Revision 3 (I17, D34): a dirty text tail or a dirty unused pool word is NotCanonical, with
  // info {0, 0} and a work bound of 0.
  Profile h;
  CHECK(buildGolden(4, &h));                    // sixty_minus_two_halfmoon
  CHECK(compileWorkBound(h, o) > 0);
  Profile dirty = h;
  dirty.key[strlen(dirty.key) + 1] = 'x';       // one byte after the key terminator
  info = {5, 5};
  CHECK(compileProfile(dirty, o, buf, 16, &info) == Status::NotCanonical);
  CHECK_EQ(info.count, 0);
  CHECK_EQ(info.cycle_deg, 0);
  CHECK_EQ(compileWorkBound(dirty, o), 0);
  dirty = h;
  dirty.pool[511] = 1;                          // an unused pool word
  info = {5, 5};
  CHECK(compileProfile(dirty, o, buf, 16, &info) == Status::NotCanonical);
  CHECK_EQ(info.count, 0);
  CHECK_EQ(info.cycle_deg, 0);
  CHECK_EQ(compileWorkBound(dirty, o), 0);
  // A VR channel selector out of range.
  CompileOptions vo;
  vo.vr_cam = 3;
  CHECK(compileProfile(p, vo, buf, 16, &info) == Status::BadArgument);
  CHECK_EQ(info.count, 0);
  CHECK_EQ(info.cycle_deg, 0);
}

// ---- C10: the same waveform gives the same events (I16) -----------------------------------------

static std::vector<uint16_t> randomEdges(Xorshift32& r) {
  const uint32_t e = r.below(16) * 2;                 // 0..30, even
  std::vector<uint16_t> v;
  while (v.size() < e) {
    const uint16_t a = uint16_t(r.next());
    if (std::find(v.begin(), v.end(), a) == v.end()) v.push_back(a);
  }
  std::sort(v.begin(), v.end());
  return v;
}

static void testSameWaveform() {
  Xorshift32 r(0xE0A1);
  static const uint16_t kPhases[5] = {0, 1, 3, 12345, 65535};
  for (int iter = 0; iter < 200; ++iter) {
    const std::vector<uint16_t> e = randomEdges(r);
    const bool high = r.below(2) != 0;
    const uint16_t phi = uint16_t(r.next());
    // Edges moved by the phase, re-sorted; the level just before angle 0.
    std::vector<uint16_t> moved;
    for (size_t i = 0; i < e.size(); ++i) moved.push_back(uint16_t(e[i] + phi));
    std::sort(moved.begin(), moved.end());
    const uint16_t q = uint16_t(65535u - phi);
    uint32_t cnt = 0;
    for (size_t i = 0; i < e.size(); ++i) if (e[i] <= q) ++cnt;
    const bool high2 = high != ((cnt & 1u) != 0);
    for (int where = 0; where < 3; ++where) {          // CKP in 360, CKP in 720, a cam
      Profile a = mkp(), b = mkp();
      if (where == 0) { setWin(&a, 0, e, high, phi); setWin(&b, 0, moved, high2, 0); }
      else if (where == 1) {
        setWin(&a, 0, e, high, phi); win(&a, 1, {0, 32768});
        setWin(&b, 0, moved, high2, 0); win(&b, 1, {0, 32768});
      } else { setWin(&a, 1, e, high, phi); setWin(&b, 1, moved, high2, 0); }
      EvList ea, eb;
      CompileInfo info = {0, 0};
      CHECK(comp(a, &ea, &info) == Status::Ok);
      CHECK(comp(b, &eb, &info) == Status::Ok);
      if (!sameEvents(ea, eb)) {
        char buf[160];
        snprintf(buf, sizeof buf, "C10 iter %d where %d: [%s] vs [%s]", iter, where,
                 fmt(ea).substr(0, 60).c_str(), fmt(eb).substr(0, 60).c_str());
        ++checks();
        fail(__FILE__, __LINE__, buf);
      } else {
        ++checks();
      }
    }
  }
  // symmetric(T, n, d) with a phase equals the windows channel on the exact boundaries.
  static const struct { uint16_t T; uint8_t n, d; } kSym[3] = {{64, 1, 2}, {1, 1, 4}, {16, 3, 8}};
  for (int c = 0; c < 3; ++c)
    for (int k = 0; k < 5; ++k)
      for (int cam = 0; cam < 2; ++cam) {
        const uint16_t T = kSym[c].T;
        const uint8_t n = kSym[c].n, d = kSym[c].d;
        const uint32_t M = uint32_t(T) * d;
        std::vector<uint16_t> edges;
        for (uint32_t t = 0; t < T; ++t) {
          edges.push_back(bamOfFraction(t * d, M));
          edges.push_back(bamOfFraction(t * d + n, M));
        }
        Profile a = mkp(), b = mkp();
        sym(&a, 0, T, n, d, kPhases[k]);
        setWin(&b, 0, edges, false, kPhases[k]);
        if (cam) { win(&a, 1, {0, 32768}); win(&b, 1, {0, 32768}); }
        EvList ea, eb;
        CompileInfo info = {0, 0};
        CHECK(comp(a, &ea, &info) == Status::Ok);
        CHECK(comp(b, &eb, &info) == Status::Ok);
        CHECK(sameEvents(ea, eb));
      }
}

// ---- C11: the raster vectors --------------------------------------------------------------------

static void expectRaster(const char* label, const Profile& p, uint32_t slots, const char* want) {
  EvList ev;
  CompileInfo info = {0, 0};
  CHECK(comp(p, &ev, &info) == Status::Ok);
  Bytes t(slots);
  CHECK(eventsToTable(ev.data(), ev.size(), slots, t.data()) == Status::Ok);
  std::string got;
  char b[8];
  for (uint32_t i = 0; i < slots; ++i) { snprintf(b, sizeof b, "%s%02x", i ? " " : "", unsigned(t[i])); got += b; }
  ++checks();
  if (got != want) {
    char m[200];
    snprintf(m, sizeof m, "C11 %s: got [%s] want [%s]", label, got.c_str(), want);
    fail(__FILE__, __LINE__, m);
  }
}

static void testRaster() {
  Profile p = mkp();
  win(&p, 0, {10000, 40000});
  expectRaster("win 10000,40000 / 4", p, 4, "00 01 00 00");
  p = mkp(); win(&p, 0, {3000, 30000});
  expectRaster("win 3000,30000 / 8", p, 8, "01 01 01 01 00 00 00 00");
  p = mkp(); win(&p, 0, {9000, 17000});
  expectRaster("win 9000,17000 / 4", p, 4, "00 00 00 00");
  Profile g;
  CHECK(buildGolden(5, &g));
  expectRaster("odd_seven / 5", g, 5, "00 01 00 00 01");
}

// ---- main ---------------------------------------------------------------------------------------

int main(int argc, char** argv) {
  const char* tablesPath = kDefaultTables;
  for (int i = 1; i + 1 < argc; ++i)
    if (strcmp(argv[i], "--tables") == 0) tablesPath = argv[i + 1];
  std::vector<Table> tables;
  const bool haveTables = loadTables(tablesPath, &tables);
  CHECK(haveTables);
  CHECK_EQ(tables.size(), 64);

  testSmallVectors();
  testCompileTable();
  testAnchors(tables);
  testPaintingOracle();
  testPhaseAndLanes();
  testHeldHigh();
  testCapacity();
  testSameWaveform();
  testRaster();
  return finish("test_sig_compile");
}

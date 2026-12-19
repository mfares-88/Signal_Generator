// test_sig_vr.cpp - host test for the VR three-level derivation (cycle 13, G5; plan 13 section 8.5):
// core/sig_compile addVrLines and the VR options of compileProfile.
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O2 -Icore test/test_sig_vr.cpp
//   core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_compile/Events.cpp
//   core/sig_compile/Compile.cpp
// Usage: test_sig_vr [--tables <path>]   (default: the committed builtin_tables.json)
// No write mode. Expected values are plan section 6.9 (reference-model output) plus a painting
// oracle written here from section 6.7: the tooth array is built angle by angle, and the pair is
// painted from it, independently of the event-list algorithm under test.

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
static uint32_t hex32(const char* s) {
  uint32_t v = 0;
  for (; *s; ++s) v = v * 16 + uint32_t(hexVal(*s));
  return v;
}
static bool sameEvents(const EvList& a, const EvList& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i].angle != b[i].angle || a[i].state != b[i].state || a[i].rsvd != b[i].rsvd) return false;
  return true;
}

// Hall-only compile with a buffer of exactly the work bound.
static Status compHall(const Profile& p, EvList* ev, CompileInfo* info) {
  const CompileOptions o;
  const size_t bound = compileWorkBound(p, o);
  ev->assign(bound, EdgeEvent{0xFFFF, 0xFF, 0xFF});
  const Status s = compileProfile(p, o, ev->data(), ev->size(), info);
  if (s == Status::Ok) ev->resize(info->count); else ev->clear();
  return s;
}
// VR compile with a buffer of exactly the (VR) work bound, pre-filled with 0xFF.
static Status compVr(const Profile& p, const CompileOptions& o, EvList* ev, CompileInfo* info) {
  const size_t bound = compileWorkBound(p, o);
  ev->assign(bound, EdgeEvent{0xFFFF, 0xFF, 0xFF});
  const Status s = compileProfile(p, o, ev->data(), ev->size(), info);
  if (s == Status::Ok) ev->resize(info->count); else ev->clear();
  return s;
}

// ---- the painting oracle (plan section 6.7, angle by angle) -------------------------------------

// State at every angle of a valid list, by a sweep (not stateAt).
static void expand(const EvList& ev, Bytes* full) {
  full->assign(65536, 0);
  size_t idx = 0;
  for (uint32_t a = 0; a < 65536; ++a) {
    while (idx < ev.size() && ev[idx].angle <= a) ++idx;
    (*full)[a] = idx == 0 ? ev.back().state : ev[idx - 1].state;
  }
}

static uint8_t posBit(VrPair pr) { return pr == VrPair::Ckp ? line::kVrCkpPos : line::kVrCmpPos; }
static uint8_t negBit(VrPair pr) { return pr == VrPair::Ckp ? line::kVrCkpNeg : line::kVrCmpNeg; }

struct Painted {
  Bytes want;        // expected state at every angle
  Bytes tooth;       // source tooth level at every angle
  size_t teeth = 0;
  bool narrow = false;
};
// Paints the expected state after addVrLines. `narrow` is set when a tooth is one unit wide.
static void paintVr(const Bytes& full, const VrSpec& spec, Painted* out) {
  out->want = full;
  out->tooth.assign(65536, 0);
  out->teeth = 0;
  out->narrow = false;
  for (uint32_t a = 0; a < 65536; ++a)
    out->tooth[a] = uint8_t(((full[a] & spec.src_line) != 0) != spec.src_inverted);
  const uint8_t first = spec.polarity == VrPolarity::Normal ? posBit(spec.pair) : negBit(spec.pair);
  const uint8_t second = spec.polarity == VrPolarity::Normal ? negBit(spec.pair) : posBit(spec.pair);
  for (uint32_t r = 0; r < 65536; ++r) {
    if (!out->tooth[r] || out->tooth[(r + 65535u) & 0xFFFFu]) continue;   // not a rising edge
    uint32_t w = 0;
    while (out->tooth[(r + w) & 0xFFFFu]) ++w;
    ++out->teeth;
    const uint32_t hw = w / 2;
    if (hw == 0) { out->narrow = true; continue; }
    for (uint32_t k = 0; k < hw; ++k) {
      out->want[(r + k) & 0xFFFFu] = uint8_t(out->want[(r + k) & 0xFFFFu] | first);
      out->want[(r + hw + k) & 0xFFFFu] = uint8_t(out->want[(r + hw + k) & 0xFFFFu] | second);
    }
  }
}

static uint8_t swapPair(uint8_t s, VrPair pr) {
  const uint8_t p = posBit(pr), n = negBit(pr);
  uint8_t o = uint8_t(s & ~(p | n));
  if (s & p) o = uint8_t(o | n);
  if (s & n) o = uint8_t(o | p);
  return o;
}

// Total angle (out of 65536) over which `bit` is HIGH in a valid list.
static uint32_t highAngle(const EvList& ev, uint8_t bit) {
  uint32_t total = 0;
  for (size_t i = 0; i < ev.size(); ++i) {
    if (!(ev[i].state & bit)) continue;
    const uint32_t next = i + 1 < ev.size() ? ev[i + 1].angle : uint32_t(ev[0].angle) + 65536u;
    total += next - ev[i].angle;
  }
  return total;
}

// V8 (revision 3): shiftLines on a list that carries VR lines moves a pair whole or not at all.
static void checkShiftVr(const EvList& in, const char* label) {
  char b[200];
  static const uint8_t kOk[5] = {0x18, 0x60, 0x19, 0x78, 0x7F};
  static const uint8_t kBad[8] = {0x08, 0x10, 0x20, 0x40, 0x09, 0x38, 0x58, 0x77};
  static const uint16_t kDelta[3] = {1, 32768, 65535};
  const size_t cap = 7 * in.size();
  for (uint8_t m : kOk)
    for (uint16_t d : kDelta) {
      EvList a(in);
      a.resize(cap + 1, EdgeEvent{0xFFFF, 0xFF, 0xFF});
      size_t n = 0;
      const Status st = shiftLines(a.data(), in.size(), cap, m, d, &n);
      snprintf(b, sizeof b, "%s: V8 shiftLines mask %02x delta %u gives Ok (got %s)", label, m, unsigned(d), statusName(st));
      ++checks();
      if (st != Status::Ok) { fail(__FILE__, __LINE__, b); continue; }
      a.resize(n);
      snprintf(b, sizeof b, "%s: V8 mask %02x delta %u: V1 checkEvents", label, m, unsigned(d));
      ++checks(); if (checkEvents(a.data(), a.size()) != Status::Ok) fail(__FILE__, __LINE__, b);
      snprintf(b, sizeof b, "%s: V8 mask %02x delta %u: V2 Pos angle equals Neg angle per pair", label, m, unsigned(d));
      ++checks();
      if (highAngle(a, line::kVrCkpPos) != highAngle(a, line::kVrCkpNeg) ||
          highAngle(a, line::kVrCmpPos) != highAngle(a, line::kVrCmpNeg))
        fail(__FILE__, __LINE__, b);
    }
  for (uint8_t m : kBad) {
    EvList a(in);
    a.resize(cap + 1, EdgeEvent{0xFFFF, 0xFF, 0xFF});
    const EvList before = a;
    size_t n = 99;
    const Status st = shiftLines(a.data(), in.size(), cap, m, 1000, &n);
    snprintf(b, sizeof b, "%s: V8 shiftLines mask %02x is BadArgument, list unchanged (got %s)", label, m, statusName(st));
    ++checks();
    if (st != Status::BadArgument || n != 0 || !sameEvents(a, before)) fail(__FILE__, __LINE__, b);
  }
}

// One application of addVrLines with every property of section 8.5. Returns the status; on Ok the
// list in `*out`. `label` names the case in failure lines.
static Status runVr(const EvList& in, const VrSpec& spec, const char* label, EvList* out) {
  char b[200];
  Bytes full;
  expand(in, &full);
  Painted pt;
  paintVr(full, spec, &pt);
  const uint8_t pairMask = uint8_t(posBit(spec.pair) | negBit(spec.pair));

  const size_t cap = in.size() + 4 * pt.teeth;
  EvList buf(cap + 3, EdgeEvent{0xFFFF, 0xFF, 0xFF});
  std::copy(in.begin(), in.end(), buf.begin());
  size_t count = 77777;
  const Status s = addVrLines(buf.data(), in.size(), cap, spec, &count);

  if (pt.narrow) {
    snprintf(b, sizeof b, "%s: narrow tooth gives VrToothTooNarrow (got %s)", label, statusName(s));
    ++checks(); if (s != Status::VrToothTooNarrow) fail(__FILE__, __LINE__, b);
    out->clear();
    return s;
  }
  snprintf(b, sizeof b, "%s: addVrLines status (got %s)", label, statusName(s));
  ++checks();
  if (s != Status::Ok) { fail(__FILE__, __LINE__, b); out->clear(); return s; }
  buf.resize(count);
  *out = buf;

  snprintf(b, sizeof b, "%s: V1 normal form (EV1-EV6)", label);
  ++checks(); if (checkEvents(buf.data(), buf.size()) != Status::Ok) fail(__FILE__, __LINE__, b);

  Bytes res;
  expand(buf, &res);
  bool oracle = true, hall = true, v4 = true, ev6 = true;
  uint32_t posTotal = 0, negTotal = 0;
  const uint8_t pb = posBit(spec.pair), nb = negBit(spec.pair);
  for (uint32_t a = 0; a < 65536; ++a) {
    if (res[a] != pt.want[a]) oracle = false;
    if ((res[a] & ~pairMask) != (full[a] & ~pairMask)) hall = false;     // V3
    if (!pt.tooth[a] && (res[a] & pairMask) != 0) v4 = false;           // V4 (I15)
    if ((res[a] & pairMask) == pairMask) ev6 = false;
    if (res[a] & pb) ++posTotal;
    if (res[a] & nb) ++negTotal;
  }
  snprintf(b, sizeof b, "%s: result equals the painted pair at every angle", label);
  ++checks(); if (!oracle) fail(__FILE__, __LINE__, b);
  snprintf(b, sizeof b, "%s: V3 other lines unchanged", label);
  ++checks(); if (!hall) fail(__FILE__, __LINE__, b);
  snprintf(b, sizeof b, "%s: V4 pair is 0 wherever the tooth is LOW", label);
  ++checks(); if (!v4) fail(__FILE__, __LINE__, b);
  snprintf(b, sizeof b, "%s: V1 pair bits never both HIGH", label);
  ++checks(); if (!ev6) fail(__FILE__, __LINE__, b);
  snprintf(b, sizeof b, "%s: V2 total Pos angle equals total Neg angle (%u, %u)", label, posTotal, negTotal);
  ++checks(); if (posTotal != negTotal) fail(__FILE__, __LINE__, b);

  // Events outside teeth: every event whose angle is not inside a tooth changes no pair bit.
  // (Covered by V4 and the oracle; the count below pins the minimum growth.)
  snprintf(b, sizeof b, "%s: no event added when there are no teeth", label);
  ++checks(); if (pt.teeth == 0 && count != in.size()) fail(__FILE__, __LINE__, b);

  // Capacity: one event short fails, and the buffer's size bound n + 4 x teeth was enough.
  if (pt.teeth > 0 && count >= 1) {
    EvList tight(in.begin(), in.end());
    tight.resize(std::max(in.size(), count - 1), EdgeEvent{0xFFFF, 0xFF, 0xFF});
    size_t c2 = 5;
    const Status s2 = addVrLines(tight.data(), in.size(), count - 1, spec, &c2);
    snprintf(b, sizeof b, "%s: cap = count - 1 gives TooManyEvents (got %s)", label, statusName(s2));
    ++checks(); if (s2 != Status::TooManyEvents) fail(__FILE__, __LINE__, b);
    EvList exact(in.begin(), in.end());
    exact.resize(std::max(in.size(), count), EdgeEvent{0xFFFF, 0xFF, 0xFF});
    c2 = 5;
    // cap == count is allowed to succeed or to fail (D24 allows either between the two bounds);
    // when it succeeds the result is the same list.
    const Status s3 = addVrLines(exact.data(), in.size(), count, spec, &c2);
    ++checks();
    if (s3 == Status::Ok) {
      exact.resize(c2);
      if (!sameEvents(exact, buf)) fail(__FILE__, __LINE__, "cap == count result differs");
    } else if (s3 != Status::TooManyEvents) {
      fail(__FILE__, __LINE__, "cap == count: unexpected status");
    }
  }

  // V6: Inverted equals Normal with the two lines of the pair swapped.
  VrSpec other = spec;
  other.polarity = spec.polarity == VrPolarity::Normal ? VrPolarity::Inverted : VrPolarity::Normal;
  EvList ob(cap + 3, EdgeEvent{0xFFFF, 0xFF, 0xFF});
  std::copy(in.begin(), in.end(), ob.begin());
  size_t oc = 0;
  const Status so = addVrLines(ob.data(), in.size(), cap, other, &oc);
  bool v6 = so == Status::Ok && oc == count;
  if (v6) {
    for (size_t i = 0; i < oc; ++i)
      if (ob[i].angle != buf[i].angle || ob[i].state != swapPair(buf[i].state, spec.pair)) v6 = false;
  }
  snprintf(b, sizeof b, "%s: V6 polarity swap equals swapped pair lines", label);
  ++checks(); if (!v6) fail(__FILE__, __LINE__, b);

  // V7: rotating the source rotates the pair: shift-then-VR equals VR-then-shift (all 7 lines).
  static const uint16_t kDelta[3] = {1, 32768, 65535};
  bool v7 = true;
  for (int d = 0; d < 3 && v7; ++d) {
    EvList a(in.begin(), in.end());
    a.resize(cap + 3 + in.size(), EdgeEvent{0xFFFF, 0xFF, 0xFF});
    size_t na = 0;
    if (shiftLines(a.data(), in.size(), a.size(), line::kAllMask, kDelta[d], &na) != Status::Ok) { v7 = false; break; }
    size_t cap2 = na + 4 * pt.teeth;
    a.resize(cap2 + 3, EdgeEvent{0xFFFF, 0xFF, 0xFF});
    size_t ca = 0;
    if (addVrLines(a.data(), na, cap2, spec, &ca) != Status::Ok) { v7 = false; break; }
    a.resize(ca);
    EvList c(buf.begin(), buf.end());
    c.resize(buf.size() + 8, EdgeEvent{0xFFFF, 0xFF, 0xFF});
    size_t nc = 0;
    if (shiftLines(c.data(), buf.size(), c.size(), line::kAllMask, kDelta[d], &nc) != Status::Ok) { v7 = false; break; }
    c.resize(nc);
    if (!sameEvents(a, c)) v7 = false;
  }
  snprintf(b, sizeof b, "%s: V7 shifting the source shifts the pair", label);
  ++checks(); if (!v7) fail(__FILE__, __LINE__, b);
  checkShiftVr(buf, label);                                              // V8
  return s;
}

// ---- the small-vector VR rows (section 6.9) -----------------------------------------------------

static void expectVr(const char* name, const Profile& p, const CompileOptions& o, uint16_t cycle,
                     const char* want) {
  EvList ev;
  CompileInfo info = {0, 0};
  const Status s = compVr(p, o, &ev, &info);
  char b[400];
  snprintf(b, sizeof b, "%s: status (got %s)", name, statusName(s));
  ++checks();
  if (s != Status::Ok) { fail(__FILE__, __LINE__, b); return; }
  snprintf(b, sizeof b, "%s: got [%s] want [%s]", name, fmt(ev).c_str(), want);
  ++checks(); if (fmt(ev) != want) fail(__FILE__, __LINE__, b);
  snprintf(b, sizeof b, "%s: cycle %u", name, unsigned(info.cycle_deg));
  ++checks(); if (info.cycle_deg != cycle) fail(__FILE__, __LINE__, b);
  snprintf(b, sizeof b, "%s: normal form", name);
  ++checks(); if (checkEvents(ev.data(), ev.size()) != Status::Ok) fail(__FILE__, __LINE__, b);
}

static void testSmallVectors() {
  CompileOptions ck;
  ck.vr_ckp = true;
  {
    Profile p = mkp();
    sym(&p, 0, 1, 1, 2);
    expectVr("VR centre", p, ck, 360, "0:09 16384:11 32768:00");
    p.ch[0].sensor.polarity = VrPolarity::Inverted;
    expectVr("VR centre, inverted polarity", p, ck, 360, "0:11 16384:09 32768:00");
    p.ch[0].sensor.polarity = VrPolarity::Normal;
    p.ch[0].invert = true;
    expectVr("VR with Hall inverted", p, ck, 360, "0:08 16384:10 32768:01");
  }
  {
    Profile p = mkp();
    sym(&p, 0, 1, 1, 2);
    win(&p, 2, {8192, 16384});
    CompileOptions o;
    o.vr_cam = 2;
    expectVr("VR from CMP2", p, o, 720, "0:01 8192:25 12288:45 16384:00 32768:01 49152:00");
  }
  {
    Profile p = mkp();
    win(&p, 0, {5000, 60000}, true);
    expectVr("VR tooth across the wrap, crossing after angle 0", p, ck, 360, "5000:00 60000:09 65268:11");
  }
  {
    Profile p = mkp();
    win(&p, 0, {3000, 64000}, true);
    expectVr("VR tooth across the wrap, crossing before angle 0", p, ck, 360, "732:11 3000:00 64000:09");
  }
  {
    Profile p = mkp();
    win(&p, 0, {4000, 61536}, true);
    expectVr("VR tooth across the wrap, crossing at angle 0", p, ck, 360, "0:11 4000:00 61536:09");
  }
  {
    Profile p = mkp();
    win(&p, 0, {0, 1000, 1001, 2000});
    expectVr("VR teeth one unit apart", p, ck, 360, "0:09 500:11 1000:00 1001:09 1500:11 1999:01 2000:00");
  }
  {
    Profile p = mkp();
    win(&p, 0, {100, 105});
    expectVr("VR odd width", p, ck, 360, "100:09 102:11 104:01 105:00");
  }
  {
    Profile p = mkp();
    win(&p, 0, {100, 101});
    EvList ev;
    CompileInfo info = {9, 9};
    const Status s = compVr(p, ck, &ev, &info);
    CHECK(s == Status::VrToothTooNarrow);
    CHECK_EQ(info.count, 0);
    CHECK_EQ(info.cycle_deg, 0);
  }
}

// ---- the VR columns of the compile table (section 6.9) ------------------------------------------

struct VrRow {
  const char* name;
  bool vrCkp;
  uint8_t vrCam;
  Status status;
  size_t count;
  const char* crc;
  size_t bound;
};
static const VrRow kVrRows[kGoldenCount] = {
    {"min_record_16", true, 0, Status::Ok, 1, "2144df1c", 1},
    {"min_record_17", true, 0, Status::Ok, 1, "385fee5d", 1},
    {"min_symmetric", true, 0, Status::Ok, 3, "ea745262", 6},
    {"sixty_minus_two", true, 0, Status::Ok, 181, "479a5c79", 348},
    {"sixty_minus_two_halfmoon", true, 1, Status::Ok, 456, "5b0c0768", 702},
    {"odd_seven", true, 0, Status::Ok, 27, "4af53c9e", 42},
    {"ngc_held_high", true, 1, Status::Ok, 254, "c8214c9c", 408},
    {"wrap_window_inverted", true, 1, Status::Ok, 24, "e2da64ec", 54},
    {"three_channels", true, 2, Status::VrToothTooNarrow, 0, "", 446},
    {"constant_high_cam", true, 2, Status::Ok, 12, "ed7ae362", 24},
    {"crank_windows", true, 1, Status::Ok, 15, "b9a98b28", 30},
    {"utf8_name", true, 0, Status::Ok, 188, "8efa52a4", 360},
    {"vr_wrap_tooth", true, 0, Status::Ok, 3, "9fb989ab", 6},
};

static void testCompileTableVr() {
  for (int i = 0; i < kGoldenCount; ++i) {
    const VrRow& r = kVrRows[i];
    Profile p;
    CHECK(buildGolden(i, &p));
    CHECK(strcmp(goldenName(i), r.name) == 0);
    CompileOptions o;
    o.vr_ckp = r.vrCkp;
    o.vr_cam = r.vrCam;
    EvList ev;
    CompileInfo info = {0, 0};
    const Status s = compVr(p, o, &ev, &info);
    char b[200];
    snprintf(b, sizeof b, "%s: VR status (got %s)", r.name, statusName(s));
    ++checks(); if (s != r.status) fail(__FILE__, __LINE__, b);
    snprintf(b, sizeof b, "%s: VR work bound (got %zu)", r.name, compileWorkBound(p, o));
    ++checks(); if (compileWorkBound(p, o) != r.bound) fail(__FILE__, __LINE__, b);
    if (r.status != Status::Ok) {
      CHECK_EQ(info.count, 0);
      CHECK_EQ(info.cycle_deg, 0);
      continue;
    }
    snprintf(b, sizeof b, "%s: VR count (got %zu)", r.name, ev.size());
    ++checks(); if (ev.size() != r.count) fail(__FILE__, __LINE__, b);
    snprintf(b, sizeof b, "%s: VR CRC (got %08x)", r.name, unsigned(eventsCrc(ev)));
    ++checks(); if (eventsCrc(ev) != hex32(r.crc)) fail(__FILE__, __LINE__, b);
    CHECK(ev.size() <= r.bound);
  }
}

// ---- profile level: V1-V7 on compileProfile, chain equals Hall-only plus addVrLines (V5) -------

// The two VR steps section 6.6 names for a profile and its options.
static size_t stepsFor(const Profile& p, const CompileOptions& o, VrSpec steps[2]) {
  size_t n = 0;
  if (o.vr_ckp && p.ch[0].enabled)
    steps[n++] = VrSpec{line::kHallCkp, p.ch[0].invert, VrPair::Ckp, p.ch[0].sensor.polarity};
  if (o.vr_cam != 0 && p.ch[o.vr_cam].enabled)
    steps[n++] = VrSpec{uint8_t(1u << o.vr_cam), p.ch[o.vr_cam].invert, VrPair::Cmp,
                        p.ch[o.vr_cam].sensor.polarity};
  return n;
}

static void checkProfileVr(const Profile& p, const CompileOptions& o, const char* label) {
  char b[200];
  EvList hall;
  CompileInfo hi = {0, 0};
  if (compHall(p, &hall, &hi) != Status::Ok) { ++checks(); fail(__FILE__, __LINE__, "Hall compile failed"); return; }
  VrSpec steps[2];
  const size_t ns = stepsFor(p, o, steps);
  EvList cur = hall;
  Status want = Status::Ok;
  for (size_t i = 0; i < ns && want == Status::Ok; ++i) {
    EvList next;
    snprintf(b, sizeof b, "%s step %zu", label, i);
    want = runVr(cur, steps[i], b, &next);
    cur = next;
  }
  EvList got;
  CompileInfo info = {0, 0};
  const Status s = compVr(p, o, &got, &info);
  snprintf(b, sizeof b, "%s: V5 compileProfile status (got %s want %s)", label, statusName(s), statusName(want));
  ++checks(); if (s != want) fail(__FILE__, __LINE__, b);
  if (want == Status::Ok && s == Status::Ok) {
    snprintf(b, sizeof b, "%s: V5 compileProfile equals Hall-only compile plus addVrLines", label);
    ++checks(); if (!sameEvents(got, cur)) fail(__FILE__, __LINE__, b);
    snprintf(b, sizeof b, "%s: cycle_deg", label);
    ++checks(); if (info.cycle_deg != hi.cycle_deg || info.count != got.size()) fail(__FILE__, __LINE__, b);
  } else if (want != Status::Ok) {
    ++checks(); if (info.count != 0 || info.cycle_deg != 0) fail(__FILE__, __LINE__, "info not {0,0} after failure");
  }
}

static void testGoldenVr() {
  for (int i = 0; i < kGoldenCount; ++i) {
    Profile p;
    CHECK(buildGolden(i, &p));
    const VrRow& r = kVrRows[i];
    CompileOptions o;
    o.vr_ckp = r.vrCkp;
    o.vr_cam = r.vrCam;
    checkProfileVr(p, o, goldenName(i));
    // The other cam selections and CKP off, on the same profile.
    CompileOptions o2;
    o2.vr_cam = r.vrCam == 0 ? 1 : 0;
    checkProfileVr(p, o2, goldenName(i));
  }
}

static void testRandomVr() {
  Xorshift32 r(0x5EC0DE);
  int ok = 0, narrow = 0;
  for (int iter = 0; iter < 200; ++iter) {
    Profile p;
    randomProfile(r, &p);
    CompileOptions o;
    o.vr_ckp = r.below(4) != 0;
    o.vr_cam = uint8_t(r.below(3));
    char label[48];
    snprintf(label, sizeof label, "random %d", iter);
    checkProfileVr(p, o, label);
    EvList ev;
    CompileInfo info;
    const Status s = compVr(p, o, &ev, &info);
    if (s == Status::Ok) ++ok; else if (s == Status::VrToothTooNarrow) ++narrow;
  }
  CHECK(ok > 100);        // the generator reaches both outcomes
  CHECK(narrow > 0);
}

// ---- teeth across the cycle wrap and teeth one unit apart, every position ----------------------

static Profile toothProfile(uint32_t r, uint32_t w) {
  Profile p = mkp();
  const uint32_t f = (r + w) & 0xFFFFu;
  const uint16_t lo = uint16_t(std::min(r, f)), hi = uint16_t(std::max(r, f));
  win(&p, 0, {lo, hi}, r + w >= 65536u);
  return p;
}

static void testWrapSweep() {
  CompileOptions ck;
  ck.vr_ckp = true;
  for (uint32_t w = 2; w <= 9; ++w) {
    for (uint32_t k = 0; k < w + 4; ++k) {          // crossing positions around the wrap
      const uint32_t r = (65536u + 2u - w - 3u + k) & 0xFFFFu;
      Profile p = toothProfile(r, w);
      char label[64];
      snprintf(label, sizeof label, "wrap tooth r=%u w=%u", unsigned(r), unsigned(w));
      checkProfileVr(p, ck, label);
      // Direct expectation: the pulse is [r, r + hw) Pos then [r + hw, r + 2hw) Neg.
      EvList ev;
      CompileInfo info;
      if (compVr(p, ck, &ev, &info) == Status::Ok) {
        const uint32_t hw = w / 2;
        bool good = true;
        for (uint32_t a = 0; a < w; ++a) {
          const uint8_t s = stateAt(ev.data(), ev.size(), Bam((r + a) & 0xFFFFu));
          const uint8_t want = a < hw ? 0x09 : (a < 2 * hw ? 0x11 : 0x01);
          if (s != want) good = false;
        }
        CHECK(good);
        CHECK_EQ(stateAt(ev.data(), ev.size(), Bam((r + w) & 0xFFFFu)), 0);
        CHECK_EQ(stateAt(ev.data(), ev.size(), Bam((r + 65535u) & 0xFFFFu)), 0);
      }
    }
  }
  // A one-unit tooth anywhere near the wrap is refused.
  for (uint32_t k = 0; k < 6; ++k) {
    Profile p = toothProfile((65536u - 3u + k) & 0xFFFFu, 1);
    EvList ev;
    CompileInfo info;
    CHECK(compVr(p, ck, &ev, &info) == Status::VrToothTooNarrow);
  }
  // Teeth one unit apart (a single LOW unit between two teeth), at several places.
  static const uint16_t kAt[4] = {0, 1000, 32767, 65000};
  for (int i = 0; i < 4; ++i) {
    const uint32_t a = kAt[i];
    Profile p = mkp();
    // teeth [a, a+10) and [a+11, a+30)
    win(&p, 0, {uint16_t(a), uint16_t(a + 10), uint16_t(a + 11), uint16_t(a + 30)});
    // keep the edge list sorted when a is 0 (it is) and below the wrap
    char label[64];
    snprintf(label, sizeof label, "teeth one unit apart at %u", unsigned(a));
    checkProfileVr(p, ck, label);
  }
}

// ---- errors of addVrLines and the tooth-reference rule ------------------------------------------

static void testErrors() {
  EdgeEvent buf[16];
  const EdgeEvent good[2] = {{0, 0x01, 0}, {32768, 0x00, 0}};
  VrSpec spec = {line::kHallCkp, false, VrPair::Ckp, VrPolarity::Normal};
  size_t count = 9;

  // src_line must be exactly one of 1, 2, 4.
  static const uint8_t kBadSrc[] = {0x00, 0x03, 0x05, 0x06, 0x07, 0x08, 0x10, 0x80};
  for (size_t i = 0; i < sizeof kBadSrc; ++i) {
    memcpy(buf, good, sizeof good);
    VrSpec s = spec;
    s.src_line = kBadSrc[i];
    count = 9;
    CHECK(addVrLines(buf, 2, 16, s, &count) == Status::BadArgument);
  }
  // Null pointers.
  count = 9;
  CHECK(addVrLines(nullptr, 2, 16, spec, &count) == Status::BadArgument);
  memcpy(buf, good, sizeof good);
  CHECK(addVrLines(buf, 2, 16, spec, nullptr) == Status::BadArgument);
  // Invalid list: not normal form (EV4 equal neighbours), empty, or an EV6 violation.
  const EdgeEvent flat[2] = {{0, 0x01, 0}, {100, 0x01, 0}};
  memcpy(buf, flat, sizeof flat);
  CHECK(addVrLines(buf, 2, 16, spec, &count) == Status::BadEvents);
  CHECK(addVrLines(buf, 0, 16, spec, &count) == Status::BadEvents);
  const EdgeEvent both[2] = {{0, 0x19, 0}, {100, 0x00, 0}};
  memcpy(buf, both, sizeof both);
  CHECK(addVrLines(buf, 2, 16, spec, &count) == Status::BadEvents);
  // The pair's bits already set anywhere, for the CKP pair and for the CMP pair separately.
  const EdgeEvent pre[3] = {{0, 0x09, 0}, {100, 0x01, 0}, {200, 0x00, 0}};
  memcpy(buf, pre, sizeof pre);
  CHECK(addVrLines(buf, 3, 16, spec, &count) == Status::BadEvents);
  const EdgeEvent preCmp[2] = {{0, 0x21, 0}, {32768, 0x00, 0}};
  memcpy(buf, preCmp, sizeof preCmp);
  VrSpec cmp = spec;
  cmp.pair = VrPair::Cmp;
  CHECK(addVrLines(buf, 2, 16, cmp, &count) == Status::BadEvents);
  memcpy(buf, preCmp, sizeof preCmp);
  count = 0;
  CHECK(addVrLines(buf, 2, 16, spec, &count) == Status::Ok);         // CMP bits do not block the CKP pair
  CHECK(count > 2);
  // A one-unit tooth.
  const EdgeEvent thin[2] = {{100, 0x01, 0}, {101, 0x00, 0}};
  memcpy(buf, thin, sizeof thin);
  CHECK(addVrLines(buf, 2, 16, spec, &count) == Status::VrToothTooNarrow);
  // Capacity: too small for the input itself, and too small for the result.
  memcpy(buf, good, sizeof good);
  CHECK(addVrLines(buf, 2, 1, spec, &count) == Status::TooManyEvents);
  memcpy(buf, good, sizeof good);
  CHECK(addVrLines(buf, 2, 2, spec, &count) == Status::TooManyEvents);
  memcpy(buf, good, sizeof good);
  CHECK(addVrLines(buf, 2, 3, spec, &count) == Status::TooManyEvents);
  memcpy(buf, good, sizeof good);
  count = 0;
  CHECK(addVrLines(buf, 2, 2 + 4, spec, &count) == Status::Ok);      // n + 4 x teeth
  CHECK_EQ(count, 3);
  // A constant source (LOW and HIGH) leaves the list unchanged.
  const EdgeEvent flatLow[1] = {{0, 0x02, 0}};
  memcpy(buf, flatLow, sizeof flatLow);
  count = 0;
  CHECK(addVrLines(buf, 1, 1, spec, &count) == Status::Ok);
  CHECK_EQ(count, 1);
  CHECK_EQ(buf[0].state, 0x02);
  const EdgeEvent flatHigh[1] = {{0, 0x01, 0}};
  memcpy(buf, flatHigh, sizeof flatHigh);
  count = 0;
  CHECK(addVrLines(buf, 1, 1, spec, &count) == Status::Ok);
  CHECK_EQ(count, 1);
  CHECK_EQ(buf[0].state, 0x01);

  // compileProfile: any tooth reference other than the centre is BadSensor, with or without VR.
  for (int ref = 1; ref <= 3; ++ref) {
    Profile p = mkp();
    sym(&p, 0, 1, 1, 2);
    p.ch[0].sensor.ref = ToothRef(ref);
    CompileOptions o;
    o.vr_ckp = true;
    EdgeEvent out[16];
    CompileInfo info = {5, 5};
    CHECK(compileProfile(p, o, out, 16, &info) == Status::BadSensor);
    CHECK_EQ(info.count, 0);
  }
  // A selected but disabled channel adds nothing (and is not an error).
  {
    Profile p = mkp();
    sym(&p, 0, 1, 1, 2);
    CompileOptions o;
    o.vr_cam = 2;
    EvList ev;
    CompileInfo info;
    CHECK(compVr(p, o, &ev, &info) == Status::Ok);
    CHECK_EQ(info.cycle_deg, 360);
    CHECK(fmt(ev) == "0:01 32768:00");
    CompileOptions o2;
    o2.vr_ckp = true;
    Profile q = mkp();
    win(&q, 1, {0, 32768});
    CHECK(compVr(q, o2, &ev, &info) == Status::Ok);                  // CKP disabled
    CHECK(fmt(ev) == "0:02 32768:00");
  }
  // vr_cam out of range stays BadArgument; capacity short of the VR result fails cleanly.
  {
    Profile p = mkp();
    sym(&p, 0, 4, 1, 2);
    CompileOptions o;
    o.vr_ckp = true;
    EvList ev;
    CompileInfo info;
    CHECK(compVr(p, o, &ev, &info) == Status::Ok);
    const size_t need = ev.size();
    EdgeEvent big[64];
    info = CompileInfo{5, 5};
    CHECK(compileProfile(p, o, big, need - 1, &info) == Status::TooManyEvents);
    CHECK_EQ(info.count, 0);
    CHECK_EQ(info.cycle_deg, 0);
    o.vr_cam = 3;
    CHECK(compileProfile(p, o, big, 64, &info) == Status::BadArgument);
  }
}

// ---- the 64 built-in tables ---------------------------------------------------------------------

struct Table {
  std::string name;
  uint32_t slots = 0;
  uint32_t mask = 0;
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
    long long li, sc, cm;
    std::string nk, hex;
    if (!lineInt(line, "legacy_index", &li)) continue;
    if (!lineString(line, "name_key", &nk) || !lineInt(line, "slot_count", &sc) ||
        !lineInt(line, "channel_mask", &cm) || !lineString(line, "table_hex", &hex))
      return false;
    Table t;
    t.name = nk;
    t.slots = uint32_t(sc);
    t.mask = uint32_t(cm);
    if (!hexToBytes(hex, &t.bytes)) return false;
    out->push_back(t);
  }
  return true;
}

static void testBuiltins(const std::vector<Table>& tabs) {
  size_t biggest = 0;
  std::string biggestName;
  int applied = 0;
  for (size_t i = 0; i < tabs.size(); ++i) {
    const Table& t = tabs[i];
    EvList ev(t.bytes.size() + 1);
    size_t n = 0;
    if (tableToEvents(t.bytes.data(), t.slots, ev.data(), ev.size(), &n) != Status::Ok) {
      ++checks(); fail(__FILE__, __LINE__, ("tableToEvents failed: " + t.name).c_str()); continue;
    }
    ev.resize(n);
    EvList cur = ev;
    // CKP always present in the built-ins' mask bit 0; CMP1 where mask bit 1 is set.
    if (t.mask & 1u) {
      EvList next;
      const std::string lbl = t.name + " CKP";
      CHECK(runVr(cur, VrSpec{line::kHallCkp, false, VrPair::Ckp, VrPolarity::Normal}, lbl.c_str(), &next) == Status::Ok);
      if (!next.empty()) { cur = next; ++applied; }
    }
    if (t.mask & 2u) {
      EvList next;
      const std::string lbl = t.name + " CMP1";
      CHECK(runVr(cur, VrSpec{line::kHallCmp1, false, VrPair::Cmp, VrPolarity::Normal}, lbl.c_str(), &next) == Status::Ok);
      if (!next.empty()) { cur = next; ++applied; }
    }
    if (cur.size() > biggest) { biggest = cur.size(); biggestName = t.name; }
  }
  char b[160];
  snprintf(b, sizeof b, "largest VR list over the built-ins: %zu (%s)", biggest, biggestName.c_str());
  printf("built-ins: %zu tables, %d VR applications, %s\n", tabs.size(), applied, b);
  CHECK_EQ(tabs.size(), 64);
  CHECK_EQ(biggest, 1434);
  CHECK(biggestName == "three_sixty_nissan_cas");
}

int main(int argc, char** argv) {
  const char* tablesPath = kDefaultTables;
  for (int i = 1; i + 1 < argc; ++i)
    if (strcmp(argv[i], "--tables") == 0) tablesPath = argv[i + 1];

  testSmallVectors();
  testCompileTableVr();
  testErrors();
  testWrapSweep();
  testGoldenVr();
  testRandomVr();

  std::vector<Table> tabs;
  if (!loadTables(tablesPath, &tabs)) {
    ++checks();
    fail(__FILE__, __LINE__, "cannot read table fixture");
  } else {
    testBuiltins(tabs);
  }
  return finish("test_sig_vr");
}

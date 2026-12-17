// test_sig_edit_ops.cpp - the editing operations and the view functions (plan 18, G2b).
// Every `ops` and `views` row of the fixture; the strong guarantee (I4) and the valid working
// profile (I5) over generated operations, pool-full profiles among them; PaintLevel and
// domainEdges against a brute-force level array; the conversion to windows on every parametric
// golden channel; the editor minimum after every accepted paint.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "sig_codec/Crc32.h"
#include "sig_compile/Compile.h"
#include "sig_edit/Ops.h"
#include "sig_edit/View.h"
#include "sig_edit_fixture.h"

using namespace sig;
using namespace sig::edit;
using namespace sigtest;

static int g_fixtures = 0, g_views = 0, g_conversions = 0, g_random = 0, g_refused = 0, g_unchanged = 0;

static Guarded g;   // static: keeps the two profiles off the stack

static void testOpsRows(const std::vector<std::string>& lines) {
  for (const std::string& l : lines) {
    std::string sec, name, in, out, text_hex, sname;
    if (!lineString(l, "section", &sec) || sec != "ops") continue;
    long long code, ch, index, a, b, c, status;
    lineString(l, "name", &name); lineString(l, "in", &in); lineString(l, "out", &out);
    lineString(l, "text_hex", &text_hex); lineString(l, "status_name", &sname);
    if (!lineInt(l, "code", &code) || !lineInt(l, "ch", &ch) || !lineInt(l, "index", &index) ||
        !lineInt(l, "a", &a) || !lineInt(l, "b", &b) || !lineInt(l, "c", &c) ||
        !lineInt(l, "status", &status)) { CHECK(!"ops row parse"); continue; }
    std::vector<uint8_t> text;
    CHECK(hexToBytes(text_hex, &text));
    g.arm();
    if (!profileFromHex(in, &g.p)) { printf("row %s: bad in\n", name.c_str()); CHECK(!"decode in"); continue; }
    memset(&g.scratch, 0x5A, sizeof g.scratch);
    Op o = {OpCode(code), uint8_t(ch), uint16_t(index), uint32_t(a), uint32_t(b), uint32_t(c),
            text.empty() ? nullptr : reinterpret_cast<const char*>(text.data()), uint16_t(text.size())};
    const Status st = apply(g.p, o, g.scratch);
    ++g_fixtures;
    if (int(st) != status) printf("row %s: status %s, want %s\n", name.c_str(), statusName(st), sname.c_str());
    CHECK_EQ(int(st), status);
    CHECK(sname == statusName(st));
    const std::string got = hexOfProfile(g.p);
    if (got != out) printf("row %s: record differs\n  got  %s\n  want %s\n", name.c_str(), got.c_str(), out.c_str());
    CHECK(got == out);
    CHECK(g.intact());
  }
}

static void testViewsRows(const std::vector<std::string>& lines) {
  static std::vector<EdgeEvent> work(163840);
  static std::vector<uint16_t> edges(32768);
  for (const std::string& l : lines) {
    std::string sec, name, fn, in, crc;
    if (!lineString(l, "section", &sec) || sec != "views") continue;
    long long ch, a, b, result, count, initial;
    lineString(l, "name", &name); lineString(l, "fn", &fn); lineString(l, "in", &in);
    lineString(l, "crc", &crc);
    if (!lineInt(l, "ch", &ch) || !lineInt(l, "a", &a) || !lineInt(l, "b", &b) ||
        !lineInt(l, "result", &result) || !lineInt(l, "count", &count) ||
        !lineInt(l, "initial", &initial)) { CHECK(!"views row parse"); continue; }
    Profile p;
    if (!in.empty() && !profileFromHex(in, &p)) { CHECK(!"views decode"); continue; }
    ++g_views;
    long long got = -12345;
    const uint8_t uch = uint8_t(ch);
    if (fn == "domainDegrees") got = domainDegrees(uch);
    else if (fn == "snapUnits") got = snapUnits(uch, uint32_t(a), Snap(b));
    else if (fn == "unitsFromMilliDeg") got = unitsFromMilliDeg(uch, uint32_t(a));
    else if (fn == "milliDegFromUnits") got = milliDegFromUnits(uch, uint32_t(a));
    else if (fn == "hitEdge") got = hitEdge(p, uch, uint32_t(a), uint32_t(b));
    else if (fn == "windowsTooFine") got = windowsTooFine(p, uch) ? 1 : 0;
    else if (fn == "vrCheck") got = int(vrCheck(p, work.data(), work.size()));
    else if (fn == "domainEdges") {
      size_t n = 99;
      bool init = true;
      const Status st = domainEdges(p, uch, edges.data(), edges.size(), &n, &init);
      got = int(st);
      if (st == Status::Ok) {
        CHECK_EQ(int(n), count);
        CHECK_EQ(init ? 1 : 0, initial);
        uint8_t* bytes = new uint8_t[2 * n + 1];
        for (size_t i = 0; i < n; ++i) { bytes[2 * i] = uint8_t(edges[i]); bytes[2 * i + 1] = uint8_t(edges[i] >> 8); }
        char hex[16];
        snprintf(hex, sizeof hex, "%08x", crc32(bytes, 2 * n));
        delete[] bytes;
        if (crc != hex) printf("view %s: crc %s want %s\n", name.c_str(), hex, crc.c_str());
        CHECK(crc == hex);
      }
    } else { printf("unknown view fn %s\n", fn.c_str()); CHECK(!"view fn"); }
    if (got != result) printf("view %s: got %lld want %lld\n", name.c_str(), got, result);
    CHECK_EQ(got, result);
  }
}

// domainEdges: cap handling and the brute-force oracle.
static void testDomainEdges() {
  Xorshift32 r(0xD0A1u);
  std::vector<uint16_t> e(32768), want;
  Level lv;
  for (int it = 0; it < 150; ++it) {
    Profile p;
    randomStart(r, &p);
    for (uint8_t ch = 0; ch < 3; ++ch) {
      size_t n = 0;
      bool init = false;
      if (!p.ch[ch].enabled) {
        CHECK(domainEdges(p, ch, e.data(), e.size(), &n, &init) == Status::BadArgument);
        continue;
      }
      bool winit;
      bruteLevel(p, ch, &lv);
      bruteEdges(lv, &want, &winit);
      CHECK(domainEdges(p, ch, e.data(), e.size(), &n, &init) == Status::Ok);
      CHECK_EQ(n, want.size());
      CHECK_EQ(init, winit);
      CHECK(memcmp(e.data(), want.data(), want.size() * 2) == 0);
      // a short buffer: TooManyEvents, the true count, nothing written past the cap
      if (!want.empty()) {
        uint16_t small[4] = {0xBEEF, 0xBEEF, 0xBEEF, 0xBEEF};
        size_t cap = want.size() > 1 ? 1 : 0;
        CHECK(domainEdges(p, ch, small, cap, &n, &init) == Status::TooManyEvents);
        CHECK_EQ(n, want.size());
        for (size_t k = cap; k < 4; ++k) CHECK_EQ(small[k], 0xBEEF);
      }
    }
  }
  Profile p;
  defaultProfile(&p);
  size_t n;
  bool init;
  CHECK(domainEdges(p, 0, nullptr, 4, &n, &init) == Status::BadArgument);   // null buffer, cap > 0
  CHECK(domainEdges(p, 0, nullptr, 0, &n, &init) == Status::TooManyEvents);  // count only
  CHECK_EQ(n, 120);
  CHECK(domainEdges(p, 0, e.data(), 4, nullptr, &init) == Status::BadArgument);
  CHECK(domainEdges(p, 0, e.data(), 4, &n, nullptr) == Status::BadArgument);
  CHECK(domainEdges(p, 3, e.data(), 4, &n, &init) == Status::BadArgument);
}

// ---- the conversion claim ----------------------------------------------------------------------

static bool cyclicClose(const std::vector<EdgeEvent>& x, const std::vector<EdgeEvent>& y) {
  const size_t n = x.size();
  if (n != y.size()) return false;
  const size_t shifts[3] = {0, 1, n ? n - 1 : 0};
  for (size_t sh : shifts) {
    bool ok = true;
    for (size_t k = 0; k < n && ok; ++k) {
      const EdgeEvent& a = x[k];
      const EdgeEvent& b = y[(k + sh) % n];
      const uint32_t d = uint32_t(a.angle - b.angle) & 0xFFFFu, d2 = uint32_t(b.angle - a.angle) & 0xFFFFu;
      ok = a.state == b.state && (d < d2 ? d : d2) <= 1;
    }
    if (ok) return true;
  }
  return false;
}

static void compileAll(const Profile& p, std::vector<EdgeEvent>* ev, uint16_t* cycle) {
  std::vector<EdgeEvent> buf(compileWorkBound(p, CompileOptions()) + 8);
  CompileInfo info;
  CHECK(compileProfile(p, CompileOptions(), buf.data(), buf.size(), &info) == Status::Ok);
  ev->assign(buf.begin(), buf.begin() + info.count);
  *cycle = info.cycle_deg;
}

static void testConversions() {
  static Profile q, scratch;
  Level l1, l2;
  for (int gi = 0; gi < kGoldenCount; ++gi) {
    Profile p;
    CHECK(buildGolden(gi, &p));
    for (uint8_t ch = 0; ch < 3; ++ch) {
      if (!p.ch[ch].enabled || p.ch[ch].mode == Mode::Windows) continue;
      q = p;
      const Status st = apply(q, Op{OpCode::SetMode, ch, 0, 2, 0, 0, nullptr, 0}, scratch);
      if (st == Status::PoolOverflow) { CHECK(profilesEqual(p, q)); continue; }
      CHECK(st == Status::Ok);
      CHECK(q.ch[ch].mode == Mode::Windows);
      CHECK(validateProfile(q) == Status::Ok);
      bruteLevel(p, ch, &l1);
      bruteLevel(q, ch, &l2);
      CHECK(l1 == l2);
      std::vector<EdgeEvent> e1, e2;
      uint16_t c1 = 0, c2 = 0;
      compileAll(p, &e1, &c1);
      compileAll(q, &e2, &c2);
      CHECK_EQ(c1, c2);
      if (ch == 0 && c1 == 720) {
        CHECK(cyclicClose(e1, e2));
      } else {
        bool same = e1.size() == e2.size();
        for (size_t k = 0; same && k < e1.size(); ++k)
          same = e1[k].angle == e2[k].angle && e1[k].state == e2[k].state;
        CHECK(same);
      }
      ++g_conversions;
    }
  }
}

// ---- generated operations: I4, I5, brute-force paint, editor minimum -------------------------

static void testRandom() {
  Xorshift32 r(0xE17Cu);
  static std::vector<EdgeEvent> work(163840);
  Level lv;
  std::vector<uint16_t> want;
  int paints = 0;
  for (int i = 0; i < 20000; ++i) {
    g.arm();
    randomStart(r, &g.p);
    Profile before = g.p;
    OpText txt;
    const Op o = randomOp(r, g.p, &txt);
    const bool paint = o.code == OpCode::PaintLevel && o.ch < 3 && g.p.ch[o.ch].enabled &&
                       g.p.ch[o.ch].mode == Mode::Windows;
    const bool vr_before = paint && vrCheck(before, work.data(), work.size()) == Status::Ok;
    if (paint && o.a < o.b && o.b <= 65536 && o.c <= 1 && (paints++ % 6) == 0) bruteLevel(before, o.ch, &lv);
    else lv.clear();
    memset(&g.scratch, 0x5A, sizeof g.scratch);
    const Status st = apply(g.p, o, g.scratch);
    ++g_random;
    CHECK(g.intact());
    if (st != Status::Ok) {
      ++g_refused;
      if (profilesEqual(before, g.p)) ++g_unchanged;
      CHECK(profilesEqual(before, g.p));
    }
    CHECK(validateProfile(g.p) == Status::Ok);     // I5 (Ok or not)
    if (st == Status::Ok && paint) {
      CHECK(!windowsTooFine(g.p, o.ch));
      if (vr_before) CHECK(vrCheck(g.p, work.data(), work.size()) == Status::Ok);
      if (!lv.empty()) {                            // brute-force PaintLevel
        for (uint32_t u = o.a; u < o.b; ++u) lv[u] = uint8_t(o.c);
        bool init;
        bruteEdges(lv, &want, &init);
        CHECK_EQ(g.p.ch[o.ch].word_count, want.size());
        CHECK(init == g.p.ch[o.ch].initial_high);
        CHECK(memcmp(channelWords(g.p, o.ch), want.data(), want.size() * 2) == 0);
      }
    }
    if (st == Status::PoolOverflow) CHECK(poolUsed(before) <= kMaxPoolWords);
  }
}

// Deterministic checks of the rules that the random run cannot reach on purpose.
static void testRules() {
  static Profile p, s;
  defaultProfile(&p);
  CHECK(validateProfile(p) == Status::Ok);
  CHECK(strcmp(p.key, "untitled") == 0);
  CHECK(apply(p, Op{OpCode::SetPhase, 0, 0, 5, 0, 0, nullptr, 0}, p) == Status::BadArgument);   // rule 1
  Profile bad = p;
  bad.ch[0].teeth = 0;
  CHECK(apply(bad, Op{OpCode::SetPhase, 0, 0, 5, 0, 0, nullptr, 0}, s) == Status::BadTeeth);
  CHECK(apply(p, Op{OpCode(6), 0, 0, 0, 0, 0, nullptr, 0}, s) == Status::BadArgument);
  CHECK(apply(p, Op{OpCode::SetPhase, 0, 0, 65536, 0, 0, nullptr, 0}, s) == Status::BadArgument);
  CHECK(apply(p, Op{OpCode::SetPhase, 1, 0, 5, 0, 0, nullptr, 0}, s) == Status::BadArgument);   // disabled
  CHECK(apply(p, Op{OpCode::SetEnabled, 1, 0, 1, 0, 0, nullptr, 0}, s) == Status::Ok);
  CHECK(p.ch[1].enabled && p.ch[1].teeth == 1 && p.ch[1].duty_num == 1 && p.ch[1].duty_den == 2);
  CHECK(apply(p, Op{OpCode::SetEnabled, 1, 0, 1, 0, 0, nullptr, 0}, s) == Status::Ok);          // no-op
  CHECK(apply(p, Op{OpCode::SetEnabled, 1, 0, 2, 0, 0, nullptr, 0}, s) == Status::BadArgument);
  CHECK(apply(p, Op{OpCode::SetEnabled, 0, 0, 0, 0, 0, nullptr, 0}, s) == Status::Ok);
  CHECK(apply(p, Op{OpCode::SetEnabled, 1, 0, 0, 0, 0, nullptr, 0}, s) == Status::NoChannel);   // last
  CHECK(p.ch[1].enabled && !p.ch[0].enabled);
  // missing -> symmetric refuses a non-t run, accepts an all-t table
  defaultProfile(&p);
  CHECK(apply(p, Op{OpCode::SetMode, 0, 0, 1, 0, 0, nullptr, 0}, s) == Status::Ok);
  CHECK(apply(p, Op{OpCode::RunInsert, 0, 1, 1, 2, 0, nullptr, 0}, s) == Status::Ok);
  CHECK_EQ(p.ch[0].teeth, 62);
  CHECK(apply(p, Op{OpCode::SetMode, 0, 0, 0, 0, 0, nullptr, 0}, s) == Status::BadMode);
  CHECK(apply(p, Op{OpCode::RunDelete, 0, 1, 0, 0, 0, nullptr, 0}, s) == Status::Ok);
  CHECK(apply(p, Op{OpCode::SetMode, 0, 0, 0, 0, 0, nullptr, 0}, s) == Status::Ok);
  CHECK(p.ch[0].mode == Mode::Symmetric && p.ch[0].word_count == 0 && p.ch[0].teeth == 60);
  // the editor minimum: a loaded finer profile stays loaded and a paint on it is refused
  defaultProfile(&p);
  CHECK(apply(p, Op{OpCode::SetMode, 0, 0, 2, 0, 0, nullptr, 0}, s) == Status::Ok);
  CHECK(apply(p, Op{OpCode::PaintLevel, 0, 0, 1001, 1002, 1, nullptr, 0}, s) == Status::TooFine);
  CHECK(apply(p, Op{OpCode::PaintLevel, 0, 0, 1000, 1004, 1, nullptr, 0}, s) == Status::Ok);
  CHECK(apply(p, Op{OpCode::PaintLevel, 0, 0, 0, 65536, 1, nullptr, 0}, s) == Status::Ok);
  CHECK_EQ(p.ch[0].word_count, 0);
  CHECK(p.ch[0].initial_high);
  CHECK(apply(p, Op{OpCode::PaintLevel, 0, 0, 5, 5, 1, nullptr, 0}, s) == Status::BadArgument);
  CHECK(apply(p, Op{OpCode::PaintLevel, 0, 0, 0, 65537, 1, nullptr, 0}, s) == Status::BadArgument);
  CHECK(apply(p, Op{OpCode::SetKey, 9, 99, 99, 99, 99, "name_1", 6}, s) == Status::Ok);        // ch ignored
  CHECK(strcmp(p.key, "name_1") == 0);
  CHECK(apply(p, Op{OpCode::SetKey, 0, 0, 0, 0, 0, nullptr, 3}, s) == Status::BadArgument);
  CHECK(apply(p, Op{OpCode::SetName, 0, 0, 0, 0, 0, nullptr, 0}, s) == Status::Ok);
  // views at the edges of their ranges
  CHECK_EQ(domainDegrees(3), 0);
  CHECK_EQ(snapUnits(0, 4000000000u, Snap::Deg1), 65536);
  CHECK_EQ(snapUnits(0, 100, Snap::Free), 100);
  CHECK_EQ(unitsFromMilliDeg(3, 5), 0);
  CHECK_EQ(unitsFromMilliDeg(0, 0xFFFFFFFFu), 65536);
  CHECK_EQ(milliDegFromUnits(1, 0xFFFFFFFFu), 720000);
  CHECK_EQ(hitEdge(p, 0, 5, 5), -1);
}

int main() {
  std::vector<std::string> lines;
  if (!readLines(kEditFixture, &lines)) { printf("missing %s\n", kEditFixture); return 2; }
  testOpsRows(lines);
  testViewsRows(lines);
  testDomainEdges();
  testConversions();
  testRules();
  testRandom();
  printf("test_sig_edit_ops: %d checks, %d failure(s)\n", sigtest::checks(), sigtest::failures());
  printf("edit_ops: fixtures=%d views=%d conversions=%d random_ops=%d refused=%d unchanged_on_refusal=%d failures=%d\n",
         g_fixtures, g_views, g_conversions, g_random, g_refused, g_unchanged, sigtest::failures());
  return sigtest::failures() == 0 ? 0 : 1;
}

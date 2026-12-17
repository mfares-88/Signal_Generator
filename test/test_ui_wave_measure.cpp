// test_ui_wave_measure.cpp - lib/ui_model/WaveMeasure.cpp (cycle 19 R3a, plan 19 §4.3, §8.1; plan 17.a §5).
// waveClamp is compared with the window formulas of the cycle-15 on_wave_tick, rewritten here from
// the frozen text (test/reference/frozen19/wave_tick.inc is the same formulas in full); waveDelta is
// compared with the engine slot period (lib/ckp_gen/SlotPeriod.h, the source test_slot_period uses).
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "PatternLibrary.h"
#include "SlotPeriod.h"
#include "WaveMeasure.h"
#include "sig_test_util.h"

using ui::WaveView;

// CHECK_EQ keeps a 200 B message buffer per use, which ASan turns into frames above the 512 B limit the
// manifest line enforces; this out-of-line form keeps the test frames small.
static void eqCheck(long long a, long long b, int line, const char* text) {
  ++sigtest::checks();
  if (a == b) return;
  char buf[200];
  snprintf(buf, sizeof buf, "%s (got %lld, want %lld) line %d", text, a, b, line);
  sigtest::fail(__FILE__, line, buf);
}
#define EQ(a, b) eqCheck((long long)(a), (long long)(b), __LINE__, #a " == " #b)

static uint32_t g_rng = 0x2545F491u;
static uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

// ---- oracle: the window rules of on_wave_tick, as the cycle-15 text computes them ----
struct Oracle { int64_t visible, left; };
static Oracle oracle(uint16_t slot_count, int32_t zoom_in, int64_t left_in) {
  int slot = (int)slot_count;
  if (slot > 4096) slot = 4096;
  int zoom = zoom_in >= 256 ? zoom_in : 256;
  if (zoom > 256 * 32) zoom = 256 * 32;
  const long long full = (long long)slot << 8;
  long long visible = (long long)slot * 256 * 256 / zoom;
  if (visible < 1) visible = 1;
  if (visible > full) visible = full;
  long long left = left_in;
  const long long max_left = full - visible;
  if (left < 0) left = 0;
  if (left > max_left) left = max_left;
  if (visible >= full) left = 0;
  return Oracle{visible, left};
}

static __attribute__((noinline)) void testClampEqualsFrozenFormulasForAllBuiltins() {
  const int32_t zooms[6] = {256, 384, 512, 1024, 4096, 8192};
  const size_t n = PatternLibrary::builtinCount();
  EQ(n, 64);
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    CHECK(p != nullptr);
    if (!p) continue;
    for (int z = 0; z < 6; ++z) {
      const Oracle o0 = oracle(p->slot_count, zooms[z], 0);
      const int64_t full = (int64_t)p->slot_count << 8;
      const int64_t pans[5] = {0, 1, o0.visible < full ? (full - o0.visible) / 2 : 77, full - o0.visible, full + 12345};
      for (int k = 0; k < 5; ++k) {
        WaveView v{p->slot_count, 464, zooms[z], pans[k]};
        ui::waveClamp(&v);
        const Oracle o = oracle(p->slot_count, zooms[z], pans[k]);
        EQ(v.left_x256, o.left);
        EQ(ui::waveVisibleX256(v), o.visible);
        EQ(v.zoom_x256, zooms[z]);
        EQ(v.slot_count, p->slot_count);
        EQ(v.width_px, 464);
      }
    }
  }
}

static __attribute__((noinline)) void testClampLimits() {
  WaveView v{100, 464, 100, -5000};          // zoom below 1.0x, pan left of the table
  ui::waveClamp(&v);
  EQ(v.zoom_x256, 256);
  EQ(v.left_x256, 0);
  v = WaveView{100, 464, 100000, 1000000};   // zoom beyond 32x, pan beyond the right end
  ui::waveClamp(&v);
  EQ(v.zoom_x256, 256 * 32);
  EQ(v.left_x256, ((int64_t)100 << 8) - ui::waveVisibleX256(v));
  v = WaveView{5000, 464, 256, 0};           // above the DSL cap of 4096 slots
  ui::waveClamp(&v);
  EQ(v.slot_count, 4096);
  EQ(ui::waveVisibleX256(v), (int64_t)4096 << 8);
  v = WaveView{0, 464, 256, 10};             // empty table: nothing to show
  ui::waveClamp(&v);
  EQ(v.left_x256, 0);
  EQ(ui::waveVisibleX256(v), 0);              // the frozen order (>= 1, then <= full) leaves 0
  EQ(ui::waveColOf(v, 0), -1);                // and no column divides by it
}

static __attribute__((noinline)) void testColumnAndPosition() {
  WaveView v{120, 464, 256, 0};
  ui::waveClamp(&v);
  EQ(ui::waveColOf(v, 0), 0);
  EQ(ui::waveColOf(v, -1), -1);
  EQ(ui::waveColOf(v, (int64_t)120 << 8), 464);       // right edge is outside
  EQ(ui::waveColOf(v, ((int64_t)120 << 8) - 1), 463);
  WaveView z{120, 464, 2048, 3000};                          // 8x, panned
  ui::waveClamp(&z);
  EQ(ui::waveColOf(z, z.left_x256 - 1), -1);
  EQ(ui::waveColOf(z, z.left_x256), 0);
  EQ(ui::waveColOf(z, z.left_x256 + ui::waveVisibleX256(z)), 464);
  EQ(ui::waveColOf(z, z.left_x256 + ui::waveVisibleX256(z) - 1), 463);
  // The play cursor of the cycle-15 tick: cx = ((pos - left) * w) / visible.
  for (int k = 0; k < 2000; ++k) {
    WaveView t{(uint16_t)(2 + rnd() % 4000), 464, (int32_t)(256 + rnd() % (256 * 31)), (int64_t)(rnd() % 1000000)};
    ui::waveClamp(&t);
    const int64_t vis = ui::waveVisibleX256(t);
    const int64_t pos = t.left_x256 + (int64_t)(rnd() % (uint32_t)vis);
    EQ(ui::waveColOf(t, pos), ((pos - t.left_x256) * t.width_px) / vis);
  }
}

// colOf(posOf(c)) == c while a column spans at least one 1/256 unit; below that two columns share a
// position and posOf gives the first position that falls in the column (colOf(posOf(c)) >= c).
static __attribute__((noinline)) void testRoundTrip() {
  static const uint16_t slots[4] = {2, 60, 720, 4096};
  static const int32_t zooms[4] = {256, 1000, 4096, 8192};
  for (int a = 0; a < 4; ++a)
    for (int b = 0; b < 4; ++b) {
      WaveView v{slots[a], 464, zooms[b], (int64_t)(rnd() % 200000)};
      ui::waveClamp(&v);
      const int64_t vis = ui::waveVisibleX256(v);
      int64_t prev = -1;
      for (int32_t c = 0; c < v.width_px; ++c) {
        const int64_t pos = ui::wavePosOf(v, c);
        CHECK(pos >= v.left_x256 && pos >= prev);
        CHECK(pos < v.left_x256 + vis || vis < v.width_px);
        prev = pos;
        if (vis >= v.width_px) EQ(ui::waveColOf(v, pos), c);
        else CHECK(ui::waveColOf(v, pos) >= c);
        if (pos > v.left_x256) CHECK(ui::waveColOf(v, pos - 1) <= c);   // no earlier position maps to c
      }
    }
  WaveView v{60, 464, 256, 0};
  ui::waveClamp(&v);
  EQ(ui::wavePosOf(v, 0), 0);
  EQ(ui::wavePosOf(v, 464), (int64_t)60 << 8);
}

// ---- snap ----
static __attribute__((noinline)) void testSnapExactBoundary() {
  static const uint8_t t[8] = {0, 0, 1, 1, 1, 0, 0, 0};   // rising at 2, falling at 5
  uint8_t lane = 7; bool rising = false;
  EQ(ui::waveSnap(t, 8, 0x01, 2 * 256 + 50, 100, &lane, &rising), 2 * 256);
  CHECK(lane == 0 && rising);
  EQ(ui::waveSnap(t, 8, 0x01, 5 * 256 - 10, 100, &lane, &rising), 5 * 256);
  CHECK(lane == 0 && !rising);
  EQ(ui::waveSnap(t, 8, 0x01, 5 * 256, 0, &lane, &rising), 5 * 256);   // radius 0, on the edge
  EQ(ui::waveSnap(t, 8, 0x01, 2 * 256 + 100, 100, &lane, &rising), 2 * 256);   // radius inclusive
  EQ(ui::waveSnap(t, 8, 0x01, 2 * 256 + 101, 100, &lane, &rising), 2 * 256 + 101);
  CHECK(lane == 0xFF);
}

static __attribute__((noinline)) void testSnapNoneInRange() {
  static const uint8_t t[8] = {0, 0, 1, 1, 1, 0, 0, 0};
  uint8_t lane = 0; bool rising = true;
  const int64_t pos = 3 * 256 + 128;
  EQ(ui::waveSnap(t, 8, 0x01, pos, 100, &lane, &rising), pos);
  CHECK(lane == 0xFF);
  lane = 0;
  EQ(ui::waveSnap(t, 8, 0x02, 2 * 256, 5000, &lane, &rising), 2 * 256);   // lane 1 not in the table
  CHECK(lane == 0xFF);
  lane = 0;
  EQ(ui::waveSnap(t, 8, 0x00, 2 * 256, 5000, &lane, &rising), 2 * 256);   // empty mask
  CHECK(lane == 0xFF);
  lane = 0;
  EQ(ui::waveSnap(t, 8, 0x01, 2 * 256 + 5, -1, &lane, &rising), 2 * 256 + 5);   // negative radius
  CHECK(lane == 0xFF);
  lane = 0;
  EQ(ui::waveSnap(t, 0, 0x01, 77, 5000, &lane, &rising), 77);              // empty table
  CHECK(lane == 0xFF);
  EQ(ui::waveSnap(t, 8, 0x01, 77, 100, nullptr, nullptr), 77);              // null outputs are allowed
}

static __attribute__((noinline)) void testSnapWrap() {
  static const uint8_t t[8] = {1, 1, 0, 0, 0, 0, 0, 0};   // slot 7 -> slot 0 is a rising change
  uint8_t lane = 7; bool rising = false;
  EQ(ui::waveSnap(t, 8, 0x01, -20, 100, &lane, &rising), 0);          // s == 0 is the wrap boundary
  CHECK(lane == 0 && rising);
  EQ(ui::waveSnap(t, 8, 0x01, 30, 100, &lane, &rising), 0);
  CHECK(lane == 0 && rising);
  EQ(ui::waveSnap(t, 8, 0x01, 8 * 256 + 30, 100, &lane, &rising), 8 * 256);   // same boundary at the table end
  CHECK(lane == 0 && rising);
  EQ(ui::waveSnap(t, 8, 0x01, 8 * 256 - 30, 100, &lane, &rising), 8 * 256);
  CHECK(lane == 0 && rising);
  EQ(ui::waveSnap(t, 8, 0x01, 2 * 256 - 50, 100, &lane, &rising), 2 * 256);   // falling edge at slot 2
  CHECK(lane == 0 && !rising);
  EQ(ui::waveSnap(t, 8, 0x01, 256 + 100, 100, &lane, &rising), 256 + 100);    // 156 from slot 2: out of range
  CHECK(lane == 0xFF);
}

static __attribute__((noinline)) void testSnapLaneAndTie() {
  // lane 0 changes at 2, lane 1 at 4, both at 6.
  static const uint8_t t[8] = {0, 0, 1, 1, 3, 3, 0, 0};
  uint8_t lane = 7; bool rising = false;
  EQ(ui::waveSnap(t, 8, 0x03, 4 * 256 - 10, 100, &lane, &rising), 4 * 256);
  CHECK(lane == 1 && rising);
  EQ(ui::waveSnap(t, 8, 0x01, 4 * 256 - 10, 1000, &lane, &rising), 2 * 256);
  CHECK(lane == 0 && rising);
  EQ(ui::waveSnap(t, 8, 0x03, 6 * 256, 0, &lane, &rising), 6 * 256);   // both lanes change: lowest lane
  CHECK(lane == 0 && !rising);
  // equal distance: the earlier boundary wins.
  EQ(ui::waveSnap(t, 8, 0x03, 3 * 256, 256, &lane, &rising), 2 * 256);
  CHECK(lane == 0 && rising);
}

// No closer change exists than the one returned; a returned position is a change boundary in range.
static __attribute__((noinline)) void testSnapPropertyOverBuiltins() {
  const size_t n = PatternLibrary::builtinCount();
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) continue;
    const int64_t full = (int64_t)p->slot_count << 8;
    for (int k = 0; k < 40; ++k) {
      const uint8_t mask = (uint8_t)(1 + rnd() % 7);
      const int64_t pos = (int64_t)(rnd() % (uint32_t)(full + 1));
      const int64_t radius = (int64_t)(rnd() % 4000);
      uint8_t lane = 0; bool rising = false;
      const int64_t r = ui::waveSnap(p->table, p->slot_count, mask, pos, radius, &lane, &rising);
      // brute force
      int64_t best = -1, bestd = INT64_MAX;
      for (int64_t s = 0; s <= p->slot_count; ++s) {
        const uint8_t cur = p->table[s % p->slot_count], prv = p->table[(s + p->slot_count - 1) % p->slot_count];
        if (!((cur ^ prv) & mask)) continue;
        const int64_t d = (s * 256 > pos) ? s * 256 - pos : pos - s * 256;
        if (d <= radius && d < bestd) { bestd = d; best = s * 256; }
      }
      if (best < 0) {
        EQ(r, pos);
        CHECK(lane == 0xFF);
      } else {
        EQ(r, best);
        CHECK(r % 256 == 0);
        const int64_t s = r / 256;
        const uint8_t cur = p->table[s % p->slot_count], prv = p->table[(s + p->slot_count - 1) % p->slot_count];
        CHECK(lane < 8 && (((cur ^ prv) & mask) >> lane & 1) != 0);
        CHECK(rising == (((cur >> lane) & 1) != 0));
      }
    }
  }
}

// ---- delta ----
static uint8_t g_sixty[120];

static __attribute__((noinline)) void testDeltaFixture() {
  for (int i = 0; i < 120; ++i) g_sixty[i] = (i & 1) ? 0 : 1;   // 60 equal teeth, rising at even slots
  uint8_t lane = 7; bool rising = false;
  const int64_t a = ui::waveSnap(g_sixty, 120, 0x01, 10, 100, &lane, &rising);
  const int64_t b = ui::waveSnap(g_sixty, 120, 0x01, 2 * 256 - 10, 100, &lane, &rising);
  EQ(a, 0);
  EQ(b, 512);
  CHECK(rising);
  const ui::WaveDelta d = ui::waveDelta(a, b, 120, 360, 1500);
  EQ(d.slots_x256, 512);
  EQ(d.angle_cdeg, 600);
  EQ(d.time_us, 667);
  EQ(d.freq_mhz, 1500000);
}

static __attribute__((noinline)) void testDeltaDegenerate() {
  ui::WaveDelta d = ui::waveDelta(0, 512, 120, 360, 0);   // rpm 0: the screen prints "--"
  EQ(d.slots_x256, 512);
  EQ(d.angle_cdeg, 600);
  EQ(d.time_us, 0);
  EQ(d.freq_mhz, 0);
  d = ui::waveDelta(512, 512, 120, 360, 1500);            // A == B
  EQ(d.slots_x256, 0);
  EQ(d.angle_cdeg, 0);
  EQ(d.time_us, 0);
  EQ(d.freq_mhz, 0);
  d = ui::waveDelta(0, 512, 0, 360, 1500);                // no table
  EQ(d.angle_cdeg, 0);
  EQ(d.time_us, 0);
  EQ(d.freq_mhz, 0);
}

static __attribute__((noinline)) void testDeltaReversedIsSignedAngleOnly() {
  const ui::WaveDelta f = ui::waveDelta(0, 512, 120, 360, 1500);
  const ui::WaveDelta r = ui::waveDelta(512, 0, 120, 360, 1500);
  EQ(r.slots_x256, -512);
  EQ(r.angle_cdeg, -600);
  EQ(r.time_us, f.time_us);
  EQ(r.freq_mhz, f.freq_mhz);
  const ui::WaveDelta o = ui::waveDelta(100, 612, 120, 360, 1500);   // only the difference matters
  EQ(o.slots_x256, 512);
  EQ(o.angle_cdeg, 600);
}

static __attribute__((noinline)) void testDeltaRounding() {
  EQ(ui::waveDelta(0, 256, 3, 360, 100).angle_cdeg, 12000);
  EQ(ui::waveDelta(0, 256, 7, 360, 100).angle_cdeg, 5143);    // 5142.857
  EQ(ui::waveDelta(256, 0, 7, 360, 100).angle_cdeg, -5143);   // negative rounds away from zero
  EQ(ui::waveDelta(0, 1, 7, 360, 100).angle_cdeg, 20);        // 20.09
  EQ(ui::waveDelta(0, 1, 4, 2, 100).angle_cdeg, 0);           // 0.195
  EQ(ui::waveDelta(0, 128, 100, 1, 100).angle_cdeg, 1);       // exactly 0.5 rounds up
  EQ(ui::waveDelta(128, 0, 100, 1, 100).angle_cdeg, -1);
}

static __attribute__((noinline)) void testDeltaFullTableEqualsEngineSlotPeriod() {
  static const uint32_t rpms[4] = {100, 600, 1500, 3000};
  const size_t n = PatternLibrary::builtinCount();
  bool saw720 = false;
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) continue;
    if (p->degrees == 720) saw720 = true;
    for (int r = 0; r < 4; ++r) {
      const uint64_t ticks = slot_period::ticksPerSlot(rpms[r], p->slot_count, p->degrees, slot_period::kTimerHz);
      if (ticks <= slot_period::minTicks(slot_period::kTimerHz)) continue;   // floored: not the exact period
      const double engine_us = (double)ticks * p->slot_count * 1e6 / slot_period::kTimerHz;
      const ui::WaveDelta d = ui::waveDelta(0, (int64_t)p->slot_count << 8, p->slot_count, p->degrees, rpms[r]);
      EQ(d.angle_cdeg, (int)p->degrees * 100);
      const double tol = (double)p->slot_count * 0.0125 + 1.0;   // half an engine tick per slot, plus our rounding
      const double diff = (double)d.time_us - engine_us;
      CHECK(diff <= tol && diff >= -tol);
      const double exact_mhz = 6.0 * rpms[r] * 1000.0 / p->degrees;
      CHECK(d.freq_mhz >= (uint32_t)(exact_mhz - 1.0) && d.freq_mhz <= (uint32_t)(exact_mhz + 1.0));
    }
  }
  CHECK(saw720);
}

int main() {
  testClampEqualsFrozenFormulasForAllBuiltins();
  testClampLimits();
  testColumnAndPosition();
  testRoundTrip();
  testSnapExactBoundary();
  testSnapNoneInRange();
  testSnapWrap();
  testSnapLaneAndTie();
  testSnapPropertyOverBuiltins();
  testDeltaFixture();
  testDeltaDegenerate();
  testDeltaReversedIsSignedAngleOnly();
  testDeltaRounding();
  testDeltaFullTableEqualsEngineSlotPeriod();
  return sigtest::finish("test_ui_wave_measure");
}

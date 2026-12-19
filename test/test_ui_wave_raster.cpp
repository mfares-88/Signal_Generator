// test_ui_wave_raster.cpp - lib/ui_model/WaveRaster.cpp (cycle 19 R3a, plan 19 §4.4, §8.1; plan 17.a §5).
// The differential half compiles the text of on_wave_tick at c19-base (test/reference/frozen19/wave_tick.inc,
// cut by acceptance.sh W.1) behind the canvas shim test/reference/frozen19/wave_shim.h and compares its
// pixels with waveRenderAll (+ waveDrawVLine for the play cursor), 64 built-ins x 6 zooms x 5 pans.
// The band half proves waveRenderCols equals waveRenderAll for the columns it is given, at 1..4 lanes,
// through 1,000 random cursor moves per lane count, and that clipped columns write nothing.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "PatternLibrary.h"
#include "WaveMeasure.h"
#include "WaveRaster.h"
#include "sig_test_util.h"

namespace frozen {
#include "reference/frozen19/wave_shim.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "reference/frozen19/wave_tick.inc"
#pragma GCC diagnostic pop
}  // namespace frozen

static void eqCheck(long long a, long long b, int line, const char* text) {
  ++sigtest::checks();
  if (a == b) return;
  char buf[200];
  snprintf(buf, sizeof buf, "%s (got %lld, want %lld) line %d", text, a, b, line);
  sigtest::fail(__FILE__, line, buf);
}
#define EQ(a, b) eqCheck((long long)(a), (long long)(b), __LINE__, #a " == " #b)

static uint32_t g_rng = 0x1F123BB5u;
static uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

// The colours of the cycle-15 tick, packed the same way.
static uint16_t col(uint32_t hex) { return frozen::lv_color_to_u16(frozen::lv_color_hex(hex)); }
static ui::WaveLanes makeLanes(const uint8_t* table, uint16_t slots, uint8_t mask, uint8_t lane_count) {
  ui::WaveLanes l{};
  l.table = table; l.slot_count = slots; l.lane_mask = mask; l.lane_count = lane_count;
  l.lane_color[0] = col(0x00E5FF); l.lane_color[1] = col(0xFFB020); l.lane_color[2] = col(0x7CFFB0);
  l.lane_color[3] = col(0xFF70FF);
  l.bg = col(0x0B1020); l.grid = col(0x203040);
  return l;
}
static const uint32_t kCursorHex = 0xFF4060;

// ---- buffers: a canvas with a sentinel border so a stray write is seen ----
constexpr int kPad = 64;                  // guard pixels before and after the canvas
constexpr int kMaxW = 1200, kMaxH = 480, kMaxStride = kMaxW + 16;
constexpr size_t kBufPx = (size_t)kMaxStride * kMaxH + 2 * kPad;
constexpr uint16_t kSentinel = 0xA5A5;
static uint16_t g_bufA[kBufPx];
static uint16_t g_bufB[kBufPx];

struct Canvas { uint16_t* base; ui::WaveCanvas c; };
static Canvas g_cv[2];   // one per buffer, so test frames stay small
static Canvas& openCanvas(uint16_t* buf, int w, int h, int stride_px) {
  for (size_t i = 0; i < kBufPx; ++i) buf[i] = kSentinel;
  Canvas& k = g_cv[buf == g_bufA ? 0 : 1];
  k.base = buf;
  k.c = ui::WaveCanvas{buf + kPad, (uint16_t)w, (uint16_t)h, (uint16_t)stride_px};
  return k;
}
// Pixels of the canvas proper (w x h); everything else must still be the sentinel.
static bool outsideUntouched(const Canvas& k) {
  const size_t used_end = (size_t)kPad + (size_t)k.c.stride_px * k.c.h;
  for (size_t i = 0; i < kBufPx; ++i) {
    const bool inside_rows = i >= (size_t)kPad && i < used_end;
    if (inside_rows) {
      const size_t off = (i - kPad) % k.c.stride_px;
      if (off < k.c.w) continue;            // a canvas pixel
    }
    if (k.base[i] != kSentinel) return false;
  }
  return true;
}
static bool sameCanvas(const Canvas& a, const Canvas& b) {
  for (int y = 0; y < a.c.h; ++y)
    for (int x = 0; x < a.c.w; ++x)
      if (a.c.px[(size_t)y * a.c.stride_px + x] != b.c.px[(size_t)y * b.c.stride_px + x]) return false;
  return true;
}
static int firstDiff(const Canvas& a, const Canvas& b) {
  for (int y = 0; y < a.c.h; ++y)
    for (int x = 0; x < a.c.w; ++x)
      if (a.c.px[(size_t)y * a.c.stride_px + x] != b.c.px[(size_t)y * b.c.stride_px + x]) return y * 100000 + x;
  return -1;
}

// ---- the frozen tick on a canvas ----
static void runFrozen(const Canvas& k, const uint8_t* table, uint16_t slots, uint8_t mask, int zoom, long pan,
                      uint16_t edge) {
  using namespace frozen;
  g_db.data = (uint8_t*)k.c.px;
  g_db.header.w = k.c.w; g_db.header.h = k.c.h;
  g_db.header.stride = (uint16_t)(k.c.stride_px * 2);
  g_db.header.cf = LV_COLOR_FORMAT_NATIVE;
  g_src_table = table; g_src_slots = slots; g_edge = edge;
  s_wave_zoom_x256 = zoom; s_wave_panL_x256 = pan; s_wave_lane_mask = mask;
  s_wave_paused = false; s_wave_dirty = true;
  on_wave_tick(nullptr);
}

// The play cursor as the screen draws it: its column through the view, a full-height solid line.
static void drawPlay(const ui::WaveCanvas& c, const ui::WaveView& v, uint16_t slot_count, uint16_t edge) {
  if (edge >= slot_count) return;
  const int32_t cx = ui::waveColOf(v, (int64_t)edge << 8);
  if (cx >= 0 && cx < c.w) ui::waveDrawVLine(c, cx, col(kCursorHex), 0);
}

static ui::WaveView viewOf(uint16_t slots, int w, int zoom, long pan) {
  ui::WaveView v{slots, (uint16_t)w, zoom, pan};
  ui::waveClamp(&v);
  return v;
}

// ---- differential ----
static __attribute__((noinline)) void testRenderAllEqualsFrozenTickForAllBuiltins() {
  const int32_t zooms[6] = {256, 384, 512, 1024, 4096, 8192};
  const size_t n = PatternLibrary::builtinCount();
  EQ(n, 64);
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) { EQ(0, 1); continue; }
    for (int z = 0; z < 6; ++z) {
      const int64_t full = (int64_t)p->slot_count << 8;
      const int64_t vis = (int64_t)p->slot_count * 65536 / zooms[z];
      const int64_t pans[5] = {0, 1, (full - vis) / 2, full - vis, full + 99};
      for (int k = 0; k < 5; ++k) {
        Canvas& ref = openCanvas(g_bufA, 464, 144, 480);
        Canvas& got = openCanvas(g_bufB, 464, 144, 480);
        runFrozen(ref, p->table, p->slot_count, 0x07, zooms[z], (long)pans[k], 0xFFFF);
        const ui::WaveLanes l = makeLanes(p->table, p->slot_count, 0x07, 3);
        ui::waveRenderAll(got.c, l, viewOf(p->slot_count, 464, zooms[z], (long)pans[k]));
        if (!sameCanvas(ref, got)) { EQ(firstDiff(ref, got), -1); return; }
        CHECK(outsideUntouched(got));
      }
    }
  }
}

static __attribute__((noinline)) void testRenderAllWithCursorAndMasksEqualsFrozenTick() {
  const size_t n = PatternLibrary::builtinCount();
  static const uint8_t masks[4] = {0x07, 0x05, 0x02, 0x00};
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) continue;
    const int zoom = 256 + (int)(rnd() % (256 * 31));
    const long pan = (long)(rnd() % 400000);
    const uint16_t edge = (uint16_t)(rnd() % p->slot_count);
    const uint8_t mask = masks[i % 4];
    Canvas& ref = openCanvas(g_bufA, 464, 144, 480);
    Canvas& got = openCanvas(g_bufB, 464, 144, 480);
    runFrozen(ref, p->table, p->slot_count, mask, zoom, pan, edge);
    const ui::WaveView v = viewOf(p->slot_count, 464, zoom, pan);
    ui::waveRenderAll(got.c, makeLanes(p->table, p->slot_count, mask, 3), v);
    drawPlay(got.c, v, p->slot_count, edge);
    if (!sameCanvas(ref, got)) { EQ(firstDiff(ref, got), -1); return; }
  }
}

static __attribute__((noinline)) void testRenderAllEqualsFrozenTickAtOtherCanvasSizes() {
  static const int sizes[5][3] = {{50, 48, 64}, {464, 100, 464}, {7, 9, 8}, {1200, 480, 1216}, {1, 3, 1}};
  const PatternRef* p = PatternLibrary::builtinByIndex(5);
  for (int s = 0; s < 5; ++s) {
    for (int z = 0; z < 3; ++z) {
      const int zoom = z == 0 ? 256 : z == 1 ? 2048 : 8192;
      Canvas& ref = openCanvas(g_bufA, sizes[s][0], sizes[s][1], sizes[s][2]);
      Canvas& got = openCanvas(g_bufB, sizes[s][0], sizes[s][1], sizes[s][2]);
      runFrozen(ref, p->table, p->slot_count, 0x07, zoom, 100000, 0xFFFF);
      ui::waveRenderAll(got.c, makeLanes(p->table, p->slot_count, 0x07, 3), viewOf(p->slot_count, sizes[s][0], zoom, 100000));
      if (!sameCanvas(ref, got)) { EQ(firstDiff(ref, got), -1); return; }
      CHECK(outsideUntouched(got));
    }
  }
}

static __attribute__((noinline)) void testTableAboveDslCapIsClampedLikeTheTick() {
  static uint8_t big[5000];
  for (int i = 0; i < 5000; ++i) big[i] = (uint8_t)((i / 7) & 1) | (uint8_t)(((i / 11) & 1) << 1);
  Canvas& ref = openCanvas(g_bufA, 200, 60, 200);
  Canvas& got = openCanvas(g_bufB, 200, 60, 200);
  runFrozen(ref, big, 5000, 0x07, 256, 0, 0xFFFF);
  ui::waveRenderAll(got.c, makeLanes(big, 5000, 0x07, 3), viewOf(5000, 200, 256, 0));
  EQ(firstDiff(ref, got), -1);
}

// ---- bands ----
static uint8_t g_rand_table[700];
static void fillRandomTable() {
  for (size_t i = 0; i < sizeof g_rand_table; ++i) {
    // runs of a few slots per lane so there are edges and flat parts, 4 independent lanes
    g_rand_table[i] = (uint8_t)((((i / 3) ^ (i / 17)) & 1) | ((((i / 5) ^ (i / 2)) & 1) << 1) |
                                (((i / 29) & 1) << 2) | ((((i * 7) / 13) & 1) << 3));
  }
}

static void drawLines(const ui::WaveCanvas& c, const int32_t cols[3]) {
  ui::waveDrawVLine(c, cols[0], col(0xFFFFFF), 0);   // A solid
  ui::waveDrawVLine(c, cols[1], col(0xFFFFFF), 3);   // B dashed
  ui::waveDrawVLine(c, cols[2], col(kCursorHex), 0); // play cursor
}

static __attribute__((noinline)) void runRandomMoves(int lanes, int w, int h, int moves) {
  const uint16_t slots = (uint16_t)sizeof g_rand_table;
  const uint8_t mask = (uint8_t)((1u << lanes) - 1u);
  const ui::WaveLanes l = makeLanes(g_rand_table, slots, mask, (uint8_t)lanes);
  const ui::WaveView v = viewOf(slots, w, 1500, 20000);
  Canvas& inc = openCanvas(g_bufA, w, h, w + 5);
  Canvas& fresh = openCanvas(g_bufB, w, h, w + 3);
  ui::waveRenderAll(inc.c, l, v);
  int32_t cols[3] = {-1, -1, -1};
  for (int m = 0; m < moves; ++m) {
    const int which = (int)(rnd() % 3);
    const int32_t old = cols[which];
    const int32_t nw = (int32_t)(rnd() % (uint32_t)(w + 6)) - 3;       // sometimes outside the canvas
    cols[which] = nw;
    // restore the old and new columns from the lanes, then every line again
    ui::waveRenderCols(inc.c, l, v, old, old + 1);
    ui::waveRenderCols(inc.c, l, v, nw, nw + 1);
    drawLines(inc.c, cols);
    ui::waveRenderAll(fresh.c, l, v);
    drawLines(fresh.c, cols);
    if (!sameCanvas(inc, fresh)) { EQ(firstDiff(inc, fresh), -1); return; }
  }
  CHECK(outsideUntouched(inc));
  CHECK(outsideUntouched(fresh));
}

static __attribute__((noinline)) void testRandomCursorMovesEqualFreshRender() {
  fillRandomTable();
  for (int lanes = 1; lanes <= 4; ++lanes) {
    runRandomMoves(lanes, 100, 96, 1000);
    runRandomMoves(lanes, 37, 50, 300);        // height not a multiple of the lane count
  }
  runRandomMoves(3, 464, 144, 120);
}

static __attribute__((noinline)) void testBandsInAnyChunkingEqualRenderAll() {
  fillRandomTable();
  for (int lanes = 1; lanes <= 4; ++lanes) {
    const uint16_t slots = (uint16_t)sizeof g_rand_table;
    const ui::WaveLanes l = makeLanes(g_rand_table, slots, (uint8_t)((1u << lanes) - 1u), (uint8_t)lanes);
    for (int zoom = 256; zoom <= 8192; zoom *= 4) {
      const ui::WaveView v = viewOf(slots, 211, zoom, 1234);
      Canvas& ref = openCanvas(g_bufA, 211, 72, 211);
      ui::waveRenderAll(ref.c, l, v);
      Canvas& got = openCanvas(g_bufB, 211, 72, 211);
      for (int pass = 0; pass < 2; ++pass) {   // second pass on top of finished pixels changes nothing
        int x = 0;
        while (x < 211) {
          const int len = 1 + (int)(rnd() % 40);
          ui::waveRenderCols(got.c, l, v, x, x + len);
          x += len;
        }
        if (!sameCanvas(ref, got)) { EQ(firstDiff(ref, got), -1); return; }
      }
    }
  }
}

static __attribute__((noinline)) void testClippedColumnsWriteNothing() {
  fillRandomTable();
  const ui::WaveLanes l = makeLanes(g_rand_table, (uint16_t)sizeof g_rand_table, 0x07, 3);
  const ui::WaveView v = viewOf((uint16_t)sizeof g_rand_table, 80, 512, 0);
  static const int ranges[10][2] = {{-50, 200}, {-5, 3}, {77, 90}, {80, 100}, {-100, -1}, {10, 10}, {30, 20},
                                    {2147483647, 2147483647}, {-2147483647 - 1, 5}, {0, 0}};
  for (int r = 0; r < 10; ++r) {
    Canvas& k = openCanvas(g_bufA, 80, 48, 90);
    ui::waveRenderCols(k.c, l, v, ranges[r][0], ranges[r][1]);
    CHECK(outsideUntouched(k));                    // guard bands and stride padding
    const int lo = ranges[r][0] < 0 ? 0 : ranges[r][0];
    const int hi = ranges[r][1] > 80 ? 80 : ranges[r][1];
    for (int y = 0; y < 48; ++y)
      for (int x = 0; x < 80; ++x) {
        const bool in = x >= lo && x < hi;
        if (!in) EQ(k.c.px[(size_t)y * 90 + x], kSentinel);   // columns outside [x0, x1) keep their pixels
      }
  }
  Canvas& k = openCanvas(g_bufA, 80, 48, 90);
  ui::waveRenderAll(k.c, l, v);
  ui::waveDrawVLine(k.c, -1, 0x1234, 0);
  ui::waveDrawVLine(k.c, 80, 0x1234, 0);
  ui::waveDrawVLine(k.c, 2147483647, 0x1234, 0);
  ui::waveDrawVLine(k.c, -2147483647 - 1, 0x1234, 0);
  CHECK(outsideUntouched(k));
  for (int y = 0; y < 48; ++y)
    for (int x = 0; x < 80; ++x) CHECK(k.c.px[(size_t)y * 90 + x] != 0x1234);
}

static __attribute__((noinline)) void testDrawVLineDash() {
  Canvas& k = openCanvas(g_bufA, 10, 20, 12);
  for (int y = 0; y < 20; ++y) for (int x = 0; x < 10; ++x) k.c.px[(size_t)y * 12 + x] = 0;
  ui::waveDrawVLine(k.c, 3, 0xAAAA, 0);
  ui::waveDrawVLine(k.c, 5, 0xBBBB, 1);
  ui::waveDrawVLine(k.c, 7, 0xCCCC, 3);
  for (int y = 0; y < 20; ++y) {
    EQ(k.c.px[(size_t)y * 12 + 3], 0xAAAA);
    EQ(k.c.px[(size_t)y * 12 + 5], (y % 2 == 0) ? 0xBBBB : 0);
    EQ(k.c.px[(size_t)y * 12 + 7], ((y / 3) % 2 == 0) ? 0xCCCC : 0);
    EQ(k.c.px[(size_t)y * 12 + 4], 0);
    EQ(k.c.px[(size_t)y * 12 + 6], 0);
  }
  CHECK(outsideUntouched(k));
}

static const uint8_t kDegT[4] = {1, 0, 1, 0};

static __attribute__((noinline)) void testEmptyOrNullTableDrawsBackgroundOnly() {
  const ui::WaveView v = viewOf(4, 30, 256, 0);
  for (int k = 0; k < 2; ++k) {
    Canvas& c = openCanvas(g_bufA, 30, 24, 30);
    ui::WaveLanes l = makeLanes(k == 0 ? kDegT : nullptr, k == 0 ? 0 : 4, 0x07, 3);
    ui::waveRenderAll(c.c, l, v);
    for (int y = 0; y < 24; ++y) for (int x = 0; x < 30; ++x) EQ(c.c.px[(size_t)y * 30 + x], l.bg);
    CHECK(outsideUntouched(c));
  }
}

static __attribute__((noinline)) void testLaneCountIsClamped() {
  const ui::WaveView v = viewOf(4, 30, 256, 0);
  Canvas& a = openCanvas(g_bufA, 30, 24, 30);
  Canvas& b = openCanvas(g_bufB, 30, 24, 30);
  ui::waveRenderAll(a.c, makeLanes(kDegT, 4, 0x0F, 0), v);
  ui::waveRenderAll(b.c, makeLanes(kDegT, 4, 0x0F, 1), v);
  CHECK(sameCanvas(a, b));
  ui::waveRenderAll(a.c, makeLanes(kDegT, 4, 0x0F, 9), v);
  ui::waveRenderAll(b.c, makeLanes(kDegT, 4, 0x0F, 4), v);
  CHECK(sameCanvas(a, b));
}

static __attribute__((noinline)) void testCanvasWithoutPixelsOrSize() {
  const ui::WaveView v = viewOf(4, 30, 256, 0);
  const ui::WaveLanes l = makeLanes(kDegT, 4, 0x07, 3);
  const ui::WaveCanvas z{nullptr, 30, 24, 30};
  ui::waveRenderAll(z, l, v);
  ui::waveRenderCols(z, l, v, 0, 30);
  ui::waveDrawVLine(z, 3, 1, 0);
  Canvas& e = openCanvas(g_bufA, 0, 24, 30);
  ui::waveRenderAll(e.c, l, v);
  ui::waveRenderCols(e.c, l, v, 0, 30);
  ui::waveDrawVLine(e.c, 0, 1, 0);
  CHECK(outsideUntouched(e));
}

int main() {
  testRenderAllEqualsFrozenTickForAllBuiltins();
  testRenderAllWithCursorAndMasksEqualsFrozenTick();
  testRenderAllEqualsFrozenTickAtOtherCanvasSizes();
  testTableAboveDslCapIsClampedLikeTheTick();
  testRandomCursorMovesEqualFreshRender();
  testBandsInAnyChunkingEqualRenderAll();
  testClippedColumnsWriteNothing();
  testDrawVLineDash();
  testEmptyOrNullTableDrawsBackgroundOnly();
  testLaneCountIsClamped();
  testCanvasWithoutPixelsOrSize();
  return sigtest::finish("test_ui_wave_raster");
}

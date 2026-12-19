// WaveRaster.cpp - see WaveRaster.h. The lane geometry and the column envelope are the cycle-15
// on_wave_tick's, moved without change of result. Stack use is a few dozen bytes; no heap, no statics.
#include "WaveRaster.h"

#include <stddef.h>

namespace ui {
namespace {

constexpr int kSlotCap = 4096;   // DSL cap, as in the tick

struct Ctx {
  uint16_t* px; int w, h, stride;
  const uint8_t* table; int slots; uint8_t mask; int lanes; int lane_h;
  const uint16_t* color; uint16_t bg;
  int64_t left, visible;
};

bool openCtx(const WaveCanvas& c, const WaveLanes& l, const WaveView& v, Ctx* x) {
  if (!c.px || c.w == 0 || c.h == 0 || c.stride_px < c.w) return false;
  x->px = c.px; x->w = c.w; x->h = c.h; x->stride = c.stride_px;
  x->table = l.table;
  int slots = l.slot_count > kSlotCap ? kSlotCap : l.slot_count;
  if (!l.table) slots = 0;
  x->slots = slots;
  x->mask = l.lane_mask;
  int lanes = l.lane_count;
  if (lanes < 1) lanes = 1;
  if (lanes > kWaveLanesMax) lanes = kWaveLanesMax;
  x->lanes = lanes;
  x->lane_h = c.h / lanes;
  x->color = l.lane_color;
  x->bg = l.bg;
  WaveView cv = v;
  cv.slot_count = (uint16_t)slots;   // one slot count for window and table, as the tick has
  cv.width_px = c.w;
  waveClamp(&cv);
  x->left = cv.left_x256;
  x->visible = waveVisibleX256(cv);
  return true;
}

inline uint16_t* rowOf(const Ctx& x, int y) { return x.px + (size_t)y * x.stride; }

// Bounded fills, clipped to the canvas and, in x, to the band [bx0, bx1).
void hfill(const Ctx& x, int bx0, int bx1, int y, int x0, int x1, uint16_t c) {
  if (y < 0 || y >= x.h) return;
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (x0 < bx0) x0 = bx0;
  if (x1 >= bx1) x1 = bx1 - 1;
  uint16_t* row = rowOf(x, y);
  for (int i = x0; i <= x1; ++i) row[i] = c;
}

void vfill(const Ctx& x, int bx0, int bx1, int col, int y0, int y1, uint16_t c) {
  if (col < bx0 || col >= bx1) return;
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (y0 < 0) y0 = 0;
  if (y1 >= x.h) y1 = x.h - 1;
  for (int y = y0; y <= y1; ++y) rowOf(x, y)[col] = c;
}

// Envelope of column col: is any slot of its range HIGH / LOW on the lane bit. Returns false when the
// column starts at or beyond the table end (the tick stops there).
bool envelope(const Ctx& x, int col, uint8_t bit, bool* any_hi, bool* any_lo) {
  int s0 = (int)((x.left + (int64_t)col * x.visible / x.w) >> 8);
  int s1 = (int)((x.left + (int64_t)(col + 1) * x.visible / x.w) >> 8) - 1;
  if (s1 < s0) s1 = s0;
  if (s0 < 0) s0 = 0;
  if (s0 >= x.slots) return false;
  if (s1 >= x.slots) s1 = x.slots - 1;
  bool hi = false, lo = false;
  for (int s = s0; s <= s1; ++s) {
    if (x.table[s] & bit) hi = true;
    else lo = true;
    if (hi && lo) break;
  }
  *any_hi = hi; *any_lo = lo;
  return true;
}

// Draw the lanes into columns [bx0, bx1) (already clear). Column c's pixels come from the iterations
// c-1 (its vertical edge at x + 1) and c, and iteration c needs the level of column c-1, so the loop
// starts one column early with that level re-derived.
void drawLanes(const Ctx& x, int bx0, int bx1) {
  if (x.slots <= 0) return;
  for (int lane = 0; lane < x.lanes; ++lane) {
    const uint8_t bit = (uint8_t)(1u << lane);
    if (!(x.mask & bit)) continue;
    const uint16_t c = x.color[lane];
    const int y_lo = lane * x.lane_h + x.lane_h - 4;
    const int y_hi = lane * x.lane_h + 4;
    const int start = bx0 > 0 ? bx0 - 1 : 0;
    int prev_y = y_lo;
    if (start > 0) {
      bool hi = false, lo = false;
      if (envelope(x, start - 1, bit, &hi, &lo)) prev_y = hi ? y_hi : y_lo;
    }
    for (int col = start; col < bx1; ++col) {
      bool any_hi = false, any_lo = false;
      if (!envelope(x, col, bit, &any_hi, &any_lo)) break;
      const int y = any_hi ? y_hi : y_lo;
      if (col > 0 && y != prev_y) {
        vfill(x, bx0, bx1, col,     prev_y, y, c);
        vfill(x, bx0, bx1, col + 1, prev_y, y, c);
      }
      hfill(x, bx0, bx1, y,     col, col, c);
      hfill(x, bx0, bx1, y + 1, col, col, c);
      if (any_hi && any_lo) vfill(x, bx0, bx1, col, y_hi, y_lo, c);
      prev_y = y;
    }
  }
}

void clearBand(const Ctx& x, int bx0, int bx1) {
  for (int y = 0; y < x.h; ++y) {
    uint16_t* row = rowOf(x, y);
    for (int i = bx0; i < bx1; ++i) row[i] = x.bg;
  }
}

}  // namespace

void waveRenderAll(const WaveCanvas& c, const WaveLanes& l, const WaveView& v) {
  Ctx x;
  if (!openCtx(c, l, v, &x)) return;
  clearBand(x, 0, x.w);
  drawLanes(x, 0, x.w);
}

void waveRenderCols(const WaveCanvas& c, const WaveLanes& l, const WaveView& v, int32_t x0, int32_t x1) {
  Ctx x;
  if (!openCtx(c, l, v, &x)) return;
  if (x0 < 0) x0 = 0;
  if (x1 > x.w) x1 = x.w;
  if (x0 >= x1) return;
  clearBand(x, x0, x1);
  drawLanes(x, x0, x1);
}

void waveDrawVLine(const WaveCanvas& c, int32_t x, uint16_t color, uint8_t dash) {
  if (!c.px || x < 0 || x >= c.w || c.stride_px < c.w) return;
  for (int y = 0; y < c.h; ++y) {
    if (dash != 0 && ((y / dash) & 1)) continue;
    c.px[(size_t)y * c.stride_px + x] = color;
  }
}

}  // namespace ui

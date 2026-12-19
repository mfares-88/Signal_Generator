// WaveMeasure.cpp - see WaveMeasure.h. Plain C++17; no LVGL name.
#include "WaveMeasure.h"

namespace ui {
namespace {
constexpr int32_t kSlotCap = 4096;           // DSL cap
constexpr int32_t kZoomMin = 256;
constexpr int32_t kZoomMax = 256 * 32;

int64_t floorDiv(int64_t a, int64_t b) {     // b > 0
  int64_t q = a / b;
  if ((a % b) != 0 && a < 0) --q;
  return q;
}

struct Window { int64_t full, visible, left; };

Window windowOf(const WaveView& v) {
  const int64_t slot = v.slot_count > kSlotCap ? kSlotCap : v.slot_count;
  int64_t zoom = v.zoom_x256 >= kZoomMin ? v.zoom_x256 : kZoomMin;
  if (zoom > kZoomMax) zoom = kZoomMax;
  Window w;
  w.full = slot << 8;
  w.visible = slot * 256 * 256 / zoom;
  if (w.visible < 1) w.visible = 1;
  if (w.visible > w.full) w.visible = w.full;
  int64_t left = v.left_x256;
  const int64_t max_left = w.full - w.visible;
  if (left < 0) left = 0;
  if (left > max_left) left = max_left;
  if (w.visible >= w.full) left = 0;
  w.left = left;
  return w;
}

uint64_t roundDiv(uint64_t num, uint64_t den) { return (num + den / 2) / den; }   // den > 0

uint32_t sat32(uint64_t v) { return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v; }
}  // namespace

void waveClamp(WaveView* v) {
  if (!v) return;
  const Window w = windowOf(*v);
  if (v->slot_count > kSlotCap) v->slot_count = (uint16_t)kSlotCap;
  if (v->zoom_x256 < kZoomMin) v->zoom_x256 = kZoomMin;
  if (v->zoom_x256 > kZoomMax) v->zoom_x256 = kZoomMax;
  v->left_x256 = w.left;
}

int64_t waveVisibleX256(const WaveView& v) { return windowOf(v).visible; }

int32_t waveColOf(const WaveView& v, int64_t pos_x256) {
  const Window w = windowOf(v);
  if (v.width_px == 0 || w.visible <= 0) return -1;
  if (pos_x256 < w.left) return -1;
  if (pos_x256 >= w.left + w.visible) return (int32_t)v.width_px;
  return (int32_t)((pos_x256 - w.left) * v.width_px / w.visible);
}

int64_t wavePosOf(const WaveView& v, int32_t col) {
  const Window w = windowOf(v);
  if (v.width_px == 0) return w.left;
  const int64_t num = (int64_t)col * w.visible;
  return w.left + floorDiv(num + v.width_px - 1, v.width_px);
}

int64_t waveSnap(const uint8_t* table, uint16_t slot_count, uint8_t lane_mask, int64_t pos_x256,
                 int64_t radius_x256, uint8_t* lane_out, bool* rising_out) {
  if (lane_out) *lane_out = 0xFF;
  if (!table || slot_count == 0 || lane_mask == 0 || radius_x256 < 0) return pos_x256;
  int64_t s_lo = floorDiv(pos_x256 - radius_x256 + 255, 256);   // ceil
  int64_t s_hi = floorDiv(pos_x256 + radius_x256, 256);
  if (s_lo < 0) s_lo = 0;
  if (s_hi > slot_count) s_hi = slot_count;
  int64_t best = -1, best_d = 0;
  uint8_t best_lane = 0xFF;
  bool best_rising = false;
  for (int64_t s = s_lo; s <= s_hi; ++s) {
    const uint8_t cur = table[s % slot_count];
    const uint8_t prv = table[(s + slot_count - 1) % slot_count];
    const uint8_t ch = (uint8_t)((cur ^ prv) & lane_mask);
    if (!ch) continue;
    const int64_t at = s * 256;
    const int64_t d = at > pos_x256 ? at - pos_x256 : pos_x256 - at;
    if (best >= 0 && d >= best_d) continue;          // strict: the earlier boundary keeps a tie
    uint8_t lane = 0;
    while (!((ch >> lane) & 1)) ++lane;
    best = at; best_d = d; best_lane = lane; best_rising = ((cur >> lane) & 1) != 0;
  }
  if (best < 0 || best_d > radius_x256) return pos_x256;
  if (lane_out) *lane_out = best_lane;
  if (rising_out) *rising_out = best_rising;
  return best;
}

WaveDelta waveDelta(int64_t a_x256, int64_t b_x256, uint16_t slot_count, uint16_t degrees, uint32_t rpm) {
  WaveDelta d{b_x256 - a_x256, 0, 0, 0};
  if (slot_count == 0 || degrees == 0) return d;
  const bool neg = d.slots_x256 < 0;
  const uint64_t mag = (uint64_t)(neg ? -d.slots_x256 : d.slots_x256);
  const uint64_t ang = roundDiv(mag * degrees * 100ull, (uint64_t)slot_count * 256ull);
  d.angle_cdeg = neg ? -(int32_t)ang : (int32_t)ang;
  if (rpm == 0 || mag == 0) return d;
  const uint64_t r = rpm > 1000000u ? 1000000u : rpm;
  d.time_us = sat32(roundDiv(mag * degrees * 1000000ull, 256ull * slot_count * 6ull * r));
  d.freq_mhz = sat32(roundDiv(6ull * r * 256ull * slot_count * 1000ull, mag * degrees));
  return d;
}

}  // namespace ui

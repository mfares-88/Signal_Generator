// Metrics.cpp - the two tables of addendum 17.a §4.2 (cycle 17, plan 17 §5.8).
#include "Metrics.h"

namespace ui {

namespace {
//                         px/mm  min prim gap edge pad rad  hdr row  fl  fb  fv  hnd snap
const Metrics kCompact  = {506,   40, 48,  8,   6,   8,  8,   40, 44, 14, 20, 40, 40, 12};
const Metrics kExpanded = {587,   50, 64,  12,  12,  16, 10,  56, 56, 20, 28, 48, 56, 16};

uint64_t isqrt64(uint64_t v) {   // floor(sqrt(v))
  uint64_t r = 0, bit = (uint64_t)1 << 62;
  while (bit > v) bit >>= 2;
  while (bit) {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
    else r >>= 1;
    bit >>= 2;
  }
  return r;
}
}  // namespace

const Metrics& metricsFor(app::UiClass c) { return c == app::UiClass::Expanded ? kExpanded : kCompact; }

uint16_t pxPerMmX100(uint16_t width, uint16_t height, uint16_t diag_mm) {
  if (diag_mm == 0) return 0;
  const uint64_t d2 = (uint64_t)width * width + (uint64_t)height * height;
  const uint64_t diag_px_x100 = isqrt64(d2 * 10000u);       // diagonal in px, times 100
  const uint64_t v = (diag_px_x100 + diag_mm / 2u) / diag_mm;
  return v > 0xFFFFu ? 0xFFFFu : (uint16_t)v;
}

}  // namespace ui

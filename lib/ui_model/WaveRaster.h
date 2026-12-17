// WaveRaster.h - the WAVE lane renderer on a raw RGB565 buffer (cycle 19 R3a, plan 19 §4.4, D4, D25;
// plan 17.a §5). Plain C++17; no LVGL name; no heap and no static buffer. It draws what the cycle-15
// on_wave_tick drew, pixel for pixel (test/reference/frozen19/wave_tick.inc is that text); cursors are
// drawn by the caller with waveDrawVLine, and a band repaint restores columns from the lanes.
#pragma once
#include <stdint.h>
#include "WaveMeasure.h"

namespace ui {
struct WaveCanvas { uint16_t* px; uint16_t w, h; uint16_t stride_px; };   // RGB565 as the canvas holds it
constexpr uint8_t kWaveLanesMax = 4;
struct WaveLanes  { const uint8_t* table; uint16_t slot_count; uint8_t lane_mask;
                    uint8_t lane_count;                       // 1..kWaveLanesMax; lane height = h / lane_count
                    uint16_t lane_color[kWaveLanesMax]; uint16_t bg; uint16_t grid; };
// Lane i is table bit i; it is drawn when bit i of lane_mask is set. lane_count outside 1..kWaveLanesMax is
// clamped into it. `grid` is reserved: the frozen tick draws no grid, so nothing is drawn with it. A null
// table, slot_count 0, or a canvas without pixels or size leaves bg only (or nothing, without pixels).
void waveRenderAll (const WaveCanvas& c, const WaveLanes& l, const WaveView& v);
// Exactly the pixels waveRenderAll gives for columns [x0, x1): the columns are cleared to bg and the lanes
// redrawn, including the one-pixel spill of the edge drawn by column x0-1. [x0, x1) is clipped to
// [0, w); columns outside it are never written, nor is the stride padding.
void waveRenderCols(const WaveCanvas& c, const WaveLanes& l, const WaveView& v, int32_t x0, int32_t x1);
// Full-height vertical line at column x (clipped); dash 0 = solid, n = n px on / n px off from the top.
void waveDrawVLine (const WaveCanvas& c, int32_t x, uint16_t color, uint8_t dash);
}  // namespace ui

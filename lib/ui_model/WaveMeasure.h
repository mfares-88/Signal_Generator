// WaveMeasure.h - WAVE view window, cursor snap and A/B readout arithmetic (cycle 19 R3a, plan 19 §4.3,
// plan 17.a §5). Plain C++17; no LVGL name. The readout is the pattern as the table and the commanded
// RPM compute it, not a measurement of the pins.
#pragma once
#include <stdint.h>

namespace ui {
// Positions are in 1/256 slot units from the table start. All arithmetic is 64-bit.
struct WaveView { uint16_t slot_count; uint16_t width_px; int32_t zoom_x256; int64_t left_x256; };

// Today's window rules (cycle-15 on_wave_tick and wave_zoom_by), moved unchanged: slot_count at most 4096
// (the DSL cap); zoom_x256 in [256, 256 * 32]; visible span = slot_count * 65536 / zoom, in [1, full];
// left_x256 in [0, full - visible], and 0 when the whole table is visible.
void    waveClamp(WaveView* v);
// Visible span in 1/256 slots of the view after the same rules (does not modify *v). Added to the
// contract's three functions so the screen's drag-pan needs no second copy of the formula.
int64_t waveVisibleX256(const WaveView& v);
// Column of a position: floor((pos - left) * width_px / visible); -1 left of the window, width_px at or
// right of its end. For an in-window position this is the cx of the cycle-15 play cursor.
int32_t waveColOf(const WaveView& v, int64_t pos_x256);
// Slot position of a column: left + ceil(col * visible / width_px), the first position that falls in
// that column. colOf(posOf(c)) == c whenever visible >= width_px; with a finer zoom two columns share a
// position and colOf(posOf(c)) >= c. Any col (also outside 0..width_px-1) is accepted.
int64_t wavePosOf(const WaveView& v, int32_t col);
// Nearest level change of any lane in lane_mask within radius (inclusive); the result is a multiple of
// 256 (the boundary between slot s-1 and s; s == 0 is the wrap boundary, and the same boundary is also
// offered at slot_count * 256, the table end). Equal distance: the earlier boundary, then the lowest
// lane. No edge in range (or an empty table or mask, or radius < 0): returns pos_x256 unchanged and
// *lane_out = 0xFF. *rising_out is true when the lane is high in slot s. Either output may be null.
int64_t waveSnap(const uint8_t* table, uint16_t slot_count, uint8_t lane_mask, int64_t pos_x256,
                 int64_t radius_x256, uint8_t* lane_out, bool* rising_out);
struct WaveDelta { int64_t slots_x256; int32_t angle_cdeg; uint32_t time_us; uint32_t freq_mhz; };
// slots_x256 = b - a (signed). angle_cdeg = round(slots_x256 * degrees * 100 / (slot_count * 256)).
// time_us = round(|slots_x256| * degrees * 1e6 / (256 * slot_count * 6 * rpm)); freq_mhz =
// round(6 * rpm * 256 * slot_count * 1000 / (|slots_x256| * degrees)). Half rounds away from zero.
// rpm == 0 or a == b: time 0, freq 0 (the screen prints "--"). slot_count or degrees 0: all zero but
// slots_x256. rpm is limited to 1,000,000 inside the formulas and time/freq saturate at 0xFFFFFFFF
// (no 64-bit overflow for any input).
WaveDelta waveDelta(int64_t a_x256, int64_t b_x256, uint16_t slot_count, uint16_t degrees, uint32_t rpm);
}  // namespace ui

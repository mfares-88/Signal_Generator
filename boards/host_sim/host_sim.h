// host_sim.h - the simulator board's control surface (plan 17 §5.10). The scenario harness uses
// it; the UI code never does. Implements ports/board.h in board_host_sim.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace hostsim {
struct Area { int x1, y1, x2, y2; };

// Before ui_init(). diag_mm: physical diagonal of the active area.
void configure(uint16_t width, uint16_t height, uint16_t diag_mm);
// Scripted pointer: position and button state, read by the LVGL input device.
void pointer(int x, int y, bool pressed);
// Virtual clock (ms). LVGL's tick comes from here.
void     advance(uint32_t ms);
uint32_t nowMs();
// RGB565 framebuffer, width x height, row-major, `stride` pixels per row.
const uint16_t* framebuffer();
int  width();
int  height();
// Flush accounting since the last resetFlushed().
uint64_t                 flushedPixels();
const std::vector<Area>& flushedAreas();
void                     resetFlushed();
// Size in bytes of the draw buffer handed to LVGL (width x 40 x sizeof(lv_color_t)).
size_t drawBufferBytes();
bool   fineMoves();
}  // namespace hostsim

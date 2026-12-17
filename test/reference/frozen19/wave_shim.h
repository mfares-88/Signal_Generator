// wave_shim.h - the world test_ui_wave_raster.cpp gives to test/reference/frozen19/wave_tick.inc
// (cycle 19 R3a, plan 19 §4.4, row W.1). The .inc is the text of on_wave_tick at c19-base, byte for byte.
// This file stands in for the few LVGL calls and the screen statics that text uses: the canvas draw
// buffer is a plain struct, lv_color_hex / lv_color_to_u16 are the RGB565 packing, and wave_row, wave_hfill,
// wave_vfill and wave_clear are the bounded pixel helpers of screen_wave.cpp at c19-base (lines 85-117),
// copied unchanged. Include inside a namespace; nothing here is used by firmware or the simulator.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define LV_UNUSED(x) ((void)(x))
struct lv_timer_t { int unused; };
struct lv_obj_t { int unused; };
struct lv_color_t { uint32_t hex; };
struct lv_draw_buf_t { uint8_t* data; struct { uint16_t w, h, stride, cf; } header; };   // stride in BYTES
static const uint16_t LV_COLOR_FORMAT_NATIVE = 1;

static lv_draw_buf_t g_db;
static lv_obj_t g_canvas;
static lv_obj_t* canvas_wave = &g_canvas;
static int      s_wave_zoom_x256 = 256;
static long     s_wave_panL_x256 = 0;
static bool     s_wave_paused = false;
static uint16_t s_wave_frozen_cursor = 0;
static bool     s_wave_dirty = true;
static uint8_t  s_wave_lane_mask = 0x07;
static const uint8_t* g_src_table = nullptr;
static uint16_t g_src_slots = 0;
static uint16_t g_edge = 0xFFFF;
static int g_invalidations = 0;

struct WaveSrc { const uint8_t* table; uint16_t slot_count; };
static WaveSrc wave_source() { return WaveSrc{g_src_table, g_src_slots}; }
static uint16_t wave_edge() { return g_edge; }
static lv_draw_buf_t* lv_canvas_get_draw_buf(lv_obj_t*) { return &g_db; }
static void lv_obj_invalidate(lv_obj_t*) { ++g_invalidations; }
static lv_color_t lv_color_hex(uint32_t c) { return lv_color_t{c}; }
static uint16_t lv_color_to_u16(lv_color_t c) {
  const uint32_t r = (c.hex >> 16) & 0xFF, g = (c.hex >> 8) & 0xFF, b = c.hex & 0xFF;
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

static inline uint16_t* wave_row(lv_draw_buf_t* db, int y) {
  return (uint16_t*)(db->data + (uint32_t)y * db->header.stride);
}

static void wave_hfill(lv_draw_buf_t* db, int y, int x0, int x1, uint16_t c) {
  const int W = (int)db->header.w, H = (int)db->header.h;
  if (y < 0 || y >= H) return;
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (x0 < 0) x0 = 0;
  if (x1 >= W) x1 = W - 1;
  uint16_t* row = wave_row(db, y);
  for (int x = x0; x <= x1; ++x) row[x] = c;
}

static void wave_vfill(lv_draw_buf_t* db, int x, int y0, int y1, uint16_t c) {
  const int W = (int)db->header.w, H = (int)db->header.h;
  if (x < 0 || x >= W) return;
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (y0 < 0) y0 = 0;
  if (y1 >= H) y1 = H - 1;
  for (int y = y0; y <= y1; ++y) wave_row(db, y)[x] = c;
}

static void wave_clear(lv_draw_buf_t* db, uint16_t c) {
  const int W = (int)db->header.w, H = (int)db->header.h;
  for (int y = 0; y < H; ++y) {
    uint16_t* row = wave_row(db, y);
    for (int x = 0; x < W; ++x) row[x] = c;
  }
}

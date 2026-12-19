// board_host_sim.cpp - ports/board.h for the PC (plan 17 §5.10): RAM RGB565 framebuffer, a
// virtual millisecond tick, partial render mode with the device's draw buffer size, one pointer
// device read from hostsim::pointer() through the device's move filter. No window, no SDL.
#include <lvgl.h>

#include <stdlib.h>
#include <string.h>

#include <vector>

#include "board.h"
#include "host_sim.h"

namespace {
uint16_t s_w = 480, s_h = 272, s_diag = 109;
uint32_t s_now = 0;
std::vector<uint16_t> s_fb;
lv_color_t* s_draw_buf = nullptr;
size_t s_draw_bytes = 0;
uint64_t s_flushed_px = 0;
std::vector<hostsim::Area> s_areas;
lv_display_t* s_disp = nullptr;
lv_indev_t* s_indev = nullptr;
bool s_started = false;
bool s_fine = false;

int  s_px = 0, s_py = 0;
bool s_pressed = false;

uint32_t tick_cb() { return s_now; }

void flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
  const int w = lv_area_get_width(area);
  const int h = lv_area_get_height(area);
  const uint16_t* src = (const uint16_t*)px_map;
  for (int y = 0; y < h; ++y) {
    const int dy = area->y1 + y;
    if (dy < 0 || dy >= (int)s_h) continue;
    for (int x = 0; x < w; ++x) {
      const int dx = area->x1 + x;
      if (dx < 0 || dx >= (int)s_w) continue;
      s_fb[(size_t)dy * s_w + dx] = src[(size_t)y * w + x];
    }
  }
  s_flushed_px += (uint64_t)w * (uint64_t)h;
  s_areas.push_back({area->x1, area->y1, area->x2, area->y2});
  lv_display_flush_ready(disp);
}

// The device's move filter (display_jc4827w543.cpp my_touchpad_read), on the virtual clock.
void pointer_read(lv_indev_t* indev, lv_indev_data_t* data) {
  (void)indev;
  static uint32_t last_ms = 0;
  static lv_point_t last_pt{0, 0};
  static bool last_pressed = false;
  if (!s_pressed) {
    data->point = last_pt;
    data->state = LV_INDEV_STATE_RELEASED;
    last_pressed = false;
    return;
  }
  const lv_point_t pt{(lv_coord_t)s_px, (lv_coord_t)s_py};
  if (!s_fine && last_pressed && (s_now - last_ms) < 50) {
    const int dx = (int)pt.x - (int)last_pt.x;
    const int dy = (int)pt.y - (int)last_pt.y;
    if ((dx * dx + dy * dy) < 9) {
      data->point = last_pt;
      data->state = LV_INDEV_STATE_PRESSED;
      return;
    }
  }
  last_ms = s_now;
  last_pt = pt;
  last_pressed = true;
  data->point = pt;
  data->state = LV_INDEV_STATE_PRESSED;
}
}  // namespace

namespace hostsim {
void configure(uint16_t width, uint16_t height, uint16_t diag_mm) {
  s_w = width; s_h = height; s_diag = diag_mm;
}
void pointer(int x, int y, bool pressed) { s_px = x; s_py = y; s_pressed = pressed; }
void advance(uint32_t ms) { s_now += ms; }
uint32_t nowMs() { return s_now; }
const uint16_t* framebuffer() { return s_fb.data(); }
int width() { return s_w; }
int height() { return s_h; }
uint64_t flushedPixels() { return s_flushed_px; }
const std::vector<Area>& flushedAreas() { return s_areas; }
void resetFlushed() { s_flushed_px = 0; s_areas.clear(); }
size_t drawBufferBytes() { return s_draw_bytes; }
bool fineMoves() { return s_fine; }
}  // namespace hostsim

namespace board {
const BoardCaps& caps() {
  static BoardCaps c;
  c = BoardCaps{"host_sim", 3, 1, s_w, s_h, s_diag};
  return c;
}
const SignalPins& signalPins() {
  static const SignalPins p{-1, -1, -1, -1};
  return p;
}
const char* outputPinRefusal(int pin) { (void)pin; return "host_sim has no pins"; }

bool uiRuntimeStart() {
  if (s_started) return true;
  if (s_w == 0 || s_h == 0) return false;
  s_fb.assign((size_t)s_w * s_h, 0);
  lv_init();
  lv_tick_set_cb(tick_cb);
  s_draw_bytes = (size_t)s_w * 40 * sizeof(lv_color_t);
  s_draw_buf = (lv_color_t*)malloc(s_draw_bytes);
  if (!s_draw_buf) return false;
  s_disp = lv_display_create(s_w, s_h);
  lv_display_set_flush_cb(s_disp, flush_cb);
  lv_display_set_buffers(s_disp, s_draw_buf, NULL, (uint32_t)s_draw_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  s_indev = lv_indev_create();
  lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(s_indev, pointer_read);
  lv_indev_set_display(s_indev, s_disp);
  s_started = true;
  return true;
}
void uiRuntimePump() { lv_timer_handler(); }
bool uiRuntimeLock(uint32_t) { return true; }
void uiRuntimeUnlock() {}
void touchFineMoves(bool on) { s_fine = on; }
void* pixelAlloc(size_t bytes, PixelMem) { return malloc(bytes); }
void pixelFree(void* p) { free(p); }
}  // namespace board

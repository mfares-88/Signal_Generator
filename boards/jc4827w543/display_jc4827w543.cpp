// boards/jc4827w543/display_jc4827w543.cpp - the display adapter of the Guition JC4827W543
// (cycle 16, plan 16 §6.9, D4; contract ports/board.h "UI runtime group").
//
// This board owns the LVGL runtime: the NV3041A QSPI panel (Arduino_GFX), the backlight, the
// GT911 touch controller, the LVGL tick, the draw buffer, the display and the pointer input
// device. The UI library (lib/ui_lvgl) only builds screens on LVGL's default display, pumps
// through board::uiRuntimePump() and brackets its LVGL calls with uiRuntimeLock/Unlock.
//
// LOCKED (AGENTS.md section 4): the panel, touch and bring-up code below was verified on the
// bench up to cycle 15 and was moved here verbatim from lib/ui_lvgl/ui_lvgl.cpp at 010f615:
//   - the constants of :54-66 (all but kArcReverse, which stays in the UI), touchController
//     (:81), the move-filter flag (:217-220), the display state (:223-229, without
//     s_lvgl_ready, which stays in the UI), my_print, millis_cb, my_disp_flush,
//     my_touchpad_read and pick_display_rotation (:348-413), moved whole;
//   - uiRuntimeStart() is the body of ui_init from gfx->begin() (:1030) through
//     lv_indev_set_display (:1089), statement for statement in the same order, with one
//     statement added after touchController.setResolution: the BoardCaps size check of §6.9.
// Proof: acceptance.sh U5.9 compares the 010f615 panel and touch statements with this file.
//
// PINS_JC4827W543.h defines the objects `bus` and `gfx` (not only declarations), so exactly
// one translation unit of the image may include it: this one (plan 16 F3).

#include <lvgl.h>

#include <Arduino.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <Arduino_GFX_Library.h>
#include <PINS_JC4827W543.h>
#include "TAMC_GT911.h"

#include "board.h"

// Touch controller configuration (GT911)
static constexpr uint8_t  kTouchSda = I2C_SDA;
static constexpr uint8_t  kTouchScl = I2C_SCL;
static constexpr uint8_t  kTouchInt = TOUCH_INT;
static constexpr uint8_t  kTouchRst = TOUCH_RES;
static constexpr uint16_t kPanelWidth = 480;
static constexpr uint16_t kPanelHeight = 272;
// Hardcoded landscape rotation. If touch and visuals are mirrored, swap to
// ROTATION_NORMAL or ROTATION_LEFT / ROTATION_RIGHT.
static constexpr auto    kTouchRotation = ROTATION_INVERTED;
static constexpr uint8_t  kDisplayRotation = 0;
static constexpr uint16_t kTouchWidth = kPanelWidth;
static constexpr uint16_t kTouchHeight = kPanelHeight;

TAMC_GT911 touchController(kTouchSda, kTouchScl, kTouchInt, kTouchRst, kTouchWidth, kTouchHeight);

// SLOW-PAN FIX (E-wave-6): set true while the WAVE page is open so
// my_touchpad_read skips its <3px/50ms move-coalescing — slow drags then
// report a real vector and can pan. False elsewhere (arc coalescing stays).
static bool     s_wave_drag_coalesce_off = false;


// ---- LVGL display state ----
static lv_display_t* s_disp = nullptr;
static lv_indev_t* s_indev = nullptr;
static lv_color_t* s_draw_buf = nullptr;
static uint32_t s_draw_buf_px = 0;
static uint32_t s_screen_w = 480;
static uint32_t s_screen_h = 272;

// ---- LVGL callbacks ----
static void my_print(lv_log_level_t level, const char* buf) {
  LV_UNUSED(level);
  Serial.println(buf);
  Serial.flush();
}

static uint32_t millis_cb(void) {
  return millis();
}

static void my_disp_flush(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
  uint32_t w = lv_area_get_width(area);
  uint32_t h = lv_area_get_height(area);

  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t*)px_map, w, h);
  lv_disp_flush_ready(disp);
}

static void my_touchpad_read(lv_indev_t* indev, lv_indev_data_t* data) {
  LV_UNUSED(indev);

  static uint32_t last_ms = 0;
  static lv_point_t last_pt{0, 0};
  static bool last_pressed = false;

  const uint32_t now_ms = millis();

  touchController.read();
  const bool pressed = (touchController.isTouched && touchController.touches > 0);
  if (!pressed) {
    data->state = LV_INDEV_STATE_RELEASED;
    last_pressed = false;
    return;
  }

  const lv_point_t pt{(lv_coord_t)touchController.points[0].x, (lv_coord_t)touchController.points[0].y};

  // Slow-drag suppression: coalesce sub-3px moves within 50ms by reporting the
  // stale point (keeps the RPM arc from jittering). SKIP this on the WAVE page
  // (s_wave_drag_coalesce_off) so slow fine drags report a real vector and pan
  // (E-wave-6 / plan §10 budget MAJOR fix).
  if (!s_wave_drag_coalesce_off && last_pressed && (now_ms - last_ms) < 50) {
    const int dx = (int)pt.x - (int)last_pt.x;
    const int dy = (int)pt.y - (int)last_pt.y;
    if ((dx * dx + dy * dy) < 9) {
      data->point = last_pt;
      data->state = LV_INDEV_STATE_PRESSED;
      return;
    }
  }

  last_ms = now_ms;
  last_pt = pt;
  last_pressed = true;

  data->point = pt;
  data->state = LV_INDEV_STATE_PRESSED;
}


static uint8_t pick_display_rotation() {
  gfx->setRotation(kDisplayRotation);
  return kDisplayRotation;
}

namespace board {

bool uiRuntimeStart() {
  if (!gfx->begin()) {
    Serial.println("gfx->begin() failed!");
    return false;
  }

  const uint8_t chosen_rotation = pick_display_rotation();

  pinMode(GFX_BL, OUTPUT);
  digitalWrite(GFX_BL, HIGH);
  gfx->setRotation(chosen_rotation);
  gfx->fillScreen(RGB565_BLACK);

  Wire.begin(kTouchSda, kTouchScl);
  touchController.begin();
  touchController.setRotation(kTouchRotation);

  Serial.printf("[ui] display rotation=%u width=%d height=%d touch_rotation=%d\n",
                (unsigned)chosen_rotation,
                (int)gfx->width(), (int)gfx->height(),
                (int)kTouchRotation);

  lv_init();
  lv_tick_set_cb(millis_cb);

#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print);
#endif

  s_screen_w = gfx->width();
  s_screen_h = gfx->height();
  touchController.setResolution(s_screen_w, s_screen_h);
  // Plan 16 §6.9: LVGL and the touch take their size from the panel, as before; BoardCaps only
  // selects the UI class. A different size is reported once and the start continues.
  if (s_screen_w != caps().display_width || s_screen_h != caps().display_height) {
    Serial.printf("[board] display size differs from BoardCaps\n");
  }

  const uint8_t row_candidates[] = {40, 20, 10, 5};
  s_draw_buf = nullptr;
  size_t buf_bytes = 0;

  for (uint8_t i = 0; i < sizeof(row_candidates); ++i) {
    s_draw_buf_px = s_screen_w * row_candidates[i];
    buf_bytes = s_draw_buf_px * sizeof(lv_color_t);

    s_draw_buf = static_cast<lv_color_t*>(heap_caps_malloc(buf_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!s_draw_buf) {
      s_draw_buf = static_cast<lv_color_t*>(heap_caps_malloc(buf_bytes, MALLOC_CAP_8BIT));
    }
    if (s_draw_buf) break;
  }

  if (!s_draw_buf) {
    Serial.println("LVGL draw buffer alloc failed!");
    return false;
  }

  s_disp = lv_display_create(s_screen_w, s_screen_h);
  lv_display_set_flush_cb(s_disp, my_disp_flush);
  lv_display_set_buffers(s_disp, s_draw_buf, NULL, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

  s_indev = lv_indev_create();
  lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(s_indev, my_touchpad_read);
  lv_indev_set_display(s_indev, s_disp);

  return true;
}

void uiRuntimePump() {
  lv_timer_handler();
}

// LVGL runs in the caller's task on this board (uiRuntimePump): there is no graphics task to
// exclude, so the lock is free and always obtained.
bool uiRuntimeLock(uint32_t timeout_ms) {
  (void)timeout_ms;
  return true;
}

void uiRuntimeUnlock() {}

// true while a view needs every move (the WAVE page pans with slow drags); false keeps the
// <3px/50ms move filter of my_touchpad_read that steadies the RPM arc.
void touchFineMoves(bool on) {
  s_wave_drag_coalesce_off = on;
}

void* pixelAlloc(size_t bytes, PixelMem where) {
  switch (where) {
    case PixelMem::Internal:
      return heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    case PixelMem::Any:
      return heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
    case PixelMem::External:
      return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  return nullptr;
}

void pixelFree(void* p) {
  heap_caps_free(p);   // nullptr is allowed (esp_heap_caps.h)
}

}  // namespace board

// boards/waveshare_p4_10in/display_waveshare_p4_10in.cpp - the UI runtime group of ports/board.h for
// the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 (cycle 21, plan 21 §6.3, D6, D7, D9, I18).
//
// Display path = the cycle-19 spike's (gate U passed 2026-12-17): esp_lvgl_port 2.7.2, partial mode,
// software rotation, three internal DMA buffers of B bytes (two draw buffers and the rotation
// buffer), own touch read callback (p4_hw.c). LVGL runs in the port's task taskLVGL: core 0,
// priority 1 (the main task's, so priority inheritance on the port lock lifts nothing), 16,384 B.
//
// Start hold (D7, ports/board.h): uiRuntimeStart() returns true with the port lock held by the
// caller; the first uiRuntimePump() releases it once. Failure exits:
//   step 1 (panel)      no lock taken, no display exists                 -> false
//   step 4 (pre-flight) lock released, no display was added              -> false
//   step 6 (port check) the port took its error path (F26) and returned a display whose context
//                       it freed: the lock is KEPT FOR EVER (I18), so taskLVGL never flushes
//                       through freed memory; the UI is off, everything else runs -> false.
//                       Accepted limit (gate V): on that path esp_lvgl_port 2.7.2 itself has
//                       already written into the freed context before returning
//                       (lvgl_port_add_disp_dsi after lvgl_port_add_disp_priv); this file cannot
//                       undo that library write. The pre-flight of step 4 is the guard that makes
//                       the path unreachable short of another task taking tens of KB at that moment.
// Every driver interrupt of the display, DMA2D and touch is created on core 0 (step 1 runs in a
// core-0 task through runOnCore, D8, I10).
//
// APIs checked against the vendored sources (idf/managed_components, ESP-IDF v6.0.2, 2026-12-17):
//   lvgl_port_cfg_t, lvgl_port_init, lvgl_port_lock (0 = wait for ever, esp_lvgl_port.c:146),
//   lvgl_port_unlock                       espressif__esp_lvgl_port 2.7.2 include/esp_lvgl_port.h
//   lvgl_port_display_cfg_t, lvgl_port_display_dsi_cfg_t, lvgl_port_add_disp_dsi
//                                          include/esp_lvgl_port_disp.h:44-116; buffer allocation
//                                          src/lvgl9/esp_lvgl_port_disp.c:318-335, 350-356, 440-442
//   lv_display_set_rotation, lv_display_get_default, lv_display_get_horizontal/vertical_resolution,
//   lv_indev_create, lv_indev_set_type, lv_indev_set_read_cb, lv_indev_set_display   lvgl__lvgl 9.2.2
//   heap_caps_aligned_alloc, heap_caps_malloc, heap_caps_free, heap_caps_get_free_size  heap/include/esp_heap_caps.h
//   (the PSRAM heap of the P4 has no MALLOC_CAP_DMA, heap/port/esp32p4/memory_layout.c:68, so the
//   port's DMA buffers and this file's pre-flight are internal RAM)
//   nvs_open, nvs_get_u16, nvs_set_u16, nvs_commit, nvs_close   nvs_flash/include/nvs.h:165-611
#include "board.h"
#include "p4_rotation.h"

#include <stdint.h>
#include <stdio.h>

#include "core_run.h"
#include "esp_heap_caps.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nvs.h"
#include "p4_bench.h"
#include "p4_hw.h"
#include "p4_pins.h"
#include "sdkconfig.h"

namespace {

// ---- draw buffers (§6.3 step 4; one constant B for the pre-flight, the port and the check) ----
constexpr uint32_t kNormalDrawLines = 32;   // spike LCD_DRAW_LINES (outcome 19 §8.5)
constexpr uint32_t kDrawLines =
    (CONFIG_SG_FAULT_DRAW_LINES > 0) ? static_cast<uint32_t>(CONFIG_SG_FAULT_DRAW_LINES) : kNormalDrawLines;
constexpr uint32_t kBytesPerPixel = LCD_BITS_PER_PIXEL / 8;
constexpr uint32_t kBufPixels = static_cast<uint32_t>(LCD_V_RES) * kDrawLines;   // lines of the long side
constexpr uint32_t kBufBytes = kBufPixels * kBytesPerPixel;                         // B
constexpr uint32_t kPreflightMargin = 4096;
constexpr uint32_t kDmaCaps = MALLOC_CAP_DMA;   // the port's buff_caps for flags.buff_dma
constexpr size_t kPortCheckBytes = static_cast<size_t>(2) * kBufBytes;   // step 6 (see there)

// ---- graphics task (D6) ----
constexpr int kLvglCore = 0;
constexpr int kLvglPriority = 1;
constexpr int kLvglStack = 16384;
constexpr int kSetupCore = 0;
constexpr uint32_t kSetupStack = 8192;

// ---- rotation (D9) ----
constexpr const char* kNvsNs = "board";
constexpr const char* kNvsRot = "rot";

// Written by uiRuntimeStart() (the main task); read by the same task, and by p4RotationSet after
// s_started was set (the bench task is created after the true return).
lv_display_t* s_disp = nullptr;
bool s_started = false;   // step 7 reached
bool s_hold = false;      // the start hold is still to be released by uiRuntimePump()
uint16_t s_rot = 0;       // applied rotation after step 7 (written under the port lock by the setter)

struct HwResult {
  esp_err_t bl;
  esp_err_t panel;
  esp_err_t touch;
  uint8_t touch_addr;
  esp_lcd_panel_io_handle_t io;
  esp_lcd_panel_handle_t panel_handle;
};

// Step 1, on core 0: backlight (off), panel, backlight on, touch.
void hwStart(void* p) {
  HwResult* r = static_cast<HwResult*>(p);
  r->bl = p4_backlight_start();
  r->panel = p4_panel_start(&r->io, &r->panel_handle);
  if (r->bl == ESP_OK && r->panel == ESP_OK) {
    r->bl = p4_backlight_on();
  }
  r->touch = p4_touch_start(&r->touch_addr);
}

bool validRot(uint16_t deg) { return deg == 90 || deg == 270; }

lv_display_rotation_t lvRot(uint16_t deg) {
  return deg == 270 ? LV_DISPLAY_ROTATION_270 : LV_DISPLAY_ROTATION_90;
}

// NVS board/rot; false when absent, invalid or NVS is not started.
bool readRot(uint16_t* out) {
  nvs_handle_t h;
  if (nvs_open(kNvsNs, NVS_READONLY, &h) != ESP_OK) return false;
  uint16_t v = 0;
  const bool ok = nvs_get_u16(h, kNvsRot, &v) == ESP_OK && validRot(v);
  nvs_close(h);
  if (ok) *out = v;
  return ok;
}

bool writeRot(uint16_t deg) {
  nvs_handle_t h;
  if (nvs_open(kNvsNs, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_u16(h, kNvsRot, deg) == ESP_OK;
  ok = ok && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

// Same calls, caps and order as the port (esp_lvgl_port_disp.c: two aligned draw buffers, then the
// rotation buffer), each B + margin bytes, freed again (freed blocks coalesce).
bool preflight() {
  const size_t n = kBufBytes + kPreflightMargin;
  void* b1 = heap_caps_aligned_alloc(CONFIG_LV_DRAW_BUF_ALIGN, n, kDmaCaps);
  void* b2 = heap_caps_aligned_alloc(CONFIG_LV_DRAW_BUF_ALIGN, n, kDmaCaps);
  void* b3 = heap_caps_malloc(n, kDmaCaps);
  const bool ok = b1 != nullptr && b2 != nullptr && b3 != nullptr;
  heap_caps_free(b3);
  heap_caps_free(b2);
  heap_caps_free(b1);
  return ok;
}

void printLine(const char* display, const HwResult& hw, int w, int h, uint16_t rot,
               bool from_nvs, bool bufs_fit, const char* reason) {
  printf("[board] display=%s touch=%s bl=%s res=%dx%d rot=%u src=%s touch_addr=0x%02X bufs_fit=%d",
         display, hw.touch == ESP_OK ? "ok" : "absent", hw.bl == ESP_OK ? "on" : "fail", w, h,
         static_cast<unsigned>(rot), from_nvs ? "nvs" : "default",
         static_cast<unsigned>(hw.touch == ESP_OK ? hw.touch_addr : 0), bufs_fit ? 1 : 0);
  if (reason != nullptr) printf(" reason=%s", reason);
  printf("\n");
  fflush(stdout);
}

}  // namespace

namespace board {

bool uiRuntimeStart() {
  if (s_started) return true;
  HwResult hw{};
  hw.bl = ESP_FAIL;
  hw.panel = ESP_FAIL;
  hw.touch = ESP_FAIL;

  uint16_t rot = static_cast<uint16_t>(CONFIG_SG_ROTATION_DEFAULT);
  const bool from_nvs = readRot(&rot);
  if (!validRot(rot)) rot = 90;
  const int lw = LCD_V_RES;   // landscape: the long side is the width
  const int lh = LCD_H_RES;

  // Step 1: drivers on core 0. No lock is held and no display exists.
  if (!runOnCore(kSetupCore, hwStart, &hw, kSetupStack) || hw.panel != ESP_OK) {
    printLine("fail", hw, lw, lh, rot, from_nvs, false, "panel");
    return false;
  }

  // Step 2: the port and its task (core 0, priority 1, 16 KiB).
  lvgl_port_cfg_t pc = ESP_LVGL_PORT_INIT_CONFIG();
  pc.task_priority = kLvglPriority;
  pc.task_stack = kLvglStack;
  pc.task_affinity = kLvglCore;
  if (lvgl_port_init(&pc) != ESP_OK) {
    printLine("fail", hw, lw, lh, rot, from_nvs, false, "port_init");
    return false;
  }

  // Step 3: the start hold. lvgl_port_lock(0) waits for ever; nothing else holds the lock yet.
  (void)lvgl_port_lock(0);

  // Step 4: pre-flight.
  if (!preflight()) {
    lvgl_port_unlock();   // no display was added: the graphics task never touches LVGL objects
    printLine("fail", hw, lw, lh, rot, from_nvs, false, "bufs");
    return false;
  }

  // Step 5: add the display.
  lvgl_port_display_cfg_t dc = {};
  dc.io_handle = hw.io;
  dc.panel_handle = hw.panel_handle;
  dc.buffer_size = kBufPixels;
  dc.double_buffer = true;
  dc.hres = LCD_H_RES;
  dc.vres = LCD_V_RES;
  dc.monochrome = false;
  dc.color_format = LV_COLOR_FORMAT_RGB565;
  dc.flags.buff_dma = 1;
  dc.flags.buff_spiram = 0;
  dc.flags.sw_rotate = 1;
  dc.flags.swap_bytes = LCD_SWAP_BYTES;
  dc.flags.full_refresh = 0;
  dc.flags.direct_mode = 0;
  lvgl_port_display_dsi_cfg_t dsi = {};
  dsi.flags.avoid_tearing = 0;

  const size_t f0 = heap_caps_get_free_size(kDmaCaps | MALLOC_CAP_INTERNAL);
  lv_display_t* disp = lvgl_port_add_disp_dsi(&dc, &dsi);
  const size_t f1 = heap_caps_get_free_size(kDmaCaps | MALLOC_CAP_INTERNAL);

  // Step 6: port check (F26). On failure the lock is never released (I18).
  // The port allocates 3 x B of internal DMA RAM on success (two draw buffers and the rotation
  // buffer) and frees every block it took on each of its error paths (esp_lvgl_port_disp.c:448-470),
  // so the drop is >= 3 x B on success and below B (its own small context) on failure. The check
  // is placed at 2 x B, half-way, not at 3 x B: f0 and f1 are global free sizes, and another task
  // freeing internal DMA RAM between the two reads (a reclaimed task stack, a driver buffer) must not
  // turn a valid display into a false port_alloc failure; a concurrent free or allocation of a
  // whole buffer B (81,920 B) in that window would be needed to move the result across.
  if (disp == nullptr || f0 < f1 || (f0 - f1) < kPortCheckBytes) {
    printLine("fail", hw, lw, lh, rot, from_nvs, true, "port_alloc");
    return false;
  }

  // Step 7: rotation, pointer device, resolution check. Lock still held.
  lv_display_set_rotation(disp, lvRot(rot));
  if (hw.touch == ESP_OK) {
    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, p4_touch_read_cb);
    lv_indev_set_display(indev, disp);
  }
  lv_display_t* def = lv_display_get_default();
  const int w = static_cast<int>(lv_display_get_horizontal_resolution(def));
  const int h = static_cast<int>(lv_display_get_vertical_resolution(def));
  const BoardCaps& bc = caps();
  if (def != disp || w != bc.display_width || h != bc.display_height) {
    // The display exists and its buffers are valid: release the hold so the port keeps running,
    // but tell the caller that the UI must not start.
    lvgl_port_unlock();
    printLine("fail", hw, w, h, rot, from_nvs, true, "resolution");
    return false;
  }

  s_disp = disp;
  s_rot = rot;
  s_hold = true;
  s_started = true;
  printLine("ok", hw, w, h, rot, from_nvs, true, nullptr);
#if CONFIG_SG_BENCH
  // Bench image only (D18): the board task sgbench, created after the true return path only.
  if (!p4BenchStart()) printf("[bench] board task not created\n");
#endif
  return true;
}

void uiRuntimePump() {
  if (s_hold) {
    s_hold = false;
    lvgl_port_unlock();   // ends the start hold (D7); the port's task runs LVGL from here on
  }
}

bool uiRuntimeLock(uint32_t timeout_ms) {
  if (!s_started) return false;
  // timeout_ms 0 (ports/board.h: "one attempt, no wait"): esp_lvgl_port 2.7.2 has no try-lock and
  // does not expose its mutex (include/esp_lvgl_port.h:86-157); lvgl_port_lock(0) waits for ever
  // and lvgl_port_lock(n > 0) waits pdMS_TO_TICKS(n), at least one tick at FREERTOS_HZ 1000
  // (src/lvgl9/esp_lvgl_port.c:142-147). So 0 maps to 1: one attempt that may wait until the next
  // tick, at most 1 ms. On this board the board.h text holds only to that bound (reported for a
  // ruling); no caller passes 0 (lib/ui_lvgl/ui_shell.cpp:334 passes 20).
  return lvgl_port_lock(timeout_ms == 0 ? 1 : timeout_ms);
}

void uiRuntimeUnlock() {
  if (s_started) lvgl_port_unlock();
}

// No move filter on this board.
void touchFineMoves(bool on) { (void)on; }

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

void pixelFree(void* p) { heap_caps_free(p); }

}  // namespace board

// ---- board-private (p4_rotation.h) ------------------------------------------------------------
bool p4RotationSet(uint16_t deg) {
  if (!s_started || !validRot(deg)) return false;
  if (!lvgl_port_lock(0)) return false;
  lv_display_set_rotation(s_disp, lvRot(deg));
  s_rot = deg;
  lvgl_port_unlock();
  return writeRot(deg);
}

lv_display_t* p4Display() { return s_started ? s_disp : nullptr; }

uint16_t p4RotationGet() { return s_started ? s_rot : 0; }

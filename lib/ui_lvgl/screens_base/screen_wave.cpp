// WAVE page (plan 16 §6.7): 3-lane live scope on a PSRAM canvas, full-screen overlay opened from
// the ADVANCED list. Moved from the single-file UI.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include "AppBus.h"
#include "PatternLibrary.h"
#include "board.h"

namespace uiint {

// Page-local live RPM arc for WAVE (Decision 14).
static lv_obj_t* arc_wave_live = nullptr;
static lv_timer_t* tmr_wave_live = nullptr;
// M7: waveform canvas.
static lv_obj_t*   overlay_wave   = nullptr;
static lv_obj_t*   canvas_wave    = nullptr;
static lv_color_t* canvas_wave_buf = nullptr;
static lv_timer_t* tmr_wave        = nullptr;

// Q24.8 continuous view model (E-wave-1, Decision 9b). All slot-space
// quantities are in 1/256-slot fixed point; 256 == 1.0 slot.
//   s_wave_zoom_x256 : 256 == 1.0x == full-fit; clamp [256, 256*32].
//   s_wave_panL_x256 : left edge in 1/256-slot units; clamp [0, full-visible].
static int      s_wave_zoom_x256    = 256;       // 256 == 1.0x (full-fit)
static long     s_wave_panL_x256    = 0;         // left edge, 1/256-slot units
static bool     s_wave_paused       = false;     // PAUSE freezes cursor only
static uint16_t s_wave_frozen_cursor = 0;        // cursor slot captured on pause
static bool     s_wave_dirty        = true;      // input cbs set; timer renders
static uint8_t  s_wave_lane_mask    = 0x07;      // bit0..2: lane visibility

static void on_wave_back(lv_event_t* e);
static void on_wave_live_tick(lv_timer_t* t);
static void close_wave_panel(lv_event_t* e);
static void on_wave_tick(lv_timer_t* t);

// =====================================================
// M7 — Waveform canvas
// =====================================================

// Active table access (D11): the WAVE view draws from its own copy of the
// table the engine plays, fetched through app_bus::readActiveTable() when the
// published sequence differs from the one the copy was taken at. The copy
// buffer lives with the canvas (PSRAM); s_wave_table_seq is reset to 0 at the
// allocation and at the free, so a reopened view always copies. No table
// published yet -> built-in 0, constant data.
static constexpr size_t kWaveTableCap = 4096;
static uint8_t* s_wave_table_buf = nullptr;
static uint32_t s_wave_table_seq = 0;
static uint16_t s_wave_copy_slots = 0;

struct WaveSrc { const uint8_t* table; uint16_t slot_count; };

static WaveSrc wave_source() {
  app::TableInfo info{};
  if (s_wave_table_buf) {
    if (app_bus::readActiveTable(s_wave_table_seq, &info, s_wave_table_buf, kWaveTableCap)) {
      s_wave_table_seq = info.seq;
      s_wave_copy_slots = info.slot_count > kWaveTableCap ? (uint16_t)kWaveTableCap : info.slot_count;
    }
    if (info.valid && s_wave_table_seq == info.seq) return WaveSrc{s_wave_table_buf, s_wave_copy_slots};
  }
  const PatternRef* b0 = PatternLibrary::builtinByIndex(0);
  if (!b0) return WaveSrc{nullptr, 0};
  return WaveSrc{b0->table, b0->slot_count};
}

static uint16_t wave_edge() {
  app::Live lv_live{};
  app_bus::readLive(&lv_live);
  return lv_live.edge;
}

// ---- Bounded direct-to-canvas pixel helpers (R4) ----
//
// These write RGB565 (LV_COLOR_FORMAT_NATIVE at LV_COLOR_DEPTH 16) straight
// into the canvas draw buffer — ZERO lv_draw_* task allocation, so nothing
// can exhaust the 64 KB LVGL pool the way the old lv_draw_line path did.
//
// CRITICAL: all clamps are against the draw-buf header (db->header.w/h) and
// the row stride is db->header.stride which is in BYTES — never lv_obj
// geometry, never a hardcoded w*2. lv_canvas_set_buffer() sizes data to
// exactly stride*h with no slack, so out-of-range clamping is mandatory.

static inline uint16_t* wave_row(lv_draw_buf_t* db, int y) {
  return (uint16_t*)(db->data + (uint32_t)y * db->header.stride);
}

// Horizontal run [x0..x1] on row y, color c.
static void wave_hfill(lv_draw_buf_t* db, int y, int x0, int x1, uint16_t c) {
  const int W = (int)db->header.w, H = (int)db->header.h;
  if (y < 0 || y >= H) return;
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (x0 < 0) x0 = 0;
  if (x1 >= W) x1 = W - 1;
  uint16_t* row = wave_row(db, y);
  for (int x = x0; x <= x1; ++x) row[x] = c;
}

// Vertical run [y0..y1] on column x, color c.
static void wave_vfill(lv_draw_buf_t* db, int x, int y0, int y1, uint16_t c) {
  const int W = (int)db->header.w, H = (int)db->header.h;
  if (x < 0 || x >= W) return;
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (y0 < 0) y0 = 0;
  if (y1 >= H) y1 = H - 1;
  for (int y = y0; y <= y1; ++y) wave_row(db, y)[x] = c;
}

// Fill the whole buffer with color c.
static void wave_clear(lv_draw_buf_t* db, uint16_t c) {
  const int W = (int)db->header.w, H = (int)db->header.h;
  for (int y = 0; y < H; ++y) {
    uint16_t* row = wave_row(db, y);
    for (int x = 0; x < W; ++x) row[x] = c;
  }
}

static void on_wave_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  if (!canvas_wave) return;
  // Single render path (E-wave-8): input cbs (zoom/pan/pause) set s_wave_dirty.
  // When paused the image is static, so only redraw on an explicit dirty;
  // when running the cursor advances every tick, so always redraw and clear
  // the flag. Bounded cost either way (w cols x 3 lanes, all clamped).
  if (s_wave_paused && !s_wave_dirty) return;
  s_wave_dirty = false;
  lv_draw_buf_t* db = lv_canvas_get_draw_buf(canvas_wave);
  if (!db || !db->data) return;
  const WaveSrc p = wave_source();
  if (!p.table || p.slot_count == 0) return;

  const int w = (int)db->header.w;
  const int h = (int)db->header.h;
  if (w <= 0 || h <= 0) return;
  if (db->header.cf != LV_COLOR_FORMAT_NATIVE) return;  // RGB565 only

  // Pre-pack colors once (lv_color_to_u16 takes an lv_color_t struct, so the
  // hex literals must go through lv_color_hex first).
  const uint16_t bg_c = lv_color_to_u16(lv_color_hex(0x0B1020));
  const uint16_t lane_c[3] = {
    lv_color_to_u16(lv_color_hex(0x00E5FF)),
    lv_color_to_u16(lv_color_hex(0xFFB020)),
    lv_color_to_u16(lv_color_hex(0x7CFFB0)),
  };
  const uint16_t cursor_c = lv_color_to_u16(lv_color_hex(0xFF4060));
  const uint8_t lane_bits[3] = { 0x01, 0x02, 0x04 };

  wave_clear(db, bg_c);

  const int lane_h = h / 3;
  // Clamp slot_count to the DSL cap (4096). slot_count is uint16_t so it can
  // legally exceed the cap; the int64_t products below are sized for the cap.
  int slot_count = (int)p.slot_count;
  if (slot_count > 4096) slot_count = 4096;
  if (slot_count <= 0) { lv_obj_invalidate(canvas_wave); return; }

  // Unified column->slot map (E-wave-3). All slot-space math in 1/256-slot
  // fixed point; int64_t guards slot_count*256*256 and x*visible products
  // (ESP32 int==long==32-bit). At zoom=256 (1.0x) visible==slot_count<<8 so
  // the full wheel fills the full width for all 3 lanes (Ref5a).
  const int zoom = (s_wave_zoom_x256 >= 256 ? s_wave_zoom_x256 : 256);
  const long long full     = (long long)slot_count << 8;       // total span, x256
  long long visible        = (long long)slot_count * 256 * 256 / zoom;  // x256
  if (visible < 1) visible = 1;
  if (visible > full) visible = full;
  long long left = s_wave_panL_x256;
  const long long max_left = full - visible;
  if (left < 0) left = 0;
  if (left > max_left) left = max_left;
  if (visible >= full) left = 0;
  // Persist the clamped pan so input cbs and the cursor share one window.
  s_wave_panL_x256 = (long)left;

  for (int lane = 0; lane < 3; ++lane) {
    if (!(s_wave_lane_mask & lane_bits[lane])) continue;
    const uint16_t c = lane_c[lane];
    const int y_lo = lane * lane_h + lane_h - 4;   // logic LOW row
    const int y_hi = lane * lane_h + 4;            // logic HIGH row
    int prev_y = y_lo;

    for (int x = 0; x < w; ++x) {
      // Map this column to a slot range [s0..s1] via the unified window.
      int s0 = (int)((left + (long long)x       * visible / w) >> 8);
      int s1 = (int)((left + (long long)(x + 1) * visible / w) >> 8) - 1;
      if (s1 < s0) s1 = s0;
      if (s0 < 0) s0 = 0;
      if (s0 >= slot_count) break;
      if (s1 >= slot_count) s1 = slot_count - 1;

      // Envelope over the slot range: any HIGH / any LOW.
      bool any_hi = false, any_lo = false;
      for (int s = s0; s <= s1; ++s) {
        if (p.table[s] & lane_bits[lane]) any_hi = true;
        else any_lo = true;
        if (any_hi && any_lo) break;
      }
      const int y = any_hi ? y_hi : y_lo;

      // 2 px vertical edge on level change.
      if (x > 0 && y != prev_y) {
        wave_vfill(db, x,     prev_y, y, c);
        wave_vfill(db, x + 1, prev_y, y, c);
      }
      // 2 px horizontal level for this column.
      wave_hfill(db, y,     x, x, c);
      wave_hfill(db, y + 1, x, x, c);
      // Sub-pixel toggling within the range: draw the full envelope.
      if (any_hi && any_lo) {
        wave_vfill(db, x, y_hi, y_lo, c);
      }
      prev_y = y;
    }
  }

  // Cursor — 1 px, through the same window (E-wave-4). When paused it sticks at
  // the frozen slot; lanes are always static-from-table.
  const uint16_t cur = s_wave_paused ? s_wave_frozen_cursor : wave_edge();
  if (cur < slot_count) {
    const long long cur_x256 = (long long)cur << 8;
    if (cur_x256 >= left && cur_x256 < left + visible) {
      int cx = (int)(((cur_x256 - left) * w) / visible);
      if (cx < 0) cx = 0;
      if (cx > w - 1) cx = w - 1;
      wave_vfill(db, cx, 0, h - 1, cursor_c);
    }
  }

  lv_obj_invalidate(canvas_wave);
}

// Container that hosts the full-width canvas (NO h-padding so the canvas
// can anchor at x=0 with width == full page content width — Decision 9).
// E-core builds this chrome; E-wave fills the renderer/zoom/pan/pause.
static lv_obj_t* wave_canvas_cont = nullptr;

// ZOOM+/ZOOM-/PAUSE + drag-pan handlers (E-wave-5/6/7). All of these ONLY
// mutate the view-model state and set s_wave_dirty; the 50 ms wave timer is the
// sole render path (E-wave-8) so cost stays bounded and allocation-free.
static lv_obj_t* btn_wave_pause_lbl = nullptr;  // PAUSE/PLAY relabel target

// Helper: current visible span (x256) for the active pattern at the current
// zoom. Returns 0 when no pattern (callers treat that as "no-op").
static long long wave_visible_x256() {
  const WaveSrc p = wave_source();
  if (!p.table || p.slot_count == 0) return 0;
  int slot_count = (int)p.slot_count;
  if (slot_count > 4096) slot_count = 4096;
  const int zoom = (s_wave_zoom_x256 >= 256 ? s_wave_zoom_x256 : 256);
  const long long full = (long long)slot_count << 8;
  long long visible = (long long)slot_count * 256 * 256 / zoom;
  if (visible < 1) visible = 1;
  if (visible > full) visible = full;
  return visible;
}

// Center-anchored zoom (E-wave-5): keep the view center fixed, clamp pan.
static void wave_zoom_by(int new_zoom_x256) {
  const WaveSrc p = wave_source();
  if (!p.table || p.slot_count == 0) return;
  int slot_count = (int)p.slot_count;
  if (slot_count > 4096) slot_count = 4096;
  if (new_zoom_x256 < 256)        new_zoom_x256 = 256;
  if (new_zoom_x256 > 256 * 32)   new_zoom_x256 = 256 * 32;

  const long long full = (long long)slot_count << 8;
  // Center of the CURRENT window.
  long long vis_old = (long long)slot_count * 256 * 256 / s_wave_zoom_x256;
  if (vis_old < 1) vis_old = 1;
  if (vis_old > full) vis_old = full;
  const long long center = (long long)s_wave_panL_x256 + vis_old / 2;

  // New window centered on that point.
  long long vis_new = (long long)slot_count * 256 * 256 / new_zoom_x256;
  if (vis_new < 1) vis_new = 1;
  if (vis_new > full) vis_new = full;
  long long left = center - vis_new / 2;
  const long long max_left = full - vis_new;
  if (left < 0) left = 0;
  if (left > max_left) left = max_left;
  if (vis_new >= full) left = 0;   // snapped to full-fit

  s_wave_zoom_x256 = new_zoom_x256;
  s_wave_panL_x256 = (long)left;
  s_wave_dirty = true;
}

static void on_wave_zoom_in(lv_event_t* e) {
  LV_UNUSED(e);
  wave_zoom_by(s_wave_zoom_x256 * 2);   // wave_zoom_by caps at 256*32
}
static void on_wave_zoom_out(lv_event_t* e) {
  LV_UNUSED(e);
  wave_zoom_by(s_wave_zoom_x256 / 2);   // wave_zoom_by floors at 256 (full-fit)
}

// PAUSE/PLAY (E-wave-7): freezes ONLY the cursor; lanes stay static-from-table,
// backend keeps running. Relabel the button and request a redraw.
static void on_wave_pause(lv_event_t* e) {
  LV_UNUSED(e);
  s_wave_paused = !s_wave_paused;
  if (s_wave_paused) s_wave_frozen_cursor = wave_edge();
  if (btn_wave_pause_lbl) lv_label_set_text(btn_wave_pause_lbl, s_wave_paused ? "PLAY" : "PAUSE");
  s_wave_dirty = true;
}

// Drag-to-pan (E-wave-6): single-finger horizontal drag on the canvas. No-op at
// full-fit (visible >= full). Hard-clamp pan (no rubber-band).
static void on_wave_drag(lv_event_t* e) {
  LV_UNUSED(e);
  if (!canvas_wave) return;
  lv_draw_buf_t* db = lv_canvas_get_draw_buf(canvas_wave);
  if (!db || !db->data) return;
  const int w = (int)db->header.w;
  if (w <= 0) return;

  const WaveSrc p = wave_source();
  if (!p.table || p.slot_count == 0) return;
  int slot_count = (int)p.slot_count;
  if (slot_count > 4096) slot_count = 4096;

  const long long full    = (long long)slot_count << 8;
  const long long visible = wave_visible_x256();
  if (visible <= 0 || visible >= full) return;   // no pan at full-fit

  lv_indev_t* d = lv_indev_active();   // lv_event_get_indev(e) is equally valid
  if (!d) return;
  lv_point_t v;
  lv_indev_get_vect(d, &v);
  if (v.x == 0) return;

  const long long delta = -(long long)v.x * visible / w;  // drag right -> view left
  long long left = (long long)s_wave_panL_x256 + delta;
  const long long max_left = full - visible;
  if (left < 0) left = 0;
  if (left > max_left) left = max_left;
  s_wave_panL_x256 = (long)left;
  s_wave_dirty = true;
}

static void on_wave_live_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  update_live_arc(arc_wave_live);
}

static void close_wave_panel(lv_event_t* e) {
  LV_UNUSED(e);
  // Restore normal touch coalescing (slow-pan fix is WAVE-page-only, E-wave-6).
  board::touchFineMoves(false);
  if (tmr_wave) { lv_timer_del(tmr_wave); tmr_wave = nullptr; }
  if (tmr_wave_live) { lv_timer_del(tmr_wave_live); tmr_wave_live = nullptr; }
  if (canvas_wave_buf) { board::pixelFree(canvas_wave_buf); canvas_wave_buf = nullptr; }
  if (s_wave_table_buf) { board::pixelFree(s_wave_table_buf); s_wave_table_buf = nullptr; }
  s_wave_table_seq = 0;
  if (overlay_wave) { lv_obj_del(overlay_wave); overlay_wave = nullptr; }
  canvas_wave = nullptr;
  wave_canvas_cont = nullptr;
  arc_wave_live = nullptr;
  btn_wave_pause_lbl = nullptr;
  s_wave_paused = false;
}

static void on_wave_back(lv_event_t* e) {
  LV_UNUSED(e);
  ui_force_output_off();
  close_wave_panel(nullptr);
}

static void open_wave_panel(lv_event_t* e) {
  LV_UNUSED(e);
  if (!screen_main || overlay_wave) return;
  lv_obj_t* page = make_page_overlay(&overlay_wave, LV_OPA_COVER);
  make_back_header(page, "WAVEFORM", on_wave_back);

  // Reset the Q24.8 view model on open (E-wave-2): full-fit, no pan, playing.
  s_wave_zoom_x256 = 256;
  s_wave_panL_x256 = 0;
  s_wave_paused = false;
  s_wave_frozen_cursor = 0;
  s_wave_dirty = true;
  // Disable my_touchpad_read's <3px/50ms move coalescing while WAVE is open so
  // slow fine drags report a real vector and pan (E-wave-6).
  board::touchFineMoves(true);

  // Lazy live RPM arc (Decision 14) — top-right, small (chrome only).
  arc_wave_live = make_page_live_arc(page);
  lv_obj_set_size(arc_wave_live, 56, 56);
  lv_obj_align(arc_wave_live, LV_ALIGN_TOP_RIGHT, 0, 0);

  // Button row: ZOOM+ / ZOOM- / PAUSE (>=40px Back already in header).
  lv_obj_t* btnZoomIn = lv_btn_create(page);
  lv_obj_set_size(btnZoomIn, 80, 36);
  lv_obj_align(btnZoomIn, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_add_style(btnZoomIn, &style_btn, 0);
  lv_obj_add_event_cb(btnZoomIn, on_wave_zoom_in, LV_EVENT_CLICKED, NULL);
  lv_obj_t* lz1 = lv_label_create(btnZoomIn); lv_label_set_text(lz1, "ZOOM+"); lv_obj_center(lz1);

  lv_obj_t* btnZoomOut = lv_btn_create(page);
  lv_obj_set_size(btnZoomOut, 80, 36);
  lv_obj_align(btnZoomOut, LV_ALIGN_BOTTOM_LEFT, 88, 0);
  lv_obj_add_style(btnZoomOut, &style_btn, 0);
  lv_obj_add_event_cb(btnZoomOut, on_wave_zoom_out, LV_EVENT_CLICKED, NULL);
  lv_obj_t* lz2 = lv_label_create(btnZoomOut); lv_label_set_text(lz2, "ZOOM-"); lv_obj_center(lz2);

  lv_obj_t* btnPause = lv_btn_create(page);
  lv_obj_set_size(btnPause, 80, 36);
  lv_obj_align(btnPause, LV_ALIGN_BOTTOM_LEFT, 176, 0);
  lv_obj_add_style(btnPause, &style_btn, 0);
  lv_obj_add_event_cb(btnPause, on_wave_pause, LV_EVENT_CLICKED, NULL);
  btn_wave_pause_lbl = lv_label_create(btnPause);
  lv_label_set_text(btn_wave_pause_lbl, "PAUSE"); lv_obj_center(btn_wave_pause_lbl);

  // FULL-WIDTH canvas container: NO horizontal padding so the canvas anchors
  // at x=0 with width == full page content width (Decision 9 / E-wave-2).
  // E-wave sizes the buffer from db->header.w, NOT a hardcoded constant.
  wave_canvas_cont = lv_obj_create(page);
  lv_obj_set_size(wave_canvas_cont, lv_pct(100), 144);
  lv_obj_align(wave_canvas_cont, LV_ALIGN_TOP_LEFT, 0, 58);
  lv_obj_set_style_bg_color(wave_canvas_cont, lv_color_hex(COL_SUNKEN), 0);
  lv_obj_set_style_bg_opa(wave_canvas_cont, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(wave_canvas_cont, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_border_width(wave_canvas_cont, 1, 0);
  lv_obj_set_style_border_opa(wave_canvas_cont, LV_OPA_40, 0);
  lv_obj_set_style_pad_all(wave_canvas_cont, 0, 0);
  lv_obj_set_style_radius(wave_canvas_cont, 0, 0);
  lv_obj_clear_flag(wave_canvas_cont, LV_OBJ_FLAG_SCROLLABLE);

  // Full-width canvas at x=0 (Decision 9 / E-wave-2). cw == full page content
  // width (480 minus the overlay's 2*8 pad == 464); the renderer reads
  // db->header.w so the exact pixel width drives the column->slot map. ch is
  // divisible by 3 (lane_h 48). Buffer at RGB565 (2 B/px): ~464*2 = 928 B/row
  // aligned, *144 + align ~= 135 KB in PSRAM.
  const int cw = (int)s_screen_w - 2 * 8;   // 464 on the compact panel
  const int ch = 144;                // lane_h = 48
  const size_t buf_bytes = LV_CANVAS_BUF_SIZE(cw, ch, LV_COLOR_DEPTH, LV_DRAW_BUF_STRIDE_ALIGN);
  // PSRAM-first; on PSRAM-alloc failure do NOT fall back to internal heap
  // (~135 KB would risk internal OOM) — show a "PSRAM required" label instead.
  canvas_wave_buf = (lv_color_t*)board::pixelAlloc(buf_bytes, board::PixelMem::External);
  s_wave_table_seq = 0;
  s_wave_copy_slots = 0;
  s_wave_table_buf = (uint8_t*)board::pixelAlloc(kWaveTableCap, board::PixelMem::External);
  if (canvas_wave_buf) {
    canvas_wave = lv_canvas_create(wave_canvas_cont);
    lv_canvas_set_buffer(canvas_wave, canvas_wave_buf, cw, ch, LV_COLOR_FORMAT_NATIVE);
    lv_obj_set_size(canvas_wave, cw, ch);
    lv_obj_align(canvas_wave, LV_ALIGN_TOP_LEFT, 0, 0);
    // The image base class removes CLICKABLE; re-add it or PRESSING never fires
    // (E-wave-2/6). Clear SCROLLABLE on the canvas AND its actual parent
    // container (wave_canvas_cont) so drags pan instead of scrolling.
    lv_obj_add_flag(canvas_wave, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(canvas_wave, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(wave_canvas_cont, LV_OBJ_FLAG_SCROLLABLE);
    // Drag-to-pan: PRESSING fires continuously while held (E-wave-6).
    lv_obj_add_event_cb(canvas_wave, on_wave_drag, LV_EVENT_PRESSING, NULL);
  } else {
    lv_obj_t* lbl = lv_label_create(wave_canvas_cont);
    lv_label_set_text(lbl, "PSRAM required");
    lv_obj_add_style(lbl, &style_caption, 0);
    lv_obj_center(lbl);
  }

  // 50 ms (20 Hz) render timer (E-wave rewrites on_wave_tick body).
  if (canvas_wave) tmr_wave = lv_timer_create(on_wave_tick, 50, NULL);
  // Lazy live RPM arc timer (Decision 14).
  tmr_wave_live = lv_timer_create(on_wave_live_tick, 100, NULL);
}


void wave_open() { open_wave_panel(nullptr); }

}  // namespace uiint

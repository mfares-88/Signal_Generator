// WAVE page (plan 16 §6.7, redesigned in plan 19 R3b / addendum 17.a §5): full-screen overlay
// opened from the ADVANCED list. A live scope on a PSRAM canvas with two measurement cursors A
// and B. The lanes are drawn by ui::WaveRaster, the window, snap and A/B arithmetic come from
// ui::WaveMeasure; this file owns only the widgets and the view state. The readout is the
// pattern as the table and the RPM compute it, not a measurement of the pins.
//
// One grid: header (Back and five tools), canvas, handle strip, two readout lines. No pixel size
// is written here: rows come from Metrics, the canvas fills its cell and its height is a multiple
// of every possible lane count.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdio.h>
#include <string.h>

#include "AppBus.h"
#include "PatternLibrary.h"
#include "WaveMeasure.h"
#include "WaveRaster.h"
#include "board.h"

namespace uiint {

namespace {

enum Row : uint8_t {
  kRowHead, kRowGapA, kRowCanvas, kRowGapB, kRowStrip, kRowGapC, kRowRead1, kRowRead2, kRowCount
};

// Largest common multiple of the lane counts 1..kWaveLanesMax: a canvas this high splits into
// any lane count without a remainder, so a table change never changes the canvas.
constexpr uint16_t kLaneLcm = 12;
static_assert(ui::kWaveLanesMax == 4, "kLaneLcm is the common multiple of 1..kWaveLanesMax");
constexpr size_t kTableCap = 4096;
constexpr uint8_t kNoLane = 0xFF;
const char* const kLaneName[ui::kWaveLanesMax] = {"CKP", "CAM1", "CAM2", "CH4"};

enum Cursor : uint8_t { kNone = 0, kCurA = 1, kCurB = 2 };

lv_obj_t*   overlay_wave = nullptr;
lv_obj_t*   cont_canvas = nullptr;
lv_obj_t*   canvas_wave = nullptr;
lv_obj_t*   strip = nullptr;
lv_obj_t*   handle[2] = {nullptr, nullptr};          // A, B
lv_obj_t*   handle_lbl[2] = {nullptr, nullptr};
lv_obj_t*   lbl_read1 = nullptr;
lv_obj_t*   lbl_read2 = nullptr;
lv_obj_t*   lbl_pause = nullptr;
lv_obj_t*   btn_pause = nullptr;
lv_obj_t*   btn_cursors = nullptr;
lv_obj_t*   btn_snap = nullptr;
lv_color_t* canvas_buf = nullptr;
lv_timer_t* tmr_wave = nullptr;

// The table the engine plays: this view draws from its own copy, fetched through
// app_bus::readActiveTable() when the published sequence differs (D11). The copy lives with the
// canvas (PSRAM). No table published yet -> built-in 0, constant data.
uint8_t*  table_buf = nullptr;
uint32_t  table_seq = 0;
uint32_t  table_gen = 0;        // counts copies: a new table is a view change
uint16_t  table_slots = 0;
uint16_t  table_degrees = 0;
uint8_t   table_mask = 0;

// Q24.8 view model (slot space in 1/256 slot): zoom 256 == full fit, pan = left edge.
int32_t   s_zoom = 256;
int64_t   s_left = 0;
bool      s_paused = false;
uint16_t  s_frozen = 0;         // play cursor slot captured on pause
bool      s_dirty = true;       // view change pending: the next tick renders all lanes
bool      s_no_table = false;   // the published table has no slots: canvas cleared, cursors off

// Measurement cursors: slot positions, so they move with the waveform.
bool      s_cur_on = false;
bool      s_snap_on = true;
int64_t   s_pos[2] = {0, 0};
uint8_t   s_active = kNone;     // the cursor a finger is dragging
bool      s_cur_ready = false;  // positions belong to the table below
uint32_t  s_ready_gen = 0;
uint16_t  s_ready_slots = 0;
uint8_t   s_snap_lane = kNoLane;
bool      s_snap_rising = false;

// Columns the overlay lines occupy in the canvas now (-1: none).
int32_t   s_col_play = -1, s_col_a = -1, s_col_b = -1;
int32_t   s_handle_x[2] = {-1, -1};
char      s_text1[96] = "";
char      s_text2[96] = "";

int32_t col_dsc[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
int32_t row_dsc[kRowCount + 1];

struct WaveSrc { const uint8_t* table; uint16_t slot_count; uint16_t degrees; uint8_t mask; };

WaveSrc wave_source() {
  app::TableInfo info{};
  if (table_buf) {
    if (app_bus::readActiveTable(table_seq, &info, table_buf, kTableCap)) {
      table_seq = info.seq;
      table_slots = info.slot_count > kTableCap ? (uint16_t)kTableCap : info.slot_count;
      table_degrees = info.degrees;
      table_mask = info.channel_mask;
      ++table_gen;
    }
    if (info.valid && table_seq == info.seq) return WaveSrc{table_buf, table_slots, table_degrees, table_mask};
  }
  const PatternRef* b0 = PatternLibrary::builtinByIndex(0);
  if (!b0) return WaveSrc{nullptr, 0, 0, 0};
  return WaveSrc{b0->table, b0->slot_count, b0->degrees, b0->channel_mask};
}

uint16_t wave_edge() {
  app::Live lv_live{};
  app_bus::readLive(&lv_live);
  return lv_live.edge;
}

// Lanes drawn: the highest channel the table uses, at most the board's outputs and the raster's
// limit (D25).
uint8_t lane_count_of(uint8_t mask) {
  uint8_t n = 1;
  for (uint8_t i = 0; i < ui::kWaveLanesMax; ++i)
    if (mask & (uint8_t)(1u << i)) n = (uint8_t)(i + 1);
  const uint8_t outs = board::caps().signal_outputs;
  if (outs >= 1 && n > outs) n = outs;
  return n;
}

uint16_t u16_of(uint32_t rgb) { return lv_color_to_u16(lv_color_hex(rgb)); }

// Everything a render needs, from the canvas buffer and the table.
struct Frame {
  ui::WaveCanvas canvas;
  ui::WaveLanes  lanes;
  ui::WaveView   view;
  bool           ok;
};

Frame make_frame(const WaveSrc& p) {
  Frame f{};
  f.ok = false;
  if (!canvas_wave) return f;
  lv_draw_buf_t* db = lv_canvas_get_draw_buf(canvas_wave);
  if (!db || !db->data || db->header.w == 0 || db->header.h == 0) return f;
  if (db->header.cf != LV_COLOR_FORMAT_NATIVE) return f;   // RGB565 only
  if (!p.table || p.slot_count == 0) return f;
  f.canvas = ui::WaveCanvas{(uint16_t*)db->data, (uint16_t)db->header.w, (uint16_t)db->header.h,
                            (uint16_t)(db->header.stride / sizeof(uint16_t))};
  f.view = ui::WaveView{p.slot_count, (uint16_t)db->header.w, s_zoom, s_left};
  ui::waveClamp(&f.view);
  s_zoom = f.view.zoom_x256;
  s_left = f.view.left_x256;
  const uint8_t n = lane_count_of(p.mask);
  f.lanes.table = p.table;
  f.lanes.slot_count = f.view.slot_count;
  f.lanes.lane_count = n;
  f.lanes.lane_mask = (uint8_t)((1u << n) - 1u);
  f.lanes.lane_color[0] = u16_of(0x00E5FF);
  f.lanes.lane_color[1] = u16_of(0xFFB020);
  f.lanes.lane_color[2] = u16_of(0x7CFFB0);
  f.lanes.lane_color[3] = u16_of(0xC792EA);
  f.lanes.bg = u16_of(COL_BG);
  f.lanes.grid = u16_of(COL_SUNKEN);
  f.ok = true;
  return f;
}

int64_t full_x256(const Frame& f) { return (int64_t)f.view.slot_count << 8; }

// A column in the window, else -1 (outside, or no cursor).
int32_t visible_col(const Frame& f, int64_t pos, bool present) {
  if (!present) return -1;
  const int32_t c = ui::waveColOf(f.view, pos);
  return (c >= 0 && c < (int32_t)f.view.width_px) ? c : -1;
}

int32_t play_col_of(const Frame& f) {
  const uint16_t cur = s_paused ? s_frozen : wave_edge();
  if (cur >= f.view.slot_count) return -1;
  return visible_col(f, (int64_t)cur << 8, true);
}

uint8_t dash_len() { return (uint8_t)(ui_metrics().gap / 2); }

// The overlay lines, in their drawing order: A solid, B dashed, the play cursor on top.
void draw_lines(const Frame& f) {
  if (s_col_a >= 0) ui::waveDrawVLine(f.canvas, s_col_a, u16_of(COL_TEXT), 0);
  if (s_col_b >= 0) ui::waveDrawVLine(f.canvas, s_col_b, u16_of(COL_TEXT), dash_len());
  if (s_col_play >= 0) ui::waveDrawVLine(f.canvas, s_col_play, u16_of(0xFF4060), 0);
}

void compute_cols(const Frame& f, int32_t* play, int32_t* a, int32_t* b) {
  *play = play_col_of(f);
  *a = visible_col(f, s_pos[0], s_cur_on);
  *b = visible_col(f, s_pos[1], s_cur_on);
}

// ---- Readout ----

// 1/100 degree -> text with one decimal, half away from zero.
void fmt_deg(char* out, size_t n, int32_t cdeg) {
  const int32_t t = cdeg >= 0 ? (cdeg + 5) / 10 : -((-cdeg + 5) / 10);
  const uint32_t a = (uint32_t)(t < 0 ? -t : t);
  snprintf(out, n, "%s%lu.%lu\xC2\xB0", (t < 0) ? "-" : "", (unsigned long)(a / 10), (unsigned long)(a % 10));
}

void fmt_time(char* out, size_t n, uint32_t us) {
  if (us == 0) snprintf(out, n, "--");
  else if (us < 1000) snprintf(out, n, "%lu us", (unsigned long)us);
  else snprintf(out, n, "%lu.%03lu ms", (unsigned long)(us / 1000), (unsigned long)(us % 1000));
}

void fmt_freq(char* out, size_t n, uint32_t mhz) {
  if (mhz == 0) { snprintf(out, n, "--"); return; }
  const uint64_t t = ((uint64_t)mhz + 50u) / 100u;   // tenths of Hz
  snprintf(out, n, "%lu.%lu Hz", (unsigned long)(t / 10u), (unsigned long)(t % 10u));
}

uint32_t readout_rpm() {
  if (s_running) {
    app::Live lv_live{};
    app_bus::readLive(&lv_live);
    return lv_live.rpm_now;
  }
  app::AppState st{};
  app_bus::readState(&st);
  return st.base_rpm;
}

void set_text_if_changed(lv_obj_t* lbl, char* cache, size_t cache_n, const char* text) {
  if (!lbl || !strcmp(cache, text)) return;
  snprintf(cache, cache_n, "%s", text);
  lv_label_set_text(lbl, text);
}

void update_readout(const WaveSrc& p) {
  char l1[96], l2[96];
  if (p.slot_count == 0 || !p.table) {
    snprintf(l1, sizeof l1, "No table");
    l2[0] = 0;
  } else if (!s_cur_on) {
    snprintf(l1, sizeof l1, "Cursors off");
    l2[0] = 0;
  } else {
    const uint16_t slots = p.slot_count > kTableCap ? (uint16_t)kTableCap : p.slot_count;
    const uint32_t rpm = readout_rpm();
    char da[24], db[24], dd[24], dt[24], df[24];
    fmt_deg(da, sizeof da, ui::waveDelta(0, s_pos[0], slots, p.degrees, 0).angle_cdeg);
    fmt_deg(db, sizeof db, ui::waveDelta(0, s_pos[1], slots, p.degrees, 0).angle_cdeg);
    const ui::WaveDelta d = ui::waveDelta(s_pos[0], s_pos[1], slots, p.degrees, rpm);
    fmt_deg(dd, sizeof dd, d.angle_cdeg);
    fmt_time(dt, sizeof dt, d.time_us);
    fmt_freq(df, sizeof df, d.freq_mhz);
    if (s_snap_lane != kNoLane && s_snap_lane < ui::kWaveLanesMax)
      snprintf(l1, sizeof l1, "A %s  B %s  %s%s", da, db, kLaneName[s_snap_lane],
               s_snap_rising ? LV_SYMBOL_UP : LV_SYMBOL_DOWN);
    else
      snprintf(l1, sizeof l1, "A %s  B %s", da, db);
    snprintf(l2, sizeof l2, "B-A %s  %s  %s  @%lu", dd, dt, df, (unsigned long)rpm);
  }
  set_text_if_changed(lbl_read1, s_text1, sizeof s_text1, l1);
  set_text_if_changed(lbl_read2, s_text2, sizeof s_text2, l2);
}

// ---- Handles ----

// Place one handle on its cursor, or pinned at the strip end with an arrow when the cursor is
// outside the window.
void place_handle(const Frame& f, uint8_t i) {
  if (!handle[i] || !strip) return;
  const ui::Metrics& m = ui_metrics();
  const int32_t half = m.handle / 2;
  const int32_t room = lv_obj_get_width(strip) - (int32_t)m.handle;
  const int32_t c = ui::waveColOf(f.view, s_pos[i]);
  const bool left_of = c < 0;
  const bool right_of = c >= (int32_t)f.view.width_px;
  int32_t x = left_of ? 0 : (right_of ? room : c - half);
  if (x < 0) x = 0;
  if (x > room) x = room;
  if (x != s_handle_x[i]) {
    s_handle_x[i] = x;
    lv_obj_set_x(handle[i], x);
  }
  const char* tag = i == 0 ? "A" : "B";
  char t[16];
  if (left_of) snprintf(t, sizeof t, LV_SYMBOL_LEFT "%s", tag);
  else if (right_of) snprintf(t, sizeof t, "%s" LV_SYMBOL_RIGHT, tag);
  else snprintf(t, sizeof t, "%s", tag);
  if (strcmp(lv_label_get_text(handle_lbl[i]), t)) lv_label_set_text(handle_lbl[i], t);
}

void set_cursor_widgets_shown(bool on) {
  if (strip) {
    if (on) lv_obj_remove_flag(strip, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(strip, LV_OBJ_FLAG_HIDDEN);
  }
}

// ---- Rendering ----

// Rendering is one path: a view change (open, zoom, pan, table) renders all lanes and
// invalidates the canvas once; an overlay change (play cursor, A, B) restores the columns the
// lines leave and enter from the lanes and invalidates those column bands only.
void invalidate_cols(int32_t x0, int32_t x1) {
  lv_area_t a;
  lv_obj_get_coords(canvas_wave, &a);
  lv_area_t r{a.x1 + x0, a.y1, a.x1 + x1, a.y2};
  lv_obj_invalidate_area(canvas_wave, &r);
}

void reset_cursors(const Frame& f) {
  const int64_t full = full_x256(f);
  s_pos[0] = full / 4;
  s_pos[1] = full / 4 * 3;
  s_snap_lane = kNoLane;
  s_cur_ready = true;
  s_ready_gen = table_gen;
  s_ready_slots = f.view.slot_count;
  s_dirty = true;
}

void set_tool_on(lv_obj_t* b, bool on);

// A published table with no slots (or no source) is "no table": clear the canvas once, switch the
// cursors off, keep nothing of the previous table's view.
void show_no_table() {
  if (s_no_table) return;
  s_no_table = true;
  lv_canvas_fill_bg(canvas_wave, lv_color_hex(COL_BG), LV_OPA_COVER);
  s_cur_on = false;
  s_active = kNone;
  s_cur_ready = false;
  s_col_play = s_col_a = s_col_b = -1;
  s_handle_x[0] = s_handle_x[1] = -1;
  set_tool_on(btn_cursors, false);
  set_cursor_widgets_shown(false);
  lv_obj_invalidate(canvas_wave);
}

void wave_update() {
  if (!canvas_wave) return;
  const WaveSrc p = wave_source();
  if (p.slot_count == 0 || !p.table) {
    show_no_table();
    update_readout(p);
    return;
  }
  if (s_no_table) { s_no_table = false; s_dirty = true; }
  Frame f = make_frame(p);
  if (!f.ok) return;
  if (!s_cur_ready || s_ready_gen != table_gen || s_ready_slots != f.view.slot_count) reset_cursors(f);

  if (s_dirty) {
    s_dirty = false;
    compute_cols(f, &s_col_play, &s_col_a, &s_col_b);
    ui::waveRenderAll(f.canvas, f.lanes, f.view);
    draw_lines(f);
    lv_obj_invalidate(canvas_wave);
  } else {
    int32_t np, na, nb;
    compute_cols(f, &np, &na, &nb);
    if (np != s_col_play || na != s_col_a || nb != s_col_b) {
      // Only the lines that moved leave and enter columns; an unchanged line is redrawn over the
      // restored columns it may share, but its own columns are not repainted or flushed.
      const int32_t olds[3] = {s_col_play, s_col_a, s_col_b};
      const int32_t news[3] = {np, na, nb};
      int32_t cols[6];
      uint8_t n = 0;
      for (uint8_t k = 0; k < 3; ++k) {
        if (olds[k] == news[k]) continue;
        if (olds[k] >= 0) cols[n++] = olds[k];
        if (news[k] >= 0) cols[n++] = news[k];
      }
      s_col_play = np; s_col_a = na; s_col_b = nb;
      for (uint8_t i = 0; i < n; ++i) {
        bool seen = false;
        for (uint8_t j = 0; j < i; ++j) if (cols[j] == cols[i]) seen = true;
        if (seen) continue;
        ui::waveRenderCols(f.canvas, f.lanes, f.view, cols[i], cols[i] + 1);
      }
      draw_lines(f);
      for (uint8_t i = 0; i < n; ++i) {
        bool seen = false;
        for (uint8_t j = 0; j < i; ++j) if (cols[j] == cols[i]) seen = true;
        if (seen) continue;
        const int32_t x0 = cols[i] > 0 ? cols[i] - 1 : 0;
        const int32_t x1 = cols[i] + 1 < (int32_t)f.view.width_px ? cols[i] + 1 : (int32_t)f.view.width_px - 1;
        invalidate_cols(x0, x1);
      }
    }
  }
  if (s_cur_on) {
    place_handle(f, 0);
    place_handle(f, 1);
  }
  update_readout(p);
}

void on_wave_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  wave_update();
}

// ---- View: zoom, pan, pause ----

void wave_zoom_by(int32_t new_zoom_x256) {
  const WaveSrc p = wave_source();
  Frame f = make_frame(p);
  if (!f.ok) return;
  if (new_zoom_x256 < 256) new_zoom_x256 = 256;
  const int64_t center = f.view.left_x256 + ui::waveVisibleX256(f.view) / 2;
  f.view.zoom_x256 = new_zoom_x256;
  f.view.left_x256 = center - ui::waveVisibleX256(f.view) / 2;
  ui::waveClamp(&f.view);
  s_zoom = f.view.zoom_x256;
  s_left = f.view.left_x256;
  s_dirty = true;
}

void on_wave_zoom_in(lv_event_t* e) {
  LV_UNUSED(e);
  wave_zoom_by(s_zoom * 2);       // waveClamp caps the zoom
}
void on_wave_zoom_out(lv_event_t* e) {
  LV_UNUSED(e);
  wave_zoom_by(s_zoom / 2);       // and floors it at full fit
}

void set_tool_on(lv_obj_t* b, bool on) {
  if (!b) return;
  lv_obj_remove_style(b, &style_btn, 0);
  lv_obj_remove_style(b, &style_btn_outline, 0);
  lv_obj_add_style(b, on ? &style_btn : &style_btn_outline, 0);
}

// PAUSE freezes the play cursor only; the lanes stay static from the table.
void on_wave_pause(lv_event_t* e) {
  LV_UNUSED(e);
  s_paused = !s_paused;
  if (s_paused) s_frozen = wave_edge();
  if (lbl_pause) lv_label_set_text(lbl_pause, s_paused ? "PLAY" : "PAUSE");
  set_tool_on(btn_pause, s_paused);
}

void on_wave_cursors(lv_event_t* e) {
  LV_UNUSED(e);
  if (s_no_table) return;          // nothing to measure
  s_cur_on = !s_cur_on;
  s_active = kNone;
  set_tool_on(btn_cursors, s_cur_on);
  set_cursor_widgets_shown(s_cur_on);
  s_handle_x[0] = s_handle_x[1] = -1;
  wave_update();
}

void on_wave_snap(lv_event_t* e) {
  LV_UNUSED(e);
  s_snap_on = !s_snap_on;
  set_tool_on(btn_snap, s_snap_on);
}

// Drag-to-pan on the canvas (one finger, horizontal). No pan at full fit.
void on_wave_drag(lv_event_t* e) {
  LV_UNUSED(e);
  const WaveSrc p = wave_source();
  Frame f = make_frame(p);
  if (!f.ok) return;
  const int64_t visible = ui::waveVisibleX256(f.view);
  if (visible >= full_x256(f)) return;
  lv_indev_t* d = lv_indev_active();
  if (!d) return;
  lv_point_t v;
  lv_indev_get_vect(d, &v);
  if (v.x == 0) return;
  f.view.left_x256 += -(int64_t)v.x * visible / f.view.width_px;   // drag right -> view left
  ui::waveClamp(&f.view);
  s_left = f.view.left_x256;
  s_dirty = true;
}

// ---- Handle strip ----

// Move cursor `which` to the finger's column; with snap on, to the nearest level change of any
// drawn lane within the snap radius at the present zoom.
void move_cursor(uint8_t which, int32_t col) {
  const WaveSrc p = wave_source();
  const Frame f = make_frame(p);
  if (!f.ok || which == kNone) return;
  if (col < 0) col = 0;
  if (col > (int32_t)f.view.width_px - 1) col = (int32_t)f.view.width_px - 1;
  int64_t pos = ui::wavePosOf(f.view, col);
  uint8_t lane = kNoLane;
  bool rising = false;
  if (s_snap_on) {
    int64_t radius = (int64_t)ui_metrics().snap_px * ui::waveVisibleX256(f.view) / f.view.width_px;
    if (radius < 1) radius = 1;
    pos = ui::waveSnap(f.lanes.table, f.view.slot_count, f.lanes.lane_mask, pos, radius, &lane, &rising);
  }
  if (pos < 0) pos = 0;
  if (pos > full_x256(f)) pos = full_x256(f);
  s_pos[which - 1] = pos;
  s_snap_lane = lane;
  s_snap_rising = rising;
  wave_update();
}

int32_t strip_finger_col() {
  lv_indev_t* d = lv_indev_active();
  if (!d || !strip) return 0;
  lv_point_t pt;
  lv_indev_get_point(d, &pt);
  lv_area_t a;
  lv_obj_get_coords(strip, &a);
  return (int32_t)pt.x - a.x1;
}

// A press picks the nearer handle (a tap moves it there); a drag moves it on.
void on_strip_event(lv_event_t* e) {
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    const WaveSrc p = wave_source();
    const Frame f = make_frame(p);
    if (!f.ok) return;
    const int32_t x = strip_finger_col();
    int32_t best = 0;
    s_active = kNone;
    for (uint8_t i = 0; i < 2; ++i) {
      int32_t c = ui::waveColOf(f.view, s_pos[i]);
      if (c < 0) c = 0;
      if (c > (int32_t)f.view.width_px - 1) c = (int32_t)f.view.width_px - 1;
      const int32_t dist = x > c ? x - c : c - x;
      if (s_active == kNone || dist < best) { best = dist; s_active = (uint8_t)(i + 1); }
    }
    move_cursor(s_active, x);
  } else if (code == LV_EVENT_PRESSING) {
    if (s_active != kNone) move_cursor(s_active, strip_finger_col());
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    s_active = kNone;
  }
}

// ---- Page ----

void close_wave_panel() {
  // Restore normal touch coalescing (slow-pan fix is WAVE-page-only).
  board::touchFineMoves(false);
  if (tmr_wave) { lv_timer_del(tmr_wave); tmr_wave = nullptr; }
  if (canvas_buf) { board::pixelFree(canvas_buf); canvas_buf = nullptr; }
  if (table_buf) { board::pixelFree(table_buf); table_buf = nullptr; }
  table_seq = 0;
  if (overlay_wave) { lv_obj_del(overlay_wave); overlay_wave = nullptr; }
  canvas_wave = cont_canvas = strip = nullptr;
  handle[0] = handle[1] = handle_lbl[0] = handle_lbl[1] = nullptr;
  lbl_read1 = lbl_read2 = lbl_pause = nullptr;
  btn_pause = btn_cursors = btn_snap = nullptr;
  s_paused = false;
  s_active = kNone;
}

void on_wave_back(lv_event_t* e) {
  LV_UNUSED(e);
  ui_force_output_off();
  close_wave_panel();
}

lv_obj_t* cell(lv_obj_t* o, uint8_t col, uint8_t row) {
  lv_obj_set_grid_cell(o, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_STRETCH, row, 1);
  return o;
}

lv_obj_t* plain_cell(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

// A header tool: shares the row with its neighbours, `min_target` high, filled when on.
lv_obj_t* make_tool(lv_obj_t* parent, const char* text, bool on, lv_event_cb_t cb, lv_obj_t** label_out) {
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_height(b, m.min_target);
  lv_obj_set_flex_grow(b, (uint8_t)strlen(text));   // a tool's share of the row follows its text length
  lv_obj_add_style(b, on ? &style_btn : &style_btn_outline, 0);
  lv_obj_set_style_radius(b, m.radius, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font_px(m.font_label), 0);
  lv_obj_center(l);
  if (label_out) *label_out = l;
  return b;
}

lv_obj_t* make_handle(lv_obj_t* parent, const char* tag, uint32_t color) {
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* h = lv_obj_create(parent);
  lv_obj_set_size(h, m.handle, m.handle);
  lv_obj_set_style_bg_color(h, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(h, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(h, 0, 0);
  lv_obj_set_style_radius(h, m.radius, 0);
  lv_obj_set_style_pad_all(h, 0, 0);
  lv_obj_clear_flag(h, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(h, LV_OBJ_FLAG_CLICKABLE);       // presses reach the strip
  lv_obj_t* l = lv_label_create(h);
  lv_label_set_text(l, tag);
  lv_obj_set_style_text_font(l, font_px(m.font_label), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(COL_BG), 0);
  lv_obj_center(l);
  return h;
}

lv_obj_t* make_readout(lv_obj_t* parent, uint8_t row, uint32_t color) {
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, "");
  lv_obj_set_style_text_font(l, font_px(m.font_label), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  cell(l, 0, row);
  return l;
}

void open_wave_panel() {
  if (!screen_main || overlay_wave) return;
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* page = make_page_overlay(&overlay_wave, LV_OPA_COVER);

  // Reset the view and the cursors on open: full fit, no pan, playing, cursors off, snap on.
  s_zoom = 256;
  s_left = 0;
  s_paused = false;
  s_frozen = 0;
  s_dirty = true;
  s_cur_on = false;
  s_snap_on = true;
  s_cur_ready = false;
  s_active = kNone;
  s_snap_lane = kNoLane;
  s_col_play = s_col_a = s_col_b = -1;
  s_handle_x[0] = s_handle_x[1] = -1;
  s_text1[0] = s_text2[0] = 0;
  table_gen = 0;
  // Disable my_touchpad_read's <3px/50ms move coalescing while WAVE is open so slow fine drags
  // report a real vector and pan.
  board::touchFineMoves(true);

  row_dsc[kRowHead] = m.header_h;
  row_dsc[kRowGapA] = m.gap;
  row_dsc[kRowCanvas] = LV_GRID_FR(1);
  row_dsc[kRowGapB] = m.gap;
  row_dsc[kRowStrip] = m.handle;
  row_dsc[kRowGapC] = m.gap;
  row_dsc[kRowRead1] = LV_GRID_CONTENT;
  row_dsc[kRowRead2] = LV_GRID_CONTENT;
  row_dsc[kRowCount] = LV_GRID_TEMPLATE_LAST;
  lv_obj_set_style_pad_all(page, m.pad, 0);
  lv_obj_set_style_pad_row(page, 0, 0);
  lv_obj_set_style_pad_column(page, 0, 0);
  lv_obj_set_grid_dsc_array(page, col_dsc, row_dsc);

  // Row 0: Back, then the five tools.
  lv_obj_t* head = cell(plain_cell(page), 0, kRowHead);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(head, m.gap, 0);
  make_back_button(head, on_wave_back);
  make_tool(head, "ZOOM-", false, on_wave_zoom_out, nullptr);
  make_tool(head, "ZOOM+", false, on_wave_zoom_in, nullptr);
  btn_pause = make_tool(head, "PAUSE", false, on_wave_pause, &lbl_pause);
  btn_cursors = make_tool(head, "CURSORS", false, on_wave_cursors, nullptr);
  btn_snap = make_tool(head, "SNAP", true, on_wave_snap, nullptr);

  // Row 2: the canvas cell. The canvas fills its width; its height is the cell's, rounded down
  // to a multiple of every lane count.
  cont_canvas = cell(plain_cell(page), 0, kRowCanvas);
  lv_obj_set_style_bg_color(cont_canvas, lv_color_hex(COL_SUNKEN), 0);
  lv_obj_set_style_bg_opa(cont_canvas, LV_OPA_COVER, 0);

  // Row 4: the handle strip, with the two handles inside. Hidden while the cursors are off.
  strip = cell(plain_cell(page), 0, kRowStrip);
  lv_obj_set_style_bg_color(strip, lv_color_hex(COL_SUNKEN), 0);
  lv_obj_set_style_bg_opa(strip, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(strip, m.radius, 0);
  lv_obj_add_flag(strip, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(strip, on_strip_event, LV_EVENT_ALL, NULL);
  handle[0] = make_handle(strip, "A", COL_ACCENT);
  handle[1] = make_handle(strip, "B", COL_WARN);
  handle_lbl[0] = lv_obj_get_child(handle[0], 0);
  handle_lbl[1] = lv_obj_get_child(handle[1], 0);
  set_cursor_widgets_shown(false);

  // Rows 6 and 7: the two readout lines.
  lbl_read1 = make_readout(page, kRowRead1, COL_TEXT);
  lbl_read2 = make_readout(page, kRowRead2, COL_ACCENT);

  lv_obj_update_layout(page);
  const int32_t cw = lv_obj_get_content_width(cont_canvas);
  int32_t ch = lv_obj_get_content_height(cont_canvas);
  ch -= ch % kLaneLcm;

  // A cell with less than one lane of height has no canvas: say so, and allocate nothing for it.
  const bool fits = cw > 0 && ch > 0;
  s_no_table = false;
  canvas_buf = nullptr;
  if (fits) {
    const size_t buf_bytes = LV_CANVAS_BUF_SIZE(cw, ch, LV_COLOR_DEPTH, LV_DRAW_BUF_STRIDE_ALIGN);
    // PSRAM-first; on PSRAM-alloc failure do NOT fall back to the internal heap (the buffer would
    // risk internal OOM): show a "PSRAM required" label instead.
    canvas_buf = (lv_color_t*)board::pixelAlloc(buf_bytes, board::PixelMem::External);
  }
  table_seq = 0;
  table_slots = 0;
  table_buf = fits ? (uint8_t*)board::pixelAlloc(kTableCap, board::PixelMem::External) : nullptr;
  if (fits && canvas_buf && table_buf) {
    canvas_wave = lv_canvas_create(cont_canvas);
    lv_canvas_set_buffer(canvas_wave, canvas_buf, cw, ch, LV_COLOR_FORMAT_NATIVE);
    lv_obj_set_size(canvas_wave, cw, ch);
    // The image base class removes CLICKABLE; re-add it or PRESSING never fires. Clear
    // SCROLLABLE on the canvas and its container so drags pan instead of scrolling.
    lv_obj_add_flag(canvas_wave, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(canvas_wave, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(canvas_wave, on_wave_drag, LV_EVENT_PRESSING, NULL);
    tmr_wave = lv_timer_create(on_wave_tick, 50, NULL);
  } else {
    lv_obj_t* lbl = lv_label_create(cont_canvas);
    lv_label_set_text(lbl, fits ? "PSRAM required" : "Too small");
    lv_obj_add_style(lbl, &style_caption, 0);
    lv_obj_center(lbl);
  }
  wave_update();
}

}  // namespace

void wave_open() { open_wave_panel(); }

}  // namespace uiint

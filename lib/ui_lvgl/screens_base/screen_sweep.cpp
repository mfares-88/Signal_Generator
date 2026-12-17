// SWEEP page (plan 16 §6.7, redesigned in plan 19 R1 / addendum 17.a §4.5): full-screen overlay
// opened from the ADVANCED list. One grid: header, segmented mode, LOW and HIGH cards, a range
// bar in the gap under them, INTERVAL and the live tile, STOP and START. No pixel size is
// written here: rows and gaps come from Metrics, columns are fractions.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include "AppBus.h"

namespace uiint {

namespace {

enum Row : uint8_t {
  kRowHead, kRowGapA, kRowMode, kRowGapB, kRowCards, kRowBar, kRowIv, kRowGapC, kRowAct, kRowCount
};

const char* const kModeMap[] = {"OFF", "LINEAR", "LOG", "WAYPOINT", ""};
constexpr uint8_t kModeCount = 4;

lv_obj_t* overlay_sweep = nullptr;
lv_obj_t* seg_mode = nullptr;
lv_obj_t* bar_range = nullptr;     // [LOW, HIGH] with the live RPM as its value
lv_obj_t* lbl_live = nullptr;      // live RPM readout
lv_obj_t* lbl_dir = nullptr;       // direction glyph
lv_obj_t* lbl_status = nullptr;    // ON / OFF pill
lv_timer_t* tmr_live = nullptr;
NumField f_low{}, f_high{}, f_iv{};
uint32_t s_prev_rpm = 0;
bool s_shown_running = false;

int32_t col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
int32_t row_dsc[kRowCount + 1];

void close_sweep_panel() {
  if (tmr_live) { lv_timer_del(tmr_live); tmr_live = nullptr; }
  if (overlay_sweep) { lv_obj_del(overlay_sweep); overlay_sweep = nullptr; }
  seg_mode = bar_range = lbl_live = lbl_dir = lbl_status = nullptr;
  f_low.value_lbl = f_high.value_lbl = f_iv.value_lbl = nullptr;
}

// Back: stop output, tear down. A keypad that is up over this page goes first.
void on_sweep_back(lv_event_t* e) {
  LV_UNUSED(e);
  if (overlay_keypad) { lv_obj_del(overlay_keypad); overlay_keypad = nullptr; }
  ui_force_output_off();
  close_sweep_panel();
}

// STOP: stop the output and stay on the page.
void on_sweep_stop(lv_event_t* e) {
  LV_UNUSED(e);
  ui_force_output_off();
}

// The bar covers [LOW, HIGH]; the marker is the live RPM while the output runs, LOW otherwise.
// LVGL ignores a range or value that did not change, so nothing repaints between changes.
void refresh_bar() {
  if (!bar_range) return;
  const int32_t lo = f_low.value;
  const int32_t hi = f_high.value > lo ? f_high.value : lo + 1;
  lv_bar_set_range(bar_range, lo, hi);
  lv_bar_set_value(bar_range, s_running ? (int32_t)live_rpm_clamped() : lo, LV_ANIM_OFF);
}

void on_field_changed(NumField* f) {
  LV_UNUSED(f);
  refresh_bar();
}

// 100 ms tick: bar marker, live readout, direction glyph, ON/OFF pill; each only on a change.
void on_sweep_live_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  refresh_bar();
  update_status_pill(lbl_status);

  const uint32_t rpm = s_running ? live_rpm_clamped() : 0u;
  if (rpm != s_prev_rpm || s_running != s_shown_running) {
    if (lbl_live) {
      if (s_running) lv_label_set_text_fmt(lbl_live, "%lu", (unsigned long)rpm);
      else lv_label_set_text(lbl_live, "-");
    }
    if (lbl_dir) {
      if (rpm > s_prev_rpm)      lv_label_set_text(lbl_dir, LV_SYMBOL_UP);
      else if (rpm < s_prev_rpm) lv_label_set_text(lbl_dir, LV_SYMBOL_DOWN);
    }
    s_prev_rpm = rpm;
    s_shown_running = s_running;
  }
}

// START: send the sweep configuration and start the output; the page stays open. A second tap
// while running re-sends the configuration without a second Start.
void on_sweep_apply(lv_event_t* e) {
  LV_UNUSED(e);
  if (!seg_mode) return;
  app::Command c{};
  c.type = app::CmdType::SetSweep;
  c.u.sweep.low_rpm     = (uint16_t)f_low.value;
  c.u.sweep.high_rpm    = (uint16_t)f_high.value;
  c.u.sweep.mode        = (uint8_t)segmented_selected(seg_mode);
  c.u.sweep.interval_us = (uint32_t)f_iv.value;
  (void)app_bus::submit(c, false);
  ui_force_output_on();
  update_status_pill(lbl_status);
}

lv_obj_t* cell(lv_obj_t* o, uint8_t col, uint8_t span, uint8_t row) {
  lv_obj_set_grid_cell(o, LV_GRID_ALIGN_STRETCH, col, span, LV_GRID_ALIGN_STRETCH, row, 1);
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

void open_sweep_panel() {
  if (!screen_main || overlay_sweep) return;
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* page = make_page_overlay(&overlay_sweep, LV_OPA_COVER);
  app::AppState st{};
  app_bus::readState(&st);

  // Rows: the heights of the running class. The bar row is the gap itself.
  row_dsc[kRowHead] = m.header_h;
  row_dsc[kRowGapA] = m.gap;
  row_dsc[kRowMode] = m.min_target;
  row_dsc[kRowGapB] = m.gap;
  row_dsc[kRowCards] = m.primary_target;
  row_dsc[kRowBar] = m.gap;
  row_dsc[kRowIv] = m.primary_target;
  row_dsc[kRowGapC] = m.gap;
  row_dsc[kRowAct] = m.primary_target;
  row_dsc[kRowCount] = LV_GRID_TEMPLATE_LAST;
  lv_obj_set_style_pad_all(page, m.pad, 0);
  lv_obj_set_style_pad_row(page, 0, 0);
  lv_obj_set_style_pad_column(page, m.gap, 0);
  lv_obj_set_grid_dsc_array(page, col_dsc, row_dsc);

  // Row 0: Back and title | ON/OFF pill.
  lv_obj_t* head = cell(plain_cell(page), 0, 1, kRowHead);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(head, m.gap, 0);
  make_back_button(head, on_sweep_back);
  lv_obj_t* title = lv_label_create(head);
  lv_label_set_text(title, "SWEEP");
  lv_obj_add_style(title, &style_title, 0);

  lv_obj_t* pill_cell = cell(plain_cell(page), 1, 1, kRowHead);
  lv_obj_set_flex_flow(pill_cell, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pill_cell, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lbl_status = make_status_pill(pill_cell);

  // Row 1: mode, across both columns.
  seg_mode = cell(make_segmented(page, kModeMap, kModeCount, nullptr), 0, 2, kRowMode);
  segmented_select(seg_mode, st.sweep_mode < kModeCount ? st.sweep_mode : 0u);

  // Rows 2 and 3: the three fields.
  f_low = NumField{100, 6000, (int32_t)st.sweep_low_rpm, nullptr, nullptr, nullptr, on_field_changed};
  f_high = NumField{100, 6000, (int32_t)st.sweep_high_rpm, nullptr, nullptr, nullptr, on_field_changed};
  f_iv = NumField{100, 100000, (int32_t)st.sweep_interval_us, nullptr, nullptr, nullptr, nullptr};
  cell(make_field_card(page, "LOW RPM", "RPM", &f_low), 0, 1, kRowCards);
  cell(make_field_card(page, "HIGH RPM", "RPM", &f_high), 1, 1, kRowCards);

  // The range bar sits in the gap under LOW and HIGH.
  bar_range = cell(lv_bar_create(page), 0, 2, kRowBar);
  lv_obj_set_style_bg_color(bar_range, lv_color_hex(COL_SUNKEN), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar_range, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(bar_range, m.radius, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar_range, lv_color_hex(COL_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(bar_range, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar_range, m.radius, LV_PART_INDICATOR);

  cell(make_field_card(page, "INTERVAL", "us", &f_iv), 0, 1, kRowIv);

  // Live tile: RPM readout and direction glyph. Not a touch target.
  lv_obj_t* tile = cell(plain_cell(page), 1, 1, kRowIv);
  lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(tile, m.gap, 0);
  lbl_live = lv_label_create(tile);
  lv_label_set_text(lbl_live, "-");
  lv_obj_set_style_text_font(lbl_live, font_px(m.font_value), 0);
  lv_obj_set_style_text_color(lbl_live, lv_color_hex(COL_ACCENT), 0);
  lbl_dir = lv_label_create(tile);
  lv_label_set_text(lbl_dir, LV_SYMBOL_UP);
  lv_obj_set_style_text_font(lbl_dir, font_px(m.font_body), 0);
  lv_obj_set_style_text_color(lbl_dir, lv_color_hex(COL_ACCENT), 0);

  // Row 4: STOP | START.
  cell(make_action_button(page, "STOP", false, on_sweep_stop), 0, 1, kRowAct);
  cell(make_action_button(page, "START", true, on_sweep_apply), 1, 1, kRowAct);

  s_prev_rpm = 0;
  s_shown_running = s_running;
  refresh_bar();
  tmr_live = lv_timer_create(on_sweep_live_tick, 100, NULL);
}

}  // namespace

void sweep_open() { open_sweep_panel(); }

}  // namespace uiint

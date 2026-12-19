// HOME tab (plan 16 §6.7, redesigned in plan 19 R2 / addendum 17.a §4.6): the RPM arc on the left;
// on the right the pattern button (opens the full-screen picker), the RPM row [-] [keypad] [+], INVERT and
// START/STOP, the channel LEDs with the link line, and the error line. Two columns of one grid, a flex
// column on the right. No pixel size is written here: heights come from Metrics, widths are fractions.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "AppBus.h"
#include "PatternLibrary.h"
#include "PickerModel.h"
#include "Stepper.h"
#include "board.h"

namespace uiint {

static lv_obj_t* arc_rpm = nullptr;
static lv_obj_t* lbl_rpm_value = nullptr;
static lv_obj_t* btn_pattern = nullptr;
static lv_obj_t* lbl_pattern = nullptr;
static lv_obj_t* btn_run = nullptr;
static lv_obj_t* lbl_run = nullptr;
static lv_obj_t* btn_invert = nullptr;
static lv_obj_t* lbl_invert = nullptr;
static lv_obj_t* lbl_error = nullptr;

// Cycle 7: WiFi link-status line showing the live IP / SSID / mode, e.g. "STA 192.168.1.42".
static lv_obj_t* lbl_link = nullptr;

// M2.3: channel LEDs (crank, cam1, cam2)
static lv_obj_t* led_crank = nullptr;
static lv_obj_t* led_cam1  = nullptr;
static lv_obj_t* led_cam2  = nullptr;
// Cached visible state to avoid redundant style updates
static uint8_t s_visible_channel_mask = 0x01;
static uint8_t s_visible_invert_mask  = 0x00;

// The owner's lists, one app_bus read each; the picker copies what it shows out of them (D19).
static app::SavedList  s_saved{};
static app::StoredList s_stored{};
static uint8_t s_last_pattern = 0;   // last built-in index from ui_update_pattern
static bool    s_have_pattern = false;

static bool s_suppress_rpm_cb = false;
static bool s_suppress_run_cb = false;
static bool s_suppress_invert_cb = false;

static uint32_t s_rpm_flash_until_ms = 0;
static ui::Stepper s_step{};   // the +/- stepper's value and repeat count (D7)

// Reconcile with the owner (ruling G9-R1): the time of the last local RPM action, and the keys to
// test for a press. Zero time is "never".
static uint32_t   s_rpm_action_ms = 0;
static bool       s_rpm_action_any = false;
static uint32_t   s_reconcile_ms = 0;
static lv_obj_t*  btn_step[2] = {nullptr, nullptr};
static void note_rpm_action() { s_rpm_action_ms = lv_tick_get(); s_rpm_action_any = true; }

static void on_arc_changed(lv_event_t* e);
static void on_pattern_clicked(lv_event_t* e);
static void on_rpm_key_clicked(lv_event_t* e);
static void on_step_event(lv_event_t* e);
static void on_run_clicked(lv_event_t* e);
static void on_invert_clicked(lv_event_t* e);
static void refresh_invert_label();
static void update_rpm_label(int32_t rpm);
static void refresh_pattern_button();
static void resync_saved();

static lv_obj_t* plain_cell(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);   // it only arranges children; a touch goes through it
  return o;
}

static lv_obj_t* make_led(lv_obj_t* parent, uint32_t colour, uint8_t brightness) {
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* led = lv_led_create(parent);
  lv_obj_set_size(led, 2 * m.gap, 2 * m.gap);
  lv_led_set_color(led, lv_color_hex(colour));
  lv_led_set_brightness(led, brightness);
  lv_led_on(led);
  return led;
}

// A key of the RPM row or the action row: styled, flex cell, label centred.
static lv_obj_t* row_key(lv_obj_t* row, const char* text, bool outline, uint32_t font_px_size) {
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* b = lv_button_create(row);
  lv_obj_add_style(b, outline ? &style_btn_outline : &style_btn, 0);
  lv_obj_set_style_radius(b, m.radius, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font_px((uint8_t)font_px_size), 0);
  lv_obj_center(l);
  return b;
}

void build_home_tab(lv_obj_t* page) {
  const ui::Metrics& m = ui_metrics();
  static int32_t col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static int32_t row_dsc[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(page, m.pad, 0);
  lv_obj_set_style_pad_column(page, m.gap, 0);
  lv_obj_set_grid_dsc_array(page, col_dsc, row_dsc);

  // ---- Left cell: the RPM arc with its value and caption in the middle ----
  lv_obj_t* left = plain_cell(page);
  lv_obj_set_grid_cell(left, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

  arc_rpm = lv_arc_create(left);
  lv_obj_set_size(arc_rpm, lv_pct(100), lv_pct(100));
  lv_arc_set_rotation(arc_rpm, 135);
  lv_arc_set_bg_angles(arc_rpm, 0, 270);
  lv_arc_set_mode(arc_rpm, kArcReverse ? LV_ARC_MODE_REVERSE : LV_ARC_MODE_NORMAL);
  lv_arc_set_range(arc_rpm, 100, 6000);
  lv_arc_set_value(arc_rpm, 1000);
  lv_obj_add_style(arc_rpm, &style_arc_main, LV_PART_MAIN);
  lv_obj_add_style(arc_rpm, &style_arc_indic, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(arc_rpm, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_border_width(arc_rpm, 0, LV_PART_KNOB);
  lv_obj_add_flag(arc_rpm, LV_OBJ_FLAG_ADV_HITTEST);
  lv_obj_add_event_cb(arc_rpm, on_arc_changed, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(arc_rpm, on_arc_changed, LV_EVENT_RELEASED, NULL);

  lv_obj_t* centre = plain_cell(left);
  lv_obj_set_size(centre, lv_pct(100), lv_pct(100));
  lv_obj_set_flex_flow(centre, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(centre, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lbl_rpm_value = lv_label_create(centre);
  lv_label_set_text(lbl_rpm_value, "1000");
  lv_obj_set_style_text_font(lbl_rpm_value, font_px(m.font_value), 0);
  lv_obj_set_style_text_color(lbl_rpm_value, lv_color_hex(COL_ACCENT), 0);
  lv_obj_t* caption = lv_label_create(centre);
  lv_label_set_text(caption, "RPM");
  lv_obj_set_style_text_font(caption, font_px(m.font_label), 0);
  lv_obj_set_style_text_color(caption, lv_color_hex(COL_MUTED), 0);

  // ---- Right cell: pattern button, RPM row, actions, LEDs and link, error ----
  lv_obj_t* right = plain_cell(page);
  lv_obj_set_grid_cell(right, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(right, m.gap, 0);

  app_bus::readSaved(&s_saved);
  app_bus::readStored(&s_stored);

  // Pattern button: always the owner's playing pattern; never the row that was tapped (D6).
  btn_pattern = lv_button_create(right);
  lv_obj_set_size(btn_pattern, lv_pct(100), m.primary_target);
  lv_obj_add_style(btn_pattern, &style_dropdown, 0);
  lv_obj_set_style_pad_hor(btn_pattern, m.gap, 0);
  lv_obj_set_style_pad_ver(btn_pattern, 0, 0);
  lv_obj_set_style_radius(btn_pattern, m.radius, 0);
  lv_obj_set_style_shadow_width(btn_pattern, 0, 0);
  lv_obj_set_style_bg_color(btn_pattern, lv_color_hex(COL_SURFACE), LV_STATE_PRESSED);
  lv_obj_add_event_cb(btn_pattern, on_pattern_clicked, LV_EVENT_CLICKED, NULL);
  lbl_pattern = lv_label_create(btn_pattern);
  lv_obj_set_width(lbl_pattern, lv_pct(100));
  lv_label_set_long_mode(lbl_pattern, LV_LABEL_LONG_WRAP);   // the whole name, over two lines when long
  lv_obj_set_style_text_align(lbl_pattern, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(lbl_pattern, font_px(m.font_label), 0);
  lv_obj_center(lbl_pattern);
  refresh_pattern_button();

  // RPM row: [-] [keypad] [+]. The steppers step by one per tap, by one for the first ten
  // repeats of a hold and by ten after that (ui::stepSize).
  lv_obj_t* rpm_row = plain_cell(right);
  lv_obj_set_size(rpm_row, lv_pct(100), m.min_target);
  lv_obj_set_flex_flow(rpm_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(rpm_row, m.gap, 0);
  lv_obj_t* minus = row_key(rpm_row, LV_SYMBOL_MINUS, true, m.font_body);
  lv_obj_set_size(minus, m.min_target, m.min_target);
  lv_obj_t* kp = row_key(rpm_row, LV_SYMBOL_KEYBOARD " RPM", false, m.font_label);
  lv_obj_set_flex_grow(kp, 1);
  lv_obj_set_height(kp, lv_pct(100));
  lv_obj_add_event_cb(kp, on_rpm_key_clicked, LV_EVENT_CLICKED, NULL);
  lv_obj_t* plus = row_key(rpm_row, LV_SYMBOL_PLUS, true, m.font_body);
  lv_obj_set_size(plus, m.min_target, m.min_target);
  lv_obj_t* steppers[2] = {minus, plus};
  btn_step[0] = minus;
  btn_step[1] = plus;
  for (int i = 0; i < 2; ++i) {
    void* dir = (void*)(intptr_t)(i == 0 ? -1 : 1);
    lv_obj_add_event_cb(steppers[i], on_step_event, LV_EVENT_SHORT_CLICKED, dir);
    lv_obj_add_event_cb(steppers[i], on_step_event, LV_EVENT_LONG_PRESSED, dir);
    lv_obj_add_event_cb(steppers[i], on_step_event, LV_EVENT_LONG_PRESSED_REPEAT, dir);
  }

  // Actions: INVERT | START/STOP
  lv_obj_t* act_row = plain_cell(right);
  lv_obj_set_size(act_row, lv_pct(100), m.primary_target);
  lv_obj_set_flex_flow(act_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(act_row, m.gap, 0);
  btn_invert = row_key(act_row, "", true, m.font_label);
  lv_obj_set_flex_grow(btn_invert, 1);
  lv_obj_set_height(btn_invert, lv_pct(100));
  lv_obj_add_event_cb(btn_invert, on_invert_clicked, LV_EVENT_CLICKED, NULL);
  lbl_invert = lv_obj_get_child(btn_invert, 0);
  refresh_invert_label();
  btn_run = row_key(act_row, s_running ? "STOP" : "START", false, m.font_body);
  lv_obj_set_flex_grow(btn_run, 1);
  lv_obj_set_height(btn_run, lv_pct(100));
  lv_obj_add_event_cb(btn_run, on_run_clicked, LV_EVENT_CLICKED, NULL);
  lbl_run = lv_obj_get_child(btn_run, 0);

  // Channel LEDs and the link line.
  lv_obj_t* status = plain_cell(right);
  lv_obj_set_width(status, lv_pct(100));
  lv_obj_set_height(status, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(status, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(status, m.gap, 0);
  // One LED per signal output of the board, at most the three the pattern format has (as WAVE).
  uint8_t outs = board::caps().signal_outputs;
  if (outs == 0 || outs > 3) outs = 3;
  led_crank = make_led(status, COL_ACCENT, 255);
  led_cam1  = outs >= 2 ? make_led(status, COL_LED_OFF, 60) : nullptr;
  led_cam2  = outs >= 3 ? make_led(status, COL_LED_OFF, 60) : nullptr;
  lbl_link = lv_label_create(status);
  lv_obj_add_style(lbl_link, &style_caption, 0);
  lv_obj_set_style_text_font(lbl_link, font_px(m.font_label), 0);
  lv_label_set_text(lbl_link, "WiFi ...");
  lv_obj_set_flex_grow(lbl_link, 1);
  lv_label_set_long_mode(lbl_link, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(lbl_link, LV_TEXT_ALIGN_RIGHT, 0);

  lbl_error = lv_label_create(right);
  lv_obj_add_style(lbl_error, &style_caption, 0);
  lv_obj_set_style_text_font(lbl_error, font_px(m.font_label), 0);
  lv_obj_set_width(lbl_error, lv_pct(100));
  lv_label_set_text(lbl_error, "");
  lv_label_set_long_mode(lbl_error, LV_LABEL_LONG_DOT);
  lv_obj_add_flag(lbl_error, LV_OBJ_FLAG_HIDDEN);

  update_rpm_label(lv_arc_get_value(arc_rpm));
}

static void update_rpm_label(int32_t rpm) {
  if (!lbl_rpm_value) return;
  lv_label_set_text_fmt(lbl_rpm_value, "%ld", (long)rpm);
}

// The arc and the label take a value without sending it.
static void show_rpm(int32_t rpm) {
  if (!arc_rpm) return;
  s_suppress_rpm_cb = true;
  lv_arc_set_value(arc_rpm, rpm);
  update_rpm_label(lv_arc_get_value(arc_rpm));
  s_suppress_rpm_cb = false;
}

static void on_arc_changed(lv_event_t* e) {
  lv_obj_t* arc = lv_event_get_target_obj(e);
  int32_t rpm = lv_arc_get_value(arc);
  update_rpm_label(rpm);
  if (s_suppress_rpm_cb || !s_on_rpm) return;

  static int32_t  s_last_sent_rpm = -1;
  static uint32_t s_last_send_ms  = 0;

  const lv_event_code_t code = lv_event_get_code(e);
  const uint32_t now_ms = lv_tick_get();
  const bool released = (code == LV_EVENT_RELEASED);
  const bool throttled_ok = (now_ms - s_last_send_ms) >= 50;

  if (released || (throttled_ok && rpm != s_last_sent_rpm)) {
    s_last_sent_rpm = rpm;
    s_last_send_ms  = now_ms;
    note_rpm_action();
    s_on_rpm((uint32_t)rpm);
  }
}

// ---- RPM keypad (D8): OK sends the value, Cancel sends nothing; the arc stays as it is ----

static void on_rpm_keypad_commit(void* ctx, int32_t v) {
  LV_UNUSED(ctx);
  show_rpm(v);
  note_rpm_action();
  if (s_on_rpm) s_on_rpm((uint32_t)v);
}

static void on_rpm_key_clicked(lv_event_t* e) {
  LV_UNUSED(e);
  if (!arc_rpm) return;
  KeypadReq r{"RPM", "RPM", lv_arc_get_min_value(arc_rpm), lv_arc_get_max_value(arc_rpm),
              lv_arc_get_value(arc_rpm), 0, on_rpm_keypad_commit, nullptr};
  open_keypad(r);
}

// ---- Steppers (D7): LVGL's own tap / hold events and ui::stepApply; each step submits SetRpm
// itself. A refused submit puts the arc, the label and the stepper back to the owner's RPM, with
// no error box, so the screen never keeps a value the owner did not accept. ----

static void step_restore_from_owner() {
  app::AppState st{};
  app_bus::readState(&st);
  show_rpm((int32_t)st.base_rpm);
  ui::stepBegin(&s_step, lv_arc_get_min_value(arc_rpm), lv_arc_get_max_value(arc_rpm), lv_arc_get_value(arc_rpm));
}

static void on_step_event(lv_event_t* e) {
  if (!arc_rpm) return;
  const int dir = (int)(intptr_t)lv_event_get_user_data(e);
  const lv_event_code_t code = lv_event_get_code(e);
  // A tap and the first step of a hold start from what the arc shows; a repeat continues.
  const bool held = code == LV_EVENT_LONG_PRESSED_REPEAT;
  if (!held) ui::stepBegin(&s_step, lv_arc_get_min_value(arc_rpm), lv_arc_get_max_value(arc_rpm), lv_arc_get_value(arc_rpm));
  const int32_t before = s_step.value;
  const int32_t v = ui::stepApply(&s_step, dir, held);
  if (v == before) return;   // at a limit: nothing to send
  note_rpm_action();
  app::Command c{};
  c.type = app::CmdType::SetRpm;
  c.u.val = v;
  if (app_bus::submit(c, true)) show_rpm(v);
  else step_restore_from_owner();
}

// ---- Pattern button and picker (D5, D6, D19) ----

static const char* builtin_label(size_t i) {
  const PatternRef* p = PatternLibrary::builtinByIndex(i);
  if (!p) return "";
  const char* f = PatternLibrary::friendlyName(p->name_key);
  return f ? f : (p->name_key ? p->name_key : "");
}

// The only writer of the button's text: the owner's playing pattern.
static void refresh_pattern_button() {
  if (!lbl_pattern) return;
  const char* stored = (s_stored.active >= 0 && s_stored.active < (int8_t)s_stored.count) ? s_stored.name[s_stored.active] : "";
  const char* saved = (s_saved.active >= 0 && s_saved.active < (int8_t)s_saved.count) ? s_saved.entry[s_saved.active].key : "";
  const char* built = s_have_pattern ? builtin_label(s_last_pattern) : "";
  const char* name = ui::pickActiveName(stored, saved, built);
  lv_label_set_text(lbl_pattern, name[0] ? name : "Select pattern");
}

// Send `key` as owned text in a command of type `t`. Any failure frees the text, reports the
// full queue and re-reads the lists.
static void send_owned_name(app::CmdType t, const char* key) {
  const size_t len = strlen(key);
  char* txt = app_bus::textAlloc(len + 1);
  if (txt) {
    memcpy(txt, key, len + 1);
    app::Command c{};
    c.type = t;
    c.u.text = txt;
    if (app_bus::submit(c, true)) return;
    app_bus::textFree(txt);
  }
  ui_show_error("Control queue full");
  resync_saved();
}

// Runs after the picker closed. The row arrives by value; nothing here indexes HOME's arrays.
static void on_picked(ui::RowKind kind, int16_t builtin_index, const char* key) {
  switch (kind) {
    case ui::RowKind::Builtin:    if (builtin_index >= 0 && s_on_pattern) s_on_pattern((uint8_t)builtin_index); break;
    case ui::RowKind::Registered: if (key && key[0]) send_owned_name(app::CmdType::SelectSaved, key); break;
    case ui::RowKind::Stored:     if (key && key[0]) send_owned_name(app::CmdType::LoadStored, key); break;
    default: break;
  }
  refresh_pattern_button();   // still the owner's pattern until the owner publishes another
}

static PickerCfg picker_cfg() {
  return PickerCfg{&s_saved, &s_stored, s_have_pattern ? (int16_t)s_last_pattern : (int16_t)-1, on_picked};
}

static void on_pattern_clicked(lv_event_t* e) {
  LV_UNUSED(e);
  open_picker(picker_cfg());
}

// Saved or stored lists changed: one read each, then the button and an open picker follow.
static void resync_saved() {
  app_bus::readSaved(&s_saved);
  app_bus::readStored(&s_stored);
  refresh_pattern_button();
  if (picker_is_open()) picker_refresh(picker_cfg());
}

void refresh_run_label() {
  if (!lbl_run) return;
  lv_label_set_text(lbl_run, s_running ? "STOP" : "START");
}

static void refresh_invert_label() {
  if (!lbl_invert) return;
  lv_label_set_text(lbl_invert, s_inverted ? "INVERT ON" : "INVERT OFF");
  if (!btn_invert) return;
  // ON is the filled key, OFF the outline key.
  lv_obj_remove_style(btn_invert, &style_btn, 0);
  lv_obj_remove_style(btn_invert, &style_btn_outline, 0);
  lv_obj_add_style(btn_invert, s_inverted ? &style_btn : &style_btn_outline, 0);
}

static void on_run_clicked(lv_event_t* e) {
  LV_UNUSED(e);
  if (s_suppress_run_cb) return;

  s_running = !s_running;
  refresh_run_label();

  if (s_on_run) s_on_run(s_running);
}

static void on_invert_clicked(lv_event_t* e) {
  LV_UNUSED(e);
  if (s_suppress_invert_cb) return;

  s_inverted = !s_inverted;
  refresh_invert_label();

  if (s_on_invert) s_on_invert(s_inverted);
}

// LED apply — runs on LVGL thread (called from apply_pending_updates).
static void apply_channel_leds(uint8_t channel_mask, uint8_t invert_mask) {
  struct LedRow { lv_obj_t* led; uint8_t bit; };
  LedRow rows[3] = {
    { led_crank, 0x01 },
    { led_cam1,  0x02 },
    { led_cam2,  0x04 },
  };
  for (int i = 0; i < 3; ++i) {
    if (!rows[i].led) continue;
    const bool active   = (channel_mask & rows[i].bit) != 0;
    const bool inverted = (invert_mask  & rows[i].bit) != 0;
    if (!active) {
      // Greyed-out — channel unused by current pattern (Decision 10).
      lv_led_set_color(rows[i].led, lv_color_hex(COL_LED_OFF));
      lv_led_set_brightness(rows[i].led, 60);
    } else {
      lv_led_set_color(rows[i].led,
                       inverted ? lv_color_hex(COL_WARN)
                                : lv_color_hex(COL_ACCENT));
      lv_led_set_brightness(rows[i].led, 220);
    }
  }
  s_visible_channel_mask = channel_mask;
  s_visible_invert_mask  = invert_mask;
}

// Ruling G9-R1: the screen follows the owner. With no RPM control pressed and 300 ms since the last
// local action, a shown RPM that differs from AppState.base_rpm is replaced by the owner's value
// (arc, label, stepper base). Runs on every UI tick (the shell calls home_apply each time).
static void reconcile_rpm() {
  if (!arc_rpm) return;
  const uint32_t now = lv_tick_get();
  if (s_rpm_action_any && (uint32_t)(now - s_rpm_action_ms) < 300) return;
  if ((uint32_t)(now - s_reconcile_ms) < 50) return;
  s_reconcile_ms = now;
  if (lv_obj_has_state(arc_rpm, LV_STATE_PRESSED)) return;
  for (int i = 0; i < 2; ++i)
    if (btn_step[i] && lv_obj_has_state(btn_step[i], LV_STATE_PRESSED)) return;
  app::AppState st{};
  app_bus::readState(&st);
  int32_t owner = (int32_t)st.base_rpm;
  const int32_t lo = lv_arc_get_min_value(arc_rpm), hi = lv_arc_get_max_value(arc_rpm);
  if (owner < lo) owner = lo;
  if (owner > hi) owner = hi;
  if (owner == lv_arc_get_value(arc_rpm)) return;
  show_rpm(owner);
  ui::stepBegin(&s_step, lo, hi, owner);
}

// Notifications for HOME (the former apply_pending_updates body): one harvest, applied in the
// same order as before.
void home_apply(const ui::Updates& u) {
  const bool hasRpm = (u.has & ui::kHasRpm) != 0;
  const uint32_t rpm = u.rpm;
  const bool hasPattern = (u.has & ui::kHasPattern) != 0;
  const uint8_t pattern = u.builtin_index;
  const bool hasRunning = (u.has & ui::kHasRunning) != 0;
  const bool running = u.running;
  const bool hasInverted = (u.has & ui::kHasInverted) != 0;
  const bool inverted = u.inverted;
  const bool hasError = (u.has & ui::kHasError) != 0;
  const char* errorMsg = u.error ? u.error : "";
  const bool hasChannels = (u.has & ui::kHasChannels) != 0;
  const uint8_t chan_mask = u.channel_mask;
  const uint8_t inv_mask = u.invert_mask;
  const bool hasSaved = (u.has & ui::kHasSaved) != 0;
  const bool hasLink = (u.has & ui::kHasLink) != 0;
  const char* linkText = u.link ? u.link : "";

  if (hasChannels) apply_channel_leds(chan_mask, inv_mask);

  if (hasLink && lbl_link) {
    lv_label_set_text(lbl_link, linkText);
  }

  if (hasRpm && arc_rpm) {
    show_rpm((int32_t)rpm);
    ui::stepBegin(&s_step, lv_arc_get_min_value(arc_rpm), lv_arc_get_max_value(arc_rpm), lv_arc_get_value(arc_rpm));
    if (lbl_rpm_value) {
      lv_obj_set_style_text_color(lbl_rpm_value, lv_color_hex(COL_WARN), 0);
      s_rpm_flash_until_ms = lv_tick_get() + 600;
    }
  }

  if (hasPattern) { s_last_pattern = pattern; s_have_pattern = true; }

  // Saved list or active saved pattern changed: one read, then the button and an open picker.
  // A built-in announcement refreshes the button and an open picker's highlight the same way.
  if (hasSaved) resync_saved();
  else if (hasPattern) {
    refresh_pattern_button();
    if (picker_is_open()) picker_refresh(picker_cfg());
  }

  if (hasRunning) {
    s_suppress_run_cb = true;
    s_running = running;
    refresh_run_label();
    s_suppress_run_cb = false;
  }

  if (hasInverted) {
    s_suppress_invert_cb = true;
    s_inverted = inverted;
    refresh_invert_label();
    s_suppress_invert_cb = false;
    // Mirror crank-channel invert state into the LED row.
    uint8_t new_inv = (uint8_t)((s_visible_invert_mask & 0xFEu) | (inverted ? 0x01u : 0x00u));
    apply_channel_leds(s_visible_channel_mask, new_inv);
  }

  if (hasError && lbl_error) {
    if (errorMsg[0] == '\0') {
      lv_obj_add_flag(lbl_error, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_label_set_text(lbl_error, errorMsg);
      lv_obj_clear_flag(lbl_error, LV_OBJ_FLAG_HIDDEN);
    }
  }

  if (lbl_rpm_value && s_rpm_flash_until_ms != 0 && (int32_t)(lv_tick_get() - s_rpm_flash_until_ms) >= 0) {
    lv_obj_set_style_text_color(lbl_rpm_value, lv_color_hex(COL_ACCENT), 0);
    s_rpm_flash_until_ms = 0;
  }

  reconcile_rpm();
}

}  // namespace uiint

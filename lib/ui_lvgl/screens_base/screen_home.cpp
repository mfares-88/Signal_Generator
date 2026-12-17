// HOME tab (plan 16 §6.7): RPM arc, channel LEDs, pattern dropdown with search and the SAVED
// category, START/STOP and INVERT, error and link lines. Moved from the single-file UI.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "AppBus.h"
#include "PatternLibrary.h"
#include "PickerModel.h"

namespace uiint {

static lv_obj_t* arc_rpm = nullptr;
static lv_obj_t* lbl_rpm_value = nullptr;
static lv_obj_t* lbl_rpm_caption = nullptr;
static lv_obj_t* lbl_pattern = nullptr;
static lv_obj_t* dd_patterns = nullptr;
static lv_obj_t* btn_run = nullptr;
static lv_obj_t* lbl_run = nullptr;
static lv_obj_t* btn_invert = nullptr;
static lv_obj_t* lbl_invert = nullptr;
static lv_obj_t* lbl_error = nullptr;

// Cycle 7: WiFi link-status line (thin caption on the HOME tab) showing the
// live IP / SSID / mode, e.g. "STA 192.168.1.42" / "AP SignalGen-1A2B".
static lv_obj_t* lbl_link = nullptr;

// M2.3: channel LEDs (crank, cam1, cam2)
static lv_obj_t* led_crank = nullptr;
static lv_obj_t* led_cam1  = nullptr;
static lv_obj_t* led_cam2  = nullptr;
// Cached visible state to avoid redundant style updates
static uint8_t s_visible_channel_mask = 0x01;
static uint8_t s_visible_invert_mask  = 0x00;

// Pattern dropdown (plan 17 §5.9): its rows come from ui::PickerModel (SAVED = registered then
// stored sources, then the four built-in categories). The UI keeps its own copies of the two
// lists, each read with one app_bus call. The closed box shows a fixed text (P7).
static constexpr size_t kPickItemsCap = app::kSavedMax + app::kStoredMax + 128;
static ui::PickItem  s_items[kPickItemsCap];
static ui::PickModel s_model;
static lv_obj_t* ta_pattern_filter = nullptr;
static char s_pattern_filter[32] = {0};
static char s_dd_closed[app::kKeyBufLen];   // the closed-box text; refresh_closed_text() only

static app::SavedList  s_saved{};
static app::StoredList s_stored{};
static uint8_t s_last_pattern = 0;   // last built-in index from ui_update_pattern
static bool    s_have_pattern = false;

static bool s_suppress_rpm_cb = false;
static bool s_suppress_pattern_cb = false;
static bool s_suppress_run_cb = false;
static bool s_suppress_invert_cb = false;

static uint32_t s_rpm_flash_until_ms = 0;

static void on_arc_changed(lv_event_t* e);
static void on_pattern_changed(lv_event_t* e);
static void on_pattern_open(lv_event_t* e);
static void on_run_clicked(lv_event_t* e);
static void on_invert_clicked(lv_event_t* e);
static void refresh_invert_label();
static void update_rpm_label(int32_t rpm);

static void rebuild_pattern_dropdown_options(const char* filter);
static void select_saved_row(int k);
static void load_stored_row(int k);
static void resync_saved();
static void refresh_closed_text();
static void on_pattern_filter_changed(lv_event_t* e);

// HOME-tab density (inline, Decision 12a).
static constexpr int HOME_GAP    = 3;
static constexpr int HOME_BTN    = 37;
static constexpr int HOME_RADIUS = 10;
static constexpr int HOME_ARC    = 18;

void build_home_tab(lv_obj_t* page) {
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(page, 4, 0);

  // ---- Channel LEDs: top-right row @ (321,15) 55x26 (COMPONENT LAYOUT).
  // Three 14px LEDs spread across the 55px band, vertically centered (y=21).
  led_crank = lv_led_create(page);
  lv_obj_set_size(led_crank, 14, 14);
  lv_obj_align(led_crank, LV_ALIGN_TOP_LEFT, 321, 21);
  lv_led_set_color(led_crank, lv_color_hex(COL_ACCENT));
  lv_led_on(led_crank);

  led_cam1 = lv_led_create(page);
  lv_obj_set_size(led_cam1, 14, 14);
  lv_obj_align(led_cam1, LV_ALIGN_TOP_LEFT, 341, 21);
  lv_led_set_color(led_cam1, lv_color_hex(COL_LED_OFF));
  lv_led_set_brightness(led_cam1, 60);
  lv_led_on(led_cam1);

  led_cam2 = lv_led_create(page);
  lv_obj_set_size(led_cam2, 14, 14);
  lv_obj_align(led_cam2, LV_ALIGN_TOP_LEFT, 361, 21);
  lv_led_set_color(led_cam2, lv_color_hex(COL_LED_OFF));
  lv_led_set_brightness(led_cam2, 60);
  lv_led_on(led_cam2);

  arc_rpm = lv_arc_create(page);
  lv_obj_set_size(arc_rpm, 190, 190);
  lv_arc_set_rotation(arc_rpm, 135);
  lv_arc_set_bg_angles(arc_rpm, 0, 270);
  lv_arc_set_mode(arc_rpm, kArcReverse ? LV_ARC_MODE_REVERSE : LV_ARC_MODE_NORMAL);
  lv_arc_set_range(arc_rpm, 100, 6000);
  lv_arc_set_value(arc_rpm, 1000);
  lv_obj_add_style(arc_rpm, &style_arc_main, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc_rpm, HOME_ARC, LV_PART_MAIN);
  lv_obj_add_style(arc_rpm, &style_arc_indic, LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(arc_rpm, HOME_ARC, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(arc_rpm, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_border_width(arc_rpm, 0, LV_PART_KNOB);
  lv_obj_add_flag(arc_rpm, LV_OBJ_FLAG_ADV_HITTEST);
  lv_obj_align(arc_rpm, LV_ALIGN_LEFT_MID, 14, 8);
  lv_obj_add_event_cb(arc_rpm, on_arc_changed, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(arc_rpm, on_arc_changed, LV_EVENT_RELEASED, NULL);

  lbl_rpm_value = lv_label_create(page);
  lv_obj_add_style(lbl_rpm_value, &style_value, 0);
  lv_label_set_text(lbl_rpm_value, "1000");
  lv_obj_align_to(lbl_rpm_value, arc_rpm, LV_ALIGN_CENTER, 0, -6);

  lbl_rpm_caption = lv_label_create(page);
  lv_obj_add_style(lbl_rpm_caption, &style_caption, 0);
  lv_label_set_text(lbl_rpm_caption, "RPM");
  lv_obj_align_to(lbl_rpm_caption, arc_rpm, LV_ALIGN_CENTER, 0, 16);

  // ---- RIGHT: pattern + filter + actions ----
  lbl_pattern = lv_label_create(page);
  lv_obj_add_style(lbl_pattern, &style_caption, 0);
  lv_label_set_text(lbl_pattern, "FG Electronics Signal Generator");
  lv_obj_align(lbl_pattern, LV_ALIGN_TOP_LEFT, 120, 2);

  // D15: nudged down to (232,52) to clear the relocated LED row @ (321,15).
  dd_patterns = lv_dropdown_create(page);
  app_bus::readSaved(&s_saved);
  app_bus::readStored(&s_stored);
  rebuild_pattern_dropdown_options(nullptr);
  lv_dropdown_set_text(dd_patterns, s_dd_closed);
  lv_obj_align(dd_patterns, LV_ALIGN_TOP_LEFT, 232, 52);
  lv_obj_set_size(dd_patterns, 212, 34);
  lv_obj_set_style_radius(dd_patterns, HOME_RADIUS, 0);
  lv_obj_add_style(dd_patterns, &style_dropdown, LV_PART_MAIN);
  lv_obj_t* list = lv_dropdown_get_list(dd_patterns);
  if (list) {
    lv_obj_add_style(list, &style_dropdown, LV_PART_MAIN);
    // Re-tuned for the 44px bottom tab bar (no 116px keyboard overlap):
    // the dropdown opens near y~50; cap so it clears the keyboard band.
    lv_obj_set_height(list, 110);
  }
  lv_obj_add_event_cb(dd_patterns, on_pattern_changed, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(dd_patterns, on_pattern_open, LV_EVENT_CLICKED, NULL);
  refresh_closed_text();

  // D15: nudged to (232,90), directly below the reflowed dropdown.
  ta_pattern_filter = lv_textarea_create(page);
  lv_textarea_set_one_line(ta_pattern_filter, true);
  lv_textarea_set_placeholder_text(ta_pattern_filter, "filter...");
  lv_obj_align(ta_pattern_filter, LV_ALIGN_TOP_LEFT, 232, 90);
  lv_obj_set_size(ta_pattern_filter, 212, 30);
  lv_obj_add_style(ta_pattern_filter, &style_dropdown, 0);
  lv_obj_add_event_cb(ta_pattern_filter, on_pattern_filter_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(ta_pattern_filter, on_ta_focused, LV_EVENT_FOCUSED, NULL);
  lv_obj_add_event_cb(ta_pattern_filter, on_ta_focused, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(ta_pattern_filter, on_ta_defocused, LV_EVENT_DEFOCUSED, NULL);
  lv_obj_add_event_cb(ta_pattern_filter, on_ta_defocused, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(ta_pattern_filter, on_ta_defocused, LV_EVENT_CANCEL, NULL);

  // INVERT @ (353,157) 95x16 + START/STOP @ (342,184) 113x30 (COMPONENT
  // LAYOUT). Both are primary actions -> inline cyan glow (D11).
  btn_invert = lv_btn_create(page);
  lv_obj_align(btn_invert, LV_ALIGN_TOP_LEFT, 353, 143);
  lv_obj_set_size(btn_invert, 95, 30);
  lv_obj_add_style(btn_invert, &style_btn, 0);
  lv_obj_set_style_radius(btn_invert, HOME_RADIUS, 0);
  lv_obj_set_style_shadow_width(btn_invert, 8, 0);
  lv_obj_set_style_shadow_color(btn_invert, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_shadow_opa(btn_invert, LV_OPA_50, 0);
  lv_obj_add_event_cb(btn_invert, on_invert_clicked, LV_EVENT_CLICKED, NULL);
  lbl_invert = lv_label_create(btn_invert);
  refresh_invert_label();
  lv_obj_center(lbl_invert);

  btn_run = lv_btn_create(page);
  lv_obj_align(btn_run, LV_ALIGN_TOP_LEFT, 342, 184);
  lv_obj_set_size(btn_run, 113, 30);
  lv_obj_add_style(btn_run, &style_btn, 0);
  lv_obj_set_style_radius(btn_run, HOME_RADIUS, 0);
  lv_obj_set_style_shadow_width(btn_run, 8, 0);
  lv_obj_set_style_shadow_color(btn_run, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_shadow_opa(btn_run, LV_OPA_50, 0);
  lv_obj_add_event_cb(btn_run, on_run_clicked, LV_EVENT_CLICKED, NULL);
  lbl_run = lv_label_create(btn_run);
  lv_label_set_text(lbl_run, s_running ? "STOP" : "START");
  lv_obj_center(lbl_run);

  // Error label — bottom-left under the arc.
  lbl_error = lv_label_create(page);
  lv_obj_add_style(lbl_error, &style_caption, 0);
  lv_label_set_text(lbl_error, "");
  lv_obj_align(lbl_error, LV_ALIGN_BOTTOM_LEFT, 2, -2);
  lv_obj_set_size(lbl_error, 220, 18);
  lv_label_set_long_mode(lbl_error, LV_LABEL_LONG_DOT);
  lv_obj_add_flag(lbl_error, LV_OBJ_FLAG_HIDDEN);

  // Cycle 7: WiFi link-status line — thin caption, bottom-right under the
  // action buttons. Shows IP/SSID/mode so the manual-IP discovery fallback
  // physically exists. Reuses style_caption (montserrat_12, muted text).
  lbl_link = lv_label_create(page);
  lv_obj_add_style(lbl_link, &style_caption, 0);
  lv_label_set_text(lbl_link, "WiFi ...");
  lv_obj_set_size(lbl_link, 230, 18);
  lv_label_set_long_mode(lbl_link, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(lbl_link, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(lbl_link, LV_ALIGN_BOTTOM_RIGHT, -2, -2);

  update_rpm_label(lv_arc_get_value(arc_rpm));
}


static void update_rpm_label(int32_t rpm) {
  if (!lbl_rpm_value) return;
  lv_label_set_text_fmt(lbl_rpm_value, "%ld", (long)rpm);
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
    s_on_rpm((uint32_t)rpm);
  }
}

static void on_pattern_changed(lv_event_t* e) {
  lv_obj_t* dd = lv_event_get_target_obj(e);
  if (s_suppress_pattern_cb) return;
  int row = (int)lv_dropdown_get_selected(dd);
  if (row >= (int)s_model.count) return;

  // A header row selects the next real row.
  if (s_model.rows[row].kind == ui::RowKind::Header) {
    const int next = ui::pickNextSelectable(&s_model, row);
    if (next < 0) return;
    s_suppress_pattern_cb = true;
    lv_dropdown_set_selected(dd, (uint16_t)next);
    s_suppress_pattern_cb = false;
    row = next;
  }
  const ui::PickRow& r = s_model.rows[row];
  switch (r.kind) {
    case ui::RowKind::Builtin:    if (s_on_pattern) s_on_pattern((uint8_t)r.index); break;
    case ui::RowKind::Registered: select_saved_row(r.index); break;
    case ui::RowKind::Stored:     load_stored_row(r.index); break;
    default: break;
  }
}


static void on_pattern_open(lv_event_t* e) {
  lv_obj_t* dd = lv_event_get_target_obj(e);
  lv_obj_t* list = lv_dropdown_get_list(dd);
  if (list) lv_obj_move_foreground(list);
}

void refresh_run_label() {
  if (!lbl_run) return;
  lv_label_set_text(lbl_run, s_running ? "STOP" : "START");
}

static void refresh_invert_label() {
  if (!lbl_invert) return;
  lv_label_set_text(lbl_invert, s_inverted ? "INVERT ON" : "INVERT OFF");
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
    s_suppress_rpm_cb = true;
    lv_arc_set_value(arc_rpm, (int32_t)rpm);
    update_rpm_label((int32_t)rpm);
    s_suppress_rpm_cb = false;

    if (lbl_rpm_value) {
      lv_obj_set_style_text_color(lbl_rpm_value, lv_color_hex(COL_WARN), 0);
      s_rpm_flash_until_ms = lv_tick_get() + 600;
    }
  }

  if (hasPattern) { s_last_pattern = pattern; s_have_pattern = true; }
  if (hasPattern && dd_patterns) {
    const int row = ui::pickFind(&s_model, ui::RowKind::Builtin, (int16_t)pattern);
    if (row >= 0) {
      s_suppress_pattern_cb = true;
      lv_dropdown_set_selected(dd_patterns, (uint16_t)row);
      s_suppress_pattern_cb = false;
    }
    refresh_closed_text();   // also when the filter hides the announced row
  }

  // Saved list or active saved pattern changed: one read, rebuild, reselect.
  // After the built-in reselect above, so an active saved row wins.
  if (hasSaved) resync_saved();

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
}

// =====================================================
// Pattern dropdown on PickerModel
// =====================================================

static const char* builtin_label(size_t i) {
  const PatternRef* p = PatternLibrary::builtinByIndex(i);
  if (!p) return "";
  const char* f = PatternLibrary::friendlyName(p->name_key);
  return f ? f : (p->name_key ? p->name_key : "");
}

// The only writer of the closed-box text. LVGL does not repaint a dropdown whose text pointer is
// unchanged, so the box is invalidated every time.
static void refresh_closed_text() {
  const char* stored = (s_stored.active >= 0 && s_stored.active < (int8_t)s_stored.count) ? s_stored.name[s_stored.active] : "";
  const char* saved = (s_saved.active >= 0 && s_saved.active < (int8_t)s_saved.count) ? s_saved.entry[s_saved.active].key : "";
  const char* built = s_have_pattern ? builtin_label(s_last_pattern) : "";
  snprintf(s_dd_closed, sizeof s_dd_closed, "%s", ui::pickActiveName(stored, saved, built));
  if (dd_patterns) lv_obj_invalidate(dd_patterns);
}

static void rebuild_pattern_dropdown_options(const char* filter) {
  if (!dd_patterns) return;
  static char opts[4096];
  const char* titles[5] = { s_stored.full ? "SAVED (more on device)" : "SAVED",
                            "Distributor", "Missing-tooth", "Crank+Cam", "Angular OEM" };
  size_t n = 0;
  for (int k = 0; k < (int)s_saved.count && k < (int)app::kSavedMax && n < kPickItemsCap; ++k)
    s_items[n++] = ui::PickItem{0, ui::RowKind::Registered, (int16_t)k, s_saved.entry[k].key, nullptr};
  for (int k = 0; k < (int)s_stored.count && k < (int)app::kStoredMax && n < kPickItemsCap; ++k)
    s_items[n++] = ui::PickItem{0, ui::RowKind::Stored, (int16_t)k, s_stored.name[k], nullptr};
  const size_t bn = PatternLibrary::builtinCount();
  for (size_t i = 0; i < bn && n < kPickItemsCap; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) continue;
    const char* friendly = PatternLibrary::friendlyName(p->name_key);
    const char* label = friendly ? friendly : p->name_key;
    if (!label) continue;
    s_items[n++] = ui::PickItem{ui::pickBuiltinSection(p->name_key, p->channel_mask), ui::RowKind::Builtin,
                                (int16_t)i, label, p->name_key};
  }
  ui::pickBuild(&s_model, s_items, n, titles, 5, filter);
  ui::pickOptions(&s_model, titles, opts, sizeof opts);
  lv_dropdown_set_options(dd_patterns, opts);
}

static void on_pattern_filter_changed(lv_event_t* e) {
  lv_obj_t* ta = lv_event_get_target_obj(e);
  const char* txt = lv_textarea_get_text(ta);
  strncpy(s_pattern_filter, txt ? txt : "", sizeof(s_pattern_filter) - 1);
  s_pattern_filter[sizeof(s_pattern_filter) - 1] = '\0';
  rebuild_pattern_dropdown_options(s_pattern_filter);
}

// Row that shows the current pattern: the active stored source, else the active saved entry,
// else the last built-in the owner announced; -1 when the filter hides it.
static int current_pattern_row() {
  if (s_stored.active >= 0 && s_stored.active < (int8_t)s_stored.count)
    return ui::pickFind(&s_model, ui::RowKind::Stored, s_stored.active);
  if (s_saved.active >= 0 && s_saved.active < (int8_t)s_saved.count)
    return ui::pickFind(&s_model, ui::RowKind::Registered, s_saved.active);
  if (!s_have_pattern) return -1;   // nothing announced yet: the list stays at its top
  return ui::pickFind(&s_model, ui::RowKind::Builtin, (int16_t)s_last_pattern);
}

static void resync_saved() {
  app_bus::readSaved(&s_saved);
  app_bus::readStored(&s_stored);
  if (!dd_patterns) return;
  s_suppress_pattern_cb = true;
  rebuild_pattern_dropdown_options(s_pattern_filter);
  const int row = current_pattern_row();
  if (row >= 0) lv_dropdown_set_selected(dd_patterns, (uint16_t)row);
  s_suppress_pattern_cb = false;
  refresh_closed_text();
}

// Send `key` as owned text in a command of type `t`. Any failure frees the text, reports the
// full queue and restores the list.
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

static void select_saved_row(int k) {
  if (k < 0 || k >= (int)s_saved.count || k >= (int)app::kSavedMax) return;
  send_owned_name(app::CmdType::SelectSaved, s_saved.entry[k].key);
}

static void load_stored_row(int k) {
  if (k < 0 || k >= (int)s_stored.count || k >= (int)app::kStoredMax) return;
  send_owned_name(app::CmdType::LoadStored, s_stored.name[k]);
}

}  // namespace uiint

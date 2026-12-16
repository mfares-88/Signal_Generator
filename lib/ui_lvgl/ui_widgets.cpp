// Shared widgets of the UI (plan 16 §6.7): styles, value box, numeric keypad, keyboard, page
// overlay, back header, live arc, status pill, the output-off/on helpers.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdlib.h>
#include <string.h>

#include "AppBus.h"

namespace uiint {

lv_style_t style_bg;
lv_style_t style_title;
lv_style_t style_caption;
lv_style_t style_value;
lv_style_t style_arc_main;
lv_style_t style_arc_indic;
lv_style_t style_dropdown;   // generalized: card/pane/input accent border + COL_SUNKEN fill
lv_style_t style_btn;        // shared OUTLINE button (1px accent border, transparent fill)

// On-screen keyboard for the filter textarea. Lazily created on
// lv_layer_top() the first time a textarea is focused (see ui_get_keyboard).
static lv_obj_t* kb_filter = nullptr;
// Modal numeric keypad (D8) — replaces spinbox steppers. The map MUST be a
// file-scope `static const char* const`: lv_buttonmatrix_set_map STORES the
// pointer (does NOT copy), so a stack-local array would dangle -> crash.
static const char* const kKeypadMap[] = {
  "1", "2", "3", "\n",
  "4", "5", "6", "\n",
  "7", "8", "9", "\n",
  "Clear", "0", LV_SYMBOL_BACKSPACE, "\n",
  "Back", "OK", ""
};
lv_obj_t* overlay_keypad    = nullptr;
static lv_obj_t* lbl_keypad_value  = nullptr;
static struct { lv_obj_t* target; int32_t min, max; char buf[16]; uint8_t len; } s_kp;

// Per-value-box keypad field descriptor (D9). lv_spinbox_get_range/get_min/
// get_max DO NOT EXIST in 9.2.2, so min/max/name are bound per box via
// lv_obj_set_user_data and read back in on_value_box_clicked. <=3 boxes/page,
// one page open at a time -> the array stays valid while the keypad is up.
struct KpField { int32_t min, max; const char* name; };
static KpField  s_kp_fields[8];
uint8_t  s_kp_field_n = 0;


// File-private forward declarations.
static void open_numeric_keypad(lv_obj_t* target_spin, const char* field_name, int32_t min, int32_t max);
static void close_numeric_keypad(bool commit);
static void keypad_update_display();
static void on_keypad_button_click(lv_event_t* e);
static void on_value_box_clicked(lv_event_t* e);

void init_styles() {
  static bool inited = false;
  if (inited) return;
  inited = true;

  // Flat surface == bg (Decision 10): no gradient, no glow anywhere.
  lv_style_init(&style_bg);
  lv_style_set_bg_color(&style_bg, lv_color_hex(COL_BG));
  lv_style_set_bg_grad_dir(&style_bg, LV_GRAD_DIR_NONE);
  lv_style_set_bg_opa(&style_bg, LV_OPA_COVER);

  // HUD header weight (page titles / keypad header), D11.
  lv_style_init(&style_title);
  lv_style_set_text_color(&style_title, lv_color_hex(COL_TEXT));
  lv_style_set_text_letter_space(&style_title, 2);
  lv_style_set_text_font(&style_title, &lv_font_montserrat_20);

  lv_style_init(&style_caption);
  lv_style_set_text_color(&style_caption, lv_color_hex(COL_MUTED));
  lv_style_set_text_font(&style_caption, &lv_font_montserrat_12);

  // Bold cyan HUD number (reference screenshot), D11.
  lv_style_init(&style_value);
  lv_style_set_text_color(&style_value, lv_color_hex(COL_ACCENT));
  lv_style_set_text_font(&style_value, &lv_font_montserrat_28);

  lv_style_init(&style_arc_main);
  lv_style_set_arc_width(&style_arc_main, 18);
  lv_style_set_arc_color(&style_arc_main, lv_color_hex(COL_SUNKEN));
  lv_style_set_arc_rounded(&style_arc_main, true);

  // Indicator: bright cyan fill, NO shadow (D11 — lv_draw_arc_dsc_t has no
  // shadow field; a true arc shadow-glow is not achievable in LVGL 9.2.2).
  lv_style_init(&style_arc_indic);
  lv_style_set_arc_width(&style_arc_indic, 18);
  lv_style_set_arc_color(&style_arc_indic, lv_color_hex(COL_ACCENT));
  lv_style_set_arc_rounded(&style_arc_indic, true);

  // Generalized card/pane/input: COL_SUNKEN fill + 1px accent-tinted border
  // (Decision 11), NO shadow.
  lv_style_init(&style_dropdown);
  lv_style_set_bg_color(&style_dropdown, lv_color_hex(COL_SUNKEN));
  lv_style_set_bg_grad_dir(&style_dropdown, LV_GRAD_DIR_NONE);
  lv_style_set_bg_opa(&style_dropdown, LV_OPA_COVER);
  lv_style_set_border_color(&style_dropdown, lv_color_hex(COL_ACCENT));
  lv_style_set_border_width(&style_dropdown, 1);
  lv_style_set_border_opa(&style_dropdown, LV_OPA_40);
  lv_style_set_text_color(&style_dropdown, lv_color_hex(COL_TEXT));
  lv_style_set_pad_all(&style_dropdown, 6);

  // Shared FILLED button (D11): cyan fill, dark-on-cyan label, 1px accent
  // border. NO shadow in the shared style — glow is applied INLINE only to
  // primary actions (review budget#5: confines per-draw sh_buf malloc/free to
  // ~2 buttons/screen since LV_DRAW_SW_SHADOW_CACHE_SIZE==0).
  lv_style_init(&style_btn);
  lv_style_set_bg_color(&style_btn, lv_color_hex(COL_ACCENT));
  lv_style_set_bg_opa(&style_btn, LV_OPA_COVER);
  lv_style_set_border_color(&style_btn, lv_color_hex(COL_ACCENT));
  lv_style_set_border_width(&style_btn, 1);
  lv_style_set_border_opa(&style_btn, LV_OPA_COVER);
  lv_style_set_text_color(&style_btn, lv_color_hex(COL_BG));
  lv_style_set_shadow_width(&style_btn, 0);
  lv_style_set_radius(&style_btn, 8);
}

// Absolute-layout value box (D9/D18): a caption + a tap-to-keypad spinbox,
// both DIRECT children of `parent` (no flex row). Used by Sweep.
void make_value_box(lv_obj_t* parent, const char* caption, lv_obj_t** out_spin,
                           int32_t min, int32_t max, int32_t initial,
                           int cap_x, int cap_y, int box_x, int box_y, int box_w, int box_h,
                           int digit_count) {
  lv_obj_t* lbl = lv_label_create(parent);
  lv_label_set_text(lbl, caption);
  lv_obj_add_style(lbl, &style_caption, 0);
  lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, cap_x, cap_y);

  lv_obj_t* spin = lv_spinbox_create(parent);
  // Set the digit format BEFORE the range so an explicit
  // wide range (e.g. teeth up to 65535 needs 5 digits) is not silently
  // re-clamped to 10^digit_count-1 by lv_spinbox_set_digit_format.
  lv_spinbox_set_digit_format(spin, (uint8_t)digit_count, 0);
  lv_spinbox_set_range(spin, min, max);
  lv_spinbox_set_value(spin, initial);
  lv_obj_set_size(spin, box_w, box_h);
  lv_obj_align(spin, LV_ALIGN_TOP_LEFT, box_x, box_y);
  lv_obj_add_style(spin, &style_dropdown, 0);

  // Suppress the edit caret + bind keypad (D9).
  lv_textarea_set_cursor_click_pos(spin, false);
  if (s_kp_field_n < (uint8_t)(sizeof(s_kp_fields) / sizeof(s_kp_fields[0]))) {
    KpField* f = &s_kp_fields[s_kp_field_n++];
    f->min = min; f->max = max; f->name = caption;
    lv_obj_set_user_data(spin, f);
    lv_obj_add_event_cb(spin, on_value_box_clicked, LV_EVENT_CLICKED, NULL);
  }

  if (out_spin) *out_spin = spin;
}

// Tap a value box -> open the modal keypad with the bound field's limits/name.
static void on_value_box_clicked(lv_event_t* e) {
  lv_obj_t* spin = lv_event_get_target_obj(e);
  KpField* f = (KpField*)lv_obj_get_user_data(spin);
  if (f) open_numeric_keypad(spin, f->name, f->min, f->max);
}


// =====================================================
// E-core-6 — Back-stops-output helper + shared page chrome
// =====================================================

// Idempotent: stops output without touching s_pending_*. Wired into every
// page Back handler and the Sweep STOP button (Decision 3).
void ui_force_output_off() {
  if (!s_running) return;
  s_running = false;
  refresh_run_label();
  if (s_on_run) s_on_run(false);
}

// Symmetric idempotent START primitive (D1). Re-tapping a page START while
// already running re-sends config (legit mid-run reconfigure) but never
// double-fires a Start command because this early-returns when already running (D3).
void ui_force_output_on() {
  if (s_running) return;
  s_running = true;
  refresh_run_label();
  if (s_on_run) s_on_run(true);
}

// ON/OFF status pill content (D7). Pill chrome (bg/border/font) is set once at
// creation; this only flips the text + color + opa. Driven from each page's
// 100ms tick (heartbeat) AND immediately in each START/STOP handler.
void update_status_pill(lv_obj_t* lbl) {
  if (!lbl) return;
  if (s_running) {
    lv_label_set_text(lbl, "ON");
    lv_obj_set_style_text_color(lbl, lv_color_hex(COL_ACCENT), 0);
    lv_obj_set_style_text_opa(lbl, LV_OPA_COVER, 0);
  } else {
    lv_label_set_text(lbl, "OFF");
    lv_obj_set_style_text_color(lbl, lv_color_hex(COL_MUTED), 0);
    lv_obj_set_style_text_opa(lbl, LV_OPA_70, 0);
  }
}

// Pill chrome factory (D7): a small rounded COL_SUNKEN label with a 1px accent
// border + montserrat_14 centered text, aligned at (x,y) on `parent`. The
// caller stores the returned label and drives it via update_status_pill().
lv_obj_t* make_status_pill(lv_obj_t* parent, int x, int y) {
  lv_obj_t* lbl = lv_label_create(parent);
  lv_obj_set_size(lbl, 64, 24);
  lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, x, y);
  lv_obj_set_style_bg_color(lbl, lv_color_hex(COL_SUNKEN), 0);
  lv_obj_set_style_bg_opa(lbl, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(lbl, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_border_width(lbl, 1, 0);
  lv_obj_set_style_border_opa(lbl, LV_OPA_40, 0);
  lv_obj_set_style_radius(lbl, 12, 0);
  lv_obj_set_style_pad_all(lbl, 3, 0);
  lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
  update_status_pill(lbl);
  return lbl;
}

// Full-screen LV_OPA_COVER overlay on screen_main, above the tabview so it
// hides the 44px tab bar (Decision 2). SCROLLABLE cleared on the overlay.
lv_obj_t* make_page_overlay(lv_obj_t** slot, uint32_t bg_opa) {
  lv_obj_t* ov = lv_obj_create(screen_main);
  *slot = ov;
  lv_obj_set_size(ov, lv_pct(100), lv_pct(100));
  lv_obj_set_style_bg_color(ov, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(ov, bg_opa, 0);
  lv_obj_set_style_border_width(ov, 0, 0);
  lv_obj_set_style_pad_all(ov, 8, 0);
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  return ov;
}

// Top-left '< Back' header (>=40px hit, Decision 13) + a centered title.
// Returns nothing useful; caller wires back_cb.
lv_obj_t* make_back_header(lv_obj_t* parent, const char* title, lv_event_cb_t back_cb) {
  lv_obj_t* btnBack = lv_btn_create(parent);
  lv_obj_set_size(btnBack, 72, 40);
  lv_obj_align(btnBack, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_add_style(btnBack, &style_btn, 0);
  lv_obj_add_event_cb(btnBack, back_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t* lblBack = lv_label_create(btnBack);
  lv_label_set_text(lblBack, LV_SYMBOL_LEFT " Back");
  lv_obj_set_style_text_font(lblBack, &lv_font_montserrat_14, 0);
  lv_obj_center(lblBack);

  lv_obj_t* lblTitle = lv_label_create(parent);
  lv_label_set_text(lblTitle, title);
  lv_obj_add_style(lblTitle, &style_title, 0);
  lv_obj_align(lblTitle, LV_ALIGN_TOP_MID, 0, 8);
  return btnBack;
}

// Lazy page-local live RPM arc (Decision 14). NOT arc_rpm. Read-only
// indicator: ADV_HITTEST off, no value event.
lv_obj_t* make_page_live_arc(lv_obj_t* parent) {
  lv_obj_t* a = lv_arc_create(parent);
  lv_obj_set_size(a, 160, 160);
  lv_arc_set_rotation(a, 135);
  lv_arc_set_bg_angles(a, 0, 270);
  lv_arc_set_mode(a, kArcReverse ? LV_ARC_MODE_REVERSE : LV_ARC_MODE_NORMAL);
  lv_arc_set_range(a, 100, 6000);
  lv_arc_set_value(a, 100);
  lv_obj_add_style(a, &style_arc_main, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, 12, LV_PART_MAIN);
  lv_obj_add_style(a, &style_arc_indic, LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(a, 12, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_border_width(a, 0, LV_PART_KNOB);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);  // read-only indicator
  return a;
}

// Gate-dim the indicator / show 0 when output is stopped (Decision 14) so a
// stopped output never displays a misleading non-zero RPM. When stopped the
// arc floors to 100 @ OPA_30. RPM is constrained to the arc range [100,6000] before display.
uint32_t live_rpm_clamped() {
  app::Live lv_live{};
  app_bus::readLive(&lv_live);
  uint32_t r = lv_live.rpm_now;
  if (r < 100u) r = 100u;
  if (r > 6000u) r = 6000u;
  return r;
}

void update_live_arc(lv_obj_t* arc) {
  if (!arc) return;
  if (s_running) {
    lv_arc_set_value(arc, (int32_t)live_rpm_clamped());
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
  } else {
    lv_arc_set_value(arc, 100);  // floor of range == visually empty
    lv_obj_set_style_arc_opa(arc, LV_OPA_30, LV_PART_INDICATOR);
  }
}

// ---- On-screen keyboard (R3) ----
//
// One lazily-created keyboard on lv_layer_top(), shared by the filter and
// textarea. The project default font (dejavu_16_persian_hebrew,
// lv_conf.h:522) lacks the LV_SYMBOL_* glyphs, so the keyboard's special
// keys render as tofu — we MUST force montserrat_14 which carries them.
lv_obj_t* ui_get_keyboard() {
  if (kb_filter) return kb_filter;
  kb_filter = lv_keyboard_create(lv_layer_top());
  lv_keyboard_set_mode(kb_filter, LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_size(kb_filter, (int32_t)s_screen_w, 116);
  lv_obj_align(kb_filter, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_text_font(kb_filter, &lv_font_montserrat_14, 0);
  // New HUD palette (D11): COL_SURFACE base + accent border; FILLED action
  // keys (LV_PART_ITEMS) — dark-on-cyan, NO per-key shadow.
  lv_obj_set_style_bg_color(kb_filter, lv_color_hex(COL_SURFACE), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(kb_filter, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_color(kb_filter, lv_color_hex(COL_ACCENT), LV_PART_MAIN);
  lv_obj_set_style_border_opa(kb_filter, LV_OPA_40, LV_PART_MAIN);
  lv_obj_set_style_border_width(kb_filter, 1, LV_PART_MAIN);
  lv_obj_set_style_bg_color(kb_filter, lv_color_hex(COL_ACCENT), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(kb_filter, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_text_color(kb_filter, lv_color_hex(COL_BG), LV_PART_ITEMS);
  lv_obj_set_style_border_color(kb_filter, lv_color_hex(COL_ACCENT), LV_PART_ITEMS);
  lv_obj_set_style_border_width(kb_filter, 1, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(kb_filter, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(kb_filter, 6, LV_PART_ITEMS);
  lv_obj_add_flag(kb_filter, LV_OBJ_FLAG_HIDDEN);
  return kb_filter;
}

// Bind the textarea BEFORE unhiding: the keyboard only forwards READY/CANCEL
// (its OK / close keys) to a bound textarea (lv_keyboard.c:356-374).
void kb_show_for(lv_obj_t* ta) {
  lv_obj_t* kb = ui_get_keyboard();
  if (!kb || !ta) return;
  lv_keyboard_set_textarea(kb, ta);
  lv_obj_move_foreground(kb);
  lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
}

void kb_hide() {
  if (!kb_filter) return;
  lv_keyboard_set_textarea(kb_filter, NULL);  // drop the binding first
  lv_obj_add_flag(kb_filter, LV_OBJ_FLAG_HIDDEN);
}

void on_ta_focused(lv_event_t* e) {
  lv_obj_t* ta = lv_event_get_target_obj(e);
  kb_show_for(ta);
}

void on_ta_defocused(lv_event_t* e) {
  LV_UNUSED(e);
  kb_hide();
}

// =====================================================
// Modal numeric keypad (D8) — full-screen overlay on lv_layer_top(),
// replaces the spinbox steppers. Single-modal: kb_hide() on open.
// =====================================================

// Repaint the live value label from s_kp.buf ("0" when empty).
static void keypad_update_display() {
  if (!lbl_keypad_value) return;
  lv_label_set_text(lbl_keypad_value, s_kp.len ? s_kp.buf : "0");
}

// commit: clamp buf to [min,max] and write into the target spinbox; discard
// otherwise. Always tears down the overlay (D8).
static void close_numeric_keypad(bool commit) {
  if (commit && s_kp.target) {
    long v = strtol(s_kp.buf, NULL, 10);
    if (v < s_kp.min) v = s_kp.min;
    if (v > s_kp.max) v = s_kp.max;
    lv_spinbox_set_value(s_kp.target, (int32_t)v);
  }
  if (overlay_keypad) { lv_obj_del(overlay_keypad); overlay_keypad = nullptr; }
  lbl_keypad_value = nullptr;
  s_kp.target = nullptr;
}

// VALUE_CHANGED dispatch (D8): get_selected_button -> get_button_text -> strcmp.
static void on_keypad_button_click(lv_event_t* e) {
  lv_obj_t* bm = lv_event_get_target_obj(e);
  uint32_t id = lv_buttonmatrix_get_selected_button(bm);
  if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
  const char* t = lv_buttonmatrix_get_button_text(bm, id);
  if (!t) return;

  if (strcmp(t, "OK") == 0) { close_numeric_keypad(true); return; }
  if (strcmp(t, "Back") == 0) { close_numeric_keypad(false); return; }
  if (strcmp(t, "Clear") == 0) { s_kp.len = 0; s_kp.buf[0] = '\0'; }
  else if (strcmp(t, LV_SYMBOL_BACKSPACE) == 0) {
    if (s_kp.len) s_kp.buf[--s_kp.len] = '\0';
  } else if (t[0] >= '0' && t[0] <= '9' && t[1] == '\0') {
    if (s_kp.len < 8) { s_kp.buf[s_kp.len++] = t[0]; s_kp.buf[s_kp.len] = '\0'; }
  }
  keypad_update_display();
}

// Open the modal over `target_spin`, seeded empty, header "name (min-max)".
static void open_numeric_keypad(lv_obj_t* target_spin, const char* field_name, int32_t min, int32_t max) {
  if (overlay_keypad) return;            // single-modal
  kb_hide();                             // hide on-screen keyboard first

  s_kp.target = target_spin;
  s_kp.min = min;
  s_kp.max = max;
  s_kp.len = 0;
  s_kp.buf[0] = '\0';

  overlay_keypad = lv_obj_create(lv_layer_top());
  lv_obj_set_size(overlay_keypad, lv_pct(100), lv_pct(100));
  lv_obj_set_style_bg_color(overlay_keypad, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(overlay_keypad, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(overlay_keypad, 0, 0);
  lv_obj_set_style_pad_all(overlay_keypad, 12, 0);
  lv_obj_clear_flag(overlay_keypad, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* hdr = lv_label_create(overlay_keypad);
  lv_obj_add_style(hdr, &style_title, 0);
  lv_label_set_text_fmt(hdr, "%s  (%ld-%ld)", field_name ? field_name : "",
                        (long)min, (long)max);
  lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 8);

  lbl_keypad_value = lv_label_create(overlay_keypad);
  lv_obj_add_style(lbl_keypad_value, &style_value, 0);
  lv_label_set_text(lbl_keypad_value, "0");
  lv_obj_align(lbl_keypad_value, LV_ALIGN_TOP_MID, 0, 44);

  lv_obj_t* bm = lv_buttonmatrix_create(overlay_keypad);
  lv_buttonmatrix_set_map(bm, kKeypadMap);
  lv_obj_set_size(bm, 300, 216);
  lv_obj_align(bm, LV_ALIGN_BOTTOM_MID, 0, 0);
  // Force montserrat_14 so LV_SYMBOL_BACKSPACE renders (default font lacks it).
  lv_obj_set_style_text_font(bm, &lv_font_montserrat_14, 0);
  lv_obj_set_style_bg_opa(bm, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(bm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(bm, 0, LV_PART_MAIN);
  // FILLED keys (D11): dark-on-cyan, no per-key shadow.
  lv_obj_set_style_bg_color(bm, lv_color_hex(COL_ACCENT), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(bm, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_text_color(bm, lv_color_hex(COL_BG), LV_PART_ITEMS);
  lv_obj_set_style_border_color(bm, lv_color_hex(COL_ACCENT), LV_PART_ITEMS);
  lv_obj_set_style_border_width(bm, 1, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(bm, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(bm, 6, LV_PART_ITEMS);
  lv_obj_add_event_cb(bm, on_keypad_button_click, LV_EVENT_VALUE_CHANGED, NULL);

  // Inline cyan glow on the primary actions only — OK + Back (D11).
  const lv_style_selector_t items_pressed = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_PRESSED;
  lv_obj_set_style_shadow_width(bm, 8, items_pressed);
  lv_obj_set_style_shadow_color(bm, lv_color_hex(COL_ACCENT), items_pressed);
  lv_obj_set_style_shadow_opa(bm, LV_OPA_50, items_pressed);

  keypad_update_display();
}

}  // namespace uiint

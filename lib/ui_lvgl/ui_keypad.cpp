// Numeric keypad modal (cycle 17 G6, plan 17 §5.9, addendum 17.a §4.3). Full-screen opaque overlay
// on lv_layer_top(): a readout column (caption, value, unit, range) beside one 4x4 button matrix.
// The two are cells of a grid with columns FR(1) and FR(2), so nothing can cover the readout.
// Every size comes from Metrics or from grid fractions; no pixel size is written here.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdio.h>
#include <string.h>

#include "Metrics.h"
#include "NumEntry.h"
#include "app_core/UiPolicy.h"
#include "board.h"

namespace uiint {

lv_obj_t* overlay_keypad = nullptr;

namespace {

// lv_buttonmatrix_set_map STORES the pointer: both maps are file-scope.
const char* const kMapPlain[] = {
  "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
  "4", "5", "6", "CLR", "\n",
  "7", "8", "9", "Cancel", "\n",
  "0", "OK", ""
};
const char* const kMapSigned[] = {
  "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
  "4", "5", "6", "CLR", "\n",
  "7", "8", "9", "Cancel", "\n",
  "+/-", "0", ".", "OK", ""
};
constexpr uint32_t kOkPlain = 13, kOkSigned = 15;

struct Kp {
  ui::NumEntry entry;
  KeypadReq    req;
  lv_obj_t*    value;
  lv_obj_t*    matrix;
  uint32_t     ok_id;
};
Kp s_kp;

const ui::Metrics& metrics() {
  const board::BoardCaps& c = board::caps();
  return ui::metricsFor(app::uiClassFor(c.display_width, c.display_height, c.display_diag_mm));
}

const lv_font_t* font_for(uint8_t px) {
  if (px >= 28) return &lv_font_montserrat_28;
  if (px >= 20) return &lv_font_montserrat_20;
  if (px >= 16) return &lv_font_montserrat_16;
  return &lv_font_montserrat_14;
}

void close_keypad() {
  // Keys fire on release; the finger may still be on the glass for a scan or two. Make the
  // input device ignore it until it lifts, so nothing behind the overlay is pressed.
  lv_indev_t* in = lv_indev_active();
  if (in) lv_indev_wait_release(in);
  if (overlay_keypad) { lv_obj_delete(overlay_keypad); overlay_keypad = nullptr; }
  s_kp.value = nullptr;
  s_kp.matrix = nullptr;
}

// Readout text and colour by state; OK is enabled for Fresh and Valid only.
void refresh_display() {
  if (!s_kp.value) return;
  const ui::NumState st = ui::numState(&s_kp.entry);
  const char* t = ui::numText(&s_kp.entry);
  lv_label_set_text(s_kp.value, t[0] ? t : "-");
  uint32_t col = COL_ACCENT;
  if (st == ui::NumState::Fresh || st == ui::NumState::Empty) col = COL_MUTED;
  else if (st == ui::NumState::TooHigh) col = COL_WARN;
  lv_obj_set_style_text_color(s_kp.value, lv_color_hex(col), 0);
  if (st == ui::NumState::Fresh || st == ui::NumState::Valid)
    lv_buttonmatrix_clear_button_ctrl(s_kp.matrix, s_kp.ok_id, LV_BUTTONMATRIX_CTRL_DISABLED);
  else
    lv_buttonmatrix_set_button_ctrl(s_kp.matrix, s_kp.ok_id, LV_BUTTONMATRIX_CTRL_DISABLED);
}

void on_key(lv_event_t* e) {
  lv_obj_t* bm = lv_event_get_target_obj(e);
  const uint32_t id = lv_buttonmatrix_get_selected_button(bm);
  if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
  const char* t = lv_buttonmatrix_get_button_text(bm, id);
  if (!t) return;
  if (strcmp(t, "Cancel") == 0) { close_keypad(); return; }
  if (strcmp(t, "OK") == 0) {
    int32_t v = 0;
    if (!ui::numCommit(&s_kp.entry, &v)) return;   // disabled key: nothing to commit
    const KeypadReq r = s_kp.req;
    close_keypad();
    if (r.commit) r.commit(r.ctx, v);
    return;
  }
  if (strcmp(t, "CLR") == 0) ui::numClear(&s_kp.entry);
  else if (strcmp(t, LV_SYMBOL_BACKSPACE) == 0) ui::numBackspace(&s_kp.entry);
  else if (strcmp(t, "+/-") == 0) ui::numSign(&s_kp.entry);
  else if (strcmp(t, ".") == 0) ui::numPoint(&s_kp.entry);
  else if (t[0] >= '0' && t[0] <= '9' && t[1] == '\0') ui::numDigit(&s_kp.entry, (uint8_t)(t[0] - '0'));
  refresh_display();
}

lv_obj_t* readout_label(lv_obj_t* col, const char* text, const lv_font_t* font, uint32_t colour) {
  lv_obj_t* l = lv_label_create(col);
  lv_label_set_text(l, text);
  lv_obj_set_width(l, lv_pct(100));
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(colour), 0);
  return l;
}

}  // namespace

void open_keypad(const KeypadReq& r) {
  if (overlay_keypad) return;   // single modal: a second open leaves the value
  kb_hide();
  const ui::Metrics& m = metrics();
  s_kp.req = r;
  ui::numBegin(&s_kp.entry, r.min, r.max, r.initial, r.decimals);
  const bool signed_row = r.decimals > 0 || r.min < 0;
  s_kp.ok_id = signed_row ? kOkSigned : kOkPlain;

  static int32_t col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST};
  static int32_t row_dsc[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  overlay_keypad = lv_obj_create(lv_layer_top());
  lv_obj_set_size(overlay_keypad, lv_pct(100), lv_pct(100));
  lv_obj_set_style_bg_color(overlay_keypad, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(overlay_keypad, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(overlay_keypad, 0, 0);
  lv_obj_set_style_radius(overlay_keypad, 0, 0);
  lv_obj_set_style_pad_all(overlay_keypad, m.pad, 0);
  lv_obj_set_style_pad_column(overlay_keypad, m.gap, 0);
  lv_obj_clear_flag(overlay_keypad, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_grid_dsc_array(overlay_keypad, col_dsc, row_dsc);

  // Readout column: caption, value, unit, range line.
  lv_obj_t* col = lv_obj_create(overlay_keypad);
  lv_obj_set_grid_cell(col, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(col, 0, 0);
  lv_obj_set_style_pad_all(col, 0, 0);
  lv_obj_set_style_pad_row(col, m.gap, 0);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  readout_label(col, r.caption ? r.caption : "", font_for(m.font_body), COL_TEXT);
  s_kp.value = readout_label(col, "", font_for(m.font_value), COL_MUTED);
  if (r.unit && r.unit[0]) readout_label(col, r.unit, font_for(m.font_label), COL_MUTED);
  char range[48];
  if (r.decimals == 0) snprintf(range, sizeof range, "%ld - %ld", (long)r.min, (long)r.max);
  else snprintf(range, sizeof range, "%ld - %ld (x10^-%u)", (long)r.min, (long)r.max, (unsigned)r.decimals);
  readout_label(col, range, font_for(m.font_label), COL_MUTED);

  lv_obj_t* bm = lv_buttonmatrix_create(overlay_keypad);
  s_kp.matrix = bm;
  lv_obj_set_grid_cell(bm, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_buttonmatrix_set_map(bm, signed_row ? kMapSigned : kMapPlain);
  lv_buttonmatrix_set_button_ctrl_all(bm, LV_BUTTONMATRIX_CTRL_CLICK_TRIG);   // act on release
  if (!signed_row) lv_buttonmatrix_set_button_width(bm, 12, 3);   // "0" takes three units, OK one
  lv_obj_set_style_text_font(bm, font_for(m.font_body), 0);
  lv_obj_set_style_bg_opa(bm, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(bm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(bm, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(bm, m.gap, LV_PART_MAIN);
  lv_obj_set_style_pad_column(bm, m.gap, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bm, lv_color_hex(COL_ACCENT), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(bm, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_text_color(bm, lv_color_hex(COL_BG), LV_PART_ITEMS);
  lv_obj_set_style_border_width(bm, 0, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(bm, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(bm, m.radius, LV_PART_ITEMS);
  const lv_style_selector_t items_disabled = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_DISABLED;
  lv_obj_set_style_bg_color(bm, lv_color_hex(COL_SUNKEN), items_disabled);
  lv_obj_set_style_text_color(bm, lv_color_hex(COL_MUTED), items_disabled);
  const lv_style_selector_t items_pressed = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_PRESSED;
  lv_obj_set_style_bg_color(bm, lv_color_hex(COL_TEXT), items_pressed);
  lv_obj_add_event_cb(bm, on_key, LV_EVENT_VALUE_CHANGED, nullptr);

  refresh_display();
}

}  // namespace uiint

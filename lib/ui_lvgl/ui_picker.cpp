// Pattern picker (plan 19 R2, D5, D19, D20; addendum 17.a §4.6): a full-screen modal opened from
// HOME. A side column (Back, search, page keys) beside the section chips and one lv_table that
// shows the rows of the chosen section. The table never scrolls: it shows as many rows as fit, and
// the page keys move through the rest, so every row on screen is a real, audited touch target.
// The picker copies what it shows (kind, built-in index, name) and a row is identified by that
// copy, never by an index into HOME's arrays. It keeps no selection of its own: the highlighted
// row is the owner's active entry, so a refused load leaves nothing selected. Sizes come from
// Metrics, grid or flex fractions and the table geometry; no pixel size is written here.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdio.h>
#include <string.h>

#include "AppBus.h"
#include "PatternLibrary.h"
#include "PickerModel.h"

namespace uiint {

namespace {

constexpr uint8_t kSections = 5;
constexpr size_t kItemsCap = app::kSavedMax + app::kStoredMax + 128;
constexpr size_t kFilterCap = 32;

// lv_buttonmatrix_set_map STORES the pointer: the map is file-scope.
const char* const kChipMap[] = {"SAVED", "Dist.", "Tooth", "Cr+Cam", "OEM", ""};
const char* const kTitleSaved = "SAVED";
const char* const kTitleSavedMore = "SAVED (more on device)";

lv_obj_t* overlay_picker = nullptr;
lv_obj_t* seg_chips = nullptr;
lv_obj_t* tbl = nullptr;
lv_obj_t* ta_search = nullptr;
lv_obj_t* lbl_page = nullptr;
lv_obj_t* btn_prev = nullptr;
lv_obj_t* btn_next = nullptr;

// What the picker shows: its own copies (D19).
ui::PickItem s_items[kItemsCap];
size_t s_item_n = 0;
char s_names[app::kSavedMax + app::kStoredMax][app::kKeyBufLen];
const char* s_titles[kSections] = {kTitleSaved, "Distributor", "Missing-tooth", "Crank+Cam", "Angular OEM"};
ui::PickModel s_model;
uint16_t s_view[ui::kPickRowsMax];   // model rows of the chosen section, or of every section when searching
uint16_t s_view_n = 0;
bool s_more = false;                // the stored scan stopped before the end of the directory
ui::RowKind s_act_kind = ui::RowKind::Header;   // Header = nothing is active
int16_t s_act_index = -1;
uint8_t s_act_section = 0;

uint8_t s_section = 0;
uint16_t s_first = 0;      // view position of the first row on the page
uint16_t s_per_page = 1;   // rows that fit
char s_filter[kFilterCap] = {0};
void (*s_on_pick)(ui::RowKind, int16_t, const char*) = nullptr;

bool searching() { return s_filter[0] != '\0'; }

// Copy the rows out of the owner's lists; the built-in rows are the library's own static text.
void load_items(const PickerCfg& c) {
  size_t n = 0, nn = 0;
  const app::SavedList* sv = c.saved;
  const app::StoredList* st = c.stored;
  s_act_kind = ui::RowKind::Header;
  s_act_index = -1;
  s_act_section = 0;
  s_more = st && st->full;
  s_titles[0] = s_more ? kTitleSavedMore : kTitleSaved;
  if (sv) {
    for (int k = 0; k < (int)sv->count && k < (int)app::kSavedMax && n < kItemsCap; ++k, ++nn) {
      snprintf(s_names[nn], sizeof s_names[nn], "%s", sv->entry[k].key);
      s_items[n++] = ui::PickItem{0, ui::RowKind::Registered, (int16_t)k, s_names[nn], nullptr};
    }
  }
  if (st) {
    for (int k = 0; k < (int)st->count && k < (int)app::kStoredMax && n < kItemsCap; ++k, ++nn) {
      snprintf(s_names[nn], sizeof s_names[nn], "%s", st->name[k]);
      s_items[n++] = ui::PickItem{0, ui::RowKind::Stored, (int16_t)k, s_names[nn], nullptr};
    }
  }
  const size_t bn = PatternLibrary::builtinCount();
  for (size_t i = 0; i < bn && n < kItemsCap; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) continue;
    const char* friendly = PatternLibrary::friendlyName(p->name_key);
    const char* label = friendly ? friendly : p->name_key;
    if (!label) continue;
    const uint8_t sec = ui::pickBuiltinSection(p->name_key, p->channel_mask);
    s_items[n++] = ui::PickItem{sec, ui::RowKind::Builtin, (int16_t)i, label, p->name_key};
    if ((int16_t)i == c.builtin_active) { s_act_kind = ui::RowKind::Builtin; s_act_index = (int16_t)i; s_act_section = sec; }
  }
  s_item_n = n;
  // The active entry as the owner reports it: the stored source wins, then the saved entry, then
  // the announced built-in (the same order as the HOME button's name).
  if (st && st->active >= 0 && st->active < (int8_t)st->count) {
    s_act_kind = ui::RowKind::Stored; s_act_index = st->active; s_act_section = 0;
  } else if (sv && sv->active >= 0 && sv->active < (int8_t)sv->count) {
    s_act_kind = ui::RowKind::Registered; s_act_index = sv->active; s_act_section = 0;
  }
}

void build_view() {
  ui::pickBuild(&s_model, s_items, s_item_n, s_titles, kSections, s_filter);
  s_view_n = 0;
  for (uint16_t r = 0; r < s_model.count; ++r) {
    const ui::PickRow& row = s_model.rows[r];
    if (searching() || (row.kind != ui::RowKind::Header && row.section == s_section)) s_view[s_view_n++] = r;
  }
}

int view_find_active() {
  for (uint16_t i = 0; i < s_view_n; ++i) {
    const ui::PickRow& row = s_model.rows[s_view[i]];
    if (row.kind == s_act_kind && row.index == s_act_index) return i;
  }
  return -1;
}

// Lay the table out for the rows that fit, then fill the page.
void render() {
  if (!overlay_picker || !tbl) return;
  const ui::Metrics& m = ui_metrics();
  if (seg_chips) {
    if (searching()) lv_obj_add_flag(seg_chips, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(seg_chips, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_update_layout(overlay_picker);
  const int32_t h = lv_obj_get_content_height(tbl);
  uint16_t per = (uint16_t)(h / (int32_t)m.list_row_h);
  if (per < 1) per = 1;
  s_per_page = per;
  const int32_t rh = h / per;
  const lv_font_t* f = font_px(m.font_body);
  const int32_t lh = lv_font_get_line_height(f);
  // A row is exactly rh high: one line sits in the middle, a long name wraps to two lines, and a
  // third line is cut rather than growing the row past the page.
  const int32_t pad_v = rh > 2 * lh ? (rh - 2 * lh) / 2 : 0;
  lv_obj_set_style_min_height(tbl, rh, LV_PART_ITEMS);
  lv_obj_set_style_max_height(tbl, rh, LV_PART_ITEMS);
  lv_obj_set_style_pad_top(tbl, pad_v, LV_PART_ITEMS);
  lv_obj_set_style_pad_bottom(tbl, pad_v, LV_PART_ITEMS);
  lv_table_set_column_count(tbl, 2);
  lv_table_set_column_width(tbl, 0, lv_obj_get_content_width(tbl) - (int32_t)m.min_target);
  lv_table_set_column_width(tbl, 1, m.min_target);

  const uint16_t pages = s_view_n ? (uint16_t)((s_view_n + per - 1) / per) : 1;
  if (s_first >= s_view_n) s_first = s_view_n ? (uint16_t)(((s_view_n - 1) / per) * per) : 0;
  s_first = (uint16_t)((s_first / per) * per);
  const uint16_t page = (uint16_t)(s_first / per);
  const uint16_t shown = s_view_n > s_first ? (uint16_t)((s_view_n - s_first < per) ? (s_view_n - s_first) : per) : 0;

  lv_table_set_row_count(tbl, shown ? shown : 1);
  if (shown == 0) {
    lv_table_set_cell_value(tbl, 0, 0, "(none)");
    lv_table_set_cell_value(tbl, 0, 1, "");
  }
  for (uint16_t i = 0; i < shown; ++i) {
    const ui::PickRow& row = s_model.rows[s_view[s_first + i]];
    if (row.kind == ui::RowKind::Header) {
      lv_table_set_cell_value_fmt(tbl, i, 0, "-- %s --", row.label ? row.label : "");
      lv_table_set_cell_value(tbl, i, 1, "");
    } else {
      lv_table_set_cell_value(tbl, i, 0, row.label ? row.label : "");
      const bool active = row.kind == s_act_kind && row.index == s_act_index;
      lv_table_set_cell_value(tbl, i, 1, active ? LV_SYMBOL_OK : "");
    }
  }
  lv_label_set_text_fmt(lbl_page, s_more ? "%u/%u\nmore on device" : "%u/%u", (unsigned)(page + 1), (unsigned)pages);
  if (page == 0) lv_obj_add_state(btn_prev, LV_STATE_DISABLED); else lv_obj_clear_state(btn_prev, LV_STATE_DISABLED);
  if (page + 1 >= pages) lv_obj_add_state(btn_next, LV_STATE_DISABLED); else lv_obj_clear_state(btn_next, LV_STATE_DISABLED);
  lv_obj_invalidate(tbl);
}

void rebuild(bool to_active) {
  build_view();
  s_first = 0;
  if (to_active && !searching()) {
    const int pos = view_find_active();
    if (pos >= 0) s_first = (uint16_t)pos;   // render() snaps it to its page
  }
  render();
}

void on_back(lv_event_t* e) {
  LV_UNUSED(e);
  close_picker();
}

void on_chip(lv_event_t* e) {
  LV_UNUSED(e);
  s_section = (uint8_t)segmented_selected(seg_chips);
  rebuild(true);
}

void on_search(lv_event_t* e) {
  lv_obj_t* ta = lv_event_get_target_obj(e);
  const char* t = lv_textarea_get_text(ta);
  snprintf(s_filter, sizeof s_filter, "%s", t ? t : "");
  rebuild(false);
}

void on_page(lv_event_t* e) {
  const int dir = (int)(intptr_t)lv_event_get_user_data(e);
  if (dir < 0) s_first = s_first > s_per_page ? (uint16_t)(s_first - s_per_page) : 0;
  else if ((uint32_t)s_first + s_per_page < s_view_n) s_first = (uint16_t)(s_first + s_per_page);
  render();
}

// A row was released. The row is copied before the picker is closed (D19).
void on_table_changed(lv_event_t* e) {
  lv_obj_t* t = lv_event_get_target_obj(e);
  uint32_t row = 0, col = 0;
  lv_table_get_selected_cell(t, &row, &col);
  const uint32_t pos = (uint32_t)s_first + row;
  if (pos >= s_view_n) return;
  const ui::PickRow& pr = s_model.rows[s_view[pos]];
  if (pr.kind == ui::RowKind::Header) return;
  const ui::RowKind kind = pr.kind;
  const int16_t builtin = kind == ui::RowKind::Builtin ? pr.index : (int16_t)-1;
  char key[app::kKeyBufLen];
  key[0] = '\0';
  if (kind != ui::RowKind::Builtin) snprintf(key, sizeof key, "%s", pr.label ? pr.label : "");
  void (*cb)(ui::RowKind, int16_t, const char*) = s_on_pick;
  close_picker();
  if (cb) cb(kind, builtin, key);
}

lv_obj_t* plain(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

lv_obj_t* page_key(lv_obj_t* row, const char* sym, int dir) {
  lv_obj_t* b = lv_button_create(row);
  const ui::Metrics& m = ui_metrics();
  lv_obj_set_flex_grow(b, 1);
  lv_obj_set_height(b, lv_pct(100));
  lv_obj_add_style(b, &style_btn_outline, 0);
  lv_obj_set_style_radius(b, m.radius, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(COL_SUNKEN), LV_STATE_DISABLED);
  lv_obj_set_style_text_color(b, lv_color_hex(COL_MUTED), LV_STATE_DISABLED);
  lv_obj_set_style_border_opa(b, LV_OPA_30, LV_STATE_DISABLED);
  lv_obj_add_event_cb(b, on_page, LV_EVENT_CLICKED, (void*)(intptr_t)dir);
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, sym);
  lv_obj_set_style_text_font(l, font_px(m.font_body), 0);
  lv_obj_center(l);
  return b;
}

}  // namespace

bool picker_is_open() { return overlay_picker != nullptr; }

void close_picker() {
  // The shared keyboard keeps a raw pointer to the textarea it serves: unbind it before the
  // textarea goes (D20). Keys act on release: make the input device ignore the finger until it
  // lifts, so nothing behind the overlay is pressed.
  kb_hide();
  lv_indev_t* in = lv_indev_active();
  if (in) lv_indev_wait_release(in);
  if (overlay_picker) { lv_obj_delete(overlay_picker); overlay_picker = nullptr; }
  seg_chips = tbl = ta_search = lbl_page = btn_prev = btn_next = nullptr;
}

void open_picker(const PickerCfg& cfg) {
  if (overlay_picker || !screen_main) return;
  kb_hide();
  const ui::Metrics& m = ui_metrics();
  load_items(cfg);
  s_on_pick = cfg.on_pick;
  s_filter[0] = '\0';
  s_section = s_act_kind == ui::RowKind::Header ? 0 : s_act_section;

  static int32_t col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(3), LV_GRID_TEMPLATE_LAST};
  static int32_t row_dsc[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_t* page = make_page_overlay(&overlay_picker, LV_OPA_COVER);
  lv_obj_set_style_pad_all(page, m.pad, 0);
  lv_obj_set_style_pad_column(page, m.gap, 0);
  lv_obj_set_grid_dsc_array(page, col_dsc, row_dsc);

  // Side column: Back, search, page keys, page counter.
  lv_obj_t* side = plain(page);
  lv_obj_set_grid_cell(side, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(side, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(side, m.gap, 0);
  make_back_button(side, on_back);

  ta_search = lv_textarea_create(side);
  lv_textarea_set_one_line(ta_search, true);
  lv_textarea_set_placeholder_text(ta_search, "search");
  lv_textarea_set_max_length(ta_search, kFilterCap - 1);
  lv_obj_set_size(ta_search, lv_pct(100), m.min_target);
  lv_obj_add_style(ta_search, &style_dropdown, 0);
  lv_obj_set_style_text_font(ta_search, font_px(m.font_label), 0);
  lv_obj_set_style_pad_ver(ta_search, (m.min_target - lv_font_get_line_height(font_px(m.font_label))) / 2, 0);
  lv_obj_set_style_radius(ta_search, m.radius, 0);
  lv_obj_set_scrollbar_mode(ta_search, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(ta_search, on_search, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(ta_search, on_ta_focused, LV_EVENT_FOCUSED, NULL);
  lv_obj_add_event_cb(ta_search, on_ta_focused, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(ta_search, on_ta_defocused, LV_EVENT_DEFOCUSED, NULL);
  lv_obj_add_event_cb(ta_search, on_ta_defocused, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(ta_search, on_ta_defocused, LV_EVENT_CANCEL, NULL);

  lv_obj_t* keys = plain(side);
  lv_obj_set_size(keys, lv_pct(100), m.min_target);
  lv_obj_set_flex_flow(keys, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(keys, m.gap, 0);
  btn_prev = page_key(keys, LV_SYMBOL_UP, -1);
  btn_next = page_key(keys, LV_SYMBOL_DOWN, +1);

  lbl_page = lv_label_create(side);
  lv_obj_set_width(lbl_page, lv_pct(100));
  lv_obj_set_style_text_align(lbl_page, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(lbl_page, font_px(m.font_label), 0);
  lv_obj_set_style_text_color(lbl_page, lv_color_hex(COL_MUTED), 0);

  // List column: section chips, then the table.
  lv_obj_t* list = plain(page);
  lv_obj_set_grid_cell(list, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(list, m.gap, 0);

  seg_chips = make_segmented(list, kChipMap, kSections, on_chip);
  lv_obj_set_size(seg_chips, lv_pct(100), m.min_target);
  lv_obj_set_style_text_font(seg_chips, font_px(m.font_label), 0);
  segmented_select(seg_chips, s_section);

  tbl = lv_table_create(list);
  lv_obj_set_width(tbl, lv_pct(100));
  lv_obj_set_flex_grow(tbl, 1);
  lv_obj_clear_flag(tbl, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(tbl, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(tbl, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(tbl, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(tbl, 0, LV_PART_MAIN);
  lv_obj_set_style_text_font(tbl, font_px(m.font_body), LV_PART_ITEMS);
  lv_obj_set_style_text_color(tbl, lv_color_hex(COL_TEXT), LV_PART_ITEMS);
  lv_obj_set_style_bg_color(tbl, lv_color_hex(COL_SUNKEN), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(tbl, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_border_width(tbl, 1, LV_PART_ITEMS);
  lv_obj_set_style_border_side(tbl, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS);
  lv_obj_set_style_border_color(tbl, lv_color_hex(COL_BG), LV_PART_ITEMS);
  lv_obj_set_style_pad_left(tbl, m.pad, LV_PART_ITEMS);
  lv_obj_set_style_pad_right(tbl, 0, LV_PART_ITEMS);
  const lv_style_selector_t items_pressed = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_PRESSED;
  lv_obj_set_style_bg_color(tbl, lv_color_hex(COL_SURFACE), items_pressed);
  lv_obj_set_style_text_color(tbl, lv_color_hex(COL_ACCENT), items_pressed);
  lv_obj_add_event_cb(tbl, on_table_changed, LV_EVENT_VALUE_CHANGED, NULL);

  rebuild(true);
}

void picker_refresh(const PickerCfg& cfg) {
  if (!overlay_picker) return;
  // A finger held on a row: the table picks its row from the finger position at release, and the
  // rebuild below may put another entry under it. Cancel the press; the row is not picked.
  if (tbl && lv_obj_has_state(tbl, LV_STATE_PRESSED)) {
    for (lv_indev_t* i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i)) {
      lv_indev_reset(i, tbl);        // drop the press on the table (no RELEASED, no VALUE_CHANGED)
      lv_indev_wait_release(i);      // and do not re-press the new row under the finger
    }
  }
  load_items(cfg);
  s_on_pick = cfg.on_pick;
  const uint16_t keep = s_first;
  build_view();
  s_first = keep;   // render() clamps it when the list got shorter
  render();
}

}  // namespace uiint

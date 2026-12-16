// ADVANCED tab (plan 16 §6.7): one row per offered Page screen. The rows come from the registry;
// a tap calls the screen's own open function through its descriptor.
#include "ui_lvgl.h"
#include "ui_internal.h"

namespace uiint {

// ADVANCED-tab density (inline, Decision 12a).
static constexpr int ADV_GAP    = 10;
static constexpr int ADV_ROW_H  = 42;
static constexpr int ADV_RADIUS = 12;

static void on_adv_row_clicked(lv_event_t* e) {
  const ui::ScreenDesc* d = (const ui::ScreenDesc*)lv_event_get_user_data(e);
  if (d && d->open) d->open();
}

static void make_adv_row(lv_obj_t* list, const char* sym, const char* name,
                         const char* desc, lv_event_cb_t cb, void* user) {
  lv_obj_t* row = lv_obj_create(list);
  lv_obj_set_size(row, lv_pct(100), ADV_ROW_H);
  lv_obj_set_style_radius(row, ADV_RADIUS, 0);
  lv_obj_set_style_bg_color(row, lv_color_hex(COL_SURFACE), 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(row, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_border_width(row, 1, 0);
  lv_obj_set_style_border_opa(row, LV_OPA_40, 0);
  lv_obj_set_style_pad_left(row, 8, 0);
  lv_obj_set_style_pad_right(row, 8, 0);
  lv_obj_set_style_pad_top(row, 2, 0);
  lv_obj_set_style_pad_bottom(row, 2, 0);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                        LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, 8, 0);
  lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, user);

  // Icon (force montserrat_16 so LV_SYMBOL_* glyphs render).
  lv_obj_t* icon = lv_label_create(row);
  lv_label_set_text(icon, sym);
  lv_obj_set_style_text_font(icon, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(icon, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_width(icon, 24);

  // name over desc, flex-grown so the whole row is tappable.
  lv_obj_t* col = lv_obj_create(row);
  lv_obj_set_height(col, lv_pct(100));
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(col, 0, 0);
  lv_obj_set_style_pad_all(col, 0, 0);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  lv_obj_t* lname = lv_label_create(col);
  lv_label_set_text(lname, name);
  lv_obj_set_style_text_font(lname, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lname, lv_color_hex(COL_TEXT), 0);

  lv_obj_t* ldesc = lv_label_create(col);
  lv_label_set_text(ldesc, desc);
  lv_obj_set_style_text_font(ldesc, &lv_font_montserrat_10, 0);
  lv_obj_set_style_text_color(ldesc, lv_color_hex(COL_MUTED), 0);
}

void build_advanced_tab(lv_obj_t* page) {
  // Vertical scrollable list of advanced pages.
  lv_obj_set_style_pad_all(page, ADV_GAP, 0);
  lv_obj_set_style_pad_row(page, ADV_GAP, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  // SCROLLABLE kept (do NOT clear it — Decision 4); tabview content swipe
  // is on the parent content container, not this page.

  const size_t n = ui::offeredCount(ui::ScreenKind::Page);
  for (size_t i = 0; i < n; ++i) {
    const ui::ScreenDesc* d = ui::offeredAt(ui::ScreenKind::Page, i);
    if (!d) continue;
    make_adv_row(page, d->symbol, d->title, d->subtitle, on_adv_row_clicked, (void*)d);
  }
}

}  // namespace uiint

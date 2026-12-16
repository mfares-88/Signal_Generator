// SWEEP page (plan 16 §6.7): full-screen overlay opened from the ADVANCED list.
#include "ui_lvgl.h"
#include "ui_internal.h"

#include "AppBus.h"

namespace uiint {

// M4.5: Sweep page (full-screen overlay).
static lv_obj_t* overlay_sweep = nullptr;
static lv_obj_t* spin_sweep_low = nullptr;
static lv_obj_t* spin_sweep_high = nullptr;
static lv_obj_t* dd_sweep_mode  = nullptr;
static lv_obj_t* spin_sweep_iv  = nullptr;
static lv_obj_t* lbl_sweep_live = nullptr;
static lv_timer_t* tmr_sweep_live = nullptr;
static lv_obj_t* arc_sweep_live = nullptr;   // page-local live RPM arc (Decision 14)

// ON/OFF status pills below each page arc (D7). Created in open_*_panel,
// nulled in close_*_panel; driven from each 100ms tick + START/STOP handlers.
static lv_obj_t* lbl_sweep_status  = nullptr;

// Sweep arc center value + direction glyph (D17). Updated each tick from
// app_bus::readLive(); the glyph compares against the previous tick's RPM.
static lv_obj_t* lbl_sweep_arc_val = nullptr;
static lv_obj_t* lbl_sweep_arc_dir = nullptr;
static uint32_t  s_sweep_prev_rpm  = 0;

static void close_sweep_panel(lv_event_t* e);
static void on_sweep_back(lv_event_t* e);
static void on_sweep_stop(lv_event_t* e);
static void on_sweep_apply(lv_event_t* e);
static void on_sweep_live_tick(lv_timer_t* t);

static void close_sweep_panel(lv_event_t* e) {
  LV_UNUSED(e);
  if (tmr_sweep_live) { lv_timer_del(tmr_sweep_live); tmr_sweep_live = nullptr; }
  if (overlay_sweep) { lv_obj_del(overlay_sweep); overlay_sweep = nullptr; }
  spin_sweep_low = spin_sweep_high = spin_sweep_iv = nullptr;
  dd_sweep_mode = lbl_sweep_live = nullptr;
  arc_sweep_live = nullptr;
  lbl_sweep_status = nullptr;        // E2-5: null the pill pointer
  lbl_sweep_arc_val = lbl_sweep_arc_dir = nullptr;
}

// Back: stop output, tear down (Decisions 3/6b). E2-5: defensively del any
// orphaned keypad first (a value-box keypad could be up over this page).
static void on_sweep_back(lv_event_t* e) {
  LV_UNUSED(e);
  if (overlay_keypad) { lv_obj_del(overlay_keypad); overlay_keypad = nullptr; }
  ui_force_output_off();
  close_sweep_panel(nullptr);
}

// Sweep STOP: kill output but stay on the page (Ref3/Decision 7).
static void on_sweep_stop(lv_event_t* e) {
  LV_UNUSED(e);
  ui_force_output_off();
}

// 100ms live tick drives the page-local arc, ON/OFF pill, and the arc center
// value + direction glyph (D7/D17).
static void on_sweep_live_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  update_live_arc(arc_sweep_live);
  update_status_pill(lbl_sweep_status);

  // Arc center value + direction glyph (D17). Compare current vs previous RPM.
  const uint32_t rpm = live_rpm_clamped();
  if (lbl_sweep_arc_val) lv_label_set_text_fmt(lbl_sweep_arc_val, "%lu", (unsigned long)rpm);
  if (lbl_sweep_arc_dir) {
    if (rpm > s_sweep_prev_rpm)      lv_label_set_text(lbl_sweep_arc_dir, LV_SYMBOL_UP);
    else if (rpm < s_sweep_prev_rpm) lv_label_set_text(lbl_sweep_arc_dir, LV_SYMBOL_DOWN);
    // equal -> hold last glyph
  }
  s_sweep_prev_rpm = rpm;
}

// START (renamed from APPLY): send the sweep config AND start output, page
// stays open (D2). ui_force_output_on() is idempotent so a re-tap mid-run
// re-sends config without double-firing a Start command.
static void on_sweep_apply(lv_event_t* e) {
  LV_UNUSED(e);
  if (!spin_sweep_low || !spin_sweep_high || !dd_sweep_mode || !spin_sweep_iv) return;
  app::Command c{};
  c.type = app::CmdType::SetSweep;
  c.u.sweep.low_rpm     = (uint16_t)lv_spinbox_get_value(spin_sweep_low);
  c.u.sweep.high_rpm    = (uint16_t)lv_spinbox_get_value(spin_sweep_high);
  c.u.sweep.mode        = (uint8_t)lv_dropdown_get_selected(dd_sweep_mode);
  c.u.sweep.interval_us = (uint32_t)lv_spinbox_get_value(spin_sweep_iv);
  (void)app_bus::submit(c, false);
  ui_force_output_on();
  update_status_pill(lbl_sweep_status);
}

static void open_sweep_panel(lv_event_t* e) {
  LV_UNUSED(e);
  if (!screen_main || overlay_sweep) return;
  lv_obj_t* page = make_page_overlay(&overlay_sweep, LV_OPA_COVER);
  app::AppState st{};
  app_bus::readState(&st);
  // D18 absolute model: pad_all(page,0) so LV_ALIGN_TOP_LEFT(x,y) lands at the
  // literal brief screen coordinate. Reset the keypad-field cursor (D9).
  lv_obj_set_style_pad_all(page, 0, 0);
  s_kp_field_n = 0;
  make_back_header(page, "SWEEP", on_sweep_back);

  // Mode label (15,87) + Mode dropdown (93,87) 86x22.
  lv_obj_t* lblMode = lv_label_create(page);
  lv_label_set_text(lblMode, "Mode");
  lv_obj_add_style(lblMode, &style_caption, 0);
  lv_obj_align(lblMode, LV_ALIGN_TOP_LEFT, 15, 57);

  dd_sweep_mode = lv_dropdown_create(page);
  lv_dropdown_set_options(dd_sweep_mode, "OFF\nLINEAR\nLOG\nWAYPOINT");
  lv_dropdown_set_selected(dd_sweep_mode, st.sweep_mode);
  lv_obj_set_size(dd_sweep_mode, 110, 30);
  lv_obj_align(dd_sweep_mode, LV_ALIGN_TOP_LEFT, 93, 50);
  lv_obj_add_style(dd_sweep_mode, &style_dropdown, LV_PART_MAIN);

  // D14 LITERAL crossed-Y (flagged as likely typo in §7): Low label@(15,151)
  // pairs with Low value@(93,117); High label@(15,117) pairs with High
  // value@(93,151). Implemented verbatim per the brief.
  
  make_value_box(page, "High RPM", &spin_sweep_high, 100, 6000, st.sweep_high_rpm,
                 15, 100, 93, 93, 75, 30);
  make_value_box(page, "Low RPM",  &spin_sweep_low,  100, 6000, st.sweep_low_rpm,
                 15, 140, 93, 133, 75, 30);
  
  make_value_box(page, "Interval us", &spin_sweep_iv, 100, 100000, (int)st.sweep_interval_us,
                 15, 170, 93, 163, 75, 30);

  // RIGHT: enlarged live RPM arc + center value + direction glyph (D17).
  arc_sweep_live = make_page_live_arc(page);
  lv_obj_align(arc_sweep_live, LV_ALIGN_RIGHT_MID, -16, -8);

  lbl_sweep_arc_val = lv_label_create(page);
  lv_obj_set_style_text_font(lbl_sweep_arc_val, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(lbl_sweep_arc_val, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(lbl_sweep_arc_val, "100");
  lv_obj_align_to(lbl_sweep_arc_val, arc_sweep_live, LV_ALIGN_CENTER, 0, -4);

  lbl_sweep_arc_dir = lv_label_create(page);
  lv_obj_set_style_text_font(lbl_sweep_arc_dir, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl_sweep_arc_dir, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(lbl_sweep_arc_dir, LV_SYMBOL_UP);
  lv_obj_align_to(lbl_sweep_arc_dir, arc_sweep_live, LV_ALIGN_CENTER, 0, 18);

  // ON/OFF status pill below the arc (D7).
  s_sweep_prev_rpm = 100;
  lbl_sweep_status = make_status_pill(page, 340, 188);

  // Bottom row (D10): STOP 120x40 @(0,0), START 120x40 @(164,0) = 44px gap.
  // Both primary actions -> inline cyan glow (D11). APPLY -> START.
  lv_obj_t* btnStop = lv_btn_create(page);
  lv_obj_set_size(btnStop, 120, 40);
  lv_obj_align(btnStop, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_add_style(btnStop, &style_btn, 0);
  lv_obj_set_style_shadow_width(btnStop, 8, 0);
  lv_obj_set_style_shadow_color(btnStop, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_shadow_opa(btnStop, LV_OPA_50, 0);
  lv_obj_add_event_cb(btnStop, on_sweep_stop, LV_EVENT_CLICKED, NULL);
  lv_obj_t* l1 = lv_label_create(btnStop);
  lv_obj_set_style_text_font(l1, &lv_font_montserrat_14, 0);
  lv_label_set_text(l1, "STOP"); lv_obj_center(l1);

  lv_obj_t* btnStart = lv_btn_create(page);
  lv_obj_set_size(btnStart, 120, 40);
  lv_obj_align(btnStart, LV_ALIGN_BOTTOM_LEFT, 164, 0);
  lv_obj_add_style(btnStart, &style_btn, 0);
  lv_obj_set_style_shadow_width(btnStart, 8, 0);
  lv_obj_set_style_shadow_color(btnStart, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_shadow_opa(btnStart, LV_OPA_50, 0);
  lv_obj_add_event_cb(btnStart, on_sweep_apply, LV_EVENT_CLICKED, NULL);
  lv_obj_t* l2 = lv_label_create(btnStart);
  lv_obj_set_style_text_font(l2, &lv_font_montserrat_14, 0);
  lv_label_set_text(l2, "START"); lv_obj_center(l2);

  // Reuse tmr_sweep_live for the arc / pill / glyph (Decision 7).
  tmr_sweep_live = lv_timer_create(on_sweep_live_tick, 100, NULL);
}

void sweep_open() { open_sweep_panel(nullptr); }

}  // namespace uiint

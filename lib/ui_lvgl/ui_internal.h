// What the UI shell, the widgets and the screens share (plan 16 §6.7). Everything is in
// namespace uiint; identifiers keep the names they had in the single-file UI.
#pragma once
#include <lvgl.h>
#include <stdint.h>

#include "Metrics.h"
#include "Registry.h"

// =====================================================
// Unified cyan-accent HUD palette (Implementation-5, D11).
// Distinct surface above bg; FILLED accent buttons (dark text);
// primary actions get an inline cyan glow (not in shared style).
// =====================================================
#define COL_BG       0x0B1020
#define COL_SURFACE  0x141C2E   // now DISTINCT from bg
#define COL_SUNKEN   0x0F1628
#define COL_ACCENT   0x00E5FF
#define COL_WARN     0xFFB020
#define COL_TEXT     0xD7E9FF
#define COL_MUTED    0x7C8DB0
#define COL_LED_OFF  0x37425A

namespace uiint {

static constexpr bool kArcReverse = false;

// Main-screen pane constants of the 480x272 layout (the screen size itself is s_screen_w/h).
static constexpr int LEFT_X = 8;
static constexpr int LEFT_Y = 32;
static constexpr int LEFT_W = 224;
static constexpr int LEFT_H = 224;
static constexpr int RIGHT_X = 240;
static constexpr int RIGHT_Y = 12;
static constexpr int RIGHT_W = 232;
static constexpr int RIGHT_H = 252;

// ---- State owned by the shell (ui_shell.cpp) ----
extern lv_obj_t* screen_main;
extern uint32_t s_screen_w;     // read once from the LVGL display after board::uiRuntimeStart()
extern uint32_t s_screen_h;
extern bool s_running;
extern bool s_inverted;
// Control actions. Set by ui_init to the shell functions that submit a Command.
typedef void (*RpmFn)(uint32_t rpm);
typedef void (*PatternFn)(uint8_t pattern_index);
typedef void (*RunFn)(bool running);
typedef void (*InvertFn)(bool inverted);
extern RpmFn     s_on_rpm;
extern PatternFn s_on_pattern;
extern RunFn     s_on_run;
extern InvertFn  s_on_invert;

// ---- Styles (ui_widgets.cpp) ----
extern lv_style_t style_bg;
extern lv_style_t style_title;
extern lv_style_t style_caption;
extern lv_style_t style_value;
extern lv_style_t style_arc_main;
extern lv_style_t style_arc_indic;
extern lv_style_t style_dropdown;
extern lv_style_t style_btn;
extern lv_style_t style_btn_outline;
void init_styles();

// ---- Widgets (ui_widgets.cpp) ----
extern lv_obj_t* overlay_keypad;
void ui_force_output_off();
void ui_force_output_on();
void update_status_pill(lv_obj_t* lbl);
lv_obj_t* make_status_pill(lv_obj_t* parent);
lv_obj_t* make_page_overlay(lv_obj_t** slot, uint32_t bg_opa);
lv_obj_t* make_back_header(lv_obj_t* parent, const char* title, lv_event_cb_t back_cb);
lv_obj_t* make_page_live_arc(lv_obj_t* parent);
uint32_t live_rpm_clamped();
void update_live_arc(lv_obj_t* arc);
// Sizes of the running class and the font for a Metrics font size (the only place a font is named).
const ui::Metrics& ui_metrics();
const lv_font_t* font_px(uint8_t px);
// Numeric field card (caption, value, unit); a tap opens the keypad for the field.
struct NumField {
  int32_t min, max, value;
  const char* caption;
  const char* unit;
  lv_obj_t* value_lbl;
  void (*changed)(NumField*);   // runs after the keypad committed a new value; may be null
};
lv_obj_t* make_field_card(lv_obj_t* parent, const char* caption, const char* unit, NumField* f);
void field_set_value(NumField* f, int32_t v);
// Segmented control: `labels` is a static map ending with "". One key is checked at a time.
lv_obj_t* make_segmented(lv_obj_t* parent, const char* const* labels, uint8_t count,
                         lv_event_cb_t on_change);
void segmented_select(lv_obj_t* bm, uint32_t idx);
uint32_t segmented_selected(lv_obj_t* bm);
lv_obj_t* make_back_button(lv_obj_t* parent, lv_event_cb_t cb);
lv_obj_t* make_action_button(lv_obj_t* parent, const char* text, bool filled, lv_event_cb_t cb);
// Numeric keypad modal (ui_keypad.cpp): one at a time on lv_layer_top(); commit runs on OK only.
struct KeypadReq { const char* caption; const char* unit; int32_t min, max, initial; uint8_t decimals;
                   void (*commit)(void* ctx, int32_t v); void* ctx; };
void open_keypad(const KeypadReq& r);
lv_obj_t* ui_get_keyboard();
void kb_show_for(lv_obj_t* ta);
void kb_hide();
void on_ta_focused(lv_event_t* e);
void on_ta_defocused(lv_event_t* e);

// ---- HOME (screen_home.cpp) ----
void refresh_run_label();

// ---- Screen entry points: referenced by the descriptor file screens_base.cpp only ----
void build_home_tab(lv_obj_t* page);
void home_apply(const ui::Updates& u);
void build_advanced_tab(lv_obj_t* page);
void sweep_open();
void wave_open();

}  // namespace uiint

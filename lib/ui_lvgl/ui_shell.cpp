// UI shell (plan 16 §6.7): starts the board's graphics runtime, builds the main screen from the
// offered Tab screens, keeps the pending-notification record, applies it through each offered
// screen's apply(), and submits the Commands of the control actions (plan 16 D3).
#include "ui_lvgl.h"
#include "ui_internal.h"

#include <stdio.h>
#include <string.h>

#include "AppBus.h"
#include "app_core/UiPolicy.h"
#include "board.h"

namespace uiint {

lv_obj_t* screen_main = nullptr;
uint32_t s_screen_w = 0;
uint32_t s_screen_h = 0;
bool s_running = true;
bool s_inverted = false;
RpmFn     s_on_rpm = nullptr;
PatternFn s_on_pattern = nullptr;
RunFn     s_on_run = nullptr;
InvertFn  s_on_invert = nullptr;

}  // namespace uiint

using namespace uiint;

// ---- LVGL objects ----
static lv_obj_t* tabview = nullptr;

static bool s_lvgl_ready = false;
static ui::Deps s_deps = { nullptr, nullptr };

static volatile bool s_pending_rpm = false;
static volatile uint32_t s_pending_rpm_val = 0;
static volatile bool s_pending_pattern = false;
static volatile uint8_t s_pending_pattern_val = 0;
static volatile bool s_pending_running = false;
static volatile bool s_pending_running_val = false;
static volatile bool s_pending_inverted = false;
static volatile bool s_pending_inverted_val = false;
static volatile bool s_pending_error = false;
static char s_pending_error_msg[96];

// M2.3 — pending channel-state update (bit0=crank,1=cam1,2=cam2 for both
// `channels` (which channels the active pattern uses) and `inverts`
// (per-channel XOR mask). Applied on the LVGL thread.
static volatile bool    s_pending_channels = false;
static volatile uint8_t s_pending_channel_mask = 0x01;
static volatile uint8_t s_pending_invert_mask  = 0x00;

// Cycle 7 — pending WiFi link-status update (cross-core). The wifi_link task
// (Core 0) stashes a preformatted line under the pending-record lock; the LVGL thread applies
// it to lbl_link in apply_pending_updates(). 48 chars covers
// "CONNECTING SignalGen-1A2B" / "STA 255.255.255.255" comfortably.
static volatile bool s_pending_saved = false;
static volatile bool s_pending_link = false;
static char          s_pending_link_text[48];

// The wiring supplies the lock; before ui_init (or when it is never called) there is none.
static void pending_lock()   { if (s_deps.lock) s_deps.lock(); }
static void pending_unlock() { if (s_deps.unlock) s_deps.unlock(); }

// ---- Control actions (plan 16 D3): submit a Command; when the queue is full, say so and put the
// widget back from the application state. Each submit counts a drop, as before (plan 15 F8). ----
static void send_rpm(uint32_t rpm) {
  app::Command c{};
  c.type = app::CmdType::SetRpm;
  c.u.val = (int32_t)rpm;
  if (!app_bus::submit(c, true)) {
    app::AppState st{};
    app_bus::readState(&st);
    ui_show_error("Control queue full");
    ui_update_rpm(st.base_rpm);
  }
}

static void send_pattern(uint8_t idx) {
  // The dropdown emits the built-in index directly (SelectBuiltin). A refused submit puts the
  // dropdown back through the saved-list resync of the HOME screen (plan 16 §6.8).
  app::Command c{};
  c.type = app::CmdType::SelectBuiltin;
  c.u.val = (int32_t)idx;
  if (!app_bus::submit(c, true)) {
    ui_show_error("Control queue full");
    ui_update_saved();
  }
}

static void send_run(bool running) {
  app::Command c{};
  c.type = running ? app::CmdType::Start : app::CmdType::Stop;
  if (!app_bus::submit(c, true)) {
    app::AppState st{};
    app_bus::readState(&st);
    ui_show_error("Control queue full");
    ui_update_running(st.running != 0);
  }
}

static void send_invert(bool inverted) {
  app::Command c{};
  c.type = app::CmdType::SetInvert;
  c.u.val = inverted ? 1 : 0;
  if (!app_bus::submit(c, true)) {
    app::AppState st{};
    app_bus::readState(&st);
    ui_show_error("Control queue full");
    ui_update_inverted(st.inverted != 0);
  }
}

static void create_main_screen() {
  screen_main = lv_screen_active();
  lv_obj_remove_style_all(screen_main);
  lv_obj_add_style(screen_main, &style_bg, 0);
  lv_obj_clear_flag(screen_main, LV_OBJ_FLAG_SCROLLABLE);

  // Tab navigation (Decision 1). Order matters: position THEN size so the
  // dpi/2 default reset inside set_tab_bar_position can never win.
  tabview = lv_tabview_create(screen_main);
  lv_tabview_set_tab_bar_position(tabview, LV_DIR_BOTTOM);
  lv_tabview_set_tab_bar_size(tabview, 44);
  lv_obj_add_style(tabview, &style_bg, 0);

  // Tab order = registration order of the offered Tab screens. lv_tabview_add_tab has NO
  // index parameter (it always APPENDS), so call order == tab order.
  lv_obj_t* tabs[ui::kMaxScreens] = {};
  const size_t ntabs = ui::offeredCount(ui::ScreenKind::Tab);
  for (size_t i = 0; i < ntabs && i < ui::kMaxScreens; ++i) {
    tabs[i] = lv_tabview_add_tab(tabview, ui::offeredAt(ui::ScreenKind::Tab, i)->title);
  }

  // Style the tab bar: COL_SURFACE bg + 1px COL_ACCENT-opa TOP border.
  lv_obj_t* bar = lv_tabview_get_tab_bar(tabview);
  if (bar) {
    lv_obj_set_style_bg_color(bar, lv_color_hex(COL_SURFACE), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(bar, lv_color_hex(COL_ACCENT), 0);
    lv_obj_set_style_border_opa(bar, LV_OPA_40, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_TOP, 0);
    // Tab buttons: inactive COL_MUTED, LV_STATE_CHECKED -> COL_ACCENT.
    uint32_t nb = lv_obj_get_child_count(bar);
    for (uint32_t i = 0; i < nb; ++i) {
      lv_obj_t* tb = lv_obj_get_child(bar, i);
      if (!tb) continue;
      lv_obj_set_style_text_color(tb, lv_color_hex(COL_MUTED), LV_PART_MAIN);
      lv_obj_set_style_text_color(tb, lv_color_hex(COL_ACCENT),
                                  (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_CHECKED);
      lv_obj_set_style_bg_opa(tb, LV_OPA_TRANSP, LV_PART_MAIN);
    }
  }

  for (size_t i = 0; i < ntabs && i < ui::kMaxScreens; ++i) {
    const ui::ScreenDesc* d = ui::offeredAt(ui::ScreenKind::Tab, i);
    if (d && d->build) d->build(tabs[i]);
  }
}

bool ui_init(const ui::Deps& deps) {
  s_deps = deps;
  s_on_rpm = send_rpm;
  s_on_pattern = send_pattern;
  s_on_run = send_run;
  s_on_invert = send_invert;
  if (s_lvgl_ready) return true;

  registerUiModules();
  if (!board::uiRuntimeStart()) return false;

  // The one place the screen size is read: the LVGL display the board created.
  lv_display_t* disp = lv_display_get_default();
  s_screen_w = (uint32_t)lv_display_get_horizontal_resolution(disp);
  s_screen_h = (uint32_t)lv_display_get_vertical_resolution(disp);

  const board::BoardCaps& caps = board::caps();
  ui::registryStart(app::uiClassFor(caps.display_width, caps.display_height, caps.display_diag_mm));

  init_styles();
  create_main_screen();
  s_lvgl_ready = true;
  return true;
}

bool ui_is_ready() {
  return s_lvgl_ready;
}

void ui_update_rpm(uint32_t rpm) {
  pending_lock();
  s_pending_rpm_val = rpm;
  s_pending_rpm = true;
  pending_unlock();
}

void ui_update_pattern(uint8_t pattern_index) {
  pending_lock();
  s_pending_pattern_val = pattern_index;
  s_pending_pattern = true;
  pending_unlock();
}

void ui_update_running(bool running) {
  pending_lock();
  s_pending_running_val = running;
  s_pending_running = true;
  pending_unlock();
}

void ui_update_inverted(bool inverted) {
  pending_lock();
  s_pending_inverted_val = inverted;
  s_pending_inverted = true;
  pending_unlock();
}

void ui_update_saved() {
  pending_lock();
  s_pending_saved = true;
  pending_unlock();
}

void ui_show_error(const char* msg) {
  pending_lock();
  strncpy(s_pending_error_msg, msg ? msg : "", sizeof(s_pending_error_msg));
  s_pending_error_msg[sizeof(s_pending_error_msg) - 1] = '\0';
  s_pending_error = true;
  pending_unlock();
}

void ui_update_channels(uint8_t channel_mask, uint8_t invert_mask) {
  pending_lock();
  s_pending_channel_mask = channel_mask;
  s_pending_invert_mask  = invert_mask;
  s_pending_channels = true;
  pending_unlock();
}

void ui_update_link(const char* ip, const char* ssid, const char* mode) {
  // Cross-core safe: format the line OUTSIDE the critical section (no LVGL
  // calls here — only string ops), then stash it under the pending-record lock. The LVGL
  // thread applies it to lbl_link in apply_pending_updates(). For STA we show
  // the IP (the manual-discovery target); for AP we show the SoftAP SSID.
  const char* m  = mode ? mode : "";
  const char* id = (ip && ip[0]) ? ip : (ssid ? ssid : "");
  char line[sizeof(s_pending_link_text)];
  if (m[0] && id[0]) {
    snprintf(line, sizeof(line), "%s %s", m, id);
  } else if (m[0]) {
    snprintf(line, sizeof(line), "%s", m);
  } else {
    snprintf(line, sizeof(line), "%s", id);
  }
  pending_lock();
  strncpy(s_pending_link_text, line, sizeof(s_pending_link_text));
  s_pending_link_text[sizeof(s_pending_link_text) - 1] = '\0';
  s_pending_link = true;
  pending_unlock();
}

// Harvest the pending record under the lock, then hand one Updates to every offered screen that
// takes notifications. Runs on the LVGL thread (ui_task_handler).
static void apply_pending_updates() {
  bool hasRpm = false;
  uint32_t rpm = 0;
  bool hasPattern = false;
  uint8_t pattern = 0;
  bool hasRunning = false;
  bool running = false;
  bool hasInverted = false;
  bool inverted = false;
  bool hasError = false;
  char errorMsg[sizeof(s_pending_error_msg)];

  bool hasChannels = false;
  uint8_t chan_mask = 0x01;
  uint8_t inv_mask  = 0x00;

  bool hasSaved = false;
  bool hasLink = false;
  char linkText[sizeof(s_pending_link_text)];

  pending_lock();
  if (s_pending_rpm) { hasRpm = true; rpm = s_pending_rpm_val; s_pending_rpm = false; }
  if (s_pending_pattern) { hasPattern = true; pattern = s_pending_pattern_val; s_pending_pattern = false; }
  if (s_pending_running) { hasRunning = true; running = s_pending_running_val; s_pending_running = false; }
  if (s_pending_inverted) { hasInverted = true; inverted = s_pending_inverted_val; s_pending_inverted = false; }
  if (s_pending_error) {
    hasError = true;
    strncpy(errorMsg, s_pending_error_msg, sizeof(errorMsg));
    errorMsg[sizeof(errorMsg) - 1] = '\0';
    s_pending_error = false;
  }
  if (s_pending_channels) {
    hasChannels = true;
    chan_mask = s_pending_channel_mask;
    inv_mask  = s_pending_invert_mask;
    s_pending_channels = false;
  }
  if (s_pending_saved) { hasSaved = true; s_pending_saved = false; }
  if (s_pending_link) {
    hasLink = true;
    strncpy(linkText, s_pending_link_text, sizeof(linkText));
    linkText[sizeof(linkText) - 1] = '\0';
    s_pending_link = false;
  }
  pending_unlock();

  ui::Updates u{};
  if (hasRpm)      { u.has |= ui::kHasRpm;      u.rpm = rpm; }
  if (hasPattern)  { u.has |= ui::kHasPattern;  u.builtin_index = pattern; }
  if (hasRunning)  { u.has |= ui::kHasRunning;  u.running = running; }
  if (hasInverted) { u.has |= ui::kHasInverted; u.inverted = inverted; }
  if (hasError)    { u.has |= ui::kHasError;    u.error = errorMsg; }
  if (hasChannels) { u.has |= ui::kHasChannels; u.channel_mask = chan_mask; u.invert_mask = inv_mask; }
  if (hasSaved)    { u.has |= ui::kHasSaved; }
  if (hasLink)     { u.has |= ui::kHasLink;     u.link = linkText; }

  const ui::ScreenKind kinds[2] = { ui::ScreenKind::Tab, ui::ScreenKind::Page };
  for (int k = 0; k < 2; ++k) {
    const size_t n = ui::offeredCount(kinds[k]);
    for (size_t i = 0; i < n; ++i) {
      const ui::ScreenDesc* d = ui::offeredAt(kinds[k], i);
      if (d && d->apply) d->apply(u);
    }
  }
}

void ui_task_handler() {
  if (!s_lvgl_ready) return;
  if (!board::uiRuntimeLock(20)) return;
  board::uiRuntimePump();
  apply_pending_updates();
  board::uiRuntimeUnlock();
}

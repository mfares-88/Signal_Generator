// WIFI page (cycle 20, plan 20 §6.10 and §20.3.7): the network the board is on, the SoftAP it
// offers when that network is missing, and the actions on both. A full-screen overlay opened from
// the ADVANCED list. It reads LinkState and NetScan from the bus and sends Commands; it never
// touches the WiFi driver, storage or the generator. No pixel size is written here: every size
// comes from Metrics, widths are fractions of the container.
//
// Views: Status; Confirm (new SoftAP password, forget); text entry (set SoftAP password, typed
// network name, network password); Join (scan list).
//
// Typed text never lives in LVGL-owned heap. The keyboard is not bound to a text area: this page
// listens to its key events and keeps the text in a fixed page buffer (s_text). The entry box
// shows a label that points at a second fixed page buffer (s_disp: bullets, or the clear text
// while SHOW is on) through lv_label_set_text_static, so LVGL never allocates or frees a copy.
// Both buffers, the copy of the link state and the scan list are overwritten with secureZero
// when a view changes or the page closes.
#include <stdio.h>
#include <string.h>

#include "ui_lvgl.h"
#include "ui_internal.h"

#include "AppBus.h"
#include "app_core/Net.h"

namespace uiint {

namespace {

enum class View : uint8_t { Status, ConfirmNew, ConfirmForget, SetPass, JoinList, JoinSsid, JoinPass };
enum class Act : uint8_t { Retry, Join, NewPass, SetPass, Forget, Scan, Other, ConfirmOk, Cancel, Show, Submit };
enum class Wait : uint8_t { None, Join, Forget, ApNew, ApSet, Scan, Retry };

constexpr uint32_t kTickMs = 250;
constexpr int32_t kQrModules = 29;   // a version-3 code: the SoftAP name and a generated password fit in it
constexpr uint32_t kGiveUpMs = app::kNetPickupTimeoutMs + app::kNetRunTimeoutMs + 5000;

lv_obj_t* overlay_wifi = nullptr;
lv_obj_t* hdr_title = nullptr;
lv_obj_t* hdr = nullptr;           // the header row: Back, title, then the controls of the view
lv_obj_t* hdr_dyn[3] = {nullptr, nullptr, nullptr};   // those controls, deleted at every view change
lv_obj_t* body = nullptr;
lv_obj_t* ta_entry = nullptr;     // the entry box of a text-entry view (a plain object with one label)
lv_obj_t* lbl_entry = nullptr;    // its label
lv_obj_t* btn_submit = nullptr;   // OK / NEXT / JOIN of a text-entry view
lv_obj_t* btn_show = nullptr;
lv_obj_t* lbl_hint = nullptr;
lv_timer_t* tmr_wifi = nullptr;

View s_view = View::Status;
app::LinkState s_link;
app::NetScan s_scan;
uint32_t s_seen_gen = 0, s_seen_scan_gen = 0;
bool s_dirty = false;

// The request this page has sent and is waiting for.
bool s_wait = false;
Wait s_wait_kind = Wait::None;
uint8_t s_wait_seq0 = 0, s_wait_refused0 = 0;
uint32_t s_wait_t0 = 0;
char s_result[48];          // text of the last result ("" when none)
bool s_scan_asked = false;  // a scan was requested from the Join view

// The network chosen for a join. A name is shown on the LCD only.
char s_join_name[app::kSsidBufLen];
bool s_join_secured = true;

// The typed text, bytes of UTF-8, and what is drawn for it.
constexpr size_t kTextCap = (app::kPassBufLen > app::kSsidBufLen ? app::kPassBufLen : app::kSsidBufLen);
constexpr char kBullet[] = "\xE2\x80\xA2";   // U+2022, 3 bytes
char s_text[kTextCap];
size_t s_text_len = 0;
char s_disp[3 * kTextCap + 1];
bool s_show = false;            // the clear text is drawn (SHOW)
const char* s_placeholder = "";

const char* err_text(app::NetErr e) {
  switch (e) {
    case app::NetErr::None:        return "";
    case app::NetErr::Busy:        return "WiFi busy";
    case app::NetErr::BadSsid:     return "Network name not accepted";
    case app::NetErr::BadPass:     return "Password not accepted";
    case app::NetErr::JoinFailed:  return "Could not join the network";
    case app::NetErr::Storage:     return "Could not save";
    case app::NetErr::Unsupported: return "Not available on this board";
    case app::NetErr::Timeout:     return "No answer from WiFi";
    case app::NetErr::NoNetwork:   return "Network not found";
    case app::NetErr::AuthFailed:  return "Wrong password";
    case app::NetErr::Aborted:     return "Cancelled";
    case app::NetErr::ScanFailed:  return "Scan failed";
  }
  return "";
}

void set_result(const char* t) { snprintf(s_result, sizeof s_result, "%s", t ? t : ""); }

lv_obj_t* plain(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

lv_obj_t* line(lv_obj_t* parent, uint8_t font, uint32_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_width(l, lv_pct(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(l, font_px(font), 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

void act_cb(lv_event_t* e);

lv_obj_t* hdr_keep(lv_obj_t* o) {
  for (lv_obj_t*& d : hdr_dyn) if (!d) { d = o; break; }
  return o;
}

// A button of this page. `width_pct` 0: the header size; else that fraction of the container.
lv_obj_t* make_btn(lv_obj_t* parent, const char* text, Act a, bool filled, int32_t width_pct, intptr_t arg = 0) {
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_add_style(b, filled ? &style_btn : &style_btn_outline, 0);
  lv_obj_set_style_radius(b, m.radius, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_hor(b, m.gap / 2, 0);   // room for a 12-letter caption in a third of the row
  lv_obj_set_style_pad_ver(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(COL_SUNKEN), LV_STATE_DISABLED);
  lv_obj_set_style_text_color(b, lv_color_hex(COL_MUTED), LV_STATE_DISABLED);
  lv_obj_set_style_border_opa(b, LV_OPA_30, LV_STATE_DISABLED);
  if (width_pct > 0) lv_obj_set_size(b, lv_pct(width_pct), m.min_target);
  else lv_obj_set_size(b, 2 * m.min_target, m.min_target);
  // the user data carries the action and, for a scan row, the index of the row
  lv_obj_add_event_cb(b, act_cb, LV_EVENT_CLICKED, (void*)(intptr_t)(((intptr_t)a) | (arg << 8)));
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, text);
  // A scan row shows a long network name cut with dots; every other label is short and fixed
  // (a label that changes text, SHOW / HIDE, keeps its dots when it is in the dot mode).
  lv_label_set_long_mode(l, arg > 0 ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_CLIP);
  lv_obj_set_width(l, lv_pct(100));
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(l, font_px(m.font_label), 0);
  lv_obj_set_height(l, lv_font_get_line_height(font_px(m.font_label)));   // one line: a long name is cut, not wrapped
  lv_obj_center(l);
  return b;
}

void enable(lv_obj_t* b, bool on) {
  if (!b || lv_obj_has_state(b, LV_STATE_DISABLED) == !on) return;
  if (on) lv_obj_clear_state(b, LV_STATE_DISABLED);
  else lv_obj_add_state(b, LV_STATE_DISABLED);
}

// ---- wiping ----------------------------------------------------------------------------------

// Overwrite the typed text and what is drawn for it. The label (if still alive) shows "" after.
void wipe_entry() {
  app::secureZero(s_text, sizeof s_text);
  app::secureZero(s_disp, sizeof s_disp);
  s_text_len = 0;
  s_show = false;
  if (lbl_entry) lv_label_set_text_static(lbl_entry, s_disp);
}

void key_cb(lv_event_t* e);

// The keyboard of an entry view is not bound to a text area. Its key events come here.
void kb_detach() {
  lv_obj_t* kb = ui_get_keyboard();
  if (kb) lv_obj_remove_event_cb_with_user_data(kb, key_cb, nullptr);
}

void kb_attach() {
  lv_obj_t* kb = ui_get_keyboard();
  if (!kb) return;
  kb_detach();
  lv_keyboard_set_textarea(kb, nullptr);
  // key_cb must run BEFORE the keyboard's own handler: that one swaps the key map for a mode key
  // (lv_keyboard.c:309), after which the selected index names a different key ("1#" would read
  // as "1", and "abc" as the key at the same index of the lower-case map). So the default
  // handler is taken off and put back behind ours.
  lv_obj_remove_event_cb(kb, lv_keyboard_def_event_cb);
  lv_obj_add_event_cb(kb, key_cb, LV_EVENT_ALL, nullptr);
  lv_obj_add_event_cb(kb, lv_keyboard_def_event_cb, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_move_foreground(kb);
  lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
}

// Draw the typed text: the tail that fits, bullets or clear. Nothing is allocated.
void render_entry() {
  if (!lbl_entry || !ta_entry) return;
  const bool pass_kind = s_view != View::JoinSsid;
  if (s_text_len == 0) {
    lv_obj_set_style_text_color(lbl_entry, lv_color_hex(COL_MUTED), 0);
    lv_label_set_text_static(lbl_entry, s_placeholder);
    return;
  }
  lv_obj_set_style_text_color(lbl_entry, lv_color_hex(COL_TEXT), 0);
  size_t n = 0;
  if (pass_kind && !s_show) {
    for (size_t i = 0; i < s_text_len; ++i)
      if (((uint8_t)s_text[i] & 0xC0) != 0x80) { memcpy(s_disp + n, kBullet, 3); n += 3; }
  } else {
    memcpy(s_disp, s_text, s_text_len);
    n = s_text_len;
  }
  s_disp[n] = '\0';
  const lv_font_t* f = font_px(ui_metrics().font_body);
  const int32_t avail = lv_obj_get_content_width(ta_entry);
  size_t off = 0;
  while (off < n && lv_text_get_width(s_disp + off, (uint32_t)(n - off), f, 0) > avail) {
    ++off;
    while (off < n && ((uint8_t)s_disp[off] & 0xC0) == 0x80) ++off;   // whole characters
  }
  lv_label_set_text_static(lbl_entry, s_disp + off);
}

void entry_add(const char* t) {
  const size_t cap = (s_view == View::JoinSsid ? app::kSsidBufLen : app::kPassBufLen) - 1;
  const size_t n = strlen(t);
  if (n == 0 || s_text_len + n > cap) return;
  memcpy(s_text + s_text_len, t, n + 1);
  s_text_len += n;
}

void entry_back() {
  if (s_text_len == 0) return;
  do { --s_text_len; } while (s_text_len > 0 && ((uint8_t)s_text[s_text_len] & 0xC0) == 0x80);
  app::secureZero(s_text + s_text_len, sizeof s_text - s_text_len);
}

// ---- sending ---------------------------------------------------------------------------------

void begin_wait(Wait k) {
  s_wait = true;
  s_wait_kind = k;
  s_wait_seq0 = s_link.req_seq;
  s_wait_refused0 = s_link.refused;
  s_wait_t0 = lv_tick_get();
  s_result[0] = '\0';
}

bool send_plain(app::CmdType t, Wait k) {
  app::Command c{};
  c.type = t;
  if (!app_bus::submit(c, false)) { set_result("Not sent: queue full"); return false; }
  begin_wait(k);
  return true;
}

char* own_copy(const char* s) {
  const size_t n = strlen(s);
  char* p = app_bus::textAlloc(n + 1);
  if (p) memcpy(p, s, n + 1);
  return p;
}

bool send_join(const char* ssid, const char* pass) {
  app::Command c{};
  c.type = app::CmdType::NetJoin;
  char* s = own_copy(ssid);
  char* p = (pass && pass[0]) ? own_copy(pass) : nullptr;
  if (!s || ((pass && pass[0]) && !p)) {
    if (p) { app::secureZero(p, strlen(p)); app_bus::textFree(p); }
    app_bus::textFree(s);
    set_result("Not sent: out of memory");
    return false;
  }
  c.u.net.ssid = s;
  c.u.net.pass = p;
  if (!app_bus::submit(c, false)) {   // not queued: this page still owns both texts
    if (p) app::secureZero(p, strlen(p));
    app_bus::textFree(p);
    app_bus::textFree(s);
    set_result("Not sent: queue full");
    return false;
  }
  begin_wait(Wait::Join);
  return true;
}

bool send_ap_pass(const char* pass) {
  app::Command c{};
  c.type = app::CmdType::NetApPassSet;
  char* p = own_copy(pass);
  if (!p) { set_result("Not sent: out of memory"); return false; }
  c.u.text = p;
  if (!app_bus::submit(c, false)) {
    app::secureZero(p, strlen(p));
    app_bus::textFree(p);
    set_result("Not sent: queue full");
    return false;
  }
  begin_wait(Wait::ApSet);
  return true;
}

// ---- views -----------------------------------------------------------------------------------

void go_view(View v);
void build_view();

void reason_line(char* out, size_t cap, const app::LinkReport& r) {
  const char* n = r.sta_ssid[0] ? r.sta_ssid : "The saved network";
  switch (r.fallback) {
    case app::FallbackReason::NoNetwork:   snprintf(out, cap, "%s not found", n); break;
    case app::FallbackReason::AuthFailed:  snprintf(out, cap, "%s: wrong password", n); break;
    case app::FallbackReason::JoinTimeout: snprintf(out, cap, "%s: no answer", n); break;
    case app::FallbackReason::LinkLost:    snprintf(out, cap, "%s: link lost", n); break;
    default:                               snprintf(out, cap, "%s not reachable", n); break;
  }
}

const char* mode_pill(app::LinkMode m) {
  switch (m) {
    case app::LinkMode::Sta:          return "STATION";
    case app::LinkMode::Fallback:     return "FALLBACK";
    case app::LinkMode::Ap:           return "SOFTAP";
    case app::LinkMode::Connecting:   return "CONNECTING";
    case app::LinkMode::Disconnected: return "LOST";
    case app::LinkMode::Unavailable:  return "OFF";
    default:                          return "STARTING";
  }
}

void build_qr(lv_obj_t* parent, const app::LinkReport& r) {
  const ui::Metrics& m = ui_metrics();
  char payload[app::kWifiQrMax];
  const size_t n = r.ap_pass[0] ? app::wifiQrPayload(r.ap_ssid, r.ap_pass, payload, sizeof payload) : 0;
  if (n == 0) return;
  lv_obj_t* qr = lv_qrcode_create(parent);
  lv_qrcode_set_size(qr, kQrModules * (m.edge / 2));   // 3 px per module compact, 6 expanded
  lv_qrcode_set_dark_color(qr, lv_color_black());
  lv_qrcode_set_light_color(qr, lv_color_white());
  lv_qrcode_update(qr, payload, (uint32_t)n);
  app::secureZero(payload, sizeof payload);   // the payload holds the SoftAP password
}

void build_status() {
  const ui::Metrics& m = ui_metrics();
  const app::LinkReport& r = s_link.r;
  const bool busy = s_link.busy || s_wait;
  lv_label_set_text(hdr_title, "WIFI");

  if (r.mode != app::LinkMode::Off && r.mode != app::LinkMode::Unavailable) {
    // Right of the title: the result of the last action, else "Working...", else the mode.
    lv_obj_t* pill = hdr_keep(lv_label_create(hdr));
    const char* txt = s_result[0] ? s_result : busy ? "Working..." : mode_pill(r.mode);
    lv_label_set_text(pill, txt);
    lv_obj_set_style_text_font(pill, font_px(m.font_label), 0);
    lv_obj_set_style_text_color(pill, lv_color_hex(s_result[0] ? COL_WARN : COL_ACCENT), 0);
  }
  if (r.mode == app::LinkMode::Unavailable) {
    lv_obj_t* l = line(body, m.font_body, COL_TEXT);
    lv_label_set_text(l, "WiFi off (no PSRAM)");
    return;
  }
  if (r.mode == app::LinkMode::Off) {
    lv_obj_t* l = line(body, m.font_body, COL_TEXT);
    lv_label_set_text(l, "Starting...");
    return;
  }

  // Information: the left column carries the text, the QR code sits on its right.
  lv_obj_t* info = plain(body);
  lv_obj_set_width(info, lv_pct(100));
  lv_obj_set_flex_grow(info, 1);
  lv_obj_set_flex_flow(info, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(info, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(info, m.gap, 0);
  lv_obj_t* col = plain(info);
  lv_obj_set_height(col, lv_pct(100));
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);

  char t[160];
  switch (r.mode) {
    case app::LinkMode::Sta:
      snprintf(t, sizeof t, "Connected to %s", r.sta_ssid);
      lv_label_set_text(line(col, m.font_body, COL_TEXT), t);
      snprintf(t, sizeof t, "IP %s   %s", r.sta_ip, r.host);
      lv_label_set_text(line(col, m.font_label, COL_MUTED), t);
      lv_label_set_text(line(col, m.font_label, COL_MUTED), "SoftAP off (starts when this network is not found)");
      break;
    case app::LinkMode::Fallback: {
      // The reason and the next try share one line: the SoftAP block and the QR code need the room.
      reason_line(t, sizeof t, r);
      const size_t k = strlen(t);
      if (r.retry_s == 65535u) snprintf(t + k, sizeof t - k, " - waiting: a phone is connected");
      else if (r.retry_s > 0)  snprintf(t + k, sizeof t - k, " - next try in %u s", (unsigned)r.retry_s);
      lv_label_set_text(line(col, m.font_label, COL_WARN), t);
      break;
    }
    case app::LinkMode::Ap:
      lv_label_set_text(line(col, m.font_body, COL_TEXT), "No network saved");
      break;
    case app::LinkMode::Connecting:
      if (r.sta_ssid[0]) snprintf(t, sizeof t, "Connecting to %s", r.sta_ssid);
      else snprintf(t, sizeof t, "Connecting...");
      lv_label_set_text(line(col, m.font_body, COL_TEXT), t);
      break;
    default:
      lv_label_set_text(line(col, m.font_body, COL_TEXT), "Connection lost, waiting...");
      break;
  }
  if (r.ap_on) {
    snprintf(t, sizeof t, "SoftAP %s   %s", r.ap_ssid, r.ap_ip);
    if (r.ap_clients) {
      const size_t k = strlen(t);
      snprintf(t + k, sizeof t - k, "   clients %u", (unsigned)r.ap_clients);
    }
    lv_label_set_text(line(col, m.font_label, COL_MUTED), t);
    if (r.ap_pass_saved) snprintf(t, sizeof t, "Password %s   %s", r.ap_pass, r.host);
    else snprintf(t, sizeof t, "Password %s (not saved)", r.ap_pass);
    lv_label_set_text(line(col, m.font_label, COL_TEXT), t);
  }
  if (r.ap_on && (r.mode == app::LinkMode::Ap || r.mode == app::LinkMode::Fallback)) build_qr(info, r);
  if (r.sta_ip[0] || (r.ap_on && r.ap_ip[0])) {   // one line across the page, under the QR code
    lv_label_set_text(line(body, m.font_label, COL_WARN),
                      "Open on this network: any device on it can control the outputs");
  }

  // Actions, three to a row.
  lv_obj_t* acts = plain(body);
  lv_obj_set_width(acts, lv_pct(100));
  lv_obj_set_height(acts, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(acts, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_row(acts, m.gap, 0);
  lv_obj_set_style_pad_column(acts, m.gap, 0);
  const int32_t w3 = 32;
  if (r.mode == app::LinkMode::Fallback) enable(make_btn(acts, "RETRY NOW", Act::Retry, true, w3), !busy);
  enable(make_btn(acts, "JOIN NETWORK", Act::Join, true, w3), !busy);
  enable(make_btn(acts, "NEW PASSWORD", Act::NewPass, false, w3), !busy);
  enable(make_btn(acts, "SET PASSWORD", Act::SetPass, false, w3), !busy);
  if (r.sta_saved) enable(make_btn(acts, "FORGET", Act::Forget, false, w3), true);   // preempts a join
}

void build_confirm(bool forget) {
  const ui::Metrics& m = ui_metrics();
  const app::LinkReport& r = s_link.r;
  lv_label_set_text(hdr_title, "CONFIRM");
  char t[160];
  if (forget) {
    snprintf(t, sizeof t, "Forget %s? This board leaves that network and starts its own SoftAP.",
             r.sta_ssid[0] ? r.sta_ssid : "the saved network");
  } else {
    snprintf(t, sizeof t, "Devices on %s will be disconnected. A new random password replaces the current one.",
             r.ap_ssid[0] ? r.ap_ssid : "the SoftAP");
  }
  lv_obj_t* l = line(body, m.font_body, COL_TEXT);
  lv_obj_set_flex_grow(l, 1);
  lv_label_set_text(l, t);
  lv_obj_t* row = plain(body);
  lv_obj_set_width(row, lv_pct(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, m.gap, 0);
  make_btn(row, "CANCEL", Act::Cancel, false, 49);
  make_btn(row, "OK", Act::ConfirmOk, true, 49);
}

void show_kb_async(void* arg) {
  // the view may have changed again before this runs: only the current entry box gets the keyboard
  if (arg && arg == (void*)ta_entry) kb_attach();
}

void entry_clicked_cb(lv_event_t* e) {
  LV_UNUSED(e);
  kb_attach();
}

void entry_clicked_cb(lv_event_t* e);

// Validity of what is typed, by view.
bool entry_valid() {
  if (!ta_entry) return false;
  const char* t = s_text;
  switch (s_view) {
    case View::SetPass:  return app::apPassValid(t);
    case View::JoinSsid: return app::netSsidValid(t);
    case View::JoinPass: return s_join_secured ? app::apPassValid(t) : app::netPassValid(t);
    default:             return false;
  }
}

void refresh_entry() {
  const bool ok = entry_valid() && !s_wait;
  // Dimmed, not disabled: switching the state of a header button while a key is being handled
  // makes the keyboard type that key twice. A tap on a dimmed button does nothing (act_cb).
  if (btn_submit) lv_obj_set_style_opa(btn_submit, ok ? LV_OPA_COVER : LV_OPA_40, 0);
  if (!lbl_hint || !ta_entry) return;
  const bool typed = s_text_len > 0;
  lv_obj_set_style_text_color(lbl_hint, lv_color_hex(typed && !entry_valid() ? COL_WARN : COL_MUTED), 0);
}

void build_entry() {
  const ui::Metrics& m = ui_metrics();
  const bool pass_kind = s_view != View::JoinSsid;
  char t[160];
  const char* title = "AP PASSWORD";
  const char* submit = "OK";
  const char* hint = "8 to 63 characters";
  if (s_view == View::JoinSsid) { title = "NETWORK NAME"; submit = "NEXT"; hint = "1 to 32 characters"; }
  if (s_view == View::JoinPass) {
    title = "JOIN";
    submit = "JOIN";
    hint = s_join_secured ? "8 to 63 characters" : "Open network: leave empty";
  }
  lv_label_set_text(hdr_title, title);
  if (pass_kind) btn_show = hdr_keep(make_btn(hdr, "SHOW", Act::Show, false, 0));
  btn_submit = hdr_keep(make_btn(hdr, submit, Act::Submit, true, 0));

  if (s_view == View::JoinPass) snprintf(t, sizeof t, "Network: %s", s_join_name);
  else if (s_view == View::JoinSsid) snprintf(t, sizeof t, "Network not in the list");
  else snprintf(t, sizeof t, "New password for %s", s_link.r.ap_ssid);
  lv_label_set_text(line(body, m.font_label, COL_MUTED), t);

  wipe_entry();
  s_placeholder = pass_kind ? "password" : "name";
  ta_entry = lv_obj_create(body);
  lv_obj_set_size(ta_entry, lv_pct(100), m.min_target);
  lv_obj_add_style(ta_entry, &style_dropdown, 0);
  lv_obj_set_style_radius(ta_entry, m.radius, 0);
  lv_obj_set_style_pad_hor(ta_entry, m.gap, 0);
  lv_obj_set_style_pad_ver(ta_entry, 0, 0);
  lv_obj_clear_flag(ta_entry, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(ta_entry, entry_clicked_cb, LV_EVENT_CLICKED, nullptr);
  lbl_entry = lv_label_create(ta_entry);
  lv_obj_set_width(lbl_entry, lv_pct(100));
  lv_label_set_long_mode(lbl_entry, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_font(lbl_entry, font_px(m.font_body), 0);
  lv_obj_align(lbl_entry, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_update_layout(ta_entry);
  render_entry();

  lbl_hint = line(body, m.font_label, COL_MUTED);
  lv_label_set_text(lbl_hint, hint);
  refresh_entry();
  lv_async_call(show_kb_async, ta_entry);   // after the tap that opened this view has been fully handled
}

// The scan list is shown only for the scan this page asked for (plan 20 §20.3.7).
bool scan_valid() {
  return s_scan_asked && !s_wait && s_link.req_seq != 0 && s_scan.seq == s_link.req_seq &&
         s_link.last_err == app::NetErr::None;
}

void build_join() {
  const ui::Metrics& m = ui_metrics();
  lv_label_set_text(hdr_title, "JOIN NETWORK");
  const bool busy = s_link.busy || s_wait;
  enable(hdr_keep(make_btn(hdr, "SCAN", Act::Scan, true, 0)), !busy);

  lv_obj_t* grid = plain(body);
  lv_obj_set_width(grid, lv_pct(100));
  lv_obj_set_flex_grow(grid, 1);
  lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(grid, m.gap, 0);
  lv_obj_set_style_pad_column(grid, m.gap, 0);
  const bool have = scan_valid();
  if (!have) {
    const char* msg = "Tap SCAN to look for networks";
    if (s_wait) msg = "Scanning...";
    else if (s_result[0]) msg = s_result;
    lv_obj_t* l = line(grid, m.font_body, s_result[0] && !s_wait ? COL_WARN : COL_MUTED);
    lv_label_set_text(l, msg);
  } else if (s_scan.count == 0) {
    lv_label_set_text(line(grid, m.font_body, COL_MUTED), "No networks found");
  }
  if (have) {
    for (uint8_t i = 0; i < s_scan.count && i < app::kNetScanMax; ++i)
      make_btn(grid, s_scan.nets[i].ssid, Act::Join, false, 32, (intptr_t)(i + 1));
  }
  make_btn(grid, "OTHER...", Act::Other, false, 32);
}

void build_view() {
  if (!overlay_wifi) return;
  ta_entry = lbl_entry = btn_submit = btn_show = lbl_hint = nullptr;
  for (lv_obj_t*& d : hdr_dyn) { if (d) lv_obj_delete(d); d = nullptr; }
  lv_obj_clean(body);
  switch (s_view) {
    case View::Status:        build_status(); break;
    case View::ConfirmNew:    build_confirm(false); break;
    case View::ConfirmForget: build_confirm(true); break;
    case View::SetPass:
    case View::JoinSsid:
    case View::JoinPass:      build_entry(); break;
    case View::JoinList:      build_join(); break;
  }
}

void go_view(View v) {
  if (!overlay_wifi) return;
  wipe_entry();
  kb_detach();
  kb_hide();
  s_view = v;
  build_view();
}

void close_wifi() {
  wipe_entry();
  kb_detach();
  kb_hide();
  lv_indev_t* in = lv_indev_active();
  if (in) lv_indev_wait_release(in);
  if (tmr_wifi) { lv_timer_del(tmr_wifi); tmr_wifi = nullptr; }
  if (overlay_wifi) { lv_obj_del(overlay_wifi); overlay_wifi = nullptr; }
  hdr_title = hdr = body = nullptr;
  for (lv_obj_t*& d : hdr_dyn) d = nullptr;   // deleted with the overlay
  ta_entry = lbl_entry = btn_submit = btn_show = lbl_hint = nullptr;
  wipe_entry();
  // the copy of the link state holds the SoftAP password and the station name, the scan list names
  app::secureZero(&s_link, sizeof s_link);
  app::secureZero(&s_scan, sizeof s_scan);
  s_seen_gen = s_seen_scan_gen = 0;
  s_wait = false;
  s_wait_kind = Wait::None;
  s_scan_asked = false;
  s_result[0] = '\0';
  app::secureZero(s_join_name, sizeof s_join_name);
}

// ---- events ----------------------------------------------------------------------------------

void on_back(lv_event_t* e) {
  LV_UNUSED(e);
  if (s_view == View::Status) close_wifi();
  else go_view(s_view == View::JoinSsid || s_view == View::JoinPass ? View::JoinList : View::Status);
}

void refresh_entry_async(void* arg) {
  if (arg && arg == (void*)ta_entry) refresh_entry();
}

void hide_kb_async(void* arg) {
  LV_UNUSED(arg);
  kb_detach();
  kb_hide();
}

// Key events of the shared keyboard while an entry view is up. The page buffer takes the key; the
// dimmed state of the submit button follows after the event (changing another button inside the
// key's own event makes the keyboard type the key twice).
void key_cb(lv_event_t* e) {
  const lv_event_code_t code = lv_event_get_code(e);
  lv_obj_t* kb = lv_event_get_current_target_obj(e);
  if (!ta_entry) return;
  // The keyboard's own OK key raises READY while its button is still being released: hiding it
  // inside that event leaves the key marked as pressed and the next key is typed twice.
  if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) { lv_async_call(hide_kb_async, nullptr); return; }
  if (code != LV_EVENT_VALUE_CHANGED) return;
  const uint32_t id = lv_keyboard_get_selected_button(kb);
  if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
  const char* txt = lv_buttonmatrix_get_button_text(kb, id);
  if (!txt || !txt[0]) return;
  if (!strcmp(txt, "abc") || !strcmp(txt, "ABC") || !strcmp(txt, "1#") || !strcmp(txt, LV_SYMBOL_OK) ||
      !strcmp(txt, LV_SYMBOL_CLOSE) || !strcmp(txt, LV_SYMBOL_KEYBOARD) || !strcmp(txt, LV_SYMBOL_LEFT) ||
      !strcmp(txt, LV_SYMBOL_RIGHT) || !strcmp(txt, "+/-")) return;   // mode and cursor keys: no text
  if (!strcmp(txt, "Enter") || !strcmp(txt, LV_SYMBOL_NEW_LINE)) { lv_async_call(hide_kb_async, nullptr); return; }
  if (!strcmp(txt, LV_SYMBOL_BACKSPACE)) entry_back();
  else entry_add(txt);
  render_entry();
  lv_async_call(refresh_entry_async, ta_entry);
}

void act_cb(lv_event_t* e) {
  const intptr_t u = (intptr_t)lv_event_get_user_data(e);
  const Act a = (Act)(u & 0xFF);
  const intptr_t arg = u >> 8;
  switch (a) {
    case Act::Retry:
      if (send_plain(app::CmdType::NetRetry, Wait::Retry)) go_view(View::Status); else build_view();
      break;
    case Act::Join:
      if (arg > 0) {   // a row of the scan list
        const uint8_t i = (uint8_t)(arg - 1);
        if (i < s_scan.count && i < app::kNetScanMax) {
          snprintf(s_join_name, sizeof s_join_name, "%s", s_scan.nets[i].ssid);
          s_join_secured = s_scan.nets[i].secured != 0;
          go_view(View::JoinPass);
        }
      } else {
        s_scan_asked = false;
        s_result[0] = '\0';
        go_view(View::JoinList);
      }
      break;
    case Act::NewPass:   go_view(View::ConfirmNew); break;
    case Act::SetPass:   go_view(View::SetPass); break;
    case Act::Forget:    go_view(View::ConfirmForget); break;
    case Act::Cancel:    go_view(View::Status); break;
    case Act::Other:
      s_join_name[0] = '\0';
      s_join_secured = false;
      go_view(View::JoinSsid);
      break;
    case Act::Scan:
      if (send_plain(app::CmdType::NetScan, Wait::Scan)) s_scan_asked = true;
      build_view();
      break;
    case Act::ConfirmOk: {
      const bool ok = s_view == View::ConfirmForget ? send_plain(app::CmdType::NetForget, Wait::Forget)
                                                    : send_plain(app::CmdType::NetApPassNew, Wait::ApNew);
      (void)ok;
      go_view(View::Status);
      break;
    }
    case Act::Show: {
      if (!ta_entry) break;
      s_show = !s_show;   // the keyboard stays as it is
      lv_label_set_text(lv_obj_get_child(btn_show, 0), s_show ? "HIDE" : "SHOW");
      render_entry();
      break;
    }
    case Act::Submit: {
      if (!ta_entry || !entry_valid()) break;   // an invalid entry sends nothing
      if (s_view == View::JoinSsid) {
        snprintf(s_join_name, sizeof s_join_name, "%.*s", (int)(sizeof s_join_name - 1), s_text);
        s_join_secured = false;   // not known: an empty password is allowed
        go_view(View::JoinPass);
        break;
      }
      char pw[app::kPassBufLen];
      snprintf(pw, sizeof pw, "%s", s_text);
      if (s_view == View::JoinPass) (void)send_join(s_join_name, pw);
      else (void)send_ap_pass(pw);
      app::secureZero(pw, sizeof pw);
      go_view(View::Status);
      break;
    }
  }
}

// ---- tick ------------------------------------------------------------------------------------

void update_wait() {
  if (!s_wait) return;
  if (s_link.refused != s_wait_refused0) {
    s_wait = false;
    set_result(err_text(app::NetErr::Busy));
    s_dirty = true;
  } else if (s_link.req_seq != s_wait_seq0 && !s_link.busy) {
    s_wait = false;
    set_result(err_text(s_link.last_err));
    s_dirty = true;
  } else if (lv_tick_elaps(s_wait_t0) > kGiveUpMs) {
    s_wait = false;
    set_result(err_text(app::NetErr::Timeout));
    s_dirty = true;
  }
}

void on_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  if (!overlay_wifi) return;
  app_bus::readLink(&s_link);
  app_bus::readNetScan(&s_scan);
  update_wait();
  const bool changed = s_link.generation != s_seen_gen || s_scan.generation != s_seen_scan_gen || s_dirty;
  if (!changed) return;
  s_seen_gen = s_link.generation;
  s_seen_scan_gen = s_scan.generation;
  s_dirty = false;
  if (s_view == View::Status || s_view == View::JoinList) build_view();
}

void open_wifi_panel() {
  if (!screen_main || overlay_wifi) return;
  const ui::Metrics& m = ui_metrics();
  lv_obj_t* page = make_page_overlay(&overlay_wifi, LV_OPA_COVER);
  lv_obj_set_style_pad_all(page, m.pad, 0);
  lv_obj_set_style_pad_row(page, m.gap, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);

  hdr = plain(page);
  lv_obj_set_size(hdr, lv_pct(100), m.header_h);
  lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(hdr, m.gap, 0);
  make_back_button(hdr, on_back);
  hdr_title = lv_label_create(hdr);
  lv_obj_add_style(hdr_title, &style_title, 0);
  lv_obj_set_flex_grow(hdr_title, 1);

  body = plain(page);
  lv_obj_set_width(body, lv_pct(100));
  lv_obj_set_flex_grow(body, 1);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(body, m.gap, 0);

  s_view = View::Status;
  s_wait = false;
  s_scan_asked = false;
  s_result[0] = '\0';
  s_dirty = false;
  app_bus::readLink(&s_link);
  app_bus::readNetScan(&s_scan);
  s_seen_gen = s_link.generation;
  s_seen_scan_gen = s_scan.generation;
  build_view();
  tmr_wifi = lv_timer_create(on_tick, kTickMs, nullptr);
}

}  // namespace

void wifi_open() { open_wifi_panel(); }

// Simulator hooks (no product caller): feed text through the same path as the keyboard, and expose
// the page-owned buffers so a scenario can check they are wiped after the page closes.
void wifi_test_type(const char* t) { entry_add(t); render_entry(); refresh_entry(); }
lv_obj_t* wifi_test_entry() { return ta_entry; }
void wifi_test_buffers(const char** text, const char** disp, size_t* cap) {
  *text = s_text; *disp = s_disp; *cap = sizeof s_text;
}

}  // namespace uiint

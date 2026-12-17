// The five scenarios of plan 17 G5, against the cycle-16 screens. Each one runs in its own
// process (see main.cpp); the scenario plays the owner by calling ui_update_*.
#include <stdio.h>
#include <string.h>

#include <string>

#include "Metrics.h"
#include "PatternLibrary.h"
#include "app_core/UiPolicy.h"
#include "fake_bus.h"
#include "harness.h"
#include "host_sim.h"
#include "scenarios.h"
#include "ui_lvgl.h"

namespace sim {
namespace {

std::string builtinLabel(size_t i) {
  const PatternRef* p = PatternLibrary::builtinByIndex(i);
  if (!p) return "";
  const char* f = PatternLibrary::friendlyName(p->name_key);
  return f ? f : p->name_key;
}

void fillTable() {
  fakebus::World& w = fakebus::world();
  w.table_info.valid = 1; w.table_info.seq = 1; w.table_info.slot_count = 360;
  w.table_info.degrees = 720; w.table_info.channel_mask = 7;
  for (int i = 0; i < 360; ++i)
    w.table[i] = (uint8_t)(((i / 6) % 2 ? 1 : 0) | (((i / 12) % 2) ? 2 : 0) | (((i / 30) % 2) ? 4 : 0));
  w.live.rpm_now = 1500; w.live.cycle_us = 40000;
}

// HOME: every tab, every page, and HOME with its pattern list open (plan §5.10).
void audit_all_screens() {
  checkpoint("home");
  const Rect dd = rectOf(findObj("dropdown", 0));
  tapObj("dropdown", 0);
  wait(300);
  checkpoint("home_list_open");
  tap((dd.x1 + dd.x2) / 2, (dd.y1 + dd.y2) / 2);   // the closed box stays visible: closes the list
  wait(300);
  checkpoint("home_list_closed");
  tapText("ADVANCED");
  wait(100);
  checkpoint("advanced");
  tapText("SWEEP");
  wait(150);
  setPageName("sweep");
  checkpoint("sweep");
  closePage();
  tapText("WAVEFORM");
  wait(200);
  setPageName("wave");
  checkpoint("wave");
  closePage();
  tapText("HOME");
  wait(100);
  checkpoint("home_again");
}

// I16: the values typed on SWEEP are the values sent.
void sweep_roundtrip() {
  fillTable();
  openPage("sweep", "SWEEP");
  checkpoint("sweep_open");
  tapObj("spinbox", 0);            // High RPM
  wait(100);
  typeKeys("6000"); tapText("OK"); wait(100);
  tapObj("spinbox", 1);            // Low RPM
  wait(100);
  typeKeys("600"); tapText("OK"); wait(100);
  tapObj("spinbox", 2);            // Interval us
  wait(100);
  typeKeys("2000"); tapText("OK"); wait(100);
  tapObj("dropdown", 0);           // mode
  wait(200);
  tapText("LINEAR");
  wait(200);
  checkpoint("sweep_values");
  expectNoCmd("no_cmd_before_start");
  tapText("STOP");
  expectCmd("stop_sent", "Stop");
  tapText("START");
  expectCmd("sweep_sent", "SetSweep 600 6000 1 2000");
  expectCmd("start_sent", "Start");
  expectNoCmd("nothing_else");
  checkpoint("sweep_started");
  closePage();
  expectCmd("back_stops", "Stop");
}

void wave_smoke() {
  fillTable();
  openPage("wave", "WAVEFORM");
  wait(300);
  checkpoint("wave_open");
  tapText("ZOOM+");
  wait(200);
  checkpoint("wave_zoom");
  tapText("PAUSE");
  wait(200);
  expectText("wave_shows_play", "PLAY");
  checkpoint("wave_paused");
  tapText("PLAY");
  wait(100);
  expectText("wave_shows_pause", "PAUSE");
  closePage();
  tapText("WAVEFORM");
  wait(300);
  setPageName("wave");
  checkpoint("wave_reopened");
  closePage();
}

// P7 (addendum §7): the closed box shows the playing pattern's name, and is redrawn when it
// changes. Order matters: the first failing assertion on today's code is closed_name_after_filter.
void home_closed_text() {
  const size_t n = PatternLibrary::builtinCount();
  const size_t a = 3, b = n > 40 ? 5 : 4, other = n - 1;
  const std::string na = builtinLabel(a), nb = builtinLabel(b), no = builtinLabel(other);
  // a filter made of the letters of `other`'s name: it hides the rows of a and b
  std::string filter;
  for (char c : no) if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) { filter += (char)(c | 0x20); if (filter.size() == 5) break; }
  printf("home_closed_text: a='%s' b='%s' other='%s' filter='%s'\n", na.c_str(), nb.c_str(), no.c_str(), filter.c_str());

  lv_obj_t* dd = findObj("dropdown", 0);
  checkpoint("home_start");
  snapshot(dd);
  ui_update_pattern((uint8_t)a);
  wait(300);
  expectShown("closed_name_after_announce", dd, na.c_str());
  expectPixelsChanged("closed_pixels_after_announce", dd);
  checkpoint("home_announced");

  tapObj("textarea", 0);           // the filter box
  wait(200);
  typeKeys(filter.c_str());
  wait(200);
  checkpoint("home_filtered");
  expectShown("closed_name_after_filter", dd, na.c_str());

  // announce a built-in whose row the filter hides: nothing but the closed-box refresh redraws
  snapshot(dd);
  ui_update_pattern((uint8_t)b);
  wait(300);
  expectShown("closed_name_hidden_row", dd, nb.c_str());
  expectPixelsChanged("closed_pixels_hidden_row", dd);
  checkpoint("home_hidden_row");
}

// P8 (addendum §7): the keypad's readout is not covered by any key; keys are touch-sized.
void keypad_readout() {
  fillTable();
  openPage("sweep", "SWEEP");
  char old[16];
  snprintf(old, sizeof old, "%ld", (long)lv_spinbox_get_value(findObj("spinbox", 1)));
  tapObj("spinbox", 1);
  wait(150);
  lv_obj_t* readout = findLabel(old);   // fresh: the old value is shown
  checkpoint("keypad_open");
  expectUnoccluded("readout_unoccluded", readout);
  typeKeys("12");
  expectText("readout_text", "12");
  checkpoint("keypad_typed");
  lv_obj_t* bm = findObj("btnmatrix", 0);
  expectTrue("ok_disabled_below_min", bm && lv_buttonmatrix_has_button_ctrl(bm, 13, LV_BUTTONMATRIX_CTRL_DISABLED),
             "OK is enabled for 12 (range starts at 100)");
  typeKeys("00");
  expectText("readout_valid", "1200");
  expectTrue("ok_enabled_in_range", bm && !lv_buttonmatrix_has_button_ctrl(bm, 13, LV_BUTTONMATRIX_CTRL_DISABLED),
             "OK is disabled for 1200");
  const ui::Metrics& m = ui::metricsFor(app::uiClassFor((uint16_t)g_w, (uint16_t)g_h, (uint16_t)g_diag));
  int small = 0, keys = 0;
  for (const Target& t : collectTargets(findRoot()))
    if (t.cls == "btnmatrix:key") { ++keys; if (std::min(rw(t.r), rh(t.r)) < (int)m.primary_target) ++small; }
  expectTrue("keys_primary_target", keys > 0 && small == 0, "a key side is below primary_target");
  tapText("OK");
  wait(150);
  expectTrue("commit_writes_box", lv_spinbox_get_value(findObj("spinbox", 1)) == 1200, "the box did not take 1200");
  closePage();
}


// G9fix: keypad edges. Cancel, CLR/backspace, repeated open, slide-off OK, click-through on OK.
static bool keyCentre(const char* text, int* x, int* y) {
  for (const Target& t : collectTargets(findRoot()))
    if (t.cls == "btnmatrix:key" && t.text == text) { *x = (t.r.x1 + t.r.x2) / 2; *y = (t.r.y1 + t.r.y2) / 2; return true; }
  return false;
}
static lv_obj_t* g_box[3];   // the SWEEP boxes, captured before a keypad hides that page from the finder
static long boxVal(int n) { return g_box[n] ? (long)lv_spinbox_get_value(g_box[n]) : -1; }
static bool keypadUp() { return findObj("btnmatrix", 0) != nullptr; }

void keypad_edges() {
  fillTable();
  openPage("sweep", "SWEEP");
  for (int i = 0; i < 3; ++i) g_box[i] = findObj("spinbox", i);
  const long v0 = boxVal(1);
  const long hi0 = boxVal(0), iv0 = boxVal(2);

  // Cancel leaves the value unchanged.
  tapObj("spinbox", 1); wait(150);
  expectTrue("opens", keypadUp(), "keypad did not open");
  typeKeys("777");
  tapText("Cancel"); wait(150);
  expectTrue("cancel_closes", !keypadUp(), "keypad still up after Cancel");
  expectTrue("cancel_keeps_value", boxVal(1) == v0, "Cancel changed the value");
  expectTrue("cancel_no_clickthrough", !keypadUp() && boxVal(0) == hi0 && boxVal(2) == iv0,
             "something behind the keypad reacted to Cancel");
  expectNoCmd("cancel_no_cmd");

  // CLR and backspace.
  tapObj("spinbox", 1); wait(150);
  typeKeys("1234");
  expectText("typed_1234", "1234");
  tapText(LV_SYMBOL_BACKSPACE);
  expectText("backspace_123", "123");
  tapText("CLR");
  expectText("clr_empty", "-");
  typeKeys("1500");
  checkpoint("keypad_after_clr");
  tapText("OK"); wait(150);
  expectTrue("clr_then_commit", boxVal(1) == 1500, "value after CLR + 1500 + OK is not 1500");

  // Opening the keypad again and again: one overlay at a time, fresh entry each time.
  for (int i = 0; i < 3; ++i) {
    tapObj("spinbox", 1); wait(150);
    expectTrue("reopen_single", keypadUp() && findObj("btnmatrix", 1) == nullptr, "no keypad or more than one");
    expectText("reopen_shows_current", "1500");
    typeKeys("9");
    tapText("Cancel"); wait(150);
    expectTrue("reopen_closed", !keypadUp(), "keypad still up");
  }
  expectTrue("reopen_value_kept", boxVal(1) == 1500, "value changed by cancelled sessions");

  // Press OK, slide off, release: must not commit and must not close.
  tapObj("spinbox", 1); wait(150);
  typeKeys("1300");
  int ox = 0, oy = 0;
  expectTrue("ok_found", keyCentre("OK", &ox, &oy), "no OK key");
  drag(ox, oy, 4, oy, 200);
  wait(100);
  expectTrue("slide_off_no_commit", boxVal(1) == 1500, "sliding off OK committed");
  expectTrue("slide_off_stays_open", keypadUp(), "sliding off OK closed the keypad");
  checkpoint("keypad_slide_off");

  // Slow tap on OK (finger down for 200 ms): nothing behind the keypad gets the click.
  expectTrue("ok_found2", keyCentre("OK", &ox, &oy), "no OK key");
  hold(ox, oy, 200);
  wait(200);
  expectTrue("ok_commits", boxVal(1) == 1300, "OK did not commit 1300");
  expectTrue("ok_no_clickthrough", !keypadUp() && boxVal(0) == hi0 && boxVal(2) == iv0,
             "a control behind the keypad reacted to the OK tap (keypad reopened or value changed)");
  expectNoCmd("ok_no_cmd");
  checkpoint("keypad_after_ok");
  closePage();
}

// G6: stored DSL sources listed under SAVED, loaded by name, followed by the closed box.
void saved_stored() {
  fakebus::World& w = fakebus::world();
  app::savedAdd(&w.saved, "alpha_saved", 360, 720, 1);
  const char* names[] = {"bravo_dsl", "charlie_dsl"};
  for (size_t i = 0; i < 2; ++i) snprintf(w.stored.name[i], sizeof w.stored.name[i], "%s", names[i]);
  app::storedAdopt(&w.stored, 2, true);   // more files exist than are listed
  ui_update_saved();
  wait(300);
  lv_obj_t* dd = findObj("dropdown", 0);
  checkpoint("saved_home");
  tapObj("dropdown", 0);
  wait(300);
  const char* opts = lv_dropdown_get_options(dd);
  expectTrue("saved_title_more", opts && strstr(opts, "-- SAVED (more on device) --") != nullptr,
             "the SAVED header lacks the marker");
  expectTrue("stored_rows_listed", opts && strstr(opts, "bravo_dsl") && strstr(opts, "charlie_dsl"), "stored names missing");
  checkpoint("saved_list_open");
  tapText("charlie_dsl");
  wait(200);
  expectCmd("load_stored_sent", "LoadStored charlie_dsl");
  expectNoCmd("nothing_else");
  expectTrue("no_text_leak", fakebus::textOutstanding() == 0, "owned text was not handed on");

  w.stored.active = 1;                     // the owner reports the load
  snapshot(dd);
  ui_update_saved();
  wait(300);
  expectShown("closed_follows_stored", dd, "charlie_dsl");
  expectPixelsChanged("closed_stored_pixels", dd);
  checkpoint("saved_active_stored");

  ui_show_error("DSL compile error");
  wait(200);
  expectText("error_line", "DSL compile error");
  checkpoint("saved_error");

  w.queue_full = true;                     // a refused submit frees the text and says so
  tapObj("dropdown", 0);
  wait(300);
  tapText("charlie_dsl");
  wait(200);
  w.queue_full = false;
  expectNoCmd("refused_not_recorded");
  expectText("queue_full_error", "Control queue full");
  expectTrue("refused_text_freed", fakebus::textOutstanding() == 0, "text leaked after a refused submit");
  checkpoint("saved_queue_full");
}
}  // namespace

const std::vector<Scenario>& scenarios() {
  static const std::vector<Scenario> v = {
    {"audit_all_screens", audit_all_screens}, {"sweep_roundtrip", sweep_roundtrip},
    {"wave_smoke", wave_smoke}, {"home_closed_text", home_closed_text},
    {"keypad_readout", keypad_readout}, {"keypad_edges", keypad_edges}, {"saved_stored", saved_stored}};
  return v;
}
}  // namespace sim

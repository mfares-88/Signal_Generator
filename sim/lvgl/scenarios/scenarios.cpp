// The five scenarios of plan 17 G5, against the cycle-16 screens. Each one runs in its own
// process (see main.cpp); the scenario plays the owner by calling ui_update_*.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Metrics.h"
#include "PatternLibrary.h"
#include "PickerModel.h"
#include "Stepper.h"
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

// The value label of a SWEEP field card, found by its caption. The card is a button whose
// children are caption, value and unit; the page must be the audited root (no keypad up).
lv_obj_t* cardValue(const char* caption) {
  lv_obj_t* cap = findLabel(caption);
  lv_obj_t* card = cap ? lv_obj_get_parent(cap) : nullptr;
  return card ? lv_obj_get_child(card, 1) : nullptr;
}
long labelNum(lv_obj_t* l) { return l ? atol(lv_label_get_text(l)) : -1; }

// The HOME pattern button: the first button of the HOME page, ahead of the tab bar's.
lv_obj_t* patternButton() { return findObj("btn", 0); }

// Open the picker from HOME and name the page for the audit.
void openPicker() {
  tapObj("btn", 0);
  wait(300);
  setPageName("picker");
}

lv_obj_t* tableObj() { return findObj("table", 0); }

// The text of the table row that is a target with this exact text, or "" when there is none.
bool hasRow(const char* text) {
  for (const Target& t : collectTargets(findRoot()))
    if (t.cls == "table:row" && t.text == text) return true;
  return false;
}

// The owner's active row carries the OK mark in the second column.
bool rowMarked(const char* name) {
  lv_obj_t* t = tableObj();
  if (!t) return false;
  for (uint32_t r = 0; r < lv_table_get_row_count(t); ++r) {
    const char* c0 = lv_table_get_cell_value(t, r, 0);
    const char* c1 = lv_table_get_cell_value(t, r, 1);
    if (c0 && !strcmp(c0, name)) return c1 && !strcmp(c1, LV_SYMBOL_OK);
  }
  return false;
}

// The shared text keyboard, found on the top layer (hidden or not).
lv_obj_t* keyboardObj() {
  lv_obj_t* top = lv_layer_top();
  for (uint32_t i = 0; i < lv_obj_get_child_count(top); ++i) {
    lv_obj_t* c = lv_obj_get_child(top, i);
    if (!strcmp(clsName(c), "keyboard")) return c;
  }
  return nullptr;
}

lv_obj_t* targetObj(const char* text) {
  for (const Target& t : collectTargets(findRoot()))
    if (t.text == text) return t.obj;
  return nullptr;
}

// SetRpm values a held stepper key sends, from the stepper model: the first step of a hold, then
// each repeat; a step that does not change the value sends nothing.
std::vector<int> heldSequence(int start, int dir, int steps, int lo, int hi) {
  ui::Stepper s;
  ui::stepBegin(&s, lo, hi, start);
  std::vector<int> v;
  int prev = s.value;
  int cur = ui::stepApply(&s, dir, false);
  if (cur != prev) v.push_back(cur);
  prev = cur;
  for (int i = 1; i < steps; ++i) {
    cur = ui::stepApply(&s, dir, true);
    if (cur != prev) v.push_back(cur);
    prev = cur;
  }
  return v;
}

int cmdRpm(const std::string& line) { return line.rfind("SetRpm ", 0) == 0 ? atoi(line.c_str() + 7) : -1; }

// HOME with its picker open, every tab, every page (plan 19 §4.6).
void audit_all_screens() {
  checkpoint("home");
  openPicker();
  checkpoint("picker_open");
  tapText("Dist.");
  wait(100);
  checkpoint("picker_dist");
  const Rect back = rectOf(findLabel(LV_SYMBOL_LEFT " Back"));
  tapObj("textarea", 0);
  wait(200);
  checkpoint("picker_search_keyboard");
  tap((back.x1 + back.x2) / 2, (back.y1 + back.y2) / 2);   // the keyboard hides with the picker
  wait(100);
  setPageName("");
  checkpoint("home_after_picker");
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

// I16: the values typed on SWEEP are the values sent. R1: segmented mode, field cards, range bar.
void sweep_roundtrip() {
  fillTable();
  openPage("sweep", "SWEEP");
  checkpoint("sweep_open");
  const ui::Metrics& m = ui::metricsFor(app::uiClassFor((uint16_t)g_w, (uint16_t)g_h, (uint16_t)g_diag));
  tapText("HIGH RPM");
  wait(100);
  typeKeys("6000"); tapText("OK"); wait(100);
  tapText("LOW RPM");
  wait(100);
  typeKeys("600"); tapText("OK"); wait(100);
  tapText("INTERVAL");
  wait(100);
  typeKeys("2000"); tapText("OK"); wait(100);
  tapText("LINEAR");
  wait(200);
  expectTrue("mode_checked", lv_buttonmatrix_has_button_ctrl(findObj("btnmatrix", 0), 1, LV_BUTTONMATRIX_CTRL_CHECKED),
             "LINEAR is not the checked key");
  checkpoint("sweep_values");

  // The range bar sits in the gap under the LOW and HIGH cards and spans both.
  lv_obj_t* bar = findObj("bar", 0);
  expectTrue("bar_exists", bar != nullptr, "no range bar");
  if (bar) {
    const Rect b = rectOf(bar);
    const Rect lo = rectOf(lv_obj_get_parent(findLabel("LOW RPM")));
    const Rect hi = rectOf(lv_obj_get_parent(findLabel("HIGH RPM")));
    const Rect iv = rectOf(lv_obj_get_parent(findLabel("INTERVAL")));
    expectTrue("bar_in_gap", b.y1 > lo.y2 && b.y2 < iv.y1 && b.y1 - lo.y2 - 1 <= (int)m.gap && iv.y1 - b.y2 - 1 <= (int)m.gap,
               "the bar is not in the gap between the LOW/HIGH cards and INTERVAL");
    expectTrue("bar_spans_cards", b.x1 <= lo.x1 && b.x2 >= hi.x2, "the bar does not span both cards");
    expectTrue("bar_range", lv_bar_get_min_value(bar) == 600 && lv_bar_get_max_value(bar) == 6000,
               "the bar range is not [LOW, HIGH]");
  }
  expectNoCmd("no_cmd_before_start");
  tapText("STOP");
  expectCmd("stop_sent", "Stop");
  tapText("START");
  expectCmd("sweep_sent", "SetSweep 600 6000 1 2000");
  expectCmd("start_sent", "Start");
  expectNoCmd("nothing_else");
  checkpoint("sweep_started");

  // The marker follows a published live RPM.
  fakebus::world().live.rpm_now = 3000;
  wait(300);
  expectTrue("marker_3000", bar && lv_bar_get_value(bar) == 3000, "the bar marker is not at 3000");
  checkpoint("sweep_live_3000");
  fakebus::world().live.rpm_now = 4500;
  wait(300);
  expectTrue("marker_4500", bar && lv_bar_get_value(bar) == 4500, "the bar marker did not follow 4500");
  expectText("live_readout", "4500");
  checkpoint("sweep_live_4500");

  closePage();
  expectCmd("back_stops", "Stop");
  expectTrue("page_gone", findObj("bar", 0) == nullptr, "the SWEEP page is still shown after Back");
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

// P7 (addendum §7), on the pattern button: it shows the playing pattern's name, and is redrawn when
// the owner announces another one.
void home_closed_text() {
  const size_t n = PatternLibrary::builtinCount();
  const size_t a = 3, b = n > 40 ? 5 : 4;
  const std::string na = builtinLabel(a), nb = builtinLabel(b);
  printf("home_closed_text: a='%s' b='%s'\n", na.c_str(), nb.c_str());

  lv_obj_t* btn = patternButton();
  checkpoint("home_start");
  snapshot(btn);
  ui_update_pattern((uint8_t)a);
  wait(300);
  expectText("closed_name_after_announce", na.c_str());
  expectPixelsChanged("closed_pixels_after_announce", btn);
  checkpoint("home_announced");

  snapshot(btn);
  ui_update_pattern((uint8_t)b);
  wait(300);
  expectText("closed_name_follows", nb.c_str());
  expectTrue("closed_name_replaced", findLabel(na.c_str()) == nullptr, "the old name is still shown");
  expectPixelsChanged("closed_pixels_follow", btn);
  checkpoint("home_announced_again");
}

// P8 (addendum §7): the keypad's readout is not covered by any key; keys are touch-sized.
void keypad_readout() {
  fillTable();
  openPage("sweep", "SWEEP");
  char old[16];
  lv_obj_t* low = cardValue("LOW RPM");
  snprintf(old, sizeof old, "%ld", labelNum(low));
  tapText("LOW RPM");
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
  expectTrue("commit_writes_box", labelNum(low) == 1200, "the box did not take 1200");
  closePage();
}


// G9fix: keypad edges. Cancel, CLR/backspace, repeated open, slide-off OK, click-through on OK.
static bool keyCentre(const char* text, int* x, int* y) {
  for (const Target& t : collectTargets(findRoot()))
    if (t.cls == "btnmatrix:key" && t.text == text) { *x = (t.r.x1 + t.r.x2) / 2; *y = (t.r.y1 + t.r.y2) / 2; return true; }
  return false;
}
static lv_obj_t* g_box[3];   // the SWEEP value labels (HIGH, LOW, INTERVAL), captured before a keypad hides that page from the finder
static long boxVal(int n) { return labelNum(g_box[n]); }
static const char* const kBoxCap[3] = {"HIGH RPM", "LOW RPM", "INTERVAL"};
static bool tapBox(int n) { return tapText(kBoxCap[n]); }
static bool keypadUp() { return findRoot().keypad; }   // the SWEEP mode control is a button matrix too

void keypad_edges() {
  fillTable();
  openPage("sweep", "SWEEP");
  for (int i = 0; i < 3; ++i) g_box[i] = cardValue(kBoxCap[i]);
  const long v0 = boxVal(1);
  const long hi0 = boxVal(0), iv0 = boxVal(2);

  // Cancel leaves the value unchanged.
  tapBox(1); wait(150);
  expectTrue("opens", keypadUp(), "keypad did not open");
  typeKeys("777");
  tapText("Cancel"); wait(150);
  expectTrue("cancel_closes", !keypadUp(), "keypad still up after Cancel");
  expectTrue("cancel_keeps_value", boxVal(1) == v0, "Cancel changed the value");
  expectTrue("cancel_no_clickthrough", !keypadUp() && boxVal(0) == hi0 && boxVal(2) == iv0,
             "something behind the keypad reacted to Cancel");
  expectNoCmd("cancel_no_cmd");

  // CLR and backspace.
  tapBox(1); wait(150);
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
    tapBox(1); wait(150);
    expectTrue("reopen_single", keypadUp() && findObj("btnmatrix", 1) == nullptr, "no keypad or more than one");
    expectText("reopen_shows_current", "1500");
    typeKeys("9");
    tapText("Cancel"); wait(150);
    expectTrue("reopen_closed", !keypadUp(), "keypad still up");
  }
  expectTrue("reopen_value_kept", boxVal(1) == 1500, "value changed by cancelled sessions");

  // Press OK, slide off, release: must not commit and must not close.
  tapBox(1); wait(150);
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

// G6: stored DSL sources listed under SAVED in the picker, loaded by name, followed by the button.
void saved_stored() {
  fakebus::World& w = fakebus::world();
  app::savedAdd(&w.saved, "alpha_saved", 360, 720, 1);
  const char* names[] = {"bravo_dsl", "charlie_dsl"};
  for (size_t i = 0; i < 2; ++i) snprintf(w.stored.name[i], sizeof w.stored.name[i], "%s", names[i]);
  app::storedAdopt(&w.stored, 2, true);   // more files exist than are listed
  ui_update_saved();
  wait(300);
  lv_obj_t* btn = patternButton();
  checkpoint("saved_home");
  openPicker();
  expectText("saved_more_marker", "1/1\nmore on device");
  expectTrue("stored_rows_listed", hasRow("alpha_saved") && hasRow("bravo_dsl") && hasRow("charlie_dsl"), "saved or stored names missing");
  checkpoint("saved_picker_open");
  tapText("charlie_dsl");
  wait(200);
  expectCmd("load_stored_sent", "LoadStored charlie_dsl");
  expectNoCmd("nothing_else");
  setPageName("");
  expectTrue("picker_closed_by_one_tap", tableObj() == nullptr, "the picker is still shown after one tap");
  expectTrue("no_text_leak", fakebus::textOutstanding() == 0, "owned text was not handed on");

  w.stored.active = 1;                     // the owner reports the load
  snapshot(btn);
  ui_update_saved();
  wait(300);
  expectText("closed_follows_stored", "charlie_dsl");
  expectPixelsChanged("closed_stored_pixels", btn);
  checkpoint("saved_active_stored");

  ui_show_error("DSL compile error");
  wait(200);
  expectText("error_line", "DSL compile error");
  checkpoint("saved_error");

  w.queue_full = true;                     // a refused submit frees the text and says so
  openPicker();
  tapText("charlie_dsl");
  wait(200);
  setPageName("");
  w.queue_full = false;
  expectNoCmd("refused_not_recorded");
  expectText("queue_full_error", "Control queue full");
  expectTrue("refused_text_freed", fakebus::textOutstanding() == 0, "text leaked after a refused submit");
  checkpoint("saved_queue_full");
}

void listsForPicker() {
  fakebus::World& w = fakebus::world();
  app::savedAdd(&w.saved, "alpha_saved", 360, 720, 1);
  const char* names[] = {"bravo_dsl", "charlie_dsl"};
  for (size_t i = 0; i < 2; ++i) snprintf(w.stored.name[i], sizeof w.stored.name[i], "%s", names[i]);
  app::storedAdopt(&w.stored, 2, false);
  ui_update_saved();
  wait(300);
}

void pickerStaleCase();
void pickerRowMinTargetCase();
void pickerKbAfterCloseCase();

// R2: one tap on a row of each kind sends the right command and closes the picker; the button
// keeps the old name until the owner publishes the new one.
void picker_select() {
  fakebus::World& w = fakebus::world();
  listsForPicker();
  const ui::Metrics& m = ui::metricsFor(app::uiClassFor((uint16_t)g_w, (uint16_t)g_h, (uint16_t)g_diag));
  size_t bi = 0;   // first built-in of the Distributor section
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (p && ui::pickBuiltinSection(p->name_key, p->channel_mask) == 1) { bi = i; break; }
  }
  const std::string bl = builtinLabel(bi);

  openPicker();
  checkpoint("picker_saved");
  tapText("alpha_saved");
  wait(200);
  setPageName("");
  expectCmd("saved_row_sends", "SelectSaved alpha_saved");
  expectTrue("saved_row_closes", tableObj() == nullptr, "the picker is still shown after one tap");
  expectTrue("button_keeps_old_name", findLabel("alpha_saved") == nullptr, "the button took the tapped name before the owner published it");

  openPicker();
  tapText("charlie_dsl");
  wait(200);
  setPageName("");
  expectCmd("stored_row_sends", "LoadStored charlie_dsl");
  expectTrue("stored_row_closes", tableObj() == nullptr, "the picker is still shown after one tap");

  openPicker();
  tapText("Dist.");
  wait(100);
  checkpoint("picker_distributor");
  expectTrue("chip_lists_builtins", hasRow(bl.c_str()), "the Distributor chip does not list its first built-in");
  tapText(bl.c_str());
  wait(200);
  setPageName("");
  char want[96];
  snprintf(want, sizeof want, "SelectBuiltin %u", (unsigned)bi);
  expectCmd("builtin_row_sends", want);
  expectTrue("builtin_row_closes", tableObj() == nullptr, "the picker is still shown after one tap");
  expectNoCmd("nothing_else");

  w.saved.active = 0;                      // the owner reports the saved pattern now playing
  ui_update_saved();
  wait(300);
  expectText("button_follows_owner", "alpha_saved");

  // Search lists matches across the sections and hides the chips.
  openPicker();
  const Rect back = rectOf(findLabel(LV_SYMBOL_LEFT " Back"));
  tapObj("textarea", 0);
  wait(200);
  typeKeys("bravo");
  wait(100);
  lv_obj_t* kb = keyboardObj();
  expectTrue("search_binds_keyboard", kb && !lv_obj_has_flag(kb, LV_OBJ_FLAG_HIDDEN) && lv_keyboard_get_textarea(kb) != nullptr,
             "the search box did not open the shared keyboard");
  tap((back.x1 + back.x2) / 2, (back.y1 + back.y2) / 2);
  wait(100);
  setPageName("");
  expectTrue("search_close", tableObj() == nullptr, "the picker is still shown");
  (void)m;

  pickerStaleCase();
  pickerRowMinTargetCase();
  pickerKbAfterCloseCase();
}

// M1: a publish while the picker is open: the next tap acts on the row it shows, not on a stale index.
void pickerStaleCase() {
  fakebus::World& w = fakebus::world();
  listsForPicker();
  openPicker();
  expectTrue("stale_before", hasRow("bravo_dsl") && hasRow("charlie_dsl"), "stored rows missing before the publish");
  app::storedBegin(&w.stored);             // the owner rescans: bravo_dsl is gone
  snprintf(w.stored.name[0], sizeof w.stored.name[0], "%s", "charlie_dsl");
  app::storedAdopt(&w.stored, 1, false);
  ui_update_saved();
  wait(300);
  expectTrue("removed_name_gone", !hasRow("bravo_dsl"), "a removed name is still in the table");
  checkpoint("picker_after_publish");
  std::string cell;
  for (const Target& t : collectTargets(findRoot()))
    if (t.cls == "table:row" && t.text == "charlie_dsl") { const char* c = lv_table_get_cell_value(t.obj, (uint32_t)t.index, 0); cell = c ? c : ""; }
  expectTrue("stale_row_found", !cell.empty(), "charlie_dsl is not in the table");
  tapText("charlie_dsl");
  wait(200);
  setPageName("");
  expectCmd("picker_stale_payload", ("LoadStored " + cell).c_str());
}

// Every row and chip is at least min_target of the running class high, and rows list_row_h.
void pickerRowMinTargetCase() {
  listsForPicker();
  const ui::Metrics& m = ui::metricsFor(app::uiClassFor((uint16_t)g_w, (uint16_t)g_h, (uint16_t)g_diag));
  int rows = 0, chips = 0, small = 0, short_rows = 0;
  const char* const chipsTap[] = {"SAVED", "Dist.", "Tooth", "Cr+Cam", "OEM"};
  openPicker();
  for (const char* c : chipsTap) {
    tapText(c);
    wait(100);
    for (const Target& t : collectTargets(findRoot())) {
      if (t.cls == "table:row") { ++rows; if (std::min(rw(t.r), rh(t.r)) < (int)m.min_target) ++small; if (rh(t.r) < (int)m.list_row_h) ++short_rows; }
      if (t.cls == "btnmatrix:key") { ++chips; if (std::min(rw(t.r), rh(t.r)) < (int)m.min_target) ++small; }
    }
  }
  checkpoint("picker_rows");
  expectTrue("picker_row_min_target", rows > 0 && chips > 0 && small == 0, "a picker row or chip is below min_target");
  expectTrue("picker_row_list_height", short_rows == 0, "a picker row is below list_row_h");
  closePage();
}

// M2: closing the picker with the search keyboard open unbinds the keyboard first.
void pickerKbAfterCloseCase() {
  listsForPicker();
  openPicker();
  const Rect back = rectOf(findLabel(LV_SYMBOL_LEFT " Back"));
  tapObj("textarea", 0);
  wait(200);
  lv_obj_t* kb = keyboardObj();
  expectTrue("kb_bound_to_search", kb && !lv_obj_has_flag(kb, LV_OBJ_FLAG_HIDDEN) && lv_keyboard_get_textarea(kb) != nullptr,
             "the search box did not bind the keyboard");
  checkpoint("picker_kb_open");
  tap((back.x1 + back.x2) / 2, (back.y1 + back.y2) / 2);   // Back, with the keyboard still up
  wait(150);
  setPageName("");
  expectTrue("picker_gone_with_kb", tableObj() == nullptr, "the picker is still shown after Back");
  expectTrue("picker_kb_after_close", kb && lv_obj_has_flag(kb, LV_OBJ_FLAG_HIDDEN) && lv_keyboard_get_textarea(kb) == nullptr,
             "the keyboard is still shown or still bound to the deleted search box");
  tap(g_w / 2, g_h - 20);                   // where a key was
  wait(100);
  if (kb) lv_obj_send_event(kb, LV_EVENT_VALUE_CHANGED, nullptr);   // one more key event
  wait(100);
  expectTrue("kb_unbound_after_key", kb && lv_keyboard_get_textarea(kb) == nullptr, "the keyboard bound itself again");
  checkpoint("home_after_kb_close");
}

// R2: RPM keypad from HOME keeps the arc; the steppers step, repeat, clamp and restore.
void home_rpm_entry() {
  fakebus::World& w = fakebus::world();
  w.state.base_rpm = 1500;
  ui_update_rpm(1500);
  wait(300);
  lv_obj_t* arc = findObj("arc", 0);
  expectTrue("arc_exists", arc != nullptr, "no RPM arc on HOME");
  const Rect a0 = rectOf(arc);
  checkpoint("home_rpm");

  tapText(LV_SYMBOL_KEYBOARD " RPM");
  wait(150);
  checkpoint("rpm_keypad_open");
  typeKeys("2500");
  tapText("OK");
  wait(150);
  expectCmd("keypad_ok_sends", "SetRpm 2500");
  expectNoCmd("keypad_ok_only");
  const Rect a1 = rectOf(findObj("arc", 0));
  expectTrue("arc_after_ok", findObj("arc", 0) == arc && a1.x1 == a0.x1 && a1.y1 == a0.y1 && a1.x2 == a0.x2 && a1.y2 == a0.y2 &&
             lv_arc_get_value(arc) == 2500, "the arc moved, shrank or lost its value after OK");
  checkpoint("home_rpm_2500");

  tapText(LV_SYMBOL_KEYBOARD " RPM");
  wait(150);
  typeKeys("3000");
  tapText("Cancel");
  wait(150);
  expectNoCmd("keypad_cancel_sends_nothing");
  const Rect a2 = rectOf(findObj("arc", 0));
  expectTrue("arc_after_cancel", a2.x1 == a0.x1 && a2.y1 == a0.y1 && a2.x2 == a0.x2 && a2.y2 == a0.y2 && lv_arc_get_value(arc) == 2500,
             "Cancel changed the arc");

  // One tap: one command, one unit.
  w.state.base_rpm = 1000;
  ui_update_rpm(1000);
  wait(300);
  tapText(LV_SYMBOL_PLUS);
  wait(100);
  expectCmd("plus_tap", "SetRpm 1001");
  tapText(LV_SYMBOL_MINUS);
  wait(100);
  expectCmd("minus_tap", "SetRpm 1000");
  expectNoCmd("taps_only");

  // Held: 400 ms to the first step, then repeats every 100 ms; ten of 1, then 10s; release stops.
  lv_obj_t* plus = targetObj(LV_SYMBOL_PLUS);
  const size_t base = fakebus::commands().size();
  hold(plus, 400 + 15 * 100 + 20);
  const size_t n = fakebus::commands().size() - base;
  const std::vector<int> want = heldSequence(1000, +1, 40, 100, 6000);
  expectTrue("hold_repeats", n >= 13 && n <= want.size(), "a hold of 400 ms + 15 repeats sent too few or too many steps");
  for (size_t i = 0; i < n && i < want.size(); ++i) expectCmd("hold_step", ("SetRpm " + std::to_string(want[i])).c_str());
  wait(500);
  expectNoCmd("release_stops");
  expectTrue("hold_tens", n >= 13 && want.size() >= n && want[n - 1] - want[n - 2] == 10, "the steps did not grow to 10 after ten repeats");
  checkpoint("home_rpm_held");

  // Clamp at the maximum: nothing above it is sent.
  w.state.base_rpm = 5985;
  ui_update_rpm(5985);
  wait(300);
  const size_t base2 = fakebus::commands().size();
  hold(targetObj(LV_SYMBOL_PLUS), 3000);
  int top = 0, bad = 0;
  for (size_t i = base2; i < fakebus::commands().size(); ++i) { const int v = cmdRpm(fakebus::commands()[i]); if (v > top) top = v; if (v > 6000 || v < 0) ++bad; }
  expectTrue("clamps_at_max", top == 6000 && bad == 0 && lv_arc_get_value(arc) == 6000, "the stepper did not stop at the maximum");
  expectText("clamp_label", "6000");
  const std::vector<int> wantMax = heldSequence(5985, +1, 60, 100, 6000);
  expectTrue("clamp_steps", fakebus::commands().size() - base2 == wantMax.size(), "the clamped hold sent a different number of steps than the model");
  for (size_t i = 0; i < wantMax.size(); ++i) expectCmd("clamp_step", ("SetRpm " + std::to_string(wantMax[i])).c_str());
  expectNoCmd("clamp_done");

  // F-M3: a refused step puts the arc and label back to the owner's RPM, without an error box.
  w.state.base_rpm = 2000;
  ui_update_rpm(2000);
  wait(300);
  w.state.base_rpm = 2200;               // the owner holds 2200; the screen shows 2000
  w.queue_full = true;
  tapText(LV_SYMBOL_PLUS);
  wait(100);
  w.queue_full = false;
  expectNoCmd("refused_step_not_recorded");
  expectTrue("stepper_refused_owner_rpm", lv_arc_get_value(arc) == 2200 && findLabel("2200") != nullptr,
             "the arc or the RPM label did not return to the owner's RPM");
  expectTrue("stepper_refused_no_error", findLabel("Control queue full") == nullptr, "a refused step showed an error box");
  checkpoint("home_rpm_refused");
}

// F4: a refused stored load leaves the button on the owner's pattern and can be retried.
void stored_refused() {
  fakebus::World& w = fakebus::world();
  listsForPicker();
  w.stored.active = 0;                     // bravo_dsl is playing
  ui_update_saved();
  wait(300);
  expectText("refused_start_name", "bravo_dsl");

  openPicker();
  expectTrue("open_highlights_active", rowMarked("bravo_dsl") && !rowMarked("charlie_dsl"), "the picker did not highlight the playing row");
  tapText("charlie_dsl");
  wait(200);
  setPageName("");
  expectCmd("refused_load_sent", "LoadStored charlie_dsl");
  ui_show_error("DSL compile error");       // the owner refuses: error published, active entry unchanged
  wait(200);
  expectText("refused_button_unchanged", "bravo_dsl");
  expectTrue("refused_not_selected", findLabel("charlie_dsl") == nullptr, "the button shows the refused name");
  expectText("refused_error_shown", "DSL compile error");
  checkpoint("home_after_refused");

  openPicker();
  expectTrue("reopen_highlights_active", rowMarked("bravo_dsl") && !rowMarked("charlie_dsl"), "the reopened picker did not highlight the active row");
  checkpoint("picker_after_refused");
  tapText("charlie_dsl");
  wait(200);
  setPageName("");
  expectCmd("refused_retry_sent", "LoadStored charlie_dsl");
  expectNoCmd("retry_only");
}
}  // namespace

const std::vector<Scenario>& scenarios() {
  static const std::vector<Scenario> v = {
    {"audit_all_screens", audit_all_screens}, {"sweep_roundtrip", sweep_roundtrip},
    {"wave_smoke", wave_smoke}, {"home_closed_text", home_closed_text},
    {"keypad_readout", keypad_readout}, {"keypad_edges", keypad_edges}, {"saved_stored", saved_stored},
    {"picker_select", picker_select}, {"home_rpm_entry", home_rpm_entry}, {"stored_refused", stored_refused}};
  return v;
}
}  // namespace sim

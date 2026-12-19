// harness.cpp - scenario API: virtual time, scripted pointer, lookups by shown text, assertions
// with ids, checkpoints (PNG + widget-tree JSON + audit), and the per-scenario result file.
#include "harness.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <set>

#include "board.h"
#include "fake_bus.h"
#include "host_sim.h"
#include "png_out.h"
#include "ui_lvgl.h"
#include "src/lvgl_private.h"

namespace sim {
extern std::string g_page_name;

namespace {
struct Assertion { std::string id; bool ok; std::string msg; };
std::string g_scenario, g_dir;
std::vector<Assertion> g_asserts;
std::set<std::string> g_findings, g_screens, g_seen, g_pressed;
std::vector<std::string> g_consumed_cmds;
size_t g_cmd_pos = 0;
int g_cp_n = 0;
// Wall-clock limit of one scenario (plan 19 §4.6): a scenario that runs longer is a FAIL line with
// the id `timeout` and ends there, so one stuck scenario cannot hold the loop.
constexpr double kScenarioLimitS = 90.0;
double g_t0 = 0;
double nowS() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9; }
int g_pool_pct = 0;
Rect g_snap_rect{0, 0, -1, -1};
std::vector<uint16_t> g_snap;

void record(const char* id, bool ok, const std::string& msg) {
  g_asserts.push_back({id, ok, ok ? "" : msg});
}

void lockFn() {}
void unlockFn() {}

void markSeen(const Root& r, const std::vector<Target>& t) {
  g_screens.insert(r.screen);
  for (const Target& x : t) g_seen.insert(x.key);
}

std::vector<uint16_t> grab(const Rect& r) {
  std::vector<uint16_t> v;
  const uint16_t* fb = hostsim::framebuffer();
  for (int y = r.y1; y <= r.y2; ++y)
    for (int x = r.x1; x <= r.x2; ++x)
      v.push_back((x >= 0 && y >= 0 && x < g_w && y < g_h) ? fb[(size_t)y * g_w + x] : 0);
  return v;
}
}  // namespace

bool boot(int w, int h, int diag_mm) {
  g_w = w; g_h = h; g_diag = diag_mm;
  fakebus::reset();
  hostsim::configure((uint16_t)w, (uint16_t)h, (uint16_t)diag_mm);
  ui::Deps d{lockFn, unlockFn};
  if (!ui_init(d)) return false;
  wait(200);
  return true;
}

void beginScenario(const char* name, const char* out_dir) {
  g_scenario = name; g_dir = out_dir;
  g_t0 = nowS();
  mkdir(out_dir, 0755);
}

void setPageName(const char* id) { g_page_name = id ? id : ""; }

void wait(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 5) {
    hostsim::advance(5);
    ui_task_handler();
  }
  if (g_t0 > 0 && nowS() - g_t0 > kScenarioLimitS) {
    record("timeout", false, "the scenario ran longer than its wall-clock limit");
    endScenario();
    _exit(0);
  }
}

uint64_t flushedPerTickMax(uint32_t ticks, void (*before)(uint32_t tick)) {
  uint64_t worst = 0;
  for (uint32_t i = 0; i < ticks; ++i) {
    if (before) before(i);
    hostsim::resetFlushed();
    wait(50);
    if (hostsim::flushedPixels() > worst) worst = hostsim::flushedPixels();
  }
  return worst;
}

static void press(int x, int y, bool p) { hostsim::pointer(x, y, p); }

void tap(int x, int y) {
  const Root r = findRoot();
  const std::vector<Target> ts = collectTargets(r);
  markSeen(r, ts);
  for (const Target& t : ts)
    if (x >= t.r.x1 && x <= t.r.x2 && y >= t.r.y1 && y <= t.r.y2) g_pressed.insert(t.key);
  press(x, y, true);  wait(60);
  press(x, y, false); wait(60);
}

bool tapText(const char* text) {
  const Root r = findRoot();
  const std::vector<Target> ts = collectTargets(r);
  for (const Target& t : ts) {
    const std::string suf = std::string(" ") + text;
    if (t.text == text || (t.text.size() > suf.size() && t.text.compare(t.text.size() - suf.size(), suf.size(), suf) == 0)) { tap((t.r.x1 + t.r.x2) / 2, (t.r.y1 + t.r.y2) / 2); return true; }
  }
  lv_obj_t* l = findLabel(text);
  if (l) { const Rect q = rectOf(l); tap((q.x1 + q.x2) / 2, (q.y1 + q.y2) / 2); return true; }
  record((std::string("tapText:") + text).c_str(), false, "no shown label, button or key with that text");
  return false;
}

bool tapObj(const char* cls, int n) {
  lv_obj_t* o = findObj(cls, n);
  if (!o) { record((std::string("tapObj:") + cls).c_str(), false, "no such object"); return false; }
  const Rect q = rectOf(o);
  tap((q.x1 + q.x2) / 2, (q.y1 + q.y2) / 2);
  return true;
}

void drag(int x1, int y1, int x2, int y2, uint32_t ms) {
  const uint32_t steps = ms / 20 ? ms / 20 : 1;
  press(x1, y1, true); wait(40);
  for (uint32_t i = 1; i <= steps; ++i) {
    press(x1 + (int)((int64_t)(x2 - x1) * i / steps), y1 + (int)((int64_t)(y2 - y1) * i / steps), true);
    wait(20);
  }
  press(x2, y2, false); wait(60);
}

void hold(int x, int y, uint32_t ms) {
  press(x, y, true); wait(ms);
  press(x, y, false); wait(60);
}
void hold(lv_obj_t* o, uint32_t ms) {
  const Rect q = rectOf(o);
  hold((q.x1 + q.x2) / 2, (q.y1 + q.y2) / 2, ms);
}

void typeKeys(const char* digits) {
  for (const char* p = digits; *p; ++p) {
    char k[2] = {*p, 0};
    tapText(k);
  }
}

lv_obj_t* findObj(const char* cls, int n) {
  const Root r = findRoot();
  int i = 0;
  for (lv_obj_t* o : shownObjects(r)) {
    if (!strcmp(clsName(o), cls) && i++ == n) return o;
  }
  return nullptr;
}

lv_obj_t* findLabel(const char* text) {
  const Root r = findRoot();
  for (lv_obj_t* o : shownObjects(r)) {
    if (!strcmp(clsName(o), "label") && !strcmp(lv_label_get_text(o), text)) return o;
  }
  return nullptr;
}

void checkpoint(const char* name) {
  wait(60);
  lv_refr_now(nullptr);
  const Root r = findRoot();
  const std::vector<Target> ts = collectTargets(r);
  markSeen(r, ts);
  std::vector<std::string> f = audit(r, ts);
  lv_mem_monitor_t mon;
  lv_mem_monitor(&mon);
  const int pct = (int)((uint64_t)mon.max_used * 100 / mon.total_size);
  if (pct > g_pool_pct) g_pool_pct = pct;
  if (pct > 75) {
    char b[96]; snprintf(b, sizeof b, "pool_peak %s|pool|-|%dx0", r.screen.c_str(), pct);
    f.push_back(b);
  }
  for (const std::string& s : f) g_findings.insert(s);
  char base[512];
  snprintf(base, sizeof base, "%s/%02d_%s", g_dir.c_str(), ++g_cp_n, name);
  std::string png = std::string(base) + ".png", js = std::string(base) + ".json";
  if (!writePng(png.c_str(), hostsim::framebuffer(), g_w, g_h)) record("checkpoint_png", false, png);
  if (FILE* fp = fopen(js.c_str(), "w")) { auditTreeJson(r, f, fp, name); fclose(fp); }
  else record("checkpoint_json", false, js);
}

void expectCmd(const char* id, const char* line) {
  auto& c = fakebus::commands();
  if (g_cmd_pos >= c.size()) { record(id, false, std::string("expected '") + line + "', no command"); return; }
  const std::string got = c[g_cmd_pos++];
  record(id, got == line, "expected '" + std::string(line) + "', got '" + got + "'");
}
void expectNoCmd(const char* id) {
  auto& c = fakebus::commands();
  record(id, g_cmd_pos >= c.size(), g_cmd_pos < c.size() ? "unexpected command '" + c[g_cmd_pos] + "'" : "");
  g_cmd_pos = c.size();
}
void expectText(const char* id, const char* text) {
  record(id, findLabel(text) != nullptr, std::string("no shown label '") + text + "'");
}
void expectShown(const char* id, lv_obj_t* dd, const char* text) {
  if (!dd) { record(id, false, "no dropdown"); return; }
  const char* fixed = lv_dropdown_get_text(dd);
  char sel[96] = "";
  if (!fixed) lv_dropdown_get_selected_str(dd, sel, sizeof sel);
  const char* shown = fixed ? fixed : sel;
  record(id, !strcmp(shown, text), std::string("dropdown shows '") + shown + "', expected '" + text + "'");
}

static bool drawsSomething(lv_obj_t* o) {
  const bool plain = !strcmp(clsName(o), "obj");
  if (!plain) return true;
  return lv_obj_get_style_bg_opa(o, LV_PART_MAIN) > 0 || lv_obj_get_style_border_width(o, LV_PART_MAIN) > 0 ||
         lv_obj_get_style_outline_width(o, LV_PART_MAIN) > 0;
}

// No object drawn after `obj` (later siblings of it and of its ancestors, with their subtrees,
// then the layers above) that draws something intersects it.
void expectUnoccluded(const char* id, lv_obj_t* obj) {
  if (!obj) { record(id, false, "no object"); return; }
  const Rect me = rectOf(obj);
  std::string bad;
  auto visit = [&](auto&& self, lv_obj_t* o) -> void {
    if (!bad.empty() || lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    const Rect r = rectOf(o);
    if (rw(r) > 0 && rh(r) > 0 && drawsSomething(o) && r.x1 <= me.x2 && me.x1 <= r.x2 && r.y1 <= me.y2 && me.y1 <= r.y2)
      bad = std::string(clsName(o)) + " " + std::to_string(rw(r)) + "x" + std::to_string(rh(r)) +
            " at " + std::to_string(r.x1) + "," + std::to_string(r.y1);
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) self(self, lv_obj_get_child(o, i));
  };
  for (lv_obj_t* cur = obj; cur && bad.empty(); cur = lv_obj_get_parent(cur)) {
    lv_obj_t* par = lv_obj_get_parent(cur);
    if (!par) break;
    const int32_t idx = lv_obj_get_index(cur);
    for (uint32_t i = (uint32_t)idx + 1; i < lv_obj_get_child_count(par); ++i) visit(visit, lv_obj_get_child(par, (int32_t)i));
  }
  record(id, bad.empty(), "drawn after the object and intersecting it: " + bad);
}

void snapshot(lv_obj_t* obj) {
  g_snap_rect = rectOf(obj);
  g_snap = grab(g_snap_rect);
}
void expectPixelsChanged(const char* id, lv_obj_t* obj) {
  lv_refr_now(nullptr);
  const Rect r = rectOf(obj);
  const bool same_box = r.x1 == g_snap_rect.x1 && r.y1 == g_snap_rect.y1 && r.x2 == g_snap_rect.x2 && r.y2 == g_snap_rect.y2;
  record(id, same_box && grab(r) != g_snap, same_box ? "framebuffer pixels inside the object did not change" : "object moved since snapshot");
}
void expectFlushedWithin(const char* id, lv_obj_t* obj) {
  const Rect r = rectOf(obj);
  std::string bad;
  for (const hostsim::Area& a : hostsim::flushedAreas())
    if (a.x1 < r.x1 || a.y1 < r.y1 || a.x2 > r.x2 || a.y2 > r.y2) {
      bad = "area " + std::to_string(a.x1) + "," + std::to_string(a.y1) + ".." + std::to_string(a.x2) + "," + std::to_string(a.y2);
      break;
    }
  record(id, bad.empty(), "flushed outside the object: " + bad);
}
void expectTrue(const char* id, bool cond, const char* msg) { record(id, cond, msg); }

void endScenario() {
  record("text_alloc_balance", fakebus::textOutstanding() == 0,
         "text allocations " + std::to_string(fakebus::textAllocs()) + " frees " + std::to_string(fakebus::textFrees()));
  std::string p = g_dir + "/result.txt";
  FILE* f = fopen(p.c_str(), "w");
  if (!f) return;
  for (const Assertion& a : g_asserts) fprintf(f, "A\t%s\t%s\t%s\n", a.id.c_str(), a.ok ? "PASS" : "FAIL", a.msg.c_str());
  for (const std::string& s : g_findings) fprintf(f, "F\t%s\n", s.c_str());
  for (const std::string& s : g_screens) fprintf(f, "S\t%s\n", s.c_str());
  for (const std::string& s : g_seen) fprintf(f, "T\t%s\n", s.c_str());
  for (const std::string& s : g_pressed) fprintf(f, "P\t%s\n", s.c_str());
  fprintf(f, "POOL\t%d\n", g_pool_pct);
  fprintf(f, "DONE\n");
  fclose(f);
}
}  // namespace sim

namespace sim {
void openPage(const char* id, const char* row_title) {
  tapText("ADVANCED");
  wait(100);
  tapText(row_title);
  wait(150);
  setPageName(id);
}
void closePage() {
  tapText("Back");
  wait(100);
  setPageName("");
}
}  // namespace sim

// harness.h - scenario API and audit of the Loop A simulator (plan 17 §5.10). Not UI code: the
// UI sources are compiled unchanged; everything here finds objects by what they show.
#pragma once
#include <lvgl.h>

#include <string>
#include <vector>

namespace sim {
struct Rect { int x1, y1, x2, y2; };   // inclusive
inline int rw(const Rect& r) { return r.x2 - r.x1 + 1; }
inline int rh(const Rect& r) { return r.y2 - r.y1 + 1; }

// One touch target: an interactive object, one key of a matrix, one row of a table, or one
// option row of an open dropdown list.
struct Target {
  lv_obj_t*   obj;
  Rect        r;
  std::string cls;     // "btn", "btnmatrix:key", "table:row", "dropdown", "dropdown:row", ...
  std::string text;    // "-" when none
  std::string key;     // identity for coverage: screen|cls|text|WxH|x,y
  int         index;   // key / row index, else -1
};

struct Root {
  std::vector<lv_obj_t*> objs;   // subtree roots (an open dropdown list is added to its holder's)
  std::string screen;            // keypad, picker, <page id>, <tab id>
  bool keypad = false;
};

// ---- Run setup (child process) ----
bool boot(int w, int h, int diag_mm);           // fake bus reset, ui_init, settle
void beginScenario(const char* name, const char* out_dir);
void endScenario();                              // final assertions, writes result.txt
void setPageName(const char* id);                // the page the scenario opened (audit screen name)

// ---- Scenario API (plan 17 §5.10) ----
void wait(uint32_t ms);                          // 5 ms steps, ui_task_handler() each
// Waits `ticks` x 50 ms and returns the most pixels flushed in one 50 ms step; `before(i)` runs ahead of tick i.
uint64_t flushedPerTickMax(uint32_t ticks, void (*before)(uint32_t tick));
void tap(int x, int y);
bool tapText(const char* text);                  // centre of the shown label, button or key
bool tapObj(const char* cls, int n);
void drag(int x1, int y1, int x2, int y2, uint32_t ms);
void hold(int x, int y, uint32_t ms);
void hold(lv_obj_t* obj, uint32_t ms);
void typeKeys(const char* digits);
void checkpoint(const char* name);
lv_obj_t* findObj(const char* cls, int n);       // n-th shown object of that class in the root
lv_obj_t* findLabel(const char* text);           // shown label with exactly that text
Rect rectOf(lv_obj_t* o);
const char* clsName(lv_obj_t* o);   // LVGL class name: label, btn, btnmatrix, dropdown, ...

void expectCmd(const char* id, const char* line);   // oldest unconsumed command; consumes it
void expectNoCmd(const char* id);
void expectText(const char* id, const char* text);  // a shown label has exactly this text
void expectShown(const char* id, lv_obj_t* dropdown, const char* text);
void expectUnoccluded(const char* id, lv_obj_t* obj);
void snapshot(lv_obj_t* obj);
void expectPixelsChanged(const char* id, lv_obj_t* obj);
void expectFlushedWithin(const char* id, lv_obj_t* obj);
void expectTrue(const char* id, bool cond, const char* msg);

// ---- Audit ----
Root findRoot();
std::vector<lv_obj_t*> shownObjects(const Root& r);
std::vector<Target> collectTargets(const Root& r);
std::vector<std::string> audit(const Root& r, const std::vector<Target>& t);
std::string textOf(lv_obj_t* o);
void auditTreeJson(const Root& r, const std::vector<std::string>& findings, FILE* f,
                   const char* checkpoint);

extern int g_w, g_h, g_diag;
}  // namespace sim

namespace sim {
// Convenience used by scenarios: HOME -> ADVANCED -> the page's row; sets the audit page name.
void openPage(const char* id, const char* row_title);
void closePage();   // taps Back and clears the page name
}

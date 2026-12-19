// audit.cpp - the audit of plan 17 §5.10: one root per checkpoint, "shown" by flags, targets,
// the rules offscreen / covered / overlap / text_clipped / target_min / gap / pool_peak.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <set>

#include "src/lvgl_private.h"
#include "Metrics.h"
#include "Registry.h"
#include "app_core/UiPolicy.h"
#include "harness.h"
#include "ui_lvgl.h"

namespace sim {
int g_w = 480, g_h = 272, g_diag = 109;
std::string g_page_name;

const char* clsName(lv_obj_t* o) {
  const lv_obj_class_t* c = lv_obj_get_class(o);
  return c && c->name ? c->name : "obj";
}
static Rect coordsOf(lv_obj_t* o) {
  lv_area_t a; lv_obj_get_coords(o, &a);
  return Rect{a.x1, a.y1, a.x2, a.y2};
}
Rect rectOf(lv_obj_t* o) { return coordsOf(o); }

static std::string clean(const char* s) {
  std::string t = s ? s : "";
  for (auto& c : t) if (c == '|' ) c = '/'; else if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  if (t.size() > 40) t.resize(40);
  return t.empty() ? "-" : t;
}

static bool isHidden(lv_obj_t* o) { return lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); }

static lv_obj_t* findTabview() {
  lv_obj_t* scr = lv_screen_active();
  for (uint32_t i = 0; i < lv_obj_get_child_count(scr); ++i) {
    lv_obj_t* c = lv_obj_get_child(scr, i);
    if (!strcmp(clsName(c), "tabview")) return c;
  }
  return nullptr;
}

static void walk(lv_obj_t* o, std::vector<lv_obj_t*>& out) {
  if (isHidden(o)) return;
  out.push_back(o);
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) walk(lv_obj_get_child(o, i), out);
}

std::vector<lv_obj_t*> shownObjects(const Root& r) {
  std::vector<lv_obj_t*> v;
  for (lv_obj_t* o : r.objs) walk(o, v);
  return v;
}

Root findRoot() {
  Root r;
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t* top = lv_layer_top();
  for (int i = (int)lv_obj_get_child_count(top) - 1; i >= 0; --i) {
    lv_obj_t* c = lv_obj_get_child(top, i);
    if (isHidden(c)) continue;
    r.objs.push_back(c);
    // The shared text keyboard also lives on the top layer; only the numeric modal is `keypad`.
    if (!strcmp(clsName(c), "keyboard")) r.screen = "keyboard";
    else { r.screen = "keypad"; r.keypad = true; }
    break;
  }
  lv_obj_t* scr = lv_screen_active();
  if (r.objs.empty()) {
    for (int i = (int)lv_obj_get_child_count(scr) - 1; i >= 0; --i) {
      lv_obj_t* c = lv_obj_get_child(scr, i);
      if (isHidden(c)) continue;
      const char* cn = clsName(c);
      if (!strcmp(cn, "tabview") || !strcmp(cn, "dropdown-list")) continue;
      const Rect a = coordsOf(c);
      if (a.x1 <= 0 && a.y1 <= 0 && a.x2 >= g_w - 1 && a.y2 >= g_h - 1) {
        r.objs.push_back(c);
        r.screen = g_page_name.empty() ? "page" : g_page_name;
        break;
      }
    }
  }
  if (r.objs.empty()) {
    lv_obj_t* tv = findTabview();
    if (tv) {
      const uint32_t idx = lv_tabview_get_tab_active(tv);
      lv_obj_t* content = lv_tabview_get_content(tv);
      r.objs.push_back(lv_obj_get_child(content, (int32_t)idx));
      r.objs.push_back(lv_tabview_get_tab_bar(tv));
      const ui::ScreenDesc* d = ui::offeredAt(ui::ScreenKind::Tab, idx);
      r.screen = d ? d->id : "tab";
    }
  }
  // An open dropdown list belongs to the root that holds its dropdown (it keeps that root's
  // screen name). It is a popup: while it is open it is the surface the user can touch, so it
  // is the audited subtree; the controls it overlaps are not audited at that checkpoint.
  std::vector<lv_obj_t*> sh = shownObjects(r);
  for (lv_obj_t* o : sh) {
    if (!strcmp(clsName(o), "dropdown") && lv_dropdown_is_open(o)) {
      lv_obj_t* l = lv_dropdown_get_list(o);
      if (l && !isHidden(l)) { r.objs.clear(); r.objs.push_back(l); break; }
    }
  }
  return r;
}

std::string textOf(lv_obj_t* o) {
  if (!strcmp(clsName(o), "label")) return lv_label_get_text(o);
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) {
    lv_obj_t* c = lv_obj_get_child(o, i);
    if (!strcmp(clsName(c), "label")) return lv_label_get_text(c);
  }
  return "";
}

static bool isAncestor(lv_obj_t* a, lv_obj_t* d) {   // a is an ancestor of d, or a == d
  for (lv_obj_t* p = d; p; p = lv_obj_get_parent(p)) if (p == a) return true;
  return false;
}

static const char* kValueCls[] = {"btn", "btnmatrix", "dropdown", "arc", "slider", "textarea",
                                  "spinbox", "table", "roller", "switch", "checkbox", "keyboard"};
static bool valueWidget(const char* c) {
  for (const char* k : kValueCls) if (!strcmp(c, k)) return true;
  return false;
}

std::vector<Target> collectTargets(const Root& root) {
  std::vector<Target> out;
  auto add = [&](lv_obj_t* o, Rect r, const std::string& cls, const std::string& text, int idx) {
    Target t; t.obj = o; t.r = r; t.cls = cls; t.text = text; t.index = idx;
    char b[160];
    snprintf(b, sizeof b, "%s|%s|%s|%dx%d|%d,%d", root.screen.c_str(), cls.c_str(), text.c_str(),
             rw(r), rh(r), r.x1, r.y1);
    t.key = b;
    out.push_back(t);
  };
  for (lv_obj_t* o : shownObjects(root)) {
    const char* cn = clsName(o);
    if (!lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE)) continue;
    const Rect r = coordsOf(o);
    if (rw(r) <= 0 || rh(r) <= 0) continue;
    if (!strcmp(cn, "btnmatrix") || !strcmp(cn, "keyboard")) {
      lv_buttonmatrix_t* bm = (lv_buttonmatrix_t*)o;
      for (uint32_t i = 0; i < bm->btn_cnt; ++i) {
        if (lv_buttonmatrix_has_button_ctrl(o, i, LV_BUTTONMATRIX_CTRL_HIDDEN)) continue;
        const lv_area_t& a = bm->button_areas[i];
        Rect k{r.x1 + a.x1, r.y1 + a.y1, r.x1 + a.x2, r.y1 + a.y2};
        add(o, k, "btnmatrix:key", clean(lv_buttonmatrix_get_button_text(o, i)), (int)i);
      }
    } else if (!strcmp(cn, "table")) {
      lv_table_t* t = (lv_table_t*)o;
      int y = r.y1;
      for (uint32_t i = 0; i < t->row_cnt; ++i) {
        const int h = t->row_h[i];
        std::string tx = lv_table_get_cell_value(o, i, 0) ? lv_table_get_cell_value(o, i, 0) : "";
        add(o, Rect{r.x1, y, r.x2, y + h - 1}, "table:row", clean(tx.c_str()), (int)i);
        y += h;
      }
    } else if (!strcmp(cn, "dropdown-list")) {
      lv_obj_t* lbl = lv_obj_get_child(o, 0);
      if (!lbl || strcmp(clsName(lbl), "label")) continue;
      const lv_font_t* f = lv_obj_get_style_text_font(lbl, LV_PART_MAIN);
      const int pitch = (int)lv_font_get_line_height(f) + (int)lv_obj_get_style_text_line_space(lbl, LV_PART_MAIN);
      const char* txt = lv_label_get_text(lbl);
      std::string all = txt ? txt : "";
      Rect lr = coordsOf(lbl);
      int idx = 0, y = lr.y1;
      size_t p = 0;
      while (p <= all.size()) {
        size_t q = all.find('\n', p);
        std::string row = all.substr(p, q == std::string::npos ? std::string::npos : q - p);
        // Only rows that lie wholly inside the list box are targets; a row scrolled partly out
        // is reached by scrolling the list.
        if (y >= r.y1 && y + pitch - 1 <= r.y2)
          add(o, Rect{r.x1, y, r.x2, y + pitch - 1}, "dropdown:row", clean(row.c_str()), idx);
        y += pitch; ++idx;
        if (q == std::string::npos) break;
        p = q + 1;
      }
    } else if (lv_obj_get_event_count(o) > 0 || valueWidget(cn)) {
      const bool value = !strcmp(cn, "textarea") || !strcmp(cn, "spinbox") || !strcmp(cn, "dropdown") ||
                         !strcmp(cn, "arc") || !strcmp(cn, "slider");
      add(o, r, cn, value ? "-" : clean(textOf(o).c_str()), -1);
    }
  }
  return out;
}

static bool inter(const Rect& a, const Rect& b) {
  return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2;
}

static bool scrollableAncestor(lv_obj_t* o) {
  for (lv_obj_t* p = lv_obj_get_parent(o); p; p = lv_obj_get_parent(p)) {
    if (!lv_obj_has_flag(p, LV_OBJ_FLAG_SCROLLABLE)) continue;
    if (lv_obj_get_scroll_dir(p) == LV_DIR_NONE) continue;
    if (lv_obj_get_scroll_bottom(p) > 0 || lv_obj_get_scroll_top(p) > 0 ||
        lv_obj_get_scroll_left(p) > 0 || lv_obj_get_scroll_right(p) > 0) return true;
  }
  return false;
}

static lv_obj_t* hitAt(int x, int y) {
  lv_point_t p{x, y};
  lv_display_t* d = lv_display_get_default();
  lv_obj_t* h = lv_indev_search_obj(lv_display_get_layer_sys(d), &p);
  if (!h) h = lv_indev_search_obj(lv_display_get_layer_top(d), &p);
  if (!h) h = lv_indev_search_obj(lv_display_get_screen_active(d), &p);
  if (!h) h = lv_indev_search_obj(lv_display_get_layer_bottom(d), &p);
  return h;
}

std::vector<std::string> audit(const Root& root, const std::vector<Target>& targets) {
  std::vector<std::string> out;
  const ui::Metrics& m = ui::metricsFor(app::uiClassFor((uint16_t)g_w, (uint16_t)g_h, (uint16_t)g_diag));
  auto line = [&](const char* rule, const std::string& cls, const std::string& text, int w, int h) {
    char b[256];
    snprintf(b, sizeof b, "%s %s|%s|%s|%dx%d", rule, root.screen.c_str(), cls.c_str(), text.c_str(), w, h);
    out.push_back(b);
  };
  // offscreen: every shown object, judged from its coordinates
  for (lv_obj_t* o : shownObjects(root)) {
    const Rect r = coordsOf(o);
    if (rw(r) <= 0 || rh(r) <= 0) continue;
    if (scrollableAncestor(o)) continue;
    if (r.x1 < 0 || r.y1 < 0 || r.x2 > g_w - 1 || r.y2 > g_h - 1) {
      const char* cn = clsName(o);
      line("offscreen", cn, !strcmp(cn, "label") ? clean(lv_label_get_text(o)) : "-", rw(r), rh(r));
    }
  }
  // covered / overlap
  std::vector<bool> clear(targets.size(), false);
  for (size_t i = 0; i < targets.size(); ++i) {
    const Target& t = targets[i];
    if (t.cls == "dropdown-list") continue;
    lv_obj_t* h = hitAt((t.r.x1 + t.r.x2) / 2, (t.r.y1 + t.r.y2) / 2);
    const bool ok = h && (h == t.obj || isAncestor(t.obj, h) || isAncestor(h, t.obj));
    if (ok) clear[i] = true;
    else line("covered", t.cls, t.text, rw(t.r), rh(t.r));
  }
  for (size_t i = 0; i < targets.size(); ++i) {
    for (size_t j = i + 1; j < targets.size(); ++j) {
      const Target &a = targets[i], &b = targets[j];
      if (!clear[i] || !clear[j]) continue;
      if (a.obj == b.obj || isAncestor(a.obj, b.obj) || isAncestor(b.obj, a.obj)) continue;
      if (inter(a.r, b.r)) line("overlap", a.cls + "&" + b.cls, a.text + "&" + b.text, rw(a.r), rh(a.r));
    }
  }
  // text_clipped
  for (lv_obj_t* o : shownObjects(root)) {
    if (strcmp(clsName(o), "label")) continue;
    const lv_label_long_mode_t lm = lv_label_get_long_mode(o);
    if (lm == LV_LABEL_LONG_DOT || lm == LV_LABEL_LONG_SCROLL || lm == LV_LABEL_LONG_SCROLL_CIRCULAR) continue;
    const char* tx = lv_label_get_text(o);
    if (!tx || !tx[0]) continue;
    const lv_font_t* f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    lv_point_t sz;
    const int cw = lv_obj_get_content_width(o), ch = lv_obj_get_content_height(o);
    if (cw <= 0 || ch <= 0) continue;
    lv_text_get_size(&sz, tx, f, lv_obj_get_style_text_letter_space(o, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(o, LV_PART_MAIN),
                     lm == LV_LABEL_LONG_WRAP ? cw : LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (sz.x > cw || sz.y > ch) {
      const Rect r = coordsOf(o);
      line("text_clipped", "label", clean(tx), rw(r), rh(r));
    }
  }
  // target_min / gap
  for (const Target& t : targets) {
    if (std::min(rw(t.r), rh(t.r)) < (int)m.min_target) line("target_min", t.cls, t.text, rw(t.r), rh(t.r));
  }
  for (size_t i = 0; i < targets.size(); ++i) {
    for (size_t j = i + 1; j < targets.size(); ++j) {
      const Target &a = targets[i], &b = targets[j];
      if (isAncestor(a.obj, b.obj) || isAncestor(b.obj, a.obj)) continue;
      if (a.obj == b.obj && a.cls != "btnmatrix:key") continue;   // rows of one list / table
      if (a.obj == b.obj) continue;                                  // keys: gap is the matrix's own
      const int dx = std::max({a.r.x1 - b.r.x2 - 1, b.r.x1 - a.r.x2 - 1, 0});
      const int dy = std::max({a.r.y1 - b.r.y2 - 1, b.r.y1 - a.r.y2 - 1, 0});
      if (dx == 0 && dy == 0) continue;   // overlap rule
      const int d = std::max(dx, dy);
      // only neighbours: the projections on the other axis must overlap
      const bool xproj = !(a.r.x1 > b.r.x2 || b.r.x1 > a.r.x2);
      const bool yproj = !(a.r.y1 > b.r.y2 || b.r.y1 > a.r.y2);
      if (!(xproj || yproj)) continue;
      if (d < (int)m.gap) line("gap", a.cls + "&" + b.cls, a.text + "&" + b.text, d, 0);
    }
  }
  return out;
}

static void jsonStr(FILE* f, const std::string& s) {
  fputc('"', f);
  for (char c : s) {
    if (c == '"' || c == '\\') { fputc('\\', f); fputc(c, f); }
    else if ((unsigned char)c < 32) fputc(' ', f);
    else fputc(c, f);
  }
  fputc('"', f);
}

static void treeJson(lv_obj_t* o, FILE* f, int depth) {
  const Rect r = coordsOf(o);
  fprintf(f, "%*s{\"class\":", depth * 1, "");
  jsonStr(f, clsName(o));
  fprintf(f, ",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"hidden\":%s,\"clickable\":%s", r.x1, r.y1, rw(r), rh(r),
          isHidden(o) ? "true" : "false", lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) ? "true" : "false");
  if (!strcmp(clsName(o), "label")) { fprintf(f, ",\"text\":"); jsonStr(f, lv_label_get_text(o)); }
  fprintf(f, ",\"children\":[");
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) {
    if (i) fputc(',', f);
    fputc('\n', f);
    treeJson(lv_obj_get_child(o, i), f, depth + 1);
  }
  fprintf(f, "]}");
}

void auditTreeJson(const Root& r, const std::vector<std::string>& findings, FILE* f, const char* cp) {
  fprintf(f, "{\"checkpoint\":"); jsonStr(f, cp);
  fprintf(f, ",\"size\":\"%dx%d\",\"screen\":", g_w, g_h); jsonStr(f, r.screen);
  fprintf(f, ",\"findings\":[");
  for (size_t i = 0; i < findings.size(); ++i) { if (i) fputc(',', f); jsonStr(f, findings[i]); }
  fprintf(f, "],\n\"tree\":");
  treeJson(lv_screen_active(), f, 0);
  fprintf(f, ",\n\"layer_top\":");
  treeJson(lv_layer_top(), f, 0);
  fprintf(f, "}\n");
}
}  // namespace sim

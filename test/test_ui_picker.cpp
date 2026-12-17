// test_ui_picker.cpp - lib/ui_model/PickerModel.cpp (cycle 17, plan 17 §5.8, I9, T6, P7.4).
// The differential half compiles the cycle-16 HOME picker text (test/reference/frozen17/home_picker.inc,
// cut from fc6ca9f by the command of acceptance.sh M.3) against a stub for its one LVGL call and the
// statics it reads, and compares its dropdown text and row map with pickBuild + pickOptions.
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "PatternLibrary.h"
#include "PickerModel.h"
#include "app_core/Saved.h"
#include "sig_test_util.h"

// ---- the frozen text and its world ----
struct lv_obj_t { int unused; };
namespace frozen {
static lv_obj_t g_dd;
static lv_obj_t* dd_patterns = &g_dd;
#define UI_PATTERN_DD_CAP 136
static int16_t s_pattern_dd_to_builtin[UI_PATTERN_DD_CAP];
static uint16_t s_pattern_dd_entry_count;
static app::SavedList s_saved;
static char g_opts[4096];
static void lv_dropdown_set_options(lv_obj_t*, const char* o) {
  strncpy(g_opts, o, sizeof(g_opts) - 1);
  g_opts[sizeof(g_opts) - 1] = '\0';
}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "reference/frozen17/home_picker.inc"
#pragma GCC diagnostic pop
}  // namespace frozen

static const char* const kTitles[5] = {"SAVED", "Distributor", "Missing-tooth", "Crank+Cam", "Angular OEM"};

static ui::PickItem g_items[64 + 16 + 16 + 8];
static size_t g_item_n;
static char g_stored_names[16][64];
static ui::PickModel g_model;
static char g_text[4096];

static void buildItems(int registered, int stored) {
  g_item_n = 0;
  for (int k = 0; k < registered; ++k)
    g_items[g_item_n++] = ui::PickItem{0, ui::RowKind::Registered, (int16_t)k, frozen::s_saved.entry[k].key, nullptr};
  for (int k = 0; k < stored; ++k)
    g_items[g_item_n++] = ui::PickItem{0, ui::RowKind::Stored, (int16_t)k, g_stored_names[k], nullptr};
  const size_t n = PatternLibrary::builtinCount();
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    if (!p) continue;
    const char* friendly = PatternLibrary::friendlyName(p->name_key);
    const char* label = friendly ? friendly : p->name_key;
    if (!label) continue;
    g_items[g_item_n++] = ui::PickItem{ui::pickBuiltinSection(p->name_key, p->channel_mask),
                                       ui::RowKind::Builtin, (int16_t)i, label, p->name_key};
  }
}

static void setRegistered(int count) {
  memset(&frozen::s_saved, 0, sizeof(frozen::s_saved));
  static const char* const names[16] = {"user_a", "my_wheel", "dizzy_test", "sixty_minus_two", "x", "Crank cam",
                                        "wheel_36", "gm_7x", "t4", "alpha", "beta_2", "zeta", "saved_9",
                                        "ford_edis", "lotus", "a_b_c_d"};
  frozen::s_saved.count = (uint8_t)count;
  for (int k = 0; k < count; ++k) strncpy(frozen::s_saved.entry[k].key, names[k], app::kKeyBufLen - 1);
}

static int g_cases, g_mismatch;

static void compareOne(const char* filter, int registered) {
  ++g_cases;
  frozen::rebuild_pattern_dropdown_options(filter);
  CHECK(strlen(frozen::g_opts) < 4000);                 // the frozen 4,096-byte limit is never reached
  buildItems(registered, 0);
  ui::pickBuild(&g_model, g_items, g_item_n, kTitles, 5, filter);
  const size_t written = ui::pickOptions(&g_model, kTitles, g_text, sizeof(g_text));
  bool ok = written == g_model.count && frozen::s_pattern_dd_entry_count == g_model.count &&
            strcmp(g_text, frozen::g_opts) == 0;
  for (size_t r = 0; ok && r < g_model.count; ++r) {
    const ui::PickRow& row = g_model.rows[r];
    int16_t want = row.kind == ui::RowKind::Header ? -1
                 : row.kind == ui::RowKind::Builtin ? row.index
                 : (int16_t)(-2 - row.index);
    if (want != frozen::s_pattern_dd_to_builtin[r]) ok = false;
  }
  if (!ok) {
    ++g_mismatch;
    if (g_mismatch <= 5) printf("MISMATCH filter='%s' registered=%d\n", filter ? filter : "(null)", registered);
  }
}

static void testDifferentialAgainstTheFrozenText() {
  static const char* const fixed[] = {
    "", "a", "z", "60", "36", "36-1", "minus", "_minus_", "dizzy", "Dizzy", "DIZ", "crank", "cam", "oem",
    "gm", "ford", "edis", "bmw", "sixty", "thirty", "two", "one", "x", "xx", "qqq", "user", "my_wheel",
    "wheel", " ", "_", "-", "1", "12", "7x", "t4", "alpha", "zeta", "4+1", "ls", "ne"};
  const int regs[3] = {0, 1, 16};
  uint32_t s = 20260101;
  for (int ri = 0; ri < 3; ++ri) {
    setRegistered(regs[ri]);
    compareOne(nullptr, regs[ri]);
    for (size_t f = 0; f < sizeof(fixed) / sizeof(fixed[0]); ++f) compareOne(fixed[f], regs[ri]);
    for (int c = 0; c < 2000; ++c) {
      static const char alpha[] = "abcdefghijklmnopqrstuvwxyz0123456789_ -ABCZ+";
      char f[8];
      s = s * 1664525u + 1013904223u;
      const int len = 1 + (int)((s >> 16) % 5);
      for (int i = 0; i < len; ++i) {
        s = s * 1664525u + 1013904223u;
        f[i] = alpha[(s >> 16) % (sizeof(alpha) - 1)];
      }
      f[len] = '\0';
      compareOne(f, regs[ri]);
    }
  }
  printf("picker-diff cases=%d mismatches=%d\n", g_cases, g_mismatch);
  CHECK(g_cases >= 6000);
  CHECK(g_mismatch == 0);
}

static void testCategoryRuleEqualsTheFrozenRule() {
  static const char* const names[] = {"dizzy_4", "dizzy_x", "sixty_minus_two", "plain", "x_minus_y", "", "cam"};
  const uint8_t masks[] = {0x00, 0x01, 0x02, 0x04, 0x03, 0x05, 0x07, 0x08, 0x09};
  int n = 0;
  for (const char* nm : names) for (uint8_t mk : masks) {
    PatternRef r{};
    r.name_key = nm;
    r.channel_mask = mk;
    const char* want = frozen::category_for_pattern(&r);
    const char* got = kTitles[ui::pickBuiltinSection(nm, mk)];
    CHECK(strcmp(want, got) == 0);
    ++n;
  }
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    CHECK(strcmp(frozen::category_for_pattern(p), kTitles[ui::pickBuiltinSection(p->name_key, p->channel_mask)]) == 0);
    ++n;
  }
  CHECK(n > 64);
  CHECK(ui::pickBuiltinSection(nullptr, 1) == 4);
}

static void testScorerEqualsTheFrozenScorer() {
  const char* filters[] = {"a", "cam", "minus", "36", "zz", "ew"};
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i) {
    const PatternRef* p = PatternLibrary::builtinByIndex(i);
    const char* fr = PatternLibrary::friendlyName(p->name_key);
    for (const char* f : filters) CHECK(frozen::fuzzy_score(p, fr, f) == ui::pickScore(fr ? fr : p->name_key, p->name_key, f));
  }
  CHECK(ui::pickScore("abc", nullptr, "") == 0);
  CHECK(ui::pickScore("abc", nullptr, nullptr) == 0);
  CHECK(ui::pickScore("abc", nullptr, "zz") == INT_MIN);
  CHECK(ui::pickScore(nullptr, nullptr, "a") == INT_MIN);
  CHECK(ui::pickScore("xabx", nullptr, "ab") >= 100);          // substring bonus
  CHECK(ui::pickScore("axb", nullptr, "ab") < 100);            // scattered
  CHECK(ui::pickScore("zzz", "abc", "ab") >= 100);             // the alt text counts
}

static void testSectionOrderAndNoEmptyHeader() {
  static const char* const t[3] = {"A", "B", "C"};
  ui::PickItem it[4] = {
    {2, ui::RowKind::Builtin, 7, "c1", nullptr},
    {0, ui::RowKind::Registered, 0, "a1", nullptr},
    {2, ui::RowKind::Builtin, 8, "c2", nullptr},
    {0, ui::RowKind::Stored, 3, "a2", nullptr},
  };
  ui::pickBuild(&g_model, it, 4, t, 3, "");
  CHECK(g_model.count == 6);                                  // section B is empty: no header
  CHECK(g_model.rows[0].kind == ui::RowKind::Header && g_model.rows[0].section == 0);
  CHECK(strcmp(g_model.rows[1].label, "a1") == 0 && g_model.rows[1].kind == ui::RowKind::Registered);
  CHECK(strcmp(g_model.rows[2].label, "a2") == 0 && g_model.rows[2].kind == ui::RowKind::Stored && g_model.rows[2].index == 3);
  CHECK(g_model.rows[3].kind == ui::RowKind::Header && g_model.rows[3].section == 2);
  CHECK(strcmp(g_model.rows[4].label, "c1") == 0 && strcmp(g_model.rows[5].label, "c2") == 0);
  ui::pickBuild(&g_model, it, 4, t, 3, "c2");                 // a filter with one match
  CHECK(g_model.count == 2 && g_model.rows[1].index == 8);
  ui::pickBuild(&g_model, it, 4, t, 3, "qq");
  CHECK(g_model.count == 0);
  ui::pickBuild(&g_model, nullptr, 0, t, 3, nullptr);
  CHECK(g_model.count == 0);
}

static void testStoredRowsFollowRegisteredInSaved() {
  setRegistered(3);
  strcpy(g_stored_names[0], "zz_file");
  strcpy(g_stored_names[1], "aa_file");
  buildItems(3, 2);
  ui::pickBuild(&g_model, g_items, g_item_n, kTitles, 5, "");
  CHECK(g_model.rows[0].kind == ui::RowKind::Header);
  CHECK(g_model.rows[1].kind == ui::RowKind::Registered && g_model.rows[3].kind == ui::RowKind::Registered);
  CHECK(g_model.rows[4].kind == ui::RowKind::Stored && g_model.rows[4].index == 0);
  CHECK(g_model.rows[5].kind == ui::RowKind::Stored && g_model.rows[5].index == 1);
  CHECK(g_model.rows[6].kind == ui::RowKind::Header && g_model.rows[6].section == 1);
  printf("picker rows registered=3 stored=2 total=%u\n", (unsigned)g_model.count);
  CHECK(ui::pickFind(&g_model, ui::RowKind::Stored, 1) == 5);
  CHECK(ui::pickFind(&g_model, ui::RowKind::Registered, 2) == 3);
  CHECK(ui::pickFind(&g_model, ui::RowKind::Stored, 2) == -1);
  ui::pickBuild(&g_model, g_items, g_item_n, kTitles, 5, "aa_file");   // the filter reaches stored names
  CHECK(g_model.count >= 2 && g_model.rows[1].kind == ui::RowKind::Stored && g_model.rows[1].index == 1);
}

static void testFindAndNextSelectable() {
  setRegistered(2);
  buildItems(2, 0);
  ui::pickBuild(&g_model, g_items, g_item_n, kTitles, 5, "");
  CHECK(ui::pickNextSelectable(&g_model, 0) == 1);            // row 0 is the SAVED header
  CHECK(ui::pickNextSelectable(&g_model, 1) == 1);
  CHECK(ui::pickNextSelectable(&g_model, 2) == 2);
  const int h = ui::pickFind(&g_model, ui::RowKind::Header, 0);
  (void)h;
  const int b0 = ui::pickFind(&g_model, ui::RowKind::Builtin, 0);
  CHECK(b0 > 0 && g_model.rows[b0].kind == ui::RowKind::Builtin);
  CHECK(ui::pickFind(&g_model, ui::RowKind::Builtin, 9999) == -1);
  CHECK(ui::pickNextSelectable(&g_model, (int)g_model.count) == -1);
  CHECK(ui::pickNextSelectable(&g_model, 100000) == -1);
  CHECK(ui::pickNextSelectable(nullptr, 0) == -1);
  CHECK(ui::pickFind(nullptr, ui::RowKind::Builtin, 0) == -1);
  ui::pickBuild(&g_model, g_items, g_item_n, kTitles, 5, "qqqq");
  CHECK(ui::pickNextSelectable(&g_model, 0) == -1);
}

static void testActiveNameNeverAHeader() {
  CHECK(strcmp(ui::pickActiveName("file_a", "saved_k", "Built-in"), "file_a") == 0);
  CHECK(strcmp(ui::pickActiveName("", "saved_k", "Built-in"), "saved_k") == 0);
  CHECK(strcmp(ui::pickActiveName(nullptr, "saved_k", "Built-in"), "saved_k") == 0);
  CHECK(strcmp(ui::pickActiveName(nullptr, nullptr, "Built-in"), "Built-in") == 0);
  CHECK(strcmp(ui::pickActiveName("", "", "Built-in"), "Built-in") == 0);
  CHECK(strcmp(ui::pickActiveName(nullptr, nullptr, nullptr), "") == 0);
  CHECK(strcmp(ui::pickActiveName("", "", ""), "") == 0);
}

static void testOptionsWritesWholeRowsOnly() {
  static const char* const t[2] = {"S", "T"};
  ui::PickItem it[3] = {{0, ui::RowKind::Registered, 0, "aaaa", nullptr},
                        {0, ui::RowKind::Registered, 1, "bbbb", nullptr},
                        {1, ui::RowKind::Builtin, 0, "cccc", nullptr}};
  ui::pickBuild(&g_model, it, 3, t, 2, "");
  CHECK(g_model.count == 5);
  char full[64];
  CHECK(ui::pickOptions(&g_model, t, full, sizeof(full)) == 5);
  CHECK(strcmp(full, "-- S --\naaaa\nbbbb\n-- T --\ncccc") == 0);
  char small[64];
  // "-- S --\naaaa\nbbbb" is 17 chars: cap 18 holds three rows and its NUL, not the fourth
  CHECK(ui::pickOptions(&g_model, t, small, 18) == 3);
  CHECK(strcmp(small, "-- S --\naaaa\nbbbb") == 0);
  CHECK(ui::pickOptions(&g_model, t, small, 17) == 2);        // no room for the NUL after row 3
  CHECK(strcmp(small, "-- S --\naaaa") == 0);
  CHECK(ui::pickOptions(&g_model, t, small, 1) == 0 && small[0] == '\0');
  CHECK(ui::pickOptions(&g_model, t, small, 0) == 0);
  CHECK(ui::pickOptions(&g_model, t, nullptr, 10) == 0);
}

static void testRowCapDropsTheRest() {
  static ui::PickItem many[200];
  static char names[200][16];
  for (int i = 0; i < 200; ++i) {
    snprintf(names[i], sizeof(names[i]), "n%03d", i);
    many[i] = ui::PickItem{(uint8_t)(i < 120 ? 0 : 1), ui::RowKind::Builtin, (int16_t)i, names[i], nullptr};
  }
  static const char* const t[2] = {"S", "T"};
  ui::pickBuild(&g_model, many, 200, t, 2, "");
  CHECK(g_model.count == ui::kPickRowsMax);
  CHECK(g_model.rows[0].kind == ui::RowKind::Header && g_model.rows[121].kind == ui::RowKind::Header);
  CHECK(g_model.rows[g_model.count - 1].kind == ui::RowKind::Builtin);
  CHECK(ui::kPickRowsMax == 136);
  // one slot left: a header with no row under it is not written
  for (int i = 0; i < 200; ++i) many[i].section = (uint8_t)(i < 134 ? 0 : 1);
  ui::pickBuild(&g_model, many, 200, t, 2, "");
  CHECK(g_model.count == 135);
  CHECK(g_model.rows[g_model.count - 1].kind == ui::RowKind::Builtin);
}

int main() {
  static void (*const tests[])() = {   // called through a table: each test keeps its own small frame
    testDifferentialAgainstTheFrozenText, testCategoryRuleEqualsTheFrozenRule, testScorerEqualsTheFrozenScorer,
    testSectionOrderAndNoEmptyHeader, testStoredRowsFollowRegisteredInSaved, testFindAndNextSelectable,
    testActiveNameNeverAHeader, testOptionsWritesWholeRowsOnly, testRowCapDropsTheRest};
  for (auto t : tests) t();
  return sigtest::finish("test_ui_picker");
}

// test_ui_registry.cpp - lib/ui_lvgl/Registry.cpp (cycle 16, plan 16 §6.7, D6, I10, MR1-MR6).
// Classes are derived with app::uiClassFor so the 1024x600 / 170 mm threshold is pinned here too.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "Registry.h"
#include "app_core/UiPolicy.h"
#include "sig_test_util.h"

using app::UiClass;
using ui::ScreenDesc;
using ui::ScreenKind;

static const UiClass kCompact  = app::uiClassFor(480, 272, 109);    // JC4827W543
static const UiClass kExpanded = app::uiClassFor(1024, 600, 170);   // the lowest Expanded
static const UiClass kBigBoard = app::uiClassFor(1280, 800, 257);   // 10.1 inch board
static const UiClass kHeadless = app::uiClassFor(0, 0, 0);

static ScreenDesc mk(const char* id, ScreenKind k, UiClass min) {
  return ScreenDesc{id, id, nullptr, nullptr, k, min, nullptr, nullptr, nullptr};
}

// The base set of G5b (two tabs, two pages) plus the editor seam (one page, one tab) at Expanded.
static void registerFullSet() {
  CHECK(ui::registerScreen(mk("home", ScreenKind::Tab, UiClass::Compact)));
  CHECK(ui::registerScreen(mk("advanced", ScreenKind::Tab, UiClass::Compact)));
  CHECK(ui::registerScreen(mk("sweep", ScreenKind::Page, UiClass::Compact)));
  CHECK(ui::registerScreen(mk("wave", ScreenKind::Page, UiClass::Compact)));
  CHECK(ui::registerScreen(mk("editor", ScreenKind::Page, UiClass::Expanded)));
  CHECK(ui::registerScreen(mk("scope", ScreenKind::Tab, UiClass::Expanded)));
}

static bool idIs(const ScreenDesc* d, const char* id) { return d && strcmp(d->id, id) == 0; }

static void testClassesComeFromThePolicy() {
  CHECK(kCompact == UiClass::Compact);
  CHECK(kExpanded == UiClass::Expanded);
  CHECK(kBigBoard == UiClass::Expanded);
  CHECK(kHeadless == UiClass::Headless);
  CHECK(app::uiClassFor(1023, 600, 170) == UiClass::Compact);
  CHECK(app::uiClassFor(1024, 600, 169) == UiClass::Compact);
}

static void testNothingOfferedBeforeStart() {
  ui::registryClear();
  registerFullSet();
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 0);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 0);
  CHECK(ui::offeredAt(ScreenKind::Tab, 0) == nullptr);
  CHECK(ui::offeredAt(ScreenKind::Page, 0) == nullptr);
}

static void testCompactOffersOnlyCompactScreensInOrder() {
  ui::registryClear();
  registerFullSet();
  ui::registryStart(kCompact);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 2);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 2);
  CHECK(idIs(ui::offeredAt(ScreenKind::Tab, 0), "home"));
  CHECK(idIs(ui::offeredAt(ScreenKind::Tab, 1), "advanced"));
  CHECK(idIs(ui::offeredAt(ScreenKind::Page, 0), "sweep"));
  CHECK(idIs(ui::offeredAt(ScreenKind::Page, 1), "wave"));
  // the Expanded-only screens are not reachable by any index of either kind
  for (size_t i = 0; i < 8; ++i) {
    const ScreenDesc* t = ui::offeredAt(ScreenKind::Tab, i);
    const ScreenDesc* p = ui::offeredAt(ScreenKind::Page, i);
    CHECK(!idIs(t, "editor") && !idIs(t, "scope"));
    CHECK(!idIs(p, "editor") && !idIs(p, "scope"));
    if (t) CHECK(t->kind == ScreenKind::Tab);
    if (p) CHECK(p->kind == ScreenKind::Page);
  }
  CHECK(ui::offeredAt(ScreenKind::Tab, 2) == nullptr);     // past the end
  CHECK(ui::offeredAt(ScreenKind::Page, 2) == nullptr);
  CHECK(ui::offeredAt(ScreenKind::Page, 1000) == nullptr);
  CHECK(ui::offeredAt(ScreenKind::Tab, (size_t)-1) == nullptr);
}

static void testExpandedOffersEverythingInRegistrationOrder() {
  const UiClass cls[2] = {kExpanded, kBigBoard};
  for (int c = 0; c < 2; ++c) {
    ui::registryClear();
    registerFullSet();
    ui::registryStart(cls[c]);
    CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 3);
    CHECK_EQ(ui::offeredCount(ScreenKind::Page), 3);
    CHECK(idIs(ui::offeredAt(ScreenKind::Tab, 0), "home"));
    CHECK(idIs(ui::offeredAt(ScreenKind::Tab, 1), "advanced"));
    CHECK(idIs(ui::offeredAt(ScreenKind::Tab, 2), "scope"));
    CHECK(idIs(ui::offeredAt(ScreenKind::Page, 0), "sweep"));
    CHECK(idIs(ui::offeredAt(ScreenKind::Page, 1), "wave"));
    CHECK(idIs(ui::offeredAt(ScreenKind::Page, 2), "editor"));    // returned once
    CHECK(ui::offeredAt(ScreenKind::Tab, 3) == nullptr);
    CHECK(ui::offeredAt(ScreenKind::Page, 3) == nullptr);
  }
}

static void testExactMinClassMatchIsOffered() {   // kills ">=" -> ">"
  ui::registryClear();
  CHECK(ui::registerScreen(mk("c", ScreenKind::Page, UiClass::Compact)));
  CHECK(ui::registerScreen(mk("x", ScreenKind::Page, UiClass::Expanded)));
  ui::registryStart(kCompact);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 1);
  CHECK(idIs(ui::offeredAt(ScreenKind::Page, 0), "c"));
  ui::registryClear();
  CHECK(ui::registerScreen(mk("c", ScreenKind::Page, UiClass::Compact)));
  CHECK(ui::registerScreen(mk("x", ScreenKind::Page, UiClass::Expanded)));
  ui::registryStart(kExpanded);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 2);
}

static void testHeadlessOffersNothing() {   // even a screen whose min_class is Headless
  ui::registryClear();
  registerFullSet();
  CHECK(ui::registerScreen(mk("any", ScreenKind::Page, UiClass::Headless)));
  ui::registryStart(kHeadless);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 0);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 0);
  CHECK(ui::offeredAt(ScreenKind::Tab, 0) == nullptr);
  CHECK(ui::offeredAt(ScreenKind::Page, 0) == nullptr);
}

static void testStartFixesTheClass() {   // D6: a second registryStart is ignored
  ui::registryClear();
  registerFullSet();
  ui::registryStart(kCompact);
  ui::registryStart(kBigBoard);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 2);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 2);
  CHECK(!idIs(ui::offeredAt(ScreenKind::Page, 2), "editor") && ui::offeredAt(ScreenKind::Page, 2) == nullptr);
  ui::registryStart(kHeadless);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 2);

  ui::registryClear();                      // the other direction: Expanded then Compact
  registerFullSet();
  ui::registryStart(kBigBoard);
  ui::registryStart(kCompact);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 3);

  ui::registryClear();                      // Headless then Expanded stays Headless
  registerFullSet();
  ui::registryStart(kHeadless);
  ui::registryStart(kBigBoard);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 0);
}

static void testRegistrationRules() {
  ui::registryClear();
  CHECK(ui::registerScreen(mk("a", ScreenKind::Tab, UiClass::Compact)));
  CHECK(!ui::registerScreen(mk("a", ScreenKind::Page, UiClass::Compact)));   // duplicate id, any kind
  CHECK(!ui::registerScreen(mk(nullptr, ScreenKind::Tab, UiClass::Compact)));
  ui::registryStart(kCompact);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 1);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 0);                           // duplicate not stored
  CHECK(!ui::registerScreen(mk("late", ScreenKind::Tab, UiClass::Compact))); // after start
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 1);
}

static void testNinthScreenRefused() {   // run under ASan: a ninth write would overrun the table
  static const char* const ids[ui::kMaxScreens + 1] = {"s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8"};
  ui::registryClear();
  CHECK_EQ(ui::kMaxScreens, 8);
  for (size_t i = 0; i < ui::kMaxScreens; ++i)
    CHECK(ui::registerScreen(mk(ids[i], ScreenKind::Page, UiClass::Compact)));
  CHECK(!ui::registerScreen(mk(ids[ui::kMaxScreens], ScreenKind::Page, UiClass::Compact)));
  ui::registryStart(kCompact);
  CHECK_EQ(ui::offeredCount(ScreenKind::Page), 8);
  CHECK(idIs(ui::offeredAt(ScreenKind::Page, 7), "s7"));
  CHECK(ui::offeredAt(ScreenKind::Page, 8) == nullptr);
}

static void testClearUnstartsAndEmpties() {
  ui::registryClear();
  registerFullSet();
  ui::registryStart(kBigBoard);
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 3);
  ui::registryClear();
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 0);
  CHECK(ui::offeredAt(ScreenKind::Tab, 0) == nullptr);
  CHECK(ui::registerScreen(mk("home", ScreenKind::Tab, UiClass::Compact)));   // id free again
  ui::registryStart(kCompact);                                                // start works again
  CHECK_EQ(ui::offeredCount(ScreenKind::Tab), 1);
  CHECK(idIs(ui::offeredAt(ScreenKind::Tab, 0), "home"));
  ui::registryClear();
}

int main() {
  testClassesComeFromThePolicy();
  testNothingOfferedBeforeStart();
  testCompactOffersOnlyCompactScreensInOrder();
  testExpandedOffersEverythingInRegistrationOrder();
  testExactMinClassMatchIsOffered();
  testHeadlessOffersNothing();
  testStartFixesTheClass();
  testRegistrationRules();
  testNinthScreenRefused();
  testClearUnstartsAndEmpties();
  return sigtest::finish("test_ui_registry");
}

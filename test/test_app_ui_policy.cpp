// test_app_ui_policy.cpp - core/app_core/UiPolicy.cpp (cycle 16, plan 16 §6.2, §6.11).
// Every boundary of the three classes; a changed constant or comparison fails one of these.
#include <stdint.h>
#include <stdio.h>

#include "app_core/UiPolicy.h"
#include "sig_test_util.h"

using app::UiClass;
using app::uiClassFor;

static void testConstants() {
  CHECK_EQ(app::kExpandedMinWidth, 1024);
  CHECK_EQ(app::kExpandedMinHeight, 600);
  CHECK_EQ(app::kExpandedMinDiagMm, 170);
  CHECK_EQ((int)UiClass::Headless, 0);
  CHECK_EQ((int)UiClass::Compact, 1);
  CHECK_EQ((int)UiClass::Expanded, 2);
}

static void testEachBoundaryOnItsOwn() {
  CHECK(uiClassFor(1023, 600, 170) == UiClass::Compact);   // width one short
  CHECK(uiClassFor(1024, 599, 170) == UiClass::Compact);   // height one short
  CHECK(uiClassFor(1024, 600, 169) == UiClass::Compact);   // diagonal one short
  CHECK(uiClassFor(1024, 600, 170) == UiClass::Expanded);  // all three at the limit
  CHECK(uiClassFor(1280, 800, 257) == UiClass::Expanded);  // the 10.1 inch board
}

static void testSmallAndPortrait() {
  CHECK(uiClassFor(480, 272, 109) == UiClass::Compact);    // JC4827W543
  CHECK(uiClassFor(800, 1280, 257) == UiClass::Compact);   // portrait: width is the short side
  CHECK(uiClassFor(1280, 800, 0) == UiClass::Compact);     // size unknown never unlocks the editor
  CHECK(uiClassFor(65535, 65535, 65535) == UiClass::Expanded);
}

static void testHeadless() {
  CHECK(uiClassFor(0, 272, 109) == UiClass::Headless);
  CHECK(uiClassFor(480, 0, 109) == UiClass::Headless);
  CHECK(uiClassFor(0, 0, 0) == UiClass::Headless);
  CHECK(uiClassFor(0, 800, 257) == UiClass::Headless);
  CHECK(uiClassFor(1280, 0, 257) == UiClass::Headless);
}

int main() {
  testConstants();
  testEachBoundaryOnItsOwn();
  testSmallAndPortrait();
  testHeadless();
  return sigtest::finish("test_app_ui_policy");
}

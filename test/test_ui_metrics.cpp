// test_ui_metrics.cpp - lib/ui_model/Metrics.cpp (cycle 17, plan 17 §5.8, addendum 17.a §4.2).
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "Metrics.h"
#include "app_core/UiPolicy.h"
#include "board.h"
#include "sig_test_util.h"

using app::UiClass;

static void testCompactTable() {
  const ui::Metrics& m = ui::metricsFor(UiClass::Compact);
  CHECK(m.design_px_per_mm_x100 == 506);
  CHECK(m.min_target == 40 && m.primary_target == 48);
  CHECK(m.gap == 8 && m.edge == 6 && m.pad == 8 && m.radius == 8);
  CHECK(m.header_h == 40 && m.list_row_h == 44);
  CHECK(m.font_label == 14 && m.font_body == 20 && m.font_value == 40);
  CHECK(m.handle == 40 && m.snap_px == 12);
}

static void testExpandedTable() {
  const ui::Metrics& m = ui::metricsFor(UiClass::Expanded);
  CHECK(m.design_px_per_mm_x100 == 587);
  CHECK(m.min_target == 50 && m.primary_target == 64);
  CHECK(m.gap == 12 && m.edge == 12 && m.pad == 16 && m.radius == 10);
  CHECK(m.header_h == 56 && m.list_row_h == 56);
  CHECK(m.font_label == 20 && m.font_body == 28 && m.font_value == 48);
  CHECK(m.handle == 56 && m.snap_px == 16);
}

static void testHeadlessIsTheCompactTable() {
  CHECK(&ui::metricsFor(UiClass::Headless) == &ui::metricsFor(UiClass::Compact));
}

static void testDensity() {
  CHECK(ui::pxPerMmX100(480, 272, 109) == 506);
  CHECK(ui::pxPerMmX100(1280, 800, 257) == 587);
  CHECK(ui::pxPerMmX100(480, 272, 0) == 0);
  CHECK(ui::pxPerMmX100(0, 0, 109) == 0);
}

// For every board file in the tree: targets keep their physical floor at that board's density, and
// the density is within +-20 % of the density the class table was drawn for.
static void checkBoard(const board::BoardCaps& c) {
  const UiClass cls = app::uiClassFor(c.display_width, c.display_height, c.display_diag_mm);
  const ui::Metrics& m = ui::metricsFor(cls);
  const unsigned d = ui::pxPerMmX100(c.display_width, c.display_height, c.display_diag_mm);
  CHECK(d > 0);
  CHECK(m.min_target * 100.0 / d >= 7.0);
  CHECK(m.primary_target * 100.0 / d >= 9.0);
  CHECK(d * 10 >= m.design_px_per_mm_x100 * 8u);
  CHECK(d * 10 <= m.design_px_per_mm_x100 * 12u);
}

static void testBoardsInTheTree() { checkBoard(board::caps()); }

int main() {
  testCompactTable();
  testExpandedTable();
  testHeadlessIsTheCompactTable();
  testDensity();
  testBoardsInTheTree();
  return sigtest::finish("test_ui_metrics");
}

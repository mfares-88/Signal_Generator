// test_ui_stepper.cpp - lib/ui_model/Stepper.cpp (cycle 17, plan 17 §5.8, Q10, D18).
#include <stdint.h>
#include <stdio.h>

#include "Stepper.h"
#include "sig_test_util.h"

using ui::Stepper;

static void testBeginClampsAndResets() {
  Stepper s;
  s.repeats = 99;
  ui::stepBegin(&s, 100, 8000, 50);
  CHECK(s.value == 100 && s.repeats == 0 && s.min == 100 && s.max == 8000);
  ui::stepBegin(&s, 100, 8000, 9000);
  CHECK(s.value == 8000);
  ui::stepBegin(&s, 100, 8000, 1500);
  CHECK(s.value == 1500);
}

static void testStepSize() {
  for (uint16_t r = 0; r < 10; ++r) CHECK(ui::stepSize(r) == 1);
  CHECK(ui::stepSize(10) == 10);
  CHECK(ui::stepSize(11) == 10);
  CHECK(ui::stepSize(65535) == 10);
}

static void testTapIsOne() {
  Stepper s;
  ui::stepBegin(&s, 100, 8000, 1500);
  CHECK(ui::stepApply(&s, +1, false) == 1501);
  CHECK(ui::stepApply(&s, -1, false) == 1500);
  CHECK(s.value == 1500 && s.repeats == 0);
}

// A hold: the first step is held=false (it is the one a short press also gives), then repeats.
// The first ten repeats move 1; the eleventh and later move 10.
static void testHoldMovesOneTenTimesThenTen() {
  Stepper s;
  ui::stepBegin(&s, 0, 100000, 1000);
  CHECK(ui::stepApply(&s, +1, false) == 1001);
  int32_t prev = s.value;
  for (int i = 1; i <= 10; ++i) {
    const int32_t v = ui::stepApply(&s, +1, true);
    CHECK(v - prev == 1);
    prev = v;
  }
  CHECK(s.repeats == 10);
  CHECK(ui::stepApply(&s, +1, true) - prev == 10);
  prev = s.value;
  CHECK(ui::stepApply(&s, +1, true) - prev == 10);
  prev = s.value;
  CHECK(ui::stepApply(&s, -1, true) - prev == -10);
}

static void testTapAfterHoldResets() {
  Stepper s;
  ui::stepBegin(&s, 0, 100000, 1000);
  for (int i = 0; i < 15; ++i) ui::stepApply(&s, +1, true);
  CHECK(s.repeats == 15);
  const int32_t v = s.value;
  CHECK(ui::stepApply(&s, +1, false) == v + 1);
  CHECK(s.repeats == 0);
  CHECK(ui::stepApply(&s, +1, true) == v + 2);   // the next hold starts at size 1 again
}

static void testClampsAtBothEnds() {
  Stepper s;
  ui::stepBegin(&s, 100, 8000, 105);
  for (int i = 0; i < 30; ++i) ui::stepApply(&s, -1, true);
  CHECK(s.value == 100);
  CHECK(ui::stepApply(&s, -1, false) == 100);
  ui::stepBegin(&s, 100, 8000, 7995);
  for (int i = 0; i < 30; ++i) ui::stepApply(&s, +1, true);
  CHECK(s.value == 8000);
  CHECK(ui::stepApply(&s, +1, false) == 8000);
}

static void testRepeatsStopAt65535() {
  Stepper s;
  ui::stepBegin(&s, 0, 2000000000, 0);
  s.repeats = 65534;
  ui::stepApply(&s, +1, true);
  CHECK(s.repeats == 65535);
  ui::stepApply(&s, +1, true);
  CHECK(s.repeats == 65535);
}

static void testHugeRangeDoesNotOverflow() {
  Stepper s;
  ui::stepBegin(&s, -2147483647 - 1, 2147483647, 2147483640);
  s.repeats = 20;
  CHECK(ui::stepApply(&s, +1, true) == 2147483647);
  ui::stepBegin(&s, -2147483647 - 1, 2147483647, -2147483640);
  s.repeats = 20;
  CHECK(ui::stepApply(&s, -1, true) == -2147483647 - 1);
}

int main() {
  testBeginClampsAndResets();
  testStepSize();
  testTapIsOne();
  testHoldMovesOneTenTimesThenTen();
  testTapAfterHoldResets();
  testClampsAtBothEnds();
  testRepeatsStopAt65535();
  testHugeRangeDoesNotOverflow();
  return sigtest::finish("test_ui_stepper");
}

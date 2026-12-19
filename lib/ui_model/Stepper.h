// Stepper.h - the +/- stepper with hold-to-repeat arithmetic (cycle 17, plan 17 §5.8, Q10, D18).
// Plain C++17; no LVGL. The screen calls stepApply(held=false) for a tap and for the first step of a
// hold (LONG_PRESSED), and stepApply(held=true) for each repeat (LONG_PRESSED_REPEAT).
#pragma once
#include <stdint.h>
namespace ui {
struct Stepper { int32_t min, max, value; uint16_t repeats; };
void    stepBegin(Stepper* s, int32_t min, int32_t max, int32_t value);   // value clamped; repeats 0
int32_t stepSize(uint16_t repeats);                  // 1 for repeats 0..9, 10 from 10 on
// dir = -1 or +1. held false (a tap, or the first step of a hold): value += dir, repeats = 0.
// held true (one repeat): value += dir * stepSize(repeats), then repeats + 1 (stops at 65535).
// So the first ten repeats move 1, the eleventh and later move 10. Clamped to [min, max].
int32_t stepApply(Stepper* s, int dir, bool held);
}  // namespace ui

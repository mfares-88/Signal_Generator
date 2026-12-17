// Stepper.cpp (cycle 17, plan 17 §5.8).
#include "Stepper.h"

namespace ui {

void stepBegin(Stepper* s, int32_t min, int32_t max, int32_t value) {
  s->min = min;
  s->max = max;
  s->value = value < min ? min : (value > max ? max : value);
  s->repeats = 0;
}

int32_t stepSize(uint16_t repeats) { return repeats < 10 ? 1 : 10; }

int32_t stepApply(Stepper* s, int dir, bool held) {
  const int32_t d = dir < 0 ? -1 : 1;
  int64_t v = s->value;
  if (held) {
    v += (int64_t)d * stepSize(s->repeats);
    if (s->repeats < 65535) ++s->repeats;
  } else {
    v += d;
    s->repeats = 0;
  }
  s->value = v < s->min ? s->min : (v > s->max ? (int32_t)s->max : (int32_t)v);
  return s->value;
}

}  // namespace ui

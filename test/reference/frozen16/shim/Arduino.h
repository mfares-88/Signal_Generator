// test/reference/frozen16/shim/Arduino.h - host stand-in for the Arduino core, used only by the
// frozen manager text of cycle 16 (plan 16 D15, A6). Serial.printf sends exactly the formatted
// bytes into the trace (world16.cpp); the clock is the virtual one.
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Ref16Serial {
  int printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
};
extern Ref16Serial Serial;

unsigned long micros();   // virtual clock, +13 us per call (world16.cpp)
unsigned long millis();   // virtual clock, does not advance it

#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))

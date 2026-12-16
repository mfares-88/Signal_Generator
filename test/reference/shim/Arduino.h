// test/reference/shim/Arduino.h - host stand-in for the Arduino core, used only by the frozen
// reference text of cycle 15 (plan 15 D18). Scripted Serial, virtual clock. The state lives in
// test/reference/ref_world.cpp. Serial.println(x) is x + "\r\n" as on the target (plan 15 F2);
// Serial.printf sends exactly the formatted bytes.
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

class RefSerial {
 public:
  explicit operator bool() const;
  int    available();
  int    peek();
  int    read();
  size_t write(uint8_t b);
  size_t print(char c);
  size_t print(int v);
  size_t print(const char* s);
  size_t println(const char* s);
  size_t println(int v);
  size_t println(unsigned long v);
  int    printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
};
extern RefSerial Serial;

uint32_t millis();
void     delay(uint32_t ms);

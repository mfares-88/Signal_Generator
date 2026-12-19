// SerialLog.h - ports::ILog over the Arduino Serial object (cycle 15, plan 15 D13).
//
// One write() is one Serial.write(buffer, n): the same single call that Print::printf makes
// after formatting (arduino-esp32 3.3.13 cores/esp32/Print.cpp, Print::vprintf), so the bytes
// on the wire are unchanged. Task context only; never from an ISR.
#pragma once
#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

#include "ILog.h"

class SerialLog final : public ports::ILog {
 public:
  void write(const char* bytes, size_t n) override {
    Serial.write(reinterpret_cast<const uint8_t*>(bytes), n);
  }
};

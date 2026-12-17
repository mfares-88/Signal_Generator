// platform/esp/sg_platform/compat.cpp - the bodies of the Arduino compatibility table
// (plan 21 §6.4, D3). The declarations are platform/esp/arduino_compat/Arduino.h and LittleFS.h.
// This file does not include them (I7, row D.8): it repeats the two classes token for token
// between the BEGIN/END markers, and idf/tools/compat_check.sh compares the blocks (comments
// removed) with the headers. The three C functions have C linkage and the header's signatures.
//
// APIs checked against ESP-IDF v6.0.2: esp_timer_get_time (esp_timer/include/esp_timer.h; an
// alias of esp_timer_impl_get_time in IRAM, F9), vTaskDelay / pdMS_TO_TICKS (freertos),
// IRAM_ATTR (esp_hw_support/include/esp_attr.h).
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "console_uart.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fs_info.h"

// ---- time --------------------------------------------------------------------------------------
// micros: low 32 bits of esp_timer_get_time(); in IRAM because an ISR may call it (CaptureRecorder,
// gate B4). No division.
extern "C" IRAM_ATTR unsigned long micros(void) {
  return static_cast<unsigned long>(esp_timer_get_time());
}

// millis: low 32 bits of esp_timer_get_time() / 1000. Task context (64-bit division).
extern "C" unsigned long millis(void) {
  return static_cast<unsigned long>(esp_timer_get_time() / 1000);
}

extern "C" void delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

// ---- Serial ------------------------------------------------------------------------------------
// BEGIN SgCompatSerial
class SgCompatSerial {
 public:
  size_t write(const uint8_t* bytes, size_t n);
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void flush();
};
// END SgCompatSerial

SgCompatSerial Serial;

size_t SgCompatSerial::write(const uint8_t* bytes, size_t n) {
  consoleWrite(bytes, n);
  return n;
}

// Formats into 128 bytes (a longer text is cut), then one consoleWrite.
size_t SgCompatSerial::printf(const char* fmt, ...) {
  char buf[128];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n <= 0) return 0;
  const size_t len = (static_cast<size_t>(n) < sizeof buf) ? static_cast<size_t>(n) : sizeof buf - 1;
  consoleWrite(buf, len);
  return len;
}

void SgCompatSerial::flush() { consoleFlush(); }

// ---- LittleFS ----------------------------------------------------------------------------------
// BEGIN SgCompatLittleFS
class SgCompatLittleFS {
 public:
  const char* mountpoint();
  size_t totalBytes();
  size_t usedBytes();
};
// END SgCompatLittleFS

SgCompatLittleFS LittleFS;

const char* SgCompatLittleFS::mountpoint() { return fsMountpoint(); }
size_t SgCompatLittleFS::totalBytes() { return fsTotalBytes(); }
size_t SgCompatLittleFS::usedBytes() { return fsUsedBytes(); }

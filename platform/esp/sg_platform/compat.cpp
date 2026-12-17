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
#include "driver/gpio.h"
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

// ---- GPIO (gate B4: lib/ckp_capture/CaptureRecorder.cpp) -----------------------------------------
// APIs checked against ESP-IDF v6.0.2 components/esp_driver_gpio/include/driver/gpio.h: gpio_config
// (:60), gpio_set_intr_type (:84), gpio_get_level (:144; in IRAM with CONFIG_GPIO_CTRL_FUNC_IN_IRAM,
// esp_driver_gpio/linker.lf), gpio_isr_handler_add / remove (:377, :389; the handler's interrupt is
// enabled on the core of the ISR service, gpio.c:572), gpio_isr_t (:30). The ISR service itself is
// installed by platformBegin() on core 0, without the IRAM flag (D15: diagnostic input).
// BEGIN SgCompatGpioConst
constexpr uint8_t INPUT = 0x01;
constexpr int CHANGE = 0x03;
// END SgCompatGpioConst

namespace {
// The Arduino handler takes no argument; the service's handler takes one: the Arduino handler is
// that argument. IRAM: it runs in the GPIO interrupt.
IRAM_ATTR void sgGpioTrampoline(void* arg) { reinterpret_cast<void (*)(void)>(arg)(); }
}  // namespace

void pinMode(uint8_t pin, uint8_t mode) {
  const uint64_t mask = 1ULL << pin;   // the pin argument as a gpio_config bit mask
  gpio_config_t c = {};
  c.pin_bit_mask = mask;
  c.mode = (mode == INPUT) ? GPIO_MODE_INPUT : GPIO_MODE_DISABLE;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  (void)gpio_config(&c);
}

IRAM_ATTR int digitalRead(uint8_t pin) { return gpio_get_level(static_cast<gpio_num_t>(pin)); }

int digitalPinToInterrupt(uint8_t pin) { return pin; }

void attachInterrupt(uint8_t pin, void (*handler)(void), int mode) {
  if (handler == nullptr || mode != CHANGE) return;
  const gpio_num_t g = static_cast<gpio_num_t>(pin);
  if (gpio_set_intr_type(g, GPIO_INTR_ANYEDGE) != ESP_OK) return;
  (void)gpio_isr_handler_add(g, sgGpioTrampoline, reinterpret_cast<void*>(handler));
}

void detachInterrupt(uint8_t pin) {
  const gpio_num_t g = static_cast<gpio_num_t>(pin);
  (void)gpio_isr_handler_remove(g);
  (void)gpio_set_intr_type(g, GPIO_INTR_DISABLE);
}

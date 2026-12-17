// platform/esp/arduino_compat/Arduino.h - the closed compatibility table of plan 21 §6.4 (D3).
//
// Lets five shared files compile unchanged for the ESP-IDF image. NOT a component: its directory
// is a PRIVATE include of the sg_app wrapper only (I7). New code never includes this file
// (row D.8). Each name carries a "COMPAT:<file>" tag naming the shared file that needs it; a name
// is added only by an architect ruling that adds a row to the table. The bodies are
// platform/esp/sg_platform/compat.cpp, which repeats the class below token for token (row D.8
// compares them). Deleted when the S3 moves to ESP-IDF and those files are edited.
//
// The include list is closed as well (plan 21 §6.4: exactly these six).
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif
unsigned long micros(void);  // COMPAT:src/exec_ports_esp.cpp
unsigned long millis(void);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
void delay(uint32_t ms);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
#ifdef __cplusplus
}

// BEGIN SgCompatSerial
class SgCompatSerial {
 public:
  size_t write(const uint8_t* bytes, size_t n);  // COMPAT:lib/app_host/AppHost.cpp
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));  // COMPAT:src/lv_pool_alloc.cpp
  void flush();  // COMPAT:src/lv_pool_alloc.cpp
};
// END SgCompatSerial
extern SgCompatSerial Serial;

// Gate B4 (plan 21 §6.4): the GPIO names of lib/ckp_capture/CaptureRecorder.cpp. Values of the two
// constants as arduino-esp32 3.3.13 (esp32-hal-gpio.h); compat.cpp repeats the block.
// BEGIN SgCompatGpioConst
constexpr uint8_t INPUT = 0x01;  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
constexpr int CHANGE = 0x03;  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
// END SgCompatGpioConst
void pinMode(uint8_t pin, uint8_t mode);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
int digitalRead(uint8_t pin);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
int digitalPinToInterrupt(uint8_t pin);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
void attachInterrupt(uint8_t pin, void (*handler)(void), int mode);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
void detachInterrupt(uint8_t pin);  // COMPAT:lib/ckp_capture/CaptureRecorder.cpp
#endif

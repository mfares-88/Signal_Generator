// platform/esp/sg_platform/serial_cli_uart.cpp - the serial CLI transport over the console UART
// (plan 21 §6.4, D4): implements lib/ui_lvgl/serial_cli.h, the IDF twin of
// lib/ui_lvgl/serial_cli.cpp. The parser is core/app_core/Dispatch.cpp, the Host tables are
// lib/app_host/AppHost.cpp (replies through Serial.write = consoleWrite), as on the S3.
//
// app::SerialIo: ready = the console driver is installed (platformBegin); available = bytes in the
// driver's RX ring plus the held byte; peek holds one byte; read takes the held byte first;
// nowMs = esp_timer; sleepMs = vTaskDelay. Main task only (the one task that runs the CLI).
#include "serial_cli.h"

#include <stdint.h>

#include "AppHost.h"
#include "app_core/Dispatch.h"
#include "console_uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

app::SerialSession s_session;

// One byte taken from the driver by peek and not read yet (main task only).
int s_held = -1;

bool ioReady(void*) { return consoleReady(); }

int ioAvailable(void*) {
  return static_cast<int>(consoleAvailable()) + (s_held >= 0 ? 1 : 0);
}

int ioPeek(void*) {
  if (s_held >= 0) return s_held;
  uint8_t b = 0;
  if (consoleRead(&b, 1, 0) != 1) return -1;
  s_held = b;
  return s_held;
}

int ioRead(void*) {
  if (s_held >= 0) {
    const int b = s_held;
    s_held = -1;
    return b;
  }
  uint8_t b = 0;
  return consoleRead(&b, 1, 0) == 1 ? static_cast<int>(b) : -1;
}

uint32_t ioNowMs(void*) { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

void ioSleepMs(void*, uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

const app::SerialIo kIo = {nullptr, &ioReady, &ioAvailable, &ioPeek, &ioRead, &ioNowMs, &ioSleepMs};

}  // namespace

void serialCliBegin() { app::serialBegin(&s_session); }

int serialCliPoll() { return app::serialPoll(&s_session, kIo, appHostSerial()); }

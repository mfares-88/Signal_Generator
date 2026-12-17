// platform/esp/sg_platform/platform.cpp - see platform.h.
#include "platform.h"

#include "console_uart.h"
#include "core_run.h"
#include "driver/gpio.h"
#include "esp_err.h"

#include <stdio.h>
#include <string.h>

namespace {

constexpr int kDriverCore = 0;           // every driver interrupt but the pulse timer's (D8, I10)
constexpr uint32_t kSetupStack = 4096;   // bytes; the set-up task only calls the driver install

constexpr int kGpioIsrFlags = 0;      // no IRAM flag: the capture input is diagnostic (D15)

struct SetupResult {
  bool console;
  esp_err_t gpio_isr;
};

// Written once by platformBegin() (main task, after the core-0 job has ended); read after.
bool s_gpio_isr_ready = false;

void setupOnCore0(void* p) {
  SetupResult* r = static_cast<SetupResult*>(p);
  r->console = consoleInstall();
  // The GPIO ISR service (gate B4): its interrupt is allocated on this core (0), and every
  // gpio_isr_handler_add enables its pin on that core (gpio.c:572), so the capture interrupt never
  // lands on core 1 (I10).
  r->gpio_isr = gpio_install_isr_service(kGpioIsrFlags);
}

}  // namespace

bool platformBegin() {
  SetupResult r{false, ESP_FAIL};
  if (!runOnCore(kDriverCore, setupOnCore0, &r, kSetupStack)) return false;
  s_gpio_isr_ready = (r.gpio_isr == ESP_OK);
  if (!s_gpio_isr_ready) {
    // Said once, here: CAPTURE then records no edges (compat attachInterrupt says so per attempt).
    char line[96];
    const int n = snprintf(line, sizeof line, "[platform] gpio isr service failed: %s\r\n",
                           esp_err_to_name(r.gpio_isr));
    if (n > 0) consoleWrite(line, strnlen(line, sizeof line));
  }
  return r.console;
}

bool platformGpioIsrReady() { return s_gpio_isr_ready; }

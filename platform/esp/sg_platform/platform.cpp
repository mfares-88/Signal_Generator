// platform/esp/sg_platform/platform.cpp - see platform.h.
#include "platform.h"

#include "console_uart.h"
#include "core_run.h"
#include "driver/gpio.h"

namespace {

constexpr int kDriverCore = 0;           // every driver interrupt but the pulse timer's (D8, I10)
constexpr uint32_t kSetupStack = 4096;   // bytes; the set-up task only calls the driver install

constexpr int kGpioIsrFlags = 0;      // no IRAM flag: the capture input is diagnostic (D15)

struct SetupResult {
  bool console;
  bool gpio_isr;
};

void setupOnCore0(void* p) {
  SetupResult* r = static_cast<SetupResult*>(p);
  r->console = consoleInstall();
  // The GPIO ISR service (gate B4): its interrupt is allocated on this core (0), and every
  // gpio_isr_handler_add enables its pin on that core (gpio.c:572), so the capture interrupt never
  // lands on core 1 (I10).
  r->gpio_isr = gpio_install_isr_service(kGpioIsrFlags) == ESP_OK;
}

}  // namespace

bool platformBegin() {
  SetupResult r{false, false};
  if (!runOnCore(kDriverCore, setupOnCore0, &r, kSetupStack)) return false;
  return r.console;
}

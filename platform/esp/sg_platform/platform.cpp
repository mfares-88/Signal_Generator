// platform/esp/sg_platform/platform.cpp - see platform.h.
#include "platform.h"

#include "console_uart.h"
#include "core_run.h"

namespace {

constexpr int kDriverCore = 0;           // every driver interrupt but the pulse timer's (D8, I10)
constexpr uint32_t kSetupStack = 4096;   // bytes; the set-up task only calls the driver install

struct SetupResult {
  bool console;
};

void setupOnCore0(void* p) {
  SetupResult* r = static_cast<SetupResult*>(p);
  r->console = consoleInstall();
}

}  // namespace

bool platformBegin() {
  SetupResult r{false};
  if (!runOnCore(kDriverCore, setupOnCore0, &r, kSetupStack)) return false;
  return r.console;
}

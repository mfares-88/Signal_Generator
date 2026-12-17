// idf/main/app_main.cpp - composition root of the ESP-IDF image (cycle 21, plan 21 §6.5).
// Gate B2: platform start, boot banner and the board's UI runtime (no screens; it proves the display
// path links). Gate B3 completes the twin of src/main.cpp.
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "ConsoleLog.h"
#include "EspClock.h"
#include "board.h"
#include "esp_heap_caps.h"
#include "platform.h"

static ConsoleLog gLog;
static EspClock gClock;

static void logText(const char* text) { gLog.write(text, strlen(text)); }

extern "C" void app_main(void) {
  (void)platformBegin();
  logText("\n[boot] === Signal Generator (");
  logText(board::caps().name);
  logText(") ===\r\n");
  (void)gClock.nowMs();
  const bool ui = board::uiRuntimeStart();
  for (;;) {
    if (ui && board::uiRuntimeLock(20)) {
      board::uiRuntimePump();
      board::uiRuntimeUnlock();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// boards/waveshare_p4_10in/bench_board.cpp - the board's bench task (plan 21 §6.3, §6.5, D18;
// rows B-P4.8, B-P4.10). Compiled only with CONFIG_SG_BENCH (CMakeLists.txt). uiRuntimeStart()
// creates the task after its true return; the failure exits never create it (row B-P4.F).
//
// Task sgbench: core 0, priority 1, 4,096 B. Every 10 s `[bench] board stk_lvgl=<n> stk_bench=<n>`
// (taskLVGL is esp_lvgl_port's task, found by name); 20 s after start p4RotationSet(the other
// landscape direction) and `[bench] rot=<n> applied_ms=<n> ok=<0|1>`. It holds no lock when it
// calls the setter (the setter takes and releases the port lock itself).
//
// APIs checked against ESP-IDF v6.0.2: xTaskCreatePinnedToCore, xTaskGetHandle
// (INCLUDE_xTaskGetHandle 1, freertos/config/include/freertos/FreeRTOSConfig.h:216),
// uxTaskGetStackHighWaterMark (bytes), esp_timer_get_time.
#include "p4_bench.h"
#include "p4_rotation.h"

#include <stdio.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr int kCore = 0;
constexpr UBaseType_t kPriority = 1;
constexpr uint32_t kStack = 4096;
constexpr uint32_t kStkPeriodMs = 10000;
constexpr uint32_t kRotAfterMs = 20000;
constexpr uint32_t kTickMs = 500;

uint32_t nowMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

void benchTask(void*) {
  const uint32_t t0 = nowMs();
  uint32_t next_stk = t0 + kStkPeriodMs;
  bool rotated = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kTickMs));
    const uint32_t now = nowMs();
    if (static_cast<int32_t>(now - next_stk) >= 0) {
      next_stk += kStkPeriodMs;
      TaskHandle_t lvgl = xTaskGetHandle("taskLVGL");
      printf("[bench] board stk_lvgl=%u stk_bench=%u\n",
             static_cast<unsigned>(lvgl != nullptr ? uxTaskGetStackHighWaterMark(lvgl) : 0),
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
      fflush(stdout);
    }
    if (!rotated && now - t0 >= kRotAfterMs) {
      rotated = true;
      const uint16_t to = p4RotationGet() == 90 ? 270 : 90;
      const uint32_t a = nowMs();
      const bool ok = p4RotationSet(to);
      printf("[bench] rot=%u applied_ms=%u ok=%d\n", static_cast<unsigned>(to),
             static_cast<unsigned>(nowMs() - a), ok ? 1 : 0);
      fflush(stdout);
    }
  }
}

}  // namespace

bool p4BenchStart() {
  return xTaskCreatePinnedToCore(benchTask, "sgbench", kStack, nullptr, kPriority, nullptr, kCore) == pdPASS;
}

// idf/main/bench.cpp - see bench.h (plan 21 §6.5, D18; rows B-P4.2..B-P4.10).
//
// APIs checked against ESP-IDF v6.0.2: esp_reset_reason (esp_system/include/esp_system.h:85),
// esp_intr_dump (esp_hw_support/include/esp_intr_alloc.h:401), esp_ptr_internal
// (esp_hw_support/include/esp_memory_utils.h:289), gpio_config / gpio_set_level / gpio_get_level
// (esp_driver_gpio/include/driver/gpio.h), heap_caps_get_free_size / get_minimum_free_size,
// uxTaskGetStackHighWaterMark (bytes on ESP-IDF, StackType_t is uint8_t).
#include "bench.h"

#include <stdio.h>
#include <string.h>

#include "AppBus.h"
#include "GenLog.h"
#include "board.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_intr_alloc.h"
#include "esp_memory_utils.h"
#include "esp_system.h"
#include "esp_timer.h"

namespace bench {
namespace {

constexpr uint32_t kLow = 0;
constexpr uint32_t kHigh = 1;
constexpr uint32_t kSettleMs = 1;
constexpr uint32_t kLivePeriodMs = 1000;
constexpr uint32_t kMemPeriodMs = 10000;
constexpr uint32_t kIntrAfterMs = 5000;

ports::ILog* s_log = nullptr;
ports::IPulseEngine* s_engine = nullptr;
TaskHandle_t s_manager = nullptr;
TaskHandle_t s_main = nullptr;
uint32_t s_start_ms = 0;
uint32_t s_next_live = 0;
uint32_t s_next_mem = 0;
bool s_intr_done = false;
uint32_t s_seq = 0;
uint32_t s_loop_max_ms = 0;
uint32_t s_table_seq = 0;
uint16_t s_slots = 0;

uint32_t nowMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

const char* reasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    case ESP_RST_USB:       return "USB";
    case ESP_RST_JTAG:      return "JTAG";
    default:                return "OTHER";
  }
}

// An output that can be read back (input and output enabled), or an input; no pulls, no interrupt.
void configure(int pin, gpio_mode_t mode) {
  const uint64_t mask = 1ULL << pin;
  gpio_config_t c = {};
  c.pin_bit_mask = mask;
  c.mode = mode;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  (void)gpio_config(&c);
}

int level(int pin) { return gpio_get_level(static_cast<gpio_num_t>(pin)); }

void drive(int pin, uint32_t v) {
  (void)gpio_set_level(static_cast<gpio_num_t>(pin), v);
  vTaskDelay(pdMS_TO_TICKS(kSettleMs) > 0 ? pdMS_TO_TICKS(kSettleMs) : 1);
}

void slotsNow() {
  app::TableInfo info{};
  uint8_t none = 0;
  // cap 0: only the info is wanted; no table bytes are copied.
  (void)app_bus::readActiveTable(s_table_seq, &info, &none, 0);
  if (info.valid) {
    s_table_seq = info.seq;
    s_slots = info.slot_count;
  }
}

}  // namespace

void resetReason(ports::ILog* log) {
  const esp_reset_reason_t r = esp_reset_reason();
  genLog(log, "[bench] reset reason=%d name=%s\n", static_cast<int>(r), reasonName(r));
}

void pinTest(ports::ILog* log) {
  const board::SignalPins& p = board::signalPins();
  const int outs[3] = {p.ckp_out, p.cam1_out, p.cam2_out};
  const char* names[3] = {"ckp", "cam1", "cam2"};
  if (p.capture_in >= 0) configure(p.capture_in, GPIO_MODE_INPUT);
  for (int i = 0; i < 3; ++i) {
    const int pin = outs[i];
    if (pin < 0) continue;
    configure(pin, GPIO_MODE_INPUT_OUTPUT);
    drive(pin, kLow);
    const int lo = level(pin);
    const int cap_lo = p.capture_in >= 0 ? level(p.capture_in) : -1;
    drive(pin, kHigh);
    const int hi = level(pin);
    const int cap_hi = p.capture_in >= 0 ? level(p.capture_in) : -1;
    drive(pin, kLow);
    if (i == 0) {
      genLog(log, "[bench] pin %s gpio=%d lo=%d hi=%d cap=%d cap_lo=%d cap_hi=%d\n", names[i], pin, lo,
             hi, static_cast<int>(p.capture_in), cap_lo, cap_hi);
    } else {
      genLog(log, "[bench] pin %s gpio=%d lo=%d hi=%d\n", names[i], pin, lo, hi);
    }
  }
}

BeginMark beforeBegin() {
  return BeginMark{heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_free_size(MALLOC_CAP_SPIRAM)};
}

void afterBegin(ports::ILog* log, const BeginMark& m, const void* generator) {
  const size_t psram_after = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  const long delta = static_cast<long>(m.free_psram) - static_cast<long>(psram_after);
  genLog(log, "[bench] isr_data gen_internal=%d psram_delta_begin=%ld free_internal_before_begin=%u\n",
         esp_ptr_internal(generator) ? 1 : 0, delta, static_cast<unsigned>(m.free_internal));
}

void start(ports::ILog* log, ports::IPulseEngine* engine, TaskHandle_t manager) {
  s_log = log;
  s_engine = engine;
  s_manager = manager;
  s_main = xTaskGetCurrentTaskHandle();
  s_start_ms = nowMs();
  s_next_live = s_start_ms + kLivePeriodMs;
  s_next_mem = s_start_ms + kMemPeriodMs;
}

void loopTick(uint32_t pass_ms) {
  if (s_log == nullptr) return;
  if (pass_ms > s_loop_max_ms) s_loop_max_ms = pass_ms;
  const uint32_t now = nowMs();
  if (!s_intr_done && now - s_start_ms >= kIntrAfterMs) {
    s_intr_done = true;
    genLog(s_log, "[bench] intr\n");
    fflush(stdout);
    (void)esp_intr_dump(stdout);
    fflush(stdout);
  }
  if (static_cast<int32_t>(now - s_next_live) >= 0) {
    s_next_live += kLivePeriodMs;
    app::Live lv{};
    app_bus::readLive(&lv);
    slotsNow();
    genLog(s_log, "[bench] live n=%u rpm_now=%u edge=%u cycle_us=%u cyc_start_us=%u slots=%u\n",
           static_cast<unsigned>(++s_seq), static_cast<unsigned>(lv.rpm_now),
           static_cast<unsigned>(lv.edge), static_cast<unsigned>(lv.cycle_us),
           static_cast<unsigned>(s_engine != nullptr ? s_engine->cycleStartUs() : 0),
           static_cast<unsigned>(s_slots));
  }
  if (static_cast<int32_t>(now - s_next_mem) >= 0) {
    s_next_mem += kMemPeriodMs;
    genLog(s_log, "[bench] mem free_internal=%u min_internal=%u free_psram=%u stk_main=%u stk_mgr=%u loop_max_ms=%u\n",
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
           static_cast<unsigned>(uxTaskGetStackHighWaterMark(s_main)),
           static_cast<unsigned>(s_manager != nullptr ? uxTaskGetStackHighWaterMark(s_manager) : 0),
           static_cast<unsigned>(s_loop_max_ms));
    s_loop_max_ms = 0;
  }
}

}  // namespace bench

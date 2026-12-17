// lv_pool_alloc.cpp - LVGL's memory pool from the heap (plan 19 rev 3, D1b, ruling D1b-R1).
//
// include/lv_conf.h selects this allocator through LV_MEM_POOL_ALLOC when BOARD_HAS_PSRAM is
// defined, so lv_mem_init() (inside lv_init(), called once from setup()) takes its
// LV_MEM_SIZE pool here instead of from a static array in internal .bss. PSRAM first; internal
// RAM only if PSRAM gives nothing. The block is never freed (LVGL keeps it for the whole run).
// Task context only (setup()); no interrupt path calls this file or touches the pool.
//
// APIs checked against the Arduino-ESP32 3.3.13 libraries (ESP-IDF release/v5.5,
// framework-arduinoespressif32-libs/esp32s3/include/heap/include/esp_heap_caps.h):
// heap_caps_malloc(size_t, uint32_t), MALLOC_CAP_SPIRAM, MALLOC_CAP_INTERNAL, MALLOC_CAP_8BIT.
// LVGL 9.2.2 src/stdlib/builtin/lv_mem_core_builtin.c: lv_tlsf_create_with_pool(
// (void *)LV_MEM_POOL_ALLOC(LV_MEM_SIZE), LV_MEM_SIZE), called once.

#include "lv_pool_alloc.h"

#include <Arduino.h>
#include <stdlib.h>

#include "esp_heap_caps.h"

namespace {
int    s_where = 0;   // 0 = not called yet, 1 = PSRAM, 2 = internal RAM
size_t s_bytes = 0;   // the size LVGL asked for
}  // namespace

extern "C" void* sg_lv_pool_alloc(size_t size) {
  s_bytes = size;
  void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p != nullptr) {
    s_where = 1;
    return p;
  }
  p = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (p != nullptr) {
    s_where = 2;
    return p;
  }
  // LVGL cannot start without its pool and has no failure path for it: say so once, then stop.
  Serial.printf("[boot] lvgl pool: no memory for %u bytes (psram, internal); abort\n",
                (unsigned)size);
  Serial.flush();
  abort();
}

extern "C" int sg_lv_pool_where(void) { return s_where; }

extern "C" size_t sg_lv_pool_bytes(void) { return s_bytes; }

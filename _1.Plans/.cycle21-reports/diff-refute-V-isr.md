# Gate V diff refute - lens isr-timing

Diff: `git diff c21-base..HEAD -- idf platform boards ports` (HEAD 90e02cc). Read-only review; turn-limited.

## Counts
critical 0, major 0, minor 1. Several items unchecked (listed at the end).

## Findings

### F1 (minor) GPIO ISR service failure is discarded; capture then gets no interrupts and nothing says so
- where: platform/esp/sg_platform/platform.cpp:26 and :34
- scenario: `gpio_install_isr_service` fails (for example no free level-1 interrupt on core 0, or
  ESP_ERR_NO_MEM). `r.gpio_isr` is set false, but `platformBegin()` returns only `r.console`, so nothing
  logs it. A later `captureStart` -> `attachInterrupt` (compat.cpp:117-122) ignores the
  ESP_ERR_INVALID_STATE that `gpio_isr_handler_add` returns (gpio.c:564). The capture runs with no
  edges, and the logs show no cause.
- evidence: read platform.cpp, compat.cpp, IDF v6.0.2 esp_driver_gpio/src/gpio.c:535-572. It does not
  break timing, but the D15 diagnostic input can fail without any message.

## Verified, no finding
- IRAM placement (normal image map idf/build/waveshare_p4_10in/siggen.map + objdump of the ISR range):
  onAlarm 0x4ff02abe, dedic_gpio_bundle_write 0x4ff02e0a (.iram1.0), esp_timer_get_time /
  esp_timer_impl_get_time 0x4ff01ff2, sgGpioTrampoline 0x4ff02aaa (2 B tail jump), micros 0x4ff02aac,
  digitalRead 0x4ff02aba, gpio_get_level 0x4ff0441e, CaptureRecorder onEdge 0x4ff02b3a. objdump: onAlarm
  calls only dedic_gpio_bundle_write and esp_timer_get_time. onEdge calls only micros and digitalRead.
  No libgcc calls.
- Generated sdkconfig: GPTIMER_ISR_CACHE_SAFE=y, GPTIMER_OBJ_CACHE_SAFE=y, GPTIMER_ISR_HANDLER_IN_IRAM=y,
  UART_ISR_IN_IRAM=y, GPIO_CTRL_FUNC_IN_IRAM=y, ESP_MAIN_TASK_AFFINITY_CPU1, ESP_TIMER ISR and task on
  CPU0, SPIRAM_XIP_FROM_PSRAM off, no BSS in PSRAM.
- ISR data: gGen is static .bss (internal). The playback buffer is heap_caps_malloc INTERNAL. The dedic
  bundle uses MALLOC_CAP_DEFAULT, and on P4 the L2MEM high-priority caps include DEFAULT while SPIRAM has
  DEFAULT only at low priority (heap/port/esp32p4/memory_layout.c). So the bundle is internal unless
  internal RAM is exhausted, and the bench `psram_delta_begin` line would show that.
- Core split: the generator is begun from the main task (core 1), and the gptimer interrupt is allocated at
  register_event_callbacks on core 1. begin() checks isr_core == home core and fails closed.
  UART: uart_driver_install runs in runOnCore(0). GPIO ISR service: installed in runOnCore(0); IDF sets
  isr_core_id from that core, and handler_add enables the pin on esp_intr_get_cpu(service) (gpio.c:572).
  DSI bridge and DW_GDMA (esp_lcd_new_panel_dpi), DMA2D pool (esp_lcd_dpi_panel_enable_dma2d ->
  dma2d_acquire_pool) and the I2C master bus (i2c_new_master_bus) are all allocated inside hwStart, which
  runs through runOnCore(0). The rest of the main-task code allocates no interrupt: lvgl_port_add_disp_dsi
  only registers callbacks, LEDC has no fade ISR, touch INT is not connected, and the esp_timer tick is core 0.
- Flash write while the GPIO service (no IRAM flag) is installed: spi_flash cache_utils.c calls
  esp_intr_noniram_disable on both CPUs (the other CPU through the IPC task, not IPC-ISR). The capture
  interrupt is masked during the write, so it cannot reach flash. The cache-safe gptimer keeps running
  on core 1.
- app_main order: the start hold is the LVGL port lock only (D7). execBoot (output start) runs while the
  main task holds it. The output path takes no LVGL lock, and ui_update_* use the s_ui_mux critical
  section, so there is no deadlock and the order does not change the output.
- bench.cpp: all statics belong to the main task. The ISR-shared reads go through readLive and
  cycleStartUs, which are aligned 32-bit words. bench_board's NVS write from core 0 is the intended
  B-P4.7 flash-write-during-output case.

## Not checked (turn limit)
- idf/tools/bench_cycle.py estimator arithmetic and its selftest cases (§6.8)
- Whether siggen.map is from HEAD 90e02cc (not compared by timestamp/hash). Bench image map not inspected.
- What CaptureRecorder.cpp onEdge reads (it is non-IRAM-service, so flash safety does not depend on it)
- Timing, jitter, and the behaviour during flash writes: hardware-deferred (H-P4.*, B-P4.7)

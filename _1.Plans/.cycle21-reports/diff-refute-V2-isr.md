# diff-refute-V2-isr (lens isr-timing, code paths only) - DONE
Worktree HEAD 0a7ec32, range 90e02cc..9b4c028. Read-only; no builds.
Note: the task path lib/capture/CaptureRecorder.cpp does not exist; the file is lib/ckp_capture/CaptureRecorder.cpp.

## Findings
None critical, none major. One minor.

### minor (plausible, not verified on target)
where:    platform/esp/sg_platform/compat.cpp attachInterrupt (9b4c028)
scenario: gpio_set_intr_type() returns ESP_OK and gpio_isr_handler_add() then fails: the pin keeps
          type ANYEDGE with no handler. Not an interrupt storm: gpio_set_intr_type alone does not
          enable the pin interrupt (gpio_isr_handler_add does, per the comment at platform.cpp:31),
          and gpio_isr_loop (gpio.c:486-504) skips a NULL fn and clears the status. So harmless;
          noted only because the failure path does not restore GPIO_INTR_DISABLE.
evidence: read gpio.c gpio_isr_loop/gpio_intr_service; did not run.

## Item 1: new code reachable from interrupt context or cache-off?
No. Every added line in compat.cpp (Serial.printf heap path, attachInterrupt print, pinMode/detachInterrupt
GPIO_IS_VALID_GPIO guard), platform.cpp (gpio_install_isr_service result, snprintf print, s_gpio_isr_ready)
and platform.h (platformGpioIsrReady) runs from task context: callers are Executor::captureStart via
exec_ports_esp capStart (task), platformBegin (main task), and Serial.printf callers
(lib/wifi_link, boards/jc4827w543/display, src/lv_pool_alloc: grep shows no IRAM_ATTR or ISR in them;
wifi_link's portENTER_CRITICAL sections at lines 1007-1028 contain no Serial call).
The only IRAM_ATTR functions in src/lib/platform/boards besides compat.cpp are TableCkpGenerator::onAlarm
and CaptureRecorder::onEdge; neither calls Serial.printf, attachInterrupt or platformGpioIsrReady.
display_waveshare_p4_10in.cpp diff: comment, kPortCheckBytes constant, one compare in uiRuntimeStart,
comment on uiRuntimeLock; task context only (core-0 task via runOnCore).
consoleWrite -> uart_write_bytes with a 4096-byte TX ring (console_uart.cpp:17-18); the new 60-byte
attachInterrupt line and the 128+ byte printf cannot block on a non-full ring; no lock held at the call sites.
printf: malloc/free in task context only; va_copy/va_end balanced on all four paths (n<=0, short, big, malloc-fail).

## Item 2: compat.cpp after 9b4c028
- micros (line 29) `extern "C" IRAM_ATTR`, digitalRead (line 140) IRAM_ATTR, sgGpioTrampoline (125) IRAM_ATTR: unchanged.
- Build map idf/build/waveshare_p4_10in/siggen.map (contains attachInterrupt and platformGpioIsrReady, so it
  is from the 9b4c028 tree; build-runner owns the map claim): micros 0x4ff02aac, digitalRead 0x4ff02aba,
  esp_timer_impl_get_time 0x4ff01ff2, gpio_get_level 0x4ff0441e (all L2 IRAM range 0x4ff...);
  attachInterrupt 0x4000f41c and SgCompatSerial::printf 0x4000f2f4 are in flash, as intended.
- sdkconfig.h: CONFIG_GPIO_CTRL_FUNC_IN_IRAM=1, CONFIG_ESP_TIMER_IN_IRAM=1, ESP_TIMER_IMPL_SYSTIMER.
  linker.lf places gpio_get_level (noflash) under GPIO_CTRL_FUNC_IN_IRAM; esp_timer_get_time is an alias of
  esp_timer_impl_get_time (ESP_TIMER_IRAM_ATTR) in esp_timer_impl_systimer.c:68-75.
- Hence neither printing nor the printf heap path is reached from interrupt context.

## Item 3: CaptureRecorder.cpp onEdge (lib/ckp_capture/CaptureRecorder.cpp:47-60)
- IRAM_ATTR; map shows .iram1.0 0x74 bytes at 0x4ff02b3a. Reads: g_cap.armed/edges/pin, micros(), digitalRead()
  -> gpio_get_level. All IRAM as above. g_cap (5 KiB timestamps/levels) is static .bss in L2 RAM, not flash.
  No printf, malloc, lock, or virtual call. Bounded: one store of 4+1 bytes, edges capped at kMaxEdges=1024.
- Service ISR gpio_intr_service/gpio_isr_loop are IRAM_ATTR (gpio.c:486,511); gpio_install_isr_service is
  called with flags 0 (platform.cpp:17), i.e. no ESP_INTR_FLAG_IRAM: the interrupt is masked while the
  flash cache is off (flash writes), edges in that window are delayed, not handled from flash. This is the
  stated D15 trade (diagnostic input) and not changed by this diff.
- Pre-existing, outside this diff, not findings: captureStop detaches while an ISR may be in flight;
  g_cap.edges/armed are volatile with no atomic RMW but single writer (ISR) after arm.

## Commands run
- git diff 90e02cc..9b4c028 -- (4 files): ok
- grep / sed on CaptureRecorder.cpp, compat.cpp, platform.cpp, console_uart.cpp, wifi_link.cpp: ok
- grep of idf/build/waveshare_p4_10in/config/sdkconfig.h and siggen.map; grep of ESP-IDF v6.0.2 gpio.c, linker.lf, esp_timer_impl_systimer.c: ok
- One accidental filesystem-wide `find` was started in background (read-only, no effect).
- Hardware-deferred: actual interrupt latency / masked-during-flash behaviour (needs PicoScope).

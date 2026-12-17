# Plan refute, lens isr-timing: `_1.Plans/21.P4-IDF-Port_plan.md` rev 1

Reviewer: refuter, lens `isr-timing`. Read-only review; IDF sources at `~/esp/esp-idf-v6.0.2`.
Totals: critical 0, major 3, minor 3. Items not checked are listed at the end.

## Findings

### R-IT1 (major): D12 applies only half of the Phase 2 fix; the timer ISR shares core 1 and its priority level with display interrupts
severity: major
where:    plan §4 D12, D8, §6.3 (`uiRuntimeStart`); `lib/ckp_gen/TableCkpGenerator.cpp:208-211`
scenario: The master plan (`11.Master-Execution_plan.md:294-295, 438`) defines the I2 fix as "a cache-safe
          GPTimer ISR **at a fixed priority**". D12 only turns on `GPTIMER_ISR_CACHE_SAFE`.
          `timer_cfg.intr_priority` is never set (TableCkpGenerator.cpp:208-211), so the alarm interrupt
          gets the default LOWMED level (gptimer.c, `isr_flags |= 1 << intr_priority` only when it is
          non-zero). I1 forbids editing that file, and the plan has no other way to set the priority.
          D8 also runs `uiRuntimeStart()` and `consoleBegin()` from the main task on core 1. Those calls
          allocate their interrupts on the calling core:
          - the DSI bridge ISR (`esp_lcd/dsi/esp_lcd_panel_dpi.c:273-277`, `ESP_INTR_FLAG_LOWMED`, no core
            argument; UNDERRUN always on, VSYNC when `on_refresh_done` is registered);
          - the DMA2D channel ISRs (`esp_driver_dma/src/dma2d.c`, LOWMED, allocated at pool acquire; that
            this happens on core 1 is plausible, not verified);
          - the I2C touch and UART0 driver ISRs.
          All of them run at the same level as `onAlarm`, on the same core, and do not nest. With 18.5 µs
          slots (densest built-in at 6000 RPM), one partial-mode flush can raise a DMA2D completion
          interrupt. 25 strips of 32 lines per frame at about 28 fps gives several hundred of these per
          second on the ISR core. The result is the same hold-off class as I2 (14-38 µs slips), possibly
          worse. The plan nevertheless calls D12 "the master plan's Phase 2 fix (limits I2, S2)".
          Before H-P4.2, no row detects this (see R-IT2). If H-P4.2 fails, no cut is defined except C-CS,
          and C-CS removes the S2 fix.
evidence: Read TableCkpGenerator.cpp:208-253; `esp_driver_gptimer/src/gptimer.c` register_event_callbacks
          (the isr_flags block); esp_lcd_panel_dpi.c:260-285; dma2d.c intr_flags (LOWMED) and
          `esp_intr_alloc_intrstatus` calls; i2c_master.c:1149-1152. Core placement of DMA2D: plausible.
          ISR latency: hardware-only.
fix:      State in D12 that the priority half is not applied in this slice, and remove "fixes I2" from
          the claim. Then either create the display and UART interrupts on core 0, by running
          `uiRuntimeStart`/`lvgl_port_init`/panel creation from a core-0 context or giving the board
          `intr_priority` fields where the driver config allows it, or record H-P4.2 as expected-FAIL
          with this cause. Also add a cut or a slice-2 item for the timer priority, which is a
          board-contract and `ckp_gen` change.

### R-IT2 (major): Bench rows B-P4.6 and B-P4.7 cannot detect a late, lost or merged alarm, and the minimum-period rule is never checked on the P4
severity: major
where:    plan §8.5 B-P4.6, B-P4.7; `lib/ckp_gen/SlotPeriod.h:76-82`
scenario: SlotPeriod.h:77-81 lets the engine program 741 ticks (18.5 µs) only under the rule "ISR cost
          <= half this period". That cost was measured on the S3. On the P4, B-P4.6 records ISRCOST as
          "Recorded, not pass/fail". The densest built-in at 6000 RPM is still reachable and is used by
          B-P4.7.
          B-P4.7 passes on "0 resets, 0 crash lines, stall=0, edge moves, stalled=0". The stall detector
          is a progress token (TableCkpGenerator.cpp:640-654), so it only sees a fully stopped counter.
          Suppose the ISR on core 1 is held off longer than one period (R-IT1). The auto-reload timer
          keeps counting, the pending alarm interrupt is serviced once for two expiries, one slot byte is
          never emitted, and the pattern shifts. The edge counter still moves, so B-P4.7 passes.
          `[bench] live cycle_us` would show the extra slot time, but B-P4.7 does not compare it with
          the expected cycle.
evidence: Read SlotPeriod.h, the healthPoll/stall_detect inputs, `Executor.cpp:431-464` (ISRCOST) and the
          plan §8.5. The merge-on-latency behaviour of the auto-reload alarm interrupt is plausible
          (standard level-interrupt behaviour; not run).
fix:      Make the ISRCOST result at the densest built-in a pass/fail row with the existing rule
          (`cost_ns` <= 9,250). In B-P4.7, require each `cycle_us` sample to fall within a stated
          tolerance of 60e6*deg/(360*rpm) µs. The 18.5 µs claim itself stays hardware-deferred (H-P4.2).

### R-IT3 (major): B-P4.6 cannot resolve its own ±0.25-tick decision at the 60-2 settings
severity: major
where:    plan §8.5 B-P4.6; §4 D11; §15 A9
scenario: `cycle_us` is the difference of two `esp_timer_get_time()` reads in the wrap ISR
          (TableCkpGenerator.cpp:775-777). The systimer runs at 16 MHz and is converted to whole µs
          (`esp_hw_support/port/esp32p4/systimer.c:18-21`, ticks/16), so each sample is quantized to
          1 µs. The formula `cycle_us*40/slot_count - per` then has a quantization step of
          40/slot_count ticks:
          - 60-2 as a 120-slot table: 0.33 tick per sample, which is coarser than the ±0.25-tick
            window;
          - the wrap ISR's entry-latency jitter (R-IT1) adds to both ends, independent of RPM.
          The row reads one sample per second (`[bench] live ... every second`) and defines no
          averaging or sample count. Two of the three settings therefore cannot decide "2 holds".
          A9's "1 tick = 0.135 %" also cannot be confirmed at the resolution the row has.
evidence: Read systimer.c (P4), `esp_timer_impl_systimer.c:68-75`, TableCkpGenerator.cpp:770-778 and the
          plan rows. The slot count of the 60-2 table is assumed to be 120 at 360 degrees; not checked.
fix:      Define the estimator as the mean over N >= 60 samples, giving a stated resolution of
          40/(slot_count*sqrt(N)) or better. Report the resolution next to the value. Drop the "2 holds"
          verdict for any setting whose resolution exceeds 0.25 tick. Keep H-P4.4 as the only
          deciding row.

### R-IT4 (minor): The map check D.5 covers three symbols; the ISR's data placement is unchecked for the bundle object
severity: minor
where:    plan §8.2 D.5, I9; `esp_driver_gpio/src/dedic_gpio.c:35, 218, 390-395`
scenario: `onAlarm` dereferences `self->_bundle` (`dedic_gpio_bundle_write` reads `bundle->out_mask` and
          `out_offset`). The bundle is `heap_caps_calloc(..., MALLOC_CAP_DEFAULT)`. With PSRAM in the
          heap, the PSRAM region also carries `MALLOC_CAP_DEFAULT` at priority 0
          (`esp_psram.c:471`). Heaps are searched in ascending size
          (`heap_caps_init.c:38-66`), so internal RAM is used first. If internal RAM is exhausted when
          `begin()` runs, the bundle silently lands in PSRAM. External-memory cache is suspended for
          every flash write on the P4 (`spi_flash/cache_utils.c:340-347` → `esp_cache_suspend_ext_mem_cache`),
          so the now cache-safe ISR would fault at the first NVS or LittleFS write.
          `GPTIMER_ISR_CACHE_SAFE` checks only `user_ctx` (`gptimer.c` `esp_ptr_internal(user_data)`).
          D.5 checks function addresses only.
          Verified safe: `gptimer_default_isr` is IRAM (GPTIMER_ISR_CACHE_SAFE selects
          `GPTIMER_ISR_HANDLER_IN_IRAM`, linker.lf). `esp_timer_impl_get_time` → `systimer_hal`
          resolves to ROM on the P4 (`esp32p4.rom.systimer.ld:17`), and `systimer_ticks_to_us` is
          noflash (`esp_hw_support/linker.lf:76`).
evidence: Code read. The failure needs internal heap exhaustion at `begin()`: plausible, not expected
          at the budgets of §11.
fix:      The bench image prints `esp_ptr_internal` for the generator object, `_bundle` and the
          playback buffer before START (board/bench territory, no shared-file edit). Row B-P4.3
          expects 1 for each.

### R-IT5 (minor): B-P4.6 "ISRCOST idle" is not executable
severity: minor
where:    plan §8.5 B-P4.6; `core/app_core/Executor.cpp:432-435`
scenario: ISRCOST refuses with `ERR ISRCOST needs running output and sweep off` unless the output
          runs, so the "idle" half of the row produces no figure.
evidence: Code read.
fix:      Say what "idle" means (UI idle with the output running at a named pattern and RPM), or drop it.

### R-IT6 (minor): A capture ISR on the generator's core adds same-level load during the loop-back row
severity: minor
where:    plan §4 D15, §8.5 B-P4.L1
scenario: The compatibility `attachInterrupt` installs the GPIO ISR service from the main task, on core
          1, without the IRAM flag. At B-P4.L1 a jumper from 28 to 31 creates a CHANGE interrupt for every
          output edge, on the same core and at the same level as `onAlarm`. The captured slot count
          then measures a perturbed generator. Behaviour during flash writes is correct (the non-IRAM
          interrupt is masked), but the capture loses edges for the length of a write.
evidence: Plausible; the compatibility implementation does not exist yet. The Arduino behaviour on the
          S3 is the same (not re-read).
fix:      Note the perturbation in the row, and do not use B-P4.L1 as timing evidence.

## Checked and found consistent (no finding)

- `SPIRAM_XIP_FROM_PSRAM` defaults to n on the P4 (`esp_psram/esp32p4/Kconfig.spiram:67-69`). The
  plan's "never set" and the D.2 grep agree. During a flash write the external-memory cache (flash and
  PSRAM) is suspended, so I9's rule "no PSRAM data in the ISR" is the right rule.
- `GPTIMER_ISR_CACHE_SAFE` is user-settable only when `SPI_FLASH_AUTO_SUSPEND` is off, which is the
  default (`spi_flash/Kconfig:85-88`), so the defaults line takes effect.
  `ESP_TIMER_IN_IRAM` defaults to y.
- `dedic_gpio_bundle_write` is declared IRAM_ATTR (`dedic_gpio.h:114`) and does no parameter checks.
  `begin()` keeps the bundle on the same core as the ISR (home-core check).
- F7: a 40 MHz request against PLL_F80M; `begin()` fails closed on any other resolution.

## Not checked (turn limit)

- Whether GPIO 28/29/30 have any P4 dedicated-GPIO or IO-MUX restriction. The pins are routed
  through the matrix; there is no evidence either way.
- `EdgePulseCapture.cpp` register selection for GPIO 31 (`GPIO_IN_REG` bit 31 compared with
  `GPIO_IN1_REG`).
- Whether esp_lvgl_port 2.7.2 registers `on_refresh_done` (VSYNC interrupt) in the D6 configuration.
- Spike `sdkconfig` values for `SPI_FLASH_AUTO_SUSPEND` and `LCD_DSI_ISR_CACHE_SAFE`.

## Verification

All reads, no builds. Timing, jitter and ISR latency are hardware-deferred (H-P4.2-H-P4.4).

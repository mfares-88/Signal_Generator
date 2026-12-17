# Plan 21 rev 1 refute: lens ownership-races (+ storage where NVS/LittleFS is touched)

Read-only review. Sources read: plan 21 rev 1, scout inventory, `lib/ui_lvgl/ui_shell.cpp`,
`ports/board.h`, `src/main.cpp`, `src/app_bus.cpp`, `lib/ckp_gen/TableCkpGenerator.cpp`,
`lib/sweep/Sweep.cpp`, `lib/storage/{NvsStore,LittleFSInit}.cpp`, spike `main.c`, esp_lvgl_port
2.7.2 (`spikes/idf_p4_waveshare10/managed_components/espressif__esp_lvgl_port/src/lvgl9/` in the
main tree), IDF v6.0.2 `esp_driver_uart`, `esp_system/Kconfig`, `soc/esp32p4/.../soc_caps.h`,
plan 20 §20.4, `tools/bench/{port.sh,serd.py}`, sysfs of the attached ACM ports.
Stopped at the turn limit; unchecked items are listed at the end.

Counts: critical 0, major 2, minor 6.

---

## Findings

### F1. UART RX bytes lost during every NVS or LittleFS flash write (new on the P4)
```
severity: major
where:    plan §4 D13, §6.4 console_uart (uart_driver_install(..., intr_alloc_flags 0)), §7.4 C-BAUD, rows B-P4.5/B-P4.7/B-P4.9
scenario: Host streams a line longer than 128 B (an NDJSON link frame, B-P4.5; a DSL source, B-P4.9) while the
          manager task commits an RPM debounce save to NVS or a LittleFS append/erase (B-P4.7 does 50 such saves).
          The UART ISR is not in IRAM, so it is masked for the whole flash operation; the 128-byte HW FIFO fills in
          1.4 ms at 921,600 baud; on RXFIFO_OVF the driver resets the FIFO (the whole FIFO is dropped). The CH343
          bridge has no flow control. The line arrives truncated; its tail is parsed as a new line. With the CLI's
          fallback (unknown text -> each letter is a legacy opcode, `S` selects a wheel and saves to NVS) a JSON
          tail can change the saved pattern. On the S3 the console is USB CDC (host-side flow control), so this is
          new on the P4. C-BAUD (115,200) does not fix it: 128 B is 11 ms, below one sector erase.
evidence: uart.c:1999-2007 (ESP_INTR_FLAG_IRAM forced off unless CONFIG_UART_ISR_IN_IRAM), uart.c:1423-1426 (OVF ->
          uart_hal_rxfifo_rst), soc_caps.h:655 (FIFO 128), platformio.ini:31-32 (S3 USB CDC), sysfs: ttyACM2 =
          1a86:55d3 (CH343). Flash write masking non-IRAM ISRs: standard IDF behaviour, not re-read here.
          The legacy-opcode consequence is from the serial-cli memory note; serial_cli.cpp was not re-read: plausible.
fix:      CONFIG_UART_ISR_IN_IRAM=y in idf/sdkconfig.defaults (D.2 checks it) and ESP_INTR_FLAG_IRAM in
          consoleBegin; add a bench row: a 1 KB NDJSON line sent while an NVS save is forced, line parsed intact.
          Change the C-BAUD trigger so that byte loss is first checked against flash activity.
```

### F2. esp_lvgl_port 2.7.2 error path: start hold released over a display whose context is freed
```
severity: major
where:    plan §6.3 uiRuntimeStart order and "False (and the lock released) when ... the buffers or the display fail"; §4 D6 lvgl_bufs_fit
scenario: lvgl_bufs_fit() passes, then the port's own allocations fail (heap changed between the pre-flight free and
          the port's allocs: disp_ctx and trans_sem malloc'd first and splitting the coalesced block, or another task
          allocating internal DMA memory: the sweep and capture tasks already exist at ui_init, main.cpp:205-210).
          lvgl_port_add_disp_priv has already called lv_display_create (now the default display), jumps to err,
          frees disp_ctx and the draw buffers, and returns the non-NULL display. lvgl_port_add_disp_dsi then writes
          disp_ctx->disp_type and registers DPI callbacks through the freed pointer. The board sees a non-NULL
          display reporting 1280x800 and returns true (or, if it detects anything, returns false and releases the
          lock); either way taskLVGL then takes the lock, finds lv_display_get_default() != NULL and flushes through
          freed memory -> assert on NULL trans_sem -> reset loop (the failure the spike recorded).
evidence: esp_lvgl_port_disp.c:139-166 (dsi wrapper uses ctx when disp != NULL), :362 (display created before rot
          buffer), :440-442/:448-470 (err frees ctx, returns disp); esp_lvgl_port.c:226 (task runs whenever a default
          display exists); spike main.c:281-289 (same failure observed). The TOCTOU itself: plausible.
fix:      Detect the err path after the call (e.g. internal DMA free bytes before/after must drop by at least the
          three buffers; or lvgl_port's "Not enough memory" path observed via a heap-delta check) and on detection
          return false WITHOUT releasing the start hold, so taskLVGL stays blocked; state this in §6.3 and add the
          case to the K1 risk row.
```

### F3. bench_board.cpp has no legal task to call p4RotationSet from
```
severity: minor
where:    plan §6.3 "never while the caller holds the lock", §6.5 "app_main includes no board-private header", §6.5 bench_board.cpp
scenario: app_main cannot call into bench_board.cpp, so the 20 s timer must run (a) inside uiRuntimePump(), which is
          always called with uiRuntimeLock held (ui_shell.cpp:334-337) -> violates the §6.3 rule and holds the LVGL
          lock across an NVS commit; or (b) in an esp_timer callback -> lvgl_port_lock blocks the esp_timer task,
          which also runs the LVGL tick (esp_lvgl_port.c:289-307) and every other esp_timer callback; or (c) a new
          task not in the stack-mark list. Also on the display=fail path lvgl_port_init may never have run and
          lvgl_port_lock asserts on a NULL mutex (esp_lvgl_port.c:144) -> abort loop in the bench image.
evidence: files cited; which option the implementer picks is not decided by the plan.
fix:      Name the calling context in §6.3 (e.g. a board-owned task with its stack in the [bench] mem line) and
          require p4RotationSet to return false when the UI runtime did not start.
```

### F4. Priority inheritance lifts the UI task above the manager and sweep on core 1
```
severity: minor
where:    plan §4 D7, D8 ("Threads as on the S3")
scenario: taskLVGL (prio 4) waits with portMAX_DELAY on the recursive mutex the main task (prio 1) holds. Main
          inherits prio 4 on core 1. During the start hold this covers the rest of setup (storedSync, storeFwBegin
          probe, manager creation, execBoot, main.cpp:223-313); at run time it covers apply_pending_updates whenever
          taskLVGL is contended. Manager (3) and sweep (2) are pre-empted by UI work, which never happened on the
          S3 (UI at prio 1 with no graphics task). Sweep step timing and owner latency (D-L26 bound) shift.
evidence: esp_lvgl_port.c:146 (0 = portMAX_DELAY), :226; main.cpp:223 vs 254-277; Sweep.cpp:247-249 (core 1, prio 2).
          Size of the effect: plausible, unmeasured.
fix:      State it in D8; add stk/latency observation to B-P4.7 (sweep step period while the UI is redrawing).
```

### F5. Cross-cycle merge: "disjoint" files collide; same agent role on both trees
```
severity: minor
where:    plan §12b item 1, §5
scenario: Cycle 20 FW2/FW3 are owned by `platform-esp` on main (plan 20 §20.4) while cycle 21's `platform-esp` works
          in this worktree. Appending lines at EOF of test/native_tests.manifest and .gitignore on both branches is a
          textual git conflict, not a clean merge. FW3 adds lib/link_fw/player_table.cpp, picked up by the sg_app
          glob at the next configure; FW2 edits src/app_bus.cpp and app_bus_owner.h, compiled for the P4.
evidence: plan 20 lines 1554-1555; git worktree list.
fix:      Record the expected conflicts in §12b and name who resolves them (orchestrator at gate M).
```

### F6. Bench serial port picked by a fixed path; the repo's port finder returns the S3
```
severity: minor
where:    plan §8.5 (all rows use /dev/ttyACM2), I13 guard covers flashing only
scenario: tools/bench/port.sh prints the first ACM with vendor 303a; today that is /dev/ttyACM0 = the S3
          (303a:1001). The P4 is 1a86:55d3 on ACM2. An agent following the memory rule "find the port with
          port.sh" opens the S3: the open resets it (the plan says the S3 is not opened) and the bench lines
          (RPM, SELECT, raw bytes) go to the S3. After a usbipd re-enumeration ACM numbers can move; serd.py has
          no identity check, unlike flash_board.sh (--chip esp32p4).
evidence: sysfs read of /sys/class/tty/ttyACM*; port.sh lines 2-8; serd.py.
fix:      In B-P4.* require the port to be resolved by VID:PID 1a86:55d3 (a script under captures/cycle21/ or
          idf/), and abort when it does not match.
```

### F7. LittleFS partition not erased before first mount (storage)
```
severity: minor
where:    plan §6.7 step 5 (erases only 0x9000+0x5000), §6.4 fs_littlefs format_if_mount_failed
scenario: 0x810000-0xC0FFFF still holds factory-demo data. If it does not mount, it is formatted (intended). If a
          littlefs superblock of matching geometry is found there, foreign files are mounted and listed.
evidence: plausible; factory partition table not read.
fix:      First flash only: erase 0x810000 0x400000 too, or log total/used at first boot and check used=small.
```

### F8. uiRuntimeLock(0) means "wait forever" on the P4
```
severity: minor
where:    plan §6.3 "uiRuntimeLock(ms) / Unlock(): lvgl_port_lock / lvgl_port_unlock"
scenario: a future caller passing 0 as "try" blocks forever (esp_lvgl_port.c:146). Today only 20 is passed.
evidence: esp_lvgl_port.c:146; ui_shell.cpp:334. The S3 board's meaning of 0 was not checked.
fix:      Map 0 to a 1-tick try, or state the meaning of 0 in ports/board.h's comment (K1 text).
```

---

## Checked, no defect

- Start hold mechanics: lock is recursive (esp_lvgl_port.c:77, 147); ui_task_handler's uiRuntimeLock(20) by
  the owner succeeds at once; Pump drops the count 2->1; Unlock -> 0. No double release if the static flag is
  used. lvgl_port_add_disp_dsi takes and gives the lock recursively (disp.c:139, 164). If taskLVGL runs first,
  it skips the lock while no default display exists (esp_lvgl_port.c:226), so no race before the hold.
- Hold window: nothing in setup after ui_init waits on taskLVGL; ui_show_error / ui_update_* use the portMUX
  pending lock, not the LVGL lock.
- UI callbacks now run in taskLVGL (core 0), not the main task: they call app_bus::submit (queue, non-blocking)
  and readState (state mutex, copy only); no lock-order cycle with lvgl_mux. app_bus::call is refused outside
  the setup task (app_bus.cpp:308); F14 holds.
- NVS: NvsStore::begin (main.cpp:180) runs before ui_init (223), so board/rot is readable if app_main keeps
  the order. NVS API serialises the two writers (board key and NvsStore).
- Main task affinity: ESP_MAIN_TASK_AFFINITY_CPU1 -> 0x1 (esp_system/Kconfig:257-261); generator home core =
  begin task's core (TableCkpGenerator.cpp:103, 309).
- LittleFS format-on-fail matches the S3 (LittleFSInit.cpp:60).

## Not checked (turn limit)

- joltwallet/littlefs 1.23.4 build and Kconfig defaults on the P4.
- dedic_gpio per-CPU binding on the P4 against home core; capture GPIO ISR core placement (gate B6).
- serial_cli.cpp legacy fallback on a truncated JSON tail (F1 consequence).
- TWDT / IDLE1 behaviour of the main loop under IDF; IDF component cache races between concurrent builds.

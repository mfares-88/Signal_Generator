# Cycle 21 gate V, second pass - diff refute, lens ownership-races
Worktree c21P4, HEAD 0a7ec32. Read-only; no build, no run. Scope: plan 21 section 23.2.
Counts: critical 0, major 0, minor 2.

## Findings

1. severity: minor
   where: platform/esp/sg_platform/compat.cpp (SgCompatSerial::printf, malloc-failure branch, two consoleWrite calls)
   scenario: heap exhausted, a text over 127 B: the 127 cut bytes and the " [cut]\r\n" marker are two separate
   uart_write_bytes calls. Another task (manager, sgbench, main) printing between them splits the marker from
   its line; the host sees "[cut]" on a foreign line. Only on malloc failure.
   evidence: code read of the 9b4c028 diff; per-call serialisation of uart_write_bytes by the driver not re-read
   this pass. "plausible", cosmetic.

2. severity: minor
   where: lib/storage/NvsStore.cpp:195-203 (begin: nvs_flash_erase on NO_FREE_PAGES / NEW_VERSION_FOUND) vs
   boards/waveshare_p4_10in/display_waveshare_p4_10in.cpp:75,112-120 (namespace "board", key "rot")
   scenario: both live in the one default NVS partition. A reformat in begin() erases every namespace, so a stored
   rotation of 270 is lost; readRot then returns false and the display starts at the default 90 (the boot line
   prints from_nvs=0). No crash, no ordering race: begin() runs on the main task before ui_init (app_main.cpp:177
   vs 215) and before any other task exists; nvs_open is thread-safe afterwards. The plan (D9) does not state
   that a reformat resets the rotation.
   evidence: read NvsStore.cpp begin, readRot/writeRot, app_main.cpp order. If begin() fails outright, NVS is not
   initialised: readRot gets an error from nvs_open and returns false, writeRot returns false: handled.

## Checked and found sound (no finding)

Fix diff 90e02cc..9b4c028 (compat.cpp, console_uart.h, platform.cpp, platform.h, display_waveshare_p4_10in.cpp):
- s_gpio_isr_ready (platform.cpp:24) is a plain bool written once by the main task in platformBegin(), the first
  call of setup() (app_main.cpp:148), after runOnCore returned and before any other task is created; read later
  by attachInterrupt from the manager task. Task creation orders it. On the early-return path (runOnCore false)
  it stays false. SetupResult lives on the caller stack; sgcore writes it before xSemaphoreGive and the caller
  reads it after the take (core_run.cpp:21-27, 46-48).
- attachInterrupt/detachInterrupt error print runs in task context (captureStart is outside the g_cap_mux section,
  CaptureRecorder.cpp:64-80). consoleWrite is task-safe.
- printf: va_copy/va_end are balanced on all four exits; the stack buffer is per call.
- Step-6 check at 2 x B: f0 and f1 are global reads; a false failure needs a concurrent free of about B (81,920 B)
  in the window; a false pass needs a concurrent allocation of about 2 x B. Neither is reachable in the boot
  window by code read. The accepted-limit comment on the library's own write into the freed context is accurate.
- uiRuntimeLock(0) -> lvgl_port_lock(1): documented bound, no caller passes 0 (ui_shell.cpp:334 passes 20).

Screen state (apply on main, callbacks on taskLVGL):
- apply runs only inside ui_task_handler (ui_shell.cpp:332-338) between uiRuntimeLock(20) and uiRuntimeUnlock, and
  only home_apply is registered with an apply (screens_base.cpp: sweep, wave, wifi, advanced pass nullptr). So
  main-task access to screen statics is limited to home statics plus s_running/s_inverted, all under the port lock.
- Every LVGL callback, lv_timer (sweep, wave, wifi) and lv_async_call runs inside taskLVGL's lv_timer_handler,
  which holds the port lock. grep of lib/ui_lvgl for xTask, esp_timer, pthread, delay, vTaskDelay found none
  outside serial_cli.cpp (the S3 CLI, not in the P4 image).
- Static state of screen_home, screen_sweep, screen_wave, screen_wifi, ui_keypad (s_kp), ui_picker, ui_widgets
  (styles, ui_metrics) is only reached from those two lock-held contexts. picker_refresh/picker_is_open called
  from home_apply are on main under the lock; the picker copies the list names at open/refresh.
- Build time: ui_init (main) builds all screens while holding the start hold (display_waveshare_p4_10in.cpp step 3,
  s_hold); taskLVGL cannot run LVGL until uiRuntimePump releases it. The recursive count is 1 (hold) + 1
  (ui_task_handler lock) -> pump -> 1 -> unlock -> 0, same task throughout. s_on_*, s_deps and s_lvgl_ready are
  written by main before the manager/other tasks exist (app_main.cpp:215 vs 243+).
- Pending record (ui_shell.cpp:36-60): flags and values touched only under the portMUX s_ui_mux (app_main.cpp:136,
  src/main.cpp:145), from any task and from taskLVGL callbacks; apply_pending_updates copies out under the same
  spinlock, then applies under the port lock. Lock order is port mutex -> spinlock only; no spinlock holder takes
  the port lock. ui_show_error before ui_init (s_deps null) runs on the main task alone.
- UI to owner traffic: callbacks use app_bus::submit / read* only (non-blocking or short state-mutex copies);
  no app_bus::call, delay or vTaskDelay in lib/ui_lvgl. The manager task never takes the port lock.
- p4RotationSet (sgbench): lvgl_port_lock(0) waits for the main task's hold; set_rotation and s_rot under the lock;
  NVS write after unlock; p4RotationGet reads an aligned uint16_t.

## Not checked / limits
- app_bus.cpp internals (readLive is documented "no lock": three fields, a torn read gives a one-frame mismatch of
  the live arc only; pre-existing, same as the S3). Wave screen's table_buf lifetime vs readActiveTable (copy under
  the state mutex per AppBus.h; body not read).
- p4_hw.c, bench_board.cpp, idf/*.sh, esp_lvgl_port sources (relied on the prior report's reading of
  esp_lvgl_port.c:77, 142-147).
- Hardware-deferred (plan 23.2): task stack marks, LittleFS first-boot format time, core-0 cache stalls during
  core-1 flash writes.
- Files read in part: screen_home.cpp (statics, apply, reconcile), screen_wifi/wave/sweep (grep of statics, timers,
  app_bus use only), ui_keypad/ui_picker/ui_widgets (grep of statics and threading calls).

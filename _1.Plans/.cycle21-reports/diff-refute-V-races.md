# Cycle 21 gate V - diff refute, lens ownership-races (+ storage where the P4 diff touches NVS/LittleFS)

Diff: `git diff c21-base..HEAD -- idf platform boards` (HEAD 90e02cc). Read-only review; nothing built or run.
Counts: critical 0, major 0, minor 5.

## Findings

1. severity: minor
   where: boards/waveshare_p4_10in/display_waveshare_p4_10in.cpp:261-264 vs ports/board.h:48-50 (K1 comment)
   scenario: board.h says `timeout_ms 0: one attempt, no wait`; the P4 maps 0 to `lvgl_port_lock(1)`, which
   is pdMS_TO_TICKS(1) = 1 tick at CONFIG_FREERTOS_HZ=1000, i.e. a blocking wait of up to 1 ms, not one
   attempt. No caller passes 0 today (only ui_shell.cpp:334 with 20), so latent.
   evidence: read esp_lvgl_port.c:142-147 (0 -> portMAX_DELAY, else pdMS_TO_TICKS), sdkconfig.defaults HZ=1000, grep of callers.

2. severity: minor
   where: display_waveshare_p4_10in.cpp:213-220 (step 6, I18) with esp_lvgl_port_disp.c:139-158, 440-470
   scenario: on the F26 path the port frees disp_ctx and returns disp; lvgl_port_add_disp_dsi then writes
   disp_ctx->disp_type (offset 0 of the freed block, where the heap keeps free-list links) and calls
   lvgl_port_disp_rotation_update(disp_ctx) on freed memory, before step 6 runs. Keeping the lock for ever
   stops taskLVGL flushes but cannot undo that write; a later allocation can crash. Also the fault image
   (sdkconfig.fault, 400 lines) fails at step 4 (pre-flight), so the step-6 exit is never exercised by any gate.
   evidence: read the port sources named; heap-corruption consequence is "plausible" (not run).

3. severity: minor
   where: display_waveshare_p4_10in.cpp:212-217 (heap-drop port check)
   scenario: f0/f1 are global free-size reads of the internal DMA heap; the pass margin over 3*B is only the
   port's context (~100 B) plus headers. Any internal free by another task/core between f0 and f1 (e.g. idle
   reclaiming a deleted task's stack, an esp_timer/driver free) lowers f0-f1 below 3*B -> false "port_alloc"
   failure -> lock held for ever, UI off for that boot although the display is valid.
   evidence: code read; no concrete concurrent freer identified in the boot window (sgcore job of step 1 is
   most likely reclaimed before f0). "plausible".

4. severity: minor
   where: platform/esp/sg_platform/console_uart.h:3-5, console_uart.cpp:43, serial_cli_uart.cpp, Dispatch.cpp serialPoll
   scenario: the stated host bound ("not more than 2,048 bytes in 20 ms") is not the real one. The only RX
   reader is the main task, which can be blocked far longer than 20 ms inside app_bus::call while the manager
   does a LittleFS/NVS write (ProfilePut etc.), plus up to 20 ms in ui_task_handler. At 921,600 baud a host
   that pipelines input fills the 4,096 B ring in ~44 ms; with no flow control on the CH343 UART the rest is
   dropped (the S3's USB CDC back-pressures instead). Lost bytes corrupt the next JSON line.
   evidence: code read; whether any host pipelines without waiting for the reply was not checked. "plausible".

5. severity: minor (storage)
   where: boards/waveshare_p4_10in/flash.conf FIRST_ERASE; idf/flash_board.sh:141-147
   scenario: the --first erase ranges are literals in flash.conf; flash_board.sh does not compare them with the
   built partition table. If partitions.csv moves nvs/spiffs (the plan already foresees a WiFi slice), --first
   erases the old ranges: a stale foreign LittleFS stays mountable (the D14 hazard) or part of app0 is erased.
   evidence: read flash.conf, partitions.csv, grep of flash_board.sh for erase/partition checks (none). Not run.

## Checked and found sound (no finding)
- runOnCore (core_run.cpp): semaphore on caller stack is safe. xQueueGenericSend touches the queue only inside
  taskENTER/EXIT_CRITICAL(&xQueueLock); spinlock_release frees `owner` last; the woken taker must re-take that
  spinlock before vSemaphoreDelete/return. Verified in IDF v6.0.2 queue.c and spinlock.h.
- Start hold: recursive mutex (esp_lvgl_port.c:77). Count: start=1, add_disp_dsi lock/unlock balanced,
  ui_task_handler lock(20)=2, pump=1, unlock=0. Same task (main) takes and releases. Step 4 and resolution exits
  release exactly once. ui_init builds screens under the hold; no app_bus::call or LVGL wait in setup after it.
- taskLVGL never takes the lock before a default display exists (else branch, 1 ms retry), so no race with the
  main task's step 3/5. Prio 1 core 0 vs main prio 1 core 1: no inheritance lift.
- UI on taskLVGL: screens use app_bus::submit/read* only (no call(), which is main-task-only); pending record
  uses a portMUX spinlock (cross-core ok); live reads are single aligned 32-bit words.
- p4RotationSet from sgbench: lock(0) waits; set_rotation and s_rot under lock; NVS write after unlock;
  s_disp/s_started published before the task is created.
- bench.cpp: main-task-only state; engine read is the aligned volatile _cycle_start_us; readActiveTable cap 0.
- console: s_ready published through runOnCore's semaphore; uart_write_bytes is serialised by the driver.
- LittleFS mount/smoke before the manager task exists; NVS begun before readRot.

## Not checked (turn limit)
- Task stack sizes (main 16 KiB, manager 12,288, taskLVGL 16 KiB, sgbench 4,096): hardware-deferred (B-P4.10).
- Screen modules' static state touched both by apply (main) and LVGL event callbacks (taskLVGL) - assumed all
  under the port lock; not audited file by file.
- NvsStore::begin erase-on-error interplay with namespace `board`; LittleFS first-boot format duration.
- Cache-disable stalls of core 0 (taskLVGL/DMA2D) during flash writes from core 1.

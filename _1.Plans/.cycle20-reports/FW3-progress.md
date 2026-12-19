# FW3 progress (platform-esp)
- Base: HEAD 0eff1ee (c20-FW2). Build copy: /home/mfares/.cache/sg-c20/fw3 (rsync of main, .pio from fw2).
- No flash, no serial port opened. Not committed.
- Files: lib/link_fw/player_table.{h,cpp} (new), src/main.cpp, src/exec_ports_esp.cpp.
## Facts checked
- core/app_profile/AppProfile.h (Player: running, slots_per_360, playTable, active; Config.tables[2]);
  core/app_core/Executor.h:280-287 (PlayTable, execPlayTable, execProfileActive); Executor.cpp:639 execPlayTable
  does not call storeKey / settings.setPatternKey (D-L21: not the boot pattern).
- lib/ckp_gen/TableCkpGenerator.cpp:401-475 applyR: stops the timer, memcpy into the internal playback buffer,
  restarts: the ISR never reads the caller's table (no ISR change, lent tables are read only during apply).
- lib/link_fw/store_fw.h StoreFwConfig{player, tables[2]} (FW1) and wifi_link.h WifiLinkTelemetry::profilePlay (FW2).
## Log
- Code written: lib/link_fw/player_table.{h,cpp} (Player: playTable -> app::execPlayTable, active ->
  app::execProfileActive, running -> exec->running, slots_per_360 = 360, play = null; engine error map;
  the key copied into a double buffer that turns live only on success), src/main.cpp (two 720 B tables in
  .bss, playerTableBind(&gExec, &gPorts, genOk) into StoreFwConfig, gWifiHooks.profilePlay =
  playerTableBound). src/exec_ports_esp.cpp unchanged (profileOps already forwards to storeFwExec).
- Finding: app_profile passes st->work.key as PlayTable::key; the next put or refused apply decodes into
  st->work, so the active pattern's key would change while the table plays (Executor.h:280 lifetime rule).
  Shown by a scratch harness (real Executor + app_profile + player_table): with the copy 27/27; mutant
  without the copy 2 failures. Defended in player_table; core not edited (reported to the orchestrator).
- Loop D build 1: PASS image=1,713,808 ram=79,384 warnings=0. SIZE ram_delta=4,776 fw_room_ram=616
  image_delta=77,856 fw_room_image=20,448 image_pct_x10=556. FW3 used 592 B image, 1,576 B static RAM
  (s_play_tables 1,440 at 0x3fca4338, s_bind 140). ISR.1 0, ISR.2 0, ISR.3 onAlarm 403754d0 0x7a,
  ISR.4 .iram0.text 83,071, onAlarm sha256 1596709c0f118392... = FW1 = FW2. FW.1 unchanged (clean),
  K.4 core_syms=182, K.6 1/1/2/0, W.1 pw_log_statements=0 later_files_scanned=5.
- Loop C: PASS 67/67 (build copy = main + FW3 files). Loop B: running (sim device; FW3 changes no
  sim/core code, so it checks that nothing shared moved).
- Loop B run 1: FAIL from the build copy only (sim/device/build CMakeCache rsynced from the main tree, path
  mismatch); cache removed in the copy, run 2: PASS scope=editor+link fixtures=648/648 tests=86/86
  proto_ws=195/195 proto_tcp=196/196 link_tests=51/51 verbs=9/9 shots=10 (webserial hardware-deferred).
  Rows B.1 status=PASS, B.2 complete=1/1, B.3 verbs=9/9.
- FW.2 (needs board IP), FW.3 (needs boot log), FW.5 (Studio board report), B-FW.15 stop latency (D-L26),
  B-FW.12b: hardware-deferred (not flashed).
- graphify update: NOT-RUN (graphify not installed).
- FW3 complete: not committed, not flashed. Main tree files identical to the build copy (diff checked).

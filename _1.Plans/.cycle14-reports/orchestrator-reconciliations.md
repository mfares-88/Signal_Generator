# Orchestrator reconciliations (Cycle 14)
- G1c finding 1: bench S2/S4/S5 soak with --teeth 58 falsely flags RPM step-downs as gaps. Bench runs use `--gap-ratio-max 4` (or omit --teeth). Not covered: per-revolution count across a limit change.
- G1c finding 2: bench N2 "100 ms at 10 MS/s as CSV" exceeds 200 kS CSV cap; use `--duration-ms 20`.
- G1 deviation: stall "limit + one poll" measured from last progress poll (accepted; detection may be one poll later from the freeze instant).
- G1: decide() `stored <= kVersion` is an equivalent mutant (accepted).
- Commits: user standing rule "commit only when asked" — no per-gate commits; B4 bisect point saved as a patch file instead.
- B2: A2.5 warning count unmeasurable on incremental builds (0 warnings in log). Deferred to G8: one clean full build (`pio run -t clean` then loop D) with warning count against the A2.5 limit.
- B2: transient loop D FAIL "cannot resolve board_build.partitions" when two agents ran pio concurrently; re-run passed. From G3 on, only one agent builds at a time.
- B2 result: loop D PASS ram=142168 flash=1599297 image=1623600; loop C 20/20; A2.2/A2.3/A2.4/A2.6 per agents.
- B3: A3.3 first command prints CkpGenerator.h:82 — accepted: it is one of the six A4.2(e) "pending until G5" lines (plan contradiction, not a defect). A3.3 regex `sweepCompression\(Init|Task\)` is ineffective under grep -E; corrected pattern gives the same single line; leftover check covers the names.
- B3: loop D PASS ram=142152 flash=1598481 image=1622736 (8 warnings, all ui_lvgl.cpp, incremental); loop C 20/20.
- B3: platform-esp interpretations accepted: key names by pinned index into kLiveKeys; "schema step failed" line replaces the action line on failure; no summary line when nvs_flash_init/open fails (unchanged behaviour).
- B4: loop D PASS ram=142152 flash=1598481; loop C 20/20; A4.2 17 lines, all allowed kinds. Bisect snapshot saved in captures/cycle14/B4-removal-bisect/ (firmware.bin sha256 d1d28907…, tracked.diff, untracked.tgz).
- B5: loop D PASS ram=142280 flash=1600189 image=1624608; loop C 20/20; onAlarm byte-identical to a 6c16d3d rebuild (A5.1/A5.2); A5.x pass.
- B5 decisions:
  * begin() lock creation guarded by `_lock == nullptr` — accepted.
  * start() stall re-arm branch deferred to G6 with _stall — accepted (G6 must add it).
  * MSG_SET_RPM failure branch shows "RPM too high for this pattern" for PERIOD_TOO_SHORT only — accepted (needed by bench L1).
  * applyPatternRef rollback re-applies the old pattern after a refused apply (D3 already left it playing) -> one disturbed cycle. DECISION: fix at G7 (platform-esp, main.cpp): skip the rollback re-apply when the refused apply left the engine running the old pattern (isRunning() true and error is a pre-commit refusal).
  * _last_error shared word: text-only cross-task confusion — accepted as known limitation.
  * gptimer_start/stop header doc says INVALID_STATE but vendored binary returns ESP_OK (disassembly) — plan F7 holds; recorded.
  * RAM headroom after G5: 192 B to the §10 hard limit.
- G6/G7: flash 1,603,877 > old limit; architect rev 2.1 raised the flash hard limit to baseline+3,072 = 1,604,721 (estimation error, itemised growth). IRAM expected 83,071.
- G6/G7 decision: other ui_show_error("") success paths (invert, capture, save...) can erase stall text — route to platform-esp in the G8 fix round: replace with uiClearError().
- G8 mutants: 16/17 killed; M13 SURVIVED (R1 `>= 2x limit` passes; no test gap between 1x and 2x limit). Route to capture-analyst: add a boundary case (e.g. 60 ms gap vs 45 ms limit must FAIL R1; gap at exactly the limit per the rule).
- G8 refuter storage (diff): no critical/major. minor: NvsStore begin() summary counts a retired key only on nvs_find_key == ESP_OK; other errors report retired_keys=0. Route to platform-esp (fix round): count non-NOT_FOUND errors as "unknown" (print `retired_keys=?` or count as present).
- G8 refuter removal (diff): no critical/major. minors: (1) getCycleStartUs() now has no caller; comment/plan D4 claim stall detector uses it (healthPoll reads _cycle_start_us directly) -> platform-esp: fix comment (keep getter as generic accessor, or remove; prefer comment fix, no API churn). (2) cmd_dispatch.cpp:5 "SAME 14 MsgTypes" stale -> firmware-core comment fix.
- G8 build: clean build loop D PASS ram=142320 flash=1603877 image=1628480 (within rev 2.1 limits); 8 warnings, all pre-existing -Wdeprecated-enum-enum-conversion in ui_lvgl.cpp (= A2.5 limit, same 8 as baseline); --all exit 3 pass=2 fail=0 not-run=2 (A,B NOT-RUN); onAlarm listing identical, size 0x7a; IRAM 83,071; leftover 11 allowed lines. Candidate (pre-fix-round) firmware sha256 87a47721… in captures/cycle14/G8-candidate/.
- G8 refuter races (diff):
  * MAJOR (verified by orchestrator read): serial_cli.cpp:218-221 "STALLTEST"[2]=='A' -> queues MSG_START; MSG_DEBUG_STALL unreachable. Route firmware-core: explicit strcmp per command.
  * MAJOR: refused apply on a STOPPED engine -> rollback re-applies old pattern (succeeds) -> _last_error=OK -> UI/serial show empty reason (main.cpp:329-331, 578-580, 610-612). Route platform-esp: capture the error before rollback and report it.
  * minor: other ui_show_error("") success paths (main.cpp:552, 699, 718, 740) erase stall text -> platform-esp: use uiClearError().
  * minor: failed auto re-arm -> failStop -> next poll Cleared prints "STALL-END cause=stop" and clears UI text -> platform-esp: keep the stall/fault text and report cause=fault when the stop came from failStop.
  * minor (plausible): _last_error shared unlocked between sweepTask retries and manager -> accept (text only); platform-esp may return error by value from apply/setRpm call sites in main if cheap — otherwise document.
  * minor: gRunning single-writer comment false (managerTask runs during setup) -> platform-esp: fix comment.
- G8 refuter isr (diff): no critical/major; D1 mechanism, 740-tick floor, ISR IRAM chain, core check verified. minors: ISRCOST reports cost 0 with no error when stalled/frozen (guard lacks stall/alarm-progress check) -> platform-esp; GPIO18 capture interrupt counted as alarm cost if loopback-wired (over-reports; safe direction) -> bench guide note (ISRCOST with GPIO18 unwired).
- G8 FIX ROUND routing: firmware-core (STALLTEST dispatch, cmd_dispatch.cpp:5 comment); capture-analyst (M13 boundary test); platform-esp (refused-apply reason lost on stopped engine; uiClearError at remaining success paths; failStop -> STALL-END cause; gRunning comment; ISRCOST guard; NvsStore retired-key count on find_key error; getCycleStartUs comment).
- G8 fix round closed: both majors fixed (STALLTEST dispatch verified by orchestrator read; refusal reason captured before rollback); minors fixed; M13 killed (test_edge_checks 59/59). Loop D PASS ram=142320 flash=1604249 image=1628864 (headroom flash 472 B, RAM 152 B), 8 pre-existing warnings; loop C 20/20; onAlarm byte-identical. New lines outside plan §6.10: `STALL-END cause=fault`, `ERR ISRCOST output stalled`, `ERR ISRCOST no alarm during the 200 ms window`, `retired_keys=?` — bench guide must list them. Bench firmware: captures/cycle14/G8-candidate/firmware-fix1.bin sha256 e6e2cf0b…
## G9 bench gate (2026-12-16, S3 board, firmware sha256 e6e2cf0b…; serial log + captures in captures/cycle14/)
- N0 PASS (C14-N0_preflash_boot.log). N1 FAIL (first flash): settings lost — root cause PRE-EXISTING: pio Arduino upload writes boot_app0.bin (8 KiB) at 0xE000 (pioarduino-build.py:230) which overlapped NVS 0x9000+0x6000; flash readback showed page 0xE000 = boot_app0 content. User authorised locked-file change: nvs 0x6000 -> 0x5000 (platform-esp, G9-partition report). N1b PASS after fix: second pio upload kept audi/2345/inv 0x01/sweep(300,5500,0,2000); readback pages 0x9000-0xDFFF intact (C14-N1b_reflash_boot.log). Migration v2->v3 ran (mig_from=2, retired_keys=0); key preservation across Migrate proven on host only (data already lost by the upload).
- N2 FAIL: 1897.0 vs 1895 ticks (0.106%) — the +2 tick offset below; pattern/RPM restored correctly.
- B0 PASS: 40 MHz, isr core 1 home core 1, init OK.
- I1: median cost 4,486 ns @741 ticks (<= 9,250) but 3000 RPM median 6,859 ns -> medians differ 53% > 25% => "method not trusted" (plan rule).
- I2: tb2 = 10 ns (4425A two-channel: tb0/tb1 invalid). 270 crank rises per cam cycle (4/4), but 7/1343 intervals outside 74.1±9.25 us (max 112.64) — schedule SHIFTS of 14-38 us = ISR hold-off > 1 slot (18.5 us) with alarm firing late (evidence S3 alarm fires when past, F10). PRE-EXISTING: B4 (old engine) shows 3 outliers, max 99.9 us.
- S1 PASS (stop levels within ±0.07 V; run=0; edges after START). S2: R1 PASS (no stall); R2 FAIL 16 = ~140 us hold-off at each debounced NVS RPM save (every 2.4 s) at 6000 RPM; period accuracy 4/4 PASS. PRE-EXISTING: B4 shows 81 odd intervals in 25 s with saves.
- S3 PASS both (60-2: 13,033 revs, R2 0; audi: 6,629 cam periods, R3 0; 0 lost samples). S4 PASS, S5 PASS, D1 PASS (only STALLTEST stalls).
- D2 PASS serial+stream (one 601 ms gap; STALL/STALL-END lines; stall counter); screen text not noticed by user (not verified).
- U1 PASS (6-1 and Audi selected over serial shown in dropdown). U2 PASS (SWEEP + WAVEFORM only; sweep page as before). C1 PASS.
- W1 NOT-RUN: board is SoftAP-only ("SignalGen-…" 192.168.4.1:3333); bench PC not on that AP.
- T1-T7 (block CSV, 4425A): T1 PASS 25002.1, T2 PASS 6669.1, T3 PASS 3335.0, T4 FAIL 1113.3 (0.206%), T5 PASS 8335.1, T6 A/B PASS, T7 FAIL 743.2 (0.303%). FINDING: hardware period = programmed + 2 ticks (N+2) under the reload-carried scheme (A-reload answered). Old engine (B4) is worse: T3 3335.8, T7 744.2 (~N+3).
- X1: D1 mechanism confirmed (in-flight slot completes at old period; no lost/extra edge; 239+95 = 334 µs = mixed + new); one edge 17 µs late at the change; general ±2-3 µs ISR jitter; strict ±0.3 µs criterion not met / not measurable at 1 µs sampling.
- Board left: cycle-14 firmware + new partition table, audi_135_with_cam 2345 RPM inv 0x01.
## G9a/G9b rev 2.2 (+2 tick compensation), firmware sha256 2faf0bff… (captures/cycle14/G9b-candidate/)
- G9a: firmware-core landed kReloadOverheadTicks=2 in SlotPeriod.h; tests red->green; M18 (overhead 0/3) killed; loop C 20/20; loop D PASS ram=142320 flash=1604253 image=1628880; onAlarm 403754d0 size 0x7a unchanged. TableCkpGenerator.h:32 comment update NOT done (follow-up, comment only).
- G9b bench (captures/cycle14/G9b/): T1 25000.2 PASS, T2 6667.1 PASS, T3 3333.0 PASS, T4 1111.0 PASS (tick match), T5 8333.1 PASS, T6 A/B PASS, N2 1895.0 PASS. T7: 742.2 FAIL-N+1 first run; repeats r1 741.5 FAIL, r2 741.0 PASS, r3 741.0 PASS — residual = pre-existing ISR hold-off slips landing in the 50 ms window, not the offset. I2 (100 ms, 10 ns): median 741.00 ticks, 0 outliers, max 80.67 us. S3b audi sweep soak 255 s: PASS (1,747,708 edges, R1 0, R3 0 over 6,472 cam periods, 0 lost samples); STAT stall=0.
- User settings restored: four_minus_one_with_cam, RPM 1000, inv 0x01, sweep (600,6000,m=0,2000000).

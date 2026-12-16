# Cycle 17 plan refutation - lens: protocol-parity

Reviewed: `_1.Plans/17.TouchUI-Sim-Picker_plan.md` (draft rev 1) and `_1.Plans/.cycle17-reports/acceptance.sh`.
Read only; no source changed. Evidence is from reading the files named below at `fc6ca9f` + working tree.

## Findings

### P1 - major - plan section 11.1 row S1 (and A5 in section 14)
- scenario: the bench script `_1.Plans/.cycle15-reports/bench_s01.sh` row Q1 sends `STA` then `STAT`.
  On cycle 16 `captures/cycle16/C16-S1.log` shows `> STA` with no reply and the next `STAT` with
  `pat=six_minus_one_with_cam` (wheel 10, the LF read as the `S` payload). With U5 the reply becomes
  `ERR unknown command STA` and the pattern stays `sixty_minus_two_with_halfmoon_cam`. The row says
  "equal to `C15-S1.log` except live values (no complete line changes with U5)" and A5 says "Bench S1
  equal to `C15-S1.log`". Both are false, so the comparison fails, or someone waves the difference through by hand
  and another real difference can be missed along with it.
- evidence: read `bench_s01.sh:34`, `C16-S1.log` tail, `Dispatch.cpp:482-497`.
- fix: state the expected Q1 delta (the ERR line and the unchanged `pat=` of the next STAT) in row S1
  and in A5; everything else must still be equal.

### P2 - major - plan sections 5.5, 8.2 (U5 golden rows, `testRandomU5`), 9.1
- scenario: a run that ends on `{`. Example: `nn{"t":"start","id":1}\n`. Section 5.5 says the terminator
  stays in the stream, so the run should be refused and the JSON frame should then be read as a frame. An implementation that
  consumes the terminator, or that resets `json_mode` after the `{`, drops the frame, and no check
  catches it. The random alphabet excludes `{` (`test/test_app_dispatch_diff.cpp:15`). The corpus
  extras (`:300-302`) have no run of 2 or more letters before `{`. None of the U5 rows in 8.2 ends on `{`. Every
  terminator the listed rows use (CR, LF, 0x01) is a no-op opcode (`Dispatch.cpp:350`), so it makes no
  difference to the output whether the terminator stays or is consumed. Section 9.1 names "JSON brace after a run" as an edge case, but no check covers it.
- evidence: read the files and lines cited.
- fix: add a golden row, `old_ok = false`: `nn{"t":"start","id":1}\n` -> `ERR unknown command NN\n` and then the
  start ack and the `start` command. Also add a shipped-mode corpus stream with a run of 2 or more letters before `{`.

### P3 - major - plan sections 8.2 (`testRandomU5`), D8, 8.1 U5.3
- scenario: for streams with `rejected_runs == 0` the new branch never runs, so their full equality
  says nothing about it. For rejecting streams the oracle checks only "at least `rejected_runs` error lines + text balance".
  Suppose a refusal leaves state behind: a stale character in `line`, a changed `legacy_idx`, `text_mode_decided` left set, or the
  wrong `handled` count. The next run or verb then behaves differently, or prints a longer error text, and the oracle still passes.
  "At least" also lets extra error lines through. D8's claim ("differs only in streams where a run was refused")
  is true, but it does not show that the difference is the right one. The 200,000 shipped-mode streams therefore
  prove almost nothing about the new path, and only the roughly 12 golden rows do. The U5.3 limits (r and e each at least 20,000) were
  not measured on the generator (`makeSerial`, 1-24 tokens per stream). If one of the two counts falls below its limit, the gate fails with no defect
  in the code (plausible).
- evidence: read plan 8.2 and `test_app_dispatch_diff.cpp:153-175, 311-327`. The r/e split was not run.
- fix: make the oracle for rejecting streams exact. Error lines must equal `rejected_runs` exactly, not "at least". Also
  require that after the last refusal the output and command trace match the legacy run of the same stream suffix. Measure r and e
  once and set the limits from the measured values.

### P4 - minor - plan section 5.5 against D8
- scenario: `STOP` followed by a byte that cannot continue a word and is not SP, TAB, CR or LF (for example `{` or 0x00).
  At the second flush place the cycle-16 code does not test `isKnownTextWord` (`Dispatch.cpp:499-505`).
  The 5.5 rule therefore answers `ERR unknown command STOP` for a verb the firmware knows. D8 describes the rule
  as applying to "a run ... that is not a known word". The two texts disagree, and no row decides which applies.
- evidence: read `Dispatch.cpp:466-506`.
- fix: decide what happens to a known word at the second flush place and add a golden row for it.

### P5 - minor - D9, section 11.3 item 4
- scenario: D9 says that "`S`+byte" stays a legacy opcode. That is false when the payload byte is 0x2D or 0x30-0x39
  (wheels 45 and 48-57 of 64): the byte continues the word (`Dispatch.cpp:470`). In shipped mode,
  `S` + 0x30 + any terminator gives `ERR unknown command S0`; cycle 16 selected a wheel taken from the terminator byte
  (golden `Q S0 CR selects wheel 13`, `app_golden.h:241`). The same applies to `r` when the high byte
  of `lo` can continue a word (`lo` of 11,520 RPM or more), and to the payload of `c`. No known shipped client is
  affected: Android sends NDJSON over TCP (`android/.../net/NdjsonProtocol.kt`), and WiFi reaches only
  `dispatchJson` (`lib/wifi_link/cmd_dispatch.cpp:17`).
- evidence: read the files and lines cited. The built-in count (64) comes from `app_golden.h:195`.
- fix: record this as a residual next to item 4. The golden row `U5 S + byte` must name a payload byte that cannot continue a word.
  Add a row for `S` + `0` in shipped mode.

### P6 - minor - plan section 6.1 B2 and I4, `acceptance.sh` R14.3/U5.3/M.4
- scenario: B2 requires the long executor run (2000 x 200, 0 mismatches), but no acceptance ID runs it or
  reads it. R14.3 reads only the manifest run (250 x 200). U5.3, R14.3 and M.4 read
  `.pipeline/logic/*.run.log` without checking that the log is fresh. If a loop C run stops before it reaches the test, the log from an
  earlier run stays in place and the row still passes (plausible; a grep of `tools/run_pipeline.sh`
  found no deletion of these logs).
- evidence: read `acceptance.sh:164-178, 190-191`. The log-cleanup grep returned no hit.
- fix: add an ID for the long run. Make the log rows print the log's mtime against the test binary's mtime or a pipeline
  start stamp, and treat an old log as NO-ARTIFACT.

### P7 - minor - `acceptance.sh` U16.1
- scenario: `mirror_lines` is `grep -c`, so it also counts comment lines. A file whose only
  mentions of `ref16_dslCompile` are in comments meets the "at least 2" limit. The impact is low: both sides send
  UI errors to `w16::uiError` (`test/reference/ref16_shims.cpp:125`, `test/exec16_ports.h:123`), so a mirror that
  does not work shows up as mismatches in the differential.
- evidence: read `acceptance.sh:176-178` and the two lines cited.
- fix: count the matches with `code_hits` instead of `grep -c`.

## Checked and found consistent (no finding)
- WiFi and Android cannot reach U5: `serialPoll` is called only from `lib/ui_lvgl/serial_cli.cpp:26`.
- `LoadStored` compared with serial `LOAD`:
  - Size limit: the same 2,048-byte cap. `PatternStorage::loadDsl` reads `cap-1` bytes, so a file of 2,048 bytes or more is reported as not found on both paths.
  - Missing file: serial answers `ERR no such pattern <name>`; the UI shows `No such pattern`.
  - Compile error: U16 runs on both paths.
  - Engine refusal: `applyFailText` is the same text that serial callers see on the UI line.
- U16 mirror: `dslCompile` occurs once in `frozen16/manager.inc` (line 635), so the macro changes only the
  `LoadDsl` case. A3 holds: nothing sits between the compile and `textFree` (`manager.inc:635-655`).
- The frozen differentials keep their full size: K.2 pins both frozen trees, and R14.3 prints `diff_args`.
  `testRandomSerial` keeps its 200,000 streams with the switch on.

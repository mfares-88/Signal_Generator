# Scout: ~/.cache/sg-c21 inventory (read-only, 2026-12-19)

Method: `ls -la`, `du -sh`, `git -C <dir> rev-parse/status`, `find -printf` newest-mtime, `diff -rq` with
`-x .pio -x build* -x node_modules -x .pipeline-* -x graphify-out -x managed_components -x .git`, tails of logs.
Graph (`graphify query`) not used: the task is a filesystem inventory, not a code question.
Reference heads: claude/c21-P4 = 9b4c028 ("Cycle 21 gate V fixes"), prior f29d042, 90e02cc; claude/loving-bell-nf5984 (cycle 20) = 99a0919.
Entry count: 41 (matches the task).

## Table

| Entry | Kind | Size | Newest non-build mtime | Source / diff | Last result |
|---|---|---|---|---|---|
| V | git worktree, detached HEAD 9b4c028 | 297M | 2026-12-17 23:37 | = c21-P4 head, clean (0 status lines) | LOOP C PASS 68/68 (V-run1.txt, .pipeline/.loop-C.out); LOOP D: .loop-D.out empty, firmware IDFBUILD FAIL |
| c21P4 | git worktree on claude/c21-P4 (9b4c028) | 765M | 2026-12-17 23:04 | 31 uncommitted entries, 61 ins / 1296 del | p1.out LOOP D FAIL build-failed; p2a PARTIAL (no IDF); p2b FAIL no IDFBUILD line; p2c FAIL export.sh-failed |
| k1tree | standalone git repo (master, commits base only, 6bc76f4) | 108M | 2026-12-17 22:46 | vs V: 2 src files differ (test/native_tests.manifest, tools/run_pipeline.sh) + .pipeline | k1-logic2 LOOP C PASS 67/67 (k1-logic.log earlier FAIL "modified tracked files") |
| t1tree | standalone git repo (master, efca4b6 "c", 7aced9a "b", 6bc76f4 "base") | 109M | 2026-12-17 23:23 | vs V: 18 differing files (boards, idf, platform/esp/sg_platform, tools/run_pipeline.sh; includes READMEs) | t1-logic LOOP C PASS 68/68 (tree log: test_board_waveshare_p4_10in 202 checks PASS) |
| t1m | single binary (ELF, 16832 B) built from t1tree tests | 20K | 2026-12-17 22:47 | n/a | none (no log) |
| t1 | single binary (16824 B) | 20K | 2026-12-17 23:10 | n/a | none (no log) |
| t1-logic.log | loose log for t1tree | 4K | 2026-12-17 23:23 | n/a | PASS 68/68 rc=0 |
| k1-logic.log | loose log for k1tree | 4K | 2026-12-17 22:35 | n/a | FAIL exit=1 "loop C modified tracked files" |
| k1-logic2.log | loose log for k1tree | 4K | 2026-12-17 22:46 | n/a | PASS 67/67 rc=0 |
| mut-b1 | mutation copy, sparse (boards, idf, platform) | 9.3M | 2026-12-17 22:14 | platform/esp/sg_platform/platform.cpp: gpio_install_isr_service call removed (0 matches; V line 33) | unknown: no log in dir |
| mut-b2 | mutation copy, sparse (bd/, boards/b/) | 9.6M | 2026-12-17 22:29 | boards/b/lv_conf_board.h: adds `#undef LV_FONT_MONTSERRAT_20` / `#define ... 0` after V's line 21 | unknown: no log |
| mut-b3 | one file: compile_commands.json (9.8 MB) | 9.5M | 2026-12-17 22:44 | n/a (compile DB, paths to c21P4) | unknown |
| mut-b5 | mutation copy (idf/, boards/, _1.Plans) | 1.2M | 2026-12-17 23:06 | idf/flash_board.sh: header comment block (lines 9-15) rewritten; only file differing in idf/ | unknown: builds in b5builds.txt (loose) |
| mut-r212 | mutation-run tree (run_mut.sh, mut.log) | 483M | 2026-12-17 22:38 | pre-fix tree (differs from V in ~20 files); lib/storage/NvsStore.cpp == NvsStore.orig, == V; M17 marker (core_run.cpp) absent | mut.log: M17 rc=1, M19 rc=0, M18 FAIL rc=1 (new-shared-warning StoredDir.cpp -Wstringop-truncation) |
| mut-v | mutation harness: tree/ (pristine + build dirs), cc_mut*.sh, muts.sh | 2.4M | 2026-12-17 23:25 | tree/pristine vs V: 36 missing, 5 extra, 0 differing | build-normal/bench/fault.log: IDFBUILD PASS; out.txt FLASH-CHECK OK |
| mut.cpp | loose mutated board source | 4K | 2026-12-17 22:47 | board_waveshare_p4_10in.cpp line 59: `case 29:` label removed (blank line) | n/a |
| cfgm11 | config audit output (o/1280x800) | 3.4M | 2026-12-17 22:00 | n/a | result.txt tail: POOL 39, DONE |
| idf-component-cache | ESP-IDF component cache (service_d92d8f1e) | 142M | 2026-12-17 22:06 | n/a | n/a |
| fake-idf-bad | fake export.sh (`return 1`) for negative test | 8.0K | 2026-12-17 23:02 | n/a | usage inferred from p2c.out "export.sh-failed"; not confirmed |
| out-480 | sim screenshot output 480x272 | 2.5M | 2026-12-17 20:59 | n/a | result.txt: text_alloc_balance PASS, 2 F lines (target_min keyboard) |
| out-gate | sim screenshot output 1280x800 | 3.4M | 2026-12-17 20:59 | n/a | gate.log: SUMMARY status=FAIL scenarios=29 failed=0 findings=50 stale=41 |
| out-smoke | sim screenshot output 1280x800 | 3.4M | 2026-12-17 20:59 | n/a | result.txt: 2 F lines (gap advanced) |
| gate.log | loose sim gate log | 8.0K | 2026-12-17 20:59 | n/a | SUMMARY 1280x800 status=FAIL failed=0 findings=50 stale=41 |
| sim-build | CMake/ninja build of sim_lvgl | 8.6M | 2026-12-17 20:59 | n/a | sim-done.txt "build rc=0"; ninja 345 steps |
| sim-cmake.log | loose cmake log | 4K | 2026-12-17 20:58 | n/a | "Configuring done", "Generating done" |
| sim-ninja.log | loose ninja log | 56K | 2026-12-17 20:59 | n/a | last: [344/345] Linking sim_lvgl (no final line of 345) |
| sim-done.txt | loose | 4K | 2026-12-17 20:59 | n/a | build rc=0 |
| sim-out | empty directory | 4K | n/a | n/a | empty |
| simA1 | sim run dirs (1280x800, 480x272) | 15M | 2026-12-17 21:58 | n/a | summary status=FAIL (expanded_waived=0, pool 52%, finding gap advanced) |
| simR1 | sim run dirs | 15M | 2026-12-17 21:59 | n/a | summary status=PASS (expanded_waived=50) |
| simR2 | sim run dirs | 15M | 2026-12-17 22:00 | n/a | summary status=PASS (expanded_waived=50) |
| f1.txt | loose: target_min keyboard lines | 2.0K | 2026-12-17 21:58 | n/a | no verdict (data lines) |
| b5builds.txt | loose IDFBUILD lines | 531 B | 2026-12-17 23:04 | n/a | 3x IDFBUILD PASS (app 983808, then 988624 twice), warnings=0 |
| V-run1.txt | loose LOOP C line for V | 68 B | 2026-12-17 23:35 | n/a | LOOP C logic PASS tests=68/68 |
| p1.out | loose LOOP D output | 326 B | 2026-12-17 23:00 | c21P4 run | LOOP D FAIL exit=1, build-failed, rc=1 |
| p1.err | loose, empty | 0 B | 2026-12-17 22:52 | n/a | empty |
| p2a.out | loose LOOP D | 235 B | 2026-12-17 23:01 | c21P4 run | LOOP D PARTIAL exit=0, "ESP-IDF not present"; PIPELINE PARTIAL rc=4 |
| p2b.out | loose LOOP D | 274 B | 2026-12-17 23:02 | c21P4 run | LOOP D FAIL, "printed no IDFBUILD line (rc=1)", rc=1 |
| p2c.out | loose LOOP D | 248 B | 2026-12-17 23:04 | c21P4 run | LOOP D FAIL, "export.sh-failed", rc=1 |
| tmp | ESP-IDF temp dirs (esp_idf_activate_mfares etc.) | 24K | 2026-12-17 22:54 | n/a | n/a |

## Notes
- k1tree and t1tree are standalone repositories (own .git directories), not worktrees of the main repo; commit 6bc76f4 is not resolvable in the main repo, so their branch origin is unknown.
- c21P4 is the cycle-21 worktree (claude/c21-P4) with uncommitted deletions of boards/waveshare_p4_10in/bench_board.cpp, idf/flash_board.sh, idf/main/bench.*, idf/tools/bench_cycle.py and others. Treat as work-in-progress state; not a cache artifact to clean without the owner.
- Mutation ids M17/M18/M19 come from mut-r212/run_mut.sh and mut-r212/mut.log (checked).
- Loop-D verdicts for V: .loop-D.out and .loop-D.out.err are 0 bytes; firmware/idf-waveshare_p4_10in.out is empty. No verdict. Reported as unknown.
- Nothing was built, run, deleted or modified.

## Commands with results (abbreviated)
- `git -C V rev-parse HEAD` -> 9b4c028; `git -C V status -s | wc -l` -> 0.
- `git -C c21P4 status -s` -> 31 lines; `git -C c21P4 diff --stat | tail -1` -> 31 files changed, 61 insertions(+), 1296 deletions(-).
- `diff -rq <excludes> V <dir>`: k1tree 4 onlyV/2 differ src; t1tree 8 onlyV/18 differ; mut-r212 16/3/20; mut-b1 57 onlyV; mut-b2 38; mut-b5 65; mut-v/tree/pristine 36/5/0.
- `git -C <dir> log` (k1tree, t1tree) printed base/b/c commits.
- `git branch --contains 6bc76f4` in main repo: malformed object name.
- `sed -n` spot-checks: mut.cpp:59 blank line; V board file:59 `case 29:`; V platform.cpp:33 gpio_install_isr_service; mut-b1 platform.cpp has 0 matches.

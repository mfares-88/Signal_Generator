# Scout: ~/.cache/sg-c20 inventory (read-only, no build, nothing modified)
Main repo: /home/mfares/0.Projects/00.Signal_Generator, HEAD 99a0919 on claude/loving-bell-nf5984.
Total size of ~/.cache/sg-c20: 12G (`du -sh`). Top-level entries: 60 (`ls -la`).

## Commands and actual results (summary)
- `git worktree list` (main repo): lists main, ~/.cache/sg-c21/V (9b4c028), c20L (2afcf3a), c20Wui (d895a49), c21P4. NO sg-c20 entry is a worktree.
- `git -C <dir> rev-parse --show-toplevel`: returns the dir itself for fw1 fw2 fw3 g1b gm1 gr2fix lvgl-ui w1fix (own .git dir, origin github mfares-88/Signal_Generator). Not a repo for L L3 L4 L5 L6 arch-pipe bench kbd keyfix w1fix-mine.
- Clone HEAD ancestry vs main 99a0919 (`git merge-base --is-ancestor`): all 8 clone HEADs are ancestors of main with 0 clone-only commits.
- `diff -rq` on source dirs (core lib src boards test sim studio platform adapters ports contracts include), excluding .pio build* node_modules .pipeline* graphify-out managed_components: kbd 19 entries differ, keyfix 12 differ (against current main tree, which is newer than both; kbd/keyfix have no git so their base commit is unknown).

## Table
| Entry | Kind | Size | Newest file (mtime) | Source / base | Last result (matching log) |
|---|---|---|---|---|---|
| fw1 | git clone, HEAD 9ae8e1f | 1.3G | 2026-12-17 19:29 | main history, 8 commits behind main | LOOP D PASS 19:21 (fw1-build1.log); LOOP C 67/67 PASS 19:29 (fw1-logic.log) |
| fw2 | git clone, HEAD 01961d8 | 1.3G | 22:24 | main, 6 behind | LOOP D PASS 22:12 (fw2-build3.log, image 1713216); LOOP C 67/67 PASS 22:24 (fw2-logic2.log) |
| fw3 | git clone, HEAD 0eff1ee | 1.4G | 22:48 | main, 5 behind | LOOP B PASS 22:48 (fw3-studio2.log; fw3-studio.log 22:46 was FAIL, superseded); LOOP D PASS 22:33 (fw3-build1.log); LOOP C 67/67 PASS 22:43 |
| g1b | git clone, HEAD ec3942f | 1.4G | 2026-12-17 19:10 | main, 10 behind | LOOP B PASS in .pipeline-g1b-b/.loop-B.out 19:01 (loopb.log 18:58 FAIL superseded); LOOP D PASS 19:10 (loopd.log, image 1671920); LOOP C PASS (in-dir) |
| gm1 | git clone, HEAD eeeb34a | 1.7G | 2026-12-17 18:44 (all.txt, untracked) | main, 11 behind | in-dir: LOOP A PASS 29/29 and LOOP B PASS, PIPELINE PASS pass=4 fail=0 (all.txt 18:44) |
| gr2fix | git clone, HEAD e336098 | 542M | 23:28 | main, 4 behind; uncommitted G-R2 fixes (12 M files) copied by gr2fix-sync.sh | LOOP D PASS 23:10 (image 1714864); LOOP C 67/67 + D PASS 23:25 (build2); LOOP B PASS 23:28 (studio) |
| lvgl-ui | git clone, HEAD d895a49 | 1.6G | 2026-12-17 17:15 | main, 21 behind; 9 uncommitted files | in-dir LOOP A PASS 29/29 (.pipeline/sim); no loose log |
| w1fix | git clone, HEAD c48b024 | 1.6G | 17:31 | main, 20 behind; 3 M files in lib/wifi_link | LOOP D PASS 17:31 (w1fix-build2.log, image 1671760) |
| kbd | plain tree (no .git) | 1.3G | 2026-12-17 21:47 | unknown base; 19 source files differ from main | in-dir LOOP A PASS (sim 7/7), LOOP D PASS (.pipeline-u0, image 1621280), LOOP C PASS 50/50; no loose log |
| keyfix | plain tree (no .git) | 66M | 23:29 | unknown base; 12 source files differ from main | LOOP C FAIL 23:19 (keyfix-logic.log, 0 LOOP lines) superseded by LOOP C PASS 68/68 at 23:29 (keyfix-logic2.log); LOOP B NOT-RUN 23:29 (keyfix-studio.log: studio deps missing, npm ci) |
| L | empty dir | 4K | none | n/a | none (unknown: no content) |
| L3 | scratch, no git | 7.5M | 17:43 (logic.out) | bak/AppProfile.cpp differs from main | LOOP C PASS 67/67 (logic.out) |
| L4 | scratch, no git | 48K | 18:04 (loopc.log) | run.bak, main.cpp.bak, tool.* | LOOP C PASS 67/67 (loopc.log) |
| L5 | scratch, no git | 260K | 18:24 | device.js.bak, link.js.bak, probe.mjs, self.sgpk | none (no result log; self.out not checked) |
| L6 | scratch, no git | 8K | 18:29 (studio.stdout) | studio.stdout / stderr | LOOP B PASS (studio.stdout); stderr 0 bytes |
| arch-pipe | pipeline output, no git | 2.1M | 18:37 | studio/ outputs | arch-pipe.log: LOOP B PASS, PIPELINE PASS 1/0/0 (18:37) |
| bench | bench data, no git | 4.1M | 17:47 | pre-c20W-full-4MB.bin + pre.sha256 | sha256 of .bin matches pre.sha256 (0311438422d9...) |
| w1fix-mine | 3 loose source copies | 76K | 17:27 | wifi_creds.cpp/.h identical to w1fix and main; wifi_link.cpp identical to w1fix, differs from main | none |
| w1fix-head.elf | Xtensa firmware ELF | 23M | 17:30 | from w1fix .pipeline-head | LOOP D PASS image 1668704 (w1fix-head.log 17:28) |
| Executor.bak | loose C++ copy | 28K | 18:43 | identical to main core/app_core/Executor.cpp | none |
| f.txt, h.txt | loose text dumps (AcquireSPI symbol text) | 488K each | 17:34 | n/a | none (unknown purpose) |
| t_exec, t_exec_m, t_prof, t_prof_m | ELF x86-64 test binaries | 1.3M/104K/1.7M/96K | 18:42-18:44 | no source dir; probably built from L4/L3 | unknown: no log |
| test_link_base64, test_link_session, test_link_ws | ELF x86-64 test binaries | 508K/4.4M/1.4M | 18:45-18:48 | probably built from L3 test_link_* | unknown: no log |

## Loose logs and scripts (all contents read with tail)
- arch-pipe.log 18:37: LOOP B studio PASS exit=0 scope=editor+link link=PASS webserial=hardware-deferred.
- fw1-build1.log 19:21 / fw1-logic.log 19:29: D PASS, C PASS 67/67.
- fw2-build1..3.log 21:52, 21:55, 22:12: D PASS (image 1712608, 1712592, 1713216). fw2-logic.log 22:06 and logic2 22:24: C PASS 67/67.
- fw3-build1.log 22:33: D PASS image 1713808. fw3-logic.log 22:43: C PASS 67/67. fw3-studio.log 22:46: B FAIL (sim_device CMake error, path under sg-c20). fw3-studio2.log 22:48: B PASS.
- gr2fix-build1.log 23:10: D PASS image 1714864. gr2fix-build2.log 23:25: C PASS + D PASS. gr2fix-studio.log 23:28: B PASS.
- gr2fix-sync.sh 23:06: rsync of lib/link_fw, lib/wifi_link and 4 src files from main tree into gr2fix.
- keyfix-logic.log 23:19: C FAIL (0 LOOP lines). keyfix-logic2.log 23:29: C PASS 68/68. keyfix-studio.log 23:29: B NOT-RUN (npm --prefix studio ci missing).
- loopb.log 18:58: B FAIL (sim_device CMake error, path under sg-c20/g1b-b). loopd.log 19:10: D PASS image 1671920.
- sync.sh 18:41: rsync --delete from main tree into g1b/ excluding .pio, .pipeline*, captures, graphify-out (note: --delete).
- w1fix-build1.log 17:27 and build2.log 17:31: D PASS image 1671760. w1fix-head.log 17:28: D PASS image 1668704.

## Findings
- Clones (fw1 fw2 fw3 g1b gm1 gr2fix lvgl-ui w1fix) have deleted tracked files (captures/, graphify-out/ shown as D in git status, e.g. fw1 1201 graphify-out and 81 captures entries). Not source; no effect on results recorded.
- Superseded logs: fw3-studio.log, loopb.log, keyfix-logic.log are FAIL but followed by PASS runs; they should not be read alone.
- Unknown: kbd and keyfix base commits (no git); t_* and test_link_* binaries (no source or log); L5 and f.txt/h.txt results.
- Scope note: `-x build*` pattern and per-dir `du -sh` used; no build, no pipeline run, nothing deleted or modified.

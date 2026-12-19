# Scout report: cycle 20 / 21 report inventory and status lines

Read-only. Nothing built or modified. Graphify was not run: `graphify: command not found` (fallback to ls, diff and grep).
Paths: MAIN = /home/mfares/0.Projects/00.Signal_Generator ; P4 = /home/mfares/0.Projects/00.Signal_Generator-c21P4

## 1. Listings (mtime from ls -la --time-style=+'%F %T')

MAIN `_1.Plans/.cycle20-reports/` (sorted by time, abbreviated)
- 2026-12-17 14:36:12 scout-trackL.md; 14:36:56 scout-trackW.md; 14:58:20 plan-refute-ownership-races.md; 14:58:32 plan-refute-storage-secrets.md; 14:59:21 plan-refute-protocol-parity.md; 15:23:28 plan-refute-rev2-races.md; 16:03:23 plan-refute-rev3-fsm-board.md
- 16:27:30 G1-progress.md; 16:58:26 W1-progress.md; 16:59:18 W2-progress.md; 17:05:19 diff-refute-W-secrets.md; 17:07:55 diff-refute-W-races.md; 17:34:16 W1fix-progress.md; 18:31:58 L-progress.md; 18:35:09 acceptance.sh
- 19:11:08 G1b-progress.md; 19:32:05 FW1-progress.md; 21:47:44 W-kbd-progress.md; 22:24:31 FW2-progress.md; 22:49:16 FW3-progress.md; 22:53:58 diff-refute-FW-parity.md; 22:55:17 diff-refute-FW-races.md; 22:57:09 diff-refute-FW-storage.md
- 23:04:56 orchestrator-notes.txt; 23:28:38 GR2fix-progress.md (latest)

P4 `_1.Plans/.cycle20-reports/` (all 17 entries carry mtime 2026-12-17 20:44:00, i.e. a copy time, not work time)
- Same names as MAIN except: no FW2-progress.md, FW3-progress.md, GR2fix-progress.md, W-kbd-progress.md, diff-refute-FW-parity.md, diff-refute-FW-races.md, diff-refute-FW-storage.md (these exist only in MAIN).
- orchestrator-notes.txt present in both but differs (MAIN 4745 B; P4 1818 B).
- Identical by `diff -rq` apart from the above: G1, W1, W2, L, W1fix, G1b, FW1 progress, acceptance.sh, plan-refute-*, diff-refute-W-*, scout-track*.

P4 `_1.Plans/.cycle21-reports/` (17 entries, latest first by mtime; not present in MAIN)
- 2026-12-17 23:26:34 B-progress.md (19618 B); 23:14:09 diff-refute-V-isr.md; 23:13:52 diff-refute-V-races.md; 23:13:15 diff-refute-V-board.md; 22:24:35 architect-progress.md; 21:52:11 plan-refute-rev3.md; 21:42:49 U-P4-spike-check.ok (129 B); 21:19:41 plan-refute-board-independence.md; 21:18:58 plan-refute-ownership-races.md; 21:15:51 plan-refute-isr-timing.md; 20:45:23 scout-inventory.md
- Note: the `ls` total showed 17 names; the list above is the set printed.

MAIN `_1.Plans/.cycle21-reports/`: DOES NOT EXIST (`No such file or directory`). Cycle 21 reports exist only in P4.

## 2. Status lines (verbatim, with line numbers)

### MAIN .cycle20-reports

GR2fix-progress.md (37 lines; mtime 23:28:38). FINISHED: has Final section with loop verdicts.
- 15: `## Status (turn-limit checkpoint)`
- 29: `## Final (build copy = HEAD e336098 + the files above; main tree files identical, cmp checked)`
- 30: `- Loops C+D run 2: LOOP C PASS 67/67; LOOP D PASS image 1,714,864 ram 79,408 warnings 0 (same figures as build 1).`
- 34: `Loop B run 1 NOT-RUN (studio deps missing in the copy); node_modules copied from fw3; run 2 PASS editor+link` (run 2 verdict on the following line)
- Hardware-deferred list at file end.

diff-refute-FW-storage.md (86 lines; mtime 22:57:09). FINISHED at turn limit.
- 4: `Status: finalized at turn limit. Counts: critical 0, major 2, minor 3. Unchecked items listed at the end.`
- 82: `## Not checked (turn limit)`

diff-refute-FW-parity.md (54 lines; mtime 22:53:58). FINISHED at turn limit, no counts header. Verdict: unknown.
- 52: `## Not checked (turn limit)`
- Findings section at line 4 (`## Findings`); no severity counts line found.

diff-refute-FW-races.md (62 lines; mtime 22:55:17). FINISHED at turn limit, no counts header. Counts: unknown.
- 8: `## Findings`; 10: `### F-R1 (minor) profile.status reads executor fields on the link task while the owner writes them`; 24: `### F-R2 (minor) the single-issuer invariant behind the lock-free store reads is not enforced`
- 56: `## Not checked / deferred`

FW2-progress.md (43 lines; mtime 22:24:31). FINISHED.
- 43: `- Loop C: PASS 67/67 (build 3). FW2 (corrected, one client per port) complete: not committed, not flashed.`

FW3-progress.md (36 lines; mtime 22:49:16). FINISHED.
- 22: `- Loop D build 1: PASS image=1,713,808 ram=79,384 warnings=0. SIZE ram_delta=4,776 fw_room_ram=616`
- 36: `- FW3 complete: not committed, not flashed. Main tree files identical to the build copy (diff checked).`

W-kbd-progress.md (14 lines; mtime 21:47:44). FINISHED.
- 12: `Loop A (copy ~/.cache/sg-c20/kbd): PASS 30 scenarios, findings 0. Loop D: PASS.`

### P4 .cycle21-reports

B-progress.md (217 lines; mtime 23:26:34). Stopped at a gate boundary, not mid-task.
- 5: `## Gate reached`
- 6: `**B5 at its boundary** (B4 and B5 done in one run, per orchestrator). B3 committed (9d1ee4a). Next gate is V`
- 10 (B4 row D.1): `IDFBUILD waveshare_p4_10in PASS app_bytes=983808 ... warnings=0 ... idf=v6.0.2`
- 34: `- bench_cycle.py --selftest -> SELFTEST pass=7 fail=0`
- Last line (217) gives the next step (gate V, then gate F).

diff-refute-V-board.md (64 lines; mtime 23:13:15). FINAL at turn limit.
- 3: `Diff: c21-base..HEAD (90e02cc). Status: FINAL (turn limit; unchecked items listed at the end).`
- 35: `1. minor | idf/flash_board.sh:53-56 | The PASS check reads the last IDFBUILD line ...`
- 60: `## Not checked (turn limit)`

diff-refute-V-isr.md (57 lines; mtime 23:14:09). FINISHED at turn limit.
- 5: `## Counts`; 6: `critical 0, major 0, minor 1. Several items unchecked (listed at the end).`
- 10: `### F1 (minor) GPIO ISR service failure is discarded; capture then gets no interrupts and nothing says so`
- 53: `## Not checked (turn limit)`

diff-refute-V-races.md (71 lines; mtime 23:13:52). FINISHED at turn limit, no counts header. Counts: unknown.
- 6: `## Findings`; 49: `## Checked and found sound (no finding)`; 66: `## Not checked (turn limit)`

architect-progress.md (102 lines; mtime 22:24:35). Plan written; last status block.
- 28: `## Status at hand-back (2026-12-17)`
- 96: `## Rulings after gate B1 (2026-12-17), plan §21`

U-P4-spike-check.ok (mtime 21:42:49): `U-P4.1 PASS` / `U-P4.2 PASS (90 deg kept)` / `U-P4.3 PASS` / `U-P4.4 PASS (no tearing)`. Gate U passed.

### Plan: P4 worktree `_1.Plans/21.P4-IDF-Port_plan.md` (status sections only)
- 3: `> Cycle 21. **Rev 4** (architect, 2026-12-17): rev 3 plus the round-2 review`
- 7.1 Gates (heading line 483); 507: `Everything up to V needs no board. Gate U is passed; F waits for V and for the marker file.`
- 16 (§16 Q1, line 771): `ANSWERED: all four PASS.` Gate U passed.
- 16 (§16 Q12, line 782): `**OPEN.** Default in use: no; loop D gates are judged on the bench PC`
- 21 (§21 heading, line 929): `## 21. Rulings after gate B1 (2026-12-17)`

## 3. Summary
- Cycle 20 (MAIN): all progress files finished. FW-storage: 0 critical, 2 major, 3 minor. FW-parity and FW-races: finished at turn limit, counts unknown.
- Cycle 21 (P4 only): B-progress stopped at gate B5 boundary; gate V refutes V-board (minor 1) and V-isr (minor 1) finished at turn limit; V-races finished at turn limit, counts unknown. Gate V is not recorded as complete; gate F has not started (no flash evidence in these files).
- Gate U passed (U-P4 marker, 4 PASS). Q12 (cloud ESP-IDF install) is OPEN.

## 4. Undetermined
- Verdict for diff-refute-FW-parity.md and diff-refute-FW-races.md: unknown.
- Verdict for diff-refute-V-races.md: unknown.
- Whether gate V was closed by the orchestrator after these refutes: unknown (no file found recording it).

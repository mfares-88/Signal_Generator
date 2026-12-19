# Inventory after the Dec 17 cut-off (Session B, guide v2 Part 10, steps 1-7)

Written 2026-12-19 by the Session B orchestrator. Read-only session: no build, pipeline, flash, resume or
agent restart. Interrupted Dec 17 agents are recorded here and were not restarted (user instruction).
Evidence: scout reports in `_1.Plans/handoff-log/session-b/scout-*.md`. "Checked" below means the
orchestrator reproduced the claim with sed/grep/diff/git. Scout errors found by those checks are listed in §8.
Times are Cairo (UTC+2) unless marked Z.

## 1. Saved outputs (step 1)

- Source: `~/sg-agent-outputs-2026-12-17/-home-mfares-0-Projects-00-Signal-Generator/f2a995e5-.../tasks/`
  (the /tmp copy is gone). 186 plain files (background shell outputs, 1.5 MB) plus 166 symlinks to
  subagent transcripts (167 MB, targets intact under `~/.claude/projects/.../f2a995e5-.../subagents/`).
- Copied to `_1.Plans/handoff-log/old-session-task-outputs/`: the 186 plain files, plus
  `_subagent-transcript-links.tsv` (task id, start time, last write, target path). The 167 MB of transcripts were
  not copied into the repo; they stay at the durable path above. Checked.

## 2. Code state (step 2; scout-git.md)

| Worktree | Branch / HEAD | Uncommitted | Unpushed |
|---|---|---|---|
| main repo | claude/loving-bell-nf5984 @ 99a0919 | 10 tracked edits (core/app_profile, core/rec_store/PackStore, test/*, settings.local.json, orchestrator-notes.txt, graphify stamp) + untracked `test/test_rec_store_wedge.cpp`, `captures/cycle20/`, 8 `.pipeline-*/` | 4 vs origin (8297953, f61ef67, 99a0919, 1145053). Checked |
| 00.Signal_Generator-c21P4 | claude/c21-P4 @ 9b4c028 | none (checked: `git status -s` empty) | 10 vs origin/claude/c21-P4. Checked |
| 00.Signal_Generator-c20L | claude/c20-L @ 2afcf3a | see scout-git.md | no upstream |
| 00.Signal_Generator-c20Wui | claude/c20-Wui @ d895a49 | see scout-git.md | no upstream |
| ~/.cache/sg-c21/V | detached @ 9b4c028 | see scout-git.md | n/a |

- No stashes. `gh` is not installed: pull request state cannot be checked from here.
- The main-repo core/test edits are exactly the keyfix agent's work (checked: `diff -rq` keyfix core/ and test/
  against main core/ and test/ = identical, ignoring `__pycache__`). See §4 item 2.

## 3. Isolated build copies (step 3; scout-cache-c20.md, scout-cache-c21.md)

- `~/.cache/sg-c20/` (54 entries): git clones fw1, fw2, fw3, g1b, gm1, gr2fix, lvgl-ui, w1fix (each a few commits
  behind main; logs mostly PASS); plain trees kbd and keyfix (no .git); scratch dirs L*, arch-pipe, bench (S3
  pre-flash 4 MB backup, sha matches); loose ELF/test binaries; logs. Superseded FAIL logs (fw3-studio, loopb,
  keyfix-logic) are followed by PASS runs. The c20 scout stopped at its turn limit, but its table covers every entry.
- keyfix last results: loop C PASS 68/68 (keyfix-logic2.log 23:29); loop B NOT-RUN (`npm ci` missing in the copy).
- gr2fix: D PASS image 1,714,864; C PASS; B PASS (23:10-23:28). Same content as commit 1145053.
- `~/.cache/sg-c21/` (41 entries): V (git worktree, detached at 9b4c028, gate V run copy), mut-* (mutation
  checks), t1tree/k1tree/t1/t1m, sim-*, out-*, idf-component-cache, p1/p2a-c outputs (loop D FAIL/PARTIAL on
  P4: build-failed, ESP-IDF not present, no IDFBUILD line, export.sh failed; 23:00-23:04; no later passing
  P4 loop D found).
- **Hazard:** `~/.cache/sg-c21/c21P4` is a plain copy of the c21P4 worktree folder, made before 9b4c028. Its `.git`
  file still points to the real worktree's gitdir, so `git` run there reads the real worktree's index (shows
  31 "changes", 1296 deletions, that are only staleness). Do not run git write commands in it. Checked.

## 4. Agents cut off on Dec 17 (step 5; scout-agents.md)

The session hit the 5-hour limit. Each transcript below ends in `rate_limit_error` (checked with tail).

1. **Cycle 21 architect** (a010d601c3dd053be), started 23:29:29, stopped 23:29:42. Never got past its opening
   prompt (described there as a draft), so it produced no plan revision and wrote no report. Last architect status
   is `architect-progress.md` (22:24, c21P4 worktree). Not restarted.
2. **firmware-core keyfix "AppProfile lent key lifetime"** (a57be97087335fb1d), dispatched 22:50, stopped 23:30:43.
   No handback, no report file, **no review** (no G-R2 or other refuter covered it). It edited the
   **main worktree directly** (AppProfile.cpp/h, PackStore.cpp/h, test_app_profile.cpp, rec_ram_file.h,
   native_tests.manifest, new test_rec_store_wedge.cpp; 273+/73-), and its copy ~/.cache/sg-c20/keyfix is
   identical. Loop C 68/68 PASS in the copy; loops B and D NOT-RUN. Uncommitted. Not restarted.
3. **build-runner gate V `run_pipeline --all`** (a5bc00ec69aece537) on a clean copy of 9b4c028 (~/.cache/sg-c21/V),
   started 23:27, stopped 23:30:51. `V-run1.txt` holds only `LOOP C logic PASS 68/68` (checked). No loop A, B or D
   result; `.loop-D.out/.err` empty. **Gate V's pipeline did not complete.** Not restarted.
4. **Gate V refuters** (23:07-23:08), all three finished, each at its turn limit with some items left unchecked:
   V-board critical 0 / major 0 / minor 8; V-isr 0/0/1; V-races 0/0/5 (count lines checked). Commit 9b4c028
   ("gate V fixes ... refuter reports V (0 crit, 0 major)") came after them.
5. **G-R2 platform fix round** (platform-esp, 22:57): finished; its content is commit 1145053 (gr2fix copy = 1145053,
   no differences). The G-R2 refuters (22:50: ownership-races, protocol-parity, storage) reviewed the *pre-fix*
   state; **no review of the fix round itself is recorded** (unverified).
- Other agents writing after 22:45: 13 in total, 10 finished (list in scout-agents.md).

## 5. Report and progress files (step 4; scout-reports.md)

- `.cycle20-reports/` differs between the main repo and c21P4. The main repo has FW2/FW3/GR2fix/W-kbd progress and
  3 FW diff-refutes. `.cycle21-reports/` (17 files) exists only in c21P4.
- GR2fix-progress.md:22 (checked): "NOT fixed here (contract/architect): parity F4 ..., F5 ..., F6 ...".
- FW-storage refute: critical 0, major 2, minor 3. FW-parity: F4-F6 minor (lines 21/26/31, checked). FW-races:
  F-R1, F-R2 minor; no counts header.
- 21.P4 plan (c21P4) status: Rev 4 (line 3); gates §7.1 line 507 "Everything up to V needs no board. Gate U is
  passed; F waits for V and for the marker file."; §16 Q12 (cloud ESP-IDF) OPEN (line 782); §21 rulings after
  gate B1 (line 929). B-progress stopped at the gate B5 boundary. Gate F not started.

## 6. Rulings waiting on the architect (step 6; scout-rulings.md)

| Topic | State | Where | Options / note |
|---|---|---|---|
| Parity F4 (over-long TCP line gets BAD_FRAME before caps; conflicts with ruling R-L2) | **open** | diff-refute-FW-parity.md:21; GR2fix-progress.md:22 | change the code to match R-L2, or change the contract/R-L2 |
| Parity F5 (FW3 engine-error mapping not in the contract, no test) | **open** | :26 | add it to the contract plus a test, or drop the mapping |
| Parity F6 (WS client replace differs between board and sim) | **open** | :31 | align sim to board or board to sim; record in contract |
| 2xB heap check (P4 port) | decided and implemented | commit 9b4c028; display_waveshare_p4_10in.cpp:226,230 | plan row OR-F2 (line 839) does not state the number: back-fill |
| Store size rule | decided in docs, implemented per progress | plan 20 lines 118, 434, 1311 | two overlapping rules (40% cap vs free+pack room) not reconciled in any document |
| WS TOO_LARGE | implemented | commit 1145053; lib/wifi_link/link_sessions.cpp:279-282 (checked) | none open |

## 7. Old transcript (step 7; scout-transcript-1.md, scout-transcript-2.md)

Not recorded in any plan, report or commit:
- 12-16 22:51 user: "commit cycle 16, and push the current codebase to remote" (with requirements.txt); 22:59
  user: "open a pull request to merge into main" (checked: both in transcript, queue-operation/user entries).
  The remote has origin/claude/loving-bell-nf5984 (at 1145053's parent e336098). PR existence unverified (no gh).
- 12-17 00:37 user: back up the P4 factory demo before flashing; 00:59 "the p4 backup is stalled" (checked).
  Outcome: `captures/p4-backup/p4-factory-demo-full-32MB.bin` exists (01:30, 32 MB). Its .sha256 is tracked
  (commit fedf512), the .bin is not tracked. Checked.
- 12-17 00:37 user: KiCad 10.0.9 installed (already in auto-memory, not in plans).
- 12-17 16:13: plan rev 4 accepted without a second review (commit 3d8ad82 records rev 4 only).
- 12-17 17:44 (15:44Z, checked): orchestrator deviation "No UTF-8 check on WebSocket text" (inbound text not
  rejected). FW2-progress.md:16-17 records that outbound invalid UTF-8 bytes are replaced by '?'. These may be two
  directions rather than a contradiction. Neither is in plan 20.
- 12-17 21:42: the P4 plan moves every other interrupt to the other core (also 19:52Z: the architect's
  concerns about the interrupt-to-other-core scheme were cleared). Not in 21.P4 plan or cycle 21 reports
  (unverified beyond grep).
- G5 deviation (66 vs 60 lines) and "Plan rev 2 accepted" are not in report files (scout-transcript-1).
Recorded elsewhere: 17:00 core-folder check, 17:38 R-1..R-3, 18:40 R-L1..R-L5 and most user decisions (plans 15.a,
17.a, 18.a).
Old session end: user "/exit" at 00:46 on 12-18 after the limit message; one background shell notice at 12-18 14:11.
The transcript file's mtime is Dec 19, but its last entry is Dec 18.
Not covered: transcript-1 did not check the cycle 14 PASS-with-deviation rows; transcript-2 did not search
the 15:17 "simulator controlled from its own input" change.

## 8. Scout claims corrected by orchestrator checks

- cache-c21: claimed the c21P4 worktree has 31 uncommitted changes. Wrong: that is the stale copy
  ~/.cache/sg-c21/c21P4; the real worktree is clean.
- reports: claimed V-races counts unknown and V-board minor 1. Wrong: V-board 0/0/8, V-races 0/0/5.
- transcript-1: claimed the P4 backup is not recorded. Partly wrong: the backup exists and its sha256 is committed.
- rulings: cited lib/link_fw/link_sessions.cpp. Correct path is lib/wifi_link/link_sessions.cpp.

## 9. Open for the user / next cycle

1. Keyfix edits in the main worktree: unreviewed, loops B/D not run. Review and verify before commit, or move them
   aside. The step-10 handoff commit will not include them unless you say so.
2. Gate V: the pipeline stopped after loop C, so a rerun of `run_pipeline --all` on 9b4c028 is needed to close it.
3. F4-F6 rulings and the store-size reconciliation go to the architect; the cycle 21 plan revision was never
   made.
4. The 12-16 push and PR requests predate the current CLAUDE.md rule ("push only when asked in this session");
   treat them as expired unless you renew them.
5. 10 unpushed commits on claude/c21-P4; branches c20-L and c20-Wui have no upstream.

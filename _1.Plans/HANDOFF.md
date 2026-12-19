# Handoff: cycle 21 (with cycle 20 tail), written 2026-12-19 17:50 (Cairo) by session B (inventory)

First handoff under guide v2. It is built from the read-only inventory
`_1.Plans/handoff-log/2026-12-18-inventory.md`; anything not checked there is marked "unverified".
No agent of the Dec 17 session was resumed or restarted.

## Where the code is
- Repo branch: claude/loving-bell-nf5984 (cycle 20). HEAD is this handoff commit, on top of 99a0919. Pushed: yes, at
  the end of this session. Dirty, deliberately left uncommitted: the keyfix edits (core/app_profile/AppProfile.cpp/.h,
  core/rec_store/PackStore.cpp/.h, test/test_app_profile.cpp, test/rec_ram_file.h, test/native_tests.manifest,
  untracked test/test_rec_store_wedge.cpp), .claude/settings.local.json, the graphify stamp,
  _1.Plans/.cycle20-reports/orchestrator-notes.txt, captures/cycle20/, .pipeline-*/.
- Worktree /home/mfares/0.Projects/00.Signal_Generator-c21P4 on claude/c21-P4, HEAD 9b4c028, clean. Pushed at
  the end of this session (it had 10 commits not on the remote).
- Worktrees c20-L (2afcf3a) and c20-Wui (d895a49): no upstream, left alone. ~/.cache/sg-c21/V: detached at 9b4c028
  (gate V run copy).
- Build copies: ~/.cache/sg-c20 (54 entries) and ~/.cache/sg-c21 (41 entries), described in inventory §3.

## Cycle goal
Cycle 21: ESP32-P4 port, slice 1, the application on the Waveshare 10.1" under ESP-IDF v6.0.2
(c21P4 worktree `_1.Plans/21.P4-IDF-Port_plan.md`, Rev 4). Cycle 20 (link protocol, WiFi settings) is done except
for the keyfix and the open parity rulings.

## Done this cycle
- T1, the native test for the P4 board file: loop C 68/68 (commit f29d042).
- B4+B5: capture compat names, bench/fault images, flash_board.sh (commit 90e02cc). K1 (board.h comments) and the
  B1 fix round finished (unverified beyond the earlier handoff note).
- Gate V fixes (commit 9b4c028). Gate V refuters (c21P4 `.cycle21-reports/`): V-board 0 critical/0 major/8 minor,
  V-isr 0/0/1, V-races 0/0/5. All three ended at their turn limit with some items unchecked.
- Cycle 20 G-R2 platform fixes, including the WS TOO_LARGE backstop (commit 1145053). Loop D PASS, image 1,714,864;
  C 67/67; B PASS.
- Session A consolidation (commits 8297953, f61ef67, 99a0919).
- P4 factory demo backup: captures/p4-backup/p4-factory-demo-full-32MB.bin (the .sha256 is in git, the .bin is not).

## In progress or interrupted
(Interrupted agents are not resumed. Start fresh with the report file.)
- **Keyfix, "AppProfile lent key lifetime"** (firmware-core): stopped at the 5-hour limit on Dec 17 23:30. No
  handback, no report, no review. Its edits are in the main worktree (listed above), identical to
  ~/.cache/sg-c20/keyfix. Loop C 68/68 PASS in the copy; loops B and D NOT-RUN. Left: review, loops B and D, commit.
- **Gate V `run_pipeline --all`** (build-runner, on ~/.cache/sg-c21/V at 9b4c028): stopped 23:30. Only loop C ran
  (68/68 PASS, V-run1.txt). Loops A, B and D have no result. Left: the whole run.
- **Cycle 21 architect plan revision**: stopped 13 s after start. Nothing written. Last status:
  architect-progress.md (22:24, c21P4). Left: the whole revision.
- **G-R2 fix round review**: the G-R2 refuters reviewed the code before the fix; no review of commit 1145053 is
  recorded (unverified).

## Loop and pipeline state
- claude/loving-bell-nf5984 at 1145053: D PASS, C 67/67, B PASS (gr2fix copy, Dec 17 23:10-23:28). A NOT-RUN in that
  round (not recorded).
- Main worktree with keyfix edits: C 68/68 PASS (keyfix copy, 23:29). B NOT-RUN (npm ci missing in the copy). D NOT-RUN
  (agent stopped). A NOT-RUN.
- claude/c21-P4 at 9b4c028: C 68/68 PASS (gate V copy). A, B, D NOT-RUN (run cut off).
- P4 loop D in c21P4 (p1/p2a-c, Dec 17 23:00-23:04): FAIL / PARTIAL (build-failed, ESP-IDF not present, export.sh
  failed). No later passing P4 loop D found. Whether these runs predate 9b4c028: unverified.
- Hardware: nothing flashed in cycle 21. Gate F not started.

## Open findings
- F4 minor: an over-long TCP line gets BAD_FRAME before caps, which contradicts ruling R-L2
  (`.cycle20-reports/diff-refute-FW-parity.md:21`). Architect ruling needed.
- F5 minor: the FW3 engine-error mapping is not in the contract and has no test (same file :26). Architect.
- F6 minor: WS client replace behaves differently on the board and in the sim (same file :31). Architect.
- Store size rule: two overlapping rules (40% cap, and free plus pack room) that no document reconciles
  (plan 20 lines 118, 434, 1311). Architect.
- FW-storage refute: 2 major, 3 minor (`.cycle20-reports/`). Whether the G-R2 fixes closed them: unverified.
- Gate V minors: 8 + 1 + 5 (c21P4 `.cycle21-reports/diff-refute-V-*.md`), plus items left unchecked there.
- Unrecorded deviations from the Dec 17 transcript (inventory §7). Record or reverse them:
  - "No UTF-8 check on WebSocket text" (17:44). FW2-progress.md:16-17 says outbound invalid bytes become '?'.
  - Plan rev 4 accepted without a second review (16:13).
  - P4: every other interrupt moved to the other core (21:42). Not in the 21.P4 plan.
  - G5 deviation (66 vs 60 lines).
- 2xB heap check: implemented (9b4c028), but plan row OR-F2 (line 839) does not state the number.

## Decisions made (and why)
- Keyfix edits stay uncommitted and out of this commit: they are unreviewed and only loop C ran (user, 2026-12-19).
- The Dec 16 push and PR-to-main requests have expired: push only on the user's ask in the same session (user,
  2026-12-19; CLAUDE.md standing rule 1).
- Push claude/loving-bell-nf5984 and claude/c21-P4 at the end of session B. Leave c20-L and c20-Wui alone (user,
  2026-12-19).
- The old session's 167 MB of subagent transcripts are not copied into the repo. The plain task outputs and a link
  list are in `_1.Plans/handoff-log/old-session-task-outputs/` (the repo stays small and the transcripts stay at
  their durable path).

## Next gate
- Gate V (c21P4): none. It needs no board, only a completed `run_pipeline --all` on 9b4c028 plus the refuter minors
  triaged. The orchestrator acts.
- Gate F (c21P4): bench. It waits for gate V and for the marker file (plan line 507). The user flashes.

## Waiting on the user (asked once, grouped)
- §16 Q12 in the 21.P4 plan (cloud ESP-IDF install) is OPEN. Default in use: no; loop D gates are judged on the
  bench PC. This blocks cloud loop D only.

## Next 3 actions
1. Review the keyfix (refuter wave on the main-worktree core/ and test/ edits listed above), then run loops B and D
   (build-runner). Commit only after both.
2. Gate V: build-runner runs `run_pipeline --all` on a clean copy of 9b4c028 (claude/c21-P4).
3. Start a fresh architect for the cycle 21 plan revision, including rulings on F4 to F6 and the store-size
   reconciliation (input: this file, inventory §6, architect-progress.md).

## Read first (in order)
1. `_1.Plans/handoff-log/2026-12-18-inventory.md` (§4 agents, §6 rulings, §8 scout corrections).
2. c21P4 `_1.Plans/21.P4-IDF-Port_plan.md`: status, §7.1 gates (line 483), §16, §21.
3. c21P4 `_1.Plans/.cycle21-reports/architect-progress.md` and `diff-refute-V-*.md`.
4. `_1.Plans/.cycle20-reports/GR2fix-progress.md` and `diff-refute-FW-parity.md`.
5. Master plan `_1.Plans/11.Master-Execution_plan.md`, the P4 sections only.
6. `tools/bench/README.md`, only before gate F.

## Do not
- No new edits in core/ or test/ until the keyfix is reviewed.
- Never run git in ~/.cache/sg-c21/c21P4. It is a stale copy whose `.git` file links to the real c21P4 worktree.
- Do not resume Dec 17 agents. Start fresh agents from the report files.
- Do not read FAIL logs on their own in ~/.cache/sg-c20 (fw3-studio, loopb, keyfix-logic); later PASS runs supersede
  them.
- Do not run more than 3 to 4 agents at once (on Dec 17 the 5-hour window ran out mid-wave with 13 agents active after 22:45).

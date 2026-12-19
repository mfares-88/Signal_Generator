# Handoff: cycle 21, written 2026-12-19 19:00 (Cairo) by session 4417d967 (orchestrator)

## Where the code is
- Repo branch: claude/loving-bell-nf5984, HEAD 5c91070 before this docs commit (51d25c7 keyfix, 5c91070 agent files).
  Pushed: no (the user said "Do not push"; b1a35b5 and later are unpushed). Dirty, deliberately left uncommitted:
  .claude/settings.local.json, graphify stamp, _1.Plans/.cycle20-reports/orchestrator-notes.txt, captures/cycle20/, .pipeline-*/.
- Worktree /home/mfares/0.Projects/00.Signal_Generator-c21P4 on claude/c21-P4, HEAD 8dff560 (on 0a7ec32), unpushed.
  Dirty, UNREVIEWED, left uncommitted: idf/build_board.sh (writes `SOURCE <sha> <clean|dirty>` into build_board.images)
  and idf/flash_board.sh (refuses a missing, dirty or not-HEAD sha). Report: platform-esp-bench24.md.
- Build copies: ~/.cache/sg-c21/V2 (gate V at 0a7ec32), ~/.cache/sg-c21/v-base (c21-base = 0e41deb). No build running.

## Cycle goal
Cycle 21: ESP32-P4 port slice 1 (c21P4 `_1.Plans/21.P4-IDF-Port_plan.md`, now Rev 7). Close gate V, then gate F (first flash).

## Done this cycle
- Keyfix: AppProfile lent-key lifetime; PackStore F1-F5; open() Io marks store failed; FileOps::noSpace bound in sim
  (commit 51d25c7; reports main `.cycle21-reports/firmware-core-keyfix2.md`, `refute-keyfix-*.md`). C 68/68, D PASS, B PASS 86/86.
- Rulings P-1..P-4 (cycle 20 parity) written and FROZEN by the user (main `.cycle21-reports/rulings-c20-parity.md`). Not implemented yet.
- Plan rev 5 to 7: Q11/Q12 answered, §22 deviations, §23 gate V checklist, §24 bench rulings, §25 P.1 filing, §12a item 7
  source tie (commits 0a7ec32, 8dff560; c21P4 `architect-progress.md`).
- bench_cycle.py per §24: selftest 23/23, mutants M14-M16/M19/M23 killed (8dff560; `platform-esp-bench24.md`, `diff-refute-V3-bench.md`).
- Gate V refuters on 9b4c028/0a7ec32: races, isr, bench, board, bodies; 0 critical, 0 major after §24 (`diff-refute-V2-*.md`).
- Agent files: refuter and build-runner maxTurns 50, report-early and no-stray-build rules, pio PATH (5c91070).

## In progress or interrupted
- Gate V build-runner checklist (§23.3): rows S.1-S.5, D.1-D.11, A.2, A.3 PASS; P.1 FAIL (see Open findings).
  Two build-runners stopped (one at its 25-turn limit, one stopped by the orchestrator at handoff), not resumed.
  Left: every §23.3 row not in c21P4 `.cycle21-reports/build-runner-gateV.md`, incl. loop A, `--all`, §9 mutations,
  rows 22, 23, 26, 26b, 47. Start a fresh build-runner (50 turns) from that report.
- SOURCE tie (build_board/flash_board edits, uncommitted): needs a refuter (flash-safety lens), then row 47 (SOURCE line on
  a real build; was NOT-RUN because the build slot was busy).
- Keyfix wait grep `Verdict|VERDICT|overall` never matches anything: run_pipeline prints `PIPELINE <verdict> pass=..`;
  `overall` is only a shell variable (tools/run_pipeline.sh:728-736). Grep `^PIPELINE` instead. Keyfix itself was complete.

## Loop and pipeline state (as of 2026-12-19 18:50)
- Main tree at 51d25c7: C green 68/68, D green (S3 image 1,716,000), B green 86/86 (link 51/51, fixtures 648/648); A NOT-RUN.
- c21P4 at 0a7ec32: D gate rows green except P.1; S3 image equals c21-base (1,689,184). A, `--all`, §9 NOT-RUN (interrupted).

## Open findings
- P.1 major: loop D gates the P4 at 8,388,608 B (partition), not 2,097,152 B (app); never checks diram_used<=180,000;
  PIPELINE_SELFTEST_APP_LIMIT not applied to P4. Owner build-runner, tools/run_pipeline.sh only; expected `limit=3080192,2097152`;
  M2/M2b must then make P.1 FAIL (plan §25.3).
- P-4 noSpace firmware binding missing in lib/link_fw/pack_file_lfs.cpp (platform-esp).
- Keyfix F5 test has no assertion that fails on HEAD (minor; firmware-core-keyfix2.md).
- bench_cycle gaps (minor): gap/no-period/slots branches and CLI exit map without a case; M25, M30 survive; F3 plan text
  (diff-refute-V3-bench.md, platform-esp-bench24.md).
- V2-bodies minors: srcset stub label "cut C-CAP" vs "awaiting <gate>"; capture README lacks `--channels`; F3 jumper read-back
  hardware-deferred (diff-refute-V2-bodies.md). Flash-script minors F2-F5 (diff-refute-V2-board.md).
- Existing idf/build images lack the SOURCE line: rebuild before gate F.

## Decisions made (and why)
- User: Q11 keep timer priority default; Q12 no ESP-IDF in cloud. P-1..P-4 frozen (2026-12-19).
- Refuter maxTurns 30 -> 50 (user asked): reviewers ran out of turns; report-early rule limits loss on a stop.
- WAITING FOR USER CONFIRMATION: build-runner maxTurns 25 -> 50, with safeguards (one build slot, never hand back with a
  build or server running, work only in the named copy, update report per row).
- WAITING FOR USER CONFIRMATION: rebuild-before-flash rule. flash_board.sh refuses an image whose SOURCE sha is missing,
  dirty or not HEAD; any commit (docs-only too) needs a rebuild before flashing; no override.

## Next gate
- V: none (orchestrator), full §23.3 checklist incl. P.1 fixed, §9 mutations, refuters. Then F: bench, user flashes the P4
  after V passes and the marker file exists.

## Waiting on the user (asked once, grouped)
- Confirm build-runner maxTurns 50 and the rebuild-before-flash rule (blocks committing the SOURCE tie as policy).
- Push: when to push claude/loving-bell-nf5984 and claude/c21-P4 (nothing pushed this session).

## Next 3 actions
1. build-runner: fix P.1 per §25.3, then the remaining §23.3 rows, `--all` and §9 mutations, in one build slot.
2. refuter (flash-safety) on build_board.sh/flash_board.sh; then commit and run row 47.
3. firmware-core implements P-1..P-4 (contracts, core, test, sim); then platform-esp binds noSpace on the board.

## Read first (in order)
1. c21P4 `_1.Plans/21.P4-IDF-Port_plan.md`: status, §23.3, §24, §25.
2. c21P4 `.cycle21-reports/build-runner-gateV.md`, `architect-progress.md` (Rev 7 section).
3. Main `.cycle21-reports/rulings-c20-parity.md`.
4. `tools/bench/README.md`, only before gate F.

## Do not
- Never run git in ~/.cache/sg-c21/c21P4 (stale copy).
- Never start two pipeline runs in one copy; a build-runner did this in V2 (two --logic runs, one log).
- Do not wait on a grep for "Verdict|overall"; use `^PIPELINE`.
- Do not flash existing idf/build images (no SOURCE line).
- graphify update NOT-RUN this handoff: graphify missing and pip blocked (PEP 668); install via pipx or a venv.

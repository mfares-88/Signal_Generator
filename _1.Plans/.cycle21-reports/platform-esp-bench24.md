# platform-esp: plan 21 §24 (bench_cycle.py) and flash source tie (board F1)

Worktree `/home/mfares/0.Projects/00.Signal_Generator-c21P4`, HEAD 0a7ec32. Not committed, not flashed. No idf.py,
build_board.sh, pio or run_pipeline was run (build slot is V2's). No port opened, no esptool call.

## Files edited
- `idf/tools/bench_cycle.py` (§24.1-§24.6)
- `idf/build_board.sh` (SOURCE line; new function `source_tie`, `SRC_PATHS`, `SRC_START`, `write_images` extended)
- `idf/flash_board.sh` (SOURCE check in the step-3 python block; `head_sha` from `git rev-parse HEAD`; header comment)

## Part 1: bench_cycle.py
Test-first: the 20-case selftest (a-t) and the generalised `synth` were written against the old estimator first:
`SELFTEST pass=10 fail=10` (KeyError on the new fields, case q PASS instead of FAIL, etc.). Then the estimator was changed:
- Seed step factored as `seed_step(dq, c_nom, per)`: `k_n <= 0` -> `NOT-DECIDED reason=cycle-ge-line`; `k_n >= per/8` -> `reason=seed`
  (`k_n <= 0` is checked first when both occur).
- A-1: any stress pair `k_n <= 0` -> `FAIL reason=stall`, after step 3, before `quiet_clean`.
- F2: `cum_bound_us = J x (1 + k_s/k)`; `quiet_clean = J <= p0/4 and cum_bound <= p0/2`; reasons `quiet` (J > p0/4) else `cum-bound`.
  CYCLE line prints `cycles_quiet=<k> cycles_stress=<k_s>` immediately before `verdict=`.
- F4: `Parser(argparse.ArgumentParser)` whose `error()` exits 3 with one stderr line; `OSError` on open caught -> exit 3.
- F5: docstring says "a sampled wrap certainly more than half a slot late"; docstring also records the 720-degree/100 RPM limit.
- Fields `c1`, `seed_kmin`, `seed_kmax`, `cycles_quiet`, `cycles_stress` exposed in the fields dict (c1 and seed_k* not printed).
- Selftest: every case checks verdict and reason (absent for PASS); preconditions asserted on computed fields (WRONG if not held);
  an exception is WRONG. Fixed seeds are in the case table (h=22, n=o=2, others as the table).

### Commands and results
- `python3 idf/tools/bench_cycle.py --selftest` (final): `SELFTEST pass=20 fail=0`, all lines `ok`, rc=0.
- `bench_cycle.py /nonexistent --quiet 1:2 --stress 3:4` -> rc=3, one stderr line, no CYCLE line.
  `bench_cycle.py` -> rc=3. `bench_cycle.py x --quiet 5:5 --stress 6:7` -> rc=3. Also `--quiet 1` (malformed) rc=3, a directory as log rc=3.
- CLI on synthetic logs (scratchpad): case-a log -> PASS rc=0; case-d log -> `FAIL reason=lost` rc=1; case-l log -> `NOT-DECIDED reason=cycle-ge-line` rc=2.
- Mutation run (scratchpad copies, one edit each; script `/tmp/claude-1000/s/624265640825/scratchpad/mut.py`), each makes `--selftest` exit 1:
  count check removed, seed guard removed, cycle-ge-line guard removed, `k >= k_s` restored, `cum_bound -> 2J`, cum_bound check dropped,
  `max+J -> max`, `max-J -> max`, `lost != 0 -> > 0`, `c0 := c1`, `lost` from `per/40`, median -> mean, stall rule removed, no unwrap,
  long k from nominal, J halved, and six reason-label swaps (late->lost, count->quiet, cum-bound->quiet, stall->lost, near-limit->late,
  seed->cycle-ge-line): all KILLED.
- "reason checking removed from the selftest harness" (a V3 mutation named in §24.7): removing it from the harness alone changes no outcome on
  correct code, so it cannot make `--selftest` exit 1. Its purpose is covered by the six reason-label mutants above (killed only because the harness
  checks reason). The refuter should apply it as "harness check removed + a reason-only code mutant survives", not alone.

### Deviations and findings
- **Cases n and o use the default +-1 us jitter, not "jitter 0".** With jitter 0 every stamp difference is exact (a cycle is `27 x ticks` whole
  microseconds), `J = 0` exactly, and the precondition `p0/2 - J < max <= p0/2` is empty (the two-sided window needs `J > 0`). Seed 2 with L = 9
  (n: max 9.0 in (7.2, 9.26]) and L = 10 (o: max 10.0 in (9.26, 11.3]) satisfy the preconditions. For the architect to adjust the §24.6 table text.
- Case s prints last (after t); the count is 20. Cosmetic.
- Survivor outside the §24.6 list (minor): `quiet_clean` limit `J <= p0/4` mutated to `J <= p0/2` survives (20/20). The `cum_bound <= p0/2` clause
  covers it whenever `k_s ~ k` (cases f, g still NOT-DECIDED). It differs only for a stress range much shorter than the quiet range. Not killed because §24.6
  fixes the 20 cases; a case with a short stress range would kill it. Architect/refuter to decide whether it is equivalent for B-P4.7.
- Known limit, by design: 720-degree patterns at or below ~100 RPM end `cycle-ge-line`.

## Part 2: flash source tie (§12a deviation for the architect to file)
Orchestrator decision from diff-refute-V2-board.md F1; there is no `--allow-dirty` override.

**Deviation text for §12a:** `build_board.sh` appends one line `SOURCE <git rev-parse HEAD> <clean|dirty>` to `build_board.images` on PASS.
`flash_board.sh` (step 3) refuses, exit 2 with a message, when the record has no single SOURCE line, when it says anything other than `clean`,
or when its sha differs from the current `git rev-parse HEAD` (also when git cannot be read). The images flashed are therefore those of a clean
build of the checked-out commit; the flow becomes commit, build, flash. Old `build_board.images` files (no SOURCE line) are refused, so the existing
`idf/build/*` images need one rebuild before the first flash.

Design points:
- `dirty` = any change or untracked file under `idf platform boards core lib src include ports`, excluding host-only `idf/tools` and `idf/*.sh`
  (these cannot reach the image). Reports, plans and captures do not count. git failure writes `SOURCE unknown dirty` (fails closed).
- `source_tie` is computed at the start of `build_board.sh` (`SRC_START`) and again in `write_images`; if they differ (edit or commit during the
  build), the line records `dirty`.
- Any commit after the build (even docs-only) changes HEAD, so the images are refused until rebuilt. This follows the decision literally; risk below.

### Commands and results (scratch tree `~/.cache/sg-c21/mut-p4s`, own git repo, `--check-only --chip-id-file` only; no port opened)
- `bash -n idf/flash_board.sh; bash -n idf/build_board.sh` -> ok.
- `source_tie` extracted from build_board.sh and run in the scratch repo: clean -> `clean`; edit in `idf/tools` or `idf/*.sh` -> `clean`;
  edit in `boards/`, `core/`; untracked file in `platform/` -> `dirty`; untracked `_1.Plans/` note -> `clean`; no git -> `SOURCE unknown dirty`.
- `write_images` extracted and run: records IDFBUILD line, three IMAGE lines, `SOURCE <sha> clean`; with a source edit after `SRC_START` -> `dirty`;
  with a commit after `SRC_START` -> the new sha, `dirty`.
- New rows (script `~/.cache/sg-c21/mut-p4s/muts.sh`):
  - MV4 no SOURCE line -> rc=2 ("no single SOURCE line")
  - MV4 baseline (SOURCE clean at HEAD) -> rc=0 `FLASH-CHECK OK` (port from sysfs only)
  - MV4b SOURCE dirty -> rc=2; MV4b2 `unknown dirty` -> rc=2
  - MV4c sha of an older HEAD -> rc=2; MV4c2 unrelated sha -> rc=2
  - MV4d missing state field -> rc=2; MV4e two SOURCE lines -> rc=2; MV4f state `CLEAN` -> rc=2
  - MV4g SOURCE line in another position (still one, clean, HEAD) -> rc=0
  - MV4h no git repository -> rc=2 ("cannot read git HEAD")
- Regression, the earlier gate-V rows re-run against the new `flash_board.sh` (script `regress.sh`, baseline images given a clean SOURCE line):
  baseline 0; M9, M13, M1a, M1, M1c, MV1, MV1b, MV1c, MV1d, MV1e, MV2, MV2b, MV2c, MV3, MV3b all rc=2; MV3c rc=0. Same as before.
- Not run: `build_board.sh` itself (the build slot is V2's); only its two new functions were exercised by extraction. Hardware-deferred: any real flash.

## Risks
- Docs-only commits force a rebuild before flashing (literal reading of the decision). If that is too strict, the alternative is to compare only
  the source-path tree (`git rev-parse HEAD:<paths>`), which needs an architect decision; not done.
- `build_board.sh` could mark every build dirty if a build rewrites a tracked file under the source paths (e.g. `idf/dependencies.lock`). In the
  current tree the earlier builds left none, but this is only seen on the next real build (build-runner).
- The existing images in `idf/build/*` and V2's copy lack the SOURCE line; gate F needs a clean rebuild of the committed tree first.
- Plan text to update by the architect: §6.7 / checklist M20-M24 (add MV4 rows), §6.8 / B-P4.6b / B-P4.7 / M14 per §24 (script now matches §24).

## V3 follow-up (minors F1 and F4 of diff-refute-V3-bench.md)

File edited: `idf/tools/bench_cycle.py` only (earlier uncommitted edits kept). No build, no commit, no flash.

### Changes
- Code (F4): `quiet_clean` is now computed and stored before the stall check, so a stall FAIL prints the real
  quiet_clean value (it was a default 0). Order of the returns is unchanged: stall FAIL is still returned before
  the `not quiet_clean` NOT-DECIDED return. Docstring step 3/5 text and the case count updated (23 cases a-w).
- New selftest cases (existing cases not weakened; q and m only strengthened):
  - u: seed 41, jitter +-3, quiet 1:62, stress 62:72 (10 pairs). Precondition p0/4 < J <= p0/3 and cum_bound <= p0/2
    (J=5.05, p0/4=4.63, p0/3=6.18, cum_bound=5.88). Want NOT-DECIDED reason=quiet, quiet_clean=0. Kills p0/2 and p0/3.
  - v: seed 41, jitter +-2, same short stress. Precondition p0/8 < J <= p0/4 and cum_bound <= p0/2
    (J=4.02, p0/8=2.32, cum_bound=4.67). Want PASS, quiet_clean=1. Kills the tightening p0/8.
  - w: seed 41, jitter +-3, frozen stamp after line 80, full stress range. Precondition J > p0/4 (quiet range dirty).
    Want FAIL reason=stall, quiet_clean=0 (now truthful). Kills stall-after-quiet_clean ordering.
  - q: added `quiet_clean=1` to its wants (a stall FAIL line must print the real value).
  - m: added an equality oracle `resolution_ticks == 2*J*40/(k*slots)` to 1e-12 (the `res_le` bound stays).

### Commands and results
- `python3 idf/tools/bench_cycle.py --selftest` -> `SELFTEST pass=23 fail=0`, rc 0 (all of a-w ok).
- Mutants: one edit each on a scratch copy (script in the session scratchpad `mut2.py`), run through `--selftest`.

| Mutant | Result | Killing case |
|---|---|---|
| M14 `J <= p0/4` -> p0/2 | KILLED | u |
| M15 -> p0/3 | KILLED | u |
| M16 -> p0/8 | KILLED | v |
| M19 stall check moved after the quiet_clean return | KILLED | w |
| M23 resolution factor 2 removed | KILLED | m |
| M23b resolution factor 4 | KILLED | m |
| M17 stall rule removed | KILLED | q, w |
| M18 stall `kk<=0` -> `<0` | KILLED | q, w |
| Mq0 quiet_clean forced 0 on a stall (the F4 symptom) | KILLED | q |
| M05 cum_bound -> 2J | KILLED | i, u |
| M06 cum_bound clause dropped | KILLED | i |
| M39 TIMER_MHZ 40 -> 39 | KILLED | h, m |

All five target survivors (M14, M15, M16, M19, M23) now killed; none survived in this run.

### Notes and risks
- Plan §24.6 fixes 20 cases; the selftest now has 23 (u, v, w added). Architect should update the §24.6 case list/count text.
- u and w rely on fixed seeds with preconditions asserted on the computed fields, so a drift reads WRONG, not a silent pass.
  Margins: u J 0.42 above p0/4 and 1.13 below p0/3.
- Not addressed (out of ask): F2 (gap/no-per/slots branches, CLI exit map), M25, M30; F3 plan text.

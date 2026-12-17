# G6 refute: protocol-parity (diff c18-base..c18-B5)

Lens: protocol-parity. Read only; probes ran on scratch copies under the session scratchpad.
Checked clean: core.js length check before copy (core.js:67-71, 124-128), fresh memory views per
call (growth is false in wasm_abi.json), NUL-bounded status-name decoding, status handling
(`== 0` / `!== 0` only, summary warn = vr or fine non-zero as contract §5 says), run_pipeline.sh
verdict order (FAIL > NOT-PASS > PARTIAL > PASS), run_loop_b never sets PASS.

## Findings

### F1
severity: major
where:    studio/src/view.js:22-26 (`mdegOfTyped`), studio/src/main.js:106-110 (`wholeOf`), used at main.js:163-177, 195
scenario: The page decides what an invalid number means; the module never sees it. With ch1 phase 90 deg:
          clearing the phase field, typing `abc` or typing `-30` sends SetPhase(0): status `Ok`, phase 90 -> 0, one
          undo entry. `12abc` is taken as 12 deg. PaintLevel with from = `` and to = `90` paints 0..90 with status
          `Ok`. Teeth `36.9` is sent as 36 (status `Ok`). Contract §5 only says "the typed decimal becomes
          milli-degrees". It defines no coercion, so this is a validation rule that lives in JS and makes silent edits.
evidence: Ran it in Node on the real module through studio/src/core.js and view.js (scratch t.mjs, p.mjs):
          `"" ch 1 status Ok phase 8192 -> 0`, `"abc" ... Ok 8192 -> 0`, `"-30" ... Ok 8192 -> 0`,
          `"12abc" ... Ok 8192 -> 1092`, `["","90"] status Ok edges [4096,61440] -> [8192,61440]`,
          `teeth '36.9' -> 36 Ok`.

### F2
severity: major
where:    studio/tools/loop_b.sh:71-84
scenario: If report.json is non-empty but truncated, not JSON, or has no `stats` (Playwright killed while it writes
          the file, or a reporter crash), the node reader fails and all four variables stay empty. Each `[ "" -gt 0 ]`
          errors and counts as false, so the else branch runs: status=PARTIAL, code=0, keys `tests=/0`. The
          Playwright exit code `rc` is never looked at once the report exists. Loop B prints PARTIAL exit=0 for a
          run that did not complete.
evidence: Ran lines 71-84 verbatim against `{"stats": ` and `{"suites":[]}`. Both gave
          `status=PARTIAL keys=tests=/0` after "integer expected" errors.

### F3
severity: major
where:    studio/playwright.config.mjs (no `forbidOnly`), studio/tools/loop_b.sh:74-84 (no minimum test count)
scenario: A committed `test.only` makes Playwright run only that test. The others are not counted as skipped, so
          stats are expected=1 skipped=0 and loop B is PARTIAL exit 0 with `tests=1/1`. About 60 page tests drop
          out without any FAIL.
evidence: Scratch copy of studio/ with `test.only` on P1 in load.spec.mjs, full suite run:
          pw_rc=0, stats `{"expected":1,"skipped":0,"unexpected":0,"flaky":0}`.
          (A spec that fails to import is caught: expected=0 -> "no test ran", verified.)

### F4
severity: minor
where:    _1.Plans/.cycle18-reports/acceptance.sh, row B5.3 (`... echo "rc=$?" ); rc=0`)
scenario: The row ends with `rc=0` whatever happened inside: the nested pipeline rc (3 expected; 0, 1 or 4 would
          also give 0), `verify_rc` and `fixtures_rc`. Only "missing studio/package.json" exits 3. The row's exit
          code says nothing about whether the negative control held; only someone reading the printed text against
          plan §8 can tell. (This matches the file's "a check never decides" convention and row B5.4.)
evidence: `TMPDIR=<scratch> acceptance.sh B5.3` printed `LOOP B studio NOT-RUN ... rc=3` and then `row_exit=0`.

### F5
severity: minor
where:    .claude/skills/run-pipeline/SKILL.md "Pass means" (line 72); .claude/skills/studio-verify/SKILL.md lines 23-31
scenario: "Pass means" still opens with "Every requested loop exits 0". The loop B PARTIAL line prints `exit=0`
          (B5.1), so that sentence counts PARTIAL as a pass, against the next sentence. studio-verify still calls
          `--studio` "reserved" and says "All tests pass" means pass. An agent that follows studio-verify on
          `tests=n/n` reports a pass for loop B. Also, `PIPELINE PARTIAL pass=0 fail=0 not-run=0` has no partial count.
evidence: Read both files at c18-B5; the studio-verify text is not in the diff.

### F6
severity: minor
where:    tools/wasm/run_fixtures.mjs:39-52 against contracts/editor/README.md §4 "Loader rule (page and Node, one module studio/src/core.js)"
scenario: The Node fixture runner has its own copy-to-io code (it adds a `bytes.length > 0` condition) and does not
          import core.js. The 648 fixture checks therefore never run core.js's boundary code. A regression in
          core.js `loadBytes` / `opText` is only caught by the single Playwright test "loader never over-copies".
evidence: grep of run_fixtures.mjs: `mem().set(bytes, ioPtr())` at line 52, no import of studio/src/core.js.

### F7
severity: minor
where:    studio/tests/helpers.mjs:34-40, 55-64; studio/tests/open_save.spec.mjs:174-183
scenario: (a) Contract §5 says one control sends one operation, but `driveOp` sends SetDuty and SetSensor rows as
          two commits (num then den, sensor then polarity). The page sends two sg_op calls and two history entries
          where the fixture row is one op. P4 checks only the final text and status, so this does not show.
          (b) `setText`/`setSelect`/`setCheck` send nothing when the control already holds the value. A row whose
          argument equals the current value is never driven; it passes on the load's `Ok` when out == in.
          (c) open_save.spec.mjs:174-176 compare a fixture with itself (vacuous). The preview check compares only
          the transition count with `row.events`, not the x positions.
          None of these makes a wrong page pass for the current fixtures; they weaken the test.
evidence: Read the code. Whether any current fixture row hits (b) is not checked (plausible).

## Not findings
- `PARTIAL` cannot become `PIPELINE PASS`: n_partial > 0 gives rc 4. run_loop accepts only the PARTIAL, PASS,
  FAIL and NOT-RUN words. run_loop_b has no PASS assignment.
- Expected values in studio/tests come from contracts/fixtures (fixtures.mjs). The literals abi=1, channels=3,
  cap=65536 come from wasm_abi.json. No expected value is read from the module under test.

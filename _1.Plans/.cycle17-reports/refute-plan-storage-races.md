# Refute: plan 17 (draft rev 1) - lenses `storage` + `ownership-races`

Read only. Inputs: `_1.Plans/17.TouchUI-Sim-Picker_plan.md`, `_1.Plans/.cycle17-reports/acceptance.sh`,
`_1.Plans/18.EditorCore-WASM-Studio_plan.md` §5.3, and the source named under each finding.

## Findings

```
severity: major
where:    plan §6.1 (last paragraph "G3 and G5 touch no file of G2 and G4"), §7 rows G2 and G3; tools/run_pipeline.sh:424-429
scenario: §7 gives `test/native_tests.manifest` to both G2 and G3 (and G1, R3a). If the orchestrator uses the
          §6.1 permission and runs G3 beside G2 in the same tree, two firmware-core instances append to one
          file, and any G3 manifest edit made while B2's loop C runs changes a tracked file: loop C stops with
          "loop C modified tracked files" (FAIL). Once G3's four lines are in, K.5 reads tests=45 at B2
          where §8.1 expects 41. B2 turns red for reasons outside G2. Two such rounds trigger §6.3
          "G1-G4: stop the cycle ... blocked", unattended. G5's CMake also globs `lib/ui_model/*.cpp` with
          -Werror while G3 is still writing those files.
evidence: read §6.1, §7, §8.1 K.5; run_pipeline.sh tracked_snapshot (249-254) and the stop at 424-429.
```

```
severity: major
where:    plan §5.6 storedSave ("hooks.save; true: dirty = true"), §8.2 test_exec_stored ("save/remove set dirty only on success"); lib/storage/PatternStorage.cpp:115-121
scenario: saveDsl opens the file with "w" (create/truncate), writes, closes (the prefix is committed), and returns false
          on a short write (file system full). (a) New key on a nearly full FS: the file now exists with a
          truncated prefix, dirty stays false, and SAVED does not show it until the next successful save/delete
          or a reboot. After that it is listed and one tap loads it. (b) Overwrite of `my_wheel`: the content
          becomes a prefix and the list is unchanged. A .dsl has no length or CRC, so if the prefix still
          compiles, LoadStored plays a different wheel without any error, and D6 shows the file's name in the
          closed box as if the file were intact. The plan's test locks the "dirty only on success" rule in.
          No test or bench row covers a failed save (§9.1 storage asks for it).
evidence: read saveDsl/loadDsl code. Whether a truncated DSL source compiles is plausible, not verified.
```

```
severity: minor
where:    plan I12, D3 (rejected alternative), K9; lib/storage/PatternStorage.cpp:265-299
scenario: I12/K9 say flash is touched while the output runs only after SAVE/DELETE. But every SAVED tap
          (LoadStored -> dsl.load) does a LittleFS open plus a read of up to 2 KB on the manager task while
          the output runs. That is the same hold-off class D3 gives as its reason to reject "scan on open".
          The scan itself is also not bounded by 16 entries: listPatterns opens every directory entry
          (`.bin` caches, names over 63 characters) until it has 16 `.dsl` names. No gate measures either
          cost: A6 ("tens of ms") is unverified, test_exec_stored uses a fake hook, and P13 is a visual
          bench row only.
evidence: read listPatterns and saveDsl/deletePattern (the `.bin` siblings). The cost is plausible.
```

```
severity: minor
where:    plan §5.2 storedAdopt, §5.6 step 1, §11.3 item 5, §5.9 (no use of `full`)
scenario: listPatterns returns the first 16 `.dsl` files in LittleFS directory order. Sorting happens only
          afterwards. With 17 or more files, the hidden file is not "the 17th". It depends on directory
          order, and after a save the rescan can show the new file and drop one that was listed before,
          including the active file. The active file then gets list.active = -1 while active_name is kept,
          and the closed box falls back to `scratch_dsl`. `full` is published, but no UI rule in §5.9
          reads it, so the user gets no sign that files are hidden. The "17 files -> 16 rows" test uses a
          fake list hook and cannot show this order dependence.
evidence: read PatternStorage.cpp:277-295. The LittleFS iteration order is plausible.
```

```
severity: minor
where:    plan D6, §5.6 storedMarkLoaded/storedSync, K5
scenario: the stale-name window is bounded as K5 says: the table seq changes only in applyPatternRef, loadDsl
          and execBoot (Executor.cpp:102-110, 150, 306, 568), and execTick publishes no table. Two cases
          fall outside K5 and stay wrong until the next change: (1) after LoadStored `my_wheel`, tapping the
          `scratch_dsl` row (SelectSaved) re-applies the same compiled table, the seq changes, the marker is
          cleared, and the closed box shows `scratch_dsl` while my_wheel's table plays. (2) After a load, a
          save of new content under the same name rescans and keeps the marker by name, so the box shows
          `my_wheel` although the table playing came from the old content.
evidence: read Executor.cpp publish sites; plan §5.6 text. Not run.
```

```
severity: minor
where:    acceptance.sh:36-41 (isr_listing), ISR.2; plan I2/R-10 "byte-identical"
scenario: ISR.2 replaces every `4xxxxxxx` value with ADDR. That covers both IRAM (0x403...) and flash
          (0x420...) call targets, and literal-pool words are never compared. A callee of onAlarm moving
          from IRAM to flash leaves ISR.2 unchanged, so "byte-identical" is really checked as "identical
          up to addresses". Only ISR.4's exact `.iram0.text` total would show such a move. This cycle cannot
          reach it, because K.2 freezes lib/ckp_gen, but the check is weaker than its wording.
evidence: read isr_listing sed expression.
```

```
severity: minor
where:    plan §7 (orchestrator: run-pipeline SKILL.md; build-runner: run_pipeline.sh; manifest), §8.1 K.5, A.7; plan 18 §5.3, F9
scenario: plan 17 has no section on files shared with cycle 18. Merging cycle 18's separate worktree:
          (a) both cycles append to the end of the manifest, which is a certain textual conflict;
          (b) SKILL.md table rows A and B are adjacent lines (27-28) and each cycle edits one of them, which
          is a conflict; (c) the run_pipeline.sh stubs for A and B are adjacent blocks (635-642), and the
          merge conflicts if either replacement touches the shared `fi`/`if` boundary (plausible).
          After the merge, cycle 17's K.5 absolute counts (40/41/45/47) are off by +5, and A.7
          `studio_stub_lines=1` reads 0. Plan 18 §5.3 says cycle 17's models live in `lib/ui_lvgl`, which
          contradicts D11 (`lib/ui_model`). Plan 18's F9 also leaves `src/`, `lib/app_exec`,
          `lib/ui_model`, `test/reference` and `platformio.ini` out of cycle 17's territory. Plan 18's A6
          comparison is the only safeguard.
evidence: read both plans; run_pipeline.sh:635-642; run-pipeline SKILL.md:27-28; manifest tail.
```

```
severity: minor
where:    plan §5.3 readStored, §5.7 setStored; src/app_bus.cpp:74, 218-227
scenario: the plan says setStored works before begin() but does not say what readStored does when the mutex is
          still null, or that the bus copy is initialised with storedInit. s_saved gets savedInit in begin();
          a zero-initialised StoredList has active = 0, not -1. ui_init runs before app_bus_owner::begin in
          setup(). If HOME's first build calls readStored and the implementation does not copy the null-mutex
          branch of readSaved, it calls xSemaphoreTake(nullptr). The zero-active case itself does no harm
          (name[0] is "", and pickActiveName skips it).
evidence: read app_bus.cpp readers and main.cpp setup order. Whether the first build reads the list is plausible.
```

## Checked, no finding

- StoredDir in the manager task only: setup's storedSync is placed before execBoot. The manager blocks in
  ulTaskNotifyTake until after execBoot (main.cpp managerTask/setup), so the notify gives a happens-before.
  SaveUser (queued) and DeleteUser (call) both run on the manager, because `call` routes to it (app_bus.cpp:200-210).
- No borrowed pointer crosses a queue: LoadStored carries an owned copy and every path frees it (§5.4).
  The UI's labels borrow from its own copy, which is rebuilt on every resync.
- The publish order `setStored` then `ui_update_saved` makes the second notification carry the new list.
- Capacity: 64 built-ins (measured, 1,630 label bytes) + 16 + 16 + 5 headers = 101 rows <= 136. The worst-case
  options text with 32 names of 63 characters is 3,762 B < 4,096.
- Static RAM figures (1,032 / 1,128 / 1,092 / 1,904 B) check out arithmetically. The S1 upper bound of
  136,392 + 4.5 KB is below the 141,500 report line.
- onAlarm: no planned file touches lib/ckp_gen (K.2), and ISR.1-ISR.4 run at every firmware barrier.

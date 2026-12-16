# Cycle 18 plan refutation: lens `protocol-parity`

Subject: `_1.Plans/18.EditorCore-WASM-Studio_plan.md` (rev 1) and `_1.Plans/.cycle18-reports/acceptance.sh`.
Read only. Nothing is built yet; findings about the implementation are marked plausible.

## Findings

### F1. Loop B PASS gives `PIPELINE PASS` and rc 0 while the link scope never ran
severity: major
where:    plan §6.9 block, D12, I9, B5.1; `tools/run_pipeline.sh:645-658`; `AGENTS.md` §3
scenario: `tools/run_pipeline.sh --studio` with the editor suite green prints
          `LOOP B studio PASS ... scope=editor link=NOT-RUN` and then `PIPELINE PASS`, rc=0 (B5.1
          expects exactly this). The verdict code counts only the 4th word of each LOOP line, so
          `link=NOT-RUN` never reaches n_notrun. Once cycle 17 builds loop A, `--all` also ends
          `PIPELINE PASS` rc=0. Anything that reads the exit code or the PIPELINE line sees a pass
          for loop B. AGENTS.md §3 still defines B as "Studio vs simulated device". The plan does not
          edit AGENTS.md: §5.2 and the K.1 allow-list both exclude it, and no UG item covers it. The
          studio-verify contract (hello, every verb, disconnect) stays the definition that the
          word PASS refers to. The cited precedent ("as loop C does for the virtual timer") is
          skill text only. Loop C's line has no such key.
evidence: read `run_pipeline.sh` 186-258 and 620-658 (`report` tallies `$st` only; overall PASS when
          n_fail=0 and n_notrun=0); `grep -nEi 'timer|scope=' tools/run_pipeline.sh` returned nothing;
          read `.claude/skills/studio-verify/SKILL.md`, `AGENTS.md` line 31.

### F2. I6 ("no profile logic in the page's JS") checks S4.2a-d cannot detect common forms
severity: major
where:    acceptance.sh lines 38-41, 60-62, 197-201 (S4.2a-d); plan I6
scenario: S4.2a-d still report `count=0` (verified against copies of the regexes) when the page has:
          - an inline `<script>` in `studio/index.html`, because `js_src` scans only `studio/src/*.js|*.mjs`;
          - `name === 'BadTeeth'` (single quotes) or a template literal;
          - `st === 13` (numeric status comparisons);
          - `"RecBadCrc"`, `"VrToothTooNarrow"` or `"Ok"`, which the list does not include;
          - `Math.min(v, 65535)`, `0xffff`, `1 << 16` or `units * 360 / ...`;
          - `w / 16384` or `w % 16384` (run-word decoding);
          - `JSON['parse']` or `Response.json()`;
          - an expression whose continuation line starts with `* 65536`, which js_hits drops as a comment line.
          The checks give a false "clean" result for the master-plan rule "No profile logic" in Studio code.
evidence: scratch run of the exact RE_JS_* patterns and the `js_hits` function. All 10 evasion lines
          returned MISS. The continuation line and the inline index.html script each returned 0 hits.

### F3. Copying a file into `io` has no bound
severity: major (plausible)
where:    plan §6.6 (`sg_io_cap` 65,536; `sg_load_json(len)`), §6.8 Open
scenario: The plan does not say what the page does when the opened file is larger than `sg_io_cap()`.
          A 100 KB file written with `new Uint8Array(memory.buffer).set(bytes, sg_io_ptr())` does
          not throw, because linear memory is fixed at 2 MiB. It overwrites the static data
          after `io` (edges, history ring or session, in linker order). `sg_load_json(100000)` then
          correctly returns JsonTooLong, but the session is already corrupted (I5 "work always
          valid" broken, undo may restore garbage). P3 uses fixture reject texts of at most about
          32 KB, so no test covers this case.
evidence: read §6.6, §6.8, §11 memory layout. Not built, so plausible.

### F4. The rule for calls before `sg_new` contradicts W3.2 and the stateless exports
severity: major
where:    plan §6.6 ("Before the first `sg_new` every function returns BadArgument, 0 or −1"); acceptance W3.2
scenario: Read literally, `sg_abi_version()` returns 0 before `sg_new`. So do `sg_io_ptr`,
          `sg_io_cap`, `sg_status_name`, `sg_snap` and `sg_units_from_mdeg`. W3.2 instantiates the
          module, never calls `sg_new`, and expects `abi=1`. The "calls before sg_new" rows of
          `test_wasm_surface` are written from the §6.6 sentence. If they follow it, W3.2 fails.
          If W3.2 is honoured, the contract text is false.
evidence: read §6.6 and acceptance.sh lines 169-181.

### F5. The WASM boundary narrows uint32 arguments without a stated range check
severity: minor (plausible)
where:    plan §6.6 `sg_op`, `sg_drag`; §6.3 `Op` (code, ch uint8; index, text_len uint16); §6.5 ToolId/Snap uint8
scenario: `sg_op(256, ...)` becomes `OpCode 0` (SetEnabled) if the adapter casts, although §6.3 says
          "Unknown code → BadArgument". `sg_op(SetKey, ..., text_len=65537)` becomes a 1-byte key,
          which is accepted. `sg_op(.., ch=256)` edits channel 0. The same applies to `sg_drag` tool, snap
          and ch. The native API cannot express these values, so fixture rows replayed through `sg_*`
          (test_wasm_surface, run_fixtures.mjs) never exercise them, and M9 covers only "ignores text_len".
evidence: read §6.3, §6.5, §6.6. Whether the adapter casts is not built yet, so plausible.

### F6. The `version` check depends on member order, so the version check can be skipped
severity: minor
where:    plan §6.2 J4 ("Shape walk, in document order"; root rows `format`, `version`)
scenario: A future v2 file (or a v1 file with an added member) written with sorted keys, e.g. Python
          `json.dumps(sort_keys=True)`, puts `channels` before `format` and `version`. An unknown
          channel member in it returns `JsonShape`, or `BadMode`/`BadSensor` for a new enum name,
          before `JsonVersion` is ever checked. The user sees a shape error instead of a version
          error. §12 relies on `version` for migration.
evidence: read §6.2 J4 and the root rows. Alphabetical order puts channels < format < version.

### F7. S4.3 passes control ids that are common words even when the page lacks them
severity: minor
where:    acceptance.sh lines 202-212 (S4.3)
scenario: The id pattern is not anchored on `data-testid`. `status`, `key` and `name` match
          `sg_status_name`, `keyInput` and `nameField`. A page without `data-testid="status"`, `"key"` or
          `"name"` still reports `count=0`.
evidence: scratch run. A file containing only `core.sg_status_name(st); const k = keyInput; const n = nameField;`
          satisfied `status`, `key` and `name`.

### F8. §6.2 counts eight symmetric members, but the list has seven
severity: minor
where:    plan §6.2 bullet "symmetric: the first eight members (through duty)"; the "channel end" row refers to it
scenario: The member list (mode, sensor, polarity, invert, phase, teeth, duty) has seven entries.
          The reference (architect) and the C++ parser (G2a) are written by different authors (K3)
          from this sentence. One may require or emit an eighth member, which breaks parity on the
          missing-or-extra-member rule.
evidence: counted the members in the canonical example line for channel 0, excluding `runs`.

### F9. The WASM parity run (Phase E gate item) is skipped when Playwright dependencies are missing
severity: minor
where:    plan §6.9 runner steps 1-4; D11
scenario: The checks run in this order: step 2 (`studio/node_modules/@playwright/test` missing →
          NOT-RUN), then step 3 (WASM verify), then step 4 (Node fixture run). Steps 3 and 4 need
          only Node. In a fresh clone or a cloud session without `npm ci`, the native-vs-WASM parity
          check never runs. D11 moved it out of loop C, so it is not covered anywhere else.
evidence: read the §6.9 step table.

### F10. P3 checks status names that come from the module under test
severity: minor (plausible)
where:    plan §6.7 (`reject: json_hex, status`), §6.10 P3
scenario: The existing fixtures store `status` as a number (`profile_records.json`: `"status": 40`).
          P3 compares the page's `status` text with "the fixture's status name". The test must turn
          the number into a name. If it uses `sg_status_name`, the check is circular and a wrong
          name (M12 class) cannot fail P3. If it uses a table in `studio/tests`, that is one more
          copy of the Status table that nothing checks against `Status.h`.
evidence: read `contracts/fixtures/profile_records/profile_records.json` lines 24-25 and plan §6.7, §6.10.

### F11. Without `em++`, nothing ties the committed module bytes to the input hash
severity: minor (plausible)
where:    plan D8, §6.6 `build.sh --verify` without pinned em++ (exit 10)
scenario: In that mode only the input hash is compared. The plan does not record the module's own
          SHA in `siggen_core.inputs.sha256`. If the hash file is regenerated by hand (or by a partial
          script) and the `.wasm` is not rebuilt, loop B reports `wasm=committed` and runs the
          fixtures against a stale module.
evidence: read §6.6 "Input hash" and the exit table. Not built.

### F12. JSON v1 fixes `tags` as free text, though its content is defined in Phase 5
severity: minor (plausible)
where:    plan §6.2 root `tags`; `core/sig_model/Profile.h` (`tags`: "content defined in Phase 5")
scenario: If Phase 5 gives `tags` a structure, existing v1 files with free text either fail the new
          rule or need a v2 migration. UG-2 asks the user to accept v1 without mentioning this field.
evidence: read `Profile.h`.

## Checked, no defect found
- JSON against Phase 5: master §1 (line 33) and Phase 5 say `profile.put/get/apply` carry the v1 binary
  record and JSON is file interchange only. The plan matches this and exports `sg_load_record` and
  `sg_save_record`. JSON ⇄ record one-to-one (I8) is supported by `validateProfile` canonical rules:
  windows needs teeth and duty 0, disabled channels are zero, and `ToothRef` is Centre only.
- Status 50-53: `Status` is `uint8_t`, and 50-53 are unused. The fixtures carry numeric statuses,
  so the Python `ST` table and `Status.h` are checked against each other per row, and §6.7 requires at least one
  reject row per §6.2 row.
- The export list has 37 functions, matching C1.6 `exports=37`. The §6.8 id list has 34 ids,
  matching S4.3 `ids=34`.
- Text bytes below 0x20 are refused by `checkTextBytes`, so the canonical emitter never writes a raw control byte.

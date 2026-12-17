# G6 refuter: ownership-races + board-independence, and the merge simulation (cycle 18)

Diff reviewed: `c18-base..c18-B5` (e8b2897..2e94dcb, 7 commits, 86 files). Merge simulated in a
scratch clone (`git clone` of the main repository; branch `mergesim` = `c17-B5` + `c18-B5`).
Neither real tree was modified. Read only, except this file.

## Verdict

No critical finding. Territory, core purity, the S3 image and the WASM module hold. The merge
has two content conflicts (`test/native_tests.manifest`, `tools/run_pipeline.sh`); the
run-pipeline skill merges **without** a conflict but leaves stale loop A text. With the conflicts
resolved as below, the merged pipeline gives `A PASS`, `B PARTIAL`, `C 50/50 PASS`,
`PIPELINE PARTIAL` exit 4, which is the intended verdict.

## Findings

```
severity: major
where:    tools/run_pipeline.sh, merge conflict 2 (after run_loop_d, line ~633 of the merged file); plan section 5.3 row 2
scenario: the resolver follows plan 5.3 "keep both" literally and deletes only the conflict markers.
          The shared closing "}" sits after the markers, so run_loop_a loses its closing brace and
          run_loop_b is parsed as nested inside it -> every pipeline invocation dies with a bash
          syntax error (no LOOP lines, no PIPELINE line).
evidence: ran it. Markers stripped -> `bash -n`: "line 737: syntax error: unexpected end of file
          from `{' command on line 633", rc=2. With "}\n\n" inserted between the two sides:
          `bash -n` ok, pipeline runs (below).
```

```
severity: minor
where:    tools/run_pipeline.sh, merge conflict 1 (header lines 5-6); plan section 5.3 row 2
scenario: plan 5.3 says header lines 5 (cycle 17) and 6 (cycle 18) are adjacent and both are kept.
          In fact each side carries both lines (cycle 17: new A line + base "Loop B not built yet";
          cycle 18: base "Loop A not built yet" + new B line). Keeping both sides gives four
          "Loop A/B" lines, two of them stale and contradicting the code.
evidence: ran it: naive keep-both -> `grep -c '^#   Loop [AB]'` = 4. Correct: cycle 17's A line +
          cycle 18's B line (2 lines).
```

```
severity: minor
where:    .claude/skills/run-pipeline/SKILL.md after the merge; plan section 5.3 row 3
scenario: plan 5.3 expects both cycles to rewrite rows A/B and "Pass means", with a manual merge.
          Cycle 17 (c18-base..c17-B5) does not touch the skill at all, so git auto-merges cycle 18's
          text silently. The merged skill still says row A "NOT-RUN until Phase 2" and "while loop A
          is not built, the result is NOT-PASS (exit 3)", while the merged pipeline runs loop A and
          returns PASS for it. An agent following the skill would expect/mis-report loop A as NOT-RUN.
evidence: `git log c18-base..c17-B5 -- .claude/skills` empty; `git diff c17-B5 -- SKILL.md` in the
          merged clone shows only cycle 18's hunks; row A text unchanged. No conflict is raised.
```

```
severity: minor
where:    plan section 5.3 row 1 ("Entry count = cycle 17's (47) + 5")
scenario: c17-B5 has 45 manifest entries (39 base + 6), not 47. The merged count is 50. A G7 check
          against 52 would report two lost entries that never existed (or hide a real loss of 2).
evidence: `grep -cvE '^[[:space:]]*(#|$)'`: c17-B5 = 45, merged = 50; merged loop C "tests=50/50".
```

```
severity: minor
where:    tools/run_pipeline.sh: the PIPELINE summary printf (line ~741 merged)
scenario: `--sim --studio` on the merged tree prints "PIPELINE PARTIAL pass=1 fail=0 not-run=0" for
          two loops: the PARTIAL loop is not counted anywhere on the summary line, so
          pass+fail+not-run != loops requested. Verdict and exit code are right.
evidence: ran it (output below).
```

```
severity: minor
where:    commit c738109 (G1a) vs plan section 5.1
scenario: G1a (architect) committed the fixture output (edit_ops.json, profile_json.json, 19
          golden files), which 5.1 assigns to firmware-core G1b. Documented in plan section 20
          (G1b lands them by --check-fixtures); no file was edited by two gates afterwards.
evidence: `git show --name-only` per commit. Recorded as a documented deviation, not a race.
```

## 1. Territory (K.1-K.10 and per-commit attribution)

| Check | Result |
|---|---|
| K.1 | count=0 |
| K.2 | count=0 (ELF of 02:52, G5 changed no S3 source) |
| K.3 | count=0 |
| K.4 | three ok, count=3 |
| K.5 | manifest_entries=44 (39 + 5) |
| K.6 | changed_lines=2, count=0 |
| K.7 | count=0 |
| K.8 | count=0; added_tests = want_tests (5 names) |
| K.9, K.10 | count=0 |

K.1 is a union allow-list, so each commit was also mapped to its gate: G1b (headers, Status.h,
purity line, manifest, test_sig_model) firmware-core; G2a/G2b/G4a (ProfileJson.cpp, sig_edit
*.cpp, their tests and fixtures headers, three manifest entries = B2 landing; studio/** and
.gitignore/.graphifyignore = studio-web); G3 (adapter, tools/wasm, wasm module and hash,
.gitattributes, test_wasm_surface, one manifest entry) firmware-core; G4b/G4c studio/** only
(none under studio/wasm); G5 only tools/run_pipeline.sh and the run-pipeline skill. No file of
5.2 changed. Only deviation: the G1a fixture output (finding above, documented).

## 2. Core purity, frames and recursion

- `test/check_core_purity.py`: selftest 103 checks 0 failures; `core-purity: 39 files, 0 violation(s)`.
- The checker has no recursion rule, so a call graph was built separately: g++ -O2 -fno-inline
  -fcallgraph-info=su over core/sig_edit, sig_codec, sig_compile, sig_model; Tarjan SCC over
  127 nodes: **0 cycles** (the JSON reader is iterative). Largest single frame 208 B
  (addVrLines); deepest chain 736 B (profileFromJson), 600 B (sessionDrag). Host x86-64 figures,
  not target frames.
- No Arduino/IDF/FreeRTOS/LVGL include, no board #ifdef (checker P-rules, 0 violations).

## 3. S3 image

`build_src_filter = +<*> +<../core/app_core/> +<../boards/jc4827w543/>`: no core/sig_* source is
in the S3 build, and no file in src/, lib/, core/app_core, boards/, ports/, include/ includes a
sig_* header (grep, 0 hits). `xtensa-esp-elf-nm -C firmware.elf`: 0 `sig::` symbols, 0
`sig::edit`/`profileToJson`/`profileFromJson`/`sg_*`, string "JsonSyntax" absent. The JSON-named
symbols present (appHostJson, jsonGetStr, jsonFindKey, s_json_sink) are pre-existing
app_host/wifi_link code (K.3 = 0: source set unchanged). firmware.bin 1,613,232 B = cycle-16 figure.

## 4. Committed WASM, .gitattributes, reproducibility

- `.gitattributes`: `studio/wasm/siggen_core.wasm binary` (check-attr: binary set, diff/merge/text
  unset; `git ls-files --eol` i/-text); the hash file and every hash input (core/sig_*, adapters/wasm,
  tools/wasm, contracts/editor, *.mjs) `text eol=lf`, so the inputs hash is checkout-independent.
- `tools/wasm/build.sh --verify` in the **merged** scratch clone (different absolute path, em++
  7.0.5): `WASM rebuilt sha256=982b8035...050d bytes=39377`, rc=0. The module is byte-reproducible,
  path-independent, and cycle 17's changes do not make it stale.

## 5. Merge simulation (scratch clone, c17-B5 + c18-B5)

`git merge --no-ff --no-commit c18-B5` on c17-B5: CONFLICT in `test/native_tests.manifest` and
`tools/run_pipeline.sh`. Auto-merged cleanly: the dispatch block (`want_a` -> run_loop A,
`want_b` -> run_loop B), `n_partial`/PARTIAL arms, `.claude/skills/run-pipeline/SKILL.md`,
`.gitignore`, `.gitattributes`, `.graphifyignore`, `test/check_core_purity.py` (cycle 17 touches
none of the last five).

### Resolutions

| Conflict | Right text |
|---|---|
| manifest, end of file | Both blocks: cycle 17's `# cycle 17 (G1..G3)` six entries, then cycle 18's `# cycle 18 (G1b)` five entries. 50 entries |
| run_pipeline.sh header | Cycle 17's line `#   Loop A (--sim)      sim/lvgl/run_sim.sh (plan 17 §5.10); exit 0 PASS, 1 FAIL, 3 NOT-RUN`, then cycle 18's line `#   Loop B (--studio)   editor scope only; reports PARTIAL, never PASS, until the device link exists (Phase 5)`. Drop both "not built yet" lines. Cycle 18's added "Exit code 4" comment line stays (it is outside the conflict) |
| run_pipeline.sh functions | Cycle 17's whole `run_loop_a` body, then **a closing `}` and a blank line**, then cycle 18's `run_loop_b` block; the shared `}` after the markers closes `run_loop_b` |
| SKILL.md (no conflict, manual fix needed) | Row A must carry cycle 17's built state; "Pass means" must drop "while loop A is not built ... exit 3" and keep cycle 18's last sentence (`--all` is PARTIAL, exit 4, when A, C, D pass and B is PARTIAL). The wording of row A belongs to cycle 17/build-runner; this refuter does not supply it |

### Exact conflict hunks (`git diff` in the conflicted scratch tree)

```diff
diff --cc test/native_tests.manifest
index 1a10622,392d1a4..0000000
--- a/test/native_tests.manifest
+++ b/test/native_tests.manifest
@@@ -50,12 -50,9 +50,21 @@@ test_tel_hooks          | -O1 -g -fsani
  test_exec_patterns      | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DDSL_LEXER_TEST_HOST -DDSL_HOST_TEST -Icore -Iports -Ilib/app_exec -Ilib/patterns -Ilib/ckp_gen -Ilib/dsl | test/test_exec_patterns.cpp lib/app_exec/PatternDir.cpp lib/app_exec/ExecBind.cpp core/app_core/Saved.cpp core/app_core/AppState.cpp lib/patterns/PatternLibrary.cpp lib/dsl/Lexer.cpp lib/dsl/Parser.cpp lib/dsl/Validator.cpp lib/dsl/Compiler.cpp
  test_app_executor       | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore | test/test_app_executor.cpp core/app_core/Executor.cpp core/app_core/AppState.cpp
  test_app_executor_diff  | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DDSL_LEXER_TEST_HOST -DDSL_HOST_TEST -Icore -Iports -Itest -Itest/reference/frozen16 -Itest/reference/frozen16/shim -Isrc -Ilib/ui_lvgl -Ilib/patterns -Ilib/ckp_gen -Ilib/dsl -Ilib/storage -Ilib/sweep -Ilib/ckp_capture -Ilib/app_exec | test/test_app_executor_diff.cpp test/reference/ref16_manager.cpp test/reference/ref16_shims.cpp test/reference/frozen16/world16.cpp core/app_core/Executor.cpp core/app_core/AppState.cpp core/app_core/Saved.cpp lib/app_exec/ExecBind.cpp lib/app_exec/ExecLog.cpp lib/app_exec/PatternDir.cpp lib/patterns/PatternLibrary.cpp lib/dsl/Lexer.cpp lib/dsl/Parser.cpp lib/dsl/Validator.cpp lib/dsl/Compiler.cpp | 250 200
++<<<<<<< HEAD
 +# cycle 17 (G1)
 +test_app_stored         | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore -Itest | test/test_app_stored.cpp core/app_core/Stored.cpp
 +# cycle 17 (G2)
 +test_exec_stored        | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore -Iports -Ilib/app_exec | test/test_exec_stored.cpp lib/app_exec/StoredDir.cpp core/app_core/Stored.cpp
 +# cycle 17 (G3)
 +test_ui_metrics         | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wframe-larger-than=512 -Werror=frame-larger-than=512 -Icore -Iports -Ilib/ui_model -Itest | test/test_ui_metrics.cpp lib/ui_model/Metrics.cpp core/app_core/UiPolicy.cpp boards/jc4827w543/board_jc4827w543.cpp
 +test_ui_numentry        | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wframe-larger-than=512 -Werror=frame-larger-than=512 -Ilib/ui_model -Itest | test/test_ui_numentry.cpp lib/ui_model/NumEntry.cpp
 +test_ui_picker          | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wframe-larger-than=512 -Werror=frame-larger-than=512 -Icore -Ilib/ui_model -Ilib/patterns -Ilib/ckp_gen -Itest | test/test_ui_picker.cpp lib/ui_model/PickerModel.cpp lib/patterns/PatternLibrary.cpp
 +test_ui_stepper         | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wframe-larger-than=512 -Werror=frame-larger-than=512 -Ilib/ui_model -Itest | test/test_ui_stepper.cpp lib/ui_model/Stepper.cpp
++=======
+ # cycle 18 (G1b)
+ test_edit_reference       | python | contracts/editor/reference_edit.py | --check-fixtures
+ test_sig_json | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore -Itest | test/test_sig_json.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_codec/ProfileJson.cpp
+ test_sig_edit_ops | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore -Itest | test/test_sig_edit_ops.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_compile/Events.cpp core/sig_compile/Compile.cpp core/sig_edit/Ops.cpp core/sig_edit/Session.cpp core/sig_edit/View.cpp core/sig_edit/Tool.cpp
+ test_sig_edit_session | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore -Itest | test/test_sig_edit_session.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_compile/Events.cpp core/sig_compile/Compile.cpp core/sig_edit/Ops.cpp core/sig_edit/Session.cpp core/sig_edit/View.cpp core/sig_edit/Tool.cpp
+ test_wasm_surface | -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie -Icore -Itest | test/test_wasm_surface.cpp adapters/wasm/siggen_core.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_codec/ProfileJson.cpp core/sig_compile/Events.cpp core/sig_compile/Compile.cpp core/sig_edit/Ops.cpp core/sig_edit/Session.cpp core/sig_edit/View.cpp core/sig_edit/Tool.cpp
++>>>>>>> c18-B5
diff --cc tools/run_pipeline.sh
index 68a269e,9d2726f..0000000
--- a/tools/run_pipeline.sh
+++ b/tools/run_pipeline.sh
@@@ -2,10 -2,11 +2,16 @@@
  # tools/run_pipeline.sh - single entry point for the automated gates (plan 12, section 6.4).
  #   Loop C (--logic)    native tests listed in test/native_tests.manifest
  #   Loop D (--firmware) PlatformIO build; app size from the BUILT partition table
++<<<<<<< HEAD
 +#   Loop A (--sim)      sim/lvgl/run_sim.sh (plan 17 §5.10); exit 0 PASS, 1 FAIL, 3 NOT-RUN
 +#   Loop B (--studio)   not built yet (NOT-RUN)
++=======
+ #   Loop A (--sim)      not built yet (NOT-RUN)
+ #   Loop B (--studio)   editor scope only; reports PARTIAL, never PASS, until the device link exists (Phase 5)
++>>>>>>> c18-B5
  # Exit codes: 0 every requested loop PASS; 1 a loop FAILED; 3 nothing failed but a loop is
  # NOT-RUN; 2 usage error. Each loop runs in a subshell; an unexpected exit becomes a FAIL line.
+ # Exit code 4: nothing failed, nothing is NOT-RUN, but a loop is PARTIAL (part of its contract is not built).
  set -u
  set -o pipefail
  
@@@ -620,46 -624,36 +629,79 @@@ run_loop_d() 
    fi
  }
  
++<<<<<<< HEAD
 +# ---------------------------------------------------------------- loop A
 +# Runs the simulator runner. Its last stdout line is the "SIM <status> key=value ... msg=<text>"
 +# summary; the keys become the LOOP line's keys and msg its message. Exit 0/1/3 map to
 +# PASS/FAIL/NOT-RUN; any other exit, or a SIM status that disagrees with the exit, is FAIL.
 +run_loop_a() {
 +  local dir="$OUT/sim" runner="$ROOT/sim/lvgl/run_sim.sh" rc=0 last="" body st rest keys msg want
 +  L_ARTIFACT=$dir; L_KEYS=""; L_STATUS=FAIL; L_EXIT=1; L_MSG=""
 +  if [ ! -f "$runner" ]; then
 +    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="loop not built"; return 0
 +  fi
 +  rm -rf -- "$dir"
 +  mkdir -p -- "$dir"
 +  "$runner" "$dir" > "$dir/runner.stdout" 2> "$dir/runner.stderr" || rc=$?
 +  last=$(grep '^SIM ' "$dir/runner.stdout" | tail -n 1)
 +  case $rc in
 +    0) want=PASS ;; 1) want=FAIL ;; 3) want=NOT-RUN ;; *) want= ;;
 +  esac
 +  if [ -z "$want" ]; then
 +    L_MSG="sim/lvgl/run_sim.sh exited $rc (see $dir/runner.stderr)"; return 0
 +  fi
 +  if [ -z "$last" ]; then
 +    L_STATUS=$want; L_EXIT=$rc; L_MSG="run_sim.sh printed no SIM line (see $dir/runner.stdout)"
 +    [ "$want" = NOT-RUN ] && L_EXIT=-
 +    [ "$want" = PASS ] && { L_STATUS=FAIL; L_EXIT=1; }
 +    return 0
 +  fi
 +  body=${last#SIM }; st=${body%% *}; rest=${body#"$st"}
 +  keys=${rest%% msg=*}; keys=${keys%% }; msg=${rest#*msg=}
 +  [ "$msg" = "-" ] && msg=""
 +  if [ "$st" != "$want" ]; then
 +    L_STATUS=FAIL; L_EXIT=1; L_KEYS=" ${keys# }"
 +    L_MSG="SIM status $st disagrees with run_sim.sh exit $rc"; return 0
 +  fi
 +  L_KEYS=" ${keys# }"
 +  if [ "$want" = PASS ]; then
 +    L_STATUS=PASS; L_EXIT=0; L_MSG=""
 +  else
 +    L_STATUS=$want; L_MSG=${msg:-run_sim.sh gave no message}
 +    if [ "$want" = NOT-RUN ]; then L_EXIT=-; else L_EXIT=$rc; fi
 +  fi
++=======
+ # ---------------------------------------------------------------- loop B
+ # Editor scope only (cycle 18). The link scope (sim/device, protocol) is not built: the best
+ # result is PARTIAL. This function never sets PASS.
+ run_loop_b() {
+   local dir="$OUT/studio" abs rc=0 st
+   rm -rf -- "$dir"
+   mkdir -p -- "$dir"
+   L_ARTIFACT=$dir; L_STATUS=FAIL; L_EXIT=1; L_MSG=""; L_KEYS=" scope=editor link=NOT-RUN"
+   if [ ! -f studio/tools/loop_b.sh ]; then
+     L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="loop not built (studio/tools/loop_b.sh missing)"; return 0
+   fi
+   abs=$(cd -- "$dir" && pwd) || { L_MSG="cannot resolve $dir"; return 0; }
+   if ! command -v emcc >/dev/null 2>&1 && [ -f "$HOME/emsdk/emsdk_env.sh" ]; then
+     . "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1 || true
+   fi
+   bash studio/tools/loop_b.sh "$abs" > "$dir/runner.log" 2>&1 || rc=$?
+   if [ "$rc" -ne 0 ] || [ ! -f "$dir/summary.txt" ]; then
+     [ "$rc" -ne 0 ] && L_EXIT=$rc
+     L_MSG="studio runner aborted: $(last_nonempty "$dir/runner.log")"; return 0
+   fi
+   st=$(sed -n 's/^status=//p' "$dir/summary.txt" | head -n 1)
+   L_KEYS=" scope=editor link=NOT-RUN$(sed -n 's/^keys=/ /p' "$dir/summary.txt" | head -n 1)"
+   L_MSG=$(sed -n 's/^msg=//p' "$dir/summary.txt" | head -n 1)
+   case $st in
+     PARTIAL) L_STATUS=PARTIAL; L_EXIT=0; L_MSG="editor scope only: the device link is not built (Phase 5)" ;;
+     NOT-RUN) L_STATUS=NOT-RUN; L_EXIT=- ;;
+     FAIL) L_EXIT=$(sed -n 's/^exit=//p' "$dir/summary.txt" | head -n 1)
+           case $L_EXIT in ''|0|*[!0-9]*) L_EXIT=1 ;; esac ;;
+     *) L_MSG="studio runner wrote an unknown status" ;;
+   esac
++>>>>>>> c18-B5
  }
  
  # ---------------------------------------------------------------- main
@@@ -675,11 -669,11 +717,10 @@@ if [ "$want_d" -eq 1 ]; the
    run_loop D firmware run_loop_d "$OUT/firmware"
  fi
  if [ "$want_a" -eq 1 ]; then
 -  L_STATUS=NOT-RUN; L_EXIT=-; L_KEYS=""; L_ARTIFACT=-; L_MSG="loop not built (Phase 2)"
 -  report "$(emit_line A sim)"
 +  run_loop A sim run_loop_a "$OUT/sim"
  fi
  if [ "$want_b" -eq 1 ]; then
-   L_STATUS=NOT-RUN; L_EXIT=-; L_KEYS=""; L_ARTIFACT=-; L_MSG="loop not built (Phases 5-6)"
-   report "$(emit_line B studio)"
+   run_loop B studio run_loop_b "$OUT/studio"
  fi
  
  # Exactly one LOOP line per requested loop; any other count is a failure.
```

## 6. Merged pipeline verdict

Resolved as above and committed in the scratch clone (`bash -n` ok):

- `--logic --sim --studio` without dependencies in the clone: `LOOP C logic PASS tests=50/50`,
  `LOOP A sim NOT-RUN (... lvgl.h missing)`, `LOOP B studio NOT-RUN (studio dependencies missing)`,
  `PIPELINE NOT-PASS pass=1 fail=0 not-run=2`, rc=3. Correct: NOT-RUN outranks PARTIAL.
- `--sim --studio` with LVGL libdeps and studio/node_modules symlinked in from the existing trees:
  `LOOP A sim PASS scenarios=5 failed=0 ... touched_pio=0`, `LOOP B studio PARTIAL scope=editor
  link=NOT-RUN wasm=rebuilt fixtures=648/648 tests=79/79`, `PIPELINE PARTIAL pass=1 fail=0
  not-run=0`, rc=4. Correct per the precedence FAIL > NOT-PASS > PARTIAL > PASS.
- Not run on the merged tree: loop D (`--firmware`) and therefore K.2 after the merge; G7 owns them.
- Hardware-only items: none in this lens.

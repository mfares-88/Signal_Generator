# Cycle 18 plan refutation: signal-correctness lens

Subject: `_1.Plans/18.EditorCore-WASM-Studio_plan.md` rev 1 and `_1.Plans/.cycle18-reports/acceptance.sh`.
Read only. This review changed no plan, contract or source file.

## Claims checked and found to hold (no finding)

- §6.3 conversion to windows for a crank in a 720° cycle. I used `reference_model.py` to compile 72 cases:
  60-2, 36-1, 12×1/3, 7×2/5, 4 teeth with `h` run, 256×1/2, 170×2/3, 85 teeth with t/m/h runs; phases
  0, 1, 2, 3, 777, 32767, 65535 and two random phases. Each case compiled as parametric and as its
  `domain_level`-derived windows form. Result `count_or_state_mismatch 0 max_angle_diff 1`. Event count
  and states are equal, and angles differ by at most 1 unit, as the plan claims. Analytically this holds
  because TooFine keeps the domain edges at least 4 units apart, so the windows toggles never cancel.
- R=1 (cams, or a crank with no cam): the windows form with phase reproduces `B(s)` exactly.
- Snap is consistent with the compiler's rounding. Both use `bamOfFraction` of the same rational, so
  `bam(3,360) == bam(1,120) == 546`.
- The compile buffer is 98,304 events. That equals the maximum `compileWorkBound` without VR
  (CKP 8192×2×R2 + 2 × cam 16384×2).
- JSON ⇄ record: every `Profile` field is carried. `ref` is 0 in every valid v1 profile. `initial_high`,
  `teeth` and `duty` are forced to zero by mode. The record has nothing more (record README cfg/flags bytes).

## Findings

### 1. major: the WASM = native gate (I7) cannot see ILP32 overflow outside the fixture rows
- where: plan §6.5 (`unitsFromMilliDeg`, `milliDegFromUnits`), §6.6 `run_fixtures.mjs`, §6.7, §6.10 `test_wasm_surface`, I7; acceptance W3.3/W3.6
- scenario: wasm32 is ILP32 and the native build is LP64. An implementation that uses `size_t`,
  `unsigned long` or `long` for `mdeg·65536` or `units·D·1000` gets the right answer natively but wraps
  in WASM once `mdeg ≥ 65,536` (≥ 65.536°). For example, a cam phase typed as 90° gives
  90000·65536 = 5.9e9, which wraps mod 2^32. The wrong units are stored, then shown and saved. None of
  these functions has a fixture row: `run_fixtures` counts only `ops/drags/sessions/json`. The purity
  checker does not forbid `long` or `size_t` arithmetic (`test/check_core_purity.py` P9 covers only
  namespace-scope variables). P4 catches it only if it happens to type an angle ≥ 65.5°.
  `run_fixtures.mjs` also does not define a failure: it is not stated that it compares the `out`
  record, `events` and `events_crc`, or only the status.
- evidence: `em++ -fsyntax-only` with `static_assert(sizeof(long)==4 && sizeof(size_t)==4)` passes,
  and `g++` with `==8` passes (both run). §6.7 lists no view or units rows.
- fix: add a `views` section to `edit_ops.json` with `snapUnits`, `unitsFromMilliDeg`,
  `milliDegFromUnits`, `hitEdge` and `domainEdges` rows. Include mdeg 0, 65,536, 359,999, 360,000 and
  720,000; units 0, 11,930, 65,535 and 65,536; and both domains. Run the section in both
  `test_wasm_surface` and `run_fixtures.mjs` and add `views=<n>` to both summary lines. State that a
  row fails on any mismatch of status, `out` record, event count or `events_crc`.

### 2. major: the editor saves, with status `Ok`, windows profiles whose compiled crank loses the drawn tooth or that a VR compile refuses
- where: §6.3 `PaintLevel`/`EdgeMove`, §6.8 `ch{c}-paint-from/to`, D18, I5
- scenario: (a) CKP is windows and a cam is enabled (R=2). Typing paint-from 5.500° and paint-to
  5.505° gives units 1001 and 1002, so `PaintLevel(0, 1001, 1002, 1)`. The result is valid and `Ok`.
  The compiled cycle has **0 CKP toggles**: the lane shows a tooth that the signal does not have.
  (b) `[1000,1002)` or `[1000,1001)` is valid and compiles without VR. With `vr_ckp` it is
  `VrToothTooNarrow`. A 1-unit cam window does the same under `vr_cam`. Because of D18 the preview
  never compiles with VR options, even when the channel's `sensor` is `vr`. The page therefore shows
  `Ok` and saves a file that a device using its VR sensor block will refuse. Nothing in `src/` checks a
  minimum edge gap (`minEventGap` is used only inside `core/`). A 1-unit `mingap` is therefore also
  passed on for the device to mis-time. The mouse path (64-unit resolution) cannot reach this case;
  the degree fields can (0.18 unit per mdeg on CKP).
- evidence: ran `reference_model.py`: `(1001,1002) valid; vr=False events=2 ckp_toggles=0`;
  `(1000,1002) valid; vr=True compile=VrToothTooNarrow`; `units(5500mdeg)=1001 units(5505mdeg)=1002`.
  Contract `signal_model/README.md` §6.5 line 251 states the vanishing case.
- fix: either refuse it in `apply` (`TooFine`) when a windows channel has two edges closer than 2·R
  units in its domain (cyclically), with fixture rows for both cases, or make `sg_compile` also compile
  with `vr_ckp`/`vr_cam` taken from channels whose sensor is `vr` and show that status in `status`.
  The first fix keeps D18 intact.

### 3. major (plausible): symmetric → missing has no pool-room refusal before the build, and the overflow lands on `Session::hist`
- where: §6.3 `SetMode` row (only "→ windows" states `PoolOverflow`), §6.4 `Session` layout
- scenario: CMP1 is windows and uses all 512 pool words (reachable with repeated `PaintLevel`). CKP is
  symmetric. `SetMode(ch0, missing)` must insert one run word in front of CMP1's words, so 513 words
  are needed. An implementation that shifts the higher words up before `validateProfile` writes
  `scratch.pool[512]`. `pool` is the last member of `Profile` (1,264 B, alignment 2), and `hist`
  follows `scratch` in `Session`. In wasm32 that write overwrites the low half of the `hist` pointer.
  There is no sanitizer in the module, so the next undo snapshot goes to a wild address. `RunInsert`
  has the explicit "512 used → PoolOverflow" rule; `SetMode` symmetric→missing does not.
- evidence: read §6.3 and §6.4; checked the `Profile` layout in `contracts/signal_model/README.md` §6.4
  against F5 (1,264 B). Whether G2b shifts before checking is an implementation choice, so this is
  plausible, not observed.
- fix: add to the `SetMode` row "symmetric → missing: 512 pool words already used → `PoolOverflow`
  (before building)", and add a pool-full fixture row for it.

### 4. minor: `SetEnabled a=1` on an already enabled channel is unspecified
- where: §6.3 `SetEnabled` row
- scenario: `sg_op(SetEnabled, 1, 0, 1, …)` on an enabled windows CMP1. Read literally ("Enable: the
  channel becomes symmetric…") the call resets the drawn cam. The row also does not say that the
  channel's pool words are removed, which only "Disable" states. Without that, the candidate fails as
  `NotCanonical`. A no-op reading returns `Ok` unchanged. The reference and the C++ can each pick a
  different reading. If both read it as a reset, a drawn cam is silently destroyed.
- evidence: read §6.3. §6.7 does not require a row for this case.
- fix: state "Enable on an enabled channel: no change (`Ok`)" and add a fixture row.

### 5. minor: the JSON member count for symmetric channels is wrong
- where: §6.2 bullet "`symmetric`: the first eight members (through `duty`)"
- scenario: there are seven members up to `duty` (`mode, sensor, polarity, invert, phase, teeth, duty`);
  the missing form has eight. The channel-end rule ("missing or extra members for the mode (first
  bullets above)") refers to this bullet. One author can require eight members (for example `runs`)
  for symmetric while the other requires seven. A symmetric canonical text would then fail as
  `JsonShape` in one implementation only.
- evidence: counted the members in the canonical example (§6.2 lines 170–171).
- fix: "the first seven members (through `duty`)".

### 6. minor: missing → symmetric changes the waveform without a refusal
- where: §6.3 `SetMode` "missing → symmetric: runs removed"; D14
- scenario: a 60-2 crank (`t58 m2`) switched to symmetric becomes 60 teeth with no gap, and `status`
  is `Ok`. `h` runs become normal teeth. D14 refuses windows → parametric to avoid exactly this kind of
  silent loss. Undo recovers the profile.
- evidence: read §6.3 and D14.
- fix: refuse with `BadMode` when any run is not `t`, or state the loss in UG-8 and add a fixture row
  that fixes the expected result.

### 7. minor: three mutants can survive the planned rows, and E2.2 does not check its own thresholds
- where: §9 M2/M8/M10, §6.7 drag rows, §6.10 summary lines, acceptance.sh E2.2 (lines 158–161)
- scenario: M8 (snap rounds half down) is killed only by a drag whose `raw·div ≡ 32768 (mod 65536)`,
  for example ch0 Deg1 raw 4096 (22.5°). §6.7 does not require such a row. M10 (pixel off by one,
  ±64 units) is killed only by a `page: true` row in `Free` snap; under Deg5 a ±64 change rarely
  changes the snapped value. The conversion claim has no counter in `edit_ops: …`, so a loader that
  finds 0 parametric golden channels passes. E2.2 only `tail`s the logs: "`refused ≥ 1000` and equal to
  `unchanged_on_refusal`" is not evaluated.
- evidence: read §6.7, §6.10, §9 and acceptance.sh lines 158–161. I did the modular arithmetic by hand.
- fix: require one exact-tie drag row per snap mode, and at least two `page: true` rows in `Free`. Add
  `conversions=<n>` to the `edit_ops` line. Make E2.2 parse and assert both conditions.

### 8. minor (plausible): a reference built on Python's `json` module would produce wrong reject and canonical rows
- where: D13, §6.7, `reference_edit.py`
- scenario: `json.loads` accepts `NaN`/`Infinity`, takes the last of repeated members, accepts lone
  surrogates `\ud800`, and has no depth-16 limit. `json.dumps` escapes non-ASCII by default
  (`ensure_ascii=True`). A reference built on them would write `reject` statuses or canonical texts
  that contradict §6.2. G2a would then fail on a correct C++ parser, or be "fixed" to match. This is
  a gate stall at best, and at worst a shared misreading if the C++ author follows the fixture.
- evidence: these are standard CPython `json` behaviours. The plan does not say how the reference
  parses or emits JSON.
- fix: state in §6.7 that the reference uses its own strict tokenizer and emitter, and add
  `--selfcheck` cases for `NaN`, a repeated member, `\ud800`, depth 17 and a non-ASCII name.

## Python reference ⇄ C++ shared misreading (K3), overall
`PaintLevel` and `domainEdges` each have a brute-force oracle in the reference and in the C++ test. The
C++ conversion test compares against the existing compiler, which is independent of both. Those parts
are adequately guarded. The residual risks are the spec gaps in findings 3, 4 and 5. Both authors
work from the same text there, and no compiler cross-check covers them.

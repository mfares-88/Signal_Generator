# Refute — plan 17 (+ acceptance.sh), lens `board-independence` extended to UI behaviour

Reviewer: refuter, plan stage (§9.1). Read only, except this report. Base: working tree on
`claude/loving-bell-nf5984` (fc6ca9f + untracked plan files). Vendored LVGL 9.2.2 read under
`.pio/libdeps/esp32-s3-n4r8/lvgl` (read only).

## Checked and found sound (no finding)

- Same screen code: the sim compiles `lib/ui_lvgl/**/*.cpp` minus `serial_cli.cpp`; `serial_cli.cpp`
  is the only UI file that includes `Arduino.h`/`AppHost.h` (grep). Screens reach the board only
  through `ports/board.h` (`board::caps`, `uiRuntime*`, `pixelAlloc/Free`, `touchFineMoves`).
- No preprocessor conditional in screens (UI.2, M.2 cover `lib/ui_lvgl` minus serial_cli, `lib/ui_model`).
- Simulator config = device `lv_conf.h` + named overrides (A.2 allow-list); `LV_STDLIB_BUILTIN` on the
  device, so `pool_peak` is meaningful.
- User answers (addendum §11): arc stays default (D18); keypad has OK and Cancel (§5.9 map);
  no recent chips (§1 "Not in this cycle"); OK disabled unless Fresh/Valid (§5.9, Q4); first key
  replaces (NumEntry, Q5). Q7 keypad-RPM and Q10 steppers are R2, after the cut line, and §6.1 says
  R2 is probably cycle 18 — disclosed, not a defect.
- Old keypad draw order (label created before the matrix, `ui_widgets.cpp:427-433`) means
  `expectUnoccluded` does fail on cycle-16 code, as D15 needs.

## Findings

### 1
severity: major
where:    plan §5.10 "Audit" row (rules `overlap`, `<screen>` attribution); A.5
scenario: SWEEP/WAVE pages are full-screen opaque overlays on `screen_main` above the tabview
          (`ui_widgets.cpp:221`); the keypad is on `lv_layer_top()` (`ui_widgets.cpp:410`); the open
          dropdown list is a child of the screen (`lv_dropdown.c:671`). LVGL's visibility test
          (`lv_obj_area_is_visible`, `lv_obj_pos.c:857-887`) checks HIDDEN flags and parent clipping
          only, never occlusion by a later sibling or layer. So at every sweep/wave/keypad checkpoint
          the HOME arc/buttons underneath are "visible" interactive objects that intersect the
          overlay's targets, neither is an ancestor of the other -> non-waivable `overlap` findings
          on the cycle-16 screens -> G5 cannot go green unless the implementer invents an occlusion
          rule the plan does not specify. Second effect: underlying SWEEP `target_min`/`gap` findings
          seen while the keypad is open are labelled `keypad|...`; A.5 requires `keypad=0` at B6
          while SWEEP is unmigrated until R1 -> B6 unpassable, or those findings get waived under the
          wrong screen.
evidence: read lv_obj_pos.c:857-917, ui_widgets.cpp:221,410, lv_dropdown.c:671, plan §5.10, acceptance.sh A.5.

### 2
severity: major
where:    plan §5.10 Audit row, rule `offscreen` ("any visible object not inside the display")
scenario: "visible" is undefined. (a) Flag-based: the HOME screen is an `lv_tabview` with >= 2 tabs
          (`ui_shell.cpp:123-133`); inactive tab pages lie outside the display -> non-waivable
          `offscreen` at every checkpoint. (b) `lv_obj_is_visible`: an object wholly outside the
          display clips to nothing and returns false (`lv_obj_pos.c:879`), so a control pushed fully
          below 272 px by a layout overflow is neither "visible" nor a target -> `offscreen`,
          `target_min` and coverage all miss it. Either reading breaks the gate in one direction.
evidence: read lv_obj_pos.c:857-917 and ui_shell.cpp:123-137. The "rows partly below the fold on
          the scrollable ADVANCED page" false positive is plausible, not run.

### 3
severity: major
where:    plan §5.9 "Closed box (P7)"; §5.10 `expectShown`; I10; acceptance.sh P7.3; §9.3 (no mutant)
scenario: `lv_dropdown_set_text` returns without invalidating when the pointer is unchanged
          (`lv_dropdown.c:172`); the design always passes the same static `s_dd_closed`, so the
          repaint depends wholly on `lv_obj_invalidate(dd_patterns)` after every fill.
          `expectShown(dropdown, ...)` reads "its fixed text", i.e. the buffer, which is correct
          whether or not the invalidate ran. P7.3 needs only >= 1 invalidate line anywhere in
          `screen_home.cpp`. A build that refills the buffer on resync but omits the invalidate on
          that path passes P7.3 and `home_closed_text` while the panel keeps the old name. This is the
          exact F2 mechanism of P7. MA4 removes the whole refresh, so it does not cover it.
          `flushedPixels()` exists but no P7 assertion uses it.
evidence: read lv_dropdown.c:168-177, plan §5.9/§5.10/§9.3, acceptance.sh:238-239.

### 4
severity: major
where:    acceptance.sh K.4 (:131-133); run_sim.sh `touched_pio` (§5.10); I3
scenario: The check counts files under `.pio/libdeps` newer than `start.stamp`, which run_sim.sh
          writes at the start of each run. An LVGL file edited during a G5 fix round, before the
          final `--sim` run (for example to get LVGL linking on the host), or copied with its mtime
          kept, gives `touched_pio=0` and K.4 `count=0`. `.pio/` is git-ignored and K.1 does not
          cover it, so no content baseline exists. The locked area can be changed with every gate
          green. Also plausible: a loop D (`pio run`) after `--sim` can rewrite PlatformIO metadata
          under `.pio/libdeps` (e.g. `integrity.dat`, which is present), giving a false K.4 hit.
evidence: read acceptance.sh K.1/K.4 and listed .pio/libdeps/esp32-s3-n4r8. The PIO rewrite is plausible, not run.

### 5
severity: major
where:    plan §5.9 keypad row; acceptance.sh UI.3 (RE_SIZELIT :37), P8.1, P8.2 (:242-243); D16
scenario: UI.3 flags only 480/272/1280/800; P8.1 and P8.2 match only the two exact cycle-16 strings.
          A keypad written as `lv_obj_set_size(kp_bm, 296, 248)` with `pad_all(…, 12)` and a 152 px
          column passes every S1 static row. At 1280x800 that fixed-pixel keypad still fits inside
          the screen, and size findings there are not gated (D16), so loop A misses it too. The
          plan's own keypad text embeds literals ("padding 12", "65 %") that are not `Metrics` fields
          (Compact pad 8, edge 6, addendum §4.2), which contradicts its "no literal coordinate"
          sentence. Only the Compact arrangement is specified for S1, so the Expanded class gets an
          unspecified layout.
evidence: read acceptance.sh :37, :242-243, :252, plan §5.9, addendum §4.2-§4.3.

### 6
severity: major
where:    plan §5.10 Audit row ("each key of a matrix and each row of a table is a target")
scenario: The rows of an open `lv_dropdown` list (`lv_dropdownlist_class` on the screen) are not
          listed as targets, and no scenario has to take a checkpoint with the list open. In S1 the
          HOME dropdown stays (D17) and is the pattern-picking surface of the flashed `c17-S1`
          image. Its option rows are never compared with `min_target` (40 px), so the main
          bare-finger surface (Q8) of the S1 image has no touch-target gate.
evidence: read plan §5.10, D17, lv_dropdown.c:671. That the rows are below 40 px is plausible (not measured).

### 7
severity: major (R2, after the cut line)
where:    plan D18; §5.9 HOME table, row 1 (`SHORT_CLICKED` = tap, `LONG_PRESSED_REPEAT` = repeat)
scenario: On a pointer, LVGL sends `LONG_PRESSED` after `long_press_time` and sets `long_pr_sent`
          (`lv_indev.c:1277-1284`); `SHORT_CLICKED` is sent on release only when `long_pr_sent == 0`
          (:1355); the first `LONG_PRESSED_REPEAT` comes one repeat period later (:1291-1294). A
          press released inside that window (defaults about 400-500 ms, plausible) therefore steps
          nothing, and every hold starts stepping only after about 500 ms. `REPEAT` is also skipped
          while `scroll_obj` is set (:1291): finger jitter on a scrollable parent stops the repeat on
          the panel, but the still pointer of the simulator never shows it. `home_rpm_entry` "tap and
          hold" does not probe this window.
evidence: read lv_indev.c:1277-1356. The default times are plausible; I did not read them.

### 8
severity: minor
where:    plan §5.8 `stepSize`/`stepApply` against D18 and §8.2 `test_ui_stepper`
scenario: A tap sets repeats to 0, and each held repeat adds 1 before `stepSize(repeats)` (1 for 0..9).
          That gives 9 held steps of 1 RPM, then 10. D18 says "1 RPM for the first 10 repeats". The
          test row "10 repeats then 10" can lock either reading.
evidence: read plan §5.8 and D18.

### 9
severity: minor
where:    plan §5.10 host board row ("draw buffer of 40 lines (as the device adapter)"); A2
scenario: The device buffer is `w*40*sizeof(lv_color_t)`, and `lv_color_t` is 3 bytes in 9.2.2. That is
          57,600 B, which is 60 RGB565 rows per partial strip, not 40. A simulator built to the plan's
          text uses different flush strips from the device, which affects any flushed-pixel
          assertion (`wave_flush_area`). The device touch read also merges moves below 3 px within
          50 ms unless `touchFineMoves(true)`. The simulator pointer contract leaves this out, so
          drag scenarios (arc, wave cursors) run a path the device does not take by default.
evidence: read display_jc4827w543.cpp:75-81, 103-110, 170-192 and lv_color.h:97-101.

### 10
severity: minor
where:    plan D15 / `expected_fail.txt`; acceptance.sh A.6
scenario: Any failure satisfies an expected failure. On cycle-16 code, `keypad_readout` also fails
          for unrelated reasons: the old map has "Back", not "Cancel", and there is no disabled OK.
          `home_closed_text` also fails because there is no fixed text. A scenario whose occlusion or
          name check is broken still gives `expected_fail=2` at B5. MA1 (G9) later checks the
          keypad occlusion. Nothing checks the closed-name comparison except MA4, which removes
          the whole refresh.
evidence: read ui_widgets.cpp:383-397 (old key texts), plan §5.10, §9.3.

### 11
severity: minor
where:    plan §8.3 ("every PNG opened ... text clipping, alignment, contrast, state feedback")
scenario: The plan makes a Loop A pass depend on an agent's verdict on contrast from simulator
          PNGs. Contrast and legibility on the panel are hardware-only (addendum §7 "Hardware only";
          A2: panel colour not simulated). A per-PNG "contrast ok" in a gate report would state a
          hardware-only property as checked. Every other place in the plan (§11.2, §18) keeps
          legibility and touch accuracy hardware-deferred.
evidence: read plan §8.3, §14 A2, §11.2; addendum §7.

## Verification

- Read: plan 17 (all), acceptance.sh (all), addendum §3, §4.3, §7, §11.
- Read vendored LVGL 9.2.2: lv_obj_pos.c:857-917, lv_dropdown.c:168-177/638-671, lv_indev.c:1277-1356, lv_color.h:97-101.
- Read device code: display_jc4827w543.cpp, ui_widgets.cpp:221/356-457, ui_shell.cpp:123-137, screen_home.cpp:380-435, PatternDir.cpp:70-92.
- No build, loop or acceptance row run (plan review, read only). Loops A–D: NOT-RUN. Hardware: none touched.

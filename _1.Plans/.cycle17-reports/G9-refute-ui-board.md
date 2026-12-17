# G9 refute: board-independence + UI behaviour (diff c17-B4..c17-S1, read at c17-S1)

Lens: board-independence + UI behaviour. Read-only. Files read with `git show c17-S1:<path>`;
LVGL APIs checked in `.pio/libdeps/esp32-s3-n4r8/lvgl/src` (library.json version 9.2.2).

## Findings

### F1
severity: major
where:    lib/ui_lvgl/ui_keypad.cpp:86-93 (close_keypad from on_key), 176 (VALUE_CHANGED)
scenario: The button matrix has no CLICK_TRIG control, so LVGL 9.2.2 sends VALUE_CHANGED on
          PRESSED (lv_buttonmatrix.c:446-453), and on_key deletes the overlay on the press of OK or
          Cancel. lv_obj_delete -> lv_indev_reset(indev, obj) (lv_obj_tree.c:501) only clears
          act_obj; it does not set wait_until_release (lv_indev.c:1636-1672, 1461-1482). On the
          next indev read with the finger still down (read period 33 ms, include/lv_conf.h:75),
          indev_proc_press finds act_obj == NULL and searches again (lv_indev.c:1150-1160), so the
          object under the finger on the page behind the keypad (SWEEP value-box page) gets
          PRESSED and, on lift, CLICKED. A normal tap lasts several reads, so OK/Cancel can click
          through to whatever lies under that key (a button or spinbox on the sweep page, which
          may open the keypad again or send a command). OK also commits on press, so sliding off
          OK cannot abort.
evidence: LVGL source paths above read; mechanism verified in source. The concrete consequence
          (which widget is under OK/Cancel, and whether the sim's 60 ms tap, harness.cpp:82-89,
          gets a second pressed read) was not run: plausible. No scenario asserts "nothing else
          was clicked after OK/Cancel".

### F2
severity: minor
where:    lib/ui_lvgl/ui_keypad.cpp:147 (and header comment line 4)
scenario: The value readout uses `&lv_font_montserrat_28` for every UiClass, while Metrics has
          `font_value` ("large numeric readout", lib/ui_model/Metrics.h:19). The file's header
          claims "Every size comes from Metrics". On a class whose font_value differs (compact
          480x272 vs 1280x800) the readout size does not follow Metrics; a long signed/decimal value
          in the 1/3-width column at 480x272 relies on wrap.
evidence: read ui_keypad.cpp and Metrics.h at c17-S1.

### F3
severity: minor
where:    sim/lvgl/scenarios/scenarios.cpp (keypad_readout lines 155-184, sweep_roundtrip 69-77)
scenario: Gate gap: no scenario taps Cancel or CLR/backspace, opens the keypad twice in a row,
          or checks the pool after repeated open/close. A defect where Cancel commits, or where
          close leaves an allocation behind (below the 75 % pool_peak gate; the gating run is
          already at 74 %, G6 report), would pass Loop A. "First key replaces" IS covered
          (typeKeys("12") -> readout "12").
evidence: read scenarios.cpp and G6-ui-lvgl.json at c17-S1.

### F4
severity: minor (plausible)
where:    lib/ui_lvgl/screens_base/screen_home.cpp:256-278 with lv_dropdown.c:1097
scenario: LVGL sends VALUE_CHANGED only when the picked row differs from sel_opt_id_orig. If a
          LoadStored/SelectSaved command is queued (submit true) but the owner then refuses it
          without publishing kHasSaved, the dropdown keeps the refused row selected; picking the
          same row again sends nothing, so the user cannot retry that row until something else is
          selected. The queue-full path (send_owned_name -> resync_saved) is correct.
evidence: LVGL path verified; whether the owner publishes kHasSaved on a refused load was not
          checked: plausible.

## Checked, no defect

- refresh_closed_text (screen_home.cpp:442-448): the only writer of s_dd_closed; invalidates on
  every call; called at build, on kHasPattern (also when the row is hidden) and from
  resync_saved. lv_dropdown_set_text stores the pointer and returns early on the same pointer
  (lv_dropdown.c:168-176), so the explicit invalidate is required and present.
- LoadStored/SelectSaved text ownership: AppBus.h:13 says false = caller keeps ownership;
  send_owned_name frees on false, never on true. No double free or leak.
- Bounds: kSavedMax 16, kStoredMax 16, built-ins 64 (builtin_tables_generated.h, 64 entries in
  builtin_patterns[]). Items 96 <= kPickItemsCap 160; rows 96 + 5 headers = 101 <= kPickRowsMax
  136; pickBuild/pickOptions stop at capacity without overrun.
- Keypad lifetime: one overlay on lv_layer_top(), single-open guard, deleted in close_keypad,
  maps file-scope (set_map stores the pointer), grid dsc arrays static, commit called after
  close with a copied req. Deleting the ancestor inside the child's event is safe in 9.2.2
  (deleted-event marking; RELEASED path returns on res != OK). OK ids 13/15 match the maps.
- Board independence: ui_keypad.cpp reads only board::caps() + Metrics; no #if in lib/ui_lvgl
  or lib/ui_model (only extern "C" guards in serial_cli.h). screen_home.cpp absolute pixel
  coordinates are pre-existing cycle-16 layout, covered by baseline and replaced in R1-R3.
- Simulator fidelity: CMakeLists compiles lib/ui_lvgl/*.cpp and screens_base/*.cpp unchanged
  (only serial_cli.cpp excluded), LVGL from .pio read-only with -w only on LVGL, lv_conf_sim.h
  is the device lv_conf.h plus the four §20.2 overrides; -Wno-error exceptions removed at S1.
- Waiver lists: audit_baseline.txt c17-B5..c17-S1 removes 14 `keypad` lines and adds none;
  expected_fail.txt at S1 has no entries.
- Hardware-only: G6 report lists touch, repaint and display as hardware-deferred; no pass
  claimed for them.

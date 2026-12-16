# Cycle 16 plan refuter: removal-completeness (saved by orchestrator)

Result: 1 major, 7 minor. DSL paths that must stay are not removed or broken (serial_cli.cpp has no LoadDsl/readNotes/dsl_error; K.2 freezes lib/dsl, PatternStorage, wifi_link, cmd_dispatch, serial_cli, DSL tests; scratch_dsl kept §6.6.2). s_kp_field_n reset by SWEEP (:1770). Weak hooks referenced only in ui_lvgl.cpp and main.cpp:153,156. Red counts re-run match plan; selftest pass=23.

1. MAJOR — §7 B7 (line 582), I11 (71), §12 (761-762): platformio.ini:42 build_src_filter compiles core/app_core/Executor.cpp as soon as G7 adds it while the old manager switch stays until G8 → two executors compiled at B7; B7 runs no loop D though I11 says every barrier passes C and D; §12 "revert G8 alone" leaves a never-built tree.
2. minor — RE_BUILDER (R2.1) misses CbParams (13), CbSub (7), CbRun (2), kStepNames, kSubNames, s_cb_prev_step (\bs_cb\b does not match it). Unused static const arrays give no -Wall warning.
3. minor — keypad `out` plumbing is builder-only (ui_lvgl.cpp:178,189,313,320,485,506,518,1607,1612,1639,1648); no check; would be moved into ui_widgets.cpp by U5.8.
4. minor — stale comments invisible to code_hits: ui_lvgl.cpp 5, 93, 135, 175-191, 332, 741-742, 766, 1529, 1603-1613; ui_lvgl.h:3-5; main.cpp:185 (no owner).
5. minor — android DslModel.kt:4-5, CustomBuilderScreen.kt:60-61 reference the removed LVGL builder (deferred territory); docs/ui_overhaul_playground.html CUSTOM tab (scribe has it).
6. minor — include/lv_conf.h LV_USE_SWITCH stays enabled; lv_switch only used by builder (flash effect plausible).
7. minor — write-only dsl_error path (no reader after R-1; wlDslError never called by wifi_link.cpp) ported into new OwnerOps.setDslError.
8. minor — E8.1 = 0 unreachable: kept gGen. reads main.cpp:971-972 (tel hooks), 1057, 1063 (boot); static_assert with PatternLibrary:: would match. §6.11 test_ui_registry "Registry.cpp only" cannot link uiClassFor (UiPolicy.cpp) → loop C red at B5.
Notes: U5.12 cannot go red by design; R2.4 deletion window plausible.

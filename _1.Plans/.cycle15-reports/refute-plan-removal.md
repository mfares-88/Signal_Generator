# Cycle 15 plan refuter: removal-completeness (saved by orchestrator)

Result: 3 major, 5 minor.

- F1 MAJOR — §5 G1/G3a-m, A1.9, A2.1; tools/run_pipeline.sh:342-352: loop C FAILs when a test/test_*.cpp exists but is not in the manifest. After G1 new test sources exist unlisted → A1.9 fails; at B2 test_board_jc4827w543.cpp and test_gen_log.cpp unlisted until G3a-m → A2.1 fails; I11 broken. VERIFIED in scratch copy: `LOOP C logic FAIL exit=1 tests=0/20 msg="test/test_app_text.cpp is not listed"`.
- F2 MAJOR — §6.10 shim list lacks ctrl_msg.h; G6 deletes lib/ui_lvgl/ctrl_msg.h; byte-identical reference serial_cli.cpp:25 and cmd_dispatch.cpp:19 include it → test_app_dispatch_diff stops compiling at G6, A6.6 fails. Same, weaker, for serial_cli.h / cmd_dispatch.h rewritten at G4. Inferred.
- F3 MAJOR — §8 A1.6, A4.1, A4.2, A6.2, A6.3, A3b.6: `\|` inside markdown tables, copied raw, is a literal pipe in grep -E / perl → vacuous pass. VERIFIED: A6.2 `|`=207 lines, `\|`=0; A4.2 `\|`=0/0 vs real 38/2 (passes before any work).
- F4 minor — I6 vs A6.3/§6.8: ui_lvgl.cpp:926,1740 still call sweepCurrentRpm(); A6.3 only greps sweepSet.
- F5 minor — A4.1 vs A4.4: ui_lvgl.cpp:225-226 comments (NvsStore.h, ctrl_msg.h) match A4.1 but are not among the 7 lines A4.4 allows; :223 goes stale.
- F6 minor — A6.2 strips comments; stale comments survive: main.cpp 16 lines (:10 MSG_SET_PATTERN, :14/:1123-1124 gCtrlQ, :107 ctrl_msg.h); NvsStore.h:22,124,138; CaptureRecorder.h:43,47 (g_rpm extern); Sweep.h:52 (A3b.2 forbids edit); wifi_link.h has 5 lines (:4,6,32,40,57), not 3.
- F7 minor — old path `lib/sweep_compression` in line 1 of six storage files (A3b.2 forbids edit), test_nvs_schema.cpp:1,3, and _0.Overview-Diagram/architecture_overview.md (:3, 88-114, 260-274, 288-306, 425-470, 543-557, 597; gCtrlQ/CtrlMsg as central mechanism). No owner.
- F8 minor — wifi_link.cpp:88-135: third flat JSON scanner (global jsonFindKey/jsonGetStr/jsonTypeIs) stays next to app::json*; R-1/R-2 promise one dispatcher; not in §15.

Checked fine: extern red-run 11 lines covered; extern "C" in ui_lvgl are functions; test/reference/ outside glob and purity scans; core/app_core not compiled twice unless src/fwd fallback AND build_src_filter both applied; PatternLibrary has no storage dependency.

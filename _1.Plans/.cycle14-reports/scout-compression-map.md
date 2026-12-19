# Scout: compression footprint (Cycle 14)
Source: scout agent, read-only grep. Line numbers at commit 6c16d3d.

## lib/sweep_compression (sweep and compression share one task + state)
- SweepCompression.cpp:57-64 s_comp_cfg defaults: remove. :3-19 header comment: update.
- :67-69 s_base_rpm / s_current_rpm: shared, KEEP.
- :130-227 calculateCompressionModifier(): remove.
- :335-398 sweepCompressionTask: keep sweep phase; remove compression phase :369-383 and comp.enabled clauses :354, :385.
- :400-424 sweepCompressionInit (task "sweepCompTask" :419): KEEP.
- :454-458 compressionSet(): remove. :61-75 sweepSetBaseRpm()/sweepCurrentRpm(): KEEP.
- SweepCompression.h:40-46 CompressionConfig: remove; :59 compressionSet decl: remove; :3-6, :55-57 comments.
- CompressionTables.h (whole file): remove.
- NvsStore.cpp:29-33 g_comp_* globals; :52-56 kKeyComp* (comp_en, comp_cyl, comp_thresh, comp_peak, comp_dyn); :339-387 set/getCompression; :421-446 comp block in loadAllToGlobals; :455-456 comp save: remove.
- NvsStore.cpp:41 comment: "Adding new keys is OK without a SCHEMA_VERSION bump; removing or retyping is not."
- NvsStore.cpp:183-212 schema check: KEEP. NvsStore.h:39 SCHEMA_VERSION = 1.
- NvsStore.h:52-56 DEFAULT_COMP_*; :118-123 decls; :159-163 extern g_comp_*: remove.
- Sweep must keep: sweepSet, sweepSetBaseRpm, sweepCurrentRpm, sweepCompressionInit, sweep step fns, g_sweep_* keys.

## Serial CLI
- serial_cli.cpp:54-63 enqComp(); :226-236 COMP handler; :453 "COMP" in text detection; serial_cli.h:12 usage. No legacy compression opcode.

## WiFi
- cmd_dispatch.cpp:283-299 "comp" verb (fields on/cyl/thr/peak/dyn); cmd_dispatch.h:9 verb list.

## UI (ui_lvgl.cpp)
- :783 COMPRESSION advanced row; :991 on_adv_row_comp; :150-181, :207, :318-325, :372-375 statics/decls;
  :858-876 comp_arc_set_interactive; :971-990 update_live_arc comp branch :980-983 only;
  :1908-2046 comp panel (close/back/stop/live_tick/apply/open). Status pill + live arc helpers shared with sweep: keep.
- :4, :36 comment/include; ui_lvgl.h:4 comment.

## main.cpp / ctrl_msg.h
- main.cpp:497-515 MSG_SET_COMPRESSION; :790-810 comp restore at boot; :737-739 log text.
- ctrl_msg.h:26 enum; :44-52 payload.comp.

## lib/ckp_gen
- CkpGenerator.h:75-84 getCycleStartUs() — only consumer is compression. TableCkpGenerator.h:53, :72-73, :106-107; .cpp:98, :341, :476-477, :514.

## Tests / contracts / core / tools: no compression references (word matches only).

## Android (deferred, NOT edited): strings.xml:33; AdvancedScreen.kt:44,52,68,167-202; DeviceRepository.kt:254; ConnectionViewModel.kt:224-225; AppNav.kt:116; NdjsonProtocol.kt:25,113; NdjsonProtocolTest.kt:77.

## Docs
- 12.Phase0-Bench-Guide_JC4827W543.md:109-112, :137; 11.Master-Execution_plan.md:39, :247, :291;
  architecture_overview.md (many); docs/ui_overhaul_playground.html; 6.Bench-verification-Steps.md.

## Config
- partitions_signalgen.csv:4 comment mentions "comp" — LOCKED file, do not touch.
- platformio.ini, lv_conf.h, PatternStorage.*, LittleFSInit.*: word matches only.

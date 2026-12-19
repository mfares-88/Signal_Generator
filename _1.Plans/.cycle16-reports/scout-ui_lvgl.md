# Cycle 16 scout: lib/ui_lvgl/ui_lvgl.cpp (3,415 lines at 010f615) — saved by orchestrator

## Structure
1-12 header comment (stale: DSL modal, Capture page) · 13/3414 `#if defined(SIGGEN_HAS_DISPLAY)` · 15-36 includes (Arduino, Wire, esp_heap_caps, Arduino_GFX_Library, PINS_JC4827W543, TAMC_GT911, portmacro, PatternLibrary.h, Sweep.h, AppBus.h) · 44-51 colours · 55-67 touch/panel config (kTouchSda/Scl/Int/Rst from I2C_SDA/TOUCH_INT…, kPanelWidth 480, kPanelHeight 272, kTouchRotation ROTATION_INVERTED, kDisplayRotation 0, kArcReverse) · 70-79 layout SCREEN_W/H, LEFT_* (8,32,224,224), RIGHT_* (240,12,232,252) · 81 touchController (GT911) · 84-87 callback statics · 91-163 widget globals · 167-194 keypad state · 196-222 WAVE + builder canvas globals · 224-266 display/indev handles, s_screen_w/h, s_ui_mux 232, pending block 234-257 · 270-277 styles · 279-346 forward decls · 350-356 log/millis · 360-366 flush (gfx->draw16bitRGBBitmap) · 368-408 touch read (coalesce via s_wave_drag_coalesce_off) · 410-413 rotation · 415-480 init_styles · 482-525 make_value_box / spin commit · 527-531 on_tabview_changed · 539-681 HOME · 683-751 ADVANCED · 753-799 create_main_screen (tabs 768-770 HOME, CUSTOM, ADVANCED; build_custom_tab 796) · 807-825 ui_force_output_off/on · 827-860 HUD status pill · 862-927 page helpers · 929-1020 handlers · 1022-1096 ui_init (gfx->begin, GFX_BL 1040-1041, Wire.begin 1046, touch begin 1047, lv_init 1051, draw-buf rows {40,20,10,5} 1064-1082, display 1086, indev 1090-1092) · 1098-1167 public API (all stash under s_ui_mux) · 1169-1193 LED helper · 1195-1300 apply_pending_updates · 1302-1306 ui_task_handler · 1312-1530 dropdown/search (category_for_pattern 1312, fuzzy 1331-1415, rebuild 1434 opts[4096], filter 1518) · 1532-1581 keyboard · 1589-1695 numeric keypad (shared) · 1700-1846 SWEEP page · 1848-2262 WAVE page (weak hooks 1855-1871) · 2263-3414 CUSTOM/DSL builder.

## Builder (remove as one range 2263-3413)
Statics s_cb (2303), scratch[4096] (2439, cb_compiled_stats), vbuf[4096] (3024, cb_draw_waveform), PSRAM canvas (3083), step 5 submit LoadDsl via app_bus (3131-3143), readNotes (3122).
Outside references to change: 96, 769, 796 (tab handle/creation/build; ADVANCED index 2→1); 527-531 on_tabview_changed (cb_free_canvas, hardcoded `!= 1u`); 1603-1615 close_numeric_keypad builder_commit branch (render_custom_step); forward decls 283, 324-325. Keep ui_force_output_on (817, also used by SWEEP 1757).

## Shared helpers
styles; make_value_box (HOME, SWEEP); numeric keypad (SWEEP, builder via s_kp.out); ui_force_output_off/on (SWEEP, WAVE, builder); page overlay/back header/live arc (SWEEP, WAVE); status pill; keyboard (dropdown filter); wave_* primitives WAVE only (builder has its own plotter).

## Board/size knowledge
480/272 at 59-60, 70-71, 74-79, 228-229 (overwritten 1059-1060 from gfx), 602/620 dropdown/filter, 898 arc 160, 1536 keyboard 480×116, 1816 pill (340,188), 2226 comment. SIGGEN_HAS_DISPLAY: file guard; ui_lvgl.h:14-15 errors without it; main.cpp:43-63 stubs; platformio.ini:37. PINS_JC4827W543: I2C_SDA/I2C_SCL/TOUCH_INT/TOUCH_RES (55-58), GFX_BL (1041), `gfx` object (defined in the vendor header — confirm).

## Cross-module
app_bus submit SetSweep 1756, readState 1766; sweepCurrentRpm 920, 1734; weak hooks ui_get_active_pattern_for_wave / ui_get_edge_counter (1855-1871; strong in main.cpp:153,156; used 1929, 2044, 2058, 2116, 2017, 2101); PatternLibrary builtinCount/builtinByIndex/friendlyName 1448-1458. s_ui_mux portMUX in every ui_update_* and apply_pending_updates; pending flags 234-257.

## Warnings (8 × -Wdeprecated-enum-enum-conversion, LV_PART_* | LV_STATE_*)
788, 1689, 1690, 1691 (kept code); 2668, 2669, 2670, 2807 (builder — disappear with removal). 4 remain.

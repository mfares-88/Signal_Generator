# Cycle 16 plan refuter: board-independence (saved by orchestrator)

Result: 4 major, 5 minor.
F1 MAJOR (partly plausible) — §6.1/§6.7/§6.9 display port cannot host master §4.4 P4 route (esp_lvgl_port/adapter behind the board's display port; 800×1280 portrait rotated to landscape, triple-buffer anti-tearing). Shell owns lv_display_create, render mode, draw buffers, tick, task handler; port has no rotation fact; displayFlush is blocking per partial area in UI orientation → P4 adapter must rotate every flush itself or reopen the B1 contract in Phase 2. (esp_lvgl_port owning display/task/tick: from memory.)
F2 MAJOR — U5.9 "moved verbatim" proof for locked panel/touch code diffs against tag c16-B4, not 010f615; G2/G4 edits to ui_lvgl.cpp:55-67, 410-413, 1030-1060 (kTouchRotation, GFX_BL order, setRotation) fit inside R2.4's "added ≤30" and are never compared to the bench-verified baseline.
F3 MAJOR — I10 only tested on Registry::offered; nothing checks ui_shell.cpp / screen_advanced.cpp call offered(); with all base screens Compact the S3 cannot show it; host_sim with full set at 480×272 would offer the editor.
F4 MAJOR — lvgl.h pulls in FreeRTOS (lv_conf.h:93 LV_USE_OS LV_OS_FREERTOS → lv_draw.h:28 → lv_os.h → lv_freertos.h:27-29); RE_FRAMEWORK catches only portENTER/EXIT_CRITICAL; misses portMUX_TYPE, taskENTER_CRITICAL, xTaskGetTickCount, vTaskDelay, pdMS_TO_TICKS, IRAM_ATTR; today's s_ui_mux (:232) matches no check.
F5 minor — §6.9 range :55-67 includes kArcReverse (used :569, :901) and kPanelWidth/Height (rule (a) says UI reads caps) — contradicts §6.7.
F6 minor — LVGL sized from caps, touch from gfx; mismatch only logs; kDisplayRotation 1/3 would break both (today adapts).
F7 minor — TouchPoint orientation unstated; P4 GT911 reports native portrait.
F8 minor (plausible) — headless board must still define display group (lib/ui_lvgl linked; main.cpp calls ui_init behind runtime Headless test); E5 omits this.
F9 minor — U5.5 bans only 480/272 (derived layout values remain); U5.12 cannot fail this cycle.
Checked OK: 109 mm diagonal (95.04×53.86 mm → 109.24 mm) → Compact; #ifdef in screens covered (U5.3/U5.3b); PINS_JC4827W543.h only included by ui_lvgl.cpp; UiClass boundary rows match master.

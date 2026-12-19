# G9 refuter — architecture/board lens (partial: turn limit)
No rule broken in the current tree.
- MAJOR: test/check_core_purity.py P7 word lists lack FreeRTOS/Arduino names (TaskHandle_t, SemaphoreHandle_t, millis, xTaskGetTickCount) and P10 compiles only .cpp; an unincluded core header with them passes (verified in scratch copy: 30 files, 0 violations). Exposed headers: Engine.h, Command.h, sig_model Status.h/EdgeEvent.h/Angle.h.
- MAJOR: acceptance.sh RE_PANELSEQ (U5.9) compares only gfx->/touchController/GFX_BL/Wire./kTouch*/kPanel*/rotation lines; touch move filter (50 ms, <9), draw-buffer rows {40,20,10,5}, heap caps flags, render mode, lv_display_create, indev setup, lv_init, tick cb never compared. Current file matches by hand.
- minor: ui_shell.cpp:162-181 ui_init builds screens without board::uiRuntimeLock (no effect on JC4827W543; matters on a board with its own LVGL task).
- minor: no cycle-16 row enforces "GPIO numbers only in board files" for src/ lib/ (U5.4 display names only; U5.2 UI only; ledcWrite/pinMode literal would pass).
Clean: K.1, K.3, locked areas untouched, display adapter hand-compared with 010f615, purity scripts, C1.*, U5.*, E8.4, UiClass Compact on 480x272, registry, lib/ui_lvgl and lib/app_exec includes, contract headers.
Not checked: Executor.h vs .cpp signatures; app_bus.cpp vs AppBus.h; firmware build.

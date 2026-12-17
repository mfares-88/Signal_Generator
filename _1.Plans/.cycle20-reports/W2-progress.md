# W2 progress (worktree c20Wui)

Done: screen_wifi.cpp (status by mode, confirm, set AP password, join list, typed SSID, password entry, QR, busy/result), registration, fake_bus link/scan/net-accept, lv_conf_sim QR line, CMake Net.cpp, 17 wifi scenarios, WIFI page in audit_all_screens.
Last results: tools/run_pipeline.sh --sim PASS, scenarios=29 failed=0 findings=0 pool_peak_pct=49; W.5 ui_forbidden=0 ap_pass_users=screen_wifi.cpp only; W.7 missing none; W.8 wifi_px=0 wifi_fonts=0.
Remaining (orchestrator): rebase on c20-W1, loop D (firmware compile with LV_USE_QRCODE 1).

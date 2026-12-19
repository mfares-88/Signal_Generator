# W1 progress (platform-esp), plan rev 4, contracts frozen at c20-G1 (6cfcf9b)

## Framework facts checked (Arduino-ESP32 3.3.13, IDF 5.5 prebuilt libs)
- A-W1: WiFi.mode() -> wifiLowLevelInit -> esp_wifi_set_mode -> espWiFiStart (WiFiGeneric.cpp:602-707); mode(m) == current returns true at once (:603-605).
- setAutoReconnect only sets _autoReconnect (STA.cpp:600-601), default true (:239).
- STA.cpp:160-171: the FIRST disconnect of a boot with reason != 8 makes the framework call disconnect()+connect() even with auto-reconnect off (static first_connect). Sys callbacks are inserted at the front (NetworkEvents.cpp:215), so that retry is already in flight when our handler queues the record. Driver tracks it.
- A-R4-2: one arduino_events task, one queue (32), callbacks run in list order per event (NetworkEvents.cpp:115-160): delivery is in order.
- A-FW6: scanNetworks(async, hidden, passive, ms, ch, ssid) sets config.ssid (WiFiScan.cpp:68-106); returns WIFI_SCAN_RUNNING both on start and when one runs -> check scanComplete() first.
- IDF docs (overview.rst:289-293): STA_DISCONNECTED on esp_wifi_disconnect only when connected -> leave-wait may time out; handled.

## Status
- [x] wifi_creds: loadApPass/saveApPass (key appw), clear() removes ssid/pass/prov by key
- [x] app_bus: isCallType +5 profile types; report slots, reportLink/reportNetScan/readLink/readNetScan; owner take/set
- [x] app_bus_owner.h (4 functions), exec_ports_esp (owner ops +4, netOps over ports::INetControl)
- [x] wifi_link driver of NetFsm (event queue 16, tags, leave-wait, single WiFi.begin, busy flag, scans async, lines of 21.4)
- [x] main.cpp: NetOps in gPorts, Unavailable in skip branch and on init failure, mgrStackFree hook
- [x] lv_conf.h LV_USE_QRCODE 1
- [x] static rows W.1-W.4, W.9-W.13, K.3 as expected (W2-owned keys pending: files_missing screen_wifi.cpp, page_text, secure_zero_ui, qrcode_sim)
- [x] loop D run 1: PASS image=1651520 ram=76664 warnings=0; ISR.1/2 count=0, onAlarm 403754d0 0x7a, BUT .iram0.text 83255 (+184)
- cause: std::atomic<bool>::exchange -> newlib __atomic_exchange_1 (stdatomic.c.obj, IRAM), pulled only by wifi_link.cpp.o (map archive table)
- [x] fix: s_net_busy is std::atomic<uint32_t> (inline S32C1I exchange)
- [x] loop D run 2 (PIPELINE_OUT=.pipeline-w1): PASS image=1651344 ram=76664 flash=1618781 warnings=0; image_delta=15392, ram_delta=2056
- [x] ISR.1 count=0, ISR.2 count=0, ISR.3 onAlarm 403754d0 0x7a, ISR.4 .iram0.text 83071; K.1 0, K.2 0, K.3 1/1/1, K.4 core_syms=0
- [x] W.1-W.4, W.6, W.9-W.13 as plan; keys owned by W2 not yet present: files_missing=screen_wifi.cpp, qrcode_sim=0, page_text=0, secure_zero_ui=0
- [x] O.1 equivalent (working tree): only W1 files changed by this gate
## W1 complete (not committed). Bench rows hardware-deferred to G-B1.

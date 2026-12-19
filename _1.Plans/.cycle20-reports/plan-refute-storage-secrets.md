# Plan 20 refute — storage + secrets (0 critical, 6 major, 6 minor). Orchestrator transcription.
M-1 §6.4 r1 L294-295, r4 L304-305: failed append/sync (FS full) unspecified; partial unsynced entry committed by next put -> mid-file damage -> StoreDamaged; compact() needs ~live bytes free on the 1 MiB partition (L361) -> store refuses writes for good. Fix: put truncates back to old end on any Io; Io-injection cases in T.1.
M-2 §9 M4 L752, T.1 L701: "index updated before sync" mutant survives the power-cut test (reopen rebuilds index). Fix: rec_ram_file.h failing sync; assert get -> NotFound after.
M-3 §6.4 r3/r5 L297-308: damaged/half-written 16-byte file header and live keys > idx_cap at open unspecified (reformat loses all, or compaction deletes dropped keys). Fix: specify; header-cut cases 0..15 in T.1.
M-4 §8.3 W.1 L716; acceptance.sh:56-57,250-253: pw_logs scans only wifi_link.cpp/wifi_creds.cpp/main.cpp; RE_LOGCALL misses Executor log(/logText( (Executor.cpp:56-60) and LV_LOG_*; RE_PWIDENT misses text/rnd/entropy; password travels via u.text through Executor/Net.cpp/app_bus/screen_wifi.cpp. Bench B-W.1/2 never Set/Join. Fix: widen files+patterns, selftest control logText(LogId::NetJoinFailed, c.u.text).
M-5 §8.1 RED.1 L692; acceptance.sh:278-283: new_pw searched only in captures/cycle20 logs; not in .cycle20-reports json; no station-password check anywhere; images not scanned. Fix: scan reports for the actual value read at G-B; images checked by hand (listed).
M-6 D-W1 L108; W.3 L717; acceptance.sh:255-257: W.3 counts calls, cannot detect esp_fill_random before WiFi.mode (today password made at wifi_link.cpp:224 before mode at :234). WiFiGeneric.cpp:602-698 mode() calls espWiFiStart(). Fix: ordering row.
m-1 D-W1: generate only after mode() returned TRUE.
m-2 I14 L81: NVS reformat (NvsStore.cpp:202-207, esp32-hal-misc.c:337-340) wipes wifi/appw and STA creds -> silent new password. Document in §12/B-W.4.
m-3 §12 L795 rollback: c19-G9f forgetWifi clear() wipes namespace incl appw (wifi_creds.cpp:49-54).
m-4 §6.10.1 L581: memset of dead stack buffer removed by GCC; use volatile/explicit wipe.
m-5 L403 caps.store_records 1000 vs 1,328,000 B for largest entries > 1 MiB partition shared with DSL (L361).
m-6 K2: LittleFS failure modes are no-space and failed sync, not torn tails; T.1 tests the wrong failure mostly (see M-1, M-2).
Sound: torn-tail rule; entry CRC covers key+record; esp_random.h; WiFi.persistent(false) (wifi_link.cpp:448); Arduino password logs only in unused SmartConfig paths; captures/**/*.bin ignored; .pipeline-*/ not ignored but sim-only data.

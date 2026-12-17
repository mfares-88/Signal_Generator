# Diff refute: W1/W2, lens concurrency / task context / driver vs NetFsm contract

Diff `c20-G1..d895a49`. Spec: plan 20 rev 4 §21.2-§21.4. Read-only review, stopped early at the
coordinator's request. Line numbers are for d895a49.

## Findings

### F1 (major, verified) A request scan deferred behind the background search always fails
- where: `lib/wifi_link/wifi_link.cpp:716-732` (onScanDone), with `core/app_core/NetFsm.cpp:98-104,121`
- scenario: Fallback, background ScanSaved running (~2 s every 30 s). The user taps SCAN (or a
  protocol-1 `scan` arrives), and the FSM defers it (rule 9). The background ScanDone (not found) is stepped:
  scanEnded(Bg) returns kActScanAll, and perform() starts the new scan (`scanNetworks` sets
  WIFI_SCANNING_BIT). Control then returns to onScanDone, and `if (current) WiFi.scanDelete()` clears
  WIFI_SCANNING_BIT and WIFI_SCAN_DONE_BIT of the new scan. When the new scan ends, the framework's
  `_scanDone` sees no SCANNING bit and returns early (`WiFiScan.cpp:115-118`): no results and no DONE bit.
  Our record then has the current tag, but `scanComplete()` returns WIFI_SCAN_FAILED
  (`WiFiScan.cpp:157-171`), so ok=0 and the request ends ScanFailed. The host case
  `scan_during_bg_scan=deferred` passes, but the board fails it every time.
- evidence: code read of the driver, NetFsm.cpp, and the vendored WiFiScan.cpp 3.3.13 (scanDelete at :177-185).

### F2 (major, verified) A driver-side "busy" refusal leaves the page waiting 75 s and then shows "No answer from WiFi"
- where: `core/app_core/NetExec.cpp:95-96`; `lib/ui_lvgl/screens_base/screen_wifi.cpp:29,642-656`
- scenario: a protocol-1 `provision` (or `scan`) holds `s_net_busy`, and the owner's `l.busy` is 0, so the page
  buttons are enabled. The user taps JOIN, and `request()` returns false: the owner sets `last_err=Busy` but
  changes neither `req_seq` nor `refused`. `update_wait` matches only on those two fields, so it shows
  "Working..." with the buttons disabled for kGiveUpMs = 10+60+5 = 75 s, then "No answer from WiFi".
  Bench row B-N.5b (§21.6) expects "WiFi busy".
- evidence: code read.

### F3 (major; flag lifecycle verified, trigger plausible) `s_leave_late` is not tied to any identity and stays set, so it can swallow the real loss in Sta
- where: `lib/wifi_link/wifi_link.cpp:126,354,370,744`
- scenario: a leave from a connecting station ends by time (kActAbortJoin at a join deadline, an LCD
  join or forget during Connecting, or a `WiFi.begin` that never started). `s_leave_late=true`
  stays set because only the next staLeave with `s_sta_active` resets it. A later join then reaches Sta, and the SoftAP goes off after 5 s.
  The AP drops the station with reason 8 (disassoc "leaving BSS", which some APs send on shutdown). Line 744
  consumes that record, and the FSM never gets StaLost. Mode stays Sta with no link and no rejoin, the SoftAP stays
  off, and the board is unreachable over WiFi until a power cycle (no reflash needed).
- evidence: the flag lifecycle is from a code read. Whether APs send reason 8, and whether the IDF raises no event when
  disconnecting while connecting, is plausible (the implementer's own reading of overview.rst).

### F4 (minor, verified against the IDF header) Scans started while a join is open always fail
- where: `core/app_core/NetFsm.cpp:113-121` (Bg found → kActJoinSaved plus the deferred kActScanAll
  in one step), `:221-227` (an LCD scan in Connecting/Disconnected)
- scenario: `esp_wifi_scan_start` returns ESP_ERR_WIFI_STATE while the station is connecting
  (`esp_wifi.h:554`, esp32s3 libs), so `scanNetworks` returns FAILED → ScanFailed. Rule 9 has no
  case for this, so the user sees "Scan failed" during every join.
- evidence: header read and FSM code read. This is a contract gap more than a driver bug.

### F5 (minor, plausible) kActScanAbort does not stop the radio scan
- where: `lib/wifi_link/wifi_link.cpp:428-433` (as §21.3 rule 7 specifies: `scanDelete()` only)
- scenario: `scanDelete` clears the Arduino bits but never calls `esp_wifi_scan_stop`. If the next scan
  starts before the old radio scan ends, `scanNetworks` sees no SCANNING bit and calls `esp_wifi_scan_start` while
  the old scan is still running. The old SCAN_DONE can then complete the new scan with stale results, or the
  IDF AP list stays allocated. The same applies to kActScanAbort followed by kActJoinPending (connect during a scan).
- evidence: WiFiScan.cpp read. IDF behaviour on overlapping scans not verified.

### F6 (minor, plausible) Any disconnect record counts as "the leave"
- where: `lib/wifi_link/wifi_link.cpp:364-365`, loop order `:1068-1069` (takeRequests before drainEvents)
- scenario: a loss record for the current association sits in the queue when a join request is taken.
  staLeave consumes it as the leave. If the station had re-associated (the framework retry) and is
  disconnected by our `WiFi.disconnect`, the real reason-8 arrives after the tag change with
  `s_leave_late=false`. It is forwarded as StaLost(new id, Other), and the new join fails at once.
- evidence: code read. The timing window is narrow (plausible).

### F7 (minor, plausible) A late failure of the old attempt is tagged with the new join
- where: `lib/wifi_link/wifi_link.cpp:368-370,744`
- scenario: a leave times out (1 s), and the tag changes. The old attempt's own failure (201/15/2, not 8)
  arrives later, gets the new tag, and fails the new join. Only reason 8 is filtered.
- evidence: code read. Depends on IDF event timing (plausible).

### F8 (minor, plausible) The framework retry touches the STA config from the event task while the wifi task joins
- where: framework `STA.cpp:170-172` (`disconnect(); connect();` in arduino_events), and `connect()` at
  `:344-355` (non-atomic get_config/set_config/esp_wifi_connect), against our `WiFi.begin` at `wifi_link.cpp:388`
- scenario: if the two overlap, the retry's set_config can restore the old network after our set_config.
  The station then joins the old network under the new tag, and GotIp leads to kActCommitCreds storing unverified
  credentials (this breaks D-W22).
- evidence: code read of both sides. The overlap needs a first-failure dispatch during staJoin (plausible, narrow).

### F9 (minor, verified) fwRetried can fall out of step with the framework's `first_connect`
- where: `lib/wifi_link/wifi_link.cpp:332,339-343`
- scenario: a dropped queue record (counted) means the driver never sees the disconnect on which the framework
  used its one retry. The next non-8 failure is then wrongly taken as the retry: `s_sta_active=true`, an extra
  staLeave waits up to 1 s, and `s_leave_late` may be set (feeds F3).
- evidence: code read. Needs evq drops, which every bench row requires to be 0.

### F10 (minor, verified) Copies of the typed password stay in freed LVGL heap
- where: `.pio/libdeps/esp32-s3-n4r8/lvgl/src/widgets/textarea/lv_textarea.c:252-253` (realloc of
  `pwd_tmp` per key), `:534-536` (SHOW: pwd_tmp freed without a wipe), `:411-412`;
  `screen_wifi.cpp:144-152` (wipes only the live buffers)
- scenario: typing a 20-character password leaves up to 20 freed prefix blocks, and SHOW/HIDE leaves the cleartext label
  buffer freed. close_wifi and go_view wipe only the current buffers. Separately, the page-static `s_link.r.ap_pass`
  (`screen_wifi.cpp:43`) is not wiped on close. It is the displayed SoftAP password, not a typed one.
- evidence: code read of vendored LVGL.

## Checks that passed (code read)
- Framework retry claim: confirmed. `STA.cpp:117` `static bool first_connect`, `:158-173` retries
  once for the first non-8 disconnect whatever `_autoReconnect` holds (only written at `:239,:601`).
  `first_connect` is not cleared by GOT_IP, so the retry also fires on the first loss in Sta.
  The workaround (fwRetried + the post-step idle at `wifi_link.cpp:700-703` + the staLeave loop
  `:357-369`) is correct for boot-join failure, first loss in Sta, and rejoin failure. Its gaps are F8 and F9.
- Rule 1: one `WiFi.begin` (`:388`). No `reconnect` or `esp_wifi_connect` in the file. `setAutoReconnect(false)` is called before
  the first begin (`:1046`).
- Event delivery order: sys callbacks are inserted at the front (`NetworkEvents.cpp:209-219`), one task, in order (`:115-160`).
  The handler only queues; drops are counted and printed (`:332,:994-998`). s_defer overflow is counted.
- Busy flag: taken in request/provision/scan only. Released on kActReleaseBusy, including the refused
  case (`:698`). Forget does not take it. Every FSM finish returns kActReleaseBusy. After task-create failure or
  RadioFailed the owner never calls request (`NetExec.cpp:111-114`, mode Off/Unavailable). No stuck path found.
- Mutex: reportLink/readLink/readNetScan/take*/set* hold `s_state_mutex` for a struct copy only.
  No WiFi or NVS call happens under it, and there are no torn LinkReport reads. The event-task handler reads only the volatile tags and
  writes `s_evq_dropped`. The `s_mb_mux` critical sections copy only.
- UI: uses submit, readLink, readNetScan and textAlloc/textFree only. Typed passwords are wiped on view change,
  submit and close, including closing mid-join. Command texts are wiped and freed by the owner.
- No state found that needs a reflash to recover. F3 needs a power cycle.

## Not reached
- IDF behaviour of `esp_wifi_disconnect` while connecting (prebuilt lib; overview.rst not read).
  F3, F6 and F7 depend on it.
- STA_LOST_IP (not forwarded): effect on Sta not analysed.
- sim/lvgl fake_bus and scenarios; whether any scenario covers F2.
- No pipeline loop was run. All bench and timing behaviour is hardware-deferred.

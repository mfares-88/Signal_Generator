# Plan 20 rev 3 refute — lens: concurrency, state-machine correctness, memory/task budgets (S3)

Target: `_1.Plans/20.Link-Protocol-WiFiSettings_plan.md` at 1ea5f7c (section 20 wins). Read-only.
Code read: `lib/wifi_link/wifi_link.cpp`, `src/app_bus.cpp`, `src/main.cpp`,
`lib/ckp_gen/TableCkpGenerator.{h,cpp}` (apply path), `core/sig_compile/Events.h`, `core/sig_model/Profile.h`,
`partitions_signalgen.csv`, `platformio.ini`, `_1.Plans/.cycle20-reports/acceptance.sh` (N.2, W.9, W.10, W.13,
FW.1, bench_n). Framework: arduino-esp32 3.3.13 at `~/.platformio/packages/framework-arduinoespressif32/libraries/WiFi/src`
(`STA.cpp`, `WiFiScan.cpp`, `WiFiSTA.cpp`), prebuilt `framework-arduinoespressif32-libs/esp32s3/sdkconfig`.
The investigation was stopped early at the coordinator's request. Items marked "plausible" were not fully checked.
Result: 0 critical, 8 major, 8 minor.

## Findings

### R3-1 — major — §20.3.2 rules 1-3 and the action set; D-W15; D-W16; A-FW4
scenario: the boot join fails with `NO_AP_FOUND` (201), and the machine goes to `Fallback` (`kActApOn` only). In
arduino-esp32 3.3.13 auto-reconnect is on by default (`STA.cpp:239` `_autoReconnect(true)`). 201, 200, 15 and the
other timeout codes are reconnectable (`STA.cpp:66-92`). Every `STA_DISCONNECTED` with such a code calls
`disconnect(); connect()` again at once (`STA.cpp:159-169`). No rule or action stops this when the machine enters
`Fallback`: rules 1-3 return only `kActApOn`, and `kActAbortJoin` is emitted only by forget (rule 7). So in
`Fallback` the station keeps trying to connect without pause, not "every 30 s". The results:
(a) The radio keeps scanning off the SoftAP channel. This is the disruption to the phone that D-W15 rejected
periodic switching for, and A-FW4 assumes a scan only every 30 s.
(b) The 300 s back-off after `AuthFailed` does not happen for reason 15 (4WAY_HANDSHAKE_TIMEOUT), which is
reconnectable: the board keeps retrying the wrong password.
(c) While `ApLinkClient.on`, rule 3 says "no scan, no join", but the framework still joins the router when it
returns. The SoftAP then moves to the router's channel (plausible, ESP-IDF AP+STA behaviour), and the phone is
dropped. This breaks D-W16.
(d) A `GotIp` arrives in `Fallback` without `kActJoinSaved`. No rule handles it.
(e) `StaLost` events arrive every few seconds in `Fallback`. No rule handles them.
Rule 2 needs the framework reconnect ("wait for the framework's reconnect"), so a driver cannot simply turn it off
for good.
evidence: framework source lines cited; plan action list §20.3.2. Verified.

### R3-2 — major — §20.3.2 rules 4 and 6; rows B-N.4, N.2 `join_ok`
scenario: the board is in `Sta` on network A, and the user joins network B from the LCD with the right password
(or a LAN phone sends `provision`, U-N.3). `kActJoinPending` → `WiFi.begin(B)` → `STAClass::connect` sees
`connected()` and calls `disconnect(true, 1000)` (`STA.cpp:378-383`). That call waits in `delay(5)` while the event
task posts `STA_DISCONNECTED` with reason 8, ASSOC_LEAVE (`STA.cpp:537-552`). The driver turns this into
`StaLost{Other}` after `kActJoinPending`. Rule 4 then completes the request at once with `JoinFailed` and starts
the "as at boot" join of A. The real association to B may still succeed a moment later. Its `GotIp` then reaches a
machine that is joining A, so either the credentials are not committed for a join that worked, or they are
committed for the wrong join. The same applies to `provision` from `Sta` (rule 6 → `Fallback`, SoftAP on).
gate: B-N.4 joins from `Sta` with a **wrong** password, so it passes whether or not this bug is present. No bench row joins a correct
second network from `Sta`. `join_ok` is a host case whose event order the test author chooses.
evidence: framework source verified; the driver's ordering (flags cleared before `WiFi.begin`,
`wifi_link.cpp:259-266`) means the event is set after the clear. Verified for the framework path; the FSM outcome
follows from rule 4 as written.

### R3-3 — major — §20.3.2 rule 5; `NetEv` list; row W.10
scenario: rule 5 has `netBusyTryAcquire()` called by the protocol-1 `scan` handler, and one release site,
`kActReleaseBusy`. The machine emits that action, but no `NetEv` exists for a protocol-1 scan: the list is Boot,
RadioFailed, GotIp, StaLost, ScanSavedDone, ScanAllDone, ApLinkClient, Request, Provision, ForgetFrame, Tick. The
machine therefore never learns about this scan and never releases the flag it took. After one app `scan` frame,
every LCD `Net*` call gets `request()` false (`Busy`). `provision` and `scan` answer `busy` until reboot. The only
way out is a driver-side second release, which rule 5 forbids. W.10 counts exchange sites and references, not
releases, so it passes either way.
evidence: plan text §20.3.2 (event list, rule 5); acceptance.sh W.10 (lines 457-465). Verified as a contract gap.

### R3-4 — major (plausible) — §20.3.2 rule 2 (`kStaLostGraceMs`), rules 1 and 3; N.2 `router_off`
scenario: the router goes off (B-N.8). The beacon is lost (200), and the framework then loops on reconnect and 201
failures, posting a `STA_DISCONNECTED` every few seconds (R3-1). The rules do not say whether a `StaLost` in
`Disconnected` (or in `Connecting`, `Fallback`) restarts the 20 s grace or the 15 s deadline. If an implementation
restarts the grace on each `StaLost`, as the `Sta → Disconnected` transition does, the grace never ends. The board
stays in `Disconnected` with the SoftAP off for the whole outage, and the phone fallback is never offered. N.2
`router_off` can pass with a single injected `StaLost`.
evidence: framework reconnect loop verified (STA.cpp:146-169). Machine behaviour depends on G1. Plausible.

### R3-5 — major — §20.3.2 rules 3 and 11; `LinkMode` comment (§20.3.1); N.2
scenario: a phone joined to the SoftAP (`Ap` or `Fallback`) sends `provision` over TCP 3333, which is the Android
interim path. Its socket is a link client through the SoftAP (`ApLinkClient.on = 1`). `GotIp` → `Sta`, and the
linger expires while `on`, so rule 11 forbids `kActApOff`. No rule says the SoftAP goes off when the client later
leaves. The board stays in `Sta` with `ap_on = 1`, but the mode is defined as "Sta: ... SoftAP off". That is the
permanent second way in that D-W15 rejected. The board reaps the phone's socket only when a write fails
(`wifi_link.cpp:437-439`, telemetry every 125 ms), which can take as long as the lwIP retransmission limit after
the app unbinds (`ConnectionViewModel.kt:192-194`). No N.2 key covers "linger expired while on, then off"
(`router_on` has no client), so a machine that never turns the SoftAP off passes `illegal_actions=0`.
evidence: plan rules; Android flow read. Verified as a spec and gate gap; the bench path to it is plausible.

### R3-6 — major — §20.3.2 rule 3 (`Request{Retry}`), §20.3.3 `NetRetry` row, §20.3.7 RETRY NOW; N.2
scenario: in `Fallback`, rule 3 says both "While `ApLinkClient.on`: no scan, no join" and "`Request{Retry}`: the
search starts now". The page shows RETRY NOW next to "waiting: a phone is connected". The plan does not say which
of these wins, or when a retry in `Fallback` completes (at `ScanSavedDone` with `found=0`, at `GotIp`, or at the
join deadline). A machine that never emits `kActReleaseBusy` for a postponed retry passes every N.2 key, because N.2
has no retry-now case. The owner then times out after 10 s or 60 s, but the driver's busy flag stays taken. Every
later LCD action is refused as `Busy` until something releases it, and only forget is exempt.
evidence: plan text; acceptance.sh N.2 key list (line 350). Verified as a spec and gate gap.

### R3-7 — major (plausible) — §20.3.2 `NetEvent` (no join identity); driver event transport unspecified
scenario: `GotIp` and `StaLost` carry no join generation and no SSID. Today's driver keeps two boolean flags
(`wifi_link.cpp:65-66, 204-215`), which collapse order and count: the loop handles `GotIp` before `StaLost`
(`:483-497`). Either way, a stale event can be delivered after a new join has started. Example: the board is in
`Disconnected`, the framework reconnects to A, `GOT_IP(A)` is queued, and the user's JOIN B is taken from the
mailbox. That stale `GotIp` reaches the machine after `kActJoinPending` and produces `kActCommitCreds` for B,
whose password was never checked. The working credentials for A are lost. The reverse case is a stale `StaLost`
after `GotIp`: `Sta` → `Disconnected` → 20 s → `Fallback` while the station is connected. The longer stall
described in K12 (the link task waiting in `callFromLink`) makes two events per loop iteration more likely.
`illegal_actions` counts only "CommitCreds before GotIp", so a stale `GotIp` satisfies it.
evidence: driver code read. The race window depends on W1. Plausible.

### R3-8 — major — §20.6 B-N.6, B-FW.11; §20.3.5 `mem:` line; acceptance.sh `bench_n` (lines 165-181)
scenario: `min_int` and `stack_free` are read only from `mem:` lines, and those are printed only at a mode change
and at a client connect or disconnect. In B-FW.11, two clients connect at the start and stay for 10 minutes. If
the capture ends before they disconnect, no line is printed after the 10-minute window, so the reported figures
are the ones from connect time. A heap that falls below 40,000 during the window still passes. The plan also does
not define `min_int`. If it is the boot-wide watermark (`heap_caps_get_minimum_free_size`), `min_int_sta`,
`_fallback` and `_ap` are not per-mode figures: the low from one mode is filed under whatever mode prints next.
That makes the stop rule "`min_int` below 60,000 in mode Sta" and cut C-W3 ("in Fallback") unreliable. If it is
the current free value, transient lows between lines are missed.
evidence: plan §20.3.5 and the `bench_n` awk read. Verified.

### R3-9 — minor (plausible) — D-L22; §20.6 B-FW.12
scenario: D-L22 refuses store **writes** while the output runs, but allows `profile.get` and the apply of a
stored key, which read the record from LittleFS. An `esp_flash_read` on the main flash disables the cache, as a
write does. The prebuilt S3 sdkconfig has `# CONFIG_GPTIMER_ISR_CACHE_SAFE is not set`, so the GPTimer ISR is
deferred for the length of each read. This is the same mechanism as the 140 µs tooth delay at an NVS commit
(master plan line 439). B-FW.12 captures steady state and never captures during a `get`. The ISR's table is safe:
`applyR` copies it to internal DRAM with the timer stopped (`TableCkpGenerator.cpp:429-446`).
evidence: sdkconfig flag verified. That reads disable the cache is from ESP-IDF knowledge, not read in vendored
source. Plausible.

### R3-10 — minor — §20.3.2 rule 8, constants `kScanSavedMs` / `kScanAllMs`; protocol-1 `scan`
scenario: `esp_wifi_scan_start` fails while the station is connecting (`Connecting`, the background join, the
framework reconnect of R3-1). `scanNetworks` then returns `WIFI_SCAN_FAILED`, and no `ScanAllDone` or
`ScanSavedDone` follows (`WiFiScan.cpp:67-69, 90-104`). The plan defines the two scan constants but not what
happens when they expire: there is no completion code for that case and no N.2 key. A protocol-1 `scan` frame
that arrives while the machine's asynchronous scan runs gets `WIFI_SCAN_RUNNING` (-1). `handleScan` then emits an
empty list and calls `scanDelete()` (`wifi_link.cpp:287-308`).
evidence: framework source verified; plan text.

### R3-11 — minor — §20.6 B-N.4 vs §20.3.2 rule 4
scenario: B-N.4 expects "serial: one join, then `mode=Sta` again". Rule 4 makes a failed LCD join from `Sta` start
a second join, the "as at boot" return to the saved network. The `join:` line is printed at the start of every
join (§20.3.5). As written, a correct implementation prints two `join:` lines and fails the row, while an
implementation that never returns to the network cannot print "one join, then Sta" within 40 s, so this
expectation cannot tell the two apart.
evidence: plan text.

### R3-12 — minor — §20.3.2 rule 4 ("as at boot") vs rule 1 and the `Connecting` comment (§20.3.1)
scenario: a failed LCD join in `Fallback` goes "as at boot" to rule 1's join, and rule 1's join runs with the
SoftAP **off**. The `LinkMode` comment says the SoftAP is "on (join from Ap/Fallback)". Read literally, a phone on
the SoftAP is cut for 15 s or more after every failed LCD join in `Fallback`.
evidence: plan text.

### R3-13 — minor (plausible) — §20.7 budgets; D-L19
scenario: the manager task stack stays 8,192 bytes (`main.cpp:226-227`), but the owner now runs the record-store
calls through LittleFS, codec decode, compile, `eventsToTable` and `execPlayTable` for every profile call. `Profile`
alone is up to 1,280 B (`Profile.h:35`). §20.7 budgets only the `wifi_link` stack, and no row prints the manager
task's stack watermark. An overflow shows only as a crash, if it happens during the bench rows.
evidence: code read; the stack use itself was not measured.

### R3-14 — minor (plausible) — D-W16; §20.3.2 rule 3
scenario: the retry is postponed only for a link client (TCP or WS) on the SoftAP. A phone that is associated but
not yet connected to the app, or that is between reconnects, does not count. `LinkReport.ap_clients` exists but
is not used. A retry join that succeeds moves the SoftAP to the router's channel and drops that phone.
evidence: the channel-follow behaviour is ESP-IDF AP+STA knowledge, not read in source. Plausible.

### R3-15 — minor — §20.6 B-N.5 (`retry_lines` ≥ 2 with `found=0`)
scenario: when the scan never started (R3-10, R3-1), the `retry:` line still prints `found=0`. B-N.5 therefore
passes when no search ran at all.
evidence: plan line format §20.3.5; bench_n counts the lines only.

### R3-16 — minor — D-L19, D-L20, K12
scenario: one task serves both listeners. While it waits in `callFromLink`, for example while a store open or a
compaction runs on the owner, the other listener is not read. A protocol-1 `stop` from the phone is delayed by
the whole profile command. D-L22 limits long writes to the stopped state, but `compile` with 16,384 events and
`list` paging run while the output runs, and no bound on them is measured.
evidence: plan text; single-task design. The delay was not measured.

## Checked, no finding
- Deadlock between `callFromLink` and `call` and the state mutex: none. The owner completes every item
  (`main.cpp:100-104`, `app_bus.cpp:103-105`). With its own semaphore, the wrong waiter cannot be woken. Neither
  the owner nor the profile path waits on the link task. `reportLink` holds the state mutex for one copy only.
- Priority inversion: the only shared lock is the priority-inheriting state mutex (`app_bus.cpp:86`). The link
  task (prio 1, core 0) waits on a binary semaphore, not on a mutex the owner needs.
- Table player double buffer: safe against the ISR, because `applyR` stops the timer and copies into
  `_playback_buffer` (`TableCkpGenerator.cpp:429-446`). The core check (`WRONG_CORE`) holds because the owner is
  pinned to core 1 like `begin()`.
- ISR byte identity: nothing in the plan edits `onAlarm`. Not checked on an ELF; no build was run.

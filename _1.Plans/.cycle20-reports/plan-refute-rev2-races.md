# Plan 20 rev 2 refute — lens: ownership, races and task context

Target: `_1.Plans/20.Link-Protocol-WiFiSettings_plan.md` rev 2 at `c20-base` (243adc8). Read-only review.
Code read: `src/app_bus.cpp`, `src/app_bus_owner.h`, `src/main.cpp`, `src/exec_ports_esp.cpp`,
`core/app_core/Executor.{h,cpp}`, `lib/wifi_link/wifi_link.cpp`, `test/exec16_ports.h`,
`test/test_app_executor.cpp`, the Arduino-ESP32 `cpp_flags`, `tools/run_pipeline.sh:395`.
Result: 0 critical, 2 major (both plausible: they depend on choices the plan leaves open), 5 minor.

## Rev 1 findings — closure

| Rev 1 | Status | Evidence |
|---|---|---|
| F1 | closed | §6.1 rules 2-3, D-W9, I16: no `call` in Track W; `isCallType` gains the five profile types only; `app_bus::call` (app_bus.cpp:230-242) untouched; wake-ups are payload-free and `submit` accepts them (not call types) |
| F2 | closed | §6.2 `OwnerOps.take*/publish*` as last members; bus copies under the state mutex like every existing setter (app_bus.cpp:107-202); UI runs in the loop task after `setup()` (main.cpp:272), so no read before `begin()` |
| F3 | closed, residue m5 | §6.10 item 6; owner checks `Unavailable`/`Off` before calling `request`, so the unstarted mailbox is never touched |
| F4 | closed, residue m1 | owner-kept `busy`/`last_err`/`req_seq`; merge clears only on `done_seq == req_seq`. Owner-side race checked: the take happens on the owner task after `req_seq` is set, so a completion that lands before `request()` returns is still matched |
| F5 | closed (plan level) | §6.2 locking rules 1-4; reporter copies under the state mutex (priority-inheriting FreeRTOS mutex), no wait while holding; platform side rests on W.10 + G-R as §19 states |
| F6 | partly closed | `netBusy()` until the completion report and protocol-1 `busy` answers are specified, but see M1 (end of a provision join undefined) and M2 (timeout not derived from the real request duration) |
| F7 | closed | worst-case AP frame with a 63-char all-`"` password: about 235 B escaped; worst non-AP frame (32 control bytes as `\u00XX`): about 277 B; both < 384 |
| F8 | closed | one coverage file per simulator process (§6.7, §6.9 step 11) |
| F9 | closed | W2 exit includes rebase on `c20-W1` + loop D (§7.2) |

Positional initialisers (A-L1): verified safe. `ExecPorts`/`OwnerOps` are built positionally only in
`src/main.cpp:76-88` and `src/exec_ports_esp.cpp:161-163`; the tests use `ExecPorts p{}` plus member
assignment (`test/exec16_ports.h:151`, `test/test_app_executor.cpp:81`). Appended members are
value-initialised to null. The firmware compiles with `-Wno-missing-field-initializers` (Arduino-ESP32
`flags/cpp_flags`), so the SIZE row's `warnings=0` (base `.pipeline-g9pf` size.txt) does not move. Loop C
uses `-Wall -Wextra` without `-Werror` and no test aggregate-initialises these structs.
`execInit` memsets `Exec` (Executor.cpp:633), so an appended `NetState` starts as `Off`/`None`/seq 0.
`CmdPayload` stays at most 12 B on the device (`NetArgs` = 8 B with 4-byte pointers).
File ownership: no file has two owners (§5); W1 and W2 are disjoint; the manifest has one owner.

## Findings

### M1 — major (plausible) — §6.10 item 4; §6.2 locking rules; U-W.13
where: plan §6.10 item 4 ("`netBusy()` is true ... also while a join started by a protocol-1 `provision`
frame is running"); code `lib/wifi_link/wifi_link.cpp:311-329, 259-268, 487-496`.
scenario: a phone sends `provision` with a wrong password. Today `handleProvision` saves the credentials and
calls `beginStaJoin`, which does not block and has **no timeout**. Only `GOT_IP` (never comes) or
`STA_DISCONNECTED` (mode becomes `DISCONNECTED` while the framework keeps reconnecting) follow. The plan does
not say when a provision-started join "is running" ends. If W1 clears `netBusy()` at `GOT_IP`, it stays set
until reboot. Then:
- every LCD `Net*`, including FORGET, gets `request()` false, so `last_err = Busy`;
- the protocol-1 `forgetWifi` and `provision` frames answer `busy`, where today `forgetWifi` always clears
  the credentials and reboots.

Neither recovery path works until a power cycle. That is a regression against D-W8 ("`provision` and
`forgetWifi` keep today's behaviour byte for byte").
evidence: read `wifi_link.cpp`: the provision join has no timer, and the main loop handles only the two event
flags. The plan text names no end condition. Plausible: it depends on W1's choice.

### M2 — major (plausible) — §6.2 constant `kNetBusyTimeoutMs = 30000`, owner-rule row "`execTick`, busy for more than ..."; D-W8
where: plan §6.2 (timeout row), D-W8, D-W13.
scenario: the 30 s owner timeout starts when `request()` returns true, not when the WiFi task picks the
request up. It is also not derived from the longest request. Two cases reach it:
- (a) The board is in station mode on network A, and the user joins network B with a wrong password. That
  takes 15 s (D-W8), then "the previous mode is restored", which is a second STA join to A with the same
  `kStaJoinMs` = 15 s (wifi_link.cpp:50, 456-465), plus mDNS. The completion report comes after about 30 s
  or more.
- (b) The user taps JOIN while the boot-time STA attempt is running, or while a protocol-1 `scan`
  (`WiFi.scanNetworks()`, blocking, wifi_link.cpp:287) is running. Both block the only task that drains the
  mailbox. Up to 15 s of queue wait is added to a 15 s join.

In both cases the owner sets `busy = 0`, `last_err = Timeout` and `req_seq + 1`. The real completion
(`JoinFailed`, or a successful join whose credentials are now committed) is then discarded as stale. The
page shows "No answer from WiFi" for an action that finished, possibly successfully. Meanwhile `netBusy()`
is still true, so the next tap gets `Busy`.
evidence: arithmetic from `kStaJoinMs` and the restore rule in D-W8; the timer start is in the owner-rules
"send" row. Plausible: it depends on whether W1's restore re-runs a timed STA join before it reports.

### m1 — minor — §6.10 item 5 vs the `LinkReport.done_seq` comment in §6.2
scenario: the pending slot is newest-wins. The struct comment defines `done_seq` as "seq of the last request
that has finished", which is sticky, but §6.10 item 5 says only "at the end of every request with
`done_seq` = the request's seq". Suppose W1 builds every mode or IP report with `done_seq = 0` and sets it
only in the completion call. A later report that is copied before the owner takes the slot (completion,
then the mode report of the SoftAP restart or of `onStaGotIp`, within one 100 ms tick) overwrites the
completion. `busy` then lasts until the 30 s timeout, and the page shows `Timeout` instead of the result.
No row checks the reporter side (W.10 is a grep; §19 says `lib/wifi_link` has no host test).
evidence: app_bus slot semantics as specified (§6.2 "newest report wins"); merge rule in the §6.2 table.

### m2 — minor — §6.2 owner rules: order of "report taken" and the `execTick` timeout row
scenario: the plan says the owner takes reports "at every `execTick`" and also times out in `execTick`, but
it does not fix the order. Suppose the timeout check runs first. A completion that reached the slot just
before 30 s, while the owner was in a long command (ISRCOST busy loop 200 ms, DSL compile, NVS save), is
then discarded as late, although it had arrived.
evidence: plan §6.2 table; `managerTask` runs `execTick` only after `execCommand` returns (main.cpp:100-105).

### m3 — minor — §6.10 item 5, §6.2 report path, WiFi page "Join" view
scenario: a scan request ends with two independent reports, `reportNetScan` and the completion
`reportLink`, in two slots with two wake-ups. The plan fixes neither the order in which the WiFi task sends
them nor the order in which the owner takes them. The page also reads `readLink` and `readNetScan` under two
separate locks. If the completion is published first, the page sees `busy = 0` with the previous `NetScan`
generation. Depending on W2's stale-scan logic (`wifi_stale_scan_ignored`), it shows the old list as the
result or drops the new one when it arrives.
evidence: plan §6.2 and §6.10; there is no seq in `NetScan` that ties a scan to its request.

### m4 — minor (plausible) — §6.2 locking rule 1; §6.10 item 4
scenario: `netBusy()` is set by two tasks on two cores: the owner's `request()` (manager task, core 1) and
the protocol-1 `provision` handler (wifi_link task, core 0). Rule 1 allows "an atomic flag" but requires no
single test-and-set shared by both paths. If one side does load-then-store, a `provision` frame and an LCD
JOIN arriving together both proceed: two joins interleave in the WiFi task, and the owner's request can
complete with the provision's network state.
evidence: plan text; the two call sites are on different tasks (main.cpp:94-107, wifi_link.cpp:445-509).

### m5 — minor — §6.10 item 6; D-W12; U-W.13
scenario:
- (a) `Unavailable` is reported only from the PSRAM-skip branch (main.cpp:254-260).
  `xTaskCreatePinnedToCore` in `wifiLinkInit` is not checked (wifi_link.cpp:525-532). If it fails, no
  report ever arrives: the mode stays `Off`, the page shows "Starting…" forever, and every `Net*` is
  answered `Busy`, not `Unsupported`.
- (b) U-W.13 ("while a JOIN from the LCD is running, a `provision` frame from the phone is answered `busy`")
  is plausibly unreachable on the bench. A join switches the radio with `WiFi.mode(WIFI_STA)`
  (wifi_link.cpp:265), which drops the SoftAP client, and in station mode the phone loses its path while the
  radio re-associates. A hardware row that cannot be executed cannot detect a failure of the `busy` path.
  The reachable overlap is the opposite order (provision join running, then an LCD request), and no row
  covers it.
evidence: code lines cited; (b) is plausible, because the plan does not say whether the LCD join uses
`WIFI_AP_STA`.

## Clean (checked, no finding)
- The state mutex is never held across a blocking call or a call into WiFi: the specified `reportLink` path
  is lock, copy, unlock, then a 0-wait `xQueueSend`, the same as `submit` (app_bus.cpp:217-225). Rule 3
  forbids the WiFi side from holding its own lock (for example the mailbox `portENTER_CRITICAL`) across it.
- Priorities: manager prio 3 on core 1, loop/UI prio 1 on core 1, wifi_link prio 1 on core 0. The only shared
  lock is a FreeRTOS mutex with priority inheritance. No inversion beyond one struct copy.
- Torn `LinkState`: the owner keeps its copy in `Exec` (owner task only). Publish and read are whole-struct
  copies under the state mutex. The bus sets `generation` inside the same critical region.
- Duplicate wake-ups are harmless: the take clears the pending flag, so a second take returns false. A lost
  wake-up costs at most one tick.
- seq wrap: refused requests do not advance `req_seq`, and a late completion of S arrives before any new
  acceptance (`netBusy()` clears only after it is sent). Matching a stale `done_seq` needs 255 sends with no
  completion, which cannot happen because `request()` returns false while busy.
- The skip branch calls `reportLink` after `app_bus_owner::begin` (main.cpp:216 before 254), so the mutex
  exists.

# G-R2 diff refute — lens protocol-parity (c20-L..c20-FW, lib/link_fw lib/wifi_link src)
Result: 0 critical, 1 major, 6 minor. Read-only review; nothing built or run (no tests executed).

## Findings

F1 MAJOR — a WebSocket reply larger than 2,560 B is dropped without any error
where: lib/wifi_link/link_sessions.cpp:51 (kAsmCap = kMaxLine+512), :292-297 (s_asm_over), :270-280 (flushWs sends nothing when over); lib/wifi_link/wifi_link.cpp:690-705 (emitScanRes writes one row for every scan result, no row limit)
scenario: a WS client sends protocol-1 `scan` (listed in caps.verbs, kVerbs link_sessions.cpp:56-58) in a busy RF area. Each row is about 40 B plus the SSID, so about 35-48 networks go past 2,560 B. The board then sends nothing: no scanRes and no ack, and the client waits forever. TCP gets the whole frame, and sim/device has no cap (main.cpp emitFrame). So the board behaves differently from the sim, and no loop-B row tests scan on WS (the sim does not serve scan).
evidence: code read. The network count needed to cross the limit is my arithmetic, not a capture. Studio does not send scan (grep studio/src), so today only protocol-1 clients on WS are affected.

F2 minor — with the store off, profile.compile is still listed but fails for a valid profile
where: link_sessions.cpp:154-158 (events_max = 0 and b.ev = nullptr when the store is off); core/link_proto/Session.cpp verbOn (Compile is always on); core/sig_compile/Compile.cpp:153 (out==nullptr||cap==0 -> BadArgument)
scenario: the board boots with `[store] off` (not enough room or a failed probe). A scratch compile `{"t":"profile.compile","id":1,"rec":...}` gets `code:COMPILE status:BadArgument` for a valid profile. UNSUPPORTED would be the expected answer. The sim cannot reach this state because it needs events_max > 0.
evidence: code read.

F3 minor — caps always say "table" with player_slots_360 = 360, even when no player is bound
where: link_sessions.cpp:164-165; lib/link_fw/player_table.cpp playerTableBind (slots_per_360 = 0 when !engine_ok)
scenario: the generator does not start (genOk false). caps still say player "table" and player_slots_360 360, and profile.compile still applies the PLAYER_LIMIT raster check (Session.cpp:786). AppProfile status/apply would report player "events". caps and the replies disagree.
evidence: code read. This only happens on a degraded boot.

F4 minor — an over-long TCP line gets BAD_FRAME before caps, which contradicts ruling R-L2
where: core/link_proto/Session.cpp onOverflow (no proto check), used by link_sessions.cpp:323-325
scenario: a protocol-1 TCP client (the Android app) sends a line longer than 2,048 B. It now gets `{"t":"ack","ok":false,...,"code":"BAD_FRAME"}`. Before cycle 20 the line was dropped silently. Plan §21.10 G1-b says "BAD_FRAME ... only after caps". The reference (reference_protocol.py:406-407) and the sim do the same as the board, so this is a plan-versus-contract disagreement that the board inherits.
evidence: code read in the reference, the sim and the board.

F5 minor — the FW3 engine-error mapping is not in the contract and has no test
where: lib/link_fw/player_table.cpp profErrOfEngine (BadRpm -> BAD_ARGS; NoTable/BadSlotCount/BufferOverflow -> PLAYER_LIMIT; NotInitialized/TimerFail/GpioFail/WrongCore -> UNSUPPORTED)
scenario: apply or phase.set while the engine refuses x->cfg_rpm (Executor.cpp:643). The client gets BAD_ARGS for a request that carries no RPM argument. A timer failure gives UNSUPPORTED, although caps advertised profile_play. The sim player always returns None (device.cpp:249), so no host test produces these codes from these causes.
evidence: code read. Whether BadRpm can happen on a table apply is plausible, not verified.

F6 minor — replacing the WS client works differently on the board and in the sim
where: link_sessions.cpp:461-470, 409-416 compared with sim/device/main.cpp accept1
scenario: the sim replaces the WS client as soon as a connection is accepted. The board keeps the old client until the new upgrade gets 101. A refused upgrade (403/404/400) leaves the old client connected on the board but drops it in the sim. The board also closes an upgrade after 3 s; the sim has no limit. A loop-B test of the replacement rule therefore does not cover the board.
evidence: code read.

F7 minor (plausible) — unsolicited protocol-1 frames go to both clients
where: link_sessions.cpp:477-484 (s_cur < 0 -> every slot); wifi_link.cpp emitScanRes, called from the FSM step outside pumpSlot
scenario: a scan requested on TCP finishes after a later poll, so the scanRes also goes to the WS client, which never asked. Before cycle 20 there was only one client.
evidence: emit routing read. I did not trace the exact call site of kActEmitScanRes.

## Checked, no defect found
- caps: proto_min/max 1/2, list_page 32, compile_page 256, events_max 16,384 (= limits.events_max_board), store_write_running false (D-L22), verbs = the protocol-1 list (comp left out, as designed) plus the protocol-2 verbs from verbOn.
- q_units = floor(65536/slots), or 1 for the events player (AppProfile.cpp:74). slots = cycle_deg when the table player is on (182/91).
- Busy for put and delete while the output runs (AppProfile.cpp:144,168).
- hello 2 sends caps, then link and tel to the requesting client only (s_cur). hello 1 sends link, tel and the catalog, the same as the sim. The greeting link frame is sent on the TCP accept and after the WS 101, the same as the sim.
- tel at 125 ms to every connected client, the same as the sim.
- Unknown verb, max_members and onLine are shared core code (same as the sim).
- The UTF-8 scrub on WS output is correct per RFC 3629 and keeps the length. TCP output is not scrubbed and neither is the sim's.
- An over-long WS input message closes with 1009, the same as the sim and the reference.
- A new connection resets the session (proto 0), the same as the sim.

## Not checked (turn limit)
- The size of every legacy frame other than scanRes (the link frame fits in 384 B by arithmetic).
- Hardware behaviour of every kind: hardware-deferred.

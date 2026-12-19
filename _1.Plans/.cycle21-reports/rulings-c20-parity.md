# Rulings on cycle 20 parity findings F4, F5, F6 and the store-size rule

Author: architect (cycle 21). Scope: four contract rulings only. No code edits, builds or git writes.
Status: done. No escalation needed.

Inputs read (line ranges only):
- `_1.Plans/.cycle20-reports/diff-refute-FW-parity.md` 18-35
- `_1.Plans/20.Link-Protocol-WiFiSettings_plan.md` 102, 112-124 (D-L18), 428-446 (§7 item 7, capacity), 505-528 (§6.5 line 528), 1305-1316 (D-L19..D-L24), 2067 (G1-b, R-L2)
- `_1.Plans/.cycle20-reports/GR2fix-progress.md` 5-20
- `contracts/protocol/README.md` 16-27, 70-76; `contracts/protocol.json` 9-17, 33-55
- `contracts/protocol/reference_protocol.py` 398-428; `contracts/fixtures/protocol/limits.ndjson` rows 3, 5 (grep)
- `core/link_proto/Session.cpp` 900-911; `core/rec_store/PackStore.cpp` 291, 315-330, 600-623; `core/rec_store/PackStore.h:30`
- `core/app_core/Engine.h` 12-26; `core/app_core/Executor.cpp` 28-44, 636-650 (+ grep for `cfg_rpm =`)
- `lib/link_fw/player_table.cpp` 61-75; `lib/link_fw/store_fw.h` 1-81 (grep ranges); `lib/link_fw/store_fw.cpp` 100-134 (grep)
- `lib/wifi_link/link_sessions.cpp` 246-256, 398-446, 458-490 (grep); `sim/device/main.cpp` 314-326 (grep)

Ownership (orchestrate-cycle map): `contracts/` is designed by architect and landed by `firmware-core`;
`core/`, `test/`, `sim/device/` = `firmware-core`; `lib/`, `src/` = `platform-esp`; `studio/` = `studio-web`.

---

## Ruling P-1 (F4): over-long TCP line before `caps`

**Finding.** `core/link_proto/Session.cpp:900-903` (`onOverflow`) and `:908` (`onLine`, `n > kMaxLine`)
answer `BAD_FRAME` whatever the protocol state. Ruling R-L2 (plan 20 §21.10 G1-b, line 2067): "Before
`caps` the connection is a protocol-1 connection ... `UNKNOWN_VERB`, `BAD_FRAME` and `BAD_ARGS` are sent only
after `caps`." The contract is internally inconsistent: `contracts/protocol/README.md:19-21` restates R-L2
("Before the opt-in ... malformed lines are ignored"), but `:24` says "TCP: `BAD_FRAME` and the line is
dropped" with no state condition. The reference (`reference_protocol.py:406-407`), the fixture
`limits.ndjson` row `line_over_before_hello_tcp`, and `test/test_link_session.cpp:742-749` ("an over-long
frame is BAD_FRAME on any session, before or after hello") all codify the README:24 reading. The sim links
`core/link_proto/Session.cpp` (`sim/device/CMakeLists.txt:19`), so it follows the core.

**Options.**
- A. R-L2 wins: before `caps`, an over-long TCP line is dropped in silence (resync at the next `\n`); after
  `caps`, dropped and answered `BAD_FRAME` without `id`. WebSocket closes 1009 in both states.
- B. README:24 wins: amend R-L2 to make over-long lines an exception that is always answered.
- C. Before `caps`, close the TCP connection on an over-long line. This is also rejected: it changes protocol-1
  behaviour more than a reply would, because it drops the Android app's link.

**Chosen: A.** R-L2 exists to keep a protocol-1 TCP client (the Android app) seeing exactly the pre-cycle-20
byte stream. An unsolicited `ack` frame before `caps` is new output to a client that never opted in. We have
not checked how the app parses an unexpected `ack` (see assumption A-1), and nothing gains from the reply,
because a protocol-1 client cannot act on `BAD_FRAME`. B is rejected because it widens what a protocol-1
device emits, which is the opposite of what R-L2 is for. The WebSocket close 1009 stays in both states
because it is a transport-level limit (RFC 6455) and not a frame. The 3334 listener is new in cycle 20, so
no protocol-1 WebSocket behaviour exists to keep.

**Contract text.** `contracts/protocol/README.md`, the `max_line` bullet (line 24). Replace it with:
> - `max_line` = 2,048 bytes without the `\n`. TCP: the line is dropped and the device resumes at the next
>   `\n`; **after** `caps` it is also answered with `BAD_FRAME` without `id`; **before** `caps` nothing is sent
>   (R-L2). WebSocket: close 1009 in either state.

Plan 20 needs no change: §21.10 G1-b already states the rule.

**Files and owners.**
| File | Change | Owner |
|---|---|---|
| `contracts/protocol/README.md` | bullet above | firmware-core (lands contract) |
| `contracts/protocol/reference_protocol.py:406-407` | `return [{"$close": 1009}] if self.t == "ws" else ([err("BAD_FRAME")] if self.v2 else [])` | firmware-core |
| `contracts/fixtures/protocol/limits.ndjson` row `line_over_before_hello_tcp` | step 1 `expect: []`; add step 2 `send {"t":"hello","proto":2,"id":5}` expecting `caps` id 5 (then `link`, `tel`) | firmware-core |
| `core/link_proto/Session.cpp` `onOverflow` and `onLine` length check | `if (s->proto < 2) return;` (no frame) before `fail(...BadFrame...)`; the state test is the same one `onLine` uses (`v2 = s->proto >= 2`) | firmware-core |
| `test/test_link_session.cpp:742-749` | split into: before hello, over-long gives no output, then a legacy frame and a `hello` are answered normally; after hello, `BAD_FRAME` | firmware-core |
| `lib/wifi_link/link_sessions.cpp` | none: it calls `linkp::onOverflow` / `onLine` (`:323-328`) | - |

Editing the test at 742-749 is a contract change under this ruling. It does not loosen the test: the
new assertions are stricter, because they check that nothing is emitted and that the session resyncs.

**Tests that prove it.**
- Loop C: `./tools/run_pipeline.sh --loop C` with the native test `test_link_session` cases "over-long before
  hello: no output, next hello answered with caps" and "over-long after hello: BAD_FRAME". Expected: PASS.
- Loop B: `./tools/run_pipeline.sh --loop B` with the fixture row `line_over_before_hello_tcp`. A stray `ack`
  fails step 1 (`expect: []` fails on any frame that is not `tel`/`link`, `run_fixtures.mjs:104`), and step 2
  proves the session resynced. Row `line_over_tcp`
  (after hello) is unchanged and still expects `BAD_FRAME`. Expected: PARTIAL or PASS, as before. The row count
  does not change.
- `python3 contracts/protocol/check_protocol.py`: expected to pass with the edited row.
- Board: fixture row marked `"board": true` on `<ip>:3333` is **hardware-deferred**.

---

## Ruling P-2 (F5): engine-error mapping for `profile.apply` / `phase.set`

**Finding.** `lib/link_fw/player_table.cpp:61-75` `profErrOfEngine` maps `NoTable/BadSlotCount/BufferOverflow →
PlayerLimit`, `PeriodTooShort → PeriodTooShort`, `BadRpm → BadArgs`, and `NotInitialized/TimerFail/GpioFail/
WrongCore → Unsupported`. None of this is in the contract and no test covers it. `BadRpm → BAD_ARGS` gives an
argument error to a request (`profile.apply`, `phase.set`) that has no RPM argument, because the engine checks
`x->cfg_rpm` (`core/app_core/Executor.cpp:643`). `cfg_rpm` is clamped where it is set (`Executor.cpp:208`), so
`BadRpm` here is probably unreachable on a healthy board. That is not verified (A-3). The mapping lives in
`lib/`, so native tests cannot reach it. The sim player always returns `None` (`device.cpp:249`).

**Options.**
- A. Write the mapping into the contract with one change: `BadRpm → UNSUPPORTED`. Add an invariant that
  `BAD_ARGS` only ever names a fault in a request member. Move the pure mapping into `core/app_core`
  and test it exhaustively in native tests.
- B. Add a 20th error code (`PLAYER_FAULT`) for engine and hardware refusals.
- C. Keep the current mapping and only document it.
- D. Add a sim control `fail-play <EngErr>` (D-L15 style) so loop B produces each code over the wire.

**Chosen: A.** The closed list already has the right buckets: the table cannot hold this profile
(`PLAYER_LIMIT`), slots too short at this speed (`PERIOD_TOO_SHORT`), and the player cannot run on this
device now (`UNSUPPORTED`). B changes the closed 19-code list. That means touching the Studio, the fixture
catalog (`{"$catalog":true}`), README:40 and the version question, all for causes that do not occur on a
healthy board. C leaves the `BAD_ARGS` misuse in place. D is rejected for this cycle because README:72-75
already says codes the sim cannot produce over the wire are "covered by the unit tests of their
producers". This ruling makes that true for the engine mapping. Moving the function into core is allowed:
it uses only `app::EngErr` and `app::ProfErr`, which are both core enums
(`core/app_core/Engine.h:13`, `core/app_core/ProfileCmd.h:13`).

**Contract text.** `contracts/protocol/README.md`. Add a new bullet after the error-code bullet (line 40):
> - Player refusals of `profile.apply` and `phase.set` (the request was valid; the player would not start it):
>   `PLAYER_LIMIT`: the table player cannot hold this profile (no table, slot count, buffer);
>   `PERIOD_TOO_SHORT`: an edge slot is shorter than the player's minimum at the device's RPM;
>   `UNSUPPORTED`: the player cannot run on this device in its present state (not initialised, timer or GPIO
>   failure, wrong core, the device's RPM outside the player's range). After such an `UNSUPPORTED`, `caps` may still
>   advertise `profile_play`. The client shows the message and does not retry by itself.
>   `BAD_ARGS` only ever names a request member; it is never the result of device state.

Plan 20 needs no edit. Record this ruling as P-2 in the cycle 21 plan.

**Mapping (exact, exhaustive over `app::EngErr`):**
| EngErr | ProfErr | wire |
|---|---|---|
| Ok | None | ok:true |
| PeriodTooShort | PeriodTooShort | PERIOD_TOO_SHORT |
| NoTable, BadSlotCount, BufferOverflow | PlayerLimit | PLAYER_LIMIT |
| BadRpm, NotInitialized, TimerFail, GpioFail, WrongCore | Unsupported | UNSUPPORTED |

**Files and owners.**
| File | Change | Owner |
|---|---|---|
| `contracts/protocol/README.md` | bullet above | firmware-core |
| `core/app_core/` (header that sees both enums, for example a new `EngineProfErr.h` or `ProfileCmd.h` including `Engine.h`; firmware-core picks, no cycle) | `app::ProfErr profErrOfEngine(app::EngErr)` with an exhaustive `switch` and no `default` (so `-Wswitch` catches a new enumerator) | firmware-core |
| new `test/test_prof_err_engine.cpp` + `test/native_tests.manifest` | table test over all 10 `EngErr` values; also through `Session`'s `ProfErr → Code` (`Session.cpp:95`) to the wire string | firmware-core |
| `lib/link_fw/player_table.cpp:61-75` | delete the local function; call the core one | platform-esp |

Sequencing: firmware-core lands first, then platform-esp (gate: loop C green).

**Tests that prove it.**
- Loop C: `test_prof_err_engine` checks each of the 10 rows above, including `BadRpm → UNSUPPORTED`. Expected:
  PASS. Mutation check: mapping `BadRpm` back to `BadArgs` must fail the test.
- Loop D: `./tools/run_pipeline.sh --loop D` builds with `player_table.cpp` calling the core function. Expected:
  PASS, warnings 0.
- Getting `TimerFail`/`GpioFail` from the board is **hardware-deferred** and has no planned capture. It is
  covered by the unit test only.

---

## Ruling P-3 (F6): when the WebSocket client is replaced

**Finding.** The board replaces the WebSocket client only when a new upgrade gets 101
(`link_sessions.cpp:430-440`, `startConn(c, kSlotWs)`). An upgrade answered 400/403/404 is closed and the old
client stays connected (`:430-433`). An upgrade whose head has not arrived within 3,000 ms is closed
(`kUpgradeMs`, `:52`, `:407`). A newer unanswered upgrade replaces an older unanswered one (`:485`). The sim
replaces the slot at TCP accept (`sim/device/main.cpp:324`, "a new accept replaces the old client") and has
no deadline. The contract (plan 20 §6.5, line 528) says "One client per transport; a new accept replaces
the old one", which leaves open whether a WebSocket "accept" means the TCP accept or the accepted upgrade.

**Options.**
- A. The board rule becomes the contract: on 3334 the WebSocket client is replaced only when an upgrade is
  answered 101. A refused or timed-out upgrade leaves the current client alone. There is one pending upgrade
  at a time, and the newest pending replaces an older one. The head must arrive within 3,000 ms. The sim
  changes to match.
- B. The sim rule becomes the contract: the board drops the old WebSocket client at TCP accept.

**Chosen: A.** Under B, any host on the LAN that opens a TCP connection to 3334 disconnects the working
Studio, even when it then fails the `Origin` check (403). The `Origin` check exists to stop exactly that
kind of host. A also matches how the board's single pending slot already works, and it costs the sim only a
pending slot. TCP 3333 keeps today's rule (replace on accept). There is no handshake there, and the Android
app relies on it.

**Contract text.** Plan 20 §6.5 line 528 is superseded by this text in `contracts/protocol/README.md`, as a
new bullet under transports:
> - One client per transport. **TCP 3333:** a new accepted connection replaces the client. **WebSocket 3334:**
>   a new connection is a pending upgrade; it replaces the client only when its upgrade is answered `101`. An
>   upgrade answered otherwise (400, 403, 404) or whose request head is not complete within
>   `ws_upgrade_ms` = 3,000 ms is closed and the client stays connected. At most one upgrade is pending; a newer
>   one closes the older pending one.

`contracts/protocol.json` `framing` section: add `"ws_upgrade_ms": 3000` (additive; the sim and the board read
it from their own constants, and `check_protocol.py` checks that the key is present).

**Files and owners.**
| File | Change | Owner |
|---|---|---|
| `contracts/protocol/README.md`, `contracts/protocol.json` | as above | firmware-core |
| `sim/device/main.cpp` `accept1` and the serve loop | for `is_ws`: keep the new fd in a pending slot (no greeting), read its head, run `ws::handshakeReply`; on 101 move it into `cws` (closing the old client); otherwise write the reply and close only the pending fd; close the pending fd after 3,000 ms without a complete head; a second pending closes the first. TCP path unchanged | firmware-core |
| `sim/device/tests/selftest.mjs` (existing sim self-test) | new cases below | firmware-core |
| `lib/wifi_link/link_sessions.cpp` | none (already conforms); the comment at `:250` should cite this ruling | platform-esp (comment only, optional) |

**Tests that prove it (sim, loop B).** These run in `selftest.mjs`, not as fixture rows, because the
fixture format cannot express an HTTP head (README:71-72).
1. `ws_replace_refused`: client A upgrades with a good Origin and gets `caps` from `hello`. A raw TCP
   connection to 3334 sends a head with a foreign `Origin` and receives `403`, then is closed. A sends
   `profile.status` with an id and gets the `ack`. Expected: A is still connected.
2. `ws_replace_slow`: a raw TCP connection to 3334 sends nothing. After 3,000 ms it is closed (allow +500 ms).
   A still answers.
3. `ws_replace_ok`: B upgrades with 101. A sees its socket close. B gets `caps`.
4. `ws_pending_newer`: two raw connections, neither sending a head. The first is closed when the second
   arrives.
Command: `./tools/run_pipeline.sh --loop B`. Expected: the four cases pass. The loop verdict stays PARTIAL
or PASS, as before.
- Board: the same four steps as a bench row against `ws://<ip>:3334/ws` are **hardware-deferred** (D-L24).

---

## Ruling P-4: one store-size rule (replaces the "40 %" rule)

**Finding.** Plan 20 states two rules that disagree. D-L18 (line 118) and §7 item 7 (lines 432-434) say
"`max_bytes` ≤ 40 % of the store's space", and "store's space" is never defined. D-L23 (line 1311) says
"enabled only when the file system has at least 589,824 free bytes (2 × 262,144 + 65,536)", but
262,144 / 589,824 = 44.4 %, which already breaks the 40 % rule. The G-R2 fix implemented a third form
(`lib/link_fw/store_fw.h:15-23, 60-65`): room = LittleFS free bytes, measured after the temporary is
removed, plus the pack size; max = 262,144 when room ≥ 589,824, otherwise ⌊(room − 65,536)/2⌋ rounded down
to 4,096, never below the pack's present size; the store is off when the pack is empty and max < 16,384.
`caps.limits.store_bytes` advertises the max in force. The rule exists for M-1: a compaction needs up to
`max_bytes` of free space beside the pack.

**Options.**
- A. The room formula is the contract: `2·max + slack ≤ room`. The 40 % text is deleted. The pure function
  moves into `core/rec_store` with the platform figures as parameters, so native tests can cover it.
- B. Keep 40 %, defined as 40 % of room. At room = 589,824 that gives max = 235,929, so the board would
  advertise less than the contract figure of 262,144. D-L23, the fixtures and the sim's `store_bytes 262144`
  would all have to change.
- C. Keep the formula in `lib/` only and patch the plan text.

**Chosen: A.** The formula is the invariant M-1 actually needs: the pack at its limit plus a temporary just
as large plus LittleFS slack must fit in room. The 40 % figure was an approximation with an undefined
denominator. It already disagreed with D-L23, which is the figure the board and the fixtures use. B lowers
the advertised limit for no safety gain. C leaves the rule untested in native tests.

**The rule (contract text).** It replaces D-L18's "`max_bytes` ≤ 40 % of the store's space" and §7 item 7's second
sentence. Write it into `contracts/profile_store/` (`README.md`) as section "Byte limit":
> **Byte limit.** At open, a platform measures `room` = free bytes of the file system after any compaction
> temporary is removed + the pack file's size. With `ceiling` (the advertised contract figure, 262,144),
> `slack` (file-system slack, 65,536 on LittleFS) and `floor` (16,384):
> 1. `m = min(ceiling, ((room − slack) / 2) rounded down to 4,096)` (0 when `room ≤ slack`). Invariant whenever
>    `max_bytes = m`: `2·max_bytes + slack ≤ room`, so a compaction of a full pack fits.
> 2. Pack holds entries (`size > header`) and `m < pack size`: `max_bytes = pack size` (**degraded**). Reads,
>    list, get, apply of stored records work. The invariant does not hold: a put that grows the pack answers
>    `STORE_FULL`; a delete or compaction that cannot get its space answers `STORE_FULL` (not `STORE_IO`) and
>    leaves the pack unchanged.
> 3. Empty pack and `m < floor`: the store is off (profile verbs `UNSUPPORTED`, `features.profile_store` false).
> 4. `caps.limits.store_bytes` = the `max_bytes` in force. The rule is evaluated once at open; space taken
>    later by other files is covered only by rule 2's failure behaviour.
> On the sim, room is the host's and `max_bytes` = `--max-bytes` (default 262,144).

Check: at room = 589,824, rule 1 gives (589,824 − 65,536)/2 = 262,144 = ceiling, so the rule is continuous
with D-L23's 589,824 threshold.

**The gap this ruling exposes (major).** Rule 2's "`STORE_FULL`, not `STORE_IO`" depends on
`rec::FileOps::noSpace` (`core/rec_store/PackStore.h:30`, used by `ioOrFull`, `PackStore.cpp:291`). On the board
it is **not bound**: grep finds no `noSpace` in `lib/`, and GR2fix-progress line 9 lists it as a follow-up. In
degraded mode, a delete at the limit runs `compactImpl` (`PackStore.cpp:610-612`). If LittleFS returns ENOSPC,
the client today gets `STORE_IO`, which reads as damage. The pack is still safe, because a failed compaction
leaves it unchanged (§7 item 6).

**Files and owners.**
| File | Change | Owner |
|---|---|---|
| `_1.Plans/20.*.md` D-L18, §7 item 7 | note: "superseded by cycle 21 ruling P-4" (plan text is architect-owned; the cycle 21 plan carries it) | architect (next plan revision) |
| `contracts/profile_store/README.md` | section "Byte limit" above | firmware-core |
| `core/rec_store/PackStore.h/.cpp` | `uint32_t rec::maxBytesForRoom(uint32_t room, uint32_t pack, uint32_t ceiling, uint32_t slack, uint32_t floor)` (pure, no allocation; returns 0 for off) | firmware-core |
| new cases in the existing rec_store native test (or `test/test_rec_room.cpp` + manifest) | table below | firmware-core |
| `lib/link_fw/store_fw.h:60-65` | `storeFwRoomMax` becomes a call to `rec::maxBytesForRoom(room, pack, kStoreMaxBytes, kFsSlack, kMinStoreBytes)` | platform-esp |
| `lib/link_fw/` PackFileLfs + `fileOpsOf` | record ENOSPC (`errno` or LittleFS `LFS_ERR_NOSPC`, checked against vendored source per Standing rule 7) on append, sync and the temporary write; bind `noSpace` | platform-esp |

**Tests that prove it.**
- Loop C table for `maxBytesForRoom` (ceiling 262,144, slack 65,536, floor 16,384, header `rec::kHeaderBytes`):
  room 1,000,000 / pack 0 → 262,144; room 589,824 → 262,144; room 589,823 → 258,048; room 200,000 / pack 0 →
  65,536; room 98,304 / pack 0 → 16,384; room 98,303 / pack 0 → 0 (off); room 80,000 / pack 60,000 → 60,000
  (degraded); room 65,536 / pack 0 → 0; room 0 → 0 (no underflow). Property test: for every room from 0 to
  2,000,000 in 4,096 steps with an empty pack, a non-zero result satisfies `2·m + 65,536 ≤ room`.
- Loop C, noSpace: the existing `test/rec_ram_file.h` fake with a byte quota. In degraded mode, a delete at the
  limit whose compaction runs out of quota returns `Err::Full`, the pack bytes are unchanged, and `get` of every
  key still works. (This part may already exist from storage F3. If so, extend it to the degraded case.)
- Loop D: build PASS. The boot line `[store] room: ... max=<n>` is unchanged in form.
- Board: a crowded partition and ENOSPC during a real compaction are **hardware-deferred** (already listed in
  GR2fix-progress line 36).

---

## Invariants that still hold
- `core/` includes nothing from platform, board or framework. The new functions (`profErrOfEngine`,
  `maxBytesForRoom`) are pure and use only core enums and integers.
- R-L2: before `caps`, a protocol-1 TCP connection receives no protocol-2 frame (P-1 closes the last exception).
- `BAD_ARGS` names a request member only (P-2).
- On every transport, a client is never dropped by a connection that has not completed its handshake (P-3).
- A store opened under rule 1 can always compact a full pack (P-4). A failed compaction never changes the pack.

## RAM and flash budget
- P-1: one branch in Session (a few bytes of flash on the board and the sim). RAM 0.
- P-2: the function moves from `lib/` to `core/`. Net flash about 0. RAM 0.
- P-3: board 0. The sim gains one pending fd and a head buffer (host only).
- P-4: `maxBytesForRoom` replaces the inline function (about 0). Binding `noSpace` adds one `bool` in the
  PackFileLfs context and a small function (under 100 B of flash). Board RAM +4 B at most. The current headroom
  is `fw_room_ram` 592 B and `fw_room_image` 19,392 B (GR2fix-progress line 31), which is enough.

## Rollback
Each ruling lands as its own commit per owner. To roll back, revert that commit. P-1 brings back BAD_FRAME
before caps (the cycle 20 state). P-2 brings back the `lib/` mapping. P-3 brings back the sim's
replace-on-accept. P-4 brings back `storeFwRoomMax` inline with `noSpace` unbound. None of them touches
partition tables, `boards/*/` or stored data formats, so a revert needs no data migration.

## Assumptions not verified
- A-1: How the Android app (protocol 1) handles an unexpected `ack` frame. Not checked, and P-1 does not
  depend on the answer. To verify, read the app's frame dispatcher, or watch it with a bench TCP proxy.
- A-2 (verified): `sim/device/run_fixtures.mjs:104,116`. With `expect: []` the runner waits 120 ms and fails on
  any frame that is not `tel` or `link` (8 existing rows already use it). A stray `ack` therefore fails step 1.
- A-3: `BadRpm` cannot occur on a table apply because `cfg_rpm` is clamped (`Executor.cpp:208`). The mapping
  does not depend on this. To verify, compare the clamp bounds with the engine's RPM check.
- A-4: 65,536 B of slack (16 LittleFS blocks) covers metadata, CTZ pointers and the block-granular free-space
  figure during a 262,144 B compaction. To verify, run the hardware-deferred crowded-partition bench row.
- A-5 (verified): `contracts/profile_store/README.md` exists. The "Byte limit" section goes there.

## Open questions
None. No escalation.

## Commands run (all read-only)
`sed -n` and `grep -n` over the files listed under "Inputs read". `ls` on `sim/device`, `contracts/`,
`lib/link_fw`. No build, no pipeline, no git writes.

## Status
FROZEN 2026-12-19 by the user (P-1 to P-4 as written).

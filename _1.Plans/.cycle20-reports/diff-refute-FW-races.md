# G-R2 diff refute: lens ownership-races (cycle 20 FW1-FW3)

Diff: `git diff c20-L..c20-FW -- lib/link_fw lib/wifi_link src` (2afcf3a..e336098). Static review only;
no build or hardware run. Status: FINAL (turn limit reached; unchecked items listed at the end).

Counts: critical 0, major 0, minor 2.

## Findings

### F-R1 (minor) profile.status reads executor fields on the link task while the owner writes them
- where: lib/wifi_link/link_sessions.cpp:129 (hStatus) -> lib/link_fw/store_fw.cpp:162 -> core/app_profile/AppProfile.cpp:222
  (status -> stillActive, :44) -> lib/link_fw/player_table.cpp:269 (active) -> core/app_core/Executor.cpp:649
  (execProfileActive reads x->has_active and x->active.handle).
- scenario: a profile is applied; the operator selects a built-in pattern on the UI (owner writes x.active / x.has_active,
  Executor.cpp:148-150, 304-308, 604) at the moment a Studio client sends profile.status. The link task reads the two
  words with no lock and no barrier (a C++ data race), and the reply can say applied=true with the profile's key/crc
  after the profile was replaced, or the opposite. Only one reply is affected; nothing is written. The rest of the
  app_profile State read by status is written only during link-issued commands, so it is safe.
- evidence: read the call chain above; the owner writes x.active on every pattern/DSL command (UI, serial) without the
  state mutex, and status() is not routed through the bus.
- fix: answer profile.status from a record the owner publishes (or read the profile-active flag from AppState under the
  state mutex) instead of calling execProfileActive from the link task.

### F-R2 (minor) the single-issuer invariant behind the lock-free store reads is not enforced
- where: src/app_bus.cpp:96-100 (isCallType includes the five profile types) and :319-330 (app_bus::call accepts them
  from the UI task); invariant stated in lib/link_fw/store_fw.h:180-183 and lib/wifi_link/link_sessions.cpp:109-110.
- scenario: hList/hName (row cache, PackStore stats), hStatus and the shared compile buffer s_ev are read/written by the
  link task without a lock, safe only because the link task is the only issuer of profile commands and is blocked in
  callFromLink while the owner runs one. app_bus::call lets the UI task issue ProfilePut/Delete/Apply as well; any such
  caller would let the owner rewrite the PSRAM row cache / s_ev while the link task lists or compiles (torn rows, wrong
  ecrc). No current UI code issues them (grep: only core/link_proto/Session.cpp builds profile commands), so latent.
- evidence: grep of CmdType::Profile* / PhaseSet over lib src core; read of call() and isCallType.
- fix: refuse the five profile types in app_bus::call (callFromLink only), so the invariant is checked, not documented.

## Checked, no defect found
- callFromLink vs call: distinct binary semaphores, Item carries its own `done`; managerTask (src/main.cpp:105-118)
  completes every received item; delivery failure queues nothing; owner never waits for the link task (request() is a
  non-blocking mailbox under s_mb_mux; reportLink/reportNetScan hold the state mutex for a copy, wake is a non-blocking
  submit). No wait cycle with UI, WiFi machine or owner. The link task is only deleted before beginLink-dependent use
  (radioStart failure, wifi_link.cpp:1279), never mid-call.
- ProfileCall pointer crossing the queue (c.u.prof -> session PSRAM, rec -> s_m->rec): valid for the whole call because
  the link task waits with portMAX_DELAY.
- Lent play tables: app_profile `idle` (AppProfile.cpp:107-115) and player_table `live` (player_table.cpp:251-266) flip
  only on a successful playTable, so the owner never rasters into the published table; rollback re-applies the
  untouched live table; the engine copies with the timer stopped on its own core (TableCkpGenerator.cpp applyR,
  unchanged); the ISR never reads s_play_tables. The active key is copied into AppState.pattern_key (char array), so the
  UI never holds a pointer into s_bind.key.
- Shared session buffers (rx, line, rec, out, wsout, asmb, ev): one task, each request handled to its end; no hook
  re-enters link_sessions::poll; every emit caller is on the link task (grep); compile recomputes ev per request.
- PackStore / store_fw pointers: written in setup() before the manager and wifi tasks exist; semaphore give/take orders
  owner writes before link reads.
- secureZero: rx chunk, TCP line, WS message, session line copy, asmb/wsout, head, mini buffers, provision locals,
  bus LinkReport slot and owner copy (NetExec.cpp:50) are wiped. Framework socket rx buffers not in scope.
- wifi_creds: local Preferences objects per call (NVS has its own lock).

## Not checked / deferred
- Stack sufficiency (wifi_link 12,288 B, managerTask 12,288 B): no oversized locals found by grep (largest: Session raw[],
  wifi_link out[384], name[]), but sufficiency is hardware-deferred to B-FW.11 (stack_free_min / mgr_stack_free_min).
- WiFi machine stall while the link task waits in a long profile command (event queue 16, owner pickup timer): accepted
  as plan K12 / D-L26; durations hardware-deferred (B-FW.7, B-FW.15). Not re-reviewed: the W1 driver part of the range
  (event handler / barrier races), which had its own G-R round.
- rec::list / rec::name internals (file read or cache only) not opened; safe either way under the single-issuer rule.

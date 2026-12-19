# Link protocol 2 (plan 20 section 6.5, frozen at `c20-G1`)

Machine-readable contract: `contracts/protocol.json` (version 2). Checker: `check_protocol.py`.
Reference model and fixture generator: `reference_protocol.py`. Fixtures: `contracts/fixtures/protocol/`
and `contracts/fixtures/profile_store/`.

```
python3 -I -S contracts/protocol/reference_protocol.py --emit            # architect only
python3 -I -S contracts/protocol/reference_protocol.py --check-fixtures  # loop C entry (test_protocol_reference)
python3 -I contracts/protocol/check_protocol.py contracts/protocol.json contracts/fixtures/protocol
```

## Rules the fixtures encode (read with plan 20 section 6.5)

- Protocol 2 is additive over protocol 1. A connection opts in with `{"t":"hello","proto":N,"id":I}`, N an
  integer >= 2; it is answered with `caps` (proto = min(N, proto_max)), then `link`, then `tel`.
  `proto` absent, 0 or 1: the protocol-1 sequence (`link`, `tel`, catalog). A non-integer or negative `proto`:
  `ack ok:false code:BAD_ARGS`.
- **Before** the opt-in a connection behaves exactly as today: unknown frames (protocol-2 verbs included) and
  malformed lines are ignored. **After** it: an unknown `t` with an `id` gets `UNKNOWN_VERB` (without `id`:
  ignored), a malformed line gets `BAD_FRAME` without `id`.
- A protocol-2 verb without a usable `id` (an integer 0..2,147,483,647) gets `BAD_ARGS` without `id` and is not
  executed. A frame whose `id` is unusable is otherwise treated as having no `id`.
- `max_line` = 2,048 bytes without the `\n`. TCP: `BAD_FRAME` and the line is dropped; WebSocket: close 1009.
- `max_members` = 16 (`framing.max_members`): a client frame has at most 16 members that the device reads, in
  order; a member after the 16th (a nested value included: that is still `BAD_FRAME`) is ignored, so an `id` placed
  17th is not seen. The largest client frame has 8 members.
- `crc` in `put`, `get`, `list` rows and `apply` is the record's own CRC field (CRC-32/ISO-HDLC of bytes
  0..N-5, little-endian in the last four bytes). `ecrc` is the CRC-32 of the event bytes, as in
  `builtin_events.json`. `gen` is the store generation (`contracts/profile_store/README.md`).
- Error `status` carries the `sig::Status` name of the failing decode (`RecBadCrc`, `RecTooLong`, `BadKey`).
  Mapping: record longer than 1,247 bytes -> `TOO_LARGE`; key problem -> `BAD_KEY`; any other decode status ->
  `BAD_RECORD`; base64 text not RFC 4648 strict (alphabet, padding, no whitespace, canonical trailing bits) ->
  `BAD_BASE64`.
- `profile.list` is ordered by key bytes; `max` is clamped to 32 (`list_page`), `profile.compile` `max` to 256.
- A compile that exceeds `events_max` answers `TOO_MANY_EVENTS`; `apply` then leaves the applied profile as it was.

## Rev 3 additions (plan 20 section 20)

- 19 error codes: `PLAYER_LIMIT` (two edges closer than one 1 degree slot on the table player) is the 19th.
  `BUSY` on the board means "stop the output to save" (`put`/`delete` while the output runs, D-L22).
- `caps.player` is `"events"` (simulator) or `"table"` (board); `caps.limits.player_slots_360` is 0 or 360;
  `caps.features.store_write_running` is true on the simulator and false on the board.
- `profile.apply`, `profile.status` (when applied) and `phase.set` replies carry `player`, `slots`, `q_units`.
  `slots` is 0 for the events player and the cycle in degrees (360 or 720) for the table player; `q_units` is
  1 for the events player and `floor(65536 / slots)` for the table player (the phase step the raster can
  render; proposed by firmware-core, to be confirmed by the architect).
- Board rows: `"board": true`, named `board_...`, no `store`, no `opts`, keys starting `c20t_`, every row opens
  with `hello` and `stop`. They assert nothing that depends on what the board holds (no `gen`, no list totals,
  caps reduced to `proto`, `proto_min`, `proto_max`). The simulator runner skips them; the board runner runs only
  them. Their expectations are the board-mode model of the reference (`events_max` 16,384, table player,
  store writes refused while running).

## Fixture rows

One JSON object per line, `contracts/fixtures/protocol/<section>.ndjson`:

```
{"section","name","transports":["tcp","ws"],"opts":"<simulator flags>","store":"<pack file>","neg":true,"board":true,
 "steps":[{"send":<frame or {"$raw":"<text>"}>,"expect":[<frame>|{"$close":1009}|{"$catalog":true}]}]}
```

- `transports` absent = both. `store` names a file in `contracts/fixtures/profile_store/`, loaded before the
  row (simulator control channel `load`, or a direct call in the native runner); empty = `reset`.
- A step without `send` waits for the frames already pending (the greeting `link`).
- A runner compares every member listed in `expect` with the received frame; members marked `volatile` in
  `protocol.json` are compared by type only. An unexpected `tel` or `link` frame is ignored; where a step
  expects one, the first such frame satisfies it. Any other unexpected frame fails the step.
- `{"$catalog":true}` matches `catBegin`, `n` rows `pat` of the contracted shape, `catEnd`.
- `neg: true`: the `send` frames are deliberately malformed; `check_protocol.py` does not validate them.
- Not representable in a row, covered by `test_link_ws` (L3): binary message (close 1003), unmasked frame
  (close 1002), fragments, ping, the HTTP upgrade and `Origin` checks. `STORE_IO`, `STORE_DAMAGED`, `COMPILE`,
  `PERIOD_TOO_SHORT`, `BUSY`, `QUEUE_FULL`, `UNSUPPORTED` are in the closed list but cannot be produced by the
  simulator through the wire alone; they are covered by the unit tests of their producers. A record of exactly
  1,247 bytes that decodes is not in the fixtures; the boundary is tested with a 1,247-byte record that fails
  the decode (`BAD_RECORD`) and a 1,248-byte one (`TOO_LARGE`).
- The reference imports `contracts/signal_model/reference_model.py` for decode, compile and `ecrc`; it is not a
  second compiler. The row `compile_builtin_parity` is also checked against `builtin_events.json` by the
  reference's anchor checks.

## Rule

A change to a fixture is a contract change. `firmware-core` re-lands the generator output; a C++ result that
disagrees with a fixture is reported, never fixed by editing the fixture, the reference or the expected value.

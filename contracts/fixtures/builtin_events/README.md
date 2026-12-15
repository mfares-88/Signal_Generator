# builtin_events fixture

`builtin_events.json` is the golden event form of the 64 built-in signal tables of
`contracts/fixtures/builtin_tables/builtin_tables.json`: each table converted to its list of
change points (plan 13, sections 6.2 and 6.10). It is produced only by the reference model
`contracts/signal_model/reference_model.py`; no C++ program can write it.

## Format

ASCII, LF line endings, written and read in binary mode, 76 lines, 59,415 bytes,
`total_events` 6100. One pattern per line, in `legacy_index` order:
`legacy_index`, `name_key`, `slot_count`, `cycle_deg`, `event_count`, `crc32`, `events_hex`.
`events_hex` has 8 lower-case hex digits per event (4 bytes: angle u16 little-endian, state,
reserved 0). `crc32` is CRC-32/ISO-HDLC of those event bytes (`zlib.crc32`). State bits 0-2 are
the Hall CKP, CMP1 and CMP2 lines.

SHA-256: `bb161406bd02a0c47f74831e79557d34742cb9f3e6400991366346230bcfc768`.

## Emit and check

From the repository root:

```
python3 -I -S contracts/signal_model/reference_model.py --emit builtin_events > contracts/fixtures/builtin_events/builtin_events.json
python3 -I -S contracts/signal_model/reference_model.py --check-fixtures
```

`--check-fixtures` is a loop C entry (`test_sig_reference`).

## Rule

A change to this fixture is a contract change. The `architect` changes the reference model,
`firmware-core` re-lands the output, and the diff shows which tables moved. Never edit the
fixture by hand to make a failing check pass.

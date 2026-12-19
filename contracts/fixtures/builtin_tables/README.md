# builtin_tables fixture

`builtin_tables.json` is the golden dump of the 64 built-in signal tables of
`lib/patterns/builtin_tables_generated.h`. The header is the source of truth (its generator
and `References/` are gone); this fixture freezes it. Loop C (`tools/run_pipeline.sh --logic`)
runs `test/test_builtin_tables_golden.cpp`, which renders the header in memory and compares
it byte for byte with this file.

## Format

ASCII, LF line endings, no trailing spaces, final newline, exactly 75 lines, written and read
in binary mode. One pattern per line, in ascending `legacy_index`:

```
{"legacy_index": 0, "name_key": "dizzy_four_cylinder", "slot_count": 4, "degrees": 360, "channel_mask": 1, "rpm_scaler_f32": "3d08850a", "crc32": "80e38938", "table_hex": "01000100"}
```

- `legacy_index`: position of `name_key` in `pattern_legacy_index_to_key[]`.
- `byte_bits`: bit 0 = crank, bit 1 = cam1, bit 2 = cam2; no other bit is ever set.
- `rpm_scaler_f32`: the 32 IEEE-754 bits of `PatternRef::rpm_scaler`, 8 lower-case hex digits
  (not re-derived: it is not always `slot_count / 120`).
- `crc32`: CRC-32/ISO-HDLC (reflected, polynomial 0xEDB88320, init and final XOR 0xFFFFFFFF)
  of the `slot_count` table bytes, 8 lower-case hex digits (`zlib.crc32`).
- `table_hex`: 2 lower-case hex digits per slot, slot order, no separators.
- `count` and `total_slots` are computed (64 and 14205).

## Check and regenerate

From the repository root:

```
g++ -std=c++17 -Wall -Wextra -Ilib/ckp_gen -Ilib/patterns test/test_builtin_tables_golden.cpp -o /tmp/golden
/tmp/golden            # same as --check: exit 0 when the fixture matches
/tmp/golden --write    # regenerate (only for an approved contract change)
```

## Rule

A change to this fixture is a contract change. The `architect` proposes it, `firmware-core`
lands it, and the diff shows which tables moved. Never re-run `--write` to make a failing
check pass.

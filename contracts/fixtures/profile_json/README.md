# profile_json fixture

`profile_json.json` holds the expected results of the interchange JSON codec
(`core/sig_codec/ProfileJson.h`), for the contract `contracts/profile_json/README.md` (plan 18,
section 6.2). `golden/<name>.json` holds the 19 canonical texts as files, byte for byte what
`profileToJson` writes. Both are produced only by `contracts/editor/reference_edit.py`; no C++
program and no JavaScript can write them.

SHA-256: `1eecdbda874543a22aed06dba3d06317b18510d91b16ec2afefd0649a2b04cfc`.

## Format

ASCII, LF line ends, written and read in binary mode, 210 lines, 378,063 bytes. A header
(`format`, `version`, `contract`, `generator`, `counts`) and `rows`: one row per line, each
starting `{"section": "<name>", `. Member order inside a row is fixed. JSON texts and records are
given in hexadecimal, so the fixture itself stays ASCII and no byte of a text is changed by an
editor or by git.

| Section | Rows | Members | A consumer does |
|---|---|---|---|
| `golden` | 19 | `name`, `record_hex`, `json_hex`, `cycle_deg`, `events`, `events_crc`, `min_gap`, `vr`, `vr_name`, `fine`, `summary` | `decodeProfile(record)` then `profileToJson` gives `json_hex`; `profileFromJson(json)` then `encodeProfile` gives `record_hex`; the compile values below |
| `accept` | 14 | `name`, `json_hex`, `record_hex` | `profileFromJson` returns `Ok`; the profile encodes to `record_hex`. The text is not canonical |
| `reject` | 168 | `name`, `json_hex`, `status`, `status_name` | `profileFromJson` returns `status`; `statusName(status)` equals `status_name`; `*out` is zero-filled |

Compile values of a `golden` row, all for the profile compiled with default options:
`cycle_deg` (360 or 720); `events` (count); `events_crc` (CRC-32 over 4 bytes per event: angle
little-endian, state, 0; 8 lower-case hex digits); `min_gap` (smallest distance between
neighbouring event angles, the pair last → first + 65536 included; 65536 with one event); `vr`
and `vr_name` (status of `vrCheck`); `fine` (bit `ch` set iff `windowsTooFine`); `summary` (the
exact text of the page's `summary` control for this profile).

The 19 golden profiles: the 13 of plan 13 in their order, then `default_profile` (what
`defaultProfile` and `sg_new` give), `all_sensors`, `max_edges` (512 edges, three strings of 63
bytes), `max_runs` (255 + 255 runs and 2 edges, every string byte escaped: the longest text,
6,680 bytes), `max_text`, `escaped_text`.

`accept`: no final line end, leading white space, no white space, white space around every
token (SP, HT, CR, LF), root members reversed with `channels` first, channel members reversed
with `mode` last, `\u` escapes in strings, in member names and in mode, sensor, polarity and run
letters, `\/` and a surrogate pair, non-ASCII text as escapes, an empty array with white space
inside, a text of exactly 32,768 bytes, a pool of exactly 512 words.

`reject`: at least one row per row of the contract's tables and per line of "Order inside the
walk"; among them `NaN`, a repeated member, `\ud800` alone, depth 17 (and depth 16, which is
`JsonShape`), a `version` 2 file with `channels` first, a text of 32,769 bytes, every malformed
UTF-8 class, and one row per pair of errors whose order the contract fixes (`*_before_*`,
`*_after_*`).

Through the module (`tools/wasm/run_fixtures.mjs`, `test/test_wasm_surface.cpp`): `golden` rows
run as `sg_new`, `sg_load_record`, `sg_save_json`, `sg_load_json`, `sg_save_record`,
`sg_compile`, then `sg_cycle_deg`, `sg_events_count`, `sg_events_crc`, `sg_min_gap`,
`sg_vr_check`, `sg_fine_mask`; `accept` and `reject` rows as `sg_new`, `sg_load_json`, and after
a refusal `sg_revision()` is still 1. Two rows are longer than half the I/O buffer; none is
longer than the buffer.

## Emit and check

```
python3 -I -S contracts/editor/reference_edit.py --write
python3 -I -S contracts/editor/reference_edit.py --check-fixtures
```

`--check-fixtures` compares both fixtures and the 19 files of `golden/`, and fails on a file in
`golden/` that the reference does not know. It is the loop C entry `test_edit_reference`.

## Rule

A change to this fixture is a contract change. The `architect` changes the reference,
`firmware-core` re-lands the output. If a C++ or module result disagrees with the fixture, stop
and report; do not edit the fixture, the reference or the expected value.

# edit_ops fixture

`edit_ops.json` holds the expected results of the editor core (`core/sig_edit`) and of the WASM
surface (`adapters/wasm`), for the contract `contracts/editor/README.md` (plan 18, sections 6.3
to 6.7). It is produced only by `contracts/editor/reference_edit.py`; no C++ program and no
JavaScript can write it.

SHA-256: `5ec6240b2c01eeb7bbb04801bc3e9e8af64a487ab89118312288c80ddf57b840`.

## Format

ASCII, LF line ends, written and read in binary mode, 456 lines, 286,895 bytes. A header
(`format`, `version`, `contract`, `generator`, `counts`) and `rows`: one row per line, each
starting `{"section": "<name>", `. Member order inside a row is fixed. A profile is identified by
its record bytes in hexadecimal (`contracts/profile_record/README.md`).

| Section | Rows | Members | A consumer does |
|---|---|---|---|
| `ops` | 202 | `name`, `in`, `code`, `ch`, `index`, `a`, `b`, `c`, `text_hex`, `status`, `status_name`, `out`, `page` | decode `in`; `apply` the operation (`text` = the bytes of `text_hex`); the status equals `status`, `statusName` equals `status_name`, the profile encodes to `out`. On a refusal `out` equals `in` |
| `drags` | 37 | `name`, `in`, `tool`, `snap`, `ch`, `down`, `up`, `tol`, `status`, `status_name`, `out`, `can_undo`, `page` | `sessionInit`, `sessionLoad(in)`, `sessionDrag`; status, record of `work`, `sessionCanUndo` |
| `sessions` | 6 | `name`, `in`, `page`, `steps` | `sessionInit`, `sessionLoad(in)` (`revision` is then 2), then every step in order |
| `views` | 83 | `name`, `fn`, `in`, `ch`, `a`, `b`, `result`, `count`, `initial`, `crc` | call the function of `fn` (table below) |
| `pre` | 44 | `fn`, `args`, `result`, `text` | call `fn(args…)` on the module **before the first `sg_new`**, in file order on one instance; no row changes state |
| `range` | 75 | `fn`, `args`, `result`, `text`, `revision` | `sg_new()`, then `fn(args…)`; afterwards `sg_revision()` equals `revision` (the call changed nothing) |

A step of `sessions`: `do` (`op`, `undo` or `redo`), `code`, `ch`, `index`, `a`, `b`, `c`,
`text_hex` (0 and empty for `undo` / `redo`), `status` (of `sessionDo`; 0 for `undo` / `redo`),
`ok` (`op`: 1 iff the status is `Ok`; `undo` / `redo`: the returned bool), then the state after
the step: `rec` (record of `work`), `can_undo`, `can_redo`, `revision`.

`views` functions. Unused members are 0, `in` is empty when no profile is needed, `crc` is
`00000000` unless stated.

| `fn` | Call | Compared |
|---|---|---|
| `domainDegrees` | `domainDegrees(ch)` | `result` |
| `snapUnits` | `snapUnits(ch, a, Snap(b))` | `result` |
| `unitsFromMilliDeg`, `milliDegFromUnits` | `f(ch, a)` | `result` |
| `hitEdge` | `hitEdge(in, ch, a, b)` | `result` (−1 = none) |
| `windowsTooFine` | `windowsTooFine(in, ch)` | `result` 0 / 1 |
| `vrCheck` | `vrCheck(in, work, cap)` | `result` = status |
| `domainEdges` | `domainEdges(in, ch, out, 32768, &count, &initial)` | `result` = status; on `Ok` also `count`, `initial` (0 / 1) and `crc` = CRC-32 of the edges as little-endian 16-bit words, 8 lower-case hex digits |

`pre` and `range`: `args` are `uint32_t` values. `result` is compared as declared in
`contracts/editor/wasm_abi.json` (`u32` or `i32`). Rows of `sg_status_name` compare only the
NUL-terminated text at the returned address with `text`; rows of `sg_text_get` compare `result`
and `io[0, result)` with `text`; every other row has an empty `text`.

Through the module (`tools/wasm/run_fixtures.mjs`, `test/test_wasm_surface.cpp`): `ops`, `drags`
and `sessions` rows run as `sg_new`, `sg_load_record(in)`, then `sg_op` / `sg_drag` / `sg_undo` /
`sg_redo`, then `sg_save_record`, `sg_can_undo`, `sg_can_redo`, `sg_revision`. `views` rows run
through `sg_domain_deg`, `sg_snap`, `sg_units_from_mdeg`, `sg_mdeg_from_units`, `sg_hit_edge`,
`sg_fine_mask` (bit `ch`), `sg_compile` + `sg_vr_check`, `sg_domain_edges` + `sg_edges_count` +
`sg_edges_initial` + the edge buffer. `ops` rows with `code` or `ch` above 255 do not exist:
those cases are `range` rows.

### Rows for the page (`page: true`)

Rows the Studio's Playwright tests drive through the page. They carry the same profiles as
canonical JSON text in hexadecimal, because the page opens and saves JSON: `in_json_hex` and
`out_json_hex` (`ops`, `drags`), `in_json_hex` and one `json_hex` per step (`sessions`). `ops`
rows also carry `typed`: the decimal degrees to type for each degree argument, in argument order
(empty for operations without one). `drags` rows with `page: true` use `down` and `up` that are
multiples of 64 and `tol` 384: on a lane 1024 px wide, pixel `x` is `raw = 64·x` and the
tolerance of 6 px is 384. 24 rows of `ops`, 16 of `drags` (10 of them with snap `Free`) and
2 of `sessions` are page rows.

## What the rows cover

`ops`: every code accepted and every refusal of the contract; the codes kept for later gates;
`SetEnabled` with the present state; pool-full rows for `SetMode` (both conversions, and the
conversion that fits only because its run words are freed), `RunInsert` and `PaintLevel`;
`missing → symmetric` with and without a non-`t` run; the editor minimum (`[1001, 1002)` and
`[1000, 1002)` on a crank, a 1-unit cam window, a 3-unit gap to a neighbour, the wrap pair, a
loaded profile that is finer); paint at 0, at 65536 and across several windows; one row per pair
of refusals whose order the contract fixes (`*_before_*`). `drags`: one exact-tie row per snap
mode and domain (`raw·div ≡ 32768 mod 65536`). `sessions`: undo and redo to both ends, a new
operation after an undo, operations that change nothing or are refused, 40 operations against a
history of 33 snapshots. `views`: `unitsFromMilliDeg` at 0, 65,536, 90,000, 359,999, 360,000,
720,000 and `milliDegFromUnits` at 0, 11,930, 65,535, 65,536 in both domains; arguments of
4,294,967,295; the two profiles of plan 18 fact F12 under `vrCheck`.

## Emit and check

```
python3 -I -S contracts/editor/reference_edit.py --write
python3 -I -S contracts/editor/reference_edit.py --check-fixtures
```

`--check-fixtures` is the loop C entry `test_edit_reference`.

## Rule

A change to this fixture is a contract change. The `architect` changes the reference,
`firmware-core` re-lands the output. If a C++ or module result disagrees with the fixture, stop
and report; do not edit the fixture, the reference or the expected value.

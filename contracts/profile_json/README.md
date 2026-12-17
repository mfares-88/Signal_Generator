# Profile interchange JSON v1

Source: `_1.Plans/18.EditorCore-WASM-Studio_plan.md`, section 6.2. The code block is verbatim.
Lines marked **(G1a)** settle a point the plan left open; the fixture pins each of them. A change
to this file is a contract change (skill `architecture-contracts`).

The binary record (`contracts/profile_record/README.md`) is the storage form. This JSON is the
interchange form: what the Studio saves and opens. The two are one-to-one: one canonical text and
one record per valid profile.

## `core/sig_codec/ProfileJson.h`

```cpp
#pragma once
// Profile <-> interchange JSON v1 (plan 18, section 6.2). Standard library only, no heap, no floating point.
#include <stddef.h>
#include <stdint.h>
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig {
constexpr size_t kMaxProfileJsonText  = 16384;   // profileToJson never writes more
constexpr size_t kMaxProfileJsonInput = 32768;   // profileFromJson refuses longer input
Status profileToJson(const Profile& p, char* out, size_t cap, size_t* len) noexcept;
Status profileFromJson(const char* text, size_t len, Profile* out) noexcept;
}  // namespace sig
```

Statuses added for it (`core/sig_model/Status.h`, `contracts/signal_model/README.md` 6.1):
`JsonSyntax = 50`, `JsonShape = 51`, `JsonVersion = 52`, `JsonTooLong = 53`.

## Canonical text

What `profileToJson` writes: LF line ends, exactly this spacing, **12 lines** (plan 18 wrote
"10 lines"; its example, which is normative, has 12), the last byte is an LF.

```
{
  "format": "siggen.profile",
  "version": 1,
  "key": "p_60_2_halfmoon",
  "name": "60-2 + half-moon cam",
  "tags": "demo",
  "channels": [
    {"mode": "missing", "sensor": "hall", "polarity": "normal", "invert": false, "phase": 0, "teeth": 60, "duty": [1, 2], "runs": [["t", 58], ["m", 2]]},
    {"mode": "windows", "sensor": "hall", "polarity": "normal", "invert": false, "phase": 0, "initial_high": false, "edges": [0, 32768]},
    null
  ]
}
```

- `channels` has exactly three entries (CKP, CMP1, CMP2); `null` = disabled.
- Members per mode, in this order. **symmetric (7):** `mode, sensor, polarity, invert, phase,
  teeth, duty`. **missing (8):** those seven, then `runs`. **windows (7):** `mode, sensor,
  polarity, invert, phase, initial_high, edges`. Empty arrays are `[]`.
- `sensor`: `hall` / `vr` / `optical`. `polarity`: `normal` / `inverted`. Run letters `t` / `m` / `h`.
- `phase` and `edges` are binary-angle units of the channel domain (0…65535).
- Strings: raw UTF-8; only `"` and `\` are escaped. No tooth-reference member in v1. `tags` is
  free text in v1; a structure given to it later is a `version` 2 matter.
- `profileToJson`: null `out` or `len` → `BadArgument`; then the `validateProfile` status;
  `cap` below the text length → `BadArgument`. No terminator; nothing beyond `out[len)`; `*len`
  is 0 on every failure.
- The longest canonical text is below 8,110 bytes (three strings of 63 bytes with every byte
  escaped, 512 pool words of 14 bytes, the widest fixed parts); the longest text in the fixture
  is 6,680 bytes (`max_runs`).

## `profileFromJson`

`*out` is zero-filled first and again on any failure. First failing check wins:

| Step | Check | Status |
|---|---|---|
| J1 | `text` or `out` null (`out` untouched when null) | `BadArgument` |
| J2 | `len > kMaxProfileJsonInput` | `JsonTooLong` |
| J3 | The whole text is one RFC 8259 value with optional white space (SP, HT, LF, CR) around it. UTF-8 only, no BOM, no NUL byte; strings well-formed UTF-8 with no byte below 0x20; escapes `\" \\ \/ \b \f \n \r \t \uXXXX`; a `\uD800…DBFF` must be followed by a `\uDC00…DFFF`, any other surrogate is an error; numbers `-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?`; nesting deeper than 16 is an error | `JsonSyntax` |
| J4a | The root is not an object → `JsonShape`. Then, **whatever the member order:** a root member `format` that is not the string `siggen.profile`, or a root member `version` that is not the index number 1 | `JsonVersion` |
| J4b | Shape walk, **in document order** (table below) | per row |
| J5 | `validateProfile(*out)` | its status |

An *index number* is a token `0|[1-9][0-9]*` with a value ≤ 65535; any other number where a number
is required is `JsonShape`. Member names are compared after unescaping, case-sensitive. For each
member, in this order: unknown name → `JsonShape`; repeated name → `JsonShape`; then its value.

| Where | Member | Value rule |
|---|---|---|
| root | `format`, `version` | checked in J4a; absent → `JsonShape` at the closing brace, like every missing root member (all six are required) |
| root | `key` | string, else `JsonShape`; then `checkKeyBytes` on the decoded bytes → `BadKey` |
| root | `name`, `tags` | string, else `JsonShape`; then `checkTextBytes` → `BadText` |
| root | `channels` | array of exactly 3, each `null` or an object, else `JsonShape` |
| channel | `mode` | string, else `JsonShape`; unknown name → `BadMode` |
| channel | `sensor`, `polarity` | string, else `JsonShape`; unknown name → `BadSensor` |
| channel | `invert`, `initial_high` | `true` / `false`, else `JsonShape` |
| channel | `phase`, `teeth` | index number |
| channel | `duty` | array of exactly two index numbers ≤ 255, else `JsonShape` |
| channel | `runs` | array of `[letter, count]` pairs, else `JsonShape`; letter not a string → `JsonShape`, unknown letter → `BadRuns`; count not an index number → `JsonShape`, 0 or > 16383 → `BadRuns`; a word beyond 512 in the pool → `PoolOverflow`, decided before it is stored |
| channel | `edges` | array of index numbers, else `JsonShape`; a word beyond 512 → `PoolOverflow`, as above |
| channel | `runs` and `edges` | the second of the two in one channel is `JsonShape` at its name |
| channel end | — | a member of the mode's list (above) missing, or a member outside it present → `JsonShape` |

Any member order is accepted. Properties (tested): `parse(emit(p))` equals `p`; JSON ⇄ record is
one-to-one; a strict prefix of a canonical text shorter than `len − 1` is `JsonSyntax`; no input
makes the parser read outside `text[0, len)`.

### Order inside the walk (G1a)

The walk is one pass in document order; the parser is iterative, so "at" means "when the token
is reached". These lines are what "first failing check wins" means between two errors of one
text.

- **Depth.** The depth of a value is the number of arrays and objects open around it, itself
  included when it is one. 16 is accepted, 17 is `JsonSyntax`: `[[…]]` with 16 pairs of
  brackets is well formed (and then `JsonShape`, the root is not an object).
- **J3 before everything.** A text with a syntax error anywhere is `JsonSyntax`, whatever else
  is wrong before that point. An implementation in one pass must therefore hold back any other
  status until the end of the text.
- **J4a** looks at every root member named `format` or `version`, a repeated one included. So
  `version` 1 followed by `version` 2 is `JsonVersion`; `version` 1 twice is `JsonShape` (repeated,
  J4b). J4a wins over any J4b error, wherever it is.
- **Strings.** The checks run on the decoded bytes: `"a\u0000"` as `key` is `BadKey`, an escaped
  control character or a raw or escaped DEL in `name` or `tags` is `BadText`, 64 decoded bytes
  are `BadKey` / `BadText`. A decoded string may be as long as the input; only its first 64
  bytes and its length matter.
- **`channels`.** Not an array → `JsonShape`. For each entry in order: a fourth entry →
  `JsonShape` at its first token; not `null` and not an object → `JsonShape`; else the channel
  walk. At the closing bracket: fewer than three → `JsonShape`.
- **Channel.** The ten member names are known in every mode; which of them a mode allows is
  decided at the closing brace, where a missing `mode` is `JsonShape` too. So `"mode": "pulse"`
  is `BadMode` even when other members are missing, and a `symmetric` channel that carries
  `runs` has its runs checked (and counted in the pool) before it is refused.
- **`duty`.** Every fault is `JsonShape`.
- **One run pair**, in this order: not an array → `JsonShape`; no first entry or not a string →
  `JsonShape`; unknown letter → `BadRuns`; no second entry or not an index number → `JsonShape`;
  0 or above 16383 → `BadRuns`; a third entry → `JsonShape`; the pool already holds 512 words →
  `PoolOverflow`; stored.
- **One edge:** not an index number → `JsonShape`; the pool already holds 512 words →
  `PoolOverflow`; stored.
- **Pool.** One count for the whole text, in document order, runs and edges together.
- **J5** runs only when the walk found nothing: a text with four channels and `teeth` 0 is
  `JsonShape`.

## Fixture

`contracts/fixtures/profile_json/profile_json.json` (rows `golden`, `accept`, `reject`) and
`contracts/fixtures/profile_json/golden/<name>.json` (the 19 canonical texts as files): see
`contracts/fixtures/profile_json/README.md`. Both come only from
`contracts/editor/reference_edit.py`, which reads JSON with its own strict tokenizer and never
with Python's `json` module.

# Editor core contract v1

Source: `_1.Plans/18.EditorCore-WASM-Studio_plan.md`, sections 6.3 to 6.6 and 6.8. Code blocks
are verbatim. Lines marked **(G1a)** settle a point the plan left open; the fixtures pin each of
them. A change to this file is a contract change (skill `architecture-contracts`).

Files of this contract:

| File | Holds |
|---|---|
| `contracts/editor/README.md` | this text |
| `contracts/editor/wasm_abi.json` | the 40 exported functions of `siggen_core.wasm`; the build derives its export list from it |
| `contracts/editor/reference_edit.py` | the executable reference; the only generator of the fixtures |
| `contracts/fixtures/edit_ops/` | fixture `edit_ops.json` and its row format |
| `contracts/profile_json/README.md` | interchange JSON v1 (`core/sig_codec/ProfileJson.h`) |

Rules for all new core code: purity P1 to P11 (`test/check_core_purity.py`); fixed-width integer
types in every calculation, `long` does not appear (wasm32 is ILP32, the native build LP64); no
function calls itself, directly or through another.

## 1. `core/sig_edit/Ops.h`

```cpp
#pragma once
// Editing operations on a profile (plan 18, section 6.3). Standard library only, no heap.
#include <stddef.h>
#include <stdint.h>
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig::edit {
enum class OpCode : uint8_t {
  SetEnabled = 0, SetMode = 1, SetTeeth = 2, SetDuty = 3, SetPhase = 4, SetInvert = 5,
  SetSensor = 7, RunInsert = 8, RunSet = 9, RunDelete = 10, PaintLevel = 12, EdgeMove = 14,
  SetKey = 16, SetName = 17
};   // 6, 11, 13, 15, 18 are kept for later gates; today they are BadArgument like any other value
constexpr uint32_t kMinWindowUnitsCkp = 4, kMinWindowUnitsCmp = 2;
struct Op {
  OpCode      code;
  uint8_t     ch;         // 0..2; unused by SetKey and SetName
  uint16_t    index;      // run or edge index
  uint32_t    a, b, c;    // arguments, table below
  const char* text;       // SetKey, SetName: bytes, not terminated
  uint16_t    text_len;
};
void   defaultProfile(Profile* out) noexcept;
Status apply(Profile& p, const Op& op, Profile& scratch) noexcept;
}  // namespace sig::edit
```

`defaultProfile`: zero-filled, key `untitled`, CKP symmetric, 60 teeth, duty 1/2; cams disabled.

### Rules for every operation

1. `&p == &scratch` → `BadArgument`. `p` must be valid, else its `validateProfile` status.
2. Unknown code → `BadArgument`. Channel operations: `ch ≥ 3` → `BadArgument`; any operation
   except `SetEnabled` on a disabled channel → `BadArgument`.
3. **Pool room first.** An operation that needs more pool words than are free returns
   `PoolOverflow` **before any word is moved or written**. No operation writes outside
   `scratch` and, on `Ok`, `p`.
4. The candidate is built in `scratch`; `validateProfile(scratch)` is the result; only on `Ok`
   is it copied to `p`. On every other status `p` is unchanged. `scratch` is unspecified afterwards.
5. A candidate equal to `p` returns `Ok`.

**Order of refusals (G1a).** The first check that fails gives the status:

1. rule 1 (`BadArgument`, then the status of `p`);
2. unknown code;
3. `SetKey`, `SetName`: `text` null with `text_len > 0` → `BadArgument`; then the byte check.
   `ch`, `index`, `a`, `b`, `c` are ignored by these two;
4. `ch ≥ 3`;
5. `SetEnabled`: its argument; it ends here (candidate, validation);
6. disabled channel;
7. the **mode** of the channel (`BadMode`), where the table names one. `SetMode`: `a > 2`, then
   "same mode: no change", then the conversion's own refusals in the order written;
8. the **arguments**: an index outside its range (`BadArgument`) before a type or count outside
   its range (`BadRuns`); for the other operations the refusals in the order of the table;
9. pool room (rule 3);
10. `validateProfile` of the candidate;
11. the editor minimum (`PaintLevel`, `EdgeMove`).

| Op | Arguments | Candidate, and refusals before validation |
|---|---|---|
| `SetEnabled` | `a` 0/1 (else `BadArgument`) | **`a` equal to the present state: no change, `Ok`.** Enable: the channel becomes symmetric, Hall, polarity normal, not inverted, phase 0, duty 1/2, teeth 60 (CKP) or 1 (cam). Disable: its pool words are removed (higher channels' words move down, the tail is zeroed) and the channel is zeroed. Disabling the last channel fails validation: `NoChannel` |
| `SetMode` | `a` = mode (> 2 → `BadMode`) | Same mode: no change. symmetric → missing: one run `t × teeth` (teeth > 16383 → `BadRuns`); needs 1 word (rule 3). missing → symmetric: **only when every run is `t`**, else `BadMode`; runs removed. symmetric or missing → windows: `domainEdges` of the channel become its edges, `initial_high` its level at unit 65535; teeth and duty become 0; phase, invert, sensor type and polarity kept; needs (edges − runs) words (rule 3): the run words the conversion frees count as room. windows → symmetric or missing: `BadMode` |
| `SetTeeth` | `a` (> 65535 → `BadTeeth`) | symmetric only; other modes `BadMode` |
| `SetDuty` | `a` = num, `b` = den (> 255 → `BadDuty`) | symmetric, missing; windows `BadMode` |
| `SetPhase` | `a` (> 65535 → `BadArgument`) | any mode |
| `SetInvert` | `a` 0/1 (else `BadArgument`) | any mode |
| `SetSensor` | `a` = type, `b` = polarity (> 255 → `BadSensor`) | any mode |
| `RunInsert` | `index` 0…`word_count`, `a` = type 0…2, `b` = count 1…16383 (index outside → `BadArgument`; type or count outside → `BadRuns`) | missing only (else `BadMode`). Needs 1 word (rule 3). Inserted before `index`; `teeth += b` |
| `RunSet` | as `RunInsert`, `index` < `word_count` | replaces the run; `teeth` follows |
| `RunDelete` | `index` < `word_count` | removes the run; `teeth` follows; the last run cannot go: `teeth` becomes 0 and validation returns **`BadTeeth`** (G1a: plan 18 wrote `BadRuns`; `validateProfile` checks the tooth count first) |
| `PaintLevel` | `a` = start, `b` = end, `0 ≤ a < b ≤ 65536`, `c` = level 0/1 (else `BadArgument`) | windows only (else `BadMode`). New domain level `W'(u) = c` for `a ≤ u < b`, `W(u)` elsewhere. Stored in normal form: edges = every `u` with `W'(u) ≠ W'(u − 1 mod 65536)`, ascending; `initial_high = W'(65535)`. The edge count of the result is computed first (rule 3). Then the **editor minimum** |
| `EdgeMove` | `index` < `word_count`, `a` ≤ 65535 (else `BadArgument`) | windows only. `edge[index] = a`; an edge cannot reach or pass a neighbour (`BadEdges` from validation). Then the **editor minimum** |
| `SetKey` | `text`, `text_len` | `checkKeyBytes` → `BadKey`; written zero-padded |
| `SetName` | `text`, `text_len` | `checkTextBytes` → `BadText`; written zero-padded |

In `missing` mode `teeth` is always the sum of the run counts; it never exceeds 32,767 in a
candidate (a valid channel has at most 16,384 teeth and one run adds at most 16,383).

**Editor minimum.** After `PaintLevel` or `EdgeMove` built a valid candidate: if
`windowsTooFine(candidate, ch)` (section 3) → `TooFine`, `p` unchanged. With it, every window and
gap the editor produces is at least 2 units wide in the compiled cycle, so no drawn tooth vanishes
and no VR pulse is refused. A loaded profile that is finer stays loaded; a paint on that channel
is refused until the paint removes the fine part. `SetMode` does not apply the minimum: the
spacing of a parametric channel is already at least 4 units (crank) or 2 units (cam).

**What the conversion to windows keeps.** The channel-domain level function is kept exactly. The
compiled events are identical when the channel's domain is the cycle (every cam; the crank when
no cam is enabled). For a crank in a 720° cycle each event angle differs by at most 1 unit; count
and states are equal. (`reference_edit.py --selfcheck` checks this on 25 channels.)

## 2. `core/sig_edit/Session.h`

```cpp
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sig_edit/Ops.h"
namespace sig::edit {
struct Session {
  Profile  work;       // the profile being edited: always valid
  Profile  scratch;    // candidate storage
  Profile* hist;       // caller storage for `cap` snapshots
  uint16_t cap;        // >= 2
  uint16_t first;      // ring index of the oldest snapshot
  uint16_t count;      // snapshots held, 1..cap
  uint16_t pos;        // current snapshot, 0..count-1, counted from `first`
  uint32_t revision;   // +1 whenever `work` changes
};
Status sessionInit(Session* s, Profile* hist, uint16_t cap) noexcept;
Status sessionLoad(Session* s, const Profile& p) noexcept;
Status sessionDo(Session* s, const Op& op) noexcept;
bool   sessionUndo(Session* s) noexcept;
bool   sessionRedo(Session* s) noexcept;
bool   sessionCanUndo(const Session& s) noexcept;
bool   sessionCanRedo(const Session& s) noexcept;
}  // namespace sig::edit
```

- `sessionInit`: null pointer or `cap < 2` → `BadArgument`, nothing touched. Else `work` = the
  default profile, one snapshot, `revision` = 1.
- `sessionLoad`: `validateProfile(p)` not Ok → that status, session unchanged. Else `work = p`,
  the history is this one snapshot, `revision + 1`. New and Open are not undoable.
- `sessionDo`: `apply(work, op, scratch)`. Not Ok → nothing changes. Ok and `work` equal to the
  current snapshot → nothing changes. Else: snapshots after `pos` are dropped; if `count == cap`
  the oldest is dropped; the new state is appended; `revision + 1`.
- `sessionUndo` / `sessionRedo`: false at the end of the history; else `work` = that snapshot,
  `revision + 1`. At all times `work` is `profilesEqual` to snapshot `pos`.
- **(G1a)** A null `Session*` gives `BadArgument` (status functions) or `false`.

## 3. `core/sig_edit/View.h` and `Tool.h`

```cpp
// core/sig_edit/View.h
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig::edit {
enum class Snap : uint8_t { Free = 0, DegHalf = 1, Deg1 = 2, Deg5 = 3 };
uint16_t domainDegrees(uint8_t ch) noexcept;                        // 360 (ch 0), 720 (other ch < kChannels), 0 otherwise
uint32_t snapUnits(uint8_t ch, uint32_t raw, Snap mode) noexcept;   // 0..65536
uint32_t unitsFromMilliDeg(uint8_t ch, uint32_t mdeg) noexcept;     // 0..65536
uint32_t milliDegFromUnits(uint8_t ch, uint32_t units) noexcept;
Status   domainEdges(const Profile& p, uint8_t ch, uint16_t* out, size_t cap,
                     size_t* count, bool* initial_high) noexcept;
int32_t  hitEdge(const Profile& p, uint8_t ch, uint32_t raw, uint32_t tolerance) noexcept;   // -1: none
bool     windowsTooFine(const Profile& p, uint8_t ch) noexcept;
Status   vrCheck(const Profile& p, EdgeEvent* work, size_t cap) noexcept;
}  // namespace sig::edit
```

```cpp
// core/sig_edit/Tool.h
#pragma once
#include <stdint.h>
#include "sig_edit/Session.h"
#include "sig_edit/View.h"
namespace sig::edit {
enum class ToolId : uint8_t { PaintHigh = 0, PaintLow = 1, MoveEdge = 2 };
Status sessionDrag(Session* s, ToolId tool, Snap snap, uint8_t ch,
                   uint32_t raw_down, uint32_t raw_up, uint32_t tolerance) noexcept;
}  // namespace sig::edit
```

- Degrees are crank degrees; `D = domainDegrees(ch)`. Every product is formed in `uint64_t`.
- `snapUnits`: `raw` above 65536 is taken as 65536. `Free`, an unknown mode or `D == 0`: `raw`.
  Else `div` = `2·D` (DegHalf), `D` (Deg1), `D/5` (Deg5); `k = (raw·div + 32768) div 65536`;
  result 65536 if `k == div`, else `bamOfFraction(k, div)`.
- `unitsFromMilliDeg`: `D == 0` → 0; `mdeg` above `D·1000` is taken as `D·1000`;
  `(uint64(mdeg)·65536 + D·500) div (D·1000)`. `milliDegFromUnits`:
  `(uint64(units)·D·1000 + 32768) div 65536`, `units` capped at 65536.
- `domainEdges`: the windows form of the channel's domain level function **without phase and
  invert** (signal model 6.5: sub-slot `s` of `M = teeth·den` spans
  `[bamOfFraction(s, M), bamOfFraction(s+1, M))`, the last one ends at 65536; neighbouring HIGH
  sub-slots merge). Null pointer, `ch ≥ 3` or a disabled channel → `BadArgument`. `*count` is
  always the true number of edges (at most 32,768); `cap < *count` → `TooManyEvents`. It never
  writes beyond `out[cap)`. For a windows channel the result is its own edges and `initial_high`.
- `hitEdge`: windows channel only, else −1. The edge with the smallest `|edge − raw|` not above
  `tolerance`; a tie gives the lower index. **(G1a)** The distance is the plain difference of the
  two numbers, not a distance around the cycle; `raw` and `tolerance` may be any `uint32_t`.
- `windowsTooFine`: true iff `ch` is an enabled windows channel with at least two edges and some
  neighbouring pair, the pair `edge[last]` → `edge[0] + 65536` included, is closer than
  `kMinWindowUnitsCkp` (ch 0) or `kMinWindowUnitsCmp`.
- `vrCheck`: compiles `p` into `work` with `{vr_ckp}` if CKP is enabled, then `{vr_cam = 1}` if
  CMP1 is enabled, then `{vr_cam = 2}` if CMP2 is enabled; returns the first status that is not
  `Ok`, else `Ok`. `work` is unspecified afterwards.
- `sessionDrag`: null, `ch ≥ 3`, `tool > 2`, `snap > 3`, `raw_down` or `raw_up` above 65536 →
  `BadArgument`. Paint tools: `lo`, `hi` = the smaller and larger of the two snapped values;
  `lo == hi` → `Ok`, nothing happens; else `sessionDo(PaintLevel{ch, lo, hi, level})`.
  `MoveEdge`: `i = hitEdge(work, ch, raw_down, tolerance)`; none → `Ok`, nothing happens; else
  `sessionDo(EdgeMove{ch, i, min(snapped up, 65535)})`.
- **(G1a)** Consequences the fixtures pin: a paint drag of length 0 returns `Ok` even on a
  disabled channel; `MoveEdge` on a channel that is not windows returns `Ok`; `raw_down` is not
  snapped for `MoveEdge`.

## 4. WASM surface — `wasm_abi.json`, `adapters/wasm/siggen_core.cpp`

`abi_version` 1; `imports` = `[]`; **40** exported functions with `uint32_t` / `int32_t`
arguments and results. The adapter holds the only state: one `Session`, 33 snapshots, the
buffers. It includes core headers and `stdint.h`, `stddef.h`, `string.h` only, has no `#if`, and
also builds natively.

| Group | Functions | Before the first `sg_new` |
|---|---|---|
| Stateless: always answer | `sg_abi_version()` = 1; `sg_channels()` = 3; `sg_io_ptr()`, `sg_io_cap()` (65,536); `sg_status_name(status)` (address of a NUL-terminated name); `sg_domain_deg(ch)`; `sg_snap(ch, raw, snap)`; `sg_units_from_mdeg(ch, mdeg)`; `sg_mdeg_from_units(ch, units)`; `sg_edges_ptr()`; `sg_events_ptr()` | same as after |
| Session start | `sg_new()` → `sessionInit` | — |
| Status results | `sg_load_json(len)`, `sg_load_record(len)` (parse `io[0, len)`, then `sessionLoad`); `sg_save_json()`, `sg_save_record()` (bytes in `io[0, sg_out_len())`); `sg_op(code, ch, index, a, b, c, text_len)` (text = `io[0, text_len)`); `sg_drag(tool, snap, ch, raw_down, raw_up, tolerance)`; `sg_domain_edges(ch)`; `sg_compile()`; `sg_vr_check()` | `BadArgument` |
| 0 / 1 and counters | `sg_undo()`, `sg_redo()`, `sg_can_undo()`, `sg_can_redo()`, `sg_revision()`, `sg_cycle_deg()`, `sg_out_len()`, `sg_text_get(which)` (0 key, 1 name, 2 tags → `io`, returns the length), `sg_edges_count()`, `sg_edges_initial()`, `sg_events_count()`, `sg_events_crc()`, `sg_min_gap()`, `sg_fine_mask()` | 0 |
| Values, −1 = none | `sg_ch_get(ch, field)` (0 enabled, 1 mode, 2 sensor type, 3 polarity, 4 invert, 5 initial_high, 6 phase, 7 teeth, 8 duty_num, 9 duty_den, 10 word_count); `sg_run_type(ch, i)`, `sg_run_count(ch, i)`, `sg_edge(ch, i)`; `sg_hit_edge(ch, raw, tol)` | −1 |

**Argument ranges (checked before any narrowing).** `code`, `ch`, `tool`, `snap`, `field`,
`which` above 255, `index` or `i` above 65535, `text_len` above 65535 → `BadArgument` (status
functions) or −1 / 0. `sg_load_json`: `len > kMaxProfileJsonInput` → `JsonTooLong`.
`sg_load_record`: `len > sg_io_cap()` → `RecTooLong`. Neither reads `io` in that case.

**Loader rule (page and Node, one module `studio/src/core.js`).** Before copying into `io` the
loader compares the byte length with `sg_io_cap()`. When the data is longer it copies **nothing**
and still passes the true length, so the module refuses on the length and the page shows the
module's status. Nothing else writes linear memory from JavaScript.

`sg_compile` runs `vrCheck` first (its status is what `sg_vr_check()` returns), then
`compileProfile` with default options, whose events stay in the buffer. The event buffer holds
163,840 events, the largest `compileWorkBound` with one VR pair, so no compile fails for room.
`sg_fine_mask()`: bit `ch` set iff `windowsTooFine(work, ch)`.

**Details (G1a).** The fixtures (`pre`, `range`, and every other section through the module) pin
each line.

- The module exports `memory` and may export `_initialize`; the loader calls `_initialize` once
  when it is present. Results are declared `u32` or `i32` in `wasm_abi.json`; the loader reads a
  `u32` result with `>>> 0`.
- `sg_new()` returns the status of `sessionInit` (`Ok`). It may be called again: it starts over
  (default profile, one snapshot, `revision` 1) and clears every result named below.
- Before the first `sg_new` the "before" column wins over every other rule, the length rules of
  `sg_load_json` and `sg_load_record` included. No call before `sg_new` changes state.
- Stateless functions never refuse: a `ch` above 255 is a channel that does not exist
  (`sg_domain_deg` 0, `sg_snap` the capped `raw`, the two conversions 0); a `snap` above 255 is an
  unknown mode (the capped `raw`); `sg_status_name` of a value above 255, or of a value that is
  no status, is the address of `Unknown`.
- `sg_load_json(len)`: `profileFromJson(io, len, &tmp)`, then `sessionLoad(tmp)`.
  `sg_load_record(len)`: `decodeProfile(io, len, &tmp)`, then `sessionLoad(tmp)`. A refused load
  changes nothing.
- `sg_save_json()` / `sg_save_record()`: the canonical text / the record of `work` in
  `io[0, sg_out_len())`. `sg_out_len()` is the length written by the last successful save, 0
  before one and after a refused one.
- `sg_op`: the range rule, then `sessionDo`. `sg_drag`: the range rule, then `sessionDrag`.
- `sg_text_get(which)`: copies the bytes into `io` and returns their number; `which > 2` → 0,
  `io` untouched. It does not change `sg_out_len()`.
- `sg_domain_edges(ch)`: `domainEdges(work, ch, …)` into the edge buffer (32,768 `uint16_t`,
  little-endian, at `sg_edges_ptr()`). `sg_edges_count()` and `sg_edges_initial()` are the
  results of the last call that returned `Ok`; a refused call sets both to 0.
- `sg_compile()` returns the status of `compileProfile`. Events are 4 bytes each at
  `sg_events_ptr()`: angle (little-endian `uint16_t`), state, 0. `sg_events_count()`: their
  number. `sg_events_crc()`: CRC-32 (`sig::crc32`) over those `4 · count` bytes.
  `sg_min_gap()`: with two or more events the smallest distance between neighbouring event
  angles, the pair last → first + 65536 included; with one event 65536. The three are the values
  of the last `sg_compile()` and 0 before it. They are not updated by an edit: the page compiles
  after every action.
- `sg_vr_check()`: the `vrCheck` status of the last `sg_compile()`; `BadArgument` until the
  first one after `sg_new`.
- `sg_cycle_deg()` (360 or 720), `sg_fine_mask()`, `sg_revision()`, `sg_can_undo()`,
  `sg_can_redo()` describe `work` now.
- `sg_ch_get(ch, field)`: `ch ≥ 3` or `field > 10` → −1. Disabled channel: field 0 → 0, every
  other field → −1. `sg_run_type` / `sg_run_count`: −1 unless the channel is enabled, `missing`
  and `i < word_count`. `sg_edge`: −1 unless the channel is enabled, `windows` and
  `i < word_count`. `sg_hit_edge(ch, raw, tol)`: `hitEdge(work, …)`.

**Build (`tools/wasm/build.sh`), pinned.** `em++` of the version in
`tools/wasm/EMSCRIPTEN_VERSION` (`7.0.5`), at `${EMSDK:-$HOME/emsdk}/upstream/emscripten/em++`:

```
em++ -std=c++17 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -Icore \
  adapters/wasm/siggen_core.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp \
  core/sig_codec/Record.cpp core/sig_codec/ProfileJson.cpp core/sig_compile/Events.cpp \
  core/sig_compile/Compile.cpp core/sig_edit/Ops.cpp core/sig_edit/Session.cpp \
  core/sig_edit/View.cpp core/sig_edit/Tool.cpp \
  --no-entry -sSTANDALONE_WASM=1 -sINITIAL_MEMORY=2097152 -sSTACK_SIZE=65536 \
  -sALLOW_MEMORY_GROWTH=0 -sEXPORTED_FUNCTIONS=<_name list derived from wasm_abi.json> \
  -o studio/wasm/siggen_core.wasm
```

`studio/wasm/siggen_core.inputs.sha256` holds two lines: `inputs <hash>` and `wasm <sha256 of the module>`.

| Call | Behaviour | Exit |
|---|---|---|
| `build.sh` | builds, writes the module and the two hash lines; last line `WASM built sha256=… bytes=…` | 0; `em++` missing 3; wrong version 4 |
| `build.sh --verify`, pinned `em++` present | both hash lines must match and a rebuild in a temporary directory must be byte-equal; last line `WASM rebuilt sha256=… bytes=…` | 0; else `WASM stale: …`, 1 |
| `build.sh --verify`, no pinned `em++` | both hash lines must match; last line `WASM committed sha256=… bytes=…` | 10; stale 1 |

Input hash = SHA-256 over `<path>\n<sha256>\n` for, in `LC_ALL=C` order:
`tools/wasm/EMSCRIPTEN_VERSION`, `tools/wasm/build.sh`, `contracts/editor/wasm_abi.json`,
`adapters/wasm/*`, every `.h` and `.cpp` under `core/sig_model`, `core/sig_codec`,
`core/sig_compile`, `core/sig_edit`. `.gitattributes` gives these paths, `*.mjs` and
`contracts/editor/**` `text eol=lf`, and the module `binary`.

`tools/wasm/run_fixtures.mjs` runs every section of both fixture files through the module (how:
`contracts/fixtures/edit_ops/README.md`, `contracts/fixtures/profile_json/README.md`). A row
fails on **any** difference: status, resulting record, value, event count, `events_crc`, `vr`,
`fine`. Last line
`wasm-fixtures: ops=<n> drags=<n> sessions=<n> views=<n> surface=<n> json=<n> failures=<n>`
(`surface` = `pre` + `range` rows, `json` = `golden` + `accept` + `reject` rows); exit 1 on any
failure.

## 5. Studio page — control ids and view numbers

Each id below is a `data-testid`, written in the page as a quoted string. In the list `{c}` is
the channel number and `{i}` the row number.

<!-- control-ids:begin -->
`status`, `summary`, `btn-new`, `btn-open`, `file-input`, `btn-save`, `btn-undo`, `btn-redo`,
`key`, `name`, `tool-paint-high`, `tool-paint-low`, `tool-move-edge`, `snap`, `preview`,
`lane-{c}`, `ch{c}-enabled`, `ch{c}-mode`, `ch{c}-teeth`, `ch{c}-duty-num`, `ch{c}-duty-den`,
`ch{c}-phase`, `ch{c}-invert`, `ch{c}-sensor`, `ch{c}-polarity`, `ch{c}-run-add`,
`ch{c}-run-{i}-type`, `ch{c}-run-{i}-count`, `ch{c}-run-{i}-del`, `ch{c}-paint-from`,
`ch{c}-paint-to`, `ch{c}-paint-high`, `ch{c}-paint-low`, `ch{c}-edges`
<!-- control-ids:end -->

- `status`: the text of `sg_status_name` for the last action (`Ok` or the refusal).
- `summary`: `cycle=<deg> events=<n> crc=<8 hex digits> mingap=<units> vr=<status name> fine=<mask>`,
  all from the module after `sg_compile`. It is marked as a warning when `sg_vr_check()` or
  `sg_fine_mask()` is not 0. **(G1a)** `crc` is lower-case hexadecimal, zero-padded; the other
  numbers are decimal; the fixture member `summary` of a `golden` row is the exact text.
- The number of lanes and panels is `sg_channels()`. A field commits on `change` (one
  operation). After every action the page re-reads every shown value from the module.
- Scripts: `index.html` loads `./src/main.js` as a module and holds no inline script or handler.
- Each `lane-{c}` plot area is **exactly 1024 CSS px wide** (viewport ≥ 1280 px). The only unit
  arithmetic, in `studio/src/view.js`: `raw = round((clientX − left) · 65536 / width)` clamped to
  0…65536; `tolerance = round(6 · 65536 / width)`.
- Degree fields: the typed decimal becomes milli-degrees → `sg_units_from_mdeg`; shown values
  come from `sg_mdeg_from_units`.
- Open: `file-input` bytes → loader rule of section 4 → `sg_load_json`. Save: `sg_save_json` → a
  download named `<key>.profile.json`. Ctrl+Z / Ctrl+Y = undo / redo.
- Server: `npm --prefix studio start` → `http://127.0.0.1:8018` (`STUDIO_PORT` overrides).

**One control, one operation (G1a).** Each commit sends exactly one `sg_op`; a value the control
does not hold is read from the module first.

| Control | Operation |
|---|---|
| `key`, `name` | `SetKey`, `SetName` with the field's UTF-8 bytes |
| `ch{c}-enabled`, `-mode`, `-teeth`, `-invert` | `SetEnabled{a}`, `SetMode{a}`, `SetTeeth{a}`, `SetInvert{a}` |
| `ch{c}-duty-num`, `-duty-den` | `SetDuty{num, den}`, the other half from `sg_ch_get` |
| `ch{c}-sensor`, `-polarity` | `SetSensor{type, polarity}`, the other half from `sg_ch_get` |
| `ch{c}-phase` | `SetPhase{sg_units_from_mdeg(c, typed)}` |
| `ch{c}-run-add` | `RunInsert{index = word_count, a = 0 (t), b = 1}` |
| `ch{c}-run-{i}-type`, `-count` | `RunSet{i, type, count}`, the other half from `sg_run_type` / `sg_run_count` |
| `ch{c}-run-{i}-del` | `RunDelete{i}` |
| `ch{c}-paint-high`, `-paint-low` (buttons) | `PaintLevel{a, b, level}` with `a`, `b` = `sg_units_from_mdeg` of `ch{c}-paint-from`, `-paint-to`; the two fields send nothing by themselves |
| `ch{c}-edges` | read-only list of the channel's edges in degrees |
| `lane-{c}` drag | `sg_drag(tool, snap, c, raw_down, raw_up, tolerance)` |
| `btn-new` | `sg_new()` |

## 6. Reference and fixtures

`reference_edit.py` is the executable form of sections 1 to 4 and of the JSON contract. It loads
`contracts/signal_model/reference_model.py` for validation, level functions, the compiler and
the record codec, computes `PaintLevel` and `domainEdges` by brute force on 65,536-entry level
arrays, and reads JSON with its own strict tokenizer.

```
python3 -I -S contracts/editor/reference_edit.py --selfcheck
python3 -I -S contracts/editor/reference_edit.py --check-fixtures
python3 -I -S contracts/editor/reference_edit.py --write
```

`--check-fixtures` is the loop C entry `test_edit_reference`. `--write` is the only way the
fixtures are produced. If a C++ or module result disagrees with a fixture: stop and report; do
not edit the fixture, the reference or the expected value.

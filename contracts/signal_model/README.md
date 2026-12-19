# Signal model contract v1
Verbatim extract of _1.Plans/13.Phase3-Signal-Core_plan.md, sections 6.1 to 6.7. A change is a contract change (skill architecture-contracts).

### 6.1 `core/sig_model/Status.h`

```cpp
#pragma once
#include <stdint.h>
namespace sig {
enum class Status : uint8_t {
  Ok = 0,
  BadArgument = 1,       // null pointer, zero capacity, count or option out of range
  BadTable = 2,          // a table byte has a bit outside 0x07
  TooManyEvents = 3,     // caller's buffer too small (D24)
  BadEvents = 4,         // an event list violates EV1-EV6
  NoChannel = 10, BadKey = 11, BadText = 12, BadMode = 13, BadSensor = 14, BadTeeth = 15,
  BadDuty = 16, TooFine = 17, BadRuns = 18, BadEdges = 19, PoolOverflow = 20, NotCanonical = 21,
  VrToothTooNarrow = 30,
  VrOverlap = 31,        // reserved: v1 never returns it (section 6.7)
  RecTooShort = 40, RecBadMagic = 41, RecBadVersion = 42, RecBadCrc = 43, RecBadLayout = 44,
  RecTooLong = 45,
  JsonSyntax = 50,       // the text is not one well-formed JSON value (contracts/profile_json, J3)
  JsonShape = 51,        // well-formed JSON, but a member is unknown, missing, repeated, or of the wrong type or range
  JsonVersion = 52,      // JSON: "format" is not "siggen.profile" or "version" is not 1
  JsonTooLong = 53,      // JSON input longer than kMaxProfileJsonInput
};
inline const char* statusName(Status s) noexcept;   // the enumerator's name; "Unknown" otherwise
}
```

### 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`)

```cpp
// Angle.h
namespace sig {
using Bam = uint16_t;                         // one unit = cycle / 65,536
constexpr uint32_t kBamPerCycle  = 65536u;
constexpr Bam      kBamHalfCycle = 0x8000u;
// Binary angle of the fraction num/den of a cycle: round half up, modulo one cycle. den == 0 -> 0.
constexpr Bam bamOfFraction(uint32_t num, uint32_t den) noexcept {
  return den == 0 ? Bam(0)
                  : Bam(((uint64_t(num) * 2u * kBamPerCycle) + den) / (uint64_t(den) * 2u));
}
}
// EdgeEvent.h
namespace sig {
struct EdgeEvent { uint16_t angle; uint8_t state; uint8_t rsvd; };   // 4 bytes
static_assert(sizeof(EdgeEvent) == 4 && alignof(EdgeEvent) == 2, "EdgeEvent layout");
static_assert(std::is_trivially_copyable<EdgeEvent>::value, "EdgeEvent is a POD");
namespace line {
constexpr uint8_t kHallCkp = 0x01, kHallCmp1 = 0x02, kHallCmp2 = 0x04;
constexpr uint8_t kVrCkpPos = 0x08, kVrCkpNeg = 0x10, kVrCmpPos = 0x20, kVrCmpNeg = 0x40;
constexpr uint8_t kHallMask = 0x07, kVrMask = 0x78, kAllMask = 0x7F;
}
}
```

A cycle is 360° (no cam) or 720° of crank rotation. `state` is the value of all output lines from
`angle` (inclusive) until the next event's angle (exclusive), cyclically; the last event's state
holds through the wrap up to the first event. `state` bits 3–6 differ from the legacy table byte,
whose bit 3 was a reserved "knock" bit: table bytes are restricted to `0x07`.

**Normal form** (an event list of `n` entries is valid iff):

| Rule | Text |
|---|---|
| EV1 | `n ≥ 1` |
| EV2 | angles strictly increase |
| EV3 | `n == 1` ⇒ `angle == 0` |
| EV4 | `n ≥ 2` ⇒ every state differs from the state of the previous event, cyclically (first versus last) |
| EV5 | `state & 0x80 == 0` and `rsvd == 0` |
| EV6 | not both bits of a VR pair: `(state & 0x18) != 0x18` and `(state & 0x60) != 0x60` |

So a list is exactly the set of change points of a state function `S(θ)`, θ ∈ [0, 65536): an
event exists at θ iff `S(θ) ≠ S(θ − 1 mod 65536)`; if `S` is constant the list is `{0, S(0)}`.
Every function below that returns events returns this unique list.

Angle vectors (all must hold; `(num, den) → value`): (0,120)→0, (1,120)→546, (60,120)→32768,
(119,120)→64990, (120,120)→0, (1,3)→21845, (2,3)→43691, (1,7)→9362, (3,14)→14043,
(5,14)→23406, (13,14)→60855, (1,9)→7282, (1,240)→273, (7,240)→1911, (1,1080)→61,
(539,1080)→32707, (1,2)→32768, (1,65536)→1, (1,131072)→1.

### 6.3 Event-list functions (`core/sig_compile/Events.h`)

```cpp
namespace sig {
Status   checkEvents(const EdgeEvent* ev, size_t n) noexcept;              // Ok or BadEvents (BadArgument: null)
uint8_t  stateAt(const EdgeEvent* ev, size_t n, Bam angle) noexcept;       // valid list assumed; n == 0 -> 0; O(log n)
uint32_t minEventGap(const EdgeEvent* ev, size_t n) noexcept;              // smallest cyclic spacing; 65536 if n <= 1
Status   tableToEvents(const uint8_t* table, uint32_t slot_count,
                       EdgeEvent* out, size_t cap, size_t* count) noexcept;
Status   eventsToTable(const EdgeEvent* ev, size_t n,
                       uint32_t slot_count, uint8_t* table_out) noexcept;  // writes slot_count bytes
Status   shiftLines(EdgeEvent* ev, size_t n, size_t cap,
                    uint8_t line_mask, Bam delta, size_t* count) noexcept; // in place
enum class VrPair : uint8_t { Ckp = 0, Cmp = 1 };
struct VrSpec { uint8_t src_line; bool src_inverted; VrPair pair; VrPolarity polarity; };
Status   addVrLines(EdgeEvent* ev, size_t n, size_t cap,
                    const VrSpec& spec, size_t* count) noexcept;           // in place, §6.7
}
```

| Function | Semantics |
|---|---|
| `stateAt` | state of the last event with `angle ≤ θ`; if none, the state of the last event |
| `tableToEvents` | `slot_count` 1…32768 else `BadArgument`; a byte with a bit outside `0x07` → `BadTable`. Slot `i` starts at `bamOfFraction(i, slot_count)`. Event at slot `i` iff `table[i] ≠ table[(i − 1) mod N]`; none → `{0, table[0]}`. More events than `cap` → `TooManyEvents` |
| `eventsToTable` | `slot_count` 1…32768; list must pass `checkEvents` (else `BadEvents`). `table_out[j] = stateAt(bamOfFraction(2j + 1, 2·slot_count))` — the slot centre; all seven bits are written. An edge strictly inside a slot therefore takes effect in that slot iff it lies at or before the centre (raster vectors, §6.9). Runs in O(slot_count + n) |
| `shiftLines` | new state: `S'(θ) = (S(θ) & ~mask) | (S(θ − delta) & mask)`. The first failing check wins, whatever `delta` is: (1) `ev` or `count` null → `BadArgument`; (2) `line_mask` has a bit outside `0x7F`, or holds **exactly one line of a VR pair** — `line_mask & 0x18` is `0x08` or `0x10`, or `line_mask & 0x60` is `0x20` or `0x40` → `BadArgument`: the two pins of a pair are shifted together or not at all (I6); (3) the list does not pass `checkEvents` → `BadEvents`; (4) `cap < n` → `BadArgument`; (5) too little room for the result → `TooManyEvents` (D24: never when `cap ≥` Σ over events of the number of lines that change at that event, cyclic). On every status other than `Ok` the list is unchanged and `*count` is 0. On `Ok` the result is in normal form and passes `checkEvents` (I5), EV6 included: both bits of a pair come from the same input state. `delta == 0` or `mask == 0` returns the list unchanged, after the checks |
| `minEventGap` | minimum over consecutive events (cyclic) of `(angle[i] − angle[i−1]) mod 65536` |

Reference values: `minEventGap` of the events of `dizzy_four_cylinder` 16384, `sixty_minus_two`
546, `optispark_lt1` 91, `audi_135_with_cam` 60, `dizzy_four_trigger_return` 29127.

`shiftLines` may move a VR pair without its source Hall line, or the Hall line without the pair:
the pulse then no longer sits on the tooth of that list, and I15 describes only what `addVrLines`
and `compileProfile` return and lists that were shifted with the pair and its source line together.
Vectors: §6.9 (shift vectors).

### 6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)

```cpp
namespace sig {
constexpr int    kChannels     = 3;       // 0 = CKP (domain 360°), 1 = CMP1, 2 = CMP2 (domain 720°)
constexpr size_t kMaxTextLen   = 63;      // key, name, tags: bytes, excluding the terminator
constexpr size_t kMaxPoolWords = 512;
enum class Mode       : uint8_t { Symmetric = 0, Missing = 1, Windows = 2 };
enum class SensorType : uint8_t { Hall = 0, Vr = 1, Optical = 2 };
enum class VrPolarity : uint8_t { Normal = 0, Inverted = 1 };
enum class ToothRef   : uint8_t { Centre = 0 };   // 1, 2, 3 are reserved in v1: BadSensor (D13)
enum class RunType    : uint8_t { Teeth = 0, Missing = 1, High = 2 };       // DSL letters t, m, h
struct Sensor  { SensorType type; VrPolarity polarity; ToothRef ref; };
struct Channel {
  bool     enabled;
  Mode     mode;
  Sensor   sensor;
  bool     invert;         // Hall line level inverted (the profile's invert mask)
  bool     initial_high;   // windows only: level just before angle 0
  uint16_t phase;          // channel-domain binary angle; positive = later
  uint16_t teeth;          // symmetric, missing: tooth positions per channel domain
  uint8_t  duty_num, duty_den;
  uint16_t word_count;     // missing: runs; windows: edges; symmetric: 0
};
struct Profile {
  char     key[kMaxTextLen + 1];    // NUL-terminated, 1..63 of [A-Za-z0-9_]
  char     name[kMaxTextLen + 1];   // NUL-terminated UTF-8 display name, 0..63 bytes
  char     tags[kMaxTextLen + 1];   // NUL-terminated UTF-8, 0..63 bytes; content defined in Phase 5
  Channel  ch[kChannels];
  uint16_t pool[kMaxPoolWords];     // channel 0's words, then channel 1's, then channel 2's
};
static_assert(std::is_trivially_copyable<Profile>::value, "Profile is a POD");
static_assert(sizeof(Profile) <= 1280, "Profile size budget");
constexpr uint16_t makeRun(RunType t, uint16_t count) noexcept;   // (type << 14) | count, count 1..16383
constexpr uint8_t  runTypeBits(uint16_t w) noexcept;              // w >> 14; 3 is invalid
constexpr uint16_t runCount(uint16_t w) noexcept;                 // w & 0x3FFF
const uint16_t* channelWords(const Profile& p, int ch) noexcept;  // pool + sum of lower channels' word_count
uint16_t*       channelWords(Profile& p, int ch) noexcept;
uint16_t        cycleDegrees(const Profile& p) noexcept;          // 720 if CMP1 or CMP2 enabled, else 360
bool            utf8WellFormed(const uint8_t* s, size_t len) noexcept;   // table below
Status          checkKeyBytes(const uint8_t* s, size_t len) noexcept;    // Ok or BadKey
Status          checkTextBytes(const uint8_t* s, size_t len) noexcept;   // Ok or BadText
Status          validateProfile(const Profile& p) noexcept;
bool            profilesEqual(const Profile& a, const Profile& b) noexcept;   // field by field; never memcmp two Profiles
}
```

A zero-filled `Profile` is "nothing enabled" (invalid: `BadKey`). A `Profile` is about 1.27 KB:
keep it static or in PSRAM, not on a small task stack.

**One in-memory form (I17, D34, D35).** A valid `Profile` has exactly one content for every byte
that is not struct padding: in `key`, `name` and `tags` every byte after the terminator is zero,
and every pool word from the used count (the sum of `word_count` over the enabled channels) up to
index 511 is zero. Anything else is `NotCanonical`. So a profile is built in zero-filled storage
(`Profile p{}` or `memset`), and storage that held another profile is cleared before it is used
again. `decodeProfile` always returns this form.

The padding inside `Channel` cannot be checked and cannot be relied on (a struct copy need not
preserve it). Two profiles are therefore compared with `profilesEqual`, never with `memcmp`. It
returns true iff all 64 bytes of `key`, of `name` and of `tags` are equal, every named field of
every `Channel` is equal (`enabled`, `mode`, `sensor.type`, `sensor.polarity`, `sensor.ref`,
`invert`, `initial_high`, `phase`, `teeth`, `duty_num`, `duty_den`, `word_count`) and all 512 pool
words are equal. It reads no padding and is defined for any two profiles, valid or not. For
valid profiles `profilesEqual(a, b)` holds iff `encodeProfile` gives the same bytes for both, and
the profile decoded from `encodeProfile(p)` is `profilesEqual` to `p`.

**Text checks (D27).** They work on `len` bytes, wherever those are — a struct field or a
record — so the decoder can apply them before copying.

- `checkKeyBytes`: `len` 1…63 and every byte in `[A-Za-z0-9_]`, else `BadKey`.
- `checkTextBytes`: `len` ≤ 63; a byte `< 0x20` (NUL included) or `== 0x7F` → `BadText`; not
  `utf8WellFormed` → `BadText`.
- `utf8WellFormed`: the bytes are a sequence of the forms below (RFC 3629) and nothing else. A
  first byte `80…C1` or `F5…FF`, a wrong or missing following byte, and a sequence cut off by
  the end are ill-formed. The empty string is well-formed.

| First byte | Following bytes | Code points |
|---|---|---|
| `00…7F` | — | U+0000…U+007F |
| `C2…DF` | `80…BF` | U+0080…U+07FF |
| `E0` | `A0…BF`, `80…BF` | U+0800…U+0FFF (no overlong form) |
| `E1…EC`, `EE…EF` | `80…BF`, `80…BF` | U+1000…U+CFFF, U+E000…U+FFFF |
| `ED` | `80…9F`, `80…BF` | U+D000…U+D7FF (no surrogate) |
| `F0` | `90…BF`, `80…BF`, `80…BF` | U+10000…U+3FFFF (no overlong form) |
| `F1…F3` | `80…BF`, `80…BF`, `80…BF` | U+40000…U+FFFFF |
| `F4` | `80…8F`, `80…BF`, `80…BF` | U+100000…U+10FFFF (nothing above) |

**`validateProfile` — the first failing check wins, in this order:**

1. `key`: no NUL within 64 bytes → `BadKey`; else `checkKeyBytes(key, strlen(key))`; then a
   non-zero byte after the terminator, up to the end of the 64-byte field → `NotCanonical`.
2. `name` completely, then `tags`: no NUL within 64 bytes → `BadText`; else `checkTextBytes`;
   then a non-zero byte after the terminator → `NotCanonical`.
3. No channel enabled → `NoChannel`.
4. For channel 0, 1, 2 in order:
   - disabled: any other field of the `Channel` non-zero → `NotCanonical`; next channel.
   - `mode > 2` → `BadMode`. `sensor.type > 2`, `polarity > 1` or `ref != 0` → `BadSensor`.
   - Symmetric / Missing: `initial_high` → `NotCanonical`; `teeth == 0` → `BadTeeth`;
     not `1 ≤ duty_num < duty_den` → `BadDuty`; `teeth × duty_den` > 16384 (CKP) or > 32768
     (CMP) → `TooFine`. Symmetric: `word_count != 0` → `NotCanonical`. Missing: `word_count`
     0 or > 255 → `BadRuns`; words so far + `word_count` > 512 → `PoolOverflow`; a run of type 3
     or count 0 → `BadRuns`; Σ counts ≠ `teeth` → `BadRuns`.
   - Windows: `teeth`, `duty_num` or `duty_den` non-zero → `NotCanonical`; `word_count` odd →
     `BadEdges`; words so far + `word_count` > 512 → `PoolOverflow`; edges not strictly
     increasing → `BadEdges`.
5. Pool: a non-zero word at an index from `used` to 511, where `used` is the sum of `word_count`
   over the enabled channels → `NotCanonical`.

### 6.5 Level functions — what each mode means

Per enabled channel `c`: its domain is 360° (CKP) or 720° (CMP); `R = 2` for CKP in a 720° cycle,
otherwise `R = 1`. Every angle is first an **exact** value `x` in the channel's own domain,
**phase included**, and becomes a cycle angle by **one** rounding (D3):

| `R` | Cycle angle(s) of the exact domain angle `x` |
|---|---|
| 1 | `round_half_up(x) mod 65536` |
| 2 | `round_half_up(x / 2) mod 32768`, and the same angle plus 32768 |

| Mode | Tooth level `T_c(θ)` over the cycle |
|---|---|
| `symmetric(teeth T, num n, den d)` | `M = T·d` sub-slots per domain; boundary `s` is at `x = s·65536/M + phase`. In integers — `R = 1`: `B(s) = (bamOfFraction(s, M) + phase) mod 65536` for `s` = 0…M−1; `R = 2`: `B(s) = ((s·65536 + phase·M + M) div (2·M)) mod 65536` for `s` = 0…2M−1 (64-bit arithmetic). Sub-slot `s` is HIGH iff `(s mod d) < n`, over `[B(s), B(s+1))` cyclically (after the last index comes `B(0)`). Neighbouring boundaries are at least 2 units apart (`TooFine`) |
| `missing(T, n, d, runs)` | as symmetric, but position `p = (s div d) mod T` has the type of the run it falls in (runs are laid out in order from position 0): `t` → HIGH iff `(s mod d) < n`; `m` → LOW; `h` → HIGH for the whole position. Adjacent HIGH sub-slots merge: no edge between them, also across the wrap |
| `windows(initial_high, edges e₀<…<e_{E−1})` | domain level `W(u) = initial_high XOR parity(number of edges ≤ u)` for `u` in [0, 65536); with phase, `W_φ(u) = W((u − phase) mod 65536)`. `R = 1`: `T_c(θ) = W_φ(θ)`. `R = 2`: `T_c(θ) = W_φ(2θ mod 65536)` — the same thing as one toggle at `((e + phase + 1) >> 1) mod 32768` and one 32768 later for every edge, two toggles on the same angle cancelling. `E = 0` is a constant level |

Hall line `= T_c(θ) XOR invert`. A disabled channel's Hall line is 0. VR lines are 0 unless
requested (§6.6, §6.7).

What follows from this, and is tested:

- `R = 1`: phase is an exact rotation by `phase` units. `R = 2`: an even phase is an exact
  rotation by `phase / 2`; an odd phase can leave single edges one unit away from that, because
  the exact value is rounded once.
- `R = 2`, `phase = 0`: a parametric crank has its boundaries at `bamOfFraction(s, 2M)` — the
  angles `tableToEvents` gives the same wheel in a 720° table (F16 b).
- `R = 2`, windows: `[1000, 1001]` gives the one-unit tooth `[500, 501)` in each revolution;
  `[1001, 1002]` gives nothing (both edges round to 501).
- The same waveform always gives the same events (I16).

### 6.6 Profile compiler (`core/sig_compile/Compile.h`)

```cpp
namespace sig {
struct CompileOptions { bool vr_ckp = false; uint8_t vr_cam = 0; };   // vr_cam: 0 none, 1 = CMP1, 2 = CMP2
struct CompileInfo    { size_t count; uint16_t cycle_deg; };
size_t compileWorkBound(const Profile& p, const CompileOptions& opt) noexcept;
Status compileProfile(const Profile& p, const CompileOptions& opt,
                      EdgeEvent* out, size_t cap, CompileInfo* info) noexcept;
}
```

- `compileProfile` validates first (returns that status), `vr_cam > 2` → `BadArgument`. The
  result is the normal-form list of the state function built from §6.5, then
  `addVrLines` for CKP if `vr_ckp` and CKP is enabled (`src_inverted = ch[0].invert`, pair
  `Ckp`, polarity from `ch[0].sensor`), then the same for the selected cam if it is
  enabled (pair `Cmp`). A selected but disabled channel adds nothing.
- `compileWorkBound` = max(1, Σ over enabled channels of `R × base × k`) with `base` =
  symmetric `2·teeth`; missing `2·(Σ t-counts + number of h runs)`; windows `word_count`; and
  `k = 3` if that channel's VR pair is selected, else 1. For an invalid profile it returns 0.
- Guarantee (D24): succeeds for lack-of-room purposes whenever `cap ≥ compileWorkBound`;
  returns `TooManyEvents` whenever `cap <` the final count; the buffer content is unspecified
  after any failure and `info` is `{0, 0}`.
- `addVrLines` succeeds whenever `cap ≥ n + 4 × (teeth of the source line)`.

### 6.7 VR derivation (`addVrLines`)

A **tooth** is a maximal cyclic interval `[r, f)` on which `(state & src_line != 0) XOR
src_inverted` is true; `w = (f − r) mod 65536`. A tooth may cross the cycle wrap: the list is
cyclic, and the last and the first event belong to one tooth when the source is HIGH across
angle 0. If the source is constant (LOW or HIGH) there is no tooth and the list is returned
unchanged.

For each tooth: `hw = w div 2`. First half `[r, r + hw)`, second half `[r + hw, r + 2·hw)`, all
modulo 65536. `Normal` polarity: the pair's **Pos** line is HIGH in the first half and its
**Neg** line in the second; `Inverted` swaps them. Everywhere else both are LOW (0 V): between
teeth, in gaps, and for the last unit of a tooth of odd width. The zero crossing is at `r + hw`,
the tooth centre, and the pulse never leaves its tooth (I15).

v1 has **no other tooth reference**. Revision 1 offered "rising edge" and "falling edge", which
centre the pulse on an edge and so drive the pair outside the tooth — against the user decision
"0 V between teeth and in gaps". The record keeps the two bits; values 1–3 are reserved and are
`BadSensor` (D13, §17).

Errors: `src_line` not exactly one of `0x01 / 0x02 / 0x04` → `BadArgument`; list invalid or the
pair's bits already set anywhere → `BadEvents`; `hw == 0` (a tooth one unit wide) →
`VrToothTooNarrow`. `VrOverlap` is never returned in v1: each pulse lies inside its own tooth and
two teeth are separated by at least one LOW unit (D32).

Properties that follow and are tested: EV6; I15; per pair the total Pos angle equals the total
Neg angle (no net DC on the transformer); Hall bits are not changed; rotating the source rotates
the pair by the same amount.


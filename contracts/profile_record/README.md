# Profile record contract v1
Verbatim extract of _1.Plans/13.Phase3-Signal-Core_plan.md, section 6.8. A change is a contract change (skill architecture-contracts).

### 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)

Little-endian, byte-packed. `N` = total length.

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | magic `0x50` |
| 1 | 1 | version `0x01` |
| 2 | 1 | flags: bit 0/1/2 = CKP/CMP1/CMP2 present; bit 3/4/5 = invert CKP/CMP1/CMP2; bits 6–7 = 0 |
| 3 | 1 | `key_len` 1…63 |
| 4 | 1 | `name_len` 0…63 |
| 5 | 1 | `tags_len` 0…63 |
| 6 | … | key, name, tags bytes (no terminators) |
| … | … | one channel block per present channel, in channel order |
| N−4 | 4 | CRC-32/ISO-HDLC of bytes `[0, N−4)` (reflected, polynomial `0xEDB88320`, init and final XOR `0xFFFFFFFF`; `zlib.crc32`) |

Channel block:

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | cfg: bits 0–1 mode (0 symmetric, 1 missing, 2 windows); bits 2–3 sensor type; bit 4 VR polarity; bits 5–6 tooth reference (0 = tooth centre; 1–3 reserved → `BadSensor`); bit 7 `initial_high` |
| 1 | 2 | phase |
| 3 | 4 | symmetric and missing: teeth (2), duty_num (1), duty_den (1) |
| 7 | 1 + 2k | missing only: run count `k`, then `k` run words (`type << 14 | count`) |
| 3 | 2 + 2E | windows only: edge count `E`, then `E` edge angles |

Sizes: symmetric channel 7 B, missing 8 + 2k (k ≥ 1), windows 5 + 2E (E ≥ 0).
**Smallest record: 16 B** (`kMinRecordBytes`) = 6 header + 1 key byte (a key is never empty)
+ 5 (at least one channel is present, and the shortest block is a `windows` channel with no
edge: cfg, phase, edge count 0) + 4 CRC. Largest: 1,247 B (`kMaxRecordBytes` = 6 + 3·63 + 3·8 +
2·512 + 4). The three smallest golden records:

```
min_record_16  16 B  key "a",  CKP windows, no edge, LOW      50 01 01 01 00 00  61    02 0000 0000        41b3f1c7
min_record_17  17 B  key "ab", CKP windows, no edge, HIGH     50 01 01 02 00 00  6162  82 0000 0000        9338fbfb
min_symmetric  18 B  key "a",  CKP symmetric, 1 tooth, 1/2    50 01 01 01 00 00  61    00 0000 0100 01 02  5d6fe522
```

```cpp
namespace sig {
constexpr size_t kMinRecordBytes = 16, kMaxRecordBytes = 1247;
uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc = 0) noexcept;   // chainable, crc32(nullptr,0) == 0
size_t   encodedSize(const Profile& p) noexcept;                               // 0 if the profile is invalid
Status   encodeProfile(const Profile& p, uint8_t* out, size_t cap, size_t* len) noexcept;
Status   decodeProfile(const uint8_t* rec, size_t len, Profile* out) noexcept;
}
```

`encodeProfile`: `validateProfile` status first; `cap < encodedSize` → `BadArgument`; nothing is
written beyond `out[len)`.

`decodeProfile` builds its result **in `*out`** (no local `Profile`, D30): `*out` is zero-filled
first and zero-filled again on any failure. `rec` may have any alignment and every field is read
byte by byte. The first failing check wins, in this order:

1. `len < 2` → `RecTooShort`.
2. magic → `RecBadMagic`; version → `RecBadVersion` — before any length limit, so a record of a
   future version is reported as such whatever its length (D28).
3. `len < 16` → `RecTooShort`; `len > 1247` → `RecTooLong`.
4. CRC → `RecBadCrc`.
5. Header: flag bits 6–7 set, an invert bit without its present bit, `key_len` 0 or > 63,
   `name_len` or `tags_len` > 63 → `RecBadLayout`.
6. Texts, in the order key, name, tags, each **on the record's bytes before copying**: the text
   would extend past the body → `RecBadLayout`; then `checkKeyBytes` → `BadKey`, or
   `checkTextBytes` → `BadText`. A NUL byte inside a text therefore fails here.
7. Per present channel, in channel order: a field that would extend past the body →
   `RecBadLayout`; mode 3 → `BadMode`; words so far + this channel's run or edge count > 512 →
   `PoolOverflow`, **decided from the count, before any word is read or stored**; then the words
   (past the body → `RecBadLayout`).
8. Bytes left before the CRC → `RecBadLayout`.
9. `validateProfile` of the result.

Canonical: reserved bits are zero, absent channels have no bytes, there is exactly one encoding
of a valid profile and exactly one profile for a valid encoding (I7).
Version rule: an additive change that old firmware must not misread sets a reserved bit or bumps
`version`; old firmware then answers `RecBadLayout` / `BadSensor` / `RecBadVersion` instead of
playing it.

**Requirements on the Phase 5 pack framing (FU-3; no change to this record).** The blob is opaque
to the store. (1) The length prefix and the deleted / tombstone mark belong to the frame, lie
outside the bytes this CRC covers, and are protected by a check of their own — a corrupt length
would otherwise misplace every later record. (2) After a corrupt frame the scan resynchronises on
the next good frame; it neither stops nor trusts the damaged length. (3) Every frame carries a
generation / sequence number, so that a power cut between "append the new record" and "tombstone
the old one" resolves deterministically: of the valid frames with one key, the highest generation
wins.


#include "sig_codec/Record.h"

#include <string.h>

namespace sig {

namespace {

constexpr uint8_t kMagic = 0x50, kVersion = 0x01;

// Length of the NUL-terminated field (validated profiles only: a NUL exists within 64 bytes).
size_t fieldLen(const char* s) noexcept { return strlen(s); }

size_t blockSize(const Channel& c) noexcept {
  switch (c.mode) {
    case Mode::Symmetric: return 7;
    case Mode::Missing:   return 8 + 2u * c.word_count;
    default:              return 5 + 2u * c.word_count;
  }
}

void put16(uint8_t* o, uint16_t v) noexcept {
  o[0] = uint8_t(v);
  o[1] = uint8_t(v >> 8);
}
uint16_t get16(const uint8_t* b) noexcept { return uint16_t(b[0] | (b[1] << 8)); }

// Zero-fills *out and returns `s`.
Status failWith(Profile* out, Status s) noexcept {
  memset(out, 0, sizeof *out);
  return s;
}

// Parses the channel blocks (step 7) from rec[*pos, end) into out->ch[] and out->pool.
Status parseChannels(const uint8_t* rec, size_t end, size_t* pos, Profile* out) noexcept {
  const uint8_t flags = rec[2];
  size_t words = 0;
  size_t at = *pos;
  for (int i = 0; i < kChannels; ++i) {
    if (!(flags & (1u << i))) continue;
    Channel& c = out->ch[i];
    if (end - at < 3) return Status::RecBadLayout;           // cfg + phase
    const uint8_t cfg = rec[at];
    const uint8_t mode = cfg & 3u;
    if (mode == 3) return Status::BadMode;
    c.enabled = true;
    c.mode = Mode(mode);
    c.sensor.type = SensorType((cfg >> 2) & 3u);
    c.sensor.polarity = VrPolarity((cfg >> 4) & 1u);
    c.sensor.ref = ToothRef((cfg >> 5) & 3u);
    c.initial_high = (cfg & 0x80u) != 0;
    c.invert = ((flags >> (3 + i)) & 1u) != 0;
    c.phase = get16(rec + at + 1);
    at += 3;
    size_t count;
    if (mode == 2) {
      if (end - at < 2) return Status::RecBadLayout;
      count = get16(rec + at);
      at += 2;
    } else {
      if (end - at < 4) return Status::RecBadLayout;
      c.teeth = get16(rec + at);
      c.duty_num = rec[at + 2];
      c.duty_den = rec[at + 3];
      at += 4;
      if (mode == 0) continue;
      if (end - at < 1) return Status::RecBadLayout;
      count = rec[at];
      at += 1;
    }
    if (words + count > kMaxPoolWords) return Status::PoolOverflow;   // from the count, before any word
    if (end - at < 2 * count) return Status::RecBadLayout;
    for (size_t k = 0; k < count; ++k) out->pool[words + k] = get16(rec + at + 2 * k);
    c.word_count = uint16_t(count);
    words += count;
    at += 2 * count;
  }
  *pos = at;
  return Status::Ok;
}

}  // namespace

size_t encodedSize(const Profile& p) noexcept {
  if (validateProfile(p) != Status::Ok) return 0;
  size_t n = 6 + fieldLen(p.key) + fieldLen(p.name) + fieldLen(p.tags) + 4;
  for (int i = 0; i < kChannels; ++i)
    if (p.ch[i].enabled) n += blockSize(p.ch[i]);
  return n;
}

Status encodeProfile(const Profile& p, uint8_t* out, size_t cap, size_t* len) noexcept {
  const Status v = validateProfile(p);
  if (v != Status::Ok) return v;
  const size_t need = encodedSize(p);
  if (out == nullptr || len == nullptr || cap < need) return Status::BadArgument;

  uint8_t flags = 0;
  for (int i = 0; i < kChannels; ++i) {
    if (p.ch[i].enabled) flags = uint8_t(flags | (1u << i));
    if (p.ch[i].enabled && p.ch[i].invert) flags = uint8_t(flags | (1u << (3 + i)));
  }
  const size_t kl = fieldLen(p.key), nl = fieldLen(p.name), tl = fieldLen(p.tags);
  size_t o = 0;
  out[o++] = kMagic;
  out[o++] = kVersion;
  out[o++] = flags;
  out[o++] = uint8_t(kl);
  out[o++] = uint8_t(nl);
  out[o++] = uint8_t(tl);
  memcpy(out + o, p.key, kl);
  o += kl;
  memcpy(out + o, p.name, nl);
  o += nl;
  memcpy(out + o, p.tags, tl);
  o += tl;
  for (int i = 0; i < kChannels; ++i) {
    const Channel& c = p.ch[i];
    if (!c.enabled) continue;
    out[o++] = uint8_t(uint8_t(c.mode) | (uint8_t(c.sensor.type) << 2) |
                       (uint8_t(c.sensor.polarity) << 4) | (uint8_t(c.sensor.ref) << 5) |
                       (c.initial_high ? 0x80u : 0u));
    put16(out + o, c.phase);
    o += 2;
    const uint16_t* w = channelWords(p, i);
    if (c.mode == Mode::Windows) {
      put16(out + o, c.word_count);
      o += 2;
    } else {
      put16(out + o, c.teeth);
      out[o + 2] = c.duty_num;
      out[o + 3] = c.duty_den;
      o += 4;
      if (c.mode == Mode::Missing) out[o++] = uint8_t(c.word_count);
    }
    for (uint16_t k = 0; k < c.word_count; ++k) {
      put16(out + o, w[k]);
      o += 2;
    }
  }
  const uint32_t crc = crc32(out, o);
  for (int k = 0; k < 4; ++k) out[o++] = uint8_t(crc >> (8 * k));
  *len = o;
  return Status::Ok;
}

Status decodeProfile(const uint8_t* rec, size_t len, Profile* out) noexcept {
  if (out == nullptr) return Status::BadArgument;
  memset(out, 0, sizeof *out);
  if (rec == nullptr) len = 0;
  if (len < 2) return Status::RecTooShort;
  if (rec[0] != kMagic) return Status::RecBadMagic;
  if (rec[1] != kVersion) return Status::RecBadVersion;
  if (len < kMinRecordBytes) return Status::RecTooShort;
  if (len > kMaxRecordBytes) return Status::RecTooLong;
  const size_t end = len - 4;
  const uint32_t stored = uint32_t(rec[end]) | (uint32_t(rec[end + 1]) << 8) |
                          (uint32_t(rec[end + 2]) << 16) | (uint32_t(rec[end + 3]) << 24);
  if (crc32(rec, end) != stored) return Status::RecBadCrc;

  const uint8_t flags = rec[2], kl = rec[3], nl = rec[4], tl = rec[5];
  const uint8_t present = flags & 7u, inverted = (flags >> 3) & 7u;
  if ((flags & 0xC0u) != 0 || (inverted & ~present) != 0 || kl == 0 || kl > kMaxTextLen ||
      nl > kMaxTextLen || tl > kMaxTextLen)
    return failWith(out, Status::RecBadLayout);

  size_t pos = 6;
  if (end - pos < kl) return failWith(out, Status::RecBadLayout);
  Status s = checkKeyBytes(rec + pos, kl);
  if (s != Status::Ok) return failWith(out, s);
  memcpy(out->key, rec + pos, kl);
  pos += kl;
  if (end - pos < nl) return failWith(out, Status::RecBadLayout);
  s = checkTextBytes(rec + pos, nl);
  if (s != Status::Ok) return failWith(out, s);
  memcpy(out->name, rec + pos, nl);
  pos += nl;
  if (end - pos < tl) return failWith(out, Status::RecBadLayout);
  s = checkTextBytes(rec + pos, tl);
  if (s != Status::Ok) return failWith(out, s);
  memcpy(out->tags, rec + pos, tl);
  pos += tl;

  s = parseChannels(rec, end, &pos, out);
  if (s != Status::Ok) return failWith(out, s);
  if (pos != end) return failWith(out, Status::RecBadLayout);
  s = validateProfile(*out);
  if (s != Status::Ok) return failWith(out, s);
  return Status::Ok;
}

}  // namespace sig

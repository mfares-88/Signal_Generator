#include "sig_model/Profile.h"

#include <string.h>

namespace sig {

namespace {

bool inRange(uint8_t b, uint8_t lo, uint8_t hi) noexcept { return b >= lo && b <= hi; }

// Number of bytes before the first NUL within `max` bytes, or `max` + 1 if there is none.
size_t boundedLen(const char* s, size_t max) noexcept {
  for (size_t i = 0; i < max; ++i)
    if (s[i] == 0) return i;
  return max + 1;
}

// Checks of one enabled channel (everything after "disabled" in section 6.4, step 4).
// `words_before` is the number of pool words used by the lower channels.
Status validateEnabled(const Channel& c, int index, size_t words_before, const Profile& p) noexcept {
  if (uint8_t(c.mode) > 2) return Status::BadMode;
  if (uint8_t(c.sensor.type) > 2 || uint8_t(c.sensor.polarity) > 1 || uint8_t(c.sensor.ref) != 0)
    return Status::BadSensor;
  if (c.mode == Mode::Windows) {
    if (c.teeth != 0 || c.duty_num != 0 || c.duty_den != 0) return Status::NotCanonical;
    if ((c.word_count & 1u) != 0) return Status::BadEdges;
    if (words_before + c.word_count > kMaxPoolWords) return Status::PoolOverflow;
    const uint16_t* w = p.pool + words_before;
    for (uint16_t i = 1; i < c.word_count; ++i)
      if (w[i] <= w[i - 1]) return Status::BadEdges;
    return Status::Ok;
  }
  // Symmetric and Missing
  if (c.initial_high) return Status::NotCanonical;
  if (c.teeth == 0) return Status::BadTeeth;
  if (!(c.duty_num >= 1 && c.duty_num < c.duty_den)) return Status::BadDuty;
  const uint32_t fine = uint32_t(c.teeth) * c.duty_den;
  if (fine > (index == 0 ? 16384u : 32768u)) return Status::TooFine;
  if (c.mode == Mode::Symmetric) return c.word_count != 0 ? Status::NotCanonical : Status::Ok;
  if (c.word_count == 0 || c.word_count > 255) return Status::BadRuns;
  if (words_before + c.word_count > kMaxPoolWords) return Status::PoolOverflow;
  const uint16_t* w = p.pool + words_before;
  uint32_t sum = 0;
  for (uint16_t i = 0; i < c.word_count; ++i) {
    if (runTypeBits(w[i]) == 3 || runCount(w[i]) == 0) return Status::BadRuns;
    sum += runCount(w[i]);
  }
  return sum != c.teeth ? Status::BadRuns : Status::Ok;
}

bool disabledIsZero(const Channel& c) noexcept {
  return c.mode == Mode::Symmetric && c.sensor.type == SensorType::Hall &&
         c.sensor.polarity == VrPolarity::Normal && c.sensor.ref == ToothRef::Centre && !c.invert &&
         !c.initial_high && c.phase == 0 && c.teeth == 0 && c.duty_num == 0 && c.duty_den == 0 &&
         c.word_count == 0;
}

size_t wordOffset(const Profile& p, int ch) noexcept {
  size_t off = 0;
  for (int i = 0; i < ch && i < kChannels; ++i) off += p.ch[i].word_count;
  return off > kMaxPoolWords ? kMaxPoolWords : off;
}

}  // namespace

const uint16_t* channelWords(const Profile& p, int ch) noexcept { return p.pool + wordOffset(p, ch); }
uint16_t* channelWords(Profile& p, int ch) noexcept { return p.pool + wordOffset(p, ch); }

uint16_t cycleDegrees(const Profile& p) noexcept {
  return (p.ch[1].enabled || p.ch[2].enabled) ? 720 : 360;
}

bool utf8WellFormed(const uint8_t* s, size_t len) noexcept {
  size_t i = 0;
  while (i < len) {
    const uint8_t b = s[i];
    size_t need;       // continuation bytes that follow
    uint8_t lo = 0x80, hi = 0xBF;   // allowed range of the first continuation byte
    if (b <= 0x7F) {
      ++i;
      continue;
    } else if (inRange(b, 0xC2, 0xDF)) {
      need = 1;
    } else if (b == 0xE0) {
      need = 2;
      lo = 0xA0;
    } else if (inRange(b, 0xE1, 0xEC) || b == 0xEE || b == 0xEF) {
      need = 2;
    } else if (b == 0xED) {
      need = 2;
      hi = 0x9F;
    } else if (b == 0xF0) {
      need = 3;
      lo = 0x90;
    } else if (inRange(b, 0xF1, 0xF3)) {
      need = 3;
    } else if (b == 0xF4) {
      need = 3;
      hi = 0x8F;
    } else {
      return false;
    }
    if (len - i <= need) return false;
    if (!inRange(s[i + 1], lo, hi)) return false;
    for (size_t k = 2; k <= need; ++k)
      if (!inRange(s[i + k], 0x80, 0xBF)) return false;
    i += need + 1;
  }
  return true;
}

Status checkKeyBytes(const uint8_t* s, size_t len) noexcept {
  if (len < 1 || len > kMaxTextLen || s == nullptr) return Status::BadKey;
  for (size_t i = 0; i < len; ++i) {
    const uint8_t b = s[i];
    const bool ok = inRange(b, '0', '9') || inRange(b, 'A', 'Z') || inRange(b, 'a', 'z') || b == '_';
    if (!ok) return Status::BadKey;
  }
  return Status::Ok;
}

Status checkTextBytes(const uint8_t* s, size_t len) noexcept {
  if (len > kMaxTextLen) return Status::BadText;
  if (len == 0) return Status::Ok;
  if (s == nullptr) return Status::BadText;
  for (size_t i = 0; i < len; ++i)
    if (s[i] < 0x20 || s[i] == 0x7F) return Status::BadText;
  return utf8WellFormed(s, len) ? Status::Ok : Status::BadText;
}

namespace {
// Every byte after the terminator, up to the end of the 64-byte field, is zero (I17, D34).
bool tailIsZero(const char* t, size_t len) noexcept {
  for (size_t i = len + 1; i <= kMaxTextLen; ++i)
    if (t[i] != 0) return false;
  return true;
}
}  // namespace

Status validateProfile(const Profile& p) noexcept {
  const size_t klen = boundedLen(p.key, kMaxTextLen + 1);
  if (klen > kMaxTextLen) return Status::BadKey;
  const Status k = checkKeyBytes(reinterpret_cast<const uint8_t*>(p.key), klen);
  if (k != Status::Ok) return k;
  if (!tailIsZero(p.key, klen)) return Status::NotCanonical;
  const char* texts[2] = {p.name, p.tags};
  for (const char* t : texts) {
    const size_t n = boundedLen(t, kMaxTextLen + 1);
    if (n > kMaxTextLen) return Status::BadText;
    const Status s = checkTextBytes(reinterpret_cast<const uint8_t*>(t), n);
    if (s != Status::Ok) return s;
    if (!tailIsZero(t, n)) return Status::NotCanonical;
  }
  if (!p.ch[0].enabled && !p.ch[1].enabled && !p.ch[2].enabled) return Status::NoChannel;
  size_t words = 0;
  for (int i = 0; i < kChannels; ++i) {
    const Channel& c = p.ch[i];
    if (!c.enabled) {
      if (!disabledIsZero(c)) return Status::NotCanonical;
      continue;
    }
    const Status s = validateEnabled(c, i, words, p);
    if (s != Status::Ok) return s;
    words += c.word_count;
  }
  for (size_t i = words; i < kMaxPoolWords; ++i)
    if (p.pool[i] != 0) return Status::NotCanonical;
  return Status::Ok;
}

bool profilesEqual(const Profile& a, const Profile& b) noexcept {
  if (memcmp(a.key, b.key, sizeof a.key) != 0) return false;
  if (memcmp(a.name, b.name, sizeof a.name) != 0) return false;
  if (memcmp(a.tags, b.tags, sizeof a.tags) != 0) return false;
  for (int i = 0; i < kChannels; ++i) {
    const Channel& x = a.ch[i];
    const Channel& y = b.ch[i];
    if (x.enabled != y.enabled || x.mode != y.mode || x.sensor.type != y.sensor.type ||
        x.sensor.polarity != y.sensor.polarity || x.sensor.ref != y.sensor.ref ||
        x.invert != y.invert || x.initial_high != y.initial_high || x.phase != y.phase ||
        x.teeth != y.teeth || x.duty_num != y.duty_num || x.duty_den != y.duty_den ||
        x.word_count != y.word_count)
      return false;
  }
  return memcmp(a.pool, b.pool, sizeof a.pool) == 0;
}

}  // namespace sig

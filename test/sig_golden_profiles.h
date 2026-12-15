// sig_golden_profiles.h - the 13 golden profiles of plan 13 section 6.9 (cycle 13, G2), plus the
// fixture reader and the pseudo-random valid-profile generator shared by the codec tests.
// Test code only: it may use the heap and the C++ standard library; core/ may not.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <initializer_list>
#include <string>
#include <vector>

#include "sig_model/Profile.h"
#include "sig_test_util.h"

namespace sigtest {

// ---- golden profiles (section 6.9; fixture order) ----------------------------------------------

constexpr int kGoldenCount = 13;
inline const char* goldenName(int i) {
  static const char* const n[kGoldenCount] = {
      "min_record_16", "min_record_17", "min_symmetric", "sixty_minus_two",
      "sixty_minus_two_halfmoon", "odd_seven", "ngc_held_high", "wrap_window_inverted",
      "three_channels", "constant_high_cam", "crank_windows", "utf8_name", "vr_wrap_tooth"};
  return (i >= 0 && i < kGoldenCount) ? n[i] : "";
}

namespace golden_detail {
using namespace sig;
inline void texts(Profile* p, const char* key, const char* name, const char* tags) {
  memset(p, 0, sizeof *p);
  strcpy(p->key, key);
  strcpy(p->name, name);
  strcpy(p->tags, tags);
}
inline size_t used(const Profile& p) {
  size_t n = 0;
  for (int i = 0; i < kChannels; ++i) n += p.ch[i].word_count;
  return n;
}
// Channels must be added in channel order (their words are appended to the pool).
inline Channel& base(Profile* p, int ch, Mode m, uint16_t phase) {
  Channel& c = p->ch[ch];
  c.enabled = true;
  c.mode = m;
  c.phase = phase;
  return c;
}
inline void sym(Profile* p, int ch, uint16_t teeth, uint8_t num, uint8_t den, uint16_t phase = 0) {
  Channel& c = base(p, ch, Mode::Symmetric, phase);
  c.teeth = teeth;
  c.duty_num = num;
  c.duty_den = den;
}
inline void miss(Profile* p, int ch, uint16_t teeth, uint8_t num, uint8_t den,
                 std::initializer_list<uint16_t> runs, uint16_t phase = 0) {
  size_t at = used(*p);
  Channel& c = base(p, ch, Mode::Missing, phase);
  c.teeth = teeth;
  c.duty_num = num;
  c.duty_den = den;
  for (uint16_t w : runs) p->pool[at++] = w;
  c.word_count = uint16_t(runs.size());
}
inline void win(Profile* p, int ch, std::initializer_list<uint16_t> edges, bool high = false,
                uint16_t phase = 0) {
  size_t at = used(*p);
  Channel& c = base(p, ch, Mode::Windows, phase);
  c.initial_high = high;
  for (uint16_t w : edges) p->pool[at++] = w;
  c.word_count = uint16_t(edges.size());
}
}  // namespace golden_detail

inline bool buildGolden(int i, sig::Profile* p) {
  using namespace sig;
  using namespace golden_detail;
  switch (i) {
    case 0: texts(p, "a", "", ""); win(p, 0, {}); return true;
    case 1: texts(p, "ab", "", ""); win(p, 0, {}, true); return true;
    case 2: texts(p, "a", "", ""); sym(p, 0, 1, 1, 2); return true;
    case 3:
      texts(p, "sixty_minus_two", "60-2", "");
      miss(p, 0, 60, 1, 2, {makeRun(RunType::Teeth, 58), makeRun(RunType::Missing, 2)});
      return true;
    case 4:
      texts(p, "p_60_2_halfmoon", "60-2 + half-moon cam", "demo");
      miss(p, 0, 60, 1, 2, {makeRun(RunType::Teeth, 58), makeRun(RunType::Missing, 2)});
      win(p, 1, {0, 32768});
      return true;
    case 5: texts(p, "odd_seven", "7 teeth", ""); sym(p, 0, 7, 1, 2); return true;
    case 6:
      texts(p, "ngc_36_2_2", "Chrysler NGC 36+2-2", "");
      miss(p, 0, 36, 1, 2,
           {makeRun(RunType::Teeth, 16), makeRun(RunType::Missing, 2), makeRun(RunType::Teeth, 16),
            makeRun(RunType::High, 2)});
      p->ch[0].sensor.type = SensorType::Vr;
      win(p, 1, {1000, 9000, 30000, 60000}, true, 8192);
      p->ch[1].sensor.type = SensorType::Vr;
      p->ch[1].sensor.polarity = VrPolarity::Inverted;
      return true;
    case 7:
      texts(p, "wrap_cam", "wrap-around cam", "");
      sym(p, 0, 4, 1, 2);
      win(p, 1, {4096, 61440}, true);
      p->ch[1].invert = true;
      return true;
    case 8:
      texts(p, "three_ch", "3 channels", "tag1,tag2");
      miss(p, 0, 36, 1, 3, {makeRun(RunType::Teeth, 35), makeRun(RunType::Missing, 1)}, 4660);
      sym(p, 1, 7, 2, 5, 65535);
      p->ch[1].sensor.type = SensorType::Optical;
      win(p, 2, {1, 2, 40000, 65535});
      return true;
    case 9:
      texts(p, "const_cam", "", "");
      sym(p, 0, 2, 1, 2);
      win(p, 2, {}, true);
      return true;
    case 10:
      texts(p, "crank_win", "crank windows", "");
      win(p, 0, {0, 8192, 16385, 49153}, false, 3);
      sym(p, 1, 1, 1, 2);
      return true;
    case 11:
      texts(p, "utf8_name", "Z\xC3\xBCndung 60-2 \xE2\x9C\x93", "caf\xC3\xA9");
      sym(p, 0, 60, 1, 2);
      return true;
    case 12:
      texts(p, "vr_wrap_tooth", "tooth across the cycle wrap", "");
      win(p, 0, {5000, 60000}, true);
      p->ch[0].sensor.type = SensorType::Vr;
      return true;
  }
  return false;
}

// ---- hex and the profile_records fixture --------------------------------------------------------

inline int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
inline bool hexToBytes(const std::string& h, std::vector<uint8_t>* out) {
  out->clear();
  if (h.size() % 2 != 0) return false;
  for (size_t i = 0; i < h.size(); i += 2) {
    const int a = hexVal(h[i]), b = hexVal(h[i + 1]);
    if (a < 0 || b < 0) return false;
    out->push_back(uint8_t(a * 16 + b));
  }
  return true;
}

struct FixtureRecord {
  std::string name;
  long long length = 0;   // records only
  long long status = 0;   // negative_records only
  std::vector<uint8_t> bytes;
};
struct RecordFixture {
  std::vector<FixtureRecord> records, negatives;
};

// Reads the fixture line by line (binary mode). A line with "length" is a record, a line with
// "status" is a negative record. False if the file cannot be read.
inline bool loadRecordFixture(const char* path, RecordFixture* fx) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  std::string text;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
  fclose(f);
  size_t pos = 0;
  while (pos < text.size()) {
    size_t e = text.find('\n', pos);
    if (e == std::string::npos) e = text.size();
    const std::string line = text.substr(pos, e - pos);
    pos = e + 1;
    FixtureRecord r;
    std::string hex;
    if (!lineString(line, "name", &r.name) || !lineString(line, "record_hex", &hex)) continue;
    if (!hexToBytes(hex, &r.bytes)) continue;
    if (lineInt(line, "length", &r.length)) fx->records.push_back(r);
    else if (lineInt(line, "status", &r.status)) fx->negatives.push_back(r);
  }
  return true;
}

// ---- pseudo-random generator and valid profiles ------------------------------------------------

struct Xorshift32 {
  uint32_t s;
  explicit Xorshift32(uint32_t seed) : s(seed) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  uint32_t below(uint32_t n) { return next() % n; }                       // n >= 1
  uint32_t range(uint32_t lo, uint32_t hi) { return lo + below(hi - lo + 1); }   // inclusive
};

inline void appendUtf8(std::string* s, uint32_t cp) {
  if (cp < 0x80) *s += char(cp);
  else if (cp < 0x800) { *s += char(0xC0 | (cp >> 6)); *s += char(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) {
    *s += char(0xE0 | (cp >> 12)); *s += char(0x80 | ((cp >> 6) & 0x3F)); *s += char(0x80 | (cp & 0x3F));
  } else {
    *s += char(0xF0 | (cp >> 18)); *s += char(0x80 | ((cp >> 12) & 0x3F));
    *s += char(0x80 | ((cp >> 6) & 0x3F)); *s += char(0x80 | (cp & 0x3F));
  }
}

// A text of 0..maxLen bytes; printable ASCII, and (when `utf8`) 2-, 3- and 4-byte characters.
inline std::string randomText(Xorshift32& r, size_t maxLen, bool utf8) {
  std::string s;
  const size_t target = r.below(uint32_t(maxLen) + 1);
  while (s.size() < target) {
    uint32_t cp;
    if (utf8 && r.below(3) == 0) {
      switch (r.below(3)) {
        case 0: cp = r.range(0x80, 0x7FF); break;
        case 1:
          do cp = r.range(0x800, 0xFFFF); while (cp >= 0xD800 && cp <= 0xDFFF);
          break;
        default: cp = r.range(0x10000, 0x10FFFF); break;
      }
    } else {
      cp = r.range(0x20, 0x7E);
    }
    std::string one;
    appendUtf8(&one, cp);
    if (s.size() + one.size() > maxLen) break;
    s += one;
  }
  return s;
}

// A pseudo-random valid profile: 1-3 channels, all three modes, teeth 1..200, den 2..9, up to 12
// runs, up to 60 edges.
inline void randomProfile(Xorshift32& r, sig::Profile* p) {
  using namespace sig;
  memset(p, 0, sizeof *p);
  static const char kKeyChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_";
  const uint32_t klen = r.range(1, 63);
  for (uint32_t i = 0; i < klen; ++i) p->key[i] = kKeyChars[r.below(63)];
  const bool utf8 = r.below(3) == 0;
  const std::string name = randomText(r, 63, utf8), tags = randomText(r, 63, utf8);
  memcpy(p->name, name.data(), name.size());
  memcpy(p->tags, tags.data(), tags.size());
  uint32_t mask;
  do mask = r.below(8); while (mask == 0);
  size_t at = 0;
  for (int ch = 0; ch < kChannels; ++ch) {
    if (!(mask & (1u << ch))) continue;
    Channel& c = p->ch[ch];
    c.enabled = true;
    c.mode = Mode(r.below(3));
    c.sensor.type = SensorType(r.below(3));
    c.sensor.polarity = VrPolarity(r.below(2));
    c.invert = r.below(2) != 0;
    c.phase = uint16_t(r.next());
    if (c.mode == Mode::Windows) {
      c.initial_high = r.below(2) != 0;
      const uint32_t e = r.below(31) * 2;                 // 0..60, even
      uint16_t v[60];
      uint32_t got = 0;
      while (got < e) {                                    // e distinct values, then sorted
        const uint16_t a = uint16_t(r.next());
        bool dup = false;
        for (uint32_t k = 0; k < got; ++k) dup = dup || v[k] == a;
        if (!dup) v[got++] = a;
      }
      for (uint32_t a = 1; a < e; ++a)
        for (uint32_t b = a; b > 0 && v[b] < v[b - 1]; --b) { uint16_t t = v[b]; v[b] = v[b - 1]; v[b - 1] = t; }
      for (uint32_t k = 0; k < e; ++k) p->pool[at++] = v[k];
      c.word_count = uint16_t(e);
    } else {
      c.teeth = uint16_t(r.range(1, 200));
      c.duty_den = uint8_t(r.range(2, 9));
      c.duty_num = uint8_t(r.range(1, c.duty_den - 1u));
      if (c.mode == Mode::Missing) {
        const uint32_t k = r.range(1, c.teeth < 12 ? c.teeth : 12);
        uint32_t left = c.teeth;
        for (uint32_t i = 0; i < k; ++i) {
          const uint32_t cnt = (i + 1 == k) ? left : r.range(1, left - (k - 1 - i));
          left -= cnt;
          p->pool[at++] = makeRun(RunType(r.below(3)), uint16_t(cnt));
        }
        c.word_count = uint16_t(k);
      }
    }
  }
}

inline bool allZero(const void* p, size_t n) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  for (size_t i = 0; i < n; ++i) if (b[i]) return false;
  return true;
}

}  // namespace sigtest

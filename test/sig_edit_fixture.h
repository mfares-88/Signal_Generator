// sig_edit_fixture.h - shared helpers of the editor-core host tests (cycle 18, G2b): the
// edit_ops fixture reader, record hex helpers, a brute-force level-array oracle and a generator
// of operations and pool-full profiles. Test code only: it may use the heap and the standard
// library; core/ may not.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "sig_codec/Record.h"
#include "sig_edit/Ops.h"
#include "sig_model/Angle.h"
#include "sig_golden_profiles.h"
#include "sig_test_util.h"

namespace sigtest {

constexpr const char* kEditFixture = "contracts/fixtures/edit_ops/edit_ops.json";

inline bool readLines(const char* path, std::vector<std::string>* out) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  std::string cur;
  int c;
  while ((c = fgetc(f)) != EOF) {
    if (c == '\n') { out->push_back(cur); cur.clear(); }
    else cur.push_back(char(c));
  }
  if (!cur.empty()) out->push_back(cur);
  fclose(f);
  return true;
}

inline bool profileFromHex(const std::string& hex, sig::Profile* p) {
  std::vector<uint8_t> b;
  if (!hexToBytes(hex, &b)) return false;
  return sig::decodeProfile(b.data(), b.size(), p) == sig::Status::Ok;
}

inline std::string hexOfProfile(const sig::Profile& p) {
  uint8_t buf[sig::kMaxRecordBytes];
  size_t n = 0;
  if (sig::encodeProfile(p, buf, sizeof buf, &n) != sig::Status::Ok) return "ENCODE_FAIL";
  static const char* d = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) { s.push_back(d[buf[i] >> 4]); s.push_back(d[buf[i] & 15]); }
  return s;
}

// ---- brute-force oracle: level arrays of 65,536 entries ----------------------------------------

typedef std::vector<uint8_t> Level;

// Channel-domain level without phase and invert, computed from the definition (plan 13, 6.5).
inline void bruteLevel(const sig::Profile& p, int ch, Level* lv) {
  using namespace sig;
  lv->assign(65536, 0);
  const Channel& c = p.ch[ch];
  const uint16_t* w = channelWords(p, ch);
  if (c.mode == Mode::Windows) {
    bool cur = c.initial_high;
    size_t e = 0;
    for (uint32_t u = 0; u < 65536; ++u) {
      while (e < c.word_count && w[e] == u) { cur = !cur; ++e; }
      (*lv)[u] = cur;
    }
    return;
  }
  const uint32_t M = uint32_t(c.teeth) * c.duty_den;
  for (uint32_t s = 0; s < M; ++s) {
    const uint32_t pos = s / c.duty_den, j = s % c.duty_den;
    RunType t = RunType::Teeth;
    if (c.mode == Mode::Missing) {
      uint32_t acc = 0;
      for (uint16_t i = 0; i < c.word_count; ++i) {
        acc += runCount(w[i]);
        if (pos < acc) { t = RunType(runTypeBits(w[i])); break; }
      }
    }
    const bool hi = t == RunType::High || (t == RunType::Teeth && j < c.duty_num);
    const uint32_t lo = bamOfFraction(s, M), up = (s + 1 == M) ? 65536u : uint32_t(bamOfFraction(s + 1, M));
    for (uint32_t u = lo; u < up; ++u) (*lv)[u] = hi;
  }
}

inline void bruteEdges(const Level& lv, std::vector<uint16_t>* e, bool* initial) {
  e->clear();
  for (uint32_t u = 0; u < 65536; ++u)
    if (lv[u] != lv[(u + 65535) & 65535]) e->push_back(uint16_t(u));
  *initial = lv[65535] != 0;
}

// ---- operations and profiles for the generated runs -------------------------------------------

inline size_t poolUsed(const sig::Profile& p) {
  size_t n = 0;
  for (int i = 0; i < sig::kChannels; ++i) n += p.ch[i].word_count;
  return n;
}

// Valid profiles whose pool is full (512 words), three shapes.
inline void poolFullProfile(Xorshift32& r, sig::Profile* p) {
  using namespace sig;
  memset(p, 0, sizeof *p);
  strcpy(p->key, "poolfull");
  const uint32_t shape = r.below(3);
  size_t at = 0;
  auto sym = [&](int ch, uint16_t t) {
    Channel& c = p->ch[ch];
    c.enabled = true; c.mode = Mode::Symmetric; c.teeth = t; c.duty_num = 1; c.duty_den = 2;
  };
  auto win = [&](int ch, uint32_t n, uint32_t step) {
    Channel& c = p->ch[ch];
    c.enabled = true; c.mode = Mode::Windows; c.word_count = uint16_t(n);
    for (uint32_t i = 0; i < n; ++i) p->pool[at++] = uint16_t(i * step + 8);
  };
  auto miss = [&](int ch, uint32_t runs) {
    Channel& c = p->ch[ch];
    c.enabled = true; c.mode = Mode::Missing; c.duty_num = 1; c.duty_den = 2;
    c.teeth = uint16_t(runs); c.word_count = uint16_t(runs);
    for (uint32_t i = 0; i < runs; ++i) p->pool[at++] = makeRun(RunType(i % 3), 1);
  };
  if (shape == 0) { win(0, 510, 120); miss(1, 2); }
  else if (shape == 1) { miss(0, 255); miss(1, 255); win(2, 2, 1000); }
  else { sym(0, 60); win(1, 512, 128); }
}

inline uint32_t interesting(Xorshift32& r) {
  static const uint32_t v[] = {0, 1, 2, 3, 4, 5, 6, 59, 60, 61, 255, 256, 360, 16383, 16384, 32767,
                               32768, 65535, 65536, 65537, 0xFFFFFFFFu};
  switch (r.below(4)) {
    case 0: return v[r.below(sizeof v / sizeof v[0])];
    case 1: return r.below(65536);
    case 2: return r.below(300);
    default: return r.below(65537);
  }
}

struct OpText { std::string bytes; bool null; };

// One random operation for profile p. `txt` keeps the bytes alive.
inline sig::edit::Op randomOp(Xorshift32& r, const sig::Profile& p, OpText* txt) {
  using namespace sig;
  using namespace sig::edit;
  static const uint8_t codes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 40, 255};
  static const uint8_t common[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 12, 12, 12, 14, 14, 16, 17};
  Op o;
  memset(&o, 0, sizeof o);
  const uint32_t code = r.below(10) == 0 ? codes[r.below(sizeof codes)] : common[r.below(sizeof common)];
  o.code = OpCode(code);
  o.ch = uint8_t(r.below(12) == 0 ? r.below(256) : r.below(3));
  const bool real = o.ch < 3;
  const Channel* c = real ? &p.ch[o.ch] : nullptr;
  o.index = uint16_t(r.below(3) == 0 ? interesting(r) : (c ? r.below(uint32_t(c->word_count) + 2) : 0));
  o.a = interesting(r); o.b = interesting(r); o.c = r.below(3);
  if (code == 8 || code == 9) { o.a = r.below(4); o.b = r.below(4) == 0 ? interesting(r) : r.range(1, 40); }
  if (code == 3) { o.a = r.range(0, 9); o.b = r.below(5) == 0 ? interesting(r) : r.range(1, 10); }
  if (code == 0) o.a = r.below(5) == 0 ? interesting(r) : r.below(2);
  if (code == 1) o.a = r.below(5) == 0 ? interesting(r) : r.below(3);
  if (code == 2) o.a = r.below(3) == 0 ? interesting(r) : r.range(1, 400);
  if (code == 12 || code == 14) {
    uint32_t x = r.below(65537), y = r.below(65537);
    if (r.below(3) == 0) { x = r.below(40) * 1600; y = x + r.range(1, 30000); if (y > 65536) y = 65536; }
    if (r.below(4) == 0) y = x + r.range(0, 5);
    if (code == 12) {
      o.a = x < y ? x : y; o.b = x < y ? y : x; o.c = r.below(8) == 0 ? 2 : r.below(2);
      if (r.below(10) == 0) { o.a = interesting(r); o.b = interesting(r); }
    } else {
      o.a = r.below(5) == 0 ? interesting(r) : (c && c->word_count && o.index < c->word_count
          ? uint32_t(channelWords(p, o.ch)[o.index]) + uint32_t(r.range(0, 6)) - 3u : r.below(65536));
    }
  }
  txt->null = false;
  txt->bytes.clear();
  if (code == 16 || code == 17) {
    static const char* good[] = {"abc", "A_1", "x", "untitled", "a-b", "", "caf\xc3\xa9", "\xff\xfe", "tab\t"};
    txt->bytes = good[r.below(sizeof good / sizeof good[0])];
    if (r.below(12) == 0) txt->bytes.assign(r.range(60, 70), 'k');
    txt->null = r.below(12) == 0;
    o.text = txt->null ? nullptr : txt->bytes.data();
    o.text_len = uint16_t(txt->bytes.size());
    if (txt->null && r.below(2)) o.text_len = 0;
  }
  return o;
}

inline void randomStart(Xorshift32& r, sig::Profile* p) {
  if (r.below(5) == 0) poolFullProfile(r, p);
  else randomProfile(r, p);
}

// Guard bytes around two profiles: a stray write outside p and scratch is caught.
struct Guarded {
  uint8_t pre[64];
  sig::Profile p;
  uint8_t mid[64];
  sig::Profile scratch;
  uint8_t post[64];
  void arm() { memset(pre, 0xA5, 64); memset(mid, 0xA5, 64); memset(post, 0xA5, 64); }
  bool intact() const {
    for (int i = 0; i < 64; ++i) if (pre[i] != 0xA5 || mid[i] != 0xA5 || post[i] != 0xA5) return false;
    return true;
  }
};

}  // namespace sigtest

// core/link_ws/Sha1.cpp - see Sha1.h (FIPS 180-4).
#include "link_ws/Sha1.h"

#include <string.h>

namespace ws {
namespace {

inline uint32_t rol(uint32_t v, unsigned n) { return (v << n) | (v >> (32 - n)); }

struct State {
  uint32_t h[5];
};

void block(State* s, const uint8_t* p) {
  uint32_t w[16];
  for (int i = 0; i < 16; ++i)
    w[i] = (uint32_t(p[4 * i]) << 24) | (uint32_t(p[4 * i + 1]) << 16) | (uint32_t(p[4 * i + 2]) << 8) | p[4 * i + 3];
  uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];
  for (int t = 0; t < 80; ++t) {
    uint32_t wt;
    if (t < 16) {
      wt = w[t];
    } else {
      wt = rol(w[(t - 3) & 15] ^ w[(t - 8) & 15] ^ w[(t - 14) & 15] ^ w[t & 15], 1);
      w[t & 15] = wt;
    }
    uint32_t f, k;
    if (t < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999u; }
    else if (t < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1u; }
    else if (t < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
    else             { f = b ^ c ^ d;                   k = 0xCA62C1D6u; }
    const uint32_t tmp = rol(a, 5) + f + e + k + wt;
    e = d;
    d = c;
    c = rol(b, 30);
    b = a;
    a = tmp;
  }
  s->h[0] += a;
  s->h[1] += b;
  s->h[2] += c;
  s->h[3] += d;
  s->h[4] += e;
}

}  // namespace

void sha1(const uint8_t* data, size_t n, uint8_t out[20]) {
  State s;
  s.h[0] = 0x67452301u;
  s.h[1] = 0xEFCDAB89u;
  s.h[2] = 0x98BADCFEu;
  s.h[3] = 0x10325476u;
  s.h[4] = 0xC3D2E1F0u;
  size_t i = 0;
  for (; i + 64 <= n; i += 64) block(&s, data + i);
  uint8_t tail[128];
  const size_t rest = n - i;
  if (rest != 0) memcpy(tail, data + i, rest);
  tail[rest] = 0x80;
  const size_t total = (rest + 1 + 8 <= 64) ? 64 : 128;
  memset(tail + rest + 1, 0, total - rest - 1);
  const uint64_t bits = uint64_t(n) * 8u;
  for (int k = 0; k < 8; ++k) tail[total - 1 - k] = uint8_t(bits >> (8 * k));
  block(&s, tail);
  if (total == 128) block(&s, tail + 64);
  for (int k = 0; k < 5; ++k) {
    out[4 * k] = uint8_t(s.h[k] >> 24);
    out[4 * k + 1] = uint8_t(s.h[k] >> 16);
    out[4 * k + 2] = uint8_t(s.h[k] >> 8);
    out[4 * k + 3] = uint8_t(s.h[k]);
  }
}

}  // namespace ws

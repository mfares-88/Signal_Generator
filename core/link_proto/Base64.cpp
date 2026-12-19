// core/link_proto/Base64.cpp - see Base64.h.
#include "link_proto/Base64.h"

namespace linkp {
namespace {

constexpr char kAlpha[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int symbol(char c) {   // 0..63, or -1
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

}  // namespace

size_t b64Encode(const uint8_t* src, size_t n, char* dst, size_t cap) {
  const size_t need = b64EncodedLen(n);
  if (n == 0 || cap < need) return 0;
  size_t o = 0;
  size_t i = 0;
  for (; i + 3 <= n; i += 3) {
    const uint32_t v = (uint32_t(src[i]) << 16) | (uint32_t(src[i + 1]) << 8) | src[i + 2];
    dst[o++] = kAlpha[(v >> 18) & 63];
    dst[o++] = kAlpha[(v >> 12) & 63];
    dst[o++] = kAlpha[(v >> 6) & 63];
    dst[o++] = kAlpha[v & 63];
  }
  if (n - i == 1) {
    const uint32_t v = uint32_t(src[i]) << 16;
    dst[o++] = kAlpha[(v >> 18) & 63];
    dst[o++] = kAlpha[(v >> 12) & 63];
    dst[o++] = '=';
    dst[o++] = '=';
  } else if (n - i == 2) {
    const uint32_t v = (uint32_t(src[i]) << 16) | (uint32_t(src[i + 1]) << 8);
    dst[o++] = kAlpha[(v >> 18) & 63];
    dst[o++] = kAlpha[(v >> 12) & 63];
    dst[o++] = kAlpha[(v >> 6) & 63];
    dst[o++] = '=';
  }
  return o;
}

bool b64Decode(const char* s, size_t n, uint8_t* dst, size_t cap, size_t* out_len) {
  if (n % 4 != 0) return false;
  size_t o = 0;
  for (size_t i = 0; i < n; i += 4) {
    const bool last = (i + 4 == n);
    int q[4];
    int pad = 0;
    for (int k = 0; k < 4; ++k) {
      const char c = s[i + k];
      if (c == '=') {
        if (!last || k < 2) return false;      // padding only at the end of the last quad: "xx==" or "xxx="
        ++pad;
        q[k] = 0;
        continue;
      }
      if (pad != 0) return false;              // a symbol after padding
      q[k] = symbol(c);
      if (q[k] < 0) return false;
    }
    const uint32_t v = (uint32_t(q[0]) << 18) | (uint32_t(q[1]) << 12) | (uint32_t(q[2]) << 6) | uint32_t(q[3]);
    const size_t take = 3 - size_t(pad);
    if (pad == 1 && (q[2] & 0x03) != 0) return false;   // non-canonical trailing bits
    if (pad == 2 && (q[1] & 0x0F) != 0) return false;
    for (size_t b = 0; b < take; ++b) {
      if (o < cap) dst[o] = uint8_t((v >> (16 - 8 * b)) & 0xFF);
      ++o;
    }
  }
  *out_len = o;
  return true;
}

}  // namespace linkp

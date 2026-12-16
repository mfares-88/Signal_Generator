// core/app_core/Text.cpp - ASCII text helpers (cycle 15, plan 15 s6.3).
#include "app_core/Text.h"

namespace app {

bool isAlpha(uint8_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool isDigit(uint8_t c) { return c >= '0' && c <= '9'; }
bool isSpace(uint8_t c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
char toUpper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

bool scanU32(const char* s, uint32_t* out, const char** end) {
  while (isSpace((uint8_t)*s)) ++s;
  bool neg = false;
  if (*s == '+' || *s == '-') { neg = (*s == '-'); ++s; }
  if (!isDigit((uint8_t)*s)) return false;
  uint32_t v = 0;
  bool over = false;
  while (isDigit((uint8_t)*s)) {
    const uint32_t d = (uint32_t)(*s - '0');
    if (!over) {
      if (v > (0xFFFFFFFFu - d) / 10u) over = true;
      else v = v * 10u + d;
    }
    ++s;
  }
  if (over) v = 0xFFFFFFFFu;
  else if (neg) v = 0u - v;
  *out = v;
  *end = s;
  return true;
}

size_t scanWord(const char* s, char* dst, size_t cap) {
  while (isSpace((uint8_t)*s)) ++s;
  size_t n = 0;
  while (*s != '\0' && !isSpace((uint8_t)*s) && n + 1 < cap) dst[n++] = *s++;
  if (cap > 0) dst[n] = '\0';
  return n;
}

bool parseLong32(const char* s, int32_t* out) {
  while (isSpace((uint8_t)*s)) ++s;
  bool neg = false;
  if (*s == '+' || *s == '-') { neg = (*s == '-'); ++s; }
  if (!isDigit((uint8_t)*s)) return false;
  const uint32_t limit = neg ? 2147483648u : 2147483647u;
  uint32_t v = 0;
  bool over = false;
  while (isDigit((uint8_t)*s)) {
    const uint32_t d = (uint32_t)(*s - '0');
    if (!over) {
      if (v > (limit - d) / 10u) over = true;
      else v = v * 10u + d;
    }
    ++s;
  }
  if (over) v = limit;
  *out = neg ? (int32_t)(0u - v) : (int32_t)v;
  return true;
}

void wInit(Writer* w, char* buf, size_t cap) {
  w->buf = buf;
  w->cap = cap;
  w->len = 0;
  if (cap > 0) buf[0] = '\0';
}

void wChar(Writer* w, char c) {
  if (w->cap == 0 || w->len + 1 >= w->cap) return;
  w->buf[w->len++] = c;
  w->buf[w->len] = '\0';
}

void wStr(Writer* w, const char* s) {
  while (*s != '\0') wChar(w, *s++);
}

void wU32(Writer* w, uint32_t v) {
  char tmp[10];
  size_t n = 0;
  do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v != 0);
  while (n > 0) wChar(w, tmp[--n]);
}

void wI32(Writer* w, int32_t v) {
  if (v < 0) { wChar(w, '-'); wU32(w, 0u - (uint32_t)v); }
  else wU32(w, (uint32_t)v);
}

}  // namespace app

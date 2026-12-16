// core/app_core/Json.cpp - flat NDJSON frame scanner (cycle 15, plan 15 s6.3).
// A port of findKey/getLong/getStr/typeIs/getId of cmd_dispatch.cpp at 1659031; quirks kept.
#include "app_core/Json.h"

#include <string.h>

#include "app_core/Text.h"

namespace app {

const char* jsonFindKey(const char* json, const char* key) {
  const size_t klen = strlen(key);
  const char* p = json;
  while ((p = strchr(p, '"')) != nullptr) {
    const char* keyStart = p + 1;
    if (strncmp(keyStart, key, klen) == 0 && keyStart[klen] == '"') {
      const char* q = keyStart + klen + 1;
      while (*q == ' ' || *q == '\t') ++q;
      if (*q == ':') {
        ++q;
        while (*q == ' ' || *q == '\t') ++q;
        return q;
      }
    }
    const char* r = keyStart;
    while (*r && *r != '"') {
      if (*r == '\\' && r[1]) ++r;
      ++r;
    }
    p = (*r == '"') ? r + 1 : r;
  }
  return nullptr;
}

bool jsonGetLong(const char* json, const char* key, int32_t* out) {
  const char* v = jsonFindKey(json, key);
  if (!v) return false;
  if (*v == 't') { *out = 1; return true; }
  if (*v == 'f') { *out = 0; return true; }
  return parseLong32(v, out);
}

namespace {

// Shared decode loop. dst may be nullptr (length only). Returns false when the key is absent
// or the value is not a string.
bool decodeStr(const char* json, const char* key, char* dst, size_t cap, size_t* out_len) {
  const char* v = jsonFindKey(json, key);
  if (!v || *v != '"') return false;
  ++v;
  size_t n = 0;
  while (*v && *v != '"' && n + 1 < cap) {
    char c = *v;
    if (c == '\\' && v[1]) {
      ++v;
      switch (*v) {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case '/': c = '/'; break;
        default: c = *v; break;
      }
    }
    if (dst) dst[n] = c;
    ++n;
    ++v;
  }
  if (dst && cap > 0) dst[n] = '\0';
  if (out_len) *out_len = n;
  return true;
}

}  // namespace

bool jsonStrLen(const char* json, const char* key, size_t cap, size_t* out_len) {
  return decodeStr(json, key, nullptr, cap, out_len);
}

bool jsonGetStr(const char* json, const char* key, char* dst, size_t cap, size_t* out_len) {
  return decodeStr(json, key, dst, cap, out_len);
}

bool jsonTypeIs(const char* json, const char* type) {
  char t[24];
  size_t tl = 0;
  if (!jsonGetStr(json, "t", t, sizeof t, &tl)) return false;
  return strcmp(t, type) == 0;
}

int32_t jsonGetId(const char* json) {
  int32_t id = -1;
  jsonGetLong(json, "id", &id);
  return id;
}

}  // namespace app

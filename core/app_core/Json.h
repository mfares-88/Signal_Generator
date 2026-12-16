// core/app_core/Json.h — flat NDJSON frame scanner (cycle 15, plan 15 §6.3).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

// A port of the flat-frame scanner of cmd_dispatch.cpp:37-119 at
// 1659031; every quirk is kept (the first quoted token equal to `key` and followed by ':' wins;
// an unterminated string is accepted; escapes \n \t \r \" \\ \/ decode, any other \x gives x).
const char* jsonFindKey(const char* json, const char* key);
bool        jsonGetLong(const char* json, const char* key, int32_t* out);   // 't'->1, 'f'->0
// Decoded length of the string value, counted up to cap-1. False if the key is absent or the
// value does not start with '"'.
bool        jsonStrLen(const char* json, const char* key, size_t cap, size_t* out_len);
// Decodes into dst (cap bytes, terminated), cutting at cap-1. Same return rule as jsonStrLen.
bool        jsonGetStr(const char* json, const char* key, char* dst, size_t cap, size_t* out_len);
// Decodes "t" exactly as jsonGetStr does into a 24-byte buffer (escapes decoded, cut at 23),
// then compares the whole decoded text with `type`. So {"t":"\start"} is the verb start.
bool        jsonTypeIs(const char* json, const char* type);
int32_t     jsonGetId(const char* json);                      // -1 when absent or not a number

}  // namespace app

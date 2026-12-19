// sig_test_util.h - shared helpers for the signal-core host tests (cycle 13).
// Check counting, the "FAIL <file>:<line> <text>" report, and the fixture line scanner
// (no JSON library): on a line, the string after  "<key>": "  up to the next quote, or the
// decimal integer after  "<key>": .
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>

namespace sigtest {
inline int& checks() { static int c = 0; return c; }
inline int& failures() { static int f = 0; return f; }
inline void fail(const char* file, int line, const char* text) {
  ++failures();
  printf("FAIL %s:%d %s\n", file, line, text);
}
inline int finish(const char* name) {
  printf("%s: %d checks, %d failure(s)\n", name, checks(), failures());
  return failures() == 0 ? 0 : 1;
}

// String value of "key" on this line; false if absent.
inline bool lineString(const std::string& line, const char* key, std::string* out) {
  const std::string pat = std::string("\"") + key + "\": \"";
  const size_t at = line.find(pat);
  if (at == std::string::npos) return false;
  const size_t b = at + pat.size();
  const size_t e = line.find('"', b);
  if (e == std::string::npos) return false;
  *out = line.substr(b, e - b);
  return true;
}
// Decimal integer value of "key" on this line; false if absent or not a number.
inline bool lineInt(const std::string& line, const char* key, long long* out) {
  const std::string pat = std::string("\"") + key + "\": ";
  const size_t at = line.find(pat);
  if (at == std::string::npos) return false;
  size_t i = at + pat.size();
  bool neg = false;
  if (i < line.size() && line[i] == '-') { neg = true; ++i; }
  if (i >= line.size() || line[i] < '0' || line[i] > '9') return false;
  long long v = 0;
  for (; i < line.size() && line[i] >= '0' && line[i] <= '9'; ++i) v = v * 10 + (line[i] - '0');
  *out = neg ? -v : v;
  return true;
}
}  // namespace sigtest

#define CHECK(cond)                                                      \
  do {                                                                   \
    ++sigtest::checks();                                                 \
    if (!(cond)) sigtest::fail(__FILE__, __LINE__, #cond);               \
  } while (0)

#define CHECK_EQ(a, b)                                                   \
  do {                                                                   \
    ++sigtest::checks();                                                 \
    const long long a_ = (long long)(a), b_ = (long long)(b);            \
    if (a_ != b_) {                                                      \
      char buf_[200];                                                    \
      snprintf(buf_, sizeof buf_, "%s == %s (got %lld, want %lld)", #a, #b, a_, b_); \
      sigtest::fail(__FILE__, __LINE__, buf_);                           \
    }                                                                    \
  } while (0)

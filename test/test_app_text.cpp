// test_app_text.cpp - core/app_core/Text.{h,cpp} (cycle 15, plan 15 §6.3, §6.10, mutants M13/M14).
// Written in G1; red until G2 lands Text.cpp. The 32-bit number rules are stated here a third time
// (the reference shim has the second): scanU32 is one "%u" field of newlib sscanf (plan 15 F7),
// parseLong32 is strtol with a 32-bit long.
#include <stdint.h>
#include <string.h>

#include <string>
#include <vector>

#include "app_core/Text.h"
#include "sig_test_util.h"

using namespace app;

static void testClasses() {
  for (int c = 0; c < 256; ++c) {
    const bool alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    const bool digit = c >= '0' && c <= '9';
    const bool space = c == ' ' || (c >= 9 && c <= 13);
    CHECK_EQ(isAlpha((uint8_t)c), alpha);
    CHECK_EQ(isDigit((uint8_t)c), digit);
    CHECK_EQ(isSpace((uint8_t)c), space);
    const char up = (c >= 'a' && c <= 'z') ? (char)(c - 32) : (char)c;
    CHECK_EQ((unsigned char)toUpper((char)c), (unsigned char)up);
  }
}

struct U32Vec { const char* in; bool ok; uint32_t value; int end; };

static void testScanU32() {
  static const U32Vec v[] = {
      {"123", true, 123, 3},
      {"  42", true, 42, 4},
      {"\t\n 5 6", true, 5, 4},
      {"+5", true, 5, 2},
      {"-5", true, 4294967291u, 2},
      {"-0", true, 0, 2},
      {"007", true, 7, 3},
      {"12abc", true, 12, 2},
      {"4294967295", true, 4294967295u, 10},
      {"4294967296", true, 0xFFFFFFFFu, 10},          // above 2^32-1: saturates (M13)
      {"-4294967295", true, 1, 11},                   // no overflow: negated modulo 2^32
      {"-4294967296", true, 0xFFFFFFFFu, 11},         // overflow: the sign is NOT applied (rev 2)
      {"-99999999999", true, 0xFFFFFFFFu, 12},
      {"+99999999999", true, 0xFFFFFFFFu, 12},
      {"99999999999999999999999", true, 0xFFFFFFFFu, 23},   // never wraps back into range
      {"-2147483648", true, 2147483648u, 11},
      {"", false, 0, 0},
      {"   ", false, 0, 0},
      {"-", false, 0, 0},
      {"+", false, 0, 0},
      {"abc", false, 0, 0},
      {"- 5", false, 0, 0},
      {"--5", false, 0, 0},
  };
  for (const U32Vec& e : v) {
    uint32_t out = 0xA5A5A5A5u;
    const char* end = nullptr;
    const bool ok = scanU32(e.in, &out, &end);
    CHECK_EQ(ok, e.ok);
    if (ok) {
      CHECK_EQ(out, e.value);
      CHECK_EQ(end - e.in, e.end);
    }
    if (ok != e.ok || (ok && (out != e.value))) printf("  vector [%s]\n", e.in);
  }
}

// An independent statement of the rule with 128-bit arithmetic, on random digit strings.
static void testScanU32Random() {
  uint64_t s = 0x15C0DE15u;
  auto next = [&]() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; };
  for (int n = 0; n < 20000; ++n) {
    std::string in;
    const int blanks = (int)(next() % 3);
    for (int i = 0; i < blanks; ++i) in += (next() % 2) ? ' ' : '\t';
    const int sign = (int)(next() % 3);   // 0 none, 1 '+', 2 '-'
    if (sign == 1) in += '+';
    if (sign == 2) in += '-';
    const int digits = 1 + (int)(next() % 30);
    unsigned __int128 v = 0;
    bool over = false;
    for (int i = 0; i < digits; ++i) {
      const int d = (int)(next() % 10);
      in += (char)('0' + d);
      if (!over) { v = v * 10 + (unsigned)d; if (v > 0xFFFFFFFFull) over = true; }
    }
    if (next() % 4 == 0) in += "xyz";
    uint32_t want;
    if (over) want = 0xFFFFFFFFu;
    else if (sign == 2) want = (uint32_t)(0u - (uint32_t)v);
    else want = (uint32_t)v;
    uint32_t out = 0;
    const char* end = nullptr;
    const bool ok = scanU32(in.c_str(), &out, &end);
    CHECK(ok);
    CHECK_EQ(out, want);
    CHECK(end != nullptr && *end == (in.size() > 0 && in.find("xyz") != std::string::npos ? 'x' : '\0'));
  }
}

struct L32Vec { const char* in; bool ok; int32_t value; };

static void testParseLong32() {
  static const L32Vec v[] = {
      {"0", true, 0},
      {"123", true, 123},
      {"-123", true, -123},
      {"+7", true, 7},
      {"  9", true, 9},
      {"\t-9x", true, -9},
      {"12.9", true, 12},
      {"2147483647", true, 2147483647},
      {"2147483648", true, 2147483647},                // saturates, not 2^31 wrapped
      {"4294967296", true, 2147483647},                // M14: a 64-bit long would keep this
      {"99999999999", true, 2147483647},
      {"-2147483648", true, (int32_t)0x80000000},
      {"-2147483649", true, (int32_t)0x80000000},
      {"-99999999999", true, (int32_t)0x80000000},
      {"99999999999999999999999", true, 2147483647},
      {"-99999999999999999999999", true, (int32_t)0x80000000},
      {"", false, 0},
      {"-", false, 0},
      {"+", false, 0},
      {"abc", false, 0},
      {"\"5\"", false, 0},
      {"true", false, 0},
  };
  for (const L32Vec& e : v) {
    int32_t out = 0x5A5A5A5A;
    const bool ok = parseLong32(e.in, &out);
    CHECK_EQ(ok, e.ok);
    if (ok) CHECK_EQ(out, e.value);
    if (ok != e.ok || (ok && out != e.value)) printf("  vector [%s]\n", e.in);
  }
  uint64_t s = 0xBEEF1234u;
  auto next = [&]() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; };
  for (int n = 0; n < 20000; ++n) {
    std::string in;
    const bool neg = next() % 2;
    if (neg) in += '-';
    const int digits = 1 + (int)(next() % 22);
    __int128 v = 0;
    bool over = false;
    for (int i = 0; i < digits; ++i) {
      const int d = (int)(next() % 10);
      in += (char)('0' + d);
      if (!over) { v = v * 10 + d; if (v > 2147483648ll) over = true; }
    }
    int32_t want;
    if (neg) want = (over || v >= 2147483648ll) ? (int32_t)0x80000000 : (int32_t)(-(int64_t)v);
    else want = (over || v > 2147483647ll) ? 2147483647 : (int32_t)v;
    int32_t out = 0;
    CHECK(parseLong32(in.c_str(), &out));
    CHECK_EQ(out, want);
  }
}

static void testScanWord() {
  char b[16];
  memset(b, 'Z', sizeof b);
  CHECK_EQ(scanWord("  abc def", b, 8), 3);
  CHECK(strcmp(b, "abc") == 0);
  memset(b, 'Z', sizeof b);
  CHECK_EQ(scanWord("abcdefghij", b, 8), 7);          // "%7s": at most cap-1 characters
  CHECK(strcmp(b, "abcdefg") == 0);
  CHECK_EQ(b[8], 'Z');                                  // nothing written past cap
  memset(b, 'Z', sizeof b);
  CHECK_EQ(scanWord("a\tb", b, 8), 1);
  CHECK(strcmp(b, "a") == 0);
  memset(b, 'Z', sizeof b);
  CHECK_EQ(scanWord("", b, 8), 0);
  CHECK_EQ(b[0], '\0');
  memset(b, 'Z', sizeof b);
  CHECK_EQ(scanWord(" \t\n ", b, 8), 0);
  CHECK_EQ(b[0], '\0');
  memset(b, 'Z', sizeof b);
  CHECK_EQ(scanWord("xy", b, 2), 1);                  // cap 2: one character and the terminator
  CHECK(strcmp(b, "x") == 0);
  CHECK_EQ(b[2], 'Z');
}

static void testWriter() {
  char b[12];
  Writer w;
  memset(b, 'Z', sizeof b);
  wInit(&w, b, 5);
  wStr(&w, "ab");
  CHECK(strcmp(b, "ab") == 0);
  CHECK_EQ(w.len, 2);
  wStr(&w, "cdefgh");                                   // cut: only cap-1 = 4 characters fit
  CHECK(strcmp(b, "abcd") == 0);
  CHECK_EQ(w.len, 4);
  wChar(&w, 'x');                                       // full: ignored, still terminated
  CHECK(strcmp(b, "abcd") == 0);
  wU32(&w, 7);
  CHECK(strcmp(b, "abcd") == 0);
  CHECK_EQ(b[5], 'Z');                                  // never past cap

  wInit(&w, b, sizeof b);
  wU32(&w, 0);
  CHECK(strcmp(b, "0") == 0);
  wInit(&w, b, sizeof b);
  wU32(&w, 4294967295u);
  CHECK(strcmp(b, "4294967295") == 0);
  wInit(&w, b, sizeof b);
  wI32(&w, -1);
  CHECK(strcmp(b, "-1") == 0);
  wInit(&w, b, sizeof b);
  wI32(&w, (int32_t)0x80000000);                        // INT32_MIN
  CHECK(strcmp(b, "-2147483648") == 0);
  wInit(&w, b, sizeof b);
  wI32(&w, 2147483647);
  CHECK(strcmp(b, "2147483647") == 0);
  wInit(&w, b, sizeof b);
  wStr(&w, "OK");
  wChar(&w, '\r');
  wChar(&w, '\n');
  CHECK(strcmp(b, "OK\r\n") == 0);
  CHECK_EQ(w.len, strlen(b));
  wInit(&w, b, sizeof b);
  wStr(&w, "");
  CHECK_EQ(b[0], '\0');
  CHECK_EQ(w.len, 0);

  // cap 1: only the terminator; cap 0: nothing is written at all.
  memset(b, 'Z', sizeof b);
  wInit(&w, b, 1);
  wStr(&w, "abc");
  CHECK_EQ(b[0], '\0');
  CHECK_EQ(b[1], 'Z');
  memset(b, 'Z', sizeof b);
  wInit(&w, b, 0);
  wStr(&w, "abc");
  wChar(&w, 'x');
  wU32(&w, 5);
  CHECK_EQ(b[0], 'Z');

  // a number that does not fit is cut like text
  memset(b, 'Z', sizeof b);
  wInit(&w, b, 4);
  wU32(&w, 123456);
  CHECK(strcmp(b, "123") == 0);
}

int main() {
  testClasses();
  testScanU32();
  testScanU32Random();
  testParseLong32();
  testScanWord();
  testWriter();
  return sigtest::finish("test_app_text");
}

// test_app_json.cpp - core/app_core/Json.{h,cpp} (cycle 15, plan 15 §6.3, §6.10; M15, M16, M31).
// Written in G1; red until G2 lands Json.cpp. Every row is a quirk of the flat-frame scanner of
// cmd_dispatch.cpp at 1659031 (the differential test checks the same behaviour at scale).
#include <stdint.h>
#include <string.h>

#include <string>

#include "app_core/Json.h"
#include "sig_test_util.h"

using namespace app;

static const char* valueAt(const char* json, const char* key) {
  const char* p = jsonFindKey(json, key);
  return p;
}

static void testFindKey() {
  const char* j = "{\"a\":1,\"b\": 22,\"c\"\t:\t33}";
  CHECK(strncmp(valueAt(j, "a"), "1,", 2) == 0);
  CHECK(strncmp(valueAt(j, "b"), "22,", 3) == 0);        // blanks after the colon are skipped
  CHECK(strncmp(valueAt(j, "c"), "33}", 3) == 0);        // blanks and tabs before the colon
  CHECK(valueAt(j, "d") == nullptr);
  CHECK(valueAt("", "a") == nullptr);
  CHECK(valueAt("{}", "a") == nullptr);

  // the first quoted token equal to the key and followed by ':' wins
  CHECK(strncmp(valueAt("{\"k\":1,\"k\":2}", "k"), "1,", 2) == 0);
  // a longer key does not match its prefix (M16 family) and a prefix does not match a longer key
  CHECK(valueAt("{\"abc\":1}", "ab") == nullptr);
  CHECK(valueAt("{\"ab\":1}", "abc") == nullptr);
  // a key name that only occurs as a string VALUE is not a key (M16)
  CHECK(valueAt("{\"t\":\"rpm\",\"x\":\"v\"}", "v") == nullptr);
  CHECK(strncmp(valueAt("{\"x\":\"v\",\"v\":7}", "v"), "7}", 2) == 0);
  // a string value that contains `"k":` text is skipped as one token
  CHECK(valueAt("{\"s\":\"\\\"k\\\":9\"}", "k") == nullptr);
  // an escaped quote does not end the token
  CHECK(strncmp(valueAt("{\"x\":\"a\\\"b\",\"k\":5}", "k"), "5}", 2) == 0);
  // newline between key and colon is not skipped
  CHECK(valueAt("{\"k\"\n:5}", "k") == nullptr);
  // the key only counts when followed by ':' directly (after blanks)
  CHECK(valueAt("{\"k\" 5}", "k") == nullptr);
  // M16: an escaped quote inside a value must not start a new key token. The frozen scanner
  // (1659031 findKey/getLong, run on this line) answers 5, not 3.
  {
    int32_t v = 0;
    CHECK(jsonGetLong("{\"a\":\"\\\"k\":3,\"k\":5}", "k", &v));
    CHECK_EQ(v, 5);
  }
}

static void testGetLong() {
  int32_t v = 0x7777;
  CHECK(jsonGetLong("{\"v\":3000}", "v", &v)); CHECK_EQ(v, 3000);
  CHECK(jsonGetLong("{\"v\":-5}", "v", &v)); CHECK_EQ(v, -5);
  CHECK(jsonGetLong("{\"v\":+5}", "v", &v)); CHECK_EQ(v, 5);
  CHECK(jsonGetLong("{\"v\": 12.9}", "v", &v)); CHECK_EQ(v, 12);
  CHECK(jsonGetLong("{\"v\":true}", "v", &v)); CHECK_EQ(v, 1);
  CHECK(jsonGetLong("{\"v\":false}", "v", &v)); CHECK_EQ(v, 0);
  CHECK(jsonGetLong("{\"v\":tru}", "v", &v)); CHECK_EQ(v, 1);          // quirk: only 't' is read
  CHECK(jsonGetLong("{\"v\":fx}", "v", &v)); CHECK_EQ(v, 0);           // quirk: only 'f' is read
  CHECK(jsonGetLong("{\"v\":99999999999}", "v", &v)); CHECK_EQ(v, 2147483647);
  CHECK(jsonGetLong("{\"v\":-99999999999}", "v", &v)); CHECK_EQ(v, (int32_t)0x80000000);
  CHECK(!jsonGetLong("{\"v\":\"5\"}", "v", &v));                       // a quoted number is no number
  CHECK(!jsonGetLong("{\"v\":abc}", "v", &v));
  CHECK(!jsonGetLong("{\"v\":}", "v", &v));
  CHECK(!jsonGetLong("{\"w\":1}", "v", &v));
  CHECK(!jsonGetLong("", "v", &v));
}

static void testStr() {
  size_t n = 99;
  CHECK(jsonStrLen("{\"s\":\"hello\"}", "s", 100, &n)); CHECK_EQ(n, 5);
  CHECK(jsonStrLen("{\"s\":\"hello\"}", "s", 4, &n)); CHECK_EQ(n, 3);   // counted up to cap-1
  CHECK(jsonStrLen("{\"s\":\"hello\"}", "s", 6, &n)); CHECK_EQ(n, 5);
  CHECK(jsonStrLen("{\"s\":\"hello\"}", "s", 5, &n)); CHECK_EQ(n, 4);
  CHECK(jsonStrLen("{\"s\":\"a\\nb\\\"c\"}", "s", 100, &n)); CHECK_EQ(n, 5);   // decoded length
  CHECK(jsonStrLen("{\"s\":\"\"}", "s", 100, &n)); CHECK_EQ(n, 0);
  CHECK(jsonStrLen("{\"s\":\"abc", "s", 100, &n)); CHECK_EQ(n, 3);              // unterminated: accepted
  CHECK(!jsonStrLen("{\"s\":5}", "s", 100, &n));
  CHECK(!jsonStrLen("{\"s\":true}", "s", 100, &n));
  CHECK(!jsonStrLen("{\"x\":\"a\"}", "s", 100, &n));

  char b[16];
  memset(b, 'Z', sizeof b);
  CHECK(jsonGetStr("{\"s\":\"hello\"}", "s", b, 16, &n)); CHECK(strcmp(b, "hello") == 0); CHECK_EQ(n, 5);
  // escapes: \n \t \r \" \\ \/ decode, any other \x gives x
  memset(b, 'Z', sizeof b);
  CHECK(jsonGetStr("{\"s\":\"a\\nb\\tc\\rd\\\"e\\\\f\\/g\\xh\"}", "s", b, 16, &n));
  CHECK(strcmp(b, "a\nb\tc\rd\"e\\f/gxh") == 0);
  CHECK_EQ(n, 15);
  // M15: cut at cap-1, terminated, nothing written past cap
  memset(b, 'Z', sizeof b);
  CHECK(jsonGetStr("{\"s\":\"abcdefghijklmnopqrstuvwxyz\"}", "s", b, 8, &n));
  CHECK(strcmp(b, "abcdefg") == 0); CHECK_EQ(n, 7); CHECK_EQ(b[8], 'Z');
  memset(b, 'Z', sizeof b);
  CHECK(jsonGetStr("{\"s\":\"abc\"}", "s", b, 1, &n)); CHECK_EQ(b[0], '\0'); CHECK_EQ(n, 0); CHECK_EQ(b[1], 'Z');
  // out_len is optional
  CHECK(jsonGetStr("{\"s\":\"abc\"}", "s", b, 16, nullptr)); CHECK(strcmp(b, "abc") == 0);
  // a trailing backslash is kept as a backslash; an escaped closing quote is data
  CHECK(jsonGetStr("{\"s\":\"abc\\", "s", b, 16, &n)); CHECK(strcmp(b, "abc\\") == 0);
  CHECK(jsonGetStr("{\"s\":\"a\\\"", "s", b, 16, &n)); CHECK(strcmp(b, "a\"") == 0);
  // an escape that straddles the cut: the decoded character counts as one
  memset(b, 'Z', sizeof b);
  CHECK(jsonGetStr("{\"s\":\"ab\\ncd\"}", "s", b, 4, &n)); CHECK(strcmp(b, "ab\n") == 0);
  CHECK(!jsonGetStr("{\"s\":5}", "s", b, 16, &n));
  CHECK(!jsonGetStr("{}", "s", b, 16, &n));
}

static void testTypeIs() {
  CHECK(jsonTypeIs("{\"t\":\"start\"}", "start"));
  CHECK(!jsonTypeIs("{\"t\":\"start\"}", "stop"));
  CHECK(!jsonTypeIs("{\"t\":\"start\"}", "star"));
  CHECK(!jsonTypeIs("{\"t\":\"start\"}", "starts"));
  CHECK(!jsonTypeIs("{\"v\":1}", "start"));
  CHECK(!jsonTypeIs("{\"t\":5}", "start"));
  // M31: escapes are decoded before the comparison
  CHECK(jsonTypeIs("{\"t\":\"\\start\"}", "start"));
  CHECK(jsonTypeIs("{\"t\":\"st\\art\"}", "start"));
  CHECK(jsonTypeIs("{\"t\":\"sta\\rt\"}", "sta\rt"));
  CHECK(!jsonTypeIs("{\"t\":\"\\\\start\"}", "start"));
  // a decoded type is cut at 23 characters, then compared whole: a 30-character type equals the
  // 23-character prefix and nothing shorter
  const std::string a30 = std::string("{\"t\":\"") + std::string(30, 'a') + "\"}";
  CHECK(!jsonTypeIs(a30.c_str(), "start"));
  CHECK(jsonTypeIs(a30.c_str(), std::string(23, 'a').c_str()));
  CHECK(!jsonTypeIs(a30.c_str(), std::string(22, 'a').c_str()));
  CHECK(!jsonTypeIs(a30.c_str(), std::string(24, 'a').c_str()));
  const std::string a23 = std::string("{\"t\":\"") + std::string(23, 'a') + "\"}";
  CHECK(jsonTypeIs(a23.c_str(), std::string(23, 'a').c_str()));
}

static void testId() {
  CHECK_EQ(jsonGetId("{\"t\":\"x\"}"), -1);
  CHECK_EQ(jsonGetId("{\"id\":7}"), 7);
  CHECK_EQ(jsonGetId("{\"id\":0}"), 0);
  CHECK_EQ(jsonGetId("{\"id\":-1}"), -1);
  CHECK_EQ(jsonGetId("{\"id\":-9}"), -9);
  CHECK_EQ(jsonGetId("{\"id\":\"x\"}"), -1);
  CHECK_EQ(jsonGetId("{\"id\":true}"), 1);
  CHECK_EQ(jsonGetId("{\"id\":99999999999}"), 2147483647);
  CHECK_EQ(jsonGetId(""), -1);
}

int main() {
  testFindKey();
  testGetLong();
  testStr();
  testTypeIs();
  testId();
  return sigtest::finish("test_app_json");
}

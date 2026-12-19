// test_link_base64.cpp - core/link_proto/Base64 (cycle 20 gate L3, plan 20 section 6.5 and 6.6).
// Strict RFC 4648 base64 (alphabet, padding, no whitespace, canonical trailing bits): the wire form
// of a record. M7: a decoder that accepts a character outside the alphabet must fail here.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "link_proto/Base64.h"
#include "sig_test_util.h"

using namespace linkp;

static std::string enc(const std::vector<uint8_t>& v) {
  std::vector<char> o(b64EncodedLen(v.size()) + 8, '#');
  const size_t n = b64Encode(v.data(), v.size(), o.data(), b64EncodedLen(v.size()));
  CHECK_EQ(n, b64EncodedLen(v.size()));
  CHECK(o[n] == '#');                                  // nothing written past the encoded text
  return std::string(o.data(), n);
}

static bool dec(const std::string& s, std::vector<uint8_t>* out, size_t cap = 4096) {
  out->assign(cap + 4, 0xEE);
  size_t n = 12345;
  const bool ok = b64Decode(s.data(), s.size(), out->data(), cap, &n);
  if (ok) {
    for (size_t i = cap; i < out->size(); ++i) CHECK((*out)[i] == 0xEE);   // no byte beyond cap
    out->resize(n < cap ? n : cap);
  }
  return ok;
}

static void testRfcVectors() {
  const char* plain[] = {"", "f", "fo", "foo", "foob", "fooba", "foobar"};
  const char* text[] = {"", "Zg==", "Zm8=", "Zm9v", "Zm9vYg==", "Zm9vYmE=", "Zm9vYmFy"};
  for (int i = 0; i < 7; ++i) {
    std::vector<uint8_t> v(plain[i], plain[i] + strlen(plain[i]));
    CHECK(enc(v) == text[i]);
    std::vector<uint8_t> back;
    CHECK(dec(text[i], &back));
    CHECK(back == v);
  }
  CHECK_EQ(b64EncodedLen(0), 0);
  CHECK_EQ(b64EncodedLen(1), 4);
  CHECK_EQ(b64EncodedLen(3), 4);
  CHECK_EQ(b64EncodedLen(4), 8);
  CHECK_EQ(b64EncodedLen(1247), 1664);
}

static void testRoundTripAllByteValues() {
  for (size_t len = 0; len <= 300; ++len) {
    std::vector<uint8_t> v(len);
    for (size_t i = 0; i < len; ++i) v[i] = uint8_t((i * 37 + len * 11) & 0xFF);
    if (len > 0) v[len - 1] = uint8_t(255 - len);
    std::vector<uint8_t> back;
    CHECK(dec(enc(v), &back));
    CHECK(back == v);
  }
  std::vector<uint8_t> all(256);
  for (int i = 0; i < 256; ++i) all[i] = uint8_t(i);
  const std::string s = enc(all);
  CHECK(s.find('+') != std::string::npos && s.find('/') != std::string::npos);   // the standard alphabet
  std::vector<uint8_t> back;
  CHECK(dec(s, &back));
  CHECK(back == all);
}

static void testRejects() {
  std::vector<uint8_t> o;
  CHECK(!dec("Zg=", &o));                    // padding missing
  CHECK(!dec("Zg", &o));                     // padding missing
  CHECK(!dec("Zm9vYg", &o));
  CHECK(!dec("Zm9vYg===", &o));              // extra padding
  CHECK(!dec("Zg===", &o));
  CHECK(!dec("Z===", &o));                   // three padding characters
  CHECK(!dec("====", &o));
  CHECK(!dec("Zg==Zg==", &o));               // padding in the middle
  CHECK(!dec("Zm9v Zg==", &o));              // whitespace
  CHECK(!dec("Zm9v\nZg==", &o));
  CHECK(!dec("Zm9v\r\n", &o));
  CHECK(!dec(" Zm9v", &o));
  CHECK(!dec("Zm9v ", &o));
  CHECK(!dec("Zm9-", &o));                   // URL-safe alphabet
  CHECK(!dec("Zm9_", &o));
  CHECK(!dec("Zm9!", &o));
  CHECK(!dec("!m9v", &o));
  CHECK(!dec("Zm9\x80", &o));                // outside ASCII
  CHECK(!dec("Zm9v\x01", &o));
  CHECK(!dec("Z", &o));                      // length 1 mod 4
  CHECK(!dec("Zm9vY", &o));
  CHECK(!dec("QR==", &o));                   // trailing bits not zero: "QQ==" is the only form of "A"
  CHECK(!dec("Zm9=", &o));                   // '9' = 61: low two bits 01, not canonical
  CHECK(dec("QQ==", &o) && o.size() == 1 && o[0] == 'A');
  CHECK(!dec("QUF=", &o));                   // 'F' = 5 -> low two bits 01: not canonical
  CHECK(dec("QUE=", &o) && o.size() == 2);
  // every character that is not in the alphabet, placed in each of the four positions
  const std::string alpha =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int bad_accepted = 0;
  for (int c = 0; c < 256; ++c) {
    if (c != 0 && alpha.find(char(c)) != std::string::npos) continue;
    if (c == '=') continue;
    for (int pos = 0; pos < 4; ++pos) {
      std::string s = "AAAA";
      s[pos] = char(c);
      if (dec(s, &o)) ++bad_accepted;
    }
  }
  CHECK_EQ(bad_accepted, 0);
  // a NUL inside the length is a character like any other
  const char z[4] = {'A', 0, 'A', 'A'};
  CHECK(!dec(std::string(z, 4), &o));
}

static void testCapacityAndLength() {
  std::vector<uint8_t> v(100);
  for (size_t i = 0; i < v.size(); ++i) v[i] = uint8_t(i + 1);
  const std::string s = enc(v);
  std::vector<uint8_t> o(64, 0xEE);
  size_t n = 0;
  // a valid text longer than the buffer: ok, the length is reported, no byte past cap is written
  CHECK(b64Decode(s.data(), s.size(), o.data(), 40, &n));
  CHECK_EQ(n, 100);
  for (size_t i = 40; i < o.size(); ++i) CHECK(o[i] == 0xEE);
  for (size_t i = 0; i < 40; ++i) CHECK(o[i] == v[i]);
  // a malformed text that is also too long: malformed wins
  std::string bad = s;
  bad[50] = '!';
  CHECK(!b64Decode(bad.data(), bad.size(), o.data(), 40, &n));
  // length query without a buffer
  n = 0;
  CHECK(b64Decode(s.data(), s.size(), nullptr, 0, &n));
  CHECK_EQ(n, 100);
  // encode into a buffer that is too small writes nothing and returns 0
  char small[8];
  memset(small, '#', sizeof small);
  CHECK_EQ(b64Encode(v.data(), v.size(), small, sizeof small), 0);
  for (char c : small) CHECK(c == '#');
  CHECK_EQ(b64Encode(v.data(), 3, small, 3), 0);
  CHECK_EQ(b64Encode(v.data(), 3, small, 4), 4);
}

int main() {
  testRfcVectors();
  testRoundTripAllByteValues();
  testRejects();
  testCapacityAndLength();
  return sigtest::finish("test_link_base64");
}

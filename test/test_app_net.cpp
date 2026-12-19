// test/test_app_net.cpp - the pure helpers of core/app_core/Net.cpp (cycle 20, plan 20 §6.2,
// D-W1, D-W2, D-W5, D-W6, F7, m-4). Mutation targets: M10 (rnd[i] % 31 instead of & 31), an escape
// that is dropped, a QR payload that does not escape, a secureZero that stops early.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "app_core/Net.h"

using namespace app;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static void eq(const char* row, const std::string& got, const std::string& want) {
  ++g_checks;
  if (got != want) { fprintf(stderr, "FAIL row %s\n  got:  [%s]\n  want: [%s]\n", row, got.c_str(), want.c_str()); ++g_fail; }
}

static void testValidators() {
  // SSID: 1..32 bytes.
  CHECK(!netSsidValid(nullptr));
  CHECK(!netSsidValid(""));
  CHECK(netSsidValid("a"));
  CHECK(netSsidValid("12345678901234567890123456789012"));        // 32
  CHECK(!netSsidValid("123456789012345678901234567890123"));      // 33
  CHECK(netSsidValid("caf\xC3\xA9 wifi"));                         // bytes, not characters
  // Station password: null or "" is an open network; else 8..63 printable ASCII.
  CHECK(netPassValid(nullptr));
  CHECK(netPassValid(""));
  CHECK(!netPassValid("1234567"));
  CHECK(netPassValid("12345678"));
  CHECK(netPassValid("pass word with spaces"));
  CHECK(netPassValid("~~~~~~~~"));                                // 0x7E
  CHECK(netPassValid(" aaaaaaa"));                                // 0x20 allowed
  CHECK(!netPassValid("1234567\x7F"));                            // 0x7F
  CHECK(!netPassValid("1234567\x1F"));
  CHECK(!netPassValid("1234567\xC3\xA9"));                        // non-ASCII
  {
    char p[80];
    memset(p, 'a', sizeof p);
    p[63] = '\0';
    CHECK(netPassValid(p));                                       // 63
    p[63] = 'a'; p[64] = '\0';
    CHECK(!netPassValid(p));                                      // 64
  }
  // SoftAP password: 8..63 printable ASCII, never empty, never null.
  CHECK(!apPassValid(nullptr));
  CHECK(!apPassValid(""));
  CHECK(!apPassValid("1234567"));
  CHECK(apPassValid("12345678"));
  CHECK(apPassValid("xxxx-xxxx-xxxx"));
  CHECK(!apPassValid("1234567\x7F"));
  CHECK(!apPassValid("12345678\n"));
}

static void testApPass() {
  // A fixed vector: bytes 0..11 -> "0123-4567-89ab" (indices 0..11 of the Crockford set).
  uint8_t r0[kApPassEntropyBytes] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  char out[kApPassLen + 1];
  memset(out, 'Q', sizeof out);
  apPassFromEntropy(r0, out);
  eq("vec0", out, "0123-4567-89ab");
  CHECK(out[kApPassLen] == '\0');
  CHECK(strlen(out) == kApPassLen);
  CHECK(apPassValid(out));
  // The set skips i l o u: indices 18..31 are j k m n p q r s t v w x y z after "89abcdefgh".
  uint8_t r1[kApPassEntropyBytes] = {16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27};
  apPassFromEntropy(r1, out);
  eq("vec1", out, "ghjk-mnpq-rstv");
  uint8_t r2[kApPassEntropyBytes] = {28, 29, 30, 31, 0, 0, 0, 0, 0, 0, 0, 0};
  apPassFromEntropy(r2, out);
  eq("vec2", out, "wxyz-0000-0000");
  // Only the low five bits count (M10: a modulo 31 maps 31 to 0 and 0xFF to 8).
  uint8_t r3[kApPassEntropyBytes] = {0xFF, 0xE0, 0x1F, 0x20, 0x3F, 0x60, 0x80, 0xA5, 0xFE, 0x41, 0x7F, 0xC0};
  apPassFromEntropy(r3, out);
  eq("mask", out, "z0z0-z005-y1z0");
  // Every one of the 32 symbols is reachable and each maps to a distinct character.
  bool seen[256] = {false};
  int distinct = 0;
  for (int base = 0; base < 32; base += 12) {
    uint8_t r[kApPassEntropyBytes];
    for (size_t i = 0; i < kApPassEntropyBytes; ++i) r[i] = (uint8_t)((base + (int)i) & 31);
    apPassFromEntropy(r, out);
    for (size_t i = 0; i < kApPassLen; ++i)
      if (out[i] != '-' && !seen[(uint8_t)out[i]]) { seen[(uint8_t)out[i]] = true; ++distinct; }
  }
  CHECK(distinct == 32);
  // Layout: dashes at 4 and 9 only; every other character in the set.
  const char* set = "0123456789abcdefghjkmnpqrstvwxyz";
  for (int k = 0; k < 256; ++k) {
    uint8_t r[kApPassEntropyBytes];
    for (size_t i = 0; i < kApPassEntropyBytes; ++i) r[i] = (uint8_t)(k + (int)i * 7);
    apPassFromEntropy(r, out);
    CHECK(out[4] == '-' && out[9] == '-' && out[14] == '\0');
    for (size_t i = 0; i < kApPassLen; ++i) {
      if (i == 4 || i == 9) continue;
      CHECK(strchr(set, out[i]) != nullptr);
    }
  }
}

static void testQr() {
  char out[kWifiQrMax];
  size_t n = wifiQrPayload("SignalGen-A1B2", "abcd-efgh-jkmn", out, sizeof out);
  eq("qr plain", out, "WIFI:T:WPA;S:SignalGen-A1B2;P:abcd-efgh-jkmn;;");
  CHECK(n == strlen(out));
  // The five characters the format reserves, each escaped by a backslash.
  n = wifiQrPayload("a;b,c:d\\e\"f", "p;q,r:s\\t\"u", out, sizeof out);
  eq("qr escape", out, "WIFI:T:WPA;S:a\\;b\\,c\\:d\\\\e\\\"f;P:p\\;q\\,r\\:s\\\\t\\\"u;;");
  CHECK(n == strlen(out));
  // Exact fit and one byte short (the terminator counts).
  const char* want = "WIFI:T:WPA;S:s;P:12345678;;";
  const size_t need = strlen(want);
  char tight[64];
  CHECK(wifiQrPayload("s", "12345678", tight, need + 1) == need);
  eq("qr tight", tight, want);
  memset(tight, 'Z', sizeof tight);
  CHECK(wifiQrPayload("s", "12345678", tight, need) == 0);
  CHECK(tight[0] == '\0');
  CHECK(wifiQrPayload("s", "12345678", tight, 0) == 0);
  // Arguments: null or an empty SSID give 0.
  CHECK(wifiQrPayload(nullptr, "12345678", out, sizeof out) == 0);
  CHECK(wifiQrPayload("s", nullptr, out, sizeof out) == 0);
  CHECK(wifiQrPayload("", "12345678", out, sizeof out) == 0);
  CHECK(wifiQrPayload("s", "12345678", nullptr, 10) == 0);
  // The longest SSID and password with every character escaped still stay inside kWifiQrMax or
  // answer 0; they never overrun.
  char ss[kSsidBufLen], pp[kPassBufLen];
  memset(ss, ';', 32); ss[32] = '\0';
  memset(pp, ':', 63); pp[63] = '\0';
  char guard[kWifiQrMax + 8];
  memset(guard, 0x5A, sizeof guard);
  n = wifiQrPayload(ss, pp, guard, kWifiQrMax);
  CHECK(n == 0 || n < kWifiQrMax);
  for (size_t i = kWifiQrMax; i < sizeof guard; ++i) CHECK((uint8_t)guard[i] == 0x5A);
}

static void testJsonEscape() {
  char out[64];
  size_t n = jsonEscape("plain", out, sizeof out);
  eq("je plain", out, "plain"); CHECK(n == 5);
  n = jsonEscape("a\"b\\c", out, sizeof out);
  eq("je quote", out, "a\\\"b\\\\c"); CHECK(n == 7);
  n = jsonEscape("l1\nl2\tx\r", out, sizeof out);
  eq("je ctl", out, "l1\\nl2\\tx\\r"); CHECK(n == strlen(out));
  n = jsonEscape("\x01\x1F", out, sizeof out);
  eq("je u", out, "\\u0001\\u001f"); CHECK(n == strlen(out));
  n = jsonEscape("caf\xC3\xA9", out, sizeof out);               // UTF-8 passes through
  eq("je utf8", out, "caf\xC3\xA9"); CHECK(n == 5);
  n = jsonEscape("", out, sizeof out);
  CHECK(n == 0); CHECK(out[0] == '\0');
  // Fit: exact (length + terminator) and one byte short.
  char t[16];
  CHECK(jsonEscape("a\"b", t, 5) == 4);                         // a \ " b + NUL
  eq("je tight", t, "a\\\"b");
  memset(t, 'Z', sizeof t);
  CHECK(jsonEscape("a\"b", t, 4) == 0);
  CHECK(t[0] == '\0');
  CHECK(jsonEscape("x", t, 1) == 0);
  CHECK(jsonEscape("x", t, 0) == 0);
  CHECK(jsonEscape(nullptr, t, sizeof t) == 0);
  // A control byte costs six output bytes; it must not be cut in the middle.
  memset(t, 'Z', sizeof t);
  CHECK(jsonEscape("\x02", t, 6) == 0);                         // needs 7
  CHECK(jsonEscape("\x02", t, 7) == 6);
}

static void testSecureZero() {
  uint8_t b[32];
  memset(b, 0xA5, sizeof b);
  secureZero(b + 4, 20);
  for (size_t i = 0; i < sizeof b; ++i) CHECK(b[i] == ((i >= 4 && i < 24) ? 0 : 0xA5));
  secureZero(b, 0);                                             // n = 0 touches nothing
  CHECK(b[0] == 0xA5);
  secureZero(nullptr, 0);                                       // and does not fault
  // A buffer that is dead after the call is the case the volatile pointer exists for; the effect
  // is checked through a pointer the optimiser cannot see through.
  char pass[kPassBufLen];
  strcpy(pass, "sentinel-secret");
  secureZero(pass, sizeof pass);
  bool zero = true;
  for (size_t i = 0; i < sizeof pass; ++i) zero = zero && pass[i] == 0;
  CHECK(zero);
}

static void testLinkInit() {
  LinkState s;
  memset(&s, 0xEE, sizeof s);
  linkInit(&s);
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&s);
  bool zero = true;
  for (size_t i = 0; i < sizeof s; ++i) zero = zero && p[i] == 0;
  CHECK(zero);
  CHECK(s.r.mode == LinkMode::Off);
  CHECK(!s.busy && s.last_err == NetErr::None && s.req_seq == 0 && s.refused == 0);
  // Constants of the contract.
  CHECK(kSsidBufLen == 33 && kPassBufLen == 64 && kIpBufLen == 16 && kHostBufLen == 24);
  CHECK(kApPassLen == 14 && kApPassEntropyBytes == 12 && kNetScanMax == 8 && kWifiQrMax == 160);
  CHECK(kNetPickupTimeoutMs == 10000 && kNetRunTimeoutMs == 60000);
}

int main() {
  testValidators();
  testApPass();
  testQr();
  testJsonEscape();
  testSecureZero();
  testLinkInit();
  printf("%s checks=%d failures=%d\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
  return g_fail ? 1 : 0;
}

// core/app_core/Net.cpp - the pure helpers of Net.h (cycle 20, plan 20 §6.2).
// No log call and no UI text in this file (D-W14, row W.1). No allocation, no static state.
#include "app_core/Net.h"

#include <string.h>

namespace app {
namespace {

bool printable(const char* s, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    const uint8_t c = (uint8_t)s[i];
    if (c < 0x20 || c > 0x7E) return false;
  }
  return true;
}

// Appends bytes to out while they fit (one byte stays for the terminator). A failed append is
// sticky: later appends do nothing.
struct Sink {
  char*  out;
  size_t cap;
  size_t n;
  bool   ok;
  void put(char c) {
    if (!ok) return;
    if (n + 1 >= cap) { ok = false; return; }
    out[n++] = c;
  }
  void puts(const char* s) { for (; *s; ++s) put(*s); }
  size_t finish() {
    if (!ok) {
      if (cap > 0) out[0] = '\0';
      return 0;
    }
    out[n] = '\0';
    return n;
  }
};

bool qrReserved(char c) { return c == '\\' || c == ';' || c == ',' || c == ':' || c == '"'; }

void qrField(Sink* k, const char* s) {
  for (; *s; ++s) {
    if (qrReserved(*s)) k->put('\\');
    k->put(*s);
  }
}

}  // namespace

void linkInit(LinkState* s) { memset(s, 0, sizeof(*s)); }

bool netSsidValid(const char* s) {
  if (!s) return false;
  const size_t n = strlen(s);
  return n >= 1 && n <= kSsidBufLen - 1;
}

bool apPassValid(const char* s) {
  if (!s) return false;
  const size_t n = strlen(s);
  return n >= 8 && n <= kPassBufLen - 1 && printable(s, n);
}

bool netPassValid(const char* s) {
  if (!s || s[0] == '\0') return true;   // an open network
  return apPassValid(s);
}

void apPassFromEntropy(const uint8_t rnd[kApPassEntropyBytes], char out[kApPassLen + 1]) {
  const char* const set = "0123456789abcdefghjkmnpqrstvwxyz";
  size_t o = 0;
  for (size_t i = 0; i < kApPassEntropyBytes; ++i) {
    if (i > 0 && i % 4 == 0) out[o++] = '-';
    out[o++] = set[rnd[i] & 31u];
  }
  out[o] = '\0';
}

size_t wifiQrPayload(const char* ssid, const char* pass, char* out, size_t cap) {
  if (!out || cap == 0) return 0;
  if (!ssid || !pass || ssid[0] == '\0') { out[0] = '\0'; return 0; }
  Sink k{out, cap, 0, true};
  k.puts("WIFI:T:WPA;S:");
  qrField(&k, ssid);
  k.puts(";P:");
  qrField(&k, pass);
  k.puts(";;");
  return k.finish();
}

size_t jsonEscape(const char* in, char* out, size_t cap) {
  if (!out || cap == 0) return 0;
  if (!in) { out[0] = '\0'; return 0; }
  const char* const hex = "0123456789abcdef";
  Sink k{out, cap, 0, true};
  for (; *in; ++in) {
    const uint8_t c = (uint8_t)*in;
    switch (c) {
      case '"':  k.puts("\\\""); break;
      case '\\': k.puts("\\\\"); break;
      case '\n': k.puts("\\n"); break;
      case '\r': k.puts("\\r"); break;
      case '\t': k.puts("\\t"); break;
      case '\b': k.puts("\\b"); break;
      case '\f': k.puts("\\f"); break;
      default:
        if (c < 0x20) {
          k.puts("\\u00");
          k.put(hex[c >> 4]);
          k.put(hex[c & 15u]);
        } else {
          k.put((char)c);
        }
    }
  }
  return k.finish();
}

void secureZero(void* p, size_t n) {
  volatile uint8_t* q = static_cast<volatile uint8_t*>(p);
  for (size_t i = 0; i < n; ++i) q[i] = 0;
}

}  // namespace app

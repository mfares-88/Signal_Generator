// core/link_ws/Ws.cpp - see Ws.h.
#include "link_ws/Ws.h"

#include <string.h>

#include "link_ws/Sha1.h"

namespace ws {
namespace {

// ---- text helpers ---------------------------------------------------------------------------------

char lower(char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; }

bool ieq(const char* a, size_t an, const char* b) {   // ASCII case-insensitive equality with a C string
  size_t i = 0;
  for (; i < an && b[i] != 0; ++i)
    if (lower(a[i]) != lower(b[i])) return false;
  return i == an && b[i] == 0;
}

bool eq(const char* a, size_t an, const char* b) {
  const size_t bn = strlen(b);
  return an == bn && memcmp(a, b, an) == 0;
}

struct Span { const char* p; size_t n; };

Span trim(Span s) {
  while (s.n > 0 && (s.p[0] == ' ' || s.p[0] == '\t')) { ++s.p; --s.n; }
  while (s.n > 0 && (s.p[s.n - 1] == ' ' || s.p[s.n - 1] == '\t')) --s.n;
  return s;
}

// A comma-separated token list holds `token` (case-insensitive).
bool hasToken(Span v, const char* token) {
  size_t i = 0;
  while (i <= v.n) {
    size_t j = i;
    while (j < v.n && v.p[j] != ',') ++j;
    const Span t = trim({v.p + i, j - i});
    if (ieq(t.p, t.n, token)) return true;
    i = j + 1;
  }
  return false;
}

bool originAllowed(Span v) {
  const char* hosts[2] = {"http://127.0.0.1", "http://localhost"};
  for (const char* h : hosts) {
    const size_t hn = strlen(h);
    if (v.n < hn || memcmp(v.p, h, hn) != 0) continue;
    if (v.n == hn) return true;
    if (v.p[hn] != ':') return false;
    const size_t digits = v.n - hn - 1;
    if (digits < 1 || digits > 5) return false;
    uint32_t port = 0;
    for (size_t k = hn + 1; k < v.n; ++k) {
      if (v.p[k] < '0' || v.p[k] > '9') return false;
      port = port * 10 + uint32_t(v.p[k] - '0');
    }
    return port <= 65535;
  }
  return false;
}

int b64v(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

// A Sec-WebSocket-Key is 16 bytes in base64: 22 symbols and "==", the last symbol's low 4 bits zero.
bool keyValid(Span k) {
  if (k.n != 24 || k.p[22] != '=' || k.p[23] != '=') return false;
  for (size_t i = 0; i < 22; ++i)
    if (b64v(k.p[i]) < 0) return false;
  return (b64v(k.p[21]) & 0x0F) == 0;
}

constexpr char kAlpha[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void accept28(const uint8_t d[20], char out[28]) {
  size_t o = 0;
  for (size_t i = 0; i < 18; i += 3) {
    const uint32_t v = (uint32_t(d[i]) << 16) | (uint32_t(d[i + 1]) << 8) | d[i + 2];
    out[o++] = kAlpha[(v >> 18) & 63];
    out[o++] = kAlpha[(v >> 12) & 63];
    out[o++] = kAlpha[(v >> 6) & 63];
    out[o++] = kAlpha[v & 63];
  }
  const uint32_t v = (uint32_t(d[18]) << 16) | (uint32_t(d[19]) << 8);
  out[o++] = kAlpha[(v >> 18) & 63];
  out[o++] = kAlpha[(v >> 12) & 63];
  out[o++] = kAlpha[(v >> 6) & 63];
  out[o++] = '=';
}

size_t put(char* out, size_t cap, size_t at, const char* s, size_t n) {
  if (at + n > cap) return cap + 1;
  memcpy(out + at, s, n);
  return at + n;
}

size_t errorReply(int status, char* out, size_t cap) {
  const char* head = status == 403 ? "HTTP/1.1 403 Forbidden\r\n"
                   : status == 404 ? "HTTP/1.1 404 Not Found\r\n"
                                   : "HTTP/1.1 400 Bad Request\r\n";
  const char* tail = "Connection: close\r\nContent-Length: 0\r\n\r\n";
  size_t at = put(out, cap, 0, head, strlen(head));
  at = put(out, cap, at, tail, strlen(tail));
  return at > cap ? 0 : at;
}

constexpr size_t kMaxHead = 1024;
constexpr char kGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

}  // namespace

size_t handshakeReply(const char* request, size_t n, char* out, size_t cap, int* http_status) {
  int status = 400;
  Span key = {nullptr, 0};
  bool path_ok = false, up = false, conn = false, ver = false, origin_ok = true, dup = false, have_key = false;
  bool line_ok = false;
  if (n >= 4 && n <= kMaxHead && memcmp(request + n - 4, "\r\n\r\n", 4) == 0) {
    size_t at = 0;
    bool first = true, syntax = true;
    while (at < n - 2) {
      size_t e = at;
      while (e + 1 < n && !(request[e] == '\r' && request[e + 1] == '\n')) ++e;
      const Span line = {request + at, e - at};
      at = e + 2;
      if (first) {
        first = false;
        // "GET <path> HTTP/1.1"
        if (line.n < 14 || memcmp(line.p, "GET /", 5) != 0 || memcmp(line.p + line.n - 9, " HTTP/1.1", 9) != 0) { syntax = false; break; }
        const Span path = {line.p + 4, line.n - 4 - 9};
        for (size_t k = 0; k < path.n; ++k)
          if (path.p[k] == ' ' || path.p[k] < 0x21) syntax = false;
        path_ok = eq(path.p, path.n, "/ws");
        line_ok = syntax;
        continue;
      }
      if (line.n == 0) continue;
      size_t c = 0;
      while (c < line.n && line.p[c] != ':') ++c;
      if (c == line.n || c == 0) { syntax = false; break; }
      const Span name = {line.p, c};
      const Span val = trim({line.p + c + 1, line.n - c - 1});
      if (ieq(name.p, name.n, "upgrade")) {
        if (up) dup = true;
        up = ieq(val.p, val.n, "websocket");
      } else if (ieq(name.p, name.n, "connection")) {
        if (hasToken(val, "upgrade")) conn = true;
      } else if (ieq(name.p, name.n, "sec-websocket-key")) {
        if (have_key) dup = true;
        have_key = true;
        key = val;
      } else if (ieq(name.p, name.n, "sec-websocket-version")) {
        if (ver) dup = true;
        ver = eq(val.p, val.n, "13");
      } else if (ieq(name.p, name.n, "origin")) {
        if (!originAllowed(val)) origin_ok = false;
      }
    }
    if (!syntax || !line_ok) {
      status = 400;
    } else if (!path_ok) {
      status = 404;
    } else if (!up || !conn || !ver || !have_key || dup || !keyValid(key)) {
      status = 400;
    } else if (!origin_ok) {
      status = 403;
    } else {
      status = 101;
    }
  }
  *http_status = status;
  if (status != 101) return errorReply(status, out, cap);
  uint8_t cat[24 + 36];
  memcpy(cat, key.p, 24);
  memcpy(cat + 24, kGuid, 36);
  uint8_t dig[20];
  sha1(cat, sizeof cat, dig);
  char acc[28];
  accept28(dig, acc);
  size_t o = 0;
  const char* h1 = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ";
  o = put(out, cap, o, h1, strlen(h1));
  o = put(out, cap, o, acc, 28);
  o = put(out, cap, o, "\r\n\r\n", 4);
  return o > cap ? 0 : o;
}

// ---- frames from the client -------------------------------------------------------------------------

namespace {

constexpr uint8_t kHeader = 0, kPayload = 1, kDead = 2;

Feed fail(Decoder* d, uint16_t code) {
  d->state = kDead;
  d->close_code = code;
  return code == 1009 ? Feed::TooBig : Feed::Bad;
}

// Checks of the first two header bytes. Returns 0 when fine, else the close code.
uint16_t firstBytes(const Decoder* d) {
  const uint8_t b0 = d->hdr[0], b1 = d->hdr[1];
  const uint8_t op = b0 & 0x0F;
  if ((b0 & 0x70) != 0) return 1002;
  if ((b1 & 0x80) == 0) return 1002;                       // the client must mask
  if (op != 0 && op != 1 && op != 2 && op != 8 && op != 9 && op != 10) return 1002;
  if (op == 2) return 1003;
  if (op >= 8) {
    if ((b0 & 0x80) == 0) return 1002;                     // a control frame is not fragmented
    if ((b1 & 0x7F) > 125) return 1002;
  }
  if (op == 0 && !d->msg_open) return 1002;
  if (op == 1 && d->msg_open) return 1002;
  return 0;
}

}  // namespace

void decoderInit(Decoder* d, uint8_t* buf, size_t cap) {
  memset(d, 0, sizeof *d);
  d->buf = buf;
  d->cap = uint32_t(cap);
}

Feed feed(Decoder* d, const uint8_t* in, size_t n, size_t* used, const char** text, size_t* text_len) {
  size_t i = 0;
  *used = 0;
  *text = nullptr;
  *text_len = 0;
  if (d->reset_pending) {
    d->reset_pending = 0;
    d->len = 0;
  }
  for (;;) {
    if (d->state == kDead) return d->close_code == 1009 ? Feed::TooBig : Feed::Bad;
    if (d->state == kHeader) {
      size_t need = 2;
      for (;;) {
        if (d->hlen >= 2) {
          const uint8_t l7 = d->hdr[1] & 0x7F;
          need = 2 + (l7 == 126 ? 2 : l7 == 127 ? 8 : 0) + 4;
        }
        if (d->hlen >= need) break;
        if (i >= n) { *used = i; return Feed::NeedMore; }
        d->hdr[d->hlen++] = in[i++];
        if (d->hlen == 2) {
          const uint16_t code = firstBytes(d);
          if (code != 0) { *used = i; return fail(d, code); }
        }
      }
      const uint8_t l7 = d->hdr[1] & 0x7F;
      uint32_t plen = l7;
      size_t m = 2;
      if (l7 == 126) {
        plen = (uint32_t(d->hdr[2]) << 8) | d->hdr[3];
        m = 4;
      } else if (l7 == 127) {
        if (d->hdr[2] != 0 || d->hdr[3] != 0 || d->hdr[4] != 0 || d->hdr[5] != 0) { *used = i; return fail(d, 1009); }
        plen = (uint32_t(d->hdr[6]) << 24) | (uint32_t(d->hdr[7]) << 16) | (uint32_t(d->hdr[8]) << 8) | d->hdr[9];
        m = 10;
      }
      memcpy(d->mask, d->hdr + m, 4);
      d->mask_pos = 0;
      d->opcode = d->hdr[0] & 0x0F;
      d->fin = (d->hdr[0] & 0x80) ? 1 : 0;
      d->hlen = 0;
      if (d->opcode == 1) d->len = 0;
      if (d->opcode <= 1 && plen > d->cap - d->len) { *used = i; return fail(d, 1009); }
      d->remaining = plen;
      d->ctl_n = 0;
      d->state = kPayload;
    }
    // payload
    const bool control = d->opcode >= 8;
    size_t take = n - i;
    if (take > d->remaining) take = d->remaining;
    for (size_t k = 0; k < take; ++k) {
      const uint8_t b = uint8_t(in[i + k] ^ d->mask[d->mask_pos]);
      d->mask_pos = uint8_t((d->mask_pos + 1) & 3);
      if (control) d->ctl[d->ctl_n++] = b;
      else d->buf[d->len++] = b;
    }
    i += take;
    d->remaining -= uint32_t(take);
    if (d->remaining > 0) { *used = i; return Feed::NeedMore; }
    d->state = kHeader;
    if (control) {
      if (d->opcode == 10) continue;                       // an unsolicited pong
      *text = reinterpret_cast<const char*>(d->ctl);
      *text_len = d->ctl_n;
      *used = i;
      if (d->opcode == 9) return Feed::Ping;
      if (d->ctl_n == 1) return fail(d, 1002);
      d->close_code = d->ctl_n >= 2 ? uint16_t((uint16_t(d->ctl[0]) << 8) | d->ctl[1]) : uint16_t(1005);
      return Feed::Close;
    }
    if (!d->fin) { d->msg_open = 1; continue; }
    d->msg_open = 0;
    size_t len = d->len;
    while (len > 0 && (d->buf[len - 1] == '\n' || d->buf[len - 1] == '\r')) --len;
    *text = reinterpret_cast<const char*>(d->buf);
    *text_len = len;
    d->reset_pending = 1;
    *used = i;
    return Feed::Text;
  }
}

// ---- frames to the client ---------------------------------------------------------------------------

namespace {

size_t frameHead(uint8_t opcode, size_t n, uint8_t* out) {
  out[0] = uint8_t(0x80 | opcode);
  if (n < 126) { out[1] = uint8_t(n); return 2; }
  if (n < 65536) { out[1] = 126; out[2] = uint8_t(n >> 8); out[3] = uint8_t(n); return 4; }
  out[1] = 127;
  for (int k = 0; k < 8; ++k) out[2 + k] = uint8_t(uint64_t(n) >> (8 * (7 - k)));
  return 10;
}

size_t frame(uint8_t opcode, const uint8_t* p, size_t n, uint8_t* out, size_t cap) {
  const size_t head = n < 126 ? 2 : (n < 65536 ? 4 : 10);
  if (cap < head + n) return 0;
  frameHead(opcode, n, out);
  if (n != 0) memcpy(out + head, p, n);
  return head + n;
}

}  // namespace

size_t frameText(const char* text, size_t n, uint8_t* out, size_t cap) {
  return frame(1, reinterpret_cast<const uint8_t*>(text), n, out, cap);
}

size_t frameClose(uint16_t code, uint8_t* out, size_t cap) {
  const uint8_t p[2] = {uint8_t(code >> 8), uint8_t(code)};
  return frame(8, p, 2, out, cap);
}

size_t framePong(const char* payload, size_t n, uint8_t* out, size_t cap) {
  if (n > 125) return 0;
  return frame(10, reinterpret_cast<const uint8_t*>(payload), n, out, cap);
}

}  // namespace ws

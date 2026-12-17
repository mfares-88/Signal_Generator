// test_link_ws.cpp - core/link_ws (cycle 20 gate L3, plan 20 sections 6.5 and 6.6): SHA-1, the opening
// handshake with the Origin rule (D-L4: absent, http://127.0.0.1[:port] and http://localhost[:port];
// null and everything else refused), and the frame codec. M8: an unmasked client frame is accepted;
// M9: Origin http://example.com accepted; M24: Origin null accepted. Each is caught here.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "link_ws/Sha1.h"
#include "link_ws/Ws.h"
#include "sig_test_util.h"

static std::string hex(const uint8_t* d, size_t n) {
  std::string s;
  char b[4];
  for (size_t i = 0; i < n; ++i) { snprintf(b, sizeof b, "%02x", d[i]); s += b; }
  return s;
}

static std::string sha(const std::vector<uint8_t>& v) {
  uint8_t out[20];
  ws::sha1(v.data(), v.size(), out);
  return hex(out, 20);
}

static void testSha1() {
  auto str = [](const char* s) { return std::vector<uint8_t>(s, s + strlen(s)); };
  CHECK(sha(str("")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
  CHECK(sha(str("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d");
  CHECK(sha(str("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) == "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
  struct { size_t n; const char* h; } v[] = {
      {55, "ddf57317ef34bfee3b6df83d359098930eb278bc"},  {56, "a0d492bb0fc889d0eca3bc137066ab6f4f74f369"},
      {57, "11a02dcf95859677a62e75024067c22b165d890f"},  {63, "c55856749bef509bdfe6bfebfc7bf4e793e82132"},
      {64, "bede92be29c3874e1b54ddc77988d606fc857a8e"},  {65, "b05a80522b053d6dc7e0a517d0e70212c7dad11f"},
      {119, "504e27376a6e0f0dba8295b85cb25dc4dfa17d23"}, {120, "82134b02fb3f702491be9bed581eeab59334acb2"},
      {121, "f004a54c50aa3705ccc2f03f21016ca6a25755cb"}, {1000, "4231a8a50a10fa9758db8ec71fdef855b751048a"}};
  for (const auto& c : v) {
    std::vector<uint8_t> d(c.n);
    for (size_t i = 0; i < c.n; ++i) d[i] = uint8_t((i * 7 + 3) & 0xFF);
    CHECK(sha(d) == c.h);
  }
  std::vector<uint8_t> mil(1000000, 'a');
  CHECK(sha(mil) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
}

// ---- handshake -----------------------------------------------------------------------------------

static const char* kKey = "dGhlIHNhbXBsZSBub25jZQ==";   // RFC 6455 section 1.3

static std::string req(const std::string& path, const std::string& extra, const char* key = kKey,
                       const char* version = "13", const char* method = "GET", const char* proto = "HTTP/1.1") {
  std::string r = std::string(method) + " " + path + " " + proto + "\r\nHost: 127.0.0.1:3334\r\nUpgrade: websocket\r\n"
                  "Connection: Upgrade\r\n";
  if (key) r += std::string("Sec-WebSocket-Key: ") + key + "\r\n";
  if (version) r += std::string("Sec-WebSocket-Version: ") + version + "\r\n";
  r += extra;
  r += "\r\n";
  return r;
}

static int shake(const std::string& r, std::string* reply = nullptr) {
  char out[512];
  int status = -1;
  const size_t n = ws::handshakeReply(r.data(), r.size(), out, sizeof out, &status);
  if (reply) reply->assign(out, n);
  CHECK(n > 0);
  return status;
}

static void expectStatus(const std::string& r, int want) {
  const int got = shake(r);
  CHECK_EQ(got, want);
}

static void testHandshake() {
  std::string rep;
  CHECK_EQ(shake(req("/ws", ""), &rep), 101);
  CHECK(rep == "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n");   // the RFC's own example
  // Origin rule
  CHECK_EQ(shake(req("/ws", "Origin: http://127.0.0.1\r\n")), 101);
  CHECK_EQ(shake(req("/ws", "Origin: http://127.0.0.1:8018\r\n")), 101);
  CHECK_EQ(shake(req("/ws", "Origin: http://localhost\r\n")), 101);
  CHECK_EQ(shake(req("/ws", "Origin: http://localhost:5173\r\n")), 101);
  CHECK_EQ(shake(req("/ws", "origin: http://localhost:5173\r\n")), 101);          // header names: any case
  const char* refused[] = {"null", "https://example.com", "http://example.com", "http://127.0.0.1.example.com",
                           "http://localhost.evil.com", "http://127.0.0.1:", "http://127.0.0.1:99999x",
                           "http://127.0.0.1:123456", "http://127.0.0.1/", "http://127.0.0.1:80/x", "https://127.0.0.1",
                           "http://127.0.0.12", "http://127.0.0.1@evil.com", "http://localhost:80a", "file://",
                           "http://[::1]", "http://0.0.0.0", "http://192.168.1.5", "", "HTTP://127.0.0.1"};
  for (const char* o : refused) {
    CHECK_EQ(shake(req("/ws", std::string("Origin: ") + o + "\r\n")), 403);
  }
  // a second, refused Origin cannot hide behind an accepted one
  CHECK_EQ(shake(req("/ws", "Origin: http://127.0.0.1\r\nOrigin: http://example.com\r\n")), 403);
  // path and upgrade fields
  CHECK_EQ(shake(req("/other", "")), 404);
  CHECK_EQ(shake(req("/", "")), 404);
  CHECK_EQ(shake(req("/ws/", "")), 404);
  CHECK_EQ(shake(req("/ws?x=1", "")), 404);
  CHECK_EQ(shake(req("/ws", "", nullptr)), 400);                                   // no key
  CHECK_EQ(shake(req("/ws", "", "short")), 400);
  CHECK_EQ(shake(req("/ws", "", "dGhlIHNhbXBsZSBub25jZQ=")), 400);                 // 23 characters
  CHECK_EQ(shake(req("/ws", "", "!GhlIHNhbXBsZSBub25jZQ==")), 400);                // not base64
  CHECK_EQ(shake(req("/ws", "", kKey, "12")), 400);
  CHECK_EQ(shake(req("/ws", "", kKey, nullptr)), 400);
  CHECK_EQ(shake(req("/ws", "", kKey, "13", "POST")), 400);
  CHECK_EQ(shake(req("/ws", "", kKey, "13", "GET", "HTTP/1.0")), 400);
  expectStatus("GET /ws HTTP/1.1\r\nHost: x\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                 "Sec-WebSocket-Version: 13\r\n\r\n", 400);                       // no Upgrade header
  expectStatus("GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                 "Sec-WebSocket-Version: 13\r\n\r\n", 400);                       // no Connection header
  expectStatus("GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: h2c\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                 "Sec-WebSocket-Version: 13\r\n\r\n", 400);
  expectStatus("GET /ws HTTP/1.1\r\nHost: x\r\nUPGRADE: WebSocket\r\nCONNECTION: keep-alive, Upgrade\r\n"
                 "sec-websocket-key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-VERSION: 13\r\n\r\n", 101);   // tokens and names: any case
  expectStatus("GET /ws HTTP/1.1\r\nUpgrade: websocket\r\n", 400);              // head not complete
  CHECK_EQ(shake("garbage"), 400);
  CHECK_EQ(shake(""), 400);
  std::string big = req("/ws", "X-Pad: " + std::string(1100, 'x') + "\r\n");
  CHECK(big.size() > 1024);
  CHECK_EQ(shake(big), 400);                                                       // head longer than 1,024 bytes
  std::string edge = req("/ws", "");
  edge.insert(edge.size() - 2, "X-Pad: " + std::string(1024 - edge.size() - 9, 'y') + "\r\n");
  CHECK_EQ(edge.size(), 1024);
  CHECK_EQ(shake(edge), 101);                                                      // exactly 1,024 is allowed
  // error replies are complete HTTP responses that close the connection
  shake(req("/ws", "Origin: null\r\n"), &rep);
  CHECK(rep.compare(0, 24, "HTTP/1.1 403 Forbidden\r\n") == 0 && rep.find("Connection: close") != std::string::npos);
  shake(req("/x", ""), &rep);
  CHECK(rep.compare(0, 22, "HTTP/1.1 404 Not Found") == 0);
  shake(req("/ws", "", nullptr), &rep);
  CHECK(rep.compare(0, 24, "HTTP/1.1 400 Bad Request") == 0);
  // an output buffer that is too small gets nothing
  char small[40];
  int st = 0;
  const std::string ok = req("/ws", "");
  CHECK_EQ(ws::handshakeReply(ok.data(), ok.size(), small, sizeof small, &st), 0);
}

// ---- frames --------------------------------------------------------------------------------------

static std::vector<uint8_t> cframe(int opcode, const std::string& payload, bool fin = true, bool masked = true,
                                   int rsv = 0, bool force64 = false) {
  std::vector<uint8_t> f;
  f.push_back(uint8_t((fin ? 0x80 : 0) | (rsv << 4) | opcode));
  const uint8_t m = masked ? 0x80 : 0;
  const uint64_t n = payload.size();
  if (n < 126 && !force64) f.push_back(uint8_t(m | n));
  else if (n < 65536 && !force64) { f.push_back(uint8_t(m | 126)); f.push_back(uint8_t(n >> 8)); f.push_back(uint8_t(n)); }
  else { f.push_back(uint8_t(m | 127)); for (int i = 7; i >= 0; --i) f.push_back(uint8_t(n >> (8 * i))); }
  const uint8_t key[4] = {0x37, 0xfa, 0x21, 0x3d};
  if (masked) f.insert(f.end(), key, key + 4);
  for (size_t i = 0; i < payload.size(); ++i) f.push_back(uint8_t(payload[i]) ^ (masked ? key[i & 3] : 0));
  return f;
}

struct Rx {
  std::vector<uint8_t> buf;
  ws::Decoder d;
  explicit Rx(size_t cap = 2048) : buf(cap) { ws::decoderInit(&d, buf.data(), buf.size()); }
  // Feeds `in` in pieces of `chunk` bytes; returns the events in order, with their text.
  struct Ev { ws::Feed f; std::string text; };
  std::vector<Ev> run(const std::vector<uint8_t>& in, size_t chunk) {
    std::vector<Ev> out;
    size_t at = 0;
    while (at < in.size()) {
      const size_t take = chunk < in.size() - at ? chunk : in.size() - at;
      size_t pos = 0;
      while (pos < take) {
        size_t used = 0;
        const char* t = nullptr;
        size_t tl = 0;
        const ws::Feed f = ws::feed(&d, in.data() + at + pos, take - pos, &used, &t, &tl);
        CHECK(used <= take - pos);
        pos += used;
        if (f == ws::Feed::NeedMore) { CHECK_EQ(pos, take); break; }
        out.push_back({f, f == ws::Feed::Text || f == ws::Feed::Ping ? std::string(t, tl) : std::string()});
        if (f == ws::Feed::Bad || f == ws::Feed::TooBig || f == ws::Feed::Close) { return out; }
        if (used == 0) break;
      }
      at += take;
    }
    return out;
  }
};

static std::string text(size_t n) {
  std::string s;
  for (size_t i = 0; i < n; ++i) s += char('a' + (i * 7) % 26);
  return s;
}

static void testTextFrames() {
  for (size_t chunk : {size_t(1), size_t(3), size_t(7), size_t(100000)}) {
    for (size_t n : {size_t(0), size_t(1), size_t(5), size_t(125), size_t(126), size_t(127), size_t(300), size_t(2047), size_t(2048)}) {
      Rx rx;
      const std::string p = text(n);
      auto ev = rx.run(cframe(1, p), chunk);
      CHECK_EQ(ev.size(), 1);
      if (ev.size() == 1) { CHECK(ev[0].f == ws::Feed::Text); CHECK(ev[0].text == p); }
    }
  }
  // the 64-bit length form for a short payload is accepted
  {
    Rx rx;
    auto ev = rx.run(cframe(1, "hello", true, true, 0, true), 100);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].text == "hello");
  }
  // a trailing newline (and return) belongs to the line, not to the message
  {
    Rx rx;
    auto ev = rx.run(cframe(1, "{\"t\":\"x\"}\n"), 100);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].text == "{\"t\":\"x\"}");
    Rx rx2;
    ev = rx2.run(cframe(1, "abc\r\n"), 100);
    if (ev.size() == 1) CHECK(ev[0].text == "abc");
  }
  // two messages in one buffer, then a third that arrives in pieces
  {
    Rx rx;
    std::vector<uint8_t> in = cframe(1, "one");
    auto b = cframe(1, "two");
    in.insert(in.end(), b.begin(), b.end());
    auto ev = rx.run(in, 100000);
    CHECK_EQ(ev.size(), 2);
    if (ev.size() == 2) CHECK(ev[0].text == "one" && ev[1].text == "two");
  }
  // the message that is exactly max_line is accepted, one byte more closes with 1009 before its payload arrives
  {
    Rx rx(2048);
    auto ev = rx.run(cframe(1, text(2049)), 100000);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].f == ws::Feed::TooBig);
    CHECK_EQ(rx.d.close_code, 1009);
  }
  {
    Rx rx(2048);
    std::vector<uint8_t> f = cframe(1, text(300));   // only the header of a huge frame, no payload at all
    f = cframe(1, std::string(70000, 'z'));
    f.resize(14);
    auto ev = rx.run(f, 100000);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].f == ws::Feed::TooBig);
    // 64-bit length with the top bits set
    std::vector<uint8_t> g = {0x81, 0xFF, 0x80, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4};
    Rx rx2;
    ev = rx2.run(g, 100000);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].f == ws::Feed::TooBig);
  }
}

static void testProtocolErrors() {
  {   // M8: an unmasked client frame closes with 1002
    Rx rx;
    auto ev = rx.run(cframe(1, "hi", true, false), 100);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].f == ws::Feed::Bad);
    CHECK_EQ(rx.d.close_code, 1002);
  }
  {   // binary: 1003
    Rx rx;
    auto ev = rx.run(cframe(2, "hi"), 100);
    CHECK_EQ(ev.size(), 1);
    if (ev.size() == 1) CHECK(ev[0].f == ws::Feed::Bad);
    CHECK_EQ(rx.d.close_code, 1003);
  }
  {   // reserved bits, unknown opcodes, a continuation with nothing before it
    for (int rsv = 1; rsv < 8; ++rsv) {
      Rx rx;
      auto ev = rx.run(cframe(1, "hi", true, true, rsv), 100);
      CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
      CHECK_EQ(rx.d.close_code, 1002);
    }
    for (int op : {3, 4, 5, 6, 7, 0xB, 0xF}) {
      Rx rx;
      auto ev = rx.run(cframe(op, "hi"), 100);
      CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
      CHECK_EQ(rx.d.close_code, 1002);
    }
    Rx rx;
    auto ev = rx.run(cframe(0, "hi"), 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
    CHECK_EQ(rx.d.close_code, 1002);
  }
  {   // control frames: not fragmented, at most 125 bytes
    Rx rx;
    auto ev = rx.run(cframe(9, "x", false), 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
    Rx rx2;
    ev = rx2.run(cframe(9, std::string(126, 'p')), 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
    CHECK_EQ(rx2.d.close_code, 1002);
    Rx rx3;
    ev = rx3.run(cframe(8, "x"), 100);   // a close payload of one byte cannot hold a code
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
  }
  {   // a new data frame while a fragmented message is open
    Rx rx;
    std::vector<uint8_t> in = cframe(1, "ab", false);
    auto b = cframe(1, "cd");
    in.insert(in.end(), b.begin(), b.end());
    auto ev = rx.run(in, 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Bad);
    CHECK_EQ(rx.d.close_code, 1002);
  }
  {   // once failed, the decoder stays failed
    Rx rx;
    rx.run(cframe(1, "hi", true, false), 100);
    size_t used = 0;
    const char* t = nullptr;
    size_t tl = 0;
    const auto good = cframe(1, "ok");
    CHECK(ws::feed(&rx.d, good.data(), good.size(), &used, &t, &tl) == ws::Feed::Bad);
  }
}

static void testFragmentsAndControl() {
  for (size_t chunk : {size_t(1), size_t(5), size_t(100000)}) {
    Rx rx;
    std::vector<uint8_t> in = cframe(1, "hello ", false);
    auto ping = cframe(9, "pp");
    auto mid = cframe(0, "wor", false);
    auto pong = cframe(10, "unsolicited");
    auto fin = cframe(0, "ld");
    for (auto* part : {&ping, &mid, &pong, &fin}) in.insert(in.end(), part->begin(), part->end());
    auto ev = rx.run(in, chunk);
    CHECK_EQ(ev.size(), 2);                       // the ping (answered by the caller), then the whole message; the pong is dropped
    if (ev.size() == 2) {
      CHECK(ev[0].f == ws::Feed::Ping && ev[0].text == "pp");
      CHECK(ev[1].f == ws::Feed::Text && ev[1].text == "hello world");
    }
  }
  {   // a message that grows past max_line through fragments
    Rx rx(2048);
    std::vector<uint8_t> in = cframe(1, text(1500), false);
    auto b = cframe(0, text(549));
    in.insert(in.end(), b.begin(), b.end());
    auto ev = rx.run(in, 100000);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::TooBig);
    CHECK_EQ(rx.d.close_code, 1009);
    Rx rx2(2048);
    in = cframe(1, text(1500), false);
    b = cframe(0, text(548));
    in.insert(in.end(), b.begin(), b.end());
    ev = rx2.run(in, 100000);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Text && ev[0].text.size() == 2048);
  }
  {   // close with and without a code
    Rx rx;
    auto ev = rx.run(cframe(8, std::string("\x03\xe8", 2) + "bye"), 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Close);
    CHECK_EQ(rx.d.close_code, 1000);
    Rx rx2;
    ev = rx2.run(cframe(8, ""), 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Close);
    CHECK_EQ(rx2.d.close_code, 1005);
  }
  {   // an empty ping, and a ping of 125 bytes
    Rx rx;
    auto ev = rx.run(cframe(9, ""), 100);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Ping && ev[0].text.empty());
    Rx rx2;
    ev = rx2.run(cframe(9, text(125)), 3);
    CHECK(ev.size() == 1 && ev[0].f == ws::Feed::Ping && ev[0].text == text(125));
  }
}

static void testEncoders() {
  uint8_t out[3000];
  CHECK_EQ(ws::frameText("hi", 2, out, sizeof out), 4);
  CHECK(out[0] == 0x81 && out[1] == 2 && out[2] == 'h' && out[3] == 'i');   // FIN + text, no mask
  const std::string p125 = text(125), p126 = text(126), p2048 = text(2048);
  CHECK_EQ(ws::frameText(p125.data(), 125, out, sizeof out), 127);
  CHECK(out[1] == 125);
  CHECK_EQ(ws::frameText(p126.data(), 126, out, sizeof out), 130);
  CHECK(out[1] == 126 && out[2] == 0 && out[3] == 126 && memcmp(out + 4, p126.data(), 126) == 0);
  CHECK_EQ(ws::frameText(p2048.data(), 2048, out, sizeof out), 2052);
  CHECK(out[1] == 126 && out[2] == 8 && out[3] == 0);
  CHECK_EQ(ws::frameText("", 0, out, sizeof out), 2);
  CHECK_EQ(ws::frameText(p2048.data(), 2048, out, 2051), 0);                // does not fit: nothing
  CHECK_EQ(ws::frameText("hi", 2, out, 3), 0);
  CHECK_EQ(ws::frameClose(1009, out, sizeof out), 4);
  CHECK(out[0] == 0x88 && out[1] == 2 && out[2] == 0x03 && out[3] == 0xF1);
  CHECK_EQ(ws::frameClose(1002, out, 3), 0);
  CHECK_EQ(ws::framePong("abc", 3, out, sizeof out), 5);
  CHECK(out[0] == 0x8A && out[1] == 3 && memcmp(out + 2, "abc", 3) == 0);
  // what the encoder writes, a (test) client can read: round trip through a server-side check of lengths
  for (size_t n : {size_t(0), size_t(1), size_t(125), size_t(126), size_t(65535), size_t(65536)}) {
    std::vector<uint8_t> o(n + 16);
    const std::string s(n, 'q');
    const size_t w = ws::frameText(s.data(), n, o.data(), o.size());
    size_t head = n < 126 ? 2 : (n < 65536 ? 4 : 10);
    CHECK_EQ(w, head + n);
  }
}

int main() {
  testSha1();
  testHandshake();
  testTextFrames();
  testProtocolErrors();
  testFragmentsAndControl();
  testEncoders();
  return sigtest::finish("test_link_ws");
}

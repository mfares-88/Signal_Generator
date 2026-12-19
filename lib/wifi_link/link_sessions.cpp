// lib/wifi_link/link_sessions.cpp - see link_sessions.h (cycle 20 gate FW2).
//
// The behaviour of a connection is that of sim/device/main.cpp (Client, feedTcp, feedWsFrames, feedWs), which the
// protocol fixtures check on the host; here it runs over Arduino NetworkServer / NetworkClient with fixed buffers.
//
// Two connections at once, one per port (contract §6.5). What a connection keeps between two polls is its own: its
// session, its TCP line or its WebSocket message and decoder. What lives only while one request is handled is
// shared: the read chunk, the session's copy of the request, the record, the reply and the outgoing frame. That is
// correct because one task runs both connections and handles one request at a time to its end (a profile command
// blocks this task in app_bus::callFromLink; nothing else of this file runs meanwhile), and because a session
// keeps no pointer into those buffers between two requests (linkp::onLine copies the frame, decodes and replies
// within the call).
//
// Secrets (plan 20 D-W19, secrets 2): a request line can hold a network password (protocol-1 provision) and an
// outgoing link frame can hold the SoftAP password. Every buffer that held one is wiped with app::secureZero once
// the line or message has been handled: the read chunk, the TCP line, the WebSocket message, the session's copy,
// the outgoing message and its frame; a connection's own buffers again when it ends or is replaced.
//
// APIs checked against arduino-esp32 3.3.13 (libraries/Network/src): NetworkServer(port, max_clients), begin,
// setNoDelay, hasClient, accept (NetworkServer.h:44-60, NetworkServer.cpp:41-166); NetworkClient available,
// read(buf, size) (non-blocking: NetworkClientRxBuffer::read and fillBuffer use recv(MSG_DONTWAIT),
// NetworkClient.cpp:65-133, 522-543), write(buf, size), connected, stop, setNoDelay, localIP
// (NetworkClient.h:61-111); one socket per NetworkClient, closed with its last copy (shared handle).
// heap_caps_calloc (esp_heap_caps.h:188, IDF 5.5 libs of the framework).
#include "link_sessions.h"

#include <string.h>

#include <Arduino.h>
#include <NetworkClient.h>
#include <NetworkServer.h>
#include <esp_heap_caps.h>

#include "AppBus.h"
#include "app_core/Net.h"
#include "app_core/UiPolicy.h"
#include "board.h"
#include "link_proto/Line.h"
#include "link_proto/Session.h"
#include "link_ws/Ws.h"
#include "rec_store/PackStore.h"
#include "store_fw.h"

namespace link_sessions {
namespace {

constexpr size_t   kRecCap     = 1300;            // >= rec_max 1,247 (linkp::Buffers)
constexpr size_t   kRxChunk    = 512;             // bytes taken from the socket per read
constexpr uint32_t kRxReadsMax = 8;               // reads per connection per poll (bounded work per loop turn)
constexpr size_t   kHeadMax    = 1024;            // HTTP request head (plan 20 §6.5); one byte more is refused
constexpr size_t   kAsmCap     = kWsMsgMax;       // one outgoing message (link_sessions.h); scanRes is bounded to it
constexpr uint32_t kUpgradeMs  = 3000;            // an upgrade that has not sent its head by then is closed
constexpr size_t   kMiniLine   = 256;             // protocol-1 line without PSRAM: 255 bytes, as before cycle 20
constexpr const char* kFwName  = "siggen-s3-c20";
// The protocol-1 verbs this firmware serves (caps.verbs); comp answers "unsupported" and is not listed.
constexpr const char* kVerbs =
    "hello,list,scan,provision,forgetWifi,rpm,start,stop,invert,selBuiltin,selNamed,loadDsl,sweep,capStart,"
    "capStop,save";

static_assert(kWsMsgMax == linkp::kMaxLine + 512, "kWsMsgMax: max_line + 512");

enum Slot : uint8_t { kSlotTcp = 0, kSlotWs = 1, kSlots = 2 };

// One PSRAM block. Per connection: the session and the input being assembled. Shared: see the file comment.
struct Mem {
  linkp::Session sess[kSlots];                // [kSlotTcp], [kSlotWs]
  linkp::LineAsm la;                          // TCP connection: its line
  char    lab[linkp::kMaxLine + 1];
  ws::Decoder dec;                            // WebSocket connection: its message
  uint8_t msg[linkp::kMaxLine];
  uint8_t asmb[kAsmCap];                      // WebSocket connection: the outgoing message being collected
  char    head[kHeadMax + 2];                 // the pending upgrade's request head, NUL-terminated
  uint8_t rx[kRxChunk];                       // shared: one read from a socket
  char    line[linkp::kMaxLine + 8];          // shared: the session's copy of the request
  uint8_t rec[kRecCap];                       // shared: the session's record
  char    out[linkp::kMaxLine + 8];           // shared: the session's reply
  uint8_t wsout[kAsmCap + 16];                // shared: one WebSocket frame; also the handshake reply
};

// Without PSRAM: protocol 1 on TCP only (D-L19), from the internal heap.
struct Mini {
  linkp::LineAsm la;
  uint8_t rx[64];
  char    lab[kMiniLine];
};

NetworkServer s_tcp(kTcpPort);
NetworkServer s_wss(kWsPort);
NetworkClient s_cl[kSlots];      // one client per port
bool     s_up[kSlots] = {false, false};
NetworkClient s_pend;            // a WebSocket upgrade not yet answered
bool     s_pend_on = false;
uint32_t s_pend_t0 = 0;
uint16_t s_head_len = 0;
int8_t   s_cur = -1;             // the connection whose request, greeting or hello is being handled
uint32_t s_conns = 0;
uint32_t s_conn_id[kSlots] = {0, 0};   // the s_conns value of each slot's connection; 0: none (reply tokens)
uint16_t s_asm_len = 0;
bool     s_asm_over = false;
Mem*     s_m = nullptr;
Mini*    s_mini = nullptr;
Hooks    s_h{};
linkp::Host s_host{};

void emitTo(uint8_t slot, const char* bytes, size_t n);

// ---- linkp::Host: the session's view of the board (wifi_link task) --------------------------------------------
void hEmit(void*, const char* bytes, size_t n) { emit(bytes, n); }

bool hCall(void*, const app::Command& c, app::CallResult* out) { return app_bus::callFromLink(c, out); }

// The store's rows and names come from its row cache (no file read, plan 21.5 D-L25 (a)). The owner writes the
// store only for a profile command, and only this task issues them, waiting in callFromLink meanwhile.
uint32_t hList(void*, uint32_t from, rec::Row* rows, uint32_t max, uint32_t* total, uint32_t* gen) {
  rec::PackStore* ps = link_fw::storeFwStore();
  if (ps == nullptr) {
    *total = 0;
    *gen = 0;
    return 0;
  }
  const rec::Stats st = rec::stats(ps);
  *total = st.records;
  *gen = st.generation;
  return rec::list(ps, from, rows, max);
}

bool hName(void*, const char* key, char out_name[64]) {
  rec::PackStore* ps = link_fw::storeFwStore();
  return ps != nullptr && rec::name(ps, key, out_name) == rec::Err::Ok;
}

void hStatus(void*, app::ProfileStatus* out) { link_fw::storeFwStatus(out); }

void hLegacy(void*, const char* line) {
  if (s_h.legacy) s_h.legacy(line);
}

void hHello2(void*) {
  if (s_h.hello2) s_h.hello2();
}

// What this device is, read at every new connection (the store and the player are fixed after boot, but a
// connection made before FW3 binds the player must not advertise play).
linkp::Caps capsNow() {
  linkp::Caps c;
  memset(&c, 0, sizeof c);
  const board::BoardCaps& bc = board::caps();
  c.fw = kFwName;
  c.board = bc.name;
  c.ui_class = app::uiClassFor(bc.display_width, bc.display_height, bc.display_diag_mm);
  c.proto_min = 1;
  c.proto_max = 2;
  c.store_records = link_fw::kStoreRecords;
  c.store_bytes = link_fw::storeFwMaxBytes();   // the limit in force (store_fw.h room rule); 0 with the store off
  c.list_page = 32;        // contracts/protocol.json limits.list_page
  c.compile_page = 256;    // limits.compile_page (D-L23)
  size_t ev_cap = 0;
  (void)link_fw::storeFwEvents(&ev_cap);
  c.events_max = uint32_t(ev_cap);   // 16,384 whenever the compile buffer exists (with or without the store)
  c.dsl = true;
  c.store = link_fw::storeFwEnabled();
  const bool play = c.store && s_h.profilePlay != nullptr && s_h.profilePlay();
  c.play = play;
  c.phase = play;
  c.wifi = true;
  c.ws = true;
  // D-L21: the table engine at a 1-degree raster, only while a profile can be played on it (G-R2 parity F3):
  // without a player, caps say "events" and 0, and profile.compile applies no raster check.
  c.player_table = play;
  c.player_slots_360 = play ? uint16_t(360) : uint16_t(0);
  c.store_write_running = false;  // D-L22
  c.verbs = kVerbs;
  return c;
}

void sessionStart(uint8_t slot) {
  linkp::Buffers b;
  b.rec = s_m->rec;
  b.rec_cap = kRecCap;
  b.out = s_m->out;
  b.out_cap = linkp::kMaxLine;
  b.ev = link_fw::storeFwEvents(&b.ev_cap);   // one compile buffer per device (D-L17)
  b.line = s_m->line;
  b.line_cap = linkp::kMaxLine + 1;
  linkp::sessionInit(&s_m->sess[slot], capsNow(), b);
}

// ---- buffers ----------------------------------------------------------------------------------------------------
// A connection's own input buffers, wiped and reset when it starts or ends.
void wipeSlot(uint8_t slot) {
  if (s_m != nullptr) {
    if (slot == kSlotTcp) {
      app::secureZero(s_m->lab, sizeof s_m->lab);
      linkp::lineInit(&s_m->la, s_m->lab, sizeof s_m->lab);
    } else {
      app::secureZero(s_m->msg, sizeof s_m->msg);
      app::secureZero(s_m->asmb, sizeof s_m->asmb);
      ws::decoderInit(&s_m->dec, s_m->msg, sizeof s_m->msg);
      s_asm_len = 0;
      s_asm_over = false;
    }
  }
  if (s_mini != nullptr && slot == kSlotTcp) {
    app::secureZero(s_mini->rx, sizeof s_mini->rx);
    app::secureZero(s_mini->lab, sizeof s_mini->lab);
    linkp::lineInit(&s_mini->la, s_mini->lab, sizeof s_mini->lab);
  }
}

void wipePending() {
  if (s_m != nullptr) app::secureZero(s_m->head, sizeof s_m->head);
  s_head_len = 0;
}

// Every byte that is not part of a well-formed UTF-8 sequence (RFC 3629: no overlong form, no surrogate,
// nothing above U+10FFFF) becomes '?'. A browser closes a WebSocket on an invalid text frame (RFC 6455 8.1);
// station and scanned network names are raw bytes. The length does not change, so JSON stays valid.
void utf8Scrub(uint8_t* p, size_t n) {
  size_t i = 0;
  while (i < n) {
    const uint8_t c = p[i];
    if (c < 0x80) { ++i; continue; }
    size_t len = 0;
    uint8_t lo = 0x80, hi = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) len = 2;
    else if (c == 0xE0) { len = 3; lo = 0xA0; }
    else if ((c >= 0xE1 && c <= 0xEC) || c == 0xEE || c == 0xEF) len = 3;
    else if (c == 0xED) { len = 3; hi = 0x9F; }
    else if (c == 0xF0) { len = 4; lo = 0x90; }
    else if (c >= 0xF1 && c <= 0xF3) len = 4;
    else if (c == 0xF4) { len = 4; hi = 0x8F; }
    bool ok = len != 0 && i + len <= n;
    if (ok && (p[i + 1] < lo || p[i + 1] > hi)) ok = false;
    for (size_t k = 2; ok && k < len; ++k)
      if (p[i + k] < 0x80 || p[i + k] > 0xBF) ok = false;
    if (!ok) { p[i] = '?'; ++i; continue; }
    i += len;
  }
}

// ---- connections --------------------------------------------------------------------------------------------------
void dropSlot(uint8_t slot) {
  if (s_up[slot]) s_cl[slot].stop();
  s_cl[slot] = NetworkClient();
  s_up[slot] = false;
  s_conn_id[slot] = 0;
  wipeSlot(slot);
}

// The new connection replaces the client of its own port only (contract §6.5).
void startConn(NetworkClient& c, uint8_t slot) {
  if (s_up[slot]) s_cl[slot].stop();
  wipeSlot(slot);
  s_cl[slot] = c;
  s_up[slot] = true;
  ++s_conns;
  s_conn_id[slot] = s_conns != 0 ? s_conns : 1u;
  s_cl[slot].setNoDelay(true);
  if (s_m != nullptr) sessionStart(slot);
  const int8_t prev = s_cur;
  s_cur = int8_t(slot);
  if (s_h.greet) s_h.greet();   // the greeting on every accepted connection, either transport (plan 20 §6.5)
  s_cur = prev;
}

void rawWrite(uint8_t slot, const uint8_t* p, size_t n) {
  if (s_up[slot] && n > 0) (void)s_cl[slot].write(p, n);
}

void sendClose(uint16_t code) {
  uint8_t f[16];
  const size_t m = ws::frameClose(code, f, sizeof f);
  if (m > 0) rawWrite(kSlotWs, f, m);
  dropSlot(kSlotWs);
}

// A message larger than kWsMsgMax is never dropped in silence (G-R2 parity F1): it is replaced by an error
// ack without id, in the form of the connection's protocol (protocol 1: err text only, m11; protocol 2: with
// code TOO_LARGE). No frame of this firmware reaches the limit today (scanRes is bounded to it, the session's
// replies to max_line); this is the backstop. TCP has no such limit and is unchanged.
constexpr const char* kTooLarge1 = "{\"t\":\"ack\",\"ok\":false,\"err\":\"too large\"}";
constexpr const char* kTooLarge2 = "{\"t\":\"ack\",\"ok\":false,\"err\":\"too large\",\"code\":\"TOO_LARGE\"}";

void flushWs() {
  if (s_asm_over && s_up[kSlotWs]) {
    app::secureZero(s_m->asmb, sizeof s_m->asmb);   // the part collected may hold a secret
    const char* t = s_m->sess[kSlotWs].proto >= 2 ? kTooLarge2 : kTooLarge1;
    s_asm_len = uint16_t(strlen(t));
    memcpy(s_m->asmb, t, s_asm_len);
    s_asm_over = false;
  }
  if (s_asm_len > 0 && s_up[kSlotWs]) {
    utf8Scrub(s_m->asmb, s_asm_len);
    const size_t m = ws::frameText(reinterpret_cast<const char*>(s_m->asmb), s_asm_len, s_m->wsout, sizeof s_m->wsout);
    rawWrite(kSlotWs, s_m->wsout, m);
    app::secureZero(s_m->wsout, m);
  }
  app::secureZero(s_m->asmb, s_asm_len);
  s_asm_len = 0;
  s_asm_over = false;
}

void emitTo(uint8_t slot, const char* bytes, size_t n) {
  if (!s_up[slot]) return;
  if (slot == kSlotTcp) {
    rawWrite(kSlotTcp, reinterpret_cast<const uint8_t*>(bytes), n);
    return;
  }
  size_t at = 0;
  while (at < n && s_up[kSlotWs]) {
    const char* nl = static_cast<const char*>(memchr(bytes + at, '\n', n - at));
    const size_t seg = nl != nullptr ? size_t(nl - (bytes + at)) : n - at;
    if (!s_asm_over && size_t(s_asm_len) + seg <= kAsmCap) {
      memcpy(s_m->asmb + s_asm_len, bytes + at, seg);
      s_asm_len = uint16_t(s_asm_len + seg);
    } else {
      s_asm_over = true;   // larger than one message may be: replaced by the error ack (flushWs)
    }
    at += seg;
    if (nl == nullptr) break;
    ++at;                  // the "\n" ends the message
    flushWs();
  }
}

// ---- input --------------------------------------------------------------------------------------------------------
void handleLine(uint8_t slot, const char* line, size_t n) {
  linkp::onLine(&s_m->sess[slot], s_host, line, n);
  app::secureZero(s_m->line, n + 1 < sizeof s_m->line ? n + 1 : sizeof s_m->line);
}

void feedTcp(const uint8_t* p, size_t n) {
  linkp::LineAsm* la = s_m != nullptr ? &s_m->la : &s_mini->la;
  size_t at = 0;
  while (at < n && s_up[kSlotTcp]) {
    size_t used = 0, ll = 0;
    const char* ln = nullptr;
    const linkp::LineEv e = linkp::lineFeed(la, p + at, n - at, &used, &ln, &ll);
    at += used;
    if (e == linkp::LineEv::Line) {
      if (s_m != nullptr) handleLine(kSlotTcp, ln, ll);
      else if (s_h.legacy) s_h.legacy(ln);
      app::secureZero(la->buf, ll);
    } else if (e == linkp::LineEv::Overflow) {
      app::secureZero(la->buf, la->cap);
      if (s_m != nullptr) linkp::onOverflow(&s_m->sess[kSlotTcp], s_host);   // without PSRAM: dropped, as before
    } else if (used == 0) {
      break;
    }
  }
}

void feedWs(const uint8_t* p, size_t n) {
  size_t at = 0;
  while (at < n && s_up[kSlotWs]) {
    size_t used = 0, tl = 0;
    const char* t = nullptr;
    const ws::Feed e = ws::feed(&s_m->dec, p + at, n - at, &used, &t, &tl);
    at += used;
    if (e == ws::Feed::Text) {
      handleLine(kSlotWs, t, tl);
      app::secureZero(s_m->msg, sizeof s_m->msg);
    } else if (e == ws::Feed::Ping) {
      uint8_t f[140];
      const size_t m = ws::framePong(t, tl, f, sizeof f);
      rawWrite(kSlotWs, f, m);
    } else if (e == ws::Feed::Close) {
      sendClose(s_m->dec.close_code == 1005 ? 1000 : s_m->dec.close_code);
    } else if (e == ws::Feed::Bad) {
      sendClose(s_m->dec.close_code);
    } else if (e == ws::Feed::TooBig) {
      sendClose(1009);
    } else if (used == 0) {
      break;
    }
  }
}

void pumpSlot(uint8_t slot) {
  uint8_t* rx = s_m != nullptr ? s_m->rx : s_mini->rx;
  const size_t cap = s_m != nullptr ? sizeof s_m->rx : sizeof s_mini->rx;
  s_cur = int8_t(slot);
  for (uint32_t k = 0; k < kRxReadsMax && s_up[slot]; ++k) {
    const int avail = s_cl[slot].available();
    if (avail <= 0) break;
    const size_t want = size_t(avail) < cap ? size_t(avail) : cap;
    const int got = s_cl[slot].read(rx, want);
    if (got <= 0) break;
    if (slot == kSlotTcp) feedTcp(rx, size_t(got));
    else feedWs(rx, size_t(got));
    app::secureZero(rx, size_t(got));
  }
  s_cur = -1;
  if (s_up[slot] && !s_cl[slot].connected()) dropSlot(slot);
}

// The upgrade of a WebSocket connection (plan 20 §6.5): the head up to its blank line, at most 1,024 bytes,
// answered by ws::handshakeReply. 101: it becomes the WebSocket client; anything else: answered and closed.
void endPending() {
  s_pend.stop();
  s_pend = NetworkClient();
  s_pend_on = false;
  wipePending();
}

void pumpPending(uint32_t now) {
  if (!s_pend || (uint32_t)(now - s_pend_t0) >= kUpgradeMs) {   // the peer went away, or too slow
    endPending();
    return;
  }
  const int avail = s_pend.available();
  const size_t room = kHeadMax + 1 - s_head_len;
  if (avail > 0 && room > 0) {
    const size_t want = size_t(avail) < room ? size_t(avail) : room;
    const int got = s_pend.read(reinterpret_cast<uint8_t*>(s_m->head) + s_head_len, want);
    if (got > 0) s_head_len = uint16_t(s_head_len + got);
  }
  s_m->head[s_head_len] = 0;
  size_t end = 0;
  bool found = false;
  for (size_t i = 0; i + 3 < s_head_len; ++i) {
    if (memcmp(s_m->head + i, "\r\n\r\n", 4) == 0) { end = i + 4; found = true; break; }
  }
  if (!found && s_head_len <= kHeadMax) return;   // more of the head to come
  const size_t headlen = found ? end : s_head_len;
  int status = 0;
  const size_t m = ws::handshakeReply(s_m->head, headlen, reinterpret_cast<char*>(s_m->wsout), sizeof s_m->wsout, &status);
  if (m > 0) (void)s_pend.write(s_m->wsout, m);
  app::secureZero(s_m->wsout, m);
  if (status != 101) {
    endPending();
    return;
  }
  NetworkClient c = s_pend;
  s_pend = NetworkClient();
  s_pend_on = false;
  startConn(c, kSlotWs);
  if (headlen < s_head_len) {   // frames sent right behind the head
    s_cur = kSlotWs;
    feedWs(reinterpret_cast<const uint8_t*>(s_m->head) + headlen, s_head_len - headlen);
    s_cur = -1;
  }
  wipePending();
}

}  // namespace

// ---- public -------------------------------------------------------------------------------------------------------
bool begin(const Hooks& h) {
  s_h = h;
  s_host.ctx = nullptr;
  s_host.emit = hEmit;
  s_host.call = hCall;
  s_host.list = hList;
  s_host.name = hName;
  s_host.status = hStatus;
  s_host.legacy = hLegacy;
  s_host.hello2 = hHello2;
  if (s_m == nullptr && s_mini == nullptr) {
    s_m = static_cast<Mem*>(heap_caps_calloc(1, sizeof(Mem), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (s_m == nullptr) s_mini = static_cast<Mini*>(heap_caps_calloc(1, sizeof(Mini), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  }
  wipeSlot(kSlotTcp);
  wipeSlot(kSlotWs);
  wipePending();
  s_tcp.begin();
  s_tcp.setNoDelay(true);
  if (s_m != nullptr) {
    s_wss.begin();
    s_wss.setNoDelay(true);
  }
  return s_m != nullptr;
}

bool proto2() { return s_m != nullptr; }

void poll(uint32_t now_ms) {
  if (s_tcp.hasClient()) {
    NetworkClient c = s_tcp.accept();
    if (c) startConn(c, kSlotTcp);
  }
  if (s_m != nullptr && s_wss.hasClient()) {
    NetworkClient c = s_wss.accept();
    if (c) {
      if (s_pend_on) s_pend.stop();   // a newer upgrade replaces an unanswered one
      s_pend = c;
      s_pend_on = true;
      s_pend_t0 = now_ms;
      wipePending();
    }
  }
  if (s_pend_on) pumpPending(now_ms);
  if (s_m == nullptr && s_mini == nullptr) return;   // no buffer: connections are greeted, never read
  for (uint8_t slot = 0; slot < kSlots; ++slot)
    if (s_up[slot]) pumpSlot(slot);
}

void emit(const char* bytes, size_t n) {
  if (bytes == nullptr || n == 0) return;
  if (s_cur >= 0) {
    emitTo(uint8_t(s_cur), bytes, n);
    return;
  }
  for (uint8_t slot = 0; slot < kSlots; ++slot) emitTo(slot, bytes, n);
}

void emitAll(const char* bytes, size_t n) {
  if (bytes == nullptr || n == 0) return;
  for (uint8_t slot = 0; slot < kSlots; ++slot) emitTo(slot, bytes, n);
}

uint32_t replyToken() {
  if (s_cur < 0 || !s_up[s_cur]) return 0;
  return s_conn_id[s_cur];
}

namespace {
int8_t slotOf(uint32_t token) {
  if (token == 0) return -1;
  for (uint8_t slot = 0; slot < kSlots; ++slot)
    if (s_up[slot] && s_conn_id[slot] == token) return int8_t(slot);
  return -1;
}
}  // namespace

size_t replyRoom(uint32_t token) {
  const int8_t slot = slotOf(token);
  if (slot < 0) return 0;
  return slot == kSlotWs ? kWsMsgMax : SIZE_MAX;
}

void emitReply(uint32_t token, const char* bytes, size_t n) {
  if (bytes == nullptr || n == 0) return;
  const int8_t slot = slotOf(token);
  if (slot >= 0) emitTo(uint8_t(slot), bytes, n);
}

bool up() { return s_up[kSlotTcp] || s_up[kSlotWs]; }

uint32_t connections() { return s_conns; }

uint8_t clientsVia(const IPAddress& a) {
  uint8_t n = 0;
  for (uint8_t slot = 0; slot < kSlots; ++slot)
    if (s_up[slot] && s_cl[slot].localIP() == a) ++n;
  return n;
}

}  // namespace link_sessions

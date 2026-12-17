// lib/wifi_link/link_sessions.h - the link connections of the board (cycle 20 gate FW2, plan 20 §6.5, §20.3.5, D-L3,
// D-L19, D-L20).
//
// Two listeners, both served by the wifi_link task (no task of its own): raw NDJSON on TCP 3333 and WebSocket on
// TCP 3334, path /ws (core/link_ws). One client per port, both at the same time; a new client replaces only the
// client of its own port (contract §6.5). Each connection has its own linkp::Session (core/link_proto), which speaks
// protocol 1 and 2. A WebSocket upgrade waits in its own slot until it is answered, so a refused Origin (403) or a
// malformed upgrade never drops the connected WebSocket client.
//
// Profile commands go to the owner through app_bus::callFromLink; the wifi_link task registered itself with
// app_bus_owner::beginLink. Session buffers live in one PSRAM block taken once at begin(); without PSRAM the
// board stays a protocol-1 device on TCP 3333 with a 256-byte line, as before cycle 20.
//
// Every function: the wifi_link task only. No serial line; nothing here prints a received byte.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <IPAddress.h>

namespace link_sessions {

constexpr uint16_t kTcpPort = 3333;   // contracts/protocol.json limits.tcp_port
constexpr uint16_t kWsPort  = 3334;   // contracts/protocol.json limits.ws_port, path "/ws"
// The largest outgoing WebSocket message, "\n" not counted (max_line 2,048 + 512). A longer one is
// replaced by an error ack (never dropped in silence); scanRes is bounded to it by its writer.
constexpr size_t   kWsMsgMax = 2048 + 512;

struct Hooks {
  void (*legacy)(const char* line);   // one protocol-1 frame (link, query or control), NUL-terminated
  void (*greet)();                    // a connection was established: its greeting, one link frame
  void (*hello2)();                   // a protocol-2 hello was answered with caps: one link and one tel frame
  bool (*profilePlay)();              // caps.features.profile_play and phase (gate FW3); null: false
};

// Once, after the radio runs: takes the buffers and starts the listeners. True: protocol 2 on both
// listeners; false: protocol 1 on TCP 3333 only (no PSRAM).
bool begin(const Hooks& h);
bool proto2();

// Accepts, answers upgrades, reads what has arrived on each connection and hands every complete line or
// message to that connection's session. Bounded work per call. Call from the task loop.
void poll(uint32_t now_ms);

// Bytes of one or more frames, or a piece of one (scanRes). While a connection's request, greeting or
// hello is being handled they go to that connection only (the reply); otherwise to every connected
// client. TCP: written as they are. WebSocket: collected up to each "\n" and sent as one text message per
// frame (invalid UTF-8 bytes replaced by '?'). Nothing when no client is connected.
void emit(const char* bytes, size_t n);
// The same bytes to every connected client, also inside a request (a link frame after a change).
void emitAll(const char* bytes, size_t n);

// A reply that is sent later than its request (protocol-1 scan -> scanRes, or its failure ack): the reply
// goes to the requesting connection only (contracts/protocol.json: scanRes is the "reply" of scan, not an
// unsolicited frame such as tel or link; G-R2 parity F7). replyToken() is called while the request is
// handled and names that connection (0: none). Once the connection has ended or been replaced, the token
// names nothing: emitReply sends nothing and replyRoom is 0.
uint32_t replyToken();
// The largest message the connection takes in one frame, "\n" not counted: kWsMsgMax on WebSocket,
// SIZE_MAX on TCP (no limit, protocol 1 as before), 0 when the connection is gone.
size_t   replyRoom(uint32_t token);
void     emitReply(uint32_t token, const char* bytes, size_t n);

bool     up();                                // at least one client is connected
uint32_t connections();                       // +1 at every established connection (the mem: line)
uint8_t  clientsVia(const IPAddress& a);      // connected clients that reached the board through address a

}  // namespace link_sessions

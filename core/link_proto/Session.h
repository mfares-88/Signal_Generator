// core/link_proto/Session.h - one link connection speaking protocol 1 and 2 (cycle 20, plan 20 sections 6.5, 6.6).
// Transport independent: bytes become lines (Line.h, or a WebSocket message from core/link_ws), a line
// goes to onLine(), and every reply is handed to Host::emit as one complete frame, "\n" included.
// No heap, no static mutable data: all state is in Session. The behaviour is that of `Session` in
// contracts/protocol/reference_protocol.py; the fixture rows of contracts/fixtures/protocol decide.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/Command.h"
#include "app_core/ProfileCmd.h"
#include "app_core/UiPolicy.h"
#include "link_proto/Line.h"
#include "rec_store/PackStore.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"

namespace linkp {

constexpr size_t kMembers = 16;     // members of a client frame that are kept; the rest are checked and skipped
constexpr size_t kListBatch = 4;    // rows fetched from the store per call while a page is written

// What this device is. Strings are borrowed and must outlive the session.
struct Caps {
  const char* fw; const char* board; app::UiClass ui_class; uint8_t proto_min, proto_max;
  uint32_t store_records, store_bytes; uint16_t list_page, compile_page; uint32_t events_max;
  bool dsl, store, play, phase, wifi, ws;
  // Added at L3 (plan 20.2 G1-Δ10): what protocol.json's caps frame also needs.
  bool player_table;               // caps.player: "table" or "events"
  uint16_t player_slots_360;       // caps.limits.player_slots_360: 360 on the board, 0 on the simulator
  bool store_write_running;        // caps.features.store_write_running
  const char* verbs;               // protocol-1 verbs this host serves, comma separated, for caps.verbs
};

struct Buffers {
  uint8_t* rec; size_t rec_cap;          // >= 1247: the record of the request in hand
  char* out; size_t out_cap;             // >= 2048: one reply frame
  sig::EdgeEvent* ev; size_t ev_cap;     // one per device, shared by its sessions
  char* line; size_t line_cap;           // >= 2049: the request, copied and terminated (onLine never writes to its argument)
};

struct Host {
  void* ctx;
  void   (*emit)(void* ctx, const char* bytes, size_t n);          // one complete frame, "\n" included
  bool   (*call)(void* ctx, const app::Command& c, app::CallResult* out);
  uint32_t (*list)(void* ctx, uint32_t from, rec::Row* rows, uint32_t max, uint32_t* total, uint32_t* gen);
  bool   (*name)(void* ctx, const char* key, char out_name[64]);   // display name of a stored record
  void   (*status)(void* ctx, app::ProfileStatus* out);            // what is applied now
  void   (*legacy)(void* ctx, const char* line);                   // protocol-1 control and link frames; NUL-terminated
  void   (*hello2)(void* ctx);                                     // emit one link and one tel after caps
};

struct Member {
  const char* key; uint8_t key_len;     // raw text between the quotes of the name
  char* val; uint32_t val_len;          // raw text of a string value between the quotes; digits of a number
  uint8_t type;                         // 0 none, 1 string, 2 integer, 3 other number, 4 bool, 5 null
  uint8_t esc;                          // a string value holds a backslash
  int64_t ival;                         // integer value (saturated), bool value
};

struct Session {
  Caps caps;
  Buffers b;
  uint8_t proto;                        // answered protocol number; 0 until a protocol-2 hello
  int32_t id;                           // usable id of the request in hand, -1 when none
  uint32_t frames, rejected;            // counters
  Member m[kMembers];
  uint8_t nm;
  app::ProfileCall call;
  app::ProfileStatus st;
  rec::Row rows[kListBatch];
  sig::Profile prof;
};

void sessionInit(Session* s, const Caps& caps, const Buffers& b);
// One frame without its "\n" (at most kMaxLine bytes; a longer one is the transport's: onOverflow()).
void onLine(Session* s, const Host& h, const char* line, size_t n);
// A TCP line that exceeded kMaxLine was dropped: ack ok:false code:BAD_FRAME, without id.
void onOverflow(Session* s, const Host& h);

}  // namespace linkp

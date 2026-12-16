// core/app_core/Dispatch.h — the one dispatcher (cycle 15, plan 15 §6.4).
// Serial text verbs, legacy one-byte opcodes and NDJSON control frames. No I/O of its own:
// everything goes through the two function tables below. Task context only.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/AppState.h"
#include "app_core/Command.h"

namespace app {

struct PatternInfo {
  const char*    key;         // never nullptr ("" if the pattern has none)
  const char*    label;       // friendly name, or the key when there is none
  const uint8_t* table;       // slot_count bytes
  uint16_t       slot_count;
  uint16_t       degrees;
};

struct Host {
  void* ctx;
  // Non-blocking enqueue. False: not queued (the caller still owns any text).
  // count_drop: a failure is added to the drop counter.
  bool   (*submit)(void* ctx, const Command& c, bool count_drop);
  // Synchronous execution by the owner. False: not delivered (out->status = Undelivered).
  bool   (*call)(void* ctx, const Command& c, CallResult* out);
  char*  (*textAlloc)(void* ctx, size_t bytes);          // nullptr: out of memory
  void   (*textFree)(void* ctx, const char* p);
  void   (*readState)(void* ctx, AppState* out);
  size_t (*builtinCount)(void* ctx);
  const char* (*resolveKey)(void* ctx, const char* key); // stable key pointer, or nullptr
  bool   (*legacyPattern)(void* ctx, size_t legacy_index, PatternInfo* out);  // false: none
  // Output. bytes[n] is always '\0' (n does not count it).
  void   (*emit)(void* ctx, const char* bytes, size_t n);
};

struct SerialIo {
  void* ctx;
  bool     (*ready)(void* ctx);       // false: the port is not open; poll does nothing
  int      (*available)(void* ctx);
  int      (*peek)(void* ctx);        // -1: nothing
  int      (*read)(void* ctx);        // -1: nothing
  uint32_t (*nowMs)(void* ctx);
  void     (*sleepMs)(void* ctx, uint32_t ms);
};

constexpr size_t kLineBufLen = 256;

struct SerialSession {
  char   line[kLineBufLen];
  size_t line_len;
  bool   in_text_mode;
  bool   text_mode_decided;
  bool   json_mode;
  int    legacy_idx;        // the legacy "current wheel" of opcodes N, p, P, S, X
  bool     legacy_runs;     // false after serialBegin(). true: a buffered run that is not a known
                            // word runs as legacy opcodes whatever its length (cycle-16 behaviour;
                            // set by the differential test only)
  uint16_t word_runs;       // runs of two or more characters handed to dispatchText by the rule
                            // below, since serialBegin() (stops at 65535)
};

void serialBegin(SerialSession* s);
// Drains the bytes that are available and runs complete commands. Returns their number.
int  serialPoll(SerialSession* s, const SerialIo& io, const Host& host);
// One text line (no line end). Exposed for tests.
void dispatchText(SerialSession* s, const char* line, const Host& host);
// One NDJSON control frame (no line end). An unknown "t" emits nothing.
void dispatchJson(const char* json_line, const Host& host);

}  // namespace app

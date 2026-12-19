// core/app_core/Command.h — the one command type every adapter sends (cycle 15, plan 15 §6.1).
// A Command is copied by value. Text it points to follows the ownership rule of each type.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

enum class CmdType : uint8_t {
  SetRpm = 0,     // u.val: RPM as received; the executor clamps to 100..6000
  Start,
  Stop,
  SetInvert,      // u.val: 0 or 1
  SelectBuiltin,  // u.val: built-in index (builtinByIndex order)
  SelectNamed,    // u.key: pointer returned by Host::resolveKey. Not owned and never freed by
                  // the dispatcher; valid while that pattern stays registered
  LoadDsl,        // u.text: owned DSL source
  SetSweep,       // u.sweep
  CaptureStart,   // u.val: revolutions; 0 = executor default (2)
  CaptureStop,
  SaveUser,       // u.save.name owned; u.save.src owned or nullptr
  Status,         // the executor prints the STAT line
  DebugStall,
  DebugIsrCost,
  // Synchronous calls: Host::call only. Pointers are borrowed for the duration of the call.
  SaveSettings,   // no payload
  ReadUserDsl,    // u.read: name borrowed; dst/cap lent by the adapter (the core leaves them 0).
                  // On Ok, CallResult.text is owned by the caller
  DeleteUser,     // u.name borrowed
  SelectSaved,    // u.text: owned pattern key (the executor frees it). Sent by the UI only
  LoadStored,     // u.text: owned name of a stored DSL source as StoredList shows it (no "user/"
                  // prefix); the executor frees it. Queued. Sent by the UI only (cycle 17)
  // ---- cycle 20, Track W: network settings. Executed by the owner through NetOps.
  NetJoin,        // u.net: ssid owned, pass owned or nullptr (open network). Queued
  NetForget,      // no payload. Queued
  NetApPassNew,   // no payload: a new random SoftAP password. Queued
  NetApPassSet,   // u.text: owned password, 8..63 printable ASCII. Queued
  NetScan,        // no payload. Queued
  LinkReport,     // no payload. Queued wake-up: a link report waits in the bus (Net.h)
  NetScanReport,  // no payload. Queued wake-up: a scan result waits in the bus (Net.h)
  // ---- cycle 20, Track L: profile library. Call-only; u.prof borrowed for the call.
  ProfilePut, ProfileGet, ProfileDelete, ProfileApply, PhaseSet,
  // ---- cycle 20 rev 3 (G1-Δ1): appended after PhaseSet, so the numbers above do not move.
  NetRetry        // no payload. Queued: search for the saved network now (Fallback mode)
};

struct SweepArgs {
  uint16_t low_rpm;
  uint16_t high_rpm;
  uint8_t  mode;
  uint32_t interval_us;
};

struct SaveArgs {
  const char* name;
  const char* src;
};

struct ReadArgs {
  const char* name;
  char*       dst;   // buffer for the stored text, lent for the call; nullptr when sent by the core
  uint16_t    cap;   // bytes in dst
};

// NetJoin: both texts are owned by the command; the executor wipes and frees them.
struct NetArgs {
  const char* ssid;
  const char* pass;   // nullptr: an open network
};

struct ProfileCall;   // ProfileCmd.h

union CmdPayload {
  int32_t     val;
  const char* key;
  const char* text;
  const char* name;
  SweepArgs   sweep;
  SaveArgs    save;
  ReadArgs    read;
  NetArgs     net;
  ProfileCall* prof;
};

struct Command {
  CmdType    type;
  CmdPayload u;
};

// Unsupported (cycle 20): this build has no profile library; ProfileCall.err says so too.
enum class CallStatus : uint8_t { Ok = 0, NotFound, NoMemory, Undelivered, Unsupported };

struct CallResult {
  CallStatus  status;
  const char* text;   // ReadUserDsl + Ok: owned by the caller; otherwise nullptr
};

}  // namespace app

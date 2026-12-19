// lib/link_fw/store_fw.h - the board's profile store and profile library (cycle 20, plan 20 §20.3.5,
// §21.5, gate FW1; room rule and compile buffer revised in the G-R2 fix round).
//
// storeFwBegin() runs once in setup(), before the manager task starts. It takes the device's one compile
// buffer from PSRAM first (profile.compile of a record needs no store, so the buffer stays when the store
// is off), then every buffer of the store from PSRAM (index, row cache, entry buffer, record scratch, the
// PackStore and the app_profile state: no static RAM beyond pointers, a limit and two flags). It removes a
// leftover compaction temporary (/lib/profiles.tmp, the same step rec::open takes), applies the room rule,
// proves the four file operations on scratch files, and opens /lib/profiles.pack. It prints
//   [store] room: free=<n> pack=<n> tmp=<n> need=589824 max=<n>
//   [store] probe: append=<0|1> sync=<0|1> truncate=<0|1> rename=<0|1>
//   [store] ok records=<n> bytes=<n> max=<n> idx=1000 open_ms=<n>      or
//   [store] off: <no space|no psram|probe|Damaged|Version|Io|BadArgs>
//
// Room rule (G-R2 storage F2). room = LittleFS free bytes after the temporary is removed + the pack's own
// size (the pack's bytes are the store's). The store needs 2 x max + 65,536 (the pack at its limit, a
// compaction temporary as large, LittleFS block and metadata slack):
//   room >= 589,824                -> max = 262,144 (the contract figure, the normal case);
//   otherwise (a large DSL library) -> max = (room - 65,536) / 2 rounded down to 4,096, but never below
//                                     the pack's present size, so stored profiles stay readable, listable,
//                                     playable and deletable; puts answer STORE_FULL at the smaller limit;
//   an empty pack and max < 16,384  -> off: no space (nothing stored, too small to be useful).
// caps.limits.store_bytes advertises the max in force (storeFwMaxBytes).
//
// storeFwExec() is behind the executor's ProfileOps, which are always bound (a constant table): while
// the store is off every profile command answers ProfErr::Unsupported.
//
// Tasks: storeFwBegin from setup() only. storeFwExec from the manager task only (the bus owner). The
// readers (storeFwStore, storeFwEvents, storeFwStatus, storeFwMaxBytes) are for the link task, which is the
// only issuer of profile commands (enforced by the bus owner, app_bus_owner::admit) and waits in
// app_bus::callFromLink while the owner runs one; they read no file (list and names come from the row
// cache, plan 21.5 D-L25 (a)).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ILog.h"
#include "app_core/ProfileCmd.h"
#include "app_profile/AppProfile.h"
#include "rec_store/PackStore.h"
#include "sig_model/EdgeEvent.h"

namespace link_fw {

constexpr uint32_t kStoreMaxBytes = 262144;     // contracts/protocol.json store_bytes
constexpr uint32_t kStoreRecords = 1000;        // contracts/protocol.json store_records (index 12,000 B)
constexpr uint32_t kEventsMax = 16384;          // contracts/protocol.json events_max_board (65,536 B)
constexpr uint32_t kFsSlack = 65536;           // LittleFS block and metadata slack (plan 20.1 D-L23)
constexpr uint32_t kMinFsFree = 589824;         // 2 x 262,144 + 65,536 (plan 20.1 D-L23): room for the full limit
constexpr uint32_t kMinStoreBytes = 16384;      // below this an empty store is not turned on

struct StoreFwConfig {
  ports::ILog* log;                // the [store] lines; null drops them
  app_profile::Player player;      // gate FW3 binds the table player; until then play and playTable are null
  uint8_t* tables[2];              // two 720-byte tables in internal RAM for playTable (FW3); null: none
};

// The room rule above, alone (no file access): the byte limit for `room` and a pack of `pack` bytes;
// 0: the store stays off (no space).
inline uint32_t storeFwRoomMax(uint32_t room, uint32_t pack) {
  if (room >= kMinFsFree) return kStoreMaxBytes;
  uint32_t m = room > kFsSlack ? ((room - kFsSlack) / 2u) & ~uint32_t(4095u) : 0u;
  if (pack > rec::kHeaderBytes) return m > pack ? m : pack;   // stored profiles stay reachable
  return m >= kMinStoreBytes ? m : 0u;
}

// Once, from setup(), before the manager task is created. True: the store is enabled.
bool storeFwBegin(const StoreFwConfig& cfg);
bool storeFwEnabled();

// The executor's ProfileOps::exec (manager task). Store off: err = Unsupported.
void storeFwExec(app::CmdType type, app::ProfileCall* call);

// For the link (FW2). Null / 0 while the store is off.
rec::PackStore* storeFwStore();
uint32_t storeFwMaxBytes();                    // the byte limit in force (room rule); 0 while the store is off
// The device's one compile buffer: present whenever its PSRAM was taken, with or without the store.
sig::EdgeEvent* storeFwEvents(size_t* cap);
void storeFwStatus(app::ProfileStatus* out);   // all zero while the store is off

}  // namespace link_fw

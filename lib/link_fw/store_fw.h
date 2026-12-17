// lib/link_fw/store_fw.h - the board's profile store and profile library (cycle 20, plan 20 §20.3.5,
// §21.5, gate FW1).
//
// storeFwBegin() runs once in setup(), before the manager task starts: it checks the room on LittleFS,
// takes every buffer from PSRAM (index, row cache, entry buffer, record scratch, the device's one
// compile buffer, the PackStore and the app_profile state: no static RAM beyond a pointer and a flag),
// proves the four file operations on scratch files, and opens /lib/profiles.pack. It prints
//   [store] probe: append=<0|1> sync=<0|1> truncate=<0|1> rename=<0|1>
//   [store] ok records=<n> bytes=<n> max=262144 idx=1000 open_ms=<n>      or
//   [store] off: <no space|no psram|probe|Damaged|Version|Io|BadArgs>
//
// storeFwExec() is behind the executor's ProfileOps, which are always bound (a constant table): while
// the store is off every profile command answers ProfErr::Unsupported.
//
// Tasks: storeFwBegin from setup() only. storeFwExec from the manager task only (the bus owner). The
// readers (storeFwStore, storeFwEvents, storeFwStatus) are for the link task of gate FW2, which is the
// only issuer of profile commands and waits in app_bus::callFromLink while the owner runs one; they
// read no file (list and names come from the row cache, plan 21.5 D-L25 (a)).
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
constexpr uint32_t kMinFsFree = 589824;         // 2 x 262,144 + 65,536 (plan 20.1 D-L23)

struct StoreFwConfig {
  ports::ILog* log;                // the [store] lines; null drops them
  app_profile::Player player;      // gate FW3 binds the table player; until then play and playTable are null
  uint8_t* tables[2];              // two 720-byte tables in internal RAM for playTable (FW3); null: none
};

// Once, from setup(), before the manager task is created. True: the store is enabled.
bool storeFwBegin(const StoreFwConfig& cfg);
bool storeFwEnabled();

// The executor's ProfileOps::exec (manager task). Store off: err = Unsupported.
void storeFwExec(app::CmdType type, app::ProfileCall* call);

// For the link (FW2). Null / 0 while the store is off.
rec::PackStore* storeFwStore();
sig::EdgeEvent* storeFwEvents(size_t* cap);
void storeFwStatus(app::ProfileStatus* out);   // all zero while the store is off

}  // namespace link_fw

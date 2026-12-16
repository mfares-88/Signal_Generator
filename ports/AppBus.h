// ports/AppBus.h — how an adapter reaches the application (cycle 15, plan 15 §6.5).
// Free functions bound at link time; the platform (or the simulator) defines them.
#pragma once
#include <stddef.h>

#include "app_core/AppState.h"
#include "app_core/Command.h"
#include "app_core/Saved.h"
#include "app_core/Stored.h"

namespace app_bus {

// Non-blocking. False: not queued; the caller keeps ownership of any text in `c`.
bool  submit(const app::Command& c, bool count_drop);
// Blocks until the owner has executed `c`. Arduino loop task only (plan 15 I13).
// False: not delivered within 1000 ms, or called from another task; out->status = Undelivered.
bool  call(const app::Command& c, app::CallResult* out);
char* textAlloc(size_t bytes);        // nullptr: out of memory
void  textFree(const char* p);        // nullptr is allowed
void  readState(app::AppState* out);  // copy; drop_count is filled in here
void  readNotes(app::AppNotes* out);  // copy
void  readSaved(app::SavedList* out);   // copy under the state mutex
void  readStored(app::StoredList* out);   // copy under the state mutex (cycle 17)
void  readLive(app::Live* out);         // no lock
// Fills *info. When info->valid and info->seq != have_seq, copies min(slot_count, cap) table
// bytes to dst under the state mutex and returns true. Otherwise copies nothing, returns false.
// A caller that has no copy (never read, or its buffer was allocated or freed) passes 0.
bool  readActiveTable(uint32_t have_seq, app::TableInfo* info, uint8_t* dst, size_t cap);

}  // namespace app_bus

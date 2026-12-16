// ports/AppBus.h — how an adapter reaches the application (cycle 15, plan 15 §6.5).
// Free functions bound at link time; the platform (or the simulator) defines them.
#pragma once
#include <stddef.h>

#include "app_core/AppState.h"
#include "app_core/Command.h"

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

}  // namespace app_bus

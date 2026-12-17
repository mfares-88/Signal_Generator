// fake_bus.h - the simulator's implementation of ports/AppBus.h (plan 17 §5.10). The scenario
// sets the state, lists, live values and table; the UI's commands are recorded as text lines.
#pragma once
#include <stdint.h>

#include <string>
#include <vector>

#include "AppBus.h"

namespace fakebus {
constexpr size_t kTableCap = 4096;
struct World {
  app::AppState   state;
  app::AppNotes   notes;
  app::SavedList  saved;
  app::StoredList stored;
  app::Live       live;
  app::TableInfo  table_info;
  uint8_t         table[kTableCap];
  bool            queue_full;   // submit() refuses
  bool            call_ok;      // call() result; false by default (plan: `call` returns false)
};
World& world();
void   reset();                          // a quiet, running, no-pattern device
std::vector<std::string>& commands();    // one line per accepted command, in order
void   clearCommands();
long   textAllocs();
long   textFrees();
long   textOutstanding();                // allocs - frees
}  // namespace fakebus

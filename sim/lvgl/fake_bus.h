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
  // Cycle 20 (W2): what the WiFi side reports. The scenario plays the owner and the WiFi task by
  // setting these; the page reads them through readLink / readNetScan.
  app::LinkState  link;
  app::NetScan    scan;
  bool            net_accept;   // true (default): a Net* command is accepted at once (busy = 1, req_seq + 1)
};
World& world();
void   reset();                          // a quiet, running, no-pattern device
std::vector<std::string>& commands();    // one line per accepted command, in order
void   clearCommands();
// Owner-side helpers for the WiFi scenarios. linkDefault: mode Ap, SoftAP up with the fixed
// password "sim0-sim0-sim0". netDone ends the accepted request: busy = 0, last_err = err.
void   linkDefault();
void   linkPublish();                    // generation + 1, as the bus does at every publish
void   netDone(app::NetErr err);
long   textAllocs();
long   textFrees();
// Queue mode (plan 19 G9f). Depth 0 (default): a SetRpm takes effect on the fake owner's base_rpm at
// once. Depth n > 0: accepted SetRpm commands are held; a submit beyond n held ones is refused;
// drain() applies the held ones to base_rpm in order.
void   setQueueDepth(unsigned n);
void   drain();
long   textOutstanding();                // allocs - frees
}  // namespace fakebus

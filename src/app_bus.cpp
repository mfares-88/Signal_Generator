// src/app_bus.cpp — the application bus, owner stage (cycle 15, plan 15 §6.6, G6).
//
// One FreeRTOS queue of app_bus_owner::Item (16 deep) feeds the manager task. AppState and
// AppNotes live here and are guarded by one static FreeRTOS mutex; the manager task and setup()
// write them, readers copy. setup() commits once before the manager task exists and re-commits
// at its end, after the manager task exists, through the same mutex, before any reader starts
// (serialCliBegin / wifiLinkInit). Nothing but a copy happens under the mutex (plan 15 D8, K12).
// No critical section guards the state; the drop counter keeps its portMUX. Task context only,
// never an ISR.
//
// Cycle 16 (plan 16 §6.5, G3): the same mutex also guards the saved list (app::SavedList) and
// the record of the table the engine plays (pointer + app::TableInfo). Readers copy the list,
// or the table bytes, under the mutex; the owner publishes a replacing table before it frees the
// replaced one, so a copy never reads freed memory. readLive takes no lock: the live source
// reads single aligned words.
//
// Cycle 20 (plan 20 §6.2, report path): the WiFi task's newest LinkReport and NetScan wait in one
// slot each, the owner's published LinkState and NetScan in one record each, all under the same
// mutex. reportLink / reportNetScan copy under the mutex, release it, then try one uncounted
// submit of the payload-free wake-up; they never wait for the owner and call nothing while they
// hold the mutex. No report travels by pointer.
//
// Cycle 20 FW2 (plan 20 §20.3.4, D-L20): callFromLink is the second caller, for the link task only
// (registered by app_bus_owner::beginLink), with its own completion semaphore; call() is unchanged.
// G-R2 fix (races F-R2): the owner runs a profile command only when it came through callFromLink
// (app_bus_owner::admit); call() still delivers one, which is then answered Unsupported unrun.
#include "AppBus.h"
#include "app_bus_owner.h"
#include "app_core/ProfileCmd.h"

#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace {

constexpr UBaseType_t kQueueDepth     = 16;
constexpr uint32_t    kCallDeliverMs  = 1000;   // delivery limit of call() (plan 15 D7)

QueueHandle_t     s_queue      = nullptr;
TaskHandle_t      s_call_task  = nullptr;  // written once in setup(), before loop() runs
volatile bool     s_owner_up   = false;    // set by ownerStarted() once the manager task exists

StaticSemaphore_t s_state_mutex_buf;
SemaphoreHandle_t s_state_mutex = nullptr;
StaticSemaphore_t s_call_done_buf;
SemaphoreHandle_t s_call_done   = nullptr;  // given by the manager when a call has run
// Cycle 20 FW2 (plan 20 §20.3.4): the second caller. Its own semaphore, never s_call_done, and its
// own task, written once by beginLink() on the link task and read only by that task.
StaticSemaphore_t s_link_call_done_buf;
SemaphoreHandle_t s_link_call_done = nullptr;   // given by the manager when a link call has run
TaskHandle_t      s_link_task      = nullptr;

app::AppState     s_state;   // guarded by s_state_mutex
app::AppNotes     s_notes;   // guarded by s_state_mutex
app::SavedList    s_saved;   // guarded by s_state_mutex (cycle 16)
// Guarded by s_state_mutex (cycle 17). Brought to the storedInit state (every byte zero,
// active = -1) during static initialisation, so a read before begin() already sees an empty list
// with no active row. A dynamic initialiser keeps the 1,032 bytes in .bss (a constant initialiser
// with active = -1 would place them in .data, in the image).
app::StoredList storedInitial() {
  app::StoredList l;
  app::storedInit(&l);
  return l;
}
app::StoredList   s_stored = storedInitial();
const uint8_t*    s_table = nullptr;   // guarded by s_state_mutex; with s_table_info
app::TableInfo    s_table_info{};      // seq 0, valid 0 until the first setActiveTable
void (*s_live_fn)(app::Live*) = nullptr;   // written once in setup() before the UI starts

// Cycle 20: network reports. Guarded by s_state_mutex (before begin(): setup() only, no lock).
app::LinkReport   s_link_pending{};        // the newest report not yet taken by the owner
bool              s_link_waiting = false;
app::NetScan      s_scan_pending{};
bool              s_scan_waiting = false;
app::LinkState    s_link{};                // what readLink returns: all zero = mode Off (linkInit)
app::NetScan      s_scan{};

// Drop counter: failed counted enqueues (WiFi path, UI callbacks). Unchanged code moved from
// main.cpp (plan 15 §6.6 rule 4).
uint32_t     gUiMsgDropCount = 0;
portMUX_TYPE gUiMsgDropMux   = portMUX_INITIALIZER_UNLOCKED;

uint32_t readDropCount() {
  uint32_t n;
  portENTER_CRITICAL(&gUiMsgDropMux);
  n = gUiMsgDropCount;
  portEXIT_CRITICAL(&gUiMsgDropMux);
  return n;
}

// Cycle 20 (plan 20 §6.1 rule 3): the five profile commands are call types too, so submit refuses
// them. The seven network types are queued, never called.
bool isCallType(app::CmdType t) {
  return t == app::CmdType::SaveSettings || t == app::CmdType::ReadUserDsl ||
         t == app::CmdType::DeleteUser || t == app::CmdType::ProfilePut ||
         t == app::CmdType::ProfileGet || t == app::CmdType::ProfileDelete ||
         t == app::CmdType::ProfileApply || t == app::CmdType::PhaseSet;
}

// The five profile commands: callFromLink only (app_bus_owner::admit).
bool isProfileType(app::CmdType t) {
  return t == app::CmdType::ProfilePut || t == app::CmdType::ProfileGet || t == app::CmdType::ProfileDelete ||
         t == app::CmdType::ProfileApply || t == app::CmdType::PhaseSet;
}

// One copy into a slot, under the state mutex when it exists (before begin(): setup() only).
void lockState() { if (s_state_mutex != nullptr) xSemaphoreTake(s_state_mutex, portMAX_DELAY); }
void unlockState() { if (s_state_mutex != nullptr) xSemaphoreGive(s_state_mutex); }

// The payload-free wake-up of the owner: one uncounted, non-blocking submit (a lost one costs at
// most one owner tick, because the owner also takes at every execTick).
void wake(app::CmdType t) {
  app::Command c{};
  c.type = t;
  (void)app_bus::submit(c, false);
}

}  // namespace

// ---- owner side -------------------------------------------------------------------------------

bool app_bus_owner::begin(void* call_task) {
  if (s_state_mutex == nullptr) {
    app::stateInit(&s_state);
    app::notesInit(&s_notes);
    if (s_saved.seq == 0) app::savedInit(&s_saved);   // keeps a list published before begin()
    if (s_stored.seq == 0) app::storedInit(&s_stored);   // the same rule for the stored list
    s_state_mutex = xSemaphoreCreateMutexStatic(&s_state_mutex_buf);
    s_call_done   = xSemaphoreCreateBinaryStatic(&s_call_done_buf);
  }
  s_call_task = static_cast<TaskHandle_t>(call_task);
  if (s_queue == nullptr) {
    s_queue = xQueueCreate(kQueueDepth, sizeof(Item));
  }
  return s_queue != nullptr;
}

void app_bus_owner::ownerStarted() { s_owner_up = true; }

// The link task registers itself (plan 20 §20.3.4). The semaphore is created before the task handle is
// published, both by the link task; callFromLink reads them on that same task only.
bool app_bus_owner::beginLink(void* link_task) {
  if (link_task == nullptr) return false;
  if (s_link_call_done == nullptr) s_link_call_done = xSemaphoreCreateBinaryStatic(&s_link_call_done_buf);
  s_link_task = static_cast<TaskHandle_t>(link_task);
  return s_link_call_done != nullptr;
}

bool app_bus_owner::receive(Item* out, uint32_t wait_ms) {
  if (out == nullptr || s_queue == nullptr) return false;
  return xQueueReceive(s_queue, out, pdMS_TO_TICKS(wait_ms)) == pdTRUE;
}

void app_bus_owner::complete(const Item& it) {
  if (it.done != nullptr) xSemaphoreGive(static_cast<SemaphoreHandle_t>(it.done));
}

// An item with a completion semaphore came from call() (s_call_done) or from callFromLink (the link's own
// semaphore); submit() items carry none. s_call_done is written by begin() in setup() before the manager
// task exists, so this test reads no word another task may be writing (s_link_call_done is written by the
// link task in beginLink).
bool app_bus_owner::admit(const Item& it) {
  if (!isProfileType(it.cmd.type)) return true;
  if (it.done != nullptr && it.done != static_cast<void*>(s_call_done)) return true;
  if (it.cmd.u.prof != nullptr) {
    it.cmd.u.prof->err = app::ProfErr::Unsupported;
    it.cmd.u.prof->sig_status = 0;
  }
  if (it.result != nullptr) {
    it.result->status = app::CallStatus::Unsupported;
    it.result->text = nullptr;
  }
  return false;
}

void app_bus_owner::mutateState(void (*fn)(app::AppState*, void*), void* arg) {
  if (fn == nullptr) return;
  if (s_state_mutex == nullptr) {   // before begin(): no reader reads s_state yet
    fn(&s_state, arg);
    app::stateCommit(&s_state);
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  fn(&s_state, arg);
  app::stateCommit(&s_state);
  xSemaphoreGive(s_state_mutex);
}

namespace {
// Copies the executor's record over s_state; the three owner fields stay as they are.
void copyStateFn(app::AppState* dst, void* arg) {
  const app::AppState& src = *static_cast<const app::AppState*>(arg);
  const uint32_t generation       = dst->generation;
  const uint32_t drop_count       = dst->drop_count;
  const uint32_t notes_generation = dst->notes_generation;
  *dst = src;
  dst->generation       = generation;
  dst->drop_count       = drop_count;
  dst->notes_generation = notes_generation;
}
}  // namespace

void app_bus_owner::commitState(const app::AppState& s) {
  mutateState(copyStateFn, const_cast<app::AppState*>(&s));
}

void app_bus_owner::mutateNotes(void (*fn)(app::AppNotes*, void*), void* arg) {
  if (fn == nullptr) return;
  if (s_state_mutex == nullptr) {
    fn(&s_notes, arg);
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  fn(&s_notes, arg);
  xSemaphoreGive(s_state_mutex);
}

void app_bus_owner::bumpDrop() {
  portENTER_CRITICAL(&gUiMsgDropMux);
  ++gUiMsgDropCount;
  portEXIT_CRITICAL(&gUiMsgDropMux);
}

namespace {
void storeTable(const uint8_t* table, uint16_t slot_count, uint16_t degrees,
                uint8_t channel_mask) {
  s_table                   = table;
  s_table_info.seq          = app::tableSeqNext(s_table_info.seq);
  s_table_info.slot_count   = slot_count;
  s_table_info.degrees      = degrees;
  s_table_info.channel_mask = channel_mask;
  s_table_info.valid        = 1;
}
}  // namespace

void app_bus_owner::setActiveTable(const uint8_t* table, uint16_t slot_count, uint16_t degrees,
                                   uint8_t channel_mask) {
  if (s_state_mutex == nullptr) {   // before begin(): no reader reads the record yet
    storeTable(table, slot_count, degrees, channel_mask);
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  storeTable(table, slot_count, degrees, channel_mask);
  xSemaphoreGive(s_state_mutex);
}

void app_bus_owner::mutateSaved(void (*fn)(app::SavedList*, void*), void* arg) {
  if (fn == nullptr) return;
  if (s_state_mutex == nullptr) {   // before begin(): no reader reads the list yet
    app::savedBegin(&s_saved);
    fn(&s_saved, arg);
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  app::savedBegin(&s_saved);
  fn(&s_saved, arg);
  xSemaphoreGive(s_state_mutex);
}

void app_bus_owner::setLiveSource(void (*fn)(app::Live*)) { s_live_fn = fn; }

// ---- cycle 17 (plan 17 §5.7, G4) ----
void app_bus_owner::setStored(const app::StoredList& l) {
  if (s_state_mutex == nullptr) {   // before begin(): no reader reads the list yet
    s_stored = l;
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  s_stored = l;
  xSemaphoreGive(s_state_mutex);
}

// ---- cycle 20 (plan 20 §6.2): the owner's side of the report path ----
bool app_bus_owner::takeLinkReport(app::LinkReport* out) {
  if (out == nullptr) return false;
  lockState();
  const bool waiting = s_link_waiting;
  if (waiting) {
    *out = s_link_pending;
    s_link_waiting = false;
    app::secureZero(&s_link_pending, sizeof s_link_pending);   // moved: the bus keeps no copy
  }
  unlockState();
  return waiting;
}

bool app_bus_owner::takeNetScan(app::NetScan* out) {
  if (out == nullptr) return false;
  lockState();
  const bool waiting = s_scan_waiting;
  if (waiting) {
    *out = s_scan_pending;
    s_scan_waiting = false;
  }
  unlockState();
  return waiting;
}

void app_bus_owner::setLink(const app::LinkState& s) {
  lockState();
  const uint32_t generation = s_link.generation + 1u;
  s_link = s;
  s_link.generation = generation;
  unlockState();
}

void app_bus_owner::setNetScan(const app::NetScan& s) {
  lockState();
  const uint32_t generation = s_scan.generation + 1u;
  s_scan = s;
  s_scan.generation = generation;
  unlockState();
}

uint32_t app_bus_owner::tableSeq() {
  if (s_state_mutex == nullptr) return s_table_info.seq;   // before begin(): the owner only
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  const uint32_t seq = s_table_info.seq;
  xSemaphoreGive(s_state_mutex);
  return seq;
}

// ---- adapter side (ports/AppBus.h) ------------------------------------------------------------

// count_drop: a failure (no queue, or queue full) is added to the drop counter (the WiFi path
// and the UI callbacks); false: not counted (the serial CLI and the two UI direct sends).
// The three synchronous types are refused: they go through call() only.
bool app_bus::submit(const app::Command& c, bool count_drop) {
  if (isCallType(c.type)) return false;
  const app_bus_owner::Item it{c, nullptr, nullptr};
  if (s_queue == nullptr || xQueueSend(s_queue, &it, 0) != pdTRUE) {
    if (count_drop) app_bus_owner::bumpDrop();
    return false;
  }
  return true;
}

// Routed to the manager task (plan 15 D7). Refused at once unless the caller is the task given
// to begin() and the manager task exists. Delivery waits up to 1000 ms; the wait for completion
// has no timeout, because the result slot lives on the caller's stack.
bool app_bus::call(const app::Command& c, app::CallResult* out) {
  app::CallResult local{};
  app::CallResult* r = out ? out : &local;
  r->status = app::CallStatus::Undelivered;
  r->text   = nullptr;
  if (!isCallType(c.type)) return false;
  if (s_call_task == nullptr || xTaskGetCurrentTaskHandle() != s_call_task) return false;
  if (!s_owner_up || s_queue == nullptr || s_call_done == nullptr) return false;
  const app_bus_owner::Item it{c, r, s_call_done};
  if (xQueueSend(s_queue, &it, pdMS_TO_TICKS(kCallDeliverMs)) != pdTRUE) return false;
  xSemaphoreTake(s_call_done, portMAX_DELAY);
  return true;
}

// Cycle 20 FW2 (plan 20 §20.3.4): the same contract as call(), for the task given to beginLink(), with
// its own completion semaphore. The owner completes every item it received and never waits for the
// link task, so the unbounded wait for completion cannot form a cycle.
bool app_bus::callFromLink(const app::Command& c, app::CallResult* out) {
  app::CallResult local{};
  app::CallResult* r = out ? out : &local;
  r->status = app::CallStatus::Undelivered;
  r->text   = nullptr;
  if (!isCallType(c.type)) return false;
  if (s_link_task == nullptr || xTaskGetCurrentTaskHandle() != s_link_task) return false;
  if (!s_owner_up || s_queue == nullptr || s_link_call_done == nullptr) return false;
  const app_bus_owner::Item it{c, r, s_link_call_done};
  if (xQueueSend(s_queue, &it, pdMS_TO_TICKS(kCallDeliverMs)) != pdTRUE) return false;
  xSemaphoreTake(s_link_call_done, portMAX_DELAY);
  return true;
}

char* app_bus::textAlloc(size_t bytes) { return static_cast<char*>(malloc(bytes)); }

void app_bus::textFree(const char* p) { free(const_cast<char*>(p)); }

void app_bus::readState(app::AppState* out) {
  if (out == nullptr) return;
  if (s_state_mutex == nullptr) {
    app::stateInit(out);
  } else {
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    *out = s_state;
    out->notes_generation = s_notes.generation;
    xSemaphoreGive(s_state_mutex);
  }
  out->drop_count = readDropCount();
}

void app_bus::readNotes(app::AppNotes* out) {
  if (out == nullptr) return;
  if (s_state_mutex == nullptr) {
    app::notesInit(out);
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  *out = s_notes;
  xSemaphoreGive(s_state_mutex);
}

void app_bus::readSaved(app::SavedList* out) {
  if (out == nullptr) return;
  if (s_state_mutex == nullptr) {
    app::savedInit(out);
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  *out = s_saved;
  xSemaphoreGive(s_state_mutex);
}

// Cycle 17 (plan 17 §5.3): before begin() the copy is made without the mutex (only setup()
// runs then); the copy starts in the storedInit state.
void app_bus::readStored(app::StoredList* out) {
  if (out == nullptr) return;
  if (s_state_mutex == nullptr) {
    *out = s_stored;
    return;
  }
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  *out = s_stored;
  xSemaphoreGive(s_state_mutex);
}

void app_bus::readLive(app::Live* out) {
  if (out == nullptr) return;
  void (*fn)(app::Live*) = s_live_fn;
  if (fn == nullptr) {
    memset(out, 0, sizeof *out);
    return;
  }
  fn(out);
}

bool app_bus::readActiveTable(uint32_t have_seq, app::TableInfo* info, uint8_t* dst, size_t cap) {
  if (info == nullptr) return false;
  if (s_state_mutex == nullptr) {
    memset(info, 0, sizeof *info);   // valid = 0, seq = 0: nothing published
    return false;
  }
  bool copied = false;
  xSemaphoreTake(s_state_mutex, portMAX_DELAY);
  *info = s_table_info;
  if (info->valid && info->seq != have_seq) {
    size_t n = info->slot_count;
    if (n > cap) n = cap;
    if (dst == nullptr || s_table == nullptr) n = 0;
    if (n > 0) memcpy(dst, s_table, n);
    copied = true;
  }
  xSemaphoreGive(s_state_mutex);
  return copied;
}

// ---- cycle 20 (plan 20 §6.2): reports from the WiFi task, readers of the published records ----
// Any task, never an ISR. The mutex is held for the copy only; the wake-up is sent after release.
void app_bus::reportLink(const app::LinkReport& r) {
  lockState();
  s_link_pending = r;
  s_link_waiting = true;
  unlockState();
  wake(app::CmdType::LinkReport);
}

void app_bus::reportNetScan(const app::NetScan& s) {
  lockState();
  s_scan_pending = s;
  s_scan_waiting = true;
  unlockState();
  wake(app::CmdType::NetScanReport);
}

void app_bus::readLink(app::LinkState* out) {
  if (out == nullptr) return;
  lockState();
  *out = s_link;
  unlockState();
}

void app_bus::readNetScan(app::NetScan* out) {
  if (out == nullptr) return;
  lockState();
  *out = s_scan;
  unlockState();
}

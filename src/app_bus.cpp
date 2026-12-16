// src/app_bus.cpp — the application bus, owner stage (cycle 15, plan 15 §6.6, G6).
//
// One FreeRTOS queue of app_bus_owner::Item (16 deep) feeds the manager task. AppState and
// AppNotes live here and are guarded by one static FreeRTOS mutex; the manager task and setup()
// write them, readers copy. setup() commits once before the manager task exists and re-commits
// at its end, after the manager task exists, through the same mutex, before any reader starts
// (serialCliBegin / wifiLinkInit). Nothing but a copy happens under the mutex (plan 15 D8, K12).
// No critical section guards the state; the drop counter keeps its portMUX. Task context only,
// never an ISR.
#include "AppBus.h"
#include "app_bus_owner.h"

#include <stdlib.h>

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

app::AppState     s_state;   // guarded by s_state_mutex
app::AppNotes     s_notes;   // guarded by s_state_mutex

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

bool isCallType(app::CmdType t) {
  return t == app::CmdType::SaveSettings || t == app::CmdType::ReadUserDsl ||
         t == app::CmdType::DeleteUser;
}

}  // namespace

// ---- owner side -------------------------------------------------------------------------------

bool app_bus_owner::begin(void* call_task) {
  if (s_state_mutex == nullptr) {
    app::stateInit(&s_state);
    app::notesInit(&s_notes);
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

bool app_bus_owner::receive(Item* out, uint32_t wait_ms) {
  if (out == nullptr || s_queue == nullptr) return false;
  return xQueueReceive(s_queue, out, pdMS_TO_TICKS(wait_ms)) == pdTRUE;
}

void app_bus_owner::complete(const Item& it) {
  if (it.done != nullptr) xSemaphoreGive(static_cast<SemaphoreHandle_t>(it.done));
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

// src/app_bus_owner.h — manager side of the application bus (cycle 15, plan 15 §6.6, G6).
// Included by src/main.cpp and src/app_bus.cpp only. Task context only, never an ISR.
//
// The command queue carries Item. The manager task is the only consumer and the only writer of
// AppState / AppNotes after setup() (plan 15 I8); setup() writes them before serialCliBegin().
#pragma once

#include <stdint.h>

#include "AppBus.h"

namespace app_bus_owner {

struct Item { app::Command cmd; app::CallResult* result; void* done; };  // done: semaphore or nullptr

// Creates the queue (16 items), the state mutex and the call semaphore, and records the one
// task that may use app_bus::call (the Arduino loop task, which runs setup()). False: the queue
// could not be created (the mutex and the semaphore are static and always exist afterwards).
bool  begin(void* call_task);
// setup() calls this once the manager task exists. Until then app_bus::call returns Undelivered.
void  ownerStarted();
// Manager task: next item, waiting up to wait_ms. False: nothing arrived.
bool  receive(Item* out, uint32_t wait_ms);
// Manager task: gives `done` when it is not nullptr. Call after *result and every state
// commit of the item are written.
void  complete(const Item& it);
// lock, fn, stateCommit, unlock. fn copies values in and does nothing else.
void  mutateState(void (*fn)(app::AppState*, void*), void* arg);
// lock, fn, unlock (the notes functions keep their own generation).
void  mutateNotes(void (*fn)(app::AppNotes*, void*), void* arg);
// +1 on the drop counter (its own portMUX, unchanged code).
void  bumpDrop();

}  // namespace app_bus_owner

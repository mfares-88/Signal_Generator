// src/app_bus_owner.h — manager side of the application bus (cycle 15, plan 15 §6.6, G6;
// cycle 16, plan 16 §6.5, G3: table record, saved list, live source).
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
// Cycle 20 FW2 (plan 20 §20.3.4): the link task calls this once with its own handle before its first
// app_bus::callFromLink. Creates the link's completion semaphore (static, distinct from call()'s) and
// records the one task that may use callFromLink. False: link_task is nullptr. Task context only.
bool  beginLink(void* link_task);
// Manager task: next item, waiting up to wait_ms. False: nothing arrived.
bool  receive(Item* out, uint32_t wait_ms);
// Manager task: gives `done` when it is not nullptr. Call after *result and every state
// commit of the item are written.
void  complete(const Item& it);
// Cycle 20 G-R2 (races F-R2): the single-issuer rule of the five profile commands (ProfilePut, ProfileGet,
// ProfileDelete, ProfileApply, PhaseSet), checked by the owner. The link task's lock-free reads (row cache,
// compile buffer, profile status) are safe only because the link task alone issues them, through
// app_bus::callFromLink, and waits meanwhile. Manager task, before running an item. True: run it. False:
// a profile command that did not come through the link's caller, i.e. from app_bus::call (whose body is frozen by rows
// FW.1 / W.10); it is answered Unsupported (CallResult.status and ProfileCall.err) without running, and
// complete() releases its caller as usual.
bool  admit(const Item& it);
// lock, fn, stateCommit, unlock. fn copies values in and does nothing else.
void  mutateState(void (*fn)(app::AppState*, void*), void* arg);
// Cycle 16 (plan 16 §6.10, G8): the executor's whole record. lock; every field of s except
// generation, drop_count and notes_generation (the owner's, filled in by readState); stateCommit;
// unlock. The same commit as mutateState with a fn that assigns those fields.
void  commitState(const app::AppState& s);
// lock, fn, unlock (the notes functions keep their own generation).
void  mutateNotes(void (*fn)(app::AppNotes*, void*), void* arg);
// +1 on the drop counter (its own portMUX, unchanged code).
void  bumpDrop();

// ---- cycle 16 (plan 16 §6.5, G3) ----
// The table the engine plays: lock; store the record (valid = 1); seq = tableSeqNext(seq);
// unlock. The owner calls it before it frees a table it replaces (plan 16 I8): once it has
// returned, no reader is copying from the previous table.
void  setActiveTable(const uint8_t* table, uint16_t slot_count, uint16_t degrees,
                     uint8_t channel_mask);
// lock; savedBegin; fn; unlock. fn fills the list with savedAdd / savedSetActive only.
void  mutateSaved(void (*fn)(app::SavedList*, void*), void* arg);
// The values app_bus::readLive returns. Called once in setup() before the UI starts; fn must be
// task-safe (each value it reads is one aligned word) and must not block.
void  setLiveSource(void (*fn)(app::Live*));

// ---- cycle 17 (plan 17 §5.7, G4) ----
// The stored-source list app_bus::readStored returns: lock; copy l; unlock. Before begin() the
// copy is made without the mutex (no reader runs yet), as mutateSaved does.
void  setStored(const app::StoredList& l);
// seq of the published table record (app::TableInfo::seq): lock; read; unlock. Before begin()
// read without the mutex.
uint32_t tableSeq();

// ---- cycle 20 (plan 20 §6.2, report path; bound into app::OwnerOps by exec_ports_esp) ----
// Manager task. Each takes the state mutex for one struct copy and calls nothing while it holds it.
// true: a waiting report was moved to *out; the bus's slot is wiped (it holds the SoftAP password).
bool  takeLinkReport(app::LinkReport* out);
bool  takeNetScan(app::NetScan* out);
// The owner's LinkState / NetScan, published for readLink / readNetScan; the bus sets generation.
void  setLink(const app::LinkState& s);
void  setNetScan(const app::NetScan& s);

}  // namespace app_bus_owner

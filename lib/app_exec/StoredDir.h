// lib/app_exec/StoredDir.h - the directory of stored DSL sources the UI lists (cycle 17, plan 17
// §5.6, decision D3). Owner side: scanned in setup() and after a save or delete, never when a list
// is opened (I12). Plain C++17; the platform enters through hooks.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/Stored.h"

namespace app_exec {
constexpr size_t kStoredVisitMax = 64;   // directory entries one scan may open
struct StoredDirHooks {
  void* ctx;
  // PatternStorage::listPatternsBounded: at most `max` names, at most `visit_max` entries opened;
  // *more = entries were left unread.
  size_t   (*list)(void* ctx, char names[][app::kKeyBufLen], size_t max, size_t visit_max, bool* more);
  bool     (*save)(void* ctx, const char* name, const char* src);           // PatternStorage::saveDslSafe
  bool     (*remove)(void* ctx, const char* name);                          // PatternStorage::deletePattern
  uint32_t (*tableSeq)(void* ctx);                 // seq of the published table record
  void     (*publish)(void* ctx, const app::StoredList& l);   // bus copy, then the UI notification
};
struct StoredDir { StoredDirHooks hooks; app::StoredList list; char active_name[app::kKeyBufLen];
                   uint32_t active_seq; bool dirty; };       // one static instance, manager task only
void storedDirInit(StoredDir* d, const StoredDirHooks& hooks);   // empty list, no active, dirty = true
// hooks.save; dirty = true whatever it returns (a failed write is rescanned too); when name equals
// active_name the marker is cleared (the stored text is no longer what plays). Returns the hook's result.
bool storedSave(StoredDir* d, const char* name, const char* src);
// hooks.remove; dirty = true; when name equals active_name the marker is cleared. Returns the hook's result.
bool storedRemove(StoredDir* d, const char* name);
// active_name = name (a name of kKeyBufLen characters or more, nullptr or "": ignored);
// active_seq = hooks.tableSeq(); storedSetActive; list.seq + 1; hooks.publish.
void storedMarkLoaded(StoredDir* d, const char* name);
// 1. dirty: dirty = false; storedBegin; n = hooks.list(list.name, kStoredMax, kStoredVisitMax, &more);
//    storedAdopt(n, more). If active_name is not empty and not in the list (it can only be hidden
//    by the capacity: a delete clears the marker): it replaces the last row, the rows are sorted
//    again and full = 1. storedSetActive(active_name).
// 2. active_name not empty and hooks.tableSeq() != active_seq: active_name = ""; list.active = -1.
// 3. if 1 or 2 changed anything: list.seq + 1 (once) and hooks.publish. Returns whether it published.
bool storedSync(StoredDir* d);
}  // namespace app_exec

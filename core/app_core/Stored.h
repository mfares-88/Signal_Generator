// core/app_core/Stored.h - the DSL sources kept in storage, as the UI lists them (cycle 17).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "app_core/AppState.h"
namespace app {
constexpr size_t kStoredMax = 16;
struct StoredList { uint32_t seq; uint8_t count; int8_t active; uint8_t full; uint8_t reserved;
                    char name[kStoredMax][kKeyBufLen]; };   // 1,032 bytes
// active: index of the name whose load produced the table now playing, or -1.
// full: 1 when the scan stopped before the end of the directory (files exist that are not listed).
void storedInit(StoredList* l);    // every byte zero, active = -1
void storedBegin(StoredList* l);   // count = 0, active = -1, full = 0; seq + 1 (wraps)
// After a scan wrote n names into l->name[0..n): n is clamped to kStoredMax; full = more ? 1 : 0;
// empty names are dropped; names are sorted ascending by byte value; a repeated name is kept once;
// count = the number kept.
void storedAdopt(StoredList* l, size_t n, bool more);
int  storedFind(const StoredList* l, const char* name);   // index, or -1 (also for nullptr / "")
void storedSetActive(StoredList* l, const char* name);    // active = storedFind(l, name)
}  // namespace app

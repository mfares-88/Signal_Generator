// core/app_core/Saved.h - the list of user patterns the UI shows (cycle 16, plan 16 §6.4).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "app_core/AppState.h"
namespace app {
constexpr size_t kSavedMax = 16;   // = PatternLibrary::kUserCapacity (static_assert in lib/app_exec)
struct SavedEntry { char key[kKeyBufLen]; uint16_t slot_count; uint16_t degrees;
                    uint8_t channel_mask; uint8_t reserved; };
struct SavedList  { uint32_t seq; uint8_t count; int8_t active;   // active: index, or -1
                    SavedEntry entry[kSavedMax]; };

void savedInit(SavedList* l);     // seq = 0, count = 0, active = -1, all other bytes zero
void savedBegin(SavedList* l);    // count = 0, active = -1; seq + 1 (wraps)
// False and nothing stored when: the list is full, key is nullptr or "", key has kKeyBufLen or
// more characters (never cut: a cut key could not be selected), or the key is already present.
bool savedAdd(SavedList* l, const char* key, uint16_t slot_count, uint16_t degrees, uint8_t channel_mask);
int  savedFind(const SavedList* l, const char* key);   // index, or -1 (also for nullptr / "")
void savedSetActive(SavedList* l, const char* key);    // active = savedFind(l, key)
}  // namespace app

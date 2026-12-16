#include "app_core/Saved.h"
#include <string.h>
namespace app {

void savedInit(SavedList* l) {
  memset(l, 0, sizeof *l);
  l->active = -1;
}

void savedBegin(SavedList* l) {
  l->count = 0;
  l->active = -1;
  l->seq = l->seq + 1u;
}

int savedFind(const SavedList* l, const char* key) {
  if (key == nullptr || key[0] == '\0') return -1;
  for (uint8_t i = 0; i < l->count; ++i)
    if (strcmp(l->entry[i].key, key) == 0) return (int)i;
  return -1;
}

bool savedAdd(SavedList* l, const char* key, uint16_t slot_count, uint16_t degrees,
              uint8_t channel_mask) {
  if (key == nullptr || key[0] == '\0') return false;
  if (l->count >= kSavedMax) return false;
  const size_t n = strlen(key);
  if (n >= kKeyBufLen) return false;
  if (savedFind(l, key) >= 0) return false;
  SavedEntry& e = l->entry[l->count];
  memset(&e, 0, sizeof e);
  memcpy(e.key, key, n + 1);
  e.slot_count = slot_count;
  e.degrees = degrees;
  e.channel_mask = channel_mask;
  ++l->count;
  return true;
}

void savedSetActive(SavedList* l, const char* key) { l->active = (int8_t)savedFind(l, key); }

}  // namespace app

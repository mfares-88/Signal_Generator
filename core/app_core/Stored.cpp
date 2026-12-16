// core/app_core/Stored.cpp - the list of stored DSL source names (cycle 17, plan 17 section 5.2).
#include "app_core/Stored.h"

#include <string.h>

namespace app {

void storedInit(StoredList* l) {
  memset(l, 0, sizeof *l);
  l->active = -1;
}

void storedBegin(StoredList* l) {
  l->count = 0;
  l->active = -1;
  l->full = 0;
  l->seq = l->seq + 1;
}

void storedAdopt(StoredList* l, size_t n, bool more) {
  if (n > kStoredMax) n = kStoredMax;
  // Drop empty names, keeping the rest in scan order.
  size_t kept = 0;
  for (size_t i = 0; i < n; ++i) {
    l->name[i][kKeyBufLen - 1] = '\0';
    if (l->name[i][0] == '\0') continue;
    if (kept != i) memcpy(l->name[kept], l->name[i], kKeyBufLen);
    ++kept;
  }
  // Insertion sort, ascending by byte value (strcmp compares unsigned bytes).
  for (size_t i = 1; i < kept; ++i) {
    char tmp[kKeyBufLen];
    memcpy(tmp, l->name[i], kKeyBufLen);
    size_t j = i;
    while (j > 0 && strcmp(l->name[j - 1], tmp) > 0) {
      memcpy(l->name[j], l->name[j - 1], kKeyBufLen);
      --j;
    }
    memcpy(l->name[j], tmp, kKeyBufLen);
  }
  // Keep a repeated name once.
  size_t out = 0;
  for (size_t i = 0; i < kept; ++i) {
    if (out > 0 && strcmp(l->name[out - 1], l->name[i]) == 0) continue;
    if (out != i) memcpy(l->name[out], l->name[i], kKeyBufLen);
    ++out;
  }
  for (size_t i = out; i < kStoredMax; ++i) memset(l->name[i], 0, kKeyBufLen);
  l->count = (uint8_t)out;
  l->full = more ? 1 : 0;
}

int storedFind(const StoredList* l, const char* name) {
  if (name == nullptr || name[0] == '\0') return -1;
  for (size_t i = 0; i < l->count && i < kStoredMax; ++i) {
    if (strncmp(l->name[i], name, kKeyBufLen) == 0 && strlen(name) < kKeyBufLen) return (int)i;
  }
  return -1;
}

void storedSetActive(StoredList* l, const char* name) {
  l->active = (int8_t)storedFind(l, name);
}

}  // namespace app

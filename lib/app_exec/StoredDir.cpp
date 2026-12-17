// lib/app_exec/StoredDir.cpp - see StoredDir.h.
#include "StoredDir.h"

#include <string.h>

namespace app_exec {
namespace {
bool sameName(const StoredDir* d, const char* name) {
  return name && d->active_name[0] && strcmp(d->active_name, name) == 0;
}

// The active name is hidden by the capacity: it takes the place of the last row, then the rows are
// put back in byte order.
void keepActive(StoredDir* d) {
  app::StoredList& l = d->list;
  if (l.count != app::kStoredMax) return;     // room left: a name that is not listed is not stored
  strncpy(l.name[l.count - 1], d->active_name, app::kKeyBufLen - 1);
  l.name[l.count - 1][app::kKeyBufLen - 1] = '\0';
  for (int i = l.count - 1; i > 0 && strcmp(l.name[i - 1], l.name[i]) > 0; --i) {
    char t[app::kKeyBufLen];
    memcpy(t, l.name[i - 1], sizeof t);
    memcpy(l.name[i - 1], l.name[i], sizeof t);
    memcpy(l.name[i], t, sizeof t);
  }
  l.full = 1;
}
}  // namespace

void storedDirInit(StoredDir* d, const StoredDirHooks& hooks) {
  memset(d, 0, sizeof *d);
  d->hooks = hooks;
  app::storedInit(&d->list);
  d->dirty = true;
}

bool storedSave(StoredDir* d, const char* name, const char* src) {
  const bool ok = d->hooks.save(d->hooks.ctx, name, src);
  d->dirty = true;
  if (sameName(d, name)) d->active_name[0] = '\0';
  return ok;
}

bool storedRemove(StoredDir* d, const char* name) {
  const bool ok = d->hooks.remove(d->hooks.ctx, name);
  d->dirty = true;
  if (sameName(d, name)) d->active_name[0] = '\0';
  return ok;
}

void storedMarkLoaded(StoredDir* d, const char* name) {
  if (!name || !name[0] || strlen(name) >= app::kKeyBufLen) return;
  strcpy(d->active_name, name);
  d->active_seq = d->hooks.tableSeq(d->hooks.ctx);
  app::storedSetActive(&d->list, d->active_name);
  d->list.seq += 1;
  d->hooks.publish(d->hooks.ctx, d->list);
}

bool storedSync(StoredDir* d) {
  bool changed = false;
  if (d->dirty) {
    d->dirty = false;
    app::storedBegin(&d->list);
    bool more = false;
    const size_t n = d->hooks.list(d->hooks.ctx, d->list.name, app::kStoredMax, kStoredVisitMax, &more);
    app::storedAdopt(&d->list, n, more);
    if (d->active_name[0] && app::storedFind(&d->list, d->active_name) < 0) keepActive(d);
    app::storedSetActive(&d->list, d->active_name);
    changed = true;
  }
  if (d->active_name[0] && d->hooks.tableSeq(d->hooks.ctx) != d->active_seq) {
    d->active_name[0] = '\0';
    d->list.active = -1;
    changed = true;
  }
  if (changed) {
    d->list.seq += 1;
    d->hooks.publish(d->hooks.ctx, d->list);
  }
  return changed;
}

}  // namespace app_exec

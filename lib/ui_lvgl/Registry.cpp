// Screen registry (plan 16 §6.7, D6). Plain C++: no LVGL header, no framework. The table and the
// class are private; the only way to read a screen is offeredCount / offeredAt, which return
// screens that are offered for the class given to registryStart.
#include "Registry.h"

#include <string.h>

namespace ui {

namespace {
ScreenDesc   g_screens[kMaxScreens];
size_t       g_count   = 0;
bool         g_started = false;
app::UiClass g_class   = app::UiClass::Headless;

bool offered(const ScreenDesc& d) {
  if (g_class == app::UiClass::Headless) return false;
  return (uint8_t)g_class >= (uint8_t)d.min_class;
}
}  // namespace

bool registerScreen(const ScreenDesc& d) {
  if (g_started || !d.id || g_count >= kMaxScreens) return false;
  for (size_t i = 0; i < g_count; ++i) {
    if (strcmp(g_screens[i].id, d.id) == 0) return false;
  }
  g_screens[g_count++] = d;
  return true;
}

void registryStart(app::UiClass c) {
  if (g_started) return;
  g_class   = c;
  g_started = true;
}

size_t offeredCount(ScreenKind k) {
  if (!g_started) return 0;
  size_t n = 0;
  for (size_t i = 0; i < g_count; ++i) {
    if (g_screens[i].kind == k && offered(g_screens[i])) ++n;
  }
  return n;
}

const ScreenDesc* offeredAt(ScreenKind k, size_t i) {
  if (!g_started) return nullptr;
  size_t n = 0;
  for (size_t j = 0; j < g_count; ++j) {
    if (g_screens[j].kind != k || !offered(g_screens[j])) continue;
    if (n == i) return &g_screens[j];
    ++n;
  }
  return nullptr;
}

void registryClear() {
  g_count   = 0;
  g_started = false;
  g_class   = app::UiClass::Headless;
  memset(g_screens, 0, sizeof(g_screens));
}

}  // namespace ui

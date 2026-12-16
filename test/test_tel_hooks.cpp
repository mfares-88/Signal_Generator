// test/test_tel_hooks.cpp - lib/app_exec/TelHooks (plan 16 §20.2): the thirteen WifiLinkTelemetry
// members over a test-local app_bus::readState / readLive, a distinct value per field.
#include <stdio.h>
#include <string.h>

#include "AppBus.h"
#include "TelHooks.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static app::AppState g_state;
static app::Live g_live;
static int g_state_reads = 0, g_live_reads = 0;

namespace app_bus {
void readState(app::AppState* out) { ++g_state_reads; *out = g_state; }
void readLive(app::Live* out) { ++g_live_reads; *out = g_live; }
}  // namespace app_bus

static void onLink(const char*, const char*, const char*) {}

int main() {
  memset(&g_state, 0, sizeof g_state);
  g_state.running = 1;
  g_state.base_rpm = 2750;
  g_state.pattern_degrees = 720;
  g_state.channel_mask = 0x07;
  g_state.inverted = 1;
  g_state.drop_count = 31;
  g_state.stall_count = 4;
  g_state.generation = 9;       // fields no hook reads, all different from the ones that are read
  g_state.sweep_low_rpm = 11;
  snprintf(g_state.pattern_key, sizeof g_state.pattern_key, "first_key");
  g_live.rpm_now = 3333;
  g_live.edge = 4444;
  g_live.cycle_us = 55555;

  const WifiLinkTelemetry t = app_exec::telHooks(onLink);
  CHECK(t.isRunning && t.currentRpm && t.baseRpm && t.activePatternKey && t.activeDegrees && t.channelMask &&
        t.inverted && t.edgeCounter && t.cycleDurationUs && t.dropCount && t.dslError && t.onLink && t.stallCount);
  CHECK(t.onLink == onLink);

  auto reads = [](int s, int l) { return g_state_reads == s && g_live_reads == l; };
  g_state_reads = g_live_reads = 0;
  CHECK(t.isRunning() == true && reads(1, 0));
  CHECK(t.baseRpm() == 2750 && reads(2, 0));
  CHECK(t.activeDegrees() == 720 && reads(3, 0));
  CHECK(t.channelMask() == 0x07 && reads(4, 0));
  CHECK(t.inverted() == true && reads(5, 0));
  CHECK(t.dropCount() == 31 && reads(6, 0));
  CHECK(t.stallCount() == 4 && reads(7, 0));
  CHECK(t.currentRpm() == 3333 && reads(7, 1));
  CHECK(t.edgeCounter() == 4444 && reads(7, 2));
  CHECK(t.cycleDurationUs() == 55555 && reads(7, 3));
  CHECK(!strcmp(t.dslError(), "") && reads(7, 3));

  // isRunning and inverted are (field != 0)
  g_state.running = 0; g_state.inverted = 0;
  CHECK(t.isRunning() == false && t.inverted() == false);
  g_state.running = 2; g_state.inverted = 2;
  CHECK(t.isRunning() == true && t.inverted() == true);

  // The key: one static buffer, valid until the next call, re-filled each time.
  g_state_reads = 0;
  const char* k1 = t.activePatternKey();
  CHECK(!strcmp(k1, "first_key") && g_state_reads == 1);
  snprintf(g_state.pattern_key, sizeof g_state.pattern_key, "second");
  const char* k2 = t.activePatternKey();
  CHECK(k1 == k2 && !strcmp(k2, "second") && g_state_reads == 2);
  memset(g_state.pattern_key, 'z', sizeof g_state.pattern_key);   // not terminated in the source
  const char* k3 = t.activePatternKey();
  CHECK(k3 == k1 && strlen(k3) == app::kKeyBufLen - 1 && k3[app::kKeyBufLen - 1] == '\0');
  memset(g_state.pattern_key, 0, sizeof g_state.pattern_key);
  CHECK(!strcmp(t.activePatternKey(), ""));

  // onLink as given, including nullptr
  CHECK(app_exec::telHooks(nullptr).onLink == nullptr);

  printf("checks=%d fail=%d\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}

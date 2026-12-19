// lib/app_exec/TelHooks.cpp - see TelHooks.h. Plain getters over app_bus; no state of their own
// except the one key buffer the wifi_link task owns.
#include "TelHooks.h"

#include <string.h>

#include "AppBus.h"

namespace app_exec {
namespace {

app::AppState state() {
  app::AppState s;
  app_bus::readState(&s);
  return s;
}
app::Live live() {
  app::Live l;
  app_bus::readLive(&l);
  return l;
}

bool        tIsRunning() { return state().running != 0; }
uint32_t    tCurrentRpm() { return live().rpm_now; }
uint32_t    tBaseRpm() { return state().base_rpm; }
// One static array, written only by the wifi_link task (the only caller of these hooks). It stays
// valid until that task calls the hook again, after the frame was formatted (plan 15 I14).
const char* tActivePatternKey() {
  static char key[app::kKeyBufLen];
  const app::AppState s = state();
  memcpy(key, s.pattern_key, sizeof(key));
  key[sizeof(key) - 1] = '\0';
  return key;
}
uint16_t    tActiveDegrees() { return state().pattern_degrees; }
uint8_t     tChannelMask() { return state().channel_mask; }
bool        tInverted() { return state().inverted != 0; }
uint16_t    tEdgeCounter() { return live().edge; }
uint32_t    tCycleDurationUs() { return live().cycle_us; }
uint32_t    tDropCount() { return state().drop_count; }
const char* tDslError() { return ""; }   // no DSL error text is kept (plan 16 D18)
uint32_t    tStallCount() { return state().stall_count; }

}  // namespace

WifiLinkTelemetry telHooks(void (*on_link)(const char* ip, const char* ssid, const char* mode)) {
  return WifiLinkTelemetry{tIsRunning, tCurrentRpm, tBaseRpm, tActivePatternKey, tActiveDegrees,
                           tChannelMask, tInverted, tEdgeCounter, tCycleDurationUs, tDropCount,
                           tDslError, on_link, tStallCount};
}

}  // namespace app_exec

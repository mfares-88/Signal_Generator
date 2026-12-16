// lib/app_exec/TelHooks.h - the WifiLinkTelemetry getters over app_bus (cycle 16, plan 16 §20.2).
#pragma once
#include "wifi_link.h"

namespace app_exec {

// The thirteen members of WifiLinkTelemetry, in declaration order. Called only by the
// wifi_link task. State getters read one app_bus::readState copy each; isRunning and inverted
// are (field != 0); currentRpm, edgeCounter, cycleDurationUs read one app_bus::readLive each
// (rpm_now, edge, cycle_us); activePatternKey copies pattern_key into one static
// char[app::kKeyBufLen] (terminated) and returns that buffer; dslError returns "";
// stallCount returns stall_count; onLink = on_link as given (may be nullptr).
WifiLinkTelemetry telHooks(void (*on_link)(const char* ip, const char* ssid, const char* mode));

}  // namespace app_exec

// lib/wifi_link/wifi_link.h — Cycle 7, Agent F.
//
// Public API for the WiFi companion-link transport. This is a SECOND
// transport onto the existing application bus (app_bus) — never a new backend.
// It mirrors serial_cli.cpp's role over TCP: inbound NDJSON command frames
// become app_bus::submit() calls; outbound NDJSON telemetry is pushed at 5–10 Hz.
//
// The header references NO main.cpp globals. All telemetry is read through the
// function-pointer hooks in WifiLinkTelemetry, populated by Agent E. Cycle 20 adds the
// network control port (ports/INetControl.h, core types only).
//
// Threading: wifiLinkInit() spawns ONE FreeRTOS task (Core 0, prio 1) that
// owns all WiFi / NetworkServer / NetworkClient / mDNS state. No other code
// touches that state. The generator is a hardware gptimer IRAM ISR and is
// immune to this task's scheduling (plan §2.1).
//
// Cycle 20 FW2 (plan 20 §20.3.5, D-L19, D-L20): the same task serves TCP 3333 and the WebSocket
// listener on 3334 (link_sessions.h), protocol 1 and 2, one client per port, and is the one
// caller of app_bus::callFromLink, for the profile commands.

#pragma once

#include <stdint.h>

#include "INetControl.h"

// Telemetry + link hooks. Every field is a function pointer that the
// wifi_link task calls (from Core 0) to read a consistent-enough snapshot
// of generator state without reaching into main.cpp globals directly.
//
// Reads are unguarded single-word loads (plan D8); per-frame snapshot
// consistency at 5–10 Hz is acceptable for these non-safety-critical fields.
//
// Any hook MAY be null; the task must null-check before calling.
struct WifiLinkTelemetry {
  bool        (*isRunning)();         // gRunning
  uint32_t    (*currentRpm)();        // sweepCurrentRpm() (live, post-sweep)
  uint32_t    (*baseRpm)();           // AppState.base_rpm (commanded base)
  const char* (*activePatternKey)();  // gActivePattern->name_key (.rodata, may be null)
  uint16_t    (*activeDegrees)();     // gActivePattern->degrees (360/720)
  uint8_t     (*channelMask)();       // gActivePattern->channel_mask
  bool        (*inverted)();          // gInverted
  uint16_t    (*edgeCounter)();       // gGen.getEdgeCounter() (wrapping u16, D15)
  uint32_t    (*cycleDurationUs)();   // gGen.getCycleDurationUs() (full-table period)
  uint32_t    (*dropCount)();         // gUiMsgDropCount (read under mux by hook)
  const char* (*dslError)();          // AppNotes.dsl_error ("" when none)

  // Pushes the live link state to the on-board LCD label without this lib
  // ever including LVGL headers. Called on every interface IP change.
  //   ip   : dotted-quad string ("" while connecting)
  //   ssid : home SSID (STA) or SoftAP SSID (AP)
  //   mode : "AP" | "STA" | "CONNECTING" | "DISCONNECTED"
  void        (*onLink)(const char* ip, const char* ssid, const char* mode);

  // Cycle 14 (plan 14 D13): stalls since boot, never reset. Last member so
  // existing initialisers keep their order. A null hook reports 0.
  uint32_t    (*stallCount)();

  // Cycle 20 (plan 20 §21.4, A-R4-5): the manager task's stack high-water mark in bytes, for the
  // mem: line. Last member; a null hook prints 0.
  uint32_t    (*mgrStackFree)() = nullptr;

  // Cycle 20 FW2 (plan 20 §20.3.5, D-L21, cut C-FW2): true once the table player is bound (gate FW3).
  // It sets caps.features.profile_play and phase, read at every new link connection. Last member;
  // a null hook advertises neither, so profile.apply and phase.set answer UNSUPPORTED.
  bool        (*profilePlay)() = nullptr;
};

// One-shot init. Copies the hook struct (the pointer need not outlive the
// call), creates the event queue, spawns the wifi_link task (Core 0, prio 1), which brings up
// WiFi as the driver of app::NetFsm (plan 20 §21): station first when credentials are stored,
// SoftAP otherwise and as the fallback. Safe to call exactly once from setup() after the bus
// queue exists and the generator started. False: the queue or the task could not be created;
// the caller then reports LinkMode::Unavailable itself (plan 20 §20.3.2 m5).
bool wifiLinkInit(const WifiLinkTelemetry* hooks);

// Cycle 20 (plan 20 §6.2, §6.10): the WiFi control the executor's NetOps forwards to. Always
// valid, also when the task was never started. request() never blocks: one atomic exchange for
// the busy flag and one short critical section that copies the request into a one-slot mailbox.
ports::INetControl* wifiLinkNetControl();

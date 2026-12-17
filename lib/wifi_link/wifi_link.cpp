// lib/wifi_link/wifi_link.cpp — Cycle 7, Agent F; cycle 20 gate W1 (plan 20 §6.10, §20, §21.3,
// §21.4). See wifi_link.h.
//
// One FreeRTOS task (Core 0, prio 1) owns ALL WiFi / NetworkServer / NetworkClient / mDNS state.
// Inbound NDJSON command frames become app_bus::submit() calls (via cmd_dispatch); link/query
// frames are handled here; outbound telemetry is pushed at ~8 Hz.
//
// Cycle 20 FW2 (plan 20 §20.3.5, D-L19, D-L20): the connections are link_sessions' (TCP 3333 and
// WebSocket 3334, protocol 1 and 2, one client per port); a protocol-1 frame comes back here
// through legacyFrame(). This task registers itself as the caller of app_bus::callFromLink. Its
// stack is 12,288 bytes (profile.compile runs here).
//
// Cycle 20: this file is the DRIVER of app::NetFsm (core/app_core/NetFsm.h). The machine decides
// every mode change, every connection attempt and every timing; the driver turns WiFi events into
// machine events and performs the action bits the machine returns, in ascending order of value.
//   - The WiFi event handler only queues one record {kind, reason, tag, t} (16 deep, no wait);
//     the task steps the machine once per record, in order (§21.3 rule 2).
//   - tag = the driver's open join (or scan) identity when the handler runs (rule 3).
//   - WiFi.setAutoReconnect(false) once, before the first WiFi.begin; WiFi.begin appears in one
//     function only (staJoin); nothing else reconnects (rule 1).
//   - Before a join the station leaves its network and the task waits for that disconnect, at
//     most app::kLeaveWaitMs (rule 4).
//   - One busy flag, set only by netBusyTryAcquire() and cleared only where kActReleaseBusy is
//     handled (rule 6).
// No serial line carries a password, a station network name or a MAC; the SoftAP SSID appears in
// the "SoftAP up" line only (plan 20 §6.10 item 3, D-W19).
//
// APIs checked against arduino-esp32 3.3.13 and its IDF 5.5 libraries (see the W1 report):
//   WiFi.mode (WiFiGeneric.cpp:602-707), setAutoReconnect (STA.cpp:600), WiFi.begin
//   (WiFiSTA.cpp:85-95), disconnect (WiFiSTA.cpp:134-142, STA.cpp:537-554), scanNetworks /
//   scanComplete / scanDelete / getScanInfoByIndex (WiFiScan.h:38-60, WiFiScan.cpp:68-187),
//   softAP / softAPdisconnect / softAPgetStationNum (WiFiAP.h:92-111), onEvent
//   (WiFiGeneric.h:91), NetworkServer::accept, NetworkClient::localIP (NetworkClient.h:110),
//   esp_fill_random (esp_random.h:43), heap_caps_get_free_size / _minimum_free_size /
//   _largest_free_block (esp_heap_caps.h:218-251), uxTaskGetStackHighWaterMark (task.h:1513).
// Cycle 20 G-R fixes (W1 review F1, F3, F5-F9; secrets 2-4), checked against the same tree:
//   the framework's one retry (STA.cpp:117, :138-173: first_connect, reason 0 counted as 1, every
//   reason but 8) and its connect() (STA.cpp:333-358: get_config, set_config, then connect);
//   event dispatch (NetworkEvents.cpp:115-160: one task, one callback list, onSysEvent entries
//   first), Network.postEvent (NetworkEvents.h:247, public), the WiFi handlers on the default event
//   loop (STA.cpp:278-281, NetworkInterface.cpp:74-80); esp_event_post /
//   esp_event_handler_instance_register / ESP_EVENT_DEFINE_BASE (esp_event.h:247,365,
//   esp_event_base.h:17); esp_wifi_scan_stop, esp_wifi_clear_ap_list, esp_wifi_get_config
//   (esp_wifi.h:609,676,1066); wifi_event_sta_disconnected_t (esp_wifi_types_generic.h:1193-1199,
//   reason is uint8_t); the scan-done rules (IDF wifi-driver/overview.rst:248-258: one SCAN_DONE per
//   started scan, also when stopped or overridden) and the disconnect rule (:289-293).

#include "wifi_link.h"

#include <atomic>
#include <stdio.h>
#include <string.h>

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_event.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>      // esp_read_mac(): efuse MAC, valid before WiFi init (SoftAP SSID only)
#include <esp_random.h>
#include <esp_wifi.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "AppBus.h"
#include "app_core/Net.h"
#include "app_core/NetFsm.h"
#include "cmd_dispatch.h"
#include "link_sessions.h"
#include "wifi_creds.h"

// Declared in src/app_bus_owner.h (cycle 20 FW2, plan 20 §20.3.4). src/ is not on a library's include path
// (PlatformIO adds the project's include/ and src/ to the project build only: piolib.py, ProjectAsLibBuilder),
// so the declaration is repeated here with the same signature; a drift is a link error, not a silent one.
namespace app_bus_owner { bool beginLink(void* link_task); }

// Forward decl (definition at global scope below) so handleHello() can emit an
// immediate telemetry frame on connect.
void wifiLinkEmitTelemetryNow();

namespace {

// ---- Config constants (no machine timing here: every timing constant is app::NetFsm's) --------
constexpr uint16_t kTcpPort       = link_sessions::kTcpPort;
constexpr uint32_t kTelPeriodMs   = 125;    // ~8 Hz telemetry (5–10 Hz band)
constexpr const char* kMdnsHost   = "siggen";
constexpr const char* kMdnsFqdn   = "siggen.local";
constexpr uint32_t kTaskStackBytes = 12288;  // plan 20 D-L19: sessions and profile.compile run on this task
constexpr UBaseType_t kEvqDepth   = 16;     // plan 20 §21.3 rule 2
constexpr uint32_t kClientPollMs  = 250;    // SoftAP stations and link clients sampled (R3-14)
constexpr uint32_t kMemPeriodMs   = 10000;  // mem: line period (plan 20 §21.4)
constexpr uint32_t kMemBootWindowMs = 15u * 60u * 1000u;
constexpr uint32_t kRetryRefreshMs = 1000;  // Fallback: retry_s refreshed in the bus, no serial line
// Per-channel dwell of the saved-network search, derived from the machine's own deadline for it
// so that 13 channels end well inside app::kScanSavedMs. The full scan keeps the framework's
// default dwell (WiFiScan.h:38).
constexpr uint32_t kScanSavedDwellMs = app::kScanSavedMs / 26u;
constexpr uint32_t kScanAllDwellMs   = 300;
constexpr uint16_t kReasonLeave      = WIFI_REASON_ASSOC_LEAVE;   // 8: the station left itself
// Driver bounds, derived from the machine's constants (no machine timing of their own):
// how long a leave that ended without its event may still deliver it (F3), and how long the IDF may
// owe the SCAN_DONE of a started or stopped scan before the count is resynchronised (F5).
constexpr uint32_t kLateLeaveMs  = 2u * app::kLeaveWaitMs;
constexpr uint32_t kScanOwedMaxMs = app::kScanAllMs + app::kLeaveWaitMs;

// ---- Hooks (copied from caller) -------------------------------------------
WifiLinkTelemetry s_hooks{};

// ---- The machine and the busy flag ------------------------------------------------------------
app::NetFsm           s_fsm;
// One aligned word, not a bool: a one-byte atomic exchange links newlib's __atomic_exchange_1
// (stdatomic.c), which ESP-IDF places in IRAM, and .iram0.text must not grow (plan 20 §20.7).
std::atomic<uint32_t> s_net_busy{0};

// The one test-and-set of the busy flag (plan 20 §21.3 rule 6): request(), provision, scan.
bool netBusyTryAcquire() { return !s_net_busy.exchange(true); }

// ---- Event queue (plan 20 §21.3 rules 2, 3) ---------------------------------------------------
enum : uint8_t { kEvGotIp = 1, kEvDisc = 2, kEvScanDone = 3 };
enum : uint8_t { kFlFwRetry = 1 };     // kEvDisc: the framework restarted the station on this event
// reason: disconnect reason, or scan status. ssid_h: 16-bit hash of the network a disconnect names
// (0: none given). Not a secret: the name is broadcast; it only tells two networks apart (F7).
struct EvRec { uint8_t kind; uint8_t tag; uint8_t flags; uint8_t rsv; uint16_t reason; uint16_t ssid_h; uint32_t t; };
QueueHandle_t     s_evq = nullptr;
volatile uint32_t s_evq_dropped = 0;   // written by the event handler only
volatile uint8_t  s_join_tag = 0;      // the open join identity; written by the wifi task only
volatile uint8_t  s_scan_tag = 0;      // the open scan identity; written by the wifi task only

// Written by the event handler only (the Arduino event task), read by the wifi task.
// s_fw_first_used mirrors the framework's static first_connect (STA.cpp:117, :158-161): the handler
// sees every event right after the framework's handler, so it decides "this one was the retry" in
// step with the framework even when the record is then dropped (F9).
volatile uint8_t  s_fw_first_used = 0;
volatile uint8_t  s_fw_retry_lost = 0;  // the record of that retry could not be queued
volatile uint32_t s_scan_dones = 0;     // SCAN_DONE events handled (F5)
volatile uint8_t  s_barrier_ack = 0;    // the last barrier marker handled (eventBarrier)

// Records taken from the queue during a leave-wait that were not the leave, and scans that could
// not start: processed next, in order, before the queue.
EvRec    s_defer[kEvqDepth];
uint8_t  s_defer_head = 0, s_defer_count = 0;
uint32_t s_defer_dropped = 0;

// ---- Mailbox of the owner's requests (plan 20 §6.2 locking rule 1) ----------------------------
portMUX_TYPE    s_mb_mux = portMUX_INITIALIZER_UNLOCKED;
app::NetRequest s_mb{};              // the request that holds the busy flag
uint8_t         s_mb_full = 0;
uint8_t         s_mb_forget = 0;     // forget preempts: its own slot, no busy flag
uint8_t         s_mb_forget_seq = 0;

// ---- Identity and credentials (task only) -----------------------------------------------------
char    s_ap_ssid[app::kSsidBufLen] = {0};
char    s_appw[app::kPassBufLen] = {0};       // the SoftAP password (plan 20 §6.10 item 2)
uint8_t s_appw_saved = 0;
char    s_sta_ssid[app::kSsidBufLen] = {0};   // the saved network's name: LCD only, never printed
// A join request's or a provision's network, uncommitted until kActCommitCreds; also the password
// of a SET PASSWORD request. Wiped at the request's completion (plan 20 §21.3 rule 5).
char    s_pend_ssid[app::kSsidBufLen] = {0};
char    s_pend_pass[app::kPassBufLen] = {0};

// ---- Driver state (task only) -----------------------------------------------------------------
bool     s_sta_active = false;     // the station is connecting or connected, as far as we started it
bool     s_fw_retry_lost_seen = false;
bool     s_leave_measured = false;
uint16_t s_join_ssid_h = 0;        // ssid_h of the network the open join began with
// A leave that ended without its own event (F3, F6, F7): its late end may still come, carrying the
// identity that was set right after the leave. It is consumed only for that identity, only until
// `until`, and only before that join has an address. Never a flag without an identity.
struct LateLeave { uint8_t armed; uint8_t tag; uint16_t ssid_h; uint32_t until; };
LateLeave s_late = {0, 0, 0, 0};
bool     s_barrier_ready = false;
uint8_t  s_barrier_seq = 0;
esp_event_handler_instance_t s_barrier_inst = nullptr;
uint32_t s_scan_starts = 0;        // scans the IDF accepted (F5): each owes one SCAN_DONE
uint32_t s_scan_owed_t = 0;        // time of the last start or stop
bool     s_ap_up = false;          // the SoftAP really runs (D-W5: not with an invalid password)
bool     s_scan_running = false;
bool     s_scan_saved = false;
uint32_t s_scan_t0 = 0;
bool     s_frame_scan = false;     // a protocol-1 scan waits for its answer
uint32_t s_frame_scan_to = 0;      // link_sessions::replyToken() of the connection that asked for it
bool     s_frame_answered = false;
bool     s_mdns_up = false;
uint8_t  s_stations = 0;           // stations associated with the SoftAP
uint8_t  s_link_clients = 0;       // link clients connected through the SoftAP
bool     s_client_was = false;
uint32_t s_client_conns = 0;       // link_sessions::connections() at the last mem: line
uint16_t s_reported_retry = 0;
uint32_t s_last_poll = 0, s_last_mem = 0, s_last_refresh = 0;
uint32_t s_evq_printed = 0;

// ---- Buffers (static — zero per-tick heap). The link connections are link_sessions' (cycle 20 FW2).
char   s_tel[256];

constexpr const char* kAckOk         = "{\"t\":\"ack\",\"ok\":true}\n";
constexpr const char* kAckBusy       = "{\"t\":\"ack\",\"ok\":false,\"err\":\"busy\"}\n";
constexpr const char* kAckBadSsid    = "{\"t\":\"ack\",\"ok\":false,\"err\":\"bad ssid\"}\n";
constexpr const char* kAckScanFailed = "{\"t\":\"ack\",\"ok\":false,\"err\":\"scan failed\"}\n";

uint32_t step(const app::NetEvent& e, bool holds_busy);

// ---------------------------------------------------------------------------
// Socket emit sink passed to cmd_dispatch. Writes a frame (which carries its own '\n'), or a piece of
// one (scanRes), over TCP or WebSocket (link_sessions::emit): to the client whose request is being
// handled, otherwise to every connected client (telemetry, an asynchronous scanRes).
// ---------------------------------------------------------------------------
void socketEmit(const char* frame) {
  link_sessions::emit(frame, strlen(frame));
}

// ---------------------------------------------------------------------------
// Minimal flat-frame helpers (file-local). They only classify link-level
// frames (hello/list/scan/provision/forgetWifi) and read provision's fields;
// the command JSON scanner is core/app_core/Json.cpp. Kept until Phase 5.
// ---------------------------------------------------------------------------
const char* jsonFindKey(const char* json, const char* key) {
  const size_t klen = strlen(key);
  const char* p = json;
  while ((p = strchr(p, '"')) != nullptr) {
    const char* keyStart = p + 1;
    if (strncmp(keyStart, key, klen) == 0 && keyStart[klen] == '"') {
      const char* q = keyStart + klen + 1;
      while (*q == ' ' || *q == '\t') ++q;
      if (*q == ':') { ++q; while (*q == ' ' || *q == '\t') ++q; return q; }
    }
    const char* r = keyStart;
    while (*r && *r != '"') { if (*r == '\\' && r[1]) ++r; ++r; }
    p = (*r == '"') ? r + 1 : r;
  }
  return nullptr;
}

bool jsonGetStr(const char* json, const char* key, char* buf, size_t bufLen) {
  const char* v = jsonFindKey(json, key);
  if (!v || *v != '"') { if (bufLen) buf[0] = '\0'; return false; }
  ++v;
  size_t n = 0;
  while (*v && *v != '"' && n + 1 < bufLen) {
    char c = *v;
    if (c == '\\' && v[1]) {
      ++v;
      switch (*v) {
        case 'n': c = '\n'; break; case 't': c = '\t'; break;
        case 'r': c = '\r'; break; case '"': c = '"';  break;
        case '\\': c = '\\'; break; case '/': c = '/'; break;
        default: c = *v; break;
      }
    }
    buf[n++] = c; ++v;
  }
  buf[n] = '\0';
  return true;
}

bool jsonTypeIs(const char* json, const char* type) {
  char t[24];
  if (!jsonGetStr(json, "t", t, sizeof(t))) return false;
  return strcmp(t, type) == 0;
}

// ---- Names for the serial lines ---------------------------------------------------------------
const char* modeName(app::LinkMode m) {
  switch (m) {
    case app::LinkMode::Off:          return "Off";
    case app::LinkMode::Connecting:   return "Connecting";
    case app::LinkMode::Sta:          return "Sta";
    case app::LinkMode::Ap:           return "Ap";
    case app::LinkMode::Disconnected: return "Disconnected";
    case app::LinkMode::Unavailable:  return "Unavailable";
    case app::LinkMode::Fallback:     return "Fallback";
  }
  return "Off";
}

const char* reasonName(app::FallbackReason r) {
  switch (r) {
    case app::FallbackReason::None:          return "None";
    case app::FallbackReason::NoCredentials: return "NoCredentials";
    case app::FallbackReason::NoNetwork:     return "NoNetwork";
    case app::FallbackReason::AuthFailed:    return "AuthFailed";
    case app::FallbackReason::JoinTimeout:   return "JoinTimeout";
    case app::FallbackReason::LinkLost:      return "LinkLost";
  }
  return "None";
}

const char* originName(app::JoinKind k) {
  switch (k) {
    case app::JoinKind::Boot:      return "boot";
    case app::JoinKind::Rejoin:    return "rejoin";
    case app::JoinKind::Retry:     return "retry";
    case app::JoinKind::Lcd:       return "lcd";
    case app::JoinKind::Provision: return "provision";
    case app::JoinKind::Return:    return "return";
    case app::JoinKind::None:      break;
  }
  return "none";
}

// The protocol-1 mode text (plan 20 §20.3.1): Fallback and Ap are sent as AP.
const char* modeText(app::LinkMode m) {
  switch (m) {
    case app::LinkMode::Sta:        return "STA";
    case app::LinkMode::Ap:
    case app::LinkMode::Fallback:   return "AP";
    case app::LinkMode::Connecting: return "CONNECTING";
    default:                        return "DISCONNECTED";
  }
}

// Bounded text copy: at most cap - 1 bytes, always terminated.
void copyText(char* dst, size_t cap, const char* src) {
  const size_t n = src ? strnlen(src, cap - 1) : 0;
  if (n > 0) memcpy(dst, src, n);
  dst[n] = '\0';
}

void ipText(const IPAddress& ip, char* out, size_t cap) {
  snprintf(out, cap, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

// ---- mDNS -------------------------------------------------------------------------------------
// Started when an interface has an address (SoftAP up, station address); end() first to allow a
// re-advertise.
void startMdns() {
  MDNS.end();
  s_mdns_up = MDNS.begin(kMdnsHost);
  if (s_mdns_up) {
    MDNS.addService("siggen", "tcp", kTcpPort);
    MDNS.addServiceTxt("siggen", "tcp", "ver", "1");
    if (link_sessions::proto2()) {   // plan 20 §20.3.5: protocol 2 and the WebSocket port
      MDNS.addServiceTxt("siggen", "tcp", "proto", "2");
      MDNS.addServiceTxt("siggen", "tcp", "ws", "3334");
    }
  }
}

// ---- Deferred records -------------------------------------------------------------------------
void deferPush(const EvRec& r) {
  if (s_defer_count == kEvqDepth) { ++s_defer_dropped; return; }
  s_defer[(s_defer_head + s_defer_count) % kEvqDepth] = r;
  ++s_defer_count;
}

bool nextEvent(EvRec* r) {
  if (s_defer_count > 0) {
    *r = s_defer[s_defer_head];
    s_defer_head = (uint8_t)((s_defer_head + 1u) % kEvqDepth);
    --s_defer_count;
    return true;
  }
  return s_evq != nullptr && xQueueReceive(s_evq, r, 0) == pdTRUE;
}

// ---------------------------------------------------------------------------
// WiFi event handler (runs in the framework's arduino_events task, after the framework's own
// handlers: NetworkEvents.cpp:137-155, onSysEvent inserts at the front). It does nothing but put
// one record into the queue, without waiting; a failed send is counted (plan 20 §21.3 rule 2).
// Besides the record it keeps three words the wifi task reads: the framework-retry mirror (F9),
// the count of SCAN_DONE events (F5) and the last barrier marker (eventBarrier).
// ---------------------------------------------------------------------------
uint16_t ssidHash(const uint8_t* s, size_t n) {   // FNV-1a folded to 16 bits; 0 only for "none"
  if (n > 32) n = 32;
  if (n == 0) return 0;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n && s[i] != 0; ++i) h = (h ^ s[i]) * 16777619u;
  const uint16_t f = (uint16_t)(h ^ (h >> 16));
  return f ? f : 1;
}

void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  EvRec r{0, 0, 0, 0, 0, 0, (uint32_t)millis()};
  switch (event) {
    case ARDUINO_EVENT_NONE:   // the barrier marker: every event queued before it has been handled
      s_barrier_ack = info.wifi_sta_disconnected.reason;
      return;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      r.kind = kEvGotIp;
      r.tag = s_join_tag;
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
      r.kind = kEvDisc;
      r.tag = s_join_tag;
      r.reason = info.wifi_sta_disconnected.reason;
      r.ssid_h = ssidHash(info.wifi_sta_disconnected.ssid, info.wifi_sta_disconnected.ssid_len);
      // The framework's rule, in its own terms (STA.cpp:138-161): reason 0 counts as 1; the first
      // event of the boot whose reason is not 8 restarts the station.
      const uint8_t why = info.wifi_sta_disconnected.reason ? info.wifi_sta_disconnected.reason
                                                            : (uint8_t)WIFI_REASON_UNSPECIFIED;
      if (why != (uint8_t)WIFI_REASON_ASSOC_LEAVE && !s_fw_first_used) {
        s_fw_first_used = 1;
        r.flags = kFlFwRetry;
      }
      break;
    }
    case ARDUINO_EVENT_WIFI_SCAN_DONE:
      s_scan_dones = s_scan_dones + 1u;
      r.kind = kEvScanDone;
      r.tag = s_scan_tag;
      r.reason = (uint16_t)info.wifi_scan_done.status;
      break;
    default:
      return;
  }
  if (s_evq == nullptr || xQueueSend(s_evq, &r, 0) != pdTRUE) {
    s_evq_dropped = s_evq_dropped + 1u;
    if (r.flags & kFlFwRetry) s_fw_retry_lost = 1;
  }
}

// The framework restarts the station ONCE per boot, at the first disconnect whose reason is not a
// leave, whatever setAutoReconnect says (STA.cpp:117, :158-171: static first_connect). Its handler
// runs before ours, so the restart has been done when the record arrives. The handler marks that
// record (kFlFwRetry), so a dropped record cannot shift the count (F9).
bool fwRetried(const EvRec& r) { return r.kind == kEvDisc && (r.flags & kFlFwRetry) != 0; }

// ---------------------------------------------------------------------------
// The event barrier (F6, F7, F8). A marker goes the way every WiFi event goes: into the default
// event loop (where the framework's WiFi and IP handlers run, STA.cpp:278-281,
// NetworkInterface.cpp:74-80) and from there into the Arduino event queue (Network.postEvent). Both
// are first-in-first-out, one task each. When our handler has seen the marker, every event the IDF
// had posted before it has been through every Arduino handler: the framework's, including its one
// retry (disconnect + connect, STA.cpp:168-171), and ours, which tagged it with the identity of the
// time. Bounded by app::kLeaveWaitMs; false when the marker did not come back in time.
// ---------------------------------------------------------------------------
ESP_EVENT_DEFINE_BASE(SG_WIFI_BARRIER);

void onBarrierPosted(void* /*arg*/, esp_event_base_t /*base*/, int32_t /*id*/, void* data) {   // event loop task
  arduino_event_t ev;
  memset(&ev, 0, sizeof ev);
  ev.event_id = ARDUINO_EVENT_NONE;
  ev.event_info.wifi_sta_disconnected.reason = *static_cast<const uint8_t*>(data);
  (void)Network.postEvent(&ev);
}

bool eventBarrier() {
  if (!s_barrier_ready) return false;
  s_barrier_seq = (uint8_t)(s_barrier_seq + 1u);
  if (s_barrier_seq == 0) s_barrier_seq = 1;
  const uint8_t seq = s_barrier_seq;
  if (esp_event_post(SG_WIFI_BARRIER, 0, &seq, sizeof seq, pdMS_TO_TICKS(app::kLeaveWaitMs)) != ESP_OK) return false;
  const uint32_t t0 = millis();
  while (s_barrier_ack != seq) {
    if ((uint32_t)(millis() - t0) >= app::kLeaveWaitMs) {
      log_d("[wifi_link] barrier timeout seq=%u", (unsigned)seq);
      return false;
    }
    vTaskDelay(1);
  }
  return true;
}

// ---------------------------------------------------------------------------
// The late end of a left attempt (F3, F6, F7). Armed by a join whose leave ended without its own
// reason-8 event, for the identity that join set. A record is consumed when it carries that
// identity, arrives before `until`, and the join has no address yet (an address disarms), and it is
// either a leave (8) or a failure that names another network than the join's. Anything else is
// forwarded. The window ends by time: it never outlives kLateLeaveMs.
// ---------------------------------------------------------------------------
void lateArm(uint8_t tag, uint16_t ssid_h) {
  s_late.armed = 1;
  s_late.tag = tag;
  s_late.ssid_h = ssid_h;
  s_late.until = millis() + kLateLeaveMs;
}

bool lateRecord(const EvRec& r) {
  if (!s_late.armed || r.kind != kEvDisc) return false;
  if ((int32_t)(r.t - s_late.until) >= 0) { s_late.armed = 0; return false; }   // window over
  if (r.tag != s_late.tag) return false;
  const bool leave = r.reason == kReasonLeave;
  const bool other_net = r.ssid_h != 0 && s_late.ssid_h != 0 && r.ssid_h != s_late.ssid_h;
  if (!leave && !other_net) return false;
  // A failure the framework answered with its retry restarts the station (with this join's
  // configuration, set before); the disconnect of that restart may still come: keep the window.
  if (fwRetried(r)) s_late.until = r.t + kLateLeaveMs;
  else s_late.armed = 0;
  return true;
}

// ---------------------------------------------------------------------------
// Leaving before joining (plan 20 §21.3 rule 4a, R3-2): WiFi.disconnect, then wait until the
// handler has queued the leave (reason 8), at most app::kLeaveWaitMs. The leave is consumed, not
// forwarded. A failure of the old attempt taken meanwhile is not the leave (F6): it is kept, in
// order and with its old identity, for the main loop, and the station is idle after it. A record
// that was the framework's retry means the station runs again: it is left again. Every other
// record is kept too. The IDF raises the leave only when the station was connected
// (wifi-driver/overview.rst:289-293), so a leave from "connecting" may end by time.
// true: the leave event was seen, or there was nothing to leave. Bounded (risk K18).
// ---------------------------------------------------------------------------
bool staLeave() {
  if (!s_sta_active) return true;
  const uint32_t t0 = millis();
  bool seen = false;
  bool ended = false;              // the old attempt ended by itself
  while (s_sta_active) {          // again after the framework's retry, even when the time is up
    s_sta_active = false;
    WiFi.disconnect();
    while (!seen && !ended && !s_sta_active && (uint32_t)(millis() - t0) < app::kLeaveWaitMs) {
      EvRec r;
      if (s_evq == nullptr || xQueueReceive(s_evq, &r, pdMS_TO_TICKS(10)) != pdTRUE) continue;
      if (r.kind != kEvDisc) { deferPush(r); continue; }
      // The retry's record: consumed (old identity, the machine has moved on); the station is
      // running again and is left again.
      if (fwRetried(r)) { s_sta_active = true; continue; }
      if (r.reason == kReasonLeave) { seen = true; continue; }
      deferPush(r);
      ended = true;
    }
  }
  if (!s_leave_measured) {        // A-R4-3: the wait, measured once, at debug level
    s_leave_measured = true;
    log_d("[wifi_link] leave wait %lu ms seen=%d", (unsigned long)(millis() - t0), seen ? 1 : 0);
  }
  return seen;
}

// ---------------------------------------------------------------------------
// The one WiFi.begin of the file (plan 20 §21.3 rule 1): kActJoinSaved and kActJoinPending.
// (a) leave, (a2) barrier: everything the old attempt raised so far carries the old identity, and the
// framework's retry, if it was raised, is over before our configuration is set (F8), (b) the tag
// becomes the machine's join identity, (c) begin. A begin that fails to start raises no event; the
// machine's deadline ends that join.
// ---------------------------------------------------------------------------
void staJoin(const char* ssid, const char* key, app::JoinKind origin) {
  const bool left = staLeave();
  (void)eventBarrier();
  s_join_tag = app::netFsmJoinId(&s_fsm);
  s_join_ssid_h = ssidHash((const uint8_t*)ssid, strnlen(ssid, 32));
  if (left) s_late.armed = 0;
  else lateArm(s_join_tag, s_join_ssid_h);
  Serial.printf("[wifi_link] join: t=%lu id=%u origin=%s\n", (unsigned long)millis(),
                (unsigned)s_join_tag, originName(origin));
  s_sta_active = true;
  (void)WiFi.begin(ssid, key);
}

void joinSaved(app::JoinKind origin) {
  char ssid[app::kSsidBufLen];
  char key[app::kPassBufLen];
  const bool have = WifiCreds::load(ssid, sizeof ssid, key, sizeof key);
  if (have) staJoin(ssid, key, origin);
  app::secureZero(key, sizeof key);
  app::secureZero(ssid, sizeof ssid);
}

// The station leaves and holds no identity (kActAbortJoin, kActEraseCreds, a station the machine
// holds no join for). Its late end, if any, carries identity 0, which the machine drops.
void staIdle() {
  (void)staLeave();
  s_join_tag = 0;
  s_late.armed = 0;
}

// ---------------------------------------------------------------------------
// F8: the address came for the configuration this join set. The framework's retry runs
// get_config / set_config / connect on the event task (STA.cpp:344-355); were it to interleave
// with our begin, the station would join the old network under the new identity. The barrier in
// staJoin waits for a retry already raised; this check covers any other order: the station
// configuration that holds now must be the one of the open join (the pending pair for an LCD or
// provision join, else the stored pair). Every copy is wiped.
// ---------------------------------------------------------------------------
bool joinConfigIsOurs() {
  wifi_config_t c;
  if (esp_wifi_get_config(WIFI_IF_STA, &c) != ESP_OK) return false;
  char ssid[app::kSsidBufLen];
  char key[app::kPassBufLen];
  const bool pending = s_fsm.join == app::JoinKind::Lcd || s_fsm.join == app::JoinKind::Provision;
  bool have = true;
  if (pending) {
    copyText(ssid, sizeof ssid, s_pend_ssid);
    copyText(key, sizeof key, s_pend_pass);
  } else {
    have = WifiCreds::load(ssid, sizeof ssid, key, sizeof key);
  }
  const bool same = have && strncmp((const char*)c.sta.ssid, ssid, sizeof c.sta.ssid) == 0 &&
                    strncmp((const char*)c.sta.password, key, sizeof c.sta.password) == 0;
  app::secureZero(&c, sizeof c);
  app::secureZero(key, sizeof key);
  app::secureZero(ssid, sizeof ssid);
  return same;
}

// ---------------------------------------------------------------------------
// Scans: always asynchronous (plan 20 §21.3 rule 7). Never started while the framework reports one
// running or the IDF still owes the SCAN_DONE of an earlier one (F5); a scan that cannot start ends
// at once as ScanDone{ok=0}, through the deferred records.
// ---------------------------------------------------------------------------
void printRetry(const char* scan, bool found) {
  Serial.printf("[wifi_link] retry: t=%lu scan=%s ms=%lu found=%d\n", (unsigned long)millis(), scan,
                (unsigned long)(millis() - s_scan_t0), found ? 1 : 0);
}

// Every scan the IDF accepted raises exactly one SCAN_DONE: when it ends, when it is stopped, or
// when a newer scan overrides it (overview.rst:250-255). true: one is still to come. A count the IDF
// never settles is resynchronised after kScanOwedMaxMs, so a lost event cannot block scans for good.
bool scanOwed() {
  if ((int32_t)(s_scan_starts - s_scan_dones) <= 0) return false;
  if ((uint32_t)(millis() - s_scan_owed_t) < kScanOwedMaxMs) return true;
  s_scan_starts = s_scan_dones;
  log_d("[wifi_link] scan count resynchronised");
  return false;
}

void scanStart(bool saved) {
  s_scan_tag = app::netFsmScanId(&s_fsm);
  s_scan_saved = saved;
  s_scan_t0 = millis();
  const char* why = "fail";
  bool started = false;
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING || scanOwed()) {
    why = "skipped";
  } else {
    const int16_t n = WiFi.scanNetworks(true, false, false, saved ? kScanSavedDwellMs : kScanAllDwellMs, 0,
                                        saved ? s_sta_ssid : nullptr);
    started = (n == WIFI_SCAN_RUNNING);
    if (started) {
      ++s_scan_starts;
      s_scan_owed_t = millis();
    }
  }
  s_scan_running = started;
  if (started) return;
  if (saved) printRetry(why, false);
  deferPush(EvRec{kEvScanDone, s_scan_tag, 0, 0, 1, 0, (uint32_t)millis()});
}

// kActScanAbort (F5): the radio scan is stopped, not only forgotten. Its SCAN_DONE, raised by the
// stop, is awaited (bounded) so that it can never complete a later scan; the framework stores and
// frees its results meanwhile (WiFiScan.cpp:115-140, SCANNING still set), then they are deleted
// and the IDF list is cleared. The record of that SCAN_DONE carries identity 0 and is dropped.
void scanAbort() {
  if (s_scan_running && s_scan_saved) printRetry("fail", false);
  s_scan_running = false;
  s_scan_tag = 0;
  if (scanOwed()) {
    (void)esp_wifi_scan_stop();
    s_scan_owed_t = millis();
    const uint32_t t0 = millis();
    while (scanOwed() && (uint32_t)(millis() - t0) < app::kLeaveWaitMs) vTaskDelay(1);
  }
  WiFi.scanDelete();
  if (!scanOwed()) (void)esp_wifi_clear_ap_list();
}

const wifi_ap_record_t* scanRecord(int i) {
  return static_cast<const wifi_ap_record_t*>(WiFiScanClass::getScanInfoByIndex(i));
}

bool savedSeen(int16_t n) {
  for (int16_t i = 0; i < n; ++i) {
    const wifi_ap_record_t* ap = scanRecord(i);
    if (ap && strncmp((const char*)ap->ssid, s_sta_ssid, sizeof ap->ssid) == 0) return true;
  }
  return false;
}

// kActPublishScan: the strongest 8 distinct names, hidden networks omitted, truncated = 1 when
// more existed (plan 20 §6.10 item 5); seq = the request's (plan 20 §20.3.1).
void publishScan() {
  app::NetScan out;
  memset(&out, 0, sizeof out);
  out.seq = s_fsm.req_seq;
  const int16_t n = WiFi.scanComplete();
  for (;;) {
    int best = -1;
    for (int16_t i = 0; i < n; ++i) {
      const wifi_ap_record_t* ap = scanRecord(i);
      if (!ap || ap->ssid[0] == 0) continue;
      bool taken = false;
      for (uint8_t k = 0; k < out.count && !taken; ++k) {
        taken = strncmp(out.nets[k].ssid, (const char*)ap->ssid, sizeof out.nets[k].ssid) == 0;
      }
      if (taken) continue;
      if (best < 0 || ap->rssi > scanRecord(best)->rssi) best = i;
    }
    if (best < 0) break;
    if (out.count == app::kNetScanMax) { out.truncated = 1; break; }
    const wifi_ap_record_t* ap = scanRecord(best);
    app::NetScanEntry& e = out.nets[out.count++];
    copyText(e.ssid, sizeof e.ssid, (const char*)ap->ssid);
    e.rssi = ap->rssi;
    e.secured = ap->authmode != WIFI_AUTH_OPEN ? 1 : 0;
  }
  app_bus::reportNetScan(out);
}

// kActEmitScanRes: the protocol-1 answer, one row per network, names escaped (F7). It goes to the
// connection that sent the scan only (its reply, G-R2 parity F7); nothing when that connection has gone.
// The frame is bounded to what that connection takes in one message (G-R2 parity F1): on WebSocket the rows
// that would pass link_sessions::kWsMsgMax are left out (the frame stays a valid scanRes, in the driver's
// order); on TCP every row is sent, as before.
void emitScanRes() {
  static const char kHead[] = "{\"t\":\"scanRes\",\"nets\":[";
  static const char kTail[] = "]}\n";
  const uint32_t to = s_frame_scan_to;
  const size_t room = link_sessions::replyRoom(to);
  s_frame_answered = true;
  if (room == 0) return;   // the requester has gone: nobody asked any more
  const int16_t n = WiFi.scanComplete();
  link_sessions::emitReply(to, kHead, sizeof kHead - 1);
  size_t used = (sizeof kHead - 1) + 2;   // the head and "]}" ("\n" not counted)
  bool first = true;
  for (int16_t i = 0; i < n; ++i) {
    const wifi_ap_record_t* ap = scanRecord(i);
    if (!ap) continue;
    char name[app::kSsidBufLen * 6];
    app::jsonEscape((const char*)ap->ssid, name, sizeof name);
    char row[260];
    const int len = snprintf(row, sizeof row, "%s{\"ssid\":\"%s\",\"rssi\":%d,\"sec\":%d,\"ch\":%d}",
                             first ? "" : ",", name, (int)ap->rssi, (int)ap->authmode, (int)ap->primary);
    if (len <= 0 || size_t(len) >= sizeof row) continue;
    if (room - used < size_t(len)) break;   // the rest would not fit one message (WebSocket only)
    used += size_t(len);
    link_sessions::emitReply(to, row, size_t(len));
    first = false;
  }
  link_sessions::emitReply(to, kTail, sizeof kTail - 1);
}

// ---------------------------------------------------------------------------
// The SoftAP password (plan 20 §6.10 item 1; rows W.3, M-6, m-1). makeApPass is the only source:
// esp_fill_random gives true random numbers only while the radio runs (esp_random.h:15-22), so it
// follows a WiFi.mode() call whose result is tested; at run time m is the present mode and
// mode() returns true at once (WiFiGeneric.cpp:603-605). The entropy is wiped.
// ---------------------------------------------------------------------------
bool makeApPass(wifi_mode_t m, char* out) {
  if (m == WIFI_MODE_NULL || !WiFi.mode(m)) return false;
  uint8_t rnd[app::kApPassEntropyBytes];
  esp_fill_random(rnd, sizeof rnd);
  app::apPassFromEntropy(rnd, out);
  app::secureZero(rnd, sizeof rnd);
  return true;
}

// kActApOn, and a password change while the SoftAP is up (its clients are dropped then).
// D-W5: never with a password that is not 8..63 printable ASCII (an invalid stored one is not
// replaced on its own; NEW PASSWORD or SET PASSWORD make a valid one, and then the SoftAP starts).
void apOn() {
  const bool usable = app::apPassValid(s_appw);
  if (!usable) {
    s_ap_up = false;
    Serial.print("[wifi_link] SoftAP not started: stored password invalid\n");
    return;
  }
  const bool ok = WiFi.softAP(s_ap_ssid, s_appw);
  s_ap_up = ok;
  char ip[app::kIpBufLen] = "-";
  if (ok) ipText(WiFi.softAPIP(), ip, sizeof ip);
  if (ok) Serial.printf("[wifi_link] SoftAP up : ssid=\"%s\" pass=<set> ip=%s tcp=%d\n", s_ap_ssid, ip, (int)kTcpPort);
  if (!ok) Serial.print("[wifi_link] SoftAP failed\n");
  if (ok) startMdns();
}

// kActApOff: only ever in Sta, so the station interface stays (a mode without STA is refused).
void apOff() {
  if ((WiFi.getMode() & WIFI_MODE_STA) != 0 && WiFi.softAPdisconnect(true)) s_ap_up = false;
}

// A new or typed SoftAP password: stored, then the SoftAP restarts with it when it is up.
void applyApPass(const char* fresh) {
  copyText(s_appw, sizeof s_appw, fresh);
  const bool saved = WifiCreds::saveApPass(s_appw);
  s_appw_saved = saved ? 1 : 0;
  if (!saved) Serial.print("[wifi_link] appw: nvs write failed\n");
  if (s_fsm.ap_on) apOn();
}

void newApPass() {
  char fresh[app::kPassBufLen] = {0};
  const bool made = makeApPass(WiFi.getMode(), fresh);
  if (made) Serial.print("[wifi_link] appw: generated\n");
  if (made) applyApPass(fresh);
  app::secureZero(fresh, sizeof fresh);
}

void setApPass() {
  if (app::apPassValid(s_pend_pass)) applyApPass(s_pend_pass);
}

// kActCommitCreds: the join of a request or a provision has an address; its credentials are
// stored now and only now (try-then-commit, D-W22).
void commitCreds() {
  const bool saved = WifiCreds::save(s_pend_ssid, s_pend_pass);
  if (saved) memcpy(s_sta_ssid, s_pend_ssid, sizeof s_sta_ssid);
  const unsigned id = app::netFsmJoinId(&s_fsm);
  if (saved) Serial.printf("[wifi_link] creds: t=%lu committed id=%u\n", (unsigned long)millis(), id);
  if (!saved) Serial.printf("[wifi_link] creds: t=%lu nvs write failed id=%u\n", (unsigned long)millis(), id);
}

// kActEraseCreds: the station keys go, and the station leaves its network.
void eraseCreds() {
  WifiCreds::clear();
  app::secureZero(s_sta_ssid, sizeof s_sta_ssid);
  staIdle();
}

// ---------------------------------------------------------------------------
// Reports (plan 20 §6.10 item 5, §21.4): the bus, the serial link: line, the protocol-1 link
// frame and the LCD hook. Every copy of the password made here is wiped.
// ---------------------------------------------------------------------------
void buildReport(app::LinkReport* r) {
  *r = app::LinkReport{};
  app::netFsmFill(&s_fsm, millis(), r);
  r->ap_clients = s_stations;
  r->sta_saved = s_fsm.has_creds;
  r->ap_pass_saved = s_appw_saved;
  if (!s_ap_up) r->ap_on = 0;   // D-W5: the machine asked for the SoftAP, but it is not running
  if (r->mode == app::LinkMode::Sta) {
    r->rssi = (int8_t)WiFi.RSSI();
    ipText(WiFi.localIP(), r->sta_ip, sizeof r->sta_ip);
  }
  if (r->ap_on) ipText(WiFi.softAPIP(), r->ap_ip, sizeof r->ap_ip);
  if (s_mdns_up) copyText(r->host, sizeof r->host, kMdnsFqdn);
  const bool pending = s_fsm.join == app::JoinKind::Lcd || s_fsm.join == app::JoinKind::Provision;
  copyText(r->sta_ssid, sizeof r->sta_ssid, pending ? s_pend_ssid : s_sta_ssid);
  copyText(r->ap_ssid, sizeof r->ap_ssid, s_ap_ssid);
  copyText(r->ap_pass, sizeof r->ap_pass, s_appw);
}

// The protocol-1 link frame (plan 20 §20.3.1, F7): names and appw through jsonEscape, 384 bytes.
// all: to every connected client (a change, plan 20 §6.5); otherwise as a reply (link_sessions::emit).
void emitLinkFrame(const app::LinkReport& r, bool all) {
  char name[app::kSsidBufLen * 6];
  char esc[app::kPassBufLen * 2];
  char out[384];
  const bool ap = r.mode == app::LinkMode::Ap || r.mode == app::LinkMode::Fallback;
  app::jsonEscape(ap ? r.ap_ssid : r.sta_ssid, name, sizeof name);
  if (ap) {
    app::jsonEscape(r.ap_pass, esc, sizeof esc);
    snprintf(out, sizeof out,
             "{\"t\":\"link\",\"mode\":\"AP\",\"ssid\":\"%s\",\"ip\":\"%s\","
             "\"rssi\":0,\"mdns\":\"%s\",\"appw\":\"%s\"}\n",
             name, r.ap_ip, kMdnsHost, esc);
  } else {
    snprintf(out, sizeof out,
             "{\"t\":\"link\",\"mode\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\","
             "\"rssi\":%d,\"mdns\":\"%s\"}\n",
             modeText(r.mode), name, r.sta_ip, (int)r.rssi, kMdnsHost);
  }
  if (all) link_sessions::emitAll(out, strlen(out));
  else socketEmit(out);
  app::secureZero(name, sizeof name);   // the station network name is a secret too (D-W19)
  app::secureZero(esc, sizeof esc);
  app::secureZero(out, sizeof out);
}

void printLink(const app::LinkReport& r) {
  const char* ip = (r.mode == app::LinkMode::Sta && r.sta_ip[0]) ? r.sta_ip : (r.ap_on ? r.ap_ip : "-");
  Serial.printf("[wifi_link] link: t=%lu mode=%s ap=%s reason=%s ip=%s sta=%s\n", (unsigned long)millis(),
                modeName(r.mode), r.ap_on ? "on" : "off", reasonName(r.fallback), ip,
                s_fsm.has_creds ? "<set>" : "none");
}

// full: the machine asked (kActReport): bus, serial line, link frame, LCD hook. Otherwise only the
// bus (a refreshed retry_s or client count; the printed fields have not changed).
void report(bool full) {
  app::LinkReport r;
  buildReport(&r);
  app_bus::reportLink(r);
  s_reported_retry = r.retry_s;
  if (full) {
    printLink(r);
    emitLinkFrame(r, true);
    const bool ap = r.mode == app::LinkMode::Ap || r.mode == app::LinkMode::Fallback;
    if (s_hooks.onLink) s_hooks.onLink(ap ? r.ap_ip : r.sta_ip, ap ? r.ap_ssid : r.sta_ssid, modeText(r.mode));
  }
  app::secureZero(&r, sizeof r);
}

void emitLinkNow() {
  app::LinkReport r;
  buildReport(&r);
  emitLinkFrame(r, false);
  app::secureZero(&r, sizeof r);
}

// [wifi_link] mem: (plan 20 §21.4, R3-8): caps MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT; stack marks
// in bytes (ESP-IDF StackType_t is one byte).
void memLine(const char* ev) {
  const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  const uint32_t mgr = s_hooks.mgrStackFree ? s_hooks.mgrStackFree() : 0;
  s_last_mem = millis();
  Serial.printf("[wifi_link] mem: t=%lu mode=%s ev=%s free_int=%u low_int=%u big_int=%u stack_free=%u "
                "mgr_stack_free=%lu psram_free=%u\n",
                (unsigned long)s_last_mem, modeName(s_fsm.mode), ev, (unsigned)heap_caps_get_free_size(caps),
                (unsigned)heap_caps_get_minimum_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps),
                (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned long)mgr,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

// ---------------------------------------------------------------------------
// The one clearing of the busy flag (plan 20 §21.3 rule 6, R3-3): the handling of kActReleaseBusy.
// The request's pending credentials end here (rule 5); a protocol-1 scan without an answer gets
// its failure.
// ---------------------------------------------------------------------------
void releaseBusy() {
  app::secureZero(s_pend_ssid, sizeof s_pend_ssid);
  app::secureZero(s_pend_pass, sizeof s_pend_pass);
  if (s_frame_scan && !s_frame_answered) link_sessions::emitReply(s_frame_scan_to, kAckScanFailed, strlen(kAckScanFailed));
  s_frame_scan = false;
  s_frame_scan_to = 0;
  s_net_busy.store(false);
}

// The action bits of one step, in ascending order of their value (plan 20 §21.2).
void perform(uint32_t a, app::LinkMode before) {
  if (a & app::kActAbortJoin) staIdle();
  if (a & app::kActScanAbort) scanAbort();
  if (a & app::kActEraseCreds) eraseCreds();
  if (a & app::kActCommitCreds) commitCreds();
  if (a & app::kActNewApPass) newApPass();
  if (a & app::kActSetApPass) setApPass();
  if (a & app::kActApOn) apOn();
  if (a & app::kActJoinSaved) joinSaved(s_fsm.join);
  if (a & app::kActJoinPending) staJoin(s_pend_ssid, s_pend_pass, s_fsm.join);
  if (a & app::kActScanSaved) scanStart(true);
  if (a & app::kActScanAll) scanStart(false);
  if (a & app::kActPublishScan) publishScan();
  if (a & app::kActEmitScanRes) emitScanRes();
  if (a & app::kActApOff) apOff();
  if (s_fsm.mode == app::LinkMode::Sta && before != app::LinkMode::Sta) startMdns();   // station address
  if (a & app::kActReport) report(true);
  if (a & app::kActReleaseBusy) releaseBusy();
  if (a & app::kActReboot) {
    vTaskDelay(pdMS_TO_TICKS(150));   // the ack of forgetWifi flushes first (today's behaviour)
    ESP.restart();
  }
}

// One machine step and its actions. holds_busy: the event took the busy flag; when the machine
// refuses it (no action), the flag is given back through the kActReleaseBusy handling. Afterwards
// a station the machine holds no identity for is made idle (the framework's one retry).
uint32_t step(const app::NetEvent& e, bool holds_busy) {
  const app::LinkMode before = s_fsm.mode;
  uint32_t a = app::netFsmStep(&s_fsm, e);
  if (a == 0 && holds_busy) a = app::kActReleaseBusy;
  perform(a, before);
  if (s_sta_active && app::netFsmJoinId(&s_fsm) == 0) staIdle();
  if (s_fsm.mode != before) memLine("mode");
  return a;
}

app::NetEvent event(app::NetEv ev) {
  app::NetEvent e{};
  e.ev = ev;
  e.now_ms = millis();
  return e;
}

// ---- WiFi events, in order ----------------------------------------------------------------------
void onScanDone(const EvRec& r) {
  const bool current = s_scan_running && r.tag != 0 && r.tag == s_scan_tag;
  bool ok = false, found = false;
  if (current) {
    s_scan_running = false;
    const int16_t n = WiFi.scanComplete();
    ok = r.reason == 0 && n >= 0;
    if (ok && s_scan_saved) found = savedSeen(n);
    if (s_scan_saved) printRetry(ok ? "ok" : "fail", found);
  }
  app::NetEvent e = event(app::NetEv::ScanDone);
  e.scan_id = r.tag;
  e.ok = ok ? 1 : 0;
  e.found = found ? 1 : 0;
  const uint32_t starts = s_scan_starts;
  step(e, false);
  // The results were used inside the step, if at all. They are deleted only when the step started
  // no scan (F1): scanNetworks deletes the old results itself (WiFiScan.cpp:77), and a delete now
  // would clear the SCANNING bit of the new scan, whose results the framework would then drop
  // (WiFiScan.cpp:115-118).
  if (current && s_scan_starts == starts) WiFi.scanDelete();
}

void handleEvent(const EvRec& r) {
  switch (r.kind) {
    case kEvGotIp: {
      if (s_late.armed && r.tag == s_late.tag) s_late.armed = 0;   // associated: a later leave is real
      app::NetEvent e = event(app::NetEv::GotIp);
      e.join_id = r.tag;
      const bool open = r.tag != 0 && r.tag == s_join_tag && r.tag == app::netFsmJoinId(&s_fsm);
      if (open && !joinConfigIsOurs()) {
        // F8: an address under this identity for a configuration it did not set. Never credited:
        // the station leaves, and the join ends as a failure.
        log_d("[wifi_link] join id=%u: address for another configuration", (unsigned)r.tag);
        (void)staLeave();
        e = event(app::NetEv::StaLost);
        e.join_id = r.tag;
        e.fail = app::StaFail::Other;
      }
      step(e, false);
      break;
    }
    case kEvDisc: {
      if (lateRecord(r)) {          // the late end of a left attempt: consumed (F3, F6, F7)
        if (fwRetried(r)) s_sta_active = true;
        break;
      }
      if (fwRetried(r)) s_sta_active = true;
      else if (r.tag == s_join_tag) s_sta_active = false;
      app::NetEvent e = event(app::NetEv::StaLost);
      e.join_id = r.tag;
      e.fail = app::staFailFromReason(r.reason);   // an unexpected leave (8) is Other
      step(e, false);
      break;
    }
    case kEvScanDone: onScanDone(r); break;
    default: break;
  }
}

void drainEvents() {
  // F9: the framework's retry happened but its record was dropped: the station runs again although
  // no record says so. Known from the handler's mirror; the step's idle rule then applies.
  if (s_fw_retry_lost && !s_fw_retry_lost_seen) {
    s_fw_retry_lost_seen = true;
    s_sta_active = true;
  }
  EvRec r;
  while (nextEvent(&r)) handleEvent(r);
}

// ---- The owner's requests ---------------------------------------------------------------------
class WifiNetControl final : public ports::INetControl {
 public:
  bool request(const app::NetRequest& r) override;
};

// Manager task. Never blocks: forget into its own slot (no busy flag, it preempts); any other
// request takes the busy flag with one exchange, then one short critical section copies it.
bool WifiNetControl::request(const app::NetRequest& r) {
  if (r.kind == app::NetRequest::Kind::Forget) {
    portENTER_CRITICAL(&s_mb_mux);
    s_mb_forget = 1;
    s_mb_forget_seq = r.seq;
    portEXIT_CRITICAL(&s_mb_mux);
    return true;
  }
  if (!netBusyTryAcquire()) return false;
  portENTER_CRITICAL(&s_mb_mux);
  s_mb = r;
  s_mb_full = 1;
  portEXIT_CRITICAL(&s_mb_mux);
  return true;
}

WifiNetControl s_net_control;

// Wifi task: the waiting request first (its seq is older), then a forget.
void takeRequests() {
  app::NetRequest req;
  bool have = false;
  uint8_t forget = 0, forget_seq = 0;
  portENTER_CRITICAL(&s_mb_mux);
  if (s_mb_full) { req = s_mb; s_mb_full = 0; have = true; }
  forget = s_mb_forget;
  forget_seq = s_mb_forget_seq;
  s_mb_forget = 0;
  portEXIT_CRITICAL(&s_mb_mux);
  if (have) {
    app::secureZero(&s_mb, sizeof s_mb);   // the busy flag is held: no writer until its release
    copyText(s_pend_ssid, sizeof s_pend_ssid, req.ssid);
    copyText(s_pend_pass, sizeof s_pend_pass, req.pass);
    app::NetEvent e = event(app::NetEv::Request);
    e.kind = req.kind;
    e.seq = req.seq;
    app::secureZero(&req, sizeof req);
    step(e, true);
  }
  if (forget) {
    app::NetEvent e = event(app::NetEv::Request);
    e.kind = app::NetRequest::Kind::Forget;
    e.seq = forget_seq;
    step(e, false);
  }
}

// ---------------------------------------------------------------------------
// Link/query frame handlers (NOT queued — handled inside wifi_link).
// ---------------------------------------------------------------------------
void handleScan() {
  if (!netBusyTryAcquire()) { socketEmit(kAckBusy); return; }
  s_frame_scan = true;
  s_frame_answered = false;
  s_frame_scan_to = link_sessions::replyToken();   // the reply goes to this connection only (G-R2 F7)
  step(event(app::NetEv::ScanFrame), true);
}

// Try-then-commit (D-W22): the ack means "accepted" and is sent at once, as today; the
// credentials are stored only when the join has an address.
void handleProvision(const char* line) {
  char ssid[app::kSsidBufLen] = {0};
  char key[app::kPassBufLen] = {0};
  const bool named = jsonGetStr(line, "ssid", ssid, sizeof ssid) && app::netSsidValid(ssid);
  jsonGetStr(line, "pass", key, sizeof key);   // may be empty (open network)
  if (!named) {
    socketEmit(kAckBadSsid);
  } else if (!netBusyTryAcquire()) {
    socketEmit(kAckBusy);
  } else {
    memcpy(s_pend_ssid, ssid, sizeof s_pend_ssid);
    memcpy(s_pend_pass, key, sizeof s_pend_pass);
    socketEmit(kAckOk);
    step(event(app::NetEv::Provision), true);
  }
  app::secureZero(key, sizeof key);
  app::secureZero(ssid, sizeof ssid);
}

// Never answers busy; forget preempts (plan 20 §21.2 rule 11). The machine reboots the board.
void handleForget() {
  socketEmit(kAckOk);
  step(event(app::NetEv::ForgetFrame), false);
}

void handleHello() {
  // hello -> reply link + a fresh telemetry frame + full catalog.
  emitLinkNow();
  // telemetry is pushed by the periodic path; emit one now for immediacy.
  wifiLinkEmitTelemetryNow();
  cmd_emit_catalog(socketEmit);
}

// Returns true if `line` was a link/query frame handled here.
bool handleLinkFrame(const char* line) {
  if (jsonTypeIs(line, "hello"))      { handleHello();          return true; }
  if (jsonTypeIs(line, "list"))       { cmd_emit_catalog(socketEmit); return true; }
  if (jsonTypeIs(line, "scan"))       { handleScan();           return true; }
  if (jsonTypeIs(line, "provision"))  { handleProvision(line);  return true; }
  if (jsonTypeIs(line, "forgetWifi")) { handleForget();         return true; }
  return false;
}

// ---------------------------------------------------------------------------
// Telemetry frame builder. Reads each hook ONCE into a local; snprintf into
// the static s_tel buffer; client.write(). Zero heap.
// ---------------------------------------------------------------------------
void buildAndSendTelemetry() {
  if (!link_sessions::up()) return;

  const bool        run    = s_hooks.isRunning        ? s_hooks.isRunning()        : false;
  const uint32_t    rpm    = s_hooks.currentRpm       ? s_hooks.currentRpm()       : 0;
  const uint32_t    base   = s_hooks.baseRpm          ? s_hooks.baseRpm()          : 0;
  const char*       pat    = s_hooks.activePatternKey ? s_hooks.activePatternKey() : nullptr;
  const uint16_t    deg    = s_hooks.activeDegrees    ? s_hooks.activeDegrees()    : 0;
  const uint8_t     mask   = s_hooks.channelMask      ? s_hooks.channelMask()      : 0;
  const bool        inv    = s_hooks.inverted         ? s_hooks.inverted()         : false;
  const uint16_t    edge   = s_hooks.edgeCounter      ? s_hooks.edgeCounter()      : 0;
  const uint32_t    cycUs  = s_hooks.cycleDurationUs  ? s_hooks.cycleDurationUs()  : 0;
  const uint32_t    drop   = s_hooks.dropCount        ? s_hooks.dropCount()        : 0;
  const uint32_t    stall  = s_hooks.stallCount       ? s_hooks.stallCount()       : 0;
  if (!pat) pat = "";

  // stall field (cycle 14, D13): a counter, so a stall between two frames is
  // never missed. Buffer stays 256 B.
  snprintf(s_tel, sizeof(s_tel),
           "{\"t\":\"tel\",\"rpm\":%lu,\"baseRpm\":%lu,\"run\":%s,\"pat\":\"%s\","
           "\"deg\":%u,\"mask\":%u,\"inv\":%s,\"edge\":%u,\"cycUs\":%lu,\"drop\":%lu,"
           "\"stall\":%lu}\n",
           (unsigned long)rpm, (unsigned long)base, run ? "true" : "false", pat,
           (unsigned)deg, (unsigned)mask, inv ? "true" : "false",
           (unsigned)edge, (unsigned long)cycUs, (unsigned long)drop,
           (unsigned long)stall);
  link_sessions::emit(s_tel, strlen(s_tel));
}

// ---------------------------------------------------------------------------
// The link connections (cycle 20 FW2): link_sessions serves TCP 3333 and WebSocket 3334 and hands every
// protocol-1 frame back here; protocol-2 verbs are answered by its linkp::Session.
// ---------------------------------------------------------------------------
void legacyFrame(const char* line) {
  // Link/query frames handled here; everything else -> control dispatch.
  if (!handleLinkFrame(line)) cmd_dispatch(line, socketEmit);
}

void greetClient() { emitLinkNow(); }   // the greeting of every accepted connection: the current link state

void helloV2() {   // after caps: one link and one tel frame (plan 20 §6.5)
  emitLinkNow();
  buildAndSendTelemetry();
}

bool profilePlay() { return s_hooks.profilePlay != nullptr && s_hooks.profilePlay(); }

// ---------------------------------------------------------------------------
// Housekeeping of the loop: SoftAP stations and link clients through it (ApClients, R3-14), the
// mem: line every 10 s while it is wanted (plan 20 §21.4), dropped event records, and the
// countdown of the next search in the bus.
// ---------------------------------------------------------------------------
void pollClients(uint32_t now) {
  if ((uint32_t)(now - s_last_poll) < kClientPollMs) return;
  s_last_poll = now;
  const bool tcp = link_sessions::up();
  const uint8_t st = s_fsm.ap_on ? WiFi.softAPgetStationNum() : 0;
  const uint8_t link = (tcp && s_fsm.ap_on) ? link_sessions::clientsVia(WiFi.softAPIP()) : 0;
  const uint32_t conns = link_sessions::connections();
  if (tcp != s_client_was || conns != s_client_conns) {   // a connect, a disconnect or a replacement
    s_client_was = tcp;
    s_client_conns = conns;
    memLine("client");
  }
  if (st == s_stations && link == s_link_clients) return;
  const bool stations_changed = st != s_stations;
  s_stations = st;
  s_link_clients = link;
  app::NetEvent e = event(app::NetEv::ApClients);
  e.stations = st;
  e.link = link;
  const uint32_t a = step(e, false);
  if (stations_changed) memLine("client");
  if ((a & app::kActReport) == 0) report(false);   // the client count on the page
}

void housekeeping(uint32_t now) {
  pollClients(now);
  const app::LinkMode m = s_fsm.mode;
  const bool wanted = s_client_was || m == app::LinkMode::Fallback || m == app::LinkMode::Connecting ||
                      m == app::LinkMode::Disconnected || now < kMemBootWindowMs;
  if (wanted && (uint32_t)(now - s_last_mem) >= kMemPeriodMs) memLine("tick");
  const uint32_t dropped = s_evq_dropped + s_defer_dropped;
  if (dropped != s_evq_printed) {
    s_evq_printed = dropped;
    Serial.printf("[wifi_link] evq: t=%lu dropped=%lu\n", (unsigned long)now, (unsigned long)dropped);
  }
  if (m == app::LinkMode::Fallback && (uint32_t)(now - s_last_refresh) >= kRetryRefreshMs) {
    s_last_refresh = now;
    app::LinkReport r;
    buildReport(&r);
    const bool changed = r.retry_s != s_reported_retry;
    app::secureZero(&r, sizeof r);
    if (changed) report(false);
  }
}

// ---------------------------------------------------------------------------
// The SoftAP SSID stays "SignalGen-XXXX" from the efuse MAC (plan 20 §6.10 item 1).
// ---------------------------------------------------------------------------
void apSsidFromMac() {
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(s_ap_ssid, sizeof s_ap_ssid, "SignalGen-%02X%02X", mac[4], mac[5]);
}

// Starts the radio in the mode of the boot (station when credentials are stored, else SoftAP)
// and loads or makes the SoftAP password. False: no radio, no password, no SoftAP (RadioFailed).
// D-W5 (secrets 4): a stored password that is present but invalid is not replaced on its own. The
// SoftAP stays off (apOn refuses it) until NEW PASSWORD or SET PASSWORD; the radio then starts as a
// station, because a radio started in AP mode would run the IDF's default AP configuration until
// softAP() replaces it. Only a missing key (first boot) is generated.
bool radioStart(bool has_creds) {
  const WifiCreds::ApPassLoad st = WifiCreds::loadApPass(s_appw, sizeof s_appw);
  const bool ap_first = !has_creds && st != WifiCreds::ApPassLoad::Invalid;
  if (!WiFi.mode(ap_first ? WIFI_AP : WIFI_STA)) {
    Serial.print("[wifi_link] wifi start failed\n");
    return false;
  }
  if (st == WifiCreds::ApPassLoad::Valid) {
    s_appw_saved = 1;
    Serial.print("[wifi_link] appw: loaded\n");
    return true;
  }
  if (st == WifiCreds::ApPassLoad::Invalid) {
    s_appw_saved = 0;
    Serial.print("[wifi_link] appw: invalid, SoftAP off\n");
    return true;
  }
  char fresh[app::kPassBufLen] = {0};
  const bool made = makeApPass(WiFi.getMode(), fresh);
  if (made) Serial.print("[wifi_link] appw: generated\n");
  if (made) applyApPass(fresh);
  app::secureZero(fresh, sizeof fresh);
  if (!made) Serial.print("[wifi_link] wifi start failed\n");
  return made;
}

// ---------------------------------------------------------------------------
// The task body.
// ---------------------------------------------------------------------------
[[noreturn]] void wifiLinkTask(void* /*arg*/) {
  // The one caller of app_bus::callFromLink, plan 20 §20.3.4; registered before any link connection.
  (void)app_bus_owner::beginLink(xTaskGetCurrentTaskHandle());
  // Event handler must be registered before any WiFi.begin/softAP.
  WiFi.onEvent(onWifiEvent);
  WiFi.persistent(false);         // we manage creds in our own NVS namespace
  WiFi.setAutoReconnect(false);   // NetFsm owns every attempt (plan 20 §21.3 rule 1, R3-1)
  app::netFsmInit(&s_fsm);
  apSsidFromMac();

  char key[app::kPassBufLen];
  const bool has_creds = WifiCreds::load(s_sta_ssid, sizeof s_sta_ssid, key, sizeof key);
  app::secureZero(key, sizeof key);

  if (!radioStart(has_creds)) {
    step(event(app::NetEv::RadioFailed), false);   // Unavailable, reported (plan 20 §21.2 rule 12)
    vTaskDelete(nullptr);
  }

  // The event barrier's handler, on the default event loop (it exists once the radio runs).
  s_barrier_ready = esp_event_handler_instance_register(SG_WIFI_BARRIER, ESP_EVENT_ANY_ID, onBarrierPosted, nullptr,
                                                        &s_barrier_inst) == ESP_OK;

  link_sessions::Hooks lh{};
  lh.legacy = legacyFrame;
  lh.greet = greetClient;
  lh.hello2 = helloV2;
  lh.profilePlay = profilePlay;
  (void)link_sessions::begin(lh);   // false: no PSRAM, protocol 1 on TCP 3333 only (D-L19)

  app::NetEvent boot = event(app::NetEv::Boot);
  boot.has_creds = has_creds ? 1 : 0;
  step(boot, false);

  uint32_t lastTel = millis();
  for (;;) {
    takeRequests();
    drainEvents();
    step(event(app::NetEv::Tick), false);
    link_sessions::poll(millis());

    const uint32_t now = millis();
    housekeeping(now);
    if (now - lastTel >= kTelPeriodMs) {
      lastTel = now;
      buildAndSendTelemetry();
    }

    vTaskDelay(pdMS_TO_TICKS(10));  // ~100 Hz service loop; telemetry gated above
  }
}

}  // namespace

// Defined out-of-namespace so handleHello()'s extern fwd-decl resolves.
void wifiLinkEmitTelemetryNow() {
  buildAndSendTelemetry();
}

ports::INetControl* wifiLinkNetControl() { return &s_net_control; }

// ---------------------------------------------------------------------------
// Public init: copy hooks, create the event queue, spawn the task on Core 0 prio 1.
// ---------------------------------------------------------------------------
bool wifiLinkInit(const WifiLinkTelemetry* hooks) {
  if (hooks) s_hooks = *hooks;
  if (s_evq == nullptr) s_evq = xQueueCreate(kEvqDepth, sizeof(EvRec));
  if (s_evq == nullptr) return false;
  const BaseType_t ok = xTaskCreatePinnedToCore(
      wifiLinkTask,
      "wifi_link",
      kTaskStackBytes,           // stack: WiFi/mDNS/snprintf headroom
      nullptr,
      tskIDLE_PRIORITY + 1,      // prio 1 (below LVGL), plan §2.1
      nullptr,
      0);                        // Core 0 (never Core 1)
  return ok == pdPASS;
}

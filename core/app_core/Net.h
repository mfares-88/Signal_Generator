// core/app_core/Net.h - network settings: the data the WiFi side reports, what readers get, the
// request the owner hands to the platform, and the pure helpers (cycle 20, plan 20 §6.2, D-W1..D-W14).
// Plain C++17, no platform name. NetExec.h holds the owner rules. No log call lives in Net.cpp or
// NetExec.cpp (D-W14, row W.1): results reach the user through LinkState only.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

constexpr size_t kSsidBufLen = 33, kPassBufLen = 64, kIpBufLen = 16, kHostBufLen = 24;
constexpr size_t kApPassLen = 14;            // "xxxx-xxxx-xxxx"
constexpr size_t kApPassEntropyBytes = 12;
constexpr size_t kNetScanMax = 8;
constexpr size_t kWifiQrMax = 160;           // bytes of the QR payload buffer, with terminator
constexpr uint32_t kNetPickupTimeoutMs = 10000;   // owner: accepted, but the WiFi task has not started it
constexpr uint32_t kNetRunTimeoutMs    = 60000;   // owner: started, no completion

enum class LinkMode : uint8_t { Off = 0, Connecting, Sta, Ap, Disconnected, Unavailable, Fallback };
//   Off: nothing reported yet.            Connecting: joining, SoftAP off (boot) or on (join from Ap/Fallback)
//   Sta: station has an address, SoftAP off.   Ap: no credentials, SoftAP on.
//   Disconnected: the station link was lost, grace period, SoftAP off.
//   Fallback: credentials saved, network not reachable, SoftAP on, station retried.
//   Unavailable: WiFi was not started (no PSRAM pool, task or radio failure).
enum class NetErr : uint8_t { None = 0, Busy, BadSsid, BadPass, JoinFailed, Storage, Unsupported, Timeout,
                              NoNetwork, AuthFailed, Aborted, ScanFailed };
enum class FallbackReason : uint8_t { None = 0, NoCredentials, NoNetwork, AuthFailed, JoinTimeout, LinkLost };
enum class StaFail : uint8_t { None = 0, NoNetwork, AuthFailed, Other, BeaconLost };   // from the disconnect reason

// Supplied by the WiFi side. Plain data, copied whole by value: no pointer outlives a call.
struct LinkReport {
  LinkMode       mode;
  FallbackReason fallback;          // why the SoftAP is on; None when it is off
  uint8_t  ap_on;                   // 1: the SoftAP is up
  uint8_t  ap_clients;              // stations associated with the SoftAP
  int8_t   rssi;                    // Sta only, else 0
  uint8_t  sta_saved;               // 1: station credentials are stored
  uint8_t  ap_pass_saved;           // 1: ap_pass equals the stored value
  uint8_t  started_seq;             // seq of the last request the WiFi task has begun; sticky
  uint8_t  done_seq;                // seq of the last request that has finished; sticky
  NetErr   done_err;                // its result; sticky
  uint16_t retry_s;                 // seconds to the next station attempt; 0: none; 65535: postponed (D-W16)
  char     sta_ssid[kSsidBufLen];   // the saved or joined network; "" when none. A secret: LCD only
  char     sta_ip[kIpBufLen];       // "" unless mode == Sta
  char     ap_ip[kIpBufLen];        // "" unless ap_on
  char     host[kHostBufLen];       // "siggen.local", or "" when mDNS is not running
  char     ap_ssid[kSsidBufLen];    // the board's SoftAP SSID
  char     ap_pass[kPassBufLen];    // the SoftAP password. Shown on the LCD page only
};

// What readers get. Only the owner task writes it.
struct LinkState {
  uint32_t generation;             // +1 at every publish (set by the bus)
  uint8_t  busy;                   // owner-kept: 1 from an accepted request to its completion
  NetErr   last_err;               // owner-kept: None while busy; then the request's result
  uint8_t  req_seq;                // owner-kept: seq of the last accepted request, 1..255
  uint8_t  refused;                // owner-kept: +1 per Net* command refused while busy (wraps)
  LinkReport r;                    // the last report, unchanged
};

struct NetScanEntry { char ssid[kSsidBufLen]; int8_t rssi; uint8_t secured; };
struct NetScan { uint32_t generation; uint8_t seq;   // seq of the request that asked for it
                 uint8_t count; uint8_t truncated; NetScanEntry nets[kNetScanMax]; };

struct NetRequest {
  enum class Kind : uint8_t { Join, Forget, ApPassNew, ApPassSet, Scan, Retry } kind;
  uint8_t seq;                                  // echoed in LinkReport.done_seq
  char ssid[kSsidBufLen];
  char pass[kPassBufLen];
};

// The platform's WiFi control as the executor sees it. request never blocks. false: not accepted.
struct NetOps { void* ctx; bool (*request)(void* ctx, const NetRequest& r); };

// The owner's network state: what NetExec.cpp keeps between commands (inside Exec).
struct NetState {
  LinkState link;
  NetScan   scan;
  uint32_t  busy_since_ms;         // clock reading when the request was accepted
  uint32_t  started_ms;            // clock reading when the report said the request had started
  uint8_t   started;               // 1: the WiFi task has begun the current request
  uint8_t   timed_out;             // 1: an owner timer ended the request; a late result is still kept
};

void   linkInit(LinkState* s);                         // all zero, mode Off
bool   netSsidValid(const char* s);                    // 1..32 bytes
bool   netPassValid(const char* s);                    // nullptr or "" (open), or 8..63 of 0x20..0x7E
bool   apPassValid(const char* s);                     // 8..63 of 0x20..0x7E
// out[0..13] = groups of four from "0123456789abcdefghjkmnpqrstvwxyz"[rnd[i] & 31], '-' between; out[14] = 0.
void   apPassFromEntropy(const uint8_t rnd[kApPassEntropyBytes], char out[kApPassLen + 1]);
// "WIFI:T:WPA;S:<ssid>;P:<pass>;;" with \ ; , : " escaped by a backslash. 0: it does not fit
// (out[0] is then 0 when cap > 0), or ssid is empty, or an argument is null.
size_t wifiQrPayload(const char* ssid, const char* pass, char* out, size_t cap);
// JSON string body: " \ and bytes below 0x20 escaped. Returns the length, 0 when it does not fit
// (out[0] is then 0 when cap > 0). An empty input also returns 0 with out = "".
size_t jsonEscape(const char* in, char* out, size_t cap);
// Overwrites n bytes with zero through a volatile pointer, so the compiler cannot drop it (m-4).
void   secureZero(void* p, size_t n);

}  // namespace app

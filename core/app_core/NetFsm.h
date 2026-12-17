// core/app_core/NetFsm.h - the WiFi state machine (cycle 20 rev 4, plan 20 §21.2, D-W15..D-W23).
// Events in, action bits out: no radio, no clock of its own, no secret, no log call (D-W14).
// lib/wifi_link is its driver and performs the set action bits in ascending order of their value.
// Every connection attempt is a join identity (join_id) issued by the machine; an event that carries
// another identity is dropped. Every request ends by the clock, on a Tick, without a WiFi event.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/Net.h"

namespace app {

constexpr uint32_t kStaJoinMs = 15000;         // every join
constexpr uint32_t kStaLostGraceMs = 20000;    // from the first loss in Sta; never restarted
constexpr uint32_t kStaRejoinPauseMs = 2000;   // between rejoin attempts inside the grace
constexpr uint32_t kStaRetryMs = 30000;        // Fallback: search period
constexpr uint32_t kStaRetryAuthMs = 300000;   // the same after AuthFailed
constexpr uint32_t kScanSavedMs = 3000, kScanAllMs = 8000;
constexpr uint32_t kApLingerMs = 5000;         // SoftAP stays this long after the station has an address
constexpr uint32_t kApIdleOffMs = 10000;       // in Sta: SoftAP off this long after its last client left
constexpr uint32_t kLeaveWaitMs = 1000;        // driver: longest wait for the leave event before a join

// WiFi disconnect reason -> StaFail: 201 NoNetwork; 202, 15, 204 AuthFailed; 200 BeaconLost; else Other.
StaFail staFailFromReason(uint16_t reason);

enum class NetEv : uint8_t { Boot, RadioFailed, GotIp, StaLost, ScanDone, ApClients,
                             Request, Provision, ScanFrame, ForgetFrame, Tick };

struct NetEvent {
  NetEv    ev;
  uint32_t now_ms;
  uint8_t  join_id;           // GotIp, StaLost: the join that was open when the event was raised; 0: none
  uint8_t  scan_id;           // ScanDone
  uint8_t  has_creds;         // Boot
  StaFail  fail;              // StaLost
  uint8_t  ok, found;         // ScanDone: ok 0 = it could not start or was cut short
  uint8_t  stations, link;    // ApClients: stations associated with the SoftAP; link clients through it
  NetRequest::Kind kind;      // Request
  uint8_t  seq;               // Request
};

// Actions. The driver performs the set bits in ascending order of their value.
constexpr uint32_t kActAbortJoin = 1u << 0, kActScanAbort = 1u << 1, kActEraseCreds = 1u << 2,
                   kActCommitCreds = 1u << 3, kActNewApPass = 1u << 4, kActSetApPass = 1u << 5,
                   kActApOn = 1u << 6, kActJoinSaved = 1u << 7, kActJoinPending = 1u << 8,
                   kActScanSaved = 1u << 9, kActScanAll = 1u << 10, kActPublishScan = 1u << 11,
                   kActEmitScanRes = 1u << 12, kActApOff = 1u << 13, kActReport = 1u << 14,
                   kActReleaseBusy = 1u << 15, kActReboot = 1u << 16;

enum class JoinKind : uint8_t { None = 0, Boot, Rejoin, Retry, Lcd, Provision, Return };
enum class ScanKind : uint8_t { None = 0, Bg, Req, Frame, RetryReq };

struct NetFsm {   // plain data
  LinkMode       mode;
  FallbackReason reason;
  StaFail        last_fail;          // decides the back-off of the next search
  uint8_t        ap_on, has_creds, stations, link;
  uint8_t        busy, frame_req;    // frame_req: the busy flag belongs to a protocol-1 frame (no seq)
  NetRequest::Kind kind;             // the accepted request (valid while busy and !frame_req)
  uint8_t        cur_join, join_counter, cur_scan, scan_counter;
  JoinKind       join;
  ScanKind       scan;
  uint8_t        deferred_scan;      // 0 none, 1 request scan, 2 protocol-1 frame waits for the background search
  uint8_t        req_seq, started_seq, done_seq;
  NetErr         done_err;
  uint8_t        lost_pending, rejoin_pending, retry_pending, ap_off_pending;
  uint32_t       join_deadline, scan_deadline, lost_at, rejoin_at, next_retry, ap_off_at;
};

void     netFsmInit(NetFsm* f);
uint32_t netFsmStep(NetFsm* f, const NetEvent& e);            // returns the actions
uint8_t  netFsmJoinId(const NetFsm* f);                       // identity of the join opened by the last join action
uint8_t  netFsmScanId(const NetFsm* f);
bool     netFsmBusy(const NetFsm* f);                         // a request, a provision or a scan frame is running
// Writes mode, fallback, ap_on, retry_s, started_seq, done_seq, done_err into *r; nothing else.
void     netFsmFill(const NetFsm* f, uint32_t now_ms, LinkReport* r);

}  // namespace app

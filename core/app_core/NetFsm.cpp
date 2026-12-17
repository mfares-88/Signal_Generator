// core/app_core/NetFsm.cpp - the WiFi state machine (cycle 20 rev 4, plan 20 §21.2).
// No log call, no radio, no clock of its own, no allocation, no static state (D-W14, D-W17, D-W21).
#include "app_core/NetFsm.h"

#include <string.h>

namespace app {
namespace {

bool reached(uint32_t now, uint32_t deadline) { return (int32_t)(now - deadline) >= 0; }

NetErr errOf(StaFail fl) {
  switch (fl) {
    case StaFail::NoNetwork:  return NetErr::NoNetwork;
    case StaFail::AuthFailed: return NetErr::AuthFailed;
    default:                  return NetErr::JoinFailed;
  }
}

FallbackReason reasonOf(StaFail fl, bool timeout) {
  if (timeout) return FallbackReason::JoinTimeout;
  switch (fl) {
    case StaFail::NoNetwork:  return FallbackReason::NoNetwork;
    case StaFail::AuthFailed: return FallbackReason::AuthFailed;
    default:                  return FallbackReason::JoinTimeout;
  }
}

uint8_t nextId(uint8_t* counter) {
  uint8_t n = (uint8_t)(*counter + 1u);
  if (n == 0) n = 1;
  *counter = n;
  return n;
}

bool clients(const NetFsm* f) { return f->stations != 0 || f->link != 0; }

// The request (or frame) ends: sticky fields, the busy flag released.
uint32_t finish(NetFsm* f, NetErr err) {
  if (!f->busy) return 0;
  if (!f->frame_req) {
    f->done_seq = f->req_seq;
    f->done_err = err;
  }
  f->busy = 0;
  f->frame_req = 0;
  return kActReleaseBusy | kActReport;
}

bool retryRequest(const NetFsm* f) { return f->busy && !f->frame_req && f->kind == NetRequest::Kind::Retry; }

void scheduleRetry(NetFsm* f, uint32_t now) {
  f->retry_pending = 1;
  f->next_retry = now + (f->last_fail == StaFail::AuthFailed ? kStaRetryAuthMs : kStaRetryMs);
}

uint32_t openJoin(NetFsm* f, JoinKind k, uint32_t now) {
  f->join = k;
  f->cur_join = nextId(&f->join_counter);
  f->join_deadline = now + kStaJoinMs;
  return 0;
}

uint32_t openScan(NetFsm* f, ScanKind k, uint32_t now, uint32_t ms) {
  f->scan = k;
  f->cur_scan = nextId(&f->scan_counter);
  f->scan_deadline = now + ms;
  return 0;
}

// Reaching Sta with the SoftAP on: it goes off 5 s later, or 10 s after its last client left.
void armApOff(NetFsm* f, uint32_t now) {
  if (!f->ap_on) { f->ap_off_pending = 0; return; }
  f->ap_off_pending = 1;
  f->ap_off_at = now + (clients(f) ? kApIdleOffMs : kApLingerMs);
}

uint32_t enterSta(NetFsm* f, uint32_t now) {
  f->mode = LinkMode::Sta;
  f->reason = FallbackReason::None;
  f->retry_pending = 0;
  f->lost_pending = f->rejoin_pending = 0;
  armApOff(f, now);
  return kActReport;
}

uint32_t enterFallback(NetFsm* f, uint32_t now, FallbackReason r) {
  uint32_t a = kActReport;
  f->mode = LinkMode::Fallback;
  f->reason = r;
  f->lost_pending = f->rejoin_pending = f->ap_off_pending = 0;
  if (!f->ap_on) { f->ap_on = 1; a |= kActApOn; }
  scheduleRetry(f, now);
  return a;
}

// The background search of the saved network (or the retry request's own) continues or ends.
uint32_t startDeferredScan(NetFsm* f, uint32_t now) {
  if (!f->deferred_scan) return 0;
  if (f->join != JoinKind::None) {                   // a join opened meanwhile: keep waiting, bounded
    f->scan_deadline = now + kScanAllMs;
    return 0;
  }
  const bool frame = f->deferred_scan == 2;
  f->deferred_scan = 0;
  openScan(f, frame ? ScanKind::Frame : ScanKind::Req, now, kScanAllMs);
  return kActScanAll;
}

// A request scan or frame scan ends by the clock or by its ScanDone.
uint32_t scanEnded(NetFsm* f, uint32_t now, bool ok, bool found) {
  const ScanKind k = f->scan;
  f->scan = ScanKind::None;
  uint32_t a = 0;
  switch (k) {
    case ScanKind::Bg:
      if (ok && found) {
        openJoin(f, JoinKind::Retry, now);
        f->retry_pending = 0;
        a |= kActJoinSaved | kActReport;
      } else {
        scheduleRetry(f, now);
        if (!ok) a |= kActScanAbort;
      }
      a |= startDeferredScan(f, now);
      break;
    case ScanKind::RetryReq:
      if (ok && found) {
        openJoin(f, JoinKind::Retry, now);
        f->retry_pending = 0;
        a |= kActJoinSaved | kActReport;
      } else {
        scheduleRetry(f, now);
        a |= (ok ? 0u : kActScanAbort) | finish(f, NetErr::NoNetwork);
      }
      break;
    case ScanKind::Req:
    case ScanKind::Frame:
      if (ok) a |= (k == ScanKind::Req ? kActPublishScan : kActEmitScanRes) | finish(f, NetErr::None) | kActReport;
      else a |= kActScanAbort | finish(f, NetErr::ScanFailed);
      break;
    case ScanKind::None: break;
  }
  return a;
}

// A join ended in failure: the station lost it, or its deadline passed.
uint32_t joinFailed(NetFsm* f, uint32_t now, StaFail fl, bool timeout) {
  const JoinKind o = f->join;
  uint32_t a = timeout ? kActAbortJoin : 0u;
  f->join = JoinKind::None;
  f->cur_join = 0;
  switch (o) {
    case JoinKind::Boot:
    case JoinKind::Return:
    case JoinKind::Retry:
      f->last_fail = fl;
      a |= enterFallback(f, now, reasonOf(fl, timeout));
      if (o == JoinKind::Retry && retryRequest(f)) a |= finish(f, errOf(fl));
      break;
    case JoinKind::Rejoin:
      f->rejoin_pending = 1;
      f->rejoin_at = now + kStaRejoinPauseMs;
      break;
    case JoinKind::Lcd:
    case JoinKind::Provision:
      a |= finish(f, errOf(fl));                     // at this moment; nothing was committed
      if (f->has_creds) {                            // the return: saved credentials, a background join
        f->mode = LinkMode::Connecting;
        openJoin(f, JoinKind::Return, now);
        a |= kActJoinSaved;
      } else {
        f->mode = LinkMode::Ap;
        f->reason = FallbackReason::NoCredentials;
        if (!f->ap_on) { f->ap_on = 1; a |= kActApOn; }
      }
      a |= kActReport;
      break;
    case JoinKind::None: break;
  }
  if (f->join == JoinKind::None && f->scan == ScanKind::None) a |= startDeferredScan(f, now);
  return a;
}

uint32_t gotIp(NetFsm* f, uint32_t now) {
  const JoinKind o = f->join;
  f->join = JoinKind::None;                          // the identity stays: a later StaLost carries it
  uint32_t a = enterSta(f, now);
  if (o == JoinKind::Lcd || o == JoinKind::Provision) {
    f->has_creds = 1;
    a |= kActCommitCreds | finish(f, NetErr::None);
  } else if (o == JoinKind::Retry && retryRequest(f)) {
    a |= finish(f, NetErr::None);
  }
  a |= startDeferredScan(f, now);                    // a scan that waited for this join
  return a;
}

// Stops what runs in the background (or for a request) before a new join or a forget.
uint32_t stopRunning(NetFsm* f) {
  uint32_t a = 0;
  if (f->join != JoinKind::None) { a |= kActAbortJoin; f->join = JoinKind::None; f->cur_join = 0; }
  if (f->scan != ScanKind::None) { a |= kActScanAbort; f->scan = ScanKind::None; }
  f->deferred_scan = 0;
  return a;
}

uint32_t forget(NetFsm* f, uint8_t seq, bool frame) {
  uint32_t a = kActEraseCreds | kActReport | stopRunning(f);
  if (f->busy) a |= finish(f, NetErr::Aborted);      // a running request completes Aborted
  f->lost_pending = f->rejoin_pending = f->retry_pending = f->ap_off_pending = 0;
  f->has_creds = 0;
  f->mode = LinkMode::Ap;
  f->reason = FallbackReason::NoCredentials;
  if (!f->ap_on) { f->ap_on = 1; a |= kActApOn; }
  if (frame) {
    a |= kActReboot;
  } else {
    f->req_seq = seq;
    f->started_seq = seq;
    f->done_seq = seq;
    f->done_err = NetErr::None;
  }
  return a;
}

uint32_t startScanRequest(NetFsm* f, uint32_t now, bool frame) {
  if (f->join != JoinKind::None) {                  // the driver refuses a scan while connecting: wait for the join
    f->deferred_scan = frame ? 2 : 1;
    f->scan_deadline = now + kScanAllMs;            // bounds the wait; scan is None, so no other use
    return kActReport;
  }
  if (f->scan == ScanKind::Bg) {                    // wait for the background search, then start
    f->deferred_scan = frame ? 2 : 1;
    return kActReport;
  }
  openScan(f, frame ? ScanKind::Frame : ScanKind::Req, now, kScanAllMs);
  return kActScanAll | kActReport;
}

uint32_t request(NetFsm* f, const NetEvent& e) {
  const uint32_t now = e.now_ms;
  if (e.kind == NetRequest::Kind::Forget) return forget(f, e.seq, false);
  if (f->busy || f->mode == LinkMode::Off || f->mode == LinkMode::Unavailable) return 0;
  f->busy = 1;
  f->frame_req = 0;
  f->kind = e.kind;
  f->req_seq = e.seq;
  f->started_seq = e.seq;
  uint32_t a = kActReport;
  switch (e.kind) {
    case NetRequest::Kind::Join:
      a |= stopRunning(f);
      f->mode = LinkMode::Connecting;
      f->lost_pending = f->rejoin_pending = f->retry_pending = f->ap_off_pending = 0;
      openJoin(f, JoinKind::Lcd, now);
      a |= kActJoinPending;
      break;
    case NetRequest::Kind::ApPassNew: a |= kActNewApPass | finish(f, NetErr::None); break;
    case NetRequest::Kind::ApPassSet: a |= kActSetApPass | finish(f, NetErr::None); break;
    case NetRequest::Kind::Scan: a |= startScanRequest(f, now, false); break;
    case NetRequest::Kind::Retry:
      if (f->mode != LinkMode::Fallback) {
        a |= finish(f, NetErr::None);
      } else if (f->join != JoinKind::None) {
        // a retry join is running: the request completes with its result
      } else if (f->scan == ScanKind::Bg) {
        f->scan = ScanKind::RetryReq;               // the running search becomes the request's
      } else if (f->scan == ScanKind::None) {
        openScan(f, ScanKind::RetryReq, now, kScanSavedMs);
        f->retry_pending = 0;
        a |= kActScanSaved;
      } else {
        a |= finish(f, NetErr::None);
      }
      break;
    case NetRequest::Kind::Forget: break;
  }
  return a;
}

uint32_t tick(NetFsm* f, uint32_t now) {
  uint32_t a = 0;
  // The grace of a lost link counts from the first loss and is never restarted.
  if (f->mode == LinkMode::Disconnected && f->lost_pending && reached(now, f->lost_at + kStaLostGraceMs)) {
    if (f->join != JoinKind::None) { a |= kActAbortJoin; f->join = JoinKind::None; }
    f->cur_join = 0;
    f->last_fail = StaFail::NoNetwork;
    a |= enterFallback(f, now, FallbackReason::LinkLost);
    return a | startDeferredScan(f, now);
  }
  if (f->join != JoinKind::None && reached(now, f->join_deadline)) {
    a |= joinFailed(f, now, StaFail::Other, true);
  }
  if (f->mode == LinkMode::Disconnected && f->rejoin_pending && f->join == JoinKind::None && reached(now, f->rejoin_at)) {
    f->rejoin_pending = 0;
    openJoin(f, JoinKind::Rejoin, now);
    a |= kActJoinSaved;
  }
  if (f->deferred_scan && f->scan == ScanKind::None && reached(now, f->scan_deadline)) {
    f->deferred_scan = 0;                            // the join outlasted the scan deadline
    a |= finish(f, NetErr::ScanFailed);
  }
  if (f->scan != ScanKind::None && reached(now, f->scan_deadline)) a |= scanEnded(f, now, false, false);
  if (f->mode == LinkMode::Fallback && f->join == JoinKind::None && f->scan == ScanKind::None && f->retry_pending &&
      !clients(f) && !f->busy && reached(now, f->next_retry)) {
    openScan(f, ScanKind::Bg, now, kScanSavedMs);
    f->retry_pending = 0;
    a |= kActScanSaved;
  }
  if (f->mode == LinkMode::Sta && f->ap_on && f->ap_off_pending && !clients(f) && reached(now, f->ap_off_at)) {
    f->ap_off_pending = 0;
    f->ap_on = 0;
    a |= kActApOff | kActReport;
  }
  return a;
}

}  // namespace

StaFail staFailFromReason(uint16_t reason) {
  switch (reason) {
    case 201: return StaFail::NoNetwork;
    case 202: case 15: case 204: return StaFail::AuthFailed;
    case 200: return StaFail::BeaconLost;
    default:  return StaFail::Other;
  }
}

void netFsmInit(NetFsm* f) {
  memset(f, 0, sizeof(*f));
  f->mode = LinkMode::Off;
  f->reason = FallbackReason::None;
  f->last_fail = StaFail::None;
  f->join = JoinKind::None;
  f->scan = ScanKind::None;
  f->done_err = NetErr::None;
}

bool netFsmBusy(const NetFsm* f) { return f->busy != 0; }
uint8_t netFsmJoinId(const NetFsm* f) { return f->cur_join; }
uint8_t netFsmScanId(const NetFsm* f) { return f->cur_scan; }

uint32_t netFsmStep(NetFsm* f, const NetEvent& e) {
  const uint32_t now = e.now_ms;
  switch (e.ev) {
    case NetEv::Boot:
      if (f->mode != LinkMode::Off) return 0;
      f->has_creds = e.has_creds ? 1 : 0;
      if (!f->has_creds) {
        f->mode = LinkMode::Ap;
        f->reason = FallbackReason::NoCredentials;
        f->ap_on = 1;
        return kActApOn | kActReport;
      }
      f->mode = LinkMode::Connecting;
      openJoin(f, JoinKind::Boot, now);
      return kActJoinSaved | kActReport;
    case NetEv::RadioFailed: {
      uint32_t a = kActReport | stopRunning(f);
      f->ap_on = 0;
      f->ap_off_pending = f->retry_pending = f->lost_pending = f->rejoin_pending = 0;
      f->mode = LinkMode::Unavailable;
      f->reason = FallbackReason::None;
      a |= finish(f, NetErr::Unsupported);
      return a;
    }
    case NetEv::GotIp:
      if (f->mode == LinkMode::Unavailable || e.join_id == 0 || e.join_id != f->cur_join) return 0;   // stale
      if (f->join == JoinKind::None) return 0;
      return gotIp(f, now);
    case NetEv::StaLost:
      if (f->mode == LinkMode::Unavailable || e.join_id == 0 || e.join_id != f->cur_join) return 0;   // stale
      if (f->join != JoinKind::None) return joinFailed(f, now, e.fail, false);
      if (f->mode == LinkMode::Sta) {
        f->mode = LinkMode::Disconnected;
        f->lost_pending = 1;
        f->lost_at = now;
        f->ap_off_pending = 0;
        openJoin(f, JoinKind::Rejoin, now);
        return kActJoinSaved | kActReport;
      }
      return 0;
    case NetEv::ScanDone:
      if (f->scan == ScanKind::None || e.scan_id == 0 || e.scan_id != f->cur_scan) return 0;           // stale
      return scanEnded(f, now, e.ok != 0, e.found != 0);
    case NetEv::ApClients: {
      const uint8_t was = clients(f) ? 1 : 0;
      const uint8_t same = (f->stations == e.stations && f->link == e.link);
      f->stations = e.stations;
      f->link = e.link;
      if (same) return 0;
      if (f->mode == LinkMode::Sta && f->ap_on && f->ap_off_pending && was && !clients(f)) {
        f->ap_off_at = now + kApIdleOffMs;           // 10 s after both became 0
      }
      return f->mode == LinkMode::Fallback ? kActReport : 0u;
    }
    case NetEv::Request: return request(f, e);
    case NetEv::Provision: {
      if (f->busy || f->mode == LinkMode::Off || f->mode == LinkMode::Unavailable) return 0;
      uint32_t a = kActReport | stopRunning(f);
      f->busy = 1;
      f->frame_req = 1;
      f->mode = LinkMode::Connecting;
      f->lost_pending = f->rejoin_pending = f->retry_pending = f->ap_off_pending = 0;
      openJoin(f, JoinKind::Provision, now);
      return a | kActJoinPending;
    }
    case NetEv::ScanFrame: {
      if (f->busy || f->mode == LinkMode::Off || f->mode == LinkMode::Unavailable) return 0;
      f->busy = 1;
      f->frame_req = 1;
      return startScanRequest(f, now, true);
    }
    case NetEv::ForgetFrame: return forget(f, 0, true);
    case NetEv::Tick: return tick(f, now);
  }
  return 0;
}

void netFsmFill(const NetFsm* f, uint32_t now_ms, LinkReport* r) {
  r->mode = f->mode;
  r->fallback = f->ap_on ? f->reason : FallbackReason::None;
  r->ap_on = f->ap_on;
  r->started_seq = f->started_seq;
  r->done_seq = f->done_seq;
  r->done_err = f->done_err;
  uint16_t rs = 0;
  if (f->mode == LinkMode::Fallback) {
    if (clients(f)) {
      rs = 65535;
    } else if (f->retry_pending && f->join == JoinKind::None && f->scan == ScanKind::None) {
      const uint32_t left = reached(now_ms, f->next_retry) ? 0u : f->next_retry - now_ms;
      const uint32_t sec = (left + 999u) / 1000u;
      rs = (uint16_t)(sec > 65534u ? 65534u : sec);
    }
  }
  r->retry_s = rs;
}

}  // namespace app

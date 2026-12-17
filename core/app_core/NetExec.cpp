// core/app_core/NetExec.cpp - owner rules of the network commands (cycle 20, plan 20 §6.2 table).
// Only the owner task runs this. No log call, no UI text, no allocation (D-W14, row W.1).
#include "app_core/NetExec.h"

#include <string.h>

namespace app {
namespace {

uint8_t nextSeq(uint8_t s) {
  const uint8_t n = (uint8_t)(s + 1u);
  return n == 0 ? (uint8_t)1 : n;
}

void publishLink(const NetState* n, const ExecPorts& p) {
  if (p.owner.publishLink) p.owner.publishLink(p.owner.ctx, n->link);
}

void publishScan(const NetState* n, const ExecPorts& p) {
  if (p.owner.publishScan) p.owner.publishScan(p.owner.ctx, n->scan);
}

// A text the command owns: wiped, then freed (nullptr is allowed).
void wipeFree(const ExecPorts& p, const char* t) {
  if (!t) return;
  secureZero(const_cast<char*>(t), strlen(t));
  if (p.owner.textFree) p.owner.textFree(p.owner.ctx, t);
}

// One taken report is merged (§20.3.3): the owner is the only writer of busy and last_err; a report
// only finishes the request that is current, or delivers the late result of one a timer ended.
void takeLink(NetState* n, const ExecPorts& p) {
  if (!p.owner.takeLinkReport) return;
  LinkReport r;
  if (!p.owner.takeLinkReport(p.owner.ctx, &r)) return;
  LinkState& l = n->link;
  l.r = r;
  if (l.busy && !n->started && r.started_seq == l.req_seq) {
    n->started = 1;
    n->started_ms = p.clock.nowMs(p.clock.ctx);
  }
  if (r.done_seq == l.req_seq) {
    if (l.busy) {
      l.busy = 0;
      l.last_err = r.done_err;
    } else if (n->timed_out) {
      l.last_err = r.done_err;   // the late result is kept (M2)
      n->timed_out = 0;
    }
  }
  secureZero(&r, sizeof r);
  publishLink(n, p);
}

void takeScan(NetState* n, const ExecPorts& p) {
  if (!p.owner.takeNetScan) return;
  if (!p.owner.takeNetScan(p.owner.ctx, &n->scan)) return;
  publishScan(n, p);
}

// The two owner timers: pickup (accepted, never started) and run (started, never completed).
// req_seq is not advanced, so a late completion can still be matched.
void timers(NetState* n, const ExecPorts& p) {
  LinkState& l = n->link;
  if (!l.busy) return;
  const uint32_t now = p.clock.nowMs(p.clock.ctx);
  const bool late = n->started ? (uint32_t)(now - n->started_ms) > kNetRunTimeoutMs
                               : (uint32_t)(now - n->busy_since_ms) > kNetPickupTimeoutMs;
  if (!late) return;
  l.busy = 0;
  l.last_err = NetErr::Timeout;
  n->timed_out = 1;
  publishLink(n, p);
}

// What a LinkReport, a NetScanReport and every execTick do, in this order: scan, report, timers.
void service(NetState* n, const ExecPorts& p) {
  takeScan(n, p);
  takeLink(n, p);
  timers(n, p);
}

bool isUnavailable(const NetState* n, const ExecPorts& p) {
  return n->link.r.mode == LinkMode::Unavailable || p.net.request == nullptr;
}

void sendRequest(NetState* n, const ExecPorts& p, NetRequest::Kind kind, const char* ssid, const char* pass) {
  LinkState& l = n->link;
  NetRequest r;
  memset(&r, 0, sizeof r);
  r.kind = kind;
  r.seq = nextSeq(l.req_seq);
  if (ssid) strncpy(r.ssid, ssid, sizeof r.ssid - 1);
  if (pass) strncpy(r.pass, pass, sizeof r.pass - 1);
  if (!p.net.request(p.net.ctx, r)) {
    l.last_err = NetErr::Busy;
    ++l.refused;        // the driver refused (protocol-1 holds it): visible to the page, which watches refused
  } else {
    l.busy = 1;
    l.last_err = NetErr::None;
    l.req_seq = r.seq;
    n->started = 0;
    n->timed_out = 0;
    n->busy_since_ms = p.clock.nowMs(p.clock.ctx);
  }
  secureZero(&r, sizeof r);
}

// One Net* command: the checks of the table in order, then the validation of its arguments.
void netCommand(NetState* n, const ExecPorts& p, const Command& c) {
  LinkState& l = n->link;
  if (isUnavailable(n, p)) {
    l.last_err = NetErr::Unsupported;
  } else if (l.r.mode == LinkMode::Off) {
    l.last_err = NetErr::Busy;
  } else if (l.busy && c.type != CmdType::NetForget) {
    ++l.refused;        // forget preempts (M1): it alone is sent while busy
  } else {
    switch (c.type) {
      case CmdType::NetJoin:
        if (!netSsidValid(c.u.net.ssid)) l.last_err = NetErr::BadSsid;
        else if (!netPassValid(c.u.net.pass)) l.last_err = NetErr::BadPass;
        else sendRequest(n, p, NetRequest::Kind::Join, c.u.net.ssid, c.u.net.pass);
        break;
      case CmdType::NetApPassSet:
        if (!apPassValid(c.u.text)) l.last_err = NetErr::BadPass;
        else sendRequest(n, p, NetRequest::Kind::ApPassSet, nullptr, c.u.text);
        break;
      case CmdType::NetForget:   sendRequest(n, p, NetRequest::Kind::Forget, nullptr, nullptr); break;
      case CmdType::NetApPassNew: sendRequest(n, p, NetRequest::Kind::ApPassNew, nullptr, nullptr); break;
      case CmdType::NetScan:     sendRequest(n, p, NetRequest::Kind::Scan, nullptr, nullptr); break;
      case CmdType::NetRetry:    sendRequest(n, p, NetRequest::Kind::Retry, nullptr, nullptr); break;
      default: break;
    }
  }
  publishLink(n, p);
}

}  // namespace

void netExecCommand(NetState* n, const ExecPorts& p, const Command& c) {
  switch (c.type) {
    case CmdType::LinkReport:
    case CmdType::NetScanReport: service(n, p); break;
    case CmdType::NetJoin:
      netCommand(n, p, c);
      wipeFree(p, c.u.net.ssid);
      wipeFree(p, c.u.net.pass);
      break;
    case CmdType::NetApPassSet:
      netCommand(n, p, c);
      wipeFree(p, c.u.text);
      break;
    case CmdType::NetForget:
    case CmdType::NetApPassNew:
    case CmdType::NetScan:
    case CmdType::NetRetry:
      netCommand(n, p, c);
      break;
    default: break;
  }
}

void netExecTick(NetState* n, const ExecPorts& p) { service(n, p); }

}  // namespace app

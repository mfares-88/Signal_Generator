// lib/app_exec/ExecLog.cpp - see ExecLog.h. Every format string is the manager's of c16-B5, with
// the literal split kept (plan 16 §20.2, check E7.4).
#include "ExecLog.h"

#include <stdio.h>

#include "SlotPeriod.h"

namespace app_exec {
namespace {

// "<n>" or "-" for a value that is absent or unreadable (negative).
const char* intOrDash(char* buf, size_t len, int v) {
  if (v < 0) return "-";
  snprintf(buf, len, "%d", v);
  return buf;
}

// snprintf's count, clamped to the bytes actually stored.
size_t stored(int n, size_t cap) {
  if (n <= 0) return 0;
  return (size_t)n < cap ? (size_t)n : cap - 1;
}

}  // namespace

size_t execLogFormat(app::LogId id, const app::LogArgs& a, char* dst, size_t cap) {
  if (!dst || cap == 0) return 0;
  dst[0] = '\0';
  const app::Health* h = a.health;
  const char* text = a.text ? a.text : "";
  const bool moving = h && (h->count1 != h->count0);
  int n = 0;
  switch (id) {
    case app::LogId::ApplyFailed:
      n = snprintf(dst, cap, "[gen] apply failed: %s\n", text);
      break;
    case app::LogId::OutputStopped:
      n = snprintf(dst, cap, "[gen] output stopped\n");
      break;
    case app::LogId::SetRpmRejected:
      n = snprintf(dst, cap, "[main] MSG_SET_RPM %u rejected: %s\n", (unsigned)a.u0, text);
      break;
    case app::LogId::StartRejected:
      n = snprintf(dst, cap, "[main] MSG_START rejected: %s\n", text);
      break;
    case app::LogId::StopRejected:
      n = snprintf(dst, cap, "[main] MSG_STOP rejected: %s\n", text);
      break;
    case app::LogId::PatternApplyFailed:
      n = snprintf(dst, cap, "[main] pattern apply failed: %s\n", text);
      break;
    case app::LogId::NamedApplyFailed:
      n = snprintf(dst, cap, "[main] named pattern apply failed: %s\n", text);
      break;
    case app::LogId::Stall:
      if (!h) return 0;
      n = snprintf(dst, cap,
                   "[gen] STALL n=%lu age_ms=%lu limit_ms=%lu bound_ticks=%llu rpm=%lu "
                   "edge=%u count=0x%08lx%08lx alarm=0x%016llx moving=%d action=%s\n",
                   (unsigned long)h->stall_count, (unsigned long)h->age_ms,
                   (unsigned long)h->limit_ms, (unsigned long long)h->bound_ticks,
                   (unsigned long)h->rpm, (unsigned)h->edge,
                   (unsigned long)(h->count0 >> 32), (unsigned long)(h->count0 & 0xFFFFFFFFull),
                   (unsigned long long)slot_period::kAlarmTicks, moving ? 1 : 0, text);
      break;
    case app::LogId::StallPersist:
      if (!h) return 0;
      n = snprintf(dst, cap,
                   "[gen] STALL-PERSIST n=%lu age_ms=%lu count=0x%08lx%08lx moving=%d\n",
                   (unsigned long)h->stall_count, (unsigned long)h->age_ms,
                   (unsigned long)(h->count0 >> 32), (unsigned long)(h->count0 & 0xFFFFFFFFull),
                   moving ? 1 : 0);
      break;
    case app::LogId::StallEnd:
      n = snprintf(dst, cap, "[gen] STALL-END n=%lu cause=%s\n", (unsigned long)a.u0, text);
      break;
    case app::LogId::Stat: {
      if (!h) return 0;
      char nvs[12];
      char from[12];
      n = snprintf(dst, cap,
                   "STAT run=%d rpm=%lu base=%lu pat=%s inv=0x%02x sweep=%u per=%llu stall=%lu "
                   "stalled=%d rej=%lu edge=%u nvs=%s from=%s stk=%lu\n",
                   a.flag ? 1 : 0, (unsigned long)h->rpm, (unsigned long)a.u0, text,
                   (unsigned)a.u1, (unsigned)a.u2,
                   (unsigned long long)h->period_ticks, (unsigned long)h->stall_count,
                   h->stalled ? 1 : 0, (unsigned long)h->rpm_rejects, (unsigned)h->edge,
                   intOrDash(nvs, sizeof(nvs), a.i0),
                   intOrDash(from, sizeof(from), a.i1),
                   (unsigned long)a.u3);
      break;
    }
    case app::LogId::StallTestDone:
      n = snprintf(dst, cap, "[gen] STALLTEST: timer stopped behind the engine\n");
      break;
    case app::LogId::StallTestNotDone:
      n = snprintf(dst, cap, "[gen] STALLTEST: not done (output not running or generator unavailable)\n");
      break;
    case app::LogId::RpmLimit:
      if (!h) return 0;
      n = snprintf(dst, cap,
                   "[gen] RPM-LIMIT rejects=%lu rpm=%lu period_ticks=%llu min_ticks=%llu\n",
                   (unsigned long)h->rpm_rejects, (unsigned long)h->rpm,
                   (unsigned long long)h->period_ticks,
                   (unsigned long long)slot_period::minPeriodTicks(slot_period::kTimerHz));
      break;
    case app::LogId::BootStartFailed:
      n = snprintf(dst, cap, "[boot] start failed: %s\n", text);
      break;
    case app::LogId::IsrCostNeedsRunning:
      n = snprintf(dst, cap, "ERR ISRCOST needs running output and sweep off\n");
      break;
    case app::LogId::IsrCostStalled:
      n = snprintf(dst, cap, "ERR ISRCOST output stalled\n");
      break;
    case app::LogId::IsrCostNoAlarm:
      n = snprintf(dst, cap, "ERR ISRCOST no alarm during the 200 ms window\n");
      break;
    case app::LogId::IsrCost:
      n = snprintf(dst, cap,
                   "[gen] ISRCOST period_ticks=%llu n_run=%lu n_stop=%lu cost_ns=%llu load_pct=%lu\n",
                   (unsigned long long)a.q0, (unsigned long)a.u0, (unsigned long)a.u1,
                   (unsigned long long)a.q1, (unsigned long)a.u2);
      break;
    default:
      return 0;
  }
  return stored(n, cap);
}

void execLogLine(void* ctx, app::LogId id, const app::LogArgs& a) {
  ports::ILog* sink = static_cast<ports::ILog*>(ctx);
  if (!sink) return;
  char buf[kLogLineCap];
  const size_t n = execLogFormat(id, a, buf, sizeof buf);
  if (n > 0) sink->write(buf, n);
}

app::LogOps execLogOps(ports::ILog* sink) { return app::LogOps{sink, execLogLine}; }

}  // namespace app_exec

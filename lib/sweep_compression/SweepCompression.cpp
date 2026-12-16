// lib/sweep_compression/SweepCompression.cpp
//
// M4.1 implementation. See SweepCompression.h for the public contract and
// implementation_plan.md §3.6 / §M4 / §6 (Agent C) for the design intent.
//
// Single FreeRTOS task "sweepTask" on Core 1, priority 2 (one below the
// manager task at priority 3 — see src/main.cpp xTaskCreatePinnedToCore
// call). The compression phase that shared this task was removed in cycle 14.
//
// Hard-rule compliance (per §6 Agent C):
//   * Task priority 2, pinned to Core 1.
//   * Sweep calls gen->setRpm() only — never apply() — so the backend never
//     rebuilds buffers in this hot path.

#include "SweepCompression.h"

#include <math.h>          // powf for SWEEP_LOG
#include <stdint.h>
#include <string.h>

#include <Arduino.h>       // Serial logging (debug only)

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "CkpGenerator.h"  // IGenerator
#include "esp_timer.h"     // esp_timer_get_time

// ---------------------------------------------------------------------------
// Task-local state
// ---------------------------------------------------------------------------

namespace {

// Generator handle stashed by sweepInit().
IGenerator* s_gen = nullptr;

// Active sweep config (writes and reads under s_cfg_mux).
SweepConfig s_sweep_cfg = {
    /*low_rpm*/      500,
    /*high_rpm*/     5000,
    /*mode*/         SWEEP_OFF,
    /*interval_us*/  1000,
    /*waypoints*/    nullptr,
    /*waypoint_count*/0,
};

// Sweep working state. `s_base_rpm` is the swept RPM; `s_current_rpm` is the
// value last accepted by setRpm(). Both are uint32_t volatile for cheap
// aligned reads.
volatile uint32_t s_base_rpm    = 1000;
volatile uint32_t s_current_rpm = 1000;

// Linear sweep state — direction flag and last-step timestamp, mirroring
// References/ardustim.ino:302-318.
enum SweepDir : uint8_t { ASCENDING = 0, DESCENDING = 1 };
uint8_t  s_sweep_dir          = ASCENDING;
uint32_t s_sweep_time_counter = 0;

// SWEEP_LOG state — start timestamp of the current half-ramp.
uint32_t s_log_phase_start_us = 0;
bool     s_log_ascending      = true;

// SWEEP_WAYPOINT state — index of the active segment plus its start time.
size_t   s_wp_segment      = 0;
uint32_t s_wp_segment_start_us = 0;

SemaphoreHandle_t s_cfg_mux = nullptr;

// FreeRTOS task handle (so we don't double-spawn).
TaskHandle_t s_task_handle = nullptr;

inline void cfgLock()   { if (s_cfg_mux) xSemaphoreTake(s_cfg_mux, portMAX_DELAY); }
inline void cfgUnlock() { if (s_cfg_mux) xSemaphoreGive(s_cfg_mux); }

inline uint32_t nowUs() { return (uint32_t)esp_timer_get_time(); }

// ---------------------------------------------------------------------------
// Sweep step — advances `s_base_rpm` per the active SweepConfig.
// Returns true if `s_base_rpm` changed and a setRpm() call is warranted.
// ---------------------------------------------------------------------------

bool sweepStepLinear(const SweepConfig& cfg) {
    // Verbatim port of References/ardustim.ino:302-318. Note the AVR
    // uses `micros()` directly; we substitute esp_timer_get_time() which
    // also wraps after ~71 minutes but unsigned diff math handles that.
    const uint32_t now = nowUs();
    if ((uint32_t)(now - s_sweep_time_counter) < cfg.interval_us) {
        return false;
    }
    s_sweep_time_counter = now;

    uint32_t tmp = s_base_rpm;
    if (s_sweep_dir == ASCENDING) {
        tmp = tmp + 1;
        if (tmp >= cfg.high_rpm) { s_sweep_dir = DESCENDING; }
    } else {
        tmp = (tmp > 0) ? (tmp - 1) : 0;
        if (tmp <= cfg.low_rpm) { s_sweep_dir = ASCENDING; }
    }
    s_base_rpm = tmp;
    return true;
}

bool sweepStepLog(const SweepConfig& cfg) {
    // Exponential ramp: rpm = low * (high/low)^(t/period_us). Period_us is
    // taken from cfg.interval_us — one full half-ramp covers `interval_us`
    // microseconds, after which we flip direction (so a "round trip" is
    // 2 * interval_us). powf is fine — the ESP32 has hardware FP.
    if (cfg.low_rpm == 0 || cfg.high_rpm == 0 || cfg.high_rpm == cfg.low_rpm) {
        return false;
    }
    const uint32_t now = nowUs();
    const uint32_t period_us = cfg.interval_us == 0 ? 1U : cfg.interval_us;
    const uint32_t elapsed = now - s_log_phase_start_us;

    if (elapsed >= period_us) {
        // Flip direction and reset phase.
        s_log_ascending = !s_log_ascending;
        s_log_phase_start_us = now;
        s_base_rpm = s_log_ascending ? cfg.low_rpm : cfg.high_rpm;
        return true;
    }

    const float t = (float)elapsed / (float)period_us;
    const float lo = s_log_ascending ? (float)cfg.low_rpm  : (float)cfg.high_rpm;
    const float hi = s_log_ascending ? (float)cfg.high_rpm : (float)cfg.low_rpm;
    const float ratio = hi / lo;
    const float rpm = lo * powf(ratio, t);
    const uint32_t r = (uint32_t)(rpm + 0.5f);
    if (r == s_base_rpm) return false;
    s_base_rpm = r;
    return true;
}

bool sweepStepWaypoint(const SweepConfig& cfg) {
    // Waypoint format: cfg.waypoints[] is a packed array of (rpm, dwell_ms)
    // uint32 pairs, length cfg.waypoint_count entries (i.e. 2 * count
    // uint32 words). Linear interp from waypoint[i] to waypoint[i+1] over
    // `dwell_ms` milliseconds. Wraps back to 0 after the last segment.
    if (cfg.waypoints == nullptr || cfg.waypoint_count < 2) return false;

    const uint32_t now = nowUs();
    const uint32_t* wp = cfg.waypoints;
    size_t seg = s_wp_segment;
    if (seg >= cfg.waypoint_count) seg = 0;
    const size_t next = (seg + 1u) % cfg.waypoint_count;

    const uint32_t rpm_a    = wp[seg * 2u + 0u];
    const uint32_t dwell_ms = wp[seg * 2u + 1u];
    const uint32_t rpm_b    = wp[next * 2u + 0u];
    const uint32_t dwell_us = dwell_ms * 1000U;

    if (dwell_us == 0) {
        s_wp_segment = next;
        s_wp_segment_start_us = now;
        s_base_rpm = rpm_b;
        return true;
    }

    const uint32_t elapsed = now - s_wp_segment_start_us;
    if (elapsed >= dwell_us) {
        s_wp_segment = next;
        s_wp_segment_start_us = now;
        s_base_rpm = rpm_b;
        return true;
    }

    // Linear interp.
    const int32_t  delta = (int32_t)rpm_b - (int32_t)rpm_a;
    const int64_t  add   = (int64_t)delta * (int64_t)elapsed / (int64_t)dwell_us;
    const uint32_t r     = (uint32_t)((int32_t)rpm_a + (int32_t)add);
    if (r == s_base_rpm) return false;
    s_base_rpm = r;
    return true;
}

// ---------------------------------------------------------------------------
// Task body
// ---------------------------------------------------------------------------

void sweepTask(void* /*arg*/) {
    // Tick every 1 ms — fast enough to keep the linear sweep responsive
    // even at interval_us = 1000 (1 step per ms = 60 RPM/s, matching
    // the Ardu-Stim default).
    const TickType_t tick_period = pdMS_TO_TICKS(1);
    TickType_t last_wake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&last_wake, tick_period);

        SweepConfig sweep;
        cfgLock();
        sweep = s_sweep_cfg;
        cfgUnlock();

        if (!s_gen) continue;
        if (sweep.mode == SWEEP_OFF) {
            // Idle — nothing to feed to the generator.
            continue;
        }

        bool base_changed = false;
        switch (sweep.mode) {
            case SWEEP_LINEAR:   base_changed = sweepStepLinear(sweep); break;
            case SWEEP_LOG:      base_changed = sweepStepLog(sweep);    break;
            case SWEEP_WAYPOINT: base_changed = sweepStepWaypoint(sweep); break;
            case SWEEP_OFF:
            default: break;
        }

        const uint32_t target = s_base_rpm;

        // Only push to the generator when something changed — avoids
        // flooding the gptimer reprogram path. setRpm() is the fast path
        // (no buffer rebuild — per §6 Agent C hard rules).
        // s_current_rpm follows only an accepted request: a rejected step
        // (e.g. a period below the generator's minimum) is retried at the
        // next tick and sweepCurrentRpm() keeps the RPM really on the output.
        if ((target != s_current_rpm || base_changed) && target >= 10) {
            if (s_gen->setRpm(target)) s_current_rpm = target;
        }
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

bool sweepInit(IGenerator* gen) {
    if (gen == nullptr) return false;
    s_gen = gen;

    if (s_cfg_mux == nullptr) {
        s_cfg_mux = xSemaphoreCreateMutex();
        if (!s_cfg_mux) return false;
    }

    if (s_task_handle != nullptr) {
        return true;  // already spawned
    }

    // Priority 2 (one below the manager task at priority 3 — see
    // src/main.cpp xTaskCreatePinnedToCore(... "managerTask" ..., 3 ..., 1)).
    // Pinned to Core 1 to keep the LVGL renderer on Core 0 undisturbed.
    const BaseType_t ok = xTaskCreatePinnedToCore(
        sweepTask,
        "sweepTask",
        4096,
        nullptr,
        /*priority=*/ 2,
        &s_task_handle,
        /*core_id=*/ 1);

    if (ok != pdPASS) {
        s_task_handle = nullptr;
        return false;
    }

    s_sweep_time_counter   = nowUs();
    s_log_phase_start_us   = s_sweep_time_counter;
    s_wp_segment_start_us  = s_sweep_time_counter;
    return true;
}

void sweepSet(const SweepConfig& cfg) {
    cfgLock();
    s_sweep_cfg = cfg;
    // Reset sweep working state so a fresh config starts from a known place.
    if (cfg.mode == SWEEP_LINEAR || cfg.mode == SWEEP_LOG ||
        cfg.mode == SWEEP_WAYPOINT) {
        if (s_base_rpm < cfg.low_rpm)  s_base_rpm = cfg.low_rpm;
        if (s_base_rpm > cfg.high_rpm) s_base_rpm = cfg.high_rpm;
        s_sweep_dir           = ASCENDING;
        s_sweep_time_counter  = nowUs();
        s_log_phase_start_us  = s_sweep_time_counter;
        s_log_ascending       = true;
        s_wp_segment          = 0;
        s_wp_segment_start_us = s_sweep_time_counter;
    }
    cfgUnlock();
}

void sweepSetBaseRpm(uint32_t rpm) {
    // Only honor when SWEEP_OFF — active sweep modes own s_base_rpm.
    cfgLock();
    const SweepMode mode = s_sweep_cfg.mode;
    cfgUnlock();
    if (mode == SWEEP_OFF && rpm >= 10) {
        s_base_rpm = rpm;
    }
}

uint32_t sweepCurrentRpm() {
    // Naturally aligned 32-bit volatile read — atomic on Xtensa.
    return s_current_rpm;
}

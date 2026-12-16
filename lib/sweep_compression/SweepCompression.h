// lib/sweep_compression/SweepCompression.h
//
// Sweep task: steps the generator RPM between two limits (LINEAR, LOG,
// WAYPOINT) or leaves it alone (OFF).
//
// Implements §3.6 of _Plans-and-Records/implementation_plan.md. The LINEAR
// step is a port of References/ardustim.ino:302-318.
// Compression simulation was removed from this task in cycle 14; the
// directory and file names are kept until Phase 1 splits them.
//
// Owner: Agent C (sweep-store).

#pragma once

#include <stdint.h>

// Forward-declared so this header doesn't drag the generator backend into
// every translation unit that just wants the SweepConfig type.
struct IGenerator;

#ifdef __cplusplus
extern "C" {
#endif

enum SweepMode : uint8_t {
    SWEEP_OFF       = 0,
    SWEEP_LINEAR    = 1,
    SWEEP_LOG       = 2,
    SWEEP_WAYPOINT  = 3,
};

struct SweepConfig {
    uint16_t        low_rpm;
    uint16_t        high_rpm;
    SweepMode       mode;
    uint32_t        interval_us;       // µs per ±1 RPM step (linear); dwell base (log/waypoint)
    const uint32_t* waypoints;         // SWEEP_WAYPOINT: packed (rpm, dwell_ms) pairs
    uint8_t         waypoint_count;    // number of (rpm, dwell_ms) pairs
};

// One-shot init: spins up the FreeRTOS task "sweepTask" at priority 2 on
// Core 1 (per §6 Agent C hard rules) and stashes the generator pointer for
// setRpm() calls. Safe to call before scheduler start; returns false on
// alloc failure.
bool      sweepInit(IGenerator* gen);

// Atomic update of the active sweep config. Copy-by-value; the waypoints
// pointer must outlive the next sweepSet() call that replaces it.
void      sweepSet(const SweepConfig& cfg);

// Tell the sweep task the operator's base RPM while SWEEP_OFF is selected.
// The manager task calls this from its MSG_SET_RPM handler, so a sweep that
// is switched on later starts from that RPM (clamped to its limits). No-op
// when sweep is in LINEAR/LOG/WAYPOINT mode — those modes drive the base RPM
// themselves.
void      sweepSetBaseRpm(uint32_t rpm);

// RPM last accepted by the generator from the sweep task — for UI display
// and the LVGL pending-flag sync. Cheap 32-bit aligned read on Xtensa, no
// critical section.
uint32_t  sweepCurrentRpm();

#ifdef __cplusplus
}
#endif

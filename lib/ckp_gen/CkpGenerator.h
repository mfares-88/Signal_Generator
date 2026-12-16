// Signal generation API for ESP32 CKP / CAM outputs.
//
// M0.1 (interface freeze): IGenerator widened per implementation_plan.md §3.2
// to accept a PatternRef + RPM, a fast setRpm() path, a per-channel invert
// mask, and an atomic edge-counter accessor.
//
// This header now declares only the SHARED generator contract: the GenError
// enum, the GapPosition enum, the SignalConfig POD, and the abstract
// IGenerator interface. The concrete backend is TableCkpGenerator
// (TableCkpGenerator.h), the native byte-table generator used in the real
// build (SIGGEN_BACKEND_TABLE).

#pragma once

#include <Arduino.h>

#include "PatternRef.h"
#include "StallDetect.h"

enum class GenError : uint8_t {
  OK = 0,
  NOT_INITIALIZED,
  NO_TABLE,
  BAD_SLOT_COUNT,
  BAD_RPM,
  TIMER_FAIL,
  GPIO_FAIL,
  BUFFER_OVERFLOW,
  PERIOD_TOO_SHORT,   // the pattern cannot run at this RPM: slot period below the minimum
  WRONG_CORE          // called from a core other than the one begin() ran on
};

// Position of the missing-tooth gap within a period
enum GapPosition {
  GAP_AT_END,
  GAP_AT_START
};

// Configuration for the generated crank signal (shared "Symmetric/Missing"
// POD). Retained as shared infrastructure: read by gCfg (the global base
// config in main.cpp) and by the DSL host-test POD block.
struct SignalConfig {
  uint32_t   rpm;        // 100..6000
  uint16_t   nTeeth;     // total teeth if no gaps (e.g., 60, 36)
  uint8_t    pMiss;      // number of gap periods per revolution
  uint8_t    nMiss;      // number of missing teeth per period
  GapPosition gapPos;    // START or END of period
  bool        gapLvl;    // gap level (false=LOW, true=HIGH)
};

// Health snapshot filled by IGenerator::healthPoll() (cycle 14, plan 14 D4/D5).
struct GenHealth {
  stall_detect::Event event;   // event produced by this poll
  bool     running;            // engine's running flag after the poll
  bool     stalled;            // a stall is active
  bool     recover_tried;      // this poll re-armed the timer
  bool     recover_ok;         // ...and every driver call returned ESP_OK
  uint32_t stall_count;        // stalls since boot; never reset
  uint32_t rpm_rejects;        // requests refused with PERIOD_TOO_SHORT since boot; never reset
  uint32_t rpm;                // RPM last programmed
  uint32_t age_ms;             // time since a poll last saw progress
  uint32_t limit_ms;           // limit in force
  uint64_t period_ticks;       // slot period in force
  uint64_t bound_ticks;        // slot bound behind the limit
  uint64_t count0, count1;     // raw counter read twice (Stalled and Persisting only, else 0)
  uint16_t edge;               // edge counter
};

// IGenerator — manager <-> backend contract (implementation_plan.md §3.2).
//
// Invariants:
//   - getEdgeCounter() returns a single naturally-aligned uint16_t and is
//     read without a critical section (Xtensa aligned 16-bit reads are
//     atomic against the ISR writer of the same word).
//   - setRpm() never reallocates or rebuilds buffers — it is the fast path
//     used by the sweep task at priority 2.
//   - apply() may rebuild buffers; callers must not invoke from ISR context.
//   - channel_mask bit positions: bit0=crank, bit1=cam1, bit2=cam2,
//     bit3=knock(reserved). The mask XORs the published byte before
//     bundle write — i.e. a set bit means "invert this channel".
struct IGenerator {
  virtual bool begin(int pin_crank, int pin_cam1 = -1, int pin_cam2 = -1) = 0;
  virtual bool apply(const PatternRef& ref, uint32_t rpm) = 0;
  virtual bool setRpm(uint32_t rpm) = 0;              // fast path — used in sweep
  virtual void setInverted(uint8_t channel_mask) = 0; // per-channel XOR
  virtual uint8_t getInverted() const = 0;
  virtual bool start() = 0;
  virtual bool stop() = 0;
  virtual uint16_t getEdgeCounter() const = 0;        // atomic read for waveform cursor

  virtual GenError lastError() const { return GenError::OK; }
  virtual bool isReady() const { return false; }
  // Engine's own running flag (cycle 14). Read without a lock; a backend
  // without one reports false.
  virtual bool isRunning() const { return false; }
  // Stall detector poll (cycle 14, task context). False: no detector, *out
  // untouched.
  virtual bool healthPoll(uint32_t /*now_us*/, GenHealth* /*out*/) { return false; }  // false: no detector

  // Result-returning forms (cycle 15, plan 15 D15). The reason belongs to this call and is
  // returned to this caller; it is not read back from the shared last-error word. The default
  // bodies serve engines that are used from one task only.
  virtual GenError applyR(const PatternRef& ref, uint32_t rpm) { return apply(ref, rpm) ? GenError::OK : lastError(); }
  virtual GenError setRpmR(uint32_t rpm)                       { return setRpm(rpm)     ? GenError::OK : lastError(); }
  virtual GenError startR()                                    { return start()         ? GenError::OK : lastError(); }
  virtual GenError stopR()                                     { return stop()          ? GenError::OK : lastError(); }

  // Cycle-timing accessors. Published by the byte-table backend on every
  // forward wrap of the active pattern. Consumers: the serial ISRCOST
  // progress check (cycle start) and the WiFi tel frame (cycle duration).
  // The stall detector does not use them: the backend's healthPoll() reads
  // its own fields directly. Naturally aligned 32-bit reads on Xtensa are atomic
  // against the ISR writer; no critical section required.
  //
  // Default implementations return 0: a backend that does not track cycle
  // timing reports "no cycle seen".
  virtual uint32_t getCycleStartUs() const { return 0; }
  virtual uint32_t getCycleDurationUs() const { return 0; }

  virtual ~IGenerator() = default;
};

// TableCkpGenerator — native byte-table backend (M1.1 + M2.1).
//
// Parent reference: implementation_plan.md §3.2 (IGenerator contract),
// §6 (Agent A hard rules), and milestones M1.1 (single-channel) + M2.1
// (three-channel widening). This class plays back a PatternRef byte
// table from .rodata, one slot per timer alarm, using the ESP-IDF
// GPTimer driver (40 MHz tick, 25 ns) and a dedic_gpio bundle for fast GPIO
// writes.
//
// Bundle width (set in begin()):
//   - cam1 == -1            → width 1 (crank only)
//   - cam1 ≥ 0, cam2 == -1  → width 2 (crank + cam1)
//   - cam1 ≥ 0, cam2 ≥ 0    → width 3 (crank + cam1 + cam2)
// The active bits in each byte are bit0=crank, bit1=cam1, bit2=cam2 —
// matching the Ardu-Stim byte-packing convention. Bit3 (knock) is
// reserved and never wired to a pin in this backend.
//
// Per-channel slot-alignment guarantee (M2.1 exit criterion):
//   Every cam edge lands on the exact crank slot specified by the
//   source byte (within one tick of the gptimer). All three channels
//   are written by a single dedic_gpio_bundle_write() call in the same
//   ISR statement, so there is zero inter-channel skew — the bundle is
//   atomic at the GPIO matrix level.
//
// Why GPTimer (not the Arduino esp32-hal-timer wrapper):
//   - Direct ESP-IDF API (driver/gptimer.h) gives us a deterministic ISR
//     callback signature with IRAM_ATTR, and a single-call setAlarmAction
//     for the sweep fast path.
//
// Period carried by the reload value (cycle 14, plan 14 D1):
//   The counter runs from R up to the fixed alarm count K
//   (slot_period::kAlarmTicks = 2^31) and the hardware reloads R at every
//   alarm, so the slot period is K - R + kReloadOverheadTicks ticks (the
//   reload adds 2 ticks on the S3, see SlotPeriod.h). K is written in begin() and
//   never changes; an RPM change writes the reload value only (task
//   context, gptimer_set_alarm_action) and takes effect at the next reload.
//   No alarm value is ever written below the running count. Every start
//   sets the counter to R first, never to 0.
//
// Timer formula equivalence vs Ardu-Stim (References/ardustim.ino:408):
//   AVR:  OCR1A = 8_000_000 / (rpm_scaler * rpm)
//         where rpm_scaler = slot_count / 120, and the AVR timer prescaler
//         yields OCR1A counts in units of (1 / 8 MHz) seconds == 0.125 us.
//   ESP32 at a 40 MHz tick (25 ns, APB 80 MHz / prescale 2): alarm minus
//   reload is the slot period in timer ticks, with RPM interpreted as a UNIVERSAL
//   CRANK RPM across both 360 and 720 spans. The formula (round to nearest,
//   floored at 1 us = 40 ticks, 64-bit integer maths) is defined ONCE, in
//   SlotPeriod.h (slot_period::ticksPerSlot); this class only calls it.
//   The period is proportional to table_degrees / (rpm * slot_count). For a
//   360-degree table one revolution = one engine cycle. For a 720-degree
//   table the span is two crank revolutions, so the period carries the
//   720/360 = 2 factor: the full table takes 2× wall-clock per crank-rev →
//   the cam (½ crank) runs at half rate, which is physically correct. An
//   unscaled period was WRONG for 720 tables (it doubled the crank rate,
//   e.g. 800 RPM read as 1600 on CKP+CMP patterns); the table_degrees
//   scaling fixes that. table_degrees is stored in _table_degrees (set in
//   apply() from PatternRef.degrees).
//
// ISR hard contract (per §6 Agent A — ≤ 5 statements of real work):
//   1) byte = table[edge] XOR invert_mask        (load + XOR fused)
//   2) dedic_gpio_bundle_write(bundle, mask, byte)
//   3) advance+wrap branch: forward path increments and wraps to 0 (and
//      publishes cycleDuration/cycleStart on wrap); reverse path decrements
//      and wraps to slot_count-1. Counted as one selection-statement.
//   4) commit advanced counter back to _edge_counter
//   5) return false
//
// Memory layout:
//   - _table:        const uint8_t* — points into .rodata. Read in ISR.
//   - _slot_count:   uint16_t       — wrap limit. Read in ISR.
//   - _bundle_width: uint8_t        — 1/2/3, sets _bundle_mask = (1<<w)-1.
//   - _bundle_mask:  uint8_t        — pre-computed (1u << width) - 1.
//                    Used as both the bundle write mask AND the byte
//                    output mask, so bits beyond the active channels
//                    are dropped automatically.
//   - _invert_mask:  volatile uint8_t — set from setInverted(), XOR'd in ISR.
//                    bit0=crank, bit1=cam1, bit2=cam2, bit3=knock(rsvd).
//   - _reverse:      volatile bool — when true, ISR decrements edge counter.
//                    Free feature per §8 risk #4. UI hooks land in M2.3.
//   - _edge_counter: volatile uint16_t — naturally aligned, single-word
//                    atomic on Xtensa, read lock-free via getEdgeCounter().
//   - _cycle_start_us, _cycle_duration_us: volatile uint32_t — published
//                    on forward wrap; read by the stall detector and the
//                    WiFi tel frame.
//
// Locking (cycle 14, plan 14 D2/I16): apply(), setRpm(), start(), stop(),
// healthPoll() and debugFreezeTimer() run under one FreeRTOS mutex (_lock, priority inheritance), entered
// through enter(): no lock is taken before begin() created it and
// succeeded, and a call from a core other than begin()'s returns false
// with WRONG_CORE. The ISR never takes the lock. Single-word accessors
// stay lock-free. Nothing prints while the lock is held.

#pragma once

#include <stdint.h>

#include "CkpGenerator.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// ESP-IDF gptimer / dedic_gpio types are typedefs of anonymous structs in the
// SDK, so they cannot be forward-declared. Pull the driver headers in here.
#include "driver/gptimer.h"
#include "driver/dedic_gpio.h"

namespace ports { struct ILog; }  // ports/ILog.h; only a pointer is passed here
namespace ports { struct IClock; }  // ports/IClock.h; only a pointer is passed here

class TableCkpGenerator : public IGenerator {
public:
  TableCkpGenerator();
  ~TableCkpGenerator() override;

  // IGenerator
  bool      begin(int pin_crank, int pin_cam1 = -1, int pin_cam2 = -1) override;
  bool      apply(const PatternRef& ref, uint32_t rpm) override;
  bool      setRpm(uint32_t rpm) override;
  void      setInverted(uint8_t channel_mask) override;
  uint8_t   getInverted() const override;
  bool      start() override;
  bool      stop() override;
  uint16_t  getEdgeCounter() const override;
  GenError  lastError() const override { return _last_error; }
  bool      isReady() const override { return _initialized && _table != nullptr && _slot_count > 0; }
  // Engine's running flag; no lock (single byte, written under _lock).
  bool      isRunning() const override { return _running; }
  // Stall detector (cycle 14, plan 14 D4/D5). Task context; call
  // periodically. Fills *out and returns true; false when enter() refuses.
  // On a new stall it re-arms the timer once (stall_detect::kAutoRecover).
  bool      healthPoll(uint32_t now_us, GenHealth* out) override;

  // Result-returning forms (cycle 15, plan 15 D15). The reason is decided while _lock is held,
  // or is the refusal handed back by enter(); a success returns OK, a failure never does. The
  // bool forms above run the same bodies. _last_error is still written where it always was.
  GenError  applyR(const PatternRef& ref, uint32_t rpm) override;
  GenError  setRpmR(uint32_t rpm) override;
  GenError  startR() override;
  GenError  stopR() override;

  // Log sink for every [gen] line of this class (cycle 15, plan 15 D13). Static: the sink is
  // a file-scope pointer in TableCkpGenerator.cpp, not a member (I1). Set it once, before
  // begin(), from the task that runs setup(). nullptr (the default) drops the text.
  static void setLog(ports::ILog* log);
  // Clock of apply() (cycle 16): static, a file-scope pointer like the log sink; set it before
  // begin(). nullptr (the default): apply() stores 0 as the cycle start.
  static void setClock(ports::IClock* clock);

  // Bench fault injection (plan 14 D6, serial STALLTEST only). Stops the
  // hardware timer behind the engine and leaves _running true (the stated
  // exception of I5). Ways out: the automatic re-arm, start() (re-arms while
  // a stall is active) or stop(). False when not running or enter() refuses.
  bool      debugFreezeTimer();

  // Cycle accessors (serial ISRCOST progress check, WiFi tel frame; the
  // stall detector reads _cycle_start_us directly). Naturally aligned
  // 32-bit reads on Xtensa are atomic against the ISR writer — no critical
  // section required. Overrides the IGenerator default (which returns 0
  // for a backend that does not track cycle timing).
  uint32_t  getCycleStartUs() const override;
  uint32_t  getCycleDurationUs() const override;

  // Reverse rotation (§8 risk #4). When true, the ISR walks the table
  // backwards (wrapping at 0 → slot_count-1). UI hookup lands in M2.3.
  // Safe to flip at runtime — single-byte volatile store, no ISR re-arm
  // needed.
  void      setReverse(bool reverse);
  bool      getReverse() const;

private:
  // ISR callback registered with gptimer. MUST stay in IRAM and respect
  // the ≤ 5-statement rule.
  static bool IRAM_ATTR onAlarm(gptimer_handle_t timer,
                                const gptimer_alarm_event_data_t* edata,
                                void* user_ctx);

  // Lock entry (I16). True: _lock is held and the caller must leave().
  // False: nothing was locked; _last_error says why (NOT_INITIALIZED or
  // WRONG_CORE), and so does *why when `why` is not nullptr (plan 15 D15).
  bool      enter(GenError* why);
  void      leave();

  // Helpers below require _lock held and print nothing (I7).
  // Writes the reload value for `ticks` (alarm count stays K). Refuses a
  // period that slot_period::periodAllowed() rejects. On success records
  // _period_ticks and widens _window_max_ticks.
  bool      programPeriod(uint64_t ticks);
  // Stop, program K / R(_period_ticks), set the counter to R, start. Every
  // driver result is checked. Refuses when _period_ticks is not allowed
  // (it is 0 until the first successful apply()).
  bool      armTimer();
  // Defined fail-stop: timer stopped, _running = false, outputs low.
  void      failStop();

  // --- Configuration ---
  int       _pin_crank;
  int       _pin_cam1;
  int       _pin_cam2;

  // Bundle layout: 1, 2, or 3 channels (crank, +cam1, +cam2).
  uint8_t   _bundle_width;
  uint8_t   _bundle_mask;        // (1u << _bundle_width) - 1

  // --- Active pattern ---
  // _table is published from apply(); ISR reads it. apply() stops the
  // timer (and checks that the stop succeeded) before _table is swapped,
  // so the pointer/slot_count pair stays consistent for ISR readers.
  const uint8_t* _table;
  uint16_t       _slot_count;
  // Degree span of the active table (360 or 720). Set in apply() from
  // PatternRef.degrees (clamped to 360 for any non-720 value) and read by
  // setRpm() so the period scales by crank-degrees — keeping RPM a
  // universal CRANK RPM across 360 and 720 patterns. See header timing note.
  uint16_t       _table_degrees;

  // --- Runtime state ---
  volatile uint16_t _edge_counter;
  volatile uint8_t  _invert_mask;
  volatile bool     _reverse;
  volatile uint32_t _cycle_start_us;
  volatile uint32_t _cycle_duration_us;

  // --- Cached RPM (for setRpm reentry validation) ---
  uint32_t _last_rpm;

  // --- ESP-IDF handles (opaque in the header) ---
  gptimer_handle_t           _timer;
  dedic_gpio_bundle_handle_t _bundle;

  bool _running;
  bool _initialized;

  mutable GenError _last_error = GenError::OK;

  uint8_t* _playback_buffer = nullptr;
  static constexpr size_t kPlaybackBufferBytes = 24 * 1024;  // tune via banner in .cpp

  // --- Cycle 14 state. Declared after every existing member so that no
  //     offset read by the ISR moves (I1). None of it is read by the ISR. ---
  SemaphoreHandle_t _lock = nullptr;      // created by the first statement of begin()
  StaticSemaphore_t _lock_buf;            // storage for _lock (static allocation)
  BaseType_t        _home_core = -1;      // core begin() ran on; the ISR must be on it
  uint64_t          _period_ticks = 0;    // slot period in force; 0 until the first apply()
  uint64_t          _window_max_ticks = 0;// largest period programmed in the detector window
  bool              _rearm_flag = false;  // set by apply()/start(); consumed by the detector
  uint32_t          _reject_count = 0;    // PERIOD_TOO_SHORT refusals since boot; never reset
  stall_detect::State _stall;             // stall detector state (healthPoll only)
  uint32_t          _stall_count = 0;     // stalls since boot; never reset
};

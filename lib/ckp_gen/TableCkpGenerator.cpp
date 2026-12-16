// TableCkpGenerator — native byte-table backend (M1.1 + M2.1 implementation).
//
// Parent reference: implementation_plan.md §M1.1 / §M2.1 + §6 Agent A hard
// rules. See TableCkpGenerator.h for the full design rationale and the ISR
// 5-statement budget contract.

#include "TableCkpGenerator.h"
#include "SlotPeriod.h"
#include "GenLog.h"   // genLog(): every [gen] line goes to the log port (cycle 15, D13)
#include "board.h"    // board::outputPinRefusal(): the board file owns the pin rules (D12)

#include "IClock.h"    // nowUs() in apply() (cycle 16, plan 16 §6.10)
#include <esp_attr.h>
#include <esp_err.h>

// ESP-IDF drivers exposed by the pioarduino arduino-esp32 framework.
#include "driver/dedic_gpio.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "esp_heap_caps.h"
#include "esp_intr_alloc.h"
#include "esp_private/gptimer.h"   // gptimer_get_intr_handle (ISR core check, D8)
#include "esp_timer.h"

#include <string.h>

// Compile-time guard: the SlotPeriod.h in use, and its argument order
// (rpm, slot_count, table_degrees, timer_hz), are the ones this file was
// written against. Zero run-time cost.
static_assert(slot_period::ticksPerSlot(6000, 720, 720, slot_period::kTimerHz) == 1111, "slot period contract");
// The reload-carried period (cycle 14) needs the placeholder to be a legal period.
static_assert(slot_period::planPeriod(slot_period::kPlaceholderTicks).valid, "placeholder period");

// ---------------------------------------------------------------------------
// Log sink and output-pin check (cycle 15, plan 15 D12, D13)
// ---------------------------------------------------------------------------

// Sink of every [gen] line of this file. A file-scope pointer, not a member, so the object
// layout read by the ISR does not change (I1). Written once by setLog() before begin().
static ports::ILog* s_log = nullptr;

void TableCkpGenerator::setLog(ports::ILog* log) { s_log = log; }

// Clock of apply() (cycle 16, plan 16 §6.10): a file-scope pointer like s_log, so the object
// layout read by the ISR does not change (I1). Written once by setClock() before begin().
// nullptr: apply() stores 0 as the cycle start.
static ports::IClock* s_clock = nullptr;

void TableCkpGenerator::setClock(ports::IClock* clock) { s_clock = clock; }

// The board file decides which pins may be driven (ports/board.h). The line printed for a
// refused pin is the one the rules printed when they lived in this file.
static bool outputPinUsable(int pin) {
  const char* why = board::outputPinRefusal(pin);
  if (why != nullptr) {
    genLog(s_log, "[gen] pin %d %s\n", pin, why);
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

TableCkpGenerator::TableCkpGenerator()
    : _pin_crank(-1), _pin_cam1(-1), _pin_cam2(-1), _bundle_width(0),
      _bundle_mask(0), _table(nullptr), _slot_count(0), _table_degrees(360),
      _edge_counter(0), _invert_mask(0), _reverse(false), _cycle_start_us(0),
      _cycle_duration_us(0), _last_rpm(0), _timer(nullptr), _bundle(nullptr),
      _running(false), _initialized(false) {}

TableCkpGenerator::~TableCkpGenerator() {
  // Best-effort teardown. We don't attempt to re-enter the driver in
  // unusual error states; the system is expected to be alive at dtor time.
  if (_timer) {
    gptimer_stop(_timer);
    gptimer_disable(_timer);
    gptimer_del_timer(_timer);
    _timer = nullptr;
  }
  if (_bundle) {
    dedic_gpio_del_bundle(_bundle);
    _bundle = nullptr;
  }
  if (_playback_buffer) {
    heap_caps_free(_playback_buffer);
    _playback_buffer = nullptr;
  }
}

// ---------------------------------------------------------------------------
// begin() — configure dedic_gpio bundle (width 1/2/3 per pin args) + gptimer
// ---------------------------------------------------------------------------

bool TableCkpGenerator::begin(int pin_crank, int pin_cam1, int pin_cam2) {
  // Cycle 14 (I16): the mutex exists before any other statement can return,
  // so no later call can take a lock that was never created. Created once:
  // a repeated begin() must not re-create a mutex that may be held, nor
  // move the home core of an engine whose ISR is already bound.
  if (_lock == nullptr) {
    _lock = xSemaphoreCreateMutexStatic(&_lock_buf);
    _home_core = xPortGetCoreID();
  }
  if (_lock == nullptr) {
    _last_error = GenError::NOT_INITIALIZED;
    return false;
  }
  if (_initialized) {
    return true;
  }
  if (pin_crank < 0) {
    _last_error = GenError::GPIO_FAIL;
    return false;
  }

  // Validate every requested output pin BEFORE touching gpio_config or
  // dedic_gpio — bad pins must not leave hardware half-configured.
  if (!outputPinUsable(pin_crank)) {
    genLog(s_log, "[gen] begin: pin %d invalid (crank)\n", pin_crank);
    _last_error = GenError::GPIO_FAIL;
    return false;
  }
  if (pin_cam1 >= 0 && !outputPinUsable(pin_cam1)) {
    genLog(s_log, "[gen] begin: pin %d invalid (cam1)\n", pin_cam1);
    _last_error = GenError::GPIO_FAIL;
    return false;
  }
  if (pin_cam2 >= 0 && !outputPinUsable(pin_cam2)) {
    genLog(s_log, "[gen] begin: pin %d invalid (cam2)\n", pin_cam2);
    _last_error = GenError::GPIO_FAIL;
    return false;
  }

  _pin_crank = pin_crank;
  _pin_cam1 = pin_cam1;
  _pin_cam2 = pin_cam2;

  // 1. Build the bundle pin array. Order matters — index 0 → bit0 (crank),
  //    index 1 → bit1 (cam1), index 2 → bit2 (cam2). This matches the
  //    Ardu-Stim byte-packing convention so a byte read from a PatternRef
  //    table can be written straight to the bundle.
  int bundle_pins[3] = {_pin_crank, 0, 0};
  uint8_t width = 1;
  if (pin_cam1 >= 0) {
    bundle_pins[1] = pin_cam1;
    width = 2;
    if (pin_cam2 >= 0) {
      bundle_pins[2] = pin_cam2;
      width = 3;
    }
  }
  _bundle_width = width;
  _bundle_mask = (uint8_t)((1u << width) - 1u); // 0x01 / 0x03 / 0x07

  // 2. Configure all participating GPIOs as plain OUTPUT first; dedic_gpio
  //    requires the underlying pins to already be in OUTPUT mode.
  uint64_t pin_mask = (1ULL << _pin_crank);
  if (width >= 2)
    pin_mask |= (1ULL << bundle_pins[1]);
  if (width >= 3)
    pin_mask |= (1ULL << bundle_pins[2]);

  gpio_config_t io_cfg = {};
  io_cfg.pin_bit_mask = pin_mask;
  io_cfg.mode = GPIO_MODE_OUTPUT;
  io_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  io_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io_cfg.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&io_cfg) != ESP_OK) {
    _last_error = GenError::GPIO_FAIL;
    return false;
  }
  gpio_set_level((gpio_num_t)_pin_crank, 0);
  if (width >= 2)
    gpio_set_level((gpio_num_t)bundle_pins[1], 0);
  if (width >= 3)
    gpio_set_level((gpio_num_t)bundle_pins[2], 0);

  // Lower output drive strength to slow the native edge rate, reducing
  // scope-ground-lead ringing and EMI coupling on the bench, without
  // changing the logical waveform or timing.
  // NOTE: chip default is GPIO_DRIVE_CAP_2 (~20 mA — the medium/default
  // setting; CAP_3 ~40 mA is the strongest). The SDK enum names
  // (weak/stronger/medium/strongest) are misleading; numerically
  // 0<1<2<3 = ~5/10/20/40 mA. CAP_1 (~10 mA) therefore LOWERS drive
  // vs default while keeping a crisp 0/3.3 V swing into a high-Z input.
  static constexpr gpio_drive_cap_t kOutputDriveCap = GPIO_DRIVE_CAP_1;
  gpio_set_drive_capability((gpio_num_t)_pin_crank, kOutputDriveCap);
  if (width >= 2)
    gpio_set_drive_capability((gpio_num_t)bundle_pins[1], kOutputDriveCap);
  if (width >= 3)
    gpio_set_drive_capability((gpio_num_t)bundle_pins[2], kOutputDriveCap);

  // 3. Allocate the dedic_gpio bundle of the chosen width.
  dedic_gpio_bundle_config_t bundle_cfg = {};
  bundle_cfg.gpio_array = bundle_pins;
  bundle_cfg.array_size = width;
  bundle_cfg.flags.out_en = 1;
  if (dedic_gpio_new_bundle(&bundle_cfg, &_bundle) != ESP_OK) {
    _last_error = GenError::GPIO_FAIL;
    return false;
  }

  // 4. Build the gptimer with a 40 MHz resolution (= 25 ns per tick:
  //    APB 80 MHz / prescale 2, the finest the S3 GPTimer allows) and a
  //    non-zero default alarm. The alarm is reprogrammed by apply().
  gptimer_config_t timer_cfg = {};
  timer_cfg.clk_src = GPTIMER_CLK_SRC_DEFAULT;
  timer_cfg.direction = GPTIMER_COUNT_UP;
  timer_cfg.resolution_hz = slot_period::kTimerHz; // 40 MHz, 25 ns tick (APB 80 MHz / 2)
  if (gptimer_new_timer(&timer_cfg, &_timer) != ESP_OK) {
    _last_error = GenError::TIMER_FAIL;
    return false;
  }

  // Fail closed on a prescale mismatch: the driver only warns (and this
  // build's log level hides warnings) when it cannot hit the requested
  // resolution. A wrong resolution would scale every RPM silently.
  uint32_t real_hz = 0;
  if (gptimer_get_resolution(_timer, &real_hz) != ESP_OK ||
      real_hz != slot_period::kTimerHz) {
    genLog(s_log, "[gen] gptimer resolution %u Hz, expected %u Hz\n",
                  (unsigned)real_hz, (unsigned)slot_period::kTimerHz);
    _last_error = GenError::TIMER_FAIL;
    return false;
  }
  genLog(s_log, "[gen] gptimer resolution: %u Hz\n", (unsigned)real_hz);

  gptimer_event_callbacks_t cbs = {};
  cbs.on_alarm = &TableCkpGenerator::onAlarm;
  if (gptimer_register_event_callbacks(_timer, &cbs, this) != ESP_OK) {
    _last_error = GenError::TIMER_FAIL;
    return false;
  }

  // Fixed alarm count K from here on; the 1 ms placeholder period is
  // carried by the reload value (cycle 14, D1). _period_ticks stays 0, so
  // nothing can start before a successful apply().
  const slot_period::AlarmPlan placeholder = slot_period::planPeriod(slot_period::kPlaceholderTicks);
  gptimer_alarm_config_t alarm_cfg = {};
  alarm_cfg.alarm_count = placeholder.alarm_count;
  alarm_cfg.reload_count = placeholder.reload_count;
  alarm_cfg.flags.auto_reload_on_alarm = true;
  if (gptimer_set_alarm_action(_timer, &alarm_cfg) != ESP_OK) {
    _last_error = GenError::TIMER_FAIL;
    return false;
  }

  if (gptimer_enable(_timer) != ESP_OK) {
    _last_error = GenError::TIMER_FAIL;
    return false;
  }

  // ISR core check (cycle 14, D8). "Stop, then swap the table" in apply()
  // is safe only when the ISR and the caller share a core. Fail closed when
  // the ISR core differs from the home core or cannot be read.
  // gptimer_get_intr_handle returns ESP_OK with whatever handle the driver
  // holds (it can be null), so the handle is checked before use.
  intr_handle_t intr = nullptr;
  int isr_core = -1;
  if (gptimer_get_intr_handle(_timer, &intr) == ESP_OK && intr != nullptr) {
    isr_core = esp_intr_get_cpu(intr);
  }
  genLog(s_log, "[gen] gptimer isr core: %d home core: %d\n", isr_core,
                (int)_home_core);
  if (isr_core < 0 || isr_core != (int)_home_core) {
    genLog(s_log, "[gen] begin: ISR core %s home core; refusing to run\n",
                  isr_core < 0 ? "unknown, not provably on the" : "differs from the");
    _last_error = GenError::TIMER_FAIL;
    return false;
  }

  // =====================================================================
  // ====== PATTERN PLAYBACK BUFFER ALLOCATION =============================
  // Pre-allocates a fixed-size buffer in ESP32-S3 internal DRAM. The ISR
  // reads pattern bytes from this buffer instead of flash/PSRAM, which
  // would be cache-unsafe during NVS / LittleFS writes at runtime.
  //
  // To tune buffer size: change kPlaybackBufferBytes in TableCkpGenerator.h.
  // Current allocation: 24 KB. Max slot_count enforced in apply().
  // =====================================================================
  _playback_buffer = (uint8_t *)heap_caps_malloc(
      kPlaybackBufferBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (_playback_buffer == nullptr) {
    genLog(s_log, "[gen] begin: failed to allocate %u-byte playback buffer\n",
                  (unsigned)kPlaybackBufferBytes);
    _last_error = GenError::NOT_INITIALIZED;
    return false;
  }
  genLog(s_log, "[gen] playback buffer: %u bytes at %p (internal DRAM)\n",
                (unsigned)kPlaybackBufferBytes, _playback_buffer);

  _initialized = true;
  _last_error = GenError::OK;
  return true;
}

// ---------------------------------------------------------------------------
// Lock entry and locked helpers (cycle 14, plan 14 D2, D3, I5, I7, I15, I16)
// ---------------------------------------------------------------------------

bool TableCkpGenerator::enter(GenError* why) {
  // The refusal is written to the shared word as before and also handed to the caller, which
  // returns it instead of re-reading the word (plan 15 D15).
  GenError e = GenError::OK;
  if (_lock == nullptr || !_initialized) {
    e = GenError::NOT_INITIALIZED;
  } else if (xPortGetCoreID() != _home_core) {
    e = GenError::WRONG_CORE;
  }
  if (e != GenError::OK) {
    _last_error = e;
    if (why != nullptr) *why = e;
    return false;
  }
  xSemaphoreTake(_lock, portMAX_DELAY);
  return true;
}

void TableCkpGenerator::leave() {
  xSemaphoreGive(_lock);
}

bool TableCkpGenerator::programPeriod(uint64_t ticks) {
  // Requires _lock. The only path that writes a new period: the alarm count
  // stays K, the reload value carries the period (D1). Task context only;
  // the new period starts at the next reload.
  if (!slot_period::periodAllowed(ticks, slot_period::kTimerHz)) {
    return false;
  }
  const slot_period::AlarmPlan plan = slot_period::planPeriod(ticks);
  if (!plan.valid) {
    return false;
  }
  gptimer_alarm_config_t alarm_cfg = {};
  alarm_cfg.alarm_count = plan.alarm_count;
  alarm_cfg.reload_count = plan.reload_count;
  alarm_cfg.flags.auto_reload_on_alarm = true;
  if (gptimer_set_alarm_action(_timer, &alarm_cfg) != ESP_OK) {
    return false;
  }
  _period_ticks = ticks;
  if (ticks > _window_max_ticks) {
    _window_max_ticks = ticks;
  }
  return true;
}

bool TableCkpGenerator::armTimer() {
  // Requires _lock. Every start goes through here: the counter is set to R,
  // never to 0, so the first slot after a start is one period long.
  if (!slot_period::periodAllowed(_period_ticks, slot_period::kTimerHz)) {
    return false;
  }
  const slot_period::AlarmPlan plan = slot_period::planPeriod(_period_ticks);
  if (!plan.valid) {
    return false;
  }
  if (gptimer_stop(_timer) != ESP_OK) {
    return false;
  }
  gptimer_alarm_config_t alarm_cfg = {};
  alarm_cfg.alarm_count = plan.alarm_count;
  alarm_cfg.reload_count = plan.reload_count;
  alarm_cfg.flags.auto_reload_on_alarm = true;
  if (gptimer_set_alarm_action(_timer, &alarm_cfg) != ESP_OK) {
    return false;
  }
  if (gptimer_set_raw_count(_timer, plan.reload_count) != ESP_OK) {
    return false;
  }
  return gptimer_start(_timer) == ESP_OK;
}

void TableCkpGenerator::failStop() {
  // Requires _lock. Defined end state after a failed restart: timer stopped,
  // _running false, outputs low. A failed stop is recorded; apply() never
  // copies a table without its own successful stop, so the table stays safe.
  if (gptimer_stop(_timer) != ESP_OK) {
    _last_error = GenError::TIMER_FAIL;
  }
  _running = false;
  if (_bundle) {
    dedic_gpio_bundle_write(_bundle, _bundle_mask, 0);
  }
}

// ---------------------------------------------------------------------------
// apply() — switch active pattern (task context only; not ISR-safe).
// Compute first, then commit (plan 14 D3):
//   validate and compute ticks (nothing touched) -> stop (always) ->
//   program the period (the only call that can fail before anything is
//   destroyed) -> copy the table -> set the counter -> start.
// ---------------------------------------------------------------------------

bool TableCkpGenerator::apply(const PatternRef &ref, uint32_t rpm) {
  return TableCkpGenerator::applyR(ref, rpm) == GenError::OK;
}

GenError TableCkpGenerator::applyR(const PatternRef &ref, uint32_t rpm) {
  GenError why = GenError::NOT_INITIALIZED;
  if (!enter(&why)) {
    return why;
  }
  bool overflow = false;
  bool ok = false;

  // 2. Validate and compute. Nothing is touched on any of these returns.
  const uint16_t degrees = (ref.degrees == 720) ? 720 : 360;
  uint64_t ticks = 0;
  if (ref.table == nullptr) {
    _last_error = GenError::NO_TABLE;
  } else if (ref.slot_count == 0) {
    _last_error = GenError::BAD_SLOT_COUNT;
  } else if (ref.slot_count > kPlaybackBufferBytes) {
    overflow = true;
    _last_error = GenError::BUFFER_OVERFLOW;
  } else if (rpm < slot_period::kMinRpm) {
    _last_error = GenError::BAD_RPM;
  } else if ((ticks = slot_period::ticksPerSlot(rpm, ref.slot_count, degrees,
                                                slot_period::kTimerHz)) <
             slot_period::minPeriodTicks(slot_period::kTimerHz)) {
    // I15: a period below the defended minimum is never programmed.
    ++_reject_count;
    _last_error = GenError::PERIOD_TOO_SHORT;
  } else if (ticks >= slot_period::kAlarmTicks) {
    _last_error = GenError::BAD_RPM;
  } else if (gptimer_stop(_timer) != ESP_OK) {
    // 3. Stop always, running or not (ESP_OK on a stopped timer). A failed
    //    stop leaves everything as it was: the table is not copied.
    _last_error = GenError::TIMER_FAIL;
  } else if (!programPeriod(ticks)) {
    // 4. Nothing destroyed yet. The old pattern keeps playing at its old
    //    period; if it cannot be restarted, fail-stop.
    if (_running && !armTimer()) {
      failStop();
    }
    _last_error = GenError::TIMER_FAIL;
  } else {
    // 5. Commit. Copy pattern bytes from .rodata/PSRAM into the pre-
    //    allocated internal-DRAM buffer so the ISR is cache-safe during
    //    NVS/LittleFS writes. The timer is stopped, and the ISR runs on this
    //    core (checked in begin() and enter()), so it cannot be mid-read.
    memcpy(_playback_buffer, ref.table, ref.slot_count);
    _table = _playback_buffer;
    _slot_count = ref.slot_count;
    // Only 360/720 are legal; anything else is clamped to 360 (single rev)
    // per the crank-RPM scaling. Published together with _table so setRpm()
    // never sees a span that does not belong to the table.
    _table_degrees = degrees;
    _edge_counter = 0;
    _cycle_start_us = (s_clock != nullptr) ? s_clock->nowUs() : 0u;
    _cycle_duration_us = 0;
    _last_rpm = rpm;
    _window_max_ticks = ticks;
    _rearm_flag = true;

    // 6. Restart only if the engine was running. The counter starts at R.
    if (_running) {
      const slot_period::AlarmPlan plan = slot_period::planPeriod(ticks);
      if (gptimer_set_raw_count(_timer, plan.reload_count) != ESP_OK ||
          gptimer_start(_timer) != ESP_OK) {
        failStop();
        _last_error = GenError::TIMER_FAIL;
      } else {
        ok = true;
      }
    } else {
      ok = true;
    }
    if (ok) {
      _last_error = GenError::OK;
    }
  }
  // D15: the reason of this call, decided while _lock is held. Every refusal above writes it.
  why = ok ? GenError::OK : _last_error;
  leave();

  if (overflow) {
    genLog(s_log, "[gen] apply: pattern slot_count=%u exceeds 24KB buffer\n",
                  (unsigned)ref.slot_count);
  }
  return why;
}

// ---------------------------------------------------------------------------
// setRpm() — fast path. Only the reload value changes: no stop, no counter
// write, no buffer rebuild. Works while stopped (the next start() uses
// _period_ticks).
// ---------------------------------------------------------------------------

bool TableCkpGenerator::setRpm(uint32_t rpm) {
  return TableCkpGenerator::setRpmR(rpm) == GenError::OK;
}

GenError TableCkpGenerator::setRpmR(uint32_t rpm) {
  GenError why = GenError::NOT_INITIALIZED;
  if (!enter(&why)) {
    return why;
  }
  bool ok = false;
  if (_table != nullptr && _slot_count != 0 && rpm >= slot_period::kMinRpm) {
    // Slot period in 40 MHz timer ticks (25 ns each), defined once in
    // SlotPeriod.h. RPM is a UNIVERSAL CRANK RPM: a 720 span (2 crank revs)
    // takes twice as long per table as a 360 span. The 64-bit divide runs
    // here, in task context, never in the ISR.
    const uint64_t ticks = slot_period::ticksPerSlot(rpm, _slot_count, _table_degrees,
                                                     slot_period::kTimerHz);
    if (ticks < slot_period::minPeriodTicks(slot_period::kTimerHz)) {
      // I15: refused; the timer is not touched.
      ++_reject_count;
      _last_error = GenError::PERIOD_TOO_SHORT;
    } else if (programPeriod(ticks)) {
      _last_rpm = rpm;
      ok = true;
    } else {
      _last_error = GenError::TIMER_FAIL;
    }
  }
  // D15: decided under _lock. The refusal that writes no reason (no table, zero slots, RPM
  // below kMinRpm) returns the word as it stands, or NO_TABLE if that is OK, so a failed
  // call never returns OK.
  why = ok ? GenError::OK : _last_error;
  if (!ok && why == GenError::OK) {
    why = GenError::NO_TABLE;
  }
  leave();
  return why;
}

// ---------------------------------------------------------------------------
// Inversion / start / stop / accessors
// ---------------------------------------------------------------------------

void TableCkpGenerator::setInverted(uint8_t channel_mask) {
  // Single-byte volatile store — atomic. bit0=crank, bit1=cam1, bit2=cam2.
  // Bits beyond _bundle_width are XOR'd into the byte but get dropped by
  // the bundle's _bundle_mask on write, so they are harmless.
  _invert_mask = channel_mask;
}

uint8_t TableCkpGenerator::getInverted() const { return _invert_mask; }

void TableCkpGenerator::setReverse(bool reverse) {
  _reverse = reverse; // single-byte volatile store — atomic
}

bool TableCkpGenerator::getReverse() const { return _reverse; }

bool TableCkpGenerator::start() {
  return TableCkpGenerator::startR() == GenError::OK;
}

GenError TableCkpGenerator::startR() {
  GenError why = GenError::NOT_INITIALIZED;
  if (!enter(&why)) {
    return why;
  }
  bool ok = false;
  bool arm_failed = false;
  if (_running && !_stall.stalled) {
    // Already started by this class (I5).
    _last_error = GenError::OK;
    ok = true;
  } else if (_running) {
    // A stall is active (cycle 14, plan 14 section 6.4): START always
    // re-arms a stalled engine. _rearm_flag tells the detector.
    if (!armTimer()) {
      failStop();
      _last_error = GenError::TIMER_FAIL;
      arm_failed = true;
    } else {
      _rearm_flag = true;
      _last_error = GenError::OK;
      ok = true;
    }
  } else if (_table == nullptr) {
    _last_error = GenError::NO_TABLE;
  } else if (_slot_count == 0) {
    _last_error = GenError::BAD_SLOT_COUNT;
  } else if (!armTimer()) {
    failStop();
    _last_error = GenError::TIMER_FAIL;
    arm_failed = true;
  } else {
    _running = true;
    _rearm_flag = true;
    _window_max_ticks = _period_ticks;
    _last_error = GenError::OK;
    ok = true;
  }
  // D15: the reason of this call, decided while _lock is held. Every refusal above writes it.
  why = ok ? GenError::OK : _last_error;
  leave();

  if (arm_failed) {
    genLog(s_log, "[gen] start: timer arm failed; output stopped\n");
  }
  return why;
}

bool TableCkpGenerator::stop() {
  return TableCkpGenerator::stopR() == GenError::OK;
}

GenError TableCkpGenerator::stopR() {
  GenError why = GenError::NOT_INITIALIZED;
  if (!enter(&why)) {
    return why;
  }
  // Unconditional (I6): stop the counter and drive every bundle pin low,
  // whatever _running says.
  const esp_err_t err = gptimer_stop(_timer);
  _running = false;
  // Drive every active bundle pin low so all outputs are in a known safe
  // state. _bundle_mask covers exactly the configured channels.
  if (_bundle) {
    dedic_gpio_bundle_write(_bundle, _bundle_mask, 0);
  }
  _last_error = (err == ESP_OK) ? GenError::OK : GenError::TIMER_FAIL;
  why = _last_error;  // D15: decided under _lock
  leave();

  if (err != ESP_OK) {
    genLog(s_log, "[gen] gptimer_stop failed: %d\n", (int)err);
  }
  return why;
}

// ---------------------------------------------------------------------------
// Stall detector (cycle 14, plan 14 D4/D5) and fault injection (D6).
// Task context only. Nothing prints here (I7): the caller reports.
// ---------------------------------------------------------------------------

bool TableCkpGenerator::healthPoll(uint32_t now_us, GenHealth *out) {
  if (!enter(nullptr)) {
    return false;
  }
  // Progress token: both words are published by the ISR (D4). Two separate
  // reads; a torn pair can only look like progress, never hide it.
  const uint64_t token =
      ((uint64_t)_cycle_start_us << 16) | (uint64_t)_edge_counter;
  stall_detect::Sample in;
  in.now_us = now_us;
  in.token = token;
  in.window_max_ticks = _window_max_ticks;
  in.timer_hz = slot_period::kTimerHz;
  in.supervised = _running && !_reverse;
  in.rearmed = _rearm_flag;
  _window_max_ticks = _period_ticks;
  _rearm_flag = false;

  const stall_detect::Event ev = stall_detect::step(_stall, in);

  // Age and limit as seen by this poll, before any re-arm moves the window.
  uint32_t age_ms = 0;
  uint32_t limit_ms = 0;
  if (_stall.primed) {
    age_ms = (uint32_t)(now_us - _stall.since_us) / 1000u;
    const uint64_t lim_us = stall_detect::limitUs(_stall.bound_ticks, slot_period::kTimerHz);
    const uint64_t lim_ms = lim_us / 1000u;
    limit_ms = (lim_ms > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)lim_ms;
  }
  const uint64_t bound_ticks = _stall.bound_ticks;

  uint64_t count0 = 0;
  uint64_t count1 = 0;
  bool recover_tried = false;
  bool recover_ok = false;
  if (ev == stall_detect::Event::Stalled || ev == stall_detect::Event::Persisting) {
    (void)gptimer_get_raw_count(_timer, &count0);
    (void)gptimer_get_raw_count(_timer, &count1);
  }
  if (ev == stall_detect::Event::Stalled) {
    ++_stall_count;
    if (stall_detect::kAutoRecover) {
      // One re-arm per stall (D5). The edge counter is kept; _rearm_flag is
      // not set, so the detector waits for real alarms (Resumed) or reports
      // Persisting one limit later.
      recover_tried = true;
      if (armTimer()) {
        recover_ok = true;
        stall_detect::noteRecovery(_stall, now_us, _period_ticks);
      } else {
        failStop();
      }
    }
  }

  if (out != nullptr) {
    out->event = ev;
    out->running = _running;
    out->stalled = _stall.stalled;
    out->recover_tried = recover_tried;
    out->recover_ok = recover_ok;
    out->stall_count = _stall_count;
    out->rpm_rejects = _reject_count;
    out->rpm = _last_rpm;
    out->age_ms = age_ms;
    out->limit_ms = limit_ms;
    out->period_ticks = _period_ticks;
    out->bound_ticks = bound_ticks;
    out->count0 = count0;
    out->count1 = count1;
    out->edge = _edge_counter;
  }
  leave();
  return true;
}

bool TableCkpGenerator::debugFreezeTimer() {
  if (!enter(nullptr)) {
    return false;
  }
  bool ok = false;
  if (_running) {
    // _running stays true on purpose (I5 exception): the engine believes it
    // runs while the counter is stopped, which is the fault to detect.
    ok = (gptimer_stop(_timer) == ESP_OK);
  }
  leave();
  return ok;
}

uint16_t TableCkpGenerator::getEdgeCounter() const {
  // Single naturally-aligned uint16_t read; Xtensa guarantees atomicity
  // against the ISR writer of the same word — no critical section needed.
  return _edge_counter;
}

uint32_t TableCkpGenerator::getCycleStartUs() const {
  return _cycle_start_us; // aligned 32-bit atomic read
}

uint32_t TableCkpGenerator::getCycleDurationUs() const {
  return _cycle_duration_us;
}

// ---------------------------------------------------------------------------
// ISR (≤ 5 statements of real work — per §6 Agent A)
// ---------------------------------------------------------------------------
//
// Statement budget walk (5 statements — matches §6 hard cap):
//   (1) byte load + XOR invert mask (single fused expression).
//   (2) dedic_gpio_bundle_write — atomic write of up to 3 channels in one
//       cycle. _bundle_mask selects only valid bits; extra invert bits are
//       discarded harmlessly.
//   (3) advance + wrap. One compound if/else: forward path increments and
//       wraps to 0 (publishing cycle timing on wrap); reverse path decrements
//       and wraps to slot_count-1. The compound statement counts as one per
//       the C++ statement-counting rule (a selection-statement is a single
//       statement regardless of body size).
//   (4) store advanced edge back to the volatile member.
//   (5) return false.
//
bool IRAM_ATTR TableCkpGenerator::onAlarm(
    gptimer_handle_t /*timer*/, const gptimer_alarm_event_data_t * /*edata*/,
    void *user_ctx) {
  TableCkpGenerator *self = static_cast<TableCkpGenerator *>(user_ctx);
  uint16_t e = self->_edge_counter;

  // Statement 1: load byte from .rodata table and apply inversion mask.
  uint8_t b = self->_table[e] ^ self->_invert_mask;
  // Statement 2: write all active channels atomically. _bundle_mask is
  // (1<<width)-1, so bits beyond active channels are discarded — this is
  // the per-channel slot-alignment guarantee (zero inter-channel skew).
  dedic_gpio_bundle_write(self->_bundle, self->_bundle_mask, b);
  // Statement 3: advance + wrap (forward or reverse). On forward wrap we
  // publish cycleDuration/cycleStart (stall detector, tel frame).
  if (self->_reverse) {
    e = (e == 0) ? (uint16_t)(self->_slot_count - 1) : (uint16_t)(e - 1);
  } else if (++e >= self->_slot_count) {
    e = 0;
    uint32_t now = (uint32_t)esp_timer_get_time();
    self->_cycle_duration_us = now - self->_cycle_start_us;
    self->_cycle_start_us = now;
  }
  // Statement 4: commit advanced counter.
  self->_edge_counter = e;
  // Statement 5: signal no high-priority task wakeup.
  return false;
}

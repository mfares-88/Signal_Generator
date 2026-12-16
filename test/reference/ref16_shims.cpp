// test/reference/ref16_shims.cpp - definitions behind the host stand-ins of the frozen manager
// text (cycle 16, plan 16 D15): every function forwards to the scripted world (world16.cpp) and
// converts the argument types of the frozen text. No logic of its own.
#include <stdarg.h>
#include <stdio.h>

#include "Arduino.h"
#include "freertos/FreeRTOS.h"
#include "CkpGenerator.h"
#include "TableCkpGenerator.h"
#include "PatternLibrary.h"
#include "NvsStore.h"
#include "Sweep.h"
#include "PatternStorage.h"
#include "CaptureRecorder.h"
#include "board.h"
#include "AppBus.h"
#include "app_bus_owner.h"
#include "ui_lvgl.h"
#include "world16.h"

Ref16Serial Serial;

int Ref16Serial::printf(const char* fmt, ...) {
  char b[1024];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  const size_t len = n < 0 ? 0 : (size_t)(n < (int)sizeof b ? n : (int)sizeof b - 1);
  w16::serialWrite(b, len);
  return n;
}

unsigned long micros() { return w16::microsRead(); }
unsigned long millis() { return w16::millisRead(); }
UBaseType_t uxTaskGetStackHighWaterMark(void*) { return w16::stackFree(); }

// ---- engine -------------------------------------------------------------------------------
void TableCkpGenerator::setInverted(uint8_t mask) { w16::engSetInvert(mask); }
uint8_t TableCkpGenerator::getInverted() const { return w16::engInvert(); }
uint16_t TableCkpGenerator::getEdgeCounter() const { return w16::engEdge(); }
bool TableCkpGenerator::isRunning() const { return w16::engRunning(); }
GenError TableCkpGenerator::applyR(const PatternRef& ref, uint32_t rpm) {
  return (GenError)w16::engApply(ref.table, ref.slot_count, ref.degrees, rpm);
}
GenError TableCkpGenerator::setRpmR(uint32_t rpm) { return (GenError)w16::engSetRpm(rpm); }
GenError TableCkpGenerator::startR() { return (GenError)w16::engStart(); }
GenError TableCkpGenerator::stopR() { return (GenError)w16::engStop(); }
uint32_t TableCkpGenerator::getCycleStartUs() const { return w16::engCycleStart(); }
uint32_t TableCkpGenerator::getCycleDurationUs() const { return w16::engCycleDur(); }
bool TableCkpGenerator::debugFreezeTimer() { return w16::engFreeze(); }
bool TableCkpGenerator::healthPoll(uint32_t now_us, GenHealth* out) {
  w16::HealthRaw r{};
  if (!w16::engHealthPoll(now_us, &r)) return false;
  out->event = (stall_detect::Event)r.event;
  out->running = r.running;
  out->stalled = r.stalled;
  out->recover_tried = r.recover_tried;
  out->recover_ok = r.recover_ok;
  out->stall_count = r.stall_count;
  out->rpm_rejects = r.rpm_rejects;
  out->rpm = r.rpm;
  out->age_ms = r.age_ms;
  out->limit_ms = r.limit_ms;
  out->period_ticks = r.period_ticks;
  out->bound_ticks = r.bound_ticks;
  out->count0 = r.count0;
  out->count1 = r.count1;
  out->edge = r.edge;
  return true;
}

// ---- settings and storage -----------------------------------------------------------------------
namespace NvsStore {
void setRpmDebounced(uint32_t rpm) { w16::nvsSetRpmDebounced(rpm); }
bool setInvertMask(uint8_t mask) { return w16::nvsSetInvert(mask); }
bool setPatternKey(const char* key) { return w16::nvsSetKey(key); }
bool setSweep(uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us) {
  return w16::nvsSetSweep(low, high, mode, interval_us);
}
void saveAll(const Settings& s) {
  w16::nvsSaveAll(s.pattern_key, s.rpm, s.invert_mask, s.sweep_low_rpm, s.sweep_high_rpm,
                  s.sweep_mode, s.sweep_interval_us);
}
void tickRpmDebounce() { w16::nvsTick(); }
int storedSchema() { return w16::nvsSchema(); }
int migratedFrom() { return w16::nvsFrom(); }
}  // namespace NvsStore

namespace PatternStorage {
bool saveDsl(const char* key, const char* dsl_source) { return w16::psSave(key, dsl_source); }
bool loadDsl(const char* key, char* buf, size_t buflen) { return w16::psLoad(key, buf, buflen); }
bool deletePattern(const char* key) { return w16::psDelete(key); }
}  // namespace PatternStorage

extern "C" {
bool sweepInit(IGenerator*) { return true; }
void sweepSet(const SweepConfig& cfg) {
  w16::wSweepSet(cfg.low_rpm, cfg.high_rpm, (uint8_t)cfg.mode, cfg.interval_us);
}
void sweepSetBaseRpm(uint32_t rpm) { w16::wSweepBase(rpm); }
uint32_t sweepCurrentRpm() { return 0; }
}

// ---- capture -----------------------------------------------------------------------------------
bool captureStart(uint8_t pin, uint16_t revolutions) { return w16::capStart(pin, revolutions); }
bool captureFetchPattern(PatternRef& out) { return w16::capFetch(&out); }
void captureLoopbackTick(uint32_t current_rpm) { w16::loopTick(current_rpm); }
bool captureLoopbackHasError() { return w16::loopHasError(); }
const char* captureLoopbackErrorMsg() { return w16::loopMsg(); }

// ---- board, UI, bus ----------------------------------------------------------------------------
namespace board {
const SignalPins& signalPins() {
  static const SignalPins p = {10, 11, 12, 13};   // values are the test's own; the real ones live in the board file
  return p;
}
}  // namespace board

void ui_update_rpm(uint32_t rpm) { w16::uiRpm(rpm); }
void ui_update_pattern(uint8_t idx) { w16::uiPattern(idx); }
void ui_update_running(bool on) { w16::uiRunning(on); }
void ui_update_inverted(bool on) { w16::uiInverted(on); }
void ui_show_error(const char* msg) { w16::uiError(msg); }
void ui_update_channels(uint8_t mask, uint8_t invert) { w16::uiChannels(mask, invert); }
void ui_update_saved() { w16::uiSaved(); }

namespace app_bus {
void textFree(const char* p) { w16::textFree(p); }
}  // namespace app_bus

namespace app_bus_owner {
bool receive(Item* out, uint32_t) {
  w16::stepBoundary();
  bool got = false;
  app::CallResult* res = nullptr;
  app::Command c{};
  if (!w16::nextStep(&c, &res, &got)) w16::finishChild();
  out->cmd = c;
  out->result = res;
  out->done = nullptr;
  return got;
}
void complete(const Item& it) { w16::ownComplete(it.result); }
void mutateState(void (*fn)(app::AppState*, void*), void* arg) {
  app::AppState s;
  app::stateInit(&s);
  fn(&s, arg);
  w16::ownState(s);
}
void mutateNotes(void (*fn)(app::AppNotes*, void*), void* arg) {
  app::AppNotes n;
  app::notesInit(&n);
  fn(&n, arg);
  w16::ownLoopback(n.loopback_error);
}
void setActiveTable(const uint8_t* table, uint16_t slot_count, uint16_t degrees, uint8_t channel_mask) {
  w16::ownTable(table, slot_count, degrees, channel_mask);
}
void mutateSaved(void (*fn)(app::SavedList*, void*), void* arg) {
  app::SavedList l;
  app::savedInit(&l);
  app::savedBegin(&l);
  fn(&l, arg);
  w16::ownSaved(l);
}
}  // namespace app_bus_owner

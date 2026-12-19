// UI adapter public surface (plan 16 §6.7). No LVGL include, no macro guard: a board without a
// display never calls ui_init, and the notification functions below are safe to call before it
// and when it is never called.
#pragma once
#include <stdint.h>
namespace ui {
struct Deps {
  void (*lock)();     // short critical section around the pending-notification record;
  void (*unlock)();   // callable from any task, not from an ISR
};
}  // namespace ui
void registerUiModules();    // defined by the composition root: src/ui_modules_*.cpp
// Registers modules, starts the graphics runtime through board::uiRuntimeStart(), builds the
// screens offered for uiClassFor(board::caps()). False: the runtime did not start.
bool ui_init(const ui::Deps& deps);
bool ui_is_ready();
void ui_task_handler();      // lock, board::uiRuntimePump(), apply notifications, unlock
// Notifications. Any task; last value wins; applied by ui_task_handler().
void ui_update_rpm(uint32_t rpm);
void ui_update_pattern(uint8_t builtin_index);
void ui_update_running(bool running);
void ui_update_inverted(bool inverted);
void ui_show_error(const char* msg);
// invert_mask: bit0=crank, bit1=cam1, bit2=cam2. channel_mask: bits set indicate the active
// pattern actually uses that channel (others are greyed out).
void ui_update_channels(uint8_t channel_mask, uint8_t invert_mask);
// WiFi link-status line on the HOME tab. `mode` is e.g. "STA"/"AP"/"CONNECTING"/"DISCONNECTED";
// `ip` and `ssid` may be empty. Any argument may be NULL.
void ui_update_link(const char* ip, const char* ssid, const char* mode);
void ui_update_saved();      // the saved list or the active saved pattern changed

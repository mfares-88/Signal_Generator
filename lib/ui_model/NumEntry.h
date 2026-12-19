// NumEntry.h - the model of the numeric keypad (cycle 17, plan 17 §5.8, addendum 17.a §4.3).
// Plain C++17; no LVGL. Values are integers scaled by 10^decimals (0 for RPM and microseconds).
#pragma once
#include <stdint.h>
namespace ui {
struct NumEntry { int32_t min, max, initial; uint8_t decimals; char buf[12]; uint8_t len; bool fresh; };
enum class NumState : uint8_t { Fresh, Empty, Valid, TooLow, TooHigh };
void numBegin(NumEntry* e, int32_t min, int32_t max, int32_t initial, uint8_t decimals);  // fresh
void numDigit(NumEntry* e, uint8_t d);   // the first key replaces the old value; no leading zero;
                                         // a digit that makes the text longer than max's is ignored
void numPoint(NumEntry* e);              // ignored when decimals == 0 or a point is present
void numSign(NumEntry* e);               // ignored when min >= 0
void numBackspace(NumEntry* e);          // on a fresh entry: empties it
void numClear(NumEntry* e);
const char* numText(const NumEntry* e);  // the old value while fresh; "" when empty
NumState numState(const NumEntry* e);
bool numCommit(const NumEntry* e, int32_t* out);   // true for Fresh (initial) and Valid only
}  // namespace ui

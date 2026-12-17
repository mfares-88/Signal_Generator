// PickerModel.h - the pattern list of the HOME picker as data (cycle 17, plan 17 §5.8, I9, T6).
// Plain C++17; no LVGL. The sections, the filter and the score order of cycle 16 live here once.
#pragma once
#include <stddef.h>
#include <stdint.h>
namespace ui {
enum class RowKind : uint8_t { Header = 0, Builtin, Registered, Stored };
struct PickItem { uint8_t section; RowKind kind; int16_t index; const char* label; const char* alt; };
struct PickRow  { RowKind kind; uint8_t section; int16_t index; const char* label; };
constexpr size_t kPickRowsMax = 136;                  // the cycle-16 capacity, headers included
struct PickModel { PickRow rows[kPickRowsMax]; uint16_t count; };
// Sections in the given order; a section with no match gets no header. Empty or null filter:
// item order. Otherwise the rows of a section are ordered by score, highest first, stable.
// Rows beyond kPickRowsMax are dropped. Labels are borrowed: they must outlive the model's use.
void pickBuild(PickModel* m, const PickItem* items, size_t n, const char* const* section_titles,
               uint8_t section_count, const char* filter);
int  pickScore(const char* label, const char* alt, const char* filter);  // the cycle-16 scorer:
                                  // best of both texts, +100 for a substring; INT_MIN: no match
uint8_t pickBuiltinSection(const char* key, uint8_t channel_mask);       // the cycle-16 category
                                  // rule: 1 Distributor, 2 Missing-tooth, 3 Crank+Cam, 4 Angular OEM
int  pickFind(const PickModel* m, RowKind kind, int16_t index);          // row, or -1
int  pickNextSelectable(const PickModel* m, int row);                    // first non-header row
                                                                         // at or after `row`, or -1
// The dropdown text: "-- <title> --" for a header, the label otherwise, joined by '\n'. Writes
// whole rows only; returns the number of rows written (the caller uses that many rows).
size_t pickOptions(const PickModel* m, const char* const* section_titles, char* dst, size_t cap);
// First non-empty of: the active stored name, the active saved key, the built-in label. "" if none.
const char* pickActiveName(const char* stored_active, const char* saved_active, const char* builtin_label);
}  // namespace ui

// core/app_core/UiPolicy.h - which UI class a display is (cycle 16, plan 16 §6.2).
#pragma once
#include <stdint.h>
namespace app {
enum class UiClass : uint8_t { Headless = 0, Compact = 1, Expanded = 2 };
constexpr uint16_t kExpandedMinWidth = 1024, kExpandedMinHeight = 600, kExpandedMinDiagMm = 170;
// Headless: width == 0 or height == 0. Expanded: width >= 1024 and height >= 600 and
// diag_mm >= 170. Otherwise Compact. Width and height are in the orientation the UI runs.
UiClass uiClassFor(uint16_t width, uint16_t height, uint16_t diag_mm);
}  // namespace app

#pragma once
#include <stddef.h>
#include <stdint.h>
#include "app_core/UiPolicy.h"
struct lv_obj_t;
namespace ui {
enum class ScreenKind : uint8_t { Tab = 0, Page = 1 };
struct Updates {             // one harvest of the pending notifications; pointers valid in the call
  uint32_t has;              // bits kHasRpm ... kHasSaved
  uint32_t rpm;
  uint8_t  builtin_index, channel_mask, invert_mask;
  bool     running, inverted;
  const char* error;
  const char* link;
};
constexpr uint32_t kHasRpm = 1, kHasPattern = 2, kHasRunning = 4, kHasInverted = 8,
                   kHasError = 16, kHasChannels = 32, kHasLink = 64, kHasSaved = 128;
struct ScreenDesc {
  const char*  id;           // "home", "advanced", "sweep", "wave"
  const char*  title;        // tab label, or ADVANCED row name
  const char*  symbol;       // Page: row icon; Tab: nullptr
  const char*  subtitle;     // Page: row description; Tab: nullptr
  ScreenKind   kind;
  app::UiClass min_class;
  void (*build)(lv_obj_t* tab);        // Tab: fill the tab. Page: nullptr
  void (*open)();                      // Page: open the overlay. Tab: nullptr
  void (*apply)(const Updates& u);     // nullptr: the screen takes no notifications
};
constexpr size_t kMaxScreens = 8;
// False: table full, id nullptr or already registered, or registryStart() was called.
bool   registerScreen(const ScreenDesc& d);
// Once. Fixes the class. A screen is offered when c != Headless and c >= its min_class.
void   registryStart(app::UiClass c);
size_t offeredCount(ScreenKind k);                        // 0 before registryStart
// The i-th offered screen of kind k, in registration order; nullptr past the end.
const ScreenDesc* offeredAt(ScreenKind k, size_t i);
void   registryClear();    // empties the table and un-starts it. Tests only
}  // namespace ui

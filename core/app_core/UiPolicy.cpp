#include "app_core/UiPolicy.h"
namespace app {
UiClass uiClassFor(uint16_t width, uint16_t height, uint16_t diag_mm) {
  if (width == 0 || height == 0) return UiClass::Headless;
  if (width >= kExpandedMinWidth && height >= kExpandedMinHeight && diag_mm >= kExpandedMinDiagMm)
    return UiClass::Expanded;
  return UiClass::Compact;
}
}  // namespace app

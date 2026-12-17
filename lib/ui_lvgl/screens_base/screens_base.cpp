// Descriptors of the base screens (plan 16 §6.7, D6). The only file that gives the screens'
// entry points to the registry; the shell and the ADVANCED list reach a screen through its
// descriptor.
#include "screens_base.h"

#include <lvgl.h>

#include "Registry.h"
#include "ui_internal.h"

void ui_base_register() {
  using ui::ScreenDesc;
  using ui::ScreenKind;
  const app::UiClass compact = app::UiClass::Compact;
  ui::registerScreen(ScreenDesc{"home", "HOME", nullptr, nullptr, ScreenKind::Tab, compact,
                                uiint::build_home_tab, nullptr, uiint::home_apply});
  ui::registerScreen(ScreenDesc{"advanced", "ADVANCED", nullptr, nullptr, ScreenKind::Tab, compact,
                                uiint::build_advanced_tab, nullptr, nullptr});
  ui::registerScreen(ScreenDesc{"sweep", "SWEEP", LV_SYMBOL_REFRESH, "RPM ramp generator",
                                ScreenKind::Page, compact, nullptr, uiint::sweep_open, nullptr});
  ui::registerScreen(ScreenDesc{"wave", "WAVEFORM", LV_SYMBOL_IMAGE, "Live 3-lane scope",
                                ScreenKind::Page, compact, nullptr, uiint::wave_open, nullptr});
  ui::registerScreen(ScreenDesc{"wifi", "WIFI", LV_SYMBOL_WIFI, "Network and password",
                                ScreenKind::Page, compact, nullptr, uiint::wifi_open, nullptr});
}

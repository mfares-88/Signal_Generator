// Metrics.h - sizes of touch targets, gaps and fonts per UiClass (cycle 17, plan 17 §5.8,
// addendum 17.a §4.2). Plain C++17; no LVGL. All values are px.
#pragma once
#include <stdint.h>
#include "app_core/UiPolicy.h"
namespace ui {
struct Metrics {
  uint16_t design_px_per_mm_x100;  // density the table was drawn for
  uint8_t  min_target;       // smallest side of any touch target
  uint8_t  primary_target;   // height of RUN/STOP, START, OK, keypad keys
  uint8_t  gap;              // between adjacent targets
  uint8_t  edge;             // screen edge to the nearest target
  uint8_t  pad;              // page padding
  uint8_t  radius;
  uint8_t  header_h;         // page header row (Back, title or tools)
  uint8_t  list_row_h;
  uint8_t  font_label;       // captions, units, hints
  uint8_t  font_body;        // field values, list rows, buttons
  uint8_t  font_value;       // large numeric readout (digits-only font)
  uint8_t  handle;           // side of a drag handle (WAVE cursors)
  uint8_t  snap_px;          // snap radius
};
const Metrics& metricsFor(app::UiClass c);                                  // Headless: the Compact table
uint16_t pxPerMmX100(uint16_t width, uint16_t height, uint16_t diag_mm);    // 0 when diag_mm == 0
}  // namespace ui

# UX research: touch UI for compact (480x272) and expanded (1024x600) panels

Status: research note for the architect. Read-only on code. Web fetches of LVGL docs returned only
navigation text (the docs site is huge and truncated), so all LVGL API claims below were verified
against the vendored source `.pio/libdeps/esp32-s3-n4r8/lvgl/src/widgets/*` (the version the project
actually builds), not memory. Web guidance figures are marked with their source and confidence.

## 1. Panel geometry (computed)

Pixel pitch = active-area width / horizontal px. Active area derived from the diagonal and aspect ratio
(assumption: stated diagonals; verify against the panel datasheets before freezing constants).

| Panel | Res | Diag | Active W x H | Pitch | px per mm |
|---|---|---|---|---|---|
| Guition JC4827W543 | 480x272 | 109 mm | ~95.0 x 53.8 mm | 0.198 mm | 5.05 |
| Waveshare P4 10.1" | 1024x600 | 256.5 mm | ~221 x 129 mm | 0.216 mm | 4.63 |
| Waveshare P4 10.1" (alt) | 1280x800 | 256.5 mm | ~217 x 136 mm | 0.170 mm | 5.9 |

Note: the compact 4.3" screen is only 54 mm tall. Fingertip pad is ~10-14 mm wide, so the screen holds
roughly 4 comfortable rows. This is the binding constraint for every layout decision.

## 2. Touch targets, spacing, fonts

Sources (guidance figures differ by source; all are for bare finger unless stated):
- Microsoft Windows touch guidance: 7.5 mm minimum target, 2 mm spacing, recommended 9 mm
  (https://learn.microsoft.com/windows/apps/design/input/guidelines-for-targeting). Confidence: high on
  the page existing, figures quoted from search snippet and my knowledge.
- Material Design: 48 dp (~9 mm) target with >= 8 dp gap (https://m3.material.io/foundations/designing/structure ,
  accessibility pages). Direct fetch returned no content; figure from knowledge, medium confidence.
- Apple HIG: 44 x 44 pt minimum (~7-9 mm) (https://developer.apple.com/design/human-interface-guidelines/accessibility).
  Medium confidence, not fetched.
- Industrial HMI blogs: 15-19 mm for gloved or rugged use, 3-12 mm spacing; one attributes this to
  IEC/ISA standards, which I could not confirm (https://www.assemblymag.com/articles/94883-golden-rules-for-hmi-design,
  https://industrialmonitordirect.com/blogs/knowledgebase/capacitive-touch-screen-pointer-solutions-for-industrial-hmi).
  Low confidence on standards attribution. Bench engineers use bare fingers, so consumer guidance applies.
- FAA touch-interface human-factors guidance (table of target size/separation exists but figures were not
  retrievable): https://hfcc.dot.gov/publications/docs/GeneralGuidance/zz_FAA_GeneralGuidanceDoc_Chapter_06_Section_04.html

Recommendation (design rule, my synthesis):

| Item | 4.3" 480x272 | 10.1" 1024x600 |
|---|---|---|
| Hard minimum target | 8 mm = 40 px | 8 mm = 37 px |
| Primary target (RUN/STOP, keypad keys, fields) | 10 mm = 50 px | 12 mm = 56 px |
| Gap between adjacent targets | >= 2 mm = 10 px (8 px absolute floor) | >= 3 mm = 14 px |
| Edge margin to screen/bezel | >= 6 px (GT911 edge accuracy is worse; avoid tiny targets at edges) | >= 12 px |
| Value font (big readout) | 40-48 px (cap height ~6-8 mm, readable at arm's length) | 64-80 px |
| Body / field text | 20-22 px | 24-28 px |
| Label/unit/hint text | >= 14 px (never below; 12 px is poor on a 0.2 mm pitch LCD) | >= 18 px |

Rule of thumb for legibility at 500-700 mm: cap height >= 3 mm for labels, >= 5 mm for the values the
user checks while looking at a scope. 5 mm = ~25 px on the 4.3", ~23 px on the 10.1" (1024x600).

Existing code check (observed, not changed): the home dropdown is 212x34 px = 6.9 mm tall on the 4.3".
That is below the 8 mm floor; grow it to 44-50 px or accept making the whole row the tap area.

## 3. Numeric entry patterns

Findings (general HMI practice; instrument UIs such as bench scopes/function generators):
1. Keypad popup MUST carry its own readout line (title = parameter name, big value, unit, valid range,
   and an error state). Never rely on the underlying field being visible; the keypad is a modal that
   covers it. This directly fixes problem 1.
2. Replace the per-digit block cursor with: a plain value display, no visible cursor (or a thin 2 px
   caret that blinks), entry by append-and-backspace, and a clear "replace on first key" behaviour
   (first digit typed replaces the old value; the old value is shown dimmed until then). This is how
   scientific instruments and phone dialers behave and avoids positioning a cursor by touch.
3. Range hint under the readout ("100 - 8000 RPM"), live validation: tint value amber/red and disable OK
   when out of range or empty; do not silently clamp while typing, clamp (with a toast) on OK only if the
   product owner wants that. Show the unit as a separate, smaller suffix.
4. Complement the keypad with quick adjust on the main screen: +/- steppers with hold-to-repeat
   (accelerate after ~600 ms: x1, x10, x100 per second steps) for small changes. Drag-to-adjust on the arc
   or a slider is good for coarse change but must be backed by a precise path (keypad), because drag is
   imprecise on a 0.2 mm panel with touch jitter.
5. Presets: chips for common RPM values (e.g. last 3 used) save the most taps on the bench.
6. Keys: 0-9, decimal only where needed (RPM, us are integers: omit decimal key and use that space for
   a wider backspace and OK), backspace, clear (long press backspace), cancel (X), OK. On the 4.3" the
   keypad needs 4 rows + readout inside 272 px: see layout below.

Compact keypad layout (480x272), proposal: modal fills the screen (not a bottom sheet; a sheet cannot
fit readout + 4 rows at >= 40 px). Left column 150 px: title, big readout (40 px font), range hint,
unit. Right area 300 px: 4 x 3 key grid, key 92 x 58 px, gap 8 px (fits 4*58+3*8 = 256 px high, with
8 px margins). OK and Cancel as the bottom row or a right column strip. Expanded: centred dialog
~520 x 420 px with readout across the top and keys 120 x 72 px.

LVGL 9.2 mapping (verified in vendored headers):
- `lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER)` and `lv_keyboard_set_map(kb, mode, map, ctrl_map)`
  allow a custom 3x4 map with a larger OK key; `lv_keyboard_set_popovers(kb, bool)` should stay off
  (popover bubbles appear above keys and cover the readout). Doc: https://lvgl.io/docs/open/9.2/widgets/keyboard
- The stock keyboard writes into an attached textarea (`lv_keyboard_set_textarea`). Recommended: attach it to
  a DEDICATED textarea or label that lives in the same modal above/beside the keypad, not the screen's
  field. A plain `lv_label` driven by your own key handler (events `LV_EVENT_VALUE_CHANGED` on the
  buttonmatrix, read `lv_keyboard_get_selected_button`/button text) gives full control over replace-on-first-key,
  range validation and unit suffix, and avoids textarea cursor entirely.
- Custom keypad alternative: `lv_buttonmatrix` (`lv_buttonmatrix_set_map`, `lv_buttonmatrix_set_button_ctrl`)
  or a grid of `lv_button`s. Buttonmatrix is cheapest to render (one object) on the S3.
- `lv_textarea`: cursor is styled via `LV_PART_CURSOR` (e.g. `lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, LV_PART_CURSOR)`
  hides the block, or `border_side` left with width 2 for a caret); `lv_textarea_set_one_line`,
  `lv_textarea_set_accepted_chars("0123456789")`, `lv_textarea_set_max_length`, `lv_textarea_set_cursor_click_pos(ta,false)`
  prevents tap-to-reposition. Doc: https://lvgl.io/docs/open/9.2/widgets/textarea
- `lv_spinbox`: `set_range`, `set_digit_format(digits, sep_pos)`, `set_step`, `step_next/prev`,
  `set_cursor_pos`, `set_rollover`. Spinbox is designed around a per-digit cursor, which is what the user
  dislikes; use its numeric model only if you want it, with `LV_PART_CURSOR` made transparent, and your own
  +/- buttons plus a fixed step. Not recommended as the primary editor. Doc: https://lvgl.io/docs/open/9.2/widgets/spinbox
- Hold-to-repeat: use `LV_EVENT_LONG_PRESSED_REPEAT` on the +/- buttons; step scales with a counter held in
  the handler; repeat period set by `LV_INDEV_DEF_LONG_PRESS_REP_TIME` / indev param (check lv_conf).
- Visual feedback: `lv_obj_set_style_text_color` on the readout for invalid state; no animation needed.

## 4. Parameter-screen layout (SWEEP)

Problem: arc far from inputs, inputs oversized/undersized relative to labels, cluttered.

Pattern: label-over-value "field cards" (compact) or label/value/unit rows (expanded), one primary action.
- Group by task: [Mode] segmented control, [Range: LOW - HIGH], [Interval], [START/STOP], [live readout].
- A segmented control (button matrix with `LV_BUTTONMATRIX_CTRL_CHECKABLE`/`CHECKED`, 4 options OFF/LINEAR/LOG/
  WAYPOINT) replaces the mode dropdown: one tap instead of two, current value always visible. Four labels at
  ~80 px each fit on the 4.3".
- Field card: small label (14-16 px, muted colour) above, value (24-28 px) in white, unit as a smaller muted
  suffix; the whole card (>= 44 px high) is the tap target and opens the keypad. No visible textarea border
  or cursor: card background `#1E2530` on `#10141A` with radius 8 is enough affordance. A thin underline or
  chevron may signal "editable".
- Arc proximity: put the live arc and the current RPM readout adjacent to (or in) the same row as LOW/HIGH so
  they read as one object. A linear progress bar between LOW and HIGH (a `lv_bar`/`lv_slider` styled thin,
  with a marker at the live RPM) is cheaper, clearer and needs less vertical space than an arc for a sweep;
  the arc may stay on HOME only. This is a design choice for the architect to confirm with the user.
- Compact (480x272), proposal in px (header 32 px): 
  row A (y 36, h 44): segmented mode control, full width 456.
  row B (y 88, h 56): two cards LOW | HIGH, each 224 wide, gap 8.
  row C (y 152, h 56): card INTERVAL (224) + live RPM readout (224).
  row D (y 216, h 48): START/STOP full width, accent colour. Sweep bar can overlay row C as a 6 px strip.
  Use `lv_obj_set_flex_flow` (ROW_WRAP) with fixed child sizes, or `lv_obj_set_grid_dsc_array` with FR columns,
  rather than absolute coordinates, so the expanded class reuses the same code with different constants.
- Expanded (1024x600): two columns. Left 55%: mode control on top, cards stacked (LOW, HIGH, INTERVAL) with
  value font 40 px. Right 45%: large live arc/readout (arc 280 px) with START/STOP below it (>= 64 px high).
  Same widgets, different grid; do not scale fonts by percentage, choose from the table in section 2.
- Primary action placement: bottom-right on expanded; bottom full-width on compact. Destructive/instant actions
  (STOP) must be reachable without opening menus and stay in the same place across screens.
- Grid/flex docs: https://lvgl.io/docs/open/9.2/layouts/flex , https://lvgl.io/docs/open/9.2/layouts/grid
  (fetch not verified; names `lv_obj_set_flex_flow`, `lv_obj_set_grid_dsc_array`, `LV_GRID_FR()` exist in v9).

## 5. Dropdown showing a header instead of the selection (problem 3)

Verified behaviour in vendored `lv_dropdown.c` (9.x): the closed button draws `dropdown->text` when it is
non-NULL, else the text of the selected option. `lv_dropdown_set_text(obj, txt)` stores only the POINTER, it
does not copy; so a stack/temporary buffer would dangle. Likely causes of the bug, in order:
1. The option list contains header rows (e.g. "-- CRANK --") and the selected index points at one of them
   (index drift after the SAVED section changes, or selecting a row by header offset). Fix: keep a mapping
   `index -> pattern id` and never set `selected` to a header index; clamp to the next real row.
2. `lv_dropdown_set_text` was used somewhere with a stale pointer (grep found no use in lib/ at the time of
   this note; confirm).
Recommended fixes (pick one):
- A (smallest): after any list rebuild or state change, call `lv_dropdown_set_selected(dd, idx_of_pattern)`,
  and call `lv_dropdown_set_text(dd, g_pattern_name)` with a long-lived static buffer holding the current
  pattern name (or `NULL` to fall back to the selected option text). Headers are made unselectable by
  intercepting `LV_EVENT_VALUE_CHANGED` and reverting if a header row is picked. `lv_dropdown_set_selected_highlight`
  (default on) draws the selected row highlight in the open list.
- B (better UX for long lists): replace the dropdown with a button showing the pattern name that opens a
  full-screen modal list (`lv_list` or scrollable flex column of buttons) with sticky category section
  headers, a SAVED section, large rows (>= 48 px), and optional search/filter chips (CRANK / CAM / SAVED).
  The closed state is a plain label, so header leakage is impossible. Cost: more code, but also solves tiny
  row height and scroll jitter on 4.3". `lv_roller` is not suitable (flat list, no headers, slow for 40+ items).
- Doc: https://lvgl.io/docs/open/9.2/widgets/dropdown (sections "Symbol", "Show selected").

## 6. Visual style on no-GPU MCUs

- Flat dark theme: background #10141A, surface #1E2530, text #E6EAF0, muted #8B95A5, one accent (e.g. teal
  #2EC4B6) plus red for STOP/invalid. Contrast >= 4.5:1 for text (WCAG, https://www.w3.org/WAI/WCAG21/Understanding/contrast-minimum.html).
- No gradients/shadows/blur on S3 (no GPU, partial buffers in PSRAM): each costs CPU per pixel and shadows are
  particularly expensive in LVGL 9 software renderer. Use solid fills and 1 px borders; radius 6-10 px is cheap.
- Animation budget: only transitions < 150 ms on small regions (button pressed colour via `LV_STATE_PRESSED`
  style, no size animations); the live arc/bar updates at <= 20 Hz and only invalidates its own area.
  Avoid `lv_obj_set_style_transform_*` and opacity layers on large objects (forces layer render).
- Avoid full-screen redraws: do not change the screen background or move parents; update labels only when
  value changed (`lv_label_set_text` on identical text still invalidates in some paths, compare first).
- P4: PPA/2D-DMA can offload fill/blit; still keep the same flat style so one design serves both boards.
- References: LVGL performance tips https://lvgl.io/docs/open/9.2/porting/ (display, buffers), Espressif LVGL
  porting notes https://docs.espressif.com/projects/esp-iot-solution/en/latest/display/lcd/lvgl.html (not
  fetched; confirm).

## 7. Workflow / gesture minimisation

Common bench tasks and tap budgets (target):
- Set RPM: 1 tap on RPM card, type, OK = 2 + digits taps; or +/- hold for deltas; or recent-value chips = 1 tap.
- Pick pattern: 1 tap on pattern button, 1 tap on a row (list modal, section jump chips) = 2 taps.
- Start/stop: 1 tap, always same position; sweep START/STOP also on its own screen bottom.
- Sweep: open screen, set LOW/HIGH/INTERVAL (cards), START = 3-4 taps.
- Confirm vs undo: do not use confirm dialogs for reversible parameter edits (RPM, pattern). Apply on OK and
  show a short "Applied" toast with undo for 3 s (stores previous value). Use confirmation only for destructive
  actions (delete saved pattern, factory reset).
- Hold-to-repeat as above; long-press on a field = reset to default (optional, discoverability poor).
- Touch debouncing: GT911 on the S3 can report ghost touches at edges; ignore events within 6 px of the edge for
  small buttons and keep large targets away from the edges.
- Orientation of keypad ok: avoid swipe-only gestures for essential functions, there is no affordance for them.

## 8. Open questions for the architect / user

1. Confirm real panel active areas (datasheets) to finalise mm-to-px constants; 1024x600 vs 1280x800 on the P4.
2. Is a bar acceptable for sweep progress instead of an arc (clearer, cheaper), keeping the arc on HOME?
3. Keypad: custom `lv_buttonmatrix` with own readout label (recommended) vs stock `lv_keyboard` plus dedicated
   textarea? Replace-on-first-key semantic OK? Clamp on OK vs reject out of range?
4. Pattern picker: minimal fix (A) now, modal list (B) as a later item? Header rows selectable at all?
5. Font set: which sizes are compiled in (Montserrat 14/20/28/40 on the compact, +64 on expanded?). Flash cost
   of the extra sizes on the S3 needs checking.
6. Gloved use required? If yes, targets rise to ~15 mm which breaks the compact layout; assume bare finger.
7. Verification: layout and tap geometry can be checked in Loop A (simulator audit of target sizes); touch
   jitter, edge behaviour and readability at arm's length are hardware-only and must be listed as deferred.

## 9. Source confidence summary

- Verified against vendored LVGL source: dropdown text/selection semantics, keyboard/spinbox/textarea API names.
- Not retrievable in this session (LVGL doc site truncated, Material site empty): exact doc text and Material
  figures; marked medium confidence. All numeric px recommendations are my synthesis and need bench validation.

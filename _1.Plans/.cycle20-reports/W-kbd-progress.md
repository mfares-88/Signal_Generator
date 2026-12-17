# W-kbd: WiFi password keyboard mode keys

Cause: screen_wifi.cpp key_cb read the pressed key's text from the selected index in the keyboard's
VALUE_CHANGED event, but LVGL's own handler (lv_keyboard_def_event_cb, registered at creation, so it
ran first) had already swapped the key map for a mode key. "1#" then read as "1" (typed), and "abc" in
the numbers map read as whatever sits at that index in the lower-case map (backspace: last char deleted).
Fix: kb_attach removes the default handler and re-adds it after key_cb, so key_cb sees the map the key
was pressed on. Mode, cursor, OK/close, Enter, backspace paths unchanged.
Other keyboards: picker search uses a text-area-bound keyboard with only the default handler (no custom key_cb): not affected.
Test: scenario wifi_kbd_modes (abc, 1#, 12, abc, de, ABC, 1#, abc -> "abc12de" asserted in the page buffer).
Negative control: without the fix it fails at kbd_mode_key_types_nothing.
Loop A (copy ~/.cache/sg-c20/kbd): PASS 30 scenarios, findings 0. Loop D: PASS.
Not checkpointed in numbers mode: its 22 px keys are not in audit_baseline.txt (shared keyboard debt).
Hardware touch behaviour: hardware-deferred.

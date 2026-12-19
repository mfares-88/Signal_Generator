# G9 refuter — UI split lens (partial: turn limit)
No blocker/major. Split from c16-B4 is a clean move (ordered function-body diff; only §6.7(g) edits).
- minor: screen_home.cpp:391-403 — saved pattern active, built-in apply refused → ui.pattern(last applied built-in) selects a built-in row while saved still plays (needs a rare engine error; unreachable via period check).
- minor: screen_home.cpp:665-671, 687-695 — options rebuild (filter typing/clear, resync with filtered-out active) leaves row 0 selected: closed dropdown shows a header text. Filter case pre-existing at 010f615; SAVED header/resync case new.
- minor: Executor.cpp:150-152 then :283 — ui.saved posted before ui.pattern; a pump between them shows the previous built-in for ~10 ms (flicker).
- minor: layout fixed for 480x272 except keyboard/wave widths; Expanded is later work (Phase 8a).
Clean: move fidelity, fan-out every pump, ui_task_handler order, pre-init updates, queue-full reverts and text ownership, capacity 85<=136, opts bounds, VALUE_CHANGED rebuild safety, WAVE lifetime/seq, keypad bounds, lv_tick_get.
Not done: Registry.cpp/screen_advanced.cpp line by line; every former millis/constrain site; sweep value-box count vs 8.

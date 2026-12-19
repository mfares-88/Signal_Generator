# Cycle 15 diff refuter: board-independence (saved by orchestrator)

Checks out: frozen pin_rules_1659031.inc byte-identical to 1659031 TableCkpGenerator.cpp:35-93; board file same tests/order/operators/groups/9 texts; test_board_jc4827w543 runs the frozen function for −2..50 comparing verdict and printed line (135/0, re-run by refuter); A3a.11 and A3a.6 count=0; core/app_core includes only stddef/stdint/string; no header-name collisions; purity rules not loosened (P5 catches core including board.h/AppBus.h, tested); board API fits P4 (pins ≤54) and host_sim.

1. MAJOR — test/check_ports_purity.py Q3 reuses P7 lists; nothing compiles ports headers natively (AppBus.h not included by any native test). A ports header using TaskHandle_t/QueueHandle_t/SemaphoreHandle_t/TickType_t/portMAX_DELAY/vTaskDelay/Serial/heap_caps_malloc/MALLOC_CAP_SPIRAM or `constexpr int kPin = 17;` passes Q1-Q5. VERIFIED with scratch ports/Leak.h → "4 files, 0 violation(s)". Current headers compile standalone (nothing wrong today).
2. minor (pre-existing) — board_jc4827w543.cpp:4 claims "only file that holds GPIO numbers for this board", but ui_lvgl.cpp:22,57-58,1037-1042 take LCD/backlight/touch GPIOs from PINS_JC4827W543.h; A3a.11 cannot see macro-sourced pins.
3. minor (pre-existing) — BoardCaps.display_width/height has no consumer; UI hardcodes 480×272.

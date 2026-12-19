/* lv_pool_alloc.h - the LVGL memory pool allocator of the device build (plan 19 rev 3, D1b,
 * ruling D1b-R1).
 *
 * A C header: LVGL's lv_mem_core_builtin.c includes it through LV_MEM_POOL_INCLUDE, which
 * include/lv_conf.h defines only when BOARD_HAS_PSRAM is defined. Nothing but <stddef.h>; no
 * Arduino, IDF or LVGL include. Implemented in src/lv_pool_alloc.cpp. Only LVGL (lv_mem_init) and
 * src/main.cpp (the [boot] lvgl line) call these functions.
 */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Called once, by lv_mem_init() inside lv_init(), from setup(). Returns `size` bytes that live for
 * the whole run: PSRAM first, internal RAM when PSRAM gives nothing. Never returns NULL: with no
 * memory at all it prints one line and aborts (LVGL cannot start without its pool). */
void*  sg_lv_pool_alloc(size_t size);
int    sg_lv_pool_where(void);   /* 0 = not called yet, 1 = PSRAM, 2 = internal RAM (fallback) */
size_t sg_lv_pool_bytes(void);   /* the size given to sg_lv_pool_alloc, 0 before the call */
#ifdef __cplusplus
}
#endif

/*
 * spike_screen.h - the one test screen of the cycle-19 IDF spikes (plan 19 rev 2 section 5.6),
 * shared by the S3 and the P4 spike. LVGL only: no ESP-IDF, FreeRTOS or board name in here.
 *
 * Every function must be called with the LVGL lock held (esp_lvgl_port: lvgl_port_lock()).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *board;           /* printed in the header line, e.g. "s3_jc4827w543" */
    int32_t rot_deg;             /* display rotation in degrees, printed in the header line */
    uint64_t (*now_us)(void);    /* microsecond clock for the frame-time figures */
} spike_screen_cfg_t;

typedef struct {
    uint32_t frames;             /* frames that rendered something during the window */
    uint32_t render_us_avg;      /* refresh time minus flush time, per frame */
    uint32_t flush_us_avg;       /* flush_cb call plus wait for the flush to finish, per frame */
    uint32_t fps_x10;            /* frames * 10 per second of the window */
} spike_screen_stats_t;

/* Build the screen on `disp` (its active screen). */
void spike_screen_create(lv_display_t *disp, const spike_screen_cfg_t *cfg);

/* Last pointer state seen by the screen (from the first pointer input device). */
bool spike_screen_touch(int32_t *x, int32_t *y);

/* Start a whole-screen invalidation window of `window_ms` (section 5.6: 5 s once after boot). */
void spike_screen_measure_start(uint32_t window_ms);

/* True once, when the window has ended; fills `out`. */
bool spike_screen_measure_done(spike_screen_stats_t *out);

#ifdef __cplusplus
}
#endif

/*
 * spike_screen.c - the one test screen of the cycle-19 IDF spikes (plan 19 rev 2 section 5.6).
 *
 * Shows: board name and "<w>x<h> rot=<deg>"; a named marker in each corner (TL, TR, BL, BR);
 * four colour bars red, green, blue, white on black (colour order and byte order); a label
 * "x=<n> y=<n> pressed|released"; a dot that follows the finger; a counter that advances once a
 * second; the last frame time. Every size is derived from the display resolution, so the same
 * file serves 480x272 and 1280x800.
 *
 * Timing (ROT line of section 5.6), from the LVGL 9.2.2 display events sent by lv_refr.c:
 *   frame  = LV_EVENT_REFR_START -> LV_EVENT_REFR_READY, counted only when LV_EVENT_RENDER_START
 *            was seen in between (something was drawn);
 *   flush  = sum of (LV_EVENT_FLUSH_START -> LV_EVENT_FLUSH_FINISH)     the flush_cb call
 *          + sum of (LV_EVENT_FLUSH_WAIT_START -> LV_EVENT_FLUSH_WAIT_FINISH) waiting for it;
 *   render = frame - flush.
 * The refresh rate is bounded by the LVGL refresh period (CONFIG_LV_DEF_REFR_PERIOD).
 *
 * LVGL only. All functions run with the LVGL lock held (the caller's responsibility); the event
 * and timer callbacks run inside lv_timer_handler(), i.e. in the LVGL task.
 */
#include "spike_screen.h"

#include <stddef.h>

#define MARKERS 4
#define BARS    4

static spike_screen_cfg_t s_cfg;
static lv_obj_t *s_touch_label;
static lv_obj_t *s_dot;
static lv_obj_t *s_count_label;
static lv_obj_t *s_frame_label;
static int32_t s_dot_r;
static uint32_t s_seconds;

static bool s_pressed;
static int32_t s_x;
static int32_t s_y;

/* Frame timing, written by the display event callback. */
static uint64_t s_t_refr;
static uint64_t s_t_flush;
static uint64_t s_t_wait;
static uint64_t s_flush_acc;
static bool s_rendered;
static uint32_t s_last_frame_us;

/* Measurement window. */
static bool s_measuring;
static bool s_done;
static uint64_t s_win_start;
static uint64_t s_win_end;
static uint32_t s_frames;
static uint64_t s_sum_frame;
static uint64_t s_sum_flush;
static spike_screen_stats_t s_result;

static void disp_event_cb(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    const uint64_t now = s_cfg.now_us();

    switch (code) {
    case LV_EVENT_REFR_START:
        s_t_refr = now;
        s_flush_acc = 0;
        s_rendered = false;
        break;
    case LV_EVENT_RENDER_START:
        s_rendered = true;
        break;
    case LV_EVENT_FLUSH_START:
        s_t_flush = now;
        break;
    case LV_EVENT_FLUSH_FINISH:
        s_flush_acc += now - s_t_flush;
        break;
    case LV_EVENT_FLUSH_WAIT_START:
        s_t_wait = now;
        break;
    case LV_EVENT_FLUSH_WAIT_FINISH:
        s_flush_acc += now - s_t_wait;
        break;
    case LV_EVENT_REFR_READY:
        if (s_rendered) {
            const uint64_t frame = now - s_t_refr;
            s_last_frame_us = (uint32_t)frame;
            if (s_measuring) {
                s_frames++;
                s_sum_frame += frame;
                s_sum_flush += s_flush_acc;
            }
        }
        break;
    default:
        break;
    }
}

static void measure_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_measuring) {
        return;
    }
    const uint64_t now = s_cfg.now_us();
    if (now < s_win_end) {
        lv_obj_invalidate(lv_screen_active());
        return;
    }
    s_measuring = false;
    const uint64_t span = now - s_win_start;
    s_result.frames = s_frames;
    if (s_frames > 0) {
        const uint64_t frame_avg = s_sum_frame / s_frames;
        const uint64_t flush_avg = s_sum_flush / s_frames;
        s_result.flush_us_avg = (uint32_t)flush_avg;
        s_result.render_us_avg = (uint32_t)(frame_avg > flush_avg ? frame_avg - flush_avg : 0);
    } else {
        s_result.flush_us_avg = 0;
        s_result.render_us_avg = 0;
    }
    s_result.fps_x10 = span > 0 ? (uint32_t)(((uint64_t)s_frames * 10000000ULL) / span) : 0;
    s_done = true;
}

static void touch_timer_cb(lv_timer_t *t)
{
    (void)t;
    lv_indev_t *indev = lv_indev_get_next(NULL);
    while (indev != NULL && lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) {
        indev = lv_indev_get_next(indev);
    }
    if (indev == NULL) {
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const bool pressed = lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED;
    if (pressed == s_pressed && p.x == s_x && p.y == s_y) {
        return;
    }
    s_pressed = pressed;
    s_x = p.x;
    s_y = p.y;
    lv_label_set_text_fmt(s_touch_label, "x=%d y=%d %s", (int)s_x, (int)s_y, pressed ? "pressed" : "released");
    if (pressed) {
        lv_obj_set_pos(s_dot, s_x - s_dot_r, s_y - s_dot_r);
        lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static void second_timer_cb(lv_timer_t *t)
{
    (void)t;
    s_seconds++;
    lv_label_set_text_fmt(s_count_label, "t=%u s", (unsigned)s_seconds);
    lv_label_set_text_fmt(s_frame_label, "frame %u us", (unsigned)s_last_frame_us);
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

void spike_screen_create(lv_display_t *disp, const spike_screen_cfg_t *cfg)
{
    s_cfg = *cfg;
    const int32_t w = lv_display_get_horizontal_resolution(disp);
    const int32_t h = lv_display_get_vertical_resolution(disp);
    const int32_t pad = h / 40 > 2 ? h / 40 : 2;
    const lv_color_t white = lv_color_white();
    const lv_font_t *small = &lv_font_montserrat_14;
    const lv_font_t *large = &lv_font_montserrat_28;

    lv_obj_t *scr = lv_display_get_screen_active(disp);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* Header: board name, resolution and rotation. */
    lv_obj_t *hdr = make_label(scr, large, white);
    lv_label_set_text_fmt(hdr, "%s", cfg->board);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, pad);
    lv_obj_t *res = make_label(scr, small, white);
    lv_label_set_text_fmt(res, "%dx%d rot=%d", (int)w, (int)h, (int)cfg->rot_deg);
    lv_obj_align_to(res, hdr, LV_ALIGN_OUT_BOTTOM_MID, 0, pad);

    /* Corner markers, each named, with a border so the exact corner is visible. */
    static const char *const names[MARKERS] = {"TL", "TR", "BL", "BR"};
    static const lv_align_t where[MARKERS] = {LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT,
                                              LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_RIGHT};
    for (int i = 0; i < MARKERS; i++) {
        lv_obj_t *m = make_label(scr, large, white);
        lv_label_set_text(m, names[i]);
        lv_obj_set_style_border_color(m, lv_palette_main(LV_PALETTE_YELLOW), 0);
        lv_obj_set_style_border_width(m, pad / 2 > 1 ? pad / 2 : 1, 0);
        lv_obj_set_style_pad_all(m, pad, 0);
        lv_obj_align(m, where[i], 0, 0);
    }

    /* Colour bars, left to right: red, green, blue, white. */
    const lv_color_t bar_color[BARS] = {lv_color_make(0xFF, 0, 0), lv_color_make(0, 0xFF, 0),
                                        lv_color_make(0, 0, 0xFF), lv_color_make(0xFF, 0xFF, 0xFF)};
    const int32_t bar_w = w / 6;
    const int32_t bar_h = h / 6;
    const int32_t bars_x = (w - BARS * bar_w) / 2;
    const int32_t bars_y = h * 3 / 10;
    for (int i = 0; i < BARS; i++) {
        lv_obj_t *b = lv_obj_create(scr);
        lv_obj_remove_style_all(b);
        lv_obj_set_size(b, bar_w, bar_h);
        lv_obj_set_pos(b, bars_x + i * bar_w, bars_y);
        lv_obj_set_style_bg_color(b, bar_color[i], 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    }

    /* Touch readout, counter, frame time. */
    s_touch_label = make_label(scr, large, white);
    lv_label_set_text(s_touch_label, "x=0 y=0 released");
    lv_obj_align(s_touch_label, LV_ALIGN_TOP_MID, 0, bars_y + bar_h + pad);
    s_count_label = make_label(scr, small, white);
    lv_label_set_text(s_count_label, "t=0 s");
    lv_obj_align_to(s_count_label, s_touch_label, LV_ALIGN_OUT_BOTTOM_MID, 0, pad);
    s_frame_label = make_label(scr, small, white);
    lv_label_set_text(s_frame_label, "frame 0 us");
    lv_obj_align_to(s_frame_label, s_count_label, LV_ALIGN_OUT_BOTTOM_MID, 0, pad);

    /* The dot that follows the finger (hidden while released). */
    s_dot_r = h / 24 > 4 ? h / 24 : 4;
    s_dot = lv_obj_create(scr);
    lv_obj_remove_style_all(s_dot);
    lv_obj_set_size(s_dot, 2 * s_dot_r, 2 * s_dot_r);
    lv_obj_set_style_radius(s_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_dot, lv_palette_main(LV_PALETTE_ORANGE), 0);
    lv_obj_set_style_bg_opa(s_dot, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);

    static const lv_event_code_t codes[] = {LV_EVENT_REFR_START, LV_EVENT_RENDER_START, LV_EVENT_FLUSH_START,
                                            LV_EVENT_FLUSH_FINISH, LV_EVENT_FLUSH_WAIT_START,
                                            LV_EVENT_FLUSH_WAIT_FINISH, LV_EVENT_REFR_READY};
    for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
        lv_display_add_event_cb(disp, disp_event_cb, codes[i], NULL);
    }

    lv_timer_create(touch_timer_cb, 20, NULL);
    lv_timer_create(second_timer_cb, 1000, NULL);
    lv_timer_create(measure_timer_cb, 5, NULL);
}

bool spike_screen_touch(int32_t *x, int32_t *y)
{
    *x = s_x;
    *y = s_y;
    return s_pressed;
}

void spike_screen_measure_start(uint32_t window_ms)
{
    s_frames = 0;
    s_sum_frame = 0;
    s_sum_flush = 0;
    s_done = false;
    s_win_start = s_cfg.now_us();
    s_win_end = s_win_start + (uint64_t)window_ms * 1000ULL;
    s_measuring = true;
    lv_obj_invalidate(lv_screen_active());
}

bool spike_screen_measure_done(spike_screen_stats_t *out)
{
    if (!s_done) {
        return false;
    }
    s_done = false;
    *out = s_result;
    return true;
}

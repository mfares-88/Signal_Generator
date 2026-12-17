/*
 * main.c - cycle-19 ESP-IDF spike for the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 (chip v1.3),
 * plan 19 rev 2 sections 5.1-5.9. Powers the MIPI D-PHY, starts the JD9365 panel through
 * esp_lcd_jd9365 with the Waveshare 10.1" table (jd9365_init.h), switches the backlight on, reads
 * the GT9271 with the GT911 driver, rotates the LVGL display in software (SPIKE_ROTATION) in the
 * esp_lvgl_port mode chosen by SPIKE_DSI_MODE, shows the shared test screen and prints the serial
 * lines of section 5.6.
 *
 * Flash safety (section 5.4): starts no radio; calls nothing that reads, writes or erases NVS, a
 * file system or raw flash.
 *
 * APIs used, each checked against the source on disk (ESP-IDF v6.0.2 and this project's
 * managed_components after `idf.py reconfigure`, 2026-12-17):
 *   esp_ldo_acquire_channel, esp_ldo_channel_config_t   components/esp_hw_support/ldo/include/esp_ldo_regulator.h
 *   esp_lcd_new_dsi_bus, esp_lcd_dsi_bus_config_t, esp_lcd_new_panel_io_dbi, esp_lcd_dbi_io_config_t,
 *   esp_lcd_dpi_panel_config_t, esp_lcd_dpi_panel_enable_dma2d   components/esp_lcd/dsi/include/esp_lcd_mipi_dsi.h
 *   esp_lcd_panel_reset/init/disp_on_off                  components/esp_lcd/include/esp_lcd_panel_ops.h
 *   ledc_timer_config, ledc_channel_config, ledc_set_duty, ledc_update_duty  components/esp_driver_ledc/include/driver/ledc.h
 *   i2c_new_master_bus, i2c_master_probe                  components/esp_driver_i2c/include/driver/i2c_master.h
 *   efuse_hal_get_major/minor_chip_version                components/hal/include/hal/efuse_hal.h
 *   esp_lcd_new_panel_jd9365, jd9365_vendor_config_t, JD9365_800_1280_PANEL_60HZ_DPI_CONFIG_CF
 *                                                         espressif__esp_lcd_jd9365 2.0.2 include/esp_lcd_jd9365.h
 *   lvgl_port_init, lvgl_port_add_disp_dsi, lvgl_port_display_dsi_cfg_t, lvgl_port_lock/unlock
 *                                                         espressif__esp_lvgl_port 2.7.2 include/
 *   esp_lcd_touch_new_i2c_gt911, ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG, esp_lcd_touch_read_data/get_data
 *                                                         espressif__esp_lcd_touch_gt911 1.2.2, espressif__esp_lcd_touch 1.2.1
 *   lv_display_set_rotation, lv_indev_create/set_type/set_read_cb/set_display   lvgl__lvgl 9.2.2
 */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"
#include "driver/i2c_master.h"
#include "esp_ldo_regulator.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_jd9365.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lvgl_port.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "esp_idf_version.h"
#include "hal/efuse_hal.h"
#include "lvgl.h"

#include "spike_pins.h"
#include "jd9365_init.h"
#include "spike_screen.h"

#define SPIKE_BOARD      "p4_waveshare10"
#define SPIKE_ROT_DEG    CONFIG_SPIKE_ROTATION
#define MEASURE_MS       5000
#define MONITOR_MS       200    /* TOUCH lines at most 5 a second */
#define PROBE_TIMEOUT_MS 50
/* LVGL draw buffer height in lines of the long side (1280 px); spike choice, not a board fact.
 * The partial modes allocate three buffers of this size from internal DMA-capable RAM (two draw
 * buffers and the rotation buffer, or the PPA output buffer). Measured on the board just before
 * lvgl_port_add_disp_dsi (fix round, 2026-12-17): RETENT_RAM largest free block 102,400 B, main
 * L2MEM region largest 286,720 B; at 40 lines (102,400 B each) the third buffer did not fit and
 * esp_lvgl_port 2.7.2 then returned a display whose context it had freed (see lvgl_bufs_fit()).
 * 32 lines = 81,920 B each: one in RETENT_RAM, two in L2MEM. */
#define LCD_DRAW_LINES   32

#if CONFIG_SPIKE_DSI_MODE_TEAR_FULL
#define SPIKE_ROT_MODE   "tear_full"
#define MODE_AVOID_TEAR  1
#define MODE_FULL        1
#define MODE_DIRECT      0
#elif CONFIG_SPIKE_DSI_MODE_TEAR_DIRECT
#define SPIKE_ROT_MODE   "tear_direct"
#define MODE_AVOID_TEAR  1
#define MODE_FULL        0
#define MODE_DIRECT      1
#elif CONFIG_SPIKE_DSI_MODE_PARTIAL_PPA
#define SPIKE_ROT_MODE   "partial_ppa"
#define MODE_AVOID_TEAR  0
#define MODE_FULL        0
#define MODE_DIRECT      0
#else
#define SPIKE_ROT_MODE   "partial_swrot"
#define MODE_AVOID_TEAR  0
#define MODE_FULL        0
#define MODE_DIRECT      0
#endif
#define MODE_DPI_FBS     (MODE_AVOID_TEAR ? 2 : 1)

static esp_lcd_touch_handle_t s_touch;

static uint64_t now_us(void)
{
    return (uint64_t)esp_timer_get_time();
}

static esp_err_t backlight_start(void)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = (ledc_timer_bit_t)LCD_BL_PWM_BITS,
        .timer_num = (ledc_timer_t)LCD_BL_LEDC_TIMER,
        .freq_hz = LCD_BL_PWM_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        return err;
    }
    const ledc_channel_config_t ch_cfg = {
        .gpio_num = PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = (ledc_channel_t)LCD_BL_LEDC_CHANNEL,
        .timer_sel = (ledc_timer_t)LCD_BL_LEDC_TIMER,
        .duty = LCD_BL_ON_LEVEL ? 0 : (1U << LCD_BL_PWM_BITS) - 1U,   /* off until the panel runs */
        .hpoint = 0,
    };
    return ledc_channel_config(&ch_cfg);
}

static esp_err_t backlight_on(void)
{
    const uint32_t duty = LCD_BL_ON_LEVEL ? (1U << LCD_BL_PWM_BITS) - 1U : 0;  /* BSP "100 %" */
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)LCD_BL_LEDC_CHANNEL, duty);
    return err == ESP_OK ? ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)LCD_BL_LEDC_CHANNEL) : err;
}

static esp_err_t lcd_start(esp_lcd_panel_io_handle_t *out_io, esp_lcd_panel_handle_t *out_panel)
{
    /* VDD_MIPI_DPHY from the on-chip LDO (the handle is kept for the life of the program). */
    static esp_ldo_channel_handle_t s_phy_ldo;
    const esp_ldo_channel_config_t ldo_cfg = {
        .chan_id = LCD_DSI_PHY_LDO_CHAN,
        .voltage_mv = LCD_DSI_PHY_LDO_MV,
    };
    esp_err_t err = esp_ldo_acquire_channel(&ldo_cfg, &s_phy_ldo);
    if (err != ESP_OK) {
        return err;
    }

    esp_lcd_dsi_bus_handle_t bus = NULL;
    const esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id = 0,
        .num_data_lanes = LCD_DSI_LANES,
        .phy_clk_src = 0,                 /* driver default, as the BSP */
        .lane_bit_rate_mbps = LCD_DSI_LANE_MBPS,
    };
    err = esp_lcd_new_dsi_bus(&bus_cfg, &bus);
    if (err != ESP_OK) {
        return err;
    }
    const esp_lcd_dbi_io_config_t dbi_cfg = {
        .virtual_channel = 0,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    err = esp_lcd_new_panel_io_dbi(bus, &dbi_cfg, out_io);
    if (err != ESP_OK) {
        return err;
    }

    static esp_lcd_dpi_panel_config_t dpi_cfg = JD9365_800_1280_PANEL_60HZ_DPI_CONFIG_CF(LCD_COLOR_FMT_RGB565);
    dpi_cfg.num_fbs = MODE_DPI_FBS;
    static jd9365_vendor_config_t vendor_cfg = {
        .init_cmds = jd9365_init_cmds,
        .init_cmds_size = (uint16_t)JD9365_INIT_CMDS_COUNT,
    };
    vendor_cfg.mipi_config.dsi_bus = bus;
    vendor_cfg.mipi_config.dpi_config = &dpi_cfg;
    vendor_cfg.mipi_config.lane_num = LCD_DSI_LANES;
    const esp_lcd_panel_dev_config_t dev_cfg = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = LCD_BITS_PER_PIXEL,
        .flags = {
            .reset_active_high = LCD_RST_ACTIVE_HIGH,
        },
        .vendor_config = &vendor_cfg,
    };
    err = esp_lcd_new_panel_jd9365(*out_io, &dev_cfg, out_panel);
    if (err != ESP_OK) {
        return err;
    }
    /* DMA2D copies LVGL draw buffers into the DPI frame buffer (esp_lcd_jd9365 2.0.2 changelog:
     * from IDF 6.0 only through this call; IDF example mipi_dsi enables it before reset/init). */
    err = esp_lcd_dpi_panel_enable_dma2d(*out_panel);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_lcd_panel_reset(*out_panel);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_lcd_panel_init(*out_panel);
    if (err != ESP_OK) {
        return err;
    }
    return esp_lcd_panel_disp_on_off(*out_panel, true);
}

static esp_err_t touch_start(uint8_t *out_addr)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = TOUCH_I2C_PORT_NUM,
        .sda_io_num = PIN_TOUCH_SDA,
        .scl_io_num = PIN_TOUCH_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags = {
            .enable_internal_pullup = 1,
        },
    };
    i2c_master_bus_handle_t bus = NULL;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus);
    if (err != ESP_OK) {
        return err;
    }
    /* Probe order of the BSP: 0x5D, then 0x14. */
    uint8_t addr = TOUCH_I2C_ADDR;
    if (i2c_master_probe(bus, TOUCH_I2C_ADDR, PROBE_TIMEOUT_MS) != ESP_OK) {
        addr = TOUCH_I2C_ADDR_ALT;
        err = i2c_master_probe(bus, TOUCH_I2C_ADDR_ALT, PROBE_TIMEOUT_MS);
        if (err != ESP_OK) {
            return err;
        }
    }
    *out_addr = addr;

    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_cfg.dev_addr = addr;
    io_cfg.scl_speed_hz = TOUCH_I2C_HZ;
    esp_lcd_panel_io_handle_t io = NULL;
    err = esp_lcd_new_panel_io_i2c(bus, &io_cfg, &io);
    if (err != ESP_OK) {
        return err;
    }
    /* RST and INT are not connected, so the driver skips its address-select reset. */
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = LCD_H_RES,
        .y_max = LCD_V_RES,
        .rst_gpio_num = PIN_TOUCH_RST,
        .int_gpio_num = PIN_TOUCH_INT,
        .levels = {
            .reset = TOUCH_RST_ACTIVE_LEVEL,
            .interrupt = 0,
        },
        .flags = {
            .swap_xy = TOUCH_SWAP_XY,
            .mirror_x = TOUCH_MIRROR_X,
            .mirror_y = TOUCH_MIRROR_Y,
        },
    };
    return esp_lcd_touch_new_i2c_gt911(io, &tp_cfg, &s_touch);
}

/* LVGL pointer read. esp_lvgl_port 2.7.2's own touch read wraps the reads in ESP_ERROR_CHECK, so
 * one failed I2C read would abort; 2.9.3 reports it as released. This callback does the latter.
 * Raw native coordinates: LVGL 9.2.2 applies the display rotation (lv_indev.c:677-684). */
static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    esp_lcd_touch_point_data_t pt[1];
    uint8_t cnt = 0;
    if (esp_lcd_touch_read_data(s_touch) != ESP_OK ||
        esp_lcd_touch_get_data(s_touch, pt, &cnt, 1) != ESP_OK) {
        cnt = 0;
    }
    if (cnt > 0) {
        data->point.x = pt[0].x;
        data->point.y = pt[0].y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

/* Pre-flight of the port's buffer allocations. esp_lvgl_port 2.7.2 lvgl_port_add_disp_priv
 * (src/lvgl9/esp_lvgl_port_disp.c) creates the lv_display_t (line 362) before it allocates the
 * rotation buffer (lines 440-442). When that allocation fails it jumps to `err` (line 448), frees
 * the draw buffers and the display context, and still returns the display (non-NULL, line 470),
 * so LVGL then flushes through freed memory: garbage flags (swap_xy on the DPI panel), a DMA2D
 * write-back of a stale buffer, xSemaphoreTake on a NULL trans_sem -> assert -> reset loop. In PPA
 * mode the same shortage is an assert (lcd_ppa.c:61). So the spike makes the same buffer
 * allocations, in the same order with the same calls and caps, frees them, and calls the port only
 * when all of them succeeded (freed blocks coalesce, so the port's allocations then fit as well). */
static bool lvgl_bufs_fit(uint32_t buf_bytes)
{
    if (MODE_AVOID_TEAR) {
        return true;    /* the port uses the two DPI frame buffers, allocates no draw buffer */
    }
    void *b1 = heap_caps_aligned_alloc(CONFIG_LV_DRAW_BUF_ALIGN, buf_bytes, MALLOC_CAP_DMA);
    void *b2 = heap_caps_aligned_alloc(CONFIG_LV_DRAW_BUF_ALIGN, buf_bytes, MALLOC_CAP_DMA);
#if CONFIG_LVGL_PORT_ENABLE_PPA
    const uint32_t rot_bytes = (buf_bytes + CONFIG_CACHE_L2_CACHE_LINE_SIZE - 1U) &
                               ~(uint32_t)(CONFIG_CACHE_L2_CACHE_LINE_SIZE - 1U);
    void *b3 = heap_caps_aligned_calloc(CONFIG_CACHE_L2_CACHE_LINE_SIZE, rot_bytes, 1, MALLOC_CAP_DMA);
#else
    void *b3 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA);
#endif
    const bool ok = (b1 != NULL) && (b2 != NULL) && (b3 != NULL);
    heap_caps_free(b3);
    heap_caps_free(b2);
    heap_caps_free(b1);
    return ok;
}

static void print_heap(void)
{
    printf("HEAP internal_free=%u psram_free=%u\n",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void app_main(void)
{
    const esp_err_t bl_err = backlight_start();
    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_handle_t panel = NULL;
    const esp_err_t lcd_err = lcd_start(&io, &panel);
    if (bl_err == ESP_OK) {
        backlight_on();
    }
    uint8_t touch_addr = 0;
    const esp_err_t touch_err = touch_start(&touch_addr);

    const bool landscape = (SPIKE_ROT_DEG == 90 || SPIKE_ROT_DEG == 270);
    const int w = landscape ? LCD_V_RES : LCD_H_RES;
    const int h = landscape ? LCD_H_RES : LCD_V_RES;
    printf("SPIKE board=%s idf=%s lvgl=%d.%d.%d chip_rev=%u.%u res=%dx%d rot=%d psram=%u\n",
           SPIKE_BOARD, esp_get_idf_version(), LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
           (unsigned)efuse_hal_get_major_chip_version(), (unsigned)efuse_hal_get_minor_chip_version(),
           w, h, SPIKE_ROT_DEG, (unsigned)esp_psram_get_size());
    if (lcd_err != ESP_OK) {
        printf("SPIKE display=fail err=%s touch=%s bl=%s\n", esp_err_to_name(lcd_err),
               touch_err == ESP_OK ? "ok" : "absent", bl_err == ESP_OK ? "on" : "fail");
        print_heap();
        return;
    }

    const lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_ERROR_CHECK(lvgl_port_init(&port_cfg));

    const uint32_t buf_px = MODE_AVOID_TEAR ? (uint32_t)LCD_H_RES * LCD_V_RES : (uint32_t)LCD_V_RES * LCD_DRAW_LINES;
    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io,
        .panel_handle = panel,
        .buffer_size = buf_px,
        .double_buffer = true,
        .hres = LCD_H_RES,
        .vres = LCD_V_RES,
        .monochrome = false,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .flags = {
            .buff_dma = 1,
            .buff_spiram = 0,
            .sw_rotate = MODE_AVOID_TEAR ? 0 : 1,
            .swap_bytes = LCD_SWAP_BYTES,
            .full_refresh = MODE_FULL,
            .direct_mode = MODE_DIRECT,
        },
    };
    const lvgl_port_display_dsi_cfg_t dsi_cfg = {
        .flags = {
            .avoid_tearing = MODE_AVOID_TEAR,
        },
    };
    const bool bufs_fit = lvgl_bufs_fit(buf_px * 2U);
    lv_display_t *disp = bufs_fit ? lvgl_port_add_disp_dsi(&disp_cfg, &dsi_cfg) : NULL;

    if (disp != NULL) {
        lvgl_port_lock(0);
        lv_display_set_rotation(disp, SPIKE_ROT_DEG == 90 ? LV_DISPLAY_ROTATION_90
                                      : SPIKE_ROT_DEG == 270 ? LV_DISPLAY_ROTATION_270 : LV_DISPLAY_ROTATION_0);
        if (touch_err == ESP_OK) {
            lv_indev_t *indev = lv_indev_create();
            lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
            lv_indev_set_read_cb(indev, touch_read_cb);
            lv_indev_set_display(indev, disp);
        }
        const spike_screen_cfg_t scr_cfg = {
            .board = SPIKE_BOARD,
            .rot_deg = SPIKE_ROT_DEG,
            .now_us = now_us,
        };
        spike_screen_create(disp, &scr_cfg);
        spike_screen_measure_start(MEASURE_MS);
        lvgl_port_unlock();
    }

    printf("SPIKE display=%s touch=%s bl=%s\n", disp != NULL ? "ok" : "fail",
           touch_err == ESP_OK ? "ok" : "absent", bl_err == ESP_OK ? "on" : "fail");
    /* rot_buf_bytes: the port allocates the rotation (or PPA output) buffer whenever
     * flags.sw_rotate is set, so in the partial modes also at rotation 0. */
    printf("FB mode=%s lvgl_bufs=%d lvgl_buf_bytes=%u rot_buf_bytes=%u dpi_fbs=%d dpi_fb_bytes=%u"
           " dma2d=1 touch_addr=0x%02X bufs_fit=%d\n",
           SPIKE_ROT_MODE, MODE_AVOID_TEAR ? 0 : 2, MODE_AVOID_TEAR ? 0U : (unsigned)(buf_px * 2U),
           MODE_AVOID_TEAR ? 0U : (unsigned)(buf_px * 2U), MODE_DPI_FBS,
           (unsigned)(LCD_H_RES * LCD_V_RES * 2U), (unsigned)touch_addr, bufs_fit ? 1 : 0);
    print_heap();
    if (disp == NULL) {
        return;
    }

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(MONITOR_MS));
        int32_t x = 0;
        int32_t y = 0;
        spike_screen_stats_t st;
        lvgl_port_lock(0);
        const bool pressed = spike_screen_touch(&x, &y);
        const bool done = spike_screen_measure_done(&st);
        lvgl_port_unlock();
        if (pressed) {
            printf("TOUCH x=%d y=%d\n", (int)x, (int)y);
        }
        if (done) {
            printf("ROT mode=%s rot=%d frames=%u render_us_avg=%u flush_us_avg=%u fps_x10=%u\n",
                   SPIKE_ROT_MODE, SPIKE_ROT_DEG, (unsigned)st.frames, (unsigned)st.render_us_avg,
                   (unsigned)st.flush_us_avg, (unsigned)st.fps_x10);
            print_heap();
        }
    }
}

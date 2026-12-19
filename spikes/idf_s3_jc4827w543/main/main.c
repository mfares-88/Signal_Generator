/*
 * main.c - cycle-19 ESP-IDF spike for the Guition JC4827W543 (ESP32-S3 N4R8), plan 19 rev 2
 * sections 5.1-5.6. Lights the NV3041A QSPI panel through esp_lcd_st77916 with the Arduino_GFX
 * start-up (nv3041_init.h), reads the GT911, shows the shared test screen and prints the serial
 * lines of section 5.6.
 *
 * Flash safety (section 5.4, invariant I10): this program starts no radio and calls nothing that
 * reads, writes or erases NVS, a file system or raw flash. It runs from the main project's
 * partition table without touching the nvs or spiffs partitions.
 *
 * APIs used, each checked against the source on disk (ESP-IDF v6.0.2 and this project's
 * managed_components after `idf.py reconfigure`):
 *   spi_bus_initialize, spi_bus_config_t     components/esp_driver_spi/include/driver/spi_common.h
 *   esp_lcd_new_panel_io_spi, ..._spi_config_t components/esp_lcd/include/esp_lcd_io_spi.h
 *   esp_lcd_new_panel_io_i2c, ..._i2c_config_t components/esp_lcd/include/esp_lcd_io_i2c.h
 *   esp_lcd_panel_dev_config_t                 components/esp_lcd/include/esp_lcd_panel_dev.h
 *   esp_lcd_panel_reset/init/invert_color/mirror components/esp_lcd/include/esp_lcd_panel_ops.h
 *   i2c_new_master_bus, i2c_master_bus_config_t components/esp_driver_i2c/include/driver/i2c_master.h
 *   efuse_hal_get_major/minor_chip_version     components/hal/include/hal/efuse_hal.h
 *   esp_psram_get_size                          components/esp_psram/include/esp_psram.h
 *   esp_lcd_new_panel_st77916, st77916_vendor_config_t  espressif__esp_lcd_st77916 2.0.2 include/esp_lcd_st77916.h
 *   lvgl_port_init/add_disp/add_touch/lock/unlock       espressif__esp_lvgl_port 2.9.3 include/
 *   esp_lcd_touch_new_i2c_gt911, esp_lcd_touch_io_gt911_config_t  espressif__esp_lcd_touch_gt911 1.2.2
 *   esp_lcd_touch_config_t                      espressif__esp_lcd_touch 1.2.1 include/esp_lcd_touch.h
 */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_panel_dev.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lvgl_port.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "esp_idf_version.h"
#include "hal/efuse_hal.h"
#include "lvgl.h"

#include "spike_pins.h"
#include "nv3041_init.h"
#include "spike_screen.h"

#define SPIKE_BOARD      "s3_jc4827w543"
#define SPIKE_ROT_DEG    0
#define SPIKE_ROT_MODE   "partial"
#define MEASURE_MS       5000
#define MONITOR_MS       200    /* TOUCH lines at most 5 a second */
#define LCD_SPI_HOST     SPI2_HOST
#define TOUCH_I2C_PORT   I2C_NUM_0

static uint64_t now_us(void)
{
    return (uint64_t)esp_timer_get_time();
}

static esp_err_t lcd_start(esp_lcd_panel_io_handle_t *out_io, esp_lcd_panel_handle_t *out_panel)
{
    const spi_bus_config_t bus_cfg = {
        .sclk_io_num = PIN_LCD_SCLK,
        .data0_io_num = PIN_LCD_D0,
        .data1_io_num = PIN_LCD_D1,
        .data2_io_num = PIN_LCD_D2,
        .data3_io_num = PIN_LCD_D3,
        .data4_io_num = PIN_NONE,
        .data5_io_num = PIN_NONE,
        .data6_io_num = PIN_NONE,
        .data7_io_num = PIN_NONE,
        .max_transfer_sz = LCD_H_RES * LCD_DRAW_LINES * (int)sizeof(uint16_t),
    };
    esp_err_t err = spi_bus_initialize(LCD_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        return err;
    }

    /* QSPI panel IO as ST77916_PANEL_IO_QSPI_CONFIG of esp_lcd_st77916 2.0.2, at the Arduino clock. */
    const esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = PIN_LCD_CS,
        .dc_gpio_num = PIN_NONE,
        .spi_mode = 0,
        .pclk_hz = LCD_PCLK_HZ,
        .trans_queue_depth = 10,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags = {
            .quad_mode = true,
        },
    };
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST, &io_cfg, out_io);
    if (err != ESP_OK) {
        return err;
    }

    static const st77916_vendor_config_t vendor_cfg = {
        .init_cmds = nv3041_init_cmds,
        .init_cmds_size = (uint16_t)NV3041_INIT_CMDS_COUNT,
        .flags = {
            .use_qspi_interface = 1,
        },
    };
    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = (void *)&vendor_cfg,
    };
    err = esp_lcd_new_panel_st77916(*out_io, &panel_cfg, out_panel);
    if (err != ESP_OK) {
        return err;
    }

    /* Step 1: no reset line, so the driver sends SWRESET (0x01) and waits 120 ms. */
    err = esp_lcd_panel_reset(*out_panel);
    if (err != ESP_OK) {
        return err;
    }
    /* Step 2: the Arduino_GFX table (ends SLPOUT + 120 ms, DISPON + 100 ms). */
    err = esp_lcd_panel_init(*out_panel);
    if (err != ESP_OK) {
        return err;
    }
    /* Step 3: INVON (0x21) for the IPS panel. */
    err = esp_lcd_panel_invert_color(*out_panel, LCD_INVERT != 0);
    if (err != ESP_OK) {
        return err;
    }
    /* Step 4: MADCTL = LCD_MADCTL (MX and MY bits; MV clear). */
    return esp_lcd_panel_mirror(*out_panel, (LCD_MADCTL & NV3041_MADCTL_MX) != 0,
                                (LCD_MADCTL & NV3041_MADCTL_MY) != 0);
}

static esp_err_t touch_start(esp_lcd_touch_handle_t *out_touch)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = TOUCH_I2C_PORT,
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

    /* Panel IO as ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG() of esp_lcd_touch_gt911 1.2.2, with the
     * address and clock of the Arduino board file. */
    const esp_lcd_panel_io_i2c_config_t io_cfg = {
        .dev_addr = TOUCH_I2C_ADDR,
        .scl_speed_hz = TOUCH_I2C_HZ,
        .control_phase_bytes = 1,
        .dc_bit_offset = 0,
        .lcd_cmd_bits = 16,
        .flags = {
            .disable_control_phase = 1,
        },
    };
    esp_lcd_panel_io_handle_t io = NULL;
    err = esp_lcd_new_panel_io_i2c(bus, &io_cfg, &io);
    if (err != ESP_OK) {
        return err;
    }

    /* With dev_addr in driver_data and both RST and INT given, the driver runs the address
     * selection reset of TAMC_GT911::reset(): RST and INT low, INT low for 0x5D, RST high. */
    static esp_lcd_touch_io_gt911_config_t gt911_cfg = {
        .dev_addr = TOUCH_I2C_ADDR,
    };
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
        .driver_data = &gt911_cfg,
    };
    return esp_lcd_touch_new_i2c_gt911(io, &tp_cfg, out_touch);
}

static void print_heap(void)
{
    printf("HEAP internal_free=%u psram_free=%u\n",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void app_main(void)
{
    /* Backlight off until the panel has been started (the Arduino firmware switches it on after
     * gfx->begin(), display_jc4827w543.cpp:133-141). */
    const gpio_config_t bl_cfg = {
        .pin_bit_mask = 1ULL << PIN_LCD_BL,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&bl_cfg));
    ESP_ERROR_CHECK(gpio_set_level(PIN_LCD_BL, !LCD_BL_ON_LEVEL));

    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_handle_t panel = NULL;
    const esp_err_t lcd_err = lcd_start(&io, &panel);
    ESP_ERROR_CHECK(gpio_set_level(PIN_LCD_BL, LCD_BL_ON_LEVEL));

    esp_lcd_touch_handle_t touch = NULL;
    const esp_err_t touch_err = touch_start(&touch);

    printf("SPIKE board=%s idf=%s lvgl=%d.%d.%d chip_rev=%u.%u res=%dx%d rot=%d psram=%u\n",
           SPIKE_BOARD, esp_get_idf_version(), LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
           (unsigned)efuse_hal_get_major_chip_version(), (unsigned)efuse_hal_get_minor_chip_version(),
           LCD_H_RES, LCD_V_RES, SPIKE_ROT_DEG, (unsigned)esp_psram_get_size());
    if (lcd_err != ESP_OK) {
        printf("SPIKE display=fail err=%s touch=%s bl=on\n", esp_err_to_name(lcd_err),
               touch_err == ESP_OK ? "ok" : "absent");
        print_heap();
        return;
    }

    const lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_ERROR_CHECK(lvgl_port_init(&port_cfg));

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io,
        .panel_handle = panel,
        .buffer_size = LCD_H_RES * LCD_DRAW_LINES,
        .double_buffer = true,
        .hres = LCD_H_RES,
        .vres = LCD_V_RES,
        .monochrome = false,
        /* Rotation 0: the port re-sends swap_xy(false) and mirror(MX, MY), i.e. MADCTL LCD_MADCTL. */
        .rotation = {
            .swap_xy = false,
            .mirror_x = (LCD_MADCTL & NV3041_MADCTL_MX) != 0,
            .mirror_y = (LCD_MADCTL & NV3041_MADCTL_MY) != 0,
        },
        .color_format = LV_COLOR_FORMAT_RGB565,
        .flags = {
            .buff_dma = 1,
            .swap_bytes = 1,   /* the panel takes RGB565 big-endian */
        },
    };
    lv_display_t *disp = lvgl_port_add_disp(&disp_cfg);

    if (touch_err == ESP_OK) {
        const lvgl_port_touch_cfg_t touch_cfg = {
            .disp = disp,
            .handle = touch,
        };
        lvgl_port_add_touch(&touch_cfg);
    }

    const spike_screen_cfg_t scr_cfg = {
        .board = SPIKE_BOARD,
        .rot_deg = SPIKE_ROT_DEG,
        .now_us = now_us,
    };
    lvgl_port_lock(0);
    spike_screen_create(disp, &scr_cfg);
    spike_screen_measure_start(MEASURE_MS);
    lvgl_port_unlock();

    printf("SPIKE display=%s touch=%s bl=on\n", disp != NULL ? "ok" : "fail", touch_err == ESP_OK ? "ok" : "absent");
    print_heap();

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

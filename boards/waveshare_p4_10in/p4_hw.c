/*
 * p4_hw.c - see p4_hw.h. The functions backlight_start, backlight_on, lcd_start, touch_start and
 * touch_read_cb of the cycle-19 spike (spikes/idf_p4_waveshare10/main/main.c, the image of gate U),
 * moved here with the same calls, values and order. Changes: names (p4_ prefix), the spike's
 * MODE_DPI_FBS is 1 (partial mode, plan 21 D6), and the touch handle is file-static here.
 *
 * APIs, checked against the source on disk (ESP-IDF v6.0.2 and idf/managed_components, 2026-12-17):
 *   esp_ldo_acquire_channel                         esp_hw_support/ldo/include/esp_ldo_regulator.h:52
 *   esp_lcd_new_dsi_bus, esp_lcd_new_panel_io_dbi,  esp_lcd/dsi/include/esp_lcd_mipi_dsi.h:46, 82, 278
 *   esp_lcd_dpi_panel_enable_dma2d
 *   esp_lcd_panel_reset/init/disp_on_off            esp_lcd/include/esp_lcd_panel_ops.h
 *   ledc_timer_config, ledc_channel_config, ledc_set_duty, ledc_update_duty   esp_driver_ledc/include/driver/ledc.h
 *   i2c_new_master_bus, i2c_master_probe            esp_driver_i2c/include/driver/i2c_master.h
 *   esp_lcd_new_panel_jd9365, JD9365_800_1280_PANEL_60HZ_DPI_CONFIG_CF   espressif__esp_lcd_jd9365 2.0.2 :64, :130
 *   esp_lcd_touch_new_i2c_gt911, ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG       espressif__esp_lcd_touch_gt911 1.2.2
 *   esp_lcd_touch_read_data, esp_lcd_touch_get_data espressif__esp_lcd_touch 1.2.1 esp_lcd_touch.h:286, 301
 */
#include "p4_hw.h"

#include <stddef.h>

#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_jd9365.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_ldo_regulator.h"

#include "jd9365_init.h"
#include "p4_pins.h"

#define PROBE_TIMEOUT_MS 50
#define DPI_FBS          1   /* partial mode: one DPI frame buffer (spike MODE_DPI_FBS) */

static esp_lcd_touch_handle_t s_touch;

esp_err_t p4_backlight_start(void)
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

esp_err_t p4_backlight_on(void)
{
    const uint32_t duty = LCD_BL_ON_LEVEL ? (1U << LCD_BL_PWM_BITS) - 1U : 0;  /* BSP "100 %" */
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)LCD_BL_LEDC_CHANNEL, duty);
    return err == ESP_OK ? ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)LCD_BL_LEDC_CHANNEL) : err;
}

esp_err_t p4_panel_start(esp_lcd_panel_io_handle_t *out_io, esp_lcd_panel_handle_t *out_panel)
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
    dpi_cfg.num_fbs = DPI_FBS;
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

esp_err_t p4_touch_start(uint8_t *out_addr)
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

/* esp_lvgl_port 2.7.2's own touch read wraps the reads in ESP_ERROR_CHECK, so one failed I2C read
 * would abort; this callback reports it as released (the spike's). Raw native coordinates: LVGL
 * 9.2.2 applies the display rotation (lv_indev.c:677-684). */
void p4_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    esp_lcd_touch_point_data_t pt[1];
    uint8_t cnt = 0;
    if (s_touch == NULL ||
        esp_lcd_touch_read_data(s_touch) != ESP_OK ||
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

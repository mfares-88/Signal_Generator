/*
 * p4_hw.h - display, backlight and touch bring-up of the Waveshare 10.1" board (plan 21 §6.3 step 1),
 * in C because the JD9365 table (jd9365_init.h) uses compound literals, which C++ does not allow.
 * Board-private: used by display_waveshare_p4_10in.cpp only.
 */
#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_types.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* LEDC timer and channel of the backlight, output off. */
esp_err_t p4_backlight_start(void);
/* Backlight at full duty (the BSP's "100 %"). */
esp_err_t p4_backlight_on(void);
/* D-PHY LDO, DSI bus, DBI IO, JD9365 panel (1 DPI frame buffer), DMA2D, reset, init, display on. */
esp_err_t p4_panel_start(esp_lcd_panel_io_handle_t *out_io, esp_lcd_panel_handle_t *out_panel);
/* Touch I2C bus, probe 0x5D then 0x14, GT911 driver. *out_addr = the address that answered. */
esp_err_t p4_touch_start(uint8_t *out_addr);
/* LVGL pointer read callback (raw native coordinates; LVGL applies the display rotation). A failed
 * I2C read is reported as released. Runs in the LVGL task. */
void p4_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data);

#ifdef __cplusplus
}
#endif

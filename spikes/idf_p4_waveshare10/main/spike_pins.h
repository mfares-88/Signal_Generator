/*
 * spike_pins.h - every GPIO and every panel/touch start-up value of the P4 spike (Waveshare
 * ESP32-P4-WIFI6-Touch-LCD-10.1, chip rev v1.3). Plan 19 rev 2 sections 5.5, D16; rows P.7, P.9.
 *
 * This is the only file of the P4 spike in which a GPIO number appears. An unused pin is the
 * named constant PIN_NONE. The signal pins of the future firmware (28-32, 49-52) are not
 * defined, configured, driven or pulled here.
 *
 * Sources (read-only copies, never edited; values copied as data with attribution, 2026-12-17):
 *   [BSP]  waveshare/esp32_p4_wifi6_touch_lcd_x 2.0.4 (Apache-2.0), ESP Component Registry zip
 *          sha256 41a2ec9ed8361b455c067a4bea18e2ca97af64e260c7a2fe608d7ea1b0e2fe05, upstream
 *          waveshareteam/Waveshare-ESP32-components commit fb1948e, path
 *          bsp/esp32_p4_wifi6_touch_lcd_x. Files: include/bsp/esp32_p4_wifi6_touch_lcd_x.h (pins),
 *          include/bsp/display.h (resolution, DSI lanes, LDO), esp32_p4_wifi6_touch_lcd_x.c
 *          (backlight, touch), Kconfig (I2C clock). The 10.1" choice is
 *          CONFIG_BSP_LCD_TYPE_800_1280_10_1_INCH, the BSP default.
 *   [JD]   espressif/esp_lcd_jd9365 2.0.2 (Apache-2.0), include/esp_lcd_jd9365.h.
 *   [M44]  master plan 11 section 4.4 (official schematic PCB Rev1.3).
 */
#pragma once

/* ---- unused pin ---------------------------------------------------------------------- */
#define PIN_NONE        (-1)

/* ---- display, MIPI-DSI (JD9365, 800x1280 native portrait) ------------------------------ */
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.h:47 BSP_LCD_RST GPIO_NUM_27; [M44] "LCD reset GPIO 27" */
#define PIN_LCD_RST     27
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.c:1131-1140 lcd_dev_config sets no flags, i.e. reset_active_high = 0 (active low) */
#define LCD_RST_ACTIVE_HIGH 0
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.h:46 BSP_LCD_BACKLIGHT GPIO_NUM_26; [M44] "Backlight PWM GPIO 26" */
#define PIN_LCD_BL      26
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.c:976-998 LEDC low-speed, 10-bit, 5 kHz, timer 1,
 * channel 1 (Kconfig BSP_DISPLAY_BRIGHTNESS_LEDC_CH default 1); :1013-1031 duty = 1023 * percent / 100,
 * backlight_on() = 100 %, i.e. high duty = bright (active-high PWM). */
#define LCD_BL_PWM_HZ        5000
#define LCD_BL_PWM_BITS      10
#define LCD_BL_LEDC_TIMER    1
#define LCD_BL_LEDC_CHANNEL  1
#define LCD_BL_ON_LEVEL      1
/* Provenance: [BSP] display.h:24-26 (CONFIG_BSP_LCD_TYPE_800_1280_10_1_INCH): H_RES 800, V_RES 1280, lane bit rate 1500 Mbps */
#define LCD_H_RES        800
#define LCD_V_RES        1280
#define LCD_DSI_LANE_MBPS 1500
/* Provenance: [BSP] display.h:37 BSP_LCD_MIPI_DSI_LANE_NUM 2; esp32_p4_wifi6_touch_lcd_x.c:1128 .lane_num = 2 */
#define LCD_DSI_LANES    2
/* Provenance: [BSP] display.h:38-39 BSP_MIPI_DSI_PHY_PWR_LDO_CHAN 3 (LDO_VO3 -> VDD_MIPI_DPHY), 2500 mV;
 * same values in ESP-IDF v6.0.2 examples/peripherals/lcd/mipi_dsi/main/mipi_dsi_lcd_example_main.c:65-66 */
#define LCD_DSI_PHY_LDO_CHAN 3
#define LCD_DSI_PHY_LDO_MV   2500
/* Provenance: [BSP] display.h:19,21 BSP_LCD_BITS_PER_PIXEL 16, BSP_LCD_COLOR_SPACE LCD_RGB_ELEMENT_ORDER_RGB;
 * Kconfig BSP_LCD_COLOR_FORMAT default RGB565; display.h:17 BSP_LCD_BIGENDIAN 0 (no byte swap) */
#define LCD_BITS_PER_PIXEL 16
#define LCD_SWAP_BYTES     0
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.c:1141-1144 new_panel_jd9365, reset, init (table of jd9365_init.h), disp_on_off(true);
 * the BSP never calls invert_color or mirror for this panel. MADCTL stays the value the JD9365
 * driver writes from rgb_ele_order (0x00, esp_lcd_jd9365.c panel_jd9365_init). */
#define LCD_INVERT       0
#define LCD_MADCTL       0x00

/* ---- touch, GT9271 (GT911 driver) over I2C --------------------------------------------- */
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.h:35-36 BSP_I2C_SCL GPIO_NUM_8, BSP_I2C_SDA GPIO_NUM_7; [M44] "I2C SDA 7 / SCL 8" */
#define PIN_TOUCH_SDA   7
#define PIN_TOUCH_SCL   8
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.h:48-49 BSP_LCD_TOUCH_RST / BSP_LCD_TOUCH_INT GPIO_NUM_NC
 * (:1238 comment "Shared with LCD reset": the touch controller is reset with the panel, GPIO 27) */
#define PIN_TOUCH_RST   PIN_NONE
#define PIN_TOUCH_INT   PIN_NONE
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.c:1252-1263 probes ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS (0x5D)
 * first, then ..._ADDRESS_BACKUP (0x14); values from esp_lcd_touch_gt911 1.2.2 include/esp_lcd_touch_gt911.h.
 * With RST and INT not connected the address is the one the controller strapped at power-up. */
#define TOUCH_I2C_ADDR   0x5D
#define TOUCH_I2C_ADDR_ALT 0x14
/* Provenance: [BSP] Kconfig BSP_I2C_FAST_MODE default y -> BSP_I2C_CLK_SPEED_HZ 400000; esp32_p4_wifi6_touch_lcd_x.c:1270 */
#define TOUCH_I2C_HZ     400000
/* Provenance: [BSP] Kconfig BSP_I2C_NUM default 1 (I2C peripheral index, not a GPIO) */
#define TOUCH_I2C_PORT_NUM 1
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.c:1326-1329 bsp_display_start(): touch_flags swap_xy 0,
 * mirror_x 0, mirror_y 0 (raw controller coordinates in the native 800x1280 frame). LVGL 9.2.2
 * rotates pointer points by the display rotation itself (src/indev/lv_indev.c:677-684). */
#define TOUCH_SWAP_XY    0
#define TOUCH_MIRROR_X   0
#define TOUCH_MIRROR_Y   0
/* Provenance: [BSP] esp32_p4_wifi6_touch_lcd_x.c:1240-1243 levels.reset 0, levels.interrupt 0 */
#define TOUCH_RST_ACTIVE_LEVEL 0

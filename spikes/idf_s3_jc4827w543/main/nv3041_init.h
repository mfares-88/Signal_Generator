/*
 * nv3041_init.h - the NV3041A start-up of the S3 spike, in the order the bench-verified Arduino
 * firmware puts it on the bus (plan 19 rev 2 F12, D13, section 5.5; rows P.8, P.9).
 *
 * Provenance: GFX Library for Arduino (Arduino_GFX) 1.7.0, read from the vendored copy
 *   .pio/libdeps/esp32-s3-n4r8/"GFX Library for Arduino"/src/display/Arduino_NV3041A.h:38-307
 *   (table nv3041a_init_operations) and Arduino_NV3041A.cpp:27-47,71-74,90-112 (start-up steps).
 *   Licence: the vendored copy ships no licence file (library.properties names none); copied as
 *   data with attribution on 2026-12-17. The table below was generated mechanically from that
 *   array (every WRITE_C8_D8 c, d -> {c, {d}, 1, delay}; DELAY n -> delay of the entry before it);
 *   each entry names its source line.
 *
 * Start-up order on the bus (Arduino firmware -> this spike, esp_lcd_st77916 2.0.2 driver calls
 * read in managed_components/espressif__esp_lcd_st77916/esp_lcd_st77916_spi.c):
 *
 *   1. SWRESET 0x01, then 120 ms.
 *      Arduino: Arduino_NV3041A.cpp:102-107 (no reset line -> sendCommand(NV3041A_SWRESET),
 *      delay(NV3041A_RST_DELAY = 120)).
 *      Spike:   esp_lcd_panel_reset(): with reset_gpio_num < 0 the driver sends LCD_CMD_SWRESET
 *      with no parameter and waits 120 ms (esp_lcd_st77916_spi.c panel_st77916_reset()).
 *   2. The table, ending SLPOUT 0x11 + 120 ms and DISPON 0x29 + 100 ms.
 *      Arduino: Arduino_NV3041A.cpp:109 batchOperation(nv3041a_init_operations).
 *      Spike:   esp_lcd_panel_init() sends the table below entry by entry. BEFORE the table the
 *      driver itself sends MADCTL 0x36 = 0x00 and COLMOD 0x3A = 0x55 (panel_st77916_init(),
 *      not suppressible); the table then writes 0x36 = 0xC0 and 0x3A = 0x01 again (the driver
 *      logs "The 36h/3Ah command has been used and will be overwritten" for those two entries).
 *      These two extra writes, between SWRESET and the table, are the only bus difference from
 *      the Arduino start-up.
 *   3. INVON 0x21 (IPS panel).
 *      Arduino: Arduino_NV3041A.cpp:111 invertDisplay(false) -> (_ips ^ false) ? INVON : INVOFF.
 *      Spike:   esp_lcd_panel_invert_color(panel, LCD_INVERT) -> LCD_CMD_INVON, no parameter.
 *   4. MADCTL 0x36 = LCD_MADCTL (0xC0 = MX | MY, RGB order).
 *      Arduino: Arduino_TFT.cpp:42 setRotation(0) -> Arduino_NV3041A.cpp:41-46.
 *      Spike:   esp_lcd_panel_mirror(panel, MX, MY) with both axes from LCD_MADCTL: the driver
 *      sets bit 6 (MX) and bit 7 (MY) of its saved MADCTL (0xC0 after the table) and sends it.
 *      esp_lvgl_port 2.9.3 lvgl_port_add_disp() then sends esp_lcd_panel_swap_xy(false) and
 *      esp_lcd_panel_mirror(MX, MY) from the same values (rotation 0), i.e. MADCTL 0xC0 twice
 *      more; the Arduino firmware also repeats setRotation(0) (display_jc4827w543.cpp:126,142).
 *
 * Framing: QSPI, 32-bit command phase 0x02 << 24 | cmd << 8 on one line, parameters on one line,
 * pixels with 0x32 << 24 | 0x2C << 8 in quad mode; the same framing as Arduino_ESP32QSPI
 * (writeC8D8: cmd 0x02, addr cmd << 8; pixels: cmd 0x32, addr 0x003C00, SPI_TRANS_MODE_QIO).
 *
 * If the bench needs another orientation or colour sense, the values change here and in
 * spike_pins.h, and spikes/README.md records what the panel needed (plan 19 5.5, 13).
 */
#pragma once

#include <stdint.h>
#include "esp_lcd_st77916.h"

/* Step 1 and step 3 command bytes, named for the record (the driver sends them, see above). */
#define NV3041_CMD_SWRESET   0x01   /* Arduino_NV3041A.h:15 NV3041A_SWRESET */
#define NV3041_CMD_INVON     0x21   /* Arduino_NV3041A.h:21 NV3041A_INVON */
#define NV3041_CMD_MADCTL    0x36   /* Arduino_NV3041A.h:29 NV3041A_MADCTL */
#define NV3041_MADCTL_MY     0x80   /* Arduino_NV3041A.h:32 */
#define NV3041_MADCTL_MX     0x40   /* Arduino_NV3041A.h:33 */

/* Step 2: the table (Arduino_NV3041A.h nv3041a_init_operations, 92 commands). */
static const st77916_lcd_init_cmd_t nv3041_init_cmds[] = {
    {0xFF, (const uint8_t[]){0xA5}, 1,   0},   /* Arduino_NV3041A.h:40 */
    {0x36, (const uint8_t[]){0xC0}, 1,   0},   /* Arduino_NV3041A.h:43 */
    {0x3A, (const uint8_t[]){0x01}, 1,   0},   /* Arduino_NV3041A.h:46 */
    {0x41, (const uint8_t[]){0x03}, 1,   0},   /* Arduino_NV3041A.h:49 */
    {0x44, (const uint8_t[]){0x15}, 1,   0},   /* Arduino_NV3041A.h:52 */
    {0x45, (const uint8_t[]){0x15}, 1,   0},   /* Arduino_NV3041A.h:55 */
    {0x7D, (const uint8_t[]){0x03}, 1,   0},   /* Arduino_NV3041A.h:58 */
    {0xC1, (const uint8_t[]){0xBB}, 1,   0},   /* Arduino_NV3041A.h:61 */
    {0xC2, (const uint8_t[]){0x05}, 1,   0},   /* Arduino_NV3041A.h:64 */
    {0xC3, (const uint8_t[]){0x10}, 1,   0},   /* Arduino_NV3041A.h:67 */
    {0xC6, (const uint8_t[]){0x3E}, 1,   0},   /* Arduino_NV3041A.h:70 */
    {0xC7, (const uint8_t[]){0x25}, 1,   0},   /* Arduino_NV3041A.h:73 */
    {0xC8, (const uint8_t[]){0x11}, 1,   0},   /* Arduino_NV3041A.h:76 */
    {0x7A, (const uint8_t[]){0x5F}, 1,   0},   /* Arduino_NV3041A.h:79 */
    {0x6F, (const uint8_t[]){0x44}, 1,   0},   /* Arduino_NV3041A.h:82 */
    {0x78, (const uint8_t[]){0x70}, 1,   0},   /* Arduino_NV3041A.h:85 */
    {0xC9, (const uint8_t[]){0x00}, 1,   0},   /* Arduino_NV3041A.h:88 */
    {0x67, (const uint8_t[]){0x21}, 1,   0},   /* Arduino_NV3041A.h:91 */
    {0x51, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:96 */
    {0x52, (const uint8_t[]){0x76}, 1,   0},   /* Arduino_NV3041A.h:99 */
    {0x53, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:102 */
    {0x54, (const uint8_t[]){0x76}, 1,   0},   /* Arduino_NV3041A.h:105 */
    {0x46, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:108 */
    {0x47, (const uint8_t[]){0x2A}, 1,   0},   /* Arduino_NV3041A.h:111 */
    {0x48, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:114 */
    {0x49, (const uint8_t[]){0x1A}, 1,   0},   /* Arduino_NV3041A.h:117 */
    {0x56, (const uint8_t[]){0x43}, 1,   0},   /* Arduino_NV3041A.h:120 */
    {0x57, (const uint8_t[]){0x42}, 1,   0},   /* Arduino_NV3041A.h:123 */
    {0x58, (const uint8_t[]){0x3C}, 1,   0},   /* Arduino_NV3041A.h:126 */
    {0x59, (const uint8_t[]){0x64}, 1,   0},   /* Arduino_NV3041A.h:129 */
    {0x5A, (const uint8_t[]){0x41}, 1,   0},   /* Arduino_NV3041A.h:132 */
    {0x5B, (const uint8_t[]){0x3C}, 1,   0},   /* Arduino_NV3041A.h:135 */
    {0x5C, (const uint8_t[]){0x02}, 1,   0},   /* Arduino_NV3041A.h:138 */
    {0x5D, (const uint8_t[]){0x3C}, 1,   0},   /* Arduino_NV3041A.h:141 */
    {0x5E, (const uint8_t[]){0x1F}, 1,   0},   /* Arduino_NV3041A.h:144 */
    {0x60, (const uint8_t[]){0x80}, 1,   0},   /* Arduino_NV3041A.h:147 */
    {0x61, (const uint8_t[]){0x3F}, 1,   0},   /* Arduino_NV3041A.h:150 */
    {0x62, (const uint8_t[]){0x21}, 1,   0},   /* Arduino_NV3041A.h:153 */
    {0x63, (const uint8_t[]){0x07}, 1,   0},   /* Arduino_NV3041A.h:156 */
    {0x64, (const uint8_t[]){0xE0}, 1,   0},   /* Arduino_NV3041A.h:159 */
    {0x65, (const uint8_t[]){0x02}, 1,   0},   /* Arduino_NV3041A.h:162 */
    {0xCA, (const uint8_t[]){0x20}, 1,   0},   /* Arduino_NV3041A.h:165 */
    {0xCB, (const uint8_t[]){0x52}, 1,   0},   /* Arduino_NV3041A.h:168 */
    {0xCC, (const uint8_t[]){0x10}, 1,   0},   /* Arduino_NV3041A.h:171 */
    {0xCD, (const uint8_t[]){0x42}, 1,   0},   /* Arduino_NV3041A.h:174 */
    {0xD0, (const uint8_t[]){0x20}, 1,   0},   /* Arduino_NV3041A.h:177 */
    {0xD1, (const uint8_t[]){0x52}, 1,   0},   /* Arduino_NV3041A.h:180 */
    {0xD2, (const uint8_t[]){0x10}, 1,   0},   /* Arduino_NV3041A.h:183 */
    {0xD3, (const uint8_t[]){0x42}, 1,   0},   /* Arduino_NV3041A.h:186 */
    {0xD4, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:189 */
    {0xD5, (const uint8_t[]){0x32}, 1,   0},   /* Arduino_NV3041A.h:192 */
    {0x80, (const uint8_t[]){0x00}, 1,   0},   /* Arduino_NV3041A.h:197 */
    {0xA0, (const uint8_t[]){0x00}, 1,   0},   /* Arduino_NV3041A.h:199 */
    {0x81, (const uint8_t[]){0x07}, 1,   0},   /* Arduino_NV3041A.h:202 */
    {0xA1, (const uint8_t[]){0x06}, 1,   0},   /* Arduino_NV3041A.h:204 */
    {0x82, (const uint8_t[]){0x02}, 1,   0},   /* Arduino_NV3041A.h:207 */
    {0xA2, (const uint8_t[]){0x01}, 1,   0},   /* Arduino_NV3041A.h:209 */
    {0x86, (const uint8_t[]){0x11}, 1,   0},   /* Arduino_NV3041A.h:212 */
    {0xA6, (const uint8_t[]){0x10}, 1,   0},   /* Arduino_NV3041A.h:214 */
    {0x87, (const uint8_t[]){0x27}, 1,   0},   /* Arduino_NV3041A.h:217 */
    {0xA7, (const uint8_t[]){0x27}, 1,   0},   /* Arduino_NV3041A.h:219 */
    {0x83, (const uint8_t[]){0x37}, 1,   0},   /* Arduino_NV3041A.h:222 */
    {0xA3, (const uint8_t[]){0x37}, 1,   0},   /* Arduino_NV3041A.h:224 */
    {0x84, (const uint8_t[]){0x35}, 1,   0},   /* Arduino_NV3041A.h:227 */
    {0xA4, (const uint8_t[]){0x35}, 1,   0},   /* Arduino_NV3041A.h:229 */
    {0x85, (const uint8_t[]){0x3F}, 1,   0},   /* Arduino_NV3041A.h:232 */
    {0xA5, (const uint8_t[]){0x3F}, 1,   0},   /* Arduino_NV3041A.h:234 */
    {0x88, (const uint8_t[]){0x0B}, 1,   0},   /* Arduino_NV3041A.h:238 */
    {0xA8, (const uint8_t[]){0x0B}, 1,   0},   /* Arduino_NV3041A.h:240 */
    {0x89, (const uint8_t[]){0x14}, 1,   0},   /* Arduino_NV3041A.h:243 */
    {0xA9, (const uint8_t[]){0x14}, 1,   0},   /* Arduino_NV3041A.h:245 */
    {0x8A, (const uint8_t[]){0x1A}, 1,   0},   /* Arduino_NV3041A.h:248 */
    {0xAA, (const uint8_t[]){0x1A}, 1,   0},   /* Arduino_NV3041A.h:250 */
    {0x8B, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:253 */
    {0xAB, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:255 */
    {0x8C, (const uint8_t[]){0x14}, 1,   0},   /* Arduino_NV3041A.h:258 */
    {0xAC, (const uint8_t[]){0x08}, 1,   0},   /* Arduino_NV3041A.h:260 */
    {0x8D, (const uint8_t[]){0x17}, 1,   0},   /* Arduino_NV3041A.h:263 */
    {0xAD, (const uint8_t[]){0x07}, 1,   0},   /* Arduino_NV3041A.h:265 */
    {0x8E, (const uint8_t[]){0x16}, 1,   0},   /* Arduino_NV3041A.h:268 */
    {0xAE, (const uint8_t[]){0x06}, 1,   0},   /* Arduino_NV3041A.h:270 */
    {0x8F, (const uint8_t[]){0x1B}, 1,   0},   /* Arduino_NV3041A.h:273 */
    {0xAF, (const uint8_t[]){0x07}, 1,   0},   /* Arduino_NV3041A.h:275 */
    {0x90, (const uint8_t[]){0x04}, 1,   0},   /* Arduino_NV3041A.h:278 */
    {0xB0, (const uint8_t[]){0x04}, 1,   0},   /* Arduino_NV3041A.h:280 */
    {0x91, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:283 */
    {0xB1, (const uint8_t[]){0x0A}, 1,   0},   /* Arduino_NV3041A.h:285 */
    {0x92, (const uint8_t[]){0x16}, 1,   0},   /* Arduino_NV3041A.h:288 */
    {0xB2, (const uint8_t[]){0x15}, 1,   0},   /* Arduino_NV3041A.h:290 */
    {0xFF, (const uint8_t[]){0x00}, 1,   0},   /* Arduino_NV3041A.h:293 */
    {0x11, (const uint8_t[]){0x00}, 1, 120},   /* Arduino_NV3041A.h:296 */
    {0x29, (const uint8_t[]){0x00}, 1, 100},   /* Arduino_NV3041A.h:303 */
};

#define NV3041_INIT_CMDS_COUNT (sizeof(nv3041_init_cmds) / sizeof(nv3041_init_cmds[0]))

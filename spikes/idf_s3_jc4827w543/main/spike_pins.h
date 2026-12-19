/*
 * spike_pins.h - every GPIO and every panel/touch start-up value of the S3 spike
 * (Guition JC4827W543, ESP32-S3 N4R8). Plan 19 rev 2 sections 5.5, D13; rows P.7, P.9.
 *
 * This is the only file of the S3 spike in which a GPIO number appears. An unused pin is the
 * named constant PIN_NONE. The signal pins of the main firmware (9, 14, 17, 18) are not
 * defined, configured, driven or pulled here.
 *
 * Sources (read-only copies, never edited):
 *   [GFX]  GFX Library for Arduino 1.7.0 (Arduino_GFX), .pio/libdeps/esp32-s3-n4r8/
 *          "GFX Library for Arduino"/src/display/Arduino_NV3041A.{h,cpp}
 *   [PINS] Dev Device Pins 0.0.7, .pio/libdeps/esp32-s3-n4r8/"Dev Device Pins"/src/PINS_JC4827W543.h
 *   [TAMC] TAMC_GT911 1.0.2 (Apache-2.0), .pio/libdeps/esp32-s3-n4r8/TAMC_GT911/TAMC_GT911.{h,cpp}
 *   [BRD]  boards/jc4827w543/display_jc4827w543.cpp (the bench-verified Arduino board file)
 *   [WIRE] Arduino-ESP32 core of platform 55.03.313, cores/esp32/esp32-hal-i2c-ng.c
 * Licence note: [GFX] and [PINS] ship no licence file in the vendored copies; the values below
 * are register and pin facts, copied as data with attribution. Copied 2026-12-17.
 */
#pragma once

/* ---- unused pin ---------------------------------------------------------------------- */
#define PIN_NONE        (-1)

/* ---- display, QSPI (NV3041A 480x272) ------------------------------------------------- */
/* Provenance: [PINS] PINS_JC4827W543.h:19-20 Arduino_ESP32QSPI(cs 45, sck 47, d0 21, d1 48, d2 40, d3 39) */
#define PIN_LCD_CS      45
#define PIN_LCD_SCLK    47
#define PIN_LCD_D0      21
#define PIN_LCD_D1      48
#define PIN_LCD_D2      40
#define PIN_LCD_D3      39
/* Provenance: [PINS] PINS_JC4827W543.h:21 RST = GFX_NOT_DEFINED (no reset line: software reset) */
#define PIN_LCD_RST     PIN_NONE
/* Provenance: [PINS] PINS_JC4827W543.h:18 GFX_BL 1; [BRD] display_jc4827w543.cpp:140-141 digital HIGH = on */
#define PIN_LCD_BL      1
#define LCD_BL_ON_LEVEL 1

/* ---- display start-up values (D13) ---------------------------------------------------- */
/* Provenance: [PINS] PINS_JC4827W543.h:22 GFX_SPEED 32000000UL; [GFX] Arduino_NV3041A.cpp:16 default speed */
#define LCD_PCLK_HZ      32000000
/* Provenance: [GFX] Arduino_NV3041A.h:7-8 NV3041A_TFTWIDTH 480, NV3041A_TFTHEIGHT 272 */
#define LCD_H_RES        480
#define LCD_V_RES        272
/* Provenance: [GFX] Arduino_NV3041A.cpp:41-46 setRotation(0): MADCTL = MX | MY | RGB (Arduino_NV3041A.h:32-36) */
#define LCD_MADCTL       0xC0
/* Provenance: [PINS] PINS_JC4827W543.h:21 IPS = true; [GFX] Arduino_NV3041A.cpp:71-74,111 invertDisplay(false) sends (ips ^ false) ? INVON (0x21) */
#define LCD_INVERT       1
/* LVGL draw buffer height in lines (two buffers in internal DMA RAM; spike choice, not a board fact). */
#define LCD_DRAW_LINES   40

/* ---- touch, GT911 over I2C ------------------------------------------------------------ */
/* Provenance: [PINS] PINS_JC4827W543.h:26-27,36-37 I2C_SDA 8, I2C_SCL 4, TOUCH_RES 38, TOUCH_INT 3 */
#define PIN_TOUCH_SDA   8
#define PIN_TOUCH_SCL   4
#define PIN_TOUCH_RST   38
#define PIN_TOUCH_INT   3
/* Provenance: TAMC_GT911 1.0.2, TAMC_GT911.h:8 GT911_ADDR1 0x5D; [BRD] display_jc4827w543.cpp:146 begin() default address */
#define TOUCH_I2C_ADDR   0x5D
/* Provenance: [BRD] display_jc4827w543.cpp:145 Wire.begin(sda, scl) without a frequency; [WIRE] esp32-hal-i2c-ng.c:98-99 frequency 0 -> 100000 */
#define TOUCH_I2C_HZ     100000
/* Provenance: TAMC_GT911 1.0.2, TAMC_GT911.cpp:105-108 ROTATION_INVERTED passes x, y unchanged; display_jc4827w543.cpp:43,147 uses ROTATION_INVERTED */
#define TOUCH_SWAP_XY    0
#define TOUCH_MIRROR_X   0
#define TOUCH_MIRROR_Y   0
/* Provenance: TAMC_GT911 1.0.2, TAMC_GT911.cpp:15-29 reset: RST low = in reset (active-low reset line) */
#define TOUCH_RST_ACTIVE_LEVEL 0

/*
 * spike_pins.h - every GPIO of the P4 spike (Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1, chip rev
 * v1.3). Plan 19 rev 2 section 5.5; rows P.7, P.9. The only file of the P4 spike in which a GPIO
 * number appears; an unused pin is PIN_NONE. The signal pins (28-32, 49-52) are not defined,
 * configured, driven or pulled here.
 *
 * P0 skeleton: the pins below come from master plan section 4.4 (official schematic PCB Rev1.3).
 * Gate P2 adds the display/touch start-up values (LCD_*, TOUCH_I2C_ADDR, TOUCH_SWAP_XY,
 * TOUCH_MIRROR_*) with provenance from waveshare/esp32_p4_wifi6_touch_lcd_x 2.0.4 (D16).
 */
#pragma once

#define PIN_NONE        (-1)

/* Provenance: master plan 11 section 4.4 "Touch: GT9271, I2C SDA 7 / SCL 8" */
#define PIN_TOUCH_SDA   7
#define PIN_TOUCH_SCL   8
/* Provenance: master plan 11 section 4.4 "Backlight PWM GPIO 26, LCD reset GPIO 27" */
#define PIN_LCD_BL      26
#define PIN_LCD_RST     27

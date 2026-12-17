/*
 * jd9365_init.h - JD9365 panel start-up data of the Waveshare 10.1" board (plan 21 §6.2).
 * Copied unchanged from spikes/idf_p4_waveshare10/main/jd9365_init.h (cycle 19, plan 19 rev 2 D16,
 * section 5.5; the image of gate U). C only: the table uses compound literals (p4_hw.c).
 *
 * Provenance: waveshare/esp32_p4_wifi6_touch_lcd_x 2.0.4 (Apache-2.0, ESP Component Registry zip
 *   sha256 41a2ec9ed8361b455c067a4bea18e2ca97af64e260c7a2fe608d7ea1b0e2fe05, upstream commit
 *   fb1948e), esp32_p4_wifi6_touch_lcd_x.c:239-460, the CONFIG_BSP_LCD_TYPE_800_1280_10_1_INCH
 *   branch of jd9365_vendor_specific_init_default[]. Generated mechanically 2026-12-17: each entry
 *   carries its BSP source line; only the element type was changed to const uint8_t.
 * Provenance (timing): esp_lcd_jd9365 2.0.2 include/esp_lcd_jd9365.h
 *   JD9365_800_1280_PANEL_60HZ_DPI_CONFIG_CF(), the macro the BSP uses on IDF >= 6.0
 *   (esp32_p4_wifi6_touch_lcd_x.c:29-35,1115): 80 MHz DPI clock, 800x1280, HBP 20 HSYNC 20 HFP 40,
 *   VBP 12 VSYNC 4 VFP 30.
 *
 * Bus sequence (esp_lcd_jd9365 2.0.2 esp_lcd_jd9365.c, read 2026-12-17):
 *   esp_lcd_panel_reset(): RST (GPIO 27) high 5 ms, low 10 ms, high, 120 ms (active-low reset);
 *   esp_lcd_panel_init(): read ID (0x04), page 0 (0xE0 0x00), MADCTL 0x36 = 0x00 (RGB order),
 *   COLMOD 0x3A = 0x55 (16 bpp), 0x80 = 0x01 (2 lanes), then this table (ends SLPOUT 0x11 + 120 ms,
 *   DISPON 0x29 + 20 ms), then the DPI video stream is started;
 *   esp_lcd_panel_disp_on_off(true): DISPON 0x29 again (as the BSP does).
 *   The table writes 0x36/0x3A only on pages 1/2/4 (panel registers there, not MADCTL/COLMOD), so
 *   the driver's page-0 overwrite check does not fire.
 */
#pragma once

#include <stdint.h>
#include "esp_lcd_jd9365.h"

static const jd9365_lcd_init_cmd_t jd9365_init_cmds[] = {
    {0xE0, (const uint8_t[]){0x00}, 1, 0}, /* BSP:239 */
    {0xE1, (const uint8_t[]){0x93}, 1, 0}, /* BSP:240 */
    {0xE2, (const uint8_t[]){0x65}, 1, 0}, /* BSP:241 */
    {0xE3, (const uint8_t[]){0xF8}, 1, 0}, /* BSP:242 */
    {0x80, (const uint8_t[]){0x01}, 1, 0}, /* BSP:243 */

    {0xE0, (const uint8_t[]){0x01}, 1, 0}, /* BSP:245 */
    {0x00, (const uint8_t[]){0x00}, 1, 0}, /* BSP:246 */
    {0x01, (const uint8_t[]){0x38}, 1, 0}, /* BSP:247 */
    {0x03, (const uint8_t[]){0x10}, 1, 0}, /* BSP:248 */
    {0x04, (const uint8_t[]){0x38}, 1, 0}, /* BSP:249 */

    {0x0C, (const uint8_t[]){0x74}, 1, 0}, /* BSP:251 */

    {0x17, (const uint8_t[]){0x00}, 1, 0}, /* BSP:253 */
    {0x18, (const uint8_t[]){0xAF}, 1, 0}, /* BSP:254 */
    {0x19, (const uint8_t[]){0x00}, 1, 0}, /* BSP:255 */
    {0x1A, (const uint8_t[]){0x00}, 1, 0}, /* BSP:256 */
    {0x1B, (const uint8_t[]){0xAF}, 1, 0}, /* BSP:257 */
    {0x1C, (const uint8_t[]){0x00}, 1, 0}, /* BSP:258 */

    {0x35, (const uint8_t[]){0x26}, 1, 0}, /* BSP:260 */

    {0x37, (const uint8_t[]){0x09}, 1, 0}, /* BSP:262 */

    {0x38, (const uint8_t[]){0x04}, 1, 0}, /* BSP:264 */
    {0x39, (const uint8_t[]){0x00}, 1, 0}, /* BSP:265 */
    {0x3A, (const uint8_t[]){0x01}, 1, 0}, /* BSP:266 */
    {0x3C, (const uint8_t[]){0x78}, 1, 0}, /* BSP:267 */
    {0x3D, (const uint8_t[]){0xFF}, 1, 0}, /* BSP:268 */
    {0x3E, (const uint8_t[]){0xFF}, 1, 0}, /* BSP:269 */
    {0x3F, (const uint8_t[]){0x7F}, 1, 0}, /* BSP:270 */

    {0x40, (const uint8_t[]){0x06}, 1, 0}, /* BSP:272 */
    {0x41, (const uint8_t[]){0xA0}, 1, 0}, /* BSP:273 */
    {0x42, (const uint8_t[]){0x81}, 1, 0}, /* BSP:274 */
    {0x43, (const uint8_t[]){0x1E}, 1, 0}, /* BSP:275 */
    {0x44, (const uint8_t[]){0x0D}, 1, 0}, /* BSP:276 */
    {0x45, (const uint8_t[]){0x28}, 1, 0}, /* BSP:277 */
    /* BSP:278 disabled in the BSP: {0x4A, (uint8_t[]){0x35}, 1, 0}, */

    {0x55, (const uint8_t[]){0x02}, 1, 0}, /* BSP:280 */
    {0x57, (const uint8_t[]){0x69}, 1, 0}, /* BSP:281 */
    {0x59, (const uint8_t[]){0x0A}, 1, 0}, /* BSP:282 */
    {0x5A, (const uint8_t[]){0x2A}, 1, 0}, /* BSP:283 */
    {0x5B, (const uint8_t[]){0x17}, 1, 0}, /* BSP:284 */

    {0x5D, (const uint8_t[]){0x7F}, 1, 0}, /* BSP:286 */
    {0x5E, (const uint8_t[]){0x6A}, 1, 0}, /* BSP:287 */
    {0x5F, (const uint8_t[]){0x5B}, 1, 0}, /* BSP:288 */
    {0x60, (const uint8_t[]){0x4F}, 1, 0}, /* BSP:289 */
    {0x61, (const uint8_t[]){0x4A}, 1, 0}, /* BSP:290 */
    {0x62, (const uint8_t[]){0x3D}, 1, 0}, /* BSP:291 */
    {0x63, (const uint8_t[]){0x41}, 1, 0}, /* BSP:292 */
    {0x64, (const uint8_t[]){0x2A}, 1, 0}, /* BSP:293 */
    {0x65, (const uint8_t[]){0x44}, 1, 0}, /* BSP:294 */
    {0x66, (const uint8_t[]){0x43}, 1, 0}, /* BSP:295 */
    {0x67, (const uint8_t[]){0x44}, 1, 0}, /* BSP:296 */
    {0x68, (const uint8_t[]){0x62}, 1, 0}, /* BSP:297 */
    {0x69, (const uint8_t[]){0x52}, 1, 0}, /* BSP:298 */
    {0x6A, (const uint8_t[]){0x59}, 1, 0}, /* BSP:299 */
    {0x6B, (const uint8_t[]){0x4C}, 1, 0}, /* BSP:300 */
    {0x6C, (const uint8_t[]){0x48}, 1, 0}, /* BSP:301 */
    {0x6D, (const uint8_t[]){0x3A}, 1, 0}, /* BSP:302 */
    {0x6E, (const uint8_t[]){0x26}, 1, 0}, /* BSP:303 */
    {0x6F, (const uint8_t[]){0x00}, 1, 0}, /* BSP:304 */
    {0x70, (const uint8_t[]){0x7F}, 1, 0}, /* BSP:305 */
    {0x71, (const uint8_t[]){0x6A}, 1, 0}, /* BSP:306 */
    {0x72, (const uint8_t[]){0x5B}, 1, 0}, /* BSP:307 */
    {0x73, (const uint8_t[]){0x4F}, 1, 0}, /* BSP:308 */
    {0x74, (const uint8_t[]){0x4A}, 1, 0}, /* BSP:309 */
    {0x75, (const uint8_t[]){0x3D}, 1, 0}, /* BSP:310 */
    {0x76, (const uint8_t[]){0x41}, 1, 0}, /* BSP:311 */
    {0x77, (const uint8_t[]){0x2A}, 1, 0}, /* BSP:312 */
    {0x78, (const uint8_t[]){0x44}, 1, 0}, /* BSP:313 */
    {0x79, (const uint8_t[]){0x43}, 1, 0}, /* BSP:314 */
    {0x7A, (const uint8_t[]){0x44}, 1, 0}, /* BSP:315 */
    {0x7B, (const uint8_t[]){0x62}, 1, 0}, /* BSP:316 */
    {0x7C, (const uint8_t[]){0x52}, 1, 0}, /* BSP:317 */
    {0x7D, (const uint8_t[]){0x59}, 1, 0}, /* BSP:318 */
    {0x7E, (const uint8_t[]){0x4C}, 1, 0}, /* BSP:319 */
    {0x7F, (const uint8_t[]){0x48}, 1, 0}, /* BSP:320 */
    {0x80, (const uint8_t[]){0x3A}, 1, 0}, /* BSP:321 */
    {0x81, (const uint8_t[]){0x26}, 1, 0}, /* BSP:322 */
    {0x82, (const uint8_t[]){0x00}, 1, 0}, /* BSP:323 */

    {0xE0, (const uint8_t[]){0x02}, 1, 0}, /* BSP:325 */
    {0x00, (const uint8_t[]){0x42}, 1, 0}, /* BSP:326 */
    {0x01, (const uint8_t[]){0x42}, 1, 0}, /* BSP:327 */
    {0x02, (const uint8_t[]){0x40}, 1, 0}, /* BSP:328 */
    {0x03, (const uint8_t[]){0x40}, 1, 0}, /* BSP:329 */
    {0x04, (const uint8_t[]){0x5E}, 1, 0}, /* BSP:330 */
    {0x05, (const uint8_t[]){0x5E}, 1, 0}, /* BSP:331 */
    {0x06, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:332 */
    {0x07, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:333 */
    {0x08, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:334 */
    {0x09, (const uint8_t[]){0x57}, 1, 0}, /* BSP:335 */
    {0x0A, (const uint8_t[]){0x57}, 1, 0}, /* BSP:336 */
    {0x0B, (const uint8_t[]){0x77}, 1, 0}, /* BSP:337 */
    {0x0C, (const uint8_t[]){0x77}, 1, 0}, /* BSP:338 */
    {0x0D, (const uint8_t[]){0x47}, 1, 0}, /* BSP:339 */
    {0x0E, (const uint8_t[]){0x47}, 1, 0}, /* BSP:340 */
    {0x0F, (const uint8_t[]){0x45}, 1, 0}, /* BSP:341 */
    {0x10, (const uint8_t[]){0x45}, 1, 0}, /* BSP:342 */
    {0x11, (const uint8_t[]){0x4B}, 1, 0}, /* BSP:343 */
    {0x12, (const uint8_t[]){0x4B}, 1, 0}, /* BSP:344 */
    {0x13, (const uint8_t[]){0x49}, 1, 0}, /* BSP:345 */
    {0x14, (const uint8_t[]){0x49}, 1, 0}, /* BSP:346 */
    {0x15, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:347 */

    {0x16, (const uint8_t[]){0x41}, 1, 0}, /* BSP:349 */
    {0x17, (const uint8_t[]){0x41}, 1, 0}, /* BSP:350 */
    {0x18, (const uint8_t[]){0x40}, 1, 0}, /* BSP:351 */
    {0x19, (const uint8_t[]){0x40}, 1, 0}, /* BSP:352 */
    {0x1A, (const uint8_t[]){0x5E}, 1, 0}, /* BSP:353 */
    {0x1B, (const uint8_t[]){0x5E}, 1, 0}, /* BSP:354 */
    {0x1C, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:355 */
    {0x1D, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:356 */
    {0x1E, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:357 */
    {0x1F, (const uint8_t[]){0x57}, 1, 0}, /* BSP:358 */
    {0x20, (const uint8_t[]){0x57}, 1, 0}, /* BSP:359 */
    {0x21, (const uint8_t[]){0x77}, 1, 0}, /* BSP:360 */
    {0x22, (const uint8_t[]){0x77}, 1, 0}, /* BSP:361 */
    {0x23, (const uint8_t[]){0x46}, 1, 0}, /* BSP:362 */
    {0x24, (const uint8_t[]){0x46}, 1, 0}, /* BSP:363 */
    {0x25, (const uint8_t[]){0x44}, 1, 0}, /* BSP:364 */
    {0x26, (const uint8_t[]){0x44}, 1, 0}, /* BSP:365 */
    {0x27, (const uint8_t[]){0x4A}, 1, 0}, /* BSP:366 */
    {0x28, (const uint8_t[]){0x4A}, 1, 0}, /* BSP:367 */
    {0x29, (const uint8_t[]){0x48}, 1, 0}, /* BSP:368 */
    {0x2A, (const uint8_t[]){0x48}, 1, 0}, /* BSP:369 */
    {0x2B, (const uint8_t[]){0x5F}, 1, 0}, /* BSP:370 */

    {0x2C, (const uint8_t[]){0x01}, 1, 0}, /* BSP:372 */
    {0x2D, (const uint8_t[]){0x01}, 1, 0}, /* BSP:373 */
    {0x2E, (const uint8_t[]){0x00}, 1, 0}, /* BSP:374 */
    {0x2F, (const uint8_t[]){0x00}, 1, 0}, /* BSP:375 */
    {0x30, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:376 */
    {0x31, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:377 */
    {0x32, (const uint8_t[]){0x1E}, 1, 0}, /* BSP:378 */
    {0x33, (const uint8_t[]){0x1E}, 1, 0}, /* BSP:379 */
    {0x34, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:380 */
    {0x35, (const uint8_t[]){0x17}, 1, 0}, /* BSP:381 */
    {0x36, (const uint8_t[]){0x17}, 1, 0}, /* BSP:382 */
    {0x37, (const uint8_t[]){0x37}, 1, 0}, /* BSP:383 */
    {0x38, (const uint8_t[]){0x37}, 1, 0}, /* BSP:384 */
    {0x39, (const uint8_t[]){0x08}, 1, 0}, /* BSP:385 */
    {0x3A, (const uint8_t[]){0x08}, 1, 0}, /* BSP:386 */
    {0x3B, (const uint8_t[]){0x0A}, 1, 0}, /* BSP:387 */
    {0x3C, (const uint8_t[]){0x0A}, 1, 0}, /* BSP:388 */
    {0x3D, (const uint8_t[]){0x04}, 1, 0}, /* BSP:389 */
    {0x3E, (const uint8_t[]){0x04}, 1, 0}, /* BSP:390 */
    {0x3F, (const uint8_t[]){0x06}, 1, 0}, /* BSP:391 */
    {0x40, (const uint8_t[]){0x06}, 1, 0}, /* BSP:392 */
    {0x41, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:393 */

    {0x42, (const uint8_t[]){0x02}, 1, 0}, /* BSP:395 */
    {0x43, (const uint8_t[]){0x02}, 1, 0}, /* BSP:396 */
    {0x44, (const uint8_t[]){0x00}, 1, 0}, /* BSP:397 */
    {0x45, (const uint8_t[]){0x00}, 1, 0}, /* BSP:398 */
    {0x46, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:399 */
    {0x47, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:400 */
    {0x48, (const uint8_t[]){0x1E}, 1, 0}, /* BSP:401 */
    {0x49, (const uint8_t[]){0x1E}, 1, 0}, /* BSP:402 */
    {0x4A, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:403 */
    {0x4B, (const uint8_t[]){0x17}, 1, 0}, /* BSP:404 */
    {0x4C, (const uint8_t[]){0x17}, 1, 0}, /* BSP:405 */
    {0x4D, (const uint8_t[]){0x37}, 1, 0}, /* BSP:406 */
    {0x4E, (const uint8_t[]){0x37}, 1, 0}, /* BSP:407 */
    {0x4F, (const uint8_t[]){0x09}, 1, 0}, /* BSP:408 */
    {0x50, (const uint8_t[]){0x09}, 1, 0}, /* BSP:409 */
    {0x51, (const uint8_t[]){0x0B}, 1, 0}, /* BSP:410 */
    {0x52, (const uint8_t[]){0x0B}, 1, 0}, /* BSP:411 */
    {0x53, (const uint8_t[]){0x05}, 1, 0}, /* BSP:412 */
    {0x54, (const uint8_t[]){0x05}, 1, 0}, /* BSP:413 */
    {0x55, (const uint8_t[]){0x07}, 1, 0}, /* BSP:414 */
    {0x56, (const uint8_t[]){0x07}, 1, 0}, /* BSP:415 */
    {0x57, (const uint8_t[]){0x1F}, 1, 0}, /* BSP:416 */

    {0x58, (const uint8_t[]){0x40}, 1, 0}, /* BSP:418 */
    {0x5B, (const uint8_t[]){0x30}, 1, 0}, /* BSP:419 */
    {0x5C, (const uint8_t[]){0x00}, 1, 0}, /* BSP:420 */
    {0x5D, (const uint8_t[]){0x34}, 1, 0}, /* BSP:421 */
    {0x5E, (const uint8_t[]){0x05}, 1, 0}, /* BSP:422 */
    {0x5F, (const uint8_t[]){0x02}, 1, 0}, /* BSP:423 */
    {0x63, (const uint8_t[]){0x00}, 1, 0}, /* BSP:424 */
    {0x64, (const uint8_t[]){0x6A}, 1, 0}, /* BSP:425 */
    {0x67, (const uint8_t[]){0x73}, 1, 0}, /* BSP:426 */
    {0x68, (const uint8_t[]){0x07}, 1, 0}, /* BSP:427 */
    {0x69, (const uint8_t[]){0x08}, 1, 0}, /* BSP:428 */
    {0x6A, (const uint8_t[]){0x6A}, 1, 0}, /* BSP:429 */
    {0x6B, (const uint8_t[]){0x08}, 1, 0}, /* BSP:430 */

    {0x6C, (const uint8_t[]){0x00}, 1, 0}, /* BSP:432 */
    {0x6D, (const uint8_t[]){0x00}, 1, 0}, /* BSP:433 */
    {0x6E, (const uint8_t[]){0x00}, 1, 0}, /* BSP:434 */
    {0x6F, (const uint8_t[]){0x88}, 1, 0}, /* BSP:435 */

    {0x75, (const uint8_t[]){0xFF}, 1, 0}, /* BSP:437 */
    {0x77, (const uint8_t[]){0xDD}, 1, 0}, /* BSP:438 */
    {0x78, (const uint8_t[]){0x2C}, 1, 0}, /* BSP:439 */
    {0x79, (const uint8_t[]){0x15}, 1, 0}, /* BSP:440 */
    {0x7A, (const uint8_t[]){0x17}, 1, 0}, /* BSP:441 */
    {0x7D, (const uint8_t[]){0x14}, 1, 0}, /* BSP:442 */
    {0x7E, (const uint8_t[]){0x82}, 1, 0}, /* BSP:443 */

    {0xE0, (const uint8_t[]){0x04}, 1, 0}, /* BSP:445 */
    {0x00, (const uint8_t[]){0x0E}, 1, 0}, /* BSP:446 */
    {0x02, (const uint8_t[]){0xB3}, 1, 0}, /* BSP:447 */
    {0x09, (const uint8_t[]){0x61}, 1, 0}, /* BSP:448 */
    {0x0E, (const uint8_t[]){0x48}, 1, 0}, /* BSP:449 */
    {0x37, (const uint8_t[]){0x58}, 1, 0}, /* BSP:450 vendor note "Allwinner" */
    {0x2B, (const uint8_t[]){0x0F}, 1, 0}, /* BSP:451 vendor note "Allwinner" */

    {0xE0, (const uint8_t[]){0x00}, 1, 0}, /* BSP:453 */

    {0xE6, (const uint8_t[]){0x02}, 1, 0}, /* BSP:455 */
    {0xE7, (const uint8_t[]){0x0C}, 1, 0}, /* BSP:456 */

    {0x11, (const uint8_t[]){0x00}, 1, 120}, /* BSP:458 */

    {0x29, (const uint8_t[]){0x00}, 1, 20}, /* BSP:460 */
};

#define JD9365_INIT_CMDS_COUNT (sizeof(jd9365_init_cmds) / sizeof(jd9365_init_cmds[0]))

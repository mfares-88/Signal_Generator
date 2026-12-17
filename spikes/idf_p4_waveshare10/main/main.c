/*
 * main.c - cycle-19 ESP-IDF spike for the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 (chip v1.3).
 * P0 skeleton (plan 19 rev 2 section 5.1): builds the project and its pinned components; the
 * JD9365 MIPI-DSI panel, GT9271 touch, backlight, test screen and rotation measurement are
 * added in gate P2 (section 5.9). Starts no radio, touches no NVS, file system or raw flash.
 */
#include <stdio.h>

#include "sdkconfig.h"
#include "spike_pins.h"
#include "jd9365_init.h"
#include "spike_screen.h"

void app_main(void)
{
    printf("SPIKE board=p4_waveshare10 skeleton=P0 rot=%d\n", CONFIG_SPIKE_ROTATION);
}

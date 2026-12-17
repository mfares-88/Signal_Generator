# boards/waveshare_p4_10in - the board component (IDF names it by this directory, F30).
# Plan 21 §6.2-§6.3. board_waveshare_p4_10in.cpp is plain C++ (native test T1); the display,
# touch, backlight and rotation code (the UI runtime group) is display_waveshare_p4_10in.cpp, with
# the spike's C bring-up in p4_hw.c (the JD9365 table uses compound literals, C only).
set(SG_BOARD_SRCS
    "board_waveshare_p4_10in.cpp"
    "display_waveshare_p4_10in.cpp"
    "p4_hw.c")
# The bench task only in the bench image (D18); CONFIG_ is unset in IDF's early requirement pass,
# which reads only the requirements.
if(CONFIG_SG_BENCH)
    list(APPEND SG_BOARD_SRCS "bench_board.cpp")
endif()

idf_component_register(
    SRCS
        ${SG_BOARD_SRCS}
    INCLUDE_DIRS
        "."
    REQUIRES
        sg_core
        lvgl__lvgl
    PRIV_REQUIRES
        sg_platform
        espressif__esp_lvgl_port
        espressif__esp_lcd_jd9365
        espressif__esp_lcd_touch
        espressif__esp_lcd_touch_gt911
        esp_lcd
        esp_driver_ledc
        esp_driver_i2c
        esp_hw_support
        nvs_flash
        heap
        freertos
        esp_timer)

# The spike's one component: main.c plus the shared test screen of spikes/common (plan 19 5.6).
# lvgl, esp_lvgl_port, esp_lcd_st77916 and the touch components come from idf_component.yml.
idf_component_register(
    SRCS "main.c" "../../common/spike_screen.c"
    INCLUDE_DIRS "." "../../common/"
    REQUIRES esp_lcd esp_driver_gpio esp_driver_i2c esp_driver_spi esp_timer esp_psram hal)

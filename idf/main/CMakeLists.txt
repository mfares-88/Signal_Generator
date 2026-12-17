# idf/main - the composition root (plan 21 §6.5): construct, wire, start tasks. It includes
# ports/board.h and no board-private header, holds no pin number, and never receives the Arduino
# compatibility directory (I7).
idf_build_get_property(SG_BOARD SG_BOARD)

# bench.cpp only in the bench image (D18). In IDF's early requirement pass CONFIG_SG_BENCH is not set
# yet; that pass reads only the requirements, so the source list does not matter there.
set(SG_MAIN_SRCS "app_main.cpp")
if(CONFIG_SG_BENCH)
    list(APPEND SG_MAIN_SRCS "bench.cpp")
endif()

idf_component_register(
    SRCS
        ${SG_MAIN_SRCS}
    PRIV_REQUIRES
        sg_core
        sg_app
        sg_platform
        ${SG_BOARD}
        esp_timer
        freertos
        heap
        spi_flash
        esp_psram
        esp_driver_gpio
        esp_system
        esp_hw_support)

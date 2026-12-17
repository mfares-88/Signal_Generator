# idf/main - the composition root (plan 21 §6.5): construct, wire, start tasks. It includes
# ports/board.h and no board-private header, holds no pin number, and never receives the Arduino
# compatibility directory (I7).
idf_build_get_property(SG_BOARD SG_BOARD)

idf_component_register(
    SRCS
        "app_main.cpp"
    PRIV_REQUIRES
        sg_core
        sg_app
        sg_platform
        ${SG_BOARD}
        esp_timer
        freertos
        heap
        spi_flash
        esp_psram)

# sg_platform - chip-independent ESP-IDF code of the signal generator (plan 21 §6.4): console
# UART, run-on-core, clock and log ports, the IDF twins of the Arduino-bound transports, and the
# bodies of the Arduino compatibility table (compat.cpp). This component never receives the
# arduino_compat include directory (I7, row D.8).
idf_component_register(
    SRCS
        "capture_none.cpp"
        "compat.cpp"
        "console_uart.cpp"
        "core_run.cpp"
        "fs_littlefs.cpp"
        "platform.cpp"
        "serial_cli_uart.cpp"
    INCLUDE_DIRS
        "."
    REQUIRES
        sg_core
        esp_timer
    PRIV_REQUIRES
        sg_app
        esp_driver_uart
        freertos
        joltwallet__littlefs)

# sg_app calls the compatibility bodies of this component and this component calls sg_app (the
# serial CLI twin, the LittleFSInit.h twin): plan 21 §12a item 2.
set_property(TARGET ${COMPONENT_LIB} APPEND PROPERTY LINK_INTERFACE_MULTIPLICITY 3)

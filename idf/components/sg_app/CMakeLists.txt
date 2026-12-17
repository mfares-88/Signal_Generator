# sg_app - the shared application files of lib/ and src/, compiled where they are, unchanged
# (plan 21 §6.2, D2, D3). Every file is named (no glob). The Arduino compatibility directory
# (platform/esp/arduino_compat, the closed table of plan 21 §6.4) is a PRIVATE include of this
# component only (I7, row D.8).
#
# Not compiled for the P4 (row D.11): src/main.cpp (twin: idf/main/app_main.cpp);
# lib/ui_lvgl/serial_cli.cpp (twin: platform/esp/sg_platform/serial_cli_uart.cpp);
# lib/storage/LittleFSInit.cpp (twin: sg_platform/fs_littlefs.cpp); lib/wifi_link/*.cpp (D10);
# lib/ckp_capture/EdgePulseCapture.cpp (D15);
# the two files of boards/jc4827w543.
idf_build_get_property(SG_REPO SG_REPO)
idf_build_get_property(SG_BOARD SG_BOARD)

set(SG_APP_LIB_SRCS
    "${SG_REPO}/lib/app_exec/ExecBind.cpp"
    "${SG_REPO}/lib/app_exec/ExecLog.cpp"
    "${SG_REPO}/lib/app_exec/PatternDir.cpp"
    "${SG_REPO}/lib/app_exec/StoredDir.cpp"
    "${SG_REPO}/lib/app_exec/TelHooks.cpp"
    "${SG_REPO}/lib/app_host/AppHost.cpp"
    "${SG_REPO}/lib/ckp_capture/CaptureRecorder.cpp"
    "${SG_REPO}/lib/ckp_gen/GenLog.cpp"
    "${SG_REPO}/lib/ckp_gen/TableCkpGenerator.cpp"
    "${SG_REPO}/lib/dsl/Compiler.cpp"
    "${SG_REPO}/lib/dsl/Lexer.cpp"
    "${SG_REPO}/lib/dsl/Parser.cpp"
    "${SG_REPO}/lib/dsl/Validator.cpp"
    "${SG_REPO}/lib/link_fw/pack_file_lfs.cpp"
    "${SG_REPO}/lib/link_fw/store_fw.cpp"
    "${SG_REPO}/lib/patterns/PatternLibrary.cpp"
    "${SG_REPO}/lib/storage/NvsStore.cpp"
    "${SG_REPO}/lib/storage/PatternStorage.cpp"
    "${SG_REPO}/lib/sweep/Sweep.cpp"
    "${SG_REPO}/lib/ui_lvgl/Registry.cpp"
    "${SG_REPO}/lib/ui_lvgl/ui_keypad.cpp"
    "${SG_REPO}/lib/ui_lvgl/ui_picker.cpp"
    "${SG_REPO}/lib/ui_lvgl/ui_shell.cpp"
    "${SG_REPO}/lib/ui_lvgl/ui_widgets.cpp"
    "${SG_REPO}/lib/ui_lvgl/screens_base/screen_advanced.cpp"
    "${SG_REPO}/lib/ui_lvgl/screens_base/screen_home.cpp"
    "${SG_REPO}/lib/ui_lvgl/screens_base/screen_sweep.cpp"
    "${SG_REPO}/lib/ui_lvgl/screens_base/screen_wave.cpp"
    "${SG_REPO}/lib/ui_lvgl/screens_base/screen_wifi.cpp"
    "${SG_REPO}/lib/ui_lvgl/screens_base/screens_base.cpp"
    "${SG_REPO}/lib/ui_model/Metrics.cpp"
    "${SG_REPO}/lib/ui_model/NumEntry.cpp"
    "${SG_REPO}/lib/ui_model/PickerModel.cpp"
    "${SG_REPO}/lib/ui_model/Stepper.cpp"
    "${SG_REPO}/lib/ui_model/WaveMeasure.cpp"
    "${SG_REPO}/lib/ui_model/WaveRaster.cpp"
    "${SG_REPO}/src/app_bus.cpp"
    "${SG_REPO}/src/exec_ports_esp.cpp"
    "${SG_REPO}/src/lv_pool_alloc.cpp"
    "${SG_REPO}/src/ui_modules_base.cpp")

idf_component_register(
    SRCS ${SG_APP_LIB_SRCS}
    INCLUDE_DIRS
        "${SG_REPO}/src"
        "${SG_REPO}/lib/app_exec"
        "${SG_REPO}/lib/app_host"
        "${SG_REPO}/lib/ckp_capture"
        "${SG_REPO}/lib/ckp_gen"
        "${SG_REPO}/lib/dsl"
        "${SG_REPO}/lib/link_fw"
        "${SG_REPO}/lib/patterns"
        "${SG_REPO}/lib/storage"
        "${SG_REPO}/lib/sweep"
        "${SG_REPO}/lib/ui_lvgl"
        "${SG_REPO}/lib/ui_lvgl/screens_base"
        "${SG_REPO}/lib/ui_model"
        "${SG_REPO}/lib/wifi_link"
    PRIV_INCLUDE_DIRS
        "${SG_REPO}/platform/esp/arduino_compat"
    REQUIRES
        sg_core
        lvgl__lvgl
        esp_driver_gpio
        esp_driver_gptimer
        esp_timer
        freertos
    PRIV_REQUIRES
        sg_platform
        ${SG_BOARD}
        nvs_flash
        esp_psram)

target_compile_definitions(${COMPONENT_LIB} PRIVATE SIGGEN_BACKEND_TABLE=1)
# D20: the DSL file store stays on its no-file-system path; only the pack store sees LittleFS.
if(CONFIG_SG_BOARD_HAS_FS)
    set_source_files_properties("${SG_REPO}/lib/link_fw/store_fw.cpp"
        PROPERTIES COMPILE_DEFINITIONS "SIGGEN_USE_LITTLEFS=1")
endif()

# Plan 21 §12a item 1 (recorded in _1.Plans/.cycle21-reports/B-progress.md): warning options for a
# shared file that GCC 15.2 at -O2 flags and the S3 compiler does not. Never on sg_core or new code.
#   lib/app_exec/StoredDir.cpp:17  -Wstringop-truncation: strncpy of kKeyBufLen-1 bytes followed by
#   an explicit terminator on the next line (a false positive; the file is in the S3 image, I1).
#   lib/storage/NvsStore.cpp:292,294  -Wformat-truncation: snprintf("%d") of a small schema number
#   into 8 bytes (bounded by snprintf). The same file's -Wunused-function (nvsSetU16, :164) is a
#   warning under the IDF defaults already.
set_source_files_properties("${SG_REPO}/lib/app_exec/StoredDir.cpp"
    PROPERTIES COMPILE_OPTIONS "-Wno-error=stringop-truncation")
set_source_files_properties("${SG_REPO}/lib/storage/NvsStore.cpp"
    PROPERTIES COMPILE_OPTIONS "-Wno-error=format-truncation")

# LVGL's own source (lv_mem_core_builtin.c) calls the pool hook sg_lv_pool_alloc of
# src/lv_pool_alloc.cpp (include/lv_conf.h LV_MEM_POOL_ALLOC, F15), but the managed LVGL component
# does not require this one: keep the symbol undefined from the start so the linker takes it from
# this library (the ESP-IDF "-u" idiom; plan 21 §12a item 2).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u sg_lv_pool_alloc")

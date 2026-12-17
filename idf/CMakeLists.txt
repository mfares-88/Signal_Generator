# idf/CMakeLists.txt - the ESP-IDF project of the signal generator (cycle 21, plan 21 §6.2, D1).
#
# One project for every IDF board. The board is chosen with -D SG_BOARD=<board>: that selects
# boards/<board>/ as a component and its sdkconfig.defaults.board. -D SG_BENCH=1 adds
# sdkconfig.bench (CONFIG_SG_BENCH=y); -D SG_FAULT=1 (with SG_BENCH) adds sdkconfig.fault. Build directory and generated sdkconfig are per board
# (idf/build/<board>[-bench]/sdkconfig); idf/build_board.sh is the one supported entry point.
#
# Checked against ESP-IDF v6.0.2: SDKCONFIG / SDKCONFIG_DEFAULTS are read by
# tools/cmake/project.cmake:6-10, 697-704 and tools/cmake/targets.cmake:52-61 (target guessed from
# the defaults files); EXTRA_COMPONENT_DIRS by project.cmake:451-496 (a directory with a
# CMakeLists.txt is one component, otherwise its sub-directories are scanned); a component is named
# by its directory (component.cmake:152-160); the build properties INCLUDE_DIRECTORIES and
# COMPILE_DEFINITIONS are applied to every component (component.cmake:470-472).
cmake_minimum_required(VERSION 3.22)

if(NOT DEFINED SG_BOARD OR "${SG_BOARD}" STREQUAL "")
    set(SG_BOARD "waveshare_p4_10in")
endif()
get_filename_component(SG_REPO "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(SG_BOARD_DIR "${SG_REPO}/boards/${SG_BOARD}")
if(NOT EXISTS "${SG_BOARD_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SG_BOARD=${SG_BOARD}: ${SG_BOARD_DIR} is not a board component")
endif()

set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults;${SG_BOARD_DIR}/sdkconfig.defaults.board")
if(SG_BENCH)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.bench")
endif()
# Fault build of row B-P4.F (bench image whose display pre-flight cannot fit).
if(SG_FAULT)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.fault")
endif()
# idf/components is scanned by IDF itself (the project's own components directory).
set(EXTRA_COMPONENT_DIRS "${SG_REPO}/platform/esp" "${SG_BOARD_DIR}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Project-wide (plan 21 D5, F15): LVGL reads the board's lv_conf_board.h, which includes the
# repository's include/lv_conf.h; LVGL's own sources then include include/lv_pool_alloc.h.
idf_build_set_property(INCLUDE_DIRECTORIES "${SG_REPO}/include" APPEND)
idf_build_set_property(COMPILE_DEFINITIONS "LV_CONF_PATH=${SG_BOARD_DIR}/lv_conf_board.h" APPEND)
# Read by the wrapper components to name the board component in their requirements.
idf_build_set_property(SG_BOARD "${SG_BOARD}")
idf_build_set_property(SG_REPO "${SG_REPO}")

project(siggen)

# Loop A simulator (plan 17 §5.10): LVGL 9.2.2 from .pio/libdeps (read only), the device's UI
# code, the host_sim board, the fake bus, the audit and the scenarios. No SDL, no download.
cmake_minimum_required(VERSION 3.16)
project(sim_lvgl C CXX)

get_filename_component(REPO "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(LVGL_DIR "${REPO}/.pio/libdeps/esp32-s3-n4r8/lvgl" CACHE PATH "LVGL 9.2.2 (read only)")

find_package(PkgConfig REQUIRED)
pkg_check_modules(PNG REQUIRED libpng)

file(GLOB_RECURSE LVGL_SRC CONFIGURE_DEPENDS "${LVGL_DIR}/src/*.c")
add_library(lvgl_sim STATIC ${LVGL_SRC})
set_target_properties(lvgl_sim PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_compile_options(lvgl_sim PRIVATE -w -std=gnu11)
target_include_directories(lvgl_sim PUBLIC "${LVGL_DIR}")
target_compile_definitions(lvgl_sim PUBLIC "LV_CONF_PATH=${REPO}/sim/lvgl/lv_conf_sim.h")

file(GLOB UI_SRC CONFIGURE_DEPENDS "${REPO}/lib/ui_lvgl/*.cpp" "${REPO}/lib/ui_lvgl/screens_base/*.cpp")
list(FILTER UI_SRC EXCLUDE REGEX "serial_cli\\.cpp$")
file(GLOB MODEL_SRC CONFIGURE_DEPENDS "${REPO}/lib/ui_model/*.cpp")
set(CORE_SRC
  "${REPO}/core/app_core/AppState.cpp" "${REPO}/core/app_core/Saved.cpp"
  "${REPO}/core/app_core/Stored.cpp" "${REPO}/core/app_core/UiPolicy.cpp"
  "${REPO}/lib/patterns/PatternLibrary.cpp")
file(GLOB BOARD_SRC CONFIGURE_DEPENDS "${REPO}/boards/host_sim/*.cpp")
file(GLOB_RECURSE SIM_SRC CONFIGURE_DEPENDS "${REPO}/sim/lvgl/*.cpp")
list(FILTER SIM_SRC EXCLUDE REGEX "/build/")

add_executable(sim_lvgl ${UI_SRC} ${MODEL_SRC} ${CORE_SRC} ${BOARD_SRC} ${SIM_SRC})
set_target_properties(sim_lvgl PROPERTIES CXX_STANDARD 17 CXX_EXTENSIONS ON)
target_compile_options(sim_lvgl PRIVATE -std=gnu++17 -Wall -Wextra -Werror)
target_include_directories(sim_lvgl PRIVATE
  "${REPO}/core" "${REPO}/ports" "${REPO}/lib/ui_lvgl" "${REPO}/lib/ui_lvgl/screens_base"
  "${REPO}/lib/ui_model" "${REPO}/lib/patterns" "${REPO}/lib/ckp_gen" "${REPO}/boards/host_sim" "${REPO}/sim/lvgl"
  ${PNG_INCLUDE_DIRS})
target_link_libraries(sim_lvgl PRIVATE lvgl_sim ${PNG_LIBRARIES} m)

# Two warnings that the cycle-16 screen_home.cpp already has (an unused function and an unused
# variable, both in the pick-list code that G6 deletes). They stay visible; they are not errors
# for that one file. G6 removes this line together with the code.
set_source_files_properties("${REPO}/lib/ui_lvgl/screens_base/screen_home.cpp" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-function;-Wno-error=unused-variable")

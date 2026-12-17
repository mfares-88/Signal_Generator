# sim_device (cycle 20 gate L4, plan 20 section 6.7): the core as a PC program speaking the link protocol.
# C++17, -Wall -Wextra -Werror, AddressSanitizer and UBSan on. No Arduino, ESP-IDF, FreeRTOS or LVGL.
cmake_minimum_required(VERSION 3.16)
project(sim_device CXX)

get_filename_component(REPO "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(CORE_SRC
  ${REPO}/core/app_core/AppState.cpp
  ${REPO}/core/app_core/Dispatch.cpp
  ${REPO}/core/app_core/Executor.cpp
  ${REPO}/core/app_core/Json.cpp
  ${REPO}/core/app_core/Net.cpp
  ${REPO}/core/app_core/NetExec.cpp
  ${REPO}/core/app_core/Text.cpp
  ${REPO}/core/app_profile/AppProfile.cpp
  ${REPO}/core/link_proto/Base64.cpp
  ${REPO}/core/link_proto/Line.cpp
  ${REPO}/core/link_proto/Session.cpp
  ${REPO}/core/link_ws/Sha1.cpp
  ${REPO}/core/link_ws/Ws.cpp
  ${REPO}/core/rec_store/PackStore.cpp
  ${REPO}/core/sig_codec/Crc32.cpp
  ${REPO}/core/sig_codec/Record.cpp
  ${REPO}/core/sig_compile/Compile.cpp
  ${REPO}/core/sig_compile/Events.cpp
  ${REPO}/core/sig_model/Profile.cpp)

add_executable(sim_device main.cpp device.cpp sysio.cpp ${CORE_SRC})
set_target_properties(sim_device PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(sim_device PRIVATE -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
target_link_options(sim_device PRIVATE -fsanitize=address,undefined)
target_include_directories(sim_device PRIVATE ${REPO}/core ${CMAKE_CURRENT_LIST_DIR})

# Desktop simulator: renders the real UI code (components/ui) headless into
# PNG screenshots and runs scripted gesture tests. No ESP-IDF needed.
#   cmake -S sim -B build-sim && cmake --build build-sim -j && ./build-sim/ui_sim out/
cmake_minimum_required(VERSION 3.16)
project(ui_sim C)
set(CMAKE_C_STANDARD 11)

set(LVGL_DIR "" CACHE PATH "Local LVGL 8.3 checkout (optional, else fetched)")
if(LVGL_DIR)
    set(lvgl_SOURCE_DIR ${LVGL_DIR})
else()
    include(FetchContent)
    FetchContent_Declare(lvgl GIT_REPOSITORY https://github.com/lvgl/lvgl.git GIT_TAG v8.3.11 GIT_SHALLOW TRUE)
    FetchContent_Populate(lvgl)
endif()

file(GLOB_RECURSE LVGL_SRCS ${lvgl_SOURCE_DIR}/src/*.c)
add_library(lvgl STATIC ${LVGL_SRCS})
target_include_directories(lvgl PUBLIC ${lvgl_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE)
target_compile_options(lvgl PRIVATE -w)

add_subdirectory(../components/gnss gnss)
add_subdirectory(../components/rid rid)
add_subdirectory(../components/imu imu)
add_subdirectory(../components/clock clock)
add_subdirectory(../components/sound sound)
add_subdirectory(../components/ui ui)

add_executable(ui_sim main.c hal_sim.c gnss_feed.c)
target_link_libraries(ui_sim ui gnss rid imu clock sound lvgl m z)

add_executable(test_gnss test_gnss.c)
target_link_libraries(test_gnss gnss)

add_executable(test_rid test_rid.c)
target_link_libraries(test_rid rid)

add_executable(test_imu test_imu.c)
target_link_libraries(test_imu imu)

add_executable(test_clock test_clock.c)
target_link_libraries(test_clock clock)

add_executable(test_snd test_snd.c)
target_link_libraries(test_snd sound)

# Platform-agnostic UI. Builds as an ESP-IDF component and, without IDF,
# as a plain static library for the desktop simulator in /sim.
# (no CONFIGURE_DEPENDS: IDF evaluates this file in CMake script mode too;
#  re-run cmake after adding a source file)
file(GLOB_RECURSE UI_SRCS "${CMAKE_CURRENT_LIST_DIR}/src/*.c")

if(ESP_PLATFORM)
    idf_component_register(SRCS ${UI_SRCS}
                           INCLUDE_DIRS "include"
                           PRIV_INCLUDE_DIRS "src"
                           REQUIRES lvgl gnss rid imu clock sound
                           PRIV_REQUIRES hal_esp)   # implementation of hal.h
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror)
else()
    add_library(ui STATIC ${UI_SRCS})
    target_include_directories(ui PUBLIC include PRIVATE src)
    target_link_libraries(ui PUBLIC lvgl gnss rid imu clock sound)
    target_compile_options(ui PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror)
endif()

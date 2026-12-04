# IMU: filter + angles (portable) and QMI8658 I2C reader (ESP-IDF only).
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/imu_core.c" "src/imu_qmi8658_esp.c"
                           INCLUDE_DIRS "include"
                           PRIV_REQUIRES driver esp_timer)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror -Wno-error=cpp)   # legacy i2c #warning
else()
    add_library(imu STATIC src/imu_core.c)
    target_include_directories(imu PUBLIC include)
    target_link_libraries(imu PUBLIC m)
    target_compile_options(imu PRIVATE -Wall -Wextra -Werror)
endif()

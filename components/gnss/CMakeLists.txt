# GNSS: NMEA parser + state (portable) and UART reader (ESP-IDF only).
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/gnss_core.c" "src/gnss_uart_esp.c"
                           INCLUDE_DIRS "include"
                           PRIV_REQUIRES driver esp_timer)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
else()
    add_library(gnss STATIC src/gnss_core.c)
    target_include_directories(gnss PUBLIC include)
    target_link_libraries(gnss PUBLIC m)
    target_compile_options(gnss PRIVATE -Wall -Wextra -Werror)
endif()

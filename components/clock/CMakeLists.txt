# Wall clock: calendar math + EU DST (portable), PCF85063 RTC (ESP-IDF only).
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/clock_core.c" "src/clock_rtc_esp.c"
                           INCLUDE_DIRS "include"
                           PRIV_REQUIRES driver esp_timer)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror -Wno-error=cpp)
else()
    add_library(clock STATIC src/clock_core.c)
    target_include_directories(clock PUBLIC include)
    target_compile_options(clock PRIVATE -Wall -Wextra -Werror)
endif()

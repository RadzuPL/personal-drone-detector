# Remote ID: decoder + drone table + demo fleet (portable) and radio (ESP-IDF only).
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/rid_core.c" "src/rid_demo.c" "src/rid_radio_esp.c"
                           INCLUDE_DIRS "include"
                           PRIV_REQUIRES esp_wifi esp_event nvs_flash bt esp_timer)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror)
else()
    add_library(rid STATIC src/rid_core.c src/rid_demo.c)
    target_include_directories(rid PUBLIC include)
    target_link_libraries(rid PUBLIC m)
    target_compile_options(rid PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror)
endif()

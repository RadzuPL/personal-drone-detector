# Wi-Fi STA/AP + web config + OTA. ESP-IDF only (the simulator fakes it in hal_sim.c).
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/net.c" "src/net_web.c"
                           INCLUDE_DIRS "include"
                           EMBED_TXTFILES "web/index.html"
                           PRIV_REQUIRES esp_wifi esp_netif esp_event esp_http_server nvs_flash
                                         app_update esp_app_format esp_timer)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror)
endif()

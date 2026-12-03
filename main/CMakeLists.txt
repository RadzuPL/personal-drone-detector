idf_component_register(SRCS "main.c" "hal_esp.c"
                       INCLUDE_DIRS "."
                       REQUIRES ui ws_bsp nvs_flash esp_app_format)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

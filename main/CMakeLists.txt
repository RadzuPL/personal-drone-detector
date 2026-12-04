idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "."
                       REQUIRES ui gnss imu net clock sound ws_bsp nvs_flash esp_app_format)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

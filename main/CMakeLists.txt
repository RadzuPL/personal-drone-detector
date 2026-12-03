idf_component_register(SRCS "main.c" "hal_esp.c"
                       INCLUDE_DIRS "."
                       REQUIRES ui ws_bsp nvs_flash esp_app_format)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

# components/ui calls hal_*() which main/hal_esp.c implements: let the
# linker resolve ui -> main (CMake repeats the static libs for the cycle).
idf_component_get_property(ui_lib ui COMPONENT_LIB)
target_link_libraries(${ui_lib} PUBLIC ${COMPONENT_LIB})

# UI sound effects: portable synth + I2S output (ESP-IDF only).
if(ESP_PLATFORM)
    idf_component_register(SRCS "src/snd_synth.c" "src/snd_esp.c"
                           INCLUDE_DIRS "include"
                           PRIV_REQUIRES driver)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Werror -Wno-error=cpp)
else()
    add_library(sound STATIC src/snd_synth.c)
    target_include_directories(sound PUBLIC include)
    target_compile_options(sound PRIVATE -Wall -Wextra -Werror)
endif()

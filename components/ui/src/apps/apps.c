/* App registry: launcher order. Add new apps here. */
#include "../ui_internal.h"

extern const ui_app_t app_drone, app_level, app_gnss, app_copy, app_decoder, app_ice, app_biomon, app_settings;

const ui_app_t *const ui_apps[] = {
    &app_drone, &app_gnss, &app_level, &app_copy, &app_decoder, &app_ice, &app_biomon, &app_settings,
};
const int ui_apps_n = sizeof(ui_apps) / sizeof(ui_apps[0]);

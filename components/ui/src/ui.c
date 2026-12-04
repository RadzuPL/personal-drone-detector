#include "ui.h"
#include "ui_internal.h"
#include "hal.h"

static const char *s_version = "dev";

void ui_set_version(const char *v) { s_version = v; }
const char *ui_version(void) { return s_version; }

void ui_start(lv_disp_t *disp, bool skip_boot)
{
    ui_theme_init(disp, 0);
    settings_load();
    if (g_state.net_mode != NET_OFF) hal_net_set((int)g_state.net_mode);
    shell_create();
    qp_create();
    gesture_init();
    hal_backlight_set(settings_brightness());
    if (skip_boot) lv_scr_load(shell_screen());
    else boot_run(shell_screen());
}

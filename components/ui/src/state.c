#include "app_state.h"

volatile app_state_t g_state = {
    .gps_hacc_m = -1.0f,
    .bat_mv = -1,
    .bat_pct = -1,
};

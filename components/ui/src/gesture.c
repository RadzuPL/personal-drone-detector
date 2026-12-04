/*
 * Gesture engine. The touch driver feeds raw samples (ui_input_feed); an
 * LVGL timer turns them into shell actions:
 *   - drag down from the top edge  -> quick panel follows the finger
 *   - drag up while panel is open  -> panel closes
 *   - swipe up from bottom edge    -> home (launcher)
 *   - swipe left/right in an app   -> next/previous page
 * Once a gesture is recognised, LVGL's own press is cancelled
 * (lv_indev_wait_release) so buttons under the finger don't fire.
 */
#include <stdlib.h>
#include "ui_internal.h"
#include "hal.h"

#define SLOP        10      /* px before a move counts as a drag      */
#define SWIPE_MIN   50      /* px for a horizontal page swipe         */
#define HOME_MIN    40      /* px for the swipe-up-home gesture       */

typedef enum { G_IDLE, G_TRACK, G_QP_PULL, G_QP_PUSH, G_HOME, G_PAGE, G_NONE } gstate_t;
typedef enum { Z_MID, Z_TOP, Z_BOTTOM, Z_QP } zone_t;

static volatile bool s_pressed;
static volatile int16_t s_x, s_y;
static bool s_was_pressed;
static int16_t s_sx, s_sy;
static gstate_t s_g = G_IDLE;
static zone_t s_zone;
static bool s_sleeping;
static uint32_t s_last_touch;

void ui_input_feed(bool pressed, int16_t x, int16_t y)
{
    s_pressed = pressed;
    if (pressed) {
        s_x = x;
        s_y = y;
    }
}

void ui_screen_sleep(void)
{
    s_sleeping = true;
    hal_backlight_set(0);
}

static lv_indev_t *pointer(void)
{
    lv_indev_t *i = NULL;
    while ((i = lv_indev_get_next(i)))
        if (lv_indev_get_type(i) == LV_INDEV_TYPE_POINTER) return i;
    return NULL;
}

static void cancel_lvgl_press(void)
{
    lv_indev_t *i = pointer();
    if (i) lv_indev_wait_release(i);
}

/* Does the pressed object want horizontal drags for itself? */
static bool target_claims_drag(void)
{
    lv_indev_t *i = pointer();
    if (!i) return false;
    lv_obj_t *o = i->proc.types.pointer.act_obj;
    for (; o; o = lv_obj_get_parent(o)) {
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_USER_1)) return true;
        if (lv_obj_check_type(o, &lv_slider_class) || lv_obj_check_type(o, &lv_arc_class) ||
            lv_obj_check_type(o, &lv_roller_class))
            return true;
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) &&
            (lv_obj_get_scroll_dir(o) & LV_DIR_HOR) &&
            lv_obj_get_scroll_left(o) + lv_obj_get_scroll_right(o) > 0)
            return true;
    }
    return false;
}

static void on_press(void)
{
    s_sx = s_x;
    s_sy = s_y;
    s_g = G_TRACK;
    if (qp_is_open()) s_zone = Z_QP;
    else if (s_sy < UI_EDGE_TOP) s_zone = Z_TOP;
    else if (s_sy > UI_H - UI_EDGE_BOTTOM) s_zone = Z_BOTTOM;
    else s_zone = Z_MID;
}

static void on_move(void)
{
    int dx = s_x - s_sx, dy = s_y - s_sy;
    switch (s_g) {
    case G_TRACK:
        if (abs(dx) < SLOP && abs(dy) < SLOP) return;
        if (s_zone == Z_TOP && dy > 0 && dy > abs(dx)) {
            s_g = G_QP_PULL;
            cancel_lvgl_press();
        } else if (s_zone == Z_QP && dy < 0 && -dy > abs(dx) && !target_claims_drag()) {
            s_g = G_QP_PUSH;
            cancel_lvgl_press();
        } else if (s_zone == Z_BOTTOM && dy < 0 && -dy > abs(dx)) {
            s_g = G_HOME;
            cancel_lvgl_press();
        } else if (s_zone == Z_MID && shell_in_app() && abs(dx) > 2 * abs(dy) && !target_claims_drag()) {
            s_g = G_PAGE;
            cancel_lvgl_press();
        } else {
            s_g = G_NONE;   /* ordinary drag/scroll: leave it to LVGL */
        }
        break;
    case G_QP_PULL:
        qp_drag_to(s_y);
        break;
    case G_QP_PUSH:
        qp_drag_to(UI_QP_H + (dy < 0 ? dy : 0));
        break;
    default:
        break;
    }
}

static void on_release(void)
{
    int dx = s_x - s_sx, dy = s_y - s_sy;
    switch (s_g) {
    case G_QP_PULL:
        qp_settle(s_y > UI_QP_H / 3);
        break;
    case G_QP_PUSH:
        qp_settle(dy > -UI_QP_H / 4);
        break;
    case G_HOME:
        if (-dy >= HOME_MIN) shell_go_home();
        break;
    case G_PAGE:
        if (abs(dx) >= SWIPE_MIN) shell_page_step(dx < 0 ? +1 : -1);
        break;
    default:
        break;
    }
    s_g = G_IDLE;
}

static void gesture_timer(lv_timer_t *t)
{
    bool p = s_pressed;
    if (p) s_last_touch = lv_tick_get();
    uint32_t to = settings_sleep_ms();
    if (!s_sleeping && to && lv_tick_elaps(s_last_touch) > to) ui_screen_sleep();
    if (s_sleeping) {
        if (p && !s_was_pressed) {
            s_sleeping = false;
            hal_backlight_set(settings_brightness());
            cancel_lvgl_press();
            s_g = G_NONE;
        }
        s_was_pressed = p;
        return;
    }
    if (p && !s_was_pressed) on_press();
    else if (p) on_move();
    else if (s_was_pressed) on_release();
    s_was_pressed = p;
}

void gesture_init(void)
{
    s_last_touch = lv_tick_get();
    lv_timer_create(gesture_timer, 10, NULL);
}

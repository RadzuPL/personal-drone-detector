/*
 * Home screen: grid of app tiles. Icons are Cyberpol alpha images tinted
 * with the theme colour (brand/icons_img.c); apps without one show their
 * LVGL symbol glyph.
 */
#include "ui_internal.h"

static void tile_cb(lv_event_t *e)
{
    ui_sfx(SND_CLICK);
    shell_open_app((int)(intptr_t)lv_event_get_user_data(e), 0);
}

static lv_obj_t *tile(lv_obj_t *parent, int idx)
{
    const ui_app_t *a = ui_apps[idx];
    lv_obj_t *t = lv_btn_create(parent);
    lv_obj_remove_style_all(t);
    lv_obj_set_size(t, 70, 66);            /* 52 icon + 5 gap + 9 label */
    lv_obj_add_event_cb(t, tile_cb, LV_EVENT_CLICKED, (void *)(intptr_t)idx);

    lv_obj_t *ic = lv_obj_create(t);
    lv_obj_remove_style_all(ic);
    lv_obj_add_style(ic, &ui_st_panel, 0);
    lv_obj_add_style(ic, &ui_st_fill_pri, LV_STATE_PRESSED);
    lv_obj_add_flag(ic, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ic, 52, 52);
    lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 0);

    /* cut corner accent */
    lv_obj_t *cc = ui_box(ic);
    lv_obj_add_style(cc, &ui_st_fill_sec, 0);
    lv_obj_set_size(cc, 8, 2);
    lv_obj_align(cc, LV_ALIGN_TOP_RIGHT, 5, -5);

    lv_obj_t *g;
    if (a->img) {
        g = lv_img_create(ic);
        lv_img_set_src(g, a->img);
        lv_obj_add_style(g, &ui_st_img_pri, 0);
    } else {
        g = ui_label(ic, &ui_st_icon, a->icon);
    }
    lv_obj_add_style(g, &ui_st_btn_pr, LV_STATE_PRESSED);   /* dark on the pressed fill */
    lv_obj_center(g);

    lv_obj_t *l = ui_label(t, &ui_st_mono, a->name);
    lv_obj_align_to(l, ic, LV_ALIGN_OUT_BOTTOM_MID, 0, 5);   /* caption hugs its own icon */
    return t;
}

static void pressed_mirror(lv_event_t *e)
{
    lv_obj_t *t = lv_event_get_target(e);
    lv_obj_t *ic = lv_obj_get_child(t, 0);
    lv_obj_t *g = lv_obj_get_child(ic, 1);   /* icon (child 0 is the corner accent) */
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        lv_obj_add_state(ic, LV_STATE_PRESSED);
        lv_obj_add_state(g, LV_STATE_PRESSED);
    } else {
        lv_obj_clear_state(ic, LV_STATE_PRESSED);
        lv_obj_clear_state(g, LV_STATE_PRESSED);
    }
}

lv_obj_t *launcher_create(lv_obj_t *parent)
{
    lv_obj_t *root = ui_box(parent);
    lv_obj_set_size(root, UI_W, UI_CONTENT_H);
    lv_obj_set_style_pad_all(root, 8, 0);

    ui_header(root, "MAIN MENU");

    lv_obj_t *grid = ui_box(root);
    lv_obj_set_size(grid, UI_W - 16, UI_CONTENT_H - 16 - 18 - 18);
    lv_obj_set_pos(grid, 0, 20);
    lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, 12, 0);    /* rows clearly apart from captions */
    lv_obj_set_style_pad_top(grid, 6, 0);

    for (int i = 0; i < ui_apps_n; i++) {
        lv_obj_t *t = tile(grid, i);
        lv_obj_add_event_cb(t, pressed_mirror, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(t, pressed_mirror, LV_EVENT_RELEASED, NULL);
        lv_obj_add_event_cb(t, pressed_mirror, LV_EVENT_PRESS_LOST, NULL);
    }

    lv_obj_t *foot = ui_label(root, &ui_st_mono_dim, "SWIPE  v QUICK  /  ^ HOME");
    lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -6);
    return root;
}

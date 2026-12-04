#include <stdarg.h>
#include <stdio.h>
#include "ui_internal.h"

void ui_label_printf(lv_obj_t *label, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    lv_label_set_text(label, buf);
}

lv_obj_t *ui_label(lv_obj_t *parent, lv_style_t *style, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    if (style) lv_obj_add_style(l, style, 0);
    lv_label_set_text(l, text);
    return l;
}

static void click_sfx(lv_event_t *e) { ui_sfx(SND_CLICK); }

lv_obj_t *ui_btn(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = lv_btn_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_add_style(b, &ui_st_btn, 0);
    lv_obj_add_style(b, &ui_st_btn_on, LV_STATE_CHECKED);
    lv_obj_add_style(b, &ui_st_btn_pr, LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, click_sfx, LV_EVENT_CLICKED, NULL);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    if (text) {
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, text);
        lv_obj_center(l);
    }
    return b;
}

lv_obj_t *ui_box(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *ui_header(lv_obj_t *parent, const char *text)
{
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_size(row, LV_PCT(100), 14);
    lv_obj_t *l = ui_label(row, &ui_st_mono, NULL);
    lv_label_set_text_fmt(l, "// %s", text);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *rule = ui_box(row);
    lv_obj_add_style(rule, &ui_st_fill_dim, 0);
    lv_obj_set_size(rule, LV_PCT(100), 1);
    lv_obj_align(rule, LV_ALIGN_BOTTOM_MID, 0, 0);
    return row;
}

void ui_stub_page(lv_obj_t *page, const char *title, const char *stage, const char *what)
{
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(page, 8, 0);
    lv_obj_set_style_pad_row(page, 8, 0);
    ui_header(page, title);

    lv_obj_t *box = lv_obj_create(page);
    lv_obj_remove_style_all(box);
    lv_obj_add_style(box, &ui_st_frame_sec, 0);
    lv_obj_set_size(box, LV_PCT(100), 64);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *t = ui_label(box, &ui_st_title, "MODULE PENDING");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_t *s = ui_label(box, &ui_st_mono_sec, stage);
    lv_obj_align(s, LV_ALIGN_BOTTOM_MID, 0, -10);

    lv_obj_t *d = ui_label(page, &ui_st_dim, what);
    lv_obj_set_width(d, LV_PCT(100));
    lv_label_set_long_mode(d, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(d, UI_FONT_SMALL, 0);
}

void ui_claim_drag(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_USER_1);
}

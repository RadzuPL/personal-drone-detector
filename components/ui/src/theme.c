#include "theme.h"

/* extra parentheses: LV_COLOR_MAKE shifts its arguments unparenthesised */
#define C(hex) LV_COLOR_MAKE((((hex) >> 16) & 0xFF), (((hex) >> 8) & 0xFF), ((hex) & 0xFF))

static const ui_palette_t s_pals[] = {
    { "NEON",      C(0x07060D), C(0x13101F), C(0x00F0FF), C(0xFF2A9D), C(0xDDF9FF), C(0x4C7A87), C(0x39FF88), C(0xFFC400), C(0xFF2A4D) },
    { "HAZARD",    C(0x000000), C(0x141300), C(0xFCEE0A), C(0xFFFFFF), C(0xFFF6A0), C(0x7A7300), C(0xB6FF3A), C(0xFF8C00), C(0xFF2A2A) },
    { "TERMINAL",  C(0x000A02), C(0x02180A), C(0x2BFF66), C(0xB8FFC9), C(0x2BFF66), C(0x167A33), C(0x2BFF66), C(0xD8FF3A), C(0xFF5533) },
    { "AMBER CRT", C(0x0A0500), C(0x1A0E00), C(0xFFB000), C(0xFF6A00), C(0xFFD27F), C(0x7F5800), C(0xC8FF4A), C(0xFF6A00), C(0xFF3B1F) },
    { "BLOODLINE", C(0x080002), C(0x1C0308), C(0xFF1744), C(0xEDEDED), C(0xFFDDE4), C(0x7F2638), C(0x5CFF9D), C(0xFFB300), C(0xFF1744) },
};
#define PAL_COUNT ((int)(sizeof(s_pals) / sizeof(s_pals[0])))

lv_style_t ui_st_screen, ui_st_panel, ui_st_frame, ui_st_frame_sec, ui_st_title, ui_st_mono,
    ui_st_mono_dim, ui_st_mono_sec, ui_st_text, ui_st_dim, ui_st_accent, ui_st_warn, ui_st_alert,
    ui_st_ok, ui_st_icon, ui_st_btn, ui_st_btn_pr, ui_st_btn_on, ui_st_logo_pri, ui_st_logo_sec,
    ui_st_fill_pri, ui_st_fill_sec, ui_st_fill_dim, ui_st_scrim, ui_st_img_pri, ui_st_img_sec,
    ui_st_frame_dim, ui_st_big, ui_st_mono_alert, ui_st_mono_ok, ui_st_line_dim, ui_st_line_pri, ui_st_line_sec;

static int s_idx;
static lv_disp_t *s_disp;

int ui_theme_count(void) { return PAL_COUNT; }
int ui_theme_index(void) { return s_idx; }
const char *ui_theme_name(int i) { return s_pals[(i % PAL_COUNT + PAL_COUNT) % PAL_COUNT].name; }
const ui_palette_t *ui_pal(void) { return &s_pals[s_idx]; }
const ui_palette_t *ui_pal_at(int i) { return &s_pals[(i % PAL_COUNT + PAL_COUNT) % PAL_COUNT]; }

static void init_once(void)
{
    lv_style_t *all[] = { &ui_st_screen, &ui_st_panel, &ui_st_frame, &ui_st_frame_sec, &ui_st_title,
        &ui_st_mono, &ui_st_mono_dim, &ui_st_mono_sec, &ui_st_text, &ui_st_dim, &ui_st_accent,
        &ui_st_warn, &ui_st_alert, &ui_st_ok, &ui_st_icon, &ui_st_btn, &ui_st_btn_pr, &ui_st_btn_on,
        &ui_st_logo_pri, &ui_st_logo_sec, &ui_st_fill_pri, &ui_st_fill_sec, &ui_st_fill_dim, &ui_st_scrim, &ui_st_img_pri, &ui_st_img_sec,
        &ui_st_frame_dim, &ui_st_big, &ui_st_mono_alert, &ui_st_mono_ok, &ui_st_line_dim, &ui_st_line_pri, &ui_st_line_sec };
    for (unsigned i = 0; i < sizeof(all) / sizeof(all[0]); i++) lv_style_init(all[i]);
}

static void set_text(lv_style_t *s, lv_color_t c, const lv_font_t *f)
{
    lv_style_set_text_color(s, c);
    if (f) lv_style_set_text_font(s, f);
}

static void set_outline(lv_style_t *s, lv_color_t c, lv_coord_t w)
{
    lv_style_set_bg_opa(s, LV_OPA_TRANSP);
    lv_style_set_border_color(s, c);
    lv_style_set_border_width(s, w);
    lv_style_set_border_opa(s, LV_OPA_COVER);
    lv_style_set_radius(s, 0);
}

static void set_fill(lv_style_t *s, lv_color_t c)
{
    lv_style_set_bg_color(s, c);
    lv_style_set_bg_opa(s, LV_OPA_COVER);
    lv_style_set_line_color(s, c);
    lv_style_set_arc_color(s, c);
    lv_style_set_border_width(s, 0);
}

static void build_styles(const ui_palette_t *p)
{
    lv_style_set_bg_color(&ui_st_screen, p->bg);
    lv_style_set_bg_opa(&ui_st_screen, LV_OPA_COVER);
    set_text(&ui_st_screen, p->text, UI_FONT_BODY);

    lv_style_set_bg_color(&ui_st_panel, p->surface);
    lv_style_set_bg_opa(&ui_st_panel, LV_OPA_COVER);
    lv_style_set_border_color(&ui_st_panel, p->primary);
    lv_style_set_border_width(&ui_st_panel, 1);
    lv_style_set_radius(&ui_st_panel, 0);
    lv_style_set_pad_all(&ui_st_panel, 6);
    set_text(&ui_st_panel, p->text, NULL);

    set_outline(&ui_st_frame, p->primary, 1);
    set_outline(&ui_st_frame_sec, p->secondary, 1);
    set_outline(&ui_st_frame_dim, p->text_dim, 1);
    set_text(&ui_st_big, p->primary, UI_FONT_HUGE);
    set_text(&ui_st_mono_alert, p->alert, UI_FONT_MONO_S);
    set_text(&ui_st_mono_ok, p->ok, UI_FONT_MONO_S);
    lv_style_set_line_color(&ui_st_line_dim, p->text_dim);
    lv_style_set_line_color(&ui_st_line_pri, p->primary);
    lv_style_set_line_color(&ui_st_line_sec, p->secondary);
    set_outline(&ui_st_logo_pri, p->primary, 3);
    set_outline(&ui_st_logo_sec, p->secondary, 3);

    set_text(&ui_st_title, p->primary, UI_FONT_MONO_L);
    set_text(&ui_st_mono, p->primary, UI_FONT_MONO_S);
    set_text(&ui_st_mono_dim, p->text_dim, UI_FONT_MONO_S);
    set_text(&ui_st_mono_sec, p->secondary, UI_FONT_MONO_S);
    set_text(&ui_st_text, p->text, NULL);
    set_text(&ui_st_dim, p->text_dim, NULL);
    set_text(&ui_st_accent, p->secondary, NULL);
    set_text(&ui_st_warn, p->warn, NULL);
    set_text(&ui_st_alert, p->alert, NULL);
    set_text(&ui_st_ok, p->ok, NULL);
    set_text(&ui_st_icon, p->primary, UI_FONT_ICON);

    lv_style_set_bg_color(&ui_st_btn, p->surface);
    lv_style_set_bg_opa(&ui_st_btn, LV_OPA_COVER);
    lv_style_set_border_color(&ui_st_btn, p->primary);
    lv_style_set_border_width(&ui_st_btn, 1);
    lv_style_set_radius(&ui_st_btn, 0);
    lv_style_set_shadow_width(&ui_st_btn, 0);
    lv_style_set_pad_all(&ui_st_btn, 4);
    set_text(&ui_st_btn, p->primary, UI_FONT_MONO_S);

    lv_style_set_bg_color(&ui_st_btn_pr, p->primary);
    lv_style_set_text_color(&ui_st_btn_pr, p->bg);
    lv_style_set_img_recolor(&ui_st_btn_pr, p->bg);      /* tinted icons on a pressed fill */

    lv_style_set_bg_color(&ui_st_btn_on, p->secondary);
    lv_style_set_bg_opa(&ui_st_btn_on, LV_OPA_30);
    lv_style_set_border_color(&ui_st_btn_on, p->secondary);
    lv_style_set_text_color(&ui_st_btn_on, p->secondary);

    set_fill(&ui_st_fill_pri, p->primary);
    set_fill(&ui_st_fill_sec, p->secondary);
    set_fill(&ui_st_fill_dim, p->text_dim);

    lv_style_set_img_recolor(&ui_st_img_pri, p->primary);
    lv_style_set_img_recolor_opa(&ui_st_img_pri, LV_OPA_COVER);
    lv_style_set_img_recolor(&ui_st_img_sec, p->secondary);
    lv_style_set_img_recolor_opa(&ui_st_img_sec, LV_OPA_COVER);

    lv_style_set_bg_color(&ui_st_scrim, lv_color_black());
    lv_style_set_bg_opa(&ui_st_scrim, LV_OPA_70);
}

void ui_theme_init(lv_disp_t *disp, int index)
{
    s_disp = disp;
    init_once();
    ui_theme_apply(index);
}

void ui_theme_apply(int index)
{
    s_idx = (index % PAL_COUNT + PAL_COUNT) % PAL_COUNT;
    const ui_palette_t *p = &s_pals[s_idx];
    build_styles(p);
    lv_theme_t *th = lv_theme_default_init(s_disp, p->primary, p->secondary, true, UI_FONT_BODY);
    lv_disp_set_theme(s_disp, th);
    lv_obj_report_style_change(NULL);
}

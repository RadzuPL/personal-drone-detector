/*
 * Colour themes. RULE: UI code never sets colours locally — it only adds
 * the shared styles below. Then ui_theme_apply() recolours the live UI
 * in place, without rebuilding screens.
 */
#pragma once
#include <stdbool.h>
#include "lvgl.h"

typedef struct {
    const char *name;
    lv_color_t bg;         /* screen background                 */
    lv_color_t surface;    /* panels, tiles                     */
    lv_color_t primary;    /* main accent: frames, text         */
    lv_color_t secondary;  /* second accent: highlights, alerts */
    lv_color_t text;       /* body text                         */
    lv_color_t text_dim;   /* labels, grid lines                */
    lv_color_t ok;
    lv_color_t warn;
    lv_color_t alert;
} ui_palette_t;

#define UI_FONT_MONO_S  (&lv_font_unscii_8)
#define UI_FONT_MONO_L  (&lv_font_unscii_16)
#define UI_FONT_BODY    (&lv_font_montserrat_14)
#define UI_FONT_SMALL   (&lv_font_montserrat_12)
#define UI_FONT_BIG     (&lv_font_montserrat_20)
#define UI_FONT_ICON    (&lv_font_montserrat_28)
#define UI_FONT_HUGE    (&lv_font_montserrat_48)

void ui_theme_init(lv_disp_t *disp, int index);
void ui_theme_apply(int index);
int  ui_theme_index(void);
int  ui_theme_count(void);
const char *ui_theme_name(int index);
const ui_palette_t *ui_pal(void);
const ui_palette_t *ui_pal_at(int index);

extern lv_style_t ui_st_screen;     /* bg + body text                     */
extern lv_style_t ui_st_panel;      /* surface + primary border           */
extern lv_style_t ui_st_frame;      /* transparent, primary border        */
extern lv_style_t ui_st_frame_sec;  /* transparent, secondary border      */
extern lv_style_t ui_st_title;      /* primary, big mono                  */
extern lv_style_t ui_st_mono;       /* primary, small mono                */
extern lv_style_t ui_st_mono_dim;   /* dim, small mono                    */
extern lv_style_t ui_st_mono_sec;   /* secondary, small mono              */
extern lv_style_t ui_st_text;       /* body text colour                   */
extern lv_style_t ui_st_dim;        /* dim text                           */
extern lv_style_t ui_st_accent;     /* secondary text                     */
extern lv_style_t ui_st_warn;       /* warning text                       */
extern lv_style_t ui_st_alert;      /* alert text                         */
extern lv_style_t ui_st_ok;         /* ok text                            */
extern lv_style_t ui_st_icon;       /* big symbol glyph, primary          */
extern lv_style_t ui_st_btn;        /* button idle                        */
extern lv_style_t ui_st_btn_pr;     /* button pressed (state selector)    */
extern lv_style_t ui_st_btn_on;     /* toggle checked (state selector)    */
extern lv_style_t ui_st_logo_pri;   /* thick primary outline              */
extern lv_style_t ui_st_logo_sec;   /* thick secondary outline            */
extern lv_style_t ui_st_fill_pri;   /* solid primary fill (bars, dots)    */
extern lv_style_t ui_st_fill_sec;   /* solid secondary fill               */
extern lv_style_t ui_st_fill_dim;   /* solid dim fill                     */
extern lv_style_t ui_st_scrim;      /* dark translucent overlay           */
extern lv_style_t ui_st_img_pri;    /* tint alpha images primary          */
extern lv_style_t ui_st_img_sec;    /* tint alpha images secondary        */
extern lv_style_t ui_st_frame_dim;  /* transparent, dim border            */
extern lv_style_t ui_st_big;        /* huge digits, primary               */
extern lv_style_t ui_st_mono_alert; /* alert, small mono                  */
extern lv_style_t ui_st_mono_ok;    /* ok, small mono                     */
extern lv_style_t ui_st_line_dim;   /* lv_line colour only, dim           */
extern lv_style_t ui_st_line_pri;   /* lv_line colour only, primary       */
extern lv_style_t ui_st_line_sec;   /* lv_line colour only, secondary     */

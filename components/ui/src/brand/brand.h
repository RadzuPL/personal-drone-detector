/*
 * ===================================================================
 *  BRANDING — the ONLY place where the fictional manufacturer lives.
 * ===================================================================
 *  Vendor: CYBERPOL SYSTEMS (fictional). Logo source: assets/brand/cyberpol.dxf,
 *  regenerate images with tools/logo_dxf2assets.py.
 *  Product / OS names below are proposals — change freely here; nothing
 *  else in the UI hardcodes a vendor or product name.
 */
#pragma once
#include "lvgl.h"

#define BRAND_VENDOR        "CYBERPOL SYSTEMS"
#define BRAND_VENDOR_SHORT  "CPL"
#define BRAND_PRODUCT       "DD-1 SKYWATCH"         /* proposal */
#define BRAND_TAGLINE       "AERIAL RECON UNIT"     /* proposal */
#define BRAND_OS_NAME       "CPL//OS"               /* proposal */
#define BRAND_COPYRIGHT     "(C) 2077 " BRAND_VENDOR

/* Alpha-only logo bitmaps (tinted with the theme colour at draw time). */
LV_IMG_DECLARE(img_cyberpol_emblem_96);
LV_IMG_DECLARE(img_cyberpol_emblem_40);
LV_IMG_DECLARE(img_cyberpol_emblem_14);
LV_IMG_DECLARE(img_cyberpol_wordmark_200);

/* Launcher app icons, 36x36 alpha (tools/gen_app_icons.py). */
LV_IMG_DECLARE(img_icon_drone);
LV_IMG_DECLARE(img_icon_gnss);
LV_IMG_DECLARE(img_icon_level);
LV_IMG_DECLARE(img_icon_copy);
LV_IMG_DECLARE(img_icon_decoder);
LV_IMG_DECLARE(img_icon_ice);
LV_IMG_DECLARE(img_icon_biomon);
LV_IMG_DECLARE(img_icon_settings);

/** Emblem in primary colour. size: 96, 40 or 14 px (nearest is used). */
lv_obj_t *brand_logo_create(lv_obj_t *parent, lv_coord_t size);
/** "CYBERPOL SYSTEMS" wordmark, 200 px wide, in primary colour. */
lv_obj_t *brand_wordmark_create(lv_obj_t *parent);

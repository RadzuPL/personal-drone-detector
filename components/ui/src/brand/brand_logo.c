#include "brand.h"
#include "../theme.h"

lv_obj_t *brand_logo_create(lv_obj_t *parent, lv_coord_t size)
{
    const lv_img_dsc_t *src = size >= 70 ? &img_cyberpol_emblem_96
                            : size >= 24 ? &img_cyberpol_emblem_40
                                         : &img_cyberpol_emblem_14;
    lv_obj_t *img = lv_img_create(parent);
    lv_img_set_src(img, src);
    lv_obj_add_style(img, &ui_st_img_pri, 0);
    return img;
}

lv_obj_t *brand_wordmark_create(lv_obj_t *parent)
{
    lv_obj_t *img = lv_img_create(parent);
    lv_img_set_src(img, &img_cyberpol_wordmark_200);
    lv_obj_add_style(img, &ui_st_img_pri, 0);
    return img;
}

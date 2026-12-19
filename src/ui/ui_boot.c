/*
 * ui_boot.c  -  Boot screen
 */
#include "ui_boot.h"
#include "ui_priv.h"
#include "ui_theme.h"
#include "esp_app_desc.h"
#include <stdio.h>

#define BAR_W 320

static struct {
    lv_obj_t *root, *bar, *what;
} BT;

static lv_obj_t *centred(lv_obj_t *parent, const char *t, ui_weight_t w, int32_t px, lv_opa_t opa)
{
    lv_obj_t *l = ui_label(parent, t, w, px, UI_WHITE, opa);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

void ui_boot_create(lv_obj_t *scr)
{
    BT.root = lv_image_create(scr);
    lv_image_set_src(BT.root, ui_data_bg());
    ui_cover(BT.root);
    lv_obj_set_pos(BT.root, 0, 0);
    lv_obj_set_size(BT.root, UI_W, UI_H);
    lv_obj_set_clickable(BT.root, true);                       /* nothing below gets a touch */
    lv_obj_set_scrollable(BT.root, false);

    lv_obj_t *col = ui_col(BT.root, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(col, LV_ALIGN_CENTER, 0, -20);
    centred(col, "Helia", UI_W600, 56, LV_OPA_COVER);
    lv_obj_t *sub = centred(col, "Personal weather buddy", UI_W500, 20, UI_OPA_T2);
    lv_obj_set_style_margin_top(sub, 6, 0);

    BT.bar = lv_bar_create(col);
    lv_obj_set_size(BT.bar, BAR_W, 6);
    lv_obj_set_style_margin_top(BT.bar, 48, 0);
    lv_bar_set_range(BT.bar, 0, 100);
    lv_obj_set_style_radius(BT.bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(BT.bar, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(BT.bar, 40, LV_PART_MAIN);
    lv_obj_set_style_radius(BT.bar, 3, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(BT.bar, lv_color_hex(UI_SUN), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(BT.bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(BT.bar, 250, LV_PART_MAIN);   /* glides between stages */
    BT.what = centred(col, "Starting", UI_W500, 17, UI_OPA_T3);
    lv_obj_set_style_margin_top(BT.what, 14, 0);

    char v[48];
    snprintf(v, sizeof(v), "Firmware %s", esp_app_get_description()->version);
    lv_obj_t *ver = centred(BT.root, v, UI_W500, 16, UI_OPA_T3);
    lv_obj_align(ver, LV_ALIGN_BOTTOM_MID, 0, -32);
}

void ui_boot_progress(int pct, const char *what)
{
    if (!BT.root) return;
    lv_bar_set_value(BT.bar, LV_CLAMP(0, pct, 100), LV_ANIM_ON);
    if (what) lv_label_set_text(BT.what, what);
}

void ui_boot_raise(void)
{
    if (BT.root) lv_obj_move_foreground(BT.root);
}

void ui_boot_close(void)
{
    if (!BT.root) return;
    lv_obj_delete(BT.root);
    BT.root = BT.bar = BT.what = NULL;
}

bool ui_boot_shown(void) { return BT.root != NULL; }

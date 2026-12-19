/*
 * ui_theme.c  -  Font cache and widget builders
 */
#include "ui_theme.h"
#include "lvgl_private.h"   /* lv_cover_check_info_t, obj->coords */
#include "ui_env.h"
#include "assets/fonts_bm.h"
#include <stdio.h>

/* TinyTTF for every font: UI_TTF=1 in the simulator, or build with -DUI_FONTS_TTF=1 */
#if defined(UI_FONTS_TTF) && UI_FONTS_TTF
#define UI_TTF_ONLY() 1
#elif HELIA_SIM
#define UI_TTF_ONLY() (ui_env("UI_TTF") != NULL)
#else
#define UI_TTF_ONLY() 0
#endif

/* ---------------------------------------------------------------- fonts */
/* Pre-rendered bitmap fonts (assets/fonts_bm.h); TinyTTF only for sizes not pre-built and as the
 * fallback of "subset" fonts. */
#define FONT_CACHE_MAX 48
#define GLYPH_CACHE 96          /* TinyTTF: glyphs per font instance */

static struct { ui_weight_t w; int32_t px; const lv_font_t *f; } s_fonts[FONT_CACHE_MAX];
static int s_nfonts;
static const uint16_t WEIGHT[] = {[UI_W300] = 300, [UI_W500] = 500, [UI_W600] = 600, [UI_W700] = 700};

static lv_font_t *ttf_create(ui_weight_t w, int32_t px)
{
    static const struct { const uint8_t *data; const size_t *size; } ttf[] = {
        [UI_W300] = {figtree_300_ttf, &figtree_300_ttf_size},
        [UI_W500] = {figtree_500_ttf, &figtree_500_ttf_size},
        [UI_W600] = {figtree_600_ttf, &figtree_600_ttf_size},
        [UI_W700] = {figtree_700_ttf, &figtree_700_ttf_size},
    };
    lv_font_t *f = lv_tiny_ttf_create_data_ex(ttf[w].data, *ttf[w].size, px, LV_FONT_KERNING_NORMAL, GLYPH_CACHE);
    if (!f) LV_LOG_WARN("font %d/%d failed", (int)w, (int)px);
    return f;
}

static const ui_bm_font_t *bm_find(ui_weight_t w, int32_t px)
{
    if (UI_TTF_ONLY()) return NULL;
    for (int i = 0; i < UI_BM_FONT_COUNT; i++)
        if (UI_BM_FONTS[i].weight == WEIGHT[w] && UI_BM_FONTS[i].px == px) return &UI_BM_FONTS[i];
    return NULL;
}

/* font for (w, px) with fallback: the bitmap font itself, or a RAM copy with its fallback set */
static const lv_font_t *font_make(ui_weight_t w, int32_t px, const lv_font_t *fallback)
{
    const ui_bm_font_t *bm = bm_find(w, px);
    if (!bm) {
        lv_font_t *f = ttf_create(w, px);
        if (f) f->fallback = fallback;
        if (f && !UI_TTF_ONLY()) LV_LOG_WARN("font %d/%d not pre-built: TinyTTF (add it to make_assets.py BM_FONTS)", WEIGHT[w], (int)px);
        return f;
    }
    if (bm->subset) {                                        /* its missing characters, from TinyTTF */
        lv_font_t *t = ttf_create(w, px);
        if (t) { t->fallback = fallback; fallback = t; }
    }
    if (!fallback) return bm->font;
    lv_font_t *f = lv_malloc(sizeof(*f));
    if (!f) return bm->font;
    *f = *bm->font;
    f->fallback = fallback;
    return f;
}

const lv_font_t *ui_font(ui_weight_t w, int32_t px)
{
    for (int i = 0; i < s_nfonts; i++)
        if (s_fonts[i].w == w && s_fonts[i].px == px) return s_fonts[i].f;
    const lv_font_t *f = font_make(w, px, NULL);
    if (!f) return LV_FONT_DEFAULT;
#if HELIA_SIM
    if (ui_env("UI_FONTS")) fprintf(stderr, "font W%d %d (#%d)%s\n", WEIGHT[w], (int)px, s_nfonts + 1, bm_find(w, px) ? "" : " TinyTTF");
#endif
    if (s_nfonts < FONT_CACHE_MAX) {
        s_fonts[s_nfonts].w = w; s_fonts[s_nfonts].px = px; s_fonts[s_nfonts].f = f;
        s_nfonts++;
    }
    else LV_LOG_WARN("font cache full: %d/%d not cached", WEIGHT[w], (int)px);
    return f;
}

const lv_font_t *ui_font_fallback(ui_weight_t w, int32_t px, const lv_font_t *fallback)
{
    const lv_font_t *f = font_make(w, px, fallback);
    return f ? f : fallback;
}

/* ---------------------------------------------------------------- builders */
lv_obj_t *ui_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

lv_obj_t *ui_card(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h, lv_opa_t opa, int32_t radius)
{
    lv_obj_t *o = ui_box(parent, x, y, w, h);
    lv_obj_set_style_bg_color(o, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_set_style_radius(o, radius, 0);
    if (opa > LV_OPA_TRANSP && opa < LV_OPA_COVER) ui_glass(o, opa);
    return o;
}

/* ---------------------------------------------------------------- tinted glass (see ui_theme.h) */
#define GLASS_MIN_PX 2500                /* smaller (bars, dots, rules) stay translucent: cheap */
#define GLASS_ROOTS 8

typedef struct glass_s {
    lv_obj_t *obj;
    lv_opa_t opa, opa_pr;                /* the glass's white, and pressed (ui_tap); 0 = no press look */
    int8_t state;                        /* 0 not yet tinted, 1 tinted, -1 left translucent */
    struct glass_s *next;
} glass_t;

static glass_t *g_glass;
static struct { lv_obj_t *root; lv_draw_buf_t *const *bg; } g_root[GLASS_ROOTS];
static int g_nroot;
static bool g_glass_pending;

static glass_t *glass_find(const lv_obj_t *o)
{
    for (glass_t *g = g_glass; g; g = g->next)
        if (g->obj == o) return g;
    return NULL;
}

static void glass_deleted(lv_event_t *e)
{
    glass_t *g = lv_event_get_user_data(e);
    for (glass_t **pp = &g_glass; *pp; pp = &(*pp)->next)
        if (*pp == g) { *pp = g->next; break; }
    lv_free(g);
}

/* the background under a row band: average of rows y..y+3 between x1 and x2 (RGB565 buffer) */
static void bg_avg(const lv_draw_buf_t *bg, int32_t x1, int32_t x2, int32_t y, uint32_t *r, uint32_t *gg, uint32_t *b)
{
    const int32_t w = (int32_t)bg->header.w, h = (int32_t)bg->header.h;
    x1 = LV_CLAMP(0, x1, w - 1);
    x2 = LV_CLAMP(x1, x2, w - 1);
    uint32_t sr = 0, sg = 0, sb = 0, n = 0;
    for (int32_t yy = y; yy < y + 4; yy++) {
        const uint16_t *row = (const uint16_t *)(bg->data + (size_t)LV_CLAMP(0, yy, h - 1) * bg->header.stride);
        for (int32_t x = x1; x <= x2; x += 3) {
            const uint16_t c = row[x];
            sr += ((c >> 11) & 0x1F) * 255 / 31;
            sg += ((c >> 5) & 0x3F) * 255 / 63;
            sb += (c & 0x1F) * 255 / 31;
            n++;
        }
    }
    *r = n ? sr / n : 0;
    *gg = n ? sg / n : 0;
    *b = n ? sb / n : 0;
}

/* glass colour over (r, g, b): white of each nested layer, outermost first, then `own` */
static lv_color_t glass_mix(uint32_t r, uint32_t g, uint32_t b, const lv_opa_t *layers, int n, lv_opa_t own)
{
    for (int i = n - 1; i >= -1; i--) {
        const uint32_t a = i >= 0 ? layers[i] : own;
        r += (255 - r) * a / 255;
        g += (255 - g) * a / 255;
        b += (255 - b) * a / 255;
    }
    return lv_color_make((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

static void glass_tint(glass_t *g)
{
    lv_obj_t *o = g->obj;
    /* the root it sits on, and the glass it sits in (nested glass: each layer of white counts) */
    lv_opa_t layers[6];
    int nl = 0, ri = -1;
    for (lv_obj_t *p = lv_obj_get_parent(o); p && ri < 0; p = lv_obj_get_parent(p)) {
        for (int i = 0; i < g_nroot; i++)
            if (g_root[i].root == p) ri = i;
        glass_t *pg = ri < 0 ? glass_find(p) : NULL;
        if (pg && pg->state >= 0 && nl < 6) layers[nl++] = pg->opa;
    }
    if (ri < 0 || !*g_root[ri].bg) return;              /* not on a known background (yet) */
    lv_area_t a, ra;
    lv_obj_get_coords(o, &a);
    lv_obj_get_coords(g_root[ri].root, &ra);
    if (g->state == 0) {
        if (lv_area_get_size(&a) < GLASS_MIN_PX || !lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), lv_color_white())) {
            g->state = -1;                                 /* a small or coloured box: stays as it is */
            return;
        }
        g->state = 1;
    }
    lv_area_move(&a, -ra.x1, -ra.y1);
    const lv_draw_buf_t *bg = *g_root[ri].bg;
    const int32_t inset = LV_MIN(lv_obj_get_style_radius(o, LV_PART_MAIN), lv_area_get_width(&a) / 3);
    uint32_t tr, tg, tb, br, bgc, bb;
    bg_avg(bg, a.x1 + inset, a.x2 - inset, a.y1, &tr, &tg, &tb);
    bg_avg(bg, a.x1 + inset, a.x2 - inset, a.y2 - 3, &br, &bgc, &bb);
    const lv_color_t top = glass_mix(tr, tg, tb, layers, nl, g->opa), bot = glass_mix(br, bgc, bb, layers, nl, g->opa);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, top, 0);
    lv_obj_set_style_bg_grad_color(o, bot, 0);
    lv_obj_set_style_bg_grad_dir(o, lv_color_eq(top, bot) ? LV_GRAD_DIR_NONE : LV_GRAD_DIR_VER, 0);
    if (g->opa_pr) {
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(o, glass_mix(tr, tg, tb, layers, nl, g->opa_pr), LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(o, glass_mix(br, bgc, bb, layers, nl, g->opa_pr), LV_STATE_PRESSED);
    }
}

/* outer glass first: a nested card reads its parent's state */
static void glass_tint_tree(void)
{
    for (int depth = 0; depth < 6; depth++)
        for (glass_t *g = g_glass; g; g = g->next) {
            int d = 0;
            for (lv_obj_t *p = lv_obj_get_parent(g->obj); p; p = lv_obj_get_parent(p)) if (glass_find(p)) d++;
            if (d == depth && g->state >= 0) glass_tint(g);
        }
}

static void glass_async(void *u)
{
    (void)u;
    g_glass_pending = false;
    ui_glass_refresh();
}

static void glass_later(void)
{
    if (g_glass_pending) return;
    g_glass_pending = true;
    lv_async_call(glass_async, NULL);
}

void ui_glass(lv_obj_t *card, lv_opa_t opa)
{
    glass_t *g = glass_find(card);
    if (!g) {
        g = lv_malloc_zeroed(sizeof(*g));
        if (!g) return;
        g->obj = card;
        g->next = g_glass;
        g_glass = g;
        lv_obj_add_event_cb(card, glass_deleted, LV_EVENT_DELETE, g);
    }
    g->opa = opa;
    glass_later();                                        /* once the layout is done */
}

void ui_glass_set_opa(lv_obj_t *card, lv_opa_t opa)
{
    glass_t *g = glass_find(card);
    if (!g || g->state < 0) { lv_obj_set_style_bg_opa(card, opa, 0); return; }
    if (g->opa == opa) return;
    g->opa = opa;
    if (g->state > 0) glass_tint(g);
}

void ui_glass_pressed(lv_obj_t *card, lv_opa_t opa)
{
    glass_t *g = glass_find(card);
    if (!g) { lv_obj_set_style_bg_opa(card, opa, LV_STATE_PRESSED); return; }
    g->opa_pr = opa;
    if (g->state > 0) glass_tint(g);
    else lv_obj_set_style_bg_opa(card, opa, LV_STATE_PRESSED);   /* until tinted (or for good) */
}

void ui_glass_root(lv_obj_t *root, lv_draw_buf_t *const *bg)
{
    for (int i = 0; i < g_nroot; i++)
        if (g_root[i].root == root) { g_root[i].bg = bg; glass_later(); return; }
    if (g_nroot < GLASS_ROOTS) {
        g_root[g_nroot].root = root;
        g_root[g_nroot++].bg = bg;
    }
    glass_later();
}

void ui_glass_refresh(void)
{
    if (!g_glass) return;
    lv_obj_update_layout(lv_obj_get_screen(g_glass->obj));
    glass_tint_tree();
}

/* ---------------------------------------------------------------- opaque images */
static void cover_cb(lv_event_t *e)
{
    lv_cover_check_info_t *info = lv_event_get_param(e);
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    if (info->res == LV_COVER_RES_MASKED || !lv_image_get_src(o)) return;
    if (lv_area_is_in(info->area, &o->coords, 0)) info->res = LV_COVER_RES_COVER;
}

void ui_cover(lv_obj_t *img) { lv_obj_add_event_cb(img, cover_cb, LV_EVENT_COVER_CHECK, NULL); }

lv_obj_t *ui_label(lv_obj_t *parent, const char *text, ui_weight_t w, int32_t px, uint32_t rgb, lv_opa_t opa)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text ? text : "");
    lv_obj_set_style_text_font(l, ui_font(w, px), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(rgb), 0);
    lv_obj_set_style_text_opa(l, opa, 0);
    return l;
}

lv_obj_t *ui_icon(lv_obj_t *parent, const lv_image_dsc_t *img, uint32_t rgb, lv_opa_t recolor_opa)
{
    lv_obj_t *i = lv_image_create(parent);
    lv_image_set_src(i, img);
    if (recolor_opa) {
        lv_obj_set_style_image_recolor(i, lv_color_hex(rgb), 0);
        lv_obj_set_style_image_recolor_opa(i, recolor_opa, 0);
    }
    return i;
}

static lv_obj_t *flex(lv_obj_t *parent, lv_flex_flow_t flow, int32_t gap, lv_flex_align_t cross)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);
    lv_obj_set_size(o, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(o, flow);
    lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, cross, cross);
    lv_obj_set_style_pad_column(o, gap, 0);
    lv_obj_set_style_pad_row(o, gap, 0);
    return o;
}
lv_obj_t *ui_row(lv_obj_t *parent, int32_t gap, lv_flex_align_t cross) { return flex(parent, LV_FLEX_FLOW_ROW, gap, cross); }
lv_obj_t *ui_col(lv_obj_t *parent, int32_t gap, lv_flex_align_t cross) { return flex(parent, LV_FLEX_FLOW_COLUMN, gap, cross); }

lv_obj_t *ui_card_label(lv_obj_t *parent, const lv_image_dsc_t *icon, const char *text)
{
    lv_obj_t *r = ui_row(parent, 8, LV_FLEX_ALIGN_CENTER);
    if (icon) lv_obj_set_style_image_opa(ui_icon(r, icon, UI_WHITE, 0), UI_OPA_T2, 0);
    ui_label(r, text, UI_W500, 18, UI_WHITE, UI_OPA_T2);
    return r;
}

static void ext_draw_cb(lv_event_t *e)
{
    lv_event_set_ext_draw_size(e, (int32_t)(intptr_t)lv_event_get_user_data(e));
}

void ui_overflow(lv_obj_t *obj, int32_t px)
{
    lv_obj_set_overflow_visible(obj, true);
    lv_obj_add_event_cb(obj, ext_draw_cb, LV_EVENT_REFR_EXT_DRAW_SIZE, (void *)(intptr_t)px);
    lv_obj_refresh_ext_draw_size(obj);
}

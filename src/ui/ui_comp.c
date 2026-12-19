/*
 * ui_comp.c  -  Shared page components
 */
#include "ui_comp.h"
#include "ui_priv.h"
#include "lvgl_private.h"   /* LVGL internals */
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const uint32_t UI_RAMP_AIR[6] = {0x5BE38F, 0xC7E35B, 0xFFC145, 0xFF8A4C, 0xFF5C6C, 0xB06BFF};
const uint32_t UI_RAMP_SUN[5] = {0x9BE15D, 0xF7D748, 0xFFA53D, 0xFF5C5C, 0xB06BFF};

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
/* while a muted (offline) widget draws, every colour turns grey and fades: no level colours */
static bool g_mute;
static lv_opa_t opa_f(float a) { return (lv_opa_t)clampf(a * (g_mute ? 0.5f : 1) * 255 + 0.5f, 0, 255); }
static lv_color_t col(uint32_t rgb)
{
    if (!g_mute) return lv_color_hex(rgb);
    uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
    uint32_t y = (r * 77 + g * 150 + b * 29) >> 8;          /* luma, then a cool neutral grey */
    y = 120 + y * 100 / 255;
    return lv_color_make((uint8_t)(y - 6), (uint8_t)y, (uint8_t)(y + 12 > 255 ? 255 : y + 12));
}

/* ================================================================ text + layout */
#define TOPBAR_MAX 8
static lv_obj_t *g_dates[TOPBAR_MAX], *g_rows[TOPBAR_MAX * 2];   /* rows: left groups + centre pills */
static int g_ndates, g_nrows;
static int g_pill_idx = -1;                                       /* Home's own page pill: rests out of sight */
static bool g_pill_on = true;                                     /* its idle state */

/* shown or hidden, never faded (style_opa on a container renders it through a layer) */
static void row_apply(int i)
{
    bool show = i != g_pill_idx || g_pill_on;
    if (lv_obj_is_hidden(g_rows[i]) == show) lv_obj_set_hidden(g_rows[i], !show);
}

static void on_home(lv_event_t *e) { (void)e; ui_goto(PAGE_HOME); }

lv_obj_t *ui_topbar(lv_obj_t *tile, const lv_image_dsc_t *icon, const char *page, bool home_btn)
{
    lv_obj_t *r = ui_row(tile, 20, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(r, 32, 24);
    lv_obj_set_height(r, 52);
    if (home_btn) {
        lv_obj_t *hb = ui_row(r, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(hb, 52, 52);
        lv_obj_set_style_radius(hb, 26, 0);
        lv_obj_set_style_bg_color(hb, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(hb, UI_OPA_PILL, 0);
        lv_obj_set_flex_align(hb, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ui_icon(hb, &img_li_home_24, UI_PILL_TEXT, LV_OPA_COVER);
        lv_obj_set_ext_click_area(hb, 12);                      /* a corner target: forgiving */
        ui_tap(hb, on_home, NULL);
    }
    lv_obj_t *date = ui_label(r, "", UI_W600, 22, UI_WHITE, LV_OPA_COVER);

    lv_obj_t *pill = ui_row(tile, 8, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(pill, 52);
    lv_obj_set_style_pad_left(pill, 16, 0);
    lv_obj_set_style_pad_right(pill, 22, 0);
    lv_obj_set_style_radius(pill, 26, 0);
    lv_obj_set_style_bg_color(pill, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(pill, UI_OPA_PILL, 0);
    lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 24);
    ui_icon(pill, icon, UI_PILL_TEXT, LV_OPA_COVER);
    ui_label(pill, page, UI_W700, 24, UI_PILL_TEXT, LV_OPA_COVER);

    if (g_ndates < TOPBAR_MAX) {
        g_dates[g_ndates++] = date;
        g_rows[g_nrows++] = r;
        if (!home_btn) g_pill_idx = g_nrows;                     /* the page without a home button is Home */
        g_rows[g_nrows++] = pill;
    }
    return r;
}

lv_obj_t *ui_topbar_home_pill(void) { return g_pill_idx < 0 ? NULL : g_rows[g_pill_idx]; }
lv_obj_t *ui_topbar_row(int i) { return i >= 0 && i < g_nrows ? g_rows[i] : NULL; }

void ui_topbar_home_pill_show(bool show)
{
    if (g_pill_idx < 0) return;
    g_pill_on = show;
    row_apply(g_pill_idx);
}

void ui_topbar_date(time_t now)
{
    char b[48];
    ui_fmt_date(now, b, sizeof(b));
    for (int i = 0; i < g_ndates; i++) lv_label_set_text(g_dates[i], b);
}

lv_obj_t *ui_tile(lv_obj_t *parent, int32_t x, int32_t y, const lv_image_dsc_t *icon, const char *title, lv_obj_t **verdict)
{
    lv_obj_t *t = ui_card(parent, x, y, 292, 328, UI_OPA_GLASS, UI_RADIUS);
    lv_obj_t *l = ui_card_label(t, icon, title);
    lv_obj_set_pos(l, 24, 22);
    lv_obj_t *v = ui_label(t, "", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(v, 24, 22 + 22 + 10);
    lv_obj_set_width(v, 248);                      /* 244 + 4: LVGL measures ~2 px wide */
    lv_obj_set_style_text_line_space(v, 1, 0);     /* line-height 1.25 */
    if (verdict) *verdict = v;
    return t;
}

/* big value baseline: 22 + 8 px above the tile bottom */
void ui_bigval(lv_obj_t *tile, lv_obj_t **value, lv_obj_t **unit)
{
    const lv_font_t *fv = ui_font(UI_W500, 52), *fu = ui_font(UI_W500, 22);
    const int32_t base = 328 - 22 - 8;
    lv_obj_t *r = ui_row(tile, 4, LV_FLEX_ALIGN_END);
    lv_obj_set_pos(r, 24, base - (lv_font_get_line_height(fv) - fv->base_line));
    *value = ui_label(r, "", UI_W500, 52, UI_WHITE, LV_OPA_COVER);
    *unit = ui_label(r, "", UI_W500, 22, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_translate_y(*unit, -(fv->base_line - fu->base_line), 0);
}

static uint32_t utf8_next(const char **p)
{
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t c = s[0];
    int n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
    if (n) c &= 0x3F >> n;
    int i = 1;
    for (; i <= n && s[i]; i++) c = (c << 6) | (s[i] & 0x3F);
    *p += i;
    return c;
}

int32_t ui_text_w(const char *s, const lv_font_t *f)
{
    int32_t w = 0;
    uint32_t c = *s ? utf8_next(&s) : 0;
    while (c) {
        uint32_t n = *s ? utf8_next(&s) : 0;
        w += lv_font_get_glyph_width(f, c, n);
        c = n;
    }
    return w;
}

void ui_bigval_fit(lv_obj_t *value, const char *text, int32_t max_w)
{
    static const int PX[] = {52, 44, 34};
    const lv_font_t *f0 = ui_font(UI_W500, 52), *f = f0;
    for (unsigned i = 0; i < sizeof(PX) / sizeof(PX[0]); i++) {
        f = ui_font(UI_W500, PX[i]);
        if (ui_text_w(text, f) + 2 <= max_w) break;           /* +2: LVGL's own measure runs a little wider */
    }
    lv_label_set_text(value, text);
    if (lv_obj_get_style_text_font(value, 0) == f) return;
    lv_obj_set_style_text_font(value, f, 0);
    /* the row aligns the line boxes' bottoms: lift a smaller font onto the 52 px baseline */
    lv_obj_set_style_translate_y(value, -(f0->base_line - f->base_line), 0);
}

lv_obj_t *ui_cap(lv_obj_t *tile, const char *text, int32_t bottom)
{
    lv_obj_t *c = ui_label(tile, text, UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_align(c, LV_ALIGN_BOTTOM_LEFT, 24, -bottom);
    return c;
}

void ui_center_value(lv_obj_t *parent, int32_t y, int32_t h, int32_t px, lv_obj_t **value, lv_obj_t **cap)
{
    lv_obj_t *box = ui_box(parent, 0, y, lv_obj_get_style_width(parent, 0), h);
    lv_obj_t *c = ui_col(box, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(c);
    /* value at line-height 1: trim the label box to px */
    lv_obj_t *vb = ui_box(c, 0, 0, LV_SIZE_CONTENT, px);
    ui_overflow(vb, px / 4);
    *value = ui_label(vb, "", UI_W600, px, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_y(*value, (px - lv_font_get_line_height(ui_font(UI_W600, px))) / 2);
    *cap = ui_label(c, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
}

lv_obj_t *ui_caps_row(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const char *const *texts, int n, lv_obj_t **labels)
{
    lv_obj_t *r = ui_row(parent, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(r, x, y);
    lv_obj_set_width(r, w);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < n; i++) {
        lv_obj_t *l = ui_label(r, texts[i], UI_W500, 16, UI_WHITE, UI_OPA_T2);
        if (labels) labels[i] = l;
    }
    return r;
}

/* ================================================================ ramp fill (see ui_comp.h) */
void ui_ramp_fill(lv_layer_t *ly, const lv_point_t *p, int n, int32_t y_top, int32_t y_bot, lv_color_t c, float opa_top)
{
    const lv_color_t cs[2] = {c, c};
    const float span = (float)LV_MAX(1, y_bot - y_top);
#define RAMP(y) ((lv_opa_t)lroundf(255 * opa_top * clampf(1 - ((float)(y) - y_top) / span, 0, 1)))
    for (int i = 1; i < n; i++) {
        const int32_t xa = p[i - 1].x, xb = p[i].x, ya = p[i - 1].y, yc = p[i].y;
        if (xb <= xa) continue;
        const int32_t ylo = LV_MAX(ya, yc), yhi = LV_MIN(ya, yc);
        if (ylo < y_bot) {                                /* under the lower end: a plain ramp */
            lv_draw_rect_dsc_t fd;
            lv_draw_rect_dsc_init(&fd);
            const lv_opa_t op[2] = {RAMP(ylo), 0};
            lv_grad_init_stops(&fd.bg_grad, cs, op, NULL, 2);
            lv_grad_vertical_init(&fd.bg_grad);
            lv_area_t a = {xa, ylo, xb - 1, y_bot - 1};
            lv_draw_rect(ly, &fd, &a);
        }
        if (ylo > yhi) {                                  /* the slope above it */
            lv_draw_triangle_dsc_t td;
            lv_draw_triangle_dsc_init(&td);
            const lv_opa_t op[2] = {RAMP(yhi), RAMP(ylo)};
            lv_grad_init_stops(&td.grad, cs, op, NULL, 2);
            lv_grad_vertical_init(&td.grad);
            td.p[0].x = xa; td.p[0].y = ya;
            td.p[1].x = xb; td.p[1].y = yc;
            td.p[2].x = ya > yc ? xb : xa; td.p[2].y = ylo;   /* the corner under the higher end */
            lv_draw_triangle(ly, &td);
        }
    }
#undef RAMP
}

/* ================================================================ custom-drawn widgets */
typedef enum { W_SOFT, W_SCALE, W_GAUGE, W_COMPASS, W_SUNARC, W_MOON, W_SPARK, W_LEVEL } wkind_t;

#define SPARK_MAX 128

typedef struct {
    wkind_t kind;
    float frac, band0, band1, aux;
    bool dot, ticks, knob, waning, muted;
    uint32_t rgb;
    int32_t sw;
    const uint32_t *ramp;
    int nramp;
    char text[24];
    lv_draw_buf_t *sprite;
    float *v;
    int n;
    float min, max, th;
} wstate_t;

static void w_delete(lv_event_t *e)
{
    wstate_t *s = lv_obj_get_user_data(lv_event_get_target_obj(e));
    if (!s) return;
    if (s->sprite) lv_draw_buf_destroy(s->sprite);
    lv_free(s->v);
    lv_free(s);
}

static void w_draw(lv_event_t *e);

static lv_obj_t *widget(lv_obj_t *parent, wkind_t k, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *o = ui_box(parent, x, y, w, h);
    wstate_t *s = lv_malloc_zeroed(sizeof(*s));
    s->kind = k;
    s->band0 = s->band1 = -1;
    lv_obj_set_user_data(o, s);
    lv_obj_add_event_cb(o, w_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, w_delete, LV_EVENT_DELETE, NULL);
    return o;
}
static wstate_t *st(lv_obj_t *o) { return lv_obj_get_user_data(o); }

/* drawing primitives */
static void rect(lv_layer_t *ly, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t r, uint32_t rgb, float opa)
{
    if (x2 < x1 || y2 < y1) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = r;
    d.bg_color = col(rgb);
    d.bg_opa = opa_f(opa);
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(ly, &d, &a);
}
static void circle(lv_layer_t *ly, float cx, float cy, float r, uint32_t rgb, float opa, int32_t border, uint32_t border_rgb)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = col(rgb);
    d.bg_opa = opa_f(opa);
    if (border) { d.border_width = border; d.border_color = col(border_rgb); d.border_opa = LV_OPA_COVER; }
    lv_area_t a = {(int32_t)lroundf(cx - r), (int32_t)lroundf(cy - r), (int32_t)lroundf(cx + r) - 1, (int32_t)lroundf(cy + r) - 1};
    lv_draw_rect(ly, &d, &a);
}
static void seg(lv_layer_t *ly, float x1, float y1, float x2, float y2, int32_t w, uint32_t rgb, float opa, bool round)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = col(rgb);
    d.opa = opa_f(opa);
    d.width = w;
    d.round_start = d.round_end = round;
    d.p1.x = (int32_t)lroundf(x1); d.p1.y = (int32_t)lroundf(y1);
    d.p2.x = (int32_t)lroundf(x2); d.p2.y = (int32_t)lroundf(y2);
    lv_draw_line(ly, &d);
}
static void arc(lv_layer_t *ly, float cx, float cy, int32_t outer_r, int32_t w, float a0, float a1, uint32_t rgb, float opa, bool rounded)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = col(rgb);
    d.opa = opa_f(opa);
    d.center.x = (int32_t)lroundf(cx);
    d.center.y = (int32_t)lroundf(cy);
    d.radius = (uint16_t)outer_r;
    d.width = w;
    d.start_angle = a0 >= 360 ? fmodf(a0, 360) : a0;
    d.end_angle = a1 > 360 ? fmodf(a1, 360) : a1;      /* 0..360 stays a full ring */
    d.rounded = rounded;
    lv_draw_arc(ly, &d);
}
static void text(lv_layer_t *ly, const char *t, ui_weight_t w, int32_t px, uint32_t rgb, float opa, float cx, float cy, lv_text_align_t al)
{
    const lv_font_t *f = ui_font(w, px);
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = t;
    d.font = f;
    d.color = col(rgb);
    d.opa = opa_f(opa);
    d.align = al;
    d.text_local = 1;
    int32_t lh = lv_font_get_line_height(f);
    lv_area_t a = {(int32_t)cx - 100, (int32_t)lroundf(cy - lh / 2.0f), (int32_t)cx + 100, (int32_t)lroundf(cy + lh / 2.0f)};
    if (al == LV_TEXT_ALIGN_LEFT) { a.x1 = (int32_t)cx; a.x2 = (int32_t)cx + 200; }
    lv_draw_label(ly, &d, &a);
}

/* ---------------------------------------------------------------- moon sprite */
static void moon_sprite(wstate_t *s, int size)
{
    if (!s->sprite) s->sprite = lv_draw_buf_create((uint32_t)size, (uint32_t)size, LV_COLOR_FORMAT_ARGB8888, 0);
    if (!s->sprite) return;
    lv_draw_buf_clear(s->sprite, NULL);
    const float r = size / 2.0f - 2, c = size / 2.0f, k = s->frac / 100, rx = fabsf(1 - 2 * k) * r;
    for (int y = 0; y < size; y++) {
        uint8_t *row = s->sprite->data + (size_t)y * s->sprite->header.stride;
        for (int x = 0; x < size; x++) {
            int lit = 0, disc = 0;
            for (int q = 0; q < 16; q++) {
                float u = x + ((q & 3) + 0.5f) / 4 - c, v = y + ((q >> 2) + 0.5f) / 4 - c;
                if (u * u + v * v > r * r) continue;
                disc++;
                float side = s->waning ? -u : u;                     /* > 0 on the lit half */
                bool in_ell = rx > 0.01f && (u * u) / (rx * rx) + (v * v) / (r * r) <= 1;
                bool l = k < 0.5f ? (side > 0 && !in_ell) : (side > 0 || in_ell);
                lit += l;
            }
            uint8_t *p = row + x * 4;
            if (!disc) continue;
            if (lit) {   /* radial #FFF6D8 → #E9D39A from (40%, 35%) */
                float gx = (x - 0.4f * size) / (0.7f * size), gy = (y - 0.35f * size) / (0.7f * size);
                float g = clampf(sqrtf(gx * gx + gy * gy), 0, 1);
                float R = 0xFF + (0xE9 - 0xFF) * g, G = 0xF6 + (0xD3 - 0xF6) * g, B = 0xD8 + (0x9A - 0xD8) * g;
                /* blend lit over the dark disc (white .14) by coverage */
                float fl = lit / 16.0f, fd = disc / 16.0f, a = fl + (fd - fl) * 0.14f;
                p[0] = (uint8_t)((B * fl + 255 * (fd - fl) * 0.14f) / fmaxf(a, 1e-3f));
                p[1] = (uint8_t)((G * fl + 255 * (fd - fl) * 0.14f) / fmaxf(a, 1e-3f));
                p[2] = (uint8_t)((R * fl + 255 * (fd - fl) * 0.14f) / fmaxf(a, 1e-3f));
                p[3] = opa_f(a);
            } else {
                p[0] = p[1] = p[2] = 255;
                p[3] = opa_f(0.14f * disc / 16.0f);
            }
        }
    }
}

/* ---------------------------------------------------------------- draw */
static void w_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    lv_layer_t *ly = lv_event_get_layer(e);
    wstate_t *s = st(o);
    lv_area_t co;
    lv_obj_get_coords(o, &co);
    const int32_t W = lv_area_get_width(&co), H = lv_area_get_height(&co);
    const float X = (float)co.x1, Y = (float)co.y1;
    g_mute = s->muted;

    switch (s->kind) {
    case W_SOFT: {
        const int32_t ty = co.y1 + 5;
        rect(ly, co.x1, ty, co.x2, ty + 11, 6, 0xFFFFFF, 0.25f);
        if (s->band0 >= 0) rect(ly, co.x1 + (int32_t)(s->band0 * W), ty, co.x1 + (int32_t)(s->band1 * W) - 1, ty + 11, 6, 0x5BE38F, 0.45f);
        if (s->dot) circle(ly, X + s->frac * W, Y + 11, 11, 0xFFFFFF, 1, 0, 0);
        else if (s->frac > 0) {
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.radius = 6;
            d.bg_opa = LV_OPA_COVER;
            lv_color_t cols[2] = {col(0xD8F6FF), col(0x7FD3F7)};
            lv_grad_init_stops(&d.bg_grad, cols, NULL, NULL, 2);
            lv_grad_horizontal_init(&d.bg_grad);
            lv_area_t a = {co.x1, ty, co.x1 + (int32_t)(s->frac * W) - 1, ty + 11};
            lv_draw_rect(ly, &d, &a);
        }
        break;
    }
    case W_SCALE: {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.radius = 6;
        d.bg_opa = LV_OPA_COVER;
        lv_color_t cols[LV_GRADIENT_MAX_STOPS];
        for (int i = 0; i < s->nramp; i++) cols[i] = col(s->ramp[i]);
        lv_grad_init_stops(&d.bg_grad, cols, NULL, NULL, s->nramp);
        lv_grad_horizontal_init(&d.bg_grad);
        lv_area_t a = {co.x1, co.y1 + 7, co.x2, co.y1 + 18};
        lv_draw_rect(ly, &d, &a);
        float cx = clampf(s->frac * W, 13, W - 13);
        circle(ly, X + cx, Y + 13, 13, s->rgb, 1, 4, 0xFFFFFF);
        if (s->text[0]) text(ly, s->text, UI_W700, 16, UI_WHITE, 1, X + cx, Y + 13, LV_TEXT_ALIGN_CENTER);
        break;
    }
    case W_GAUGE: {
        const float c = W / 2.0f, r = W / 2.0f - s->sw / 2.0f - (s->ticks ? 10 : 0);
        const float a0 = 135, a1 = 405, av = a0 + (a1 - a0) * clampf(s->frac, 0, 1);
        if (s->ticks)
            for (int i = 0; i <= 60; i++) {
                float a = (a0 + (a1 - a0) * i / 60) * (float)M_PI / 180, r0 = r + s->sw / 2.0f + 3, r1 = r + s->sw / 2.0f + (i % 5 ? 7 : 11);
                seg(ly, X + c + r0 * cosf(a), Y + c + r0 * sinf(a), X + c + r1 * cosf(a), Y + c + r1 * sinf(a), 2, 0xFFFFFF, i % 5 ? 0.35f : 0.7f, false);
            }
        const int32_t outer = (int32_t)lroundf(r + s->sw / 2.0f);
        arc(ly, X + c, Y + c, outer, s->sw, a0, a1, 0xFFFFFF, 0.22f, true);
        if (av > a0 + 0.5f) arc(ly, X + c, Y + c, outer, s->sw, a0, av, s->rgb, 1, true);
        if (s->knob) {
            float a = av * (float)M_PI / 180;
            circle(ly, X + c + r * cosf(a), Y + c + r * sinf(a), s->sw / 2.0f + 3, 0xFFFFFF, 1, 0, 0);
        }
        break;
    }
    case W_COMPASS: {
        const float c = W / 2.0f, r = W / 2.0f - 14;
        arc(ly, X + c, Y + c, (int32_t)lroundf(r + 11), 22, 0, 360, 0xFFFFFF, 0.2f, false);
        if (s->n == 16 && s->v) {
            /* wind rose: petal length = share of time per sector, stacked by speed band */
            const float r0 = 36, r1 = r - 15;
            float fmax = 0, fk[16];
            for (int k = 0; k < 16; k++) {
                fk[k] = 0;
                for (int b = 0; b < 4; b++) fk[k] += s->v[k * 4 + b];
                fmax = fmaxf(fmax, fk[k]);
            }
            /* dark well under the petals keeps the band colours readable on light skies */
            arc(ly, X + c, Y + c, (int32_t)lroundf(r1), (int32_t)lroundf(r1), 0, 360, 0x0F1A3C, 0.8f, false);
            arc(ly, X + c, Y + c, (int32_t)lroundf(r1), 1, 0, 360, 0xFFFFFF, 0.14f, false);
            for (int k = 0; fmax > 0 && k < 16; k++) {
                if (!(fk[k] > 0)) continue;
                float a0 = k * 22.5f - 90 - 9.5f, a1 = a0 + 19;      /* LVGL angles: 0 = east, clockwise */
                if (a0 < 0) a0 += 360;
                if (a1 < 0) a1 += 360;
                float scale = (r1 - r0) / fmax, cum = 0;
                if (fk[k] * scale < 2) continue;                    /* slivers read as noise at this size */
                for (int b = 0; b < 4; b++) {
                    float f = s->v[k * 4 + b];
                    if (f <= 0) continue;
                    float ra = r0 + cum * scale + (cum > 0 ? 1 : 0);
                    cum += f;
                    float rb = r0 + cum * scale;
                    if (rb - ra >= 0.75f)
                        arc(ly, X + c, Y + c, (int32_t)lroundf(rb), (int32_t)LV_MAX(1, lroundf(rb - ra)), a0, a1, UI_WIND_BAND_RGB[b], 1, false);
                }
            }
        }
        for (int d = 0; d < 360; d += 15) {
            if (d % 90 == 0) continue;
            float a = d * (float)M_PI / 180;
            seg(ly, X + c + (r - 4) * sinf(a), Y + c - (r - 4) * cosf(a), X + c + (r + 4) * sinf(a), Y + c - (r + 4) * cosf(a), 2, 0xFFFFFF, 0.45f, false);
        }
        static const char *const NSEW[4] = {"N", "E", "S", "W"};
        for (int i = 0; i < 4; i++) {
            float a = i * 90 * (float)M_PI / 180;
            text(ly, NSEW[i], UI_W700, 16, i ? 0xFFFFFF : 0xFF9A8A, i ? 0.8f : 1, X + c + r * sinf(a), Y + c - r * cosf(a), LV_TEXT_ALIGN_CENTER);
        }
        /* arrow "M0 -9 L8 7 L0 3 L-8 7 Z" at the rim, pointing downwind */
        float fa = s->frac * (float)M_PI / 180, ax = X + c + r * sinf(fa), ay = Y + c - r * cosf(fa);
        float ra = (s->frac + 180) * (float)M_PI / 180, cs = cosf(ra), sn = sinf(ra);
        static const float P[4][2] = {{0, -9}, {8, 7}, {0, 3}, {-8, 7}};
        lv_point_precise_t q[4];
        for (int i = 0; i < 4; i++) {
            q[i].x = (int32_t)lroundf(ax + P[i][0] * cs - P[i][1] * sn);
            q[i].y = (int32_t)lroundf(ay + P[i][0] * sn + P[i][1] * cs);
        }
        lv_draw_triangle_dsc_t td;
        lv_draw_triangle_dsc_init(&td);
        td.color = col(0xFFFFFF);
        td.opa = opa_f(1);
        td.p[0] = q[0]; td.p[1] = q[1]; td.p[2] = q[2];
        lv_draw_triangle(ly, &td);
        td.p[0] = q[0]; td.p[1] = q[2]; td.p[2] = q[3];
        lv_draw_triangle(ly, &td);
        break;
    }
    case W_SUNARC: {
        const float x0 = 20, x1 = W - 20.0f, base = H - 8.0f, top = 14;
#define SP(t, px, py) do { float t_ = (t); px = X + x0 + (x1 - x0) * t_; py = Y + base - (base - top) * sinf((float)M_PI * t_); } while (0)
        seg(ly, X, Y + base, X + W, Y + base, 2, 0xFFFFFF, 0.35f, false);
        /* the day's path: one faint line */
        float px, py;
        {
            lv_point_precise_t path[41];
            for (int i = 0; i <= 40; i++) {
                SP(i / 40.0f, px, py);
                path[i].x = (int32_t)lroundf(px);
                path[i].y = (int32_t)lroundf(py);
            }
            lv_draw_line_dsc_t d;
            lv_draw_line_dsc_init(&d);
            d.color = col(0xFFFFFF);
            d.opa = opa_f(0.22f);
            d.width = 2;
            d.points = path;
            d.point_cnt = 41;
            lv_draw_line(ly, &d);
        }
        if (s->frac > 0) {
            lv_point_precise_t pts[41];
            for (int i = 0; i <= 40; i++) {
                SP(s->frac * i / 40, px, py);
                pts[i].x = (int32_t)lroundf(px);
                pts[i].y = (int32_t)lroundf(py);
            }
            lv_draw_line_dsc_t d;
            lv_draw_line_dsc_init(&d);
            d.color = col(UI_SUN);
            d.width = 3;
            d.round_start = d.round_end = 1;
            d.points = pts;
            d.point_cnt = 41;
            lv_draw_line(ly, &d);
        }
        if (s->frac >= 0) {                              /* < 0: another day, the path only */
            SP(clampf(s->frac, 0, 1), px, py);
            circle(ly, px, py, 15, UI_SUN, 0.3f, 0, 0);
            circle(ly, px, py, 9, 0xFFD45C, 1, 0, 0);
        }
#undef SP
        break;
    }
    case W_MOON: {
        if (!s->sprite) break;
        lv_draw_image_dsc_t d;
        lv_draw_image_dsc_init(&d);
        d.src = s->sprite;
        lv_draw_image(ly, &d, &co);
        break;
    }
    case W_SPARK: {
        if (s->n < 2) break;
        /* widen the given range to fit outliers */
        float mn = s->min, mx = s->max;
        for (int i = 0; i < s->n; i++)
            if (isfinite(s->v[i])) { mn = fminf(mn, s->v[i]); mx = fmaxf(mx, s->v[i]); }
#define SX(i) (X + (float)(i) / (s->n - 1) * W)
#define SY(v) (Y + H - 4 - ((v) - mn) / (mx - mn) * (H - 8))
        /* fill: white .35 → 0 over the full height */
        {
            lv_point_t fp[SPARK_MAX];
            for (int i = 0; i < s->n; i++) { fp[i].x = (int32_t)lroundf(SX(i)); fp[i].y = (int32_t)lroundf(SY(s->v[i])); }
            ui_ramp_fill(ly, fp, s->n, (int32_t)Y, co.y2 + 1, col(0xFFFFFF), opa_f(0.35f) / 255.0f);
        }
        if (s->th > 0) {
            float ty = SY(s->th);
            for (float x = 0; x < W; x += 10) seg(ly, X + x, ty, X + fminf(x + 5, W), ty, 2, 0xFFC145, 1, false);
            text(ly, s->text, UI_W600, 15, 0xFFC145, 1, X + 4, ty - 8 - 5, LV_TEXT_ALIGN_LEFT);
        }
        lv_point_precise_t pts[SPARK_MAX];
        int pk = 0;
        for (int i = 0; i < s->n; i++) {
            pts[i].x = (int32_t)lroundf(SX(i));
            pts[i].y = (int32_t)lroundf(SY(s->v[i]));
            if (s->v[i] > s->v[pk]) pk = i;
        }
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = col(0xFFFFFF);
        d.width = 3;
        d.round_start = d.round_end = 1;
        d.points = pts;
        d.point_cnt = s->n;
        lv_draw_line(ly, &d);
        circle(ly, SX(pk), SY(s->v[pk]), 7, 0xFF8A4C, 1, 2, 0xFFFFFF);
#undef SX
#undef SY
        break;
    }
    case W_LEVEL:
        rect(ly, co.x1, co.y1, co.x2, co.y2, H / 2, 0xFFFFFF, 0.22f);
        if (s->frac > 0) rect(ly, co.x1, co.y1, co.x1 + (int32_t)lroundf(clampf(s->frac, 0, 1) * W) - 1, co.y2, H / 2, s->rgb, 1);
        break;
    }
    g_mute = false;
}

/* ================================================================ constructors / setters */
static bool is_widget(lv_obj_t *o)
{
    uint32_t n = lv_obj_get_event_count(o);
    for (uint32_t i = 0; i < n; i++)
        if (lv_event_dsc_get_cb(lv_obj_get_event_dsc(o, i)) == w_draw) return true;
    return false;
}

/* Offline look per object (no container opacity, which renders through a layer): custom widgets
 * draw grey; labels, images and filled boxes get UI_OPA_OFF of their opacity as UI_STATE_OFF styles. */
#define UI_STATE_OFF LV_STATE_USER_1
static lv_opa_t off_opa(lv_opa_t v) { return (lv_opa_t)((v * UI_OPA_OFF + 127) / 255); }

static void mute_tree(lv_obj_t *o, bool off)
{
    if (is_widget(o)) {
        if (st(o)->muted != off) {
            st(o)->muted = off;
            lv_obj_invalidate(o);
        }
    } else if (off != lv_obj_has_state(o, UI_STATE_OFF)) {
        if (off) {
            if (lv_obj_check_type(o, &lv_label_class))
                lv_obj_set_style_text_opa(o, off_opa(lv_obj_get_style_text_opa(o, LV_PART_MAIN)), UI_STATE_OFF);
            else if (lv_obj_check_type(o, &lv_image_class))
                lv_obj_set_style_image_opa(o, off_opa(lv_obj_get_style_image_opa(o, LV_PART_MAIN)), UI_STATE_OFF);
            const lv_opa_t bg = lv_obj_get_style_bg_opa(o, LV_PART_MAIN);
            if (bg > LV_OPA_MIN) lv_obj_set_style_bg_opa(o, off_opa(bg), UI_STATE_OFF);
            lv_obj_add_state(o, UI_STATE_OFF);
        } else
            lv_obj_remove_state(o, UI_STATE_OFF);
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) mute_tree(lv_obj_get_child(o, (int32_t)i), off);
}

void ui_dim(lv_obj_t *obj, bool off) { mute_tree(obj, off); }

void ui_tile_offline(lv_obj_t *tile, bool off)
{
    uint32_t n = lv_obj_get_child_count(tile);
    for (uint32_t i = 2; i < n; i++) ui_dim(lv_obj_get_child(tile, (int32_t)i), off);   /* 0 title, 1 verdict */
    lv_obj_t *v = lv_obj_get_child(tile, 1);
    if (v) lv_obj_set_style_text_color(v, lv_color_hex(off ? UI_WARN : UI_WHITE), 0);
}

void ui_tile_nodata(lv_obj_t *tile, bool none)
{
    lv_obj_t *q = NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(tile) && !q; i++) {
        lv_obj_t *c = lv_obj_get_child(tile, (int32_t)i);
        if (lv_obj_check_type(c, &lv_image_class) && lv_image_get_src(c) == &img_li_help_24) q = c;
    }
    if (!q) {
        if (!none) return;
        q = ui_icon(tile, &img_li_help_24, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_style_image_opa(q, UI_OPA_T2, 0);
        lv_obj_align(q, LV_ALIGN_TOP_RIGHT, -22, 20);
    }
    lv_obj_set_hidden(q, !none);
}

lv_obj_t *ui_softbar(lv_obj_t *p, int32_t x, int32_t y, int32_t w) { return widget(p, W_SOFT, x, y - 5, w, 22); }
void ui_softbar_set(lv_obj_t *o, float frac, bool dot, float b0, float b1)
{
    wstate_t *s = st(o);
    s->frac = clampf(frac, 0, 1); s->dot = dot; s->band0 = b0; s->band1 = b1;
    lv_obj_invalidate(o);
}

lv_obj_t *ui_scalebar(lv_obj_t *p, int32_t x, int32_t y, int32_t w, const uint32_t *ramp, int n)
{
    lv_obj_t *o = widget(p, W_SCALE, x, y, w, 26);
    st(o)->ramp = ramp;
    st(o)->nramp = n;
    return o;
}
void ui_scalebar_set(lv_obj_t *o, float frac, uint32_t fill, const char *t)
{
    wstate_t *s = st(o);
    s->frac = clampf(frac, 0, 1); s->rgb = fill;
    snprintf(s->text, sizeof(s->text), "%s", t ? t : "");
    lv_obj_invalidate(o);
}

lv_obj_t *ui_gauge(lv_obj_t *p, int32_t x, int32_t y, int32_t size, int32_t sw, bool ticks, bool knob)
{
    lv_obj_t *o = widget(p, W_GAUGE, x, y, size, size);
    st(o)->sw = sw; st(o)->ticks = ticks; st(o)->knob = knob;
    return o;
}
void ui_gauge_set(lv_obj_t *o, float frac, uint32_t rgb) { st(o)->frac = frac; st(o)->rgb = rgb; lv_obj_invalidate(o); }

lv_obj_t *ui_compass(lv_obj_t *p, int32_t x, int32_t y, int32_t size) { return widget(p, W_COMPASS, x, y, size, size); }
void ui_compass_set(lv_obj_t *o, float deg) { st(o)->frac = deg; lv_obj_invalidate(o); }
const uint32_t UI_WIND_BAND_RGB[4] = {0x2C6E72, 0x3FA597, 0x74DCC5, 0xCFFBEE};

void ui_compass_set_rose(lv_obj_t *o, const float *band16x4)
{
    wstate_t *s = st(o);
    if (!band16x4) { s->n = 0; lv_obj_invalidate(o); return; }
    if (!s->v) s->v = lv_malloc(sizeof(float) * 64);
    memcpy(s->v, band16x4, sizeof(float) * 64);
    s->n = 16;
    lv_obj_invalidate(o);
}

lv_obj_t *ui_sunarc(lv_obj_t *p, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *o = widget(p, W_SUNARC, x, y, w, h);
    ui_overflow(o, 16);       /* the sun's glow reaches past the box */
    return o;
}
void ui_sunarc_set(lv_obj_t *o, float frac) { st(o)->frac = frac < 0 ? -1 : clampf(frac, 0, 1); lv_obj_invalidate(o); }

lv_obj_t *ui_moon(lv_obj_t *p, int32_t x, int32_t y, int32_t size) { return widget(p, W_MOON, x, y, size, size); }
void ui_moon_set(lv_obj_t *o, float illum, bool waning)
{
    wstate_t *s = st(o);
    if (s->sprite && fabsf(s->frac - illum) < 0.5f && s->waning == waning) return;
    s->frac = illum; s->waning = waning;
    moon_sprite(s, lv_obj_get_width(o));
    lv_obj_invalidate(o);
}

lv_obj_t *ui_spark(lv_obj_t *p, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *o = widget(p, W_SPARK, x, y, w, h);
    ui_overflow(o, 10);
    return o;
}
void ui_spark_set(lv_obj_t *o, const float *v, int n, float min, float max, float th, const char *th_label)
{
    wstate_t *s = st(o);
    if (n > SPARK_MAX) n = SPARK_MAX;
    if (n < 0) n = 0;
    if (s->v && n == s->n && min == s->min && max == s->max && th == s->th &&
        strcmp(s->text, th_label ? th_label : "") == 0 && memcmp(s->v, v, sizeof(float) * n) == 0)
        return;                                  /* same night: no redraw */
    lv_free(s->v);
    s->v = lv_malloc(sizeof(float) * (n > 0 ? n : 1));
    memcpy(s->v, v, sizeof(float) * n);
    s->n = n; s->min = min; s->max = max; s->th = th;
    snprintf(s->text, sizeof(s->text), "%s", th_label ? th_label : "");
    lv_obj_invalidate(o);
}

lv_obj_t *ui_levelbar(lv_obj_t *p, int32_t w, int32_t h) { return widget(p, W_LEVEL, 0, 0, w, h); }
void ui_levelbar_set(lv_obj_t *o, float frac, uint32_t rgb) { st(o)->frac = frac; st(o)->rgb = rgb; lv_obj_invalidate(o); }

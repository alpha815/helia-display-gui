/*
 * ui_chart24.c  -  24-hour forecast chart
 */
#include "ui_chart24.h"
#include "ui_theme.h"
#include "ui_comp.h"
#include "assets/ui_assets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SEG_SAMPLES 16
#define MAX_PTS ((CHART24_MAX - 1) * SEG_SAMPLES + 1)

/* Home strip and Forecast page */
const chart24_style_t CHART24_HOME = {
    .top = 34, .bottom_gap = 50, .line_w = 3, .dot_r = 4, .fill_opa = 0.55f, .val_px = 20, .val_dy = 14,
    .pop_px = 14, .pop_dy = 20, .time_px = 16, .time_dy = 8, .bar_w = 28, .bar_r = 5, .bar_k = 0.6f, .bar_opa = 153,
};
const chart24_style_t CHART24_FORECAST = {
    .top = 104, .bottom_gap = 56, .line_w = 4, .dot_r = 5, .fill_opa = 0.5f, .val_px = 24, .val_dy = 16,
    .pop_px = 15, .pop_dy = 22, .time_px = 17, .time_dy = 6, .bar_w = 40, .bar_r = 8, .bar_k = 1.2f, .bar_opa = 140,
    .col_lines = true, .icon_px = 52,
};

typedef struct {
    chart24_slot_t s[CHART24_MAX];
    int n;
    const chart24_style_t *st;
    lv_obj_t *empty;                    /* "? No forecast yet" while there are no slots */
} chart_t;

static void bezier(float t, const float *p0, const float *c1, const float *c2, const float *p1, float *out)
{
    float u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    out[0] = a * p0[0] + b * c1[0] + c * c2[0] + d * p1[0];
    out[1] = a * p0[1] + b * c1[1] + c * c2[1] + d * p1[1];
}

/* top-left y of a text whose baseline is at `baseline` (SVG text y) */
static int32_t text_top(const lv_font_t *f, int32_t baseline) { return baseline - (lv_font_get_line_height(f) - f->base_line); }

static void draw_text(lv_layer_t *layer, const char *txt, const lv_font_t *f, lv_color_t c, lv_opa_t opa, int32_t cx, int32_t baseline)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = txt;
    d.font = f;
    d.color = c;
    d.opa = opa;
    d.align = LV_TEXT_ALIGN_CENTER;
    d.text_local = 1;
    int32_t top = text_top(f, baseline);
    lv_area_t a = {cx - 60, top, cx + 60, top + lv_font_get_line_height(f)};
    lv_draw_label(layer, &d, &a);
}

/* wind direction marker: white disc with a navy arrow pointing where the wind blows to */
#define DIR_R 12
static void draw_dir(lv_layer_t *layer, int32_t cx, int32_t cy, int deg_from)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = lv_color_white();
    d.width = DIR_R;
    d.radius = DIR_R;
    d.start_angle = 0;
    d.end_angle = 360;
    d.center.x = cx; d.center.y = cy;
    lv_draw_arc(layer, &d);

    /* "M0 -8 L6 6 L0 3 L-6 6 Z" rotated to deg_from + 180 */
    float a = (deg_from + 180) * 3.14159265f / 180, cs = cosf(a), sn = sinf(a);
    static const float P[4][2] = {{0, -8}, {6, 6}, {0, 2.5f}, {-6, 6}};
    lv_point_precise_t q[4];
    for (int i = 0; i < 4; i++) {
        q[i].x = (lv_value_precise_t)lroundf(cx + P[i][0] * cs - P[i][1] * sn);
        q[i].y = (lv_value_precise_t)lroundf(cy + P[i][0] * sn + P[i][1] * cs);
    }
    lv_draw_triangle_dsc_t td;
    lv_draw_triangle_dsc_init(&td);
    td.color = lv_color_hex(UI_PILL_TEXT);
    td.opa = LV_OPA_COVER;
    td.p[0] = q[0]; td.p[1] = q[1]; td.p[2] = q[2];
    lv_draw_triangle(layer, &td);
    td.p[0] = q[0]; td.p[1] = q[2]; td.p[2] = q[3];
    lv_draw_triangle(layer, &td);
}

static void on_draw(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const chart_t *ch = lv_obj_get_user_data(obj);
    if (!ch || ch->n < 2) return;
    const chart24_style_t *S = ch->st;

    lv_area_t co;
    lv_obj_get_coords(obj, &co);
    const int32_t W = lv_area_get_width(&co), H = lv_area_get_height(&co);
    const int n = ch->n;
    int cols = 0;
    bool minors = false;
    for (int i = 0; i < n; i++) { if (ch->s[i].major) cols++; else minors = true; }
    if (cols < 1) return;
    const float colW = (float)W / cols, top = (float)S->top, bot = (float)(H - S->bottom_gap);
    float mn = INFINITY, mx = -INFINITY;
    for (int i = 0; i < n; i++) { mn = fminf(mn, ch->s[i].v); mx = fmaxf(mx, ch->s[i].v); }
    float pad = fmaxf(1, (mx - mn) / 12);          /* headroom: 2 pads below, 1 above */
    mn -= 2 * pad; mx += pad;

    float p[CHART24_MAX][2];
    for (int i = 0; i < n; i++) {
        p[i][0] = colW * ch->s[i].x + colW / 2;
        p[i][1] = top + (1 - (ch->s[i].v - mn) / (mx - mn)) * (bot - top);
    }

    /* sample the curve (local coords): Catmull-Rom as cubic Bézier */
    static float cv[MAX_PTS][2];
    int m = 0;
    cv[m][0] = p[0][0]; cv[m][1] = p[0][1]; m++;
    float ytop = p[0][1];
    for (int i = 1; i < n; i++) {
        const float *p0 = p[i > 1 ? i - 2 : 0], *p1 = p[i - 1], *p2 = p[i], *p3 = p[i + 1 < n ? i + 1 : n - 1];
        float c1[2] = {p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6};
        float c2[2] = {p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6};
        for (int k = 1; k <= SEG_SAMPLES; k++, m++) {
            bezier((float)k / SEG_SAMPLES, p1, c1, c2, p2, cv[m]);
            ytop = fminf(ytop, cv[m][1]);
        }
    }

    const lv_color_t sun = lv_color_hex(UI_SUN);

    /* column separators (forecast) */
    if (S->col_lines) {
        lv_draw_line_dsc_t sl;
        lv_draw_line_dsc_init(&sl);
        sl.color = lv_color_white();
        sl.opa = 20;
        sl.width = 1;
        for (int i = 1; i < cols; i++) {
            sl.p1.x = sl.p2.x = co.x1 + (int32_t)lroundf(colW * i);
            sl.p1.y = co.y1 + 70;
            sl.p2.y = co.y1 + (int32_t)bot;
            lv_draw_line(layer, &sl);
        }
    }
    /* fill: one ramp from the curve's top to the baseline, two draw tasks per segment */
    {
        lv_point_t fp[CHART24_MAX];
        for (int i = 0; i < n; i++) { fp[i].x = co.x1 + (int32_t)lroundf(p[i][0]); fp[i].y = co.y1 + (int32_t)lroundf(p[i][1]); }
        ui_ramp_fill(layer, fp, n, co.y1 + (int32_t)lroundf(ytop), co.y1 + (int32_t)bot, sun, S->fill_opa);
    }

    /* rain-chance bars */
    lv_draw_rect_dsc_t rd;
    lv_draw_rect_dsc_init(&rd);
    rd.bg_color = lv_color_hex(0x9ED2FF);
    rd.bg_opa = S->bar_opa;
    /* hourly: a bar per hour, slimmer than a column's (3 to a column, a gap between) */
    const int32_t bw = minors ? LV_MIN(S->bar_w, (int32_t)(colW / 3 * 0.7f)) : S->bar_w;
    rd.radius = LV_MIN(S->bar_r, bw / 2);
    for (int i = 0; i < n; i++) {
        if (ch->s[i].pop < 10) continue;
        float hh = ch->s[i].pop * S->bar_k;
        int32_t bx = co.x1 + (int32_t)lroundf(p[i][0] - bw / 2.0f);
        lv_area_t a = {bx, co.y1 + (int32_t)(bot - hh), bx + bw - 1, co.y1 + (int32_t)bot - 1};
        lv_draw_rect(layer, &rd, &a);
    }

    /* curve */
    static lv_point_precise_t lp[MAX_PTS];
    for (int i = 0; i < m; i++) { lp[i].x = co.x1 + (int32_t)lroundf(cv[i][0]); lp[i].y = co.y1 + (int32_t)lroundf(cv[i][1]); }
    lv_draw_line_dsc_t ld;
    lv_draw_line_dsc_init(&ld);
    ld.color = sun;
    ld.width = S->line_w;
    ld.round_start = ld.round_end = 1;
    ld.points = lp;
    ld.point_cnt = m;
    lv_draw_line(layer, &ld);

    /* baseline */
    lv_draw_line_dsc_t bl;
    lv_draw_line_dsc_init(&bl);
    bl.color = lv_color_white();
    bl.opa = UI_OPA_LINE;
    bl.width = 1;
    bl.p1.x = co.x1; bl.p1.y = co.y1 + (int32_t)bot;
    bl.p2.x = co.x2; bl.p2.y = co.y1 + (int32_t)bot;
    lv_draw_line(layer, &bl);

    /* dots + labels */
    lv_draw_arc_dsc_t dot;
    lv_draw_arc_dsc_init(&dot);
    dot.color = lv_color_white();
    dot.width = S->dot_r;
    dot.radius = (uint16_t)S->dot_r;
    dot.start_angle = 0;
    dot.end_angle = 360;
    const lv_font_t *ft = ui_font(UI_W600, S->val_px), *fp = ui_font(UI_W700, S->pop_px);
    const lv_font_t *fn = ui_font(UI_W500, S->time_px), *fn0 = ui_font(UI_W700, S->time_px);
    static const lv_image_dsc_t *const WXI[UI_WX_COUNT] = UI_WX_TABLE_52;
    char buf[16];
    for (int i = 0; i < n; i++) {
        if (!ch->s[i].major) continue;
        int32_t cx = co.x1 + (int32_t)lroundf(p[i][0]), cy = co.y1 + (int32_t)lroundf(p[i][1]);
        int32_t lift = 0;
        if (ch->s[i].dir >= 0) {
            draw_dir(layer, cx, cy, ch->s[i].dir);
            lift = DIR_R - S->dot_r;
        } else {
            dot.center.x = cx; dot.center.y = cy;
            lv_draw_arc(layer, &dot);
        }
        draw_text(layer, ch->s[i].label, ft, lv_color_white(), LV_OPA_COVER, cx, cy - S->val_dy - lift);
        snprintf(buf, sizeof(buf), "%u%%", ch->s[i].pop);
        bool wet = ch->s[i].pop >= 30;
        draw_text(layer, buf, fp, lv_color_hex(wet ? 0xDDF0FF : 0xFFFFFF), wet ? LV_OPA_COVER : 140, cx, co.y1 + (int32_t)bot + S->pop_dy);
        bool now = strcmp(ch->s[i].t, "Now") == 0;
        draw_text(layer, ch->s[i].t, now ? fn0 : fn, lv_color_white(), now ? LV_OPA_COVER : UI_OPA_T2, cx, co.y1 + H - S->time_dy);
        if (S->icon_px && ch->s[i].icon >= 0 && ch->s[i].icon < UI_WX_COUNT) {
            lv_draw_image_dsc_t id;
            lv_draw_image_dsc_init(&id);
            id.src = WXI[ch->s[i].icon];
            lv_area_t ia = {cx - S->icon_px / 2, co.y1, cx - S->icon_px / 2 + S->icon_px - 1, co.y1 + S->icon_px - 1};
            lv_draw_image(layer, &id, &ia);
        }
    }
}

static void on_delete(lv_event_t *e)
{
    chart_t *ch = lv_obj_get_user_data(lv_event_get_target_obj(e));
    if (!ch) return;
    lv_free(ch);
}

lv_obj_t *ui_chart24_create(lv_obj_t *parent, int32_t w, int32_t h, const chart24_style_t *style)
{
    lv_obj_t *o = ui_box(parent, 0, 0, w, h);
    lv_obj_set_overflow_visible(o, true);
    chart_t *ch = lv_malloc_zeroed(sizeof(chart_t));
    ch->st = style;
    lv_obj_set_user_data(o, ch);
    lv_obj_add_event_cb(o, on_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, on_delete, LV_EVENT_DELETE, NULL);
    ch->empty = ui_row(o, 10, LV_FLEX_ALIGN_CENTER);
    ui_icon(ch->empty, &img_li_help_24, UI_WHITE, LV_OPA_COVER);
    ui_label(ch->empty, "No forecast yet", UI_W500, 19, UI_WHITE, UI_OPA_T2);
    lv_obj_center(ch->empty);
    return o;
}

void ui_chart24_set(lv_obj_t *o, const chart24_slot_t *slots, int n)
{
    chart_t *ch = lv_obj_get_user_data(o);
    if (n > CHART24_MAX) n = CHART24_MAX;
    if (n < 0) n = 0;
    if (n == ch->n && memcmp(ch->s, slots, sizeof(*slots) * n) == 0) return;   /* unchanged: no redraw */
    memcpy(ch->s, slots, sizeof(*slots) * n);
    ch->n = n;
    lv_obj_set_hidden(ch->empty, n > 0);
    lv_obj_invalidate(o);
}

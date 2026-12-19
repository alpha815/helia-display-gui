/*
 * ui_life.c  -  Weather buddy and card animation
 */
#include "ui_env.h"
#include "ui_life.h"
#include "ui_theme.h"
#include "ui_sky.h"
#include "assets/buddy_parts.h"
#include "platform_hooks.h"   /* display_cfg_load: the screen-off timeout */
#include "lvgl_private.h"   /* lv_hit_test_info_t */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FPS        20
#define CARD_W     816
#define CARD_H     300
#define STAGE_X    456           /* stage rect in the card */
#define STAGE_W    360
#define STAGE_H    300
#define BUDDY_X    112           /* buddy box in the stage (card x 568, y 26) */
#define BUDDY_Y    26
#define K          ((float)BUDDY_PX / 240.0f)   /* px per buddy unit */

/* ================================================================ affine 2D
 * x' = a x + c y + e,  y' = b x + d y + f.  mul(m, n) applies n first. */
typedef struct { float a, b, c, d, e, f; } aff_t;

static aff_t A(void) { return (aff_t){1, 0, 0, 1, 0, 0}; }
static aff_t mul(aff_t m, aff_t n)
{
    return (aff_t){m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b, m.a * n.c + m.c * n.d, m.b * n.c + m.d * n.d,
                   m.a * n.e + m.c * n.f + m.e, m.b * n.e + m.d * n.f + m.f};
}
static aff_t tr(float x, float y) { return (aff_t){1, 0, 0, 1, x, y}; }
static aff_t rot(float deg, float cx, float cy)
{
    float r = deg * (float)M_PI / 180, c = cosf(r), s = sinf(r);
    return mul(tr(cx, cy), mul((aff_t){c, s, -s, c, 0, 0}, tr(-cx, -cy)));
}
static aff_t scl(float sx, float sy, float cx, float cy) { return mul(tr(cx, cy), mul((aff_t){sx, 0, 0, sy, 0, 0}, tr(-cx, -cy))); }

/* ================================================================ moods */
typedef enum { AN_SWAY, AN_BOUNCE, AN_TREMBLE, AN_SHIVER, AN_PEER, AN_DROOP, AN_LEAN, AN_SLEEP, AN_STRETCH } anim_t;
typedef enum { FX_NONE, FX_RAIN, FX_STORM, FX_FOG, FX_DUST, FX_SNOW, FX_STARS, FX_LEAVES } fx_t;

typedef struct {
    const ui_part_t *face;
    bool open_eyes;              /* shared blinking eyes part */
    const ui_part_t *acc;        /* head accessory */
    bool umbrella;
    anim_t anim;
    fx_t fx;
    bool birds, look_up, sweat, breath, zzz, shooting;
} mood_t;

static const mood_t MOODS[MOOD_COUNT] = {
    [MOOD_SUNNY]   = {&bp_face_happy, true, NULL, false, AN_SWAY, FX_NONE, .birds = true},
    [MOOD_CONTENT] = {&bp_face_smile, true, NULL, false, AN_SWAY, FX_NONE, .look_up = true},
    [MOOD_RAIN]    = {&bp_face_smile, true, NULL, true, AN_BOUNCE, FX_RAIN},
    [MOOD_STORM]   = {&bp_face_scared, false, NULL, false, AN_TREMBLE, FX_STORM},
    [MOOD_FOG]     = {&bp_face_squint, false, NULL, false, AN_PEER, FX_FOG},
    [MOOD_HAZE]    = {&bp_face_worried, true, &bp_acc_mask, false, AN_SWAY, FX_DUST},
    [MOOD_SNOW]    = {&bp_face_joy, false, &bp_acc_beanie, false, AN_BOUNCE, FX_SNOW},
    [MOOD_COLD]    = {&bp_face_cold, false, &bp_acc_beanie, false, AN_SHIVER, FX_NONE, .breath = true},
    [MOOD_HOT]     = {&bp_face_hot, false, &bp_acc_shades, false, AN_DROOP, FX_NONE, .sweat = true},
    [MOOD_WINDY]   = {&bp_face_brave, true, NULL, false, AN_LEAN, FX_LEAVES},
    [MOOD_SLEEP]   = {&bp_face_sleep, false, &bp_acc_nightcap, false, AN_SLEEP, FX_STARS, .zzz = true, .shooting = true},
    [MOOD_YAWN]    = {&bp_face_yawn, false, NULL, false, AN_STRETCH, FX_NONE},
};

/* ================================================================ card sky (cloud deck per theme) */
typedef enum { PAL_LIGHT, PAL_RAIN, PAL_STORM, PAL_NIGHT, PAL_SNOW, PAL_FLASH } pal_t;
typedef enum { PR_NONE, PR_RAIN, PR_STORM, PR_RAIN_DIM, PR_SNOW } precip_t;
static const uint32_t PAL[][2] = {
    [PAL_LIGHT] = {0xFFFFFF, 0xD3DCE8}, [PAL_RAIN] = {0xC3CDDD, 0x7E8DA7}, [PAL_STORM] = {0x807CA6, 0x44426A},
    [PAL_NIGHT] = {0x58637F, 0x323B54}, [PAL_SNOW] = {0xF6F8FC, 0xC6D1DF}, [PAL_FLASH] = {0xFFFFFF, 0xC9C2F0},
};

static bool card_sky(sky_theme_t th, ui_mood_t mood, pal_t *deck, precip_t *pr)
{
    switch (th) {
    case SKY_CLOUDY_DAY:   *deck = PAL_LIGHT; *pr = PR_NONE; return true;
    case SKY_RAIN_DAY:     *deck = PAL_RAIN;  *pr = PR_RAIN; return true;
    case SKY_STORM_DAY:    *deck = PAL_STORM; *pr = PR_STORM; return true;
    case SKY_SNOW_DAY:     *deck = PAL_SNOW;  *pr = PR_SNOW; return true;
    case SKY_CLOUDY_NIGHT: *deck = PAL_NIGHT; *pr = PR_NONE; return true;
    case SKY_RAIN_NIGHT:   *deck = PAL_NIGHT; *pr = PR_RAIN_DIM; return true;
    default: break;
    }
    /* a precipitation mood under another theme (e.g. our gauge says rain) */
    if (mood == MOOD_RAIN)  { *deck = PAL_RAIN;  *pr = PR_RAIN;  return true; }
    if (mood == MOOD_STORM) { *deck = PAL_STORM; *pr = PR_STORM; return true; }
    if (mood == MOOD_SNOW)  { *deck = PAL_SNOW;  *pr = PR_SNOW;  return true; }
    return false;
}

/* ================================================================ touch: types */
typedef enum { RX_NONE, RX_GIGGLE, RX_TICKLE, RX_PET, RX_WAKE, RX_BRAVE, RX_BOING, RX_WAVE, RX_TIRED, RX_HUFF } rx_t;
typedef enum { G_IDLE, G_PRESS, G_DRAG, G_PET } gesture_t;

/* ================================================================ state */
#define MAX_CLOUDS 5
#define MAX_PART   64

typedef struct { float cw, base, sf, op, ph; lv_draw_buf_t *img, *flash; float x, a; } cloud_t;
typedef struct { int cloud; bool snow; float off, y0, ph, v, l, s, k, r; } precip_part_t;
typedef struct { float x, y, y0, v, l, s, a, f, r, ph, x0; int kind; } fx_part_t;

static struct {
    lv_obj_t *card, *icon, *sky, *stage;
    lv_timer_t *timer;
    bool paused, fixed_t;
    float t, t_fixed;
    uint32_t t0;

    ui_mood_t mood;
    sky_theme_t theme;
    float wind, wdir, sun;
    bool has_deck;
    pal_t deck;
    precip_t precip;
    float dir, v;

    cloud_t cl[MAX_CLOUDS];
    int ncl;
    precip_part_t pp[MAX_PART];
    int npp;
    fx_t fx;
    fx_part_t fp[MAX_PART];
    int nfp;

    lv_draw_buf_t *bolt, *fog, *leaf[2];
    bool flash_on;
    float sky_t_prev;            /* the time the sky layer's birds / star were last drawn at */
    bool sky_drawn;

    /* touch (see "touch reactions" below) */
    lv_obj_t *hit;
    rx_t rx;                     /* the reaction playing */
    uint32_t rx_t0, rx_end;      /* ticks; rx_end 0 = until the finger lifts (pet) */
    float rx_side;               /* -1 / +1: which side the finger is on */
    gesture_t g;
    lv_point_t p0;
    uint32_t g_t0, tap_t[3];     /* press start; the last three taps */
    float bend, bend_v, drag_dx; /* drag: degrees, deg/s, finger offset px */

    /* memory (see "mood memory" below) */
    float play;                  /* how much it has been played with lately; decays */
    uint32_t mem_t;              /* last decay */
    uint32_t huff_until, fond_since, fond_until;
    uint32_t idle_prev, greet_ms;/* display inactivity seen at the last frame; greeting threshold */

    /* indoor air (see "indoor air" below) */
    int air_tier, air_shown;     /* confirmed tier now; the tier drawn (kept while fading out) */
    uint32_t air_rgb;            /* the AQI level colour */
    float air_k;                 /* 0..1, eases in / out */

    /* a visit (see ui_life_visit): the stage and its touch target are lent to another screen */
    bool visit, home_paused;
    struct { ui_mood_t mood; sky_theme_t theme; float wind, wdir, sun; int air; uint32_t air_rgb; bool set, mask, shades; } home;

    bool wear_mask, wear_shades; /* ui_life_set_wear */

    /* rate (see "rest and gestures") */
    bool dirty;                  /* the look changed: one redraw even at rest */
    bool was_active, blink_drawn;
    uint32_t tick, cfg_t, off_ms;
    bool gest;                   /* a gesture plays (set by frame() for the drawing) */
    int gest_kind;
    float gest_g;                /* its phase 0..1 */

    /* the composed head (see "the composed head") */
    struct head_s *head[3];
    uint32_t head_clock;
    lv_obj_t *head_cv;               /* hidden canvas the heads are composed on: made once, never during a draw */
    lv_draw_buf_t *head_park;        /* 1x1: the canvas points here between composes, never at a freed head */
} L;

static uint32_t s_seed = 12345;
static float rnd(void) { s_seed = (uint32_t)(((uint64_t)s_seed * 16807u) % 2147483647u); return (float)s_seed / 2147483647.0f; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float fade(float x) { return clampf(x / 70, 0, 1); }       /* particles fade toward the text column */
static bool storm_flash(float t) { float c = fmodf(t, 5.5f); return (c > 1.0f && c < 1.12f) || (c > 1.24f && c < 1.36f); }

/* ================================================================ sprites (generated) */
static lv_draw_buf_t *sprite_new(int w, int h)
{
    lv_draw_buf_t *b = lv_draw_buf_create((uint32_t)w, (uint32_t)h, LV_COLOR_FORMAT_ARGB8888, 0);
    if (b) lv_draw_buf_clear(b, NULL);
    return b;
}
static inline void px_set(lv_draw_buf_t *b, int x, int y, uint32_t rgb, float a)
{
    uint8_t *p = b->data + (size_t)y * b->header.stride + (size_t)x * 4;
    p[0] = rgb & 0xFF; p[1] = (rgb >> 8) & 0xFF; p[2] = (rgb >> 16) & 0xFF;
    p[3] = (uint8_t)clampf(a * 255 + 0.5f, 0, 255);
}
static uint32_t lerp_rgb(uint32_t c0, uint32_t c1, float f)
{
    int r = (int)(((c0 >> 16) & 0xFF) + (((int)((c1 >> 16) & 0xFF) - (int)((c0 >> 16) & 0xFF)) * f));
    int g = (int)(((c0 >> 8) & 0xFF) + (((int)((c1 >> 8) & 0xFF) - (int)((c0 >> 8) & 0xFF)) * f));
    int b = (int)((c0 & 0xFF) + (((int)(c1 & 0xFF) - (int)(c0 & 0xFF)) * f));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* unit cloud of width cw px (sky_cloud); CLOUD_PAD_B rows below keep the underside soft */
#define CLOUD_PAD_B 3
static lv_draw_buf_t *cloud_sprite(float cw, pal_t p, int variant)
{
    int w = (int)ceilf(cw) + 2, h = (int)ceilf(0.54f * cw) + 2 + CLOUD_PAD_B;
    lv_draw_buf_t *b = sprite_new(w, h);
    if (!b) return NULL;
    float s = cw / 100, base = (float)(h - 1 - CLOUD_PAD_B);
    for (int y = 0; y < h; y++) {
        float v = (y + 0.5f - base) / s;
        for (int x = 0; x < w; x++) {
            float shade;
            float cov = sky_cloud(variant, (x + 0.5f - 1) / s, v, s, &shade);
            if (cov > 0) px_set(b, x, y, lerp_rgb(PAL[p][0], PAL[p][1], shade), cov);
        }
    }
    return b;
}

static bool in_poly(const float (*p)[2], int n, float x, float y)
{
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0]) in = !in;
    return in;
}

/* bolt path, 4×4 supersampled, origin (104, 0) */
static lv_draw_buf_t *bolt_sprite(void)
{
    static const float P[][2] = {{128, 0}, {114, 44}, {124, 45}, {106, 96}, {138, 36}, {127, 35}, {140, 0}};
    lv_draw_buf_t *b = sprite_new(38, 98);
    if (!b) return NULL;
    for (int y = 0; y < 98; y++)
        for (int x = 0; x < 38; x++) {
            int n = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) n += in_poly(P, 7, 104 + x + (sx + 0.5f) / 4, y + (sy + 0.5f) / 4);
            if (n) px_set(b, x, y, 0xFFE27A, n / 16.0f);
        }
    return b;
}

/* fog band: ellipse rx 130 ry 24, radial #F4F7FA .8 → 0 */
static lv_draw_buf_t *fog_sprite(void)
{
    lv_draw_buf_t *b = sprite_new(260, 48);
    if (!b) return NULL;
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 260; x++) {
            float dx = (x + 0.5f - 130) / 130, dy = (y + 0.5f - 24) / 24, r = sqrtf(dx * dx + dy * dy);
            if (r < 1) px_set(b, x, y, 0xF4F7FA, 0.8f * (1 - r));
        }
    return b;
}

/* leaf: "M0 0 Q6 -6 12 0 Q6 6 0 0" (a lens 12×6) */
static lv_draw_buf_t *leaf_sprite(uint32_t rgb)
{
    lv_draw_buf_t *b = sprite_new(14, 8);
    if (!b) return NULL;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 14; x++) {
            int n = 0;
            for (int s = 0; s < 16; s++) {
                float u = x - 1 + ((s & 3) + 0.5f) / 4, v = y - 4 + ((s >> 2) + 0.5f) / 4;
                float half = u >= 0 && u <= 12 ? 3 * (1 - powf((u - 6) / 6, 2)) : -1;   /* quadratic lens */
                n += fabsf(v) <= half;
            }
            if (n) px_set(b, x, y, rgb, n / 16.0f);
        }
    return b;
}

/* ================================================================ drawing helpers */
static void draw_disc(lv_layer_t *ly, float x, float y, float r, uint32_t rgb, float opa)
{
    if (opa <= 0.01f || r <= 0) return;
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = lv_color_hex(rgb);
    d.opa = (lv_opa_t)clampf(opa * 255, 0, 255);
    d.center.x = (int32_t)lroundf(x);
    d.center.y = (int32_t)lroundf(y);
    d.radius = (uint16_t)fmaxf(1, lroundf(r));
    d.width = d.radius;
    d.start_angle = 0;
    d.end_angle = 360;
    lv_draw_arc(ly, &d);
}

static void draw_seg(lv_layer_t *ly, float x1, float y1, float x2, float y2, float w, uint32_t rgb, float opa)
{
    if (opa <= 0.01f) return;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(rgb);
    d.opa = (lv_opa_t)clampf(opa * 255, 0, 255);
    d.width = (int32_t)lroundf(w);
    d.round_start = d.round_end = 1;
    d.p1.x = (int32_t)lroundf(x1); d.p1.y = (int32_t)lroundf(y1);
    d.p2.x = (int32_t)lroundf(x2); d.p2.y = (int32_t)lroundf(y2);
    lv_draw_line(ly, &d);
}

static void draw_sprite(lv_layer_t *ly, const void *src, int w, int h, float x, float y, float opa, float rot_deg)
{
    if (!src || opa <= 0.01f) return;
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = src;
    d.opa = (lv_opa_t)clampf(opa * 255, 0, 255);
    if (rot_deg != 0) {
        d.rotation = (int32_t)lroundf(rot_deg * 10);
        d.pivot.x = w / 2;
        d.pivot.y = h / 2;
        d.antialias = 1;
    }
    lv_area_t a = {(int32_t)lroundf(x), (int32_t)lroundf(y), 0, 0};
    a.x2 = a.x1 + w - 1;
    a.y2 = a.y1 + h - 1;
    lv_draw_image(ly, &d, &a);
}

/* recolour for the parts drawn next (indoor air tint), 0 = none */
static float g_tint;
static uint32_t g_tint_rgb;

/* an image placed at (px, py) in the buddy box (px), under buddy-unit transform m; (ox, oy) =
 * stage origin on screen. An identity transform takes LVGL's plain copy path. */
static void draw_xf(lv_layer_t *ly, const void *src, int w, int h, float px, float py, aff_t m, float opa, int32_t ox, int32_t oy)
{
    if (!src || opa <= 0.01f) return;
    aff_t f = mul(tr((float)ox + BUDDY_X, (float)oy + BUDDY_Y),
                  mul(scl(K, K, 0, 0), mul(m, mul(scl(1 / K, 1 / K, 0, 0), tr(px, py)))));
    const int32_t pvx = w / 2, pvy = h / 2;
    float cx = f.a * pvx + f.c * pvy + f.e, cy = f.b * pvx + f.d * pvy + f.f;
    float sx = sqrtf(f.a * f.a + f.b * f.b), sy = (f.a * f.d - f.b * f.c) / sx;
    float deg = atan2f(f.b, f.a) * 180 / (float)M_PI;

    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = src;
    d.opa = (lv_opa_t)clampf(opa * 255, 0, 255);
    d.rotation = (int32_t)lroundf(deg * 10) % 3600;
    d.scale_x = (int32_t)lroundf(sx * 256);
    d.scale_y = (int32_t)lroundf(sy * 256);
    d.pivot.x = pvx;
    d.pivot.y = pvy;
    d.antialias = 1;
    if (g_tint > 0.01f) {
        d.recolor = lv_color_hex(g_tint_rgb);
        d.recolor_opa = (lv_opa_t)clampf(g_tint * 255, 0, 255);
    }
    lv_area_t a = {(int32_t)lroundf(cx - pvx), (int32_t)lroundf(cy - pvy), 0, 0};
    a.x2 = a.x1 + w - 1;
    a.y2 = a.y1 + h - 1;
    lv_draw_image(ly, &d, &a);
}

static void draw_part(lv_layer_t *ly, const ui_part_t *p, aff_t m, float opa, int32_t ox, int32_t oy)
{
    if (p) draw_xf(ly, p->img, p->img->header.w, p->img->header.h, p->x, p->y, m, opa, ox, oy);
}

/* ================================================================ rest and gestures
 * At rest the buddy is upright (plain copies); every GAP seconds it plays one gesture.
 * Redraw: 20 fps for touch, gestures and continuous moods; 5 fps for ambient drift; else none. */
#define NGAP 5
static const float GAP[NGAP] = {7.0f, 9.5f, 6.5f, 8.5f, 10.0f};
#define GAP_SUM 41.5f
#define AMBIENT_EVERY 4          /* ticks per redraw at 5 fps */

static float gest_len(int kind)
{
    switch (MOODS[L.mood < MOOD_COUNT ? L.mood : 0].anim) {
    case AN_PEER: return 3.5f;
    case AN_DROOP: return 2.4f;
    case AN_SLEEP: return 3.0f;
    case AN_STRETCH: return 2.6f;
    case AN_LEAN: return 2.0f;
    default: return kind ? 2.6f : 3.2f;              /* a breath; a sway */
    }
}

/* the gesture playing at t: kind 0 / 1 (alternating gaps) and its phase 0..1; false = at rest */
static bool gesture_at(float t, int *kind, float *ph)
{
    float u = fmodf(t, GAP_SUM), s = 0;
    for (int i = 0; i < NGAP; i++) {
        if (u < s + GAP[i]) {
            const float d = gest_len(i & 1), at = s + GAP[i] - d;   /* each gap ends with its gesture */
            if (u < at) return false;
            *kind = i & 1;
            *ph = (u - at) / d;
            return true;
        }
        s += GAP[i];
    }
    return false;
}

/* the moods that move all the time */
static bool continuous(void)
{
    if (L.mood >= MOOD_COUNT) return false;
    const anim_t a = MOODS[L.mood].anim;
    return a == AN_BOUNCE || a == AN_TREMBLE || a == AN_SHIVER || L.mood == MOOD_WINDY ||
           L.fx == FX_RAIN || L.fx == FX_STORM || L.fx == FX_SNOW || L.fx == FX_LEAVES ||
           (L.has_deck && L.precip != PR_NONE);
}

/* drifting slowly while the buddy rests */
static bool ambient(void)
{
    return L.fx == FX_FOG || L.fx == FX_DUST || (L.has_deck && L.precip == PR_NONE) || (L.air_shown > 0 && L.air_k > 0.01f);
}

/* ================================================================ the buddy */
/* ================================================================ touch reactions
 * A reaction plays over the mood: swaps the face, adds to the pose, then fades back. */
typedef struct {
    float r, dx, dy, sx, sy, aL, aR, fb, pr, ps;
    float front;                 /* 0..1: turns the head to face the viewer (cancels the sun lean) */
    float hearts, heart_t;       /* 0..1 opacity, and their clock (s) */
    int heart_n;                 /* 1..3 */
} pose_t;

#define RX_GIGGLE_S 1.3f
#define RX_TICKLE_S 2.2f
#define RX_PET_OUT_S 1.2f        /* after the finger lifts */
#define RX_WAKE_S   3.4f
#define RX_BRAVE_S  1.8f
#define RX_BOING_S  1.4f
#define TICKLE_TAPS_MS 1300      /* three taps inside this window = tickle */
#define LONG_PRESS_MS  450
#define DRAG_START_PX  14
#define BEND_MAX       20.0f     /* degrees */
#define RX_WAVE_S   2.6f
#define RX_TIRED_S  2.4f
#define RX_HUFF_S   2.6f

/* mood memory: every act adds to `play`, which drains by one point every PLAY_DECAY_S */
#define PLAY_DECAY_S   20
#define PLAY_TIRED     6.0f      /* from here a tap gets a yawn instead of a giggle */
#define PLAY_HUFF      10.0f     /* here it has had enough: turns away for HUFF_S */
#define HUFF_S         45
#define FOND_S         180       /* after a pet it stays fond of you this long */
#define FOND_EVERY_S   14        /* ... and shows it this often */
#define GREET_IDLE_S   (20 * 60) /* untouched this long: the next touch is greeted with a wave */

static float rx_secs(void) { return (float)lv_tick_elaps(L.rx_t0) / 1000.0f; }
static float env_out(float k, float dur, float out) { return clampf((dur - k) / out, 0, 1); }   /* 1, fading to 0 at dur */

/* ================================================================ indoor air
 * Confirmed indoor AQI tier 1 (Sensitive) or 2 (Unhealthy+) overrides the mood; no play meanwhile. */
#define AIR_FADE_S 1.5f
#define AIR_TINT_1 0.5f          /* recolour strength on petals / leaves */
#define AIR_TINT_2 0.58f

static bool air_pose(mood_t *m, pose_t *p, float t)
{
    const float e = L.air_k, TAU = 2 * (float)M_PI;
    if (L.air_shown <= 0 || e <= 0.01f) return false;
    const bool choke = L.air_shown >= 2;
    if (e > 0.5f) {
        m->face = choke ? &bp_face_choke : &bp_face_stuffy;
        m->open_eyes = false;
        m->sweat = choke;
        m->zzz = false;                                  /* can't sleep in this air */
        m->look_up = false;
        if (m->acc == &bp_acc_mask) m->acc = NULL;       /* the outdoor haze mask: not this problem */
    }
    m->anim = choke ? AN_SLEEP : AN_DROOP;               /* droop fans with a leaf; choking hangs still */
    (void)t;
    /* two quick coughs and a gasp: with each gesture (see "rest and gestures"), held still between */
    float c = L.gest ? L.gest_g * gest_len(L.gest_kind) : 1;
    float cough = c < 0.5f ? fabsf(sinf(TAU * 2 * c)) : 0;
    p->dy = -3 * cough * e;
    p->r = 2.5f * cough * e;
    if (!choke) {
        p->fb = 12 * e;
        p->ps = 1 - 0.05f * e;
        p->sy = 1 - 0.02f * e;
    } else {
        float g = L.gest ? powf(sinf((float)M_PI * L.gest_g), 2) : 0;   /* a gasp: the head lifts for air */
        p->fb = (22 - 16 * g) * e;
        p->aL = 40 * e;                                  /* a leaf at its throat */
        p->aR = 16 * e;
        p->ps = 1 - (0.12f - 0.05f * g) * e;
        p->sy = 1 - (0.05f - 0.03f * g) * e;
    }
    return true;
}

static void draw_motes(lv_layer_t *ly, float bx, float by, float t)
{
    const float e = L.air_k * (L.air_shown >= 2 ? 1 : 0.6f);
    if (L.air_shown <= 0 || e <= 0.01f) return;
    const uint32_t col = lerp_rgb(0x8F949B, L.air_rgb, 0.35f);
    for (int i = 0; i < 9; i++) {
        float a = i * 0.698f + t * (0.05f + 0.012f * (i % 3)) * (i % 2 ? 1 : -1);
        float rad = 92 + 16 * sinf(t * 0.4f + i * 1.7f);
        float x = 120 + rad * cosf(a), y = 128 + 0.8f * rad * sinf(a);
        float pulse = 0.6f + 0.4f * sinf(t * 0.9f + i * 2.1f);
        draw_disc(ly, bx + x * K, by + y * K, (6 + 3 * (i % 3)) * K, col, 0.3f * e * pulse);
    }
}

static void react_pose(mood_t *m, pose_t *p)
{
    *p = (pose_t){.sx = 1, .sy = 1, .ps = 1};
    if (air_pose(m, p, L.t)) return;                     /* bad air: nothing else plays */
    if (L.g == G_DRAG) {                                  /* held and tugged: straining */
        m->face = &bp_face_squint; m->open_eyes = false;
        return;
    }
    const float TAU = 2 * (float)M_PI;
    const uint32_t now = lv_tick_get();
    const bool sulking = L.huff_until && (int32_t)(L.huff_until - now) > 0;
    if (L.rx == RX_NONE) {
        if (sulking) {                                   /* between huffs: still looking away a little */
            p->fb = -10 * (L.rx_side ? L.rx_side : 1);
            if (L.mood != MOOD_SLEEP) { m->face = &bp_face_squint; m->open_eyes = false; }
            return;
        }
        if (L.fond_until && (int32_t)(L.fond_until - now) > 0 && L.mood != MOOD_STORM && L.mood != MOOD_SLEEP) {
            float ph = fmodf((float)(now - L.fond_since) / 1000.0f, FOND_EVERY_S);
            if (ph < 1.8f) {                             /* remembers the pet: a smile and a heart */
                float e = sinf((float)M_PI * ph / 1.8f);
                m->face = &bp_face_joy; m->open_eyes = false;
                p->fb = 6 * e;
                p->ps = 1 + 0.03f * e;
                p->hearts = 1; p->heart_t = ph; p->heart_n = 1;
            }
        }
        return;
    }
    const float k = rx_secs();
    switch (L.rx) {
    case RX_GIGGLE: {                                    /* a hop and a happy flap */
        float h = k < 0.42f ? sinf((float)M_PI * k / 0.42f) : k < 0.74f ? 0.4f * sinf((float)M_PI * (k - 0.42f) / 0.32f) : 0;
        float e = env_out(k, RX_GIGGLE_S, 0.5f);
        p->dy = -16 * h;
        p->sy = 1 + 0.05f * h;
        p->aL = 38 * e * sinf(TAU * 3 * k);
        p->aR = -p->aL;
        p->pr = 22 * e * sinf(TAU * 2 * k);
        m->face = &bp_face_joy; m->open_eyes = false;
        break;
    }
    case RX_TICKLE: {                                    /* wriggling with laughter */
        float e = env_out(k, RX_TICKLE_S, 0.5f);
        p->r = 7 * e * sinf(TAU * 6.5f * k);
        p->dy = -5 * e * fabsf(sinf(TAU * 3 * k));
        p->aL = 50 * e * fabsf(sinf(TAU * 4 * k));
        p->aR = -p->aL;
        p->pr = 30 * e * sinf(TAU * 3 * k);
        p->ps = 1 + 0.05f * e;
        m->face = &bp_face_joy; m->open_eyes = false;
        break;
    }
    case RX_PET: {                                       /* leans into the finger, hearts */
        float in = clampf(k / 0.35f, 0, 1);
        float e = L.rx_end ? in * env_out(k, (float)(L.rx_end - L.rx_t0) / 1000.0f, RX_PET_OUT_S) : in;
        p->fb = 12 * L.rx_side * e + 3 * e * sinf(TAU * k / 1.6f);
        p->r = 3 * L.rx_side * e;
        p->ps = 1 + 0.05f * e;
        p->sy = 1 + 0.02f * e;
        p->hearts = e; p->heart_t = k; p->heart_n = 3;
        if (L.mood != MOOD_SLEEP) { m->face = &bp_face_joy; m->open_eyes = false; }   /* asleep: smiles in its sleep */
        break;
    }
    case RX_WAKE: {                                      /* poked asleep: a yawn and a stretch, then back to sleep */
        float w = sinf((float)M_PI * clampf(k / (RX_WAKE_S - 0.4f), 0, 1));
        p->sy = 1 + 0.06f * w;
        p->aL = 45 * w;
        p->aR = -45 * w;
        p->fb = -30 * w;                                 /* the head lifts from its sleeping droop */
        p->r = -5 * w;
        if (k < RX_WAKE_S - 0.5f) { m->face = &bp_face_yawn; m->zzz = false; }
        break;
    }
    case RX_BRAVE: {                                     /* in a storm: a touch gives it courage */
        float e = env_out(k, RX_BRAVE_S, 0.4f) * clampf(k / 0.2f, 0, 1);
        m->face = &bp_face_brave; m->open_eyes = true;
        m->anim = AN_SWAY;                                /* stops trembling */
        p->sy = 1 + 0.06f * e;
        p->aL = -20 * e;
        p->aR = 20 * e;
        break;
    }
    case RX_BOING:                                       /* let go: the spring does the motion */
        m->face = &bp_face_joy; m->open_eyes = false;
        break;
    case RX_WAVE: {                                      /* hello again: turns to you and waves a leaf */
        float e = clampf(k / 0.25f, 0, 1) * env_out(k, RX_WAVE_S, 0.45f);
        p->front = e;
        p->dy = k < 0.4f ? -9 * sinf((float)M_PI * k / 0.4f) : 0;
        p->aL = e * (18 + 14 * sinf(TAU * 2.2f * k));        /* the lower leaf: a raised right one hides behind the head */
        p->fb = -6 * e;                                  /* a little tilt toward the waving leaf */
        p->ps = 1 + 0.03f * e;
        m->face = &bp_face_happy; m->open_eyes = true; m->look_up = false;
        break;
    }
    case RX_TIRED: {                                     /* played out: a yawn and a slump */
        float e = clampf(k / 0.3f, 0, 1) * env_out(k, RX_TIRED_S, 0.5f);
        p->fb = 14 * e;
        p->sy = 1 - 0.04f * e;
        p->aL = -16 * e;
        p->aR = 16 * e;
        p->ps = 1 - 0.05f * e;
        m->face = k < 1.6f ? &bp_face_yawn : &bp_face_sleep; m->open_eyes = false;
        break;
    }
    case RX_HUFF: {                                      /* had enough: turns away from the finger */
        float e = clampf(k / 0.3f, 0, 1) * env_out(k, RX_HUFF_S, 0.6f);
        float away = L.rx_side ? L.rx_side : 1;
        p->fb = -(10 + 16 * e) * away;
        p->r = -4 * e * away;
        p->aL = 22 * e;                                  /* leaves folded in */
        p->aR = -22 * e;
        if (L.mood != MOOD_SLEEP) { m->face = &bp_face_squint; m->open_eyes = false; }
        else m->zzz = false;
        break;
    }
    default: break;
    }
}

/* two lobes and a point, ~2r wide */
static void draw_heart(lv_layer_t *ly, float x, float y, float r, float opa)
{
    const uint32_t c = 0xFF7A93;
    draw_seg(ly, x - r * 0.55f, y - r * 0.2f, x, y + r * 0.9f, r * 1.05f, c, opa);
    draw_seg(ly, x + r * 0.55f, y - r * 0.2f, x, y + r * 0.9f, r * 1.05f, c, opa);
    draw_disc(ly, x - r * 0.52f, y - r * 0.28f, r * 0.58f, c, opa);
    draw_disc(ly, x + r * 0.52f, y - r * 0.28f, r * 0.58f, c, opa);
}

/* ================================================================ the composed head
 * Head parts are pre-composed into one ARGB image at the rest lean; a few are cached (blink = swap). */
typedef struct {
    const ui_part_t *face, *acc;
    uint8_t eyes, blink, look_up, mask, shades, petals;
    int16_t fb10;                                         /* the rest lean, 0.1 degree */
    int16_t ps1000;                                       /* petal scale */
    uint8_t tint20;                                       /* air tint, 0.05 steps */
    uint32_t tint_rgb, petal_rgb;
} head_key_t;

typedef struct head_s {
    head_key_t key;
    lv_draw_buf_t *buf;
    int32_t x, y;                                         /* its top-left in the buddy box, px */
    uint32_t used;
} head_t;

/* the head's parts under `flower` (eyes under `eyes`), the petals under `petal` if wanted */
static void head_parts(lv_layer_t *ly, const head_key_t *k, aff_t flower, aff_t eyes, const aff_t *petal, int32_t ox, int32_t oy)
{
    const float tint = k->tint20 / 20.0f;
    g_tint = tint;
    if (petal) {
        g_tint_rgb = k->petal_rgb;                       /* petals: a deeper shade, or amber vanishes in yellow */
        draw_part(ly, &bp_petals, *petal, 1, ox, oy);
    }
    g_tint_rgb = k->tint_rgb;
    g_tint = tint * 0.45f;                               /* the seed disc a little */
    draw_part(ly, &bp_disc, flower, 1, ox, oy);
    g_tint = 0;                                          /* the face stays readable */
    draw_part(ly, k->face, flower, 1, ox, oy);
    if (k->eyes) draw_part(ly, &bp_eyes, eyes, 1, ox, oy);
    if (k->acc) draw_part(ly, k->acc, flower, 1, ox, oy);
    if (k->mask) draw_part(ly, &bp_acc_mask, flower, 1, ox, oy);
    if (k->shades) draw_part(ly, &bp_acc_shades, flower, 1, ox, oy);
}

static aff_t head_rot(const head_key_t *k) { return rot(k->fb10 / 10.0f, 120, 134); }
static aff_t head_eyes(const head_key_t *k, aff_t flower)
{
    return mul(flower, mul(tr(0, k->look_up ? -3 * 0.92f : 0), scl(1, k->blink ? 0.12f : 1, 120, 95.77f)));
}
static aff_t head_petal(const head_key_t *k, aff_t flower)
{
    const float ps = k->ps1000 / 1000.0f;
    return mul(flower, scl(ps, ps, 120, 96));
}

static void rect_add(const ui_part_t *p, float *x1, float *y1, float *x2, float *y2)
{
    if (!p) return;
    *x1 = fminf(*x1, p->x);
    *y1 = fminf(*y1, p->y);
    *x2 = fmaxf(*x2, p->x + p->img->header.w);
    *y2 = fmaxf(*y2, p->y + p->img->header.h);
}

static void head_free(head_t *h)
{
    if (!h) return;
    if (h->buf) { lv_image_cache_drop(h->buf); lv_draw_buf_destroy(h->buf); }
    lv_free(h);
}

/* render a head: its parts' box turned by the rest lean about the head's pivot */
static head_t *head_compose(const head_key_t *k)
{
    float x1 = 1e9f, y1 = 1e9f, x2 = -1e9f, y2 = -1e9f;
    if (k->petals) rect_add(&bp_petals, &x1, &y1, &x2, &y2);
    rect_add(&bp_disc, &x1, &y1, &x2, &y2);
    rect_add(k->face, &x1, &y1, &x2, &y2);
    if (k->eyes) rect_add(&bp_eyes, &x1, &y1, &x2, &y2);
    rect_add(k->acc, &x1, &y1, &x2, &y2);
    if (k->mask) rect_add(&bp_acc_mask, &x1, &y1, &x2, &y2);
    if (k->shades) rect_add(&bp_acc_shades, &x1, &y1, &x2, &y2);
    const float a = k->fb10 / 10.0f * (float)M_PI / 180, c = cosf(a), sn = sinf(a), px = 120 * K, py = 134 * K;
    float bx1 = 1e9f, by1 = 1e9f, bx2 = -1e9f, by2 = -1e9f;
    const float cx[4] = {x1, x2, x2, x1}, cy[4] = {y1, y1, y2, y2};
    for (int i = 0; i < 4; i++) {                        /* the corners, turned */
        float u = cx[i] - px, v = cy[i] - py, X = px + c * u - sn * v, Y = py + sn * u + c * v;
        bx1 = fminf(bx1, X); by1 = fminf(by1, Y); bx2 = fmaxf(bx2, X); by2 = fmaxf(by2, Y);
    }
    head_t *h = lv_malloc_zeroed(sizeof(*h));
    if (!h) return NULL;
    h->key = *k;
    h->x = (int32_t)floorf(bx1) - 2;
    h->y = (int32_t)floorf(by1) - 2;
    const int32_t w = (int32_t)ceilf(bx2) + 2 - h->x, ht = (int32_t)ceilf(by2) + 2 - h->y;
    h->buf = lv_draw_buf_create((uint32_t)w, (uint32_t)ht, LV_COLOR_FORMAT_ARGB8888, 0);
    if (!h->buf) { lv_free(h); return NULL; }
    lv_draw_buf_clear(h->buf, NULL);
    /* called during the stage's draw: never create or delete objects here (the refresh walks the tree) */
    lv_obj_t *cv = L.head_cv;
    if (!cv || !L.head_park) { head_free(h); return NULL; }
    lv_canvas_set_draw_buf(cv, h->buf);
    lv_layer_t ly;
    lv_canvas_init_layer(cv, &ly);
    const aff_t flower = head_rot(k), petal = head_petal(k, flower);
    head_parts(&ly, k, flower, head_eyes(k, flower), k->petals ? &petal : NULL, -h->x - BUDDY_X, -h->y - BUDDY_Y);
    lv_canvas_finish_layer(cv, &ly);
    lv_canvas_set_draw_buf(cv, L.head_park);             /* let go of h->buf: it may be freed before the next compose */
    lv_image_cache_drop(h->buf);
    return h;
}

/* the head for k: kept, or composed now (the least recently used one makes room); NULL = no memory */
static head_t *head_get(const head_key_t *k)
{
    int lru = 0;
    for (int i = 0; i < 3; i++) {
        if (L.head[i] && !memcmp(&L.head[i]->key, k, sizeof(*k))) { L.head[i]->used = ++L.head_clock; return L.head[i]; }
        if (!L.head[i] || (L.head[lru] && L.head[i]->used < L.head[lru]->used)) lru = i;
    }
    head_free(L.head[lru]);
    L.head[lru] = head_compose(k);
    if (L.head[lru]) L.head[lru]->used = ++L.head_clock;
    return L.head[lru];
}

static void draw_buddy(lv_layer_t *ly, int32_t ox, int32_t oy, float t)
{
    mood_t mv = MOODS[L.mood];
    pose_t P;
    react_pose(&mv, &P);
    const mood_t *m = &mv;
    const float TAU = 2 * (float)M_PI;
    const bool gest = L.gest;
    const float g = L.gest_g, env = gest ? sinf((float)M_PI * g) : 0;   /* 0 -> 1 -> 0 over a gesture */
    float r = 0, dx = 0, dy = 0, sx = 1, sy = 1, aL = 0, aR = 0, wob = 0;
    switch (m->anim) {                                   /* rest: upright; a gesture: one motion */
    case AN_SWAY:
        if (gest && L.gest_kind == 0) { r = 3 * sinf(TAU * g); wob = 3 * sinf(TAU * g); }
        else if (gest) sy = 1 + 0.02f * env;             /* a breath */
        break;
    case AN_BOUNCE:  dy = -5 * fabsf(sinf((float)M_PI * t / 0.9f)); r = 2 * sinf(TAU * t / 1.8f); break;   /* rain, snow: always */
    case AN_TREMBLE: dx = 1.8f * sinf(TAU * 9 * t); sy = 0.93f; sx = 1.03f; aL = 48; aR = -48; break;     /* storm: always */
    case AN_SHIVER:  dx = 1.6f * sinf(TAU * 8 * t); aL = 30; aR = -30; break;                            /* cold: always */
    case AN_PEER:    if (gest) r = 7 * sinf(TAU * g); break;
    case AN_DROOP:   aL = -18; if (gest) aL += 18 * env * sinf(TAU * 6 * g); break;   /* the leaf held up, fanning now and then */
    case AN_LEAN:    r = 9; aL = 10; if (gest) r += 3 * sinf(TAU * g); break;         /* leaning into the wind; a gust */
    case AN_SLEEP:   break;                                                            /* the head droops (fb) */
    case AN_STRETCH: if (gest) { sy = 1 + 0.06f * env; aL = 45 * env; aR = -45 * env; } break;
    }
    r += P.r + L.bend; dx += P.dx; dy += P.dy; sx *= P.sx; sy *= P.sy; aL += P.aL; aR += P.aR;
    /* rotate(r plant) translate(dx dy) scale(sx sy about body) */
    aff_t plant = mul(rot(r, 120, 232), mul(tr(dx, dy), scl(sx, sy, 120, 232)));

    /* head: sun bias, held; the rest lean is in the composed head */
    float lean = (L.sun - 0.5f) * 46, fb;
    switch (L.mood) {
    case MOOD_SUNNY: fb = lean; break;
    case MOOD_CONTENT: fb = -6; break;
    case MOOD_YAWN: fb = -16; break;
    case MOOD_SLEEP: fb = 34; break;
    case MOOD_HOT: fb = 18; break;
    case MOOD_STORM: fb = 6; break;
    case MOOD_COLD: fb = 0; break;
    default: fb = lean * 0.5f; break;
    }
    const float extra = m->anim == AN_LEAN ? 18 : 0;
    const float rest = roundf((fb + extra) * 2) / 2;     /* half-degree steps: the sun lean doesn't re-compose */
    const float now = fb * (1 - P.front) + P.fb + 0.35f * L.bend + extra + wob;   /* the head follows a tug a little further */
    aff_t flower = mul(plant, rot(now, 120, 134));

    /* petals: still, and in the head, unless the mood or an act moves them */
    float pr = 0, ps = 1;
    if (L.mood == MOOD_COLD) ps = 0.9f;
    if (L.mood == MOOD_HOT) ps = 0.94f;
    if (L.mood == MOOD_SLEEP) ps = 0.86f;
    const float ps_rest = ps;
    if (L.mood == MOOD_WINDY) pr = 8 * sinf(t * 9) + 6;  /* windy, snow, storm: always moving */
    if (L.mood == MOOD_SNOW) pr = 10 * sinf(t * 0.8f);
    if (L.mood == MOOD_STORM) ps = 0.9f + 0.02f * sinf(t * 40);
    pr += P.pr;
    ps *= P.ps;
    const bool petals_in = fabsf(pr) < 0.05f && fabsf(ps - ps_rest) < 0.002f;

    head_key_t k;
    memset(&k, 0, sizeof(k));                            /* compared whole: no stray padding */
    const float tint = L.air_k * (L.air_shown >= 2 ? AIR_TINT_2 : L.air_shown == 1 ? AIR_TINT_1 : 0);
    const bool air_face = L.air_shown > 0 && L.air_k > 0.5f;            /* air_pose took the face */
    k.face = m->face;
    k.acc = m->acc;
    k.eyes = m->open_eyes;
    k.blink = m->open_eyes && fmodf(t, 4.2f) < 0.13f;
    k.look_up = m->look_up;
    k.mask = L.wear_mask && !air_face && m->acc != &bp_acc_mask;
    k.shades = L.wear_shades && m->acc != &bp_acc_shades;
    k.petals = petals_in;
    k.fb10 = (int16_t)lroundf(rest * 10);
    k.ps1000 = (int16_t)lroundf(ps_rest * 1000);
    k.tint20 = (uint8_t)lroundf(tint * 20);
    k.tint_rgb = k.tint20 ? L.air_rgb : 0;
    k.petal_rgb = k.tint20 ? lerp_rgb(L.air_rgb, 0x7A3A12, 0.28f) : 0;
    L.blink_drawn = k.blink;

    /* paint order: stalk, leaves (umbrella behind the head), flower, pot, extras */
    draw_motes(ly, (float)ox + BUDDY_X, (float)oy + BUDDY_Y, t);
    g_tint_rgb = L.air_rgb;
    g_tint = k.tint20 / 20.0f;                           /* the plant takes the air's colour */
    draw_part(ly, &bp_stalk, plant, 1, ox, oy);
    draw_part(ly, &bp_leaf_l, mul(plant, rot(aL, 118, 198)), 1, ox, oy);
    draw_part(ly, m->umbrella ? &bp_leaf_r_umbrella : &bp_leaf_r, m->umbrella ? plant : mul(plant, rot(aR, 122, 172)), 1, ox, oy);
    if (!petals_in) {
        g_tint_rgb = k.petal_rgb;
        draw_part(ly, &bp_petals, mul(flower, mul(rot(pr, 120, 96), scl(ps, ps, 120, 96))), 1, ox, oy);
    }
    head_t *h = head_get(&k);
    if (h) draw_xf(ly, h->buf, (int)h->buf->header.w, (int)h->buf->header.h, (float)h->x, (float)h->y,
                   mul(plant, rot(now - rest, 120, 134)), 1, ox, oy);
    else head_parts(ly, &k, flower, head_eyes(&k, flower), NULL, ox, oy);   /* no memory: part by part */
    g_tint = 0;
    if (m->sweat && gest) {                              /* a drop runs down with each gesture */
        draw_part(ly, &bp_sweat, mul(flower, tr(0, g * 22 * 0.92f)), 1 - g, ox, oy);
    }
    draw_part(ly, &bp_pot, A(), 1, ox, oy);

    const float bx = (float)ox + BUDDY_X, by = (float)oy + BUDDY_Y;
    if (P.hearts > 0.01f) {                              /* hearts rising beside the head */
        for (int i = 0; i < P.heart_n; i++) {
            float hk = fmodf(P.heart_t / 1.8f + i / 3.0f, 1);
            float side = (i == 1 ? -1.0f : 1.0f) * (L.rx_side ? L.rx_side : 1);
            float x = bx + (120 + side * (62 + 10 * i) + 6 * sinf(hk * 7 + i)) * K, y = by + (70 - 64 * hk) * K;
            draw_heart(ly, x, y, (10 + 3 * (i == 0)) * K * (0.8f + 0.4f * hk), P.hearts * fminf(1, 1.6f * sinf((float)M_PI * hk)));
        }
    }
    if (m->zzz && gest) {                                /* a slow zz with each gesture */
        for (int i = 0; i < 3; i++) {
            float zk = fmodf(g + i / 3.0f, 1);
            const lv_font_t *f = ui_font(UI_W700, 16 + i * 4);
            float x = bx + (162 + zk * 22 + i * 4) * K, base = by + (66 - zk * 42) * K;
            lv_draw_label_dsc_t d;
            lv_draw_label_dsc_init(&d);
            d.text = "z";
            d.font = f;
            d.color = lv_color_white();
            d.opa = (lv_opa_t)clampf(sinf((float)M_PI * zk) * env * 255, 0, 255);
            int32_t top = (int32_t)lroundf(base) - (lv_font_get_line_height(f) - f->base_line);
            lv_area_t a = {(int32_t)lroundf(x), top, (int32_t)lroundf(x) + 30, top + lv_font_get_line_height(f)};
            if (d.opa > 2) lv_draw_label(ly, &d, &a);
        }
    }
    if (m->breath) {                                     /* cold: shivering, always */
        for (int i = 0; i < 3; i++) {
            float bk = fmodf(t / 2.4f + i * 0.12f, 1);
            draw_disc(ly, bx + (128 + bk * 30 + i * 6) * K, by + (108 - bk * 10 - i * 4) * K, (3 + bk * 7 - i) * K, 0xFFFFFF,
                      0.55f * (1 - bk) * (bk < 0.6f ? 1 : 0.6f));
        }
    }
}

/* ================================================================ stage FX */
static void build_fx(fx_t type)
{
    const float w = STAGE_W, h = STAGE_H;
    L.fx = type;
    L.nfp = 0;
#define ADD(n) for (int i_ = 0; i_ < (n) && L.nfp < MAX_PART; i_++) for (fx_part_t *p = &L.fp[L.nfp++]; p; p = NULL)
    if (type == FX_RAIN || type == FX_STORM) {
        bool heavy = type == FX_STORM;
        ADD(heavy ? 34 : 24) { p->x = rnd() * (w + 60); p->y0 = rnd() * h; p->v = (heavy ? 640 : 440) + rnd() * 120; p->l = 14 + rnd() * 8; p->s = heavy ? 0.32f : 0.16f; }
    }
    if (type == FX_SNOW) ADD(26) { p->x = rnd() * w; p->y0 = rnd() * h; p->v = 26 + rnd() * 26; p->a = 6 + rnd() * 8; p->f = 0.4f + rnd() * 0.6f; p->r = 2 + rnd() * 2.2f; }
    if (type == FX_DUST) ADD(18) { p->x = rnd() * w; p->y = 30 + rnd() * (h - 60); p->v = 8 + rnd() * 10; p->r = 1.4f + rnd() * 1.6f; p->ph = rnd() * 6; }
    if (type == FX_STARS) ADD(14) { p->x = 20 + rnd() * (w - 30); p->y = 14 + rnd() * h * 0.42f; p->f = 0.2f + rnd() * 0.5f; p->ph = rnd(); p->r = 1 + rnd() * 1.4f; }
    if (type == FX_FOG) {
        static const float B[5][3] = {{120, 16, 0}, {175, 22, 130}, {235, 13, 260}, {205, 18, 390}, {150, 12, 520}};
        for (int i = 0; i < 5; i++) { fx_part_t *p = &L.fp[L.nfp++]; p->y = B[i][0]; p->v = B[i][1]; p->x0 = B[i][2]; }
    }
    if (type == FX_LEAVES) ADD(6) { p->y = 40 + rnd() * (h - 120); p->v = 160 + rnd() * 80; p->x0 = rnd() * w; p->ph = rnd() * 6; p->kind = i_ % 2; }
#undef ADD
}

static void draw_fx(lv_layer_t *ly, int32_t ox, int32_t oy, float t)
{
    const float w = STAGE_W, h = STAGE_H;
    for (int i = 0; i < L.nfp; i++) {
        const fx_part_t *p = &L.fp[i];
        switch (L.fx) {
        case FX_RAIN: case FX_STORM: {
            float y = fmodf(p->y0 + p->v * t, h + 40) - 20, x = p->x - y * p->s;
            draw_seg(ly, ox + x, oy + y, ox + x + p->l * p->s, oy + y + p->l, 2, 0xD6EBFF, 0.6f * fade(x));
            break;
        }
        case FX_SNOW: {
            float y = fmodf(p->y0 + p->v * t, h + 20) - 10, x = p->x + p->a * sinf(2 * (float)M_PI * p->f * t + p->x);
            draw_disc(ly, ox + x, oy + y, p->r, 0xFFFFFF, 0.9f * fade(x));
            break;
        }
        case FX_DUST: {
            float x = fmodf(p->x + p->v * t, w), y = p->y + 6 * sinf(t * 0.8f + p->ph);
            draw_disc(ly, ox + x, oy + y, p->r, 0xF1DDB8, 0.6f * fade(x));
            break;
        }
        case FX_STARS: {                                 /* they twinkle with a gesture, else hold still */
            float tw = L.gest ? 0.5f + 0.5f * sinf(2 * (float)M_PI * (p->f * t + p->ph)) : 0.5f + 0.5f * sinf(2 * (float)M_PI * p->ph);
            draw_disc(ly, ox + p->x, oy + p->y, p->r, 0xFFF7DD, (0.25f + 0.75f * tw) * fade(p->x));
            break;
        }
        case FX_FOG: {
            float x = fmodf(p->x0 + p->v * t, w + 260) - 130;
            draw_sprite(ly, L.fog, 260, 48, ox + x - 130, oy + p->y - 24, clampf((x - 130 + 40) / 120, 0, 1), 0);
            break;
        }
        case FX_LEAVES: {
            float x = fmodf(p->x0 + p->v * t, w + 40) - 20, y = p->y + 14 * sinf(t * 3 + p->ph);
            draw_sprite(ly, L.leaf[p->kind], 14, 8, ox + x - 1, oy + y - 4, fade(x), fmodf(t * 300 + p->ph * 60, 360));
            break;
        }
        default: break;
        }
    }
    if (L.fx == FX_STORM && storm_flash(t)) draw_sprite(ly, L.bolt, 38, 98, ox + 104, oy, 1, 0);
}

/* ================================================================ cloud deck */
static void free_clouds(void)
{
    for (int i = 0; i < L.ncl; i++) {
        if (L.cl[i].img) lv_draw_buf_destroy(L.cl[i].img);
        if (L.cl[i].flash) lv_draw_buf_destroy(L.cl[i].flash);
    }
    L.ncl = 0;
    L.npp = 0;
}

static void build_clouds(void)
{
    free_clouds();
    if (!L.has_deck) return;
    /* [width, base y, speed factor, opacity, phase]; back layer first */
    static const float DENSE[5][5] = {{110, 44, 0.55f, 0.5f, 0.15f}, {96, 38, 0.55f, 0.5f, 0.65f}, {152, 70, 1, 0.97f, 0},
                                      {134, 62, 1, 0.97f, 0.36f}, {146, 72, 1, 0.97f, 0.7f}};
    static const float SPARSE[3][5] = {{100, 44, 0.55f, 0.5f, 0.5f}, {142, 70, 1, 0.92f, 0.1f}, {116, 60, 1, 0.92f, 0.62f}};
    const bool dense = L.precip != PR_NONE;
    const float (*spec)[5] = dense ? DENSE : SPARSE;
    L.ncl = dense ? 5 : 3;
    for (int i = 0; i < L.ncl; i++) {
        cloud_t *c = &L.cl[i];
        c->cw = spec[i][0]; c->base = spec[i][1]; c->sf = spec[i][2]; c->op = spec[i][3]; c->ph = spec[i][4];
        const int variant = (i * 2 + 1) % SKY_CLOUD_VARIANTS;          /* neighbours differ */
        c->img = cloud_sprite(c->cw, L.deck, variant);
        c->flash = L.precip == PR_STORM && c->sf == 1 ? cloud_sprite(c->cw, PAL_FLASH, variant) : NULL;
    }
    static const int PER[] = {[PR_NONE] = 0, [PR_RAIN] = 8, [PR_STORM] = 11, [PR_RAIN_DIM] = 6, [PR_SNOW] = 9};
    for (int i = 0; i < L.ncl; i++) {
        if (L.cl[i].sf != 1) continue;
        for (int j = 0; j < PER[L.precip] && L.npp < MAX_PART; j++) {
            precip_part_t *p = &L.pp[L.npp++];
            bool snow = L.precip == PR_SNOW, heavy = L.precip == PR_STORM;
            p->cloud = i; p->snow = snow;
            p->off = (0.12f + 0.76f * rnd()) * L.cl[i].cw;
            p->y0 = rnd() * 400; p->ph = rnd() * 6;
            p->v = snow ? 28 + rnd() * 22 : (heavy ? 620 : 430) + rnd() * 120;
            p->l = 14 + rnd() * 8; p->s = heavy ? 0.3f : 0.14f;
            p->k = L.precip == PR_RAIN_DIM ? 0.4f : snow ? 0.9f : 0.6f;
            p->r = 1.8f + rnd() * 2;
        }
    }
}

static void draw_clouds(lv_layer_t *ly, int32_t ox, int32_t oy, float t, bool back)
{
    const float w = STAGE_W;
    const bool flash = L.precip == PR_STORM && storm_flash(t);
    for (int i = 0; i < L.ncl; i++) {
        cloud_t *c = &L.cl[i];
        if ((c->sf < 1) != back) continue;
        float Ln = w + c->cw + 40, u = fmodf(c->ph * Ln + L.v * c->sf * t, Ln);
        c->x = L.dir > 0 ? u - c->cw - 20 : w + 20 - u;
        c->a = clampf((c->x + c->cw / 2 - 30) / 120, 0, 1);            /* dissolve before the text column */
        lv_draw_buf_t *img = flash && c->flash ? c->flash : c->img;
        if (img) draw_sprite(ly, img, img->header.w, img->header.h, ox + c->x - 1, oy + c->base - (img->header.h - 1 - CLOUD_PAD_B), c->op * c->a, 0);
    }
}

static void draw_precip(lv_layer_t *ly, int32_t ox, int32_t oy, float t)
{
    const float h = STAGE_H;
    for (int i = 0; i < L.npp; i++) {
        const precip_part_t *p = &L.pp[i];
        const cloud_t *c = &L.cl[p->cloud];
        float top = c->base - 4, span = h - top + 20, dy = fmodf(p->y0 + p->v * t, span), y = top + dy;
        if (p->snow) {
            float x = c->x + p->off + 7 * sinf(t * 1.6f + p->ph);
            draw_disc(ly, ox + x, oy + y, p->r, 0xFFFFFF, p->k * c->a * fade(x) * fminf(1, dy / 14));
        } else {
            float x = c->x + p->off + L.dir * dy * p->s;           /* slants with the wind */
            draw_seg(ly, ox + x, oy + y, ox + x + L.dir * p->l * p->s, oy + y + p->l, 2, 0xD6EBFF, p->k * c->a * fade(x));
        }
    }
    /* bolt: only from under a visible cloud, in the gap left of the flower */
    if (L.precip == PR_STORM && storm_flash(t)) {
        const cloud_t *src = NULL;
        for (int i = 0; i < L.ncl; i++) {
            const cloud_t *c = &L.cl[i];
            float mid = c->x + c->cw / 2;
            if (c->sf == 1 && c->a > 0.5f && mid > 40 && mid < 210 && (!src || c->a > src->a)) src = c;
        }
        if (src) draw_sprite(ly, L.bolt, 38, 98, ox + 104 + clampf(src->x + src->cw / 2 - 123, -50, 20), oy + src->base - 16, 1, 0);
    }
}

/* ================================================================ stage + sky layers */
static void stage_draw(lv_event_t *e)
{
    lv_layer_t *ly = lv_event_get_layer(e);
    lv_area_t co;
    lv_obj_get_coords(L.stage, &co);
    const float t = L.t;
    const bool fog_front = MOODS[L.mood].fx == FX_FOG;

    if (!fog_front) draw_fx(ly, co.x1, co.y1, t);
    draw_clouds(ly, co.x1, co.y1, t, true);
    draw_precip(ly, co.x1, co.y1, t);
    draw_clouds(ly, co.x1, co.y1, t, false);
    draw_buddy(ly, co.x1, co.y1, t);
    if (fog_front) draw_fx(ly, co.x1, co.y1, t);           /* fog drifts in front of the buddy */
}

/* birds + shooting star: sparse sprites over the card; one position source for drawing and redraw */
#define BIRDS_EVERY_S 180.0f
#define STAR_EVERY_S  150.0f
static bool birds_on(float t, float *k) { *k = fmodf(t, BIRDS_EVERY_S) / 7; return MOODS[L.mood].birds && *k <= 1; }
static bool star_on(float t, float *k) { *k = (fmodf(t, STAR_EVERY_S) - 2) / 0.9f; return MOODS[L.mood].shooting && !L.has_deck && *k >= 0 && *k <= 1; }

#define BIRD_FADE 0.12f          /* of the flight: fade in at the start, out at the end */
static void bird_xy(int i, float t, float k, float *x, float *y)
{
    static const float BD[3][2] = {{0, 0}, {-34, 10}, {-68, 4}};         /* dx, dy (third bird lifted 16) */
    *x = CARD_W * 0.42f + k * (CARD_W * 0.62f) + BD[i][0];
    *y = 44 - k * 26 + BD[i][1] * 0.6f + 3 * sinf(t * 2 + i);
}

static const float STAR_ANG = 160 * (float)M_PI / 180;
static void star_xy(float k, float *x0, float *y0) { *x0 = CARD_W - 30 - k * 230; *y0 = 14 + k * 80; }

static void area_add(lv_area_t *a, bool *any, float x1, float y1, float x2, float y2)
{
    lv_area_t b = {(int32_t)floorf(x1), (int32_t)floorf(y1), (int32_t)ceilf(x2), (int32_t)ceilf(y2)};
    if (!*any) { *a = b; *any = true; return; }
    a->x1 = LV_MIN(a->x1, b.x1); a->y1 = LV_MIN(a->y1, b.y1);
    a->x2 = LV_MAX(a->x2, b.x2); a->y2 = LV_MAX(a->y2, b.y2);
}

/* card-relative box of everything drawn at time t (with a margin for wings, line caps, AA) */
static void fx_area(float t, lv_area_t *a, bool *any)
{
    float k;
    if (birds_on(t, &k))
        for (int i = 0; i < 3; i++) {
            float x, y;
            bird_xy(i, t, k, &x, &y);
            area_add(a, any, x - 12, y - 11, x + 12, y + 6);
        }
    if (star_on(t, &k)) {
        float x0, y0, ca = cosf(STAR_ANG), sa = sinf(STAR_ANG);
        star_xy(k, &x0, &y0);
        area_add(a, any, x0 + ca * 90 - 6, y0 - 6, x0 + 6, y0 + sa * 90 + 6);
    }
}

static void sky_draw(lv_event_t *e)
{
    lv_layer_t *ly = lv_event_get_layer(e);
    lv_area_t co;
    lv_obj_get_coords(L.sky, &co);
    const float t = L.t;
    float k;
    if (birds_on(t, &k)) {
        const float fade = clampf(fminf(k, 1 - k) / BIRD_FADE, 0, 1);
        for (int i = 0; i < 3; i++) {
            float x, y;
            bird_xy(i, t, k, &x, &y);
            x += co.x1;
            y += co.y1;
            bool up = ((int)floorf(t * 6 + i)) % 2;
            /* two quadratic wings */
            float wy = up ? -7.0f : 2.0f, ey = up ? -1.0f : -3.0f;
            lv_point_precise_t pts[9];
            for (int s = 0; s <= 4; s++) {
                float u = s / 4.0f, a = (1 - u) * (1 - u), b = 2 * (1 - u) * u, c = u * u;
                pts[s].x = (int32_t)lroundf(a * (x - 8) + b * (x - 4) + c * x);
                pts[s].y = (int32_t)lroundf(a * (y + ey) + b * (y + wy) + c * y);
                pts[8 - s].x = (int32_t)lroundf(a * (x + 8) + b * (x + 4) + c * x);
                pts[8 - s].y = pts[s].y;
            }
            lv_draw_line_dsc_t d;
            lv_draw_line_dsc_init(&d);
            d.color = lv_color_hex(0x26385A);
            d.opa = (lv_opa_t)(191 * fade);
            d.width = 2;
            d.round_start = d.round_end = 1;
            d.points = pts;
            d.point_cnt = 9;
            if (d.opa > 2) lv_draw_line(ly, &d);
        }
    }
    if (star_on(t, &k)) {
        float x0, y0, o = sinf((float)M_PI * k), ca = cosf(STAR_ANG), sa = sinf(STAR_ANG);
        star_xy(k, &x0, &y0);
        x0 += co.x1;
        y0 += co.y1;
        /* tail: 0 → 90 along the rotated x axis, fading in toward the head */
        for (int s = 0; s < 9; s++) {
            float u0 = s * 10.0f, u1 = u0 + 10;
            draw_seg(ly, x0 + ca * u0 - sa * 1.2f, y0 + sa * u0 + ca * 1.2f, x0 + ca * u1 - sa * 1.2f, y0 + sa * u1 + ca * 1.2f,
                     2.4f, 0xFFFFFF, o * (s + 1) / 9.0f);
        }
        draw_disc(ly, x0 + ca * 90 - sa * 1.2f, y0 + sa * 90 + ca * 1.2f, 2.6f, 0xFFFFFF, o);
    }
}

/* redraw where things are now and where they were last drawn (not t - 1/FPS: frames may be late) */
static void sky_invalidate(void)
{
    lv_area_t a = {0}, co;
    bool any = false;
    fx_area(L.t, &a, &any);
    if (L.sky_drawn) fx_area(L.sky_t_prev, &a, &any);
    L.sky_t_prev = L.t;
    L.sky_drawn = true;
    if (!any) return;
    lv_obj_get_coords(L.sky, &co);
    lv_area_move(&a, co.x1, co.y1);
    lv_obj_invalidate_area(L.sky, &a);
}

/* ================================================================ frame */
static void mem_tick(void);

/* the screen is off (the firmware's timeout, platform_hooks.h): nothing to draw for */
static bool screen_off(void)
{
    if (!L.cfg_t || lv_tick_elaps(L.cfg_t) > 5000) {
        display_cfg_t c;
        display_cfg_load(&c);
        L.off_ms = c.timeout_s * 1000u;
        L.cfg_t = lv_tick_get() | 1;
    }
    return L.off_ms && lv_display_get_inactive_time(NULL) >= L.off_ms;
}

/* a fond spell shows a smile and a heart now and then (react_pose) */
static bool fond_showing(void)
{
    const uint32_t now = lv_tick_get();
    if (!L.fond_until || (int32_t)(L.fond_until - now) <= 0 || L.mood == MOOD_STORM || L.mood == MOOD_SLEEP) return false;
    return fmodf((float)(now - L.fond_since) / 1000.0f, FOND_EVERY_S) < 1.9f;
}

/* Invalidate in three bands (corner rows, middle) so the middle passes LVGL's cover check */
static void stage_invalidate_area(lv_area_t a)
{
    lv_obj_t *card = lv_obj_get_parent(L.stage);
    lv_area_t pc;
    lv_obj_get_coords(card, &pc);
    const int32_t r = lv_obj_get_style_radius(card, LV_PART_MAIN);
    const int32_t cut[4] = {a.y1, pc.y1 + r, pc.y2 - r + 1, a.y2 + 1};
    for (int i = 0; i < 3; i++) {
        lv_area_t b = {a.x1, LV_MAX(a.y1, cut[i]), a.x2, LV_MIN(a.y2, cut[i + 1] - 1)};
        if (i == 0) b.y1 = a.y1;
        if (b.y2 >= b.y1) lv_obj_invalidate_area(L.stage, &b);
    }
}

static void stage_invalidate(void)
{
    lv_area_t co;
    lv_obj_get_coords(L.stage, &co);
    stage_invalidate_area(co);
}

/* the part of the stage the head covers at rest (a blink) */
static void head_invalidate(void)
{
    lv_area_t co;
    lv_obj_get_coords(L.stage, &co);
    lv_area_t a = {co.x1 + BUDDY_X - 4, co.y1, co.x1 + BUDDY_X + BUDDY_PX + 4, co.y1 + BUDDY_Y + (int32_t)(200 * K)};
    stage_invalidate_area(a);
}

static void frame(void)
{
    if (L.fixed_t) L.t = L.t_fixed;
    else L.t = (float)lv_tick_elaps(L.t0) / 1000.0f;
    L.gest = gesture_at(L.t, &L.gest_kind, &L.gest_g);
    /* drag: follow the finger; let go: a damped spring back (boing) */
    const float dt = 1.0f / FPS;
    if (L.g == G_DRAG) {
        float target = clampf(L.drag_dx * 0.16f, -BEND_MAX, BEND_MAX);
        float nb = L.bend + (target - L.bend) * 0.45f;
        L.bend_v = (nb - L.bend) / dt;
        L.bend = nb;
    } else if (L.bend != 0 || L.bend_v != 0) {
        const float w = 2 * (float)M_PI * 1.5f, z = 0.16f;   /* 1.5 Hz, light damping: 3-4 swings */
        for (int i = 0; i < 4; i++) {
            float a = -w * w * L.bend - 2 * z * w * L.bend_v;
            L.bend_v += a * dt / 4;
            L.bend += L.bend_v * dt / 4;
        }
        if (fabsf(L.bend) < 0.05f && fabsf(L.bend_v) < 0.5f) L.bend = L.bend_v = 0;
    }
    if (L.rx != RX_NONE && L.rx_end && (int32_t)(lv_tick_get() - L.rx_end) >= 0) L.rx = RX_NONE;
    mem_tick();
    const float air_to = L.air_tier > 0 ? 1.0f : 0.0f;  /* indoor air eases in / out */
    if (L.air_k != air_to) {
        L.air_k = air_to > L.air_k ? fminf(air_to, L.air_k + dt / AIR_FADE_S) : fmaxf(air_to, L.air_k - dt / AIR_FADE_S);
        if (L.air_k == 0) L.air_shown = 0;
    }
    bool stormy = L.has_deck ? L.precip == PR_STORM : MOODS[L.mood].fx == FX_STORM;
    bool fl = stormy && storm_flash(L.t);
    if (fl != L.flash_on) {        /* the flash brightens only this card's glass */
        L.flash_on = fl;
        ui_glass_set_opa(L.card, fl ? 87 : UI_OPA_GLASS);
    }

    /* what to redraw (see "rest and gestures") */
    L.tick++;
    if (screen_off()) return;                            /* resumes where the clock is when it wakes */
    const bool active = L.g != G_IDLE || L.rx != RX_NONE || L.bend != 0 || L.bend_v != 0 || L.air_k != air_to ||
                        L.gest || continuous() || fond_showing();
    const bool blink = MOODS[L.mood < MOOD_COUNT ? L.mood : 0].open_eyes && !(L.air_shown > 0 && L.air_k > 0.5f) &&
                       fmodf(L.t, 4.2f) < 0.13f;
    if (active || L.dirty || L.was_active) stage_invalidate();               /* was_active: the frame back at rest */
    else if (ambient() && L.tick % AMBIENT_EVERY == 0) stage_invalidate();
    else if (blink != L.blink_drawn) head_invalidate();
    L.was_active = active;
    L.dirty = false;
    sky_invalidate();
}

static void timer_cb(lv_timer_t *t) { (void)t; frame(); }
static void rx_start(rx_t rx, float secs);

/* ================================================================ touch: mood memory */
static void mem_decay(void)
{
    const uint32_t now = lv_tick_get();
    const float el = (float)(now - L.mem_t) / 1000.0f;
    L.mem_t = now;
    L.play = fmaxf(0, L.play - el / PLAY_DECAY_S - (L.g == G_PET ? el : 0));
}

static void mem_add(float pts)
{
    if (L.visit) return;                                 /* a guest: plays along, never tires or sulks */
    mem_decay();
    L.play = fminf(L.play + pts, PLAY_HUFF + 2);
}

static bool huffing(void) { return L.huff_until && (int32_t)(L.huff_until - lv_tick_get()) > 0; }

static void huff(float side, float secs)
{
    L.rx_side = side;
    if (!huffing()) L.huff_until = lv_tick_get() + HUFF_S * 1000;
    rx_start(RX_HUFF, secs);
}

static void greet(void)
{
    L.play = 0;
    L.huff_until = 0;
    rx_start(RX_WAVE, RX_WAVE_S);
}

static void mem_tick(void)
{
    mem_decay();
    if (L.huff_until && !huffing()) L.huff_until = 0;
    /* back after a long spell: LVGL's inactivity clock dropped (only presses count as activity) */
    const uint32_t idle = lv_display_get_inactive_time(NULL), prev = L.idle_prev;
    L.idle_prev = idle;                                  /* first: greet() draws a frame, which ticks again */
    if (prev >= L.greet_ms && idle < prev && L.mood != MOOD_SLEEP && L.air_tier == 0) greet();
}

/* ================================================================ touch: gestures
 * tap: giggle, 3 taps: tickle, long press: pet, drag: bend + spring back. The hit object
 * covers the flower only and doesn't chain scrolls. */
static void rx_start(rx_t rx, float secs)
{
    L.rx = rx;
    L.rx_t0 = lv_tick_get();
    L.rx_end = secs > 0 ? L.rx_t0 + (uint32_t)(secs * 1000) : 0;
    LV_LOG_USER("buddy act %d, play x10 %d", (int)rx, (int)(L.play * 10));
    frame();
}

static void on_tap(float side)
{
    const uint32_t now = lv_tick_get();
    L.tap_t[0] = L.tap_t[1]; L.tap_t[1] = L.tap_t[2]; L.tap_t[2] = now;
    if (huffing()) {                                     /* sulking: just turns away again */
        if (L.rx != RX_HUFF) huff(side, RX_HUFF_S * 0.6f);
        return;
    }
    if (L.mood == MOOD_SLEEP) {                          /* repeated pokes don't restart the yawn... */
        if (L.rx == RX_WAKE) return;
        mem_add(2.5f);                                   /* ...but waking it up again and again annoys it */
        if (L.play >= PLAY_HUFF) huff(side, RX_HUFF_S);
        else rx_start(RX_WAKE, RX_WAKE_S);
        return;
    }
    const bool tickle = L.mood != MOOD_STORM && (L.rx == RX_TICKLE || (L.tap_t[0] && now - L.tap_t[0] <= TICKLE_TAPS_MS));
    mem_add(tickle ? 0.6f : L.mood == MOOD_STORM ? 0.5f : 1);
    if (L.play >= PLAY_HUFF) huff(side, RX_HUFF_S);
    else if (L.play >= PLAY_TIRED) { if (L.rx != RX_TIRED) rx_start(RX_TIRED, RX_TIRED_S); }
    else if (tickle) rx_start(RX_TICKLE, RX_TICKLE_S);  /* tapping on keeps it laughing */
    else rx_start(L.mood == MOOD_STORM ? RX_BRAVE : RX_GIGGLE, L.mood == MOOD_STORM ? RX_BRAVE_S : RX_GIGGLE_S);
}

static void on_touch(lv_event_t *e)
{
    const lv_event_code_t c = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_active();
    if (L.paused || !in) return;
    if (L.air_tier > 0) { L.g = G_IDLE; return; }       /* bad air: it doesn't play */
    lv_point_t pt;
    lv_indev_get_point(in, &pt);
    lv_area_t co;
    lv_obj_get_coords(L.stage, &co);
    const float side = pt.x < co.x1 + BUDDY_X + BUDDY_PX / 2 ? -1.0f : 1.0f;

    if (c == LV_EVENT_PRESSED) {
        if (L.idle_prev >= L.greet_ms && L.mood != MOOD_SLEEP) {   /* the first touch in a long while */
            L.idle_prev = 0;
            L.g = G_IDLE;                                /* this touch is the hello; the rest of it is ignored */
            greet();
            return;
        }
        L.g = G_PRESS;
        L.p0 = pt;
        L.g_t0 = lv_tick_get();
    } else if (c == LV_EVENT_PRESSING) {
        int32_t dx = pt.x - L.p0.x, dy = pt.y - L.p0.y;
        if (L.g == G_PRESS && (LV_ABS(dx) > DRAG_START_PX || LV_ABS(dy) > DRAG_START_PX)) {
            L.g = G_DRAG;
            L.rx = RX_NONE;
        } else if (L.g == G_PRESS && lv_tick_elaps(L.g_t0) >= LONG_PRESS_MS) {
            mem_decay();
            L.g = G_PET;                                 /* soothes from here on (mem_decay) */
            L.rx_side = side;
            if (huffing()) {                             /* a pet makes up for it */
                L.huff_until = 0;
                L.play = fminf(L.play, PLAY_TIRED - 2);
            }
            rx_start(RX_PET, 0);                         /* until the finger lifts */
        }
        if (L.g == G_DRAG) L.drag_dx = (float)dx;
        if (L.g == G_PET && L.rx == RX_PET) L.rx_side += (side - L.rx_side) * 0.2f;
    } else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) {
        gesture_t g = L.g;
        if (g == G_PET) mem_decay();                     /* count the soothing up to now */
        L.g = G_IDLE;
        if (g == G_PRESS) on_tap(side);
        else if (g == G_DRAG) {
            L.drag_dx = 0;
            mem_add(1.5f);
            if (huffing() || L.play >= PLAY_HUFF) huff(side, RX_HUFF_S);
            else if (L.play >= PLAY_TIRED) rx_start(RX_TIRED, RX_TIRED_S);
            else if (L.mood != MOOD_SLEEP) rx_start(RX_BOING, RX_BOING_S);
        } else if (g == G_PET && L.rx == RX_PET) {
            const uint32_t now = lv_tick_get();
            L.rx_end = now + (uint32_t)(RX_PET_OUT_S * 1000);
            if (!L.fond_until || (int32_t)(L.fond_until - now) <= 0) L.fond_since = now + (uint32_t)(RX_PET_OUT_S * 1000);
            L.fond_until = now + FOND_S * 1000;
        }
    }
}

/* the flower's shape in buddy units (240 box): the head, the stalk with its leaves, the pot */
static void on_hit_test(lv_event_t *e)
{
    lv_hit_test_info_t *h = lv_event_get_hit_test_info(e);
    lv_area_t co;
    lv_obj_get_coords(L.stage, &co);
    const float u = ((float)h->point->x - co.x1 - BUDDY_X) / K, v = ((float)h->point->y - co.y1 - BUDDY_Y) / K;
    const float pad = 14 / K;                             /* a finger is bigger than a pixel */
    const float hx = u - 120, hy = v - 96, hr = 74 + pad;
    bool in = hx * hx + hy * hy <= hr * hr                                 /* head + petals */
           || (u >= 62 - pad && u <= 178 + pad && v >= 130 && v <= 240 + pad);   /* leaves, stalk, pot */
    h->res = h->res && in;
}

void ui_life_create(lv_obj_t *card, lv_obj_t *icon)
{
    memset(&L, 0, sizeof(L));
    L.card = card;
    L.icon = icon;
    L.mood = MOOD_COUNT;
    L.theme = SKY_COUNT;

    L.sky = ui_box(card, 0, 0, CARD_W, CARD_H);
    lv_obj_add_event_cb(L.sky, sky_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_move_to_index(L.sky, 0);
    L.stage = ui_box(card, STAGE_X, 0, STAGE_W, STAGE_H);
    lv_obj_add_event_cb(L.stage, stage_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_move_to_index(L.stage, 1);
    if (!L.head_cv) {                                    /* the heads' canvas: hidden, only its layer is used */
        L.head_cv = lv_canvas_create(card);
        lv_obj_set_hidden(L.head_cv, true);
        lv_obj_set_clickable(L.head_cv, false);
        L.head_park = sprite_new(1, 1);
        if (L.head_park) lv_canvas_set_draw_buf(L.head_cv, L.head_park);
    }

    /* the buddy's own touch target, on top of everything in the card */
    L.hit = ui_box(card, STAGE_X + BUDDY_X - 20, 0, BUDDY_PX + 40, CARD_H);
    lv_obj_set_clickable(L.hit, true);
    lv_obj_set_adv_hittest(L.hit, true);
    lv_obj_set_scroll_chain(L.hit, false);                /* both axes: drags stay with the buddy */
    lv_obj_add_event_cb(L.hit, on_hit_test, LV_EVENT_HIT_TEST, NULL);
    lv_obj_add_event_cb(L.hit, on_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(L.hit, on_touch, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(L.hit, on_touch, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(L.hit, on_touch, LV_EVENT_PRESS_LOST, NULL);

    L.bolt = bolt_sprite();
    L.fog = fog_sprite();
    L.leaf[0] = leaf_sprite(0x8BD46B);
    L.leaf[1] = leaf_sprite(0xC7E35B);

    const char *ft = ui_env("UI_T");                      /* debug: UI_T=<seconds> freezes the animation clock */
    if (ft && *ft) { L.fixed_t = true; L.t_fixed = (float)atof(ft); }
    L.t0 = lv_tick_get();
    L.mem_t = L.t0;
    const char *gs = ui_env("UI_GREET_S");                /* debug: a shorter idle spell before the wave */
    L.greet_ms = (gs && atoi(gs) > 0 ? (uint32_t)atoi(gs) : GREET_IDLE_S) * 1000u;
    L.idle_prev = 0;                                     /* no greeting for the boot itself */
    L.timer = lv_timer_create(timer_cb, 1000 / FPS, NULL);
}

static void life_set(ui_mood_t mood, sky_theme_t theme, float wind, float wdir, float sun);

void ui_life_set(ui_mood_t mood, sky_theme_t theme, float wind, float wdir, float sun)
{
    const char *fm = ui_env("SIM_MOOD");                 /* debug: SIM_MOOD=<mood> forces the buddy's mood */
    if (fm && ui_mood_from_name(fm) < MOOD_COUNT) mood = ui_mood_from_name(fm);
    if (L.visit) {                                       /* Home's weather waits for its buddy */
        L.home.mood = mood; L.home.theme = theme; L.home.wind = wind; L.home.wdir = wdir; L.home.sun = sun;
        L.home.set = true;
        return;
    }
    life_set(mood, theme, wind, wdir, sun);
}

static void life_set(ui_mood_t mood, sky_theme_t theme, float wind, float wdir, float sun)
{
    L.sun = sun;
    float dir = sinf((wdir + 180) * (float)M_PI / 180) >= 0 ? 1.0f : -1.0f, v = 8 + wind * 0.6f;
    bool rebuild = mood != L.mood || theme != L.theme || dir != L.dir;
    L.dir = dir;
    L.v = v;
    L.wind = wind;
    L.wdir = wdir;
    if (!rebuild) return;
    L.mood = mood;
    L.theme = theme;
    s_seed = 12345;
    L.has_deck = card_sky(theme, mood, &L.deck, &L.precip);
    /* under a deck, precipitation comes from the clouds; no stars behind overcast */
    fx_t fx = MOODS[mood].fx;
    if (L.has_deck && (fx == FX_RAIN || fx == FX_STORM || fx == FX_SNOW || fx == FX_STARS)) fx = FX_NONE;
    build_fx(fx);
    build_clouds();
    if (L.sky) lv_obj_invalidate(L.sky);                 /* birds / star of the old mood may be mid-flight */
    LV_LOG_USER("buddy %s, card sky %s", ui_mood_name(mood), L.has_deck ? "clouds" : "open");
    L.dirty = true;
    frame();
}

static void life_set_air(int tier, uint32_t rgb);

void ui_life_set_air(int tier, uint32_t rgb)
{
    if (L.visit) { L.home.air = tier; L.home.air_rgb = rgb; return; }
    life_set_air(tier, rgb);
}

static void life_set_air(int tier, uint32_t rgb)
{
    tier = tier < 0 ? 0 : tier > 2 ? 2 : tier;
    if (tier > 0) {
        if (L.air_tier == 0) {                           /* the air turned: any play stops */
            L.g = G_IDLE;
            L.rx = RX_NONE;
            L.drag_dx = 0;
            L.huff_until = L.fond_until = 0;
            if (L.fixed_t) L.air_k = 1;                  /* deterministic snapshots */
        }
        L.air_shown = tier;
        L.air_rgb = rgb;
    }
    if (tier != L.air_tier) { LV_LOG_USER("buddy indoor air tier %d", tier); L.dirty = true; }
    L.air_tier = tier;
}

void ui_life_set_wear(bool mask, bool shades)
{
    if (L.visit) { L.home.mask = mask; L.home.shades = shades; return; }
    if (mask != L.wear_mask || shades != L.wear_shades) LV_LOG_USER("buddy wears%s%s", mask ? " a mask" : "", shades ? " shades" : "");
    if (mask != L.wear_mask || shades != L.wear_shades) L.dirty = true;
    L.wear_mask = mask;
    L.wear_shades = shades;
}

void ui_life_pause(bool pause)
{
    if (L.visit) { L.home_paused = pause; return; }      /* Home's wish, granted on the way back */
    if (pause == L.paused || !L.timer) return;
    L.paused = pause;
    if (pause) {
        lv_timer_pause(L.timer);
        L.g = G_IDLE;                                    /* leaving the page ends any act */
        L.rx = RX_NONE;
        L.bend = L.bend_v = L.drag_dx = 0;
    } else {
        L.dirty = true;                                  /* back on screen: the pose of now */
        lv_timer_resume(L.timer);
    }
}

/* ================================================================ a visit
 * Home's set / set_air / pause calls during a visit are stored and applied on return. */
void ui_life_visit(lv_obj_t *host, int32_t x, int32_t y)
{
    if (!L.stage || (host != NULL) == L.visit) return;
    L.g = G_IDLE;
    L.rx = RX_NONE;
    L.bend = L.bend_v = L.drag_dx = 0;
    if (host) {
        L.home.mood = L.mood; L.home.theme = L.theme; L.home.wind = L.wind; L.home.wdir = L.wdir; L.home.sun = L.sun;
        L.home.air = L.air_tier; L.home.air_rgb = L.air_rgb;
        L.home.set = L.mood < MOOD_COUNT;                /* Home may not have told it a mood yet */
        L.home_paused = L.paused;
        L.home.mask = L.wear_mask; L.home.shades = L.wear_shades;
        L.wear_mask = L.wear_shades = false;                 /* a sunny welcome */
        life_set_air(0, 0);
        L.air_k = 0;
        L.air_shown = 0;
        life_set(MOOD_SUNNY, SKY_CLEAR_DAY, 0, 0, 0.5f);
        lv_obj_set_parent(L.stage, host);
        lv_obj_set_pos(L.stage, x, y);
        lv_obj_set_parent(L.hit, host);
        lv_obj_set_pos(L.hit, x + BUDDY_X - 20, y);
        ui_life_pause(false);
        L.visit = true;
        L.idle_prev = 0;
        rx_start(RX_WAVE, RX_WAVE_S);                    /* hello */
    } else {
        L.visit = false;
        lv_obj_set_parent(L.stage, L.card);
        lv_obj_set_pos(L.stage, STAGE_X, 0);
        lv_obj_move_to_index(L.stage, 1);
        lv_obj_set_parent(L.hit, L.card);
        lv_obj_set_pos(L.hit, STAGE_X + BUDDY_X - 20, 0);
        lv_obj_move_foreground(L.hit);
        if (L.home.set) life_set(L.home.mood, L.home.theme, L.home.wind, L.home.wdir, L.home.sun);
        life_set_air(L.home.air, L.home.air_rgb);
        L.wear_mask = L.home.mask;
        L.wear_shades = L.home.shades;
        L.dirty = true;
        if (L.home.air > 0) L.air_k = 1;                 /* it was already showing under setup */
        ui_life_pause(L.home_paused);
    }
}

/*
 * ui_sky.c  -  Procedural sky renderer
 */
#include "ui_sky.h"
#include <math.h>
#include <string.h>

#define MAX_STOPS  3
#define MAX_GLOWS  2
#define MAX_CLOUDS 2

typedef enum { TEX_NONE, TEX_STARS, TEX_STARS_FEW, TEX_FOG, TEX_HAZE } tex_t;

typedef struct { float cx, cy, r; uint32_t rgb; float k; } glow_t;
typedef struct { float x, base, w, k; int variant; } cloud_t;

typedef struct {
    const char *name;
    uint32_t stops[MAX_STOPS];
    glow_t   glows[MAX_GLOWS];
    uint8_t  n_glows;
    tex_t    tex;
    cloud_t  clouds[MAX_CLOUDS];
    uint8_t  n_clouds;
    uint32_t cloud_top, cloud_bottom;
} recipe_t;

static const recipe_t R[SKY_COUNT] = {
    [SKY_CLEAR_DAY]  = {"clear-day", {0x1C5CD6, 0x3D8AEB, 0x69AEF3}, {{1010, -70, 760, 0xFFE9B8, .55f}}, 1},
    [SKY_PARTLY_DAY] = {"partly-day", {0x2A63CF, 0x4F8FE6, 0x6FA6EC}, {{980, -60, 700, 0xFFF1CF, .38f}, {250, 820, 620, 0x9CC8F5, .35f}}, 2,
                        TEX_NONE, {{740, 84, 240, .62f, 0}, {352, 66, 160, .45f, 1}}, 2, 0xFFFFFF, 0xC9D3E2},
    [SKY_CLOUDY_DAY] = {"cloudy-day", {0x4A5F7C, 0x62789A, 0x7C90AC}, {{640, -120, 900, 0xC9D5E4, .28f}}, 1,
                        TEX_NONE, {{740, 86, 240, .42f, 2}, {350, 74, 170, .36f, 1}}, 2, 0xDCE3EC, 0x9FADC1},
    [SKY_RAIN_DAY]   = {"rain-day", {0x263F5E, 0x38557A, 0x4A6890}, {{640, -120, 900, 0x8FA9CC, .20f}}, 1},
    [SKY_STORM_DAY]  = {"storm-day", {0x1E1F35, 0x33345A, 0x4A476C}, {{260, -40, 620, 0xC7B8FF, .30f}}, 1},
    [SKY_FOG_DAY]    = {"fog-day", {0x5C6876, 0x717D8B, 0x86909C}, {{640, -100, 800, 0xDDE3EA, .25f}}, 1, TEX_FOG},
    [SKY_HAZE_DAY]   = {"haze-day", {0x5B534B, 0x72675B, 0x857868}, {{980, 40, 420, 0xFFCB8A, .30f}}, 1, TEX_HAZE},
    [SKY_SNOW_DAY]   = {"snow-day", {0x566D8C, 0x7088A8, 0x8BA2C0}, {{640, -120, 900, 0xE8F0FA, .30f}}, 1},
    [SKY_DAWN]       = {"dawn", {0x2C437F, 0x6A66A4, 0xC47C6C}, {{260, 860, 760, 0xFFB487, .55f}}, 1},
    [SKY_DUSK]       = {"dusk", {0x24346F, 0x654B8A, 0xBC6A55}, {{1040, 860, 760, 0xFF9F6B, .55f}}, 1},
    [SKY_CLEAR_NIGHT] = {"clear-night", {0x060B22, 0x0E1A40, 0x1B2C5A}, {{1040, 60, 420, 0xC9D4FF, .16f}}, 1, TEX_STARS},
    [SKY_PARTLY_NIGHT] = {"partly-night", {0x0B1430, 0x15234A, 0x22345E}, {{1040, 60, 420, 0xC9D4FF, .12f}, {250, 820, 620, 0x3A5590, .30f}}, 2,
                          TEX_STARS_FEW, {{740, 84, 240, .75f, 0}, {352, 66, 160, .6f, 1}}, 2, 0x56637F, 0x262F4C},
    [SKY_CLOUDY_NIGHT] = {"cloudy-night", {0x161C2B, 0x232B3D, 0x30394D}, {{640, -120, 900, 0x4A5670, .30f}}, 1,
                          TEX_NONE, {{740, 86, 240, .7f, 2}, {350, 74, 170, .6f, 1}}, 2, 0x444E66, 0x232A3B},
    [SKY_RAIN_NIGHT] = {"rain-night", {0x0C1626, 0x16233A, 0x20304A}, {{640, -120, 900, 0x34486A, .30f}}, 1},
    [SKY_DATA]       = {"data", {0x0A1124, 0x0E1834, 0x132042}, {{160, -160, 820, 0x24407A, .42f}, {1180, 900, 760, 0x2C2A66, .38f}}, 2},
};

const char *sky_name(sky_theme_t t) { return t < SKY_COUNT ? R[t].name : "?"; }

sky_theme_t sky_from_name(const char *name)
{
    for (int i = 0; name && i < SKY_COUNT; i++)
        if (!strcmp(name, R[i].name)) return (sky_theme_t)i;
    return SKY_COUNT;
}

/* ---------------------------------------------------------------- helpers */
typedef struct { float r, g, b; } rgbf_t;

static rgbf_t unpack(uint32_t c) { return (rgbf_t){(float)((c >> 16) & 0xFF), (float)((c >> 8) & 0xFF), (float)(c & 0xFF)}; }
static void mix(rgbf_t *a, rgbf_t c, float k) { a->r += (c.r - a->r) * k; a->g += (c.g - a->g) * k; a->b += (c.b - a->b) * k; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t s_rng;
static float rnd(void) { s_rng = s_rng * 1664525u + 1013904223u; return (float)(s_rng >> 8) / 16777216.0f; }
static float urnd(float a, float b) { return a + (b - a) * rnd(); }

/* stars: anti-aliased discs */
#define MAX_STARS 170
typedef struct { float x, y, r, a; } star_t;
static star_t s_stars[MAX_STARS];
static int s_nstars;

static void make_stars(int n, int h)
{
    s_rng = 3;
    s_nstars = n;
    for (int i = 0; i < n; i++) {
        star_t *s = &s_stars[i];
        s->x = urnd(0, 1280);
        s->y = powf(rnd(), 1.6f) * h * 0.7f;
        s->r = rnd() < 0.85f ? urnd(0.6f, 1.0f) : urnd(1.3f, 1.9f);
        s->a = urnd(0.35f, 0.95f);
    }
}

/* fog: five wavy bands, thicker toward the ground */
static float s_fog[5][3];
static void make_fog(void)
{
    s_rng = 4;
    for (int i = 0; i < 5; i++) { s_fog[i][0] = urnd(.008f, .02f); s_fog[i][1] = urnd(.002f, .006f); s_fog[i][2] = urnd(0, 6.28f); }
}
static float fog_at(float x, float y, int h)
{
    float f = 0;
    for (int i = 0; i < 5; i++) f += sinf(y * s_fog[i][0] + sinf(x * s_fog[i][1] + s_fog[i][2]) * 2.2f + s_fog[i][2]);
    f = powf(clampf((f / 5 + 0.25f) * 1.6f, 0, 1), 1.5f);
    return f * clampf(0.4f + y / h, 0, 1);
}

/* unit clouds: width 100, base y 0; puffs (x, y, r) smooth-unioned with a capsule base */
typedef struct { float x, y, r; } puff_t;
#define MAX_PUFFS 7
static const puff_t CLOUD_PUFFS[SKY_CLOUD_VARIANTS][MAX_PUFFS] = {
    {{16, -11, 11}, {30, -22, 15}, {47, -32, 19}, {64, -27, 16}, {78, -17, 12}, {89, -9, 8}, {40, -12, 12}},  /* tall centre */
    {{13, -9, 8}, {26, -18, 13}, {42, -24, 15}, {59, -33, 19}, {75, -25, 15}, {88, -12, 10}, {0, 0, 0}},     /* towers right */
    {{14, -10, 10}, {30, -23, 15}, {46, -19, 12}, {62, -28, 16}, {78, -19, 13}, {89, -9, 8}, {0, 0, 0}},     /* long, two humps */
};
#define CLOUD_BLEND 3.5f         /* smooth-union radius, units */
#define CLOUD_TOP   (-48.0f)     /* for the overall top-to-bottom tone */

static float smin(float a, float b, float k)
{
    float h = clampf(0.5f + 0.5f * (b - a) / k, 0, 1);
    return b + (a - b) * h - k * h * (1 - h);
}

static float cloud_cov(const cloud_t *c, float x, float y, float *shade)
{
    float s = c->w / 100.0f;
    return sky_cloud(c->variant, (x - c->x) / s, (y - c->base) / s, s, shade);
}

float sky_cloud(int variant, float u, float v, float s, float *shade)
{
    const puff_t *P = CLOUD_PUFFS[(unsigned)variant % SKY_CLOUD_VARIANTS];
    /* base capsule (12..88, -7) r 7: its bottom is the cloud's flat underside */
    float bx = clampf(u, 12, 88), d = sqrtf((u - bx) * (u - bx) + (v + 7) * (v + 7)) - 7;
    float wsum = 0, lobe = 0, best = 1e9f, rim_ny = 0;
    for (int i = 0; i < MAX_PUFFS && P[i].r > 0; i++) {
        float dx = u - P[i].x, dy = v - P[i].y, dist = sqrtf(dx * dx + dy * dy), di = dist - P[i].r;
        d = smin(d, di, CLOUD_BLEND);
        /* each puff is lit from above: its own top bright, its underside in shadow */
        float w = expf(-fmaxf(di, -P[i].r) / 4.0f);
        wsum += w;
        lobe += w * clampf(dy / P[i].r, -1, 1);
        if (di < best) { best = di; rim_ny = dist > 0 ? dy / dist : 0; }
    }
    if (shade) {
        float g = clampf((v - CLOUD_TOP) / -CLOUD_TOP, 0, 1);                 /* whole cloud: light top, darker base */
        float l = wsum > 0 ? (lobe / wsum + 1) / 2 : g;                       /* per puff */
        float rim = clampf(1 + d / 3.0f, 0, 1) * fmaxf(0, -rim_ny);          /* silver lining on upper edges */
        *shade = clampf(0.5f * g + 0.6f * l * l - 0.35f * rim, 0, 1);
    }
    const float edge = 1.8f + 0.5f * s;                                       /* px: a little softer when big */
    return clampf(0.5f - d * s / edge, 0, 1);
}

static const uint8_t BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

static inline uint16_t to565(rgbf_t c, int x, int y)
{
    float t = (BAYER4[y & 3][x & 3] + 0.5f) / 16.0f;
    int r = (int)(clampf(c.r, 0, 255) / 255.0f * 31 + t);
    int g = (int)(clampf(c.g, 0, 255) / 255.0f * 63 + t);
    int b = (int)(clampf(c.b, 0, 255) / 255.0f * 31 + t);
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* ---------------------------------------------------------------- render */
void sky_render(sky_theme_t t, lv_draw_buf_t *buf)
{
    if (t >= SKY_COUNT || !buf || buf->header.cf != LV_COLOR_FORMAT_RGB565) return;
    const recipe_t *rc = &R[t];
    const int w = buf->header.w, h = buf->header.h;
    const rgbf_t st[3] = {unpack(rc->stops[0]), unpack(rc->stops[1]), unpack(rc->stops[2])};

    if (rc->tex == TEX_STARS) make_stars(170, h);
    else if (rc->tex == TEX_STARS_FEW) make_stars(70, h);
    else s_nstars = 0;
    if (rc->tex == TEX_FOG || rc->tex == TEX_HAZE) make_fog();
    const rgbf_t fog_c = unpack(rc->tex == TEX_HAZE ? 0xD9C3A2 : 0xE6ECF2);
    const float fog_k = rc->tex == TEX_HAZE ? 0.20f : 0.22f;
    const rgbf_t star_c = unpack(0xFFF8E6);
    const rgbf_t ct = unpack(rc->cloud_top), cb = unpack(rc->cloud_bottom);

    for (int y = 0; y < h; y++) {
        uint16_t *row = (uint16_t *)(buf->data + (size_t)y * buf->header.stride);
        float fy = h > 1 ? (float)y / (h - 1) : 0;
        rgbf_t base = fy < 0.5f ? st[0] : st[1];
        mix(&base, fy < 0.5f ? st[1] : st[2], fy < 0.5f ? fy * 2 : fy * 2 - 1);

        const star_t *row_stars[MAX_STARS];
        int n_row = 0;
        for (int i = 0; i < s_nstars; i++)
            if (fabsf(y + 0.5f - s_stars[i].y) < 3) row_stars[n_row++] = &s_stars[i];

        for (int x = 0; x < w; x++) {
            rgbf_t c = base;
            for (int g = 0; g < rc->n_glows; g++) {
                const glow_t *gl = &rc->glows[g];
                float dx = x - gl->cx, dy = y - gl->cy, d = 1 - sqrtf(dx * dx + dy * dy) / gl->r;
                if (d > 0) mix(&c, unpack(gl->rgb), d * d * gl->k);
            }
            if (rc->tex == TEX_FOG || rc->tex == TEX_HAZE) mix(&c, fog_c, fog_at((float)x, (float)y, h) * fog_k);
            for (int i = 0; i < n_row; i++) {
                const star_t *s = row_stars[i];
                float dy2 = y + 0.5f - s->y;
                if (x + 0.5f < s->x - 3 || x + 0.5f > s->x + 3) continue;
                float dx2 = x + 0.5f - s->x, d = sqrtf(dx2 * dx2 + dy2 * dy2);
                float cov = clampf(s->r + 0.5f - d, 0, 1);
                if (cov > 0) mix(&c, star_c, cov * s->a);
            }
            for (int k = 0; k < rc->n_clouds; k++) {
                const cloud_t *cl = &rc->clouds[k];
                float y0 = cl->base - 0.53f * cl->w;
                if (y < y0 - 2 || y > cl->base + 2 || x < cl->x - 2 || x > cl->x + cl->w + 2) continue;
                float shade;
                float cov = cloud_cov(cl, x + 0.5f, y + 0.5f, &shade);
                if (cov <= 0) continue;
                rgbf_t col = ct;
                mix(&col, cb, shade);
                mix(&c, col, cov * cl->k);
            }
            row[x] = to565(c, x, y);
        }
    }
}

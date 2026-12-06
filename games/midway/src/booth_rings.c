/* booth_rings.c - RING TOSS.
 *
 * A felt table crowded with jewel-coloured glass bottles, seen from above.  The thing the child throws through
 * the frame is a chunky striped RING; every throw that is aimed at (or near) a bottle drops over its neck with
 * a glassy ting-ting-tick.  Rings stack (three per bottle).  When every bottle wears a ring the round is won,
 * the rings fly off and the next layout rises into place.
 *
 * Rounds (cycle of five, colour sets cycle of three):
 *   1  3x3 grid          2  eight around a tall golden JACKPOT bottle      3  a lazy-susan turntable
 *   4  staggered rows    5  three heights
 *
 * Everything lives in this file.  The ring is aimed with a capsule test (ray against the vertical axis of each
 * bottle), so a throw at any part of a bottle that is seen on screen rings it; near the edge of that capture
 * zone the ring "rims" (rocks on the cap) and then mostly drops on.  Throws that miss clatter off the bottles
 * and the felt, settle flat and fade.
 *
 * Painter's sort: settled rings are drawn with the same mesh as flying ones; because the sort is per triangle
 * on centroid depth and the ring is wider than the shoulder it sits on, no extra splitting was needed (checked
 * in close-up screenshots, also while the camera sways).  Table, skirt, backboard, turntable and the crate are
 * PG3D_BG pieces submitted back to front.
 */
#include "midway.h"
#include <string.h>
#include <math.h>
#include <stdint.h>

/* ------------------------------------------------------------------ geometry constants (booth space, cm) */
#define TABLE_HX     120.0f
#define TABLE_ZC    (-170.0f)
#define TABLE_HD      85.0f
#define TABLE_TOP     74.0f
#define TURN_H         3.4f
#define TURN_R        80.0f
#define BOARD_Z     (-262.0f)
#define RING_R        10.2f           /* major radius: outer diameter 26 cm */
#define RING_T         2.8f           /* tube radius (5.6 cm rope) */
#define LVL_DY         5.4f
#define BOT_TOP       44.7f           /* top of the crown cap of the unit bottle */
#define MAX_B          14
#define MAX_RINGS      24
#define MAX_SPARE       4
#define CRATE_X        78.0f

/* the bottle profile (radius, y) from the bottom up: rounded heel, slightly waisted body, an ogee shoulder whose swell
 * is what a ring comes to rest on, a long slim neck, a rolled lip and a crown cap.  The labelled variant has the same
 * outline plus four extra points that make crisp label edges (colours are baked per vertex). */
static const float k_prof[] = {
    4.8f, 0.0f,  6.4f, 1.6f,  6.9f, 4.5f,  6.6f, 14.0f,  6.9f, 23.0f,  8.0f, 25.8f,  8.7f, 27.8f,  8.0f, 30.4f,
    5.8f, 33.4f, 3.3f, 36.2f,  2.4f, 38.8f,  2.4f, 41.6f,  3.5f, 42.5f,  3.7f, 44.2f,  3.0f, 44.7f
};
#define PN 15
static const float k_prof_lab[] = {
    4.8f, 0.0f,  6.4f, 1.6f,  6.9f, 4.5f,  6.85f, 7.8f,  6.85f, 8.2f,  6.65f, 17.6f,  6.65f, 18.0f,  6.9f, 23.0f,  8.0f, 25.8f,  8.7f, 27.8f,
    8.0f, 30.4f, 5.8f, 33.4f,  3.3f, 36.2f,  2.4f, 38.8f,  2.4f, 41.6f,  3.5f, 42.5f,  3.7f, 44.2f,  3.0f, 44.7f
};
#define PNL 18
static const float k_prof_lo[] = { 6.5f, 0, 7.2f, 23, 8.7f, 27, 2.6f, 36, 2.4f, 44 };

/* ------------------------------------------------------------------ state */
enum { S_IN, S_PLAY, S_PRIZE, S_OUT };
enum { R_FREE, R_DROP, R_SET, R_RIM, R_SLIDE, R_LOOSE, R_LEAVE, R_FADE };

typedef struct {
    float ax, az;                 /* layout position relative to the table centre */
    float x, z;                   /* current booth position */
    float sxz, sy;
    int   col;
    bool  jack;
    float grow, kick;
    float rest_h;                 /* ring centre height above the base for level 0 */
} Bottle;

typedef struct {
    int      st, b, lvl, color;
    float    t, yaw, yr, tilt, tdir, scale, delay;
    PG_V3    p, v, from, off;
    uint32_t seq;
    int      snd;
    bool     ok;
} Ring;

typedef struct { uint32_t serial; int target; float yaw, yr; int hits; } BState;

static Bottle   g_bt[MAX_B];
static int      g_nb;
static Ring     g_rg[MAX_RINGS];
static BState   g_bs[MW_MAX_BALLS];
static uint32_t g_seq;
static int      g_round, g_state;
static float    g_st, g_clock, g_rot, g_spin, g_sp, g_base, g_idle, g_turn_k, g_in_t, g_out_t;
static bool     g_turn, g_active;
static PG_V3    g_spare_p[MAX_SPARE];

static PG_Mesh *g_bot[5], *g_jack, *g_bot_lo, *g_bot_prop;
static PG_Mesh *g_ring_hi, *g_ring_xs;
static PG_Mesh *g_trim_h, *g_trim_v, *g_box_a, *g_box_b, *g_box_c, *g_barrel;
static PG_Mesh *g_felt, *g_rim, *g_band, *g_board, *g_crate, *g_peg, *g_rail, *g_turn_top, *g_turn_side;
static PG_Tex   g_t_ring, g_t_felt, g_t_turn, g_t_glass, g_t_glass_lab, g_t_board;

static const uint8_t k_jewel[3][5][3] = {
    { { 36, 196, 110 }, { 255, 170, 40 }, { 50, 100, 240 }, { 226, 36, 62 }, { 90, 225, 225 } },
    { { 156, 70, 230 }, { 255, 120, 30 }, { 150, 224, 50 }, { 250, 90, 160 }, { 30, 170, 160 } },
    { { 170, 215, 255 }, { 255, 208, 60 }, { 240, 70, 40 }, { 40, 180, 130 }, { 120, 60, 200 } }
};
static const uint8_t k_cap[3][3] = { { 255, 200, 70 }, { 226, 226, 238 }, { 232, 142, 84 } };
static const uint8_t k_ringcol[4][3] = { { 236, 52, 46 }, { 48, 112, 240 }, { 255, 200, 30 }, { 50, 190, 90 } };

static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
static inline float back_out(float u) { u = clampf(u, 0, 1) - 1.0f; return 1.0f + u * u * (2.6f * u + 1.6f); }

/* ------------------------------------------------------------------ textures */
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }

static PG_Tex paint_ring(void)                                                    /* two-tone twisted rope with a gloss line */
{
    PG_Image *im = pg_img_new(64, 64, 0xFFFFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float q = (float)(x + 2 * y) / 16.0f;
            int strand = (int)floorf(q) & 1;
            float f = q - floorf(q);
            float w = sinf(PG_PI * f);                                              /* rounded strand, dark creases between */
            float tone = strand ? 0.62f : 1.0f;
            float v = (float)y / 64.0f;
            float band = expf(-powf((v - 0.22f) / 0.07f, 2.0f));
            float sh = 1.0f - 0.30f * sstep((v - 0.55f) / 0.35f);
            float c = (tone * (0.50f + 0.50f * powf(w, 0.6f)) * sh + 0.42f * band * (0.5f + 0.5f * w)) * 255.0f;
            uint8_t g = (uint8_t)clampf(c, 0, 255);
            im->px[y * 64 + x] = PG_ARGB(255, g, g, g);
        }
    return finish(im);
}

static float arc_v(const float *p, int n, int k)                                  /* v of profile point k as mw_mesh_lathe computes it */
{
    float acc = 0, at = 0;
    for (int i = 1; i < n; i++) {
        float dr = p[i * 2] - p[i * 2 - 2], dy = p[i * 2 + 1] - p[i * 2 - 1];
        acc += sqrtf(dr * dr + dy * dy);
        if (i == k) at = acc;
    }
    return k == 0 ? 0.0f : at / acc;
}

static PG_Tex paint_glass(bool label)                                             /* u around (0.5 = facing us), v up the profile */
{
    PG_Image *im = pg_img_new(64, 128, 0xFFFFFFFFu);
    float va = arc_v(k_prof_lab, PNL, 4), vb = arc_v(k_prof_lab, PNL, 5);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 127.0f;
            float g = 0.80f;
            if (v < 0.06f) g *= 0.84f;                                              /* thick glass at the heel */
            g += 0.15f * (expf(-powf((u - 0.25f) / 0.05f, 2.0f)) + expf(-powf((u - 0.75f) / 0.05f, 2.0f)));   /* rim light */
            float span = sstep((v - 0.08f) / 0.07f) * (1.0f - sstep((v - 0.80f) / 0.12f));
            g += 0.55f * expf(-powf((u - 0.31f) / 0.016f, 2.0f)) * span;            /* narrow bright streak */
            g += 0.24f * expf(-powf((u - 0.69f) / 0.04f, 2.0f)) * span;             /* softer second streak */
            uint8_t c8 = (uint8_t)clampf(g * 255.0f, 0, 255);
            uint32_t col = PG_ARGB(255, c8, c8, c8);
            if (label && v > va && v < vb) {
                float lv = (v - va) / (vb - va);
                float n = 0.96f + 0.04f * sinf((float)(x * 7 + y * 3));
                int r = (int)(246 * n), gg = (int)(236 * n), bb = (int)(206 * n);
                if (lv < 0.15f || lv > 0.85f) { r = 196; gg = 40; bb = 84; }
                else if ((lv > 0.16f && lv < 0.19f) || (lv > 0.81f && lv < 0.84f)) { r = 232; gg = 176; bb = 50; }
                col = PG_ARGB(255, r, gg, bb);
            }
            im->px[y * 64 + x] = col;
        }
    if (label) {                                                                    /* a gold star on the front of the label */
        float cy = (va + vb) * 0.5f * 128.0f, R = (vb - va) * 128.0f * 0.30f;
        pg_img_star(im, 32.0f, cy, R, R * 0.45f, 5, -PG_PI * 0.5f, 0xFFE8A82Cu);
        pg_img_star(im, 0.0f, cy, R, R * 0.45f, 5, -PG_PI * 0.5f, 0xFFE8A82Cu);
        pg_img_star(im, 64.0f, cy, R, R * 0.45f, 5, -PG_PI * 0.5f, 0xFFE8A82Cu);
    }
    return finish(im);
}

static PG_Tex paint_board(void)                                                   /* harlequin carnival panel */
{
    PG_Image *im = pg_img_new(128, 64, 0xFFFFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float sx = (float)x / 10.67f, sy = (float)y / 16.0f;
            int a = (int)floorf(sx + sy), b = (int)floorf(sx - sy + 16.0f);
            bool m = ((a + b) & 1) != 0;
            float fa = sx + sy - floorf(sx + sy), fb = sx - sy - floorf(sx - sy);
            float edge = fminf(fminf(fa, 1.0f - fa), fminf(fb, 1.0f - fb));
            uint32_t c = m ? 0xFFC0206Cu : 0xFFF6DC96u;
            float lum = 0.86f + 0.14f * (1.0f - (float)y / 63.0f);
            c = pg_argb_scale(c, lum);
            if (edge < 0.07f) c = 0xFFE0A030u;
            im->px[y * 128 + x] = c;
        }
    for (int i = 0; i < 6; i++) pg_img_star(im, 10.0f + 21.3f * (float)i, 32.0f, 4.0f, 1.8f, 5, -PG_PI * 0.5f, 0xFFFFF2B0u);
    return finish(im);
}

static PG_Tex paint_felt(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF17703fu);
    for (int k = -8; k < 10; k++) {                                               /* faint lozenge lattice */
        pg_img_line(im, (float)(k * 16 - 40), 0, (float)(k * 16 + 90), 128, 1.2f, 0xFF1D8148u);
        pg_img_line(im, (float)(k * 16 + 90), 0, (float)(k * 16 - 40), 128, 1.2f, 0xFF1D8148u);
    }
    pg_img_noise(im, 11, 9);
    for (int y = 0; y < 128; y++)                                                  /* a soft pool of light in the middle */
        for (int x = 0; x < 128; x++) {
            float dx = ((float)x - 64.0f) / 64.0f, dy = ((float)y - 64.0f) / 64.0f;
            float k = 1.0f + 0.34f * expf(-(dx * dx + dy * dy) * 2.6f);
            uint32_t c = im->px[y * 128 + x];
            int r = (int)(((c >> 16) & 255) * k), g = (int)(((c >> 8) & 255) * k), b = (int)((c & 255) * k);
            im->px[y * 128 + x] = PG_ARGB(255, r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
        }
    for (int i = 0; i < 4; i++) pg_img_star(im, 64.0f + (float)((i & 1) * 2 - 1) * 30.0f, 64.0f + (float)((i >> 1) * 2 - 1) * 30.0f, 6.0f, 2.6f, 5, 0.0f, 0xFF2A9356u);
    pg_img_frame(im, 0, 0, 128, 128, 9, 0xFF0C3A24u);                             /* painted border: deep green, gold, cream */
    pg_img_frame(im, 9, 9, 110, 110, 3, 0xFFE9B23Cu);
    pg_img_frame(im, 14, 14, 100, 100, 1, 0xFFF2E6B4u);
    for (int i = 0; i < 16; i++) {                                                /* gold studs along the border band */
        float p = 4.5f + (float)i * 8.0f;
        pg_img_disc(im, p, 4.5f, 1.7f, 0xFFE9B23Cu); pg_img_disc(im, p, 123.5f, 1.7f, 0xFFE9B23Cu);
        pg_img_disc(im, 4.5f, p, 1.7f, 0xFFE9B23Cu); pg_img_disc(im, 123.5f, p, 1.7f, 0xFFE9B23Cu);
    }
    return finish(im);
}

static PG_Tex paint_turn(void)                                                    /* polar: x = angle, y = radius (0 = rim) */
{
    PG_Image *im = pg_img_new(64, 64, 0xFFFFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            bool a = ((x / 4) & 1) == 0;
            uint32_t c = a ? 0xFFC0286Eu : 0xFFF2D58Cu;
            if (y < 7) c = ((x / 2) & 1) ? 0xFFE9B23Cu : 0xFFC98A24u;
            else if (y < 10) c = 0xFF4A1238u;
            else if (y > 54) c = a ? 0xFF8A1A52u : 0xFFD4B060u;
            else c = pg_argb_lerp(c, pg_argb_scale(c, 0.78f), (float)(y - 10) / 44.0f);
            im->px[y * 64 + x] = c;
        }
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Color mixw(const uint8_t *c, float shade, float white)
{
    float r = c[0] * shade, g = c[1] * shade, b = c[2] * shade;
    r += (255.0f - r) * white; g += (255.0f - g) * white; b += (255.0f - b) * white;
    return pg_rgb((uint8_t)clampf(r, 0, 255), (uint8_t)clampf(g, 0, 255), (uint8_t)clampf(b, 0, 255));
}

/* Colours are baked per vertex: a dark saturated body, a bright streak on the column of vertices that faces the key
 * light, a softer one opposite, rim light at the silhouette columns, a paler neck, a paper label, a metal crown. */
static PG_Mesh *bottle_mesh(const uint8_t *body, const uint8_t *cap, int segs, bool label, int variant)
{
    static const uint8_t paper[4][3] = { { 255, 250, 236 }, { 255, 228, 168 }, { 255, 208, 220 }, { 206, 244, 240 } };
    PG_Mesh *m = mw_mesh_lathe(label ? k_prof_lab : k_prof, label ? PNL : PN, segs, false, true);
    float y0 = label ? k_prof_lab[4 * 2 + 1] : 0, y1 = label ? k_prof_lab[5 * 2 + 1] : 0;
    int ks1 = (int)(0.31f * (float)segs + 0.5f), ks2 = (int)(0.69f * (float)segs + 0.5f);
    for (int i = 0; i < m->nv; i++) {
        float y = m->v[i].y;
        int k = (int)(m->v[i].u * (float)segs + 0.5f);
        if (y >= 42.4f) { float sh = 0.8f + 0.2f * (k == ks1 ? 1.0f : 0.0f); m->v[i].c = mixw(cap, sh, k == ks1 ? 0.3f : 0.0f); continue; }
        if (label && y > y0 - 0.01f && y < y1 + 0.01f) { m->v[i].c = mixw(paper[variant & 3], 0.95f, 0.0f); continue; }
        float shade = 0.70f + 0.30f * clampf(y / 24.0f, 0, 1);                      /* darker at the heel */
        float white = 0.30f * sstep((y - 31.0f) / 7.0f);                             /* thinner glass up the neck */
        if (k == segs / 4 || k == (3 * segs) / 4) white += 0.16f;
        if (k == ks1) white += 0.55f * (y > 3.0f ? 1.0f : 0.3f);
        if (k == ks2) white += 0.20f;
        m->v[i].c = mixw(body, shade, clampf(white, 0, 0.85f));
    }
    return m;
}

static PG_Mesh *stripe_band(float hx, float y0, float y1, float z, int n, PG_Color a, PG_Color b)
{
    PG_Vertex v[64]; uint16_t ix[96];
    int nv = 0, ni = 0;
    for (int i = 0; i < n; i++) {
        float x0 = -hx + 2 * hx * (float)i / (float)n, x1 = -hx + 2 * hx * (float)(i + 1) / (float)n;
        PG_Color c = (i & 1) ? b : a;
        PG_Vertex q[4] = {
            { x0, y0, z, 0, 0, 1, 0, 1, c }, { x1, y0, z, 0, 0, 1, 1, 1, c },
            { x1, y1, z, 0, 0, 1, 1, 0, c }, { x0, y1, z, 0, 0, 1, 0, 0, c } };
        for (int k = 0; k < 4; k++) v[nv + k] = q[k];
        ix[ni++] = (uint16_t)nv; ix[ni++] = (uint16_t)(nv + 1); ix[ni++] = (uint16_t)(nv + 2);
        ix[ni++] = (uint16_t)nv; ix[ni++] = (uint16_t)(nv + 2); ix[ni++] = (uint16_t)(nv + 3);
        nv += 4;
    }
    return pg_mesh_build(v, nv, ix, ni);
}

static bool col_label(int c) { return c != 1 && c != 4; }
static void make_bottles(int set, int segs)
{
    for (int c = 0; c < 5; c++) { pg_mesh_free(g_bot[c]); g_bot[c] = bottle_mesh(k_jewel[set][c], k_cap[set], segs, col_label(c), c); }
    static const uint8_t gold[3] = { 255, 196, 40 }, ruby[3] = { 230, 40, 60 };
    pg_mesh_free(g_jack);
    g_jack = bottle_mesh(gold, ruby, segs, true, 1);
}

/* ------------------------------------------------------------------ layouts */
typedef struct { float x, z, sxz, sy; bool jack; } Slot;

static float ring_rest_h(float sxz, float sy)
{
    float want = (RING_R - RING_T) / sxz;                  /* profile radius at which the hole of the ring stops */
    for (int k = PN - 1; k > 0; k--) {
        float r1 = k_prof[k * 2], y1 = k_prof[k * 2 + 1], r0 = k_prof[k * 2 - 2], y0 = k_prof[k * 2 - 1];
        if (r0 >= want && r1 < want) return (y1 + (y0 - y1) * (want - r1) / (r0 - r1)) * sy + RING_T;
    }
    return 26.5f * sy + RING_T;
}

static void build_round(int r)
{
    Slot s[MAX_B];
    int n = 0, L = r % 5;
    g_turn = false; g_spin = 0; g_sp = 50.0f;
    switch (L) {
    case 0:
        for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) s[n++] = (Slot){ -56.0f + 56.0f * (float)i, 56.0f - 56.0f * (float)j, 1.0f, 1.0f, false };
        g_sp = 56;
        break;
    case 1:
        s[n++] = (Slot){ 0, 0, 1.4f, 2.0f, true };
        for (int k = 0; k < 8; k++) {
            float a = (22.5f + 45.0f * (float)k) * PG_PI / 180.0f;
            s[n++] = (Slot){ 70.0f * sinf(a), 70.0f * cosf(a), 1.0f, 1.0f, false };
        }
        g_sp = 54;
        break;
    case 2: {
        g_turn = true; g_spin = ((r / 5) & 1) ? -0.2f : 0.2f; g_sp = 44;
        for (int k = 0; k < 4; k++) { float a = (45.0f + 90.0f * (float)k) * PG_PI / 180.0f; s[n++] = (Slot){ 34.0f * sinf(a), 34.0f * cosf(a), 1.0f, 1.0f, false }; }
        for (int k = 0; k < 6; k++) { float a = (30.0f + 60.0f * (float)k) * PG_PI / 180.0f; s[n++] = (Slot){ 66.0f * sinf(a), 66.0f * cosf(a), 1.0f, 1.0f, false }; }
        break;
    }
    case 3: {
        static const int cnt[3] = { 4, 3, 4 };
        for (int row = 0; row < 3; row++)
            for (int i = 0; i < cnt[row]; i++)
                s[n++] = (Slot){ ((float)i - (float)(cnt[row] - 1) * 0.5f) * 50.0f, 43.0f - 43.0f * (float)row, 1.0f, 1.0f, false };
        g_sp = 50;
        break;
    }
    default: {
        static const float hs[3] = { 0.78f, 1.0f, 1.32f };
        for (int row = 0; row < 3; row++)
            for (int i = 0; i < 4; i++)
                s[n++] = (Slot){ ((float)i - 1.5f) * 54.0f, 46.0f - 46.0f * (float)row, 0.96f, hs[row], false };
        g_sp = 46;
        break;
    }
    }
    g_nb = n;
    make_bottles(r % 3, n <= 9 ? 16 : n <= 10 ? 14 : 12);
    g_base = TABLE_TOP + (g_turn ? TURN_H : 0.0f);
    g_rot = 0;
    for (int i = 0; i < n; i++) {
        Bottle *b = &g_bt[i];
        memset(b, 0, sizeof *b);
        b->ax = s[i].x; b->az = s[i].z; b->sxz = s[i].sxz; b->sy = s[i].sy; b->jack = s[i].jack;
        b->col = (i * 2 + (i / 5)) % 5;
        b->rest_h = ring_rest_h(b->sxz, b->sy);
        b->x = b->ax; b->z = TABLE_ZC + b->az;
    }
    g_state = S_IN; g_st = 0; g_in_t = 0; g_idle = 0;
}

static void bottle_pos(const Bottle *b, float rot, float *x, float *z)
{
    float c = cosf(rot), s = sinf(rot);
    *x = b->ax * c + b->az * s;
    *z = TABLE_ZC + (-b->ax * s + b->az * c);
}

static float neck_y(const Bottle *b) { return g_base + BOT_TOP * b->sy; }
static float capture(const Bottle *b)
{
    float mul = 1.0f + clampf((g_idle - 40.0f) / 60.0f, 0, 1) * 0.3f;               /* a little kinder after a long while */
    return 0.45f * g_sp * mul * (b->jack ? 1.3f : 1.0f);
}
static bool takes_rings(const Bottle *b) { return (g_state == S_IN || g_state == S_PLAY) && b->grow > 0.9f; }

static int bottle_rings(int bi)
{
    int n = 0;
    for (int i = 0; i < MAX_RINGS; i++) if ((g_rg[i].st == R_DROP || g_rg[i].st == R_SET) && g_rg[i].b == bi) n++;
    return n;
}

/* ------------------------------------------------------------------ rings */
static Ring *ring_alloc(void)
{
    for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st == R_FREE) return &g_rg[i];
    static const int order[] = { R_LOOSE, R_FADE, R_LEAVE, R_SLIDE };
    for (int k = 0; k < 4; k++) {
        Ring *best = NULL;
        for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st == order[k] && (!best || g_rg[i].seq < best->seq)) best = &g_rg[i];
        if (best) return best;
    }
    return NULL;
}

static Ring *ring_new(int st, PG_V3 p, int color)
{
    Ring *r = ring_alloc();
    if (!r) return NULL;
    memset(r, 0, sizeof *r);
    r->st = st; r->p = p; r->color = color; r->scale = 1; r->b = -1; r->seq = ++g_seq;
    r->yaw = pg_rand_range(0, PG_TAU); r->tdir = pg_rand_range(0, PG_TAU);
    return r;
}

static void spawn_loose(float x, float z, float yaw, int color)
{
    Ring *r = ring_new(R_LOOSE, pg_v3(x, g_base + RING_T, z), color);
    if (r) r->yaw = yaw;
}

static void ring_ding(float step, float vol) { if (g_active) { pg_sfx_chime((int)step, vol); } }

static void ring_land(Ring *r)
{
    Bottle *b = &g_bt[r->b];
    r->st = R_SET; r->t = 0; r->snd = 0; r->tilt = 0.26f;
    b->kick = 1.0f; g_idle = 0;
    PG_V3 at = pg_v3(b->x, neck_y(b), b->z);
    if (g_active) {
        mw_snd_clink_glass(300.0f);
        ring_ding((float)(2 + r->lvl * 2), 0.45f);
        mw_cheer(at);
        if (b->jack) {
            mw_fx_confetti(at, 46);
            mw_fx_stars(at, 30, pg_rgb(255, 214, 90));
            mw_fx_ring(at, 60.0f, pg_rgb(255, 220, 120));
        } else mw_fx_ring(at, 26.0f, pg_rgb(k_jewel[g_round % 3][b->col][0], k_jewel[g_round % 3][b->col][1], k_jewel[g_round % 3][b->col][2]));
    }
}

static void ring_arrive(MwBall *b, int bi)
{
    Bottle *bt = &g_bt[bi];
    float ox = b->p.x - bt->x, oz = b->p.z - bt->z, e = sqrtf(ox * ox + oz * oz);
    int cnt = bottle_rings(bi);
    Ring *old = NULL;
    if (cnt >= 3)
        for (int i = 0; i < MAX_RINGS; i++)
            if ((g_rg[i].st == R_DROP || g_rg[i].st == R_SET) && g_rg[i].b == bi && (!old || g_rg[i].seq < old->seq)) old = &g_rg[i];
    if (old) { old->st = R_FADE; old->b = -1; old->t = 0; }
    Ring *r = ring_new(e < 4.5f ? R_DROP : R_RIM, b->p, b->color);
    if (!r) return;
    r->b = bi;
    if (cnt >= 3) {
        for (int i = 0; i < MAX_RINGS; i++)
            if ((g_rg[i].st == R_DROP || g_rg[i].st == R_SET) && g_rg[i].b == bi && &g_rg[i] != r && g_rg[i].lvl > 0) g_rg[i].lvl--;
        r->lvl = 2;
    } else r->lvl = cnt;
    r->from = b->p; r->yr = 16.0f;
    if (r->st == R_RIM) {
        float l = e > 0.01f ? e : 1.0f;
        r->off = pg_v3(e > 0.01f ? ox / l : 1.0f, 0, e > 0.01f ? oz / l : 0.0f);
        r->ok = pg_randf() < 0.8f;
        r->tdir = atan2f(r->off.z, r->off.x);
        r->p.y = neck_y(bt) + RING_T + 0.6f;
    }
    b->live = false;
}

static void ring_update(Ring *r)
{
    const float dt = PG_DT;
    r->t += dt;
    Bottle *bt = r->b >= 0 ? &g_bt[r->b] : NULL;
    switch (r->st) {
    case R_DROP: {
        const float T = 0.36f;
        float u = clampf(r->t / T, 0, 1);
        float ey = g_base + bt->rest_h + (float)r->lvl * LVL_DY;
        r->p.y = ey + (r->from.y - ey) * (1.0f - u * u);
        float k = sstep(u);
        r->p.x = r->from.x + (bt->x - r->from.x) * k;
        r->p.z = r->from.z + (bt->z - r->from.z) * k;
        r->yaw += r->yr * dt; r->yr = 16.0f * (1.0f - u) + 3.0f;
        r->tilt = 0.12f * (1.0f - u) * sinf(r->t * 25.0f);
        if (u >= 1.0f) ring_land(r);
        break;
    }
    case R_SET: {
        float ey = g_base + bt->rest_h + (float)r->lvl * LVL_DY;
        r->p.x = bt->x; r->p.z = bt->z;
        r->p.y += (ey - r->p.y) * clampf(dt * 14.0f, 0, 1);
        r->tilt = 0.26f * expf(-4.2f * r->t) * cosf(r->t * 20.0f);
        r->yaw += 3.5f * expf(-3.0f * r->t) * dt;
        if (r->snd == 0 && r->t >= 0.13f) { r->snd = 1; ring_ding((float)(5 + r->lvl), 0.3f); if (g_active) mw_snd_clink_glass(180.0f); }
        if (r->snd == 1 && r->t >= 0.27f) { r->snd = 2; if (g_active) mw_snd_clink_glass(90.0f); }
        break;
    }
    case R_RIM: {
        r->p.x = bt->x + r->off.x * 8.0f; r->p.z = bt->z + r->off.z * 8.0f;
        r->p.y = neck_y(bt) + RING_T + 0.6f + 0.5f * fabsf(sinf(r->t * 17.0f));
        r->tilt = 0.36f * expf(-1.6f * r->t) * (0.55f + 0.45f * cosf(r->t * 22.0f)) + 0.08f;
        r->yaw += 2.0f * dt;
        if (r->snd == 0 && r->t > 0.04f) { r->snd = 1; if (g_active) mw_snd_clink_glass(160.0f); }
        if (r->t >= 0.55f) {
            r->from = r->p; r->t = 0; r->snd = 0;
            if (r->ok) { r->st = R_DROP; r->yr = 8.0f; }
            else {
                r->st = R_SLIDE; r->b = -1;
                r->v = pg_v3(r->off.x * 70.0f, 20.0f, r->off.z * 70.0f);
            }
        }
        break;
    }
    case R_SLIDE: {
        r->v.y += MW_GRAVITY * dt;
        r->p = pg_v3_add(r->p, pg_v3_scale(r->v, dt));
        r->tilt *= 1.0f - 3.0f * dt;
        r->yaw += 6.0f * dt;
        float lo = g_base + RING_T;
        if (r->p.y < lo) {
            r->p.y = lo;
            if (r->v.y < -60.0f && g_active) mw_snd_soft(-r->v.y);
            r->v.y = -r->v.y * 0.3f;
            r->v.x *= 0.7f; r->v.z *= 0.7f;
            if (fabsf(r->v.y) < 25.0f) { r->v.y = 0; r->st = R_LOOSE; r->t = 0; r->tilt = 0; }
        }
        break;
    }
    case R_LOOSE:
        if (r->t > 3.6f) { r->scale = 1.0f - sstep((r->t - 3.6f) / 0.6f); if (r->t > 4.2f) r->st = R_FREE; }
        break;
    case R_LEAVE:
        if (r->t < r->delay) break;
        {
            float u = (r->t - r->delay) / 0.75f;
            r->p.y += (40.0f + 150.0f * u) * dt;
            r->yaw += 14.0f * dt;
            r->tilt = 0.25f * u;
            r->scale = 1.0f - sstep(u);
            if (u >= 1.0f) r->st = R_FREE;
        }
        break;
    case R_FADE:
        r->scale = 1.0f - r->t / 0.25f;
        r->yaw += 10.0f * dt;
        if (r->t >= 0.25f) r->st = R_FREE;
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ booth interface */
static void init(void)
{
    g_t_ring = paint_ring(); g_t_felt = paint_felt(); g_t_turn = paint_turn();
    g_t_glass = paint_glass(false); g_t_glass_lab = paint_glass(true); g_t_board = paint_board();
    g_bot_lo = mw_mesh_lathe(k_prof_lo, 5, 6, false, false);
    g_bot_prop = mw_mesh_lathe(k_prof_lo, 5, 8, false, true);
    g_ring_hi = pg_mesh_torus(RING_R, RING_T, 16, 8);
    g_ring_xs = pg_mesh_torus(RING_R, RING_T, 12, 6);
    g_felt = pg_mesh_floor(TABLE_HX - 4.0f, TABLE_HD - 4.0f, 4, 3);
    g_rim = pg_mesh_bevel_box(TABLE_HX + 2.0f, 2.0f, TABLE_HD + 2.0f, 0.9f);
    g_band = stripe_band(TABLE_HX + 2.0f, 58.0f, TABLE_TOP - 4.0f, TABLE_ZC + TABLE_HD + 1.5f, 14, pg_rgb(196, 36, 112), pg_rgb(240, 212, 140));
    g_board = pg_mesh_bevel_box(TABLE_HX + 2.0f, 40.0f, 3.0f, 1.4f);
    g_trim_h = pg_mesh_bevel_box(TABLE_HX + 6.0f, 2.6f, 4.4f, 1.0f);
    g_trim_v = pg_mesh_bevel_box(2.6f, 40.0f, 4.4f, 1.0f);
    g_box_a = pg_mesh_bevel_box(13.0f, 5.0f, 11.0f, 1.2f);
    g_box_b = pg_mesh_bevel_box(12.0f, 8.0f, 10.0f, 1.4f);
    g_box_c = pg_mesh_bevel_box(10.5f, 6.5f, 9.0f, 1.2f);
    { static const float bar[] = { 9.5f, 0.0f, 11.8f, 8.0f, 12.6f, 17.0f, 11.8f, 26.0f, 9.5f, 34.0f }; g_barrel = mw_mesh_lathe(bar, 5, 12, false, true); }
    g_crate = pg_mesh_bevel_box(15.0f, 7.0f, 10.0f, 1.4f);
    g_peg = pg_mesh_cylinder(1.1f, 5.0f, 6);
    g_rail = pg_mesh_bevel_box(2.0f, 6.0f, 64.0f, 0.9f);
    { static const float top[] = { TURN_R, TURN_H, 0.4f, TURN_H }; g_turn_top = mw_mesh_lathe(top, 2, 32, false, false); }
    { static const float side[] = { 81.0f, 0.2f, 82.4f, 1.8f, 80.6f, TURN_H }; g_turn_side = mw_mesh_lathe(side, 3, 20, false, false); }
    g_round = 0; memset(g_rg, 0, sizeof g_rg); memset(g_bs, 0, sizeof g_bs);
    build_round(g_round);
    for (int i = 0; i < g_nb; i++) { g_bt[i].grow = 1.0f; }
    g_state = S_PLAY;
    for (int i = 0; i < MAX_SPARE; i++) g_spare_p[i] = pg_v3(0, 0, 0);
}

static void shutdown(void)
{
    for (int c = 0; c < 5; c++) { pg_mesh_free(g_bot[c]); g_bot[c] = NULL; }
    pg_mesh_free(g_jack); g_jack = NULL; pg_mesh_free(g_bot_lo); pg_mesh_free(g_bot_prop);
    pg_mesh_free(g_ring_hi); pg_mesh_free(g_ring_xs);
    pg_mesh_free(g_trim_h); pg_mesh_free(g_trim_v); pg_mesh_free(g_box_a); pg_mesh_free(g_box_b); pg_mesh_free(g_box_c); pg_mesh_free(g_barrel);
    pg_mesh_free(g_felt); pg_mesh_free(g_rim); pg_mesh_free(g_band); pg_mesh_free(g_board);
    pg_mesh_free(g_crate); pg_mesh_free(g_peg); pg_mesh_free(g_rail); pg_mesh_free(g_turn_top); pg_mesh_free(g_turn_side);
}

static void enter(void) { g_idle = 0; }

static void update(bool active)
{
    g_active = active;
    g_clock += PG_DT;
    if (g_turn) g_rot += g_spin * PG_DT;
    g_turn_k += ((g_turn && g_state != S_OUT ? 1.0f : 0.0f) - g_turn_k) * clampf(PG_DT * 4.0f, 0, 1);
    if (!g_turn && g_turn_k < 0.01f) g_turn_k = 0;
    for (int i = 0; i < g_nb; i++) {
        Bottle *b = &g_bt[i];
        bottle_pos(b, g_rot, &b->x, &b->z);
        if (g_state == S_IN) b->grow = back_out((g_in_t - 0.12f * (float)i - (g_turn ? 0.35f : 0.0f)) / 0.55f);
        else if (g_state == S_OUT) b->grow = 1.0f - sstep((g_out_t - 0.55f - 0.05f * (float)i) / 0.35f);
        else b->grow = 1.0f;
        if (b->grow < 0) b->grow = 0;
        b->kick *= 1.0f - 4.2f * PG_DT;
    }
    for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st != R_FREE) ring_update(&g_rg[i]);

    switch (g_state) {
    case S_IN:
        g_in_t += PG_DT;
        if (g_in_t > 0.12f * (float)g_nb + 0.9f) g_state = S_PLAY;
        break;
    case S_PLAY: {
        if (active) g_idle += PG_DT;
        bool all = g_nb > 0;
        for (int i = 0; i < g_nb; i++) {
            int landed = 0;
            for (int k = 0; k < MAX_RINGS; k++) if (g_rg[k].st == R_SET && g_rg[k].b == i && g_rg[k].t > 0.1f) landed++;
            if (!landed) { all = false; break; }
        }
        if (all && active) {
            mw_prize(pg_v3(0, g_base + 80.0f, TABLE_ZC));
            g_state = S_PRIZE; g_st = 0;
        }
        break;
    }
    case S_PRIZE:
        g_st += PG_DT;
        if (g_st > 0.4f && !mw_prize_busy()) {
            g_state = S_OUT; g_out_t = 0;
            int k = 0;
            for (int i = 0; i < MAX_RINGS; i++) {
                Ring *r = &g_rg[i];
                if (r->st == R_FREE) continue;
                r->st = R_LEAVE; r->b = -1; r->t = 0; r->delay = 0.05f * (float)(k++ % 12);
            }
        }
        break;
    case S_OUT:
        g_out_t += PG_DT;
        if (g_out_t > 0.55f + 0.05f * (float)g_nb + 0.5f) {
            for (int i = 0; i < MAX_RINGS; i++) g_rg[i].st = R_FREE;
            g_round++;
            build_round(g_round);
        }
        break;
    }
}

/* the classification and collisions of one thrown ring, per substep */
static void ball(MwBall *b, float dt)
{
    if (!b->live || b->held) return;
    int idx = (int)(b - mw_balls());
    BState *bs = &g_bs[idx];
    if (b->user != bs || bs->serial != b->serial) {
        bs->serial = b->serial; bs->target = -1; bs->yaw = b->spin.y; bs->yr = (b->serial & 1u) ? 14.0f : -14.0f; bs->hits = 0;
        b->user = bs;
        for (int i = 0; i < g_nb; i++) {
            Bottle *bt = &g_bt[i];
            if (!takes_rings(bt)) continue;
            float dx = b->aim.x - bt->x, dz = b->aim.z - bt->z;
            if (dx * dx + dz * dz < 15.0f * 15.0f && fabsf(b->aim.y - (neck_y(bt) + 10.0f)) < 2.5f) { bs->target = i; break; }
        }
    }
    bs->yaw += bs->yr * dt;
    if (b->hits != bs->hits) { bs->hits = b->hits; bs->yr *= 0.55f; }

    if (bs->target >= 0) {
        Bottle *bt = &g_bt[bs->target];
        PG_V3 d = pg_v3_sub(b->p, b->aim);
        if (b->hits == 0 && takes_rings(bt) && (pg_v3_dot(d, d) < 6.0f * 6.0f || (b->v.y < 0 && b->p.y <= b->aim.y))) {
            ring_arrive(b, bs->target);
            if (!b->live) return;
        }
        if (b->hits == 0) return;                              /* on its way to the neck: nothing else is in the path */
    }

    for (int i = 0; i < g_nb; i++) {
        Bottle *bt = &g_bt[i];
        if (bt->grow < 0.4f) continue;
        PG_V3 imp;
        PG_V3 c0 = pg_v3(bt->x, g_base + 12.0f * bt->sy, bt->z), c1 = pg_v3(bt->x, g_base + 29.0f * bt->sy, bt->z);
        if (mw_ball_vs_sphere(b, c0, 8.0f * bt->sxz, 0.5f, &imp) || mw_ball_vs_sphere(b, c1, 7.5f * bt->sxz, 0.5f, &imp)) {
            float sp = pg_v3_len(imp);
            if (sp > 50.0f) mw_snd_clink_glass(sp);
            bt->kick = fmaxf(bt->kick, clampf(sp / 500.0f, 0.2f, 0.6f));
        }
    }
    {
        PG_V3 imp;
        if (mw_ball_vs_box(b, pg_v3(-TABLE_HX, 0, TABLE_ZC - TABLE_HD), pg_v3(TABLE_HX, g_base, TABLE_ZC + TABLE_HD), 0.34f, &imp)) {
            float sp = pg_v3_len(imp);
            if (sp > 60.0f) mw_snd_soft(sp);
            if (sp > 100.0f) { b->v.x *= 0.6f; b->v.z *= 0.6f; }        /* a ring does not skate across felt */
        }
        mw_ball_vs_box(b, pg_v3(-TABLE_HX - 2, 0, BOARD_Z - 3.5f), pg_v3(TABLE_HX + 2, TABLE_TOP + 82.0f, BOARD_Z + 3.5f), 0.3f, NULL);
    }
    bool on = fabsf(b->p.x) < TABLE_HX && fabsf(b->p.z - TABLE_ZC) < TABLE_HD && fabsf(b->p.y - b->r - g_base) < 0.9f;
    if (on) {
        float k = expf(-6.0f * dt);
        b->v.x *= k; b->v.z *= k;
        bs->yr *= expf(-2.0f * dt);
        if (b->v.x * b->v.x + b->v.z * b->v.z < 900.0f && fabsf(b->v.y) < 45.0f) {
            spawn_loose(b->p.x, b->p.z, bs->yaw, b->color);
            b->live = false;
        }
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.y > -0.02f || (g_state != S_IN && g_state != S_PLAY)) return false;
    int best = -1; float bestn = 1.0f, bestd = 0; PG_V3 bestq = pg_v3(0, 0, 0);
    for (int i = 0; i < g_nb; i++) {
        Bottle *bt = &g_bt[i];
        if (!takes_rings(bt)) continue;
        PG_V3 a = pg_v3(bt->x, g_base + 8.0f * bt->sy, bt->z), v = pg_v3(0, (BOT_TOP - 8.0f) * bt->sy, 0), w = pg_v3_sub(ro, a);
        float C = pg_v3_dot(v, v), B = pg_v3_dot(rd, v), D = pg_v3_dot(rd, w), E = pg_v3_dot(v, w);
        float den = C - B * B;
        float s = den > 1e-6f ? (E - B * D) / den : 0.5f;
        s = clampf(s, 0, 1);
        float t = B * s - D; if (t < 0) t = 0;
        s = clampf((E + t * B) / C, 0, 1);
        PG_V3 q = pg_v3_add(a, pg_v3_scale(v, s)), pr = pg_v3_add(ro, pg_v3_scale(rd, t));
        float d = pg_v3_len(pg_v3_sub(q, pr)), n = d / capture(bt);
        if (n < bestn) { bestn = n; best = i; bestd = d; bestq = pr; }
    }
    if (best >= 0) {
        Bottle *bt = &g_bt[best];
        PG_V3 p0 = pg_v3_add(ro, pg_v3_scale(rd, 45.0f));
        PG_V3 tg = pg_v3(bt->x, neck_y(bt) + 10.0f, bt->z);
        float T = clampf(pg_v3_len(pg_v3_sub(tg, p0)) / 950.0f, 0.25f, 0.6f);
        float x, z;
        Bottle tmp = *bt;
        bottle_pos(&tmp, g_rot + g_spin * T, &x, &z);               /* where the bottle will be when the ring gets there */
        float ex = bestq.x - bt->x, ez = bestq.z - bt->z, l = sqrtf(ex * ex + ez * ez);
        float e = 0;
        if (bestn > 0.62f) e = 7.0f + 2.0f * clampf((bestn - 0.62f) / 0.38f, 0, 1);       /* the capture edge: the ring rims */
        if (l < 0.01f) { ex = 1; ez = 0; l = 1; }
        PG_V3 tp = pg_v3(x + ex / l * e, neck_y(bt) + 10.0f, z + ez / l * e);
        *hit = pg_v3_add(tp, pg_v3_scale(rd, MW_BALL_R * 0.5f));     /* the core aims MW_BALL_R*0.5 short of this point */
        (void)bestd;
        return true;
    }
    float t;
    if (!mw_ray_plane_y(ro, rd, g_base + 12.0f, &t)) return false;
    PG_V3 p = pg_v3_add(ro, pg_v3_scale(rd, t));
    if (fabsf(p.x) > TABLE_HX - 4.0f || fabsf(p.z - TABLE_ZC) > TABLE_HD - 4.0f) return false;
    *hit = p;
    return true;
}

static PG_V3 hint(void)
{
    int best = -1; float bd = 1e30f;
    for (int i = 0; i < g_nb; i++) {
        if (bottle_rings(i) > 0) continue;
        float d = g_bt[i].x * g_bt[i].x + (g_bt[i].z - TABLE_ZC) * (g_bt[i].z - TABLE_ZC);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return pg_v3(0, g_base + 50.0f, TABLE_ZC);
    return pg_v3(g_bt[best].x, neck_y(&g_bt[best]) + 10.0f, g_bt[best].z);
}

/* ------------------------------------------------------------------ drawing */
static PG_M4 ring_m(PG_V3 p, float yaw, float tilt, float tdir, float s)
{
    PG_M4 m = pg_m4_mul(pg_m4_rot_z(tilt * sinf(tdir)), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_scale(s, s, s)));
    m = pg_m4_mul(pg_m4_rot_x(tilt * cosf(tdir)), m);
    return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), m);
}

static void draw_ring(const PG_Mesh *m, PG_V3 p, float yaw, float tilt, float tdir, float s, int color)
{
    PG_M4 M = ring_m(p, yaw, tilt, tdir, s);
    const uint8_t *c = k_ringcol[color & 3];
    mw_mesh(m, g_t_ring, &M, pg_rgb(c[0], c[1], c[2]), 0);
}

static void draw_table(bool detailed)
{
    PG_M4 id;
    /* backboard (behind everything), then the table back to front */
    id = pg_m4_translate(0, TABLE_TOP + 40.0f, BOARD_Z);
    mw_mesh(g_board, g_t_board, &id, MW_WHITE, PG3D_BG);
    for (int k = 0; k < 2; k++) {                                                  /* gold frame */
        id = pg_m4_translate(0, TABLE_TOP + (k ? 82.0f : 1.0f), BOARD_Z + 0.6f);
        mw_mesh(g_trim_h, mw_tex(MW_TEX_PAINT), &id, pg_rgb(240, 184, 60), PG3D_BG);
        id = pg_m4_translate(k ? TABLE_HX + 2.0f : -TABLE_HX - 2.0f, TABLE_TOP + 41.0f, BOARD_Z + 0.6f);
        mw_mesh(g_trim_v, mw_tex(MW_TEX_PAINT), &id, pg_rgb(240, 184, 60), PG3D_BG);
    }
    id = pg_m4_identity();
    mw_mesh(g_band, mw_tex(MW_TEX_CANVAS), &id, MW_WHITE, PG3D_BG);
    id = pg_m4_translate(0, TABLE_TOP - 2.0f, TABLE_ZC);
    mw_mesh(g_rim, mw_tex(MW_TEX_PAINT), &id, pg_rgb(236, 178, 62), PG3D_BG);
    id = pg_m4_translate(0, TABLE_TOP + 0.1f, TABLE_ZC);
    mw_mesh(g_felt, g_t_felt, &id, MW_WHITE, PG3D_BG);
    if (g_turn_k > 0.02f) {
        float k = sstep(g_turn_k);
        PG_M4 m = pg_m4_mul(pg_m4_translate(0, TABLE_TOP, TABLE_ZC), pg_m4_mul(pg_m4_rot_y(g_rot), pg_m4_scale(k, 1.0f, k)));
        mw_mesh(g_turn_side, mw_tex(MW_TEX_PAINT), &m, pg_rgb(236, 178, 62), PG3D_BG);
        mw_mesh(g_turn_top, g_t_turn, &m, MW_WHITE, PG3D_BG);
    }
    (void)detailed;
}

static void draw_bottle(const Bottle *b, bool lo)
{
    float g = b->grow;
    if (g < 0.02f) return;
    float sq = 1.0f - 0.07f * b->kick * sinf(g_clock * 30.0f);
    float sy = b->sy * g * sq, sx = b->sxz * g * (2.0f - sq);
    PG_M4 m = pg_m4_mul(pg_m4_translate(b->x, g_base, b->z), pg_m4_scale(sx, sy, sx));
    int set = g_round % 3;
    if (lo) {
        const uint8_t *c = b->jack ? (const uint8_t[]){ 255, 196, 40 } : k_jewel[set][b->col];
        mw_mesh(g_bot_lo, mw_tex(MW_TEX_GLASS), &m, pg_rgb(c[0], c[1], c[2]), 0);
        return;
    }
    mw_mesh(b->jack ? g_jack : g_bot[b->col], (b->jack || col_label(b->col)) ? g_t_glass_lab : g_t_glass, &m, MW_WHITE, 0);
    float R = 8.5f * b->sxz * g;
    mw_shine(pg_v3(b->x, g_base + 14.0f * sy, b->z), R, 0.45f);
    mw_shine(pg_v3(b->x, g_base + 29.0f * sy, b->z), R * 0.8f, 0.35f + 0.12f * sinf(g_clock * 2.0f + b->ax));
    mw_shadow(b->x, g_base + 0.3f, b->z, (15.0f + 5.0f * (b->sy - 1.0f)) * b->sxz * g, 0.85f);
}

static void floor_prop(const PG_Mesh *m, PG_Tex tex, float x, float y, float z, float yaw, PG_Color tint, float shadow_r)
{
    PG_M4 M = pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_rot_y(yaw));
    mw_mesh(m, tex, &M, tint, 0);
    mw_shadow(x, 0.3f, z, shadow_r, 0.6f);
}

static void draw_dressing(void)
{
    /* spare rings on the counter, in a low crate */
    PG_M4 m = pg_m4_translate(CRATE_X, MW_COUNTER_Y + 5.0f, -19.0f);
    mw_mesh(g_box_a, mw_tex(MW_TEX_WOOD_DARK), &m, pg_rgb(255, 235, 215), PG3D_BG);
    for (int i = 0; i < 2; i++)
        draw_ring(g_ring_xs, pg_v3(CRATE_X + (i ? 3.0f : -3.0f), MW_COUNTER_Y + 10.0f + RING_T * 0.7f + (float)i * 3.0f, -19.0f + (i ? 1.0f : -1.0f)), 0.4f + (float)i, 0.05f, (float)i, 0.7f, i + 1);
    /* peg rails on the side walls, spare rings hanging and swaying a little */
    for (int side = 0; side < 2; side++) {
        float sx = side ? 158.0f : -158.0f, dir = side ? -1.0f : 1.0f;
        PG_M4 rm = pg_m4_translate(sx, 168.0f, -190.0f);
        mw_mesh(g_rail, mw_tex(MW_TEX_WOOD_DARK), &rm, pg_rgb(255, 230, 210), PG3D_BG);
        for (int i = 0; i < 2; i++) {
            float z = -190.0f + (float)(i * 2 - 1) * 24.0f;
            PG_M4 pm = pg_m4_mul(pg_m4_translate(sx + dir * 4.5f, 170.0f, z), pg_m4_rot_z(PG_PI * 0.5f));
            mw_mesh(g_peg, mw_tex(MW_TEX_WOOD), &pm, pg_rgb(236, 178, 62), PG3D_BG);
            float sw = 0.1f * sinf(g_clock * 1.3f + (float)(i + 3 * side));
            PG_M4 hm = pg_m4_mul(pg_m4_translate(sx + dir * 4.5f, 170.0f, z), pg_m4_mul(pg_m4_rot_x(sw), pg_m4_mul(pg_m4_translate(0, -RING_R - RING_T + 1.0f, 0), pg_m4_mul(pg_m4_rot_z(PG_PI * 0.5f), pg_m4_scale(0.85f, 0.85f, 0.85f)))));
            const uint8_t *c = k_ringcol[(i + side * 2) & 3];
            mw_mesh(g_ring_xs, g_t_ring, &hm, pg_rgb(c[0], c[1], c[2]), 0);
        }
    }
    /* floor props beside the table: a crate of spare bottles, ring boxes, a striped barrel */
    floor_prop(g_box_a, mw_tex(MW_TEX_WOOD_DARK), -141.0f, 5.0f, -192.0f, 0.1f, pg_rgb(255, 235, 215), 20.0f);
    for (int i = 0; i < 3; i++) {
        PG_M4 bm = pg_m4_mul(pg_m4_translate(-141.0f + (float)(i - 1) * 8.5f, 8.0f, -192.0f + (i & 1 ? 3.0f : -3.0f)), pg_m4_scale(0.72f, 0.72f, 0.72f));
        const uint8_t *c = k_jewel[g_round % 3][(i * 2 + 1) % 5];
        mw_mesh(g_bot_prop, g_t_glass, &bm, pg_rgb(c[0], c[1], c[2]), 0);
    }
    floor_prop(g_box_b, mw_tex(MW_TEX_PAINT), -142.0f, 8.0f, -236.0f, 0.0f, pg_rgb(196, 36, 112), 22.0f);
    floor_prop(g_box_c, mw_tex(MW_TEX_PAINT), -141.0f, 22.5f, -236.0f, 0.35f, pg_rgb(240, 184, 60), 0.0f);
    floor_prop(g_barrel, mw_tex(MW_TEX_STRIPES), 141.0f, 0.0f, -192.0f, 0.0f, pg_rgb(196, 36, 112), 24.0f);
    floor_prop(g_box_b, mw_tex(MW_TEX_PAINT), 142.0f, 8.0f, -236.0f, 0.0f, pg_rgb(240, 184, 60), 22.0f);
    floor_prop(g_box_c, mw_tex(MW_TEX_PAINT), 141.0f, 22.5f, -236.0f, -0.3f, pg_rgb(60, 150, 100), 0.0f);
}

static void draw(bool active)
{
    draw_table(active);
    if (!active) {
        int step = g_nb > 9 ? 4 : 99;
        for (int i = 0; i < g_nb; i++) if ((i % step) != 3) draw_bottle(&g_bt[i], true);
        return;
    }
    for (int i = 0; i < g_nb; i++) draw_bottle(&g_bt[i], false);
    for (int i = 0; i < MAX_RINGS; i++) {
        Ring *r = &g_rg[i];
        if (r->st == R_FREE || (r->st == R_LEAVE && r->t < r->delay && false)) continue;
        if (r->scale <= 0.02f) continue;
        draw_ring(g_ring_hi, r->p, r->yaw, r->tilt, r->tdir, r->scale, r->color);
        if (r->st == R_LOOSE || r->st == R_SLIDE) mw_shadow(r->p.x, g_base + 0.35f, r->p.z, 13.0f * r->scale, 0.5f);
        else if (r->st == R_LEAVE) mw_shadow(r->p.x, g_base + 0.35f, r->p.z, 14.0f * r->scale, 0.35f * r->scale);
    }
    /* the golden jackpot glows, and bottles that still wait glow after a long while */
    for (int i = 0; i < g_nb; i++) {
        Bottle *b = &g_bt[i];
        if (b->grow < 0.9f) continue;
        PG_V3 top = pg_v3(b->x, neck_y(b) + 6.0f, b->z);
        if (b->jack) {
            float k = 0.7f + 0.3f * sinf(g_clock * 2.4f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, 50.0f * k, 50.0f * k, 0, pg_rgba(255, 210, 90, (uint8_t)(100 * k)), PG3D_ADDITIVE);
        }
        if (g_state == S_PLAY && g_idle > 40.0f && bottle_rings(i) == 0) {
            float k = 0.5f + 0.5f * sinf(g_clock * 2.6f + (float)i);
            float fade = clampf((g_idle - 40.0f) / 4.0f, 0, 1);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, 48.0f, 48.0f, 0, pg_rgba(255, 236, 160, (uint8_t)((50 + 80 * k) * fade)), PG3D_ADDITIVE);
        }
    }
    for (int i = 0; i < 13; i++) {                                                 /* warm bulbs along the top of the panel */
        float bx = -TABLE_HX + 2.0f + (float)i * (2.0f * (TABLE_HX - 2.0f) / 12.0f);
        PG_V3 bp = pg_v3(bx, TABLE_TOP + 78.5f, BOARD_Z + 5.5f);
        float tw = 0.78f + 0.22f * sinf(g_clock * 3.0f - (float)i * 0.8f);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), bp, 26.0f, 26.0f, 0, pg_rgba(255, 190, 90, (uint8_t)(120 * tw)), PG3D_ADDITIVE);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), bp, 7.0f, 7.0f, 0, pg_rgba(255, 244, 200, (uint8_t)(255 * tw)), PG3D_ADDITIVE);
    }
    draw_dressing();
}

static void draw_ball(const MwBall *b)
{
    const BState *bs = (b->user && ((const BState *)b->user)->serial == b->serial) ? (const BState *)b->user : NULL;
    float yaw = bs ? bs->yaw : b->age * 14.0f;
    float amp = b->hits == 0 ? 1.0f : 0.5f / (1.0f + (float)b->hits);
    float s = b->r / MW_BALL_R;
    PG_V3 p = pg_v3(b->p.x, b->p.y - 4.0f * s, b->p.z);
    float tilt = amp * (0.17f + 0.07f * sinf(b->age * 9.0f));
    draw_ring(g_ring_hi, p, yaw, tilt, b->age * 7.0f + (float)b->serial, s, b->color);
    /* shadow on the table, the counter or the floor, whichever is below */
    float fy = -1;
    if (fabsf(p.x) < TABLE_HX && fabsf(p.z - TABLE_ZC) < TABLE_HD && p.y > g_base) fy = g_base;
    else if (p.z > -MW_COUNTER_D && p.z < 0 && p.y > MW_COUNTER_Y) fy = MW_COUNTER_Y;
    else if (p.z <= -MW_COUNTER_D) fy = 0.0f;
    if (fy >= 0) {
        float h = p.y - fy;
        mw_shadow(p.x, fy + 0.4f, p.z, 15.0f * s * (1.0f + h * 0.004f), 0.55f / (1.0f + h / 80.0f));
    }
}

const MwBooth mw_booth_rings = {
    "rings",
    { { 196, 36, 112, 255 }, { 242, 214, 140, 255 }, { 104, 40, 92, 255 }, { 150, 30, 90, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 190, 135 }, { 0, 80, -190 }, 48 }
};

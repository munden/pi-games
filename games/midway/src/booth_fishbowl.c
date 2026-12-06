/* booth_fishbowl.c - FISH BOWL TOSS.
 *
 * A big square tray (yellow base, blue wave-cut boards on three sides, black rails under every column) packed with
 * a 6 x 6 grid of round glass fish bowls with a little water in them.  A thrown ball becomes a small ping-pong
 * ball: it arrives over a bowl and then does what ping-pong balls do on glass:
 *   - about 65 % of throws plop straight into the bowl (splash, ripple, ting) and float there (a bowl holds 3),
 *   - the rest ping off the rim and hop from rim to rim (1..3 hops, a glass tink each, rising in pitch) and then
 *     usually drop into a bowl; now and then a ball on an outer bowl hops off the tray, bounces on the counter or
 *     the floor and is gone.
 * Each round some bowls hold a glowing GOLDFISH (halo ring on the rim).  The first ball that floats in such a
 * bowl makes the fish leap out in a happy arc and dive back (cheer).  All goldfish bowls done: prize.  Then the
 * floating balls pop out one after another, a little wave runs over the bowls and the next pattern lights up:
 * corners, a row, a diagonal, a cross, a big centre bowl, random, inner corners.  Twists: coloured water (tints
 * the splash), a frog on a rim that hops when a ball lands near it, the big centre bowl.  If no goldfish was
 * scored for 40 s, balls get gently steered toward the goldfish bowls.
 *
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

/* ------------------------------------------------------------------ layout */
#define NC        6
#define NR        6
#define NGRID    36
#define BIG      36                       /* the extra big centre bowl */
#define NBOWL    37
#define PITCH    30.5f
#define ZC     (-165.0f)
#define FLOOR_Y   68.0f                   /* tray floor */
#define BOWL_H    21.6f
#define RIM_Y   (FLOOR_Y + BOWL_H)        /* top of the rolled rim */
#define WATER_H   10.0f
#define X_SIDE    95.0f
#define Z_FRONT (ZC + 100.0f)
#define Z_BACK  (ZC - 100.0f)
#define BALL_R     4.5f
#define MAXPB     64

enum { ST_HOP, ST_FLOAT, ST_FALL, ST_POP };
enum { K_RIM, K_PLIP };
enum { P_PLAY, P_WIN, P_CLEAR, P_SET };

typedef struct {
    float x, z, sx, sy;
    bool  on, gold, done;
    int   nb, cap, tint, deco;
    float ph, wob, wobv;
    float halo, grow, lift_t, lift;
    float leap_t;                         /* < 0 swimming, else seconds since the leap began */
    float fish_a;
    float rip_t;                          /* ripple age, < 0 none */
    uint8_t rip_tint;
} Bowl;

typedef struct {
    bool     live;
    int      st, kind, bowl, slot, hops_left, hopn, extra, prev;
    PG_V3    p, a, b, v;
    float    t, dur, h, sc, pop_in, ph, life;
    bool     orange, force_drop;
} Pb;

static Bowl g_bowl[NBOWL];
static Pb   g_pb[MAXPB];

static PG_Mesh *g_near, *g_far, *g_water, *g_fish, *g_tail, *g_dorsal, *g_floor, *g_front, *g_panel_back, *g_panel_side, *g_bucket;
static PG_Tex t_floor, t_wave, t_front, t_glass, t_ball, t_fish, t_frog, t_ring, t_bowlspr, t_gold;

static float g_clock, g_since, g_pt, g_cd_tink, g_cd_plip, g_cd_misc;
static bool  g_active;
static int   g_round, g_phase;
static bool  g_frog_on;
static int   g_frog_bowl, g_frog_prev;
static float g_frog_t, g_frog_hop;        /* hop progress 0..1 while hopping, < 0 sitting */

static const PG_Color WATER[5] = { { 70, 150, 255, 255 }, { 80, 214, 140, 255 }, { 255, 120, 190, 255 }, { 255, 170, 60, 255 }, { 70, 220, 230, 255 } };

/* ------------------------------------------------------------------ helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rn(int x, int y, uint32_t s) { return (float)(hsh(x, y, s) & 0xFFFF) / 65535.0f; }
static inline uint32_t px3(float r, float g, float b)
{
    return PG_ARGB(255, (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
}
static inline uint32_t pxa(float a, float r, float g, float b)
{
    return PG_ARGB((uint32_t)clampf(a, 0, 255), (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
}
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static PG_Tex mirror(PG_Tex t) { PG_Tex m = { t.u1, t.v0, t.u0, t.v1 }; return m; }

static int bowl_row(int i) { return i / NC; }
static int bowl_col(int i) { return i % NC; }
static float rim_top(const Bowl *b) { return FLOOR_Y + b->lift + 21.6f * b->sy; }
static float water_y(const Bowl *b) { return FLOOR_Y + b->lift + WATER_H * b->sy; }

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_floor(void)           /* yellow base, a black rail under every bowl column */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float u = (float)x / 127.0f;
            float xw = -X_SIDE + 2 * X_SIDE * u;
            float best = 1e9f;
            for (int c = 0; c < NC; c++) best = fminf(best, fabsf(xw - ((float)c - 2.5f) * PITCH));
            float n = 0.94f + 0.12f * rn(x, y, 3);
            float r, g, b;
            if (best < 6.0f) {                                    /* the rail */
                float e = best / 6.0f;
                float k = 0.10f + 0.10f * e * e;
                r = 40 * k * 3; g = 42 * k * 3; b = 50 * k * 3;
                if (best > 5.0f) { r = 120; g = 124; b = 132; }  /* bright metal edge */
            } else if (best < 7.4f) { r = 60; g = 44; b = 8; }
            else {
                float k = 0.90f + 0.10f * sinf(y * 0.20f + x * 0.03f);
                r = 244 * k; g = 196 * k; b = 34 * k;
            }
            im->px[y * 128 + x] = px3(r * n, g * n, b * n);
        }
    return finish(im);
}

static PG_Tex paint_wave(void)            /* blue board with white cut-out waves */
{
    PG_Image *im = pg_img_new(128, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 128; x++) {
            float k = 0.78f + 0.30f * ((float)y / 31.0f);
            float r = 16 * k, g = 58 * k, b = 205 * k;
            float w = 0;
            for (int j = 0; j < 3; j++) {
                float yc = 5.0f + 10.5f * (float)j, xo = (float)j * 21.0f;
                float yw = yc + 2.6f * sinf(((float)x + xo) * 0.30f);
                float d = fabsf((float)y - yw);
                w = fmaxf(w, clampf(1.5f - d, 0, 1));
            }
            r += (245 - r) * w; g += (250 - g) * w; b += (255 - b) * w;
            float n = 0.97f + 0.05f * rn(x, y, 8);
            im->px[y * 128 + x] = px3(r * n, g * n, b * n);
        }
    return finish(im);
}

static PG_Tex paint_front(void)           /* yellow board, painted wave band and two bowl pictures */
{
    PG_Image *im = pg_img_new(128, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 128; x++) {
            float k = 0.96f - 0.20f * ((float)y / 31.0f);
            float n = 0.97f + 0.05f * rn(x, y, 12);
            im->px[y * 128 + x] = px3(248 * k * n, 200 * k * n, 36 * k * n);
        }
    uint32_t ink = PG_RGB24(0x1A1408);
    for (int x = 0; x < 128; x++) {                                         /* wave band */
        float yw = 22.0f + 2.2f * sinf((float)x * 0.45f);
        pg_img_disc(im, (float)x, yw, 1.5f, ink);
        pg_img_disc(im, (float)x, yw - 6.0f, 0.8f, ink);
    }
    for (int s = 0; s < 2; s++) {
        float cx = s ? 112.0f : 16.0f, cy = 12.0f;
        pg_img_ring(im, cx, cy, 8.5f, 1.8f, ink);
        pg_img_rect(im, (int)cx - 4, (int)cy - 10, 8, 2, ink);
        pg_img_disc(im, cx - 1.0f, cy + 1.0f, 3.2f, PG_RGB24(0xE87818));
        pg_img_disc(im, cx + 3.4f, cy + 1.0f, 2.0f, PG_RGB24(0xE87818));
    }
    for (int i = 0; i < 4; i++) {                                           /* bubbles / tossed balls */
        float cx = 40.0f + 15.0f * (float)i, cy = 9.0f + 3.0f * (float)(i & 1);
        pg_img_ring(im, cx, cy, 3.0f, 1.2f, ink);
    }
    return finish(im);
}

static PG_Tex paint_glass(void)           /* near white; u = 0.5 faces the player, light from the left */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float base = 236.0f + 14.0f * sinf(v * 9.0f + u * 3.0f);
            float s1 = expf(-powf((u - 0.40f) / 0.035f, 2.0f)) * (0.35f + 0.65f * sstep(0.1f, 0.6f, v));
            float s2 = expf(-powf((u - 0.63f) / 0.018f, 2.0f)) * 0.55f;
            float s3 = expf(-powf((u - 0.47f) / 0.20f, 2.0f) - powf((v - 0.32f) / 0.05f, 2.0f)) * 0.45f;
            float edge = 0.78f + 0.22f * sinf(clampf(u, 0, 1) * PG_PI);
            float c = base * edge + 255.0f * clampf(s1 + s2 + s3, 0, 1) * 0.7f;
            float n = 0.99f + 0.02f * rn(x, y, 41);
            im->px[y * 64 + x] = px3(c * n * 0.96f, c * n, c * n * 1.0f);
        }
    return finish(im);
}

static PG_Tex paint_ball(void)            /* ping-pong ball with a highlight and a dark rim, white (tint it) */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float nx = ((float)x + 0.5f - 16.0f) / 15.0f, ny = ((float)y + 0.5f - 16.0f) / 15.0f;
            float d = sqrtf(nx * nx + ny * ny);
            float a = clampf((1.0f - d) * 9.0f, 0, 1);
            float lit = clampf(0.62f - nx * 0.30f - ny * 0.40f, 0.30f, 1.0f);
            float hl = expf(-(powf((nx + 0.38f) / 0.20f, 2.0f) + powf((ny + 0.40f) / 0.16f, 2.0f)));
            float rim = 1.0f - 0.35f * sstep(0.62f, 1.0f, d);
            float c = clampf((205.0f * lit + 60.0f) * rim + 150.0f * hl, 0, 255);
            if (a > 0) im->px[y * 32 + x] = pxa(a * 255.0f, c, c, c);
        }
    return finish(im);
}

static PG_Tex paint_fish(void)            /* a goldfish seen from the side, facing right */
{
    PG_Image *im = pg_img_new(64, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            float bx = (fx - 27.0f) / 18.0f, by = (fy - 16.0f) / 10.5f;
            float body = 1.0f - sqrtf(bx * bx + by * by);
            float tx = (fx - 46.0f) / 16.0f;                         /* tail fan */
            float tail = (fx > 40.0f && fx < 63.0f) ? fminf(1.0f - fabsf(fy - 16.0f) / (3.0f + 11.0f * clampf(tx + 0.4f, 0, 1.2f)), (63.0f - fx) / 4.0f) : -1.0f;
            float dors = (fx > 16.0f && fx < 36.0f) ? (fy < 9.0f ? fminf((9.0f - fy) / 2.0f, 1.0f - (fy - (4.0f + (fx - 16.0f) * 0.25f)) / 12.0f) : -1.0f) : -1.0f;
            float a = fmaxf(fmaxf(body, tail), dors * 0.8f);
            if (a <= 0) continue;
            float al = clampf(a * 6.0f, 0, 1);
            float k = 0.78f + 0.30f * clampf(0.5f - by * 0.5f, 0, 1);
            float r = 255 * k, g = 150 * k, b = 26 * k;
            if (body > 0 && by > 0.35f) { g += 40; b += 30; }          /* paler belly */
            if (tail > 0 && body <= 0) { r = 255; g = 120 + 30 * sinf(fy * 0.8f); b = 30; }
            float sc = 0.9f + 0.1f * sinf(fx * 1.6f + fy * 0.9f);
            r *= sc; g *= sc;
            float ex = (fx - 38.5f) / 3.2f, ey = (fy - 13.2f) / 3.2f;
            float ed = ex * ex + ey * ey;
            if (ed < 1.0f) { r = g = b = 250; if (ed < 0.28f) r = g = b = 15; }
            im->px[y * 64 + x] = pxa(al * 255.0f, r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_frog(void)
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            float bx = (fx - 16.0f) / 13.5f, by = (fy - 19.0f) / 9.5f;
            float body = 1.0f - sqrtf(bx * bx + by * by);
            float e1 = 1.0f - sqrtf(powf((fx - 9.5f) / 4.8f, 2.0f) + powf((fy - 9.0f) / 4.8f, 2.0f));
            float e2 = 1.0f - sqrtf(powf((fx - 22.5f) / 4.8f, 2.0f) + powf((fy - 9.0f) / 4.8f, 2.0f));
            float a = fmaxf(body, fmaxf(e1, e2));
            if (a <= 0) continue;
            float al = clampf(a * 6.0f, 0, 1);
            float k = 0.70f + 0.40f * clampf(0.5f - by * 0.5f, 0, 1);
            float r = 70 * k, g = 188 * k, b = 64 * k;
            if (body > 0 && by > 0.2f) { r += 70; g += 36; b += 40; }
            if (body > 0 && rn(x, y, 5) > 0.93f) { r *= 0.7f; g *= 0.8f; }
            for (int e = 0; e < 2; e++) {
                float cx = e ? 22.5f : 9.5f;
                float d = sqrtf(powf((fx - cx) / 3.0f, 2.0f) + powf((fy - 9.0f) / 3.0f, 2.0f));
                if (d < 1.0f) { r = 255; g = 250; b = 200; if (d < 0.5f) r = g = b = 15; }
            }
            if (fabsf(fy - 22.5f) < 0.8f && fabsf(fx - 16.0f) < 7.0f) { r = 30; g = 80; b = 30; }   /* mouth */
            im->px[y * 32 + x] = pxa(al * 255.0f, r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_ring(void)            /* soft ring, white (additive halo and ripples) */
{
    PG_Image *im = pg_img_new(64, 64, 0x00FFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float nx = ((float)x + 0.5f - 32.0f) / 31.0f, ny = ((float)y + 0.5f - 32.0f) / 31.0f;
            float d = sqrtf(nx * nx + ny * ny);
            float a = expf(-powf((d - 0.80f) / 0.10f, 2.0f)) + 0.20f * expf(-powf((d - 0.62f) / 0.20f, 2.0f));
            a *= clampf((1.0f - d) * 10.0f, 0, 1);
            im->px[y * 64 + x] = pxa(255.0f * clampf(a, 0, 1), 255, 255, 255);
        }
    return finish(im);
}

static PG_Tex paint_bowlspr(void)         /* street version: a glass bowl as a sprite (tint it) */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float nx = ((float)x + 0.5f - 16.0f) / 14.0f, ny = ((float)y + 0.5f - 18.0f) / 12.5f;
            float body = 1.0f - sqrtf(nx * nx + ny * ny);
            float mx = nx / 0.62f, my = ((float)y + 0.5f - 6.5f) / 4.0f;
            float mouth = 1.0f - sqrtf(mx * mx + my * my);
            float a = fmaxf(body, mouth);
            if (a <= 0) continue;
            float al = clampf(a * 8.0f, 0, 1) * 0.92f;
            float lit = 0.70f + 0.30f * clampf(0.5f - nx * 0.4f - ny * 0.4f, 0, 1);
            float hl = expf(-(powf((nx + 0.45f) / 0.12f, 2.0f) + powf((ny + 0.10f) / 0.40f, 2.0f)));
            float c = clampf(200.0f * lit + 90.0f * hl, 0, 255);
            float r = c * 0.92f, g = c, b = c;
            if (mouth > 0 && mouth > body) { r = 120; g = 150; b = 170; if (mouth < 0.25f) r = g = b = 245; }
            else if (ny > -0.05f && ny < 0.9f && body > 0.05f) { r *= 0.80f; g *= 0.95f; b *= 1.0f; }
            im->px[y * 32 + x] = pxa(al * 255.0f, r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_gold(void)            /* goldfish skin, v along the body */
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float u = (float)x / 31.0f, v = (float)y / 31.0f;
            float sc = 0.5f + 0.5f * sinf(v * 40.0f + u * 14.0f);
            float k = 0.80f + 0.14f * sc + 0.14f * sinf(u * PG_PI);
            float hl = expf(-powf((u - 0.40f) / 0.07f, 2.0f)) * 0.5f;
            float r = 255 * k + 60 * hl, g = (150 + 40 * (1.0f - fabsf(u - 0.5f) * 2.0f)) * k + 70 * hl, b = 24 * k + 40 * hl;
            im->px[y * 32 + x] = px3(r, g, b);
        }
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_bowl(bool near_)
{
    static const float pn[] = {
        4.2f, 0.0f,  10.4f, 2.4f,  13.2f, 7.5f,  13.5f, 12.5f,  11.6f, 17.4f,  9.6f, 20.6f,
        8.7f, 21.7f,  7.7f, 21.0f,  10.6f, 16.6f,  12.6f, 12.2f,  11.9f, 6.6f,  9.4f, 2.9f,  0.01f, 2.0f };
    static const float pf[] = {
        4.5f, 0.0f,  11.8f, 4.5f,  13.5f, 11.0f,  10.6f, 18.2f,  8.7f, 21.7f,  7.7f, 21.0f,  12.2f, 12.0f,  9.0f, 3.2f,  0.01f, 2.0f };
    const float *p = near_ ? pn : pf;
    int n = near_ ? 13 : 9;
    int outer_end = near_ ? 5 : 3, rim_end = near_ ? 7 : 5;     /* last outer index, last rim index */
    PG_Mesh *m = mw_mesh_lathe(p, n, 8, false, false);
    for (int k = 0; k < n; k++) {
        PG_Color c = k <= outer_end ? C(255, 255, 255) : k <= rim_end ? C(255, 255, 255) : C(176, 220, 236);
        for (int i = 0; i <= 8; i++) m->v[k * 9 + i].c = c;
    }
    return m;
}

static PG_Mesh *make_water(void)
{
    PG_Mesh *m = pg_mesh_new(9, 24);
    m->v[0] = (PG_Vertex){ 0, 0, 0, 0, 1, 0, 0.5f, 0.5f, pg_rgb(255, 255, 255) };
    for (int i = 0; i < 8; i++) {
        float ph = -PG_PI + PG_TAU * (float)i / 8.0f;
        m->v[1 + i] = (PG_Vertex){ sinf(ph), 0, cosf(ph), 0, 1, 0, 0.5f + 0.5f * sinf(ph), 0.5f + 0.5f * cosf(ph), pg_rgb(200, 226, 255) };
    }
    int ii = 0;
    for (int i = 0; i < 8; i++) {
        m->idx[ii++] = 0; m->idx[ii++] = (uint16_t)(1 + i); m->idx[ii++] = (uint16_t)(1 + (i + 1) % 8);
    }
    m->nv = 9; m->ni = ii;
    return m;
}

/* a flat panel facing +z: len wide (x -len/2..len/2), h high (y 0..h), subdivided in x */
static PG_Mesh *make_panel(float len, float h, int nx, float u_rep)
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * 2, nx * 6);
    int vi = 0, ii = 0;
    for (int i = 0; i <= nx; i++)
        for (int j = 0; j < 2; j++) {
            float f = (float)i / (float)nx;
            m->v[vi++] = (PG_Vertex){ -len * 0.5f + len * f, h * (float)j, 0, 0, 0, 1, f * u_rep, 1.0f - (float)j, pg_rgb(255, 255, 255) };
        }
    for (int i = 0; i < nx; i++) {
        int a = i * 2, b = a + 1, c = a + 2, d = a + 3;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
    }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *make_fin(const float *xy, int ntri)      /* flat fin in the xy plane, 2D triangle list */
{
    PG_Vertex v[24];
    uint16_t idx[24];
    for (int i = 0; i < ntri * 3; i++) {
        v[i] = (PG_Vertex){ xy[i * 2], xy[i * 2 + 1], 0, 0, 0, 1, 0.5f + 0.04f * xy[i * 2], 0.5f - 0.04f * xy[i * 2 + 1], pg_rgb(255, 255, 255) };
        idx[i] = (uint16_t)i;
    }
    return pg_mesh_build(v, ntri * 3, idx, ntri * 3);
}

static void init_bowls(void);
static void start_round(int round, bool instant);

static void init(void)
{
    static const float fish[] = { 0.01f, -5.6f, 1.4f, -4.6f, 2.9f, -2.4f, 3.5f, 0.4f, 3.0f, 3.0f, 1.5f, 4.8f, 0.01f, 5.6f };
    static const float tail[] = { -0.5f, 0, 0.5f, 0, 0, -3.4f,   -0.5f, 0, 0, -3.4f, -4.6f, -7.4f,   0.5f, 0, 4.6f, -7.4f, 0, -3.4f };
    static const float dors[] = { -3.1f, 1.8f, -3.3f, -2.4f, -6.2f, -3.4f };
    static const float buck[] = { 7.5f, 0.0f, 11.4f, 16.0f, 12.2f, 17.4f, 11.2f, 17.6f, 10.6f, 16.2f, 7.0f, 1.6f, 0.01f, 1.2f };
    g_near = make_bowl(true);
    g_far = make_bowl(false);
    g_water = make_water();
    g_fish = mw_mesh_lathe(fish, 7, 7, false, false);
    g_tail = make_fin(tail, 3);
    g_dorsal = make_fin(dors, 1);
    g_bucket = mw_mesh_lathe(buck, 7, 8, false, false);
    g_floor = pg_mesh_floor(X_SIDE, 100.0f, 6, 6);
    g_front = make_panel(2 * X_SIDE + 10.0f, 30.0f, 6, 1.0f);
    g_panel_back = make_panel(2 * X_SIDE + 8.0f, 30.0f, 8, 1.0f);
    g_panel_side = make_panel(2 * 100.0f, 30.0f, 8, 1.0f);
    t_floor = paint_floor(); t_wave = paint_wave(); t_front = paint_front(); t_glass = paint_glass(); t_ball = paint_ball();
    t_fish = paint_fish(); t_frog = paint_frog(); t_ring = paint_ring(); t_bowlspr = paint_bowlspr(); t_gold = paint_gold();
    memset(g_pb, 0, sizeof g_pb);
    g_clock = 0; g_round = 0; g_active = false; g_since = 0; g_frog_on = false;
    init_bowls();
    start_round(0, true);
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_near, &g_far, &g_water, &g_fish, &g_tail, &g_dorsal, &g_floor, &g_front, &g_panel_back, &g_panel_side, &g_bucket };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ bowls and rounds */
static void init_bowls(void)
{
    memset(g_bowl, 0, sizeof g_bowl);
    for (int i = 0; i < NBOWL; i++) {
        Bowl *b = &g_bowl[i];
        b->sx = b->sy = 1.0f; b->cap = 3; b->leap_t = -1; b->rip_t = -1; b->lift_t = 9;
        b->ph = (float)(hsh(i, 3, 5) & 1023) * 0.00614f;
        b->fish_a = b->ph;
        if (i < NGRID) {
            b->on = true;
            b->x = ((float)bowl_col(i) - 2.5f) * PITCH;
            b->z = ZC + (2.5f - (float)bowl_row(i)) * PITCH;
            float r = rn(i, 1, 9);
            b->deco = r < 0.30f ? 1 : r < 0.52f ? 2 : 0;
        } else {
            b->x = 0; b->z = ZC; b->sx = 2.0f; b->sy = 1.3f; b->cap = 6; b->on = false;
        }
    }
}

static int nearest_bowl(float x, float z, float *dist)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < NBOWL; i++) {
        const Bowl *b = &g_bowl[i];
        if (!b->on) continue;
        float d = sqrtf((x - b->x) * (x - b->x) + (z - b->z) * (z - b->z)) / b->sx;
        if (d < bd) { bd = d; best = i; }
    }
    if (dist) *dist = bd;
    return best;
}

static void gold_at(int r, int c)
{
    if (r < 0 || r >= NR || c < 0 || c >= NC) return;
    Bowl *b = &g_bowl[r * NC + c];
    if (b->on) b->gold = true;
}

static void start_round(int round, bool instant)
{
    g_round = round;
    int pat = round % 7;
    bool twist_water = (round % 3) == 2, twist_frog = (round % 4) == 3;
    for (int i = 0; i < NBOWL; i++) {
        Bowl *b = &g_bowl[i];
        b->gold = false; b->done = false; b->leap_t = -1;
        b->on = i < NGRID;
        float r = rn(i, round, 17);
        b->tint = twist_water ? (int)((i * 3 + round) % 5) : (r < 0.72f ? 0 : 1 + (int)(r * 40.0f) % 4);
    }
    if (pat == 4) {                                           /* the big centre bowl swallows the middle four */
        g_bowl[2 * NC + 2].on = g_bowl[2 * NC + 3].on = g_bowl[3 * NC + 2].on = g_bowl[3 * NC + 3].on = false;
        Bowl *bb = &g_bowl[BIG];
        bb->on = true; bb->gold = true; bb->nb = 0; bb->tint = 0;
        int want = 3;
        for (int tries = 0; want > 0 && tries < 100; tries++) {
            int i = pg_rand_int(0, NGRID - 1);
            if (!g_bowl[i].on || g_bowl[i].gold) continue;
            g_bowl[i].gold = true; want--;
        }
    } else if (pat == 0) { gold_at(0, 0); gold_at(0, NC - 1); gold_at(NR - 1, 0); gold_at(NR - 1, NC - 1); }
    else if (pat == 1) { int r = pg_rand_int(1, 4); for (int c = 0; c < NC; c++) gold_at(r, c); }
    else if (pat == 2) { bool m = ((round / 7) & 1) != 0; for (int i = 0; i < NR; i++) gold_at(i, m ? NC - 1 - i : i); }
    else if (pat == 3) { int cr = pg_rand_int(1, 4), cc = pg_rand_int(1, 4); gold_at(cr, cc); gold_at(cr - 1, cc); gold_at(cr + 1, cc); gold_at(cr, cc - 1); gold_at(cr, cc + 1); }
    else if (pat == 5) {
        int want = 5;
        for (int tries = 0; want > 0 && tries < 200; tries++) {
            int i = pg_rand_int(0, NGRID - 1);
            if (g_bowl[i].gold) continue;
            g_bowl[i].gold = true; want--;
        }
    } else { gold_at(1, 1); gold_at(1, 4); gold_at(4, 1); gold_at(4, 4); }
    for (int i = 0; i < NBOWL; i++) {
        Bowl *b = &g_bowl[i];
        if (i >= NGRID && !b->on) { b->sx = 2.0f; }
        b->halo = 0;
        b->grow = instant ? 1.0f : 0.0f;
        b->lift_t = instant ? 9.0f : -(0.07f * (float)(NR - 1 - bowl_row(i % NGRID)) + 0.05f * (float)bowl_col(i % NGRID));
        b->wobv += instant ? 0.0f : 0.0f;
        b->rip_t = -1;
    }
    g_frog_on = twist_frog;
    if (twist_frog) {
        g_frog_bowl = pg_rand_int(0, NGRID - 1);
        while (!g_bowl[g_frog_bowl].on) g_frog_bowl = pg_rand_int(0, NGRID - 1);
        g_frog_prev = g_frog_bowl; g_frog_hop = -1; g_frog_t = 0;
    }
    g_phase = instant ? P_PLAY : P_SET;
    g_pt = 0; g_since = 0;
    pg_log("fishbowl: round %d pattern %d", round, pat);
    if (!instant && g_active) pg_sfx_whoosh(0.12f);
}

static int golds_left(void)
{
    int n = 0;
    for (int i = 0; i < NBOWL; i++) if (g_bowl[i].on && g_bowl[i].gold && !g_bowl[i].done) n++;
    return n;
}

/* ------------------------------------------------------------------ sounds */
static void snd_tink(int step)
{
    if (!g_active || g_cd_tink > 0) return;
    g_cd_tink = 0.04f;
    float f = pg_note_hz(8 + (step > 5 ? 5 : step));
    pg_tone(PG_WAVE_BELL, f, f, 120.0f, 0.15f);
    mw_snd_clink_glass(160.0f);
}

static void snd_plip(void)
{
    if (!g_active || g_cd_plip > 0) return;
    g_cd_plip = 0.06f;
    pg_sfx_squish(0.18f, 1.5f);
    float f = pg_note_hz(10);
    pg_tone(PG_WAVE_BELL, f * 1.5f, f * 1.5f, 130.0f, 0.10f);
}

/* ------------------------------------------------------------------ balls in the tray */
static Pb *pb_alloc(void)
{
    for (int i = 0; i < MAXPB; i++) if (!g_pb[i].live) return &g_pb[i];
    for (int i = 0; i < MAXPB; i++)                            /* full: the oldest floater leaves */
        if (g_pb[i].st == ST_FLOAT) { Bowl *b = &g_bowl[g_pb[i].bowl]; if (b->nb > 0) b->nb--; g_pb[i].live = false; return &g_pb[i]; }
    return NULL;
}

static PG_V3 slot_pos(const Bowl *b, int slot, float t, float ph)
{
    static const float off[6][2] = { { 0.0f, 0.5f }, { -5.6f, -1.8f }, { 5.6f, 1.8f }, { -2.0f, -8.0f }, { -11.0f, 6.0f }, { 10.0f, -6.0f } };
    float k = b->sx > 1.5f ? 1.15f : 1.0f;
    float ox = off[slot % 6][0] * k + 0.7f * sinf(t * 0.8f + ph), oz = off[slot % 6][1] * k + 0.7f * cosf(t * 0.7f + ph * 1.3f);
    float wy = water_y(b) + 2.0f + 0.55f * sinf(t * 2.0f + ph * 2.0f) + 0.5f * b->wob;
    return pg_v3(b->x + ox, wy, b->z + oz);
}

static PG_V3 rim_point(const Bowl *b, PG_V3 from)
{
    float dx = from.x - b->x, dz = from.z - b->z, l = sqrtf(dx * dx + dz * dz);
    if (l < 0.01f) { dx = 0; dz = 1; l = 1; }
    float R = 9.3f * b->sx;
    return pg_v3(b->x + dx / l * R, rim_top(b) + 3.1f, b->z + dz / l * R);
}

static void hop_to(Pb *p, PG_V3 dst, float h, float dur, int kind, int bowl)
{
    p->st = ST_HOP; p->a = p->p; p->b = dst; p->h = h; p->dur = dur; p->t = 0; p->kind = kind; p->bowl = bowl;
}

static int pick_neighbour(int from, int prev, bool need_room)
{
    const Bowl *f = &g_bowl[from];
    int cand[12], n = 0;
    for (int i = 0; i < NBOWL; i++) {
        const Bowl *b = &g_bowl[i];
        if (!b->on || i == from) continue;
        float d = sqrtf((b->x - f->x) * (b->x - f->x) + (b->z - f->z) * (b->z - f->z));
        float reach = PITCH * 1.5f + (f->sx - 1.0f) * 14.0f + (b->sx - 1.0f) * 14.0f;
        if (d > reach) continue;
        if (need_room && b->nb >= b->cap) continue;
        if (n < 12) cand[n++] = i;
    }
    if (n == 0) return -1;
    int tries = 0, k;
    do { k = cand[pg_rand_int(0, n - 1)]; tries++; } while (k == prev && n > 1 && tries < 6);
    return k;
}

static bool edge_exit(int bowl, PG_V3 *dir)               /* can a ball on this bowl hop off the tray? */
{
    if (bowl >= NGRID) return false;
    int r = bowl_row(bowl), c = bowl_col(bowl);
    if (c == 0 && (r != 0 || pg_rand_int(0, 1))) { *dir = pg_v3(-1, 0, 0); return true; }
    if (c == NC - 1) { *dir = pg_v3(1, 0, 0); return true; }
    if (c == 0) { *dir = pg_v3(-1, 0, 0); return true; }
    if (r == 0) { *dir = pg_v3(0, 0, 1); return true; }
    return false;
}

static void rim_hop(Pb *p, int from_bowl, int to_bowl)
{
    const Bowl *t = &g_bowl[to_bowl];
    PG_V3 dst = rim_point(t, p->p);
    float d = sqrtf((dst.x - p->p.x) * (dst.x - p->p.x) + (dst.z - p->p.z) * (dst.z - p->p.z));
    p->prev = from_bowl;
    hop_to(p, dst, 9.0f + 0.14f * d, 0.20f + d * 0.0024f, K_RIM, to_bowl);
}

static void plip_hop(Pb *p, int bowl, float h)
{
    const Bowl *b = &g_bowl[bowl];
    PG_V3 dst = slot_pos(b, b->nb < 6 ? b->nb : 5, g_clock, p->ph);
    float d = sqrtf((dst.x - p->p.x) * (dst.x - p->p.x) + (dst.z - p->p.z) * (dst.z - p->p.z));
    hop_to(p, dst, h, 0.19f + d * 0.0030f, K_PLIP, bowl);
}

static void take_over(MwBall *mb)
{
    Pb *p = pb_alloc();
    mb->live = false;
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->live = true; p->p = mb->p; p->sc = 1.0f; p->orange = (mb->serial & 1u) != 0; p->ph = pg_rand_range(0, 6.2f); p->prev = -1;
    float dd;
    int i = nearest_bowl(mb->p.x, mb->p.z, &dd);
    if (i < 0) { p->live = false; return; }
    p->bowl = i;
    if (p->p.y < RIM_Y + 2.0f) p->p.y = RIM_Y + 2.0f;
    /* the drought: after 40 s without a goldfish, balls are steered toward one */
    int gi = -1;
    if (g_since > 40.0f && golds_left() > 0) {
        float bd = 1e30f;
        for (int k = 0; k < NBOWL; k++) {
            const Bowl *b = &g_bowl[k];
            if (!b->on || !b->gold || b->done || k == i) continue;
            float d = (b->x - mb->p.x) * (b->x - mb->p.x) + (b->z - mb->p.z) * (b->z - mb->p.z);
            if (d < bd) { bd = d; gi = k; }
        }
        if (gi >= 0 && pg_randf() > clampf((g_since - 40.0f) / 25.0f, 0.0f, 0.9f)) gi = -1;
    }
    const Bowl *bi = &g_bowl[i];
    if (gi >= 0) {
        p->hops_left = 0; p->force_drop = true;
        snd_tink(0);
        rim_hop(p, i, gi);
    } else if (bi->nb < bi->cap && pg_randf() < 0.65f) {
        plip_hop(p, i, 5.0f);
    } else {
        snd_tink(0);
        g_bowl[i].wobv += 2.2f;
        p->hops_left = pg_rand_int(0, 2); p->hopn = 1;
        int j = pick_neighbour(i, -1, false);
        if (j < 0) plip_hop(p, i, 5.0f);
        else rim_hop(p, i, j);
    }
}

static void start_leap(Bowl *b)
{
    b->leap_t = 0;
    PG_V3 at = pg_v3(b->x, rim_top(b) + 10.0f, b->z);
    if (g_active) {
        mw_cheer(at);
        mw_fx_stars(at, 5, C(255, 214, 70));
        pg_sfx_sparkle(0.28f);
        pg_sfx_squish(0.26f, 0.95f);
    }
    g_since = 0;
}

static void splash(const Bowl *b, PG_V3 at)
{
    if (!g_active) return;
    PG_Color c = WATER[b->tint];
    mw_fx_shards(at, 7, pg_color_lerp(c, C(255, 255, 255), 0.35f));
}

static void land(Pb *p)
{
    Bowl *b = &g_bowl[p->bowl];
    if (!b->on) { p->st = ST_POP; p->v = pg_v3(0, 60, 0); p->t = 0; return; }
    if (p->kind == K_RIM) {
        snd_tink(p->hopn);
        b->wobv += 2.4f;
        p->hopn++;
        p->p = p->b;
        if (g_frog_on && g_frog_hop < 0) {
            const Bowl *fb = &g_bowl[g_frog_bowl];
            if ((fb->x - b->x) * (fb->x - b->x) + (fb->z - b->z) * (fb->z - b->z) < 52.0f * 52.0f) {
                int j = pick_neighbour(g_frog_bowl, g_frog_prev, false);
                if (j >= 0) { g_frog_prev = g_frog_bowl; g_frog_bowl = j; g_frog_hop = 0; if (g_active) pg_sfx_boing(0.12f, 1.4f); }
            }
        }
        if (p->hops_left > 0 || p->extra > 0) {
            if (p->hops_left > 0) p->hops_left--; else p->extra--;
            int j = pick_neighbour(p->bowl, p->prev, false);
            if (j >= 0) { rim_hop(p, p->bowl, j); return; }
        }
        PG_V3 dir;
        bool room = b->nb < b->cap;
        if (room && (p->force_drop || pg_randf() < 0.85f)) { plip_hop(p, p->bowl, 4.0f); return; }
        if (!room) {
            int j = pick_neighbour(p->bowl, p->prev, true);
            if (j >= 0) { rim_hop(p, p->bowl, j); return; }
        }
        if (edge_exit(p->bowl, &dir) && !p->force_drop) {                 /* off the tray, onto the counter or the floor */
            p->st = ST_FALL; p->t = 0;
            p->v = pg_v3(dir.x * 150.0f, 175.0f, dir.z * 115.0f + (dir.z == 0 ? pg_rand_range(-30, 30) : pg_rand_range(-20, 20)));
            if (dir.z > 0.5f) p->v.y = 150.0f;
            return;
        }
        if (room) { plip_hop(p, p->bowl, 4.0f); return; }
        p->st = ST_POP; p->v = pg_v3(0, 70, 0); p->t = 0;
        return;
    }
    /* K_PLIP: into the water */
    if (b->nb >= b->cap) {                                                /* full: bounces out toward a neighbour */
        snd_tink(2);
        int j = pick_neighbour(p->bowl, p->prev, true);
        if (j < 0) { p->st = ST_POP; p->v = pg_v3(0, 70, 0); p->t = 0; return; }
        p->p = pg_v3(p->b.x, rim_top(b) + 3.0f, p->b.z);
        rim_hop(p, p->bowl, j);
        return;
    }
    p->st = ST_FLOAT; p->slot = b->nb; b->nb++;
    p->p = p->b;
    PG_V3 at = pg_v3(p->b.x, water_y(b) + 1.0f, p->b.z);
    b->rip_t = 0; b->rip_tint = (uint8_t)b->tint; b->wobv += 1.0f;
    splash(b, at);
    snd_plip();
    if (b->gold && !b->done && b->grow > 0.6f) {
        b->done = true;
        start_leap(b);
    } else if (g_active && p->sc > 0.9f) {
        mw_fx_stars(pg_v3(at.x, at.y + 6.0f, at.z), 2, pg_color_lerp(WATER[b->tint], C(255, 255, 255), 0.5f));
        pg_sfx_chime(7 + (p->slot % 3), 0.10f);
    }
}

/* ------------------------------------------------------------------ the update */
static void pb_update(Pb *p)
{
    const float dt = PG_DT;
    switch (p->st) {
    case ST_HOP: {
        p->t += dt;
        float s = clampf(p->t / p->dur, 0, 1);
        p->p = pg_v3_lerp(p->a, p->b, s);
        p->p.y += p->h * 4.0f * s * (1.0f - s);
        if (s >= 1.0f) land(p);
        break;
    }
    case ST_FLOAT: {
        Bowl *b = &g_bowl[p->bowl];
        if (!b->on) { p->st = ST_POP; p->v = pg_v3(0, 60, 0); p->t = 0; break; }
        p->p = slot_pos(b, p->slot, g_clock, p->ph);
        if (p->pop_in > 0) {
            p->pop_in -= dt;
            if (p->pop_in <= 0) {
                p->st = ST_POP; p->t = 0;
                p->v = pg_v3(pg_rand_range(-22, 22), pg_rand_range(95, 140), pg_rand_range(-12, 12));
                if (b->nb > 0) b->nb--;
                if (g_active) {
                    mw_fx_puff(p->p, 10.0f, C(220, 240, 255));
                    if (pg_rand_int(0, 2) == 0 && g_cd_misc <= 0) { pg_sfx_pop(0.12f); g_cd_misc = 0.08f; }
                }
            }
        }
        break;
    }
    case ST_FALL: {
        p->t += dt;
        p->v.y += MW_GRAVITY * dt;
        p->p = pg_v3_add(p->p, pg_v3_scale(p->v, dt));
        float fy = 0.0f;
        bool on_counter = p->p.z > -MW_COUNTER_D && p->p.z < 0.0f;
        if (on_counter) fy = MW_COUNTER_Y;
        if (p->p.y < fy + BALL_R && p->v.y < 0 && (p->p.y > fy - 10.0f || !on_counter)) {
            p->p.y = fy + BALL_R;
            if (p->v.y < -60.0f && g_active && g_cd_misc <= 0) { pg_sfx_tap(0.14f); g_cd_misc = 0.08f; }
            p->v.y *= -0.48f; p->v.x *= 0.82f; p->v.z *= 0.82f;
            if (fabsf(p->v.y) < 14.0f) p->v.y = 0;
        }
        if (fabsf(p->p.x) > MW_HALF_W - BALL_R) { p->p.x = p->p.x < 0 ? -(MW_HALF_W - BALL_R) : MW_HALF_W - BALL_R; p->v.x *= -0.4f; }
        if (p->p.y <= fy + BALL_R + 0.5f) { p->v.x *= 0.985f; p->v.z *= 0.985f; }
        if (p->p.z > 20.0f || p->p.y < -40.0f || p->t > 3.2f) p->live = false;
        if (p->t > 2.6f) p->sc = clampf(1.0f - (p->t - 2.6f) / 0.5f, 0, 1);
        break;
    }
    case ST_POP:
        p->t += dt;
        p->v.y += MW_GRAVITY * dt * 0.5f;
        p->p = pg_v3_add(p->p, pg_v3_scale(p->v, dt));
        p->sc = clampf(1.0f - p->t / 0.5f, 0, 1);
        if (p->sc <= 0.01f) p->live = false;
        break;
    }
}

static void update(bool active)
{
    const float dt = PG_DT;
    g_clock += dt; g_active = active;
    g_cd_tink -= dt; g_cd_plip -= dt; g_cd_misc -= dt;
    if (active) g_since += dt;
    for (int i = 0; i < NBOWL; i++) {                       /* bowl idle: wobble spring, swimming, halo, ripple, leap, wave */
        Bowl *b = &g_bowl[i];
        b->wobv += (-60.0f * b->wob - 5.0f * b->wobv) * dt;
        b->wob += b->wobv * dt;
        b->wob = clampf(b->wob, -1.5f, 1.5f);
        b->fish_a += dt * (0.55f + 0.2f * sinf((float)i));
        if (b->rip_t >= 0) { b->rip_t += dt; if (b->rip_t > 0.9f) b->rip_t = -1; }
        if (b->leap_t >= 0) {
            b->leap_t += dt;
            if (b->leap_t > 0.55f && b->leap_t - dt <= 0.55f && g_active) {
                b->rip_t = 0; b->rip_tint = (uint8_t)b->tint; b->wobv += 1.5f;
                mw_fx_shards(pg_v3(b->x, water_y(b) + 1.0f, b->z), 8, pg_color_lerp(WATER[b->tint], C(255, 255, 255), 0.4f));
                pg_sfx_squish(0.22f, 1.25f);
            }
            if (b->leap_t > 0.62f) b->leap_t = -1;
        }
        float want = b->on && b->gold ? 1.0f : 0.0f;
        if (b->lift_t < 0) { b->lift_t += dt; want = 0.0f; }
        b->grow += clampf(want - b->grow, -2.0f * dt, 1.4f * dt);
        if (b->lift_t >= 0 && b->lift_t < 9.0f) b->lift_t += dt;
        float s = b->lift_t >= 0 && b->lift_t < 0.55f ? b->lift_t / 0.55f : -1.0f;
        b->lift = s >= 0 ? 4.5f * sinf(PG_PI * s) : 0.0f;
        float hw = b->gold ? (b->done ? 0.38f : 0.70f + 0.30f * sinf(g_clock * 3.9f + b->ph)) : 0.0f;
        b->halo += (hw * b->grow - b->halo) * 0.15f;
    }
    if (g_frog_on) {
        if (g_frog_hop >= 0) {
            g_frog_hop += dt / 0.42f;
            if (g_frog_hop >= 1.0f) g_frog_hop = -1;
        }
        g_frog_t += dt;
    }
    for (int i = 0; i < MAXPB; i++) if (g_pb[i].live) pb_update(&g_pb[i]);

    /* round flow */
    g_pt += dt;
    if (g_phase == P_PLAY) {
        bool leaping = false;
        for (int i = 0; i < NBOWL; i++) if (g_bowl[i].leap_t >= 0) leaping = true;
        if (active && golds_left() == 0 && !leaping && g_pt > 0.6f) {
            mw_prize(pg_v3(0, 112, ZC));
            g_phase = P_WIN; g_pt = 0;
        }
    } else if (g_phase == P_WIN) {
        if (g_pt > 1.0f && !mw_prize_busy()) {
            int k = 0;
            for (int i = 0; i < MAXPB; i++) if (g_pb[i].live && g_pb[i].st == ST_FLOAT) g_pb[i].pop_in = 0.05f + 0.045f * (float)k++;
            g_phase = P_CLEAR; g_pt = 0;
        }
    } else if (g_phase == P_CLEAR) {
        bool any = false;
        for (int i = 0; i < MAXPB; i++)
            if (g_pb[i].live && g_pb[i].st == ST_FLOAT) { any = true; if (g_pb[i].pop_in <= 0) g_pb[i].pop_in = 0.12f; }   /* late arrivals pop too */
        if ((!any && g_pt > 0.8f) || g_pt > 6.0f) {
            for (int i = 0; i < MAXPB; i++) if (g_pb[i].live && g_pb[i].st == ST_FLOAT) { g_pb[i].st = ST_POP; g_pb[i].t = 0; g_pb[i].v = pg_v3(0, 90, 0); }
            for (int i = 0; i < NBOWL; i++) g_bowl[i].nb = 0;
            start_round(g_round + 1, false);
        }
    } else if (g_phase == P_SET) {
        if (g_pt > 1.6f) g_phase = P_PLAY;
    }
}

/* ------------------------------------------------------------------ ball collision and aiming */
static void ball(MwBall *b, float dt)
{
    (void)dt;
    /* the front board: a ball that hits it from outside bounces back */
    mw_ball_vs_box(b, pg_v3(-X_SIDE - 6, FLOOR_Y - 8, Z_FRONT - 2), pg_v3(X_SIDE + 6, FLOOR_Y + 22, Z_FRONT + 2), 0.35f, NULL);
    if (b->p.y < RIM_Y + BALL_R && b->p.y > FLOOR_Y && fabsf(b->p.x) < X_SIDE - 2 && b->p.z < Z_FRONT - 6 && b->p.z > Z_BACK + 4)
        take_over(b);
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    float t;
    if (!mw_ray_plane_y(ro, rd, RIM_Y, &t)) return false;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
    float d;
    int i = nearest_bowl(q.x, q.z, &d);
    if (i < 0 || d > 0.62f * PITCH) return false;
    const Bowl *b = &g_bowl[i];
    float ox = clampf(q.x - b->x, -5.0f, 5.0f), oz = clampf(q.z - b->z, -5.0f, 5.0f);
    *hit = pg_v3(b->x + ox, RIM_Y, b->z + oz);
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < NBOWL; i++) {
        const Bowl *b = &g_bowl[i];
        if (!b->on || !b->gold || b->done) continue;
        float d = b->x * b->x + (b->z - ZC) * (b->z - ZC);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return pg_v3(0, RIM_Y + 4.0f, ZC + 20.0f);
    return pg_v3(g_bowl[best].x, RIM_Y + 4.0f, g_bowl[best].z);
}

/* ------------------------------------------------------------------ drawing */
static void flat_quad(PG_Tex tex, PG_V3 c, float r, PG_Color col, unsigned fl)
{
    static const float cx[4] = { -1, 1, 1, -1 }, cz[4] = { -1, -1, 1, 1 }, uu[4] = { 0, 1, 1, 0 }, vv[4] = { 0, 0, 1, 1 };
    PG_Vertex v[4];
    for (int i = 0; i < 4; i++) v[i] = (PG_Vertex){ c.x + cx[i] * r, c.y, c.z + cz[i] * r, 0, 1, 0, uu[i], vv[i], col };
    mw_tri(tex, &v[0], &v[1], &v[2], fl);
    mw_tri(tex, &v[0], &v[2], &v[3], fl);
}

static void draw_ball_sprite(PG_V3 p, float r, bool orange, float sc)
{
    if (sc <= 0.02f) return;
    mw_sprite(t_ball, p, 2.0f * r * sc, 2.0f * r * sc, 0, orange ? C(255, 150, 40) : C(255, 252, 244), 0);
}

static void draw_ball_mw(const MwBall *b)
{
    float r = BALL_R * (b->r / MW_BALL_R);
    draw_ball_sprite(b->p, r, (b->serial & 1u) != 0, 1.0f);
    float fy = -1;
    if (b->p.z < 0) fy = (b->p.z > -MW_COUNTER_D && b->p.y > MW_COUNTER_Y) ? MW_COUNTER_Y : (b->p.z <= -MW_COUNTER_D ? 0.0f : -1.0f);
    if (fy >= 0) {
        float h = b->p.y - r - fy;
        if (h > -2.0f) mw_shadow(b->p.x, fy + 0.4f, b->p.z, r * (1.5f + h * 0.006f), 0.55f / (1.0f + h / 70.0f));
    }
}

static PG_M4 fish_matrix(PG_V3 p, float yaw, float pitch, float s)
{
    PG_M4 m = pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_rot_z(-PG_PI * 0.5f));
    m = pg_m4_mul(pg_m4_rot_z(pitch), m);
    m = pg_m4_mul(pg_m4_scale(s, s, s), m);
    return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), m);
}

static void draw_goldfish(PG_V3 p, float yaw, float pitch, float s, float wag)
{
    PG_M4 m = fish_matrix(p, yaw, pitch, s);
    mw_mesh(g_fish, t_gold, &m, C(255, 255, 255), PG3D_TWOSIDED);
    PG_M4 tm = pg_m4_mul(m, pg_m4_mul(pg_m4_translate(0, -5.0f, 0), pg_m4_rot_x(wag)));
    mw_mesh(g_tail, t_gold, &tm, C(255, 235, 210), PG3D_TWOSIDED);
    mw_mesh(g_dorsal, t_gold, &m, C(255, 235, 210), PG3D_TWOSIDED);
}

static void draw_bowl(int i, bool detail)
{
    const Bowl *b = &g_bowl[i];
    if (!b->on) return;
    float yb = FLOOR_Y + b->lift;
    float rz = 0.045f * b->wob;
    PG_M4 m = pg_m4_trs2(b->x, yb, b->z, rz, b->sx, b->sy, b->sx);
    bool far_ = bowl_row(i % NGRID) >= 2 && i < NGRID;
    PG_Color gl = pg_rgba(255, 255, 255, 160);
    mw_mesh(far_ ? g_far : g_near, t_glass, &m, gl, 0);
    /* water */
    PG_M4 wm = pg_m4_trs2(b->x, water_y(b) + 0.25f * sinf(g_clock * 1.7f + b->ph), b->z, 0, 11.7f * b->sx, 1, 11.7f * b->sx);
    PG_Color wc = WATER[b->tint];
    wc.a = 215;
    mw_mesh(g_water, pg3d_white(), &wm, wc, PG3D_UNLIT);
    float wl = water_y(b);
    if (b->deco == 1 && !b->gold) {                               /* a small fish swimming slow circles */
        float a = b->fish_a;
        float rr = 5.2f * b->sx;
        PG_V3 fp = pg_v3(b->x + rr * cosf(a), wl + 1.0f, b->z + rr * 0.8f * sinf(a) + 3.0f);
        bool right = -sinf(a) * 0 + (-sinf(a)) > 0 ? true : false;
        PG_Tex tx = right ? t_fish : mirror(t_fish);
        static const PG_Color fc[3] = { { 255, 255, 255, 255 }, { 255, 150, 150, 255 }, { 255, 236, 140, 255 } };
        mw_sprite(tx, fp, 8.5f, 4.2f, 0, fc[i % 3], 0);
    } else if (b->deco == 2) {                                    /* marbles on the bottom */
        static const PG_Color mc[3] = { { 230, 60, 70, 255 }, { 70, 120, 255, 255 }, { 80, 210, 120, 255 } };
        for (int k = 0; k < 3; k++)
            mw_sprite(t_ball, pg_v3(b->x + (k - 1) * 4.5f * b->sx, FLOOR_Y + b->lift + 4.0f * b->sy, b->z + ((k & 1) ? 2.0f : -2.0f)), 4.2f, 4.2f, 0, mc[(k + i) % 3], 0);
    }
    if (b->gold && b->grow > 0.02f && b->leap_t < 0.0f) {         /* the goldfish */
        float a = b->fish_a;
        float rr = 4.4f * b->sx;
        float gs = (1.5f + 0.1f * sinf(g_clock * 2.0f + b->ph)) * b->grow * (b->sx > 1.5f ? 1.5f : 1.0f);
        PG_V3 fp = pg_v3(b->x + rr * cosf(a), wl + 3.4f, b->z + rr * 0.8f * sinf(a) + 3.0f);
        float yaw = -atan2f(0.8f * cosf(a), -sinf(a));
        draw_goldfish(fp, yaw, 0, gs, 0.5f * sinf(g_clock * 7.0f + b->ph));
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(fp.x, fp.y + 2.0f, fp.z + 4.0f), 17.0f * b->grow, 17.0f * b->grow, 0, pg_rgba(255, 190, 60, (uint8_t)(70 * b->grow)), PG3D_ADDITIVE);
    }
    /* halo ring on the rim (alpha blended gold: additive would burn out on the white glass), ripple on the water */
    if (b->halo > 0.02f) {
        float pulse = 1.0f + 0.05f * sinf(g_clock * 2.4f + b->ph);
        PG_Color hc = b->done ? pg_rgba(90, 230, 150, (uint8_t)(200 * b->halo)) : pg_rgba(255, 168, 10, (uint8_t)(255 * b->halo));
        flat_quad(t_ring, pg_v3(b->x, rim_top(b) + 1.2f, b->z), 17.8f * b->sx * pulse, hc, PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
        if (!b->done && detail)
            flat_quad(t_ring, pg_v3(b->x, rim_top(b) + 2.0f, b->z), 12.0f * b->sx * (1.0f + 0.2f * (0.5f + 0.5f * sinf(g_clock * 2.4f + b->ph))), pg_rgba(255, 214, 80, (uint8_t)(150 * b->halo)), PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    }
    if (b->rip_t >= 0) {
        float k = b->rip_t / 0.9f;
        PG_Color rc = pg_color_lerp(WATER[b->rip_tint], C(255, 255, 255), 0.55f);
        rc.a = (uint8_t)(220.0f * (1.0f - k));
        flat_quad(t_ring, pg_v3(b->x, wl + 0.8f, b->z), (3.0f + 9.5f * k) * b->sx, rc, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    }
    /* a glint on the rim */
    if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(b->x - 7.5f * b->sx, rim_top(b) + 1.0f, b->z + 6.0f * b->sx), 2.8f + 0.8f * sinf(g_clock * 1.3f + b->ph), 2.8f + 0.8f * sinf(g_clock * 1.3f + b->ph), 0.4f, pg_rgba(255, 255, 255, 120), PG3D_ADDITIVE);
}

static void draw_leaper(const Bowl *b)
{
    float t = b->leap_t;
    float vy0 = 215.0f, vx = (b->x > 0 ? -1.0f : 1.0f) * 16.0f;
    float y = vy0 * t + 0.5f * MW_GRAVITY * t * t;
    float vy = vy0 + MW_GRAVITY * t;
    PG_V3 p = pg_v3(b->x + vx * t, water_y(b) + 2.0f + y, b->z + 6.0f);
    float pitch = atan2f(vy, fabsf(vx) * 3.0f + 40.0f);
    float yaw = vx > 0 ? 0.0f : PG_PI;
    float pr = vx > 0 ? pitch : -pitch;
    float s = 1.3f * (b->sx > 1.5f ? 1.5f : 1.0f);
    draw_goldfish(p, yaw, pr - (vx > 0 ? 0.0f : 0.0f), s, 0.7f * sinf(t * 30.0f));
    mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(p.x, p.y, p.z + 4.0f), 22.0f, 22.0f, 0, pg_rgba(255, 200, 70, 90), PG3D_ADDITIVE);
}

static void draw_tray_bg(void)
{
    PG_M4 m = pg_m4_translate(0, FLOOR_Y + 0.1f, ZC);
    mw_mesh(g_floor, t_floor, &m, MW_WHITE, PG3D_BG);
    /* blue wave boards: back, left, right, leaning out a little */
    m = pg_m4_mul(pg_m4_translate(0, FLOOR_Y, Z_BACK), pg_m4_rot_x(-0.20f));
    mw_mesh(g_panel_back, t_wave, &m, MW_WHITE, PG3D_BG);
    m = pg_m4_mul(pg_m4_translate(-X_SIDE, FLOOR_Y, ZC), pg_m4_mul(pg_m4_rot_z(0.20f), pg_m4_rot_y(PG_PI * 0.5f)));
    mw_mesh(g_panel_side, t_wave, &m, MW_WHITE, PG3D_BG);
    m = pg_m4_mul(pg_m4_translate(X_SIDE, FLOOR_Y, ZC), pg_m4_mul(pg_m4_rot_z(-0.20f), pg_m4_rot_y(-PG_PI * 0.5f)));
    mw_mesh(g_panel_side, t_wave, &m, MW_WHITE, PG3D_BG);
    for (int i = 0; i < NGRID; i++) {
        const Bowl *b = &g_bowl[i];
        if (b->on) mw_shadow(b->x + 1.5f, FLOOR_Y + 0.5f, b->z + 1.5f, 15.5f, 0.5f);
    }
    if (g_bowl[BIG].on) mw_shadow(g_bowl[BIG].x + 3.0f, FLOOR_Y + 0.5f, ZC + 3.0f, 30.0f, 0.5f);
}

static void draw_counter_dressing(bool detail)
{
    /* a bucket of spare balls and two spare bowls on the counter, clear of the corner signs */
    PG_V3 bp = pg_v3(30.0f, MW_COUNTER_Y, -16.0f);
    PG_M4 m = pg_m4_translate(bp.x, bp.y, bp.z);
    mw_mesh(g_bucket, mw_tex(MW_TEX_PAINT), &m, C(220, 50, 56), 0);
    mw_shadow(bp.x, bp.y + 0.3f, bp.z, 15.0f, 0.55f);
    static const float bx[7] = { -4, 3, 0, -7, 7, 1, -2 }, bz[7] = { 2, 3, -4, -3, -2, 6, 0 }, by[7] = { 14, 14, 15, 17, 17.5f, 19, 21 };
    for (int k = 0; k < (detail ? 7 : 5); k++)
        draw_ball_sprite(pg_v3(bp.x + bx[k] * 0.9f, bp.y + by[k] * 0.95f, bp.z + bz[k] * 0.8f), BALL_R, (k & 1) != 0, 1.0f);
    for (int k = 0; k < 2; k++) {
        PG_V3 sp = pg_v3(-50.0f + 20.0f * (float)k, MW_COUNTER_Y, -14.0f - 5.0f * (float)k);
        m = pg_m4_trs2(sp.x, sp.y, sp.z, 0, 0.8f, 0.8f, 0.8f);
        mw_mesh(g_far, t_glass, &m, pg_rgba(255, 255, 255, 190), 0);
        mw_shadow(sp.x, sp.y + 0.3f, sp.z, 12.0f, 0.5f);
    }
}

static void draw_front(void)
{
    PG_M4 m = pg_m4_translate(0, FLOOR_Y - 8.0f, Z_FRONT);
    mw_mesh(g_front, t_front, &m, MW_WHITE, 0);
}

static void draw(bool active)
{
    draw_tray_bg();
    if (!active) {                                                /* the street version: still, sprites for the bowls */
        draw_front();
        for (int i = 0; i < NBOWL; i++) {
            const Bowl *b = &g_bowl[i];
            if (!b->on) continue;
            PG_Color c = b->gold ? C(255, 226, 120) : C(210, 232, 255);
            float s = b->sx * 30.0f;
            mw_sprite(t_bowlspr, pg_v3(b->x, FLOOR_Y + 12.0f * b->sy, b->z), s, s, 0, c, 0);
        }
        return;
    }
    draw_counter_dressing(true);
    draw_front();
    for (int i = 0; i < NBOWL; i++) draw_bowl(i, true);
    for (int i = 0; i < NBOWL; i++) if (g_bowl[i].on && g_bowl[i].leap_t >= 0) draw_leaper(&g_bowl[i]);
    if (g_frog_on) {
        const Bowl *fb = &g_bowl[g_frog_bowl];
        PG_V3 sit = pg_v3(fb->x - 5.0f, rim_top(fb) + 3.0f, fb->z - 7.0f);
        PG_V3 p = sit;
        float sq = 1.0f;
        if (g_frog_hop >= 0) {
            const Bowl *pb = &g_bowl[g_frog_prev];
            PG_V3 a = pg_v3(pb->x - 5.0f, rim_top(pb) + 3.0f, pb->z - 7.0f);
            float s = g_frog_hop;
            p = pg_v3_lerp(a, sit, s);
            p.y += 16.0f * 4.0f * s * (1.0f - s);
            sq = 1.0f + 0.18f * sinf(PG_PI * s);
        } else sq = 1.0f + 0.05f * sinf(g_clock * 2.6f);
        mw_sprite(t_frog, pg_v3(p.x, p.y + 4.5f, p.z), 11.0f / sq, 11.0f * sq, 0, MW_WHITE, 0);
    }
    for (int i = 0; i < MAXPB; i++) {
        const Pb *p = &g_pb[i];
        if (!p->live) continue;
        PG_V3 dp = p->p;
        if (p->st == ST_FLOAT) { dp.y += 3.0f; dp.z += 8.0f; }          /* sprite sits in front of the water disc */
        draw_ball_sprite(dp, BALL_R, p->orange, p->sc);
        if (p->st == ST_HOP || p->st == ST_FALL) {
            float fy = p->st == ST_FALL ? (p->p.z > -MW_COUNTER_D && p->p.z < 0 ? MW_COUNTER_Y : 0.0f) : FLOOR_Y + 0.6f;
            float h = p->p.y - fy;
            if (h > 0) mw_shadow(p->p.x, fy + 0.4f, p->p.z, 4.5f * (1.0f + h * 0.01f) * p->sc, 0.5f / (1.0f + h / 40.0f));
        }
    }
}

const MwBooth mw_booth_fishbowl = {
    "fishbowl",
    { { 28, 120, 210, 255 }, { 250, 214, 60, 255 }, { 24, 60, 110, 255 }, { 20, 80, 150, 255 } },
    init, shutdown, NULL, update, ball, aim, hint, draw, draw_ball_mw,
    { { 0, 212, 55 }, { 0, 66, -160 }, 48.0f }
};

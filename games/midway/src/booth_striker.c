/* booth_striker.c - HIGH STRIKER (ring the bell).
 *
 * A tall strongman tower: a yellow scale board with red tick marks and a red centre track, a chrome puck, a brass
 * bell on top, rows of bulbs up both posts and a big padded lever pad at the foot.  A thrown ball that lands on the
 * pad slams it: the closer to the pad's CENTRE, the harder the strike.  The puck shoots up the track (bulbs light
 * as it passes), hangs at its peak where the picture of that zone lights up, and slides back.  A full-power hit
 * rings the bell: stars, confetti, a chase of bulbs and one of five stars on the poster lights.  Five rings = prize.
 *
 * Rounds (one per prize, five kinds, trim colour changes every cycle):
 *   0 plain   1 the pad slides on a rail   2 double tower, two pucks racing   3 gold centre spot (rainbow trail,
 *   double confetti)   4 the puck is a little rocket that flies off through the roof and parachutes back.
 * Kindness: the full-power spot grows a little with every ring and when a child has had 4 strikes without a ring.
 *
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <math.h>
#include <string.h>
#include <stdint.h>

#define Z0        (-125.0f)           /* the tower plane */
#define PAD_R      30.0f
#define PAD_Y      94.0f
#define PAD_DZ     34.0f
#define TILT       0.35f
#define Y_LO      124.0f             /* puck centre at rest */
#define Y_HI      184.0f             /* puck centre when it touches the bell */
#define BOARD_B   100.0f
#define BOARD_T   204.0f
#define BELL_PIV  214.0f
#define BELL_Y    203.0f
#define BELL_R     14.0f
#define NB         10                /* bulbs per post */
#define POST_X     30.0f
#define BOARD_HW   25.0f
#define PANEL_HH   42.0f
#define PANEL_X   114.0f
#define PANEL_Y   158.0f
#define SLIDE_A    50.0f
#define SLIDE_W    0.55f
#define GOLD_R      7.6f

enum { PS_IDLE, PS_RISE, PS_HANG, PS_FALL, PS_FLY, PS_CHUTE };
enum { P_PLAY, P_WIN, P_SINK, P_RISE };

typedef struct {
    float tx, pad_x, press, s_scale;
    int   ps;
    float pt, h, h0, hp, dur, hang;
    bool  full, silent, rainbow, rung;
    float rb, bell_a, bell_v, shim, sway;
    float bulb[NB], zglow[5];
} Tower;

static Tower g_t[2];
static int   g_nt;
static int   g_round, g_variant, g_trim, g_phase;
static float g_clock, g_gy, g_pt, g_win_t, g_chase, g_idle, g_cw, g_snd_cd, g_dull_cd;
static int   g_lamps, g_miss;
static float g_lamp[5], g_lamp_pop[5];
static bool  g_active, g_pending;
static float g_slam_cd;

static PG_Mesh *g_sun, *g_board, *g_panel, *g_pad, *g_box, *g_post, *g_cap, *g_bell, *g_clap, *g_puck, *g_rocket,
               *g_chute, *g_pillar, *g_handle, *g_head, *g_hub;
static PG_Tex t_board, t_pad, t_padg, t_stripes, t_brass, t_pr, t_pl, t_sun;

static const float E_ZONE[6] = { 0.40f, 0.55f, 0.69f, 0.81f, 0.91f, 1.03f };
static const PG_Color TRIM[4] = { { 206, 36, 40, 255 }, { 40, 98, 214, 255 }, { 40, 160, 84, 255 }, { 142, 64, 190, 255 } };
static const PG_Color RAINBOW[7] = { { 236, 40, 52, 255 }, { 255, 132, 26, 255 }, { 255, 206, 30, 255 }, { 52, 202, 92, 255 },
                                     { 44, 140, 240, 255 }, { 156, 72, 226, 255 }, { 240, 52, 164, 255 } };

/* ------------------------------------------------------------------ helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rn(int x, int y, uint32_t s) { return (float)(hsh(x, y, s) & 0xFFFF) / 65535.0f; }
static inline uint32_t A(float r, float g, float b)
{
    return PG_ARGB(255, (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
}
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static PG_Color cmix(PG_Color a, PG_Color b, float t)
{
    return pg_rgb((uint8_t)lerpf(a.r, b.r, t), (uint8_t)lerpf(a.g, b.g, t), (uint8_t)lerpf(a.b, b.b, t));
}
static PG_M4 T3(float x, float y, float z) { return pg_m4_translate(x, y, z); }
static PG_M4 MM(PG_M4 a, PG_M4 b) { return pg_m4_mul(a, b); }
static float zone_y(float f) { return Y_LO + f * (Y_HI - Y_LO); }
static PG_V3 pad_n(void) { return pg_v3(0.0f, sinf(TILT), cosf(TILT)); }
static float pad_x_at(const Tower *t, float time)
{
    return g_variant == 1 ? t->tx + SLIDE_A * sinf(time * SLIDE_W) : t->tx;
}
static PG_V3 pad_c(const Tower *t) { return pg_v3(t->pad_x, PAD_Y, Z0 + PAD_DZ); }
static PG_V3 bell_pos(const Tower *t) { return pg_v3(t->tx, BELL_Y, Z0 + 6.0f); }
static float lamp_y(int k) { return PANEL_Y + PANEL_HH - (115.0f - 25.5f * (float)k) * (2.0f * PANEL_HH / 128.0f); }

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_board(void)               /* 64x128: yellow scale board, red ticks, red track, zone pictures */
{
    PG_Image *im = pg_img_new(64, 128, 0xFF000000u);
    float H = BOARD_T - BOARD_B;
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float k = 0.92f + 0.10f * (1.0f - (float)y / 127.0f) + 0.07f * rn(x, y, 3);
            float ex = fminf((float)x, 63.0f - (float)x) / 6.0f;
            k *= 0.78f + 0.22f * clampf(ex, 0, 1);
            im->px[y * 64 + x] = A(252 * k, 208 * k, 36 * k);
        }
    for (int z = 0; z < 5; z++) {               /* zone bands: alternate warmer yellow, thick dividers */
        float ya = (BOARD_T - zone_y(E_ZONE[z + 1])) / H * 128.0f, yb = (BOARD_T - zone_y(E_ZONE[z])) / H * 128.0f;
        if (z & 1) for (int y = (int)ya; y < (int)yb; y++) for (int x = 3; x < 61; x++) {
            uint32_t p = im->px[y * 64 + x];
            im->px[y * 64 + x] = A(((p >> 16) & 255) * 0.98f, ((p >> 8) & 255) * 0.84f, (p & 255) * 0.9f);
        }
        pg_img_rect(im, 3, (int)ya, 58, 2, A(150, 24, 24));
    }
    pg_img_rect(im, 3, (int)((BOARD_T - zone_y(E_ZONE[0])) / H * 128.0f), 58, 2, A(150, 24, 24));
    for (int y = 4; y < 124; y += 4) {          /* tick marks */
        pg_img_rect(im, 4, y, 8, 1, A(196, 30, 30));
        pg_img_rect(im, 52, y, 8, 1, A(196, 30, 30));
    }
    pg_img_rect(im, 20, 0, 24, 128, A(56, 58, 70));                 /* steel channel */
    pg_img_rect(im, 22, 0, 2, 128, A(176, 182, 198));
    pg_img_rect(im, 40, 0, 2, 128, A(176, 182, 198));
    pg_img_rect(im, 24, 0, 16, 128, A(196, 28, 32));                /* red enamel track */
    pg_img_rect(im, 24, 0, 2, 128, A(236, 80, 70));
    pg_img_rect(im, 30, 0, 4, 128, A(30, 10, 12));                  /* slot */
    pg_img_frame(im, 0, 0, 64, 128, 2, A(70, 24, 12));
    uint32_t dk = A(34, 22, 22);
    for (int z = 0; z < 5; z++) {
        float yc = (BOARD_T - zone_y(0.5f * (E_ZONE[z] + E_ZONE[z + 1]))) / H * 128.0f;
        for (int side = 0; side < 2; side++) {
            float cx = side ? 51.5f : 11.5f, cy = yc;
            static const uint8_t BC[5][3] = { { 60, 170, 80 }, { 60, 120, 230 }, { 150, 80, 210 }, { 255, 130, 30 }, { 226, 40, 50 } };
            pg_img_disc(im, cx, cy, 5.6f, A(34, 22, 22));
            pg_img_disc(im, cx, cy, 4.7f, A(BC[z][0], BC[z][1], BC[z][2]));
            dk = A(252, 248, 238);
            if (z == 0) {                                           /* snail */
                pg_img_line(im, cx - 3.4f, cy + 2, cx + 3, cy + 2, 1.8f, dk);
                pg_img_disc(im, cx - 0.5f, cy - 0.6f, 2.5f, dk);
                pg_img_disc(im, cx - 0.5f, cy - 0.6f, 1.1f, A(BC[z][0], BC[z][1], BC[z][2]));
            } else if (z == 1) {                                    /* rabbit */
                pg_img_disc(im, cx, cy + 1.6f, 2.5f, dk);
                pg_img_line(im, cx - 1.1f, cy, cx - 1.3f, cy - 3.8f, 1.5f, dk);
                pg_img_line(im, cx + 1.1f, cy, cx + 1.3f, cy - 3.8f, 1.5f, dk);
            } else if (z == 2) {                                    /* fish */
                pg_img_disc(im, cx - 0.8f, cy, 2.8f, dk);
                pg_img_line(im, cx + 1.8f, cy, cx + 4.2f, cy - 2.4f, 1.5f, dk);
                pg_img_line(im, cx + 1.8f, cy, cx + 4.2f, cy + 2.4f, 1.5f, dk);
            } else if (z == 3) {                                    /* rocket */
                pg_img_line(im, cx, cy + 2.6f, cx, cy - 2, 2.6f, dk);
                pg_img_disc(im, cx, cy - 3, 1.3f, dk);
                pg_img_line(im, cx - 1.1f, cy + 2.2f, cx - 2.8f, cy + 4.2f, 1.2f, dk);
                pg_img_line(im, cx + 1.1f, cy + 2.2f, cx + 2.8f, cy + 4.2f, 1.2f, dk);
            } else {                                                /* star */
                pg_img_star(im, cx, cy, 4.4f, 1.9f, 5, -PG_PI * 0.5f, A(255, 236, 110));
            }
        }
    }
    return finish(im);
}

static PG_Tex paint_pad(bool gold)            /* 64x64 planar: red rubber with a bullseye */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = ((float)x + 0.5f - 32.0f) / 32.0f, dy = ((float)y + 0.5f - 32.0f) / 32.0f;
            float r = sqrtf(dx * dx + dy * dy);
            float sh = 0.84f + 0.26f * clampf(0.55f - dx * 0.35f - dy * 0.45f, 0, 1) + 0.05f * rn(x, y, 7);
            float cr, cg, cb;
            if (r > 0.95f) { cr = 112; cg = 12; cb = 20; }
            else if (r < 0.26f) { cr = 252; cg = 244; cb = 232; }
            else if (r < 0.32f) { cr = 120; cg = 14; cb = 22; }
            else if (r < 0.46f) { cr = 226; cg = 30; cb = 38; }
            else if (r < 0.53f) { cr = 252; cg = 244; cb = 232; }
            else if (r < 0.72f) { cr = 214; cg = 24; cb = 34; }
            else if (r < 0.79f) { cr = 255; cg = 208; cb = 40; }
            else { cr = 188; cg = 20; cb = 30; }
            im->px[y * 64 + x] = A(cr * sh, cg * sh, cb * sh);
        }
    if (gold) {
        pg_img_disc(im, 32, 32, 9.0f, A(168, 90, 14));
        pg_img_disc(im, 32, 32, 7.6f, A(255, 206, 44));
        pg_img_star(im, 32, 32, 6.4f, 2.8f, 5, -PG_PI * 0.5f, A(255, 246, 190));
    } else
        pg_img_star(im, 32, 32, 7.6f, 3.2f, 5, -PG_PI * 0.5f, A(214, 28, 36));
    return finish(im);
}

static PG_Tex paint_stripes(void)             /* red and white tent stripes (u runs around) */
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float k = 0.88f + 0.10f * rn(x, y, 5) + 0.06f * cosf((float)y * 0.2f);
            bool red = ((x / 8) & 1) == 0;
            im->px[y * 64 + x] = red ? A(206 * k, 28 * k, 36 * k) : A(244 * k, 238 * k, 226 * k);
        }
    return finish(im);
}

static PG_Tex paint_brass(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float k = 0.70f + 0.24f * sinf(v * 11.0f + 1.4f * sinf(u * PG_TAU)) + 0.12f * sinf(v * 4.0f + u * 3.0f);
            float s = expf(-powf((u - 0.36f) / 0.07f, 2.0f)) * (0.35f + 0.65f * v);
            im->px[y * 64 + x] = A(236 * k + 220 * s, 176 * k + 200 * s, 52 * k + 130 * s);
        }
    return finish(im);
}

static void marquee(PG_Image *im, int w, int h)
{
    for (int x = 4; x < w - 3; x += 6) { pg_img_disc(im, (float)x, 3.5f, 1.3f, A(255, 232, 140)); pg_img_disc(im, (float)x, (float)h - 3.5f, 1.3f, A(255, 232, 140)); }
    for (int y = 4; y < h - 3; y += 6) { pg_img_disc(im, 3.5f, (float)y, 1.3f, A(255, 232, 140)); pg_img_disc(im, (float)w - 3.5f, (float)y, 1.3f, A(255, 232, 140)); }
}

static PG_Tex paint_poster_r(void)            /* five dim star sockets on navy: they light one per bell ring */
{
    PG_Image *im = pg_img_new(64, 128, 0xFF000000u);
    pg_img_gradient_v(im, 0, 0, 64, 128, A(40, 52, 134), A(18, 24, 70));
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) {
        uint32_t p = im->px[y * 64 + x];
        float k = 0.92f + 0.12f * rn(x, y, 9);
        im->px[y * 64 + x] = A(((p >> 16) & 255) * k, ((p >> 8) & 255) * k, (p & 255) * k);
    }
    pg_img_frame(im, 0, 0, 64, 128, 3, A(214, 160, 44));
    pg_img_frame(im, 3, 3, 58, 122, 1, A(90, 40, 20));
    marquee(im, 64, 128);
    for (int k = 0; k < 5; k++) {
        float cy = 115.0f - 25.5f * (float)k;
        pg_img_star(im, 32, cy, 12.5f, 5.6f, 5, -PG_PI * 0.5f, A(14, 14, 40));
        pg_img_star(im, 32, cy, 10.5f, 4.7f, 5, -PG_PI * 0.5f, A(78, 64, 40));
    }
    return finish(im);
}

static PG_Tex paint_poster_l(void)            /* strongman poster: dumbbell, lightning, stars - no words */
{
    PG_Image *im = pg_img_new(64, 128, 0xFF000000u);
    pg_img_gradient_v(im, 0, 0, 64, 128, A(150, 28, 32), A(84, 14, 28));
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) {
        float dx = (float)x - 32.0f, dy = (float)y - 62.0f;
        float a = atan2f(dy, dx) * (12.0f / PG_PI), r = sqrtf(dx * dx + dy * dy);
        uint32_t p = im->px[y * 64 + x];
        float k = (((int)floorf(a)) & 1) ? 1.18f : 0.92f;
        k *= 0.8f + 0.2f * clampf(1.2f - r / 70.0f, 0, 1);
        im->px[y * 64 + x] = A(((p >> 16) & 255) * k, ((p >> 8) & 255) * k, (p & 255) * k);
    }
    pg_img_disc(im, 32, 62, 22.0f, A(250, 196, 50));
    pg_img_disc(im, 32, 62, 19.0f, A(30, 36, 100));
    pg_img_line(im, 14, 62, 50, 62, 4.0f, A(190, 196, 212));
    pg_img_disc(im, 14, 62, 9.0f, A(20, 20, 26)); pg_img_disc(im, 50, 62, 9.0f, A(20, 20, 26));
    pg_img_disc(im, 14, 62, 5.0f, A(60, 62, 76)); pg_img_disc(im, 50, 62, 5.0f, A(60, 62, 76));
    pg_img_disc(im, 21, 62, 6.0f, A(40, 40, 50)); pg_img_disc(im, 43, 62, 6.0f, A(40, 40, 50));
    pg_img_line(im, 32, 10, 25, 24, 3.0f, A(255, 222, 60)); pg_img_line(im, 25, 24, 34, 24, 3.0f, A(255, 222, 60)); pg_img_line(im, 34, 24, 28, 38, 3.0f, A(255, 222, 60));
    pg_img_line(im, 32, 90, 39, 104, 3.0f, A(255, 222, 60)); pg_img_line(im, 39, 104, 30, 104, 3.0f, A(255, 222, 60)); pg_img_line(im, 30, 104, 36, 118, 3.0f, A(255, 222, 60));
    pg_img_star(im, 10, 18, 5.0f, 2.2f, 5, -PG_PI * 0.5f, A(255, 222, 60)); pg_img_star(im, 54, 18, 5.0f, 2.2f, 5, -PG_PI * 0.5f, A(255, 222, 60));
    pg_img_star(im, 10, 108, 5.0f, 2.2f, 5, -PG_PI * 0.5f, A(255, 222, 60)); pg_img_star(im, 54, 108, 5.0f, 2.2f, 5, -PG_PI * 0.5f, A(255, 222, 60));
    pg_img_frame(im, 0, 0, 64, 128, 3, A(214, 160, 44));
    marquee(im, 64, 128);
    return finish(im);
}

static PG_Tex paint_sun(void)                 /* sunburst backboard behind the tower */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (float)x - 32.0f, dy = 52.0f - (float)y;
            float a = atan2f(dx, dy) * (14.0f / PG_PI), r = sqrtf(dx * dx + dy * dy);
            bool par = ((int)floorf(a) & 1) != 0;
            float cr = par ? 118 : 160, cg = par ? 24 : 44, cb = par ? 36 : 40;
            float k = (0.62f + 0.55f * clampf(1.3f - r / 60.0f, 0, 1)) * (0.94f + 0.08f * rn(x, y, 13));
            if (fabsf(r - 38.0f) < 1.2f) { cr = 230; cg = 170; cb = 50; }
            im->px[y * 64 + x] = A(cr * k, cg * k, cb * k);
        }
    pg_img_frame(im, 0, 0, 64, 64, 3, A(214, 160, 44));
    pg_img_frame(im, 3, 3, 58, 58, 1, A(70, 20, 20));
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_grid(float hw, float hh, int nx, int ny)
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * (ny + 1), nx * ny * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = -hw + 2 * hw * (float)i / (float)nx; v->y = hh - 2 * hh * (float)j / (float)ny; v->z = 0;
            v->nx = 0; v->ny = 0; v->nz = 1;
            v->u = (float)i / (float)nx; v->v = (float)j / (float)ny;
            v->c = pg_rgb(255, 255, 255);
        }
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
        }
    m->nv = vi; m->ni = ii;
    return m;
}

/* A padded disc facing +z: domed face with planar uv, rounded rim, side wall.  Origin on the face centre. */
static PG_Mesh *make_pad(void)
{
    enum { S = 20, NR = 8 };
    static const float rad[NR] = { 0.0f, 0.42f, 0.74f, 0.93f, 1.0f, 1.04f, 1.04f, 0.88f };
    static const float zz[NR]  = { 2.6f, 2.2f, 1.2f, 0.3f, -0.8f, -3.0f, -12.0f, -13.0f };
    PG_Mesh *m = pg_mesh_new(NR * S, (NR - 1) * S * 6);
    int vi = 0, ii = 0;
    for (int r = 0; r < NR; r++) {
        int p = r > 0 ? r - 1 : 0, q = r < NR - 1 ? r + 1 : r;
        float dr = (rad[q] - rad[p]) * PAD_R, dz = zz[q] - zz[p];
        float nr = -dz, nz = dr, nl = sqrtf(nr * nr + nz * nz);
        nr /= nl; nz /= nl;
        for (int i = 0; i < S; i++) {
            float a = (float)i / (float)S * PG_TAU, ca = cosf(a), sa = sinf(a);
            PG_Vertex *v = &m->v[vi++];
            float R = fminf(rad[r], 1.0f);
            v->x = rad[r] * PAD_R * ca; v->y = rad[r] * PAD_R * sa; v->z = zz[r];
            v->nx = nr * ca; v->ny = nr * sa; v->nz = nz;
            v->u = 0.5f + 0.5f * (R < 1.0f ? R : 0.99f) * ca; v->v = 0.5f - 0.5f * (R < 1.0f ? R : 0.99f) * sa;
            v->c = pg_rgb(255, 255, 255);
        }
    }
    for (int r = 0; r < NR - 1; r++)
        for (int i = 0; i < S; i++) {
            int i2 = (i + 1) % S;
            int a = r * S + i, b = r * S + i2, c = (r + 1) * S + i, d = (r + 1) * S + i2;
            if (r == 0) { m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d; continue; }
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static void setup_round(int round);

static void init(void)
{
    static const float bell[] = { 15.0f, -26.0f, 15.8f, -24.6f, 13.8f, -23.2f, 11.0f, -17.0f, 8.8f, -10.0f, 7.0f, -5.0f, 4.0f, -1.6f, 1.6f, 0.0f };
    static const float puck[] = { 0.5f, -3.2f, 6.6f, -3.2f, 8.0f, -1.6f, 8.0f, 1.6f, 6.6f, 3.2f, 0.5f, 3.2f };
    static const float rocket[] = { 0.5f, -7.0f, 3.2f, -6.0f, 4.2f, -2.0f, 4.0f, 3.0f, 3.0f, 7.0f, 1.6f, 10.0f, 0.1f, 12.0f };
    static const float chute[] = { 0.1f, 10.0f, 7.0f, 9.0f, 12.0f, 5.0f, 13.5f, 0.0f, 9.0f, -1.0f };
    static const float pillar[] = { 6.5f, 0.0f, 6.5f, 124.0f, 7.8f, 126.0f, 7.8f, 129.0f, 5.0f, 133.0f, 0.1f, 137.0f };
    g_sun = make_grid(84.0f, 92.0f, 6, 6);
    g_board = make_grid(BOARD_HW, (BOARD_T - BOARD_B) * 0.5f, 2, 10);
    g_panel = make_grid(23.0f, PANEL_HH, 2, 5);
    g_pad = make_pad();
    g_box = pg_mesh_bevel_box(0.5f, 0.5f, 0.5f, 0.05f);
    g_post = pg_mesh_cylinder(2.2f, 56.0f, 10);
    g_cap = pg_mesh_sphere(3.4f, 10, 7);
    g_bell = mw_mesh_lathe(bell, 8, 16, true, true);
    g_clap = pg_mesh_sphere(3.2f, 8, 6);
    g_puck = mw_mesh_lathe(puck, 6, 16, true, true);
    g_rocket = mw_mesh_lathe(rocket, 7, 10, true, true);
    g_chute = mw_mesh_lathe(chute, 5, 12, false, false);
    g_pillar = mw_mesh_lathe(pillar, 6, 12, true, true);
    g_handle = pg_mesh_cylinder(2.4f, 46.0f, 10);
    g_head = pg_mesh_cylinder(11.0f, 15.0f, 14);
    g_hub = pg_mesh_sphere(6.0f, 10, 7);
    t_board = paint_board(); t_pad = paint_pad(false); t_padg = paint_pad(true); t_stripes = paint_stripes();
    t_brass = paint_brass(); t_pr = paint_poster_r(); t_pl = paint_poster_l(); t_sun = paint_sun();
    memset(g_t, 0, sizeof g_t);
    memset(g_lamp, 0, sizeof g_lamp); memset(g_lamp_pop, 0, sizeof g_lamp_pop);
    g_clock = 0; g_round = 0; g_phase = P_PLAY; g_gy = 0; g_lamps = 0; g_miss = 0; g_pending = false; g_active = false;
    g_chase = 0; g_idle = 0; g_snd_cd = 0; g_dull_cd = 0; g_slam_cd = 0;
    setup_round(0);
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_sun, &g_board, &g_panel, &g_pad, &g_box, &g_post, &g_cap, &g_bell, &g_clap, &g_puck, &g_rocket,
                        &g_chute, &g_pillar, &g_handle, &g_head, &g_hub };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ rounds */
static void setup_round(int round)
{
    g_round = round;
    g_variant = round % 5;
    g_trim = (round / 5) % 4;
    g_nt = g_variant == 2 ? 2 : 1;
    g_cw = g_variant == 1 ? 86.0f : g_variant == 2 ? 78.0f : 42.0f;
    memset(g_t, 0, sizeof g_t);
    for (int i = 0; i < g_nt; i++) {
        g_t[i].tx = g_nt == 1 ? 0.0f : (i ? 40.0f : -40.0f);
        g_t[i].pad_x = g_t[i].tx;
        g_t[i].s_scale = g_nt == 1 ? 1.0f : 0.84f;
        g_t[i].bell_a = 0; g_t[i].sway = pg_randf() * 6.0f;
    }
    g_lamps = 0; g_miss = 0; g_pending = false;
    g_idle = 0;
}

static float full_frac(void)
{
    float f = 0.28f + 0.03f * (float)g_lamps;
    if (g_miss >= 4) f += fminf(0.45f, 0.10f * (float)(g_miss - 3));
    return f;
}

/* ------------------------------------------------------------------ the strike */
static void ring_bell(Tower *t)
{
    PG_V3 bp = bell_pos(t);
    t->bell_v += 9.0f;
    t->rung = true;
    mw_fx_stars(pg_v3(bp.x, bp.y - 4, bp.z + 10), 16, C(255, 214, 80));
    mw_fx_confetti(pg_v3(bp.x, bp.y - 6, bp.z + 10), t->rainbow ? 44 : 22);
    mw_fx_ring(pg_v3(bp.x, bp.y, bp.z + 10), 44.0f, C(255, 214, 90));
    mw_cheer(pg_v3(bp.x, bp.y - 8, bp.z + 12));
    if (g_active && !t->silent) {
        pg_sfx_chime(10, 0.45f);
        pg_tone(PG_WAVE_BELL, 1244.0f, 1190.0f, 1100.0f, 0.32f);
    }
    if (!t->silent) {
        g_chase = 2.0f;
        g_miss = 0;
        if (g_lamps < 5 && g_phase == P_PLAY) {
            g_lamp_pop[g_lamps] = 1.0f;
            mw_fx_stars(pg_v3(PANEL_X, lamp_y(g_lamps), Z0 + 2.0f), 9, C(255, 220, 90));
            g_lamps++;
            if (g_lamps == 5) { g_pending = true; g_win_t = 0; }
        }
    }
}

static void peak(Tower *t)
{
    t->h = t->hp;
    t->pt = 0;
    if (t->full) {
        ring_bell(t);
        if (g_variant == 4) { t->ps = PS_FLY; return; }
        t->hang = 0.9f;
    } else {
        int zone = t->hp >= E_ZONE[4] ? 4 : t->hp >= E_ZONE[3] ? 3 : t->hp >= E_ZONE[2] ? 2 : t->hp >= E_ZONE[1] ? 1 : 0;
        t->zglow[zone] = 1.0f;
        t->hang = 0.45f;
        if (g_active && !t->silent) pg_sfx_chime(2 + zone * 2, 0.30f);
        if (zone == 4) {
            PG_V3 p = pg_v3(t->tx, zone_y(t->hp), Z0 + 12.0f);
            mw_fx_stars(p, 7, C(255, 214, 80));
            if (g_active && !t->silent) pg_sfx_sparkle(0.22f);
        }
    }
    t->ps = PS_HANG;
}

static void run_start(Tower *t, float hp, bool full, bool rainbow, bool silent)
{
    if (hp <= t->h + 0.04f) return;
    t->h0 = t->h; t->hp = hp; t->full = full; t->rainbow = rainbow; t->silent = silent;
    t->ps = PS_RISE; t->pt = 0; t->rung = false;
    t->dur = 0.26f + 0.62f * (hp - t->h0);
    if (g_active && !silent) pg_tone(PG_WAVE_TRI, 220.0f + 160.0f * t->h0, 260.0f + 700.0f * hp, t->dur * 1000.0f, 0.10f);
}

static void hit_pad(Tower *t, float l, MwBall *b, PG_V3 n, float d)
{
    g_idle = 0;
    bool fresh = g_slam_cd <= 0;
    t->press = 1.0f;
    if (fresh && g_active) {
        pg_sfx_thud(0.50f);
        pg_tone(PG_WAVE_SINE, 118.0f, 58.0f, 190.0f, 0.30f);
    }
    g_slam_cd = 0.07f;
    float frac = l / PAD_R, f = full_frac();
    bool gold = g_variant == 3 && l <= GOLD_R;
    bool full = gold || frac <= f;
    float s = 1.0f;
    if (!full) {
        s = 0.92f - 0.57f * clampf((frac - f) / (1.0f - f), 0, 1) + pg_rand_range(-0.04f, 0.04f);
        s = clampf(s, 0.35f, 0.95f);
    }
    float hp = 0.12f + 0.88f * s;
    if (t->ps == PS_IDLE || t->ps == PS_HANG || t->ps == PS_FALL) {
        if (hp > t->h + 0.04f) {
            if (!full) g_miss++;
            run_start(t, hp, full, gold, false);
            if (gold && g_active) pg_sfx_sparkle(0.30f);
        }
    }
    t->shim = fmaxf(t->shim, 0.5f);
    b->p = pg_v3_add(b->p, pg_v3_scale(n, b->r * 0.9f - d));
    float vn = pg_v3_dot(b->v, n);
    b->v = pg_v3_sub(b->v, pg_v3_scale(n, 1.3f * vn));
    b->v = pg_v3_scale(b->v, 0.45f);
    if (b->v.y > 60.0f) b->v.y = 60.0f;
    b->hits++;
}

static void run_update(Tower *t, float dt)
{
    switch (t->ps) {
    case PS_RISE: {
        t->pt += dt;
        float u = clampf(t->pt / t->dur, 0, 1), e = 1.0f - (1.0f - u) * (1.0f - u);
        t->h = lerpf(t->h0, t->hp, e);
        if (u >= 1.0f) peak(t);
    } break;
    case PS_HANG:
        t->pt += dt; t->h = t->hp;
        if (t->pt >= t->hang) { t->ps = PS_FALL; t->pt = 0; }
        break;
    case PS_FALL: {
        t->pt += dt;
        float u = clampf(t->pt / (0.55f + 0.7f * t->hp), 0, 1);
        t->h = t->hp * (1.0f - u * u);
        if (u >= 1.0f) { t->h = 0; t->ps = PS_IDLE; t->pt = 0; }
    } break;
    case PS_FLY: {
        t->pt += dt;
        float u = t->pt / 0.8f;
        t->h = 1.0f + 4.5f * u * u;
        if (u >= 1.0f) { t->ps = PS_CHUTE; t->pt = 0; }
    } break;
    case PS_CHUTE: {
        t->pt += dt;
        float u = clampf(t->pt / 3.0f, 0, 1);
        t->h = 1.0f + 4.5f * (1.0f - u);
        if (u >= 1.0f) { t->h = 1.0f; t->hp = 1.0f; t->ps = PS_HANG; t->hang = 0.25f; t->pt = 0; }
    } break;
    default: break;
    }
}

/* ------------------------------------------------------------------ update */
static float ease_out(float u) { u = clampf(u, 0, 1); return 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u); }

static void update(bool active)
{
    const float dt = PG_DT;
    g_active = active;
    g_clock += dt;
    if (g_slam_cd > 0) g_slam_cd -= dt;
    if (g_dull_cd > 0) g_dull_cd -= dt;
    if (g_chase > 0) g_chase -= dt;
    for (int k = 0; k < 5; k++) {
        float target = k < g_lamps ? 1.0f : 0.0f;
        g_lamp[k] += (target - g_lamp[k]) * clampf(dt * 8.0f, 0, 1);
        g_lamp_pop[k] = fmaxf(0.0f, g_lamp_pop[k] - dt * 2.2f);
    }
    for (int i = 0; i < g_nt; i++) {
        Tower *t = &g_t[i];
        t->pad_x = pad_x_at(t, g_clock);
        t->press = fmaxf(0.0f, t->press - dt * 4.5f);
        t->shim = fmaxf(0.0f, t->shim - dt * 1.6f);
        run_update(t, dt);
        for (int z = 0; z < 5; z++) t->zglow[z] = fmaxf(0.0f, t->zglow[z] - dt * 0.7f);
        float acc = -70.0f * t->bell_a - 2.6f * t->bell_v;
        t->bell_v += acc * dt;
        t->bell_a += t->bell_v * dt;
        for (int k = 0; k < NB; k++) {
            float yb = (Y_LO - 4.0f) + (float)k * (Y_HI - Y_LO + 12.0f) / (float)(NB - 1);
            float hb = (yb - Y_LO) / (Y_HI - Y_LO);
            if (t->ps != PS_IDLE && t->h >= hb - 0.02f) t->bulb[k] = 1.0f;
            else t->bulb[k] = fmaxf(0.0f, t->bulb[k] - dt * 2.5f);
        }
        if (t->rb > 0) t->rb -= dt;
        if (t->ps == PS_RISE && t->rainbow) t->rb = 0.8f;
    }
    if (!active) return;
    g_idle += dt;
    if (g_idle > 9.0f && g_phase == P_PLAY && g_t[0].ps == PS_IDLE) {      /* a silent little hop to say "hit me" */
        run_start(&g_t[0], 0.46f, false, false, true);
        g_idle = 4.0f;
    }
    switch (g_phase) {
    case P_PLAY:
        if (g_pending) {
            g_win_t += dt;
            if (g_win_t > 1.3f) { mw_prize(pg_v3(0.0f, 200.0f, Z0 + 14.0f)); g_phase = P_WIN; g_win_t = 0; g_pending = false; }
        }
        break;
    case P_WIN:
        g_win_t += dt;
        if ((g_win_t > 1.2f && !mw_prize_busy()) || g_win_t > 8.0f) { g_phase = P_SINK; g_pt = 0; }
        break;
    case P_SINK:
        g_pt += dt;
        g_gy = -150.0f * ease_out(g_pt / 0.8f);
        if (g_pt >= 0.8f) { setup_round(g_round + 1); g_gy = -150.0f; g_phase = P_RISE; g_pt = 0; pg_sfx_whoosh(0.14f); }
        break;
    case P_RISE:
        g_pt += dt;
        g_gy = -150.0f * (1.0f - ease_out(g_pt / 1.0f));
        if (g_pt >= 1.0f) { g_gy = 0; g_phase = P_PLAY; g_pt = 0; g_idle = 0; }
        break;
    }
}

/* ------------------------------------------------------------------ ball and aim */
static void dull_ring(Tower *t, float speed)
{
    t->shim = 1.0f;
    t->bell_v += 0.6f;
    if (g_dull_cd <= 0 && speed > 60.0f) {
        g_dull_cd = 0.25f;
        pg_sfx_thud(0.28f);
        pg_tone(PG_WAVE_BELL, 330.0f, 300.0f, 260.0f, 0.12f);
    }
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    if (g_phase != P_PLAY || g_gy < -2.0f) return;
    PG_V3 n = pad_n();
    for (int i = 0; i < g_nt; i++) {
        Tower *t = &g_t[i];
        PG_V3 rel = pg_v3_sub(b->p, pad_c(t));
        float d = pg_v3_dot(rel, n);
        if (d < b->r * 0.9f && d > -9.0f && pg_v3_dot(b->v, n) < 0.0f) {
            PG_V3 q = pg_v3_sub(rel, pg_v3_scale(n, d));
            float l = pg_v3_len(q);
            if (l < PAD_R + b->r * 0.6f) { hit_pad(t, l, b, n, d); return; }
        }
    }
    for (int i = 0; i < g_nt; i++) {
        Tower *t = &g_t[i];
        PG_V3 imp;
        if (mw_ball_vs_sphere(b, pg_v3(t->tx, BELL_Y, Z0 + 4.0f), BELL_R * t->s_scale, 0.35f, &imp)) {
            t->bell_v += 5.0f;
            if (g_slam_cd <= 0) { pg_sfx_chime(8, 0.22f); g_slam_cd = 0.15f; }
            g_idle = 0;
            return;
        }
        float hw = POST_X + 3.0f;
        if (mw_ball_vs_box(b, pg_v3(t->tx - hw, 84.0f, Z0 - 6.0f), pg_v3(t->tx + hw, 212.0f, Z0 + 6.0f), 0.3f, &imp)) {
            dull_ring(t, pg_v3_len(imp));
            return;
        }
    }
    if (mw_ball_vs_box(b, pg_v3(-g_cw, 0.0f, Z0 - 16.0f), pg_v3(g_cw, 84.0f, Z0 + 16.0f), 0.3f, NULL)) dull_ring(&g_t[0], 100.0f);
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (g_phase != P_PLAY || g_gy < -2.0f) return false;
    PG_V3 n = pad_n();
    float best = 1e30f;
    bool found = false;
    PG_V3 res = pg_v3(0, 0, 0);
    for (int i = 0; i < g_nt; i++) {                                /* pad: a generous disc, with the slide led */
        const Tower *t = &g_t[i];
        PG_V3 c = pad_c(t);
        float den = pg_v3_dot(rd, n);
        if (den > -0.05f) continue;
        float tt = pg_v3_dot(pg_v3_sub(c, ro), n) / den;
        if (tt < 20.0f) continue;
        c.x = pad_x_at(t, g_clock + tt / 900.0f);
        tt = pg_v3_dot(pg_v3_sub(c, ro), n) / den;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, tt));
        PG_V3 v = pg_v3_sub(q, c);
        float l = pg_v3_len(v);
        if (l > 1.5f * PAD_R) continue;
        if (l / PAD_R < best) {
            best = l / PAD_R; found = true;
            if (l > 0.95f * PAD_R) v = pg_v3_scale(v, 0.95f * PAD_R / l);
            res = pg_v3_add(pg_v3_add(c, v), pg_v3_scale(n, 3.5f));
        }
    }
    if (found) { *hit = res; return true; }
    for (int i = 0; i < g_nt; i++) {                                /* bell */
        const Tower *t = &g_t[i];
        PG_V3 c = pg_v3(t->tx, BELL_Y, Z0 + 4.0f);
        float R = BELL_R * t->s_scale;
        PG_V3 oc = pg_v3_sub(c, ro);
        float tc = pg_v3_dot(oc, rd);
        if (tc < 20.0f) continue;
        PG_V3 d = pg_v3_sub(pg_v3_add(ro, pg_v3_scale(rd, tc)), c);
        float dist = pg_v3_len(d);
        if (dist > 1.4f * R) continue;
        if (dist > 0.7f * R) d = pg_v3_scale(d, 0.7f * R / dist);
        float hz = sqrtf(fmaxf(R * R - pg_v3_dot(d, d), 4.0f));
        *hit = pg_v3_sub(pg_v3_add(c, d), pg_v3_scale(rd, hz));
        return true;
    }
    for (int i = 0; i < g_nt; i++) {                                /* lower tower and cabinet: the pad takes it */
        const Tower *t = &g_t[i];
        float tt;
        bool on = mw_ray_box(ro, rd, pg_v3(t->tx - 33.0f, 84.0f, Z0 - 6.0f), pg_v3(t->tx + 33.0f, 150.0f, Z0 + 6.0f), &tt) ||
                  mw_ray_box(ro, rd, pg_v3(-g_cw, 0.0f, Z0 - 16.0f), pg_v3(g_cw, 84.0f, Z0 + 16.0f), &tt);
        if (!on) continue;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, tt));
        PG_V3 c = pad_c(t);
        float ox = clampf((q.x - c.x) * 0.5f, -0.7f * PAD_R, 0.7f * PAD_R);
        *hit = pg_v3_add(pg_v3(c.x + ox, c.y, c.z), pg_v3_scale(n, 3.5f));
        return true;
    }
    return false;
}

static PG_V3 hint(void)
{
    PG_V3 c = pad_c(&g_t[0]);
    return pg_v3(c.x, c.y + 2.0f, c.z + 2.0f);
}

/* ------------------------------------------------------------------ drawing */
static void bulb_color(float b, PG_Color *c, float *glow)
{
    *c = cmix(C(120, 64, 22), C(255, 240, 170), clampf(b, 0, 1));
    *glow = b;
}

static void draw_tower(const Tower *t, bool detail)
{
    const float gy = g_gy, tx = t->tx, S = t->s_scale;
    PG_Color trim = TRIM[g_trim];
    PG_Color white = pg_rgb(255, 255, 255);
    PG_M4 m;
    float shake = t->shim * 0.4f * sinf(g_clock * 38.0f);
    /* posts, crown */
    for (int s = -1; s <= 1; s += 2) {
        m = T3(tx + (float)s * POST_X, 154.0f + gy, Z0 + 3.0f);
        mw_mesh(g_post, mw_tex(MW_TEX_PAINT), &m, trim, 0);
        m = T3(tx + (float)s * POST_X, 208.0f + gy, Z0 + 3.0f);
        mw_mesh(g_cap, t_brass, &m, white, 0);
    }
    m = MM(T3(tx, 216.0f + gy, Z0 + 3.0f), pg_m4_scale(2.0f * POST_X + 8.0f, 6.0f, 7.0f));
    mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, trim, 0);
    m = MM(T3(tx, 222.0f + gy, Z0 + 3.0f), pg_m4_scale(2.0f * POST_X - 12.0f, 7.0f, 6.0f));
    mw_mesh(g_box, t_stripes, &m, white, 0);
    /* bell */
    {
        float a = t->bell_a + (detail ? 0.03f * sinf(g_clock * 1.3f + t->sway) : 0.0f) + shake * 0.02f;
        float sc = 0.85f * S;
        m = MM(T3(tx, BELL_PIV + gy, Z0 + 4.0f), MM(pg_m4_rot_z(a), pg_m4_scale(sc, sc, sc)));
        mw_mesh(g_bell, t_brass, &m, white, 0);
        PG_M4 mc = MM(T3(tx, BELL_PIV + gy, Z0 + 4.0f), MM(pg_m4_rot_z(a), MM(T3(0, -26.5f * sc, 0), pg_m4_scale(sc, sc, sc))));
        mw_mesh(g_clap, t_brass, &mc, white, 0);
        if (detail) mw_shine(pg_v3(tx - 5.0f * sc, BELL_PIV - 14.0f * sc + gy, Z0 + 14.0f * sc), 9.0f * sc, 0.4f);
    }
    /* puck / rocket */
    {
        bool rocket = g_variant == 4;
        float yp = Y_LO + t->h * (Y_HI - Y_LO) + gy;
        float xs = t->ps == PS_CHUTE ? 5.0f * sinf(t->pt * 2.3f) * (1.0f - t->pt / 3.0f) : 0.0f;
        if (yp < 232.0f) {
            if (rocket) {
                float tilt = t->ps == PS_CHUTE ? 0.12f * sinf(t->pt * 2.3f) : 0.0f;
                m = MM(T3(tx + xs, yp + 2.0f * S, Z0 + 8.0f), MM(pg_m4_rot_z(tilt), pg_m4_scale(S, S, S)));
                mw_mesh(g_rocket, mw_tex(MW_TEX_PAINT), &m, C(236, 52, 56), 0);
                if (t->ps == PS_CHUTE) {
                    float u = t->pt / 3.0f, cs = u > 0.9f ? (1.0f - u) * 10.0f : 1.0f;
                    PG_M4 mp = MM(T3(tx + xs - 6.0f * tilt, yp + 14.0f * S, Z0 + 8.0f), pg_m4_scale(1.6f * cs, 1.4f * cs, 1.6f * cs));
                    mw_mesh(g_chute, t_stripes, &mp, white, PG3D_TWOSIDED);
                }
                if (t->ps == PS_RISE || t->ps == PS_FLY)
                    mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tx, yp - 10.0f, Z0 + 10.0f), 18.0f, 24.0f, 0, pg_rgba(255, 170, 60, 200), PG3D_ADDITIVE);
            } else {
                m = MM(T3(tx, yp, Z0 + 7.0f), MM(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(S * 1.05f, S, S * 1.05f)));
                mw_mesh(g_puck, mw_tex(MW_TEX_METAL), &m, C(236, 240, 252), 0);
            }
            if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tx, yp, Z0 + 11.0f), 16.0f, 16.0f, 0, pg_rgba(255, 244, 200, (uint8_t)(70 + 90 * (t->ps == PS_RISE))), PG3D_ADDITIVE);
        }
        if (detail && t->rb > 0.0f)
            for (int k = 1; k <= 9; k++) {
                float a = clampf(t->rb / 0.8f, 0, 1) * (1.0f - (float)k * 0.09f);
                PG_Color rc = RAINBOW[k % 7];
                mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tx, yp - 4.5f * (float)k, Z0 + 9.0f), 12.0f, 12.0f, 0,
                          pg_rgba(rc.r, rc.g, rc.b, (uint8_t)(230 * a)), PG3D_ADDITIVE);
            }
    }
    /* bulbs up both posts + zone glows */
    if (detail) {
        for (int k = 0; k < NB; k++) {
            float yb = (Y_LO - 4.0f) + (float)k * (Y_HI - Y_LO + 12.0f) / (float)(NB - 1);
            float idle = 0.30f + 0.2f * fmaxf(0.0f, sinf(g_clock * 1.8f - (float)k * 0.55f));
            float b = fmaxf(idle, t->bulb[k]);
            if (g_chase > 0.0f) b = fmaxf(b, 0.5f + 0.5f * sinf(g_clock * 9.0f - (float)k * 0.9f));
            b = fmaxf(b, t->shim * (0.5f + 0.5f * sinf((float)k * 1.7f + g_clock * 12.0f)));
            PG_Color bc; float gl;
            bulb_color(b, &bc, &gl);
            for (int s = -1; s <= 1; s += 2) {
                PG_V3 p = pg_v3(tx + (float)s * POST_X, yb + gy, Z0 + 6.4f);
                mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 5.6f, 5.6f, 0, bc, PG3D_UNLIT);
                if (gl > 0.15f) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 11.0f + 8.0f * gl, 11.0f + 8.0f * gl, 0, pg_rgba(255, 210, 110, (uint8_t)(150 * gl)), PG3D_ADDITIVE);
            }
        }
        for (int z = 0; z < 5; z++) {
            if (t->zglow[z] < 0.03f) continue;
            float y = zone_y(0.5f * (E_ZONE[z] + E_ZONE[z + 1])) + gy;
            for (int s = -1; s <= 1; s += 2)
                mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tx + (float)s * (BOARD_HW * 20.0f / 32.0f), y, Z0 + 4.0f), 24.0f, 20.0f, 0, pg_rgba(255, 250, 200, (uint8_t)(210 * clampf(t->zglow[z], 0, 1))), PG3D_ADDITIVE);
        }
    }
    /* pad */
    {
        PG_V3 n = pad_n(), c = pad_c(t);
        float p = t->press, pulse = detail ? 1.0f + 0.015f * sinf(g_clock * 3.1f) : 1.0f;
        PG_V3 o = pg_v3_sub(c, pg_v3_scale(n, 7.0f * p));
        m = MM(T3(o.x, o.y + gy, o.z), MM(pg_m4_rot_x(-TILT), pg_m4_scale((1.0f + 0.07f * p) * pulse, (1.0f + 0.07f * p) * pulse, 1.0f - 0.35f * p)));
        mw_mesh(g_pad, g_variant == 3 ? t_padg : t_pad, &m, white, 0);
        PG_M4 mh = MM(T3(c.x, c.y - 10.0f + gy, c.z - 20.0f), pg_m4_scale(1.3f, 1.3f, 1.3f));
        mw_mesh(g_hub, mw_tex(MW_TEX_METAL), &mh, C(150, 156, 170), 0);
        if (detail && g_phase == P_PLAY) {                          /* an inviting glow on the bullseye, stronger when it is hard */
            float pk = 0.5f + 0.5f * sinf(g_clock * 2.6f);
            float k = (0.20f + 0.10f * pk) * (1.0f + 0.5f * clampf((float)(g_miss - 3), 0, 3));
            PG_V3 gp = pg_v3_add(pg_v3_add(c, pg_v3(0, gy, 0)), pg_v3_scale(n, 4.0f));
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), gp, 2.0f * PAD_R * full_frac() + 10.0f, 2.0f * PAD_R * full_frac() + 10.0f, 0,
                      pg_rgba(255, 230, 120, (uint8_t)(255 * clampf(k, 0, 0.8f))), PG3D_ADDITIVE);
        }
    }
}

static void draw_mallet(void)
{
    PG_M4 base = MM(T3(-118.0f, 88.0f, -76.0f), MM(pg_m4_rot_x(-0.30f), pg_m4_rot_z(0.10f)));
    PG_M4 m = MM(base, T3(0, 46.0f, 0));
    mw_mesh(g_handle, mw_tex(MW_TEX_PAINT), &m, C(238, 196, 30), 0);
    m = MM(base, MM(T3(0, 14.0f, 0), pg_m4_scale(1.15f, 0.3f, 1.15f)));
    mw_mesh(g_handle, mw_tex(MW_TEX_RUBBER), &m, C(34, 34, 40), 0);
    m = MM(base, MM(T3(0, 100.0f, 0), pg_m4_rot_z(PG_PI * 0.5f)));
    mw_mesh(g_head, mw_tex(MW_TEX_RUBBER), &m, C(40, 40, 48), 0);
    mw_shadow(-108.0f, 88.2f, -76.0f, 15.0f, 0.5f);
}

static void draw(bool active)
{
    PG_Color white = pg_rgb(255, 255, 255);
    PG_M4 m;
    /* background, in order */
    m = T3(0, 150.0f, Z0 - 20.0f);
    mw_mesh(g_sun, t_sun, &m, white, PG3D_BG);
    m = T3(-PANEL_X, PANEL_Y, Z0 - 8.0f);
    mw_mesh(g_panel, t_pl, &m, white, PG3D_BG);
    m = T3(PANEL_X, PANEL_Y, Z0 - 8.0f);
    mw_mesh(g_panel, t_pr, &m, white, PG3D_BG);
    for (int i = 0; i < g_nt; i++) {
        m = T3(g_t[i].tx, 0.5f * (BOARD_B + BOARD_T) + g_gy, Z0 + (g_nt == 1 ? 0.0f : 0.0f));
        if (g_nt == 2) m = MM(m, pg_m4_scale(1.0f, 1.0f, 1.0f));
        mw_mesh(g_board, t_board, &m, white, PG3D_BG);
    }
    /* star lamps on the poster */
    for (int k = 0; k < 5; k++) {
        float L = g_lamp[k];
        if (L < 0.03f) continue;
        float pop = 1.0f + 0.5f * g_lamp_pop[k];
        PG_V3 p = pg_v3(PANEL_X, lamp_y(k), Z0 - 6.0f);
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), p, 17.0f * pop * L, 17.0f * pop * L, active ? 0.08f * sinf(g_clock * 1.7f + (float)k) : 0.0f,
                  pg_rgba(255, 214, 60, 255), PG3D_UNLIT);
        if (active) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 30.0f * L, 30.0f * L, 0, pg_rgba(255, 210, 90, (uint8_t)(150 * L)), PG3D_ADDITIVE);
    }
    /* cabinet and trim */
    float gy = g_gy;
    m = MM(T3(0, 40.0f + gy, Z0), pg_m4_scale(2.0f * g_cw, 80.0f, 32.0f));
    mw_mesh(g_box, t_stripes, &m, white, 0);
    m = MM(T3(0, 83.0f + gy, Z0), pg_m4_scale(2.0f * g_cw + 6.0f, 6.0f, 38.0f));
    mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, TRIM[g_trim], 0);
    if (g_variant == 1) {                                           /* the rail the pad slides on */
        m = MM(T3(0, 86.5f + gy, Z0 + 19.5f), pg_m4_scale(2.0f * g_cw - 8.0f, 3.5f, 3.5f));
        mw_mesh(g_box, mw_tex(MW_TEX_METAL), &m, C(190, 196, 210), 0);
        m = MM(T3(g_t[0].pad_x, 88.0f + gy, Z0 + 20.0f), pg_m4_scale(20.0f, 8.0f, 8.0f));
        mw_mesh(g_box, mw_tex(MW_TEX_METAL), &m, C(150, 156, 170), 0);
    }
    for (int s = -1; s <= 1; s += 2) {                              /* striped barrier pillars */
        m = T3((float)s * (g_cw + 12.0f), 0.0f, Z0 + 22.0f);
        mw_mesh(g_pillar, t_stripes, &m, white, 0);
    }
    if (active) draw_mallet();
    else {
        PG_M4 base = MM(T3(-118.0f, 88.0f, -76.0f), MM(pg_m4_rot_x(-0.30f), pg_m4_rot_z(0.10f)));
        m = MM(base, T3(0, 46.0f, 0));
        mw_mesh(g_handle, mw_tex(MW_TEX_PAINT), &m, C(238, 196, 30), 0);
        m = MM(base, MM(T3(0, 100.0f, 0), pg_m4_rot_z(PG_PI * 0.5f)));
        mw_mesh(g_head, mw_tex(MW_TEX_RUBBER), &m, C(40, 40, 48), 0);
    }
    for (int i = 0; i < g_nt; i++) draw_tower(&g_t[i], active);
    if (active && g_t[0].ps == PS_IDLE && g_phase == P_PLAY && g_idle > 3.0f) { /* point at the pad */
        PG_V3 c = pad_c(&g_t[0]);
        float bob = 4.0f * sinf(g_clock * 4.0f);
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(c.x, c.y + 36.0f + bob, c.z + 10.0f), 12.0f, 12.0f, g_clock, pg_rgba(255, 214, 60, 230), PG3D_UNLIT);
    }
}

static void enter(void) { g_idle = 0; }

const MwBooth mw_booth_striker = {
    "striker",
    { { 220, 40, 40, 255 }, { 250, 210, 60, 255 }, { 30, 70, 110, 255 }, { 150, 30, 30, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 150, 120 }, { 0, 148, -300 }, 48.0f }
};

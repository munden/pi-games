/* booth_bounce.c - BOUNCE-A-BALL (the arcade "bounce it up into the holes" unit).
 *
 * The real thing (photo bounce-1): a deep blue arcade cabinet.  Low in front lies a tilted blue bounce pad printed with a
 * circus-tent sunburst; behind it stands an upright target board with round holes ringed by spiky yellow-orange sunbursts and
 * a striped circus tent in the middle.  You throw an orange ball DOWN onto the pad so it bounces UP into a hole.
 *
 * Ours: a 200 x 88 cm pad (tilted 17 degrees, painted at init, it dents under every bounce and in one round rocks) and a
 * 280 x 106 cm painted board with five round holes (a raised ring, a spiky sunburst rim that spins and glows when the hole is
 * lit, a dark cavity), a striped tent roof whose two flaps swing open for the prize, chasing bulbs and dark blue rails.
 *
 * Play: every throw is an orange ball and every throw is a BOUNCE shot.  aim() picks the hole the child pointed at (or the
 * hole that goes with the spot of the pad they pointed at) and returns a point on the pad; in ball() the ball squashes on the
 * pad and leaves on an arc that reaches the hole in about half a second.  About 80 % go in: the ball drops into the cavity,
 * the rim spins and the hole stays lit.  The rest clunk off the rim, bounce once more on the pad and roll off the front.
 * All holes lit: the tent opens, stars burst out, prize.  Then the lights go out in a chase and the balls roll out again.
 * Rounds (twist = round % 5):  0 five holes   1 two holes wear a lid that opens and shuts slowly   2 the pad rocks
 *   3 a small golden hole high in the middle that needs a double bounce (pad, then a springboard on the board edge)
 *   4 seven smaller holes.   The rim colours change every cycle of five.
 * If no hole has been lit for 30 s every bounce goes in.  Booth space, cm.  No allocation after init; all state static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define BZ        (-182.0f)             /* front face of the board */
#define BOARD_X   140.0f
#define BOARD_TOP 206.0f
#define BOARD_BOT 100.0f
#define BW        384                   /* painted board, pixels */
#define BH        128
#define NHOLE     8
#define GOLD      7
#define NREG      7
#define PADL      88.0f                 /* pad surface length (front edge to back edge) */
#define PADW      100.0f                /* half width */
#define PAD_CY    90.5f                 /* the pad's pivot, middle of the surface */
#define PAD_CZ    (-104.0f)
#define PAD_TH0   0.2967f               /* 17 degrees */
#define NPEND     8
#define NDENT     3
#define NSW       8
#define NRET      7
#define NBULB_T   15
#define NBULB_S   6

typedef struct {
    float x, y, R, tx, ty, tR;          /* current and target place, cm */
    float act, act_to;                  /* scale 0..1: the hole exists */
    bool  lit;
    float glow;                         /* 0..1 smoothed lit */
    float spin, spinv;
    float shake;                        /* rim clunk wobble 1..0 */
    bool  lid_on;
    float lid_ph, lidv;                 /* phase offset of the lid cycle, drawn lid 0 open .. 1 shut */
    float off_in;                       /* chase: seconds until this hole goes dark (<0 = not waiting) */
} Hole;

typedef struct { bool used; PG_V3 target; int hole; } Pend;
typedef struct {
    uint32_t serial;
    int   stage;                        /* 0 first flight, 1 bounced toward a hole, 2 bounced toward a springboard, 3 free */
    int   hole;
    bool  in;                           /* planned to go in (the lips then guide it) */
    float t, T1;
    PG_V3 spb;
    float sqt;                          /* squash timer, seconds left */
} BS;
typedef struct { bool live; float x, y, R; float t; PG_V3 p0; } Sw;
typedef struct { bool live; float x, s, vs, wait, fy, vy; float roll; int phase; } Ret;
typedef struct { float x, sf, t; bool live; } Dent;

enum { PH_PLAY, PH_WIN, PH_CLEAR };

static Hole  g_h[NHOLE];
static Pend  g_pend[NPEND];
static int   g_pend_n;
static BS    g_bs[MW_MAX_BALLS];
static Sw    g_sw[NSW];
static Ret   g_ret[NRET];
static Dent  g_dent[NDENT];
static int   g_dent_n;
static float g_clock, g_th, g_rock, g_rock_to, g_flap, g_flap_rest, g_gold_k, g_spb_t[2], g_boing_cool, g_clunk_cool, g_chime_cool;
static int   g_round, g_phase, g_miss, g_lit_n, g_cycle;
static float g_phase_t, g_since;
static bool  g_active;

static PG_Mesh *g_panel, *g_back, *g_side[2], *g_pad[2], *g_pad_lo[2], *g_star, *g_ring, *g_tube, *g_cap, *g_disc, *g_flapm;
static PG_Mesh *g_hdr, *g_post, *g_rail, *g_lip, *g_plate, *g_post_s, *g_sph, *g_sph_lo;
static PG_Tex t_board[3], t_pad[2], t_flap, t_cab;

/* rim palettes per cycle: ring, unlit star, lit star */
static const uint8_t PAL[5][9] = {
    { 255, 214, 60,  250, 128, 28,  255, 226, 90 },     /* yellow and orange */
    { 255, 90, 70,   236, 70, 48,   255, 200, 90 },     /* red */
    { 80, 212, 255,  50, 140, 226,  210, 250, 255 },    /* ice blue */
    { 96, 224, 84,   46, 150, 70,   214, 255, 110 },    /* green */
    { 244, 96, 190,  190, 60, 150,  255, 170, 235 },    /* magenta */
};

/* ------------------------------------------------------------------ helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rn(int x, int y, uint32_t s) { return (float)(hsh(x, y, s) & 0xFFFF) / 65535.0f; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)clampf((float)r, 0, 255), (uint8_t)clampf((float)g, 0, 255), (uint8_t)clampf((float)b, 0, 255)); }
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_V3 pad_c(void) { return pg_v3(0, PAD_CY, PAD_CZ); }
static PG_V3 pad_n(void) { return pg_v3(0, cosf(g_th), sinf(g_th)); }
static PG_V3 pad_up(void) { return pg_v3(0, sinf(g_th), -cosf(g_th)); }     /* along the surface, toward the back */
static PG_V3 pad_pt(float x, float sf)                                      /* surface point, sf = distance from the front edge */
{
    return pg_v3_add(pg_v3_add(pad_c(), pg_v3(x, 0, 0)), pg_v3_scale(pad_up(), sf - PADL * 0.5f));
}
static void pad_local(PG_V3 p, float *sf, float *dn)
{
    PG_V3 d = pg_v3_sub(p, pad_c());
    *sf = pg_v3_dot(d, pad_up()) + PADL * 0.5f;
    *dn = pg_v3_dot(d, pad_n());
}
static float pad_y_at(float z)
{
    float u = (PAD_CZ - z) / cosf(g_th);
    return PAD_CY + u * sinf(g_th);
}

/* ------------------------------------------------------------------ painting */
static void px_over(PG_Image *im, int x, int y, float r, float g, float b, float a)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || a <= 0.0f) return;
    uint32_t *p = &im->px[y * im->w + x];
    float dr = (float)((*p >> 16) & 255), dg = (float)((*p >> 8) & 255), db = (float)(*p & 255);
    a = a > 1 ? 1 : a;
    dr += (clampf(r, 0, 255) - dr) * a; dg += (clampf(g, 0, 255) - dg) * a; db += (clampf(b, 0, 255) - db) * a;
    *p = PG_ARGB(255, (uint32_t)dr, (uint32_t)dg, (uint32_t)db);
}
static void stripe3(int k, float *r, float *g, float *b)       /* blue, white, red */
{
    switch (((k % 3) + 3) % 3) {
    case 0: *r = 34; *g = 70; *b = 206; break;
    case 1: *r = 240; *g = 240; *b = 246; break;
    default: *r = 214; *g = 36; *b = 48; break;
    }
}

static float bpx(float cm) { return (cm + BOARD_X) * ((float)BW / (2.0f * BOARD_X)); }
static float bpy(float cm) { return (BOARD_TOP - cm) * ((float)BH / (BOARD_TOP - BOARD_BOT)); }
static float bps(float cm) { return cm * ((float)BW / (2.0f * BOARD_X)); }

static void paint_board(PG_Image *im)
{
    const float kx = (float)BW / (2.0f * BOARD_X), ky = (float)BH / (BOARD_TOP - BOARD_BOT);
    for (int j = 0; j < BH; j++)
        for (int i = 0; i < BW; i++) {
            float x = ((float)i + 0.5f) / kx - BOARD_X, y = BOARD_TOP - ((float)j + 0.5f) / ky;
            float t = clampf((BOARD_TOP - y) / (BOARD_TOP - BOARD_BOT), 0, 1);
            float gx = x / 150.0f, gy = (y - 150.0f) / 70.0f;
            float glow = clampf(1.0f - (gx * gx + gy * gy) * 0.8f, 0, 1);
            float r = lerpf(20, 8, t) + 38.0f * glow, g = lerpf(40, 18, t) + 54.0f * glow, b = lerpf(142, 78, t) + 80.0f * glow;
            im->px[j * im->w + i] = PG_ARGB(255, (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
        }
    /* sunburst rays from behind the tent */
    pg_img_star(im, bpx(0), bpy(150), bps(230), bps(26), 22, 0.1f, PG_ARGB(70, 90, 140, 255));
    pg_img_star(im, bpx(0), bpy(150), bps(230), bps(26), 22, 0.1f + PG_PI / 22.0f, PG_ARGB(46, 255, 214, 120));
    /* stars */
    for (int k = 0; k < 46; k++) {
        float x = -136.0f + 272.0f * rn(k, 1, 11), y = 102.0f + 100.0f * rn(k, 2, 11);
        float s = 0.9f + 1.4f * rn(k, 3, 11);
        pg_img_star(im, bpx(x), bpy(y), bps(s), bps(s * 0.42f), 5, rn(k, 4, 11) * 1.2f, PG_ARGB(230, 255, 224, 110));
    }
    /* firework bursts on both sides */
    static const float fw[4][2] = { { -122, 150 }, { 122, 152 }, { -128, 112 }, { 128, 114 } };
    for (int f = 0; f < 4; f++)
        for (int k = 0; k < 12; k++) {
            float a = PG_TAU * (float)k / 12.0f + (float)f, l0 = 5.0f, l1 = 11.0f + 3.0f * (float)(k & 1);
            uint32_t col = (k & 1) ? PG_ARGB(210, 255, 150, 50) : PG_ARGB(210, 110, 220, 255);
            pg_img_line(im, bpx(fw[f][0] + cosf(a) * l0), bpy(fw[f][1] + sinf(a) * l0), bpx(fw[f][0] + cosf(a) * l1), bpy(fw[f][1] + sinf(a) * l1), 1.3f, col);
            pg_img_disc(im, bpx(fw[f][0] + cosf(a) * (l1 + 1.4f)), bpy(fw[f][1] + sinf(a) * (l1 + 1.4f)), 1.2f, col);
        }
    /* the tent: striped body, gold eave line, dark roof interior (the flaps cover it) */
    for (int j = 0; j < BH; j++)
        for (int i = 0; i < BW; i++) {
            float x = ((float)i + 0.5f) / kx - BOARD_X, y = BOARD_TOP - ((float)j + 0.5f) / ky;
            if (y >= 172.0f && y <= 205.5f) {
                float hw = 46.0f * (205.5f - y) / 33.5f;
                if (fabsf(x) < hw) {
                    float rx = x / 46.0f, ry = (y - 172.0f) / 33.5f;
                    float k = 0.6f + 0.5f * (1.0f - sqrtf(rx * rx + ry * ry));
                    px_over(im, i, j, 36.0f * k, 14.0f * k, 84.0f * k, 1.0f);
                    float ang = atan2f(y - 172.0f, x);
                    if (sinf(ang * 18.0f) > 0.55f) px_over(im, i, j, 120, 80, 200, 0.35f);
                }
            }
            if (fabsf(x) < 41.0f && y >= BOARD_BOT && y < 173.0f) {
                float r, g, b;
                stripe3((int)floorf((x + 41.0f) / 8.2f), &r, &g, &b);
                float k = 0.62f + 0.38f * cosf(x / 41.0f * 1.15f);
                float wave = 0.94f + 0.06f * sinf(y * 0.9f + x * 0.2f);
                px_over(im, i, j, r * k * wave, g * k * wave, b * k * wave, 1.0f);
            }
            if (fabsf(x) < 47.0f && y > 170.0f && y < 174.2f) px_over(im, i, j, 252, 196, 56, 1.0f);
            if (fabsf(x) < 47.0f && y > 169.0f && y <= 170.0f) px_over(im, i, j, 120, 70, 14, 1.0f);
        }
    /* corner rosettes */
    static const float ros[4][2] = { { -128, 196 }, { 128, 196 }, { -128, 108 }, { 128, 108 } };
    for (int k = 0; k < 4; k++) {
        pg_img_star(im, bpx(ros[k][0]), bpy(ros[k][1]), bps(10), bps(5), 12, 0.2f, PG_ARGB(255, 230, 100, 20));
        pg_img_star(im, bpx(ros[k][0]), bpy(ros[k][1]), bps(8.2f), bps(4.4f), 12, 0.2f, PG_ARGB(255, 255, 214, 60));
        pg_img_disc(im, bpx(ros[k][0]), bpy(ros[k][1]), bps(3.0f), PG_ARGB(255, 206, 40, 48));
    }
    /* border: yellow line, red-white-blue band */
    for (int j = 0; j < BH; j++)
        for (int i = 0; i < BW; i++) {
            int d = i < j ? i : j;
            int d2 = (BW - 1 - i) < (BH - 1 - j) ? (BW - 1 - i) : (BH - 1 - j);
            if (d2 < d) d = d2;
            if (d < 3) px_over(im, i, j, 252, 204, 60, 1.0f);
            else if (d < 7) { float r, g, b; stripe3((i + j) / 7, &r, &g, &b); px_over(im, i, j, r, g, b, 1.0f); }
            else if (d < 8) px_over(im, i, j, 10, 14, 50, 1.0f);
        }
    pg_img_noise(im, 5, 77);
}

static PG_Tex slice128(const PG_Image *big, int c)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) im->px[y * 128 + x] = big->px[y * big->w + c * 128 + x];
    return finish(im);
}

static float ppx(float cm) { return (cm + PADW) * 1.28f; }
static float ppy(float sf) { return (PADL - sf) * (128.0f / PADL); }

static void paint_pad(PG_Image *im)                              /* 256 x 128; top of the image = back of the pad */
{
    for (int j = 0; j < 128; j++)
        for (int i = 0; i < 256; i++) {
            float t = (float)j / 127.0f, x = ((float)i / 1.28f - PADW) / PADW;
            float v = 1.0f - 0.22f * x * x;
            float r = lerpf(36, 14, t) * v, g = lerpf(26, 70, t) * v, b = lerpf(118, 184, t) * v;
            im->px[j * 256 + i] = PG_ARGB(255, (uint32_t)r, (uint32_t)g, (uint32_t)b);
        }
    /* firework bursts */
    static const float fw[7][3] = { { -74, 74, 0 }, { 76, 70, 1 }, { -66, 22, 2 }, { 68, 24, 0 }, { 0, 82, 1 }, { -88, 48, 1 }, { 90, 46, 2 } };
    static const uint32_t fc[3][2] = { { PG_ARGB(255, 255, 160, 44), PG_ARGB(255, 255, 230, 120) }, { PG_ARGB(255, 110, 224, 255), PG_ARGB(255, 220, 250, 255) }, { PG_ARGB(255, 255, 110, 180), PG_ARGB(255, 255, 190, 220) } };
    for (int f = 0; f < 7; f++)
        for (int k = 0; k < 14; k++) {
            float a = PG_TAU * (float)k / 14.0f + (float)f * 0.6f, l0 = 3.0f, l1 = 10.0f + 4.0f * (float)(k & 1);
            uint32_t col = fc[(int)fw[f][2]][k & 1];
            pg_img_line(im, ppx(fw[f][0] + cosf(a) * l0), ppy(fw[f][1] + sinf(a) * l0 * 0.7f), ppx(fw[f][0] + cosf(a) * l1), ppy(fw[f][1] + sinf(a) * l1 * 0.7f), 1.3f, col);
            pg_img_disc(im, ppx(fw[f][0] + cosf(a) * (l1 + 1.5f)), ppy(fw[f][1] + sinf(a) * (l1 + 1.5f) * 0.7f), 1.3f, col);
        }
    /* the sunburst and the tent in the middle */
    float cx = ppx(0), cy = ppy(44);
    pg_img_star(im, cx, cy, 80, 40, 22, 0.0f, PG_ARGB(255, 70, 40, 120));
    pg_img_star(im, cx, cy, 76, 38, 22, 0.0f, PG_ARGB(255, 244, 150, 28));
    pg_img_star(im, cx, cy, 64, 34, 22, 0.14f, PG_ARGB(255, 255, 214, 70));
    pg_img_disc(im, cx, cy, 33, PG_ARGB(255, 24, 36, 130));
    pg_img_ring(im, cx, cy, 33, 2.4f, PG_ARGB(255, 255, 230, 120));
    for (int j = 0; j < 128; j++)
        for (int i = 0; i < 256; i++) {
            float x = ((float)i + 0.5f) / 1.28f - PADW, sf = PADL - ((float)j + 0.5f) * (PADL / 128.0f);
            float roof_hw = 22.0f * (84.0f - sf) / 36.0f;
            bool body = fabsf(x) < 19.0f && sf > 22.0f && sf <= 48.0f;
            bool roof = sf > 48.0f && sf < 84.0f && fabsf(x) < roof_hw;
            if (body || roof) {
                float r, g, b;
                stripe3((int)floorf((x + 22.0f) / 5.4f), &r, &g, &b);
                float k = 0.65f + 0.35f * cosf(x / 22.0f);
                px_over(im, i, j, r * k, g * k, b * k, 1.0f);
            }
            if (sf > 47.0f && sf < 49.6f && fabsf(x) < 22.5f) px_over(im, i, j, 252, 196, 56, 1.0f);
            if (body && sf < 40.0f && fabsf(x) < 6.0f) px_over(im, i, j, 12, 8, 40, 1.0f);       /* the door */
        }
    pg_img_star(im, ppx(0), ppy(86), 4.5f, 2.0f, 5, 0.0f, PG_ARGB(255, 255, 220, 70));
    /* a ring of little bulbs and the glossy border */
    for (int k = 0; k < 20; k++) {
        float x = -90.0f + 9.5f * (float)k;
        pg_img_disc(im, ppx(x), ppy(5.0f), 1.5f, PG_ARGB(255, 255, 226, 110));
        pg_img_disc(im, ppx(x), ppy(PADL - 5.0f), 1.5f, PG_ARGB(255, 255, 226, 110));
    }
    for (int k = 0; k < 8; k++) {
        float s = 14.0f + 9.2f * (float)k;
        pg_img_disc(im, ppx(-92.0f), ppy(s), 1.5f, PG_ARGB(255, 255, 226, 110));
        pg_img_disc(im, ppx(92.0f), ppy(s), 1.5f, PG_ARGB(255, 255, 226, 110));
    }
    for (int j = 0; j < 128; j++)
        for (int i = 0; i < 256; i++) {
            int d = i < j ? i : j;
            int d2 = (255 - i) < (127 - j) ? (255 - i) : (127 - j);
            if (d2 < d) d = d2;
            if (d < 4) px_over(im, i, j, 70, 168, 255, 1.0f);
            else if (d < 6) px_over(im, i, j, 252, 204, 60, 1.0f);
            else if (d < 8) px_over(im, i, j, 10, 14, 54, 1.0f);
        }
    pg_img_noise(im, 5, 91);
}

static PG_Tex paint_flap(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 64; i++) {
            float r, g, b;
            stripe3(i / 6, &r, &g, &b);
            float k = 0.78f + 0.22f * sinf((float)j * 0.1f + 0.5f) - 0.12f * (float)j / 64.0f;
            px_over(im, i, j, r * k, g * k, b * k, 1.0f);
            if (j >= 56) px_over(im, i, j, j < 62 ? 252 : 130, j < 62 ? 196 : 76, j < 62 ? 56 : 14, 1.0f);
        }
    pg_img_noise(im, 6, 13);
    return finish(im);
}

static PG_Tex paint_cab(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF0E1646u);
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 64; i++) {
            float k = 0.8f + 0.2f * sinf((float)i * 0.35f) * sinf((float)j * 0.05f);
            px_over(im, i, j, 18 * k, 34 * k, 112 * k, 1.0f);
            if (j == 8 || j == 9) px_over(im, i, j, 90, 190, 255, 1.0f);
            if (j == 55 || j == 56) px_over(im, i, j, 250, 160, 40, 1.0f);
        }
    pg_img_noise(im, 7, 5);
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_panel(float w, float h, int nx, int ny)
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * (ny + 1), nx * ny * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = -w * 0.5f + w * (float)i / (float)nx; v->y = h * 0.5f - h * (float)j / (float)ny; v->z = 0;
            v->nx = 0; v->ny = 0; v->nz = 1; v->u = (float)i / (float)nx; v->v = (float)j / (float)ny; v->c = pg_rgb(255, 255, 255);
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

/* a pad half: local x from x0 to x0+w, local z from +L/2 (front) to -L/2 (back), faces +y */
static PG_Mesh *make_pad(float x0, float w, int nx, int ny)
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * (ny + 1), nx * ny * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = x0 + w * (float)i / (float)nx; v->y = 0; v->z = PADL * 0.5f - PADL * (float)j / (float)ny;
            v->nx = 0; v->ny = 1; v->nz = 0; v->u = (float)i / (float)nx; v->v = 1.0f - (float)j / (float)ny; v->c = pg_rgb(255, 255, 255);
        }
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)c;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)b; m->idx[ii++] = (uint16_t)d;
        }
    m->nv = vi; m->ni = ii;
    return m;
}

#define STAR_N 14
static PG_Mesh *make_star(void)                    /* unit hole radius: ring 1.0, valleys 1.12, tips 1.38, faces +z */
{
    const int n2 = STAR_N * 2;
    PG_Mesh *m = pg_mesh_new(n2 * 2, n2 * 6);
    int ii = 0;
    for (int j = 0; j < n2; j++) {
        float a = PG_PI * (float)j / (float)STAR_N, ca = cosf(a), sa = sinf(a);
        float ro = (j & 1) ? 1.14f : 1.46f;
        PG_Vertex *in = &m->v[j * 2], *out = &m->v[j * 2 + 1];
        in->x = ca; in->y = sa; in->z = 0; in->nx = 0; in->ny = 0; in->nz = 1;
        out->x = ca * ro; out->y = sa * ro; out->z = 0; out->nx = 0; out->ny = 0; out->nz = 1;
        in->u = 0.5f + 0.36f * ca; in->v = 0.5f - 0.36f * sa; out->u = 0.5f + 0.36f * ro * ca; out->v = 0.5f - 0.36f * ro * sa;
        in->c = pg_rgb(190, 190, 190); out->c = (j & 1) ? pg_rgb(235, 235, 235) : pg_rgb(255, 255, 255);
    }
    for (int j = 0; j < n2; j++) {
        int k = (j + 1) % n2;
        m->idx[ii++] = (uint16_t)(j * 2); m->idx[ii++] = (uint16_t)(j * 2 + 1); m->idx[ii++] = (uint16_t)(k * 2 + 1);
        m->idx[ii++] = (uint16_t)(j * 2); m->idx[ii++] = (uint16_t)(k * 2 + 1); m->idx[ii++] = (uint16_t)(k * 2);
    }
    m->nv = n2 * 2; m->ni = ii;
    return m;
}

#define TUBE_N 12
static PG_Mesh *make_tube(void)
{
    PG_Mesh *m = pg_mesh_new(TUBE_N * 2, TUBE_N * 6);
    int ii = 0;
    for (int i = 0; i < TUBE_N; i++) {
        float a = PG_TAU * (float)i / (float)TUBE_N, ca = cosf(a), sa = sinf(a);
        PG_Vertex *f = &m->v[i * 2], *b = &m->v[i * 2 + 1];
        f->x = ca; f->y = sa; f->z = 0; b->x = ca * 0.8f; b->y = sa * 0.8f; b->z = -0.5f;
        f->nx = -ca; f->ny = -sa; f->nz = 0.2f; b->nx = -ca; b->ny = -sa; b->nz = 0.2f;
        f->u = b->u = (float)i / (float)TUBE_N; f->v = 0; b->v = 1;
        f->c = pg_rgb(70, 40, 100); b->c = pg_rgb(8, 4, 24);
    }
    for (int i = 0; i < TUBE_N; i++) {
        int n = (i + 1) % TUBE_N;
        int a = i * 2, b = i * 2 + 1, c = n * 2, d = n * 2 + 1;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
    }
    m->nv = TUBE_N * 2; m->ni = ii;
    return m;
}
static PG_Mesh *make_cap(void)
{
    PG_Mesh *m = pg_mesh_new(TUBE_N + 1, TUBE_N * 3);
    m->v[0] = (PG_Vertex){ 0, 0, -0.5f, 0, 0, 1, 0.5f, 0.5f, { 4, 2, 14, 255 } };
    int ii = 0;
    for (int i = 0; i < TUBE_N; i++) {
        float a = PG_TAU * (float)i / (float)TUBE_N;
        m->v[i + 1] = (PG_Vertex){ cosf(a) * 0.8f, sinf(a) * 0.8f, -0.5f, 0, 0, 1, 0.5f, 0.5f, { 8, 4, 22, 255 } };
    }
    for (int i = 0; i < TUBE_N; i++) { m->idx[ii++] = 0; m->idx[ii++] = (uint16_t)(i + 1); m->idx[ii++] = (uint16_t)((i + 1) % TUBE_N + 1); }
    m->nv = TUBE_N + 1; m->ni = ii;
    return m;
}

/* a tent flap: a right triangle strip, hinge at x=0, base y=0, inner end at x=W where the roof reaches its apex */
#define FLAP_W 46.0f
#define FLAP_H 33.5f
#define FLAP_NX 6
static PG_Mesh *make_flap(void)
{
    PG_Mesh *m = pg_mesh_new((FLAP_NX + 1) * 2, FLAP_NX * 6);
    int ii = 0;
    for (int i = 0; i <= FLAP_NX; i++) {
        float f = (float)i / (float)FLAP_NX;
        PG_Vertex *b = &m->v[i * 2], *t = &m->v[i * 2 + 1];
        b->x = FLAP_W * f; b->y = 0; b->z = 0; t->x = FLAP_W * f; t->y = FLAP_H * f; t->z = 0;
        b->nx = t->nx = 0; b->ny = t->ny = 0; b->nz = t->nz = 1;
        b->u = t->u = f; b->v = 1.0f; t->v = 1.0f - f;
        b->c = t->c = pg_rgb(255, 255, 255);
    }
    for (int i = 0; i < FLAP_NX; i++) {
        int b0 = i * 2, t0 = i * 2 + 1, b1 = (i + 1) * 2, t1 = (i + 1) * 2 + 1;
        m->idx[ii++] = (uint16_t)b0; m->idx[ii++] = (uint16_t)b1; m->idx[ii++] = (uint16_t)t1;
        m->idx[ii++] = (uint16_t)b0; m->idx[ii++] = (uint16_t)t1; m->idx[ii++] = (uint16_t)t0;
    }
    m->nv = (FLAP_NX + 1) * 2; m->ni = ii;
    return m;
}

/* the cabinet side wall beside the pad: sign = -1 left, +1 right.  A BG polygon in booth space (x fixed). */
static PG_Mesh *make_side(float sign)
{
    const float x = sign * (PADW + 7.0f);
    static const float pt[6][2] = { { -58, 0 }, { -58, 82 }, { -146, 106 }, { -182, 112 }, { -182, 0 }, { -58, 0 } };
    PG_Vertex v[5];
    for (int i = 0; i < 5; i++) {
        v[i].x = x; v[i].y = pt[i][1]; v[i].z = pt[i][0]; v[i].nx = sign * -1.0f; v[i].ny = 0; v[i].nz = 0;
        v[i].u = (-pt[i][0] - 58.0f) / 124.0f * 2.0f; v[i].v = 1.0f - pt[i][1] / 112.0f; v[i].c = pg_rgb(255, 255, 255);
    }
    uint16_t idx[9];
    if (sign < 0) { idx[0] = 0; idx[1] = 4; idx[2] = 1; idx[3] = 1; idx[4] = 4; idx[5] = 3; idx[6] = 1; idx[7] = 3; idx[8] = 2; }
    else { idx[0] = 0; idx[1] = 1; idx[2] = 4; idx[3] = 1; idx[4] = 3; idx[5] = 4; idx[6] = 1; idx[7] = 2; idx[8] = 3; }
    return pg_mesh_build(v, 5, idx, 9);
}

static void free_all(void)
{
    PG_Mesh **all[] = { &g_panel, &g_back, &g_side[0], &g_side[1], &g_pad[0], &g_pad[1], &g_pad_lo[0], &g_pad_lo[1], &g_star, &g_ring, &g_tube, &g_cap, &g_disc, &g_flapm,
                        &g_hdr, &g_post, &g_rail, &g_lip, &g_plate, &g_post_s, &g_sph, &g_sph_lo };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ layouts and rounds */
static const float LAY5[NREG][3]  = { { -100, 174, 21 }, { -70, 126, 21 }, { 0, 147, 21 }, { 100, 174, 21 }, { 70, 126, 21 }, { -110, 122, 17 }, { 110, 122, 17 } };
static const float LAY5G[NREG][3] = { { -100, 174, 21 }, { -70, 126, 21 }, { 0, 132, 21 }, { 100, 174, 21 }, { 70, 126, 21 }, { -110, 122, 17 }, { 110, 122, 17 } };
static const float LAY7[NREG][3]  = { { -110, 182, 17 }, { -76, 148, 17 }, { 0, 147, 19 }, { 110, 182, 17 }, { 76, 148, 17 }, { -110, 122, 17 }, { 110, 122, 17 } };

static void start_round(int round, bool instant)
{
    int tw = round % 5;
    g_cycle = (round / 5) % 5;
    const float (*L)[3] = tw == 4 ? LAY7 : tw == 3 ? LAY5G : LAY5;
    for (int i = 0; i < NREG; i++) {
        Hole *h = &g_h[i];
        h->tx = L[i][0]; h->ty = L[i][1]; h->tR = L[i][2];
        h->act_to = (tw == 4 || i < 5) ? 1.0f : 0.0f;
        h->lit = false; h->off_in = -1.0f;
        h->lid_on = false;
        if (instant) { h->x = h->tx; h->y = h->ty; h->R = h->tR; h->act = h->act_to; h->glow = 0; h->lidv = 0; }
    }
    if (tw == 1) {
        int a = (round / 5) % 2 == 0 ? 0 : 1, b = (round / 5) % 2 == 0 ? 4 : 3;
        g_h[a].lid_on = true; g_h[a].lid_ph = 0.0f;
        g_h[b].lid_on = true; g_h[b].lid_ph = 3.5f;
    }
    Hole *g = &g_h[GOLD];
    g->tx = 0; g->ty = 181; g->tR = 14.5f; g->act_to = tw == 3 ? 1.0f : 0.0f; g->lit = false; g->off_in = -1.0f; g->lid_on = false;
    if (instant) { g->x = g->tx; g->y = g->ty; g->R = g->tR; g->act = g->act_to; g->glow = 0; }
    g_rock_to = tw == 2 ? 1.0f : 0.0f;
    g_flap_rest = tw == 3 ? 0.8f : 0.0f;
    if (instant) { g_rock = g_rock_to; g_flap = g_flap_rest; g_gold_k = g->act_to; }
    g_phase = PH_PLAY; g_phase_t = 0; g_since = 0; g_miss = 0; g_lit_n = 0;
}

static float lid_at(int h, float t)             /* 0 open .. 1 shut; 7 s cycle */
{
    if (!g_h[h].lid_on) return 0.0f;
    float ph = fmodf(t + g_h[h].lid_ph, 7.0f);
    if (ph < 3.0f) return 0.0f;
    if (ph < 3.7f) return sstep(3.0f, 3.7f, ph);
    if (ph < 6.3f) return 1.0f;
    return 1.0f - sstep(6.3f, 7.0f, ph);
}

static bool hole_open(int i)
{
    const Hole *h = &g_h[i];
    return h->act > 0.9f && h->lidv < 0.45f;
}

static bool assist(void) { return g_since > 30.0f && g_phase == PH_PLAY; }

/* ------------------------------------------------------------------ aiming */
static float sf_pref(int i)                      /* where on the pad a bounce for this hole should land (distance from the front) */
{
    if (i == GOLD) return 60.0f;
    return g_h[i].ty > 160.0f ? 26.0f : g_h[i].ty > 140.0f ? 40.0f : 56.0f;
}

static PG_V3 pad_point_for(int i, float qx)      /* qx = where on the board the child pointed (x), or the hole's x */
{
    const Hole *h = &g_h[i];
    float x = i == GOLD ? 0.0f : h->tx * 0.55f + 0.22f * (qx - h->tx);
    x = clampf(x, -PADW + 14.0f, PADW - 14.0f);
    return pad_pt(x, sf_pref(i));
}

static int hole_for_pad(float x, float sf)
{
    int best = -1;
    float bs = 1e30f;
    for (int i = 0; i < NHOLE; i++) {
        const Hole *h = &g_h[i];
        if (h->act_to < 0.5f) continue;
        if (i == GOLD) { if (fabsf(x) < 16.0f && sf > 62.0f) return GOLD; continue; }
        float sc = fabsf(x - h->tx * 0.55f) + 0.5f * fabsf(sf - sf_pref(i)) + (h->lit ? 5.0f : 0.0f);
        if (sc < bs) { bs = sc; best = i; }
    }
    return best;
}

static void pend_push(PG_V3 target, int hole)
{
    Pend *p = &g_pend[g_pend_n++ % NPEND];
    p->used = true; p->target = target; p->hole = hole;
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.05f) return false;
    const float r = MW_BALL_R;
    float t;
    /* 1. a hole near the ray where it meets the board */
    if (mw_ray_plane_z(ro, rd, BZ, &t)) {
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
        int best = -1;
        float bsc = 1e30f;
        float mul = assist() ? 1.9f : 1.45f;
        for (int i = 0; i < NHOLE; i++) {
            const Hole *h = &g_h[i];
            if (h->act_to < 0.5f) continue;
            float dx = q.x - h->tx, dy = q.y - h->ty, d = sqrtf(dx * dx + dy * dy);
            if (d > h->tR * (i == GOLD ? mul * 1.2f : mul)) continue;
            float sc = d / h->tR + (h->lit ? 0.22f : 0.0f) + (h->lid_on && lid_at(i, g_clock + 0.6f) > 0.45f ? 0.3f : 0.0f);
            if (sc < bsc) { bsc = sc; best = i; }
        }
        if (best >= 0) {
            PG_V3 q0 = pad_point_for(best, q.x);
            PG_V3 target = pg_v3_add(q0, pg_v3_scale(pad_n(), r));
            pend_push(target, best);
            *hit = pg_v3_add(target, pg_v3_scale(rd, r * 0.5f));
            return true;
        }
    }
    /* 2. the pad itself: the bounce goes to the hole that belongs to that spot */
    PG_V3 n = pad_n();
    float vn = pg_v3_dot(rd, n);
    if (vn < -0.02f) {
        float dn0 = pg_v3_dot(pg_v3_sub(ro, pad_c()), n);
        float tp = -dn0 / vn;
        if (tp > 0) {
            PG_V3 x = pg_v3_add(ro, pg_v3_scale(rd, tp));
            float sf, dn;
            pad_local(x, &sf, &dn);
            if (fabsf(x.x) < PADW - 4.0f && sf > 4.0f && sf < PADL - 4.0f) {
                int h = hole_for_pad(x.x, sf);
                if (h >= 0) {
                    PG_V3 target = pg_v3_add(x, pg_v3_scale(n, r));
                    pend_push(target, h);
                    *hit = pg_v3_add(target, pg_v3_scale(rd, r * 0.5f));
                    return true;
                }
            }
        }
    }
    return false;
}

static PG_V3 hint(void)
{
    int best = -1;
    for (int i = 0; i < NHOLE; i++) {
        const Hole *h = &g_h[i];
        if (i == GOLD || h->act_to < 0.5f || h->lit) continue;
        if (h->lid_on && lid_at(i, g_clock + 1.0f) > 0.45f) continue;
        if (best < 0) best = i;
    }
    if (best < 0) best = 2;
    PG_V3 p = pad_point_for(best, g_h[best].tx);
    return pg_v3_add(p, pg_v3_scale(pad_n(), MW_BALL_R));
}

/* ------------------------------------------------------------------ the ball */
static PG_V3 solve_arc(PG_V3 p, PG_V3 target, float T)
{
    return pg_v3((target.x - p.x) / T, (target.y - p.y) / T - 0.5f * MW_GRAVITY * T, (target.z - p.z) / T);
}

static void dent_add(float x, float sf)
{
    Dent *d = &g_dent[g_dent_n++ % NDENT];
    d->live = true; d->x = x; d->sf = sf; d->t = 0;
}

static void lit_hole(int i, PG_V3 at)
{
    Hole *h = &g_h[i];
    if (h->lit || g_phase != PH_PLAY) return;
    h->lit = true; h->spinv = 15.0f;
    g_lit_n++; g_since = 0;
    mw_cheer(at);
    mw_fx_ring(pg_v3(h->x, h->y, BZ + 6.0f), h->R * 2.4f, C(PAL[g_cycle][6], PAL[g_cycle][7], PAL[g_cycle][8]));
    mw_fx_stars(pg_v3(h->x, h->y, BZ + 10.0f), 9, C(PAL[g_cycle][6], PAL[g_cycle][7], PAL[g_cycle][8]));
}

static void swallow(int i, MwBall *b)
{
    Hole *h = &g_h[i];
    for (int k = 0; k < NSW; k++) {
        if (g_sw[k].live) continue;
        g_sw[k] = (Sw){ true, h->x, h->y, h->R, 0, pg_v3(b->p.x, b->p.y, BZ + 2.0f) };
        break;
    }
    b->live = false;
    g_miss = 0;
    PG_V3 mouth = pg_v3(h->x, h->y, BZ + 12.0f);
    if (g_chime_cool <= 0) {
        g_chime_cool = 0.15f;
        pg_sfx_chime(i == GOLD ? 4 : (i + (h->lit ? 0 : 1)) % 5, h->lit ? 0.22f : 0.36f);
    }
    h->spinv = fmaxf(h->spinv, h->lit ? 9.0f : 15.0f);
    if (i == GOLD) {
        bool newly = !h->lit;
        if (newly && g_phase == PH_PLAY) {
            lit_hole(GOLD, mouth);
            mw_fx_confetti(mouth, 34);
            for (int k = 0; k < NREG; k++)                     /* the gold hole also lights the first dark hole */
                if (g_h[k].act_to > 0.5f && !g_h[k].lit) {
                    lit_hole(k, pg_v3(g_h[k].x, g_h[k].y + 10.0f, BZ + 14.0f));
                    break;
                }
        } else mw_fx_confetti(mouth, 14);
        return;
    }
    if (!h->lit) lit_hole(i, mouth);
    else mw_fx_puff(mouth, 18.0f, C(255, 226, 150));
}

static void do_bounce(MwBall *b, BS *s, float sf, float dn)
{
    PG_V3 n = pad_n();
    b->p = pg_v3_add(b->p, pg_v3_scale(n, b->r - dn));
    b->hits++;
    s->sqt = 0.17f;
    dent_add(b->p.x, sf);
    if (g_boing_cool <= 0) {
        g_boing_cool = 0.09f;
        pg_sfx_boing(0.22f, 0.8f + 0.25f * pg_randf());
    }
    mw_fx_puff(pg_v3(b->p.x, pad_y_at(b->p.z) + 1.0f, b->p.z), 9.0f, C(150, 190, 255));
    int hi = s->hole;
    Hole *h = &g_h[hi];
    float R = h->R;
    if (hi == GOLD) {                                     /* double bounce: the springboard on the nearer board edge first */
        s->spb = pg_v3(b->p.x < 0 ? -124.0f : 124.0f, 138.0f, BZ + 14.0f);
        s->T1 = 0.5f;
        b->v = solve_arc(b->p, s->spb, s->T1);
        s->stage = 2; s->t = 0;
        return;
    }
    const float T = 0.46f + 0.1f * pg_randf();
    bool open = lid_at(hi, g_clock + T) < 0.45f && h->act > 0.9f;
    bool want = assist() || (g_miss < 2 && pg_randf() < 0.80f);
    PG_V3 target;
    if (!open) {                                           /* the lid is shut: the ball lands on the flap */
        target = pg_v3(h->x + (pg_randf() - 0.5f) * R * 0.8f, h->y + R * 0.2f, BZ + 3.0f);
    } else if (want) {
        target = pg_v3(h->x + (pg_randf() - 0.5f) * R * 0.6f, h->y + (pg_randf() - 0.5f) * R * 0.5f, BZ - 3.0f);
    } else {
        float a = pg_randf() < 0.6f ? PG_PI * 0.5f + (pg_randf() - 0.5f) * 1.6f : (pg_randf() < 0.5f ? 0.15f : PG_PI - 0.15f);
        target = pg_v3(h->x + cosf(a) * R * 1.3f, h->y + sinf(a) * R * 1.3f, BZ + b->r * 0.55f);
        g_miss++;
    }
    b->v = solve_arc(b->p, target, T);
    s->stage = 1; s->in = open && want;
}

static void ball(MwBall *b, float dt)
{
    if (!b->live || b->held) return;
    int bi = (int)(b - mw_balls());
    if (bi < 0 || bi >= MW_MAX_BALLS) return;
    BS *s = &g_bs[bi];
    if (s->serial != b->serial) {
        memset(s, 0, sizeof *s);
        s->serial = b->serial; s->hole = -1; s->stage = 0;
        for (int k = 0; k < NPEND; k++) {
            Pend *p = &g_pend[k];
            if (!p->used) continue;
            PG_V3 d = pg_v3_sub(p->target, b->aim);
            if (pg_v3_dot(d, d) < 1.0f) { s->hole = p->hole; p->used = false; break; }
        }
    }
    if (b->p.z > PAD_CZ + PADL * 0.5f + 40.0f) return;
    PG_V3 n = pad_n();

    if (s->stage == 2) {                                   /* on its way to the springboard */
        s->t += dt;
        if (s->t >= s->T1) {
            Hole *gh = &g_h[GOLD];
            bool want = assist() || (g_miss < 2 && pg_randf() < 0.80f);
            PG_V3 target;
            s->in = want;
            if (want) target = pg_v3(gh->x + (pg_randf() - 0.5f) * gh->R * 0.5f, gh->y + (pg_randf() - 0.5f) * gh->R * 0.4f, BZ - 3.0f);
            else { target = pg_v3(gh->x + (pg_randf() < 0.5f ? -1.0f : 1.0f) * gh->R * 1.3f, gh->y + gh->R * 0.5f, BZ + b->r * 0.55f); g_miss++; }
            b->p = s->spb;
            b->v = solve_arc(b->p, target, 0.5f);
            s->stage = 1; s->sqt = 0.17f;
            g_spb_t[b->p.x < 0 ? 0 : 1] = 0.0f;
            b->hits++;
            if (g_boing_cool <= 0) { g_boing_cool = 0.09f; pg_sfx_boing(0.2f, 1.25f); }
        }
        return;
    }

    if (s->stage == 0 || s->stage == 3) {                  /* the pad */
        float sf, dn;
        pad_local(b->p, &sf, &dn);
        float vn = pg_v3_dot(b->v, n);
        if (fabsf(b->p.x) < PADW + 3.0f && sf > -6.0f && sf < PADL + 6.0f && dn < b->r && dn > -10.0f && vn < 0) {
            if (s->stage == 0 && s->hole >= 0) { do_bounce(b, s, sf, dn); return; }
            b->p = pg_v3_add(b->p, pg_v3_scale(n, b->r - dn));
            if (vn < -40.0f) {
                b->v = pg_v3_sub(b->v, pg_v3_scale(n, (1.0f + 0.5f) * vn));
                b->v = pg_v3_scale(b->v, 0.96f);
                b->hits++; s->sqt = 0.12f;
                dent_add(b->p.x, sf);
                if (g_boing_cool <= 0) { g_boing_cool = 0.09f; pg_sfx_boing(clampf(-vn / 900.0f, 0.08f, 0.2f), 0.9f); }
            } else {
                b->v = pg_v3_sub(b->v, pg_v3_scale(n, vn));
                float k = expf(-0.25f * dt);
                b->v = pg_v3_scale(b->v, k);
            }
            s->stage = 3;
        }
    }

    /* the board: holes swallow, everything else is a solid painted wall */
    if (b->p.z < BZ + 32.0f && b->p.z > BZ - 14.0f) {
        float prev = b->p.z - b->v.z * dt;
        bool crossing = b->v.z < 0 && prev > BZ && b->p.z <= BZ;
        bool skip_box = false;
        for (int i = 0; i < NHOLE; i++) {
            const Hole *h = &g_h[i];
            if (!hole_open(i)) continue;
            float dx = b->p.x - h->x, dy = b->p.y - h->y, d = sqrtf(dx * dx + dy * dy);
            if (s->stage != 3 && b->v.z < 0 && b->p.z < BZ + 26.0f && d < h->R * 1.1f && d > h->R * 0.3f) {      /* the lips guide it in */
                float gdt = (s->stage == 1 && s->in && s->hole == i) ? 0.12f : 0.0f;
                b->p.x -= dx * gdt; b->p.y -= dy * gdt;
                dx = b->p.x - h->x; dy = b->p.y - h->y; d = sqrtf(dx * dx + dy * dy);
            }
            if (d < h->R * 0.88f && b->v.z < 0) {
                skip_box = true;
                if (crossing) { swallow(i, b); return; }
            }
        }
        if (!skip_box) {
            PG_V3 imp;
            bool planned = s->stage == 1;
            if (mw_ball_vs_box(b, pg_v3(-BOARD_X - 6.0f, 40.0f, BZ - 8.0f), pg_v3(BOARD_X + 6.0f, BOARD_TOP + 8.0f, BZ), 0.42f, &imp)) {
                float sp = pg_v3_len(imp);
                if (planned) { b->v.x -= b->p.x * 1.0f; b->v.z += 40.0f; }      /* the rim kicks it back toward the middle of the pad */
                s->stage = 3;
                if (sp > 60.0f && g_clunk_cool <= 0) {
                    g_clunk_cool = 0.1f;
                    mw_snd_knock_tin(sp * 0.7f);
                    int best = -1;
                    float bd = 1e30f;
                    for (int i = 0; i < NHOLE; i++) {
                        if (g_h[i].act < 0.5f) continue;
                        float dx = g_h[i].x - b->p.x, dy = g_h[i].y - b->p.y, dd = dx * dx + dy * dy;
                        if (dd < bd) { bd = dd; best = i; }
                    }
                    if (best >= 0) { g_h[best].shake = 1.0f; mw_fx_puff(pg_v3(b->p.x, b->p.y, BZ + 6.0f), 10.0f, C(255, 224, 160)); }
                }
            } else if (crossing) {
                b->p.z = BZ + b->r; b->v.z = -b->v.z * 0.4f; b->hits++; s->stage = 3;
            }
        }
    }
}

/* ------------------------------------------------------------------ update */
static void ret_spawn(int hole_i)
{
    for (int k = 0; k < NRET; k++) {
        if (g_ret[k].live) continue;
        g_ret[k] = (Ret){ true, g_h[hole_i].x * 0.5f, 0, 0, 0.1f + 0.05f * (float)(hole_i & 3), 0, 0, 0, 0 };
        return;
    }
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (g_boing_cool > 0) g_boing_cool -= dt;
    if (g_clunk_cool > 0) g_clunk_cool -= dt;
    if (g_chime_cool > 0) g_chime_cool -= dt;
    g_rock += clampf(g_rock_to - g_rock, -0.5f * dt, 0.5f * dt);
    g_th = PAD_TH0 + 0.105f * g_rock * sinf(g_clock * 1.25f);
    g_gold_k += clampf(g_h[GOLD].act_to - g_gold_k, -1.5f * dt, 1.5f * dt);

    for (int i = 0; i < NHOLE; i++) {
        Hole *h = &g_h[i];
        float e = clampf(2.4f * dt, 0, 1);
        h->x += (h->tx - h->x) * e; h->y += (h->ty - h->y) * e; h->R += (h->tR - h->R) * e;
        h->act += clampf(h->act_to - h->act, -1.6f * dt, 1.6f * dt);
        h->glow += clampf((h->lit ? 1.0f : 0.0f) - h->glow, -2.5f * dt, 2.5f * dt);
        float idle = h->lit ? 1.4f : -0.6f;
        h->spinv += (idle - h->spinv) * clampf(2.0f * dt, 0, 1);
        h->spin += h->spinv * dt;
        if (h->shake > 0) h->shake = fmaxf(0.0f, h->shake - 2.4f * dt);
        float lt = h->lid_on ? lid_at(i, g_clock) : 0.0f;
        h->lidv += clampf(lt - h->lidv, -3.0f * dt, 3.0f * dt);
        if (h->off_in >= 0) {
            h->off_in -= dt;
            if (h->off_in < 0) { h->lit = false; h->spinv = 11.0f; if (i < NREG) ret_spawn(i); }
        }
    }
    for (int k = 0; k < 2; k++) if (g_spb_t[k] < 1.0f) g_spb_t[k] += dt * 4.0f;
    for (int k = 0; k < NDENT; k++) {
        Dent *d = &g_dent[k];
        if (d->live) { d->t += dt; if (d->t > 0.3f) d->live = false; }
    }
    for (int k = 0; k < MW_MAX_BALLS; k++) if (g_bs[k].sqt > 0) g_bs[k].sqt -= dt;
    for (int k = 0; k < NSW; k++) {
        Sw *w = &g_sw[k];
        if (w->live) { w->t += dt; if (w->t > 0.25f) w->live = false; }
    }
    /* balls rolling back out: down the pad and off the front lip */
    for (int k = 0; k < NRET; k++) {
        Ret *r = &g_ret[k];
        if (!r->live) continue;
        if (r->wait > 0) { r->wait -= dt; continue; }
        float sn = sinf(g_th);
        if (r->phase == 0) {
            r->vs += 620.0f * sn * dt; r->s += r->vs * dt;
            if (r->s > PADL + 4.0f) { r->phase = 1; r->fy = 0; r->vy = 0; }
        } else {
            r->vy += MW_GRAVITY * dt; r->fy += r->vy * dt;
            if (r->fy < -70.0f) r->live = false;
        }
        r->roll += r->vs * dt / MW_BALL_R;
    }

    if (g_phase == PH_PLAY) g_flap += clampf(g_flap_rest - g_flap, -0.9f * dt, 0.9f * dt);

    if (!active) return;
    switch (g_phase) {
    case PH_PLAY: {
        g_since += dt;
        bool all = true;
        for (int i = 0; i < NREG; i++) if (g_h[i].act_to > 0.5f && !g_h[i].lit) all = false;
        if (all) {
            g_phase = PH_WIN; g_phase_t = 0;
            mw_prize(pg_v3(0, 175, BZ + 40.0f));
            mw_fx_stars(pg_v3(0, 188, BZ + 12.0f), 26, C(255, 230, 120));
            mw_fx_confetti(pg_v3(0, 190, BZ + 12.0f), 26);
        }
        break; }
    case PH_WIN:
        g_phase_t += dt;
        g_flap += clampf(1.0f - g_flap, -0.0f, 1.2f * dt);
        if (g_phase_t > 1.4f && (!mw_prize_busy() || g_phase_t > 10.0f)) {
            g_phase = PH_CLEAR; g_phase_t = 0;
            int k = 0;
            for (int i = 0; i < NHOLE; i++) if (g_h[i].lit) g_h[i].off_in = 0.05f + 0.16f * (float)k++;
        }
        break;
    case PH_CLEAR:
        g_phase_t += dt;
        if (g_phase_t > 0.5f) g_flap += clampf(g_flap_rest - g_flap, -1.0f * dt, 1.0f * dt);
        if (g_phase_t > 2.0f) { g_round++; start_round(g_round, false); }
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ drawing */
static void draw_ball_at(PG_V3 p, float r, float sq, PG_V3 spin, bool lo)
{
    float k = clampf(sq / 0.17f, 0, 1);
    float sqz = sinf(PG_PI * k);
    PG_M4 sp = pg_m4_mul(pg_m4_rot_x(spin.x), pg_m4_mul(pg_m4_rot_y(spin.y), pg_m4_mul(pg_m4_rot_z(spin.z), pg_m4_scale(r, r, r))));
    PG_M4 sq2 = pg_m4_mul(pg_m4_rot_x(g_th), pg_m4_mul(pg_m4_scale(1.0f + 0.25f * sqz, 1.0f - 0.38f * sqz, 1.0f + 0.25f * sqz), pg_m4_rot_x(-g_th)));
    PG_M4 M = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(sq2, sp));
    mw_mesh(lo ? g_sph_lo : g_sph, mw_tex(MW_TEX_RUBBER), &M, C(255, 140, 30), PG3D_UNLIT);
    mw_shine(p, r, 0.8f);
}

static void ball_shadow(PG_V3 p, float r)
{
    if (fabsf(p.x) < PADW && p.z < PAD_CZ + PADL * 0.5f * cosf(g_th) && p.z > PAD_CZ - PADL * 0.5f * cosf(g_th)) {
        float fy = pad_y_at(p.z);
        float h = p.y - r - fy;
        if (h > -3.0f) mw_shadow(p.x, fy + 0.5f, p.z, r * (1.5f + h * 0.006f), 0.6f / (1.0f + h / 60.0f));
    } else if (p.z < -MW_COUNTER_D && p.y < 90.0f && p.z > BZ) {
        mw_shadow(p.x, 0.4f, p.z, r * 1.4f, 0.4f);
    }
}

static void draw_ball(const MwBall *b)
{
    int bi = (int)(b - mw_balls());
    float sq = 0;
    if (bi >= 0 && bi < MW_MAX_BALLS && g_bs[bi].serial == b->serial && g_bs[bi].sqt > 0) sq = 0.17f - g_bs[bi].sqt;
    draw_ball_at(b->p, b->r, sq > 0 ? sq : 0.17f, b->spin, false);
    ball_shadow(b->p, b->r);
}

static void draw_board_face(void)
{
    PG_M4 m = pg_m4_translate(0, 153.0f, BZ - 1.0f);
    mw_mesh(g_back, t_cab, &m, C(190, 200, 255), PG3D_BG);
    for (int c = 0; c < 3; c++) {
        float w = 2.0f * BOARD_X / 3.0f, h = BOARD_TOP - BOARD_BOT;
        PG_M4 mp = pg_m4_translate(-BOARD_X + w * (0.5f + (float)c), (BOARD_TOP + BOARD_BOT) * 0.5f, BZ);
        mp = pg_m4_mul(mp, pg_m4_scale(w / 90.0f, h / 90.0f, 1.0f));
        mw_mesh(g_panel, t_board[c], &mp, MW_WHITE, PG3D_BG);
    }
}

static void draw_pad(bool detail)
{
    PG_M4 M = pg_m4_mul(pg_m4_translate(0, PAD_CY, PAD_CZ), pg_m4_rot_x(g_th));
    if (detail) {                                          /* dents: sink the vertices and darken them */
        for (int h = 0; h < 2; h++) {
            PG_Mesh *m = g_pad[h];
            for (int i = 0; i < m->nv; i++) {
                PG_Vertex *v = &m->v[i];
                float sf = PADL * 0.5f - v->z, dep = 0;
                for (int k = 0; k < NDENT; k++) {
                    const Dent *d = &g_dent[k];
                    if (!d->live) continue;
                    float u = d->t / 0.3f, a = sinf(PG_PI * clampf(u * 1.4f, 0, 1)) * (1.0f - u);
                    float dx = v->x - d->x, ds = sf - d->sf;
                    dep += 4.6f * a * expf(-(dx * dx + ds * ds) / (2.0f * 13.0f * 13.0f));
                }
                v->y = -dep;
                uint8_t c = (uint8_t)clampf(255.0f - 40.0f * dep, 90, 255);
                v->c = pg_rgb(c, c, c);
            }
        }
    }
    for (int h = 0; h < 2; h++) mw_mesh(detail ? g_pad[h] : g_pad_lo[h], t_pad[h], &M, MW_WHITE, PG3D_BG);
}

static void draw_sides(void)
{
    for (int s = 0; s < 2; s++) { PG_M4 m = pg_m4_identity(); mw_mesh(g_side[s], t_cab, &m, C(210, 220, 255), PG3D_BG | PG3D_TWOSIDED); }
}

static void glow_sprite(PG_V3 p, float size, PG_Color c, int a)
{
    mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, size, size, 0, pg_rgba(c.r, c.g, c.b, (uint8_t)clampf((float)a, 0, 255)), PG3D_ADDITIVE);
}

static void draw_pad_rails(bool detail)
{
    if (!detail) {
        PG_M4 M0 = pg_m4_mul(pg_m4_translate(0, PAD_CY, PAD_CZ), pg_m4_rot_x(g_th));
        PG_M4 ml0 = pg_m4_mul(M0, pg_m4_translate(0, 2.2f, PADL * 0.5f + 1.5f));
        mw_mesh(g_lip, mw_tex(MW_TEX_PAINT), &ml0, C(250, 150, 36), 0);
        return;
    }
    PG_M4 M = pg_m4_mul(pg_m4_translate(0, PAD_CY, PAD_CZ), pg_m4_rot_x(g_th));
    PG_Color blue = C(36, 66, 190), org = C(250, 150, 36);
    for (int s = -1; s <= 1; s += 2) {
        PG_M4 m = pg_m4_mul(M, pg_m4_translate((float)s * (PADW + 2.6f), 2.0f, 0));
        mw_mesh(g_rail, mw_tex(MW_TEX_PAINT), &m, blue, 0);
    }
    PG_M4 ml = pg_m4_mul(M, pg_m4_translate(0, 2.2f, PADL * 0.5f + 1.5f));
    mw_mesh(g_lip, mw_tex(MW_TEX_PAINT), &ml, org, 0);
    if (detail) {
        for (int k = 0; k < 9; k++) {                       /* neon strips under the lip and along the rails */
            float f = 0.55f + 0.45f * sinf(g_clock * 3.0f - (float)k * 0.7f);
            PG_V3 p = pg_m4_apply(&M, pg_v3(-96.0f + 24.0f * (float)k, 2.0f, PADL * 0.5f + 4.2f));
            glow_sprite(p, 22.0f, C(90, 180, 255), (int)(110 * f));
        }
        for (int s = -1; s <= 1; s += 2)
            for (int k = 0; k < 4; k++) {
                float f = 0.55f + 0.45f * sinf(g_clock * 3.0f + (float)k * 0.8f);
                PG_V3 p = pg_m4_apply(&M, pg_v3((float)s * (PADW + 5.4f), 3.0f, PADL * 0.5f - 12.0f - 22.0f * (float)k));
                glow_sprite(p, 14.0f, C(90, 180, 255), (int)(130 * f));
            }
    }
}

static void draw_frame(bool detail)
{
    PG_Color blue = C(26, 50, 150), org = C(240, 140, 30);
    PG_M4 m = pg_m4_translate(0, BOARD_TOP + 3.0f, BZ + 3.0f);
    mw_mesh(g_hdr, mw_tex(MW_TEX_PAINT), &m, blue, 0);
    for (int s = -1; s <= 1; s += 2) {
        PG_M4 mp = pg_m4_translate((float)s * (BOARD_X + 3.5f), 153.0f, BZ + 2.0f);
        mw_mesh(g_post, mw_tex(MW_TEX_PAINT), &mp, blue, 0);
        PG_M4 mc = pg_m4_translate((float)s * (BOARD_X + 3.5f), BOARD_TOP + 6.0f, BZ + 3.5f);
        mw_mesh(g_post_s, mw_tex(MW_TEX_PAINT), &mc, org, 0);
    }
    if (!detail) return;
    /* chasing bulbs round the board */
    int nb = 0;
    for (int i = 0; i < NBULB_T; i++) {
        float x = -BOARD_X + 2.0f * BOARD_X * (float)i / (float)(NBULB_T - 1);
        float ph = g_clock * 5.0f - (float)nb++ * 0.9f;
        float k = 0.5f + 0.5f * sinf(ph);
        PG_V3 p = pg_v3(x, BOARD_TOP + 3.0f, BZ + 7.0f);
        glow_sprite(p, 12.0f, C(255, 200, 90), (int)(80 + 150 * k));
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.2f, 4.2f, 0, C((int)(180 + 75 * k), (int)(150 + 80 * k), (int)(70 + 90 * k)), PG3D_UNLIT);
    }
    for (int s = -1; s <= 1; s += 2)
        for (int i = 0; i < NBULB_S; i++) {
            float y = BOARD_TOP - 12.0f - 16.5f * (float)i;
            float ph = g_clock * 5.0f - (float)nb++ * 0.9f;
            float k = 0.5f + 0.5f * sinf(ph);
            PG_V3 p = pg_v3((float)s * (BOARD_X + 3.5f), y, BZ + 6.0f);
            glow_sprite(p, 12.0f, C(255, 200, 90), (int)(80 + 150 * k));
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.2f, 4.2f, 0, C((int)(180 + 75 * k), (int)(150 + 80 * k), (int)(70 + 90 * k)), PG3D_UNLIT);
        }
    mw_shadow(-BOARD_X - 3.5f, 0.5f, BZ + 2.0f, 12.0f, 0.4f);
    mw_shadow(BOARD_X + 3.5f, 0.5f, BZ + 2.0f, 12.0f, 0.4f);
}

static void draw_hole(int i, bool detail)
{
    const Hole *h = &g_h[i];
    float k = sstep(0.0f, 1.0f, h->act);
    if (k < 0.03f) return;
    float R = h->R * k;
    if (!detail) {                                           /* the cheap street version: a sunburst and a dark disc */
        const uint8_t *pl = PAL[g_cycle];
        PG_M4 m0 = pg_m4_mul(pg_m4_translate(h->x, h->y, BZ + 1.1f), pg_m4_scale(R, R, R));
        mw_mesh(g_star, pg3d_white(), &m0, C(pl[3], pl[4], pl[5]), PG3D_UNLIT);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(h->x, h->y, BZ + 2.0f), R * 1.75f, R * 1.75f, 0, C(8, 4, 26), PG3D_UNLIT);
        return;
    }
    float wob = 1.0f + 0.05f * sinf(h->shake * 14.0f) * h->shake;
    const uint8_t *pal = PAL[g_cycle];
    float lit = h->glow;
    PG_Color ring = C((int)lerpf(pal[0] * 0.8f, pal[0], lit), (int)lerpf(pal[1] * 0.8f, pal[1], lit), (int)lerpf(pal[2] * 0.8f, pal[2], lit));
    PG_Color st = C((int)lerpf(pal[3], pal[6], lit), (int)lerpf(pal[4], pal[7], lit), (int)lerpf(pal[5], pal[8], lit));
    PG_M4 mt = pg_m4_mul(pg_m4_translate(h->x, h->y, BZ), pg_m4_scale(R, R, R));
    mw_mesh(g_tube, pg3d_white(), &mt, MW_WHITE, PG3D_UNLIT | PG3D_TWOSIDED);
    mw_mesh(g_cap, pg3d_white(), &mt, MW_WHITE, PG3D_UNLIT | PG3D_TWOSIDED);
    if (lit > 0.5f && detail) {                              /* the ball that went in, sitting at the bottom of the cavity */
        PG_M4 mb = pg_m4_mul(pg_m4_translate(h->x, h->y - R * 0.32f, BZ - R * 0.22f), pg_m4_scale(R * 0.5f, R * 0.5f, R * 0.5f));
        mw_mesh(g_sph_lo, mw_tex(MW_TEX_RUBBER), &mb, C(255, 128, 22), 0);
    }
    if (h->lidv > 0.02f) {                                   /* the lid hinged at the top edge */
        float ang = -1.35f * (1.0f - h->lidv);
        PG_M4 ml = pg_m4_mul(pg_m4_translate(h->x, h->y + R, BZ + 1.8f), pg_m4_mul(pg_m4_rot_x(ang),
                   pg_m4_mul(pg_m4_translate(0, -R, 0), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(R * 1.04f, 0.9f, R * 1.04f)))));
        mw_mesh(g_disc, mw_tex(MW_TEX_METAL), &ml, C(70, 110, 220), 0);
        if (h->lidv > 0.9f && detail) mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(h->x, h->y, BZ + 3.6f), R * 0.7f, R * 0.7f, 0, C(250, 150, 36), PG3D_UNLIT);
    }
    PG_M4 ms = pg_m4_mul(pg_m4_translate(h->x, h->y, BZ + 1.1f), pg_m4_mul(pg_m4_rot_z(h->spin), pg_m4_scale(R * wob, R * wob, R)));
    mw_mesh(g_star, pg3d_white(), &ms, st, PG3D_UNLIT);
    PG_M4 mr = pg_m4_mul(pg_m4_translate(h->x, h->y, BZ + 2.4f), pg_m4_mul(pg_m4_scale(R * wob, R * wob, R), pg_m4_rot_x(PG_PI * 0.5f)));
    mw_mesh(g_ring, pg3d_white(), &mr, ring, PG3D_UNLIT);
    mw_shine(pg_v3(h->x - R * 0.62f, h->y + R * 0.78f, BZ + 6.0f), R * 0.22f, 0.3f);
    if (detail) {
        float pulse = 0.75f + 0.25f * sinf(g_clock * 3.2f + (float)i);
        if (lit > 0.02f) glow_sprite(pg_v3(h->x, h->y, BZ + 4.0f), R * 3.6f, C(pal[6], pal[7], pal[8]), (int)(120 * lit * pulse));
        else glow_sprite(pg_v3(h->x, h->y, BZ + 4.0f), R * 3.0f, C(pal[3], pal[4], pal[5]), (int)(34 * pulse));
    }
}

static void draw_flaps(bool detail)
{
    float f = sstep(0.0f, 1.0f, g_flap);
    float psi = 1.38f * f;
    for (int s = -1; s <= 1; s += 2) {
        PG_M4 m = pg_m4_mul(pg_m4_translate((float)s * FLAP_W, 172.0f, BZ + 1.7f), pg_m4_mul(pg_m4_rot_y(-(float)s * psi), pg_m4_scale(-(float)s, 1.0f, 1.0f)));
        mw_mesh(g_flapm, t_flap, &m, MW_WHITE, PG3D_TWOSIDED);
    }
    if (detail && f > 0.05f && g_phase != PH_PLAY) {                               /* what is inside the tent: a golden star and a glow */
        float tw = 0.7f + 0.3f * sinf(g_clock * 3.0f);
        glow_sprite(pg_v3(0, 188, BZ + 2.4f), 60.0f * f, C(255, 214, 110), (int)(190 * f * tw));
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(0, 190, BZ + 3.0f), 20.0f * f, 20.0f * f, g_clock * 0.6f, C(255, 226, 90), PG3D_UNLIT);
    }
}

static void draw_springboards(bool detail)
{
    if (g_gold_k < 0.03f) return;
    for (int s = 0; s < 2; s++) {
        float sg = s == 0 ? -1.0f : 1.0f;
        float t = clampf(g_spb_t[s], 0, 1);
        float press = (t < 1.0f ? sinf(PG_PI * clampf(t * 1.6f, 0, 1)) * (1.0f - t) : 0.0f);
        float k = sstep(0, 1, g_gold_k);
        PG_M4 m = pg_m4_mul(pg_m4_translate(sg * 124.0f, 134.0f - 1.0f * press, BZ + 14.0f * k - 4.0f * (1.0f - k)),
                  pg_m4_mul(pg_m4_rot_z(-sg * (0.45f + 0.2f * press)), pg_m4_scale(1.0f, 1.0f - 0.35f * press, 1.0f)));
        mw_mesh(g_plate, mw_tex(MW_TEX_PAINT), &m, C(255, 190, 40), 0);
        PG_M4 mp = pg_m4_translate(sg * 124.0f, 125.0f, BZ + 8.0f * k);
        mw_mesh(g_sph_lo, mw_tex(MW_TEX_METAL), &mp, C(200, 210, 240), 0);
        (void)detail;
    }
}

static void draw_swallowed(void)
{
    for (int k = 0; k < NSW; k++) {
        const Sw *w = &g_sw[k];
        if (!w->live) continue;
        float u = clampf(w->t / 0.22f, 0, 1);
        PG_V3 p = pg_v3(lerpf(w->p0.x, w->x, u), lerpf(w->p0.y, w->y - w->R * 0.2f, u), BZ - 1.0f - 0.2f * w->R * u);
        float r = MW_BALL_R * (1.0f - 0.4f * u);
        float c = 1.0f - 0.6f * u;
        PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_scale(r, r, r));
        mw_mesh(g_sph_lo, mw_tex(MW_TEX_RUBBER), &m, C((int)(255 * c), (int)(128 * c), (int)(22 * c)), 0);
    }
}

static void draw_returns(void)
{
    for (int k = 0; k < NRET; k++) {
        const Ret *r = &g_ret[k];
        if (!r->live || r->wait > 0) continue;
        PG_V3 p;
        if (r->phase == 0) {
            PG_V3 q = pad_pt(r->x, PADL - r->s);
            p = pg_v3_add(q, pg_v3_scale(pad_n(), MW_BALL_R));
        } else {
            PG_V3 q = pad_pt(r->x, -2.0f);
            p = pg_v3(q.x, q.y + MW_BALL_R + r->fy, q.z + 3.0f);
        }
        draw_ball_at(p, MW_BALL_R, 0, pg_v3(r->roll, 0, 0), true);
        ball_shadow(p, MW_BALL_R);
    }
}

static void draw(bool active)
{
    draw_board_face();
    draw_sides();
    draw_pad(active);
    draw_pad_rails(active);
    draw_frame(active);
    for (int i = 0; i < NHOLE; i++) draw_hole(i, active);
    draw_flaps(active);
    draw_springboards(active);
    if (!active) return;
    draw_swallowed();
    draw_returns();
}

static void shutdown(void) { free_all(); }

static void init(void)
{
    PG_Image *big = pg_img_new(BW, BH, 0xFF000000u);
    paint_board(big);
    for (int c = 0; c < 3; c++) t_board[c] = slice128(big, c);
    pg_img_free(big);
    PG_Image *pad = pg_img_new(256, 128, 0xFF000000u);
    paint_pad(pad);
    for (int c = 0; c < 2; c++) t_pad[c] = slice128(pad, c);
    pg_img_free(pad);
    t_flap = paint_flap();
    t_cab = paint_cab();

    g_panel = make_panel(90.0f, 90.0f, 3, 3);
    g_back = make_panel(306.0f, 124.0f, 6, 2);
    g_side[0] = make_side(-1.0f); g_side[1] = make_side(1.0f);
    for (int h = 0; h < 2; h++) {
        g_pad[h] = make_pad(h == 0 ? -PADW : 0.0f, PADW, 8, 8);
        g_pad_lo[h] = make_pad(h == 0 ? -PADW : 0.0f, PADW, 2, 2);
    }
    g_star = make_star();
    g_ring = pg_mesh_torus(1.06f, 0.115f, 12, 4);
    g_tube = make_tube(); g_cap = make_cap();
    g_disc = pg_mesh_cylinder(1.0f, 1.0f, 14);
    g_flapm = make_flap();
    g_hdr = pg_mesh_bevel_box(BOARD_X + 7.0f, 3.2f, 3.2f, 1.1f);
    g_post = pg_mesh_bevel_box(3.4f, 56.0f, 3.6f, 1.1f);
    g_post_s = pg_mesh_bevel_box(3.6f, 3.6f, 3.6f, 1.2f);
    g_rail = pg_mesh_bevel_box(2.6f, 2.6f, PADL * 0.5f + 1.0f, 1.0f);
    g_lip = pg_mesh_bevel_box(PADW + 5.4f, 2.8f, 2.2f, 1.0f);
    g_plate = pg_mesh_bevel_box(14.0f, 2.4f, 8.0f, 1.0f);
    g_sph = pg_mesh_sphere(1.0f, 12, 8);
    g_sph_lo = pg_mesh_sphere(1.0f, 8, 5);

    memset(g_h, 0, sizeof g_h); memset(g_bs, 0, sizeof g_bs); memset(g_sw, 0, sizeof g_sw); memset(g_ret, 0, sizeof g_ret);
    memset(g_dent, 0, sizeof g_dent); memset(g_pend, 0, sizeof g_pend);
    g_clock = 0; g_round = 0; g_th = PAD_TH0; g_pend_n = 0; g_dent_n = 0;
    g_spb_t[0] = g_spb_t[1] = 1.0f;
    g_boing_cool = g_clunk_cool = g_chime_cool = 0;
    start_round(0, true);
}

static void enter(void) {}

const MwBooth mw_booth_bounce = {
    "bounce",
    { { 30, 60, 180, 255 }, { 250, 200, 40, 255 }, { 40, 30, 90, 255 }, { 240, 110, 30, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 150, 260 }, { 0, 136, -300 }, 31 }
};

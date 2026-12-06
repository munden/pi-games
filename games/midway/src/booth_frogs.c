/* booth_frogs.c - FROG LAUNCH.
 *
 * A lily pond in a painted wooden tub fills the back of the booth.  In front of it, on a green bench, stand
 * see-saw catapults: a long painted plank on a post, a big padded DRUM (bullseye and star) tilted toward the
 * child on the near end, and a chunky rubber frog sitting in a cup on the far end.  A thrown ball that meets the
 * drum slams the see-saw down and flings the frog in a high arc, one somersault, legs stretched, toward the pond.
 *   - WHERE on the drum the ball lands steers the frog: left/right of centre = left/right, the upper part of the
 *     drum = far, the lower part = near.  A kind magnet then bends the flight onto a free lily pad that the frog
 *     would have missed by a little (the magnet grows if nothing was scored for 40 s).
 *   - a landing: the pad dips and rocks, a ring ripples out, the frog croaks (two soft tones) and sits there
 *     facing the player.  A pad holds one frog.
 *   - a miss: a splash, the frog bobs up, swims with little kicks to the nearest free pad (or back to the bank),
 *     climbs out and hops back on a catapult.  Nothing is ever lost.
 *   - a ball that hits a frog makes it hop and croak (a frog on a pad hops to another free pad), a ball that
 *     hits a pad or the water makes ripples and a bob; the ball then floats a moment and sinks.
 * Round: every lily pad (at most five) holds a frog -> prize; the frogs dive in with little splashes, the pads
 * glide to a new arrangement and fresh frogs pop in.  Rounds: still pads / pads circling / a far golden pad (needs
 * the top of the drum) / a pad on a swimming turtle / five catapults and seven pads.  Colours change each lap.
 *
 * Booth space (cm).  All state static, no allocation after init.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>
#include <stddef.h>

/* ------------------------------------------------------------------ the set */
#define POND_Z     (-230.0f)
#define RIM_RX      136.0f          /* outer edge of the tub */
#define RIM_RZ       86.0f
#define WAT_RX      122.0f          /* inner edge (the water) */
#define WAT_RZ       72.0f
#define WATER_Y      62.0f
#define RIM_Y        70.0f
#define BENCH_Y      78.0f
#define BENCH_Z    (-82.0f)
#define PIV_Y       100.0f
#define PIV_Z       (-80.0f)
#define PAD_R        22.0f          /* the drum */
#define ANG_REST    (-0.06f)
#define ANG_SLAM      0.52f
#define SEAT_Z      (-34.0f)        /* the frog's cup, plank space */
#define SEAT_Y        10.4f
#define DRUM_Y         6.0f
#define DRUM_Z        26.0f

#define MAXPAD   8
#define MAXLAU   5
#define MAXFROG  8
#define MAXRIP  10
#define NSLOT    4
#define NPAL     8

enum { PM_STILL, PM_ORBIT, PM_TURTLE };
enum { FS_OFF, FS_QUEUE, FS_HOP, FS_SEAT, FS_FLY, FS_PAD, FS_WATER, FS_SWIM, FS_DIVE };
enum { AF_SEAT, AF_PAD, AF_QUEUE, AF_VANISH };
enum { P_PLAY, P_WIN, P_DIVE };

typedef struct {
    bool  used;
    float sc, r;
    int   mode;
    float bx, bz, ax, az, a0, w, ph, amp;
    float x, z, y, fx, fz, mix;
    bool  gold, flower;
    float yaw, dip, dipv, tx, txv, tz, tzv, bob;
    int   frog, reserved;
    float hx, hz;                           /* heading (turtle) */
} Pad;

typedef struct {
    bool  used;
    float x, tx, sc, ang, angv, slam, cool;
    bool  released;
    int   frog, incoming;
    float du, dv;
    int   auto_pad;
    PG_Color col;
} Lau;

typedef struct {
    int   st, after, aarg;
    PG_V3 p, p0, p1, v;
    float t, dur, hh, T;
    float yaw, pitch, tumble, sq, sqv, appear, ext, croak, blink, blink_t, idle_t, ph, by, bounce, hitcd;
    float look_x, look_y, swim_ph, rip_t, wait;
    int   lau, pad, slot, home, fpad;
    PG_V3 land, dest;
    PG_Color col, thigh, eye;
    bool  gold;
    float off_x, off_z;
} Frog;

typedef struct { bool live; float x, z, t, dur, r, w; } Rip;
typedef struct { bool on; int pad, mode; float ox, oz, t, ph; PG_V3 v; } Fb;
typedef struct { float t; int k; float a; } Snd;

static Pad   g_pad[MAXPAD];
static Lau   g_lau[MAXLAU];
static Frog  g_frog[MAXFROG];
static Rip   g_rip[MAXRIP];
static Fb    g_fb[MW_MAX_BALLS];
static Snd   g_snd[10];
static int   g_slot[NSLOT];
static int   g_nlau, g_nfrog, g_npad, g_goal, g_round, g_phase;
static float g_clock, g_since, g_phase_t, g_drip, g_rib_cd, g_plip_cd, g_stall;
static bool  g_active, g_prize_called;
static PG_V3 g_look; static float g_look_w;
static uint32_t g_look_serial;
static float g_turtle_rip;

static PG_M4 g_id;
static PG_Mesh *m_tub_near, *m_tub_back, *m_pad, *m_flower, *m_body, *m_eye, *m_ell, *m_plank, *m_drum, *m_cup, *m_post;
static PG_Mesh *m_bench, *m_trim, *m_shell, *m_lantern, *m_board;
static PG_Tex t_water, t_pad, t_frog, t_tub, t_drum, t_ring, t_board, t_shell, t_reed, t_spr;

static const PG_Color PAL_COL[NPAL] = {
    { 70, 196, 62, 255 }, { 176, 232, 48, 255 }, { 255, 132, 30, 255 }, { 52, 124, 246, 255 },
    { 44, 208, 96, 255 }, { 255, 198, 44, 255 }, { 152, 84, 232, 255 }, { 240, 224, 60, 255 } };
static const PG_Color PLANK_COL[MAXLAU] = {
    { 226, 62, 52, 255 }, { 250, 206, 52, 255 }, { 54, 116, 226, 255 }, { 244, 132, 44, 255 }, { 44, 176, 126, 255 } };

/* ------------------------------------------------------------------ small helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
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
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static float ease_back(float t)
{
    t = clampf(t, 0, 1);
    const float c1 = 2.2f, c3 = c1 + 1.0f, u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}
static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }
static PG_M4 m_t(float x, float y, float z) { return pg_m4_translate(x, y, z); }
static PG_M4 mm(PG_M4 a, PG_M4 b) { return pg_m4_mul(a, b); }

/* ------------------------------------------------------------------ tiny mesh builder (winding follows the normals) */
typedef struct { PG_Vertex *v; uint16_t *i; int nv, ni, cv, ci; } MB;
static PG_Vertex g_sv[1400];
static uint16_t  g_si[4200];
static void mb_begin(MB *b) { b->v = g_sv; b->i = g_si; b->nv = b->ni = 0; b->cv = 1400; b->ci = 4200; }
static int mb_v(MB *b, PG_V3 p, PG_V3 n, float u, float v, PG_Color c)
{
    if (b->nv >= b->cv) return b->nv - 1;
    PG_Vertex *o = &b->v[b->nv];
    o->x = p.x; o->y = p.y; o->z = p.z; o->nx = n.x; o->ny = n.y; o->nz = n.z; o->u = u; o->v = v; o->c = c;
    return b->nv++;
}
static void mb_t(MB *b, int a, int c, int d)
{
    if (b->ni + 3 > b->ci) return;
    const PG_Vertex *A = &b->v[a], *Bv = &b->v[c], *Cv = &b->v[d];
    PG_V3 e1 = pg_v3(Bv->x - A->x, Bv->y - A->y, Bv->z - A->z), e2 = pg_v3(Cv->x - A->x, Cv->y - A->y, Cv->z - A->z);
    PG_V3 n = pg_v3_cross(e1, e2);
    PG_V3 vn = pg_v3(A->nx + Bv->nx + Cv->nx, A->ny + Bv->ny + Cv->ny, A->nz + Bv->nz + Cv->nz);
    if (pg_v3_dot(n, vn) < 0) { int t = c; c = d; d = t; }
    b->i[b->ni++] = (uint16_t)a; b->i[b->ni++] = (uint16_t)c; b->i[b->ni++] = (uint16_t)d;
}
static PG_Mesh *mb_end(MB *b) { return pg_mesh_build(b->v, b->nv, b->i, b->ni); }

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_water(void)                 /* deep teal, lighter caustic squiggles, dark vignette */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float u = (float)x / 127.0f, v = (float)y / 127.0f;
            float dx = u - 0.5f, dy = v - 0.5f, d = sqrtf(dx * dx + dy * dy) * 2.0f;
            float a = sinf(u * PG_TAU * 3.0f + 2.2f * sinf(v * PG_TAU * 2.0f) + 0.7f);
            float b = sinf(v * PG_TAU * 3.0f + 2.0f * sinf(u * PG_TAU * 2.0f) + 1.9f);
            float c2 = sinf((u + v) * PG_TAU * 2.5f + 1.7f * sinf((u - v) * PG_TAU * 2.0f));
            float net = fminf(fabsf(a * b), fabsf(b * c2) * 1.3f);
            float line = 1.0f - sstep(0.0f, 0.15f, net);
            float n = 0.92f + 0.16f * rn(x, y, 5);
            float depth = 1.0f - 0.55f * clampf(d * d, 0, 1);
            float r = (8 + 20 * depth) * n, g = (66 + 52 * depth) * n, bl = (86 + 52 * depth) * n;
            r += line * 90 * depth; g += line * 170 * depth; bl += line * 160 * depth;
            if (rn(x, y, 9) > 0.992f) { r += 60; g += 80; bl += 70; }
            im->px[y * 128 + x] = px3(r, g, bl);
        }
    return finish(im);
}

static PG_Tex paint_pad(void)                   /* neutral light green-grey: tint it green or gold */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = ((float)x + 0.5f - 32.0f) / 32.0f, dy = ((float)y + 0.5f - 32.0f) / 32.0f;
            float d = sqrtf(dx * dx + dy * dy), an = atan2f(dy, dx);
            float k = 0.86f + 0.10f * sinf(an * 3.0f + d * 4.0f) + 0.08f * (rn(x, y, 3) - 0.5f);
            float vein = fabsf(sinf(an * 7.0f + 0.4f));                                     /* 14 radial veins */
            float vl = 1.0f - sstep(0.0f, 0.12f, vein) ;
            float fade = sstep(0.12f, 0.35f, d) * (1.0f - sstep(0.78f, 0.98f, d));
            k -= 0.30f * vl * fade;
            float vein2 = fabsf(sinf(an * 14.0f + 0.9f));
            k -= 0.12f * (1.0f - sstep(0.0f, 0.10f, vein2)) * sstep(0.45f, 0.7f, d) * (1.0f - sstep(0.8f, 0.97f, d));
            if (d < 0.14f) k *= 0.62f + 0.38f * d / 0.14f;                                    /* the navel */
            if (d > 0.9f) k *= 0.62f + 0.38f * (1.0f - clampf((d - 0.9f) / 0.1f, 0, 1));      /* the turned-up edge is darker */
            else if (d > 0.82f) k *= 1.10f;                                                   /* lit rim */
            float dr = ((float)x - 20.0f) * ((float)x - 20.0f) + ((float)y - 24.0f) * ((float)y - 24.0f);
            float dr2 = ((float)x - 44.0f) * ((float)x - 44.0f) + ((float)y - 40.0f) * ((float)y - 40.0f);
            if (dr < 5.0f || dr2 < 4.0f) k += 0.25f;                                          /* water drops */
            float c = clampf(k * 255.0f, 0, 255);
            im->px[y * 64 + x] = px3(c, c, c);
        }
    return finish(im);
}

static PG_Tex paint_frog(void)                  /* v runs belly (top rows) -> top of the head; u = 0.5 faces the player */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float k = 0.84f + 0.05f * sinf(u * PG_TAU * 3.0f) + 0.06f * (rn(x, y, 2) - 0.5f);
            float front = fabsf(u - 0.5f);
            if (v < 0.5f && front < 0.2f) k = 1.0f - 0.10f * sstep(0.12f, 0.2f, front) + 0.03f * (rn(x, y, 8) - 0.5f);   /* pale belly and throat */
            else if (v < 0.5f && front < 0.28f) k = lerpf(1.0f, k, sstep(0.2f, 0.28f, front));
            if (v < 0.07f) k *= 0.85f + 0.15f * (v / 0.07f);
            if (v > 0.52f && (front > 0.14f || v > 0.6f)) {                                  /* spots on head, back and sides */
                for (int s = 0; s < 11; s++) {
                    float sx = 0.04f + 0.092f * (float)s + 0.02f * sinf((float)s * 4.1f), sy = 0.58f + 0.38f * rn(s, 1, 77);
                    if (fabsf(sx - 0.5f) < 0.11f && sy < 0.74f) continue;
                    float ex = (u - sx) / 0.034f, ey = (v - sy) / 0.07f;
                    float q = ex * ex + ey * ey;
                    if (q < 1.0f) k *= 0.64f + 0.36f * q;
                }
            }
            float mouth = 0.50f + 0.020f * powf((u - 0.5f) / 0.18f, 2.0f);                    /* a wide, slightly smiling mouth */
            float md = fabsf(v - mouth);
            if (front < 0.19f && md < 0.018f) k = 0.12f;
            else if (front < 0.19f && md < 0.03f) k *= 0.8f;
            if (front < 0.025f && v > 0.62f && v < 0.68f) k *= 0.55f;                          /* two little nostrils */
            im->px[y * 64 + x] = px3(k * 255.0f, k * 255.0f, k * 255.0f);
        }
    return finish(im);
}

static PG_Tex paint_tub(void)                   /* painted planks, gold bands: v = 0 is the top */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = (float)y / 63.0f;
            int pl = x / 8;
            float seam = (float)(x & 7);
            float k = 0.86f + 0.14f * rn(pl, 4, 12) + 0.07f * sinf((float)y * 0.4f + (float)pl * 3.0f) + 0.05f * (rn(x, y, 6) - 0.5f);
            if (seam < 1.0f) k *= 0.55f;
            else if (seam < 2.0f) k *= 0.85f;
            float r = 22 * k, g = 104 * k, b = 98 * k;
            float edge = fminf(v, 1.0f - v);
            bool band = v < 0.13f || v > 0.87f || fabsf(v - 0.5f) < 0.035f;
            if (band) {
                float kk = 0.78f + 0.22f * sinf((float)x * 0.7f) * 0.3f + 0.2f * rn(x, y, 31);
                r = 232 * kk; g = 176 * kk; b = 62 * kk;
                float bev = fabsf(v < 0.5f ? (v < 0.13f ? v - 0.065f : v - 0.5f) : (v > 0.87f ? v - 0.935f : v - 0.5f));
                if (bev > 0.05f) { r *= 0.55f; g *= 0.55f; b *= 0.55f; }
            } else if (edge < 0.2f && (v < 0.2f || v > 0.8f)) {
                r *= 0.7f; g *= 0.7f; b *= 0.7f;
            }
            if (!band && (x % 16) == 8 && (y % 14) == 7) { r = 240; g = 200; b = 110; }      /* a brass stud */
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_drum(void)                  /* the target: a padded drum head with rings and a star; corners = leather */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = ((float)x + 0.5f - 32.0f) / 32.0f, dy = ((float)y + 0.5f - 32.0f) / 32.0f;
            float d = sqrtf(dx * dx + dy * dy);
            float r, g, b;
            float n = 0.94f + 0.12f * rn(x, y, 14);
            if (d > 0.93f) { r = 236; g = 186; b = 58; if ((x / 4 + y / 4) & 1) { r *= 0.82f; g *= 0.82f; b *= 0.82f; } }   /* brass-studded hoop */
            else if (d > 0.80f) { r = 226; g = 42; b = 54; }
            else if (d > 0.64f) { r = 252; g = 248; b = 238; }
            else if (d > 0.48f) { r = 42; g = 96; b = 214; }
            else if (d > 0.32f) { r = 252; g = 248; b = 238; }
            else { r = 250; g = 206; b = 40; }
            if (d < 0.93f) {
                float sh = 1.0f - 0.14f * clampf(dx * 0.6f + dy * 0.8f, -1, 1);                 /* padded: lit from the top left */
                r *= sh; g *= sh; b *= sh;
                if (d < 0.32f) {
                    float an = atan2f(dy, dx) + PG_PI * 0.5f;
                    float star = 0.5f + 0.5f * cosf(an * 5.0f);
                    if (d < 0.07f + 0.23f * powf(star, 2.2f)) { r = 226; g = 36; b = 48; }
                }
            } else if (d < 0.97f) { r *= 0.6f; g *= 0.6f; b *= 0.6f; }
            if (d < 0.93f && dx < -0.1f && dy < -0.1f && d > 0.34f && d < 0.78f && (dx + dy) < -0.9f) { r += 30; g += 30; b += 30; }
            if (d >= 1.0f) { r = 116; g = 70; b = 40; n = 0.9f + 0.2f * rn(x, y, 16); }
            im->px[y * 64 + x] = px3(r * n, g * n, b * n);
        }
    return finish(im);
}

static PG_Tex paint_ring(void)                  /* alpha band for ripples: v runs across the ring */
{
    PG_Image *im = pg_img_new(16, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++) {
        float v = ((float)y + 0.5f) / 32.0f;
        float a = expf(-powf((v - 0.5f) / 0.2f, 2.0f));
        for (int x = 0; x < 16; x++) im->px[y * 16 + x] = PG_ARGB((uint32_t)(a * 255.0f), 255, 255, 255);
    }
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex paint_board(void)                 /* the painted mural behind the pond: moon, lilies, cattails, fireflies */
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float u = (float)x / 127.0f, v = (float)y / 63.0f;
            float r = lerpf(10, 28, v), g = lerpf(38, 96, v), b = lerpf(70, 108, v);
            float mx = (u - 0.76f) * 2.0f, my = (v - 0.30f) * 1.0f, md = sqrtf(mx * mx + my * my);
            float halo = expf(-md * md / 0.05f);
            r += 70 * halo; g += 76 * halo; b += 40 * halo;
            if (md < 0.14f) { float k = 0.9f + 0.1f * rn(x, y, 3); r = 250 * k; g = 232 * k; b = 168 * k; if (md > 0.1f) { r -= 20; g -= 20; } }
            float ly = 0.80f + 0.03f * sinf(u * 40.0f);                                        /* far shore */
            if (v > ly) { r = 8 + 6 * rn(x, y, 5); g = 36 + 20 * (v - ly) * 8; b = 44; }
            for (int c = 0; c < 6; c++) {                                                       /* cattail stalks */
                float cx = 0.08f + 0.17f * (float)c + 0.03f * sinf((float)c * 2.0f);
                float top = 0.28f + 0.14f * rn(c, 2, 5);
                float sway = 0.02f * sinf((v - top) * 6.0f + (float)c);
                if (v > top && fabsf(u - cx - sway) < 0.007f) { r = 12; g = 54; b = 40; }
                if (v > top - 0.04f && v < top + 0.10f && fabsf(u - cx - sway) < 0.016f) { r = 70; g = 38; b = 20; }
            }
            for (int f = 0; f < 9; f++) {                                                       /* fireflies */
                float fx = rn(f, 3, 9), fy = 0.15f + 0.5f * rn(f, 4, 9);
                float q = (u - fx) * (u - fx) * 4.0f + (v - fy) * (v - fy);
                if (q < 0.0006f) { r = 255; g = 240; b = 140; }
                else if (q < 0.004f) { r += 40; g += 50; b += 10; }
            }
            if (rn(x, y, 21) > 0.992f && v < 0.5f) { r = 230; g = 240; b = 255; }               /* stars */
            float n = 0.95f + 0.1f * rn(x, y, 33);
            im->px[y * 128 + x] = px3(r * n, g * n, b * n);
        }
    return finish(im);
}

static PG_Tex paint_shell(void)                 /* turtle shell: hexagon scutes (u around, v up the dome) */
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 31.0f;
            float px = u * 8.0f + (((int)(v * 5.0f)) & 1) * 0.5f, py = v * 5.0f;
            float fx = px - floorf(px), fy = py - floorf(py);
            float e = fminf(fminf(fx, 1 - fx), fminf(fy, 1 - fy));
            float k = 0.9f + 0.1f * rn((int)px, (int)py, 3) + 0.05f * (rn(x, y, 8) - 0.5f);
            float r = 92 * k, g = 124 * k, b = 52 * k;
            if (e < 0.1f) { r = 48; g = 62; b = 30; }
            else if (e < 0.2f) { r *= 1.12f; g *= 1.12f; b *= 1.1f; }
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_reed(void)                  /* u 0..0.4: a green stem, u 0.55..1: a cattail head (alpha around them) */
{
    PG_Image *im = pg_img_new(32, 64, 0x00FFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 32; x++) {
            float u = (float)x / 31.0f;
            if (u < 0.45f) {
                float c = (u - 0.2f) / 0.2f;
                if (fabsf(c) < 1.0f) { float k = 0.8f + 0.25f * (1.0f - fabsf(c)) + 0.1f * rn(x, y, 3); im->px[y * 32 + x] = px3(48 * k, 130 * k, 56 * k); }
            } else if (u > 0.55f) {
                float c = (u - 0.775f) / 0.225f, d = ((float)y - 32.0f) / 31.0f;
                float q = c * c * 1.0f + powf(d, 6.0f);
                if (q < 1.0f) {
                    float k = 0.8f + 0.25f * (1.0f - fabsf(c)) + 0.2f * (rn(x, y, 5) - 0.5f);
                    if (((y / 3) & 1) && rn(x, y, 6) > 0.5f) k *= 0.8f;
                    im->px[y * 32 + x] = px3(110 * k, 62 * k, 30 * k);
                }
            }
        }
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex paint_spr(void)                   /* a little frog silhouette for the street view (tint it) */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float nx = ((float)x + 0.5f - 16.0f) / 14.0f, ny = ((float)y + 0.5f - 19.0f) / 10.5f;
            float d = sqrtf(nx * nx + ny * ny), a = clampf((1.0f - d) * 6.0f, 0, 1);
            float sh = 0.66f + 0.34f * clampf(0.5f - nx * 0.4f - ny * 0.5f, 0, 1);
            float c = sh * 235.0f;
            float ex = fabsf(nx) - 0.5f, ey = ((float)y + 0.5f - 7.5f) / 4.6f;
            float de = sqrtf(ex * ex * 1.3f + ey * ey);
            if (de < 1.0f) { a = 1.0f; c = (de < 0.45f) ? 24.0f : 250.0f; }
            if (a > 0.0f) im->px[y * 32 + x] = PG_ARGB((uint32_t)(a * 255.0f), (uint32_t)c, (uint32_t)c, (uint32_t)c);
        }
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

/* ------------------------------------------------------------------ meshes */
static void ep(float rx, float rz, float th, float *x, float *z) { *x = rx * cosf(th); *z = POND_Z + rz * sinf(th); }

/* the tub, half by half.  half 0 = the near half (th 0..pi, sorted geometry), half 1 = the back half (BG). */
static PG_Mesh *make_tub(int half)
{
    const int N = 16;
    MB b; mb_begin(&b);
    const PG_Color w = pg_rgb(255, 255, 255);
    for (int row = 0; row < 5; row++) {
        /* row table: outer radius scale, y, normal tilt, v */
        static const float oy[5] = { 0.0f, RIM_Y - 1.0f, RIM_Y + 2.6f, RIM_Y + 2.6f, 50.0f };
        static const float orx[5] = { RIM_RX, RIM_RX, RIM_RX - 4.0f, WAT_RX + 4.0f, WAT_RX };
        static const float orz[5] = { RIM_RZ, RIM_RZ, RIM_RZ - 4.0f, WAT_RZ + 4.0f, WAT_RZ };
        for (int i = 0; i <= N; i++) {
            float th = (half == 0 ? 0.0f : PG_PI) + PG_PI * (float)i / (float)N;
            float x, z;
            ep(orx[row], orz[row], th, &x, &z);
            float cx = cosf(th), cz = sinf(th);
            PG_V3 n;
            if (row < 2) n = pg_v3(cx, 0, cz);
            else if (row == 2) n = pg_v3_norm(pg_v3(cx * 0.7f, 0.7f, cz * 0.7f));
            else if (row == 3) n = pg_v3_norm(pg_v3(-cx * 0.7f, 0.7f, -cz * 0.7f));
            else n = pg_v3(-cx, 0, -cz);
            float u = (half == 0 ? 0.0f : 0.5f) + 0.5f * (float)i / (float)N;
            float v = row == 0 ? 1.0f : row == 1 ? 0.0f : 0.0f;
            if (row == 4) v = 0.9f;
            if (row >= 2 && row <= 3) v = 0.04f;
            PG_Color c = w;
            if (row == 4) c = C(120, 150, 140);
            if (row >= 2 && row <= 3) c = C(255, 232, 180);
            mb_v(&b, pg_v3(x, oy[row], z), n, u, v, c);
        }
    }
    int W = N + 1;
    if (half == 0) {
        for (int row = 0; row < 3; row++)
            for (int i = 0; i < N; i++) { int a = row * W + i; mb_t(&b, a, a + 1, a + W + 1); mb_t(&b, a, a + W + 1, a + W); }
    } else {
        for (int row = 2; row < 4; row++)
            for (int i = 0; i < N; i++) { int a = row * W + i; mb_t(&b, a, a + 1, a + W + 1); mb_t(&b, a, a + W + 1, a + W); }
    }
    return mb_end(&b);
}

static PG_Mesh *make_pad(void)                  /* unit radius, a wedge missing (the notch), turned-up rim */
{
    const int S = 14;
    MB b; mb_begin(&b);
    PG_Color w = pg_rgb(255, 255, 255);
    int c = mb_v(&b, pg_v3(0, 0, 0), pg_v3(0, 1, 0), 0.5f, 0.5f, w);
    int in[S + 1], out[S + 1];
    for (int i = 0; i <= S; i++) {
        float a = 0.20f + (PG_TAU - 0.40f) * (float)i / (float)S;
        float ca = cosf(a), sa = sinf(a);
        in[i] = mb_v(&b, pg_v3(ca * 0.70f, 0.0f, sa * 0.70f), pg_v3(0, 1, 0), 0.5f + 0.35f * ca, 0.5f + 0.35f * sa, w);
        out[i] = mb_v(&b, pg_v3(ca, 1.5f, sa), pg_v3_norm(pg_v3(-ca * 0.3f, 1.0f, -sa * 0.3f)), 0.5f + 0.5f * ca, 0.5f + 0.5f * sa, w);
    }
    for (int i = 0; i < S; i++) {
        mb_t(&b, c, in[i], in[i + 1]);
        mb_t(&b, in[i], out[i], out[i + 1]); mb_t(&b, in[i], out[i + 1], in[i + 1]);
    }
    return mb_end(&b);
}

static PG_Mesh *make_flower(void)               /* a lotus: three rings of petals, white at the base, pink at the tip */
{
    MB b; mb_begin(&b);
    static const int   cnt[3] = { 8, 6, 4 };
    static const float tilt[3] = { 1.15f, 0.65f, 0.25f }, len[3] = { 8.5f, 7.6f, 6.4f }, wid[3] = { 3.4f, 3.2f, 2.8f };
    for (int ring = 0; ring < 3; ring++)
        for (int p = 0; p < cnt[ring]; p++) {
            float phi = PG_TAU * ((float)p + 0.5f * (float)ring) / (float)cnt[ring];
            float cp = cosf(phi), sp = sinf(phi), ct = cosf(tilt[ring]), st = sinf(tilt[ring]);
            PG_V3 pts[4] = { pg_v3(0, 0, 0), pg_v3(wid[ring], len[ring] * 0.45f, 0.8f), pg_v3(-wid[ring], len[ring] * 0.45f, 0.8f), pg_v3(0, len[ring], -1.4f) };
            PG_Color cl[4] = { C(255, 250, 244), C(255, 214, 230), C(255, 214, 230), C(255, 120, 176) };
            int id[4];
            PG_V3 nrm = pg_v3(0, 0, 1);
            for (int k = 0; k < 4; k++) {
                /* lean outward (+z local = outward) by tilt about x, then spin about y by phi */
                PG_V3 q = pg_v3(pts[k].x, pts[k].y * ct - pts[k].z * st, pts[k].y * st + pts[k].z * ct + 0.0f);
                q.z += 1.0f;
                PG_V3 wq = pg_v3(q.x * cp + q.z * sp, q.y, -q.x * sp + q.z * cp);
                PG_V3 nn = pg_v3(0, -st, ct);
                nn = pg_v3(nn.x * cp + nn.z * sp, nn.y, -nn.x * sp + nn.z * cp);
                (void)nrm;
                id[k] = mb_v(&b, wq, nn, 0.5f, 0.5f, cl[k]);
            }
            mb_t(&b, id[0], id[1], id[2]); mb_t(&b, id[2], id[1], id[3]);
        }
    int c = mb_v(&b, pg_v3(0, 2.2f, 0), pg_v3(0, 1, 0), 0.5f, 0.5f, C(255, 214, 70));
    for (int i = 0; i < 6; i++) {
        float a0 = PG_TAU * (float)i / 6.0f, a1 = PG_TAU * (float)(i + 1) / 6.0f;
        int p0 = mb_v(&b, pg_v3(cosf(a0) * 2.2f, 1.6f, sinf(a0) * 2.2f), pg_v3(0, 1, 0), 0.5f, 0.5f, C(240, 170, 40));
        int p1 = mb_v(&b, pg_v3(cosf(a1) * 2.2f, 1.6f, sinf(a1) * 2.2f), pg_v3(0, 1, 0), 0.5f, 0.5f, C(240, 170, 40));
        mb_t(&b, c, p0, p1);
    }
    return mb_end(&b);
}

static PG_Mesh *make_board(void)                /* BG grid for the mural */
{
    MB b; mb_begin(&b);
    const int NX = 4, NY = 2;
    for (int j = 0; j <= NY; j++)
        for (int i = 0; i <= NX; i++)
            mb_v(&b, pg_v3(-152.0f + 304.0f * (float)i / NX, 242.0f - 196.0f * (float)j / NY, 0), pg_v3(0, 0, 1), (float)i / NX, (float)j / NY, pg_rgb(255, 255, 255));
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) { int a = j * (NX + 1) + i; mb_t(&b, a, a + NX + 1, a + NX + 2); mb_t(&b, a, a + NX + 2, a + 1); }
    return mb_end(&b);
}

static void init_meshes(void)
{
    m_tub_near = make_tub(0);
    m_tub_back = make_tub(1);
    m_pad = make_pad();
    m_flower = make_flower();
    m_board = make_board();
    {   /* the frog's body: a chunky, wide blob; front = +z, feet on y = 0 */
        static const float prof[] = { 10.0f, 0.0f, 14.5f, 4.5f, 14.5f, 11.5f, 10.5f, 17.5f, 4.5f, 20.8f, 0.01f, 21.8f };
        m_body = mw_mesh_lathe(prof, 6, 10, false, false);
    }
    {   /* an eye dome with its colours baked in: cream lid, amber iris, black bead */
        static const float prof[] = { 5.2f, 0.5f, 4.6f, 3.3f, 2.8f, 5.0f, 1.0f, 5.9f, 0.01f, 6.2f };
        m_eye = mw_mesh_lathe(prof, 5, 8, false, false);
        for (int i = 0; i < m_eye->nv; i++) {
            float y = m_eye->v[i].y;
            PG_Color c = C(236, 242, 214);
            if (y > 5.6f) c = C(8, 6, 6);
            else if (y > 4.6f) c = C(44, 20, 6);
            else if (y > 3.0f) c = C(238, 170, 38);
            m_eye->v[i].c = c;
        }
    }
    {   /* an ellipsoid with its long axis on y: legs, flippers, the turtle's head */
        static const float prof[] = { 0.01f, -1.0f, 0.87f, -0.5f, 0.87f, 0.5f, 0.01f, 1.0f };
        m_ell = mw_mesh_lathe(prof, 4, 7, false, false);
    }
    m_plank = pg_mesh_bevel_box(16.0f, 2.4f, 38.0f, 1.0f);
    m_drum = pg_mesh_cylinder(PAD_R, 3.5f, 14);
    {
        static const float cup[] = { 8.0f, 0.0f, 12.0f, 5.0f, 10.5f, 8.0f };
        m_cup = mw_mesh_lathe(cup, 3, 8, true, false);
    }
    m_post = pg_mesh_cylinder(4.6f, 10.0f, 8);
    m_bench = pg_mesh_bevel_box(158.0f, 20.0f, 46.0f, 1.6f);
    m_trim = pg_mesh_box(159.0f, 2.6f, 2.0f);
    {
        static const float sh[] = { 22.0f, 0.0f, 23.5f, 3.0f, 20.0f, 7.0f, 15.0f, 9.5f, 8.0f, 10.6f, 0.01f, 11.0f };
        m_shell = mw_mesh_lathe(sh, 6, 10, false, false);
    }
    {
        static const float lan[] = { 0.01f, 0.0f, 5.0f, 1.0f, 8.5f, 6.0f, 8.5f, 12.0f, 5.5f, 17.0f, 0.01f, 18.0f };
        m_lantern = mw_mesh_lathe(lan, 6, 8, false, false);
    }
}

/* ------------------------------------------------------------------ sounds */
static void snd_later(float t, int k, float a)
{
    for (int i = 0; i < 10; i++)
        if (g_snd[i].k == 0) { g_snd[i].t = t; g_snd[i].k = k; g_snd[i].a = a; return; }
}
static void snd_play(int k, float a)
{
    switch (k) {
    case 1: pg_tone(PG_WAVE_TRI, 205.0f * a, 120.0f * a, 100.0f, 0.26f); break;       /* second half of a ribbit */
    case 2: pg_sfx_sparkle(0.25f); break;
    case 3: pg_sfx_chime(3, 0.22f); break;
    default: break;
    }
}
static void ribbit(float pitch)
{
    if (!g_active || g_rib_cd > 0) return;
    g_rib_cd = 0.3f;
    pg_tone(PG_WAVE_TRI, 138.0f * pitch, 196.0f * pitch, 72.0f, 0.26f);
    snd_later(0.1f, 1, pitch);
}

/* ------------------------------------------------------------------ pads */
static void pad_target(const Pad *p, float ahead, float *x, float *z)
{
    float tt = g_clock + ahead;
    if (p->mode == PM_STILL) {
        *x = p->bx + p->amp * sinf(0.41f * tt + p->ph);
        *z = p->bz + p->amp * 0.8f * cosf(0.33f * tt + p->ph * 1.3f);
    } else {
        float a = p->a0 + p->w * tt;
        *x = p->bx + p->ax * cosf(a) + p->amp * sinf(0.4f * tt + p->ph);
        *z = p->bz + p->az * sinf(a) + p->amp * 0.8f * cosf(0.3f * tt + p->ph);
    }
}

static void ripple(float x, float z, float r, float dur)
{
    int best = 0;
    float oldest = -1;
    for (int i = 0; i < MAXRIP; i++) {
        if (!g_rip[i].live) { best = i; oldest = 1e9f; break; }
        if (g_rip[i].t / g_rip[i].dur > oldest) { oldest = g_rip[i].t / g_rip[i].dur; best = i; }
    }
    g_rip[best] = (Rip){ true, x, z, 0, dur, r, 1.6f + r * 0.035f };
}

static void splash(float x, float z, float size, bool strong)
{
    ripple(x, z, size * 1.1f, 1.2f);
    if (strong) ripple(x, z, size * 0.7f, 0.9f);
    if (!g_active) return;
    PG_V3 at = pg_v3(x, WATER_Y + 3.0f, z);
    mw_fx_puff(at, size * 0.8f, C(176, 230, 240));
    mw_fx_shards(at, strong ? 16 : 8, C(120, 214, 238));
}

static void pad_poke(int i, float strength)
{
    Pad *p = &g_pad[i];
    p->dipv -= 55.0f * strength;
    p->txv += pg_rand_range(-1.2f, 1.2f) * strength;
    p->tzv += pg_rand_range(-1.2f, 1.2f) * strength;
    ripple(p->x, p->z, p->r + 14.0f, 1.0f);
}

/* ------------------------------------------------------------------ frogs */
static float seat_y(const Pad *p) { return p->y + p->dip + 1.3f; }

static void frog_color(Frog *f, int idx, int round)
{
    int k = (idx * 3 + round * 2 + (round / 5)) % 7;
    bool gold = (round % 5 == 2 && idx == 1) || (round % 7 == 6 && idx == 0);
    f->gold = gold;
    f->col = gold ? C(255, 200, 40) : PAL_COL[k];
    f->thigh = f->col;
    f->eye = C(255, 255, 255);
    if (!gold && k == 4) { f->eye = C(255, 64, 56); f->thigh = C(255, 150, 44); }          /* the red-eyed tree frog */
    if (!gold && k == 3) f->thigh = C(110, 170, 255);
    if (gold) f->thigh = C(255, 226, 90);
}

static PG_V3 lau_pt(const Lau *L, float ly, float lz, float lx)
{
    float c = cosf(L->ang), s = sinf(L->ang);
    return pg_v3(L->x + lx, PIV_Y + ly * c - lz * s, PIV_Z + ly * s + lz * c);
}
static PG_V3 seat_pos(const Lau *L) { return lau_pt(L, SEAT_Y + 2.4f, SEAT_Z, 0); }
static PG_V3 slot_pos(int s)
{
    static const float ang[NSLOT] = { 2.92f, 0.22f, 3.32f, -0.18f };
    float x, z;
    ep(RIM_RX - 7.0f, RIM_RZ - 7.0f, ang[s], &x, &z);
    return pg_v3(x, RIM_Y + 2.6f, z);
}

static void frog_hop(Frog *f, PG_V3 to, float dur, float h, int after, int arg)
{
    f->st = FS_HOP; f->p0 = f->p; f->p1 = to; f->t = 0; f->dur = dur; f->hh = h; f->after = after; f->aarg = arg;
    f->sq = 0.7f; f->sqv = 0;
}

static int free_slot(void) { for (int i = 0; i < NSLOT; i++) if (g_slot[i] < 0) return i; return -1; }

static void frog_poke(int fi)
{
    Frog *f = &g_frog[fi];
    if (f->hitcd > 0 || f->appear < 0.8f) return;
    f->hitcd = 0.6f;
    f->croak = 1.0f;
    ribbit(pg_rand_range(0.85f, 1.25f));
    switch (f->st) {
    case FS_PAD: {
        int best = -1;
        float bd = 1e30f;
        for (int i = 0; i < g_npad; i++) {
            Pad *p = &g_pad[i];
            if (!p->used || p->sc < 0.9f || p->mix < 0.95f || p->frog >= 0 || p->reserved >= 0 || i == f->pad) continue;
            float dx = p->x - f->p.x, dz = p->z - f->p.z, d = dx * dx + dz * dz;
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            Pad *from = &g_pad[f->pad];
            from->frog = -1;
            from->dipv -= 30.0f;
            g_pad[best].reserved = fi;
            f->pad = best;
            frog_hop(f, pg_v3(g_pad[best].x, seat_y(&g_pad[best]), g_pad[best].z), 0.85f, 38.0f, AF_PAD, best);
        } else f->bounce = 0.0001f;
        break;
    }
    case FS_SEAT: case FS_QUEUE: f->bounce = 0.0001f; break;
    case FS_WATER: case FS_SWIM: f->sq = 0.6f; break;
    default: break;
    }
}

static void frog_land(int fi)
{
    Frog *f = &g_frog[fi];
    if (f->fpad >= 0) {
        Pad *p = &g_pad[f->fpad];
        f->st = FS_PAD; f->pad = f->fpad; p->frog = fi; p->reserved = -1;
        f->off_x = f->p.x - p->x; f->off_z = f->p.z - p->z;
        f->sq = 1.0f; f->sqv = 0;
        p->dipv -= 150.0f; p->txv += f->off_z * 0.06f; p->tzv -= f->off_x * 0.06f;
        ripple(p->x, p->z, p->r + 20.0f, 1.1f);
        ripple(p->x, p->z, p->r + 8.0f, 0.8f);
        g_since = 0; g_stall = 0;
        f->croak = 1.0f; f->by = 0;
        if (g_active) {
            ribbit(pg_rand_range(0.9f, 1.2f));
            PG_V3 at = pg_v3(f->p.x, f->p.y + 14.0f, f->p.z);
            mw_cheer(at);
            if (p->gold) {
                mw_fx_confetti(at, 60); mw_fx_stars(at, 18, C(255, 214, 80)); mw_cheer(pg_v3(at.x - 14, at.y + 6, at.z));
                snd_later(0.18f, 2, 1.0f);
            }
        }
    } else {                                                  /* a miss: into the water, funny not sad */
        splash(f->p.x, f->p.z, 40.0f, true);
        if (g_active) pg_sfx_squish(0.45f, 0.9f);
        f->st = FS_WATER; f->t = 0; f->sq = 0.0f; f->p.y = WATER_Y - 12.0f; f->tumble = 0; f->ext = 0;
        f->wait = 0.55f;
        for (int i = 0; i < g_npad; i++) { /* the splash rocks nearby pads */
            Pad *p = &g_pad[i];
            float dx = p->x - f->p.x, dz = p->z - f->p.z, d = sqrtf(dx * dx + dz * dz);
            if (d < 80.0f) { p->dipv -= 22.0f * (1.0f - d / 80.0f); p->txv += dz * 0.01f; p->tzv -= dx * 0.01f; }
        }
    }
}

/* choose where a swimmer goes */
static void frog_swim_plan(int fi)
{
    Frog *f = &g_frog[fi];
    int best = -1;
    float bd = 115.0f * 115.0f;
    for (int i = 0; i < g_npad; i++) {
        Pad *p = &g_pad[i];
        if (!p->used || p->sc < 0.9f || p->mix < 0.95f || p->frog >= 0 || p->reserved >= 0) continue;
        float dx = p->x - f->p.x, dz = p->z - f->p.z, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    f->st = FS_SWIM; f->swim_ph = 0; f->rip_t = 0;
    if (best >= 0) {
        g_pad[best].reserved = fi; f->fpad = best; f->pad = best;
    } else {
        f->fpad = -1;
        float x = clampf(f->p.x * 0.9f, -88.0f, 88.0f);
        float zz = POND_Z + WAT_RZ * sqrtf(fmaxf(1.0f - (x / WAT_RX) * (x / WAT_RX), 0.1f)) - 9.0f;
        f->dest = pg_v3(x, WATER_Y, zz);
    }
}

static void frog_arrive_bank(int fi)
{
    Frog *f = &g_frog[fi];
    /* a free catapult nearby, else a waiting slot */
    int bl = -1;
    float bd = 1e30f;
    for (int i = 0; i < g_nlau; i++) {
        Lau *L = &g_lau[i];
        if (!L->used || L->sc < 0.95f || L->frog >= 0 || L->incoming >= 0) continue;
        float d = fabsf(L->x - f->p.x);
        if (d < bd) { bd = d; bl = i; }
    }
    if (bl >= 0) {
        g_lau[bl].incoming = fi; f->lau = bl;
        frog_hop(f, seat_pos(&g_lau[bl]), 0.95f, 62.0f, AF_SEAT, bl);
    } else {
        int s = free_slot();
        if (s >= 0) { g_slot[s] = fi; f->slot = s; frog_hop(f, slot_pos(s), 0.8f, 40.0f, AF_QUEUE, s); }
        else { f->st = FS_QUEUE; f->slot = -1; }              /* no room: wait here, the next tick tries again */
    }
}

static void frog_hop_done(int fi)
{
    Frog *f = &g_frog[fi];
    f->p = f->p1;
    f->sq = 0.8f; f->sqv = 0;
    switch (f->after) {
    case AF_SEAT: {
        Lau *L = &g_lau[f->aarg];
        f->st = FS_SEAT; f->lau = f->aarg; L->frog = fi; L->incoming = -1;
        break;
    }
    case AF_PAD: {
        Pad *p = &g_pad[f->aarg];
        f->st = FS_PAD; f->pad = f->aarg; p->frog = fi; p->reserved = -1; p->dipv -= 70.0f;
        f->off_x = f->off_z = 0; f->p.y = seat_y(p);
        ripple(p->x, p->z, p->r + 10.0f, 0.9f);
        break;
    }
    case AF_QUEUE: f->st = FS_QUEUE; f->slot = f->aarg; break;
    default:                                                   /* AF_VANISH: under the water */
        splash(f->p.x, f->p.z, 26.0f, false);
        f->st = FS_OFF; f->appear = 0;
        if (g_active) pg_sfx_squish(0.18f, 1.3f);
        break;
    }
}

static void update_frog(int fi, float dt)
{
    Frog *f = &g_frog[fi];
    if (f->st == FS_OFF) return;
    if (f->appear < 1.0f) f->appear += dt * 2.6f;
    if (f->appear > 1.0f) f->appear = 1.0f;
    f->hitcd -= dt; f->croak = fmaxf(0, f->croak - dt * 3.2f);
    f->blink_t -= dt;
    if (f->blink_t <= 0) { f->blink = 1.0f; f->blink_t = pg_rand_range(1.8f, 5.0f); }
    f->blink = fmaxf(0, f->blink - dt * 9.0f);
    f->sqv += (-210.0f * f->sq - 16.0f * f->sqv) * dt; f->sq += f->sqv * dt;
    if (f->bounce > 0) {
        f->bounce += dt;
        float u = f->bounce / 0.42f;
        if (u >= 1.0f) { f->bounce = 0; f->by = 0; f->sq = 0.5f; f->sqv = 0; if (f->st == FS_PAD) pad_poke(f->pad, 0.25f); }
        else { f->by = 9.0f * 4.0f * u * (1.0f - u); if (u < 0.15f) f->sq = fmaxf(f->sq, 0.8f * (1.0f - u / 0.15f)); }
    }
    /* idle: a little hop now and then */
    if (f->st == FS_PAD || f->st == FS_QUEUE || f->st == FS_SEAT) {
        f->idle_t -= dt;
        if (f->idle_t <= 0) { f->idle_t = pg_rand_range(4.0f, 9.0f); if (f->bounce <= 0 && f->appear >= 1.0f) { f->bounce = 0.0001f; if (pg_rand_int(0, 2) == 0) f->croak = 0.8f; } }
    }
    f->yaw += wrap_pi(0.0f - f->yaw) * fminf(1.0f, 7.0f * dt) * (f->st == FS_SWIM ? 0.0f : 1.0f);
    float tgt_pitch = 0.0f;
    switch (f->st) {
    case FS_QUEUE: {
        if (f->slot >= 0) f->p = slot_pos(f->slot);
        else { f->wait -= dt; if (f->wait <= 0) { f->wait = 0.6f; frog_arrive_bank(fi); } }
        break;
    }
    case FS_SEAT: {
        Lau *L = &g_lau[f->lau];
        f->p = seat_pos(L);
        tgt_pitch = L->ang;
        f->pitch = L->ang;
        break;
    }
    case FS_HOP: {
        f->t += dt;
        if (f->after == AF_SEAT) f->p1 = seat_pos(&g_lau[f->aarg]);
        else if (f->after == AF_PAD) f->p1 = pg_v3(g_pad[f->aarg].x, seat_y(&g_pad[f->aarg]), g_pad[f->aarg].z);
        float u = clampf(f->t / f->dur, 0, 1);
        f->p = pg_v3_lerp(f->p0, f->p1, u);
        f->p.y += 4.0f * f->hh * u * (1.0f - u);
        f->pitch = 0.0f;
        if (u < 0.25f) f->sq = fmaxf(f->sq, 0.0f);
        f->ext = sinf(u * PG_PI) * 0.6f;
        if (u >= 1.0f) { f->ext = 0; frog_hop_done(fi); }
        break;
    }
    case FS_FLY: {
        f->t += dt;
        float t = f->t;
        f->p = pg_v3(f->p0.x + f->v.x * t, f->p0.y + f->v.y * t + 0.5f * MW_GRAVITY * t * t, f->p0.z + f->v.z * t);
        float u = clampf(t / f->T, 0, 1);
        f->tumble = -PG_TAU * sstep(0.04f, 0.97f, u);
        f->ext = sstep(0.0f, 0.12f, t) * (1.0f - sstep(f->T - 0.30f, f->T - 0.05f, t));
        f->pitch = 0;
        if (t >= f->T) {
            f->p = f->land; f->tumble = 0; f->ext = 0;
            frog_land(fi);
        }
        break;
    }
    case FS_PAD: {
        Pad *p = &g_pad[f->pad];
        f->off_x *= expf(-6.0f * dt); f->off_z *= expf(-6.0f * dt);
        f->p = pg_v3(p->x + f->off_x, seat_y(p), p->z + f->off_z);
        tgt_pitch = p->tx * 0.5f;
        f->pitch = tgt_pitch;
        if (p->mode == PM_TURTLE) f->p.y = p->y + p->dip + 1.3f;
        break;
    }
    case FS_WATER: {
        f->t += dt;
        f->p.y = lerpf(f->p.y, WATER_Y - 4.0f + 1.2f * sinf(g_clock * 5.0f + f->ph), fminf(1.0f, 8.0f * dt));
        f->sq = fmaxf(f->sq, 0.35f);
        f->pitch = 0;
        if (f->t >= f->wait) frog_swim_plan(fi);
        break;
    }
    case FS_SWIM: {
        f->swim_ph += dt * 9.0f;
        f->ext = 0.5f + 0.5f * sinf(f->swim_ph);
        f->sq = fmaxf(f->sq, 0.40f);
        PG_V3 to = f->fpad >= 0 ? pg_v3(g_pad[f->fpad].x, WATER_Y, g_pad[f->fpad].z) : f->dest;
        float dx = to.x - f->p.x, dz = to.z - f->p.z, d = sqrtf(dx * dx + dz * dz);
        float sp = 40.0f * dt;
        f->yaw += wrap_pi(atan2f(dx, dz) - f->yaw) * fminf(1.0f, 6.0f * dt);
        f->p.y = WATER_Y - 4.0f + 1.2f * sinf(g_clock * 5.0f + f->ph);
        f->rip_t -= dt;
        if (f->rip_t <= 0) { f->rip_t = 0.5f; ripple(f->p.x, f->p.z, 17.0f, 0.9f); }
        f->pitch = 0;
        if (d > (f->fpad >= 0 ? g_pad[f->fpad].r * 0.7f + 6.0f : 4.0f)) { f->p.x += dx / d * sp; f->p.z += dz / d * sp; }
        else {
            f->ext = 0;
            if (f->fpad >= 0) {
                Pad *p = &g_pad[f->fpad];
                if (p->frog < 0 && p->reserved == fi) frog_hop(f, pg_v3(p->x, seat_y(p), p->z), 0.6f, 20.0f, AF_PAD, f->fpad);
                else { f->fpad = -1; frog_swim_plan(fi); }
            } else frog_arrive_bank(fi);
        }
        break;
    }
    case FS_DIVE: {
        f->t += dt;
        if (f->t < 0) break;
        float u = clampf(f->t / f->dur, 0, 1);
        f->p = pg_v3_lerp(f->p0, f->p1, u);
        f->p.y += 4.0f * f->hh * u * (1.0f - u);
        f->ext = sinf(u * PG_PI) * 0.7f;
        f->pitch = 0;
        if (u >= 1.0f) { f->ext = 0; f->after = AF_VANISH; frog_hop_done(fi); }
        break;
    }
    default: break;
    }
    (void)tgt_pitch;
    /* eyes follow the last ball a little */
    PG_V3 d = pg_v3_sub(g_look, f->p);
    float hd = sqrtf(d.x * d.x + d.z * d.z) + 20.0f;
    float lx = clampf(atan2f(d.x, fabsf(d.z) + 30.0f), -0.5f, 0.5f) * g_look_w, ly = clampf(atan2f(d.y - 10.0f, hd), -0.4f, 0.4f) * g_look_w;
    f->look_x += (lx - f->look_x) * fminf(1.0f, 8.0f * dt);
    f->look_y += (ly - f->look_y) * fminf(1.0f, 8.0f * dt);
}

static void launch_frog(int li, int fi, float du, float dv, int force_pad)
{
    Lau *L = &g_lau[li];
    Frog *f = &g_frog[fi];
    float T0 = 1.1f;
    float tx = clampf(L->x * 0.8f + du * 80.0f, -100.0f, 100.0f);
    float tz = POND_Z + dv * 50.0f - 2.0f;
    float mg = 0.7f + 0.9f * clampf((g_stall - 40.0f) / 30.0f, 0, 1);
    int best = force_pad;
    if (best < 0) {
        float bs = 1e30f;
        for (int i = 0; i < g_npad; i++) {
            Pad *p = &g_pad[i];
            if (!p->used || p->sc < 0.9f || p->mix < 0.95f || p->frog >= 0 || p->reserved >= 0) continue;
            float px, pz;
            pad_target(p, T0, &px, &pz);
            float d = sqrtf((tx - px) * (tx - px) + (tz - pz) * (tz - pz));
            if (d < p->r * (1.0f + mg) && d / p->r < bs) { bs = d / p->r; best = i; }
        }
    }
    f->p = seat_pos(L);
    f->p0 = f->p;
    float ly;
    if (best >= 0) {
        Pad *p = &g_pad[best];
        float px, pz;
        pad_target(p, T0, &px, &pz);
        float ox = clampf((tx - px) * 0.3f, -p->r * 0.4f, p->r * 0.4f), oz = clampf((tz - pz) * 0.3f, -p->r * 0.4f, p->r * 0.4f);
        if (force_pad >= 0) ox = oz = 0;
        f->land = pg_v3(px + ox, (p->mode == PM_TURTLE ? p->y : p->y) + 1.3f, pz + oz);
        p->reserved = fi; f->fpad = best; f->pad = best;
        ly = f->land.y;
    } else {
        float qx = tx / WAT_RX, qz = (tz - POND_Z) / WAT_RZ, q = sqrtf(qx * qx + qz * qz);
        if (q > 0.88f) { tx = qx / q * 0.88f * WAT_RX; tz = POND_Z + qz / q * 0.88f * WAT_RZ; }
        f->land = pg_v3(tx, WATER_Y - 3.0f, tz);
        f->fpad = -1; f->pad = -1;
        ly = f->land.y;
    }
    float dist = sqrtf((f->land.x - f->p0.x) * (f->land.x - f->p0.x) + (f->land.z - f->p0.z) * (f->land.z - f->p0.z));
    float h = 34.0f + 18.0f * clampf(dist / 150.0f, 0, 1);              /* apex above the take-off point: a high arc that stays in the picture */
    float vy0 = sqrtf(2.0f * -MW_GRAVITY * h);
    float T = (vy0 + sqrtf(vy0 * vy0 - 2.0f * -MW_GRAVITY * (ly - f->p0.y))) / -MW_GRAVITY;
    f->T = T;
    f->v = pg_v3((f->land.x - f->p0.x) / T, vy0, (f->land.z - f->p0.z) / T);
    f->st = FS_FLY; f->t = 0; f->tumble = 0; f->ext = 0;
    f->sq = 0; f->bounce = 0; f->by = 0;
    f->home = li; f->lau = -1;
    L->frog = -1;
    if (g_active) { pg_sfx_boing(0.4f, 1.35f + pg_rand_range(-0.1f, 0.2f)); mw_fx_puff(pg_v3(f->p.x, f->p.y + 4.0f, f->p.z), 22.0f, C(240, 236, 220)); }
}

static void lau_hit(int li, float du, float dv)
{
    Lau *L = &g_lau[li];
    if (L->slam >= 0 || L->cool > 0) { L->angv += 1.5f; return; }
    L->slam = 0; L->released = false; L->du = du; L->dv = dv; L->auto_pad = -1;
    if (g_active) pg_sfx_tap(0.7f);
}

static void update_launcher(int li, float dt)
{
    Lau *L = &g_lau[li];
    float want = L->used ? 1.0f : 0.0f;
    L->sc += clampf(want - L->sc, -3.0f * dt, 2.2f * dt);
    L->x += (L->tx - L->x) * fminf(1.0f, 5.0f * dt);
    L->cool -= dt;
    if (L->slam >= 0) {
        L->slam += dt;
        float u = clampf(L->slam / 0.07f, 0, 1);
        L->ang = lerpf(ANG_REST, ANG_SLAM, u * u * (3 - 2 * u));
        L->angv = 0;
        if (L->slam >= 0.07f && !L->released) {
            L->released = true;
            if (L->frog >= 0 && g_frog[L->frog].appear >= 0.8f) launch_frog(li, L->frog, L->du, L->dv, L->auto_pad);
        }
        if (L->slam >= 0.17f) { L->slam = -1; L->cool = 0.5f; L->angv = 0.0f; }
    } else {
        L->angv += (-110.0f * (L->ang - ANG_REST) - 8.0f * L->angv) * dt;
        L->ang += L->angv * dt;
    }
    /* a new frog from the queue hops onto an empty catapult */
    if (L->used && L->sc > 0.95f && L->frog < 0 && L->incoming < 0 && L->cool <= 0 && L->slam < 0) {
        int best = -1;
        float bd = 1e30f;
        for (int i = 0; i < g_nfrog; i++) {
            Frog *f = &g_frog[i];
            if (f->st != FS_QUEUE || f->slot < 0 || f->appear < 1.0f || f->bounce > 0) continue;
            float d = fabsf(slot_pos(f->slot).x - L->x);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            Frog *f = &g_frog[best];
            g_slot[f->slot] = -1; f->slot = -1; f->lau = li; L->incoming = best;
            frog_hop(f, seat_pos(L), 0.75f, 46.0f, AF_SEAT, li);
        }
    }
}

static void update_pad(int i, float dt)
{
    Pad *p = &g_pad[i];
    float want = p->used ? 1.0f : 0.0f;
    p->sc += clampf(want - p->sc, -2.5f * dt, 1.8f * dt);
    float tx, tz;
    pad_target(p, 0, &tx, &tz);
    if (p->mix < 1.0f) {
        p->mix = fminf(1.0f, p->mix + dt / 2.2f);
        float s = p->mix * p->mix * (3 - 2 * p->mix);
        p->x = lerpf(p->fx, tx, s); p->z = lerpf(p->fz, tz, s);
    } else {
        float ox = p->x, oz = p->z;
        p->x = tx; p->z = tz;
        if (dt > 0) { p->hx = (p->x - ox) / dt; p->hz = (p->z - oz) / dt; }
    }
    p->dipv += (-85.0f * p->dip - 5.0f * p->dipv) * dt; p->dip += p->dipv * dt;
    p->txv += (-60.0f * p->tx - 4.0f * p->txv) * dt; p->tx += p->txv * dt;
    p->tzv += (-60.0f * p->tz - 4.0f * p->tzv) * dt; p->tz += p->tzv * dt;
    p->dip = clampf(p->dip, -9.0f, 4.0f); p->tx = clampf(p->tx, -0.45f, 0.45f); p->tz = clampf(p->tz, -0.45f, 0.45f);
    p->bob += dt;
    p->y = WATER_Y + 0.9f + 0.45f * sinf(p->bob * 1.5f + p->ph) + (p->mode == PM_TURTLE ? 10.6f + 0.8f * sinf(p->bob * 1.1f) : 0.0f);
    if (p->mode == PM_TURTLE && p->mix >= 1.0f) {
        float hl = sqrtf(p->hx * p->hx + p->hz * p->hz);
        if (hl > 1.0f) p->yaw += wrap_pi(atan2f(p->hx, p->hz) - p->yaw) * fminf(1.0f, 2.5f * dt);
        g_turtle_rip -= dt;
        if (g_turtle_rip <= 0) { g_turtle_rip = 0.7f; ripple(p->x - p->hx * 0.5f, p->z - p->hz * 0.5f, 22.0f, 1.1f); }
    }
}

/* ------------------------------------------------------------------ rounds */
typedef struct { float x, z, r; int flags; } PadDef;         /* flags: 1 gold, 2 flower */

static const PadDef LAY_STILL[5] = { { -70, -208, 24, 2 }, { -28, -258, 24, 0 }, { 20, -200, 24, 2 }, { 56, -262, 24, 0 }, { 82, -214, 24, 2 } };
static const PadDef LAY_GOLD[5]  = { { -72, -208, 22, 2 }, { -48, -250, 22, 0 }, { 48, -250, 22, 2 }, { 72, -208, 22, 0 }, { 0, -272, 27, 3 } };
static const PadDef LAY_TURT[5]  = { { -86, -214, 21, 2 }, { -64, -266, 21, 0 }, { 64, -266, 21, 2 }, { 86, -214, 21, 0 }, { 0, -235, 19, 0 } };
static const PadDef LAY_SEVEN[7] = { { -60, -268, 20, 0 }, { 0, -275, 20, 2 }, { 60, -268, 20, 0 }, { -88, -232, 20, 2 }, { 88, -232, 20, 0 }, { -40, -205, 20, 0 }, { 40, -205, 20, 2 } };

static void setup_pad(int i, const PadDef *d, int mode, float ang, float w)
{
    Pad *p = &g_pad[i];
    bool was = p->sc > 0.3f;
    float cx = p->x, cz = p->z;
    memset(&p->bx, 0, sizeof *p - offsetof(Pad, bx));
    p->used = true; p->r = d ? d->r : 21.0f; p->mode = mode;
    p->gold = d && (d->flags & 1); p->flower = d && (d->flags & 2);
    p->ph = pg_rand_range(0, PG_TAU); p->amp = 3.2f; p->frog = -1; p->reserved = -1;
    p->yaw = pg_rand_range(0, PG_TAU);
    if (mode == PM_STILL) { p->bx = d->x; p->bz = d->z; }
    else if (mode == PM_ORBIT) { p->bx = 0; p->bz = -236; p->ax = 78; p->az = 38; p->w = w; p->a0 = ang - w * g_clock; p->r = 22; p->amp = 1.2f; p->flower = (i & 1) == 0; }
    else { p->bx = 0; p->bz = -235; p->ax = 36; p->az = 14; p->w = w; p->a0 = ang - w * g_clock; p->amp = 0.8f; }
    float tx, tz;
    pad_target(p, 0, &tx, &tz);
    if (was) { p->fx = cx; p->fz = cz; p->mix = 0.0f; p->sc = fmaxf(p->sc, 0.0f); }
    else { p->fx = tx; p->fz = tz; p->mix = 1.0f; p->sc = 0.0f; }
    p->x = p->fx; p->z = p->fz;
    p->y = WATER_Y + 0.9f;
}

static void start_round(int round, bool instant)
{
    int cfg = round % 5;
    int nl = cfg == 3 ? 4 : cfg == 4 ? 5 : 3;
    for (int i = 0; i < g_npad; i++) if (g_pad[i].used) g_pad[i].used = false;
    for (int i = 0; i < MAXPAD; i++) { g_pad[i].frog = -1; g_pad[i].reserved = -1; }
    int np = 5;
    switch (cfg) {
    case 0: for (int i = 0; i < 5; i++) setup_pad(i, &LAY_STILL[i], PM_STILL, 0, 0); break;
    case 1: { float dir = ((round / 5) & 1) ? -1.0f : 1.0f; for (int i = 0; i < 5; i++) setup_pad(i, NULL, PM_ORBIT, PG_TAU * (float)i / 5.0f, 0.20f * dir); } break;
    case 2: for (int i = 0; i < 5; i++) setup_pad(i, &LAY_GOLD[i], PM_STILL, 0, 0); break;
    case 3: for (int i = 0; i < 4; i++) setup_pad(i, &LAY_TURT[i], PM_STILL, 0, 0); setup_pad(4, &LAY_TURT[4], PM_TURTLE, 0.0f, 0.22f); break;
    default: np = 7; for (int i = 0; i < 7; i++) setup_pad(i, &LAY_SEVEN[i], PM_STILL, 0, 0); break;
    }
    g_npad = np > g_npad ? np : g_npad;
    for (int i = np; i < MAXPAD; i++) g_pad[i].used = false;
    g_goal = np > 5 ? 5 : np;
    if (instant) for (int i = 0; i < MAXPAD; i++) { g_pad[i].sc = g_pad[i].used ? 1.0f : 0.0f; g_pad[i].mix = 1.0f; }
    /* catapults */
    g_nlau = nl > g_nlau ? nl : g_nlau;
    static const float SP[6] = { 0, 0, 0, 74.0f, 60.0f, 49.0f };
    for (int i = 0; i < MAXLAU; i++) {
        Lau *L = &g_lau[i];
        bool was = L->used;
        L->used = i < nl;
        L->tx = ((float)i - (float)(nl - 1) * 0.5f) * SP[nl];
        if (L->used && !was) { L->x = L->tx; L->sc = instant ? 1.0f : 0.0f; }
        if (instant && L->used) { L->x = L->tx; L->sc = 1.0f; }
        L->frog = -1; L->incoming = -1; L->slam = -1; L->cool = 0; L->ang = ANG_REST; L->angv = 0; L->col = PLANK_COL[i];
    }
    /* frogs: one more than there are pads to fill */
    g_nfrog = g_goal + 1;
    for (int i = 0; i < NSLOT; i++) g_slot[i] = -1;
    for (int i = 0; i < MAXFROG; i++) {
        Frog *f = &g_frog[i];
        memset(f, 0, sizeof *f);
        f->lau = f->pad = f->slot = f->home = f->fpad = -1;
        if (i >= g_nfrog) continue;
        frog_color(f, i, round);
        f->ph = pg_rand_range(0, PG_TAU); f->blink_t = pg_rand_range(0.5f, 4.0f); f->idle_t = pg_rand_range(2.0f, 7.0f);
        f->appear = instant ? 1.0f : -(1.1f + 0.28f * (float)i);
        if (i < nl) { f->st = FS_SEAT; f->lau = i; g_lau[i].frog = i; f->p = seat_pos(&g_lau[i]); }
        else { int s = i - nl; f->st = FS_QUEUE; f->slot = s; g_slot[s] = i; f->p = slot_pos(s); }
    }
    g_phase = P_PLAY; g_phase_t = 0; g_since = 0; g_stall = 0; g_prize_called = false;
    if (!instant && g_active) pg_sfx_whoosh(0.14f);
}

static int pads_filled(void)
{
    int n = 0;
    for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used && g_pad[i].frog >= 0) n++;
    return n;
}

static void begin_dive(void)
{
    int k = 0;
    for (int i = 0; i < g_nfrog; i++) {
        Frog *f = &g_frog[i];
        if (f->st == FS_OFF) continue;
        if (f->st == FS_PAD) { g_pad[f->pad].frog = -1; g_pad[f->pad].dipv -= 40.0f; }
        if (f->st == FS_QUEUE && f->slot >= 0) g_slot[f->slot] = -1;
        if (f->st == FS_SEAT) g_lau[f->lau].frog = -1;
        f->st = FS_DIVE; f->p0 = f->p; f->t = -0.14f * (float)(k++); f->dur = 0.6f; f->hh = 26.0f;
        float a = pg_rand_range(0, PG_TAU), r = pg_rand_range(0.2f, 0.7f);
        f->p1 = pg_v3(r * WAT_RX * 0.8f * cosf(a), WATER_Y - 3.0f, POND_Z + r * WAT_RZ * 0.8f * sinf(a));
        f->slot = -1; f->lau = -1; f->bounce = 0; f->by = 0;
    }
    for (int i = 0; i < MAXPAD; i++) { g_pad[i].reserved = -1; }
    for (int i = 0; i < MAXLAU; i++) { g_lau[i].incoming = -1; g_lau[i].frog = -1; }
}

static void update_game(float dt)
{
    g_since += dt; g_stall += dt;
    switch (g_phase) {
    case P_PLAY: {
        if (pads_filled() >= g_goal) {
            bool settled = true;
            for (int i = 0; i < g_nfrog; i++) if (g_frog[i].st == FS_FLY) settled = false;
            if (settled) {
                g_phase = P_WIN; g_phase_t = 0;
                float cx = 0, cz = 0; int n = 0;
                for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used && g_pad[i].frog >= 0) { cx += g_pad[i].x; cz += g_pad[i].z; n++; }
                mw_prize(pg_v3(n ? cx / (float)n : 0, 150.0f, n ? cz / (float)n : -220.0f));
            }
            break;
        }
        /* nothing scored for a long while: a frog gets impatient and leaps by itself */
        if (g_stall > 55.0f) {
            for (int i = 0; i < g_nlau; i++) {
                Lau *L = &g_lau[i];
                if (!L->used || L->frog < 0 || L->slam >= 0 || L->cool > 0) continue;
                int fp = -1;
                float bd = 1e30f;
                for (int k = 0; k < g_npad; k++) {
                    Pad *p = &g_pad[k];
                    if (!p->used || p->sc < 0.9f || p->mix < 0.95f || p->frog >= 0 || p->reserved >= 0) continue;
                    float d = fabsf(p->x - L->x);
                    if (d < bd) { bd = d; fp = k; }
                }
                if (fp >= 0) { L->slam = 0; L->released = false; L->auto_pad = fp; L->du = L->dv = 0; g_stall = 30.0f; break; }
            }
        }
        break;
    }
    case P_WIN:
        g_phase_t += dt;
        if (g_phase_t > 1.2f && (!mw_prize_busy() || g_phase_t > 8.0f)) { g_phase = P_DIVE; g_phase_t = 0; begin_dive(); }
        break;
    case P_DIVE: {
        g_phase_t += dt;
        bool all_off = true;
        for (int i = 0; i < g_nfrog; i++) if (g_frog[i].st != FS_OFF) all_off = false;
        if ((all_off && g_phase_t > 1.0f) || g_phase_t > 6.0f) { g_round++; start_round(g_round, false); }
        break;
    }
    default: break;
    }
}

/* ------------------------------------------------------------------ balls */
static bool tub_ball(MwBall *b)
{
    float qx = b->p.x / RIM_RX, qz = (b->p.z - POND_Z) / RIM_RZ;
    float qo = qx * qx + qz * qz;
    float wx = b->p.x / (WAT_RX - 2.0f), wz = (b->p.z - POND_Z) / (WAT_RZ - 2.0f);
    float qw = wx * wx + wz * wz;
    if (qo >= 1.0f) return false;
    if (qw < 1.0f && b->p.y < RIM_Y) return false;                   /* over the water: handled by the caller */
    if (b->p.y > RIM_Y + b->r + 1.0f) return false;
    if (b->p.y > RIM_Y - 6.0f) {                                      /* the rim top */
        if (b->v.y < 0) { b->p.y = RIM_Y + 2.6f + b->r; b->v.y = -b->v.y * 0.3f; b->v.x *= 0.7f; b->v.z *= 0.7f; b->hits++; }
        return true;
    }
    float l = sqrtf(qo) + 1e-4f;                                      /* the wall: pushed out radially */
    b->p.x = b->p.x / l * 1.02f; b->p.z = POND_Z + (b->p.z - POND_Z) / l * 1.02f;
    b->v.x *= -0.3f; b->v.z *= -0.3f; b->hits++;
    return true;
}

static void float_ball(MwBall *b, int pad, float ox, float oz)
{
    int idx = (int)(b - mw_balls());
    if (idx < 0 || idx >= MW_MAX_BALLS) return;
    b->held = true; b->v = pg_v3(0, 0, 0);
    g_fb[idx] = (Fb){ true, pad, 0, ox, oz, 0, pg_rand_range(0, PG_TAU), pg_v3(0, 0, 0) };
}

/* a ball that bounced off a drum or a frog: a short hop of its own, then it shrinks away (no clutter on the bench) */
static void bounce_ball(MwBall *b, PG_V3 v)
{
    int idx = (int)(b - mw_balls());
    if (idx < 0 || idx >= MW_MAX_BALLS) return;
    b->held = true; b->v = pg_v3(0, 0, 0);
    g_fb[idx] = (Fb){ true, -1, 1, 0, 0, 0, 0, v };
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    intptr_t fl = (intptr_t)b->user;
    /* the see-saw drums */
    for (int i = 0; i < g_nlau; i++) {
        Lau *L = &g_lau[i];
        if (!L->used || L->sc < 0.9f) continue;
        PG_V3 pc = lau_pt(L, DRUM_Y, DRUM_Z, 0);
        float c = cosf(L->ang), s = sinf(L->ang);
        PG_V3 n = pg_v3(0, 0.866f * c - 0.5f * s, 0.866f * s + 0.5f * c);
        PG_V3 up = pg_v3(0, 0.5f * c + 0.866f * s, 0.5f * s - 0.866f * c);
        PG_V3 d = pg_v3_sub(b->p, pc);
        float dn = pg_v3_dot(d, n);
        if (dn > b->r + 2.0f || dn < -(7.0f + b->r + 3.0f)) continue;
        PG_V3 q = pg_v3_sub(d, pg_v3_scale(n, dn));
        float rr = pg_v3_len(q);
        if (rr > PAD_R + b->r * 0.4f) continue;
        if (pg_v3_dot(b->v, n) >= 0 && dn > 0) continue;
        float du = clampf(q.x / PAD_R, -1, 1), dv = clampf(pg_v3_dot(q, up) / PAD_R, -1, 1);
        if (!(fl & 1)) { lau_hit(i, du, dv); fl |= 1; }
        b->p = pg_v3_add(b->p, pg_v3_scale(n, fmaxf(0, b->r + 1.0f - dn)));
        b->hits++;
        b->user = (void *)fl;
        bounce_ball(b, pg_v3(pg_rand_range(-50, 50), 95.0f, 60.0f));
        return;
    }
    /* frogs */
    for (int i = 0; i < g_nfrog; i++) {
        Frog *f = &g_frog[i];
        if (f->st == FS_OFF || f->appear < 0.8f || f->st == FS_DIVE) continue;
        float sc = (f->st == FS_WATER || f->st == FS_SWIM) ? 0.7f : 1.0f;
        PG_V3 cc = pg_v3(f->p.x, f->p.y + 11.0f * sc + f->by, f->p.z);
        if (mw_ball_vs_sphere(b, cc, 13.5f * sc, 0.3f, NULL)) {
            frog_poke(i);
            bounce_ball(b, pg_v3(b->v.x * 0.15f, 90.0f, 25.0f));
            return;
        }
    }
    /* lily pads, then the water */
    if (b->v.y < 0) {
        for (int i = 0; i < g_npad; i++) {
            Pad *p = &g_pad[i];
            if (!p->used || p->sc < 0.7f) continue;
            float dx = b->p.x - p->x, dz = b->p.z - p->z;
            if (dx * dx + dz * dz < (p->r * 1.04f) * (p->r * 1.04f) && b->p.y - b->r * 0.4f < p->y + p->dip + 1.6f && b->p.y > p->y - 12.0f) {
                pad_poke(i, 1.0f);
                if (p->frog >= 0) frog_poke(p->frog);
                if (g_active && g_plip_cd <= 0) { g_plip_cd = 0.15f; pg_tone(PG_WAVE_SINE, 440.0f, 300.0f, 70.0f, 0.18f); }
                float_ball(b, i, dx, dz);
                b->p.y = p->y + p->dip + b->r * 0.7f;
                return;
            }
        }
        float wx = b->p.x / (WAT_RX - 2.0f), wz = (b->p.z - POND_Z) / (WAT_RZ - 2.0f);
        if (wx * wx + wz * wz < 1.0f && b->p.y - b->r * 0.4f < WATER_Y + 1.5f && b->p.y > WATER_Y - 14.0f) {
            splash(b->p.x, b->p.z, 20.0f, false);
            for (int i = 0; i < g_npad; i++) {
                Pad *p = &g_pad[i];
                float dx = p->x - b->p.x, dz = p->z - b->p.z, d = sqrtf(dx * dx + dz * dz);
                if (p->used && d < 60.0f) p->dipv -= 16.0f * (1.0f - d / 60.0f);
            }
            if (g_active && g_plip_cd <= 0) { g_plip_cd = 0.15f; pg_tone(PG_WAVE_SINE, 520.0f, 280.0f, 80.0f, 0.2f); }
            float_ball(b, -1, 0, 0);
            b->p.y = WATER_Y + 2.5f;
            return;
        }
    }
    tub_ball(b);
    mw_ball_vs_box(b, pg_v3(-158, 0, BENCH_Z - 46.0f), pg_v3(158, BENCH_Y, BENCH_Z + 46.0f), 0.3f, NULL);
}

typedef struct { PG_V3 c; float R; int kind, idx; } Tg;

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    float best = 1e30f;
    int bk = -1, bi = -1;
    PG_V3 bd = pg_v3(0, 0, 0);
    for (int i = 0; i < g_nlau; i++) {                                 /* the drums */
        Lau *L = &g_lau[i];
        if (!L->used || L->sc < 0.9f) continue;
        PG_V3 c = lau_pt(L, DRUM_Y, DRUM_Z, 0);
        float tc = pg_v3_dot(pg_v3_sub(c, ro), rd);
        if (tc < 20.0f) continue;
        PG_V3 d = pg_v3_sub(pg_v3_add(ro, pg_v3_scale(rd, tc)), c);
        float dist = pg_v3_len(d);
        if (dist > 1.4f * PAD_R) continue;
        float sc = dist <= PAD_R * 0.95f ? tc : 1e6f + dist / PAD_R;
        if (sc < best) { best = sc; bk = 0; bi = i; bd = d; }
    }
    for (int i = 0; i < g_nfrog; i++) {                                /* the frogs */
        Frog *f = &g_frog[i];
        if (f->st == FS_OFF || f->appear < 0.8f || f->st == FS_DIVE) continue;
        float s = (f->st == FS_WATER || f->st == FS_SWIM) ? 0.7f : 1.0f;
        PG_V3 c = pg_v3(f->p.x, f->p.y + 11.0f * s, f->p.z);
        float tc = pg_v3_dot(pg_v3_sub(c, ro), rd);
        if (tc < 20.0f) continue;
        PG_V3 d = pg_v3_sub(pg_v3_add(ro, pg_v3_scale(rd, tc)), c);
        float dist = pg_v3_len(d);
        if (dist > 1.4f * 15.0f * s) continue;
        float sc = dist <= 15.0f * s * 0.95f ? tc : 1e6f + dist / (15.0f * s);
        if (sc < best) { best = sc; bk = 1; bi = i; bd = d; }
    }
    if (bk == 0) {
        Lau *L = &g_lau[bi];
        PG_V3 pc = lau_pt(L, DRUM_Y, DRUM_Z, 0);
        float c = cosf(L->ang), s = sinf(L->ang);
        PG_V3 n = pg_v3(0, 0.866f * c - 0.5f * s, 0.866f * s + 0.5f * c);
        float dn = pg_v3_dot(rd, n);
        PG_V3 q = pg_v3(0, 0, 0);
        if (dn < -1e-3f) {
            float t = pg_v3_dot(pg_v3_sub(pc, ro), n) / dn;
            q = pg_v3_sub(pg_v3_add(ro, pg_v3_scale(rd, t)), pc);
            q = pg_v3_sub(q, pg_v3_scale(n, pg_v3_dot(q, n)));
        }
        float l = pg_v3_len(q), lim = PAD_R * 0.88f;
        if (l > lim) q = pg_v3_scale(q, lim / l);
        *hit = pg_v3_add(pg_v3_add(pc, q), pg_v3_scale(n, 1.0f));
        return true;
    }
    if (bk == 1) {
        Frog *f = &g_frog[bi];
        float s = (f->st == FS_WATER || f->st == FS_SWIM) ? 0.7f : 1.0f;
        PG_V3 c = pg_v3(f->p.x, f->p.y + 11.0f * s, f->p.z);
        float R = 14.0f * s, l = pg_v3_len(bd), lim = 0.72f * R;
        if (l > lim) bd = pg_v3_scale(bd, lim / l);
        float hz = sqrtf(fmaxf(R * R - pg_v3_dot(bd, bd), 4.0f));
        *hit = pg_v3_sub(pg_v3_add(c, bd), pg_v3_scale(rd, hz));
        return true;
    }
    /* lily pads */
    if (rd.y < -1e-3f) {
        float bs = 1e30f;
        int bp = -1;
        for (int i = 0; i < g_npad; i++) {
            Pad *p = &g_pad[i];
            if (!p->used || p->sc < 0.7f) continue;
            float t = (p->y - ro.y) / rd.y;
            if (t < 20.0f) continue;
            float x = ro.x + rd.x * t - p->x, z = ro.z + rd.z * t - p->z, d = sqrtf(x * x + z * z);
            if (d < 1.35f * p->r && d / p->r < bs) { bs = d / p->r; bp = i; }
        }
        if (bp >= 0) {
            Pad *p = &g_pad[bp];
            float t = (p->y - ro.y) / rd.y;
            float x = ro.x + rd.x * t - p->x, z = ro.z + rd.z * t - p->z, d = sqrtf(x * x + z * z), lim = p->r * 0.85f;
            if (d > lim) { x *= lim / d; z *= lim / d; }
            *hit = pg_v3(p->x + x, p->y + 1.0f, p->z + z);
            return true;
        }
        /* the water itself */
        float t = (WATER_Y + 1.0f - ro.y) / rd.y;
        if (t > 20.0f) {
            float x = ro.x + rd.x * t, z = ro.z + rd.z * t;
            float qx = x / WAT_RX, qz = (z - POND_Z) / WAT_RZ, q = sqrtf(qx * qx + qz * qz);
            if (q < 1.12f) {
                if (q > 0.9f) { qx *= 0.9f / q; qz *= 0.9f / q; }
                *hit = pg_v3(qx * WAT_RX, WATER_Y + 1.0f, POND_Z + qz * WAT_RZ);
                return true;
            }
        }
    }
    return false;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < g_nlau; i++) {
        Lau *L = &g_lau[i];
        if (!L->used || L->sc < 0.9f || L->frog < 0) continue;
        float d = L->x * L->x;
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return pg_v3(0, 112, -84);
    PG_V3 pc = lau_pt(&g_lau[best], DRUM_Y, DRUM_Z, 0);
    return pg_v3(pc.x, pc.y + 2.0f, pc.z + 6.0f);
}

/* ------------------------------------------------------------------ update */
static void update_floaters(float dt)
{
    MwBall *bs = mw_balls();
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        Fb *f = &g_fb[i];
        if (!f->on) continue;
        MwBall *b = &bs[i];
        if (!b->live || !b->held) { f->on = false; continue; }
        f->t += dt;
        if (f->mode == 1) {
            f->v.y += MW_GRAVITY * dt;
            b->p = pg_v3_add(b->p, pg_v3_scale(f->v, dt));
            if (f->t > 0.4f) {
                float k = (f->t - 0.4f) / 0.2f;
                b->r = MW_BALL_R * fmaxf(0.0f, 1.0f - k);
                if (k >= 1.0f) { b->live = false; b->held = false; f->on = false; }
            }
            continue;
        }
        float y = WATER_Y + 2.6f + 1.0f * sinf(f->t * 3.0f + f->ph);
        if (f->pad >= 0 && g_pad[f->pad].used) {
            Pad *p = &g_pad[f->pad];
            b->p = pg_v3(p->x + f->ox, p->y + p->dip + 5.0f, p->z + f->oz);
        } else b->p = pg_v3(b->p.x + 2.0f * sinf(f->t * 0.9f + f->ph) * dt, y, b->p.z + 1.5f * cosf(f->t * 0.7f) * dt);
        if (f->t > 2.6f) {
            float k = (f->t - 2.6f) / 0.6f;
            b->r = MW_BALL_R * fmaxf(0.0f, 1.0f - k);
            if (k >= 1.0f) { b->live = false; b->held = false; f->on = false; }
        }
    }
}

static void update_look(void)
{
    MwBall *bs = mw_balls();
    int best = -1;
    uint32_t bser = 0;
    for (int i = 0; i < MW_MAX_BALLS; i++) if (bs[i].live && bs[i].serial >= bser && bs[i].age < 2.5f) { bser = bs[i].serial; best = i; }
    if (best >= 0) { g_look = bs[best].p; g_look_serial = bser; g_look_w = fminf(1.0f, g_look_w + 0.12f); }
    else g_look_w = fmaxf(0.0f, g_look_w - 0.02f);
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    g_rib_cd -= dt; g_plip_cd -= dt;
    for (int i = 0; i < 10; i++) {
        Snd *s = &g_snd[i];
        if (s->k == 0) continue;
        s->t -= dt;
        if (s->t <= 0) { if (g_active) snd_play(s->k, s->a); s->k = 0; }
    }
    update_look();
    for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used || g_pad[i].sc > 0) update_pad(i, dt);
    for (int i = 0; i < MAXLAU; i++) if (g_lau[i].used || g_lau[i].sc > 0) update_launcher(i, dt);
    for (int i = 0; i < g_nfrog; i++) update_frog(i, dt);
    for (int i = 0; i < MAXRIP; i++) {
        Rip *r = &g_rip[i];
        if (!r->live) continue;
        r->t += dt;
        if (r->t >= r->dur) r->live = false;
    }
    update_floaters(dt);
    g_drip -= dt;
    if (g_drip <= 0) {
        g_drip = pg_rand_range(2.2f, 4.5f);
        float a = pg_rand_range(0, PG_TAU), rr = sqrtf(pg_randf());
        ripple(rr * WAT_RX * 0.8f * cosf(a), POND_Z + rr * WAT_RZ * 0.8f * sinf(a), 16.0f, 1.4f);
    }
    if (active) update_game(dt);
}

static void init(void)
{
    g_id = pg_m4_identity();
    t_water = paint_water(); t_pad = paint_pad(); t_frog = paint_frog(); t_tub = paint_tub(); t_drum = paint_drum();
    t_ring = paint_ring(); t_board = paint_board(); t_shell = paint_shell(); t_reed = paint_reed(); t_spr = paint_spr();
    init_meshes();
    memset(g_pad, 0, sizeof g_pad); memset(g_lau, 0, sizeof g_lau); memset(g_frog, 0, sizeof g_frog); memset(g_rip, 0, sizeof g_rip);
    memset(g_fb, 0, sizeof g_fb); memset(g_snd, 0, sizeof g_snd);
    g_nlau = g_nfrog = g_npad = 0; g_round = 0; g_clock = 0; g_active = false; g_look_w = 0; g_drip = 2.0f;
    g_look = pg_v3(0, 120, 100);
    start_round(0, true);
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &m_tub_near, &m_tub_back, &m_pad, &m_flower, &m_body, &m_eye, &m_ell, &m_plank, &m_drum, &m_cup, &m_post,
                        &m_bench, &m_trim, &m_shell, &m_lantern, &m_board };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

static void enter(void) {}

/* ------------------------------------------------------------------ drawing */
static void draw_water(bool detail)
{
    const int K = detail ? 4 : 3, S = detail ? 28 : 16;
    static PG_Vertex wv[5 * 32 + 1];
    float t = g_clock;
    int n = 0;
    PG_Color col;
    for (int k = 0; k <= K; k++) {
        float f = (float)k / (float)K;
        int cnt = k == 0 ? 1 : S;
        for (int i = 0; i < cnt; i++) {
            float th = PG_TAU * (float)i / (float)S;
            float x = 1.014f * WAT_RX * f * cosf(th), z = POND_Z + 1.014f * WAT_RZ * f * sinf(th);
            float wave = 0.55f * sinf(x * 0.09f + t * 1.3f) + 0.45f * sinf(z * 0.12f - t * 1.1f + x * 0.03f);
            float sh = 0.84f + 0.16f * sinf(x * 0.07f - t * 0.8f + z * 0.1f) - 0.34f * f * f * f;
            col = pg_rgb((uint8_t)clampf(150.0f * sh, 0, 255), (uint8_t)clampf(236.0f * sh, 0, 255), (uint8_t)clampf(238.0f * sh, 0, 255));
            PG_Vertex *v = &wv[n++];
            v->x = x; v->y = WATER_Y + wave; v->z = z; v->nx = 0; v->ny = 1; v->nz = 0;
            v->u = 0.5f + 0.46f * x / (WAT_RX * 1.014f) + 0.014f * sinf(t * 0.6f + z * 0.05f);
            v->v = 0.5f + 0.46f * (z - POND_Z) / (WAT_RZ * 1.014f) + 0.014f * cosf(t * 0.5f + x * 0.05f);
            v->c = col;
        }
    }
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED;
    for (int i = 0; i < S; i++) {                                   /* centre fan */
        int a = 1 + i, b = 1 + (i + 1) % S;
        mw_tri(t_water, &wv[0], &wv[a], &wv[b], fl);
    }
    for (int k = 1; k < K; k++)
        for (int i = 0; i < S; i++) {
            int a = 1 + (k - 1) * S + i, b = 1 + (k - 1) * S + (i + 1) % S, c = 1 + k * S + i, d = 1 + k * S + (i + 1) % S;
            mw_tri(t_water, &wv[a], &wv[c], &wv[d], fl);
            mw_tri(t_water, &wv[a], &wv[d], &wv[b], fl);
        }
}

static void draw_ripples(void)
{
    const int S = 16;
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    for (int i = 0; i < MAXRIP; i++) {
        const Rip *r = &g_rip[i];
        if (!r->live) continue;
        float u = r->t / r->dur;
        float rad = r->r * (1.0f - (1.0f - u) * (1.0f - u)) + 2.0f, a = powf(1.0f - u, 1.3f) * 0.8f;
        PG_Color c = pg_rgba(214, 248, 255, (uint8_t)(255.0f * a));
        PG_Vertex in[S + 1], out[S + 1];
        for (int k = 0; k <= S; k++) {
            float th = PG_TAU * (float)k / (float)S, cx = cosf(th), sz = sinf(th);
            float ry = rad * 0.0f;
            in[k] = (PG_Vertex){ r->x + cx * (rad - r->w), WATER_Y + 0.7f + ry, r->z + sz * (rad - r->w), 0, 1, 0, 0.5f, 0.0f, c };
            out[k] = (PG_Vertex){ r->x + cx * (rad + r->w), WATER_Y + 0.7f + ry, r->z + sz * (rad + r->w), 0, 1, 0, 0.5f, 1.0f, c };
        }
        for (int k = 0; k < S; k++) { mw_tri(t_ring, &in[k], &out[k], &out[k + 1], fl); mw_tri(t_ring, &in[k], &out[k + 1], &in[k + 1], fl); }
    }
}

static void draw_pad(const Pad *p, bool detail)
{
    float s = ease_back(p->sc);
    if (s <= 0.02f) return;
    PG_Color tint = p->gold ? C(255, 214, 70) : C(86, 200, 80);
    if (!p->gold && p->mode == PM_TURTLE) tint = C(96, 214, 84);
    PG_M4 m = mm(m_t(p->x, p->y + p->dip, p->z), mm(pg_m4_rot_x(p->tx), mm(pg_m4_rot_z(p->tz), mm(pg_m4_rot_y(p->yaw), pg_m4_scale(p->r * s, 1.0f, p->r * s)))));
    mw_mesh(m_pad, t_pad, &m, tint, PG3D_BG);
    (void)detail;
}

static void draw_flower(const Pad *p)
{
    if (!p->flower || p->sc < 0.3f) return;
    float s = ease_back(p->sc) * (p->gold ? 1.5f : 1.0f);
    float a = p->yaw + 2.2f;
    float ox = cosf(a) * p->r * 0.5f, oz = sinf(a) * p->r * 0.5f;
    float sway = 0.04f * sinf(g_clock * 1.2f + p->ph);
    PG_M4 m = mm(m_t(p->x + ox, p->y + p->dip + 1.2f, p->z + oz), mm(pg_m4_rot_x(sway + p->tx), mm(pg_m4_rot_z(p->tz), pg_m4_scale(s, s, s))));
    mw_mesh(m_flower, pg3d_white(), &m, p->gold ? C(255, 240, 190) : C(255, 255, 255), PG3D_TWOSIDED);
}

static void draw_turtle(const Pad *p)
{
    float s = ease_back(p->sc);
    if (s <= 0.02f) return;
    float yw = p->yaw, cy = cosf(yw), sy = sinf(yw);
    float baseY = WATER_Y - 1.5f + 0.8f * sinf(p->bob * 1.1f);
    float paddle = sinf(g_clock * 3.0f);
    PG_Color skin = C(150, 190, 90);
    bool head_back = cy < 0.0f;                                     /* heading away from the player: the head is behind the shell */
    PG_V3 hp = pg_v3(p->x + sy * 25.0f, baseY + 6.0f + 0.8f * sinf(g_clock * 1.7f), p->z + cy * 25.0f);
    PG_M4 mh = mm(m_t(hp.x, hp.y, hp.z), mm(pg_m4_rot_y(yw), mm(pg_m4_rot_x(PG_PI * 0.5f - 0.25f), pg_m4_scale(5.2f * s, 6.5f * s, 5.2f * s))));
    if (head_back) mw_mesh(m_ell, t_pad, &mh, skin, PG3D_BG);
    for (int k = 0; k < 4; k++) {                                   /* flippers */
        float side = (k & 1) ? 1.0f : -1.0f, fr = (k & 2) ? -1.0f : 1.0f;
        float lx = side * 22.0f, lz = fr * 13.0f;
        float px = p->x + lx * cy + lz * sy, pz = p->z - lx * sy + lz * cy;
        float ph = sinf(g_clock * 3.0f + (float)k * 1.6f) * 0.35f;
        PG_M4 mf = mm(m_t(px, baseY + 1.5f, pz), mm(pg_m4_rot_y(yw + side * (0.9f + ph) * fr * -1.0f + (fr > 0 ? 0.0f : 0.0f)), mm(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(4.0f * s, 8.0f * s, 1.8f * s))));
        mw_mesh(m_ell, t_pad, &mf, skin, PG3D_BG);
    }
    (void)paddle;
    PG_M4 ms = mm(m_t(p->x, baseY, p->z), mm(pg_m4_rot_y(yw), pg_m4_scale(s, s, s * 1.1f)));
    mw_mesh(m_shell, t_shell, &ms, pg_rgb(255, 255, 255), PG3D_BG);
    if (!head_back) mw_mesh(m_ell, t_pad, &mh, skin, PG3D_BG);
}

static void draw_frog(const Frog *f, bool detail)
{
    if (f->st == FS_OFF) return;
    float ap = ease_back(f->appear);
    if (ap < 0.03f) return;
    float t = g_clock;
    float swimmy = (f->st == FS_WATER || f->st == FS_SWIM) ? 1.0f : 0.0f;
    float breath = 0.022f * sinf(t * 2.4f + f->ph);
    float sq = f->sq, ext = f->ext, puff = f->croak;
    float sx = (1.0f + 0.14f * sq - 0.5f * breath) * (1.0f + 0.10f * puff) - 0.10f * ext;
    float sy = 1.0f - 0.26f * sq + breath - 0.04f * puff - 0.18f * ext;
    float sz = (1.0f + 0.14f * sq - 0.5f * breath) * (1.0f + 0.10f * puff) + 0.38f * ext;
    PG_V3 pos = f->p; pos.y += f->by;
    float pivot = 11.0f * ap;
    PG_M4 rot = mm(pg_m4_rot_y(f->yaw), pg_m4_rot_x(f->pitch + f->tumble));
    PG_M4 M0 = mm(m_t(pos.x, pos.y + pivot, pos.z), mm(rot, m_t(0, -pivot, 0)));
    PG_M4 Ms = mm(M0, pg_m4_scale(ap, ap, ap));
    PG_M4 mb = mm(Ms, pg_m4_scale(sx, sy, sz));
    mw_mesh(m_body, t_frog, &mb, f->col, 0);
    /* eyes */
    float bl = 1.0f - 0.86f * f->blink;
    for (int s = -1; s <= 1; s += 2) {
        PG_M4 me = mm(Ms, mm(m_t((float)s * 7.6f * sx, 19.2f * sy, 4.2f * sz), mm(pg_m4_rot_y(f->look_x * 0.6f), mm(pg_m4_rot_x(0.5f - f->look_y * 0.6f), pg_m4_scale(1.0f, bl, 1.0f)))));
        mw_mesh(m_eye, mw_tex(MW_TEX_RUBBER), &me, f->eye, 0);
    }
    /* legs: folded, or stretched out behind (flight) or kicking (swimming) */
    float e2 = ext;
    for (int s = -1; s <= 1; s += 2) {
        float k = swimmy > 0 ? (0.5f + 0.5f * sinf(f->swim_ph + (s > 0 ? 0.0f : PG_PI))) : e2;
        float lx = lerpf(12.4f, 9.0f, k), ly = lerpf(6.2f, 4.5f, k), lz = lerpf(-4.0f, -15.0f, k);
        float len = lerpf(9.0f, 15.0f, k), th = lerpf(6.2f, 3.6f, k), wd = lerpf(5.4f, 3.6f, k);
        float yaw = (float)s * lerpf(-0.45f, 0.18f, k);
        PG_M4 ml = mm(Ms, mm(m_t((float)s * lx * sx, ly * sy, lz * sz), mm(pg_m4_rot_y(yaw), mm(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(wd, len, th)))));
        mw_mesh(m_ell, t_frog, &ml, f->thigh, 0);
    }
    /* front arms: little stubs that reach forward in flight */
    if (detail && ext > 0.2f) {
        for (int s = -1; s <= 1; s += 2) {
            float k = ext;
            PG_M4 ma = mm(Ms, mm(m_t((float)s * 9.0f * sx, lerpf(3.4f, 8.0f, k) * sy, lerpf(11.0f, 17.0f, k) * sz), mm(pg_m4_rot_y((float)s * 0.2f), mm(pg_m4_rot_x(PG_PI * 0.5f - k * 0.5f), pg_m4_scale(2.6f, 5.2f, 2.4f)))));
            mw_mesh(m_ell, t_frog, &ma, f->col, 0);
        }
    }
    PG_V3 c = pg_v3(pos.x - 3.0f * ap, pos.y + 13.0f * ap * sy, pos.z + 3.0f);
    mw_shine(c, 12.0f * ap, f->gold ? 0.75f : 0.5f);
    if (f->gold && detail) {
        float a = 0.5f + 0.5f * sinf(t * 2.0f + f->ph);
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(pos.x + 8.0f, pos.y + 22.0f, pos.z + 10.0f), 6.0f + 6.0f * a, 6.0f + 6.0f * a, t * 0.4f, pg_rgba(255, 240, 170, (uint8_t)(220 * a)), PG3D_ADDITIVE);
    }
}

static void frog_shadow(const Frog *f)
{
    if (f->st == FS_OFF || f->appear < 0.3f) return;
    float ap = ease_back(f->appear);
    switch (f->st) {
    case FS_PAD: { const Pad *p = &g_pad[f->pad]; mw_shadow(f->p.x, p->y + p->dip + 1.8f, f->p.z, 14.0f * ap, 0.55f); break; }
    case FS_QUEUE: mw_shadow(f->p.x, RIM_Y + 2.8f, f->p.z, 13.0f * ap, 0.5f); break;
    case FS_FLY: case FS_HOP: case FS_DIVE: {
        float h = f->p.y - WATER_Y;
        if (f->p.z < -150.0f && f->p.z > -310.0f) mw_shadow(f->p.x, WATER_Y + 0.8f, f->p.z, 10.0f + 4.0f * ap, 0.5f / (1.0f + h / 80.0f));
        break;
    }
    default: break;
    }
}

static void draw_launcher(const Lau *L, bool detail)
{
    float s = ease_back(L->sc);
    if (s <= 0.02f) return;
    PG_M4 root = mm(m_t(L->x, BENCH_Y, PIV_Z), mm(pg_m4_scale(s, s, s), m_t(0, -BENCH_Y, 0)));   /* grows out of the bench */
    /* post and axle */
    if (detail) {
        PG_M4 mp = mm(root, m_t(0, BENCH_Y + 10.0f, 0));
        mw_mesh(m_post, mw_tex(MW_TEX_WOOD_DARK), &mp, C(240, 214, 190), 0);
    }
    PG_M4 plank_root = mm(root, mm(m_t(0, PIV_Y, 0), mm(pg_m4_rot_x(L->ang), m_t(0, 0, 0))));
    /* plank (the root is relative to the pivot: x is already in root) */
    PG_M4 mpl = mm(plank_root, m_t(0, 0, 0));
    mw_mesh(m_plank, mw_tex(MW_TEX_PAINT), &mpl, L->col, 0);
    /* the cup the frog sits in */
    if (detail) {
        PG_M4 mc = mm(plank_root, m_t(0, 2.4f, SEAT_Z));
        mw_mesh(m_cup, mw_tex(MW_TEX_PAINT), &mc, C(255, 214, 80), 0);
    }
    /* the drum */
    PG_M4 md = mm(plank_root, mm(m_t(0, DRUM_Y - 0.866f * 3.5f, DRUM_Z - 0.5f * 3.5f), pg_m4_rot_x(PG_PI * 0.5f - 1.0472f)));
    mw_mesh(m_drum, t_drum, &md, pg_rgb(255, 255, 255), 0);
    mw_shadow(L->x, BENCH_Y + 0.5f, PIV_Z, 22.0f * s, 0.4f);
}

static void draw_reed(float x, float z, float h, float ph)
{
    float sway = 3.0f * sinf(g_clock * 0.9f + ph) + 1.5f * sinf(g_clock * 1.7f + ph * 2.0f);
    unsigned fl = PG3D_TWOSIDED;
    PG_Color wc = pg_rgb(255, 255, 255);
    PG_V3 b = pg_v3(x, 40.0f, z), top = pg_v3(x + sway, h, z);
    PG_Vertex v[4] = {
        { b.x - 1.6f, b.y, b.z, 0, 0, 1, 0.0f, 1.0f, wc }, { b.x + 1.6f, b.y, b.z, 0, 0, 1, 0.4f, 1.0f, wc },
        { top.x + 1.0f, top.y, top.z, 0, 0, 1, 0.4f, 0.0f, wc }, { top.x - 1.0f, top.y, top.z, 0, 0, 1, 0.0f, 0.0f, wc } };
    mw_tri(t_reed, &v[0], &v[1], &v[2], fl); mw_tri(t_reed, &v[0], &v[2], &v[3], fl);
    float hy0 = h - 30.0f, hy1 = h - 10.0f;
    float k0 = (hy0 - 40.0f) / (h - 40.0f), k1 = (hy1 - 40.0f) / (h - 40.0f);
    float x0 = x + sway * k0, x1 = x + sway * k1;
    PG_Vertex q[4] = {
        { x0 - 2.6f, hy0, z + 0.5f, 0, 0, 1, 0.55f, 1.0f, wc }, { x0 + 2.6f, hy0, z + 0.5f, 0, 0, 1, 1.0f, 1.0f, wc },
        { x1 + 2.6f, hy1, z + 0.5f, 0, 0, 1, 1.0f, 0.0f, wc }, { x1 - 2.6f, hy1, z + 0.5f, 0, 0, 1, 0.55f, 0.0f, wc } };
    mw_tri(t_reed, &q[0], &q[1], &q[2], fl); mw_tri(t_reed, &q[0], &q[2], &q[3], fl);
}

static void draw_lantern(float x, float z, float y, float ph)
{
    float sw = 0.05f * sinf(g_clock * 0.8f + ph);
    PG_M4 m = mm(m_t(x, y, z), mm(pg_m4_rot_z(sw), mm(m_t(0, -18.0f, 0), pg_m4_scale(1.0f, 1.0f, 1.0f))));
    float k = 0.85f + 0.15f * sinf(g_clock * 1.7f + ph);
    mw_mesh(m_lantern, mw_tex(MW_TEX_CANVAS), &m, pg_rgb((uint8_t)(255 * k), (uint8_t)(168 * k), (uint8_t)(70 * k)), PG3D_UNLIT);
    mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y - 9.0f, z + 10.0f), 70.0f * k, 70.0f * k, 0, pg_rgba(255, 170, 80, (uint8_t)(150 * k)), PG3D_ADDITIVE);
}

static void draw_set(bool active)
{
    PG_Color wc = pg_rgb(255, 255, 255);
    /* mural */
    PG_M4 mb = m_t(0, 0, -376.0f);
    mw_mesh(m_board, t_board, &mb, wc, PG3D_BG | PG3D_UNLIT);
    /* the tub: back half (BG), then water, ripples, pads, shadows */
    mw_mesh(m_tub_back, t_tub, &g_id, wc, PG3D_BG);
    draw_water(active);
    if (active) draw_ripples();
}

static void draw_bench(void)
{
    PG_M4 m = m_t(0, BENCH_Y - 20.0f, BENCH_Z);
    mw_mesh(m_bench, mw_tex(MW_TEX_WOOD), &m, C(78, 168, 138), 0);
    m = m_t(0, BENCH_Y + 1.2f, BENCH_Z - 44.0f);
    mw_mesh(m_trim, mw_tex(MW_TEX_PAINT), &m, C(246, 200, 70), 0);
}

static void draw_street(void)
{
    PG_M4 mb = m_t(0, 0, -376.0f);
    mw_mesh(m_board, t_board, &mb, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT);
    for (int i = 0; i < MAXLAU; i++) if (g_lau[i].used || g_lau[i].sc > 0.02f) draw_launcher(&g_lau[i], false);
    draw_reed(-112.0f, -286.0f, 150.0f, 0.3f); draw_reed(116.0f, -286.0f, 146.0f, 4.0f);
    draw_reed(-148.0f, -178.0f, 140.0f, 2.7f); draw_reed(148.0f, -178.0f, 140.0f, 0.9f);
    draw_lantern(-132.0f, -300.0f, 182.0f, 0.0f); draw_lantern(132.0f, -300.0f, 182.0f, 2.0f);
    for (int i = 0; i < g_nfrog; i++) {
        const Frog *f = &g_frog[i];
        if (f->st == FS_OFF || f->appear < 0.2f) continue;
        mw_sprite(t_spr, pg_v3(f->p.x, f->p.y + 12.0f, f->p.z + 4.0f), 34.0f, 34.0f, 0, f->col, 0);
    }
}

static void draw(bool active)
{
    if (!active) { draw_street(); return; }
    draw_set(active);
    /* pads (and the turtle under its pad), far to near */
    int order[MAXPAD], n = 0;
    for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used || g_pad[i].sc > 0.02f) order[n++] = i;
    for (int a = 1; a < n; a++) { int k = order[a], b = a - 1; while (b >= 0 && g_pad[order[b]].z > g_pad[k].z) { order[b + 1] = order[b]; b--; } order[b + 1] = k; }
    for (int a = 0; a < n; a++) {
        const Pad *p = &g_pad[order[a]];
        if (p->mode == PM_TURTLE && p->used) draw_turtle(p);
        draw_pad(p, active);
    }
    for (int i = 0; i < g_nfrog; i++) frog_shadow(&g_frog[i]);
    /* sorted geometry */
    mw_mesh(m_tub_near, t_tub, &g_id, pg_rgb(255, 255, 255), 0);
    draw_bench();
    for (int i = 0; i < MAXLAU; i++) if (g_lau[i].used || g_lau[i].sc > 0.02f) draw_launcher(&g_lau[i], true);
    for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used || g_pad[i].sc > 0.02f) draw_flower(&g_pad[i]);
    draw_reed(-112.0f, -286.0f, 150.0f, 0.3f); draw_reed(-104.0f, -292.0f, 130.0f, 1.9f); draw_reed(116.0f, -286.0f, 146.0f, 4.0f); draw_reed(106.0f, -292.0f, 126.0f, 5.5f);
    draw_reed(-148.0f, -178.0f, 140.0f, 2.7f); draw_reed(-140.0f, -190.0f, 118.0f, 3.3f); draw_reed(148.0f, -178.0f, 140.0f, 0.9f); draw_reed(141.0f, -190.0f, 120.0f, 6.0f);
    draw_lantern(-132.0f, -300.0f, 182.0f, 0.0f); draw_lantern(132.0f, -300.0f, 182.0f, 2.0f);
    for (int i = 0; i < g_nfrog; i++) draw_frog(&g_frog[i], true);
    /* fireflies over the pond: slow, soft */
    for (int i = 0; i < 6; i++) {
        float ph = (float)i * 1.9f, t = g_clock * 0.3f;
        PG_V3 p = pg_v3(110.0f * sinf(t * 0.7f + ph), 110.0f + 34.0f * sinf(t * 1.1f + ph * 2.0f), POND_Z + 60.0f * cosf(t * 0.5f + ph * 1.3f));
        float a = 0.45f + 0.55f * (0.5f + 0.5f * sinf(g_clock * 1.3f + ph * 3.0f));
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 12.0f * a + 4.0f, 12.0f * a + 4.0f, 0, pg_rgba(220, 255, 150, (uint8_t)(210 * a)), PG3D_ADDITIVE);
    }
    for (int i = 0; i < MAXPAD; i++) {                                    /* the golden pad glints */
        const Pad *p = &g_pad[i];
        if (!p->used || !p->gold) continue;
        for (int k = 0; k < 3; k++) {
            float a = 0.5f + 0.5f * sinf(g_clock * 1.6f + (float)k * 2.1f);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(p->x + (k - 1) * 14.0f, p->y + 14.0f + 4.0f * (float)k, p->z + 6.0f), 5.0f + 8.0f * a, 5.0f + 8.0f * a, g_clock * 0.3f + (float)k, pg_rgba(255, 244, 170, (uint8_t)(230 * a)), PG3D_ADDITIVE);
        }
    }
}

const MwBooth mw_booth_frogs = {
    "frogs",
    { { 38, 150, 96, 255 }, { 250, 214, 70, 255 }, { 28, 78, 96, 255 }, { 24, 96, 70, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 235, 150 }, { 0, 62, -185 }, 44 }
};

/* booth_nest.c - DINO NEST EGG TOSS.
 *
 * A big moulded blue plastic tub (high rounded back and sides, a low open front) stands in the booth.  Its floor panel
 * is TILTED towards the child (23 degrees) and printed with a stony ground and green leaves; in the middle lies a
 * woven twig NEST with a dark hollow.  Behind it stands an upright jungle panel with a calm blue mother dinosaur with
 * orange stripes.  Every throw is a white wiffle EGG: an egg that crosses the hollow drops in and settles with a soft
 * knock; an egg that lands on the twig ring rolls (mostly inward); an egg on the pebbles rolls down the slope and out of
 * the open front of the tub.  A ring of leaf sprouts round the nest lights one leaf per egg.  A full nest: the eggs
 * wobble, crack and HATCH into little round baby dinosaurs that peep and hop; the mother blinks and nods; prize.  The
 * babies then hop out over the tub wall one by one and the nests pop back up, empty, for the next round.
 *
 * Own physics (no phys3): a thrown egg is a sphere moving in the TILTED FLOOR FRAME (x across, s downhill, h above the
 * panel).  Ground, the nest hollow (a dip of 12 cm), the twig ring (a torus, funnels inward a little) and the tub walls
 * are handled in MwBooth.ball().  An egg that is inside the hollow and low is captured and moves to a pile slot.
 *
 * Rounds (cycle of five; panel changes day / sunset / starry night every round, egg and baby colours every cycle):
 *   0 one big nest (5 eggs)            1 two smaller nests side by side (4 each)
 *   2 the nest slides left and right    3 one nest and now and then a GOLDEN egg (counts double, gold baby, confetti)
 *   4 three small nests staggered up the slope (3 each)
 * Helping: aim() snaps any ray that lands within 1.4 x the outer ring to a point in the hollow (one throw in six is let
 * land on the ring so it rolls); after 30 s without a landing the capture zone and the snap area grow.
 *
 * Own textures: 9 (panel x3, floor, twigs, egg, baby, mother eye, leaf).  Tris: tub ~170, floor 96, panel 72, nest 2 x 120
 * (big) or 2 x 70 (small), eggs 96 each, babies ~120 each.
 */
#include "midway.h"

#include <math.h>
#include <string.h>

/* ------------------------------------------------------------------ geometry (booth space, cm) */
#define TILT      0.40f
#define SIN_T     0.38941834f
#define COS_T     0.92106099f
#define TAN_T     0.42279322f
#define FY_F      84.0f                /* floor height at the front edge */
#define ZF       (-92.0f)              /* front edge of the floor */
#define ZB       (-238.0f)             /* back edge / front face of the panel line */
#define FLOOR_L  ((ZF - ZB) / COS_T)   /* slope length, 158.5 */
#define TUB_XI    136.0f
#define TUB_XO    150.0f
#define PZ       (ZB + 2.5f)           /* the panel's front face */
#define PANEL_W   132.0f
#define PANEL_H    94.0f
#define PANEL_Y   134.0f               /* bottom of the panel */
#define NEST_R    52.0f                /* ring centre line radius at scale 1 */
#define NEST_RT   15.0f                /* tube radius */
#define NEST_HT    2.0f                /* tube centre height above the floor */
#define NEST_D    12.0f                /* depth of the hollow */
#define EGG_R      6.5f
#define EGG_VS     1.3f                /* eggs are drawn a little larger than their 6.5 cm collision ball */
#define MAXN       3
#define MAXE       12
#define EYE_PX    56.0f
#define EYE_PY    41.0f

enum { PH_PLAY, PH_WIN, PH_OUT, PH_BUILD };

typedef struct { float x, s, h; } LV;
typedef struct { float x, bx, s, sc; int need, pts, cnt, st; float t, pop; bool slide; } Nest;
typedef struct { bool live; int nest, slot; bool gold; float t; PG_V3 from; float yaw, lean; } Egg;

static Nest g_n[MAXN];
static Egg  g_e[MAXE];
static int  g_nn, g_round, g_phase;
static float g_t, g_clock, g_idle, g_nod, g_peep;
static bool g_gold_round, g_prized;
static int  g_kind;

static PG_Mesh *g_wall, *g_floor, *g_floor_lo, *g_panel, *g_bowl, *g_bowl_lo, *g_ring_b[2], *g_ring_f[2], *g_lip;
static PG_Mesh *g_egg, *g_egg_lo, *g_half, *g_bbody, *g_bhead, *g_btail, *g_frond;
static PG_Tex   g_tpanel[3], g_tfloor, g_tring, g_tegg, g_tbaby, g_teye, g_tleaf;
static PG_Tex   g_teye_open, g_teye_shut;

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3.0f - 2.0f * t); }
static float ease_back(float u)
{
    u = clampf(u, 0, 1);
    float k = u - 1.0f;
    return 1.0f + 2.2f * k * k * k + 1.2f * k * k;
}

/* ------------------------------------------------------------------ floor frame */
static LV to_l(PG_V3 p)
{
    float dy = p.y - FY_F, dz = p.z - ZF;
    LV l = { p.x, -dy * SIN_T + dz * COS_T, dy * COS_T + dz * SIN_T };
    return l;
}
static LV to_lv(PG_V3 v) { LV l = { v.x, -v.y * SIN_T + v.z * COS_T, v.y * COS_T + v.z * SIN_T }; return l; }
static PG_V3 from_l(float x, float s, float h) { return pg_v3(x, FY_F + h * COS_T - s * SIN_T, ZF + h * SIN_T + s * COS_T); }
static PG_V3 from_lv(LV l) { return pg_v3(l.x, l.h * COS_T - l.s * SIN_T, l.h * SIN_T + l.s * COS_T); }
static PG_M4 plane_m(float x, float s)
{
    return pg_m4_mul(pg_m4_translate(0, FY_F, ZF), pg_m4_mul(pg_m4_rot_x(TILT), pg_m4_translate(x, 0, s)));
}
static float floor_y_at(float z) { return FY_F + (ZF - z) * TAN_T; }
static float wall_top_at(float z) { float f = clampf((ZF - z) / (ZF - ZB), 0, 1); return floor_y_at(z) + 26.0f + 44.0f * smooth(f); }

/* ------------------------------------------------------------------ small mesh builder (scratch, copied out) */
static PG_Vertex g_sv[1000];
static uint16_t  g_si[3600];
static int       g_snv, g_sni;

static int bv(float x, float y, float z, float nx, float ny, float nz, float u, float v, float shade)
{
    PG_Vertex *p = &g_sv[g_snv];
    uint8_t k = (uint8_t)clampf(shade * 255.0f, 0, 255);
    p->x = x; p->y = y; p->z = z; p->nx = nx; p->ny = ny; p->nz = nz; p->u = u; p->v = v; p->c = pg_rgb(k, k, k);
    return g_snv++;
}

static void bt(int a, int b, int c)                    /* wound CCW seen from the side the vertex normals point to */
{
    PG_Vertex *A = &g_sv[a], *B = &g_sv[b], *C = &g_sv[c];
    PG_V3 e1 = pg_v3(B->x - A->x, B->y - A->y, B->z - A->z), e2 = pg_v3(C->x - A->x, C->y - A->y, C->z - A->z);
    PG_V3 n = pg_v3_cross(e1, e2);
    float d = n.x * (A->nx + B->nx + C->nx) + n.y * (A->ny + B->ny + C->ny) + n.z * (A->nz + B->nz + C->nz);
    if (d < 0) { int t = b; b = c; c = t; }
    g_si[g_sni++] = (uint16_t)a; g_si[g_sni++] = (uint16_t)b; g_si[g_sni++] = (uint16_t)c;
}

static PG_Mesh *bfin(void)
{
    PG_Mesh *m = pg_mesh_build(g_sv, g_snv, g_si, g_sni);
    g_snv = 0; g_sni = 0;
    return m;
}

/* ------------------------------------------------------------------ painting helpers */
static uint32_t rgb32(float r, float g, float b)
{
    int R = (int)r, G = (int)g, B = (int)b;
    R = R < 0 ? 0 : (R > 255 ? 255 : R); G = G < 0 ? 0 : (G > 255 ? 255 : G); B = B < 0 ? 0 : (B > 255 ? 255 : B);
    return PG_ARGB(255, R, G, B);
}
static uint32_t rgba32(float r, float g, float b, float a)
{
    int R = (int)r, G = (int)g, B = (int)b, A = (int)a;
    R = R < 0 ? 0 : (R > 255 ? 255 : R); G = G < 0 ? 0 : (G > 255 ? 255 : G); B = B < 0 ? 0 : (B > 255 ? 255 : B); A = A < 0 ? 0 : (A > 255 ? 255 : A);
    return PG_ARGB(A, R, G, B);
}

static PG_Tex finish_tex(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

static inline void put(PG_Image *im, int x, int y, uint32_t c)
{
    if (x >= 0 && x < im->w && y >= 0 && y < im->h) im->px[y * im->w + x] = c;
}

/* a tapered leaf blade: quadratic curve from the base to the tip, drawn as shrinking discs */
static void blade(PG_Image *im, float x0, float y0, float x1, float y1, float bend, float w, uint32_t c0, uint32_t c1)
{
    for (int i = 0; i <= 30; i++) {
        float t = (float)i / 30.0f, u = 1.0f - t;
        float cx = (x0 + x1) * 0.5f + bend, cy = (y0 + y1) * 0.5f;
        float px = u * u * x0 + 2 * u * t * cx + t * t * x1, py = u * u * y0 + 2 * u * t * cy + t * t * y1;
        float rad = w * 0.5f * powf(1.0f - t, 0.75f) * (0.55f + 0.45f * sinf(clampf(t * 5.0f, 0, 1.57f)));
        pg_img_disc(im, px, py, rad + 0.35f, pg_argb_lerp(c0, c1, t));
    }
}

static void capsule(PG_Image *im, float x0, float y0, float r0, float x1, float y1, float r1, uint32_t col)
{
    float len = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
    int n = (int)(len * 1.4f) + 2;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / (float)n;
        pg_img_disc(im, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r0 + (r1 - r0) * t, col);
    }
}

/* ground: painted pebbles (ellipses: the floor stretches 1.74 : 1 on the texture) */
static void pebble(PG_Image *im, float cx, float cy, float ry, float tone, float warm)
{
    float rx = ry * 0.58f;
    int x0 = (int)(cx - rx - 2), x1 = (int)(cx + rx + 2), y0 = (int)(cy - ry - 2), y1 = (int)(cy + ry + 2);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= im->w || y < 0 || y >= im->h) continue;
            float dx = ((float)x + 0.5f - cx) / rx, dy = ((float)y + 0.5f - cy) / ry, q = dx * dx + dy * dy;
            if (q < 1.0f) {
                float lit = 0.80f + 0.28f * (-dx * 0.45f - dy * 0.6f);
                float rim = q > 0.70f ? 0.72f : 1.0f;
                put(im, x, y, rgb32((tone + warm) * lit * rim, tone * lit * rim, (tone - warm * 0.6f) * lit * rim));
            } else if (q < 1.7f && dy > -0.2f && dx > -0.5f) {
                uint32_t c = im->px[y * im->w + x];
                put(im, x, y, pg_argb_scale(c, 0.68f));
            }
        }
}

static PG_Tex paint_floor(void)
{
    const int W = 128, H = 128;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(255, 70, 66, 70));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float v = 0.5f + 0.25f * sinf((float)x * 0.31f + (float)y * 0.17f) + 0.25f * sinf((float)x * 0.13f - (float)y * 0.29f);
            im->px[y * W + x] = rgb32(62.0f + 30.0f * v, 56.0f + 26.0f * v, 56.0f + 24.0f * v);
        }
    for (int i = 0; i < 16; i++) {                                                  /* moss */
        float cx = pg_rand_range(0, W), cy = pg_rand_range(0, H), r = pg_rand_range(5, 11);
        pg_img_disc(im, cx, cy, r, rgba32(54.0f, 96.0f, 44.0f, 110.0f));
    }
    for (int i = 0; i < 420; i++) {
        float ry = pg_rand_range(1.7f, 4.6f), tone = pg_rand_range(110.0f, 214.0f), warm = pg_rand_range(-10.0f, 22.0f);
        pebble(im, pg_rand_range(0, W), pg_rand_range(0, H), ry, tone, warm);
    }
    for (int i = 0; i < 70; i++)                                                    /* dark gaps & grit */
        put(im, (int)(pg_rand() % (uint32_t)W), (int)(pg_rand() % (uint32_t)H), PG_ARGB(255, 30, 28, 32));
    uint32_t g0 = PG_ARGB(255, 28, 96, 40), g1 = PG_ARGB(255, 120, 214, 80);
    for (int i = 0; i < 26; i++) {                                                  /* leaves along both walls and the back */
        float y = pg_rand_range(2, H - 10), L = pg_rand_range(9, 20);
        blade(im, 0, y, L, y + pg_rand_range(-6, 6), pg_rand_range(-4, 4), pg_rand_range(3.5f, 6), g0, g1);
        y = pg_rand_range(2, H - 10);
        blade(im, (float)W, y, (float)W - L, y + pg_rand_range(-6, 6), pg_rand_range(-4, 4), pg_rand_range(3.5f, 6), g0, g1);
    }
    for (int i = 0; i < 22; i++) {
        float x = pg_rand_range(2, W - 2);
        blade(im, x, 0, x + pg_rand_range(-6, 6), pg_rand_range(8, 17), pg_rand_range(-3, 3), pg_rand_range(3, 5.5f), g0, g1);
    }
    pg_img_noise(im, 5, 11u);
    return finish_tex(im);
}

static PG_Tex paint_ring(void)
{
    const int W = 128, H = 64;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(255, 50, 32, 16));
    static const uint32_t col[6] = { PG_ARGB(255, 232, 178, 72), PG_ARGB(255, 200, 142, 52), PG_ARGB(255, 156, 106, 40), PG_ARGB(255, 246, 208, 112), PG_ARGB(255, 112, 76, 32), PG_ARGB(255, 214, 160, 62) };
    for (int i = 0; i < 190; i++) {
        float y0 = pg_rand_range(-2, H + 2), x0 = pg_rand_range(-30, W - 10), len = pg_rand_range(30, 80);
        pg_img_line(im, x0, y0, x0 + len, y0 + pg_rand_range(-9.0f, 9.0f), pg_rand_range(0.8f, 1.5f), col[pg_rand() % 6u]);
    }
    for (int i = 0; i < 50; i++) {                                                  /* twigs crossing the weave */
        float x0 = pg_rand_range(0, W), y0 = pg_rand_range(0, H);
        pg_img_line(im, x0, y0, x0 + pg_rand_range(-9, 9), y0 + pg_rand_range(8, 20), 1.0f, col[pg_rand() % 6u]);
    }
    pg_img_noise(im, 9, 21u);
    return finish_tex(im);
}

/* wiffle egg: u runs round, v up (0 = bottom).  White plastic, rows of oval slots, grey speckles. */
static PG_Tex paint_egg(void)
{
    const int W = 64, H = 64;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(255, 250, 248, 242));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float u = (float)x / (float)W, sh = 0.93f + 0.07f * cosf((u - 0.40f) * PG_TAU);
            im->px[y * W + x] = rgb32(252.0f * sh, 250.0f * sh, 244.0f * sh);
        }
    for (int row = 0; row < 3; row++) {
        int n = row == 1 ? 6 : 5;
        float cy = 18.0f + 14.0f * (float)row;
        for (int k = 0; k < n; k++) {
            float cx = ((float)k + (row & 1 ? 0.5f : 0.0f)) * (float)W / (float)n + 3.0f;
            for (int y = -4; y <= 4; y++)
                for (int x = -2; x <= 2; x++) {
                    float q = (float)(x * x) / 4.0f + (float)(y * y) / 17.0f;
                    if (q < 1.0f) put(im, (int)cx + x, (int)cy + y, q > 0.55f ? PG_ARGB(255, 196, 198, 206) : PG_ARGB(255, 128, 130, 142));
                }
        }
    }
    for (int i = 0; i < 90; i++) put(im, (int)(pg_rand() % (uint32_t)W), (int)(pg_rand() % (uint32_t)H), PG_ARGB(255, 150, 158, 176));
    pg_img_noise(im, 4, 31u);
    return finish_tex(im);
}

static PG_Tex paint_baby(void)
{
    const int W = 32, H = 32;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(255, 240, 240, 240));
    for (int y = 0; y < H; y++) {
        float v = (float)y / (float)H;                                              /* v = 1 at the bottom: pale belly */
        for (int x = 0; x < W; x++) {
            float k = 0.96f + 0.04f * sinf((float)x * 0.7f);
            if (v > 0.74f) k = 1.0f;
            im->px[y * W + x] = rgb32(244.0f * k, 244.0f * k, 244.0f * k);
        }
    }
    for (int s = 0; s < 4; s++) {                                                   /* dark stripes on the back */
        int y0 = 3 + s * 5;
        for (int x = 0; x < W; x++) for (int y = y0; y < y0 + 2; y++) put(im, x, y, PG_ARGB(255, 160, 150, 150));
    }
    pg_img_noise(im, 5, 41u);
    return finish_tex(im);
}

/* the mother's eye, two 32x32 frames side by side: open (left) and shut (right) */
static PG_Tex paint_eye(void)
{
    const int W = 64, H = 32;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(0, 40, 90, 170));
    pg_img_disc(im, 16, 17, 13.5f, PG_ARGB(255, 22, 60, 130));                      /* lid ring */
    pg_img_disc(im, 16, 17, 12.0f, PG_ARGB(255, 252, 250, 236));                    /* white */
    pg_img_disc(im, 16, 18, 8.2f, PG_ARGB(255, 236, 196, 36));                      /* iris */
    pg_img_ring(im, 16, 18, 7.6f, 1.6f, PG_ARGB(255, 214, 120, 20));
    pg_img_disc(im, 16, 18, 4.6f, PG_ARGB(255, 18, 18, 30));                        /* pupil */
    pg_img_disc(im, 13.2f, 14.6f, 2.0f, PG_ARGB(255, 255, 255, 255));               /* sparkle */
    pg_img_disc(im, 19.0f, 21.0f, 1.0f, PG_ARGB(255, 255, 255, 255));
    pg_img_disc(im, 16, 8.5f, 11.5f, PG_ARGB(0, 0, 0, 0));                          /* keep top lid soft */
    pg_img_disc(im, 48, 17, 13.5f, PG_ARGB(255, 40, 112, 206));                     /* shut: blue lid with a happy lash arc */
    pg_img_disc(im, 48, 17, 12.4f, PG_ARGB(255, 48, 126, 222));
    for (int i = 0; i <= 20; i++) {
        float a = PG_PI * (0.12f + 0.76f * (float)i / 20.0f);
        pg_img_disc(im, 48.0f - cosf(a) * 9.5f, 15.0f + sinf(a) * 4.8f, 1.3f, PG_ARGB(255, 18, 44, 110));
    }
    pg_img_line(im, 38.5f, 17.5f, 36.5f, 14.5f, 1.2f, PG_ARGB(255, 18, 44, 110));
    pg_img_line(im, 57.5f, 17.5f, 59.5f, 14.5f, 1.2f, PG_ARGB(255, 18, 44, 110));
    return finish_tex(im);
}

static PG_Tex paint_leaf(void)
{
    const int W = 32, H = 32;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(0, 150, 220, 100));
    for (int y = 1; y < 31; y++) {
        float u = ((float)y - 1.0f) / 29.0f;                                        /* 0 tip .. 1 base */
        float hw = 12.5f * sinf(PG_PI * powf(u, 0.78f)) + 0.4f;
        for (int x = 0; x < W; x++) {
            float dx = ((float)x + 0.5f - 16.0f);
            if (fabsf(dx) > hw) continue;
            float e = fabsf(dx) / hw, k = 1.0f - 0.34f * e * e;
            float r = 150.0f * k + 20.0f * (1.0f - u), g = 232.0f * k, b = 112.0f * k;
            if (fabsf(dx) < 0.8f) { r = 236; g = 255; b = 190; }                    /* rib */
            else if (fabsf(fabsf(dx) - (u * 9.0f)) < 0.7f && u < 0.9f) { r *= 1.08f; g *= 1.06f; b *= 1.1f; }
            put(im, x, y, rgb32(r, g, b));
        }
    }
    return finish_tex(im);
}

/* jungle panel, 128 x 128: mode 0 day, 1 sunset, 2 starry night */
static void mtint(int mode, float *r, float *g, float *b)
{
    static const float m[3][3] = { { 1.0f, 1.0f, 1.0f }, { 1.10f, 0.78f, 0.52f }, { 0.34f, 0.52f, 0.86f } };
    *r *= m[mode][0]; *g *= m[mode][1]; *b *= m[mode][2];
}
static uint32_t mcol(int mode, float r, float g, float b) { mtint(mode, &r, &g, &b); return rgb32(r, g, b); }

static PG_Tex paint_panel(int mode)
{
    const int W = 128, H = 128;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    static const uint32_t top[3] = { PG_ARGB(255, 112, 200, 232), PG_ARGB(255, 84, 56, 132), PG_ARGB(255, 10, 14, 52) };
    static const uint32_t mid[3] = { PG_ARGB(255, 150, 222, 200), PG_ARGB(255, 244, 118, 72), PG_ARGB(255, 28, 44, 96) };
    static const uint32_t bot[3] = { PG_ARGB(255, 60, 140, 84), PG_ARGB(255, 252, 196, 96), PG_ARGB(255, 20, 40, 80) };
    pg_img_gradient_v(im, 0, 0, W, 62, top[mode], mid[mode]);
    pg_img_gradient_v(im, 0, 62, W, 66, mid[mode], bot[mode]);
    if (mode == 0) {
        for (int i = 0; i < 4; i++) pg_img_line(im, 22.0f + 30.0f * (float)i, 0, 6.0f + 30.0f * (float)i, 128, 7, PG_ARGB(40, 255, 255, 220));
        pg_img_disc(im, 104, 20, 9, PG_ARGB(255, 255, 248, 190));
    } else if (mode == 1) {
        pg_img_disc(im, 100, 44, 20, PG_ARGB(110, 255, 214, 120));
        pg_img_disc(im, 100, 44, 12, PG_ARGB(255, 255, 236, 160));
    } else {
        for (int i = 0; i < 26; i++) {
            float sx = pg_rand_range(4, 124), sy = pg_rand_range(4, 70), sr = pg_rand_range(0.9f, 2.4f);
            pg_img_star(im, sx, sy, sr, sr * 0.45f, 4, 0.0f, PG_ARGB(255, 255, 250, 210));
        }
        pg_img_disc(im, 104, 22, 11, PG_ARGB(255, 244, 242, 206));
        pg_img_disc(im, 100, 19, 2.4f, PG_ARGB(255, 214, 212, 176));
        pg_img_disc(im, 108, 26, 1.8f, PG_ARGB(255, 214, 212, 176));
    }
    /* far foliage: dark tall blades behind the dinosaur */
    for (int i = 0; i < 18; i++) {
        float x = pg_rand_range(-4, 132), h = pg_rand_range(62, 118);
        blade(im, x, 130, x + pg_rand_range(-20, 20), 130 - h, pg_rand_range(-14, 14), pg_rand_range(8, 13), mcol(mode, 22, 74, 38), mcol(mode, 70, 160, 74));
    }
    /* the mother dinosaur (looks down and to the left at the nest) */
    uint32_t outl = PG_ARGB(255, 18, 44, 106), base = PG_ARGB(255, 46, 124, 216), dark = PG_ARGB(255, 30, 88, 176), lite = PG_ARGB(210, 112, 184, 250);
    uint32_t org = PG_ARGB(255, 255, 146, 30);
    struct { float x0, y0, r0, x1, y1, r1; } parts[] = {
        { 104, 132, 34, 108, 100, 27 },     /* body */
        { 104, 104, 22, 86, 74, 17 },       /* neck */
        { 86, 74, 17, 66, 54, 15.5f },
        { 64, 50, 18, 52, 50, 17 },         /* head */
        { 52, 54, 13.5f, 33, 64, 8.6f },    /* snout */
    };
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < 5; i++) {
            float grow = pass == 0 ? 1.7f : 0.0f, off = pass == 2 ? -2.0f : 0.0f, shr = pass == 2 ? 0.58f : 1.0f;
            uint32_t c = pass == 0 ? outl : (pass == 1 ? base : lite);
            if (pass == 1 && (i == 0 || i == 1)) c = dark;
            capsule(im, parts[i].x0 + off, parts[i].y0 + off, parts[i].r0 * shr + grow, parts[i].x1 + off, parts[i].y1 + off, parts[i].r1 * shr + grow, c);
        }
    capsule(im, 52, 64, 6.0f, 34, 70, 3.8f, PG_ARGB(255, 150, 206, 250));          /* pale chin */
    for (int i = 0; i < 6; i++) {                                                   /* orange stripes across the neck */
        float t = (float)i / 5.0f;
        float cx = 98.0f - 30.0f * t, cy = 92.0f - 36.0f * t, r = 17.0f - 3.0f * t;
        pg_img_line(im, cx - r * 0.2f, cy - r * 0.2f, cx + r * 0.62f, cy + r * 0.74f, 3.6f, org);
    }
    for (int i = 0; i < 3; i++)                                                     /* stripes on the head and body */
        pg_img_line(im, 56.0f + 6.0f * (float)i, 34.0f, 60.0f + 6.0f * (float)i, 40.0f, 2.6f, org);
    for (int i = 0; i < 4; i++)
        pg_img_line(im, 92.0f + 10.0f * (float)i, 112.0f - 3.0f * (float)i, 98.0f + 10.0f * (float)i, 126.0f, 4.4f, org);
    pg_img_disc(im, EYE_PX, EYE_PY, 9.5f, PG_ARGB(255, 26, 74, 160));              /* socket under the eye sprite */
    pg_img_line(im, EYE_PX - 11, EYE_PY - 9, EYE_PX + 8, EYE_PY - 12, 2.4f, outl); /* gentle brow */
    pg_img_disc(im, 35.5f, 58.0f, 1.5f, outl);                                      /* nostril */
    pg_img_line(im, 29.0f, 69.5f, 40.0f, 68.5f, 1.5f, outl);                        /* closed smile */
    pg_img_line(im, 40.0f, 68.5f, 44.5f, 65.0f, 1.5f, outl);
    /* near foliage: light blades hide the body and frame the sides */
    for (int i = 0; i < 16; i++) {
        float x = pg_rand_range(-6, 134), h = pg_rand_range(36, 78);
        if (x > 36 && x < 74 && h > 52.0f) h -= 20.0f;
        blade(im, x, 132, x + pg_rand_range(-14, 14), 132 - h, pg_rand_range(-10, 10), pg_rand_range(7, 12), mcol(mode, 34, 112, 40), mcol(mode, 140, 230, 80));
    }
    for (int i = 0; i < 5; i++) {
        float y = pg_rand_range(10, 60);
        blade(im, -2, y + 30, 18 + pg_rand_range(0, 12), y, pg_rand_range(-6, 6), 8, mcol(mode, 30, 100, 40), mcol(mode, 120, 215, 80));
        blade(im, 130, y + 30, 112 - pg_rand_range(0, 12), y, pg_rand_range(-6, 6), 8, mcol(mode, 30, 100, 40), mcol(mode, 120, 215, 80));
    }
    pg_img_frame(im, 0, 0, W, H, 3, PG_ARGB(255, 14, 40, 30));
    pg_img_frame(im, 3, 3, W - 6, H - 6, 1, PG_ARGB(255, 242, 180, 56));
    pg_img_noise(im, 4, 51u + (uint32_t)mode);
    return finish_tex(im);
}

/* ------------------------------------------------------------------ meshes */
typedef struct { float x, z, nx, nz; } WPt;

static int wall_path(WPt *p)
{
    int n = 0;
    const float R = 24.0f, zs = ZF + 10.0f;
    for (int i = 0; i <= 6; i++) { WPt q = { -TUB_XI, zs + (ZB + R - zs) * (float)i / 6.0f, 1, 0 }; p[n++] = q; }
    for (int i = 1; i <= 5; i++) {
        float a = PG_PI + PG_PI * 0.5f * (float)i / 5.0f;
        WPt q = { -TUB_XI + R + R * cosf(a), ZB + R + R * sinf(a), -cosf(a), -sinf(a) };
        p[n++] = q;
    }
    for (int i = 1; i <= 4; i++) { WPt q = { -TUB_XI + R + (2.0f * (TUB_XI - R)) * (float)i / 4.0f, ZB, 0, 1 }; p[n++] = q; }
    for (int i = 1; i <= 5; i++) {
        float a = PG_PI * 1.5f + PG_PI * 0.5f * (float)i / 5.0f;
        WPt q = { TUB_XI - R + R * cosf(a), ZB + R + R * sinf(a), -cosf(a), -sinf(a) };
        p[n++] = q;
    }
    for (int i = 1; i <= 6; i++) { WPt q = { TUB_XI, ZB + R + (zs - ZB - R) * (float)i / 6.0f, -1, 0 }; p[n++] = q; }
    return n;
}

/* the moulded tub: inner wall, rounded rim and the two front end faces, all in booth space */
static PG_Mesh *make_tub(void)
{
    WPt p[40];
    int n = wall_path(p);
    int A[40], B[40], C[40], D[40];
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)(n - 1), top = wall_top_at(p[i].z), bot = floor_y_at(p[i].z) - 14.0f;
        A[i] = bv(p[i].x, bot, p[i].z, p[i].nx, 0, p[i].nz, t * 4.0f, 1, 0.62f);
        B[i] = bv(p[i].x, top, p[i].z, p[i].nx * 0.9f, 0.35f, p[i].nz * 0.9f, t * 4.0f, 0, 1.0f);
        C[i] = bv(p[i].x, top, p[i].z, 0, 1, 0, t * 4.0f, 0, 1.0f);
        D[i] = bv(p[i].x - p[i].nx * 11.0f, top - 3.0f, p[i].z - p[i].nz * 11.0f, -p[i].nx * 0.6f, 0.8f, -p[i].nz * 0.6f, t * 4.0f, 0.2f, 0.9f);
    }
    for (int i = 0; i + 1 < n; i++) {
        bt(A[i], A[i + 1], B[i + 1]); bt(A[i], B[i + 1], B[i]);
        bt(C[i], C[i + 1], D[i + 1]); bt(C[i], D[i + 1], D[i]);
    }
    for (int side = 0; side < 2; side++) {
        int i = side ? n - 1 : 0;
        float sg = side ? 1.0f : -1.0f, top = wall_top_at(p[i].z), bot = floor_y_at(p[i].z) - 14.0f;
        float xi = sg * TUB_XI, xo = sg * (TUB_XI + 11.0f);
        int a = bv(xi, bot, p[i].z, 0, 0, 1, 0, 1, 0.8f), b = bv(xo, bot, p[i].z, 0, 0, 1, 1, 1, 0.8f);
        int c = bv(xo, top - 3.0f, p[i].z, 0, 0, 1, 1, 0, 1), d = bv(xi, top, p[i].z, 0, 0, 1, 0, 0, 1);
        bt(a, b, c); bt(a, c, d);
    }
    return bfin();
}

static PG_Mesh *make_grid(float hw, float h, int nx, int ny)          /* XY plane, facing +z, bottom centre at the origin */
{
    int id[8][8];
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++)
            id[j][i] = bv(-hw + 2.0f * hw * (float)i / (float)nx, h * (float)j / (float)ny, 0, 0, 0, 1, (float)i / (float)nx, 1.0f - (float)j / (float)ny, 1.0f);
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) { bt(id[j][i], id[j][i + 1], id[j + 1][i + 1]); bt(id[j][i], id[j + 1][i + 1], id[j + 1][i]); }
    return bfin();
}

/* half of the twig ring, flat on the floor frame: back half has local z (= s) < 0 */
static PG_Mesh *make_ring_half(int segs, int sides, bool back)
{
    int id[14][8];
    for (int i = 0; i <= segs; i++) {
        float a = (back ? PG_PI : 0.0f) + PG_PI * (float)i / (float)segs;
        for (int j = 0; j <= sides; j++) {
            float ph = PG_TAU * (float)j / (float)sides;
            float nx = cosf(a) * cosf(ph), ny = sinf(ph), nz = sinf(a) * cosf(ph);
            float shade = 0.62f + 0.38f * clampf(0.5f + 0.5f * ny, 0, 1);
            id[i][j] = bv(NEST_R * cosf(a) + NEST_RT * nx, NEST_HT + NEST_RT * ny, NEST_R * sinf(a) + NEST_RT * nz, nx, ny, nz,
                          (float)i / (float)segs, (float)j / (float)sides, shade);
        }
    }
    for (int i = 0; i < segs; i++)
        for (int j = 0; j < sides; j++) { bt(id[i][j], id[i + 1][j], id[i + 1][j + 1]); bt(id[i][j], id[i + 1][j + 1], id[i][j + 1]); }
    return bfin();
}

static PG_Mesh *make_frond(void)
{
    int l[5], r[5];
    for (int k = 0; k <= 4; k++) {
        float t = (float)k / 4.0f, hw = 0.26f * powf(1.0f - t, 0.65f) + 0.01f, z = 0.34f * t * t;
        l[k] = bv(-hw, t, z, 0, -0.3f, 1, 0, 1.0f - t, 0.85f + 0.15f * t);
        r[k] = bv(hw, t, z, 0, -0.3f, 1, 1, 1.0f - t, 0.85f + 0.15f * t);
    }
    for (int k = 0; k < 4; k++) { bt(l[k], r[k], r[k + 1]); bt(l[k], r[k + 1], l[k + 1]); }
    return bfin();
}

static const float EGG_PROF[] = { 0.01f, -8.6f, 2.7f, -8.0f, 4.9f, -6.4f, 6.2f, -3.8f, 6.5f, -0.8f, 6.0f, 2.4f, 4.6f, 5.2f, 2.6f, 7.4f, 0.01f, 8.6f };
static const float EGG_PROF_LO[] = { 0.01f, -8.6f, 4.2f, -7.2f, 6.3f, -3.2f, 6.3f, 1.0f, 5.0f, 4.8f, 2.4f, 7.6f, 0.01f, 8.6f };
static const float HALF_PROF[] = { 6.5f, -0.8f, 6.0f, 2.4f, 4.6f, 5.2f, 2.6f, 7.4f, 0.01f, 8.6f };
static const float BODY_PROF[] = { 0.01f, -5.4f, 3.6f, -4.9f, 5.8f, -2.2f, 6.1f, 0.8f, 4.4f, 3.8f, 0.01f, 5.0f };
static const float BOWL_PROF[] = { 0.01f, -NEST_D, 15.0f, -NEST_D, 26.0f, -10.0f, 34.0f, -4.5f, 37.5f, 0.6f };
static const float BOWL_PROF_LO[] = { 0.01f, -NEST_D, 24.0f, -9.0f, 37.5f, 0.6f };

/* ------------------------------------------------------------------ rounds */
static const float SLOT5[5][2] = { { 0, 0 }, { 12, 12 }, { -12, 12 }, { 12, -12 }, { -12, -12 } };
static const float SLOT4[4][2] = { { 8.5f, 8.5f }, { -8.5f, 8.5f }, { 8.5f, -8.5f }, { -8.5f, -8.5f } };
static const float SLOT3[3][2] = { { 0, 10 }, { -9.0f, -5.5f }, { 9.0f, -5.5f } };

static void slot_xy(const Nest *n, int slot, float *dx, float *ds)
{
    const float (*t)[2] = n->need >= 5 ? SLOT5 : (n->need == 4 ? SLOT4 : SLOT3);
    int k = slot < n->need ? slot : n->need - 1;
    *dx = t[k][0]; *ds = t[k][1];
}

static float nest_hole(const Nest *n) { return (NEST_R - NEST_RT) * n->sc; }

static void add_nest(float x, float s, float sc, int need, bool slide)
{
    if (g_nn >= MAXN) return;
    Nest *n = &g_n[g_nn++];
    memset(n, 0, sizeof *n);
    n->x = n->bx = x; n->s = s; n->sc = sc; n->need = need; n->slide = slide; n->pop = 1.0f;
}

static void layout(int rnd)
{
    g_nn = 0;
    memset(g_e, 0, sizeof g_e);
    g_kind = rnd % 5;
    g_gold_round = g_kind == 3;
    switch (g_kind) {
    case 0: add_nest(0, -76, 1.0f, 5, false); break;
    case 1: add_nest(-68, -80, 0.78f, 4, false); add_nest(68, -80, 0.78f, 4, false); break;
    case 2: add_nest(0, -80, 0.85f, 5, true); break;
    case 3: add_nest(0, -78, 0.92f, 5, false); break;
    default: add_nest(0, -108, 0.66f, 3, false); add_nest(-76, -58, 0.66f, 3, false); add_nest(76, -58, 0.66f, 3, false); break;
    }
    g_idle = 0; g_prized = false;
}

static int panel_mode(void) { return ((g_round % 3) + 3) % 3; }

static void init(void)
{
    g_wall = make_tub();
    g_floor = pg_mesh_floor(TUB_XI + 2.0f, FLOOR_L * 0.5f, 8, 6);
    g_floor_lo = pg_mesh_floor(TUB_XI + 2.0f, FLOOR_L * 0.5f, 3, 2);
    g_panel = make_grid(PANEL_W * 0.5f, PANEL_H, 6, 5);
    g_bowl = mw_mesh_lathe(BOWL_PROF, 5, 16, false, false);
    g_bowl_lo = mw_mesh_lathe(BOWL_PROF_LO, 3, 8, false, false);
    g_ring_b[0] = make_ring_half(12, 6, true);  g_ring_f[0] = make_ring_half(12, 6, false);
    g_ring_b[1] = make_ring_half(7, 5, true);   g_ring_f[1] = make_ring_half(7, 5, false);
    g_lip = pg_mesh_bevel_box(TUB_XO, 12.5f, 6.0f, 3.0f);
    g_egg = mw_mesh_lathe(EGG_PROF, 9, 10, false, false);
    g_egg_lo = mw_mesh_lathe(EGG_PROF_LO, 7, 8, false, false);
    g_half = mw_mesh_lathe(HALF_PROF, 5, 8, false, false);
    g_bbody = mw_mesh_lathe(BODY_PROF, 6, 9, false, false);
    g_bhead = pg_mesh_sphere(4.4f, 8, 5);
    g_btail = pg_mesh_cone(2.4f, 3.6f, 6);
    g_frond = make_frond();
    for (int m = 0; m < 3; m++) g_tpanel[m] = paint_panel(m);
    g_tfloor = paint_floor(); g_tring = paint_ring(); g_tegg = paint_egg(); g_tbaby = paint_baby(); g_teye = paint_eye(); g_tleaf = paint_leaf();
    g_teye_open = g_teye; g_teye_open.u1 = g_teye.u0 + (g_teye.u1 - g_teye.u0) * 0.5f;
    g_teye_shut = g_teye; g_teye_shut.u0 = g_teye.u0 + (g_teye.u1 - g_teye.u0) * 0.5f;
    g_round = 0; g_clock = 0; g_t = 0; g_nod = 0; g_peep = 0;
    layout(g_round);
    g_phase = PH_PLAY;
}

static void shutdown(void)
{
    pg_mesh_free(g_wall); pg_mesh_free(g_floor); pg_mesh_free(g_floor_lo); pg_mesh_free(g_panel); pg_mesh_free(g_bowl); pg_mesh_free(g_bowl_lo);
    for (int i = 0; i < 2; i++) { pg_mesh_free(g_ring_b[i]); pg_mesh_free(g_ring_f[i]); }
    pg_mesh_free(g_lip); pg_mesh_free(g_egg); pg_mesh_free(g_egg_lo); pg_mesh_free(g_half); pg_mesh_free(g_bbody); pg_mesh_free(g_bhead);
    pg_mesh_free(g_btail); pg_mesh_free(g_frond);
}

static void enter(void) {}

/* ------------------------------------------------------------------ eggs and babies */
static PG_V3 slot_world(const Nest *n, int slot)
{
    float dx, ds;
    slot_xy(n, slot, &dx, &ds);
    return from_l(n->x + dx, n->s + ds, -NEST_D * n->sc + 7.4f);
}

static PG_V3 egg_pos(const Egg *e)
{
    PG_V3 q = slot_world(&g_n[e->nest], e->slot);
    if (e->t < 0.30f) {
        float u = smooth(e->t / 0.30f);
        PG_V3 p = pg_v3_lerp(e->from, q, u);
        p.y += 7.0f * sinf(u * PG_PI);
        return p;
    }
    return q;
}

static int baby_col(int idx) { return (idx * 3 + (g_round / 5) * 2) % 8; }
static PG_Color baby_color(const Egg *e, int idx)
{
    static const uint8_t c[8][3] = { { 255, 120, 40 }, { 60, 186, 255 }, { 156, 232, 60 }, { 255, 92, 164 },
                                     { 176, 116, 255 }, { 255, 224, 64 }, { 40, 204, 156 }, { 255, 84, 70 } };
    if (e->gold) return pg_rgb(255, 208, 70);
    const uint8_t *k = c[baby_col(idx)];
    return pg_rgb(k[0], k[1], k[2]);
}

static PG_Color egg_tint(const Egg *e)
{
    if (e && e->gold) return pg_rgb(255, 206, 72);
    switch ((g_round / 5) % 3) {
    case 1: return pg_rgb(232, 244, 255);
    case 2: return pg_rgb(255, 234, 242);
    default: return pg_rgb(255, 255, 250);
    }
}

static void peep(float vol)
{
    if (g_peep > 0) return;
    g_peep = 0.11f;
    float f = pg_note_hz(5 + pg_rand_int(0, 3));
    pg_tone(PG_WAVE_SINE, f, f * 1.35f, 95.0f, vol);
}

static void capture(Nest *n, MwBall *b, bool gold)
{
    int ni = (int)(n - g_n);
    for (int i = 0; i < MAXE; i++)
        if (!g_e[i].live) {
            Egg *e = &g_e[i];
            e->live = true; e->nest = ni; e->slot = n->cnt; e->gold = gold; e->t = 0; e->from = b->p;
            e->yaw = pg_rand_range(0, PG_TAU); e->lean = pg_rand_range(0.25f, 0.85f) * (pg_rand() & 1u ? 1.0f : -1.0f);
            n->cnt++; n->pts += gold ? 2 : 1;
            g_idle = 0;
            b->live = false;
            PG_V3 q = slot_world(n, e->slot);
            mw_cheer(q);
            mw_snd_soft(300.0f);
            if (gold) {
                mw_fx_stars(q, 24, pg_rgb(255, 214, 70));
                mw_fx_confetti(pg_v3(q.x, q.y + 6.0f, q.z), 34);
                mw_fx_ring(q, 120, pg_rgb(255, 230, 140));
                pg_sfx_sparkle(0.45f);
            } else mw_fx_puff(pg_v3(q.x, q.y + 4.0f, q.z), 14.0f, pg_rgb(230, 214, 170));
            if (n->pts >= n->need && n->st == 0) { n->st = 1; n->t = 0; }
            return;
        }
    b->live = false;
}

static void hatch(Nest *n)
{
    int ni = (int)(n - g_n);
    n->st = 2; n->t = 0;
    pg_sfx_pop(0.3f);
    for (int i = 0; i < MAXE; i++)
        if (g_e[i].live && g_e[i].nest == ni) {
            PG_V3 q = slot_world(n, g_e[i].slot);
            mw_fx_stars(q, g_e[i].gold ? 22 : 8, g_e[i].gold ? pg_rgb(255, 214, 70) : pg_rgb(255, 250, 220));
            mw_fx_puff(pg_v3(q.x, q.y + 4.0f, q.z), 16.0f, pg_rgb(250, 244, 226));
            if (g_e[i].gold) mw_fx_confetti(q, 40);
        }
    mw_fx_ring(slot_world(n, 0), 120.0f * n->sc, pg_rgb(255, 238, 170));
    bool all = true;
    for (int i = 0; i < g_nn; i++) if (g_n[i].st < 2) all = false;
    if (all && !g_prized) {
        g_prized = true;
        mw_prize(from_l(g_n[0].x, g_n[0].s, 30.0f));
        g_phase = PH_WIN; g_t = 0;
    }
}

static int baby_total(void)
{
    int c = 0;
    for (int i = 0; i < MAXE; i++) if (g_e[i].live) c++;
    return c;
}

/* ------------------------------------------------------------------ update */
static void idle_anim(void)
{
    g_clock += PG_DT;
    if (g_peep > 0) g_peep -= PG_DT;
    for (int i = 0; i < g_nn; i++)
        if (g_n[i].slide && g_n[i].pop > 0.9f) g_n[i].x = g_n[i].bx + 66.0f * sinf(g_clock * 0.55f);
}

static void start_round(int rnd)
{
    layout(rnd);
    g_phase = PH_PLAY;
}

static void update(bool active)
{
    idle_anim();
    float nod_target = 0;
    if (!active) {
        if (g_phase == PH_WIN && !mw_prize_busy()) { g_round++; start_round(g_round); }
        else if (g_phase == PH_OUT || g_phase == PH_BUILD) { if (g_phase == PH_OUT) g_round++; start_round(g_round); }
        return;
    }
    for (int i = 0; i < MAXE; i++)
        if (g_e[i].live && g_e[i].t < 0.30f) g_e[i].t += PG_DT;
    for (int i = 0; i < g_nn; i++) {
        Nest *n = &g_n[i];
        if (n->st == 1) {
            n->t += PG_DT;
            if (n->t > 1.1f) hatch(n);
            nod_target = 0.02f;
        } else if (n->st == 2) {
            n->t += PG_DT;
            if (n->t < 3.0f && fmodf(n->t * 2.3f, 1.0f) < PG_DT * 2.3f) peep(0.14f);
        }
    }
    switch (g_phase) {
    case PH_PLAY:
        g_idle += PG_DT;
        break;
    case PH_WIN:
        g_t += PG_DT;
        nod_target = 0.07f * sinf(g_t * 5.0f);
        if (g_t > 3.0f && !mw_prize_busy()) { g_phase = PH_OUT; g_t = 0; }
        break;
    case PH_OUT: {
        g_t += PG_DT;
        float dur = 0.42f * (float)baby_total() + 1.2f;
        if (g_t > dur) {
            g_round++;
            layout(g_round);
            for (int i = 0; i < g_nn; i++) g_n[i].pop = 0;
            g_phase = PH_BUILD; g_t = 0;
        }
        break;
    }
    case PH_BUILD:
        g_t += PG_DT;
        for (int i = 0; i < g_nn; i++) {
            float u = clampf((g_t - 0.12f * (float)i) / 0.75f, 0, 1);
            g_n[i].pop = u;
            if (u > 0 && u < 0.05f) mw_fx_puff(from_l(g_n[i].x, g_n[i].s, 6.0f), 30.0f * g_n[i].sc, pg_rgb(200, 190, 170));
        }
        if (g_t > 1.9f) { for (int i = 0; i < g_nn; i++) g_n[i].pop = 1; g_phase = PH_PLAY; }
        break;
    }
    g_nod += (nod_target - g_nod) * 0.12f;
}

/* ------------------------------------------------------------------ the thrown egg */
typedef struct { uint32_t serial; bool gold; } EggInfo;
static EggInfo g_ei[MW_MAX_BALLS];

static EggInfo *info_of(const MwBall *b)
{
    int i = (int)(b - mw_balls());
    if (i < 0 || i >= MW_MAX_BALLS) return NULL;
    EggInfo *g = &g_ei[i];
    if (g->serial != b->serial) { g->serial = b->serial; g->gold = g_gold_round && (b->serial % 4u == 1u); }
    return g;
}

static float grow_factor(void) { return 1.0f + 0.9f * clampf((g_idle - 30.0f) / 20.0f, 0, 1); }

static const PG_V3 BK_LO = { -TUB_XO, 100.0f, ZB - 14.0f }, BK_HI = { TUB_XO, 330.0f, PZ };
static const PG_V3 LW_LO = { -TUB_XO, 100.0f, ZB - 14.0f }, LW_HI = { -TUB_XI, 330.0f, ZF + 6.0f };
static const PG_V3 RW_LO = { TUB_XI, 100.0f, ZB - 14.0f }, RW_HI = { TUB_XO, 330.0f, ZF + 6.0f };

static void ball(MwBall *b, float dt)
{
    EggInfo *ei = info_of(b);
    PG_V3 imp;
    if (mw_ball_vs_box(b, BK_LO, BK_HI, 0.30f, &imp) || mw_ball_vs_box(b, LW_LO, LW_HI, 0.35f, &imp) || mw_ball_vs_box(b, RW_LO, RW_HI, 0.35f, &imp)) {
        float s = pg_v3_len(imp);
        if (s > 60.0f) mw_snd_knock_wood(s * 0.7f);
    }
    const float r = b->r;
    LV p = to_l(b->p), v = to_lv(b->v);
    bool floor_here = fabsf(p.x) < TUB_XI + 1.0f && p.s < 4.0f && p.s > -FLOOR_L - 4.0f;
    bool contact = false;
    if (floor_here) {
        float gh = 0;
        for (int i = 0; i < g_nn; i++) {
            const Nest *n = &g_n[i];
            if (n->pop < 0.95f) continue;
            float dx = p.x - n->x, ds = p.s - n->s;
            if (dx * dx + ds * ds < (nest_hole(n) - 1.0f) * (nest_hole(n) - 1.0f)) gh = -NEST_D * n->sc;
        }
        if (p.h < gh + r && p.h > gh - 20.0f) {
            float imp_v = -v.h;
            p.h = gh + r;
            if (v.h < 0) {
                if (imp_v > 70.0f) { v.h = imp_v * 0.26f; v.x *= 0.88f; v.s *= 0.88f; b->hits++; mw_snd_soft(imp_v); }
                else v.h = 0;
            }
            contact = true;
        }
        for (int i = 0; i < g_nn; i++) {
            const Nest *n = &g_n[i];
            if (n->pop < 0.95f) continue;
            float dx = p.x - n->x, ds = p.s - n->s, dr = sqrtf(dx * dx + ds * ds);
            if (dr < 1e-3f) continue;
            float ex = dr - NEST_R * n->sc, eh = p.h - NEST_HT * n->sc, d = sqrtf(ex * ex + eh * eh), rr = NEST_RT * n->sc + r;
            if (d < rr && d > 1e-4f) {
                float nr = ex / d, nh = eh / d, push = rr - d;
                float ux = dx / dr, us = ds / dr;
                p.x += ux * nr * push; p.s += us * nr * push; p.h += nh * push;
                float vn = v.x * ux * nr + v.s * us * nr + v.h * nh;
                if (vn < 0) {
                    v.x -= 1.22f * vn * ux * nr; v.s -= 1.22f * vn * us * nr; v.h -= 1.22f * vn * nh;
                    b->hits++;
                    if (-vn > 60.0f) mw_snd_knock_wood(-vn * 0.8f);
                }
                v.x -= ux * 170.0f * dt; v.s -= us * 170.0f * dt;                  /* the twigs funnel an egg inward a little */
                contact = true;
            }
        }
        for (int i = 0; i < g_nn; i++) {
            Nest *n = &g_n[i];
            if (n->pop < 0.95f || n->st != 0 || n->cnt >= n->need) continue;
            float dx = p.x - n->x, ds = p.s - n->s, dr = sqrtf(dx * dx + ds * ds);
            if (dr < nest_hole(n) * grow_factor() - 1.0f && p.h < r + 6.0f && p.h > -NEST_D * n->sc - 8.0f) {
                b->p = from_l(p.x, p.s, p.h);
                capture(n, b, ei && ei->gold);
                return;
            }
        }
    }
    if (contact) {
        float k = expf(-2.0f * dt);
        v.x *= k; v.s *= k;
        PG_V3 vw = from_lv(v);                                              /* rolling: spin follows the ground speed */
        b->spin.x += vw.z * dt / r * 0.5f; b->spin.z -= vw.x * dt / r * 0.5f;
    }
    b->p = from_l(p.x, p.s, p.h);
    b->v = from_lv(v);
}

static PG_V3 ray_plane_hit(PG_V3 ro, PG_V3 rd, bool *ok)
{
    PG_V3 n = pg_v3(0, COS_T, SIN_T), o = pg_v3(0, FY_F, ZF);
    float den = pg_v3_dot(rd, n);
    *ok = false;
    if (den > -1e-5f) return o;
    float t = pg_v3_dot(pg_v3_sub(o, ro), n) / den;
    if (t < 1.0f) return o;
    *ok = true;
    return pg_v3_add(ro, pg_v3_scale(rd, t));
}

static int g_throws;

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    bool pok;
    PG_V3 pp = ray_plane_hit(ro, rd, &pok);
    float tp = 1e30f;
    LV l = { 0, 0, 0 };
    if (pok) {
        l = to_l(pp);
        if (fabsf(l.x) < TUB_XI - 6.0f && l.s < -6.0f && l.s > -FLOOR_L + 4.0f) tp = pg_v3_len(pg_v3_sub(pp, ro));
        else pok = false;
    }
    float tb = 1e30f, t;
    if (mw_ray_box(ro, rd, BK_LO, BK_HI, &t) && t < tb) tb = t;
    if (mw_ray_box(ro, rd, LW_LO, LW_HI, &t) && t < tb) tb = t;
    if (mw_ray_box(ro, rd, RW_LO, RW_HI, &t) && t < tb) tb = t;
    if (!pok || tb < tp) {
        if (tb < 1e29f && tb > 1.0f) { *hit = pg_v3_add(ro, pg_v3_scale(rd, tb)); return true; }
        return false;
    }
    g_throws++;
    float gf = grow_factor();
    int best = -1; float bd = 1e30f;
    for (int i = 0; i < g_nn; i++) {
        const Nest *n = &g_n[i];
        if (n->st != 0 || n->pop < 0.95f || n->cnt >= n->need) continue;
        float dx = l.x - n->x, ds = l.s - n->s, dr = sqrtf(dx * dx + ds * ds), lim = (NEST_R + NEST_RT) * n->sc * 1.4f * gf;
        if (dr < lim && dr / lim < bd) { bd = dr / lim; best = i; }
    }
    if (best >= 0) {
        const Nest *n = &g_n[best];
        float dx = l.x - n->x, ds = l.s - n->s, dr = sqrtf(dx * dx + ds * ds);
        if (g_throws % 6 == 3 && dr > 1e-3f) {                              /* now and then: land on the twigs and roll */
            float ux = dx / dr, us = ds / dr;
            if (us > 0) us = -us;
            *hit = from_l(n->x + ux * NEST_R * n->sc, n->s + us * NEST_R * n->sc, (NEST_HT + NEST_RT * 0.9f) * n->sc);
        } else *hit = from_l(n->x + dx * 0.20f, n->s + ds * 0.20f, 3.0f);
        return true;
    }
    *hit = from_l(l.x, l.s, 0.0f);
    return true;
}

static PG_V3 hint(void)
{
    int best = -1; float bs = -1e30f;
    for (int i = 0; i < g_nn; i++)
        if (g_n[i].st == 0 && g_n[i].pop > 0.9f && g_n[i].cnt < g_n[i].need && g_n[i].s > bs) { bs = g_n[i].s; best = i; }
    if (best < 0) return from_l(0, -80, 6.0f);
    return from_l(g_n[best].x, g_n[best].s, 6.0f);
}

/* ------------------------------------------------------------------ drawing */
static void plane_shadow(float x, float s, float h, float rad, float alpha)
{
    static const float cx[4] = { -1, 1, 1, -1 }, cs[4] = { 1, 1, -1, -1 }, uu[4] = { 0, 1, 1, 0 }, vv[4] = { 1, 1, 0, 0 };
    PG_Vertex v[4];
    for (int i = 0; i < 4; i++) {
        PG_V3 w = from_l(x + cx[i] * rad, s + cs[i] * rad * 0.9f, h);
        v[i].x = w.x; v[i].y = w.y; v[i].z = w.z; v[i].nx = 0; v[i].ny = COS_T; v[i].nz = SIN_T; v[i].u = uu[i]; v[i].v = vv[i];
        v[i].c = pg_rgba(255, 255, 255, (uint8_t)clampf(alpha * 255.0f, 0, 255));
    }
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    mw_tri(pg3d_builtin(PG3D_TEX_SHADOW), &v[0], &v[1], &v[2], fl);
    mw_tri(pg3d_builtin(PG3D_TEX_SHADOW), &v[0], &v[2], &v[3], fl);
}

static void draw_egg_mesh(const PG_Mesh *m, PG_V3 p, float yaw, float lean, float wob, float sc, PG_Color tint)
{
    PG_M4 mm = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_mul(pg_m4_rot_x(lean), pg_m4_mul(pg_m4_rot_z(wob), pg_m4_scale(sc, sc, sc)))));
    mw_mesh(m, g_tegg, &mm, tint, 0);
}

static void draw_ball(const MwBall *b)
{
    EggInfo *ei = info_of(b);
    bool gold = ei && ei->gold;
    float sc = b->r / MW_BALL_R * EGG_VS;
    PG_M4 m = pg_m4_mul(pg_m4_translate(b->p.x, b->p.y, b->p.z),
              pg_m4_mul(pg_m4_rot_x(b->spin.x), pg_m4_mul(pg_m4_rot_y(b->spin.y), pg_m4_mul(pg_m4_rot_z(b->spin.z), pg_m4_scale(sc, sc, sc)))));
    Egg tmp; tmp.gold = gold;
    mw_mesh(g_egg, g_tegg, &m, egg_tint(&tmp), 0);
    mw_shine(b->p, b->r * 1.1f, 0.35f);
    if (gold) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, 26.0f * sc, 26.0f * sc, 0, pg_rgba(255, 210, 90, 150), PG3D_ADDITIVE);
    LV l = to_l(b->p);
    if (fabsf(l.x) < TUB_XI && l.s < 0 && l.s > -FLOOR_L && l.h > -2.0f && l.h < 90.0f) {
        float gh = 0;
        for (int i = 0; i < g_nn; i++) {
            float dx = l.x - g_n[i].x, ds = l.s - g_n[i].s;
            if (g_n[i].pop > 0.9f && dx * dx + ds * ds < nest_hole(&g_n[i]) * nest_hole(&g_n[i])) gh = -NEST_D * g_n[i].sc;
        }
        plane_shadow(l.x, l.s, gh + 0.5f, 8.0f * sc * (1.0f + l.h * 0.004f), 0.55f / (1.0f + l.h / 55.0f));
    }
}

static PG_V3 panel_pt(float px, float py, float depth)             /* a point on the swaying panel from texture pixels */
{
    float sway = 0.012f * sinf(g_clock * 0.8f);
    PG_M4 m = pg_m4_mul(pg_m4_translate(0, PANEL_Y, PZ - 0.2f), pg_m4_mul(pg_m4_rot_x(g_nod), pg_m4_rot_z(sway)));
    return pg_m4_apply(&m, pg_v3((px / 128.0f - 0.5f) * PANEL_W, (1.0f - py / 128.0f) * PANEL_H, depth));
}

static void draw_tub_bg(bool active)
{
    PG_M4 id = pg_m4_identity();
    mw_mesh(g_wall, mw_tex(MW_TEX_PAINT), &id, pg_rgb(40, 112, 240), PG3D_BG);
    float sway = 0.012f * sinf(g_clock * 0.8f);
    PG_M4 pm = pg_m4_mul(pg_m4_translate(0, PANEL_Y, PZ - 0.2f), pg_m4_mul(pg_m4_rot_x(active ? g_nod : 0.0f), pg_m4_rot_z(active ? sway : 0.0f)));
    mw_mesh(g_panel, g_tpanel[panel_mode()], &pm, MW_WHITE, PG3D_BG | PG3D_UNLIT);
    PG_M4 fm = pg_m4_mul(plane_m(0, -FLOOR_L * 0.5f), pg_m4_identity());
    mw_mesh(active ? g_floor : g_floor_lo, g_tfloor, &fm, pg_rgb(255, 250, 244), PG3D_BG);
}

static void draw_nest_bg(const Nest *n, bool active)
{
    if (n->pop <= 0.02f) return;
    float sc = n->sc * ease_back(n->pop);
    if (sc < 0.02f) return;
    PG_M4 m = pg_m4_mul(plane_m(n->x, n->s), pg_m4_scale(sc, sc, sc));
    int q = n->sc > 0.9f ? 0 : 1;
    if (active) mw_mesh(g_bowl, g_tring, &m, pg_rgb(104, 78, 60), PG3D_BG | PG3D_TWOSIDED);
    mw_mesh(active ? g_ring_b[q] : g_ring_b[1], g_tring, &m, MW_WHITE, PG3D_BG);
}

static void draw_nest_front(const Nest *n, bool active)
{
    if (n->pop <= 0.02f) return;
    float sc = n->sc * ease_back(n->pop);
    if (sc < 0.02f) return;
    PG_M4 m = pg_m4_mul(plane_m(n->x, n->s), pg_m4_scale(sc, sc, sc));
    int q = n->sc > 0.9f ? 0 : 1;
    mw_mesh(active ? g_ring_f[q] : g_ring_f[1], g_tring, &m, MW_WHITE, 0);
}

static void marker(const Nest *n, int k, int cap, bool lit, float grow)
{
    float a = (-72.0f + 144.0f * ((float)k + 0.5f) / (float)cap) * PG_PI / 180.0f;
    float ro = (NEST_R + NEST_RT) * n->sc + 11.0f;
    float x = n->x + sinf(a) * ro, s = n->s - cosf(a) * ro * 0.95f;
    if (s < -FLOOR_L + 7.0f) s = -FLOOR_L + 7.0f;
    float sz = (n->sc > 0.7f ? 15.0f : 12.0f) * grow;
    PG_V3 p = from_l(x, s, sz * 0.5f + 1.0f);
    if (lit) {
        float pulse = 0.8f + 0.2f * sinf(g_clock * 4.0f + (float)k);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, sz * 2.2f * pulse, sz * 2.2f * pulse, 0, pg_rgba(190, 255, 90, 150), PG3D_ADDITIVE);
        mw_sprite(g_tleaf, p, sz * 0.9f, sz * 1.3f, 0.12f * sinf(g_clock * 2.0f + (float)k), pg_rgb(190, 255, 110), 0);
    } else
        mw_sprite(g_tleaf, p, sz * 0.9f, sz * 1.3f, 0, pg_rgb(44, 78, 56), 0);
}

static void draw_baby(const Egg *e, int idx, PG_V3 pos, float yaw, float scale, float squash)
{
    PG_Color tint = baby_color(e, idx);
    PG_M4 base = pg_m4_mul(pg_m4_translate(pos.x, pos.y, pos.z), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_scale(scale / squash, scale * squash, scale / squash)));
    mw_mesh(g_bbody, g_tbaby, &base, tint, 0);
    PG_M4 hm = pg_m4_mul(base, pg_m4_translate(0, 5.3f, 3.0f));
    mw_mesh(g_bhead, g_tbaby, &hm, tint, 0);
    PG_M4 tm = pg_m4_mul(base, pg_m4_mul(pg_m4_translate(0, -2.4f, -6.0f), pg_m4_rot_x(-1.25f)));
    mw_mesh(g_btail, g_tbaby, &tm, tint, 0);
    for (int sd = -1; sd <= 1; sd += 2) {
        PG_V3 ep = pg_m4_apply(&base, pg_v3(2.1f * (float)sd, 6.2f, 6.6f));
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), ep, 3.0f * scale, 3.0f * scale, 0, pg_rgb(255, 255, 255), 0);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(ep.x, ep.y - 0.1f * scale, ep.z + 0.9f), 1.7f * scale, 1.7f * scale, 0, pg_rgb(20, 20, 30), 0);
    }
    if (e->gold) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(pos.x, pos.y + 3.0f, pos.z + 3.0f), 24.0f * scale, 24.0f * scale, 0, pg_rgba(255, 210, 90, 140), PG3D_ADDITIVE);
}

static void draw_eggs_and_babies(void)
{
    int idx_n[MAXN] = { 0, 0, 0 };
    int out_k = 0;
    for (int i = 0; i < MAXE; i++) {
        const Egg *e = &g_e[i];
        if (!e->live) continue;
        const Nest *n = &g_n[e->nest];
        int idx = idx_n[e->nest]++ + e->nest * 3;
        PG_V3 p = egg_pos(e);
        if (n->st == 0 && g_phase != PH_OUT) {
            draw_egg_mesh(g_egg_lo, p, e->yaw, e->lean, 0, EGG_VS, egg_tint(e));
            if (e->gold) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 24.0f, 24.0f, 0, pg_rgba(255, 210, 90, 130), PG3D_ADDITIVE);
            continue;
        }
        if (n->st == 1) {
            float ramp = smooth(n->t / 0.5f);
            float wob = 0.26f * sinf(n->t * 30.0f + (float)i) * ramp;
            draw_egg_mesh(g_egg_lo, p, e->yaw, e->lean * 0.5f, wob, EGG_VS * (1.0f + 0.04f * sinf(n->t * 18.0f) * ramp), egg_tint(e));
            float pulse = 0.5f + 0.5f * sinf(n->t * 9.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 22.0f + 8.0f * pulse, 22.0f + 8.0f * pulse, 0, pg_rgba(255, 244, 190, (uint8_t)(70 + 90 * ramp)), PG3D_ADDITIVE);
            continue;
        }
        float tc = n->t;
        if (g_phase == PH_OUT || n->st == 3) {
            /* the babies hop out over the tub wall one by one */
            float u = clampf((g_t - 0.42f * (float)out_k) / 1.0f, 0, 1);
            out_k++;
            if (u >= 1.0f) continue;
            float sg = (idx & 1) ? 1.0f : -1.0f;
            PG_V3 q = pg_v3(p.x + (sg * 188.0f - p.x) * smooth(u), p.y, p.z + (ZF + 6.0f - p.z) * 0.25f * smooth(u));
            q.y += 24.0f * fabsf(sinf(u * PG_PI * 3.0f)) * (1.0f - 0.4f * u) + 52.0f * sinf(u * PG_PI);
            float sc = 1.0f - smooth((u - 0.80f) / 0.2f);
            draw_baby(e, idx, q, sg * 1.2f + 0.3f * sinf(u * 20.0f), sc * 1.8f, 1.0f);
            continue;
        }
        if (tc < 0.9f) {                                                     /* shell halves fly apart */
            float su = tc / 0.9f;
            float sx = (idx & 1) ? 1.0f : -1.0f;
            PG_M4 mt = pg_m4_mul(pg_m4_translate(p.x + sx * 16.0f * su, p.y + 4.0f + 22.0f * su - 30.0f * su * su, p.z + 6.0f * su),
                       pg_m4_mul(pg_m4_rot_z(sx * 3.4f * su), pg_m4_scale(1.0f - smooth((su - 0.6f) / 0.4f), 1.0f - smooth((su - 0.6f) / 0.4f), 1.0f - smooth((su - 0.6f) / 0.4f))));
            mw_mesh(g_half, g_tegg, &mt, egg_tint(e), PG3D_TWOSIDED);
            PG_M4 mb = pg_m4_mul(pg_m4_translate(p.x, p.y - 2.0f, p.z),
                       pg_m4_mul(pg_m4_rot_x(PG_PI), pg_m4_scale(1.0f - smooth((su - 0.5f) / 0.5f), 1.0f - smooth((su - 0.5f) / 0.5f), 1.0f - smooth((su - 0.5f) / 0.5f))));
            mw_mesh(g_half, g_tegg, &mb, egg_tint(e), PG3D_TWOSIDED);
        }
        float bu = ease_back(tc / 0.45f);
        float ph = g_clock * 5.4f + (float)idx * 1.9f;
        float hop = 5.5f * fabsf(sinf(ph));
        float sq = 1.0f - 0.10f * expf(-6.0f * fabsf(sinf(ph))) ;
        PG_V3 q = pg_v3(p.x, p.y + 2.0f + hop, p.z);
        draw_baby(e, idx, q, 0.4f * sinf(g_clock * 1.3f + (float)idx), bu * 1.8f, sq);
    }
}

static void draw_straw(const Nest *n)
{
    if (n->pop < 0.3f) return;
    float sc = n->sc * ease_back(n->pop);
    int cnt = n->sc > 0.9f ? 12 : 8;
    for (int k = 0; k < cnt; k++) {
        float a = PG_TAU * ((float)k + 0.5f * (float)(k & 1)) / (float)cnt + 0.2f;
        float ro = (NEST_R + NEST_RT * 0.7f) * sc;
        float len = (16.0f + 5.0f * (float)(k % 3)) * sc, w = 9.0f * sc;
        PG_M4 m = pg_m4_mul(plane_m(n->x + cosf(a) * ro, n->s + sinf(a) * ro), pg_m4_mul(pg_m4_rot_y(PG_PI * 0.5f - a),
                  pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f - 0.3f), pg_m4_scale(w, len, len * 0.5f))));
        mw_mesh(g_frond, g_tring, &m, pg_rgb(255, 236, 170), PG3D_TWOSIDED);
    }
}

static void draw_frond_set(void)
{
    static const float fx[8] = { -126, -122, -118, 126, 122, 118, -96, 98 };
    static const float fs[8] = { -26, -70, -128, -34, -76, -132, -150, -152 };
    static const float fa[8] = { 1.2f, 1.6f, 1.8f, -1.2f, -1.7f, -1.9f, 0.6f, -0.6f };
    for (int i = 0; i < 8; i++) {
        float sw = 0.07f * sinf(g_clock * 1.2f + (float)i * 1.7f);
        float h = 34.0f + 8.0f * (float)(i % 3);
        PG_M4 m = pg_m4_mul(plane_m(fx[i], fs[i]), pg_m4_mul(pg_m4_rot_y(fa[i]), pg_m4_mul(pg_m4_rot_z(0.18f * (fx[i] < 0 ? -1.0f : 1.0f) + sw), pg_m4_scale(h * 0.9f, h, h))));
        mw_mesh(g_frond, g_tleaf, &m, pg_rgb((uint8_t)(120 + 14 * (i % 3)), (uint8_t)(255 - 20 * (i % 2)), 110), PG3D_TWOSIDED);
        m = pg_m4_mul(plane_m(fx[i] + (fx[i] < 0 ? 5.0f : -5.0f), fs[i] + 5.0f), pg_m4_mul(pg_m4_rot_y(fa[i] + 0.7f), pg_m4_mul(pg_m4_rot_z(0.30f * (fx[i] < 0 ? -1.0f : 1.0f) - sw), pg_m4_scale(h * 0.7f, h * 0.8f, h * 0.8f))));
        mw_mesh(g_frond, g_tleaf, &m, pg_rgb(80, 210, 90), PG3D_TWOSIDED);
    }
}

static void draw(bool active)
{
    draw_tub_bg(active);
    for (int i = 0; i < g_nn; i++) draw_nest_bg(&g_n[i], active);
    PG_M4 lm = pg_m4_translate(0, 72.0f, ZF + 4.0f);
    mw_mesh(g_lip, mw_tex(MW_TEX_PAINT), &lm, pg_rgb(40, 112, 240), 0);
    for (int i = 0; i < g_nn; i++) draw_nest_front(&g_n[i], active);
    if (!active) return;
    /* shadows of the settled eggs, markers, fronds */
    for (int i = 0; i < MAXE; i++) {
        const Egg *e = &g_e[i];
        if (!e->live || e->t < 0.3f) continue;
        const Nest *n = &g_n[e->nest];
        float dx, ds;
        slot_xy(n, e->slot, &dx, &ds);
        plane_shadow(n->x + dx, n->s + ds, -NEST_D * n->sc + 0.5f, 8.5f, 0.55f);
    }
    for (int i = 0; i < g_nn; i++) {
        const Nest *n = &g_n[i];
        float gp = g_phase == PH_BUILD ? clampf((g_t - 0.7f) / 0.8f, 0, 1) : 1.0f;
        for (int k = 0; k < n->need; k++) {
            float u = gp * (float)n->need - (float)k;
            if (g_phase == PH_BUILD && u <= 0) continue;
            float grow = g_phase == PH_BUILD ? ease_back(u) : 1.0f;
            marker(n, k, n->need, k < n->pts, grow);
        }
        if (n->st == 0 && n->pop > 0.9f && g_phase == PH_PLAY) {                    /* idle twinkle over the hollow */
            float ph = fmodf(g_clock + (float)i * 0.7f, 2.4f);
            if (ph < 0.6f) {
                float sz = 22.0f * sinf(ph / 0.6f * PG_PI) * n->sc + 4.0f;
                mw_sprite(pg3d_builtin(PG3D_TEX_STAR), from_l(n->x + 6.0f, n->s - 4.0f, 18.0f), sz, sz, ph * 2.0f, pg_rgb(255, 248, 210), PG3D_ADDITIVE);
            }
            if (g_idle > 30.0f) {
                float k = 0.5f + 0.5f * sinf(g_clock * 3.0f);
                mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), from_l(n->x, n->s, 8.0f), nest_hole(n) * 2.6f, nest_hole(n) * 2.6f, 0, pg_rgba(255, 236, 160, (uint8_t)(50 + 50 * k)), PG3D_ADDITIVE);
            }
        }
    }
    for (int i = 0; i < g_nn; i++) draw_straw(&g_n[i]);
    draw_eggs_and_babies();
    draw_frond_set();
    /* the mother's eye: open, blinking now and then, happy while the babies hatch */
    {
        float cyc = fmodf(g_clock, 4.6f);
        bool shut = cyc < 0.16f || (g_phase == PH_WIN && g_t > 0.4f && g_t < 2.2f);
        PG_V3 ep = panel_pt(EYE_PX, EYE_PY, 0.9f);
        mw_sprite(shut ? g_teye_shut : g_teye_open, ep, 15.0f, 15.0f, 0, MW_WHITE, 0);
    }
    /* the spare eggs on the counter */
    for (int i = 0; i < 3; i++) {
        float x = -40.0f + 40.0f * (float)i;
        PG_V3 p = pg_v3(x, MW_COUNTER_Y + 6.6f, -17.0f - 3.0f * (float)(i == 1));
        Egg tmp; tmp.gold = false;
        draw_egg_mesh(g_egg_lo, p, 0.7f * (float)i, 1.45f, 0.1f * (float)(i - 1), EGG_VS, egg_tint(&tmp));
        mw_shadow(x, MW_COUNTER_Y + 0.3f, p.z, 10.0f, 0.5f);
    }
}

const MwBooth mw_booth_nest = {
    "nest",
    { { 40, 130, 60, 255 }, { 250, 210, 60, 255 }, { 40, 70, 110, 255 }, { 30, 90, 200, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 158, 140 }, { 0, 98, -200 }, 42 }
};

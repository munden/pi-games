/* booth_plinko.c - PLINKO.
 *
 * A tall upright board (red face with a wavy two-tone red pattern and little stars, blue zigzag edges, a yellow
 * title arch, a frame of chasing LED bulbs, nine yellow/blue slots along the bottom) stands in the booth, leaning
 * back a little.  A thrown ball flies up to the top edge above the spot it was thrown at and becomes a glossy
 * puck that clatters down through the staggered pegs (each peg that is touched lights up and ticks) into a slot.
 * The puck sits in the slot; the lamp above the slot lights.  Light all nine lamps: prize.
 *
 * The puck physics is a small 2D simulation in the board plane (u right, v up, cm), 4 substeps per tick.
 * Rounds: plain / two paddle wheels / a sliding gold bonus marker / three round bumpers / diamond gaps in the
 * pegs, then round again with another LED colour scheme.  If six pucks pass without a new lamp, the last two
 * rows of pegs steer pucks toward an unlit slot and the unlit slots glow as a hint.
 *
 * Everything static and procedural; all state is static; no allocation after init.
 */
#include "midway.h"
#include <math.h>
#include <string.h>
#include <stdint.h>

#define NBIN       9
#define BW         240.0f                  /* playfield width, u -120..120 */
#define HALFW      120.0f
#define FACE_HW    126.0f                  /* printed face half width */
#define BH         150.0f                  /* board height, v 0..BH */
#define BINW       (BW / (float)NBIN)
#define BIN_TOP    27.0f
#define PEG_ROWS   9
#define PEG_V0     41.0f
#define PEG_DY     12.2f
#define MAXPEG     96
#define MAXPUCK    48
#define MAXFALL    6
#define PUCK_R     5.0f
#define PUCK_VIS   6.4f
#define PEG_R      2.4f
#define TILT       0.09f
#define BY0        62.0f
#define BZ0        (-170.0f)
#define GB         430.0f
#define PUCK_D     6.0f
#define ENTRY_V    (BH + 4.0f)

enum { PK_NONE, PK_FALL, PK_LAND, PK_REST, PK_POP, PK_FADE };
enum { PH_PLAY, PH_WIN, PH_CLEAR, PH_BUILD };
enum { KIND_PLAIN, KIND_WHEELS, KIND_BONUS, KIND_BUMPERS, KIND_DIAMOND, KIND_N };

typedef struct { float u, v, sc, glow, delay; } Peg;
typedef struct {
    int   st, color, bin, slot;
    float u, v, vu, vv, t, sc, su, sv, stuck, age, imp;
    bool  nopeg;
} Puck;
typedef struct { float u, v, ang, om; } Wheel;
typedef struct { float u, v, hit; } Bump;

static const float SLOT_U[3] = { -6.4f, 6.4f, 0.0f };
static const float SLOT_V[3] = { 8.6f, 8.6f, 20.0f };

static Peg    g_peg[MAXPEG];
static int    g_np;
static Puck   g_pk[MAXPUCK];
static Wheel  g_wh[2];
static int    g_nw;
static Bump   g_bp[3];
static int    g_nbump;
static bool   g_lamp[NBIN];
static float  g_lamp_t[NBIN], g_bin_glow[NBIN];
static int    g_bin_stack[NBIN][3];

static PG_Mesh *g_peg_m, *g_puck12, *g_puck8, *g_bump_m, *g_hub, *g_paddle, *g_box;
static PG_Tex   t_board, t_bin_y, t_bin_b, t_pics, t_arch, t_bump;

static float g_clock, g_sa, g_ca, g_snd_t, g_phase_t, g_marker, g_idle_wave;
static bool  g_active;
static int   g_round, g_phase, g_kind, g_dry, g_clear_i, g_lit_count;
static bool  g_nudge, g_prize_called;
static float g_clear_t;

static const uint8_t PAL[4][2][3] = {
    { { 70, 110, 255 }, { 176, 70, 255 } },
    { { 40, 220, 220 }, { 70, 150, 255 } },
    { { 255, 140, 40 }, { 255, 70, 160 } },
    { { 90, 235, 110 }, { 40, 200, 220 } },
};
static const uint8_t PUCKC[4][3] = { { 236, 52, 46 }, { 48, 112, 240 }, { 255, 200, 30 }, { 50, 190, 90 } };

#define ARGB(r, g, b) (0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define C(r, g, b) pg_rgb((r), (g), (b))

/* ------------------------------------------------------------------ helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }

/* board plane (u right, v up along the board, d out of the face) -> booth space */
static PG_V3 bp(float u, float v, float d) { return pg_v3(u, BY0 + v * g_ca + d * g_sa, BZ0 - v * g_sa + d * g_ca); }
static PG_V3 bnorm(void) { return pg_v3(0, g_sa, g_ca); }
static PG_M4 brot(void) { return pg_m4_rot_x(-TILT); }
/* model matrix: board-oriented, origin at board point (u,v,d) */
static PG_M4 bmat(float u, float v, float d) { PG_V3 p = bp(u, v, d); return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), brot()); }

static float bin_u(int k) { return -HALFW + BINW * ((float)k + 0.5f); }

static void vtx(PG_Vertex *o, PG_V3 p, float tu, float tv, PG_Color c)
{
    PG_V3 n = bnorm();
    o->x = p.x; o->y = p.y; o->z = p.z; o->nx = n.x; o->ny = n.y; o->nz = n.z; o->u = tu; o->v = tv; o->c = c;
}

/* a textured rectangle lying in the board plane, subdivided so that the affine texture mapping stays straight */
static void quadg(PG_Tex tex, float u0, float v0, float u1, float v1, float d, float tu0, float tv0, float tu1, float tv1,
                  int nx, int ny, PG_Color tint, unsigned fl)
{
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            float a0 = (float)i / (float)nx, a1 = (float)(i + 1) / (float)nx, b0 = (float)j / (float)ny, b1 = (float)(j + 1) / (float)ny;
            PG_Vertex p[4];
            vtx(&p[0], bp(lerpf(u0, u1, a0), lerpf(v0, v1, b0), d), lerpf(tu0, tu1, a0), lerpf(tv0, tv1, b0), tint);
            vtx(&p[1], bp(lerpf(u0, u1, a1), lerpf(v0, v1, b0), d), lerpf(tu0, tu1, a1), lerpf(tv0, tv1, b0), tint);
            vtx(&p[2], bp(lerpf(u0, u1, a1), lerpf(v0, v1, b1), d), lerpf(tu0, tu1, a1), lerpf(tv0, tv1, b1), tint);
            vtx(&p[3], bp(lerpf(u0, u1, a0), lerpf(v0, v1, b1), d), lerpf(tu0, tu1, a0), lerpf(tv0, tv1, b1), tint);
            mw_tri(tex, &p[0], &p[1], &p[2], fl);
            mw_tri(tex, &p[0], &p[2], &p[3], fl);
        }
}

/* ------------------------------------------------------------------ painted textures */
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }

static PG_Tex paint_board(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    const float SW = 8.0f;
    for (int y = 0; y < 128; y++) {
        float wv = 4.0f * sinf((float)y * 0.11f);
        float zz = 5.0f + 5.5f * fabsf(fmodf((float)y / 12.0f, 2.0f) - 1.0f);
        for (int x = 0; x < 128; x++) {
            int s = (int)floorf(((float)x + wv) / SW);
            bool lite = !(s & 1);
            uint32_t c = lite ? ARGB(214, 48, 56) : ARGB(118, 22, 44);
            float k = 0.78f + 0.22f * (float)(128 - y) / 128.0f;           /* a little darker toward the bottom */
            c = pg_argb_scale(c, k);
            float ex = (float)x < 64 ? (float)x : (float)(127 - x);
            if (ex < zz) c = ex < zz - 1.5f ? ARGB(34, 70, 190) : ARGB(240, 240, 250);
            pg_img_rect(im, x, y, 1, 1, c);
        }
    }
    for (int s = 0; s < 17; s++)
        for (int y = 4; y < 128; y += 12) {
            float cx = ((float)s + 0.5f) * SW - 4.0f * sinf((float)y * 0.11f);
            if (cx < 12 || cx > 116) continue;
            bool lite = !(s & 1);
            pg_img_star(im, cx, (float)y + (float)(s & 1) * 6.0f, 2.6f, 1.1f, 5, -1.5708f, lite ? ARGB(120, 24, 44) : ARGB(212, 50, 58));
        }
    for (int y = 4; y < 128; y += 14) {
        pg_img_star(im, 3.0f, (float)y, 2.0f, 0.9f, 5, -1.5708f, ARGB(120, 160, 255));
        pg_img_star(im, 125.0f, (float)y + 7, 2.0f, 0.9f, 5, -1.5708f, ARGB(120, 160, 255));
    }
    return finish(im);
}

static PG_Tex paint_bin(bool yellow)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    if (yellow) pg_img_gradient_v(im, 0, 0, 64, 64, ARGB(255, 240, 90), ARGB(255, 150, 20));
    else        pg_img_gradient_v(im, 0, 0, 64, 64, ARGB(110, 160, 255), ARGB(30, 60, 190));
    for (int i = 0; i < 9; i++) pg_img_star(im, 8.0f + (float)((i * 23) % 50), 6.0f + (float)((i * 37) % 52), 3.2f, 1.4f, 5, -1.5708f,
                                            yellow ? ARGB(255, 255, 190) : ARGB(170, 205, 255));
    pg_img_noise(im, 8, 77);
    return finish(im);
}

static void medal(PG_Image *im, int cx, int cy)
{
    pg_img_disc(im, (float)cx, (float)cy, 20.0f, ARGB(250, 210, 80));
    pg_img_disc(im, (float)cx, (float)cy, 18.0f, ARGB(22, 26, 76));
}

static PG_Tex paint_pics(void)
{
    PG_Image *im = pg_img_new(128, 128, 0x00FFFFFFu);
    for (int i = 0; i < NBIN; i++) {
        int cx = (i % 3) * 42 + 21, cy = (i / 3) * 42 + 21;
        float fx = (float)cx, fy = (float)cy;
        medal(im, cx, cy);
        switch (i) {
        case 0: pg_img_star(im, fx, fy + 1, 15, 6.5f, 5, -1.5708f, ARGB(255, 214, 40)); break;                /* star */
        case 1: pg_img_disc(im, fx - 1, fy, 12.5f, ARGB(255, 240, 150)); pg_img_disc(im, fx + 6, fy - 3, 11, ARGB(22, 26, 76)); break;   /* moon */
        case 2:                                                                                                  /* fish */
            pg_img_disc(im, fx - 2, fy, 9, ARGB(255, 140, 40)); pg_img_disc(im, fx + 3, fy, 7, ARGB(255, 140, 40));
            pg_img_line(im, fx - 10, fy, fx - 15, fy - 7, 3.0f, ARGB(255, 110, 30)); pg_img_line(im, fx - 10, fy, fx - 15, fy + 7, 3.0f, ARGB(255, 110, 30));
            pg_img_disc(im, fx + 5, fy - 2, 1.8f, ARGB(255, 255, 255)); pg_img_disc(im, fx + 5.5f, fy - 2, 0.9f, ARGB(10, 10, 30)); break;
        case 3:                                                                                                  /* apple */
            pg_img_disc(im, fx - 4, fy + 2, 9, ARGB(230, 40, 40)); pg_img_disc(im, fx + 4, fy + 2, 9, ARGB(230, 40, 40));
            pg_img_line(im, fx, fy - 6, fx + 1, fy - 12, 2.0f, ARGB(120, 70, 30)); pg_img_disc(im, fx + 5, fy - 10, 4, ARGB(70, 200, 70)); break;
        case 4:                                                                                                  /* crown */
            pg_img_rect(im, cx - 12, cy + 2, 24, 8, ARGB(255, 205, 40));
            pg_img_line(im, fx - 12, fy + 3, fx - 12, fy - 9, 3.0f, ARGB(255, 205, 40)); pg_img_line(im, fx - 12, fy - 9, fx - 4, fy + 2, 3.0f, ARGB(255, 205, 40));
            pg_img_line(im, fx - 4, fy + 2, fx, fy - 12, 3.0f, ARGB(255, 205, 40)); pg_img_line(im, fx, fy - 12, fx + 4, fy + 2, 3.0f, ARGB(255, 205, 40));
            pg_img_line(im, fx + 4, fy + 2, fx + 12, fy - 9, 3.0f, ARGB(255, 205, 40)); pg_img_line(im, fx + 12, fy - 9, fx + 12, fy + 3, 3.0f, ARGB(255, 205, 40));
            pg_img_disc(im, fx, fy + 6, 2.0f, ARGB(230, 40, 60)); break;
        case 5:                                                                                                  /* sun */
            for (int r = 0; r < 8; r++) { float a = (float)r * 0.7854f; pg_img_line(im, fx + cosf(a) * 9, fy + sinf(a) * 9, fx + cosf(a) * 15, fy + sinf(a) * 15, 2.4f, ARGB(255, 170, 30)); }
            pg_img_disc(im, fx, fy, 8, ARGB(255, 214, 50)); break;
        case 6:                                                                                                  /* flower */
            for (int r = 0; r < 5; r++) { float a = (float)r * 1.2566f - 1.5708f; pg_img_disc(im, fx + cosf(a) * 8, fy + sinf(a) * 8, 5.5f, ARGB(255, 110, 190)); }
            pg_img_disc(im, fx, fy, 4.5f, ARGB(255, 220, 50)); break;
        case 7:                                                                                                  /* balloon */
            pg_img_disc(im, fx, fy - 3, 11, ARGB(70, 200, 255)); pg_img_disc(im, fx - 4, fy - 7, 3, ARGB(210, 245, 255));
            pg_img_line(im, fx, fy + 8, fx - 3, fy + 14, 1.5f, ARGB(240, 240, 240)); break;
        default:                                                                                                 /* gem */
            pg_img_line(im, fx - 12, fy - 3, fx - 6, fy - 11, 3.0f, ARGB(90, 240, 230)); pg_img_line(im, fx - 6, fy - 11, fx + 6, fy - 11, 3.0f, ARGB(90, 240, 230));
            pg_img_line(im, fx + 6, fy - 11, fx + 12, fy - 3, 3.0f, ARGB(90, 240, 230)); pg_img_line(im, fx - 12, fy - 3, fx, fy + 12, 3.0f, ARGB(60, 200, 240));
            pg_img_line(im, fx + 12, fy - 3, fx, fy + 12, 3.0f, ARGB(60, 200, 240)); pg_img_rect(im, cx - 9, cy - 8, 18, 6, ARGB(140, 250, 245));
            pg_img_rect(im, cx - 6, cy - 2, 12, 5, ARGB(70, 215, 240)); break;
        }
    }
    return finish(im);
}

static PG_Tex paint_arch(void)
{
    PG_Image *im = pg_img_new(128, 64, 0x00FFFFFFu);
    for (int x = 0; x < 128; x++) {
        float k = fabsf((float)x - 63.5f) / 64.0f;
        int top = 3 + (int)(24.0f * powf(k, 2.4f));
        pg_img_rect(im, x, top, 1, 64 - top, ARGB(24, 28, 100));
        pg_img_rect(im, x, top + 3, 1, 64 - top - 3, ARGB(250, 214, 40));
    }
    for (int i = 0; i < 26; i++) {
        float x = 8.0f + (float)((i * 29) % 112), y = 26.0f + (float)((i * 17) % 32);
        pg_img_star(im, x, y, 3.0f, 1.3f, 5, -1.5708f, ARGB(222, 170, 20));
    }
    pg_img_disc(im, 64, 36, 20, ARGB(24, 28, 100));
    pg_img_disc(im, 64, 36, 17, ARGB(214, 40, 56));
    pg_img_star(im, 64, 37, 15, 6.5f, 5, -1.5708f, ARGB(255, 226, 60));
    for (int s = 0; s < 2; s++) {
        float x = s ? 100.0f : 28.0f;
        pg_img_disc(im, x, 40, 13, ARGB(24, 28, 100)); pg_img_disc(im, x, 40, 11, ARGB(50, 100, 230));
        pg_img_star(im, x, 41, 9, 4, 5, -1.5708f, ARGB(255, 255, 255));
    }
    for (int x = 8; x < 124; x += 8) pg_img_disc(im, (float)x, 59.0f, 1.8f, ARGB(255, 250, 240));
    return finish(im);
}

static PG_Tex paint_bump(void)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    pg_img_gradient_v(im, 0, 0, 64, 32, ARGB(255, 90, 80), ARGB(180, 20, 40));
    pg_img_rect(im, 0, 20, 64, 3, ARGB(255, 215, 70));
    pg_img_rect(im, 0, 6, 64, 3, ARGB(255, 215, 70));
    for (int x = 4; x < 64; x += 8) pg_img_star(im, (float)x, 14.0f, 3, 1.4f, 5, -1.5708f, ARGB(255, 240, 150));
    return finish(im);
}

/* ------------------------------------------------------------------ init / shutdown */
static void build_layout(int kind);

static void init(void)
{
    g_sa = sinf(TILT); g_ca = cosf(TILT);
    t_board = paint_board();
    t_bin_y = paint_bin(true);
    t_bin_b = paint_bin(false);
    t_pics = paint_pics();
    t_arch = paint_arch();
    t_bump = paint_bump();
    { const float pr[] = { 2.8f, 0.0f, 2.8f, 3.7f, 0.0f, 6.5f }; g_peg_m = mw_mesh_lathe(pr, 3, 6, false, false); }
    { const float pr[] = { 0.80f, -0.32f, 1.0f, -0.12f, 1.0f, 0.12f, 0.80f, 0.32f }; g_puck12 = mw_mesh_lathe(pr, 4, 12, true, true); g_puck8 = mw_mesh_lathe(pr, 4, 8, true, true); }
    { const float pr[] = { 1.0f, 0.0f, 1.04f, 0.22f, 0.86f, 0.5f, 0.55f, 0.78f, 0.01f, 0.92f }; g_bump_m = mw_mesh_lathe(pr, 5, 14, true, false); }
    g_hub = pg_mesh_cylinder(4.2f, 3.5f, 8);
    g_paddle = pg_mesh_box(8.5f, 1.7f, 3.4f);
    g_box = pg_mesh_box(1.0f, 1.0f, 1.0f);
    memset(g_pk, 0, sizeof g_pk);
    memset(g_lamp, 0, sizeof g_lamp);
    memset(g_bin_glow, 0, sizeof g_bin_glow);
    memset(g_lamp_t, 0, sizeof g_lamp_t);
    for (int k = 0; k < NBIN; k++) for (int s = 0; s < 3; s++) g_bin_stack[k][s] = -1;
    g_round = 0; g_phase = PH_PLAY; g_dry = 0; g_nudge = false; g_lit_count = 0; g_prize_called = false;
    build_layout(g_round);
    for (int i = 0; i < g_np; i++) g_peg[i].sc = 1.0f;
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_peg_m, &g_puck12, &g_puck8, &g_bump_m, &g_hub, &g_paddle, &g_box };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ rounds */
static void build_layout(int round)
{
    g_kind = round % KIND_N;
    g_nw = g_kind == KIND_WHEELS ? 2 : 0;
    g_nbump = g_kind == KIND_BUMPERS ? 3 : 0;
    if (g_nw) {
        g_wh[0] = (Wheel){ -64.0f, 94.0f, 0.0f, 1.5f };
        g_wh[1] = (Wheel){ 64.0f, 94.0f, 0.8f, -1.5f };
    }
    if (g_nbump) {
        g_bp[0] = (Bump){ -66.0f, 86.0f, 0 };
        g_bp[1] = (Bump){ 0.0f, 108.0f, 0 };
        g_bp[2] = (Bump){ 66.0f, 86.0f, 0 };
    }
    g_np = 0;
    for (int r = 0; r < PEG_ROWS; r++) {
        bool A = (r % 2) == 0;
        int n = A ? NBIN + 1 : NBIN;
        float v = PEG_V0 + (float)r * PEG_DY;
        for (int j = 0; j < n; j++) {
            float u = A ? -HALFW + (float)j * BINW : -HALFW + BINW * 0.5f + (float)j * BINW;
            int ui = A ? 2 * j : 2 * j + 1;
            bool skip = false;
            if (g_kind == KIND_DIAMOND && r >= 1) {
                int a = (ui + r) % 8, b = ((ui - r) % 8 + 8) % 8;
                if (a == 0 || b == 0) skip = true;
                if (a == 4 && (r % 4) == 0) skip = true;
            }
            for (int w = 0; w < g_nw; w++) { float dx = u - g_wh[w].u, dy = v - g_wh[w].v; if (dx * dx + dy * dy < 25.0f * 25.0f) skip = true; }
            for (int b = 0; b < g_nbump; b++) { float dx = u - g_bp[b].u, dy = v - g_bp[b].v; if (dx * dx + dy * dy < 23.0f * 23.0f) skip = true; }
            if (skip || g_np >= MAXPEG) continue;
            g_peg[g_np] = (Peg){ u, v, 0.0f, 0.0f, (float)r * 0.07f + (float)j * 0.012f };
            g_np++;
        }
    }
}

static void lamps_clear(void)
{
    for (int k = 0; k < NBIN; k++) { g_lamp[k] = false; }
    g_lit_count = 0;
}

static PG_V3 board_center(void) { return bp(0, BH * 0.55f, 18.0f); }

/* ------------------------------------------------------------------ pucks */
static Puck *puck_alloc(void)
{
    for (int i = 0; i < MAXPUCK; i++) if (g_pk[i].st == PK_NONE) return &g_pk[i];
    for (int i = 0; i < MAXPUCK; i++) if (g_pk[i].st == PK_FADE) return &g_pk[i];
    return NULL;
}

static int count_fall(void) { int n = 0; for (int i = 0; i < MAXPUCK; i++) if (g_pk[i].st == PK_FALL) n++; return n; }

static void spawn_puck(float u, int color)
{
    Puck *p = puck_alloc();
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->st = PK_FALL; p->color = color & 3; p->u = clampf(u, -HALFW + 10, HALFW - 10); p->v = ENTRY_V; p->vu = pg_rand_range(-10, 10); p->vv = -70.0f; p->sc = 1.0f;
    p->bin = -1;
}

static void tick_snd(float vol)
{
    if (!g_active || g_snd_t > 0) return;
    g_snd_t = 0.045f;
    float f = pg_note_hz(pg_rand_int(5, 9));
    pg_tone(PG_WAVE_BELL, f, f * 0.96f, 42.0f, vol);
}

/* collide a puck with a circle at (qx,qy) of radius rad that moves with (svx,svy) */
static bool coll(Puck *p, float qx, float qy, float rad, float rest, float svx, float svy, float kick)
{
    float dx = p->u - qx, dy = p->v - qy, rr = PUCK_R + rad, d2 = dx * dx + dy * dy;
    if (d2 >= rr * rr) return false;
    float d = sqrtf(d2);
    if (d < 1e-4f) { dx = 0; dy = 1; d = 1; }
    float nx = dx / d, ny = dy / d;
    p->u = qx + nx * rr; p->v = qy + ny * rr;
    float vn = (p->vu - svx) * nx + (p->vv - svy) * ny;
    p->imp = 0;
    if (vn < 0) {
        float j = -(1.0f + rest) * vn;
        p->vu += nx * j; p->vv += ny * j;
        if (kick > 0 && -vn > 30.0f) { float km = fminf(kick, 0.3f * (-vn)); float k = pg_rand_range(-km, km); p->vu += -ny * k; p->vv += nx * k; }
        p->imp = -vn;
    }
    return true;
}

static void closest_seg(float px, float py, float ax, float ay, float bx, float by, float *qx, float *qy)
{
    float abx = bx - ax, aby = by - ay, l2 = abx * abx + aby * aby;
    float t = l2 > 1e-6f ? clampf(((px - ax) * abx + (py - ay) * aby) / l2, 0, 1) : 0;
    *qx = ax + abx * t; *qy = ay + aby * t;
}

static void land(Puck *p, int bin);

static void puck_substep(Puck *p, float dt)
{
    p->vv -= GB * dt;
    float drag = 1.0f - 0.30f * dt;
    p->vu *= drag; p->vv *= drag;
    if (g_nudge && p->v < PEG_V0 + 2.0f * PEG_DY + 10.0f && p->v > BIN_TOP + 4) {
        int best = -1; float bd = 1e9f;
        for (int k = 0; k < NBIN; k++) if (!g_lamp[k]) { float d = fabsf(bin_u(k) - p->u); if (d < bd) { bd = d; best = k; } }
        if (best >= 0) p->vu += clampf((bin_u(best) - p->u) * 9.0f, -300.0f, 300.0f) * dt;
    }
    p->u += p->vu * dt; p->v += p->vv * dt;
    if (p->u < -HALFW + PUCK_R) { p->u = -HALFW + PUCK_R; if (p->vu < 0) p->vu = -p->vu * 0.45f; }
    if (p->u > HALFW - PUCK_R)  { p->u = HALFW - PUCK_R;  if (p->vu > 0) p->vu = -p->vu * 0.45f; }
    if (!p->nopeg) {
        for (int i = 0; i < g_np; i++) {
            Peg *g = &g_peg[i];
            if (g->sc < 0.9f) continue;
            if (fabsf(g->v - p->v) > 12 || fabsf(g->u - p->u) > 12) continue;
            if (coll(p, g->u, g->v, PEG_R, 0.5f, 0, 0, 38.0f) && p->imp > 0) {
                g->glow = 1.0f;
                if (p->imp > 20.0f) tick_snd(clampf(p->imp / 600.0f, 0.04f, 0.10f));
            }
        }
        for (int w = 0; w < g_nw; w++) {
            Wheel *wh = &g_wh[w];
            if (fabsf(wh->u - p->u) > 30 || fabsf(wh->v - p->v) > 30) continue;
            for (int a = 0; a < 4; a++) {
                float ang = wh->ang + (float)a * 1.5708f;
                float tx = wh->u + cosf(ang) * 17.0f, ty = wh->v + sinf(ang) * 17.0f, qx, qy;
                closest_seg(p->u, p->v, wh->u, wh->v, tx, ty, &qx, &qy);
                float rx = qx - wh->u, ry = qy - wh->v;
                if (coll(p, qx, qy, 1.9f, 0.55f, -wh->om * ry * 1.25f, wh->om * rx * 1.25f, 8.0f) && p->imp > 20.0f) tick_snd(0.07f);
            }
            if (coll(p, wh->u, wh->v, 4.2f, 0.5f, 0, 0, 10.0f) && p->imp > 20.0f) tick_snd(0.07f);
        }
        for (int b = 0; b < g_nbump; b++) {
            Bump *bu = &g_bp[b];
            float dx = p->u - bu->u, dy = p->v - bu->v, rr = PUCK_R + 11.0f;
            if (dx * dx + dy * dy < rr * rr) {
                float d = sqrtf(dx * dx + dy * dy);
                if (d < 1e-4f) { dx = 0; dy = 1; d = 1; }
                float nx = dx / d, ny = dy / d;
                p->u = bu->u + nx * rr; p->v = bu->v + ny * rr;
                float sp = sqrtf(p->vu * p->vu + p->vv * p->vv);
                p->vu = nx * (150.0f + sp * 0.5f); p->vv = ny * (150.0f + sp * 0.5f);
                if (bu->hit < 0.5f) {
                    if (g_active) pg_sfx_boing(0.35f, pg_rand_range(0.9f, 1.3f));
                    mw_fx_ring(bp(bu->u, bu->v, 14), 22.0f, C(255, 200, 80));
                }
                bu->hit = 1.0f;
            }
        }
    }
    if (p->v < BIN_TOP + PUCK_R + 3.0f) {
        for (int j = 0; j <= NBIN; j++) {
            float ud = -HALFW + (float)j * BINW, qx, qy;
            closest_seg(p->u, p->v, ud, 0, ud, BIN_TOP, &qx, &qy);
            if (coll(p, qx, qy, 1.7f, 0.35f, 0, 0, 14.0f) && p->imp > 25.0f) tick_snd(0.06f);
        }
    }
    if (p->v < 2.0f + PUCK_R) { p->v = 2.0f + PUCK_R; if (p->vv < 0) p->vv = 0; }
    if (p->v < BIN_TOP - 3.0f) {
        int k = (int)floorf((p->u + HALFW) / BINW);
        land(p, (int)clampf((float)k, 0, NBIN - 1));
    }
}

static void light_lamp(int k)
{
    if (g_lamp[k]) return;
    g_lamp[k] = true; g_lamp_t[k] = 0; g_lit_count++;
    g_dry = 0; g_nudge = false;
}

static void land(Puck *p, int bin)
{
    if (g_phase != PH_PLAY) { p->st = PK_FADE; p->t = 0; return; }
    p->bin = bin;
    /* slot: a free one, else replace the oldest (it shrinks away) */
    int slot = -1;
    for (int s = 0; s < 3; s++) if (g_bin_stack[bin][s] < 0) { slot = s; break; }
    if (slot < 0) {
        int old = g_bin_stack[bin][0];
        if (old >= 0) { g_pk[old].st = PK_FADE; g_pk[old].t = 0; }
        g_bin_stack[bin][0] = g_bin_stack[bin][1]; g_bin_stack[bin][1] = g_bin_stack[bin][2]; g_bin_stack[bin][2] = -1;
        for (int s = 0; s < 3; s++) if (g_bin_stack[bin][s] >= 0) { Puck *q = &g_pk[g_bin_stack[bin][s]]; q->slot = s; q->su = q->u; q->sv = q->v; q->t = 0; if (q->st == PK_REST) q->st = PK_LAND; }
        for (int s = 0; s < 3; s++) if (g_bin_stack[bin][s] < 0) { slot = s; break; }
    }
    p->slot = slot; p->st = PK_LAND; p->t = 0; p->su = p->u; p->sv = p->v;
    g_bin_stack[bin][slot] = (int)(p - g_pk);
    g_bin_glow[bin] = 1.0f;
    PG_V3 at = bp(bin_u(bin), 30.0f, 14.0f);
    bool fresh = !g_lamp[bin];
    if (fresh) {
        light_lamp(bin);
        if (g_active) { pg_sfx_chime(bin, 0.5f); }
        mw_cheer(at);
    } else {
        if (g_active) pg_sfx_chime(bin, 0.22f);
        mw_fx_ring(at, 18.0f, C(255, 230, 120));
        g_dry++;
        if (g_dry >= 6) g_nudge = true;
    }
    if (g_kind == KIND_BONUS && fabsf(bin_u(bin) - g_marker) < BINW * 0.6f) {
        mw_fx_confetti(at, 30);
        mw_fx_stars(at, 12, C(255, 214, 80));
        int best = -1; float bd = 1e9f;
        for (int k = 0; k < NBIN; k++) if (!g_lamp[k]) { float d = fabsf(bin_u(k) - bin_u(bin)); if (d < bd) { bd = d; best = k; } }
        if (best >= 0) {
            light_lamp(best); g_bin_glow[best] = 1.0f;
            mw_cheer(bp(bin_u(best), 30.0f, 14.0f));
            if (g_active) pg_sfx_sparkle(0.35f);
        }
    }
}

/* ------------------------------------------------------------------ update */
static int nearest_unlit(float u)
{
    int best = -1; float bd = 1e9f;
    for (int k = 0; k < NBIN; k++) if (!g_lamp[k]) { float d = fabsf(bin_u(k) - u); if (d < bd) { bd = d; best = k; } }
    return best;
}

static void pop_bin(int k)
{
    for (int s = 0; s < 3; s++) {
        int i = g_bin_stack[k][s];
        if (i < 0) continue;
        Puck *p = &g_pk[i];
        p->u = bin_u(k) + SLOT_U[s]; p->v = SLOT_V[s];
        p->st = PK_POP; p->t = 0; p->vu = pg_rand_range(-45, 45); p->vv = pg_rand_range(250, 330);
        g_bin_stack[k][s] = -1;
    }
    mw_fx_puff(bp(bin_u(k), 18.0f, 16.0f), 24.0f, C(255, 235, 180));
    if (g_active) pg_sfx_pop(0.25f);
}

static void update(bool active)
{
    g_active = active;
    g_clock += PG_DT;
    if (g_snd_t > 0) g_snd_t -= PG_DT;
    g_idle_wave = fmodf(g_idle_wave + PG_DT * 0.12f, 1.0f);
    for (int w = 0; w < g_nw; w++) g_wh[w].ang += g_wh[w].om * PG_DT;
    for (int b = 0; b < g_nbump; b++) g_bp[b].hit = fmaxf(0, g_bp[b].hit - PG_DT * 3.0f);
    g_marker = sinf(g_clock * 0.55f) * (HALFW - BINW * 0.5f);
    for (int i = 0; i < g_np; i++) {
        Peg *g = &g_peg[i];
        g->glow = fmaxf(0, g->glow - PG_DT * 2.4f);
        if (g->delay > 0) g->delay -= PG_DT;
        else if (g->sc < 1.0f) g->sc = fminf(1.0f, g->sc + PG_DT * 4.0f);
    }
    for (int k = 0; k < NBIN; k++) { g_bin_glow[k] = fmaxf(0, g_bin_glow[k] - PG_DT * 1.2f); g_lamp_t[k] += PG_DT; }
    if (!active) return;

    /* pucks */
    const float dt = PG_DT / 4.0f;
    for (int i = 0; i < MAXPUCK; i++) {
        Puck *p = &g_pk[i];
        switch (p->st) {
        case PK_FALL:
            p->age += PG_DT;
            for (int s = 0; s < 4 && p->st == PK_FALL; s++) puck_substep(p, dt);
            if (p->st != PK_FALL) break;
            if (p->vu * p->vu + p->vv * p->vv < 64.0f && p->v > BIN_TOP + 2) {
                p->stuck += PG_DT;
                if (p->stuck > 0.45f) { p->vu += pg_rand_range(-70, 70); p->vv += 40.0f; p->stuck = 0; }
            } else p->stuck = 0;
            if (p->age > 14.0f) p->nopeg = true;
            break;
        case PK_LAND:
            p->t += PG_DT;
            if (p->t >= 0.2f) { p->st = PK_REST; p->t = 0; }
            break;
        case PK_POP:
            p->t += PG_DT; p->vv -= 560.0f * PG_DT; p->u += p->vu * PG_DT; p->v += p->vv * PG_DT;
            if (p->t > 0.55f) { p->st = PK_FADE; p->t = 0; }
            break;
        case PK_FADE:
            p->t += PG_DT;
            if (p->t > 0.35f) p->st = PK_NONE;
            break;
        default: break;
        }
    }

    /* rounds */
    g_phase_t += PG_DT;
    if (g_phase == PH_PLAY) {
        if (g_lit_count >= NBIN) {
            g_phase = PH_WIN; g_phase_t = 0; g_prize_called = false;
        }
    } else if (g_phase == PH_WIN) {
        if (!g_prize_called && g_phase_t > 0.5f) { mw_prize(board_center()); g_prize_called = true; g_phase_t = 0.5f; }
        else if (g_prize_called && g_phase_t > 1.0f && !mw_prize_busy()) { g_phase = PH_CLEAR; g_phase_t = 0; g_clear_i = 0; g_clear_t = 0; }
    } else if (g_phase == PH_CLEAR) {
        g_clear_t += PG_DT;
        if (g_clear_i < NBIN && g_clear_t >= 0.12f) {
            g_clear_t = 0;
            int k = g_clear_i++;
            g_lamp[k] = false;
            pop_bin(k);
            if (g_active) pg_sfx_chime(NBIN - 1 - k, 0.12f);
        }
        if (g_clear_i >= NBIN && g_phase_t > 0.12f * (float)NBIN + 0.9f) {
            lamps_clear();
            for (int i = 0; i < MAXPUCK; i++) if (g_pk[i].st == PK_FALL) { g_pk[i].st = PK_FADE; g_pk[i].t = 0; }
            g_round++;
            build_layout(g_round);
            g_phase = PH_BUILD; g_phase_t = 0; g_dry = 0; g_nudge = false;
            if (g_active) pg_sfx_whoosh(0.18f);
        }
    } else if (g_phase == PH_BUILD) {
        if (g_phase_t > 1.5f) g_phase = PH_PLAY;
    }

    /* failsafe: pucks that rest forever in a full set of lamps never matter; a wedged round re-racks by dropping the hint */
    if (g_phase == PH_PLAY && g_dry >= 14) g_dry = 6;
}

/* ------------------------------------------------------------------ throws */
static float entry_u(PG_V3 ro, PG_V3 rd)
{
    float t = (BZ0 - ro.z) / rd.z;
    return clampf(ro.x + rd.x * t, -HALFW + 12, HALFW - 12);
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.02f) return false;
    float u = entry_u(ro, rd);
    *hit = bp(u, ENTRY_V + 4.0f, 10.0f);
    return true;
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    if (!b->live || b->held) return;
    PG_V3 to = pg_v3_sub(b->aim, b->p);
    if (pg_v3_len(to) < 6.0f || pg_v3_dot(b->v, to) <= 0.0f) {
        if (count_fall() < MAXFALL) {
            spawn_puck(b->aim.x, b->color);
            if (g_active) pg_sfx_tap(0.2f);
        } else {
            mw_fx_puff(b->p, 14.0f, C(255, 255, 255));
        }
        b->live = false;
    }
}

static PG_V3 hint(void)
{
    int k = nearest_unlit(0.0f);
    if (k < 0) k = 4;
    return bp(bin_u(k), BH + 16.0f, 14.0f);
}

/* ------------------------------------------------------------------ drawing */
static void draw_puck(const Puck *p, bool hi)
{
    if (p->st == PK_NONE) return;
    float u = p->u, v = p->v, sc = p->sc, d = PUCK_D;
    if (p->st == PK_LAND) { float t = sstep(0, 0.2f, p->t); u = lerpf(p->su, bin_u(p->bin) + SLOT_U[p->slot], t); v = lerpf(p->sv, SLOT_V[p->slot], t); d = PUCK_D + 3.0f * p->slot; }
    else if (p->st == PK_REST) { u = bin_u(p->bin) + SLOT_U[p->slot]; v = SLOT_V[p->slot]; d = PUCK_D + 3.0f * p->slot; }
    else if (p->st == PK_POP) { sc = 1.0f - 0.4f * sstep(0.3f, 0.55f, p->t); }
    else if (p->st == PK_FADE) { sc = 1.0f - sstep(0, 0.35f, p->t); }
    if (sc < 0.03f) return;
    float rr = PUCK_VIS * sc;
    PG_M4 m = pg_m4_mul(bmat(u, v, d), pg_m4_mul(pg_m4_rot_x(1.5708f), pg_m4_scale(rr, rr, rr)));
    const uint8_t *c = PUCKC[p->color & 3];
    mw_mesh(hi ? g_puck12 : g_puck8, mw_tex(MW_TEX_RUBBER), &m, C(c[0], c[1], c[2]), 0);
    PG_V3 cc = bp(u - rr * 0.1f, v + rr * 0.15f, d + 3.0f);
    mw_shine(cc, rr * 0.9f, 0.55f);
    if (p->st == PK_FALL || p->st == PK_POP) {
        PG_V3 s = bp(u + 2.5f, v - 2.5f, 1.0f);
        mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), s, rr * 3.0f, rr * 3.0f, 0, pg_rgba(0, 0, 0, 120), 0);
    }
}

static PG_Color lerpc(const uint8_t *a, const uint8_t *b, float k, float br)
{
    return C((uint8_t)clampf((a[0] + (b[0] - a[0]) * k) * br, 0, 255), (uint8_t)clampf((a[1] + (b[1] - a[1]) * k) * br, 0, 255),
             (uint8_t)clampf((a[2] + (b[2] - a[2]) * k) * br, 0, 255));
}

static void draw_frame_and_bulbs(bool detail)
{
    const unsigned BG = PG3D_BG;
    PG_Color fc = C(52, 30, 92);
    PG_M4 m;
    float fh = 6.0f;
    /* four frame bars, in the board's own orientation */
    m = pg_m4_mul(bmat(0, BH + 6, 4), pg_m4_scale(FACE_HW + 12.0f, fh, 4.5f)); mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, fc, BG);
    m = pg_m4_mul(bmat(0, -6, 4), pg_m4_scale(FACE_HW + 12.0f, fh, 4.5f));     mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, fc, BG);
    m = pg_m4_mul(bmat(-FACE_HW - 6, BH * 0.5f, 4), pg_m4_scale(6.0f, BH * 0.5f + 0.5f, 4.5f)); mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, fc, BG);
    m = pg_m4_mul(bmat(FACE_HW + 6, BH * 0.5f, 4), pg_m4_scale(6.0f, BH * 0.5f + 0.5f, 4.5f));  mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, fc, BG);

    /* the bulb ring */
    const float hu = FACE_HW + 6.0f, v0 = -6.0f, v1 = BH + 6.0f;
    const float W = 2 * hu, H = v1 - v0, per = 2 * (W + H);
    int nb = detail ? 104 : 36;
    float sp = per / (float)nb;
    const uint8_t *ca = PAL[g_round & 3][0], *cb = PAL[g_round & 3][1];
    for (int i = 0; i < nb; i++) {
        float s = sp * ((float)i + 0.5f), u, v;
        if (s < W) { u = -hu + s; v = v0; }
        else if (s < W + H) { u = hu; v = v0 + (s - W); }
        else if (s < 2 * W + H) { u = hu - (s - W - H); v = v1; }
        else { u = -hu; v = v1 - (s - 2 * W - H); }
        float ph = (float)i / (float)nb * 6.2832f * 2.0f - g_clock * 2.0f;
        float k = 0.5f + 0.5f * sinf(ph);
        float br = 0.55f + 0.45f * sinf(ph * 0.5f + 1.0f);
        PG_Color c = lerpc(ca, cb, k, br);
        PG_V3 p = bp(u, v, 9.2f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.6f, 4.6f, 0, c, PG3D_UNLIT | PG3D_NOFOG);
        if (detail && (i & 1) == 0) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 13.0f, 13.0f, 0, pg_rgba(c.r, c.g, c.b, 90), PG3D_ADDITIVE);
    }
}

static void draw_board(bool active)
{
    const unsigned BG = PG3D_BG;
    PG_M4 m;
    /* plinth the board stands on, and a dark back panel */
    m = pg_m4_mul(pg_m4_translate(0, BY0 - 14.0f, BZ0 + 2.0f), pg_m4_scale(FACE_HW + 22.0f, 14.0f, 22.0f));
    mw_mesh(g_box, mw_tex(MW_TEX_WOOD_DARK), &m, C(150, 110, 110), BG);
    mw_shadow(0, 0.4f, BZ0 + 10.0f, 150.0f, 0.4f);
    /* the printed face */
    quadg(t_board, -FACE_HW, 0, FACE_HW, BH, 0.0f, 0, 1, 1, 0, 10, 6, C(255, 255, 255), BG);
    /* bins */
    for (int k = 0; k < NBIN; k++) {
        float u0 = -HALFW + (float)k * BINW + 0.8f, u1 = u0 + BINW - 1.6f;
        float gl = g_bin_glow[k];
        float hintp = (g_nudge && !g_lamp[k] && active) ? 0.5f + 0.5f * sinf(g_clock * 3.0f) : 0.0f;
        float br = 0.92f + 0.35f * fmaxf(gl, hintp * 0.8f);
        PG_Color tint = C((uint8_t)clampf(255 * br, 0, 255), (uint8_t)clampf(255 * br, 0, 255), (uint8_t)clampf(255 * br, 0, 255));
        quadg((k & 1) ? t_bin_b : t_bin_y, u0, -3.0f, u1, BIN_TOP + 1.0f, 1.0f, 0, 1, 1, 0, 1, 2, tint, BG | PG3D_UNLIT);
        float tu0 = (float)(k % 3) * 42.0f / 128.0f, tv0 = (float)(k / 3) * 42.0f / 128.0f;
        quadg(t_pics, (u0 + u1) * 0.5f - 11.0f, 7.0f, (u0 + u1) * 0.5f + 11.0f, 29.0f, 1.6f, tu0, tv0 + 42.0f / 128.0f, tu0 + 42.0f / 128.0f, tv0, 1, 1, C(255, 255, 255), BG | PG3D_UNLIT);
    }
    /* dividers */
    for (int j = 0; j <= NBIN; j++) {
        float u = -HALFW + (float)j * BINW;
        m = pg_m4_mul(bmat(u, BIN_TOP * 0.5f, 5.0f), pg_m4_scale(1.7f, BIN_TOP * 0.5f + 1.0f, 5.0f));
        mw_mesh(g_box, mw_tex(MW_TEX_PAINT), &m, C(70, 42, 120), BG);
    }
    /* bonus marker rides in the slots */
    /* arch above the frame (a painted title arch, no words) */
    quadg(t_arch, -112.0f, BH + 12.0f, 112.0f, BH + 40.0f, 3.0f, 0, 1, 1, 0, 8, 2, C(255, 255, 255), BG);
    draw_frame_and_bulbs(active);
}

static void draw_pegs(bool active)
{
    const unsigned BG = PG3D_BG;
    /* contact dots (soft shadows under every peg), then the pegs */
    for (int i = 0; i < g_np; i++) {
        const Peg *g = &g_peg[i];
        if (g->sc <= 0.02f) continue;
        mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), bp(g->u + 1.6f, g->v - 1.6f, 0.8f), 9.0f * g->sc, 9.0f * g->sc, 0, pg_rgba(0, 0, 0, 150), BG);
    }
    for (int i = 0; i < g_np; i++) {
        const Peg *g = &g_peg[i];
        if (g->sc <= 0.02f) continue;
        if (!active) { mw_sprite(pg3d_builtin(PG3D_TEX_DISC), bp(g->u, g->v, 3.0f), 5.6f, 5.6f, 0, C(225, 228, 240), BG | PG3D_UNLIT); continue; }
        PG_M4 m = pg_m4_mul(bmat(g->u, g->v, 0.0f), pg_m4_mul(pg_m4_rot_x(1.5708f), pg_m4_scale(g->sc, g->sc, g->sc)));
        mw_mesh(g_peg_m, mw_tex(MW_TEX_PAINT), &m, C(255, 255, 255), BG);
    }
}

static void draw_extras(bool active)
{
    const unsigned BG = PG3D_BG;
    PG_M4 m;
    if (!active) return;
    /* wheels */
    for (int w = 0; w < g_nw; w++) {
        const Wheel *wh = &g_wh[w];
        for (int a = 0; a < 4; a++) {
            float ang = wh->ang + (float)a * 1.5708f;
            m = pg_m4_mul(bmat(wh->u, wh->v, 5.0f), pg_m4_mul(pg_m4_rot_z(ang), pg_m4_translate(10.0f, 0, 0)));
            mw_mesh(g_paddle, mw_tex(MW_TEX_PAINT), &m, (a & 1) ? C(250, 200, 50) : C(60, 140, 255), BG);
        }
        m = pg_m4_mul(bmat(wh->u, wh->v, 5.0f), pg_m4_rot_x(1.5708f));
        mw_mesh(g_hub, mw_tex(MW_TEX_METAL), &m, C(230, 232, 245), BG);
    }
    /* bumpers */
    for (int b = 0; b < g_nbump; b++) {
        const Bump *bu = &g_bp[b];
        float s = 1.0f + 0.14f * bu->hit;
        m = pg_m4_mul(bmat(bu->u, bu->v, 0.0f), pg_m4_mul(pg_m4_rot_x(1.5708f), pg_m4_scale(11.0f * s, 11.0f * (1.0f - 0.2f * bu->hit) + 1.0f, 11.0f * s)));
        mw_mesh(g_bump_m, t_bump, &m, C(255, 255, 255), BG);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), bp(bu->u, bu->v, 12.0f), 34.0f, 34.0f, 0, pg_rgba(255, 190, 90, (uint8_t)(50 + 150 * bu->hit)), PG3D_ADDITIVE);
    }
    /* gold bonus marker */
    if (g_kind == KIND_BONUS) {
        PG_V3 p = bp(g_marker, 16.0f, 3.5f);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 34.0f, 34.0f, 0, pg_rgba(255, 200, 60, 120), PG3D_ADDITIVE);
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), p, 24.0f, 24.0f, g_clock * 0.5f, C(255, 220, 70), PG3D_UNLIT);
    }
    /* peg glows and the idle shimmer sweeping over the field */
    for (int i = 0; i < g_np; i++) {
        const Peg *g = &g_peg[i];
        float sh = fmaxf(0.0f, 1.0f - fabsf(g->v - lerpf(30.0f, 170.0f, g_idle_wave)) / 14.0f) * 0.35f;
        float a = fmaxf(g->glow, sh);
        if (a < 0.06f || g->sc < 0.9f) continue;
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), bp(g->u, g->v, 7.5f), 20.0f * (0.6f + 0.4f * a), 20.0f * (0.6f + 0.4f * a), 0, pg_rgba(255, 235, 150, (uint8_t)(255 * a)), PG3D_ADDITIVE);
    }
    /* lamps above the slots */
    for (int k = 0; k < NBIN; k++) {
        PG_V3 p = bp(bin_u(k), 36.0f, 2.5f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 11.5f, 11.5f, 0, C(30, 20, 50), PG3D_UNLIT);
        if (g_lamp[k]) {
            float pul = 1.0f + 0.25f * expf(-g_lamp_t[k] * 4.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), bp(bin_u(k), 36.0f, 3.0f), 9.0f * pul, 9.0f * pul, 0, C(255, 232, 110), PG3D_UNLIT);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), bp(bin_u(k), 36.0f, 4.0f), 30.0f, 30.0f, 0, pg_rgba(255, 220, 90, 150), PG3D_ADDITIVE);
        } else {
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), bp(bin_u(k), 36.0f, 3.0f), 8.0f, 8.0f, 0, C(96, 70, 110), PG3D_UNLIT);
            if (g_nudge) {
                float h = 0.5f + 0.5f * sinf(g_clock * 3.0f + (float)k);
                mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), bp(bin_u(k), 36.0f, 4.0f), 28.0f, 28.0f, 0, pg_rgba(255, 240, 160, (uint8_t)(40 + 110 * h)), PG3D_ADDITIVE);
            }
        }
        if (g_bin_glow[k] > 0.05f)
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), bp(bin_u(k), 16.0f, 9.0f), 44.0f, 44.0f, 0, pg_rgba(255, 240, 170, (uint8_t)(170 * g_bin_glow[k])), PG3D_ADDITIVE);
    }
    /* pucks */
    for (int i = 0; i < MAXPUCK; i++) draw_puck(&g_pk[i], g_pk[i].st == PK_FALL || g_pk[i].st == PK_POP);
}

static void draw(bool active)
{
    draw_board(active);
    draw_pegs(active);
    draw_extras(active);
}

static void enter(void) {}

const MwBooth mw_booth_plinko = {
    "plinko",
    { { 200, 36, 60, 255 }, { 250, 220, 80, 255 }, { 50, 30, 90, 255 }, { 120, 30, 50, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 136, 110 }, { 0, 146, -175 }, 50 }
};

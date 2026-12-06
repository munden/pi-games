/* booth_balloons.c - BALLOON POP.
 *
 * A big tilted harlequin board covered in glossy balloons on pegs.  A thrown ball pops what it touches: skin
 * shards, a puff, a limp scrap that drops from the peg, and the neighbours wobble.  Some balloons hide a surprise:
 *   - confetti balloons burst into paper,
 *   - the GOLD balloon pops its whole row in a quick chain (80 ms apart),
 *   - water balloons wobble like jelly and splash blue,
 *   - a slightly bigger balloon releases three little ones that float up and can be popped in the air,
 *   - on some rounds a long striped blimp balloon drifts across in front of the board (big star burst).
 * When the board is empty: prize, then new balloons inflate one after another in the next pattern and colours
 * (grid, pyramid, diagonals, heart, star, two-colour rows ...).  Untouched leftovers slip their strings after 40 s.
 *
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define MAXB     18
#define MAXFL     8
#define MAXSC    24
#define NSLOT    11
#define SC_B      0.90f                 /* model scale of a board balloon (profile is ~46 cm long, so ~41 cm here) */
#define KNOT     (25.0f * SC_B)         /* centre -> knot tip */
#define BOARD_Y  132.0f
#define BOARD_Z (-176.0f)
#define BOARD_TILT (-0.15f)             /* top leans away from the player */
#define INFL_T    0.45f
#define LOOSE_LIFE 2.8f
#define BLIMP_LIFE 16.0f

enum { K_NORMAL, K_CONFETTI, K_GOLD, K_WATER, K_TRIPLE };
enum { S_NONE, S_UP, S_LOOSE };
enum { P_PLAY, P_WIN, P_INFLATE };

typedef struct {
    int      state, kind, row, used;
    PG_V3    knot0, peg, p, kn;         /* rest knot, peg on the board, current centre, current knot tip */
    PG_V3    vel, off;                  /* loose: velocity and displacement from the peg */
    float    t, infl_t, big;
    float    ph1, ph2, ph3;
    float    wob, wobv, sw, swv;
    float    pop_in;                    /* > 0: chain pop countdown */
    float    sc, sx, sy, th;            /* inflate scale, squash factors, tilt (rad) */
    PG_Color col;
    bool     started;
} Bal;

typedef struct { bool live; PG_V3 p, v; float t, ph, sc; PG_Color col; } Fl;
typedef struct { bool live; PG_V3 p, v; float rx, rz, srx, srz, t; PG_Color col; } Scrap;
typedef struct { bool live; float t, wob, wobv; PG_V3 p; float sc, tilt; } Blimp;

static Bal   g_b[MAXB];
static int   g_nb;
static Fl    g_fl[MAXFL];
static Scrap g_sc[MAXSC];
static Blimp g_blimp;

static PG_Mesh *g_bal, *g_lo, *g_scrap, *g_blimp_m, *g_board, *g_beam_h, *g_beam_v, *g_shelf;
static PG_Mesh *g_tank, *g_barrel, *g_rod, *g_grip, *g_base, *g_coil;
static PG_Tex t_board, t_gold, t_bal, t_blimp, t_spr;

static float g_clock;
static bool  g_active;
static int   g_round, g_phase;
static float g_pt, g_since, g_blimp_at, g_win_hold;
static bool  g_blimp_due;
static PG_V3 g_last_pop;
static float g_pump;                    /* pump handle 0..1 */
static float g_pump_run;                /* seconds of pumping left */

/* ------------------------------------------------------------------ small helpers */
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
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static PG_M4 m_trs(PG_V3 p, float rz, float sx, float sy, float sz)
{
    return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_z(rz), pg_m4_scale(sx, sy, sz)));
}
static float board_z(float y) { return BOARD_Z + tanf(BOARD_TILT) * (y - BOARD_Y); }

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_board(void)               /* faded harlequin, gold piping, soft dark vignette baked in */
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float a = (float)(x + y) / 16.0f, b = (float)(x - y + 64) / 16.0f;
            float fa = a - floorf(a), fb = b - floorf(b);
            float e = fminf(fminf(fa, 1 - fa), fminf(fb, 1 - fb));
            int par = ((int)floorf(a) + (int)floorf(b)) & 1;
            float r = par ? 86 : 30, g = par ? 38 : 66, bl = par ? 116 : 134;
            float sh = 0.74f + 0.55f * e;
            r *= sh; g *= sh; bl *= sh;
            if (e < 0.075f) { float k = 0.75f + 0.25f * rn(x, y, 5); r = 186 * k; g = 136 * k; bl = 52 * k; }
            else if (e < 0.11f) { r *= 0.62f; g *= 0.62f; bl *= 0.62f; }
            float dx = ((float)x - 63.5f) / 64.0f, dy = ((float)y - 31.5f) / 32.0f;
            float vig = 1.0f - 0.55f * clampf(dx * dx * 0.55f + dy * dy * 0.75f, 0, 1.2f);
            float n = 0.93f + 0.14f * rn(x, y, 11);
            float fade = 0.16f;                                   /* faded paint */
            r = (r * (1 - fade) + 120 * fade) * vig * n;
            g = (g * (1 - fade) + 96 * fade) * vig * n;
            bl = (bl * (1 - fade) + 116 * fade) * vig * n;
            if (rn(x, y, 23) > 0.985f) { r += 26; g += 22; bl += 22; }   /* chipped paint */
            im->px[y * 128 + x] = px3(r, g, bl);
        }
    return finish(im);
}

static PG_Tex paint_gold(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float k = 0.66f + 0.26f * sinf(v * 14.0f + 1.6f * sinf(u * PG_TAU)) + 0.16f * sinf(v * 5.0f + u * 3.0f);
            float s = expf(-powf((u - 0.39f) / 0.06f, 2.0f)) * (0.35f + 0.65f * sstep(0.1f, 0.75f, v));
            float sp = rn(x, y, 3) > 0.97f ? 0.25f : 0.0f;
            float r = 236 * k + 255 * s * 0.8f + 60 * sp, g = 176 * k + 240 * s * 0.8f + 60 * sp, b = 52 * k + 170 * s * 0.8f + 40 * sp;
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_balloon(void)             /* v runs knot (0) -> top (1); u = 0.5 faces the player, light from the left */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float base = 214.0f * (0.90f + 0.10f * sstep(0.1f, 0.6f, v));
            float q1 = powf((u - 0.39f) / 0.06f, 2.0f) + powf((v - 0.70f) / 0.10f, 2.0f);
            float q2 = powf((u - 0.60f) / 0.045f, 2.0f) + powf((v - 0.42f) / 0.07f, 2.0f);
            float h = expf(-q1) + 0.45f * expf(-q2);
            float c = base + (255.0f - base) * clampf(h, 0, 1);
            float n = 0.99f + 0.02f * rn(x, y, 41);
            im->px[y * 64 + x] = px3(c * n, c * n, c * n);
        }
    return finish(im);
}

static PG_Tex paint_blimp(void)
{
    static const uint8_t band[4][3] = { { 230, 52, 62 }, { 255, 238, 196 }, { 52, 104, 226 }, { 255, 238, 196 } };
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            int bi = (int)(v * 12.0f) & 3;
            float s = expf(-powf((u - 0.39f) / 0.07f, 2.0f));
            float k = 0.86f + 0.14f * s;
            im->px[y * 64 + x] = px3(band[bi][0] * k, band[bi][1] * k, band[bi][2] * k);
        }
    return finish(im);
}

static PG_Tex paint_sprite(void)              /* a shaded balloon silhouette for the street view (tint it) */
{
    PG_Image *im = pg_img_new(32, 40, 0x00FFFFFFu);
    for (int y = 0; y < 40; y++)
        for (int x = 0; x < 32; x++) {
            float nx = ((float)x + 0.5f - 16.0f) / 14.5f, ny = ((float)y + 0.5f - 16.0f) / 15.8f;
            float d = sqrtf(nx * nx + ny * ny);
            float a = clampf((1.0f - d) * 7.0f, 0, 1);
            float shade = 0.62f + 0.38f * clampf(0.5f - nx * 0.45f - ny * 0.55f, 0, 1);
            float hl = expf(-(powf((nx + 0.40f) / 0.20f, 2.0f) + powf((ny + 0.42f) / 0.28f, 2.0f)));
            float c = clampf(shade * 232.0f + hl * 70.0f, 0, 255);
            if (ny > 0.78f) {                                      /* neck and knot */
                float w = 0.30f * (1.0f - (ny - 0.78f) / 1.0f) + 0.08f;
                if (fabsf(nx) < w && y < 37) { a = 1.0f; c = 190.0f; }
            }
            if (a > 0.0f) im->px[y * 32 + x] = PG_ARGB((uint32_t)(a * 255.0f), (uint32_t)c, (uint32_t)c, (uint32_t)c);
        }
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_board(void)
{
    const int NX = 10, NY = 6;
    const float HW = 140.0f, HH = 76.0f;
    PG_Mesh *m = pg_mesh_new((NX + 1) * (NY + 1), NX * NY * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= NY; j++)
        for (int i = 0; i <= NX; i++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = -HW + 2 * HW * (float)i / NX; v->y = HH - 2 * HH * (float)j / NY; v->z = 0;
            v->nx = 0; v->ny = 0; v->nz = 1;
            v->u = (float)i / NX; v->v = (float)j / NY;
            v->c = pg_rgb(255, 255, 255);
        }
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            int a = j * (NX + 1) + i, b = a + 1, c = a + NX + 1, d = c + 1;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static void start_round(int round, bool instant);

static void init(void)
{
    static const float prof[] = { 2.4f, -25.0f, 1.7f, -22.6f, 8.3f, -14.2f, 13.5f, -8.4f, 16.3f, -0.8f, 15.9f, 7.4f, 12.6f, 14.7f, 6.97f, 19.7f, 0.01f, 21.5f };
    static const float prof_lo[] = { 2.4f, -25.0f, 1.7f, -22.6f, 13.5f, -8.4f, 16.3f, -0.8f, 12.6f, 14.7f, 0.01f, 21.5f };
    static const float prof_sc[] = { 5.0f, 0.0f, 8.0f, 1.2f, 5.5f, 3.0f, 0.01f, 3.6f };
    static const float prof_bl[] = { 2.4f, -45.0f, 1.7f, -42.5f, 9.0f, -38.0f, 14.5f, -30.0f, 17.5f, -15.0f, 18.0f, 0.0f, 17.5f, 15.0f, 14.5f, 30.0f, 9.0f, 38.0f, 0.01f, 43.0f };
    g_bal = mw_mesh_lathe(prof, 9, 12, true, false);
    g_lo = mw_mesh_lathe(prof_lo, 6, 8, true, false);
    g_scrap = mw_mesh_lathe(prof_sc, 4, 6, true, false);
    g_blimp_m = mw_mesh_lathe(prof_bl, 10, 12, true, false);
    g_board = make_board();
    g_beam_h = pg_mesh_box(150.0f, 4.5f, 4.0f);
    g_beam_v = pg_mesh_box(4.5f, 76.0f, 4.0f);
    g_shelf = pg_mesh_bevel_box(152.0f, 3.2f, 14.0f, 1.2f);
    {
        static const float tank[] = { 6.5f, 0, 9.0f, 1.6f, 9.6f, 7, 9.6f, 38, 8.6f, 46, 6.0f, 51, 3.0f, 53.5f, 2.2f, 55, 2.9f, 58, 1.7f, 60 };
        g_tank = mw_mesh_lathe(tank, 10, 10, true, true);
    }
    g_barrel = pg_mesh_cylinder(4.2f, 22.0f, 10);
    g_rod = pg_mesh_cylinder(1.2f, 14.0f, 6);
    g_grip = pg_mesh_cylinder(2.0f, 9.0f, 8);
    g_base = pg_mesh_bevel_box(10.0f, 2.0f, 6.0f, 1.0f);
    g_coil = pg_mesh_torus(8.0f, 2.2f, 10, 5);
    t_board = paint_board(); t_gold = paint_gold(); t_bal = paint_balloon(); t_blimp = paint_blimp(); t_spr = paint_sprite();
    memset(g_b, 0, sizeof g_b); memset(g_fl, 0, sizeof g_fl); memset(g_sc, 0, sizeof g_sc); memset(&g_blimp, 0, sizeof g_blimp);
    g_nb = 0; g_clock = 0; g_round = 0; g_active = false;
    start_round(0, true);
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_bal, &g_lo, &g_scrap, &g_blimp_m, &g_board, &g_beam_h, &g_beam_v, &g_shelf, &g_tank, &g_barrel, &g_rod, &g_grip, &g_base, &g_coil };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ rounds */
/* top row first: row 3 (odd slots), row 2 (even), row 1 (odd), row 0 (even); slot x = -110 + 22 * slot */
static const char *const LAY[6][4] = {
    { "...........", "1.1.1.1.1.1", ".1.1.1.1.1.", "1.1.1.1.1.1" },    /* full grid, 17 */
    { ".....1.....", "....1.1....", "...1.1.1...", "1.1.1.1.1.1" },    /* pyramid on a base, 12 */
    { ".1...1...1.", "..1...1...1", "...1...1...", "1...1...1.." },    /* diagonals, 11 */
    { ".1.1...1.1.", "1.1.1.1.1.1", "...1.1.1...", "....1.1...." },    /* heart, 15 */
    { ".....1.....", "1.1.1.1.1.1", "...1.1.1...", "..1.....1.." },    /* star, 12 */
    { "...........", "1.1.1.1.1.1", ".1.1.1.1.1.", "1.1.1.1.1.1" },    /* two colour rows, 17 */
};
static const PG_Color PAL_RAINBOW[7] = { { 236, 40, 52, 255 }, { 44, 106, 240, 255 }, { 255, 206, 30, 255 }, { 52, 202, 92, 255 }, { 255, 132, 26, 255 }, { 156, 72, 226, 255 }, { 240, 52, 164, 255 } };
static const PG_Color PAL_WARM[5]    = { { 236, 40, 52, 255 }, { 255, 132, 26, 255 }, { 255, 206, 30, 255 }, { 240, 52, 164, 255 }, { 255, 90, 70, 255 } };
static const PG_Color PAL_COOL[5]    = { { 44, 106, 240, 255 }, { 40, 200, 232, 255 }, { 52, 202, 92, 255 }, { 156, 72, 226, 255 }, { 30, 180, 150, 255 } };
static const PG_Color PAL_HEART[4]   = { { 236, 40, 52, 255 }, { 255, 104, 150, 255 }, { 240, 52, 164, 255 }, { 214, 30, 92, 255 } };
static const PG_Color PAL_STAR[4]    = { { 255, 206, 30, 255 }, { 255, 132, 26, 255 }, { 255, 236, 110, 255 }, { 255, 160, 40, 255 } };
static const PG_Color PAL_STRIPE[3][2] = { { { 236, 40, 52, 255 }, { 255, 206, 30, 255 } }, { { 44, 106, 240, 255 }, { 255, 132, 26, 255 } }, { { 52, 202, 92, 255 }, { 240, 52, 164, 255 } } };

static PG_Color pick_col(int pat, int round, int slot, int row)
{
    int sh = round / 6;
    switch (pat) {
    case 0: return PAL_RAINBOW[(slot / 2 + row * 3 + sh) % 7];
    case 1: return PAL_WARM[(slot / 2 + row * 2 + sh) % 5];
    case 2: return PAL_COOL[(slot / 2 + row * 2 + sh) % 5];
    case 3: return PAL_HEART[(slot / 2 + row + sh) % 4];
    case 4: return PAL_STAR[(slot / 2 + row + sh) % 4];
    default: return PAL_STRIPE[sh % 3][row & 1];
    }
}

static void tone_squeak(int i)
{
    if (!g_active || (i & 1)) return;
    float f = pg_note_hz(5 + (i / 2) % 6);
    pg_tone(PG_WAVE_TRI, f * 0.82f, f * 1.05f, 110.0f, 0.12f);
}

static void start_round(int round, bool instant)
{
    int pat = round % 6;
    g_nb = 0;
    memset(g_b, 0, sizeof g_b);
    int dy = (pat == 0 || pat == 5) ? 22 : 0;
    for (int slot = 0; slot < NSLOT; slot++)
        for (int row = 0; row < 4; row++) {
            if (g_nb >= MAXB) break;
            if (LAY[pat][3 - row][slot] != '1') continue;
            Bal *b = &g_b[g_nb++];
            float hy = 98.0f + 31.0f * (float)row + (float)dy;
            float hx = -110.0f + 22.0f * (float)slot;
            float zb = board_z(hy - KNOT - 7.0f);
            b->used = 1; b->state = S_UP; b->kind = K_NORMAL; b->row = row; b->big = 1.0f;
            b->peg = pg_v3(hx, hy - KNOT - 7.0f, zb + 2.0f);
            b->knot0 = pg_v3(hx, hy - KNOT, board_z(hy) + 20.0f + 10.0f * (float)(row & 1));
            b->p = pg_v3(hx, hy, b->knot0.z);
            b->kn = b->knot0;
            b->col = pick_col(pat, round, slot, row);
            b->ph1 = (float)(hsh(slot, row, 7) & 1023) * 0.00614f; b->ph2 = (float)(hsh(slot, row, 8) & 1023) * 0.00614f; b->ph3 = (float)(hsh(slot, row, 9) & 1023) * 0.00614f;
            b->infl_t = instant ? INFL_T : -0.06f * (float)(g_nb - 1) - 0.05f;
            b->sc = instant ? 1.0f : 0.0f; b->sx = b->sy = 1.0f; b->started = instant;
        }
    /* surprises, spread over the balloons that are still plain */
    int want_conf = 2, want_water = 1 + (round & 1), want_gold = (round % 3 != 1) ? 1 : 0, want_triple = (round % 2 == 0 || round % 3 == 1) ? 1 : 0;
    if (g_nb < 9) { want_water = 1; want_conf = 1; }
    for (int pass = 0; pass < 4; pass++) {
        int k = pass == 0 ? K_GOLD : pass == 1 ? K_TRIPLE : pass == 2 ? K_WATER : K_CONFETTI;
        int n = pass == 0 ? want_gold : pass == 1 ? want_triple : pass == 2 ? want_water : want_conf;
        for (int tries = 0; n > 0 && tries < 80; tries++) {
            int i = pg_rand_int(0, g_nb - 1);
            if (g_b[i].kind != K_NORMAL) continue;
            if (k == K_GOLD) {                                   /* a row of at least three, so the chain is worth it */
                int cnt = 0;
                for (int j = 0; j < g_nb; j++) if (g_b[j].row == g_b[i].row) cnt++;
                if (cnt < 3) continue;
            }
            g_b[i].kind = k; n--;
            if (k == K_WATER) g_b[i].col = C(120, 200, 255);
            if (k == K_TRIPLE) g_b[i].big = 1.14f;
        }
    }
    g_phase = instant ? P_PLAY : P_INFLATE;
    g_pt = 0; g_since = 0; g_win_hold = 0;
    g_blimp_due = (round % 3 == 1); g_blimp_at = 7.0f;
    if (!instant) { g_pump_run = 0.06f * (float)g_nb + 0.9f; if (g_active) pg_sfx_whoosh(0.16f); }
}

static float round_ease(float t)            /* easeOutBack: quick, with a little overshoot */
{
    t = clampf(t, 0, 1);
    const float c1 = 2.2f, c3 = c1 + 1.0f;
    float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

/* ------------------------------------------------------------------ pops */
static void add_scrap(PG_V3 at, PG_Color c)
{
    for (int i = 0; i < MAXSC; i++) {
        if (g_sc[i].live) continue;
        Scrap *s = &g_sc[i];
        s->live = true; s->p = at; s->v = pg_v3(pg_rand_range(-10, 10), pg_rand_range(8, 24), pg_rand_range(-3, 12));
        s->rx = pg_rand_range(0, 6); s->rz = pg_rand_range(0, 6); s->srx = pg_rand_range(-5, 5); s->srz = pg_rand_range(-6, 6);
        s->t = 0; s->col = c;
        return;
    }
}

static void add_float(PG_V3 at, PG_V3 v, PG_Color c)
{
    for (int i = 0; i < MAXFL; i++) {
        if (g_fl[i].live) continue;
        g_fl[i] = (Fl){ true, at, v, 0, pg_rand_range(0, 6.2f), 0.3f, c };
        return;
    }
}

static void kick_neighbours(const Bal *from, float power)
{
    for (int j = 0; j < g_nb; j++) {
        Bal *o = &g_b[j];
        if (o == from || o->state == S_NONE) continue;
        PG_V3 d = pg_v3_sub(o->p, from->p);
        float l = sqrtf(d.x * d.x + d.y * d.y) + 0.01f;
        if (l > 78.0f) continue;
        float f = (1.0f - l / 78.0f) * power * (o->kind == K_WATER ? 1.5f : 1.0f);
        o->wobv += 6.5f * f;
        o->swv += (d.x / l) * 1.1f * f;
    }
    if (g_blimp.live) {                                           /* the big one rocks a little too */
        float l = fabsf(g_blimp.p.x - from->p.x) + fabsf(g_blimp.p.y - from->p.y);
        if (l < 120.0f) g_blimp.wobv += 3.5f * (1.0f - l / 120.0f);
    }
}

static void pop_bal(Bal *b)
{
    PG_V3 c = pg_v3(b->p.x, b->p.y + 2.5f * b->sy * b->sc, b->p.z);
    PG_Color col = b->kind == K_GOLD ? C(255, 214, 80) : b->col;
    b->state = S_NONE; b->pop_in = 0;
    add_scrap(b->kn, b->kind == K_GOLD ? C(236, 178, 62) : b->col);
    g_last_pop = c;
    g_since = 0;
    kick_neighbours(b, 1.0f);
    if (g_active) {
        pg_sfx_pop(0.5f);
        mw_fx_shards(c, 12, col);
        mw_fx_puff(c, 30.0f, C(255, 246, 236));
        mw_cheer(c);
        switch (b->kind) {
        case K_CONFETTI: mw_fx_confetti(c, 36); break;
        case K_WATER:
            mw_fx_shards(c, 22, C(110, 190, 255)); mw_fx_puff(c, 38.0f, C(170, 214, 255)); pg_sfx_squish(0.45f, 1.0f); break;
        case K_GOLD: mw_fx_stars(c, 16, C(255, 214, 80)); pg_sfx_sparkle(0.35f); break;
        case K_TRIPLE: mw_fx_stars(c, 6, C(255, 240, 160)); break;
        default: break;
        }
    }
    if (b->kind == K_TRIPLE) {
        static const float vx[3] = { -17.0f, 0.0f, 17.0f }, vy[3] = { 30.0f, 40.0f, 30.0f };
        for (int i = 0; i < 3; i++) add_float(c, pg_v3(vx[i], vy[i], 0), pick_col(g_round % 6, g_round + i * 2, i * 4, i));
    }
    if (b->kind == K_GOLD) {                                      /* the whole row, nearest first, 80 ms apart */
        for (int j = 0; j < g_nb; j++) {
            Bal *o = &g_b[j];
            if (o == b || o->row != b->row || o->state != S_UP || o->pop_in > 0) continue;
            int rank = 1;
            for (int k = 0; k < g_nb; k++) {
                Bal *q = &g_b[k];
                if (q == b || q->row != b->row || q->state != S_UP) continue;
                if (fabsf(q->knot0.x - b->knot0.x) < fabsf(o->knot0.x - b->knot0.x) - 0.01f) rank++;
            }
            o->pop_in = 0.08f * (float)rank;
        }
    }
}

static void pop_float(Fl *f)
{
    f->live = false;
    PG_V3 c = f->p;
    g_since = 0;
    if (g_active) {
        pg_sfx_pop(0.4f);
        mw_fx_shards(c, 8, f->col);
        mw_fx_puff(c, 20.0f, C(255, 246, 236));
        mw_fx_stars(c, 6, C(255, 226, 120));
        mw_cheer(c);
    }
    add_scrap(c, f->col);
}

static void pop_blimp(void)
{
    PG_V3 c = g_blimp.p;
    g_blimp.live = false;
    if (g_active) {
        pg_sfx_pop(0.6f);
        pg_sfx_sparkle(0.4f);
        mw_fx_shards(c, 26, C(230, 52, 62));
        mw_fx_shards(c, 16, C(52, 104, 226));
        mw_fx_puff(c, 60.0f, C(255, 246, 236));
        mw_fx_stars(c, 40, C(255, 214, 80));
        mw_fx_confetti(c, 40);
        mw_cheer(c);
        mw_cheer(pg_v3(c.x - 26, c.y + 6, c.z));
        mw_cheer(pg_v3(c.x + 26, c.y + 6, c.z));
    }
    for (int i = 0; i < 4; i++) add_scrap(pg_v3(c.x + (float)(i - 2) * 18.0f, c.y, c.z), i & 1 ? C(230, 52, 62) : C(52, 104, 226));
}

/* ------------------------------------------------------------------ simulation */
static void pose(Bal *b)
{
    float t = g_clock, s = b->sc;
    float jelly = b->kind == K_WATER ? 1.0f : 0.0f;
    float sq = clampf(b->wob, -1.4f, 1.4f);
    b->sy = 1.0f + 0.16f * sq - 0.06f * jelly;
    b->sx = 1.0f - 0.10f * sq + 0.06f * jelly;
    b->th = 0.05f * sinf(t * 0.8f + b->ph1) + b->sw + jelly * 0.03f * sinf(t * 2.1f + b->ph2);
    PG_V3 k = b->knot0;
    if (b->state == S_LOOSE) k = pg_v3_add(b->knot0, b->off);
    k.x += 1.4f * sinf(t * 0.9f + b->ph1);
    k.y += 2.0f * sinf(t * 1.3f + b->ph2);
    k.z += 1.0f * sinf(t * 0.7f + b->ph3);
    float d = KNOT * b->sy * s * b->big;
    b->kn = k;
    b->p = pg_v3(k.x - sinf(b->th) * d, k.y + cosf(b->th) * d, k.z);
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;

    int alive = 0, pending = 0, loose = 0;
    for (int i = 0; i < g_nb; i++) {
        Bal *b = &g_b[i];
        if (b->state == S_NONE) continue;
        if (b->infl_t < INFL_T) {
            b->infl_t += dt;
            if (b->infl_t >= 0 && !b->started) { b->started = true; tone_squeak(i); }
            b->sc = b->infl_t < 0 ? 0.0f : round_ease(b->infl_t / INFL_T);
            if (b->infl_t >= INFL_T) b->sc = 1.0f;
        }
        float kk = b->kind == K_WATER ? 70.0f : 150.0f, cc = b->kind == K_WATER ? 1.3f : 3.2f;
        b->wobv += (-kk * b->wob - cc * b->wobv) * dt; b->wob += b->wobv * dt;
        b->swv += (-34.0f * b->sw - 1.6f * b->swv) * dt; b->sw += b->swv * dt;
        if (b->state == S_LOOSE) {
            b->t += dt;
            if (b->t > 0) {
                b->vel.x += (6.0f * sinf(g_clock * 1.1f + b->ph1)) * dt;
                b->vel.y += (8.0f + 22.0f * b->t) * dt;
                b->off = pg_v3_add(b->off, pg_v3_scale(b->vel, dt));
            }
            if (b->t > LOOSE_LIFE) { b->state = S_NONE; continue; }
            float shrink = 1.0f - sstep(1.2f, LOOSE_LIFE, b->t);
            b->sc = b->infl_t >= INFL_T ? shrink : b->sc;
            loose++;
        } else {
            if (b->pop_in > 0) { pending++; b->pop_in -= dt; if (b->pop_in <= 0) { pose(b); pop_bal(b); continue; } }
            alive++;
        }
        pose(b);
    }

    /* floaters */
    for (int i = 0; i < MAXFL; i++) {
        Fl *f = &g_fl[i];
        if (!f->live) continue;
        f->t += dt;
        f->v.y += (30.0f - f->v.y) * 1.4f * dt;
        f->v.x += (-f->v.x) * 1.0f * dt + 8.0f * sinf(f->t * 1.7f + f->ph) * dt;
        f->p = pg_v3_add(f->p, pg_v3_scale(f->v, dt));
        f->sc = clampf(0.3f + f->t * 2.5f, 0.3f, 1.0f) * (1.0f - sstep(205.0f, 238.0f, f->p.y));
        if (f->sc < 0.08f || f->p.x < -150 || f->p.x > 150) f->live = false;
    }
    /* skin scraps */
    for (int i = 0; i < MAXSC; i++) {
        Scrap *s = &g_sc[i];
        if (!s->live) continue;
        s->t += dt;
        s->v.y += MW_GRAVITY * 0.5f * dt; s->v.x *= 0.99f;
        s->p = pg_v3_add(s->p, pg_v3_scale(s->v, dt));
        s->rx += s->srx * dt; s->rz += s->srz * dt;
        if (s->t > 1.4f || s->p.y < 60.0f) s->live = false;
    }
    /* the blimp */
    if (g_blimp.live) {
        Blimp *bl = &g_blimp;
        bl->t += dt;
        float u = bl->t / BLIMP_LIFE;
        bl->p = pg_v3(-98.0f + 196.0f * u, 150.0f + 7.0f * sinf(bl->t * 0.6f), -118.0f);
        bl->sc = clampf(bl->t / 1.4f, 0, 1) * clampf((BLIMP_LIFE - bl->t) / 1.4f, 0, 1);
        bl->tilt = 0.05f * sinf(bl->t * 0.7f) + 0.25f * bl->wob * 0.2f;
        bl->wobv += (-90.0f * bl->wob - 2.4f * bl->wobv) * dt; bl->wob += bl->wobv * dt;
        if (bl->t >= BLIMP_LIFE) bl->live = false;
    }

    /* the pump works while balloons are inflating, else it rests */
    if (g_pump_run > 0) { g_pump_run -= dt; g_pump = 0.5f + 0.5f * sinf(g_clock * 17.0f); }
    else g_pump += (0.0f - g_pump) * 3.0f * dt;

    if (!active) return;

    switch (g_phase) {
    case P_INFLATE:
        g_pt += dt;
        if (g_pt > 0.06f * (float)g_nb + INFL_T + 0.1f) { g_phase = P_PLAY; g_since = 0; }
        break;
    case P_PLAY:
        g_since += dt;
        if (g_since > 40.0f && alive > 0 && alive <= 5) {          /* a few leftovers slip their strings and float away */
            int n = 0;
            for (int i = 0; i < g_nb; i++) {
                Bal *b = &g_b[i];
                if (b->state != S_UP || b->pop_in > 0) continue;
                b->state = S_LOOSE; b->t = -0.35f * (float)n++; b->vel = pg_v3(0, 0, 0); b->off = pg_v3(0, 0, 0);
            }
            g_since = 0;
        }
        if (g_blimp_due && !g_blimp.live) {
            g_blimp_at -= dt;
            if (g_blimp_at <= 0) { memset(&g_blimp, 0, sizeof g_blimp); g_blimp.live = true; g_blimp_due = false; g_blimp.p = pg_v3(-98, 150, -118); }
        }
        if (alive == 0 && pending == 0 && loose == 0 && g_nb > 0) {
            g_phase = P_WIN; g_win_hold = 0;
            mw_prize(g_last_pop.y > 0 ? g_last_pop : pg_v3(0, 140, -150));
        }
        break;
    case P_WIN:
        g_win_hold += dt;
        if (g_win_hold > 1.2f && ((!mw_prize_busy() && loose == 0) || g_win_hold > 8.0f)) { g_round++; start_round(g_round, false); }
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ ball collision and aiming */
static bool bal_touchable(const Bal *b) { return (b->state == S_UP || b->state == S_LOOSE) && b->sc > 0.55f; }

static bool bal_touch(const Bal *b, const MwBall *ball)
{
    float s = b->sc * b->big;
    float br = ball->r * 0.85f;
    float dx = ball->p.x - b->p.x, dy = ball->p.y - (b->p.y + 2.5f * b->sy * s), dz = ball->p.z - b->p.z;
    float rx = 16.3f * SC_B * b->sx * s + br, ry = 19.0f * SC_B * b->sy * s + br;
    float q = (dx * dx + dz * dz) / (rx * rx) + dy * dy / (ry * ry);
    return q < 1.0f;
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    intptr_t st = (intptr_t)b->user;                 /* 0 fresh, > 0 grace substeps after the first pop, -1 spent */
    if (st < 0) return;
    bool popped = false;
    for (int i = 0; i < g_nb; i++) {
        Bal *a = &g_b[i];
        if (!bal_touchable(a)) continue;
        if (a->pop_in > 0) continue;
        if (bal_touch(a, b)) { pop_bal(a); popped = true; }
        else if (st == 0) {                          /* a ball flying past makes it shiver */
            float dx = b->p.x - a->p.x, dy = b->p.y - a->p.y, dz = b->p.z - a->p.z;
            if (dx * dx + dy * dy < 30.0f * 30.0f && fabsf(dz) < 26.0f) a->wobv += 1.2f;
        }
    }
    for (int i = 0; i < MAXFL; i++) {
        Fl *f = &g_fl[i];
        if (!f->live || f->sc < 0.5f) continue;
        PG_V3 d = pg_v3_sub(b->p, f->p);
        float r = 12.5f * f->sc + b->r * 0.85f;
        if (pg_v3_dot(d, d) < r * r) { pop_float(f); popped = true; }
    }
    if (g_blimp.live && g_blimp.sc > 0.6f) {
        float s = g_blimp.sc;
        PG_V3 d = pg_v3_sub(b->p, g_blimp.p);
        float rx = 43.0f * s + b->r * 0.85f, ry = 18.0f * s + b->r * 0.85f;
        if ((d.x * d.x) / (rx * rx) + (d.y * d.y + d.z * d.z) / (ry * ry) < 1.0f) { pop_blimp(); popped = true; }
    }
    if (popped) {                                    /* the ball gives up its speed and drops: it never comes back at the child */
        b->v = pg_v3(b->v.x * 0.10f, fminf(b->v.y * 0.10f, -8.0f), b->v.z * 0.06f);
        b->hits++;
        if (st == 0) st = 7;
    }
    if (st > 0) { st--; if (st == 0) st = -1; }
    b->user = (void *)st;
}

typedef struct { PG_V3 c; float R; float Rs; } Tgt;

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    Tgt tg[MAXB + MAXFL + 3];
    int n = 0;
    for (int i = 0; i < g_nb; i++) {
        const Bal *b = &g_b[i];
        if (!bal_touchable(b) || b->pop_in > 0) continue;
        float s = b->sc * b->big;
        tg[n++] = (Tgt){ pg_v3(b->p.x, b->p.y + 2.5f * s, b->p.z), 16.5f * s, 15.5f * s };
    }
    for (int i = 0; i < MAXFL; i++) {
        const Fl *f = &g_fl[i];
        if (!f->live || f->sc < 0.5f) continue;
        tg[n++] = (Tgt){ f->p, 12.5f * f->sc, 11.5f * f->sc };
    }
    if (g_blimp.live && g_blimp.sc > 0.6f)
        for (int k = -1; k <= 1; k++)
            tg[n++] = (Tgt){ pg_v3(g_blimp.p.x + 28.0f * (float)k * g_blimp.sc, g_blimp.p.y, g_blimp.p.z), 19.0f * g_blimp.sc, 17.0f * g_blimp.sc };
    int best = -1;
    float best_score = 1e30f;
    PG_V3 best_d = pg_v3(0, 0, 0);
    for (int i = 0; i < n; i++) {
        PG_V3 oc = pg_v3_sub(tg[i].c, ro);
        float tc = pg_v3_dot(oc, rd);
        if (tc < 20.0f) continue;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, tc));
        PG_V3 d = pg_v3_sub(q, tg[i].c);
        float dist = pg_v3_len(d);
        if (dist > 1.45f * tg[i].R) continue;
        float score = dist <= tg[i].R * 0.95f ? tc : 1e6f + dist / tg[i].R;      /* really inside: the nearest wins; else the closest */
        if (score < best_score) { best_score = score; best = i; best_d = d; }
    }
    if (best < 0) return false;
    float l = pg_v3_len(best_d), lim = 0.72f * tg[best].Rs;
    if (l > lim) best_d = pg_v3_scale(best_d, lim / l);
    float l2 = pg_v3_dot(best_d, best_d);
    float hz = sqrtf(fmaxf(tg[best].Rs * tg[best].Rs - l2, 4.0f));
    *hit = pg_v3_sub(pg_v3_add(tg[best].c, best_d), pg_v3_scale(rd, hz));
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < g_nb; i++) {
        const Bal *b = &g_b[i];
        if (!bal_touchable(b) || b->state != S_UP) continue;
        float d = b->p.x * b->p.x + (b->p.y - 140.0f) * (b->p.y - 140.0f);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return pg_v3(0, 140, -150);
    return pg_v3(g_b[best].p.x, g_b[best].p.y + 3.0f, g_b[best].p.z + 12.0f);
}

/* ------------------------------------------------------------------ drawing */
static void string3(PG_V3 a, PG_V3 b, float w, PG_Color c)
{
    PG_V3 dir = pg_v3_sub(b, a);
    PG_V3 side = pg_v3_cross(dir, pg_v3(0, 0, 1));
    float l = pg_v3_len(side);
    if (l < 1e-3f) return;
    side = pg_v3_scale(side, w * 0.5f / l);
    PG_Vertex v[4];
    PG_V3 pt[4] = { pg_v3_sub(a, side), pg_v3_add(a, side), pg_v3_add(b, side), pg_v3_sub(b, side) };
    for (int i = 0; i < 4; i++) { v[i].x = pt[i].x; v[i].y = pt[i].y; v[i].z = pt[i].z; v[i].nx = 0; v[i].ny = 0; v[i].nz = 1; v[i].u = 0.5f; v[i].v = 0.5f; v[i].c = c; }
    unsigned fl = PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    mw_tri(pg3d_white(), &v[0], &v[1], &v[2], fl);
    mw_tri(pg3d_white(), &v[0], &v[2], &v[3], fl);
}

static void draw_bal(const Bal *b)
{
    float s = b->sc;
    if (b->state == S_NONE || s <= 0.02f) return;
    float S = s * b->big * SC_B;
    PG_M4 m = m_trs(b->p, b->th, S * b->sx, S * b->sy, S * b->sx);
    bool gold = b->kind == K_GOLD;
    mw_mesh(g_bal, gold ? t_gold : t_bal, &m, gold ? pg_rgb(255, 255, 255) : b->col, 0);
    PG_V3 c = pg_v3(b->p.x, b->p.y + 3.0f * S, b->p.z);
    mw_shine(c, 15.0f * S * (b->sx + 0.0f), gold ? 0.55f : b->kind == K_WATER ? 0.95f : 0.7f);
    if (gold) {                                                 /* slow sparkles: never a flicker */
        for (int k = 0; k < 3; k++) {
            float ph = g_clock * 2.0f + (float)k * 2.1f + b->ph1;
            float a = 0.35f + 0.65f * (0.5f + 0.5f * sinf(ph));
            PG_V3 sp = pg_v3(c.x + (k == 0 ? -9.0f : k == 1 ? 10.0f : 2.0f) * S, c.y + (k == 0 ? 10.0f : k == 1 ? 3.0f : -11.0f) * S, c.z + 14.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), sp, 9.0f * a + 3.0f, 9.0f * a + 3.0f, g_clock * 0.4f + (float)k, pg_rgba(255, 240, 170, (uint8_t)(230 * a)), PG3D_ADDITIVE);
        }
    }
    if (b->state == S_UP && s > 0.3f) string3(b->kn, pg_v3(b->peg.x, b->peg.y, b->peg.z), 0.9f, C(236, 226, 196));
}

static void draw_board(void)
{
    PG_M4 mb = pg_m4_mul(pg_m4_translate(0, BOARD_Y, BOARD_Z), pg_m4_rot_x(BOARD_TILT));
    mw_mesh(g_board, t_board, &mb, pg_rgb(255, 255, 255), PG3D_BG);
    PG_M4 m;
    m = pg_m4_mul(mb, pg_m4_translate(0, 80.5f, 2));  mw_mesh(g_beam_h, mw_tex(MW_TEX_PAINT), &m, C(236, 178, 62), PG3D_BG);
    m = pg_m4_mul(mb, pg_m4_translate(0, -80.5f, 2)); mw_mesh(g_beam_h, mw_tex(MW_TEX_PAINT), &m, C(236, 178, 62), PG3D_BG);
    m = pg_m4_mul(mb, pg_m4_translate(-145.0f, 0, 2)); mw_mesh(g_beam_v, mw_tex(MW_TEX_PAINT), &m, C(236, 178, 62), PG3D_BG);
    m = pg_m4_mul(mb, pg_m4_translate(145.0f, 0, 2));  mw_mesh(g_beam_v, mw_tex(MW_TEX_PAINT), &m, C(236, 178, 62), PG3D_BG);
}

static void draw_bulbs(float t, bool detail)
{
    PG_M4 mb = pg_m4_mul(pg_m4_translate(0, BOARD_Y, BOARD_Z), pg_m4_rot_x(BOARD_TILT));
    int n = 0;
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 11; i++) {
            PG_V3 p = pg_m4_apply(&mb, pg_v3(-132.0f + 26.4f * (float)i, side ? 80.5f : -80.5f, 7.0f));
            float k = 0.78f + 0.22f * sinf(t * 1.6f + (float)(n++) * 0.55f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 5.0f, 5.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(214 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT);
            if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 16.0f, 16.0f, 0, pg_rgba(255, 200, 100, (uint8_t)(120 * k)), PG3D_ADDITIVE);
        }
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 4; i++) {
            PG_V3 p = pg_m4_apply(&mb, pg_v3(side ? 145.0f : -145.0f, -52.0f + 34.7f * (float)i, 7.0f));
            float k = 0.78f + 0.22f * sinf(t * 1.6f + (float)(n++) * 0.55f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 5.0f, 5.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(214 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT);
            if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 16.0f, 16.0f, 0, pg_rgba(255, 200, 100, (uint8_t)(120 * k)), PG3D_ADDITIVE);
        }
}

static void draw_props(bool detail)
{
    const float SH = 70.0f;                                      /* shelf top */
    PG_M4 m = pg_m4_translate(0, SH - 3.2f, -136.0f);
    mw_mesh(g_shelf, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 230, 210), 0);
    /* helium bottle, left, with spare balloons tied to its valve */
    PG_V3 tp = pg_v3(-146.0f, SH, -134.0f);
    m = pg_m4_translate(tp.x, tp.y, tp.z);
    mw_mesh(g_tank, mw_tex(MW_TEX_METAL), &m, C(70, 120, 220), 0);
    mw_shadow(tp.x, SH + 0.3f, tp.z, 13.0f, 0.55f);
    PG_V3 valve = pg_v3(tp.x, SH + 60.0f, tp.z);
    static const PG_Color sp[3] = { { 236, 40, 52, 255 }, { 255, 206, 30, 255 }, { 156, 72, 226, 255 } };
    static const float dxs[3] = { -10.0f, 4.0f, 14.0f }, hs[3] = { 30.0f, 38.0f, 28.0f };
    for (int i = 0; i < 3; i++) {
        float th = 0.10f * sinf(g_clock * 0.9f + (float)i * 1.7f) + 0.04f * (float)(i - 1);
        float S = 0.60f;
        PG_V3 k = pg_v3(valve.x + dxs[i] * 0.45f + 1.5f * sinf(g_clock * 1.1f + (float)i), valve.y + hs[i] - 25.0f * S + 1.5f * sinf(g_clock * 1.3f + (float)i * 2.0f), valve.z + 3.0f * (float)i);
        PG_V3 c = pg_v3(k.x - sinf(th) * 25.0f * S, k.y + cosf(th) * 25.0f * S, k.z);
        PG_M4 bm = m_trs(c, th, S, S, S);
        mw_mesh(g_lo, t_bal, &bm, sp[i], 0);
        mw_shine(pg_v3(c.x, c.y + 2.0f, c.z), 9.0f, 0.6f);
        string3(valve, k, 0.7f, C(236, 226, 196));
    }
    /* hand pump, right: the handle works while balloons inflate */
    PG_V3 pp = pg_v3(148.0f, SH, -132.0f);
    m = pg_m4_translate(pp.x, pp.y + 2.0f, pp.z);
    mw_mesh(g_base, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 230, 210), 0);
    mw_shadow(pp.x, SH + 0.3f, pp.z, 14.0f, 0.5f);
    m = pg_m4_translate(pp.x, pp.y + 26.0f, pp.z);
    mw_mesh(g_barrel, mw_tex(MW_TEX_METAL), &m, C(200, 60, 60), 0);
    float hy = pp.y + 52.0f + 18.0f * g_pump;
    m = pg_m4_translate(pp.x, hy - 10.0f, pp.z);
    mw_mesh(g_rod, mw_tex(MW_TEX_METAL), &m, C(230, 230, 240), 0);
    m = pg_m4_mul(pg_m4_translate(pp.x, hy + 4.0f, pp.z), pg_m4_rot_z(PG_PI * 0.5f));
    mw_mesh(g_grip, mw_tex(MW_TEX_WOOD), &m, C(255, 220, 190), 0);
    /* a coil of string and a second one on top of it */
    m = pg_m4_translate(112.0f, SH + 2.4f, -138.0f);
    mw_mesh(g_coil, mw_tex(MW_TEX_ROPE), &m, C(255, 235, 200), 0);
    if (detail) { m = pg_m4_translate(114.0f, SH + 6.4f, -138.0f); mw_mesh(g_coil, mw_tex(MW_TEX_ROPE), &m, C(255, 235, 200), 0); }
    mw_shadow(112.0f, SH + 0.3f, -138.0f, 12.0f, 0.4f);
}

static void draw(bool active)
{
    float t = g_clock;
    draw_board();
    draw_bulbs(t, active);
    draw_props(active);
    if (!active) {                                   /* the street version: flat shaded sprites, still */
        for (int i = 0; i < g_nb; i++) {
            const Bal *b = &g_b[i];
            if (b->state != S_UP || b->sc < 0.1f) continue;
            PG_Color c = b->kind == K_GOLD ? C(255, 214, 90) : b->col;
            mw_sprite(t_spr, pg_v3(b->p.x, b->p.y + 1.0f, b->p.z), 32.0f * b->sc, 40.0f * b->sc, 0, c, 0);
        }
        return;
    }
    for (int i = 0; i < g_nb; i++) {
        const Bal *b = &g_b[i];
        if (b->used) mw_sprite(pg3d_builtin(PG3D_TEX_DISC), b->peg, 3.6f, 3.6f, 0, C(222, 170, 72), PG3D_UNLIT);
    }
    for (int i = 0; i < g_nb; i++) draw_bal(&g_b[i]);
    for (int i = 0; i < MAXSC; i++) {
        const Scrap *s = &g_sc[i];
        if (!s->live) continue;
        float k = 1.5f * (1.0f - s->t / 1.4f);
        PG_M4 m = pg_m4_mul(pg_m4_translate(s->p.x, s->p.y, s->p.z), pg_m4_mul(pg_m4_rot_x(s->rx), pg_m4_mul(pg_m4_rot_z(s->rz), pg_m4_scale(k, k, k))));
        mw_mesh(g_scrap, t_bal, &m, s->col, PG3D_TWOSIDED);
    }
    for (int i = 0; i < MAXFL; i++) {
        const Fl *f = &g_fl[i];
        if (!f->live) continue;
        float th = 0.12f * sinf(f->t * 2.2f + f->ph);
        float S = 0.78f * f->sc;
        PG_V3 c = pg_v3(f->p.x, f->p.y, f->p.z);
        PG_M4 m = m_trs(c, th, S, S, S);
        mw_mesh(g_lo, t_bal, &m, f->col, 0);
        mw_shine(pg_v3(c.x, c.y + 2.0f * S, c.z), 12.5f * S, 0.7f);
        string3(pg_v3(c.x - sinf(th) * -25.0f * S, c.y - 25.0f * S, c.z), pg_v3(c.x + 1.5f * sinf(f->t * 3.0f), c.y - 25.0f * S - 11.0f, c.z), 0.6f, C(236, 226, 196));
    }
    if (g_blimp.live && g_blimp.sc > 0.02f) {
        const Blimp *bl = &g_blimp;
        float S = bl->sc;
        float q = clampf(bl->wob, -1.4f, 1.4f);
        PG_M4 m = m_trs(bl->p, -PG_PI * 0.5f + bl->tilt, S * (1.0f - 0.08f * q), S * (1.0f + 0.10f * q), S * (1.0f - 0.08f * q));
        mw_mesh(g_blimp_m, t_blimp, &m, pg_rgb(255, 255, 255), 0);
        mw_shine(pg_v3(bl->p.x - 22.0f * S, bl->p.y + 4.0f * S, bl->p.z), 18.0f * S, 0.55f);
        mw_shine(pg_v3(bl->p.x + 20.0f * S, bl->p.y + 4.0f * S, bl->p.z), 18.0f * S, 0.45f);
    }
}

static void enter(void) {}

const MwBooth mw_booth_balloons = {
    "balloons",
    { { 34, 92, 206, 255 }, { 252, 204, 52, 255 }, { 132, 86, 178, 255 }, { 36, 74, 156, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }          /* the default play view */
};

/* booth_hoops.c - HOOP SHOTS (carnival basketball).
 *
 * A rental basketball unit standing in the booth: a black padded case with a yellow backboard (red target square,
 * black speed-wings, stars), a big orange rim leaning toward the player so the opening can be seen, a white string
 * net that swishes, a dark quilted ball-return ramp with a yellow chevron guide, a yellow painted front band, side
 * cages of wire netting and a marquee with six basketball lamps.
 *
 * Every throw that passes near a hoop is a basket: the core ball is taken over (held) and flies a lazy lob of about
 * 0.8 s that peaks above the rim.  Where the throw was aimed decides the flavour:
 *   - dead centre: a clean SWISH (the net bulges and swings, a soft noise swish)
 *   - a little off: bounces off the backboard and drops in (BANK), or rolls once round the rim and drops in
 *   - a wide near miss: sometimes rolls round the rim and spins OUT (a funny boing, never a sad sound)
 * Made balls drop through the net, land on the ramp and roll back toward the counter, where they sink out of sight.
 * Throws that hit nothing near a hoop fly on the core's way and bounce off the board, rim, pad and cages.
 *
 * Rounds (six lamps along the marquee; each basket lights one; all lit = prize, a sweep, a new round):
 *   1 one fixed hoop, 2 a hoop that slides left and right, 3 two hoops (one high, one low),
 *   4 a hoop that moves toward and away from the player, 5 three small hoops with red, blue and green rims
 *   (each colour must score once, lamps light in pairs); then the cycle repeats with other rim colours and
 *   slightly livelier motion.  Three baskets in a row = HOT STREAK: the net glows and the next balls carry a flame
 *   trail.  If nothing was scored for 30 s the make zone and the rims grow a little.
 *
 * Sorting: boards, ramp, walls and shadows are PG3D_BG in back-to-front order; rim, net, balls are sorted per
 * triangle (the sorter works per triangle, so a ball inside the net sorts correctly against the net strands).
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define MAXH     3
#define NSEG    12
#define NRNG     5
#define NLAMP    6
#define NPEND    8
#define TILT     0.52f                   /* the rim opens up and toward the player by this angle */
#define VIS      1.70f                   /* thrown balls are drawn this much bigger than the core radius (a real ball vs a big hoop) */
#define RAMP_Z0 (-72.0f)                 /* front end of the ramp (the return slot) */
#define RAMP_Z1 (-262.0f)
#define RAMP_Y0   86.0f
#define RAMP_K    0.0515f                /* rise per cm toward the back: balls roll to the player */
#define WALL_X   120.0f
#define CAGE_X   134.0f
#define BACK_Z  (-262.0f)
#define LAMP_Y   236.0f
#define LAMP_Z  (-249.0f)

enum { K_SWISH, K_BANK, K_RIM_IN, K_RIM_OUT };
enum { PH_ARC1, PH_ARC2, PH_ROLL, PH_DROP, PH_RAMP, PH_SINK };
enum { P_PLAY, P_WIN, P_SWAP };
enum { M_FIXED, M_SLIDE, M_DEPTH, M_BOB };

typedef struct {
    bool     on, go, scored;
    float    R0, R, NL, appear;
    float    bx, by, bz;
    int      motion;
    float    amp, w, ph;
    PG_Color rim;
    PG_V3    c, nom;
    float    vx;
    float    sx, sxv, sz, szv, ky, kyv;     /* net swing (x, z) and rim bounce */
    float    bulge, bt, lit, glow;
} Hoop;

typedef struct {
    bool  used;
    uint32_t serial;
    int   bi, hoop, kind, ph;
    float t, T, rt, rT, rw, phi0, age;
    PG_V3 p, v, p0, v0, B, E;
    float T2;
    PG_V3 spin, w;
    float scale;
    bool  fire, scored;
    PG_V3 trail[10];
    int   ntr;
    float trt;
} Shot;

typedef struct {
    bool  used;
    PG_V3 tgt, B, E, Q;
    int   hoop, kind;
    float T1, T2, phi0, rw, rT;
} Pend;

typedef struct { bool lit; float t; PG_Color col; } Lamp;

static Hoop  g_h[MAXH];
static Shot  g_s[MW_MAX_BALLS];
static Pend  g_pend[NPEND];
static int   g_np;
static Lamp  g_lamp[NLAMP];

static PG_Mesh *g_back, *g_ramp, *g_ramp_lo, *g_rim_lo, *g_wall[2], *g_cage[2], *g_marq, *g_lip, *g_post, *g_bq, *g_bbox, *g_rim, *g_rim_s;
static PG_Mesh *g_ballm, *g_ballm_lo, *g_pole, *g_rail, *g_stand, *g_arm;
static PG_Tex t_board, t_ball, t_net, t_cage, t_ramp, t_case, t_band, t_marq;

static float g_clock, g_assist, g_since, g_pt, g_sweep;
static bool  g_active;
static int   g_round, g_phase, g_kind, g_var, g_streak, g_nlit;
static PG_V3 g_last_at;
static float CT, ST;
static uint64_t g_snd_t[4];

/* ------------------------------------------------------------------ small helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline float sq(float x) { return x * x; }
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
static PG_Color lerpc(PG_Color a, PG_Color b, float t)
{
    return pg_rgba((uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t), (uint8_t)(a.a + (b.a - a.a) * t));
}
static PG_M4 m_ts(PG_V3 p, float sx, float sy, float sz) { return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_scale(sx, sy, sz)); }

static void solve_arc(PG_V3 p0, PG_V3 target, float T, PG_V3 *v)
{
    v->x = (target.x - p0.x) / T;
    v->y = (target.y - p0.y) / T - 0.5f * MW_GRAVITY * T;
    v->z = (target.z - p0.z) / T;
}

static float ramp_y(float z) { return RAMP_Y0 + (RAMP_Z0 - z) * RAMP_K; }
static float wall_top(float z) { return 110.0f + (RAMP_Z0 - z) / (RAMP_Z0 - RAMP_Z1) * 108.0f; }

static bool snd_ok(int k, int gap)
{
    uint64_t n = pg_ticks() + 1;
    if (n - g_snd_t[k] < (uint64_t)gap) return false;
    g_snd_t[k] = n;
    return true;
}
static void snd_swish(float vol) { if (g_active && snd_ok(0, 14)) pg_tone(PG_WAVE_NOISE, 3400.0f, 850.0f, 300.0f, vol); }

/* ------------------------------------------------------------------ textures */
static void ball_icon(PG_Image *im, float cx, float cy, float r)
{
    pg_img_disc(im, cx, cy, r + 0.8f, PG_ARGB(255, 20, 14, 12));
    pg_img_disc(im, cx, cy, r, PG_ARGB(255, 236, 108, 26));
    pg_img_line(im, cx - r, cy, cx + r, cy, 1.3f, PG_ARGB(255, 20, 14, 12));
    pg_img_line(im, cx, cy - r, cx, cy + r, 1.3f, PG_ARGB(255, 20, 14, 12));
    pg_img_ring(im, cx - r * 1.45f, cy, r * 1.1f, 1.2f, PG_ARGB(255, 20, 14, 12));
    pg_img_ring(im, cx + r * 1.45f, cy, r * 1.1f, 1.2f, PG_ARGB(255, 20, 14, 12));
    pg_img_disc(im, cx - r * 0.35f, cy - r * 0.4f, r * 0.28f, PG_ARGB(110, 255, 220, 170));
}

static PG_Tex paint_board(void)                 /* yellow panel, black inset line, red target square, stars, wings */
{
    const int W = 128, H = 72;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 1.0f - 0.12f * (float)y / (float)H;
            float n = 0.95f + 0.08f * rn(x, y, 7);
            float dx = ((float)x - 63.5f) / 64.0f, dy = ((float)y - 35.5f) / 36.0f;
            float vg = 1.0f - 0.16f * clampf(dx * dx * 0.6f + dy * dy * 0.7f, 0, 1.3f);
            float f = k * n * vg;
            if (rn(x, y, 19) > 0.992f) f *= 0.8f;
            im->px[y * W + x] = px3(255 * f, 212 * f, 22 * f);
        }
    const uint32_t K = PG_ARGB(255, 18, 16, 20), R = PG_ARGB(255, 214, 28, 30);
    pg_img_frame(im, 2, 2, 124, 68, 2, K);
    pg_img_frame(im, 6, 6, 116, 60, 1, K);
    pg_img_frame(im, 43, 9, 42, 34, 1, K);
    pg_img_frame(im, 44, 10, 40, 32, 3, R);
    pg_img_star(im, 16, 20, 8.5f, 3.4f, 5, 0.0f, R);
    pg_img_star(im, 112, 20, 8.5f, 3.4f, 5, 0.0f, R);
    pg_img_star(im, 22, 40, 4.5f, 1.9f, 5, 0.3f, K);
    pg_img_star(im, 106, 40, 4.5f, 1.9f, 5, -0.3f, K);
    for (int s = 0; s < 2; s++) {                                   /* the black wings beside the rim */
        float sg = s ? 1.0f : -1.0f, ox = 64.0f + sg * 24.0f;
        for (int i = 0; i < 4; i++) {
            float ang = -0.55f + (float)i * 0.36f;
            pg_img_line(im, ox, 52.0f, ox + sg * (34.0f - (float)i * 3.0f) * cosf(ang * 0.6f), 52.0f + 40.0f * sinf(ang) * 0.45f, 2.2f, K);
        }
        ball_icon(im, ox + sg * 17.0f, 56.0f, 5.5f);
    }
    return finish(im);
}

static PG_Tex paint_ball(void)                  /* pebbled orange, black seams (equirect: u around, v pole to pole) */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = ((float)x + 0.5f) / 64.0f, v = ((float)y + 0.5f) / 64.0f;
            float n = 0.88f + 0.14f * rn(x, y, 5);
            if (((x >> 1) + (y >> 1) * 3) % 5 == 0) n *= 0.84f;
            float r = 232 * n, g = 104 * n, b = 26 * n;
            float off = 0.13f * cosf(PG_PI * (v - 0.5f));
            float d = fabsf(v - 0.5f) * 64.0f;
            float dm = fminf(fminf(u, 1.0f - u), fabsf(u - 0.5f)) * 64.0f;
            const float cs[4] = { 0.25f - off, 0.25f + off, 0.75f - off, 0.75f + off };
            float ds = 99.0f;
            for (int i = 0; i < 4; i++) ds = fminf(ds, fabsf(u - cs[i]) * 64.0f);
            d = fminf(d, fminf(dm, ds));
            if (d < 1.25f) { r = 22; g = 14; b = 10; }
            else if (d < 2.1f) { r *= 0.62f; g *= 0.62f; b *= 0.62f; }
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_net(void)                   /* white string diamonds on clear: 8 around, 5 down, pinches toward the bottom */
{
    PG_Image *im = pg_img_new(64, 64, 0x00F4EFE0u);
    const uint32_t S = PG_ARGB(255, 248, 244, 232), SH = PG_ARGB(160, 170, 170, 176);
    for (int k = -4; k <= 12; k++) {
        float x0 = (float)k * 8.0f;
        pg_img_line(im, x0 + 0.6f, 0.6f, x0 + 20.6f, 64.6f, 1.9f, SH);
        pg_img_line(im, x0 + 20.0f, 0.0f, x0, 64.0f, 1.9f, SH);
        pg_img_line(im, x0, 0, x0 + 20.0f, 64.0f, 1.6f, S);
        pg_img_line(im, x0 + 20.0f, 0, x0, 64.0f, 1.6f, S);
    }
    return finish(im);
}

static PG_Tex paint_cage(void)                  /* silver chain-link, thin and see-through */
{
    PG_Image *im = pg_img_new(64, 64, 0x00B0B6C8u);
    const uint32_t S = PG_ARGB(130, 150, 158, 180);
    for (int k = -8; k <= 8; k++) {
        float x0 = (float)k * 8.0f;
        pg_img_line(im, x0, 0, x0 + 32.0f, 64.0f, 1.0f, S);
        pg_img_line(im, x0 + 32.0f, 0, x0, 64.0f, 1.0f, S);
    }
    return finish(im);
}

static PG_Tex paint_ramp(void)                  /* charcoal quilted pad, yellow edge piping, orange chevrons toward the player */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float n = 0.9f + 0.16f * rn(x, y, 11);
            float a = (float)(x + y) / 16.0f, b = (float)(x - y + 128) / 16.0f;
            float fa = a - floorf(a), fb = b - floorf(b);
            float e = fminf(fminf(fa, 1 - fa), fminf(fb, 1 - fb));
            float k = 0.78f + 0.5f * clampf(e * 3.0f, 0, 1);
            float r = 40 * k * n, g = 40 * k * n, bl = 52 * k * n;
            if (e < 0.06f) { r = 80; g = 80; bl = 98; }
            im->px[y * 128 + x] = px3(r, g, bl);
        }
    const uint32_t O = PG_ARGB(255, 255, 134, 20);
    for (int cx = 0; cx < 3; cx++)
        for (int row = 0; row < 3; row++) {
            float x = 21.0f + 43.0f * (float)cx, y = 14.0f + 40.0f * (float)row;
            for (int s = 0; s < 2; s++) {
                float yo = (float)s * 8.0f;
                pg_img_line(im, x - 15.0f, y + yo, x, y + 11.0f + yo, 3.4f, O);
                pg_img_line(im, x + 15.0f, y + yo, x, y + 11.0f + yo, 3.4f, O);
            }
        }
    pg_img_rect(im, 0, 0, 4, 128, PG_ARGB(255, 250, 200, 20));
    pg_img_rect(im, 124, 0, 4, 128, PG_ARGB(255, 250, 200, 20));
    return finish(im);
}

static PG_Tex paint_case(void)                  /* black quilted pad with a yellow top stripe */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = 0.9f + 0.16f * rn(x, y, 31);
            float a = (float)(x + y) / 12.0f, b = (float)(x - y + 64) / 12.0f;
            float fa = a - floorf(a), fb = b - floorf(b);
            float e = fminf(fminf(fa, 1 - fa), fminf(fb, 1 - fb));
            float k = 0.8f + 0.5f * clampf(e * 3.0f, 0, 1);
            float r = 30 * k * n, g = 30 * k * n, bl = 40 * k * n;
            if (e < 0.06f) { r = 62; g = 62; bl = 78; }
            im->px[y * 64 + x] = px3(r, g, bl);
        }
    pg_img_rect(im, 0, 0, 64, 5, PG_ARGB(255, 250, 200, 20));
    pg_img_rect(im, 0, 5, 64, 1, PG_ARGB(255, 20, 16, 18));
    return finish(im);
}

static PG_Tex paint_band(void)                  /* the yellow painted front band: balls and stars, no words */
{
    PG_Image *im = pg_img_new(128, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 128; x++) {
            float k = (1.0f - 0.14f * (float)y / 32.0f) * (0.95f + 0.08f * rn(x, y, 41));
            im->px[y * 128 + x] = px3(252 * k, 204 * k, 22 * k);
        }
    const uint32_t K = PG_ARGB(255, 18, 16, 20);
    pg_img_rect(im, 0, 0, 128, 2, K);
    pg_img_rect(im, 0, 30, 128, 2, K);
    pg_img_rect(im, 0, 4, 128, 1, K);
    pg_img_rect(im, 0, 27, 128, 1, K);
    for (int i = 0; i < 4; i++) ball_icon(im, 16.0f + 32.0f * (float)i, 16.0f, 8.5f);
    for (int i = 0; i < 4; i++) pg_img_star(im, 32.0f * (float)i, 16.0f, 5.0f, 2.1f, 5, 0.0f, K);
    return finish(im);
}

static PG_Tex paint_marq(void)                  /* charcoal marquee with an orange edge and stars between the lamps */
{
    PG_Image *im = pg_img_new(128, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 128; x++) {
            float k = (0.8f + 0.3f * (1.0f - fabsf((float)y - 15.5f) / 16.0f)) * (0.92f + 0.12f * rn(x, y, 51));
            im->px[y * 128 + x] = px3(46 * k, 44 * k, 56 * k);
        }
    pg_img_frame(im, 0, 0, 128, 32, 2, PG_ARGB(255, 255, 140, 20));
    pg_img_frame(im, 3, 3, 122, 26, 1, PG_ARGB(255, 255, 214, 60));
    for (int i = 0; i < 5; i++) pg_img_star(im, 25.5f + 19.5f * (float)i, 16.0f, 4.6f, 1.9f, 5, 0.0f, PG_ARGB(255, 255, 176, 30));
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *patch(PG_V3 p0, PG_V3 a, PG_V3 b, int nu, int nv, PG_V3 n, PG_Color c0, PG_Color c1)
{
    PG_Mesh *m = pg_mesh_new((nu + 1) * (nv + 1), nu * nv * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= nv; j++)
        for (int i = 0; i <= nu; i++) {
            float fu = (float)i / (float)nu, fv = (float)j / (float)nv;
            PG_Vertex *v = &m->v[vi++];
            v->x = p0.x + a.x * fu + b.x * fv; v->y = p0.y + a.y * fu + b.y * fv; v->z = p0.z + a.z * fu + b.z * fv;
            v->nx = n.x; v->ny = n.y; v->nz = n.z;
            v->u = fu; v->v = fv;
            v->c = lerpc(c0, c1, fv);
        }
    bool flip = pg_v3_dot(pg_v3_cross(a, b), n) < 0;
    for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++) {
            int A = j * (nu + 1) + i, B = A + 1, Cc = A + nu + 1, D = Cc + 1;
            if (!flip) { m->idx[ii++] = (uint16_t)A; m->idx[ii++] = (uint16_t)B; m->idx[ii++] = (uint16_t)D; m->idx[ii++] = (uint16_t)A; m->idx[ii++] = (uint16_t)D; m->idx[ii++] = (uint16_t)Cc; }
            else       { m->idx[ii++] = (uint16_t)A; m->idx[ii++] = (uint16_t)D; m->idx[ii++] = (uint16_t)B; m->idx[ii++] = (uint16_t)A; m->idx[ii++] = (uint16_t)Cc; m->idx[ii++] = (uint16_t)D; }
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *make_wall(float side)           /* black case side, the top edge climbs toward the back */
{
    const int NU = 6, NV = 3;
    PG_Mesh *m = pg_mesh_new((NU + 1) * (NV + 1), NU * NV * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= NV; j++)
        for (int i = 0; i <= NU; i++) {
            float fu = (float)i / NU, fv = (float)j / NV;
            float z = RAMP_Z0 + (RAMP_Z1 - RAMP_Z0) * fu;
            float ytop = wall_top(z), ybot = ramp_y(z) - 4.0f;
            PG_Vertex *v = &m->v[vi++];
            v->x = side * WALL_X; v->y = ytop + (ybot - ytop) * fv; v->z = z;
            v->nx = -side; v->ny = 0; v->nz = 0;
            v->u = fu; v->v = fv;
            float k = 1.0f - 0.35f * fv;
            v->c = pg_rgb((uint8_t)(255 * k), (uint8_t)(255 * k), (uint8_t)(255 * k));
        }
    for (int j = 0; j < NV; j++)
        for (int i = 0; i < NU; i++) {
            int A = j * (NU + 1) + i, B = A + 1, Cc = A + NU + 1, D = Cc + 1;
            m->idx[ii++] = (uint16_t)A; m->idx[ii++] = (uint16_t)B; m->idx[ii++] = (uint16_t)D;
            m->idx[ii++] = (uint16_t)A; m->idx[ii++] = (uint16_t)D; m->idx[ii++] = (uint16_t)Cc;
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static void setup_round(int r, bool instant);

static void init(void)
{
    CT = cosf(TILT); ST = sinf(TILT);
    PG_Color W = pg_rgb(255, 255, 255);
    g_back = patch(pg_v3(-WALL_X, 238, BACK_Z + 0.6f), pg_v3(2 * WALL_X, 0, 0), pg_v3(0, -146, 0), 5, 4, pg_v3(0, 0, 1), W, pg_rgb(150, 150, 150));
    g_ramp = patch(pg_v3(-WALL_X, ramp_y(RAMP_Z1), RAMP_Z1), pg_v3(2 * WALL_X, 0, 0), pg_v3(0, ramp_y(RAMP_Z0) - ramp_y(RAMP_Z1), RAMP_Z0 - RAMP_Z1),
                   8, 8, pg_v3(0, 1, 0), pg_rgb(200, 200, 210), W);
    g_ramp_lo = patch(pg_v3(-WALL_X, ramp_y(RAMP_Z1), RAMP_Z1), pg_v3(2 * WALL_X, 0, 0), pg_v3(0, ramp_y(RAMP_Z0) - ramp_y(RAMP_Z1), RAMP_Z0 - RAMP_Z1),
                      2, 3, pg_v3(0, 1, 0), pg_rgb(200, 200, 210), W);
    g_wall[0] = make_wall(-1.0f);
    g_wall[1] = make_wall(1.0f);
    g_cage[0] = patch(pg_v3(-CAGE_X, 86, -26), pg_v3(0, 0, RAMP_Z1 + 26), pg_v3(0, 144, 0), 6, 4, pg_v3(1, 0, 0), W, W);
    g_cage[1] = patch(pg_v3(CAGE_X, 86, -26), pg_v3(0, 0, RAMP_Z1 + 26), pg_v3(0, 144, 0), 6, 4, pg_v3(-1, 0, 0), W, W);
    g_marq = pg_mesh_bevel_box(WALL_X, 12.0f, 4.0f, 1.8f);
    g_lip = pg_mesh_bevel_box(WALL_X, 9.0f, 2.2f, 1.0f);
    g_post = pg_mesh_cylinder(1.8f, 72.0f, 8);
    g_bq = patch(pg_v3(-1, 1, 0), pg_v3(2, 0, 0), pg_v3(0, -2, 0), 4, 3, pg_v3(0, 0, 1), W, pg_rgb(225, 225, 225));
    g_bbox = pg_mesh_box(1.0f, 1.0f, 1.0f);
    g_rim = pg_mesh_torus(34.0f, 2.6f, 18, 5);
    g_rim_s = pg_mesh_torus(34.0f, 2.6f, 12, 4);
    g_rim_lo = pg_mesh_torus(34.0f, 3.4f, 8, 3);
    g_ballm = pg_mesh_sphere(1.0f, 12, 8);
    g_ballm_lo = pg_mesh_sphere(1.0f, 8, 6);
    g_pole = pg_mesh_cylinder(2.6f, 0.5f, 8);
    g_rail = pg_mesh_box(1.6f, 1.6f, 1.0f);
    g_stand = pg_mesh_bevel_box(1.0f, 1.0f, 1.0f, 0.12f);
    g_arm = pg_mesh_bevel_box(1.0f, 1.0f, 1.0f, 0.15f);
    t_board = paint_board(); t_ball = paint_ball(); t_net = paint_net(); t_cage = paint_cage();
    t_ramp = paint_ramp(); t_case = paint_case(); t_band = paint_band(); t_marq = paint_marq();
    memset(g_h, 0, sizeof g_h); memset(g_s, 0, sizeof g_s); memset(g_pend, 0, sizeof g_pend); memset(g_lamp, 0, sizeof g_lamp);
    g_clock = 0; g_assist = 0; g_since = 0; g_round = 0; g_phase = P_PLAY; g_streak = 0; g_np = 0; g_nlit = 0; g_active = false;
    memset(g_snd_t, 0, sizeof g_snd_t);
    setup_round(0, true);
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_back, &g_ramp, &g_ramp_lo, &g_rim_lo, &g_wall[0], &g_wall[1], &g_cage[0], &g_cage[1], &g_marq, &g_lip, &g_post, &g_bq, &g_bbox, &g_rim, &g_rim_s,
                        &g_ballm, &g_ballm_lo, &g_pole, &g_rail, &g_stand, &g_arm };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ hoops: geometry */
static PG_V3 hoop_at(const Hoop *h, float t)
{
    PG_V3 p = pg_v3(h->bx, h->by, h->bz);
    if (h->motion == M_SLIDE) p.x += h->amp * sinf(h->w * t + h->ph);
    else if (h->motion == M_DEPTH) p.z += h->amp * sinf(h->w * t + h->ph);
    else if (h->motion == M_BOB) p.y += h->amp * sinf(h->w * t + h->ph);
    return p;
}
static PG_V3 rim_n(void) { return pg_v3(0, CT, ST); }
static PG_V3 ring_pt(PG_V3 c, float phi, float rho) { return pg_v3(c.x + rho * cosf(phi), c.y - rho * sinf(phi) * ST, c.z + rho * sinf(phi) * CT); }
static float tube_r(const Hoop *h) { return 2.6f * h->R / 34.0f; }

static void board_rect(const Hoop *h, float *hw, float *y0, float *y1, float *bz)
{
    *hw = (h->R0 < 30.0f ? 1.8f : 1.85f) * h->R;
    *y0 = h->c.y - 0.4f * h->R;
    *y1 = h->c.y + 1.75f * h->R;
    *bz = h->c.z - h->R * CT - 0.5f;
}

static PG_V3 net_center(const Hoop *h, float t)
{
    PG_V3 nb = pg_v3(h->c.x, h->c.y - h->NL, h->c.z - 0.06f * h->R);
    PG_V3 p = pg_v3_lerp(h->c, nb, t);
    p.x += h->sx * t * t; p.z += h->sz * t * t;
    return p;
}
static float net_rad(const Hoop *h, float t)
{
    return h->R * (1.0f - 0.56f * sstep(0.0f, 1.0f, t)) * (1.0f + h->bulge * expf(-sq((t - h->bt) / 0.3f)));
}
static PG_V3 net_e2(float t)
{
    float k = clampf(2.0f * t, 0, 1);
    return pg_v3_norm(pg_v3(0, -ST * (1 - k), CT * (1 - k) + k));
}
static PG_V3 net_pt(const Hoop *h, float t, float phi)
{
    PG_V3 c = net_center(h, t), e2 = net_e2(t);
    float r = net_rad(h, t);
    return pg_v3(c.x + r * cosf(phi) + e2.x * r * sinf(phi), c.y + e2.y * r * sinf(phi), c.z + e2.z * r * sinf(phi));
}

/* ------------------------------------------------------------------ rounds */
static void shots_dissolve(void)
{
    MwBall *bl = mw_balls();
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        Shot *s = &g_s[i];
        if (!s->used) continue;
        if (s->ph != PH_SINK) { s->ph = PH_SINK; s->t = 0; }
        (void)bl;
    }
}

static void setup_round(int r, bool instant)
{
    memset(g_h, 0, sizeof g_h);
    g_kind = r % 5; g_var = r / 5;
    float vs = 1.0f + 0.12f * (float)(g_var % 3);
    static const PG_Color rims[3] = { { 238, 72, 22, 255 }, { 236, 40, 62, 255 }, { 255, 150, 24, 255 } };
    PG_Color rc = rims[g_var % 3];
    int n = 1;
    switch (g_kind) {
    case 0: n = 1; g_h[0] = (Hoop){ .R0 = 34, .bx = 0, .by = 148, .bz = -150, .motion = M_FIXED, .rim = rc }; break;
    case 1: n = 1; g_h[0] = (Hoop){ .R0 = 34, .bx = 0, .by = 148, .bz = -152, .motion = M_SLIDE, .amp = 52, .w = 0.50f * vs, .ph = 0.0f, .rim = rc }; break;
    case 2: n = 2;
        g_h[0] = (Hoop){ .R0 = 28, .bx = -62, .by = 164, .bz = -172, .motion = g_var ? M_SLIDE : M_FIXED, .amp = 22, .w = 0.45f * vs, .ph = 0.0f, .rim = rc };
        g_h[1] = (Hoop){ .R0 = 28, .bx = 62, .by = 135, .bz = -140, .motion = g_var ? M_SLIDE : M_FIXED, .amp = 22, .w = 0.45f * vs, .ph = PG_PI, .rim = rc };
        break;
    case 3: n = 1; g_h[0] = (Hoop){ .R0 = 36, .bx = 0, .by = 148, .bz = -158, .motion = M_DEPTH, .amp = 34, .w = 0.52f * vs, .ph = 0.0f, .rim = rc }; break;
    default: n = 3;
        g_h[0] = (Hoop){ .R0 = 25, .bx = -76, .by = 138, .bz = -140, .motion = M_FIXED, .rim = { 232, 40, 44, 255 } };
        g_h[1] = (Hoop){ .R0 = 25, .bx = 0, .by = 152, .bz = -160, .motion = g_var ? M_BOB : M_FIXED, .amp = 8, .w = 0.7f, .rim = { 52, 120, 248, 255 } };
        g_h[2] = (Hoop){ .R0 = 25, .bx = 76, .by = 138, .bz = -140, .motion = M_FIXED, .rim = { 60, 204, 96, 255 } };
        break;
    }
    for (int i = 0; i < n; i++) {
        Hoop *h = &g_h[i];
        h->on = true; h->go = true;
        h->appear = instant ? 1.0f : -0.18f * (float)i;
        h->R = h->R0; h->NL = 1.15f * h->R;
        h->nom = hoop_at(h, g_clock); h->c = h->nom;
        h->bt = 0.5f;
    }
    memset(g_lamp, 0, sizeof g_lamp);
    g_nlit = 0; g_since = 0; g_phase = P_PLAY;
    shots_dissolve();
}

static void light_lamp(Hoop *h)
{
    if (g_kind == 4) {
        int idx = (int)(h - g_h);
        if (h->scored) return;
        h->scored = true;
        for (int k = 0; k < 2; k++) { Lamp *l = &g_lamp[idx * 2 + k]; if (!l->lit) { l->lit = true; l->t = -0.12f * (float)k; l->col = h->rim; g_nlit++; } }
    } else {
        for (int i = 0; i < NLAMP; i++)
            if (!g_lamp[i].lit) { g_lamp[i].lit = true; g_lamp[i].t = 0; g_lamp[i].col = C(255, 150, 40); g_nlit++; break; }
    }
}

/* ------------------------------------------------------------------ scoring */
static void score(Hoop *h, Shot *s)
{
    PG_V3 at = pg_v3(h->c.x, h->c.y + 4.0f, h->c.z);
    h->lit = 1.0f;
    h->bulge = 0.22f;
    h->szv -= 8.0f;
    if (g_phase != P_PLAY) { snd_swish(0.2f); return; }
    g_streak++;
    g_since = 0;
    snd_swish(s->kind == K_SWISH ? 0.26f : 0.2f);
    mw_cheer(at);
    g_last_at = at;
    if (s->fire) { mw_fx_ring(at, 70.0f, C(255, 150, 40)); mw_fx_stars(at, 8, C(255, 190, 70)); }
    if (g_streak == 3 && g_active && snd_ok(1, 30)) pg_sfx_sparkle(0.35f);
    light_lamp(h);
}

/* ------------------------------------------------------------------ the thrown balls: made shots are taken over (held) */
static bool ramp_collide(PG_V3 *p, PG_V3 *v, float cr, float dt)
{
    if (p->z > RAMP_Z0 || p->z < RAMP_Z1 || fabsf(p->x) > WALL_X) return false;
    float yr = ramp_y(p->z);
    float d = p->y - cr - yr;
    if (d >= 0.0f || d < -16.0f) return false;
    const float nn = 1.0f / sqrtf(1.0f + RAMP_K * RAMP_K);
    PG_V3 n = pg_v3(0, nn, RAMP_K * nn);
    p->y = yr + cr;
    float vn = pg_v3_dot(*v, n);
    if (vn < 0) *v = pg_v3_sub(*v, pg_v3_scale(n, (1.0f + (vn < -70.0f ? 0.42f : 0.0f)) * vn));
    float k = expf(-0.9f * dt);
    v->x *= k; v->z *= k;
    return true;
}

static void shot_end(Shot *s, MwBall *b)
{
    b->live = false;
    s->used = false;
}

static void shot_record_trail(Shot *s)
{
    if (!s->fire) return;
    s->trt += PG_DT;
    if (s->trt < 0.03f) return;
    s->trt = 0;
    for (int i = 9; i > 0; i--) s->trail[i] = s->trail[i - 1];
    s->trail[0] = s->p;
    if (s->ntr < 10) s->ntr++;
}

static void shot_tick(Shot *s, MwBall *b)
{
    const float dt = PG_DT;
    Hoop *h = &g_h[s->hoop];
    const float cr = MW_BALL_R * VIS * s->scale;
    s->age += dt;
    switch (s->ph) {
    case PH_ARC1:
    case PH_ARC2: {
        s->t += dt;
        float u = fminf(s->t, s->T);
        s->p = pg_v3(s->p0.x + s->v0.x * u, s->p0.y + s->v0.y * u + 0.5f * MW_GRAVITY * u * u, s->p0.z + s->v0.z * u);
        s->v = pg_v3(s->v0.x, s->v0.y + MW_GRAVITY * u, s->v0.z);
        if (s->t < s->T) break;
        if (s->ph == PH_ARC1 && s->kind == K_BANK) {
            s->p = s->B;
            if (g_active) mw_snd_knock_wood(300.0f);
            h->kyv -= 24.0f;
            PG_V3 v1;
            solve_arc(s->B, s->E, s->T2, &v1);
            s->ph = PH_ARC2; s->t = 0; s->T = s->T2; s->p0 = s->B; s->v0 = v1;
            s->w = pg_v3(-3.0f, 0, 1.0f);
        } else if (s->ph == PH_ARC1 && (s->kind == K_RIM_IN || s->kind == K_RIM_OUT)) {
            s->ph = PH_ROLL; s->rt = 0;
            if (g_active) mw_snd_knock_tin(260.0f);
            h->kyv -= 30.0f;
            h->szv += 2.0f;
        } else {
            s->ph = PH_DROP;
        }
        break; }
    case PH_ROLL: {
        s->rt += dt;
        float u = clampf(s->rt / s->rT, 0, 1);
        float phi = s->phi0 + s->rw * s->rt * (1.0f - 0.22f * u);
        float rho = h->R - 3.0f - 1.2f * sinf(s->rt * 9.0f);
        float up = tube_r(h) + 0.55f * cr + 1.0f;
        if (s->kind == K_RIM_IN) {
            float k = sstep(0.78f, 1.0f, u);
            rho = (h->R - 3.0f) * (1.0f - 0.5f * k);
            up = up * (1.0f - k) + 3.5f * k;
        }
        PG_V3 n = rim_n();
        PG_V3 rp = ring_pt(h->c, phi, rho);
        s->p = pg_v3(rp.x + n.x * up, rp.y + n.y * up, rp.z + n.z * up);
        s->v = pg_v3(0, 0, 0);
        s->w = pg_v3(-s->rw * 0.6f, 0, s->rw * 0.3f);
        h->ky += 0.0f;
        if (s->rt > 0.3f && s->rt - dt <= 0.3f && g_active && snd_ok(2, 6)) mw_snd_knock_tin(110.0f);
        if (s->rt > 0.62f && s->rt - dt <= 0.62f && g_active && snd_ok(2, 6)) mw_snd_knock_tin(90.0f);
        if (s->rt >= s->rT) {
            if (s->kind == K_RIM_IN) {
                s->ph = PH_DROP; s->v = pg_v3(0, -45.0f, 0);
            } else {                                                    /* spins out: a funny boing, nothing sad */
                PG_V3 out = pg_v3(cosf(phi), -sinf(phi) * ST, sinf(phi) * CT);
                PG_V3 tg = pg_v3(-sinf(phi), -cosf(phi) * ST, cosf(phi) * CT);
                PG_V3 q = ring_pt(h->c, phi, h->R + 0.7f * cr);
                s->p = pg_v3(q.x + n.x * (tube_r(h) + 0.6f * cr + 3.0f), q.y + n.y * (tube_r(h) + 0.6f * cr + 3.0f), q.z + n.z * (tube_r(h) + 0.6f * cr + 3.0f));
                s->v = pg_v3(out.x * 72.0f + tg.x * s->rw * 8.0f + n.x * 130.0f, out.y * 72.0f + tg.y * s->rw * 8.0f + n.y * 130.0f + 20.0f, out.z * 40.0f + tg.z * s->rw * 8.0f + n.z * 130.0f);
                if (s->v.z < -30.0f) s->v.z = -30.0f;
                if (g_active) { pg_sfx_boing(0.3f, 1.25f); }
                b->p = s->p; b->v = s->v; b->spin = s->spin;
                b->held = false; b->hits = 1; b->user = (void *)(intptr_t)1;
                s->used = false;
                return;
            }
        }
        break; }
    case PH_DROP: {
        PG_V3 n = rim_n();
        for (int sub = 0; sub < 4; sub++) {
            const float d4 = dt * 0.25f;
            float tn = (h->c.y - s->p.y) / h->NL;
            bool in_net = tn > -0.1f && tn < 1.05f && pg_v3_dot(pg_v3_sub(s->p, h->c), n) < 0;
            s->v.y += MW_GRAVITY * d4;
            if (in_net) { float k = expf(-4.2f * d4); s->v = pg_v3_scale(s->v, k); }
            s->p = pg_v3_add(s->p, pg_v3_scale(s->v, d4));
            float sd = pg_v3_dot(pg_v3_sub(s->p, h->c), n);
            if (!s->scored && sd < 0) {
                s->scored = true;
                h->sxv += s->v.x * 0.05f;
                h->szv += s->v.z * 0.03f;
                s->v.x *= 0.3f; s->v.z *= 0.3f;
                score(h, s);
            }
            tn = (h->c.y - s->p.y) / h->NL;
            if (s->scored && tn > -0.1f && tn < 1.1f) {
                float t = clampf(tn, 0, 1);
                PG_V3 cen = net_center(h, t);
                float rad = fmaxf(3.0f, net_rad(h, t) - 0.5f * cr);
                float lx = s->p.x - cen.x, lz = s->p.z - cen.z, L = sqrtf(lx * lx + lz * lz);
                if (L > rad) {
                    float f = rad / L;
                    s->p.x = cen.x + lx * f; s->p.z = cen.z + lz * f;
                    float vo = (s->v.x * lx + s->v.z * lz) / L;
                    if (vo > 0) { s->v.x -= vo * lx / L; s->v.z -= vo * lz / L; }
                }
                h->bt = t;
                if (h->bulge < 0.2f) h->bulge = 0.2f;
            }
            if (s->p.y < h->c.y - h->NL - 4.0f) { s->ph = PH_RAMP; s->w = pg_v3(0, 0, 0); break; }
        }
        if (s->ph == PH_DROP && s->age > 6.0f) { s->ph = PH_SINK; s->t = 0; }
        break; }
    case PH_RAMP: {
        bool onramp = false;
        for (int sub = 0; sub < 4; sub++) {
            const float d4 = dt * 0.25f;
            s->v.y += MW_GRAVITY * d4;
            s->p = pg_v3_add(s->p, pg_v3_scale(s->v, d4));
            if (ramp_collide(&s->p, &s->v, cr, d4)) { onramp = true; s->v.z += 34.0f * d4; }
            if (s->p.x < -WALL_X + cr) { s->p.x = -WALL_X + cr; if (s->v.x < 0) s->v.x = -s->v.x * 0.3f; }
            if (s->p.x > WALL_X - cr)  { s->p.x = WALL_X - cr;  if (s->v.x > 0) s->v.x = -s->v.x * 0.3f; }
        }
        s->w = pg_v3(onramp ? s->v.z / cr : s->w.x, 0, onramp ? -s->v.x / cr : s->w.z);
        if (onramp && s->p.z > RAMP_Z0 - cr - 6.0f) { s->ph = PH_SINK; s->t = 0; }
        if (s->p.y < 30.0f || s->age > 7.0f) { s->ph = PH_SINK; s->t = 0; }
        break; }
    case PH_SINK:
    default: {
        s->t += dt;
        float u = clampf(s->t / 0.4f, 0, 1);
        s->scale = 1.0f - u * u * (3 - 2 * u);
        s->p.z += 20.0f * dt; s->p.y -= 22.0f * dt * u;
        if (u >= 1.0f) { shot_end(s, b); return; }
        break; }
    }
    s->spin = pg_v3_add(s->spin, pg_v3_scale(s->w, dt));
    shot_record_trail(s);
    b->p = s->p; b->v = s->v; b->spin = s->spin; b->r = MW_BALL_R * s->scale;
}

static void claim_balls(void)
{
    MwBall *bl = mw_balls();
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        MwBall *b = &bl[i];
        if (!b->live || b->held || b->user) continue;
        int pi = -1;
        for (int k = 0; k < NPEND; k++) {
            const Pend *p = &g_pend[k];
            if (!p->used) continue;
            if (fabsf(p->tgt.x - b->aim.x) + fabsf(p->tgt.y - b->aim.y) + fabsf(p->tgt.z - b->aim.z) < 0.05f) { pi = k; break; }
        }
        b->user = (void *)(intptr_t)1;
        if (pi < 0) { g_streak = 0; continue; }
        Pend *p = &g_pend[pi];
        int si = -1;
        for (int k = 0; k < MW_MAX_BALLS; k++) if (!g_s[k].used) { si = k; break; }
        p->used = false;
        if (si < 0) continue;
        Shot *s = &g_s[si];
        memset(s, 0, sizeof *s);
        s->used = true; s->serial = b->serial; s->bi = i; s->hoop = p->hoop; s->kind = p->kind; s->scale = 1.0f;
        s->fire = g_streak >= 3;
        s->p = b->p; s->p0 = b->p; s->spin = b->spin;
        s->w = pg_v3(9.5f, 0, pg_rand_range(-1.5f, 1.5f));
        s->ph = PH_ARC1; s->t = 0; s->T = p->T1; s->E = p->E; s->B = p->B; s->T2 = p->T2;
        solve_arc(s->p0, p->kind == K_BANK ? p->B : p->kind == K_SWISH ? p->E : p->Q, p->T1, &s->v0);
        s->phi0 = p->phi0; s->rw = p->rw; s->rT = p->rT;
        b->held = true;
        b->user = (void *)(intptr_t)(si + 2);
    }
}

static void shots_step(void)
{
    MwBall *bl = mw_balls();
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        Shot *s = &g_s[i];
        if (!s->used) continue;
        MwBall *b = &bl[s->bi];
        if (!b->live || b->serial != s->serial || b->user != (void *)(intptr_t)(i + 2)) { s->used = false; continue; }
        shot_tick(s, b);
    }
}

/* ------------------------------------------------------------------ update */
static void hoops_update(float dt)
{
    float rs = 1.0f + 0.10f * g_assist;
    bool hot = g_streak >= 3;
    for (int i = 0; i < MAXH; i++) {
        Hoop *h = &g_h[i];
        if (!h->on) continue;
        if (h->go) h->appear += dt / 0.55f; else h->appear -= dt / 0.4f;
        h->appear = clampf(h->appear, -1.0f, 1.0f);
        float e = sstep(0.0f, 1.0f, h->appear);
        PG_V3 np = hoop_at(h, g_clock);
        h->vx = (np.x - h->nom.x) / dt;
        h->nom = np;
        h->R = h->R0 * rs * (0.3f + 0.7f * e);
        h->NL = 1.15f * h->R;
        h->sxv += (70.0f * (-h->vx * 0.16f - h->sx) - 3.4f * h->sxv + 90.0f * sinf(g_clock * 1.1f + (float)i)) * dt; h->sx += h->sxv * dt;
        h->szv += (70.0f * (0.0f - h->sz) - 3.4f * h->szv + 60.0f * sinf(g_clock * 0.9f + 2.0f * (float)i)) * dt; h->sz += h->szv * dt;
        h->kyv += (-110.0f * h->ky - 4.5f * h->kyv) * dt; h->ky += h->kyv * dt;
        h->bulge *= expf(-4.0f * dt);
        h->lit = fmaxf(0.0f, h->lit - dt / 1.3f);
        h->glow += ((hot ? 1.0f : 0.0f) - h->glow) * fminf(1.0f, 3.0f * dt);
        h->c = pg_v3(np.x, np.y - (1.0f - e) * 46.0f + h->ky, np.z);
    }
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (active && g_phase == P_PLAY) {
        g_since += dt;
        g_assist += (clampf((g_since - 30.0f) / 30.0f, 0, 1) - g_assist) * fminf(1.0f, 0.8f * dt);
    } else if (g_phase != P_PLAY) g_assist += (0.0f - g_assist) * fminf(1.0f, 0.5f * dt);
    hoops_update(dt);
    for (int i = 0; i < NLAMP; i++) if (g_lamp[i].lit) g_lamp[i].t += dt;
    if (!active) return;

    claim_balls();
    shots_step();

    switch (g_phase) {
    case P_PLAY:
        if (g_nlit >= NLAMP) { g_phase = P_WIN; g_pt = 0; mw_prize(g_last_at.y > 0 ? g_last_at : pg_v3(0, 170, -150)); }
        break;
    case P_WIN:
        g_pt += dt;
        if (g_pt > 1.2f && (!mw_prize_busy() || g_pt > 8.0f)) { g_phase = P_SWAP; g_pt = 0; g_sweep = 0; for (int i = 0; i < MAXH; i++) g_h[i].go = false; }
        break;
    case P_SWAP: {
        g_pt += dt; g_sweep += dt;
        for (int i = 0; i < NLAMP; i++) if (g_lamp[i].lit && g_sweep > 0.09f * (float)(i + 1)) g_lamp[i].lit = false;
        bool gone = true;
        for (int i = 0; i < MAXH; i++) if (g_h[i].on && g_h[i].appear > 0.0f) gone = false;
        if (gone && g_pt > 0.7f) { g_round++; setup_round(g_round, false); g_assist = 0; }
        break; }
    default: break;
    }
}

/* ------------------------------------------------------------------ collision and aiming for balls that are not made shots */
static void kick_hoop(Hoop *h, float v) { h->kyv -= clampf(v * 0.05f, 0, 30.0f); h->szv += clampf(v * 0.02f, 0, 10.0f); }

static void ball(MwBall *b, float dt)
{
    (void)dt;
    const float r0 = b->r, cr = r0 * VIS;
    PG_V3 imp;
    b->r = cr;
    for (int i = 0; i < MAXH; i++) {
        Hoop *h = &g_h[i];
        if (!h->on || h->appear < 0.9f) continue;
        float hw, y0, y1, bz;
        board_rect(h, &hw, &y0, &y1, &bz);
        if (mw_ball_vs_box(b, pg_v3(h->c.x - hw, y0, bz - 8.0f), pg_v3(h->c.x + hw, y1, bz), 0.4f, &imp)) {
            float sp = pg_v3_len(imp);
            if (b->v.z > 0) b->v.z *= 0.35f;
            b->v.y = fminf(b->v.y, 0.0f) - 10.0f;
            if (sp > 60.0f && g_active) mw_snd_knock_wood(sp);
            kick_hoop(h, sp);
        }
        PG_V3 rel = pg_v3_sub(b->p, h->c);
        float a = rel.x, bb = -rel.y * ST + rel.z * CT, c = rel.y * CT + rel.z * ST;
        float L = sqrtf(a * a + bb * bb);
        if (L > 1e-3f) {
            float dx = L - h->R, dist = sqrtf(dx * dx + c * c), tr = tube_r(h);
            if (dist < cr + tr && dist > 1e-4f) {
                float nx = dx * a / L / dist, ny = dx * bb / L / dist, nz = c / dist;     /* normal in the rim frame */
                PG_V3 nw = pg_v3(nx, -ny * ST + nz * CT, ny * CT + nz * ST);
                b->p = pg_v3_add(b->p, pg_v3_scale(nw, cr + tr - dist));
                float vn = pg_v3_dot(b->v, nw);
                if (vn < 0) {
                    b->v = pg_v3_sub(b->v, pg_v3_scale(nw, 1.5f * vn));
                    b->hits++;
                    if (-vn > 50.0f && g_active) mw_snd_knock_tin(-vn);
                    kick_hoop(h, -vn);
                }
            }
        }
    }
    /* ramp, front lip, case sides, back pad, cages */
    if (ramp_collide(&b->p, &b->v, cr, dt)) { b->hits++; }
    if (mw_ball_vs_box(b, pg_v3(-WALL_X, 78.0f, RAMP_Z0), pg_v3(WALL_X, 98.0f, RAMP_Z0 + 4.0f), 0.3f, &imp) && pg_v3_len(imp) > 70.0f && g_active) mw_snd_knock_wood(pg_v3_len(imp));
    if (b->p.z < RAMP_Z0 && b->p.z > BACK_Z) {
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float lim = (float)sgn * (WALL_X - cr);
            if (sgn * b->p.x > sgn * lim && b->p.y - cr < wall_top(b->p.z)) {
                b->p.x = lim;
                if (sgn * b->v.x > 0) { b->v.x *= -0.35f; if (fabsf(b->v.x) > 60.0f && g_active) mw_snd_soft(fabsf(b->v.x)); }
            }
        }
    }
    if (b->p.z < -20.0f && b->p.z > BACK_Z - 4.0f && b->p.y > RAMP_Y0 - 8.0f) {
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float lim = (float)sgn * (CAGE_X - cr);
            if (sgn * b->p.x > sgn * lim) {
                b->p.x = lim;
                if (sgn * b->v.x > 0) { if (b->v.x * b->v.x > 3600.0f && g_active) mw_snd_soft(fabsf(b->v.x)); b->v.x *= -0.2f; b->v.z *= 0.8f; }
            }
        }
    }
    if (b->p.z < BACK_Z + cr && fabsf(b->p.x) < WALL_X && b->p.y > RAMP_Y0 && b->p.y < 240.0f) {
        b->p.z = BACK_Z + cr;
        if (b->v.z < 0) { if (b->v.z < -80.0f && g_active) mw_snd_soft(-b->v.z); b->v.z *= -0.25f; b->v.y *= 0.6f; b->hits++; }
    }
    b->r = r0;
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (g_phase == P_SWAP || rd.z > -1e-3f) return false;
    float zs = 1.0f + 0.5f * g_assist;
    int best = -1;
    float bd = 1e30f, bdx = 0, bdy = 0;
    for (int i = 0; i < MAXH; i++) {
        const Hoop *h = &g_h[i];
        if (!h->on || h->appear < 0.95f) continue;
        PG_V3 C = hoop_at(h, g_clock + 0.45f);
        float t = (C.z - ro.z) / rd.z;
        if (t <= 0) continue;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
        float dx = q.x - C.x, dy = q.y - (C.y + 0.1f * h->R);
        float d = sqrtf(sq(dx / h->R) + sq(dy / (0.8f * h->R)));
        if (d < bd) { bd = d; best = i; bdx = dx; bdy = dy; }
    }
    if (best < 0 || bd > 1.6f * zs) return false;
    const Hoop *h = &g_h[best];
    float rr = pg_randf();
    int kind;
    if (bd < 0.45f) kind = K_SWISH;
    else if (bd < 1.0f) kind = rr < 0.25f ? K_SWISH : rr < 0.70f ? K_BANK : K_RIM_IN;
    else kind = rr < 0.50f ? K_BANK : rr < 0.85f ? K_RIM_IN : K_RIM_OUT;
    if (kind == K_RIM_OUT && g_assist > 0.5f) kind = K_RIM_IN;

    Pend *p = &g_pend[g_np++ % NPEND];
    memset(p, 0, sizeof *p);
    p->used = true; p->hoop = best; p->kind = kind;
    const PG_V3 n = rim_n();
    const PG_V3 e1 = pg_v3(1, 0, 0), e2 = pg_v3(0, -ST, CT);
    const float cr = MW_BALL_R * VIS;
    PG_V3 pt;
    if (kind == K_SWISH || kind == K_BANK) {
        float T2 = kind == K_BANK ? 0.36f : 0.0f, T1 = kind == K_BANK ? 0.62f : 0.80f;
        PG_V3 Ce = hoop_at(h, g_clock + T1 + T2);
        float jx = clampf(bdx * 0.3f, -0.26f * h->R, 0.26f * h->R), jy = clampf(bdy * 0.25f, -0.2f * h->R, 0.2f * h->R);
        p->E = pg_v3(Ce.x + e1.x * jx + e2.x * jy + n.x * 3.5f, Ce.y + e2.y * jy + n.y * 3.5f, Ce.z + e2.z * jy + n.z * 3.5f);
        p->T1 = T1; p->T2 = T2;
        pt = p->E;
        if (kind == K_BANK) {
            PG_V3 Cb = hoop_at(h, g_clock + T1);
            float hw, y0, y1, bz;
            Hoop tmp = *h; tmp.c = Cb;
            board_rect(&tmp, &hw, &y0, &y1, &bz);
            p->B = pg_v3(Cb.x + clampf(bdx * 0.6f, -0.5f * h->R, 0.5f * h->R), Cb.y + clampf(0.55f * h->R + bdy * 0.3f, 0.3f * h->R, 1.3f * h->R), bz + cr + 0.6f);
            pt = p->B;
        }
    } else {
        float T1 = 0.75f;
        PG_V3 Cq = hoop_at(h, g_clock + T1);
        p->phi0 = PG_PI * 0.5f + pg_rand_range(-0.9f, 0.9f);
        float sg = pg_randf() < 0.5f ? -1.0f : 1.0f;
        p->rw = sg * pg_rand_range(5.4f, 6.6f);
        p->rT = kind == K_RIM_IN ? pg_rand_range(0.95f, 1.15f) : 0.5f;
        p->T1 = T1;
        PG_V3 rp = ring_pt(Cq, p->phi0, h->R - 3.0f);
        float up = 2.6f * h->R / 34.0f + 0.55f * cr + 1.0f;
        p->Q = pg_v3(rp.x + n.x * up, rp.y + n.y * up, rp.z + n.z * up);
        pt = p->Q;
    }
    p->tgt = pg_v3_sub(pt, pg_v3_scale(rd, MW_BALL_R * 0.5f));
    *hit = pt;
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < MAXH; i++) {
        const Hoop *h = &g_h[i];
        if (!h->on || h->appear < 0.9f) continue;
        float d = fabsf(h->c.x);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return pg_v3(0, 150, -150);
    const Hoop *h = &g_h[best];
    return pg_v3(h->c.x, h->c.y + 6.0f, h->c.z + 4.0f);
}

/* ------------------------------------------------------------------ drawing */
static void draw_net(const Hoop *h, bool detail)
{
    const int ns = detail ? NSEG : 6, nr = detail ? NRNG : 2;
    PG_Vertex vv[NRNG + 1][NSEG + 1];
    PG_Color tint = lerpc(C(250, 246, 236), C(255, 196, 110), h->glow * 0.8f);
    for (int k = 0; k <= nr; k++) {
        float t = (float)k / (float)nr;
        for (int i = 0; i <= ns; i++) {
            float phi = PG_TAU * (float)i / (float)ns;
            PG_V3 p = net_pt(h, t, phi), e2 = net_e2(t);
            PG_Vertex *v = &vv[k][i];
            v->x = p.x; v->y = p.y; v->z = p.z;
            v->nx = cosf(phi); v->ny = e2.y * sinf(phi); v->nz = e2.z * sinf(phi);
            v->u = (float)i / (float)ns; v->v = t;
            v->c = tint;
        }
    }
    for (int k = 0; k < nr; k++)
        for (int i = 0; i < ns; i++) {
            mw_tri(t_net, &vv[k][i], &vv[k][i + 1], &vv[k + 1][i + 1], PG3D_TWOSIDED);
            mw_tri(t_net, &vv[k][i], &vv[k + 1][i + 1], &vv[k + 1][i], PG3D_TWOSIDED);
        }
}

static PG_Color lit_rim(const Hoop *h)
{
    float k = h->lit;
    return lerpc(h->rim, C(255, 235, 170), k * 0.5f);
}


static void draw_hoop_front(const Hoop *h, bool detail)
{
    float e = sstep(0.0f, 1.0f, h->appear);
    if (e <= 0.02f) return;
    float k = h->R / 34.0f;
    PG_M4 mr = pg_m4_mul(pg_m4_translate(h->c.x, h->c.y, h->c.z), pg_m4_mul(pg_m4_rot_x(TILT), pg_m4_scale(k, k, k)));
    mw_mesh(detail ? (h->R0 < 30.0f ? g_rim_s : g_rim) : g_rim_lo, mw_tex(MW_TEX_PAINT), &mr, lit_rim(h), 0);
    /* the bracket where the rim is bolted to the board */
    if (detail) {
        PG_M4 mk = m_ts(pg_v3(h->c.x, h->c.y + h->R * ST - 1.5f, h->c.z - h->R * CT + 2.0f), h->R * 0.2f, 3.0f, 2.4f);
        mw_mesh(g_arm, mw_tex(MW_TEX_METAL), &mk, C(70, 70, 80), 0);
    }
    draw_net(h, detail);
    if (detail) {
        if (h->glow > 0.02f) {
            PG_V3 nc = net_center(h, 0.45f);
            float pulse = 0.85f + 0.15f * sinf(g_clock * 3.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), nc, h->R * 2.8f, h->R * 2.8f, 0, pg_rgba(255, 150, 50, (uint8_t)(110.0f * h->glow * pulse)), PG3D_ADDITIVE);
        }
        if (h->lit > 0.02f)
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), h->c, h->R * 2.6f, h->R * 2.6f, 0, pg_rgba(255, 210, 120, (uint8_t)(70.0f * h->lit * h->lit)), PG3D_ADDITIVE);
    }
}

static void draw_board(const Hoop *h)
{
    float e = sstep(0.0f, 1.0f, h->appear);
    if (e <= 0.02f) return;
    float hw, y0, y1, bz;
    board_rect(h, &hw, &y0, &y1, &bz);
    float hh = 0.5f * (y1 - y0), ym = 0.5f * (y0 + y1);
    PG_M4 mbk = m_ts(pg_v3(h->c.x, ym, bz - 2.5f), hw + 1.6f, hh + 1.6f, 2.5f);
    mw_mesh(g_bbox, mw_tex(MW_TEX_PAINT), &mbk, C(24, 22, 28), PG3D_BG);
    PG_M4 mq = m_ts(pg_v3(h->c.x, ym, bz + 0.3f), hw, hh, 1.0f);
    mw_mesh(g_bq, t_board, &mq, pg_rgb(255, 255, 255), PG3D_BG);
}

static void draw_stand(const Hoop *h)
{
    float e = sstep(0.0f, 1.0f, h->appear);
    if (e <= 0.02f) return;
    float hw, y0, y1, bz;
    board_rect(h, &hw, &y0, &y1, &bz);
    float zz = bz - 8.0f, yb = ramp_y(zz) - 2.0f, H = y0 - yb;
    if (H < 4.0f) return;
    PG_M4 m = m_ts(pg_v3(h->c.x, yb + 0.5f * H, zz), 1.0f, H, 1.0f);
    mw_mesh(g_pole, mw_tex(MW_TEX_METAL), &m, C(60, 60, 70), 0);
    mw_shadow(h->c.x, ramp_y(h->c.z) + 0.3f, h->c.z, h->R * 0.95f, 0.5f * e);
}

static void draw_bulbs(bool detail)
{
    int n = 0;
    for (int row = 0; row < (detail ? 2 : 1); row++)
        for (int i = 0; i < 15; i++) {
            PG_V3 p = pg_v3(-112.0f + 16.0f * (float)i, LAMP_Y + (row ? 10.5f : -10.5f), LAMP_Z - 3.5f);
            float k = 0.78f + 0.22f * sinf(g_clock * 3.2f - (float)(n++) * 0.7f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.6f, 4.6f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(214 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT | PG3D_NOFOG);
            if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 15.0f, 15.0f, 0, pg_rgba(255, 190, 90, (uint8_t)(110 * k)), PG3D_ADDITIVE);
        }
}

static void draw_lamps(bool detail)
{
    for (int i = 0; i < NLAMP; i++) {
        const Lamp *l = &g_lamp[i];
        PG_V3 p = pg_v3(-75.0f + 30.0f * (float)i, LAMP_Y, LAMP_Z);
        bool lit = l->lit && l->t >= 0;
        float pulse = 0.88f + 0.12f * sinf(g_clock * 2.6f + (float)i);
        float pop = lit ? 1.0f + 0.35f * expf(-l->t * 6.0f) : 1.0f;
        float rr = 8.6f * pop;
        if (detail) {
            PG_M4 m = m_ts(p, rr, rr, rr);
            mw_mesh(g_ballm_lo, t_ball, &m, lit ? pg_rgb(255, 255, 255) : C(74, 48, 42), lit ? PG3D_UNLIT : 0);
        } else {
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 17.0f, 17.0f, 0, lit ? C(255, 140, 30) : C(70, 46, 40), PG3D_UNLIT);
        }
        if (lit) {
            PG_Color c = l->col;
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 44.0f * pulse * pop, 44.0f * pulse * pop, 0, pg_rgba(c.r, c.g, c.b, 170), PG3D_ADDITIVE);
        } else if (detail) {
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 22.0f, 22.0f, 0, pg_rgba(255, 150, 60, 28), PG3D_ADDITIVE);
        }
    }
}

static void draw_set(bool detail)
{
    PG_M4 id = pg_m4_identity();
    PG_Color W = pg_rgb(255, 255, 255);
    /* BG, back to front */
    mw_mesh(g_back, t_case, &id, W, PG3D_BG | PG3D_TWOSIDED);
    PG_M4 mm = pg_m4_translate(0, LAMP_Y, -258.0f);
    mw_mesh(g_marq, t_marq, &mm, W, PG3D_BG);
    if (detail) {
        mw_mesh(g_wall[0], t_case, &id, W, PG3D_BG | PG3D_TWOSIDED);
        mw_mesh(g_wall[1], t_case, &id, W, PG3D_BG | PG3D_TWOSIDED);
    }
    mw_mesh(detail ? g_ramp : g_ramp_lo, t_ramp, &id, W, PG3D_BG | PG3D_TWOSIDED);
    int ord[MAXH], n = 0;
    for (int i = 0; i < MAXH; i++) if (g_h[i].on) ord[n++] = i;
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0 && g_h[ord[b]].c.z < g_h[ord[b - 1]].c.z; b--) { int s = ord[b]; ord[b] = ord[b - 1]; ord[b - 1] = s; }
    if (detail) for (int k = 0; k < n; k++) draw_stand(&g_h[ord[k]]);
    for (int k = 0; k < n; k++) draw_board(&g_h[ord[k]]);
    /* sorted */
    PG_M4 ml = pg_m4_translate(0, 90.0f, RAMP_Z0 + 2.0f);
    mw_mesh(g_lip, t_band, &ml, W, 0);
    for (int k = 0; k < n; k++) draw_hoop_front(&g_h[ord[k]], detail);
    draw_lamps(detail);
    draw_bulbs(detail);
    if (detail) {
        /* blue LED edges along the tops of the case sides, with a slow travelling glow (the arcade cabinets have them) */
        for (int s = 0; s < 2; s++)
            for (int i = 0; i < 12; i++) {
                float z = RAMP_Z0 + (RAMP_Z1 - RAMP_Z0) * (float)i / 11.0f;
                PG_V3 p = pg_v3((s ? 1.0f : -1.0f) * (WALL_X - 1.5f), wall_top(z) + 2.0f, z);
                float k = 0.6f + 0.4f * sinf(g_clock * 2.4f - (float)i * 0.55f);
                mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.5f, 4.5f, 0, pg_rgba((uint8_t)(120 + 60 * k), (uint8_t)(180 + 50 * k), 255, 255), PG3D_UNLIT | PG3D_NOFOG);
                mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 20.0f, 20.0f, 0, pg_rgba(60, 130, 255, (uint8_t)(120 * k)), PG3D_ADDITIVE);
            }
        for (int s = 0; s < 2; s++) {
            float x = s ? CAGE_X : -CAGE_X;
            mw_mesh(g_cage[s], t_cage, &id, W, PG3D_TWOSIDED);
            for (int k = 0; k < 3; k++) {
                PG_M4 mp = pg_m4_translate(x, 158.0f, -26.0f + (RAMP_Z1 + 26.0f) * 0.5f * (float)k);
                mw_mesh(g_post, mw_tex(MW_TEX_METAL), &mp, C(70, 70, 82), 0);
            }
            PG_M4 mr = m_ts(pg_v3(x, 230.0f, -144.0f), 1.0f, 1.0f, 118.0f);
            mw_mesh(g_rail, mw_tex(MW_TEX_METAL), &mr, C(70, 70, 82), 0);
        }
        /* a few spare balls in the back corner of the case */
        static const float bp[3][3] = { { -102.0f, 0.0f, -238.0f }, { -84.0f, 0.0f, -241.0f }, { -94.0f, 15.0f, -239.0f } };
        for (int i = 0; i < 3; i++) {
            float z = bp[i][2], y = ramp_y(z) + 9.1f + bp[i][1];
            PG_M4 m = pg_m4_mul(pg_m4_translate(bp[i][0], y, z), pg_m4_mul(pg_m4_rot_y(0.9f * (float)i), pg_m4_scale(9.1f, 9.1f, 9.1f)));
            mw_mesh(g_ballm_lo, t_ball, &m, W, 0);
        }
        mw_shadow(-93.0f, ramp_y(-239.0f) + 0.3f, -239.0f, 22.0f, 0.5f);
    }
}

static void draw(bool active)
{
    draw_set(active);
}

static void draw_ball(const MwBall *b)
{
    const Shot *s = NULL;
    intptr_t u = (intptr_t)b->user;
    if (u >= 2 && u - 2 < MW_MAX_BALLS) { const Shot *c = &g_s[u - 2]; if (c->used && c->serial == b->serial) s = c; }
    float dx = b->p.x, dy = b->p.y - 135.0f, dz = b->p.z - 150.0f;
    float vr = b->r * VIS * (0.55f + 0.45f * sstep(40.0f, 170.0f, sqrtf(dx * dx + dy * dy + dz * dz)));   /* a throw starts small in the hands and grows as it flies away */
    if (vr < 0.3f) return;
    const PG_Mesh *m = (dx * dx + dy * dy + dz * dz) < 190.0f * 190.0f ? g_ballm : g_ballm_lo;
    PG_M4 M = pg_m4_mul(pg_m4_translate(b->p.x, b->p.y, b->p.z),
              pg_m4_mul(pg_m4_rot_x(b->spin.x), pg_m4_mul(pg_m4_rot_y(b->spin.y), pg_m4_mul(pg_m4_rot_z(b->spin.z), pg_m4_scale(vr, vr, vr)))));
    mw_mesh(m, t_ball, &M, pg_rgb(255, 255, 255), 0);
    mw_shine(b->p, vr, 0.5f);
    float fy = -1.0f;
    if (b->p.z > RAMP_Z1 && b->p.z < RAMP_Z0 && fabsf(b->p.x) < WALL_X) fy = ramp_y(b->p.z);
    else if (b->p.z > -MW_COUNTER_D && b->p.z < 0) fy = MW_COUNTER_Y;
    if (fy >= 0) {
        float h = b->p.y - vr - fy;
        if (h > -3.0f && h < 160.0f) mw_shadow(b->p.x, fy + 0.4f, b->p.z, vr * (1.4f + h * 0.006f), 0.6f / (1.0f + h / 70.0f));
    }
    if (s && s->fire) {
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, vr * 3.4f, vr * 3.4f, 0, pg_rgba(255, 150, 40, 120), PG3D_ADDITIVE);
        for (int i = 0; i < s->ntr; i++) {
            float f = 1.0f - (float)i / 10.0f;
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), s->trail[i], vr * (1.2f + 1.6f * f), vr * (1.2f + 1.6f * f), 0, pg_rgba(255, (uint8_t)(110 + 90 * f), 40, (uint8_t)(150 * f)), PG3D_ADDITIVE);
        }
    }
}

static void enter(void) {}

const MwBooth mw_booth_hoops = {
    "hoops",
    { { 240, 130, 30, 255 }, { 40, 40, 50, 255 }, { 40, 50, 100, 255 }, { 170, 80, 20, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 135, 150 }, { 0, 150, -300 }, 50 }
};

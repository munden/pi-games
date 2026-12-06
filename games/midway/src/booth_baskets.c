/* booth_baskets.c - BASKET TOSS.
 *
 * A red backboard on a striped rental unit carries tilted round bushel baskets, mouths turned up and out to the
 * player (as in the photo of the real game).  A thrown ball that crosses a mouth falls INTO the basket and is
 * simulated for real in the basket's own frame (conical wall, floor, gravity): it knocks on the far wall, bounces
 * on the woven bottom and then
 *   - mostly STAYS (the lamp under the basket lights, a flag rises, the basket wobbles), or
 *   - near the rim springs back OUT in a lazy arc (boing) and drops to the counter: never a sad sound.
 * About three in four throws stay; after 30 s without a keeper every throw stays.
 * When all baskets hold a ball: prize, the baskets tip forward, pour their balls onto the ledge and the next round
 * pops up.  Rounds: four in a row, baskets swinging on a rail, three sizes with a small gold one high up
 * (confetti), baskets slowly nodding, five baskets in a 3 + 2 pyramid; from round 6 on the twists are mixed.
 * Now and then a squirrel pops out of an empty basket, chirps and tosses the ball back (that basket needs another).
 *
 * Booth space, cm.  No allocation after init, all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define MAXBK     5
#define RM       35.0f                 /* mouth radius at scale 1 (mouth 70 cm across: larger than life) */
#define RB       26.0f                 /* bottom radius */
#define HD       30.0f                 /* depth */
#define WALL_T    1.2f                 /* inner wall offset */
#define BOARD_Z (-182.0f)              /* front of the red board */
#define ALPHA0    0.873f               /* axis tilted 50 deg from vertical: mouth faces out and up */
#define LEDGE_Y   66.0f
#define KICK    250.0f                 /* spring-back speed along the axis, cm/s */
#define SEGS      14

enum { P_PLAY, P_WIN, P_POUR };
enum { C_NONE, C_FALL, C_STAY, C_POP, C_POUR, C_FADE };

typedef struct {
    float x0, y0, s, lx;               /* layout: mount x, y, scale, lamp x */
    bool  gold;
    float x, y, al, wob, wobv, pop, pop_d, ph;
    float lamp, flag, crit_t, ring;
    int   has;
    float R, Rb, H;
    PG_M4 m;                           /* mount frame, no scale */
    PG_V3 ex, ey, ez, o;
} Bk;

typedef struct {
    int      mode, bk, outcome;        /* outcome 0 stay, 1 spring out, 2 squirrel */
    PG_V3    pl, vl;                   /* basket frame */
    float    t, still, fade;
    uint32_t serial;
} Cap;

typedef struct { PG_V3 target; float ratio; } AimLog;

static Bk       g_bk[MAXBK];
static int      g_nb;
static Cap      g_cap[MW_MAX_BALLS];
static AimLog   g_log[16];
static int      g_log_n;
static int      g_outmark;

static PG_Mesh *g_outer, *g_inner, *g_outer_lo, *g_inner_lo, *g_ball, *g_quad_board, *g_quad_skirt, *g_quad_strip;
static PG_Mesh *g_pipe, *g_rail, *g_ledge, *g_bag, *g_post;
static PG_Tex   t_outer, t_inner, t_board, t_skirt;

static float g_clock, g_pt, g_nostay, g_win_t, g_pour;
static bool  g_active;
static int   g_round, g_phase;
static float g_swing, g_tilt, g_crit_cd;
static float g_seed;

/* ------------------------------------------------------------------ small helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static inline float fracf(float x) { return x - floorf(x); }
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
static PG_M4 m_ts(PG_V3 p, float s) { return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_scale(s, s, s)); }

/* ------------------------------------------------------------------ profiles and textures */
#define NO 8
#define NI 4
static float g_vo[NO];                  /* cumulative v along the outer profile */

static void outer_prof(float *p, bool lo)
{
    const float rmid = RB + (RM - RB) * 0.5f;
    const float a[NO][2] = { { 0.01f, 0 }, { RB, 0 }, { rmid, HD * 0.5f }, { RM, HD }, { RM + 1.3f, HD + 1.0f }, { RM + 0.8f, HD + 2.4f }, { RM - 1.8f, HD + 2.2f }, { RM - 1.8f, HD } };
    const float b[5][2] = { { 0.01f, 0 }, { RB, 0 }, { RM, HD }, { RM + 1.2f, HD + 2.0f }, { RM - 1.8f, HD + 2.0f } };
    if (lo) { for (int i = 0; i < 5; i++) { p[i * 2] = b[i][0]; p[i * 2 + 1] = b[i][1]; } }
    else    { for (int i = 0; i < NO; i++) { p[i * 2] = a[i][0]; p[i * 2 + 1] = a[i][1]; } }
}
static void inner_prof(float *p, bool lo)
{
    const float rmid = RB + (RM - RB) * 0.5f - WALL_T;
    const float a[NI][2] = { { RM - 1.8f, HD }, { rmid, HD * 0.5f }, { RB - WALL_T, 1.2f }, { 0.01f, 1.2f } };
    const float b[3][2] = { { RM - 1.8f, HD + 1.0f }, { RB - WALL_T, 1.2f }, { 0.01f, 1.2f } };
    if (lo) { for (int i = 0; i < 3; i++) { p[i * 2] = b[i][0]; p[i * 2 + 1] = b[i][1]; } }
    else    { for (int i = 0; i < NI; i++) { p[i * 2] = a[i][0]; p[i * 2 + 1] = a[i][1]; } }
}

static float slat_tone(int slat, float fx, float v, float seed)
{
    float k = 0.90f + 0.16f * rn(slat, 3, (uint32_t)seed);
    float grain = 0.95f + 0.05f * sinf(v * 70.0f + (float)slat * 3.1f) + 0.04f * (rn(slat, (int)(v * 90.0f), 7) - 0.5f);
    float e = fminf(fx, 1.0f - fx);
    float edge = 0.88f + 0.12f * sstep(0.06f, 0.30f, e);
    return k * grain * edge;
}

static PG_Tex paint_outer(void)         /* pale slats with gaps, two hoops, darker rim, radial bottom */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    float v1 = g_vo[1], v3 = g_vo[3];
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float u = (float)x / 128.0f, v = ((float)y + 0.5f) / 128.0f;
            float r, g, b;
            if (v < v1) {                                           /* the bottom disc: radial slats */
                float su = u * 20.0f; int s = (int)floorf(su); float fx = su - (float)s;
                float k = slat_tone(s, fx, v, 11) * 0.84f;
                if (fx < 0.12f) { r = 96; g = 64; b = 32; } else { r = 232 * k; g = 192 * k; b = 124 * k; }
            } else if (v <= v3) {                                   /* the wall */
                float f = (v - v1) / (v3 - v1);
                float su = u * 20.0f; int s = (int)floorf(su); float fx = su - (float)s;
                float k = slat_tone(s, fx, v, 5) * (0.88f + 0.12f * cosf(PG_TAU * (u - 0.25f))) * (0.90f + 0.10f * (v - v1) / (v3 - v1));
                if (fx < 0.09f || fx > 0.97f) { r = 150; g = 104; b = 56; }
                else { r = 285 * k; g = 252 * k; b = 186 * k; }
                bool h1 = f > 0.10f && f < 0.20f, h2 = f > 0.80f && f < 0.90f;
                if (h1 || h2) {                                     /* a stapled hoop band */
                    float hf = h1 ? (f - 0.10f) / 0.10f : (f - 0.80f) / 0.10f;
                    float hk = 0.78f + 0.22f * sinf(hf * PG_PI);
                    hk *= 0.94f + 0.06f * sinf(u * 220.0f);
                    r = 214 * hk; g = 160 * hk; b = 92 * hk;
                    if (hf < 0.12f || hf > 0.9f) { r *= 0.62f; g *= 0.62f; b *= 0.62f; }
                    float nx = fracf(u * 10.0f) - 0.5f, ny = hf - 0.5f;
                    if (nx * nx * 6.0f + ny * ny * 40.0f < 0.16f) { r = 120; g = 124; b = 130; }
                }
            } else {                                                /* the rim */
                float rf = (v - v3) / (1.0f - v3);
                float k = 0.82f + 0.2f * sinf(rf * PG_PI) + 0.04f * (rn(x / 3, y, 9) - 0.5f);
                r = 214 * k; g = 160 * k; b = 92 * k;
            }
            im->px[y * 128 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_inner(void)         /* darker slats, shadow towards the woven bottom */
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float u = (float)x / 128.0f, v = ((float)y + 0.5f) / 64.0f;
            float r, g, b;
            if (v < 0.56f) {
                float su = u * 20.0f; int s = (int)floorf(su); float fx = su - (float)s;
                float k = slat_tone(s, fx, v, 17) * (0.98f - 0.50f * v) * (0.82f + 0.18f * cosf(PG_TAU * (u - 0.75f)));
                if (fx < 0.10f) k *= 0.55f;
                r = 214 * k; g = 164 * k; b = 104 * k;
            } else {                                                /* woven floor, deep in the shade */
                float w = (float)(((x / 4) + (y / 4)) & 1);
                float k = (0.46f + 0.07f * w) * (0.92f + 0.12f * rn(x, y, 3));
                r = 214 * k; g = 160 * k; b = 100 * k;
            }
            im->px[y * 128 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_board(void)         /* glossy red paint, cream pinstripe, painted star rows */
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float k = 0.94f + 0.05f * sinf((float)y * 1.7f + (float)x * 0.06f) + 0.05f * (rn(x, y, 4) - 0.5f);
            float dx = ((float)x - 63.5f) / 64.0f, dy = ((float)y - 31.5f) / 32.0f;
            k *= 1.0f - 0.38f * clampf(dx * dx * 0.5f + dy * dy * 0.7f, 0, 1.2f);
            float r = 190 * k, g = 30 * k, b = 34 * k;
            int e = x < y ? x : y;
            e = e < 127 - x ? e : 127 - x;
            e = e < 63 - y ? e : 63 - y;
            if (e >= 3 && e <= 4) { r = 240; g = 222; b = 176; }
            else if (e == 6) { r *= 0.55f; g *= 0.55f; b *= 0.55f; }
            if (rn(x, y, 29) > 0.992f) { r += 40; g += 30; b += 30; }      /* chips */
            im->px[y * 128 + x] = px3(r, g, b);
        }
    for (int i = 0; i < 7; i++) {
        pg_img_star(im, 10.0f + 18.0f * (float)i, 12.0f, 4.6f, 2.0f, 5, 0.0f, px3(240, 222, 176));
        pg_img_star(im, 10.0f + 18.0f * (float)i, 52.0f, 4.6f, 2.0f, 5, 0.0f, px3(240, 222, 176));
    }
    return finish(im);
}

static PG_Tex paint_skirt(void)         /* red and white tent stripes, soft pleats */
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            bool red = ((x / 4) & 1) == 0;
            float k = 0.90f + 0.10f * sinf((float)x * 0.78f) + 0.06f * (rn(x, y, 6) - 0.5f);
            if (y < 3) k *= 0.82f;
            if (y > 28) k *= 0.80f;
            float r = red ? 208 : 242, g = red ? 34 : 238, b = red ? 38 : 228;
            im->px[y * 64 + x] = px3(r * k, g * k, b * k);
        }
    return finish(im);
}

/* ------------------------------------------------------------------ frames */
static void bk_frame(Bk *k)
{
    float wz = 0.05f * k->wob;
    PG_M4 m = pg_m4_mul(pg_m4_translate(k->x, k->y, BOARD_Z + 19.0f * k->s + 0.0f),
              pg_m4_mul(pg_m4_rot_z(wz), pg_m4_rot_x(k->al)));
    k->m = m;
    k->ex = pg_v3(m.m[0], m.m[1], m.m[2]);
    k->ey = pg_v3(m.m[4], m.m[5], m.m[6]);
    k->ez = pg_v3(m.m[8], m.m[9], m.m[10]);
    k->o  = pg_v3(m.m[12], m.m[13], m.m[14]);
}
static PG_V3 to_local(const Bk *k, PG_V3 p)
{
    PG_V3 d = pg_v3_sub(p, k->o);
    return pg_v3(pg_v3_dot(d, k->ex), pg_v3_dot(d, k->ey), pg_v3_dot(d, k->ez));
}
static PG_V3 dir_local(const Bk *k, PG_V3 d) { return pg_v3(pg_v3_dot(d, k->ex), pg_v3_dot(d, k->ey), pg_v3_dot(d, k->ez)); }
static PG_V3 dir_world(const Bk *k, PG_V3 l)
{
    return pg_v3_add(pg_v3_add(pg_v3_scale(k->ex, l.x), pg_v3_scale(k->ey, l.y)), pg_v3_scale(k->ez, l.z));
}
static PG_V3 to_world(const Bk *k, PG_V3 l) { return pg_v3_add(k->o, dir_world(k, l)); }
static PG_V3 mouth(const Bk *k) { return pg_v3_add(k->o, pg_v3_scale(k->ey, k->H)); }

/* ------------------------------------------------------------------ rounds */
static const struct { int n; float x[5], y[5], s[5], lx[5]; } LAY[5] = {
    { 4, { -114, -38, 38, 114 }, { 122, 122, 122, 122 }, { 1, 1, 1, 1 }, { -114, -38, 38, 114 } },
    { 4, { -100, -33.3f, 33.3f, 100 }, { 122, 122, 122, 122 }, { 0.94f, 0.94f, 0.94f, 0.94f }, { -100, -33.3f, 33.3f, 100 } },
    { 4, { -105, 105, 0, 0 }, { 122, 122, 100, 166 }, { 1, 1, 0.78f, 0.55f }, { -105, 105, -20, 20 } },
    { 4, { -114, -38, 38, 114 }, { 122, 122, 122, 122 }, { 1, 1, 1, 1 }, { -114, -38, 38, 114 } },
    { 5, { -88, -44, 0, 44, 88 }, { 160, 100, 160, 100, 160 }, { 0.72f, 0.72f, 0.72f, 0.72f, 0.72f }, { -88, -44, 0, 44, 88 } },
};

static void setup_round(bool fresh)
{
    int idx = g_round % 5;
    g_nb = LAY[idx].n;
    g_swing = (idx == 1 || (g_round >= 5 && idx == 4)) ? 18.0f : 0.0f;
    g_tilt  = (idx == 3 || (g_round >= 5 && idx == 0)) ? 0.20f : 0.0f;
    for (int i = 0; i < g_nb; i++) {
        Bk *k = &g_bk[i];
        k->x0 = LAY[idx].x[i]; k->y0 = LAY[idx].y[i]; k->s = LAY[idx].s[i]; k->lx = LAY[idx].lx[i];
        k->gold = idx == 2 && i == 3;
        k->R = RM * k->s; k->Rb = RB * k->s; k->H = HD * k->s;
        k->ph = 0.9f * (float)i;
        k->x = k->x0; k->y = k->y0; k->al = ALPHA0;
        k->wob = 0; k->wobv = 0; k->has = 0; k->flag = 0; k->lamp = 0; k->crit_t = -1; k->ring = 0;
        k->pop = fresh ? 1.0f : (i == 0 ? 0.001f : 0.0f);
        k->pop_d = fresh ? 0.0f : 0.15f * (float)i;
        bk_frame(k);
    }
    g_win_t = 0; g_nostay = 0; g_log_n = 0;
}

/* ------------------------------------------------------------------ ball capture and the in-basket simulation */
static inline MwBall *ball_of(const Cap *c) { return &mw_balls()[c - g_cap]; }

static PG_V3 cap_world(const Cap *c) { return to_world(&g_bk[c->bk], c->pl); }

static void cap_release(Cap *c, bool boing)
{
    MwBall *b = ball_of(c);
    Bk *k = &g_bk[c->bk];
    b->p = to_world(k, c->pl);
    b->v = dir_world(k, c->vl);
    b->held = false; b->user = &g_outmark; b->hits = 1;
    c->mode = C_NONE;    if (boing && g_active) pg_sfx_boing(0.42f, 1.05f + 0.25f * pg_randf());
}

static void fade_oldest(int bk)                  /* bk < 0: the oldest of all */
{
    int best = -1; uint32_t os = 0xFFFFFFFFu;
    for (int i = 0; i < MW_MAX_BALLS; i++)
        if (g_cap[i].mode == C_STAY && (bk < 0 || g_cap[i].bk == bk) && g_cap[i].serial < os) { os = g_cap[i].serial; best = i; }
    if (best >= 0) { g_cap[best].mode = C_FADE; g_cap[best].fade = 0; }
}

static void settle(Cap *c)
{
    Bk *k = &g_bk[c->bk];
    c->mode = C_STAY; c->vl = pg_v3(0, 0, 0);
    PG_V3 w = cap_world(c);
    g_nostay = 0;
    k->wobv += 4.0f;
    if (!k->has) {
        k->has = 1;
        if (g_active) {
            mw_cheer(w);
            mw_fx_stars(mouth(k), 10, k->gold ? C(255, 220, 90) : C(255, 236, 160));
            if (k->gold) { mw_fx_confetti(mouth(k), 34); pg_sfx_sparkle(0.35f); }
        }
    } else if (g_active) mw_fx_puff(w, 14.0f, C(255, 240, 210));
    int cnt = 0, tot = 0;
    for (int i = 0; i < MW_MAX_BALLS; i++)
        if (g_cap[i].mode == C_STAY) { tot++; if (g_cap[i].bk == c->bk) cnt++; }
    if (cnt > 4) fade_oldest(c->bk);
    else if (tot > 6) fade_oldest(-1);
}

static bool cap_sub(Cap *c, float dt)            /* one substep; false once the ball has left */
{
    Bk *k = &g_bk[c->bk];
    MwBall *b = ball_of(c);
    const float br = MW_BALL_R;
    const float Rm = k->R, Rb = k->Rb, H = k->H;
    const float L = sqrtf(H * H + (Rm - Rb) * (Rm - Rb));
    PG_V3 gl = dir_local(k, pg_v3(0, MW_GRAVITY, 0));
    bool pour = c->mode == C_POUR, stay = c->mode == C_FALL && c->outcome == 0;
    if (c->mode == C_FALL) { gl.x *= 0.3f; gl.z *= 0.3f; }          /* the soft weave slows sideways drift */
    c->vl = pg_v3_add(c->vl, pg_v3_scale(gl, dt));
    if (c->mode == C_FALL) c->vl = pg_v3_scale(c->vl, expf(-1.0f * dt));
    c->pl = pg_v3_add(c->pl, pg_v3_scale(c->vl, dt));
    if (c->pl.y < H + 0.5f) {                                       /* the conical wall */
        float rho = sqrtf(c->pl.x * c->pl.x + c->pl.z * c->pl.z);
        float rw = Rb + (Rm - Rb) * clampf(c->pl.y / H, 0, 1) - WALL_T;
        float dist = (rw - rho) * H / L;
        if (dist < br) {
            float ex = rho > 1e-3f ? c->pl.x / rho : 1.0f, ez = rho > 1e-3f ? c->pl.z / rho : 0.0f;
            PG_V3 n = pg_v3(ex * (-H / L), (Rm - Rb) / L, ez * (-H / L));
            c->pl = pg_v3_add(c->pl, pg_v3_scale(n, br - dist));
            float vn = pg_v3_dot(c->vl, n);
            if (vn < 0) {
                c->vl = pg_v3_scale(pg_v3_sub(c->vl, pg_v3_scale(n, 1.18f * vn)), 0.86f);
                if (-vn > 45.0f && g_active) { mw_snd_knock_wood(-vn); k->wobv += clampf(-vn / 300.0f, 0, 2.0f); }
            }
        }
    }
    bool onfloor = false;
    if (c->pl.y < br) {                                             /* the woven bottom */
        c->pl.y = br;
        if (c->vl.y < 0) {
            float vn = -c->vl.y;
            if (c->outcome != 0 && c->mode == C_FALL && vn > 2.0f) {        /* springs back out */
                c->vl = pg_v3(c->vl.x * 0.12f, KICK, c->vl.z * 0.12f);
                c->mode = C_POP;                if (c->outcome == 2) {
                    k->crit_t = 0;
                    if (g_active) {
                        pg_tone(PG_WAVE_SINE, 760.0f, 1080.0f, 110.0f, 0.34f);
                        pg_tone(PG_WAVE_SINE, 900.0f, 1250.0f, 120.0f, 0.30f);
                    }
                }
                if (g_active) { mw_snd_knock_wood(vn); k->wobv += 1.5f; }
            } else {
                c->vl.y = vn * (pour ? 0.3f : 0.18f);
                if (vn > 45.0f && g_active) { mw_snd_knock_wood(vn); k->wobv += clampf(vn / 400.0f, 0, 1.5f); }
                if (vn < 40.0f) c->vl.y = 0;
            }
        }
        onfloor = true;
    }
    if (onfloor && c->mode != C_POP) {
        float kd = expf((pour ? -1.2f : -9.0f) * dt);
        c->vl.x *= kd; c->vl.z *= kd;
        if (stay) {                                  /* the weave grips the ball: it stays where it landed */
            c->vl.x -= gl.x * dt; c->vl.z -= gl.z * dt;
            if (c->vl.y < 0) c->vl.y = 0;
        }
    }
    if (c->mode == C_FALL || c->mode == C_POP) {                    /* resting balls in the same basket */
        for (int j = 0; j < MW_MAX_BALLS; j++) {
            const Cap *o = &g_cap[j];
            if (o == c || o->mode != C_STAY || o->bk != c->bk) continue;
            PG_V3 d = pg_v3_sub(c->pl, o->pl);
            float dd = pg_v3_len(d);
            if (dd < 2.0f * br && dd > 1e-3f) {
                PG_V3 n = pg_v3_scale(d, 1.0f / dd);
                c->pl = pg_v3_add(c->pl, pg_v3_scale(n, 2.0f * br - dd));
                float vn = pg_v3_dot(c->vl, n);
                if (vn < 0) { c->vl = pg_v3_sub(c->vl, pg_v3_scale(n, 1.3f * vn)); if (-vn > 50.0f && g_active) mw_snd_knock_wood(-vn * 0.7f); }
            }
        }
    }
    if (c->pl.y > H + br + 2.0f && c->vl.y > 0) { cap_release(c, c->mode == C_POP && c->outcome == 1); return false; }
    b->p = to_world(k, c->pl);
    if (stay && onfloor) {
        float sp = pg_v3_len(c->vl);
        c->still = sp < 9.0f ? c->still + dt : 0;
        if (c->still > 0.16f) { settle(c); return false; }
    }
    return true;
}

static void cap_tick(int ci)
{
    Cap *c = &g_cap[ci];
    if (c->mode == C_NONE) return;
    MwBall *b = &mw_balls()[ci];
    if (!b->live || b->user != c || b->serial != c->serial) { c->mode = C_NONE; return; }
    Bk *k = &g_bk[c->bk];
    if (c->mode == C_FADE) {
        c->fade += PG_DT / 0.45f;
        b->p = to_world(k, c->pl);
        if (c->fade >= 1.0f) { b->live = false; b->held = false; b->user = NULL; c->mode = C_NONE; }
        return;
    }
    if (c->mode == C_STAY) { b->p = to_world(k, c->pl); return; }
    c->t += PG_DT;
    if (c->t > 3.5f && c->mode == C_FALL) { settle(c); return; }       /* never stuck */
    for (int s = 0; s < 4; s++) {
        if (c->mode == C_NONE) return;
        if (!cap_sub(c, PG_DT / 4.0f)) return;
        if (c->mode == C_NONE || c->mode == C_STAY) return;
    }
    if (c->mode == C_POUR && c->t > 2.6f) cap_release(c, false);
}

/* ------------------------------------------------------------------ aim, hint, ball */
static float rnd_serial(uint32_t s) { return (float)(((s * 2654435761u) >> 8) & 0xFFFF) / 65535.0f; }

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (g_phase != P_PLAY) return false;
    int best = -1; float br = 1e9f; PG_V3 bq = pg_v3(0, 0, 0), bc = bq;
    for (int i = 0; i < g_nb; i++) {
        const Bk *k = &g_bk[i];
        if (k->pop < 0.9f) continue;
        PG_V3 c = mouth(k);
        float den = pg_v3_dot(rd, k->ey);
        if (den > -0.2f) continue;
        float t = pg_v3_dot(pg_v3_sub(c, ro), k->ey) / den;
        if (t < 30.0f) continue;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
        PG_V3 d = pg_v3_sub(q, c);
        float ratio = pg_v3_len(d) / k->R;
        if (ratio > 1.3f || ratio >= br) continue;
        best = i; br = ratio; bq = d; bc = c;
    }
    if (best < 0) return false;
    const Bk *k = &g_bk[best];
    float lim = 0.62f * k->R, l = pg_v3_len(bq);
    if (l > lim) bq = pg_v3_scale(bq, lim / l);
    PG_V3 tgt = pg_v3_add(pg_v3_add(bc, bq), pg_v3_scale(rd, 5.0f));       /* a little inside the mouth */
    *hit = pg_v3_add(tgt, pg_v3_scale(rd, MW_BALL_R * 0.5f));
    g_log[g_log_n & 15] = (AimLog){ tgt, br };
    g_log_n++;
    return true;
}

static PG_V3 hint(void)
{
    for (int i = 0; i < g_nb; i++)
        if (!g_bk[i].has && g_bk[i].pop > 0.9f) return mouth(&g_bk[i]);
    return g_nb > 0 ? mouth(&g_bk[0]) : pg_v3(0, 140, -150);
}

static void capture(MwBall *b, int bi, PG_V3 pl)
{
    Bk *k = &g_bk[bi];
    int ci = (int)(b - mw_balls());
    Cap *c = &g_cap[ci];
    float ratio = 0.5f;
    float bd = 4.0f;
    for (int i = 0; i < 16 && i < g_log_n; i++) {
        float d = pg_v3_len(pg_v3_sub(g_log[i].target, b->aim));
        if (d < bd) { bd = d; ratio = g_log[i].ratio; }
    }
    float ps = ratio < 0.8f ? 1.0f : ratio < 1.0f ? 0.80f : 0.45f;
    if (g_nostay > 30.0f) ps = 1.0f;                                 /* nothing stays for a while: be kind */
    float r = rnd_serial(b->serial);
    int out = r < ps ? 0 : 1;
    if (out == 0 && g_round >= 1 && !k->has && g_crit_cd <= 0 && k->crit_t < 0 && rnd_serial(b->serial + 77u) < 0.22f && !k->gold) {
        out = 2; g_crit_cd = 25.0f;
    }
    memset(c, 0, sizeof *c);
    c->mode = C_FALL; c->bk = bi; c->outcome = out; c->pl = pl;
    c->vl = pg_v3_scale(dir_local(k, b->v), 0.4f); c->serial = b->serial;
    b->held = true; b->user = c; b->hits++;
    if (g_active) mw_snd_knock_wood(pg_v3_len(b->v) * 0.35f);
    k->wobv += 1.5f;
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    if (!b->live || b->held) return;
    if (b->user == NULL && g_phase == P_PLAY) {
        for (int i = 0; i < g_nb; i++) {
            Bk *k = &g_bk[i];
            if (k->pop < 0.95f) continue;
            PG_V3 pl = to_local(k, b->p);
            if (pl.y > 0 && pl.y < k->H) {
                float rho = sqrtf(pl.x * pl.x + pl.z * pl.z);
                float rw = k->Rb + (k->R - k->Rb) * pl.y / k->H - WALL_T;
                if (rho < rw - 1.5f) { capture(b, i, pl); return; }
            }
        }
    }
    /* things that are not mouths: the basket bodies, the red board, the ledge */
    for (int i = 0; i < g_nb && b->user == NULL; i++) {
        const Bk *k = &g_bk[i];
        if (k->pop < 0.95f) continue;
        PG_V3 c = pg_v3_add(k->o, pg_v3_scale(k->ey, 0.15f * k->H));
        mw_ball_vs_sphere(b, c, 0.40f * k->R, 0.45f, NULL);
    }
    mw_ball_vs_box(b, pg_v3(-160, 60, -196), pg_v3(160, 245, BOARD_Z), 0.40f, NULL);
    mw_ball_vs_box(b, pg_v3(-155, 58, -186), pg_v3(155, LEDGE_Y, -142), 0.50f, NULL);
}

/* ------------------------------------------------------------------ update */
static void pose(Bk *k, float t)
{
    float dt = PG_DT;
    if (k->pop_d > 0) { k->pop_d -= dt; if (k->pop_d <= 0) { k->pop_d = 0; k->pop = 0.001f; } }
    else if (k->pop < 1.0f && k->pop > 0) k->pop = fminf(1.0f, k->pop + dt / 0.5f);
    k->wobv += (-70.0f * k->wob - 3.2f * k->wobv) * dt; k->wob += k->wobv * dt;
    k->x = k->x0 + g_swing * sinf(t * 0.9f);
    k->y = k->y0;
    float pourk = g_pour * 0.55f * PG_PI;
    k->al = ALPHA0 + g_tilt * sinf(t * 0.8f + k->ph) + 0.012f * sinf(t * 0.7f + k->ph * 2.0f) + pourk;
    if (g_pour > 0.02f && g_pour < 0.98f) k->wob += 0.0f;
    bk_frame(k);
}

static void update(bool active)
{
    g_clock += PG_DT;
    g_active = active;
    if (g_crit_cd > 0) g_crit_cd -= PG_DT;
    for (int i = 0; i < g_nb; i++) pose(&g_bk[i], g_clock);
    for (int i = 0; i < g_nb; i++) {
        Bk *k = &g_bk[i];
        float lt = k->has ? 1.0f : 0.0f;
        k->lamp += (lt - k->lamp) * 6.0f * PG_DT;
        k->flag += ((k->has ? 1.0f : 0.0f) - k->flag) * 4.0f * PG_DT;
        k->ring += (lt - k->ring) * 3.0f * PG_DT;
        if (k->crit_t >= 0) { k->crit_t += PG_DT; if (k->crit_t > 2.0f) k->crit_t = -1; }
    }
    if (!active) return;

    for (int i = 0; i < MW_MAX_BALLS; i++) cap_tick(i);

    switch (g_phase) {
    case P_PLAY: {
        g_nostay += PG_DT;
        bool all = g_nb > 0;
        for (int i = 0; i < g_nb; i++) if (!g_bk[i].has || g_bk[i].pop < 0.99f) all = false;
        if (all) {
            g_win_t += PG_DT;
            if (g_win_t > 1.0f) {
                mw_prize(pg_v3(0, 150, -150));
                g_phase = P_WIN; g_pt = 0;
            }
        } else g_win_t = 0;
    } break;
    case P_WIN:
        g_pt += PG_DT;
        if (g_pt > 0.6f && !mw_prize_busy()) {
            g_phase = P_POUR; g_pt = 0;
            for (int i = 0; i < MW_MAX_BALLS; i++)
                if (g_cap[i].mode == C_STAY || g_cap[i].mode == C_FADE) { g_cap[i].mode = C_POUR; g_cap[i].t = 0; g_cap[i].vl = pg_v3(0, 0, 0); }
            pg_sfx_whoosh(0.25f);
        }
        break;
    case P_POUR:
        g_pt += PG_DT;
        if (g_pt < 1.5f) g_pour = sstep(0.0f, 1.5f, g_pt);
        else if (g_pt < 2.1f) g_pour = 1.0f;
        else g_pour = 1.0f - sstep(2.1f, 2.9f, g_pt);
        if (g_pt > 3.0f) {
            for (int i = 0; i < MW_MAX_BALLS; i++) if (g_cap[i].mode != C_NONE) cap_release(&g_cap[i], false);
            g_pour = 0;
            g_round++;
            setup_round(false);
            g_phase = P_PLAY;
        }
        break;
    }
}

/* ------------------------------------------------------------------ drawing */
static void quad_tri(PG_V3 a, PG_V3 b, PG_V3 c, PG_Color col)
{
    PG_Vertex v[3];
    PG_V3 p[3] = { a, b, c };
    for (int i = 0; i < 3; i++) { v[i].x = p[i].x; v[i].y = p[i].y; v[i].z = p[i].z; v[i].nx = 0; v[i].ny = 0; v[i].nz = 1; v[i].u = 0.5f; v[i].v = 0.5f; v[i].c = col; }
    mw_tri(pg3d_white(), &v[0], &v[1], &v[2], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
}

static void draw_unit(bool active)
{
    PG_M4 m;
    PG_Tex paint = mw_tex(MW_TEX_PAINT);
    m = pg_m4_translate(0, 161.0f, BOARD_Z - 0.2f);
    mw_mesh(g_quad_board, t_board, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = pg_m4_translate(0, 75.0f, BOARD_Z + 0.4f);                             /* black strip under the board */
    mw_mesh(g_quad_strip, paint, &m, C(34, 30, 34), PG3D_BG);
    m = pg_m4_translate(0, 86.4f, BOARD_Z + 0.6f);                             /* gold piping */
    mw_mesh(g_pipe, paint, &m, C(226, 170, 60), PG3D_BG);
    m = pg_m4_translate(0, 32.0f, -150.0f);                                    /* striped skirt in front */
    mw_mesh(g_quad_skirt, t_skirt, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = pg_m4_translate(0, LEDGE_Y - 4.0f, -164.0f);                           /* ledge */
    mw_mesh(g_ledge, mw_tex(MW_TEX_WOOD_DARK), &m, C(220, 190, 170), PG3D_BG);
    if (g_swing > 0.0f) {                                                      /* the rail the baskets ride on */
        m = pg_m4_translate(0, g_bk[0].y0 + 1.0f, BOARD_Z + 2.5f);
        mw_mesh(g_rail, mw_tex(MW_TEX_METAL), &m, C(200, 200, 215), PG3D_BG);
    }
    /* lamps, flags: one per basket, on the black strip */
    for (int i = 0; i < g_nb; i++) {
        const Bk *k = &g_bk[i];
        if (k->pop < 0.3f) continue;
        PG_V3 lp = pg_v3(k->lx, 75.0f, BOARD_Z + 5.0f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(lp.x, lp.y, BOARD_Z + 1.2f), 17.0f, 17.0f, 0, C(70, 50, 24), PG3D_BG);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(lp.x, lp.y, BOARD_Z + 1.4f), 14.0f, 14.0f, 0, C(150, 110, 40), PG3D_BG);
        PG_M4 lm = m_ts(lp, 4.6f);
        PG_Color lc = k->lamp > 0.5f ? C(255, 226, 120) : C(104, 72, 30);
        mw_mesh(g_ball, mw_tex(MW_TEX_GLASS), &lm, lc, k->lamp > 0.5f ? PG3D_UNLIT : 0);
        if (k->lamp > 0.02f && active) {
            float br = 0.82f + 0.18f * sinf(g_clock * 2.0f + k->ph);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), lp, 40.0f * k->lamp, 40.0f * k->lamp, 0, pg_rgba(255, 210, 100, (uint8_t)(200 * k->lamp * br)), PG3D_ADDITIVE);
        }
        if (k->flag > 0.04f) {                                                 /* a pennant climbs its pole */
            float h = 24.0f * k->flag, bx = lp.x + 9.0f, z = BOARD_Z + 3.5f;
            quad_tri(pg_v3(bx - 0.7f, 78.0f, z), pg_v3(bx + 0.7f, 78.0f, z), pg_v3(bx + 0.7f, 78.0f + h, z), C(230, 230, 236));
            quad_tri(pg_v3(bx - 0.7f, 78.0f, z), pg_v3(bx + 0.7f, 78.0f + h, z), pg_v3(bx - 0.7f, 78.0f + h, z), C(230, 230, 236));
            float fl = 1.5f * sinf(g_clock * 3.0f + k->ph);
            quad_tri(pg_v3(bx, 78.0f + h, z), pg_v3(bx, 78.0f + h - 9.0f * k->flag, z), pg_v3(bx + 13.0f * k->flag, 78.0f + h - 4.5f * k->flag + fl, z), k->gold ? C(255, 214, 60) : C(255, 196, 40));
        }
    }
    /* sandbags on the ledge, a spare ball bucket's worth of colour */
    for (int s = 0; s < 2; s++) {
        m = pg_m4_translate(s ? 134.0f : -134.0f, LEDGE_Y + 6.0f, -168.0f);
        mw_mesh(g_bag, mw_tex(MW_TEX_CANVAS), &m, C(210, 44, 40), 0);
        mw_shadow(s ? 134.0f : -134.0f, LEDGE_Y + 0.4f, -168.0f, 20.0f, 0.5f);
    }
}

static const uint8_t BCOL[4][3] = { { 236, 52, 46 }, { 48, 112, 240 }, { 255, 200, 30 }, { 50, 190, 90 } };

static void draw_caps(void)
{
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        const Cap *c = &g_cap[i];
        if (c->mode == C_NONE) continue;
        const MwBall *b = &mw_balls()[i];
        if (!b->live) continue;
        float sc = c->mode == C_FADE ? 1.0f - sstep(0, 1, c->fade) : 1.0f;
        PG_V3 p = cap_world(c);
        float r = MW_BALL_R * sc;
        PG_M4 M = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z),
                  pg_m4_mul(pg_m4_rot_x(b->spin.x), pg_m4_mul(pg_m4_rot_y(b->spin.y), pg_m4_mul(pg_m4_rot_z(b->spin.z), pg_m4_scale(r, r, r)))));
        const uint8_t *cc = BCOL[b->color & 3];
        mw_mesh(g_ball, mw_tex(MW_TEX_RUBBER), &M, pg_rgb(cc[0], cc[1], cc[2]), 0);
        mw_shine(p, r, 0.6f);
    }
}

static void draw_critter(const Bk *k)
{
    float T = k->crit_t;
    if (T < 0) return;
    float h = sstep(0.0f, 0.4f, T) * (1.0f - sstep(1.5f, 1.95f, T));
    if (h <= 0.01f) return;
    float bob = 1.0f + 0.04f * sinf(T * 9.0f);
    float s = k->s;
    PG_V3 lc = pg_v3(0, k->H * 0.15f + h * (k->H * 0.95f), 0);
    PG_V3 hc = to_world(k, lc);
    PG_Tex fur = mw_tex(MW_TEX_FELT);
    PG_Color brown = C(168, 108, 56);
    PG_M4 m = pg_m4_mul(pg_m4_translate(hc.x, hc.y, hc.z), pg_m4_scale(10.5f * s * bob, 9.5f * s * bob, 9.5f * s));
    mw_mesh(g_ball, fur, &m, brown, 0);
    for (int e = -1; e <= 1; e += 2) {
        PG_V3 ep = pg_v3(hc.x + (float)e * 7.0f * s, hc.y + 8.0f * s * bob, hc.z - 1.0f * s);
        m = pg_m4_mul(pg_m4_translate(ep.x, ep.y, ep.z), pg_m4_scale(3.6f * s, 4.8f * s, 2.4f * s));
        mw_mesh(g_ball, fur, &m, C(142, 88, 44), 0);
        PG_V3 pw = pg_v3(hc.x + (float)e * 6.0f * s, hc.y - 8.0f * s, hc.z + 8.0f * s);   /* paws on the rim */
        m = pg_m4_mul(pg_m4_translate(pw.x, pw.y, pw.z), pg_m4_scale(3.4f * s, 3.0f * s, 3.4f * s));
        mw_mesh(g_ball, fur, &m, C(190, 130, 76), 0);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(hc.x + (float)e * 4.2f * s, hc.y + 2.0f * s, hc.z + 9.4f * s), 3.6f * s, 3.8f * s, 0, C(24, 18, 16), PG3D_UNLIT);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(hc.x + (float)e * 4.2f * s - 0.5f, hc.y + 3.0f * s, hc.z + 9.8f * s), 1.3f * s, 1.3f * s, 0, C(255, 255, 255), PG3D_UNLIT);
    }
    m = pg_m4_mul(pg_m4_translate(hc.x, hc.y - 2.4f * s, hc.z + 10.2f * s), pg_m4_scale(2.6f * s, 2.0f * s, 2.0f * s));
    mw_mesh(g_ball, fur, &m, C(236, 150, 150), 0);
    m = pg_m4_mul(pg_m4_translate(hc.x, hc.y - 5.2f * s, hc.z + 6.0f * s), pg_m4_scale(6.0f * s, 3.6f * s, 4.5f * s));
    mw_mesh(g_ball, fur, &m, C(236, 210, 168), 0);
}

static void draw_bk(const Bk *k, bool active)
{
    float sc = k->s * (k->pop < 1.0f ? sstep(0, 1, k->pop) * (1.0f + 0.12f * sinf(k->pop * PG_PI)) : 1.0f);
    PG_M4 M = pg_m4_mul(k->m, pg_m4_scale(sc, sc, sc));
    PG_Color tint = k->gold ? C(255, 214, 96) : C(255, 244, 232);
    if (!active) {                                                             /* the cheap street version */
        mw_mesh(g_inner_lo, t_inner, &M, tint, PG3D_BG | PG3D_UNLIT);
        mw_mesh(g_outer_lo, t_outer, &M, tint, PG3D_UNLIT);
        return;
    }
    mw_mesh(g_inner, t_inner, &M, tint, PG3D_BG | PG3D_UNLIT);
    mw_mesh(g_outer, t_outer, &M, tint, PG3D_UNLIT);
    if (k->gold) mw_shine(pg_v3_add(k->o, pg_v3_scale(k->ey, 0.3f * k->H)), k->R * 0.5f, 0.35f);
}

static void draw(bool active)
{
    draw_unit(active);
    for (int i = 0; i < g_nb; i++) {                                           /* soft contact shadow behind each basket, then the mount */
        const Bk *k = &g_bk[i];
        if (k->pop < 0.2f) continue;
        mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), pg_v3(k->x, k->y - 4.0f * k->s, BOARD_Z + 0.9f), 2.5f * k->R, 2.2f * k->R, 0, pg_rgba(0, 0, 0, 170), PG3D_BG);
    }
    for (int i = 0; i < g_nb; i++) {
        const Bk *k = &g_bk[i];
        if (k->pop < 0.2f) continue;
        float zb = BOARD_Z + 19.0f * k->s;
        float len = (zb - BOARD_Z) * 0.5f;
        PG_M4 m = pg_m4_mul(pg_m4_translate(k->x, k->y, BOARD_Z + len), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(1.0f, len, 1.0f)));
        mw_mesh(g_post, mw_tex(MW_TEX_METAL), &m, C(170, 170, 184), PG3D_BG);
    }
    for (int i = 0; i < g_nb; i++) if (g_bk[i].pop > 0.01f) draw_bk(&g_bk[i], active);
    if (!active) return;
    draw_caps();
    for (int i = 0; i < g_nb; i++) draw_critter(&g_bk[i]);
    for (int i = 0; i < g_nb; i++) {                                           /* a soft glow on baskets that hold a ball */
        const Bk *k = &g_bk[i];
        if (k->ring < 0.03f) continue;
        float br = 0.8f + 0.2f * sinf(g_clock * 1.6f + k->ph);
        PG_V3 c = mouth(k);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), c, 2.5f * k->R, 2.0f * k->R, 0, pg_rgba(255, 214, 120, (uint8_t)(80.0f * k->ring * br)), PG3D_ADDITIVE);
    }
}

static void draw_ball(const MwBall *b)
{
    if (b->user != NULL && b->user != (void *)&g_outmark) return;               /* the ones in a basket are drawn by the booth */
    mw_draw_ball(b);
}

/* ------------------------------------------------------------------ init */
static PG_Mesh *make_lathe(const float *p, int n, int segs, bool cb, bool ct) { return mw_mesh_lathe(p, n, segs, cb, ct); }

static void init(void)
{
    float po[NO * 2], pi[NI * 2], pol[10], pil[6];
    outer_prof(po, false);
    float acc[NO], tot = 0;
    acc[0] = 0;
    for (int i = 1; i < NO; i++) {
        float dr = po[i * 2] - po[(i - 1) * 2], dy = po[i * 2 + 1] - po[(i - 1) * 2 + 1];
        tot += sqrtf(dr * dr + dy * dy); acc[i] = tot;
    }
    for (int i = 0; i < NO; i++) g_vo[i] = acc[i] / tot;
    t_outer = paint_outer(); t_inner = paint_inner(); t_board = paint_board(); t_skirt = paint_skirt();
    inner_prof(pi, false); outer_prof(pol, true); inner_prof(pil, true);
    g_outer = make_lathe(po, NO, SEGS, false, false);
    g_inner = make_lathe(pi, NI, SEGS, false, false);
    g_outer_lo = make_lathe(pol, 5, 8, false, false);
    g_inner_lo = make_lathe(pil, 3, 8, false, false);
    g_ball = pg_mesh_sphere(1.0f, 10, 7);
    g_quad_board = pg_mesh_quad(155.0f, 75.0f);
    g_quad_skirt = pg_mesh_quad(158.0f, 32.0f);
    g_quad_strip = pg_mesh_quad(155.0f, 11.0f);
    g_pipe = pg_mesh_quad(155.0f, 1.3f);
    g_rail = pg_mesh_box(154.0f, 2.2f, 2.2f);
    g_ledge = pg_mesh_box(156.0f, 2.0f, 22.0f);
    g_bag = pg_mesh_bevel_box(15.0f, 6.0f, 10.0f, 4.0f);
    g_post = pg_mesh_cylinder(2.4f, 1.0f, 6);
    memset(g_cap, 0, sizeof g_cap);
    g_clock = 0; g_round = 0; g_phase = P_PLAY; g_pour = 0; g_crit_cd = 12.0f; g_seed = 0;
    setup_round(true);
}

static void shutdown(void)
{
    pg_mesh_free(g_outer); pg_mesh_free(g_inner); pg_mesh_free(g_outer_lo); pg_mesh_free(g_inner_lo);
    pg_mesh_free(g_ball); pg_mesh_free(g_quad_board); pg_mesh_free(g_quad_skirt); pg_mesh_free(g_quad_strip);
    pg_mesh_free(g_pipe); pg_mesh_free(g_rail); pg_mesh_free(g_ledge); pg_mesh_free(g_bag); pg_mesh_free(g_post);
    g_outer = g_inner = g_outer_lo = g_inner_lo = g_ball = g_quad_board = g_quad_skirt = g_quad_strip = NULL;
    g_pipe = g_rail = g_ledge = g_bag = g_post = NULL;
}

static void enter(void) {}

const MwBooth mw_booth_baskets = {
    "baskets",
    { { 210, 40, 40, 255 }, { 250, 246, 236, 255 }, { 60, 80, 60, 255 }, { 150, 30, 30, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};

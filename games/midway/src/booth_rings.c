/* booth_rings.c - RING TOSS, rebuilt from photographs of the real carnival game.
 *
 * The real game: a big shallow crate on a stand, red sides with a white painted band, packed edge to edge with a grid
 * of glass bottles standing shoulder to shoulder; small plastic rings lie scattered on the bottle tops.  Seen from
 * the player's side and a little above you look down across a dense field of bottle necks and crown caps.
 *
 * Here: an 8 x 8 field of larger-than-life bottles (pitch 22 cm).  The child throws a plastic ring through the frame
 * and it flies to the nearest neck (aim() snaps to the bottle under the tapped spot).  About 70% of throws drop over
 * the neck with a ting-ting-tick and a cheer; the others "rim": the ring hops and skitters over two or three
 * neighbouring caps with glassy clinks and then drops on a neighbour or lies across the bottle tops as set dressing.
 *
 * Round goal (no numbers, no timer): 5 to 9 bottles wear a GOLD cap and a softly pulsing halo.  Ring them all and
 * the round is won (prize, rings jump off, the field ripples and a new pattern of gold caps appears).  Patterns:
 * a row, corners + centre, a diagonal, a ring shape, random.  Every third round also has one tall golden jackpot
 * bottle in the middle of the field.  If no gold bottle has been ringed for 40 s the capture around gold bottles
 * grows, so a round can always be finished.
 *
 * Painter's order (no depth buffer): everything inside the crate is submitted as PG3D_BG pieces in exact order:
 * dark interior, back and side rim, then row by row from the back to the front.  Per bottle the settled rings are
 * split into a back half (drawn before the bottle) and a front half (after it), so a ring around a neck looks right.
 * Then the front rim and the painted front of the crate.  Flying and loose rings, glows and dressing use the sorted
 * pass (they are above the field or in front of it).
 */
#include "midway.h"
#include <string.h>
#include <math.h>
#include <stdint.h>

/* ------------------------------------------------------------------ geometry (booth space, cm) */
#define NG          8                      /* bottles per side */
#define NB          (NG * NG)
#define PITCH       22.0f
#define ZC          (-165.0f)              /* centre of the crate */
#define CH          96.0f                  /* half size of the crate (outer) */
#define WALL        5.0f
#define RIM_Y       82.0f                  /* top of the crate rim */
#define FLOOR_Y     48.0f                  /* world y of bottle-local y = 0 (the crate floor) */
#define BOT_LO      24.0f                  /* the visible mesh starts at this local height */
#define BOT_TOP     52.4f                  /* top of the cap, local */
#define NECK_LOC    38.8f                  /* local height at which a ring rests on the shoulder (ring centre) */
#define RING_R      6.2f                   /* major radius: outer diameter 16.2 cm */
#define RING_T      1.9f                   /* tube radius */
#define LVL_DY      3.2f
#define MAX_RINGS   56
#define MAX_LOOSE   28
#define MAX_SETTLED 24
#define MAX_STRAY   9
#define JACK_SY     1.75f
#define JACK_SX     1.10f
#define NTW         9

enum { S_PLAY, S_PRIZE, S_OUT };
enum { R_FREE, R_DROP, R_SET, R_HOP, R_LOOSE, R_LEAVE, R_FADE };

typedef struct {
    float x, z, sx, sy;
    float hop, hopt, kick;
    int   gl, cap;                         /* glass tint, cap kind */
    bool  gold, done, jack;
} Bottle;

typedef struct {
    int      st, b, lvl, color;
    float    t, yaw, tilt, tdir, scale, delay;
    PG_V3    p, v, from;
    PG_V3    q[4];
    int      np, snd;
    bool     ok;
    uint32_t seq;
} Ring;

typedef struct { uint32_t serial; int target; float yaw, yr; int hits; } BState;
typedef struct { int cell; float t, dur; } Twinkle;
typedef struct { float x, y, z, yaw, tilt, tdir; int color; } Stray;

static Bottle   g_bt[NB];
static Ring     g_rg[MAX_RINGS];
static BState   g_bs[MW_MAX_BALLS];
static Twinkle  g_tw[NTW];
static Stray    g_stray[MAX_STRAY];
static uint32_t g_seq;
static int      g_round, g_state, g_gold_left;
static float    g_st, g_clock, g_gold_idle, g_out_t;
static bool     g_active;

static PG_Mesh *g_bot[4][3], *g_bot6[4][3], *g_bot_lo;
static PG_Mesh *g_ring_fly, *g_ring_loose, *g_ring_xs, *g_half_b, *g_half_f;
static PG_Mesh *g_rim_fb, *g_rim_lr, *g_fascia, *g_inner, *g_skirt, *g_back, *g_back_trim, *g_bucket, *g_peg, *g_post, *g_post_cap;
static PG_Tex   g_t_ring, g_t_glass, g_t_fascia;

static const uint8_t k_glass[4][3] = { { 98, 112, 120 }, { 58, 150, 88 }, { 196, 108, 30 }, { 46, 78, 206 } };
static const uint8_t k_cap[3][3]   = { { 200, 206, 216 }, { 200, 36, 40 }, { 255, 198, 44 } };
static const uint8_t k_ringcol[5][3] = { { 232, 36, 40 }, { 255, 204, 30 }, { 50, 110, 240 }, { 44, 190, 90 }, { 255, 120, 30 } };
static const int     k_ringmap[4] = { 0, 1, 0, 2 };

/* the visible upper part of a cola-bottle: body, rounded shoulder, long neck, lip, crown cap.  Everything below
 * y = 24 is hidden by the crate and by the neighbours' shoulders, so it is not modelled */
static const float k_prof[] = {
    9.2f, 24.0f,  9.3f, 29.0f,  8.4f, 31.6f,  6.4f, 34.6f,  4.0f, 38.0f,  2.9f, 43.5f,  3.5f, 49.2f,  3.5f, 51.6f,  2.7f, BOT_TOP
};
#define PN 9
static const float k_prof_lo[] = { 9.2f, 26.0f, 7.0f, 33.5f, 3.0f, 41.0f, 3.4f, BOT_TOP };

static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }
static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

/* ------------------------------------------------------------------ textures */
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }

static PG_Tex paint_ring(void)                                    /* glossy moulded plastic: highlight band, darker underside */
{
    PG_Image *im = pg_img_new(32, 32, 0xFFFFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float v = (float)y / 32.0f;
            float c = 0.80f - 0.30f * sstep((v - 0.45f) / 0.35f) * (1.0f - sstep((v - 0.85f) / 0.15f));
            c += 0.45f * expf(-powf((v - 0.20f) / 0.06f, 2.0f)) + 0.12f * expf(-powf((v - 0.06f) / 0.05f, 2.0f));
            if (((x + 2) & 7) == 0) c *= 0.93f;                                           /* faint mould seams */
            uint8_t g = (uint8_t)clampf(c * 255.0f, 0, 255);
            im->px[y * 32 + x] = PG_ARGB(255, g, g, g);
        }
    return finish(im);
}

static float arc_v(const float *p, int n, int k)                  /* v of profile point k, as mw_mesh_lathe computes it */
{
    float acc = 0, at = 0;
    for (int i = 1; i < n; i++) {
        float dr = p[i * 2] - p[i * 2 - 2], dy = p[i * 2 + 1] - p[i * 2 - 1];
        acc += sqrtf(dr * dr + dy * dy);
        if (i == k) at = acc;
    }
    return k == 0 ? 0.0f : at / acc;
}

static PG_Tex paint_glass(void)                                   /* u around (0.5 faces us), v up the profile: grey, tinted by vertices */
{
    PG_Image *im = pg_img_new(32, 64, 0xFFFFFFFFu);
    float vs = arc_v(k_prof, PN, 3), ve = arc_v(k_prof, PN, 4);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 32; x++) {
            float u = (float)x / 31.0f, v = (float)y / 63.0f;
            float g = 0.62f;
            g *= 0.70f + 0.30f * sstep(1.0f - fabsf(u - 0.5f) * 2.0f + 0.15f);              /* darker towards the silhouette */
            g += 0.70f * expf(-powf((u - 0.36f) / 0.035f, 2.0f));                           /* narrow bright streak */
            g += 0.22f * expf(-powf((u - 0.66f) / 0.05f, 2.0f));                            /* soft second streak */
            g += 0.55f * expf(-powf((v - (vs + ve) * 0.5f) / 0.07f, 2.0f)) * expf(-powf((u - 0.40f) / 0.16f, 2.0f));   /* shoulder glint */
            uint8_t c8 = (uint8_t)clampf(g * 255.0f, 0, 255);
            im->px[y * 32 + x] = PG_ARGB(255, c8, c8, c8);
        }
    return finish(im);
}

static PG_Tex paint_fascia(void)                                  /* red painted side with a white band, lettering and rings */
{
    PG_Image *im = pg_img_new(128, 32, 0xFFC81E28u);
    pg_img_gradient_v(im, 0, 0, 128, 32, 0xFFE0303Au, 0xFF9C1420u);
    pg_img_rect(im, 0, 3, 128, 1, 0xFFF2E6D8u);
    pg_img_rect(im, 0, 28, 128, 1, 0xFFF2E6D8u);
    pg_img_rect(im, 0, 8, 128, 1, 0xFF8A121Cu);
    pg_img_rect(im, 0, 23, 128, 1, 0xFF8A121Cu);
    pg_img_gradient_v(im, 0, 9, 128, 14, 0xFFFFFAF0u, 0xFFE6DCCC);
    pg_img_text(im, 37, 12, 1, 0xFFC0222Eu, "RING TOSS");
    for (int k = 0; k < 2; k++) {
        float x0 = k ? 104.0f : 10.0f;
        pg_img_ring(im, x0, 16.0f, 4.2f, 2.0f, 0xFFD02630u);
        pg_img_ring(im, x0 + 11.0f, 16.0f, 4.2f, 2.0f, 0xFFF0B020u);
        pg_img_star(im, x0 + 5.5f, 5.5f, 2.2f, 1.0f, 5, -PG_PI * 0.5f, 0xFFF2E6D8u);
    }
    pg_img_noise(im, 6, 5);
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Color mixw(const uint8_t *c, float shade, float white)
{
    float r = c[0] * shade, g = c[1] * shade, b = c[2] * shade;
    r += (255.0f - r) * white; g += (255.0f - g) * white; b += (255.0f - b) * white;
    return pg_rgb((uint8_t)clampf(r, 0, 255), (uint8_t)clampf(g, 0, 255), (uint8_t)clampf(b, 0, 255));
}

/* glass colour and the metal cap are baked per vertex: dark body, thinner (paler) glass up the neck, bright columns
 * that face the key light */
static PG_Mesh *bottle_mesh(int gl, int cap, int segs)
{
    PG_Mesh *m = mw_mesh_lathe(k_prof, PN, segs, false, true);
    int ks1 = (int)(0.36f * (float)segs + 0.5f), ks2 = (int)(0.66f * (float)segs + 0.5f);
    for (int i = 0; i < m->nv; i++) {
        float y = m->v[i].y;
        int k = (int)(m->v[i].u * (float)segs + 0.5f);
        if (y >= 48.9f) {
            float sh = 0.82f + 0.18f * (k == ks1 ? 1.0f : 0.0f);
            m->v[i].c = mixw(k_cap[cap], sh, k == ks1 ? 0.35f : 0.0f);
            continue;
        }
        float shade = 0.40f + 0.58f * clampf((y - 24.0f) / 14.0f, 0, 1);
        float white = 0.22f * sstep((y - 35.0f) / 8.0f);
        if (k == segs / 4 || k == (3 * segs) / 4) white += 0.08f;
        if (k == ks1) white += 0.55f;
        if (k == ks2) white += 0.14f;
        m->v[i].c = mixw(k_glass[gl], shade, clampf(white, 0, 0.8f));
    }
    return m;
}

static PG_Mesh *torus_half(float R, float r, int segs, int sides, bool front)      /* half of pg_mesh_torus, split at the x axis */
{
    int nv = (segs + 1) * (sides + 1), ni = segs * sides * 6;
    PG_Mesh *m = pg_mesh_new(nv, ni);
    int v = 0, k = 0;
    float a0 = front ? 0.0f : PG_PI;
    for (int i = 0; i <= segs; i++) {
        float a = a0 + PG_PI * (float)i / (float)segs, ca = cosf(a), sa = sinf(a);
        for (int j = 0; j <= sides; j++) {
            float t = PG_TAU * (float)j / (float)sides, ct = cosf(t), st = sinf(t);
            PG_Vertex *o = &m->v[v++];
            o->x = (R + r * ct) * ca; o->y = r * st; o->z = (R + r * ct) * sa;
            o->nx = ct * ca; o->ny = st; o->nz = ct * sa;
            o->u = (float)i / (float)segs; o->v = (float)j / (float)sides; o->c = pg_rgb(255, 255, 255);
        }
    }
    for (int i = 0; i < segs; i++)
        for (int j = 0; j < sides; j++) {
            int a = i * (sides + 1) + j, c = a + 1, d = a + sides + 1, e = d + 1;
            m->idx[k++] = (uint16_t)a; m->idx[k++] = (uint16_t)d; m->idx[k++] = (uint16_t)e;
            m->idx[k++] = (uint16_t)a; m->idx[k++] = (uint16_t)e; m->idx[k++] = (uint16_t)c;
        }
    m->nv = nv; m->ni = ni;
    return m;
}

static PG_Mesh *stripe_band(float hx, float y0, float y1, float z, int n, PG_Color a, PG_Color b)
{
    PG_Vertex v[96]; uint16_t ix[144];
    int nv = 0, ni = 0;
    for (int i = 0; i < n; i++) {
        float x0 = -hx + 2 * hx * (float)i / (float)n, x1 = -hx + 2 * hx * (float)(i + 1) / (float)n;
        PG_Color c = (i & 1) ? b : a;
        float ym = y0;
        PG_Vertex q[4] = {
            { x0, ym, z, 0, 0, 1, 0, 1, c }, { x1, ym, z, 0, 0, 1, 1, 1, c },
            { x1, y1, z, 0, 0, 1, 1, 0, c }, { x0, y1, z, 0, 0, 1, 0, 0, c } };
        for (int k = 0; k < 4; k++) v[nv + k] = q[k];
        ix[ni++] = (uint16_t)nv; ix[ni++] = (uint16_t)(nv + 1); ix[ni++] = (uint16_t)(nv + 2);
        ix[ni++] = (uint16_t)nv; ix[ni++] = (uint16_t)(nv + 2); ix[ni++] = (uint16_t)(nv + 3);
        nv += 4;
    }
    return pg_mesh_build(v, nv, ix, ni);
}

static PG_Mesh *grid_quad(float x0, float x1, float y0, float y1, float z, int nx)   /* front-facing, subdivided in x, full texture */
{
    PG_Vertex v[32]; uint16_t ix[96];
    int nv = 0, ni = 0;
    for (int i = 0; i <= nx; i++) {
        float f = (float)i / (float)nx, x = x0 + (x1 - x0) * f;
        v[nv++] = (PG_Vertex){ x, y0, z, 0, 0, 1, f, 1, pg_rgb(255, 255, 255) };
        v[nv++] = (PG_Vertex){ x, y1, z, 0, 0, 1, f, 0, pg_rgb(255, 255, 255) };
    }
    for (int i = 0; i < nx; i++) {
        int a = i * 2, b = a + 1, c = a + 2, d = a + 3;
        ix[ni++] = (uint16_t)a; ix[ni++] = (uint16_t)c; ix[ni++] = (uint16_t)d;
        ix[ni++] = (uint16_t)a; ix[ni++] = (uint16_t)d; ix[ni++] = (uint16_t)b;
    }
    return pg_mesh_build(v, nv, ix, ni);
}

/* ------------------------------------------------------------------ the field */
static inline float cell_x(int i) { return ((float)i - (float)(NG - 1) * 0.5f) * PITCH; }
static inline float cell_z(int r) { return ZC + ((float)r - (float)(NG - 1) * 0.5f) * PITCH; }     /* r = 0 back .. NG-1 front */
static inline float wy(const Bottle *b, float local) { return FLOOR_Y + BOT_LO + (local - BOT_LO) * b->sy + b->hop; }
static inline float neck_top(const Bottle *b) { return wy(b, BOT_TOP); }
static inline float ring_rest(const Bottle *b, int lvl) { return wy(b, NECK_LOC) + (float)lvl * LVL_DY; }

static void layout_init(void)
{
    for (int r = 0; r < NG; r++)
        for (int i = 0; i < NG; i++) {
            Bottle *b = &g_bt[r * NG + i];
            memset(b, 0, sizeof *b);
            b->x = cell_x(i); b->z = cell_z(r); b->sx = b->sy = 1.0f; b->hopt = 99.0f;
            uint32_t h = hash32((uint32_t)(r * 31 + i * 7 + 5)) % 100u;
            b->gl = h < 42 ? 0 : h < 90 ? 1 : h < 95 ? 2 : 3;
        }
}

static void set_gold(int i, int r) { if (i >= 0 && i < NG && r >= 0 && r < NG) g_bt[r * NG + i].gold = true; }

static void build_round(int rd, bool animate)
{
    for (int k = 0; k < NB; k++) {
        Bottle *b = &g_bt[k];
        b->gold = b->done = b->jack = false; b->sx = b->sy = 1.0f;
        b->cap = (hash32((uint32_t)(k * 13 + rd * 3)) % 10u) < 2 ? 1 : 0;
    }
    switch (rd % 6) {
    case 0: for (int i = 1; i <= 6; i++) set_gold(i, 2); break;                                     /* a row */
    case 1: set_gold(0, 0); set_gold(7, 0); set_gold(0, 7); set_gold(7, 7); set_gold(3, 3); break;  /* corners + centre */
    case 2: for (int i = 1; i <= 6; i++) set_gold(i, i); break;                                     /* a diagonal */
    case 3: { static const int ring[8][2] = { { 3, 1 }, { 4, 1 }, { 2, 3 }, { 5, 3 }, { 2, 4 }, { 5, 4 }, { 3, 6 }, { 4, 6 } };
              for (int k = 0; k < 8; k++) set_gold(ring[k][0], ring[k][1]);                         /* a ring shape */
              break; }
    default: {                                                                                     /* random */
        int want = 5 + (rd / 3 > 3 ? 3 : rd / 3), n = 0, guard = 0;
        while (n < want && guard++ < 200) {
            int c = (int)(pg_rand() % (uint32_t)NB);
            if (!g_bt[c].gold) { g_bt[c].gold = true; n++; }
        }
        break; }
    }
    if (rd % 3 == 2) {                                                                             /* the tall jackpot bottle */
        Bottle *j = &g_bt[3 * NG + 4];
        j->gold = j->jack = true; j->sx = JACK_SX; j->sy = JACK_SY;
    }
    g_gold_left = 0;
    int pop = 0;
    for (int k = 0; k < NB; k++) {
        Bottle *b = &g_bt[k];
        if (b->gold) { b->cap = 2; g_gold_left++; }
        b->hop = 0; b->hopt = 99.0f;
        if (animate) {                                                                             /* a wave across the field; new gold caps hop higher */
            b->hopt = -(0.05f * (float)(k / NG) + 0.035f * (float)(k % NG));
            if (b->gold) pop++;
        }
    }
    (void)pop;
    g_gold_idle = 0;
}

/* ------------------------------------------------------------------ rings */
static int bottle_rings(int bi)
{
    int n = 0;
    for (int i = 0; i < MAX_RINGS; i++) if ((g_rg[i].st == R_DROP || g_rg[i].st == R_SET) && g_rg[i].b == bi) n++;
    return n;
}

static int loose_count(void)
{
    int n = 0;
    for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st == R_LOOSE) n++;
    return n;
}

static Ring *ring_alloc(void)
{
    for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st == R_FREE) return &g_rg[i];
    static const int order[] = { R_LOOSE, R_FADE, R_LEAVE, R_HOP };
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

static void trim_loose(void)                                                                         /* the oldest loose ring fades */
{
    while (loose_count() > MAX_LOOSE) {
        Ring *old = NULL;
        for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st == R_LOOSE && (!old || g_rg[i].seq < old->seq)) old = &g_rg[i];
        if (!old) break;
        old->st = R_FADE; old->t = 0;
    }
}

static float cap_height_at(float x, float z)                                                          /* highest cap top near a point */
{
    float h = FLOOR_Y + BOT_TOP;
    for (int k = 0; k < NB; k++) {
        const Bottle *b = &g_bt[k];
        if (fabsf(b->x - x) < 14.0f && fabsf(b->z - z) < 14.0f && neck_top(b) > h) h = neck_top(b);
    }
    return h;
}

static void spawn_loose(PG_V3 p, int color)                                                           /* a ring lying across the bottle tops */
{
    float y = cap_height_at(p.x, p.z) + RING_T + 0.8f;
    Ring *r = ring_new(R_LOOSE, pg_v3(p.x, y, p.z), color);
    if (!r) return;
    r->tilt = pg_rand_range(0.10f, 0.26f);
    trim_loose();
}

static void ring_ding(float step, float vol) { if (g_active) pg_sfx_chime((int)step, vol); }

static void ring_land(Ring *r)
{
    Bottle *b = &g_bt[r->b];
    r->st = R_SET; r->t = 0; r->snd = 0; r->tilt = 0.24f;
    b->kick = 1.0f;
    if (b->gold && !b->done) { b->done = true; g_gold_left--; g_gold_idle = 0; }
    PG_V3 at = pg_v3(b->x, neck_top(b) + 2.0f, b->z);
    if (g_active) {
        mw_snd_clink_glass(300.0f);
        ring_ding((float)(2 + r->lvl * 2), 0.45f);
        mw_cheer(at);
        if (b->jack) {
            mw_fx_confetti(at, 46);
            mw_fx_stars(at, 30, pg_rgb(255, 214, 90));
            mw_fx_ring(at, 50.0f, pg_rgb(255, 220, 120));
        } else if (b->gold) {
            mw_fx_stars(at, 12, pg_rgb(255, 214, 90));
        }
    }
}

static void start_drop(Ring *r, int bi, PG_V3 from, float yr)
{
    int settled = 0;
    Ring *oldest = NULL;
    for (int i = 0; i < MAX_RINGS; i++)
        if (g_rg[i].st == R_DROP || g_rg[i].st == R_SET) { settled++; if (!oldest || g_rg[i].seq < oldest->seq) oldest = &g_rg[i]; }
    if (settled >= MAX_SETTLED && oldest) { oldest->st = R_FADE; oldest->b = -1; oldest->t = 0; }       /* the field's budget: the oldest ring steps off */
    int cnt = bottle_rings(bi);
    if (cnt >= 3) {                                                                                  /* a fourth ring: the oldest one steps down */
        Ring *old = NULL;
        for (int i = 0; i < MAX_RINGS; i++)
            if ((g_rg[i].st == R_DROP || g_rg[i].st == R_SET) && g_rg[i].b == bi && (!old || g_rg[i].seq < old->seq)) old = &g_rg[i];
        if (old) { old->st = R_FADE; old->b = -1; old->t = 0; }
        for (int i = 0; i < MAX_RINGS; i++)
            if ((g_rg[i].st == R_DROP || g_rg[i].st == R_SET) && g_rg[i].b == bi && &g_rg[i] != r && g_rg[i].lvl > 0) g_rg[i].lvl--;
        r->lvl = 2;
    } else r->lvl = cnt;
    r->st = R_DROP; r->b = bi; r->t = 0; r->from = from; r->p = from; r->v.x = yr;                  /* v.x carries the spin */
}

static int cell_of(float x, float z, int *ci, int *cr)
{
    int i = (int)floorf((x - cell_x(0)) / PITCH + 0.5f), r = (int)floorf((z - cell_z(0)) / PITCH + 0.5f);
    i = i < 0 ? 0 : i > NG - 1 ? NG - 1 : i; r = r < 0 ? 0 : r > NG - 1 ? NG - 1 : r;
    if (ci) *ci = i;
    if (cr) *cr = r;
    return r * NG + i;
}

static void ring_arrive(MwBall *b, int bi, bool force_rim)
{
    Bottle *bt = &g_bt[bi];
    int col = k_ringmap[b->color & 3];
    if (((b->serial >> 2) % 5u) == 4u) col = 3;
    Ring *r = ring_new(R_DROP, b->p, col);
    if (!r) return;
    float ox = b->aim.x - bt->x, oz = b->aim.z - bt->z, e = sqrtf(ox * ox + oz * oz);    /* where the throw was meant to go, relative to the neck */
    bool rim = force_rim || e > 4.5f || pg_randf() < 0.30f;
    if (!rim) start_drop(r, bi, b->p, 16.0f);
    else {                                                                                           /* skitter over two or three neighbouring caps */
        r->st = R_HOP; r->from = b->p; r->ok = pg_randf() < 0.5f;
        int ci, cr; cell_of(bt->x, bt->z, &ci, &cr);
        static const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        int d = (int)(pg_rand() & 3u), n = 2 + (int)(pg_rand() & 1u);
        float ox2 = ox, oz2 = oz, l = sqrtf(ox2 * ox2 + oz2 * oz2);
        if (l > 1.0f) {                                                                              /* mostly the way it was already leaning */
            d = fabsf(ox2) > fabsf(oz2) ? (ox2 > 0 ? 0 : 1) : (oz2 > 0 ? 2 : 3);
            if (pg_randf() < 0.3f) d ^= 1;
        }
        r->q[0] = pg_v3(bt->x + ox2 / (l > 0.5f ? l : 1.0f) * 6.0f, 0, bt->z + oz2 / (l > 0.5f ? l : 1.0f) * 6.0f);
        r->np = 1;
        for (int k = 1; k <= n && r->np < 4; k++) {
            int ni2 = ci + dirs[d][0], nr2 = cr + dirs[d][1];
            if (ni2 < 0 || ni2 >= NG || nr2 < 0 || nr2 >= NG) { d ^= 1; ni2 = ci + dirs[d][0]; nr2 = cr + dirs[d][1]; if (ni2 < 0 || ni2 >= NG || nr2 < 0 || nr2 >= NG) break; }
            ci = ni2; cr = nr2;
            r->q[r->np++] = pg_v3(cell_x(ci) + pg_rand_range(-4, 4), 0, cell_z(cr) + pg_rand_range(-4, 4));
        }
        r->tdir = atan2f(r->q[r->np - 1].z - r->q[0].z, r->q[r->np - 1].x - r->q[0].x);
        r->snd = 0;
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
        float ey = ring_rest(bt, r->lvl);
        r->p.y = ey + (r->from.y - ey) * (1.0f - u * u);
        float k = sstep(u);
        r->p.x = r->from.x + (bt->x - r->from.x) * k;
        r->p.z = r->from.z + (bt->z - r->from.z) * k;
        r->yaw += r->v.x * dt; r->v.x = 16.0f * (1.0f - u) + 3.0f;
        r->tilt = 0.12f * (1.0f - u) * sinf(r->t * 25.0f);
        if (u >= 1.0f) ring_land(r);
        break;
    }
    case R_SET: {
        float ey = ring_rest(bt, r->lvl);
        r->p.x = bt->x; r->p.z = bt->z;
        r->p.y += (ey - r->p.y) * clampf(dt * 14.0f, 0, 1);
        r->tilt = 0.24f * expf(-4.2f * r->t) * cosf(r->t * 20.0f);
        if (r->snd == 0 && r->t >= 0.13f) { r->snd = 1; ring_ding((float)(5 + r->lvl), 0.3f); if (g_active) mw_snd_clink_glass(180.0f); }
        if (r->snd == 1 && r->t >= 0.27f) { r->snd = 2; if (g_active) mw_snd_clink_glass(90.0f); }
        break;
    }
    case R_HOP: {
        const float T0 = 0.14f, TH = 0.21f;
        float yb = cap_height_at(r->q[0].x, r->q[0].z) + RING_T + 0.8f;
        if (r->t < T0) {
            float u = r->t / T0;
            r->p.x = r->from.x + (r->q[0].x - r->from.x) * u; r->p.z = r->from.z + (r->q[0].z - r->from.z) * u;
            r->p.y = yb + (r->from.y - yb) * (1.0f - u * u);
        } else {
            float tt = r->t - T0;
            int s = (int)(tt / TH);
            if (s >= r->np - 1) {                                                                    /* finished skittering */
                const PG_V3 *q = &r->q[r->np - 1];
                int c = cell_of(q->x, q->z, NULL, NULL);
                if (r->ok && bottle_rings(c) < 3 && !(g_state == S_OUT)) {
                    start_drop(r, c, pg_v3(q->x, cap_height_at(q->x, q->z) + RING_T + 3.0f, q->z), 8.0f);
                } else {
                    r->st = R_LOOSE; r->t = 0; r->b = -1; r->tilt = pg_rand_range(0.12f, 0.24f);
                    r->p = pg_v3(q->x, cap_height_at(q->x, q->z) + RING_T + 0.8f, q->z);
                    trim_loose();
                }
                break;
            }
            float u = tt / TH - (float)s;
            const PG_V3 *a = &r->q[s], *b2 = &r->q[s + 1];
            r->p.x = a->x + (b2->x - a->x) * u; r->p.z = a->z + (b2->z - a->z) * u;
            r->p.y = cap_height_at(r->p.x, r->p.z) + RING_T + 0.8f + 6.0f * 4.0f * u * (1.0f - u);
        }
        int landed = r->t < T0 ? 0 : 1 + (int)((r->t - T0) / TH);
        if (r->t >= T0 && landed > r->snd) { r->snd = landed; if (g_active) mw_snd_clink_glass(150.0f + 30.0f * (float)landed); }
        r->tilt = 0.30f * (0.4f + 0.6f * fabsf(cosf(r->t * 15.0f)));
        r->yaw += 3.0f * dt;
        break;
    }
    case R_LOOSE: break;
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
    g_t_ring = paint_ring(); g_t_glass = paint_glass(); g_t_fascia = paint_fascia();
    for (int gl = 0; gl < 4; gl++) for (int c = 0; c < 3; c++) { g_bot[gl][c] = bottle_mesh(gl, c, 8); g_bot6[gl][c] = bottle_mesh(gl, c, 6); }
    g_bot_lo = mw_mesh_lathe(k_prof_lo, 4, 5, false, true);
    g_ring_fly = pg_mesh_torus(RING_R, RING_T, 14, 6);
    g_ring_loose = pg_mesh_torus(RING_R, RING_T, 10, 5);
    g_ring_xs = pg_mesh_torus(RING_R, RING_T, 8, 4);
    g_half_b = torus_half(RING_R, RING_T, 5, 5, false);
    g_half_f = torus_half(RING_R, RING_T, 5, 5, true);
    g_rim_fb = pg_mesh_bevel_box(CH, 1.9f, 4.2f, 0.9f);
    g_rim_lr = pg_mesh_bevel_box(4.2f, 1.9f, CH - 4.0f, 0.9f);
    g_fascia = grid_quad(-CH, CH, 38.0f, RIM_Y - 1.5f, ZC + CH + 0.4f, 8);
    g_inner = pg_mesh_floor(CH - WALL, CH - WALL, 4, 4);
    g_skirt = stripe_band(CH + 2.0f, 0.0f, 40.0f, ZC + CH + 0.8f, 8, pg_rgb(210, 36, 44), pg_rgb(250, 246, 236));
    g_back = stripe_band(158.0f, 0.0f, 104.0f, -292.0f, 12, pg_rgb(120, 26, 38), pg_rgb(92, 102, 134));
    g_back_trim = pg_mesh_bevel_box(160.0f, 3.0f, 3.0f, 1.2f);
    { static const float bk[] = { 6.5f, 0.0f, 9.0f, 2.0f, 10.5f, 14.0f, 11.4f, 16.0f, 10.0f, 16.0f }; g_bucket = mw_mesh_lathe(bk, 5, 12, true, false); }
    g_peg = pg_mesh_cylinder(1.2f, 7.0f, 6);
    g_post = pg_mesh_bevel_box(8.0f, 2.0f, 8.0f, 1.0f);
    g_post_cap = pg_mesh_sphere(1.6f, 8, 5);
    memset(g_rg, 0, sizeof g_rg); memset(g_bs, 0, sizeof g_bs);
    layout_init();
    g_round = 0; build_round(0, false);
    g_state = S_PLAY; g_st = 0;
    for (int i = 0; i < NTW; i++) { g_tw[i].cell = (int)(pg_rand() % (uint32_t)NB); g_tw[i].dur = pg_rand_range(1.5f, 2.6f); g_tw[i].t = pg_rand_range(0, g_tw[i].dur); }
    /* stray rings on the floor beside the crate and on the counter */
    static const float sp[MAX_STRAY][3] = { { -118, 0, -110 }, { -131, 0, -150 }, { -112, 0, -196 }, { -128, 0, -236 }, { 116, 0, -122 },
                                            { 130, 0, -176 }, { 114, 0, -226 }, { -112, 88, -16 }, { 96, 88, -24 } };
    for (int i = 0; i < MAX_STRAY; i++) {
        g_stray[i] = (Stray){ sp[i][0], sp[i][1] + RING_T + 0.1f, sp[i][2], pg_rand_range(0, PG_TAU), pg_rand_range(0.0f, 0.12f), pg_rand_range(0, PG_TAU), (i * 3 + 1) % 4 == 3 ? 1 + (i & 1) * 2 : 0 };
    }
}

static void shutdown(void)
{
    for (int gl = 0; gl < 4; gl++) for (int c = 0; c < 3; c++) { pg_mesh_free(g_bot[gl][c]); g_bot[gl][c] = NULL; pg_mesh_free(g_bot6[gl][c]); g_bot6[gl][c] = NULL; }
    pg_mesh_free(g_bot_lo); pg_mesh_free(g_ring_fly); pg_mesh_free(g_ring_loose); pg_mesh_free(g_ring_xs);
    pg_mesh_free(g_half_b); pg_mesh_free(g_half_f); pg_mesh_free(g_rim_fb); pg_mesh_free(g_rim_lr);
    pg_mesh_free(g_fascia); pg_mesh_free(g_inner); pg_mesh_free(g_skirt); pg_mesh_free(g_back); pg_mesh_free(g_back_trim);
    pg_mesh_free(g_bucket); pg_mesh_free(g_peg); pg_mesh_free(g_post); pg_mesh_free(g_post_cap);
}

static void enter(void) { g_gold_idle = 0; }

static void update(bool active)
{
    g_active = active;
    g_clock += PG_DT;
    for (int k = 0; k < NB; k++) {
        Bottle *b = &g_bt[k];
        b->kick *= 1.0f - 4.2f * PG_DT;
        if (b->hopt < 50.0f) {
            b->hopt += PG_DT;
            if (b->hopt >= 0) {
                float u = b->hopt / 0.5f;
                if (u >= 1.0f) { b->hop = 0; b->hopt = 99.0f; }
                else b->hop = (b->gold ? 11.0f : 4.0f) * sinf(PG_PI * u);
            }
        }
    }
    for (int i = 0; i < MAX_RINGS; i++) if (g_rg[i].st != R_FREE) ring_update(&g_rg[i]);
    for (int i = 0; i < NTW; i++) {
        Twinkle *w = &g_tw[i];
        w->t += PG_DT;
        if (w->t > w->dur) { w->t = 0; w->dur = pg_rand_range(1.5f, 2.6f); w->cell = (int)(pg_rand() % (uint32_t)NB); }
    }

    switch (g_state) {
    case S_PLAY:
        if (active) { g_gold_idle += PG_DT; }
        if (active && g_gold_left <= 0) {
            mw_prize(pg_v3(0, FLOOR_Y + 90.0f, ZC));
            g_state = S_PRIZE; g_st = 0;
        }
        break;
    case S_PRIZE:
        g_st += PG_DT;
        if (g_st > 0.4f && !mw_prize_busy()) {
            g_state = S_OUT; g_out_t = 0;
            int k = 0;
            for (int i = 0; i < MAX_RINGS; i++) {
                Ring *r = &g_rg[i];
                if (r->st == R_FREE) continue;
                r->st = R_LEAVE; r->b = -1; r->t = 0; r->delay = 0.04f * (float)(k++ % 14);
            }
        }
        break;
    case S_OUT:
        g_out_t += PG_DT;
        if (g_out_t > 1.1f) {
            for (int i = 0; i < MAX_RINGS; i++) g_rg[i].st = R_FREE;
            g_round++;
            build_round(g_round, true);
            g_state = S_PLAY;
        }
        break;
    }
}

/* ------------------------------------------------------------------ throws */
static float capture(const Bottle *b)
{
    float k = 0.60f * PITCH;
    if (b->gold && !b->done) {
        k *= 1.18f;
        k *= 1.0f + clampf((g_gold_idle - 40.0f) / 40.0f, 0, 1) * 0.9f;                        /* kinder after a long while */
    }
    return k;
}

static bool takes_rings(const Bottle *b) { (void)b; return g_state == S_PLAY; }

/* the classification and collisions of one thrown ring, per substep */
static void ball(MwBall *b, float dt)
{
    if (!b->live || b->held) return;
    int idx = (int)(b - mw_balls());
    BState *bs = &g_bs[idx];
    if (b->user != bs || bs->serial != b->serial) {
        bs->serial = b->serial; bs->target = -1; bs->yaw = b->spin.y; bs->yr = (b->serial & 1u) ? 14.0f : -14.0f; bs->hits = 0;
        b->user = bs;
        for (int k = 0; k < NB; k++) {
            Bottle *bt = &g_bt[k];
            float dx = b->aim.x - bt->x, dz = b->aim.z - bt->z;
            if (dx * dx + dz * dz < 12.0f * 12.0f && fabsf(b->aim.y - (neck_top(bt) + 10.0f)) < 2.5f) { bs->target = k; break; }
        }
    }
    bs->yaw += bs->yr * dt;
    if (b->hits != bs->hits) { bs->hits = b->hits; bs->yr *= 0.55f; }

    if (bs->target >= 0) {
        Bottle *bt = &g_bt[bs->target];
        PG_V3 d = pg_v3_sub(b->p, b->aim);
        if (b->hits == 0 && takes_rings(bt) && (pg_v3_dot(d, d) < 6.0f * 6.0f || (b->v.y < 0 && b->p.y <= b->aim.y))) {
            ring_arrive(b, bs->target, false);
            if (!b->live) return;
        }
        if (b->hits == 0) return;                              /* on its way to the neck: nothing else is in the path */
    }

    /* the crate: four rim walls, the closed interior and the stand */
    PG_V3 imp;
    float sp = 0;
    static const float bx[5][6] = {
        { -CH, 30, ZC + CH - WALL, CH, RIM_Y, ZC + CH }, { -CH, 30, ZC - CH, CH, RIM_Y, ZC - CH + WALL },
        { -CH, 30, ZC - CH, -CH + WALL, RIM_Y, ZC + CH }, { CH - WALL, 30, ZC - CH, CH, RIM_Y, ZC + CH },
        { -CH + WALL, 30, ZC - CH + WALL, CH - WALL, FLOOR_Y + 22.0f, ZC + CH - WALL } };
    for (int k = 0; k < 5; k++)
        if (mw_ball_vs_box(b, pg_v3(bx[k][0], bx[k][1], bx[k][2]), pg_v3(bx[k][3], bx[k][4], bx[k][5]), k < 4 ? 0.40f : 0.30f, &imp)) {
            float s2 = pg_v3_len(imp);
            if (s2 > sp) sp = s2;
        }
    mw_ball_vs_box(b, pg_v3(-76, 0, ZC - 76), pg_v3(76, 40, ZC + 76), 0.3f, NULL);
    if (sp > 60.0f) mw_snd_knock_wood(sp);

    /* bottle shoulders and caps */
    int ci, cr;
    cell_of(b->p.x, b->p.z, &ci, &cr);
    bool over = fabsf(b->p.x) < CH - 6.0f && fabsf(b->p.z - ZC) < CH - 6.0f;
    if (over && b->p.y < FLOOR_Y + BOT_TOP + 24.0f) {
        for (int r = cr - 1; r <= cr + 1; r++)
            for (int i = ci - 1; i <= ci + 1; i++) {
                if (r < 0 || r >= NG || i < 0 || i >= NG) continue;
                const Bottle *bt = &g_bt[r * NG + i];
                PG_V3 c0 = pg_v3(bt->x, wy(bt, 31.0f), bt->z), c1 = pg_v3(bt->x, wy(bt, 47.0f), bt->z);
                bool h1 = mw_ball_vs_sphere(b, c0, 8.6f * bt->sx, 0.45f, &imp);
                float s3 = h1 ? pg_v3_len(imp) : 0;
                bool h2 = mw_ball_vs_sphere(b, c1, 4.6f * bt->sx, 0.45f, &imp);
                if (h2) { float s4 = pg_v3_len(imp); if (s4 > s3) s3 = s4; }
                if (s3 > 50.0f) mw_snd_clink_glass(s3);
            }
        float spd2 = b->v.x * b->v.x + b->v.z * b->v.z + b->v.y * b->v.y;
        if (b->hits > 0 && spd2 < 70.0f * 70.0f && b->p.y < cap_height_at(b->p.x, b->p.z) + 12.0f) {   /* it settles across the tops */
            int col = k_ringmap[b->color & 3];
            spawn_loose(b->p, col);
            b->live = false;
        }
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.y > -0.02f || g_state != S_PLAY) return false;
    float t;
    if (!mw_ray_plane_y(ro, rd, FLOOR_Y + 46.0f, &t)) return false;                    /* the height of the necks: what you tap is what you ring */
    PG_V3 p = pg_v3_add(ro, pg_v3_scale(rd, t));
    if (fabsf(p.x) > CH - 6.0f || fabsf(p.z - ZC) > CH - 6.0f) return false;
    int ci, cr;
    cell_of(p.x, p.z, &ci, &cr);
    int best = -1; float bestn = 1e9f;
    for (int r = cr - 2; r <= cr + 2; r++)
        for (int i = ci - 2; i <= ci + 2; i++) {
            if (r < 0 || r >= NG || i < 0 || i >= NG) continue;
            const Bottle *bt = &g_bt[r * NG + i];
            float dx = p.x - bt->x, dz = p.z - bt->z, n = sqrtf(dx * dx + dz * dz) / capture(bt);
            if (n < bestn) { bestn = n; best = r * NG + i; }
        }
    if (best < 0) return false;
    const Bottle *bt = &g_bt[best];
    float ex = p.x - bt->x, ez = p.z - bt->z, l = sqrtf(ex * ex + ez * ez), e = 0;
    if (bestn > 0.70f) e = 6.0f + 2.5f * clampf((bestn - 0.70f) / 0.30f, 0, 1);      /* the capture edge: the ring rims */
    if (bestn > 1.0f) e = 9.0f;                                                       /* between four bottles: a ring that just misses */
    if (l < 0.01f) { ex = 1; ez = 0; l = 1; }
    PG_V3 tp = pg_v3(bt->x + ex / l * e, neck_top(bt) + 10.0f, bt->z + ez / l * e);
    *hit = pg_v3_add(tp, pg_v3_scale(rd, MW_BALL_R * 0.5f));                          /* the core aims MW_BALL_R*0.5 short of this point */
    return true;
}

static PG_V3 hint(void)
{
    int best = -1; float bd = 1e30f;
    for (int k = 0; k < NB; k++) {
        const Bottle *b = &g_bt[k];
        if (!b->gold || b->done) continue;
        float d = b->x * b->x + (b->z - ZC) * (b->z - ZC);
        if (d < bd) { bd = d; best = k; }
    }
    if (best < 0) best = 3 * NG + 3;
    return pg_v3(g_bt[best].x, neck_top(&g_bt[best]) + 6.0f, g_bt[best].z);
}

/* ------------------------------------------------------------------ drawing */
static PG_M4 ring_m(PG_V3 p, float yaw, float tilt, float tdir, float s)
{
    PG_M4 m = pg_m4_mul(pg_m4_rot_z(tilt * sinf(tdir)), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_scale(s, s, s)));
    m = pg_m4_mul(pg_m4_rot_x(tilt * cosf(tdir)), m);
    return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), m);
}

static void draw_ring(const PG_Mesh *m, PG_V3 p, float yaw, float tilt, float tdir, float s, int color, unsigned flags)
{
    PG_M4 M = ring_m(p, yaw, tilt, tdir, s);
    const uint8_t *c = k_ringcol[color % 5];
    mw_mesh(m, g_t_ring, &M, pg_rgb(c[0], c[1], c[2]), flags);
}

static void draw_bottle(const Bottle *b, bool lo)
{
    float sq = 1.0f - 0.07f * b->kick * sinf(g_clock * 30.0f);
    float sy = b->sy * sq, sx = b->sx * (2.0f - sq);
    PG_M4 m = pg_m4_mul(pg_m4_translate(b->x, FLOOR_Y + BOT_LO + b->hop, b->z), pg_m4_mul(pg_m4_scale(sx, sy, sx), pg_m4_translate(0, -BOT_LO, 0)));
    if (lo) { mw_mesh(g_bot_lo, g_t_glass, &m, pg_rgb(k_glass[b->gl][0], k_glass[b->gl][1], k_glass[b->gl][2]), PG3D_BG); return; }
    bool far = (int)(b - g_bt) < 3 * NG;                                           /* the three back rows are small on screen: 6 segments */
    mw_mesh(far ? g_bot6[b->gl][b->cap] : g_bot[b->gl][b->cap], g_t_glass, &m, MW_WHITE, PG3D_BG);
}

static void draw_crate_back(void)
{
    PG_M4 m = pg_m4_translate(0, 0, 0);
    mw_mesh(g_back, mw_tex(MW_TEX_CANVAS), &m, MW_WHITE, PG3D_BG);
    m = pg_m4_translate(0, 106.0f, -292.0f);
    mw_mesh(g_back_trim, mw_tex(MW_TEX_PAINT), &m, pg_rgb(150, 24, 32), PG3D_BG);
    m = pg_m4_translate(0, 70.0f, ZC);                                             /* the dark, closed interior just under the bottle shoulders */
    mw_mesh(g_inner, mw_tex(MW_TEX_WOOD_DARK), &m, pg_rgb(34, 20, 22), PG3D_BG);
    PG_Color red = pg_rgb(214, 34, 42);
    m = pg_m4_translate(0, RIM_Y - 1.9f, ZC - CH + 4.2f);
    mw_mesh(g_rim_fb, mw_tex(MW_TEX_PAINT), &m, red, PG3D_BG);
    for (int s = 0; s < 2; s++) {
        m = pg_m4_translate(s ? CH - 4.2f : -CH + 4.2f, RIM_Y - 1.9f, ZC);
        mw_mesh(g_rim_lr, mw_tex(MW_TEX_PAINT), &m, red, PG3D_BG);
    }
}

static void draw_crate_front(void)
{
    PG_Color red = pg_rgb(214, 34, 42);
    PG_M4 m = pg_m4_translate(0, RIM_Y - 1.9f, ZC + CH - 4.2f);
    mw_mesh(g_rim_fb, mw_tex(MW_TEX_PAINT), &m, red, PG3D_BG);
    m = pg_m4_identity();
    mw_mesh(g_fascia, g_t_fascia, &m, MW_WHITE, PG3D_BG);
    mw_mesh(g_skirt, mw_tex(MW_TEX_CANVAS), &m, MW_WHITE, PG3D_BG);
}

static void draw_field(bool active)
{
    int per[NB][3], np[NB];
    memset(np, 0, sizeof np);
    if (active)
        for (int i = 0; i < MAX_RINGS; i++) {
            const Ring *r = &g_rg[i];
            if ((r->st == R_DROP || r->st == R_SET) && r->b >= 0 && np[r->b] < 3) per[r->b][np[r->b]++] = i;
        }
    for (int r = 0; r < NG; r++)
        for (int i = 0; i < NG; i++) {
            int k = r * NG + i;
            const Bottle *b = &g_bt[k];
            for (int j = 0; j < np[k]; j++) {
                const Ring *rg = &g_rg[per[k][j]];
                draw_ring(g_half_b, rg->p, 0, rg->tilt, rg->tdir, rg->scale, rg->color, PG3D_BG);
            }
            draw_bottle(b, !active);
            for (int j = 0; j < np[k]; j++) {
                const Ring *rg = &g_rg[per[k][j]];
                draw_ring(g_half_f, rg->p, 0, rg->tilt, rg->tdir, rg->scale, rg->color, PG3D_BG);
            }
        }
}

static void draw_lo_field(void)                                                                      /* the street version: a sparse 4 x 4 of low bottles */
{
    for (int r = 1; r < NG; r += 2)
        for (int i = 1; i < NG; i += 2) draw_bottle(&g_bt[r * NG + i], true);
}

static void draw_dressing(void)
{
    /* the bucket of spare rings and a peg with a stack, on the counter, clear of the nav signs */
    PG_M4 m = pg_m4_translate(50.0f, MW_COUNTER_Y + 0.1f, -22.0f);
    mw_mesh(g_bucket, mw_tex(MW_TEX_PAINT), &m, pg_rgb(214, 34, 42), 0);
    for (int i = 0; i < 3; i++) {
        PG_V3 p = pg_v3(50.0f + (float)(i - 1) * 3.0f, MW_COUNTER_Y + 14.5f + (float)i * 1.2f, -22.0f + (float)(i - 1) * 2.0f);
        draw_ring(g_ring_xs, p, (float)i * 1.7f, 0.5f - 0.2f * (float)i, (float)i * 2.2f + 0.4f, 1.0f, i == 1 ? 1 : 0, 0);
    }
    mw_shadow(50.0f, MW_COUNTER_Y + 0.4f, -22.0f, 17.0f, 0.5f);
    m = pg_m4_translate(-46.0f, MW_COUNTER_Y + 2.0f, -22.0f);
    mw_mesh(g_post, mw_tex(MW_TEX_WOOD_DARK), &m, pg_rgb(255, 235, 215), 0);
    m = pg_m4_translate(-46.0f, MW_COUNTER_Y + 11.0f, -22.0f);
    mw_mesh(g_peg, mw_tex(MW_TEX_WOOD), &m, pg_rgb(236, 190, 120), 0);
    for (int i = 0; i < 4; i++) draw_ring(g_ring_xs, pg_v3(-46.0f, MW_COUNTER_Y + 5.2f + (float)i * 3.1f, -22.0f), (float)i, 0.0f, 0, 1.0f, (i == 2) ? 1 : 0, 0);
    mw_shadow(-46.0f, MW_COUNTER_Y + 0.4f, -22.0f, 14.0f, 0.5f);
    /* loose rings on the floor and the counter */
    for (int i = 0; i < MAX_STRAY; i++) {
        const Stray *s = &g_stray[i];
        draw_ring(g_ring_xs, pg_v3(s->x, s->y, s->z), s->yaw, s->tilt, s->tdir, 1.0f, s->color, 0);
        mw_shadow(s->x, s->y - RING_T + 0.3f, s->z, 10.0f, 0.5f);
    }
}

static void draw(bool active)
{
    draw_crate_back();
    if (!active) { draw_lo_field(); draw_crate_front(); return; }
    draw_field(true);
    draw_crate_front();
    /* glints on the nearest shoulders */
    for (int i = 0; i < NG; i++) {
        const Bottle *b = &g_bt[(NG - 1) * NG + i];
        mw_shine(pg_v3(b->x, wy(b, 36.0f), b->z), 6.0f, 0.5f);
    }
    for (int i = 0; i < MAX_RINGS; i++) {
        const Ring *r = &g_rg[i];
        if (r->st != R_LOOSE && r->st != R_HOP && r->st != R_LEAVE && r->st != R_FADE) continue;
        if (r->scale <= 0.02f) continue;
        draw_ring(r->st == R_LOOSE ? g_ring_loose : g_ring_fly, r->p, r->yaw, r->tilt, r->tdir, r->scale, r->color, 0);
    }
    /* the gold halos pulse gently; every gold bottle that still waits */
    for (int k = 0; k < NB; k++) {
        const Bottle *b = &g_bt[k];
        if (!b->gold || b->done) continue;
        float ph = 0.5f + 0.5f * sinf(g_clock * 2.2f + (float)k * 0.7f);
        PG_V3 top = pg_v3(b->x, neck_top(b) + 1.0f, b->z + 3.0f);
        float sz = (b->jack ? 54.0f : 38.0f) * (0.88f + 0.12f * ph);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, sz, sz, 0, pg_rgba(255, 176, 44, (uint8_t)(110 + 80 * ph)), PG3D_ADDITIVE);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, sz * 2.0f, sz * 2.0f, 0, pg_rgba(255, 150, 30, (uint8_t)(40 + 34 * ph)), PG3D_ADDITIVE);
    }
    /* a few caps twinkle (slow, never flashing) */
    for (int i = 0; i < NTW; i++) {
        const Twinkle *w = &g_tw[i];
        float k = sinf(PG_PI * w->t / w->dur); k *= k;
        const Bottle *b = &g_bt[w->cell];
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(b->x - 1.0f, neck_top(b) - 2.0f, b->z + 4.0f), 5.0f + 7.0f * k, 5.0f + 7.0f * k, 0.3f * (float)i,
                  pg_rgba(255, 255, 255, (uint8_t)(210 * k)), PG3D_ADDITIVE);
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
    int col = k_ringmap[b->color & 3];
    if (((b->serial >> 2) % 5u) == 4u) col = 3;
    draw_ring(g_ring_fly, p, yaw, tilt, b->age * 7.0f + (float)b->serial, s, col, 0);
    /* shadow on the counter or the floor (over the crate there is none: the field is bumpy) */
    float fy = -1;
    if (p.z > -MW_COUNTER_D && p.z < 0 && p.y > MW_COUNTER_Y) fy = MW_COUNTER_Y;
    else if (p.z <= -MW_COUNTER_D && fabsf(p.x) > CH + 4.0f) fy = 0.0f;
    if (fy >= 0) {
        float h = p.y - fy;
        mw_shadow(p.x, fy + 0.4f, p.z, 9.0f * s * (1.0f + h * 0.004f), 0.55f / (1.0f + h / 80.0f));
    }
}

const MwBooth mw_booth_rings = {
    "rings",
    { { 200, 30, 40, 255 }, { 250, 246, 236, 255 }, { 52, 62, 86, 255 }, { 120, 24, 30, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 185, 120 }, { 0, 70, -170 }, 46 }
};

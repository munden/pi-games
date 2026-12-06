/* booth_plates.c - BUST 2 DUST (plate smash).
 *
 * A black upright cabinet with a red arched header (painted shapes only) holds a 4 x 5 grid of big round
 * clay discs, each sitting in a little black spring clip on a thin rail.  A thrown ball shatters whatever it
 * touches: wedge shards fly out and bounce once on the catch tray, orange dust puffs, crumbs, a dry crack-crumble.
 * The empty clip twangs.  Rounds (a cycle of six, colours terracotta / cream / sky blue per cycle):
 *   0 the full grid
 *   1 an X of dark blue HARD discs (two hits: the first one cracks it and a chip flies off) among clay ones
 *   2 one GOLD disc that sets off its whole row and column in a chain (80 ms apart)
 *   3 two slow ferris wheels carrying discs, two of them hide a spring-loaded paper flower
 *   4 small discs (about 19 cm) checkered with big ones
 *   5 three paper-flower discs and a gold one
 * When the cabinet is empty: prize, then new discs drop into the clips row by row with little clacks.
 * A few leftovers that nobody hits glow after 40 s, and the aim grows more generous.
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define NC       5
#define NR       4
#define ND       20
#define NSH      56
#define NFL      4
#define NSND     12
#define DZ       (-120.0f)          /* the plane of the disc centres */
#define DR       13.5f              /* big disc radius (27 cm) */
#define COL_P    36.0f
#define ROW0     106.0f
#define ROW_P    31.0f
#define FELT_Z   (-130.0f)
#define TRAY_Y   87.0f
#define FR_HW    118.0f             /* cabinet half width */
#define HEAD_Y   212.0f             /* underside of the header */
#define SMALL    0.72f
#define OMEGA    0.28f              /* wheel speed, rad/s */

enum { K_NORMAL, K_HARD, K_GOLD, K_FLOWER };
enum { S_GONE, S_UP };
enum { P_SETUP, P_PLAY, P_WIN };
enum { SN_CRUMBLE, SN_TWANG, SN_CLACK, SN_TICK };

typedef struct {
    bool     used;
    int      state, kind, hp, row, col, wheel;
    float    sc;                    /* radius scale */
    float    bx, by;                /* slot centre */
    float    wcx, wcy, wr, wa0, wdir;
    float    x, y, t, delay, app;
    float    wob, wobv, ph;
    float    pop_in;
    float    clipw, clipv;
    bool     landed;
    PG_Color clr;
} Disc;

typedef struct {
    bool     live, bounced;
    PG_V3    p, v;
    float    ax, az, rx, rz, th, t, life, sc;
    int      cls;
    PG_Color col;
    bool     crack;
} Shard;

typedef struct { bool live; float t, ph; PG_V3 base; PG_Color col; } Flower;
typedef struct { float t; int kind; float a; } Snd;
typedef struct { PG_Vertex v[200]; uint16_t i[600]; int nv, ni; } MB;

static Disc   g_d[ND];
static int    g_nd;
static Shard  g_sh[NSH];
static Flower g_fl[NFL];
static Snd    g_snd[NSND];
static MB     g_mb;

static PG_Mesh *g_disc, *g_wedge[3], *g_clip, *g_rail, *g_post, *g_bar, *g_base, *g_felt, *g_head, *g_pile;
static PG_Mesh *g_lip, *g_shelf, *g_hub;
static PG_Tex t_disc, t_crack, t_back, t_headp, t_basep, t_pilep, t_flower, t_spr;

static float g_clock, g_snd_cd, g_pt, g_since, g_win_hold, g_setup;
static bool  g_active, g_wheel_on, g_glow;
static int   g_round, g_phase;
static PG_V3 g_last;
static float g_lastcl;                 /* crack sound limiter for the hard discs */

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
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static PG_M4 m_t(float x, float y, float z) { return pg_m4_translate(x, y, z); }
static PG_M4 m_mul3(PG_M4 a, PG_M4 b, PG_M4 c) { return pg_m4_mul(a, pg_m4_mul(b, c)); }
static float head_top(float x) { return 220.0f + 24.0f * cosf(clampf(x / FR_HW, -1, 1) * 1.5708f); }
static float row_y(int r) { return ROW0 + ROW_P * (float)r; }
static float col_x(int c) { return COL_P * (float)(c - 2); }

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_disc(bool crack)
{
    const int N = 64;
    PG_Image *im = pg_img_new(N, N, 0xFF000000u);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float u = ((float)x + 0.5f) / (float)N * 2.0f - 1.0f, v = ((float)y + 0.5f) / (float)N * 2.0f - 1.0f;
            float r = sqrtf(u * u + v * v);
            float c = 226.0f;
            float mott = 0.5f * sinf(u * 7.0f + 1.3f) * sinf(v * 6.0f + 0.4f) + 0.5f * sinf((u + v) * 11.0f);
            c += 7.0f * mott;
            if (r > 0.88f) c = 196.0f + (r < 0.93f ? 22.0f : 0.0f) - 10.0f * clampf((r - 0.93f) * 8.0f, 0, 1);
            else {
                float e1 = fabsf(r - 0.72f), e2 = fabsf(r - 0.40f), e3 = fabsf(r - 0.80f);
                if (e1 < 0.030f) c -= 52.0f * (1.0f - e1 / 0.030f);
                if (e2 < 0.026f) c -= 46.0f * (1.0f - e2 / 0.026f);
                if (e3 < 0.012f) c += 14.0f;
                if (r < 0.10f) c = 142.0f + 40.0f * r / 0.10f;
                else if (r < 0.14f) c += 18.0f;
            }
            float s = rn(x, y, 7);
            if (s > 0.955f) c += 34.0f; else if (s < 0.035f) c -= 46.0f;
            c *= 0.97f + 0.06f * rn(x, y, 19);
            im->px[y * N + x] = px3(c, c, c);
        }
    if (crack) {
        static const float pts[][4] = {
            { 36, 4, 30, 18 }, { 30, 18, 38, 30 }, { 38, 30, 28, 44 }, { 28, 44, 33, 60 },
            { 30, 18, 15, 26 }, { 15, 26, 8, 38 }, { 38, 30, 52, 34 }, { 52, 34, 58, 48 }, { 28, 44, 16, 52 } };
        for (size_t i = 0; i < sizeof pts / sizeof pts[0]; i++)
            pg_img_line(im, pts[i][0], pts[i][1], pts[i][2], pts[i][3], i < 4 ? 1.7f : 1.2f, PG_ARGB(255, 46, 36, 40));
    }
    return finish(im);
}

static PG_Tex paint_back(void)               /* dark felt with a soft pool of light and a grain */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = ((float)x - 31.5f) / 32.0f, dy = ((float)y - 28.0f) / 32.0f;
            float pool = 1.0f - clampf(dx * dx * 0.55f + dy * dy * 0.70f, 0, 1);
            float g = 0.90f + 0.20f * rn(x, y, 3) + 0.10f * sinf((float)x * 1.9f) * sinf((float)y * 1.7f);
            float k = (0.55f + 0.75f * pool) * g;
            im->px[y * 64 + x] = px3(28.0f * k, 28.0f * k, 40.0f * k);
        }
    return finish(im);
}

static PG_Tex paint_head(void)               /* red panel, gold border, a row of clay discs and two stars - no words */
{
    const int W = 128, H = 48;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 0.78f + 0.30f * (1.0f - (float)y / (float)H) + 0.05f * rn(x, y, 5);
            float u = (float)x / (float)(W - 1);
            float st = 0.92f + 0.08f * sinf(u * 40.0f);
            im->px[y * W + x] = px3(206.0f * k * st, 32.0f * k * st, 40.0f * k * st);
        }
    pg_img_frame(im, 1, 1, W - 2, H - 2, 2, PG_ARGB(255, 244, 202, 76));
    pg_img_frame(im, 5, 5, W - 10, H - 10, 1, PG_ARGB(255, 252, 238, 200));
    pg_img_rect(im, 8, 16, W - 16, 20, PG_ARGB(255, 22, 20, 26));
    pg_img_frame(im, 8, 16, W - 16, 20, 1, PG_ARGB(255, 244, 202, 76));
    for (int i = 0; i < 5; i++) {
        float cx = 36.0f + 14.0f * (float)i, cy = 26.0f;
        pg_img_disc(im, cx, cy, 6.2f, PG_ARGB(255, 120, 50, 20));
        pg_img_disc(im, cx, cy, 5.4f, PG_ARGB(255, 244, 120, 40));
        pg_img_ring(im, cx, cy, 3.4f, 0.8f, PG_ARGB(255, 190, 80, 26));
        pg_img_disc(im, cx, cy, 1.2f, PG_ARGB(255, 120, 50, 20));
    }
    pg_img_star(im, 19, 26, 8.0f, 3.6f, 5, -1.5708f, PG_ARGB(255, 252, 214, 84));
    pg_img_star(im, W - 20, 26, 8.0f, 3.6f, 5, -1.5708f, PG_ARGB(255, 252, 214, 84));
    for (int i = 0; i < 8; i++) {
        float cx = 14.0f + (float)i * 14.5f;
        pg_img_disc(im, cx, 9.0f, 1.8f, PG_ARGB(255, 252, 238, 200));
        pg_img_disc(im, cx, H - 9.0f, 1.8f, PG_ARGB(255, 252, 238, 200));
    }
    return finish(im);
}

static PG_Tex paint_base(void)               /* black cabinet base with rows of cream arcs, red and gold trim */
{
    const int W = 128, H = 32;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 0.8f + 0.2f * rn(x, y, 9);
            im->px[y * W + x] = px3(30.0f * k, 30.0f * k, 36.0f * k);
        }
    pg_img_rect(im, 0, 0, W, 3, PG_ARGB(255, 186, 30, 38));
    pg_img_rect(im, 0, 3, W, 1, PG_ARGB(255, 244, 202, 76));
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 3; k++)
            pg_img_ring(im, 11.0f + 21.0f * (float)i, 30.0f, 7.0f + 4.2f * (float)k, 0.9f, PG_ARGB(255, 226, 214, 188));
    return finish(im);
}

static PG_Tex paint_pile(void)               /* catch tray: orange crumbs and dust on a dark floor */
{
    const int W = 64, H = 32;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 0.85f + 0.3f * rn(x, y, 31);
            im->px[y * W + x] = px3(34.0f * k, 28.0f * k, 30.0f * k);
        }
    for (int i = 0; i < 150; i++) {
        float cx = rn(i, 1, 41) * (float)W, cy = rn(i, 2, 41) * (float)H, r = 0.9f + 2.6f * rn(i, 3, 41);
        float k = 0.7f + 0.5f * rn(i, 4, 41);
        int dust = rn(i, 5, 41) > 0.7f;
        pg_img_disc(im, cx, cy, r, dust ? px3(232.0f * k, 168.0f * k, 120.0f * k) : px3(246.0f * k, 108.0f * k, 34.0f * k));
        if (!dust && r > 1.8f) pg_img_line(im, cx - r, cy + r * 0.4f, cx + r, cy - r * 0.5f, 0.8f, px3(150.0f * k, 60.0f * k, 20.0f * k));
    }
    return finish(im);
}

static PG_Tex paint_flower(void)             /* paper flower, near white petals (tint it) */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int k = 0; k < 8; k++) {
        float a = (float)k * PG_TAU / 8.0f;
        pg_img_disc(im, 16.0f + 8.5f * cosf(a), 16.0f + 8.5f * sinf(a), 6.2f, PG_ARGB(255, 190, 190, 190));
    }
    for (int k = 0; k < 8; k++) {
        float a = (float)k * PG_TAU / 8.0f + 0.2f;
        pg_img_disc(im, 16.0f + 7.5f * cosf(a), 16.0f + 7.5f * sinf(a), 5.0f, PG_ARGB(255, 246, 246, 246));
    }
    pg_img_disc(im, 16.0f, 16.0f, 5.2f, PG_ARGB(255, 255, 214, 90));
    pg_img_disc(im, 15.0f, 15.0f, 2.2f, PG_ARGB(255, 255, 244, 190));
    return finish(im);
}

static PG_Tex paint_spr(void)                /* flat clay disc sprite for the street view (tint it) */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float u = ((float)x + 0.5f - 16.0f) / 15.0f, v = ((float)y + 0.5f - 16.0f) / 15.0f;
            float r = sqrtf(u * u + v * v);
            float a = clampf((1.0f - r) * 8.0f, 0, 1);
            float c = 232.0f - 30.0f * clampf(u * 0.4f + v * 0.5f + 0.2f, 0, 1);
            if (fabsf(r - 0.7f) < 0.05f) c -= 40.0f;
            if (r < 0.1f) c -= 70.0f;
            if (a > 0.0f) im->px[y * 32 + x] = PG_ARGB((uint32_t)(a * 255.0f), (uint32_t)c, (uint32_t)c, (uint32_t)c);
        }
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static int mbv(MB *m, PG_V3 p, PG_V3 n, float u, float v)
{
    PG_Vertex *q = &m->v[m->nv];
    q->x = p.x; q->y = p.y; q->z = p.z; q->nx = n.x; q->ny = n.y; q->nz = n.z; q->u = u; q->v = v; q->c = pg_rgb(255, 255, 255);
    return m->nv++;
}
static void mbt(MB *m, int a, int b, int c)       /* winding fixed to agree with the vertex normals */
{
    const PG_Vertex *A = &m->v[a], *B = &m->v[b], *Cc = &m->v[c];
    PG_V3 e1 = pg_v3(B->x - A->x, B->y - A->y, B->z - A->z), e2 = pg_v3(Cc->x - A->x, Cc->y - A->y, Cc->z - A->z);
    PG_V3 n = pg_v3_cross(e1, e2);
    float d = n.x * (A->nx + B->nx + Cc->nx) + n.y * (A->ny + B->ny + Cc->ny) + n.z * (A->nz + B->nz + Cc->nz);
    if (d < 0) { int t = b; b = c; c = t; }
    m->i[m->ni++] = (uint16_t)a; m->i[m->ni++] = (uint16_t)b; m->i[m->ni++] = (uint16_t)c;
}
static PG_Mesh *mbf(MB *m) { return pg_mesh_build(m->v, m->nv, m->i, m->ni); }

static PG_Mesh *make_disc(void)                    /* R = 1, faces +z, planar uv, 12 sides, bevelled front edge */
{
    MB *m = &g_mb; m->nv = m->ni = 0;
    const int N = 12;
    const float h = 0.12f;
    int ctr = mbv(m, pg_v3(0, 0, h), pg_v3(0, 0, 1), 0.5f, 0.5f);
    int rb[N], rc[N], rd[N];
    for (int i = 0; i < N; i++) {
        float a = (float)i * PG_TAU / (float)N, ca = cosf(a), sa = sinf(a);
        rb[i] = mbv(m, pg_v3(0.90f * ca, 0.90f * sa, h), pg_v3_norm(pg_v3(0.22f * ca, 0.22f * sa, 1.0f)), 0.5f + 0.45f * ca, 0.5f - 0.45f * sa);
        rc[i] = mbv(m, pg_v3(ca, sa, h * 0.45f), pg_v3_norm(pg_v3(ca, sa, 0.55f)), 0.5f + 0.5f * ca, 0.5f - 0.5f * sa);
        rd[i] = mbv(m, pg_v3(ca, sa, -h * 0.9f), pg_v3(ca, sa, 0.0f), 0.5f + 0.5f * ca, 0.5f - 0.5f * sa);
    }
    for (int i = 0; i < N; i++) {
        int j = (i + 1) % N;
        mbt(m, ctr, rb[i], rb[j]);
        mbt(m, rb[i], rc[i], rc[j]); mbt(m, rb[i], rc[j], rb[j]);
        mbt(m, rc[i], rd[i], rd[j]); mbt(m, rc[i], rd[j], rc[j]);
    }
    return mbf(m);
}

static PG_Mesh *make_wedge(float w)                /* a chunk of the disc: sector of width w, origin near its centroid */
{
    MB *m = &g_mb; m->nv = m->ni = 0;
    const float h = 0.17f, cx = 0.55f;
    PG_V3 P[3];
    for (int k = 0; k < 3; k++) { float a = -w * 0.5f + w * (float)k * 0.5f; P[k] = pg_v3(cosf(a), sinf(a), 0); }
#define WV(px_, py_, z_, n_) mbv(m, pg_v3((px_) - cx, (py_), (z_)), (n_), 0.5f + 0.5f * (px_), 0.5f - 0.5f * (py_))
    PG_V3 up = pg_v3(0, 0, 1), dn = pg_v3(0, 0, -1);
    int tc = WV(0.0f, 0.0f, h, up), bc = WV(0.0f, 0.0f, -h, dn);
    int tp[3], bp[3], wt[3], wb[3];
    for (int k = 0; k < 3; k++) {
        tp[k] = WV(P[k].x, P[k].y, h, up);
        bp[k] = WV(P[k].x, P[k].y, -h, dn);
        wt[k] = WV(P[k].x, P[k].y, h, pg_v3(P[k].x, P[k].y, 0));
        wb[k] = WV(P[k].x, P[k].y, -h, pg_v3(P[k].x, P[k].y, 0));
    }
    for (int k = 0; k < 2; k++) {
        mbt(m, tc, tp[k], tp[k + 1]);
        mbt(m, bc, bp[k], bp[k + 1]);
        mbt(m, wt[k], wb[k], wb[k + 1]); mbt(m, wt[k], wb[k + 1], wt[k + 1]);
    }
    float s0 = sinf(-w * 0.5f), c0 = cosf(-w * 0.5f);
    PG_V3 n0 = pg_v3(s0, -c0, 0), n1 = pg_v3(-sinf(w * 0.5f), cosf(w * 0.5f), 0);
    int a0 = WV(0.0f, 0.0f, h, n0), a1 = WV(0.0f, 0.0f, -h, n0), a2 = WV(P[0].x, P[0].y, h, n0), a3 = WV(P[0].x, P[0].y, -h, n0);
    mbt(m, a0, a1, a3); mbt(m, a0, a3, a2);
    int b0 = WV(0.0f, 0.0f, h, n1), b1 = WV(0.0f, 0.0f, -h, n1), b2 = WV(P[2].x, P[2].y, h, n1), b3 = WV(P[2].x, P[2].y, -h, n1);
    mbt(m, b0, b1, b3); mbt(m, b0, b3, b2);
#undef WV
    return mbf(m);
}

static PG_Mesh *make_grid(float hw, float hh, int nx, int ny)          /* faces +z, centred */
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * (ny + 1), nx * ny * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = -hw + 2 * hw * (float)i / (float)nx; v->y = hh - 2 * hh * (float)j / (float)ny; v->z = 0;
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

static PG_Mesh *make_head(void)                    /* the arched header, origin at its lower edge, z = 0 */
{
    const int n = 14;
    MB *m = &g_mb; m->nv = m->ni = 0;
    int bot[n + 1], top[n + 1];
    for (int i = 0; i <= n; i++) {
        float x = -FR_HW + 2.0f * FR_HW * (float)i / (float)n, u = (float)i / (float)n;
        bot[i] = mbv(m, pg_v3(x, 0, 0), pg_v3(0, 0, 1), u, 1.0f);
        top[i] = mbv(m, pg_v3(x, head_top(x) - HEAD_Y, 0), pg_v3(0, 0, 1), u, 0.0f);
    }
    for (int i = 0; i < n; i++) { mbt(m, bot[i], bot[i + 1], top[i + 1]); mbt(m, bot[i], top[i + 1], top[i]); }
    return mbf(m);
}

static PG_Mesh *make_pile(void)                    /* flat tray floor, faces +y */
{
    PG_Mesh *m = pg_mesh_floor(110.0f, 20.0f, 8, 2);
    return m;
}

/* ------------------------------------------------------------------ sound */
static void snd_after(float s, int kind, float a)
{
    for (int i = 0; i < NSND; i++)
        if (g_snd[i].kind < 0 || g_snd[i].t <= -1.0f) { g_snd[i] = (Snd){ s, kind, a }; return; }
}

static void snd_play(const Snd *s)
{
    switch (s->kind) {
    case SN_CRUMBLE: pg_tone(PG_WAVE_NOISE, 1700.0f, 450.0f, 150.0f, 0.14f * s->a); break;
    case SN_TWANG:   pg_tone(PG_WAVE_TRI, 392.0f, 352.0f, 130.0f, 0.09f); break;
    case SN_CLACK:   pg_tone(PG_WAVE_SINE, 880.0f, 520.0f, 40.0f, 0.10f); break;
    case SN_TICK:    pg_tone(PG_WAVE_NOISE, 1100.0f, 520.0f, 40.0f, 0.08f * s->a); break;
    default: break;
    }
}

/* ------------------------------------------------------------------ shards, flowers, breaking */
static PG_Color disc_dust(PG_Color c) { return pg_color_lerp(c, pg_rgb(232, 218, 200), 0.38f); }

static void add_shard(PG_V3 at, float mid, int cls, float sc, PG_Color col, bool crack, PG_V3 inherit)
{
    Shard *s = NULL;
    for (int i = 0; i < NSH; i++) if (!g_sh[i].live) { s = &g_sh[i]; break; }
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->live = true; s->cls = cls; s->sc = sc; s->col = col; s->crack = crack;
    s->th = mid;
    s->p = pg_v3(at.x + cosf(mid) * 0.55f * sc, at.y + sinf(mid) * 0.55f * sc, at.z);
    float sp = pg_rand_range(90.0f, 210.0f);
    s->v = pg_v3(cosf(mid) * sp + inherit.x * 0.1f, sinf(mid) * sp + pg_rand_range(30.0f, 120.0f), pg_rand_range(-30.0f, 30.0f) + inherit.z * 0.10f);
    s->rx = pg_rand_range(-8.0f, 8.0f); s->rz = pg_rand_range(-9.0f, 9.0f);
    s->life = pg_rand_range(1.5f, 1.9f);
}

static void kick_neighbours(const Disc *from, float power)
{
    for (int j = 0; j < g_nd; j++) {
        Disc *o = &g_d[j];
        if (o == from || o->state != S_UP) continue;
        float dx = o->x - from->x, dy = o->y - from->y, l = sqrtf(dx * dx + dy * dy) + 0.01f;
        if (l > 70.0f) continue;
        o->wobv += (1.0f - l / 70.0f) * power * (dx > 0 ? 1.0f : -1.0f) * 3.0f;
    }
}

static void shatter(Disc *d, PG_V3 inherit, bool chain)
{
    float R = DR * d->sc;
    PG_V3 c = pg_v3(d->x, d->y, DZ + 2.0f);
    d->state = S_GONE; d->pop_in = 0;
    g_last = c; g_since = 0;
    float a = pg_rand_range(0.0f, PG_TAU), end = a + PG_TAU;
    static const float W[3] = { 0.62f, 0.95f, 1.35f };
    int n = 0;
    while (a < end - 0.4f && n < 9) {
        int cls = pg_rand_int(0, 2);
        float w = W[cls] * pg_rand_range(0.92f, 1.08f);
        add_shard(c, a + w * 0.5f, cls, R, d->clr, d->kind == K_HARD, inherit);
        a += w; n++;
    }
    d->clipv = 0; d->clipw = 0.5f;
    kick_neighbours(d, 1.0f);
    if (g_active) {
        PG_V3 dc = pg_v3(c.x, c.y, DZ + 4.0f);
        PG_Color dust = disc_dust(d->clr);
        mw_fx_puff(dc, 34.0f * d->sc, dust);
        mw_fx_puff(dc, 22.0f * d->sc, pg_color_lerp(dust, pg_rgb(255, 255, 255), 0.35f));
        mw_fx_puff(pg_v3(c.x, c.y - 4.0f, DZ + 8.0f), 40.0f * d->sc, pg_color_lerp(dust, pg_rgb(60, 40, 30), 0.25f));
        mw_fx_shards(dc, 10, d->clr);
        mw_cheer(dc);
        if (d->kind == K_GOLD) { mw_fx_stars(dc, 14, C(255, 214, 80)); pg_sfx_sparkle(0.3f); }
        if (d->kind == K_FLOWER) mw_fx_confetti(dc, 26);
        if (g_snd_cd <= 0 || !chain) {
            pg_tone(PG_WAVE_NOISE, 2600.0f, 700.0f, 85.0f, 0.28f);
            pg_tone(PG_WAVE_SINE, 210.0f, 90.0f, 70.0f, 0.30f);
            snd_after(0.06f, SN_CRUMBLE, 1.0f);
            snd_after(0.11f, SN_TWANG, 1.0f);
            snd_after(0.15f, SN_TICK, 1.0f);
            snd_after(0.20f, SN_TICK, 0.7f);
            g_snd_cd = 0.045f;
        }
    }
    if (d->kind == K_FLOWER) {
        for (int i = 0; i < NFL; i++)
            if (!g_fl[i].live) {
                static const PG_Color fc[3] = { { 255, 70, 150, 255 }, { 255, 210, 40, 255 }, { 80, 200, 255, 255 } };
                g_fl[i] = (Flower){ true, 0, pg_rand_range(0, 6.0f), pg_v3(c.x, c.y, DZ + 1.0f), fc[pg_rand_int(0, 2)] };
                break;
            }
    }
    if (d->kind == K_GOLD) {                                      /* the whole row and column, nearest first, 80 ms apart */
        for (int j = 0; j < g_nd; j++) {
            Disc *o = &g_d[j];
            if (o == d || o->state != S_UP || o->pop_in > 0 || o->wheel) continue;
            if (o->row != d->row && o->col != d->col) continue;
            int rank = 1;
            float od = fabsf(o->x - d->x) + fabsf(o->y - d->y);
            for (int k = 0; k < g_nd; k++) {
                Disc *q = &g_d[k];
                if (q == d || q->state != S_UP || q->wheel || (q->row != d->row && q->col != d->col)) continue;
                if (fabsf(q->x - d->x) + fabsf(q->y - d->y) < od - 0.01f) rank++;
            }
            o->pop_in = 0.08f * (float)rank;
        }
    }
}

static void crack_disc(Disc *d)
{
    d->hp = 1;
    d->wobv += 6.0f;
    g_since = 0;
    PG_V3 c = pg_v3(d->x, d->y, DZ + 2.0f);
    add_shard(c, pg_rand_range(0.4f, 1.2f), 0, DR * d->sc * 0.8f, d->clr, true, pg_v3(0, 0, 0));
    if (g_active) {
        PG_V3 dc = pg_v3(c.x + 4.0f, c.y + 5.0f, DZ + 4.0f);
        mw_fx_shards(dc, 5, d->clr);
        mw_fx_puff(dc, 14.0f, disc_dust(d->clr));
        if (g_lastcl <= 0) {
            pg_tone(PG_WAVE_NOISE, 3000.0f, 1700.0f, 45.0f, 0.20f);
            pg_tone(PG_WAVE_SINE, 330.0f, 200.0f, 55.0f, 0.24f);
            g_lastcl = 0.06f;
        }
    }
}

/* ------------------------------------------------------------------ rounds */
static const PG_Color PAL_DISC[3] = { { 255, 112, 30, 255 }, { 255, 236, 200, 255 }, { 92, 184, 255, 255 } };
static const char *const X_PAT[NR] = { "H...H", ".H.H.", ".H.H.", "H...H" };    /* top row first */

static void add_disc(int row, int col, int kind, float sc, PG_Color colr, float delay, bool instant)
{
    if (g_nd >= ND) return;
    Disc *d = &g_d[g_nd++];
    memset(d, 0, sizeof *d);
    d->used = true; d->state = S_UP; d->kind = kind; d->hp = kind == K_HARD ? 2 : 1;
    d->row = row; d->col = col; d->sc = sc;
    d->bx = col_x(col); d->by = row_y(row); d->x = d->bx; d->y = d->by;
    d->delay = delay; d->t = instant ? delay + 1.0f : 0.0f; d->landed = instant;
    d->ph = (float)(hsh(row, col, 13) & 1023) * 0.00614f;
    d->clr = kind == K_HARD ? C(60, 92, 214) : kind == K_GOLD ? C(255, 196, 52) : colr;
}

static void start_round(int round, bool instant)
{
    int pat = round % 6, cyc = round / 6;
    PG_Color col = PAL_DISC[cyc % 3];
    g_nd = 0; memset(g_d, 0, sizeof g_d);
    g_wheel_on = (pat == 3);
    float maxd = 0;
    if (!g_wheel_on) {
        int gold_i = -1, gold_j = -1, fl[3] = { -1, -1, -1 };
        if (pat == 2 || pat == 5) { gold_i = pg_rand_int(1, 2); gold_j = pg_rand_int(1, 3); }
        if (pat == 5) {
            int n = 0;
            for (int tries = 0; n < 3 && tries < 60; tries++) {
                int s = pg_rand_int(0, NR * NC - 1);
                int r = s / NC, c = s % NC;
                if ((r == gold_i && c == gold_j) || s == fl[0] || s == fl[1]) continue;
                fl[n++] = s;
            }
        }
        for (int r = NR - 1; r >= 0; r--)                     /* bottom row first: r is the visual row from the bottom */
            for (int c = 0; c < NC; c++) {
                int kind = K_NORMAL;
                float sc = 1.0f;
                if (pat == 1 && X_PAT[NR - 1 - r][c] == 'H') kind = K_HARD;
                if (pat == 2 && r == gold_i && c == gold_j) kind = K_GOLD;
                if (pat == 5) {
                    if (r == gold_i && c == gold_j) kind = K_GOLD;
                    for (int k = 0; k < 3; k++) if (fl[k] == r * NC + c) kind = K_FLOWER;
                }
                if (pat == 4 && ((r + c) & 1)) sc = SMALL;
                float delay = 0.17f * (float)r + 0.045f * (float)c;
                if (delay > maxd) maxd = delay;
                add_disc(r, c, kind, sc, col, delay, instant);
            }
    } else {
        static const float cx[2] = { -55.0f, 55.0f };
        for (int w = 0; w < 2; w++)
            for (int k = 0; k < 6; k++) {
                add_disc(0, 0, (k == 1 || (w == 1 && k == 4)) ? K_FLOWER : K_NORMAL, 1.0f, col, 0.09f * (float)(w * 6 + k), instant);
                Disc *d = &g_d[g_nd - 1];
                d->wheel = 1; d->wcx = cx[w]; d->wcy = 150.0f; d->wr = 33.0f; d->wdir = w ? -1.0f : 1.0f;
                d->wa0 = (float)k * PG_TAU / 6.0f + (w ? 0.5f : 0.0f);
                if (d->delay > maxd) maxd = d->delay;
            }
    }
    g_setup = maxd + 0.6f;
    g_phase = instant ? P_PLAY : P_SETUP;
    g_pt = 0; g_since = 0; g_win_hold = 0; g_glow = false;
}

/* ------------------------------------------------------------------ init */
static void init(void)
{
    g_disc = make_disc();
    g_wedge[0] = make_wedge(0.62f); g_wedge[1] = make_wedge(0.95f); g_wedge[2] = make_wedge(1.35f);
    g_clip = pg_mesh_box(2.6f, 2.0f, 2.2f);
    g_rail = pg_mesh_box(100.0f, 0.9f, 1.4f);
    g_post = pg_mesh_box(6.0f, 64.0f, 10.0f);
    g_bar = pg_mesh_box(FR_HW, 7.0f, 10.0f);
    g_base = pg_mesh_bevel_box(FR_HW, 13.0f, 20.0f, 1.5f);
    g_felt = make_grid(106.0f, 63.0f, 8, 4);
    g_head = make_head();
    g_pile = make_pile();
    g_lip = pg_mesh_bevel_box(112.0f, 2.2f, 1.6f, 0.8f);
    g_shelf = pg_mesh_bevel_box(20.0f, 1.5f, 10.0f, 0.8f);
    g_hub = pg_mesh_cylinder(6.0f, 3.0f, 10);
    t_disc = paint_disc(false); t_crack = paint_disc(true); t_back = paint_back(); t_headp = paint_head(); t_basep = paint_base();
    t_pilep = paint_pile(); t_flower = paint_flower(); t_spr = paint_spr();
    memset(g_sh, 0, sizeof g_sh); memset(g_fl, 0, sizeof g_fl);
    for (int i = 0; i < NSND; i++) g_snd[i] = (Snd){ -2.0f, -1, 0 };
    g_clock = 0; g_round = 0; g_active = false; g_snd_cd = 0; g_lastcl = 0;
    g_last = pg_v3(0, 150, DZ);
    start_round(0, true);
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_disc, &g_wedge[0], &g_wedge[1], &g_wedge[2], &g_clip, &g_rail, &g_post, &g_bar, &g_base, &g_felt, &g_head, &g_pile, &g_lip, &g_shelf, &g_hub };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ simulation */
static bool touchable(const Disc *d) { return d->used && d->state == S_UP && d->t >= d->delay + 0.30f && d->pop_in <= 0; }

static void disc_pose(Disc *d)
{
    float t = d->t - d->delay;
    d->app = clampf(t / 0.30f, 0, 1);
    if (d->wheel) {
        float a = d->wa0 + d->wdir * OMEGA * g_clock;
        d->x = d->wcx + d->wr * cosf(a); d->y = d->wcy + d->wr * sinf(a);
    } else {
        float oy = t < 0 ? 60.0f : 46.0f * (1.0f - d->app * d->app);
        d->x = d->bx; d->y = d->by + oy + 0.5f * sinf(g_clock * 0.9f + d->ph);
    }
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (g_snd_cd > 0) g_snd_cd -= dt;
    if (g_lastcl > 0) g_lastcl -= dt;
    for (int i = 0; i < NSND; i++) {
        if (g_snd[i].kind < 0) continue;
        g_snd[i].t -= dt;
        if (g_snd[i].t <= 0) { if (active) snd_play(&g_snd[i]); g_snd[i].kind = -1; }
    }

    int alive = 0, pending = 0;
    for (int i = 0; i < g_nd; i++) {
        Disc *d = &g_d[i];
        d->clipv += (-160.0f * d->clipw - 5.0f * d->clipv) * dt; d->clipw += d->clipv * dt;
        if (d->state != S_UP) continue;
        d->t += dt;
        disc_pose(d);
        if (!d->landed && d->t >= d->delay + 0.30f) {
            d->landed = true;
            if (!d->wheel) { d->wobv += 2.0f; d->clipv += 4.0f; if (active) snd_after(0.0f, SN_CLACK, 1.0f); }
        }
        d->wobv += (-110.0f * d->wob - 3.2f * d->wobv) * dt; d->wob += d->wobv * dt;
        if (d->pop_in > 0) {
            pending++; d->pop_in -= dt;
            if (d->pop_in <= 0) { disc_pose(d); shatter(d, pg_v3(0, 0, -200.0f), true); continue; }
        }
        alive++;
    }

    for (int i = 0; i < NSH; i++) {
        Shard *s = &g_sh[i];
        if (!s->live) continue;
        s->t += dt;
        if (s->t >= s->life) { s->live = false; continue; }
        if (!s->bounced || s->p.y > TRAY_Y + 1.6f) {
            s->v.y += MW_GRAVITY * dt;
            s->p = pg_v3_add(s->p, pg_v3_scale(s->v, dt));
            s->ax += s->rx * dt; s->az += s->rz * dt;
        }
        if (s->p.y < TRAY_Y + 1.6f) {
            s->p.y = TRAY_Y + 1.6f;
            if (!s->bounced && s->v.y < 0) { s->bounced = true; s->v.y = -s->v.y * 0.36f; s->v.x *= 0.6f; s->v.z *= 0.5f; s->rx *= 0.4f; s->rz *= 0.4f; }
            else { s->v = pg_v3(s->v.x * 0.9f, 0, s->v.z * 0.9f); s->rx = s->rz = 0; }
        }
        if (s->p.z > -98.0f) { s->p.z = -98.0f; s->v.z *= -0.3f; }
        if (s->p.z < -150.0f) { s->p.z = -150.0f; s->v.z *= -0.3f; }
    }
    for (int i = 0; i < NFL; i++) {
        Flower *f = &g_fl[i];
        if (!f->live) continue;
        f->t += dt;
        if (f->t > 2.6f) f->live = false;
    }

    if (!active) return;
    switch (g_phase) {
    case P_SETUP:
        g_pt += dt;
        if (g_pt > g_setup) { g_phase = P_PLAY; g_since = 0; }
        break;
    case P_PLAY:
        g_since += dt;
        g_glow = g_since > 40.0f && alive > 0 && alive <= 4;
        if (alive == 0 && pending == 0 && g_nd > 0) {
            g_phase = P_WIN; g_win_hold = 0; g_glow = false;
            mw_prize(g_last.y > 0 ? g_last : pg_v3(0, 150, DZ));
        }
        break;
    case P_WIN:
        g_win_hold += dt;
        if (g_win_hold > 1.2f && (!mw_prize_busy() || g_win_hold > 8.0f)) { g_round++; start_round(g_round, false); }
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ ball collision and aiming */
static const PG_V3 BOX_LO[5] = { { -FR_HW, 86.0f, -150.0f }, { -FR_HW, 86.0f, -150.0f }, { 106.0f, 86.0f, -150.0f }, { -FR_HW, 208.0f, -150.0f }, { -FR_HW, 60.0f, -150.0f } };
static const PG_V3 BOX_HI[5] = { { FR_HW, 214.0f, FELT_Z + 2.0f }, { -106.0f, 214.0f, -110.0f }, { FR_HW, 214.0f, -110.0f }, { FR_HW, 240.0f, -110.0f }, { FR_HW, 87.0f, -100.0f } };

static void ball(MwBall *b, float dt)
{
    (void)dt;
    intptr_t st = (intptr_t)b->user;                  /* bit0 thud heard, bit1 slowed, bits 8.. = last cracked disc + 1 */
    int flags = (int)(st & 0xFF), last = (int)(st >> 8);
    if (g_active && b->v.z < 0) {
        for (int i = 0; i < g_nd; i++) {
            Disc *d = &g_d[i];
            if (!touchable(d) || i == last - 1) continue;
            float R = DR * d->sc, dx = b->p.x - d->x, dy = b->p.y - d->y;
            float reach = R * 0.98f + b->r * 0.8f;
            if (dx * dx + dy * dy >= reach * reach || fabsf(b->p.z - DZ) >= 1.7f + b->r * 0.8f) continue;
            if (d->kind == K_HARD && d->hp > 1) {
                crack_disc(d);
                b->v = pg_v3(b->v.x * 0.15f, -10.0f, 12.0f);
                b->p.z = DZ + 1.7f + b->r * 0.8f + 0.6f;
                b->hits++; last = i + 1;
            } else {
                shatter(d, b->v, false);
                if (!(flags & 2)) { b->v = pg_v3_scale(b->v, 0.55f); flags |= 2; b->hits++; }
            }
        }
    }
    for (int k = 0; k < 5; k++) {
        PG_V3 imp;
        if (mw_ball_vs_box(b, BOX_LO[k], BOX_HI[k], 0.22f, &imp)) {
            float sp = pg_v3_len(imp);
            if (g_active && !(flags & 1) && sp > 60.0f) { flags |= 1; if (k == 0 || k == 4) mw_snd_soft(sp); else mw_snd_knock_wood(sp * 0.6f); }
        }
    }
    b->user = (void *)(intptr_t)(flags | (last << 8));
}

typedef struct { int i; float score; float dx, dy; } Cand;

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.05f) return false;
    float t = (DZ + 1.7f - ro.z) / rd.z;
    if (t < 20.0f) return false;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
    float capt = g_glow ? 2.0f : 1.38f;
    int best = -1;
    float bs = 1e30f, bdx = 0, bdy = 0;
    for (int i = 0; i < g_nd; i++) {
        const Disc *d = &g_d[i];
        if (!touchable(d)) continue;
        float R = DR * d->sc, dx = q.x - d->x, dy = q.y - d->y;
        float lim = fmaxf(R * capt, 17.0f * (g_glow ? 1.4f : 1.0f));
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist > lim) continue;
        float sc = dist / lim;
        if (sc < bs) { bs = sc; best = i; bdx = dx; bdy = dy; }
    }
    if (best < 0) return false;
    const Disc *d = &g_d[best];
    float R = DR * d->sc, l = sqrtf(bdx * bdx + bdy * bdy), cap = 0.7f * R;
    if (l > cap) { bdx *= cap / l; bdy *= cap / l; }
    *hit = pg_v3(d->x + bdx, d->y + bdy, DZ + 2.0f);
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < g_nd; i++) {
        const Disc *d = &g_d[i];
        if (!touchable(d)) continue;
        float dd = d->x * d->x + (d->y - 150.0f) * (d->y - 150.0f);
        if (dd < bd) { bd = dd; best = i; }
    }
    if (best < 0) return pg_v3(0, 150, DZ + 4.0f);
    return pg_v3(g_d[best].x, g_d[best].y, DZ + 4.0f);
}

/* ------------------------------------------------------------------ drawing */
static void quad_fx(PG_V3 a, PG_V3 b, float w, PG_Color c, unsigned fl)
{
    PG_V3 dir = pg_v3_sub(b, a);
    PG_V3 side = pg_v3_cross(dir, pg_v3(0, 0, 1));
    float l = pg_v3_len(side);
    if (l < 1e-3f) return;
    side = pg_v3_scale(side, w * 0.5f / l);
    PG_Vertex v[4];
    PG_V3 pt[4] = { pg_v3_sub(a, side), pg_v3_add(a, side), pg_v3_add(b, side), pg_v3_sub(b, side) };
    for (int i = 0; i < 4; i++) { v[i].x = pt[i].x; v[i].y = pt[i].y; v[i].z = pt[i].z; v[i].nx = 0; v[i].ny = 0; v[i].nz = 1; v[i].u = 0.5f; v[i].v = 0.5f; v[i].c = c; }
    mw_tri(pg3d_white(), &v[0], &v[1], &v[2], fl);
    mw_tri(pg3d_white(), &v[0], &v[2], &v[3], fl);
}

static void draw_cabinet(bool active)
{
    PG_M4 m;
    PG_Tex paint = mw_tex(MW_TEX_PAINT);
    /* felt backdrop and its soft pool of light */
    m = m_t(0, 149.0f, FELT_Z); mw_mesh(g_felt, t_back, &m, pg_rgb(255, 255, 255), PG3D_BG);
    /* wheels (behind the discs) */
    if (g_wheel_on) {
        static const float cx[2] = { -55.0f, 55.0f };
        for (int w = 0; w < 2; w++) {
            float dir = w ? -1.0f : 1.0f;
            for (int k = 0; k < 6; k++) {
                float a = (float)k * PG_TAU / 6.0f + (w ? 0.5f : 0.0f) + dir * OMEGA * g_clock;
                quad_fx(pg_v3(cx[w], 150.0f, DZ - 5.0f), pg_v3(cx[w] + 33.0f * cosf(a), 150.0f + 33.0f * sinf(a), DZ - 5.0f), 2.4f, C(70, 70, 82), PG3D_BG | PG3D_TWOSIDED);
            }
            for (int k = 0; k < 12; k++) {                         /* the rim */
                float a0 = (float)k * PG_TAU / 12.0f, a1 = (float)(k + 1) * PG_TAU / 12.0f;
                quad_fx(pg_v3(cx[w] + 33.0f * cosf(a0), 150.0f + 33.0f * sinf(a0), DZ - 5.2f), pg_v3(cx[w] + 33.0f * cosf(a1), 150.0f + 33.0f * sinf(a1), DZ - 5.2f), 1.6f, C(90, 90, 104), PG3D_BG | PG3D_TWOSIDED);
            }
            PG_M4 hm = m_mul3(m_t(cx[w], 150.0f, DZ - 5.0f), pg_m4_rot_x(PG_PI * 0.5f), pg_m4_rot_y(g_clock * dir));
            mw_mesh(g_hub, mw_tex(MW_TEX_METAL), &hm, C(120, 120, 140), PG3D_BG);
        }
    }
    /* blob shadows of the discs on the felt, rails and clips */
    if (active) {
        for (int i = 0; i < g_nd; i++) {
            const Disc *d = &g_d[i];
            if (d->state != S_UP || d->t < d->delay) continue;
            float s = d->sc * 2.0f * DR * 1.18f;
            mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), pg_v3(d->x + 2.5f, d->y - 3.0f, DZ - 7.0f), s, s, 0, pg_rgba(0, 0, 0, 200), PG3D_BG | PG3D_UNLIT);
        }
        for (int r = 0; r < NR && !g_wheel_on; r++) {
            m = m_t(0, row_y(r) - DR - 3.4f, DZ - 3.4f); mw_mesh(g_rail, mw_tex(MW_TEX_METAL), &m, C(54, 54, 62), PG3D_BG);
        }
        for (int i = 0; i < g_nd && !g_wheel_on; i++) {
            const Disc *d = &g_d[i];
            float R = DR * d->sc;
            m = m_mul3(m_t(d->bx, d->by - R - 0.6f, DZ - 0.6f), pg_m4_rot_z(d->clipw * 0.5f), pg_m4_scale(d->sc, d->sc, 1.0f));
            mw_mesh(g_clip, mw_tex(MW_TEX_METAL), &m, C(58, 58, 68), PG3D_BG);
        }
    }
    /* frame: posts, top bar, base */
    m = m_t(-112.0f, 150.0f, -120.0f); mw_mesh(g_post, paint, &m, C(34, 34, 40), PG3D_BG);
    m = m_t(112.0f, 150.0f, -120.0f);  mw_mesh(g_post, paint, &m, C(34, 34, 40), PG3D_BG);
    m = m_t(0, 211.0f, -120.0f);       mw_mesh(g_bar, paint, &m, C(34, 34, 40), PG3D_BG);
    m = m_t(0, 74.0f, -118.0f);        mw_mesh(g_base, t_basep, &m, pg_rgb(255, 255, 255), PG3D_BG);
    /* red arched header, a little in front of the top bar */
    m = m_t(0, HEAD_Y + 2.0f, -109.0f); mw_mesh(g_head, t_headp, &m, pg_rgb(255, 255, 255), PG3D_BG);
    for (int i = 0; i < 13; i++) {                                  /* bulbs along the arch: slow breathing, never a flicker */
        float x = -108.0f + 18.0f * (float)i;
        float k = 0.78f + 0.22f * sinf(g_clock * 1.3f + (float)i * 0.5f);
        PG_V3 p = pg_v3(x, head_top(x) - 2.6f, -107.0f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.6f, 4.6f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(220 * k), (uint8_t)(130 * k), 255), PG3D_UNLIT);
        if (active) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 14.0f, 14.0f, 0, pg_rgba(255, 200, 110, (uint8_t)(110 * k)), PG3D_ADDITIVE);
    }
    /* catch tray: painted crumbs, lip */
    m = m_t(0, TRAY_Y + 0.4f, -122.0f); mw_mesh(g_pile, t_pilep, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = m_t(0, 88.2f, -101.0f);         mw_mesh(g_lip, paint, &m, C(34, 34, 40), 0);
}

static void draw_props(bool active)
{
    PG_M4 m;
    PG_Tex paint = mw_tex(MW_TEX_PAINT);
    /* two small shelves on the outside of the cabinet: spare discs */
    for (int s = 0; s < 2; s++) {
        float x = s ? 140.0f : -140.0f;
        m = m_t(x, 166.0f, -118.0f); mw_mesh(g_shelf, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 230, 210), 0);
        if (!active) continue;
        static const PG_Color sc[2][4] = { { { 255, 112, 30, 255 }, { 255, 236, 200, 255 }, { 92, 184, 255, 255 }, { 255, 112, 30, 255 } }, { { 255, 236, 200, 255 }, { 255, 112, 30, 255 }, { 255, 236, 200, 255 }, { 255, 112, 30, 255 } } };
        if (s == 0) {                                                      /* a stack lying flat */
            for (int k = 0; k < 4; k++) {
                m = m_mul3(m_t(x, 167.5f + 3.0f * (float)k + 1.0f, -118.0f), pg_m4_rot_y(0.3f * (float)k), pg_m4_mul(pg_m4_rot_x(-PG_PI * 0.5f), pg_m4_scale(DR * 0.9f, DR * 0.9f, DR * 0.9f)));
                mw_mesh(g_disc, t_disc, &m, sc[0][k], 0);
            }
        } else {                                                           /* three standing in a row, leaning back */
            for (int k = 0; k < 3; k++) {
                m = m_mul3(m_t(x - 12.0f + 12.0f * (float)k, 166.0f + 1.5f + DR * 0.75f, -122.0f), pg_m4_rot_x(-0.18f), pg_m4_scale(DR * 0.75f, DR * 0.75f, DR * 0.75f));
                mw_mesh(g_disc, t_disc, &m, sc[1][k], 0);
            }
        }
        mw_shadow(x, 167.5f, -118.0f, 16.0f, 0.5f);
    }
    (void)paint;
}

static void draw_disc(const Disc *d)
{
    if (d->state != S_UP || d->t < d->delay) return;
    float vis = d->wheel ? (d->app < 1 ? sstep(0, 1, d->app) : 1.0f) : 1.0f;
    float R = DR * d->sc * vis;
    if (R < 0.5f) return;
    float sw = 0.035f * sinf(g_clock * 0.8f + d->ph) + d->wob * 0.30f;
    float tx = 0.05f * sinf(g_clock * 0.6f + d->ph * 1.7f) + (d->wob * 0.15f);
    PG_M4 m = m_mul3(m_t(d->x, d->y, DZ), pg_m4_rot_z(sw), pg_m4_mul(pg_m4_rot_x(tx), pg_m4_scale(R, R, R)));
    bool gold = d->kind == K_GOLD;
    PG_Color tint = d->clr;
    if (g_glow) {                                                      /* leftovers: a slow warm glow */
        float k = 0.5f + 0.5f * sinf(g_clock * 2.2f);
        tint = pg_color_lerp(tint, pg_rgb(255, 255, 255), 0.18f + 0.2f * k);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(d->x, d->y, DZ - 3.0f), R * 3.6f, R * 3.6f, 0, pg_rgba(255, 190, 90, (uint8_t)(70 + 90 * k)), PG3D_ADDITIVE);
    }
    mw_mesh(g_disc, (d->kind == K_HARD && d->hp < 2) ? t_crack : t_disc, &m, tint, 0);
    mw_shine(pg_v3(d->x - R * 0.28f, d->y + R * 0.32f, DZ + 3.5f * d->sc), R * 0.55f, gold ? 0.55f : 0.28f);
    if (gold) {
        for (int k = 0; k < 3; k++) {
            float ph = g_clock * 2.0f + (float)k * 2.1f + d->ph;
            float a = 0.35f + 0.65f * (0.5f + 0.5f * sinf(ph));
            PG_V3 sp = pg_v3(d->x + (k == 0 ? -7.0f : k == 1 ? 8.0f : 1.0f), d->y + (k == 0 ? 8.0f : k == 1 ? 2.0f : -8.0f), DZ + 5.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), sp, 8.0f * a + 3.0f, 8.0f * a + 3.0f, g_clock * 0.4f + (float)k, pg_rgba(255, 240, 170, (uint8_t)(230 * a)), PG3D_ADDITIVE);
        }
    }
}

static void draw_shard(const Shard *s)
{
    float fade = 1.0f - sstep(s->life - 0.5f, s->life, s->t);
    float k = s->sc * fade;
    if (k < 0.3f) return;
    PG_M4 m = m_mul3(m_t(s->p.x, s->p.y, s->p.z), pg_m4_rot_x(s->ax), pg_m4_mul(pg_m4_rot_z(s->az + s->th), pg_m4_scale(k, k, k)));
    mw_mesh(g_wedge[s->cls], s->crack ? t_crack : t_disc, &m, s->col, PG3D_TWOSIDED);
}

static void draw_flower(const Flower *f)
{
    float t = f->t;
    float grow = sstep(0.0f, 0.12f, t) * (1.0f - sstep(2.1f, 2.6f, t));
    if (grow <= 0.02f) return;
    float s = 1.0f - expf(-5.0f * t) * cosf(15.0f * t);               /* spring overshoot */
    PG_V3 head = pg_v3(f->base.x + 3.0f * sinf(t * 7.0f), f->base.y + 4.0f + 26.0f * s, f->base.z + 6.0f + 10.0f * s);
    PG_V3 prev = pg_v3(f->base.x, f->base.y, f->base.z + 1.0f);
    for (int i = 1; i <= 8; i++) {                                    /* the coiled spring: a zigzag */
        float u = (float)i / 8.0f;
        PG_V3 p = pg_v3(f->base.x + (head.x - f->base.x) * u + ((i & 1) ? 2.6f : -2.6f) * (1.0f - 0.4f * u), f->base.y + (head.y - f->base.y) * u, f->base.z + 1.0f + (head.z - f->base.z) * u);
        if (i == 8) p = head;
        quad_fx(prev, p, 0.9f, C(190, 190, 205), PG3D_UNLIT | PG3D_TWOSIDED);
        prev = p;
    }
    float sz = 30.0f * grow;
    mw_sprite(t_flower, pg_v3(head.x, head.y + 4.0f, head.z + 3.0f), sz, sz, 0.35f * sinf(t * 5.0f + f->ph), f->col, 0);
}

static void draw(bool active)
{
    draw_cabinet(active);
    draw_props(active);
    if (!active) {                                                    /* the street version: sprites, still */
        for (int i = 0; i < g_nd; i++) {
            const Disc *d = &g_d[i];
            if (d->state != S_UP) continue;
            float s = 2.0f * DR * d->sc;
            mw_sprite(t_spr, pg_v3(d->x, d->y, DZ), s, s, 0, d->clr, 0);
        }
        return;
    }
    for (int i = 0; i < g_nd; i++) draw_disc(&g_d[i]);
    for (int i = 0; i < NSH; i++) if (g_sh[i].live) draw_shard(&g_sh[i]);
    for (int i = 0; i < NFL; i++) if (g_fl[i].live) draw_flower(&g_fl[i]);
}

static void enter(void) {}

const MwBooth mw_booth_plates = {
    "plates",
    { { 200, 40, 44, 255 }, { 250, 246, 236, 255 }, { 36, 40, 60, 255 }, { 140, 30, 34, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 172, -380 }, 38.0f }
};

/* booth_skeeball.c - SKEE-BALL.
 *
 * Two arcade skee-ball machines side by side, seen from the player's end like the real ones: a long dark lane
 * between red / yellow rails, a curved ball-hop ramp, and a steeply tilted target board with three nested ring
 * pockets and two small cups in the top corners, inside a yellow wire cage with a lit marquee on top.
 *
 * A thrown ball becomes a wooden skee ball.  aim() decides where it goes: the touch picks the machine (left or
 * right half) and the nearest pocket on its board (a ray that misses the board maps height to ring: higher on
 * the screen = a higher pocket).  The core flies the ball to the lane near z = -72 and the booth takes it over
 * (ball() claims it on its first substep): it bounces once, rolls up the lane with a low rumble, flies off the
 * hop in a ballistic arc and lands in the chosen pocket (about 85 %), or on a ring collar (15 %), where it
 * rattles a third of a turn round the ring and drops into the pocket below.  It goes down the hole with a wooden
 * clunk; the pocket lights up, lamps of the LIGHT LADDER (10 lamps on both rails) light, and ticket paper spits
 * out of the dispenser on the counter.
 *   - outer ring 1 lamp, middle ring 2, centre 3, the two corner cups 4 with a star burst
 *   - one "hot" pocket per machine glows and moves every few throws: hitting it doubles the lamps, with confetti
 *   - ladder full: the prize, the lamps cascade off and the machine changes its colours (every third round the
 *     ring colours and the lane light pattern)
 *   - 30 s without a throw: the pockets light up one after another (attract mode)
 * Corner cups: a ball that "misses" a cup rattles round its rim and drops in anyway (the cups are tiny).
 *
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define NM      2
#define NPK     5
#define NL      10
#define MAXR    12
#define MAXP    12

#define LY      90.0f                  /* lane surface */
#define RB       7.0f                  /* skee ball radius */
#define Z_NEAR (-36.0f)
#define Z_RAMP0 (-136.0f)
#define Z_LIP  (-158.0f)
#define RAMP_H  12.0f
#define OY     104.0f                  /* board bottom edge, centre */
#define OZ    (-172.0f)
#define BL     124.0f                  /* board length along the slope */
#define CYC     56.0f                  /* ring centre along the slope */
#define LANE_HW 42.0f
#define RAIL_X  48.0f
#define CAGE_H  32.0f
#define HRIM     9.0f                  /* ball centre height while on a collar */
#define G       MW_GRAVITY

static const float MX[NM] = { -76.0f, 76.0f };
static const float SYv = 0.81915f, SZv = -0.57358f, NYv = 0.57358f, NZv = 0.81915f;   /* board: 55 degrees */
static const float RC[4] = { 54.0f, 38.0f, 22.0f, 9.0f };
enum { PK_OUT, PK_MID, PK_IN, PK_CL, PK_CR };
static const float PU[NPK]  = { 0, 0, 0, -52.0f, 52.0f };
static const float PW[NPK]  = { 10.0f, 26.0f, CYC, 112.0f, 112.0f };
static const float PHR[NPK] = { 5.5f, 5.0f, 6.0f, 4.6f, 4.6f };
static const int   LAMP_ADD[NPK] = { 1, 2, 3, 4, 4 };

enum { PH_PLAY, PH_FULL, PH_WIN, PH_CASCADE };
enum { R_FLY, R_ROLL, R_HOP, R_RIM, R_SETTLE, R_SINK };

typedef struct { PG_Color board, collar, ann[3], railL, railR, lamp; } Pal;
static const Pal PALS[3] = {
    { { 214, 34, 128, 255 }, { 250, 236, 205, 255 }, { { 255, 196, 30, 255 }, { 226, 40, 56, 255 }, { 34, 150, 226, 255 } }, { 226, 40, 48, 255 }, { 250, 196, 36, 255 }, { 255, 214, 80, 255 } },
    { { 22, 150, 172, 255 }, { 232, 58, 50, 255 },  { { 255, 150, 28, 255 }, { 255, 214, 50, 255 }, { 214, 40, 150, 255 } }, { 40, 110, 230, 255 }, { 255, 150, 28, 255 }, { 130, 255, 210, 255 } },
    { { 48, 70, 210, 255 }, { 255, 212, 56, 255 }, { { 226, 40, 56, 255 }, { 40, 200, 210, 255 }, { 90, 200, 70, 255 } }, { 240, 70, 160, 255 }, { 40, 200, 210, 255 }, { 255, 150, 210, 255 } },
};

typedef struct {
    int    lamps, shown;
    float  shown_t;
    int    phase;
    float  ph_t;
    int    round, pf, pt, pat;
    float  pb;
    int    hot, since_hot;
    float  hot_t;
    float  glow[NPK];
    float  tk_out, tk_target, tk_idle, tk_fade;
    float  pulse;
    PG_M4  mb;
} Mach;

typedef struct {
    bool   live;
    int    m, pk, dest, st, rk, taps;
    bool   rim;
    int    dir;
    float  t, tf;
    PG_V3  p, v, p0, T;
    float  lu, lw, lh;                 /* board-local position (RIM, SETTLE, SINK) */
    float  fu, fw, fh;                 /* local start of SETTLE */
    float  th0, th1;
    float  rx, rz, vis;
    bool   bounced;
} Roll;

typedef struct { bool used; PG_V3 at; int m, pk, dir; bool rim; uint32_t seq; } Pend;

static Mach g_m[NM];
static Roll g_r[MAXR];
static Pend g_pd[MAXP];
static uint32_t g_seq;
static float g_clock, g_idle;
static bool  g_active;

static PG_Mesh *m_cab, *m_lane, *m_ramp, *m_rail, *m_board, *m_wf, *m_ws, *m_bar, *m_marq, *m_marq_fr, *m_ball, *m_tbox;
static PG_Mesh *m_ann[3], *m_annlo[3], *m_disc, *m_cdisc, *m_col[4], *m_collo[3], *m_cupcol, *m_hole, *m_ring_lo[3];
static PG_Tex t_lane, t_board, t_wire, t_marq, t_ball, t_ticket;

/* ------------------------------------------------------------------ helpers */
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
static PG_V3 v3(float x, float y, float z) { return pg_v3(x, y, z); }
static PG_V3 bpt(int m, float u, float w, float h) { return v3(MX[m] + u, OY + w * SYv + h * NYv, OZ + w * SZv + h * NZv); }
static PG_M4 mmul(PG_M4 a, PG_M4 b) { return pg_m4_mul(a, b); }
static PG_M4 mtr(float x, float y, float z) { return pg_m4_translate(x, y, z); }

#define PCOL(ma, field) pg_color_lerp(PALS[(ma)->pf].field, PALS[(ma)->pt].field, (ma)->pb)
static PG_Color pal_ann(const Mach *ma, int k) { return pg_color_lerp(PALS[ma->pf].ann[k], PALS[ma->pt].ann[k], ma->pb); }

static float ramp_y(float z)
{
    if (z >= Z_RAMP0) return LY;
    float s = clampf((Z_RAMP0 - z) / (Z_RAMP0 - Z_LIP), 0, 1);
    return LY + RAMP_H * s * s;
}

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_lane(void)               /* u across the lane, v along it: dark, glossy, faint lines */
{
    PG_Image *im = pg_img_new(64, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 127.0f;
            float n = 0.92f + 0.16f * rn(x, y, 3);
            float ridge = 0.5f + 0.5f * sinf(u * PG_TAU * 16.0f);
            float r = 30, g = 30, b = 46;
            float k = (0.88f + 0.12f * ridge) * n;
            float sh = expf(-powf((u - 0.30f) / 0.07f, 2.0f)) * (0.35f + 0.65f * v);
            float sh2 = expf(-powf((u - 0.72f) / 0.03f, 2.0f)) * 0.5f * v;
            r = r * k + 70 * (sh + sh2); g = g * k + 76 * (sh + sh2); b = b * k + 96 * (sh + sh2);
            if (fabsf(u - 0.5f) < 0.016f && (((int)(v * 20.0f)) & 1) == 0) { r = 226; g = 208; b = 150; }
            if (fabsf(u - 0.5f) > 0.465f) { r = 214 * n; g = 100 * n; b = 36 * n; }
            if (fabsf(u - 0.5f) > 0.43f && fabsf(u - 0.5f) <= 0.465f) { r *= 0.7f; g *= 0.7f; b *= 0.8f; }
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_board(void)              /* near white sunburst + studs: tinted by the palette */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float dx = (float)x - 63.5f, dy = (float)y - 63.5f;
            float ang = atan2f(dy, dx), d = sqrtf(dx * dx + dy * dy);
            float ray = 0.5f + 0.5f * sinf(ang * 14.0f);
            float k = 0.80f + 0.20f * ray;
            float vig = 1.0f - 0.38f * clampf(d / 90.0f, 0, 1);
            float n = 0.94f + 0.12f * rn(x, y, 7);
            float c = 240.0f * k * vig * n;
            int e = (x < y ? x : y), e2 = ((127 - x) < (127 - y) ? (127 - x) : (127 - y));
            int ed = e < e2 ? e : e2;
            if (ed < 5) c *= 0.62f;
            else if (ed < 7) c = 250;
            if (rn(x, y, 19) > 0.992f) c = 255;
            if (((x / 8) + (y / 8)) % 5 == 0 && ((x & 7) == 3 || (y & 7) == 3)) c *= 0.9f;
            im->px[y * 128 + x] = px3(c, c, c);
        }
    return finish(im);
}

static PG_Tex paint_wire(void)               /* 4 x 4 wire cells on transparency */
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int cx = x & 15, cy = y & 15;
            bool line = cx < 2 || cy < 2;
            if (!line) continue;
            float hl = (cx == 0 || cy == 0) ? 1.0f : 0.72f;
            im->px[y * 64 + x] = PG_ARGB(238, (uint32_t)(255 * hl), (uint32_t)(228 * hl), (uint32_t)(110 * hl));
        }
    return finish(im);
}

static PG_Tex paint_marq(void)               /* teal marquee: lamp border, zig-zag band, a ball with speed streaks */
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    pg_img_gradient_v(im, 0, 0, 128, 64, px3(26, 178, 196), px3(8, 86, 132));
    for (int x = 0; x < 128; x++) {                              /* zig-zag band */
        float tri = fabsf(fmodf((float)x, 16.0f) - 8.0f) / 8.0f;
        int top = 44 + (int)(tri * 6.0f);
        for (int y = top; y < 58; y++) im->px[y * 128 + x] = (((x / 8) & 1) ? px3(255, 150, 30) : px3(255, 214, 60));
    }
    pg_img_rect(im, 6, 8, 38, 26, 0xFF14121Eu);                  /* dark display with red dots (no digits) */
    pg_img_frame(im, 6, 8, 38, 26, 2, px3(250, 210, 70));
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 7; i++) pg_img_disc(im, 12.0f + 4.4f * (float)i, 16.0f + 7.0f * (float)j, 1.5f, (i + j) % 3 == 0 ? px3(255, 70, 50) : px3(120, 24, 30));
    for (int i = 0; i < 4; i++) pg_img_line(im, 56.0f, 18.0f + 6.0f * (float)i, 78.0f - 3.0f * (float)i, 18.0f + 6.0f * (float)i, 2.0f, px3(255, 226, 90));
    pg_img_disc(im, 96.0f, 28.0f, 15.0f, px3(60, 14, 14));
    pg_img_disc(im, 96.0f, 28.0f, 13.5f, px3(150, 46, 30));
    pg_img_disc(im, 91.0f, 22.0f, 5.0f, px3(236, 150, 110));
    pg_img_star(im, 118.0f, 14.0f, 6.0f, 2.6f, 5, 0.2f, px3(255, 240, 150));
    pg_img_star(im, 50.0f, 40.0f, 4.0f, 1.8f, 5, 0.0f, px3(255, 240, 150));
    for (int x = 4; x < 126; x += 8) { pg_img_disc(im, (float)x, 2.5f, 2.0f, px3(255, 240, 190)); pg_img_disc(im, (float)x, 61.0f, 2.0f, px3(255, 240, 190)); }
    pg_img_noise(im, 6, 5);
    return finish(im);
}

static PG_Tex paint_ball(void)               /* polished brown-maroon wood, u around, v top to bottom */
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 31.0f;
            float grain = 0.5f + 0.5f * sinf(v * 60.0f + 3.0f * sinf(u * PG_TAU * 3.0f) + 2.0f * rn(x >> 2, 0, 5));
            float k = 0.80f + 0.20f * grain;
            float n = 0.95f + 0.1f * rn(x, y, 9);
            im->px[y * 64 + x] = px3(150.0f * k * n, 56.0f * k * n, 34.0f * k * n);
        }
    return finish(im);
}

static PG_Tex paint_ticket(void)
{
    PG_Image *im = pg_img_new(16, 32, px3(255, 214, 66));
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 16; x++) {
            if (x < 2 || x > 13) im->px[y * 16 + x] = px3(226, 60, 50);
            else if (y < 2 || y > 29) im->px[y * 16 + x] = px3(214, 160, 40);
            else if ((y & 3) == 0 && x > 4 && x < 11) im->px[y * 16 + x] = px3(250, 238, 200);
        }
    pg_img_star(im, 8.0f, 16.0f, 4.5f, 2.0f, 5, 0.0f, px3(226, 60, 50));
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static void vtx(PG_Vertex *v, float x, float y, float z, float nx, float ny, float nz, float u, float w)
{
    v->x = x; v->y = y; v->z = z; v->nx = nx; v->ny = ny; v->nz = nz; v->u = u; v->v = w; v->c = pg_rgb(255, 255, 255);
}

static PG_Mesh *mk_annulus(float r0, float r1, int seg)       /* flat ring in the XY plane, faces +z */
{
    PG_Mesh *m = pg_mesh_new((seg + 1) * 2, seg * 6);
    int vi = 0, ii = 0;
    for (int i = 0; i <= seg; i++) {
        float a = PG_TAU * (float)i / (float)seg, c = cosf(a), s = sinf(a);
        vtx(&m->v[vi++], r0 * c, r0 * s, 0, 0, 0, 1, 0.5f + 0.5f * c * r0 / r1, 0.5f + 0.5f * s * r0 / r1);
        vtx(&m->v[vi++], r1 * c, r1 * s, 0, 0, 0, 1, 0.5f + 0.5f * c, 0.5f + 0.5f * s);
    }
    for (int i = 0; i < seg; i++) {
        int a = i * 2, b = a + 1, c = a + 3, d = a + 2;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)b; m->idx[ii++] = (uint16_t)c;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
    }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *mk_grid(float x0, float x1, float y0, float y1, int nx, int ny, bool cell)   /* XY plane, faces +z */
{
    PG_Mesh *m = pg_mesh_new(nx * ny * 4, nx * ny * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            float fx0 = lerpf(x0, x1, (float)i / nx), fx1 = lerpf(x0, x1, (float)(i + 1) / nx);
            float fy0 = lerpf(y0, y1, (float)j / ny), fy1 = lerpf(y0, y1, (float)(j + 1) / ny);
            float u0 = cell ? 0 : (float)i / nx, u1 = cell ? 1 : (float)(i + 1) / nx;
            float v0 = cell ? 1 : 1.0f - (float)j / ny, v1 = cell ? 0 : 1.0f - (float)(j + 1) / ny;
            int b = vi;
            vtx(&m->v[vi++], fx0, fy0, 0, 0, 0, 1, u0, v0);
            vtx(&m->v[vi++], fx1, fy0, 0, 0, 0, 1, u1, v0);
            vtx(&m->v[vi++], fx1, fy1, 0, 0, 0, 1, u1, v1);
            vtx(&m->v[vi++], fx0, fy1, 0, 0, 0, 1, u0, v1);
            m->idx[ii++] = (uint16_t)b; m->idx[ii++] = (uint16_t)(b + 1); m->idx[ii++] = (uint16_t)(b + 2);
            m->idx[ii++] = (uint16_t)b; m->idx[ii++] = (uint16_t)(b + 2); m->idx[ii++] = (uint16_t)(b + 3);
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *mk_ramp(void)                 /* x -42..42, z Z_RAMP0 -> Z_LIP; y = ramp_y; origin at (X, 0, 0) */
{
    const int NX = 2, NZ = 6;
    PG_Mesh *m = pg_mesh_new((NX + 1) * (NZ + 1), NX * NZ * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= NZ; j++)
        for (int i = 0; i <= NX; i++) {
            float fu = (float)i / NX, fz = (float)j / NZ;
            float z = lerpf(Z_RAMP0, Z_LIP, fz);
            float dydz = -2.0f * RAMP_H * fz / (Z_RAMP0 - Z_LIP) * -1.0f;      /* dy/dz, negative toward the lip */
            dydz = -2.0f * RAMP_H * fz / (Z_RAMP0 - Z_LIP);
            PG_V3 n = pg_v3_norm(v3(0, 1, -dydz));
            vtx(&m->v[vi++], -LANE_HW + 2 * LANE_HW * fu, ramp_y(z), z, n.x, n.y, n.z, fu, 0.9f - 0.2f * fz);
        }
    for (int j = 0; j < NZ; j++)
        for (int i = 0; i < NX; i++) {
            int a = j * (NX + 1) + i, b = a + 1, c = a + NX + 1, d = c + 1;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
            m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *mk_collar(float R, float h, float thick, int seg)
{
    const float prof[] = { R, 0, R, h, R - thick, h, R - thick, 0 };
    return mw_mesh_lathe(prof, 4, seg, false, false);
}

static void free_mesh(PG_Mesh **m) { if (*m) pg_mesh_free(*m); *m = NULL; }

/* ------------------------------------------------------------------ rounds, lamps, palettes */
static void pick_hot(Mach *ma)
{
    int h = pg_rand_int(0, NPK - 1);
    if (h == ma->hot) h = (h + 1 + pg_rand_int(0, NPK - 2)) % NPK;
    ma->hot = h; ma->since_hot = 0; ma->hot_t = 0;
}

static void init(void)
{
    m_cab = pg_mesh_box(56.0f, 44.8f, 61.0f);
    m_lane = pg_mesh_floor(LANE_HW, 50.0f, 2, 8);
    m_ramp = mk_ramp();
    m_rail = pg_mesh_box(6.0f, 6.0f, 61.0f);
    m_board = mk_grid(-62.0f, 62.0f, -2.0f, BL + 2.0f, 4, 4, false);
    m_wf = mk_grid(-62.0f, 62.0f, 0.0f, BL, 4, 4, true);
    m_ws = mk_grid(0.0f, BL, 0.0f, CAGE_H, 4, 1, true);
    m_bar = pg_mesh_box(1.0f, 1.0f, 1.0f);
    m_marq = pg_mesh_quad(60.0f, 17.0f);
    m_marq_fr = pg_mesh_bevel_box(63.5f, 20.5f, 2.6f, 1.2f);
    m_ball = pg_mesh_sphere(1.0f, 12, 8);
    m_tbox = pg_mesh_bevel_box(11.0f, 3.6f, 5.0f, 1.0f);
    m_ann[0] = mk_annulus(RC[1] - 0.6f, RC[0] - 1.0f, 30);
    m_ann[1] = mk_annulus(RC[2] - 0.6f, RC[1] - 1.0f, 24);
    m_ann[2] = mk_annulus(0.0f, RC[2] - 1.0f, 18);
    m_annlo[0] = mk_annulus(RC[1] - 0.6f, RC[0] - 1.0f, 14);
    m_annlo[1] = mk_annulus(RC[2] - 0.6f, RC[1] - 1.0f, 12);
    m_annlo[2] = mk_annulus(0.0f, RC[2] - 1.0f, 10);
    m_disc = mk_annulus(0.0f, 1.0f, 10);
    m_cdisc = mk_annulus(0.0f, 7.0f, 10);
    m_hole = m_disc;
    m_col[0] = mk_collar(RC[0], 4.4f, 3.2f, 30);
    m_col[1] = mk_collar(RC[1], 4.4f, 3.2f, 24);
    m_col[2] = mk_collar(RC[2], 4.4f, 3.2f, 18);
    m_col[3] = mk_collar(RC[3], 3.0f, 2.4f, 10);
    m_cupcol = mk_collar(8.5f, 3.8f, 2.6f, 8);
    for (int i = 0; i < 3; i++) m_ring_lo[i] = mk_annulus(RC[i] - 3.0f, RC[i], i == 0 ? 16 : 12);
    for (int i = 0; i < 3; i++) m_collo[i] = NULL;
    t_lane = paint_lane(); t_board = paint_board(); t_wire = paint_wire(); t_marq = paint_marq(); t_ball = paint_ball(); t_ticket = paint_ticket();

    memset(g_m, 0, sizeof g_m); memset(g_r, 0, sizeof g_r); memset(g_pd, 0, sizeof g_pd);
    g_clock = 0; g_idle = 0; g_active = false; g_seq = 0;
    for (int i = 0; i < NM; i++) {
        Mach *ma = &g_m[i];
        ma->mb = mmul(mtr(MX[i], OY, OZ), pg_m4_rot_x(-0.610865f));
        ma->pf = ma->pt = i == 0 ? 0 : 1; ma->pb = 0; ma->pat = i; ma->hot = -1;
        pick_hot(ma);
        ma->lamps = ma->shown = 0;
    }
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &m_cab, &m_lane, &m_ramp, &m_rail, &m_board, &m_wf, &m_ws, &m_bar, &m_marq, &m_marq_fr, &m_ball, &m_tbox,
                        &m_ann[0], &m_ann[1], &m_ann[2], &m_annlo[0], &m_annlo[1], &m_annlo[2], &m_disc, &m_cdisc,
                        &m_col[0], &m_col[1], &m_col[2], &m_col[3], &m_cupcol, &m_ring_lo[0], &m_ring_lo[1], &m_ring_lo[2] };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) free_mesh(all[i]);
    m_hole = NULL;
}

static void next_round(Mach *ma)
{
    ma->round++;
    ma->lamps = ma->shown = 0;
    ma->phase = PH_PLAY; ma->ph_t = 0;
    if (ma->round % 3 == 0) {                          /* new ring colours and a new light pattern every third round */
        ma->pf = ma->pt; ma->pt = (ma->pt + 1) % 3; ma->pb = 0.0f;
        ma->pat = (ma->pat + 1) % 3;
    }
}

/* ------------------------------------------------------------------ scoring */
static void score(int mi, int pk)
{
    Mach *ma = &g_m[mi];
    bool hot = (pk == ma->hot);
    int add = LAMP_ADD[pk] * (hot ? 2 : 1);
    PG_V3 at = bpt(mi, PU[pk], PW[pk], 12.0f);
    ma->glow[pk] = 1.0f;
    ma->pulse = 1.0f;
    if (ma->phase == PH_PLAY) { ma->lamps += add; if (ma->lamps > NL) ma->lamps = NL; }
    ma->tk_target += 11.0f * (float)LAMP_ADD[pk];
    if (ma->tk_target > 66.0f) ma->tk_target = 66.0f;
    ma->tk_idle = 0; ma->tk_fade = 0;
    if (g_active) {
        mw_cheer(at);
        PG_Color gold = C(255, 220, 90);
        if (pk == PK_IN) { mw_fx_stars(at, 8, gold); mw_fx_ring(at, 34.0f, gold); }
        if (pk >= PK_CL) { mw_fx_stars(at, 20, gold); mw_fx_ring(at, 44.0f, C(255, 240, 160)); mw_fx_confetti(at, 10); }
        if (hot) { mw_fx_confetti(at, 34); mw_fx_stars(at, 10, C(255, 250, 180)); }
        pg_tone(PG_WAVE_NOISE, 1300.0f, 800.0f, 110.0f, 0.035f);          /* a soft ticket ratchet */
    }
    if (hot) pick_hot(ma);
}

/* ------------------------------------------------------------------ the balls */
static void roll_setup_target(Roll *r)
{
    int pk = r->pk;
    if (r->rim) {
        if (pk <= PK_IN) {
            float Rc = RC[pk] - 1.6f;
            r->rk = pk;
            r->th0 = -PG_PI * 0.5f + (float)r->dir * 2.18f; r->th1 = -PG_PI * 0.5f + (float)r->dir * 0.09f;
            r->lu = Rc * cosf(r->th0); r->lw = CYC + Rc * sinf(r->th0);
            r->dest = pk == PK_OUT ? PK_OUT : pk == PK_MID ? PK_OUT : PK_MID;
        } else {
            r->rk = -1;
            r->th0 = pg_rand_range(0.0f, PG_TAU); r->th1 = r->th0 + (float)r->dir * 2.1f;
            r->lu = PU[pk] + 7.0f * cosf(r->th0); r->lw = PW[pk] + 7.0f * sinf(r->th0);
            r->dest = pk;
        }
        r->lh = HRIM;
    } else {
        r->dest = pk;
        r->lu = PU[pk] + pg_rand_range(-1.8f, 1.8f);
        r->lw = PW[pk] + (pk == PK_OUT ? 4.0f : pk == PK_MID ? 3.5f : 3.0f);
        r->lh = RB;
    }
    r->T = bpt(r->m, r->lu, r->lw, r->lh);
}

static void claim(MwBall *b)
{
    int bi = -1;
    float bd = 1e30f; uint32_t bs = 0xFFFFFFFFu;
    for (int i = 0; i < MAXP; i++) {
        if (!g_pd[i].used) continue;
        PG_V3 d = pg_v3_sub(g_pd[i].at, b->aim);
        float l = pg_v3_dot(d, d);
        if (l < 100.0f && (g_pd[i].seq < bs || bi < 0)) { bi = i; bd = l; bs = g_pd[i].seq; }
    }
    (void)bd;
    int slot = -1;
    for (int i = 0; i < MAXR; i++) if (!g_r[i].live) { slot = i; break; }
    if (slot < 0) slot = 0;
    Roll *r = &g_r[slot];
    memset(r, 0, sizeof *r);
    r->live = true; r->st = R_FLY; r->p = b->p; r->v = b->v; r->vis = 1.0f;
    if (bi >= 0) {
        r->m = g_pd[bi].m; r->pk = g_pd[bi].pk; r->rim = g_pd[bi].rim; r->dir = g_pd[bi].dir;
        g_pd[bi].used = false;
    } else {
        r->m = b->aim.x < 0 ? 0 : 1; r->pk = pg_rand_int(0, PK_IN); r->rim = false; r->dir = 1;
    }
    r->rx = pg_rand_range(0, PG_TAU); r->rz = pg_rand_range(0, PG_TAU);
    roll_setup_target(r);
    Mach *ma = &g_m[r->m];
    if (++ma->since_hot >= 5) pick_hot(ma);
    g_idle = 0;
    b->live = false;
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    if (b->user) return;
    b->user = (void *)1;
    claim(b);
}

static void roll_finish_sound(void)
{
    if (!g_active) return;
    pg_sfx_thud(0.35f);
    pg_tone(PG_WAVE_SINE, 190.0f, 110.0f, 130.0f, 0.16f);
}

static void roll_update(Roll *r)
{
    const float dt = PG_DT;
    switch (r->st) {
    case R_FLY:
        for (int s = 0; s < 4 && r->st == R_FLY; s++) {
            float h = dt * 0.25f;
            r->p.x += r->v.x * h; r->p.y += r->v.y * h + 0.5f * G * h * h; r->p.z += r->v.z * h;
            r->v.y += G * h;
            r->rx -= 7.0f * h;
            if (r->p.y <= LY + RB && r->v.y < 0) {
                r->p.y = LY + RB;
                if (!r->bounced && r->v.y < -80.0f) {
                    r->v.y = -r->v.y * 0.22f; r->bounced = true;
                    if (g_active) mw_snd_knock_wood(260.0f);
                } else {
                    float sp = 255.0f + 8.0f * (float)(r->pk & 3);
                    r->v = v3(clampf(r->v.x, -22.0f, 22.0f), 0, -sp);
                    r->st = R_ROLL;
                    if (g_active) pg_tone(PG_WAVE_NOISE, 120.0f, 80.0f, 360.0f, 0.075f);          /* the quiet rumble */
                }
            }
        }
        break;
    case R_ROLL: {
        float sp = -r->v.z;
        r->p.z += r->v.z * dt;
        r->p.x += r->v.x * dt; r->v.x *= 1.0f - 1.4f * dt;
        float cx = MX[r->m];
        r->p.x = clampf(r->p.x, cx - LANE_HW + RB, cx + LANE_HW - RB);
        r->p.y = ramp_y(r->p.z) + RB;
        r->rx -= sp / RB * dt;
        if (r->p.z <= Z_LIP) {
            r->p0 = r->p;
            PG_V3 d = pg_v3_sub(r->T, r->p0);
            r->tf = clampf(pg_v3_len(d) / 300.0f, 0.52f, 0.74f);
            r->v = v3(d.x / r->tf, d.y / r->tf - 0.5f * G * r->tf, d.z / r->tf);
            r->t = 0; r->st = R_HOP;
            if (g_active) { mw_snd_knock_wood(380.0f); pg_sfx_whoosh(0.07f); }
        }
        break; }
    case R_HOP:
        r->t += dt;
        r->p = v3(r->p0.x + r->v.x * r->t, r->p0.y + r->v.y * r->t + 0.5f * G * r->t * r->t, r->p0.z + r->v.z * r->t);
        r->rx -= 7.0f * dt; r->rz += 3.0f * dt;
        if (r->t >= r->tf) {
            r->p = r->T;
            if (g_active) mw_snd_knock_wood(300.0f);
            if (r->rim) { r->st = R_RIM; r->t = 0; r->taps = 0; }
            else { r->st = R_SETTLE; r->t = 0; r->fu = r->lu; r->fw = r->lw; r->fh = r->lh; }
        }
        break;
    case R_RIM: {
        const float DUR = 0.95f;
        r->t += dt;
        float k = clampf(r->t / DUR, 0, 1);
        float e = k * k * (3 - 2 * k) * 0.5f + k * 0.5f;
        float th = lerpf(r->th0, r->th1, e);
        float cu, cw, Rc;
        if (r->rk >= 0) { cu = 0; cw = CYC; Rc = RC[r->rk] - 1.6f; }
        else { cu = PU[r->pk]; cw = PW[r->pk]; Rc = 7.0f; }
        r->lu = cu + Rc * cosf(th); r->lw = cw + Rc * sinf(th);
        r->lh = HRIM + 1.6f * fabsf(sinf(k * PG_PI * 5.0f));
        r->rx -= 5.0f * dt;
        if (r->taps < 3 && k > 0.2f + 0.3f * (float)r->taps) { r->taps++; if (g_active) mw_snd_knock_wood(150.0f); }
        r->p = bpt(r->m, r->lu, r->lw, r->lh);
        if (k >= 1.0f) { r->st = R_SETTLE; r->t = 0; r->fu = r->lu; r->fw = r->lw; r->fh = r->lh; }
        break; }
    case R_SETTLE: {
        const float DUR = 0.30f;
        r->t += dt;
        float k = clampf(r->t / DUR, 0, 1), e = k * k * (3 - 2 * k);
        r->lu = lerpf(r->fu, PU[r->dest], e); r->lw = lerpf(r->fw, PW[r->dest], e);
        r->lh = lerpf(r->fh, RB, e) + 2.6f * sinf(k * PG_PI) * (r->fh > RB + 1.0f ? 0.6f : 1.0f);
        r->p = bpt(r->m, r->lu, r->lw, r->lh);
        r->rx -= 4.0f * dt;
        if (k >= 1.0f) { r->st = R_SINK; r->t = 0; r->taps = 0; }
        break; }
    case R_SINK: {
        const float DUR = 0.28f;
        r->t += dt;
        float k = clampf(r->t / DUR, 0, 1);
        r->lh = RB * (1.0f - 1.9f * k * k);
        r->vis = 1.0f - 0.8f * k;
        r->p = bpt(r->m, PU[r->dest], PW[r->dest], r->lh);
        if (!r->taps && k > 0.3f) { r->taps = 1; roll_finish_sound(); }
        if (k >= 1.0f) { score(r->m, r->dest); r->live = false; }
        break; }
    default: break;
    }
}

/* ------------------------------------------------------------------ aiming */
static int pocket_at(float u, float w)
{
    if (w > CYC + RC[0] + 5.0f) return u < 0 ? PK_CL : PK_CR;
    for (int k = PK_CL; k <= PK_CR; k++) {
        float dx = u - PU[k], dy = w - PW[k];
        if (dx * dx + dy * dy < 20.0f * 20.0f) return k;
    }
    float rho = sqrtf(u * u + (w - CYC) * (w - CYC));
    return rho < 17.0f ? PK_IN : rho < 38.0f ? PK_MID : PK_OUT;
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.05f) return false;
    float t;
    if (!mw_ray_plane_z(ro, rd, -200.0f, &t)) return false;
    float xr = ro.x + rd.x * t, yr = ro.y + rd.y * t;
    int m = xr < 0 ? 0 : 1;
    PG_V3 O = v3(MX[m], OY, OZ), N = v3(0, NYv, NZv), S = v3(0, SYv, SZv);
    float u = xr - MX[m], w = 0;
    bool onb = false;
    float dn = pg_v3_dot(rd, N);
    if (dn < -1e-4f) {
        float tb = pg_v3_dot(pg_v3_sub(O, ro), N) / dn;
        if (tb > 0) {
            PG_V3 p = pg_v3_add(ro, pg_v3_scale(rd, tb));
            float uu = p.x - MX[m], ww = pg_v3_dot(pg_v3_sub(p, O), S);
            if (fabsf(uu) < 80.0f && ww > -45.0f && ww < BL + 45.0f) { onb = true; u = uu; w = ww; }
        }
    }
    int pk;
    if (onb) pk = pocket_at(u, w);
    else {
        float s = clampf((yr - 112.0f) / 100.0f, 0, 1);
        pk = s < 0.28f ? PK_OUT : s < 0.55f ? PK_MID : s < 0.78f ? PK_IN : (u < 0 ? PK_CL : PK_CR);
    }
    Pend *pd = NULL;
    for (int i = 0; i < MAXP; i++) if (!g_pd[i].used) { pd = &g_pd[i]; break; }
    if (!pd) { pd = &g_pd[0]; for (int i = 1; i < MAXP; i++) if (g_pd[i].seq < pd->seq) pd = &g_pd[i]; }
    float lx = MX[m] + clampf(u * 0.30f, -16.0f, 16.0f);
    PG_V3 at = v3(lx, LY + RB - 0.8f, -74.0f);
    pd->used = true; pd->at = at; pd->m = m; pd->pk = pk; pd->seq = ++g_seq;
    pd->rim = pg_randf() < (pk >= PK_CL ? 0.25f : 0.15f);
    pd->dir = pg_randf() < 0.5f ? -1 : 1;
    *hit = at;
    return true;
}

static PG_V3 hint(void)
{
    int m = g_m[0].lamps <= g_m[1].lamps ? 0 : 1;
    int h = g_m[m].hot < 0 ? PK_MID : g_m[m].hot;
    return bpt(m, PU[h], PW[h], 16.0f);
}

/* ------------------------------------------------------------------ update */
static void update(bool active)
{
    const float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (active) g_idle += dt;
    bool attract = active && g_idle > 30.0f;

    for (int i = 0; i < NM; i++) {
        Mach *ma = &g_m[i];
        if (ma->pb < 1.0f) { ma->pb += dt * 0.7f; if (ma->pb >= 1.0f) { ma->pb = 1.0f; ma->pf = ma->pt; } }
        for (int k = 0; k < NPK; k++) ma->glow[k] *= expf(-1.3f * dt);
        ma->pulse *= expf(-1.5f * dt);
        if (attract) {
            int idx = ((int)(g_clock * 1.6f) + i * 3) % 6;
            if (idx < NPK) ma->glow[idx] = fmaxf(ma->glow[idx], 0.8f);
        }
        ma->hot_t += dt;
        if (ma->hot_t > 11.0f) pick_hot(ma);

        /* ladder lamps light one after another */
        if (ma->phase != PH_CASCADE && ma->shown < ma->lamps) {
            ma->shown_t += dt;
            if (ma->shown_t > 0.12f) { ma->shown_t = 0; ma->shown++; }
        }
        /* tickets */
        if (ma->tk_out < ma->tk_target) ma->tk_out = fminf(ma->tk_target, ma->tk_out + 38.0f * dt);
        else if (ma->tk_out > 0) {
            ma->tk_idle += dt;
            if (ma->tk_idle > 3.5f && ma->tk_out > 16.0f) {                    /* the strip tears off and the slot is empty again */
                ma->tk_fade += dt * 3.0f;
                if (ma->tk_fade >= 1.0f) { ma->tk_out = ma->tk_target = 0; ma->tk_fade = 0; ma->tk_idle = 0; }
            }
        }
        /* round phases */
        switch (ma->phase) {
        case PH_PLAY:
            if (ma->lamps >= NL && ma->shown >= NL && active) ma->phase = PH_FULL;
            break;
        case PH_FULL:
            if (active && !mw_prize_busy()) {
                mw_prize(bpt(i, 0, CYC, 22.0f));
                ma->phase = PH_WIN; ma->ph_t = 0;
            }
            break;
        case PH_WIN:
            ma->ph_t += dt;
            if (ma->ph_t > 1.2f && (!mw_prize_busy() || ma->ph_t > 8.0f)) { ma->phase = PH_CASCADE; ma->ph_t = 0; }
            break;
        case PH_CASCADE:
            ma->ph_t += dt;
            if (ma->ph_t > 0.09f) {
                ma->ph_t = 0;
                if (ma->shown > 0) ma->shown--;
                else next_round(ma);
            }
            break;
        default: break;
        }
    }
    for (int i = 0; i < MAXR; i++) if (g_r[i].live) roll_update(&g_r[i]);
}

/* ------------------------------------------------------------------ drawing */
#define F_BG (PG3D_BG | PG3D_TWOSIDED)

static float lamp_pat(int pat, int i, float t)
{
    switch (pat % 3) {
    case 0: { float ph = fmodf(t * 0.45f - (float)i * 0.1f + 10.0f, 1.0f); return ph < 0.35f ? 1.0f - ph / 0.35f : 0.0f; }
    case 1: { float s = 0.5f + 0.5f * sinf(t * 1.4f + (float)(i & 1) * PG_PI); return s * s; }
    default: { float c = fabsf(fmodf(t * 0.5f, 2.0f) - 1.0f) * 9.0f; float d = fabsf((float)i - c); return d < 2.0f ? 1.0f - d * 0.5f : 0.0f; }
    }
}

static void bulb(PG_V3 p, float size, PG_Color c, float lit, bool glow)
{
    PG_Color dim = C(58, 40, 40);
    PG_Color cc = pg_color_lerp(dim, c, lit);
    mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, size, size, 0, cc, PG3D_BG | PG3D_UNLIT);
    if (glow && lit > 0.15f) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, size * 2.5f, size * 2.5f, 0, pg_rgba(c.r, c.g, c.b, (uint8_t)(130.0f * lit)), PG3D_ADDITIVE);
}

static void draw_cabinet(int mi)
{
    PG_M4 m = mtr(MX[mi], 44.8f, -97.0f);
    mw_mesh(m_cab, mw_tex(MW_TEX_PAINT), &m, C(28, 82, 200), PG3D_BG);
}

static void draw_lane(int mi, bool detail)
{
    Mach *ma = &g_m[mi];
    float X = MX[mi];
    PG_M4 m = mtr(X, LY, -86.0f);
    mw_mesh(m_lane, t_lane, &m, C(255, 255, 255), F_BG);
    m = mtr(X, 0, 0);
    if (detail) mw_mesh(m_ramp, t_lane, &m, C(255, 240, 230), F_BG);
    m = mtr(X - RAIL_X, LY + 6.0f, -97.0f);
    mw_mesh(m_rail, mw_tex(MW_TEX_PAINT), &m, PCOL(ma, railL), PG3D_BG);
    m = mtr(X + RAIL_X, LY + 6.0f, -97.0f);
    mw_mesh(m_rail, mw_tex(MW_TEX_PAINT), &m, PCOL(ma, railR), PG3D_BG);
    if (!detail) return;
    /* the light ladder: one lamp per step, on both rails */
    PG_Color lc = PCOL(ma, lamp);
    for (int i = 0; i < NL; i++) {
        float z = -52.0f - 10.5f * (float)i;
        float lit = i < ma->shown ? 1.0f : 0.0f;
        if (lit > 0 && ma->phase >= PH_FULL) lit = 0.75f + 0.25f * sinf(g_clock * 3.6f + (float)i * 0.6f);
        float idle = 0.30f * lamp_pat(ma->pat, i, g_clock);
        float v = lit > 0 ? lit : idle;
        PG_Color c = lit > 0 ? lc : pg_color_lerp(C(120, 90, 90), lc, 0.5f);
        for (int s = -1; s <= 1; s += 2) bulb(v3(X + (float)s * RAIL_X, LY + 13.4f, z), lit > 0 ? 6.6f : 5.0f, c, v, lit > 0);
    }
}

static void draw_board(int mi, bool detail)
{
    Mach *ma = &g_m[mi];
    PG_M4 mb = ma->mb;
    PG_Color white = C(255, 255, 255);
    mw_mesh(m_board, t_board, &mb, PCOL(ma, board), F_BG);
    float pulse = 0.5f + 0.5f * sinf(g_clock * 2.6f);
    for (int k = 0; k < 3; k++) {
        float g = clampf(ma->glow[k] + (ma->hot == k ? 0.14f + 0.10f * pulse : 0.0f), 0, 1);
        PG_Color c = pg_color_lerp(pal_ann(ma, k), C(255, 255, 235), 0.62f * g);
        PG_M4 m = mmul(mb, mtr(0, CYC, 0.15f));
        mw_mesh(detail ? m_ann[k] : m_annlo[k], mw_tex(MW_TEX_PAINT), &m, c, F_BG);
    }
    PG_Color cupc = pal_ann(ma, 0);
    for (int k = PK_CL; detail && k <= PK_CR; k++) {
        float g = clampf(ma->glow[k] + (ma->hot == k ? 0.14f + 0.10f * pulse : 0.0f), 0, 1);
        PG_M4 m = mmul(mb, mmul(mtr(PU[k], PW[k], 0.15f), pg_m4_scale(8.5f / 7.0f, 8.5f / 7.0f, 1)));
        mw_mesh(m_cdisc, mw_tex(MW_TEX_PAINT), &m, pg_color_lerp(cupc, C(255, 255, 235), 0.62f * g), F_BG);
    }
    PG_Color hc = C(20, 8, 22);
    for (int k = 0; detail && k < NPK; k++) {
        PG_M4 m = mmul(mb, mmul(mtr(PU[k], PW[k], 0.45f), pg_m4_scale(PHR[k], PHR[k], 1)));
        mw_mesh(m_hole, mw_tex(MW_TEX_PAINT), &m, hc, F_BG);
    }
    PG_Color cc = PCOL(ma, collar);
    if (!detail) {
        for (int i = 0; i < 3; i++) {
            PG_M4 m = mmul(mb, mtr(0, CYC, 0.5f));
            mw_mesh(m_ring_lo[i], mw_tex(MW_TEX_PAINT), &m, cc, F_BG);
        }
        return;
    }
    PG_M4 up = pg_m4_rot_x(PG_PI * 0.5f);
    for (int i = 0; i < 4; i++) {
        PG_M4 m = mmul(mb, mmul(mtr(0, CYC, 0), up));
        mw_mesh(m_col[i], mw_tex(MW_TEX_PAINT), &m, cc, PG3D_BG);
    }
    for (int k = PK_CL; k <= PK_CR; k++) {
        PG_M4 m = mmul(mb, mmul(mtr(PU[k], PW[k], 0), up));
        mw_mesh(m_cupcol, mw_tex(MW_TEX_PAINT), &m, cc, PG3D_BG);
    }
    (void)white;
    /* hot pocket and flashed pockets glow */
    for (int k = 0; k < NPK; k++) {
        float g = ma->glow[k];
        float hotg = ma->hot == k ? 0.55f + 0.45f * pulse : 0.0f;
        float a = fmaxf(g, hotg * 0.8f);
        if (a < 0.05f) continue;
        PG_V3 p = bpt(mi, PU[k], PW[k], 4.0f);
        float sz = (k >= PK_CL ? 24.0f : 30.0f) * (0.8f + 0.5f * a);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, sz, sz, 0, pg_rgba(255, 226, 130, (uint8_t)(200.0f * a)), PG3D_ADDITIVE);
        if (hotg > 0.3f) mw_sprite(pg3d_builtin(PG3D_TEX_STAR), bpt(mi, PU[k], PW[k], 14.0f), 12.0f, 12.0f, g_clock * 0.5f, pg_rgba(255, 244, 170, (uint8_t)(220.0f * hotg)), PG3D_ADDITIVE);
    }
}

static void draw_shadows(int mi, bool lane)
{
    for (int i = 0; i < MAXR; i++) {
        const Roll *r = &g_r[i];
        if (!r->live || r->m != mi) continue;
        if (lane != (r->st == R_FLY || r->st == R_ROLL)) continue;
        if (r->st == R_FLY || (r->st == R_ROLL)) {
            float h = r->p.y - RB - LY;
            mw_shadow(r->p.x, LY + 0.5f, r->p.z, RB * (1.5f + h * 0.006f), 0.65f / (1.0f + h / 60.0f));
        } else if (r->st == R_HOP) {
            PG_V3 p = r->p;                                    /* shadow dropped onto the board plane along its normal */
            float hh = (p.y - OY) * NYv + (p.z - OZ) * NZv;
            if (hh > 0 && hh < 90.0f) {
                PG_V3 q = v3(p.x, p.y - hh * NYv, p.z - hh * NZv);
                mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), q, RB * 2.6f, RB * 2.0f, 0, pg_rgba(255, 255, 255, (uint8_t)(190.0f / (1.0f + hh / 50.0f))), PG3D_BG | PG3D_UNLIT);
            }
        } else if (r->st != R_SINK || r->lh > 0) {
            PG_V3 q = bpt(mi, r->lu, r->lw, 0.6f);
            mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), q, RB * 2.4f, RB * 1.9f, 0, pg_rgba(255, 255, 255, 190), PG3D_BG | PG3D_UNLIT);
        }
    }
}

static void draw_cage(int mi, bool detail)
{
    Mach *ma = &g_m[mi];
    PG_M4 mb = ma->mb;
    PG_Color yel = C(250, 198, 38);
    PG_M4 m;
    static const float bars[8][6] = {                 /* centre u,w,h and half sizes */
        { 0, 0, CAGE_H, 62, 1.7f, 1.7f }, { 0, BL, CAGE_H, 62, 1.7f, 1.7f },
        { -62, BL * 0.5f, CAGE_H, 1.7f, BL * 0.5f, 1.7f }, { 62, BL * 0.5f, CAGE_H, 1.7f, BL * 0.5f, 1.7f },
        { -62, BL, CAGE_H * 0.5f, 1.7f, 1.7f, CAGE_H * 0.5f }, { 62, BL, CAGE_H * 0.5f, 1.7f, 1.7f, CAGE_H * 0.5f },
        { -62, 0, CAGE_H * 0.5f, 1.7f, 1.7f, CAGE_H * 0.5f }, { 62, 0, CAGE_H * 0.5f, 1.7f, 1.7f, CAGE_H * 0.5f },
    };
    if (detail) {
        m = mmul(mb, mtr(0, 0, CAGE_H));
        mw_mesh(m_wf, t_wire, &m, C(255, 236, 140), F_BG);
        PG_M4 P = pg_m4_identity();
        P.m[0] = 0; P.m[1] = 1; P.m[2] = 0;  P.m[4] = 0; P.m[5] = 0; P.m[6] = 1;  P.m[8] = 1; P.m[9] = 0; P.m[10] = 0;
        for (int s = -1; s <= 1; s += 2) {
            m = mmul(mb, mmul(mtr(62.0f * (float)s, 0, 0), P));
            mw_mesh(m_ws, t_wire, &m, C(255, 236, 140), F_BG);
        }
    }
    for (int i = 0; i < (detail ? 8 : 4); i++) {
        m = mmul(mb, mmul(mtr(bars[i][0], bars[i][1], bars[i][2]), pg_m4_scale(bars[i][3], bars[i][4], bars[i][5])));
        mw_mesh(m_bar, mw_tex(MW_TEX_PAINT), &m, yel, PG3D_BG);
    }
    if (!detail) return;
    /* chase bulbs along the top bar */
    PG_Color lc = PCOL(ma, lamp);
    for (int i = 0; i < 11; i++) {
        float u = -54.0f + 10.8f * (float)i;
        float v = 0.25f + 0.55f * lamp_pat(ma->pat + 1, i, g_clock + 3.0f) + 0.5f * ma->pulse;
        bulb(bpt(mi, u, BL, CAGE_H + 2.2f), 4.8f, lc, clampf(v, 0, 1), true);
    }
}

static void draw_marquee(int mi, bool detail)
{
    Mach *ma = &g_m[mi];
    PG_M4 base = mmul(mtr(MX[mi], 239.0f, -250.0f), pg_m4_rot_x(0.22f));
    PG_M4 m = mmul(base, mtr(0, 0, -3.0f));
    if (detail) mw_mesh(m_marq_fr, mw_tex(MW_TEX_PAINT), &m, C(206, 40, 44), PG3D_BG);
    m = mmul(base, mtr(0, 0, 0.1f));
    mw_mesh(m_marq, t_marq, &m, C(255, 255, 255), F_BG);
    if (!detail) return;
    PG_Color lc = PCOL(ma, lamp);
    for (int i = 0; i < 14; i++) {
        float u = -57.0f + 8.77f * (float)i;
        for (int s = -1; s <= 1; s += 2) {
            PG_V3 p = pg_m4_apply(&base, v3(u, 18.6f * (float)s, 1.4f));
            float v = 0.30f + 0.7f * lamp_pat(ma->pat, i + (s > 0 ? 5 : 0), g_clock) + 0.5f * ma->pulse;
            bulb(p, 4.2f, lc, clampf(v, 0, 1), i % 2 == 0);
        }
    }
}

static void tick_pos(float d, float *x, float *y, float *z, bool *flat)
{
    const float FL = 16.0f;
    *flat = d <= FL;
    if (d <= FL) { *y = 88.5f; *z = -16.0f + d; }
    else { *y = 88.5f - (d - FL) * 0.97f; *z = 0.9f + (d - FL) * 0.05f; }
    *x = 0;
}

static void draw_tickets(int mi)
{
    Mach *ma = &g_m[mi];
    float X = MX[mi] + (mi == 0 ? 30.0f : -30.0f);
    PG_M4 m = mtr(X, 88.0f + 3.6f, -22.0f);
    mw_mesh(m_tbox, mw_tex(MW_TEX_PAINT), &m, C(206, 38, 52), PG3D_BG);
    mw_sprite(pg3d_builtin(PG3D_TEX_DISC), v3(X + 7.0f, 88.0f + 7.4f, -18.0f), 2.6f, 2.6f, 0, g_active ? C(120, 255, 140) : C(60, 120, 70), PG3D_BG | PG3D_UNLIT);
    if (ma->tk_out < 0.5f) return;
    float shrink = 1.0f - clampf(ma->tk_fade, 0, 1);
    const float TL = 11.0f, TW = 6.0f * shrink;
    unsigned fl = PG3D_BG | PG3D_TWOSIDED | PG3D_NOFOG;
    for (int i = 0; i < 7; i++) {
        float d0 = (float)i * TL, d1 = d0 + TL - 0.8f;
        if (d0 >= ma->tk_out) break;
        d1 = fminf(d1, ma->tk_out);
        float dm = 0.5f * (d0 + d1);
        float ds[3] = { d0, dm, d1 };
        PG_V3 pt[3]; bool fls[3];
        for (int k = 0; k < 3; k++) {
            float x, y, z;
            tick_pos(ds[k], &x, &y, &z, &fls[k]);
            x = X + 1.2f * sinf(g_clock * 1.3f + ds[k] * 0.12f) * (fls[k] ? 0.0f : 1.0f);
            pt[k] = v3(x, y, z);
        }
        for (int seg = 0; seg < 2; seg++) {
            PG_V3 a = pt[seg], b = pt[seg + 1];
            PG_Vertex v[4];
            float vy0 = seg ? 0.5f : 0.0f, vy1 = seg ? 1.0f : 0.5f;
            bool flat = fls[seg] && fls[seg + 1];
            PG_V3 n = flat ? v3(0, 1, 0) : v3(0, 0.3f, 1);
            vtx(&v[0], a.x - TW * 0.5f, a.y, a.z, n.x, n.y, n.z, 0, vy0);
            vtx(&v[1], a.x + TW * 0.5f, a.y, a.z, n.x, n.y, n.z, 1, vy0);
            vtx(&v[2], b.x + TW * 0.5f, b.y, b.z, n.x, n.y, n.z, 1, vy1);
            vtx(&v[3], b.x - TW * 0.5f, b.y, b.z, n.x, n.y, n.z, 0, vy1);
            mw_tri(t_ticket, &v[0], &v[1], &v[2], fl);
            mw_tri(t_ticket, &v[0], &v[2], &v[3], fl);
        }
    }
}

static void draw_roll(const Roll *r)
{
    float s = RB * r->vis;
    PG_M4 M = mmul(mtr(r->p.x, r->p.y, r->p.z), mmul(pg_m4_rot_z(r->rz), mmul(pg_m4_rot_x(r->rx), pg_m4_scale(s, s, s))));
    float dk = r->st == R_SINK ? 1.0f - 0.6f * clampf(r->t / 0.28f, 0, 1) : 1.0f;
    PG_Color tint = C((int)(255 * dk), (int)(255 * dk), (int)(255 * dk));
    mw_mesh(m_ball, t_ball, &M, tint, 0);
    if (r->st != R_SINK) mw_shine(r->p, s * 1.02f, 0.85f);
}

static void draw(bool active)
{
    for (int i = 0; i < NM; i++) {
        draw_cabinet(i);
        draw_marquee(i, active);
        draw_board(i, active);
        if (active) draw_shadows(i, false);
        draw_cage(i, active);
        draw_lane(i, active);
        if (active) { draw_shadows(i, true); draw_tickets(i); }
    }
    if (!active) return;
    for (int i = 0; i < MAXR; i++) if (g_r[i].live) draw_roll(&g_r[i]);
}

static void enter(void) {}

const MwBooth mw_booth_skeeball = {
    "skeeball",
    { { 230, 60, 40, 255 }, { 250, 200, 50, 255 }, { 40, 36, 80, 255 }, { 30, 120, 150, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 150, 150 }, { 0, 120, -300 }, 50.0f }
};

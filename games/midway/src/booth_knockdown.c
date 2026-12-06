/* booth_knockdown.c - TIP 'EM OVER (the hinged knock-down rack).
 *
 * A black steel-framed rack with a yellow arched header (painted stars, bulbs) and a yellow star panel at its
 * foot stands in front of a red velvet curtain.  Three shelves hold four padded arch figures each, every one
 * ringed by a ruffle of fuzzy fringe and carrying a painted emblem (star, moon, bolt, heart, diamond, spiral).
 * A thrown ball tips a figure backwards about its bottom hinge: it falls, hits the back stop, bounces a few
 * degrees and stays down, showing its plain back.  Rounds (a cycle of five, colour sets alternate per cycle):
 *   0 twelve plain figures
 *   1 one shelf glides slowly left-right (two shelves, opposite ways, from the second cycle on)
 *   2 three weighted figures with gold fringe: the first hit only rocks them, the second tips them
 *   3 see-saw pairs: tipping one stands its tipped neighbour up again, once
 *   4 five big white rounded-square flaps in a 2-1-2 pattern on the starry board, each with a little robot,
 *     rocket, saucer or planet painted on it
 * All down: a lamp chase runs round the header, the prize, then the shelves rearrange and the figures stand
 * back up one after another with little clicks.  After 40 s without a hit the aim grows more generous.
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define NT        12                   /* targets */
#define NLEDGE    5
#define NFACE     12
#define NFLAPC    4

#define ZB        (-178.0f)            /* back plane of a standing figure = hinge line */
#define FT        6.0f                 /* figure thickness */
#define ZF        (ZB + FT)            /* front face of a standing figure */
#define FW        31.0f                /* arch figure width / height */
#define FH        38.0f
#define FLP       50.0f                /* flap size */
#define STOP_A    1.52f                /* rest angle of a tipped figure (rad) */
#define RZ_F      (-166.0f)            /* rack front / back */
#define RZ_B      (-228.0f)
#define RHW       108.0f               /* inner half width */
#define COLP      50.0f
#define BOARD_T   2.5f                 /* half thickness of a shelf board */
#define DY        (-12.0f)             /* the whole rack sits this much lower than its drawing board */

static const float SHELF_Y[3] = { 98.0f + DY, 144.0f + DY, 190.0f + DY };

enum { S_UP, S_DOWN, S_RISE };
enum { P_SETUP, P_PLAY, P_WIN };

typedef struct {
    bool     used, flap, weighted, appeared, pre_down;
    int      state, row, col, cell, hp, partner;
    float    bx, by, w, h;               /* hinge centre x, shelf top, size */
    float    x;                          /* current hinge x (slides) */
    float    ang, angv;                  /* tip angle, 0 = standing */
    float    wob, wobv;                  /* weighted rocking */
    float    rat;                        /* rattle of a figure that is already down */
    float    delay, pop, ph, cool;
    bool     fell;                       /* has touched the back stop since it started falling */
    PG_Color fringe;
} Tg;

typedef struct { float cx, cy, hw, tcx, tcy, thw; } Ledge;
typedef struct { PG_Vertex v[240]; uint16_t i[720]; int nv, ni; } MB;

typedef struct { uint8_t br, bg, bb, er, eg, eb, fr, fg, fb; int shape; } Face;

static Tg     g_t[NT];
static int    g_nt;
static Ledge  g_l[NLEDGE];
static MB     g_mb;

static PG_Mesh *g_body[NFACE], *g_flapm[NFLAPC], *g_fringe, *g_head, *g_curtain, *g_back, *g_board, *g_post, *g_baseb;
static PG_Mesh *g_side, *g_bulbbar, *g_crate;
static PG_Tex t_face[3], t_flap, t_back, t_head, t_base, t_curt, t_shelf;

static float g_clock, g_since, g_setup, g_win_hold, g_pt, g_chase, g_snd_cd, g_snd_cd2;
static float g_sa[3], g_sat[3], g_sph[3], g_sdir[3];
static bool  g_active, g_glow, g_flapmode;
static int   g_round, g_phase;
static PG_V3 g_last;

static const Face FACE[NFACE] = {
    { 205, 30, 40,   255, 214, 70,   40, 90, 230,   0 },    /* red, gold star, blue fringe */
    { 40, 90, 225,   250, 250, 255,  40, 190, 90,   1 },    /* blue, white moon, green */
    { 30, 160, 80,   255, 232, 60,   225, 50, 50,   2 },    /* green, yellow bolt, red */
    { 250, 205, 40,  215, 35, 50,    130, 60, 200,  3 },    /* yellow, red heart, purple */
    { 130, 60, 200,  250, 250, 255,  255, 210, 50,  4 },    /* purple, white diamond, yellow */
    { 235, 235, 240, 40, 90, 225,    235, 70, 130,  5 },    /* white, blue spiral, pink */
    { 245, 120, 30,  30, 40, 110,    30, 170, 190,  2 },    /* orange, navy bolt, teal */
    { 25, 160, 170,  255, 232, 60,   250, 130, 40,  5 },    /* teal, yellow spiral, orange */
    { 200, 40, 140,  250, 250, 255,  60, 210, 230,  0 },    /* magenta, white star, cyan */
    { 140, 200, 40,  110, 40, 160,   210, 60, 150,  3 },    /* lime, purple heart, magenta */
    { 30, 50, 150,   110, 230, 255,  255, 205, 45,  1 },    /* navy, cyan moon, yellow */
    { 190, 195, 205, 210, 30, 40,    30, 50, 150,   4 },    /* silver, red diamond, navy */
};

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
static float head_h(float x) { return 10.0f + 11.0f * cosf(clampf(x / 112.0f, -1, 1) * 1.5708f); }

/* ------------------------------------------------------------------ painter in centimetres */
typedef struct { PG_Image *im; int ox, oy; float cx, cy, sx, sy; } Pc;

static void pc_blend(PG_Image *im, int x, int y, uint32_t src, float cov)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || cov <= 0) return;
    uint32_t d = im->px[y * im->w + x];
    float a = cov * (float)(src >> 24) / 255.0f;
    float r = (float)((d >> 16) & 255) * (1 - a) + (float)((src >> 16) & 255) * a;
    float g = (float)((d >> 8) & 255) * (1 - a) + (float)((src >> 8) & 255) * a;
    float b = (float)(d & 255) * (1 - a) + (float)(src & 255) * a;
    im->px[y * im->w + x] = px3(r, g, b);
}

static void pc_poly(const Pc *p, const float *xy, int n, uint32_t argb)
{
    float px[128], py[128];
    if (n > 128 || n < 3) return;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) {
        px[i] = (float)p->ox + p->cx + xy[i * 2] * p->sx;
        py[i] = (float)p->oy + p->cy - xy[i * 2 + 1] * p->sy;
        x0 = fminf(x0, px[i]); x1 = fmaxf(x1, px[i]); y0 = fminf(y0, py[i]); y1 = fmaxf(y1, py[i]);
    }
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            int c = 0;
            for (int sy = 0; sy < 2; sy++)
                for (int sx = 0; sx < 2; sx++) {
                    float qx = (float)x + 0.25f + 0.5f * (float)sx, qy = (float)y + 0.25f + 0.5f * (float)sy;
                    bool in = false;
                    for (int i = 0, j = n - 1; i < n; j = i++)
                        if (((py[i] > qy) != (py[j] > qy)) && (qx < (px[j] - px[i]) * (qy - py[i]) / (py[j] - py[i]) + px[i])) in = !in;
                    c += in;
                }
            if (c) pc_blend(p->im, x, y, argb, (float)c * 0.25f);
        }
}

static void pc_rect(const Pc *p, float x0, float y0, float x1, float y1, uint32_t c)
{
    float q[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    pc_poly(p, q, 4, c);
}
static void pc_ell(const Pc *p, float cx, float cy, float rx, float ry, uint32_t c)
{
    float q[48];
    for (int i = 0; i < 24; i++) { float a = (float)i * PG_TAU / 24.0f; q[i * 2] = cx + rx * cosf(a); q[i * 2 + 1] = cy + ry * sinf(a); }
    pc_poly(p, q, 24, c);
}

/* ------------------------------------------------------------------ textures */
static float arch_d(float X, float Y)                  /* distance inside the arch outline, cm (negative outside) */
{
    const float hw = FW * 0.5f, yc = FH - hw;
    float d;
    if (Y <= yc) d = hw - fabsf(X);
    else d = hw - sqrtf(X * X + (Y - yc) * (Y - yc));
    return fminf(d, Y);
}
static float flap_d(float X, float Y)
{
    float qx = fabsf(X) - 15.0f, qy = fabsf(Y - 25.0f) - 15.0f;
    float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    return 10.0f - (sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0));
}

static void emblem(const Pc *p, int shape, float X0, float Y0, uint32_t col, uint32_t body)
{
    float q[128];
    int n = 0;
    float sh[2] = { 0.7f, -0.7f };
    for (int pass = 0; pass < 2; pass++) {
        float ox = pass == 0 ? X0 + sh[0] : X0, oy = pass == 0 ? Y0 + sh[1] : Y0;
        uint32_t c = pass == 0 ? PG_ARGB(110, 0, 0, 0) : col;
        n = 0;
        switch (shape) {
        case 0:                                         /* star */
            for (int i = 0; i < 10; i++) { float a = 1.5708f + (float)i * PG_TAU / 10.0f, r = (i & 1) ? 4.1f : 10.0f; q[n * 2] = ox + r * cosf(a); q[n * 2 + 1] = oy + r * sinf(a) - 0.6f; n++; }
            pc_poly(p, q, n, c);
            break;
        case 1:                                         /* crescent moon */
            pc_ell(p, ox, oy, 9.2f, 9.2f, c);
            if (pass == 1) pc_ell(p, ox + 4.6f, oy + 2.4f, 7.6f, 7.6f, body);
            break;
        case 2: {                                       /* lightning bolt */
            static const float b[12] = { 2.6f, 10.5f, -5.6f, -0.6f, -0.8f, -0.6f, -3.6f, -10.5f, 5.8f, 1.8f, 0.9f, 1.8f };
            for (int i = 0; i < 6; i++) { q[i * 2] = ox + b[i * 2]; q[i * 2 + 1] = oy + b[i * 2 + 1]; }
            pc_poly(p, q, 6, c);
            break; }
        case 3:                                         /* heart */
            for (int i = 0; i < 30; i++) {
                float t = (float)i * PG_TAU / 30.0f;
                q[i * 2] = ox + 0.56f * 16.0f * powf(sinf(t), 3.0f);
                q[i * 2 + 1] = oy + 0.56f * (13.0f * cosf(t) - 5.0f * cosf(2 * t) - 2.0f * cosf(3 * t) - cosf(4 * t)) + 0.8f;
            }
            pc_poly(p, q, 30, c);
            break;
        case 4: {                                       /* diamond with a facet */
            float d[8] = { ox, oy + 10.5f, ox + 7.8f, oy, ox, oy - 10.5f, ox - 7.8f, oy };
            pc_poly(p, d, 4, c);
            if (pass == 1) { float f[6] = { ox, oy + 10.5f, ox - 7.8f, oy, ox, oy - 1.0f }; pc_poly(p, f, 3, PG_ARGB(70, 255, 255, 255)); }
            break; }
        default: {                                      /* spiral band */
            const int m = 36;
            float px_[40], py_[40], nx_[40], ny_[40];
            for (int i = 0; i < m; i++) {
                float t = (float)i / (float)(m - 1), a = t * 2.5f * PG_TAU, r = 1.3f + 7.6f * t;
                px_[i] = ox + r * cosf(a); py_[i] = oy + r * sinf(a);
                float tx = -sinf(a) * r + 7.6f / (2.5f * PG_TAU) * cosf(a), ty = cosf(a) * r + 7.6f / (2.5f * PG_TAU) * sinf(a);
                float l = sqrtf(tx * tx + ty * ty) + 1e-4f;
                nx_[i] = -ty / l; ny_[i] = tx / l;
            }
            for (int i = 0; i + 1 < m; i++) {
                float s[8] = { px_[i] + nx_[i] * 1.25f, py_[i] + ny_[i] * 1.25f, px_[i + 1] + nx_[i + 1] * 1.25f, py_[i + 1] + ny_[i + 1] * 1.25f,
                               px_[i + 1] - nx_[i + 1] * 1.25f, py_[i + 1] - ny_[i + 1] * 1.25f, px_[i] - nx_[i] * 1.25f, py_[i] - ny_[i] * 1.25f };
                pc_poly(p, s, 4, c);
            }
            break; }
        }
    }
}

static void paint_arch_cell(PG_Image *im, int k, const Face *f)
{
    int ox = (k & 1) * 64, oy = (k >> 1) * 64;
    Pc p = { im, ox, oy, 32.0f, 64.0f, 64.0f / FW, 64.0f / FH };
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float X = (((float)x + 0.5f) / 64.0f - 0.5f) * FW, Y = (1.0f - ((float)y + 0.5f) / 64.0f) * FH;
            float d = arch_d(X, Y), v = ((float)y + 0.5f) / 64.0f;
            float kk = 0.90f + 0.16f * (1.0f - v) + 0.07f * (rn(x, y, 11) - 0.5f) + 0.04f * sinf((float)x * 1.7f) * sinf((float)y * 1.3f);
            if (d < 0) { im->px[(oy + y) * im->w + ox + x] = PG_ARGB(0, f->br, f->bg, f->bb); continue; }
            if (d < 1.0f) kk *= 0.74f;
            else if (d < 1.7f) kk *= 1.14f;
            float a = atan2f(Y - 20.0f, X) * 9.0f;
            if (d > 2.1f && d < 2.7f && ((int)floorf(a) & 1)) kk *= 0.72f;      /* stitching */
            im->px[(oy + y) * im->w + ox + x] = px3((float)f->br * kk, (float)f->bg * kk, (float)f->bb * kk);
        }
    uint32_t body = px3((float)f->br * 1.0f, (float)f->bg * 1.0f, (float)f->bb * 1.0f);
    emblem(&p, f->shape, 0.0f, 21.5f, PG_ARGB(255, f->er, f->eg, f->eb), body);
}

static void paint_flap_cell(PG_Image *im, int k)
{
    int ox = (k & 1) * 64, oy = (k >> 1) * 64;
    Pc p = { im, ox, oy, 32.0f, 64.0f, 64.0f / FLP, 64.0f / FLP };
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float X = (((float)x + 0.5f) / 64.0f - 0.5f) * FLP, Y = (1.0f - ((float)y + 0.5f) / 64.0f) * FLP;
            float d = flap_d(X, Y);
            float kk = 0.94f + 0.08f * (Y / FLP) + 0.04f * (rn(x, y, 23) - 0.5f);
            if (d < 0) { im->px[(oy + y) * im->w + ox + x] = PG_ARGB(0, 240, 244, 250); continue; }
            if (d < 1.2f) kk *= 0.72f;
            else if (d < 2.0f) kk *= 1.05f;
            im->px[(oy + y) * im->w + ox + x] = px3(244.0f * kk, 246.0f * kk, 250.0f * kk);
        }
    const uint32_t S = PG_ARGB(70, 0, 0, 0);
    switch (k) {
    case 0: {                                           /* robot */
        pc_rect(&p, -15.5f, 3.5f, -2.0f, 6.5f, S);
        pc_rect(&p, -9.0f, 5.0f, -3.0f, 12.5f, PG_ARGB(255, 30, 44, 100)); pc_rect(&p, 3.0f, 5.0f, 9.0f, 12.5f, PG_ARGB(255, 30, 44, 100));
        pc_rect(&p, -11.0f, 3.5f, -2.5f, 6.5f, PG_ARGB(255, 30, 44, 100)); pc_rect(&p, 2.5f, 3.5f, 11.0f, 6.5f, PG_ARGB(255, 30, 44, 100));
        pc_rect(&p, -17.5f, 14.0f, -11.5f, 28.0f, PG_ARGB(255, 60, 150, 210)); pc_rect(&p, 11.5f, 14.0f, 17.5f, 28.0f, PG_ARGB(255, 60, 150, 210));
        pc_rect(&p, -11.5f, 12.0f, 11.5f, 28.0f, PG_ARGB(255, 36, 100, 170));
        pc_rect(&p, -6.5f, 15.5f, 6.5f, 24.0f, PG_ARGB(255, 250, 150, 30));
        pc_ell(&p, -3.0f, 19.8f, 1.6f, 1.6f, PG_ARGB(255, 40, 40, 60)); pc_ell(&p, 3.0f, 19.8f, 1.6f, 1.6f, PG_ARGB(255, 40, 40, 60));
        pc_rect(&p, -2.5f, 28.0f, 2.5f, 30.5f, PG_ARGB(255, 120, 130, 150));
        pc_rect(&p, -10.0f, 30.0f, 10.0f, 44.0f, PG_ARGB(255, 30, 44, 100));
        pc_rect(&p, -7.5f, 34.5f, -2.0f, 40.0f, PG_ARGB(255, 90, 235, 250)); pc_rect(&p, 2.0f, 34.5f, 7.5f, 40.0f, PG_ARGB(255, 90, 235, 250));
        pc_rect(&p, -4.5f, 31.2f, 4.5f, 32.8f, PG_ARGB(255, 220, 225, 235));
        pc_rect(&p, -0.8f, 44.0f, 0.8f, 47.5f, PG_ARGB(255, 120, 130, 150)); pc_ell(&p, 0.0f, 48.2f, 2.2f, 2.2f, PG_ARGB(255, 250, 90, 40));
        break; }
    case 1: {                                           /* rocket */
        static const float b[] = { 0, 46, 4.5f, 40, 7.0f, 30, 7.4f, 14, -7.4f, 14, -7.0f, 30, -4.5f, 40 };
        static const float fl[] = { -7, 24, -15, 8, -7, 13 }, fr[] = { 7, 24, 15, 8, 7, 13 };
        static const float fire[] = { -4, 14, 0, 3, 4, 14 };
        pc_poly(&p, fire, 3, PG_ARGB(255, 255, 160, 30));
        pc_poly(&p, fl, 3, PG_ARGB(255, 30, 44, 100)); pc_poly(&p, fr, 3, PG_ARGB(255, 30, 44, 100));
        pc_poly(&p, b, 7, PG_ARGB(255, 214, 40, 48));
        pc_rect(&p, -7.3f, 17.0f, 7.3f, 20.0f, PG_ARGB(255, 245, 245, 250));
        pc_ell(&p, 0.0f, 30.0f, 4.4f, 4.4f, PG_ARGB(255, 245, 245, 250)); pc_ell(&p, 0.0f, 30.0f, 3.2f, 3.2f, PG_ARGB(255, 60, 170, 235));
        pc_ell(&p, -1.0f, 31.0f, 1.0f, 1.0f, PG_ARGB(200, 255, 255, 255));
        pc_rect(&p, -2.0f, 8.0f, 2.0f, 14.0f, PG_ARGB(255, 255, 215, 60));
        break; }
    case 2: {                                           /* flying saucer */
        pc_ell(&p, 0.0f, 28.0f, 8.0f, 7.5f, PG_ARGB(255, 70, 205, 235));
        pc_ell(&p, -2.5f, 31.0f, 2.4f, 2.0f, PG_ARGB(160, 255, 255, 255));
        pc_ell(&p, 0.8f, 22.5f, 18.5f, 5.4f, PG_ARGB(90, 0, 0, 0));
        pc_ell(&p, 0.0f, 23.5f, 18.5f, 5.6f, PG_ARGB(255, 110, 50, 170));
        pc_ell(&p, 0.0f, 22.0f, 18.5f, 3.2f, PG_ARGB(255, 80, 36, 130));
        for (int i = 0; i < 5; i++) pc_ell(&p, -11.0f + 5.5f * (float)i, 22.4f, 1.5f, 1.3f, PG_ARGB(255, 255, 225, 70));
        static const float beam[] = { -5, 17, 5, 17, 10, 3, -10, 3 };
        pc_poly(&p, beam, 4, PG_ARGB(70, 255, 230, 90));
        break; }
    default: {                                          /* ringed planet */
        pc_ell(&p, 0.0f, 25.0f, 12.5f, 12.5f, PG_ARGB(255, 245, 130, 30));
        pc_rect(&p, -11.0f, 21.0f, 11.0f, 23.4f, PG_ARGB(110, 190, 60, 20)); pc_rect(&p, -12.0f, 27.0f, 12.0f, 29.0f, PG_ARGB(110, 190, 60, 20));
        pc_ell(&p, -3.5f, 30.0f, 4.0f, 4.0f, PG_ARGB(80, 255, 230, 160));
        const int m = 28;
        for (int i = 0; i < m; i++) {
            float a0 = (float)i * PG_TAU / (float)m, a1 = (float)(i + 1) * PG_TAU / (float)m;
            if (sinf(a0) > 0.0f && sinf(a1) > 0.0f) continue;          /* back half is hidden behind the planet */
            float ca = cosf(-0.3f), sa = sinf(-0.3f);
            float x0 = 20.0f * cosf(a0), y0 = 5.0f * sinf(a0), x1 = 20.0f * cosf(a1), y1 = 5.0f * sinf(a1);
            float x0o = 23.0f * cosf(a0), y0o = 6.2f * sinf(a0), x1o = 23.0f * cosf(a1), y1o = 6.2f * sinf(a1);
            float s[8] = { x0 * ca - y0 * sa, 25.0f + x0 * sa + y0 * ca, x1 * ca - y1 * sa, 25.0f + x1 * sa + y1 * ca,
                           x1o * ca - y1o * sa, 25.0f + x1o * sa + y1o * ca, x0o * ca - y0o * sa, 25.0f + x0o * sa + y0o * ca };
            pc_poly(&p, s, 4, PG_ARGB(255, 70, 90, 190));
        }
        break; }
    }
}

static PG_Tex paint_faces(int atlas)
{
    PG_Image *im = pg_img_new(128, 128, 0x00000000u);
    for (int k = 0; k < 4; k++) paint_arch_cell(im, k, &FACE[atlas * 4 + k]);
    return finish(im);
}

static PG_Tex paint_flaps(void)
{
    PG_Image *im = pg_img_new(128, 128, 0x00000000u);
    for (int k = 0; k < 4; k++) paint_flap_cell(im, k);
    return finish(im);
}

static PG_Tex paint_back(void)               /* black board, a pool of light, white stars */
{
    const int W = 128, H = 96;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float dx = ((float)x - 63.5f) / 64.0f, dy = ((float)y - 40.0f) / 56.0f;
            float pool = 1.0f - clampf(dx * dx * 0.5f + dy * dy * 0.7f, 0, 1);
            float g = 0.92f + 0.16f * rn(x, y, 3);
            float k = (0.50f + 0.80f * pool) * g;
            im->px[y * W + x] = px3(26.0f * k, 26.0f * k, 34.0f * k);
        }
    for (int i = 0; i < 26; i++) {
        float cx = 6.0f + rn(i, 1, 51) * 116.0f, cy = 5.0f + rn(i, 2, 51) * 84.0f, r = 1.0f + 1.6f * rn(i, 3, 51);
        pg_img_star(im, cx, cy, r + 0.8f, (r + 0.8f) * 0.42f, 5, -1.5708f, PG_ARGB(255, 205, 205, 220));
    }
    pg_img_star(im, 8, 8, 6.0f, 2.6f, 5, -1.5708f, PG_ARGB(255, 250, 250, 255));
    pg_img_star(im, W - 9, 8, 6.0f, 2.6f, 5, -1.5708f, PG_ARGB(255, 250, 250, 255));
    pg_img_star(im, 8, H - 9, 6.0f, 2.6f, 5, -1.5708f, PG_ARGB(255, 250, 250, 255));
    pg_img_star(im, W - 9, H - 9, 6.0f, 2.6f, 5, -1.5708f, PG_ARGB(255, 250, 250, 255));
    pg_img_frame(im, 0, 0, W, H, 1, PG_ARGB(255, 90, 90, 104));
    return finish(im);
}

static PG_Tex paint_head(void)               /* yellow arch, black line work, red band of marquee dots, stars */
{
    const int W = 128, H = 48;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 0.86f + 0.20f * (1.0f - (float)y / (float)H) + 0.05f * rn(x, y, 5);
            im->px[y * W + x] = px3(252.0f * k, 204.0f * k, 36.0f * k);
        }
    pg_img_frame(im, 1, 1, W - 2, H - 2, 2, PG_ARGB(255, 36, 30, 30));
    pg_img_rect(im, 14, 17, W - 28, 15, PG_ARGB(255, 196, 30, 40));
    pg_img_frame(im, 14, 17, W - 28, 15, 1, PG_ARGB(255, 36, 30, 30));
    for (int i = 0; i < 9; i++) {
        float cx = 24.0f + 10.0f * (float)i;
        pg_img_disc(im, cx, 24.5f, 3.2f, PG_ARGB(255, 255, 238, 170));
        pg_img_ring(im, cx, 24.5f, 3.2f, 0.7f, PG_ARGB(255, 120, 40, 30));
    }
    for (int s = 0; s < 2; s++) {
        float cx = s ? W - 8.0f : 8.0f;
        pg_img_disc(im, cx, 24.5f, 5.2f, PG_ARGB(255, 36, 30, 30));
        pg_img_star(im, cx, 24.5f, 5.0f, 2.1f, 5, -1.5708f, PG_ARGB(255, 252, 232, 120));
    }
    for (int i = 0; i < 12; i++) {
        float cx = 10.0f + (float)i * 10.2f;
        pg_img_line(im, cx - 3.5f, 38.0f, cx + 3.5f, 38.0f, 0.9f, PG_ARGB(255, 36, 30, 30));
        pg_img_line(im, cx - 3.5f, 9.0f, cx + 3.5f, 9.0f, 0.9f, PG_ARGB(255, 36, 30, 30));
    }
    return finish(im);
}

static PG_Tex paint_base(void)               /* yellow star panel, black outlines */
{
    const int W = 128, H = 32;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 0.88f + 0.16f * (1.0f - (float)y / (float)H) + 0.05f * rn(x, y, 9);
            im->px[y * W + x] = px3(252.0f * k, 204.0f * k, 36.0f * k);
        }
    pg_img_frame(im, 0, 0, W, H, 1, PG_ARGB(255, 36, 30, 30));
    for (int i = 0; i < 9; i++) {
        float cx = 9.0f + 13.0f * (float)i, cy = 11.0f + (float)((i * 7) % 4) * 1.6f;
        pg_img_star(im, cx, cy, 4.9f, 2.0f, 5, -1.5708f + 0.1f * (float)(i & 3), PG_ARGB(255, 36, 30, 30));
        pg_img_star(im, cx, cy, 3.6f, 1.5f, 5, -1.5708f + 0.1f * (float)(i & 3), PG_ARGB(255, 252, 238, 150));
    }
    pg_img_ring(im, 64.0f, 52.0f, 44.0f, 0.9f, PG_ARGB(255, 36, 30, 30));
    pg_img_ring(im, 64.0f, 56.0f, 44.0f, 0.9f, PG_ARGB(255, 36, 30, 30));
    return finish(im);
}

static PG_Tex paint_curtain(void)            /* red velvet, 6 pleats */
{
    const int W = 64, H = 32;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float u = (float)x / (float)W;
            float fold = 0.5f + 0.5f * cosf(u * PG_TAU * 6.0f);
            float k = 0.42f + 0.78f * fold * fold + 0.10f * rn(x, y, 61) + 0.10f * (1.0f - (float)y / (float)H);
            im->px[y * W + x] = px3(182.0f * k, 22.0f * k, 44.0f * k);
        }
    return finish(im);
}

static PG_Tex paint_shelf(void)              /* black enamel, white edge line, small white arcs */
{
    const int W = 64, H = 32;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = 0.9f + 0.2f * rn(x, y, 71);
            im->px[y * W + x] = px3(34.0f * k, 34.0f * k, 40.0f * k);
        }
    pg_img_rect(im, 0, 0, W, 3, PG_ARGB(255, 226, 226, 234));
    pg_img_rect(im, 0, H - 2, W, 2, PG_ARGB(255, 120, 120, 132));
    for (int i = 0; i < 4; i++) pg_img_ring(im, 8.0f + 16.0f * (float)i, 26.0f, 6.0f, 0.8f, PG_ARGB(255, 214, 214, 224));
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static int mbv(MB *m, PG_V3 p, PG_V3 n, float u, float v, PG_Color c)
{
    PG_Vertex *q = &m->v[m->nv];
    q->x = p.x; q->y = p.y; q->z = p.z; q->nx = n.x; q->ny = n.y; q->nz = n.z; q->u = u; q->v = v; q->c = c;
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

/* outline of a shape, counter-clockwise seen from the front; origin at the middle of the bottom edge */
static int outline(bool flap, float *ox, float *oy, float *nx, float *ny, float *w, float *h)
{
    int n = 0;
    if (!flap) {
        const float hw = FW * 0.5f, yc = FH - hw;
        *w = FW; *h = FH;
        ox[n] = hw; oy[n] = 0; nx[n] = 1; ny[n] = 0; n++;
        for (int k = 0; k <= 8; k++) {
            float a = (float)k * PG_PI / 8.0f;
            ox[n] = hw * cosf(a); oy[n] = yc + hw * sinf(a); nx[n] = cosf(a); ny[n] = sinf(a); n++;
        }
        ox[n] = -hw; oy[n] = 0; nx[n] = -1; ny[n] = 0; n++;
    } else {
        *w = FLP; *h = FLP;
        static const float cxs[4] = { 15, 15, -15, -15 }, cys[4] = { 10, 40, 40, 10 };
        for (int c = 0; c < 4; c++)
            for (int k = 0; k < 4; k++) {
                float a = ((float)c * 90.0f - 90.0f + (float)k * 30.0f) * PG_PI / 180.0f;
                ox[n] = cxs[c] + 10.0f * cosf(a); oy[n] = cys[c] + 10.0f * sinf(a); nx[n] = cosf(a); ny[n] = sinf(a); n++;
            }
    }
    return n;
}

static PG_Mesh *make_body(bool flap, int cell)           /* a padded plate, hinge at the origin, front at +z */
{
    float ox[24], oy[24], nx[24], ny[24], w, h;
    int n = outline(flap, ox, oy, nx, ny, &w, &h);
    MB *m = &g_mb; m->nv = m->ni = 0;
    const float bv = 1.6f, cyc = h * 0.5f;
    float cu = (float)(cell & 1) * 0.5f, cv = (float)((cell >> 1) & 1) * 0.5f;
    float ins = 0.5f / 128.0f;
#define UVX(x_) (cu + ins + (0.5f - 2 * ins) * (((x_) + w * 0.5f) / w))
#define UVY(y_) (cv + ins + (0.5f - 2 * ins) * (1.0f - (y_) / h))
    PG_Color wh = pg_rgb(255, 255, 255), dk = pg_rgb(96, 96, 104);
    int ctr = mbv(m, pg_v3(0, cyc, FT), pg_v3(0, 0, 1), UVX(0.0f), UVY(cyc), wh);
    int bctr = mbv(m, pg_v3(0, cyc, 0), pg_v3(0, 0, -1), UVX(0.0f), UVY(cyc), dk);
    int A[24], B[24], Cc[24], D[24], E[24];
    float sx = (w * 0.5f - bv) / (w * 0.5f), sy = (h * 0.5f - bv) / (h * 0.5f);
    for (int i = 0; i < n; i++) {
        float ix = ox[i] * sx, iy = cyc + (oy[i] - cyc) * sy;
        A[i] = mbv(m, pg_v3(ix, iy, FT), pg_v3_norm(pg_v3(nx[i] * 0.25f, ny[i] * 0.25f, 1.0f)), UVX(ix), UVY(iy), wh);
        B[i] = mbv(m, pg_v3(ox[i], oy[i], FT - bv), pg_v3_norm(pg_v3(nx[i], ny[i], 0.7f)), UVX(ox[i]), UVY(oy[i]), wh);
        Cc[i] = mbv(m, pg_v3(ox[i], oy[i], FT - bv), pg_v3(nx[i], ny[i], 0), UVX(ox[i]), UVY(oy[i]), pg_rgb(200, 200, 208));
        D[i] = mbv(m, pg_v3(ox[i], oy[i], 0), pg_v3(nx[i], ny[i], 0), UVX(ox[i]), UVY(oy[i]), pg_rgb(150, 150, 158));
        E[i] = mbv(m, pg_v3(ox[i], oy[i], 0), pg_v3(0, 0, -1), UVX(ox[i]), UVY(oy[i]), dk);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        mbt(m, ctr, A[i], A[j]);
        mbt(m, A[i], B[i], B[j]); mbt(m, A[i], B[j], A[j]);
        mbt(m, Cc[i], D[i], D[j]); mbt(m, Cc[i], D[j], Cc[j]);
        mbt(m, bctr, E[i], E[j]);
    }
#undef UVX
#undef UVY
    return mbf(m);
}

/* the ruffle: two layers of triangular tufts round the open edge of an arch figure */
static void arch_path(float s, float L, float *x, float *y, float *nx, float *ny)
{
    const float hw = FW * 0.5f, yc = FH - hw, y0 = 3.0f, side = yc - y0, arc = PG_PI * hw;
    (void)L;
    if (s < side) { *x = -hw; *y = y0 + s; *nx = -1; *ny = 0; }
    else if (s < side + arc) {
        float a = PG_PI - (s - side) / hw;
        *x = hw * cosf(a); *y = yc + hw * sinf(a); *nx = cosf(a); *ny = sinf(a);
    } else { *x = hw; *y = yc - (s - side - arc); *nx = 1; *ny = 0; }
}

static PG_Mesh *make_fringe(void)
{
    MB *m = &g_mb; m->nv = m->ni = 0;
    const float hw = FW * 0.5f, yc = FH - hw, side = yc - 3.0f, L = 2.0f * side + PG_PI * hw;
    const int NTUFT = 22;
    for (int layer = 0; layer < 2; layer++) {
        float z = layer ? 1.0f : 2.4f, len = layer ? 3.3f : 4.4f;
        float dark = layer ? 0.55f : 0.72f;
        for (int i = 0; i < NTUFT; i++) {
            float s0 = L * ((float)i + (layer ? 0.5f : 0.0f)) / (float)NTUFT, s1 = L * ((float)i + 1.0f + (layer ? 0.5f : 0.0f)) / (float)NTUFT;
            if (s1 > L) s1 = L;
            if (s0 >= L) continue;
            float sm = 0.5f * (s0 + s1), x0, y0, n0x, n0y, x1, y1, n1x, n1y, xm, ym, nmx, nmy;
            arch_path(s0, L, &x0, &y0, &n0x, &n0y); arch_path(s1, L, &x1, &y1, &n1x, &n1y); arch_path(sm, L, &xm, &ym, &nmx, &nmy);
            PG_Color cb = pg_rgb((uint8_t)(255 * dark), (uint8_t)(255 * dark), (uint8_t)(255 * dark)), ca = pg_rgb(255, 255, 255);
            PG_V3 nz = pg_v3(0, 0, 1);
            int a = mbv(m, pg_v3(x0 - n0x * 1.2f, y0 - n0y * 1.2f, z), nz, 0.0f, 0.0f, cb);
            int b = mbv(m, pg_v3(x1 - n1x * 1.2f, y1 - n1y * 1.2f, z), nz, 1.0f, 0.0f, cb);
            int c = mbv(m, pg_v3(xm + nmx * len, ym + nmy * len, z + 0.2f), nz, 0.5f, 1.0f, ca);
            mbt(m, a, b, c);
        }
    }
    return mbf(m);
}

static PG_Mesh *make_header(void)                  /* the arched header, origin at its lower edge */
{
    const int n = 14;
    MB *m = &g_mb; m->nv = m->ni = 0;
    int bot[n + 1], top[n + 1];
    PG_Color wh = pg_rgb(255, 255, 255);
    for (int i = 0; i <= n; i++) {
        float x = -112.0f + 224.0f * (float)i / (float)n, u = (float)i / (float)n;
        bot[i] = mbv(m, pg_v3(x, 0, 0), pg_v3(0, 0, 1), u, 1.0f, wh);
        top[i] = mbv(m, pg_v3(x, head_h(x), 0), pg_v3(0, 0, 1), u, 0.0f, wh);
    }
    for (int i = 0; i < n; i++) { mbt(m, bot[i], bot[i + 1], top[i + 1]); mbt(m, bot[i], top[i + 1], top[i]); }
    return mbf(m);
}

static PG_Mesh *make_curtain(float hw, float hh, int nx, int ny)      /* pleated, faces +z, centred */
{
    MB *m = &g_mb; m->nv = m->ni = 0;
    int id[(24 + 1) * (2 + 1)];
    const float amp = 7.0f;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            float u = (float)i / (float)nx, ph = u * PG_TAU * 6.0f;
            float dz = amp * sinf(ph), dd = amp * PG_TAU * 6.0f / (2.0f * hw) * cosf(ph);
            PG_V3 nn = pg_v3_norm(pg_v3(-dd, 0.0f, 1.0f));
            id[j * (nx + 1) + i] = mbv(m, pg_v3(-hw + 2 * hw * u, hh - 2 * hh * (float)j / (float)ny, dz), nn, u, (float)j / (float)ny, pg_rgb(255, 255, 255));
        }
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            int a = id[j * (nx + 1) + i], b = a + 1, c = id[(j + 1) * (nx + 1) + i], d = c + 1;
            mbt(m, a, c, d); mbt(m, a, d, b);
        }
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

/* ------------------------------------------------------------------ rounds */
static float col_x(int c) { return ((float)c - 1.5f) * COLP; }

static void set_ledges(int type)
{
    static const float NORM[NLEDGE][3] = { { 0, 98 + DY, 106 }, { 0, 144 + DY, 106 }, { 0, 190 + DY, 106 }, { 68, 98 + DY, 0 }, { 68, 190 + DY, 0 } };
    static const float FLAP[NLEDGE][3] = { { -68, 98 + DY, 27 }, { 0, 135 + DY, 27 }, { -68, 172 + DY, 27 }, { 68, 98 + DY, 27 }, { 68, 172 + DY, 27 } };
    for (int i = 0; i < NLEDGE; i++) {
        const float *s = type == 4 ? FLAP[i] : NORM[i];
        g_l[i].tcx = s[0]; g_l[i].tcy = s[1]; g_l[i].thw = s[2];
    }
}

static void add_target(bool flap, int row, int col, float bx, float by, int cell, float delay, int mode)   /* 0 standing now, 1 lying, stands up after `delay`, 2 not there until `delay` */
{
    if (g_nt >= NT) return;
    Tg *t = &g_t[g_nt++];
    memset(t, 0, sizeof *t);
    t->used = true; t->flap = flap; t->row = row; t->col = col; t->cell = cell; t->hp = 1; t->partner = -1;
    t->bx = bx; t->by = by; t->x = bx;
    t->w = flap ? FLP : FW; t->h = flap ? FLP : FH;
    t->ph = (float)(hsh(row, col, 13) & 1023) * 0.00614f;
    t->delay = delay; t->appeared = mode != 2;
    t->pop = mode != 2 ? 1.0f : 0.0f;
    t->state = mode == 0 ? S_UP : S_RISE;
    t->ang = mode == 0 ? 0.0f : STOP_A;
    t->fringe = flap ? C(255, 255, 255) : C(FACE[cell].fr, FACE[cell].fg, FACE[cell].fb);
}

static void start_round(int round, bool instant)
{
    int type = round % 5, cyc = round / 5, set = (cyc & 1) ? 6 : 0;
    bool prev_flap = g_flapmode;
    int mode = instant ? 0 : (prev_flap == (type == 4) ? 1 : 2);
    g_nt = 0; memset(g_t, 0, sizeof g_t);
    g_flapmode = type == 4;
    set_ledges(type);
    if (instant) for (int i = 0; i < NLEDGE; i++) { g_l[i].cx = g_l[i].tcx; g_l[i].cy = g_l[i].tcy; g_l[i].hw = g_l[i].thw; }
    for (int r = 0; r < 3; r++) { g_sat[r] = 0; g_sdir[r] = (r & 1) ? -1.0f : 1.0f; }
    if (type == 1) {
        int row = (1 + cyc) % 3;
        g_sat[row] = 12.0f; g_sdir[row] = 1.0f;
        if (cyc > 0) { g_sat[(row + 1) % 3] = 12.0f; g_sdir[(row + 1) % 3] = -1.0f; }
    }
    float wait = instant ? -1.0f : (mode == 1 ? 0.45f : 0.95f);
    float maxd = 0;
    if (type == 4) {
        static const int order[5] = { 3, 0, 1, 4, 2 };            /* bottom pair, middle, top pair */
        for (int k = 0; k < 5; k++) {
            int i = order[k];
            float d = wait + 0.16f * (float)k;
            add_target(true, i, 0, g_l[i].tcx, g_l[i].tcy, (i + round) & 3, d, mode);
            maxd = fmaxf(maxd, d);
        }
    } else {
        int wt[3] = { -1, -1, -1 };
        if (type == 2) {
            for (int n = 0; n < 3;) {
                int s = pg_rand_int(0, 11), dup = 0;
                for (int q = 0; q < n; q++) dup |= wt[q] == s;
                if (!dup) wt[n++] = s;
            }
        }
        int seq = 0;
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++) {
                int cell = set + ((c + r * 2 + round) % 6);
                float d = wait + 0.075f * (float)seq++;
                add_target(false, r, c, col_x(c), SHELF_Y[r], cell, d, mode);
                Tg *t = &g_t[g_nt - 1];
                maxd = fmaxf(maxd, d);
                for (int q = 0; q < 3; q++)
                    if (wt[q] == r * 4 + c) { t->weighted = true; t->hp = 2; t->fringe = C(255, 205, 50); }
            }
        if (type == 3) {
            for (int r = 0; r < 3; r++) {
                int c0 = ((r + cyc) & 1) ? 2 : 0, a = c0 + pg_rand_int(0, 1), b = c0 + 1 - (a - c0);
                int ia = r * 4 + a, ib = r * 4 + b;
                g_t[ia].partner = ib; g_t[ib].partner = ia; g_t[ib].pre_down = true;
                if (mode != 2) { g_t[ib].state = S_DOWN; g_t[ib].ang = STOP_A; g_t[ib].fell = true; }
            }
        }
    }
    g_setup = maxd + 1.2f;
    g_phase = instant ? P_PLAY : P_SETUP;
    g_pt = 0; g_since = 0; g_win_hold = 0; g_glow = false;
}

/* ------------------------------------------------------------------ init */
static void init(void)
{
    for (int i = 0; i < NFACE; i++) g_body[i] = make_body(false, i & 3);
    for (int i = 0; i < NFLAPC; i++) g_flapm[i] = make_body(true, i);
    g_fringe = make_fringe();
    g_head = make_header();
    g_curtain = make_curtain(160.0f, 135.0f, 24, 2);
    g_back = make_grid(112.0f, 92.0f, 6, 4);
    g_board = pg_mesh_box(1.0f, BOARD_T, 30.0f);
    g_post = pg_mesh_box(1.0f, 1.0f, 1.0f);
    g_baseb = pg_mesh_box(112.0f, 13.0f, 4.0f);
    g_side = pg_mesh_box(2.2f, 76.0f, 31.0f);
    g_bulbbar = pg_mesh_box(112.0f, 4.0f, 4.0f);
    g_crate = pg_mesh_bevel_box(15.0f, 9.0f, 12.0f, 1.2f);
    for (int a = 0; a < 3; a++) t_face[a] = paint_faces(a);
    t_flap = paint_flaps();
    t_back = paint_back(); t_head = paint_head(); t_base = paint_base(); t_curt = paint_curtain(); t_shelf = paint_shelf();
    g_clock = 0; g_round = 0; g_active = false; g_snd_cd = 0; g_snd_cd2 = 0; g_chase = 99.0f;
    g_last = pg_v3(0, 150, ZF);
    for (int i = 0; i < 3; i++) { g_sa[i] = 0; g_sph[i] = (float)i * 1.9f; }
    start_round(g_round, true);
}

static void shutdown(void)
{
    for (int i = 0; i < NFACE; i++) { if (g_body[i]) pg_mesh_free(g_body[i]); g_body[i] = NULL; }
    for (int i = 0; i < NFLAPC; i++) { if (g_flapm[i]) pg_mesh_free(g_flapm[i]); g_flapm[i] = NULL; }
    PG_Mesh **all[] = { &g_fringe, &g_head, &g_curtain, &g_back, &g_board, &g_post, &g_baseb, &g_side, &g_bulbbar, &g_crate };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ simulation */
static bool standing(const Tg *t) { return t->used && t->appeared && (t->state == S_UP || (t->state == S_RISE && t->delay <= 0 && t->ang < 0.45f)); }
static bool lying(const Tg *t) { return t->used && t->appeared && !standing(t); }

static float slide_off(int row, float dtime) { return g_sa[row] * g_sdir[row] * sinf((g_clock + dtime) * 0.85f + g_sph[row]); }

static void snd_hit(float speed, bool tin)
{
    if (!g_active || g_snd_cd > 0) return;
    g_snd_cd = 0.05f;
    mw_snd_knock_wood(speed);
    if (tin) mw_snd_knock_tin(speed * 0.55f);
}

static void tip(Tg *t, float speed, int idx)
{
    t->state = S_DOWN; t->ang = fmaxf(t->ang, 0.02f);
    t->angv = clampf(speed * 0.0075f, 3.0f, 6.5f);
    t->fell = false; t->rat = 0;
    g_since = 0;
    PG_V3 c = pg_v3(t->x, t->by + t->h * 0.55f, ZF + 2.0f);
    g_last = c;
    if (g_active) {
        PG_Color fz = pg_color_lerp(t->fringe, pg_rgb(255, 255, 255), 0.35f);
        mw_fx_puff(c, 26.0f, fz);
        mw_fx_puff(pg_v3(c.x + 3.0f, c.y - 6.0f, ZF + 6.0f), 18.0f, pg_color_lerp(fz, pg_rgb(255, 255, 255), 0.4f));
        mw_cheer(c);
        snd_hit(speed, true);
    }
    if (t->partner >= 0) {                                    /* the see-saw: the neighbour stands up again, once */
        Tg *o = &g_t[t->partner];
        if (o->used && o->state == S_DOWN && !o->weighted) {
            o->state = S_RISE; o->delay = 0.22f; o->angv = -0.5f; o->partner = -1; o->pre_down = false;
        }
        t->partner = -1;
    }
    (void)idx;
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (g_snd_cd > 0) g_snd_cd -= dt;
    if (g_snd_cd2 > 0) g_snd_cd2 -= dt;
    g_chase += dt;

    for (int i = 0; i < 3; i++) g_sa[i] += (g_sat[i] - g_sa[i]) * (1.0f - expf(-1.8f * dt));
    for (int i = 0; i < NLEDGE; i++) {
        Ledge *l = &g_l[i];
        float k = 1.0f - expf(-6.0f * dt);
        if (l->thw > 0.5f || l->hw > 0.5f) { l->cx += (l->tcx - l->cx) * k; l->cy += (l->tcy - l->cy) * k; }
        else { l->cx = l->tcx; l->cy = l->tcy; }
        l->hw += (l->thw - l->hw) * k;
        if (fabsf(l->hw - l->thw) < 0.05f) l->hw = l->thw;
    }

    int alive = 0;
    for (int i = 0; i < g_nt; i++) {
        Tg *t = &g_t[i];
        if (!t->used) continue;
        if (t->cool > 0) t->cool -= dt;
        t->x = t->bx + (t->flap ? 0.0f : slide_off(t->row, 0.0f));
        if (!t->appeared) {
            t->delay -= dt;
            if (t->delay <= 0) {
                t->appeared = true; t->pop = 0;
                if (t->pre_down) { t->state = S_DOWN; t->ang = STOP_A; t->angv = 0; t->fell = true; }
                else { t->state = S_RISE; t->delay = 0; t->angv = -0.8f; if (g_active && g_snd_cd2 <= 0) { pg_tone(PG_WAVE_SINE, 900.0f, 600.0f, 35.0f, 0.07f); g_snd_cd2 = 0.06f; } }
            }
            continue;
        }
        if (t->pop < 1.0f) t->pop = fminf(1.0f, t->pop + dt * 4.5f);
        t->wobv += (-130.0f * t->wob - 3.0f * t->wobv) * dt; t->wob += t->wobv * dt;
        if (t->rat > 0) t->rat = fmaxf(0, t->rat - dt * 2.5f);
        switch (t->state) {
        case S_UP: break;
        case S_RISE:
            if (t->delay > 0) {
                t->delay -= dt;
                if (t->delay <= 0) { t->angv = -0.8f; if (g_active && g_snd_cd2 <= 0) { pg_tone(PG_WAVE_SINE, 900.0f, 600.0f, 35.0f, 0.07f); g_snd_cd2 = 0.06f; } }
                break;
            }
            t->angv += (-90.0f * t->ang - 13.5f * t->angv) * dt; t->ang += t->angv * dt;
            if (fabsf(t->ang) < 0.003f && fabsf(t->angv) < 0.03f) { t->ang = 0; t->angv = 0; t->state = S_UP; }
            break;
        case S_DOWN:
            t->angv += 15.0f * sinf(fmaxf(t->ang, 0.12f)) * dt;
            t->angv -= t->angv * 0.3f * dt;
            t->ang += t->angv * dt;
            if (t->ang >= STOP_A) {
                t->ang = STOP_A;
                if (t->angv > 1.2f) {
                    if (!t->fell && g_active && g_snd_cd <= 0) { mw_snd_knock_tin(t->angv * 60.0f); g_snd_cd = 0.04f; }
                    t->angv = -t->angv * 0.27f;
                } else t->angv = 0;
                t->fell = true;
            }
            break;
        }
        if (standing(t) || t->state == S_RISE) alive++;
    }

    if (!active) return;
    switch (g_phase) {
    case P_SETUP:
        g_pt += dt;
        if (g_pt > g_setup) { g_phase = P_PLAY; g_since = 0; }
        break;
    case P_PLAY: {
        g_since += dt;
        int up = 0;
        for (int i = 0; i < g_nt; i++) if (g_t[i].used && g_t[i].state != S_DOWN) up++;
        g_glow = g_since > 40.0f && up > 0;
        if (up == 0 && g_nt > 0 && alive == 0) {
            g_phase = P_WIN; g_win_hold = 0; g_glow = false; g_chase = 0;
            mw_prize(pg_v3(0, 156.0f, ZF));
        }
        break; }
    case P_WIN:
        g_win_hold += dt;
        if (g_win_hold > 1.2f && (!mw_prize_busy() || g_win_hold > 8.0f)) { g_round++; start_round(g_round, false); }
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ ball collision and aiming */
static void box_of(const Tg *t, PG_V3 *lo, PG_V3 *hi)
{
    float hw = t->w * 0.5f * 0.92f;
    if (standing(t)) {
        *lo = pg_v3(t->x - hw, t->by + 0.5f, ZB);
        *hi = pg_v3(t->x + hw, t->by + t->h * 0.97f, ZB + FT);
    } else {
        *lo = pg_v3(t->x - hw, t->by, ZB - t->h * 0.97f);
        *hi = pg_v3(t->x + hw, t->by + FT + 0.8f, ZB + 1.0f);
    }
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    if (!g_active) return;
    bool hit_now = false;
    /* figures and flaps */
    if (b->p.z < RZ_F + 12.0f && b->p.z > RZ_B + 8.0f && b->p.y > 60.0f && b->p.y < 250.0f) {
        for (int i = 0; i < g_nt; i++) {
            Tg *t = &g_t[i];
            if (!t->used || !t->appeared || t->pop < 0.6f) continue;
            PG_V3 lo, hi, imp;
            bool st = standing(t);
            box_of(t, &lo, &hi);
            if (!mw_ball_vs_box(b, lo, hi, 0.25f, &imp)) continue;
            float sp = pg_v3_len(imp);
            hit_now = true;
            if (t->cool > 0) continue;
            t->cool = 0.18f;
            if (!st) {                                   /* already down: it just rattles */
                t->rat = 1.0f;
                if (sp > 60.0f) snd_hit(sp * 0.5f, false);
            } else if (t->weighted && t->hp > 1) {       /* the weighted ones only rock the first time */
                t->hp--;
                t->wobv += 2.6f + sp * 0.003f;
                g_since = 0;
                if (g_active) {
                    mw_fx_puff(pg_v3(t->x, t->by + t->h * 0.6f, ZF + 2.0f), 16.0f, C(255, 214, 90));
                    mw_fx_stars(pg_v3(t->x, t->by + t->h * 0.6f, ZF + 4.0f), 3, C(255, 220, 100));
                    mw_snd_soft(sp);
                    snd_hit(sp * 0.35f, true);
                }
            } else tip(t, sp, i);
        }
    }
    /* the frame: shelf boards, posts, bars, panels */
    static const PG_V3 FLO[] = { { -112, 50, -232 }, { -116, 50, -232 }, { 109, 50, -232 }, { -112, 70 + DY, -204 }, { -114.5f, 0, -170 }, { 108.5f, 0, -170 }, { -112, 232 + DY, -232 } };
    static const PG_V3 FHI[] = { { 112, 250, -226 }, { -109, 250, -166 }, { 116, 250, -166 }, { 112, 96 + DY, -163 }, { -108.5f, 240 + DY, -163 }, { 114.5f, 240 + DY, -163 }, { 112, 242 + DY, -164 } };
    for (size_t k = 0; k < sizeof FLO / sizeof FLO[0]; k++) {
        PG_V3 imp;
        if (mw_ball_vs_box(b, FLO[k], FHI[k], 0.3f, &imp)) {
            float sp = pg_v3_len(imp);
            if (sp > 70.0f && g_snd_cd <= 0) {
                g_snd_cd = 0.06f;
                if (k >= 3 && k != 3) mw_snd_knock_tin(sp * 0.7f); else mw_snd_knock_wood(sp * 0.5f);
            }
        }
    }
    for (int i = 0; i < NLEDGE; i++) {
        const Ledge *l = &g_l[i];
        if (l->hw < 3.0f) continue;
        PG_V3 lo = pg_v3(l->cx - l->hw, l->cy - 8.0f, RZ_B + 2.0f), hi = pg_v3(l->cx + l->hw, l->cy, RZ_F), imp;
        if (mw_ball_vs_box(b, lo, hi, 0.28f, &imp)) {
            float sp = pg_v3_len(imp);
            if (sp > 70.0f && g_snd_cd <= 0) { g_snd_cd = 0.06f; mw_snd_knock_tin(sp * 0.6f); }
        }
    }
    (void)hit_now;
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.05f) return false;
    float t0 = (ZF + 0.5f - ro.z) / rd.z;
    if (t0 < 20.0f) return false;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t0));
    float capt = g_glow ? 2.0f : 1.4f;
    int best = -1;
    float bs = 1e30f, bdx = 0, bdy = 0, bx = 0;
    for (int i = 0; i < g_nt; i++) {
        const Tg *t = &g_t[i];
        if (!standing(t) || t->pop < 0.9f) continue;
        float px = t->bx + (t->flap ? 0.0f : slide_off(t->row, 0.3f));
        float hw = t->w * 0.5f, hh = t->h * 0.5f;
        float dx = q.x - px, dy = q.y - (t->by + hh);
        float dist = sqrtf((dx / hw) * (dx / hw) + (dy / hh) * (dy / hh));
        if (dist > capt) continue;
        if (dist < bs) { bs = dist; best = i; bdx = dx; bdy = dy; bx = px; }
    }
    if (best < 0) return false;
    const Tg *t = &g_t[best];
    float hw = t->w * 0.5f, hh = t->h * 0.5f;
    bdx = clampf(bdx, -0.55f * hw, 0.55f * hw);
    bdy = clampf(bdy, -0.30f * hh, 0.50f * hh);
    *hit = pg_v3(bx + bdx, t->by + hh + bdy, ZF + 0.5f);
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < g_nt; i++) {
        const Tg *t = &g_t[i];
        if (!standing(t) || t->pop < 0.9f) continue;
        float dd = t->x * t->x * 0.3f + (t->by + t->h * 0.5f - 150.0f) * (t->by + t->h * 0.5f - 150.0f);
        if (dd < bd) { bd = dd; best = i; }
    }
    if (best < 0) return pg_v3(0, 150, ZF + 2.0f);
    return pg_v3(g_t[best].x, g_t[best].by + g_t[best].h * 0.5f, ZF + 2.0f);
}

/* ------------------------------------------------------------------ drawing */
static void draw_target(const Tg *t, bool glow)
{
    if (!t->used || !t->appeared) return;
    float sc = sstep(0, 1, t->pop);
    if (sc < 0.02f) return;
    float a = t->ang;
    if (t->state == S_UP) a += 0.03f * sinf(g_clock * 1.3f + t->ph);
    a += t->wob * 0.55f;
    if (t->state == S_DOWN || t->state == S_RISE) a -= 0.08f * t->rat * fabsf(sinf(g_clock * 38.0f));
    PG_M4 m = m_mul3(m_t(t->x, t->by, ZB), pg_m4_rot_x(-a), pg_m4_scale(sc, sc, sc));
    PG_Color tint = pg_rgb(255, 255, 255);
    if (glow && standing(t)) {
        float k = 0.5f + 0.5f * sinf(g_clock * 2.2f);
        tint = pg_color_lerp(tint, pg_rgb(255, 240, 200), 0.3f * k);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(t->x, t->by + t->h * 0.5f, ZB - 4.0f), t->w * 1.8f, t->h * 1.7f, 0, pg_rgba(255, 200, 100, (uint8_t)(70 + 90 * k)), PG3D_ADDITIVE);
    }
    if (t->flap) {
        mw_mesh(g_flapm[t->cell & 3], t_flap, &m, tint, 0);
    } else {
        mw_mesh(g_fringe, mw_tex(MW_TEX_FELT), &m, t->fringe, PG3D_TWOSIDED);
        mw_mesh(g_body[t->cell], t_face[t->cell >> 2], &m, tint, 0);
        if (t->weighted) {
            for (int k = 0; k < 2; k++) {
                float ph = g_clock * 2.0f + (float)k * 3.1f + t->ph, al = 0.35f + 0.65f * (0.5f + 0.5f * sinf(ph));
                PG_V3 p = pg_m4_apply(&m, pg_v3(k ? 9.0f : -9.0f, k ? 12.0f : 31.0f, FT + 1.5f));
                mw_sprite(pg3d_builtin(PG3D_TEX_STAR), p, 6.0f * al + 2.0f, 6.0f * al + 2.0f, g_clock * 0.4f + (float)k, pg_rgba(255, 240, 170, (uint8_t)(220 * al)), PG3D_ADDITIVE);
            }
        }
    }
}

static void draw_rack(bool active)
{
    PG_M4 m;
    PG_Tex paint = mw_tex(MW_TEX_PAINT), metal = mw_tex(MW_TEX_METAL);
    /* red velvet curtain, then the board inside the rack */
    m = m_t(0, 134.0f, -300.0f); mw_mesh(g_curtain, t_curt, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = m_t(0, 148.0f + DY, RZ_B + 0.5f); mw_mesh(g_back, t_back, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = m_t(-112.5f, 150.0f + DY, -197.0f); mw_mesh(g_side, paint, &m, C(36, 36, 44), PG3D_BG);
    m = m_t(112.5f, 150.0f + DY, -197.0f);  mw_mesh(g_side, paint, &m, C(36, 36, 44), PG3D_BG);
    /* shelf boards (and the little ledges of the flap round) */
    for (int i = 0; i < NLEDGE; i++) {
        const Ledge *l = &g_l[i];
        if (l->hw < 0.6f) continue;
        m = m_mul3(m_t(l->cx, l->cy - BOARD_T, -197.0f), pg_m4_scale(l->hw, 1.0f, 1.0f), pg_m4_identity());
        mw_mesh(g_board, t_shelf, &m, pg_rgb(255, 255, 255), PG3D_BG);
        if (active) {
            for (int k = 0; k < g_nt; k++) {
                const Tg *t = &g_t[k];
                if (!t->used || !t->appeared || t->pop < 0.3f) continue;
                if (fabsf(t->by - l->cy) > 1.0f || fabsf(t->bx - l->tcx) > l->hw + 40.0f) continue;
                if (!t->flap && fabsf(l->cx) > 1.0f) continue;
                if (t->flap && fabsf(t->bx - l->cx) > 2.0f) continue;
                float r = t->w * 0.62f * (standing(t) ? 1.0f : 1.4f);
                mw_shadow(t->x, l->cy + 0.2f, ZB + (standing(t) ? 3.0f : -t->h * 0.4f), r, 0.55f);
            }
        }
    }
    /* header, base, posts: the frame goes last so nothing is hidden behind a post it should overlap */
    m = m_t(0, 238.0f + DY, -164.0f); mw_mesh(g_head, t_head, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = m_t(0, 83.0f + DY, -167.0f); mw_mesh(g_baseb, t_base, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = m_t(0, 236.0f + DY, -167.0f); mw_mesh(g_bulbbar, paint, &m, C(32, 32, 38), PG3D_BG);
    static const float PX[2] = { -111.5f, 111.5f };
    for (int s = 0; s < 2; s++) {
        m = m_mul3(m_t(PX[s], 114.0f, -167.0f), pg_m4_scale(3.0f, 120.0f, 3.0f), pg_m4_identity());
        mw_mesh(g_post, metal, &m, C(225, 225, 235), 0);
        m = m_mul3(m_t(PX[s], 18.0f, -160.0f), pg_m4_scale(3.0f, 18.0f, 3.0f), pg_m4_identity());
        mw_mesh(g_post, metal, &m, C(200, 200, 212), PG3D_BG);
    }
    /* lamps along the header: a slow breathing; a chase round the arch after a win */
    int nb = 15;
    for (int i = 0; i < nb; i++) {
        float x = -105.0f + 15.0f * (float)i;
        float k = 0.78f + 0.22f * sinf(g_clock * 1.3f + (float)i * 0.5f);
        float chase = 0;
        if (g_chase < 3.4f) chase = fmaxf(0.0f, cosf(((float)i / (float)nb * 2.0f - g_chase * 1.6f) * PG_TAU * 0.5f));
        chase = chase * chase * chase;
        float kk = fminf(1.0f, k * 0.7f + chase * 0.9f);
        PG_V3 p = pg_v3(x, 238.0f + DY + head_h(x) - 2.6f, -162.5f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.6f, 4.6f, 0, pg_rgba((uint8_t)(255 * kk), (uint8_t)(225 * kk), (uint8_t)(140 * kk), 255), PG3D_UNLIT);
        if (active) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 12.0f + 10.0f * chase, 12.0f + 10.0f * chase, 0, pg_rgba(255, 205, 110, (uint8_t)(70 * k + 150 * chase)), PG3D_ADDITIVE);
    }
}

static void draw_props(bool active)
{
    if (!active) return;
    PG_M4 m;
    /* a tin shelf of spare figures on each side wall */
    for (int s = 0; s < 2; s++) {
        float x = s ? 139.0f : -139.0f;
        m = m_mul3(m_t(x, 160.0f, -190.0f), pg_m4_scale(1.0f, 1.0f, 1.0f), pg_m4_identity());
        mw_mesh(g_crate, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 235, 215), 0);
        for (int k = 0; k < 2; k++) {
            int cell = s ? 8 + k * 2 : 1 + k * 3;
            float fx = x - 8.0f + 16.0f * (float)k;
            PG_M4 fm = m_mul3(m_t(fx, 169.2f, -192.0f), pg_m4_rot_x(-0.12f - 0.3f * (float)k), pg_m4_scale(0.8f, 0.8f, 0.8f));
            mw_mesh(g_fringe, mw_tex(MW_TEX_FELT), &fm, C(FACE[cell].fr, FACE[cell].fg, FACE[cell].fb), PG3D_TWOSIDED);
            mw_mesh(g_body[cell], t_face[cell >> 2], &fm, pg_rgb(255, 255, 255), 0);
        }
        mw_shadow(x, 169.3f, -190.0f, 17.0f, 0.5f);
    }
}

static PG_Tex sub_tex(PG_Tex t, int k)
{
    float du = (t.u1 - t.u0) * 0.5f, dv = (t.v1 - t.v0) * 0.5f;
    PG_Tex r = { t.u0 + du * (float)(k & 1), t.v0 + dv * (float)((k >> 1) & 1), t.u0 + du * (float)((k & 1) + 1), t.v0 + dv * (float)(((k >> 1) & 1) + 1) };
    return r;
}

static void draw(bool active)
{
    draw_rack(active);
    draw_props(active);
    if (!active) {                                                    /* the street version: sprites, still */
        for (int i = 0; i < g_nt; i++) {
            const Tg *t = &g_t[i];
            if (!t->used || !t->appeared || lying(t)) continue;
            PG_Tex tx = t->flap ? sub_tex(t_flap, t->cell & 3) : sub_tex(t_face[t->cell >> 2], t->cell & 3);
            mw_sprite(tx, pg_v3(t->x, t->by + t->h * 0.5f, ZF + 1.0f), t->w * 1.08f, t->h * 1.08f, 0, pg_rgb(255, 255, 255), 0);
        }
        return;
    }
    for (int i = 0; i < g_nt; i++) draw_target(&g_t[i], g_glow);
}

static void enter(void) {}

const MwBooth mw_booth_knockdown = {
    "knockdown",
    { { 250, 200, 40, 255 }, { 30, 30, 40, 255 }, { 110, 24, 36, 255 }, { 220, 40, 60, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 178, -380 }, 38.0f }
};

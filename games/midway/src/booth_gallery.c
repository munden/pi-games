/* booth_gallery.c - SPINNING WHEEL GALLERY (the rental "spinner" target unit).
 *
 * The real unit: two red plywood stands on a black-draped table, each holding a black motor box with a slowly turning
 * red hub disc.  Six black arms on every hub carry paddle targets: white bullseye paddles on one wheel, yellow duck
 * paddles on the other.  Here a thrown ball knocks a paddle: it spins once about its arm on its little spring neck
 * and stays folded, showing its dark back.  (No blaster of any kind is drawn.)  The unit stands in front of a deep
 * red curtain with gold stars so that the pale paddles pop.
 *
 * Rounds (a cycle of five; the paddle shapes change every cycle: bullseye, duck, star, fish, moon):
 *   0 both wheels turn slowly
 *   1 the wheels shuffle apart and a small third wheel with four star paddles rises between them
 *   2 the wheels reverse direction every few seconds (always eased through a stop)
 *   3 one GOLD paddle per wheel: hit it and every neighbour on that wheel folds in a ripple
 *   4 the wheels swap paddle sets and one wheel rocks gently on its stand
 * All paddles folded: both hubs run a lamp chase and a fast happy turn, prize, then the paddles flip up one by one.
 * Stuck for 40 s: the wheels slow down and the aim grows more generous.
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define WZ_PAD   (-160.0f)             /* the plane of the paddles */
#define WZ_ARM   (-166.5f)
#define WZ_HUB   (-171.0f)
#define WZ_BOX   (-188.0f)             /* motor box centre */
#define WZ_STAND (-204.0f)
#define CURT_Z   (-318.0f)
#define TABLE_Y   88.0f
#define WY       148.0f                /* hub height */
#define NW         3
#define NP         6
#define NSH        5
#define HUB_R     19.0f
#define HINGE_R   29.0f
#define CAM_EX     0.0f                /* the eye of my play view, for the curtain shadows */
#define CAM_EY   132.0f
#define CAM_EZ   100.0f

enum { SH_PEANUT, SH_DUCK, SH_STAR, SH_FISH, SH_MOON };
enum { PS_UP, PS_DN };
enum { PK_NORMAL, PK_GOLD };
enum { P_SETUP, P_PLAY, P_WIN };

typedef struct {
    int   state, kind;
    float phi, phi0, phi1, ft, fdur;       /* flip about the arm axis; ft < 0 = waiting to start */
    float rip;                             /* > 0: folds by itself when it runs out (gold ripple) */
    float tilt, tiltv, ph;
} Pad;

typedef struct {
    bool  want;
    float szt, sz;                         /* appearance 0..1 and its eased value */
    int   npad, set;
    float x, y, tx, lay, tlay, pk;
    float sgn, base, ang, om, dirf, dirt, flip_t;
    float boost, celeb, sway_amp, sway_t, jig, jigv;
    bool  flips;
    Pad   p[NP];
} Wheel;

typedef struct { PG_Vertex v[200]; uint16_t i[600]; int nv, ni; } MB;
typedef struct { float x0, y0, w, h, fu0, fu1, bu0, bu1, su, sv; } UvMap;

static MB    g_mb;
static Wheel g_w[NW];
static float g_px[NSH][32], g_py[NSH][32];
static int   g_pn[NSH];
static float g_star_in[10][2];

static PG_Mesh *g_pad[NSH], *g_hub, *g_arm, *g_neck, *g_boxm, *g_slab, *g_foot, *g_curt, *g_table, *g_crate;
static PG_Tex    t_pad[NSH], t_gold, t_curt, t_hub, t_arm;

static float g_clock, g_since, g_pt, g_win_hold, g_slow, g_setup;
static bool  g_active;
static int   g_round, g_phase;
static PG_V3 g_last;

/* centre and size of each shape's hit circle (local cm, y = outward from the hinge) */
static const float SH_CY[NSH] = { 17.0f, 17.0f, 18.5f, 19.0f, 17.0f };
static const float SH_R[NSH]  = { 15.0f, 15.5f, 16.5f, 14.5f, 15.5f };
static const PG_Color SH_COL[NSH] = { { 244, 242, 236, 255 }, { 252, 196, 24, 255 }, { 70, 176, 255, 255 }, { 24, 196, 172, 255 }, { 214, 226, 255, 255 } };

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
static PG_M4 m_mul4(PG_M4 a, PG_M4 b, PG_M4 c, PG_M4 d) { return pg_m4_mul(a, pg_m4_mul(b, pg_m4_mul(c, d))); }
static float eob(float t)                      /* ease out back: a springy settle */
{
    t = clampf(t, 0, 1) - 1.0f;
    return 1.0f + 2.70158f * t * t * t + 1.70158f * t * t;
}

/* ------------------------------------------------------------------ paddle outlines and painting */
static float sdf_peanut(float x, float y)
{
    float a = hypotf(x, y - 20.5f) - 13.5f;
    float py = clampf(y, 6.0f, 17.0f);
    float b = hypotf(x, y - py) - 7.5f;
    return fminf(a, b);
}
static float sdf_moon(float x, float y)
{
    float a = hypotf(x, y - 18.0f) - 15.5f;
    float b = hypotf(x - 8.5f, y - 20.5f) - 12.0f;
    return fmaxf(a, -b);
}

static void sample_outline(int sh, float cx, float cy, int n, float (*f)(float, float))
{
    for (int i = 0; i < n; i++) {
        float a = PG_TAU * (float)i / (float)n, dx = cosf(a), dy = sinf(a), t = 0.3f;
        while (t < 40.0f && f(cx + dx * t, cy + dy * t) < 0.0f) t += 0.1f;
        t -= 0.05f;
        g_px[sh][i] = cx + dx * t; g_py[sh][i] = cy + dy * t;
    }
    g_pn[sh] = n;
}

static void build_outlines(void)
{
    sample_outline(SH_PEANUT, 0.0f, 17.0f, 22, sdf_peanut);
    sample_outline(SH_MOON, -7.0f, 18.0f, 22, sdf_moon);
    static const float duck[][2] = {
        { 0, -1 }, { 6, 0 }, { 10.5f, 5 }, { 12, 12 }, { 10.5f, 19 }, { 8, 24 }, { 9.5f, 27.5f }, { 8.5f, 32 }, { 4, 35.5f }, { -1, 36 }, { -5, 34 },
        { -8, 30.5f }, { -14, 30 }, { -17.5f, 27.5f }, { -9.5f, 21 }, { -11, 12 }, { -9, 4 }, { -5, 0 } };
    g_pn[SH_DUCK] = (int)(sizeof duck / sizeof duck[0]);
    for (int i = 0; i < g_pn[SH_DUCK]; i++) { g_px[SH_DUCK][i] = duck[i][0]; g_py[SH_DUCK][i] = duck[i][1]; }
    static const float fish[][2] = {
        { 0, 5 }, { 9, -0.5f }, { 7.5f, 6 }, { 10.5f, 14 }, { 11.5f, 21 }, { 9.5f, 28 }, { 5, 33.5f }, { 0, 35.5f }, { -5, 33.5f },
        { -9.5f, 28 }, { -11.5f, 21 }, { -10.5f, 14 }, { -7.5f, 6 }, { -9, -0.5f } };
    g_pn[SH_FISH] = (int)(sizeof fish / sizeof fish[0]);
    for (int i = 0; i < g_pn[SH_FISH]; i++) { g_px[SH_FISH][i] = fish[i][0]; g_py[SH_FISH][i] = fish[i][1]; }
    g_pn[SH_STAR] = 10;
    for (int i = 0; i < 10; i++) {
        float a = PG_PI * 0.5f + PG_TAU * (float)i / 10.0f, r = (i & 1) ? 8.6f : 18.0f;
        g_px[SH_STAR][i] = r * cosf(a); g_py[SH_STAR][i] = 18.5f + r * sinf(a);
        float r2 = r * 0.52f;
        g_star_in[i][0] = r2 * cosf(a); g_star_in[i][1] = 18.5f + r2 * sinf(a);
    }
}

static float sd_poly(float x, float y, const float *px, const float *py, int n)
{
    float d = 1e9f;
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float ax = px[j], ay = py[j], bx = px[i], by = py[i];
        float ex = bx - ax, ey = by - ay, wx = x - ax, wy = y - ay;
        float t = clampf((wx * ex + wy * ey) / (ex * ex + ey * ey), 0, 1);
        float dx = wx - ex * t, dy = wy - ey * t;
        d = fminf(d, dx * dx + dy * dy);
        if (((ay > y) != (by > y)) && (x < (bx - ax) * (y - ay) / (by - ay) + ax)) in = !in;
    }
    d = sqrtf(d);
    return in ? -d : d;
}

#define TX0 (-19.0f)
#define TW    38.0f
#define TY0  (-3.0f)
#define TH    40.0f
static inline float tx_x(int px) { return TX0 + ((float)px + 0.5f) / 64.0f * TW; }
static inline float tx_y(int py) { return TY0 + (1.0f - ((float)py + 0.5f) / 64.0f) * TH; }
static inline float tp_x(float x, int ox) { return (float)ox + (x - TX0) / TW * 64.0f; }
static inline float tp_y(float y) { return (1.0f - (y - TY0) / TH) * 64.0f; }
#define SC_PX 1.65f

static void paint_pad_front(PG_Image *im, int sh)
{
    PG_Color B = SH_COL[sh];
    const int ox = 0;
    for (int py = 0; py < 64; py++)
        for (int px = 0; px < 64; px++) {
            float x = tx_x(px), y = tx_y(py);
            float d = -sd_poly(x, y, g_px[sh], g_py[sh], g_pn[sh]);
            float r, g, b;
            if (d < 0.0f) { r = 40; g = 36; b = 44; }
            else {
                float k = (0.90f + 0.12f * clampf(y / 36.0f, 0, 1)) * (0.985f + 0.03f * rn(px, py, 11));
                if (d < 1.2f) k *= 0.42f;
                else if (d < 2.8f) k = k * 1.10f + 0.07f;
                r = (float)B.r * k; g = (float)B.g * k; b = (float)B.b * k;
                if (d >= 1.2f && d < 2.8f) { r += 10.0f; g += 10.0f; b += 10.0f; }
            }
            im->px[py * 128 + ox + px] = px3(r, g, b);
        }
    switch (sh) {
    case SH_PEANUT: {
        const float cx = tp_x(0, ox), cy = tp_y(20.5f);
        uint32_t red = PG_ARGB(255, 200, 28, 40);
        pg_img_ring(im, cx, cy, 3.4f * SC_PX, 1.7f, red);
        pg_img_ring(im, cx, cy, 7.2f * SC_PX, 1.7f, red);
        pg_img_ring(im, cx, cy, 10.8f * SC_PX, 1.7f, red);
        pg_img_line(im, cx - 12.0f * SC_PX, cy, cx + 12.0f * SC_PX, cy, 1.1f, red);
        pg_img_line(im, cx, cy - 12.0f * SC_PX, cx, cy + 12.0f * SC_PX, 1.1f, red);
        pg_img_disc(im, cx, cy, 2.2f, red);
        pg_img_disc(im, tp_x(0, ox), tp_y(2.0f), 1.5f, PG_ARGB(255, 150, 150, 160));
        pg_img_disc(im, tp_x(0, ox), tp_y(7.0f), 1.5f, PG_ARGB(255, 150, 150, 160));
        break; }
    case SH_DUCK: {
        uint32_t dk = PG_ARGB(255, 120, 52, 16);
        pg_img_disc(im, tp_x(-11.8f, ox), tp_y(27.0f), 5.4f * SC_PX, PG_ARGB(255, 255, 128, 24));
        pg_img_line(im, tp_x(-9.4f, ox), tp_y(21.0f), tp_x(-14.0f, ox), tp_y(30.0f), 1.0f, PG_ARGB(255, 190, 90, 20));
        pg_img_ring(im, tp_x(0, ox), tp_y(11.5f), 3.2f * SC_PX, 1.5f, dk);
        pg_img_ring(im, tp_x(0, ox), tp_y(11.5f), 6.4f * SC_PX, 1.5f, dk);
        pg_img_disc(im, tp_x(0, ox), tp_y(11.5f), 1.9f, dk);
        pg_img_disc(im, tp_x(-1.0f, ox), tp_y(30.0f), 2.9f, PG_ARGB(255, 28, 20, 24));
        pg_img_disc(im, tp_x(-1.8f, ox), tp_y(31.0f), 1.0f, PG_ARGB(255, 255, 255, 255));
        break; }
    case SH_STAR: {
        float px[10], py[10];
        for (int i = 0; i < 10; i++) { px[i] = g_star_in[i][0]; py[i] = g_star_in[i][1]; }
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++)
                if (sd_poly(tx_x(x), tx_y(y), px, py, 10) < 0.0f) im->px[y * 128 + x] = px3(150.0f + 0.9f * (float)(y - 20), 224, 255);
        pg_img_ring(im, tp_x(0, ox), tp_y(18.5f), 2.9f * SC_PX, 1.4f, PG_ARGB(255, 255, 255, 255));
        pg_img_disc(im, tp_x(0, ox), tp_y(18.5f), 2.2f, PG_ARGB(255, 255, 250, 200));
        break; }
    case SH_FISH: {
        uint32_t dk = PG_ARGB(255, 10, 128, 118);
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++)
                if (tx_y(y) < 8.5f && sd_poly(tx_x(x), tx_y(y), g_px[sh], g_py[sh], g_pn[sh]) < -1.2f) im->px[y * 128 + x] = px3(255.0f - 6.0f * (float)(y - 50), 140, 30);
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 3; col++) {
                float x = -6.0f + 6.0f * (float)col + ((row & 1) ? 3.0f : 0.0f), y = 14.0f + 5.5f * (float)row;
                pg_img_ring(im, tp_x(x, ox), tp_y(y), 3.1f * SC_PX, 1.0f, dk);
            }
        pg_img_disc(im, tp_x(-3.8f, ox), tp_y(29.5f), 2.6f * SC_PX, PG_ARGB(255, 255, 255, 255));
        pg_img_disc(im, tp_x(-3.8f, ox), tp_y(29.5f), 1.3f * SC_PX, PG_ARGB(255, 20, 20, 30));
        pg_img_line(im, tp_x(-5.5f, ox), tp_y(24.0f), tp_x(5.5f, ox), tp_y(24.0f), 1.2f, dk);
        break; }
    default: {
        uint32_t dk = PG_ARGB(255, 150, 168, 214);
        pg_img_disc(im, tp_x(-9.0f, ox), tp_y(21.0f), 2.5f * SC_PX, dk);
        pg_img_disc(im, tp_x(-5.5f, ox), tp_y(10.5f), 1.8f * SC_PX, dk);
        pg_img_disc(im, tp_x(-10.5f, ox), tp_y(13.5f), 1.2f * SC_PX, dk);
        pg_img_disc(im, tp_x(-4.0f, ox), tp_y(27.5f), 1.4f * SC_PX, dk);
        break; }
    }
}

static void paint_pad_back(PG_Image *im, int sh)
{
    const int ox = 64;
    for (int py = 0; py < 64; py++)
        for (int px = 0; px < 64; px++) {
            float x = tx_x(px), y = tx_y(py);
            float d = -sd_poly(x, y, g_px[sh], g_py[sh], g_pn[sh]);
            float k = (0.95f + 0.1f * rn(px, py, 23)), r = 54.0f * k, g = 50.0f * k, b = 60.0f * k;
            if (d < 0.0f) { r = 30; g = 28; b = 34; }
            else if (d < 1.2f) { r = 24; g = 22; b = 28; }
            else if (d < 2.6f) { r = 90; g = 86; b = 100; }
            im->px[py * 128 + ox + px] = px3(r, g, b);
        }
    pg_img_disc(im, tp_x(0, ox), tp_y(3.0f), 1.5f, PG_ARGB(255, 130, 130, 144));
    pg_img_disc(im, tp_x(0, ox), tp_y(8.0f), 1.5f, PG_ARGB(255, 130, 130, 144));
    pg_img_ring(im, tp_x(0, ox), tp_y(SH_CY[sh]), 7.0f, 1.2f, PG_ARGB(255, 84, 80, 96));
}

static PG_Tex paint_pad(int sh)
{
    PG_Image *im = pg_img_new(128, 64, 0xFF1E1C22u);
    paint_pad_front(im, sh);
    paint_pad_back(im, sh);
    return finish(im);
}

static PG_Tex paint_gold(void)
{
    PG_Image *im = pg_img_new(128, 64, 0xFF1E1C22u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float k = 1.08f - 0.30f * v - 0.10f * u + 0.05f * rn(x, y, 51);
            float edge = fminf(fminf((float)x, 63.0f - (float)x), fminf((float)y, 63.0f - (float)y));
            if (edge < 2.0f) k *= 0.6f; else if (edge < 4.0f) k *= 1.1f;
            im->px[y * 128 + x] = px3(255.0f * k, 200.0f * k, 62.0f * k);
        }
    for (int i = 0; i < 4; i++) pg_img_ring(im, 32.0f, tp_y(18.0f), 5.0f + 5.2f * (float)i, 1.5f, PG_ARGB(255, 168, 98, 14));
    pg_img_star(im, 32.0f, tp_y(18.0f), 11.0f, 4.6f, 5, -1.5708f, PG_ARGB(255, 255, 246, 176));
    pg_img_star(im, 32.0f, tp_y(18.0f), 5.5f, 2.3f, 5, -1.5708f, PG_ARGB(255, 214, 128, 20));
    paint_pad_back(im, SH_PEANUT);
    return finish(im);
}

static PG_Tex paint_curtain(void)               /* deep red velvet with vertical folds, gold stars, two warm pools of light */
{
    const int N = 128;
    PG_Image *im = pg_img_new(N, N, 0xFF000000u);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float u = ((float)x + 0.5f) / (float)N, v = ((float)y + 0.5f) / (float)N;
            float wx = -162.0f + 324.0f * u;
            float fold = 0.80f + 0.20f * sinf(PG_TAU / 24.0f * wx);
            float wy = 262.0f * (1.0f - v);
            float pool = 0.0f;
            for (int s = -1; s <= 1; s += 2) {
                float dx = (wx - 78.0f * (float)s) / 105.0f, dy = (wy - 148.0f) / 105.0f;
                pool = fmaxf(pool, 1.0f - clampf(dx * dx + dy * dy, 0, 1));
            }
            float k = fold * (0.62f + 0.55f * pool) * (0.96f + 0.08f * rn(x, y, 61));
            im->px[y * N + x] = px3(150.0f * k, 14.0f * k, 30.0f * k);
        }
    for (int i = 0; i < 20; i++) {
        float cx = 6.0f + 116.0f * rn(i, 1, 71), cy = 6.0f + 100.0f * rn(i, 2, 71), r = 3.0f + 4.0f * rn(i, 3, 71);
        float k = 0.85f + 0.3f * rn(i, 4, 71);
        pg_img_star(im, cx, cy, r, r * 0.45f, 5, -1.5708f + 0.5f * rn(i, 5, 71), px3(246.0f * k, 196.0f * k, 70.0f * k));
    }
    return finish(im);
}

static PG_Tex paint_hub(void)                   /* red hub: dark rim, bolts, a centre disc, six arm plates */
{
    const int N = 64;
    PG_Image *im = pg_img_new(N, N, 0xFF000000u);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float u = ((float)x + 0.5f) / (float)N * 2.0f - 1.0f, v = 1.0f - ((float)y + 0.5f) / (float)N * 2.0f;
            float r = sqrtf(u * u + v * v), a = atan2f(v, u);
            float k = (1.0f + 0.14f * (-u * 0.5f + v * 0.5f)) * (0.97f + 0.06f * rn(x, y, 81));
            float R = 186.0f, G = 24.0f, B = 34.0f;
            if (r > 0.93f) { R = 96; G = 10; B = 18; }
            else if (r > 0.87f) { R = 228; G = 66; B = 70; }
            else if (r < 0.36f) {
                R = 156; G = 18; B = 28;
                if (r > 0.31f) { R = 226; G = 70; B = 74; }
            } else {
                for (int s = 0; s < 6; s++) {
                    float ca = (float)s * PG_TAU / 6.0f, da = a - ca;
                    float pa = r * cosf(da), pb = r * sinf(da);
                    if (fabsf(pa - 0.62f) < 0.21f && fabsf(pb) < 0.19f) {
                        R = 128; G = 14; B = 24;
                        if (fabsf(pa - 0.62f) > 0.185f || fabsf(pb) > 0.165f) { R = 200; G = 52; B = 58; }
                    }
                }
            }
            im->px[y * N + x] = px3(R * k, G * k, B * k);
        }
    for (int i = 0; i < 12; i++) {
        float a = (float)i * PG_TAU / 12.0f + 0.26f;
        float cx = 32.0f + 28.0f * cosf(a), cy = 32.0f - 28.0f * sinf(a);
        pg_img_disc(im, cx, cy, 1.5f, PG_ARGB(255, 70, 8, 14));
        pg_img_disc(im, cx - 0.2f, cy - 0.3f, 1.0f, PG_ARGB(255, 214, 214, 222));
    }
    for (int s = 0; s < 6; s++) {
        float a = (float)s * PG_TAU / 6.0f;
        for (int q = 0; q < 4; q++) {
            float pa = 0.62f + ((q & 1) ? 0.15f : -0.15f), pb = (q & 2) ? 0.12f : -0.12f;
            float x = pa * cosf(a) - pb * sinf(a), y = pa * sinf(a) + pb * cosf(a);
            pg_img_disc(im, 32.0f + 32.0f * x, 32.0f - 32.0f * y, 1.1f, PG_ARGB(255, 206, 206, 214));
        }
    }
    return finish(im);
}

static PG_Tex paint_arm(void)                   /* 32 x 64 black plate with bolts at both ends */
{
    PG_Image *im = pg_img_new(32, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 32; x++) {
            float k = 0.9f + 0.2f * rn(x, y, 91);
            float edge = fminf(fminf((float)x, 31.0f - (float)x), fminf((float)y, 63.0f - (float)y));
            float c = 26.0f * k;
            if (edge < 1.5f) c = 70.0f; else if (edge < 3.0f) c = 18.0f;
            im->px[y * 32 + x] = px3(c, c, c + 4.0f);
        }
    static const float bx[6][2] = { { 7, 7 }, { 25, 7 }, { 7, 56 }, { 25, 56 }, { 16, 32 }, { 16, 20 } };
    for (int i = 0; i < 6; i++) {
        pg_img_disc(im, bx[i][0], bx[i][1], 2.0f, PG_ARGB(255, 10, 10, 12));
        pg_img_disc(im, bx[i][0] - 0.3f, bx[i][1] - 0.3f, 1.3f, PG_ARGB(255, 190, 190, 200));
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

/* a convex-ish polygon (CCW, star-shaped about cx,cy) extruded to thickness T, planar uv */
static PG_Mesh *extrude(const float *px, const float *py, int n, float cx, float cy, float T, const UvMap *U)
{
    MB *m = &g_mb;
    m->nv = m->ni = 0;
    float h2 = T * 0.5f;
#define UF(x) (U->fu0 + (U->fu1 - U->fu0) * ((x) - U->x0) / U->w)
#define UB(x) (U->bu0 + (U->bu1 - U->bu0) * ((x) - U->x0) / U->w)
#define VV(y) (1.0f - ((y) - U->y0) / U->h)
    int fc = mbv(m, pg_v3(cx, cy, h2), pg_v3(0, 0, 1), UF(cx), VV(cy));
    int bc = mbv(m, pg_v3(cx, cy, -h2), pg_v3(0, 0, -1), UB(cx), VV(cy));
    int f[32], b[32];
    for (int i = 0; i < n; i++) {
        f[i] = mbv(m, pg_v3(px[i], py[i], h2), pg_v3(0, 0, 1), UF(px[i]), VV(py[i]));
        b[i] = mbv(m, pg_v3(px[i], py[i], -h2), pg_v3(0, 0, -1), UB(px[i]), VV(py[i]));
    }
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; mbt(m, fc, f[i], f[j]); mbt(m, bc, b[i], b[j]); }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float ex = px[j] - px[i], ey = py[j] - py[i], l = sqrtf(ex * ex + ey * ey) + 1e-6f;
        PG_V3 nr = pg_v3(ey / l, -ex / l, 0);
        int a0 = mbv(m, pg_v3(px[i], py[i], h2), nr, U->su, U->sv), a1 = mbv(m, pg_v3(px[j], py[j], h2), nr, U->su, U->sv);
        int a2 = mbv(m, pg_v3(px[j], py[j], -h2), nr, U->su, U->sv), a3 = mbv(m, pg_v3(px[i], py[i], -h2), nr, U->su, U->sv);
        mbt(m, a0, a3, a2); mbt(m, a0, a2, a1);
    }
#undef UF
#undef UB
#undef VV
    return mbf(m);
}

static PG_Mesh *make_pad(int sh)
{
    UvMap U = { TX0, TY0, TW, TH, 0.0f, 0.5f, 0.5f, 1.0f, 0.75f, 0.55f };
    float cy = SH_CY[sh], cx = (sh == SH_MOON) ? -7.0f : 0.0f;
    if (sh == SH_DUCK) cy = 14.0f;
    return extrude(g_px[sh], g_py[sh], g_pn[sh], cx, cy, 2.6f, &U);
}

static PG_Mesh *make_slab(void)                    /* a tapering red stand board, height 1, z thickness 7, base 76 wide */
{
    static const float px[4] = { -38.0f, 38.0f, 17.0f, -17.0f }, py[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    UvMap U = { -38.0f, 0.0f, 76.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.5f, 0.5f };
    return extrude(px, py, 4, 0.0f, 0.5f, 7.0f, &U);
}

static PG_Mesh *make_disc(void)                    /* R = 1, faces +z, planar uv, 16 sides, bevelled front edge */
{
    MB *m = &g_mb;
    m->nv = m->ni = 0;
    const int N = 16;
    const float h = 0.12f;
    int ctr = mbv(m, pg_v3(0, 0, h), pg_v3(0, 0, 1), 0.5f, 0.5f);
    int rb[16], rc[16], rd[16];
    for (int i = 0; i < N; i++) {
        float a = (float)i * PG_TAU / (float)N, ca = cosf(a), sa = sinf(a);
        rb[i] = mbv(m, pg_v3(0.93f * ca, 0.93f * sa, h), pg_v3_norm(pg_v3(0.2f * ca, 0.2f * sa, 1.0f)), 0.5f + 0.5f * 0.93f * ca, 0.5f - 0.5f * 0.93f * sa);
        rc[i] = mbv(m, pg_v3(ca, sa, h * 0.5f), pg_v3_norm(pg_v3(ca, sa, 0.5f)), 0.5f + 0.5f * ca, 0.5f - 0.5f * sa);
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

static PG_Mesh *make_curtain(void)                 /* gathered velvet: vertical folds in z, 324 x 262, faces +z */
{
    const int nx = 28, ny = 2;
    PG_Mesh *m = pg_mesh_new((nx + 1) * (ny + 1), nx * ny * 6);
    int vi = 0, ii = 0;
    const float kf = PG_TAU / 24.0f, amp = 5.0f;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            PG_Vertex *v = &m->v[vi++];
            float x = -162.0f + 324.0f * (float)i / (float)nx;
            v->x = x; v->y = 262.0f - 262.0f * (float)j / (float)ny; v->z = amp * sinf(kf * x);
            PG_V3 n = pg_v3_norm(pg_v3(-amp * kf * cosf(kf * x), 0, 1));
            v->nx = n.x; v->ny = n.y; v->nz = n.z;
            v->u = (float)i / (float)nx; v->v = (float)j / (float)ny;
            v->c = pg_rgb(255, 255, 255);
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

/* ------------------------------------------------------------------ wheels: geometry of one paddle */
static float wheel_sway(const Wheel *w) { return w->sway_amp * sinf(g_clock * 0.9f); }

static float wheel_L(const Wheel *w) { return w->lay * w->sz; }

static void wheel_centre(const Wheel *w, float *cx, float *cy)
{
    float s = wheel_sway(w), dy = WY - 100.0f;
    *cx = w->x - dy * sinf(s);
    *cy = 100.0f + dy * cosf(s);
}

/* hinge point, arm angle, paddle scale; `lead` seconds ahead */
static void pad_pose(const Wheel *w, int k, float lead, PG_V3 *H, float *th, float *ps)
{
    float cx, cy, L = wheel_L(w);
    wheel_centre(w, &cx, &cy);
    float a = w->ang + w->om * lead + wheel_sway(w) + (float)k * PG_TAU / (float)w->npad;
    float rh = HINGE_R * L;
    *H = pg_v3(cx + rh * cosf(a), cy + rh * sinf(a), WZ_PAD);
    *th = a;
    *ps = L * w->pk;
}

static PG_V3 pad_centre(const Wheel *w, int k, float lead)
{
    PG_V3 H;
    float th, ps;
    pad_pose(w, k, lead, &H, &th, &ps);
    float d = SH_CY[w->set] * ps;
    return pg_v3(H.x + d * cosf(th), H.y + d * sinf(th), WZ_PAD);
}

static bool touchable(const Wheel *w, int k)
{
    const Pad *p = &w->p[k];
    return w->want && w->szt >= 0.999f && p->state == PS_UP && p->ft >= p->fdur && p->rip <= 0.0f;
}

/* ------------------------------------------------------------------ folding */
static void fold_pad(Wheel *w, int k, bool cheer)
{
    Pad *p = &w->p[k];
    if (p->state != PS_UP) return;
    p->state = PS_DN;
    p->phi0 = p->phi; p->phi1 = p->phi + 3.0f * PG_PI;
    p->ft = 0; p->fdur = 0.85f; p->rip = 0; p->tiltv += 4.5f;
    PG_V3 c = pad_centre(w, k, 0.0f);
    g_last = c;
    g_since = 0;
    if (g_active) {
        PG_V3 sc = pg_v3(c.x, c.y, c.z + 6.0f);
        mw_fx_stars(sc, p->kind == PK_GOLD ? 12 : 6, p->kind == PK_GOLD ? C(255, 214, 80) : C(255, 236, 170));
        mw_fx_puff(sc, 16.0f * w->lay, C(255, 230, 200));
        mw_snd_knock_tin(p->kind == PK_GOLD ? 420.0f : 300.0f);
        if (cheer) mw_cheer(sc);
    }
}

static void gold_ripple(Wheel *w, int from)
{
    PG_V3 c0 = pad_centre(w, from, 0.0f);
    int rank = 0;
    for (int step = 1; step < w->npad; step++)               /* nearest in angle first, both sides alternating */
        for (int s = -1; s <= 1; s += 2) {
            int k = ((from + s * step) % w->npad + w->npad) % w->npad;
            if (s == 1 && step * 2 == w->npad) continue;      /* the opposite arm is reached once */
            Pad *p = &w->p[k];
            if (p->state != PS_UP || p->rip > 0.0f) continue;
            p->rip = 0.12f * (float)(++rank);
        }
    if (g_active) { mw_fx_confetti(pg_v3(c0.x, c0.y, c0.z + 8.0f), 34); pg_sfx_sparkle(0.3f); }
}

static void hit_pad(Wheel *w, int k)
{
    bool gold = w->p[k].kind == PK_GOLD;
    fold_pad(w, k, true);
    if (gold) gold_ripple(w, k);
}

/* ------------------------------------------------------------------ rounds */
static void arm_wheel(Wheel *w, bool instant, float delay0)
{
    for (int k = 0; k < NP; k++) {
        Pad *p = &w->p[k];
        memset(p, 0, sizeof *p);
        p->state = PS_UP;
        p->ph = (float)(hsh(k, w->set, 7) & 1023) * 0.00614f;
        if (instant || k >= w->npad) { p->phi = p->phi0 = p->phi1 = 0; p->ft = p->fdur = 1.0f; }
        else { p->phi = p->phi0 = PG_PI; p->phi1 = 4.0f * PG_PI; p->ft = -(delay0 + 0.13f * (float)k); p->fdur = 0.55f; }
    }
}

static void start_round(int round, bool instant)
{
    int pat = round % 5, cyc = round / 5;
    int sl = (2 * cyc) % 5, sr = (2 * cyc + 1) % 5;
    if (pat == 4) { int t = sl; sl = sr; sr = t; }
    Wheel *a = &g_w[0], *b = &g_w[1], *c = &g_w[2];
    a->set = sl; b->set = sr; c->set = SH_STAR;
    a->npad = b->npad = NP; c->npad = 4;
    a->sgn = -1.0f; b->sgn = 1.0f; c->sgn = 1.0f;
    float base = pat == 0 ? 0.55f : pat == 3 ? 0.70f : 0.66f;
    a->base = b->base = base; c->base = 0.80f;
    for (int i = 0; i < NW; i++) { g_w[i].dirt = 1.0f; g_w[i].flip_t = 3.5f + 1.5f * (float)i; g_w[i].flips = (pat == 2) && i < 2; g_w[i].celeb = 0; }
    bool third = pat == 1;
    a->tx = third ? -94.0f : -78.0f; b->tx = -a->tx; c->tx = 0.0f;
    a->tlay = b->tlay = third ? 0.80f : 1.0f;
    c->tlay = 0.64f; c->pk = 1.16f; a->pk = b->pk = 1.0f;
    c->want = third; a->want = b->want = true;
    for (int i = 0; i < 2; i++) g_w[i].sway_t = (pat == 4 && i == (cyc & 1)) ? 0.07f : 0.0f;
    if (instant) {
        for (int i = 0; i < NW; i++) { g_w[i].x = g_w[i].tx; g_w[i].lay = g_w[i].tlay; g_w[i].szt = g_w[i].want ? 1.0f : 0.0f; g_w[i].sz = g_w[i].szt; g_w[i].sway_amp = g_w[i].sway_t; }
    }
    arm_wheel(a, instant, 0.25f);
    arm_wheel(b, instant, 0.30f);
    arm_wheel(c, true, 0.0f);
    if (pat == 3) {
        a->p[pg_rand_int(0, NP - 1)].kind = PK_GOLD;
        b->p[pg_rand_int(0, NP - 1)].kind = PK_GOLD;
    }
    g_setup = 0.3f + 0.13f * (float)NP + 0.55f + 0.4f;
    g_phase = instant ? P_PLAY : P_SETUP;
    g_pt = 0; g_since = 0; g_win_hold = 0;
}

/* ------------------------------------------------------------------ init */
static void init(void)
{
    build_outlines();
    for (int s = 0; s < NSH; s++) { t_pad[s] = paint_pad(s); g_pad[s] = make_pad(s); }
    t_gold = paint_gold(); t_curt = paint_curtain(); t_hub = paint_hub(); t_arm = paint_arm();
    g_hub = make_disc();
    g_arm = pg_mesh_box(4.6f, 8.5f, 1.4f);
    g_neck = pg_mesh_box(2.0f, 2.8f, 1.2f);
    g_boxm = pg_mesh_bevel_box(23.0f, 23.0f, 10.0f, 1.3f);
    g_slab = make_slab();
    g_foot = pg_mesh_bevel_box(40.0f, 3.0f, 22.0f, 1.2f);
    g_curt = make_curtain();
    g_table = pg_mesh_floor(158.0f, 142.0f, 8, 6);
    g_crate = pg_mesh_bevel_box(15.0f, 9.0f, 10.0f, 1.0f);
    memset(g_w, 0, sizeof g_w);
    g_clock = 0; g_round = 0; g_active = false; g_slow = 1.0f;
    g_last = pg_v3(0, WY, WZ_PAD);
    for (int i = 0; i < NW; i++) { g_w[i].ang = (float)i * 0.7f; g_w[i].dirf = 1.0f; g_w[i].lay = 1.0f; g_w[i].pk = 1.0f; }
    start_round(0, true);
    for (int i = 0; i < NW; i++) g_w[i].om = g_w[i].base * g_w[i].sgn;
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_pad[0], &g_pad[1], &g_pad[2], &g_pad[3], &g_pad[4], &g_hub, &g_arm, &g_neck, &g_boxm, &g_slab, &g_foot, &g_curt, &g_table, &g_crate };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ simulation */
static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;

    int alive = 0;
    for (int wi = 0; wi < NW; wi++) {
        Wheel *w = &g_w[wi];
        /* appearance, layout, sway */
        w->szt = clampf(w->szt + dt * (w->want ? 1.3f : -2.0f), 0.0f, 1.0f);
        w->sz = w->want || w->szt > 0 ? eob(w->szt) : 0.0f;
        w->x += (w->tx - w->x) * fminf(1.0f, dt * 2.2f);
        w->lay += (w->tlay - w->lay) * fminf(1.0f, dt * 2.2f);
        w->sway_amp += (w->sway_t - w->sway_amp) * fminf(1.0f, dt * 1.2f);
        /* speed */
        if (w->flips && active) {
            w->flip_t -= dt;
            if (w->flip_t <= 0) { w->dirt = -w->dirt; w->flip_t = 4.5f + pg_rand_range(0.0f, 2.5f); }
        }
        w->dirf += (w->dirt - w->dirf) * fminf(1.0f, dt * 1.1f);
        w->boost = fmaxf(0.0f, w->boost - dt * 0.8f);
        float spd = w->base * w->dirf * g_slow * (1.0f + 1.4f * w->boost);
        if (w->celeb > 0) {
            w->celeb -= dt;
            float ph = clampf(1.0f - w->celeb / 2.8f, 0, 1);
            spd = w->base * w->dirt * (1.0f + 3.6f * sinf(ph * PG_PI));
        }
        w->om += (spd * w->sgn - w->om) * fminf(1.0f, dt * 3.0f);
        w->ang += w->om * dt;
        w->jigv += (-120.0f * w->jig - 4.0f * w->jigv) * dt; w->jig += w->jigv * dt;
        if (!active) continue;
        /* pads */
        for (int k = 0; k < w->npad; k++) {
            Pad *p = &w->p[k];
            if (p->rip > 0) { p->rip -= dt; if (p->rip <= 0) { p->rip = 0; fold_pad(w, k, true); } }
            if (p->ft < p->fdur) {
                p->ft += dt;
                if (p->ft >= p->fdur) {
                    p->phi = fmodf(p->phi1, PG_TAU); p->phi0 = p->phi1 = p->phi;
                    if (p->state == PS_UP) { p->tiltv += 2.5f; if (w->want) mw_snd_soft(120.0f); }
                } else if (p->ft > 0) p->phi = p->phi0 + (p->phi1 - p->phi0) * eob(p->ft / p->fdur);
            }
            p->tiltv += (-90.0f * p->tilt - 3.5f * p->tiltv) * dt; p->tilt += p->tiltv * dt;
            if (w->want && w->szt > 0.02f && p->state == PS_UP) alive++;
        }
    }
    if (!active) return;
    g_slow += ((g_since > 40.0f ? 0.55f : 1.0f) - g_slow) * fminf(1.0f, dt * 0.5f);

    switch (g_phase) {
    case P_SETUP:
        g_pt += dt;
        if (g_pt > g_setup) { g_phase = P_PLAY; g_since = 0; }
        break;
    case P_PLAY:
        g_since += dt;
        if (alive == 0) {
            g_phase = P_WIN; g_win_hold = 0;
            for (int i = 0; i < NW; i++) if (g_w[i].want) g_w[i].celeb = 2.8f;
            mw_prize(pg_v3(0, WY + 10.0f, WZ_PAD));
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
static void wheel_boxes(const Wheel *w, PG_V3 lo[3], PG_V3 hi[3])
{
    float cx, cy, L = wheel_L(w);
    wheel_centre(w, &cx, &cy);
    lo[0] = pg_v3(cx - 30.0f * L, cy - 23.0f * L, -198.0f); hi[0] = pg_v3(cx + 19.5f * L, cy + 23.0f * L, -168.5f);
    lo[1] = pg_v3(w->x - 27.0f * L, TABLE_Y, -206.0f);      hi[1] = pg_v3(w->x + 27.0f * L, cy - 23.0f * L, -196.0f);
    lo[2] = pg_v3(w->x - 40.0f * L, TABLE_Y, -212.0f);      hi[2] = pg_v3(w->x + 40.0f * L, TABLE_Y + 6.0f * L, -168.0f);
}

static float crate_scale(void) { return 1.0f - clampf(g_w[2].szt * 1.4f, 0, 1); }

static void ball(MwBall *b, float dt)
{
    (void)dt;
    intptr_t st = (intptr_t)b->user;               /* bits 0..17: pads already hit, bit 20: knock heard */
    if (g_active && b->v.z < 0) {
        for (int wi = 0; wi < NW; wi++) {
            Wheel *w = &g_w[wi];
            for (int k = 0; k < w->npad; k++) {
                int bit = wi * NP + k;
                if (!touchable(w, k) || (st & (1 << bit))) continue;
                PG_V3 c = pad_centre(w, k, 0.0f);
                float R = SH_R[w->set] * w->lay * w->pk + b->r * 0.9f + 3.0f;
                float dx = b->p.x - c.x, dy = b->p.y - c.y;
                if (dx * dx + dy * dy >= R * R || fabsf(b->p.z - WZ_PAD) >= 3.0f + b->r * 0.9f) continue;
                hit_pad(w, k);
                st |= (1 << bit);
                b->v = pg_v3(b->v.x * 0.3f + dx * 1.5f, b->v.y * 0.3f + 20.0f, 60.0f);
                b->p.z = WZ_PAD + 3.0f + b->r * 0.9f + 0.8f;
                b->hits++;
            }
        }
    }
    for (int wi = 0; wi < NW; wi++) {
        Wheel *w = &g_w[wi];
        if (!w->want || w->szt < 0.5f) continue;
        PG_V3 lo[3], hi[3];
        wheel_boxes(w, lo, hi);
        for (int j = 0; j < 3; j++) {
            PG_V3 imp;
            if (!mw_ball_vs_box(b, lo[j], hi[j], 0.25f, &imp)) continue;
            float sp = pg_v3_len(imp);
            if (g_active && sp > 60.0f && !(st & (1 << 20))) {
                st |= (1 << 20);
                mw_snd_knock_wood(sp * 0.7f);
                w->boost = fminf(1.5f, w->boost + 0.9f);
                w->jigv += (b->p.x > w->x ? -1.0f : 1.0f) * 0.9f;
                for (int k = 0; k < w->npad; k++) w->p[k].tiltv += (k & 1) ? 2.0f : -2.0f;
                mw_fx_puff(b->p, 12.0f, C(220, 200, 190));
            }
        }
    }
    PG_V3 tlo = pg_v3(-158.0f, TABLE_Y - 18.0f, -320.0f), thi = pg_v3(158.0f, TABLE_Y, -36.0f);
    PG_V3 imp;
    if (mw_ball_vs_box(b, tlo, thi, 0.30f, &imp)) {
        float sp = pg_v3_len(imp);
        if (g_active && sp > 70.0f && !(st & (1 << 21))) { st |= (1 << 21); mw_snd_soft(sp); }
    }
    if (crate_scale() > 0.5f) {
        PG_V3 clo = pg_v3(-15.0f, TABLE_Y, -152.0f), chi = pg_v3(15.0f, TABLE_Y + 18.0f, -132.0f);
        if (mw_ball_vs_box(b, clo, chi, 0.25f, &imp) && g_active && pg_v3_len(imp) > 60.0f && !(st & (1 << 22))) { st |= (1 << 22); mw_snd_knock_wood(pg_v3_len(imp)); }
    }
    b->user = (void *)st;
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.05f) return false;
    float t = (WZ_PAD - ro.z) / rd.z;
    if (t < 20.0f) return false;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
    float capt = g_since > 40.0f ? 2.0f : 1.4f;
    int bw = -1, bk = -1;
    float bs = 1e30f;
    for (int wi = 0; wi < NW; wi++) {
        const Wheel *w = &g_w[wi];
        for (int k = 0; k < w->npad; k++) {
            if (!touchable(w, k)) continue;
            PG_V3 c = pad_centre(w, k, 0.0f);
            float R = SH_R[w->set] * w->lay * w->pk;
            float lim = fmaxf(R * capt, 17.0f);
            float d = hypotf(q.x - c.x, q.y - c.y);
            if (d > lim || d / lim >= bs) continue;
            bs = d / lim; bw = wi; bk = k;
        }
    }
    if (bw < 0) return false;
    const Wheel *w = &g_w[bw];
    PG_V3 c0 = pad_centre(w, bk, 0.0f);
    float tf = t / 950.0f;                                       /* lead: where will it be when the ball arrives */
    PG_V3 c1 = pad_centre(w, bk, tf);
    float R = SH_R[w->set] * w->lay * w->pk, ox = q.x - c0.x, oy = q.y - c0.y, l = hypotf(ox, oy), cap = 0.45f * R;
    if (l > cap) { ox *= cap / l; oy *= cap / l; }
    *hit = pg_v3(c1.x + ox, c1.y + oy, WZ_PAD + 2.0f);
    return true;
}

static PG_V3 hint(void)
{
    float bd = 1e30f;
    PG_V3 best = pg_v3(0, WY, WZ_PAD + 4.0f);
    for (int wi = 0; wi < NW; wi++) {
        const Wheel *w = &g_w[wi];
        for (int k = 0; k < w->npad; k++) {
            if (!touchable(w, k)) continue;
            PG_V3 c = pad_centre(w, k, 0.0f);
            float d = c.x * c.x + 0.6f * (c.y - WY) * (c.y - WY);
            if (d < bd) { bd = d; best = pg_v3(c.x, c.y, WZ_PAD + 4.0f); }
        }
    }
    return best;
}

/* ------------------------------------------------------------------ drawing */
static void draw_pad(const Wheel *w, int k, float L)
{
    const Pad *p = &w->p[k];
    PG_V3 H;
    float th, ps;
    pad_pose(w, k, 0.0f, &H, &th, &ps);
    (void)L;
    float idle = 0.05f * sinf(g_clock * 1.6f + p->ph);
    PG_M4 m = m_mul4(m_t(H.x, H.y, H.z), pg_m4_rot_z(th - PG_PI * 0.5f), pg_m4_mul(pg_m4_rot_x(p->tilt + idle), pg_m4_rot_y(p->phi)), pg_m4_scale(ps, ps, ps));
    bool gold = p->kind == PK_GOLD && p->state == PS_UP;
    PG_Tex tex = gold ? t_gold : t_pad[w->set];
    mw_mesh(g_pad[w->set], tex, &m, pg_rgb(255, 255, 255), 0);
    if (gold && g_active) {
        PG_V3 c = pad_centre(w, k, 0.0f);
        float a = 0.5f + 0.5f * sinf(g_clock * 2.4f + p->ph);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(c.x, c.y, c.z + 4.0f), 62.0f * ps, 62.0f * ps, 0, pg_rgba(255, 210, 90, (uint8_t)(70 + 70 * a)), PG3D_ADDITIVE);
        for (int s = 0; s < 2; s++) {
            float ph = g_clock * 2.0f + (float)s * 3.1f + p->ph, aa = 0.35f + 0.65f * (0.5f + 0.5f * sinf(ph));
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(c.x + (s ? 7.0f : -6.0f) * ps, c.y + (s ? -3.0f : 6.0f) * ps, c.z + 3.0f), 9.0f * aa + 3.0f, 9.0f * aa + 3.0f, g_clock * 0.4f + (float)s, pg_rgba(255, 244, 180, (uint8_t)(220 * aa)), PG3D_ADDITIVE);
        }
    }
}

static void draw_wheel(const Wheel *w, int wi, bool active)
{
    (void)wi;
    float L = wheel_L(w);
    if (L < 0.03f) return;
    float cx, cy, s = wheel_sway(w);
    wheel_centre(w, &cx, &cy);
    PG_Tex paint = mw_tex(MW_TEX_PAINT);
    PG_M4 m;
    /* stand: tapering red board behind, foot board, the black motor box offset to the left of the hub */
    float hgt = fmaxf(cy - 23.0f * L - TABLE_Y - 2.0f, 1.0f);
    m = m_mul3(m_t(w->x, TABLE_Y + 2.0f, WZ_STAND), pg_m4_scale(L, hgt, L), pg_m4_identity());
    mw_mesh(g_slab, paint, &m, C(212, 30, 38), 0);
    m = m_mul3(m_t(w->x, TABLE_Y + 3.0f * L, -190.0f), pg_m4_scale(L, L, L), pg_m4_identity());
    mw_mesh(g_foot, paint, &m, C(190, 24, 32), 0);
    m = m_mul3(m_t(cx - 7.0f * L, cy, WZ_BOX), pg_m4_rot_z(s + w->jig), pg_m4_scale(L, L, L));
    mw_mesh(g_boxm, mw_tex(MW_TEX_CANVAS), &m, C(34, 34, 40), 0);
    /* hub */
    float R = HUB_R * L;
    m = m_mul3(m_t(cx, cy, WZ_HUB), pg_m4_rot_z(w->ang + s), pg_m4_scale(R, R, R));
    mw_mesh(g_hub, t_hub, &m, pg_rgb(255, 255, 255), 0);
    /* arms, necks, paddles */
    for (int k = 0; k < w->npad; k++) {
        float a = w->ang + s + (float)k * PG_TAU / (float)w->npad;
        float rc = 21.5f * L;
        m = m_mul3(m_t(cx + rc * cosf(a), cy + rc * sinf(a), WZ_ARM), pg_m4_rot_z(a - PG_PI * 0.5f), pg_m4_scale(L, 19.0f / 17.0f * L, L));
        mw_mesh(g_arm, t_arm, &m, pg_rgb(255, 255, 255), 0);
        if (!active) continue;
        float rn_ = 30.5f * L;
        m = m_mul3(m_t(cx + rn_ * cosf(a), cy + rn_ * sinf(a), (WZ_ARM + WZ_PAD) * 0.5f), pg_m4_rot_z(a - PG_PI * 0.5f), pg_m4_scale(L, L, L));
        mw_mesh(g_neck, mw_tex(MW_TEX_METAL), &m, C(170, 172, 186), 0);
        draw_pad(w, k, L);
    }
    /* hub lamps between the arms: slow breathing, a chase while the wheel celebrates */
    if (active) {
        for (int i = 0; i < 6; i++) {
            float a = w->ang + s + ((float)i + 0.5f) * PG_TAU / 6.0f;
            float lv = 0.62f + 0.38f * sinf(g_clock * 1.3f + (float)i + (float)wi);
            if (w->celeb > 0) lv = 0.5f + 0.5f * sinf(g_clock * 13.0f - (float)i * 1.05f);
            PG_V3 p = pg_v3(cx + 0.78f * R * cosf(a), cy + 0.78f * R * sinf(a), WZ_HUB + 3.4f * L);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 4.4f * L, 4.4f * L, 0, pg_rgba((uint8_t)(255 * (0.7f + 0.3f * lv)), (uint8_t)(226 * (0.6f + 0.4f * lv)), (uint8_t)(140 * (0.5f + 0.5f * lv)), 255), PG3D_UNLIT);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 15.0f * L, 15.0f * L, 0, pg_rgba(255, 200, 110, (uint8_t)(w->celeb > 0 ? 150 * lv : 70 * lv)), PG3D_ADDITIVE);
        }
    }
}

static void draw_crate(float sc)
{
    if (sc < 0.04f) return;
    PG_M4 m = m_mul3(m_t(0, TABLE_Y + 9.0f * sc, -142.0f), pg_m4_scale(sc, sc, sc), pg_m4_identity());
    mw_mesh(g_crate, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 224, 200), 0);
    for (int i = 0; i < 3; i++) {                                    /* spare paddles leaning in the crate */
        int set = i == 1 ? g_w[1].set : g_w[0].set;
        float ang = (float)(i - 1) * 0.42f;
        m = m_mul4(m_t(-9.0f * sc + 9.0f * sc * (float)i, TABLE_Y + 15.0f * sc, -142.0f), pg_m4_rot_z(-ang), pg_m4_rot_x(-0.2f), pg_m4_scale(0.62f * sc, 0.62f * sc, 0.62f * sc));
        mw_mesh(g_pad[set], t_pad[set], &m, pg_rgb(255, 255, 255), 0);
    }
    mw_shadow(0, TABLE_Y + 0.4f, -142.0f, 24.0f * sc, 0.55f);
}

static void draw_backdrop(bool active)
{
    PG_M4 m = m_t(0, 0, CURT_Z);
    mw_mesh(g_curt, t_curt, &m, pg_rgb(255, 255, 255), PG3D_BG);
    if (active) {                                                    /* paddle shadows on the curtain, seen along the camera ray */
        float s = (CAM_EZ - CURT_Z) / (CAM_EZ - WZ_PAD);
        for (int wi = 0; wi < NW; wi++) {
            const Wheel *w = &g_w[wi];
            if (w->sz < 0.05f) continue;
            for (int k = 0; k < w->npad; k++) {
                PG_V3 c = pad_centre(w, k, 0.0f);
                float sz = 36.0f * w->lay * w->pk * s;
                mw_sprite(pg3d_builtin(PG3D_TEX_SHADOW), pg_v3(CAM_EX + (c.x - CAM_EX) * s + 7.0f, CAM_EY + (c.y - CAM_EY) * s - 8.0f, CURT_Z + 6.0f), sz, sz, 0, pg_rgba(0, 0, 0, 150), PG3D_BG | PG3D_UNLIT);
            }
        }
    }
}

static void draw_table(void)
{
    PG_M4 m = m_t(0, TABLE_Y + 0.15f, -178.0f);
    mw_mesh(g_table, mw_tex(MW_TEX_CANVAS), &m, C(30, 28, 34), PG3D_BG);
}

static void draw(bool active)
{
    draw_backdrop(active);
    draw_table();
    for (int wi = 0; wi < NW; wi++) {
        const Wheel *w = &g_w[wi];
        float L = wheel_L(w);
        if (L < 0.03f) continue;
        mw_shadow(w->x, TABLE_Y + 0.3f, -190.0f, 52.0f * L, 0.6f);
    }
    draw_crate(crate_scale());
    for (int wi = 0; wi < NW; wi++) {
        const Wheel *w = &g_w[wi];
        if (active) { draw_wheel(w, wi, true); continue; }
        /* the street version: boards, hub and paddles as flat sprites */
        float L = wheel_L(w);
        if (L < 0.03f) continue;
        float cx, cy;
        wheel_centre(w, &cx, &cy);
        draw_wheel(w, wi, false);
        for (int k = 0; k < w->npad; k++) {
            PG_V3 c = pad_centre(w, k, 0.0f);
            float sz = 30.0f * L * w->pk;
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(c.x, c.y, WZ_PAD), sz, sz, 0, w->p[k].state == PS_DN ? C(50, 46, 56) : SH_COL[w->set], 0);
        }
    }
}

static void enter(void) {}

const MwBooth mw_booth_gallery = {
    "gallery",
    { { 200, 36, 40, 255 }, { 245, 240, 225, 255 }, { 70, 14, 30, 255 }, { 250, 200, 40, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 132, 100 }, { 0, 150, -380 }, 36.0f }
};

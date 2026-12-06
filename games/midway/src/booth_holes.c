/* booth_holes.c - FEED THE ANIMALS (a painted-frame "toss through the holes" game).
 *
 * The real thing: a big printed vinyl board on a pipe frame, bright cartoon scene, a few big round holes cut in it,
 * kids toss soft things through them.  Ours: a 270 x 162 cm painted board (six 128 px panels painted at init) with five
 * chunky animals whose open mouths are the holes: hippo, whale, frog, lion and a pelican.  Each hole has a raised
 * lips ring, a dark cavity behind it, 3D eyes that follow the ball and blink, a plaque with three tummy tokens and a
 * net bag under the board where swallowed balls collect.
 *
 * Play: a ball through a hole is eaten: lips gulp, eyes squeeze shut happily, a funny two-tone gulp, a token lights.
 * A ball that hits the painted board bounces off with a hollow thud and the nearest animal blinks.  When every animal
 * has eaten three: prize, then they all burp a star, the tokens reset and the next round starts.
 * Rounds (twist = round % 5, scene = (round / 5) % 3 : day, sunset, night with fireflies):
 *   0 all mouths open   1 mouths open and shut in turn (3 s rhythm)   2 one animal wears a golden crown (fills two)
 *   3 a small mouse hole opens low in the middle (a bonus feeds the hungriest animal)
 *   4 the pelican's beak is shut but a wicker basket swings slowly in front of it
 *
 * Booth space, cm.  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define BZ        (-170.0f)             /* front face of the board */
#define BOARD_X   135.0f
#define BOARD_TOP 218.0f
#define TXS       1.42222f              /* painted pixels per cm */
#define BIG_W     384
#define BIG_H     230
#define BOARD_BOT (BOARD_TOP - (float)BIG_H / TXS)
#define NA        5
#define HOLE_R    26.5f
#define MOUSE_R   15.0f
#define MOUSE_X   0.0f
#define MOUSE_Y   103.0f
#define MAXSW     10
#define NETSLOTS  6
#define NFLY      14

enum { A_HIPPO, A_WHALE, A_FROG, A_LION, A_PELICAN };
enum { PH_PLAY, PH_WIN, PH_BURP };

typedef struct { float cx, cy; PG_Color lip; float edx, edy, er; int fish; } Def;
static const Def DEF[NA] = {
    { -94.0f, 168.0f, { 214, 96, 150, 255 }, 17.0f, 38.0f, 8.0f, 0 },    /* hippo   */
    { -56.0f, 110.0f, { 28, 74, 178, 255 },   27.0f, 26.0f, 7.0f, 1 },    /* whale   */
    { 0.0f, 168.0f, { 52, 160, 62, 255 },     19.0f, 38.0f, 10.0f, 0 },   /* frog    */
    { 94.0f, 168.0f, { 232, 122, 28, 255 },  15.0f, 37.0f, 7.5f, 0 },    /* lion    */
    { 56.0f, 110.0f, { 255, 190, 40, 255 },   16.0f, 37.0f, 7.0f, 1 },    /* pelican */
};

typedef struct {
    float closed;                     /* mouth lid 0 open .. 1 shut (rhythm) */
    float gulp_t, gulp_amp;           /* seconds since the last gulp, +1 squash / -1 pop open */
    float happy;                      /* eyes squeezed shut, seconds left */
    float blink, blink_in;            /* blink in progress (s left), countdown to the next one */
    float lx, ly;                     /* pupil offset, cm */
    float startle;                    /* looks at the last impact */
    int   fed;                        /* 0..3 tokens lit */
    float pop[3];                     /* token pop animation 1..0 */
    int   net_n;                      /* balls in the net */
    uint8_t net_col[NETSLOTS];
    float net_w, net_wv;              /* net squash wobble */
    float burp_in;                    /* >0 countdown to this animal's burp */
    float ph;
} An;

typedef struct { bool live; int a; float t, wait; PG_V3 p0; int col; float fy; float vy; bool bonus; } Sw;

static An    g_an[NA];
static Sw    g_sw[MAXSW];
static PG_Mesh *g_sph, *g_torus, *g_tube, *g_tube_cap, *g_bag, *g_basket, *g_cone, *g_band, *g_cover, *g_panel;
static PG_Mesh *g_torus_lo, *g_bar_h, *g_bar_v, *g_post, *g_plaque, *g_rail, *g_mtorus;
static PG_Tex t_pan[6], t_net, t_tok;

static float g_clock;
static bool  g_active;
static int   g_round, g_phase;
static float g_phase_t, g_since;
static float g_tint_k, g_tint_to;           /* 0 day 1 sunset 2 night (smoothed) */
static int   g_crown;                       /* animal index or -1 */
static float g_crown_t;                     /* drop-in animation 0..1 */
static float g_cover_s;                     /* mouse hole cover scale 1 shut .. 0 open */
static bool  g_mouse_on;
static float g_mouse_peek, g_mouse_chew;
static float g_bk;                          /* pelican basket 0 away .. 1 in front of the beak */
static bool  g_bk_on;
static bool  g_rhythm;
static float g_rh;                          /* rhythm blend 0..1 */
static float g_gulp2_in;                    /* second gulp tone countdown */
static float g_gulp2_f;
static float g_thud_cool;
static PG_V3 g_look;                        /* last interesting spot for the eyes */
static float g_look_t;
static float g_blow_in;

/* ------------------------------------------------------------------ helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rn(int x, int y, uint32_t s) { return (float)(hsh(x, y, s) & 0xFFFF) / 65535.0f; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_M4 m_trs(PG_V3 p, float rz, float sx, float sy, float sz)
{
    return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_z(rz), pg_m4_scale(sx, sy, sz)));
}

/* ------------------------------------------------------------------ painting (all in pixels of the big board image) */
static float PX(float cm) { return (cm + BOARD_X) * TXS; }
static float PY(float cm) { return (BOARD_TOP - cm) * TXS; }
static float PS(float cm) { return cm * TXS; }

static void px_over(PG_Image *im, int x, int y, float r, float g, float b, float a)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || a <= 0.0f) return;
    uint32_t *p = &im->px[y * im->w + x];
    float dr = (float)((*p >> 16) & 255), dg = (float)((*p >> 8) & 255), db = (float)(*p & 255);
    a = a > 1 ? 1 : a;
    dr += (clampf(r, 0, 255) - dr) * a; dg += (clampf(g, 0, 255) - dg) * a; db += (clampf(b, 0, 255) - db) * a;
    *p = PG_ARGB(255, (uint32_t)dr, (uint32_t)dg, (uint32_t)db);
}

/* a shaded ellipse (cm) with a dark outline of `ol` cm; shade 0 flat .. 1 round */
static void blob(PG_Image *im, float cxc, float cyc, float rxc, float ryc, int r, int g, int b, float ol, float shade)
{
    float cx = PX(cxc), cy = PY(cyc), rx = PS(rxc), ry = PS(ryc), m = fminf(rx, ry), olp = PS(ol);
    int x0 = (int)floorf(cx - rx - 2), x1 = (int)ceilf(cx + rx + 2), y0 = (int)floorf(cy - ry - 2), y1 = (int)ceilf(cy + ry + 2);
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++) {
            float nx = ((float)i + 0.5f - cx) / rx, ny = ((float)j + 0.5f - cy) / ry;
            float d = sqrtf(nx * nx + ny * ny);
            float edge = (1.0f - d) * m;
            float a = clampf(edge + 0.5f, 0, 1);
            if (a <= 0) continue;
            float nz = sqrtf(fmaxf(0.0f, 1.0f - d * d));
            float L = -0.42f * nx - 0.55f * ny + 0.72f * nz;
            float k = (1.0f - shade) + shade * (0.60f + 0.58f * L);
            if (olp > 0 && edge < olp) k *= 0.40f;
            px_over(im, i, j, (float)r * k, (float)g * k, (float)b * k, a);
        }
}
static void line_cm(PG_Image *im, float x0, float y0, float x1, float y1, float th, uint32_t argb)
{
    pg_img_line(im, PX(x0), PY(y0), PX(x1), PY(y1), PS(th), argb);
}
static void disc_cm(PG_Image *im, float x, float y, float r, uint32_t argb) { pg_img_disc(im, PX(x), PY(y), PS(r), argb); }

static void cloud(PG_Image *im, float x, float y, float s)
{
    static const float o[5][3] = { { 0, 0, 1.0f }, { -11, -2, 0.78f }, { 11, -3, 0.82f }, { -4, 4, 0.8f }, { 6, 4, 0.7f } };
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 5; i++) {
            float rr = 10.0f * s * o[i][2];
            if (pass == 0) blob(im, x + o[i][0] * s, y + o[i][1] * s - 1.5f * s, rr * 1.04f, rr * 0.92f, 160, 196, 238, 0, 0.0f);
            else blob(im, x + o[i][0] * s, y + o[i][1] * s, rr, rr * 0.9f, 252, 252, 255, 0, 0.35f);
        }
}

static void leaf(PG_Image *im, float bx, float by, float ang, float len, int r, int g, int b)
{
    float x = bx, y = by, a = ang;
    for (int k = 0; k < 7; k++) {
        float nx = x + cosf(a) * len / 7.0f, ny = y + sinf(a) * len / 7.0f;
        float w = 9.0f * sinf(PG_PI * (0.2f + 0.8f * (float)k / 7.0f)) + 1.0f;
        line_cm(im, x, y, nx, ny, w + 1.6f, PG_ARGB(255, r / 3, g / 3, b / 3));
        line_cm(im, x, y, nx, ny, w, PG_ARGB(255, r, g, b));
        line_cm(im, x, y, nx, ny, w * 0.25f, PG_ARGB(255, r * 6 / 5 > 255 ? 255 : r * 6 / 5, g * 6 / 5 > 255 ? 255 : g * 6 / 5, b * 6 / 5 > 255 ? 255 : b * 6 / 5));
        x = nx; y = ny; a += 0.11f;
    }
}

static void hole_paint(PG_Image *im, float cx, float cy, float R)
{
    blob(im, cx, cy, R + 1.6f, R + 1.6f, 70, 30, 40, 0, 0.0f);
    pg_img_gradient_radial(im, PX(cx), PY(cy), PS(R), PG_ARGB(255, 4, 0, 10), PG_ARGB(255, 58, 22, 46));
}

static void paint_board(PG_Image *im)
{
    /* sky */
    for (int j = 0; j < BIG_H; j++)
        for (int i = 0; i < BIG_W; i++) {
            float y = BOARD_TOP - ((float)j + 0.5f) / TXS;
            float t = clampf((y - 96.0f) / 122.0f, 0, 1);
            float r, g, b;
            if (t > 0.45f) { float u = (t - 0.45f) / 0.55f; r = lerpf(120, 34, u); g = lerpf(200, 98, u); b = lerpf(252, 224, u); }
            else { float u = t / 0.45f; r = lerpf(255, 120, u); g = lerpf(226, 200, u); b = lerpf(140, 252, u); }
            im->px[j * im->w + i] = PG_ARGB(255, (uint32_t)r, (uint32_t)g, (uint32_t)b);
        }
    /* sunburst rays from behind the middle */
    pg_img_star(im, PX(0), PY(150), PS(260), PS(38), 22, 0.1f, PG_ARGB(70, 255, 246, 170));
    pg_img_star(im, PX(0), PY(150), PS(260), PS(50), 22, 0.1f + PG_PI / 22.0f, PG_ARGB(40, 255, 255, 255));
    cloud(im, -118, 205, 1.15f); cloud(im, 112, 208, 1.0f); cloud(im, 52, 190, 0.7f); cloud(im, -52, 192, 0.65f);
    /* ground: sea on the left, grass and jungle on the right */
    for (int j = 0; j < BIG_H; j++)
        for (int i = 0; i < BIG_W; i++) {
            float x = ((float)i + 0.5f) / TXS - BOARD_X, y = BOARD_TOP - ((float)j + 0.5f) / TXS;
            float hz = 118.0f + 9.0f * sinf(x * 0.05f + 0.8f) + 4.0f * sinf(x * 0.13f);
            if (y > hz) continue;
            float dep = clampf((hz - y) / 70.0f, 0, 1);
            float r, g, b;
            float edge = 4.0f * sinf(y * 0.21f) + 3.0f * sinf(y * 0.5f + 1.0f);
            if (x < -6.0f + edge) {
                r = lerpf(46, 8, dep); g = lerpf(168, 78, dep); b = lerpf(228, 170, dep);
                float w = sinf(y * 0.62f + x * 0.07f + 1.6f * sinf(x * 0.11f));
                float w2 = sinf(y * 1.1f - x * 0.09f);
                if (w > 0.90f) { r += 120; g += 80; b += 40; }
                else if (w2 > 0.96f) { r += 40; g += 40; b += 30; }
            } else {
                r = lerpf(120, 24, dep); g = lerpf(206, 112, dep); b = lerpf(70, 48, dep);
                float bl = rn(i, j, 3);
                if (bl > 0.86f) { r *= 0.8f; g *= 0.88f; b *= 0.8f; }
                else if (bl < 0.1f) { r += 22; g += 22; b += 8; }
            }
            im->px[j * im->w + i] = PG_ARGB(255, (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
        }
    /* jungle leaves and a palm on the right, bubbles in the sea */
    leaf(im, 126, 52, 2.2f, 52, 28, 150, 52); leaf(im, 128, 56, 3.5f, 46, 40, 176, 70);
    leaf(im, 100, 50, 4.4f, 50, 24, 130, 60); leaf(im, 112, 50, 3.0f, 56, 54, 190, 60);
    leaf(im, -128, 56, 5.2f, 38, 30, 150, 70);
    for (int k = 0; k < 14; k++) {
        float bx = -130.0f + 9.0f * (float)k + 3.0f * sinf((float)k * 2.3f), by = 62.0f + 14.0f * fabsf(sinf((float)k * 1.7f));
        if (bx > -22.0f) continue;
        pg_img_ring(im, PX(bx), PY(by), PS(1.8f + 0.5f * (float)(k & 1)), 1.2f, PG_ARGB(190, 230, 250, 255));
    }
    /* corner starbursts (the loud print look) */
    pg_img_star(im, PX(-126), PY(204), PS(30), PS(15), 12, 0.2f, PG_ARGB(255, 238, 110, 20));
    pg_img_star(im, PX(-126), PY(204), PS(25), PS(13), 12, 0.2f, PG_ARGB(255, 255, 226, 60));
    pg_img_star(im, PX(126), PY(206), PS(30), PS(15), 12, 0.5f, PG_ARGB(255, 238, 110, 20));
    pg_img_star(im, PX(126), PY(206), PS(25), PS(13), 12, 0.5f, PG_ARGB(255, 255, 226, 60));
    /* a few painted fish and fruit around the animals */
    static const float fish[4][3] = { { -124, 88, 0 }, { -120, 134, 1 }, { 124, 130, 2 }, { -8, 130, 3 } };
    for (int k = 0; k < 4; k++) {
        float fx = fish[k][0], fy = fish[k][1];
        if (k < 2) {
            blob(im, fx, fy, 6.5f, 3.4f, 255, 190, 40, 0.5f, 0.8f);
            line_cm(im, fx + 5, fy, fx + 10, fy + 3.5f, 2.2f, PG_ARGB(255, 255, 160, 30)); line_cm(im, fx + 5, fy, fx + 10, fy - 3.5f, 2.2f, PG_ARGB(255, 255, 160, 30));
            disc_cm(im, fx - 3.2f, fy + 0.8f, 0.9f, PG_ARGB(255, 20, 20, 40));
        } else {
            blob(im, fx, fy, 4.5f, 4.5f, k == 2 ? 236 : 255, k == 2 ? 50 : 220, k == 2 ? 50 : 40, 0.5f, 0.9f);
            line_cm(im, fx, fy + 4, fx + 1.5f, fy + 7, 1.0f, PG_ARGB(255, 90, 60, 30));
            blob(im, fx + 2.5f, fy + 6.2f, 2.8f, 1.5f, 70, 190, 70, 0, 0.5f);
        }
    }

    /* ---- the animals: top row first, the lower row paints over them */
    { /* hippo */
        float cx = DEF[A_HIPPO].cx, cy = DEF[A_HIPPO].cy;
        for (int s = -1; s <= 1; s += 2) {
            blob(im, cx + 29.0f * (float)s, cy + 28.0f, 10, 10, 124, 100, 176, 1.0f, 0.8f);
            blob(im, cx + 29.0f * (float)s, cy + 28.0f, 6, 6, 232, 130, 172, 0, 0.6f);
        }
        blob(im, cx, cy + 2, 42, 40, 140, 114, 196, 1.2f, 0.85f);
        blob(im, cx, cy - 5, 37, 31, 182, 156, 228, 0, 0.55f);
        for (int s = -1; s <= 1; s += 2) {
            blob(im, cx + 9.0f * (float)s, cy + 24, 3.4f, 2.6f, 74, 40, 104, 0, 0.3f);
            blob(im, cx + 27.0f * (float)s, cy - 6, 7, 5.5f, 242, 142, 174, 0, 0.5f);
        }
    }
    { /* frog */
        float cx = DEF[A_FROG].cx, cy = DEF[A_FROG].cy;
        for (int s = -1; s <= 1; s += 2) blob(im, cx + 20.0f * (float)s, cy + 34, 14, 12, 96, 206, 80, 1.1f, 0.85f);
        blob(im, cx, cy, 43, 37, 78, 188, 68, 1.2f, 0.85f);
        blob(im, cx, cy - 15, 32, 16, 190, 236, 120, 0, 0.5f);
        static const float sp[6][3] = { { -31, 14, 3.4f }, { -35, -2, 2.4f }, { 31, 15, 3.6f }, { 35, 1, 2.4f }, { -20, 24, 2.2f }, { 22, 25, 2.4f } };
        for (int k = 0; k < 6; k++) blob(im, cx + sp[k][0], cy + sp[k][1], sp[k][2], sp[k][2] * 0.8f, 40, 130, 50, 0, 0.3f);
        for (int s = -1; s <= 1; s += 2) blob(im, cx + 31.0f * (float)s, cy - 8, 6, 4.5f, 246, 150, 150, 0, 0.5f);
    }
    { /* lion */
        float cx = DEF[A_LION].cx, cy = DEF[A_LION].cy;
        pg_img_star(im, PX(cx), PY(cy), PS(46), PS(37), 18, 0.0f, PG_ARGB(255, 120, 50, 12));
        pg_img_star(im, PX(cx), PY(cy), PS(44), PS(35), 18, 0.17f, PG_ARGB(255, 196, 88, 18));
        pg_img_star(im, PX(cx), PY(cy), PS(41), PS(33), 18, 0.0f, PG_ARGB(255, 232, 126, 28));
        for (int s = -1; s <= 1; s += 2) {
            blob(im, cx + 29.0f * (float)s, cy + 30, 8.5f, 8.5f, 244, 190, 90, 1.0f, 0.8f);
            blob(im, cx + 29.0f * (float)s, cy + 30, 4.5f, 4.5f, 220, 110, 100, 0, 0.5f);
        }
        blob(im, cx, cy, 34, 32, 252, 198, 86, 1.2f, 0.8f);
        blob(im, cx, cy - 8, 26, 19, 255, 232, 164, 0, 0.5f);
        blob(im, cx, cy + 19, 6.5f, 4.6f, 206, 66, 78, 0.6f, 0.7f);
        for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 3; k++) disc_cm(im, cx + (12.0f + 4.0f * (float)k) * (float)s, cy - 16 - 2.0f * (float)k + (float)(k & 1), 0.9f, PG_ARGB(255, 120, 70, 40));
    }
    { /* whale */
        float cx = DEF[A_WHALE].cx, cy = DEF[A_WHALE].cy;
        /* tail fluke, left, and a fin, right */
        blob(im, cx - 41, cy + 24, 11, 6, 30, 90, 196, 1.0f, 0.8f); blob(im, cx - 33, cy + 33, 11, 6, 30, 90, 196, 1.0f, 0.8f);
        blob(im, cx + 41, cy - 8, 11, 6, 30, 90, 196, 1.0f, 0.8f);
        blob(im, cx, cy + 1, 42, 39, 44, 108, 214, 1.2f, 0.85f);
        blob(im, cx, cy - 15, 34, 22, 204, 234, 252, 0, 0.5f);
        for (int k = 0; k < 4; k++) line_cm(im, cx - 12 + 8.0f * (float)k, cy - 6 - 3.0f * (float)(k & 1), cx - 12 + 8.0f * (float)k, cy - 24, 0.9f, PG_ARGB(255, 130, 176, 220));
        /* water spout */
        for (int k = -2; k <= 2; k++) line_cm(im, cx + (float)k * 1.2f, cy + 38, cx + (float)k * 4.4f, cy + 52 - fabsf((float)k) * 2.2f, 1.5f, PG_ARGB(235, 236, 250, 255));
        disc_cm(im, cx - 10, cy + 53, 1.8f, PG_ARGB(235, 236, 250, 255)); disc_cm(im, cx + 10, cy + 53, 1.8f, PG_ARGB(235, 236, 250, 255));
        for (int s = -1; s <= 1; s += 2) blob(im, cx + 32.0f * (float)s, cy - 6, 5.5f, 4, 250, 150, 170, 0, 0.5f);
    }
    { /* pelican: white head, huge orange beak, the hole is the pouch */
        float cx = DEF[A_PELICAN].cx, cy = DEF[A_PELICAN].cy;
        blob(im, cx, cy + 8, 40, 40, 248, 248, 250, 1.2f, 0.7f);
        for (int k = -2; k <= 2; k++) blob(im, cx + 9.0f * (float)k, cy + 44 - 2.0f * fabsf((float)k), 5.0f, 8.0f - fabsf((float)k), 238, 240, 248, 0.8f, 0.6f);
        blob(im, cx, cy - 6, 41, 34, 246, 164, 28, 1.3f, 0.85f);
        blob(im, cx, cy - 13, 32, 22, 255, 206, 84, 0, 0.5f);
        line_cm(im, cx - 36, cy + 8, cx + 36, cy + 8, 1.4f, PG_ARGB(255, 168, 86, 12));
        blob(im, cx, cy - 36, 22, 10, 255, 255, 255, 0, 0.4f);
    }
    /* the holes */
    for (int i = 0; i < NA; i++) hole_paint(im, DEF[i].cx, DEF[i].cy, HOLE_R);
    /* hippo teeth hang from the top lip */
    for (int s = -1; s <= 1; s += 2) blob(im, DEF[A_HIPPO].cx + 8.0f * (float)s, DEF[A_HIPPO].cy + HOLE_R - 5.0f, 4.6f, 5.6f, 252, 250, 240, 0.5f, 0.6f);
    /* the mouse hole between the two lower animals */
    blob(im, MOUSE_X, MOUSE_Y, MOUSE_R + 5.0f, MOUSE_R + 5.0f, 120, 78, 40, 0.8f, 0.8f);
    hole_paint(im, MOUSE_X, MOUSE_Y, MOUSE_R);
    blob(im, MOUSE_X, MOUSE_Y - MOUSE_R - 6.0f, 6, 3, 90, 190, 70, 0, 0.5f);
    /* border: red with a yellow inner line */
    pg_img_frame(im, 0, 0, BIG_W, BIG_H, 4, PG_ARGB(255, 198, 32, 40));
    pg_img_frame(im, 4, 4, BIG_W - 8, BIG_H - 8, 2, PG_ARGB(255, 252, 212, 60));
    pg_img_noise(im, 5, 77);
}

static PG_Tex slice(const PG_Image *big, int c, int r)
{
    int w = 128, h = r == 0 ? 128 : BIG_H - 128;
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) im->px[y * w + x] = big->px[(r * 128 + y) * big->w + c * 128 + x];
    return finish(im);
}

static PG_Tex paint_net(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_ARGB(70, 40, 24, 30));
    for (int k = -64; k < 128; k += 16) {
        pg_img_line(im, (float)k, 0, (float)k + 64.0f, 64, 2.4f, PG_ARGB(255, 250, 238, 196));
        pg_img_line(im, (float)k + 64.0f, 0, (float)k, 64, 2.4f, PG_ARGB(255, 250, 238, 196));
    }
    return finish(im);
}

static PG_Tex paint_token(void)               /* left: a glossy round fruit, right: a fish; white-ish, tint it */
{
    PG_Image *im = pg_img_new(64, 32, 0x00FFFFFFu);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float nx = ((float)x + 0.5f - 16.0f) / 13.5f, ny = ((float)y + 0.5f - 17.0f) / 13.5f;
            float d = sqrtf(nx * nx + ny * ny);
            float a = clampf((1.0f - d) * 7.0f, 0, 1);
            if (a <= 0) continue;
            float L = clampf(-0.45f * nx - 0.55f * ny + 0.7f * sqrtf(fmaxf(0, 1 - d * d)), 0, 1);
            float k = 0.45f + 0.55f * L;
            if (d > 0.82f) k *= 0.6f;
            float hl = expf(-(powf((nx + 0.38f) / 0.25f, 2.0f) + powf((ny + 0.42f) / 0.2f, 2.0f)));
            float c = clampf(k * 255.0f + hl * 90.0f, 0, 255);
            im->px[y * 64 + x] = PG_ARGB((uint32_t)(a * 255.0f), (uint32_t)c, (uint32_t)c, (uint32_t)c);
        }
    for (int y = 0; y < 32; y++)
        for (int x = 32; x < 64; x++) {
            float fx = ((float)x + 0.5f - 44.0f) / 11.0f, fy = ((float)y + 0.5f - 16.0f) / 7.5f;
            float d = sqrtf(fx * fx + fy * fy);
            float a = clampf((1.0f - d) * 6.0f, 0, 1);
            float tx = (float)x + 0.5f - 54.0f, ty = (float)y + 0.5f - 16.0f;
            if (tx > 0 && fabsf(ty) < tx * 0.95f && tx < 8.0f) a = 1.0f;       /* tail */
            if (a <= 0) continue;
            float L = clampf(0.55f - 0.55f * fy, 0, 1);
            float c = clampf((0.5f + 0.5f * L) * 255.0f, 0, 255);
            if (d > 0.8f && tx < 0) c *= 0.65f;
            if (fx < -0.62f && fabsf(fy + 0.15f) < 0.2f) c = 20.0f;               /* eye */
            im->px[y * 64 + x] = PG_ARGB((uint32_t)(a * 255.0f), (uint32_t)c, (uint32_t)c, (uint32_t)c);
        }
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_panel(float w, float h, int nx, int ny)
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * (ny + 1), nx * ny * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = -w * 0.5f + w * (float)i / (float)nx; v->y = h * 0.5f - h * (float)j / (float)ny; v->z = 0;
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

/* the dark cavity: a cone frustum from radius 1 at z=0 to 0.78 at z=-0.5, inward normals, plus a back disc (unit scale = R) */
#define TUBE_N 12
static PG_Mesh *make_tube(void)
{
    PG_Mesh *m = pg_mesh_new(TUBE_N * 2, TUBE_N * 6);
    int ii = 0;
    for (int i = 0; i < TUBE_N; i++) {
        float a = PG_TAU * (float)i / (float)TUBE_N, ca = cosf(a), sa = sinf(a);
        PG_Vertex *f = &m->v[i * 2], *b = &m->v[i * 2 + 1];
        f->x = ca; f->y = sa; f->z = 0; b->x = ca * 0.78f; b->y = sa * 0.78f; b->z = -0.5f;
        f->nx = -ca; f->ny = -sa; f->nz = 0.2f; b->nx = -ca; b->ny = -sa; b->nz = 0.2f;
        f->u = b->u = (float)i / (float)TUBE_N; f->v = 0; b->v = 1;
        f->c = pg_rgb(92, 40, 64); b->c = pg_rgb(10, 3, 16);
    }
    for (int i = 0; i < TUBE_N; i++) {
        int n = (i + 1) % TUBE_N;
        int a = i * 2, b = i * 2 + 1, c = n * 2, d = n * 2 + 1;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
    }
    m->nv = TUBE_N * 2; m->ni = ii;
    return m;
}
static PG_Mesh *make_tube_cap(void)
{
    PG_Mesh *m = pg_mesh_new(TUBE_N + 1, TUBE_N * 3);
    m->v[0] = (PG_Vertex){ 0, 0, -0.5f, 0, 0, 1, 0.5f, 0.5f, { 4, 1, 8, 255 } };
    int ii = 0;
    for (int i = 0; i < TUBE_N; i++) {
        float a = PG_TAU * (float)i / (float)TUBE_N;
        m->v[i + 1] = (PG_Vertex){ cosf(a) * 0.78f, sinf(a) * 0.78f, -0.5f, 0, 0, 1, 0.5f, 0.5f, { 8, 2, 14, 255 } };
    }
    for (int i = 0; i < TUBE_N; i++) { m->idx[ii++] = 0; m->idx[ii++] = (uint16_t)(i + 1); m->idx[ii++] = (uint16_t)((i + 1) % TUBE_N + 1); }
    m->nv = TUBE_N + 1; m->ni = ii;
    return m;
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_sph, &g_torus, &g_torus_lo, &g_tube, &g_tube_cap, &g_bag, &g_basket, &g_cone, &g_band, &g_cover, &g_panel, &g_bar_h, &g_bar_v, &g_post, &g_plaque, &g_rail, &g_mtorus };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

static void start_round(int round, bool instant);

static void init(void)
{
    PG_Image *big = pg_img_new(BIG_W, BIG_H, 0xFF000000u);
    paint_board(big);
    for (int r = 0; r < 2; r++) for (int c = 0; c < 3; c++) t_pan[r * 3 + c] = slice(big, c, r);
    pg_img_free(big);
    t_net = paint_net(); t_tok = paint_token();

    g_sph = pg_mesh_sphere(1.0f, 8, 5);
    g_torus = pg_mesh_torus(HOLE_R + 2.6f, 3.3f, 16, 5);
    g_torus_lo = pg_mesh_torus(HOLE_R + 2.6f, 3.6f, 10, 4);
    g_mtorus = pg_mesh_torus(MOUSE_R + 2.2f, 2.4f, 10, 5);
    g_tube = make_tube(); g_tube_cap = make_tube_cap();
    {
        static const float bag[] = { 0.01f, -37.0f, 6.0f, -34.0f, 12.5f, -25.0f, 16.0f, -12.0f, 16.0f, -3.0f, 14.0f, 0.0f };
        g_bag = mw_mesh_lathe(bag, 6, 9, false, false);
        static const float bk[] = { 0.01f, 0.0f, 9.0f, 1.0f, 15.0f, 6.0f, 19.0f, 13.0f, 21.0f, 18.0f, 19.5f, 18.5f };
        g_basket = mw_mesh_lathe(bk, 6, 12, true, false);
        static const float bd[] = { 9.5f, 0.0f, 10.8f, 3.0f, 10.8f, 6.0f };
        g_band = mw_mesh_lathe(bd, 3, 10, false, false);
    }
    g_cone = pg_mesh_cone(2.4f, 3.6f, 6);
    g_cover = pg_mesh_cylinder(MOUSE_R + 4.0f, 1.2f, 14);
    g_panel = make_panel(90.0f, 90.0f, 3, 3);
    g_bar_h = pg_mesh_bevel_box(141.0f, 3.2f, 3.4f, 1.2f);
    g_bar_v = pg_mesh_bevel_box(3.2f, (BOARD_TOP - BOARD_BOT) * 0.5f + 3.0f, 3.4f, 1.2f);
    g_post = pg_mesh_bevel_box(3.4f, 110.0f, 3.4f, 1.0f);
    g_plaque = pg_mesh_bevel_box(19.0f, 6.0f, 2.0f, 1.2f);
    g_rail = pg_mesh_bevel_box(133.0f, 2.2f, 3.0f, 1.0f);
    memset(g_an, 0, sizeof g_an); memset(g_sw, 0, sizeof g_sw);
    for (int i = 0; i < NA; i++) { g_an[i].blink_in = 1.5f + 1.3f * (float)i; g_an[i].ph = 1.7f * (float)i; }
    g_clock = 0; g_round = 0; g_phase = PH_PLAY; g_active = false;
    g_tint_k = 0; g_tint_to = 0; g_crown = -1; g_cover_s = 1; g_bk = 0;
    start_round(0, true);
}

/* ------------------------------------------------------------------ rounds */
static void start_round(int round, bool instant)
{
    int tw = round % 5, scene = (round / 5) % 3;
    g_tint_to = (float)scene;
    if (instant) g_tint_k = g_tint_to;
    g_rhythm = tw == 1;
    g_mouse_on = tw == 3;
    g_bk_on = tw == 4;
    g_crown = tw == 2 ? ((round / 5) % 2 == 0 ? A_WHALE : A_FROG) : -1;
    g_crown_t = instant ? 1.0f : 0.0f;
    if (instant) { g_cover_s = g_mouse_on ? 0.0f : 1.0f; g_bk = g_bk_on ? 1.0f : 0.0f; g_rh = g_rhythm ? 1.0f : 0.0f; }
    for (int i = 0; i < NA; i++) { g_an[i].fed = 0; g_an[i].pop[0] = g_an[i].pop[1] = g_an[i].pop[2] = 0; }
    g_phase = PH_PLAY; g_phase_t = 0; g_since = 0;
}

static float rhythm_closed(int i)             /* 3 s cycle, each animal shifted by 0.6 s, shut for the last ~1.1 s */
{
    float ph = fmodf(g_clock + 3.0f - 0.6f * (float)i, 3.0f);
    float open = sstep(0.0f, 0.3f, ph) * (1.0f - sstep(1.9f, 2.25f, ph));
    return 1.0f - open;
}
static float bk_x(float t) { return DEF[A_PELICAN].cx + 21.0f * sinf(t * 1.15f); }

static float mouth_closed(int i)              /* the lid used by the physics (not the gulp squash) */
{
    return g_an[i].closed;
}

/* ------------------------------------------------------------------ eating */
static int hungriest(void)
{
    int best = -1, bf = 99;
    for (int i = 0; i < NA; i++) {
        if (g_an[i].fed >= 3) continue;
        if (g_an[i].closed > 0.6f && !(i == A_PELICAN && g_bk > 0.85f)) continue;
        if (g_an[i].fed < bf) { bf = g_an[i].fed; best = i; }
    }
    if (best >= 0) return best;
    for (int i = 0; i < NA; i++) if (g_an[i].fed < bf) { bf = g_an[i].fed; best = i; }
    return best >= 0 ? best : 0;
}

static void add_fed(int a, int n)
{
    An *an = &g_an[a];
    for (int k = 0; k < n; k++)
        if (an->fed < 3) { an->pop[an->fed] = 1.0f; an->fed++; }
}

static void swallow(int a, MwBall *b, bool bonus)
{
    PG_V3 mouth = bonus ? pg_v3(MOUSE_X, MOUSE_Y, BZ + 14) : pg_v3(DEF[a].cx, DEF[a].cy, BZ + 16);
    for (int i = 0; i < MAXSW; i++) {
        if (g_sw[i].live) continue;
        Sw *s = &g_sw[i];
        memset(s, 0, sizeof *s);
        s->live = true; s->a = a; s->p0 = pg_v3(b->p.x, b->p.y, BZ); s->col = b->color & 3; s->bonus = bonus;
        s->wait = 0.30f + 0.04f * (float)(i & 3);
        break;
    }
    b->live = false;
    g_since = 0;
    g_look = mouth; g_look_t = 2.0f;
    if (bonus) {
        int h = hungriest();
        add_fed(h, 1);
        g_an[h].happy = 0.9f; g_an[h].gulp_t = 0; g_an[h].gulp_amp = -1;
        g_mouse_chew = 1.0f;
        mw_cheer(pg_v3(MOUSE_X, MOUSE_Y + 12, BZ + 16));
        mw_fx_stars(pg_v3(DEF[h].cx, DEF[h].cy, BZ + 20), 8, C(255, 226, 90));
        mw_fx_confetti(pg_v3(MOUSE_X, MOUSE_Y + 8, BZ + 16), 12);
        pg_sfx_squish(0.16f, 1.5f);
        pg_tone(PG_WAVE_TRI, 520.0f, 760.0f, 90.0f, 0.14f);
        return;
    }
    An *an = &g_an[a];
    bool crown = a == g_crown;
    add_fed(a, crown ? 2 : 1);
    an->gulp_t = 0; an->gulp_amp = 1; an->happy = 1.0f;
    mw_cheer(mouth);
    mw_fx_puff(pg_v3(mouth.x, mouth.y, mouth.z + 4), 20.0f, C(255, 236, 200));
    if (crown) { mw_fx_confetti(mouth, 34); mw_fx_stars(mouth, 12, C(255, 214, 80)); }
    pg_tone(PG_WAVE_SINE, 210.0f + 12.0f * (float)a, 120.0f, 130.0f, 0.30f);
    g_gulp2_in = 0.15f; g_gulp2_f = 150.0f + 8.0f * (float)a;
    pg_sfx_squish(0.18f, 0.75f);
}

static void startle_near(float x, float y)
{
    int best = 0;
    float bd = 1e30f;
    for (int i = 0; i < NA; i++) {
        float d = (DEF[i].cx - x) * (DEF[i].cx - x) + (DEF[i].cy - y) * (DEF[i].cy - y);
        if (d < bd) { bd = d; best = i; }
    }
    g_an[best].startle = 1.0f; g_an[best].blink = 0.2f;
    g_look = pg_v3(x, y, BZ); g_look_t = 1.2f;
}

/* ------------------------------------------------------------------ ball collision and aiming */
static void ball(MwBall *b, float dt)
{
    if (!b->live || b->held) return;
    if (b->p.z > BZ + 60.0f || b->p.z < BZ - 30.0f) return;
    float prev = b->p.z - b->v.z * dt;
    bool crossing = b->v.z < 0 && prev > BZ && b->p.z <= BZ;

    /* the pelican's swinging basket (its beak is shut that round): a hit when the ball drops into its mouth */
    if (g_bk > 0.85f && b->v.z < 0 && prev > BZ + 14.0f && b->p.z <= BZ + 14.0f) {
        float bx = bk_x(g_clock), dx = b->p.x - bx, dy = b->p.y - (DEF[A_PELICAN].cy - 2.0f);
        if (dx * dx + dy * dy < 15.0f * 15.0f) { swallow(A_PELICAN, b, false); return; }
    }

    bool skip_box = false;
    for (int i = 0; i <= NA; i++) {
        float cx, cy, R;
        bool open;
        if (i < NA) {
            cx = DEF[i].cx; cy = DEF[i].cy; R = HOLE_R;
            open = mouth_closed(i) < 0.5f && !(i == A_PELICAN && g_bk_on);
        } else { cx = MOUSE_X; cy = MOUSE_Y; R = MOUSE_R; open = g_mouse_on && g_cover_s < 0.2f; }
        if (!open) continue;
        float dx = b->p.x - cx, dy = b->p.y - cy, d = sqrtf(dx * dx + dy * dy);
        if (b->v.z < 0 && b->p.z > BZ - 0.01f && b->p.z < BZ + 26.0f && d < R * 1.25f && d > R * 0.3f) {      /* the lips funnel it in */
            b->p.x -= dx * 0.17f; b->p.y -= dy * 0.17f;
            dx = b->p.x - cx; dy = b->p.y - cy; d = sqrtf(dx * dx + dy * dy);
        }
        if (d < R * 0.9f) {
            skip_box = true;
            if (crossing) { swallow(i < NA ? i : 0, b, i == NA); return; }
        }
    }
    if (!skip_box) {
        PG_V3 imp;
        if (mw_ball_vs_box(b, pg_v3(-BOARD_X - 4.0f, BOARD_BOT - 2.0f, BZ - 8.0f), pg_v3(BOARD_X + 4.0f, BOARD_TOP + 3.0f, BZ), 0.42f, &imp)) {
            float sp = pg_v3_len(imp);
            if (sp > 60.0f && g_thud_cool <= 0) {
                g_thud_cool = 0.1f;
                pg_sfx_thud(clampf(sp / 900.0f, 0.12f, 0.4f));
                mw_snd_knock_wood(sp * 0.5f);
                startle_near(b->p.x, b->p.y);
            }
        } else if (crossing) {                    /* mismatch between funnel and crossing: never tunnel through the print */
            b->p.z = BZ + b->r; b->v.z = -b->v.z * 0.4f; b->hits++;
        }
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (rd.z > -0.05f) return false;
    float t;
    if (!mw_ray_plane_z(ro, rd, BZ, &t)) return false;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
    float best = 1e30f;
    PG_V3 bh = pg_v3(0, 0, 0);
    bool found = false;
    for (int i = 0; i <= NA; i++) {
        float cx, cy, R, lim;
        if (i < NA) { cx = DEF[i].cx; cy = DEF[i].cy; R = HOLE_R; lim = 1.25f; }
        else { if (!(g_mouse_on && g_cover_s < 0.3f)) continue; cx = MOUSE_X; cy = MOUSE_Y; R = MOUSE_R; lim = 1.7f; }
        float dx = q.x - cx, dy = q.y - cy, d = sqrtf(dx * dx + dy * dy);
        if (d > R * lim) continue;
        float score = d / R + ((i < NA && (g_an[i].closed > 0.5f || (i == A_PELICAN && g_bk_on))) ? 0.45f : 0.0f);
        if (score >= best) continue;
        float l = d, mx = 0.55f * R;
        if (l > mx) { dx *= mx / l; dy *= mx / l; }
        best = score; found = true;
        bh = pg_v3(cx + dx, cy + dy, BZ - 6.0f);
    }
    if (g_bk > 0.85f) {                                   /* the basket: aim where it WILL be when the ball arrives */
        float t2;
        if (mw_ray_plane_z(ro, rd, BZ + 14.0f, &t2)) {
            PG_V3 q2 = pg_v3_add(ro, pg_v3_scale(rd, t2));
            float bx = bk_x(g_clock), by = DEF[A_PELICAN].cy - 2.0f;
            float dx = q2.x - bx, dy = q2.y - by, d = sqrtf(dx * dx + dy * dy);
            if (d < 36.0f) {
                float tf = clampf((t2 - 45.0f) / 950.0f, 0.25f, 0.6f);
                float score = d / 20.0f * 0.8f;
                if (score < best) {
                    float l = d, mx = 8.0f;
                    if (l > mx) { dx *= mx / l; dy *= mx / l; }
                    best = score; found = true;
                    bh = pg_v3(bk_x(g_clock + tf) + dx, by + dy, BZ + 11.0f);
                }
            }
        }
    }
    if (!found) return false;
    *hit = bh;
    return true;
}

static PG_V3 hint(void)
{
    int h = hungriest();
    if (h == A_PELICAN && g_bk > 0.85f) return pg_v3(bk_x(g_clock + 0.3f), DEF[h].cy, BZ + 24.0f);
    return pg_v3(DEF[h].cx, DEF[h].cy, BZ + 12.0f);
}

/* ------------------------------------------------------------------ update */
static float tint_val(float k, int ch)
{
    static const float T[3][3] = { { 255, 255, 255 }, { 255, 200, 160 }, { 128, 142, 232 } };
    int i = (int)floorf(clampf(k, 0, 1.999f));
    float f = k - (float)i;
    return lerpf(T[i][ch], T[i + 1 > 2 ? 2 : i + 1][ch], f);
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (g_thud_cool > 0) g_thud_cool -= dt;
    if (g_look_t > 0) g_look_t -= dt;
    g_tint_k += clampf(g_tint_to - g_tint_k, -0.5f * dt, 0.5f * dt);
    g_cover_s += clampf((g_mouse_on ? 0.0f : 1.0f) - g_cover_s, -1.8f * dt, 1.8f * dt);
    g_bk += clampf((g_bk_on ? 1.0f : 0.0f) - g_bk, -0.7f * dt, 0.7f * dt);
    g_rh += clampf((g_rhythm ? 1.0f : 0.0f) - g_rh, -0.8f * dt, 0.8f * dt);
    if (g_crown_t < 1.0f) g_crown_t = clampf(g_crown_t + dt * 0.9f, 0, 1);
    g_mouse_peek = clampf(g_mouse_peek + (g_mouse_on && g_cover_s < 0.3f ? 1.5f : -1.5f) * dt, 0, 1);
    if (g_mouse_chew > 0) g_mouse_chew -= dt;
    if (g_gulp2_in > 0) { g_gulp2_in -= dt; if (g_gulp2_in <= 0 && active) pg_tone(PG_WAVE_SINE, g_gulp2_f, 82.0f, 150.0f, 0.26f); }

    /* where do the eyes look: the nearest ball in front of the board, else the last event, else a slow wander */
    PG_V3 tgt = pg_v3(0, 140, BZ);
    bool have = false;
    MwBall *bl = mw_balls();
    float bd = 1e30f;
    for (int k = 0; k < MW_MAX_BALLS; k++) {
        if (!bl[k].live || bl[k].p.z < BZ || bl[k].p.z > BZ + 220.0f) continue;
        float d = bl[k].p.z - BZ;
        if (d < bd) { bd = d; tgt = bl[k].p; have = true; }
    }
    if (!have && g_look_t > 0) { tgt = g_look; have = true; }
    for (int i = 0; i < NA; i++) {
        An *a = &g_an[i];
        float lx = 0, ly = 0;
        if (have) {
            lx = clampf((tgt.x - DEF[i].cx) / 45.0f, -1, 1) * 2.3f;
            ly = clampf((tgt.y - DEF[i].cy - 30.0f) / 45.0f, -1, 1) * 1.8f;
        } else {
            lx = 1.6f * sinf(g_clock * 0.5f + a->ph); ly = 0.9f * sinf(g_clock * 0.37f + a->ph * 1.3f);
        }
        a->lx += (lx - a->lx) * clampf(9.0f * dt, 0, 1); a->ly += (ly - a->ly) * clampf(9.0f * dt, 0, 1);
        if (a->blink > 0) a->blink -= dt;
        a->blink_in -= dt;
        if (a->blink_in <= 0) { a->blink = 0.17f; a->blink_in = 2.6f + 3.4f * pg_randf(); }
        if (a->happy > 0) a->happy -= dt;
        if (a->startle > 0) a->startle -= dt;
        a->gulp_t += dt;
        for (int k = 0; k < 3; k++) if (a->pop[k] > 0) a->pop[k] = clampf(a->pop[k] - 1.8f * dt, 0, 1);
        a->net_wv += (-60.0f * a->net_w - 3.2f * a->net_wv) * dt; a->net_w += a->net_wv * dt;
        float tc = 0.0f;
        if (g_rh > 0.001f) tc = g_rh * rhythm_closed(i);
        if (i == A_PELICAN && g_bk_on) tc = 1.0f;
        a->closed += clampf(tc - a->closed, -4.0f * dt, 4.0f * dt);
        if (a->burp_in > 0) {
            a->burp_in -= dt;
            if (a->burp_in <= 0 && active) {
                a->gulp_t = 0; a->gulp_amp = -1; a->happy = 0.8f;
                PG_V3 m = pg_v3(DEF[i].cx, DEF[i].cy, BZ + 16.0f);
                mw_fx_stars(m, 7, C(255, 230, 110));
                mw_fx_puff(pg_v3(m.x, m.y, m.z + 4), 24.0f, C(255, 246, 220));
                pg_tone(PG_WAVE_TRI, 120.0f, 70.0f, 150.0f, 0.16f);
                a->net_n = 0; a->net_wv += 5.0f;
            }
        }
    }

    /* swallowed balls: inside the cavity, then the drop into the net */
    for (int i = 0; i < MAXSW; i++) {
        Sw *s = &g_sw[i];
        if (!s->live) continue;
        s->t += dt;
        float top = BOARD_BOT - 1.0f, land = top - 31.0f + 5.0f * (float)(g_an[s->a].net_n > 5 ? 5 : g_an[s->a].net_n) * 0.2f;
        if (s->t > s->wait) {
            if (s->fy == 0) { s->fy = top; s->vy = -30.0f; }
            s->vy += MW_GRAVITY * dt; s->fy += s->vy * dt;
            if (s->fy <= land) {
                An *a = &g_an[s->a];
                if (a->net_n < NETSLOTS) a->net_col[a->net_n] = (uint8_t)s->col;
                a->net_n++; a->net_wv += 4.0f;
                s->live = false;
                if (active) pg_sfx_tap(0.12f);
            }
        }
    }

    if (!active) return;

    switch (g_phase) {
    case PH_PLAY: {
        g_since += dt;
        bool all = true;
        for (int i = 0; i < NA; i++) if (g_an[i].fed < 3) all = false;
        if (all) {
            g_phase = PH_WIN; g_phase_t = 0;
            mw_prize(pg_v3(0, 150, BZ + 40.0f));
        }
        if (g_blow_in > 0) g_blow_in -= dt;
        else {
            g_blow_in = 6.0f + 3.0f * pg_randf();
            mw_fx_puff(pg_v3(DEF[A_WHALE].cx, DEF[A_WHALE].cy + 50.0f, BZ + 6.0f), 16.0f, C(210, 240, 255));
        }
        break; }
    case PH_WIN:
        g_phase_t += dt;
        if (g_phase_t > 1.2f && (!mw_prize_busy() || g_phase_t > 9.0f)) {
            g_phase = PH_BURP; g_phase_t = 0;
            for (int i = 0; i < NA; i++) g_an[i].burp_in = 0.05f + 0.16f * (float)i;
        }
        break;
    case PH_BURP:
        g_phase_t += dt;
        if (g_phase_t > 1.3f) { g_round++; start_round(g_round, false); }
        break;
    default: break;
    }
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

static PG_Color board_tint(void)
{
    return pg_rgb((uint8_t)tint_val(g_tint_k, 0), (uint8_t)tint_val(g_tint_k, 1), (uint8_t)tint_val(g_tint_k, 2));
}

static void draw_board(void)
{
    PG_Color tint = board_tint();
    for (int r = 0; r < 2; r++)
        for (int c = 0; c < 3; c++) {
            float h = r == 0 ? 128.0f / TXS : (float)(BIG_H - 128) / TXS;
            float cy = r == 0 ? BOARD_TOP - h * 0.5f : BOARD_TOP - 128.0f / TXS - h * 0.5f;
            PG_M4 m = pg_m4_mul(pg_m4_translate(-90.0f + 90.0f * (float)c, cy, BZ), pg_m4_scale(1.0f, h / 90.0f, 1.0f));
            mw_mesh(g_panel, t_pan[r * 3 + c], &m, tint, PG3D_BG);
        }
}

static void draw_frame(bool detail)
{
    PG_Color red = C(206, 40, 46), yel = C(250, 204, 60);
    float mid = (BOARD_TOP + BOARD_BOT) * 0.5f;
    PG_M4 m;
    m = pg_m4_translate(0, BOARD_TOP + 1.0f, BZ + 0.5f); mw_mesh(g_bar_h, mw_tex(MW_TEX_PAINT), &m, red, 0);
    m = pg_m4_translate(0, BOARD_BOT - 1.0f, BZ + 0.5f); mw_mesh(g_bar_h, mw_tex(MW_TEX_PAINT), &m, red, 0);
    m = pg_m4_translate(-BOARD_X - 1.5f, mid, BZ + 0.5f); mw_mesh(g_bar_v, mw_tex(MW_TEX_PAINT), &m, yel, 0);
    m = pg_m4_translate(BOARD_X + 1.5f, mid, BZ + 0.5f); mw_mesh(g_bar_v, mw_tex(MW_TEX_PAINT), &m, yel, 0);
    m = pg_m4_translate(-146.0f, 110.0f, BZ - 7.0f); mw_mesh(g_post, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 230, 210), 0);
    m = pg_m4_translate(146.0f, 110.0f, BZ - 7.0f); mw_mesh(g_post, mw_tex(MW_TEX_WOOD_DARK), &m, C(255, 230, 210), 0);
    if (detail) {
        for (int i = 0; i < 9; i++) {
            float k = 0.8f + 0.2f * sinf(g_clock * 1.5f + (float)i * 0.7f);
            PG_V3 p = pg_v3(-128.0f + 32.0f * (float)i, BOARD_TOP + 4.6f, BZ + 4.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 5.0f, 5.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(220 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT);
        }
        mw_shadow(-146.0f, 0.5f, BZ - 4.0f, 10.0f, 0.4f); mw_shadow(146.0f, 0.5f, BZ - 4.0f, 10.0f, 0.4f);
    }
}

static void draw_eye(int i, int side, float tint_dim)
{
    const Def *d = &DEF[i];
    const An *a = &g_an[i];
    float sx = side ? 1.0f : -1.0f;
    float er = d->er;
    float ex = d->cx + sx * d->edx, ey = d->cy + d->edy;
    float open = 1.0f;
    if (a->blink > 0) open = 1.0f - 0.9f * sinf(PG_PI * clampf(1.0f - a->blink / 0.17f, 0, 1));
    if (a->happy > 0) open = fminf(open, 0.16f + (a->happy < 0.25f ? 0.84f * (1.0f - a->happy / 0.25f) : 0.0f));
    float bob = 0.5f * sinf(g_clock * 1.7f + a->ph);
    PG_V3 c = pg_v3(ex, ey + bob, BZ + er * 0.85f);
    PG_M4 m = m_trs(c, 0, er, er * open, er);
    int tw = (int)(tint_dim * 255);
    PG_Color wc = pg_rgb((uint8_t)(250 * tint_dim), (uint8_t)(250 * tint_dim), (uint8_t)(244 * tint_dim));
    (void)tw;
    mw_mesh(g_sph, mw_tex(MW_TEX_RUBBER), &m, wc, 0);
    if (open > 0.3f) {
        float px = a->lx * (er / 7.0f), py = a->ly * (er / 7.0f) * open;
        float nr = er * 0.46f;
        PG_V3 p = pg_v3(c.x + px, c.y + py, c.z + sqrtf(fmaxf(er * er - px * px - py * py, 2.0f)) + 0.5f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, nr * 2.0f, nr * 2.0f * open, 0, C(16, 16, 30), PG3D_UNLIT);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(p.x - nr * 0.35f, p.y + nr * 0.35f * open, p.z + 0.4f), nr * 0.7f, nr * 0.7f * open, 0, C(255, 255, 255), PG3D_UNLIT);
    } else {
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(c.x, c.y, c.z + er * 0.95f), er * 2.0f, 1.6f, 0, C(40, 20, 30), PG3D_UNLIT);
    }
}

static void draw_animal(int i, bool detail)
{
    const Def *d = &DEF[i];
    const An *a = &g_an[i];
    PG_Color tc = board_tint();
    float dim = clampf((float)tc.r / 255.0f * 0.4f + (float)tc.g / 255.0f * 0.4f + (float)tc.b / 255.0f * 0.2f, 0.55f, 1.0f);
    float cx = d->cx, cy = d->cy;
    /* gulp squash: +1 closes the lips for a moment, -1 pops them open (a burp) */
    float sq = expf(-5.5f * a->gulp_t) * cosf(15.0f * a->gulp_t) * a->gulp_amp;
    float breathe = 1.0f + 0.02f * sinf(g_clock * 1.6f + a->ph);
    PG_Color lip = pg_rgb((uint8_t)(d->lip.r * dim), (uint8_t)(d->lip.g * dim), (uint8_t)(d->lip.b * dim));
    /* cavity */
    PG_M4 mt = pg_m4_mul(pg_m4_translate(cx, cy, BZ), pg_m4_scale(HOLE_R, HOLE_R, HOLE_R));
    mw_mesh(g_tube, pg3d_white(), &mt, pg_rgb(255, 255, 255), PG3D_UNLIT | PG3D_TWOSIDED);
    mw_mesh(g_tube_cap, pg3d_white(), &mt, pg_rgb(255, 255, 255), PG3D_UNLIT | PG3D_TWOSIDED);
    /* lid: a flat ellipse that shuts the mouth from the middle (rhythm) or squeezes it (gulp) */
    float lid = fmaxf(a->closed, clampf(sq, 0, 1) * 0.62f);
    if (lid > 0.02f) {
        PG_M4 ml = pg_m4_mul(pg_m4_translate(cx, cy, BZ + 0.4f), pg_m4_scale(HOLE_R * 1.02f, HOLE_R * 1.02f * lid, 1.3f));
        mw_mesh(g_sph, mw_tex(MW_TEX_RUBBER), &ml, lip, 0);
        if (lid > 0.9f) {
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(cx, cy, BZ + 2.2f), HOLE_R * 1.7f, 1.8f, 0, pg_rgb((uint8_t)(70 * dim), 20, 30), PG3D_UNLIT);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(cx - HOLE_R * 0.9f, cy, BZ + 2.2f), 3.0f, 3.0f, 0, pg_rgb((uint8_t)(70 * dim), 20, 30), PG3D_UNLIT);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(cx + HOLE_R * 0.9f, cy, BZ + 2.2f), 3.0f, 3.0f, 0, pg_rgb((uint8_t)(70 * dim), 20, 30), PG3D_UNLIT);
        }
    }
    /* lips ring */
    {
        float sy = (1.0f - 0.26f * clampf(sq, -1, 1)) * breathe, sx = (1.0f + 0.07f * clampf(sq, -1, 1)) * breathe;
        PG_M4 m = pg_m4_mul(pg_m4_translate(cx, cy, BZ + 2.4f), pg_m4_mul(pg_m4_scale(sx, sy, 1.0f), pg_m4_rot_x(PG_PI * 0.5f)));
        mw_mesh(g_torus, mw_tex(MW_TEX_RUBBER), &m, lip, 0);
        mw_shine(pg_v3(cx - 14.0f, cy + HOLE_R * 0.86f, BZ + 6.0f), 5.5f, 0.35f);
    }
    draw_eye(i, 0, dim); draw_eye(i, 1, dim);
    /* plaque with three tummy tokens */
    {
        float py = cy - HOLE_R - 14.0f;
        PG_M4 m = pg_m4_translate(cx, py, BZ + 1.8f);
        mw_mesh(g_plaque, mw_tex(MW_TEX_WOOD_DARK), &m, pg_rgb((uint8_t)(255 * dim), (uint8_t)(220 * dim), (uint8_t)(190 * dim)), 0);
        for (int k = 0; k < 3; k++) {
            float tx = cx + 12.5f * (float)(k - 1);
            bool lit = k < a->fed;
            float pop = a->pop[k];
            float s = 10.5f * (1.0f + 0.55f * sinf(PG_PI * (1.0f - pop)) * (pop > 0 ? 1.0f : 0.0f));
            PG_Tex tex = t_tok;
            tex.u1 = tex.u0 + (tex.u1 - tex.u0) * 0.5f;
            if (d->fish) { float w = (t_tok.u1 - t_tok.u0) * 0.5f; tex.u0 = t_tok.u0 + w; tex.u1 = t_tok.u1; }
            PG_Color col = lit ? d->lip : C(54, 44, 56);
            if (lit && (i == A_HIPPO || i == A_FROG)) col = i == A_HIPPO ? C(255, 96, 140) : C(120, 236, 70);
            if (lit && (i == A_WHALE || i == A_PELICAN)) col = i == A_WHALE ? C(90, 190, 255) : C(255, 214, 60);
            if (lit && i == A_LION) col = C(255, 150, 40);
            if (lit) { col.r = (uint8_t)(col.r * dim); col.g = (uint8_t)(col.g * dim); col.b = (uint8_t)(col.b * dim); }
            float fs = d->fish ? 1.45f : 1.0f;
            mw_sprite(tex, pg_v3(tx, py + 0.4f, BZ + 4.2f), s * fs, s * fs, 0, col, PG3D_UNLIT);
            if (lit && detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tx, py, BZ + 4.0f), s * 1.7f, s * 1.7f, 0, pg_rgba(col.r, col.g, col.b, (uint8_t)(70 + 90 * pop)), PG3D_ADDITIVE);
        }
    }
    if (g_crown == i) {                       /* the golden crown drops onto the head between the eyes */
        float drop = (1.0f - sstep(0.0f, 1.0f, g_crown_t)) * 70.0f;
        float bob = 0.6f * sinf(g_clock * 2.0f);
        PG_V3 p = pg_v3(cx, cy + d->edy + 3.0f + drop + bob, BZ + 7.0f);
        const float K = 1.6f;
        PG_M4 m = m_trs(p, 0.06f * sinf(g_clock * 1.3f), K, K, K);
        mw_mesh(g_band, mw_tex(MW_TEX_METAL), &m, C(255, 214, 70), PG3D_TWOSIDED);
        for (int k = 0; k < 5; k++) {
            float ang = (-0.5f + 0.25f * (float)k) * 2.0f;
            PG_M4 mc = pg_m4_mul(m, pg_m4_translate(sinf(ang) * 9.6f, 7.7f, cosf(ang) * 4.0f));
            mw_mesh(g_cone, mw_tex(MW_TEX_METAL), &mc, C(255, 214, 70), 0);
        }
        PG_V3 sp = pg_v3(p.x, p.y + 3.0f * K, p.z + 8.0f);
        float tw = 0.6f + 0.4f * sinf(g_clock * 2.4f);
        mw_sprite(pg3d_builtin(PG3D_TEX_STAR), sp, 7.0f + 3.0f * tw, 7.0f + 3.0f * tw, g_clock * 0.5f, C(255, 80, 90), PG3D_UNLIT);
        if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 30.0f, 30.0f, 0, pg_rgba(255, 220, 110, (uint8_t)(70 + 40 * tw)), PG3D_ADDITIVE);
    }
}

static void draw_nets(bool detail)
{
    for (int i = 0; i < NA; i++) {
        const An *a = &g_an[i];
        float x = DEF[i].cx;
        float fill = clampf((float)a->net_n / 6.0f, 0, 1);
        float sy = 1.0f + 0.10f * fill - 0.10f * a->net_w, sx = 1.0f + 0.14f * fill + 0.07f * a->net_w;
        float sway = 0.03f * sinf(g_clock * 1.1f + a->ph) + 0.02f * a->net_wv * 0.05f;
        PG_M4 m = pg_m4_mul(pg_m4_translate(x, BOARD_BOT - 1.0f, BZ - 3.0f), pg_m4_mul(pg_m4_rot_z(sway), pg_m4_scale(sx, sy, sx)));
        PG_Color nc = pg_rgb(255, 238, 196);
        int n = a->net_n < NETSLOTS ? a->net_n : NETSLOTS;
        if (detail) {
            static const float ox[NETSLOTS] = { -5.0f, 5.0f, 0.0f, -9.0f, 9.0f, 0.0f }, oy[NETSLOTS] = { -29.0f, -29.0f, -22.0f, -21.0f, -21.0f, -13.5f };
            static const uint8_t bc[4][3] = { { 236, 52, 46 }, { 48, 112, 240 }, { 255, 200, 30 }, { 50, 190, 90 } };
            for (int k = 0; k < n; k++) {
                PG_V3 p = pg_m4_apply(&m, pg_v3(ox[k], oy[k], 0.0f));
                const uint8_t *c = bc[a->net_col[k] & 3];
                mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(p.x, p.y, p.z + 1.0f), 13.0f, 13.0f, 0, pg_rgb(c[0], c[1], c[2]), 0);
            }
        }
        mw_mesh(g_bag, t_net, &m, nc, PG3D_TWOSIDED);
    }
}

static void draw_swallowed(void)
{
    static const uint8_t bc[4][3] = { { 236, 52, 46 }, { 48, 112, 240 }, { 255, 200, 30 }, { 50, 190, 90 } };
    for (int i = 0; i < MAXSW; i++) {
        const Sw *s = &g_sw[i];
        if (!s->live) continue;
        const uint8_t *c = bc[s->col & 3];
        if (s->t < 0.2f) {                      /* sinking into the dark mouth */
            float u = s->t / 0.2f;
            float ccx = s->bonus ? MOUSE_X : DEF[s->a].cx, ccy = s->bonus ? MOUSE_Y : DEF[s->a].cy;
            PG_V3 p = pg_v3(lerpf(s->p0.x, ccx, 0.6f * u), lerpf(s->p0.y, ccy, 0.6f * u), BZ - 2.0f - 9.0f * u);
            float r = MW_BALL_R * (1.0f - 0.45f * u);
            float k = 1.0f - 0.85f * u;
            PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_scale(r, r, r));
            mw_mesh(g_sph, mw_tex(MW_TEX_RUBBER), &m, pg_rgb((uint8_t)(c[0] * k), (uint8_t)(c[1] * k), (uint8_t)(c[2] * k)), 0);
        } else if (s->fy != 0) {                 /* falling out of the chute into the net */
            float x = s->bonus ? DEF[A_PELICAN].cx : DEF[s->a].cx;
            if (s->bonus) continue;
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(x, s->fy, BZ - 1.0f), 13.0f, 13.0f, 0, pg_rgb(c[0], c[1], c[2]), 0);
        }
    }
}

static void draw_mouse(bool detail)
{
    PG_Color tc = board_tint();
    float dim = clampf((float)tc.g / 255.0f, 0.4f, 1.0f);
    float cs = g_cover_s;
    if (cs > 0.02f) {                           /* the cheese-wheel hatch: spins and shrinks open */
        float rot = cs * 3.2f;
        PG_M4 m = pg_m4_mul(pg_m4_translate(MOUSE_X, MOUSE_Y, BZ + 1.5f), pg_m4_mul(pg_m4_rot_z(rot), pg_m4_mul(pg_m4_scale(cs, cs, 1.0f), pg_m4_rot_x(PG_PI * 0.5f))));
        mw_mesh(g_cover, mw_tex(MW_TEX_PAINT), &m, pg_rgb((uint8_t)(255 * dim), (uint8_t)(206 * dim), (uint8_t)(70 * dim)), 0);
        if (cs > 0.25f) {
            static const float hx[4] = { -7.0f, 6.0f, 1.0f, 9.0f }, hy[4] = { 6.0f, 8.0f, -6.0f, -3.0f }, hr[4] = { 3.4f, 2.4f, 3.0f, 1.8f };
            for (int k = 0; k < 4; k++) {
                float cr = cosf(rot), sr = sinf(rot);
                float px = (hx[k] * cr - hy[k] * sr) * cs, py = (hx[k] * sr + hy[k] * cr) * cs;
                mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(MOUSE_X + px, MOUSE_Y + py, BZ + 3.0f), hr[k] * 2.0f * cs, hr[k] * 2.0f * cs, 0, pg_rgb((uint8_t)(190 * dim), (uint8_t)(130 * dim), (uint8_t)(20 * dim)), PG3D_UNLIT);
            }
        }
    }
    if (cs < 0.7f) {
        PG_M4 m = pg_m4_mul(pg_m4_translate(MOUSE_X, MOUSE_Y, BZ + 2.0f), pg_m4_mul(pg_m4_scale(1, 1, 1), pg_m4_rot_x(PG_PI * 0.5f)));
        mw_mesh(g_mtorus, mw_tex(MW_TEX_WOOD_DARK), &m, pg_rgb((uint8_t)(255 * dim), (uint8_t)(220 * dim), (uint8_t)(190 * dim)), 0);
        PG_M4 mt = pg_m4_mul(pg_m4_translate(MOUSE_X, MOUSE_Y, BZ), pg_m4_scale(MOUSE_R, MOUSE_R, MOUSE_R));
        mw_mesh(g_tube, pg3d_white(), &mt, pg_rgb(255, 255, 255), PG3D_UNLIT | PG3D_TWOSIDED);
        mw_mesh(g_tube_cap, pg3d_white(), &mt, pg_rgb(255, 255, 255), PG3D_UNLIT | PG3D_TWOSIDED);
    }
    if (g_mouse_peek > 0.02f && detail) {       /* a mouse peeks out of its hole, nibbling when fed */
        float pk = sstep(0.0f, 1.0f, g_mouse_peek);
        float chew = g_mouse_chew > 0 ? 0.8f * sinf(g_clock * 22.0f) : 0.0f;
        float by = MOUSE_Y - 4.0f + 3.0f * (1.0f - pk) - 0.6f * sinf(g_clock * 2.0f);
        PG_V3 h = pg_v3(MOUSE_X, by, BZ + 3.5f);
        PG_Color gr = pg_rgb((uint8_t)(168 * dim), (uint8_t)(166 * dim), (uint8_t)(178 * dim));
        PG_M4 m = m_trs(h, 0, 6.8f, 6.0f + chew * 0.2f, 6.0f);
        mw_mesh(g_sph, mw_tex(MW_TEX_FELT), &m, gr, 0);
        for (int s = -1; s <= 1; s += 2) {
            PG_M4 me = m_trs(pg_v3(h.x + 6.2f * (float)s, h.y + 5.2f, h.z - 0.5f), 0, 3.8f, 3.8f, 1.2f);
            mw_mesh(g_sph, mw_tex(MW_TEX_FELT), &me, pg_rgb((uint8_t)(240 * dim), (uint8_t)(150 * dim), (uint8_t)(170 * dim)), 0);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(h.x + 2.6f * (float)s, h.y + 1.8f, h.z + 5.6f), 2.2f, 2.2f, 0, C(10, 10, 20), PG3D_UNLIT);
        }
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(h.x, h.y - 1.8f + chew * 0.3f, h.z + 6.2f), 2.4f, 2.0f, 0, C(240, 100, 130), PG3D_UNLIT);
    }
}

static void draw_basket(bool detail)
{
    float k = sstep(0.0f, 1.0f, g_bk);
    if (k < 0.02f) return;
    float x = bk_x(g_clock), y0 = DEF[A_PELICAN].cy - 2.0f;
    float ph = g_clock * 1.15f;
    float tilt = -0.12f * cosf(ph);
    float yy = lerpf(y0 + 120.0f, y0, k);
    PG_V3 p = pg_v3(x, yy, BZ + 14.0f);
    PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_z(tilt), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_translate(0, -14.0f, 0))));
    mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(p.x, p.y + 1.0f, p.z - 7.0f), 33.0f, 33.0f, 0, C(52, 30, 14), PG3D_UNLIT);
    mw_mesh(g_basket, mw_tex(MW_TEX_STRAW), &m, C(255, 188, 100), PG3D_TWOSIDED);
    PG_V3 rim_l = pg_v3(p.x - 18.0f * cosf(tilt), p.y + 6.0f - 18.0f * sinf(tilt), p.z + 2.0f), rim_r = pg_v3(p.x + 18.0f * cosf(tilt), p.y + 6.0f + 18.0f * sinf(tilt), p.z + 2.0f);
    PG_V3 knot = pg_v3(p.x + 4.0f * sinf(ph), p.y + 52.0f, p.z + 1.0f);
    PG_V3 top = pg_v3(DEF[A_PELICAN].cx, BOARD_TOP + 14.0f, p.z + 1.0f);
    string3(rim_l, knot, 1.5f, C(236, 214, 160)); string3(rim_r, knot, 1.5f, C(236, 214, 160));
    string3(knot, top, 1.8f, C(236, 214, 160));
    (void)detail;
}

static void draw_fireflies(void)
{
    float nk = clampf(g_tint_k - 1.0f, 0, 1);
    if (nk < 0.05f) return;
    for (int k = 0; k < NFLY; k++) {
        float t = g_clock * 0.22f + (float)k * 1.9f;
        float x = 120.0f * sinf(t * 0.9f + (float)k) + 14.0f * sinf(t * 3.1f), y = 120.0f + 62.0f * sinf(t * 0.7f + (float)k * 2.1f);
        float tw = 0.55f + 0.45f * sinf(g_clock * 1.7f + (float)k * 1.3f);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, BZ + 26.0f), 9.0f, 9.0f, 0, pg_rgba(210, 255, 120, (uint8_t)(220.0f * tw * nk)), PG3D_ADDITIVE);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(x, y, BZ + 26.0f), 1.8f, 1.8f, 0, pg_rgba(255, 255, 200, (uint8_t)(255.0f * nk)), PG3D_UNLIT);
    }
}

static void draw(bool active)
{
    draw_board();
    draw_frame(active);
    if (!active) {                              /* the street version: board and frame, a pair of eyes per animal */
        for (int i = 0; i < NA; i++) {
            for (int s = -1; s <= 1; s += 2) {
                PG_V3 p = pg_v3(DEF[i].cx + (float)s * DEF[i].edx, DEF[i].cy + DEF[i].edy, BZ + 3.0f);
                mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, DEF[i].er * 2.0f, DEF[i].er * 2.0f, 0, C(250, 250, 244), PG3D_UNLIT);
                mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(p.x, p.y, p.z + 0.4f), DEF[i].er * 0.9f, DEF[i].er * 0.9f, 0, C(16, 16, 30), PG3D_UNLIT);
            }
            PG_M4 m = pg_m4_mul(pg_m4_translate(DEF[i].cx, DEF[i].cy, BZ + 1.5f), pg_m4_rot_x(PG_PI * 0.5f));
            mw_mesh(g_torus_lo, mw_tex(MW_TEX_RUBBER), &m, DEF[i].lip, 0);
        }
        return;
    }
    for (int i = 0; i < NA; i++) draw_animal(i, true);
    draw_mouse(true);
    draw_nets(true);
    draw_swallowed();
    draw_basket(true);
    draw_fireflies();
}

static void enter(void) {}

const MwBooth mw_booth_holes = {
    "holes",
    { { 40, 150, 220, 255 }, { 250, 230, 90, 255 }, { 40, 90, 70, 255 }, { 30, 100, 160, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 150, 110 }, { 0, 125, -380 }, 50 }
};

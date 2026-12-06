/* booth_ducks.c - DUCK GALLERY.
 *
 * The real fairground gallery: painted tin figures glide along on a chain behind scalloped wave boards and
 * a thrown ball knocks them flat backwards on their hinge.  It is the one booth where the targets MOVE, so
 * the skill is timing, but everything is slow and big.
 *
 * THE SET.  A deep stage box (z -140 .. -268) with three water lanes (front lane lowest).  Every lane is
 *   back wave strip -> figures -> front wave strip -> reed panels at both ends,
 * all submitted as PG3D_BG in exactly that order (back to front), so layering is perfect without a depth buffer.
 * Figures are convex lathe / ellipsoid meshes drawn head-first-then-body so the back-face-culled BG pass is right.
 * A painted sunburst + lake backdrop, drifting clouds, a proscenium of tin with round bulbs, a crank wheel with a
 * chain that turns with the front lane, and a row of eight tin duck silhouettes that light gold one per hit.
 *
 * PLAY.  Hit a figure: it folds back on its hinge (tin clank, rising chime, stars), rides off hidden behind the
 * waves and is replaced by a fresh upright one.  Eight lights -> prize -> the gallery changes programme:
 *   0 ducks (two lanes)  1 swans join (three lanes)  2 golden duck (3 lights)  3 big whale (two hits, spout)
 *   4 jumping fish  5 duck family (hit the mother and the ducklings spin and quack).
 * Nothing is timed, nothing is lost.  After 30 s without a hit the gallery slows and bunches up.
 *
 * Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define NL      3
#define MAXF    8
#define NLIGHT  8
#define NPROG   6
#define HINGE_DROP 11.0f           /* hinge is this far below the board's mean top */
#define FIG_DZ    14.0f            /* figures ride this far behind their board */
#define BOARD_H   48.0f
#define WALL_X   150.0f
#define BACK_Z  (-268.0f)
#define PRO_Z   (-136.0f)
#define HIT_X    108.0f            /* only figures whose centre is inside +-HIT_X can be hit (the rest is under the reeds) */
#define EDGE_X   138.0f            /* figures pop up from behind the reeds here ...                */
#define EXIT_X   126.0f            /* ... and fold down behind the reeds past here                 */
#define GONE_X   150.0f

static const float LZ[NL]   = { -150.0f, -185.0f, -220.0f };
static const float LTOP[NL] = {   92.0f,  130.0f,  168.0f };
static const int   LDIR[NL] = { 1, -1, 1 };
static const float LS[NL]   = { 1.15f, 1.20f, 1.28f };      /* figure scale per lane: farther lanes are bigger so that all read the same size */

enum { K_DUCK, K_MALLARD, K_GOLD, K_SWAN, K_WHALE, K_BOAT, K_FISH, K_N };
enum { R_NORMAL, R_MOTHER, R_KID };
enum { P_PLAY, P_WIN, P_SWITCH };

typedef struct {
    bool  on;
    int   kind, role, hp;
    float x, scale, ph;
    float ang, angv;               /* knocked back, 0 upright .. 1 flat */
    bool  down;
    float t;                       /* age; negative = waiting to rise */
    float spin, spinv;
} Fig;

typedef struct { bool on; float t, T, x0, x1, y0, H, spin, spinv; bool hit; } Fish;
typedef struct { float speed, slide_f, slide_b, rattle, rt, gap; } Lane;
typedef struct { float lit, pop; bool on; float off_delay; } Light;

typedef struct {
    PG_Mesh *back, *body, *det[2], *ring[2];
    PG_Tex   dtex;
    float    cy, cdx, hr, maxang, len;
} Spec;

static Spec g_sp[K_N][2];
static PG_Mesh *g_strip_f, *g_strip_b, *g_reed[2], *g_back, *g_wall[2], *g_pil, *g_beam, *g_trim, *g_plate, *g_cog_b, *g_cog_s, *g_knob;
static PG_Tex t_enamel, t_feather, t_ring, t_wave[3], t_back, t_reed, t_icon;

static Fig   g_f[NL][MAXF];
static Fish  g_fish[2];
static Lane  g_lane[NL];
static Light g_light[NLIGHT];
static float g_clock;
static bool  g_active;
static int   g_prog, g_phase, g_round;
static float g_pt, g_since_hit, g_slow;
static float g_gold_t, g_fish_t, g_fam_t;
static int   g_combo;
static float g_combo_t;
static PG_V3 g_last_hit;
static float g_flicker;                  /* backdrop bulb ring: one gentle dip */
static float g_quack[3];
static float g_gear;                     /* wheel angle */
static float g_chain;                    /* chain phase, cm */
static float g_cloud[5];

static const float PROG_SPEED[NPROG] = { 26.0f, 28.0f, 30.0f, 32.0f, 31.0f, 33.0f };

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
static inline float fmix(float a, float b, float t) { return a + (b - a) * t; }
static PG_M4 m_fig(float x, float y, float z, float rz, float rx, float ry, float s)
{
    return pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_mul(pg_m4_rot_z(rz), pg_m4_mul(pg_m4_rot_x(rx), pg_m4_mul(pg_m4_rot_y(ry), pg_m4_scale(s, s, s)))));
}
static float wave_prof(float t) { float u = 2.0f * t - 1.0f; return sqrtf(fmaxf(0.0f, 1.0f - u * u)); }   /* scallop arc, t 0..1 */

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_enamel(void)                /* near-white glossy enamel: u = around the axis (0.25 top, 0.5 front, 0.75 belly) */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float k = 1.0f - 0.40f * sstep(0.60f, 0.80f, u) - 0.10f * sstep(0.10f, 0.0f, u);
            float h1 = expf(-powf((u - 0.37f) / 0.045f, 2.0f)) * (0.55f + 0.45f * sstep(0.0f, 0.3f, v) * (1.0f - sstep(0.7f, 1.0f, v)));
            float h2 = 0.28f * expf(-powf((u - 0.60f) / 0.03f, 2.0f));
            float c = 252.0f * k + 255.0f * h1 * 0.5f + 120.0f * h2;
            float n = 0.97f + 0.06f * rn(x, y, 3);
            float r = c * n, g = c * n, b = c * n;
            if (rn(x, y, 17) > 0.992f) { r = 150; g = 150; b = 158; }       /* a chip: bare tin */
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_feather(void)               /* painted overlapping feathers, near white (vertex colour tints them) */
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 5;
            float fx = (float)x + ((row & 1) ? 4.0f : 0.0f);
            float cx = floorf(fx / 8.0f) * 8.0f + 4.0f, cy = (float)row * 5.0f + 1.0f;
            float dx = fx - cx, dy = (float)y - cy;
            float d = sqrtf(dx * dx * 0.7f + dy * dy * 0.55f);
            float k = 0.86f + 0.14f * sstep(0.0f, 5.0f, d);
            if (d > 4.0f && d < 5.2f) k = 0.55f;                             /* feather outline */
            k *= 0.90f + 0.10f * (float)(32 - y) / 32.0f;
            float s = 1.0f + 0.05f * rn(x, y, 9);
            im->px[y * 64 + x] = px3(255 * k * s, 255 * k * s, 255 * k * s);
        }
    return finish(im);
}

static PG_Tex paint_ring(void)                  /* the target dot */
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float dx = ((float)x + 0.5f - 16.0f) / 16.0f, dy = ((float)y + 0.5f - 16.0f) / 16.0f;
            float d = sqrtf(dx * dx + dy * dy);
            float r, g, b;
            if (d > 0.98f)      { r = 120; g = 20;  b = 24; }
            else if (d > 0.74f) { r = 214; g = 34;  b = 40; }
            else if (d > 0.70f) { r = 120; g = 20;  b = 24; }
            else if (d > 0.46f) { r = 252; g = 244; b = 224; }
            else if (d > 0.42f) { r = 150; g = 120; b = 96; }
            else if (d > 0.20f) { r = 214; g = 34;  b = 40; }
            else                { r = 255; g = 214; b = 56; }
            float sh = 0.86f + 0.14f * clampf(0.5f - dx * 0.4f - dy * 0.5f, 0, 1);
            im->px[y * 32 + x] = px3(r * sh, g * sh, b * sh);
        }
    return finish(im);
}

static PG_Tex paint_wave(float br, float bg, float bb, uint32_t seed)    /* one scallop tile: scales, foam crest on top */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    static const float cx[5] = { 0, 32, 64, 16, 48 }, cy[5] = { 40, 40, 40, 58, 58 };
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;
            float k = 1.12f - 0.66f * v;
            float r = br * k, g = bg * k, b = bb * k;
            float d = 1e9f;
            for (int i = 0; i < 5; i++) { float dx = (float)x - cx[i], dy = ((float)y - cy[i]) * 1.15f; float dd = sqrtf(dx * dx + dy * dy); if (dd < d) d = dd; }
            float ph = fmodf(d, 8.0f);
            if (ph < 1.7f)      { r = r * 0.50f + 230.0f * 0.5f; g = g * 0.50f + 245.0f * 0.5f; b = b * 0.50f + 255.0f * 0.5f; }
            else if (ph > 6.3f) { r *= 0.82f; g *= 0.82f; b *= 0.86f; }
            float edge = 0.19f + 0.025f * sinf(u * PG_TAU * 2.0f + 0.6f);
            if (v < edge) {
                float f = 0.90f + 0.10f * (1.0f - v / edge);
                r = 252 * f; g = 252 * f; b = 246 * f;
                if (v < 0.03f) { r = 255; g = 255; b = 255; }
            } else if (v < edge + 0.055f) {
                float t = (v - edge) / 0.055f;
                r = fmix(214, r, t); g = fmix(238, g, t); b = fmix(250, b, t);
            }
            {
                static const float bc[3][3] = { { 0.22f, 0.30f, 0.045f }, { 0.68f, 0.28f, 0.04f }, { 0.46f, 0.36f, 0.03f } };
                for (int q = 0; q < 3; q++) {
                    float ddx = (u - bc[q][0]) * 1.0f, ddy = (v - bc[q][1]) * 1.0f;
                    if (ddx * ddx + ddy * ddy < bc[q][2] * bc[q][2]) { r = 246; g = 252; b = 255; }
                }
            }
            if (rn(x, y, seed) > 0.985f) { r += 40; g += 40; b += 40; }
            float n = 0.96f + 0.08f * rn(x, y, seed + 5);
            im->px[y * 64 + x] = px3(r * n, g * n, b * n);
        }
    return finish(im);
}

static PG_Tex paint_backdrop(void)              /* sunburst sky over a lake, 128 x 64 over x +-150, y 170..230 (only the top band shows over the waves) */
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    const float sunx = 0.0f, suny = 186.0f;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float X = ((float)x + 0.5f) / 128.0f * 300.0f - 150.0f, Y = 230.0f - ((float)y + 0.5f) / 64.0f * 60.0f;
            float r, g, b;
            float hill = 177.5f + 2.2f * sinf(X * 0.045f) + 1.6f * sinf(X * 0.13f + 1.0f);
            if (Y > hill) {
                float dx = X - sunx, dy = (Y - suny) * 1.0f;
                float ang = atan2f(dx, dy + 0.001f);
                int band = (int)floorf(ang / (PG_PI / 12.0f) + 40.0f) & 1;
                float d = sqrtf(dx * dx + dy * dy);
                float f = clampf(d / 150.0f, 0, 1);
                float r0 = band ? 244.0f : 208.0f, g0 = band ? 142.0f : 78.0f, b0 = band ? 56.0f : 72.0f;
                r = fmix(r0, 70.0f, f * f); g = fmix(g0, 46.0f, f * f); b = fmix(b0, 126.0f, f * f);
                float glow = expf(-d * d / 1400.0f);
                r += 80 * glow; g += 70 * glow; b += 26 * glow;
                if (d < 16.0f) { r = 255; g = 228; b = 126; if (d > 13.5f) { r = 255; g = 172; b = 72; } }
            } else if (Y > hill - 2.5f) {
                r = 64; g = 36; b = 88;
            } else {
                float t = clampf((hill - Y) / 12.0f, 0, 1);
                r = fmix(48, 14, t); g = fmix(128, 48, t); b = fmix(146, 90, t);
                float cxd = fabsf(X - sunx);
                float streak = expf(-cxd * cxd / 900.0f) * (0.5f + 0.5f * sinf(Y * 2.6f + rn(x / 4, y, 4) * 3.0f));
                if (rn(x / 2, y, 6) > 0.5f) { r += 190 * streak; g += 110 * streak; b += 20 * streak; }
            }
            float n = 0.95f + 0.1f * rn(x, y, 31);
            im->px[y * 128 + x] = px3(r * n, g * n, b * n);
        }
    /* clouds: cream puffs with a rosy underside (wide, because the texture is stretched sideways) */
    static const float cl[5][3] = { { 18, 20, 6 }, { 30, 24, 5 }, { 100, 18, 6 }, { 113, 24, 5 }, { 70, 14, 4 } };
    for (int i = 0; i < 5; i++) {
        pg_img_disc(im, cl[i][0], cl[i][1] + 1.5f, cl[i][2], PG_ARGB(255, 196, 108, 120));
        pg_img_disc(im, cl[i][0], cl[i][1], cl[i][2], PG_ARGB(255, 255, 226, 190));
        pg_img_disc(im, cl[i][0] - 1.5f, cl[i][1] - 1.5f, cl[i][2] * 0.6f, PG_ARGB(255, 255, 244, 224));
    }
    /* reeds in the lake corners, with cattails */
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 8; i++) {
            float bx = side ? 128.0f - 1.0f - (float)i * 3.4f : 1.0f + (float)i * 3.4f;
            float h = 26.0f + 16.0f * rn(i, side, 77), lean = (side ? -1.0f : 1.0f) * (2.0f + 3.0f * rn(i, side, 78));
            for (int y = 63; y > 63 - (int)h; y--) {
                float t = (63.0f - (float)y) / h;
                int x = (int)(bx + lean * t * t);
                if (x < 0 || x > 126) continue;
                uint32_t col = PG_ARGB(255, (uint32_t)(20 + 22 * t), (uint32_t)(60 + 40 * t), 50);
                im->px[y * 128 + x] = col; im->px[y * 128 + x + 1] = col;
            }
            if (i % 3 == 1) pg_img_disc(im, bx + lean, 63.0f - h, 2.0f, PG_ARGB(255, 110, 56, 36));
        }
    return finish(im);
}

static PG_Tex paint_reed(void)                  /* u 0 = outer edge (solid), u 1 = inner edge (sparse) */
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 63.0f, v = (float)y / 63.0f;       /* v 0 = top */
            float fill = u < 0.34f ? 1.0f : 0.0f;
            if (v > 0.58f) fill = u < 0.80f ? 1.0f : 0.0f;              /* water-line growth */
            float r = 30.0f, g = 96.0f, b = 70.0f;
            float a = fill;
            for (int i = 0; i < 11; i++) {
                float bx = 0.04f + 0.092f * (float)i + 0.02f * rn(i, 1, 50);
                float topv = 0.04f + 0.30f * rn(i, 2, 51) + 0.18f * u;
                if (v < topv) continue;
                float lean = (rn(i, 3, 52) - 0.5f) * 0.10f;
                float xc = bx + lean * (1.0f - v) * (1.0f - v);
                float w = 0.020f + 0.012f * v;
                if (fabsf(u - xc) < w) {
                    float sh = 0.7f + 0.5f * clampf(0.5f - (u - xc) / w * 0.5f, 0, 1);
                    r = (38 + 40 * rn(i, 4, 53)) * sh; g = (120 + 60 * rn(i, 5, 54)) * sh; b = (66 + 20 * rn(i, 6, 55)) * sh;
                    a = 1.0f;
                }
                if (i % 4 == 2 && v > topv && v < topv + 0.16f && fabsf(u - xc) < 0.034f) { r = 110; g = 56; b = 34; a = 1.0f; }   /* cattail */
            }
            if (v > 0.84f && fill > 0.5f) { r = 22; g = 60; b = 74; }
            float n = 0.94f + 0.12f * rn(x, y, 61);
            im->px[y * 64 + x] = PG_ARGB(a > 0.5f ? 255 : 0, (uint32_t)clampf(r * n, 0, 255), (uint32_t)clampf(g * n, 0, 255), (uint32_t)clampf(b * n, 0, 255));
        }
    return finish(im);
}

static PG_Tex paint_icon(void)                  /* a duck silhouette facing right, for the meter, near white with shading */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    uint32_t w = PG_ARGB(255, 255, 255, 255);
    pg_img_disc(im, 14, 20, 9.5f, w);
    pg_img_disc(im, 22.5f, 11, 5.2f, w);
    pg_img_disc(im, 28.5f, 13, 2.6f, w);
    pg_img_disc(im, 5, 16, 3.6f, w);
    pg_img_disc(im, 8, 18, 5.0f, w);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            uint32_t p = im->px[y * 32 + x];
            uint32_t a = p >> 24;
            if (!a) continue;
            float k = 0.62f + 0.38f * clampf(1.0f - (float)y / 30.0f, 0, 1);
            if (((x - 14) * (x - 14) + (y - 20) * (y - 20)) < 20 && y > 17) k *= 0.88f;
            im->px[y * 32 + x] = PG_ARGB(a, (uint32_t)(255 * k), (uint32_t)(255 * k), (uint32_t)(255 * k));
        }
    return finish(im);
}

/* ------------------------------------------------------------------ mesh builder (scratch, copied by pg_mesh_build) */
#define MBV 4096
#define MBI 12288
typedef PG_Color (*CF)(PG_V3 p);
static PG_Vertex mbv[MBV];
static uint16_t  mbi[MBI];
static int mnv, mni;

static void mb_begin(void) { mnv = 0; mni = 0; }
static int mb_v(PG_V3 p, PG_V3 n, float u, float v, PG_Color c)
{
    if (mnv >= MBV) return MBV - 1;
    PG_Vertex *q = &mbv[mnv];
    q->x = p.x; q->y = p.y; q->z = p.z; q->nx = n.x; q->ny = n.y; q->nz = n.z; q->u = u; q->v = v; q->c = c;
    return mnv++;
}
static void mb_t(int a, int b, int c)
{
    if (mni + 3 > MBI) return;
    PG_V3 pa = pg_v3(mbv[a].x, mbv[a].y, mbv[a].z), pb = pg_v3(mbv[b].x, mbv[b].y, mbv[b].z), pc = pg_v3(mbv[c].x, mbv[c].y, mbv[c].z);
    PG_V3 cr = pg_v3_cross(pg_v3_sub(pb, pa), pg_v3_sub(pc, pa));
    if (pg_v3_dot(cr, cr) < 1e-6f) return;
    PG_V3 ns = pg_v3(mbv[a].nx + mbv[b].nx + mbv[c].nx, mbv[a].ny + mbv[b].ny + mbv[c].ny, mbv[a].nz + mbv[b].nz + mbv[c].nz);
    if (pg_v3_dot(cr, ns) < 0) { int t = b; b = c; c = t; }
    mbi[mni++] = (uint16_t)a; mbi[mni++] = (uint16_t)b; mbi[mni++] = (uint16_t)c;
}
static PG_Mesh *mb_end(void) { return pg_mesh_build(mbv, mnv, mbi, mni); }

/* ellipsoid, poles up, u = 0.5 faces +z; face > 0 keeps only the +z half, < 0 only the -z half */
static void mb_ell(PG_V3 c, float rx, float ry, float rz, float tilt, int segs, int rings, PG_Color col, CF cf, int face)
{
    int base = mnv;
    float cr = cosf(tilt), sr = sinf(tilt);
    for (int j = 0; j <= rings; j++) {
        float th = PG_PI * (float)j / (float)rings;
        for (int i = 0; i <= segs; i++) {
            float ph = -PG_PI + PG_TAU * (float)i / (float)segs;
            PG_V3 n0 = pg_v3(sinf(th) * sinf(ph), cosf(th), sinf(th) * cosf(ph));
            PG_V3 p = pg_v3(rx * n0.x, ry * n0.y, rz * n0.z);
            PG_V3 n = pg_v3_norm(pg_v3(n0.x / rx, n0.y / ry, n0.z / rz));
            PG_V3 pr = pg_v3(p.x * cr - p.y * sr + c.x, p.x * sr + p.y * cr + c.y, p.z + c.z);
            PG_V3 nr = pg_v3(n.x * cr - n.y * sr, n.x * sr + n.y * cr, n.z);
            mb_v(pr, nr, (float)i / (float)segs, (float)j / (float)rings, cf ? cf(pr) : col);
        }
    }
    for (int j = 0; j < rings; j++)
        for (int i = 0; i < segs; i++) {
            int a = base + j * (segs + 1) + i, b = a + 1, d = a + segs + 1, e = d + 1;
            if (face != 0) {
                float nz = mbv[a].nz + mbv[b].nz + mbv[d].nz + mbv[e].nz;
                if (face > 0 && nz < -0.4f) continue;
                if (face < 0 && nz > 0.4f) continue;
            }
            mb_t(a, d, e); mb_t(a, e, b);
        }
}

/* lathe about an axis parallel to x: prof = (x, radius) pairs; the head end is +x; u = 0.5 faces +z, 0.25 up */
static void mb_lathe(const float *prof, int n, int segs, PG_V3 c, float sy, PG_Color col, CF cf)
{
    int base = mnv;
    float acc = 0, total = 0;
    for (int k = 1; k < n; k++) total += fabsf(prof[k * 2] - prof[(k - 1) * 2]);
    if (total < 1e-4f) total = 1;
    for (int k = 0; k < n; k++) {
        int k0 = k > 0 ? k - 1 : 0, k1 = k < n - 1 ? k + 1 : n - 1;
        float dx = prof[k1 * 2] - prof[k0 * 2], dr = prof[k1 * 2 + 1] - prof[k0 * 2 + 1];
        float l = sqrtf(dx * dx + dr * dr); if (l < 1e-5f) l = 1;
        float nx = -dr / l, nr = dx / l;
        if (k > 0) acc += fabsf(prof[k * 2] - prof[(k - 1) * 2]);
        for (int i = 0; i <= segs; i++) {
            float ph = -PG_PI + PG_TAU * (float)i / (float)segs;
            float ry = -sinf(ph), rz = cosf(ph);
            PG_V3 p = pg_v3(c.x + prof[k * 2], c.y + prof[k * 2 + 1] * ry * sy, c.z + prof[k * 2 + 1] * rz);
            PG_V3 nn = pg_v3_norm(pg_v3(nx, nr * ry / sy, nr * rz));
            mb_v(p, nn, (float)i / (float)segs, acc / total, cf ? cf(p) : col);
        }
    }
    for (int k = 0; k + 1 < n; k++)
        for (int i = 0; i < segs; i++) {
            int a = base + k * (segs + 1) + i, b = a + 1, d = a + segs + 1, e = d + 1;
            mb_t(a, d, e); mb_t(a, e, b);
        }
}

/* tube along a polyline lying in the xy plane */
static void mb_tube(const PG_V3 *pt, const float *rad, int n, int segs, PG_Color col)
{
    int base = mnv;
    for (int k = 0; k < n; k++) {
        int k0 = k > 0 ? k - 1 : 0, k1 = k < n - 1 ? k + 1 : n - 1;
        PG_V3 T = pg_v3_norm(pg_v3_sub(pt[k1], pt[k0]));
        PG_V3 side = pg_v3(0, 0, 1), up = pg_v3_cross(T, side);
        for (int i = 0; i <= segs; i++) {
            float a = -PG_PI + PG_TAU * (float)i / (float)segs;
            PG_V3 d = pg_v3_add(pg_v3_scale(side, cosf(a)), pg_v3_scale(up, sinf(a)));
            mb_v(pg_v3_add(pt[k], pg_v3_scale(d, rad[k])), d, (float)i / (float)segs, (float)k / (float)(n - 1), col);
        }
    }
    for (int k = 0; k + 1 < n; k++)
        for (int i = 0; i < segs; i++) {
            int a = base + k * (segs + 1) + i, b = a + 1, d = a + segs + 1, e = d + 1;
            mb_t(a, d, e); mb_t(a, e, b);
        }
}

/* a slightly domed disc on a side of a body (the target dot); side = +1 / -1 for the z side */
static void mb_disc(PG_V3 c, float r, int segs, float edge_dz, int side)
{
    int ci = mb_v(c, pg_v3(0, 0, (float)side), 0.5f, 0.5f, pg_rgb(255, 255, 255));
    int first = mnv;
    for (int i = 0; i <= segs; i++) {
        float a = PG_TAU * (float)i / (float)segs;
        PG_V3 p = pg_v3(c.x + r * cosf(a), c.y + r * sinf(a), c.z + (float)side * edge_dz);
        mb_v(p, pg_v3_norm(pg_v3(cosf(a) * 0.3f, sinf(a) * 0.3f, (float)side)), 0.5f + 0.5f * cosf(a), 0.5f - 0.5f * sinf(a), pg_rgb(255, 255, 255));
    }
    for (int i = 0; i < segs; i++) mb_t(ci, first + i, first + i + 1);
}

/* double sided triangle with vertex colours */
static void mb_tri2(PG_V3 a, PG_V3 b, PG_V3 c, PG_Color ca, PG_Color cb, PG_Color cc)
{
    PG_V3 n = pg_v3_norm(pg_v3_cross(pg_v3_sub(b, a), pg_v3_sub(c, a)));
    for (int s = 0; s < 2; s++) {
        PG_V3 nn = s ? pg_v3_scale(n, -1.0f) : n;
        int ia = mb_v(a, nn, 0.2f, 0.2f, ca), ib = mb_v(b, nn, 0.8f, 0.2f, cb), ic = mb_v(c, nn, 0.5f, 0.8f, cc);
        mb_t(ia, ib, ic);
    }
}

/* ------------------------------------------------------------------ colour functions */
static PG_Color cf_mallard(PG_V3 p)
{
    float chest = sstep(5.0f, 12.0f, p.x), tail = sstep(-12.0f, -19.0f, p.x);
    float r = fmix(168, 120, chest), g = fmix(160, 54, chest), b = fmix(150, 36, chest);
    r = fmix(r, 30, tail); g = fmix(g, 32, tail); b = fmix(b, 44, tail);
    float belly = sstep(17.0f, 9.0f, p.y);
    r = fmix(r, 226, belly * 0.5f); g = fmix(g, 214, belly * 0.5f); b = fmix(b, 196, belly * 0.5f);
    return C((int)r, (int)g, (int)b);
}
static PG_Color cf_duck(PG_V3 p)
{
    float belly = sstep(17.0f, 8.0f, p.y);
    return C((int)fmix(255, 255, belly), (int)fmix(212, 236, belly * 0.6f), (int)fmix(28, 120, belly * 0.55f));
}
static PG_Color cf_whale(PG_V3 p)
{
    float belly = sstep(18.0f, 8.0f, p.y);
    return C((int)fmix(62, 242, belly), (int)fmix(104, 228, belly), (int)fmix(190, 204, belly));
}
static PG_Color cf_boat(PG_V3 p)
{
    float band = sstep(15.5f, 18.5f, p.y);
    return C((int)fmix(176, 246, band), (int)fmix(36, 232, band), (int)fmix(46, 200, band));
}
static PG_Color cf_fish(PG_V3 p)
{
    float belly = sstep(-1.0f, -5.0f, p.y);
    float stripe = fabsf(sinf(p.x * 0.55f)) > 0.86f ? 1.0f : 0.0f;
    return C((int)fmix(fmix(255, 255, belly), 255, stripe * 0.0f), (int)fmix(fmix(112, 232, belly), 236, stripe * 0.65f), (int)fmix(fmix(26, 200, belly), 210, stripe * 0.65f));
}

/* ------------------------------------------------------------------ figure meshes */
static void build_duck(Spec *sp, int var, int lod)
{
    PG_Color cb, ch, cbill, cw;
    CF bcf = NULL;
    switch (var) {
    case 1:  cb = C(150, 140, 130); ch = C(18, 124, 72); cbill = C(238, 198, 36); cw = C(110, 130, 190); bcf = cf_mallard; break;
    case 2:  cb = C(255, 170, 20);  ch = C(255, 190, 40); cbill = C(238, 80, 20); cw = C(255, 232, 120); break;
    default: cb = C(255, 224, 40);  ch = C(255, 226, 48); cbill = C(255, 128, 18); cw = C(255, 196, 44); bcf = cf_duck; break;
    }
    const int bs = lod ? 7 : 10, hs = lod ? 6 : 8, hr = lod ? 3 : 4;
    static const float prof[] = { -21, 0.7f, -17, 5.0f, -10, 9.6f, -2, 11.6f, 6, 10.6f, 12, 8.0f, 16, 4.4f, 17.8f, 0.8f };
    sp->cy = 22.0f; sp->cdx = 3.0f; sp->hr = 19.0f; sp->maxang = 1.88f; sp->len = 40.0f; sp->dtex = t_feather;
    mb_begin();                                                                    /* head, bill, tail: drawn before the body */
    mb_ell(pg_v3(-19.5f, 25.0f, 0), 5.2f, 3.2f, 2.6f, -0.62f, lod ? 5 : 6, 3, cb, bcf, 0);
    mb_ell(pg_v3(13.5f, 30.5f, 0), 6.6f, 6.8f, 6.2f, 0, hs, hr, ch, NULL, 0);
    mb_ell(pg_v3(20.6f, 29.2f, 0), 5.4f, 1.8f, 3.6f, -0.08f, lod ? 5 : 6, 2, cbill, NULL, 0);
    if (var == 1) mb_ell(pg_v3(11.8f, 24.6f, 0), 4.6f, 1.4f, 5.0f, 0, lod ? 6 : 8, 2, C(250, 248, 240), NULL, 0);
    sp->back = mb_end();
    mb_begin();
    mb_lathe(prof, 8, bs, pg_v3(0, 19.0f, 0), 1.0f, cb, bcf);
    sp->body = mb_end();
    for (int s = 0; s < 2; s++) {
        float sg = s ? -1.0f : 1.0f; int face = s ? -1 : 1;
        mb_begin();
        mb_ell(pg_v3(-4.5f, 21.5f, sg * 8.7f), 8.8f, 5.4f, 3.2f, 0.12f * sg * 0 + 0.10f, lod ? 5 : 7, 3, cw, NULL, face);
        mb_ell(pg_v3(16.2f, 32.0f, sg * 4.9f), 1.25f, 1.25f, 1.25f, 0, 4, 3, C(20, 16, 24), NULL, face);
        sp->det[s] = mb_end();
        mb_begin();
        mb_disc(pg_v3(6.0f, 18.2f, sg * 10.9f), 4.8f, lod ? 8 : 10, -1.5f, face);
        sp->ring[s] = mb_end();
    }
}

static void build_swan(Spec *sp, int lod)
{
    const int bs = lod ? 7 : 10, ts = lod ? 5 : 6;
    const PG_Color cw = C(255, 252, 244);
    static const float prof[] = { -22, 0.8f, -18, 5.6f, -11, 10.8f, -2, 12.6f, 7, 11.6f, 13, 8.6f, 17, 4.6f, 18.6f, 1.0f };
    sp->cy = 30.0f; sp->cdx = 2.0f; sp->hr = 23.0f; sp->maxang = 1.88f; sp->len = 44.0f; sp->dtex = t_feather;
    mb_begin();
    mb_ell(pg_v3(-20.0f, 26.5f, 0), 6.0f, 3.3f, 3.6f, -0.55f, lod ? 5 : 6, 3, cw, NULL, 0);
    PG_V3 pt[6] = { { 11, 25, 0 }, { 15, 34, 0 }, { 14.5f, 43, 0 }, { 11, 49, 0 }, { 11.5f, 52.5f, 0 }, { 12.2f, 54, 0 } };
    const float rad[6] = { 4.4f, 3.7f, 3.0f, 2.7f, 2.6f, 2.5f };
    mb_tube(pt, rad, 6, ts, cw);
    mb_ell(pg_v3(12.6f, 54.6f, 0), 4.5f, 4.2f, 3.9f, 0, lod ? 6 : 8, lod ? 3 : 4, cw, NULL, 0);
    mb_ell(pg_v3(17.4f, 53.0f, 0), 4.0f, 1.5f, 2.3f, -0.18f, 5, 2, C(255, 124, 16), NULL, 0);
    mb_ell(pg_v3(15.2f, 54.4f, 0), 1.6f, 2.4f, 3.0f, 0, 5, 2, C(40, 34, 40), NULL, 0);
    sp->back = mb_end();
    mb_begin();
    mb_lathe(prof, 8, bs, pg_v3(0, 19.0f, 0), 1.0f, cw, NULL);
    sp->body = mb_end();
    for (int s = 0; s < 2; s++) {
        float sg = s ? -1.0f : 1.0f; int face = s ? -1 : 1;
        mb_begin();
        mb_ell(pg_v3(-3.0f, 25.0f, sg * 9.6f), 13.0f, 8.0f, 3.6f, 0.26f, lod ? 6 : 8, 4, C(255, 252, 246), NULL, face);
        mb_ell(pg_v3(14.6f, 55.4f, sg * 3.3f), 1.15f, 1.15f, 1.15f, 0, 4, 3, C(20, 16, 24), NULL, face);
        sp->det[s] = mb_end();
        mb_begin();
        mb_disc(pg_v3(7.0f, 17.0f, sg * 11.8f), 4.8f, lod ? 8 : 10, -1.5f, face);
        sp->ring[s] = mb_end();
    }
}

static void build_whale(Spec *sp, int lod)
{
    const int bs = lod ? 8 : 12;
    static const float prof[] = { -36, 1.5f, -30, 8.0f, -18, 15.5f, -3, 18.8f, 12, 17.8f, 26, 13.0f, 33, 7.0f, 36.6f, 2.4f };
    sp->cy = 22.0f; sp->cdx = 0; sp->hr = 31.0f; sp->maxang = 2.18f; sp->len = 74.0f; sp->dtex = t_enamel;
    mb_begin();
    mb_ell(pg_v3(-35.0f, 25.0f, 0), 6.5f, 4.2f, 4.0f, -0.55f, 6, 3, C(70, 112, 198), NULL, 0);
    mb_ell(pg_v3(-40.0f, 32.0f, 0), 5.0f, 10.5f, 1.8f, -0.25f, 6, 3, C(58, 98, 184), NULL, 0);
    sp->back = mb_end();
    mb_begin();
    mb_lathe(prof, 8, bs, pg_v3(0, 22.0f, 0), 1.0f, C(255, 255, 255), cf_whale);
    sp->body = mb_end();
    for (int s = 0; s < 2; s++) {
        float sg = s ? -1.0f : 1.0f; int face = s ? -1 : 1;
        mb_begin();
        mb_ell(pg_v3(24.0f, 27.0f, sg * 12.6f), 2.3f, 2.3f, 1.6f, 0, 5, 3, C(18, 16, 28), NULL, face);
        mb_ell(pg_v3(24.8f, 27.8f, sg * 13.6f), 0.8f, 0.8f, 0.5f, 0, 4, 2, C(255, 255, 255), NULL, face);
        mb_ell(pg_v3(9.0f, 15.0f, sg * 16.0f), 8.0f, 2.8f, 2.4f, -0.6f, 6, 3, C(48, 84, 170), NULL, face);
        sp->det[s] = mb_end();
        mb_begin();
        mb_disc(pg_v3(-6.0f, 25.0f, sg * 18.0f), 7.0f, lod ? 8 : 12, -2.2f, face);
        sp->ring[s] = mb_end();
    }
}

static void build_boat(Spec *sp, int lod)
{
    const int bs = lod ? 7 : 10;
    static const float prof[] = { -23, 2.0f, -17, 7.0f, -7, 9.5f, 6, 9.5f, 16, 7.5f, 23.5f, 3.0f };
    sp->cy = 28.0f; sp->cdx = 3.0f; sp->hr = 24.0f; sp->maxang = 1.88f; sp->len = 47.0f; sp->dtex = t_enamel;
    mb_begin();
    PG_V3 mast[2] = { { 0, 22, 0 }, { 0, 50, 0 } };
    const float mr[2] = { 1.3f, 1.0f };
    mb_tube(mast, mr, 2, 5, C(120, 76, 40));
    mb_tri2(pg_v3(0.5f, 47.0f, 0.6f), pg_v3(0.5f, 26.0f, 0.6f), pg_v3(5.5f, 34.0f, 4.2f), C(255, 246, 220), C(255, 232, 196), C(255, 250, 232));
    mb_tri2(pg_v3(0.5f, 26.0f, 0.6f), pg_v3(20.0f, 26.0f, 0.6f), pg_v3(5.5f, 34.0f, 4.2f), C(255, 232, 196), C(250, 214, 170), C(255, 250, 232));
    mb_tri2(pg_v3(20.0f, 26.0f, 0.6f), pg_v3(0.5f, 47.0f, 0.6f), pg_v3(5.5f, 34.0f, 4.2f), C(250, 214, 170), C(255, 246, 220), C(255, 250, 232));
    mb_tri2(pg_v3(0.6f, 52.5f, 0), pg_v3(0.6f, 46.5f, 0), pg_v3(8.5f, 49.5f, 0), C(226, 40, 52), C(226, 40, 52), C(255, 90, 80));
    mb_tri2(pg_v3(-1.0f, 27.0f, 0), pg_v3(-21.0f, 26.0f, 0), pg_v3(-2.0f, 44.0f, 0), C(240, 70, 60), C(214, 40, 50), C(255, 120, 90));
    sp->back = mb_end();
    mb_begin();
    mb_lathe(prof, 6, bs, pg_v3(0, 14.0f + 14.0f * 0, 0), 0.85f, C(255, 255, 255), cf_boat);
    sp->body = mb_end();
    for (int s = 0; s < 2; s++) {
        float sg = s ? -1.0f : 1.0f; int face = s ? -1 : 1;
        mb_begin();
        sp->det[s] = mb_end();
        mb_begin();
        mb_disc(pg_v3(5.0f, 13.5f, sg * 9.1f), 4.4f, lod ? 8 : 10, -1.4f, face);
        sp->ring[s] = mb_end();
    }
}

static void build_fish(Spec *sp, int lod)
{
    const int bs = lod ? 7 : 9;
    static const float prof[] = { -12, 0.8f, -8, 4.6f, -2, 7.4f, 6, 6.6f, 12, 3.4f, 15, 0.8f };
    sp->cy = 0; sp->cdx = 0; sp->hr = 15.0f; sp->maxang = 1.88f; sp->len = 30.0f; sp->dtex = t_enamel;
    mb_begin();
    mb_ell(pg_v3(-14.5f, 0, 0), 4.4f, 7.6f, 1.2f, 0, 6, 3, C(244, 70, 30), NULL, 0);
    mb_ell(pg_v3(0.5f, 8.0f, 0), 6.0f, 4.2f, 1.2f, -0.2f, 6, 3, C(250, 78, 36), NULL, 0);
    sp->back = mb_end();
    mb_begin();
    mb_lathe(prof, 6, bs, pg_v3(0, 0, 0), 1.0f, C(255, 255, 255), cf_fish);
    sp->body = mb_end();
    for (int s = 0; s < 2; s++) {
        float sg = s ? -1.0f : 1.0f; int face = s ? -1 : 1;
        mb_begin();
        mb_ell(pg_v3(9.0f, 2.0f, sg * 4.8f), 1.7f, 1.7f, 1.2f, 0, 5, 3, C(20, 16, 28), NULL, face);
        mb_ell(pg_v3(1.0f, -3.5f, sg * 6.0f), 4.0f, 1.6f, 1.2f, 0.5f, 5, 2, C(250, 110, 40), NULL, face);
        sp->det[s] = mb_end();
        mb_begin();
        mb_disc(pg_v3(2.5f, 0.5f, sg * 7.0f), 3.6f, 8, -1.0f, face);
        sp->ring[s] = mb_end();
    }
}

static void build_specs(void)
{
    for (int lod = 0; lod < 2; lod++) {
        build_duck(&g_sp[K_DUCK][lod], 0, lod);
        build_duck(&g_sp[K_MALLARD][lod], 1, lod);
        build_duck(&g_sp[K_GOLD][lod], 2, lod);
        build_swan(&g_sp[K_SWAN][lod], lod);
        build_whale(&g_sp[K_WHALE][lod], lod);
        build_boat(&g_sp[K_BOAT][lod], lod);
        build_fish(&g_sp[K_FISH][lod], lod);
    }
}

/* ------------------------------------------------------------------ set meshes */
static PG_Mesh *make_strip(float halfw, float h, int tiles, int cols, float amp, PG_Color top, PG_Color bot)
{
    mb_begin();
    float tw = 2.0f * halfw / (float)tiles;
    for (int t = 0; t < tiles; t++) {
        int base = mnv;
        for (int c = 0; c <= cols; c++) {
            float u = (float)c / (float)cols;
            float x = -halfw + tw * ((float)t + u);
            mb_v(pg_v3(x, amp * wave_prof(u), 0), pg_v3(0, 0.25f, 1), u, 0.0f, top);
            mb_v(pg_v3(x, -h, 0), pg_v3(0, 0, 1), u, 1.0f, bot);
        }
        for (int c = 0; c < cols; c++) {
            int a = base + c * 2, b = a + 1, d = a + 2, e = a + 3;
            mb_t(a, b, e); mb_t(a, e, d);
        }
    }
    return mb_end();
}

static PG_Mesh *make_reed(int side, float w, float h)         /* side 0 = right end (outer edge at +x), 1 = left */
{
    mb_begin();
    const int NX = 3;
    for (int j = 0; j <= 1; j++)
        for (int i = 0; i <= NX; i++) {
            float f = (float)i / (float)NX;                        /* 0 = outer, 1 = inner */
            float x = side == 0 ? w * 0.5f - w * f : -w * 0.5f + w * f;
            mb_v(pg_v3(x, h * 0.5f - h * (float)j, 0), pg_v3(0, 0, 1), f, (float)j, pg_rgb(255, 255, 255));
        }
    for (int i = 0; i < NX; i++) {
        int a = i, b = i + 1, c = i + NX + 1, d = i + NX + 2;
        mb_t(a, c, d); mb_t(a, d, b);
    }
    return mb_end();
}

static void quad_grid(PG_V3 p0, PG_V3 pu, PG_V3 pv, int nu, int nv, PG_V3 n, PG_Color c)    /* p0 + u*pu + v*pv, v 0 at the top of the texture */
{
    int base = mnv;
    for (int j = 0; j <= nv; j++)
        for (int i = 0; i <= nu; i++) {
            float u = (float)i / (float)nu, v = (float)j / (float)nv;
            mb_v(pg_v3_add(p0, pg_v3_add(pg_v3_scale(pu, u), pg_v3_scale(pv, v))), n, u, v, c);
        }
    for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++) {
            int a = base + j * (nu + 1) + i, b = a + 1, d = a + nu + 1, e = d + 1;
            mb_t(a, d, e); mb_t(a, e, b);
        }
}

static PG_Mesh *make_cog(float R, float ri, int teeth, float th, PG_Color col)
{
    mb_begin();
    int n = teeth * 4;
    int fc = mb_v(pg_v3(0, 0, th * 0.5f), pg_v3(0, 0, 1), 0.5f, 0.5f, col);
    int f0 = mnv;
    for (int i = 0; i < n; i++) {
        int tooth = i / 4, k = i % 4;
        float da = PG_TAU / (float)teeth, a = da * (float)tooth + da * (k == 0 ? 0.0f : k == 1 ? 0.16f : k == 2 ? 0.48f : 0.64f);
        float r = (k == 1 || k == 2) ? R : ri;
        mb_v(pg_v3(r * cosf(a), r * sinf(a), th * 0.5f), pg_v3(0, 0, 1), 0.5f + 0.5f * cosf(a) * r / R, 0.5f - 0.5f * sinf(a) * r / R, col);
    }
    int b0 = mnv;
    for (int i = 0; i < n; i++) {
        PG_Vertex *q = &mbv[f0 + i];
        PG_V3 nn = pg_v3_norm(pg_v3(q->x, q->y, 0));
        mb_v(pg_v3(q->x, q->y, -th * 0.5f), nn, q->u, q->v, pg_color_lerp(col, pg_rgb(40, 40, 50), 0.35f));
        mbv[f0 + i].c = col;
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        mb_t(fc, f0 + i, f0 + j);
        PG_V3 nn = pg_v3_norm(pg_v3(mbv[f0 + i].x + mbv[f0 + j].x, mbv[f0 + i].y + mbv[f0 + j].y, 0));
        int a = mb_v(pg_v3(mbv[f0 + i].x, mbv[f0 + i].y, th * 0.5f), nn, 0.1f, 0.1f, col);
        int b = mb_v(pg_v3(mbv[f0 + j].x, mbv[f0 + j].y, th * 0.5f), nn, 0.1f, 0.9f, col);
        int c = mb_v(pg_v3(mbv[b0 + j].x, mbv[b0 + j].y, -th * 0.5f), nn, 0.9f, 0.9f, pg_color_lerp(col, pg_rgb(40, 40, 50), 0.35f));
        int d = mb_v(pg_v3(mbv[b0 + i].x, mbv[b0 + i].y, -th * 0.5f), nn, 0.9f, 0.1f, pg_color_lerp(col, pg_rgb(40, 40, 50), 0.35f));
        mb_t(a, d, c); mb_t(a, c, b);
    }
    return mb_end();
}

static void build_set(void)
{
    g_strip_f = make_strip(160.0f, BOARD_H, 10, 3, 4.6f, C(255, 255, 255), C(170, 190, 215));
    g_strip_b = make_strip(160.0f, 34.0f, 10, 3, 5.6f, C(235, 245, 255), C(120, 150, 190));
    g_reed[0] = make_reed(0, 50.0f, 84.0f);
    g_reed[1] = make_reed(1, 50.0f, 84.0f);
    /* backdrop */
    mb_begin();
    quad_grid(pg_v3(-WALL_X, 230.0f, 0), pg_v3(2 * WALL_X, 0, 0), pg_v3(0, -60.0f, 0), 10, 3, pg_v3(0, 0, 1), C(255, 255, 255));
    g_back = mb_end();
    /* side walls: tin panels with stars; left faces +x, right faces -x */
    for (int s = 0; s < 2; s++) {
        mb_begin();
        float x = s ? WALL_X : -WALL_X, d = s ? -1.0f : 1.0f;
        quad_grid(pg_v3(x, 232.0f, PRO_Z), pg_v3(0, 0, BACK_Z - PRO_Z), pg_v3(0, -232.0f, 0), 4, 3, pg_v3(d, 0, 0), C(255, 255, 255));
        g_wall[s] = mb_end();
    }
    g_pil = pg_mesh_bevel_box(5.0f, 120.0f, 4.0f, 1.6f);
    g_beam = pg_mesh_bevel_box(165.0f, 20.0f, 4.0f, 2.0f);
    g_trim = pg_mesh_bevel_box(165.0f, 2.2f, 4.8f, 1.0f);
    g_plate = pg_mesh_bevel_box(99.0f, 10.5f, 2.2f, 1.6f);
    g_cog_b = make_cog(17.0f, 13.2f, 10, 4.0f, C(226, 84, 60));
    g_cog_s = make_cog(9.5f, 7.0f, 8, 4.0f, C(224, 190, 90));
    g_knob = pg_mesh_cylinder(2.0f, 3.0f, 6);
}

/* ------------------------------------------------------------------ lane logic */
static float board_top(int l, float x, float slide)       /* top of the front wave board at x (booth space) */
{
    float tw = 32.0f, u = (x - slide + 160.0f) / tw;
    return LTOP[l] + 4.6f * wave_prof(u - floorf(u));
}

static bool fig_hittable(const Fig *f)
{
    return f->on && f->t > 0.1f && f->hp > 0 && !f->down && f->ang < 0.25f && fabsf(f->x) < HIT_X;
}

static PG_V3 fig_center(const Fig *f, int l)
{
    const Spec *sp = &g_sp[f->kind][l == 0 ? 0 : 1];
    float bob = 1.2f * sinf(g_clock * 2.3f + f->ph);
    return pg_v3(f->x + sp->cdx * f->scale * (float)LDIR[l], LTOP[l] - HINGE_DROP + sp->cy * f->scale + bob, LZ[l] - FIG_DZ);
}

static float fig_half_len(int kind, float scale) { return g_sp[kind][0].len * 0.5f * scale; }

static int count_kind(int l, int kind)
{
    int n = 0;
    for (int i = 0; i < MAXF; i++) if (g_f[l][i].on && g_f[l][i].kind == kind) n++;
    return n;
}

static Fig *spawn_fig(int l, int kind, int role, float scale, float x)
{
    for (int i = 0; i < MAXF; i++) {
        Fig *f = &g_f[l][i];
        if (f->on) continue;
        memset(f, 0, sizeof *f);
        f->on = true; f->kind = kind; f->role = role; f->scale = scale * LS[l]; f->x = x; f->hp = kind == K_WHALE ? 2 : 1;
        f->ph = pg_rand_range(0, PG_TAU); f->ang = 1.0f; f->t = -0.1f;
        return f;
    }
    return NULL;
}

static bool entry_clear(int l, int kind, float scale)
{
    float ex = -(float)LDIR[l] * EDGE_X;
    float hl = fig_half_len(kind, scale * LS[l]);
    for (int i = 0; i < MAXF; i++) {
        const Fig *f = &g_f[l][i];
        if (!f->on) continue;
        float d = fabsf(f->x - ex) - fig_half_len(f->kind, f->scale) - hl;
        if (d < 26.0f) return false;
    }
    return true;
}

static int pick_kind(int l)
{
    float r = pg_randf();
    switch (g_prog) {
    case 0: return K_DUCK;
    case 1: case 2: case 4:
        if (l == 2) return r < 0.16f ? K_BOAT : K_DUCK;
        return r < (g_prog == 1 ? 0.42f : 0.28f) ? K_SWAN : (r < 0.55f && g_prog == 4 ? K_MALLARD : K_DUCK);
    case 3:
        if (l == 2) return (count_kind(2, K_WHALE) == 0 && r < 0.75f) ? K_WHALE : K_DUCK;
        return r < 0.25f ? K_SWAN : K_DUCK;
    default:
        if (l == 2) return r < 0.12f ? K_BOAT : K_DUCK;
        return r < 0.20f ? K_SWAN : (r < 0.40f ? K_MALLARD : K_DUCK);
    }
}

static bool lane_enabled(int l) { return !(g_prog == 0 && l == 2); }

static float lane_speed(int l)
{
    float s = PROG_SPEED[g_prog] * (l == 1 ? 1.05f : l == 2 ? (g_prog == 3 ? 0.66f : 0.92f) : 1.0f);
    return s * g_slow;
}

static void populate(bool instant)
{
    memset(g_f, 0, sizeof g_f);
    memset(g_fish, 0, sizeof g_fish);
    for (int l = 0; l < NL; l++) {
        g_lane[l].gap = pg_rand_range(1.0f, 2.2f);
        if (!lane_enabled(l)) continue;
        float x = -(float)LDIR[l] * 112.0f + pg_rand_range(-10, 10);
        int n = 0;
        while (n < 4 && fabsf(x) < 118.0f) {
            int kind = pick_kind(l);
            Fig *f = spawn_fig(l, kind, R_NORMAL, 1.0f, x);
            if (!f) break;
            f->t = instant ? 0.2f : -(0.25f + 0.22f * (float)n + 0.1f * (float)l);
            f->down = false;
            f->ang = instant ? 0.0f : 1.0f;
            x += (float)LDIR[l] * (fig_half_len(kind, LS[l]) * 2.0f + pg_rand_range(52.0f, 80.0f));
            n++;
        }
    }
    g_gold_t = g_prog == 2 ? 3.5f : 0.0f;
    g_fish_t = g_prog == 4 ? 2.0f : 0.0f;
    g_fam_t  = g_prog == 5 ? 2.5f : 0.0f;
}

static void spawn_family(void)
{
    int l = 1;
    float x0 = -(float)LDIR[l] * EDGE_X;
    Fig *m = spawn_fig(l, K_MALLARD, R_MOTHER, 1.08f, x0);
    if (!m) return;
    for (int k = 0; k < 3; k++) {
        Fig *c = spawn_fig(l, K_DUCK, R_KID, 0.58f, x0);
        if (c) { c->ph = (float)k * 1.3f; c->t = -(1.55f + 1.1f * (float)k); }
    }
}

static void spawn_fish(void)
{
    for (int i = 0; i < 2; i++) {
        Fish *f = &g_fish[i];
        if (f->on) continue;
        memset(f, 0, sizeof *f);
        float dir = pg_randf() < 0.5f ? -1.0f : 1.0f;
        f->on = true; f->T = 1.6f; f->x0 = pg_rand_range(-60.0f, 60.0f) - dir * 38.0f; f->x1 = f->x0 + dir * 76.0f;
        f->y0 = LTOP[1] - 8.0f; f->H = 62.0f; f->t = 0;
        return;
    }
}

static void add_lights(int n, PG_V3 at)
{
    for (int i = 0; i < n; i++) {
        if (g_light[NLIGHT - 1].on) break;
        for (int k = 0; k < NLIGHT; k++)
            if (!g_light[k].on) { g_light[k].on = true; g_light[k].pop = 1.0f; g_light[k].off_delay = 0; break; }
    }
    (void)at;
}

static int lights_on(void) { int n = 0; for (int k = 0; k < NLIGHT; k++) if (g_light[k].on) n++; return n; }

static void kids_spin(int l)
{
    for (int i = 0; i < MAXF; i++) {
        Fig *f = &g_f[l][i];
        if (f->on && f->role == R_KID && !f->down) { f->spinv = PG_TAU / 1.1f; f->spin = 0.01f; }
    }
    g_quack[0] = 0.05f; g_quack[1] = 0.30f; g_quack[2] = 0.52f;
}

static void do_chime(void)
{
    if (!g_active) return;
    int step = 3 + (g_combo < 9 ? g_combo : 9);
    pg_sfx_chime(step, 0.30f);
}

static void hit_fig(Fig *f, int l, float speed)
{
    PG_V3 at = fig_center(f, l);
    at.y += 6.0f; at.z += 12.0f;
    g_last_hit = at;
    g_since_hit = 0; g_slow = 1.0f;
    if (g_combo_t <= 0) g_combo = 0;
    g_combo_t = 2.6f;
    int pts = 1;
    PG_Color sc = C(255, 214, 70);
    if (f->kind == K_WHALE) {
        f->hp--;
        mw_fx_stars(pg_v3(at.x + 4.0f, at.y + 26.0f, at.z), 12, C(150, 230, 255));
        mw_fx_puff(pg_v3(at.x + 4.0f, at.y + 22.0f, at.z), 16.0f, C(200, 240, 255));
        mw_fx_shards(pg_v3(at.x + 4.0f, at.y + 24.0f, at.z), 8, C(150, 220, 255));
        if (f->hp > 0) { f->angv += 4.5f; }
        else { f->down = true; pts = 2; }
    } else {
        f->hp = 0; f->down = true;
        if (f->kind == K_GOLD) { pts = 3; sc = C(255, 240, 130); mw_fx_confetti(at, 48); }
        if (f->role == R_MOTHER) kids_spin(l);
    }
    mw_snd_knock_tin(speed);
    do_chime();
    g_combo++;
    mw_cheer(at);
    mw_fx_stars(at, 8, sc);
    if (g_phase == P_PLAY) add_lights(pts, at);
}

static void hit_fish(Fish *f, float speed)
{
    float s = f->t / f->T;
    PG_V3 at = pg_v3(fmix(f->x0, f->x1, s), f->y0 + 4.0f * f->H * s * (1.0f - s), LZ[1] - 28.0f);
    at.z += 8.0f;
    g_last_hit = at;
    g_since_hit = 0; g_slow = 1.0f;
    if (g_combo_t <= 0) g_combo = 0;
    g_combo_t = 2.6f;
    f->hit = true; f->spinv = (f->x1 > f->x0 ? -1.0f : 1.0f) * 9.0f;
    mw_snd_knock_tin(speed);
    do_chime();
    g_combo++;
    mw_cheer(at);
    if (g_phase == P_PLAY) add_lights(1, at);
}

static PG_V3 fish_pos(const Fish *f, float t)
{
    float s = clampf(t / f->T, 0, 1);
    return pg_v3(fmix(f->x0, f->x1, s), f->y0 + 4.0f * f->H * s * (1.0f - s), LZ[1] - 28.0f);
}

/* ------------------------------------------------------------------ init / shutdown */
static void next_programme(void)
{
    g_round++;
    g_prog = g_round % NPROG;
    g_slow = 1.0f;
    populate(false);
}

static void init(void)
{
    t_enamel = paint_enamel(); t_feather = paint_feather(); t_ring = paint_ring();
    t_wave[0] = paint_wave(34, 112, 222, 3); t_wave[1] = paint_wave(18, 158, 170, 13); t_wave[2] = paint_wave(54, 74, 190, 23);
    t_back = paint_backdrop(); t_reed = paint_reed(); t_icon = paint_icon();
    build_specs();
    build_set();
    memset(g_lane, 0, sizeof g_lane);
    memset(g_light, 0, sizeof g_light);
    g_round = 0; g_prog = 0; g_phase = P_PLAY; g_slow = 1.0f; g_clock = 0; g_active = false; g_since_hit = 0;
    for (int i = 0; i < 5; i++) g_cloud[i] = -130.0f + 62.0f * (float)i;
    populate(true);
}

static void shutdown(void)
{
    for (int k = 0; k < K_N; k++)
        for (int lod = 0; lod < 2; lod++) {
            Spec *sp = &g_sp[k][lod];
            if (sp->back) pg_mesh_free(sp->back);
            if (sp->body) pg_mesh_free(sp->body);
            for (int s = 0; s < 2; s++) { if (sp->det[s]) pg_mesh_free(sp->det[s]); if (sp->ring[s]) pg_mesh_free(sp->ring[s]); }
        }
    memset(g_sp, 0, sizeof g_sp);
    PG_Mesh **all[] = { &g_strip_f, &g_strip_b, &g_reed[0], &g_reed[1], &g_back, &g_wall[0], &g_wall[1], &g_pil, &g_beam, &g_trim, &g_plate, &g_cog_b, &g_cog_s, &g_knob };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ update */
static void update_fig(Fig *f, int l, float dt)
{
    if (f->t < 0.0f) { f->t += dt; f->ang = 1.0f; f->angv = 0; return; }           /* waits folded behind the reeds */
    f->t += dt;
    float tgt = f->down ? 1.0f : 0.0f;
    float k = f->down ? 150.0f : 46.0f, c = f->down ? 15.0f : 11.0f;
    if (f->t >= 0.0f) {
        f->angv += (k * (tgt - f->ang) - c * f->angv) * dt;
        f->ang += f->angv * dt;
        if (f->ang > 1.04f) { f->ang = 1.04f; if (f->angv > 0) f->angv = -f->angv * 0.25f; }
        if (f->ang < -0.04f) { f->ang = -0.04f; if (f->angv < 0) f->angv = 0; }
    }
    if (f->spinv != 0.0f) {
        f->spin += f->spinv * dt;
        if (f->spin >= PG_TAU) { f->spin = 0; f->spinv = 0; }
    }
    f->x += (float)LDIR[l] * g_lane[l].speed * dt;
    if (f->x * (float)LDIR[l] > EXIT_X && !f->down) { f->down = true; }                  /* slips behind the reeds */
    if (f->x * (float)LDIR[l] > GONE_X) f->on = false;
}

static void update(bool active)
{
    const float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    if (g_flicker > 0) g_flicker = fmaxf(0.0f, g_flicker - dt);
    if (g_combo_t > 0) g_combo_t -= dt;
    for (int i = 0; i < 3; i++)
        if (g_quack[i] > 0) {
            g_quack[i] -= dt;
            if (g_quack[i] <= 0 && g_active) pg_tone(PG_WAVE_TRI, 640.0f + 90.0f * (float)i, 430.0f, 85.0f, 0.12f);
        }
    /* quiet for 30 s: slow down and bunch up */
    g_since_hit += dt;
    float slow_t = (active && g_since_hit > 30.0f && g_phase == P_PLAY) ? 0.72f : 1.0f;
    g_slow += (slow_t - g_slow) * (1.0f - expf(-0.8f * dt));
    for (int l = 0; l < NL; l++) {
        Lane *ln = &g_lane[l];
        ln->speed = lane_speed(l);
        ln->slide_f = 5.5f * sinf(g_clock * 0.33f + (float)l * 1.7f);
        ln->slide_b = -6.5f * sinf(g_clock * 0.27f + 1.0f + (float)l * 2.1f);
        if (ln->rattle > 0.01f) { ln->rt += dt; ln->rattle *= expf(-4.2f * dt); } else ln->rattle = 0;
        for (int i = 0; i < MAXF; i++) if (g_f[l][i].on) update_fig(&g_f[l][i], l, dt);
        if (!lane_enabled(l) || g_phase == P_SWITCH) continue;
        int alive = 0;
        for (int i = 0; i < MAXF; i++) if (g_f[l][i].on && !g_f[l][i].down) alive++;
        if (alive < 2 && ln->gap > 1.1f) ln->gap = 1.1f;                          /* never an empty lane for long */
        ln->gap -= dt;
        if (ln->gap <= 0) {
            int kind = pick_kind(l);
            if (g_prog == 5 && l == 1 && g_fam_t > 0) { ln->gap = 0.5f; continue; }       /* leave room for the family */
            if (entry_clear(l, kind, 1.0f)) {
                spawn_fig(l, kind, R_NORMAL, 1.0f, -(float)LDIR[l] * EDGE_X);
                ln->gap = pg_rand_range(3.0f, 4.8f) * (30.0f / fmaxf(lane_speed(l), 12.0f)) * (g_since_hit > 30.0f ? 0.62f : 1.0f);
            } else ln->gap = 0.4f;
        }
    }
    /* special figures */
    if (g_phase == P_PLAY) {
        if (g_prog == 2) {
            bool any = false;
            for (int l = 0; l < NL; l++) if (count_kind(l, K_GOLD)) any = true;
            if (!any) {
                g_gold_t -= dt;
                if (g_gold_t <= 0) {
                    int l = pg_rand_int(0, 2);
                    if (entry_clear(l, K_GOLD, 1.12f)) { spawn_fig(l, K_GOLD, R_NORMAL, 1.12f, -(float)LDIR[l] * EDGE_X); g_gold_t = pg_rand_range(6.0f, 9.0f); }
                    else g_gold_t = 0.5f;
                }
            }
        }
        if (g_prog == 4) {
            g_fish_t -= dt;
            int n = 0; for (int i = 0; i < 2; i++) if (g_fish[i].on) n++;
            if (g_fish_t <= 0 && n < 2) { spawn_fish(); g_fish_t = pg_rand_range(2.4f, 3.8f); }
        }
        if (g_prog == 5) {
            bool any = false;
            for (int i = 0; i < MAXF; i++) if (g_f[1][i].on && g_f[1][i].role != R_NORMAL && fabsf(g_f[1][i].x) < EDGE_X - 2.0f) any = true;
            if (!any) {
                g_fam_t -= dt;
                if (g_fam_t <= 0) { bool clear = entry_clear(1, K_MALLARD, 1.08f); if (clear) { spawn_family(); g_fam_t = 5.0f; } else g_fam_t = 0.4f; }
            } else g_fam_t = fmaxf(g_fam_t, 1.5f);
        }
    }
    for (int i = 0; i < 2; i++) {
        Fish *f = &g_fish[i];
        if (!f->on) continue;
        f->t += dt;
        if (f->hit) f->spin += f->spinv * dt;
        if (f->t > f->T) f->on = false;
    }
    /* meter */
    for (int k = 0; k < NLIGHT; k++) {
        Light *L = &g_light[k];
        if (L->off_delay > 0) { L->off_delay -= dt; if (L->off_delay <= 0) L->on = false; }
        float tgt = L->on ? 1.0f : 0.0f;
        L->lit += (tgt - L->lit) * (1.0f - expf(-(L->on ? 14.0f : 5.0f) * dt));
        if (L->pop > 0) L->pop = fmaxf(0, L->pop - dt * 2.2f);
    }
    /* round flow */
    switch (g_phase) {
    case P_PLAY:
        if (lights_on() >= NLIGHT && active) { g_phase = P_WIN; g_pt = 0; mw_prize(g_last_hit.y > 0 ? g_last_hit : pg_v3(0, 130, -150)); }
        break;
    case P_WIN:
        g_pt += dt;
        if (g_pt > 1.2f && ((!mw_prize_busy()) || g_pt > 8.0f)) {
            g_phase = P_SWITCH; g_pt = 0;
            for (int k = 0; k < NLIGHT; k++) g_light[k].off_delay = 0.06f + 0.085f * (float)k;       /* the lights sweep out */
            for (int l = 0; l < NL; l++) for (int i = 0; i < MAXF; i++) if (g_f[l][i].on && !g_f[l][i].down) { g_f[l][i].down = true; g_f[l][i].hp = 0; }
            for (int i = 0; i < 2; i++) g_fish[i].on = false;
            if (g_active) pg_sfx_whoosh(0.25f);
        }
        break;
    case P_SWITCH:
        g_pt += dt;
        if (g_pt > 1.1f) { g_phase = P_PLAY; for (int k = 0; k < NLIGHT; k++) { g_light[k].on = false; g_light[k].off_delay = 0; } next_programme(); g_since_hit = 0; }
        break;
    default: break;
    }
    /* wheel and chain turn with the front lane */
    float v = g_lane[0].speed;
    g_gear += v * dt / 17.0f;
    g_chain += v * dt;
    for (int i = 0; i < 5; i++) { g_cloud[i] += (3.0f + (float)i * 0.7f) * dt; if (g_cloud[i] > 200.0f) g_cloud[i] = -200.0f; }
}

/* ------------------------------------------------------------------ ball collision and aiming */
static void rattle_lane(int l, PG_V3 at, float speed)
{
    g_lane[l].rattle = 1.0f; g_lane[l].rt = 0;
    mw_fx_shards(at, 9, l == 0 ? C(60, 140, 240) : l == 1 ? C(40, 190, 196) : C(80, 110, 230));
    mw_fx_shards(at, 5, C(250, 252, 246));
    mw_snd_knock_tin(speed);
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    float speed = pg_v3_len(b->v);
    /* proscenium: pillars and beam are tin */
    {
        PG_V3 imp;
        if (b->p.z < PRO_Z + 12.0f && b->p.z > PRO_Z - 12.0f) {
            bool h = mw_ball_vs_box(b, pg_v3(-162, 0, PRO_Z - 4), pg_v3(-WALL_X, 240, PRO_Z + 4), 0.35f, &imp)
                  || mw_ball_vs_box(b, pg_v3(WALL_X, 0, PRO_Z - 4), pg_v3(162, 240, PRO_Z + 4), 0.35f, &imp)
                  || mw_ball_vs_box(b, pg_v3(-162, 190, PRO_Z - 4), pg_v3(162, 245, PRO_Z + 4), 0.35f, &imp);
            if (h) { mw_snd_knock_tin(speed * 0.5f); return; }
        }
    }
    for (int l = 0; l < NL; l++) {
        for (int i = 0; i < MAXF; i++) {
            Fig *f = &g_f[l][i];
            if (!fig_hittable(f)) continue;
            PG_V3 c = fig_center(f, l);
            const Spec *sp = &g_sp[f->kind][l == 0 ? 0 : 1];
            float R = sp->hr * f->scale + b->r * 0.8f;
            PG_V3 d = pg_v3_sub(b->p, c);
            if (pg_v3_dot(d, d) < R * R) {
                hit_fig(f, l, fmaxf(speed, 300.0f));
                b->v = pg_v3(b->v.x * 0.05f, -20.0f, b->v.z * 0.03f);
                b->live = false;
                return;
            }
        }
    }
    for (int i = 0; i < 2; i++) {
        Fish *f = &g_fish[i];
        if (!f->on || f->hit) continue;
        PG_V3 c = fish_pos(f, f->t);
        float R = 17.0f * 1.3f + b->r * 0.8f;
        PG_V3 d = pg_v3_sub(b->p, c);
        if (pg_v3_dot(d, d) < R * R) { hit_fish(f, fmaxf(speed, 300.0f)); b->live = false; return; }
    }
    for (int l = 0; l < NL; l++) {
        float zf = LZ[l];
        if (b->p.z > zf - 7.0f && b->p.z < zf + 2.0f + b->r * 0.8f && fabsf(b->p.x) < WALL_X) {
            float top = board_top(l, b->p.x, g_lane[l].slide_f);
            if (b->p.y < top + b->r * 0.35f && b->p.y > LTOP[l] - BOARD_H) {
                PG_V3 at = pg_v3(b->p.x, fminf(b->p.y + 4.0f, top), zf + 4.0f);
                rattle_lane(l, at, fmaxf(speed * 0.5f, 220.0f));
                mw_fx_ring(at, 26.0f, C(210, 240, 255));
                b->live = false;
                return;
            }
        }
    }
    if (b->p.z < BACK_Z + 8.0f + b->r * 0.5f) {
        g_flicker = 0.9f;
        PG_V3 at = pg_v3(b->p.x, b->p.y, BACK_Z + 6.0f);
        mw_fx_puff(at, 22.0f, C(255, 214, 150));
        mw_fx_ring(at, 40.0f, C(255, 226, 150));
        mw_snd_knock_tin(fmaxf(speed * 0.4f, 160.0f));
        b->live = false;
        return;
    }
}

typedef struct { PG_V3 c; float R; } Tgt;

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    Tgt tg[NL * MAXF + 2];
    int n = 0;
    for (int l = 0; l < NL; l++)
        for (int i = 0; i < MAXF; i++) {
            const Fig *f = &g_f[l][i];
            if (!fig_hittable(f)) continue;
            PG_V3 c = fig_center(f, l);
            float T = pg_v3_len(pg_v3_sub(c, ro)) / 900.0f;            /* the figure keeps moving while the ball flies */
            c.x += (float)LDIR[l] * g_lane[l].speed * T;
            if (fabsf(c.x) > HIT_X + 10.0f) continue;
            tg[n++] = (Tgt){ c, g_sp[f->kind][l == 0 ? 0 : 1].hr * f->scale };
        }
    for (int i = 0; i < 2; i++) {
        const Fish *f = &g_fish[i];
        if (!f->on || f->hit) continue;
        PG_V3 c0 = fish_pos(f, f->t);
        float T = pg_v3_len(pg_v3_sub(c0, ro)) / 900.0f;
        if (f->t + T > f->T - 0.15f) continue;
        tg[n++] = (Tgt){ fish_pos(f, f->t + T), 17.0f * 1.3f };
    }
    int best = -1;
    float best_score = 1e30f;
    PG_V3 best_d = pg_v3(0, 0, 0);
    for (int i = 0; i < n; i++) {
        PG_V3 oc = pg_v3_sub(tg[i].c, ro);
        float tc = pg_v3_dot(oc, rd);
        if (tc < 30.0f) continue;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, tc));
        PG_V3 d = pg_v3_sub(q, tg[i].c);
        float dist = pg_v3_len(d);
        if (dist > 1.38f * tg[i].R) continue;
        float score = dist <= tg[i].R * 0.95f ? tc : 1e6f + dist / tg[i].R;
        if (score < best_score) { best_score = score; best = i; best_d = d; }
    }
    if (best >= 0) {
        float Rs = 0.8f * tg[best].R;
        float l = pg_v3_len(best_d), lim = 0.7f * Rs;
        if (l > lim) best_d = pg_v3_scale(best_d, lim / l);
        float hz = sqrtf(fmaxf(Rs * Rs - pg_v3_dot(best_d, best_d), 4.0f));
        *hit = pg_v3_sub(pg_v3_add(tg[best].c, best_d), pg_v3_scale(rd, hz));
        return true;
    }
    if (rd.z > -1e-3f) return false;
    /* the frame: rays that cross the proscenium plane outside the window belong to the shell and the tin posts */
    float t;
    if (!mw_ray_plane_z(ro, rd, PRO_Z + 6.0f, &t)) return false;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t));
    if (fabsf(q.x) > WALL_X - 2.0f || q.y > 188.0f || q.y < 60.0f) return false;
    for (int l = 0; l < NL; l++) {
        if (!mw_ray_plane_z(ro, rd, LZ[l] + 3.0f, &t)) continue;
        PG_V3 p = pg_v3_add(ro, pg_v3_scale(rd, t));
        if (fabsf(p.x) > WALL_X - 4.0f) break;
        float top = board_top(l, p.x, g_lane[l].slide_f);
        if (p.y < top - 1.5f && p.y > LTOP[l] - BOARD_H + 6.0f) { *hit = p; return true; }
    }
    if (!mw_ray_plane_z(ro, rd, BACK_Z + 10.0f, &t)) return false;
    q = pg_v3_add(ro, pg_v3_scale(rd, t));
    if (fabsf(q.x) > WALL_X - 6.0f || q.y > 214.0f || q.y < 40.0f) return false;
    *hit = q;
    return true;
}

static PG_V3 hint(void)
{
    for (int l = 0; l < NL; l++) {
        int best = -1; float bd = 1e30f;
        for (int i = 0; i < MAXF; i++) {
            const Fig *f = &g_f[l][i];
            if (!fig_hittable(f)) continue;
            float d = fabsf(f->x);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) { PG_V3 c = fig_center(&g_f[l][best], l); c.z += 14.0f; return c; }
    }
    return pg_v3(0, LTOP[0] + 14.0f, LZ[0] - 8.0f);
}

/* ------------------------------------------------------------------ drawing */
static void draw_fig(const Fig *f, int l, bool near_detail)
{
    if (!f->on || f->ang > 0.985f) return;
    if (fabsf(f->x) > EDGE_X + 40.0f) return;
    const Spec *sp = &g_sp[f->kind][l == 0 ? 0 : 1];
    float hinge = LTOP[l] - HINGE_DROP;
    float bob = 1.2f * sinf(g_clock * 2.3f + f->ph) * (1.0f - clampf(f->ang * 2.0f, 0, 1));
    float sway = 0.045f * sinf(g_clock * 1.7f + f->ph * 1.3f);
    float th = (LDIR[l] < 0 ? PG_PI : 0.0f) + f->spin;
    float al = f->ang * sp->maxang;
    PG_M4 M = m_fig(f->x, hinge + bob, LZ[l] - FIG_DZ, sway, -al, th, f->scale);
    float st = sinf(th), ct = cosf(th);
    int a = ct >= 0 ? 0 : 1;
    bool head_near = st < -0.3f;
    PG_Color white = pg_rgb(255, 255, 255);
    if (head_near) { mw_mesh(sp->body, t_enamel, &M, white, PG3D_BG); mw_mesh(sp->back, t_enamel, &M, white, PG3D_BG); }
    else           { mw_mesh(sp->back, t_enamel, &M, white, PG3D_BG); mw_mesh(sp->body, t_enamel, &M, white, PG3D_BG); }
    if (sp->det[a]) mw_mesh(sp->det[a], sp->dtex, &M, white, PG3D_BG);
    if (sp->ring[a]) mw_mesh(sp->ring[a], t_ring, &M, white, PG3D_BG);
    (void)near_detail;
    if (f->kind == K_GOLD && f->ang < 0.2f && fabsf(f->x) < HIT_X + 10.0f) {
        PG_V3 c = fig_center(f, l);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(c.x, c.y + 2.0f, c.z + 10.0f), 52.0f, 40.0f, 0, pg_rgba(255, 190, 60, (uint8_t)(70 + 30 * sinf(g_clock * 2.0f + f->ph))), PG3D_ADDITIVE);
        for (int k = 0; k < 3; k++) {
            float ph = g_clock * 1.7f + (float)k * 2.1f + f->ph;
            float aa = 0.35f + 0.65f * (0.5f + 0.5f * sinf(ph));
            PG_V3 sp3 = pg_v3(c.x + (k == 0 ? -14.0f : k == 1 ? 15.0f : 2.0f), c.y + (k == 0 ? 12.0f : k == 1 ? 6.0f : 18.0f), c.z + 14.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), sp3, 9.0f * aa + 3.0f, 9.0f * aa + 3.0f, g_clock * 0.4f + (float)k, pg_rgba(255, 240, 170, (uint8_t)(230 * aa)), PG3D_ADDITIVE);
        }
    }
    if (f->ang < 0.15f && fabsf(f->x) < HIT_X && f->kind != K_BOAT) {            /* glossy highlight on the top front of the body */
        PG_V3 c = fig_center(f, l);
        mw_shine(pg_v3(c.x - 3.0f * (float)LDIR[l], c.y + 2.0f, c.z + 2.0f), 8.0f * f->scale, 0.45f);
    }
}

static void draw_lane(int l, bool detail)
{
    const Lane *ln = &g_lane[l];
    float rx = 0, ry = 0;
    if (ln->rattle > 0.0f) { rx = ln->rattle * 1.7f * sinf(ln->rt * 52.0f); ry = ln->rattle * 0.7f * sinf(ln->rt * 63.0f + 1.0f); }
    PG_M4 mb = pg_m4_translate(ln->slide_b, LTOP[l] + 6.0f, LZ[l] - 27.0f);
    mw_mesh(g_strip_b, t_wave[l], &mb, C(150, 176, 225), PG3D_BG);
    for (int i = 0; i < MAXF; i++) draw_fig(&g_f[l][i], l, detail);
    PG_M4 mf = pg_m4_translate(ln->slide_f + rx, LTOP[l] + ry, LZ[l]);
    mw_mesh(g_strip_f, t_wave[l], &mf, C(255, 255, 255), PG3D_BG);
    for (int s = 0; s < 2; s++) {
        float ex = (s ? -1.0f : 1.0f) * 130.0f;
        PG_M4 mr = pg_m4_translate(ex, LTOP[l] - 4.0f, LZ[l] + 5.0f);
        mw_mesh(g_reed[s], t_reed, &mr, C(255, 255, 255), PG3D_BG);
    }
}

static void draw_fish_fig(const Fish *f, bool shine)
{
    if (!f->on) return;
    const Spec *sp = &g_sp[K_FISH][0];
    PG_V3 p = fish_pos(f, f->t);
    float s = clampf(f->t / f->T, 0, 1);
    float dir = f->x1 >= f->x0 ? 1.0f : -1.0f;
    float slope = 4.0f * f->H * (1.0f - 2.0f * s) / fabsf(f->x1 - f->x0) * dir;       /* dy/dx along travel */
    float pitch = atanf(slope * dir) * 0.9f;
    float th = (dir < 0 ? PG_PI : 0.0f);
    float rz = dir > 0 ? pitch : -pitch;
    PG_M4 M = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_z(rz + (f->hit ? f->spin : 0.0f)), pg_m4_mul(pg_m4_rot_y(th), pg_m4_scale(1.3f, 1.3f, 1.3f))));
    PG_Color white = pg_rgb(255, 255, 255);
    int a = cosf(th) >= 0 ? 0 : 1;
    mw_mesh(sp->back, t_enamel, &M, white, PG3D_BG);
    mw_mesh(sp->body, t_enamel, &M, white, PG3D_BG);
    mw_mesh(sp->det[a], sp->dtex, &M, white, PG3D_BG);
    mw_mesh(sp->ring[a], t_ring, &M, white, PG3D_BG);
    if (shine) mw_shine(pg_v3(p.x, p.y + 4.0f, p.z + 4.0f), 9.0f, 0.5f);
    float wy = LTOP[1] + 2.0f;                                          /* a little splash where it leaves / lands */
    if (p.y < wy + 6.0f) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(p.x, wy + 3.0f, LZ[1] - 20.0f), 20.0f, 9.0f, 0, pg_rgba(220, 245, 255, 150), PG3D_ADDITIVE);
}

static void draw_stage_back(void)
{
    PG_M4 m = pg_m4_translate(0, 0, BACK_Z);
    mw_mesh(g_back, t_back, &m, pg_rgb(255, 255, 255), PG3D_BG);
    for (int s = 0; s < 2; s++) {
        PG_M4 w = pg_m4_identity();
        mw_mesh(g_wall[s], mw_tex(MW_TEX_STARS), &w, C(30, 66, 128), PG3D_BG);
    }
    for (int i = 0; i < 5; i++) {                                         /* clouds drifting slowly in front of the sky */
        float x = g_cloud[i], y = 150.0f + 18.0f * sinf((float)i * 2.3f) + (i & 1 ? 12.0f : 0.0f);
        float fade = clampf((WALL_X - 8.0f - fabsf(x)) / 30.0f, 0, 1);
        if (fade <= 0.01f) continue;
        for (int k = 0; k < 3; k++) {
            PG_V3 p = pg_v3(x + (float)(k - 1) * 12.0f, y + (k == 1 ? 5.0f : 0.0f), BACK_Z + 3.0f + (float)k * 0.1f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 24.0f, 13.0f, 0, pg_rgba(255, 232, 206, (uint8_t)(190 * fade)), PG3D_BG | PG3D_UNLIT);
        }
    }
}

static void draw_bulbs(float t, bool detail)
{
    float fl = 1.0f;
    if (g_flicker > 0) { float u = 1.0f - g_flicker / 0.9f; fl = 1.0f - 0.6f * sinf(u * PG_PI); }      /* one slow dip, no strobing */
    int n = 0;
    for (int i = 0; i < 17; i++) {
        float k = (0.78f + 0.22f * sinf(t * 1.6f + (float)(n++) * 0.55f)) * fl;
        PG_V3 p = pg_v3(-144.0f + 18.0f * (float)i, 189.0f, PRO_Z + 6.0f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 6.0f, 6.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(220 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT);
        if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 17.0f, 17.0f, 0, pg_rgba(255, 200, 100, (uint8_t)(120 * k)), PG3D_ADDITIVE);
    }
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 7; i++) {
            float k = (0.78f + 0.22f * sinf(t * 1.6f + (float)(n++) * 0.55f)) * fl;
            PG_V3 p = pg_v3(side ? 145.0f : -145.0f, 168.0f - 22.0f * (float)i, PRO_Z + 6.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 6.0f, 6.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(220 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT);
            if (detail && (i & 1) == 0) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 15.0f, 15.0f, 0, pg_rgba(255, 200, 100, (uint8_t)(110 * k)), PG3D_ADDITIVE);
        }
}

static void draw_meter(float t)
{
    PG_M4 m = pg_m4_translate(0, 207.0f, PRO_Z + 5.0f);
    mw_mesh(g_plate, mw_tex(MW_TEX_PAINT), &m, C(10, 36, 56), 0);
    for (int k = 0; k < NLIGHT; k++) {
        const Light *L = &g_light[k];
        float x = ((float)k - 3.5f) * 22.0f;
        float sc = 1.0f + 0.55f * L->pop * L->pop;
        PG_Color off = C(100, 128, 152), gold = C(255, 214, 64);
        PG_Color c = pg_color_lerp(off, gold, clampf(L->lit, 0, 1));
        PG_V3 p = pg_v3(x, 207.0f, PRO_Z + 8.0f);
        float w = 19.0f * sc, h = 19.0f * sc;
        mw_sprite(t_icon, p, w, h, 0, c, PG3D_UNLIT);
        if (L->lit > 0.08f) {
            float pulse = 0.8f + 0.2f * sinf(t * 2.4f + (float)k);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, 207.0f, PRO_Z + 8.5f), 40.0f * sc, 40.0f * sc, 0, pg_rgba(255, 200, 80, (uint8_t)(150 * L->lit * pulse)), PG3D_ADDITIVE);
        }
    }
}

static void draw_frame(float t, bool detail)
{
    PG_Color tin = C(24, 128, 144), gold = C(236, 190, 70);
    for (int s = 0; s < 2; s++) {
        PG_M4 m = pg_m4_translate(s ? 155.0f : -155.0f, 120.0f, PRO_Z);
        mw_mesh(g_pil, mw_tex(MW_TEX_PAINT), &m, tin, 0);
    }
    PG_M4 mbm = pg_m4_translate(0, 214.0f, PRO_Z);
    mw_mesh(g_beam, mw_tex(MW_TEX_PAINT), &mbm, tin, 0);
    PG_M4 mt = pg_m4_translate(0, 192.2f, PRO_Z + 0.4f);
    mw_mesh(g_trim, mw_tex(MW_TEX_METAL), &mt, gold, 0);
    draw_bulbs(t, detail);
    draw_meter(t);
}

static void draw_chain_gear(bool detail)
{
    const PG_V3 c1 = { 133.0f, 99.0f, PRO_Z + 9.0f }, c2 = { 133.0f, 130.0f, PRO_Z + 9.0f };
    PG_M4 m = pg_m4_mul(pg_m4_translate(c1.x, c1.y, c1.z), pg_m4_rot_z(g_gear));
    mw_mesh(g_cog_b, mw_tex(MW_TEX_METAL), &m, C(255, 255, 255), 0);
    PG_M4 ms = pg_m4_mul(pg_m4_translate(c2.x, c2.y, c2.z), pg_m4_rot_z(-g_gear * 17.0f / 9.5f));
    mw_mesh(g_cog_s, mw_tex(MW_TEX_METAL), &ms, C(255, 255, 255), 0);
    PG_M4 mk = pg_m4_mul(pg_m4_translate(c1.x + 9.0f * cosf(g_gear), c1.y + 9.0f * sinf(g_gear), c1.z + 5.0f), pg_m4_rot_x(PG_PI * 0.5f));
    mw_mesh(g_knob, mw_tex(MW_TEX_PAINT), &mk, C(220, 50, 50), 0);
    if (!detail) return;
    /* the chain: a stadium around the two wheels, links crawling along it */
    const float R1 = 13.6f, R2 = 6.9f, d = c2.y - c1.y;
    float nyy = (R1 - R2) / d, nxx = sqrtf(1.0f - nyy * nyy);
    float aR = atan2f(nyy, nxx);                                    /* tangent normal angle on the right */
    float lenT = sqrtf(d * d - (R1 - R2) * (R1 - R2));
    float arc1 = R1 * (PG_PI + 2.0f * aR), arc2 = R2 * (PG_PI - 2.0f * aR);
    float total = 2.0f * lenT + arc1 + arc2;
    int links = 30;
    for (int i = 0; i < links; i++) {
        float s = fmodf(g_chain * 0.9f + (float)i * total / (float)links, total);
        float x, y, tang;
        if (s < lenT) {                                              /* right run, upwards */
            float f = s / lenT;
            x = fmix(c1.x + R1 * nxx, c2.x + R2 * nxx, f); y = fmix(c1.y + R1 * nyy, c2.y + R2 * nyy, f);
            tang = atan2f(c2.y - c1.y + (R2 - R1) * nyy, (R2 - R1) * nxx);
        } else if (s < lenT + arc2) {                                /* over the small wheel */
            float a = aR + (s - lenT) / R2;
            x = c2.x + R2 * cosf(a); y = c2.y + R2 * sinf(a); tang = a + PG_PI * 0.5f;
        } else if (s < 2.0f * lenT + arc2) {                         /* left run, downwards */
            float f = (s - lenT - arc2) / lenT;
            x = fmix(c2.x - R2 * nxx, c1.x - R1 * nxx, f); y = fmix(c2.y + R2 * nyy, c1.y + R1 * nyy, f);
            tang = atan2f(-(c2.y - c1.y) + (R2 - R1) * nyy, -(R2 - R1) * nxx) + PG_PI;
        } else {                                                     /* under the big wheel */
            float a = PG_PI - aR + (s - 2.0f * lenT - arc2) / R1;
            x = c1.x + R1 * cosf(a); y = c1.y + R1 * sinf(a); tang = a + PG_PI * 0.5f;
        }
        PG_Color lc = (i & 1) ? C(120, 120, 134) : C(196, 198, 212);
        mw_sprite(pg3d_white(), pg_v3(x, y, c1.z + 3.6f), 4.0f, 2.2f, tang, lc, PG3D_UNLIT);
    }
}

static void draw_street(void)
{
    PG_M4 mbk = pg_m4_translate(0, 0, BACK_Z);
    mw_mesh(g_back, t_back, &mbk, pg_rgb(255, 255, 255), PG3D_BG);
    for (int s = 0; s < 2; s++) { PG_M4 w = pg_m4_identity(); mw_mesh(g_wall[s], mw_tex(MW_TEX_STARS), &w, C(30, 66, 128), PG3D_BG); }
    for (int l = NL - 1; l >= 0; l--) {
        if (!lane_enabled(l)) continue;
        for (int i = 0; i < MAXF; i++) {                               /* figures as flat tinted silhouettes */
            const Fig *f = &g_f[l][i];
            if (!f->on || f->ang > 0.5f || fabsf(f->x) > HIT_X + 20.0f) continue;
            PG_V3 c = fig_center(f, l);
            PG_Color col = f->kind == K_SWAN ? C(250, 246, 236) : f->kind == K_WHALE ? C(70, 112, 198) : f->kind == K_GOLD ? C(255, 190, 40)
                         : f->kind == K_BOAT ? C(200, 60, 60) : f->kind == K_MALLARD ? C(70, 110, 90) : C(255, 214, 40);
            float sz = g_sp[f->kind][1].len * f->scale * 0.62f;
            mw_sprite(t_icon, pg_v3(c.x, c.y + 4.0f, c.z), sz, sz, 0, col, PG3D_BG | 0);
        }
        PG_M4 mf = pg_m4_translate(g_lane[l].slide_f, LTOP[l], LZ[l]);
        mw_mesh(g_strip_f, t_wave[l], &mf, C(255, 255, 255), PG3D_BG);
        for (int s = 0; s < 2; s++) { PG_M4 mr = pg_m4_translate((s ? -1.0f : 1.0f) * 130.0f, LTOP[l] - 4.0f, LZ[l] + 5.0f); mw_mesh(g_reed[s], t_reed, &mr, C(255, 255, 255), PG3D_BG); }
    }
    PG_Color tin = C(24, 128, 144);
    for (int s = 0; s < 2; s++) { PG_M4 m = pg_m4_translate(s ? 155.0f : -155.0f, 120.0f, PRO_Z); mw_mesh(g_pil, mw_tex(MW_TEX_PAINT), &m, tin, 0); }
    PG_M4 mbm = pg_m4_translate(0, 214.0f, PRO_Z);
    mw_mesh(g_beam, mw_tex(MW_TEX_PAINT), &mbm, tin, 0);
    for (int i = 0; i < 17; i += 2) {
        float k = 0.8f + 0.2f * sinf(g_clock * 1.6f + (float)i * 0.55f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(-144.0f + 18.0f * (float)i, 189.0f, PRO_Z + 6.0f), 7.0f, 7.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(220 * k), (uint8_t)(120 * k), 255), PG3D_UNLIT);
    }
    for (int k = 0; k < NLIGHT; k++)
        mw_sprite(t_icon, pg_v3(((float)k - 3.5f) * 22.0f, 207.0f, PRO_Z + 8.0f), 19.0f, 19.0f, 0, g_light[k].on ? C(255, 214, 64) : C(100, 128, 152), PG3D_UNLIT);
}

static void draw(bool active)
{
    float t = g_clock;
    if (!active) { draw_street(); return; }
    draw_stage_back();
    for (int l = NL - 1; l >= 0; l--) {
        draw_lane(l, active);
        if (l == 2) for (int i = 0; i < 2; i++) draw_fish_fig(&g_fish[i], active);
    }
    draw_frame(t, active);
    draw_chain_gear(active);
}

static void enter(void) {}

const MwBooth mw_booth_ducks = {
    "ducks",
    { { 36, 170, 190, 255 }, { 250, 244, 224, 255 }, { 150, 44, 50, 255 }, { 20, 110, 130, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};

/* booth_cans.c - CAN SMASH.
 *
 * A stack of shiny ribbed tin cans stands on a round dark pedestal in the middle of a big moulded tub (yellow,
 * or a red case with blue wings) in front of a painted red board and a brick wall.  The child throws floppy
 * BEAN BAGS (a bag lands with a soft thud and hardly bounces) and knocks every can off the pedestal.
 *
 * Physics: phys3 rigid bodies, three spheres on the can's axis so a can stands on its end while asleep and rolls
 * like a can once it is hit.  Cans are light (0.6..0.75) so they fly and clatter.  Asleep until hit; every can that
 * stands on others declares mw_body_rests_on.  Static boxes: tub floor, front lip, two wings, back wall, ceiling,
 * booth floor, counter, up to two pedestals = 10 of MW_RB_BOXES (12).
 *
 * A can counts as DOWN (one cheer) when it has left the pedestal, or has lain on it for 3 s.  All down: prize,
 * then the next stack is built, cans hopping up one by one with tinny clinks.
 *
 * Rounds (cycle of six; labels and tub colours change every cycle):
 *   1 three cans 2-1      2 pyramid 3-2-1      3 two pedestals 2-1 + 2-1
 *   4 a tall wobbly tower of five      5 a 4-3-2-1 wall      6 pyramid with a golden top can (confetti)
 * Every fourth round one can hides a spring snake that boings out when it falls.
 * Helping: aim() accepts rays within 1.4x of a standing can sphere; after 40 s with leftovers the same round is
 * quietly re-racked.
 *
 * Booth space: tub floor y = 82, pedestal centre z = -154, pedestal tops 96..108.
 */
#include "midway.h"

#include <math.h>
#include <string.h>

#define FLOOR_Y   82.0f
#define TUB_X     138.0f
#define TUB_ZF   (-84.0f)
#define TUB_ZB   (-242.0f)
#define PED_Z    (-154.0f)
#define MAXC      10
#define MAXP      2

enum { PH_PLAY, PH_WIN, PH_CLEAR, PH_BUILD };

typedef struct { float x, z, r, top; } Ped;
typedef struct {
    float x, y, z, s;             /* home origin (base of the can), scale */
    int   ped, tier, bi, sup0, sup1, kind;
    bool  golden, down, landed, snake;
    float snake_t;
} Can;

static MwWorld g_w;
static Can  g_c[MAXC];
static Ped  g_p[MAXP];
static int  g_nc, g_np;
static int  g_round, g_phase;
static float g_t, g_idle, g_away, g_clock;
static bool g_rerack, g_disturbed;

static PG_Mesh *g_can, *g_can_lo, *g_ped_side, *g_ped_top, *g_floor, *g_wall[3], *g_board, *g_lip, *g_bag;
static PG_Mesh *g_quad, *g_torus, *g_pom;
static PG_Tex   g_tcan[4], g_tped_side, g_tped_top, g_tfloor, g_tbrick, g_tboard, g_tbag;

/* can profile: (radius, y) from the bottom up; 26 cm tall, 20 cm wide, two ribs, rolled rims */
static const float CAN_PROF[] = {
    0.01f, 0.0f,  8.8f, 0.0f,  10.0f, 0.8f,  9.45f, 2.4f,  9.45f, 7.6f,  8.95f, 9.0f,  9.45f, 10.4f,
    9.45f, 15.6f,  8.95f, 17.0f,  9.45f, 18.4f,  9.45f, 23.6f,  10.0f, 25.2f,  8.8f, 26.0f,  0.01f, 26.0f
};
#define CAN_N 14
static const float CAN_PROF_LO[] = {
    0.01f, 0.0f,  8.8f, 0.0f,  10.0f, 0.8f,  9.45f, 2.4f,  9.45f, 23.6f,  10.0f, 25.2f,  8.8f, 26.0f,  0.01f, 26.0f
};
#define CAN_LO_N 8
static const float PED_SIDE_PROF[] = { 37.0f, 0.0f, 40.0f, 2.4f, 40.0f, 19.5f, 38.2f, 22.8f, 37.0f, 24.0f };
#define PED_SIDE_N 5
static const float PED_TOP_PROF[] = { 37.0f, 24.0f, 0.01f, 24.0f };

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3.0f - 2.0f * t); }

/* ------------------------------------------------------------------ small mesh builder (scratch, copied out) */
static PG_Vertex g_sv[1400];
static uint16_t  g_si[4200];
static int       g_snv, g_sni;

static int bv(float x, float y, float z, float nx, float ny, float nz, float u, float v)
{
    PG_Vertex *p = &g_sv[g_snv];
    p->x = x; p->y = y; p->z = z; p->nx = nx; p->ny = ny; p->nz = nz; p->u = u; p->v = v; p->c = pg_rgb(255, 255, 255);
    return g_snv++;
}

static void bt(int a, int b, int c)                    /* wound CCW seen from the side the vertex normals point to */
{
    PG_Vertex *A = &g_sv[a], *B = &g_sv[b], *C = &g_sv[c];
    PG_V3 e1 = pg_v3(B->x - A->x, B->y - A->y, B->z - A->z), e2 = pg_v3(C->x - A->x, C->y - A->y, C->z - A->z);
    PG_V3 n = pg_v3_cross(e1, e2);
    float d = n.x * (A->nx + B->nx + C->nx) + n.y * (A->ny + B->ny + C->ny) + n.z * (A->nz + B->nz + C->nz);
    if (d < 0) { int t = b; b = c; c = t; }
    g_si[g_sni++] = (uint16_t)a; g_si[g_sni++] = (uint16_t)b; g_si[g_sni++] = (uint16_t)c;
}

static PG_Mesh *bfin(void)
{
    PG_Mesh *m = pg_mesh_build(g_sv, g_snv, g_si, g_sni);
    g_snv = 0; g_sni = 0;
    return m;
}

/* ------------------------------------------------------------------ painting */
static void arc_at(const float *prof, int n, float v, int *seg, float *t)
{
    float acc[16], total = 0;
    acc[0] = 0;
    for (int k = 1; k < n; k++) {
        float dr = prof[k * 2] - prof[k * 2 - 2], dy = prof[k * 2 + 1] - prof[k * 2 - 1];
        total += sqrtf(dr * dr + dy * dy); acc[k] = total;
    }
    float s = v * total;
    int k = 0;
    while (k < n - 2 && acc[k + 1] < s) k++;
    float len = acc[k + 1] - acc[k];
    *seg = k; *t = len > 1e-6f ? clampf((s - acc[k]) / len, 0, 1) : 0;
}

static uint32_t rgb32(float r, float g, float b)
{
    int R = (int)r, G = (int)g, B = (int)b;
    R = R < 0 ? 0 : (R > 255 ? 255 : R); G = G < 0 ? 0 : (G > 255 ? 255 : G); B = B < 0 ? 0 : (B > 255 ? 255 : B);
    return PG_ARGB(255, R, G, B);
}

static PG_Tex finish_tex(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

/* is (cx, cy) in cm inside a five pointed star of outer radius ro / inner ri? */
static bool in_star(float cx, float cy, float ro, float ri)
{
    float d = sqrtf(cx * cx + cy * cy);
    if (d > ro) return false;
    float a = atan2f(cx, cy) + PG_TAU, sec = PG_TAU / 5.0f;
    a = fmodf(a, sec) - sec * 0.5f;
    float rb = ro + (ri - ro) * fabsf(a) / (sec * 0.5f);
    return d < rb;
}

/* kind: 0 bare tin, 1 red label, 2 blue label, 3 gold.  The front of a can (towards the player) is u = 0.5, light from the left. */
static PG_Tex paint_can(int kind)
{
    const int W = 64, H = 128;
    PG_Image *im = pg_img_new(W, H, 0xFFFFFFFFu);
    for (int py = 0; py < H; py++) {
        int seg; float t;
        arc_at(CAN_PROF, CAN_N, ((float)py + 0.5f) / (float)H, &seg, &t);
        float y = CAN_PROF[seg * 2 + 1] + (CAN_PROF[seg * 2 + 3] - CAN_PROF[seg * 2 + 1]) * t;
        float rad = CAN_PROF[seg * 2] + (CAN_PROF[seg * 2 + 2] - CAN_PROF[seg * 2]) * t;
        bool lid = (seg <= 1 || seg >= CAN_N - 3) && (y > 25.4f || y < 0.6f);
        for (int px = 0; px < W; px++) {
            float u = ((float)px + 0.5f) / (float)W;
            float lat = 0.40f + 0.60f * (0.5f + 0.5f * cosf((u - 0.40f) * PG_TAU));
            float r, g, b;
            if (lid) {                                                     /* lid / bottom: pressed rings */
                float ring = 0.5f + 0.5f * cosf(rad * 1.7f);
                float L = 0.80f + 0.14f * ring;
                r = 196.0f * L; g = 202.0f * L; b = 212.0f * L;
                r *= 0.82f + 0.18f * lat; g *= 0.82f + 0.18f * lat; b *= 0.82f + 0.18f * lat;
            } else {
                if (y < 11.8f) {                                           /* ground reflected in the tin */
                    float k = clampf((y - 2.4f) / 9.4f, 0, 1);
                    r = 196.0f - 124.0f * k; g = 198.0f - 126.0f * k; b = 200.0f - 108.0f * k;
                } else if (y < 13.2f) { r = 22; g = 28; b = 44; }          /* the horizon line */
                else {                                                     /* sky */
                    float k = clampf((y - 13.2f) / 10.4f, 0, 1);
                    r = 138.0f + 105.0f * k; g = 170.0f + 79.0f * k; b = 224.0f + 31.0f * k;
                }
                float d1 = fabsf(y - 9.0f), d2 = fabsf(y - 17.0f), dd = d1 < d2 ? d1 : d2;
                if (dd < 1.1f) { float f = 0.52f + 0.48f * (dd / 1.1f); r *= f; g *= f; b *= f; }
                else if ((y > 9.6f && y < 10.6f) || (y > 17.6f && y < 18.6f)) { r *= 1.2f; g *= 1.2f; b *= 1.2f; }
                if (y < 2.4f || y > 23.6f) { r = r * 0.55f + 100.0f; g = g * 0.55f + 100.0f; b = b * 0.55f + 104.0f; }
                if ((y > 2.0f && y < 2.7f) || (y > 23.3f && y < 24.0f)) { r *= 0.55f; g *= 0.55f; b *= 0.58f; }
                r *= lat * 1.28f; g *= lat * 1.28f; b *= lat * 1.28f;
                if (kind >= 1 && kind <= 2 && y > 3.0f && y < 22.6f) {     /* the paper label */
                    float cr = kind == 1 ? 198.0f : 30.0f, cg = kind == 1 ? 34.0f : 86.0f, cb = kind == 1 ? 40.0f : 196.0f;
                    float pap = 0.78f + 0.22f * lat;
                    r = cr * pap; g = cg * pap; b = cb * pap;
                    if ((y > 3.0f && y < 4.1f) || (y > 21.5f && y < 22.6f)) { r = 244.0f * pap; g = 236.0f * pap; b = 214.0f * pap; }
                    if (y > 7.6f && y < 17.6f) {                          /* cream band with a star on each side */
                        r = 246.0f * pap; g = 238.0f * pap; b = 216.0f * pap;
                        float cm = 59.4f;
                        float us[4] = { 0.5f, 0.0f, 1.0f, 0.25f };
                        for (int s = 0; s < 4; s++)
                            if (in_star((u - us[s]) * cm, y - 12.6f, 5.6f, 2.6f)) { r = cr * pap; g = cg * pap; b = cb * pap; }
                    }
                }
                float gl = expf(-((u - 0.38f) / 0.035f) * ((u - 0.38f) / 0.035f));          /* the vertical glint */
                float gl2 = expf(-((u - 0.62f) / 0.03f) * ((u - 0.62f) / 0.03f));
                float on = (y > 3.0f && y < 23.6f) ? 1.0f : 0.35f;
                float lab = (kind >= 1 && kind <= 2 && y > 3.0f && y < 22.6f) ? 0.45f : 1.0f;
                float add = (125.0f * gl + 40.0f * gl2 + 26.0f * expf(-((u - 0.38f) / 0.12f) * ((u - 0.38f) / 0.12f))) * on * lab;
                r += add; g += add; b += add;
            }
            if (kind == 3) {                                                // gold: tin tinted by its own brightness
                float L = (r + g + b) / (3.0f * 255.0f);
                r = 255.0f * clampf(L * 1.18f, 0, 1); g = 205.0f * clampf(L * 1.12f, 0, 1); b = 74.0f * L;
                float gl = expf(-((u - 0.38f) / 0.035f) * ((u - 0.38f) / 0.035f));
                if (y > 3.0f && y < 23.6f) { r += 70.0f * gl; g += 70.0f * gl; b += 60.0f * gl; }
                if (y > 8.4f && y < 16.8f && fabsf(y - 12.6f) < 0.7f) { r *= 0.8f; g *= 0.7f; b *= 0.5f; }
            }
            im->px[py * W + px] = rgb32(r, g, b);
        }
    }
    pg_img_noise(im, 5, 21u + (uint32_t)kind);
    return finish_tex(im);
}

static PG_Tex paint_ped_side(void)
{
    const int W = 64, H = 32;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int py = 0; py < H; py++) {
        int seg; float t;
        arc_at(PED_SIDE_PROF, PED_SIDE_N, ((float)py + 0.5f) / (float)H, &seg, &t);
        float v = ((float)py + 0.5f) / (float)H;
        for (int px = 0; px < W; px++) {
            float u = ((float)px + 0.5f) / (float)W;
            float r = 16, g = 22, b = 52;                                   /* deep navy */
            float sh = 0.80f + 0.20f * sinf(u * PG_TAU * 12.0f + 1.0f);
            if (v > 0.44f && v < 0.60f) { r = 190; g = 30; b = 38; }        /* red stripe */
            else if ((v > 0.40f && v <= 0.44f) || (v >= 0.60f && v < 0.64f)) { r = 226; g = 226; b = 236; }
            if (seg == 0 || v < 0.1f || v > 0.92f) { r = 186; g = 192; b = 208; sh = 0.9f + 0.1f * sinf(u * PG_TAU * 3.0f); }
            r *= sh; g *= sh; b *= sh;
            float gl = expf(-((u - 0.38f) / 0.05f) * ((u - 0.38f) / 0.05f));
            r += 46.0f * gl; g += 46.0f * gl; b += 56.0f * gl;
            im->px[py * W + px] = rgb32(r, g, b);
        }
    }
    pg_img_noise(im, 5, 31u);
    return finish_tex(im);
}

static PG_Tex paint_ped_top(void)
{
    const int W = 16, H = 64;                                               /* rows run from the rim (0) to the centre (1) */
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int py = 0; py < H; py++) {
        float v = ((float)py + 0.5f) / (float)H;
        float r, g, b;
        if (v < 0.05f) { r = 196; g = 202; b = 216; }                       /* chrome rim */
        else if (v < 0.20f) { r = 14; g = 20; b = 50; }
        else if (v < 0.25f) { r = 238; g = 238; b = 244; }                  /* white ring */
        else { float k = (v - 0.25f) / 0.75f; r = 200.0f - 40.0f * k; g = 30.0f - 8.0f * k; b = 40.0f - 10.0f * k; }
        for (int px = 0; px < W; px++) im->px[py * W + px] = rgb32(r, g, b);
    }
    pg_img_noise(im, 6, 41u);
    return finish_tex(im);
}

static PG_Tex paint_floor(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_ARGB(255, 24, 28, 48));
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            bool dia = ((x + y) % 8 == 0) || ((x - y + 64) % 8 == 0);        /* rubber mat diamonds */
            if (dia) im->px[y * 64 + x] = PG_ARGB(255, 40, 46, 76);
        }
    for (int i = 0; i < 90; i++) im->px[(int)(pg_rand() % 64u) * 64 + (int)(pg_rand() % 64u)] = PG_ARGB(255, 90, 98, 130);
    pg_img_noise(im, 6, 51u);
    return finish_tex(im);
}

static PG_Tex paint_brick(void)
{
    const int W = 128, H = 96;                                              /* one tile: 100 x 75 cm, 12 courses, 4 bricks across */
    PG_Image *im = pg_img_new(W, H, PG_ARGB(255, 196, 184, 164));            /* mortar */
    for (int row = 0; row < 12; row++)
        for (int k = 0; k < 5; k++) {
            int x0 = k * 32 - ((row & 1) ? 16 : 0), y0 = row * 8;
            float tone = pg_rand_range(0.82f, 1.14f), hue = pg_rand_range(-8.0f, 10.0f);
            for (int y = y0 + 1; y < y0 + 7; y++)
                for (int x = x0 + 1; x < x0 + 31; x++) {
                    int xx = ((x % W) + W) % W;
                    float edge = (y == y0 + 1 || x == x0 + 1) ? 1.10f : ((y == y0 + 6 || x == x0 + 30) ? 0.88f : 1.0f);
                    im->px[y * W + xx] = rgb32((176.0f + hue) * tone * edge, (78.0f + hue * 0.4f) * tone * edge, 52.0f * tone * edge);
                }
        }
    pg_img_noise(im, 9, 61u);
    return finish_tex(im);
}

static void ellipse_line(PG_Image *im, float cx, float cy, float a, float b, float thick, uint32_t col, float a0, float a1)
{
    for (int i = 0; i < 400; i++) {
        float an = a0 + (a1 - a0) * (float)i / 399.0f;
        int x = (int)(cx + a * cosf(an)), y = (int)(cy + b * sinf(an));
        for (int dy = 0; dy < (int)thick; dy++)
            if (x >= 0 && x < im->w && y + dy >= 0 && y + dy < im->h) im->px[(y + dy) * im->w + x] = col;
    }
}

static void icon_can(PG_Image *im, float cx, float ytop, float w, float h, uint32_t col)
{
    float a = w * 0.5f, b = 2.6f;
    ellipse_line(im, cx, ytop, a, b, 1, col, 0, PG_TAU);
    ellipse_line(im, cx, ytop + h, a, b, 1, col, 0, PG_PI);
    pg_img_rect(im, (int)(cx - a), (int)ytop, 1, (int)h, col);
    pg_img_rect(im, (int)(cx + a), (int)ytop, 1, (int)h, col);
    ellipse_line(im, cx, ytop + h * 0.35f, a, b, 1, col, 0, PG_PI);
    ellipse_line(im, cx, ytop + h * 0.65f, a, b, 1, col, 0, PG_PI);
}

static PG_Tex paint_board(void)
{
    const int W = 128, H = 64;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float k = (float)y / (float)H;
            float r = 214.0f - 52.0f * k, g = 32.0f - 10.0f * k, b = 42.0f - 12.0f * k;
            float dx = (float)x - 64.0f, dy = (float)y - 34.0f;
            float vig = 1.0f - 0.22f * clampf((dx * dx / 4096.0f + dy * dy / 1500.0f) - 0.3f, 0, 1);
            im->px[y * W + x] = rgb32(r * vig, g * vig, b * vig);
        }
    uint32_t white = PG_ARGB(255, 246, 244, 238), gold = PG_ARGB(255, 240, 190, 56);
    ellipse_line(im, 64, 51, 40, 7.5f, 2, white, 0, PG_TAU);                 /* the platform ring */
    icon_can(im, 56.0f, 33.0f, 14.0f, 12.0f, white);
    icon_can(im, 72.0f, 33.0f, 14.0f, 12.0f, white);
    icon_can(im, 64.0f, 21.0f, 14.0f, 12.0f, white);
    for (int s = 0; s < 5; s++) pg_img_star(im, 14.0f + 25.0f * (float)s + (s > 1 ? 24.0f : 0.0f), 8.0f, 4.0f, 1.7f, 5, 0.0f, gold);
    pg_img_frame(im, 0, 0, W, H, 3, PG_ARGB(255, 14, 20, 52));
    pg_img_frame(im, 3, 3, W - 6, H - 6, 1, gold);
    pg_img_noise(im, 6, 71u);
    return finish_tex(im);
}

static PG_Tex paint_bag(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_ARGB(255, 238, 236, 230));
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float w = ((x ^ y) & 1) ? 0.95f : 1.0f;                         /* weave */
            if (((x >> 1) + (y >> 1)) & 1) w *= 0.96f;
            int e = x < 63 - x ? x : 63 - x, ey = y < 63 - y ? y : 63 - y;
            if (ey < e) e = ey;
            if (e < 2) w *= 0.78f;                                          /* seam */
            im->px[y * 64 + x] = rgb32(238.0f * w, 236.0f * w, 230.0f * w);
        }
    for (int i = 6; i < 58; i++) {                                          /* stitches inside the edge */
        if ((i / 3) & 1) continue;
        uint32_t c = PG_ARGB(255, 120, 118, 118);
        im->px[5 * 64 + i] = c; im->px[58 * 64 + i] = c; im->px[i * 64 + 5] = c; im->px[i * 64 + 58] = c;
    }
    pg_img_noise(im, 7, 81u);
    return finish_tex(im);
}

/* ------------------------------------------------------------------ meshes */
/* A tub wing / back wall: along local x, inner face at z = 0 facing +z, thickness towards -z, y from 0 up.
 * mode 0 back wall (rounded top, highest in the middle), 1 left wing (low at the front, t = 0), 2 right wing. */
static float wall_top(int mode, float t)
{
    if (mode == 0) return 44.0f + 14.0f * sinf(clampf(t, 0, 1) * PG_PI);
    float k = mode == 1 ? t : 1.0f - t;
    return 17.0f + 34.0f * smooth(k);
}

static PG_Mesh *make_wall(int mode, float len, float thick, int segs)
{
    int ib[33], it[33], tf[33], tb[33];
    for (int i = 0; i <= segs; i++) {
        float t = (float)i / (float)segs, x = -len * 0.5f + len * t, h = wall_top(mode, t);
        float e = 0.01f, slope = (wall_top(mode, t + e) - wall_top(mode, t - e)) / (2.0f * e * len);
        float nl = sqrtf(slope * slope + 1.0f), nx = -slope / nl, ny = 1.0f / nl;
        ib[i] = bv(x, 0, 0, 0, 0, 1, t, 1.0f);
        it[i] = bv(x, h, 0, 0, 0, 1, t, 1.0f - h / 70.0f);
        tf[i] = bv(x, h, 0, nx, ny, 0, t, 0.0f);
        tb[i] = bv(x, h, -thick, nx, ny, 0, t, 0.25f);
    }
    for (int i = 0; i < segs; i++) {
        bt(ib[i], ib[i + 1], it[i + 1]); bt(ib[i], it[i + 1], it[i]);
        bt(tf[i], tf[i + 1], tb[i + 1]); bt(tf[i], tb[i + 1], tb[i]);
    }
    for (int side = 0; side < 2; side++) {                                  /* end faces */
        float t = (float)side, x = -len * 0.5f + len * t, h = wall_top(mode, t), nx = side ? 1.0f : -1.0f;
        int a = bv(x, 0, 0, nx, 0, 0, 0, 1), b = bv(x, 0, -thick, nx, 0, 0, 1, 1), c = bv(x, h, -thick, nx, 0, 0, 1, 0), d = bv(x, h, 0, nx, 0, 0, 0, 0);
        bt(a, b, c); bt(a, c, d);
    }
    PG_Mesh *m = bfin();
    pg_mesh_gradient_y(m, pg_rgb(150, 150, 164), pg_rgb(255, 255, 255));
    return m;
}

/* the bean bag: a puffy pillow, thin along y, half size 7.6 */
static PG_Mesh *make_bag(void)
{
    enum { N = 5 };
    const float HS = 7.6f, T = 3.8f;
    int top[N + 1][N + 1], bot[N + 1][N + 1];
    for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            float fx = -1.0f + 2.0f * (float)i / N, fz = -1.0f + 2.0f * (float)j / N;
            float cx = cosf(fx * PG_PI * 0.5f), cz = cosf(fz * PG_PI * 0.5f);
            float h = T * cx * cz;
            float dhx = -T * sinf(fx * PG_PI * 0.5f) * (PG_PI * 0.5f) * cz / HS, dhz = -T * cx * sinf(fz * PG_PI * 0.5f) * (PG_PI * 0.5f) / HS;
            float nl = sqrtf(dhx * dhx + 1.0f + dhz * dhz);
            float u = (float)i / N, v = (float)j / N;
            top[j][i] = bv(fx * HS, h, fz * HS, -dhx / nl, 1.0f / nl, -dhz / nl, u, v);
            bot[j][i] = bv(fx * HS, -h, fz * HS, -dhx / nl, -1.0f / nl, dhz / nl, u, v);
        }
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            bt(top[j][i], top[j + 1][i], top[j + 1][i + 1]); bt(top[j][i], top[j + 1][i + 1], top[j][i + 1]);
            bt(bot[j][i], bot[j + 1][i], bot[j + 1][i + 1]); bt(bot[j][i], bot[j + 1][i + 1], bot[j][i + 1]);
        }
    return bfin();
}

/* ------------------------------------------------------------------ rounds */
static void add_ped(float x, float r, float top)
{
    if (g_np >= MAXP) return;
    g_p[g_np].x = x; g_p[g_np].z = PED_Z; g_p[g_np].r = r; g_p[g_np].top = top; g_np++;
}

static Can *add_can(int ped, float x, float y, float s, int tier)
{
    if (g_nc >= MAXC) return NULL;
    Can *c = &g_c[g_nc++];
    memset(c, 0, sizeof *c);
    c->x = x; c->y = y; c->z = g_p[ped].z; c->s = s; c->ped = ped; c->tier = tier; c->sup0 = c->sup1 = -1;
    return c;
}

static void add_pyramid(int ped, float cx, int rows, float s)
{
    int start[6] = { 0 };
    for (int k = 0; k < rows; k++) {
        int cnt = rows - k;
        start[k] = g_nc;
        for (int i = 0; i < cnt; i++) {
            Can *c = add_can(ped, cx + ((float)i - 0.5f * (float)(cnt - 1)) * 20.8f * s, g_p[ped].top + (float)k * 26.0f * s, s, k);
            if (c && k > 0) { c->sup0 = start[k - 1] + i; c->sup1 = start[k - 1] + i + 1; }
        }
    }
}

static void add_tower(int ped, float cx, int n, float s)
{
    for (int k = 0; k < n; k++) {
        Can *c = add_can(ped, cx + ((k & 1) ? 2.6f : -2.2f) * s, g_p[ped].top + (float)k * 26.0f * s, s, k);
        if (c && k > 0) c->sup0 = g_nc - 2;
    }
}

static void layout(int rnd)
{
    g_nc = 0; g_np = 0;
    switch (rnd % 6) {
    case 0: add_ped(0, 44, 108); add_pyramid(0, 0, 2, 1.35f); break;
    case 1: add_ped(0, 52, 104); add_pyramid(0, 0, 3, 1.18f); break;
    case 2: add_ped(-70, 38, 108); add_ped(70, 38, 98); add_pyramid(0, -70, 2, 1.25f); add_pyramid(1, 70, 2, 1.25f); break;
    case 3: add_ped(0, 30, 88); add_tower(0, 0, 5, 0.84f); break;
    case 4: add_ped(0, 58, 96); add_pyramid(0, 0, 4, 0.94f); break;
    default: add_ped(0, 52, 104); add_pyramid(0, 0, 3, 1.18f); g_c[g_nc - 1].golden = true; break;
    }
    static const int pal[3][3] = { { 0, 1, 0 }, { 2, 0, 1 }, { 1, 2, 0 } };
    int cyc = (rnd / 6) % 3;
    for (int i = 0; i < g_nc; i++) {
        Can *c = &g_c[i];
        c->kind = pal[cyc][(i + c->tier) % 3];
        if (c->golden) c->kind = 3;
    }
    if (rnd % 4 == 2 && g_nc > 0) g_c[(int)(pg_rand() % (uint32_t)g_nc)].snake = true;
}

static void build_round(int rnd)
{
    layout(rnd);
    mw_world_init(&g_w);
    mw_world_box(&g_w, pg_v3(-152, 60, TUB_ZB - 12), pg_v3(152, FLOOR_Y, TUB_ZF));                    /* tub floor */
    mw_world_box(&g_w, pg_v3(-152, 76, TUB_ZF - 10), pg_v3(152, 91, TUB_ZF));                         /* front lip */
    mw_world_box(&g_w, pg_v3(-TUB_X - 14, 60, TUB_ZB - 12), pg_v3(-TUB_X, 300, TUB_ZF));              /* wings */
    mw_world_box(&g_w, pg_v3(TUB_X, 60, TUB_ZB - 12), pg_v3(TUB_X + 14, 300, TUB_ZF));
    mw_world_box(&g_w, pg_v3(-152, 60, TUB_ZB - 12), pg_v3(152, 300, TUB_ZB));                        /* back wall */
    mw_world_box(&g_w, pg_v3(-152, 262, TUB_ZB - 12), pg_v3(152, 280, TUB_ZF));                       /* ceiling */
    mw_world_box(&g_w, pg_v3(-182, -20, -380), pg_v3(182, 0, 0));                                     /* booth floor */
    mw_world_box(&g_w, pg_v3(-160, 0, -MW_COUNTER_D), pg_v3(160, MW_COUNTER_Y, 0));                   /* counter */
    for (int i = 0; i < g_np; i++) {
        float h = g_p[i].r * 0.85f;
        mw_world_box(&g_w, pg_v3(g_p[i].x - h, FLOOR_Y, g_p[i].z - h), pg_v3(g_p[i].x + h, g_p[i].top, g_p[i].z + h));
    }
    for (int i = 0; i < g_nc; i++) {
        Can *cn = &g_c[i];
        float s = cn->s;
        MwBody *b = mw_body_add(&g_w, pg_v3(cn->x, cn->y, cn->z), 0.55f + 0.2f * s);
        if (!b) { cn->down = true; cn->bi = 0; continue; }
        mw_body_sphere(b, pg_v3(0, 9.6f * s, 0), 9.6f * s);
        mw_body_sphere(b, pg_v3(0, 13.0f * s, 0), 9.6f * s);
        mw_body_sphere(b, pg_v3(0, 16.4f * s, 0), 9.6f * s);
        mw_body_done(b);
        b->restitution = 0.3f; b->friction = 0.5f; b->user = i;
        cn->bi = (int)(b - g_w.b);
        if (cn->sup0 >= 0) mw_body_rests_on(&g_w, b, &g_w.b[g_c[cn->sup0].bi]);
        if (cn->sup1 >= 0) mw_body_rests_on(&g_w, b, &g_w.b[g_c[cn->sup1].bi]);
    }
    g_idle = 0; g_disturbed = false;
}

static void begin_build(void) { g_phase = PH_BUILD; g_t = 0; for (int i = 0; i < g_nc; i++) g_c[i].landed = false; }
static void begin_clear(bool rerack) { g_phase = PH_CLEAR; g_t = 0; g_rerack = rerack; }

static PG_V3 can_pos(const Can *c) { return g_w.b[c->bi].p; }

static void init(void)
{
    g_can = mw_mesh_lathe(CAN_PROF, CAN_N, 14, false, false);
    g_can_lo = mw_mesh_lathe(CAN_PROF_LO, CAN_LO_N, 10, false, false);
    g_ped_side = mw_mesh_lathe(PED_SIDE_PROF, PED_SIDE_N, 16, false, false);
    g_ped_top = mw_mesh_lathe(PED_TOP_PROF, 2, 16, false, false);
    g_floor = pg_mesh_floor(152.0f, (TUB_ZF - TUB_ZB) * 0.5f, 6, 4);
    g_wall[0] = make_wall(0, 304.0f, 12.0f, 12);
    g_wall[1] = make_wall(1, TUB_ZF - TUB_ZB, 14.0f, 8);
    g_wall[2] = make_wall(2, TUB_ZF - TUB_ZB, 14.0f, 8);
    g_lip = pg_mesh_bevel_box(152.0f, 7.0f, 5.0f, 1.8f);
    g_bag = make_bag();
    g_quad = pg_mesh_quad(50.0f, 37.5f);
    g_board = pg_mesh_quad(96.0f, 44.0f);
    g_torus = pg_mesh_torus(4.2f, 1.0f, 8, 4);
    g_pom = pg_mesh_sphere(1.0f, 8, 6);
    for (int k = 0; k < 4; k++) g_tcan[k] = paint_can(k);
    g_tped_side = paint_ped_side(); g_tped_top = paint_ped_top(); g_tfloor = paint_floor();
    g_tbrick = paint_brick(); g_tboard = paint_board(); g_tbag = paint_bag();
    g_round = 0; g_clock = 0; g_away = 0;
    build_round(g_round);
    g_phase = PH_PLAY;
}

static void shutdown(void)
{
    pg_mesh_free(g_can); pg_mesh_free(g_can_lo); pg_mesh_free(g_ped_side); pg_mesh_free(g_ped_top); pg_mesh_free(g_floor);
    for (int i = 0; i < 3; i++) pg_mesh_free(g_wall[i]);
    pg_mesh_free(g_lip); pg_mesh_free(g_bag); pg_mesh_free(g_quad); pg_mesh_free(g_board); pg_mesh_free(g_torus); pg_mesh_free(g_pom);
}

static void enter(void) {}

/* ------------------------------------------------------------------ play */
static int standing_count(void)
{
    int n = 0;
    for (int i = 0; i < g_nc; i++) if (!g_c[i].down) n++;
    return n;
}

static void mark_down(int i)
{
    Can *c = &g_c[i];
    if (c->down) return;
    c->down = true; g_idle = 0;
    PG_V3 p = can_pos(c);
    mw_cheer(p);
    if (c->golden) {
        mw_fx_stars(p, 26, pg_rgb(255, 214, 70));
        mw_fx_confetti(p, 40);
        mw_fx_ring(p, 130, pg_rgb(255, 230, 140));
        pg_sfx_sparkle(0.5f);
        pg_sfx_chime(9, 0.5f);
    }
    if (c->snake) {
        c->snake_t = 0.0001f;
        pg_sfx_boing(0.5f, 1.15f);
        mw_fx_stars(pg_v3(p.x, p.y + 14.0f, p.z), 8, pg_rgb(150, 255, 120));
    }
    if (standing_count() == 0) { mw_prize(p); g_phase = PH_WIN; g_t = 0; }
}

static void check_down(void)
{
    for (int i = 0; i < g_nc; i++) {
        Can *c = &g_c[i];
        if (c->down) continue;
        const MwBody *b = &g_w.b[c->bi];
        if (b->asleep) continue;
        g_disturbed = true;
        const Ped *pd = &g_p[c->ped];
        float dx = b->p.x - pd->x, dz = b->p.z - pd->z;
        bool off = dx * dx + dz * dz > (pd->r + 2.0f) * (pd->r + 2.0f) || b->p.y < pd->top + 4.0f * c->s;
        bool lying = b->still > 3.0f && !mw_body_upright(b, 0.7f);          /* lying on the pedestal for 3 s */
        if (off || lying) mark_down(i);
    }
}

static void hear(void)
{
    float best = 0;
    for (int i = 0; i < g_nc; i++) {
        const MwBody *b = &g_w.b[g_c[i].bi];
        if (!b->asleep && b->knock > best) best = b->knock;
    }
    if (best > 40.0f) mw_snd_knock_tin(best);
}

static void update(bool active)
{
    g_clock += PG_DT;
    for (int i = 0; i < g_nc; i++) if (g_c[i].snake_t > 0) g_c[i].snake_t += PG_DT;
    if (!active) {
        g_away += PG_DT;
        if (g_phase == PH_WIN && !mw_prize_busy()) { g_round++; build_round(g_round); g_phase = PH_PLAY; }
        else if (g_phase == PH_CLEAR || g_phase == PH_BUILD) { if (g_phase == PH_CLEAR && !g_rerack) g_round++; build_round(g_round); g_phase = PH_PLAY; }
        else if (g_phase == PH_PLAY && g_disturbed) {
            if (g_away < 1.5f) mw_world_step(&g_w);
            else { build_round(g_round); g_phase = PH_PLAY; }
        }
        return;
    }
    g_away = 0;
    switch (g_phase) {
    case PH_PLAY:
        mw_world_step(&g_w);
        hear();
        check_down();
        if (g_phase != PH_PLAY) break;
        g_idle += PG_DT;
        if (g_idle > 40.0f && g_disturbed) begin_clear(true);
        break;
    case PH_WIN:
        mw_world_step(&g_w); hear();
        g_t += PG_DT;
        if (g_t > 0.8f && !mw_prize_busy()) begin_clear(false);
        break;
    case PH_CLEAR:
        mw_world_step(&g_w);
        g_t += PG_DT;
        if (g_t >= 0.75f) { if (!g_rerack) g_round++; build_round(g_round); begin_build(); }
        break;
    case PH_BUILD:
        g_t += PG_DT;
        for (int i = 0; i < g_nc; i++) {
            Can *c = &g_c[i];
            if (!c->landed && g_t > 0.55f + 0.12f * (float)i + 0.32f) {
                c->landed = true;
                mw_snd_knock_tin(95.0f);
                mw_fx_puff(pg_v3(c->x, c->y + 1.0f, c->z + 8.0f), 12.0f, pg_rgb(214, 220, 232));
            }
        }
        if (g_t > 0.55f + 0.12f * (float)g_nc + 0.5f) g_phase = PH_PLAY;
        break;
    }
}

/* ------------------------------------------------------------------ the bean bag (thrown thing) */
typedef struct { uint32_t serial; int hits; float t_hit, off; } Bag;
static Bag g_bagst[MW_MAX_BALLS];

static Bag *bag_of(const MwBall *b)
{
    int i = (int)(b - mw_balls());
    if (i < 0 || i >= MW_MAX_BALLS) return NULL;
    Bag *g = &g_bagst[i];
    if (g->serial != b->serial) { g->serial = b->serial; g->hits = 0; g->t_hit = 0; g->off = (float)(b->serial % 97u) * 2.399f; }
    return g;
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    Bag *g = bag_of(b);
    if (g_phase == PH_PLAY || g_phase == PH_WIN) mw_world_ball(&g_w, b, 0.9f);
    if (g && b->hits > g->hits) {                                           /* a bean bag lands with a thud and stays */
        g->hits = b->hits;
        if (g->hits == 1) g->t_hit = b->age;
        b->v.x *= 0.30f; b->v.z *= 0.30f; b->v.y *= 0.28f;
    }
}

static void draw_ball(const MwBall *b)
{
    Bag *g = bag_of(b);
    float s = b->r / MW_BALL_R, tilt, spin, off = g ? g->off : 0.0f;
    float t = b->age;
    if (!g || g->hits == 0) { tilt = 1.15f + 0.35f * sinf(t * 6.0f + off); spin = off + t * 9.0f; }
    else {                                                                  /* after the thud it lies down flat */
        float k = expf(-7.0f * (t - g->t_hit));
        float th = 1.15f + 0.35f * sinf(g->t_hit * 6.0f + off), sh = fmodf(off + g->t_hit * 9.0f, PG_TAU);
        tilt = th * k; spin = sh * k + off * (1.0f - k);
    }
    static const uint8_t col[4][3] = { { 226, 44, 44 }, { 40, 100, 232 }, { 250, 190, 30 }, { 40, 176, 84 } };
    const uint8_t *c = col[b->color & 3];
    PG_V3 p = pg_v3(b->p.x, b->p.y - 2.2f * s, b->p.z);
    PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z),
              pg_m4_mul(pg_m4_rot_x(tilt), pg_m4_mul(pg_m4_rot_y(spin), pg_m4_scale(s, s, s))));
    mw_mesh(g_bag, g_tbag, &m, pg_rgb(c[0], c[1], c[2]), 0);
    float fy = -1;
    bool in_tub = fabsf(p.x) < TUB_X && p.z < TUB_ZF && p.z > TUB_ZB;
    if (in_tub) {
        fy = FLOOR_Y;
        for (int i = 0; i < g_np; i++) {
            float dx = p.x - g_p[i].x, dz = p.z - g_p[i].z;
            if (dx * dx + dz * dz < g_p[i].r * g_p[i].r && p.y > g_p[i].top) fy = g_p[i].top;
        }
    } else if (p.z > -MW_COUNTER_D && p.z < 0 && p.y > MW_COUNTER_Y) fy = MW_COUNTER_Y;
    else if (p.z <= -MW_COUNTER_D && !in_tub) fy = 0.0f;
    if (fy >= 0) {
        float h = p.y - fy;
        if (h > -2.0f) mw_shadow(p.x, fy + 0.4f, p.z, 14.0f * s * (1.0f + h * 0.004f), 0.55f / (1.0f + h / 80.0f));
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (g_phase != PH_PLAY) return false;
    float best_t = 1e30f;
    for (int i = 0; i < g_nc; i++) {
        const Can *cn = &g_c[i];
        if (cn->down) continue;
        const MwBody *b = &g_w.b[cn->bi];
        for (int s = 0; s < b->ns; s++) {
            PG_V3 c = pg_v3_add(b->p, mw_quat_rotate(b->q, b->sc[s]));
            float R = b->sr[s];
            float t = pg_v3_dot(pg_v3_sub(c, ro), rd);
            if (t < 1.0f) continue;
            PG_V3 closest = pg_v3_add(ro, pg_v3_scale(rd, t));
            PG_V3 d = pg_v3_sub(closest, c);
            float dist = pg_v3_len(d);
            if (dist > R * 1.4f) continue;
            PG_V3 pt;
            if (dist < R) pt = pg_v3_add(ro, pg_v3_scale(rd, t - sqrtf(R * R - dist * dist)));
            else pt = pg_v3_add(c, pg_v3_scale(pg_v3_norm(d), R));
            if (t < best_t) { best_t = t; *hit = pt; }
        }
    }
    return best_t < 1e29f;
}

static PG_V3 hint(void)
{
    int lo = 99;
    float sx = 0; int n = 0;
    for (int i = 0; i < g_nc; i++) if (!g_c[i].down && g_c[i].tier < lo) lo = g_c[i].tier;
    for (int i = 0; i < g_nc; i++) if (!g_c[i].down && g_c[i].tier == lo) { sx += g_c[i].x; n++; }
    if (!n) return pg_v3(0, 130, PED_Z);
    sx /= (float)n;
    int pick = -1; float bd = 1e30f;
    for (int i = 0; i < g_nc; i++) {
        if (g_c[i].down || g_c[i].tier != lo) continue;
        float d = fabsf(g_c[i].x - sx);
        if (d < bd) { bd = d; pick = i; }
    }
    PG_V3 p = can_pos(&g_c[pick]);
    return pg_v3(p.x, p.y, p.z + 8.0f);
}

/* ------------------------------------------------------------------ drawing */
static float ease_back(float u)
{
    float k = u - 1.0f;
    return 1.0f + 2.2f * k * k * k + 1.2f * k * k;
}

static void tub_colors(PG_Color *wall, PG_Color *wing, PG_Color *lip)
{
    switch (((g_round / 6) % 3 + 3) % 3) {
    case 0: *wall = pg_rgb(255, 204, 28);  *wing = pg_rgb(255, 204, 28);  *lip = pg_rgb(255, 214, 60); break;     /* yellow tub */
    case 1: *wall = pg_rgb(214, 36, 44);   *wing = pg_rgb(36, 92, 214);   *lip = pg_rgb(214, 36, 44); break;      /* red case, blue wings */
    default: *wall = pg_rgb(255, 128, 28); *wing = pg_rgb(28, 160, 170);  *lip = pg_rgb(255, 150, 50); break;     /* orange and teal */
    }
}

static void draw_ped_top(const Ped *p, float s)
{
    if (s < 0.03f) return;
    float ys = (p->top - FLOOR_Y) / 24.0f * s, xs = p->r / 37.0f * (0.9f + 0.1f * clampf(s, 0, 1.2f));
    PG_M4 m = pg_m4_mul(pg_m4_translate(p->x, FLOOR_Y, p->z), pg_m4_scale(xs, ys, xs));
    mw_shadow(p->x, FLOOR_Y + 0.15f, p->z, p->r * 1.45f, 0.6f * clampf(s, 0, 1));
    mw_mesh(g_ped_top, g_tped_top, &m, MW_WHITE, PG3D_BG);
}

static void draw_ped_side(const Ped *p, float s)
{
    if (s < 0.03f) return;
    float ys = (p->top - FLOOR_Y) / 24.0f * s, xs = p->r / 37.0f * (0.9f + 0.1f * clampf(s, 0, 1.2f));
    PG_M4 m = pg_m4_mul(pg_m4_translate(p->x, FLOOR_Y, p->z), pg_m4_scale(xs, ys, xs));
    mw_mesh(g_ped_side, g_tped_side, &m, MW_WHITE, 0);
}

static void draw_set(bool active)
{
    PG_Color cw, cg, cl;
    tub_colors(&cw, &cg, &cl);
    PG_M4 m;
    /* brick wall: 3 x 2 tiles */
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 3; i++) {
            m = pg_m4_translate(-100.0f + 100.0f * (float)i, 118.0f + 75.0f * (float)j, MW_BACK_Z + 2.0f);
            mw_mesh(g_quad, g_tbrick, &m, pg_rgb(255, 236, 214), PG3D_BG);
        }
    /* painted red board above the back wall */
    m = pg_m4_translate(0, 172.0f, TUB_ZB - 10.0f);
    mw_mesh(g_board, g_tboard, &m, MW_WHITE, PG3D_BG);
    /* tub: floor, back wall, wings */
    m = pg_m4_translate(0, FLOOR_Y, (TUB_ZF + TUB_ZB) * 0.5f);
    mw_mesh(g_floor, g_tfloor, &m, MW_WHITE, PG3D_BG);
    m = pg_m4_translate(0, FLOOR_Y - 6.0f, TUB_ZB);
    mw_mesh(g_wall[0], mw_tex(MW_TEX_PAINT), &m, cw, PG3D_BG);
    m = pg_m4_mul(pg_m4_translate(-TUB_X, FLOOR_Y - 6.0f, (TUB_ZF + TUB_ZB) * 0.5f), pg_m4_rot_y(PG_PI * 0.5f));
    mw_mesh(g_wall[1], mw_tex(MW_TEX_PAINT), &m, cg, PG3D_BG);
    m = pg_m4_mul(pg_m4_translate(TUB_X, FLOOR_Y - 6.0f, (TUB_ZF + TUB_ZB) * 0.5f), pg_m4_rot_y(-PG_PI * 0.5f));
    mw_mesh(g_wall[2], mw_tex(MW_TEX_PAINT), &m, cg, PG3D_BG);
    /* front lip (in front of the cans) */
    m = pg_m4_translate(0, 84.0f, TUB_ZF - 5.0f);
    mw_mesh(g_lip, mw_tex(MW_TEX_PAINT), &m, cl, 0);
    /* the spare bean bags on the counter */
    static const uint8_t bc[3][3] = { { 250, 190, 30 }, { 40, 100, 232 }, { 226, 44, 44 } };
    for (int i = 0; i < 3; i++) {
        float x = -34.0f + 34.0f * (float)i, y = MW_COUNTER_Y + 4.3f + 2.0f * (float)(i == 1);
        m = pg_m4_mul(pg_m4_translate(x, y, -17.0f - 4.0f * (float)(i == 1)), pg_m4_mul(pg_m4_rot_y(0.4f + 0.9f * (float)i), pg_m4_rot_z(0.06f * (float)(i - 1))));
        mw_mesh(g_bag, g_tbag, &m, pg_rgb(bc[i][0], bc[i][1], bc[i][2]), 0);
        mw_shadow(x, MW_COUNTER_Y + 0.3f, -17.0f, 14.0f, 0.5f);
    }
    (void)active;
}

static void draw_snake(const Can *c, const PG_M4 *base)
{
    float t = c->snake_t;
    float pop = 1.0f - expf(-9.0f * t) * cosf(16.0f * t);
    if (pop < 0.02f) return;
    float step = 6.0f * pop;
    float decay = expf(-1.4f * t);
    PG_V3 tip = pg_v3(0, 26.0f, 0);
    for (int k = 0; k < 8; k++) {
        float sway = sinf(t * 7.0f - (float)k * 0.6f) * decay * (0.6f + 0.5f * (float)k);
        PG_M4 m = pg_m4_mul(*base, pg_m4_mul(pg_m4_translate(sway, 26.0f + ((float)k + 0.5f) * step, 0),
                  pg_m4_mul(pg_m4_rot_z((k & 1) ? 0.28f : -0.28f), pg_m4_scale(1.0f, 1.3f, 1.0f))));
        mw_mesh(g_torus, mw_tex(MW_TEX_PAINT), &m, (k & 1) ? pg_rgb(230, 230, 236) : pg_rgb(90, 220, 80), 0);
        tip = pg_m4_apply(&m, pg_v3(0, 0, 0));
    }
    PG_M4 pm = pg_m4_mul(pg_m4_translate(tip.x, tip.y + 5.0f, tip.z), pg_m4_scale(6.0f, 6.0f, 6.0f));
    mw_mesh(g_pom, mw_tex(MW_TEX_FELT), &pm, pg_rgb(255, 60, 140), 0);
}

static void draw_can(const Can *c, const MwBody *b, const PG_M4 *pre, bool lo)
{
    PG_M4 m = mw_body_matrix(b);
    m = pg_m4_mul(m, pg_m4_scale(c->s, c->s, c->s));
    if (pre) m = pg_m4_mul(*pre, m);
    mw_mesh(lo ? g_can_lo : g_can, g_tcan[c->kind], &m, MW_WHITE, 0);
    if (c->snake && c->down && c->snake_t > 0) draw_snake(c, &m);
}

static void draw(bool active)
{
    draw_set(active);
    bool clearing = g_phase == PH_CLEAR, building = g_phase == PH_BUILD;
    float bt_t = g_t;
    bool lo = !active || g_nc > 6;
    for (int i = 0; i < g_np; i++) {
        float s = 1.0f;
        if (active && building) s = ease_back(clampf(bt_t / 0.5f, 0, 1));
        else if (active && clearing) s = 1.0f - clampf((bt_t - 0.35f) / 0.4f, 0, 1);
        draw_ped_top(&g_p[i], s);
    }
    for (int i = 0; i < g_np; i++) {
        float s = 1.0f;
        if (active && building) s = ease_back(clampf(bt_t / 0.5f, 0, 1));
        else if (active && clearing) s = 1.0f - clampf((bt_t - 0.35f) / 0.4f, 0, 1);
        draw_ped_side(&g_p[i], s);
    }
    for (int i = 0; i < g_nc; i++) {
        const Can *c = &g_c[i];
        const MwBody *b = &g_w.b[c->bi];
        if (!active) {
            if (c->down) continue;
            PG_M4 m = pg_m4_mul(pg_m4_translate(c->x, c->y, c->z), pg_m4_scale(c->s, c->s, c->s));
            mw_mesh(g_can_lo, g_tcan[c->kind], &m, MW_WHITE, 0);
            continue;
        }
        if (building) {
            float u = clampf((bt_t - 0.55f - 0.12f * (float)i) / 0.32f, 0, 1);
            if (u <= 0.0f) continue;
            float hop = 24.0f * sinf(u * PG_PI) * (1.0f - 0.3f * u);
            float grow = 0.35f + 0.65f * smooth(u * 1.6f);
            float since = bt_t - 0.55f - 0.12f * (float)i - 0.32f;
            float sq = u >= 1.0f ? 1.0f + 0.12f * expf(-since * 14.0f) * sinf(since * 40.0f) : 1.0f;
            PG_M4 pre = pg_m4_mul(pg_m4_translate(c->x, c->y + hop, c->z),
                        pg_m4_mul(pg_m4_scale(grow / sq, grow * sq, grow / sq), pg_m4_translate(-c->x, -c->y, -c->z)));
            draw_can(c, b, &pre, lo);
            mw_shadow(c->x, g_p[c->ped].top + 0.2f, c->z, 11.0f * c->s, 0.5f * u);
            continue;
        }
        if (clearing) {
            float s = 1.0f - clampf(bt_t / 0.55f, 0, 1);
            s = s * s;
            if (s < 0.02f) continue;
            PG_M4 pre = pg_m4_mul(pg_m4_translate(b->p.x, b->p.y, b->p.z), pg_m4_mul(pg_m4_scale(s, s, s), pg_m4_translate(-b->p.x, -b->p.y, -b->p.z)));
            draw_can(c, b, &pre, lo);
            continue;
        }
        draw_can(c, b, NULL, lo);
        /* blob shadow: on the pedestal top (standing) or on the tub floor / pedestal under a tumbling can */
        float fy = FLOOR_Y;
        for (int k = 0; k < g_np; k++) {
            float dx = b->p.x - g_p[k].x, dz = b->p.z - g_p[k].z;
            if (dx * dx + dz * dz < g_p[k].r * g_p[k].r && b->p.y > g_p[k].top) fy = g_p[k].top;
        }
        float h = b->p.y - fy;
        if (c->tier == 0 && b->asleep) mw_shadow(c->x, g_p[c->ped].top + 0.2f, c->z, 11.0f * c->s, 0.5f);
        else if (h < 50.0f && (c->tier == 0 || !b->asleep)) mw_shadow(b->p.x, fy + 0.2f, b->p.z, 11.0f * c->s, 0.5f * (1.0f - h / 56.0f));
        /* glint on the tin */
        PG_V3 mid = pg_v3_add(b->p, mw_quat_rotate(b->q, b->sc[1]));
        mw_shine(pg_v3_add(mid, pg_v3(-3.5f * c->s, 3.0f, 9.0f * c->s)), 6.5f * c->s, 0.5f);
        if (c->golden && !c->down) {
            float pulse = 0.65f + 0.35f * sinf(g_clock * 3.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(mid.x, mid.y + 4.0f, mid.z + 10.0f), 50.0f * pulse + 26.0f, 50.0f * pulse + 26.0f, 0, pg_rgb(255, 200, 80), PG3D_ADDITIVE);
        }
    }
    if (!active) return;
    /* idle life: bulbs around the red board and a glint travelling from can to can */
    for (int i = 0; i < 17; i++) {
        float x = -90.0f + 11.25f * (float)i, y = 172.0f + 44.0f + 2.0f;
        float br = 0.5f + 0.5f * sinf(g_clock * 2.4f - (float)i * 0.7f);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, TUB_ZB - 4.0f), 10.0f + 6.0f * br, 10.0f + 6.0f * br, 0,
                  pg_rgb((uint8_t)(120 + 120 * br), (uint8_t)(90 + 90 * br), (uint8_t)(40 + 30 * br)), PG3D_ADDITIVE);
    }
    if (g_phase == PH_PLAY && g_nc > 0) {
        int k = ((int)(g_clock / 1.8f)) % g_nc;
        float ph = fmodf(g_clock, 1.8f);
        if (!g_c[k].down && ph < 0.5f) {
            PG_V3 c = pg_v3_add(g_w.b[g_c[k].bi].p, pg_v3(-3.0f, 5.0f, 11.0f));
            float sz = 15.0f * sinf(ph / 0.5f * PG_PI);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), c, sz, sz, ph * 2.0f, pg_rgb(255, 250, 220), PG3D_ADDITIVE);
        }
    }
}

const MwBooth mw_booth_cans = {
    "cans",
    { { 40, 90, 200, 255 }, { 240, 240, 235, 255 }, { 120, 50, 40, 255 }, { 30, 60, 140, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 146, 150 }, { 0, 124, -380 }, 40 }
};

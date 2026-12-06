/* booth_fuzzy.c - FUZZY TARGETS (the "cat rack").
 *
 * Three stepped tiers of big stuffed monsters ("fuzzies": a felt body inside a huge halo of fur tufts).  A thrown
 * ball that touches a fuzzy knocks it BACKWARDS: it hinges round its base with a springy motion, the fur squashes
 * forward, it squeaks and puffs loose fluff.  A hard central hit flips it clean off the back of the shelf, a
 * glancing hit leaves it leaning back against the riser.  Either way it is DOWN.  Twists, round after round:
 *   - WOBBLERS: weighted roly-polys with a round bottom; the first hit only makes them rock wildly, a second puts them down
 *   - a MOVING tier that glides slowly left and right
 *   - a BOSS fuzzy (60 cm, horns and a crown) that takes three hits and shrinks its puffed-up fur with each one
 *   - POP-UPS that rise out of a tier and sink again on a slow rhythm; they stay up longer when missed
 *   - the GOLDEN fuzzy: when it goes down its whole tier does a wave and a big star burst goes off
 * Cleared rack: prize, then every fuzzy swings back up one after another with a springy overshoot.  Fuzzies that
 * still stand 40 s after the last hit get sleepy, nod more and more and tip over by themselves.
 *
 * Fur is drawn as many two-sided alpha "tuft" cards that stand on the body surface and are turned about their own
 * axis to face the eye (the tuft texture is painted fur wisps), so the silhouette is a soft pom-pom whatever the
 * body does.  Everything is booth space (cm).  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define MAXF     16
#define NTIER     3
#define MAXCARD  36
#define NSEG     14                      /* riser strip segments */
#define TH_REST  0.66f                   /* a knocked fuzzy leans back against the riser at this angle */
#define GL       15.0f                   /* g / L of a falling fuzzy */
#define CL_NX     8
#define CL_NY     5
#define CLOTH_Z (-228.0f)

static const float TIER_Y[NTIER] = { 95.0f, 135.0f, 175.0f };
static const float TIER_Z[NTIER] = { -130.0f, -165.0f, -200.0f };
static const float TIER_S[NTIER] = { 44.0f, 46.0f, 48.0f };
#define PLANK_HW 158.0f
#define PLANK_HD  18.0f
#define RISER_H   44.0f

enum { Z_UP, Z_FALL, Z_FLAT, Z_TUMBLE, Z_GONE, Z_RISE };
enum { CH_CAT, CH_OWL, CH_MON, CH_LION, CH_CHICK, CH_BAT, CH_N };
enum { P_PLAY, P_WIN };

typedef struct {
    int      st, tier, ch, hp, ps;
    bool     wob, boss, gold, pop, sleepy, started, scored;
    float    x0, S;
    float    th, om, rk, rkv, nod, sq, sqv, hy, hv, hop_t;
    float    t, ph, blink, blink_t, fur, fur_to, poy, poz, voy, sc, th0;
    float    pt, hide_d, up_d, pu, sleep_t;
    uint32_t last_serial;
    PG_Color col;
    float    dir[MAXCARD][3];
    int      ncard;
} Fz;

static Fz    g_f[MAXF];
static int   g_nf;
static Fz    g_spare[2];                 /* the two slumped fuzzies in the crate (props) */

static PG_Mesh *g_ball10, *g_ball8, *g_ball14, *g_egg, *g_horn, *g_weight, *g_fascia[NTIER], *g_rail, *g_top, *g_cloth;
static PG_Mesh *g_crate, *g_stool, *g_bucket, *g_pball;
static PG_Tex t_fur, t_sheet, t_fascia, t_cloth;

static float g_clock, g_since, g_win_hold, g_last_snd, g_slide_a;
static bool  g_active, g_sleepy_on;
static int   g_round, g_phase, g_moving_tier;
static PG_V3 g_last_hit;
static float g_cloth_base_z[CL_NX * CL_NY * 4];

/* the eye of the play view (the fur cards turn their axis to face it) */
#define VIEW_EYE_X 0.0f
#define VIEW_EYE_Y 133.0f
#define VIEW_EYE_Z 92.0f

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
static PG_Color mulc(PG_Color c, float k)
{
    return pg_rgb((uint8_t)clampf((float)c.r * k, 0, 255), (uint8_t)clampf((float)c.g * k, 0, 255), (uint8_t)clampf((float)c.b * k, 0, 255));
}
static PG_Color mixc(PG_Color a, PG_Color b, float t)
{
    return pg_rgb((uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t), (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t), (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t));
}
static float aa(float d) { return clampf(0.5f - d * 26.0f, 0, 1); }       /* d: signed distance in cell units */

static const PG_Color PAL[7] = {
    { 255, 112, 22, 255 }, { 236, 40, 150, 255 }, { 140, 226, 34, 255 }, { 24, 200, 208, 255 },
    { 152, 74, 236, 255 }, { 255, 208, 36, 255 }, { 246, 66, 70, 255 }
};
static const PG_Color GOLD = { 255, 196, 44, 255 };

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_fur(void)                  /* a plume of soft wisps: v 1 = root (bottom), 0 = tip; grey, tinted by vertex colour */
{
    PG_Image *im = pg_img_new(64, 64, 0x00FFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = ((float)x + 0.5f) / 64.0f, v = ((float)y + 0.5f) / 64.0f;
            float a = 0, g = 0.7f;
            /* a soft fan filling the lower part of the card */
            float fan_w = 0.16f + 0.30f * (1.0f - v);
            float fan = clampf((fan_w - fabsf(u - 0.5f)) / 0.12f, 0, 1) * clampf((v - 0.30f) / 0.25f, 0, 1);
            if (fan * 0.92f > a) { a = fan * 0.92f; g = 0.80f + 0.10f * rn(x >> 2, y >> 2, 3); }
            for (int i = 0; i < 9; i++) {
                float off = ((float)i - 4.0f) / 4.0f;
                float rootx = 0.5f + off * 0.12f, tipx = 0.5f + off * 0.43f + (rn(i, 1, 3) - 0.5f) * 0.10f;
                float tipv = 0.01f + 0.14f * rn(i, 2, 3);
                float s = (1.0f - v) / (1.0f - tipv);
                if (s < 0 || s > 1) continue;
                float cx = rootx + (tipx - rootx) * s + 0.07f * sinf(s * PG_PI) * (rn(i, 3, 3) - 0.5f) * 2.0f;
                float hw = 0.115f * (1.0f - s * 0.80f) + 0.020f;
                float cov = clampf((hw - fabsf(u - cx)) / 0.045f, 0, 1);
                if (cov > a) { a = cov; g = (0.88f + 0.12f * rn(i, 4, 3)) * (0.82f + 0.18f * s); }
            }
            if (a > 0.0f) im->px[y * 64 + x] = PG_ARGB((uint32_t)(a * 255.0f), (uint32_t)(g * 255.0f), (uint32_t)(g * 255.0f), (uint32_t)(g * 255.0f));
        }
    return finish(im);
}

/* 4x4 cells of 32 px: bead eye, big eye, beak, nose / crown (2 cells), closed eye, mouth / ear, whisker, cheek, fangs */
static void sheet_px(int cell, float u, float v, float *r, float *g, float *b, float *a)
{
    *r = *g = *b = 255; *a = 0;
    float dx = u - 0.5f, dy = v - 0.5f;
    switch (cell) {
    case 0: {                                                               /* bead eye */
        float d = sqrtf(dx * dx + dy * dy) - 0.43f;
        *a = aa(d);
        float k = 0.5f + 0.5f * v;
        *r = 20 + 30 * k; *g = 14 + 22 * k; *b = 30 + 36 * k;
        float h1 = sqrtf((u - 0.36f) * (u - 0.36f) + (v - 0.33f) * (v - 0.33f));
        if (h1 < 0.13f) { float t = clampf((0.13f - h1) / 0.04f, 0, 1); *r += (255 - *r) * t; *g += (255 - *g) * t; *b += (255 - *b) * t; }
        float h2 = sqrtf((u - 0.66f) * (u - 0.66f) + (v - 0.68f) * (v - 0.68f));
        if (h2 < 0.06f) { *r += 90; *g += 100; *b += 130; }
        break; }
    case 1: {                                                               /* big white eye with gold iris */
        float d = sqrtf(dx * dx + dy * dy) - 0.47f;
        *a = aa(d);
        float rr = sqrtf(dx * dx + dy * dy);
        float k = 1.0f - 0.22f * clampf((v - 0.5f) * 2.0f, 0, 1) - (rr > 0.40f ? 0.25f : 0.0f);
        *r = 252 * k; *g = 248 * k; *b = 238 * k;
        float ir = sqrtf(dx * dx + (v - 0.54f) * (v - 0.54f));
        if (ir < 0.27f) { float t = ir / 0.27f; *r = 240 - 60 * t; *g = 184 - 70 * t; *b = 30; }
        if (ir < 0.15f) { *r = 16; *g = 10; *b = 22; }
        float h = sqrtf((u - 0.40f) * (u - 0.40f) + (v - 0.42f) * (v - 0.42f));
        if (h < 0.085f) { *r = *g = *b = 255; }
        break; }
    case 2: {                                                               /* beak */
        float t = (v - 0.14f) / 0.72f;
        float w = 0.44f * (1.0f - powf(clampf(t, 0, 1), 1.3f));
        float d = fmaxf(fabsf(dx) - w, fmaxf(0.14f - v, v - 0.86f));
        *a = aa(d);
        *r = 255; *g = 150 + 60 * (1.0f - v); *b = 24 + 40 * (1.0f - v);
        if (fabsf(v - 0.46f) < 0.025f) { *r = 170; *g = 80; *b = 14; }
        break; }
    case 3: {                                                               /* nose: a rounded triangle */
        float t = (v - 0.20f) / 0.62f;
        float w = 0.42f * (1.0f - 0.78f * clampf(t, 0, 1));
        float d = fmaxf(fabsf(dx) - w, fmaxf(0.20f - v, v - 0.82f)) - 0.02f;
        *a = aa(d);
        *r = 226; *g = 86; *b = 116;
        float h = sqrtf((u - 0.40f) * (u - 0.40f) + (v - 0.36f) * (v - 0.36f));
        if (h < 0.10f) { *r = 255; *g = 190; *b = 200; }
        break; }
    case 6: {                                                               /* closed eye: a happy arc */
        float vc = 0.34f + 1.2f * dx * dx;
        float d = fmaxf(fabsf(v - vc) - 0.055f, fabsf(dx) - 0.38f);
        *a = aa(d);
        *r = 30; *g = 20; *b = 40;
        break; }
    case 7: {                                                               /* mouth with teeth */
        float ex = dx / 0.47f, ey = (v - 0.18f) / 0.70f;
        float d = (sqrtf(ex * ex + ey * ey) - 1.0f) * 0.3f;
        d = fmaxf(d, 0.18f - v);
        *a = aa(d);
        *r = 56; *g = 12; *b = 46;
        float tt = u * 4.0f; tt -= floorf(tt);
        float tooth = 0.17f + 0.22f * (1.0f - fabsf(2.0f * tt - 1.0f));
        if (v < 0.18f + tooth - 0.04f && v >= 0.18f) { *r = *g = *b = 250; }
        float td = sqrtf(dx * dx + (v - 0.84f) * (v - 0.84f) * 0.8f);
        if (td < 0.20f && v > 0.5f) { *r = 236; *g = 96; *b = 130; }
        break; }
    case 8: {                                                               /* ear: grey (tinted) with a dark inner lobe */
        float t = clampf((v - 0.02f) / 0.96f, 0, 1);
        float w = 0.46f * t;
        float d = fmaxf(fabsf(dx) - w, fmaxf(0.02f - v, v - 0.98f));
        *a = aa(d);
        *r = *g = *b = 245 - 30 * v;
        float t2 = clampf((v - 0.34f) / 0.60f, 0, 1);
        if (v > 0.34f && v < 0.94f && fabsf(dx) < 0.22f * t2 + 0.01f) { *r = 150; *g = 76; *b = 96; }
        break; }
    case 9: {                                                               /* whisker */
        float w = 0.07f * (1.0f - 0.7f * u) + 0.012f;
        float d = fmaxf(fabsf(v - 0.5f - 0.05f * u) - w, fabsf(dx) - 0.49f);
        *a = aa(d) * 0.9f;
        *r = *g = *b = 245;
        break; }
    case 10: {                                                              /* soft cheek blush */
        float rr = sqrtf(dx * dx + dy * dy) / 0.5f;
        *a = clampf(1.0f - rr, 0, 1) * 0.7f;
        *r = 255; *g = 110; *b = 140;
        break; }
    case 11: {                                                              /* two little fangs */
        float best = 1.0f;
        for (int k = 0; k < 2; k++) {
            float cx = k ? 0.72f : 0.28f;
            float t = clampf((v - 0.08f) / 0.80f, 0, 1);
            float w = 0.16f * (1.0f - t);
            float d = fmaxf(fabsf(u - cx) - w, fmaxf(0.08f - v, v - 0.88f));
            if (d < best) best = d;
        }
        *a = aa(best);
        *r = *g = *b = 252;
        break; }
    default: break;
    }
}

static PG_Tex paint_sheet(void)
{
    PG_Image *im = pg_img_new(128, 128, 0x00FFFFFFu);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int cx = x / 32, cy = y / 32, cell = cy * 4 + cx;
            float r, g, b, a;
            if (cell == 4 || cell == 5) {                                  /* the crown spans two cells */
                float u = ((float)(x - 32) + 0.5f) / 64.0f, v = ((float)(y - 32) + 0.5f) / 32.0f;
                float tipx = u < 0.33f ? 0.17f : u < 0.66f ? 0.5f : 0.83f;
                float inside_band = (v > 0.52f && v < 0.92f && u > 0.04f && u < 0.96f) ? 1.0f : 0.0f;
                float t = clampf((v - 0.12f) / 0.40f, 0, 1);
                float pw = 0.15f * t;
                float inside_pt = (v > 0.12f && v <= 0.52f && fabsf(u - tipx) < pw + 0.02f) ? 1.0f : 0.0f;
                a = (inside_band > 0 || inside_pt > 0) ? 1.0f : 0.0f;
                float k = 0.78f + 0.3f * (1.0f - v);
                r = 255 * k; g = 205 * k; b = 56 * k;
                if (inside_band > 0 && (v < 0.58f || v > 0.86f)) { r *= 0.8f; g *= 0.7f; b *= 0.5f; }
                float gx = u < 0.5f ? 0.3f : 0.7f;
                if (sqrtf((u - gx) * (u - gx) * 4.0f + (v - 0.72f) * (v - 0.72f)) < 0.11f) { r = 230; g = 40; b = 70; a = 1; }
                for (int q = 0; q < 3; q++) {
                    float tx = q == 0 ? 0.17f : q == 1 ? 0.5f : 0.83f;
                    if (sqrtf((u - tx) * (u - tx) * 4.0f + (v - 0.14f) * (v - 0.14f)) < 0.10f) { r = q == 1 ? 60 : 255; g = q == 1 ? 200 : 255; b = q == 1 ? 240 : 255; a = 1; }
                }
            } else {
                sheet_px(cell, ((float)(x & 31) + 0.5f) / 32.0f, ((float)(y & 31) + 0.5f) / 32.0f, &r, &g, &b, &a);
            }
            if (a > 0.0f) im->px[y * 128 + x] = PG_ARGB((uint32_t)(clampf(a, 0, 1) * 255.0f), (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255));
        }
    return finish(im);
}

static PG_Tex paint_fascia(void)               /* one tile (22 cm x 44 cm): orange / cream stripes, gold trim, a purple diamond */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int s = (x / 16) & 1;
            float r = s ? 250 : 232, g = s ? 236 : 104, b = s ? 200 : 30;
            float n = 0.94f + 0.10f * rn(x, y, 5);
            float vsh = 0.88f + 0.12f * sinf((float)y * 0.05f + 1.0f);
            r *= n * vsh; g *= n * vsh; b *= n * vsh;
            if (y < 7) { float k = 0.8f + 0.2f * rn(x, y, 6); r = 232 * k; g = 172 * k; b = 52 * k; if (y == 6) { r *= 0.45f; g *= 0.4f; b *= 0.4f; } }
            else if (y > 56) { r = 74 + 14 * rn(x, y, 7); g = 36; b = 90; if (y == 57) { r = 232; g = 172; b = 52; } }
            float xc = ((float)x - 31.5f) * 0.353f, yc = ((float)y - 30.0f) * 0.69f;
            float dd = fabsf(xc) / 8.5f + fabsf(yc) / 8.5f;
            if (dd < 1.0f) {
                r = 96; g = 40; b = 124;
                if (dd > 0.80f) { r = 240; g = 190; b = 70; }
                else if (dd < 0.40f) { float k = 1.0f - dd / 0.4f; r += 150 * k; g += 120 * k; b += 40 * k; }
            }
            if (rn(x, y, 23) > 0.985f) { r += 24; g += 22; b += 22; }
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_cloth(void)                /* striped canvas catch-cloth with painted stars */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int s = (x / 32) & 1;
            float r = s ? 96 : 66, g = s ? 42 : 30, b = s ? 142 : 112;
            float fold = 0.78f + 0.22f * sinf((float)x * 0.2f * 3.14159f);
            float n = 0.92f + 0.12f * rn(x, y, 9);
            float vg = 0.8f + 0.2f * ((float)y / 63.0f);
            r *= fold * n * vg; g *= fold * n * vg; b *= fold * n * vg;
            if (y > 58) { r = 200 * n; g = 150 * n; b = 50 * n; }
            im->px[y * 64 + x] = px3(r, g, b);
        }
    static const float st[3][3] = { { 16, 18, 10.0f }, { 46, 36, 8.0f }, { 22, 50, 5.0f } };
    for (int i = 0; i < 3; i++) pg_img_star(im, st[i][0], st[i][1], st[i][2], st[i][2] * 0.45f, 5, 0.3f * (float)i, PG_ARGB(255, 246, 196, 70));
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_fascia(void)              /* NSEG tiles across the whole rack, a vertical board facing +z */
{
    PG_Mesh *m = pg_mesh_new(NSEG * 4, NSEG * 6);
    int vi = 0, ii = 0;
    float w = 2.0f * PLANK_HW / (float)NSEG;
    for (int s = 0; s < NSEG; s++) {
        float x0 = -PLANK_HW + w * (float)s, x1 = x0 + w;
        static const float uu[4] = { 0, 1, 1, 0 }, vv[4] = { 1, 1, 0, 0 };
        float px[4] = { x0, x1, x1, x0 }, py[4] = { -RISER_H * 0.5f, -RISER_H * 0.5f, RISER_H * 0.5f, RISER_H * 0.5f };
        int base = vi;
        for (int k = 0; k < 4; k++) {
            PG_Vertex *v = &m->v[vi++];
            v->x = px[k]; v->y = py[k]; v->z = 0; v->nx = 0; v->ny = 0; v->nz = 1; v->u = uu[k]; v->v = vv[k]; v->c = pg_rgb(255, 255, 255);
        }
        m->idx[ii++] = (uint16_t)base; m->idx[ii++] = (uint16_t)(base + 1); m->idx[ii++] = (uint16_t)(base + 2);
        m->idx[ii++] = (uint16_t)base; m->idx[ii++] = (uint16_t)(base + 2); m->idx[ii++] = (uint16_t)(base + 3);
    }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *make_cloth(void)               /* CL_NX x CL_NY cells, each with its own 0..1 texture tile */
{
    const int NX = CL_NX, NY = CL_NY;
    PG_Mesh *m = pg_mesh_new(NX * NY * 4, NX * NY * 6);
    int vi = 0, ii = 0;
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            int base = vi;
            for (int k = 0; k < 4; k++) {
                int ci = i + (k & 1), cj = j + (k >> 1);
                PG_Vertex *v = &m->v[vi];
                v->x = -156.0f + 312.0f * (float)ci / NX; v->y = 252.0f - 210.0f * (float)cj / NY; v->z = CLOTH_Z;
                v->nx = 0; v->ny = 0; v->nz = 1;
                v->u = (float)(k & 1); v->v = (float)(k >> 1); v->c = pg_rgb(255, 255, 255);
                g_cloth_base_z[vi] = CLOTH_Z;
                vi++;
            }
            m->idx[ii++] = (uint16_t)base; m->idx[ii++] = (uint16_t)(base + 2); m->idx[ii++] = (uint16_t)(base + 3);
            m->idx[ii++] = (uint16_t)base; m->idx[ii++] = (uint16_t)(base + 3); m->idx[ii++] = (uint16_t)(base + 1);
        }
    m->nv = vi; m->ni = ii;
    return m;
}

static void fz_free_meshes(void)
{
    PG_Mesh **all[] = { &g_ball10, &g_ball8, &g_ball14, &g_egg, &g_horn, &g_weight, &g_fascia[0], &g_fascia[1], &g_fascia[2], &g_rail, &g_top, &g_cloth,
                        &g_crate, &g_stool, &g_bucket, &g_pball };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

static void round_setup(int round, bool instant);

static void init(void)
{
    static const float ball[] = { 0.02f, -1.0f, 0.707f, -0.707f, 1.0f, 0.0f, 0.707f, 0.707f, 0.02f, 1.0f };
    static const float egg[]  = { 0.02f, -1.0f, 0.74f, -0.78f, 1.0f, -0.22f, 0.86f, 0.45f, 0.5f, 0.82f, 0.02f, 1.0f };
    static const float horn[] = { 3.4f, 0.0f, 2.7f, 6.0f, 1.5f, 11.0f, 0.02f, 16.0f };
    static const float wt[]   = { 0.02f, -1.0f, 0.7f, -0.72f, 1.0f, 0.0f };
    static const float stool[] = { 7.0f, 0.0f, 5.0f, 3.0f, 4.6f, 9.0f, 7.5f, 13.0f, 0.02f, 13.0f };
    static const float bucket[] = { 6.0f, 0.0f, 6.6f, 4.0f, 7.4f, 12.0f, 7.9f, 13.5f };
    g_ball10 = mw_mesh_lathe(ball, 5, 10, false, false);
    g_ball8 = mw_mesh_lathe(ball, 5, 8, false, false);
    g_ball14 = mw_mesh_lathe(ball, 5, 14, false, false);
    g_egg = mw_mesh_lathe(egg, 6, 10, false, false);
    pg_mesh_gradient_y(g_egg, pg_rgb(255, 255, 255), pg_rgb(210, 200, 214));
    g_horn = mw_mesh_lathe(horn, 4, 8, true, false);
    g_weight = mw_mesh_lathe(wt, 3, 8, false, false);
    g_rail = pg_mesh_box(PLANK_HW, 2.2f, 2.6f);
    g_top = pg_mesh_floor(PLANK_HW, PLANK_HD, 4, 1);
    g_cloth = make_cloth();
    for (int i = 0; i < NTIER; i++) g_fascia[i] = make_fascia();
    g_crate = pg_mesh_box(11.0f, 7.0f, 10.0f);
    g_stool = mw_mesh_lathe(stool, 5, 8, true, false);
    g_bucket = mw_mesh_lathe(bucket, 4, 10, true, false);
    g_pball = pg_mesh_sphere(4.8f, 7, 5);
    t_fur = paint_fur(); t_sheet = paint_sheet(); t_fascia = paint_fascia(); t_cloth = paint_cloth();
    memset(g_f, 0, sizeof g_f); memset(g_spare, 0, sizeof g_spare);
    g_nf = 0; g_clock = 0; g_round = 0; g_active = false; g_last_snd = -1;
    g_last_hit = pg_v3(0, 150, -165);
    round_setup(0, true);
}

static void shutdown(void) { fz_free_meshes(); }

/* ------------------------------------------------------------------ rounds */
static void card_dirs(Fz *f, int n)
{
    f->ncard = 0;
    float az0 = f->ph * 5.0f;
    for (int i = 0; i < n && f->ncard < MAXCARD; i++) {
        float z = -0.55f + 1.10f * (((float)i + 0.5f) / (float)n);
        float az = az0 + (float)i * 2.39996f;
        float r = sqrtf(1.0f - z * z);
        float dx = r * cosf(az), dy = r * sinf(az), dz = z;
        if (f->wob && dy < -0.62f) continue;                          /* a round bare bottom */
        f->dir[f->ncard][0] = dx; f->dir[f->ncard][1] = dy; f->dir[f->ncard][2] = dz;
        f->ncard++;
    }
}

static Fz *add_fz(int tier, float x, float S)
{
    if (g_nf >= MAXF) return NULL;
    Fz *f = &g_f[g_nf];
    memset(f, 0, sizeof *f);
    f->tier = tier; f->x0 = x; f->S = S; f->hp = 1; f->fur = f->fur_to = 1.0f; f->sc = 1.0f; f->pu = 1.0f;
    f->ph = (float)(hsh(g_nf, tier, 77) & 1023) * 0.00614f;
    f->blink_t = 1.5f + 3.0f * rn(g_nf, tier, 5);
    g_nf++;
    return f;
}

static PG_Color body_col(int idx) { return PAL[idx % 7]; }

static void round_setup(int round, bool instant)
{
    g_nf = 0;
    memset(g_f, 0, sizeof g_f);
    g_moving_tier = -1;
    int lay = round % 6;
    static const float X5[5] = { -110, -55, 0, 55, 110 };
    static const float X4[4] = { -82.5f, -27.5f, 27.5f, 82.5f };
    static const float X4b[4] = { -96, -32, 32, 96 };
    static const float X3[3] = { -55, 0, 55 };
    static const float X2[2] = { -33, 33 };
    static const float X4c[4] = { -105, -55, 55, 105 };
    switch (lay) {
    case 0: case 2: case 3:
        for (int i = 0; i < 5; i++) add_fz(0, X5[i], TIER_S[0]);
        for (int i = 0; i < 4; i++) add_fz(1, X4[i], TIER_S[1]);
        for (int i = 0; i < 4; i++) add_fz(2, X4b[i], TIER_S[2]);
        break;
    case 1: case 5:
        for (int i = 0; i < 4; i++) add_fz(0, X4[i], TIER_S[0]);
        for (int i = 0; i < 3; i++) add_fz(1, X3[i], TIER_S[1]);
        for (int i = 0; i < 2; i++) add_fz(2, X2[i], TIER_S[2]);
        break;
    default: {                                                         /* the boss round */
        for (int i = 0; i < 4; i++) add_fz(0, X4[i], TIER_S[0]);
        static const float XM[5] = { -128, -78, 0, 78, 128 };
        for (int i = 0; i < 5; i++) { Fz *f = add_fz(1, XM[i], i == 2 ? 68.0f : TIER_S[1]); if (i == 2) { f->boss = true; f->hp = 3; } }
        for (int i = 0; i < 4; i++) add_fz(2, X4c[i], TIER_S[2]);
        break; }
    }
    if (lay == 2 || lay == 5) g_moving_tier = 1;
    /* characters and colours reshuffle every round */
    int coff = pg_rand_int(0, 5), poff = pg_rand_int(0, 6), pstep = 2 + (round % 3);
    for (int i = 0; i < g_nf; i++) {
        Fz *f = &g_f[i];
        f->ch = (i * 5 + coff + round) % CH_N;
        f->col = body_col(i * pstep + poff + round / 6);
        if (f->boss) { f->ch = CH_MON; f->col = PAL[4 + (round / 6) % 2 * 2]; }
    }
    /* twists */
    int popn = lay == 3 ? 4 : lay == 5 ? 2 : 0;
    int wobn = (lay == 0) ? 2 : (lay == 1 || lay == 3 || lay == 4) ? 1 : 2;
    bool gold = lay == 1 || lay == 2 || lay == 3 || lay == 5;
    for (int pass = 0; pass < 3; pass++) {
        int want = pass == 0 ? (gold ? 1 : 0) : pass == 1 ? popn : wobn;
        for (int tries = 0; want > 0 && tries < 100; tries++) {
            Fz *f = &g_f[pg_rand_int(0, g_nf - 1)];
            if (f->boss || f->gold || f->wob || f->pop) continue;
            if (pass == 0 && f->tier == 0) continue;
            if (pass == 1 && (f->tier == 0 || (lay == 3 && f->tier == 1 && f->x0 < -30.0f) || (lay == 3 && f->tier == 1 && f->x0 > 30.0f))) continue;
            if (pass == 1 && lay == 5 && f->tier != 2) continue;
            if (pass == 2 && (f->tier == 2 && lay != 0)) continue;
            if (pass == 0) { f->gold = true; f->col = GOLD; f->S *= 1.05f; }
            else if (pass == 1) f->pop = true;
            else { f->wob = true; f->hp = 2; f->S *= 0.96f; }
            want--;
        }
    }
    if (lay == 3) {                                                    /* the two middle ones of tier 1 as pop-ups stay (4 total on tiers 2/3) */
        int n = 0;
        for (int i = 0; i < g_nf; i++) if (g_f[i].pop) n++;
        for (int i = 0; i < g_nf && n < popn; i++) if (g_f[i].tier == 2 && !g_f[i].pop && !g_f[i].gold && !g_f[i].wob) { g_f[i].pop = true; n++; }
    }
    int order = 0;
    for (int i = 0; i < g_nf; i++) {
        Fz *f = &g_f[i];
        int base = f->tier == 2 ? 24 : f->tier == 1 ? 28 : 30;
        if (f->boss) base = 36;
        card_dirs(f, base);
        f->hy = 0; f->hv = 0;
        if (f->pop) {
            f->ps = 0; f->pt = -0.7f * (float)(order % 4) - 0.3f; f->hide_d = 2.0f + 0.5f * (float)(order % 3); f->up_d = 3.4f; f->pu = 0.0f;
            if (instant && (order & 1)) { f->ps = 2; f->pt = 0.5f * (float)order; f->pu = 1.0f; }
        }
        if (instant) { f->st = Z_UP; f->sc = 1.0f; }
        else if (f->pop) { f->st = Z_UP; f->sc = 1.0f; }
        else {
            f->st = Z_RISE; f->t = -0.3f - 0.085f * (float)order; f->th0 = TH_REST; f->th = TH_REST; f->sc = 0.0f; f->started = false;
        }
        order++;
    }
    g_phase = P_PLAY; g_since = 0; g_win_hold = 0; g_sleepy_on = false;
}

/* ------------------------------------------------------------------ geometry helpers */
typedef struct { float c, s, rb, sc, hx, hy, hz; } Xf;

static float fz_slide(const Fz *f)
{
    return (f->tier == g_moving_tier) ? g_slide_a : 0.0f;
}

static float fz_Rb(const Fz *f) { return f->S * 0.5f * (f->wob ? 0.62f : f->boss ? 0.52f : 0.56f); }
static float fz_Hc(const Fz *f) { return f->S * 0.5f - 1.0f; }

static Xf fz_xf(const Fz *f, float *theta_out)
{
    float th = f->th + f->rk + f->nod;
    if (f->st == Z_UP || f->st == Z_RISE) th += 0.012f * sinf(g_clock * 1.3f + f->ph);
    float sc = f->sc;
    float Hc = fz_Hc(f);
    float pu = f->pop ? f->pu : 1.0f;
    float rb_full = 0.34f * Hc * sc;
    float rb = th > 0 ? rb_full * clampf(th / TH_REST, 0, 1) : 0.0f;
    Xf t;
    t.c = cosf(th); t.s = sinf(th); t.rb = rb; t.sc = sc * (0.55f + 0.45f * pu);
    t.hx = f->x0 + fz_slide(f);
    t.hy = TIER_Y[f->tier] + f->hy + f->poy - (1.0f - pu) * Hc * 2.1f + 0.6f * sinf(g_clock * 1.9f + f->ph) * (f->st == Z_UP ? 1.0f : 0.0f) + 0.6f;
    t.hz = TIER_Z[f->tier] + f->poz;
    if (theta_out) *theta_out = th;
    return t;
}

static PG_V3 xf(const Xf *t, float x, float y, float z)
{
    float qx = x * t->sc, qy = y * t->sc, qz = z * t->sc + t->rb;
    float zz = qz * t->c - qy * t->s, yy = qy * t->c + qz * t->s;
    return pg_v3(t->hx + qx, t->hy + yy, t->hz - t->rb + zz);
}

static PG_V3 fz_centre(const Fz *f)
{
    Xf t = fz_xf(f, NULL);
    return xf(&t, 0, fz_Hc(f), 0);
}

static float fz_hit_r(const Fz *f) { return f->S * 0.5f * (0.62f + 0.38f * f->fur) * 1.04f; }

static bool fz_hittable(const Fz *f)
{
    if (f->st != Z_UP) return false;
    if (f->pop && f->pu < 0.78f) return false;
    return true;
}

/* ------------------------------------------------------------------ sounds */
static void squeak(int ch, float vol_k)
{
    if (!g_active || g_clock - g_last_snd < 0.07f) return;
    g_last_snd = g_clock;
    float k = 1.0f + 0.12f * pg_rand_range(-1.0f, 1.0f), v = 0.15f * vol_k;
    switch (ch) {
    case CH_CAT:   pg_tone(PG_WAVE_SINE, 620 * k, 940 * k, 150, v); break;
    case CH_OWL:   pg_tone(PG_WAVE_SINE, 370 * k, 300 * k, 190, v * 1.1f); break;
    case CH_MON:   pg_tone(PG_WAVE_TRI, 170 * k, 270 * k, 160, v); break;
    case CH_LION:  pg_tone(PG_WAVE_TRI, 260 * k, 175 * k, 210, v * 0.9f); break;
    case CH_CHICK: pg_tone(PG_WAVE_SINE, 980 * k, 1300 * k, 90, v * 0.8f); break;
    default:       pg_tone(PG_WAVE_SINE, 780 * k, 1120 * k, 130, v * 0.85f); break;
    }
}

static PG_Color fur_tip(const Fz *f) { return mixc(mulc(f->col, 1.08f), C(255, 250, 235), f->gold ? 0.30f : 0.20f); }

static void fx_loose(const Fz *f, float strength)
{
    PG_V3 c = pg_v3_add(fz_centre(f), pg_v3(0, 0, 8.0f));
    if (g_active) {
        mw_fx_puff(c, f->S * (0.7f + 0.4f * strength), mixc(f->col, C(255, 255, 255), 0.25f));
        mw_fx_shards(c, 4 + (int)(5.0f * strength), fur_tip(f));
    }
}

/* ------------------------------------------------------------------ knocking */
static void jostle(const Fz *from, float power)
{
    for (int j = 0; j < g_nf; j++) {
        Fz *o = &g_f[j];
        if (o == from || o->st != Z_UP) continue;
        float dx = o->x0 + fz_slide(o) - (from->x0 + fz_slide(from)), dy = (TIER_Y[o->tier] - TIER_Y[from->tier]) * 1.4f, dz = (TIER_Z[o->tier] - TIER_Z[from->tier]) * 0.8f;
        float l = sqrtf(dx * dx + dy * dy + dz * dz);
        if (l > 85.0f || l < 0.1f) continue;
        float k = (1.0f - l / 85.0f) * power;
        o->rkv += (dx > 0 ? 1.0f : -0.4f) * 0.0f + 1.7f * k;
        o->sqv += 2.0f * k;
    }
}

static void golden_wave(const Fz *g)
{
    PG_V3 c = pg_v3_add(fz_centre(g), pg_v3(0, 4, 10));
    if (g_active) {
        mw_fx_stars(c, 36, GOLD);
        mw_fx_ring(c, 60.0f, GOLD);
        mw_fx_confetti(c, 14);
        pg_sfx_sparkle(0.35f);
    }
    for (int j = 0; j < g_nf; j++) {
        Fz *o = &g_f[j];
        if (o == g || o->tier != g->tier) continue;
        float d = fabsf(o->x0 - g->x0);
        o->hop_t = -(0.05f + d * 0.0034f);
    }
}

static void knock_down(Fz *f, float P, float cf, bool force_flip, bool quiet)
{
    PG_V3 c = pg_v3_add(fz_centre(f), pg_v3(0, 0, 8.0f));
    f->rk = 0; f->rkv = 0; f->nod = 0; f->scored = true;
    bool flip = force_flip || (P > 0.70f && cf > 0.50f);
    if (f->boss) flip = true;
    if (flip) {
        f->st = Z_TUMBLE; f->t = 0; f->om = f->boss ? 3.6f : 6.4f; f->voy = f->boss ? 70.0f : 150.0f; f->poy = 0; f->poz = 0;
    } else {
        f->st = Z_FALL; f->t = 0; f->om = 2.2f + 3.0f * P;
    }
    f->sqv += 6.0f * P;
    if (!quiet) { fx_loose(f, flip ? 1.0f : 0.7f); }
    if (g_active) {
        mw_cheer(c);
        if (f->boss) { mw_fx_confetti(c, 70); mw_fx_stars(c, 40, C(255, 214, 80)); mw_cheer(pg_v3_add(c, pg_v3(-24, 6, 0))); mw_cheer(pg_v3_add(c, pg_v3(24, 6, 0))); pg_sfx_sparkle(0.4f); }
    }
    g_last_hit = c;
    if (f->gold) golden_wave(f);
}

static void hit_fz(Fz *f, MwBall *b)
{
    PG_V3 c = fz_centre(f);
    float R = fz_hit_r(f);
    float dx = b->p.x - c.x, dy = b->p.y - c.y;
    float P = clampf(-b->v.z / 900.0f, 0.25f, 1.25f);
    float cf = 1.0f - clampf(sqrtf(dx * dx + dy * dy) / R, 0, 1);
    f->last_serial = b->serial;
    g_since = 0;
    float spd = sqrtf(b->v.x * b->v.x + b->v.y * b->v.y + b->v.z * b->v.z);
    if (g_active) mw_snd_soft(spd);
    squeak(f->ch, 1.0f);
    f->sqv += 7.0f * P;
    jostle(f, P);
    f->hp--;
    if (f->boss && f->hp > 0) {
        f->fur_to = f->hp == 2 ? 0.80f : 0.62f;
        f->rkv += 2.4f * P;
        fx_loose(f, 1.4f);
        if (g_active) { mw_fx_puff(pg_v3_add(c, pg_v3(0, 14, 8)), f->S * 1.1f, mixc(f->col, C(255, 255, 255), 0.4f)); pg_sfx_squish(0.30f, 0.8f); }
    } else if (f->wob && f->hp > 0) {
        f->rkv += 4.4f * P;
        fx_loose(f, 0.6f);
        if (g_active) pg_sfx_boing(0.22f, 0.9f + 0.2f * P);
    } else {
        knock_down(f, P, cf, false, false);
    }
    /* the ball loses nearly all its speed in the fur and drops */
    b->v = pg_v3(b->v.x * 0.10f, fminf(b->v.y * 0.10f, -8.0f), b->v.z * 0.05f);
    b->hits++;
}

/* ------------------------------------------------------------------ simulation */
static float ease_back(float t)
{
    t = clampf(t, 0, 1);
    const float c1 = 2.0f, c3 = c1 + 1.0f;
    float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

static void update_fz(Fz *f, float dt, bool active)
{
    f->sqv += (-70.0f * f->sq - 5.5f * f->sqv) * dt; f->sq += f->sqv * dt;
    float kk = f->wob ? 52.0f : f->boss ? 24.0f : 80.0f, cc = f->wob ? 0.8f : f->boss ? 1.5f : 2.6f;
    f->rkv += (-kk * f->rk - cc * f->rkv) * dt; f->rk += f->rkv * dt;
    f->rk = clampf(f->rk, -0.9f, 0.9f);
    f->fur += (f->fur_to - f->fur) * clampf(7.0f * dt, 0, 1);
    if (f->hop_t < 0) { f->hop_t += dt; if (f->hop_t >= 0) { f->hop_t = 0; f->hv = 120.0f; f->rkv += 0.8f; f->sqv += 2.0f; if (active) mw_fx_stars(pg_v3_add(fz_centre(f), pg_v3(0, 0, 10)), 4, GOLD); } }
    f->hv += MW_GRAVITY * dt; f->hy += f->hv * dt;
    if (f->hy < 0) { f->hy = 0; f->hv = 0; }
    f->blink_t -= dt;
    if (f->blink_t < 0) { f->blink = 0.13f; f->blink_t = 2.2f + 3.2f * pg_randf(); }
    if (f->blink > 0) f->blink -= dt;

    switch (f->st) {
    case Z_UP:
        if (f->pop) {                                                  /* the calm pop-up rhythm */
            float tgt = f->pu;
            f->pt += dt;
            if (f->sleepy) tgt = 1.0f;
            else switch (f->ps) {
                case 0: tgt = 0.0f; if (f->pt > f->hide_d) { f->ps = 1; f->pt = 0; } break;
                case 1: tgt = 1.0f; if (f->pu >= 0.999f) { f->ps = 2; f->pt = 0; } break;
                case 2: tgt = 1.0f; if (f->pt > f->up_d) { f->ps = 3; f->pt = 0; f->up_d = fminf(f->up_d + 1.6f, 11.0f); } break;
                default: tgt = 0.0f; if (f->pu <= 0.001f) { f->ps = 0; f->pt = 0; f->hide_d = 2.2f + 0.6f * pg_randf(); } break;
            }
            if (f->pt < 0 && f->ps == 0) tgt = 0.0f;
            float step = 0.85f * dt;
            f->pu += clampf(tgt - f->pu, -step, step);
        }
        if (f->sleepy) {
            f->sleep_t += dt;
            if (f->sleep_t > 0) {
                float A = sstep(0.0f, 5.0f, f->sleep_t);
                f->nod = -0.42f * A * (0.5f - 0.5f * cosf(f->sleep_t * 1.7f)) * (f->boss ? 0.6f : 1.0f);
                if (f->sleep_t > 6.5f && f->pu > 0.95f) {              /* tips over by itself, a no-penalty down */
                    f->nod = 0;
                    PG_V3 c = pg_v3_add(fz_centre(f), pg_v3(0, 0, 8));
                    f->scored = true;
                    if (f->boss) { f->st = Z_TUMBLE; f->t = 0; f->om = 2.2f; f->voy = 10; f->poy = f->poz = 0; }
                    else { f->st = Z_FALL; f->t = 0; f->om = 0.7f; }
                    if (active) { mw_snd_soft(90.0f); mw_fx_puff(c, f->S * 0.8f, mixc(f->col, C(255, 255, 255), 0.25f)); }
                    squeak(f->ch, 0.6f);
                    g_last_hit = c;
                }
            }
        }
        break;
    case Z_FALL: {
        f->t += dt;
        for (int s = 0; s < 2; s++) {
            f->om += GL * sinf(clampf(f->th, 0.05f, 1.4f)) * (dt * 0.5f) * (f->th > 0.0f ? 1.0f : 0.2f);
            f->th += f->om * dt * 0.5f;
            if (f->th >= TH_REST) {
                f->th = TH_REST;
                if (f->om > 0.9f) { f->sqv += 0.9f * f->om; if (active) mw_snd_soft(f->om * 70.0f); f->om = -0.30f * f->om; }
                else { f->om = 0; f->st = Z_FLAT; f->t = 0; break; }
            }
        }
        break; }
    case Z_FLAT:
        f->t += dt;
        break;
    case Z_TUMBLE:
        f->t += dt;
        f->th += f->om * dt;
        f->poy += f->voy * dt; f->voy += MW_GRAVITY * 0.6f * dt;
        f->poz -= 34.0f * dt;
        f->sc = 1.0f - sstep(0.45f, 1.05f, f->t);
        if (f->t > 1.1f) { f->st = Z_GONE; f->sc = 0; if (active) mw_snd_soft(110.0f); }
        break;
    case Z_RISE: {
        if (f->t < 0) {
            f->t += dt;
            f->sc = 0;
            if (f->t >= 0) { f->t = 0; if (active) { float fr = pg_note_hz(3 + (int)(f - g_f) % 7) ; pg_tone(PG_WAVE_SINE, fr * 0.8f, fr * 1.25f, 140.0f, 0.10f); } }
            break;
        }
        f->t += dt;
        f->sc = sstep(0.0f, 0.12f, f->t);
        float u = f->t / 0.62f;
        f->th = f->th0 * (1.0f - ease_back(u));
        if (u >= 1.0f) { f->st = Z_UP; f->th = 0; f->sc = 1.0f; f->sqv += 2.5f; f->rkv += 0.6f; }
        break; }
    default: break;
    }
}

static void update(bool active)
{
    float dt = PG_DT;
    g_clock += dt;
    g_active = active;
    g_slide_a = 26.0f * sinf(g_clock * 0.42f);
    for (int i = 0; i < g_nf; i++) update_fz(&g_f[i], dt, active);
    for (int i = 0; i < 2; i++) { g_spare[i].sq = 0.15f * sinf(g_clock * 1.3f + (float)i * 2.0f); }
    if (!active) return;

    int standing = 0, busy = 0;
    for (int i = 0; i < g_nf; i++) {
        const Fz *f = &g_f[i];
        if (f->st == Z_UP || f->st == Z_RISE) standing++;
        else if (f->st == Z_FALL || f->st == Z_TUMBLE) busy++;
    }
    switch (g_phase) {
    case P_PLAY:
        g_since += dt;
        if (g_since > 40.0f && standing > 0 && !g_sleepy_on) {         /* sleepy: stand and nod, tip over one after another */
            g_sleepy_on = true;
            int k = 0;
            for (int i = 0; i < g_nf; i++) {
                Fz *f = &g_f[i];
                if (f->st != Z_UP) continue;
                f->sleepy = true; f->sleep_t = -0.5f * (float)k++;
            }
        }
        if (standing == 0 && busy == 0 && g_nf > 0) {
            g_phase = P_WIN; g_win_hold = 0;
            mw_prize(pg_v3(0, 150, -165));
        }
        break;
    case P_WIN:
        g_win_hold += dt;
        if (g_win_hold > 1.2f && (!mw_prize_busy() || g_win_hold > 8.0f)) { g_round++; round_setup(g_round, false); }
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ collision and aiming */
typedef struct { PG_V3 lo, hi; float rest; } Box;
static void tier_box(int i, PG_V3 *lo, PG_V3 *hi)
{
    *lo = pg_v3(-PLANK_HW, TIER_Y[i] - RISER_H, TIER_Z[i] - PLANK_HD);
    *hi = pg_v3(PLANK_HW, TIER_Y[i], TIER_Z[i] + PLANK_HD);
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    for (int i = 0; i < g_nf; i++) {
        Fz *f = &g_f[i];
        if (!fz_hittable(f) || f->last_serial == b->serial) continue;
        PG_V3 c = fz_centre(f);
        PG_V3 d = pg_v3_sub(b->p, c);
        float R = fz_hit_r(f) + b->r * 0.8f;
        if (pg_v3_dot(d, d) < R * R) hit_fz(f, b);
    }
    PG_V3 lo, hi, imp;
    for (int i = 0; i < NTIER; i++) {
        tier_box(i, &lo, &hi);
        if (mw_ball_vs_box(b, lo, hi, 0.22f, &imp)) {
            float s = pg_v3_len(imp);
            if (s > 90.0f) mw_snd_knock_wood(s);
            b->v = pg_v3_scale(b->v, 0.5f);
        }
    }
    if (mw_ball_vs_box(b, pg_v3(-PLANK_HW, 30, CLOTH_Z - 10), pg_v3(PLANK_HW, MW_CEIL_Y, CLOTH_Z - 2), 0.10f, &imp)) {
        float s = pg_v3_len(imp);
        if (s > 40.0f) mw_snd_soft(s);
        b->v = pg_v3_scale(b->v, 0.4f);
    }
}

typedef struct { PG_V3 c; float R, Rs; } Tgt;

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    Tgt tg[MAXF];
    int n = 0;
    for (int i = 0; i < g_nf; i++) {
        const Fz *f = &g_f[i];
        if (!fz_hittable(f)) continue;
        float R = fz_hit_r(f);
        tg[n++] = (Tgt){ fz_centre(f), R, R * 0.85f };
    }
    int best = -1;
    float best_score = 1e30f;
    PG_V3 best_d = pg_v3(0, 0, 0);
    for (int i = 0; i < n; i++) {
        PG_V3 oc = pg_v3_sub(tg[i].c, ro);
        float tc = pg_v3_dot(oc, rd);
        if (tc < 20.0f) continue;
        PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, tc));
        PG_V3 d = pg_v3_sub(q, tg[i].c);
        float dist = pg_v3_len(d);
        if (dist > 1.40f * tg[i].R) continue;
        float score = dist <= tg[i].R * 0.95f ? tc : 1e6f + dist / tg[i].R;
        if (score < best_score) { best_score = score; best = i; best_d = d; }
    }
    if (best < 0) return false;
    float l = pg_v3_len(best_d), lim = 0.70f * tg[best].Rs;
    if (l > lim) best_d = pg_v3_scale(best_d, lim / l);
    float l2 = pg_v3_dot(best_d, best_d);
    float hz = sqrtf(fmaxf(tg[best].Rs * tg[best].Rs - l2, 4.0f));
    *hit = pg_v3_sub(pg_v3_add(tg[best].c, best_d), pg_v3_scale(rd, hz));
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int pass = 0; pass < NTIER && best < 0; pass++)
        for (int i = 0; i < g_nf; i++) {
            const Fz *f = &g_f[i];
            if (f->tier != pass || !fz_hittable(f)) continue;
            float d = fabsf(f->x0 + fz_slide(f));
            if (d < bd) { bd = d; best = i; }
        }
    if (best < 0) return pg_v3(0, 130, -150);
    PG_V3 c = fz_centre(&g_f[best]);
    return pg_v3(c.x, c.y, c.z + 14.0f);
}

/* ------------------------------------------------------------------ drawing */
static const unsigned FLD = PG3D_UNLIT | PG3D_TWOSIDED;

static void put_v(PG_Vertex *v, PG_V3 p, float u, float vv, PG_Color c)
{
    v->x = p.x; v->y = p.y; v->z = p.z; v->nx = 0; v->ny = 0; v->nz = 1; v->u = u; v->v = vv; v->c = c;
}

static void quad4(PG_Tex tex, PG_V3 a, PG_V3 b, PG_V3 c, PG_V3 d, float u0, float v0, float u1, float v1, PG_Color ca, PG_Color cb, PG_Color cc, PG_Color cd)
{
    PG_Vertex v[4];
    put_v(&v[0], a, u0, v1, ca); put_v(&v[1], b, u1, v1, cb); put_v(&v[2], c, u1, v0, cc); put_v(&v[3], d, u0, v0, cd);
    mw_tri(tex, &v[0], &v[1], &v[2], FLD);
    mw_tri(tex, &v[0], &v[2], &v[3], FLD);
}

/* a face part: a flat quad on the body, in the body's own frame (rotates with it) */
static void fq_uv(const Xf *t, float u0, float v0, float u1, float v1, float cx, float cy, float cz, float hw, float hh, float roll, PG_Color c)
{
    float cs = cosf(roll), sn = sinf(roll);
    static const float lx[4] = { -1, 1, 1, -1 }, ly[4] = { -1, -1, 1, 1 };
    PG_V3 p[4];
    for (int k = 0; k < 4; k++) {
        float x = lx[k] * hw, y = ly[k] * hh;
        p[k] = xf(t, cx + x * cs - y * sn, cy + x * sn + y * cs, cz);
    }
    quad4(t_sheet, p[0], p[1], p[2], p[3], u0, v0, u1, v1, c, c, c, c);
}

static void fq(const Xf *t, int cell, float cx, float cy, float cz, float hw, float hh, float roll, PG_Color c)
{
    float u0 = (float)(cell & 3) * 0.25f, v0 = (float)(cell >> 2) * 0.25f;
    fq_uv(t, u0, v0, u0 + 0.25f, v0 + 0.25f, cx, cy, cz, hw, hh, roll, c);
}

static void draw_cards(const Fz *f, const Xf *t, float Rb, float Hc, int lod)
{
    float Rf = f->S * 0.5f;
    float rho = 0.80f * Rb;
    float L0 = (Rf - rho + 1.2f) * f->fur;
    float w0 = f->S * (f->boss ? 0.26f : 0.30f) * (0.55f + 0.45f * f->fur);
    int step = lod >= 1 ? 2 : 1;
    PG_Color root = mixc(mulc(f->col, 0.80f), C(70, 14, 90), 0.14f);
    PG_Color tip = fur_tip(f);
    for (int i = 0; i < f->ncard; i += step) {
        float dx = f->dir[i][0], dy = f->dir[i][1], dz = f->dir[i][2];
        float lf = 0.90f + 0.20f * rn(i, f->ch, 11);
        float L = L0 * lf;
        if (f->wob && dy < 0) L *= 1.0f - 0.25f * -dy;
        PG_V3 r0 = pg_v3(dx * rho, Hc + dy * rho, dz * rho);
        float ph = f->ph + (float)i * 1.7f;
        float sway = 0.14f * L * sinf(g_clock * 1.5f + ph) * (1.0f + (f->st == Z_UP ? 0.0f : 0.5f));
        float sway2 = 0.10f * L * cosf(g_clock * 1.15f + ph * 0.7f);
        float px, py, pz;                                              /* a perpendicular pair for the sway */
        if (fabsf(dz) < 0.9f) { px = dy; py = -dx; pz = 0; } else { px = 1; py = 0; pz = 0; }
        float pl = sqrtf(px * px + py * py + pz * pz) + 1e-4f; px /= pl; py /= pl; pz /= pl;
        float qx = dy * pz - dz * py, qy = dz * px - dx * pz, qz = dx * py - dy * px;
        PG_V3 r1 = pg_v3(r0.x + dx * L + px * sway + qx * sway2, r0.y + dy * L + py * sway + qy * sway2, r0.z + dz * L + pz * sway + qz * sway2 + f->sq * L * 0.55f);
        PG_V3 R = xf(t, r0.x, r0.y, r0.z), T = xf(t, r1.x, r1.y, r1.z);
        PG_V3 ax = pg_v3_sub(T, R);
        PG_V3 view = pg_v3(R.x - VIEW_EYE_X, R.y - VIEW_EYE_Y, R.z - VIEW_EYE_Z);
        PG_V3 side = pg_v3_cross(ax, view);
        float sl = pg_v3_len(side);
        if (sl < 1e-4f) continue;
        float wl = w0 * (0.9f + 0.2f * rn(i, f->ch, 13)) * 0.5f * t->sc;
        side = pg_v3_scale(side, wl / sl);
        float al = pg_v3_len(ax) + 1e-4f;
        float lit = 1.0f + 0.16f * clampf(ax.y / al, -1, 1) + (dz < -0.3f ? -0.10f : 0.0f);
        PG_Color cr = mulc(root, lit * (0.92f + 0.16f * rn(i, 3, 17))), ct = mulc(tip, lit * (0.94f + 0.12f * rn(i, 5, 19)));
        PG_V3 rl = pg_v3_sub(R, pg_v3_scale(side, 0.45f)), rr = pg_v3_add(R, pg_v3_scale(side, 0.45f));
        PG_V3 tr = pg_v3_add(T, side), tl = pg_v3_sub(T, side);
        if (i & 1) quad4(t_fur, rl, rr, tr, tl, 1, 0, 0, 1, cr, cr, ct, ct); else quad4(t_fur, rl, rr, tr, tl, 0, 0, 1, 1, cr, cr, ct, ct);
    }
}

static void draw_face(const Fz *f, const Xf *t, float Rb, float Hc, int lod)
{
    int ch = f->ch;
    float ex = 0.40f * Rb, ey = 0.22f * Rb;
    float sleepy = (f->sleepy && f->sleep_t > 0.4f) || f->blink > 0 || f->st == Z_FLAT || f->st == Z_FALL || f->st == Z_TUMBLE;
    PG_Color white = C(255, 255, 255);
#define ZSURF(x, y) (sqrtf(fmaxf(Rb * Rb - (x) * (x) - (y) * (y), 4.0f)) + 2.0f)
    float eh = (ch == CH_OWL || ch == CH_BAT || f->boss) ? 0.30f * Rb : 0.22f * Rb;
    int ecell = (ch == CH_OWL || ch == CH_BAT || ch == CH_MON) ? 1 : 0;
    if (f->wob) ey -= 0.10f * Rb;
    if (ch == CH_MON) {                                                /* one big eye, toothy mouth */
        float s = f->boss ? 0.40f * Rb : 0.34f * Rb;
        if (sleepy) fq(t, 6, 0, Hc + 0.20f * Rb, ZSURF(0, 0.2f * Rb), s * 1.1f, s * 0.9f, 0, white);
        else fq(t, 1, 0, Hc + 0.22f * Rb, ZSURF(0, 0.22f * Rb), s, s, 0, white);
        if (lod < 2) fq(t, 7, 0, Hc - 0.30f * Rb, ZSURF(0, -0.30f * Rb), 0.42f * Rb, 0.30f * Rb, 0, white);
    } else {
        for (int k = -1; k <= 1; k += 2) {
            float x = (float)k * ex, y = Hc + ey;
            if (sleepy) fq(t, 6, x, y, ZSURF(x, ey), eh * 1.05f, eh * 0.9f, 0, white);
            else fq(t, ecell, x, y, ZSURF(x, ey), eh, eh, 0, white);
        }
        if (ch == CH_OWL || ch == CH_CHICK) fq(t, 2, 0, Hc - 0.10f * Rb, ZSURF(0, -0.1f * Rb) + 1.0f, 0.20f * Rb, 0.18f * Rb, 0, white);
        else if (ch == CH_CAT || ch == CH_LION) {
            fq(t, 3, 0, Hc - 0.06f * Rb, ZSURF(0, -0.06f * Rb) + 0.6f, 0.17f * Rb, 0.13f * Rb, 0, ch == CH_LION ? C(120, 80, 90) : white);
            if (lod < 2) for (int k = -1; k <= 1; k += 2) for (int q = 0; q < 2; q++)
                fq(t, 9, (float)k * 0.66f * Rb, Hc - 0.10f * Rb - 0.14f * (float)q * Rb, ZSURF(0.5f * Rb, -0.1f * Rb) - 1.0f, -(float)k * 0.34f * Rb, 0.07f * Rb, (float)k * (0.2f - 0.35f * (float)q), white);
        } else if (ch == CH_BAT) {
            fq(t, 3, 0, Hc - 0.02f * Rb, ZSURF(0, -0.02f * Rb) + 0.6f, 0.13f * Rb, 0.10f * Rb, 0, C(90, 60, 100));
            if (lod < 2) fq(t, 11, 0, Hc - 0.22f * Rb, ZSURF(0, -0.22f * Rb), 0.20f * Rb, 0.14f * Rb, 0, white);
        }
        if ((ch == CH_CHICK || ch == CH_CAT) && lod < 2)
            for (int k = -1; k <= 1; k += 2) fq(t, 10, (float)k * 0.62f * Rb, Hc - 0.12f * Rb, ZSURF(0.62f * Rb, -0.12f * Rb) - 0.4f, 0.20f * Rb, 0.15f * Rb, 0, white);
    }
    /* ears, topknots, horns */
    PG_Color ear = mulc(f->col, 0.85f);
    float Rf = f->S * 0.5f;
    if (ch == CH_CAT || ch == CH_BAT || ch == CH_LION || ch == CH_OWL) {
        float eh2 = ch == CH_BAT ? 0.55f * Rf : ch == CH_OWL ? 0.34f * Rf : ch == CH_LION ? 0.26f * Rf : 0.38f * Rf;
        float ew = ch == CH_BAT ? 0.20f * Rf : 0.19f * Rf;
        float ang = ch == CH_BAT ? 0.28f : ch == CH_OWL ? 0.40f : 0.50f;
        float ry = Hc + (ch == CH_LION ? 0.74f : 0.82f) * Rf, rx = (ch == CH_LION ? 0.62f : 0.50f) * Rf;
        if (ch == CH_BAT) ear = mulc(f->col, 0.62f);
        for (int k = -1; k <= 1; k += 2)
            fq(t, 8, (float)k * rx + (float)k * eh2 * 0.5f * sinf(ang), ry + eh2 * 0.5f * cosf(ang) - 1.0f, 0.2f * Rb + 3.0f, ew, eh2 * 0.5f, -(float)k * ang, ear);
    } else if (ch == CH_MON) {
        PG_Color hc = f->boss ? C(255, 214, 120) : C(255, 236, 160);
        for (int k = -1; k <= 1; k += 2)
            fq(t, 8, (float)k * 0.46f * Rf, Hc + 0.92f * Rf, 0.2f * Rb + 3.0f, 0.12f * Rf, 0.20f * Rf, -(float)k * 0.35f, f->boss ? hc : mulc(hc, 0.9f));
    } else if (ch == CH_CHICK) {
        for (int k = -1; k <= 1; k++)
            fq(t, 8, (float)k * 0.10f * Rf, Hc + 1.02f * Rf, 0.5f * Rb, 0.05f * Rf, 0.15f * Rf, -(float)k * 0.35f, C(255, 232, 90));
    }
    if (f->boss) {                                                     /* the crown */
        fq_uv(t, 0.25f, 0.25f, 0.75f, 0.50f, 0, Hc + 1.02f * Rf, 0.8f * Rb, 0.30f * Rf, 0.15f * Rf, 0.0f, white);
    }
}

static void draw_fz(const Fz *f, int lod)
{
    if (f->st == Z_GONE || f->sc < 0.03f) return;
    if (f->pop && f->pu < 0.04f) return;
    float theta;
    Xf t = fz_xf(f, &theta);
    float Rb = fz_Rb(f), Hc = fz_Hc(f);
    /* base frame for meshes */
    PG_M4 base = pg_m4_mul(pg_m4_translate(t.hx, t.hy, t.hz - t.rb), pg_m4_mul(pg_m4_rot_x(-theta), pg_m4_translate(0, 0, t.rb)));
    float sx = 1.0f + 0.05f * f->sq, sy = 1.0f - 0.06f * f->sq;
    if (lod >= 2) {                                                    /* street: a soft disc for the body */
        PG_V3 c = xf(&t, 0, Hc, 0);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), c, Rb * 2.0f * t.sc, Rb * 2.0f * t.sc, 0, mulc(f->col, 0.9f), PG3D_UNLIT);
    } else {
        PG_Mesh *bm = f->wob ? g_egg : f->boss ? g_ball14 : f->tier == 2 ? g_ball8 : g_ball10;
        PG_M4 m = pg_m4_mul(base, pg_m4_mul(pg_m4_scale(t.sc, t.sc, t.sc), pg_m4_mul(pg_m4_translate(0, Hc, 0), pg_m4_scale(Rb * sx, Rb * sy, Rb * sx))));
        mw_mesh(bm, mw_tex(MW_TEX_FELT), &m, f->gold ? C(255, 214, 90) : mixc(f->col, C(255, 255, 255), 0.04f), 0);
        if (f->wob) {
            PG_M4 wm = pg_m4_mul(base, pg_m4_mul(pg_m4_scale(t.sc, t.sc, t.sc), pg_m4_mul(pg_m4_translate(0, Hc - 0.86f * Rb, 0), pg_m4_scale(Rb * 0.78f, Rb * 0.5f, Rb * 0.78f))));
            mw_mesh(g_weight, mw_tex(MW_TEX_RUBBER), &wm, mixc(f->col, C(255, 255, 255), 0.5f), 0);
        }
        if (f->boss) {
            for (int k = -1; k <= 1; k += 2) {
                PG_M4 hm = pg_m4_mul(base, pg_m4_mul(pg_m4_scale(t.sc, t.sc, t.sc), pg_m4_mul(pg_m4_translate((float)k * 0.34f * f->S, Hc + 0.78f * f->S * 0.5f + 0.5f * Rb, 0.1f * Rb), pg_m4_mul(pg_m4_rot_z(-(float)k * 0.55f), pg_m4_scale(1.6f, 1.6f, 1.6f)))));
                mw_mesh(g_horn, mw_tex(MW_TEX_PAINT), &hm, C(255, 206, 110), 0);
            }
        }
    }
    draw_cards(f, &t, Rb, Hc, lod >= 2 ? 1 : 0);
    if (lod >= 2) {
        float ex = 0.4f * Rb;
        for (int k = -1; k <= 1; k += 2) fq(&t, 0, (float)k * ex, Hc + 0.2f * Rb, Rb + 3.0f, 0.22f * Rb, 0.22f * Rb, 0, C(255, 255, 255));
    } else draw_face(f, &t, Rb, Hc, lod);
    if (f->gold && lod < 2) {                                          /* slow twinkles, never a flicker */
        PG_V3 c = xf(&t, 0, Hc, 0);
        for (int k = 0; k < 3; k++) {
            float ph = g_clock * 1.6f + (float)k * 2.1f + f->ph;
            float a = 0.35f + 0.65f * (0.5f + 0.5f * sinf(ph));
            PG_V3 sp = pg_v3(c.x + (k == 0 ? -0.9f : k == 1 ? 0.95f : 0.1f) * f->S * 0.5f, c.y + (k == 0 ? 0.8f : k == 1 ? 0.2f : -0.9f) * f->S * 0.5f, c.z + 16.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), sp, 9.0f * a + 4.0f, 9.0f * a + 4.0f, g_clock * 0.4f + (float)k, pg_rgba(255, 240, 170, (uint8_t)(230 * a)), PG3D_ADDITIVE);
        }
    }
}

static void draw_rack(bool active)
{
    float t = g_clock;
    /* the catch-cloth, swaying a little */
    if (active) {
        for (int i = 0; i < g_cloth->nv; i++) {
            PG_Vertex *v = &g_cloth->v[i];
            v->z = g_cloth_base_z[i] + 2.2f * sinf(t * 0.55f + v->x * 0.028f) * (1.0f - v->v * 0.0f) * (0.4f + 0.6f * v->v) + 1.0f * sinf(t * 0.9f + v->y * 0.04f);
        }
    }
    PG_M4 id = pg_m4_identity();
    mw_mesh(g_cloth, t_cloth, &id, C(220, 215, 235), PG3D_BG | PG3D_TWOSIDED);
    for (int i = NTIER - 1; i >= 0; i--) {
        PG_M4 m = pg_m4_translate(0, TIER_Y[i], TIER_Z[i]);
        mw_mesh(g_top, mw_tex(MW_TEX_WOOD_DARK), &m, C(180, 130, 130), PG3D_BG);
    }
    /* shadows under the standing ones */
    for (int i = 0; i < g_nf; i++) {
        const Fz *f = &g_f[i];
        if (f->st == Z_GONE) continue;
        float k = f->st == Z_UP || f->st == Z_RISE ? 1.0f : 0.6f;
        if (f->pop) k *= f->pu;
        if (f->st == Z_TUMBLE) k *= f->sc;
        if (k > 0.05f) mw_shadow(f->x0 + fz_slide(f), TIER_Y[f->tier] + 0.3f, TIER_Z[f->tier] + 2.0f, f->S * 0.50f * f->sc, 0.55f * k);
    }
    /* risers and rails */
    static const PG_Color tint[NTIER] = { { 255, 255, 255, 255 }, { 255, 240, 235, 255 }, { 255, 230, 225, 255 } };
    for (int i = 0; i < NTIER; i++) {
        PG_M4 m = pg_m4_translate(0, TIER_Y[i] - RISER_H * 0.5f + 4.0f, TIER_Z[i] + PLANK_HD);
        mw_mesh(g_fascia[i], t_fascia, &m, tint[i], 0);
        PG_M4 r = pg_m4_translate(0, TIER_Y[i] + 4.2f, TIER_Z[i] + PLANK_HD + 1.0f);
        mw_mesh(g_rail, mw_tex(MW_TEX_PAINT), &r, i == g_moving_tier ? C(120, 230, 150) : C(236, 178, 62), 0);
    }
}

static void draw_props(bool active)
{
    /* a crate with two slumped spares, left end of the bottom shelf */
    PG_V3 cp = pg_v3(-147.0f, TIER_Y[0] + 7.0f, -128.0f);
    PG_M4 m = pg_m4_translate(cp.x, cp.y, cp.z);
    mw_mesh(g_crate, mw_tex(MW_TEX_WOOD), &m, C(230, 190, 150), 0);
    mw_shadow(cp.x, TIER_Y[0] + 0.3f, cp.z, 16.0f, 0.5f);
    if (active) {
        for (int i = 0; i < 2; i++) {
            Fz *f = &g_spare[i];
            f->S = 20.0f; f->st = Z_FLAT; f->col = i ? PAL[3] : PAL[1]; f->ch = i ? CH_CHICK : CH_CAT; f->sc = 1.0f; f->fur = 1.0f; f->ph = (float)i * 2.0f;
            f->th = 0.55f + 0.5f * (float)i; f->x0 = cp.x + (i ? 5.0f : -5.0f); f->tier = 0;
            if (f->ncard == 0) card_dirs(f, 12);
            Xf t = fz_xf(f, NULL);
            t.hy = cp.y + 6.0f; t.hz = cp.z + (i ? 3.0f : -2.0f); t.hx = f->x0;
            float theta = f->th;
            PG_M4 base = pg_m4_mul(pg_m4_translate(t.hx, t.hy, t.hz - t.rb), pg_m4_mul(pg_m4_rot_x(-theta), pg_m4_translate(0, 0, t.rb)));
            float Rb = fz_Rb(f), Hc = fz_Hc(f);
            PG_M4 bm = pg_m4_mul(base, pg_m4_mul(pg_m4_translate(0, Hc, 0), pg_m4_scale(Rb, Rb, Rb)));
            mw_mesh(g_ball8, mw_tex(MW_TEX_FELT), &bm, f->col, 0);
            draw_cards(f, &t, Rb, Hc, 1);
            for (int k = -1; k <= 1; k += 2) fq(&t, 6, (float)k * 0.4f * Rb, Hc + 0.2f * Rb, Rb + 2.2f, 0.25f * Rb, 0.2f * Rb, 0, C(255, 255, 255));
        }
    }
    /* a stool with a bucket of spare balls, right end */
    PG_V3 sp = pg_v3(147.0f, TIER_Y[0], -128.0f);
    m = pg_m4_translate(sp.x, sp.y, sp.z);
    mw_mesh(g_stool, mw_tex(MW_TEX_WOOD), &m, C(230, 190, 150), 0);
    m = pg_m4_translate(sp.x, sp.y + 13.0f, sp.z);
    mw_mesh(g_bucket, mw_tex(MW_TEX_METAL), &m, C(220, 70, 70), 0);
    mw_shadow(sp.x, TIER_Y[0] + 0.3f, sp.z, 12.0f, 0.5f);
    static const PG_Color bc[3] = { { 236, 40, 52, 255 }, { 44, 106, 240, 255 }, { 255, 206, 30, 255 } };
    static const float bx[3] = { -3.4f, 3.6f, 0.2f }, bz[3] = { 1.0f, 0.4f, -3.2f }, by[3] = { 25.0f, 25.2f, 29.0f };
    int nb = active ? 3 : 2;
    for (int i = 0; i < nb; i++) {
        m = pg_m4_translate(sp.x + bx[i], sp.y + by[i], sp.z + bz[i]);
        mw_mesh(g_pball, mw_tex(MW_TEX_RUBBER), &m, bc[i], 0);
        if (active) mw_shine(pg_v3(sp.x + bx[i], sp.y + by[i] + 1.0f, sp.z + bz[i]), 4.6f, 0.6f);
    }
}

static void draw(bool active)
{
    draw_rack(active);
    draw_props(active);
    for (int i = 0; i < g_nf; i++) draw_fz(&g_f[i], active ? 0 : 2);
}

static void enter(void) {}

const MwBooth mw_booth_fuzzy = {
    "fuzzy",
    { { 226, 96, 30, 255 }, { 250, 236, 200, 255 }, { 86, 40, 96, 255 }, { 150, 52, 24, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 133, 92 }, { 0, 139, -380 }, 50 }
};

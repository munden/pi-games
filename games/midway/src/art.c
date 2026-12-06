/* art.c - textures, meshes, the booth shell and the dusk midway behind it.
 *
 * Everything here is procedural.  The booth shell (walls, floor, ceiling, counter, posts, awning, valance) is baked
 * ONCE per booth theme into a few small meshes with the warm bulb light painted into the vertex colours, so drawing
 * a booth costs a handful of pg3d_mesh calls.  Floors, walls and the counter go in PG3D_BG (painter order is the
 * submission order); posts, valance and rail are lit and depth sorted.
 */
#include "core.h"
#include <stdlib.h>
#include <string.h>

/* ================================================================= painting helpers */
static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rn(int x, int y, uint32_t s) { return (float)(hsh(x, y, s) & 0xFFFF) / 65535.0f; }
/* value noise whose lattice wraps horizontally after `wrap` cells, so lathe textures have no seam */
static float vn(float x, float y, int wrap, uint32_t s)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    int x0 = ((xi % wrap) + wrap) % wrap, x1 = (x0 + 1) % wrap;
    float a = rn(x0, yi, s), b = rn(x1, yi, s), c = rn(x0, yi + 1, s), d = rn(x1, yi + 1, s);
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline void putc3(PG_Image *im, int x, int y, float r, float g, float b)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    im->px[y * im->w + x] = PG_ARGB(255, (int)clampf(r, 0, 255), (int)clampf(g, 0, 255), (int)clampf(b, 0, 255));
}
static PG_Tex finish_tex(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }

/* ================================================================= textures */
static PG_Tex g_tex[MW_TEX_COUNT];
static PG_Tex t_sky, t_ground, t_arrow, t_ring, t_flat;

static PG_Tex paint_wood(bool dark)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    uint32_t s = dark ? 91u : 17u;
    const float L[3] = { dark ? 128.f : 226.f, dark ? 80.f : 164.f, dark ? 48.f : 100.f };
    const float D[3] = { dark ? 70.f : 160.f, dark ? 40.f : 100.f, dark ? 24.f : 54.f };
    for (int p = 0; p < 8; p++) {
        float bj = 0.80f + 0.30f * rn(p, 1, s);
        int jx = 12 + (int)(rn(p, 2, s) * 100.0f);
        bool knot = rn(p, 3, s) > 0.55f;
        float kx = 12.0f + rn(p, 4, s) * 104.0f;
        for (int ly = 0; ly < 16; ly++)
            for (int x = 0; x < 128; x++) {
                int y = p * 16 + ly;
                float g = 0.50f * vn((float)x / 16.0f, (float)y / 2.2f, 8, s + (uint32_t)p) + 0.30f * vn((float)x / 8.0f, (float)y / 1.1f, 16, s + 7u + (uint32_t)p) + 0.20f * rn(x, y, s);
                float sh = bj;
                if (knot) {
                    float dx = ((float)x - kx) / 5.0f, dy = ((float)ly - 8.0f) / 2.8f, d = sqrtf(dx * dx + dy * dy);
                    if (d < 2.2f) { g *= 0.55f + 0.45f * sstep(0.4f, 2.2f, d); sh *= 0.9f + 0.1f * sinf(d * 8.0f); }
                }
                if (ly == 0) sh *= 0.34f;
                else if (ly == 1) sh *= 1.20f;
                else if (ly >= 14) sh *= 0.84f;
                if (x == jx || x == jx + 1) sh *= 0.35f;
                else if (x == jx + 2) sh *= 1.15f;
                if (ly == 8 && (x == (jx + 6) % 128 || x == (jx + 7) % 128)) sh *= 0.45f;     /* nail heads */
                putc3(im, x, y, lerpf(D[0], L[0], g) * sh, lerpf(D[1], L[1], g) * sh, lerpf(D[2], L[2], g) * sh);
            }
    }
    return finish_tex(im);
}

static float weave(int x, int y)
{
    float th = (((x >> 1) + (y >> 1)) & 1) ? 1.0f : 0.90f;
    return th * (((x & 1) ? 0.96f : 1.0f) * ((y & 1) ? 0.97f : 1.0f));
}

static PG_Tex paint_canvas(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float k = weave(x, y) * (0.93f + 0.07f * vn((float)x / 5.0f, (float)y / 14.0f, 13, 5) + 0.04f * rn(x, y, 3));
            putc3(im, x, y, 244 * k, 237 * k, 220 * k);
        }
    return finish_tex(im);
}

static PG_Tex paint_stripes(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            bool st = (x / 8) & 1;
            float k = weave(x, y) * (0.95f + 0.05f * rn(x, y, 9));
            float edge = (x % 8 == 0 || x % 8 == 7) ? 0.94f : 1.0f;
            float c = st ? 206.f : 248.f;
            putc3(im, x, y, c * k * edge, (c - 4) * k * edge, (c - 12) * k * edge);
        }
    return finish_tex(im);
}

static PG_Tex paint_felt(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float k = 0.88f + 0.12f * rn(x, y, 21) + 0.07f * (vn((float)x / 2.5f, (float)y / 2.5f, 26, 23) - 0.5f);
            if (rn(x, y, 29) > 0.93f) k += 0.10f;
            putc3(im, x, y, 238 * k, 234 * k, 228 * k);
        }
    return finish_tex(im);
}

static PG_Tex paint_metal(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++) {
        float t = (float)y / 63.0f, r, g, b;
        if (t < 0.46f) { float k = sstep(0, 0.46f, t); r = lerpf(150, 232, k); g = lerpf(166, 232, k); b = lerpf(196, 238, k); }
        else { float k = sstep(0.46f, 0.7f, t); r = lerpf(238, 118, k); g = lerpf(230, 108, k); b = lerpf(222, 102, k); }
        float row = 0.96f + 0.08f * rn(0, y, 33);
        for (int x = 0; x < 64; x++) {
            float k = row * (0.97f + 0.05f * vn((float)x / 9.0f, (float)y / 1.3f, 7, 35));
            putc3(im, x, y, r * k, g * k, b * k);
        }
    }
    return finish_tex(im);
}

static PG_Tex paint_glass(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = (float)y / 63.0f;
            float s1 = expf(-powf(((float)x - 26.0f) / 3.0f, 2.0f)) * sstep(0.04f, 0.2f, v) * (1.0f - sstep(0.8f, 0.95f, v));
            float s2 = expf(-powf(((float)x - 42.0f) / 1.4f, 2.0f)) * 0.55f * sstep(0.1f, 0.3f, v) * (1.0f - sstep(0.6f, 0.85f, v));
            float rim = 0.84f + 0.16f * sinf(((float)x / 64.0f) * PG_TAU * 1.0f + 0.9f);
            float base = (v > 0.88f ? 0.80f : 1.0f) * rim;
            float k = base + (s1 + s2) * 0.75f;
            putc3(im, x, y, 226 * k + 30 * s1, 242 * k + 20 * s1, 236 * k + 22 * s1);
        }
    return finish_tex(im);
}

static PG_Tex paint_rubber(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = (float)y / 63.0f;
            float band = expf(-powf((v - 0.30f) / 0.07f, 2.0f));
            float low = 1.0f - 0.18f * sstep(0.55f, 0.95f, v);
            float k = (0.90f + 0.10f * (1 - fabsf(((float)x / 64.0f) - 0.5f) * 0.4f)) * low;
            float n = 0.985f + 0.03f * rn(x, y, 41);
            putc3(im, x, y, (236 * k + 30 * band) * n, (236 * k + 30 * band) * n, (236 * k + 30 * band) * n);
        }
    return finish_tex(im);
}

static PG_Tex paint_straw(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = vn((float)x * 0.9f + (float)y * 0.22f, (float)y * 0.07f, 58, 43) * 0.6f + rn(x, y / 3, 47) * 0.4f;
            putc3(im, x, y, lerpf(120, 244, n), lerpf(86, 212, n), lerpf(34, 118, n));
        }
    return finish_tex(im);
}

static PG_Tex paint_rope(void)
{
    PG_Image *im = pg_img_new(32, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 32; x++) {
            float ph = ((float)x / 32.0f) * PG_TAU * 3.0f + (float)y * 0.5f;
            float v = 0.5f + 0.5f * sinf(ph);
            float n = 0.92f + 0.08f * rn(x, y, 51);
            putc3(im, x, y, lerpf(104, 222, v) * n, lerpf(74, 184, v) * n, lerpf(42, 126, v) * n);
        }
    return finish_tex(im);
}

static PG_Tex paint_stars(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_RGB24(0xADADBC));
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float k = 0.96f + 0.06f * rn(x, y, 61) - 0.10f * (fabsf((float)x - 32) + fabsf((float)y - 32)) / 64.0f;
            putc3(im, x, y, 176 * k, 176 * k, 192 * k);
        }
    pg_img_star(im, 17, 19, 11, 4.6f, 5, 0.0f, PG_RGB24(0xFFFFFF));
    pg_img_star(im, 47, 14, 7, 3.0f, 5, 0.4f, PG_RGB24(0xFFFFFF));
    pg_img_star(im, 33, 46, 12, 5.0f, 5, 0.2f, PG_RGB24(0xFFFFFF));
    pg_img_star(im, 8, 52, 5, 2.2f, 5, 0.1f, PG_RGB24(0xF4F4FF));
    pg_img_star(im, 56, 40, 6, 2.6f, 5, 0.3f, PG_RGB24(0xF4F4FF));
    pg_img_disc(im, 36, 8, 1.4f, PG_RGB24(0xFFFFFF)); pg_img_disc(im, 4, 30, 1.2f, PG_RGB24(0xFFFFFF)); pg_img_disc(im, 58, 58, 1.4f, PG_RGB24(0xFFFFFF));
    pg_img_frame(im, 0, 0, 64, 64, 1, PG_RGB24(0x7C7C98));
    return finish_tex(im);
}

static PG_Tex paint_paint(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 64.0f, v = (float)y / 63.0f;
            float sheen = expf(-powf((u - 0.40f) / 0.07f, 2.0f)) * 0.07f;
            float k = 0.96f + sheen + 0.02f * rn(x, y, 71) - 0.06f * sstep(0.85f, 1.0f, v);
            putc3(im, x, y, 250 * k, 247 * k, 242 * k);
        }
    for (int i = 0; i < 14; i++) {                              /* chips and scuffs */
        int x = (int)(rn(i, 0, 73) * 62), y = (int)(rn(i, 1, 73) * 62);
        float k = 0.80f + 0.1f * rn(i, 2, 73);
        putc3(im, x, y, 250 * k, 244 * k, 232 * k); putc3(im, x + 1, y, 244 * k, 238 * k, 226 * k);
    }
    return finish_tex(im);
}

static bool in_tri(float px, float py, float ax, float ay, float bx, float by, float cx, float cy, float inset)
{
    float ex[3] = { bx - ax, cx - bx, ax - cx }, ey[3] = { by - ay, cy - by, ay - cy };
    float qx[3] = { ax, bx, cx }, qy[3] = { ay, by, cy };
    float gx = (ax + bx + cx) / 3, gy = (ay + by + cy) / 3;
    for (int i = 0; i < 3; i++) {
        float len = sqrtf(ex[i] * ex[i] + ey[i] * ey[i]);
        float d = (ex[i] * (py - qy[i]) - ey[i] * (px - qx[i])) / len;
        float dg = (ex[i] * (gy - qy[i]) - ey[i] * (gx - qx[i])) / len;
        if (dg < 0) d = -d;
        if (d < inset) return false;
    }
    return true;
}

/* the arrow sign face: painted wooden board, red rim, cream line, gold field, chevrons.  u = along the arrow. */
static PG_Tex paint_arrow(void)
{
    PG_Image *im = pg_img_new(128, 64, 0xFF000000u);
    const float hb = 74.7f;                                  /* head base in px */
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float inset = -1;
            for (float t = 0; t <= 8.5f; t += 1.0f) {
                bool in = (px >= t && px <= hb + 24 && py >= 16 + t && py <= 48 - t) || in_tri(px, py, hb, 0, 128, 32, hb, 64, t);
                if (in) inset = t;
            }
            float g = 0.5f + 0.5f * vn((float)x / 12.0f, (float)y / 1.6f, 11, 81);
            float r, gg, b;
            if (inset < 0) { r = 70; gg = 40; b = 24; }                                        /* off the board */
            else if (inset < 3.0f) { r = 168 + 16 * g; gg = 28; b = 26; }                      /* red rim */
            else if (inset < 4.5f) { r = 248; gg = 238; b = 214; }                             /* cream line */
            else { r = 250 - 18 * g; gg = 196 - 26 * g; b = 70 - 20 * g; }                     /* gold field with grain */
            putc3(im, x, y, r, gg, b);
        }
    for (int i = 0; i < 3; i++) {
        float x0 = 14.0f + 17.0f * (float)i;
        pg_img_line(im, x0, 21, x0 + 11, 32, 4.2f, PG_RGB24(0xB01E1C));
        pg_img_line(im, x0 + 11, 32, x0, 43, 4.2f, PG_RGB24(0xB01E1C));
    }
    pg_img_line(im, hb + 6, 32, hb + 22, 32, 2.2f, PG_RGB24(0xFFF2CC));
    return finish_tex(im);
}

/* sky: v runs from +46 degrees elevation (0) to -14 degrees (1); a deep golden-hour gradient, never black */
#define SKY_TOP_DEG   46.0f
#define SKY_BOT_DEG  (-14.0f)
static PG_Tex paint_sky(void)
{
    PG_Image *im = pg_img_new(16, 128, 0xFF000000u);
    static const struct { float deg, r, g, b; } st[] = {
        { 46, 24, 18, 82 }, { 30, 52, 30, 112 }, { 20, 96, 40, 128 }, { 13, 170, 56, 120 }, { 7, 236, 96, 82 },
        { 3, 255, 150, 70 }, { 0, 255, 182, 92 }, { -4, 248, 156, 88 }, { -14, 240, 140, 90 } };
    for (int y = 0; y < 128; y++) {
        float deg = SKY_TOP_DEG + (SKY_BOT_DEG - SKY_TOP_DEG) * (float)y / 127.0f;
        float r = st[0].r, g = st[0].g, b = st[0].b;
        for (int i = 0; i < 8; i++)
            if (deg <= st[i].deg && deg >= st[i + 1].deg) {
                float k = (st[i].deg - deg) / (st[i].deg - st[i + 1].deg); k = k * k * (3 - 2 * k);
                r = lerpf(st[i].r, st[i + 1].r, k); g = lerpf(st[i].g, st[i + 1].g, k); b = lerpf(st[i].b, st[i + 1].b, k);
            }
        for (int x = 0; x < 16; x++) putc3(im, x, y, r, g, b);
    }
    return finish_tex(im);
}

static PG_Tex paint_ground(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = 0.55f * vn((float)x / 8.0f, (float)y / 8.0f, 8, 91) + 0.30f * vn((float)x / 3.0f, (float)y / 3.0f, 21, 93) + 0.15f * rn(x, y, 95);
            float r = lerpf(92, 168, n), g = lerpf(62, 118, n), b = lerpf(52, 92, n);
            if (rn(x, y, 97) > 0.985f) { r = 236; g = 200; b = 140; }                     /* sawdust fleck */
            if (rn(x, y, 99) > 0.992f) { r = 60; g = 40; b = 36; }                        /* pebble shadow */
            putc3(im, x, y, r, g, b);
        }
    return finish_tex(im);
}

static PG_Tex paint_ring(void)
{
    PG_Image *im = pg_img_new(64, 64, 0x00FFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float d = sqrtf(((float)x - 31.5f) * ((float)x - 31.5f) + ((float)y - 31.5f) * ((float)y - 31.5f));
            float a = expf(-powf((d - 25.0f) / 3.2f, 2.0f)) + 0.25f * expf(-powf((d - 18.0f) / 7.0f, 2.0f));
            im->px[y * 64 + x] = PG_ARGB((int)clampf(a * 255.0f, 0, 255), 255, 255, 255);
        }
    PG_Tex t = pg3d_texture(im); pg_img_free(im); return t;
}

PG_Tex mw_tex(int which) { return g_tex[which >= 0 && which < MW_TEX_COUNT ? which : 0]; }
PG_Tex mwi_tex_ring(void) { return t_ring; }
PG_Tex mwi_tex_flat(void) { return t_flat; }

/* ================================================================= mesh builder */
void mwi_mb_begin(MwiMB *b, PG_Vertex *vbuf, int capv, uint16_t *ibuf, int capi)
{
    b->v = vbuf; b->i = ibuf; b->nv = b->ni = 0; b->capv = capv; b->capi = capi;
}
int mwi_mb_vert(MwiMB *b, PG_V3 p, PG_V3 n, float u, float v, PG_Color c)
{
    if (b->nv >= b->capv) pg_fatal("midway: mesh scratch (vertices) full");
    PG_Vertex *o = &b->v[b->nv];
    o->x = p.x; o->y = p.y; o->z = p.z; o->nx = n.x; o->ny = n.y; o->nz = n.z; o->u = u; o->v = v; o->c = c;
    return b->nv++;
}
void mwi_mb_tri(MwiMB *b, int a, int c, int d)
{
    if (b->ni + 3 > b->capi) pg_fatal("midway: mesh scratch (indices) full");
    const PG_Vertex *A = &b->v[a], *C = &b->v[c], *D = &b->v[d];
    PG_V3 g = pg_v3_cross(pg_v3(C->x - A->x, C->y - A->y, C->z - A->z), pg_v3(D->x - A->x, D->y - A->y, D->z - A->z));
    if (pg_v3_dot(g, g) < 1e-12f) return;
    PG_V3 n = pg_v3(A->nx + C->nx + D->nx, A->ny + C->ny + D->ny, A->nz + C->nz + D->nz);
    if (pg_v3_dot(g, n) < 0) { int t = c; c = d; d = t; }
    b->i[b->ni++] = (uint16_t)a; b->i[b->ni++] = (uint16_t)c; b->i[b->ni++] = (uint16_t)d;
}
PG_Mesh *mwi_mb_finish(MwiMB *b) { return pg_mesh_build(b->v, b->nv, b->i, b->ni); }

static PG_Vertex g_sv[8000];
static uint16_t  g_si[24000];

/* ================================================================= lathe and ball */
PG_Mesh *mw_mesh_lathe(const float *prof, int n, int segs, bool cap_bottom, bool cap_top)
{
    if (n < 2) n = 2;
    if (segs < 3) segs = 3;
    int caps = (cap_bottom ? 1 : 0) + (cap_top ? 1 : 0);
    PG_Mesh *m = pg_mesh_new(n * (segs + 1) + caps * (segs + 2), (n - 1) * segs * 6 + caps * segs * 3);
    float acc[64], total = 0;
    if (n > 64) n = 64;
    acc[0] = 0;
    for (int k = 1; k < n; k++) {
        float dr = prof[k * 2] - prof[(k - 1) * 2], dy = prof[k * 2 + 1] - prof[(k - 1) * 2 + 1];
        total += sqrtf(dr * dr + dy * dy); acc[k] = total;
    }
    if (total < 1e-6f) total = 1;
    MwiMB b = { m->v, m->idx, 0, 0, m->nv, m->ni };
    for (int k = 0; k < n; k++) {
        int k0 = k > 0 ? k - 1 : 0, k1 = k < n - 1 ? k + 1 : n - 1;
        float dr = prof[k1 * 2] - prof[k0 * 2], dy = prof[k1 * 2 + 1] - prof[k0 * 2 + 1];
        float nr = dy, ny = -dr, l = sqrtf(nr * nr + ny * ny);
        if (l < 1e-6f) { nr = 1; ny = 0; l = 1; }
        nr /= l; ny /= l;
        for (int i = 0; i <= segs; i++) {
            float ph = -PG_PI + PG_TAU * (float)i / (float)segs, s = sinf(ph), c = cosf(ph);
            mwi_mb_vert(&b, pg_v3(prof[k * 2] * s, prof[k * 2 + 1], prof[k * 2] * c), pg_v3(nr * s, ny, nr * c), (float)i / (float)segs, acc[k] / total, pg_rgb(255, 255, 255));
        }
    }
    for (int k = 0; k + 1 < n; k++)
        for (int i = 0; i < segs; i++) {
            int a = k * (segs + 1) + i, bb = a + 1, c = a + segs + 1, d = c + 1;
            mwi_mb_tri(&b, a, bb, d); mwi_mb_tri(&b, a, d, c);
        }
    for (int cap = 0; cap < 2; cap++) {
        if (cap == 0 && !cap_bottom) continue;
        if (cap == 1 && !cap_top) continue;
        int k = cap == 0 ? 0 : n - 1;
        float y = prof[k * 2 + 1], r = prof[k * 2];
        PG_V3 nn = pg_v3(0, cap == 0 ? -1.0f : 1.0f, 0);
        int center = mwi_mb_vert(&b, pg_v3(0, y, 0), nn, 0.5f, 0.5f, pg_rgb(255, 255, 255)), first = b.nv;
        for (int i = 0; i <= segs; i++) {
            float ph = -PG_PI + PG_TAU * (float)i / (float)segs;
            mwi_mb_vert(&b, pg_v3(r * sinf(ph), y, r * cosf(ph)), nn, 0.5f + 0.5f * sinf(ph), 0.5f + 0.5f * cosf(ph), pg_rgb(255, 255, 255));
        }
        for (int i = 0; i < segs; i++) mwi_mb_tri(&b, center, first + i, first + i + 1);
    }
    m->nv = b.nv; m->ni = b.ni;
    return m;
}

static PG_Mesh *g_ball, *g_ball_lo;
PG_Mesh *mw_ball_mesh(void) { return g_ball; }
PG_Mesh *mwi_ball_lo(void) { return g_ball_lo; }

/* ================================================================= drawing wrappers */
static float g_off;
static PG_V3 g_eye_w;
void  mwi_set_offset(float x) { g_off = x; }
float mwi_offset(void) { return g_off; }
void  mwi_set_eye(PG_V3 e) { g_eye_w = e; }
PG_V3 mwi_eye_booth(void) { return pg_v3(g_eye_w.x - g_off, g_eye_w.y, g_eye_w.z); }
PG_V3 mw_to_world(PG_V3 p) { p.x += g_off; return p; }

void mw_mesh(const PG_Mesh *m, PG_Tex tex, const PG_M4 *model, PG_Color tint, unsigned flags)
{
    PG_M4 t = *model;
    t.m[12] += g_off;                                          /* translate(off) * model */
    pg3d_mesh(m, tex, &t, tint, flags);
}
void mw_sprite(PG_Tex tex, PG_V3 pos, float w, float h, float roll, PG_Color tint, unsigned flags)
{ pos.x += g_off; pg3d_sprite(tex, pos, w, h, roll, tint, flags); }
void mw_shadow(float x, float floor_y, float z, float radius, float alpha) { pg3d_blob_shadow(x + g_off, floor_y, z, radius, alpha); }
void mw_shine(PG_V3 c, float radius, float strength) { c.x += g_off; pg3d_shine(c, radius, strength); }
void mw_tri(PG_Tex tex, const PG_Vertex *a, const PG_Vertex *b, const PG_Vertex *c, unsigned flags)
{
    PG_Vertex v[3] = { *a, *b, *c };
    for (int i = 0; i < 3; i++) v[i].x += g_off;
    pg3d_tri(tex, &v[0], &v[1], &v[2], flags);
}

/* ================================================================= the baked booth light */
/* A warm row of bulbs under the valance, a cool dusk fill from the street.  Evaluated per vertex at build time. */
static void bake(PG_V3 p, PG_V3 n, float *o)
{
    float r = 0.26f, g = 0.22f, b = 0.34f;                                         /* violet ambient */
    for (int i = 0; i < 5; i++) {
        PG_V3 l = pg_v3_sub(pg_v3(-132.0f + 66.0f * (float)i, 222, 20), p);
        float d2 = pg_v3_dot(l, l) + 3600.0f, dl = sqrtf(d2);
        float nd = (n.x * l.x + n.y * l.y + n.z * l.z) / dl;
        float wrap = 0.30f + 0.70f * (nd > 0 ? nd : 0);
        float k = 24000.0f / d2 * wrap;
        r += 1.00f * k; g += 0.70f * k; b += 0.38f * k;
    }
    PG_V3 fl = pg_v3_norm(pg_v3(0, 0.25f, 1.0f));
    float fd = pg_v3_dot(n, fl); fd = fd > 0 ? fd : 0;
    float fall = clampf(1.0f - (20.0f - p.z) / 900.0f, 0.3f, 1.0f);
    r += 0.34f * fd * fall; g += 0.24f * fd * fall; b += 0.22f * fd * fall;
    float down = n.y < -0.5f ? 0.12f : 0.0f;                                        /* ceilings catch the glow */
    r += down * 1.5f; g += down; b += down * 0.5f;
    o[0] = r * 0.92f; o[1] = g * 0.92f; o[2] = b * 0.92f;
}

static PG_Color baked_col(PG_Color c, PG_V3 p, PG_V3 n)
{
    float l[3]; bake(p, n, l);
    return pg_rgb((uint8_t)clampf((float)c.r * l[0], 0, 255), (uint8_t)clampf((float)c.g * l[1], 0, 255), (uint8_t)clampf((float)c.b * l[2], 0, 255));
}

/* a grid of cells that each carry the whole texture (u 0..1), subdivided su x sv, with the bulb light baked in */
static void add_grid(MwiMB *mb, PG_V3 o, PG_V3 U, PG_V3 V, int ncu, int ncv, int su, int sv, PG_V3 n, PG_Color ca, PG_Color cb, bool alt, float v0, float v1, bool swap)
{
    for (int cj = 0; cj < ncv; cj++)
        for (int ci = 0; ci < ncu; ci++) {
            PG_Color col = (alt && ((ci + cj) & 1)) ? cb : ca;
            int base = mb->nv;
            for (int j = 0; j <= sv; j++)
                for (int i = 0; i <= su; i++) {
                    float fu = ((float)ci + (float)i / (float)su) / (float)ncu, fv = ((float)cj + (float)j / (float)sv) / (float)ncv;
                    PG_V3 p = pg_v3_add(o, pg_v3_add(pg_v3_scale(U, fu), pg_v3_scale(V, fv)));
                    float tu = (float)i / (float)su, tv = v1 - (v1 - v0) * (float)j / (float)sv;
                    mwi_mb_vert(mb, p, n, swap ? tv : tu, swap ? tu : tv, baked_col(col, p, n));
                }
            for (int j = 0; j < sv; j++)
                for (int i = 0; i < su; i++) {
                    int a = base + j * (su + 1) + i, b = a + 1, c = a + su + 1, d = c + 1;
                    mwi_mb_tri(mb, a, b, d); mwi_mb_tri(mb, a, d, c);
                }
        }
}

/* ================================================================= per-booth baked shell */
typedef struct { PG_Mesh *m; int tex; unsigned flags; PG_Color tint; } Piece;
typedef struct {
    bool built;
    MwTheme th;
    Piece bg[28]; int nbg;
    Piece fg[6];  int nfg;
    Piece cf[10]; int ncf;          /* the counter front: depth sorted so that things behind it are hidden */
} BoothArt;
static BoothArt g_ba[MWI_MAX_BOOTHS];

#define Z_FRONT   14.0f          /* the valance plane */
#define POST_X   172.0f
#define VAL_TOP  262.0f

static void add_piece(Piece *arr, int *n, MwiMB *mb, int tex, unsigned flags, PG_Color tint)
{
    if (mb->ni == 0) return;
    arr[*n].m = mwi_mb_finish(mb); arr[*n].tex = tex; arr[*n].flags = flags; arr[*n].tint = tint; (*n)++;
    mb->nv = mb->ni = 0;
}

static PG_Color gold_c(void) { return pg_rgb(236, 178, 62); }

static void build_walls(BoothArt *a, MwiMB *mb)
{
    const MwTheme *th = &a->th;
    const unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    PG_Color W = pg_rgb(255, 255, 255);
    /* three walls: 0 back, 1 left, 2 right.  Each: wainscot, striped canvas, star frieze, two mouldings */
    for (int w = 0; w < 3; w++) {
        PG_V3 o, U, n;
        int ncu;
        if (w == 0) { o = pg_v3(-MW_HALF_W, 0, MW_BACK_Z); U = pg_v3(2 * MW_HALF_W, 0, 0); n = pg_v3(0, 0, 1); ncu = 4; }
        else if (w == 1) { o = pg_v3(-MW_HALF_W, 0, 0); U = pg_v3(0, 0, MW_BACK_Z); n = pg_v3(1, 0, 0); ncu = 5; }
        else { o = pg_v3(MW_HALF_W, 0, MW_BACK_Z); U = pg_v3(0, 0, -MW_BACK_Z); n = pg_v3(-1, 0, 0); ncu = 5; }
        PG_V3 Y0 = pg_v3(0, 64, 0), Y1 = pg_v3(0, 142, 0), Y2 = pg_v3(0, 56, 0);
        add_grid(mb, o, U, Y0, ncu, 1, 2, 1, n, W, W, false, 0, 1, false);
        add_piece(a->bg, &a->nbg, mb, MW_TEX_WOOD_DARK, fl, pg_rgb(210, 190, 190));
        add_grid(mb, pg_v3_add(o, Y0), U, Y1, ncu, 2, 2, 2, n, th->wall, th->wall, false, 0, 1, false);
        add_piece(a->bg, &a->nbg, mb, MW_TEX_STRIPES, fl, W);
        add_grid(mb, pg_v3_add(o, pg_v3(0, 206, 0)), U, Y2, ncu, 1, 2, 1, n, th->trim, th->trim, false, 0, 1, false);
        add_piece(a->bg, &a->nbg, mb, MW_TEX_STARS, fl, W);
        /* gold mouldings between the bands */
        add_grid(mb, pg_v3_add(o, pg_v3(0, 62, 0)), U, pg_v3(0, 5, 0), ncu, 1, 1, 1, n, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
        add_grid(mb, pg_v3_add(o, pg_v3(0, 203, 0)), U, pg_v3(0, 5, 0), ncu, 1, 1, 1, n, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
        add_piece(a->bg, &a->nbg, mb, MW_TEX_PAINT, fl, W);
        /* a deep panel, mid-dark so that bright targets pop in front of it, framed in gold with a thin colour inlay */
        {
            float u0 = w == 0 ? 0.075f : 0.10f, u1 = 1.0f - u0;
            PG_V3 po = pg_v3_add(o, pg_v3_scale(U, u0)), PU = pg_v3_scale(U, u1 - u0);
            float y0 = 74.0f, y1 = 194.0f, fw = 4.0f;
            PG_V3 up = pg_v3(0, 1, 0);
            PG_Color dk = pg_rgb((uint8_t)(th->wall.r * 0.46f), (uint8_t)(th->wall.g * 0.46f), (uint8_t)(th->wall.b * 0.52f));
            add_grid(mb, pg_v3_add(po, pg_v3_scale(up, y0)), PU, pg_v3(0, y1 - y0, 0), ncu, 2, 2, 2, n, dk, dk, false, 0, 1, false);
            add_piece(a->bg, &a->nbg, mb, MW_TEX_STRIPES, fl, W);
            PG_V3 po1 = pg_v3_add(po, pg_v3_scale(up, y0 - fw)), PU1 = PU;
            float L = pg_v3_len(PU);
            PG_V3 side = pg_v3_scale(PU, fw / L);
            add_grid(mb, po1, PU1, pg_v3(0, fw, 0), ncu, 1, 1, 1, n, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
            add_grid(mb, pg_v3_add(po, pg_v3_scale(up, y1)), PU1, pg_v3(0, fw, 0), ncu, 1, 1, 1, n, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
            add_grid(mb, pg_v3_add(po1, pg_v3_scale(side, -1.0f)), side, pg_v3(0, y1 - y0 + 2 * fw, 0), 1, 1, 1, 1, n, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
            add_grid(mb, pg_v3_add(pg_v3_add(po1, PU1), pg_v3(0, 0, 0)), side, pg_v3(0, y1 - y0 + 2 * fw, 0), 1, 1, 1, 1, n, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
            /* inlay: a thin cream line inside the frame */
            PG_Color inl = th->awning_b;
            PG_V3 pi0 = pg_v3_add(po, pg_v3_add(pg_v3_scale(side, 1.2f), pg_v3_scale(up, y0 + 4.0f)));
            PG_V3 piU = pg_v3_sub(PU, pg_v3_scale(side, 2.4f));
            add_grid(mb, pi0, piU, pg_v3(0, 1.6f, 0), ncu, 1, 1, 1, n, inl, inl, false, 0.2f, 0.4f, false);
            add_grid(mb, pg_v3_add(pi0, pg_v3(0, y1 - y0 - 5.6f, 0)), piU, pg_v3(0, 1.6f, 0), ncu, 1, 1, 1, n, inl, inl, false, 0.2f, 0.4f, false);
            add_piece(a->bg, &a->nbg, mb, MW_TEX_PAINT, fl, W);
        }
    }
    /* plank floor behind the counter, planks run across the booth */
    add_grid(mb, pg_v3(-MW_HALF_W, 0, -MW_COUNTER_D), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, 0, MW_BACK_Z + MW_COUNTER_D), 4, 4, 1, 2, pg_v3(0, 1, 0), W, W, false, 0, 1, false);
    add_piece(a->bg, &a->nbg, mb, MW_TEX_WOOD, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG, pg_rgb(230, 215, 205));
}

static void build_ceiling(BoothArt *a, MwiMB *mb)
{
    const MwTheme *th = &a->th;
    const unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    /* underside of the canvas roof: 8 stripes running front to back, 5 segments deep */
    const int ns = 8, nz = 5;
    PG_V3 n = pg_v3(0, -1, 0);
    float zf = Z_FRONT, zb = MW_BACK_Z;
    for (int s = 0; s < ns; s++) {
        PG_Color col = (s & 1) ? th->awning_b : th->awning_a;
        float x0 = -MW_HALF_W + 2 * MW_HALF_W * (float)s / (float)ns, x1 = -MW_HALF_W + 2 * MW_HALF_W * (float)(s + 1) / (float)ns;
        for (int k = 0; k < nz; k++) {
            float za = zf + (zb - zf) * (float)k / (float)nz, zbb = zf + (zb - zf) * (float)(k + 1) / (float)nz;
            PG_V3 p[4] = { pg_v3(x0, MW_CEIL_Y, za), pg_v3(x1, MW_CEIL_Y, za), pg_v3(x1, MW_CEIL_Y, zbb), pg_v3(x0, MW_CEIL_Y, zbb) };
            int id[4];
            for (int i = 0; i < 4; i++) id[i] = mwi_mb_vert(mb, p[i], n, (i == 1 || i == 2) ? 1.0f : 0.0f, (i >= 2) ? 1.0f : 0.0f, baked_col(col, p[i], n));
            mwi_mb_tri(mb, id[0], id[1], id[2]); mwi_mb_tri(mb, id[0], id[2], id[3]);
        }
    }
    add_piece(a->bg, &a->nbg, mb, MW_TEX_CANVAS, fl, pg_rgb(255, 255, 255));
    /* the sloping canopy seen above the valance: flares out toward the back, stripes radiate */
    const int rs = 8, rz = 3;
    PG_V3 rn_ = pg_v3_norm(pg_v3(0, 1, 0.97f));
    for (int s = 0; s < rs; s++) {
        PG_Color col = (s & 1) ? th->awning_b : th->awning_a;
        for (int k = 0; k < rz; k++) {
            float tA = (float)k / (float)rz, tB = (float)(k + 1) / (float)rz;
            float zA = Z_FRONT + (-130.0f - Z_FRONT) * tA, zB = Z_FRONT + (-130.0f - Z_FRONT) * tB;
            float yA = VAL_TOP + 140.0f * tA, yB = VAL_TOP + 140.0f * tB;
            float hwA = lerpf(186, 340, tA), hwB = lerpf(186, 340, tB);
            float fa = -1.0f + 2.0f * (float)s / (float)rs, fb = -1.0f + 2.0f * (float)(s + 1) / (float)rs;
            PG_V3 p[4] = { pg_v3(hwA * fa, yA, zA), pg_v3(hwA * fb, yA, zA), pg_v3(hwB * fb, yB, zB), pg_v3(hwB * fa, yB, zB) };
            int id[4];
            for (int i = 0; i < 4; i++) {
                float l[3]; l[0] = 0.78f; l[1] = 0.58f - 0.12f * tB; l[2] = 0.60f;
                PG_Color c = pg_rgb((uint8_t)(col.r * l[0]), (uint8_t)(col.g * l[1]), (uint8_t)(col.b * l[2]));
                id[i] = mwi_mb_vert(mb, p[i], rn_, (i == 1 || i == 2) ? 1.0f : 0.0f, (i >= 2) ? 0.0f : 1.0f, c);
            }
            mwi_mb_tri(mb, id[0], id[1], id[2]); mwi_mb_tri(mb, id[0], id[2], id[3]);
        }
    }
    add_piece(a->bg, &a->nbg, mb, MW_TEX_CANVAS, fl, pg_rgb(255, 255, 255));
}

static void build_counter(BoothArt *a, MwiMB *mb)
{
    const MwTheme *th = &a->th;
    const unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_NOFOG;
    const unsigned fs = PG3D_UNLIT | PG3D_NOFOG;                       /* sorted: drawn after anything that stands behind the counter */
    PG_Color W = pg_rgb(255, 255, 255);
    PG_V3 up = pg_v3(0, 1, 0), fr = pg_v3(0, 0, 1);
    /* plank top (behind everything that stands on it) */
    add_grid(mb, pg_v3(-MW_HALF_W, MW_COUNTER_Y, -MW_COUNTER_D), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, 0, MW_COUNTER_D + 2.5f), 4, 1, 2, 2, up, W, W, false, 0, 1, false);
    add_piece(a->bg, &a->nbg, mb, MW_TEX_WOOD, fl, pg_rgb(255, 238, 220));
    /* chamfered nosing */
    add_grid(mb, pg_v3(-MW_HALF_W, MW_COUNTER_Y, 2.5f), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, -2, 3.0f), 4, 1, 1, 1, pg_v3_norm(pg_v3(0, 1, 1)), W, W, false, 0.0f, 0.125f, false);
    add_grid(mb, pg_v3(-MW_HALF_W, MW_COUNTER_Y - 2, 5.5f), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, -6, 0), 4, 1, 1, 1, fr, W, W, false, 0.125f, 0.2f, false);
    add_piece(a->cf, &a->ncf, mb, MW_TEX_WOOD, fs, pg_rgb(236, 210, 190));
    /* striped skirt in the awning colours, framed by a gold moulding and a dark plinth */
    add_grid(mb, pg_v3(-MW_HALF_W, 12, 0), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, 64, 0), 10, 1, 1, 3, fr, th->awning_a, th->awning_b, true, 0, 1, false);
    add_piece(a->cf, &a->ncf, mb, MW_TEX_CANVAS, fs, W);
    add_grid(mb, pg_v3(-MW_HALF_W, 76, 0), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, 4, 0), 4, 1, 1, 1, fr, gold_c(), gold_c(), false, 0.2f, 0.4f, false);
    add_piece(a->cf, &a->ncf, mb, MW_TEX_PAINT, fs, W);
    add_grid(mb, pg_v3(-MW_HALF_W, 0, 0), pg_v3(2 * MW_HALF_W, 0, 0), pg_v3(0, 12, 0), 4, 1, 2, 1, fr, W, W, false, 0, 0.25f, false);
    add_piece(a->cf, &a->ncf, mb, MW_TEX_WOOD_DARK, fs, pg_rgb(255, 230, 220));
    /* counter ends */
    add_grid(mb, pg_v3(MW_HALF_W, 0, 6), pg_v3(0, 0, -MW_COUNTER_D - 6), pg_v3(0, MW_COUNTER_Y, 0), 1, 1, 1, 2, pg_v3(1, 0, 0), W, W, false, 0, 1, false);
    add_grid(mb, pg_v3(-MW_HALF_W, 0, -MW_COUNTER_D), pg_v3(0, 0, MW_COUNTER_D + 6), pg_v3(0, MW_COUNTER_Y, 0), 1, 1, 1, 2, pg_v3(-1, 0, 0), W, W, false, 0, 1, false);
    add_piece(a->cf, &a->ncf, mb, MW_TEX_WOOD_DARK, fs | PG3D_TWOSIDED, pg_rgb(200, 180, 170));
}

/* turned front posts: bands of gold, trim colour shaft */
static PG_Mesh *make_post(const MwTheme *th)
{
    static const float prof[] = { 11, 0, 11, 6, 8.2f, 10, 6.4f, 15, 6.4f, 62, 8.4f, 66, 8.8f, 70, 8.4f, 74, 6.4f, 78, 6.4f, 238, 8.6f, 244, 9.0f, 249, 8.4f, 253, 6.6f, 257, 7.6f, 262, 7.6f, 270 };
    PG_Mesh *m = mw_mesh_lathe(prof, (int)(sizeof prof / sizeof prof[0] / 2), 10, true, true);
    for (int i = 0; i < m->nv; i++) {
        float y = m->v[i].y;
        PG_Color c = th->trim;
        if ((y >= 64 && y <= 76) || (y >= 242 && y <= 255)) c = gold_c();
        else if (y < 12) c = pg_color_lerp(th->trim, pg_rgb(40, 24, 20), 0.5f);
        else if (y > 256) c = gold_c();
        m->v[i].c = c;
    }
    return m;
}

/* scalloped valance: stripes a/b, each hangs in a half-round scallop; the lowest point of each carries a bulb */
#define VAL_N 11
#define VAL_HW 176.0f
static PG_Mesh *make_valance(const MwTheme *th)
{
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    float w = 2 * VAL_HW / (float)VAL_N, z = Z_FRONT;
    for (int s = 0; s < VAL_N; s++) {
        PG_Color col = (s & 1) ? th->awning_b : th->awning_a;
        float xc = -VAL_HW + w * ((float)s + 0.5f);
        const int K = 6;
        int top[K + 1], bot[K + 1];
        for (int k = 0; k <= K; k++) {
            float f = (float)k / (float)K, xl = (f - 0.5f) * w;
            float yb = 246.0f - 16.0f * sqrtf(fmaxf(0.0f, 1.0f - (2 * xl / w) * (2 * xl / w)));
            PG_V3 nn = pg_v3_norm(pg_v3(xl * 0.01f, 0.15f, 1.0f));
            top[k] = mwi_mb_vert(&mb, pg_v3(xc + xl, VAL_TOP, z), nn, f, 0.0f, col);
            bot[k] = mwi_mb_vert(&mb, pg_v3(xc + xl, yb, z), nn, f, (VAL_TOP - yb) / 32.0f, col);
        }
        for (int k = 0; k < K; k++) { mwi_mb_tri(&mb, top[k], bot[k], bot[k + 1]); mwi_mb_tri(&mb, top[k], bot[k + 1], top[k + 1]); }
    }
    return mwi_mb_finish(&mb);
}

void mwi_art_theme(int idx, const MwTheme *th)
{
    if (idx < 0 || idx >= MWI_MAX_BOOTHS) return;
    BoothArt *a = &g_ba[idx];
    memset(a, 0, sizeof *a);
    a->th = *th; a->built = true;
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    build_walls(a, &mb);
    build_ceiling(a, &mb);
    build_counter(a, &mb);
    a->fg[a->nfg].m = make_post(th);    a->fg[a->nfg].tex = MW_TEX_PAINT;  a->fg[a->nfg].flags = 0; a->fg[a->nfg].tint = pg_rgb(255, 255, 255); a->nfg++;
    a->fg[a->nfg].m = make_valance(th); a->fg[a->nfg].tex = MW_TEX_CANVAS; a->fg[a->nfg].flags = PG3D_TWOSIDED; a->fg[a->nfg].tint = pg_rgb(255, 255, 255); a->nfg++;
    a->fg[a->nfg].m = pg_mesh_bevel_box(VAL_HW + 4, 3.2f, 3.2f, 1.3f); a->fg[a->nfg].tex = MW_TEX_PAINT; a->fg[a->nfg].flags = 0; a->fg[a->nfg].tint = gold_c(); a->nfg++;
}

/* ================================================================= sign meshes */
static PG_Mesh *g_sign_face[2], *g_sign_side[2], *g_sign_pole;
static void make_sign(int left)
{
    static const float P[7][2] = { { -24, -8.5f }, { 4, -8.5f }, { 4, -17 }, { 24, 0 }, { 4, 17 }, { 4, 8.5f }, { -24, 8.5f } };
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    PG_Color W = pg_rgb(255, 255, 255);
    for (int side = 0; side < 2; side++) {
        float z = side == 0 ? 5.0f : -5.0f; PG_V3 n = pg_v3(0, 0, side == 0 ? 1.0f : -1.0f);
        #define UVX(px) (left ? 1.0f - ((px) + 24.0f) / 48.0f : ((px) + 24.0f) / 48.0f)
        #define UVY(py) (1.0f - ((py) + 17.0f) / 34.0f)
        #define V_(i) mwi_mb_vert(&mb, pg_v3(P[i][0], P[i][1], z), n, UVX(P[i][0]), UVY(P[i][1]), W)
        int a = V_(0), b = V_(1), c = V_(5), d = V_(6);
        mwi_mb_tri(&mb, a, b, c); mwi_mb_tri(&mb, a, c, d);
        int e = V_(2), f = V_(3), g = V_(4);
        mwi_mb_tri(&mb, e, f, g);
        /* the strip between the shaft end and the head base */
        int h = V_(1), i2 = V_(5);
        mwi_mb_tri(&mb, h, e, i2); mwi_mb_tri(&mb, e, g, i2);
        #undef V_
    }
    g_sign_face[left] = mwi_mb_finish(&mb);
    mb.nv = mb.ni = 0;
    for (int i = 0; i < 7; i++) {
        int j = (i + 1) % 7;
        PG_V3 e = pg_v3(P[j][0] - P[i][0], P[j][1] - P[i][1], 0), n = pg_v3_norm(pg_v3(e.y, -e.x, 0));
        int a = mwi_mb_vert(&mb, pg_v3(P[i][0], P[i][1], 5), n, 0, 0, W), b = mwi_mb_vert(&mb, pg_v3(P[j][0], P[j][1], 5), n, 1, 0, W);
        int c = mwi_mb_vert(&mb, pg_v3(P[j][0], P[j][1], -5), n, 1, 0.25f, W), d = mwi_mb_vert(&mb, pg_v3(P[i][0], P[i][1], -5), n, 0, 0.25f, W);
        mwi_mb_tri(&mb, a, b, c); mwi_mb_tri(&mb, a, c, d);
    }
    g_sign_side[left] = mwi_mb_finish(&mb);
}

void mwi_sign(PG_V3 pos, PG_V3 cam_right, PG_V3 cam_up, float yaw, float roll, float scale, bool right)
{
    /* stand the sign in the camera's own frame, so that it looks the same whatever the booth's play view is */
    PG_V3 f = pg_v3_cross(cam_right, cam_up);                            /* towards the camera */
    float cyaw = atan2f(f.x, f.z), cpitch = -asinf(f.y > 1 ? 1 : f.y < -1 ? -1 : f.y);
    PG_M4 m = pg_m4_mul(pg_m4_translate(pos.x, pos.y, pos.z), pg_m4_mul(pg_m4_mul(pg_m4_rot_y(cyaw), pg_m4_mul(pg_m4_rot_x(cpitch), pg_m4_rot_y(yaw))), pg_m4_mul(pg_m4_rot_z(roll), pg_m4_scale(scale, scale, scale))));
    int k = right ? 0 : 1;
    pg3d_mesh(g_sign_face[k], t_arrow, &m, pg_rgb(255, 255, 255), 0);
    pg3d_mesh(g_sign_side[k], g_tex[MW_TEX_WOOD_DARK], &m, pg_rgb(255, 255, 255), 0);
    PG_M4 pm = pg_m4_mul(m, pg_m4_translate(0, 0, -1));
    pg3d_mesh(g_sign_pole, g_tex[MW_TEX_WOOD], &pm, pg_rgb(255, 255, 255), 0);
}

/* ================================================================= look: light, fog, sky */
void mwi_look(void)
{
    pg3d_light(pg_v3(-0.42f, 0.62f, 0.66f), pg_rgb(255, 214, 160), pg_rgb(104, 100, 152), pg_rgb(96, 70, 64));
    pg3d_fog(pg_rgb(244, 150, 92), 900.0f, 4200.0f);
    pg3d_sky(pg_rgb(30, 20, 90), pg_rgb(250, 150, 90));
}

/* ================================================================= the shell: draw */
static void bulbs(float t, bool detailed)
{
    for (int i = 0; i < VAL_N; i++) {
        float xc = -VAL_HW + 2 * VAL_HW / (float)VAL_N * ((float)i + 0.5f);
        float ph = sinf(t * 2.0f - (float)i * 0.62f);                         /* a slow chase: one wave every ~3 s */
        float lv = 0.72f + 0.28f * ph;
        PG_V3 p = pg_v3(xc, 224.5f, Z_FRONT + 3.5f);
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 8.0f, 8.0f, 0, pg_rgb((uint8_t)(255 * (0.82f + 0.18f * lv)), (uint8_t)(226 * (0.8f + 0.2f * lv)), (uint8_t)(150 * (0.7f + 0.3f * lv))), PG3D_NOFOG);
        if (detailed) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 46.0f * lv, 46.0f * lv, 0, pg_rgba(255, 190, 100, (uint8_t)(180 * lv)), PG3D_ADDITIVE);
        else mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 34.0f, 34.0f, 0, pg_rgba(255, 190, 100, 110), PG3D_ADDITIVE);
    }
}

/* a second, inner string of bulbs along the top edge of the play view: swags between two hooks on the side walls */
static PG_V3 swag(int i, int n)
{
    float f = (float)i / (float)n, x = -150.0f + 300.0f * f, e = 1.0f - (2 * f - 1) * (2 * f - 1);
    return pg_v3(x, 206.0f - 9.0f * e, -26.0f);
}
static void inner_bulbs(float t, bool detailed)
{
    const int n = 12;
    PG_Color wire = pg_rgb(40, 28, 24);
    for (int i = 0; i < n; i++) {                                              /* the wire */
        PG_V3 a = swag(i, n), b = swag(i + 1, n);
        PG_Vertex v[4] = { { a.x, a.y + 0.5f, a.z, 0, 0, 1, 0, 0, wire }, { a.x, a.y - 0.5f, a.z, 0, 0, 1, 0, 1, wire }, { b.x, b.y - 0.5f, b.z, 0, 0, 1, 1, 1, wire }, { b.x, b.y + 0.5f, b.z, 0, 0, 1, 1, 0, wire } };
        mw_tri(t_flat, &v[0], &v[1], &v[2], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
        mw_tri(t_flat, &v[0], &v[2], &v[3], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    }
    for (int i = 0; i <= n; i++) {
        float lv = 0.72f + 0.28f * sinf(t * 2.0f - (float)i * 0.7f + 1.0f);
        PG_V3 p = swag(i, n); p.y -= 3.0f;
        mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 5.5f, 5.5f, 0, pg_rgb((uint8_t)(255 * (0.85f + 0.15f * lv)), (uint8_t)(230 * (0.8f + 0.2f * lv)), (uint8_t)(160 * (0.7f + 0.3f * lv))), PG3D_NOFOG);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, (detailed ? 32.0f : 24.0f) * (0.7f + 0.3f * lv), (detailed ? 32.0f : 24.0f) * (0.7f + 0.3f * lv), 0, pg_rgba(255, 196, 110, (uint8_t)(190 * lv)), PG3D_ADDITIVE);
    }
}

void mwi_shell(int idx, bool detailed, float t)
{
    if (idx < 0 || idx >= MWI_MAX_BOOTHS || !g_ba[idx].built) return;
    BoothArt *a = &g_ba[idx];
    PG_M4 id = pg_m4_identity();
    for (int i = 0; i < a->nbg; i++) mw_mesh(a->bg[i].m, g_tex[a->bg[i].tex], &id, a->bg[i].tint, a->bg[i].flags);
    for (int i = 0; i < a->ncf; i++) mw_mesh(a->cf[i].m, g_tex[a->cf[i].tex], &id, a->cf[i].tint, a->cf[i].flags);
    for (int s = -1; s <= 1; s += 2) {
        PG_M4 m = pg_m4_translate((float)s * POST_X, 0, 2);
        mw_mesh(a->fg[0].m, g_tex[a->fg[0].tex], &m, a->fg[0].tint, a->fg[0].flags);
    }
    PG_M4 mv = pg_m4_identity();
    mw_mesh(a->fg[1].m, g_tex[a->fg[1].tex], &mv, a->fg[1].tint, a->fg[1].flags);
    PG_M4 mr = pg_m4_translate(0, VAL_TOP + 1.0f, Z_FRONT + 1.0f);
    mw_mesh(a->fg[2].m, g_tex[a->fg[2].tex], &mr, a->fg[2].tint, a->fg[2].flags);
    bulbs(t, detailed);
    inner_bulbs(t, detailed);
}

/* ================================================================= the dusk midway */
typedef struct { PG_V3 right, up, fwd; float focal; } Basis;
static Basis basis_of(const PG_Camera *c)
{
    Basis b;
    b.fwd = pg_v3_norm(pg_v3_sub(c->target, c->eye));
    b.right = pg_v3_norm(pg_v3_cross(b.fwd, c->up));
    b.up = pg_v3_cross(b.right, b.fwd);
    b.focal = (PG_H * 0.5f) / tanf(c->fov_deg * 0.5f * PG_PI / 180.0f);
    return b;
}

static PG_Mesh *g_hills, *g_wheel, *g_legs, *g_tentA, *g_tentB, *g_tentC, *g_bigtop, *g_pole;

static void draw_sky(const PG_Camera *cam)
{
    Basis b = basis_of(cam);
    const int N = 20;
    const float D = 5200.0f;
    PG_Vertex prev[2], cur[2];
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED;
    for (int k = 0; k <= N; k++) {
        float sy = (float)PG_H * (float)k / (float)N;
        for (int s = 0; s < 2; s++) {
            float sx = s ? (float)PG_W + 4 : -4.0f;
            PG_V3 rd = pg_v3_norm(pg_v3_add(b.fwd, pg_v3_add(pg_v3_scale(b.right, (sx - PG_W * 0.5f) / b.focal), pg_v3_scale(b.up, (PG_H * 0.5f - sy) / b.focal))));
            float dn = pg_v3_dot(rd, b.fwd);
            PG_V3 p = pg_v3_add(cam->eye, pg_v3_scale(rd, D / dn));
            float deg = asinf(clampf(rd.y, -1, 1)) * 180.0f / PG_PI;
            float v = clampf((SKY_TOP_DEG - deg) / (SKY_TOP_DEG - SKY_BOT_DEG), 0.0f, 1.0f);
            PG_Vertex nv = { p.x, p.y, p.z, 0, 0, 1, 0.1f + 0.8f * (float)s, v, pg_rgb(255, 255, 255) };
            cur[s] = nv;
        }
        if (k > 0) {
            pg3d_tri(t_sky, &prev[0], &prev[1], &cur[1], fl);
            pg3d_tri(t_sky, &prev[0], &cur[1], &cur[0], fl);
        }
        prev[0] = cur[0]; prev[1] = cur[1];
    }
}

static PG_Mesh *make_hills(void)
{
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    const int N = 90; const float W = 9000.0f;
    int prev_t = -1, prev_b = -1;
    for (int i = 0; i <= N; i++) {
        float x = -W + 2 * W * (float)i / (float)N;
        float h = 70 + 55 * sinf((float)i * 0.61f) + 38 * sinf((float)i * 1.7f + 1.0f) + 30 * rn(i, 0, 7);
        if (i % 11 == 5) h += 70;
        PG_Color c = pg_rgb(62, 34, 86);
        int t = mwi_mb_vert(&mb, pg_v3(x, h, 0), pg_v3(0, 0, 1), 0.5f, 0.5f, c);
        int b = mwi_mb_vert(&mb, pg_v3(x, -20, 0), pg_v3(0, 0, 1), 0.5f, 0.5f, pg_rgb(54, 30, 70));
        if (prev_t >= 0) { mwi_mb_tri(&mb, prev_b, b, t); mwi_mb_tri(&mb, prev_b, t, prev_t); }
        prev_t = t; prev_b = b;
    }
    return mwi_mb_finish(&mb);
}

/* striped tent: walls and cone roof, one colour per segment, flat-ish smooth normals */
static PG_Mesh *make_tent(float r, float hw, float hp, int segs, PG_Color ca, PG_Color cb)
{
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    for (int s = 0; s < segs; s++) {
        PG_Color c = (s & 1) ? cb : ca;
        float a0 = PG_TAU * (float)s / (float)segs, a1 = PG_TAU * (float)(s + 1) / (float)segs, am = (a0 + a1) * 0.5f;
        PG_V3 nw0 = pg_v3(sinf(a0), 0, cosf(a0)), nw1 = pg_v3(sinf(a1), 0, cosf(a1));
        PG_V3 p0 = pg_v3(r * sinf(a0), 0, r * cosf(a0)), p1 = pg_v3(r * sinf(a1), 0, r * cosf(a1));
        PG_V3 q0 = pg_v3(p0.x, hw, p0.z), q1 = pg_v3(p1.x, hw, p1.z);
        int a = mwi_mb_vert(&mb, p0, nw0, 0, 1, c), b = mwi_mb_vert(&mb, p1, nw1, 1, 1, c), cc = mwi_mb_vert(&mb, q1, nw1, 1, 0.6f, c), d = mwi_mb_vert(&mb, q0, nw0, 0, 0.6f, c);
        mwi_mb_tri(&mb, a, b, cc); mwi_mb_tri(&mb, a, cc, d);
        float slope = r / (hp - hw);
        PG_V3 nr0 = pg_v3_norm(pg_v3(nw0.x * 1.0f, slope * 0.6f + 0.2f, nw0.z)), nr1 = pg_v3_norm(pg_v3(nw1.x, slope * 0.6f + 0.2f, nw1.z));
        PG_V3 nm = pg_v3_norm(pg_v3(sinf(am), slope * 0.6f + 0.2f, cosf(am)));
        int e = mwi_mb_vert(&mb, q0, nr0, 0, 0.5f, c), f = mwi_mb_vert(&mb, q1, nr1, 1, 0.5f, c), g = mwi_mb_vert(&mb, pg_v3(0, hp, 0), nm, 0.5f, 0, c);
        mwi_mb_tri(&mb, e, f, g);
    }
    return mwi_mb_finish(&mb);
}

static PG_Mesh *make_wheel(void)
{
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    const float R = 300.0f; const int N = 40;
    PG_Color steel = pg_rgb(236, 226, 222), warm = pg_rgb(200, 190, 196);
    PG_V3 n = pg_v3(0, 0, 1);
    for (int ring = 0; ring < 2; ring++) {
        float r0 = ring ? R * 0.62f : R - 5.0f, r1 = ring ? R * 0.62f + 4.0f : R + 5.0f;
        for (int i = 0; i < N; i++) {
            float a0 = PG_TAU * (float)i / (float)N, a1 = PG_TAU * (float)(i + 1) / (float)N;
            int a = mwi_mb_vert(&mb, pg_v3(r0 * cosf(a0), r0 * sinf(a0), 0), n, 0, 0, steel), b = mwi_mb_vert(&mb, pg_v3(r1 * cosf(a0), r1 * sinf(a0), 0), n, 0, 1, steel);
            int c = mwi_mb_vert(&mb, pg_v3(r1 * cosf(a1), r1 * sinf(a1), 0), n, 1, 1, steel), d = mwi_mb_vert(&mb, pg_v3(r0 * cosf(a1), r0 * sinf(a1), 0), n, 1, 0, steel);
            mwi_mb_tri(&mb, a, b, c); mwi_mb_tri(&mb, a, c, d);
        }
    }
    for (int i = 0; i < 12; i++) {
        float a = PG_TAU * (float)i / 12.0f, ca = cosf(a), sa = sinf(a), w = 3.0f;
        int p0 = mwi_mb_vert(&mb, pg_v3(-sa * w, ca * w, 0), n, 0, 0, warm), p1 = mwi_mb_vert(&mb, pg_v3(sa * w, -ca * w, 0), n, 0, 1, warm);
        int p2 = mwi_mb_vert(&mb, pg_v3(R * ca + sa * w, R * sa - ca * w, 0), n, 1, 1, warm), p3 = mwi_mb_vert(&mb, pg_v3(R * ca - sa * w, R * sa + ca * w, 0), n, 1, 0, warm);
        mwi_mb_tri(&mb, p0, p1, p2); mwi_mb_tri(&mb, p0, p2, p3);
    }
    return mwi_mb_finish(&mb);
}

static PG_Mesh *make_legs(void)
{
    MwiMB mb; mwi_mb_begin(&mb, g_sv, 8000, g_si, 24000);
    PG_V3 n = pg_v3(0, 0, 1);
    PG_Color c = pg_rgb(210, 200, 205);
    for (int s = -1; s <= 1; s += 2) {
        float fx = (float)s * 170.0f;
        PG_V3 top = pg_v3((float)s * 6, 0, 0), bot = pg_v3(fx, -380, 0);
        for (int k = 0; k < 2; k++) {
            float ox = (k ? 1.0f : -1.0f) * 9.0f;
            int a = mwi_mb_vert(&mb, pg_v3(top.x - 4 + ox * 0.3f, top.y, 0), n, 0, 0, c), b = mwi_mb_vert(&mb, pg_v3(top.x + 4 + ox * 0.3f, top.y, 0), n, 1, 0, c);
            int d = mwi_mb_vert(&mb, pg_v3(bot.x - 5 + ox, bot.y, 0), n, 0, 1, c), e = mwi_mb_vert(&mb, pg_v3(bot.x + 5 + ox, bot.y, 0), n, 1, 1, c);
            mwi_mb_tri(&mb, a, d, e); mwi_mb_tri(&mb, a, e, b);
        }
    }
    return mwi_mb_finish(&mb);
}

static void draw_wheel(float wx, float wz, float t)
{
    const float hub_y = 392.0f, R = 300.0f;
    PG_M4 base = pg_m4_mul(pg_m4_translate(wx, hub_y, wz), pg_m4_rot_y(-0.22f));
    PG_M4 mrot = pg_m4_mul(base, pg_m4_rot_z(t * 0.07f));
    unsigned fl = PG3D_BG | PG3D_TWOSIDED;
    PG_M4 legs = pg_m4_mul(base, pg_m4_translate(0, 0, -6));
    pg3d_mesh(g_legs, t_flat, &legs, pg_rgb(255, 255, 255), fl);
    pg3d_mesh(g_wheel, t_flat, &mrot, pg_rgb(255, 255, 255), fl);
    /* gondolas and rim lights are BG sprites so that the booths in front hide them properly */
    for (int i = 0; i < 12; i++) {
        float a = t * 0.07f + PG_TAU * (float)i / 12.0f;
        PG_V3 rim = pg_m4_apply(&base, pg_v3(R * cosf(a), R * sinf(a), 2));
        PG_V3 g = pg_v3(rim.x, rim.y - 22.0f, rim.z + 3);
        static const uint32_t gc[4] = { 0xE0402E, 0x2E78E0, 0xF0B820, 0x38B860 };
        pg3d_sprite(t_flat, g, 26, 20, 0, pg_hex(gc[i & 3]), PG3D_BG);
        pg3d_sprite(t_flat, pg_v3(g.x, g.y + 9, g.z), 30, 5, 0, pg_rgb(60, 36, 40), PG3D_BG);
    }
    for (int i = 0; i < 24; i++) {
        float a = t * 0.07f + PG_TAU * (float)i / 24.0f;
        PG_V3 p = pg_m4_apply(&base, pg_v3((R + 3) * cosf(a), (R + 3) * sinf(a), 6));
        float lv = 0.65f + 0.35f * sinf(t * 1.6f + (float)i * 0.5f);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 34, 34, 0, pg_rgba(255, 206, 120, (uint8_t)(230 * lv)), PG3D_BG);
    }
    PG_V3 hub = pg_m4_apply(&base, pg_v3(0, 0, 4));
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), hub, 60, 60, 0, pg_rgba(255, 220, 160, 230), PG3D_BG);
}

static void draw_poles(float cam_x, float t)
{
    int k0 = (int)floorf(cam_x / MW_BOOTH_PITCH) - 2;
    for (int k = k0; k <= k0 + 5; k++) {
        float x = ((float)k + 0.5f) * MW_BOOTH_PITCH, z = -54.0f;
        PG_M4 m = pg_m4_translate(x, 0, z);
        pg3d_mesh(g_pole, g_tex[MW_TEX_WOOD_DARK], &m, pg_rgb(255, 255, 255), PG3D_BG);
        /* string of bulbs from this pole to the next, sagging */
        const int B = 11;
        float x1 = x + MW_BOOTH_PITCH;
        PG_V3 prev = pg_v3(x, 292, z);
        for (int i = 1; i <= B; i++) {
            float f = (float)i / (float)B;
            PG_V3 p = pg_v3(lerpf(x, x1, f), 292 - 26.0f * (1.0f - (2 * f - 1) * (2 * f - 1)), z);
            PG_Vertex a = { prev.x, prev.y, prev.z, 0, 0, 1, 0, 0, pg_rgb(50, 30, 34) }, b = { p.x, p.y, p.z, 0, 0, 1, 1, 0, pg_rgb(50, 30, 34) };
            PG_Vertex c = { p.x, p.y - 1.6f, p.z, 0, 0, 1, 1, 1, pg_rgb(50, 30, 34) }, d = { prev.x, prev.y - 1.6f, prev.z, 0, 0, 1, 0, 1, pg_rgb(50, 30, 34) };
            pg3d_tri(t_flat, &a, &b, &c, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
            pg3d_tri(t_flat, &a, &c, &d, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
            if (i < B) {
                float lv = 0.7f + 0.3f * sinf(t * 1.4f + (float)(k * 11 + i) * 0.7f);
                pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(p.x, p.y - 6, p.z), 26, 26, 0, pg_rgba(255, 200, 120, (uint8_t)(235 * lv)), PG3D_BG);
            }
            prev = p;
        }
    }
}

void mwi_backdrop(const PG_Camera *cam, float t)
{
    float cx = cam->eye.x;
    draw_sky(cam);
    /* ground: a grid of cells, each with the full dirt texture, snapped so the tiling does not swim */
    {
        PG_Vertex v[4];
        const float C = 480.0f;
        float gx0 = floorf(cx / C) * C;
        for (int j = 0; j < 8; j++)
            for (int i = -7; i <= 6; i++) {
                float x0 = gx0 + (float)i * C, x1 = x0 + C, z0 = 520.0f - (float)j * C, z1 = z0 - C;
                float q[4][2] = { { x0, z0 }, { x1, z0 }, { x1, z1 }, { x0, z1 } };
                float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
                for (int k = 0; k < 4; k++) { PG_Vertex w = { q[k][0], 0, q[k][1], 0, 1, 0, uv[k][0], uv[k][1], pg_rgb(235, 190, 180) }; v[k] = w; }
                pg3d_tri(t_ground, &v[0], &v[2], &v[1], PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
                pg3d_tri(t_ground, &v[0], &v[3], &v[2], PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
            }
    }
    PG_M4 mh = pg_m4_translate(cx * 0.96f, 0, -3500);
    pg3d_mesh(g_hills, t_flat, &mh, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
    /* landmarks repeat every 2200 cm along the street */
    int n0 = (int)floorf(cx / 2200.0f) - 2;
    for (int n = n0; n <= n0 + 4; n++) {
        float bx = (float)n * 2200.0f;
        PG_M4 m = pg_m4_translate(bx + 1250.0f, 0, -2300);
        pg3d_mesh(g_bigtop, g_tex[MW_TEX_CANVAS], &m, pg_rgb(255, 255, 255), PG3D_BG);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(bx + 1250.0f, 40, -1880), 260, 190, 0, pg_rgba(255, 170, 80, 200), PG3D_BG);
        draw_wheel(bx + 420.0f, -1250.0f, t);
        /* small striped tents with pennants, scattered */
        for (int k = 0; k < 6; k++) {
            float tx = bx + 80.0f + 360.0f * (float)k + 80.0f * rn(n * 7 + k, 1, 5), tz = -620.0f - 360.0f * rn(n * 7 + k, 2, 5) - 140.0f * (float)(k & 1);
            PG_Mesh *tm = (k % 3 == 0) ? g_tentA : (k % 3 == 1) ? g_tentB : g_tentC;
            PG_M4 mt = pg_m4_mul(pg_m4_translate(tx, 0, tz), pg_m4_rot_y(rn(n * 7 + k, 3, 5) * 6.0f));
            pg3d_mesh(tm, g_tex[MW_TEX_CANVAS], &mt, pg_rgb(255, 255, 255), PG3D_BG);
            float wv = sinf(t * 2.2f + (float)k) * 6.0f;
            PG_Vertex a = { tx, 262, tz, 0, 0, 1, 0, 0, pg_rgb(240, 200, 60) }, b = { tx + 38, 252 + wv * 0.4f, tz, 0, 0, 1, 1, 0, pg_rgb(240, 200, 60) }, c = { tx, 242, tz, 0, 0, 1, 0, 1, pg_rgb(220, 60, 50) };
            pg3d_tri(t_flat, &a, &c, &b, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
            PG_Vertex pa = { tx, 262, tz, 0, 0, 1, 0, 0, pg_rgb(80, 60, 50) }, pb = { tx, 150, tz, 0, 0, 1, 0, 0, pg_rgb(80, 60, 50) };
            (void)pa; (void)pb;
        }
    }
    draw_poles(cx, t);
}

/* ================================================================= init / shutdown */
void mwi_art_init(void)
{
    g_tex[MW_TEX_WOOD] = paint_wood(false);
    g_tex[MW_TEX_WOOD_DARK] = paint_wood(true);
    g_tex[MW_TEX_PAINT] = paint_paint();
    g_tex[MW_TEX_CANVAS] = paint_canvas();
    g_tex[MW_TEX_STRIPES] = paint_stripes();
    g_tex[MW_TEX_FELT] = paint_felt();
    g_tex[MW_TEX_METAL] = paint_metal();
    g_tex[MW_TEX_GLASS] = paint_glass();
    g_tex[MW_TEX_RUBBER] = paint_rubber();
    g_tex[MW_TEX_STRAW] = paint_straw();
    g_tex[MW_TEX_ROPE] = paint_rope();
    g_tex[MW_TEX_STARS] = paint_stars();
    t_sky = paint_sky(); t_ground = paint_ground(); t_arrow = paint_arrow(); t_ring = paint_ring();
    t_flat = pg3d_white();
    g_ball = pg_mesh_sphere(1.0f, 16, 12);
    g_ball_lo = pg_mesh_sphere(1.0f, 10, 7);
    make_sign(0); make_sign(1);
    { static const float pr[] = { 3.4f, -230, 3.4f, -8 }; g_sign_pole = mw_mesh_lathe(pr, 2, 8, false, false); }
    { static const float pr[] = { 4.2f, 0, 3.6f, 20, 3.4f, 300 }; g_pole = mw_mesh_lathe(pr, 3, 8, false, true); }
    g_hills = make_hills();
    g_wheel = make_wheel(); g_legs = make_legs();
    g_tentA = make_tent(120, 70, 190, 10, pg_rgb(214, 52, 44), pg_rgb(244, 224, 190));
    g_tentB = make_tent(100, 60, 170, 8, pg_rgb(44, 110, 210), pg_rgb(244, 224, 190));
    g_tentC = make_tent(130, 60, 200, 10, pg_rgb(240, 170, 40), pg_rgb(150, 40, 110));
    g_bigtop = make_tent(430, 170, 470, 20, pg_rgb(196, 40, 52), pg_rgb(238, 214, 178));
}

void mwi_art_shutdown(void)
{
    for (int i = 0; i < MWI_MAX_BOOTHS; i++) {
        BoothArt *a = &g_ba[i];
        if (!a->built) continue;
        for (int k = 0; k < a->nbg; k++) pg_mesh_free(a->bg[k].m);
        for (int k = 0; k < a->nfg; k++) pg_mesh_free(a->fg[k].m);
        for (int k = 0; k < a->ncf; k++) pg_mesh_free(a->cf[k].m);
        memset(a, 0, sizeof *a);
    }
    PG_Mesh **all[] = { &g_ball, &g_ball_lo, &g_sign_face[0], &g_sign_face[1], &g_sign_side[0], &g_sign_side[1], &g_sign_pole, &g_hills, &g_wheel, &g_legs, &g_tentA, &g_tentB, &g_tentC, &g_bigtop, &g_pole };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { pg_mesh_free(*all[i]); *all[i] = NULL; }
}

void mwi_ghost_ball(PG_V3 p, float r, PG_Color tint)
{
    PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_scale(r, r, r));
    mw_mesh(g_ball_lo, g_tex[MW_TEX_RUBBER], &m, tint, 0);
}

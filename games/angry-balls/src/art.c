/* art.c - every sprite is painted here at init into one 1024x512 atlas; nothing is loaded from disk. */
#include "art.h"
#include <math.h>
#include <string.h>

#define AW 1024
#define AH 512
#define MAXV 24000
#define MAXI 36000

typedef struct { float u0, v0, u1, v1; int w, h; } Cell;

static Cell cells[C_COUNT];
static PG_Image *atlas;
static SDL_Texture *tex_norm, *tex_add;
static int shelf_x, shelf_y, shelf_h;
static SDL_Vertex vb[MAXV];
static int ib[MAXI];
static int nv, ni;

/* ------------------------------------------------------------ painting helpers */
static float sat(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float sstep(float a, float b, float x) { float t = sat((x - a) / (b - a)); return t * t * (3 - 2 * t); }
static float fmix(float a, float b, float t) { return a + (b - a) * t; }

static void over(PG_Image *im, int x, int y, uint32_t s)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    uint32_t sa = s >> 24;
    if (!sa) return;
    uint32_t *d = &im->px[y * im->w + x];
    uint32_t da = *d >> 24;
    if (sa == 255 || da == 0) { *d = s; return; }
    float a = (float)sa / 255.0f, b = (float)da / 255.0f, oa = a + b * (1 - a);
    float r = ((float)((s >> 16) & 255) * a + (float)((*d >> 16) & 255) * b * (1 - a)) / oa;
    float g = ((float)((s >> 8) & 255) * a + (float)((*d >> 8) & 255) * b * (1 - a)) / oa;
    float bl = ((float)(s & 255) * a + (float)(*d & 255) * b * (1 - a)) / oa;
    *d = PG_ARGB((int)(oa * 255.0f + 0.5f), (int)(r + 0.5f), (int)(g + 0.5f), (int)(bl + 0.5f));
}

static float chan(uint32_t rgb, int sh) { return (float)((rgb >> sh) & 255); }

/* shaded sphere with outline, lit from the upper left */
static void sphere(PG_Image *im, float cx, float cy, float R, uint32_t base, uint32_t dark, uint32_t hi, uint32_t outline)
{
    const float Lx = -0.50f, Ly = -0.62f, Lz = 0.60f;
    float ll = sqrtf(Lx * Lx + Ly * Ly + Lz * Lz);
    float lx = Lx / ll, ly = Ly / ll, lz = Lz / ll;
    float hx = lx, hy = ly, hz = lz + 1.0f, hl = sqrtf(hx * hx + hy * hy + hz * hz);
    hx /= hl; hy /= hl; hz /= hl;
    for (int y = (int)(cy - R - 2); y <= (int)(cy + R + 2); y++)
        for (int x = (int)(cx - R - 2); x <= (int)(cx + R + 2); x++) {
            float dx = ((float)x + 0.5f - cx) / R, dy = ((float)y + 0.5f - cy) / R;
            float r2 = dx * dx + dy * dy, rpx = sqrtf(r2) * R;
            float cov = sat(R - rpx + 0.5f);
            if (cov <= 0) continue;
            float nz = sqrtf(fmaxf(0.0f, 1.0f - r2));
            float d = sat((dx * lx + dy * ly + nz * lz) * 0.9f + 0.18f);
            float spec = powf(sat(dx * hx + dy * hy + nz * hz), 36.0f);
            float rim = powf(1.0f - nz, 2.5f) * sat(dx * 0.5f + dy * 0.85f) * 0.35f;
            float c[3];
            for (int k = 0; k < 3; k++) {
                int sh = 16 - 8 * k;
                c[k] = fmix(chan(dark, sh), chan(base, sh), d);
                c[k] += chan(hi, sh) * spec * 0.85f + chan(hi, sh) * rim * 0.5f;
                float o = sstep(R - 2.8f, R - 1.0f, rpx) * 0.92f;
                c[k] = fmix(c[k], chan(outline, sh), o);
                c[k] = c[k] > 255 ? 255 : c[k];
            }
            over(im, x, y, PG_ARGB((int)(cov * 255.0f), (int)c[0], (int)c[1], (int)c[2]));
        }
}

static void capsule(PG_Image *im, float x0, float y0, float x1, float y1, float t, uint32_t col)
{
    pg_img_line(im, x0, y0, x1, y1, t, col);
    pg_img_disc(im, x0, y0, t * 0.5f, col);
    pg_img_disc(im, x1, y1, t * 0.5f, col);
}

static void tri_fill(PG_Image *im, float ax, float ay, float bx, float by, float cx, float cy, uint32_t col)
{
    int x0 = (int)fminf(ax, fminf(bx, cx)) - 1, x1 = (int)fmaxf(ax, fmaxf(bx, cx)) + 1;
    int y0 = (int)fminf(ay, fminf(by, cy)) - 1, y1 = (int)fmaxf(ay, fmaxf(by, cy)) + 1;
    float den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
    if (fabsf(den) < 1e-6f) return;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float u = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den;
            float v = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den;
            float w = 1 - u - v;
            float m = fminf(u, fminf(v, w));
            float cov = sat(m * 8.0f + 0.5f);
            if (cov > 0) over(im, x, y, (col & 0x00FFFFFFu) | ((uint32_t)((float)(col >> 24) * cov) << 24));
        }
}

/* ------------------------------------------------------------------- atlas */
static void put_px(int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < AW && y < AH) atlas->px[y * AW + x] = c; }

static void add_cell(int id, PG_Image *im)
{
    int w = im->w, h = im->h;
    if (shelf_x + w + 2 > AW) { shelf_x = 0; shelf_y += shelf_h; shelf_h = 0; }
    if (shelf_y + h + 2 > AH) pg_fatal("angry-balls: atlas full");
    int ox = shelf_x + 1, oy = shelf_y + 1;
    for (int y = -1; y <= h; y++)
        for (int x = -1; x <= w; x++) {
            int sx = x < 0 ? 0 : x >= w ? w - 1 : x, sy = y < 0 ? 0 : y >= h ? h - 1 : y;
            put_px(ox + x, oy + y, im->px[sy * w + sx]);
        }
    Cell *c = &cells[id];
    c->w = w; c->h = h;
    c->u0 = ((float)ox + 0.3f) / AW; c->u1 = ((float)(ox + w) - 0.3f) / AW;
    c->v0 = ((float)oy + 0.3f) / AH; c->v1 = ((float)(oy + h) - 0.3f) / AH;
    shelf_x += w + 2;
    if (h + 2 > shelf_h) shelf_h = h + 2;
    pg_img_free(im);
}

static uint32_t rnd_state = 12345;
static uint32_t rnd(void) { rnd_state = rnd_state * 1664525u + 1013904223u; return rnd_state >> 8; }
static float rndf(void) { return (float)(rnd() & 0xFFFF) / 65536.0f; }

static PG_Image *paint_wood_h(void)
{
    PG_Image *im = pg_img_new(48, 24, 0);
    for (int y = 0; y < 24; y++) {
        float t = (float)y / 23.0f;
        uint32_t c = pg_argb_lerp(0xFFF0B060u, 0xFFB46A30u, t);
        pg_img_rect(im, 0, y, 48, 1, c);
    }
    for (int i = 0; i < 9; i++) {
        int y = 3 + (int)(rndf() * 18.0f);
        pg_img_rect(im, 0, y, 48, 1, PG_ARGB(70, 110, 60, 20));
    }
    pg_img_rect(im, 0, 3, 48, 1, PG_ARGB(70, 255, 230, 160));
    pg_img_noise(im, 9, 21);
    pg_img_rect(im, 0, 1, 48, 2, PG_ARGB(110, 255, 235, 170));   /* top bevel */
    pg_img_rect(im, 0, 21, 48, 2, PG_ARGB(110, 90, 40, 10));     /* bottom shade */
    pg_img_frame(im, 0, 0, 48, 24, 1, PG_RGB24(0x5A3416));
    for (int i = 0; i < 2; i++) {
        float nx = i ? 44.5f : 3.5f;
        pg_img_disc(im, nx, 12.0f, 2.3f, PG_RGB24(0x5A4A40));
        pg_img_disc(im, nx - 0.5f, 11.5f, 1.2f, PG_RGB24(0xC8BCB0));
    }
    return im;
}

static PG_Image *transpose(PG_Image *src)
{
    PG_Image *d = pg_img_new(src->h, src->w, 0);
    for (int y = 0; y < src->h; y++)
        for (int x = 0; x < src->w; x++) d->px[x * d->w + y] = src->px[y * src->w + x];
    pg_img_free(src);
    return d;
}

static PG_Image *paint_stone(void)
{
    PG_Image *im = pg_img_new(48, 48, 0);
    for (int y = 0; y < 48; y++) pg_img_rect(im, 0, y, 48, 1, pg_argb_lerp(0xFFB4B6C4u, 0xFF7C7E90u, (float)y / 47.0f));
    for (int i = 0; i < 26; i++) {
        float x = 4 + rndf() * 40, y = 4 + rndf() * 40;
        pg_img_disc(im, x, y, 0.8f + rndf() * 1.6f, PG_ARGB(90, 60, 62, 78));
    }
    pg_img_line(im, 8, 16, 20, 11, 1.0f, PG_ARGB(110, 70, 72, 90));
    pg_img_line(im, 30, 36, 41, 30, 1.0f, PG_ARGB(110, 70, 72, 90));
    pg_img_noise(im, 12, 33);
    pg_img_rect(im, 1, 1, 46, 3, PG_ARGB(120, 240, 244, 255));
    pg_img_rect(im, 1, 44, 46, 3, PG_ARGB(120, 40, 40, 60));
    pg_img_rect(im, 1, 1, 3, 46, PG_ARGB(70, 240, 244, 255));
    pg_img_rect(im, 44, 1, 3, 46, PG_ARGB(70, 40, 40, 60));
    pg_img_frame(im, 0, 0, 48, 48, 1, PG_RGB24(0x3E3F54));
    return im;
}

static PG_Image *paint_glass(void)
{
    PG_Image *im = pg_img_new(48, 48, 0);
    for (int y = 0; y < 48; y++) pg_img_rect(im, 0, y, 48, 1, pg_argb_lerp(0x9CC8F4FFu, 0x8084D8F0u, (float)y / 47.0f));
    pg_img_line(im, 6, 46, 40, 6, 7.0f, PG_ARGB(85, 255, 255, 255));
    pg_img_line(im, 18, 48, 46, 18, 3.5f, PG_ARGB(70, 255, 255, 255));
    pg_img_rect(im, 1, 1, 46, 2, PG_ARGB(190, 255, 255, 255));
    pg_img_rect(im, 1, 1, 2, 46, PG_ARGB(150, 255, 255, 255));
    pg_img_rect(im, 1, 45, 46, 2, PG_ARGB(120, 40, 100, 190));
    pg_img_frame(im, 0, 0, 48, 48, 1, PG_ARGB(235, 60, 130, 210));
    return im;
}

static PG_Image *paint_rock(void)
{
    PG_Image *im = pg_img_new(48, 48, 0);
    for (int y = 0; y < 48; y++) pg_img_rect(im, 0, y, 48, 1, pg_argb_lerp(0xFF8F7B66u, 0xFF4F4338u, (float)y / 47.0f));
    for (int i = 0; i < 20; i++) {
        float x = 3 + rndf() * 42, y = 12 + rndf() * 33;
        pg_img_disc(im, x, y, 1.0f + rndf() * 2.5f, PG_ARGB(80, 40, 30, 24));
        pg_img_disc(im, x - 0.6f, y - 0.8f, 0.9f, PG_ARGB(60, 200, 180, 150));
    }
    pg_img_noise(im, 14, 77);
    pg_img_rect(im, 0, 0, 48, 10, PG_RGB24(0x4CBF3C));
    pg_img_gradient_v(im, 0, 0, 48, 10, PG_RGB24(0x7BE05A), PG_RGB24(0x2F9A2E));
    for (int x = 0; x < 48; x += 3) pg_img_rect(im, x, 9, 2, 1 + (x * 7) % 3, PG_RGB24(0x2F9A2E));
    pg_img_frame(im, 0, 0, 48, 48, 1, PG_RGB24(0x2E241C));
    return im;
}

static PG_Image *paint_ground(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    for (int y = 0; y < 64; y++) pg_img_rect(im, 0, y, 64, 1, pg_argb_lerp(0xFF8E5C32u, 0xFF4E3220u, (float)y / 63.0f));
    for (int i = 0; i < 12; i++) {
        float x = 6 + rndf() * 52, y = 22 + rndf() * 38, r = 1.5f + rndf() * 3.0f;
        pg_img_disc(im, x, y, r, PG_ARGB(130, 50, 30, 18));
        pg_img_disc(im, x - 0.5f, y - 0.8f, r * 0.6f, PG_ARGB(90, 190, 150, 110));
    }
    pg_img_noise(im, 10, 5);
    pg_img_gradient_v(im, 0, 0, 64, 14, PG_RGB24(0x7BE05A), PG_RGB24(0x2F9A34));
    for (int x = 0; x < 64; x++) {
        int d = 13 + (int)(2.0f * sinf((float)x * PG_TAU / 64.0f * 4.0f) + 1.5f * sinf((float)x * PG_TAU / 64.0f * 9.0f));
        pg_img_rect(im, x, d, 1, 3, PG_RGB24(0x2F9A34));
        pg_img_rect(im, x, d + 3, 1, 1, PG_ARGB(120, 40, 20, 10));
    }
    for (int x = 2; x < 64; x += 5) pg_img_line(im, (float)x, 14, (float)x + 1.0f, 3 + (float)((x * 5) % 4), 1.2f, PG_RGB24(0xA6F070));
    return im;
}

static float hill_h(float x, int far)
{
    float u = x * PG_TAU / 256.0f;
    if (far) return 38 + 13 * sinf(u + 0.6f) + 8 * sinf(3 * u + 1.3f) + 4 * sinf(5 * u + 2.0f);
    return 28 + 11 * sinf(2 * u + 1.0f) + 7 * sinf(3 * u + 0.2f) + 3 * sinf(7 * u);
}

static PG_Image *paint_hills(int far)
{
    int H = far ? 90 : 70;
    PG_Image *im = pg_img_new(256, H, 0);
    for (int x = 0; x < 256; x++) {
        float top = (float)H - hill_h((float)x, far);
        for (int y = 0; y < H; y++) {
            float cov = sat((float)y + 0.5f - top + 0.5f);
            if (cov <= 0) continue;
            float t = ((float)y - top) / (float)H;
            uint32_t c = far ? pg_argb_lerp(0xFF7A74C4u, 0xFFB4B8E8u, sat(t * 1.6f)) : pg_argb_lerp(0xFF2FA06Au, 0xFF14684Au, sat(t * 1.4f));
            if (y - top < 2.0f) c = pg_argb_lerp(c, far ? 0xFFD8DCFFu : 0xFF6FE090u, 0.5f);
            im->px[y * 256 + x] = (c & 0x00FFFFFFu) | ((uint32_t)(cov * 255.0f) << 24);
        }
    }
    pg_img_noise(im, 6, 9);
    for (int i = 0; i < 256 * H; i++) if (!(im->px[i] >> 24)) im->px[i] = 0;
    return im;
}

static PG_Image *paint_pine(void)
{
    PG_Image *im = pg_img_new(40, 64, 0);
    pg_img_rect(im, 18, 52, 5, 11, PG_RGB24(0x5A3A20));
    for (int i = 0; i < 4; i++) {
        float y0 = 6 + (float)i * 12.0f, w = 9 + (float)i * 4.0f;
        tri_fill(im, 20, y0, 20 - w - 1.5f, y0 + 20, 20 + w + 1.5f, y0 + 20, PG_RGB24(0x0F4A3A));
        tri_fill(im, 20, y0 + 1.5f, 20 - w, y0 + 19, 20 + w, y0 + 19, PG_RGB24(0x1D7A4C));
        tri_fill(im, 20, y0 + 1.5f, 20 - w, y0 + 19, 20 - w * 0.2f, y0 + 19, PG_ARGB(110, 120, 230, 130));
    }
    return im;
}

static PG_Image *paint_tree(void)
{
    PG_Image *im = pg_img_new(52, 64, 0);
    capsule(im, 26, 62, 26, 34, 6, PG_RGB24(0x5A3A20));
    uint32_t base = PG_RGB24(0x2FAE5C), dark = PG_RGB24(0x0F5A3A), hi = PG_RGB24(0xC8FFC0), out = PG_RGB24(0x0B3A2A);
    sphere(im, 16, 30, 13, base, dark, hi, out);
    sphere(im, 37, 30, 13, base, dark, hi, out);
    sphere(im, 26, 18, 16, base, dark, hi, out);
    sphere(im, 26, 36, 12, base, dark, hi, out);
    return im;
}

static PG_Image *paint_cloud(int v)
{
    PG_Image *im = pg_img_new(128, 56, 0);
    float cx[5] = { 28, 52, 76, 98, 64 }, cy[5] = { 38, 28, 30, 38, 40 }, cr[5] = { 17, 22, 20, 15, 16 };
    if (v) { cx[0] = 24; cx[1] = 48; cx[2] = 78; cx[3] = 104; cy[1] = 34; cr[1] = 18; cr[2] = 22; }
    for (int y = 0; y < 56; y++)
        for (int x = 0; x < 128; x++) {
            float a = 0;
            for (int i = 0; i < 5; i++) a = fmaxf(a, sat(cr[i] - hypotf((float)x - cx[i], (float)y - cy[i]) + 0.5f));
            if (y > 44) a *= sat((52.0f - (float)y) / 8.0f);
            if (a <= 0) continue;
            float t = sat(((float)y - 14.0f) / 36.0f);
            uint32_t c = pg_argb_lerp(0xFFFFFFFFu, 0xFFB8C0E8u, t);
            im->px[y * 128 + x] = (c & 0x00FFFFFFu) | ((uint32_t)(a * 235.0f) << 24);
        }
    return im;
}

static PG_Image *paint_bush(void)
{
    PG_Image *im = pg_img_new(72, 36, 0);
    uint32_t base = PG_RGB24(0x2A9A4A), dark = PG_RGB24(0x0C4A2A), hi = PG_RGB24(0xB0F0A0), out = PG_RGB24(0x083A22);
    sphere(im, 18, 24, 12, base, dark, hi, out);
    sphere(im, 54, 24, 12, base, dark, hi, out);
    sphere(im, 36, 18, 16, base, dark, hi, out);
    return im;
}

static PG_Image *paint_ball(int type)
{
    static const uint32_t base[4] = { 0xFF5A3C, 0x4DA3FF, 0x8A72D0, 0xFFA726 };
    static const uint32_t dark[4] = { 0x8E1022, 0x1B3C9A, 0x2B1C55, 0xA13A0B };
    static const uint32_t hi[4]   = { 0xFFD2B0, 0xD6EEFF, 0xE4DCFF, 0xFFE9A8 };
    static const uint32_t out[4]  = { 0x4A0814, 0x0E2060, 0x160C32, 0x5A1C06 };
    PG_Image *im = pg_img_new(64, 64, 0);
    if (type == 3) {   /* fuse */
        capsule(im, 32, 14, 40, 4, 3.5f, PG_RGB24(0x3A2A20));
    }
    sphere(im, 32, 34, 26, PG_RGB24(base[type]), PG_RGB24(dark[type]), PG_RGB24(hi[type]), PG_RGB24(out[type]));
    if (type == 2) {   /* rivets */
        for (int i = 0; i < 6; i++) {
            float a = (float)i * PG_TAU / 6.0f + 0.5f;
            if (i == 1 || i == 2) continue;
            pg_img_disc(im, 32 + cosf(a) * 21.0f, 34 + sinf(a) * 21.0f, 2.2f, PG_RGB24(0xC8C0E8));
            pg_img_disc(im, 31.5f + cosf(a) * 21.0f, 33.5f + sinf(a) * 21.0f, 1.0f, PG_RGB24(0xFFFFFF));
        }
    }
    if (type == 3) {   /* dark belt */
        for (int y = 52; y < 58; y++)
            for (int x = 8; x < 56; x++) {
                float dx = ((float)x + 0.5f - 32) / 26.0f, dy = ((float)y + 0.5f - 34) / 26.0f;
                if (dx * dx + dy * dy < 0.80f) over(im, x, y, PG_ARGB(150, 50, 20, 10));
            }
        pg_img_disc(im, 40, 4, 3.0f, PG_RGB24(0xFFE060));
        pg_img_disc(im, 40, 4, 1.6f, PG_RGB24(0xFFFFFF));
    }
    return im;
}

static PG_Image *paint_enemy(int kind)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    if (kind == 0) {         /* Bolt: steel robot ball with a visor and an antenna */
        capsule(im, 32, 14, 32, 5, 3.0f, PG_RGB24(0x3C4A66));
        pg_img_disc(im, 32, 4, 3.5f, PG_RGB24(0xFF4A5A));
        pg_img_disc(im, 31, 3, 1.4f, PG_RGB24(0xFFFFFF));
        sphere(im, 32, 36, 25, PG_RGB24(0xB4C2DC), PG_RGB24(0x3C4A66), PG_RGB24(0xFFFFFF), PG_RGB24(0x1C2438));
        for (int y = 26; y < 44; y++)
            for (int x = 8; x < 57; x++) {
                float dx = ((float)x + 0.5f - 32) / 25.0f, dy = ((float)y + 0.5f - 36) / 25.0f;
                float cov = sat((0.98f - sqrtf(dx * dx + dy * dy)) * 25.0f);
                float edge = sat((float)(y - 26) + 0.5f) * sat((float)(44 - y) - 0.5f);
                over(im, x, y, PG_ARGB((int)(cov * edge * 235.0f), 0x18, 0x20, 0x34));
            }
        for (int i = 0; i < 2; i++) { pg_img_disc(im, i ? 54.5f : 9.5f, 36, 2.2f, PG_RGB24(0xE8EEF8)); pg_img_disc(im, i ? 54.0f : 9.0f, 35.5f, 0.9f, PG_RGB24(0x8090A8)); }
    } else if (kind == 1) {  /* Blob: green goo with little ears */
        sphere(im, 14, 14, 8, PG_RGB24(0x7CDB4A), PG_RGB24(0x1F7A2C), PG_RGB24(0xE6FFB0), PG_RGB24(0x0E4A1E));
        sphere(im, 50, 14, 8, PG_RGB24(0x7CDB4A), PG_RGB24(0x1F7A2C), PG_RGB24(0xE6FFB0), PG_RGB24(0x0E4A1E));
        sphere(im, 32, 36, 26, PG_RGB24(0x84E450), PG_RGB24(0x1F8A30), PG_RGB24(0xF0FFC0), PG_RGB24(0x0E4A1E));
        pg_img_disc(im, 20, 52, 4.5f, PG_ARGB(70, 20, 90, 30));
        pg_img_disc(im, 44, 50, 3.5f, PG_ARGB(70, 20, 90, 30));
        pg_img_disc(im, 46, 22, 3.0f, PG_ARGB(60, 20, 90, 30));
    } else {                 /* Boss: purple brute with cream horns */
        for (int i = 0; i < 2; i++) {
            float s = i ? 1.0f : -1.0f;
            tri_fill(im, 32 + s * 24, 3, 32 + s * 14, 20, 32 + s * 28, 24, PG_RGB24(0x5A3A20));
            tri_fill(im, 32 + s * 24, 5, 32 + s * 15, 20, 32 + s * 27, 23, PG_RGB24(0xF7E7C0));
        }
        sphere(im, 32, 36, 26, PG_RGB24(0xB052DC), PG_RGB24(0x4A1470), PG_RGB24(0xF0C8FF), PG_RGB24(0x240838));
        pg_img_disc(im, 32, 52, 10, PG_ARGB(60, 255, 200, 255));
    }
    return im;
}

static PG_Image *paint_crack(int v)
{
    PG_Image *im = pg_img_new(32, 32, 0);
    uint32_t c = PG_ARGB(210, 36, 20, 12);
    float px[3][7][2] = {
        { { 4, 16 }, { 11, 12 }, { 16, 18 }, { 23, 10 }, { 28, 14 }, { 0, 0 }, { 0, 0 } },
        { { 16, 3 }, { 13, 11 }, { 19, 16 }, { 12, 22 }, { 16, 29 }, { 0, 0 }, { 0, 0 } },
        { { 3, 6 }, { 11, 12 }, { 16, 16 }, { 22, 21 }, { 29, 27 }, { 0, 0 }, { 0, 0 } } };
    for (int i = 0; i < 4; i++) pg_img_line(im, px[v][i][0], px[v][i][1], px[v][i + 1][0], px[v][i + 1][1], 1.6f, c);
    pg_img_line(im, px[v][2][0], px[v][2][1], px[v][2][0] + 6, px[v][2][1] + (v == 1 ? -2.0f : 7.0f), 1.2f, c);
    pg_img_line(im, px[v][1][0], px[v][1][1], px[v][1][0] - 4, px[v][1][1] + 6, 1.1f, c);
    return im;
}

static PG_Image *paint_barrel(void)
{
    PG_Image *im = pg_img_new(96, 40, 0);
    for (int x = 0; x < 96; x++) {
        float half = x < 78 ? 12.0f : 12.0f + (float)(x - 78) * 0.30f;
        if (x >= 90) half = 17.0f;
        for (int y = 0; y < 40; y++) {
            float v = ((float)y + 0.5f - 20.0f) / half;
            if (fabsf(v) > 1.0f) continue;
            float cov = sat((half - fabsf((float)y + 0.5f - 20.0f)) + 0.5f);
            float nz = sqrtf(1 - v * v);
            float lam = sat(0.25f + 0.85f * (nz * 0.6f - v * 0.8f));
            uint32_t base = 0xFF6A7898u, dk = 0xFF1E2438u, hi = 0xFFD4E0FFu;
            if ((x >= 16 && x < 28) || (x >= 58 && x < 66) || x >= 86) { base = 0xFFE0A040u; dk = 0xFF6A3A10u; hi = 0xFFFFF0B0u; }
            uint32_t c = pg_argb_lerp(dk, base, lam);
            c = pg_argb_lerp(c, hi, powf(sat(0.8f * nz * 0.6f - v * 0.9f), 6.0f) * 0.6f);
            c = pg_argb_lerp(c, 0xFF10141Cu, sstep(0.82f, 1.0f, fabsf(v)) * 0.9f);
            im->px[y * 96 + x] = (c & 0x00FFFFFFu) | ((uint32_t)(cov * 255.0f) << 24);
        }
    }
    pg_img_rect(im, 28, 8, 1, 24, PG_ARGB(90, 20, 20, 30));
    return im;
}

static PG_Image *paint_wheel(void)
{
    PG_Image *im = pg_img_new(48, 48, 0);
    pg_img_disc(im, 24, 24, 23, PG_RGB24(0x3A2210));
    pg_img_disc(im, 24, 24, 20.5f, PG_RGB24(0xC48A4A));
    pg_img_disc(im, 24, 24, 15, PG_RGB24(0x4A2C14));
    pg_img_disc(im, 24, 24, 13.5f, PG_RGB24(0x8A5A2C));
    for (int i = 0; i < 6; i++) {
        float a = (float)i * PG_TAU / 6.0f + 0.2f;
        pg_img_line(im, 24, 24, 24 + cosf(a) * 14.0f, 24 + sinf(a) * 14.0f, 3.5f, PG_RGB24(0xC48A4A));
    }
    pg_img_disc(im, 24, 24, 6, PG_RGB24(0xE0A040));
    pg_img_disc(im, 23, 23, 2.5f, PG_RGB24(0xFFF0B0));
    pg_img_ring(im, 24, 24, 20, 2.0f, PG_ARGB(110, 255, 230, 170));
    return im;
}

static PG_Image *paint_btn(void)
{
    PG_Image *im = pg_img_new(48, 48, 0);
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 48; x++) {
            float dx = fmaxf(0, fabsf((float)x + 0.5f - 24.0f) - 14.0f), dy = fmaxf(0, fabsf((float)y + 0.5f - 24.0f) - 14.0f);
            float d = sqrtf(dx * dx + dy * dy);
            float cov = sat(10.0f - d + 0.5f);
            if (cov <= 0) continue;
            float t = (float)y / 47.0f;
            uint32_t c = pg_argb_lerp(0xFFFFFFFFu, 0xFFB4B4B4u, t);
            c = pg_argb_lerp(c, 0xFF404040u, sstep(7.0f, 9.5f, d) * 0.85f);
            if (t < 0.4f && d < 6.0f) c = pg_argb_lerp(c, 0xFFFFFFFFu, 0.35f * (0.4f - t) / 0.4f);
            im->px[y * 48 + x] = (c & 0x00FFFFFFu) | ((uint32_t)(cov * 255.0f) << 24);
        }
    return im;
}

static PG_Image *paint_icon_retry(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (float)x + 0.5f - 32.0f, dy = (float)y + 0.5f - 32.0f;
            float d = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);   /* a=0 right, clockwise positive */
            float ring = sat(5.0f - fabsf(d - 19.0f) + 0.5f);
            if (a > -1.45f && a < -0.45f) ring = 0;                    /* gap at the top right */
            if (ring > 0) over(im, x, y, PG_ARGB((int)(ring * 255.0f), 255, 255, 255));
        }
    /* arrow head at the end of the arc, pointing clockwise */
    float ex = 32 + cosf(-0.45f) * 19.0f, ey = 32 + sinf(-0.45f) * 19.0f;
    tri_fill(im, ex + 7.0f, ey + 11.0f, ex - 11.0f, ey - 4.0f, ex + 13.0f, ey - 8.0f, PG_RGB24(0xFFFFFF));
    return im;
}

static PG_Image *paint_icon_grid(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            float x = 12.0f + (float)i * 22.0f, y = 12.0f + (float)j * 22.0f;
            for (int py = 0; py < 20; py++)
                for (int px = 0; px < 20; px++) {
                    float dx = fmaxf(0, fabsf((float)px + 0.5f - 10.0f) - 6.0f), dy = fmaxf(0, fabsf((float)py + 0.5f - 10.0f) - 6.0f);
                    float cov = sat(4.0f - sqrtf(dx * dx + dy * dy) + 0.5f);
                    over(im, (int)x + px, (int)y + py, PG_ARGB((int)(cov * 255.0f), 255, 255, 255));
                }
        }
    return im;
}

static PG_Image *paint_icon_lock(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_ring(im, 32, 24, 12, 5.0f, PG_RGB24(0xFFFFFF));
    pg_img_rect(im, 14, 28, 36, 28, PG_RGB24(0xFFFFFF));
    pg_img_disc(im, 32, 40, 5, PG_RGB24(0x606070));
    pg_img_rect(im, 30, 42, 4, 8, PG_RGB24(0x606070));
    return im;
}

static PG_Image *paint_hand(void)
{
    PG_Image *im = pg_img_new(64, 80, 0);
    uint32_t sk = PG_RGB24(0xF4BE98), ol = PG_RGB24(0x7A4228);
    for (int pass = 0; pass < 2; pass++) {
        uint32_t c = pass ? sk : ol;
        float e = pass ? 0.0f : 3.0f;
        capsule(im, 30, 12, 30, 44, 14 + e, c);                       /* index finger */
        capsule(im, 45, 40, 45, 56, 11 + e, c);                       /* other fingers */
        capsule(im, 17, 54, 24, 46, 11 + e, c);                       /* thumb */
        pg_img_disc(im, 31, 58, 18 + e * 0.5f, c);                    /* palm */
        pg_img_rect(im, 15 - (int)(e * 0.5f), 56, 32 + (int)e, 22, c);
    }
    pg_img_line(im, 27, 8, 27, 34, 3.0f, PG_ARGB(90, 255, 255, 255));
    pg_img_line(im, 44, 52, 44, 66, 1.5f, PG_ARGB(90, 120, 60, 40));
    return im;
}

static PG_Image *paint_disc(int soft)
{
    PG_Image *im = pg_img_new(soft ? 64 : 32, soft ? 64 : 32, 0);
    int s = im->w;
    for (int y = 0; y < s; y++)
        for (int x = 0; x < s; x++) {
            float d = hypotf((float)x + 0.5f - (float)s * 0.5f, (float)y + 0.5f - (float)s * 0.5f) / ((float)s * 0.5f);
            float a = soft ? powf(sat(1.0f - d), 1.7f) : sat(((float)s * 0.5f) * (0.9f - d) + 0.5f);
            im->px[y * s + x] = PG_ARGB((int)(a * 255.0f), 255, 255, 255);
        }
    return im;
}

static PG_Image *paint_ring(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float d = hypotf((float)x + 0.5f - 32.0f, (float)y + 0.5f - 32.0f);
            float a = sat(1.0f - fabsf(d - 28.0f) / 4.0f);
            im->px[y * 64 + x] = PG_ARGB((int)(a * a * 255.0f), 255, 255, 255);
        }
    return im;
}

static PG_Image *paint_star(void)
{
    PG_Image *im = pg_img_new(48, 48, 0);
    pg_img_star(im, 24, 25, 23, 11, 5, -PG_PI * 0.5f, PG_RGB24(0xC8C8C8));
    pg_img_star(im, 24, 25, 20, 9.5f, 5, -PG_PI * 0.5f, PG_RGB24(0xFFFFFF));
    pg_img_star(im, 22, 22, 11, 5, 5, -PG_PI * 0.5f, PG_ARGB(140, 255, 255, 255));
    /* shade the lower half a little so tinted stars look bevelled */
    for (int y = 28; y < 48; y++)
        for (int x = 0; x < 48; x++) {
            uint32_t p = im->px[y * 48 + x];
            if (p >> 24) im->px[y * 48 + x] = (p & 0xFF000000u) | (pg_argb_scale(p, 1.0f - 0.22f * (float)(y - 28) / 20.0f) & 0x00FFFFFFu);
        }
    return im;
}

static PG_Image *paint_eye(void)
{
    PG_Image *im = pg_img_new(32, 32, 0);
    pg_img_disc(im, 16, 16, 15.5f, PG_RGB24(0x40384A));
    pg_img_disc(im, 16, 16, 14.0f, PG_RGB24(0xFFFFFF));
    for (int y = 16; y < 31; y++)
        for (int x = 0; x < 32; x++) {
            float d = hypotf((float)x + 0.5f - 16.0f, (float)y + 0.5f - 16.0f);
            if (d < 14.0f) over(im, x, y, PG_ARGB((int)(sat(((float)y - 16.0f) / 15.0f) * 70.0f), 80, 80, 130));
        }
    return im;
}

int art_init(SDL_Renderer *r)
{
    atlas = pg_img_new(AW, AH, 0);
    if (!atlas) return -1;
    PG_Image *w = pg_img_new(4, 4, 0xFFFFFFFFu);
    add_cell(C_WHITE, w);
    add_cell(C_DISC, paint_disc(0));
    add_cell(C_GLOW, paint_disc(1));
    add_cell(C_RING, paint_ring());
    add_cell(C_STAR, paint_star());
    add_cell(C_EYE, paint_eye());
    add_cell(C_WOOD_H, paint_wood_h());
    add_cell(C_WOOD_V, transpose(paint_wood_h()));
    add_cell(C_STONE, paint_stone());
    add_cell(C_GLASS, paint_glass());
    add_cell(C_ROCK, paint_rock());
    add_cell(C_GROUND, paint_ground());
    add_cell(C_HILL_FAR, paint_hills(1));
    add_cell(C_HILL_MID, paint_hills(0));
    add_cell(C_PINE, paint_pine());
    add_cell(C_TREE, paint_tree());
    add_cell(C_CLOUD0, paint_cloud(0));
    add_cell(C_CLOUD1, paint_cloud(1));
    for (int i = 0; i < 4; i++) add_cell(C_BALL0 + i, paint_ball(i));
    for (int i = 0; i < 3; i++) add_cell(C_EN0 + i, paint_enemy(i));
    for (int i = 0; i < 3; i++) add_cell(C_CRACK0 + i, paint_crack(i));
    add_cell(C_BARREL, paint_barrel());
    add_cell(C_WHEEL, paint_wheel());
    add_cell(C_BTN, paint_btn());
    add_cell(C_I_RETRY, paint_icon_retry());
    add_cell(C_I_GRID, paint_icon_grid());
    add_cell(C_I_LOCK, paint_icon_lock());
    add_cell(C_HAND, paint_hand());
    add_cell(C_BUSH, paint_bush());
    tex_norm = pg_texture_from_image(r, atlas, true);
    tex_add = pg_texture_from_image(r, atlas, true);
    if (!tex_norm || !tex_add) pg_fatal("angry-balls: cannot create the sprite texture");
    SDL_SetTextureBlendMode(tex_norm, SDL_BLENDMODE_BLEND);
    SDL_SetTextureBlendMode(tex_add, SDL_BLENDMODE_ADD);
    pg_img_free(atlas);
    atlas = NULL;
    return 0;
}

void art_free(void)
{
    if (tex_norm) SDL_DestroyTexture(tex_norm);
    if (tex_add) SDL_DestroyTexture(tex_add);
    tex_norm = tex_add = NULL;
}

float art_hill_mid(float x) { return hill_h(x, 0); }
int cell_w(int c) { return cells[c].w; }
int cell_h(int c) { return cells[c].h; }

/* ------------------------------------------------------------------- batch */
void b_begin(void) { nv = ni = 0; }

void b_flush(SDL_Renderer *r, int additive)
{
    if (ni > 0) SDL_RenderGeometry(r, additive ? tex_add : tex_norm, vb, nv, ib, ni);
    nv = ni = 0;
}

static SDL_Color scol(PG_Color c) { SDL_Color s = { c.r, c.g, c.b, c.a }; return s; }

static void lquad(float cx, float cy, float ca, float sa, float x0, float y0, float x1, float y1,
                  float u0, float v0, float u1, float v1, SDL_Color col)
{
    if (nv + 4 > MAXV || ni + 6 > MAXI) return;
    float lx[4] = { x0, x1, x1, x0 }, ly[4] = { y0, y0, y1, y1 };
    float us[4] = { u0, u1, u1, u0 }, vs[4] = { v0, v0, v1, v1 };
    for (int k = 0; k < 4; k++) {
        SDL_Vertex *v = &vb[nv + k];
        v->position.x = cx + lx[k] * ca - ly[k] * sa;
        v->position.y = cy + lx[k] * sa + ly[k] * ca;
        v->tex_coord.x = us[k]; v->tex_coord.y = vs[k];
        v->color = col;
    }
    int *q = &ib[ni];
    q[0] = nv; q[1] = nv + 1; q[2] = nv + 2; q[3] = nv; q[4] = nv + 2; q[5] = nv + 3;
    nv += 4; ni += 6;
}

void b_spr_part(int cell, float fx0, float fy0, float fx1, float fy1, float cx, float cy, float w, float h, float ang, PG_Color c)
{
    const Cell *k = &cells[cell];
    float du = k->u1 - k->u0, dv = k->v1 - k->v0;
    lquad(cx, cy, cosf(ang), sinf(ang), -w * 0.5f, -h * 0.5f, w * 0.5f, h * 0.5f,
          k->u0 + du * fx0, k->v0 + dv * fy0, k->u0 + du * fx1, k->v0 + dv * fy1, scol(c));
}

void b_spr(int cell, float cx, float cy, float w, float h, float ang, PG_Color c)
{
    b_spr_part(cell, 0, 0, 1, 1, cx, cy, w, h, ang, c);
}

void b_nine(int cell, float cx, float cy, float w, float h, float ang, float cs, PG_Color c)
{
    const Cell *k = &cells[cell];
    float du = k->u1 - k->u0, dv = k->v1 - k->v0;
    float dcx = fminf(cs, w * 0.5f), dcy = fminf(cs, h * 0.5f);
    float xs[4] = { -w * 0.5f, -w * 0.5f + dcx, w * 0.5f - dcx, w * 0.5f };
    float ys[4] = { -h * 0.5f, -h * 0.5f + dcy, h * 0.5f - dcy, h * 0.5f };
    float us[4] = { 0, cs / (float)k->w, 1 - cs / (float)k->w, 1 };
    float vs[4] = { 0, cs / (float)k->h, 1 - cs / (float)k->h, 1 };
    float ca = cosf(ang), sa = sinf(ang);
    SDL_Color col = scol(c);
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            if (xs[i + 1] - xs[i] <= 0.01f || ys[j + 1] - ys[j] <= 0.01f) continue;
            lquad(cx, cy, ca, sa, xs[i], ys[j], xs[i + 1], ys[j + 1],
                  k->u0 + du * us[i], k->v0 + dv * vs[j], k->u0 + du * us[i + 1], k->v0 + dv * vs[j + 1], col);
        }
}

void b_grad(float x0, float y0, float x1, float y1, PG_Color top, PG_Color bottom)
{
    if (nv + 4 > MAXV || ni + 6 > MAXI) return;
    const Cell *k = &cells[C_WHITE];
    float u = (k->u0 + k->u1) * 0.5f, v = (k->v0 + k->v1) * 0.5f;
    float px[4] = { x0, x1, x1, x0 }, py[4] = { y0, y0, y1, y1 };
    SDL_Color cc[4] = { scol(top), scol(top), scol(bottom), scol(bottom) };
    for (int i = 0; i < 4; i++) {
        vb[nv + i].position.x = px[i]; vb[nv + i].position.y = py[i];
        vb[nv + i].tex_coord.x = u; vb[nv + i].tex_coord.y = v; vb[nv + i].color = cc[i];
    }
    int *q = &ib[ni];
    q[0] = nv; q[1] = nv + 1; q[2] = nv + 2; q[3] = nv; q[4] = nv + 2; q[5] = nv + 3;
    nv += 4; ni += 6;
}

void b_line(float x0, float y0, float x1, float y1, float thick, PG_Color c)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f) return;
    const Cell *k = &cells[C_WHITE];
    float u = (k->u0 + k->u1) * 0.5f, v = (k->v0 + k->v1) * 0.5f;
    lquad((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, dx / len, dy / len, -len * 0.5f, -thick * 0.5f, len * 0.5f, thick * 0.5f, u, v, u, v, scol(c));
}

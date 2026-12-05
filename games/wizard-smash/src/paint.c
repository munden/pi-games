/* paint.c - every texture is painted here at init (no files). Materials are 128x128:
 * left half (x 0..63, full height) = the sides, right-top 64x64 = the freshly cut / end cap. */
#include "ws.h"
#include <string.h>

static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static float vnoise(float x, float y, uint32_t s)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = (float)(hsh(xi, yi, s) & 1023) / 1023.0f, b = (float)(hsh(xi + 1, yi, s) & 1023) / 1023.0f;
    float c = (float)(hsh(xi, yi + 1, s) & 1023) / 1023.0f, d = (float)(hsh(xi + 1, yi + 1, s) & 1023) / 1023.0f;
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}
static float fbm(float x, float y, uint32_t s) { return vnoise(x, y, s) * 0.55f + vnoise(x * 2, y * 2, s + 1) * 0.30f + vnoise(x * 4, y * 4, s + 2) * 0.15f; }
static inline uint32_t mix(uint32_t a, uint32_t b, float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return pg_argb_lerp(a, b, t); }
static inline void put(PG_Image *im, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = c; }
static inline uint32_t get(PG_Image *im, int x, int y) { return im->px[y * im->w + x]; }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static PG_Tex finish(PG_Image *im, bool ps1) { if (ps1) pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Tex finish_mat(PG_Image *im)
{
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) im->px[(64 + y) * im->w + 64 + x] = im->px[y * im->w + 64 + x];
    return finish(im, true);
}

/* radial rings for end grain / cut caps inside the 64x64 cap square at (64,0) */
static void cap_rings(PG_Image *im, uint32_t a, uint32_t b, uint32_t edge, uint32_t seed, float freq)
{
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (float)x - 31.5f, dy = (float)y - 31.5f, d = sqrtf(dx * dx + dy * dy);
            float w = 0.5f + 0.5f * sinf(d * freq + fbm((float)x * 0.12f, (float)y * 0.12f, seed) * 5.0f);
            uint32_t c = mix(a, b, w);
            c = pg_argb_scale(c, 0.9f + 0.2f * fbm((float)x * 0.3f, (float)y * 0.3f, seed + 9));
            if (x < 2 || y < 2 || x > 61 || y > 61) c = edge;
            put(im, 64 + x, y, c);
        }
}
static void cap_fill(PG_Image *im, uint32_t a, uint32_t b, uint32_t seed, float scale)
{
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = fbm((float)x * scale, (float)y * scale, seed);
            put(im, 64 + x, y, mix(a, b, n));
        }
}

static PG_Tex paint_crate(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.12f, (float)y * 0.9f, 3);
            float streak = 0.5f + 0.5f * sinf((float)y * 1.9f + g * 9.0f);
            uint32_t c = mix(PG_RGB24(0x7a4a22), PG_RGB24(0xc08a4a), g * 0.7f + streak * 0.3f);
            if (y % 21 == 0) c = PG_RGB24(0x3a2210);
            else if (y % 21 == 1) c = pg_argb_scale(c, 1.2f);
            put(im, x, y, c);
        }
    uint32_t dark = PG_RGB24(0x5a3516), hi = PG_RGB24(0x9a6a38);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            bool fr = x < 9 || x > 54 || y < 9 || y > 118;
            if (fr) { uint32_t c = mix(dark, hi, fbm((float)x * 0.3f, (float)y * 0.3f, 7) * 0.8f); if (x == 9 || x == 54 || y == 9 || y == 118) c = PG_RGB24(0x2e1a0c); else if (x == 0 || y == 0) c = hi; put(im, x, y, c); }
        }
    pg_img_line(im, 10, 10, 53, 117, 7.0f, PG_RGB24(0x6a4220));
    pg_img_line(im, 10, 10, 53, 117, 2.0f, PG_RGB24(0x9a6a38));
    static const int nx[8][2] = { {4, 4}, {59, 4}, {4, 123}, {59, 123}, {4, 64}, {59, 64}, {32, 4}, {32, 123} };
    for (int i = 0; i < 8; i++) { pg_img_disc(im, (float)nx[i][0], (float)nx[i][1], 2.2f, PG_RGB24(0xb0b4bc)); pg_img_disc(im, (float)nx[i][0] - 0.6f, (float)nx[i][1] - 0.6f, 0.9f, PG_RGB24(0xf0f0f0)); }
    cap_rings(im, PG_RGB24(0xd4a566), PG_RGB24(0xa8763c), PG_RGB24(0x5a3516), 21, 0.8f);
    return finish_mat(im);
}

static PG_Tex paint_barrel(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int st = x / 6;
            float g = fbm((float)x * 0.15f, (float)y * 0.05f, 11 + (uint32_t)st);
            uint32_t c = mix(PG_RGB24(0x6a3f1e), PG_RGB24(0xb47a3e), g * 0.75f + ((st & 1) ? 0.12f : 0.0f));
            if (x % 6 == 0) c = PG_RGB24(0x2e1a0c);
            put(im, x, y, c);
        }
    for (int b = 0; b < 2; b++) {
        int y0 = b ? 100 : 14;
        for (int y = y0; y < y0 + 13; y++)
            for (int x = 0; x < 64; x++) {
                float k = (y - y0) < 2 ? 1.5f : (y - y0) > 10 ? 0.55f : 0.85f;
                put(im, x, y, pg_argb_scale(mix(PG_RGB24(0x3a4252), PG_RGB24(0x6c7686), fbm((float)x * 0.3f, (float)y * 0.3f, 4)), k));
            }
        for (int x = 4; x < 64; x += 12) { pg_img_disc(im, (float)x, (float)y0 + 6.5f, 2.0f, PG_RGB24(0x9aa4b4)); pg_img_disc(im, (float)x - 0.5f, (float)y0 + 6.0f, 0.8f, PG_RGB24(0xe8eef8)); }
    }
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) if (y < 4 || y > 123) put(im, x, y, pg_argb_scale(get(im, x, y), 0.6f));
    cap_fill(im, PG_RGB24(0x9a6a38), PG_RGB24(0xc99a5c), 31, 0.25f);
    for (int x = 0; x < 64; x += 7) pg_img_rect(im, 64 + x, 4, 1, 56, PG_RGB24(0x4a2c14));
    pg_img_ring(im, 96, 32, 28.5f, 4.0f, PG_RGB24(0x4a5262));
    pg_img_ring(im, 96, 32, 29.5f, 1.0f, PG_RGB24(0x9aa4b4));
    return finish_mat(im);
}

static PG_Tex paint_stone(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.09f, (float)y * 0.07f, 41);
            uint32_t c = mix(PG_RGB24(0x5e6478), PG_RGB24(0xa4aabe), g);
            float flute = 0.5f + 0.5f * cosf((float)x * PG_TAU / 8.0f);
            c = pg_argb_scale(c, 0.78f + 0.3f * flute);
            float moss = fbm((float)x * 0.12f + 5, (float)y * 0.1f, 47) + (float)y / 128.0f * 0.35f;
            if (moss > 0.82f) c = mix(c, PG_RGB24(0x4f8a3a), clampf((moss - 0.82f) * 6, 0, 0.8f));
            float cr = fabsf(vnoise((float)x * 0.12f, (float)y * 0.05f, 53) - 0.5f);
            if (cr < 0.012f) c = pg_argb_scale(c, 0.45f);
            put(im, x, y, c);
        }
    pg_img_rect(im, 0, 0, 64, 4, PG_RGB24(0xb9bfd2));
    pg_img_rect(im, 0, 124, 64, 4, PG_RGB24(0x3c4052));
    cap_fill(im, PG_RGB24(0x8a90a4), PG_RGB24(0xc4c9da), 57, 0.35f);
    return finish_mat(im);
}

static PG_Tex paint_crystal(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int facet = x / 11;
            float fk = 0.62f + 0.38f * (float)(hsh(facet, 3, 9) & 255) / 255.0f;
            float vy = 1.0f - fabsf((float)y - 52.0f) / 80.0f;
            float n = fbm((float)x * 0.15f, (float)y * 0.04f, 71);
            uint32_t c = mix(PG_RGB24(0x7cb8e8), PG_RGB24(0xf2fbff), clampf(vy * 0.8f + n * 0.3f, 0, 1));
            c = pg_argb_scale(c, fk);
            if (x % 11 == 0) c = PG_RGB24(0xffffff);
            put(im, x, y, c);
        }
    for (int i = 0; i < 9; i++) {
        float x0 = (float)(hsh(i, 1, 2) % 64), y0 = (float)(hsh(i, 2, 2) % 128);
        pg_img_line(im, x0, y0, x0 + 6, y0 + 22, 1.6f, PG_ARGB(160, 255, 255, 255));
    }
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (float)x - 31.5f, dy = (float)y - 31.5f, d = sqrtf(dx * dx + dy * dy) / 40.0f;
            float seg = 0.75f + 0.25f * cosf(atan2f(dy, dx) * 6.0f);
            put(im, 64 + x, y, pg_argb_scale(mix(PG_RGB24(0xffffff), PG_RGB24(0x7ac0f0), d), seg));
        }
    return finish_mat(im);
}

static PG_Tex paint_pumpkin(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float rib = 0.5f + 0.5f * sinf((float)x * PG_TAU / 8.0f);
            float g = fbm((float)x * 0.2f, (float)y * 0.05f, 81);
            uint32_t c = mix(PG_RGB24(0xa83e0c), PG_RGB24(0xff9a2a), rib * 0.7f + g * 0.35f);
            float v = 1.0f - fabsf((float)y - 64.0f) / 90.0f;
            c = pg_argb_scale(c, 0.65f + 0.45f * v);
            put(im, x, y, c);
        }
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (float)x - 31.5f, dy = (float)y - 31.5f, d = sqrtf(dx * dx + dy * dy);
            uint32_t c = mix(PG_RGB24(0xffc14a), PG_RGB24(0xe27b1c), d / 36.0f);
            if (d < 5) c = PG_RGB24(0x5a6a22);
            else { float ft = 0.5f + 0.5f * sinf(atan2f(dy, dx) * 14.0f + fbm((float)x * 0.2f, (float)y * 0.2f, 83) * 6.0f); c = pg_argb_scale(c, 0.85f + 0.2f * ft); }
            put(im, 64 + x, y, c);
        }
    return finish_mat(im);
}

static PG_Tex paint_plank(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int pl = x / 16;
            float g = fbm((float)x * 0.5f + (float)pl * 7, (float)y * 0.04f, 91);
            uint32_t c = mix(PG_RGB24(0x4e3d2e), PG_RGB24(0x9a8268), g);
            c = pg_argb_scale(c, 0.85f + 0.15f * (float)(hsh(pl, 1, 3) & 255) / 255.0f);
            if (x % 16 == 0) c = PG_RGB24(0x20160e);
            if (x % 16 == 1) c = pg_argb_scale(c, 1.25f);
            float crk = fabsf(vnoise((float)x * 0.3f, (float)y * 0.08f, 95) - 0.5f);
            if (crk < 0.01f) c = pg_argb_scale(c, 0.5f);
            put(im, x, y, c);
        }
    for (int pl = 0; pl < 4; pl++) for (int k = 0; k < 2; k++) { float yy = k ? 118.0f : 10.0f, xx = (float)pl * 16 + 8; pg_img_disc(im, xx, yy, 2.0f, PG_RGB24(0x8a8f9a)); pg_img_disc(im, xx, yy, 0.8f, PG_RGB24(0xd0d4dc)); }
    cap_rings(im, PG_RGB24(0xb8946a), PG_RGB24(0x866440), PG_RGB24(0x3a281a), 97, 0.7f);
    return finish_mat(im);
}

static PG_Tex paint_urn(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.12f, (float)y * 0.08f, 101);
            uint32_t c = mix(PG_RGB24(0x93401f), PG_RGB24(0xd0693a), g);
            if (y > 44 && y < 96) c = mix(PG_RGB24(0x1f3f86), PG_RGB24(0x3a6ac0), g);
            put(im, x, y, c);
        }
    for (int b = 0; b < 3; b++) {
        int yb = b == 0 ? 22 : b == 1 ? 44 : 96;
        pg_img_rect(im, 0, yb, 64, 4, PG_RGB24(0xe8c25a)); pg_img_rect(im, 0, yb, 64, 1, PG_RGB24(0xfff0a8));
    }
    for (int x = 0; x < 64; x += 8) { pg_img_line(im, (float)x, 30, (float)x + 4, 38, 1.8f, PG_RGB24(0xe8c25a)); pg_img_line(im, (float)x + 4, 38, (float)x + 8, 30, 1.8f, PG_RGB24(0xe8c25a)); }
    for (int x = 4; x < 64; x += 16) for (int y = 56; y < 90; y += 16) { pg_img_ring(im, (float)x + (float)((y / 16) & 1) * 8, (float)y, 5, 1.6f, PG_RGB24(0xf2f6ff)); pg_img_disc(im, (float)x + (float)((y / 16) & 1) * 8, (float)y, 1.6f, PG_RGB24(0xf2f6ff)); }
    cap_fill(im, PG_RGB24(0x7c3516), PG_RGB24(0xb85a2c), 103, 0.3f);
    return finish_mat(im);
}

static PG_Tex paint_brick(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 16, off = (row & 1) ? 16 : 0, bx = (x + off) / 32;
            uint32_t h = hsh(bx, row, 111);
            float g = fbm((float)x * 0.2f, (float)y * 0.2f, 113);
            uint32_t base = mix(PG_RGB24(0x5a5e78), PG_RGB24(0x9a8c88), (float)(h & 255) / 255.0f);
            uint32_t c = pg_argb_scale(mix(base, pg_argb_scale(base, 1.3f), g), 0.85f);
            if (y % 16 == 0 || (x + off) % 32 == 0) c = PG_RGB24(0x2a2c3a);
            else if (y % 16 == 1 || (x + off) % 32 == 1) c = pg_argb_scale(c, 1.25f);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0x7a7c92), PG_RGB24(0xb8b6c0), 117, 0.35f);
    return finish_mat(im);
}

static PG_Tex paint_ice(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.1f, (float)y * 0.1f, 121);
            uint32_t c = mix(PG_RGB24(0x5aa6e6), PG_RGB24(0xd8f4ff), g * 0.8f + (1.0f - (float)y / 128.0f) * 0.25f);
            put(im, x, y, c);
        }
    for (int i = 0; i < 22; i++) {
        float x0 = (float)(hsh(i, 1, 6) % 64), y0 = (float)(hsh(i, 2, 6) % 128), a = (float)(hsh(i, 3, 6) % 628) / 100.0f, l = 8.0f + (float)(hsh(i, 4, 6) % 12);
        pg_img_line(im, x0, y0, x0 + cosf(a) * l, y0 + sinf(a) * l, 1.4f, PG_ARGB(220, 255, 255, 255));
        pg_img_line(im, x0 + cosf(a) * l * 0.5f, y0 + sinf(a) * l * 0.5f, x0 + cosf(a + 0.8f) * l, y0 + sinf(a + 0.8f) * l, 1.0f, PG_ARGB(200, 235, 250, 255));
    }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { float dx = (float)x - 31.5f, dy = (float)y - 31.5f; put(im, 64 + x, y, mix(PG_RGB24(0xffffff), PG_RGB24(0x7ec0f4), sqrtf(dx * dx + dy * dy) / 40.0f)); }
    pg_img_star(im, 96, 32, 20, 4, 6, 0.0f, PG_ARGB(200, 255, 255, 255));
    return finish_mat(im);
}


/* ---------------------------------------------------------------- periodic noise (seamless ground tiles, disc streaks) */
static float pn(float x, float y, int px, int py, uint32_t s)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    int x0 = ((xi % px) + px) % px, x1 = (x0 + 1) % px, y0 = ((yi % py) + py) % py, y1 = (y0 + 1) % py;
    float a = (float)(hsh(x0, y0, s) & 1023) / 1023.0f, b = (float)(hsh(x1, y0, s) & 1023) / 1023.0f;
    float c = (float)(hsh(x0, y1, s) & 1023) / 1023.0f, d = (float)(hsh(x1, y1, s) & 1023) / 1023.0f;
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}
static float pf(float u, float v, int px, int py, uint32_t s)   /* u,v in 0..1 over the tile, wraps */
{
    return pn(u * (float)px, v * (float)py, px, py, s) * 0.55f + pn(u * (float)px * 2, v * (float)py * 2, px * 2, py * 2, s + 1) * 0.30f
         + pn(u * (float)px * 4, v * (float)py * 4, px * 4, py * 4, s + 2) * 0.15f;
}

/* ---------------------------------------------------------------- building materials */
static PG_Tex paint_logwall(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int r = y % 16, row = y / 16;
            float k = sinf(((float)r + 0.5f) / 16.0f * PG_PI);
            float sh = 0.42f + 0.78f * powf(k, 0.75f);
            float gr = fbm((float)x * 0.05f + (float)row * 3.7f, (float)y * 0.4f, 201);
            uint32_t c = mix(PG_RGB24(0x5a3418), PG_RGB24(0xc08044), gr * 0.85f + 0.08f);
            c = pg_argb_scale(c, sh);
            if (r == 0 || r == 15) c = PG_RGB24(0x20120a);
            put(im, x, y, c);
        }
    for (int i = 0; i < 7; i++) {
        float kx = (float)(hsh(i, 5, 17) % 56) + 4, ky = (float)(hsh(i, 6, 17) % 8) * 16 + 8;
        pg_img_disc(im, kx, ky, 3.2f, PG_RGB24(0x3a2010)); pg_img_ring(im, kx, ky, 2.2f, 1.0f, PG_RGB24(0x8a5a30));
    }
    cap_rings(im, PG_RGB24(0xd8aa6c), PG_RGB24(0xa06e3a), PG_RGB24(0x4a2a14), 211, 0.9f);
    return finish_mat(im);
}

static PG_Tex paint_log(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.45f, (float)y * 0.04f, 221);
            uint32_t c = mix(PG_RGB24(0x3c2412), PG_RGB24(0x80563a), g);
            float fr = vnoise((float)x * 0.5f, (float)y * 0.06f, 223);
            if (fr < 0.2f) c = pg_argb_scale(c, 0.55f);
            float roll = 0.65f + 0.35f * sinf(((float)x + 0.5f) / 64.0f * PG_PI * 4.0f + 0.5f);
            put(im, x, y, pg_argb_scale(c, roll + 0.2f));
        }
    cap_rings(im, PG_RGB24(0xe2bc80), PG_RGB24(0xb08046), PG_RGB24(0x3a2412), 227, 1.1f);
    return finish_mat(im);
}

static PG_Tex paint_plaster(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.11f, (float)y * 0.08f, 231);
            uint32_t c = mix(PG_RGB24(0xd9ccb0), PG_RGB24(0xf6eedb), g);
            float trow = 0.5f + 0.5f * sinf((float)y * 0.55f + g * 6.0f);
            c = pg_argb_scale(c, 0.93f + 0.07f * trow);
            if (hsh(x, y, 5) % 41 == 0) c = pg_argb_scale(c, 0.8f);
            float cr = fabsf(vnoise((float)x * 0.07f, (float)y * 0.05f, 233) - 0.5f);
            if (cr < 0.008f) c = pg_argb_scale(c, 0.6f);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0xcfc2a4), PG_RGB24(0xece3cc), 237, 0.3f);
    return finish_mat(im);
}

static PG_Tex paint_timber(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.35f, (float)y * 0.03f, 241);
            uint32_t c = mix(PG_RGB24(0x32200f), PG_RGB24(0x6a4524), g);
            float cr = fabsf(vnoise((float)x * 0.4f, (float)y * 0.05f, 243) - 0.5f);
            if (cr < 0.02f) c = pg_argb_scale(c, 0.55f);
            if (x < 3 || x > 60) c = pg_argb_scale(c, 0.6f);
            else if (x == 3 || x == 4) c = pg_argb_scale(c, 1.25f);
            put(im, x, y, c);
        }
    for (int i = 0; i < 4; i++) { float kx = (float)(hsh(i, 1, 31) % 44) + 10, ky = (float)(hsh(i, 2, 31) % 108) + 10; pg_img_disc(im, kx, ky, 3.0f, PG_RGB24(0x1e1208)); pg_img_ring(im, kx, ky, 4.2f, 1.2f, PG_RGB24(0x7a5230)); }
    for (int k = 0; k < 4; k++) { pg_img_disc(im, 9, 10 + 36.0f * (float)k, 1.6f, PG_RGB24(0x9aa0aa)); pg_img_disc(im, 55, 28 + 36.0f * (float)k, 1.6f, PG_RGB24(0x9aa0aa)); }
    cap_rings(im, PG_RGB24(0xa07848), PG_RGB24(0x70502c), PG_RGB24(0x2a1a0c), 247, 0.8f);
    return finish_mat(im);
}

static PG_Tex paint_shingle(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 16, r = y % 16, off = (row & 1) ? 7 : 0, sx = (x + off) / 14;
            uint32_t h = hsh(sx, row, 251);
            uint32_t base = mix(PG_RGB24(0x5c4636), PG_RGB24(0x9a7c5a), (float)(h & 255) / 255.0f);
            float g = fbm((float)x * 0.3f, (float)y * 0.1f, 253);
            uint32_t c = pg_argb_scale(mix(base, pg_argb_scale(base, 1.25f), g), 0.8f + 0.25f * (float)r / 16.0f);
            if (r >= 13) c = pg_argb_scale(c, 0.45f + 0.1f * (float)(15 - r));
            if ((x + off) % 14 == 0) c = pg_argb_scale(c, 0.4f);
            if (r == 0) c = pg_argb_scale(c, 0.5f);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0x7a6040), PG_RGB24(0xa88a62), 257, 0.3f);
    return finish_mat(im);
}

static PG_Tex paint_thatch(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.5f, (float)y * 0.07f, 261);
            put(im, x, y, mix(PG_RGB24(0x8a6a2a), PG_RGB24(0xe4c76e), g));
        }
    for (int i = 0; i < 260; i++) {
        float x0 = (float)(hsh(i, 1, 41) % 64), y0 = (float)(hsh(i, 2, 41) % 128), l = 5.0f + (float)(hsh(i, 3, 41) % 8);
        uint32_t c = (hsh(i, 4, 41) & 1) ? PG_RGB24(0xf2dc8a) : PG_RGB24(0x7a5a22);
        pg_img_line(im, x0, y0, x0 + 1.3f, y0 + l, 1.1f, c);
    }
    for (int k = 0; k < 4; k++) { int yy = 12 + k * 32; pg_img_rect(im, 0, yy, 64, 3, PG_RGB24(0x4e3a18)); pg_img_rect(im, 0, yy + 3, 64, 1, PG_RGB24(0xb8963e)); }
    cap_fill(im, PG_RGB24(0xc8a850), PG_RGB24(0xe8d088), 267, 0.4f);
    return finish_mat(im);
}

static PG_Tex paint_tile(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 16, r = y % 16, off = (row & 1) ? 8 : 0, cx = (x + off) / 16, lx = (x + off) % 16;
            uint32_t h = hsh(cx, row, 271);
            uint32_t base = mix(PG_RGB24(0x9a3c20), PG_RGB24(0xd9763a), (float)(h & 255) / 255.0f);
            float edge = 12.0f + 3.0f * cosf(((float)lx - 8.0f) / 8.0f * PG_PI * 0.5f);
            uint32_t c = pg_argb_scale(base, 0.75f + 0.35f * (float)r / 16.0f);
            if ((float)r > edge) c = pg_argb_scale(c, 0.35f);
            if (lx == 0) c = pg_argb_scale(c, 0.55f);
            c = pg_argb_scale(c, 0.92f + 0.14f * fbm((float)x * 0.3f, (float)y * 0.3f, 273));
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0xa04424), PG_RGB24(0xd0703a), 277, 0.35f);
    return finish_mat(im);
}

static PG_Tex paint_slate(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 14, r = y % 14, off = (row & 1) ? 9 : 0, cx = (x + off) / 18, lx = (x + off) % 18;
            uint32_t h = hsh(cx, row, 281);
            uint32_t base = mix(PG_RGB24(0x3a4458), PG_RGB24(0x6c7a94), (float)(h & 255) / 255.0f);
            uint32_t c = pg_argb_scale(base, 0.8f + 0.3f * fbm((float)x * 0.25f, (float)y * 0.25f, 283));
            if (r >= 11) c = pg_argb_scale(c, 0.45f);
            if (r == 0) c = pg_argb_scale(c, 1.3f);
            if (lx == 0) c = pg_argb_scale(c, 0.4f);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0x4a566c), PG_RGB24(0x7a88a0), 287, 0.35f);
    return finish_mat(im);
}

static PG_Tex paint_window(void)       /* UV_FIT_Q: the whole window lives in the top-left 64x64 */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    uint32_t frame = PG_RGB24(0xe8dcc0), frame_d = PG_RGB24(0x9a8a6a);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) put(im, x, y, mix(frame, frame_d, fbm((float)x * 0.2f, (float)y * 0.2f, 291) * 0.7f));
    for (int y = 6; y < 58; y++)
        for (int x = 5; x < 59; x++) {
            if (abs(x - 32) <= 1 || abs(y - 32) <= 1) continue;
            float t = (float)y / 64.0f;
            uint32_t c = mix(PG_RGB24(0xc4e4f8), PG_RGB24(0x7ab0e0), t);
            int a = 120 + (int)(30 * fbm((float)x * 0.2f, (float)y * 0.2f, 293));
            float streak = (float)((x + y) % 24);
            if (streak < 3) { c = PG_RGB24(0xffffff); a = 205; }
            put(im, x, y, (c & 0x00FFFFFFu) | ((uint32_t)a << 24));
        }
    pg_img_rect(im, 2, 2, 60, 2, PG_RGB24(0xfff8e4)); pg_img_rect(im, 2, 60, 60, 2, PG_RGB24(0x7a6a4a));
    pg_img_rect(im, 2, 2, 2, 60, PG_RGB24(0xfff8e4)); pg_img_rect(im, 60, 2, 2, 60, PG_RGB24(0x7a6a4a));
    cap_fill(im, PG_RGB24(0xd8ccb0), PG_RGB24(0xf0e6cc), 297, 0.3f);
    return finish_mat(im);
}

static PG_Tex paint_door(void)         /* UV_FIT_HALF */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            int pl = x / 16;
            float g = fbm((float)x * 0.5f + (float)pl * 5, (float)y * 0.04f, 301);
            uint32_t c = mix(PG_RGB24(0x5a3818), PG_RGB24(0xa06c3a), g);
            c = pg_argb_scale(c, 0.85f + 0.15f * (float)(hsh(pl, 3, 5) & 255) / 255.0f);
            if (x % 16 == 0) c = PG_RGB24(0x1c1008); else if (x % 16 == 1) c = pg_argb_scale(c, 1.25f);
            put(im, x, y, c);
        }
    for (int k = 0; k < 2; k++) {
        int yy = k ? 96 : 20;
        pg_img_rect(im, 0, yy, 64, 7, PG_RGB24(0x2a2e38)); pg_img_rect(im, 0, yy, 64, 1, PG_RGB24(0x6a7080));
        for (int x = 6; x < 64; x += 16) { pg_img_disc(im, (float)x, (float)yy + 3.5f, 1.8f, PG_RGB24(0x8a90a0)); }
    }
    pg_img_ring(im, 46, 62, 5, 2.2f, PG_RGB24(0x2a2e38)); pg_img_disc(im, 46, 56, 2.5f, PG_RGB24(0x8a90a0));
    pg_img_rect(im, 0, 0, 64, 3, PG_RGB24(0x2a1808)); pg_img_rect(im, 0, 125, 64, 3, PG_RGB24(0x2a1808));
    cap_fill(im, PG_RGB24(0x7a5028), PG_RGB24(0xa87440), 303, 0.4f);
    return finish_mat(im);
}

static PG_Tex paint_iron(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.15f, (float)y * 0.15f, 311);
            uint32_t c = mix(PG_RGB24(0x252a34), PG_RGB24(0x5c6676), g);
            float rust = fbm((float)x * 0.08f + 3, (float)y * 0.08f, 313);
            if (rust > 0.7f) c = mix(c, PG_RGB24(0x8a4a2a), clampf((rust - 0.7f) * 4, 0, 0.7f));
            if (y % 32 == 0) c = pg_argb_scale(c, 0.45f); else if (y % 32 == 1) c = pg_argb_scale(c, 1.4f);
            put(im, x, y, c);
        }
    for (int y = 8; y < 128; y += 32) for (int x = 8; x < 64; x += 24) { pg_img_disc(im, (float)x, (float)y, 2.0f, PG_RGB24(0x8a92a2)); pg_img_disc(im, (float)x - 0.6f, (float)y - 0.6f, 0.8f, PG_RGB24(0xe0e6f0)); }
    cap_fill(im, PG_RGB24(0x5a6272), PG_RGB24(0x8a94a6), 317, 0.3f);
    return finish_mat(im);
}

static PG_Tex paint_grate(void)        /* UV_FIT_HALF, see-through between the bars */
{
    PG_Image *im = pg_img_new(128, 128, 0x00000000u);
    for (int x = 4; x < 64; x += 14) {
        for (int y = 0; y < 128; y++) {
            float k = 0.6f + 0.4f * (float)((x / 14) % 2 ? 1 : 0.8f);
            for (int dx = 0; dx < 5; dx++) { uint32_t c = dx == 0 ? PG_RGB24(0x8a92a4) : dx == 4 ? PG_RGB24(0x1c2028) : mix(PG_RGB24(0x2e3440), PG_RGB24(0x606a7c), k * 0.6f); put(im, x + dx, y, c); }
        }
    }
    for (int k = 0; k < 4; k++) { int yy = 10 + k * 36; pg_img_rect(im, 0, yy, 64, 5, PG_RGB24(0x3a4252)); pg_img_rect(im, 0, yy, 64, 1, PG_RGB24(0x9aa2b4)); pg_img_rect(im, 0, yy + 4, 64, 1, PG_RGB24(0x1c2028)); }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) put(im, 64 + x, y, mix(PG_RGB24(0x3a4252), PG_RGB24(0x7a869c), fbm((float)x * 0.3f, (float)y * 0.3f, 321)));
    return finish_mat(im);
}

static PG_Tex paint_hay(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.07f, (float)y * 0.5f, 331);
            put(im, x, y, mix(PG_RGB24(0xa07c2c), PG_RGB24(0xf0d078), g));
        }
    for (int i = 0; i < 300; i++) {
        float x0 = (float)(hsh(i, 1, 51) % 64), y0 = (float)(hsh(i, 2, 51) % 128), l = 6.0f + (float)(hsh(i, 3, 51) % 10);
        pg_img_line(im, x0, y0, x0 + l, y0 + 1.0f, 1.0f, (hsh(i, 4, 51) & 1) ? PG_RGB24(0xfce89a) : PG_RGB24(0x80601c));
    }
    for (int k = 0; k < 2; k++) { int xx = k ? 48 : 12; pg_img_rect(im, xx, 0, 4, 128, PG_RGB24(0x5a4018)); pg_img_rect(im, xx, 0, 1, 128, PG_RGB24(0x9a7a30)); }
    cap_fill(im, PG_RGB24(0xc8a448), PG_RGB24(0xf0d884), 337, 0.5f);
    return finish_mat(im);
}

static PG_Tex paint_awning(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            bool red = (x / 8) & 1;
            uint32_t c = red ? PG_RGB24(0xc83030) : PG_RGB24(0xf2ecd8);
            float fold = 0.82f + 0.18f * sinf((float)y * 0.28f + (float)x * 0.12f);
            c = pg_argb_scale(c, fold * (0.93f + 0.1f * fbm((float)x * 0.4f, (float)y * 0.4f, 341)));
            if (x % 8 == 0) c = pg_argb_scale(c, 0.75f);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0xe8e0cc), PG_RGB24(0xc8c0a8), 347, 0.4f);
    return finish_mat(im);
}

static PG_Tex paint_books(void)        /* UV_FIT_Q: a book spine; tint picks the colour */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) put(im, x, y, pg_argb_scale(mix(PG_RGB24(0xa8a8a8), PG_RGB24(0xe0e0e0), fbm((float)x * 0.3f, (float)y * 0.3f, 351)), 0.9f));
    for (int k = 0; k < 2; k++) { int yy = k ? 46 : 8; pg_img_rect(im, 0, yy, 64, 5, PG_RGB24(0xe8c04a)); pg_img_rect(im, 0, yy + 7, 64, 2, PG_RGB24(0xe8c04a)); }
    pg_img_rect(im, 14, 20, 36, 22, PG_RGB24(0xf2e6c4)); pg_img_frame(im, 14, 20, 36, 22, 2, PG_RGB24(0x7a5a20));
    pg_img_star(im, 32, 31, 7, 3, 5, 0.0f, PG_RGB24(0x7a2a2a));
    pg_img_rect(im, 0, 0, 3, 64, PG_RGB24(0x808080)); pg_img_rect(im, 61, 0, 3, 64, PG_RGB24(0x808080));
    cap_fill(im, PG_RGB24(0xe8dcc0), PG_RGB24(0xf6f0e0), 357, 0.5f);
    return finish_mat(im);
}

static PG_Tex paint_sack(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            bool w = ((x / 2) + (y / 2)) & 1;
            uint32_t c = mix(PG_RGB24(0xa88a5a), PG_RGB24(0xd6bc8a), fbm((float)x * 0.12f, (float)y * 0.12f, 361));
            put(im, x, y, w ? c : pg_argb_scale(c, 0.82f));
        }
    pg_img_rect(im, 0, 0, 64, 14, PG_RGB24(0x7a6038)); pg_img_rect(im, 0, 10, 64, 4, PG_RGB24(0x4a381c));
    cap_fill(im, PG_RGB24(0xa88a5a), PG_RGB24(0xd0b684), 367, 0.5f);
    return finish_mat(im);
}

static PG_Tex paint_snow(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.09f, (float)y * 0.09f, 371);
            uint32_t c = mix(PG_RGB24(0xc4d6ee), PG_RGB24(0xffffff), g * 0.9f + 0.15f);
            if (hsh(x, y, 9) % 53 == 0) c = PG_RGB24(0xffffff);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0xd8e6f8), PG_RGB24(0xffffff), 377, 0.3f);
    return finish_mat(im);
}

static PG_Tex paint_banner(void)       /* UV_FIT_HALF: hanging cloth with a crest, swallow-tail cut at the bottom */
{
    PG_Image *im = pg_img_new(128, 128, 0x00000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float cx = fabsf((float)x - 31.5f) / 31.5f;
            if ((float)y > 105.0f + cx * 22.0f) continue;
            float fold = 0.78f + 0.22f * sinf((float)x * 0.45f + fbm((float)x * 0.1f, (float)y * 0.05f, 381) * 3.0f);
            put(im, x, y, pg_argb_scale(mix(PG_RGB24(0x8a1428), PG_RGB24(0xc8283c), (float)y / 128.0f), fold));
        }
    pg_img_rect(im, 0, 0, 64, 6, PG_RGB24(0xe0b84a)); pg_img_rect(im, 0, 6, 64, 1, PG_RGB24(0x7a5a18));
    pg_img_rect(im, 3, 0, 2, 100, PG_RGB24(0xe0b84a)); pg_img_rect(im, 59, 0, 2, 100, PG_RGB24(0xe0b84a));
    pg_img_disc(im, 32, 52, 15, PG_RGB24(0xe0b84a)); pg_img_disc(im, 32, 52, 12, PG_RGB24(0x8a1428));
    pg_img_star(im, 32, 52, 12, 5, 5, 0.0f, PG_RGB24(0xf6dc78));
    cap_fill(im, PG_RGB24(0x8a1428), PG_RGB24(0xc8283c), 387, 0.4f);
    return finish_mat(im);
}

static PG_Tex paint_goldmat(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.12f, (float)y * 0.12f, 391);
            uint32_t c = mix(PG_RGB24(0x8a5a10), PG_RGB24(0xffe27a), 0.5f + 0.5f * sinf((float)x * 0.35f + (float)y * 0.12f + g * 3.0f));
            if (y % 24 == 0) c = PG_RGB24(0x5a3a08); else if (y % 24 == 1) c = PG_RGB24(0xfff2b0);
            put(im, x, y, c);
        }
    cap_fill(im, PG_RGB24(0xd8aa30), PG_RGB24(0xffe27a), 397, 0.4f);
    return finish_mat(im);
}

static PG_Tex paint_leaf(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) put(im, x, y, mix(PG_RGB24(0x1e5a24), PG_RGB24(0x56b04a), fbm((float)x * 0.14f, (float)y * 0.14f, 401)));
    for (int i = 0; i < 70; i++) {
        float x0 = (float)(hsh(i, 1, 61) % 64), y0 = (float)(hsh(i, 2, 61) % 128), a = (float)(hsh(i, 3, 61) % 628) / 100.0f;
        pg_img_line(im, x0, y0, x0 + cosf(a) * 6, y0 + sinf(a) * 6, 2.6f, (hsh(i, 4, 61) & 1) ? PG_RGB24(0x7ad060) : PG_RGB24(0x1a4a20));
    }
    cap_fill(im, PG_RGB24(0x2e7a30), PG_RGB24(0x6ac05a), 407, 0.4f);
    return finish_mat(im);
}

/* ---------------------------------------------------------------- ground and scenery (64x64, seamless) */
static PG_Image *tile64(void) { return pg_img_new(64, 64, 0xFF000000u); }
#define FOR64 for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++)
#define U64 ((float)x / 64.0f)
#define V64 ((float)y / 64.0f)

static PG_Tex paint_grass(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 4, 4, 411), h = pf(U64, V64, 8, 8, 413);
        uint32_t c = mix(PG_RGB24(0x2f6a2a), PG_RGB24(0x68b84a), g * 0.8f + h * 0.3f);
        if (hsh(x, y, 3) % 23 == 0) c = pg_argb_scale(c, 1.3f); else if (hsh(x, y, 4) % 17 == 0) c = pg_argb_scale(c, 0.7f);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_cobble(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float best = 1e9f, second = 1e9f; uint32_t id = 0;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
            int cx = (x / 11) + i, cy = (y / 11) + j;
            uint32_t h = hsh(((cx % 6) + 6) % 6, ((cy % 6) + 6) % 6, 421);
            float px = (float)cx * 11.0f + 2.0f + (float)(h & 7), py = (float)cy * 11.0f + 2.0f + (float)((h >> 4) & 7);
            float d = sqrtf(((float)x - px) * ((float)x - px) + ((float)y - py) * ((float)y - py));
            if (d < best) { second = best; best = d; id = h; } else if (d < second) second = d;
        }
        uint32_t c = mix(PG_RGB24(0x5a5a68), PG_RGB24(0xa8a4a0), (float)((id >> 8) & 255) / 255.0f);
        c = pg_argb_scale(c, 0.8f + 0.3f * pf(U64, V64, 8, 8, 423));
        float edge = second - best;
        if (edge < 1.6f) c = PG_RGB24(0x24222c); else if (edge < 3.0f) c = pg_argb_scale(c, 0.78f + 0.08f * edge);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_dirt(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 4, 4, 431);
        uint32_t c = mix(PG_RGB24(0x5a4028), PG_RGB24(0x9a7a50), g);
        if (hsh(x, y, 7) % 29 == 0) c = PG_RGB24(0x3a2a1a); else if (hsh(x, y, 8) % 31 == 0) c = PG_RGB24(0xb8a07a);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_flag(void)
{
    PG_Image *im = tile64();
    FOR64 {
        int cx = x / 32, cy = y / 32; uint32_t h = hsh(cx, cy, 441);
        float g = pf(U64, V64, 4, 4, 443);
        uint32_t c = mix(PG_RGB24(0x4a4c60), PG_RGB24(0x8a8ea6), g * 0.7f + (float)(h & 63) / 255.0f);
        float moss = pf(U64, V64, 8, 8, 447);
        if (moss > 0.62f) c = mix(c, PG_RGB24(0x3f7a4a), clampf((moss - 0.62f) * 5, 0, 0.7f));
        if (x % 32 < 2 || y % 32 < 2) c = PG_RGB24(0x1a1c28); else if (x % 32 == 2 || y % 32 == 2) c = pg_argb_scale(c, 1.25f);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_dock(void)
{
    PG_Image *im = tile64();
    FOR64 {
        int pl = y / 16; float g = fbm((float)x * 0.08f + (float)pl * 9, (float)y * 0.5f, 451);
        uint32_t c = mix(PG_RGB24(0x4a3a2c), PG_RGB24(0x8a7258), g);
        c = pg_argb_scale(c, 0.85f + 0.2f * (float)(hsh(pl, (x + (pl & 1) * 16) / 32, 5) & 255) / 255.0f);
        if (y % 16 < 2) c = PG_RGB24(0x1e160e); else if (y % 16 == 2) c = pg_argb_scale(c, 1.25f);
        if ((x + (pl & 1) * 16) % 32 == 0) c = pg_argb_scale(c, 0.5f);
        put(im, x, y, c);
    }
    for (int pl = 0; pl < 4; pl++) for (int k = 0; k < 2; k++) put(im, 6 + k * 52, pl * 16 + 8, PG_RGB24(0xa0a6b0));
    return finish(im, true);
}
static PG_Tex paint_snowg(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 4, 4, 461);
        uint32_t c = mix(PG_RGB24(0xb4c8e6), PG_RGB24(0xfafcff), g * 0.9f + 0.1f);
        if (hsh(x, y, 11) % 37 == 0) c = PG_RGB24(0xffffff); else if (hsh(x, y, 12) % 41 == 0) c = PG_RGB24(0x9ab4dc);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_water(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 4, 8, 471), w = sinf((V64 * 8.0f + g * 2.0f) * PG_TAU);
        uint32_t c = mix(PG_RGB24(0x1c4a8a), PG_RGB24(0x4a9ad8), 0.5f + 0.5f * w * 0.6f + (g - 0.5f) * 0.5f);
        if (w > 0.93f) c = mix(c, PG_RGB24(0xe8f6ff), 0.7f);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_wheat(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 12, 3, 481);
        uint32_t c = mix(PG_RGB24(0x9a7a28), PG_RGB24(0xe8c85a), g);
        if (hsh(x, y, 13) % 19 == 0) c = PG_RGB24(0xfce48a); else if (x % 4 == 0) c = pg_argb_scale(c, 0.82f);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_rockg(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 4, 4, 491), strata = 0.5f + 0.5f * sinf(V64 * PG_TAU * 3.0f + g * 4.0f);
        uint32_t c = mix(PG_RGB24(0x4a4a5a), PG_RGB24(0x9a9aa8), g * 0.7f + strata * 0.3f);
        if (hsh(x, y, 14) % 43 == 0) c = pg_argb_scale(c, 0.6f);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_floorw(void)
{
    PG_Image *im = tile64();
    FOR64 {
        int pl = x / 16; float g = fbm((float)x * 0.5f + (float)pl * 7, (float)y * 0.05f, 501);
        uint32_t c = mix(PG_RGB24(0x5a3c22), PG_RGB24(0xa07848), g);
        c = pg_argb_scale(c, 0.85f + 0.2f * (float)(hsh(pl, y / 32, 6) & 255) / 255.0f);
        if (x % 16 < 1) c = PG_RGB24(0x20140a); else if (x % 16 == 1) c = pg_argb_scale(c, 1.2f);
        if (y % 32 == 0) c = pg_argb_scale(c, 0.5f);
        put(im, x, y, c);
    }
    return finish(im, true);
}
static PG_Tex paint_pine(void)
{
    PG_Image *im = tile64();
    FOR64 {
        float g = pf(U64, V64, 4, 4, 511);
        uint32_t c = mix(PG_RGB24(0x143a2a), PG_RGB24(0x2c7a48), g);
        if ((y % 16) > 11) c = pg_argb_scale(c, 0.6f);
        if (hsh(x, y, 15) % 11 == 0) c = pg_argb_scale(c, 1.3f);
        put(im, x, y, c);
    }
    return finish(im, true);
}

static PG_Tex paint_win(void)           /* distant lit window: 32x32, tinted per prop */
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        uint32_t c = mix(PG_RGB24(0xffeeb0), PG_RGB24(0xe8b860), (float)y / 32.0f);
        if (x < 3 || x > 28 || y < 3 || y > 28 || (x >= 15 && x <= 16) || (y >= 15 && y <= 16)) c = PG_RGB24(0x5a4028);
        im->px[y * 32 + x] = c;
    }
    return finish(im, true);
}

/* ---------------------------------------------------------------- black hole */
/* accretion disc: u runs round the ring (seamless), v runs from the hot inner edge (0) to the cool rim (1).
 * White-yellow -> orange -> deep red, streaky along u. Three concentric rings sample thirds of v. */
static PG_Tex paint_disc(void)
{
    PG_Image *im = pg_img_new(128, 96, 0x00000000u);
    for (int y = 0; y < 96; y++)
        for (int x = 0; x < 128; x++) {
            float u = ((float)x + 0.5f) / 128.0f, v = ((float)y + 0.5f) / 96.0f;
            float s1 = pn(u * 8, v * 70, 8, 70, 521), s2 = pn(u * 16, v * 36, 16, 36, 523), s3 = pn(u * 4, v * 14, 4, 14, 527);
            float streak = 0.25f + 0.85f * (s1 * 0.5f + s2 * 0.35f + s3 * 0.35f);
            float t = powf(1.0f - v, 0.8f);
            float r, g, b;
            if (t > 0.72f)      { float k = (t - 0.72f) / 0.28f; r = 255; g = 218 + 37 * k; b = 130 + 110 * k; }
            else if (t > 0.40f) { float k = (t - 0.40f) / 0.32f; r = 255; g = 130 + 88 * k; b = 36 + 94 * k; }
            else if (t > 0.12f) { float k = (t - 0.12f) / 0.28f; r = 190 + 65 * k; g = 50 + 80 * k; b = 14 + 22 * k; }
            else                { float k = t / 0.12f; r = 70 + 120 * k; g = 14 + 36 * k; b = 8 + 6 * k; }
            float lum = clampf(streak * (0.8f + 0.75f * t) + 0.1f * t, 0, 1.25f);
            float a_in = clampf(v / 0.07f, 0, 1), a_out = clampf((1.0f - v) / 0.22f, 0, 1);
            float a = a_in * a_out * clampf(0.35f + streak * 0.8f, 0, 1);
            uint32_t R = (uint32_t)clampf(r * lum, 0, 255), G = (uint32_t)clampf(g * lum, 0, 255), B = (uint32_t)clampf(b * lum, 0, 255);
            im->px[y * 128 + x] = PG_ARGB((uint32_t)(a * 255.0f), R, G, B);
        }
    return finish(im, false);
}
/* glow ring for the horizon: nothing inside r<0.26 (the event horizon), warm bloom falling off outside */
static PG_Tex paint_halo(void)
{
    PG_Image *im = pg_img_new(96, 96, 0x00000000u);
    for (int y = 0; y < 96; y++)
        for (int x = 0; x < 96; x++) {
            float dx = ((float)x + 0.5f) / 48.0f - 1, dy = ((float)y + 0.5f) / 48.0f - 1, d = sqrtf(dx * dx + dy * dy);
            float inner = clampf((d - 0.255f) / 0.07f, 0, 1); inner = inner * inner * (3 - 2 * inner);
            float f = clampf(1.0f - (d - 0.3f) / 0.7f, 0, 1);
            float a = inner * f * f;
            im->px[y * 96 + x] = PG_ARGB((uint32_t)(a * 255.0f), 255, 176, 96);
        }
    return finish(im, false);
}
static PG_Tex paint_radial(int sz, uint32_t inner, uint32_t outer, float pow_)
{
    PG_Image *im = pg_img_new(sz, sz, 0);
    for (int y = 0; y < sz; y++)
        for (int x = 0; x < sz; x++) {
            float dx = ((float)x + 0.5f) / (float)sz * 2 - 1, dy = ((float)y + 0.5f) / (float)sz * 2 - 1, d = sqrtf(dx * dx + dy * dy);
            float a = clampf(1.0f - d, 0, 1); a = powf(a, pow_);
            uint32_t c = mix(outer, inner, a);
            c = (c & 0x00FFFFFFu) | ((uint32_t)(a * 255.0f) << 24);
            im->px[y * sz + x] = c;
        }
    return finish(im, false);
}

static PG_Tex paint_ringtex(void)
{
    PG_Image *im = pg_img_new(128, 128, 0);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float dx = ((float)x + 0.5f) / 64.0f - 1, dy = ((float)y + 0.5f) / 64.0f - 1, d = sqrtf(dx * dx + dy * dy);
            float a = 1.0f - fabsf(d - 0.8f) / 0.18f; a = clampf(a, 0, 1); a = a * a;
            im->px[y * 128 + x] = PG_ARGB((uint32_t)(a * 255.0f), 255, 255, 255);
        }
    return finish(im, false);
}

static PG_Tex paint_swirl(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = (float)x / 64.0f, v = (float)y / 64.0f;
            float tube = sinf(v * PG_PI);
            float st = 0.5f + 0.5f * sinf(u * PG_TAU * 7.0f + v * 6.0f + fbm(u * 8, v * 8, 151) * 5.0f);
            float k = clampf(tube * (0.35f + 0.65f * st), 0, 1);
            uint32_t c = mix(PG_RGB24(0x5a1a9a), PG_RGB24(0xffb04a), k);
            c = pg_argb_scale(c, 0.35f + 0.9f * k);
            im->px[y * 64 + x] = c;
        }
    return finish(im, false);
}

static PG_Tex paint_cloth(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float fold = 0.5f + 0.5f * sinf((float)x * 0.7f + fbm((float)x * 0.1f, (float)y * 0.05f, 161) * 4);
            im->px[y * 64 + x] = pg_argb_scale(mix(PG_RGB24(0x241046), PG_RGB24(0x5a2ea0), fold), 0.8f + 0.2f * fbm((float)x * 0.3f, (float)y * 0.3f, 163));
        }
    pg_img_rect(im, 0, 0, 64, 5, PG_RGB24(0xd8b04a));
    pg_img_rect(im, 0, 59, 64, 5, PG_RGB24(0xd8b04a));
    for (int i = 0; i < 4; i++) pg_img_star(im, 10.0f + 15.0f * (float)i, 32, 4, 1.6f, 5, 0, PG_RGB24(0xf6e090));
    return finish(im, true);
}

static PG_Tex paint_gold(void)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) im->px[y * 32 + x] = mix(PG_RGB24(0x8a5a12), PG_RGB24(0xffe27a), 0.5f + 0.5f * sinf((float)x * 0.5f + (float)y * 0.2f + fbm((float)x * 0.2f, (float)y * 0.2f, 171) * 3));
    return finish(im, true);
}

static PG_Tex paint_lava(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = fbm((float)x * 0.12f, (float)y * 0.12f, 181);
            float crack = 1.0f - clampf(fabsf(n - 0.5f) * 9.0f, 0, 1);
            uint32_t c = mix(PG_RGB24(0x7a1408), PG_RGB24(0xff5a14), n);
            c = mix(c, PG_RGB24(0xffe27a), crack * crack);
            im->px[y * 64 + x] = c;
        }
    return finish(im, false);
}

static PG_Tex paint_steel(void)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) im->px[y * 32 + x] = mix(PG_RGB24(0x7a8aa8), PG_RGB24(0xe8f4ff), 0.5f + 0.5f * sinf((float)y * 0.6f + fbm((float)x * 0.2f, (float)y * 0.2f, 191) * 2));
    return finish(im, true);
}

/* --------------------------------------------------------------------- icons */
static void medallion(PG_Image *im, uint32_t accent)
{
    pg_img_disc(im, 52, 52, 51, PG_ARGB(255, 10, 8, 22));
    pg_img_gradient_radial(im, 52, 52, 46, PG_ARGB(255, 52, 44, 92), PG_ARGB(255, 14, 10, 30));
    pg_img_ring(im, 52, 52, 48, 4.5f, accent);
    pg_img_ring(im, 52, 52, 43, 1.5f, PG_ARGB(180, 255, 255, 255));
    pg_img_ring(im, 52, 52, 51, 2.0f, PG_ARGB(160, (accent >> 16) & 255, (accent >> 8) & 255, accent & 255));
}

static SDL_Texture *icon_ice(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(104, 104, 0);
    uint32_t ac = PG_RGB24(0x7fd8ff); medallion(im, ac);
    for (int i = 0; i < 6; i++) {
        float a = (float)i / 6.0f * PG_TAU + 0.5236f, c = cosf(a), s = sinf(a);
        pg_img_line(im, 52, 52, 52 + c * 33, 52 + s * 33, 4.2f, PG_RGB24(0xc8f0ff));
        for (int k = 0; k < 2; k++) {
            float d = 14.0f + 9.0f * (float)k, bx = 52 + c * d, by = 52 + s * d;
            pg_img_line(im, bx, by, bx + cosf(a + 0.9f) * (11 - 3.0f * (float)k), by + sinf(a + 0.9f) * (11 - 3.0f * (float)k), 2.8f, PG_RGB24(0xa8e4ff));
            pg_img_line(im, bx, by, bx + cosf(a - 0.9f) * (11 - 3.0f * (float)k), by + sinf(a - 0.9f) * (11 - 3.0f * (float)k), 2.8f, PG_RGB24(0xa8e4ff));
        }
    }
    pg_img_disc(im, 52, 52, 6, PG_RGB24(0xffffff));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_fire(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0xff8a2a));
    static const float fx[8][3] = { {52, 70, 22}, {45, 60, 17}, {58, 58, 16}, {47, 47, 12}, {56, 45, 11}, {50, 36, 8}, {55, 31, 6}, {52, 24, 4} };
    for (int i = 0; i < 8; i++) pg_img_disc(im, fx[i][0], fx[i][1], fx[i][2], PG_RGB24(0xe8321c));
    for (int i = 0; i < 8; i++) pg_img_disc(im, fx[i][0], fx[i][1] + 3, fx[i][2] * 0.72f, PG_RGB24(0xff8a1c));
    for (int i = 0; i < 4; i++) pg_img_disc(im, fx[i][0], fx[i][1] + 7, fx[i][2] * 0.45f, PG_RGB24(0xffe27a));
    pg_img_disc(im, 52, 72, 6, PG_RGB24(0xffffff));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_cut(SDL_Renderer *r)       /* a glowing energy crescent: the "blade" */
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0x8ff0ff));
    for (int i = 0; i < 28; i++) {
        float t = (float)i / 27.0f, a = -0.9f + t * 1.8f;
        float cx = 52 - 30 + cosf(a) * 46, cy = 52 + sinf(a) * 46, w = 3.0f + 9.0f * sinf(t * PG_PI);
        pg_img_disc(im, cx, cy, w + 3, PG_ARGB(70, 120, 240, 255));
        pg_img_disc(im, cx, cy, w, PG_RGB24(0xc8faff));
        pg_img_disc(im, cx, cy, w * 0.5f, PG_RGB24(0xffffff));
    }
    pg_img_star(im, 78, 28, 9, 3, 4, 0.0f, PG_RGB24(0xffe27a)); pg_img_star(im, 28, 78, 7, 2.5f, 4, 0.4f, PG_RGB24(0xffe27a));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_hole(SDL_Renderer *r)      /* dark orb + photon ring + tilted hot disc: a tiny Gargantua */
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0xb06bff));
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            pg_img_disc(im, 52, 52, 15, PG_RGB24(0x000000));
            pg_img_ring(im, 52, 52, 16.5f, 2.2f, PG_RGB24(0xfff0c0));
            for (int i = 0; i < 40; i++) { float a = PG_PI * 1.15f + (float)i / 39.0f * PG_PI * 0.7f; pg_img_disc(im, 52 + cosf(a) * 21, 52 + sinf(a) * 21, 1.6f, PG_RGB24(0xffb050)); }
            for (int i = 0; i < 40; i++) { float a = PG_PI * 0.2f + (float)i / 39.0f * PG_PI * 0.6f; pg_img_disc(im, 52 + cosf(a) * 19, 52 + sinf(a) * 19, 1.1f, PG_RGB24(0xff8a30)); }
        }
        for (int i = 0; i < 90; i++) {
            float a = (float)i / 90.0f * PG_TAU, sn = sinf(a);
            if ((pass == 0) != (sn < 0)) continue;
            for (int k = 0; k < 3; k++) {
                float rad = 23.0f + 7.0f * (float)k, e = 0.22f;
                uint32_t col = k == 0 ? PG_RGB24(0xfff2c0) : k == 1 ? PG_RGB24(0xffb04a) : PG_RGB24(0xe0501c);
                pg_img_disc(im, 52 + cosf(a) * rad * 1.35f, 52 + sn * rad * e * 1.35f, 3.1f - 0.5f * (float)k, col);
            }
        }
    }
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_area(SDL_Renderer *r)      /* a little house and a forward arrow: "next place" */
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0x7fe07a));
    pg_img_rect(im, 36, 56, 30, 22, PG_RGB24(0xe8dcc0)); pg_img_frame(im, 36, 56, 30, 22, 2, PG_RGB24(0x7a5a38));
    pg_img_line(im, 31, 56, 51, 38, 6, PG_RGB24(0xc8503a)); pg_img_line(im, 71, 56, 51, 38, 6, PG_RGB24(0xc8503a));
    pg_img_rect(im, 47, 64, 8, 14, PG_RGB24(0x7a4a22)); pg_img_rect(im, 38, 60, 6, 6, PG_RGB24(0x9ad4f0));
    pg_img_line(im, 62, 30, 86, 30, 5, PG_RGB24(0x9af09a)); pg_img_line(im, 86, 30, 77, 21, 5, PG_RGB24(0x9af09a)); pg_img_line(im, 86, 30, 77, 39, 5, PG_RGB24(0x9af09a));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

void paint_all(SDL_Renderer *r, Tex *t)
{
    memset(t, 0, sizeof *t);
    PG_Tex *m = t->t;
    m[M_CRATE] = paint_crate();   m[M_BARREL] = paint_barrel(); m[M_STONE] = paint_stone();
    m[M_CRYSTAL] = paint_crystal(); m[M_PUMPKIN] = paint_pumpkin();
    m[M_PLANK] = paint_plank();   m[M_URN] = paint_urn();       m[M_BRICK] = paint_brick();
    m[M_ICE] = paint_ice();
    m[M_LOGWALL] = paint_logwall(); m[M_LOG] = paint_log(); m[M_PLASTER] = paint_plaster(); m[M_TIMBER] = paint_timber();
    m[M_SHINGLE] = paint_shingle(); m[M_THATCH] = paint_thatch(); m[M_TILE] = paint_tile(); m[M_SLATE] = paint_slate();
    m[M_WINDOW] = paint_window(); m[M_DOOR] = paint_door(); m[M_IRON] = paint_iron(); m[M_GRATE] = paint_grate();
    m[M_HAY] = paint_hay(); m[M_AWNING] = paint_awning(); m[M_BOOKS] = paint_books(); m[M_SACK] = paint_sack();
    m[M_SNOW] = paint_snow(); m[M_BANNER] = paint_banner(); m[M_GOLD] = paint_goldmat(); m[M_LEAF] = paint_leaf();
    m[E_GRASS] = paint_grass(); m[E_COBBLE] = paint_cobble(); m[E_DIRT] = paint_dirt(); m[E_FLAG] = paint_flag();
    m[E_DOCK] = paint_dock(); m[E_SNOW] = paint_snowg(); m[E_WATER] = paint_water(); m[E_WHEAT] = paint_wheat();
    m[E_ROCK] = paint_rockg(); m[E_FLOORW] = paint_floorw(); m[E_PINE] = paint_pine(); m[E_WIN] = paint_win();
    t->pool = paint_radial(64, PG_RGB24(0xffb060), PG_RGB24(0xff7020), 1.4f);
    t->ring = paint_ringtex(); t->swirl = paint_swirl(); t->cloth = paint_cloth();
    t->gold = paint_gold(); t->lava = paint_lava(); t->steel = paint_steel();
    t->moonglow = paint_radial(64, PG_RGB24(0xd8e0ff), PG_RGB24(0x8890e0), 1.8f);
    t->disc = paint_disc(); t->halo = paint_halo();
    t->ico[0] = icon_ice(r); t->ico[1] = icon_fire(r); t->ico[2] = icon_cut(r); t->ico[3] = icon_hole(r); t->ico_area = icon_area(r);
}

void paint_free(Tex *t)
{
    for (int i = 0; i < 4; i++) if (t->ico[i]) { SDL_DestroyTexture(t->ico[i]); t->ico[i] = NULL; }
    if (t->ico_area) { SDL_DestroyTexture(t->ico_area); t->ico_area = NULL; }
}

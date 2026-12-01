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

static PG_Tex paint_obelisk(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float g = fbm((float)x * 0.1f, (float)y * 0.1f, 61);
            uint32_t c = mix(PG_RGB24(0x1f2438), PG_RGB24(0x434c6c), g);
            if (x % 16 == 0 || x % 16 == 15) c = pg_argb_scale(c, 0.55f);
            put(im, x, y, c);
        }
    for (int col = 0; col < 4; col++)
        for (int k = 0; k < 7; k++) {
            float cx = 8.0f + 16.0f * (float)col, cy = 16.0f + 14.0f * (float)k;
            uint32_t h = hsh(col, k, 5);
            float a = (float)(h & 3) * 0.78f;
            uint32_t glow = PG_ARGB(110, 60, 220, 255), core = PG_RGB24(0x9af4ff);
            pg_img_line(im, cx - cosf(a) * 4, cy - sinf(a) * 4, cx + cosf(a) * 4, cy + sinf(a) * 4, 3.4f, glow);
            pg_img_line(im, cx - cosf(a) * 4, cy - sinf(a) * 4, cx + cosf(a) * 4, cy + sinf(a) * 4, 1.2f, core);
            if (h & 8) pg_img_line(im, cx, cy - 5, cx, cy + 5, 1.2f, core);
            if (h & 16) pg_img_disc(im, cx + 5, cy + 4, 1.4f, core);
        }
    pg_img_rect(im, 0, 3, 64, 5, PG_RGB24(0xc9a24a)); pg_img_rect(im, 0, 120, 64, 5, PG_RGB24(0xc9a24a));
    pg_img_rect(im, 0, 4, 64, 1, PG_RGB24(0xf5dd8a)); pg_img_rect(im, 0, 121, 64, 1, PG_RGB24(0xf5dd8a));
    cap_fill(im, PG_RGB24(0x2a3048), PG_RGB24(0x50597c), 67, 0.3f);
    pg_img_ring(im, 96, 32, 18, 2.5f, PG_ARGB(255, 90, 230, 255));
    pg_img_star(im, 96, 32, 14, 6, 4, 0.4f, PG_ARGB(255, 150, 240, 255));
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

/* ---------------------------------------------------------------- environment */
static PG_Tex paint_floor(int variant)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int sx = x / 64, sy = y / 64;
            uint32_t h = hsh(sx, sy, 130 + (uint32_t)variant);
            float g = fbm((float)x * 0.07f, (float)y * 0.07f, 131 + (uint32_t)variant);
            uint32_t c = mix(PG_RGB24(0x3a3c58), PG_RGB24(0x70749a), g * 0.8f + (float)(h & 63) / 255.0f);
            float moss = fbm((float)x * 0.09f + 11, (float)y * 0.09f, 137 + (uint32_t)variant);
            if (moss > 0.66f) c = mix(c, PG_RGB24(0x3f7a4a), clampf((moss - 0.66f) * 5, 0, 0.7f));
            if (x % 64 < 2 || y % 64 < 2) c = PG_RGB24(0x181a28);
            else if (x % 64 == 2 || y % 64 == 2) c = pg_argb_scale(c, 1.3f);
            float cr = fabsf(vnoise((float)x * 0.08f, (float)y * 0.08f, 139 + (uint32_t)variant) - 0.5f);
            if (cr < 0.008f) c = pg_argb_scale(c, 0.55f);
            put(im, x, y, c);
        }
    if (variant == 1) {
        pg_img_ring(im, 32, 32, 22, 2.0f, PG_ARGB(255, 80, 200, 230)); pg_img_star(im, 32, 32, 14, 6, 6, 0.1f, PG_ARGB(255, 120, 230, 250));
        pg_img_ring(im, 96, 96, 14, 1.6f, PG_ARGB(255, 80, 200, 230));
    }
    if (variant == 2) for (int i = 0; i < 14; i++) pg_img_disc(im, (float)(hsh(i, 1, 9) % 128), (float)(hsh(i, 2, 9) % 128), 1.8f, PG_RGB24(0x7a5a3a));
    return finish(im, true);
}

static PG_Tex paint_brickwall(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int row = y / 16, off = (row & 1) ? 16 : 0, bx = (x + off) / 32;
            uint32_t h = hsh(bx, row, 141);
            uint32_t base = mix(PG_RGB24(0x3c405c), PG_RGB24(0x726e86), (float)(h & 255) / 255.0f);
            float g = fbm((float)x * 0.15f, (float)y * 0.15f, 143);
            uint32_t c = pg_argb_scale(mix(base, pg_argb_scale(base, 1.35f), g), 0.9f);
            float moss = fbm((float)x * 0.07f, (float)y * 0.07f, 149) + (float)y / 128.0f * 0.3f;
            if (moss > 0.85f) c = mix(c, PG_RGB24(0x3f7a4a), clampf((moss - 0.85f) * 5, 0, 0.7f));
            if (y % 16 == 0 || (x + off) % 32 == 0) c = PG_RGB24(0x1c1e2c);
            else if (y % 16 == 1 || (x + off) % 32 == 1) c = pg_argb_scale(c, 1.25f);
            put(im, x, y, c);
        }
    return finish(im, true);
}

static PG_Tex paint_arch(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF000000u);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int row = y / 16, off = (row & 1) ? 16 : 0, bx = (x + off) / 32;
            uint32_t h = hsh(bx, row, 141);
            uint32_t base = mix(PG_RGB24(0x3c405c), PG_RGB24(0x726e86), (float)(h & 255) / 255.0f);
            uint32_t c = pg_argb_scale(mix(base, pg_argb_scale(base, 1.35f), fbm((float)x * 0.15f, (float)y * 0.15f, 143)), 0.9f);
            if (y % 16 == 0 || (x + off) % 32 == 0) c = PG_RGB24(0x1c1e2c);
            put(im, x, y, c);
        }
    float cx = 63.5f, rad = 34.0f, spring = 66.0f;
    for (int y = 6; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float dx = (float)x - cx, dy = (float)y - spring;
            bool inside = fabsf(dx) < rad && (y >= (int)spring || sqrtf(dx * dx + dy * dy) < rad);
            float fr = 0;
            if (fabsf(dx) < rad + 7 && (y >= (int)spring || sqrtf(dx * dx + dy * dy) < rad + 7)) fr = 1;
            if (inside) {
                float t = (float)y / 128.0f;
                uint32_t c = mix(PG_RGB24(0x1a1a52), PG_RGB24(0xc0605a), t * t * 0.9f);
                if (hsh(x, y, 5) % 97 == 0) c = PG_RGB24(0xffffff);
                put(im, x, y, c);
            } else if (fr > 0) {
                float ang = atan2f(dy, dx);
                uint32_t c = PG_RGB24(0xa4a2b8);
                if (((int)((ang + 3.2f) * 5.0f)) % 2 == 0 && y < (int)spring) c = PG_RGB24(0x8c8aa4);
                if (y % 16 == 0) c = PG_RGB24(0x2a2c3a);
                put(im, x, y, c);
            }
        }
    pg_img_rect(im, 0, 120, 128, 8, PG_RGB24(0x2c2e40));
    pg_img_star(im, 64, 70, 14, 5, 6, 0.0f, PG_ARGB(200, 120, 240, 255));
    pg_img_ring(im, 64, 70, 18, 1.5f, PG_ARGB(200, 120, 240, 255));
    return finish(im, true);
}

static PG_Tex paint_rune(void)
{
    PG_Image *im = pg_img_new(128, 128, 0x00FFFFFF);
    uint32_t w = PG_ARGB(255, 255, 255, 255), w2 = PG_ARGB(150, 255, 255, 255);
    pg_img_ring(im, 64, 64, 60, 3.0f, w); pg_img_ring(im, 64, 64, 52, 1.6f, w2); pg_img_ring(im, 64, 64, 34, 2.4f, w); pg_img_ring(im, 64, 64, 56, 6.0f, PG_ARGB(60, 255, 255, 255));
    for (int i = 0; i < 12; i++) {
        float a = (float)i / 12.0f * PG_TAU;
        pg_img_line(im, 64 + cosf(a) * 36, 64 + sinf(a) * 36, 64 + cosf(a) * 50, 64 + sinf(a) * 50, 1.6f, w2);
        pg_img_line(im, 64 + cosf(a + 0.12f) * 43, 64 + sinf(a + 0.12f) * 43, 64 + cosf(a - 0.12f) * 47, 64 + sinf(a - 0.12f) * 47, 2.2f, w);
    }
    pg_img_star(im, 64, 64, 30, 12, 6, 0.0f, w2); pg_img_star(im, 64, 64, 20, 8, 3, 0.5f, w);
    pg_img_disc(im, 64, 64, 4, w);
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
    static const float fx[9][3] = { {52, 70, 22}, {45, 60, 17}, {58, 58, 16}, {47, 47, 12}, {56, 45, 11}, {50, 36, 8}, {55, 31, 6}, {52, 24, 4}, {52, 70, 0} };
    for (int i = 0; i < 8; i++) pg_img_disc(im, fx[i][0], fx[i][1], fx[i][2], PG_RGB24(0xe8321c));
    for (int i = 0; i < 8; i++) pg_img_disc(im, fx[i][0], fx[i][1] + 3, fx[i][2] * 0.72f, PG_RGB24(0xff8a1c));
    for (int i = 0; i < 4; i++) pg_img_disc(im, fx[i][0], fx[i][1] + 7, fx[i][2] * 0.45f, PG_RGB24(0xffe27a));
    pg_img_disc(im, 52, 72, 6, PG_RGB24(0xffffff));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_cut(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0x8ff0ff));
    pg_img_line(im, 24, 80, 80, 24, 12, PG_ARGB(90, 120, 240, 255));
    pg_img_line(im, 24, 80, 80, 24, 7, PG_RGB24(0xc8faff));
    pg_img_line(im, 26, 78, 78, 26, 3, PG_RGB24(0xffffff));
    pg_img_star(im, 30, 36, 9, 3, 4, 0.0f, PG_RGB24(0xffe27a)); pg_img_star(im, 76, 70, 8, 3, 4, 0.4f, PG_RGB24(0xffe27a));
    pg_img_line(im, 20, 56, 36, 46, 3, PG_RGB24(0x8ff0ff)); pg_img_line(im, 68, 58, 84, 48, 3, PG_RGB24(0x8ff0ff));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_hole(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0xb06bff));
    for (int arm = 0; arm < 2; arm++)
        for (int i = 0; i < 26; i++) {
            float t = (float)i / 26.0f, a = t * 4.4f + (float)arm * PG_PI, rr = 36.0f - 28.0f * t;
            pg_img_disc(im, 52 + cosf(a) * rr, 52 + sinf(a) * rr, 5.0f - 3.0f * t, i < 14 ? PG_RGB24(0xff9a3a) : PG_RGB24(0xffe27a));
        }
    pg_img_disc(im, 52, 52, 12, PG_RGB24(0x000000)); pg_img_ring(im, 52, 52, 13, 2.0f, PG_RGB24(0xe0a8ff));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

static SDL_Texture *icon_build(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(104, 104, 0);
    medallion(im, PG_RGB24(0x7fe07a));
    pg_img_rect(im, 28, 62, 22, 16, PG_RGB24(0xb87a3c)); pg_img_rect(im, 54, 62, 22, 16, PG_RGB24(0x8a8ea8));
    pg_img_rect(im, 40, 44, 22, 16, PG_RGB24(0xd0693a)); pg_img_frame(im, 28, 62, 22, 16, 2, PG_RGB24(0x5a3516)); pg_img_frame(im, 54, 62, 22, 16, 2, PG_RGB24(0x4a4e68)); pg_img_frame(im, 40, 44, 22, 16, 2, PG_RGB24(0x7a2a10));
    pg_img_line(im, 52, 36, 52, 16, 5, PG_RGB24(0x9af09a)); pg_img_line(im, 52, 14, 42, 24, 5, PG_RGB24(0x9af09a)); pg_img_line(im, 52, 14, 62, 24, 5, PG_RGB24(0x9af09a));
    SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t;
}

void paint_all(SDL_Renderer *r, Tex *t)
{
    memset(t, 0, sizeof *t);
    t->mat[M_CRATE] = paint_crate();   t->mat[M_BARREL] = paint_barrel(); t->mat[M_STONE] = paint_stone();
    t->mat[M_OBELISK] = paint_obelisk(); t->mat[M_CRYSTAL] = paint_crystal(); t->mat[M_PUMPKIN] = paint_pumpkin();
    t->mat[M_PLANK] = paint_plank();   t->mat[M_URN] = paint_urn();       t->mat[M_BRICK] = paint_brick();
    t->mat[M_ICE] = paint_ice();
    for (int i = 0; i < 3; i++) t->floor[i] = paint_floor(i);
    t->brick = paint_brickwall(); t->arch = paint_arch(); t->rune = paint_rune();
    t->pool = paint_radial(64, PG_RGB24(0xffb060), PG_RGB24(0xff7020), 1.4f);
    t->ring = paint_ringtex(); t->swirl = paint_swirl(); t->cloth = paint_cloth();
    t->gold = paint_gold(); t->lava = paint_lava(); t->steel = paint_steel();
    t->moonglow = paint_radial(64, PG_RGB24(0xd8e0ff), PG_RGB24(0x8890e0), 1.8f);
    t->ico_ice = icon_ice(r); t->ico_fire = icon_fire(r); t->ico_cut = icon_cut(r); t->ico_hole = icon_hole(r); t->ico_build = icon_build(r);
}

void paint_free(Tex *t)
{
    SDL_Texture **a[5] = { &t->ico_ice, &t->ico_fire, &t->ico_cut, &t->ico_hole, &t->ico_build };
    for (int i = 0; i < 5; i++) if (*a[i]) { SDL_DestroyTexture(*a[i]); *a[i] = NULL; }
}

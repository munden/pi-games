/* paint.c - every texture is painted at start-up: smooth 128 px gradients, grain, weave (no 15-bit dithering here). */
#include "ms.h"
#include <string.h>

PG_Tex g_tx[TX_COUNT];

static uint32_t hash2(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16);
}
static float rnd(int x, int y, uint32_t s) { return (float)(hash2(x, y, s) & 0xFFFF) * (1.0f / 65536.0f); }
static float vnoise(float x, float y, uint32_t s)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = rnd(xi, yi, s), b = rnd(xi + 1, yi, s), c = rnd(xi, yi + 1, s), d = rnd(xi + 1, yi + 1, s);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float x, float y, uint32_t s) { return 0.55f * vnoise(x, y, s) + 0.3f * vnoise(x * 2.1f, y * 2.1f, s + 1) + 0.15f * vnoise(x * 4.3f, y * 4.3f, s + 2); }

static PG_Tex finish(PG_Image *im) { PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }

/* grained wood: planks of height ph along x (horizontal) or vertical */
static PG_Tex wood(int w, int h, uint32_t base, uint32_t dark, int plank, bool horizontal, uint32_t seed, float gloss)
{
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int u = horizontal ? y : x, v = horizontal ? x : y;           /* u across planks, v along */
        int pi = u / plank, pu = u % plank;
        float pv = 0.82f + 0.30f * rnd(pi, 0, seed);                   /* plank tone */
        float g = fbm((float)v * 0.035f + (float)pi * 9.1f, (float)u * 0.55f, seed + 7);
        float ring = 0.5f + 0.5f * sinf(g * 24.0f + (float)u * 0.18f);
        float k = pv * (0.86f + 0.22f * ring);
        float edge = (pu == 0 || pu == plank - 1) ? 0.55f : 1.0f;      /* seams */
        float end = ((v + pi * 37) % 96 == 0) ? 0.6f : 1.0f;           /* butt joints */
        float sheen = 1.0f + gloss * 0.25f * sinf((float)u * (PG_PI / (float)plank));
        im->px[y * w + x] = pg_argb_lerp(dark, base, k > 1 ? 1 : k < 0 ? 0 : k * 0.9f);
        im->px[y * w + x] = pg_argb_scale(im->px[y * w + x], k * edge * end * sheen);
    }
    return finish(im);
}

static PG_Tex brick(uint32_t base, uint32_t mortar, float white, uint32_t seed)
{
    PG_Image *im = pg_img_new(128, 128, mortar);
    for (int row = 0; row < 16; row++) {
        int off = (row & 1) ? 12 : 0;
        for (int b = -1; b < 6; b++) {
            int x0 = b * 24 + off;
            float v = 0.75f + 0.5f * rnd(b, row, seed);
            uint32_t c = pg_argb_scale(base, v);
            c = pg_argb_lerp(c, 0xFFEFE8DD, white * (0.6f + 0.6f * rnd(row, b, seed + 3)));
            for (int y = row * 8 + 1; y < row * 8 + 8; y++) for (int x = x0 + 1; x < x0 + 24; x++) {
                if (x < 0 || x > 127) continue;
                float n = 0.9f + 0.2f * rnd(x, y, seed + 5);
                im->px[y * 128 + x] = pg_argb_scale(c, n * (y == row * 8 + 1 ? 1.1f : 1.0f));
            }
        }
    }
    return finish(im);
}

static PG_Tex plaster(uint32_t a, uint32_t b, uint32_t seed)
{
    PG_Image *im = pg_img_new(128, 128, a);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float n = fbm((float)x * 0.06f, (float)y * 0.06f, seed);
        uint32_t c = pg_argb_lerp(a, b, n);
        float d = 0.5f + 0.5f * sinf((float)(x + y) * 0.2f) * 0.0f;
        im->px[y * 128 + x] = pg_argb_scale(c, 0.94f + 0.1f * rnd(x, y, seed) + d * 0.0f);
    }
    return finish(im);
}

static PG_Tex stone(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF4A4642u);
    for (int row = 0; row < 4; row++) {
        int off = row & 1 ? 32 : 0;
        for (int b = -1; b < 3; b++) {
            int x0 = b * 64 + off;
            uint32_t c = pg_argb_scale(0xFF9C968Cu, 0.75f + 0.45f * rnd(b, row, 31));
            for (int y = row * 32 + 2; y < row * 32 + 31; y++) for (int x = x0 + 2; x < x0 + 63; x++) {
                if (x < 0 || x > 127) continue;
                float n = fbm((float)x * 0.12f, (float)y * 0.12f, 9 + (uint32_t)(b + 5) * 3);
                im->px[y * 128 + x] = pg_argb_scale(c, 0.72f + 0.55f * n);
            }
        }
    }
    return finish(im);
}

static PG_Tex grass(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF3C7A2Eu);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float n = fbm((float)x * 0.07f, (float)y * 0.07f, 21), m = vnoise((float)x * 0.9f, (float)y * 0.25f, 22);
        uint32_t c = pg_argb_lerp(0xFF2D6424u, 0xFF6DA83Au, n * 0.8f + m * 0.35f);
        im->px[y * 128 + x] = c;
    }
    return finish(im);
}

static PG_Tex rug(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF7A1F25u);
    pg_img_frame(im, 0, 0, 128, 128, 6, 0xFF2A2A5Cu);
    pg_img_frame(im, 8, 8, 112, 112, 2, 0xFFE0B66Au);
    pg_img_frame(im, 14, 14, 100, 100, 5, 0xFF9E2B2Eu);
    for (int i = 0; i < 4; i++) {
        float r = 46.0f - (float)i * 11.0f;
        pg_img_ring(im, 64, 64, r, 4.0f, i & 1 ? 0xFFE0B66Au : 0xFF2A2A5Cu);
    }
    pg_img_star(im, 64, 64, 22, 9, 8, 0.2f, 0xFFE9C77Bu);
    pg_img_disc(im, 64, 64, 8, 0xFF2A2A5Cu);
    for (int c = 0; c < 4; c++) pg_img_star(im, c < 2 ? 26.0f : 102.0f, (c & 1) ? 26.0f : 102.0f, 10, 4, 4, 0.8f, 0xFFE0B66Au);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++)
        im->px[y * 128 + x] = pg_argb_scale(im->px[y * 128 + x], 0.88f + 0.16f * rnd(x >> 1, y, 4));    /* woven grain */
    return finish(im);
}

static PG_Tex books(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF2A1A12u);
    static const uint32_t col[8] = { 0xFF8E2C2Cu, 0xFF2D5A8Cu, 0xFFC99A3Au, 0xFF3A7A4Au, 0xFF6B3A7Au, 0xFFB5552Du, 0xFFE4DCC8u, 0xFF2B3A55u };
    for (int shelf = 0; shelf < 3; shelf++) {
        int y0 = shelf * 42 + 4, y1 = y0 + 36;
        int x = 3;
        for (int i = 0; x < 125; i++) {
            int bw = 5 + (int)(rnd(i, shelf, 5) * 6.0f), bh = 26 + (int)(rnd(i, shelf, 6) * 10.0f);
            uint32_t c = col[hash2(i, shelf, 7) & 7];
            for (int yy = y1 - bh; yy < y1; yy++) for (int xx = x; xx < x + bw - 1 && xx < 125; xx++) {
                float sh = 0.75f + 0.35f * ((float)(xx - x) / (float)bw);
                im->px[yy * 128 + xx] = pg_argb_scale(c, sh * (0.92f + 0.1f * rnd(xx, yy, 3)));
            }
            pg_img_rect(im, x, y1 - bh + 5, bw - 1, 2, 0xCCE9C77Bu);
            x += bw;
        }
        pg_img_rect(im, 0, y1, 128, 5, 0xFF5A3A22u);
    }
    return finish(im);
}

static PG_Tex steel(uint32_t base)
{
    PG_Image *im = pg_img_new(64, 64, base);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float band = 0.6f + 0.4f * sinf((float)y * 0.5f + vnoise((float)x * 0.2f, (float)y * 0.3f, 8) * 3.0f);
        im->px[y * 64 + x] = pg_argb_scale(base, 0.55f + 0.7f * band * (0.9f + 0.2f * rnd(x, y, 2)));
    }
    return finish(im);
}

static PG_Tex leaves(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF2E6A2Au);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float n = fbm((float)x * 0.09f, (float)y * 0.09f, 40);
        im->px[y * 128 + x] = pg_argb_lerp(0xFF1E4A1Eu, 0xFF4F8C34u, n);
    }
    for (int i = 0; i < 420; i++) {
        float x = rnd(i, 1, 50) * 128, y = rnd(i, 2, 51) * 128, r = 2.0f + rnd(i, 3, 52) * 3.5f;
        float t = rnd(i, 4, 53);
        pg_img_disc(im, x, y, r, (pg_argb_lerp(0xFF16401Au, 0xFF8FC24Au, t) & 0x00FFFFFFu) | 0x66000000u);
    }
    return finish(im);
}

static PG_Tex bark(void)
{
    PG_Image *im = pg_img_new(64, 128, 0xFF4B3524u);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) {
        float n = fbm((float)x * 0.35f, (float)y * 0.04f, 60);
        im->px[y * 64 + x] = pg_argb_scale(0xFF6B4C32u, 0.45f + 0.9f * n);
    }
    return finish(im);
}

static PG_Tex amp(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF1C1C20u);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++)
        if (((x >> 1) + (y >> 1)) & 1) im->px[y * 128 + x] = 0xFF26262Bu;
    pg_img_ring(im, 64, 64, 46, 3, 0xFF9A9AA2u);
    pg_img_disc(im, 64, 64, 40, 0xFF15151Au);
    pg_img_gradient_radial(im, 64, 52, 38, 0x55FFFFFFu, 0x00000000u);
    pg_img_frame(im, 0, 0, 128, 128, 4, 0xFF3A2A1Eu);
    return finish(im);
}

static PG_Tex weave(uint32_t a, uint32_t b, int cell, uint32_t seed)
{
    PG_Image *im = pg_img_new(64, 64, a);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        bool w = ((x / cell) + (y / cell)) & 1;
        float n = 0.85f + 0.25f * rnd(x, y, seed);
        uint32_t c = w ? a : b;
        float fold = 0.8f + 0.2f * sinf((float)x * 0.5f);
        im->px[y * 64 + x] = pg_argb_scale(c, n * fold);
    }
    return finish(im);
}

static PG_Tex building(bool lit_layer, uint32_t seed)
{
    PG_Image *im = pg_img_new(64, 128, lit_layer ? 0x00000000u : 0xFF2B3550u);
    for (int y = 0; y < 128; y++) if (!lit_layer) for (int x = 0; x < 64; x++)
        im->px[y * 64 + x] = pg_argb_scale(0xFF39446Au, 0.8f + 0.3f * ((float)y / 128.0f) * 0.0f + 0.12f * rnd(x >> 2, y, seed));
    for (int cy = 0; cy < 11; cy++) for (int cx = 0; cx < 6; cx++) {
        int x = 4 + cx * 10, y = 4 + cy * 11;
        bool on = (hash2(cx, cy, seed) % 100) < 55;
        if (lit_layer) { if (on) { uint32_t c = (hash2(cx, cy, seed + 9) & 3) ? 0xFFFFD27Au : 0xFFFFF0B0u; pg_img_rect(im, x, y, 7, 7, c); } }
        else pg_img_rect(im, x, y, 7, 7, on ? 0xFF8FA6C8u : 0xFF5C6E92u);
    }
    return finish(im);
}

static PG_Tex shaft(void)
{
    PG_Image *im = pg_img_new(32, 32, 0);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float dx = fabsf((float)x - 15.5f) / 15.5f, dy = fabsf((float)y - 15.5f) / 15.5f;
        float a = (1 - dx * dx * dx * dx) * (1 - dy * dy * dy * dy); if (a < 0) a = 0;
        a = a * a;
        im->px[y * 32 + x] = PG_ARGB((int)(a * 255), 255, 255, 255);
    }
    return finish(im);
}

static PG_Tex fur(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFFD9893Cu);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float s = 0.5f + 0.5f * sinf((float)x * 0.55f + vnoise((float)x * 0.1f, (float)y * 0.2f, 70) * 5);
        im->px[y * 64 + x] = pg_argb_scale(pg_argb_lerp(0xFFE9A458u, 0xFFA85A22u, s * s), 0.9f + 0.2f * rnd(x, y, 71));
    }
    return finish(im);
}

static PG_Tex pot(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFFB4592Eu);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++)
        im->px[y * 64 + x] = pg_argb_scale(0xFFB4592Eu, 0.7f + 0.5f * fbm((float)x * 0.12f, (float)y * 0.12f, 80));
    pg_img_rect(im, 0, 0, 64, 7, 0xFFC66B3Cu);
    return finish(im);
}

static PG_Tex plant(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF2F7A2Au);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float v = 0.75f + 0.45f * (1.0f - (float)y / 64.0f) + 0.1f * rnd(x, y, 82);
        im->px[y * 64 + x] = pg_argb_scale(0xFF3B8F32u, v);
    }
    pg_img_line(im, 32, 0, 32, 64, 2.0f, 0xFF9BD26Au);
    for (int i = 1; i < 6; i++) { pg_img_line(im, 32, 10.0f * (float)i, 6, 10.0f * (float)i - 8, 1.2f, 0xAA9BD26Au); pg_img_line(im, 32, 10.0f * (float)i, 58, 10.0f * (float)i - 8, 1.2f, 0xAA9BD26Au); }
    return finish(im);
}

/* lacquered brass: bands run across v so a tube reads as a cylinder with a long highlight */
static PG_Tex brass(void)
{
    PG_Image *im = pg_img_new(32, 64, 0xFFC8962Au);
    for (int y = 0; y < 64; y++) {
        float v = (float)y / 63.0f;
        float spec = powf(0.5f + 0.5f * cosf((v - 0.30f) * PG_TAU), 28.0f);
        float spec2 = powf(0.5f + 0.5f * cosf((v - 0.40f) * PG_TAU), 90.0f);
        float diff = 0.30f + 0.70f * (0.5f + 0.5f * cosf((v - 0.24f) * PG_TAU));
        float rim = powf(0.5f + 0.5f * cosf((v - 0.80f) * PG_TAU), 14.0f) * 0.55f;      /* warm bounce light on the underside */
        for (int x = 0; x < 32; x++) {
            uint32_t c = pg_argb_lerp(0xFF6A3A0Au, 0xFFE8B03Au, diff);
            c = pg_argb_scale(c, 0.97f + 0.05f * rnd(x, y, 91));
            c = pg_argb_lerp(c, 0xFFFFD890u, rim * 0.6f);
            c = pg_argb_lerp(c, 0xFFFFF6D8u, spec * 0.85f);
            c = pg_argb_lerp(c, 0xFFFFFFFFu, spec2);
            im->px[y * 32 + x] = c;
        }
    }
    return finish(im);
}

static PG_Tex pearl(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFFC8962Au);
    pg_img_gradient_radial(im, 32, 32, 32, 0xFFC8962Au, 0xFF8A5E14u);
    pg_img_ring(im, 32, 32, 29, 3.5f, 0xFFF2CC62u);
    pg_img_disc(im, 32, 32, 25, 0xFF9A7A38u);
    pg_img_gradient_radial(im, 27, 25, 25, 0xFFFFFFF0u, 0xFFD8D0B8u);
    pg_img_disc(im, 32, 32, 25, 0x00000000u);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float dx = (float)x - 32, dy = (float)y - 32;
        if (dx * dx + dy * dy < 25 * 25) {
            float t = 0.5f + 0.5f * sinf(dx * 0.15f + dy * 0.1f);
            uint32_t base = pg_argb_lerp(0xFFF3EEDCu, 0xFFE6D6E8u, t);
            float h = 1.0f - 0.35f * ((dx * dx + dy * dy) / 625.0f);
            im->px[y * 64 + x] = pg_argb_scale(base, h + 0.0f);
        }
    }
    pg_img_disc(im, 24, 22, 5, 0x99FFFFFFu);
    return finish(im);
}

static PG_Tex barwood(uint32_t base, uint32_t dark, uint32_t seed)
{
    PG_Image *im = pg_img_new(64, 128, base);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 64; x++) {
        float g = fbm((float)x * 0.5f, (float)y * 0.03f, seed);
        float ring = 0.5f + 0.5f * sinf(g * 18.0f + (float)x * 0.3f);
        float edge = 0.8f + 0.25f * sinf((float)x * PG_PI / 63.0f);            /* rounded bar: lighter ridge */
        im->px[y * 64 + x] = pg_argb_scale(pg_argb_lerp(dark, base, 0.55f + 0.45f * ring), edge * (0.92f + 0.12f * rnd(x, y, seed + 1)));
    }
    pg_img_disc(im, 32, 22, 3.5f, 0xFF2A1A12u); pg_img_disc(im, 32, 106, 3.5f, 0xFF2A1A12u);       /* string holes */
    pg_img_line(im, 0, 22, 64, 22, 1.2f, 0x44201008u);
    pg_img_disc(im, 32, 64, 15, 0x1A000000u); pg_img_disc(im, 32, 62, 8, 0x22FFE0B0u); pg_img_disc(im, 29, 70, 4, 0x22301808u);   /* mallet wear */
    for (int i = 0; i < 6; i++) pg_img_line(im, 18.0f + (float)i * 5, 52, 20.0f + (float)i * 5, 78, 0.8f, 0x22301008u);
    return finish(im);
}

static PG_Tex kalimba(void)                  /* smooth wood: it is stretched over a wide board, details are geometry */
{
    PG_Image *im = pg_img_new(128, 64, 0xFFD8A869u);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) {
        float g = fbm((float)x * 0.05f, (float)y * 0.5f, 95);
        im->px[y * 128 + x] = pg_argb_scale(pg_argb_lerp(0xFFB88046u, 0xFFE8BC7Cu, g), 0.97f + 0.04f * rnd(x, y, 96));
    }
    return finish(im);
}

static PG_Tex ivory(void)
{
    PG_Image *im = pg_img_new(32, 128, 0xFFF4EEDCu);
    pg_img_gradient_v(im, 0, 0, 32, 128, 0xFFFFFCF0u, 0xFFD8D0B8u);
    pg_img_rect(im, 0, 0, 2, 128, 0xFFC8BFA4u); pg_img_rect(im, 30, 0, 2, 128, 0xFFA89E84u);
    pg_img_rect(im, 0, 118, 32, 10, 0xFFE8E0C8u);
    return finish(im);
}
static PG_Tex ebony(void)
{
    PG_Image *im = pg_img_new(32, 128, 0xFF14141Au);
    pg_img_gradient_v(im, 0, 0, 32, 128, 0xFF2A2A34u, 0xFF0A0A0Eu);
    pg_img_rect(im, 6, 6, 5, 80, 0x55FFFFFFu);
    return finish(im);
}

static PG_Tex chrome(void)
{
    PG_Image *im = pg_img_new(64, 32, 0xFFB8BCC4u);
    for (int x = 0; x < 64; x++) {
        float u = (float)x / 63.0f;
        /* an environment: dark floor, bright window stripe, soft sky */
        float k = 0.18f + 0.55f * powf(0.5f + 0.5f * cosf((u - 0.18f) * PG_TAU), 1.5f);
        float stripe = powf(0.5f + 0.5f * cosf((u - 0.30f) * PG_TAU), 40.0f);
        float edge = powf(0.5f + 0.5f * cosf((u - 0.78f) * PG_TAU), 18.0f) * 0.4f;
        for (int y = 0; y < 32; y++) {
            uint32_t c = pg_argb_scale(0xFFA6B2C8u, k + edge);
            im->px[y * 64 + x] = pg_argb_lerp(c, 0xFFFFFFFFu, stripe);
        }
    }
    return finish(im);
}

static PG_Tex panshell(void)                 /* nitrided steel: smooth, because it is stretched over a big dome */
{
    PG_Image *im = pg_img_new(128, 128, 0xFF3A3E4Au);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        float dx = (float)x - 64, dy = (float)y - 64, r = sqrtf(dx * dx + dy * dy) / 64.0f, a = atan2f(dy, dx);
        float n = fbm((float)x * 0.04f, (float)y * 0.04f, 99);
        float brushed = 0.5f + 0.5f * sinf(r * 70.0f + n * 6.0f);
        float k = 0.62f + 0.5f * (1.0f - r * 0.6f) + 0.05f * brushed + 0.1f * n + 0.04f * sinf(a * 3.0f);
        im->px[y * 128 + x] = pg_argb_scale(pg_argb_lerp(0xFF2E3442u, 0xFF6C7488u, 0.45f + 0.3f * n), k);
    }
    return finish(im);
}

static PG_Tex zither(void)
{
    PG_Image *im = pg_img_new(128, 64, 0xFFB98A4Au);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) {
        float g = fbm((float)x * 0.18f, (float)y * 0.02f, 101);
        float ring = 0.5f + 0.5f * sinf(g * 14.0f);
        im->px[y * 128 + x] = pg_argb_scale(pg_argb_lerp(0xFF92622Eu, 0xFFC99A58u, 0.45f + 0.45f * ring), 0.97f + 0.04f * rnd(x, y, 102));
    }
    return finish(im);
}

static PG_Tex drumshell(void)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF9C1E22u);
    for (int x = 0; x < 64; x++) {
        float u = (float)x / 63.0f;
        float spec = powf(0.5f + 0.5f * cosf((u - 0.3f) * PG_TAU), 12.0f);
        float d = 0.5f + 0.5f * (0.5f + 0.5f * cosf((u - 0.2f) * PG_TAU));
        for (int y = 0; y < 32; y++)
            im->px[y * 64 + x] = pg_argb_lerp(pg_argb_scale(0xFFB4262Au, d * (0.94f + 0.1f * rnd(x, y, 5))), 0xFFFFD8D0u, spec * 0.7f);
    }
    return finish(im);
}

static PG_Tex drumhead(void)
{
    PG_Image *im = pg_img_new(64, 64, 0xFFEFEAD8u);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float dx = (float)x - 32, dy = (float)y - 32, r = sqrtf(dx * dx + dy * dy);
        float a = atan2f(dy, dx);
        float k = 0.95f + 0.03f * sinf(a * 5.0f) + 0.04f * rnd(x, y, 6);
        k *= 1.0f - 0.18f * (r / 32.0f) * (r / 32.0f);
        im->px[y * 64 + x] = pg_argb_scale(0xFFF4EEDCu, k);
    }
    pg_img_ring(im, 32, 32, 30, 3, 0xFFD8D0B8u);
    pg_img_disc(im, 32, 32, 8, 0x22000000u);
    return finish(im);
}

static PG_Tex fire(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float dx = ((float)x - 32) / 32.0f, h = 1.0f - (float)y / 64.0f;
        float w = (0.9f - h * 0.85f) * (0.7f + 0.3f * sinf((float)y * 0.4f + (float)x * 0.2f));
        float a = 1.0f - fabsf(dx) / (w > 0.05f ? w : 0.05f); a = a < 0 ? 0 : a; a *= (y < 8 ? (float)y / 8.0f : 1.0f);
        uint32_t c = pg_argb_lerp(0xFFFFF0A0u, 0xFFE8541Au, 1.0f - h * 0.9f);
        im->px[y * 64 + x] = (c & 0x00FFFFFFu) | ((uint32_t)(a * 255) << 24);
    }
    return finish(im);
}

static PG_Tex picture(int kind)
{
    PG_Image *im = pg_img_new(64, 48, 0xFF000000u);
    if (kind == 0) {                                  /* a sunset landscape */
        pg_img_gradient_v(im, 0, 0, 64, 30, 0xFF3A4A9AU, 0xFFF0985Au);
        pg_img_disc(im, 40, 26, 8, 0xFFFFE08Au);
        pg_img_disc(im, 14, 40, 22, 0xFF2E4A3Au); pg_img_disc(im, 50, 44, 24, 0xFF223A2Eu);
        pg_img_rect(im, 0, 38, 64, 10, 0xFF1A2A22u);
    } else {                                          /* an abstract of bright shapes */
        pg_img_rect(im, 0, 0, 64, 48, 0xFFF0E4C8u);
        pg_img_disc(im, 20, 22, 14, 0xFFD8402Fu); pg_img_disc(im, 40, 26, 11, 0xFF2D6AB0u);
        pg_img_rect(im, 30, 6, 6, 36, 0xFFE8B83Au); pg_img_ring(im, 44, 14, 7, 2.5f, 0xFF2A2A2Au);
    }
    return finish(im);
}

void paint_all(void)
{
    g_tx[TX_OAK]      = wood(128, 128, 0xFFF4D6A0u, 0xFFC8955Au, 32, true, 11, 0.8f);
    g_tx[TX_DECK]     = wood(128, 128, 0xFFD2BC98u, 0xFF8A7458u, 32, true, 12, 0.2f);
    g_tx[TX_WALNUT]   = wood(128, 128, 0xFFB4713Eu, 0xFF6A3C1Cu, 32, true, 13, 0.9f);
    g_tx[TX_BRICK]    = brick(0xFFA84A32u, 0xFFD8CFC4u, 0.55f, 14);
    g_tx[TX_PLASTER]  = plaster(0xFFF1D9AEu, 0xFFE0BC86u, 15);
    g_tx[TX_STONE]    = stone();
    g_tx[TX_GRASS]    = grass();
    g_tx[TX_RUG]      = rug();
    g_tx[TX_BOOKS]    = books();
    g_tx[TX_STEEL]    = steel(0xFF8E96A2u);
    g_tx[TX_DARKWOOD] = wood(64, 128, 0xFF6A4128u, 0xFF2E1A0Eu, 16, false, 16, 0.7f);
    g_tx[TX_LEAVES]   = leaves();
    g_tx[TX_BARK]     = bark();
    g_tx[TX_AMP]      = amp();
    g_tx[TX_FABRIC]   = weave(0xFF4A5E7Eu, 0xFF3C4E6Cu, 2, 17);
    g_tx[TX_BLDG0]    = building(false, 18);
    g_tx[TX_BLDG1]    = building(false, 19);
    g_tx[TX_WINLIGHT] = building(true, 18);
    g_tx[TX_SHAFT]    = shaft();
    g_tx[TX_FUR]      = fur();
    g_tx[TX_POT]      = pot();
    g_tx[TX_PLANT]    = plant();
    g_tx[TX_BRASS]    = brass();
    g_tx[TX_PEARL]    = pearl();
    g_tx[TX_ROSEWOOD] = barwood(0xFFB8643Au, 0xFF6A2C16u, 31);
    g_tx[TX_PADAUK]   = barwood(0xFFD0562Au, 0xFF7A2410u, 32);
    g_tx[TX_KALIMBA]  = kalimba();
    g_tx[TX_IVORY]    = ivory();
    g_tx[TX_EBONY]    = ebony();
    g_tx[TX_CHROME]   = chrome();
    g_tx[TX_PAN]      = panshell();
    g_tx[TX_PANFACE]  = pg3d_white();          /* painted by inst.c (needs the layout) */
    g_tx[TX_ZITHER]   = zither();
    g_tx[TX_DRUMSHELL] = drumshell();
    g_tx[TX_DRUMHEAD] = drumhead();
    g_tx[TX_BAR_GLOW] = pg3d_builtin(PG3D_TEX_GLOW);
    g_tx[TX_CURTAIN]  = weave(0xFFC9892Eu, 0xFFB57624u, 3, 20);
    g_tx[TX_LAMPSHADE] = weave(0xFFF6E6C0u, 0xFFEAD6A6u, 2, 21);
    g_tx[TX_FIRE]     = fire();
    g_tx[TX_PIC0]     = picture(0);
    g_tx[TX_PIC1]     = picture(1);
}

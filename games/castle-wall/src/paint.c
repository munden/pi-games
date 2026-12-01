/* paint.c - every texture and icon of castle-wall is painted here at init (no assets). */
#include "cw.h"
#include <string.h>

static uint32_t rs = 1;
static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static float rf(void) { return (float)(rnd() & 0xFFFF) / 65536.0f; }
static int ri(int n) { return (int)(rnd() % (uint32_t)n); }
#define C(x) PG_RGB24(x)

static PG_Tex finish(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex bricks(int w, int h, int bw, int bh, uint32_t base_rgb, float var, uint32_t mortar_rgb, uint32_t seed, int moss)
{
    uint32_t base = C(base_rgb), mortar = C(mortar_rgb);
    PG_Image *im = pg_img_new(w, h, mortar);
    rs = seed;
    for (int row = 0; row * bh < h; row++) {
        int off = (row & 1) ? bw / 2 : 0;
        for (int x = -off; x < w; x += bw) {
            uint32_t c = pg_argb_scale(base, 1.0f + (rf() - 0.5f) * var);
            int x0 = x + 1, y0 = row * bh + 1, ww = bw - 2, hh = bh - 2;
            pg_img_rect(im, x0, y0, ww, hh, c);
            pg_img_rect(im, x0, y0, ww, 1, pg_argb_scale(c, 1.3f));
            pg_img_rect(im, x0, y0, 1, hh, pg_argb_scale(c, 1.18f));
            pg_img_rect(im, x0, y0 + hh - 1, ww, 1, pg_argb_scale(c, 0.68f));
            pg_img_rect(im, x0 + ww - 1, y0, 1, hh, pg_argb_scale(c, 0.74f));
            for (int k = 0; k < 3; k++) pg_img_rect(im, x0 + 2 + ri(ww - 4), y0 + 2 + ri(hh - 4), 1 + ri(2), 1, pg_argb_scale(c, 0.8f));
        }
    }
    for (int k = 0; k < moss; k++) pg_img_disc(im, (float)ri(w), (float)ri(h), 1.0f + rf() * 2.0f, PG_ARGB(150, 70, 110, 40));
    pg_img_noise(im, 9, seed | 1u);
    return finish(im);
}

static PG_Tex grass(int variant, uint32_t seed)
{
    static const uint32_t base[3] = { 0x3d6c2a, 0x477a2e, 0x366329 };
    PG_Image *im = pg_img_new(64, 64, C(base[variant]));
    rs = seed;
    for (int k = 0; k < 40; k++) pg_img_disc(im, (float)ri(64), (float)ri(64), 3.0f + rf() * 7.0f, pg_argb_scale(C(base[variant]), 0.85f + rf() * 0.3f));
    for (int k = 0; k < 170; k++) {
        int x = ri(64), y = ri(64);
        uint32_t c = pg_argb_scale(C(0x5a9a38), 0.6f + rf() * 0.7f);
        pg_img_line(im, (float)x, (float)y, (float)(x + ri(3) - 1), (float)(y - 2 - ri(3)), 1.0f, c);
    }
    if (variant == 1) for (int k = 0; k < 3; k++) pg_img_disc(im, (float)ri(64), (float)ri(64), 4.0f + rf() * 4.0f, PG_ARGB(110, 108, 84, 46));   /* trampled earth */
    if (variant == 2) for (int k = 0; k < 7; k++) {
        float x = (float)ri(64), y = (float)ri(64);
        pg_img_disc(im, x, y, 1.3f, k & 1 ? C(0xffd84a) : C(0xf4f0e4));
    }
    pg_img_noise(im, 7, seed | 1u);
    return finish(im);
}

static PG_Tex skin_tex(uint32_t base, uint32_t dark, uint32_t seed)
{
    PG_Image *im = pg_img_new(32, 32, C(base));
    rs = seed;
    pg_img_gradient_v(im, 0, 0, 32, 32, pg_argb_scale(C(base), 1.15f), pg_argb_scale(C(base), 0.8f));
    for (int k = 0; k < 14; k++) pg_img_disc(im, (float)ri(32), (float)ri(32), 1.0f + rf() * 2.5f, pg_argb_lerp(C(base), C(dark), 0.6f));
    for (int k = 0; k < 8; k++) pg_img_rect(im, ri(32), ri(32), 2, 1, pg_argb_scale(C(base), 1.25f));
    pg_img_noise(im, 8, seed | 1u);
    return finish(im);
}

static PG_Tex cloth_tex(uint32_t a, uint32_t b, uint32_t seed)
{
    PG_Image *im = pg_img_new(32, 32, C(a));
    pg_img_stripes(im, 4, 3, C(a), C(b));
    rs = seed;
    for (int k = 0; k < 6; k++) pg_img_rect(im, ri(30), ri(30), 3, 3, pg_argb_scale(C(a), 0.7f));
    pg_img_noise(im, 9, seed | 1u);
    return finish(im);
}

/* head wrapped on a sphere: u=0.5 is the front. 64x32 texels. */
static PG_Tex head_tex(uint32_t base, uint32_t eye, int tusks, int horns, uint32_t seed)
{
    PG_Image *im = pg_img_new(64, 32, C(base));
    rs = seed;
    pg_img_gradient_v(im, 0, 0, 64, 32, pg_argb_scale(C(base), 1.12f), pg_argb_scale(C(base), 0.78f));
    for (int k = 0; k < 16; k++) pg_img_disc(im, (float)ri(64), (float)ri(32), 1.0f + rf() * 2.0f, pg_argb_scale(C(base), 0.8f));
    pg_img_noise(im, 7, seed | 1u);
    if (horns) pg_img_rect(im, 0, 0, 64, 7, C(0x8a8f99));                 /* helmet band */
    /* brows */
    pg_img_line(im, 21, 9.5f, 29, 12.5f, 2.0f, C(0x1c1410));
    pg_img_line(im, 43, 9.5f, 35, 12.5f, 2.0f, C(0x1c1410));
    /* eyes */
    pg_img_disc(im, 26, 15, 3.2f, eye);
    pg_img_disc(im, 38, 15, 3.2f, eye);
    pg_img_disc(im, 26.5f, 15.5f, 1.4f, C(0x140808));
    pg_img_disc(im, 37.5f, 15.5f, 1.4f, C(0x140808));
    pg_img_rect(im, 31, 17, 2, 3, pg_argb_scale(C(base), 0.62f));            /* nose */
    pg_img_rect(im, 25, 23, 14, 2, C(0x2a0c10));                              /* mouth */
    for (int k = 0; k < 4; k++) pg_img_rect(im, 26 + k * 4, 22, 2, 2, C(0xf5efd8));
    if (tusks) { pg_img_rect(im, 24, 20, 2, 5, C(0xfff2c8)); pg_img_rect(im, 38, 20, 2, 5, C(0xfff2c8)); }
    return finish(im);
}

static PG_Tex sky_cloud(int variant, uint32_t seed)
{
    PG_Image *im = pg_img_new(128, 48, 0);
    rs = seed;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < 26; k++) {
            float x = (float)ri(128), y = 12.0f + rf() * 20.0f + (float)pass * 4.0f, r = 7.0f + rf() * 10.0f;
            uint32_t c = pass == 0 ? (variant ? C(0x3a2a5c) : C(0x2e2250)) : (variant ? C(0xe0704a) : C(0xf08a52));
            pg_img_disc(im, x, y + (pass ? 5.0f : 0.0f), r * (pass ? 0.8f : 1.0f), (c & 0x00FFFFFFu) | (pass ? 0x78000000u : 0xC8000000u));
        }
    /* fade the lower edge so clouds melt into the sky */
    for (int j = 0; j < 48; j++)
        for (int i = 0; i < 128; i++) {
            uint32_t *p = &im->px[j * 128 + i];
            float f = j > 30 ? 1.0f - (float)(j - 30) / 18.0f : 1.0f;
            float e = (i < 8 ? (float)i / 8.0f : i > 119 ? (float)(127 - i) / 8.0f : 1.0f);
            uint32_t a = (uint32_t)((float)(*p >> 24) * f * e);
            *p = (*p & 0x00FFFFFFu) | (a << 24);
        }
    return finish(im);
}

static PG_Tex mountains(int w, int h, uint32_t col_rgb, uint32_t rim_rgb, float amp, float freq, uint32_t seed, int saw)
{
    uint32_t col = C(col_rgb), rim = C(rim_rgb);
    PG_Image *im = pg_img_new(w, h, 0);
    rs = seed;
    float ph1 = rf() * 6.0f, ph2 = rf() * 6.0f, ph3 = rf() * 6.0f;
    for (int x = 0; x < w; x++) {
        float t = (float)x / (float)w * PG_TAU;
        float hh;
        if (saw) {
            int cell = x % 6;
            hh = (float)h * 0.5f - (float)(cell < 3 ? cell : 6 - cell) * 2.4f + 3.0f * sinf(t * 2.0f + ph1);
        } else {
            hh = (float)h * 0.55f - amp * (0.5f + 0.5f * (0.6f * sinf(t * freq + ph1) + 0.3f * sinf(t * freq * 2.3f + ph2) + 0.2f * sinf(t * freq * 5.0f + ph3)));
        }
        for (int y = (int)hh; y < h; y++) {
            if (y < 0) continue;
            uint32_t c = y < (int)hh + 2 ? rim : pg_argb_lerp(col, pg_argb_scale(col, 0.7f), (float)(y - (int)hh) / (float)h);
            im->px[y * w + x] = c;
        }
    }
    return finish(im);
}

static PG_Tex tree_tex(void)
{
    PG_Image *im = pg_img_new(48, 80, 0);
    rs = 77;
    pg_img_rect(im, 22, 66, 5, 14, C(0x4a3020));
    for (int tier = 0; tier < 4; tier++) {
        int top = 4 + tier * 15, bot = top + 26, half = 8 + tier * 4;
        for (int y = top; y < bot && y < 70; y++) {
            float k = (float)(y - top) / (float)(bot - top);
            int w = (int)(1 + k * (float)half * 1.6f);
            for (int x = 24 - w; x < 24 + w; x++) {
                if (x < 0 || x >= 48) continue;
                float shade = 0.65f + 0.5f * (float)(x - (24 - w)) / (float)(2 * w) * -1.0f + 0.45f;
                uint32_t c = pg_argb_scale(C(0x1f5a30), shade * (0.85f + 0.3f * k) + (rf() - 0.5f) * 0.12f);
                im->px[y * 48 + x] = c;
            }
        }
    }
    return finish(im);
}

static PG_Tex ring_tex(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_disc(im, 32, 32, 30, PG_ARGB(55, 255, 255, 255));
    pg_img_ring(im, 32, 32, 28, 5, PG_ARGB(255, 255, 255, 255));
    pg_img_ring(im, 32, 32, 18, 2, PG_ARGB(160, 255, 255, 255));
    for (int k = 0; k < 4; k++) {
        float a = (float)k * PG_PI * 0.5f;
        pg_img_line(im, 32 + cosf(a) * 24, 32 + sinf(a) * 24, 32 + cosf(a) * 12, 32 + sinf(a) * 12, 2.0f, PG_ARGB(220, 255, 255, 255));
    }
    return finish(im);
}

static PG_Tex rock_tex(void)
{
    PG_Image *im = pg_img_new(32, 32, C(0x8d8780));
    rs = 5;
    for (int k = 0; k < 16; k++) pg_img_disc(im, (float)ri(32), (float)ri(32), 2.0f + rf() * 4.0f, pg_argb_scale(C(0x8d8780), 0.7f + rf() * 0.6f));
    for (int k = 0; k < 4; k++) pg_img_line(im, (float)ri(32), (float)ri(32), (float)ri(32), (float)ri(32), 1.0f, C(0x4a4640));
    pg_img_noise(im, 14, 9);
    return finish(im);
}

static PG_Tex bomb_tex(void)
{
    PG_Image *im = pg_img_new(32, 32, C(0x23232b));
    pg_img_gradient_v(im, 0, 0, 32, 32, C(0x3a3a46), C(0x16161c));
    pg_img_rect(im, 0, 13, 32, 5, C(0x6a6a78));
    pg_img_rect(im, 0, 13, 32, 1, C(0x9a9aa8));
    for (int x = 3; x < 32; x += 8) pg_img_disc(im, (float)x, 15.5f, 1.2f, C(0xc0c0cc));
    pg_img_rect(im, 0, 24, 32, 3, C(0xd24a1a));
    pg_img_noise(im, 5, 3);
    return finish(im);
}

static PG_Tex leather_tex(void)
{
    PG_Image *im = pg_img_new(32, 32, C(0x4a2c1c));
    rs = 11;
    for (int k = 0; k < 10; k++) pg_img_disc(im, (float)ri(32), (float)ri(32), 2.0f + rf() * 3.0f, pg_argb_scale(C(0x4a2c1c), 0.85f + rf() * 0.3f));
    for (int x = 2; x < 32; x += 4) pg_img_rect(im, x, 15, 2, 1, C(0xb88a58));
    pg_img_noise(im, 8, 4);
    return finish(im);
}

static PG_Tex banner_tex(void)
{
    PG_Image *im = pg_img_new(32, 64, C(0xa81f2a));
    pg_img_gradient_v(im, 0, 0, 32, 64, C(0xc0283a), C(0x7e1420));
    pg_img_frame(im, 1, 1, 30, 62, 2, C(0xe8b838));
    pg_img_rect(im, 9, 20, 14, 18, C(0xe8b838));                           /* tower emblem */
    for (int k = 0; k < 3; k++) pg_img_rect(im, 9 + k * 6, 16, 4, 5, C(0xe8b838));
    pg_img_rect(im, 14, 28, 4, 10, C(0x7e1420));
    pg_img_star(im, 16, 50, 6, 2.6f, 5, 0, C(0xf6d860));
    pg_img_rect(im, 0, 58, 32, 6, C(0xa81f2a));
    for (int k = 0; k < 4; k++) pg_img_rect(im, k * 8, 59, 4, 5, 0);       /* swallow-tail notches */
    pg_img_noise(im, 6, 2);
    return finish(im);
}

static PG_Tex metal_tex(uint32_t base)
{
    PG_Image *im = pg_img_new(32, 32, C(base));
    pg_img_gradient_v(im, 0, 0, 32, 32, pg_argb_scale(C(base), 1.35f), pg_argb_scale(C(base), 0.65f));
    for (int x = 4; x < 32; x += 12) pg_img_rect(im, x, 0, 1, 32, pg_argb_scale(C(base), 1.5f));
    for (int k = 0; k < 4; k++) pg_img_disc(im, 3.5f + (float)(k & 1) * 25, 4.5f + (float)(k >> 1) * 23, 1.4f, C(0xd8dce6));
    pg_img_noise(im, 6, 8);
    return finish(im);
}

static PG_Tex shield_tex(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_disc(im, 32, 32, 31, C(0x3a2a1c));
    pg_img_disc(im, 32, 32, 28, C(0xb01c2c));
    pg_img_disc(im, 32, 32, 28, PG_ARGB(70, 0, 0, 0));
    pg_img_disc(im, 29, 29, 24, C(0xc42838));
    pg_img_rect(im, 28, 6, 8, 52, C(0xf0e6c8));                 /* cream cross */
    pg_img_rect(im, 6, 28, 52, 8, C(0xf0e6c8));
    pg_img_ring(im, 32, 32, 29, 4, C(0xb6bdcc));
    pg_img_disc(im, 32, 32, 9, C(0x9aa2b4));
    pg_img_disc(im, 31, 30, 5, C(0xe8edf6));
    pg_img_noise(im, 7, 6);
    return finish(im);
}

static PG_Tex plank_tex(uint32_t base, uint32_t seed)
{
    PG_Image *im = pg_img_new(32, 32, C(base));
    rs = seed;
    for (int y = 0; y < 32; y += 8) {
        uint32_t c = pg_argb_scale(C(base), 0.85f + rf() * 0.3f);
        pg_img_rect(im, 0, y, 32, 7, c);
        pg_img_rect(im, 0, y + 7, 32, 1, pg_argb_scale(C(base), 0.5f));
        for (int k = 0; k < 4; k++) pg_img_rect(im, ri(28), y + 1 + ri(5), 3 + ri(5), 1, pg_argb_scale(c, 0.78f));
        pg_img_disc(im, 3, (float)y + 3.5f, 1.0f, C(0x2a2018));
    }
    pg_img_noise(im, 8, seed | 1u);
    return finish(im);
}

static PG_Tex roof_tex(void)
{
    PG_Image *im = pg_img_new(32, 32, C(0x6a3c24));
    for (int y = 0; y < 32; y += 6) {
        for (int x = (y / 6 & 1) * 4; x < 36; x += 8) {
            pg_img_rect(im, x - 4, y, 7, 5, pg_argb_scale(C(0x8a4a2a), 0.8f + 0.05f * (float)((x + y) % 5)));
            pg_img_rect(im, x - 4, y + 5, 7, 1, C(0x3a2014));
        }
    }
    pg_img_noise(im, 7, 12);
    return finish(im);
}

static PG_Tex torch_tex(void)
{
    PG_Image *im = pg_img_new(16, 32, C(0x4a3424));
    pg_img_rect(im, 0, 0, 16, 32, C(0x4a3424));
    for (int y = 0; y < 32; y += 4) pg_img_rect(im, 0, y, 16, 1, C(0x2c1e14));
    pg_img_rect(im, 0, 24, 16, 3, C(0x8a8f99));
    pg_img_noise(im, 6, 21);
    return finish(im);
}

/* ------------------------------------------------------------------ icons */
static SDL_Texture *icon(SDL_Renderer *r, PG_Image *im)
{
    SDL_Texture *t = pg_texture_from_image(r, im, true);
    pg_img_free(im);
    return t;
}

static void rockshape(PG_Image *im, float cx, float cy, float s)
{
    pg_img_disc(im, cx, cy, s, C(0x4a4640));
    pg_img_disc(im, cx - s * 0.04f, cy - s * 0.04f, s * 0.9f, C(0x9a948c));
    pg_img_disc(im, cx - s * 0.2f, cy - s * 0.28f, s * 0.55f, C(0xb8b2a8));
    pg_img_line(im, cx - s * 0.5f, cy + s * 0.2f, cx + s * 0.3f, cy + s * 0.4f, 1.6f, C(0x6a655e));
    pg_img_line(im, cx + s * 0.1f, cy - s * 0.1f, cx + s * 0.5f, cy + s * 0.15f, 1.4f, C(0x6a655e));
}

static SDL_Texture *ico_rock(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    rockshape(im, 32, 36, 24);
    return icon(r, im);
}

static SDL_Texture *ico_bomb(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_disc(im, 31, 38, 22, C(0x0c0c12));
    pg_img_disc(im, 31, 38, 20.5f, C(0x2c2c38));
    pg_img_disc(im, 25, 31, 10, C(0x4a4a5c));
    pg_img_disc(im, 22, 28, 4, C(0xb8b8cc));
    pg_img_rect(im, 25, 13, 12, 7, C(0x6a6a78));
    pg_img_line(im, 33, 14, 42, 6, 2.5f, C(0xc89a50));
    pg_img_star(im, 45, 6, 8, 3.2f, 6, 0.3f, C(0xffc83c));
    pg_img_star(im, 45, 6, 4.5f, 2, 6, 0.3f, C(0xfff6c0));
    return icon(r, im);
}

static SDL_Texture *ico_wall(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 4, 22, 56, 36, C(0x3a342e));
    for (int row = 0; row < 3; row++)
        for (int x = (row & 1) ? -7 : 0; x < 56; x += 14) pg_img_rect(im, 5 + x, 23 + row * 11, 12, 9, row == 1 ? C(0xb0a690) : C(0xc4bba4));
    for (int k = 0; k < 4; k++) { pg_img_rect(im, 4 + k * 16, 8, 10, 15, C(0x3a342e)); pg_img_rect(im, 5 + k * 16, 9, 8, 13, C(0xd2c9b2)); }
    pg_img_rect(im, 4, 20, 56, 3, C(0x3a342e));
    pg_img_rect(im, 5, 21, 54, 1, C(0xe6dec8));
    return icon(r, im);
}

static SDL_Texture *ico_crack(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 4, 26, 56, 32, C(0x2e2a26));
    for (int row = 0; row < 3; row++)
        for (int x = (row & 1) ? -7 : 0; x < 56; x += 14) pg_img_rect(im, 5 + x, 27 + row * 10, 12, 8, C(0x8a8272));
    pg_img_rect(im, 4, 40, 18, 18, 0);
    pg_img_rect(im, 38, 30, 22, 28, 0);
    pg_img_line(im, 22, 28, 30, 58, 2.2f, C(0x14100c));
    for (int k = 0; k < 3; k++) pg_img_rect(im, 6 + k * 18, 14 + (k & 1) * 9, 10, 12 - (k & 1) * 6, C(0x9a927e));
    return icon(r, im);
}

static SDL_Texture *ico_play(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_disc(im, 32, 32, 31, C(0x14502a));
    pg_img_disc(im, 32, 32, 28, C(0x2fc060));
    pg_img_disc(im, 32, 28, 24, C(0x46de78));
    for (int x = 22; x < 46; x++) {
        float k = (float)(x - 22) / 24.0f, hh = 17.0f * (1.0f - k);
        pg_img_rect(im, x, (int)(32.0f - hh), 1, (int)(hh * 2), C(0xffffff));
    }
    return icon(r, im);
}

static SDL_Texture *ico_star(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_star(im, 32, 34, 30, 13, 5, 0, C(0x8a5a10));
    pg_img_star(im, 32, 34, 26, 11, 5, 0, C(0xffc830));
    pg_img_star(im, 30, 31, 14, 6, 5, 0, C(0xfff0a0));
    return icon(r, im);
}

static SDL_Texture *ico_flag(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 14, 4, 4, 58, C(0x6a4a2a));
    pg_img_rect(im, 18, 8, 40, 28, C(0xc0283a));
    pg_img_rect(im, 18, 8, 40, 4, C(0xe8b838));
    pg_img_rect(im, 18, 32, 40, 4, C(0x8a1422));
    pg_img_disc(im, 16, 4, 4, C(0xe8b838));
    return icon(r, im);
}

static SDL_Texture *ico_hand(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 96, 0);
    pg_img_disc(im, 32, 78, 22, PG_ARGB(255, 245, 210, 180));       /* palm */
    pg_img_rect(im, 24, 20, 16, 56, PG_ARGB(255, 245, 210, 180));    /* pointing finger */
    pg_img_disc(im, 32, 22, 8, PG_ARGB(255, 245, 210, 180));
    pg_img_disc(im, 32, 22, 4, PG_ARGB(255, 255, 238, 220));
    pg_img_disc(im, 14, 66, 7, PG_ARGB(255, 240, 200, 168));
    return icon(r, im);
}

void paint_all(SDL_Renderer *r, Tex *t)
{
    memset(t, 0, sizeof *t);
    t->stone = bricks(64, 64, 32, 16, 0x938c7e, 0.35f, 0x4a443c, 3, 3);
    t->glacis = bricks(64, 64, 32, 21, 0x78726a, 0.4f, 0x2f2b28, 7, 9);
    t->walk = bricks(64, 64, 32, 32, 0xa39b88, 0.3f, 0x5a5448, 9, 2);
    for (int i = 0; i < 3; i++) t->grass[i] = grass(i, 31u + (uint32_t)i * 17u);
    {
        PG_Image *im = pg_img_new(16, 16, C(0xe6e6dc));
        pg_img_noise(im, 14, 5);
        t->farfield = finish(im);
    }
    t->mount = mountains(128, 64, 0x6a4f86, 0xffa070, 22.0f, 2.2f, 4, 0);
    t->hills = mountains(128, 40, 0x3c3a62, 0xe07a58, 14.0f, 4.0f, 8, 0);
    t->treeline = mountains(128, 32, 0x1c3a30, 0x4a6a3a, 0, 0, 12, 1);
    t->cloud[0] = sky_cloud(0, 3);
    t->cloud[1] = sky_cloud(1, 9);
    t->tree = tree_tex();
    t->ring = ring_tex();
    t->rock = rock_tex();
    t->bomb = bomb_tex();
    t->leather = leather_tex();
    t->banner = banner_tex();
    t->metal = metal_tex(0x8a93a6);
    t->shield = shield_tex();
    t->plank = plank_tex(0x8a5a30, 15);
    t->roof = roof_tex();
    t->log = plank_tex(0x6a4424, 16);
    t->torchpost = torch_tex();
    /* goblin: bright green; armoured goblin: darker green + steel; troll: slate blue; giant: rust red */
    t->skin[0] = skin_tex(0x6cc040, 0x3a8a24, 21);  t->head[0] = head_tex(0x6cc040, C(0xffe040), 0, 0, 22);  t->cloth[0] = cloth_tex(0x9a3a2a, 0x6a2418, 23);
    t->skin[1] = skin_tex(0x5aa83a, 0x2e7020, 24);  t->head[1] = head_tex(0x5aa83a, C(0xff9a30), 0, 0, 25);  t->cloth[1] = cloth_tex(0x3a5a9a, 0x24386a, 26);
    t->skin[2] = skin_tex(0x6a86b0, 0x3a4a7a, 27);  t->head[2] = head_tex(0x6a86b0, C(0xffd040), 1, 0, 28);  t->cloth[2] = cloth_tex(0xd0782a, 0x8a4a14, 29);
    t->skin[3] = skin_tex(0xc2603a, 0x7a2a1a, 30);  t->head[3] = head_tex(0xc2603a, C(0xfff0a0), 1, 1, 31);  t->cloth[3] = cloth_tex(0xe6e0d0, 0xa8a090, 32);
    t->ico_rock = ico_rock(r);   t->ico_bomb = ico_bomb(r);  t->ico_wall = ico_wall(r);  t->ico_play = ico_play(r);
    t->ico_star = ico_star(r);   t->ico_flag = ico_flag(r);  t->ico_hand = ico_hand(r);  t->ico_crack = ico_crack(r);
}

void paint_free(Tex *t)
{
    SDL_Texture **a[8] = { &t->ico_rock, &t->ico_bomb, &t->ico_wall, &t->ico_play, &t->ico_star, &t->ico_flag, &t->ico_hand, &t->ico_crack };
    for (int i = 0; i < 8; i++) if (*a[i]) { SDL_DestroyTexture(*a[i]); *a[i] = NULL; }
}

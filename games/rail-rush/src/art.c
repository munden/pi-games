/* art.c - every texture is painted at init, every mesh is built from SDK primitives. No files. */
#include "game.h"
#include <stdlib.h>
#include <string.h>

PG_Tex tx[TX_COUNT];
PG_Mesh *mesh[M_COUNT];
CoverArt cover_art[COV_COUNT];
SDL_Texture *ui_tex[UI_COUNT];
int ui_w[UI_COUNT], ui_h[UI_COUNT];

/* ------------------------------------------------------------------ helpers */
static uint32_t hsh(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float hf(int x, int y, int s) { return (float)(hsh(((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)s * 83492791u)) & 0xFFFF) / 65535.0f; }

static PG_Tex finish_img(PG_Image *im, int ps1)
{
    if (ps1) pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}
static PG_Image *img_new_or_die(int w, int h, uint32_t fill)
{
    PG_Image *im = pg_img_new(w, h, fill);
    if (!im) pg_fatal("out of memory (texture)");
    return im;
}
#define C(rgb) PG_RGB24(rgb)

/* filled triangle by scanline (for the warning sign) */
static void img_tri(PG_Image *im, float ax, float ay, float bx, float by, float cx, float cy, uint32_t col)
{
    for (int y = 0; y < im->h; y++)
        for (int x = 0; x < im->w; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
            float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
            float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
            int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
            if (!(neg && pos)) im->px[y * im->w + x] = col;
        }
}

static void grain(PG_Image *im, int amt, uint32_t seed) { pg_img_noise(im, amt, seed); }

/* ------------------------------------------------------------------ textures */
static void paint_actors(void)
{
    /* bot sheet 2x2 of 64: body, dark steel, glow, visor */
    PG_Image *im = img_new_or_die(128, 128, C(0xCFD5DD));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xEEF1F5), C(0xA7B0BE));
    pg_img_frame(im, 2, 2, 60, 60, 2, C(0x7C8696)); pg_img_rect(im, 6, 30, 52, 3, C(0x8D97A6));
    for (int i = 0; i < 4; i++) { pg_img_disc(im, 9.0f + 15.0f * (float)i, 12, 2.2f, C(0x6A7482)); pg_img_disc(im, 9.0f + 15.0f * (float)i, 52, 2.2f, C(0x6A7482)); }
    pg_img_stripes(im, 6, 1, C(0xE8EBF0), C(0xE8EBF0));
    pg_img_gradient_v(im, 64, 0, 64, 64, C(0x4A5262), C(0x232834));
    for (int y = 6; y < 64; y += 14) pg_img_rect(im, 66, y, 60, 2, C(0x14171F));
    for (int x = 70; x < 126; x += 12) pg_img_disc(im, (float)x, 30, 2, C(0x6B7587));
    pg_img_gradient_radial(im, 32, 96, 34, C(0xFFFFFF), C(0xFFC23A));
    pg_img_gradient_v(im, 64, 64, 64, 64, C(0x0B2F66), C(0x2F95FF));
    pg_img_line(im, 70, 120, 100, 68, 5, PG_ARGB(110, 255, 255, 255)); pg_img_line(im, 84, 124, 114, 70, 3, PG_ARGB(80, 255, 255, 255));
    grain(im, 7, 5);
    tx[TX_BOT] = finish_img(im, 1);

    im = img_new_or_die(128, 128, C(0x4B535E));               /* board sheet: tile 0 bullseye (cap uv is radial), tile 1 steel */
    pg_img_rect(im, 0, 0, 64, 64, C(0x2B3140));
    pg_img_disc(im, 32, 32, 32, C(0x2B3140)); pg_img_disc(im, 32, 32, 29, C(0xF4F4F0));
    pg_img_disc(im, 32, 32, 24, C(0xE23B2E)); pg_img_disc(im, 32, 32, 18, C(0xF4F4F0));
    pg_img_disc(im, 32, 32, 12.5f, C(0xE23B2E)); pg_img_disc(im, 32, 32, 6.5f, C(0xFFD23A));
    pg_img_line(im, 14, 14, 22, 8, 3, PG_ARGB(120, 255, 255, 255));
    pg_img_gradient_v(im, 64, 0, 64, 64, C(0x9AA4B1), C(0x59626E)); pg_img_frame(im, 64, 0, 64, 64, 2, C(0x39404A));
    tx[TX_BOARD] = finish_img(im, 1);

    im = img_new_or_die(64, 64, 0x00FFFFFFu);                 /* paint glob, tinted at draw time */
    pg_img_gradient_radial(im, 32, 32, 30, C(0xFFFFFF), C(0xB8B8B8)); pg_img_ring(im, 32, 32, 30, 3, PG_ARGB(255, 120, 120, 120));
    pg_img_disc(im, 22, 20, 7, C(0xFFFFFF));
    tx[TX_BLOB] = finish_img(im, 0);

    im = img_new_or_die(64, 64, 0x00FFFFFFu);                 /* shock ring (additive) */
    pg_img_ring(im, 32, 32, 28, 7, PG_ARGB(160, 255, 255, 255)); pg_img_ring(im, 32, 32, 28, 3, PG_ARGB(255, 255, 255, 255));
    tx[TX_RING] = finish_img(im, 0);

    im = img_new_or_die(64, 64, 0x00000000u);                 /* warning triangle */
    img_tri(im, 32, 3, 61, 58, 3, 58, C(0x2A1A10)); img_tri(im, 32, 13, 53, 53, 11, 53, C(0xFFC81E));
    pg_img_rect(im, 29, 24, 6, 17, C(0x2A1A10)); pg_img_disc(im, 32, 47, 3.4f, C(0x2A1A10));
    tx[TX_WARN] = finish_img(im, 0);

    im = img_new_or_die(64, 64, C(0xB5793C));                 /* crate */
    for (int y = 0; y < 64; y += 16) { pg_img_rect(im, 0, y, 64, 2, C(0x6E4520)); for (int x = (y / 16 % 2) * 20 + 4; x < 64; x += 40) pg_img_rect(im, x, y + 4, 22, 1, PG_ARGB(70, 90, 50, 20)); }
    grain(im, 14, 9); pg_img_frame(im, 0, 0, 64, 64, 5, C(0x7A4B22));
    pg_img_line(im, 4, 4, 60, 60, 5, C(0x8C5A2A)); pg_img_line(im, 60, 4, 4, 60, 5, C(0x8C5A2A));
    for (int i = 0; i < 4; i++) pg_img_disc(im, (i & 1) ? 58 : 6, (i & 2) ? 58 : 6, 2.5f, C(0xC8CDD4));
    tx[TX_CRATE] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0xC83E2A));                 /* drum */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xE2523A), C(0x8E2618));
    for (int y = 6; y < 64; y += 26) pg_img_rect(im, 0, y, 64, 3, C(0x6F1D12));
    pg_img_stripes(im, 8, 8, C(0xFFD21E), C(0x23211F));
    pg_img_rect(im, 0, 0, 64, 18, C(0xD7452D)); pg_img_rect(im, 0, 46, 64, 18, C(0xB93421));
    pg_img_gradient_v(im, 0, 0, 64, 18, C(0xE8583F), C(0xC83E2A)); pg_img_gradient_v(im, 0, 46, 64, 18, C(0xB93421), C(0x8E2618));
    for (int x = 0; x < 64; x += 16) pg_img_rect(im, x, 0, 1, 64, PG_ARGB(60, 0, 0, 0));
    grain(im, 8, 4);
    tx[TX_BARREL] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x9EA19A));                 /* jersey barrier */
    grain(im, 14, 3);
    pg_img_stripes(im, 10, 10, C(0xE9E9E4), C(0xD8362C));
    pg_img_rect(im, 0, 20, 64, 44, C(0x9A9D96)); grain(im, 14, 8);
    pg_img_rect(im, 0, 20, 64, 2, C(0x6E716B));
    for (int i = 0; i < 6; i++) pg_img_disc(im, (float)(hsh((uint32_t)i) % 60), 24.0f + (float)(hsh((uint32_t)i + 9) % 34), 2.0f, C(0x80837D));
    tx[TX_BARRIER] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x6F7F90));                 /* rooftop air unit */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x8EA0B2), C(0x586878));
    pg_img_disc(im, 32, 32, 25, C(0x3A4654)); pg_img_ring(im, 32, 32, 23, 3, C(0xA9B6C4)); pg_img_ring(im, 32, 32, 15, 2, C(0x8896A5));
    for (int i = 0; i < 6; i++) { float a = (float)i * PG_PI / 3.0f; pg_img_line(im, 32 + cosf(a) * 4, 32 + sinf(a) * 4, 32 + cosf(a) * 23, 32 + sinf(a) * 23, 2, C(0x8896A5)); }
    pg_img_disc(im, 32, 32, 5, C(0xC9D2DC)); pg_img_frame(im, 0, 0, 64, 64, 2, C(0x3B4755)); grain(im, 7, 6);
    tx[TX_VENT] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x2A3F4C));                 /* lab console */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x3B566A), C(0x1D2C37));
    pg_img_rect(im, 6, 6, 52, 22, C(0x0B1E22)); for (int y = 9; y < 26; y += 4) pg_img_rect(im, 9, y, 20 + (int)(hsh((uint32_t)y) % 24), 2, C(0x3CF0A0));
    for (int i = 0; i < 6; i++) pg_img_disc(im, 10.0f + 9.0f * (float)i, 40, 3.2f, (i % 3 == 0) ? C(0xFF5A4A) : (i % 3 == 1) ? C(0xFFD23A) : C(0x4AE0FF));
    for (int i = 0; i < 4; i++) pg_img_rect(im, 10 + i * 13, 50, 7, 8, C(0x95A7B5));
    pg_img_frame(im, 0, 0, 64, 64, 3, C(0x161F27)); grain(im, 6, 2);
    tx[TX_CONSOLE] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0xE6E6E6));                 /* short cargo box */
    for (int x = 0; x < 64; x += 4) { pg_img_rect(im, x, 0, 2, 64, C(0xFFFFFF)); pg_img_rect(im, x + 2, 0, 2, 64, C(0xBDBDBD)); }
    pg_img_rect(im, 10, 22, 44, 20, C(0xE8E8E8)); pg_img_frame(im, 10, 22, 44, 20, 2, C(0x555B66)); pg_img_text(im, 14, 28, 2, C(0x3A404C), "PG");
    pg_img_frame(im, 0, 0, 64, 64, 3, C(0x8A8F98)); grain(im, 10, 3);
    tx[TX_BOXCOV] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0xE7B93A));                 /* gold */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xFFE27A), C(0xC98A12));
    pg_img_line(im, 0, 54, 54, 0, 8, PG_ARGB(120, 255, 250, 200)); grain(im, 10, 11);
    tx[TX_GOLD] = finish_img(im, 1);

    im = img_new_or_die(128, 128, C(0xF2B41E));               /* boss sheet: hazard plate, steel, red, screen */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xFFD23A), C(0xE0951A)); pg_img_frame(im, 2, 2, 60, 60, 3, C(0xB86F10));
    for (int i = 0; i < 4; i++) pg_img_disc(im, (i & 1) ? 56 : 8, (i & 2) ? 56 : 8, 3, C(0x8A5208));
    pg_img_stripes(im, 7, 7, C(0x2A2A2E), C(0xFFD23A)); pg_img_rect(im, 0, 12, 64, 40, C(0xF2B41E)); pg_img_gradient_v(im, 0, 12, 64, 40, C(0xFFD23A), C(0xE0951A));
    pg_img_frame(im, 2, 12, 60, 40, 2, C(0xB86F10));
    pg_img_gradient_v(im, 64, 0, 64, 64, C(0x565E6E), C(0x2A303C)); for (int y = 8; y < 64; y += 16) pg_img_rect(im, 66, y, 60, 2, C(0x14171F));
    pg_img_gradient_v(im, 0, 64, 64, 64, C(0xFF6A3A), C(0xC02A1A)); pg_img_frame(im, 2, 66, 60, 60, 2, C(0x701510));
    pg_img_gradient_v(im, 64, 64, 64, 64, C(0x2AE8FF), C(0x0A6A9A));
    for (int y = 70; y < 126; y += 6) pg_img_rect(im, 70, y, 30 + (int)(hsh((uint32_t)y) % 28), 2, C(0xCFFFFF));
    grain(im, 8, 21);
    tx[TX_BOSS] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x7D8794));                 /* generic steel */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x9AA4B1), C(0x636D7A));
    pg_img_frame(im, 0, 0, 64, 64, 2, C(0x4B535E)); pg_img_rect(im, 0, 31, 64, 2, C(0x4B535E)); pg_img_rect(im, 31, 0, 2, 64, C(0x4B535E));
    for (int i = 0; i < 4; i++) pg_img_disc(im, (i & 1) ? 56 : 8, (i & 2) ? 56 : 8, 2, C(0x39404A));
    grain(im, 9, 12);
    tx[TX_METAL] = finish_img(im, 1);
}

static void paint_harbour(void)
{
    PG_Image *im = img_new_or_die(128, 128, C(0x6F5A48));       /* dock planks */
    for (int y = 0; y < 128; y += 16) {
        float k = 0.82f + hf(0, y, 1) * 0.3f;
        pg_img_rect(im, 0, y, 128, 15, pg_argb_scale(C(0x8A6E54), k));
        for (int x = 0; x < 128; x += 2) if (hf(x, y, 2) > 0.7f) pg_img_rect(im, x, y + 1 + (int)(hf(x, y, 3) * 12), 2, 1, PG_ARGB(70, 50, 36, 24));
        pg_img_rect(im, 0, y + 15, 128, 1, C(0x2C2118));
        pg_img_rect(im, (int)(hf(1, y, 4) * 110.0f) + 8, y, 1, 15, C(0x2C2118));
        pg_img_disc(im, 6, (float)y + 8, 1.5f, C(0x3A3A40)); pg_img_disc(im, 122, (float)y + 8, 1.5f, C(0x3A3A40));
    }
    pg_img_disc(im, 70, 50, 14, PG_ARGB(40, 20, 30, 40)); pg_img_disc(im, 30, 100, 10, PG_ARGB(40, 20, 30, 40));
    grain(im, 12, 15);
    tx[TX_PLANK] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x1B4C74));                  /* water */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x216090), C(0x143E64));
    for (int y = 4; y < 64; y += 8) for (int x = 0; x < 64; x++) { int yy = y + (int)(sinf((float)x * 0.35f + (float)y) * 2.0f); pg_img_rect(im, x, yy, 1, 1, C(0x7FC4E8)); if ((x & 3) == 0) pg_img_rect(im, x, yy + 1, 1, 1, C(0x4A94C0)); }
    grain(im, 8, 6);
    tx[TX_WATER] = finish_img(im, 1);

    im = img_new_or_die(128, 64, C(0xE9E9E9));                 /* container side (tinted per instance) */
    for (int x = 0; x < 128; x += 4) { pg_img_rect(im, x, 0, 2, 64, C(0xFFFFFF)); pg_img_rect(im, x + 2, 0, 2, 64, C(0xB4B4B4)); }
    pg_img_rect(im, 0, 0, 128, 5, C(0xC8C8C8)); pg_img_rect(im, 0, 59, 128, 5, C(0xA8A8A8));
    pg_img_rect(im, 112, 5, 2, 54, C(0x777777)); pg_img_rect(im, 116, 5, 2, 54, C(0x777777));
    for (int y = 12; y < 54; y += 14) { pg_img_rect(im, 110, y, 10, 3, C(0x5A5A5A)); }
    pg_img_text(im, 10, 22, 2, C(0x4A4A52), "PG"); pg_img_text(im, 10, 40, 1, C(0x4A4A52), "7731 0");
    for (int i = 0; i < 40; i++) pg_img_rect(im, (int)(hf(i, 1, 7) * 126), (int)(hf(i, 2, 7) * 60), 1, 3 + (int)(hf(i, 3, 7) * 10), PG_ARGB(60, 120, 70, 40));
    grain(im, 10, 18);
    tx[TX_CONTAINER] = finish_img(im, 1);

    im = img_new_or_die(128, 128, C(0xA98760));                /* warehouse wall */
    for (int x = 0; x < 128; x += 8) { pg_img_rect(im, x, 0, 4, 128, C(0xBE9B70)); pg_img_rect(im, x + 4, 0, 4, 128, C(0x8D6D48)); }
    pg_img_rect(im, 0, 0, 128, 8, C(0x5A4630));
    for (int i = 0; i < 4; i++) { int x = 8 + i * 30; pg_img_rect(im, x, 28, 22, 20, C(0x1A222E)); pg_img_gradient_v(im, x + 2, 30, 18, 16, (i & 1) ? C(0xFFC25A) : C(0x2C3E55), (i & 1) ? C(0xFF8F2A) : C(0x1A222E)); pg_img_frame(im, x, 28, 22, 20, 2, C(0x4A3A28)); }
    pg_img_rect(im, 0, 124, 128, 4, C(0x4A3A28));
    for (int i = 0; i < 30; i++) pg_img_rect(im, (int)(hf(i, 4, 8) * 126), 50 + (int)(hf(i, 5, 8) * 60), 1, 6 + (int)(hf(i, 6, 8) * 20), PG_ARGB(60, 110, 50, 20));
    grain(im, 10, 19);
    tx[TX_WAREHOUSE] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0xF0B520));                  /* crane steel */
    pg_img_rect(im, 0, 0, 64, 8, C(0x2A2A2E)); pg_img_stripes(im, 8, 8, C(0x2A2A2E), C(0xF0B520)); pg_img_rect(im, 0, 8, 64, 56, C(0xF0B520));
    pg_img_gradient_v(im, 0, 8, 64, 56, C(0xF8C838), C(0xC88A10));
    pg_img_line(im, 2, 10, 62, 62, 4, C(0x7A5208)); pg_img_line(im, 62, 10, 2, 62, 4, C(0x7A5208)); pg_img_frame(im, 0, 8, 64, 56, 4, C(0x7A5208));
    grain(im, 10, 20);
    tx[TX_CRANE] = finish_img(im, 1);

    im = img_new_or_die(128, 64, 0x00000000u);                 /* far harbour skyline: hazy silhouettes (alpha) */
    uint32_t sil = C(0x4A3A66), sil2 = C(0x5E4A78);
    for (int i = 0; i < 9; i++) { int w = 10 + (int)(hf(i, 1, 30) * 10), h = 10 + (int)(hf(i, 2, 30) * 18), x = i * 14; pg_img_rect(im, x, 64 - h, w, h, i % 2 ? sil : sil2); for (int k = 0; k < 4; k++) if (hf(i, k, 31) > 0.4f) pg_img_rect(im, x + 2 + k * 2, 64 - h + 3 + (k & 1) * 4, 1, 1, C(0xFFB45A)); }
    for (int c = 0; c < 2; c++) { int x = 24 + c * 70; pg_img_rect(im, x, 14, 3, 50, sil); pg_img_rect(im, x + 14, 14, 3, 50, sil); pg_img_rect(im, x - 14, 14, 46, 3, sil); pg_img_rect(im, x - 14, 14, 3, 14, sil); pg_img_line(im, (float)x, 14, (float)x + 14, 64, 1.5f, sil); }
    pg_img_rect(im, 0, 58, 128, 6, sil);
    tx[TX_SKYL1] = finish_img(im, 0);
}

static void paint_roof(void)
{
    PG_Image *im = img_new_or_die(128, 128, C(0x3C3F47));      /* roof: gravel, seams, puddles */
    grain(im, 18, 31);
    for (int i = 0; i < 180; i++) pg_img_disc(im, hf(i, 1, 32) * 128, hf(i, 2, 32) * 128, 0.8f, hf(i, 3, 32) > 0.5f ? C(0x5A5E68) : C(0x2A2C32));
    pg_img_rect(im, 0, 62, 128, 4, C(0x23252B)); pg_img_rect(im, 62, 0, 4, 128, C(0x23252B));
    pg_img_rect(im, 0, 66, 128, 1, C(0x676B76)); pg_img_rect(im, 66, 0, 1, 128, C(0x676B76));
    pg_img_disc(im, 28, 30, 15, PG_ARGB(70, 70, 120, 190)); pg_img_disc(im, 98, 98, 12, PG_ARGB(70, 70, 120, 190));
    pg_img_ring(im, 28, 30, 15, 1.5f, PG_ARGB(90, 170, 210, 255));
    tx[TX_ROOF] = finish_img(im, 1);

    im = img_new_or_die(128, 128, C(0x1B2340));                /* night facade with lit windows */
    pg_img_gradient_v(im, 0, 0, 128, 128, C(0x232C50), C(0x151B33));
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        float r = hf(x, y, 40); uint32_t col = r > 0.62f ? C(0xFFD27A) : r > 0.5f ? C(0x7AE0FF) : r > 0.42f ? C(0xFF8FB0) : C(0x0E1226);
        pg_img_rect(im, x * 16 + 3, y * 16 + 3, 10, 11, col); if (r > 0.5f) pg_img_rect(im, x * 16 + 3, y * 16 + 3, 10, 3, pg_argb_scale(col, 1.2f));
        pg_img_frame(im, x * 16 + 2, y * 16 + 2, 12, 13, 1, C(0x2C3660));
    }
    grain(im, 6, 41);
    tx[TX_BLDG] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x8A5E36));                  /* water tank staves */
    for (int x = 0; x < 64; x += 8) { pg_img_rect(im, x, 0, 7, 64, pg_argb_scale(C(0x9A6C40), 0.85f + hf(x, 0, 42) * 0.3f)); pg_img_rect(im, x + 7, 0, 1, 64, C(0x4A2E18)); }
    pg_img_rect(im, 0, 10, 64, 4, C(0x3A4048)); pg_img_rect(im, 0, 48, 64, 4, C(0x3A4048)); grain(im, 10, 43);
    tx[TX_TANK] = finish_img(im, 1);

    im = img_new_or_die(128, 64, C(0x1A1030));                 /* neon billboard */
    pg_img_gradient_v(im, 0, 0, 128, 64, C(0x2A1450), C(0x120A28));
    pg_img_frame(im, 2, 2, 124, 60, 3, C(0xFF4FD8)); pg_img_frame(im, 6, 6, 116, 52, 1, C(0x4AF0FF));
    pg_img_ring(im, 36, 32, 17, 5, C(0xFFE24A)); for (int i = 0; i < 8; i++) { float a = (float)i * PG_PI / 4.0f; pg_img_line(im, 36 + cosf(a) * 18, 32 + sinf(a) * 18, 36 + cosf(a) * 25, 32 + sinf(a) * 25, 5, C(0xFFE24A)); }
    pg_img_disc(im, 36, 32, 6, C(0xFF4FD8));
    pg_img_star(im, 90, 24, 14, 6, 5, 0.1f, C(0x4AF0FF)); pg_img_rect(im, 70, 46, 46, 5, C(0xFF4FD8)); pg_img_rect(im, 76, 54, 34, 3, C(0xFFE24A));
    tx[TX_BILL] = finish_img(im, 0);

    im = img_new_or_die(128, 64, 0x00000000u);                 /* far city skyline (alpha) */
    for (int i = 0; i < 10; i++) {
        int w = 9 + (int)(hf(i, 1, 50) * 9), h = 16 + (int)(hf(i, 2, 50) * 40), x = i * 13 - 2;
        pg_img_rect(im, x, 64 - h, w, h, i % 2 ? C(0x1C2447) : C(0x262F58));
        for (int y = 64 - h + 3; y < 62; y += 4) for (int k = 0; k < w - 3; k += 3) if (hf(x + k, y, 51) > 0.55f) pg_img_rect(im, x + 2 + k, y, 1, 2, hf(x, y, 52) > 0.5f ? C(0xFFD27A) : C(0x7AE0FF));
        if (i % 4 == 1) pg_img_rect(im, x + w / 2, 64 - h - 8, 1, 8, C(0x262F58));
    }
    tx[TX_SKYL2] = finish_img(im, 0);
}

static void paint_lab(void)
{
    PG_Image *im = img_new_or_die(128, 128, C(0x23434F));      /* lab floor: glossy tiles */
    for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) {
        pg_img_gradient_v(im, x * 64, y * 64, 64, 64, ((x + y) & 1) ? C(0x2E5866) : C(0x1F3C48), ((x + y) & 1) ? C(0x244652) : C(0x17303A));
        pg_img_frame(im, x * 64, y * 64, 64, 64, 2, C(0x5FB4C8));
        pg_img_line(im, (float)(x * 64 + 8), (float)(y * 64 + 56), (float)(x * 64 + 30), (float)(y * 64 + 34), 3, PG_ARGB(40, 255, 255, 255));
        pg_img_disc(im, (float)(x * 64 + 6), (float)(y * 64 + 6), 1.6f, C(0x9FD8E8)); pg_img_disc(im, (float)(x * 64 + 58), (float)(y * 64 + 58), 1.6f, C(0x9FD8E8));
    }
    pg_img_rect(im, 60, 0, 8, 128, C(0x1A2E36)); pg_img_rect(im, 0, 60, 128, 8, C(0x1A2E36));
    grain(im, 7, 61);
    tx[TX_LABFLOOR] = finish_img(im, 1);

    im = img_new_or_die(128, 128, C(0x8A9FB0));                /* lab wall */
    pg_img_gradient_v(im, 0, 0, 128, 128, C(0xA5B8C8), C(0x6C8194));
    pg_img_rect(im, 0, 62, 128, 3, C(0x41505E)); pg_img_rect(im, 63, 0, 3, 128, C(0x41505E));
    pg_img_rect(im, 8, 14, 48, 32, C(0x0E2230)); pg_img_gradient_v(im, 10, 16, 44, 28, C(0x2AD4F0), C(0x0E5C80)); pg_img_line(im, 14, 40, 34, 18, 4, PG_ARGB(90, 255, 255, 255)); pg_img_frame(im, 8, 14, 48, 32, 3, C(0x3C4A58));
    for (int y = 76; y < 120; y += 6) pg_img_rect(im, 76, y, 40, 3, C(0x41505E));
    pg_img_rect(im, 8, 78, 48, 10, C(0xFFFFFF)); pg_img_rect(im, 8, 100, 48, 4, C(0xFF8A3A));
    for (int i = 0; i < 4; i++) pg_img_disc(im, 70.0f + (float)i * 14, 24, 3, i % 2 ? C(0x3CF0A0) : C(0xFF5A4A));
    grain(im, 7, 62);
    tx[TX_LABWALL] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x2B3440));                  /* ceiling with a light panel */
    pg_img_frame(im, 0, 0, 64, 64, 3, C(0x161C24)); pg_img_rect(im, 10, 18, 44, 28, C(0xE8FCFF)); pg_img_gradient_v(im, 10, 18, 44, 28, C(0xFFFFFF), C(0xBFEFF8)); pg_img_frame(im, 10, 18, 44, 28, 2, C(0x8AA0B0));
    grain(im, 6, 63);
    tx[TX_CEIL] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x8C96A2));                  /* pipe (u runs around the tube) */
    for (int x = 0; x < 64; x++) { float k = 0.55f + 0.7f * sinf((float)x / 64.0f * PG_PI); pg_img_rect(im, x, 0, 1, 64, pg_argb_scale(C(0xB4BEC8), k)); }
    pg_img_rect(im, 0, 8, 64, 6, C(0x4A525C)); pg_img_rect(im, 0, 50, 64, 6, C(0x4A525C)); pg_img_stripes(im, 4, 4, C(0xE8B823), C(0x23232A)); pg_img_rect(im, 0, 0, 64, 6, C(0x4A525C)); pg_img_rect(im, 0, 14, 64, 36, 0);
    for (int x = 0; x < 64; x++) { float k = 0.55f + 0.7f * sinf((float)x / 64.0f * PG_PI); pg_img_rect(im, x, 14, 1, 36, pg_argb_scale(C(0xB4BEC8), k)); }
    grain(im, 8, 64);
    tx[TX_PIPE] = finish_img(im, 1);

    im = img_new_or_die(64, 64, C(0x12B870));                  /* glowing glass tube */
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x5CFFB0), C(0x0A7A52));
    for (int i = 0; i < 12; i++) pg_img_disc(im, hf(i, 1, 65) * 64, hf(i, 2, 65) * 64, 1.5f + hf(i, 3, 65) * 3, PG_ARGB(150, 220, 255, 235));
    pg_img_rect(im, 10, 0, 6, 64, PG_ARGB(70, 255, 255, 255));
    tx[TX_GLASS] = finish_img(im, 1);

    im = img_new_or_die(128, 128, C(0x3A4250));                /* finale door: vault with hazard rim */
    pg_img_gradient_v(im, 0, 0, 128, 128, C(0x59627A), C(0x2A303C));
    pg_img_disc(im, 64, 64, 60, C(0x1E232D)); pg_img_ring(im, 64, 64, 56, 6, C(0xE8B823)); pg_img_ring(im, 64, 64, 44, 3, C(0x8892A6));
    for (int i = 0; i < 12; i++) { float a = (float)i * PG_TAU / 12.0f; pg_img_line(im, 64 + cosf(a) * 44, 64 + sinf(a) * 44, 64 + cosf(a) * 56, 64 + sinf(a) * 56, 3, C(0x23232A)); }
    pg_img_star(im, 64, 64, 28, 12, 8, 0.2f, C(0xFF5A3A)); pg_img_disc(im, 64, 64, 10, C(0xFFD23A));
    grain(im, 7, 66);
    tx[TX_DOOR] = finish_img(im, 1);
}

/* ------------------------------------------------------------------ mesh builder */
typedef struct { PG_Vertex *v; uint16_t *ix; int nv, ni, cv, ci; } MB;
static void mb_init(MB *b)
{
    b->cv = 6000; b->ci = 24000; b->nv = b->ni = 0;
    b->v = malloc(sizeof(PG_Vertex) * (size_t)b->cv); b->ix = malloc(sizeof(uint16_t) * (size_t)b->ci);
    if (!b->v || !b->ix) pg_fatal("out of memory (mesh builder)");
}
static PG_M4 xf(float x, float y, float z, float rx, float ry, float rz)
{
    return pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_mul(pg_m4_rot_y(ry), pg_m4_mul(pg_m4_rot_x(rx), pg_m4_rot_z(rz))));
}
/* add src transformed by m; tile >= 0 maps uv into one quadrant of a 2x2 sheet */
static void mb_add(MB *b, PG_Mesh *src, PG_M4 m, PG_Color tint, int tile)
{
    if (b->nv + src->nv > b->cv || b->ni + src->ni > b->ci) pg_fatal("mesh builder overflow");
    PG_V3 o0 = pg_m4_apply(&m, pg_v3(0, 0, 0));
    for (int i = 0; i < src->nv; i++) {
        PG_Vertex v = src->v[i];
        PG_V3 p = pg_m4_apply(&m, pg_v3(v.x, v.y, v.z)), n = pg_v3_sub(pg_m4_apply(&m, pg_v3(v.nx, v.ny, v.nz)), o0);
        n = pg_v3_norm(n);
        v.x = p.x; v.y = p.y; v.z = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z;
        if (tile >= 0) { float u0 = (float)(tile & 1) * 0.5f + 0.02f, v0 = (float)(tile >> 1) * 0.5f + 0.02f; v.u = u0 + v.u * 0.46f; v.v = v0 + v.v * 0.46f; }
        v.c = pg_rgba((uint8_t)(v.c.r * tint.r / 255), (uint8_t)(v.c.g * tint.g / 255), (uint8_t)(v.c.b * tint.b / 255), v.c.a);
        b->v[b->nv + i] = v;
    }
    for (int i = 0; i < src->ni; i++) b->ix[b->ni + i] = (uint16_t)(src->idx[i] + b->nv);
    b->nv += src->nv; b->ni += src->ni;
    pg_mesh_free(src);
}
static PG_Mesh *mb_done(MB *b)
{
    PG_Mesh *m = pg_mesh_build(b->v, b->nv, b->ix, b->ni);
    free(b->v); free(b->ix);
    if (!m) pg_fatal("out of memory (mesh)");
    return m;
}
#define W3 pg_rgb(255, 255, 255)

static PG_M4 flat(PG_M4 m, float sx, float sy, float sz) { return pg_m4_mul(m, pg_m4_scale(sx, sy, sz)); }

static void build_actors(void)
{
    MB b;
    /* ---- bot: base, torso, head, visor, antenna, one fixed arm ---- */
    mb_init(&b);
    mb_add(&b, pg_mesh_cylinder(30, 15, 20), xf(0, 17, 0, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_torus(30, 4, 20, 8), xf(0, 31, 0, 0, 0, 0), pg_rgb(255, 210, 90), 2);
    mb_add(&b, pg_mesh_bevel_box(36, 38, 27, 11), xf(0, 70, 0, 0, 0, 0), W3, 0);
    mb_add(&b, pg_mesh_bevel_box(18, 12, 4, 3), xf(0, 78, 27, 0, 0, 0), W3, 3);           /* chest window */
    mb_add(&b, pg_mesh_cylinder(11, 6, 12), xf(0, 112, 0, 0, 0, 0), W3, 1);               /* neck */
    mb_add(&b, pg_mesh_sphere(30, 20, 14), flat(xf(0, 136, 0, 0, 0, 0), 1.05f, 0.9f, 0.95f), W3, 0);
    mb_add(&b, pg_mesh_bevel_box(24, 10, 6, 3), xf(0, 138, 24, 0.05f, 0, 0), W3, 3);      /* visor */
    mb_add(&b, pg_mesh_cylinder(2.5f, 13, 8), xf(0, 170, 0, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_sphere(7, 10, 8), xf(0, 185, 0, 0, 0, 0), W3, 2);
    mb_add(&b, pg_mesh_cylinder(9, 24, 12), xf(-48, 74, 0, 0, 0, 0.12f), W3, 1);          /* left arm */
    mb_add(&b, pg_mesh_sphere(13, 12, 8), xf(-52, 46, 0, 0, 0, 0), W3, 0);
    mesh[M_BOT] = mb_done(&b);

    /* the throwing arm: pivot at the shoulder, hangs down -y; rotate about z to raise it */
    mb_init(&b);
    mb_add(&b, pg_mesh_sphere(12, 10, 8), xf(0, 0, 0, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_cylinder(9, 24, 12), xf(0, -26, 0, 0, 0, 0), W3, 0);
    mb_add(&b, pg_mesh_sphere(15, 14, 10), xf(0, -56, 0, 0, 0, 0), pg_rgb(255, 230, 120), 2);   /* a glowing paint ball in the hand */
    mesh[M_BOTARM] = mb_done(&b);

    /* ---- drone: dome body, ring, four arms, belly pot ---- */
    mb_init(&b);
    mb_add(&b, pg_mesh_sphere(34, 20, 14), flat(xf(0, 0, 0, 0, 0, 0), 1, 0.72f, 1), W3, 0);
    mb_add(&b, pg_mesh_torus(38, 6, 22, 8), xf(0, -2, 0, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_sphere(15, 14, 10), flat(xf(0, 3, 29, 0, 0, 0), 1.2f, 0.8f, 0.7f), W3, 3);
    mb_add(&b, pg_mesh_sphere(13, 12, 8), xf(0, -27, 0, 0, 0, 0), W3, 2);
    for (int i = 0; i < 4; i++) {
        float a = PG_PI * 0.25f + (float)i * PG_PI * 0.5f, ca = cosf(a), sa = sinf(a);
        mb_add(&b, pg_mesh_bevel_box(24, 3.5f, 4.5f, 1.5f), xf(ca * 45, 8, sa * 45, 0, -a, 0), W3, 1);
        mb_add(&b, pg_mesh_cylinder(6, 8, 10), xf(ca * 66, 12, sa * 66, 0, 0, 0), W3, 1);
    }
    mesh[M_DRONE] = mb_done(&b);
    mb_init(&b);                                              /* rotor: hub + two blades */
    mb_add(&b, pg_mesh_cylinder(4, 3, 8), xf(0, 0, 0, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_bevel_box(26, 1.2f, 4.5f, 1), xf(0, 0, 0, 0, 0, 0), W3, 2);
    mb_add(&b, pg_mesh_bevel_box(26, 1.2f, 4.5f, 1), xf(0, 0, 0, 0, PG_PI * 0.5f, 0), W3, 2);
    mesh[M_ROTOR] = mb_done(&b);

    /* ---- pop-up board: one disc (its cap carries the bullseye), steel post and foot ---- */
    mb_init(&b);
    mb_add(&b, pg_mesh_cylinder(54, 7, 32), xf(0, 80, 0, PG_PI * 0.5f, 0, 0), W3, 0);
    mb_add(&b, pg_mesh_bevel_box(7, 40, 5, 2), xf(0, 25, -14, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_bevel_box(34, 6, 18, 3), xf(0, 4, -8, 0, 0, 0), W3, 1);
    mesh[M_BOARD] = mb_done(&b);

    /* ---- weak-point pod (finale) and its lid ---- */
    mb_init(&b);
    mb_add(&b, pg_mesh_sphere(36, 20, 14), xf(0, 0, 0, 0, 0, 0), W3, 2);
    mb_add(&b, pg_mesh_torus(38, 7, 24, 8), xf(0, 0, 0, PG_PI * 0.5f, 0, 0), W3, 1);
    mesh[M_POD] = mb_done(&b);
    mb_init(&b);
    mb_add(&b, pg_mesh_cylinder(46, 7, 24), xf(0, 0, 4, PG_PI * 0.5f, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_sphere(10, 10, 8), xf(0, 0, 14, 0, 0, 0), W3, 0);
    mesh[M_LID] = mb_done(&b);

    /* ---- the big machine (faces +z), origin on the floor ---- */
    mb_init(&b);
    for (int s = -1; s <= 1; s += 2) {
        mb_add(&b, pg_mesh_bevel_box(46, 28, 105, 10), xf((float)s * 128, 28, 0, 0, 0, 0), W3, 1);
        for (int k = -1; k <= 1; k++) mb_add(&b, pg_mesh_cylinder(21, 49, 12), xf((float)s * 128, 22, (float)k * 68, 0, 0, PG_PI * 0.5f), W3, 1);
    }
    mb_add(&b, pg_mesh_bevel_box(150, 105, 92, 18), xf(0, 175, 0, 0, 0, 0), W3, 0);
    mb_add(&b, pg_mesh_bevel_box(130, 22, 8, 4), xf(0, 120, 90, 0, 0, 0), W3, 1);         /* grille */
    mb_add(&b, pg_mesh_bevel_box(96, 20, 7, 5), xf(0, 206, 90, 0, 0, 0), W3, 3);          /* control window */
    mb_add(&b, pg_mesh_bevel_box(120, 36, 70, 12), xf(0, 300, -10, 0, 0, 0), W3, 0);
    mb_add(&b, pg_mesh_cylinder(24, 40, 14), xf(-60, 345, -40, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_cylinder(24, 40, 14), xf(60, 345, -40, 0, 0, 0), W3, 1);
    mb_add(&b, pg_mesh_torus(26, 6, 14, 6), xf(-60, 385, -40, 0, 0, 0), W3, 2);
    mb_add(&b, pg_mesh_torus(26, 6, 14, 6), xf(60, 385, -40, 0, 0, 0), W3, 2);
    for (int s = -1; s <= 1; s += 2) {                                                      /* shoulders and hose arms with paint nozzles */
        mb_add(&b, pg_mesh_sphere(52, 20, 14), xf((float)s * 168, 215, 20, 0, 0, 0), W3, 1);
        mb_add(&b, pg_mesh_cylinder(18, 55, 12), xf((float)s * 200, 140, 55, 0.35f, 0, (float)s * -0.15f), W3, 1);
        mb_add(&b, pg_mesh_sphere(27, 14, 10), xf((float)s * 208, 85, 100, 0, 0, 0), W3, 2);
    }
    mesh[M_BOSS] = mb_done(&b);

    /* ---- the golden gear (face to +z) ---- */
    mb_init(&b);
    mb_add(&b, pg_mesh_cylinder(42, 8, 28), xf(0, 0, 0, PG_PI * 0.5f, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_torus(42, 7, 28, 8), xf(0, 0, 0, PG_PI * 0.5f, 0, 0), pg_rgb(255, 235, 170), -1);
    mb_add(&b, pg_mesh_torus(16, 5, 20, 8), xf(0, 0, 7, PG_PI * 0.5f, 0, 0), pg_rgb(150, 100, 20), -1);
    for (int i = 0; i < 10; i++) {
        float a = (float)i * PG_TAU / 10.0f;
        mb_add(&b, pg_mesh_bevel_box(10, 11, 8, 3), xf(cosf(a) * 50, sinf(a) * 50, 0, 0, 0, a - PG_PI * 0.5f), W3, -1);
    }
    mesh[M_GEAR] = mb_done(&b);

    mesh[M_SHARD_BOX] = pg_mesh_bevel_box(14, 10, 8, 3);
    mesh[M_SHARD_SPH] = pg_mesh_sphere(11, 10, 7);
}

/* scenery composites */
static void build_scenery(void)
{
    MB b;
    mb_init(&b);                                              /* gantry crane, 520 high, spans x +-150 */
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) mb_add(&b, pg_mesh_bevel_box(10, 190, 10, 3), xf((float)sx * 150, 190, (float)sz * 60, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(180, 14, 80, 4), xf(0, 380, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(420, 18, 26, 4), xf(100, 470, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(34, 28, 30, 6), xf(60, 438, 0, 0, 0, 0), pg_rgb(220, 220, 255), -1);
    mb_add(&b, pg_mesh_cylinder(3, 100, 6), xf(60, 360, 0, 0, 0, 0), W3, -1);
    for (int s = -1; s <= 1; s += 2) mb_add(&b, pg_mesh_bevel_box(8, 120, 6, 2), xf((float)s * 150, 190, 0, 0, 0, 0.0f), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(150, 6, 6, 2), xf(0, 300, 60, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(150, 6, 6, 2), xf(0, 300, -60, 0, 0, 0), W3, -1);
    mesh[M_CRANE] = mb_done(&b);

    mb_init(&b);                                              /* street lamp (head lit by a glow sprite) */
    mb_add(&b, pg_mesh_cylinder(5, 110, 10), xf(0, 110, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_cylinder(10, 10, 10), xf(0, 8, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(30, 4, 8, 2), xf(18, 222, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(18, 6, 12, 3), xf(40, 216, 0, 0, 0, 0), W3, -1);
    mesh[M_LAMP] = mb_done(&b);

    mb_init(&b);                                              /* rooftop water tank legs + cone roof */
    for (int i = 0; i < 4; i++) { float a = (float)i * PG_PI * 0.5f + PG_PI * 0.25f; mb_add(&b, pg_mesh_cylinder(5, 55, 8), xf(cosf(a) * 38, 55, sinf(a) * 38, 0, 0, 0), W3, -1); }
    mb_add(&b, pg_mesh_cylinder(52, 6, 20), xf(0, 112, 0, 0, 0, 0), W3, -1);
    mesh[M_TANKLEG] = mb_done(&b);

    mb_init(&b);                                              /* billboard post (the board itself is a quad prop) */
    mb_add(&b, pg_mesh_bevel_box(8, 120, 8, 2), xf(-70, 120, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(8, 120, 8, 2), xf(70, 120, 0, 0, 0, 0), W3, -1);
    mb_add(&b, pg_mesh_bevel_box(90, 4, 4, 1), xf(0, 200, -8, 0, 0, 0), W3, -1);
    mesh[M_BILLPOST] = mb_done(&b);

    mb_init(&b);                                              /* antenna mast */
    mb_add(&b, pg_mesh_cylinder(4, 150, 8), xf(0, 150, 0, 0, 0, 0), W3, -1);
    for (int i = 0; i < 3; i++) mb_add(&b, pg_mesh_bevel_box(26 - (float)i * 6, 2.5f, 2.5f, 1), xf(0, 150 + (float)i * 50, 0, 0, (float)i, 0), W3, -1);
    mesh[M_MAST] = mb_done(&b);
}

/* ------------------------------------------------------------------ 2D overlay text art */
/* paint text as a mask, then give it a gradient fill, a dark outline and a drop shadow */
static SDL_Texture *text_tex(SDL_Renderer *r, const char *s, int scale, uint32_t top, uint32_t bot, uint32_t edge, int *ow, int *oh)
{
    int pad = 8, tw = pg_text_width_px(s, scale), th = 7 * scale;
    int w = tw + pad * 2 + 4, h = th + pad * 2 + 4;
    PG_Image *m = img_new_or_die(w, h, 0), *o = img_new_or_die(w, h, 0);
    pg_img_text(m, pad, pad, scale, 0xFFFFFFFFu, s);
    int rad = scale >= 6 ? 4 : 3;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int inside = (m->px[y * w + x] >> 24) > 100;
        if (inside) { o->px[y * w + x] = pg_argb_lerp(top, bot, (float)(y - pad) / (float)th); continue; }
        int near = 0, sh = 0;
        for (int dy = -rad; dy <= rad && !near; dy++) for (int dx = -rad; dx <= rad; dx++) {
            int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
            if (dx * dx + dy * dy <= rad * rad && (m->px[yy * w + xx] >> 24) > 100) { near = 1; break; }
        }
        if (near) { o->px[y * w + x] = edge; continue; }
        for (int k = 1; k <= 3 && !sh; k++) { int xx = x - k, yy = y - k; if (xx >= 0 && yy >= 0 && (m->px[yy * w + xx] >> 24) > 100) sh = 1; }
        if (sh) o->px[y * w + x] = PG_ARGB(110, 0, 0, 0);
    }
    SDL_Texture *t = pg_texture_from_image(r, o, true);
    *ow = w; *oh = h;
    pg_img_free(m); pg_img_free(o);
    return t;
}

static SDL_Texture *paint_star(SDL_Renderer *r, int on, int *ow, int *oh)
{
    PG_Image *im = img_new_or_die(128, 128, 0);
    uint32_t edge = on ? C(0x6A3A00) : C(0x1A1E2A), a = on ? C(0xFFF08A) : C(0x4A5062), b = on ? C(0xFF9A1A) : C(0x2C3040);
    pg_img_star(im, 64, 68, 62, 28, 5, -PG_PI * 0.5f, edge);
    pg_img_star(im, 64, 68, 55, 25, 5, -PG_PI * 0.5f, b);
    pg_img_star(im, 64, 66, 46, 20, 5, -PG_PI * 0.5f, a);
    if (on) pg_img_line(im, 40, 50, 56, 36, 5, PG_ARGB(150, 255, 255, 255));
    SDL_Texture *t = pg_texture_from_image(r, im, true);
    *ow = *oh = 128; pg_img_free(im);
    return t;
}

static SDL_Texture *paint_splat(SDL_Renderer *r, int *ow, int *oh)
{
    PG_Image *im = img_new_or_die(256, 256, 0);
    uint32_t col = C(0xFFFFFF);
    pg_img_disc(im, 128, 120, 58, col);
    for (int i = 0; i < 11; i++) {
        float a = (float)i * PG_TAU / 11.0f + hf(i, 1, 77) * 0.4f, d = 50 + hf(i, 2, 77) * 36, rr = 11 + hf(i, 3, 77) * 17;
        pg_img_line(im, 128, 120, 128 + cosf(a) * d, 120 + sinf(a) * d, rr * 1.1f, col);
        pg_img_disc(im, 128 + cosf(a) * (d + rr * 0.8f), 120 + sinf(a) * (d + rr * 0.8f), rr, col);
    }
    for (int i = 0; i < 9; i++) { float a = hf(i, 5, 78) * PG_TAU, d = 96 + hf(i, 6, 78) * 24; pg_img_disc(im, 128 + cosf(a) * d, 120 + sinf(a) * d, 4 + hf(i, 7, 78) * 5, col); }
    for (int i = 0; i < 4; i++) { float x = 96 + (float)i * 22; pg_img_line(im, x, 150, x, 180 + hf(i, 9, 79) * 50, 7, col); pg_img_disc(im, x, 184 + hf(i, 9, 79) * 50, 7, col); }
    for (int i = 0; i < 256 * 256; i++) { uint32_t a = im->px[i] >> 24; if (a) { int y = i / 256; float k = 1.0f - (float)(y - 60) / 360.0f; im->px[i] = PG_ARGB(a, 255 * (int)(k * 100) / 100 > 255 ? 255 : 255, (int)(255 * k), (int)(255 * k)); } }
    pg_img_disc(im, 108, 98, 14, PG_ARGB(140, 255, 255, 255));
    SDL_Texture *t = pg_texture_from_image(r, im, true);
    *ow = *oh = 256; pg_img_free(im);
    return t;
}

/* ------------------------------------------------------------------ init / free */
int art_init(SDL_Renderer *r)
{
    memset(mesh, 0, sizeof mesh);
    paint_actors(); paint_harbour(); paint_roof(); paint_lab();

    mesh[M_BOX] = pg_mesh_box(0.5f, 0.5f, 0.5f);
    mesh[M_CYL] = pg_mesh_cylinder(0.5f, 0.5f, 18);
    mesh[M_SPH] = pg_mesh_sphere(0.5f, 16, 10);
    mesh[M_CONE] = pg_mesh_cone(0.5f, 0.5f, 16);
    mesh[M_TORUS] = pg_mesh_torus(0.5f, 0.12f, 18, 8);
    mesh[M_QUAD] = pg_mesh_quad(0.5f, 0.5f);
    mesh[M_FLOOR] = pg_mesh_floor(0.5f, 0.5f, 2, 2);
    mesh[M_CYL10] = pg_mesh_cylinder(0.5f, 0.5f, 10);
    build_actors();

    build_scenery();

    /* cover pieces: mesh is centred on the floor point, h is the top height */
    cover_art[COV_NONE] = (CoverArt){ NULL, 0, 0 };
    cover_art[COV_CRATE]   = (CoverArt){ pg_mesh_bevel_box(70, 46, 46, 9), TX_CRATE, 92 };
    cover_art[COV_BARREL]  = (CoverArt){ pg_mesh_cylinder(48, 46, 22), TX_BARREL, 92 };
    cover_art[COV_BARRIER] = (CoverArt){ pg_mesh_bevel_box(92, 40, 30, 10), TX_BARRIER, 80 };
    cover_art[COV_VENT]    = (CoverArt){ pg_mesh_bevel_box(76, 48, 56, 8), TX_VENT, 96 };
    cover_art[COV_CONSOLE] = (CoverArt){ pg_mesh_bevel_box(84, 46, 40, 10), TX_CONSOLE, 92 };
    cover_art[COV_BOX]     = (CoverArt){ pg_mesh_bevel_box(80, 48, 52, 8), TX_BOXCOV, 96 };
    for (int i = 1; i < COV_COUNT; i++) { pg_mesh_tint(cover_art[i].mesh, pg_rgb(255, 255, 255)); }

    int w, h;
    ui_tex[UI_LOGO] = text_tex(r, "RAIL RUSH", 11, C(0xFFF27A), C(0xFF6A1A), C(0x1A0F2E), &ui_w[UI_LOGO], &ui_h[UI_LOGO]);
    ui_tex[UI_SPLAT] = paint_splat(r, &ui_w[UI_SPLAT], &ui_h[UI_SPLAT]);
    ui_tex[UI_STAR] = paint_star(r, 1, &ui_w[UI_STAR], &ui_h[UI_STAR]);
    ui_tex[UI_STAR_OFF] = paint_star(r, 0, &ui_w[UI_STAR_OFF], &ui_h[UI_STAR_OFF]);
    ui_tex[UI_ACTION] = text_tex(r, "ACTION!", 9, C(0xFFF27A), C(0xFF4A1A), C(0x1A0F2E), &ui_w[UI_ACTION], &ui_h[UI_ACTION]);
    ui_tex[UI_GO] = text_tex(r, "GO!", 12, C(0xB8FFB0), C(0x1ED25A), C(0x0A2A18), &ui_w[UI_GO], &ui_h[UI_GO]);
    ui_tex[UI_CLEAR] = text_tex(r, "CLEAR!", 10, C(0xFFFFFF), C(0x4AC8FF), C(0x0A1E3A), &ui_w[UI_CLEAR], &ui_h[UI_CLEAR]);
    ui_tex[UI_AGAIN] = text_tex(r, "AGAIN!", 10, C(0xFFFFFF), C(0xFFB84A), C(0x3A1E0A), &ui_w[UI_AGAIN], &ui_h[UI_AGAIN]);
    ui_tex[UI_STAGE1] = text_tex(r, "AREA 1", 9, C(0xFFFFFF), C(0xFFB84A), C(0x1A0F2E), &w, &h); ui_w[UI_STAGE1] = w; ui_h[UI_STAGE1] = h;
    ui_tex[UI_STAGE2] = text_tex(r, "AREA 2", 9, C(0xFFFFFF), C(0xFF6AD8), C(0x1A0F2E), &w, &h); ui_w[UI_STAGE2] = w; ui_h[UI_STAGE2] = h;
    ui_tex[UI_STAGE3] = text_tex(r, "AREA 3", 9, C(0xFFFFFF), C(0x4AF0FF), C(0x0A1E3A), &w, &h); ui_w[UI_STAGE3] = w; ui_h[UI_STAGE3] = h;
    ui_tex[UI_WAIT] = text_tex(r, "WAIT!", 6, C(0xFFB0A0), C(0xFF2A1A), C(0x2A0A08), &ui_w[UI_WAIT], &ui_h[UI_WAIT]);
    ui_tex[UI_EXTEND] = text_tex(r, "TIME EXTENDED", 3, C(0xFFFFFF), C(0xFFE27A), C(0x1A0F2E), &ui_w[UI_EXTEND], &ui_h[UI_EXTEND]);
    ui_tex[UI_CLR1] = text_tex(r, "AREA 1 CLEAR", 8, C(0xFFB0A0), C(0xFF2A1A), C(0x2A0A08), &ui_w[UI_CLR1], &ui_h[UI_CLR1]);
    ui_tex[UI_CLR2] = text_tex(r, "AREA 2 CLEAR", 8, C(0xFFB0A0), C(0xFF2A1A), C(0x2A0A08), &ui_w[UI_CLR2], &ui_h[UI_CLR2]);
    ui_tex[UI_CLR3] = text_tex(r, "AREA 3 CLEAR", 8, C(0xFFB0A0), C(0xFF2A1A), C(0x2A0A08), &ui_w[UI_CLR3], &ui_h[UI_CLR3]);
    return 0;
}

void art_free(void)
{
    for (int i = 0; i < M_COUNT; i++) if (mesh[i]) pg_mesh_free(mesh[i]);
    for (int i = 1; i < COV_COUNT; i++) pg_mesh_free(cover_art[i].mesh);
    for (int i = 0; i < UI_COUNT; i++) if (ui_tex[i]) SDL_DestroyTexture(ui_tex[i]);
}

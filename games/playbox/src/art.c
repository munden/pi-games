/* art.c - every texture of Playbox is painted here at init (64..128 px, 15-bit dithered). */
#include "art.h"

static PG_Tex finish(PG_Image *im, int ps1)
{
    if (ps1) pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

#define C(x) PG_RGB24(x)

PG_Tex art_wall(void)
{
    PG_Image *im = pg_img_new(128, 128, C(0x16294A));
    pg_img_gradient_v(im, 0, 0, 128, 128, C(0x1B3560), C(0x0F1E3C));
    pg_img_rect(im, 7, 7, 114, 114, C(0x1A2F55));
    pg_img_gradient_v(im, 9, 9, 110, 110, C(0x20406E), C(0x142848));
    pg_img_rect(im, 0, 0, 128, 3, C(0x4A74A8));       /* lit top and left edges */
    pg_img_rect(im, 0, 0, 3, 128, C(0x3C6094));
    pg_img_rect(im, 0, 125, 128, 3, C(0x08111F));      /* shaded bottom and right edges */
    pg_img_rect(im, 125, 0, 3, 128, C(0x0A1426));
    for (int y = 22; y < 100; y += 6) pg_img_rect(im, 20, y, 88, 3, C(0x0E1C36));   /* vent slats */
    for (int y = 22; y < 100; y += 6) pg_img_rect(im, 20, y, 88, 1, C(0x3A5F92));
    pg_img_rect(im, 14, 108, 100, 5, C(0x0A2036));      /* LED strip */
    pg_img_rect(im, 16, 109, 62, 3, C(0x2CE8E0));
    pg_img_rect(im, 80, 109, 12, 3, C(0xFFB020));
    pg_img_rect(im, 94, 109, 6, 3, C(0xFF4C5C));
    static const int rv[4][2] = { { 12, 12 }, { 115, 12 }, { 12, 99 }, { 115, 99 } };
    for (int i = 0; i < 4; i++) { pg_img_disc(im, (float)rv[i][0], (float)rv[i][1], 3.6f, C(0x0A1426)); pg_img_disc(im, (float)rv[i][0] - 0.6f, (float)rv[i][1] - 0.6f, 2.6f, C(0x8CB0E0)); }
    pg_img_noise(im, 7, 5);
    return finish(im, 1);
}

PG_Tex art_fan(void)
{
    PG_Image *im = pg_img_new(128, 128, 0);
    pg_img_disc(im, 64, 64, 62, C(0x0C1626));
    pg_img_ring(im, 64, 64, 60, 5, C(0x5878A0));
    pg_img_disc(im, 64, 64, 54, C(0x07101C));
    for (int i = 0; i < 6; i++) {
        float a = (float)i * (PG_TAU / 6.0f);
        float ex = 64 + cosf(a) * 50, ey = 64 + sinf(a) * 50, mx = 64 + cosf(a + 0.35f) * 30, my = 64 + sinf(a + 0.35f) * 30;
        pg_img_line(im, 64, 64, mx, my, 15, C(0x7C94B8));
        pg_img_line(im, mx, my, ex, ey, 17, C(0x9AB2D4));
        pg_img_line(im, mx, my, ex, ey, 5, C(0xC8DAF0));
    }
    pg_img_disc(im, 64, 64, 12, C(0x34486C));
    pg_img_disc(im, 62, 62, 7, C(0x8AA4C8));
    return finish(im, 0);
}

PG_Tex art_floor(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0x2B3646));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x334054), C(0x232D3C));
    for (int i = -64; i < 64; i += 8) {                 /* diamond plate */
        pg_img_line(im, (float)i, 0, (float)i + 64, 64, 2, C(0x3E4C62));
        pg_img_line(im, (float)i + 64, 0, (float)i, 64, 2, C(0x1C2532));
    }
    pg_img_frame(im, 0, 0, 64, 64, 2, C(0x4C5C76));
    pg_img_frame(im, 2, 2, 62, 62, 1, C(0x161E2A));
    for (int i = 0; i < 4; i++) pg_img_disc(im, 6.0f + 52.0f * (float)(i & 1), 6.0f + 52.0f * (float)(i >> 1), 2.4f, C(0x8CA0BC));
    pg_img_noise(im, 8, 9);
    return finish(im, 1);
}

static void hazard(PG_Image *im, int y0, int h)
{
    for (int y = y0; y < y0 + h; y++)
        for (int x = 0; x < im->w; x++) im->px[y * im->w + x] = ((x + y) % 12) < 6 ? C(0xF2B800) : C(0x23252C);
}

PG_Tex art_tray(void)
{
    PG_Image *im = pg_img_new(128, 64, C(0x2A3140));
    pg_img_gradient_v(im, 0, 0, 128, 64, C(0x3C4862), C(0x1A2030));
    for (int x = 0; x < 128; x += 16) { pg_img_rect(im, x + 7, 12, 2, 40, C(0x121824)); pg_img_rect(im, x + 9, 12, 1, 40, C(0x56688A)); }
    hazard(im, 0, 8); hazard(im, 56, 8);
    pg_img_rect(im, 0, 8, 128, 2, C(0x8CA6CC));
    pg_img_noise(im, 6, 3);
    return finish(im, 1);
}

PG_Tex art_slab(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0xB8C4D8));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xE4ECF8), C(0x9AA8C0));
    pg_img_rect(im, 6, 6, 52, 52, C(0xC4D0E4));
    pg_img_gradient_v(im, 7, 7, 50, 50, C(0xF0F6FF), C(0xB0BED6));
    pg_img_frame(im, 6, 6, 52, 52, 1, C(0x7C8CA8));
    pg_img_noise(im, 5, 2);
    return finish(im, 1);
}

PG_Tex art_ramp(void)
{
    PG_Image *im = pg_img_new(64, 32, C(0xD8E0EC));
    pg_img_gradient_v(im, 0, 0, 64, 32, C(0xF4F8FF), C(0x9CA8BE));
    pg_img_stripes(im, 8, 8, C(0xF4F8FF), C(0xB8C4D8));
    pg_img_rect(im, 0, 0, 64, 4, C(0xFFFFFF));
    pg_img_rect(im, 0, 28, 64, 4, C(0x70809C));
    pg_img_disc(im, 5, 16, 2.6f, C(0x58667E)); pg_img_disc(im, 59, 16, 2.6f, C(0x58667E));
    pg_img_noise(im, 6, 4);
    return finish(im, 1);
}

PG_Tex art_balloon(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0xFFFFFF));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xFFFFFF), C(0xA8A8B8));
    for (int i = 0; i < 4; i++) pg_img_rect(im, i * 16 + 15, 0, 1, 64, PG_ARGB(40, 120, 120, 150));
    return finish(im, 0);
}

PG_Tex art_ball(int v)
{
    PG_Image *im = pg_img_new(64, 64, C(0xFFFFFF));
    switch (v) {
    case 0:  /* brushed steel with bolt band */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0xE2EAF6), C(0x6C7C94));
        pg_img_rect(im, 0, 29, 64, 6, C(0x4A586E));
        pg_img_rect(im, 0, 29, 64, 1, C(0xF0F6FF));
        for (int i = 0; i < 8; i++) pg_img_disc(im, 4.0f + 8.0f * (float)i, 32, 1.8f, C(0xC4D2E8));
        break;
    case 1:  /* red lacquer, cream stripe, gold edges */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0xF04040), C(0x8A1020));
        pg_img_rect(im, 0, 24, 64, 16, C(0xF4EAD0));
        pg_img_rect(im, 0, 22, 64, 2, C(0xFFC020)); pg_img_rect(im, 0, 40, 64, 2, C(0xFFC020));
        break;
    case 2:  /* teal marble swirl */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0x18B8B0), C(0x07505C));
        for (int k = 0; k < 4; k++)
            for (int x = 0; x < 63; x++) {
                float y0 = 12.0f + 14.0f * (float)k + 6.0f * sinf((float)x * 0.22f + (float)k * 1.7f);
                float y1 = 12.0f + 14.0f * (float)k + 6.0f * sinf((float)(x + 1) * 0.22f + (float)k * 1.7f);
                pg_img_line(im, (float)x, y0, (float)x + 1, y1, 3.0f, (k & 1) ? C(0xE8FFFA) : C(0x60F0E0));
            }
        break;
    case 3:  /* orange court ball */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0xFF9A30), C(0xB04808));
        pg_img_line(im, 32, 0, 32, 64, 3, C(0x4A2006)); pg_img_line(im, 0, 32, 64, 32, 3, C(0x4A2006));
        pg_img_ring(im, 0, 32, 22, 3, C(0x4A2006)); pg_img_ring(im, 64, 32, 22, 3, C(0x4A2006));
        pg_img_noise(im, 14, 3);
        break;
    default: /* violet galaxy */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0x7A34E0), C(0x1E0A50));
        pg_img_ring(im, 32, 32, 18, 3, C(0x40F0FF));
        for (int i = 0; i < 10; i++) pg_img_star(im, 6.0f + 6.0f * (float)((i * 7) % 10), 6.0f + 5.5f * (float)((i * 3) % 11), 4, 1.5f, 4, 0, C(0xFFF4C0));
        break;
    }
    pg_img_noise(im, 5, 11 + (uint32_t)v);
    return finish(im, 1);
}

PG_Tex art_block(int v)
{
    PG_Image *im = pg_img_new(64, 64, C(0xFFFFFF));
    switch (v) {
    case 0:  /* wooden crate */
        pg_img_rect(im, 0, 0, 64, 64, C(0xC08236));
        for (int x = 0; x < 64; x += 16) { pg_img_rect(im, x, 0, 2, 64, C(0x80501C)); pg_img_rect(im, x + 2, 0, 1, 64, C(0xE4A858)); }
        pg_img_noise(im, 14, 4);
        pg_img_frame(im, 0, 0, 64, 64, 6, C(0x7A4818));
        pg_img_line(im, 6, 6, 58, 58, 6, C(0x8E5A20)); pg_img_line(im, 58, 6, 6, 58, 6, C(0x8E5A20));
        for (int i = 0; i < 4; i++) pg_img_disc(im, 3.0f + 58.0f * (float)(i & 1), 3.0f + 58.0f * (float)(i >> 1), 1.8f, C(0xD8D8E0));
        break;
    case 1:  /* steel cargo box */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0x92A4BE), C(0x4E5E78));
        pg_img_frame(im, 0, 0, 64, 64, 4, C(0x3A4860));
        pg_img_frame(im, 8, 8, 48, 48, 2, C(0x28344A));
        pg_img_ring(im, 32, 32, 12, 3, C(0xC4D4EC));
        for (int i = 0; i < 4; i++) pg_img_disc(im, 5.0f + 54.0f * (float)(i & 1), 5.0f + 54.0f * (float)(i >> 1), 2.2f, C(0xDCE8F8));
        break;
    case 2:  /* hazard crate */
        pg_img_stripes(im, 9, 9, C(0xF4B800), C(0x25262E));
        pg_img_rect(im, 10, 10, 44, 44, C(0xF4B800));
        pg_img_frame(im, 10, 10, 44, 44, 2, C(0x25262E));
        pg_img_star(im, 32, 32, 14, 6, 6, 0.3f, C(0x25262E));
        pg_img_frame(im, 0, 0, 64, 64, 3, C(0x25262E));
        break;
    default: /* blue tech crate with glowing circuit */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0x3A78E8), C(0x143C90));
        pg_img_frame(im, 0, 0, 64, 64, 5, C(0x6AA0FF));
        pg_img_rect(im, 10, 10, 44, 44, C(0x102A70));
        pg_img_line(im, 14, 20, 32, 20, 3, C(0x40F0FF)); pg_img_line(im, 32, 20, 32, 44, 3, C(0x40F0FF));
        pg_img_line(im, 32, 44, 50, 44, 3, C(0x40F0FF)); pg_img_disc(im, 50, 44, 4, C(0xFFE060)); pg_img_disc(im, 14, 20, 4, C(0xFFE060));
        break;
    }
    pg_img_noise(im, 5, 21 + (uint32_t)v);
    return finish(im, 1);
}

/* ------------------------------------------------------------------ icons */
static void shaded_disc(PG_Image *im, float x, float y, float r, uint32_t col)
{
    pg_img_disc(im, x, y, r, pg_argb_scale(col, 0.55f));
    pg_img_disc(im, x - r * 0.1f, y - r * 0.1f, r * 0.86f, col);
    pg_img_disc(im, x - r * 0.3f, y - r * 0.34f, r * 0.34f, pg_argb_lerp(col, 0xFFFFFFFFu, 0.7f));
}

static void cube(PG_Image *im, int x, int y, int s, uint32_t col)
{
    pg_img_rect(im, x, y, s, s, pg_argb_scale(col, 0.55f));
    pg_img_rect(im, x + 1, y + 1, s - 2, s - 2, col);
    pg_img_rect(im, x + 1, y + 1, s - 2, 4, pg_argb_lerp(col, 0xFFFFFFFFu, 0.5f));
    pg_img_line(im, (float)x + 3, (float)y + 3, (float)(x + s - 3), (float)(y + s - 3), 2, pg_argb_scale(col, 0.78f));
}

PG_Tex art_icon(int tool)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    switch (tool) {
    case 0:  /* balls */
        shaded_disc(im, 21, 41, 15, C(0xE83838)); shaded_disc(im, 44, 43, 14, C(0x3A86F4)); shaded_disc(im, 33, 21, 14, C(0xF4C424));
        break;
    case 1:  /* blocks */
        cube(im, 6, 33, 25, C(0xE08A28)); cube(im, 33, 33, 25, C(0x38A8E8)); cube(im, 20, 8, 25, C(0xE84A5A));
        break;
    case 2:  /* sand pile with falling grains */
        for (int y = 26; y < 56; y++) {
            int hw = 3 + (y - 26) * 28 / 30;
            pg_img_rect(im, 32 - hw, y, hw * 2, 1, pg_argb_lerp(C(0xFFD040), C(0xD07810), (float)(y - 26) / 30.0f));
        }
        for (int i = 0; i < 9; i++) pg_img_disc(im, 20.0f + 5.5f * (float)i, 50.0f - (float)((i * 5) % 7), 1.6f, C(0xA85808));
        pg_img_disc(im, 32, 7, 2.6f, C(0xFFD040)); pg_img_disc(im, 30, 14, 2.6f, C(0xFFB020)); pg_img_disc(im, 34, 20, 2.6f, C(0xFFD040));
        break;
    case 3:  /* drawn ramp with a ball on it */
        pg_img_line(im, 6, 54, 58, 26, 11, C(0x1C98C0)); pg_img_line(im, 6, 51, 58, 23, 5, C(0x68F0FF));
        shaded_disc(im, 40, 17, 9, C(0xE83838));
        break;
    case 4:  /* balloon */
        pg_img_line(im, 32, 46, 27, 61, 2, C(0xE0E8F4));
        pg_img_disc(im, 32, 47, 4, C(0xA8206C));
        shaded_disc(im, 32, 27, 20, C(0xE8409C));
        break;
    case 5:  /* hand */
        for (int i = 0; i < 4; i++) {
            float fx = 20.0f + 8.0f * (float)i, tip = 8.0f + 4.0f * (float)(i == 0 || i == 3) + 2.0f * (float)(i == 2);
            pg_img_line(im, fx, 38, fx, tip + 4, 7, C(0xF4B878)); pg_img_disc(im, fx, tip + 3, 3.5f, C(0xF4B878));
        }
        pg_img_line(im, 17, 46, 8, 33, 7, C(0xF4B878)); pg_img_disc(im, 8, 33, 3.5f, C(0xF4B878));
        pg_img_disc(im, 32, 45, 16, C(0xC88848)); pg_img_disc(im, 32, 44, 15, C(0xF4B878));
        pg_img_disc(im, 28, 40, 6, C(0xFFD8A8));
        break;
    case 6:  /* eraser */
        pg_img_line(im, 12, 48, 31, 29, 22, C(0x3A6CE0)); pg_img_line(im, 31, 29, 50, 10, 22, C(0xFF7AA8));
        pg_img_line(im, 14, 41, 31, 24, 5, C(0x78A0FF)); pg_img_line(im, 31, 24, 48, 7, 5, C(0xFFB4CC));
        pg_img_disc(im, 12, 58, 2.5f, C(0xE8E8F0)); pg_img_disc(im, 24, 60, 2, C(0xE8E8F0)); pg_img_disc(im, 4, 54, 2, C(0xE8E8F0));
        break;
    default: /* clear: bin */
        pg_img_rect(im, 10, 15, 44, 7, C(0xA01E30)); pg_img_rect(im, 24, 9, 16, 7, C(0xA01E30));
        for (int y = 24; y < 58; y++) pg_img_rect(im, 14 + (y - 24) / 10, y, 36 - 2 * ((y - 24) / 10), 1, pg_argb_lerp(C(0xF0606A), C(0xB02838), (float)(y - 24) / 34.0f));
        for (int i = 0; i < 3; i++) pg_img_rect(im, 22 + 10 * i, 28, 3, 25, C(0x7A1424));
        pg_img_rect(im, 10, 15, 44, 2, C(0xFF8890));
        break;
    }
    return finish(im, 0);
}

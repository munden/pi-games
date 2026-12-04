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
    case 5:  /* beach ball: sun-yellow with coloured panels */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0xFFF2B0), C(0xD8B040));
        for (int k = 0; k < 6; k++) {
            static const uint32_t pc[6] = { 0xE83C4C, 0xF8F8F8, 0x2C8CF0, 0xF8F8F8, 0x22C070, 0xF8F8F8 };
            if (!(k & 1)) pg_img_rect(im, k * 11, 0, 11, 64, C(pc[k]));
            else pg_img_rect(im, k * 11, 0, 11, 64, C(0xFFF6D8));
        }
        pg_img_rect(im, 0, 0, 64, 5, C(0xFFFFFF)); pg_img_rect(im, 0, 59, 64, 5, C(0xB8B8C8));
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
    case 1:  /* domino slab: ivory with a divider and pips */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0xF6F0DC), C(0xC8BE9C));
        pg_img_frame(im, 0, 0, 64, 64, 3, C(0x2A2630));
        pg_img_rect(im, 6, 30, 52, 4, C(0x2A2630));
        for (int i = 0; i < 3; i++) { pg_img_disc(im, 20.0f + 12.0f * (float)i, 14.0f + 4.0f * (float)(i & 1), 4.2f, C(0x23242C)); pg_img_disc(im, 20.0f + 12.0f * (float)i, 48.0f - 4.0f * (float)(i & 1), 4.2f, C(0xD02838)); }
        break;
    case 2:  /* tyre: black rubber with tread and a red hub */
        pg_img_rect(im, 0, 0, 64, 64, C(0x23252E));
        pg_img_disc(im, 32, 32, 31, C(0x2E313C));
        for (int i = 0; i < 16; i++) { float a = (float)i * PG_TAU / 16.0f; pg_img_line(im, 32 + cosf(a) * 24, 32 + sinf(a) * 24, 32 + cosf(a) * 31, 32 + sinf(a) * 31, 3, C(0x14151A)); }
        pg_img_ring(im, 32, 32, 22, 2, C(0x5A6070));
        pg_img_disc(im, 32, 32, 16, C(0xD8DCE8)); pg_img_disc(im, 32, 32, 12, C(0xB02838));
        for (int i = 0; i < 5; i++) { float a = (float)i * PG_TAU / 5.0f; pg_img_disc(im, 32 + cosf(a) * 8, 32 + sinf(a) * 8, 1.8f, C(0xE8E8F0)); }
        pg_img_disc(im, 32, 32, 3, C(0xF8F8FF));
        break;
    default: /* toy car body: candy yellow with a stripe */
        pg_img_gradient_v(im, 0, 0, 64, 64, C(0xFFD838), C(0xD88808));
        pg_img_rect(im, 0, 28, 64, 8, C(0x1C2430)); pg_img_rect(im, 0, 26, 64, 2, C(0xFFFFFF));
        pg_img_rect(im, 8, 6, 22, 14, C(0x58C8F0)); pg_img_rect(im, 34, 6, 20, 14, C(0x58C8F0));
        pg_img_rect(im, 8, 6, 22, 3, C(0xC8F0FF)); pg_img_rect(im, 34, 6, 20, 3, C(0xC8F0FF));
        pg_img_disc(im, 56, 46, 5, C(0xFFF8C0)); pg_img_disc(im, 8, 46, 4, C(0xE83030));
        break;
    }
    pg_img_noise(im, 5, 21 + (uint32_t)v);
    return finish(im, 1);
}

/* ----------------------------------------------------------- machine parts */
PG_Tex art_beam(void)
{
    PG_Image *im = pg_img_new(64, 32, C(0x8C98AC));
    pg_img_gradient_v(im, 0, 0, 64, 32, C(0xD0D8E6), C(0x68748C));
    pg_img_rect(im, 0, 0, 64, 3, C(0xF4F8FF));
    for (int y = 20; y < 30; y++) for (int x = 0; x < 64; x++) im->px[y * 64 + x] = ((x + y) % 14) < 7 ? C(0xF2B800) : C(0x23252C);
    pg_img_rect(im, 0, 19, 64, 1, C(0x2A3244));
    for (int i = 0; i < 4; i++) { pg_img_disc(im, 8.0f + 16.0f * (float)i, 10, 2.2f, C(0x4C586E)); pg_img_disc(im, 7.4f + 16.0f * (float)i, 9.4f, 1.4f, C(0xDCE6F8)); }
    pg_img_noise(im, 6, 31);
    return finish(im, 1);
}

PG_Tex art_belt(void)
{
    PG_Image *im = pg_img_new(32, 16, C(0x2A2E3A));
    pg_img_gradient_v(im, 0, 0, 32, 16, C(0x4A5062), C(0x1C202A));
    pg_img_rect(im, 0, 0, 32, 2, C(0x7A8498));
    pg_img_rect(im, 14, 3, 4, 10, C(0x161922));
    pg_img_rect(im, 0, 14, 32, 2, C(0x10131A));
    pg_img_noise(im, 8, 32);
    return finish(im, 1);
}

PG_Tex art_steel(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0xA8B4C8));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xF0F6FF), C(0x4C5A74));
    for (int y = 4; y < 64; y += 16) { pg_img_rect(im, 0, y, 64, 3, C(0x39455C)); pg_img_rect(im, 0, y + 3, 64, 1, C(0xE8F0FF)); }
    pg_img_noise(im, 8, 33);
    return finish(im, 1);
}

PG_Tex art_bumper(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0x300810));
    pg_img_disc(im, 32, 32, 31, C(0x2A2E40));
    pg_img_disc(im, 32, 32, 28, C(0xF03050));
    pg_img_ring(im, 32, 32, 22, 4, C(0xFFE0E8));
    pg_img_disc(im, 32, 32, 17, C(0xC01030));
    pg_img_gradient_radial(im, 28, 26, 18, C(0xFF98A8), C(0xC01030));
    pg_img_star(im, 32, 32, 12, 5, 5, -PG_PI * 0.5f, C(0xFFF4C0));
    return finish(im, 1);
}

PG_Tex art_pad(void)
{
    PG_Image *im = pg_img_new(64, 32, C(0x23252C));
    for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) im->px[y * 64 + x] = ((x - y + 64) % 16) < 8 ? C(0xFFC800) : C(0x23252C);
    pg_img_rect(im, 0, 0, 64, 5, C(0xFFF0A0));
    pg_img_rect(im, 0, 26, 64, 6, C(0x1A1C22));
    pg_img_noise(im, 6, 34);
    return finish(im, 1);
}

PG_Tex art_cog(void)
{
    PG_Image *im = pg_img_new(128, 128, 0);
    const int teeth = 12;
    for (int i = 0; i < teeth; i++) { float a = (float)i * PG_TAU / (float)teeth; pg_img_line(im, 64 + cosf(a) * 46, 64 + sinf(a) * 46, 64 + cosf(a) * 60, 64 + sinf(a) * 60, 15, C(0x6A7690)); }
    pg_img_disc(im, 64, 64, 52, C(0x6A7690));
    pg_img_disc(im, 64, 64, 46, C(0x8894AE));
    pg_img_ring(im, 64, 64, 36, 3, C(0x4A5670));
    for (int i = 0; i < 5; i++) { float a = (float)i * PG_TAU / 5.0f + 0.3f; pg_img_disc(im, 64 + cosf(a) * 28, 64 + sinf(a) * 28, 9, C(0x1C2436)); }
    pg_img_disc(im, 64, 64, 14, C(0x4A5670)); pg_img_disc(im, 62, 62, 9, C(0xB4C2DC)); pg_img_disc(im, 64, 64, 4, C(0x28324A));
    return finish(im, 0);
}

PG_Tex art_tank(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0x8896AE));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0xC8D4E8), C(0x58667E));
    pg_img_rect(im, 0, 6, 64, 4, C(0x3A465C)); pg_img_rect(im, 0, 54, 64, 4, C(0x3A465C));
    pg_img_rect(im, 14, 18, 36, 28, C(0x10202E));
    pg_img_rect(im, 16, 28, 32, 16, C(0x30D8C8)); pg_img_rect(im, 16, 28, 32, 3, C(0xB8FFF4));
    pg_img_frame(im, 14, 18, 36, 28, 2, C(0x9AA8C0));
    for (int i = 0; i < 6; i++) pg_img_disc(im, 4.0f + 11.0f * (float)i, 8, 1.6f, C(0xE8F0FF));
    pg_img_noise(im, 7, 35);
    return finish(im, 1);
}

PG_Tex art_lift(void)
{
    PG_Image *im = pg_img_new(64, 64, C(0x0C1C30));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x10304C), C(0x0A1828));
    for (int k = 0; k < 2; k++) {
        float y = 14.0f + 32.0f * (float)k;
        pg_img_line(im, 10, y + 12, 32, y, 6, C(0x28E0F0)); pg_img_line(im, 54, y + 12, 32, y, 6, C(0x28E0F0));
        pg_img_line(im, 10, y + 12, 32, y, 2, C(0xC8FFFF)); pg_img_line(im, 54, y + 12, 32, y, 2, C(0xC8FFFF));
    }
    pg_img_rect(im, 0, 0, 4, 64, C(0x3A5C84)); pg_img_rect(im, 60, 0, 4, 64, C(0x3A5C84));
    pg_img_noise(im, 6, 36);
    return finish(im, 1);
}

PG_Tex art_chime(void)
{
    PG_Image *im = pg_img_new(64, 16, C(0xE8C048));
    pg_img_gradient_v(im, 0, 0, 64, 16, C(0xFFF0A0), C(0xB07818));
    pg_img_rect(im, 0, 0, 64, 2, C(0xFFFFFF));
    pg_img_disc(im, 6, 8, 2, C(0x5A3C0C)); pg_img_disc(im, 58, 8, 2, C(0x5A3C0C));
    return finish(im, 1);
}

/* ------------------------------------------------------------------ sheets */
static void blit(PG_Image *dst, const PG_Image *src, int ox, int oy)
{
    for (int y = 0; y < src->h; y++)
        for (int x = 0; x < src->w; x++) dst->px[(oy + y) * dst->w + ox + x] = src->px[y * src->w + x];
}

PG_Tex art_sub(PG_Tex t, int slot, int cols, int rows)
{
    float du = (t.u1 - t.u0) / (float)cols, dv = (t.v1 - t.v0) / (float)rows;
    int cx = slot % cols, cy = slot / cols;
    PG_Tex o = { t.u0 + du * (float)cx, t.v0 + dv * (float)cy, t.u0 + du * (float)(cx + 1), t.v0 + dv * (float)(cy + 1) };
    return o;
}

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

static PG_Image *paint_icon(int id)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    switch (id) {
    case IC_BALL0:  /* heavy steel ball with a weight mark */
        shaded_disc(im, 32, 33, 25, C(0x8C9AB4));
        pg_img_rect(im, 10, 31, 44, 4, C(0x4A586E));
        break;
    case IC_BALL1:  /* bouncy rubber ball with bounce arcs */
        shaded_disc(im, 32, 40, 17, C(0xE83838));
        pg_img_ring(im, 32, 12, 6, 2, C(0xFFD860)); pg_img_line(im, 14, 18, 22, 28, 3, C(0xFFD860)); pg_img_line(im, 50, 18, 42, 28, 3, C(0xFFD860));
        break;
    case IC_BALL2:  /* light beach ball */
        shaded_disc(im, 32, 33, 24, C(0xF4D860));
        pg_img_line(im, 32, 9, 32, 57, 7, C(0xE83C4C)); pg_img_line(im, 18, 14, 18, 52, 5, C(0x2C8CF0)); pg_img_line(im, 46, 14, 46, 52, 5, C(0x22C070));
        pg_img_disc(im, 24, 22, 5, C(0xFFFBE0));
        break;
    case IC_SAND:
        for (int y = 26; y < 56; y++) {
            int hw = 3 + (y - 26) * 28 / 30;
            pg_img_rect(im, 32 - hw, y, hw * 2, 1, pg_argb_lerp(C(0xFFD040), C(0xD07810), (float)(y - 26) / 30.0f));
        }
        for (int i = 0; i < 9; i++) pg_img_disc(im, 20.0f + 5.5f * (float)i, 50.0f - (float)((i * 5) % 7), 1.6f, C(0xA85808));
        pg_img_disc(im, 32, 7, 2.6f, C(0xFFD040)); pg_img_disc(im, 30, 14, 2.6f, C(0xFFB020)); pg_img_disc(im, 34, 20, 2.6f, C(0xFFD040));
        break;
    case IC_BLOCK0: cube(im, 6, 33, 25, C(0xE08A28)); cube(im, 33, 33, 25, C(0x38A8E8)); cube(im, 20, 8, 25, C(0xE84A5A)); break;
    case IC_BLOCK1:  /* domino */
        pg_img_rect(im, 18, 4, 28, 56, C(0x2A2630)); pg_img_rect(im, 20, 6, 24, 52, C(0xF6F0DC));
        pg_img_rect(im, 20, 30, 24, 3, C(0x2A2630));
        pg_img_disc(im, 32, 16, 3.6f, C(0x23242C)); pg_img_disc(im, 26, 46, 3.4f, C(0xD02838)); pg_img_disc(im, 38, 46, 3.4f, C(0xD02838)); pg_img_disc(im, 26, 20, 3.4f, C(0x23242C));
        break;
    case IC_BLOCK2:  /* wheel */
        pg_img_disc(im, 32, 32, 27, C(0x1C1E26)); pg_img_ring(im, 32, 32, 23, 3, C(0x4A5062));
        pg_img_disc(im, 32, 32, 15, C(0xD8DCE8)); pg_img_disc(im, 32, 32, 11, C(0xB02838)); pg_img_disc(im, 32, 32, 3, C(0xFFFFFF));
        for (int i = 0; i < 5; i++) { float a = (float)i * PG_TAU / 5.0f; pg_img_line(im, 32, 32, 32 + cosf(a) * 11, 32 + sinf(a) * 11, 3, C(0xF4F4FF)); }
        break;
    case IC_BLOCK3:  /* little car */
        pg_img_rect(im, 6, 28, 52, 15, C(0xF4B820)); pg_img_rect(im, 6, 28, 52, 3, C(0xFFE888));
        pg_img_rect(im, 18, 15, 28, 14, C(0xE89810)); pg_img_rect(im, 22, 18, 9, 9, C(0x68D0F8)); pg_img_rect(im, 33, 18, 9, 9, C(0x68D0F8));
        pg_img_disc(im, 18, 46, 8, C(0x1C1E26)); pg_img_disc(im, 46, 46, 8, C(0x1C1E26)); pg_img_disc(im, 18, 46, 3.5f, C(0xD8DCE8)); pg_img_disc(im, 46, 46, 3.5f, C(0xD8DCE8));
        break;
    case IC_FAN:
        for (int i = 0; i < 4; i++) {
            float a = (float)i * PG_TAU / 4.0f + 0.5f;
            pg_img_line(im, 32, 32, 32 + cosf(a) * 20, 32 + sinf(a) * 20, 12, C(0x88C8F0));
            pg_img_line(im, 32, 32, 32 + cosf(a + 0.3f) * 18, 32 + sinf(a + 0.3f) * 18, 4, C(0xDCF4FF));
        }
        pg_img_ring(im, 32, 32, 28, 4, C(0x7890B4)); pg_img_disc(im, 32, 32, 7, C(0x344868)); pg_img_disc(im, 31, 31, 3, C(0xC8DCF8));
        break;
    case IC_TRAMP:
        pg_img_rect(im, 6, 20, 52, 9, C(0xFFC800)); pg_img_rect(im, 6, 20, 52, 3, C(0xFFF0A0));
        for (int i = 0; i < 6; i++) pg_img_line(im, 14, 30.0f + 4.5f * (float)i, 50, 30.0f + 4.5f * (float)i + ((i & 1) ? -2 : 2), 3, C(0xB8C4D8));
        pg_img_rect(im, 8, 54, 48, 5, C(0x56627A));
        pg_img_line(im, 32, 14, 32, 3, 3, C(0xFFFFFF)); pg_img_line(im, 26, 8, 32, 3, 3, C(0xFFFFFF)); pg_img_line(im, 38, 8, 32, 3, 3, C(0xFFFFFF));
        break;
    case IC_BUMPER:
        shaded_disc(im, 32, 32, 26, C(0xE83050)); pg_img_ring(im, 32, 32, 18, 3, C(0xFFE0E8));
        pg_img_star(im, 32, 32, 11, 5, 5, -PG_PI * 0.5f, C(0xFFF4C0));
        break;
    case IC_SPINNER:
        pg_img_line(im, 8, 32, 56, 32, 9, C(0x38C8E8)); pg_img_line(im, 32, 8, 32, 56, 9, C(0xF0A020));
        pg_img_line(im, 8, 30, 56, 30, 3, C(0xC8F4FF)); pg_img_disc(im, 32, 32, 8, C(0x56627A)); pg_img_disc(im, 31, 31, 4, C(0xDCE6F8));
        break;
    case IC_MAGNET:
        pg_img_ring(im, 32, 28, 17, 11, C(0xE03038));
        pg_img_rect(im, 15, 28, 11, 24, C(0xE03038)); pg_img_rect(im, 38, 28, 11, 24, C(0xE03038));
        pg_img_rect(im, 15, 46, 11, 8, C(0xE8EEF8)); pg_img_rect(im, 38, 46, 11, 8, C(0xE8EEF8));
        pg_img_ring(im, 32, 28, 19, 3, C(0xFF9098));
        break;
    case IC_POPPER:
        for (int i = 0; i < 5; i++) pg_img_line(im, 18, 56.0f - 6.5f * (float)i, 46, 56.0f - 6.5f * (float)i - 3, 4, C(0xB8C4D8));
        shaded_disc(im, 32, 20, 15, C(0xFF7A28));
        pg_img_line(im, 8, 8, 14, 12, 3, C(0xFFF0A0)); pg_img_line(im, 56, 8, 50, 12, 3, C(0xFFF0A0)); pg_img_line(im, 4, 22, 11, 22, 3, C(0xFFF0A0)); pg_img_line(im, 60, 22, 53, 22, 3, C(0xFFF0A0));
        break;
    case IC_DRAW:
        pg_img_line(im, 6, 54, 58, 26, 11, C(0x1C98C0)); pg_img_line(im, 6, 51, 58, 23, 5, C(0x68F0FF));
        shaded_disc(im, 40, 17, 9, C(0xE83838));
        break;
    case IC_BALLOON:
        pg_img_line(im, 32, 46, 27, 61, 2, C(0xE0E8F4));
        pg_img_disc(im, 32, 47, 4, C(0xA8206C));
        shaded_disc(im, 32, 27, 20, C(0xE8409C));
        break;
    case IC_HAND:
        for (int i = 0; i < 4; i++) {
            float fx = 20.0f + 8.0f * (float)i, tip = 8.0f + 4.0f * (float)(i == 0 || i == 3) + 2.0f * (float)(i == 2);
            pg_img_line(im, fx, 38, fx, tip + 4, 7, C(0xF4B878)); pg_img_disc(im, fx, tip + 3, 3.5f, C(0xF4B878));
        }
        pg_img_line(im, 17, 46, 8, 33, 7, C(0xF4B878)); pg_img_disc(im, 8, 33, 3.5f, C(0xF4B878));
        pg_img_disc(im, 32, 45, 16, C(0xC88848)); pg_img_disc(im, 32, 44, 15, C(0xF4B878));
        pg_img_disc(im, 28, 40, 6, C(0xFFD8A8));
        break;
    case IC_ERASE:
        pg_img_line(im, 12, 48, 31, 29, 22, C(0x3A6CE0)); pg_img_line(im, 31, 29, 50, 10, 22, C(0xFF7AA8));
        pg_img_line(im, 14, 41, 31, 24, 5, C(0x78A0FF)); pg_img_line(im, 31, 24, 48, 7, 5, C(0xFFB4CC));
        pg_img_disc(im, 12, 58, 2.5f, C(0xE8E8F0)); pg_img_disc(im, 24, 60, 2, C(0xE8E8F0)); pg_img_disc(im, 4, 54, 2, C(0xE8E8F0));
        break;
    case IC_BIN:
        pg_img_rect(im, 10, 15, 44, 7, C(0xA01E30)); pg_img_rect(im, 24, 9, 16, 7, C(0xA01E30));
        for (int y = 24; y < 58; y++) pg_img_rect(im, 14 + (y - 24) / 10, y, 36 - 2 * ((y - 24) / 10), 1, pg_argb_lerp(C(0xF0606A), C(0xB02838), (float)(y - 24) / 34.0f));
        for (int i = 0; i < 3; i++) pg_img_rect(im, 22 + 10 * i, 28, 3, 25, C(0x7A1424));
        pg_img_rect(im, 10, 15, 44, 2, C(0xFF8890));
        break;
    default:  /* arrow: a fat chevron pointing right, white with a soft edge */
        pg_img_line(im, 22, 10, 46, 32, 14, C(0x203050)); pg_img_line(im, 46, 32, 22, 54, 14, C(0x203050));
        pg_img_line(im, 22, 10, 46, 32, 8, C(0xFFFFFF)); pg_img_line(im, 46, 32, 22, 54, 8, C(0xFFFFFF));
        break;
    }
    return im;
}

static PG_Tex icon_tex[IC_COUNT];
void art_icons_init(void)
{
    for (int sh = 0; sh < IC_COUNT / 4; sh++) {
        PG_Image *sheet = pg_img_new(128, 128, 0);
        for (int k = 0; k < 4; k++) {
            PG_Image *p = paint_icon(sh * 4 + k);
            blit(sheet, p, (k & 1) * 64, (k >> 1) * 64);
            pg_img_free(p);
        }
        PG_Tex t = finish(sheet, 0);
        for (int k = 0; k < 4; k++) icon_tex[sh * 4 + k] = art_sub(t, k, 2, 2);
    }
}
PG_Tex art_icon(int id) { return icon_tex[id]; }

/* zone pictograms: what happens in that part of the room, painted on lit signs */
static PG_Image *paint_sign(int id)
{
    PG_Image *im = pg_img_new(64, 64, C(0x10182A));
    pg_img_gradient_v(im, 0, 0, 64, 64, C(0x2A3A5C), C(0x121C32));
    pg_img_frame(im, 0, 0, 64, 64, 3, C(0x6C84B0));
    pg_img_frame(im, 4, 4, 56, 56, 1, C(0x0A1020));
    switch (id) {
    case 0:  /* balls falling from a pipe */
        pg_img_rect(im, 26, 6, 12, 14, C(0xA8B8D0)); pg_img_rect(im, 22, 18, 20, 5, C(0x7C8CA8));
        shaded_disc(im, 32, 31, 6, C(0xE8483C)); shaded_disc(im, 24, 43, 7, C(0x38C0F0)); shaded_disc(im, 41, 49, 7, C(0xF4C424));
        break;
    case 1:  /* cog */
        for (int i = 0; i < 8; i++) { float a = (float)i * PG_TAU / 8.0f; pg_img_line(im, 32 + cosf(a) * 14, 32 + sinf(a) * 14, 32 + cosf(a) * 22, 32 + sinf(a) * 22, 7, C(0x30D8E8)); }
        pg_img_disc(im, 32, 32, 18, C(0x30D8E8)); pg_img_disc(im, 32, 32, 8, C(0x121C32));
        break;
    case 2:  /* star bumper */
        shaded_disc(im, 32, 32, 22, C(0xE03CC8)); pg_img_star(im, 32, 32, 15, 6, 5, -PG_PI * 0.5f, C(0xFFF0A0));
        break;
    case 3:  /* lift: arrows up */
        for (int k = 0; k < 3; k++) { float y = 20.0f + 14.0f * (float)k; pg_img_line(im, 16, y + 10, 32, y - 4, 6, C(0x70F060)); pg_img_line(im, 48, y + 10, 32, y - 4, 6, C(0x70F060)); }
        break;
    case 4:  /* music note */
        pg_img_disc(im, 24, 46, 9, C(0xFFD040)); pg_img_disc(im, 44, 42, 9, C(0xFFD040));
        pg_img_line(im, 31, 46, 31, 14, 4, C(0xFFD040)); pg_img_line(im, 51, 42, 51, 12, 4, C(0xFFD040)); pg_img_line(im, 31, 14, 51, 12, 6, C(0xFFD040));
        break;
    default: /* fan and rocket */
        for (int i = 0; i < 3; i++) { float a = (float)i * PG_TAU / 3.0f; pg_img_line(im, 32, 32, 32 + cosf(a) * 20, 32 + sinf(a) * 20, 10, C(0xFF7A48)); }
        pg_img_disc(im, 32, 32, 6, C(0xFFE0C0));
        break;
    }
    return im;
}

static PG_Tex sign_tex[6];
void art_signs_init(void)
{
    for (int sh = 0; sh < 2; sh++) {
        PG_Image *sheet = pg_img_new(128, 128, 0);
        for (int k = 0; k < 4; k++) {
            int id = sh * 4 + k;
            PG_Image *p = paint_sign(id < 6 ? id : 0);
            blit(sheet, p, (k & 1) * 64, (k >> 1) * 64);
            pg_img_free(p);
        }
        PG_Tex t = finish(sheet, 1);
        for (int k = 0; k < 4; k++) if (sh * 4 + k < 6) sign_tex[sh * 4 + k] = art_sub(t, k, 2, 2);
    }
}
PG_Tex art_sign(int i) { return sign_tex[i]; }

/* machine decals: 0 rocket body, 1 button top, 2 drum skin, 3 brass */
static PG_Tex mach_tex[4];
void art_mach_init(void)
{
    PG_Image *sheet = pg_img_new(128, 128, 0);
    PG_Image *p = pg_img_new(64, 64, C(0xF0F4FF));
    pg_img_gradient_v(p, 0, 0, 64, 64, C(0xFFFFFF), C(0xA8B4C8));
    pg_img_rect(p, 0, 12, 64, 8, C(0xE83030)); pg_img_rect(p, 0, 44, 64, 8, C(0xE83030));
    pg_img_disc(p, 32, 32, 8, C(0x28344C)); pg_img_disc(p, 32, 32, 6, C(0x58C8F0)); pg_img_disc(p, 30, 30, 2, C(0xFFFFFF));
    blit(sheet, p, 0, 0); pg_img_free(p);
    p = pg_img_new(64, 64, C(0xD02030));
    pg_img_gradient_radial(p, 26, 24, 40, C(0xFF8890), C(0xA00818));
    pg_img_ring(p, 32, 32, 30, 4, C(0xFFD860));
    pg_img_star(p, 32, 32, 14, 6, 5, -PG_PI * 0.5f, C(0xFFF4C0));
    blit(sheet, p, 64, 0); pg_img_free(p);
    p = pg_img_new(64, 64, C(0xF4E8D0));
    pg_img_gradient_radial(p, 32, 32, 40, C(0xFFFFFF), C(0xD8C49C));
    pg_img_ring(p, 32, 32, 28, 3, C(0xB89868)); pg_img_ring(p, 32, 32, 14, 2, C(0xC8AC78));
    pg_img_noise(p, 8, 41);
    blit(sheet, p, 0, 64); pg_img_free(p);
    p = pg_img_new(64, 64, C(0xE8B838));
    pg_img_gradient_v(p, 0, 0, 64, 64, C(0xFFF0A0), C(0x9A6410));
    for (int y = 8; y < 64; y += 14) pg_img_rect(p, 0, y, 64, 2, C(0x7A4C08));
    blit(sheet, p, 64, 64); pg_img_free(p);
    PG_Tex t = finish(sheet, 1);
    for (int k = 0; k < 4; k++) mach_tex[k] = art_sub(t, k, 2, 2);
}
PG_Tex art_mach(int i) { return mach_tex[i]; }

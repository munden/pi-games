/* props.c - scenery pieces drawn into the picture, one function per kind. */
#include "scene.h"
#include <math.h>

#define OUT p_ol
static float fmx(float a, float b) { return a > b ? a : b; }

void dog_draw(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2, int face)
{
    float f = (float)face;
    p_ell(im, x, y + 0.5f * s, 9 * s, 2.4f * s, 0, 0x55201830u);
    p_cap_o(im, x - f * 6 * s, y - 6 * s, x - f * 6.5f * s, y - 0.8f * s, 3.0f * s, shade(c1, 0.9f));
    p_cap_o(im, x + f * 5 * s, y - 6 * s, x + f * 5.5f * s, y - 0.8f * s, 3.0f * s, shade(c1, 0.9f));
    p_cap_o(im, x - f * 10 * s, y - 10 * s, x - f * 14 * s, y - 16 * s, 2.2f * s, c1);
    p_ell_o(im, x, y - 9 * s, 9.5f * s, 5.2f * s, c1);
    p_ell(im, x - f * 2 * s, y - 10 * s, 3.4f * s, 2.4f * s, 0, c2);
    p_ell_o(im, x + f * 9.5f * s, y - 14 * s, 4.6f * s, 4.2f * s, c1);
    p_tri_o(im, x + f * 8 * s, y - 17 * s, x + f * 5.4f * s, y - 12.5f * s, x + f * 6.2f * s, y - 19.5f * s, c2);
    p_ell_o(im, x + f * 13.2f * s, y - 12.8f * s, 2.4f * s, 1.8f * s, shade(c1, 1.1f));
    p_ell(im, x + f * 14.6f * s, y - 13.4f * s, 0.9f * s, 0.8f * s, 0, 0xFF18121Au);
    p_ell(im, x + f * 10.6f * s, y - 15.2f * s, 0.8f * s, 0.9f * s, 0, 0xFF18121Au);
}

/* ------------------------------------------------------------------ beach */
static void palm(Img *im, float x, float y, float s, float lean)
{
    float tx[9], ty[9];
    for (int i = 0; i <= 8; i++) { float t = (float)i / 8.0f; tx[i] = x + lean * s * t * t; ty[i] = y - 125 * s * t; }
    for (int i = 0; i < 8; i++) p_cap(im, tx[i], ty[i], tx[i + 1], ty[i + 1], (9.5f - 4.5f * (float)i / 8.0f) * s, 1.3f, OUT);
    for (int i = 0; i < 8; i++) {
        p_cap(im, tx[i], ty[i], tx[i + 1], ty[i + 1], (9.5f - 4.5f * (float)i / 8.0f) * s, 0, (i & 1) ? 0xFF8F5E30u : 0xFF7A4E27u);
        p_cap(im, tx[i] + 2 * s, ty[i], tx[i + 1] + 2 * s, ty[i + 1], 2.6f * s, 0, 0x30FFFFFFu);
    }
    float cx = tx[8], cy = ty[8];
    for (int k = 0; k < 9; k++) {
        float a = -PG_PI * 0.97f + (float)k * PG_PI * 0.94f / 8.0f;
        float dx = cosf(a), dy = sinf(a);
        float tipx = cx + dx * 84 * s, tipy = cy + dy * 34 * s + 34 * s * fabsf(dx);
        float mx = cx + dx * 44 * s, my = cy + dy * 36 * s - 8 * s;
        float nx = -dy, ny = dx;
        float v[8] = { cx, cy, mx + nx * 12 * s, my + ny * 7 * s, tipx, tipy, mx - nx * 12 * s, my - ny * 7 * s };
        p_poly_o(im, v, 4, (k & 1) ? 0xFF2F9B48u : 0xFF3FB25Au);
        p_cap(im, cx, cy, tipx, tipy, 1.0f, 0, 0xFF1F7A38u);
    }
    p_ell_o(im, cx - 3 * s, cy + 3 * s, 3.5f * s, 3.5f * s, 0xFF6B4423u);
    p_ell_o(im, cx + 3 * s, cy + 4 * s, 3.5f * s, 3.5f * s, 0xFF7A4E27u);
}

static void umbrella(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2)
{
    p_ell(im, x + 12 * s, y + 1 * s, 34 * s, 5 * s, 0, 0x40201830u);
    p_cap_o(im, x + 2 * s, y, x, y - 66 * s, 3.0f * s, 0xFFE8E4DAu);
    float rx[9], ry[9];
    for (int i = 0; i <= 8; i++) { float t = PG_PI * (float)i / 8.0f; rx[i] = x - cosf(t) * 40 * s; ry[i] = y - 62 * s + sinf(t) * 4.5f * s; }
    float hull[22]; int n = 0;
    hull[n++] = x; hull[n++] = y - 92 * s;
    for (int i = 0; i <= 8; i++) { hull[n++] = rx[i]; hull[n++] = ry[i]; }
    p_poly(im, hull, 10, 1.2f, OUT);
    for (int i = 0; i < 8; i++) {
        float v[6] = { x, y - 92 * s, rx[i], ry[i], rx[i + 1], ry[i + 1] };
        p_poly(im, v, 3, 0, (i & 1) ? c2 : c1);
        p_ell(im, (rx[i] + rx[i + 1]) * 0.5f, (ry[i] + ry[i + 1]) * 0.5f + 0.5f * s, 5.4f * s, 3.4f * s, 0, (i & 1) ? c2 : c1);
    }
    p_ell(im, x - 12 * s, y - 80 * s, 7 * s, 3 * s, 0, 0x50FFFFFFu);
    p_ell_o(im, x, y - 93 * s, 2.2f * s, 2.2f * s, 0xFFE8E4DAu);
}

static void towel(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2)
{
    for (int i = 0; i < 6; i++) {
        float x0 = -38 + i * 12.67f, x1 = x0 + 12.67f;
        float v[8] = { x + x0 * s * 0.92f, y - 12 * s, x + x1 * s * 0.92f, y - 12 * s, x + x1 * s, y + 12 * s, x + x0 * s, y + 12 * s };
        if (i == 0) { float h[8] = { x - 35 * s, y - 12 * s, x + 35 * s, y - 12 * s, x + 38 * s, y + 12 * s, x - 38 * s, y + 12 * s }; p_poly(im, h, 4, 1.2f, OUT); }
        p_poly(im, v, 4, 0, (i & 1) ? c2 : c1);
    }
}

static void castle(Img *im, float x, float y, float s, uint32_t c)
{
    uint32_t d = shade(c, 0.82f);
    p_ell(im, x, y + 1, 30 * s, 5 * s, 0, 0x40201830u);
    float b[8] = { x - 26 * s, y, x + 26 * s, y, x + 21 * s, y - 20 * s, x - 21 * s, y - 20 * s };
    p_poly_o(im, b, 4, c);
    p_poly(im, (float[]){ x + 8 * s, y, x + 26 * s, y, x + 21 * s, y - 20 * s, x + 8 * s, y - 20 * s }, 4, 0, d);
    for (int k = -1; k <= 1; k += 2) {
        float tx = x + k * 20 * s;
        p_rrect_o(im, tx, y - 18 * s, 11 * s, 36 * s, 2 * s, k < 0 ? c : d);
        for (int m = -1; m <= 1; m++) p_rect(im, (int)(tx + m * 4.2f * s - 1.6f * s), (int)(y - 39 * s), (int)(tx + m * 4.2f * s + 1.6f * s), (int)(y - 35 * s), k < 0 ? c : d);
        p_cap(im, tx - 2.5f * s, y - 32 * s, tx - 2.5f * s, y - 28 * s, 2.0f * s, 0, 0xFF6B4A28u);
    }
    p_rrect_o(im, x, y - 24 * s, 18 * s, 30 * s, 2 * s, c);
    p_rrect_o(im, x, y - 6 * s, 7 * s, 11 * s, 3 * s, 0xFF6B4A28u);
    p_cap_o(im, x, y - 40 * s, x, y - 54 * s, 1.4f * s, 0xFFE8E0D0u);
    float fl[6] = { x, y - 54 * s, x + 11 * s, y - 50 * s, x, y - 46 * s };
    p_poly_o(im, fl, 3, 0xFFE0453Cu);
}

static void beachball(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2)
{
    float r = 10 * s, cy = y - r;
    p_ell(im, x + 3 * s, y + 0.5f, 11 * s, 3 * s, 0, 0x45201830u);
    p_ell_o(im, x, cy, r, r, 0xFFF4F0E8u);
    for (int k = 0; k < 3; k++) {
        float a0 = (float)k * PG_TAU / 3.0f + 0.4f, a1 = a0 + PG_TAU / 6.0f;
        float v[6] = { x, cy, x + cosf(a0) * r * 0.97f, cy + sinf(a0) * r * 0.97f, x + cosf(a1) * r * 0.97f, cy + sinf(a1) * r * 0.97f };
        p_poly(im, v, 3, 0, k == 1 ? c2 : c1);
    }
    p_ell(im, x - 3 * s, cy - 4 * s, 2.4f * s, 1.6f * s, 0, 0x90FFFFFFu);
}

static void board(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2)
{
    p_ell(im, x + 6 * s, y + 1, 12 * s, 3 * s, 0, 0x45201830u);
    p_cap_o(im, x, y, x + 6 * s, y - 62 * s, 15 * s, c1);
    p_cap(im, x + 0.6f * s, y - 6 * s, x + 5.4f * s, y - 56 * s, 3.5f * s, 0, c2);
    p_ell(im, x + 6.2f * s, y - 68 * s, 5 * s, 4 * s, 0, c1);
    p_cap(im, x - 3 * s, y - 14 * s, x - 3 * s, y - 40 * s, 1.0f * s, 0, 0x50FFFFFFu);
}

static void hut(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 44 * s, 6 * s, 0, 0x45201830u);
    for (int k = -1; k <= 1; k += 2) p_cap_o(im, x + k * 30 * s, y, x + k * 28 * s, y - 56 * s, 5 * s, 0xFFEFE8D8u);
    p_cap_o(im, x - 14 * s, y, x - 8 * s, y - 52 * s, 3 * s, 0xFFEFE8D8u);
    p_cap_o(im, x + 6 * s, y, x + 12 * s, y - 52 * s, 3 * s, 0xFFEFE8D8u);
    p_rrect_o(im, x, y - 78 * s, 74 * s, 40 * s, 3 * s, 0xFFF2F0E8u);
    p_rect(im, (int)(x - 36 * s), (int)(y - 84 * s), (int)(x + 36 * s), (int)(y - 78 * s), 0xFFE0453Cu);
    p_rrect_o(im, x, y - 80 * s, 36 * s, 16 * s, 2 * s, 0xFF7FCBEFu);
    float rf[8] = { x - 46 * s, y - 96 * s, x + 46 * s, y - 96 * s, x + 38 * s, y - 108 * s, x - 38 * s, y - 108 * s };
    p_poly_o(im, rf, 4, 0xFFE0453Cu);
    p_cap_o(im, x + 38 * s, y - 108 * s, x + 38 * s, y - 124 * s, 1.5f * s, 0xFFE8E0D0u);
    float fl[6] = { x + 38 * s, y - 124 * s, x + 52 * s, y - 120 * s, x + 38 * s, y - 116 * s };
    p_poly_o(im, fl, 3, 0xFFFFC83Du);
}

static void chair(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2)
{
    p_ell(im, x, y + 1, 20 * s, 3.5f * s, 0, 0x40201830u);
    p_cap_o(im, x - 14 * s, y, x - 8 * s, y - 14 * s, 2.5f * s, 0xFF9B7040u);
    p_cap_o(im, x + 14 * s, y, x + 6 * s, y - 12 * s, 2.5f * s, 0xFF9B7040u);
    float back[8] = { x - 12 * s, y - 14 * s, x - 6 * s, y - 14 * s, x - 2 * s, y - 36 * s, x - 10 * s, y - 38 * s };
    for (int i = 0; i < 4; i++) {
        float t0 = (float)i / 4, t1 = (float)(i + 1) / 4;
        float v[8] = { back[0] + (back[6] - back[0]) * t0, back[1] + (back[7] - back[1]) * t0, back[0] + (back[6] - back[0]) * t1, back[1] + (back[7] - back[1]) * t1,
                       back[2] + (back[4] - back[2]) * t1, back[3] + (back[5] - back[3]) * t1, back[2] + (back[4] - back[2]) * t0, back[3] + (back[5] - back[3]) * t0 };
        if (i == 0) p_poly(im, back, 4, 1.2f, OUT);
        p_poly(im, v, 4, 0, (i & 1) ? c2 : c1);
    }
    float seat[8] = { x - 12 * s, y - 14 * s, x + 14 * s, y - 8 * s, x + 14 * s, y - 13 * s, x - 6 * s, y - 18 * s };
    p_poly_o(im, seat, 4, c1);
}

static void crab(Img *im, float x, float y, float s)
{
    uint32_t c = 0xFFE24A3Au;
    p_ell(im, x, y + 1, 9 * s, 2 * s, 0, 0x40201830u);
    for (int k = -1; k <= 1; k += 2) {
        p_cap_o(im, x + k * 5 * s, y - 4 * s, x + k * 11 * s, y - 1 * s, 1.5f * s, c);
        p_cap_o(im, x + k * 6 * s, y - 6 * s, x + k * 11 * s, y - 12 * s, 1.8f * s, c);
        p_ell_o(im, x + k * 11 * s, y - 13 * s, 3.4f * s, 3.0f * s, c);
        p_cap(im, x + k * 3 * s, y - 8 * s, x + k * 3 * s, y - 12 * s, 0.9f * s, 0, p_ol);
        p_ell(im, x + k * 3 * s, y - 12.4f * s, 1.4f * s, 1.4f * s, 0, 0xFFFFFFFFu);
    }
    p_ell_o(im, x, y - 4.5f * s, 7.5f * s, 4.4f * s, c);
}

static void gull(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 8 * s, 2 * s, 0, 0x40201830u);
    p_cap(im, x - 1.5f * s, y - 4 * s, x - 1.5f * s, y, 1.0f * s, 0.8f, p_ol);
    p_cap(im, x + 1.5f * s, y - 4 * s, x + 1.5f * s, y, 1.0f * s, 0, 0xFFF29A2Eu);
    p_tri_o(im, x - 6 * s, y - 8 * s, x - 11 * s, y - 12 * s, x - 5 * s, y - 4 * s, 0xFFB8C2CCu);
    p_ell_o(im, x, y - 8 * s, 6.5f * s, 4.2f * s, 0xFFF4F6F8u);
    p_ell(im, x - 1 * s, y - 8.5f * s, 4.4f * s, 2.4f * s, 0, 0xFFB8C2CCu);
    p_ell_o(im, x + 5.5f * s, y - 12 * s, 3.0f * s, 2.8f * s, 0xFFF4F6F8u);
    p_tri_o(im, x + 8 * s, y - 12.5f * s, x + 12 * s, y - 11.5f * s, x + 8 * s, y - 10.5f * s, 0xFFF29A2Eu);
    p_ell(im, x + 6 * s, y - 12.6f * s, 0.7f * s, 0.7f * s, 0, 0xFF18121Au);
}

static void cart(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 36 * s, 5 * s, 0, 0x40201830u);
    p_rrect_o(im, x, y - 22 * s, 52 * s, 28 * s, 3 * s, 0xFFF4F0E4u);
    p_rect(im, (int)(x - 26 * s), (int)(y - 18 * s), (int)(x + 26 * s), (int)(y - 12 * s), 0xFFE0453Cu);
    p_rrect_o(im, x - 6 * s, y - 28 * s, 32 * s, 9 * s, 2 * s, 0xFF7FCBEFu);
    for (int k = -1; k <= 1; k += 2) { p_ell_o(im, x + k * 18 * s, y - 4 * s, 6 * s, 6 * s, 0xFF55505Au); p_ell(im, x + k * 18 * s, y - 4 * s, 2 * s, 2 * s, 0, 0xFFD0D0D8u); }
    p_cap_o(im, x, y - 36 * s, x, y - 62 * s, 2.4f * s, 0xFFE8E4DAu);
    for (int i = 0; i < 6; i++) {
        float a0 = PG_PI * (float)i / 6.0f, a1 = PG_PI * (float)(i + 1) / 6.0f;
        float v[6] = { x, y - 66 * s, x - cosf(a0) * 34 * s, y - 48 * s, x - cosf(a1) * 34 * s, y - 48 * s };
        if (i == 0) { float h[6] = { x, y - 66 * s, x - 34 * s, y - 48 * s, x + 34 * s, y - 48 * s }; p_poly(im, h, 3, 1.2f, OUT); }
        p_poly(im, v, 3, 0, (i & 1) ? 0xFFF4F0E4u : 0xFFE0453Cu);
    }
}

/* ----------------------------------------------------------------- market */
static void stall(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2, uint32_t goods)
{
    p_ell(im, x, y + 1, 56 * s, 6 * s, 0, 0x45201830u);
    p_cap_o(im, x - 44 * s, y - 2 * s, x - 44 * s, y - 86 * s, 4 * s, 0xFF7A5230u);
    p_cap_o(im, x + 44 * s, y - 2 * s, x + 44 * s, y - 86 * s, 4 * s, 0xFF7A5230u);
    p_rrect_o(im, x, y - 14 * s, 84 * s, 22 * s, 2 * s, 0xFF9B6A3Au);
    p_rect(im, (int)(x - 40 * s), (int)(y - 8 * s), (int)(x + 40 * s), (int)(y - 6 * s), 0x30000000u);
    for (int i = 0; i < 9; i++) {
        float gx = x - 36 * s + (float)i * 9 * s;
        uint32_t gc = (i % 3 == 0) ? goods : (i % 3 == 1) ? shade(goods, 0.82f) : mix(goods, 0xFFFFFFFFu, 0.2f);
        p_ell_o(im, gx, y - 29 * s, 4.6f * s, 4.4f * s, gc);
        p_ell(im, gx - 1.2f * s, y - 30.5f * s, 1.3f * s, 1.0f * s, 0, 0x80FFFFFFu);
    }
    float aw[8] = { x - 54 * s, y - 100 * s, x + 54 * s, y - 100 * s, x + 50 * s, y - 80 * s, x - 50 * s, y - 80 * s };
    p_poly(im, aw, 4, 1.2f, OUT);
    for (int i = 0; i < 8; i++) {
        float x0 = -54 + (float)i * 13.5f, x1 = x0 + 13.5f;
        float v[8] = { x + x0 * s, y - 100 * s, x + x1 * s, y - 100 * s, x + x1 * s * 0.95f, y - 80 * s, x + x0 * s * 0.95f, y - 80 * s };
        p_poly(im, v, 4, 0, (i & 1) ? c2 : c1);
        p_ell_o(im, x + (x0 + 6.75f) * s * 0.97f, y - 80 * s, 6.75f * s, 5 * s, (i & 1) ? c2 : c1);
    }
    p_rect(im, (int)(x - 54 * s), (int)(y - 101 * s), (int)(x + 54 * s), (int)(y - 98 * s), shade(c1, 0.8f));
}

static void crate(Img *im, float x, float y, float s, uint32_t goods)
{
    p_ell(im, x + 3 * s, y + 1, 22 * s, 4 * s, 0, 0x45201830u);
    p_rrect_o(im, x, y - 11 * s, 30 * s, 22 * s, 1.5f * s, 0xFFB98A52u);
    for (int i = 0; i < 3; i++) p_cap(im, x - 14 * s, y - (4 + i * 7) * s, x + 14 * s, y - (4 + i * 7) * s, 1.0f * s, 0, 0xFF8A6030u);
    p_cap(im, x - 13 * s, y - 20 * s, x - 13 * s, y - 2 * s, 2.0f * s, 0, 0xFF8A6030u);
    p_cap(im, x + 13 * s, y - 20 * s, x + 13 * s, y - 2 * s, 2.0f * s, 0, 0xFF8A6030u);
    if (goods) for (int i = 0; i < 5; i++) {
        p_ell_o(im, x - 10 * s + (float)i * 5 * s, y - 22 * s - (float)(i & 1) * 2 * s, 3.6f * s, 3.4f * s, (i & 1) ? goods : shade(goods, 0.85f));
    }
}

static void barrel(Img *im, float x, float y, float s)
{
    p_ell(im, x + 2, y + 1, 15 * s, 3.5f * s, 0, 0x45201830u);
    p_ell_o(im, x, y - 14 * s, 11.5f * s, 15 * s, 0xFF9B6234u);
    p_cap(im, x - 9 * s, y - 22 * s, x + 9 * s, y - 22 * s, 2.0f * s, 0, 0xFF55402Eu);
    p_cap(im, x - 11 * s, y - 14 * s, x + 11 * s, y - 14 * s, 2.0f * s, 0, 0xFF55402Eu);
    p_cap(im, x - 9 * s, y - 6 * s, x + 9 * s, y - 6 * s, 2.0f * s, 0, 0xFF55402Eu);
    p_cap(im, x - 4 * s, y - 26 * s, x - 5 * s, y - 3 * s, 2.0f * s, 0, 0x30FFFFFFu);
}

static void lamp(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 10 * s, 2.5f * s, 0, 0x45201830u);
    p_cap_o(im, x, y, x, y - 100 * s, 4 * s, 0xFF2F3A44u);
    p_rrect_o(im, x, y - 6 * s, 11 * s, 9 * s, 2 * s, 0xFF2F3A44u);
    p_cap_o(im, x, y - 96 * s, x + 11 * s, y - 100 * s, 2.5f * s, 0xFF2F3A44u);
    p_ell_o(im, x + 11 * s, y - 92 * s, 6 * s, 8 * s, 0xFFFFE9A0u);
    p_ell(im, x + 11 * s, y - 92 * s, 14 * s, 14 * s, 0, 0x22FFE08Au);
}

static void fountain(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 4 * s, 92 * s, 22 * s, 0, 0x40201830u);
    p_ell_o(im, x, y - 6 * s, 84 * s, 22 * s, 0xFFB8B2A6u);
    p_ell(im, x, y - 12 * s, 74 * s, 17 * s, 0, 0xFF6FC4E6u);
    p_ell(im, x - 14 * s, y - 14 * s, 38 * s, 7 * s, 0, 0x50FFFFFFu);
    p_rrect_o(im, x, y - 44 * s, 16 * s, 50 * s, 3 * s, 0xFFCFC9BCu);
    p_ell_o(im, x, y - 64 * s, 36 * s, 9 * s, 0xFFB8B2A6u);
    p_ell(im, x, y - 66 * s, 30 * s, 6 * s, 0, 0xFF6FC4E6u);
    p_rrect_o(im, x, y - 82 * s, 9 * s, 30 * s, 2 * s, 0xFFCFC9BCu);
    p_ell_o(im, x, y - 98 * s, 14 * s, 6 * s, 0xFFB8B2A6u);
    for (int k = -2; k <= 2; k++) {
        float tx = x + (float)k * 14 * s;
        p_cap(im, x, y - 104 * s, tx, y - 66 * s, 1.8f * s, 0, 0xB0CFEFFFu);
        p_cap(im, tx, y - 66 * s, tx + (float)k * 6 * s, y - 14 * s, 1.5f * s, 0, 0x90CFEFFFu);
    }
    p_ell(im, x, y - 106 * s, 4 * s, 4 * s, 0, 0xFFFFFFFFu);
}

static void tree(Img *im, float x, float y, float s, uint32_t c)
{
    p_ell(im, x + 6 * s, y + 1, 30 * s, 5 * s, 0, 0x45201830u);
    p_rrect_o(im, x, y - 9 * s, 22 * s, 18 * s, 2 * s, 0xFF9B6234u);
    p_cap_o(im, x, y - 14 * s, x, y - 66 * s, 7 * s, 0xFF7A4E27u);
    p_cap_o(im, x, y - 50 * s, x - 14 * s, y - 70 * s, 4 * s, 0xFF7A4E27u);
    p_ell_o(im, x - 18 * s, y - 80 * s, 24 * s, 20 * s, shade(c, 0.9f));
    p_ell_o(im, x + 18 * s, y - 80 * s, 24 * s, 20 * s, shade(c, 0.9f));
    p_ell_o(im, x, y - 96 * s, 28 * s, 24 * s, c);
    p_ell(im, x - 8 * s, y - 104 * s, 14 * s, 9 * s, 0, 0x30FFFFFFu);
    for (int i = 0; i < 6; i++) p_ell(im, x + (float)((i * 37) % 50 - 25) * s, y - (78 + (float)((i * 23) % 36)) * s, 2.2f * s, 2.2f * s, 0, 0xFFE0453Cu);
}

static void cartm(Img *im, float x, float y, float s, uint32_t goods)
{
    p_ell(im, x, y + 1, 34 * s, 4.5f * s, 0, 0x45201830u);
    p_cap_o(im, x - 22 * s, y - 14 * s, x - 44 * s, y - 20 * s, 2.5f * s, 0xFF7A5230u);
    float bx[8] = { x - 26 * s, y - 14 * s, x + 28 * s, y - 14 * s, x + 24 * s, y - 30 * s, x - 22 * s, y - 30 * s };
    p_poly_o(im, bx, 4, 0xFFB98A52u);
    p_cap(im, x - 24 * s, y - 22 * s, x + 26 * s, y - 22 * s, 1.2f * s, 0, 0xFF8A6030u);
    for (int i = 0; i < 6; i++) p_ell_o(im, x - 18 * s + (float)i * 7.5f * s, y - 33 * s - (float)(i & 1) * 2 * s, 4.4f * s, 4.2f * s, (i & 1) ? goods : shade(goods, 0.82f));
    p_ell_o(im, x - 8 * s, y - 8 * s, 10 * s, 10 * s, 0xFF6A4A2Au);
    p_ell(im, x - 8 * s, y - 8 * s, 3 * s, 3 * s, 0, 0xFFD0B080u);
}

static void pigeon(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 6 * s, 1.6f * s, 0, 0x40201830u);
    p_cap(im, x - 1 * s, y - 3 * s, x - 1 * s, y, 0.9f * s, 0.7f, p_ol);
    p_cap(im, x + 1.5f * s, y - 3 * s, x + 1.5f * s, y, 0.9f * s, 0, 0xFFD06A5Au);
    p_tri_o(im, x - 5 * s, y - 7 * s, x - 10 * s, y - 5 * s, x - 4 * s, y - 3 * s, 0xFF7C8794u);
    p_ell_o(im, x, y - 6 * s, 5.5f * s, 3.8f * s, 0xFF9AA5B2u);
    p_ell(im, x + 3 * s, y - 7.5f * s, 3 * s, 1.8f * s, 0, 0xFF5BA08Cu);
    p_ell_o(im, x + 4.5f * s, y - 9.5f * s, 2.4f * s, 2.3f * s, 0xFF8A95A2u);
    p_tri(im, x + 6.6f * s, y - 9.8f * s, x + 9.5f * s, y - 9.2f * s, x + 6.6f * s, y - 8.6f * s, 0.6f, 0xFFE8B040u);
}

static void cat(Img *im, float x, float y, float s, uint32_t c)
{
    p_ell(im, x, y + 1, 9 * s, 2 * s, 0, 0x40201830u);
    p_cap_o(im, x - 7 * s, y - 5 * s, x - 12 * s, y - 14 * s, 2.0f * s, c);
    p_ell_o(im, x, y - 6 * s, 7.5f * s, 5.5f * s, c);
    p_tri_o(im, x + 2.6f * s, y - 15 * s, x + 5.6f * s, y - 15 * s, x + 4 * s, y - 20 * s, c);
    p_tri_o(im, x + 7.6f * s, y - 15 * s, x + 10.6f * s, y - 15 * s, x + 9 * s, y - 20 * s, c);
    p_ell_o(im, x + 6.5f * s, y - 12 * s, 5 * s, 4.4f * s, c);
    p_ell(im, x + 5 * s, y - 12.6f * s, 0.8f * s, 1.0f * s, 0, 0xFF18121Au);
    p_ell(im, x + 8.3f * s, y - 12.6f * s, 0.8f * s, 1.0f * s, 0, 0xFF18121Au);
    p_cap(im, x - 2 * s, y - 9 * s, x - 2 * s, y - 4 * s, 1.1f * s, 0, shade(c, 0.78f));
    p_cap(im, x + 1.5f * s, y - 9 * s, x + 1.5f * s, y - 4 * s, 1.1f * s, 0, shade(c, 0.78f));
}

static void sack(Img *im, float x, float y, float s, uint32_t c)
{
    p_ell(im, x + 2, y + 1, 16 * s, 3.5f * s, 0, 0x45201830u);
    p_ell_o(im, x, y - 11 * s, 13 * s, 12 * s, c);
    p_tri_o(im, x - 6 * s, y - 20 * s, x + 6 * s, y - 20 * s, x, y - 28 * s, c);
    p_cap(im, x - 5 * s, y - 21 * s, x + 5 * s, y - 21 * s, 2.0f * s, 0, 0xFF8A6030u);
    p_ell(im, x - 4 * s, y - 14 * s, 3 * s, 4 * s, 0, 0x30FFFFFFu);
}

static void flowers(Img *im, float x, float y, float s, uint32_t c)
{
    p_ell(im, x + 2, y + 1, 18 * s, 3.5f * s, 0, 0x45201830u);
    float pot[8] = { x - 11 * s, y - 20 * s, x + 11 * s, y - 20 * s, x + 8 * s, y, x - 8 * s, y };
    p_poly_o(im, pot, 4, 0xFFC4623Cu);
    for (int i = 0; i < 5; i++) {
        float fx = x - 10 * s + (float)i * 5 * s, fy = y - (32 + (float)((i * 7) % 9)) * s;
        p_cap(im, fx, fy, x - 6 * s + (float)i * 3 * s, y - 18 * s, 1.2f * s, 0, 0xFF2F9B48u);
        p_ell_o(im, fx, fy, 3.6f * s, 3.6f * s, (i & 1) ? c : shade(c, 0.85f));
        p_ell(im, fx, fy, 1.2f * s, 1.2f * s, 0, 0xFFFFE070u);
    }
}

/* -------------------------------------------------------------------- ski */
static void pine(Img *im, float x, float y, float s, uint32_t g)
{
    p_ell(im, x + 6 * s, y + 1, 26 * s, 4.5f * s, 0, 0x35305078u);
    p_rrect_o(im, x, y - 6 * s, 8 * s, 12 * s, 1 * s, 0xFF6B4423u);
    for (int i = 0; i < 4; i++) {
        float by = y - (8 + (float)i * 20) * s, w = (32 - (float)i * 6.5f) * s, h = 34 * s;
        p_tri_o(im, x - w, by, x + w, by, x, by - h, shade(g, 1.0f - (float)i * 0.04f));
        p_tri(im, x, by - h, x + w, by, x + w * 0.2f, by, 0, shade(g, 0.78f));
        float sw[6] = { x - w * 0.55f, by - h * 0.45f, x + w * 0.55f, by - h * 0.45f, x, by - h };
        p_poly(im, sw, 3, 0, 0xFFF4F8FFu);
        p_ell(im, x - w * 0.3f, by - h * 0.42f, w * 0.28f, 3.2f * s, 0, 0xFFF4F8FFu);
        p_ell(im, x + w * 0.3f, by - h * 0.42f, w * 0.28f, 3.2f * s, 0, 0xFFF4F8FFu);
    }
}

static void snowman(Img *im, float x, float y, float s, uint32_t scarf, uint32_t hat)
{
    p_ell(im, x + 4 * s, y + 1, 26 * s, 4.5f * s, 0, 0x35305078u);
    p_ell_o(im, x, y - 13 * s, 15 * s, 14 * s, 0xFFF6FAFFu);
    p_ell_o(im, x, y - 36 * s, 11.5f * s, 11 * s, 0xFFF6FAFFu);
    p_ell_o(im, x, y - 55 * s, 9 * s, 8.6f * s, 0xFFF6FAFFu);
    p_ell(im, x + 4 * s, y - 14 * s, 8 * s, 10 * s, 0, 0x20507090u);
    for (int i = 0; i < 3; i++) p_ell(im, x, y - (30 + (float)i * 6) * s, 1.5f * s, 1.5f * s, 0, 0xFF2B2030u);
    p_cap_o(im, x - 10 * s, y - 38 * s, x - 24 * s, y - 50 * s, 1.5f * s, 0xFF6B4423u);
    p_cap_o(im, x + 10 * s, y - 38 * s, x + 24 * s, y - 46 * s, 1.5f * s, 0xFF6B4423u);
    p_ell(im, x - 3.2f * s, y - 57 * s, 1.1f * s, 1.2f * s, 0, 0xFF18121Au);
    p_ell(im, x + 3.2f * s, y - 57 * s, 1.1f * s, 1.2f * s, 0, 0xFF18121Au);
    p_tri_o(im, x, y - 55 * s, x + 11 * s, y - 53 * s, x, y - 51.5f * s, 0xFFF2791Fu);
    if (scarf) {
        p_cap_o(im, x + 5 * s, y - 46 * s, x + 7 * s, y - 32 * s, 4.4f * s, scarf);
        p_rrect_o(im, x, y - 47 * s, 21 * s, 5.5f * s, 2.5f * s, scarf);
    }
    if (hat) {
        p_ell_o(im, x, y - 61 * s, 9.8f * s, 6.4f * s, hat);
        p_rrect_o(im, x, y - 60 * s, 15.6f * s, 3.4f * s, 1.5f * s, shade(hat, 0.8f));
    } else {
        p_rrect_o(im, x, y - 66 * s, 11 * s, 10 * s, 1 * s, 0xFF2A2A33u);
        p_ell_o(im, x, y - 61 * s, 14 * s, 2.2f * s, 0xFF2A2A33u);
    }
}

static void igloo(Img *im, float x, float y, float s)
{
    p_ell(im, x + 8 * s, y + 1, 62 * s, 7 * s, 0, 0x35305078u);
    float d[22];
    for (int i = 0; i < 11; i++) { float a = PG_PI + PG_PI * (float)i / 10.0f; d[2 * i] = x + cosf(a) * 52 * s; d[2 * i + 1] = y + 2 * s + sinf(a) * 46 * s; }
    p_poly_o(im, d, 11, 0xFFE9F1FFu);
    for (int r = 0; r < 4; r++) for (int c = 0; c < 6; c++) {
        float gx = x + ((float)c - 2.5f + ((r & 1) ? 0.5f : 0)) * 17 * s, gy = y - 4 * s - (float)r * 10 * s;
        float dx = (gx - x) / (46 * s), dy = (gy - y) / (38 * s);
        if (dx * dx + dy * dy < 0.8f) p_cap(im, gx - 6 * s, gy, gx + 6 * s, gy, 1.1f * s, 0, 0xFF9DB6D8u);
        if (dx * dx + dy * dy < 0.8f) p_cap(im, gx, gy, gx, gy - 10 * s, 1.1f * s, 0, 0xFF9DB6D8u);
    }
    p_ell(im, x + 24 * s, y - 14 * s, 24 * s, 22 * s, 0, 0x2A507090u);
    p_ell(im, x - 20 * s, y - 30 * s, 14 * s, 5 * s, 0, 0xB0FFFFFFu);
    p_rrect_o(im, x + 2 * s, y - 6 * s, 24 * s, 20 * s, 9 * s, 0xFF33406Au);
    p_rect(im, (int)(x - 12 * s), (int)(y + 2 * s), (int)(x + 16 * s), (int)(y + 6 * s), 0x00000000u);
    p_ell_o(im, x + 40 * s, y - 1 * s, 16 * s, 8 * s, 0xFFE9F1FFu);
}

static void sled(Img *im, float x, float y, float s, uint32_t c)
{
    p_ell(im, x, y + 1, 28 * s, 3.5f * s, 0, 0x35305078u);
    p_cap_o(im, x - 24 * s, y - 2 * s, x + 22 * s, y - 2 * s, 2.4f * s, 0xFF8D96A0u);
    p_cap_o(im, x + 22 * s, y - 2 * s, x + 28 * s, y - 8 * s, 2.4f * s, 0xFF8D96A0u);
    p_cap_o(im, x - 14 * s, y - 3 * s, x - 14 * s, y - 9 * s, 2.0f * s, 0xFF55402Eu);
    p_cap_o(im, x + 12 * s, y - 3 * s, x + 12 * s, y - 9 * s, 2.0f * s, 0xFF55402Eu);
    p_rrect_o(im, x, y - 12 * s, 48 * s, 7 * s, 2 * s, c);
    p_cap(im, x - 22 * s, y - 13 * s, x + 22 * s, y - 13 * s, 1.2f * s, 0, shade(c, 1.3f));
    p_cap(im, x + 24 * s, y - 10 * s, x + 36 * s, y - 6 * s, 0.8f * s, 0.8f, p_ol);
}

static void mound(Img *im, float x, float y, float s)
{
    p_ell(im, x, y - 6 * s, 32 * s, 12 * s, 0, 0xFFF6FAFFu);
    p_ell(im, x + 8 * s, y - 3 * s, 26 * s, 8 * s, 0, 0x30507090u);
    p_ell(im, x - 8 * s, y - 10 * s, 14 * s, 4 * s, 0, 0xFFFFFFFFu);
}

static void gate(Img *im, float x, float y, float s, uint32_t c)
{
    for (int k = -1; k <= 1; k += 2) {
        p_ell(im, x + k * 30 * s, y + 1, 6 * s, 1.6f * s, 0, 0x35305078u);
        p_cap_o(im, x + k * 30 * s, y, x + k * 30 * s, y - 56 * s, 3 * s, 0xFFE8EAF0u);
    }
    float fl[8] = { x - 30 * s, y - 56 * s, x + 30 * s, y - 56 * s, x + 30 * s, y - 40 * s, x - 30 * s, y - 40 * s };
    p_poly_o(im, fl, 4, c);
    for (int i = 0; i < 4; i++) p_rect(im, (int)(x - 28 * s + (float)i * 15 * s), (int)(y - 55 * s), (int)(x - 28 * s + (float)i * 15 * s + 7 * s), (int)(y - 41 * s), 0xFFF4F8FFu);
}

static void chalet(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 2, 80 * s, 8 * s, 0, 0x35305078u);
    p_rrect_o(im, x, y - 42 * s, 130 * s, 84 * s, 3 * s, 0xFF9B6234u);
    for (int i = 0; i < 6; i++) p_cap(im, x - 62 * s, y - (8 + (float)i * 13) * s, x + 62 * s, y - (8 + (float)i * 13) * s, 1.0f * s, 0, 0xFF7A4E27u);
    float rf[8] = { x - 76 * s, y - 80 * s, x + 76 * s, y - 80 * s, x + 50 * s, y - 122 * s, x - 50 * s, y - 122 * s };
    p_poly_o(im, rf, 4, 0xFF8A2F2Fu);
    p_ell(im, x, y - 80 * s, 76 * s, 8 * s, 0, 0xFFF6FAFFu);
    p_ell(im, x, y - 120 * s, 50 * s, 6 * s, 0, 0xFFF6FAFFu);
    for (int k = -1; k <= 1; k += 2) {
        p_rrect_o(im, x + k * 36 * s, y - 50 * s, 24 * s, 24 * s, 2 * s, 0xFFFFD36Au);
        p_cap(im, x + k * 36 * s, y - 62 * s, x + k * 36 * s, y - 38 * s, 1.4f * s, 0, 0xFF6B4423u);
        p_cap(im, x + k * 36 * s - 12 * s, y - 50 * s, x + k * 36 * s + 12 * s, y - 50 * s, 1.4f * s, 0, 0xFF6B4423u);
    }
    p_rrect_o(im, x, y - 22 * s, 24 * s, 44 * s, 3 * s, 0xFF55402Eu);
    p_cap_o(im, x + 48 * s, y - 90 * s, x + 48 * s, y - 126 * s, 10 * s, 0xFF8D96A0u);
}

static void penguin(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 9 * s, 2 * s, 0, 0x35305078u);
    p_ell_o(im, x - 3 * s, y - 1.2f * s, 3.4f * s, 1.6f * s, 0xFFF29A2Eu);
    p_ell_o(im, x + 3 * s, y - 1.2f * s, 3.4f * s, 1.6f * s, 0xFFF29A2Eu);
    p_ell_o(im, x, y - 11 * s, 7.4f * s, 10.4f * s, 0xFF2A3350u);
    p_ell(im, x, y - 9.5f * s, 4.8f * s, 7.4f * s, 0, 0xFFF4F6F8u);
    p_cap_o(im, x - 7 * s, y - 14 * s, x - 10 * s, y - 7 * s, 2.4f * s, 0xFF2A3350u);
    p_cap_o(im, x + 7 * s, y - 14 * s, x + 10 * s, y - 7 * s, 2.4f * s, 0xFF2A3350u);
    p_ell(im, x - 2.2f * s, y - 17 * s, 1.0f * s, 1.1f * s, 0, 0xFFFFFFFFu);
    p_ell(im, x + 2.2f * s, y - 17 * s, 1.0f * s, 1.1f * s, 0, 0xFFFFFFFFu);
    p_tri_o(im, x - 2 * s, y - 15 * s, x + 2 * s, y - 15 * s, x, y - 12 * s, 0xFFF29A2Eu);
}

static void skis_x(Img *im, float x, float y, float s, uint32_t c)
{
    p_cap_o(im, x - 14 * s, y - 2 * s, x + 14 * s, y - 14 * s, 2.2f * s, c);
    p_cap_o(im, x + 14 * s, y - 2 * s, x - 14 * s, y - 14 * s, 2.2f * s, shade(c, 0.8f));
}

/* ------------------------------------------------------------------ space */
static void console(Img *im, float x, float y, float s, uint32_t glow)
{
    p_ell(im, x, y + 1, 52 * s, 6 * s, 0, 0x50080818u);
    float body[8] = { x - 46 * s, y, x + 46 * s, y, x + 40 * s, y - 36 * s, x - 40 * s, y - 36 * s };
    p_poly_o(im, body, 4, 0xFF59647Eu);
    p_rect(im, (int)(x - 44 * s), (int)(y - 8 * s), (int)(x + 44 * s), (int)(y - 5 * s), 0x30000000u);
    float scr[8] = { x - 38 * s, y - 48 * s, x + 38 * s, y - 48 * s, x + 40 * s, y - 36 * s, x - 40 * s, y - 36 * s };
    p_poly_o(im, scr, 4, 0xFF39435F);
    p_rrect_o(im, x, y - 60 * s, 84 * s, 40 * s, 4 * s, 0xFF39435Fu);
    p_rrect(im, x, y - 60 * s, 74 * s, 30 * s, 3 * s, 0, shade(glow, 0.32f));
    for (int i = 0; i < 9; i++) {
        float bx = x - 32 * s + (float)i * 8 * s, bh = (6 + (float)((i * 13) % 16)) * s;
        p_rect(im, (int)(bx - 2 * s), (int)(y - 46 * s - bh), (int)(bx + 2 * s), (int)(y - 46 * s), glow);
    }
    p_cap(im, x - 34 * s, y - 52 * s, x + 30 * s, y - 70 * s, 1.0f * s, 0, with_alpha(glow, 160));
    p_ell(im, x, y - 60 * s, 52 * s, 30 * s, 0, with_alpha(glow, 28));
    for (int i = 0; i < 6; i++) p_ell_o(im, x - 28 * s + (float)i * 11 * s, y - 20 * s, 2.6f * s, 2.0f * s, i % 3 == 0 ? 0xFFE8506Au : i % 3 == 1 ? 0xFF7FE08Au : 0xFFFFD36Au);
}

static void xcrate(Img *im, float x, float y, float s, uint32_t c)
{
    p_ell(im, x + 3 * s, y + 1, 26 * s, 4 * s, 0, 0x50080818u);
    p_rrect_o(im, x, y - 14 * s, 36 * s, 28 * s, 2.5f * s, c);
    p_rrect(im, x, y - 14 * s, 28 * s, 20 * s, 1.5f * s, 0, shade(c, 0.82f));
    p_cap(im, x - 14 * s, y - 26 * s, x + 14 * s, y - 2 * s, 1.5f * s, 0, with_alpha(0xFFFFFFFFu, 60));
    p_cap(im, x - 14 * s, y - 2 * s, x + 14 * s, y - 26 * s, 1.5f * s, 0, with_alpha(0xFFFFFFFFu, 60));
    p_ell(im, x - 12 * s, y - 24 * s, 1.6f * s, 1.6f * s, 0, 0xFFD0D8E8u);
    p_ell(im, x + 12 * s, y - 24 * s, 1.6f * s, 1.6f * s, 0, 0xFFD0D8E8u);
}

static void pipe(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 14 * s, 3 * s, 0, 0x50080818u);
    p_cap_o(im, x, y, x, y - 190 * s, 14 * s, 0xFF7C88A6u);
    p_cap(im, x - 3 * s, y - 4 * s, x - 3 * s, y - 186 * s, 3.5f * s, 0, 0x50FFFFFFu);
    for (int i = 0; i < 4; i++) p_rrect_o(im, x, y - (24 + (float)i * 52) * s, 19 * s, 6 * s, 2 * s, 0xFF59647Eu);
    p_ell_o(im, x, y - 100 * s, 5 * s, 5 * s, 0xFF6CE0FFu);
}

static void dome(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 34 * s, 5 * s, 0, 0x50080818u);
    p_rrect_o(im, x, y - 8 * s, 56 * s, 14 * s, 3 * s, 0xFF59647Eu);
    p_cap(im, x - 3 * s, y - 14 * s, x - 5 * s, y - 34 * s, 2.2f * s, 0, 0xFF3A8A4Au);
    p_cap(im, x + 4 * s, y - 14 * s, x + 7 * s, y - 38 * s, 2.2f * s, 0, 0xFF4AAA5Au);
    p_ell_o(im, x - 9 * s, y - 36 * s, 8 * s, 4.5f * s, 0xFF4AAA5Au);
    p_ell_o(im, x + 12 * s, y - 40 * s, 8 * s, 4.5f * s, 0xFF3A8A4Au);
    p_ell_o(im, x + 1 * s, y - 28 * s, 6 * s, 3.5f * s, 0xFFE24A8Au);
    p_ell(im, x, y - 28 * s, 26 * s, 30 * s, 0, 0x2CBFE8FFu);
    pg_img_ring(im, x, y - 28 * s, 26 * s, 1.4f * s, 0xA0D9ECFFu);
    p_ell(im, x - 10 * s, y - 42 * s, 5 * s, 2.4f * s, 0, 0x90FFFFFFu);
}

static void robot(Img *im, float x, float y, float s, uint32_t c, uint32_t eye)
{
    p_ell(im, x, y + 1, 16 * s, 3 * s, 0, 0x50080818u);
    p_ell_o(im, x, y - 5 * s, 9 * s, 5.5f * s, 0xFF39435Fu);
    p_cap_o(im, x, y - 8 * s, x, y - 16 * s, 3 * s, 0xFF8D96A0u);
    p_rrect_o(im, x, y - 26 * s, 20 * s, 18 * s, 5 * s, c);
    p_cap_o(im, x - 12 * s, y - 28 * s, x - 15 * s, y - 18 * s, 2.6f * s, 0xFF8D96A0u);
    p_cap_o(im, x + 12 * s, y - 28 * s, x + 15 * s, y - 20 * s, 2.6f * s, 0xFF8D96A0u);
    p_ell(im, x, y - 25 * s, 4 * s, 4 * s, 0, eye);
    p_ell_o(im, x, y - 42 * s, 12 * s, 10 * s, shade(c, 1.12f));
    p_rrect(im, x, y - 41 * s, 17 * s, 6 * s, 3 * s, 0, 0xFF15182Cu);
    p_ell(im, x - 3.6f * s, y - 41 * s, 1.8f * s, 1.8f * s, 0, eye);
    p_ell(im, x + 3.6f * s, y - 41 * s, 1.8f * s, 1.8f * s, 0, eye);
    p_cap_o(im, x + 4 * s, y - 51 * s, x + 7 * s, y - 60 * s, 1.2f * s, 0xFF8D96A0u);
    p_ell_o(im, x + 7 * s, y - 61 * s, 2.4f * s, 2.4f * s, 0xFFE8506Au);
}

static void pod(Img *im, float x, float y, float s, uint32_t glow)
{
    p_ell(im, x, y + 1, 24 * s, 4 * s, 0, 0x50080818u);
    p_rrect_o(im, x, y - 5 * s, 38 * s, 12 * s, 3 * s, 0xFF59647Eu);
    p_rrect_o(im, x, y - 54 * s, 32 * s, 86 * s, 14 * s, 0xFF39435Fu);
    p_rrect(im, x, y - 56 * s, 22 * s, 70 * s, 10 * s, 0, shade(glow, 0.38f));
    p_ell(im, x, y - 56 * s, 22 * s, 44 * s, 0, with_alpha(glow, 36));
    p_ell(im, x - 5 * s, y - 70 * s, 2.6f * s, 12 * s, 0, 0x60FFFFFFu);
    p_ell_o(im, x, y - 98 * s, 8 * s, 4 * s, 0xFF59647Eu);
    p_ell(im, x, y - 54 * s, 4.5f * s, 4.5f * s, 0, with_alpha(glow, 200));
}

static void rocket(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 36 * s, 5 * s, 0, 0x50080818u);
    p_rrect_o(im, x, y - 6 * s, 56 * s, 10 * s, 3 * s, 0xFF59647Eu);
    for (int k = -1; k <= 1; k += 2) p_tri_o(im, x + k * 10 * s, y - 20 * s, x + k * 26 * s, y - 8 * s, x + k * 10 * s, y - 50 * s, 0xFFE8506Au);
    p_ell_o(im, x, y - 52 * s, 13 * s, 40 * s, 0xFFF0F2F8u);
    p_ell(im, x + 5 * s, y - 48 * s, 5 * s, 34 * s, 0, 0x20507090u);
    p_tri_o(im, x - 10 * s, y - 80 * s, x + 10 * s, y - 80 * s, x, y - 104 * s, 0xFFE8506Au);
    p_ell_o(im, x, y - 62 * s, 6 * s, 6 * s, 0xFF7FCBEFu);
    p_ell_o(im, x, y - 42 * s, 5 * s, 5 * s, 0xFF7FCBEFu);
}

static void alien(Img *im, float x, float y, float s, uint32_t c, int eyes)
{
    p_ell(im, x, y + 1, 9 * s, 2.4f * s, 0, 0x50080818u);
    p_cap_o(im, x - 3 * s, y - 8 * s, x - 3.5f * s, y - 1.5f * s, 3 * s, shade(c, 0.9f));
    p_cap_o(im, x + 3 * s, y - 8 * s, x + 3.5f * s, y - 1.5f * s, 3 * s, shade(c, 0.9f));
    p_ell_o(im, x, y - 17 * s, 8 * s, 10 * s, c);
    p_cap_o(im, x - 7 * s, y - 20 * s, x - 11 * s, y - 14 * s, 2.4f * s, c);
    p_cap_o(im, x + 7 * s, y - 20 * s, x + 11 * s, y - 14 * s, 2.4f * s, c);
    p_cap(im, x - 3 * s, y - 28 * s, x - 6 * s, y - 38 * s, 1.0f * s, 0.9f, p_ol);
    p_cap(im, x - 3 * s, y - 28 * s, x - 6 * s, y - 38 * s, 1.0f * s, 0, c);
    p_cap(im, x + 3 * s, y - 28 * s, x + 6 * s, y - 38 * s, 1.0f * s, 0.9f, p_ol);
    p_cap(im, x + 3 * s, y - 28 * s, x + 6 * s, y - 38 * s, 1.0f * s, 0, c);
    p_ell_o(im, x - 6 * s, y - 39 * s, 2 * s, 2 * s, 0xFFFFE070u);
    p_ell_o(im, x + 6 * s, y - 39 * s, 2 * s, 2 * s, 0xFFFFE070u);
    for (int i = 0; i < eyes; i++) {
        float ex = x + ((float)i - (float)(eyes - 1) * 0.5f) * 5.2f * s;
        p_ell(im, ex, y - 21 * s, 2.4f * s, 3.0f * s, 0, 0xFFFFFFFFu);
        p_ell(im, ex, y - 20.6f * s, 1.1f * s, 1.5f * s, 0, 0xFF18121Au);
    }
    p_cap(im, x - 2.5f * s, y - 13 * s, x + 2.5f * s, y - 13 * s, 1.0f * s, 0, 0xFF2B2030u);
}

static void drone(Img *im, float x, float y, float s)
{
    p_ell(im, x, y + 1, 12 * s, 2 * s, 0, 0x40080818u);
    p_cap(im, x, y - 3 * s, x, y - 30 * s, 1.0f * s, 0, 0x28CFEFFFu);
    p_ell_o(im, x, y - 36 * s, 11 * s, 6 * s, 0xFF8D96A0u);
    p_ell(im, x, y - 36 * s, 5 * s, 3 * s, 0, 0xFF6CE0FFu);
    p_cap_o(im, x - 11 * s, y - 42 * s, x - 17 * s, y - 46 * s, 1.5f * s, 0xFF59647Eu);
    p_cap_o(im, x + 11 * s, y - 42 * s, x + 17 * s, y - 46 * s, 1.5f * s, 0xFF59647Eu);
    p_ell(im, x, y - 30 * s, 12 * s, 6 * s, 0, 0x206CE0FFu);
}

void prop_render(Img *im, const Ent *e)
{
    float x = e->x, y = e->y, s = e->s;
    switch (e->th) {
    case TH_BEACH:
        switch (e->type) {
        case B_PALM: palm(im, x, y, s, (e->c3 & 1) ? 26.0f : -26.0f); break;
        case B_UMB: umbrella(im, x, y, s, e->c1, e->c2); break;
        case B_TOWEL: towel(im, x, y, s, e->c1, e->c2); break;
        case B_CASTLE: castle(im, x, y, s, 0xFFE6BC6Eu); break;
        case B_BALL: beachball(im, x, y, s, e->c1, e->c2); break;
        case B_BOARD: board(im, x, y, s, e->c1, e->c2); break;
        case B_HUT: hut(im, x, y, s); break;
        case B_CHAIR: chair(im, x, y, s, e->c1, e->c2); break;
        case B_CRAB: crab(im, x, y, s); break;
        case B_DOG: dog_draw(im, x, y, s, e->c1, e->c2, (e->c3 & 1) ? 1 : -1); break;
        case B_GULL: gull(im, x, y, s); break;
        case B_CART: cart(im, x, y, s); break;
        } break;
    case TH_MARKET:
        switch (e->type) {
        case M_STALL: stall(im, x, y, s, e->c1, e->c2, e->c3); break;
        case M_CRATE: crate(im, x, y, s, e->c3); break;
        case M_BARREL: barrel(im, x, y, s); break;
        case M_LAMP: lamp(im, x, y, s); break;
        case M_FOUNT: fountain(im, x, y, s); break;
        case M_TREE: tree(im, x, y, s, e->c1); break;
        case M_CARTM: cartm(im, x, y, s, e->c3); break;
        case M_PIGEON: pigeon(im, x, y, s); break;
        case M_CAT: cat(im, x, y, s, e->c1); break;
        case M_SACK: sack(im, x, y, s, e->c1); break;
        case M_FLOWERS: flowers(im, x, y, s, e->c1); break;
        } break;
    case TH_SKI:
        switch (e->type) {
        case S_PINE: pine(im, x, y, s, e->c1); break;
        case S_SNOWMAN: snowman(im, x, y, s, e->c1, e->c2); break;
        case S_IGLOO: igloo(im, x, y, s); break;
        case S_SLED: sled(im, x, y, s, e->c1); break;
        case S_MOUND: mound(im, x, y, s); break;
        case S_GATE: gate(im, x, y, s, e->c1); break;
        case S_CHALET: chalet(im, x, y, s); break;
        case S_PENGUIN: penguin(im, x, y, s); break;
        case S_SKIS: skis_x(im, x, y, s, e->c1); break;
        case S_DOG: dog_draw(im, x, y, s, e->c1, e->c2, (e->c3 & 1) ? 1 : -1); break;
        } break;
    default:
        switch (e->type) {
        case X_CONSOLE: console(im, x, y, s, e->c1); break;
        case X_CRATE: xcrate(im, x, y, s, e->c1); break;
        case X_PIPE: pipe(im, x, y, s); break;
        case X_DOME: dome(im, x, y, s); break;
        case X_ROBOT: robot(im, x, y, s, e->c1, e->c2); break;
        case X_POD: pod(im, x, y, s, e->c1); break;
        case X_ROCKET: rocket(im, x, y, s); break;
        case X_ALIEN: alien(im, x, y, s, e->c1, (int)(e->c3 % 3) + 1); break;
        case X_DRONE: drone(im, x, y, s); break;
        case X_DOG: dog_draw(im, x, y, s, e->c1, e->c2, (e->c3 & 1) ? 1 : -1); break;
        } break;
    }
    (void)fmx;
}

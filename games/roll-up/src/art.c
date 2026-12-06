/* roll-up art: painted texture sheets, ground tiles, the prop mesh builder and the object type table.
 * Everything is procedural. Props are built from primitives into one mesh each (texture = a tile of a sheet),
 * normalised to a bounding radius of 1 and centred on their bounding box, so the world can scale them freely. */
#include "rollup.h"
#include <stdlib.h>
#include <string.h>

TypeInfo g_types[MAX_TYPES];
int      g_ntypes;
PG_Tex   g_sheet[3];
PG_Tex   g_ground[NZONES];
PG_Tex   g_tex_ball, g_tex_junk, g_tex_arrow, g_tex_ring;
PG_Mesh *g_mesh_ball, *g_mesh_ball_lo, *g_mesh_cell, *g_mesh_hill, *g_mesh_torus_ring;
static SDL_Texture *icons[9];

/* ------------------------------------------------------------ painting */
static uint32_t pr_seed = 12345u;
static float prf(void) { pr_seed = pr_seed * 1664525u + 1013904223u; return (float)((pr_seed >> 8) & 0xFFFF) / 65536.0f; }
#define RGB(h) PG_RGB24(h)
static uint32_t shade(uint32_t c, float k) { return pg_argb_scale(c, k); }

static PG_Image *tnew(uint32_t rgb) { return pg_img_new(32, 32, RGB(rgb)); }
static void gloss(PG_Image *im)
{
    pg_img_disc(im, 10, 9, 7, PG_ARGB(64, 255, 255, 255));
    pg_img_disc(im, 9, 8, 3, PG_ARGB(90, 255, 255, 255));
    pg_img_frame(im, 0, 0, 32, 32, 1, PG_ARGB(60, 0, 0, 0));
}
static PG_Image *plastic(uint32_t c)
{
    PG_Image *im = tnew(c);
    pg_img_gradient_v(im, 0, 0, 32, 32, shade(RGB(c), 1.22f), shade(RGB(c), 0.78f));
    pg_img_noise(im, 5, 3);
    gloss(im);
    return im;
}
static void streaks(PG_Image *im, int n, uint32_t col, int vertical)
{
    for (int i = 0; i < n; i++) {
        float p = prf() * 32, a = prf() * 28, l = 6 + prf() * 14;
        if (vertical) pg_img_line(im, p, a, p, a + l, 1.0f, col); else pg_img_line(im, a, p, a + l, p, 1.0f, col);
    }
}

/* ---- sheet 0: toys and small things ---- */
static PG_Image *s0_red(void)    { return plastic(0xE5392F); }
static PG_Image *s0_blue(void)   { return plastic(0x2F6FE0); }
static PG_Image *s0_yellow(void) { return plastic(0xFFC21F); }
static PG_Image *s0_green(void)  { return plastic(0x2FBF5A); }
static PG_Image *s0_orange(void) { return plastic(0xFF8A1F); }
static PG_Image *s0_ceramic(void)
{
    PG_Image *im = plastic(0xF4EFE6);
    for (int i = 0; i < 8; i++) pg_img_disc(im, 2.0f + 4.0f * (float)i, 24.0f + (float)(i & 1) * 3.0f, 1.6f, PG_ARGB(160, 60, 100, 190));
    return im;
}
static PG_Image *s0_gold(void)
{
    PG_Image *im = tnew(0xE9B52A);
    pg_img_gradient_radial(im, 14, 12, 26, RGB(0xFFE680), RGB(0xC98A12));
    pg_img_ring(im, 16, 16, 12, 2.0f, PG_ARGB(200, 160, 100, 10));
    pg_img_star(im, 16, 16, 7, 3, 5, 0.0f, PG_ARGB(190, 170, 110, 10));
    pg_img_noise(im, 6, 5);
    return im;
}
static PG_Image *s0_silver(void)
{
    PG_Image *im = tnew(0xC9D0D8);
    pg_img_gradient_radial(im, 14, 12, 26, RGB(0xFFFFFF), RGB(0x8C97A6));
    pg_img_ring(im, 16, 16, 12, 2.0f, PG_ARGB(180, 90, 100, 120));
    pg_img_noise(im, 6, 6);
    return im;
}
static PG_Image *s0_dice(void)
{
    PG_Image *im = tnew(0xF8F4EC);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xFFFFFF), RGB(0xDAD3C6));
    static const float px[5] = { 8, 24, 16, 8, 24 }, py[5] = { 8, 8, 16, 24, 24 };
    for (int i = 0; i < 5; i++) pg_img_disc(im, px[i], py[i], 3.3f, RGB(0x2A2530));
    pg_img_frame(im, 0, 0, 32, 32, 1, PG_ARGB(70, 0, 0, 0));
    return im;
}
static PG_Image *s0_cookie(void)
{
    PG_Image *im = tnew(0xCE8E4C);
    pg_img_gradient_radial(im, 16, 16, 24, RGB(0xE0A560), RGB(0xB67738));
    for (int i = 0; i < 9; i++) pg_img_disc(im, 3 + prf() * 26, 3 + prf() * 26, 2.0f + prf() * 1.5f, RGB(0x4B2A18));
    pg_img_noise(im, 12, 9);
    return im;
}
static PG_Image *s0_block(void)
{
    PG_Image *im = tnew(0xF0C57C);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xFFD896), RGB(0xE0A95E));
    streaks(im, 6, PG_ARGB(50, 150, 90, 30), 0);
    pg_img_text(im, 8, 5, 3, RGB(0xD8402F), "A");
    pg_img_frame(im, 0, 0, 32, 32, 2, PG_ARGB(90, 120, 70, 20));
    pg_img_noise(im, 5, 4);
    return im;
}
static PG_Image *s0_candy(void)
{
    PG_Image *im = tnew(0xFFFFFF);
    pg_img_stripes(im, 4, 1, RGB(0xFF3B5C), RGB(0xFFFFFF));
    pg_img_gradient_v(im, 0, 0, 32, 10, PG_ARGB(70, 255, 255, 255), PG_ARGB(0, 255, 255, 255));
    return im;
}
static PG_Image *s0_denim(void)
{
    PG_Image *im = tnew(0x3C5FA8);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x4A70BC), RGB(0x30508F));
    streaks(im, 14, PG_ARGB(60, 255, 255, 255), 1);
    pg_img_line(im, 0, 16, 32, 16, 1.0f, PG_ARGB(160, 240, 210, 110));
    pg_img_noise(im, 10, 2);
    return im;
}
static PG_Image *s0_marble(void)
{
    PG_Image *im = tnew(0xB8E6FF);
    pg_img_gradient_radial(im, 16, 16, 24, RGB(0xFFFFFF), RGB(0x6AB6F0));
    for (int i = 0; i < 3; i++) pg_img_ring(im, 16, 16, 5 + 4 * (float)i, 2.5f, PG_ARGB(170, 255, 90 + 60 * (uint32_t)i, 70));
    pg_img_star(im, 16, 16, 6, 2.5f, 4, 0.4f, PG_ARGB(200, 255, 255, 255));
    return im;
}
static PG_Image *s0_pink(void)  { return plastic(0xFF6FA8); }
static PG_Image *s0_black(void)
{
    PG_Image *im = tnew(0x2A2A32);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x3A3A44), RGB(0x1C1C22));
    pg_img_noise(im, 10, 8);
    pg_img_disc(im, 9, 8, 4, PG_ARGB(40, 255, 255, 255));
    return im;
}

/* ---- sheet 1: home and yard ---- */
static PG_Image *s1_weave(void)
{
    PG_Image *im = tnew(0xE4E4E0);
    for (int i = 0; i < 32; i += 3) { pg_img_line(im, (float)i, 0, (float)i, 32, 1.0f, PG_ARGB(50, 90, 90, 100)); pg_img_line(im, 0, (float)i, 32, (float)i, 1.0f, PG_ARGB(50, 255, 255, 255)); }
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(0, 0, 0, 0), PG_ARGB(50, 0, 0, 0));
    pg_img_noise(im, 8, 4);
    return im;
}
static PG_Image *s1_felt(void)
{
    PG_Image *im = tnew(0xB03040);
    pg_img_noise(im, 26, 12);
    pg_img_frame(im, 0, 0, 32, 32, 2, PG_ARGB(70, 255, 220, 150));
    return im;
}
static PG_Image *s1_cardboard(void)
{
    PG_Image *im = tnew(0xC49A5E);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xD2A869), RGB(0xB68A52));
    streaks(im, 8, PG_ARGB(50, 120, 80, 30), 0);
    pg_img_rect(im, 0, 14, 32, 4, PG_ARGB(110, 230, 210, 150));
    pg_img_noise(im, 8, 7);
    return im;
}
static PG_Image *s1_book(void)
{
    PG_Image *im = tnew(0x7A1F2E);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x8E2A3C), RGB(0x641826));
    pg_img_frame(im, 3, 3, 26, 26, 1, RGB(0xE0B84A));
    pg_img_star(im, 16, 16, 6, 2.6f, 5, 0.0f, RGB(0xE0B84A));
    pg_img_noise(im, 6, 11);
    return im;
}
static PG_Image *s1_shade(void)
{
    PG_Image *im = tnew(0xF6E3B0);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xFFF1CA), RGB(0xE8C77E));
    for (int i = 0; i < 32; i += 8) pg_img_line(im, (float)i, 0, (float)i, 32, 1.0f, PG_ARGB(40, 160, 110, 40));
    return im;
}
static PG_Image *s1_wood(void)
{
    PG_Image *im = tnew(0x7A4A28);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x8A5732), RGB(0x6A3E1F));
    streaks(im, 12, PG_ARGB(70, 40, 20, 5), 0);
    pg_img_noise(im, 8, 5);
    return im;
}
static PG_Image *s1_planks(void)
{
    PG_Image *im = tnew(0xD9A45F);
    for (int i = 0; i < 4; i++) pg_img_rect(im, 0, i * 8, 32, 8, shade(RGB(0xD9A45F), 0.92f + 0.08f * (float)(i & 1) + 0.04f * prf()));
    for (int i = 0; i < 4; i++) pg_img_line(im, 0, (float)(i * 8), 32, (float)(i * 8), 1.0f, PG_ARGB(130, 90, 50, 15));
    streaks(im, 8, PG_ARGB(50, 120, 70, 20), 0);
    pg_img_noise(im, 8, 6);
    return im;
}
static PG_Image *s1_metal(void)
{
    PG_Image *im = tnew(0x555B66);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x7C8494), RGB(0x40454F));
    streaks(im, 6, PG_ARGB(60, 255, 255, 255), 0);
    pg_img_noise(im, 7, 9);
    return im;
}
static PG_Image *s1_leaf(void)
{
    PG_Image *im = tnew(0x2E8B3A);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x45A94C), RGB(0x23702E));
    for (int i = 0; i < 26; i++) pg_img_disc(im, prf() * 32, prf() * 32, 2.0f + prf() * 2.0f, prf() < 0.5f ? PG_ARGB(110, 150, 230, 90) : PG_ARGB(110, 10, 70, 30));
    pg_img_disc(im, 8, 8, 1.5f, RGB(0xE84B6A));
    pg_img_disc(im, 22, 20, 1.5f, RGB(0xE84B6A));
    return im;
}
static PG_Image *s1_bark(void)
{
    PG_Image *im = tnew(0x6B4423);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x7A5030), RGB(0x573619));
    streaks(im, 14, PG_ARGB(110, 30, 15, 5), 1);
    streaks(im, 6, PG_ARGB(60, 200, 150, 90), 1);
    pg_img_noise(im, 8, 3);
    return im;
}
static PG_Image *s1_tire(void)
{
    PG_Image *im = tnew(0x222226);
    for (int i = 0; i < 32; i += 4) pg_img_rect(im, i, 0, 2, 32, RGB(0x34343A));
    pg_img_noise(im, 8, 8);
    return im;
}
static PG_Image *s1_trash(void)
{
    PG_Image *im = tnew(0x8A929C);
    for (int i = 0; i < 32; i += 4) { pg_img_rect(im, i, 0, 2, 32, RGB(0xA3ABB5)); pg_img_rect(im, i + 2, 0, 1, 32, RGB(0x6F7782)); }
    pg_img_noise(im, 6, 5);
    return im;
}
static PG_Image *s1_pillow(void)
{
    PG_Image *im = tnew(0xFFF3E0);
    pg_img_stripes(im, 4, 0, RGB(0xFFF3E0), RGB(0xF0759A));
    pg_img_noise(im, 8, 1);
    return im;
}
static PG_Image *s1_beach(void)
{
    static const uint32_t col[6] = { 0xF0463C, 0xFFFFFF, 0x2D7DF0, 0xFFFFFF, 0xFFC928, 0xFFFFFF };
    PG_Image *im = tnew(0xFFFFFF);
    for (int i = 0; i < 6; i++) pg_img_rect(im, i * 32 / 6, 0, 32 / 6 + 1, 32, RGB(col[i]));
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(40, 255, 255, 255), PG_ARGB(50, 0, 0, 40));
    return im;
}
static PG_Image *s1_redpaint(void) { return plastic(0xD8302F); }
static PG_Image *s1_whitepaint(void)
{
    PG_Image *im = plastic(0xF2F2F2);
    pg_img_line(im, 0, 24, 32, 24, 1.0f, PG_ARGB(50, 100, 120, 160));
    return im;
}

/* ---- sheet 2: town and nature ---- */
static PG_Image *s2_brick(void)
{
    PG_Image *im = tnew(0xB8553A);
    for (int j = 0; j < 8; j++)
        for (int i = -1; i < 4; i++) {
            int x = i * 8 + (j & 1) * 4;
            pg_img_rect(im, x + 1, j * 4 + 1, 7, 3, shade(RGB(0xBB5A3C), 0.85f + 0.25f * prf()));
        }
    pg_img_noise(im, 8, 4);
    return im;
}
static PG_Image *house_wall(uint32_t wall, uint32_t shut, uint32_t glass)
{
    PG_Image *im = tnew(wall);
    pg_img_gradient_v(im, 0, 0, 32, 32, shade(RGB(wall), 1.08f), shade(RGB(wall), 0.9f));
    pg_img_rect(im, 7, 5, 18, 20, RGB(0xFFFFFF));
    pg_img_gradient_v(im, 9, 7, 14, 16, shade(RGB(glass), 1.2f), RGB(glass));
    pg_img_rect(im, 15, 7, 2, 16, RGB(0xFFFFFF));
    pg_img_rect(im, 9, 14, 14, 2, RGB(0xFFFFFF));
    pg_img_rect(im, 1, 5, 5, 20, RGB(shut));
    pg_img_rect(im, 26, 5, 5, 20, RGB(shut));
    pg_img_rect(im, 6, 25, 20, 3, RGB(0x7A4A28));
    for (int i = 0; i < 5; i++) pg_img_disc(im, 8.0f + 4.0f * (float)i, 25, 1.5f, i & 1 ? RGB(0xFF6FA8) : RGB(0xFFD23F));
    pg_img_noise(im, 6, 8);
    return im;
}
static PG_Image *s2_wall_cream(void) { return house_wall(0xF2DDB0, 0x2E8B57, 0x8EC8F0); }
static PG_Image *s2_wall_blue(void)  { return house_wall(0x8FB0DC, 0xFFFFFF, 0x4C7BB0); }
static PG_Image *roof(uint32_t c)
{
    PG_Image *im = tnew(c);
    for (int j = 0; j < 8; j++) {
        pg_img_rect(im, 0, j * 4, 32, 3, shade(RGB(c), 0.92f + 0.12f * (float)(j & 1)));
        pg_img_rect(im, 0, j * 4 + 3, 32, 1, shade(RGB(c), 0.6f));
        for (int i = 0; i < 4; i++) pg_img_rect(im, i * 8 + (j & 1) * 4, j * 4, 1, 3, shade(RGB(c), 0.7f));
    }
    pg_img_noise(im, 8, 6);
    return im;
}
static PG_Image *s2_roof_red(void)  { return roof(0xC9553A); }
static PG_Image *s2_roof_blue(void) { return roof(0x4A5F8C); }
static PG_Image *s2_barn(void)
{
    PG_Image *im = tnew(0xB5342A);
    for (int i = 0; i < 32; i += 6) { pg_img_rect(im, i, 0, 5, 32, shade(RGB(0xB5342A), 0.9f + 0.15f * prf())); pg_img_rect(im, i + 5, 0, 1, 32, RGB(0x6E1A14)); }
    pg_img_rect(im, 0, 0, 32, 2, RGB(0xF4F0E4));
    pg_img_rect(im, 0, 30, 32, 2, RGB(0xF4F0E4));
    pg_img_noise(im, 8, 2);
    return im;
}
static PG_Image *s2_glass(void)
{
    PG_Image *im = tnew(0x2A4A6A);
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            pg_img_gradient_v(im, i * 8 + 1, j * 8 + 1, 6, 6, RGB(0xA8D8F8), RGB(0x4A86C0));
            pg_img_line(im, (float)(i * 8 + 1), (float)(j * 8 + 6), (float)(i * 8 + 5), (float)(j * 8 + 2), 1.0f, PG_ARGB(120, 255, 255, 255));
        }
    return im;
}
static PG_Image *s2_concrete(void)
{
    PG_Image *im = tnew(0xB9BCC2);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xCBCED3), RGB(0xA2A6AE));
    pg_img_noise(im, 14, 3);
    pg_img_frame(im, 0, 0, 32, 32, 1, PG_ARGB(50, 0, 0, 0));
    return im;
}
static PG_Image *s2_stone(void)
{
    PG_Image *im = tnew(0x9A9388);
    for (int j = 0; j < 4; j++)
        for (int i = -1; i < 3; i++) pg_img_rect(im, i * 12 + (j & 1) * 6 + 1, j * 8 + 1, 11, 7, shade(RGB(0xA39C90), 0.82f + 0.3f * prf()));
    pg_img_rect(im, 14, 8, 4, 12, RGB(0x2A2A34));
    pg_img_noise(im, 8, 9);
    return im;
}
static PG_Image *s2_pine(void)
{
    PG_Image *im = tnew(0x1E6B3A);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x2A8248), RGB(0x14502A));
    for (int i = 0; i < 20; i++) { float x = prf() * 32, y = prf() * 30; pg_img_line(im, x, y, x + 5, y + 3, 1.5f, prf() < 0.5f ? PG_ARGB(120, 120, 220, 120) : PG_ARGB(120, 5, 40, 20)); }
    return im;
}
static PG_Image *s2_oak(void)
{
    PG_Image *im = tnew(0x4CAF3F);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x78D060), RGB(0x2F8A34));
    for (int i = 0; i < 30; i++) pg_img_disc(im, prf() * 32, prf() * 32, 2.0f + prf() * 2.5f, prf() < 0.5f ? PG_ARGB(130, 190, 250, 110) : PG_ARGB(120, 20, 90, 40));
    return im;
}
static PG_Image *s2_paint(void)
{
    PG_Image *im = tnew(0xF0F0F0);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xFFFFFF), RGB(0xC8C8D0));
    pg_img_disc(im, 10, 8, 7, PG_ARGB(70, 255, 255, 255));
    return im;
}
static PG_Image *s2_vehicle(void)
{
    PG_Image *im = tnew(0xF0F0F0);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xFFFFFF), RGB(0xC8C8D0));
    pg_img_gradient_v(im, 1, 3, 30, 17, RGB(0x4A6A8A), RGB(0x1E2E40));
    pg_img_line(im, 8, 18, 14, 5, 2.0f, PG_ARGB(90, 255, 255, 255));
    for (int i = 0; i < 4; i++) pg_img_rect(im, 1 + i * 8, 3, 1, 17, RGB(0xE8E8E8));
    pg_img_rect(im, 0, 20, 32, 1, PG_ARGB(90, 0, 0, 0));
    return im;
}
static PG_Image *s2_hay(void)
{
    PG_Image *im = tnew(0xE3C25A);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0xF0D474), RGB(0xC4A040));
    streaks(im, 24, PG_ARGB(110, 150, 110, 20), 0);
    streaks(im, 12, PG_ARGB(110, 255, 240, 160), 0);
    return im;
}
static PG_Image *s2_stripes(void)
{
    PG_Image *im = tnew(0xFFFFFF);
    pg_img_rect(im, 0, 0, 32, 16, RGB(0xE23B30));
    pg_img_rect(im, 0, 16, 32, 16, RGB(0xFAFAFA));
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(0, 0, 0, 0), PG_ARGB(36, 0, 0, 40));
    return im;
}
static PG_Image *s2_tank(void)
{
    PG_Image *im = tnew(0x7A93A8);
    pg_img_gradient_v(im, 0, 0, 32, 32, RGB(0x92AABF), RGB(0x607C94));
    for (int j = 0; j < 4; j++) { pg_img_rect(im, 0, j * 8, 32, 1, PG_ARGB(110, 20, 40, 60)); for (int i = 0; i < 8; i++) pg_img_disc(im, 2.0f + 4.0f * (float)i, (float)(j * 8 + 4), 0.9f, PG_ARGB(130, 255, 255, 255)); }
    return im;
}

typedef PG_Image *(*Painter)(void);
static const Painter SHEET0[16] = { s0_red, s0_blue, s0_yellow, s0_green, s0_orange, s0_ceramic, s0_gold, s0_silver, s0_dice, s0_cookie, s0_block, s0_candy, s0_denim, s0_marble, s0_pink, s0_black };
static const Painter SHEET1[16] = { s1_weave, s1_felt, s1_cardboard, s1_book, s1_shade, s1_wood, s1_planks, s1_metal, s1_leaf, s1_bark, s1_tire, s1_trash, s1_pillow, s1_beach, s1_redpaint, s1_whitepaint };
static const Painter SHEET2[16] = { s2_brick, s2_wall_cream, s2_wall_blue, s2_roof_red, s2_roof_blue, s2_barn, s2_glass, s2_concrete, s2_stone, s2_pine, s2_oak, s2_paint, s2_vehicle, s2_hay, s2_stripes, s2_tank };

static PG_Tex paint_sheet(const Painter *p)
{
    PG_Image *sh = pg_img_new(128, 128, 0xFF000000u);
    for (int t = 0; t < 16; t++) {
        PG_Image *tl = p[t]();
        int ox = (t & 3) * 32, oy = (t >> 2) * 32;
        for (int y = 0; y < 32; y++) memcpy(&sh->px[(oy + y) * 128 + ox], &tl->px[y * 32], 32 * 4);
        pg_img_free(tl);
    }
    pg_img_ps1(sh);
    PG_Tex t = pg3d_texture(sh);
    pg_img_free(sh);
    return t;
}

/* ---- ground textures (128x128) ---- */
static PG_Tex ground_tex(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Tex paint_ground(int z)
{
    PG_Image *im = pg_img_new(128, 128, RGB(0x808080));
    if (z == 0) {                               /* wooden tabletop: planks */
        static const uint32_t pc[2] = { 0xC98F52, 0xD79C5E };
        for (int i = 0; i < 2; i++) {
            pg_img_rect(im, i * 64, 0, 64, 128, RGB(pc[i]));
            pg_img_gradient_v(im, i * 64, 0, 64, 128, PG_ARGB(0, 0, 0, 0), PG_ARGB(26, 60, 20, 0));
            pg_img_rect(im, i * 64 + 62, 0, 2, 128, RGB(0x6E4220));
            pg_img_rect(im, i * 64, 0, 2, 128, PG_ARGB(70, 255, 230, 170));
            for (int k = 0; k < 14; k++) { float x = (float)(i * 64) + 5 + prf() * 52, y = prf() * 100; pg_img_line(im, x, y, x + (prf() - 0.5f) * 2, y + 16 + prf() * 24, 1.0f, PG_ARGB(70, 110, 60, 20)); }
        }
        pg_img_disc(im, 40, 50, 4, PG_ARGB(110, 100, 55, 20)); pg_img_ring(im, 40, 50, 6.5f, 1.2f, PG_ARGB(80, 100, 55, 20));
        pg_img_noise(im, 10, 21);
    } else if (z == 1) {                        /* carpet */
        pg_img_checker(im, 16, RGB(0x8C3446), RGB(0x82303F));
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { pg_img_star(im, (float)(i * 32 + 16), (float)(j * 32 + 16), 9, 3.5f, 4, 0.0f, PG_ARGB(90, 240, 200, 120)); pg_img_ring(im, (float)(i * 32 + 16), (float)(j * 32 + 16), 13, 1.5f, PG_ARGB(60, 240, 200, 120)); }
        pg_img_noise(im, 26, 31);
    } else if (z == 2) {                        /* lawn */
        pg_img_gradient_v(im, 0, 0, 128, 128, RGB(0x5DB848), RGB(0x4CA63C));
        for (int i = 0; i < 160; i++) { float x = prf() * 128, y = prf() * 128; pg_img_line(im, x, y, x + (prf() - 0.5f) * 3, y - 4 - prf() * 4, 1.2f, prf() < 0.5f ? PG_ARGB(130, 150, 230, 90) : PG_ARGB(130, 30, 100, 40)); }
        for (int i = 0; i < 6; i++) pg_img_disc(im, prf() * 128, prf() * 128, 1.8f, i & 1 ? RGB(0xFFF4A0) : RGB(0xFFFFFF));
        pg_img_noise(im, 12, 41);
    } else if (z == 3) {                        /* pavement */
        pg_img_rect(im, 0, 0, 128, 128, RGB(0x6A6E78));
        for (int j = 0; j < 4; j++) for (int i = -1; i < 4; i++) pg_img_rect(im, i * 32 + (j & 1) * 16 + 1, j * 32 + 1, 30, 30, shade(RGB(0x9A9EA8), 0.84f + 0.3f * prf()));
        pg_img_rect(im, 0, 62, 128, 4, PG_ARGB(110, 250, 230, 120));
        pg_img_noise(im, 12, 51);
    } else {                                    /* meadow with flowers */
        pg_img_gradient_v(im, 0, 0, 128, 128, RGB(0x86C455), RGB(0x6FB048));
        for (int i = 0; i < 170; i++) { float x = prf() * 128, y = prf() * 128; pg_img_line(im, x, y, x + (prf() - 0.5f) * 3, y - 3 - prf() * 4, 1.2f, prf() < 0.5f ? PG_ARGB(130, 200, 240, 110) : PG_ARGB(130, 40, 110, 40)); }
        static const uint32_t fc[4] = { 0xFFFFFF, 0xFFE15A, 0xFF86B4, 0xB48CFF };
        for (int i = 0; i < 18; i++) pg_img_disc(im, prf() * 128, prf() * 128, 1.7f, RGB(fc[i & 3]));
        pg_img_noise(im, 12, 61);
    }
    return ground_tex(im);
}

static PG_Tex paint_ball(void)
{
    PG_Image *im = pg_img_new(64, 64, RGB(0x19C3B4));
    pg_img_stripes(im, 8, 1, RGB(0x19C3B4), RGB(0x1B5FD0));
    for (int i = 0; i < 9; i++) pg_img_star(im, 4.0f + 7.5f * (float)i, 6.0f + 7.0f * (float)((i * 5) % 8), 4.0f, 1.8f, 5, 0.3f * (float)i, RGB(0xFFD23F));
    pg_img_gradient_v(im, 0, 0, 64, 64, PG_ARGB(30, 255, 255, 255), PG_ARGB(50, 0, 0, 60));
    pg_img_noise(im, 5, 17);
    return ground_tex(im);
}
/* the ball's core once things cover it: a jumble of little toys, so gaps between stuck things read as more stuff */
static PG_Tex paint_junk(void)
{
    PG_Image *im = pg_img_new(64, 64, RGB(0x5C4A5A));
    pg_img_noise(im, 18, 33);
    static const uint32_t c[10] = { 0xE5392F, 0x2F6FE0, 0xFFC21F, 0x2FBF5A, 0xFF8A1F, 0xB04FE0, 0xF4EFE6, 0x20C5C5, 0xFF6FA8, 0x8C5A32 };
    for (int i = 0; i < 150; i++) {                           /* packed tight, each with a shadow and a highlight */
        float x = prf() * 64, y = prf() * 64, r = 2.6f + prf() * 3.2f;
        uint32_t col = RGB(c[(i * 7) % 10]);
        int k = (int)(prf() * 4.0f);
        if (k == 0) { pg_img_disc(im, x + 1.2f, y + 1.2f, r, PG_ARGB(110, 0, 0, 0)); pg_img_disc(im, x, y, r, col); pg_img_disc(im, x - r * 0.35f, y - r * 0.35f, r * 0.35f, PG_ARGB(120, 255, 255, 255)); }
        else if (k == 1) { float an = prf() * 6.283f, l = 5 + prf() * 8; pg_img_line(im, x + 1, y + 1, x + 1 + cosf(an) * l, y + 1 + sinf(an) * l, 3.0f, PG_ARGB(100, 0, 0, 0)); pg_img_line(im, x, y, x + cosf(an) * l, y + sinf(an) * l, 2.6f, col); }
        else if (k == 2) { int w = 4 + (int)(prf() * 6), h = 3 + (int)(prf() * 5); pg_img_rect(im, (int)x + 1, (int)y + 1, w, h, PG_ARGB(110, 0, 0, 0)); pg_img_rect(im, (int)x, (int)y, w, h, col); pg_img_rect(im, (int)x, (int)y, w, 1, PG_ARGB(110, 255, 255, 255)); }
        else pg_img_star(im, x, y, r + 1.2f, r * 0.5f, 5, prf(), col);
    }
    pg_img_gradient_v(im, 0, 0, 64, 64, PG_ARGB(24, 255, 255, 255), PG_ARGB(30, 0, 0, 40));
    return ground_tex(im);
}
static PG_Tex paint_arrow(void)
{
    PG_Image *im = pg_img_new(64, 64, 0x00FFFFFFu);
    pg_img_line(im, 12, 40, 32, 18, 9.0f, 0xFFFFFFFFu);
    pg_img_line(im, 52, 40, 32, 18, 9.0f, 0xFFFFFFFFu);
    pg_img_disc(im, 32, 18, 4.5f, 0xFFFFFFFFu);
    PG_Tex t = pg3d_texture(im); pg_img_free(im); return t;
}
static PG_Tex paint_ring(void)
{
    PG_Image *im = pg_img_new(32, 32, RGB(0xF0C070));
    pg_img_stripes(im, 4, 0, RGB(0xF4CE80), RGB(0xC8884A));
    return ground_tex(im);
}

/* ------------------------------------------------------------ HUD icons */
static SDL_Texture *mkicon(SDL_Renderer *r, PG_Image *im) { SDL_Texture *t = pg_texture_from_image(r, im, true); pg_img_free(im); return t; }
static void icon_paint(SDL_Renderer *r)
{
    PG_Image *im;
    /* 0 toy brick */
    im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 8, 26, 48, 26, RGB(0xE5392F)); pg_img_rect(im, 8, 26, 48, 6, RGB(0xFF7A6A)); pg_img_frame(im, 8, 26, 48, 26, 2, RGB(0x8A1A14));
    for (int i = 0; i < 3; i++) { pg_img_rect(im, 14 + i * 14, 17, 10, 9, RGB(0xFF5A48)); pg_img_frame(im, 14 + i * 14, 17, 10, 9, 1, RGB(0x8A1A14)); }
    icons[0] = mkicon(r, im);
    /* 1 rubber duck */
    im = pg_img_new(64, 64, 0);
    pg_img_disc(im, 28, 40, 18, RGB(0xFFC21F)); pg_img_disc(im, 40, 20, 11, RGB(0xFFC21F));
    pg_img_disc(im, 54, 25, 5, RGB(0xFF7A1F)); pg_img_disc(im, 43, 17, 2.2f, RGB(0x2A2530)); pg_img_disc(im, 22, 36, 8, RGB(0xFFDE6A));
    icons[1] = mkicon(r, im);
    /* 2 sneaker */
    im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 6, 44, 52, 8, RGB(0xF4F4F4)); pg_img_disc(im, 46, 38, 12, RGB(0x2F6FE0)); pg_img_rect(im, 10, 22, 22, 24, RGB(0x2F6FE0));
    pg_img_rect(im, 10, 22, 22, 5, RGB(0x7AA6FF)); pg_img_line(im, 30, 34, 40, 30, 2, RGB(0xFFFFFF)); pg_img_line(im, 28, 40, 38, 36, 2, RGB(0xFFFFFF));
    icons[2] = mkicon(r, im);
    /* 3 bicycle */
    im = pg_img_new(64, 64, 0);
    pg_img_ring(im, 16, 42, 12, 4, RGB(0x333340)); pg_img_ring(im, 48, 42, 12, 4, RGB(0x333340));
    pg_img_line(im, 16, 42, 28, 24, 3, RGB(0xE5392F)); pg_img_line(im, 28, 24, 42, 42, 3, RGB(0xE5392F)); pg_img_line(im, 16, 42, 42, 42, 3, RGB(0xE5392F));
    pg_img_line(im, 42, 42, 44, 20, 3, RGB(0xE5392F)); pg_img_line(im, 38, 18, 52, 18, 3, RGB(0x555B66)); pg_img_line(im, 22, 22, 32, 22, 4, RGB(0x333340));
    icons[3] = mkicon(r, im);
    /* 4 sofa */
    im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 10, 18, 44, 20, RGB(0x1F9C9C)); pg_img_rect(im, 4, 30, 12, 20, RGB(0x187A7A)); pg_img_rect(im, 48, 30, 12, 20, RGB(0x187A7A));
    pg_img_rect(im, 14, 34, 36, 14, RGB(0x2CBDBD)); pg_img_rect(im, 10, 50, 4, 6, RGB(0x6A3E1F)); pg_img_rect(im, 50, 50, 4, 6, RGB(0x6A3E1F));
    icons[4] = mkicon(r, im);
    /* 5 tree */
    im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 28, 36, 8, 22, RGB(0x6B4423));
    pg_img_disc(im, 32, 22, 16, RGB(0x3FA33B)); pg_img_disc(im, 20, 30, 11, RGB(0x4CB846)); pg_img_disc(im, 44, 30, 11, RGB(0x37922F)); pg_img_disc(im, 28, 16, 6, RGB(0x78D060));
    icons[5] = mkicon(r, im);
    /* 6 house */
    im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 12, 28, 40, 26, RGB(0xF2DDB0)); pg_img_star(im, 32, 22, 26, 13, 3, -PG_PI / 2, RGB(0xC9553A));
    pg_img_rect(im, 28, 38, 9, 16, RGB(0x7A4A28)); pg_img_rect(im, 17, 33, 8, 8, RGB(0x8EC8F0)); pg_img_rect(im, 41, 33, 8, 8, RGB(0x8EC8F0)); pg_img_rect(im, 42, 12, 6, 12, RGB(0xB8553A));
    icons[6] = mkicon(r, im);
    /* 7 tower */
    im = pg_img_new(64, 64, 0);
    pg_img_rect(im, 20, 22, 24, 36, RGB(0x9A9388)); pg_img_rect(im, 16, 18, 32, 6, RGB(0xAAA396)); pg_img_star(im, 32, 8, 20, 10, 3, -PG_PI / 2, RGB(0xC9553A));
    pg_img_rect(im, 29, 30, 6, 10, RGB(0x2A2A34)); pg_img_rect(im, 28, 46, 8, 12, RGB(0x6A4A2A));
    icons[7] = mkicon(r, im);
    /* 8 restart: circular arrow */
    im = pg_img_new(64, 64, 0);
    for (int i = 0; i < 24; i++) {
        float a0 = -2.2f + 0.2f * (float)i, a1 = a0 + 0.22f;
        pg_img_line(im, 32 + 18 * cosf(a0), 32 + 18 * sinf(a0), 32 + 18 * cosf(a1), 32 + 18 * sinf(a1), 6.0f, RGB(0xFFFFFF));
    }
    pg_img_star(im, 32 + 18 * cosf(2.7f), 32 + 18 * sinf(2.7f), 11, 5.5f, 3, 2.7f + 1.57f, RGB(0xFFFFFF));
    icons[8] = mkicon(r, im);
}
SDL_Texture *art_icon(int i) { return icons[i < 0 ? 0 : i > 8 ? 8 : i]; }

/* ------------------------------------------------------------ mesh builder */
static PG_Mesh *P_SPH_MINI, *P_SPH_LO, *P_SPH_HI, *P_CYL8, *P_CYL12, *P_CONE8, *P_CONE12, *P_TORUS, *P_BEVEL, *P_BOX;
/* two sets of primitives: full detail, and a coarse set for the simplified ("mid") version of every object */
typedef struct { PG_Mesh *sph_mini, *sph_lo, *sph_hi, *cyl8, *cyl12, *cone8, *cone12, *torus; int tcyl_sub; } Prims;
static Prims prim_full, prim_mid;
static int tcyl_sub = 2;
static void use_prims(const Prims *p)
{
    P_SPH_MINI = p->sph_mini; P_SPH_LO = p->sph_lo; P_SPH_HI = p->sph_hi; P_CYL8 = p->cyl8; P_CYL12 = p->cyl12;
    P_CONE8 = p->cone8; P_CONE12 = p->cone12; P_TORUS = p->torus; tcyl_sub = p->tcyl_sub;
}
static Prims prims_make(int sm, int sl, int sh, int c8, int c12, int ts, int tr, int sub)
{
    return (Prims){ pg_mesh_sphere(1, sm, sm * 2 / 3 + 1), pg_mesh_sphere(1, sl, sl * 2 / 3 + 1), pg_mesh_sphere(1, sh, sh * 2 / 3 + 1),
                    pg_mesh_cylinder(1, 1, c8), pg_mesh_cylinder(1, 1, c12), pg_mesh_cone(1, 1, c8), pg_mesh_cone(1, 1, c12),
                    pg_mesh_torus(1, .2f, ts, tr), sub };
}
static void prims_free(Prims *p)
{
    PG_Mesh *m[] = { p->sph_mini, p->sph_lo, p->sph_hi, p->cyl8, p->cyl12, p->cone8, p->cone12, p->torus };
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) pg_mesh_free(m[i]);
    memset(p, 0, sizeof *p);
}

#define BV_MAX 16000
#define BI_MAX 60000
static PG_Vertex bvs[BV_MAX];
static uint16_t  bis[BI_MAX];
static int bnv, bni;
static float b_lodvol; static int b_lodtile; static PG_Color b_lodtint;

static void b_begin(void) { bnv = bni = 0; b_lodvol = -1; b_lodtile = 0; b_lodtint = pg_rgb(255, 255, 255); }
static void tuv(int tile, float u, float v, float *ou, float *ov)
{
    *ou = ((float)(tile & 3) + 0.04f + u * 0.92f) * 0.25f;
    *ov = ((float)(tile >> 2) + 0.04f + v * 0.92f) * 0.25f;
}
static void need(int nv, int ni) { if (bnv + nv > BV_MAX || bni + ni > BI_MAX) pg_fatal("roll-up: prop mesh too large"); }
static void lodnote(float vol, int tile, PG_Color tint) { if (vol > b_lodvol) { b_lodvol = vol; b_lodtile = tile; b_lodtint = tint; } }

typedef struct { float m[9]; } M3;     /* row-major */
static M3 m3_euler(float rx, float ry, float rz)
{
    float cx = cosf(rx), sx = sinf(rx), cy = cosf(ry), sy = sinf(ry), cz = cosf(rz), sz = sinf(rz);
    /* R = Ry * Rx * Rz (rotation about z first) */
    float rzm[9] = { cz, -sz, 0, sz, cz, 0, 0, 0, 1 };
    float rxm[9] = { 1, 0, 0, 0, cx, -sx, 0, sx, cx };
    float rym[9] = { cy, 0, sy, 0, 1, 0, -sy, 0, cy };
    float t[9], o[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { t[i * 3 + j] = 0; for (int k = 0; k < 3; k++) t[i * 3 + j] += rxm[i * 3 + k] * rzm[k * 3 + j]; }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { o[i * 3 + j] = 0; for (int k = 0; k < 3; k++) o[i * 3 + j] += rym[i * 3 + k] * t[k * 3 + j]; }
    M3 r; memcpy(r.m, o, sizeof o); return r;
}

static void b_prim(const PG_Mesh *p, float cx, float cy, float cz, float sx, float sy, float sz, float rx, float ry, float rz, int tile, PG_Color tint)
{
    need(p->nv, p->ni);
    M3 R = m3_euler(rx, ry, rz);
    int base = bnv;
    for (int i = 0; i < p->nv; i++) {
        const PG_Vertex *s = &p->v[i];
        float x = s->x * sx, y = s->y * sy, z = s->z * sz;
        PG_Vertex *o = &bvs[bnv++];
        o->x = R.m[0] * x + R.m[1] * y + R.m[2] * z + cx;
        o->y = R.m[3] * x + R.m[4] * y + R.m[5] * z + cy;
        o->z = R.m[6] * x + R.m[7] * y + R.m[8] * z + cz;
        float nx = s->nx / (sx == 0 ? 1 : sx), ny = s->ny / (sy == 0 ? 1 : sy), nz = s->nz / (sz == 0 ? 1 : sz);
        float wx = R.m[0] * nx + R.m[1] * ny + R.m[2] * nz, wy = R.m[3] * nx + R.m[4] * ny + R.m[5] * nz, wz = R.m[6] * nx + R.m[7] * ny + R.m[8] * nz;
        float l = sqrtf(wx * wx + wy * wy + wz * wz); if (l < 1e-8f) l = 1;
        o->nx = wx / l; o->ny = wy / l; o->nz = wz / l;
        tuv(tile, s->u, s->v, &o->u, &o->v);
        o->c = tint;
    }
    for (int i = 0; i < p->ni; i++) bis[bni++] = (uint16_t)(base + p->idx[i]);
    lodnote(fabsf(sx * sy * sz), tile, tint);
}

static void b_quad(PG_V3 p0, PG_V3 p1, PG_V3 p2, PG_V3 p3, PG_V3 n, int tile, PG_Color tint, float u0, float v0, float u1, float v1)
{
    need(4, 6);
    PG_V3 pp[4] = { p0, p1, p2, p3 };
    float uu[4] = { u0, u1, u1, u0 }, vv[4] = { v1, v1, v0, v0 };
    int base = bnv;
    for (int i = 0; i < 4; i++) {
        PG_Vertex *o = &bvs[bnv++];
        o->x = pp[i].x; o->y = pp[i].y; o->z = pp[i].z; o->nx = n.x; o->ny = n.y; o->nz = n.z;
        tuv(tile, uu[i], vv[i], &o->u, &o->v); o->c = tint;
    }
    PG_V3 g = pg_v3_cross(pg_v3_sub(p1, p0), pg_v3_sub(p2, p0));
    if (pg_v3_dot(g, n) >= 0) { uint16_t t[6] = { 0, 1, 2, 0, 2, 3 }; for (int i = 0; i < 6; i++) bis[bni++] = (uint16_t)(base + t[i]); }
    else { uint16_t t[6] = { 0, 2, 1, 0, 3, 2 }; for (int i = 0; i < 6; i++) bis[bni++] = (uint16_t)(base + t[i]); }
}

static int reps(float len, float unit) { int n = (int)floorf(len / unit + 0.5f); return n < 1 ? 1 : n > 8 ? 8 : n; }

/* a box whose side walls repeat the tile every `unit` (windows!), flat top; bottom omitted */
static void b_tbox(float cx, float cy, float cz, float hx, float hy, float hz, int tside, int ttop, float unit, PG_Color tint)
{
    struct { PG_V3 o, du, dv, n; float w, h; int tile; } f[5] = {
        { pg_v3(-hx, -hy, hz),  pg_v3(1, 0, 0),  pg_v3(0, 1, 0),  pg_v3(0, 0, 1),  2 * hx, 2 * hy, tside },
        { pg_v3(hx, -hy, -hz),  pg_v3(-1, 0, 0), pg_v3(0, 1, 0),  pg_v3(0, 0, -1), 2 * hx, 2 * hy, tside },
        { pg_v3(hx, -hy, hz),   pg_v3(0, 0, -1), pg_v3(0, 1, 0),  pg_v3(1, 0, 0),  2 * hz, 2 * hy, tside },
        { pg_v3(-hx, -hy, -hz), pg_v3(0, 0, 1),  pg_v3(0, 1, 0),  pg_v3(-1, 0, 0), 2 * hz, 2 * hy, tside },
        { pg_v3(-hx, hy, hz),   pg_v3(1, 0, 0),  pg_v3(0, 0, -1), pg_v3(0, 1, 0),  2 * hx, 2 * hz, ttop } };
    for (int k = 0; k < 5; k++) {
        int nu = reps(f[k].w, unit), nv = k == 4 ? 1 : reps(f[k].h, unit);
        if (k == 4) nu = 1;
        for (int j = 0; j < nv; j++)
            for (int i = 0; i < nu; i++) {
                float a0 = (float)i / (float)nu, a1 = (float)(i + 1) / (float)nu, c0 = (float)j / (float)nv, c1 = (float)(j + 1) / (float)nv;
                PG_V3 o = pg_v3_add(pg_v3(cx, cy, cz), f[k].o);
                PG_V3 p0 = pg_v3_add(o, pg_v3_add(pg_v3_scale(f[k].du, a0 * f[k].w), pg_v3_scale(f[k].dv, c0 * f[k].h)));
                PG_V3 p1 = pg_v3_add(o, pg_v3_add(pg_v3_scale(f[k].du, a1 * f[k].w), pg_v3_scale(f[k].dv, c0 * f[k].h)));
                PG_V3 p2 = pg_v3_add(o, pg_v3_add(pg_v3_scale(f[k].du, a1 * f[k].w), pg_v3_scale(f[k].dv, c1 * f[k].h)));
                PG_V3 p3 = pg_v3_add(o, pg_v3_add(pg_v3_scale(f[k].du, a0 * f[k].w), pg_v3_scale(f[k].dv, c1 * f[k].h)));
                b_quad(p0, p1, p2, p3, f[k].n, f[k].tile, tint, 0, 0, 1, 1);
            }
    }
    lodnote(8 * hx * hy * hz, tside, tint);
}

/* tapered tiled cylinder (axis y): bottom radius r0, top radius r1, tile repeated every `unit` going up and once per segment
 * around. Each tile column is split into tcyl_sub facets, so the shape is rounder while the texture layout stays the same. */
static void b_tcyl(float cx, float cy, float cz, float r0, float r1, float hh, int segs, int tile, float unit, PG_Color tint, int capped)
{
    int nv = reps(2 * hh, unit);
    float slope = (r0 - r1) / (2 * hh);
    for (int i = 0; i < segs * tcyl_sub; i++) {
        float a0 = PG_TAU * (float)i / (float)(segs * tcyl_sub), a1 = PG_TAU * (float)(i + 1) / (float)(segs * tcyl_sub);
        float u0 = (float)(i % tcyl_sub) / (float)tcyl_sub, u1 = (float)(i % tcyl_sub + 1) / (float)tcyl_sub;
        for (int j = 0; j < nv; j++) {
            float t0 = (float)j / (float)nv, t1 = (float)(j + 1) / (float)nv;
            float ra = r0 + (r1 - r0) * t0, rb = r0 + (r1 - r0) * t1, ya = cy - hh + 2 * hh * t0, yb = cy - hh + 2 * hh * t1;
            need(4, 6);
            PG_V3 pp[4] = { pg_v3(cx + ra * cosf(a0), ya, cz + ra * sinf(a0)), pg_v3(cx + ra * cosf(a1), ya, cz + ra * sinf(a1)),
                            pg_v3(cx + rb * cosf(a1), yb, cz + rb * sinf(a1)), pg_v3(cx + rb * cosf(a0), yb, cz + rb * sinf(a0)) };
            float aa[4] = { a0, a1, a1, a0 }, uu[4] = { u0, u1, u1, u0 }, vv[4] = { 1, 1, 0, 0 };
            int base = bnv;
            for (int k = 0; k < 4; k++) {
                PG_Vertex *o = &bvs[bnv++];
                PG_V3 n = pg_v3_norm(pg_v3(cosf(aa[k]), slope, sinf(aa[k])));
                o->x = pp[k].x; o->y = pp[k].y; o->z = pp[k].z; o->nx = n.x; o->ny = n.y; o->nz = n.z;
                tuv(tile, uu[k], vv[k], &o->u, &o->v); o->c = tint;
            }
            PG_V3 g = pg_v3_cross(pg_v3_sub(pp[1], pp[0]), pg_v3_sub(pp[2], pp[0]));
            PG_V3 on = pg_v3(cosf((a0 + a1) * 0.5f), 0, sinf((a0 + a1) * 0.5f));
            if (pg_v3_dot(g, on) >= 0) { uint16_t t[6] = { 0, 1, 2, 0, 2, 3 }; for (int q = 0; q < 6; q++) bis[bni++] = (uint16_t)(base + t[q]); }
            else { uint16_t t[6] = { 0, 2, 1, 0, 3, 2 }; for (int q = 0; q < 6; q++) bis[bni++] = (uint16_t)(base + t[q]); }
        }
        if (capped) {
            need(3, 3);
            int base = bnv;
            float rc = r1;
            PG_V3 cc = pg_v3(cx, cy + hh, cz), q0 = pg_v3(cx + rc * cosf(a0), cy + hh, cz + rc * sinf(a0)), q1 = pg_v3(cx + rc * cosf(a1), cy + hh, cz + rc * sinf(a1));
            PG_V3 pp[3] = { cc, q0, q1 };
            float uu[3] = { 0.5f, 0.5f + 0.5f * cosf(a0), 0.5f + 0.5f * cosf(a1) }, vv[3] = { 0.5f, 0.5f + 0.5f * sinf(a0), 0.5f + 0.5f * sinf(a1) };
            for (int k = 0; k < 3; k++) {
                PG_Vertex *o = &bvs[bnv++];
                o->x = pp[k].x; o->y = pp[k].y; o->z = pp[k].z; o->nx = 0; o->ny = 1; o->nz = 0;
                tuv(tile, uu[k], vv[k], &o->u, &o->v); o->c = tint;
            }
            PG_V3 g = pg_v3_cross(pg_v3_sub(q0, cc), pg_v3_sub(q1, cc));
            if (g.y >= 0) { bis[bni++] = (uint16_t)base; bis[bni++] = (uint16_t)(base + 1); bis[bni++] = (uint16_t)(base + 2); }
            else { bis[bni++] = (uint16_t)base; bis[bni++] = (uint16_t)(base + 2); bis[bni++] = (uint16_t)(base + 1); }
        }
    }
    lodnote(r0 * r0 * 2 * hh * 3.0f, tile, tint);
}

/* roof prism: ridge along z. cross-section triangle (-hx,-hy)(hx,-hy)(0,hy); slopes tiled by `unit` */
static void b_prism(float cx, float cy, float cz, float hx, float hy, float hz, int tile, float unit, PG_Color tint)
{
    float sl = sqrtf(hx * hx + 4 * hy * hy);
    int nu = reps(2 * hz, unit), nv = reps(sl, unit);
    for (int side = -1; side <= 1; side += 2) {
        PG_V3 n = pg_v3_norm(pg_v3(side * 2 * hy, hx, 0));
        for (int j = 0; j < nv; j++)
            for (int i = 0; i < nu; i++) {
                float a0 = (float)i / (float)nu, a1 = (float)(i + 1) / (float)nu, c0 = (float)j / (float)nv, c1 = (float)(j + 1) / (float)nv;
                PG_V3 eave = pg_v3(cx + side * hx, cy - hy, cz), apex = pg_v3(cx, cy + hy, cz);
                PG_V3 e0 = pg_v3_lerp(eave, apex, c0), e1 = pg_v3_lerp(eave, apex, c1);
                PG_V3 p0 = pg_v3_add(e0, pg_v3(0, 0, -hz + 2 * hz * a0)), p1 = pg_v3_add(e0, pg_v3(0, 0, -hz + 2 * hz * a1));
                PG_V3 p2 = pg_v3_add(e1, pg_v3(0, 0, -hz + 2 * hz * a1)), p3 = pg_v3_add(e1, pg_v3(0, 0, -hz + 2 * hz * a0));
                b_quad(p0, p1, p2, p3, n, tile, tint, 0, 0, 1, 1);
            }
    }
    for (int e = -1; e <= 1; e += 2) {                /* gable triangles */
        need(3, 3);
        int base = bnv;
        PG_V3 pp[3] = { pg_v3(cx - hx, cy - hy, cz + e * hz), pg_v3(cx + hx, cy - hy, cz + e * hz), pg_v3(cx, cy + hy, cz + e * hz) };
        float uu[3] = { 0, 1, 0.5f }, vv[3] = { 1, 1, 0 };
        for (int k = 0; k < 3; k++) {
            PG_Vertex *o = &bvs[bnv++];
            o->x = pp[k].x; o->y = pp[k].y; o->z = pp[k].z; o->nx = 0; o->ny = 0; o->nz = (float)e;
            tuv(tile, uu[k], vv[k], &o->u, &o->v); o->c = pg_color_lerp(tint, pg_rgb(150, 150, 150), 0.0f);
        }
        if (e > 0) { bis[bni++] = (uint16_t)base; bis[bni++] = (uint16_t)(base + 1); bis[bni++] = (uint16_t)(base + 2); }
        else { bis[bni++] = (uint16_t)base; bis[bni++] = (uint16_t)(base + 2); bis[bni++] = (uint16_t)(base + 1); }
    }
    lodnote(4 * hx * hy * hz, tile, tint);
}

/* a rod between two points */
static void b_tube(const PG_Mesh *prim, float x0, float y0, float z0, float x1, float y1, float z1, float r, int tile, PG_Color tint)
{
    float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0, L = sqrtf(dx * dx + dy * dy + dz * dz);
    if (L < 1e-5f) return;
    float th = acosf(dy / L), ph = atan2f(dx, dz);
    b_prim(prim, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f, r, L * 0.5f, r, th, ph, 0, tile, tint);
}

static PG_Color W = { 255, 255, 255, 255 };
static const uint32_t PAL[8] = { 0xE5392F, 0x2F6FE0, 0xFFC21F, 0x2FBF5A, 0xFF8A1F, 0xB04FE0, 0xFF6FA8, 0x20C5C5 };
static PG_Color pal(int i) { return pg_hex(PAL[i & 7]); }

/* ---- builders. `v` is the variant index. Coordinates are free-form; the mesh is normalised afterwards. ---- */
#define SPH_M P_SPH_MINI
static void bd_crumb(int v)  { (void)v; b_prim(P_BEVEL, 0, 0, 0, .5f, .32f, .42f, 0, .6f, 0, 9, W); }
static void bd_bead(int v)   { b_prim(SPH_M, 0, 0, 0, 1, 1, 1, 0, 0, 0, v == 0 ? 0 : v == 1 ? 1 : 4, W); }
static void bd_button(int v) { int t = v == 0 ? 14 : v == 1 ? 0 : 1; b_prim(P_CYL8, 0, 0, 0, 1, .2f, 1, 0, 0, 0, t, W); b_prim(P_TORUS, 0, .15f, 0, .78f, .6f, .78f, 0, 0, 0, t, pg_rgb(220, 220, 220)); }
static void bd_coin(int v)   { b_prim(P_CYL12, 0, 0, 0, 1, .13f, 1, 0, 0, 0, v == 2 ? 7 : 6, W); }
static void bd_candy(int v)  { (void)v; b_prim(SPH_M, 0, 0, 0, 1, .75f, .75f, 0, 0, 0, 11, W); b_prim(P_CONE8, 1.35f, 0, 0, .7f, .55f, .7f, 0, 0, -1.5708f, 4, W); b_prim(P_CONE8, -1.35f, 0, 0, .7f, .55f, .7f, 0, 0, 1.5708f, 4, W); }
static void bd_marble(int v) { b_prim(P_SPH_LO, 0, 0, 0, 1, 1, 1, 0, 0, 0, 13, pal(v * 2 + 1)); }
static void bd_pencil(int v) { (void)v; b_prim(P_CYL8, 0, 0, 0, .28f, 1.6f, .28f, 0, 0, 1.5708f, 2, W); b_prim(P_CONE8, 2.05f, 0, 0, .28f, .45f, .28f, 0, 0, -1.5708f, 10, W);
    b_prim(P_CONE8, 2.5f, 0, 0, .1f, .12f, .1f, 0, 0, -1.5708f, 15, W); b_prim(P_CYL8, -1.85f, 0, 0, .3f, .25f, .3f, 0, 0, 1.5708f, 14, W); b_prim(P_CYL8, -1.6f, 0, 0, .31f, .08f, .31f, 0, 0, 1.5708f, 7, W); }
static void studs(int nx, int nz, float sx, float sz, float y, int tile, float r)
{
    for (int i = 0; i < nx; i++) for (int j = 0; j < nz; j++)
        b_prim(P_CYL8, ((float)i - (float)(nx - 1) * 0.5f) * sx, y, ((float)j - (float)(nz - 1) * 0.5f) * sz, r, .14f, r, 0, 0, 0, tile, W);
}
static void bd_brick_s(int v)  { b_prim(P_BEVEL, 0, 0, 0, 1, .55f, .6f, 0, 0, 0, v, W); studs(2, 1, .9f, .5f, .62f, v, .27f); }
static void bd_dice(int v)     { b_prim(P_BEVEL, 0, 0, 0, 1, 1, 1, 0, 0, 0, 8, v == 0 ? W : v == 1 ? pg_rgb(255, 170, 170) : pg_rgb(170, 200, 255)); }
static void bd_brick_b(int v)  { b_prim(P_BEVEL, 0, 0, 0, 1.6f, .55f, .8f, 0, 0, 0, v == 0 ? 1 : v == 1 ? 3 : 4, W); studs(4, 2, .7f, .8f * 0.9f, .62f, v == 0 ? 1 : v == 1 ? 3 : 4, .26f); }
static void bd_cookie(int v)   { (void)v; b_prim(P_CYL12, 0, 0, 0, 1, .22f, 1, 0, 0, 0, 9, W); }
static void bd_mug(int v)      { int t = v == 0 ? 0 : v == 1 ? 5 : 1; b_prim(P_CYL12, 0, 0, 0, .8f, .9f, .8f, 0, 0, 0, t, W); b_prim(P_TORUS, .9f, 0, 0, .5f, .5f, .5f, 1.5708f, 0, 0, t, W); b_prim(P_CYL12, 0, .86f, 0, .68f, .06f, .68f, 0, 0, 0, 9, pg_rgb(110, 70, 40)); }
static void bd_duck(int v)
{
    int t = v == 1 ? 4 : 2;
    b_prim(P_SPH_LO, 0, 0, 0, 1.05f, .8f, 1.3f, 0, 0, 0, t, W); b_prim(P_SPH_LO, 0, 1.0f, .85f, .62f, .62f, .62f, 0, 0, 0, t, W);
    b_prim(P_CONE8, 0, .95f, 1.55f, .3f, .32f, .3f, 1.5708f, 0, 0, 4, W); b_prim(P_CONE8, 0, .55f, -1.3f, .35f, .45f, .35f, -1.5708f, 0, 0, t, W);
    b_prim(SPH_M, .3f, 1.2f, 1.35f, .1f, .1f, .1f, 0, 0, 0, 15, W); b_prim(SPH_M, -.3f, 1.2f, 1.35f, .1f, .1f, .1f, 0, 0, 0, 15, W);
}
static void bd_block(int v)    { b_prim(P_BEVEL, 0, 0, 0, 1, 1, 1, 0, .4f * (float)v, 0, 10, v == 0 ? W : v == 1 ? pg_rgb(190, 215, 255) : pg_rgb(200, 255, 200)); }
static void bd_apple(int v)    { int t = v == 0 ? 0 : v == 1 ? 3 : 2; b_prim(P_SPH_LO, 0, 0, 0, 1, .92f, 1, 0, 0, 0, t, W); b_prim(P_CYL8, 0, 1.0f, 0, .07f, .3f, .07f, 0, 0, 0, 10, pg_rgb(160, 110, 60));
    b_prim(P_SPH_MINI, .35f, 1.15f, 0, .35f, .12f, .2f, 0, 0, .5f, 3, W); }
static void bd_cat(int v)
{
    int t = v == 0 ? 4 : v == 1 ? 5 : 15;
    b_prim(P_SPH_LO, 0, 0, 0, .9f, 1.0f, .8f, 0, 0, 0, t, W); b_prim(P_SPH_LO, 0, 1.25f, .25f, .65f, .6f, .6f, 0, 0, 0, t, W);
    b_prim(P_CONE8, .38f, 1.85f, .2f, .22f, .32f, .12f, 0, 0, -.25f, t, W); b_prim(P_CONE8, -.38f, 1.85f, .2f, .22f, .32f, .12f, 0, 0, .25f, t, W);
    b_prim(SPH_M, -.9f, -.3f, -.7f, .22f, .22f, .22f, 0, 0, 0, t, W); b_prim(SPH_M, -.95f, .2f, -.95f, .2f, .2f, .2f, 0, 0, 0, t, W); b_prim(SPH_M, -.8f, .65f, -1.0f, .2f, .2f, .2f, 0, 0, 0, t, W);
    b_prim(SPH_M, .25f, 1.35f, .8f, .1f, .1f, .1f, 0, 0, 0, 2, W); b_prim(SPH_M, -.25f, 1.35f, .8f, .1f, .1f, .1f, 0, 0, 0, 2, W); b_prim(SPH_M, 0, 1.2f, .85f, .08f, .07f, .08f, 0, 0, 0, 14, W);
}
static void bd_sneaker(int v)
{
    int t = v == 0 ? 1 : v == 1 ? 0 : 3;
    b_prim(P_BEVEL, 0, 0, 0, 1.9f, .22f, .85f, 0, 0, 0, 5, W); b_prim(P_SPH_LO, .9f, .45f, 0, .95f, .55f, .8f, 0, 0, 0, t, W);
    b_prim(P_BEVEL, -.55f, .55f, 0, 1.0f, .55f, .78f, 0, 0, 0, t, W); b_prim(P_BEVEL, -1.2f, 1.0f, 0, .4f, .3f, .7f, 0, 0, 0, t, pg_rgb(230, 230, 230));
    b_prim(P_BEVEL, .2f, .98f, 0, .55f, .05f, .26f, 0, 0, 0, 5, W);
}
static void bd_book(int v)     { b_prim(P_BEVEL, 0, 0, 0, 1.5f, .34f, 1.1f, 0, 0, 0, 3, v == 0 ? W : v == 1 ? pg_rgb(150, 190, 255) : pg_rgb(160, 255, 170)); b_prim(P_BOX, .12f, 0, 0, 1.42f, .26f, 1.0f, 0, 0, 0, 15, W); }
static void bd_toycar(int v)
{
    int t = v == 0 ? 0 : v == 1 ? 2 : 3;
    b_prim(P_BEVEL, 0, 0, 0, 1.7f, .5f, .9f, 0, 0, 0, t, W); b_prim(P_BEVEL, -.2f, .85f, 0, .9f, .4f, .75f, 0, 0, 0, 15, W);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) { b_prim(P_CYL8, 1.0f * (float)i, -.3f, .95f * (float)j, .48f, .2f, .48f, 1.5708f, 0, 0, 15, W); b_prim(P_CYL8, 1.0f * (float)i, -.3f, 1.12f * (float)j, .25f, .05f, .25f, 1.5708f, 0, 0, 7, W); }
}
static void bd_beachball(int v) { b_prim(P_SPH_HI, 0, 0, 0, 1, 1, 1, 0, 0, 0, 13, v == 0 ? W : pg_rgb(255, 200, 150)); }
static void bd_box(int v)       { b_prim(P_BEVEL, 0, 0, 0, 1.3f, 1, 1.1f, 0, 0, 0, 2, v == 0 ? W : pg_rgb(240, 225, 190)); b_prim(P_BOX, 0, 1.02f, 0, .2f, .02f, 1.12f, 0, 0, 0, 2, pg_rgb(255, 245, 200)); }
static void bd_lamp(int v)
{
    b_prim(P_CYL12, 0, 0, 0, .9f, .12f, .9f, 0, 0, 0, 15, W); b_prim(P_CYL8, 0, 1.5f, 0, .1f, 1.4f, .1f, 0, 0, 0, 7, W);
    b_tcyl(0, 3.1f, 0, 1.2f, .8f, .6f, 12, 4, 2, v == 0 ? W : pg_rgb(255, 190, 200), 1);
}
static void bd_chair(int v)
{
    PG_Color c = v == 0 ? W : pg_rgb(220, 190, 160);
    b_tbox(0, 1.1f, 0, 1, .13f, 1, 5, 5, 1.2f, c);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) b_tbox(.85f * (float)i, .5f, .85f * (float)j, .1f, .5f, .1f, 5, 5, 1.2f, c);
    b_tbox(0, 2.0f, -.9f, 1, .75f, .1f, 5, 5, 1.2f, c);
    b_tbox(0, 1.2f, -.9f, .9f, .08f, .08f, 5, 5, 1.2f, c);
}
static void bd_cushion(int v)  { b_prim(P_BEVEL, 0, 0, 0, 1.3f, .5f, 1.3f, 0, 0, 0, 12, pal(v * 3 + 1)); }

static void bd_bike(int v)
{
    PG_Color fr = v == 0 ? W : pg_rgb(150, 190, 255);
    b_prim(P_TORUS, -1.5f, 1, 0, 1, 1, 1, 1.5708f, 0, 0, 10, W); b_prim(P_TORUS, 1.5f, 1, 0, 1, 1, 1, 1.5708f, 0, 0, 10, W);
    b_tube(P_CYL8, -1.5f, 1, 0, -.1f, 1, 0, .07f, 14, fr); b_tube(P_CYL8, -1.5f, 1, 0, -.55f, 2.4f, 0, .07f, 14, fr); b_tube(P_CYL8, -.1f, 1, 0, -.55f, 2.4f, 0, .07f, 14, fr);
    b_tube(P_CYL8, -.1f, 1, 0, .85f, 2.25f, 0, .08f, 14, fr); b_tube(P_CYL8, -.55f, 2.4f, 0, .85f, 2.25f, 0, .07f, 14, fr); b_tube(P_CYL8, .85f, 2.25f, 0, 1.5f, 1, 0, .07f, 7, W);
    b_tube(P_CYL8, .85f, 2.25f, 0, .8f, 2.65f, 0, .07f, 7, W); b_tube(P_CYL8, .8f, 2.65f, -.6f, .8f, 2.65f, .6f, .07f, 7, W);
    b_prim(P_BEVEL, -.6f, 2.5f, 0, .5f, .1f, .25f, 0, 0, 0, 10, W); b_prim(P_CYL8, -.1f, .65f, .35f, .08f, .3f, .08f, 0, 0, 0, 7, W);
}
static void bd_trash(int v)    { b_prim(P_CYL12, 0, 0, 0, 1, 1.6f, 1, 0, 0, 0, 11, v == 0 ? W : pg_rgb(150, 220, 170)); b_prim(P_CYL12, 0, 1.7f, 0, 1.1f, .14f, 1.1f, 0, 0, 0, 7, W); b_prim(P_TORUS, 0, 1.95f, 0, .35f, .35f, .35f, 0, 0, 0, 7, W); }
static void bd_barrel(int v)   { (void)v; b_prim(P_CYL12, 0, 0, 0, 1, 1.2f, 1, 0, 0, 0, 6, W); b_prim(P_TORUS, 0, .7f, 0, 1.0f, 1.2f, 1.0f, 0, 0, 0, 7, W); b_prim(P_TORUS, 0, -.7f, 0, 1.0f, 1.2f, 1.0f, 0, 0, 0, 7, W); }
static void bd_bush(int v)
{
    PG_Color c = v == 0 ? W : v == 1 ? pg_rgb(200, 255, 180) : pg_rgb(180, 230, 200);
    b_prim(P_SPH_HI, 0, .9f, 0, 1.2f, 1.0f, 1.2f, 0, 0, 0, 8, c); b_prim(P_SPH_LO, .9f, .6f, .3f, .9f, .75f, .9f, 0, 0, 0, 8, c);
    b_prim(P_SPH_LO, -.8f, .65f, -.3f, .95f, .8f, .95f, 0, 0, 0, 8, c); b_prim(P_SPH_LO, .1f, 1.5f, -.4f, .8f, .7f, .8f, 0, 0, 0, 8, c);
}
static void bd_picnic(int v)
{
    PG_Color c = v == 0 ? W : pg_rgb(255, 200, 160);
    b_tbox(0, 1.35f, 0, 2.2f, .12f, 1.0f, 6, 6, 1.5f, c);
    for (int s = -1; s <= 1; s += 2) { b_tbox(0, .8f, 1.45f * (float)s, 2.2f, .09f, .35f, 6, 6, 1.5f, c); }
    for (int i = -1; i <= 1; i += 2) b_tbox(1.7f * (float)i, .65f, 0, .12f, .7f, 1.75f, 6, 6, 1.5f, c);
}
static void bd_sofa(int v)
{
    PG_Color c = pal(v * 2 + 7);
    b_prim(P_BEVEL, 0, 0, 0, 2.3f, .5f, 1.05f, 0, 0, 0, 0, c); b_prim(P_BEVEL, -1.05f, .78f, .15f, 1.0f, .28f, .85f, 0, 0, 0, 0, pg_color_lerp(c, W, .25f)); b_prim(P_BEVEL, 1.05f, .78f, .15f, 1.0f, .28f, .85f, 0, 0, 0, 0, pg_color_lerp(c, W, .25f));
    b_prim(P_BEVEL, 0, 1.25f, -.85f, 2.3f, .75f, .3f, 0, 0, 0, 0, c); b_prim(P_BEVEL, -2.15f, .85f, 0, .3f, .6f, 1.05f, 0, 0, 0, 0, c); b_prim(P_BEVEL, 2.15f, .85f, 0, .3f, .6f, 1.05f, 0, 0, 0, 0, c);
}
static void bd_gnome(int v)
{
    b_prim(P_CYL12, 0, 0, 0, .7f, .9f, .7f, 0, 0, 0, v == 0 ? 1 : 3, W); b_prim(P_CYL12, 0, .1f, 0, .72f, .09f, .72f, 0, 0, 0, 15, W);
    b_prim(P_SPH_LO, 0, .75f, .5f, .62f, .85f, .5f, 0, 0, 0, 5, W); b_prim(P_SPH_LO, 0, 1.5f, .1f, .55f, .5f, .55f, 0, 0, 0, 14, W);
    b_prim(P_CONE12, 0, 2.7f, 0, .85f, 1.3f, .85f, 0, 0, 0, v == 0 ? 0 : 4, W);
}
static void bd_birdhouse(int v)
{
    (void)v;
    b_prim(P_CYL8, 0, 0, 0, .13f, 1.6f, .13f, 0, 0, 0, 5, W); b_tbox(0, 2.4f, 0, .8f, .7f, .8f, 6, 6, 1.4f, W);
    b_prism(0, 3.5f, 0, 1.05f, .45f, 1.0f, 14, 1.5f, W); b_prim(P_CYL8, 0, 2.5f, .8f, .22f, .05f, .22f, 1.5708f, 0, 0, 7, pg_rgb(60, 60, 70));
}
static void bd_doghouse(int v)
{
    b_tbox(0, 0, 0, 1.6f, 1.1f, 1.4f, 6, 6, 1.6f, W); b_tbox(0, -.45f, 1.4f, .5f, .65f, .05f, 5, 5, 1.6f, pg_rgb(60, 40, 30));
    b_prism(0, 2.0f, 0, 1.95f, .9f, 1.7f, v == 0 ? 14 : 7, 1.6f, W);
}
static void bd_pool(int v)
{
    b_prim(P_CYL12, 0, 0, 0, 2.2f, .45f, 2.2f, 0, 0, 0, v == 0 ? 1 : 3, W); b_prim(P_TORUS, 0, .45f, 0, 2.2f, 2.2f, 2.2f, 0, 0, 0, v == 0 ? 4 : 0, W);
    b_prim(P_SPH_LO, 0.5f, .55f, .3f, .55f, .4f, .75f, 0, 0, 0, 2, W);
}
static void bd_scooter(int v)
{
    b_tbox(0, .45f, 0, 1.3f, .1f, .3f, 5, 5, 2, v == 0 ? W : pg_rgb(150, 200, 255));
    for (int i = -1; i <= 1; i += 2) b_prim(P_CYL8, 1.2f * (float)i, .4f, 0, .4f, .12f, .4f, 1.5708f, 0, 0, 10, W);
    b_tube(P_CYL8, 1.15f, .45f, 0, 1.05f, 2.6f, 0, .09f, 7, W); b_tube(P_CYL8, 1.05f, 2.6f, -.6f, 1.05f, 2.6f, .6f, .08f, 7, W);
}

static void car_body(PG_Color c, float len, float hgt)
{
    b_prim(P_BEVEL, 0, .9f, 0, len, .55f, 1.05f, 0, 0, 0, 11, c);
    b_prim(P_BEVEL, -len * .12f, .9f + .55f + hgt * .5f, 0, len * .5f, hgt * .5f, .95f, 0, 0, 0, 12, c);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) b_prim(P_CYL12, len * .58f * (float)i, .5f, 1.05f * (float)j, .5f, .22f, .5f, 1.5708f, 0, 0, 10, W);
    for (int j = -1; j <= 1; j += 2) b_prim(SPH_M, len, 1.0f, .6f * (float)j, .15f, .15f, .15f, 0, 0, 0, 13, W);
}
static void bd_car(int v)   { car_body(pal(v == 0 ? 0 : v == 1 ? 1 : 3), 2.4f, .9f); }
static void bd_van(int v)
{
    PG_Color c = pal(v == 0 ? 2 : v == 1 ? 7 : 6);
    b_prim(P_BEVEL, 0, 1.45f, 0, 2.6f, 1.0f, 1.1f, 0, 0, 0, 11, c); b_tbox(0.3f, 1.55f, 0, 2.0f, .6f, 1.12f, 12, 11, 2.4f, c);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) b_prim(P_CYL12, 1.6f * (float)i, .5f, 1.1f * (float)j, .55f, .24f, .55f, 1.5708f, 0, 0, 10, W);
}
static void bd_bus(int v)
{
    PG_Color c = pal(v == 0 ? 2 : v == 1 ? 4 : 1);
    b_tbox(0, 1.7f, 0, 4.6f, 1.1f, 1.1f, 12, 11, 2.0f, c);
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) b_prim(P_CYL12, 3.0f * (float)i, .55f, 1.0f * (float)j, .62f, .26f, .62f, 1.5708f, 0, 0, 10, W);
}
static void bd_oak(int v)
{
    PG_Color f = v == 0 ? W : v == 1 ? pg_rgb(215, 255, 170) : pg_rgb(255, 190, 110);
    b_prim(P_CYL8, 0, 0, 0, .45f, 1.5f, .45f, 0, 0, 0, 9, W);
    b_prim(P_SPH_HI, 0, 2.8f, 0, 1.9f, 1.7f, 1.9f, 0, 0, 0, 10, f); b_prim(P_SPH_LO, 1.3f, 2.2f, .5f, 1.4f, 1.2f, 1.4f, 0, 0, 0, 10, f);
    b_prim(P_SPH_LO, -1.2f, 2.4f, -.4f, 1.5f, 1.3f, 1.5f, 0, 0, 0, 10, f); b_prim(P_SPH_LO, .2f, 3.9f, .2f, 1.3f, 1.1f, 1.3f, 0, 0, 0, 10, f);
}
static void bd_pine(int v)
{
    PG_Color f = v == 0 ? W : pg_rgb(190, 255, 215);
    b_prim(P_CYL8, 0, 0, 0, .35f, 1.0f, .35f, 0, 0, 0, 9, pg_rgb(150, 100, 60));
    b_prim(P_CONE12, 0, 1.8f, 0, 1.8f, 1.0f, 1.8f, 0, 0, 0, 9, f); b_prim(P_CONE12, 0, 3.2f, 0, 1.4f, .95f, 1.4f, 0, 0, 0, 9, f); b_prim(P_CONE12, 0, 4.5f, 0, 1.0f, .9f, 1.0f, 0, 0, 0, 9, f);
}
static void bd_shed(int v)
{
    (void)v;
    b_tbox(0, 0, 0, 1.7f, 1.1f, 1.3f, 6, 6, 1.4f, W); b_prism(0, 1.8f, 0, 2.0f, .7f, 1.55f, 4, 1.5f, W); b_tbox(0, -.3f, 1.3f, .45f, .8f, .04f, 5, 5, 1.4f, W);
}
static void bd_lamppost(int v)
{
    (void)v;
    b_prim(P_CYL8, 0, 0, 0, .1f, 4.5f, .1f, 0, 0, 0, 7, W); b_prim(P_CYL8, 0, -4.1f, 0, .32f, .4f, .32f, 0, 0, 0, 7, W);
    b_tube(P_CYL8, 0, 4.5f, 0, .9f, 4.8f, 0, .08f, 7, W); b_prim(P_SPH_LO, .95f, 4.55f, 0, .45f, .35f, .45f, 0, 0, 0, 2, W);
}
static void bd_haystack(int v)  { (void)v; b_prim(P_SPH_HI, 0, 0, 0, 2.3f, 1.9f, 2.3f, 0, 0, 0, 13, W); b_prim(P_CYL12, 0, -1.2f, 0, 2.2f, .6f, 2.2f, 0, 0, 0, 13, pg_rgb(230, 210, 170)); }
static void bd_bigoak(int v)
{
    PG_Color f = v == 0 ? W : pg_rgb(255, 200, 120);
    b_prim(P_CYL8, 0, 0, 0, .7f, 2.2f, .7f, 0, 0, 0, 9, W);
    b_prim(P_SPH_HI, 0, 4.2f, 0, 2.8f, 2.4f, 2.8f, 0, 0, 0, 10, f); b_prim(P_SPH_LO, 2.1f, 3.2f, .8f, 2.0f, 1.7f, 2.0f, 0, 0, 0, 10, f);
    b_prim(P_SPH_LO, -2.0f, 3.5f, -.6f, 2.1f, 1.8f, 2.1f, 0, 0, 0, 10, f); b_prim(P_SPH_LO, .3f, 5.9f, .3f, 1.9f, 1.5f, 1.9f, 0, 0, 0, 10, f);
    b_prim(P_SPH_LO, .4f, 3.5f, -2.0f, 1.8f, 1.5f, 1.8f, 0, 0, 0, 10, f);
}
static void bd_tent(int v)
{
    PG_Color c = v == 0 ? W : pg_rgb(160, 200, 255);
    b_tcyl(0, 0, 0, 2.2f, 2.2f, 1.0f, 12, 11, 2.0f, c, 0); b_prim(P_CONE12, 0, 2.4f, 0, 2.5f, 1.4f, 2.5f, 0, 0, 0, 11, c);
    b_tube(P_CYL8, 0, 3.7f, 0, 0, 4.7f, 0, .06f, 7, W); b_prim(P_SPH_MINI, 0, 4.9f, 0, .25f, .25f, .25f, 0, 0, 0, 6, W);
}
static void bd_fountain(int v)
{
    (void)v;
    b_prim(P_CYL12, 0, 0, 0, 3.0f, .5f, 3.0f, 0, 0, 0, 7, W); b_prim(P_CYL12, 0, .52f, 0, 2.7f, .06f, 2.7f, 0, 0, 0, 15, pg_rgb(170, 220, 255));
    b_prim(P_CYL8, 0, 1.4f, 0, .35f, 1.0f, .35f, 0, 0, 0, 7, W); b_prim(P_CYL12, 0, 2.5f, 0, 1.1f, .2f, 1.1f, 0, 0, 0, 7, W); b_prim(P_SPH_LO, 0, 3.0f, 0, .5f, .7f, .5f, 0, 0, 0, 15, pg_rgb(200, 235, 255));
}
static void house_core(int v, float hx, float hy, float hz, float roofh)
{
    int wt = v == 1 ? 2 : 1, rt = v == 2 ? 4 : 3;
    b_tbox(0, 0, 0, hx, hy, hz, wt, wt, 2.2f, W);
    b_prism(0, hy + roofh, 0, hx + .45f, roofh, hz + .4f, rt, 2.0f, W);
    b_tbox(hx * .5f, hy + roofh * 1.6f, -hz * .35f, .4f, .8f, .4f, 0, 0, 1.2f, W);
    b_tbox(0, -hy * .45f, hz + .01f, .5f, hy * .55f, .04f, 5, 5, 1.6f, W);
}
static void bd_cottage(int v) { house_core(v, 3.0f, 1.5f, 2.4f, 1.3f); }
static void bd_tallhouse(int v) { house_core(v, 2.6f, 2.6f, 2.2f, 1.5f); }
static void bd_barn(int v)
{
    (void)v;
    b_tbox(0, 0, 0, 3.2f, 2.0f, 4.4f, 5, 5, 2.4f, W); b_prism(0, 3.6f, 0, 3.7f, 1.6f, 4.7f, 4, 2.4f, W); b_tbox(0, -.5f, 4.41f, 1.1f, 1.5f, .05f, 7, 7, 2.4f, pg_rgb(245, 240, 230));
}
static void bd_tower(int v)
{
    (void)v;
    b_tcyl(0, 0, 0, 1.8f, 1.8f, 3.0f, 12, 8, 2.0f, W, 0); b_tcyl(0, 3.35f, 0, 2.3f, 2.3f, .35f, 12, 8, 2.0f, W, 1);
    b_prim(P_CONE12, 0, 5.5f, 0, 2.4f, 1.8f, 2.4f, 0, 0, 0, 3, W); b_tube(P_CYL8, 0, 7.2f, 0, 0, 8.3f, 0, .06f, 7, W); b_prim(P_BOX, .4f, 8.0f, 0, .4f, .25f, .03f, 0, 0, 0, 0, W);
}
static void bd_office(int v)
{
    PG_Color c = v == 0 ? W : v == 1 ? pg_rgb(255, 215, 190) : pg_rgb(200, 255, 230);
    b_tbox(0, 0, 0, 2.1f, 5.2f, 2.1f, 6, 7, 1.4f, c); b_tbox(0, 5.5f, 0, 1.6f, .3f, 1.6f, 7, 7, 1.4f, W); b_tube(P_CYL8, 0, 5.8f, 0, 0, 8.0f, 0, .1f, 15, W);
}
static void bd_watertower(int v)
{
    (void)v;
    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) b_tube(P_CYL8, 1.8f * (float)i, -3, 1.8f * (float)j, 1.3f * (float)i, 1.2f, 1.3f * (float)j, .16f, 7, W);
    b_tcyl(0, 2.8f, 0, 1.9f, 1.9f, 1.6f, 12, 15, 2.2f, W, 0); b_prim(P_CONE12, 0, 5.2f, 0, 2.0f, .8f, 2.0f, 0, 0, 0, 7, W);
}
static void bd_lighthouse(int v)
{
    (void)v;
    b_tcyl(0, 0, 0, 2.2f, 1.5f, 4.5f, 12, 14, 3.0f, W, 0); b_prim(P_CYL12, 0, 4.7f, 0, 2.0f, .25f, 2.0f, 0, 0, 0, 7, W);
    b_tcyl(0, 5.8f, 0, 1.0f, 1.0f, .8f, 10, 6, 1.6f, W, 0); b_prim(P_CONE12, 0, 7.3f, 0, 1.3f, .8f, 1.3f, 0, 0, 0, 3, W);
}
static void bd_windmill(int v)
{
    (void)v;
    b_tcyl(0, 0, 0, 2.6f, 1.6f, 3.0f, 10, 7, 3.0f, pg_rgb(255, 240, 215), 0); b_prim(P_CONE12, 0, 4.1f, 0, 1.9f, 1.2f, 1.9f, 0, 0, 0, 3, W);
    for (int k = 0; k < 4; k++) { float a = .6f + 1.5708f * (float)k; b_prim(P_BOX, -sinf(a) * 2.0f, 2.8f + cosf(a) * 2.0f, 2.1f, .45f, 1.9f, .06f, 0, 0, a, 7, pg_rgb(255, 245, 225)); }
    b_prim(SPH_M, 0, 2.8f, 2.0f, .35f, .35f, .35f, 0, 0, 0, 5, W);
}
/* ---- animals (sheet 1: tinted white paint, black from the tyre tile). They face +z. ---- */
#define T_WHITE 15
#define T_BLACK 10
static PG_Color tintk(PG_Color c, float k) { return pg_rgb((uint8_t)fminf(255.0f, (float)c.r * k), (uint8_t)fminf(255.0f, (float)c.g * k), (uint8_t)fminf(255.0f, (float)c.b * k)); }
static void bd_mouse(int v)
{
    PG_Color c = v == 0 ? pg_rgb(176, 176, 188) : pg_rgb(186, 146, 112), pk = pg_rgb(255, 168, 186);
    b_prim(P_SPH_LO, 0, 0, 0, .75f, .6f, 1.1f, 0, 0, 0, T_WHITE, c); b_prim(P_SPH_LO, 0, .25f, 1.0f, .45f, .42f, .55f, 0, 0, 0, T_WHITE, c);
    b_prim(P_CYL8, .32f, .72f, .9f, .26f, .04f, .26f, 1.5708f, 0, 0, T_WHITE, pk); b_prim(P_CYL8, -.32f, .72f, .9f, .26f, .04f, .26f, 1.5708f, 0, 0, T_WHITE, pk);
    b_prim(SPH_M, 0, .25f, 1.56f, .1f, .1f, .1f, 0, 0, 0, T_WHITE, pk);
    b_prim(SPH_M, .18f, .42f, 1.4f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W); b_prim(SPH_M, -.18f, .42f, 1.4f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W);
    b_tube(P_CYL8, 0, -.1f, -1.0f, 0, .25f, -2.0f, .05f, T_WHITE, pk);
    for (int i = 0; i < 4; i++) b_prim(SPH_M, (i & 1) ? .4f : -.4f, -.5f, (i & 2) ? .5f : -.5f, .15f, .1f, .18f, 0, 0, 0, T_WHITE, pk);
}
static void bd_chick(int v)
{
    PG_Color c = v == 0 ? pg_rgb(255, 214, 64) : pg_rgb(255, 236, 190), o = pg_rgb(255, 140, 40);
    b_prim(P_SPH_LO, 0, 0, 0, .8f, .75f, .9f, 0, 0, 0, T_WHITE, c); b_prim(P_SPH_LO, 0, .85f, .35f, .5f, .5f, .5f, 0, 0, 0, T_WHITE, c);
    b_prim(P_CONE8, 0, .82f, .92f, .14f, .24f, .14f, 1.5708f, 0, 0, T_WHITE, o);
    b_prim(SPH_M, .2f, 1.0f, .76f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W); b_prim(SPH_M, -.2f, 1.0f, .76f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W);
    b_prim(SPH_M, .74f, .05f, -.05f, .2f, .4f, .55f, 0, 0, 0, T_WHITE, tintk(c, .88f)); b_prim(SPH_M, -.74f, .05f, -.05f, .2f, .4f, .55f, 0, 0, 0, T_WHITE, tintk(c, .88f));
    b_prim(P_CONE8, .25f, -.82f, .15f, .12f, .14f, .2f, 3.1416f, 0, 0, T_WHITE, o); b_prim(P_CONE8, -.25f, -.82f, .15f, .12f, .14f, .2f, 3.1416f, 0, 0, T_WHITE, o);
}
static void bd_puppy(int v)
{
    PG_Color c = v == 0 ? pg_rgb(196, 134, 80) : v == 1 ? pg_rgb(244, 222, 180) : pg_rgb(150, 150, 162);
    PG_Color d = tintk(c, .7f), l = tintk(c, 1.25f);
    b_prim(P_SPH_LO, 0, 0, 0, .65f, .55f, 1.05f, 0, 0, 0, T_WHITE, c); b_prim(P_SPH_LO, 0, .65f, 1.05f, .5f, .48f, .5f, 0, 0, 0, T_WHITE, c);
    b_prim(P_SPH_LO, 0, .5f, 1.5f, .26f, .2f, .26f, 0, 0, 0, T_WHITE, l); b_prim(SPH_M, 0, .6f, 1.76f, .09f, .08f, .08f, 0, 0, 0, T_BLACK, W);
    b_prim(SPH_M, .2f, .82f, 1.46f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W); b_prim(SPH_M, -.2f, .82f, 1.46f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W);
    b_prim(SPH_M, .47f, .55f, 1.0f, .12f, .36f, .22f, 0, 0, .3f, T_WHITE, d); b_prim(SPH_M, -.47f, .55f, 1.0f, .12f, .36f, .22f, 0, 0, -.3f, T_WHITE, d);
    for (int i = 0; i < 4; i++) b_prim(P_CYL8, (i & 1) ? .35f : -.35f, -.62f, (i & 2) ? .6f : -.6f, .15f, .3f, .15f, 0, 0, 0, T_WHITE, c);
    b_tube(P_CYL8, 0, .25f, -1.0f, 0, .78f, -1.35f, .08f, T_WHITE, c);
}
static void bd_sheep(int v)
{
    PG_Color w = v == 0 ? pg_rgb(246, 246, 240) : pg_rgb(236, 224, 204), k = pg_rgb(64, 60, 70);
    b_prim(P_SPH_LO, 0, 0, 0, .9f, .75f, 1.15f, 0, 0, 0, T_WHITE, w);
    b_prim(SPH_M, .5f, .38f, .4f, .45f, .42f, .45f, 0, 0, 0, T_WHITE, w); b_prim(SPH_M, -.5f, .38f, -.35f, .45f, .42f, .45f, 0, 0, 0, T_WHITE, w);
    b_prim(SPH_M, 0, .55f, -.7f, .45f, .4f, .45f, 0, 0, 0, T_WHITE, tintk(w, .96f));
    b_prim(P_SPH_LO, 0, .28f, 1.15f, .34f, .38f, .45f, 0, 0, 0, T_WHITE, k);
    b_prim(SPH_M, .38f, .45f, 1.05f, .2f, .08f, .12f, 0, 0, 0, T_WHITE, k); b_prim(SPH_M, -.38f, .45f, 1.05f, .2f, .08f, .12f, 0, 0, 0, T_WHITE, k);
    b_prim(SPH_M, .17f, .42f, 1.5f, .07f, .07f, .07f, 0, 0, 0, T_WHITE, W); b_prim(SPH_M, -.17f, .42f, 1.5f, .07f, .07f, .07f, 0, 0, 0, T_WHITE, W);
    for (int i = 0; i < 4; i++) b_prim(P_CYL8, (i & 1) ? .45f : -.45f, -.85f, (i & 2) ? .55f : -.55f, .12f, .35f, .12f, 0, 0, 0, T_WHITE, k);
}
static void bd_cow(int v)
{
    PG_Color c = v == 0 ? pg_rgb(250, 250, 246) : pg_rgb(176, 112, 70), sp = v == 0 ? pg_rgb(255, 255, 255) : pg_rgb(250, 248, 240);
    int st = v == 0 ? T_BLACK : T_WHITE;
    b_prim(P_BEVEL, 0, 0, 0, .75f, .6f, 1.3f, 0, 0, 0, T_WHITE, c);
    b_prim(SPH_M, .72f, .15f, .3f, .06f, .3f, .42f, 0, 0, 0, st, sp); b_prim(SPH_M, -.72f, -.05f, -.45f, .06f, .34f, .36f, 0, 0, 0, st, sp);
    b_prim(SPH_M, .2f, .6f, -.55f, .34f, .05f, .3f, 0, 0, 0, st, sp);
    b_prim(P_BEVEL, 0, .55f, 1.55f, .38f, .35f, .4f, 0, 0, 0, T_WHITE, c); b_prim(P_BEVEL, 0, .4f, 1.95f, .3f, .2f, .12f, 0, 0, 0, T_WHITE, pg_rgb(255, 176, 186));
    b_prim(P_CONE8, .3f, .98f, 1.5f, .07f, .18f, .07f, 0, 0, -.3f, T_WHITE, pg_rgb(250, 236, 200)); b_prim(P_CONE8, -.3f, .98f, 1.5f, .07f, .18f, .07f, 0, 0, .3f, T_WHITE, pg_rgb(250, 236, 200));
    b_prim(SPH_M, .52f, .72f, 1.45f, .18f, .08f, .12f, 0, 0, 0, T_WHITE, c); b_prim(SPH_M, -.52f, .72f, 1.45f, .18f, .08f, .12f, 0, 0, 0, T_WHITE, c);
    b_prim(SPH_M, .22f, .72f, 1.94f, .06f, .06f, .06f, 0, 0, 0, T_BLACK, W); b_prim(SPH_M, -.22f, .72f, 1.94f, .06f, .06f, .06f, 0, 0, 0, T_BLACK, W);
    for (int i = 0; i < 4; i++) b_prim(P_CYL8, (i & 1) ? .5f : -.5f, -.95f, (i & 2) ? .85f : -.85f, .14f, .4f, .14f, 0, 0, 0, T_WHITE, c);
    b_tube(P_CYL8, 0, .4f, -1.3f, 0, -.3f, -1.45f, .05f, T_WHITE, c);
}
static void bd_elephant(int v)
{
    PG_Color c = v == 0 ? pg_rgb(156, 160, 176) : pg_rgb(140, 156, 184), e = tintk(c, .85f);
    b_prim(P_SPH_LO, 0, 0, 0, 1.0f, .85f, 1.3f, 0, 0, 0, T_WHITE, c); b_prim(P_SPH_LO, 0, .45f, 1.3f, .6f, .6f, .55f, 0, 0, 0, T_WHITE, c);
    b_tube(P_CYL8, 0, .25f, 1.75f, 0, -.35f, 2.0f, .16f, T_WHITE, c); b_tube(P_CYL8, 0, -.35f, 2.0f, 0, -.75f, 2.22f, .12f, T_WHITE, c);
    b_prim(P_CYL12, .62f, .5f, 1.1f, .55f, .05f, .6f, 0, 0, 1.5708f, T_WHITE, e); b_prim(P_CYL12, -.62f, .5f, 1.1f, .55f, .05f, .6f, 0, 0, 1.5708f, T_WHITE, e);
    b_prim(SPH_M, .33f, .66f, 1.74f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W); b_prim(SPH_M, -.33f, .66f, 1.74f, .07f, .07f, .07f, 0, 0, 0, T_BLACK, W);
    for (int i = 0; i < 4; i++) b_prim(P_CYL8, (i & 1) ? .55f : -.55f, -.9f, (i & 2) ? .7f : -.7f, .28f, .45f, .28f, 0, 0, 0, T_WHITE, c);
    b_tube(P_CYL8, 0, .2f, -1.3f, 0, -.3f, -1.45f, .04f, T_WHITE, c);
}
static void bd_hill(int v)      { (void)v; b_prim(P_SPH_HI, 0, 0, 0, 1, .5f, 1, 0, 0, 0, 10, pg_rgb(205, 240, 170)); }

typedef struct { const char *name; float size; int zone, count, variants, sheet; void (*build)(int); int anim; } TypeDef;
static const TypeDef DEFS[] = {
    /* name        size  zone count var sheet */
    { "crumb",      .14f, 0, 300, 1, 0, bd_crumb },     { "bead",       .18f, 0, 220, 3, 0, bd_bead },
    { "button",     .28f, 0,  80, 3, 0, bd_button },    { "coin",       .30f, 0, 110, 3, 0, bd_coin },
    { "candy",      .36f, 0,  90, 1, 0, bd_candy },     { "marble",     .42f, 0,  70, 3, 0, bd_marble },
    { "pencil",     .55f, 0,  14, 1, 0, bd_pencil },    { "brick",      .60f, 0,  36, 3, 0, bd_brick_s },
    { "dice",       .70f, 0,  20, 3, 0, bd_dice },      { "cookie",     .80f, 0,  20, 1, 0, bd_cookie },
    { "big brick",  .95f, 0,  28, 3, 0, bd_brick_b },   { "mug",       1.10f, 0,  14, 3, 0, bd_mug },
    { "duck",      1.45f, 1,  90, 2, 0, bd_duck },      { "block",     1.60f, 1,  90, 3, 0, bd_block },
    { "apple",     1.40f, 1,  70, 3, 0, bd_apple },     { "toy cat",   2.00f, 1,  60, 3, 0, bd_cat },
    { "sneaker",   2.30f, 1,  60, 3, 0, bd_sneaker },   { "book",      2.10f, 1,  80, 3, 1, bd_book },
    { "toy car",   2.50f, 1,  70, 3, 0, bd_toycar },    { "beach ball",2.90f, 1,  40, 2, 1, bd_beachball },
    { "box",       3.00f, 1,  60, 2, 1, bd_box },       { "lamp",      3.40f, 1,  30, 2, 1, bd_lamp },
    { "chair",     3.80f, 1,  50, 2, 1, bd_chair },     { "cushion",   3.00f, 1,  50, 3, 1, bd_cushion },
    { "bicycle",   4.80f, 2,  70, 2, 1, bd_bike },      { "trash can", 4.30f, 2,  70, 2, 1, bd_trash },
    { "barrel",    4.20f, 2,  70, 1, 1, bd_barrel },    { "bush",      4.80f, 2, 130, 3, 1, bd_bush },
    { "picnic",    6.20f, 2,  40, 2, 1, bd_picnic },    { "sofa",      7.00f, 2,  40, 3, 1, bd_sofa },
    { "gnome",     4.00f, 2,  60, 2, 0, bd_gnome },     { "birdhouse", 4.60f, 2,  50, 1, 1, bd_birdhouse },
    { "doghouse",  8.00f, 2,  40, 2, 1, bd_doghouse },  { "pool",      7.50f, 2,  30, 2, 0, bd_pool },
    { "scooter",   4.50f, 2,  60, 2, 1, bd_scooter },
    { "car",      10.0f,  3, 140, 3, 2, bd_car },       { "van",      12.0f,  3,  50, 3, 2, bd_van },
    { "bus",      16.0f,  3,  30, 3, 2, bd_bus },       { "oak",      12.0f,  3, 150, 3, 2, bd_oak },
    { "pine",     13.0f,  3, 150, 2, 2, bd_pine },      { "shed",     13.0f,  3,  50, 1, 2, bd_shed },
    { "lamp post",10.0f,  3,  90, 1, 1, bd_lamppost },  { "haystack", 11.0f,  3,  60, 1, 2, bd_haystack },
    { "big oak",  17.0f,  3,  90, 2, 2, bd_bigoak },    { "circus tent",15.0f, 3,  30, 2, 0, bd_tent },
    { "fountain", 14.0f,  3,  20, 1, 1, bd_fountain },
    { "cottage",  22.0f,  4,  90, 3, 2, bd_cottage },   { "tall house",24.0f, 4,  70, 3, 2, bd_tallhouse },
    { "barn",     26.0f,  4,  40, 1, 2, bd_barn },      { "castle tower",32.0f,4, 40, 1, 2, bd_tower },
    { "office",   31.0f,  4,  30, 3, 2, bd_office },    { "water tower",28.0f,4,  25, 1, 2, bd_watertower },
    { "lighthouse",30.0f, 4,  25, 1, 2, bd_lighthouse },{ "windmill", 30.0f,  4,  25, 1, 2, bd_windmill },
    /* animals: walk about (anim = CR_*); count is how many live in their zone */
    { "mouse",      .50f, 0,  16, 2, 1, bd_mouse, CR_MOUSE },   { "chick",     1.30f, 1,  22, 2, 1, bd_chick, CR_CHICK },
    { "puppy",     3.60f, 2,  22, 3, 1, bd_puppy, CR_PUPPY },   { "sheep",     8.00f, 3,  20, 2, 1, bd_sheep, CR_SHEEP },
    { "cow",      11.0f,  3,  14, 2, 1, bd_cow, CR_COW },       { "elephant", 24.0f,  4,  12, 2, 1, bd_elephant, CR_ELEPHANT },
    { "hill",    150.0f, -1,   0, 1, 2, bd_hill },
};
#define NDEFS ((int)(sizeof DEFS / sizeof DEFS[0]))

int art_type_by_name(const char *n) { for (int i = 0; i < g_ntypes; i++) if (!strcmp(g_types[i].name, n)) return i; return 0; }

static PG_Mesh *lod_box(float hx, float hy, float hz, int tile, PG_Color tint)
{
    PG_Mesh *m = pg_mesh_box(hx, hy, hz);
    for (int i = 0; i < m->nv; i++) { tuv(tile, m->v[i].u, m->v[i].v, &m->v[i].u, &m->v[i].v); m->v[i].c = tint; }
    return m;
}

static void build_type(int t)
{
    const TypeDef *d = &DEFS[t];
    TypeInfo *ti = &g_types[t];
    ti->name = d->name; ti->size = d->size; ti->zone = d->zone; ti->count = d->count; ti->variants = d->variants; ti->sheet = d->sheet; ti->anim = d->anim;
    for (int v = 0; v < d->variants; v++) {
        b_begin();
        d->build(v);
        float mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f };
        for (int i = 0; i < bnv; i++) { float p[3] = { bvs[i].x, bvs[i].y, bvs[i].z }; for (int k = 0; k < 3; k++) { if (p[k] < mn[k]) mn[k] = p[k]; if (p[k] > mx[k]) mx[k] = p[k]; } }
        float cx = (mn[0] + mx[0]) * .5f, cy = (mn[1] + mx[1]) * .5f, cz = (mn[2] + mx[2]) * .5f, r2 = 0;
        for (int i = 0; i < bnv; i++) { bvs[i].x -= cx; bvs[i].y -= cy; bvs[i].z -= cz; float q = bvs[i].x * bvs[i].x + bvs[i].y * bvs[i].y + bvs[i].z * bvs[i].z; if (q > r2) r2 = q; }
        float rad = sqrtf(r2), inv = 1.0f / rad;
        for (int i = 0; i < bnv; i++) { bvs[i].x *= inv; bvs[i].y *= inv; bvs[i].z *= inv; }
        float hx = (mx[0] - mn[0]) * .5f * inv, hy = (mx[1] - mn[1]) * .5f * inv, hz = (mx[2] - mn[2]) * .5f * inv;
        ti->mesh[v] = pg_mesh_build(bvs, bnv, bis, bni);
        ti->tris[v] = bni / 3;
        ti->lod[v] = lod_box(hx, hy, hz, b_lodtile, b_lodtint);
        ti->lodtris[v] = 12;
        if (v == 0) {
            ti->halfh = hy;
            ti->foot = (hx > hz ? hx : hz) * 0.92f;
            if (ti->foot > 1) ti->foot = 1;
            ti->tallness = hy;
        }
        /* the simplified version: same builder with coarse primitives, placed and scaled exactly like the full one */
        use_prims(&prim_mid);
        b_begin();
        d->build(v);
        for (int i = 0; i < bnv; i++) { bvs[i].x = (bvs[i].x - cx) * inv; bvs[i].y = (bvs[i].y - cy) * inv; bvs[i].z = (bvs[i].z - cz) * inv; }
        ti->mid[v] = pg_mesh_build(bvs, bnv, bis, bni);
        ti->midtris[v] = bni / 3;
        use_prims(&prim_full);
    }
}

void art_init(SDL_Renderer *r)
{
    g_sheet[0] = paint_sheet(SHEET0); g_sheet[1] = paint_sheet(SHEET1); g_sheet[2] = paint_sheet(SHEET2);
    for (int z = 0; z < NZONES; z++) g_ground[z] = paint_ground(z);
    g_tex_ball = paint_ball(); g_tex_junk = paint_junk(); g_tex_arrow = paint_arrow(); g_tex_ring = paint_ring();
    icon_paint(r);

    prim_full = prims_make(10, 14, 20, 10, 18, 20, 8, 2);      /* spheres 10x7, 14x10, 20x14; cylinders 10/18; torus 20x8 */
    prim_mid  = prims_make(6, 8, 11, 6, 9, 10, 4, 1);          /* spheres 6x5, 8x6, 11x8; cylinders 6/9; torus 10x4 */
    use_prims(&prim_full);
    P_BEVEL = pg_mesh_bevel_box(1, 1, 1, .2f); P_BOX = pg_mesh_box(1, 1, 1);

    g_ntypes = NDEFS;
    if (g_ntypes > MAX_TYPES) pg_fatal("too many types");
    for (int t = 0; t < g_ntypes; t++) build_type(t);

    g_mesh_ball = pg_mesh_sphere(1, 34, 24);
    g_mesh_ball_lo = pg_mesh_sphere(1, 16, 11);               /* the core once it is covered in things */
    g_mesh_cell = pg_mesh_floor(0.5f, 0.5f, 1, 1);
    g_mesh_hill = pg_mesh_sphere(1, 18, 9);
    for (int i = 0; i < g_mesh_hill->nv; i++) tuv(10, g_mesh_hill->v[i].u, g_mesh_hill->v[i].v, &g_mesh_hill->v[i].u, &g_mesh_hill->v[i].v);
    g_mesh_torus_ring = pg_mesh_torus(1.0f, 0.09f, 56, 6);
}

void art_shutdown(void)
{
    for (int t = 0; t < g_ntypes; t++) for (int v = 0; v < g_types[t].variants; v++) {
        pg_mesh_free(g_types[t].mesh[v]); pg_mesh_free(g_types[t].lod[v]); pg_mesh_free(g_types[t].mid[v]);
    }
    prims_free(&prim_full); prims_free(&prim_mid);
    PG_Mesh *prims[] = { P_BEVEL, P_BOX, g_mesh_ball, g_mesh_ball_lo, g_mesh_cell, g_mesh_hill, g_mesh_torus_ring };
    for (size_t i = 0; i < sizeof prims / sizeof prims[0]; i++) pg_mesh_free(prims[i]);
    for (int i = 0; i < 9; i++) if (icons[i]) { SDL_DestroyTexture(icons[i]); icons[i] = NULL; }
}

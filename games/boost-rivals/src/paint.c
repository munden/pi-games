/* paint.c - procedural textures (all painted at init, 15-bit dithered) and the mesh builder used by track, scenery and cars.
 *
 * Sheets (one atlas rectangle each, sub-rectangles addressed with br_uv_world / br_uv_scn):
 *   world    128x128  road, kerb, barrier, concrete, tunnel, ground textures           (layout in paint_world())
 *   scenery  128x128  palms, pines, poles, signs, villas, posts, fences                 (layout in paint_scenery())
 *   car      128x64   body paint: 7 strips of 16 px around the section (left flank low, left flank high, left roof side,
 *                     roof, right roof side, right flank high, right flank low), v = nose (0) to tail (1)
 *   sky/hills/sea/smoke are small separate rectangles.
 * Nothing here runs per frame.
 */
#include "br.h"

#include <stdlib.h>
#include <string.h>

static BR_Tex tex;
static struct { int x, y, w, h; } rect_world[BRW_COUNT], rect_scn[BRS_COUNT];

const BR_Tex *br_tex(void) { return &tex; }

static BR_UV uv_of(int x, int y, int w, int h, int sheet_w, int sheet_h)
{
    BR_UV u = { ((float)x + 0.5f) / (float)sheet_w, ((float)y + 0.5f) / (float)sheet_h,
                ((float)(x + w) - 0.5f) / (float)sheet_w, ((float)(y + h) - 0.5f) / (float)sheet_h };
    return u;
}
BR_UV br_uv_world(int which) { which = which < 0 || which >= BRW_COUNT ? 0 : which; return uv_of(rect_world[which].x, rect_world[which].y, rect_world[which].w, rect_world[which].h, 128, 128); }
BR_UV br_uv_scn(int which)   { which = which < 0 || which >= BRS_COUNT ? 0 : which; return uv_of(rect_scn[which].x, rect_scn[which].y, rect_scn[which].w, rect_scn[which].h, 128, 128); }

/* ---------------------------------------------------------------- painting helpers */
static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }

/* small deterministic hash noise (init only) */
static uint32_t hsh(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float hf(uint32_t x) { return (float)(hsh(x) & 0xFFFF) / 65535.0f; }

/* fill a sub-rectangle with a vertical gradient plus grain, only touching that rectangle */
static void blotches(PG_Image *im, int x, int y, int w, int h, uint32_t col, float amt, int count, int rmin, int rmax, uint32_t seed)
{
    for (int i = 0; i < count; i++) {
        float cx = (float)x + hf(seed + (uint32_t)i * 7u) * (float)w, cy = (float)y + hf(seed + (uint32_t)i * 7u + 3u) * (float)h;
        float r = (float)rmin + hf(seed + (uint32_t)i * 7u + 5u) * (float)(rmax - rmin);
        uint32_t c = pg_argb_scale(col, 1.0f + (hf(seed + (uint32_t)i * 13u) - 0.5f) * 2.0f * amt);
        pg_img_disc(im, cx, cy, r, c);
    }
}

/* clip: paint `fn` only inside a sub-rect by painting on a scratch image then blitting */
static PG_Image *scratch(int w, int h, uint32_t fill) { return pg_img_new(w, h, fill); }
static void blit(PG_Image *dst, const PG_Image *src, int dx, int dy)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) {
            int x = dx + i, y = dy + j;
            if (x < 0 || y < 0 || x >= dst->w || y >= dst->h) continue;
            dst->px[y * dst->w + x] = src->px[j * src->w + i];
        }
}
static void grain(PG_Image *im, int amount, uint32_t seed) { pg_img_noise(im, amount, seed); }

/* ---------------------------------------------------------------- world sheet */
static void set_w(int which, int x, int y, int w, int h) { rect_world[which].x = x; rect_world[which].y = y; rect_world[which].w = w; rect_world[which].h = h; }

static PG_Tex paint_world(void)
{
    set_w(BRW_ROAD, 0, 0, 64, 64);      set_w(BRW_EDGE, 64, 0, 24, 64);       set_w(BRW_BARRIER, 88, 0, 16, 64);
    set_w(BRW_BARRIER_TOP, 104, 0, 8, 64);
    set_w(BRW_CONCRETE, 0, 64, 32, 32); set_w(BRW_TUNNEL, 32, 64, 32, 32);    set_w(BRW_GRASS, 64, 64, 32, 32);
    set_w(BRW_ROCK, 96, 64, 32, 32);    set_w(BRW_SAND, 0, 96, 32, 32);       set_w(BRW_CLIFF, 32, 96, 32, 32);
    set_w(BRW_HILL, 64, 96, 32, 32);    set_w(BRW_LIGHT, 96, 96, 32, 32);
    PG_Image *sheet = pg_img_new(128, 128, rgb(0x808080));

    /* ROAD: 64 px = 14.4 m across (4.44 px/m), 64 rows = 6 m along. Lanes: centres at x = 8, 24, 40, 56. */
    PG_Image *im = scratch(64, 64, rgb(0x4A4B52));
    pg_img_gradient_v(im, 0, 0, 64, 64, rgb(0x4C4D54), rgb(0x45464D));
    blotches(im, 0, 0, 64, 64, rgb(0x4A4B52), 0.10f, 26, 3, 9, 11);
    for (int k = 0; k < 4; k++) {                                   /* tyre tracks, darker, in every lane */
        int cx = 8 + k * 16;
        pg_img_rect(im, cx - 6, 0, 3, 64, PG_ARGB(70, 20, 20, 24));
        pg_img_rect(im, cx + 3, 0, 3, 64, PG_ARGB(70, 20, 20, 24));
    }
    grain(im, 9, 3);
    pg_img_rect(im, 2, 0, 2, 64, rgb(0xE9E9E4));                    /* edge lines */
    pg_img_rect(im, 60, 0, 2, 64, rgb(0xE9E9E4));
    pg_img_rect(im, 29, 0, 2, 64, rgb(0xE6B422));                   /* double centre line */
    pg_img_rect(im, 33, 0, 2, 64, rgb(0xE6B422));
    pg_img_rect(im, 15, 0, 2, 32, rgb(0xE9E9E4));                   /* lane dividers, 3 m dash / 3 m gap */
    pg_img_rect(im, 47, 0, 2, 32, rgb(0xE9E9E4));
    for (int j = 0; j < 64; j += 9) pg_img_rect(im, 1 + (int)(hsh((uint32_t)j) % 60u), j, 2, 1, PG_ARGB(40, 0, 0, 0));   /* cracks */
    blit(sheet, im, 0, 0); pg_img_free(im);

    /* EDGE: kerb stripes (12 px = 1.2 m, 1.5 m per colour) then asphalt shoulder (12 px), u runs outward */
    im = scratch(24, 64, rgb(0x3E3F44));
    for (int j = 0; j < 64; j++) {
        uint32_t c = ((j / 16) & 1) ? rgb(0xEFEFE8) : rgb(0xD8301F);
        pg_img_rect(im, 0, j, 12, 1, c);
    }
    pg_img_rect(im, 11, 0, 1, 64, PG_ARGB(90, 0, 0, 0));
    blotches(im, 12, 0, 12, 64, rgb(0x3E3F44), 0.12f, 12, 2, 5, 21);
    grain(im, 8, 5);
    blit(sheet, im, 64, 0); pg_img_free(im);

    /* BARRIER: u = height (16 px = 0.9 m), v = along (64 rows = 6 m): steel W-beam, posts every 2 m */
    im = scratch(16, 64, rgb(0xA9B2B8));
    pg_img_rect(im, 0, 0, 4, 64, rgb(0x6C7378));                    /* shadow under the beam */
    pg_img_rect(im, 4, 0, 9, 64, rgb(0xB9C2C8));
    pg_img_rect(im, 6, 0, 1, 64, rgb(0xDDE4E8));                    /* beam ridges */
    pg_img_rect(im, 10, 0, 1, 64, rgb(0x8A949A));
    pg_img_rect(im, 13, 0, 3, 64, rgb(0x8E979D));
    for (int p = 0; p < 3; p++) {
        pg_img_rect(im, 0, p * 21 + 1, 16, 3, rgb(0x4D5358));       /* posts */
        pg_img_rect(im, 7, p * 21 + 5, 3, 2, rgb(0xFF8A1E));        /* reflector tab */
    }
    grain(im, 7, 9);
    blit(sheet, im, 88, 0); pg_img_free(im);

    im = scratch(8, 64, rgb(0x9AA3A8));
    pg_img_rect(im, 3, 0, 2, 64, rgb(0xC6CFD4));
    grain(im, 5, 2);
    blit(sheet, im, 104, 0); pg_img_free(im);

    /* CONCRETE */
    im = scratch(32, 32, rgb(0xB8B3A8));
    blotches(im, 0, 0, 32, 32, rgb(0xB8B3A8), 0.10f, 14, 3, 7, 31);
    for (int j = 7; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 40, 40, 40));
    pg_img_rect(im, 15, 0, 1, 32, PG_ARGB(50, 40, 40, 40));
    grain(im, 9, 4);
    blit(sheet, im, 0, 64); pg_img_free(im);

    /* TUNNEL wall: tiled, darker low, soot streaks */
    im = scratch(32, 32, rgb(0xA79B7A));
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(0xB8AC88), rgb(0x756B53));
    for (int j = 0; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 30, 25, 15));
    for (int i = 0; i < 32; i += 8) pg_img_rect(im, i, 0, 1, 32, PG_ARGB(60, 30, 25, 15));
    pg_img_rect(im, 0, 26, 32, 2, rgb(0xE0A030));                   /* amber guide stripe */
    grain(im, 9, 6);
    blit(sheet, im, 32, 64); pg_img_free(im);

    /* GRASS (lush coastal), ROCK, SAND, CLIFF, HILL (dry scrub) */
    im = scratch(32, 32, rgb(0x4E8C37));
    blotches(im, 0, 0, 32, 32, rgb(0x4E8C37), 0.22f, 40, 2, 6, 41);
    blotches(im, 0, 0, 32, 32, rgb(0x2F6A2A), 0.10f, 8, 1, 3, 43);
    grain(im, 10, 7);
    blit(sheet, im, 64, 64); pg_img_free(im);

    im = scratch(32, 32, rgb(0x7D746A));
    for (int j = 0; j < 32; j += 5) pg_img_rect(im, 0, j + (int)(hsh((uint32_t)j) % 3u), 32, 2, PG_ARGB(70, 40, 30, 25));
    blotches(im, 0, 0, 32, 32, rgb(0x7D746A), 0.2f, 24, 2, 5, 51);
    grain(im, 12, 8);
    blit(sheet, im, 96, 64); pg_img_free(im);

    im = scratch(32, 32, rgb(0xD7BF8A));
    for (int j = 0; j < 32; j += 3) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(40, 150, 110, 60));
    blotches(im, 0, 0, 32, 32, rgb(0xD7BF8A), 0.10f, 20, 1, 3, 61);
    grain(im, 9, 9);
    blit(sheet, im, 0, 96); pg_img_free(im);

    im = scratch(32, 32, rgb(0xA67F58));
    for (int i = 0; i < 32; i += 4) pg_img_rect(im, i + (int)(hsh((uint32_t)i + 9u) % 3u), 0, 2, 32, PG_ARGB(70, 70, 40, 20));
    for (int j = 3; j < 32; j += 7) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(60, 255, 220, 170));
    blotches(im, 0, 0, 32, 32, rgb(0xA67F58), 0.18f, 18, 2, 5, 71);
    grain(im, 12, 10);
    blit(sheet, im, 32, 96); pg_img_free(im);

    im = scratch(32, 32, rgb(0x8B9A4A));
    blotches(im, 0, 0, 32, 32, rgb(0x8B9A4A), 0.20f, 34, 2, 6, 81);
    blotches(im, 0, 0, 32, 32, rgb(0x3E6B2F), 0.10f, 12, 1, 3, 83);
    blotches(im, 0, 0, 32, 32, rgb(0xC9B36A), 0.06f, 8, 1, 3, 85);
    grain(im, 10, 11);
    blit(sheet, im, 64, 96); pg_img_free(im);

    im = scratch(32, 32, rgb(0xFFE9A8));                             /* tunnel lamps */
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(0xFFF6D6), rgb(0xFFD27A));
    blit(sheet, im, 96, 96); pg_img_free(im);

    pg_img_ps1(sheet);
    PG_Tex t = pg3d_texture(sheet);
    pg_img_free(sheet);
    return t;
}

/* ---------------------------------------------------------------- scenery sheet */
static void set_s(int which, int x, int y, int w, int h) { rect_scn[which].x = x; rect_scn[which].y = y; rect_scn[which].w = w; rect_scn[which].h = h; }

static PG_Tex paint_scenery(void)
{
    set_s(BRS_PALM_TRUNK, 0, 0, 16, 32);  set_s(BRS_FROND, 16, 0, 48, 32);  set_s(BRS_PINE, 64, 0, 32, 32);   set_s(BRS_BUSH, 96, 0, 32, 32);
    set_s(BRS_POLE, 0, 32, 8, 32);        set_s(BRS_CHEVRON, 8, 32, 32, 32); set_s(BRS_SIGN, 40, 32, 48, 32);
    set_s(BRS_VILLA_WALL, 88, 32, 32, 16); set_s(BRS_VILLA_ROOF, 88, 48, 32, 16);
    set_s(BRS_POST, 0, 64, 8, 32);        set_s(BRS_FENCE, 8, 64, 32, 16);  set_s(BRS_BOULDER, 40, 64, 32, 32);
    set_s(BRS_LAMP, 72, 64, 16, 16);      set_s(BRS_STEEL, 88, 64, 16, 16);
    PG_Image *sheet = pg_img_new(128, 128, 0x00000000u);
    PG_Image *im;

    im = scratch(16, 32, rgb(0x7B5B3B));                              /* palm trunk: rings */
    for (int j = 0; j < 32; j += 4) pg_img_rect(im, 0, j, 16, 1, PG_ARGB(110, 40, 25, 10));
    for (int j = 2; j < 32; j += 4) pg_img_rect(im, 0, j, 16, 1, PG_ARGB(50, 200, 160, 110));
    grain(im, 12, 12);
    blit(sheet, im, 0, 0); pg_img_free(im);

    im = scratch(48, 32, 0x00000000u);                                /* frond: pointed leaf, leaflets */
    for (int i = 0; i < 46; i++) {
        float t = (float)i / 45.0f, hw = sinf(t * PG_PI) * 13.0f * (1.0f - 0.3f * t) + 1.0f;
        float cy = 16.0f + sinf(t * 2.2f) * 1.5f;
        pg_img_rect(im, i, (int)(cy - hw), 1, (int)(hw * 2.0f), rgb(i % 4 < 2 ? 0x3F8E34 : 0x2F7A2C));
    }
    pg_img_line(im, 0, 16, 46, 16, 1.2f, rgb(0x8BBF4A));
    for (int i = 4; i < 44; i += 4) {
        float t = (float)i / 45.0f, hw = sinf(t * PG_PI) * 12.0f;
        pg_img_line(im, (float)i, 16, (float)i + 3, 16 - hw, 1.0f, rgb(0x1E5A20));
        pg_img_line(im, (float)i, 16, (float)i + 3, 16 + hw, 1.0f, rgb(0x1E5A20));
    }
    blit(sheet, im, 16, 0); pg_img_free(im);

    im = scratch(32, 32, rgb(0x2B6B35));                              /* pine foliage */
    blotches(im, 0, 0, 32, 32, rgb(0x2B6B35), 0.30f, 50, 1, 4, 91);
    for (int j = 0; j < 32; j += 6) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 0, 30, 10));
    grain(im, 12, 13);
    blit(sheet, im, 64, 0); pg_img_free(im);

    im = scratch(32, 32, 0x00000000u);                                /* bush: cloud of leaves */
    pg_img_disc(im, 9, 20, 9, rgb(0x3B7F2F)); pg_img_disc(im, 22, 19, 10, rgb(0x358029)); pg_img_disc(im, 16, 12, 10, rgb(0x4B9A38));
    blotches(im, 6, 6, 20, 20, rgb(0x5BAA3E), 0.2f, 14, 1, 3, 97);
    blit(sheet, im, 96, 0); pg_img_free(im);

    im = scratch(8, 32, rgb(0x9AA2A8));                               /* pole */
    pg_img_rect(im, 2, 0, 2, 32, rgb(0xD0D6DA)); pg_img_rect(im, 6, 0, 2, 32, rgb(0x6E767C));
    blit(sheet, im, 0, 32); pg_img_free(im);

    im = scratch(32, 32, rgb(0xF0BF1A));                              /* corner chevron board */
    pg_img_frame(im, 0, 0, 32, 32, 2, rgb(0x202020));
    for (int k = 0; k < 3; k++) {
        float y0 = 4.0f + (float)k * 8.5f;
        pg_img_line(im, 6, y0, 22, y0 + 4, 3.0f, rgb(0x1A1A1A));
        pg_img_line(im, 22, y0 + 4, 6, y0 + 8, 3.0f, rgb(0x1A1A1A));
    }
    blit(sheet, im, 8, 32); pg_img_free(im);

    im = scratch(48, 32, rgb(0x1F55A6));                              /* gantry board: arrow and bars */
    pg_img_frame(im, 1, 1, 46, 30, 2, rgb(0xF2F2F2));
    pg_img_rect(im, 22, 8, 4, 18, rgb(0xF2F2F2));
    pg_img_star(im, 24, 9, 8, 3, 3, 0, rgb(0xF2F2F2));
    for (int k = 0; k < 3; k++) pg_img_rect(im, 6 + k * 3, 24 - k * 4, 3, 2 + k * 4, rgb(0xF2F2F2));
    pg_img_text(im, 31, 12, 2, rgb(0xF2F2F2), "VELA");
    blit(sheet, im, 40, 32); pg_img_free(im);

    im = scratch(32, 16, rgb(0xEFE6D2));                              /* villa wall: windows */
    for (int k = 0; k < 3; k++) { pg_img_rect(im, 3 + k * 10, 4, 6, 8, rgb(0x2E3E55)); pg_img_rect(im, 1 + k * 10, 4, 2, 8, rgb(0x4B7F5A)); pg_img_rect(im, 9 + k * 10, 4, 2, 8, rgb(0x4B7F5A)); }
    pg_img_rect(im, 0, 14, 32, 2, PG_ARGB(60, 90, 70, 40));
    grain(im, 6, 14);
    blit(sheet, im, 88, 32); pg_img_free(im);

    im = scratch(32, 16, rgb(0xC4552B));                              /* roof tiles */
    for (int j = 0; j < 16; j += 3) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(90, 70, 20, 10));
    for (int i = 0; i < 32; i += 4) pg_img_rect(im, i, 0, 1, 16, PG_ARGB(40, 70, 20, 10));
    grain(im, 10, 15);
    blit(sheet, im, 88, 48); pg_img_free(im);

    im = scratch(8, 32, rgb(0xF2F2EE));                               /* delineator post */
    pg_img_rect(im, 0, 0, 8, 7, rgb(0xE0301F)); pg_img_rect(im, 0, 10, 8, 3, rgb(0x1E1E1E));
    pg_img_rect(im, 6, 0, 2, 32, PG_ARGB(60, 0, 0, 0));
    blit(sheet, im, 0, 64); pg_img_free(im);

    im = scratch(32, 16, 0x00000000u);                                /* wooden fence */
    pg_img_rect(im, 0, 3, 32, 2, rgb(0x8A6B47)); pg_img_rect(im, 0, 9, 32, 2, rgb(0x8A6B47));
    for (int i = 1; i < 32; i += 11) pg_img_rect(im, i, 0, 3, 16, rgb(0x6F5334));
    blit(sheet, im, 8, 64); pg_img_free(im);

    im = scratch(32, 32, rgb(0x857B70));                              /* boulder */
    blotches(im, 0, 0, 32, 32, rgb(0x857B70), 0.25f, 30, 2, 6, 101);
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(0, 0, 0, 0), PG_ARGB(70, 0, 0, 0));
    grain(im, 12, 16);
    blit(sheet, im, 40, 64); pg_img_free(im);

    im = scratch(16, 16, rgb(0xFFF1B8));
    pg_img_rect(im, 0, 0, 16, 3, rgb(0x707880));
    blit(sheet, im, 72, 64); pg_img_free(im);

    im = scratch(16, 16, rgb(0xCDD3D8));                              /* painted steel */
    pg_img_rect(im, 0, 7, 16, 2, PG_ARGB(60, 0, 0, 0));
    for (int i = 2; i < 16; i += 5) pg_img_disc(im, (float)i, 2, 1, rgb(0x8A9298));
    grain(im, 6, 17);
    blit(sheet, im, 88, 64); pg_img_free(im);

    pg_img_ps1(sheet);
    PG_Tex t = pg3d_texture(sheet);
    pg_img_free(sheet);
    return t;
}

/* ---------------------------------------------------------------- car sheet (128x64) */
static PG_Tex paint_car(void)
{
    PG_Image *im = pg_img_new(128, 64, rgb(0xD21E2B));
    /* strip layout (16 px each): 0 left low flank, 1 left high flank (glass), 2 left roof side, 3 roof, 4 right roof side,
       5 right high flank, 6 right low flank.  v: 0 nose ... 1 tail (64 rows). */
    pg_img_gradient_v(im, 0, 0, 112, 64, rgb(0xE23A2E), rgb(0xB5161F));
    for (int s = 0; s < 7; s += 6) {                                  /* flank: dark wheel arches (front 10-22, rear 40-54) */
        pg_img_disc(im, (float)(s * 16 + 7), 17.0f, 8.0f, rgb(0x141418));
        pg_img_disc(im, (float)(s * 16 + 7), 48.0f, 8.0f, rgb(0x141418));
        pg_img_rect(im, s * 16, 31, 16, 2, rgb(0xF4F4F0));            /* side stripe */
        pg_img_rect(im, s * 16, 54, 16, 3, rgb(0x2A2A30));            /* sill */
    }
    for (int s = 1; s < 6; s += 4) {                                  /* glass band on the high flanks */
        pg_img_rect(im, s * 16, 12, 16, 34, rgb(0x1B2A3A));
        pg_img_rect(im, s * 16, 12, 16, 3, rgb(0x56718C));
        pg_img_line(im, (float)(s * 16), 46, (float)(s * 16 + 16), 40, 1.0f, rgb(0x56718C));
    }
    pg_img_rect(im, 2 * 16, 8, 16, 40, rgb(0x1B2A3A));                /* roof sides: glass */
    pg_img_rect(im, 4 * 16, 8, 16, 40, rgb(0x1B2A3A));
    pg_img_rect(im, 3 * 16 + 2, 0, 12, 64, rgb(0xF2F2EE));             /* racing stripe over the roof and hood */
    pg_img_rect(im, 3 * 16 + 6, 0, 4, 64, rgb(0x1E1E24));
    pg_img_rect(im, 3 * 16, 56, 16, 3, rgb(0x2A2A30));
    pg_img_rect(im, 0, 0, 112, 2, rgb(0x2A2A30));                      /* nose: splitter shadow line */
    for (int s = 0; s < 7; s++) {                                      /* tail: lights across the back rows */
        pg_img_rect(im, s * 16, 61, 16, 3, rgb(0xFF3A3A));
        pg_img_rect(im, s * 16, 59, 16, 1, rgb(0x701016));
    }
    pg_img_rect(im, 0, 0, 112, 1, rgb(0xFFF1B0));                      /* headlights at the nose rows */
    pg_img_rect(im, 112, 0, 16, 64, rgb(0x16161A));                    /* wheels: rim (112,0,16,16), tread (112,16,16,16) */
    pg_img_disc(im, 120, 8, 7.5f, rgb(0xC9CDD2));
    pg_img_disc(im, 120, 8, 4.5f, rgb(0x2B2D33));
    for (int k = 0; k < 5; k++) { float a = (float)k * PG_TAU / 5.0f; pg_img_line(im, 120, 8, 120 + cosf(a) * 7, 8 + sinf(a) * 7, 1.6f, rgb(0xE6E9EC)); }
    pg_img_disc(im, 120, 8, 1.6f, rgb(0xE6E9EC));
    pg_img_rect(im, 112, 16, 16, 16, rgb(0x232326));
    for (int i = 0; i < 16; i += 4) pg_img_rect(im, 112 + i, 16, 1, 16, rgb(0x121214));
    grain(im, 6, 18);
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

/* ---------------------------------------------------------------- small textures */
static PG_Tex paint_hills(void)
{
    PG_Image *im = pg_img_new(128, 32, 0x00000000u);
    for (int i = 0; i < 128; i++) {
        float h = 10.0f + 6.0f * sinf((float)i * 0.09f) + 4.5f * sinf((float)i * 0.23f + 1.3f) + 2.0f * sinf((float)i * 0.61f + 0.4f);
        int top = 32 - (int)h - 2;
        for (int j = top; j < 32; j++) {
            float k = (float)(j - top) / (float)(32 - top);
            uint32_t c = pg_argb_lerp(rgb(0x6F7FA6), rgb(0xD9A98F), k * k);   /* far hills: blue-violet fading to warm haze */
            im->px[j * 128 + i] = c;
        }
    }
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex paint_sea(void)
{
    PG_Image *im = pg_img_new(64, 64, rgb(0x1D6FA0));
    pg_img_gradient_v(im, 0, 0, 64, 64, rgb(0x2A86B0), rgb(0x1A62A0));
    for (int i = 0; i < 70; i++) {                                    /* wave crests and glints */
        float x = hf((uint32_t)i * 5u + 200u) * 64.0f, y = hf((uint32_t)i * 5u + 201u) * 64.0f, l = 3.0f + hf((uint32_t)i * 5u + 202u) * 7.0f;
        pg_img_line(im, x, y, x + l, y, 1.0f, i % 3 == 0 ? rgb(0xFFE9C0) : rgb(0x6FB6D8));
    }
    grain(im, 6, 19);
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex paint_smoke(void)
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    for (int j = 0; j < 32; j++)
        for (int i = 0; i < 32; i++) {
            float dx = ((float)i - 15.5f) / 16.0f, dy = ((float)j - 15.5f) / 16.0f, d = sqrtf(dx * dx + dy * dy);
            float n = 0.80f + 0.20f * hf((uint32_t)(j * 32 + i) + 977u);
            float a = (1.0f - d) * n;
            a = a < 0 ? 0 : a > 1 ? 1 : a;
            a = a * a * (3.0f - 2.0f * a);
            im->px[j * 32 + i] = PG_ARGB((uint32_t)(a * 255.0f), 255, 255, 255);
        }
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

/* ---------------------------------------------------------------- module hooks */
int br_paint_init(void)
{
    tex.world = paint_world();
    tex.scenery = paint_scenery();
    tex.car = paint_car();
    tex.hills = paint_hills();
    tex.sea = paint_sea();
    tex.smoke = paint_smoke();
    tex.spark = pg3d_builtin(PG3D_TEX_STAR);
    tex.flame = pg3d_builtin(PG3D_TEX_GLOW);
    tex.sky = pg3d_white();
    return 0;
}
void br_paint_update(void) {}
void br_paint_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_paint_shutdown(void) {}

/* ================================================================== mesh builder */
struct BR_MB {
    PG_Vertex *v; int nv, cap_v;
    uint16_t *idx; int ni, cap_i;
    int *blocks; int nb, cap_b;            /* block boundaries as triangle counts (end of each block) */
};

BR_MB *br_mb_new(void)
{
    BR_MB *mb = calloc(1, sizeof *mb);
    if (!mb) pg_fatal("out of memory (mesh builder)");
    mb->cap_v = 2048; mb->cap_i = 4096; mb->cap_b = 64;
    mb->v = malloc((size_t)mb->cap_v * sizeof *mb->v); mb->idx = malloc((size_t)mb->cap_i * sizeof *mb->idx); mb->blocks = malloc((size_t)mb->cap_b * sizeof *mb->blocks);
    if (!mb->v || !mb->idx || !mb->blocks) pg_fatal("out of memory (mesh builder)");
    return mb;
}
void br_mb_free(BR_MB *mb) { if (mb) { free(mb->v); free(mb->idx); free(mb->blocks); free(mb); } }
void br_mb_reset(BR_MB *mb) { mb->nv = mb->ni = mb->nb = 0; }
int  br_mb_tris(const BR_MB *mb) { return mb->ni / 3; }
int  br_mb_verts(const BR_MB *mb) { return mb->nv; }
int  br_mb_mark(const BR_MB *mb) { return mb->ni / 3; }

static void grow_v(BR_MB *mb, int need)
{
    if (mb->nv + need <= mb->cap_v) return;
    while (mb->nv + need > mb->cap_v) mb->cap_v *= 2;
    mb->v = realloc(mb->v, (size_t)mb->cap_v * sizeof *mb->v);
    if (!mb->v) pg_fatal("out of memory (mesh builder)");
}
static void grow_i(BR_MB *mb, int need)
{
    if (mb->ni + need <= mb->cap_i) return;
    while (mb->ni + need > mb->cap_i) mb->cap_i *= 2;
    mb->idx = realloc(mb->idx, (size_t)mb->cap_i * sizeof *mb->idx);
    if (!mb->idx) pg_fatal("out of memory (mesh builder)");
}
void br_mb_block(BR_MB *mb)
{
    if (mb->nb >= mb->cap_b) { mb->cap_b *= 2; mb->blocks = realloc(mb->blocks, (size_t)mb->cap_b * sizeof *mb->blocks); if (!mb->blocks) pg_fatal("out of memory (mesh builder)"); }
    mb->blocks[mb->nb++] = mb->ni / 3;
}

int br_mb_vertex(BR_MB *mb, PG_V3 p, PG_V3 n, float u, float v, PG_Color c)
{
    grow_v(mb, 1);
    if (mb->nv >= 65000) pg_fatal("mesh builder: too many vertices");
    PG_Vertex *o = &mb->v[mb->nv];
    o->x = p.x; o->y = p.y; o->z = p.z; o->nx = n.x; o->ny = n.y; o->nz = n.z; o->u = u; o->v = v; o->c = c;
    return mb->nv++;
}
const PG_Vertex *br_mb_data(const BR_MB *mb) { return mb->v; }
void br_mb_index(BR_MB *mb, int a, int b, int c)
{
    grow_i(mb, 3);
    mb->idx[mb->ni++] = (uint16_t)a; mb->idx[mb->ni++] = (uint16_t)b; mb->idx[mb->ni++] = (uint16_t)c;
}

static PG_V3 face_normal(PG_V3 a, PG_V3 b, PG_V3 c, PG_V3 d, int quad)
{
    PG_V3 n = quad ? pg_v3_cross(pg_v3_sub(c, a), pg_v3_sub(d, b)) : pg_v3_cross(pg_v3_sub(b, a), pg_v3_sub(c, a));
    return pg_v3_norm(n);
}

void br_mb_quad(BR_MB *mb, const PG_V3 p[4], const float uv[8], const PG_Color col[4], const PG_V3 *hint, int two_sided)
{
    PG_V3 q[4] = { p[0], p[1], p[2], p[3] };
    float t[8]; memcpy(t, uv, sizeof t);
    PG_Color c[4];
    for (int i = 0; i < 4; i++) c[i] = col ? col[i] : pg_rgb(255, 255, 255);
    PG_V3 n = face_normal(q[0], q[1], q[2], q[3], 1);
    if (hint && pg_v3_dot(n, *hint) < 0) {
        PG_V3 tp = q[1]; q[1] = q[3]; q[3] = tp;
        float a0 = t[2], a1 = t[3]; t[2] = t[6]; t[3] = t[7]; t[6] = a0; t[7] = a1;
        PG_Color tc = c[1]; c[1] = c[3]; c[3] = tc;
        n = pg_v3_scale(n, -1.0f);
    }
    int i0 = br_mb_vertex(mb, q[0], n, t[0], t[1], c[0]), i1 = br_mb_vertex(mb, q[1], n, t[2], t[3], c[1]);
    int i2 = br_mb_vertex(mb, q[2], n, t[4], t[5], c[2]), i3 = br_mb_vertex(mb, q[3], n, t[6], t[7], c[3]);
    br_mb_index(mb, i0, i1, i2); br_mb_index(mb, i0, i2, i3);
    if (two_sided) {
        PG_V3 m = pg_v3_scale(n, -1.0f);
        int j0 = br_mb_vertex(mb, q[0], m, t[0], t[1], c[0]), j1 = br_mb_vertex(mb, q[1], m, t[2], t[3], c[1]);
        int j2 = br_mb_vertex(mb, q[2], m, t[4], t[5], c[2]), j3 = br_mb_vertex(mb, q[3], m, t[6], t[7], c[3]);
        br_mb_index(mb, j0, j2, j1); br_mb_index(mb, j0, j3, j2);
    }
}

void br_mb_quad_uv(BR_MB *mb, const PG_V3 p[4], BR_UV uv, const PG_Color col[4], const PG_V3 *hint, int two_sided)
{
    const float t[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
    br_mb_quad(mb, p, t, col, hint, two_sided);
}

void br_mb_tri(BR_MB *mb, PG_V3 a, PG_V3 b, PG_V3 c, const float uv[6], PG_Color col, const PG_V3 *hint, int two_sided)
{
    PG_V3 n = face_normal(a, b, c, a, 0);
    float t[6]; memcpy(t, uv, sizeof t);
    if (hint && pg_v3_dot(n, *hint) < 0) {
        PG_V3 tp = b; b = c; c = tp;
        float x = t[2], y = t[3]; t[2] = t[4]; t[3] = t[5]; t[4] = x; t[5] = y;
        n = pg_v3_scale(n, -1.0f);
    }
    int i0 = br_mb_vertex(mb, a, n, t[0], t[1], col), i1 = br_mb_vertex(mb, b, n, t[2], t[3], col), i2 = br_mb_vertex(mb, c, n, t[4], t[5], col);
    br_mb_index(mb, i0, i1, i2);
    if (two_sided) {
        PG_V3 m = pg_v3_scale(n, -1.0f);
        int j0 = br_mb_vertex(mb, a, m, t[0], t[1], col), j1 = br_mb_vertex(mb, b, m, t[2], t[3], col), j2 = br_mb_vertex(mb, c, m, t[4], t[5], col);
        br_mb_index(mb, j0, j2, j1);
    }
}

void br_mb_box(BR_MB *mb, PG_V3 c, PG_V3 ax, PG_V3 ay, PG_V3 az, float hx, float hy, float hz, BR_UV uv, PG_Color col, int open_bottom)
{
    PG_V3 X = pg_v3_scale(ax, hx), Y = pg_v3_scale(ay, hy), Z = pg_v3_scale(az, hz);
    PG_Color cc[4] = { col, col, col, col };
    for (int f = 0; f < 6; f++) {
        if (open_bottom && f == 3) continue;
        PG_V3 n, u, w;                                  /* face normal and two in-plane half axes */
        switch (f) {
            case 0: n = ax; u = Y; w = Z; break;
            case 1: n = pg_v3_scale(ax, -1); u = Y; w = Z; break;
            case 2: n = ay; u = X; w = Z; break;
            case 3: n = pg_v3_scale(ay, -1); u = X; w = Z; break;
            case 4: n = az; u = X; w = Y; break;
            default: n = pg_v3_scale(az, -1); u = X; w = Y; break;
        }
        float k = f < 2 ? hx : f < 4 ? hy : hz;
        PG_V3 m = pg_v3_add(c, pg_v3_scale(n, k));
        PG_V3 p[4] = { pg_v3_sub(pg_v3_sub(m, u), w), pg_v3_sub(pg_v3_add(m, u), w), pg_v3_add(pg_v3_add(m, u), w), pg_v3_add(pg_v3_sub(m, u), w) };
        br_mb_quad_uv(mb, p, uv, cc, &n, 0);
    }
}

void br_mb_prism(BR_MB *mb, PG_V3 a, PG_V3 b, float ra, float rb, int n, BR_UV uv, PG_Color col, int cap_b)
{
    PG_V3 ax = pg_v3_norm(pg_v3_sub(b, a));
    PG_V3 ref = fabsf(ax.y) < 0.9f ? pg_v3(0, 1, 0) : pg_v3(1, 0, 0);
    PG_V3 u = pg_v3_norm(pg_v3_cross(ax, ref)), w = pg_v3_cross(ax, u);
    PG_Color cc[4] = { col, col, col, col };
    PG_V3 prev_a = pg_v3_add(a, pg_v3_scale(u, ra)), prev_b = pg_v3_add(b, pg_v3_scale(u, rb));
    for (int i = 1; i <= n; i++) {
        float ang = PG_TAU * (float)i / (float)n, ca = cosf(ang), sa = sinf(ang);
        PG_V3 dir = pg_v3_add(pg_v3_scale(u, ca), pg_v3_scale(w, sa));
        PG_V3 na = pg_v3_add(a, pg_v3_scale(dir, ra)), nb = pg_v3_add(b, pg_v3_scale(dir, rb));
        float am = PG_TAU * ((float)i - 0.5f) / (float)n;
        PG_V3 mid = pg_v3_add(pg_v3_scale(u, cosf(am)), pg_v3_scale(w, sinf(am)));
        PG_V3 p[4] = { prev_a, na, nb, prev_b };
        br_mb_quad_uv(mb, p, uv, cc, &mid, 0);
        if (cap_b) {
            float t[6] = { 0.5f * (uv.u0 + uv.u1), 0.5f * (uv.v0 + uv.v1), uv.u0, uv.v0, uv.u1, uv.v0 };
            br_mb_tri(mb, b, prev_b, nb, t, col, &ax, 0);
        }
        prev_a = na; prev_b = nb;
    }
}

static PG_Mesh *make_mesh(const BR_MB *mb, PG_V3 origin, const int *order_blocks, int nblocks_used, PG_Vertex *shared)
{
    /* order_blocks: list of block indices to emit (NULL = everything in order) */
    PG_Mesh *m = calloc(1, sizeof *m);
    if (!m) pg_fatal("out of memory (mesh)");
    m->nv = mb->nv;
    if (shared) m->v = shared;
    else {
        m->v = malloc((size_t)(mb->nv > 0 ? mb->nv : 1) * sizeof(PG_Vertex));
        if (!m->v) pg_fatal("out of memory (mesh)");
        memcpy(m->v, mb->v, (size_t)mb->nv * sizeof(PG_Vertex));
        for (int i = 0; i < m->nv; i++) { m->v[i].x -= origin.x; m->v[i].y -= origin.y; m->v[i].z -= origin.z; }
    }
    m->idx = malloc((size_t)(mb->ni > 0 ? mb->ni : 1) * sizeof(uint16_t));
    if (!m->idx) pg_fatal("out of memory (mesh)");
    if (!order_blocks) { memcpy(m->idx, mb->idx, (size_t)mb->ni * sizeof(uint16_t)); m->ni = mb->ni; }
    else {
        int n = 0;
        for (int k = 0; k < nblocks_used; k++) {
            int b = order_blocks[k];
            int t0 = b == 0 ? 0 : mb->blocks[b - 1], t1 = mb->blocks[b];
            memcpy(&m->idx[n], &mb->idx[t0 * 3], (size_t)(t1 - t0) * 3 * sizeof(uint16_t));
            n += (t1 - t0) * 3;
        }
        m->ni = n;
    }
    return m;
}

PG_Mesh *br_mb_finish(const BR_MB *mb, PG_V3 origin, int reverse_blocks)
{
    if (!reverse_blocks || mb->nb == 0) return make_mesh(mb, origin, NULL, 0, NULL);
    int order[256], n = mb->nb > 256 ? 256 : mb->nb;
    for (int k = 0; k < n; k++) order[k] = n - 1 - k;
    return make_mesh(mb, origin, order, n, NULL);
}

PG_Mesh *br_mb_finish_pair(const BR_MB *mb, PG_V3 origin, PG_Mesh **reversed)
{
    int fwd[256], rev[256], n = mb->nb > 256 ? 256 : mb->nb;
    PG_Mesh *a;
    if (n == 0) { a = make_mesh(mb, origin, NULL, 0, NULL); *reversed = make_mesh(mb, origin, NULL, 0, a->v); return a; }
    for (int k = 0; k < n; k++) { fwd[k] = k; rev[k] = n - 1 - k; }
    a = make_mesh(mb, origin, fwd, n, NULL);
    *reversed = make_mesh(mb, origin, rev, n, a->v);
    return a;
}

void br_mesh_free_pair(PG_Mesh *fwd, PG_Mesh *rev)
{
    if (rev) { free(rev->idx); free(rev); }
    if (fwd) { free(fwd->v); free(fwd->idx); free(fwd); }
}

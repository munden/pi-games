/* world_tex.c - the world's own texture sheets, all painted at init and 15-bit dithered:
 *   w1  road, markings, kerb, barriers, concrete, tunnel wall, lamp strip, gravel
 *   w2  ground materials (grass, rock, sand, snow, pavement, forest, dam, water, sea, valley ...)
 *   bld eight lit building facades (city), 32 x 64 each
 *   sgn neon panels (abstract colour art) and pictogram road signs (no words, no brands)
 *   sky star field, city skyline strip, mountain ridge strip (alpha cut-outs)
 * Nothing here runs per frame. */
#include "world.h"

static WTex tex;
static int  done;
static struct { int x, y, w, h; } r1[W1_COUNT], r2[W2_COUNT], rs[WS_COUNT], rk[WK_COUNT];

const WTex *w_tex(void) { return &tex; }

static BR_UV uv_of(int x, int y, int w, int h)
{
    BR_UV u = { ((float)x + 0.5f) / 128.0f, ((float)y + 0.5f) / 128.0f, ((float)(x + w) - 0.5f) / 128.0f, ((float)(y + h) - 0.5f) / 128.0f };
    return u;
}
BR_UV w1_uv(int id) { id = id < 0 || id >= W1_COUNT ? 0 : id; return uv_of(r1[id].x, r1[id].y, r1[id].w, r1[id].h); }
BR_UV w2_uv(int id) { id = id < 0 || id >= W2_COUNT ? 0 : id; return uv_of(r2[id].x, r2[id].y, r2[id].w, r2[id].h); }
BR_UV ws_uv(int id) { id = id < 0 || id >= WS_COUNT ? 0 : id; return uv_of(rs[id].x, rs[id].y, rs[id].w, rs[id].h); }
BR_UV wk_uv(int id) { id = id < 0 || id >= WK_COUNT ? 0 : id; return uv_of(rk[id].x, rk[id].y, rk[id].w, rk[id].h); }
BR_UV wb_uv(int v)
{
    v = v < 0 ? 0 : v >= WB_COUNT ? WB_COUNT - 1 : v;
    return uv_of((v & 3) * 32, (v >> 2) * 64, 32, 64);
}

/* ---------------------------------------------------------------- helpers */
static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float hf(uint32_t x) { return (float)(hsh(x) & 0xFFFF) / 65535.0f; }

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
static void blotch(PG_Image *im, uint32_t col, float amt, int count, int rmin, int rmax, uint32_t seed)
{
    for (int i = 0; i < count; i++) {
        float cx = hf(seed + (uint32_t)i * 7u) * (float)im->w, cy = hf(seed + (uint32_t)i * 7u + 3u) * (float)im->h;
        float r = (float)rmin + hf(seed + (uint32_t)i * 7u + 5u) * (float)(rmax - rmin);
        pg_img_disc(im, cx, cy, r, pg_argb_scale(col, 1.0f + (hf(seed + (uint32_t)i * 13u) - 0.5f) * 2.0f * amt));
    }
}
static void put(PG_Image *sheet, PG_Image *im, int x, int y, int *rx, int *ry, int *rw, int *rh)
{
    blit(sheet, im, x, y);
    *rx = x; *ry = y; *rw = im->w; *rh = im->h;
    pg_img_free(im);
}
#define P1(id_, px_, py_, im_) put(s1, im_, px_, py_, &r1[id_].x, &r1[id_].y, &r1[id_].w, &r1[id_].h)
#define P2(id_, px_, py_, im_) put(s2, im_, px_, py_, &r2[id_].x, &r2[id_].y, &r2[id_].w, &r2[id_].h)
#define PS(id_, px_, py_, im_) put(sg, im_, px_, py_, &rs[id_].x, &rs[id_].y, &rs[id_].w, &rs[id_].h)
#define PK(id_, px_, py_, w__, h__, im_) put(sk, im_, px_, py_, &rk[id_].x, &rk[id_].y, &rk[id_].w, &rk[id_].h)

/* ---------------------------------------------------------------- w1: road, kerb, barrier ... */
static PG_Tex paint_w1(void)
{
    PG_Image *s1 = pg_img_new(128, 128, rgb(0x808080)), *im;
    im = scratch(64, 32, rgb(0x55565D));                                   /* asphalt: fine grain, no painted lines */
    pg_img_gradient_v(im, 0, 0, 64, 32, rgb(0x57585F), rgb(0x505158));
    blotch(im, rgb(0x55565D), 0.07f, 24, 2, 6, 11);
    pg_img_noise(im, 11, 3);
    for (int j = 0; j < 32; j += 11) pg_img_rect(im, 1 + (int)(hsh((uint32_t)j) % 60u), j, 3, 1, PG_ARGB(36, 0, 0, 0));
    P1(W1_ASPHALT, 0, 0, im);
    im = scratch(8, 8, rgb(0xEDEDE6)); P1(W1_WHITE, 64, 0, im);
    im = scratch(8, 8, rgb(0xF0B820)); P1(W1_YELLOW, 72, 0, im);
    im = scratch(8, 8, rgb(0x55565D));                                      /* double centre line */
    pg_img_rect(im, 0, 0, 2, 8, rgb(0xF0B820)); pg_img_rect(im, 6, 0, 2, 8, rgb(0xF0B820));
    P1(W1_DBL, 80, 0, im);
    im = scratch(24, 32, rgb(0x4A4B50));                                    /* kerb: 12 px of red/white rumble stripe, 12 px shoulder */
    for (int j = 0; j < 32; j++) pg_img_rect(im, 0, j, 12, 1, ((j / 8) & 1) ? rgb(0xEFEFE8) : rgb(0xD0301F));
    pg_img_rect(im, 11, 0, 1, 32, PG_ARGB(90, 0, 0, 0));
    blotch(im, rgb(0x4A4B50), 0.1f, 8, 2, 4, 21);
    pg_img_noise(im, 8, 5);
    P1(W1_KERB, 88, 0, im);
    im = scratch(16, 32, rgb(0xB5BEC4));                                    /* W-beam: u = height */
    pg_img_rect(im, 0, 0, 4, 32, rgb(0x6C7378)); pg_img_rect(im, 4, 0, 9, 32, rgb(0xBCC5CB));
    pg_img_rect(im, 6, 0, 1, 32, rgb(0xE2E8EC)); pg_img_rect(im, 10, 0, 1, 32, rgb(0x8A949A)); pg_img_rect(im, 13, 0, 3, 32, rgb(0x8E979D));
    for (int p = 0; p < 2; p++) { pg_img_rect(im, 0, p * 16 + 1, 16, 2, rgb(0x4D5358)); pg_img_rect(im, 7, p * 16 + 5, 3, 2, rgb(0xFF8A1E)); }
    pg_img_noise(im, 7, 9);
    P1(W1_BARRIER, 0, 32, im);
    im = scratch(16, 32, rgb(0xB9B5AB));                                    /* jersey barrier: sloped shoulder */
    pg_img_gradient_v(im, 0, 0, 16, 32, rgb(0x8F8B82), rgb(0xCBC7BC));
    pg_img_rect(im, 3, 0, 1, 32, PG_ARGB(70, 255, 255, 255));
    for (int j = 0; j < 32; j += 16) pg_img_rect(im, 0, j, 16, 1, PG_ARGB(90, 20, 20, 20));
    pg_img_rect(im, 11, 0, 4, 32, rgb(0xD8D2C0));
    pg_img_noise(im, 8, 7);
    P1(W1_JERSEY, 16, 32, im);
    im = scratch(32, 32, rgb(0xB8B3A8));                                    /* concrete */
    blotch(im, rgb(0xB8B3A8), 0.1f, 14, 3, 7, 31);
    for (int j = 7; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 40, 40, 40));
    pg_img_rect(im, 15, 0, 1, 32, PG_ARGB(50, 40, 40, 40));
    pg_img_noise(im, 9, 4);
    P1(W1_CONCRETE, 32, 32, im);
    im = scratch(32, 32, rgb(0xA79B7A));                                    /* tunnel wall: tiles, soot, amber guide stripe */
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(0xC2B58E), rgb(0x7A7056));
    for (int j = 0; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 30, 25, 15));
    for (int i = 0; i < 32; i += 8) pg_img_rect(im, i, 0, 1, 32, PG_ARGB(60, 30, 25, 15));
    pg_img_rect(im, 0, 26, 32, 2, rgb(0xE0A030));
    pg_img_noise(im, 9, 6);
    P1(W1_TUNNEL, 64, 32, im);
    im = scratch(16, 16, rgb(0xFFE9A8));
    pg_img_gradient_v(im, 0, 0, 16, 16, rgb(0xFFF6D6), rgb(0xFFD27A));
    P1(W1_LAMP, 96, 32, im);
    im = scratch(32, 32, rgb(0x8A8174));                                    /* gravel run-off */
    blotch(im, rgb(0x8A8174), 0.22f, 44, 1, 3, 91);
    blotch(im, rgb(0xB8AE98), 0.12f, 20, 1, 2, 93);
    pg_img_noise(im, 14, 8);
    P1(W1_GRAVEL, 0, 64, im);
    pg_img_ps1(s1);
    PG_Tex t = pg3d_texture(s1);
    pg_img_free(s1);
    return t;
}

/* ---------------------------------------------------------------- w2: ground */
static PG_Image *mat(uint32_t base, float amt, int n, uint32_t seed, uint32_t dark, uint32_t light)
{
    PG_Image *im = scratch(32, 32, rgb(base));
    blotch(im, rgb(base), amt, n, 2, 6, seed);
    if (dark) blotch(im, rgb(dark), 0.1f, 8, 1, 3, seed + 2);
    if (light) blotch(im, rgb(light), 0.08f, 8, 1, 3, seed + 4);
    pg_img_noise(im, 10, seed + 6);
    return im;
}

static PG_Tex paint_w2(void)
{
    PG_Image *s2 = pg_img_new(128, 128, rgb(0x808080)), *im;
    im = mat(0x4E8C37, 0.22f, 40, 41, 0x2F6A2A, 0); P2(W2_GRASS, 0, 0, im);
    im = scratch(32, 32, rgb(0x7D746A));
    for (int j = 0; j < 32; j += 5) pg_img_rect(im, 0, j + (int)(hsh((uint32_t)j) % 3u), 32, 2, PG_ARGB(70, 40, 30, 25));
    blotch(im, rgb(0x7D746A), 0.2f, 24, 2, 5, 51); pg_img_noise(im, 12, 8);
    P2(W2_ROCK, 32, 0, im);
    im = scratch(32, 32, rgb(0xD7BF8A));
    for (int j = 0; j < 32; j += 3) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(40, 150, 110, 60));
    blotch(im, rgb(0xD7BF8A), 0.1f, 20, 1, 3, 61); pg_img_noise(im, 9, 9);
    P2(W2_SAND, 64, 0, im);
    im = scratch(32, 32, rgb(0xA67F58));
    for (int i = 0; i < 32; i += 4) pg_img_rect(im, i + (int)(hsh((uint32_t)i + 9u) % 3u), 0, 2, 32, PG_ARGB(70, 70, 40, 20));
    for (int j = 3; j < 32; j += 7) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(60, 255, 220, 170));
    blotch(im, rgb(0xA67F58), 0.18f, 18, 2, 5, 71); pg_img_noise(im, 12, 10);
    P2(W2_CLIFF, 96, 0, im);
    im = mat(0x8B9A4A, 0.2f, 34, 81, 0x3E6B2F, 0xC9B36A); P2(W2_HILL, 0, 32, im);
    im = scratch(32, 32, rgb(0x6B6D74));                                    /* pavement slabs */
    for (int j = 0; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(90, 20, 20, 25));
    for (int i = 0; i < 32; i += 16) pg_img_rect(im, i, 0, 1, 32, PG_ARGB(70, 20, 20, 25));
    blotch(im, rgb(0x6B6D74), 0.1f, 14, 2, 4, 101); pg_img_noise(im, 9, 11);
    P2(W2_PAVE, 32, 32, im);
    im = mat(0xE8EEF6, 0.06f, 26, 111, 0xB4C4DC, 0xFFFFFF); P2(W2_SNOW, 64, 32, im);
    im = mat(0x8A8174, 0.2f, 40, 121, 0x5E574C, 0xB8AE98); P2(W2_GRAVEL, 96, 32, im);
    im = mat(0x234A2A, 0.28f, 54, 131, 0x12301C, 0x3A6B38); P2(W2_FOREST, 0, 64, im);
    im = scratch(32, 32, rgb(0xB6B2A6));                                    /* dam face: horizontal pour lines, buttress joints */
    for (int j = 0; j < 32; j += 4) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 40, 40, 40));
    for (int i = 0; i < 32; i += 16) pg_img_rect(im, i, 0, 2, 32, PG_ARGB(90, 30, 30, 30));
    blotch(im, rgb(0xB6B2A6), 0.12f, 16, 2, 5, 141); pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(0, 0, 0, 0), PG_ARGB(60, 20, 30, 20));
    pg_img_noise(im, 9, 12);
    P2(W2_DAM, 32, 64, im);
    im = scratch(32, 32, rgb(0x1D4A73));                                    /* water: ripples and sky glints */
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(0x234F7C), rgb(0x16385C));
    for (int j = 1; j < 32; j += 4) pg_img_rect(im, (int)(hsh((uint32_t)j) % 20u), j, 6 + (int)(hsh((uint32_t)j + 3u) % 10u), 1, PG_ARGB(110, 150, 200, 235));
    pg_img_noise(im, 8, 13);
    P2(W2_WATER, 64, 64, im);
    im = scratch(32, 32, rgb(0x2A2C36));                                    /* city ground: dark blocks with faint lit specks */
    for (int j = 0; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(110, 12, 12, 18));
    for (int i = 0; i < 32; i += 8) pg_img_rect(im, i, 0, 1, 32, PG_ARGB(110, 12, 12, 18));
    for (int k = 0; k < 14; k++) pg_img_rect(im, (int)(hsh((uint32_t)k * 3u) % 32u), (int)(hsh((uint32_t)k * 3u + 1u) % 32u), 1, 1, rgb(k & 1 ? 0xFFD890 : 0x9FD8FF));
    pg_img_noise(im, 7, 14);
    P2(W2_CITY, 96, 64, im);
    im = scratch(32, 32, rgb(0x1B4466));                                    /* open sea: darker, long ripple lines */
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(0x1F5078), rgb(0x143556));
    for (int j = 0; j < 32; j += 3) pg_img_rect(im, (int)(hsh((uint32_t)j + 50u) % 16u), j, 10 + (int)(hsh((uint32_t)j + 53u) % 14u), 1, PG_ARGB(90, 170, 215, 240));
    pg_img_noise(im, 7, 15);
    P2(W2_SEA, 0, 96, im);
    im = mat(0x1E3E26, 0.26f, 50, 151, 0x0F2A18, 0x335A33); P2(W2_VALLEY, 32, 96, im);
    im = scratch(32, 32, rgb(0xCBD3DE));                                    /* snowy rock */
    blotch(im, rgb(0xCBD3DE), 0.1f, 22, 2, 5, 161); blotch(im, rgb(0x6F6A66), 0.2f, 12, 1, 4, 163);
    for (int j = 0; j < 32; j += 6) pg_img_rect(im, 0, j + (int)(hsh((uint32_t)j) % 3u), 32, 1, PG_ARGB(70, 60, 60, 70));
    pg_img_noise(im, 10, 16);
    P2(W2_SNOWROCK, 64, 96, im);
    im = scratch(32, 32, rgb(0x6F665D));                                    /* road cut: vertical strata */
    for (int i = 0; i < 32; i += 3) pg_img_rect(im, i + (int)(hsh((uint32_t)i + 7u) % 2u), 0, 1 + (int)(hsh((uint32_t)i) % 2u), 32, PG_ARGB(80, 30, 25, 20));
    for (int j = 4; j < 32; j += 9) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(60, 200, 190, 170));
    blotch(im, rgb(0x6F665D), 0.18f, 18, 2, 5, 171); pg_img_noise(im, 12, 17);
    P2(W2_CUT, 96, 96, im);
    pg_img_ps1(s2);
    PG_Tex t = pg3d_texture(s2);
    pg_img_free(s2);
    return t;
}

/* ---------------------------------------------------------------- facades */
static PG_Tex paint_bld(void)
{
    static const uint32_t wall[WB_COUNT] = { 0x3A3F55, 0x4A3F4F, 0x2F4650, 0x55504A, 0x3C4A66, 0x5A4A5E, 0x34524A, 0x4F4A3C };
    static const uint32_t lit[WB_COUNT]  = { 0xFFD27A, 0xFFE9A8, 0x9FE3FF, 0xFFC070, 0xFFF0C8, 0xFFB86B, 0xC8F5FF, 0xFFDC90 };
    PG_Image *sheet = pg_img_new(128, 128, rgb(0x202030));
    for (int v = 0; v < WB_COUNT; v++) {
        PG_Image *im = scratch(32, 64, rgb(wall[v]));
        pg_img_gradient_v(im, 0, 0, 32, 64, rgb(wall[v]), pg_argb_scale(rgb(wall[v]), 0.7f));
        int cols = 4 + (v & 1), rows = 9;
        float cw = 32.0f / (float)cols;
        for (int j = 0; j < rows; j++)
            for (int i = 0; i < cols; i++) {
                uint32_t h = hsh((uint32_t)(v * 977 + j * 31 + i * 7));
                int on = (h & 7u) < 5u;
                uint32_t c = on ? (((h >> 8) & 3u) == 0u ? lit[(v + 3) % WB_COUNT] : lit[v]) : rgb(0x141826);
                int x = (int)((float)i * cw) + 1, y = 3 + j * 6;
                pg_img_rect(im, x, y, (int)cw - 2, 4, c);
                if (on) pg_img_rect(im, x, y, (int)cw - 2, 1, pg_argb_scale(c, 1.15f));
            }
        pg_img_rect(im, 0, 0, 32, 2, pg_argb_scale(rgb(wall[v]), 1.4f));         /* roof edge */
        pg_img_rect(im, 0, 60, 32, 4, rgb(0x15161E));                             /* dark ground floor band */
        for (int i = 2; i < 30; i += 9) pg_img_rect(im, i, 58, 6, 3, rgb(0xFFE6B0));   /* shop windows */
        pg_img_noise(im, 5, (uint32_t)v + 20u);
        blit(sheet, im, (v & 3) * 32, (v >> 2) * 64);
        pg_img_free(im);
    }
    pg_img_ps1(sheet);
    PG_Tex t = pg3d_texture(sheet);
    pg_img_free(sheet);
    return t;
}

/* ---------------------------------------------------------------- neon panels and pictogram signs */
static PG_Image *neon(int v)
{
    static const uint32_t a[8] = { 0xFF3FA8, 0x2FD8FF, 0xFFB020, 0x6CFF7A, 0xB46CFF, 0xFF5A3C, 0x3FFFD0, 0xFFE63C };
    static const uint32_t b[8] = { 0x2FD8FF, 0xFF3FA8, 0xB46CFF, 0xFFB020, 0x2FD8FF, 0xFFE63C, 0xFF3FA8, 0xFF5A3C };
    PG_Image *im = scratch(32, 32, rgb(0x0C0A18));
    uint32_t ca = rgb(a[v]), cb = rgb(b[v]);
    switch (v & 3) {
    case 0: for (int k = 0; k < 4; k++) pg_img_ring(im, 16, 16, 4.0f + 3.4f * (float)k, 1.6f, k & 1 ? cb : ca); break;
    case 1: for (int k = 0; k < 6; k++) pg_img_rect(im, 3 + k * 5, 4 + (k & 1) * 4, 3, 24 - (k & 1) * 8, k & 1 ? cb : ca); break;
    case 2: pg_img_star(im, 16, 16, 13, 5, 6, 0.3f, ca); pg_img_disc(im, 16, 16, 4, cb); break;
    default: for (int k = 0; k < 5; k++) pg_img_line(im, 2, 6 + (float)k * 5, 30, 26 - (float)k * 4, 1.8f, k & 1 ? cb : ca); break;
    }
    pg_img_frame(im, 0, 0, 32, 32, 2, v & 1 ? ca : cb);
    return im;
}

static PG_Image *picto(int v)
{
    PG_Image *im = scratch(32, 32, rgb(v == WS_PICT_WAVES - WS_PICT_RIGHT ? 0x0F5A7A : v == WS_PICT_PEAKS - WS_PICT_RIGHT ? 0x2A5A34 : 0x1B4F9E));
    uint32_t w = rgb(0xF4F4F0), y = rgb(0xFFC81E);
    pg_img_frame(im, 0, 0, 32, 32, 2, w);
    switch (v) {
    case 0: pg_img_line(im, 9, 26, 9, 14, 3.2f, w); pg_img_line(im, 9, 14, 22, 8, 3.2f, w); pg_img_star(im, 24, 7, 6, 2.5f, 3, 0.5f, w); break;      /* right bend */
    case 1: pg_img_line(im, 23, 26, 23, 14, 3.2f, w); pg_img_line(im, 23, 14, 10, 8, 3.2f, w); pg_img_star(im, 8, 7, 6, 2.5f, 3, 0.5f, w); break;      /* left bend  */
    case 2: pg_img_rect(im, 6, 12, 20, 14, rgb(0x0A1830)); pg_img_disc(im, 16, 14, 10, rgb(0x0A1830)); pg_img_ring(im, 16, 14, 11, 2.2f, w); pg_img_rect(im, 3, 25, 26, 2, w); break;   /* tunnel arch */
    case 3: pg_img_line(im, 10, 27, 10, 18, 3, w); pg_img_line(im, 10, 18, 22, 13, 3, w); pg_img_line(im, 22, 13, 22, 5, 3, w); pg_img_star(im, 22, 4, 5, 2, 3, 0.5f, w); break;           /* S bend */
    case 4: pg_img_line(im, 5, 8, 27, 24, 3, w); pg_img_rect(im, 4, 25, 24, 2, w); pg_img_disc(im, 24, 10, 3, y); break;                         /* downhill */
    case 5: pg_img_rect(im, 3, 20, 26, 3, w); for (int k = 0; k < 3; k++) pg_img_ring(im, 8.0f + (float)k * 8.0f, 24, 7, 1.6f, w); pg_img_rect(im, 7, 8, 2, 12, w); pg_img_rect(im, 23, 8, 2, 12, w); break;   /* bridge */
    case 6: for (int k = 0; k < 3; k++) { for (int i = 3; i < 29; i += 6) pg_img_line(im, (float)i, 9 + (float)k * 7, (float)i + 3, 6 + (float)k * 7, 1.8f, w); } break;       /* waves */
    default: pg_img_star(im, 11, 22, 12, 4, 3, 0.0f, w); pg_img_star(im, 21, 24, 9, 3, 3, 0.0f, rgb(0xDDE6F0)); pg_img_disc(im, 25, 7, 3, y); break;                             /* peaks */
    }
    return im;
}

static PG_Tex paint_sgn(void)
{
    PG_Image *sg = pg_img_new(128, 128, rgb(0x101018)), *im;
    for (int v = 0; v < 8; v++) { im = neon(v); PS(WS_NEON0 + v, (v & 3) * 32, (v >> 2) * 32, im); }
    for (int v = 0; v < 8; v++) { im = picto(v); PS(WS_PICT_RIGHT + v, (v & 3) * 32, 64 + (v >> 2) * 32, im); }
    pg_img_ps1(sg);
    PG_Tex t = pg3d_texture(sg);
    pg_img_free(sg);
    return t;
}

/* ---------------------------------------------------------------- stars, skyline, ridge (alpha cut-outs) */
static PG_Tex paint_sky(void)
{
    PG_Image *sk = pg_img_new(128, 128, 0x00FFFFFFu), *im;
    im = scratch(128, 64, 0x00FFFFFFu);                                     /* stars */
    for (int i = 0; i < 90; i++) {
        float x = hf((uint32_t)i * 5u + 1u) * 128.0f, y = hf((uint32_t)i * 5u + 2u) * 64.0f, b = 0.80f + 0.20f * hf((uint32_t)i * 5u + 3u);
        uint32_t c = PG_ARGB(255, (int)(235 * b), (int)(242 * b), (int)(255 * b));
        pg_img_rect(im, (int)x, (int)y, 1, 1, c);
        if (i % 11 == 0) { pg_img_rect(im, (int)x - 1, (int)y, 3, 1, PG_ARGB(255, 225, 235, 255)); pg_img_rect(im, (int)x, (int)y - 1, 1, 3, PG_ARGB(255, 225, 235, 255)); }
    }
    PK(WK_STARS, 0, 0, 128, 64, im);
    im = scratch(128, 32, 0x00181828u);                                     /* skyline: silhouettes with lit windows, height up = v 0 */
    {
        int x = 0;
        for (int i = 0; x < 128; i++) {
            int w = 5 + (int)(hsh((uint32_t)i * 3u) % 9u), h = 8 + (int)(hsh((uint32_t)i * 3u + 1u) % 22u);
            if (x + w > 128) w = 128 - x;
            pg_img_rect(im, x, 32 - h, w, h, rgb(0x161828));
            for (int j = 34 - h; j < 30; j += 3) for (int k = x + 1; k < x + w - 1; k += 2)
                if (hsh((uint32_t)(j * 131 + k)) % 5u < 2u) pg_img_rect(im, k, j, 1, 1, rgb(hsh((uint32_t)(j + k)) & 1u ? 0xFFD890 : 0xA8E0FF));
            if (h > 24) pg_img_rect(im, x + w / 2, 32 - h - 3, 1, 3, rgb(0xFF4A3A));          /* aircraft warning lamp, constant */
            x += w + (int)(hsh((uint32_t)i * 3u + 2u) % 3u);
        }
    }
    PK(WK_SKYLINE, 0, 64, 128, 32, im);
    im = scratch(128, 32, 0x002E3A52u);                                     /* ridge: peaks, snow on top */
    for (int x = 0; x < 128; x++) {
        float a = sinf((float)x * 0.11f) * 5.0f + sinf((float)x * 0.27f + 1.0f) * 3.0f + sinf((float)x * 0.05f) * 6.0f;
        int top = 14 - (int)a;
        if (top < 1) top = 1;
        pg_img_rect(im, x, top, 1, 32 - top, rgb(0x2E3A52));
        int snow = top + 3 + (int)(hsh((uint32_t)x) % 2u);
        if (top < 11) pg_img_rect(im, x, top, 1, snow - top, rgb(0xE6ECF6));
    }
    PK(WK_RIDGE, 0, 96, 128, 32, im);
    pg_img_ps1(sk);
    PG_Tex t = pg3d_texture(sk);
    pg_img_free(sk);
    return t;
}

int w_tex_init(void)
{
    if (done) return 0;
    tex.w1 = paint_w1();
    tex.w2 = paint_w2();
    tex.bld = paint_bld();
    tex.sgn = paint_sgn();
    tex.sky = paint_sky();
    done = 1;
    return 0;
}

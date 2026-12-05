/* world_ltex_frost.c - the painters of region C ("Frost and Wild"): each location repaints the shared kit roles that a wilderness does not need
 * (see the alias list in kit_frost.h) with strata, snow-laden needles, ice, slate, bark, logs and lit windows.  They run inside lt_paint after the
 * stock sheets (WLoc.paint), once per load, in about a millisecond; nothing here runs per frame.  Original art, no words, no logos. */
#include "kit_frost.h"

static uint32_t C(uint32_t c) { return PG_RGB24(c); }
static float chn(uint32_t c, int sh) { return (float)((c >> sh) & 255u); }
static uint32_t uc(float r, float g, float b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return PG_ARGB(255, (int)r, (int)g, (int)b);
}
static uint32_t sh(uint32_t c, float k) { return uc(chn(c, 16) * k, chn(c, 8) * k, chn(c, 0) * k); }
static uint32_t mx(uint32_t a, uint32_t b, float t) { return lt_mix(a, b, t); }
static void put(PG_Image *im, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = c; }
static void rct(PG_Image *im, int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(im, i, j, c); }
static float nz(uint32_t seed, int x, int y, int w, int h, int cell) { return w_tnoise(seed, x, y, w, h, cell); }
static float hf(uint32_t i) { return w_hf(i * 2654435761u + 91u); }

/* paint `im` into the rectangle of `role` of the sheets of `lt` */
static void to_role(WLTex *lt, int role, PG_Image *im)
{
    int x, y, w, h;
    lt_rect(role, &x, &y, &w, &h);
    int k = lt_cat(role) - SC_KA0;
    PG_Image *s = lt->img[k];
    for (int j = 0; j < im->h && j < h; j++)
        for (int i = 0; i < im->w && i < w; i++) s->px[(y + j) * s->w + x + i] = im->px[j * im->w + i];
    pg_img_free(im);
}

/* ---------------------------------------------------------------- generic tiles */
/* conifer needles on a cone side: dark ragged rim at the bottom, snow (or lighter needles) towards the top.  snow 0..1 = share of the tile */
static PG_Image *t_needle(uint32_t seed, uint32_t dk, uint32_t md, uint32_t lt, uint32_t snow, float snowf)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = (float)y / 63.0f;                                   /* 0 = tip of the tier, 1 = rim */
            float n = nz(seed, x * 2, y, 64, 64, 4), n2 = nz(seed + 7u, x, y * 2, 64, 64, 2);
            float fr = (float)((x * 7 + y * 3) % 13) / 13.0f;
            uint32_t c = mx(md, lt, n * 0.7f);
            if (n2 > 0.6f) c = mx(c, dk, 0.5f);
            if (((x + (y >> 1)) % 6) == 0) c = sh(c, 0.72f);               /* needle rows */
            float edge = snowf * (0.78f - 0.45f * v) + (n - 0.5f) * 0.28f + (fr - 0.5f) * 0.05f;
            if (snowf > 0.01f && v < edge + 0.05f && v < snowf * 0.95f) c = mx(snow, sh(snow, 0.82f), n * 0.9f + (v > edge - 0.12f ? 0.4f : 0.0f));
            c = sh(c, 0.62f + 0.45f * (1.0f - v * 0.5f));
            if (v > 0.9f) c = sh(c, 0.7f);
            put(im, x, y, c);
        }
    return im;
}
static PG_Image *t_leaf(uint32_t seed, uint32_t dk, uint32_t md, uint32_t lt)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = nz(seed, x * 2, y * 2, 64, 64, 4), n2 = nz(seed + 3u, x, y, 64, 64, 2);
            uint32_t c = n > 0.62f ? lt : n > 0.38f ? md : dk;
            c = sh(c, 0.78f + 0.4f * n2);
            if (((x * 5 + y * 9) % 17) == 0) c = sh(c, 0.6f);
            put(im, x, y, c);
        }
    return im;
}
static float lclamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
/* foliage as clumps of leaves: a wrapped Voronoi of 8 px cells, each lit from the upper left (bright crescent on top, shade below), dark gaps between the
 * clumps and a few bright specks, so a crown reads as leaf masses and not as green noise */
static PG_Image *t_foliage(uint32_t seed, uint32_t dk, uint32_t md, uint32_t lt, uint32_t hi)
{
    enum { G = 8, P = 8 };
    float cx[G * G], cy[G * G];
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++) { cx[j * G + i] = ((float)i + 0.5f + (hf(seed + (uint32_t)(j * G + i) * 3u) - 0.5f) * 0.8f) * (float)P; cy[j * G + i] = ((float)j + 0.5f + (hf(seed + (uint32_t)(j * G + i) * 3u + 1u) - 0.5f) * 0.8f) * (float)P; }
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float d1 = 1e9f, d2 = 1e9f, ox = 0, oy = 0; int id = 0;
            int gi = x / P, gj = y / P;
            for (int dj = -1; dj <= 1; dj++)
                for (int di = -1; di <= 1; di++) {
                    int ci = (gi + di + G) % G, cj = (gj + dj + G) % G;
                    float px = cx[cj * G + ci], py = cy[cj * G + ci];
                    if (gi + di < 0) px -= 64.0f; else if (gi + di >= G) px += 64.0f;
                    if (gj + dj < 0) py -= 64.0f; else if (gj + dj >= G) py += 64.0f;
                    float ddx = (float)x + 0.5f - px, ddy = (float)y + 0.5f - py, d = ddx * ddx + ddy * ddy;
                    if (d < d1) { d2 = d1; d1 = d; ox = ddx; oy = ddy; id = cj * G + ci; }
                    else if (d < d2) d2 = d;
                }
            float r = sqrtf(d1), gap = sqrtf(d2) - r;                                  /* gap small = on the border between two clumps */
            float lit = lclamp((-ox * 0.6f - oy * 0.9f) / (float)P * 0.9f + 0.5f, 0.0f, 1.0f);   /* 1 on the upper left of the clump */
            uint32_t c = mx(md, lt, lit);
            if (lit > 0.78f) c = mx(c, hi, (lit - 0.78f) * 3.0f);
            c = sh(c, 0.84f + 0.32f * hf(seed + (uint32_t)id * 7u));
            if (lit < 0.3f) c = mx(c, dk, (0.3f - lit) * 2.2f);
            if (gap < 1.6f) c = mx(c, dk, 0.85f * (1.6f - gap) / 1.6f);
            put(im, x, y, c);
        }
    return im;
}
/* bark: vertical ridges of random width with a lit left flank, dark furrows, lichen and moss at the foot of the tile */
static PG_Image *t_bark(uint32_t seed, uint32_t dk, uint32_t md, uint32_t lt, uint32_t moss)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    int x = 0;
    while (x < 32) {
        int w = 2 + (int)(hf(seed + (uint32_t)x * 5u) * 4.0f);
        float tone = hf(seed + 100u + (uint32_t)x);
        for (int i = 0; i < w && x + i < 32; i++)
            for (int y = 0; y < 32; y++) {
                float wob = nz(seed + 7u, (x + i) * 3, y, 32, 32, 3);
                uint32_t c = mx(md, lt, i == 0 ? 0.85f : i == 1 ? 0.5f : 0.1f + wob * 0.3f);
                c = sh(c, 0.78f + 0.4f * tone);
                if (i == w - 1) c = mx(c, dk, 0.8f);
                if (wob > 0.72f && y > 16) c = mx(c, moss, 0.55f + 0.3f * (float)(y - 16) / 16.0f);
                put(im, (x + i) & 31, y, c);
            }
        x += w;
    }
    return im;
}
/* banded rock face: colours bands[] (n of them) with noisy boundaries, vertical weathering streaks and cracks */
static PG_Image *t_strata(int w, int h, uint32_t seed, const uint32_t *bands, int nb, int bandh, float streak, float cracks, uint32_t moss, float mossf)
{
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float n = nz(seed, x * 3, y, w, h, 4), n3 = nz(seed + 9u, x, y, w, h, 2);
            int b = ((y + (int)(n * (float)bandh * 0.7f)) / bandh) % nb;
            uint32_t c = bands[b];
            c = sh(c, 0.82f + 0.34f * n3);
            float st = nz(seed + 21u, x * 6, y / 3, w, h, 3);                            /* vertical streaks */
            if (st > 0.62f) c = sh(c, 1.0f - streak);
            else if (st < 0.28f) c = sh(c, 1.0f + streak * 0.5f);
            if (((y + (int)(n * 3.0f)) % bandh) == 0) c = sh(c, 0.7f);                    /* the dark seam under every band */
            if (cracks > 0.0f && hf(seed + (uint32_t)(x * 31 + y * 17)) < cracks * 0.05f) c = sh(c, 0.55f);
            if (mossf > 0.0f && n > 1.0f - mossf && n3 > 0.4f) c = mx(c, moss, 0.7f);
            put(im, x, y, c);
        }
    return im;
}
static PG_Image *t_tile(int w, int h, uint32_t seed, uint32_t a, uint32_t b, float contrast, int cell)
{
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float n = nz(seed, x, y, w, h, cell), n2 = nz(seed + 5u, x, y, w, h, 2);
            put(im, x, y, sh(mx(a, b, n), 1.0f - contrast + contrast * 2.0f * n2));
        }
    return im;
}
/* snow with blue shadows and sparkle, or ice with white veins */
static PG_Image *t_snow(uint32_t seed, uint32_t hi, uint32_t lo)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float n = nz(seed, x, y, 32, 32, 6), n2 = nz(seed + 2u, x, y, 32, 32, 2);
            uint32_t c = mx(lo, hi, 0.45f + 0.9f * (n - 0.5f) + 0.25f * (n2 - 0.5f));
            if (hf(seed + (uint32_t)(x * 13 + y * 29)) < 0.012f) c = 0xFFFFFFFFu;
            put(im, x, y, c);
        }
    return im;
}
static PG_Image *t_ice(uint32_t seed, uint32_t deep, uint32_t pale)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float n = nz(seed, x, y * 2, 32, 32, 8), n2 = nz(seed + 4u, x * 3, y, 32, 32, 3);
            uint32_t c = mx(deep, pale, n * 0.8f);
            c = sh(c, 0.82f + 0.3f * n2);
            if (n2 > 0.72f) c = mx(c, 0xFFFFFFFFu, 0.45f);                           /* white veins */
            if (y > 24 && n > 0.45f) c = mx(c, deep, 0.35f);
            put(im, x, y, c);
        }
    return im;
}
/* stripes red/white for delineator posts and kerbs */
static PG_Image *t_redwhite(void)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, ((y / 5) & 1) ? 0xFFE4E4E8u : 0xFFD02424u);
    return im;
}
/* a soft cut-out puff (alpha): steam, ash cloud */
static PG_Image *t_puff(uint32_t seed, uint32_t col, float dens)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = ((float)x - 32.0f) / 32.0f, dy = ((float)y - 34.0f) / 30.0f, d = sqrtf(dx * dx + dy * dy * 1.2f);
            float n = nz(seed, x, y, 64, 64, 5), n2 = nz(seed + 1u, x * 2, y * 2, 64, 64, 3);
            float v = (1.0f - d) + 0.55f * (n - 0.5f) + 0.2f * (n2 - 0.5f);
            /* a soft puff: the rim dissolves through an ordered dither (the texture is alpha-tested, so a hard threshold read as a white cardboard cut-out) and
             * the colour darkens toward the rim, so the puff has a core and a volume */
            static const float B4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
            float a = (v - (1.0f - dens)) / 0.5f;
            a = a < 0 ? 0 : a > 1 ? 1 : a;
            if (a > (B4[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.0f) put(im, x, y, sh(mx(col, 0xFFFFFFFFu, n2 * 0.5f * a), 0.62f + 0.3f * a + 0.2f * n));
        }
    return im;
}
/* timber wall with a shuttered, warm window in the middle of every tile (64 x 32 = 8 m x 4 m) */
static void win_hole(PG_Image *im, int x, int y, int w, int h, uint32_t lit, uint32_t frame, uint32_t seed)
{
    float r = hf(seed);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float g = 0.7f + 0.3f * (1.0f - (float)j / (float)h);
            uint32_t c = r < 0.62f ? sh(lit, g * (0.9f + 0.15f * hf(seed + (uint32_t)(i * 5 + j)))) : mx(0xFF1C2630u, 0xFF6B8AA8u, 1.0f - (float)j / (float)h);
            put(im, x + i, y + j, c);
        }
    if (w >= 6 && h >= 6) { rct(im, x + w / 2, y, 1, h, sh(frame, 0.8f)); rct(im, x, y + h / 2, w, 1, sh(frame, 0.8f)); }
    for (int i = -1; i <= w; i++) { put(im, x + i, y - 1, sh(frame, 0.6f)); put(im, x + i, y + h, frame); }
    for (int j = 0; j < h; j++) { put(im, x - 1, y + j, sh(frame, 0.8f)); put(im, x + w, y + j, sh(frame, 0.8f)); }
}
static PG_Image *t_logwall(uint32_t seed, uint32_t wood, uint32_t lit, uint32_t trim, uint32_t shutter, int windows)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float n = nz(seed, x * 3, y, 64, 32, 3);
            uint32_t c = sh(wood, 0.72f + 0.5f * n);
            int row = y % 5;
            if (row == 4) c = sh(c, 0.55f);                                      /* gap between logs */
            else if (row == 0) c = sh(c, 1.12f);
            put(im, x, y, c);
        }
    if (windows) for (int k = 0; k < 2; k++) {
        int x0 = 6 + k * 32, y0 = 8;
        rct(im, x0 - 3, y0 - 1, 3, 11, shutter); rct(im, x0 + 14, y0 - 1, 3, 11, shutter);       /* shutters */
        win_hole(im, x0, y0, 14, 11, lit, trim, seed + (uint32_t)k * 17u);
        rct(im, x0 - 2, y0 + 12, 18, 3, sh(trim, 0.8f));                                          /* flower box */
        for (int i = 0; i < 16; i += 2) put(im, x0 - 1 + i, y0 + 11, 0xFFD04060u);
    }
    return im;
}
/* a stone ground floor: ashlar courses and two lit windows */
static PG_Image *t_stonefront(uint32_t seed, uint32_t stone, uint32_t lit, uint32_t trim)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 6, off = (row & 1) ? 6 : 0;
            float n = nz(seed, x, y, 64, 32, 3);
            uint32_t c = sh(stone, 0.7f + 0.5f * n + 0.06f * (float)((x + off) / 12 % 3));
            if ((y % 6) == 5 || ((x + off) % 12) == 11) c = sh(c, 0.6f);
            put(im, x, y, c);
        }
    for (int k = 0; k < 2; k++) win_hole(im, 6 + k * 32, 12, 16, 13, lit, trim, seed + 5u + (uint32_t)k * 19u);
    return im;
}
static PG_Image *t_door(uint32_t seed, uint32_t wood, uint32_t lit, uint32_t trim)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) put(im, x, y, sh(wood, 0.72f + 0.5f * nz(seed, x * 3, y, 64, 32, 3)));
    rct(im, 22, 6, 20, 26, sh(trim, 0.55f));                                                      /* the door in its frame */
    for (int j = 0; j < 26; j++) for (int i = 0; i < 20; i++) { if (i == 0 || i == 19 || j == 0) continue; put(im, 22 + i, 6 + j, sh(wood, 0.55f + 0.2f * ((i / 4) & 1))); }
    win_hole(im, 28, 10, 8, 8, lit, trim, seed + 2u);
    rct(im, 34, 22, 3, 2, 0xFFE0C060u);
    win_hole(im, 4, 12, 12, 10, lit, trim, seed + 3u); win_hole(im, 48, 12, 12, 10, lit, trim, seed + 4u);
    return im;
}
static PG_Image *t_roof(uint32_t seed, uint32_t base, uint32_t snow, float snowf)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float n = nz(seed, x, y, 32, 32, 4);
            uint32_t c = sh(base, 0.8f + 0.35f * n);
            if ((y % 6) == 5) c = sh(c, 0.62f);
            if (((x + (y / 6) * 5) % 8) == 7) c = sh(c, 0.82f);
            if (n + snowf * 0.8f > 0.95f) c = mx(snow, sh(snow, 0.85f), n);
            put(im, x, y, c);
        }
    return im;
}
static PG_Image *t_planks(uint32_t seed, uint32_t wood)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        uint32_t c = sh(wood, 0.7f + 0.55f * nz(seed, x * 4, y, 32, 32, 2));
        if (y % 8 == 7) c = sh(c, 0.45f);
        if ((x + (y / 8) * 11) % 32 == 0) c = sh(c, 0.6f);
        put(im, x, y, c);
    }
    return im;
}

/* ---------------------------------------------------------------- GLACIER PASS: ice blue, white, pink horizon, dark spruce */
void lf_paint_glacier(WLTex *lt, const WPal *p)
{
    (void)p;
    to_role(lt, KRF_NEEDLE, t_needle(101u, C(0x123628), C(0x1F4A38), C(0x2E6650), C(0xE6EEFA), 0.62f));
    uint32_t sand[4] = { C(0x5C6E86), C(0x7E90A8), C(0x46566E), C(0x8CA0B8) };
    to_role(lt, KRF_STRATA, t_strata(64, 32, 111u, sand, 4, 6, 0.30f, 1.0f, C(0xEEF4FF), 0.20f));
    uint32_t dark[4] = { C(0x3C4658), C(0x566478), C(0x2C3444), C(0x667690) };
    to_role(lt, KRF_STRATA2, t_strata(64, 32, 121u, dark, 4, 8, 0.35f, 1.0f, C(0xDCE8F8), 0.30f));
    to_role(lt, KRF_TOP, t_snow(131u, C(0xF4F8FF), C(0xB4C8E8)));
    to_role(lt, KR_SNOW, t_snow(141u, C(0xFAFCFF), C(0xA8C0E4)));
    to_role(lt, KR_ICE, t_ice(151u, C(0x2E78C0), C(0xA8DCFA)));
    to_role(lt, KR_ROCK, t_tile(32, 32, 161u, C(0x58667C), C(0x8896AC), 0.35f, 4));
    to_role(lt, KR_HAZARD, t_redwhite());
    to_role(lt, KRF_WOOD, t_planks(171u, C(0x7A5232)));
    to_role(lt, KRF_LOGWALL, t_logwall(181u, C(0x8A5A34), C(0xFFC870), C(0xE8DCC8), C(0x2C5A8A), 1));
    to_role(lt, KRF_WIN, t_stonefront(191u, C(0x8E8A86), C(0xFFC870), C(0xE8DCC8)));
    to_role(lt, KRF_WIN2, t_door(201u, C(0x8A5A34), C(0xFFC870), C(0xE8DCC8)));
    to_role(lt, KRF_ROOF, t_roof(211u, C(0x5A6470), C(0xF6FAFF), 0.55f));
    to_role(lt, KRF_MIST, t_puff(221u, C(0xE8F0FA), 0.45f));
}

/* LOCATION PAINTERS CONTINUE BELOW */
static PG_Image *t_beam(uint32_t seed, uint32_t col)           /* a soft vertical light shaft / net: alpha, brighter in the middle */
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = fabsf((float)x - 32.0f) / 32.0f, n = nz(seed, x, y * 2, 64, 64, 6);
            float a = (1.0f - dx) * (0.35f + 0.65f * (1.0f - (float)y / 63.0f)) + 0.3f * (n - 0.5f);
            if (a > 0.32f) put(im, x, y, sh(mx(col, 0xFFFFFFFFu, n * 0.5f), 0.8f + 0.4f * a));
        }
    return im;
}
static PG_Image *t_lava(uint32_t seed)                          /* black crust with slow orange seams */
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float n = nz(seed, x, y, 32, 32, 5), n2 = nz(seed + 3u, x * 2, y, 32, 32, 3);
            uint32_t c = mx(C(0xFF3A08), C(0xFFB030), n2);
            float crust = n + 0.35f * (n2 - 0.5f);
            if (crust > 0.58f) c = sh(mx(C(0x2A2024), C(0x4A4044), n2), 0.8f + 0.4f * n);
            put(im, x, y, c);
        }
    return im;
}

/* clean strata for big rock faces: wavy horizontal bands of clearly different value, a dark seam under each band, a light lip on top, short vertical cracks and
 * (optionally) glowing seams.  No stretched streaks: it is meant for faces that are tens of metres across. */
static PG_Image *t_bands(int w, int h, uint32_t seed, const uint32_t *bands, int nb, int bandh, uint32_t vein, float veinf)
{
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int wob = (int)(nz(seed, x * 2, 0, w, h, 8) * 3.0f + nz(seed + 5u, x, 1, w, h, 3) * 1.4f);
            int yy = y + wob, r = yy / bandh, k = yy % bandh;
            int bi = (int)(hf(seed + (uint32_t)(r * 7 + 3)) * (float)nb) % nb;
            uint32_t c = bands[bi];
            float fy = (float)k / (float)bandh;
            c = sh(c, 1.10f - 0.24f * fy);                                           /* lit lip on top, shade at the foot */
            c = sh(c, 0.94f + 0.12f * nz(seed + 9u, x, y, w, h, 2));                  /* fine grain */
            if (k == 0) c = sh(c, 1.18f);
            if (k == bandh - 1) c = sh(c, 0.68f);                                     /* the dark seam */
            if (k > 0 && k < bandh - 1 && hf(seed + (uint32_t)(x * 131 + r * 17)) < 0.07f) c = sh(c, 0.70f);   /* a crack down this band */
            if (vein && ((k == bandh - 1 && nz(seed + 13u, x, r, w, h, 5) > 1.0f - veinf * 0.9f) ||
                         (k > 0 && hf(seed + (uint32_t)(x * 131 + r * 17)) < 0.012f * veinf * 5.0f)))
                c = mx(c, vein, 0.6f);
            put(im, x, y, c);
        }
    return im;
}
/* sedimentary strata, not masonry: horizontal beds of very different thickness (3 to 10 px) whose colours step gradually through the palette, wavy bed
 * boundaries, a lit lip on every hard bed and a dark undercut below it (soft beds sit back in shade), long thin vertical joints that run through several beds,
 * a few dark crevices and soft grain.  Wraps in both directions, so stacked tiles never show a seam. */
static PG_Image *t_strata2(int w, int h, uint32_t seed, const uint32_t *pal, int np)
{
    enum { MAXB = 24 };
    int top[MAXB + 1], nb = 0, y = 0;
    float hard[MAXB], tone[MAXB]; int col[MAXB];
    int ci = (int)(hf(seed) * (float)np);
    while (y < h && nb < MAXB) {
        int bh = 3 + (int)(hf(seed + 3u + (uint32_t)nb * 7u) * 7.99f);
        if (y + bh > h || h - (y + bh) < 3) bh = h - y;
        top[nb] = y; hard[nb] = hf(seed + 11u + (uint32_t)nb * 5u); tone[nb] = 0.9f + 0.2f * hf(seed + 17u + (uint32_t)nb);
        ci = (ci + 1 + (int)(hf(seed + 23u + (uint32_t)nb) * 2.0f)) % np; col[nb] = ci;
        y += bh; nb++;
    }
    top[nb] = h;
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int py = 0; py < h; py++)
        for (int px = 0; px < w; px++) {
            float wob = (nz(seed + 2u, px * 2, 0, w, h, 12) - 0.5f) * 2.4f + (nz(seed + 6u, px, 1, w, h, 5) - 0.5f) * 0.7f;
            int yy = ((int)floorf((float)py + wob) % h + h) % h;
            int b = 0;
            while (b + 1 < nb && yy >= top[b + 1]) b++;
            int bh = top[b + 1] - top[b], k = yy - top[b];
            uint32_t c = pal[col[b]];
            c = sh(c, tone[b] * (hard[b] > 0.55f ? 1.06f : 0.88f));
            float fy = (float)k / (float)(bh > 1 ? bh - 1 : 1);
            c = sh(c, 1.08f - 0.18f * fy);
            if (k == 0) c = sh(c, hard[b] > 0.55f ? 1.22f : 1.08f);                  /* lit lip */
            if (k >= bh - 1) c = sh(c, 0.60f);                                       /* undercut shadow */
            else if (k >= bh - 2 && hard[b] > 0.55f) c = sh(c, 0.80f);
            c = sh(c, 0.93f + 0.14f * nz(seed + 9u, px, py, w, h, 2));              /* grain */
            /* joints: one pixel wide, running through several beds, broken by gaps; a few per tile */
            if (hf(seed + 41u + (uint32_t)px * 13u) < 0.075f && nz(seed + 33u + (uint32_t)px, 0, py, w, h, 9) > 0.30f && k > 0) c = sh(c, 0.50f);
            if (nz(seed + 51u, px, py, w, h, 6) > 0.86f) c = sh(c, 0.66f);           /* crevice pocket */
            put(im, px, py, c);
        }
    return im;
}
/* a fluted wall: built to be stretched tall (terrain cuts and cliffs map one tile over tens of metres of height): smooth vertical flutes in two tones, a gentle
 * light-to-dark fall, a few dark varnish stripes and one pale band.  No fine noise, so big close-up texels read as soft tone changes. */
static PG_Image *t_flute(int w, int h, uint32_t seed, const uint32_t *c4)
{
    PG_Image *im = pg_img_new(w, h, 0xFF000000u);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float n = nz(seed, x, 0, w, h, 6), n2 = nz(seed + 3u, x, y, w, h, 16);
            uint32_t c = mx(c4[0], c4[1], n);
            c = sh(c, 1.10f - 0.24f * (float)y / (float)h);
            c = sh(c, 0.96f + 0.08f * n2);
            if (hf(seed + (uint32_t)(x * 17)) < 0.09f) c = sh(c, 0.80f);
            if (y % 32 < 3) c = mx(c, c4[3], 0.35f);
            if (y % 32 == 3) c = sh(c, 0.82f);
            put(im, x, y, c);
        }
    return im;
}
/* a lava surface: mostly glowing orange and yellow, with dark crust plates drifting on it.  crust = share of black plate */
static PG_Image *t_lavafield(uint32_t seed, float crust)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = nz(seed, x, y, 64, 64, 10), n2 = nz(seed + 3u, x * 2, y, 64, 64, 4), n3 = nz(seed + 6u, x, y, 64, 64, 2);
            uint32_t c = mx(C(0xFF4A0C), C(0xFFD040), n2 * 0.9f);
            c = sh(c, 0.85f + 0.3f * n3);
            float plate = n + 0.3f * (n2 - 0.5f);
            if (plate > 1.0f - crust) c = sh(mx(C(0x2A2024), C(0x5A4A48), n3), 0.8f + 0.4f * n2);
            else if (plate > 1.0f - crust - 0.06f) c = mx(c, C(0xFFEE90), 0.6f);       /* hot rim round every plate */
            put(im, x, y, c);
        }
    return im;
}

/* ---------------------------------------------------------------- ground sheets: the stock ground materials (grass, hill, forest, rock, cut, cliff, sand,
 * pavement, valley, water) repainted for a location whose land is not green.  Three of the four 128 x 128 ground sheets hold them; sheet 2 (snow, gravel, dam)
 * stays stock.  Layout = world_tex_env.c order: [GRASS FOREST ROCK CUT] [CLIFF HILL SAND PAVE] [- - - -] [VALLEY WATER SEA CITY]. */
typedef struct {
    uint32_t grass[2], forest[2], hill[2], sand[2], pave[2], valley[2], water[2];
    uint32_t rock[4], cut[4], cliff[4];
    float    speck;                                           /* share of dark pebbles / scrub dots on the soft materials */
    int      clean;                                           /* 1 = rock / cut / cliff are clean wavy bands (t_bands) */
    uint32_t vein;                                            /* glowing seam colour in those bands (0 = none) */
    float    lava;                                            /* > 0: valley and water are lava fields with this share of crust */
} LFGround;
static void speckle64(PG_Image *im, uint32_t seed, uint32_t col, float dens)
{
    for (int i = 0; i < 64 * 64; i++)
        if (hf(seed + (uint32_t)i) < dens) put(im, i & 63, i >> 6, mx(im->px[i], col, 0.6f));
}
static void ground_sheet(int sheet, PG_Image *a, PG_Image *b, PG_Image *c, PG_Image *d)
{
    PG_Image *s = pg_img_new(128, 128, 0xFF000000u), *t[4] = { a, b, c, d };
    for (int k = 0; k < 4; k++) {
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) s->px[((k >> 1) * 64 + y) * 128 + (k & 1) * 64 + x] = t[k]->px[y * 64 + x];
        pg_img_free(t[k]);
    }
    pg_img_ps1(s);
    w2_override(sheet, pg3d_texture(s));
    pg_img_free(s);
}
static void lf_ground(uint32_t seed, const LFGround *g)
{
    PG_Image *grass = t_tile(64, 64, seed + 1u, g->grass[0], g->grass[1], 0.30f, 8);
    speckle64(grass, seed + 11u, sh(g->grass[0], 0.6f), g->speck);
    PG_Image *forest = t_tile(64, 64, seed + 2u, g->forest[0], g->forest[1], 0.34f, 8);
    speckle64(forest, seed + 12u, sh(g->forest[0], 0.55f), g->speck * 1.4f);
    PG_Image *rock = g->clean ? t_bands(64, 64, seed + 3u, g->rock, 4, 8, g->vein, 0.16f) : t_strata(64, 64, seed + 3u, g->rock, 4, 9, 0.30f, 1.0f, g->rock[0], 0.0f);
    PG_Image *cut = g->clean == 2 ? t_flute(64, 64, seed + 4u, g->cut) : g->clean ? t_bands(64, 64, seed + 4u, g->cut, 4, 8, g->vein, 0.16f) : t_strata(64, 64, seed + 4u, g->cut, 4, 7, 0.36f, 1.0f, g->cut[0], 0.0f);
    ground_sheet(0, grass, forest, rock, cut);
    PG_Image *cliff = g->clean == 2 ? t_flute(64, 64, seed + 5u, g->cliff) : g->clean ? t_bands(64, 64, seed + 5u, g->cliff, 4, 8, g->vein, 0.16f) : t_strata(64, 64, seed + 5u, g->cliff, 4, 8, 0.34f, 1.0f, g->cliff[0], 0.0f);
    PG_Image *hill = t_tile(64, 64, seed + 6u, g->hill[0], g->hill[1], 0.32f, 8);
    speckle64(hill, seed + 16u, sh(g->hill[0], 0.6f), g->speck);
    PG_Image *sand = t_tile(64, 64, seed + 7u, g->sand[0], g->sand[1], 0.22f, 8);
    for (int y = 0; y < 64; y += 4) for (int x = 0; x < 64; x++) put(sand, x, y + (int)(1.4f * sinf((float)x * 0.19f)), sh(sand->px[(y & 63) * 64 + x], 0.9f));
    PG_Image *pave = t_tile(64, 64, seed + 8u, g->pave[0], g->pave[1], 0.28f, 8);
    ground_sheet(1, cliff, hill, sand, pave);
    PG_Image *valley = t_tile(64, 64, seed + 9u, g->valley[0], g->valley[1], 0.30f, 16);
    speckle64(valley, seed + 19u, sh(g->valley[0], 0.6f), g->speck);
    PG_Image *water = t_tile(64, 64, seed + 10u, g->water[0], g->water[1], 0.26f, 6);
    PG_Image *sea = t_tile(64, 64, seed + 20u, g->water[0], g->water[1], 0.26f, 6);
    if (g->lava > 0.0f) {
        pg_img_free(valley); pg_img_free(water); pg_img_free(sea);
        valley = t_lavafield(seed + 9u, g->lava + 0.12f); water = t_lavafield(seed + 10u, g->lava); sea = t_lavafield(seed + 20u, g->lava * 0.7f);
    }
    PG_Image *city = t_tile(64, 64, seed + 21u, g->pave[0], g->pave[1], 0.28f, 8);
    ground_sheet(3, valley, water, sea, city);
}

/* ---------------------------------------------------------------- FJORD SHELF: slate, deep teal, moss, red-painted boards, orange buoys */
void lf_paint_fjord(WLTex *lt, const WPal *p)
{
    (void)p;
    to_role(lt, KRF_NEEDLE, t_needle(301u, C(0x10281C), C(0x1A3F2C), C(0x2A5C3C), C(0xC8D4DC), 0.0f));
    /* round 3: grey-blue slate in beds of different heights with vertical joints and dark crevices, and a snow ledge in the pile */
    uint32_t sl[6] = { C(0x66788C), C(0x8498AC), C(0x4E5E70), C(0x76889A), C(0xE2EAF2), C(0x5A6C80) };
    to_role(lt, KRF_STRATA, t_strata2(64, 32, 311u, sl, 6));
    uint32_t wet[6] = { C(0x44566A), C(0x5C7084), C(0x364658), C(0x506478), C(0xC8D6E4), C(0x3E5064) };
    to_role(lt, KRF_STRATA2, t_strata2(64, 32, 321u, wet, 6));
    to_role(lt, KRF_TOP, t_tile(32, 32, 331u, C(0x3C5A2C), C(0x6C8A4A), 0.35f, 4));
    to_role(lt, KR_SNOW, t_snow(341u, C(0xD8E0E6), C(0x8C9CA8)));
    to_role(lt, KR_ROCK, t_tile(32, 32, 361u, C(0x48545E), C(0x7C8A94), 0.35f, 4));
    to_role(lt, KR_HAZARD, t_redwhite());
    to_role(lt, KRF_WOOD, t_planks(371u, C(0x6A5C4C)));
    to_role(lt, KRF_LOGWALL, t_logwall(381u, C(0x9A3A2C), C(0xFFC870), C(0xEEE4D0), C(0x2C4A5A), 1));
    to_role(lt, KRF_WIN, t_stonefront(391u, C(0x6C7480), C(0xFFC870), C(0xE0DCD0)));
    to_role(lt, KRF_WIN2, t_door(401u, C(0x9A3A2C), C(0xFFC870), C(0xEEE4D0)));
    to_role(lt, KRF_ROOF, t_roof(411u, C(0x3C464E), C(0xB8C4CC), 0.0f));
    to_role(lt, KRF_MIST, t_puff(421u, C(0xD8E2E6), 0.5f));
}

/* ---------------------------------------------------------------- REDROCK CANYON: red, orange, cream sandstone; silver boards; rust */
void lf_paint_redrock(WLTex *lt, const WPal *p)
{
    (void)p;
    static const LFGround gd = {
        .grass = { 0xC89C62, 0xE4C890 }, .forest = { 0xA8683C, 0xC88A58 }, .hill = { 0xB4623A, 0xE09A60 }, .sand = { 0xD8B07A, 0xF0D8A4 },
        .pave = { 0x7A6A5C, 0xA89684 }, .valley = { 0xC48458, 0xE8B88A }, .water = { 0x2A6C8C, 0x5CA8C4 },
        .rock = { 0xC85A30, 0xE08A50, 0x9A3E26, 0xF0B678 }, .cut = { 0xB85430, 0xD88048, 0x8A3A24, 0xF0B88A },
        .cliff = { 0xA04A2A, 0xC06A3A, 0x7A3A24, 0xE0A070 }, .speck = 0.05f, .clean = 2,
    };
    uint32_t g2[3][2]; (void)g2;
    LFGround g = gd;
    for (int i = 0; i < 2; i++) { g.grass[i] = C(gd.grass[i]); g.forest[i] = C(gd.forest[i]); g.hill[i] = C(gd.hill[i]); g.sand[i] = C(gd.sand[i]);
        g.pave[i] = C(gd.pave[i]); g.valley[i] = C(gd.valley[i]); g.water[i] = C(gd.water[i]); }
    for (int i = 0; i < 4; i++) { g.rock[i] = C(gd.rock[i]); g.cut[i] = C(gd.cut[i]); g.cliff[i] = C(gd.cliff[i]); }
    lf_ground(5001u, &g);
    to_role(lt, KRF_NEEDLE, t_needle(501u, C(0x4A5A30), C(0x6E7E44), C(0x94A25C), C(0xD8C8A0), 0.0f));
    uint32_t rd[5] = { C(0xC85A30), C(0xE08A50), C(0x9A3E26), C(0xF0B678), C(0xB04A2A) };
    to_role(lt, KRF_STRATA, t_strata2(64, 32, 511u, rd, 5));
    uint32_t dr[4] = { C(0x6A2C1C), C(0x84402A), C(0x522418), C(0x9C5434) };
    to_role(lt, KRF_STRATA2, t_strata2(64, 32, 521u, dr, 4));
    to_role(lt, KRF_TOP, t_tile(32, 32, 531u, C(0xE4C08A), C(0xC89A64), 0.3f, 5));
    to_role(lt, KR_SNOW, t_tile(32, 32, 541u, C(0xF0DCB8), C(0xD4B888), 0.25f, 4));
    to_role(lt, KR_ROCK, t_tile(32, 32, 561u, C(0x9A4A2C), C(0xC8703E), 0.35f, 4));
    to_role(lt, KR_HAZARD, t_redwhite());
    to_role(lt, KRF_WOOD, t_planks(571u, C(0x8A7A66)));
    to_role(lt, KRF_LOGWALL, t_logwall(581u, C(0x9A8468), C(0x2A2018), C(0xD8C8A8), C(0x5A4A3A), 1));
    to_role(lt, KRF_WIN, t_stonefront(591u, C(0xB89870), C(0x2A2018), C(0xD8C8A8)));
    to_role(lt, KRF_WIN2, t_door(601u, C(0x8A7458), C(0x2A2018), C(0xD8C8A8)));
    to_role(lt, KRF_ROOF, t_roof(611u, C(0x9A5A3A), C(0xB8764A), 0.0f));
    to_role(lt, KRF_MIST, t_puff(621u, C(0xF0DCC0), 0.5f));
    to_role(lt, KRF_BEAM, t_beam(631u, C(0xFFE8B0)));
}

/* ---------------------------------------------------------------- RAINFOREST SPUR: deep green, wet bark, moss, lantern yellow */
void lf_paint_rainforest(WLTex *lt, const WPal *p)
{
    (void)p;
    static const LFGround gd = {
        .grass = { 0x3E7A34, 0x78B050 }, .forest = { 0x2A5A2A, 0x4C8A3C }, .hill = { 0x4C7C3A, 0x8AA860 }, .sand = { 0x9C8A64, 0xC8B488 },
        .pave = { 0x6A5A48, 0x948068 }, .valley = { 0x2C5A34, 0x58884A }, .water = { 0x2C6A58, 0x5CA890 },
        .rock = { 0x5A6858, 0x7E9078, 0x3E4E40, 0x90A488 }, .cut = { 0x5C5446, 0x7C705C, 0x42392E, 0x92846C },
        .cliff = { 0x4E6458, 0x6C8A74, 0x364A40, 0x84A08C }, .speck = 0.10f, .clean = 1,
    };
    LFGround g = gd;
    for (int i = 0; i < 2; i++) { g.grass[i] = C(gd.grass[i]); g.forest[i] = C(gd.forest[i]); g.hill[i] = C(gd.hill[i]); g.sand[i] = C(gd.sand[i]);
        g.pave[i] = C(gd.pave[i]); g.valley[i] = C(gd.valley[i]); g.water[i] = C(gd.water[i]); }
    for (int i = 0; i < 4; i++) { g.rock[i] = C(gd.rock[i]); g.cut[i] = C(gd.cut[i]); g.cliff[i] = C(gd.cliff[i]); }
    lf_ground(7001u, &g);
    to_role(lt, KRF_NEEDLE, t_leaf(701u, C(0x145A2C), C(0x2C8A40), C(0x78C858)));
    to_role(lt, KRF_LEAF, t_foliage(711u, C(0x0E4A24), C(0x2E8038), C(0x66BC48), C(0xB8F078)));
    uint32_t wt[4] = { C(0x607060), C(0x7E9078), C(0x465648), C(0x90A488) };
    to_role(lt, KRF_STRATA, t_bands(64, 32, 721u, wt, 4, 7, C(0x4C9A3C), 0.0f));
    uint32_t wt2[4] = { C(0x44564A), C(0x586C5C), C(0x34443A), C(0x6C8470) };
    to_role(lt, KRF_STRATA2, t_bands(64, 32, 731u, wt2, 4, 8, C(0x3C8A34), 0.0f));
    to_role(lt, KRF_TOP, t_tile(32, 32, 741u, C(0x3C7A34), C(0x74B050), 0.35f, 4));
    to_role(lt, KR_BARK, t_bark(751u, C(0x2A1C14), C(0x5A4230), C(0x8C6A48), C(0x4C8A3C)));
    to_role(lt, KR_ROCK, t_tile(32, 32, 761u, C(0x58685C), C(0x8CA090), 0.35f, 4));
    to_role(lt, KR_HAZARD, t_redwhite());
    to_role(lt, KRF_WOOD, t_planks(771u, C(0x8A6238)));
    to_role(lt, KRF_LOGWALL, t_logwall(781u, C(0x8A5A32), C(0xFFD070), C(0xEADCB0), C(0x2C6A44), 1));
    to_role(lt, KRF_WIN, t_stonefront(791u, C(0x8A9484), C(0xFFD070), C(0xE0DCC0)));
    to_role(lt, KRF_WIN2, t_door(801u, C(0x8A5A32), C(0xFFD070), C(0xEADCB0)));
    to_role(lt, KRF_ROOF, t_roof(811u, C(0x6A8A52), C(0x9ABC7A), 0.15f));
    to_role(lt, KRF_MIST, t_puff(821u, C(0xE8F0EC), 0.55f));
    to_role(lt, KRF_BEAM, t_puff(831u, C(0xE8F0E8), 0.5f));
}

/* ---------------------------------------------------------------- CINDER RIM: black basalt, ember seams, ash, steel blue, red-lit glass */
void lf_paint_cinder(WLTex *lt, const WPal *p)
{
    (void)p;
    static const LFGround gd = {
        .grass = { 0x6A605C, 0x948880 }, .forest = { 0x4A4044, 0x70646A }, .hill = { 0x74665E, 0xA08C80 }, .sand = { 0x8E8278, 0xB8A898 },
        .pave = { 0x4A4A56, 0x6E6E7C }, .valley = { 0x241E20, 0x4A3430 }, .water = { 0x182A44, 0x3C5C80 },
        .rock = { 0x6C5A64, 0x8C7680, 0x50424E, 0xA8909A }, .cut = { 0x70585A, 0x947A76, 0x544244, 0xAA9088 },
        .cliff = { 0x5E5470, 0x7C7090, 0x463E58, 0x9488A8 }, .speck = 0.06f, .clean = 1, .vein = 0xFF7A20, .lava = 0.30f,
    };
    LFGround g = gd;
    for (int i = 0; i < 2; i++) { g.grass[i] = C(gd.grass[i]); g.forest[i] = C(gd.forest[i]); g.hill[i] = C(gd.hill[i]); g.sand[i] = C(gd.sand[i]);
        g.pave[i] = C(gd.pave[i]); g.valley[i] = C(gd.valley[i]); g.water[i] = C(gd.water[i]); }
    for (int i = 0; i < 4; i++) { g.rock[i] = C(gd.rock[i]); g.cut[i] = C(gd.cut[i]); g.cliff[i] = C(gd.cliff[i]); }
    g.vein = C(gd.vein);
    lf_ground(8001u, &g);
    to_role(lt, KRF_NEEDLE, t_needle(901u, C(0x24201E), C(0x4A4038), C(0x70625A), C(0x9A9298), 0.0f));
    uint32_t bs[4] = { C(0x6C5A64), C(0x8C7680), C(0x50424E), C(0xA8909A) };
    to_role(lt, KRF_STRATA, t_bands(64, 32, 911u, bs, 4, 6, C(0xFF7A20), 0.5f));
    uint32_t bs2[4] = { C(0x5E5470), C(0x7C7090), C(0x463E58), C(0x9488A8) };
    to_role(lt, KRF_STRATA2, t_bands(64, 32, 921u, bs2, 4, 7, C(0xFF5A18), 0.4f));
    to_role(lt, KRF_TOP, t_tile(32, 32, 931u, C(0x8A7C78), C(0x5A4E50), 0.35f, 5));
    to_role(lt, KR_SNOW, t_tile(32, 32, 941u, C(0x9A9298), C(0x62585E), 0.3f, 4));
    to_role(lt, KR_LAVA, t_lava(951u));
    to_role(lt, KR_ROCK, t_bands(32, 32, 961u, bs, 4, 6, C(0xFF7A20), 0.4f));
    to_role(lt, KR_HAZARD, t_redwhite());
    to_role(lt, KRF_WOOD, t_planks(971u, C(0x6A5A4C)));
    to_role(lt, KRF_LOGWALL, t_logwall(981u, C(0x5C6A82), C(0xFFB868), C(0xD8E0F0), C(0x3A4A64), 1));
    to_role(lt, KRF_WIN, t_stonefront(991u, C(0x6C7088), C(0xFFA050), C(0xD8E0F0)));
    to_role(lt, KRF_WIN2, t_door(1001u, C(0x5C6A82), C(0xFFB868), C(0xD8E0F0)));
    to_role(lt, KRF_ROOF, t_roof(1011u, C(0x4C5060), C(0x8A8A9A), 0.2f));
    to_role(lt, KRF_MIST, t_puff(1021u, C(0xF0E8E4), 0.5f));
    to_role(lt, KRF_BEAM, t_puff(1031u, C(0x7A6A70), 0.6f));
}

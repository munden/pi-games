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
            if (v > 1.0f - dens) put(im, x, y, sh(mx(col, 0xFFFFFFFFu, n2 * 0.5f), 0.7f + 0.4f * n));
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

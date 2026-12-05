/* world_ltex2.c - the round-two kit sheets: nature C (birch, jungle, dead tree, cactus cards) and the feature sheet (snow, ice, lava,
 * waterfall, tank steel, runway asphalt, farm field, glint, canyon strata, ship hull, train side, barn wood).  Painted from the same
 * palette as the first six sheets; called from lt_paint (world_ltex.c).  Original art, no words, no logos. */
#include "loc.h"

static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }
static float chn(uint32_t c, int sh) { return (float)((c >> sh) & 255u); }
static uint32_t ucol(float r, float g, float b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return PG_ARGB(255, (int)r, (int)g, (int)b);
}
static uint32_t shd(uint32_t c, float k) { return ucol(chn(c, 16) * k, chn(c, 8) * k, chn(c, 0) * k); }
static void put(PG_Image *im, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = c; }
static void rct(PG_Image *im, int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(im, i, j, c); }
static float nz(uint32_t seed, int x, int y, int w, int h, int cell) { return w_tnoise(seed, x, y, w, h, cell); }

static void blob(PG_Image *im, float cx, float cy, float r, uint32_t seed, uint32_t dark, uint32_t mid, uint32_t light)
{
    for (int y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; y++)
        for (int x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; x++) {
            float dx = (float)x - cx, dy = (float)y - cy, d = sqrtf(dx * dx + dy * dy);
            if (d > r + 0.8f * sinf((float)(x * 3 + y * 5) * 0.9f + (float)seed)) continue;
            float lit = (-dx * 0.5f - dy * 0.8f) / (r + 1.0f);
            float n = w_hf(seed + (uint32_t)(y * 131 + x));
            put(im, x, y, shd(lit > 0.25f ? light : lit > -0.2f ? mid : dark, 0.88f + 0.24f * n));
        }
}
static void line(PG_Image *im, float x0, float y0, float x1, float y1, int w, uint32_t c)
{
    int n = (int)(fabsf(x1 - x0) + fabsf(y1 - y0)) + 1;
    for (int i = 0; i <= n; i++) { float t = (float)i / (float)n; for (int k = 0; k < w; k++) put(im, (int)(x0 + (x1 - x0) * t) + k, (int)(y0 + (y1 - y0) * t), c); }
}

/* ---------------------------------------------------------------- cards (64 x 64, alpha) */
PG_Image *lt2_birch(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 20; y < 64; y++) for (int x = 29; x < 34; x++) {                       /* white trunk with dark marks */
        uint32_t c = shd(0xFFEFEAE0u, 0.85f + 0.2f * (float)(x - 29) / 5.0f);
        if (w_hf(7300u + (uint32_t)(y * 7 + x)) < 0.12f) c = 0xFF302C28u;
        put(im, x, y, c);
    }
    uint32_t d = rgb(p->leaf[0]), m = lt_mix(rgb(p->leaf[1]), 0xFFE8D860u, 0.45f), l = lt_mix(rgb(p->leaf[2]), 0xFFF0E070u, 0.5f);
    blob(im, 32, 22, 15, 21, d, m, l); blob(im, 20, 30, 10, 23, d, m, l); blob(im, 44, 28, 11, 25, d, m, l); blob(im, 32, 12, 9, 27, d, m, l);
    return im;
}
PG_Image *lt2_jungle(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    uint32_t d = shd(rgb(p->leaf[0]), 0.7f), m = shd(rgb(p->leaf[1]), 0.85f), l = rgb(p->leaf[2]);
    rct(im, 28, 34, 7, 30, shd(rgb(p->bark), 0.8f)); line(im, 28, 62, 22, 56, 3, shd(rgb(p->bark), 0.7f)); line(im, 35, 62, 42, 56, 3, shd(rgb(p->bark), 0.7f));
    blob(im, 32, 22, 22, 31, d, m, l); blob(im, 14, 28, 12, 33, d, m, l); blob(im, 50, 28, 12, 35, d, m, l); blob(im, 32, 10, 12, 37, d, m, l);
    for (int k = 0; k < 8; k++) line(im, 10.0f + (float)k * 6.0f, 34, 10.0f + (float)k * 6.0f + 1, 34.0f + 10.0f * w_hf(7400u + (uint32_t)k), 1, shd(l, 0.8f));   /* hanging vines */
    return im;
}
PG_Image *lt2_dead(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    uint32_t b = lt_mix(rgb(p->bark), 0xFF9A9288u, 0.45f);
    for (int y = 14; y < 64; y++) for (int x = 29; x < 35; x++) put(im, x, y, shd(b, 0.8f + 0.25f * (float)(x - 29) / 5.0f));
    line(im, 31, 36, 14, 14, 2, b); line(im, 33, 28, 50, 8, 2, b); line(im, 32, 46, 48, 32, 2, b); line(im, 31, 22, 30, 4, 2, b);
    line(im, 20, 22, 10, 20, 1, b); line(im, 44, 18, 56, 20, 1, b); line(im, 40, 38, 52, 40, 1, b);
    return im;
}
PG_Image *lt2_cactus(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    uint32_t g = lt_mix(rgb(p->leaf[1]), 0xFF5C9A58u, 0.5f);
    for (int y = 6; y < 64; y++) for (int x = 27; x < 37; x++) put(im, x, y, shd(g, 0.7f + 0.4f * (float)((x - 27) % 5) / 5.0f));
    for (int y = 28; y < 44; y++) for (int x = 14; x < 21; x++) put(im, x, y, shd(g, 0.85f));
    for (int y = 40; y < 46; y++) for (int x = 14; x < 28; x++) put(im, x, y, shd(g, 0.85f));
    for (int y = 18; y < 38; y++) for (int x = 43; x < 50; x++) put(im, x, y, shd(g, 0.9f));
    for (int y = 34; y < 40; y++) for (int x = 36; x < 50; x++) put(im, x, y, shd(g, 0.9f));
    return im;
}

/* ---------------------------------------------------------------- feature sheet */
PG_Image *lt2_snow(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float n = nz(9100u, x, y, 32, 32, 4);
        put(im, x, y, ucol(236.0f + 18.0f * n - 20.0f * p->dusk, 242.0f + 12.0f * n - 20.0f * p->dusk, 252.0f - 20.0f * p->dusk));
    }
    return im;
}
PG_Image *lt2_ice(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float n = nz(9200u, x, y, 32, 32, 8), st = nz(9201u, x * 3, y, 32, 32, 2);
        uint32_t c = lt_mix(0xFF9CC8E8u, 0xFFE6F6FFu, n * 0.7f + st * 0.3f);
        put(im, x, y, shd(c, 1.0f - 0.35f * p->dusk));
    }
    for (int k = 0; k < 5; k++) line(im, (float)(w_hsh(9210u + (uint32_t)k) % 28u), 0, (float)(w_hsh(9220u + (uint32_t)k) % 28u), 31, 1, 0xFF5E94C0u);
    return im;
}
PG_Image *lt2_lava(const WPal *p)
{
    (void)p;
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float n = nz(9300u, x, y, 32, 32, 6) * 0.7f + nz(9301u, x, y, 32, 32, 2) * 0.3f;
        uint32_t c = n > 0.55f ? lt_mix(0xFFFF9A20u, 0xFFFFE070u, (n - 0.55f) * 2.5f) : lt_mix(0xFF3A1208u, 0xFFE05010u, n * 1.4f);
        put(im, x, y, c);
    }
    return im;
}
PG_Image *lt2_falls(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float n = nz(9400u + (uint32_t)(x & 3) * 5u, x * 2, y, 32, 32, 5) * 0.6f + w_hf(9410u + (uint32_t)x) * 0.4f;
        put(im, x, y, shd(lt_mix(rgb(p->water1), 0xFFF4FAFFu, 0.35f + 0.6f * n), 1.0f - 0.3f * p->dusk));
    }
    return im;
}
PG_Image *lt2_tank(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    uint32_t c = lt_mix(rgb(p->paint[0]), 0xFFFFFFFFu, 0.35f);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float band = (y % 11 == 10) ? 0.55f : 1.0f;
        float rust = nz(9500u, x, y, 32, 32, 5);
        put(im, x, y, shd(lt_mix(c, 0xFF8A5A3Au, rust > 0.7f ? 0.5f : 0.0f), band * (0.85f + 0.2f * (float)(x % 8) / 8.0f)));
    }
    return im;
}
PG_Image *lt2_asphalt(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(0xFF3A3C42u, 0.85f + 0.3f * nz(9600u, x, y, 32, 32, 2) - 0.2f * p->dusk));
    rct(im, 14, 2, 4, 12, 0xFFE8E4D8u); rct(im, 14, 18, 4, 12, 0xFFE8E4D8u);
    rct(im, 0, 0, 32, 1, 0xFFC8B040u);
    return im;
}
PG_Image *lt2_field(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    uint32_t a = lt_mix(rgb(p->leaf[1]), 0xFFC8B050u, 0.45f), b = lt_mix(rgb(p->leaf[0]), 0xFF7A6030u, 0.4f);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(((x / 4) & 1) ? a : b, 0.85f + 0.3f * nz(9700u, x, y, 32, 32, 3)));
    return im;
}
PG_Image *lt2_spark(void)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float dx = (float)(x - 16) / 16.0f, dy = (float)(y - 16) / 16.0f, d = sqrtf(dx * dx + dy * dy);
        float v = d < 1.0f ? (1.0f - d) * (1.0f - d) : 0.0f;
        float cross = fmaxf(0.0f, 1.0f - fabsf(dx) * 9.0f) * (1.0f - fabsf(dy)) + fmaxf(0.0f, 1.0f - fabsf(dy) * 9.0f) * (1.0f - fabsf(dx));
        v = fminf(1.0f, v + 0.6f * cross);
        put(im, x, y, ucol(255.0f * v, 245.0f * v, 220.0f * v));
    }
    return im;
}
PG_Image *lt2_canyon(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t a = lt_mix(rgb(p->rock), rgb(p->accent), 0.35f), b = shd(a, 0.62f), c = lt_mix(a, 0xFFE8C090u, 0.35f);
    for (int y = 0; y < 32; y++) {
        int band = (y / 5 + (int)(w_hsh(9800u + (uint32_t)(y / 5)) % 3u)) % 3;
        uint32_t base = band == 0 ? a : band == 1 ? b : c;
        for (int x = 0; x < 64; x++) put(im, x, y, shd(base, 0.85f + 0.3f * nz(9801u, x * 2, y, 64, 32, 4) - 0.18f * p->dusk));
    }
    return im;
}
PG_Image *lt2_hull(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t c = rgb(p->paint[1]);
    pg_img_gradient_v(im, 0, 0, 64, 32, shd(c, 0.95f), shd(c, 0.55f));
    rct(im, 0, 0, 64, 4, 0xFF202428u);
    rct(im, 0, 22, 64, 10, lt_mix(0xFF8C1C1Cu, c, 0.1f));                                  /* red anti-fouling band */
    for (int k = 0; k < 9; k++) rct(im, 3 + k * 7, 9, 3, 3, rgb(p->lit[0]));               /* lit portholes */
    for (int k = 0; k < 9; k++) rct(im, 3 + k * 7, 15, 3, 3, w_hf(9900u + (uint32_t)k) < 0.5f ? rgb(p->lit[1]) : shd(rgb(p->glass[1]), 0.8f));
    return im;
}
PG_Image *lt2_train(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t c = rgb(p->paint[3]);
    pg_img_gradient_v(im, 0, 0, 64, 32, lt_mix(c, 0xFFFFFFFFu, 0.1f), shd(c, 0.6f));
    for (int k = 0; k < 5; k++) { rct(im, 2 + k * 12, 6, 9, 9, rgb(p->lit[0])); rct(im, 2 + k * 12, 6, 9, 1, 0xFFE0E0E0u); }
    rct(im, 0, 18, 64, 3, rgb(p->accent)); rct(im, 0, 27, 64, 5, 0xFF1C1C20u);
    for (int k = 0; k < 5; k++) rct(im, 6 + k * 12, 27, 3, 5, 0xFF505058u);
    return im;
}
PG_Image *lt2_barn(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t c = lt_mix(rgb(p->wall[2]), 0xFF9A2A20u, 0.5f);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) put(im, x, y, shd(c, ((x % 6) == 5 ? 0.6f : 0.85f + 0.25f * w_hf(9950u + (uint32_t)(x / 6))) * (1.0f - 0.35f * p->dusk)));
    line(im, 20, 8, 44, 30, 2, 0xFFE8E0D0u); line(im, 44, 8, 20, 30, 2, 0xFFE8E0D0u);
    rct(im, 20, 8, 25, 2, 0xFFE8E0D0u); rct(im, 20, 30, 25, 2, 0xFFE8E0D0u); rct(im, 20, 8, 2, 24, 0xFFE8E0D0u); rct(im, 43, 8, 2, 24, 0xFFE8E0D0u);
    return im;
}
PG_Image *lt2_carcab(void)
{
    PG_Image *im = pg_img_new(64, 16, 0xFF000000u);
    rct(im, 0, 0, 64, 16, 0xFFE4E4E8u);
    rct(im, 3, 2, 26, 10, 0xFF1C2230u); rct(im, 33, 2, 28, 10, 0xFF1C2230u);               /* side windows (dark: the tint keeps them dark) */
    rct(im, 3, 2, 26, 2, 0xFF3C4660u); rct(im, 33, 2, 28, 2, 0xFF3C4660u);                  /* sky glint along the top */
    return im;
}

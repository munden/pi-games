/* world_tex_env.c - textures of everything beside the road, all painted once at init and 15-bit dithered:
 *   g[0..3]  sixteen 64 x 64 ground materials (grass, forest floor, rock, road cut, sea, ...), tileable
 *   tw[0..1] tree walls (pine, broadleaf) and low walls (hedge, fence, stone, railing) with alpha
 *   fa[0..2] six building facades, 64 x 128 (12 m x 24 m), lit windows
 *   sf       four shop fronts, 128 x 32 (12 m x 3.4 m)
 *   wp       props: awnings, hazard boards, gantry panel, dark glass
 *   bk, sky  backdrop strips: ridges, skylines, clouds, stars
 * Painted images are original; nothing here copies a real brand, sign or building.  Nothing runs per frame. */
#include "world.h"

float w_tnoise(uint32_t seed, int x, int y, int w, int h, int cell)
{
    int gw = w / cell, gh = h / cell;
    if (gw < 1) gw = 1;
    if (gh < 1) gh = 1;
    float fx = (float)x / (float)cell, fy = (float)y / (float)cell;
    int x0 = (int)fx, y0 = (int)fy;
    float tx = fx - (float)x0, ty = fy - (float)y0;
    tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
    int xa = x0 % gw, xb = (x0 + 1) % gw, ya = y0 % gh, yb = (y0 + 1) % gh;
    float a = w_hf(seed + (uint32_t)(xa * 977 + ya * 131)), b = w_hf(seed + (uint32_t)(xb * 977 + ya * 131));
    float c = w_hf(seed + (uint32_t)(xa * 977 + yb * 131)), d = w_hf(seed + (uint32_t)(xb * 977 + yb * 131));
    float top = a + (b - a) * tx, bot = c + (d - c) * tx;
    return top + (bot - top) * ty;
}

static struct { int x, y, w, h; } rg[W2_COUNT], rt[WT_COUNT], rf[WF_COUNT], rsf[WSF_COUNT], rwp[WP_COUNT], rk[WK_COUNT];
static int mat_sheet[W2_COUNT], mat_slot[W2_COUNT];
static int fac_sheet[WF_COUNT];
static int bk_sheet[WK_COUNT];
static PG_Tex tg[4], ttw[2], tfa[3], tsf, twp, tbk, tsk;

static BR_UV uvr(int x, int y, int w, int h)
{
    BR_UV u = { ((float)x + 0.5f) / 128.0f, ((float)y + 0.5f) / 128.0f, ((float)(x + w) - 0.5f) / 128.0f, ((float)(y + h) - 0.5f) / 128.0f };
    return u;
}
BR_UV w2_uv(int id) { id = id < 0 || id >= W2_COUNT ? 0 : id; return uvr(rg[id].x, rg[id].y, rg[id].w, rg[id].h); }
/* per-location ground sheets (region C): a location painter may replace a ground sheet after the atlas restore; cleared on every restore (lt_service) */
static PG_Tex tg_ov[4];
static int tg_ov_on[4];
void w2_override(int k, PG_Tex t) { k &= 3; tg_ov[k] = t; tg_ov_on[k] = 1; }
void w2_override_clear(void) { for (int k = 0; k < 4; k++) tg_ov_on[k] = 0; }
PG_Tex w2_sheet_tex(int k) { k &= 3; return tg_ov_on[k] ? tg_ov[k] : tg[k]; }
PG_Tex w2_tex(int id) { id = id < 0 || id >= W2_COUNT ? 0 : id; return w2_sheet_tex(mat_sheet[id]); }
int    w2_sheet(int id) { id = id < 0 || id >= W2_COUNT ? 0 : id; return mat_sheet[id]; }
BR_UV wt_uv(int id) { id = id < 0 || id >= WT_COUNT ? 0 : id; return uvr(rt[id].x, rt[id].y, rt[id].w, rt[id].h); }
PG_Tex wt_tex(int id) { return ttw[id < 0 || id >= WT_COUNT ? 0 : (id < WT_HEDGE ? 0 : 1)]; }
BR_UV wf_uv(int v) { v = v < 0 || v >= WF_COUNT ? 0 : v; return uvr(rf[v].x, rf[v].y, rf[v].w, rf[v].h); }
PG_Tex wf_tex(int v) { v = v < 0 || v >= WF_COUNT ? 0 : v; return tfa[fac_sheet[v]]; }
int    wf_sheet(int v) { v = v < 0 || v >= WF_COUNT ? 0 : v; return fac_sheet[v]; }
BR_UV wsf_uv(int v) { v = v < 0 || v >= WSF_COUNT ? 0 : v; return uvr(rsf[v].x, rsf[v].y, rsf[v].w, rsf[v].h); }
PG_Tex wsf_tex(void) { return tsf; }
BR_UV wp_uv(int id) { id = id < 0 || id >= WP_COUNT ? 0 : id; return uvr(rwp[id].x, rwp[id].y, rwp[id].w, rwp[id].h); }
PG_Tex wp_tex(void) { return twp; }
BR_UV wk_uv(int id) { id = id < 0 || id >= WK_COUNT ? 0 : id; return uvr(rk[id].x, rk[id].y, rk[id].w, rk[id].h); }
PG_Tex wk_tex(int id) { id = id < 0 || id >= WK_COUNT ? 0 : id; return bk_sheet[id] ? tbk : tsk; }

/* ---------------------------------------------------------------- helpers */
static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }
static uint32_t ucol(int r, int g, int b) { r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b; return PG_ARGB(255, r, g, b); }
static int wrapi(int v, int n) { v %= n; return v < 0 ? v + n : v; }
static void pset(PG_Image *im, int x, int y, uint32_t c) { im->px[wrapi(y, im->h) * im->w + wrapi(x, im->w)] = c; }
static uint32_t pget(const PG_Image *im, int x, int y) { return im->px[wrapi(y, im->h) * im->w + wrapi(x, im->w)]; }
static void blit(PG_Image *dst, const PG_Image *src, int dx, int dy)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) {
            int x = dx + i, y = dy + j;
            if (x < 0 || y < 0 || x >= dst->w || y >= dst->h) continue;
            dst->px[y * dst->w + x] = src->px[j * src->w + i];
        }
}
static float fl(uint32_t c, int sh) { return (float)((c >> sh) & 255); }
static uint32_t mixc(uint32_t a, uint32_t b, float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return ucol((int)(fl(a, 16) + (fl(b, 16) - fl(a, 16)) * t), (int)(fl(a, 8) + (fl(b, 8) - fl(a, 8)) * t), (int)(fl(a, 0) + (fl(b, 0) - fl(a, 0)) * t));
}
static uint32_t shade(uint32_t c, float k) { return ucol((int)(fl(c, 16) * k), (int)(fl(c, 8) * k), (int)(fl(c, 0) * k)); }
static void addv(PG_Image *im, int x, int y, int k)
{
    uint32_t c = pget(im, x, y);
    pset(im, x, y, (c & 0xFF000000u) | (ucol((int)fl(c, 16) + k, (int)fl(c, 8) + k, (int)fl(c, 0) + k) & 0xFFFFFFu));
}
static PG_Tex finish(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}
static void rectp(PG_Image *im, int x, int y, int w, int h, uint32_t c)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < im->h; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < im->w; i++) im->px[j * im->w + i] = c;
}

/* ---------------------------------------------------------------- ground materials, 64 x 64 and tileable */
static PG_Image *field(uint32_t seed, int cx1, int cy1, int cx2, int cy2, uint32_t dark, uint32_t light, float k1, float bias)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = w_tnoise(seed, x, y, 64, 64, cx1) * k1 + w_tnoise(seed + 5u, x, y, 64, 64, cx2) * (1.0f - k1);
            n = n * 1.25f - 0.12f + bias;
            im->px[y * 64 + x] = mixc(dark, light, n);
        }
    (void)cy1; (void)cy2;
    return im;
}
static PG_Image *field_aniso(uint32_t seed, int cxa, int cya, int cxb, int cyb, uint32_t dark, uint32_t light, float k1, float bias)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            /* anisotropic lattice: compress one axis by sampling a stretched coordinate */
            float n1 = w_tnoise(seed, (x * 64 / cxa) % 64, (y * 64 / cya) % 64, 64, 64, 16);
            float n2 = w_tnoise(seed + 5u, (x * 64 / cxb) % 64, (y * 64 / cyb) % 64, 64, 64, 8);
            float n = n1 * k1 + n2 * (1.0f - k1);
            n = n * 1.25f - 0.12f + bias;
            im->px[y * 64 + x] = mixc(dark, light, n);
        }
    return im;
}
static void speckle(PG_Image *im, uint32_t seed, int dens, int amp)
{
    for (int i = 0; i < im->w * im->h; i++) {
        uint32_t h = w_hsh(seed + (uint32_t)i * 2246822519u);
        int x = i % im->w, y = i / im->w;
        if ((int)(h & 255u) < dens) addv(im, x, y, ((int)((h >> 8) & 63u) - 26) * amp / 32);
    }
}
static void strokes(PG_Image *im, uint32_t seed, int n, int len, int dx, int dy, uint32_t c0, uint32_t c1)
{
    for (int i = 0; i < n; i++) {
        uint32_t h = w_hsh(seed + (uint32_t)i * 7u);
        int x = (int)(h & 63u), y = (int)((h >> 6) & 63u), l = 1 + (int)((h >> 12) % (uint32_t)len);
        uint32_t c = (h >> 20) & 1u ? c1 : c0;
        for (int k = 0; k < l; k++) pset(im, x + dx * k, y + dy * k, c);
    }
}
static void blobs(PG_Image *im, uint32_t seed, int n, float rmin, float rmax, uint32_t c, int alpha_only)
{
    (void)alpha_only;
    for (int i = 0; i < n; i++) {
        float cx = w_hf(seed + (uint32_t)i * 3u) * (float)im->w, cy = w_hf(seed + (uint32_t)i * 3u + 1u) * (float)im->h;
        float r = rmin + (rmax - rmin) * w_hf(seed + (uint32_t)i * 3u + 2u);
        for (int dy = -(int)r - 1; dy <= (int)r + 1; dy++)
            for (int dx = -(int)r - 1; dx <= (int)r + 1; dx++) {
                float d = sqrtf((float)(dx * dx + dy * dy));
                if (d <= r) pset(im, (int)cx + dx, (int)cy + dy, mixc(pget(im, (int)cx + dx, (int)cy + dy), c, 0.5f + 0.5f * (1.0f - d / r)));
            }
    }
}

static PG_Image *paint_mat(int id)
{
    PG_Image *im = NULL;
    switch (id) {
    case W2_GRASS:
        im = field(41, 16, 16, 8, 8, rgb(0x2C5A22), rgb(0x86B24A), 0.55f, 0.0f);
        blobs(im, 411, 5, 4, 9, rgb(0xA0A050), 0);
        strokes(im, 412, 150, 4, 0, -1, rgb(0x9CCB5A), rgb(0x1F4A1A));
        speckle(im, 413, 90, 20);
        break;
    case W2_FOREST:
        im = field(131, 16, 16, 4, 4, rgb(0x10261A), rgb(0x3E6A38), 0.5f, -0.1f);
        blobs(im, 1311, 10, 2, 5, rgb(0x4A3A24), 0);
        strokes(im, 1312, 120, 3, 1, 1, rgb(0x59462A), rgb(0x0B1A12));
        speckle(im, 1313, 100, 22);
        break;
    case W2_ROCK:
        im = field_aniso(51, 64, 16, 32, 8, rgb(0x4A423C), rgb(0xA89C8E), 0.6f, 0.0f);
        for (int j = 0; j < 64; j += 7) { int y = j + (int)(w_hsh(500u + (uint32_t)j) % 4u); for (int x = 0; x < 64; x++) { pset(im, x, y + (int)(2.0f * sinf((float)x * 0.3f + (float)j)), shade(pget(im, x, y), 0.55f)); } }
        strokes(im, 511, 40, 7, 1, 0, rgb(0x2E2824), rgb(0xBDB2A2));
        blobs(im, 512, 4, 3, 6, rgb(0x5E6B3E), 0);
        speckle(im, 513, 110, 26);
        break;
    case W2_CUT:
        im = field_aniso(171, 16, 64, 8, 32, rgb(0x433A33), rgb(0x9A8C78), 0.6f, 0.0f);
        for (int i = 0; i < 64; i += 6) { int x = i + (int)(w_hsh(1700u + (uint32_t)i) % 3u); for (int y = 0; y < 64; y++) pset(im, x + (int)(1.5f * sinf((float)y * 0.2f + (float)i)), y, shade(pget(im, x, y), 0.6f)); }
        for (int j = 5; j < 64; j += 13) for (int x = 0; x < 64; x++) addv(im, x, j, 22);
        strokes(im, 1711, 26, 12, 0, 1, rgb(0x8A5A34), rgb(0x2A2420));
        speckle(im, 1712, 110, 26);
        break;
    case W2_CLIFF:      /* weathered sea cliff: eroded vertical crevices and a few uneven strata, no regular planks */
        im = field_aniso(71, 16, 64, 8, 32, rgb(0x4E4238), rgb(0x9C8C76), 0.65f, 0.0f);
        for (int i = 0; i < 9; i++) {
            int x = (int)(w_hsh(7100u + (uint32_t)i) % 64u);
            for (int y = 0; y < 64; y++) { int xx = x + (int)(2.5f * sinf((float)y * 0.15f + (float)i * 2.0f)); pset(im, xx, y, shade(pget(im, xx, y), 0.58f)); pset(im, xx + 1, y, shade(pget(im, xx + 1, y), 1.12f)); }
        }
        for (int i = 0; i < 4; i++) {
            int y = 6 + (int)(w_hsh(7200u + (uint32_t)i) % 52u);
            for (int x = 0; x < 64; x++) { int yy = y + (int)(2.0f * sinf((float)x * 0.21f + (float)i * 3.0f)); pset(im, x, yy, shade(pget(im, x, yy), 0.7f)); }
        }
        blobs(im, 711, 5, 3, 7, rgb(0x5E6B3E), 0);
        speckle(im, 712, 110, 24);
        break;
    case W2_HILL:
        im = field(81, 16, 16, 8, 8, rgb(0x5A7A2E), rgb(0xCAB868), 0.5f, 0.05f);
        blobs(im, 811, 9, 2, 5, rgb(0x2F5A26), 0);
        strokes(im, 812, 110, 4, 0, -1, rgb(0xD8C878), rgb(0x3A6A2A));
        speckle(im, 813, 90, 20);
        break;
    case W2_SAND:
        im = field(61, 16, 16, 8, 8, rgb(0xB89A62), rgb(0xE8D4A0), 0.55f, 0.1f);
        for (int j = 0; j < 64; j += 4) for (int x = 0; x < 64; x++) addv(im, x, j + (int)(1.4f * sinf((float)x * 0.19f)), -10);
        speckle(im, 611, 110, 20);
        break;
    case W2_PAVE:
        im = field(101, 16, 16, 8, 8, rgb(0x55575E), rgb(0x8C8E94), 0.5f, 0.0f);
        for (int j = 0; j < 64; j += 16) for (int x = 0; x < 64; x++) pset(im, x, j, shade(pget(im, x, j), 0.5f));
        for (int j = 0; j < 64; j += 16) for (int y = j; y < j + 16; y++) pset(im, ((j / 16) & 1) * 16 + 16 * 0 + 0, y, shade(pget(im, 0, y), 0.5f));
        for (int j = 0; j < 4; j++) for (int y = j * 16; y < j * 16 + 16; y++) { pset(im, (j & 1) ? 16 : 40, y, shade(pget(im, 16, y), 0.55f)); }
        blobs(im, 1011, 6, 3, 7, rgb(0x2E2F34), 0);
        speckle(im, 1012, 110, 22);
        break;
    case W2_SNOW:
        im = field(111, 16, 16, 8, 8, rgb(0xB8C8E0), rgb(0xFFFFFF), 0.6f, 0.15f);
        speckle(im, 1111, 80, 12);
        break;
    case W2_SNOWROCK:   /* dark rock with wind-packed snow in the crevices */
        im = field_aniso(161, 64, 16, 32, 8, rgb(0x3E3E46), rgb(0x8C8E98), 0.6f, 0.0f);
        for (int i = 0; i < 10; i++) {
            float cx = w_hf(1620u + (uint32_t)i * 3u) * 64.0f, cy = w_hf(1621u + (uint32_t)i * 3u) * 64.0f, rx = 5.0f + 8.0f * w_hf(1622u + (uint32_t)i * 3u);
            for (int y = -4; y <= 4; y++) for (int x = -14; x <= 14; x++) {
                float d = (float)(x * x) / (rx * rx) + (float)(y * y) / 12.0f;
                if (d < 1.0f) pset(im, (int)cx + x, (int)cy + y, mixc(pget(im, (int)cx + x, (int)cy + y), rgb(0xF2F6FC), 0.75f * (1.0f - d)));
            }
        }
        speckle(im, 1612, 100, 22);
        break;
    case W2_GRAVEL:
        im = field(121, 16, 16, 4, 4, rgb(0x5C554A), rgb(0xB4AA96), 0.4f, 0.0f);
        speckle(im, 1211, 200, 50);
        break;
    case W2_DAM:
        im = field(141, 16, 16, 8, 8, rgb(0x8E8A82), rgb(0xCFCAC0), 0.55f, 0.0f);
        for (int j = 0; j < 64; j += 8) for (int x = 0; x < 64; x++) pset(im, x, j, shade(pget(im, x, j), 0.62f));
        for (int i = 0; i < 64; i += 32) for (int y = 0; y < 64; y++) { pset(im, i, y, shade(pget(im, i, y), 0.45f)); pset(im, i + 1, y, shade(pget(im, i + 1, y), 0.7f)); }
        strokes(im, 1411, 30, 14, 0, 1, rgb(0x4E5A4A), rgb(0xDAD4C8));
        speckle(im, 1412, 100, 20);
        break;
    case W2_VALLEY:
        im = field(151, 8, 8, 4, 4, rgb(0x0F2A18), rgb(0x2E5A30), 0.4f, -0.05f);
        for (int i = 0; i < 46; i++) {                                                /* tree crowns seen from above */
            float cx = w_hf(1511u + (uint32_t)i * 3u) * 64.0f, cy = w_hf(1512u + (uint32_t)i * 3u) * 64.0f, r = 3.0f + 3.5f * w_hf(1513u + (uint32_t)i * 3u);
            for (int dy = -7; dy <= 7; dy++) for (int dx = -7; dx <= 7; dx++) {
                float d = sqrtf((float)(dx * dx + dy * dy));
                if (d > r) continue;
                float lit = 1.0f - ((float)dx + (float)dy) / (2.0f * r) * 0.5f - d / r * 0.5f;
                pset(im, (int)cx + dx, (int)cy + dy, mixc(rgb(0x0C2214), rgb(0x4C8446), lit * lit));
            }
        }
        speckle(im, 1514, 90, 18);
        break;
    case W2_WATER:
        im = field(2001, 16, 16, 8, 8, rgb(0x16385C), rgb(0x2C6A98), 0.5f, 0.0f);
        for (int j = 1; j < 64; j += 4) { int x0 = (int)(w_hsh(2002u + (uint32_t)j) % 40u), l = 6 + (int)(w_hsh(2003u + (uint32_t)j) % 14u); for (int k = 0; k < l; k++) pset(im, x0 + k, j, rgb(0x9CD0EC)); }
        speckle(im, 2004, 60, 14);
        break;
    case W2_SEA:
        im = field_aniso(2101, 64, 16, 32, 8, rgb(0x0F2E4E), rgb(0x2A6490), 0.5f, 0.0f);
        for (int j = 0; j < 64; j += 3) { int x0 = (int)(w_hsh(2102u + (uint32_t)j) % 40u), l = 8 + (int)(w_hsh(2103u + (uint32_t)j) % 20u); for (int k = 0; k < l; k++) pset(im, x0 + k, j, rgb(0x8CC4E4)); }
        speckle(im, 2104, 60, 12);
        break;
    case W2_CITY:
    default:
        im = field(2201, 16, 16, 8, 8, rgb(0x14161E), rgb(0x30323E), 0.5f, 0.0f);
        for (int j = 0; j < 64; j += 16) for (int x = 0; x < 64; x++) pset(im, x, j, rgb(0x08090E));
        for (int i = 0; i < 64; i += 16) for (int y = 0; y < 64; y++) pset(im, i, y, rgb(0x08090E));
        for (int k = 0; k < 90; k++) { uint32_t h = w_hsh(2202u + (uint32_t)k * 5u); pset(im, (int)(h & 63u), (int)((h >> 6) & 63u), (h >> 14) & 1u ? rgb(0xFFD58A) : rgb(0x9FD8FF)); }
        break;
    }
    return im;
}

static void paint_ground(void)
{
    /* sheet / slot assignment: four 64 x 64 materials per 128 x 128 sheet */
    static const int order[16] = { W2_GRASS, W2_FOREST, W2_ROCK, W2_CUT, W2_CLIFF, W2_HILL, W2_SAND, W2_PAVE,
                                   W2_SNOW, W2_SNOWROCK, W2_GRAVEL, W2_DAM, W2_VALLEY, W2_WATER, W2_SEA, W2_CITY };
    for (int sh = 0; sh < 4; sh++) {
        PG_Image *sheet = pg_img_new(128, 128, 0xFF808080u);
        for (int k = 0; k < 4; k++) {
            int id = order[sh * 4 + k];
            PG_Image *im = paint_mat(id);
            blit(sheet, im, (k & 1) * 64, (k >> 1) * 64);
            rg[id].x = (k & 1) * 64; rg[id].y = (k >> 1) * 64; rg[id].w = 64; rg[id].h = 64;
            mat_sheet[id] = sh; mat_slot[id] = k;
            pg_img_free(im);
        }
        tg[sh] = finish(sheet);
    }
}

/* ---------------------------------------------------------------- tree walls and low walls (alpha) */
static void pine(PG_Image *im, int cx, int top, int h, int hw, uint32_t seed, float tone)
{
    int tiers = 5 + (int)(w_hsh(seed) % 2u);
    for (int t = 0; t < tiers; t++) {
        int y0 = top + t * h / (tiers + 1), y1 = top + (t + 2) * h / (tiers + 1);
        if (y1 > top + h) y1 = top + h;
        float wmax = (float)hw * (0.45f + 0.55f * (float)(t + 1) / (float)tiers);
        for (int y = y0; y < y1 && y < im->h; y++) {
            float f = (float)(y - y0) / (float)(y1 - y0 + 1);
            float jag = 1.0f + 0.12f * sinf((float)y * 2.3f + (float)t + (float)(seed & 7u));
            int half = (int)(wmax * f * jag + 0.5f);
            for (int x = -half; x <= half; x++) {
                int px = cx + x;
                if (px < 0 || px >= im->w || y < 0) continue;
                float side = half > 0 ? (float)x / (float)half : 0.0f;                      /* -1 lit side .. 1 shadow */
                float lum = (0.58f - 0.34f * side - 0.30f * f) * tone;
                if (f < 0.22f) lum *= 1.0f + 0.9f * (0.22f - f);                          /* lit upper lip of the tier */
                if (f > 0.85f) lum *= 0.55f;                                              /* shadow under the tier */
                if (side < -0.75f) lum *= 1.22f;                                          /* rim on the lit side */
                uint32_t hh = w_hsh(seed + (uint32_t)(y * 131 + px));
                lum *= 0.85f + 0.3f * (float)(hh & 255u) / 255.0f;
                im->px[y * im->w + px] = ucol((int)(40 * lum * 1.1f), (int)(120 * lum * 1.18f), (int)(52 * lum));
            }
        }
    }
    rectp(im, cx - 1, top + h - 4, 3, 4, rgb(0x2A1C12));
}

static PG_Image *paint_pinewall(void)
{
    PG_Image *im = pg_img_new(128, 64, 0x00000000u);
    for (int layer = 0; layer < 3; layer++)
        for (int i = 0; i < 9 + layer * 2; i++) {
            uint32_t h = w_hsh(900u + (uint32_t)(layer * 97 + i));
            int cx = (int)((float)i * 128.0f / (float)(9 + layer * 2) + (float)((int)(h & 15u) - 8) + (layer * 5));
            int hh = 26 + (int)((h >> 4) & 31u) + layer * 6, hw = 9 + (int)((h >> 8) & 3u) + layer;
            float tone = 0.44f + 0.34f * (float)layer;
            pine(im, cx, 64 - hh, hh, hw, h, tone);
            if (cx < hw) pine(im, cx + 128, 64 - hh, hh, hw, h, tone);                 /* wrap so the strip tiles */
            if (cx > 128 - hw) pine(im, cx - 128, 64 - hh, hh, hw, h, tone);
        }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) { uint32_t c = im->px[y * 128 + x]; if (c >> 24) im->px[y * 128 + x] = shade(c, 0.68f + 0.32f * powf(1.0f - (float)y / 64.0f, 0.8f)); }   /* dark interior, lit tops */
    for (int y = 56; y < 64; y++) for (int x = 0; x < 128; x++) { uint32_t c = im->px[y * 128 + x]; im->px[y * 128 + x] = c ? shade(c, 0.6f) : rgb(0x0A1A10); }  /* opaque dark base */
    return im;
}

static void crown(PG_Image *im, float cx, float cy, float r, uint32_t seed, float tone, uint32_t c0, uint32_t c1)
{
    for (int y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; y++)
        for (int x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; x++) {
            float dx = (float)x - cx, dy = ((float)y - cy) * 1.1f, d = sqrtf(dx * dx + dy * dy);
            if (d > r + 0.4f * sinf((float)(x * 3 + y * 5) * 0.7f)) continue;
            if (y < 0 || y >= im->h) continue;
            float lit = 0.45f - (dx * 0.5f + dy * 0.9f) / (2.0f * r) - 0.35f * (d / r);
            if (d < r * 0.55f && dy > -r * 0.2f) lit -= 0.18f;                          /* dark interior */
            if (d > r * 0.8f && dy < 0) lit += 0.22f;                                    /* lit top rim */
            uint32_t hh = w_hsh(seed + (uint32_t)(y * 131 + x));
            lit += ((float)(hh & 63u) / 63.0f - 0.5f) * 0.3f;
            if (((hh >> 8) & 31u) == 0u) lit += 0.25f;
            int px = wrapi(x, im->w);
            im->px[y * im->w + px] = shade(mixc(c0, c1, lit), tone);
        }
}
static PG_Image *paint_broadwall(void)
{
    PG_Image *im = pg_img_new(128, 64, 0x00000000u);
    for (int layer = 0; layer < 3; layer++)
        for (int i = 0; i < 7 + layer; i++) {
            uint32_t h = w_hsh(1900u + (uint32_t)(layer * 97 + i));
            float cx = (float)i * 128.0f / (float)(7 + layer) + (float)((int)(h & 15u) - 8), r = 14.0f + (float)((h >> 4) & 7u) + (float)layer * 2.0f;
            float cy = 64.0f - r - 4.0f - (float)((h >> 8) & 15u) + (float)layer * 6.0f;
            float tone = 0.42f + 0.32f * (float)layer;
            uint32_t c0 = (h >> 12) & 1u ? rgb(0x1C4A22) : rgb(0x2C5A1C), c1 = (h >> 12) & 1u ? rgb(0x7CC050) : rgb(0xA6C850);
            rectp(im, (int)cx - 1, (int)(cy + r * 0.6f), 3, 64 - (int)(cy + r * 0.6f), shade(rgb(0x4A3626), tone));
            crown(im, cx, cy, r, h, tone, c0, c1);
        }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) { uint32_t c = im->px[y * 128 + x]; if (c >> 24) im->px[y * 128 + x] = shade(c, 0.68f + 0.32f * powf(1.0f - (float)y / 64.0f, 0.8f)); }
    for (int y = 58; y < 64; y++) for (int x = 0; x < 128; x++) { uint32_t c = im->px[y * 128 + x]; im->px[y * 128 + x] = c ? shade(c, 0.6f) : rgb(0x0C1E10); }
    return im;
}
static PG_Image *paint_hedge(void)
{
    PG_Image *im = pg_img_new(128, 32, 0x00000000u);
    for (int i = 0; i < 20; i++) {
        uint32_t h = w_hsh(2900u + (uint32_t)i);
        float cx = (float)i * 6.4f, r = 7.0f + (float)(h & 3u);
        crown(im, cx, 32.0f - r + 2.0f - (float)((h >> 4) & 3u), r, h, 0.8f, rgb(0x1C4A22), rgb(0x78B848));
    }
    for (int y = 26; y < 32; y++) for (int x = 0; x < 128; x++) { uint32_t c = im->px[y * 128 + x]; im->px[y * 128 + x] = c ? shade(c, 0.7f) : rgb(0x10301A); }
    return im;
}
static PG_Image *paint_fence(void)                              /* wire / metal fence on posts */
{
    PG_Image *im = pg_img_new(128, 32, 0x00000000u);
    for (int x = 0; x < 128; x += 16) rectp(im, x, 4, 2, 28, rgb(0x6E7378));
    for (int y = 6; y < 30; y += 3) for (int x = 0; x < 128; x++) if (((x + y) & 3) < 2) im->px[y * 128 + x] = rgb(0x9AA0A6);
    for (int x = 0; x < 128; x += 16) { rectp(im, x, 2, 3, 3, rgb(0xC0C4C8)); }
    rectp(im, 0, 4, 128, 1, rgb(0xB0B6BC)); rectp(im, 0, 30, 128, 2, rgb(0x30323A));
    return im;
}
static PG_Image *paint_stone(void)                              /* retaining wall: stone blocks */
{
    PG_Image *im = pg_img_new(128, 32, rgb(0x8C8274));
    for (int j = 0; j < 4; j++) {
        int y0 = j * 8;
        for (int x = (j & 1) * 8; x < 136; x += 16) {
            uint32_t h = w_hsh(3100u + (uint32_t)(j * 17 + x));
            uint32_t c = shade(rgb(0x9A9080), 0.82f + 0.3f * (float)(h & 255u) / 255.0f);
            rectp(im, x % 128, y0, 15, 7, c);
            if (x + 15 > 128) rectp(im, 0, y0, x + 15 - 128, 7, c);
            rectp(im, x % 128, y0, 15, 1, shade(c, 1.15f));
        }
        for (int x = 0; x < 128; x++) pset(im, x, y0 + 7, rgb(0x3A342C));
    }
    for (int i = 0; i < 128 * 32; i++) { uint32_t h = w_hsh(3200u + (uint32_t)i); if ((h & 7u) == 0u) addv(im, i % 128, i / 128, ((int)((h >> 4) & 31u) - 16)); }
    for (int y = 0; y < 32; y++) for (int x = 0; x < 128; x++) if (y > 22) addv(im, x, y, -(y - 22) * 3);
    return im;
}
static PG_Image *paint_rail(void)                               /* quay railing / low parapet with lamp bulbs */
{
    PG_Image *im = pg_img_new(128, 32, 0x00000000u);
    rectp(im, 0, 8, 128, 3, rgb(0x2A2E36)); rectp(im, 0, 8, 128, 1, rgb(0x8A929C));
    rectp(im, 0, 18, 128, 2, rgb(0x2A2E36));
    for (int x = 0; x < 128; x += 8) rectp(im, x, 8, 2, 24, rgb(0x2A2E36));
    for (int x = 0; x < 128; x += 32) { rectp(im, x - 1, 2, 4, 8, rgb(0x20242C)); rectp(im, x, 3, 2, 3, rgb(0xFFD890)); }
    rectp(im, 0, 28, 128, 4, rgb(0x6C6E74));
    return im;
}

static void paint_walls(void)
{
    static const int pos[WT_COUNT][4] = { { 0, 0, 128, 64 }, { 0, 64, 128, 64 }, { 0, 0, 128, 32 }, { 0, 32, 128, 32 }, { 0, 64, 128, 32 }, { 0, 96, 128, 32 } };
    for (int i = 0; i < WT_COUNT; i++) { rt[i].x = pos[i][0]; rt[i].y = pos[i][1]; rt[i].w = pos[i][2]; rt[i].h = pos[i][3]; }
    PG_Image *s0 = pg_img_new(128, 128, 0x00000000u), *s1 = pg_img_new(128, 128, 0x00000000u), *im;
    im = paint_pinewall(); blit(s0, im, 0, 0); pg_img_free(im);
    im = paint_broadwall(); blit(s0, im, 0, 64); pg_img_free(im);
    im = paint_hedge(); blit(s1, im, 0, 0); pg_img_free(im);
    im = paint_fence(); blit(s1, im, 0, 32); pg_img_free(im);
    im = paint_stone(); blit(s1, im, 0, 64); pg_img_free(im);
    im = paint_rail(); blit(s1, im, 0, 96); pg_img_free(im);
    ttw[0] = finish(s0);
    ttw[1] = finish(s1);
}

/* ---------------------------------------------------------------- facades (64 x 128: 4 columns, 8 floors) */
typedef struct { uint32_t wall, wall2, glass, trim; uint32_t lit[4]; int cols, style; float plit; } FacadeP;

static PG_Image *facade(const FacadeP *p, uint32_t seed)
{
    PG_Image *im = pg_img_new(64, 128, p->wall);
    int pitch = 64 / p->cols;
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            float n = w_tnoise(seed, x, y, 64, 128, 16) * 0.5f + w_tnoise(seed + 3u, x, y, 64, 128, 4) * 0.5f;
            uint32_t c = mixc(p->wall, p->wall2, n);
            c = shade(c, 1.0f - 0.18f * (float)(y & 15) / 15.0f);                       /* each storey shades down towards the slab */
            im->px[y * 64 + x] = c;
        }
    for (int f = 0; f < 8; f++) {
        int y0 = f * 16;
        rectp(im, 0, y0 + 14, 64, 2, p->trim);                                           /* slab edge */
        rectp(im, 0, y0 + 14, 64, 1, shade(p->trim, 1.25f));
        for (int c = 0; c < p->cols; c++) {
            uint32_t h = w_hsh(seed * 31u + (uint32_t)(f * 13 + c * 7));
            int ww, wh, ox, oy;
            switch (p->style) {
            case 0: ww = pitch; wh = 11; ox = 0; oy = 2; break;                          /* continuous glass band */
            case 2: ww = pitch - 6; wh = 9; ox = 3; oy = 3; break;                       /* small punched windows */
            case 3: ww = pitch - 8; wh = 11; ox = 4; oy = 2; break;                      /* narrow tall */
            default: ww = pitch - 4; wh = 10; ox = 2; oy = 2; break;
            }
            int on = (float)(h & 255u) / 255.0f < p->plit;
            uint32_t lc = p->lit[(h >> 8) & 3u];
            for (int y = 0; y < wh; y++)
                for (int x = 0; x < ww; x++) {
                    uint32_t col;
                    if (on) {
                        float gl = 1.0f - 0.35f * (float)y / (float)wh;
                        if (((h >> 12) & 7u) == 0u && y < wh / 2) gl *= 0.55f;           /* curtain half drawn */
                        col = shade(lc, gl * (0.9f + 0.2f * (float)((w_hsh(h + (uint32_t)(y * 17 + x)) & 15u)) / 15.0f));
                    } else {
                        col = mixc(p->glass, shade(p->glass, 2.2f), 0.35f * (float)(wh - y) / (float)wh * (((x + y) % 11) < 3 ? 1.0f : 0.4f));
                    }
                    im->px[(y0 + oy + y) * 64 + (c * pitch + ox + x)] = col;
                }
            rectp(im, c * pitch + ox, y0 + oy + wh, ww, 1, shade(p->trim, 1.2f));         /* sill */
            if (p->style == 0) rectp(im, c * pitch + ox, y0 + oy + wh / 2, ww, 1, shade(p->glass, 0.5f));   /* transom */
            else rectp(im, c * pitch + ox + ww / 2, y0 + oy, 1, wh, shade(p->trim, 0.9f));                    /* mullion */
        }
        if (p->style == 2 && (f & 1))                                                     /* balcony rail */
            for (int x = 0; x < 64; x++) if ((x & 3) != 3) rectp(im, x, y0 + 12, 1, 2, shade(p->trim, 0.7f));
    }
    for (int i = 0; i < 64 * 128; i++) { uint32_t h = w_hsh(seed + 77u + (uint32_t)i); if ((h & 15u) == 0u) addv(im, i % 64, i / 64, ((int)((h >> 4) & 15u) - 8)); }
    return im;
}

static void paint_facades(void)
{
    static const FacadeP fp[WF_COUNT] = {
        { 0x2A3442, 0x3A4658, 0x16222E, 0x5A6272, { 0xFFD27A, 0xFFE9B0, 0x9FE3FF, 0xFFC070 }, 4, 0, 0.45f },     /* steel-blue glass tower */
        { 0x5A5650, 0x726C62, 0x1A1E28, 0x8A847A, { 0xFFD890, 0xFFF0C8, 0xFFB86B, 0xE8F4FF }, 4, 1, 0.40f },     /* concrete office */
        { 0x6A3E30, 0x84503A, 0x181C26, 0xA89A88, { 0xFFC068, 0xFFD890, 0xFF9E50, 0xFFE8B0 }, 4, 2, 0.45f },     /* brick apartments */
        { 0x2E2A38, 0x403A50, 0x12141E, 0x6A6078, { 0xFFC890, 0xFF9AC0, 0xB8E8FF, 0xFFE070 }, 4, 3, 0.50f },     /* dark deco */
        { 0x2E4A44, 0x426A60, 0x10201E, 0x6E8A82, { 0xBFFFE8, 0xFFFFD0, 0x8FE0FF, 0xFFD890 }, 4, 0, 0.55f },     /* green glass */
        { 0x4C4034, 0x665642, 0x1A1812, 0x8A7860, { 0xFFD070, 0xFFB050, 0xFFEBB0, 0xFFC890 }, 4, 1, 0.35f },     /* sandstone block */
    };
    for (int sh = 0; sh < 3; sh++) {
        PG_Image *sheet = pg_img_new(128, 128, 0xFF202030u);
        for (int k = 0; k < 2; k++) {
            int v = sh * 2 + k;
            PG_Image *im = facade(&fp[v], 5000u + (uint32_t)v * 131u);
            blit(sheet, im, k * 64, 0);
            rf[v].x = k * 64; rf[v].y = 0; rf[v].w = 64; rf[v].h = 128;
            fac_sheet[v] = sh;
            pg_img_free(im);
        }
        tfa[sh] = finish(sheet);
    }
}

/* ---------------------------------------------------------------- shop fronts, awnings, props */
static PG_Image *shopfront(int v)
{
    static const uint32_t glow[4] = { 0xFFB048, 0xE87A2A, 0xFFC878, 0xD8503A };
    static const uint32_t band[4] = { 0x9A2A1E, 0x1E5A8A, 0x6A2A7A, 0x2A6A3A };
    PG_Image *im = pg_img_new(128, 32, rgb(0x26242C));
    for (int y = 0; y < 32; y++) for (int x = 0; x < 128; x++) { if (w_hsh(7000u + (uint32_t)(y * 128 + x)) % 9u == 0u) addv(im, x, y, 8); }
    for (int b = 0; b < 3; b++) {
        int x0 = b * 42 + 1, w = 40;
        rectp(im, x0, 1, w, 6, band[(v + b) & 3]);                                      /* sign band: abstract colour block, no lettering */
        for (int k = 0; k < 5; k++) rectp(im, x0 + 3 + k * 7, 3, 4, 2, shade(rgb(glow[(v + b + k) & 3]), 1.1f));
        rectp(im, x0, 7, w, 1, rgb(0x0E0E12));
        rectp(im, x0 + 2, 9, w - 14, 20, rgb(0x0E0E14));                                 /* window recess */
        for (int y = 0; y < 18; y++) for (int x = 0; x < w - 18; x++) {                  /* lit interior with shelves */
            float k = 1.0f - 0.45f * (float)y / 18.0f;
            uint32_t gc = shade(rgb(glow[(v + b) & 3]), k * 0.85f);
            if (y % 6 == 5) gc = shade(gc, 0.45f);
            if ((x + y * 3) % 7 == 0 && y % 6 < 4) gc = shade(rgb(glow[(v + b + 1) & 3]), 0.9f);
            im->px[(10 + y) * 128 + x0 + 3 + x] = gc;
        }
        rectp(im, x0 + w - 12, 9, 9, 22, rgb(0x14141A));                                 /* door */
        rectp(im, x0 + w - 11, 10, 7, 14, shade(rgb(glow[(v + b) & 3]), 0.55f));
        rectp(im, x0 + w - 5, 20, 1, 3, rgb(0xD8D8D0));
    }
    for (int x = 0; x < 128; x += 42) rectp(im, x, 0, 1, 32, rgb(0x15141A));
    rectp(im, 0, 30, 128, 2, rgb(0x6A6A70));
    return im;
}
static PG_Image *awning(int v)
{
    static const uint32_t a[4] = { 0xC8302A, 0x2A78C8, 0xE8A020, 0x3AA05A };
    PG_Image *im = pg_img_new(32, 16, rgb(a[v & 3]));
    for (int x = 0; x < 32; x += 8) rectp(im, x, 0, 4, 16, rgb(0xF0EAD8));
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) addv(im, x, y, -y * 2 + ((int)(w_hsh(7100u + (uint32_t)(y * 32 + x)) & 7u) - 3));
    rectp(im, 0, 13, 32, 3, shade(rgb(a[v & 3]), 0.5f));
    return im;
}
static void paint_props(void)
{
    static const int pos[WP_COUNT][4] = { { 0, 0, 32, 16 }, { 32, 0, 32, 16 }, { 64, 0, 32, 16 }, { 96, 0, 32, 16 },
                                          { 0, 16, 32, 32 }, { 32, 16, 64, 32 }, { 96, 16, 32, 32 }, { 0, 48, 64, 16 }, { 64, 48, 32, 16 }, { 0, 64, 48, 64 }, { 48, 64, 48, 64 }, { 96, 64, 32, 32 } };
    for (int i = 0; i < WP_COUNT; i++) { rwp[i].x = pos[i][0]; rwp[i].y = pos[i][1]; rwp[i].w = pos[i][2]; rwp[i].h = pos[i][3]; }
    PG_Image *s = pg_img_new(128, 128, rgb(0x303038)), *sf = pg_img_new(128, 128, rgb(0x202028)), *im;
    for (int v = 0; v < 4; v++) { im = awning(v); blit(s, im, v * 32, 0); pg_img_free(im); }
    im = pg_img_new(32, 32, rgb(0x14141A));                                              /* hazard board: yellow and black chevrons */
    pg_img_stripes(im, 6, 1, rgb(0xF2C21E), rgb(0x16161A));
    pg_img_frame(im, 0, 0, 32, 32, 2, rgb(0xE8E8E0));
    blit(s, im, 0, 16); pg_img_free(im);
    im = pg_img_new(64, 32, rgb(0x0E5A3A));                                              /* overhead gantry panel: green board, white arrows and bars, no text */
    pg_img_frame(im, 0, 0, 64, 32, 2, rgb(0xE8F0E8));
    for (int k = 0; k < 3; k++) {
        int cx = 11 + k * 21;
        pg_img_rect(im, cx - 1, 12, 3, 14, rgb(0xF4F8F0));
        pg_img_line(im, (float)cx, 7, (float)cx - 5, 14, 2.2f, rgb(0xF4F8F0)); pg_img_line(im, (float)cx, 7, (float)cx + 5, 14, 2.2f, rgb(0xF4F8F0));
        pg_img_rect(im, cx - 7, 4, 15, 1, rgb(0xF4F8F0));
    }
    blit(s, im, 32, 16); pg_img_free(im);
    im = pg_img_new(32, 32, rgb(0x1C2A34));                                              /* dark glass / shutter */
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) addv(im, x, y, ((x + y) % 9 < 2 ? 14 : 0) + ((int)(w_hsh(7300u + (uint32_t)(y * 32 + x)) & 7u) - 3));
    blit(s, im, 96, 16); pg_img_free(im);
    im = pg_img_new(64, 16, rgb(0x1E1E24));                                              /* steel truss for gantries and bridges */
    for (int x = 0; x < 64; x += 8) { pg_img_line(im, (float)x, 1, (float)x + 4, 14, 1.4f, rgb(0x8A9098)); pg_img_line(im, (float)x + 4, 14, (float)x + 8, 1, 1.4f, rgb(0x8A9098)); }
    rectp(im, 0, 0, 64, 2, rgb(0xA0A6AE)); rectp(im, 0, 14, 64, 2, rgb(0x70767E));
    blit(s, im, 0, 48); pg_img_free(im);
    im = pg_img_new(32, 16, rgb(0x2A2C30));                                              /* chevron-free dark pole / pier */
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) addv(im, x, y, (x < 4 ? 20 : x > 26 ? -14 : 0) + ((int)(w_hsh(7400u + (uint32_t)(y * 32 + x)) & 7u) - 3));
    blit(s, im, 64, 48); pg_img_free(im);
    for (int v = 0; v < 2; v++) {                                                         /* single-tree cards (alpha), drawn as crossed pairs */
        im = pg_img_new(48, 64, 0x00000000u);
        pine(im, 24, 1, 61, 20, 7700u + (uint32_t)v * 131u, 1.0f);
        for (int y = 0; y < 64; y++) for (int x = 0; x < 48; x++) { uint32_t c = im->px[y * 48 + x]; if (c >> 24) im->px[y * 48 + x] = shade(c, 0.72f + 0.28f * powf(1.0f - (float)y / 64.0f, 0.9f)); }
        blit(s, im, v * 48, 64); pg_img_free(im);
    }
    im = pg_img_new(32, 32, 0x00000000u);
    for (int k = 0; k < 4; k++) crown(im, 9.0f + (float)(k % 2) * 13.0f, 20.0f - (float)(k / 2) * 6.0f + (float)(k & 1) * 3.0f, 8.0f, 7900u + (uint32_t)k, 0.85f, rgb(0x1C4A22), rgb(0x84C050));
    for (int y = 28; y < 32; y++) for (int x = 0; x < 32; x++) { uint32_t c = im->px[y * 32 + x]; if (c >> 24) im->px[y * 32 + x] = shade(c, 0.6f); }
    blit(s, im, 96, 64); pg_img_free(im);
    pg_img_free(sf);
    twp = finish(s);
}

/* the four shop fronts share one sheet */
static void paint_shops(void)
{
    PG_Image *s = pg_img_new(128, 128, rgb(0x202028));
    for (int v = 0; v < 4; v++) {
        PG_Image *im = shopfront(v);
        blit(s, im, 0, v * 32);
        rsf[v].x = 0; rsf[v].y = v * 32; rsf[v].w = 128; rsf[v].h = 32;
        pg_img_free(im);
    }
    tsf = finish(s);
}

/* ---------------------------------------------------------------- backdrop strips: stars, clouds, ridges, skylines */
static PG_Image *ridge(int variant, int w, int h, uint32_t col, uint32_t hi, float snow)
{
    PG_Image *im = pg_img_new(w, h, 0x00000000u);
    for (int x = 0; x < w; x++) {
        float t = (float)x / (float)w * 6.2831853f;
        float a = sinf(t * 2.0f + (float)variant) * 5.0f + sinf(t * 5.0f + 1.0f + (float)variant * 2.0f) * 3.0f + sinf(t * 11.0f + (float)variant) * 1.6f + sinf(t * 23.0f) * 0.8f;
        int top = (int)((float)h * 0.45f - a * (float)h / 32.0f);
        if (top < 1) top = 1;
        for (int y = top; y < h; y++) {
            float k = (float)(y - top) / (float)(h - top);
            uint32_t c = mixc(hi, col, 0.35f + 0.65f * k);
            if (w_hsh((uint32_t)(variant * 977 + x * 31 + y)) % 7u == 0u) c = shade(c, 0.88f);
            im->px[y * w + x] = c;
        }
        int sn = top + 3 + (int)(w_hsh((uint32_t)(x + variant * 13)) % 3u);
        if (snow > 0 && top < (int)((float)h * snow)) for (int y = top; y < sn && y < h; y++) im->px[y * w + x] = rgb(0xE8EEF8);
    }
    return im;
}
static PG_Image *skyline(int variant)
{
    PG_Image *im = pg_img_new(128, 32, 0x00000000u);
    int x = 0;
    for (int i = 0; x < 128; i++) {
        uint32_t h0 = w_hsh(8000u + (uint32_t)(variant * 211 + i * 3));
        int w = 5 + (int)(h0 % 9u), h = 8 + (int)(w_hsh(h0 + 1u) % 21u);
        if (variant == 1) h = 5 + (int)(w_hsh(h0 + 1u) % 14u);
        if (x + w > 128) w = 128 - x;
        uint32_t wall = (w_hsh(h0 + 4u) & 1u) ? rgb(0x1A1C2C) : rgb(0x242638);
        rectp(im, x, 32 - h, w, h, wall);
        for (int j = 34 - h; j < 30; j += 3) for (int k = x + 1; k < x + w - 1; k += 2)
            if (w_hsh((uint32_t)(j * 131 + k + variant * 7)) % 5u < 2u) im->px[j * 128 + k] = (w_hsh((uint32_t)(j + k)) & 1u) ? rgb(0xFFD890) : rgb(0xA8E0FF);
        if (h > 22) rectp(im, x + w / 2, 32 - h - 3, 1, 3, rgb(0xFF4A3A));
        x += w + (int)(w_hsh(h0 + 2u) % 3u);
    }
    return im;
}
static PG_Image *clouds(void)
{
    PG_Image *im = pg_img_new(128, 32, 0x00000000u);
    for (int k = 0; k < 7; k++) {
        float cx = w_hf(9000u + (uint32_t)k * 3u) * 128.0f, cy = 8.0f + 14.0f * w_hf(9001u + (uint32_t)k * 3u), rx = 10.0f + 14.0f * w_hf(9002u + (uint32_t)k * 3u);
        for (int y = 0; y < 32; y++) for (int x = (int)(cx - rx - 2); x <= (int)(cx + rx + 2); x++) {
            float dx = ((float)x - cx) / rx, dy = ((float)y - cy) / 3.2f;
            float d = dx * dx + dy * dy;
            if (d > 1.0f) continue;
            float a = (1.0f - d) * 0.8f * (0.6f + 0.4f * w_tnoise(9100u, wrapi(x, 128), y, 128, 32, 8));
            int ix = wrapi(x, 128);
            uint32_t old = im->px[y * 128 + ix];
            int al = (int)(a * 255.0f);
            if (al > (int)(old >> 24)) im->px[y * 128 + ix] = PG_ARGB(al, 255, 250, 246);
        }
    }
    return im;
}
static void paint_backdrop(void)
{
    PG_Image *a = pg_img_new(128, 128, 0x00000000u), *b = pg_img_new(128, 128, 0x00000000u), *im;
    /* sky sheet: stars, clouds, near ridge */
    im = pg_img_new(128, 64, 0x00000000u);
    for (int i = 0; i < 55; i++) {                           /* few, single-texel, uneven brightness */
        float x = w_hf((uint32_t)i * 5u + 1u) * 128.0f, y = w_hf((uint32_t)i * 5u + 2u) * 64.0f, br = 0.30f + 0.70f * w_hf((uint32_t)i * 5u + 3u) * w_hf((uint32_t)i * 5u + 4u);
        pg_img_rect(im, (int)x, (int)y, 1, 1, PG_ARGB(255, (int)(235 * br), (int)(242 * br), (int)(255 * br)));
    }
    blit(a, im, 0, 0); pg_img_free(im);
    im = clouds(); blit(a, im, 0, 64); pg_img_free(im);
    im = ridge(0, 128, 32, rgb(0x2E3A52), rgb(0x56668A), 0.40f); blit(a, im, 0, 96); pg_img_free(im);
    /* backdrop sheet: skyline, skyline low, ridge far, ridge farthest */
    im = skyline(0); blit(b, im, 0, 0); pg_img_free(im);
    im = skyline(1); blit(b, im, 0, 32); pg_img_free(im);
    im = ridge(1, 128, 32, rgb(0x32405E), rgb(0x667AA0), 0.50f); blit(b, im, 0, 64); pg_img_free(im);
    im = ridge(2, 128, 32, rgb(0x3A486A), rgb(0x7C90B4), 0.35f); blit(b, im, 0, 96); pg_img_free(im);
    {   /* id: sheet (0 sky, 1 backdrop), x, y, w, h */
        static const int t[WK_COUNT][5] = { { 0, 0, 0, 128, 64 }, { 1, 0, 0, 128, 32 }, { 0, 0, 96, 128, 32 }, { 0, 0, 64, 128, 32 },
                                            { 1, 0, 32, 128, 32 }, { 1, 0, 64, 128, 32 }, { 1, 0, 96, 128, 32 } };
        for (int i = 0; i < WK_COUNT; i++) { bk_sheet[i] = t[i][0]; rk[i].x = t[i][1]; rk[i].y = t[i][2]; rk[i].w = t[i][3]; rk[i].h = t[i][4]; }
    }
    tsk = finish(a);
    tbk = finish(b);
}

void w_tex_env_init(void)
{
    paint_ground();
    paint_walls();
    paint_facades();
    paint_shops();
    paint_props();
    paint_backdrop();
}

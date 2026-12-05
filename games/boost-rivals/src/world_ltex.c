/* world_ltex.c - the per-location kit textures.  Eight 128 x 128 sheets (2 structure, 3 nature, 2 street, 1 features) painted from the location's
 * palette (loc.h WPal) and dithered to 15 bit.  Painted AFTER pg3d_atlas_restore() on every location load, so the atlas always returns
 * to the level it had after the shared textures.  Budget: 6 sheets = 98,304 texels (the hard cap is 8 sheets = 131,072); the paint time
 * is logged on every load ("kit textures: ...").  Nothing here runs per frame.  All images are original; no words, no logos. */
#include "loc.h"

enum { SH_STRUCT_A, SH_STRUCT_B, SH_NATURE_A, SH_NATURE_B, SH_STREET_A, SH_STREET_B };

typedef struct { uint8_t sh, x, y, w, h; } RoleRect;
static const RoleRect RR[KR_COUNT] = {
    [KR_FAC0] = { 0, 0, 0, 64, 64 },  [KR_FAC1] = { 0, 64, 0, 64, 64 }, [KR_FAC2] = { 0, 0, 64, 64, 64 }, [KR_FAC3] = { 0, 64, 64, 64, 64 },
    [KR_SHOP0] = { 1, 0, 0, 64, 32 }, [KR_SHOP1] = { 1, 64, 0, 64, 32 },
    [KR_ROOF_TILE] = { 1, 0, 32, 32, 32 }, [KR_ROOF_FLAT] = { 1, 32, 32, 32, 32 }, [KR_ROOF_METAL] = { 1, 64, 32, 32, 32 }, [KR_WALL] = { 1, 96, 32, 32, 32 },
    [KR_STEEL] = { 1, 0, 64, 32, 32 }, [KR_CONC] = { 1, 32, 64, 32, 32 }, [KR_BRICK] = { 1, 64, 64, 32, 32 }, [KR_GLASS] = { 1, 96, 64, 32, 32 },
    [KR_CONT0] = { 1, 0, 96, 32, 32 }, [KR_CONT1] = { 1, 32, 96, 32, 32 }, [KR_CONT2] = { 1, 64, 96, 32, 32 },
    [KR_T_BROAD] = { 2, 0, 0, 64, 64 }, [KR_T_PINE] = { 2, 64, 0, 64, 64 }, [KR_T_PALM] = { 2, 0, 64, 64, 64 }, [KR_T_CYPRESS] = { 2, 64, 64, 64, 64 },
    [KR_BARK] = { 3, 0, 0, 32, 32 }, [KR_ROCK] = { 3, 32, 0, 32, 32 }, [KR_SAND] = { 3, 64, 0, 32, 32 }, [KR_BUSH] = { 3, 0, 32, 32, 32 },
    [KR_REED] = { 3, 32, 32, 32, 32 }, [KR_CLIFF] = { 3, 64, 32, 64, 32 }, [KR_WATER] = { 3, 0, 64, 64, 32 },
    [KR_AWN0] = { 4, 0, 0, 64, 16 }, [KR_AWN1] = { 4, 0, 16, 64, 16 }, [KR_AWN2] = { 4, 0, 32, 64, 16 }, [KR_AWN3] = { 4, 0, 48, 64, 16 },
    [KR_SIGN0] = { 4, 64, 0, 64, 32 }, [KR_SIGN1] = { 4, 64, 32, 64, 32 }, [KR_SIGN2] = { 4, 64, 64, 64, 32 }, [KR_SIGN3] = { 4, 64, 96, 64, 32 },
    [KR_NEON0] = { 4, 0, 64, 64, 16 }, [KR_NEON1] = { 4, 0, 80, 64, 16 }, [KR_NEON2] = { 4, 0, 96, 64, 16 }, [KR_NEON3] = { 4, 0, 112, 64, 16 },
    [KR_HAZARD] = { 5, 0, 0, 32, 32 }, [KR_POLE] = { 5, 32, 0, 32, 32 }, [KR_PLANK] = { 5, 64, 0, 32, 32 },
    [KR_CARBODY] = { 5, 0, 32, 64, 32 }, [KR_LIVERY] = { 5, 64, 32, 64, 32 }, [KR_FLAG] = { 5, 0, 64, 64, 32 }, [KR_TRAMSIDE] = { 5, 64, 64, 64, 32 },
    [KR_CARCAB] = { 5, 0, 96, 64, 16 },
    [KR_T_BIRCH] = { 6, 0, 0, 64, 64 }, [KR_T_JUNGLE] = { 6, 64, 0, 64, 64 }, [KR_T_DEAD] = { 6, 0, 64, 64, 64 }, [KR_CACTUS] = { 6, 64, 64, 64, 64 },
    [KR_SNOW] = { 7, 0, 0, 32, 32 }, [KR_ICE] = { 7, 32, 0, 32, 32 }, [KR_LAVA] = { 7, 64, 0, 32, 32 }, [KR_FALLS] = { 7, 96, 0, 32, 32 },
    [KR_TANK] = { 7, 0, 32, 32, 32 }, [KR_ASPHALT] = { 7, 32, 32, 32, 32 }, [KR_FIELD] = { 7, 64, 32, 32, 32 }, [KR_SPARK] = { 7, 96, 32, 32, 32 },
    [KR_CANYON] = { 7, 0, 64, 64, 32 }, [KR_HULL] = { 7, 64, 64, 64, 32 }, [KR_TRAIN] = { 7, 0, 96, 64, 32 }, [KR_BARN] = { 7, 64, 96, 64, 32 },
};
PG_Image *lt2_carcab(void); PG_Image *lt2_birch(const WPal *p); PG_Image *lt2_jungle(const WPal *p); PG_Image *lt2_dead(const WPal *p); PG_Image *lt2_cactus(const WPal *p);
PG_Image *lt2_snow(const WPal *p); PG_Image *lt2_ice(const WPal *p); PG_Image *lt2_lava(const WPal *p); PG_Image *lt2_falls(const WPal *p);
PG_Image *lt2_tank(const WPal *p); PG_Image *lt2_asphalt(const WPal *p); PG_Image *lt2_field(const WPal *p); PG_Image *lt2_spark(void);
PG_Image *lt2_canyon(const WPal *p); PG_Image *lt2_hull(const WPal *p); PG_Image *lt2_train(const WPal *p); PG_Image *lt2_barn(const WPal *p);
static PG_Tex g_tex[KR_SHEET_N];
static int g_texels, g_ms_x10, g_have;

BR_UV lt_uv(int role)
{
    if (role < 0 || role >= KR_COUNT) role = 0;
    const RoleRect *r = &RR[role];
    BR_UV u = { ((float)r->x + 0.5f) / 128.0f, ((float)r->y + 0.5f) / 128.0f, ((float)(r->x + r->w) - 0.5f) / 128.0f, ((float)(r->y + r->h) - 0.5f) / 128.0f };
    return u;
}
int    lt_cat(int role) { return SC_KA0 + RR[role < 0 || role >= KR_COUNT ? 0 : role].sh; }
PG_Tex lt_tex(int cat) { int k = cat - SC_KA0; return g_tex[k < 0 || k >= KR_SHEET_N ? 0 : k]; }
int    lt_texels(void) { return g_texels; }
int    lt_ms_x10(void) { return g_ms_x10; }
void   lt_rect(int role, int *x, int *y, int *w, int *h) { const RoleRect *r = &RR[role]; *x = r->x; *y = r->y; *w = r->w; *h = r->h; }

/* ---------------------------------------------------------------- pixel helpers */
static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }
static float chn(uint32_t c, int sh) { return (float)((c >> sh) & 255u); }
static uint32_t ucol(float r, float g, float b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return PG_ARGB(255, (int)r, (int)g, (int)b);
}
uint32_t lt_mix(uint32_t a, uint32_t b, float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return ucol(chn(a, 16) + (chn(b, 16) - chn(a, 16)) * t, chn(a, 8) + (chn(b, 8) - chn(a, 8)) * t, chn(a, 0) + (chn(b, 0) - chn(a, 0)) * t);
}
static uint32_t shd(uint32_t c, float k) { return ucol(chn(c, 16) * k, chn(c, 8) * k, chn(c, 0) * k); }
static void put(PG_Image *im, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = c; }
static void rct(PG_Image *im, int x, int y, int w, int h, uint32_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(im, i, j, c);
}
static float nz(uint32_t seed, int x, int y, int w, int h, int cell) { return w_tnoise(seed, x, y, w, h, cell); }

/* a sub-image the size of a role, painted then copied into its sheet */
static void place(WLTex *lt, int role, PG_Image *im)
{
    const RoleRect *r = &RR[role];
    PG_Image *sh = lt->img[r->sh];
    for (int j = 0; j < im->h && j < r->h; j++)
        for (int i = 0; i < im->w && i < r->w; i++) sh->px[(r->y + j) * sh->w + r->x + i] = im->px[j * im->w + i];
    pg_img_free(im);
}

/* ---------------------------------------------------------------- facades: 64 x 64 = 4 bays x 4 floors */
static void dimpx(PG_Image *im, int x, int y, float k)
{
    if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = shd(im->px[y * im->w + x], k);
}
static void mixpx(PG_Image *im, int x, int y, uint32_t c, float t)
{
    if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = lt_mix(im->px[y * im->w + x], c, t);
}
/* one window.  States (picked per window, so no two neighbours repeat): dark glass with a sky reflection, warm light, warm light behind a
 * half-drawn curtain, cool light (a screen), blinds, closed shutters.  Every opening is recessed: shadow along the top and the near
 * side, a sill below; a lit window throws a faint glow onto the wall around it. */
static void window(PG_Image *im, int x, int y, int w, int h, const WPal *p, uint32_t seed, int force_lit)
{
    float r = w_hf(seed + 3u);
    int st;                                   /* 0 dark, 1 warm, 2 warm + curtain, 3 blinds, 4 cool, 5 shutters */
    if (force_lit >= 0) st = force_lit ? 1 : 0;
    else if (r < p->lit_frac * 0.55f) st = 1;
    else if (r < p->lit_frac * 0.80f) st = 2;
    else if (r < p->lit_frac * 0.92f) st = 4;
    else if (r < p->lit_frac * 0.92f + 0.12f) st = 3;
    else if (r < p->lit_frac * 0.92f + 0.20f) st = 5;
    else st = 0;
    uint32_t glass = rgb(p->glass[1]);
    uint32_t base = rgb(p->lit[st == 4 ? 1 : (w_hf(seed + 7) < 0.7f ? 0 : 1)]);
    uint32_t c;
    for (int j = 0; j < h; j++) {
        float gj = (float)j / (float)h;
        for (int i = 0; i < w; i++) {
            if (st == 1 || st == 2 || st == 4) {
                float g = 0.74f + 0.26f * (1.0f - gj);                                    /* ceiling light: brighter at the top of the room */
                put(im, x + i, y + j, shd(base, g * (0.92f + 0.12f * w_hf(seed + (uint32_t)(i * 7 + j)))));
            } else if (st == 5) {
                float line = (i % 3 == 2) ? 0.7f : 1.0f;                                  /* slatted shutters */
                put(im, x + i, y + j, shd(lt_mix(rgb(p->accent), rgb(p->wall[1]), 0.25f), 0.7f * line * (1.0f - 0.35f * p->dusk)));
            } else {
                float g = 1.1f - 0.7f * gj;                                               /* sky reflection fades downward */
                c = lt_mix(shd(glass, 0.85f), lt_mix(glass, rgb(p->glass[0]), 0.7f), g);
                put(im, x + i, y + j, shd(c, 1.0f - 0.45f * p->dusk * 0.5f));
            }
        }
    }
    if (st == 2 && w >= 5) {                                                              /* a curtain drawn over one side */
        uint32_t cur = shd(rgb(p->awning[(seed >> 3) & 3]), 0.8f);
        int cw = w / 3 + 1;
        for (int j = 0; j < h; j++) for (int i = 0; i < cw; i++) put(im, x + ((seed & 1u) ? i : w - 1 - i), y + j, shd(cur, 0.85f + 0.15f * (float)((i + j) & 1)));
    }
    if (st == 3) for (int j = 1; j < h; j += 2) rct(im, x, y + j, w, 1, shd(rgb(p->trim), 0.75f));   /* blinds */
    if ((st == 1 || st == 2 || st == 4) && w >= 6 && h >= 8) { rct(im, x + w / 2, y, 1, h, shd(base, 0.55f)); rct(im, x, y + h / 2, w, 1, shd(base, 0.6f)); }
    if (st == 0 && w >= 6) rct(im, x + w / 2, y, 1, h, shd(rgb(p->trim), 0.7f));
    for (int i = 0; i < w; i++) { dimpx(im, x + i, y, 0.5f); if (h > 4) dimpx(im, x + i, y + 1, 0.75f); }   /* the reveal: shadow under the lintel */
    for (int j = 0; j < h; j++) dimpx(im, x, y + j, 0.78f);
    uint32_t tr = shd(rgb(p->trim), 1.0f - 0.5f * p->dusk);                                /* frame + sill */
    rct(im, x - 1, y - 1, w + 2, 1, shd(tr, 0.8f)); rct(im, x - 1, y + h, w + 2, 2, tr);
    rct(im, x - 1, y, 1, h, shd(tr, 0.85f)); rct(im, x + w, y, 1, h, shd(tr, 0.85f));
    if (st == 1 || st == 2 || st == 4) {                                                   /* light spill on the wall around the opening */
        for (int i = -2; i < w + 2; i++) { mixpx(im, x + i, y - 2, base, 0.16f); mixpx(im, x + i, y + h + 2, base, 0.22f); }
        for (int j = -1; j < h + 2; j++) { mixpx(im, x - 2, y + j, base, 0.16f); mixpx(im, x + w + 1, y + j, base, 0.16f); }
    }
}
static void wall_fill(PG_Image *im, uint32_t base, uint32_t seed, float grain)
{
    for (int y = 0; y < im->h; y++)
        for (int x = 0; x < im->w; x++) {
            float n = nz(seed, x, y, im->w, im->h, 8) * 0.55f + nz(seed + 3, x, y, im->w, im->h, 2) * 0.45f;
            put(im, x, y, shd(base, 1.0f - grain + grain * 2.0f * n));
        }
}
static PG_Image *paint_fac(int v, const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    float dk = 1.0f - 0.55f * p->dusk;
    uint32_t seed = 4100u + (uint32_t)v * 77u;
    switch (v) {
    case 0: {   /* plaster with shutters */
        uint32_t base = lt_mix(rgb(p->wall[0]), rgb(p->wall[1]), 0.5f);
        wall_fill(im, shd(base, dk), seed, 0.08f);
        for (int f = 0; f < 4; f++) for (int b = 0; b < 4; b++) {
            int cx = b * 16 + 8, cy = f * 16 + 3;
            window(im, cx - 3, cy + 1, 6, 9, p, seed + (uint32_t)(f * 5 + b), -1);
            uint32_t sh = shd(rgb(p->accent), 0.8f * dk);
            rct(im, cx - 6, cy, 2, 11, sh); rct(im, cx + 4, cy, 2, 11, sh);           /* shutters */
        }
        for (int f = 0; f < 4; f++) rct(im, 0, f * 16 + 14, 64, 1, shd(rgb(p->wall[0]), 0.7f * dk));  /* floor line */
        break; }
    case 1: {   /* brick */
        uint32_t base = rgb(p->wall[2]);
        for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
            int row = y / 3, off = (row & 1) * 4;
            int mortar = (y % 3 == 2) || ((x + off) % 8 == 7);
            float n = 0.86f + 0.28f * w_hf(seed + (uint32_t)(row * 31 + (x + off) / 8));
            put(im, x, y, mortar ? shd(base, 0.55f * dk) : shd(base, n * dk));
        }
        for (int f = 0; f < 4; f++) for (int b = 0; b < 4; b++) {
            int cx = b * 16 + 8, cy = f * 16 + 3;
            window(im, cx - 3, cy + 1, 6, 9, p, seed + (uint32_t)(f * 5 + b), -1);
            rct(im, cx - 4, cy - 2, 8, 2, shd(rgb(p->wall[3]), dk));                  /* stone lintel */
        }
        break; }
    case 2: {   /* glass curtain */
        wall_fill(im, shd(rgb(p->glass[0]), 0.8f * dk), seed, 0.05f);
        for (int f = 0; f < 4; f++) for (int b = 0; b < 4; b++) window(im, b * 16 + 1, f * 16 + 2, 14, 11, p, seed + (uint32_t)(f * 9 + b), -1);
        for (int f = 0; f < 4; f++) rct(im, 0, f * 16 + 14, 64, 2, shd(rgb(p->trim), 0.85f * dk));
        for (int b = 0; b < 4; b++) rct(im, b * 16, 0, 1, 64, shd(rgb(p->trim), 0.9f * dk));
        break; }
    default: {  /* concrete with balconies */
        wall_fill(im, shd(rgb(p->wall[3]), dk), seed, 0.1f);
        for (int f = 0; f < 4; f++) for (int b = 0; b < 4; b++) {
            int cx = b * 16, cy = f * 16;
            window(im, cx + 4, cy + 2, 8, 9, p, seed + (uint32_t)(f * 7 + b), -1);
            rct(im, cx + 1, cy + 11, 14, 2, shd(rgb(p->wall[0]), 0.9f * dk));          /* balcony slab */
            rct(im, cx + 1, cy + 10, 14, 1, shd(rgb(p->trim), 0.8f * dk));             /* rail */
            if (w_hf(seed + (uint32_t)(f * 13 + b)) < 0.3f) rct(im, cx + 3, cy + 8, 3, 3, shd(rgb(p->leaf[1]), dk));   /* a pot plant */
        }
        break; }
    }
    return im;
}

static PG_Image *paint_shop(int v, const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    float dk = 1.0f - 0.5f * p->dusk;
    wall_fill(im, shd(rgb(p->wall[v ? 3 : 0]), dk), 5200u + (uint32_t)v, 0.07f);
    int n = v ? 2 : 3, w = 64 / n;
    for (int i = 0; i < n; i++) {
        int x0 = i * w + 2, ww = w - 4;
        uint32_t warm = rgb(p->lit[(i + v) & 1]);
        for (int y = 6; y < 28; y++) {
            float g = 1.0f - 0.35f * (float)(y - 6) / 22.0f;
            for (int x = x0; x < x0 + ww; x++) put(im, x, y, shd(warm, g * (0.9f + 0.2f * w_hf(5300u + (uint32_t)(x * 5 + y)))));
        }
        /* goods: coloured blocks on shelves, no words */
        for (int s = 0; s < 3; s++) for (int k = 0; k < ww / 4; k++)
            if (w_hf(5400u + (uint32_t)(i * 50 + s * 17 + k)) < 0.7f) rct(im, x0 + 1 + k * 4, 9 + s * 6, 3, 4, shd(rgb(p->neon[(k + s) & 3]), 0.8f));
        rct(im, x0 + ww / 2 - 1, 6, 1, 22, shd(rgb(p->trim), 0.8f));                    /* mullion */
        rct(im, x0 - 1, 4, ww + 2, 2, shd(rgb(p->trim), dk));                           /* fascia */
        rct(im, x0 - 1, 28, ww + 2, 3, shd(rgb(p->wall[2]), 0.8f * dk));                 /* stall riser */
    }
    return im;
}

/* ---------------------------------------------------------------- plain materials */
static PG_Image *paint_roof_tile(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    uint32_t c = rgb(p->roof[0]);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        int row = y / 4, off = (row & 1) * 3;
        int edge = (y % 4 == 3) || ((x + off) % 6 == 5);
        float n = 0.85f + 0.3f * w_hf(6000u + (uint32_t)(row * 11 + (x + off) / 6));
        put(im, x, y, shd(c, edge ? 0.55f : n));
    }
    return im;
}
static PG_Image *paint_roof_flat(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    wall_fill(im, rgb(p->roof[1]), 6100u, 0.14f);
    rct(im, 4, 5, 6, 5, shd(rgb(p->wall[3]), 0.8f)); rct(im, 18, 18, 8, 6, shd(rgb(p->wall[3]), 0.7f));   /* plant rooms */
    pg_img_disc(im, 24, 8, 3, shd(rgb(p->trim), 0.7f));
    return im;
}
static PG_Image *paint_roof_metal(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(rgb(p->roof[1]), (x % 4 < 2 ? 1.0f : 0.78f) * (0.94f + 0.1f * w_hf(6200u + (uint32_t)(y)))));
    return im;
}
static PG_Image *paint_wall(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    wall_fill(im, rgb(p->wall[0]), 6300u, 0.1f);
    return im;
}
static PG_Image *paint_steel(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    uint32_t c = rgb(p->paint[0]);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(c, 0.92f + 0.12f * nz(6400u, x, y, 32, 32, 4)));
    for (int x = 2; x < 32; x += 8) for (int y = 2; y < 32; y += 8) put(im, x, y, shd(c, 0.55f));   /* rivets */
    rct(im, 0, 0, 32, 2, shd(c, 1.25f)); rct(im, 0, 30, 32, 2, shd(c, 0.6f));
    return im;
}
static PG_Image *paint_conc(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    wall_fill(im, rgb(p->wall[3]), 6500u, 0.12f);
    rct(im, 0, 15, 32, 1, shd(rgb(p->wall[3]), 0.6f)); rct(im, 15, 0, 1, 32, shd(rgb(p->wall[3]), 0.65f));
    return im;
}
static PG_Image *paint_brick(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        int row = y / 3, off = (row & 1) * 4;
        int m = (y % 3 == 2) || ((x + off) % 8 == 7);
        put(im, x, y, shd(rgb(p->wall[2]), m ? 0.55f : 0.85f + 0.3f * w_hf(6600u + (uint32_t)(row * 31 + (x + off) / 8))));
    }
    return im;
}
static PG_Image *paint_glass(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(p->glass[0]), shd(rgb(p->glass[1]), 0.6f));
    pg_img_line(im, 0, 24, 20, 0, 3, lt_mix(rgb(p->glass[0]), 0xFFFFFFFFu, 0.2f));
    rct(im, 0, 0, 32, 1, rgb(p->trim)); rct(im, 0, 31, 32, 1, rgb(p->trim));
    return im;
}
static PG_Image *paint_cont(int v, const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    uint32_t c = rgb(p->paint[1 + v % 3]);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(c, (x % 4 < 2 ? 1.0f : 0.8f) * (0.95f + 0.1f * w_hf(6700u + (uint32_t)(y + v)))));
    rct(im, 0, 0, 32, 1, shd(c, 0.55f)); rct(im, 0, 31, 32, 1, shd(c, 0.55f)); rct(im, 0, 0, 1, 32, shd(c, 0.6f)); rct(im, 31, 0, 1, 32, shd(c, 0.6f));
    return im;
}

/* ---------------------------------------------------------------- nature */
static void blob(PG_Image *im, float cx, float cy, float r, uint32_t seed, uint32_t dark, uint32_t mid, uint32_t light)
{
    for (int y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; y++)
        for (int x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; x++) {
            float dx = (float)x - cx, dy = (float)y - cy, d = sqrtf(dx * dx + dy * dy);
            if (d > r + 0.8f * sinf((float)(x * 3 + y * 5) * 0.9f + (float)seed)) continue;
            float lit = (-dx * 0.5f - dy * 0.8f) / (r + 1.0f);                        /* light from upper left */
            float n = w_hf(seed + (uint32_t)(y * 131 + x));
            uint32_t c = lit > 0.25f ? light : lit > -0.2f ? mid : dark;
            put(im, x, y, shd(c, 0.88f + 0.24f * n));
        }
}
static PG_Image *paint_card_broad(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    rct(im, 29, 38, 6, 26, shd(rgb(p->bark), 0.9f)); rct(im, 29, 38, 2, 26, shd(rgb(p->bark), 1.2f));
    uint32_t d = rgb(p->leaf[0]), m = rgb(p->leaf[1]), l = rgb(p->leaf[2]);
    blob(im, 32, 26, 20, 11, d, m, l);
    blob(im, 20, 30, 12, 21, d, m, l); blob(im, 44, 30, 12, 31, d, m, l); blob(im, 32, 14, 12, 41, d, m, l);
    return im;
}
static PG_Image *paint_card_pine(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    rct(im, 30, 52, 4, 12, shd(rgb(p->bark), 0.8f));
    for (int t = 0; t < 6; t++) {
        int y0 = 4 + t * 8, hw = 6 + t * 4;
        for (int y = y0; y < y0 + 14 && y < 58; y++) {
            float f = (float)(y - y0) / 14.0f;
            int half = (int)((float)hw * f + 1);
            for (int x = -half; x <= half; x++) {
                float side = (float)x / (float)(half + 1);
                float lum = 0.75f - 0.4f * side - 0.3f * f;
                uint32_t c = lt_mix(rgb(p->leaf[0]), rgb(p->leaf[2]), lum);
                put(im, 32 + x, y, shd(c, 0.85f + 0.3f * w_hf(7000u + (uint32_t)(y * 63 + x))));
            }
        }
    }
    return im;
}
static PG_Image *paint_card_palm(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 22; y < 64; y++) {                                                    /* curved trunk, ringed */
        float bend = 3.5f * sinf((float)(64 - y) * 0.06f);
        int cx = (int)(31.0f + bend);
        for (int x = -2; x <= 2; x++) put(im, cx + x, y, shd(rgb(p->bark), (y % 4 < 2 ? 1.0f : 0.8f) * (1.1f - 0.12f * (float)abs(x))));
    }
    float cx = 34.0f, cy = 22.0f;
    for (int f = 0; f < 9; f++) {                                                      /* fronds: arcs drooping outward */
        float a = (float)f / 9.0f * PG_TAU + 0.3f;
        float dx = cosf(a), len = 25.0f - 3.0f * fabsf(sinf(a));
        for (int k = 0; k < 40; k++) {
            float t = (float)k / 40.0f;
            float x = cx + dx * len * t, y = cy - 8.0f * sinf(t * 3.1f) * (0.7f + 0.3f * sinf(a)) + 11.0f * t * t + sinf(a) * 5.0f * t;
            uint32_t c = lt_mix(rgb(p->leaf[1]), rgb(p->leaf[2]), 0.5f + 0.5f * sinf(a + t));
            int w = (int)(3.0f * (1.0f - t) + 1.0f);
            for (int j = -w / 2; j <= w / 2; j++) put(im, (int)x, (int)y + j, shd(c, 0.85f + 0.3f * w_hf(7100u + (uint32_t)(f * 41 + k))));
        }
    }
    pg_img_disc(im, 33, 24, 2.6f, shd(rgb(p->bark), 0.7f));
    return im;
}
static PG_Image *paint_card_cypress(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    for (int y = 2; y < 62; y++) {
        float f = (float)y / 62.0f;
        float w = 11.0f * sinf(f * 2.9f + 0.1f) * (0.7f + 0.3f * (1.0f - f)) + 1.0f;
        for (int x = -(int)w; x <= (int)w; x++) {
            float side = w > 1 ? (float)x / w : 0;
            uint32_t c = lt_mix(rgb(p->leaf[0]), rgb(p->leaf[1]), 0.5f - 0.5f * side);
            put(im, 32 + x, y, shd(c, 0.8f + 0.35f * w_hf(7200u + (uint32_t)(y * 63 + x))));
        }
    }
    return im;
}
static PG_Image *paint_bark(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(rgb(p->bark), (0.7f + 0.5f * nz(7300u, x * 3, y, 32, 32, 2)) * (x % 5 == 0 ? 0.7f : 1.0f)));
    return im;
}
static PG_Image *paint_rock(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float n = nz(7400u, x, y, 32, 32, 8) * 0.6f + nz(7410u, x, y, 32, 32, 2) * 0.4f;
        put(im, x, y, shd(rgb(p->rock), 0.6f + 0.8f * n));
    }
    return im;
}
static PG_Image *paint_sand(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(rgb(p->sand), 0.85f + 0.2f * nz(7500u, x, y, 32, 32, 4) + 0.08f * w_hf(7510u + (uint32_t)(y * 32 + x))));
    return im;
}
static PG_Image *paint_bush(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0x00000000u);
    blob(im, 16, 18, 12, 31, rgb(p->leaf[0]), rgb(p->leaf[1]), rgb(p->leaf[2]));
    blob(im, 9, 21, 7, 32, rgb(p->leaf[0]), rgb(p->leaf[1]), rgb(p->leaf[2]));
    blob(im, 23, 21, 7, 33, rgb(p->leaf[0]), rgb(p->leaf[1]), rgb(p->leaf[2]));
    return im;
}
static PG_Image *paint_reed(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0x00000000u);
    for (int i = 0; i < 10; i++) {
        float x0 = 3.0f + (float)i * 2.6f, lean = (w_hf(7600u + (uint32_t)i) - 0.5f) * 8.0f, hgt = 18.0f + 12.0f * w_hf(7610u + (uint32_t)i);
        for (int k = 0; k < (int)hgt; k++) {
            float t = (float)k / hgt;
            put(im, (int)(x0 + lean * t * t), 31 - k, shd(lt_mix(rgb(p->leaf[0]), rgb(p->leaf[2]), t), 0.9f + 0.2f * w_hf(7620u + (uint32_t)(i * 40 + k))));
        }
        if (i % 3 == 0) rct(im, (int)(x0 + lean) - 1, 31 - (int)hgt, 2, 4, shd(rgb(p->bark), 0.9f));
    }
    return im;
}
static PG_Image *paint_cliff(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) {
        float n = nz(7700u, x * 2, y, 64, 32, 8) * 0.5f + nz(7710u, x, y, 64, 32, 3) * 0.5f;
        float strata = 0.85f + 0.15f * sinf((float)y * 0.9f + nz(7720u, x, y, 64, 32, 16) * 6.0f);
        put(im, x, y, shd(rgb(p->rock), (0.55f + 0.8f * n) * strata));
    }
    return im;
}
static PG_Image *paint_water(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) {
        float n = nz(7800u, x, y * 2, 64, 32, 8);
        float w = 0.5f + 0.5f * sinf((float)x * 0.35f + (float)y * 0.8f + n * 5.0f);
        put(im, x, y, lt_mix(rgb(p->water0), rgb(p->water1), w * 0.7f + n * 0.3f));
    }
    return im;
}

/* ---------------------------------------------------------------- street */
static PG_Image *paint_awn(int v, const WPal *p)
{
    PG_Image *im = pg_img_new(64, 16, 0xFF000000u);
    uint32_t a = rgb(p->awning[v & 3]), b = rgb(p->awning[(v + 1 + (v >> 1)) & 3]);
    float dk = 1.0f - 0.4f * p->dusk;
    for (int y = 0; y < 16; y++) for (int x = 0; x < 64; x++) put(im, x, y, shd(((x / 5) & 1) ? a : lt_mix(b, 0xFFF4EAD0u, 0.55f), dk * (1.05f - 0.4f * (float)y / 16.0f)));
    rct(im, 0, 13, 64, 3, shd(a, 0.7f * dk));
    return im;
}
static PG_Image *paint_sign(int v, const WPal *p)
{
    /* abstract invented art: a sun over waves, a leaping shape, a kite, a star burst; never letters */
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t bg = rgb(p->neon[(v + 2) & 3]);
    pg_img_gradient_v(im, 0, 0, 64, 32, shd(bg, 0.55f), shd(bg, 0.25f));
    uint32_t fg = rgb(p->neon[v & 3]), fg2 = rgb(p->lit[v & 1]);
    switch (v & 3) {
    case 0: pg_img_disc(im, 32, 18, 10, fg2); for (int k = 0; k < 4; k++) pg_img_line(im, 0, 22.0f + (float)k * 3, 64, 22.0f + (float)k * 3, 1.5f, k & 1 ? fg : shd(fg, 0.6f)); break;
    case 1: pg_img_star(im, 32, 16, 13, 5, 7, 0.2f, fg2); pg_img_ring(im, 32, 16, 14, 1.5f, fg); break;
    case 2: for (int k = 0; k < 5; k++) pg_img_disc(im, 8.0f + (float)k * 12.0f, 16.0f + 7.0f * sinf((float)k * 1.3f), 5, k & 1 ? fg : fg2); break;
    default: pg_img_line(im, 6, 26, 30, 6, 3, fg); pg_img_line(im, 30, 6, 58, 26, 3, fg2); pg_img_disc(im, 30, 6, 4, fg2); break;
    }
    rct(im, 0, 0, 64, 1, rgb(p->trim)); rct(im, 0, 31, 64, 1, rgb(p->trim)); rct(im, 0, 0, 1, 32, rgb(p->trim)); rct(im, 63, 0, 1, 32, rgb(p->trim));
    return im;
}
static PG_Image *paint_neon(int v, const WPal *p)
{
    PG_Image *im = pg_img_new(64, 16, 0xFF181028u);
    uint32_t c = rgb(p->neon[v & 3]);
    pg_img_rect(im, 0, 0, 64, 16, 0xFF140C20u);
    for (int k = 0; k < 5; k++) {
        float x = 4.0f + (float)k * 12.0f;
        pg_img_ring(im, x + 3, 8, 4.5f, 1.8f, k & 1 ? c : lt_mix(c, 0xFFFFFFFFu, 0.45f));
        pg_img_line(im, x + 8, 3, x + 8, 13, 1.8f, c);
    }
    return im;
}
static PG_Image *paint_hazard(void)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    pg_img_stripes(im, 6, 1, 0xFFF0C020u, 0xFF181818u);
    return im;
}
static PG_Image *paint_pole(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(rgb(p->trim), 1.15f - 0.5f * (float)(x % 8) / 8.0f));
    return im;
}
static PG_Image *paint_plank(const WPal *p)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) put(im, x, y, shd(rgb(p->bark), y % 8 == 7 ? 0.5f : (0.85f + 0.3f * nz(8000u, x * 4, y, 32, 32, 2))));
    return im;
}
static PG_Image *paint_carbody(const WPal *p)
{
    /* NEUTRAL light grey: parked cars tint it with the vertex colour, so one texture gives every paint colour */
    (void)p;
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    pg_img_gradient_v(im, 0, 0, 64, 32, 0xFFF2F2F2u, 0xFF8C8C90u);
    rct(im, 0, 10, 64, 1, 0xFFB0B0B4u); rct(im, 31, 2, 1, 18, 0xFFA8A8AEu);                 /* belt line, door gap */
    rct(im, 0, 6, 3, 4, 0xFFFFFFFFu); rct(im, 61, 6, 3, 4, 0xFFFFE0E0u);                    /* lamps */
    rct(im, 0, 24, 64, 3, 0xFF5A5A60u);
    pg_img_disc(im, 14, 26, 5.5f, 0xFF101010u); pg_img_disc(im, 50, 26, 5.5f, 0xFF101010u); pg_img_disc(im, 14, 26, 2.4f, 0xFFC0C0C0u); pg_img_disc(im, 50, 26, 2.4f, 0xFFC0C0C0u);
    return im;
}
static PG_Image *paint_livery(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t c = rgb(p->paint[3]);
    pg_img_gradient_v(im, 0, 0, 64, 32, lt_mix(c, 0xFFFFFFFFu, 0.15f), shd(c, 0.6f));
    rct(im, 0, 12, 64, 3, rgb(p->accent));
    for (int k = 0; k < 6; k++) rct(im, 3 + k * 10, 3, 8, 7, rgb(p->glass[1]));                  /* window band */
    return im;
}
static PG_Image *paint_flag(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) put(im, x, y, shd(rgb(p->neon[((x / 8) + (y / 16)) & 3]), 0.8f + 0.3f * sinf((float)x * 0.3f)));
    return im;
}
static PG_Image *paint_tramside(const WPal *p)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    uint32_t c = rgb(p->paint[3]);
    pg_img_gradient_v(im, 0, 0, 64, 32, lt_mix(c, 0xFFFFFFFFu, 0.1f), shd(c, 0.65f));
    for (int k = 0; k < 4; k++) { rct(im, 2 + k * 16, 5, 12, 12, rgb(p->glass[1])); rct(im, 2 + k * 16, 5, 12, 1, 0xFFE8E8E8u); }
    rct(im, 0, 20, 64, 3, rgb(p->accent));
    rct(im, 0, 28, 64, 4, 0xFF202020u);
    return im;
}

/* ---------------------------------------------------------------- the pass */
static double now_ms(void) { return (double)SDL_GetTicks(); }

void lt_paint(const WLoc *loc)
{
    const WPal *p = &loc->pal;
    double t0 = now_ms();
    WLTex lt;
    for (int k = 0; k < KR_SHEET_N; k++) lt.img[k] = pg_img_new(128, 128, 0xFF000000u);
    for (int v = 0; v < 4; v++) place(&lt, KR_FAC0 + v, paint_fac(v, p));
    place(&lt, KR_SHOP0, paint_shop(0, p)); place(&lt, KR_SHOP1, paint_shop(1, p));
    place(&lt, KR_ROOF_TILE, paint_roof_tile(p)); place(&lt, KR_ROOF_FLAT, paint_roof_flat(p)); place(&lt, KR_ROOF_METAL, paint_roof_metal(p));
    place(&lt, KR_WALL, paint_wall(p)); place(&lt, KR_STEEL, paint_steel(p)); place(&lt, KR_CONC, paint_conc(p)); place(&lt, KR_BRICK, paint_brick(p));
    place(&lt, KR_GLASS, paint_glass(p));
    for (int v = 0; v < 3; v++) place(&lt, KR_CONT0 + v, paint_cont(v, p));
    place(&lt, KR_T_BROAD, paint_card_broad(p)); place(&lt, KR_T_PINE, paint_card_pine(p)); place(&lt, KR_T_PALM, paint_card_palm(p)); place(&lt, KR_T_CYPRESS, paint_card_cypress(p));
    place(&lt, KR_BARK, paint_bark(p)); place(&lt, KR_ROCK, paint_rock(p)); place(&lt, KR_SAND, paint_sand(p)); place(&lt, KR_BUSH, paint_bush(p));
    place(&lt, KR_REED, paint_reed(p)); place(&lt, KR_CLIFF, paint_cliff(p)); place(&lt, KR_WATER, paint_water(p));
    for (int v = 0; v < 4; v++) { place(&lt, KR_AWN0 + v, paint_awn(v, p)); place(&lt, KR_SIGN0 + v, paint_sign(v, p)); place(&lt, KR_NEON0 + v, paint_neon(v, p)); }
    place(&lt, KR_HAZARD, paint_hazard()); place(&lt, KR_POLE, paint_pole(p)); place(&lt, KR_PLANK, paint_plank(p));
    place(&lt, KR_CARBODY, paint_carbody(p)); place(&lt, KR_LIVERY, paint_livery(p)); place(&lt, KR_FLAG, paint_flag(p)); place(&lt, KR_TRAMSIDE, paint_tramside(p));
    place(&lt, KR_CARCAB, lt2_carcab()); place(&lt, KR_T_BIRCH, lt2_birch(p)); place(&lt, KR_T_JUNGLE, lt2_jungle(p)); place(&lt, KR_T_DEAD, lt2_dead(p)); place(&lt, KR_CACTUS, lt2_cactus(p));
    place(&lt, KR_SNOW, lt2_snow(p)); place(&lt, KR_ICE, lt2_ice(p)); place(&lt, KR_LAVA, lt2_lava(p)); place(&lt, KR_FALLS, lt2_falls(p));
    place(&lt, KR_TANK, lt2_tank(p)); place(&lt, KR_ASPHALT, lt2_asphalt(p)); place(&lt, KR_FIELD, lt2_field(p)); place(&lt, KR_SPARK, lt2_spark());
    place(&lt, KR_CANYON, lt2_canyon(p)); place(&lt, KR_HULL, lt2_hull(p)); place(&lt, KR_TRAIN, lt2_train(p)); place(&lt, KR_BARN, lt2_barn(p));
    if (loc->paint) loc->paint(&lt, p);
    for (int k = 0; k < KR_SHEET_N; k++) {
        /* the alpha cards must keep their transparent texels: only the opaque sheets are filled; pg_img_ps1 keeps alpha */
        pg_img_ps1(lt.img[k]);
        g_tex[k] = pg3d_texture(lt.img[k]);
        pg_img_free(lt.img[k]);
    }
    g_texels = KR_SHEET_N * 128 * 128;
    g_ms_x10 = (int)((now_ms() - t0) * 10.0);
    g_have = 1;
    pg_log("kit textures: %d sheets, %d texels (budget 8 sheets = 131072), painted in %.1f ms, atlas used %d", KR_SHEET_N, g_texels, (double)g_ms_x10 / 10.0, pg3d_atlas_used());
    (void)g_have;
}

/* ---------------------------------------------------------------- deferred painting.  The first location is loaded inside the
 * track module's init, before the cars, effects and HUD have painted their textures; so a load only REQUESTS a texture set and the
 * first frame of the world scene (br_scenery_render, backdrop phase) services it: the atlas is checkpointed once after all shared
 * textures exist, and every later load restores that checkpoint (dropping the previous location's sheets) before it paints. */
void w2_override_clear(void);   /* world_tex_env.c: drop the previous location's ground sheets */
static const WLoc *g_want;
static int g_need, g_saved;
void lt_request(const WLoc *l) { g_want = l; g_need = 1; }
void lt_service(void)
{
    if (!g_need) return;
    g_need = 0;
    if (!g_saved) { pg3d_atlas_save(); g_saved = 1; }
    else pg3d_atlas_restore();
    w2_override_clear();
    if (g_want) lt_paint(g_want);
    else { g_texels = 0; memset(g_tex, 0, sizeof g_tex); }
    w_dev_loaded(g_want ? g_want->id : "legacy");
}
int lt_atlas_checkpointed(void) { return g_saved; }

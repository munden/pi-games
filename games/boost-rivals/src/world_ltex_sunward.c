/* world_ltex_sunward.c - the texture hooks of the Sunward Coast locations (kit_sunward.h).  Each hook runs after the stock palette painters
 * and overwrites the rectangles of a few kit roles, so the stock props wear this location's materials:
 *   KR_CONC    the warehouse wall: ribbon windows over ribbed cladding (Marina docks) or stained panels (Quarry)
 *   KR_HAZARD  the roller doors of the warehouse and the paint of the crane jib: slatted shutters with vision slots and a hazard foot
 *   KR_CLIFF   the rock slab: limestone strata with grass ledges (Gull Head), ochre terraces (Terracotta), pale benches (Quarry)
 *   KR_CANYON  the canyon wall slab, KR_FIELD vineyard rows, KR_TANK cement or lime silo, KR_BARN farm stone, KR_BRICK old stone blocks
 * Original procedural art, no words or logos.  Painted into the 128 x 128 sheets through lt_rect (world_ltex.c). */
#include "kit_sunward.h"

static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }
static float chn(uint32_t c, int sh) { return (float)((c >> sh) & 255u); }
static uint32_t ucol(float r, float g, float b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return PG_ARGB(255, (int)r, (int)g, (int)b);
}
static uint32_t shd(uint32_t c, float k) { return ucol(chn(c, 16) * k, chn(c, 8) * k, chn(c, 0) * k); }
static float nz(uint32_t seed, int x, int y, int w, int h, int cell) { return w_tnoise(seed, x, y, w, h, cell); }

/* a role's rectangle in its sheet */
typedef struct { PG_Image *im; int x0, y0, w, h; } Rc;
static Rc rc(WLTex *lt, int role)
{
    Rc r;
    int x, y, w, h;
    lt_rect(role, &x, &y, &w, &h);
    r.im = lt->img[lt_cat(role) - SC_KA0]; r.x0 = x; r.y0 = y; r.w = w; r.h = h;
    return r;
}
static void put(Rc *r, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < r->w && y < r->h) r->im->px[(r->y0 + y) * r->im->w + r->x0 + x] = c; }
static uint32_t get(Rc *r, int x, int y) { return r->im->px[(r->y0 + y) * r->im->w + r->x0 + x]; }
static void box(Rc *r, int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) put(r, i, j, c); }

/* ---------------------------------------------------------------- walls */
/* warehouse wall tile (4 m x 4 m): ribbed cladding, a ribbon window band, a darker kick plate.  ribbon = 0: a blank panel wall with joints and rust streaks. */
static void wall_tile(WLTex *lt, int role, uint32_t base, uint32_t sky, uint32_t deep, int ribbon, float dusk, uint32_t stripe)
{
    Rc r = rc(lt, role);
    for (int y = 0; y < r.h; y++)
        for (int x = 0; x < r.w; x++) {
            float rib = (x & 1) ? 0.93f : 1.04f;
            float n = 0.92f + 0.14f * nz(31001u, x, y, r.w, r.h, 4);
            float k = rib * n * (1.0f - 0.25f * dusk);
            if (y >= 26) k *= 0.78f;                                   /* kick plate */
            put(&r, x, y, shd(base, k));
        }
    box(&r, 0, 0, r.w, 1, shd(base, 0.62f));                           /* the joint between two stacked tiles */
    box(&r, 0, r.h - 1, r.w, 1, shd(base, 0.7f));
    if (stripe) box(&r, 0, 24, r.w, 2, stripe);                        /* a painted band above the kick plate */
    if (ribbon) {
        for (int y = 8; y < 15; y++)
            for (int x = 1; x < r.w - 1; x++) {
                float g = (float)(y - 8) / 7.0f;
                uint32_t c = lt_mix(sky, deep, g);
                if (((x + 3) & 7) == 0) c = shd(base, 0.8f);           /* mullions */
                put(&r, x, y, shd(c, 1.0f - 0.35f * dusk));
            }
        box(&r, 1, 7, r.w - 2, 1, shd(base, 0.55f));                   /* lintel shadow */
        box(&r, 1, 15, r.w - 2, 1, shd(base, 1.18f));                  /* sill */
        for (int x = 4; x < r.w - 4; x += 8)                           /* a glint across two panes */
            put(&r, x + 1, 9, lt_mix(get(&r, x + 1, 9), 0xFFFFFFFFu, 0.45f));
    } else {
        for (int x = 0; x < r.w; x += 16) box(&r, x, 1, 1, r.h - 2, shd(base, 0.7f));      /* panel joints */
        for (int i = 0; i < 4; i++) {                                                       /* rust and dust streaks under the roof line */
            int x = 3 + (int)(w_hsh(31100u + (uint32_t)i) % 26u), len = 6 + (int)(w_hsh(31110u + (uint32_t)i) % 12u);
            for (int y = 1; y < len; y++) put(&r, x, y, lt_mix(get(&r, x, y), 0xFF8A6040u, 0.35f * (1.0f - (float)y / (float)len)));
        }
    }
}

/* a slatted roller door with vision slots and a hazard foot */
static void door(WLTex *lt, int role, uint32_t base, uint32_t foot)
{
    Rc r = rc(lt, role);
    for (int y = 0; y < r.h; y++)
        for (int x = 0; x < r.w; x++) {
            float slat = (y % 3 == 2) ? 0.72f : 1.0f;
            put(&r, x, y, shd(base, slat * (0.94f + 0.1f * nz(31201u, x, y, r.w, r.h, 3))));
        }
    box(&r, 0, 0, r.w, 3, shd(base, 0.55f));                           /* the roller box */
    for (int k = 0; k < 4; k++) box(&r, 3 + k * 7, 5, 5, 3, 0xFF1C2630u);                  /* vision slots */
    for (int x = 0; x < r.w; x++) {                                    /* hazard foot */
        int on = ((x + 2) / 4) & 1;
        box(&r, x, r.h - 4, 1, 4, on ? foot : 0xFF22262Cu);
    }
    box(&r, 0, 0, 1, r.h, shd(base, 0.5f)); box(&r, r.w - 1, 0, 1, r.h, shd(base, 0.5f));
}

/* old stone blocks for KR_BRICK / KR_BARN: ashlar courses of different height with chiselled edges */
static void stone_blocks(Rc *r, uint32_t base, uint32_t seed, float warm)
{
    int y = 0, row = 0;
    while (y < r->h) {
        int hh = 5 + (int)(w_hsh(seed + (uint32_t)row) % 3u);
        int x = -(int)(w_hsh(seed + 77u + (uint32_t)row) % 9u);
        while (x < r->w) {
            int ww = 8 + (int)(w_hsh(seed + 900u + (uint32_t)(row * 13 + x)) % 9u);
            float tone = 0.82f + 0.3f * w_hf(seed + 400u + (uint32_t)(row * 31 + x + 40));
            uint32_t c = lt_mix(base, 0xFFD8B890u, warm * w_hf(seed + 500u + (uint32_t)(row * 17 + x + 40)));
            for (int j = 0; j < hh; j++)
                for (int i = 0; i < ww; i++) {
                    float edge = (j == 0 || i == 0) ? 0.6f : (j == hh - 1 || i == ww - 1) ? 0.78f : 1.0f;
                    put(r, x + i, y + j, shd(c, tone * edge * (0.94f + 0.12f * nz(seed, x + i, y + j, r->w, r->h, 3))));
                }
            x += ww;
        }
        y += hh; row++;
    }
}

/* ---------------------------------------------------------------- slabs and ground */
/* strata slab (64 x 32): horizontal benches in light and shade, vertical cracks, optional grass tufts on the ledges and drill-hole streaks */
static void strata(WLTex *lt, int role, uint32_t light, uint32_t mid, uint32_t dark, uint32_t tuft, float tufts, float streaks, uint32_t seed)
{
    Rc r = rc(lt, role);
    int bench = 0, y = 0;
    while (y < r.h) {
        int hh = 5 + (int)(w_hsh(seed + (uint32_t)bench) % 4u);
        for (int j = 0; j < hh && y + j < r.h; j++)
            for (int x = 0; x < r.w; x++) {
                float n = nz(seed + 5u, x, y + j, r.w, r.h, 5), face = j < 2 ? 1.12f : j > hh - 3 ? 0.62f : 0.9f;
                uint32_t c = lt_mix(light, mid, n * 0.8f + (j > hh / 2 ? 0.2f : 0.0f));
                if (((x * 7 + bench * 13) % 37) == 0 && j > 1) c = dark;                       /* a crack */
                put(&r, x, y + j, shd(c, face * (0.9f + 0.2f * w_hf(seed + (uint32_t)(x * 5 + (y + j) * 61)))));
            }
        if (tufts > 0.0f)
            for (int x = 0; x < r.w; x++)
                if (w_hf(seed + 700u + (uint32_t)(bench * 100 + x)) < tufts) { put(&r, x, y, shd(tuft, 0.9f + 0.3f * w_hf(seed + (uint32_t)x))); put(&r, x, y + 1, shd(tuft, 0.8f)); }
        y += hh; bench++;
    }
    if (streaks > 0.0f)
        for (int k = 0; k < 6; k++) {
            int x = 4 + (int)(w_hsh(seed + 900u + (uint32_t)k) % 56u);
            for (int j = 0; j < r.h; j++) if (w_hf(seed + (uint32_t)(k * 77 + j)) < streaks) put(&r, x, j, lt_mix(get(&r, x, j), dark, 0.5f));
        }
}

/* vineyard / ploughed rows (32 x 32) */
static void rows(WLTex *lt, int role, uint32_t soil, uint32_t leaf_a, uint32_t leaf_b, int period)
{
    Rc r = rc(lt, role);
    for (int y = 0; y < r.h; y++)
        for (int x = 0; x < r.w; x++) {
            int ph = x % period;
            float n = 0.88f + 0.22f * nz(31301u, x, y, r.w, r.h, 3);
            if (ph < period / 2 + 1) {
                uint32_t c = lt_mix(leaf_a, leaf_b, nz(31311u, x, y, r.w, r.h, 2));
                put(&r, x, y, shd(c, n * (ph == 0 ? 0.75f : 1.0f) * (((x + y) & 3) == 0 ? 1.15f : 1.0f)));
            } else put(&r, x, y, shd(soil, n * (0.9f + 0.15f * (float)((y >> 1) & 1))));
        }
}

/* cement / lime silo steel (32 x 32): concrete lifts, streaks */
static void silo(WLTex *lt, int role, uint32_t base, uint32_t band, float dusk)
{
    Rc r = rc(lt, role);
    for (int y = 0; y < r.h; y++)
        for (int x = 0; x < r.w; x++) {
            float k = (y % 8 == 7) ? 0.62f : 1.0f;
            float streak = 0.86f + 0.2f * nz(31401u, x * 4, y, r.w, r.h, 6);
            uint32_t c = (y >= 12 && y < 18) ? band : base;
            put(&r, x, y, shd(c, k * streak * (0.92f + 0.14f * (float)(x % 6) / 6.0f) * (1.0f - 0.25f * dusk)));
        }
}

/* ---------------------------------------------------------------- the hooks */
void sw_paint_gull(WLTex *lt, const WPal *p)
{
    wall_tile(lt, KR_CONC, lt_mix(rgb(p->wall[0]), rgb(p->wall[3]), 0.4f), 0xFF8EC4E0u, 0xFF234466u, 0, p->dusk, 0);      /* whitewashed harbour stone */
    door(lt, KR_HAZARD, lt_mix(rgb(p->awning[0]), rgb(p->paint[2]), 0.3f), 0xFFE8B23Au);                                  /* blue boathouse doors */
    strata(lt, KR_CLIFF, rgb(p->rock), shd(rgb(p->rock), 0.78f), shd(rgb(p->rock), 0.42f), rgb(p->leaf[2]), 0.18f, 0.0f, 32001u);
    silo(lt, KR_TANK, rgb(p->wall[0]), rgb(p->accent), p->dusk);
    { Rc b = rc(lt, KR_BARN); stone_blocks(&b, lt_mix(rgb(p->rock), rgb(p->wall[1]), 0.35f), 32101u, 0.3f); }
    { Rc b = rc(lt, KR_BRICK); stone_blocks(&b, lt_mix(rgb(p->wall[2]), rgb(p->rock), 0.5f), 32201u, 0.2f); }
}

void sw_paint_terracotta(WLTex *lt, const WPal *p)
{
    rows(lt, KR_FIELD, rgb(p->sand), rgb(p->leaf[0]), rgb(p->leaf[1]), 6);                                              /* vineyard rows on ochre soil */
    strata(lt, KR_CLIFF, lt_mix(rgb(p->sand), rgb(p->rock), 0.3f), rgb(p->rock), shd(rgb(p->rock), 0.5f), rgb(p->leaf[1]), 0.25f, 0.0f, 33001u);
    strata(lt, KR_CANYON, lt_mix(rgb(p->sand), rgb(p->wall[1]), 0.4f), rgb(p->rock), shd(rgb(p->rock), 0.5f), rgb(p->leaf[1]), 0.2f, 0.0f, 33011u);
    { Rc b = rc(lt, KR_BARN); stone_blocks(&b, lt_mix(rgb(p->wall[1]), rgb(p->rock), 0.4f), 33101u, 0.5f); }          /* warm farm stone */
    { Rc b = rc(lt, KR_BRICK); stone_blocks(&b, lt_mix(rgb(p->wall[2]), rgb(p->sand), 0.35f), 33201u, 0.4f); }
    wall_tile(lt, KR_CONC, lt_mix(rgb(p->wall[0]), rgb(p->sand), 0.5f), 0xFFA8CCE0u, 0xFF2C4A68u, 0, p->dusk, 0);
    door(lt, KR_HAZARD, lt_mix(rgb(p->bark), rgb(p->roof[0]), 0.3f), 0xFFD8A030u);                                       /* timber barn doors */
    silo(lt, KR_TANK, lt_mix(rgb(p->wall[0]), rgb(p->sand), 0.4f), rgb(p->roof[0]), p->dusk);
}

void sw_paint_quarry(WLTex *lt, const WPal *p)
{
    uint32_t lime = rgb(p->wall[0]);
    strata(lt, KR_CLIFF, lime, lt_mix(lime, rgb(p->sand), 0.6f), shd(rgb(p->rock), 0.55f), 0, 0.0f, 0.08f, 34001u);      /* pale limestone benches */
    strata(lt, KR_CANYON, lt_mix(lime, rgb(p->sand), 0.25f), rgb(p->sand), shd(rgb(p->rock), 0.6f), 0, 0.0f, 0.10f, 34011u);
    wall_tile(lt, KR_CONC, lt_mix(rgb(p->wall[3]), lime, 0.5f), 0xFF9CBAD0u, 0xFF30465Cu, 0, p->dusk, rgb(p->paint[2]));  /* stained cement-works panels */
    door(lt, KR_HAZARD, rgb(p->paint[2]), 0xFFF2F2F0u);                                                                    /* orange machine-shed doors */
    silo(lt, KR_TANK, lt_mix(lime, 0xFFFFFFFFu, 0.2f), rgb(p->paint[2]), p->dusk);
    { Rc b = rc(lt, KR_BARN); stone_blocks(&b, lt_mix(rgb(p->rock), lime, 0.5f), 34101u, 0.1f); }
    { Rc b = rc(lt, KR_BRICK); stone_blocks(&b, lt_mix(rgb(p->rock), lime, 0.4f), 34201u, 0.1f); }
}

void sw_paint_canal(WLTex *lt, const WPal *p)
{
    { Rc b = rc(lt, KR_BRICK); stone_blocks(&b, rgb(p->wall[2]), 35001u, 0.35f); }                                       /* the old city stone */
    { Rc b = rc(lt, KR_BARN); stone_blocks(&b, lt_mix(rgb(p->wall[2]), rgb(p->wall[1]), 0.4f), 35101u, 0.3f); }
    wall_tile(lt, KR_CONC, lt_mix(rgb(p->wall[2]), rgb(p->wall[3]), 0.5f), 0xFF7A94B0u, 0xFF243850u, 0, p->dusk, 0);
    door(lt, KR_HAZARD, lt_mix(rgb(p->bark), rgb(p->accent), 0.35f), 0xFFE8B040u);
    strata(lt, KR_CLIFF, rgb(p->wall[2]), shd(rgb(p->wall[2]), 0.8f), shd(rgb(p->wall[2]), 0.45f), rgb(p->leaf[1]), 0.1f, 0.0f, 35201u);
    silo(lt, KR_TANK, rgb(p->wall[2]), rgb(p->accent), p->dusk);
}

void sw_paint_marina(WLTex *lt, const WPal *p)
{
    wall_tile(lt, KR_CONC, lt_mix(rgb(p->wall[3]), rgb(p->paint[0]), 0.35f), 0xFFC89A9Au, 0xFF2A2848u, 1, p->dusk, rgb(p->paint[1]));   /* dockside sheds */
    door(lt, KR_HAZARD, lt_mix(rgb(p->paint[0]), rgb(p->paint[1]), 0.3f), 0xFFE8B23Au);
}

/* world_ltex_iron.c - extra texture painters of the Iron Basin locations.  Each one is called from lt_paint() after the palette pass of
 * the kit sheets and overwrites roles of the shared sheets (hoardings, shop signs, neon, hazard stripes, tanks, barns, fields ...) with pictures
 * that belong to the place: magenta and cyan neon tubes and lit signboards in the city, green gantry panels on the stack, safety stripes and
 * banded tanks at the refinery, runway lights and apron markings at the airfield, weathered barn boards and wheat furrows on the plains.
 * No words, no logos, no allocation per frame: everything is painted once at load into the sheets that lt_paint already owns. */
#include "kit_iron.h"

/* ---- tiny painter kit: a role rectangle inside its sheet */
typedef struct { uint32_t *px; int stride, x, y, w, h; } Rl;

static Rl rl_of(WLTex *lt, int role)
{
    Rl r;
    int sh = lt_cat(role) - SC_KA0;
    lt_rect(role, &r.x, &r.y, &r.w, &r.h);
    r.px = lt->img[sh]->px;
    r.stride = lt->img[sh]->w;
    return r;
}
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float hf(uint32_t x) { return (float)(hsh(x) & 0xFFFFu) / 65535.0f; }
static uint32_t col(const K_Col c) { return PG_RGB24(c); }
static uint32_t shade(uint32_t c, float k)
{
    float r = (float)((c >> 16) & 255u) * k, g = (float)((c >> 8) & 255u) * k, b = (float)(c & 255u) * k;
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    return PG_ARGB(255, (int)r, (int)g, (int)b);
}
static void px(Rl *r, int x, int y, uint32_t c)
{
    if (x >= 0 && y >= 0 && x < r->w && y < r->h) r->px[(r->y + y) * r->stride + r->x + x] = c;
}
static uint32_t gp(Rl *r, int x, int y) { return r->px[(r->y + y) * r->stride + r->x + x]; }
static void rc(Rl *r, int x, int y, int w, int h, uint32_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) px(r, i, j, c);
}
static void fill_noise(Rl *r, uint32_t c, float amt, uint32_t seed)
{
    for (int y = 0; y < r->h; y++) for (int x = 0; x < r->w; x++) px(r, x, y, shade(c, 1.0f - amt + 2.0f * amt * hf(seed + (uint32_t)(y * 131 + x))));
}
static void disc(Rl *r, int cx, int cy, int rad, uint32_t c)
{
    for (int y = cy - rad; y <= cy + rad; y++) for (int x = cx - rad; x <= cx + rad; x++)
        if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad) px(r, x, y, c);
}
/* a glowing tube: dark housing, saturated body, white-hot core */
static void tube(Rl *r, uint32_t c)
{
    rc(r, 0, 0, r->w, r->h, shade(c, 0.18f));
    for (int y = 3; y < r->h - 3; y++) {
        float d = 1.0f - (float)abs(y - r->h / 2) / (float)(r->h / 2 - 2);
        for (int x = 2; x < r->w - 2; x++) px(r, x, y, lt_mix(shade(c, 0.7f), 0xFFFFFFFFu, d > 0.7f ? (d - 0.7f) * 2.2f : 0.0f));
    }
}

/* ---- Skyline Loop: neon tubes in four colours, lit sign boards with stripes and a big disc (no words) */
void iron_paint_skyline(WLTex *lt, const WPal *pal)
{
    static const uint32_t neon[4] = { 0xFF2AC8, 0x28E0F0, 0xFFB020, 0x60FF70 };
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_NEON0 + v);
        tube(&r, 0xFF000000u | neon[v]);
        for (int x = 8; x < r.w; x += 16) rc(&r, x, 0, 1, r.h, shade(neon[v], 0.25f));    /* clamps */
    }
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_SIGN0 + v);
        uint32_t a = 0xFF000000u | neon[v], b = 0xFF000000u | neon[(v + 2) & 3];
        rc(&r, 0, 0, r.w, r.h, shade(col(pal->wall[1]), 0.25f));
        rc(&r, 2, 2, r.w - 4, r.h - 4, shade(a, 0.35f));
        disc(&r, r.w / 3, r.h / 2, r.h / 3, a);
        disc(&r, r.w / 3, r.h / 2, r.h / 6, 0xFFFFF4E0u);
        for (int i = 0; i < 4; i++) rc(&r, r.w / 2 + 2, 5 + i * 6, r.w / 2 - 8 - (i & 1) * 8, 3, b);
        rc(&r, 0, 0, r.w, 1, shade(a, 1.0f)); rc(&r, 0, r.h - 1, r.w, 1, shade(a, 1.0f));
    }
}

/* ---- Stack Interchange: gantry panels, green with white chevrons and rings, lit from above in sodium light */
void iron_paint_stack(WLTex *lt, const WPal *pal)
{
    (void)pal;
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_SIGN0 + v);
        uint32_t g = v & 1 ? 0xFF1C5C9A : 0xFF1C7A48;
        fill_noise(&r, g, 0.05f, 9100u + (uint32_t)v);
        rc(&r, 0, 0, r.w, 2, 0xFFF0F0E8u); rc(&r, 0, r.h - 2, r.w, 2, 0xFFF0F0E8u);
        rc(&r, 0, 0, 2, r.h, 0xFFF0F0E8u); rc(&r, r.w - 2, 0, 2, r.h, 0xFFF0F0E8u);
        for (int i = 0; i < (v < 2 ? 3 : 2); i++) {           /* up arrows */
            int cx = 12 + i * (v < 2 ? 20 : 28);
            rc(&r, cx - 1, 12, 3, 16, 0xFFF4F4F0u);
            for (int k = 0; k < 7; k++) rc(&r, cx - k, 6 + k, 2 * k + 1, 1, 0xFFF4F4F0u);
        }
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {         /* sodium wash from the top edge */
            float k = 1.0f - (float)y / (float)r.h * 0.4f;
            px(&r, x, y, lt_mix(gp(&r, x, y), 0xFFFFC060u, (k - 0.6f) * 0.25f));
        }
    }
}

/* ---- Refinery Mile: yellow and black safety stripes, banded storage tanks, safety-sign pictures */
void iron_paint_refinery(WLTex *lt, const WPal *pal)
{
    (void)pal;
    {
        Rl r = rl_of(lt, KR_HAZARD);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            int band = ((x + y) / 6) & 1;
            px(&r, x, y, shade(band ? 0xFFFFC020u : 0xFF20201Cu, 0.9f + 0.1f * hf(9200u + (uint32_t)(y * 77 + x))));
        }
    }
    {
        Rl r = rl_of(lt, KR_TANK);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float streak = hf(9300u + (uint32_t)x) * 0.25f * (float)y / (float)r.h;     /* rust runs down from the top */
            uint32_t c = lt_mix(0xFFD8D4C8u, 0xFF8A5A38u, streak);
            px(&r, x, y, shade(c, 0.9f + 0.1f * hf(9310u + (uint32_t)(y * 53 + x))));
        }
        rc(&r, 0, r.h / 4, r.w, 2, 0xFF8A8E94u); rc(&r, 0, r.h * 3 / 4, r.w, 2, 0xFF8A8E94u);
        rc(&r, 0, r.h / 2 - 2, r.w, 4, 0xFFC8301Cu);                                    /* a red band */
        for (int x = 0; x < r.w; x += 8) rc(&r, x, 0, 1, r.h, 0xFFB0B0A8u);
    }
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_SIGN0 + v);
        rc(&r, 0, 0, r.w, r.h, v & 1 ? 0xFFFFC020u : 0xFFF4F0E4u);
        rc(&r, 0, 0, r.w, 2, 0xFF20201Cu); rc(&r, 0, r.h - 2, r.w, 2, 0xFF20201Cu);
        if (v < 2) { for (int k = 0; k < 14; k++) rc(&r, r.w / 2 - k, 6 + 2 * k / 1 / 2 + k, 2 * k + 1, 1, 0xFF20201Cu); rc(&r, r.w / 2 - 1, 12, 3, 8, 0xFFFFC020u); }
        else { disc(&r, r.w / 2, r.h / 2, 11, 0xFFC8301Cu); disc(&r, r.w / 2, r.h / 2, 7, 0xFFF4F0E4u); rc(&r, r.w / 2 - 8, r.h / 2 - 2, 16, 4, 0xFFC8301Cu); }
    }
}

/* ---- Airfield Run: runway light colours, apron markings, signal red and white stripes */
void iron_paint_airfield(WLTex *lt, const WPal *pal)
{
    (void)pal;
    static const uint32_t lights[4] = { 0xFFFFFFFF, 0xFF30E070, 0xFF3890FF, 0xFFFF3030 };
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_NEON0 + v);
        rc(&r, 0, 0, r.w, r.h, 0xFF20242Cu);
        for (int x = 4; x < r.w; x += 12) { disc(&r, x, r.h / 2, 3, shade(lights[v], 0.6f)); disc(&r, x, r.h / 2, 2, lights[v]); }
    }
    {
        Rl r = rl_of(lt, KR_HAZARD);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) px(&r, x, y, (((x + y) / 6) & 1) ? 0xFFE83030u : 0xFFF2F2F0u);
    }
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_SIGN0 + v);
        fill_noise(&r, 0xFF3A3E46u, 0.04f, 9400u + (uint32_t)v);                          /* apron concrete */
        rc(&r, 0, r.h / 2 - 2, r.w, 4, 0xFFF0C020u);                                         /* the yellow guide line */
        if (v & 1) { rc(&r, 0, r.h / 2 - 8, 3, 16, 0xFFF0C020u); rc(&r, r.w - 3, r.h / 2 - 8, 3, 16, 0xFFF0C020u); }
        if (v >= 2) for (int k = 0; k < 6; k++) rc(&r, 6 + k * 10, 2, 5, r.h - 4, 0xFFF2F2F0u);   /* zebra stripes */
    }
}

/* ---- Silo Plains: red barn boards with a white cross-braced door, wheat furrows, faded farm signs (a sun, a wheel) */
void iron_paint_silo(WLTex *lt, const WPal *pal)
{
    (void)pal;
    {
        Rl r = rl_of(lt, KR_BARN);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float board = (x % 5 == 4) ? 0.55f : 0.9f + 0.2f * hf(9500u + (uint32_t)(x / 5));
            px(&r, x, y, shade(0xFF9C2C20u, board * (0.9f + 0.1f * hf(9510u + (uint32_t)(y * 61 + x)))));
        }
        int dx = r.w / 2 - 10, dw = 20;
        rc(&r, dx, 8, dw, r.h - 8, 0xFF6A1E18u);
        rc(&r, dx, 8, dw, 2, 0xFFF0EAD8u); rc(&r, dx, r.h - 2, dw, 2, 0xFFF0EAD8u);
        rc(&r, dx, 8, 2, r.h - 8, 0xFFF0EAD8u); rc(&r, dx + dw - 2, 8, 2, r.h - 8, 0xFFF0EAD8u);
        for (int i = 0; i < r.h - 10; i++) { px(&r, dx + 2 + i * (dw - 4) / (r.h - 10), 9 + i, 0xFFF0EAD8u); px(&r, dx + dw - 3 - i * (dw - 4) / (r.h - 10), 9 + i, 0xFFF0EAD8u); }
    }
    {
        Rl r = rl_of(lt, KR_FIELD);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float furrow = (x % 4 < 2) ? 1.0f : 0.78f;
            uint32_t c = lt_mix(0xFFC8A438u, 0xFFE8CC60u, hf(9600u + (uint32_t)(x / 4)));
            px(&r, x, y, shade(c, furrow * (0.92f + 0.12f * hf(9610u + (uint32_t)(y * 37 + x)))));
        }
    }
    for (int v = 0; v < 4; v++) {
        Rl r = rl_of(lt, KR_SIGN0 + v);
        fill_noise(&r, v & 1 ? 0xFF3A5A44u : 0xFFD8C890u, 0.06f, 9700u + (uint32_t)v);
        rc(&r, 0, 0, r.w, 2, 0xFFF0EAD8u); rc(&r, 0, r.h - 2, r.w, 2, 0xFFF0EAD8u);
        disc(&r, r.w / 2, r.h / 2, 10, v & 1 ? 0xFFE8B820u : 0xFFB8302Au);
        disc(&r, r.w / 2, r.h / 2, 5, v & 1 ? 0xFF6A4A20u : 0xFFF0EAD8u);
        for (int k = 0; k < 8; k++) { int ax = r.w / 2 + (int)(14.0f * (k < 4 ? 1.0f : -1.0f)); (void)ax; }
    }
}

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

/* ---- shared by all five: clean concrete (fine speckle, vertical form-tie lines: stretches well on tall piers) and plain galvanised pole steel */
static void iron_common(WLTex *lt, const WPal *pal, int glaze)
{
    {
        Rl r = rl_of(lt, KR_CONC);
        uint32_t c = lt_mix(col(pal->wall[3]), 0xFF9C9A94u, 0.5f);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float n = 0.88f + 0.24f * hf(8800u + (uint32_t)(y * 29 + x)) + 0.06f * hf(8900u + (uint32_t)(x / 4));
            px(&r, x, y, shade(c, n));
        }
        for (int x = 7; x < r.w; x += 16) rc(&r, x, 0, 1, r.h, shade(c, 0.78f));
        for (int x = 3; x < r.w; x += 16) for (int y = 5; y < r.h; y += 12) rc(&r, x, y, 2, 2, shade(c, 0.6f));
    }
    {
        Rl r = rl_of(lt, KR_POLE);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float k = 0.8f + 0.25f * (1.0f - (float)abs(x - r.w / 2) / (float)(r.w / 2 + 1));
            px(&r, x, y, shade(0xFFB4B8BCu, k));
        }
    }
    (void)glaze;
}

/* ---- Skyline Loop: neon tubes in four colours, lit sign boards with stripes and a big disc (no words) */
void iron_paint_skyline(WLTex *lt, const WPal *pal)
{
    iron_common(lt, pal, 0);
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
    iron_common(lt, pal, 0);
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
    iron_common(lt, pal, 0);
    (void)pal;
    {
        Rl r = rl_of(lt, KR_HAZARD);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            int band = ((x + y) / 6) & 1;
            px(&r, x, y, shade(band ? 0xFFFFC020u : 0xFF20201Cu, 0.9f + 0.1f * hf(9200u + (uint32_t)(y * 77 + x))));
        }
    }
    {   /* storage tank / column / chimney shell: weathered grey plate with weld seams, bolt rows and rust runs (stretches well on tall shapes) */
        Rl r = rl_of(lt, KR_TANK);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float streak = hf(9300u + (uint32_t)x) * 0.35f * (float)y / (float)r.h;
            uint32_t c = lt_mix(0xFFB8B4AAu, 0xFF84583Au, streak);
            float plate = hf(9320u + (uint32_t)((y / 8) * 13 + x / 11));
            px(&r, x, y, shade(c, 0.78f + 0.3f * plate * (0.95f + 0.1f * hf(9310u + (uint32_t)(y * 53 + x)))));
        }
        for (int y = 7; y < r.h; y += 8) rc(&r, 0, y, r.w, 1, 0xFF6C6A66u);              /* horizontal welds */
        for (int x = 0; x < r.w; x += 11) rc(&r, x, 0, 1, r.h, 0xFF84827Cu);             /* vertical seams */
        for (int y = 3; y < r.h; y += 8) for (int x = 2; x < r.w; x += 5) px(&r, x, y, 0xFF58565Au);   /* bolts */
        rc(&r, 0, r.h - 4, r.w, 4, 0xFF4A4C50u);                                          /* dark foot */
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
    iron_common(lt, pal, 0);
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
    {   /* hangar and airliner skin: pale corrugated sheeting, panel seams, a dirt gradient at the foot */
        Rl r = rl_of(lt, KR_STEEL);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float rib = (x % 4 < 2) ? 1.0f : 0.84f;
            float dirt = 1.0f - 0.22f * ((float)y / (float)r.h) * ((float)y / (float)r.h);
            px(&r, x, y, shade(0xFFE4E8ECu, rib * dirt * (0.96f + 0.08f * hf(9800u + (uint32_t)(y * 31 + x)))));
        }
        rc(&r, 0, 15, r.w, 1, 0xFF9AA2AAu); rc(&r, 0, 0, r.w, 1, 0xFFB8C0C8u);
        for (int x = 3; x < r.w; x += 8) px(&r, x, 8, 0xFF8890A0u);
    }
    {   /* the big hangar door, open: a dark lit interior with a tail fin and ceiling lights, door rails at the sides */
        Rl r = rl_of(lt, KR_GLASS);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float g = 0.25f + 0.45f * (1.0f - (float)y / (float)r.h);
            px(&r, x, y, lt_mix(0xFF202630u, 0xFFFFE8B0u, g * 0.55f));
        }
        for (int x = 4; x < r.w; x += 8) rc(&r, x, 1, 3, 2, 0xFFFFF4D0u);                       /* ceiling lights */
        rc(&r, 12, 14, 8, 16, 0xFFE8E8EAu); rc(&r, 14, 8, 4, 8, 0xFFD83030u);                    /* a jet's nose, fin above */
        rc(&r, 0, 0, 2, r.h, 0xFF98A0A8u); rc(&r, r.w - 2, 0, 2, r.h, 0xFF98A0A8u);
        rc(&r, 0, r.h - 3, r.w, 3, 0xFF6C727Au);
    }
    {   /* shed cladding: blue-grey ribs and a white band */
        Rl r = rl_of(lt, KR_WALL);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) px(&r, x, y, shade((y > 10 && y < 15) ? 0xFFF0F2F4u : 0xFF7C8EA4u, (x % 3 == 0 ? 0.82f : 1.0f) * (0.95f + 0.1f * hf(9850u + (uint32_t)(y * 17 + x)))));
    }
    {
        Rl r = rl_of(lt, KR_ROOF_METAL);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) px(&r, x, y, shade(0xFFA8AEB6u, (x % 8 < 2 ? 0.8f : 1.0f) * (0.95f + 0.1f * hf(9870u + (uint32_t)(y * 19 + x)))));
    }
    for (int v = 0; v < 4; v++) {   /* terminal glazing: sky-blue panes with a sunrise gradient, mullions, lit interior strips at the floors */
        Rl r = rl_of(lt, KR_FAC0 + v);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float g = (float)y / (float)r.h;
            uint32_t sky = lt_mix(0xFF6C8EB8u, 0xFFF2C8A8u, g);
            px(&r, x, y, shade(sky, 0.85f + 0.2f * hf(9900u + (uint32_t)(v * 997 + (y / 8) * 13 + x / 8))));
        }
        for (int x = 0; x < r.w; x += 8) rc(&r, x, 0, 1, r.h, 0xFFE8ECF0u);                     /* mullions */
        for (int y = 0; y < r.h; y += 16) { rc(&r, 0, y, r.w, 2, 0xFFE8ECF0u); if (v & 1) rc(&r, 1, y + 4, r.w - 2, 4, 0xFFFFE0A0u); }
    }
}

/* ---- Silo Plains: red barn boards with a white cross-braced door, wheat furrows, faded farm signs (a sun, a wheel) */
void iron_paint_silo(WLTex *lt, const WPal *pal)
{
    iron_common(lt, pal, 0);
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
    {   /* the rocks of this location are hay bales: golden straw with twine lines */
        Rl r = rl_of(lt, KR_ROCK);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            float straw = 0.82f + 0.3f * hf(9650u + (uint32_t)((y * 7 + x * 3) % 61)) + 0.12f * ((y & 1) ? 1.0f : 0.0f);
            px(&r, x, y, shade(lt_mix(0xFFD8B050u, 0xFFE8CC70u, hf(9660u + (uint32_t)(x / 3))), straw));
        }
        for (int y = 5; y < r.h; y += 10) rc(&r, 0, y, r.w, 1, 0xFF7A5A28u);
        for (int x = 7; x < r.w; x += 16) rc(&r, x, 0, 1, r.h, 0xFF9A7838u);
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

/* scenes.c - paints one crowded picture-book scene: backdrop, props and a few hundred little people, one of them Finn. */
#include "scene.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAXE 1500
static Ent E[MAXE];
static int nE;
static float FX, FY;                    /* Finn's feet */

static const uint32_t CLOTH[] = {
    0xFFD43A3A, 0xFF9E2A3B, 0xFFE97BA8, 0xFF7A4FB5, 0xFF2B3F8F, 0xFF5BA3E0, 0xFF2E8B4A, 0xFF9BCB3B, 0xFFC9A227,
    0xFF8A5A33, 0xFFF2F0E8, 0xFF8D96A0, 0xFF2A2A33, 0xFFF08A6A, 0xFF14606B, 0xFF3A7A5A, 0xFFB8B0D8, 0xFFE8506A,
};
#define NCLOTH ((int)(sizeof CLOTH / sizeof CLOTH[0]))
static const uint32_t BRIGHT[] = { 0xFFE0453C, 0xFF2F6FD0, 0xFFF2F0E8, 0xFF7A4FB5, 0xFFE97BA8, 0xFF3AA55A, 0xFFF29A2E, 0xFF5BA3E0 };
static const uint32_t SKIN[] = { 0xFFF4C8A0, 0xFFE8B088, 0xFFD39A6E, 0xFFB87850, 0xFF8D5A3A, 0xFF6B4228, 0xFFF7D3B8 };
static const uint32_t HAIR[] = { 0xFF1E1A1E, 0xFF3A2618, 0xFF5E3A20, 0xFF8A5A2A, 0xFFD9B060, 0xFFB8B8C0, 0xFFA8451E, 0xFFF0E8D0, 0xFF2A2A44 };
static const uint32_t PANTS[] = { 0xFF2C3E66, 0xFF3A3A44, 0xFFB8A078, 0xFF5A4030, 0xFF2A2A33, 0xFF6A7A8A, 0xFF4A5A3A };
static const uint32_t SHOES[] = { 0xFFF4F4F4, 0xFF5A4030, 0xFF2A2A33, 0xFFD43A3A, 0xFF2B3F8F };
#define NA(a) ((int)(sizeof(a) / sizeof((a)[0])))

static inline float dscale(float y) { float t = (y - 340.0f) / 720.0f; t = t < 0 ? 0 : t > 1 ? 1 : t; return 0.92f + 0.22f * t; }

/* ------------------------------------------------------------ people */
static int pick_hat(Rng *R, int th)
{
    int r = ri(R, 0, 99);
    switch (th) {
    case TH_BEACH:  return r < 30 ? HAT_NONE : r < 52 ? HAT_SUN : r < 72 ? HAT_CAP : r < 82 ? HAT_BAND : r < 88 ? HAT_BEANIE : r < 94 ? HAT_CONE : HAT_TOP;
    case TH_MARKET: return r < 28 ? HAT_NONE : r < 48 ? HAT_CAP : r < 60 ? HAT_BERET : r < 68 ? HAT_CHEF : r < 74 ? HAT_TOP : r < 88 ? HAT_BEANIE : r < 94 ? HAT_HARD : HAT_BAND;
    case TH_SKI:    return r < 46 ? HAT_BEANIE : r < 72 ? HAT_HELMET : r < 80 ? HAT_BAND : r < 92 ? HAT_NONE : HAT_CAP;
    default:        return r < 24 ? HAT_BUBBLE : r < 46 ? HAT_HELMET : r < 58 ? HAT_CAP : r < 88 ? HAT_NONE : r < 94 ? HAT_BEANIE : HAT_HARD;
    }
}

static uint32_t cloth(Rng *R) { return CLOTH[ri(R, 0, NCLOTH - 1)]; }

static void rand_person(Rng *R, int th, Person *p)
{
    memset(p, 0, sizeof *p);
    p->skin = SKIN[ri(R, 0, NA(SKIN) - 1)];
    p->hair = HAIR[ri(R, 0, NA(HAIR) - 1)];
    p->shirt = cloth(R);
    int r = ri(R, 0, 99);
    p->pattern = r < 50 ? 0 : r < 70 ? 1 : r < 80 ? 2 : r < 87 ? 3 : r < 94 ? 4 : 0;
    p->shirt2 = cloth(R);
    if (p->shirt2 == p->shirt) p->shirt2 = 0xFFF2F0E8u;
    p->hood = (uint8_t)(ri(R, 0, 99) < (th == TH_SKI ? 40 : 12));
    p->pants = PANTS[ri(R, 0, NA(PANTS) - 1)];
    p->shoe = SHOES[ri(R, 0, NA(SHOES) - 1)];
    if (th == TH_BEACH && ri(R, 0, 99) < 75) { p->shorts = 1; p->pants = cloth(R); }
    if (th == TH_SPACE && ri(R, 0, 99) < 55) p->pants = p->shirt;
    p->hair_style = (uint8_t)(ri(R, 0, 99) < 6 ? HAIR_BALD : ri(R, 1, HAIR_COUNT - 1));
    p->beard = (uint8_t)(p->hair_style == HAIR_SHORT && ri(R, 0, 99) < 14);
    p->glasses = (uint8_t)(ri(R, 0, 99) < 10);
    if (th == TH_BEACH && !p->glasses && ri(R, 0, 99) < 22) p->sunglasses = 1;
    p->hat = (uint8_t)pick_hat(R, th);
    p->hatc = cloth(R); p->hatc2 = cloth(R); p->hatc3 = cloth(R);
    switch (p->hat) {
    case HAT_CHEF: p->hatc = 0xFFF4F4F0u; break;
    case HAT_HELMET: { static const uint32_t hc[] = { 0xFFF2F0E8, 0xFFD43A3A, 0xFF2B3F8F, 0xFF8D96A0, 0xFF2A2A33 }; p->hatc = hc[ri(R, 0, 4)]; p->hatc2 = th == TH_SPACE ? 0xFF1F2F55u : 0xFF3A4A6Au; break; }
    case HAT_HARD: p->hatc = ri(R, 0, 1) ? 0xFFF2F0E8u : 0xFF9BCB3Bu; p->hatc2 = 0xFF8D96A0u; break;
    case HAT_TOP: p->hatc = 0xFF2A2A33u; p->hatc2 = 0xFFD43A3Au; break;
    case HAT_SUN: p->hatc = 0xFFE8D090u; break;
    case HAT_BEANIE: p->hatc2 = shade(p->hatc, 0.85f); break;
    default: break;
    }
    if (p->hat == HAT_BEANIE && p->hatc == CLOTH[13]) p->hatc = CLOTH[3];     /* keep coral away from Finn's orange */
    int sc = th == TH_SKI ? 40 : th == TH_MARKET ? 12 : 4;
    if (ri(R, 0, 99) < sc) p->scarf = cloth(R);
    r = ri(R, 0, 99);
    p->pose = (uint8_t)(r < 42 ? POSE_WALK : r < 62 ? POSE_STAND : r < 70 ? POSE_WAVE : r < 76 ? POSE_UP : r < 88 ? POSE_HOLD : POSE_POINT);
    p->face = ri(R, 0, 1) ? 1 : -1;
    p->ph = rf(R);
    p->propc = BRIGHT[ri(R, 0, NA(BRIGHT) - 1)];
    if (p->pose == POSE_WALK || p->pose == POSE_STAND || p->pose == POSE_HOLD) {
        if (ri(R, 0, 99) < 30) p->prop = (uint8_t)ri(R, 1, PROP_BAG);
    }
    if (ri(R, 0, 99) < (th == TH_BEACH ? 6 : 14)) { p->pack = 1; p->propc = cloth(R); }
    if (th == TH_SKI && ri(R, 0, 99) < 32) {
        p->skis = 1; p->prop = PROP_NONE;
        if (p->pose == POSE_WALK || p->pose == POSE_HOLD) p->pose = POSE_STAND;
        if (ri(R, 0, 1)) p->prop = PROP_POLES, p->pose = POSE_STAND;
        p->propc = BRIGHT[ri(R, 0, NA(BRIGHT) - 1)];
        if (p->prop == PROP_POLES) p->propc = p->propc;
    }
    if (p->skis == 0 && p->prop == PROP_POLES) p->prop = PROP_NONE;
    if (p->prop == PROP_POLES && p->skis) { /* pole colour is fixed grey; ski colour is propc */ }
}

/* The things that make a decoy look a bit like Finn: one or two features, never all three. */
static void make_decoy(Rng *R, Person *p, int mode)
{
    if (p->shirt == C_TEAL) p->shirt = CLOTH[14];
    if (p->scarf == C_YEL) p->scarf = 0;
    if (p->hat == HAT_BEANIE && p->hatc == C_ORG) p->hatc = CLOTH[3];
    switch (mode) {
    case 0: p->hat = HAT_BEANIE; p->hatc = C_ORG; p->hatc2 = C_ORG2; p->hatc3 = C_CREAM; if (ri(R, 0, 2) == 0) p->scarf = cloth(R); break;
    case 1: p->scarf = C_YEL; if (p->hat == HAT_BEANIE) p->hatc = CLOTH[ri(R, 4, 6)]; break;
    case 2: p->shirt = C_TEAL; p->hood = (uint8_t)(ri(R, 0, 1)); p->pattern = 0; break;
    case 3: p->hat = HAT_BEANIE; p->hatc = C_ORG; p->hatc2 = C_ORG2; p->hatc3 = C_CREAM; p->scarf = C_YEL; p->shirt = cloth(R); if (p->shirt == C_TEAL) p->shirt = CLOTH[0]; break;
    case 4: p->hat = HAT_BEANIE; p->hatc = C_ORG; p->hatc2 = C_ORG2; p->hatc3 = C_CREAM; p->shirt = C_TEAL; p->hood = 1; p->pattern = 0; p->scarf = ri(R, 0, 1) ? 0 : CLOTH[ri(R, 0, 5)]; break;
    case 5: p->scarf = C_YEL; p->shirt = C_TEAL; p->hood = 1; p->pattern = 0; if (p->hat == HAT_BEANIE) p->hat = HAT_CAP; break;
    default:  /* near miss: darker teal, redder orange, mustard scarf */
        p->shirt = 0xFF2A8F9Cu; p->hood = 1; p->pattern = 0; p->hat = HAT_BEANIE; p->hatc = 0xFFE0501Au; p->hatc2 = 0xFFB83F10u; p->hatc3 = 0xFFF2E6C0u; p->scarf = 0xFFD9A800u; break;
    }
    if (mode == 3 || mode == 1 || mode == 5) p->skis = 0;
    if (p->skis) { p->hat = p->hat; }
}

static void person_ent(Ent *e, float x, float y, float s)
{
    e->kind = K_PERSON; e->x = x; e->y = y; e->sy = y; e->s = s; e->bw = 9 * s; e->bh = 56 * s; e->fw = 0;
}

/* ---------------------------------------------------------- backdrops */
static void cloud(Img *im, float x, float y, float w, uint32_t c, uint32_t sh)
{
    for (int i = 0; i < 5; i++) {
        float cx = x + ((float)i - 2.0f) * w * 0.22f, r = w * (0.17f - fabsf((float)i - 2.0f) * 0.03f);
        p_ell(im, cx, y + r * 0.35f, r, r * 0.8f, 0, sh);
    }
    for (int i = 0; i < 5; i++) {
        float cx = x + ((float)i - 2.0f) * w * 0.22f, r = w * (0.17f - fabsf((float)i - 2.0f) * 0.03f);
        p_ell(im, cx, y - r * 0.1f, r, r * 0.85f, 0, c);
    }
}

static void bg_beach(Img *im, Rng *R)
{
    p_vgrad(im, 0, 262, 0xFF39A3EC, 0xFFBDE8F8);
    for (int i = 0; i < 6; i++) p_ell(im, 1580, 120, 150 - (float)i * 22, 150 - (float)i * 22, 0, 0x18FFF4C0u);
    p_ell(im, 1580, 120, 46, 46, 0, 0xFFFFF0B0u); p_ell(im, 1580, 120, 36, 36, 0, 0xFFFFFFE0u);
    for (int i = 0; i < 8; i++) cloud(im, rr(R, 100, 1820), rr(R, 40, 200), rr(R, 140, 300), 0xFFFFFFFFu, 0xFFD6EAF8u);
    p_ell(im, 380, 262, 280, 40, 0, 0xFF3C7C62u); p_ell(im, 340, 246, 210, 30, 0, 0xFF4E9470u); p_ell(im, 300, 232, 90, 18, 0, 0xFF5CA57Cu);
    p_ell(im, 1240, 258, 170, 22, 0, 0xFF3C7C62u);
    p_vgrad(im, 250, 470, 0xFF2B8BCF, 0xFF4FC4DA);
    p_rect(im, 0, 248, 1920, 253, 0x50FFFFFFu);
    for (int i = 0; i < 260; i++) {
        float x = rr(R, 0, 1920), y = rr(R, 262, 440), l = rr(R, 8, 26) * (0.6f + (y - 250) / 250.0f);
        p_cap(im, x, y, x + l, y, 1.8f, 0, 0x70FFFFFFu);
    }
    for (int i = 0; i < 5; i++) {      /* sailboats */
        float x = rr(R, 120, 1800), y = rr(R, 285, 370), s = rr(R, 0.8f, 1.5f);
        uint32_t c = BRIGHT[ri(R, 0, NA(BRIGHT) - 1)];
        p_cap(im, x, y - 38 * s, x, y, 1.4f * s, 0.8f, p_ol);
        p_tri_o(im, x + 2 * s, y - 36 * s, x + 2 * s, y - 4 * s, x + 20 * s, y - 4 * s, 0xFFF8F4EAu);
        p_tri_o(im, x - 2 * s, y - 30 * s, x - 2 * s, y - 4 * s, x - 14 * s, y - 4 * s, c);
        float h[8] = { x - 18 * s, y - 2 * s, x + 24 * s, y - 2 * s, x + 18 * s, y + 6 * s, x - 12 * s, y + 6 * s };
        p_poly_o(im, h, 4, 0xFF8A4A2Au);
    }
    p_vgrad(im, 420, 1080, 0xFFEFD59B, 0xFFDDB878);
    for (int x = 0; x < 1920; x += 3) {
        float yy = 436 + sinf((float)x * 0.021f) * 7 + sinf((float)x * 0.063f) * 3;
        p_rect(im, x, 420, x + 3, (int)yy, 0xFF55C8D8u);
        for (int k = 0; k < 7; k++) p_rect(im, x, (int)yy + k * 4, x + 3, (int)yy + k * 4 + 4, with_alpha(0xFF9A7A4Au, 70 - k * 9));
        p_cap(im, (float)x + 1.5f, yy, (float)x + 1.5f, yy + 1, 5, 0, 0xE0FFFFFFu);
        p_cap(im, (float)x + 1.5f, yy - 8 + sinf((float)x * 0.05f) * 3, (float)x + 1.5f, yy - 7, 2, 0, 0x60FFFFFFu);
    }
    p_noise(im, 0, 440, 1920, 1080, 4, 11);
    for (int i = 0; i < 5000; i++) {
        float x = rr(R, 0, 1920), y = rr(R, 450, 1080);
        p_ell(im, x, y, 1.3f, 1.0f, 0, (i & 1) ? 0x40805A30u : 0x60FFF4D0u);
    }
    for (int i = 0; i < 120; i++) {
        float x = rr(R, 0, 1920), y = rr(R, 470, 1080);
        p_ell(im, x, y, 2.4f, 1.6f, 0, (i & 1) ? 0xFFF4DCD0u : 0xFFFFF8E8u);
        p_ell(im, x - 0.6f, y - 0.4f, 1.0f, 0.6f, 0, 0x90FFFFFFu);
    }
    for (int i = 0; i < 10; i++) p_ell(im, rr(R, 0, 1920), rr(R, 520, 1060), rr(R, 80, 200), rr(R, 10, 24), 0, 0x14805A30u);
}

static void building(Img *im, Rng *R, float x, float base, float w, float h, uint32_t col, float haze)
{
    uint32_t c = mix(col, 0xFFF5E2C0u, haze), roof = mix(shade(col, 0.6f), 0xFFF5E2C0u, haze);
    uint32_t ol = haze > 0.2f ? mix(p_ol, 0xFFF5E2C0u, haze) : p_ol;
    uint32_t sv = p_ol; p_ol = ol;
    p_rrect_o(im, x, base - h * 0.5f, w, h, 1.5f, c);
    int shape = ri(R, 0, 2);
    if (shape == 0) { float r[8] = { x - w * 0.56f, base - h, x + w * 0.56f, base - h, x + w * 0.42f, base - h - 38, x - w * 0.42f, base - h - 38 }; p_poly_o(im, r, 4, roof); }
    else if (shape == 1) { float r[6] = { x - w * 0.58f, base - h, x + w * 0.58f, base - h, x, base - h - w * 0.42f }; p_poly_o(im, r, 3, roof); }
    else { p_rrect_o(im, x, base - h - 5, w + 8, 12, 2, roof); p_rrect_o(im, x + w * 0.25f, base - h - 22, 14, 26, 2, shade(c, 0.85f)); }
    p_rect(im, (int)(x - w * 0.5f), (int)(base - h), (int)(x + w * 0.5f), (int)(base - h + 6), 0x28000000u);
    int cols = (int)(w / 34), rows = (int)((h - 70) / 42);
    if (cols < 1) cols = 1;
    for (int ry = 0; ry < rows; ry++) for (int cx = 0; cx < cols; cx++) {
        float wx = x - w * 0.5f + (w / (float)cols) * ((float)cx + 0.5f), wy = base - h + 30 + (float)ry * 42;
        uint32_t wc = ri(R, 0, 3) == 0 ? 0xFFFFE08Au : 0xFF8FC8E8u;
        p_rrect_o(im, wx, wy, 16, 24, 2, mix(wc, 0xFFF5E2C0u, haze));
        p_cap(im, wx, wy - 12, wx, wy + 12, 1.2f, 0, mix(0xFF6B4A28u, 0xFFF5E2C0u, haze));
        p_cap(im, wx - 8, wy, wx + 8, wy, 1.2f, 0, mix(0xFF6B4A28u, 0xFFF5E2C0u, haze));
        if (ri(R, 0, 3) == 0) { p_rrect_o(im, wx, wy + 15, 20, 6, 2, 0xFF7A4E27u); for (int k = -1; k <= 1; k++) p_ell(im, wx + (float)k * 6, wy + 11, 3, 3, 0, ri(R, 0, 1) ? 0xFFE0453Cu : 0xFFE97BA8u); }
        else if (ri(R, 0, 2) == 0) { p_rrect(im, wx - 12, wy, 5, 24, 1, 0, shade(c, 0.7f)); p_rrect(im, wx + 12, wy, 5, 24, 1, 0, shade(c, 0.7f)); }
    }
    if (haze < 0.2f) {
        float dx = x + (ri(R, 0, 1) ? -1.0f : 1.0f) * w * 0.2f;
        p_rrect_o(im, dx, base - 26, 24, 52, 10, 0xFF6B4423u);
        p_ell(im, dx + 6, base - 24, 1.6f, 1.6f, 0, 0xFFE8C060u);
        int sign = ri(R, 0, 2);
        float sx = x + (dx > x ? -w * 0.28f : w * 0.28f), sy = base - 40;
        p_cap(im, sx - 12, sy - 12, sx + 12, sy - 12, 1.4f, 0, 0xFF55402Eu);
        p_cap(im, sx, sy - 12, sx, sy - 7, 1.0f, 0, 0xFF55402Eu);
        p_rrect_o(im, sx, sy + 2, 28, 22, 4, 0xFFF4E8C8u);
        if (sign == 0) { p_ell_o(im, sx, sy + 2, 9, 5.5f, 0xFFD9A25Au); p_cap(im, sx - 4, sy, sx + 4, sy + 1, 1, 0, 0xFFB8803Au); }
        else if (sign == 1) { p_ell_o(im, sx, sy + 2, 9, 4.5f, 0xFF7FB0D0u); p_tri_o(im, sx + 8, sy + 2, sx + 14, sy - 2, sx + 14, sy + 6, 0xFF7FB0D0u); }
        else { p_ell_o(im, sx, sy + 2, 6, 6, 0xFFE0453Cu); p_cap(im, sx, sy - 4, sx + 2, sy - 8, 1.5f, 0, 0xFF3AA55Au); }
    }
    p_ol = sv;
}

static void bg_market(Img *im, Rng *R)
{
    static const uint32_t FAC[] = { 0xFFD98A5A, 0xFFE8B860, 0xFFF0DCB0, 0xFF7FA8C8, 0xFFD88AA0, 0xFFA8C07A, 0xFFC8664A, 0xFF9A8AC0, 0xFFE8CC7A };
    p_vgrad(im, 0, 340, 0xFF7FB8E8, 0xFFF5E2C0);
    for (int i = 0; i < 5; i++) cloud(im, rr(R, 100, 1820), rr(R, 20, 120), rr(R, 140, 260), 0xFFFFFFFFu, 0xFFDDEBF4u);
    for (float x = 0; x < 2000; ) { float w = rr(R, 100, 170), h = rr(R, 140, 230); building(im, R, x + w * 0.5f, 318, w, h, FAC[ri(R, 0, NA(FAC) - 1)], 0.55f); x += w - 6; }
    /* clock tower */
    p_rrect_o(im, 960, 170, 110, 340, 2, 0xFFD9B88AU);
    float tr[6] = { 900, 0, 1020, 0, 960, -50 }; (void)tr;
    float roofp[6] = { 898, 0, 1022, 0, 960, -60 }; (void)roofp;
    p_tri_o(im, 898, 5, 1022, 5, 960, -70, 0xFF8A2F2Fu);
    p_ell_o(im, 960, 72, 38, 38, 0xFFF8F0DCu);
    p_cap(im, 960, 72, 960, 48, 3, 0, p_ol); p_cap(im, 960, 72, 976, 80, 3, 0, p_ol);
    for (int i = 0; i < 12; i++) { float a = (float)i * PG_TAU / 12; p_ell(im, 960 + cosf(a) * 31, 72 + sinf(a) * 31, 1.6f, 1.6f, 0, p_ol); }
    for (int k = 0; k < 4; k++) p_rrect_o(im, 960, 150 + (float)k * 60, 22, 34, 11, 0xFF55402Eu);
    for (float x = 0; x < 2000; ) { float w = rr(R, 130, 210), h = rr(R, 170, 270); building(im, R, x + w * 0.5f, 335, w, h, FAC[ri(R, 0, NA(FAC) - 1)], 0.0f); x += w + rr(R, -2, 8); }
    p_vgrad(im, 334, 1080, 0xFF7C7670, 0xFF9E978C);
    float y = 336; int row = 0;
    while (y < 1080) {
        float h = 7.0f + (y - 336) * 0.03f, w = h * 2.4f, off = (row & 1) ? w * 0.5f : 0;
        for (float x = -w + off; x < 1930; x += w) {
            uint32_t v = hsh((uint32_t)(x + 99), (uint32_t)row, 7);
            float k = 0.86f + (float)(v & 63) / 63.0f * 0.3f;
            uint32_t sc = mix(0xFF9A948AU, (v & 64) ? 0xFFB8A68AU : 0xFFA8B0B0U, 0.5f);
            p_rrect(im, x + w * 0.5f, y + h * 0.5f, w - 2.2f, h - 1.6f, h * 0.28f, 0, shade(sc, k));
            p_ell(im, x + w * 0.42f, y + h * 0.36f, w * 0.28f, h * 0.18f, 0, 0x22FFFFFFu);
        }
        y += h; row++;
    }
    for (int i = 0; i < 400; i++) {
        float x = rr(R, 0, 1920), yy = rr(R, 340, 1080);
        p_ell(im, x, yy, 2.0f + (yy - 340) * 0.004f, 1.0f, 0, 0x30302A28u);
    }
    for (int i = 0; i < 9; i++) { float x = rr(R, 50, 1870), yy = rr(R, 480, 1050); p_ell(im, x, yy, rr(R, 24, 60), rr(R, 5, 12), 0, 0x606FA8D0u); p_ell(im, x - 6, yy - 1.5f, 14, 2, 0, 0x60FFFFFFu); }
    for (int yy = 334; yy < 380; yy++) p_rect(im, 0, yy, 1920, yy + 1, with_alpha(0xFF201830u, 80 - (yy - 334) * 80 / 46));
}

static void bg_ski(Img *im, Rng *R)
{
    p_vgrad(im, 0, 370, 0xFF2F6FC4, 0xFFCDE6F8);
    for (int i = 0; i < 6; i++) p_ell(im, 1650, 100, 140 - (float)i * 20, 140 - (float)i * 20, 0, 0x16FFF4D0u);
    p_ell(im, 1650, 100, 36, 36, 0, 0xFFFFF8D0u);
    for (int i = 0; i < 6; i++) cloud(im, rr(R, 100, 1820), rr(R, 40, 220), rr(R, 140, 280), 0xFFFFFFFFu, 0xFFD9E8F8u);
    static const uint32_t MC[3] = { 0xFF8FA6D6, 0xFF6C88BE, 0xFF4E6AA4 };
    for (int layer = 0; layer < 3; layer++) {
        float x = -100;
        while (x < 2000) {
            float w = rr(R, 160, 300) * (1.0f - (float)layer * 0.1f), top = 200 + (float)layer * 40 + rr(R, -30, 50);
            float base = 395;
            p_tri(im, x - w, base, x + w, base, x, top, 0, MC[layer]);
            float k = 0.36f;
            p_tri(im, x, top, x + w * k, top + (base - top) * k, x - w * k, top + (base - top) * k, 0, 0xFFF4F8FFu);
            p_tri(im, x, top, x + w, base, x + w * 0.1f, base, 0, with_alpha(0xFF1A2A5Au, 56));
            p_tri(im, x + w * 0.0f, top, x + w * k, top + (base - top) * k, x + w * 0.05f, top + (base - top) * k, 0, with_alpha(0xFF6C88BEu, 120));
            x += w * rr(R, 0.9f, 1.3f);
        }
    }
    for (int row = 0; row < 2; row++) for (float x = -20; x < 1960; x += rr(R, 16, 28)) {
        float s = rr(R, 0.5f, 0.8f) + (float)row * 0.1f, y = 372 + (float)row * 14 + rr(R, -3, 3);
        uint32_t g = (ri(R, 0, 1)) ? 0xFF1F5A44u : 0xFF2A6E50u;
        for (int i = 0; i < 3; i++) {
            float by = y - (float)i * 16 * s, w = (22 - (float)i * 5) * s;
            p_tri(im, x - w, by, x + w, by, x, by - 26 * s, 0.9f, p_ol);
            p_tri(im, x - w, by, x + w, by, x, by - 26 * s, 0, g);
            p_tri(im, x - w * 0.5f, by - 12 * s, x + w * 0.5f, by - 12 * s, x, by - 26 * s, 0, 0xFFF4F8FFu);
        }
    }
    p_vgrad(im, 372, 1080, 0xFFF0F6FF, 0xFFD2E3F6);
    for (int i = 0; i < 26; i++) {
        float x = rr(R, 0, 1920), y = rr(R, 400, 1080), w = rr(R, 120, 320);
        p_ell(im, x, y, w, w * 0.08f, 0, 0x30A9C4E4u);
        p_ell(im, x - w * 0.15f, y - w * 0.06f, w * 0.7f, w * 0.03f, 0, 0x90FFFFFFu);
    }
    for (int t = 0; t < 12; t++) {       /* ski tracks */
        float x0 = rr(R, 0, 1920), y0 = rr(R, 400, 700), ph = rr(R, 0, 6), dx = rr(R, -120, 120);
        for (int k = 0; k < 40; k++) {
            float yy = y0 + (float)k * 14, xx = x0 + dx * (float)k / 40 + sinf(ph + (float)k * 0.22f) * 22;
            float yy2 = yy + 14, xx2 = x0 + dx * (float)(k + 1) / 40 + sinf(ph + (float)(k + 1) * 0.22f) * 22;
            p_cap(im, xx, yy, xx2, yy2, 1.5f, 0, 0x60A0BCDCu);
            p_cap(im, xx + 5, yy, xx2 + 5, yy2, 1.5f, 0, 0x60A0BCDCu);
        }
    }
    for (int i = 0; i < 700; i++) {
        float x = rr(R, 0, 1920), y = rr(R, 380, 1080);
        p_cap(im, x - 2, y, x + 2, y, 1.0f, 0, 0xE0FFFFFFu); p_cap(im, x, y - 2, x, y + 2, 1.0f, 0, 0xB0FFFFFFu);
    }
    p_noise(im, 0, 380, 1920, 1080, 3, 5);
    /* lift cable with chairs and pylons */
    for (int i = 0; i < 6; i++) {
        float x = 150 + (float)i * 330, cy = 150 - x * 0.04f;
        p_cap_o(im, x, 372, x, cy, 5, 0xFF59647Eu);
        p_cap_o(im, x - 14, cy + 6, x + 14, cy + 6, 4, 0xFF59647Eu);
    }
    p_cap_o(im, -10, 156, 1930, 70, 3, 0xFF39435Fu);
    for (int i = 0; i < 6; i++) {
        float x = 70 + (float)i * 330 + rr(R, -30, 30), cy = 156 - (x + 10) * (86.0f / 1940.0f) + 3;
        p_cap_o(im, x, cy, x, cy + 20, 2, 0xFF39435Fu);
        p_rrect_o(im, x, cy + 24, 24, 8, 2, BRIGHT[ri(R, 0, NA(BRIGHT) - 1)]);
        Person p; rand_person(R, TH_SKI, &p); p.skis = 0; p.pose = POSE_STAND; p.prop = 0; p.hat = HAT_BEANIE; p.hatc = cloth(R); p.hatc2 = shade(p.hatc, 0.85f);
        if (p.hatc == C_ORG) p.hatc = CLOTH[3];
        person_draw(im, x, cy + 46, 0.55f, &p);
    }
}

static void bg_space(Img *im, Rng *R)
{
    p_vgrad(im, 0, 340, 0xFF141C42, 0xFF222E64);
    for (int y = 0; y < 330; y += 54) for (int x = 0; x < 1920; x += 120) {
        p_rrect(im, (float)x + 60, (float)y + 27, 114, 48, 3, 0, with_alpha(0xFF8FA0E0u, 14 + ((x / 120 + y / 54) & 1) * 10));
        p_ell(im, (float)x + 10, (float)y + 8, 1.6f, 1.6f, 0, 0x70AEBBE8u);
        p_ell(im, (float)x + 110, (float)y + 8, 1.6f, 1.6f, 0, 0x70AEBBE8u);
    }
    /* window onto space */
    p_rrect_o(im, 960, 160, 1560, 272, 26, 0xFF59647Eu);
    p_rrect(im, 960, 160, 1520, 240, 18, 0, 0xFF050818u);
    p_rrect(im, 960, 160, 1500, 220, 14, 0, 0xFF080C26u);
    for (int i = 0; i < 6; i++) p_ell(im, rr(R, 300, 1620), rr(R, 80, 240), rr(R, 140, 320), rr(R, 40, 90), 0, i & 1 ? 0x14E050A0u : 0x145070E0u);
    for (int i = 0; i < 700; i++) {
        float x = rr(R, 215, 1705), y = rr(R, 52, 268), r = rf(R) < 0.08f ? 1.8f : 0.9f;
        p_ell(im, x, y, r, r, 0, rf(R) < 0.3f ? 0xFFFFE8B0u : 0xFFFFFFFFu);
    }
    for (int i = 0; i < 9; i++) { float x = rr(R, 260, 1660), y = rr(R, 70, 250); p_cap(im, x - 6, y, x + 6, y, 1.0f, 0, 0xB0FFFFFFu); p_cap(im, x, y - 6, x, y + 6, 1.0f, 0, 0xB0FFFFFFu); p_ell(im, x, y, 2, 2, 0, 0xFFFFFFFFu); }
    float px = 1400, py = 168, pr = 78;
    p_ell(im, px, py, pr, pr, 0, 0xFFE08A3Cu);
    for (int i = 0; i < 7; i++) {
        float dy = -pr * 0.85f + (float)i * (pr * 1.7f / 6.0f), hw = sqrtf(fmaxf(pr * pr - dy * dy, 0)) - 2;
        if (hw > 4) p_rrect(im, px, py + dy, hw * 2, 7 + (float)(i % 3) * 3, 3, 0, (i & 1) ? 0xFFF0B060u : 0xFFC4682Cu);
    }
    p_ell(im, px + 22, py + 16, pr * 0.9f, pr * 0.9f, 0, 0x30100820u);
    p_ell(im, px - 26, py - 30, 26, 15, 0, 0x28FFFFFFu);
    p_ell(im, 520, 120, 54, 54, 0, 0xFF5BA3E0u); p_ell(im, 506, 108, 34, 20, 0, 0xFF3A9A5Au); p_ell(im, 534, 134, 22, 14, 0, 0xFF3A9A5Au);
    p_ell(im, 556, 142, 40, 40, 0, 0x40100820u);
    p_ell(im, 860, 70, 16, 16, 0, 0xFFC8C8D0u); p_ell(im, 856, 66, 6, 5, 0, 0xFFA0A0AAu);
    /* re-cover below the window with wall so the planet does not spill */
    for (int i = 0; i < 3; i++) { p_rrect_o(im, 640 + (float)i * 320, 160, 24, 272, 4, 0xFF59647Eu); for (int k = 0; k < 6; k++) { p_ell(im, 640 + (float)i * 320, 50 + (float)k * 44, 2.2f, 2.2f, 0, 0xFFAEBBE8u); } }
    for (int k = -1; k <= 1; k += 2) {                  /* round hatches in the side walls */
        float hx = 960 + (float)k * 880, hy = 170;
        p_ell_o(im, hx, hy, 66, 66, 0xFF59647Eu); p_ell_o(im, hx, hy, 48, 48, 0xFF39435Fu);
        for (int a = 0; a < 4; a++) p_cap_o(im, hx - cosf((float)a * PG_PI / 4) * 40, hy - sinf((float)a * PG_PI / 4) * 40, hx + cosf((float)a * PG_PI / 4) * 40, hy + sinf((float)a * PG_PI / 4) * 40, 5, 0xFF8D96A0u);
        p_ell_o(im, hx, hy, 11, 11, 0xFFE8506Au);
    }
    p_vgrad(im, 296, 340, 0xFF1A244EU, 0xFF2A3560U);
    p_cap_o(im, 0, 312, 1920, 312, 14, 0xFF59647Eu);
    for (int x = 40; x < 1920; x += 160) p_rrect_o(im, (float)x, 312, 14, 22, 3, 0xFF8D96A0u);
    p_cap(im, 0, 308, 1920, 308, 3, 0, 0xFF6CE0FFu);
    /* floor with perspective grid */
    p_vgrad(im, 330, 1080, 0xFF2A3560, 0xFF3E4A7EU);
    float vx = 960, vy = 120;
    for (int k = -14; k <= 14; k++) {
        float xb = 960 + (float)k * 170;
        float xt = vx + (xb - vx) * (330 - vy) / (1080 - vy);
        p_cap(im, xt, 330, xb, 1080, 1.8f, 0, 0x40A8B8F0u);
    }
    float yy = 330, st = 15;
    while (yy < 1080) { p_cap(im, 0, yy, 1920, yy, 1.8f, 0, 0x40A8B8F0u); yy += st; st *= 1.16f; }
    for (int t = 0; t < 2; t++) {
        float xb0 = 960 + (t ? 1.0f : -1.0f) * 500, xb1 = xb0 + 70;
        float xt0 = vx + (xb0 - vx) * (330 - vy) / (1080 - vy), xt1 = vx + (xb1 - vx) * (330 - vy) / (1080 - vy);
        float v[8] = { xt0, 330, xt1, 330, xb1, 1080, xb0, 1080 };
        p_poly(im, v, 4, 0, 0x2A6CE0FFu);
        p_cap(im, (xt0 + xt1) * 0.5f, 330, (xb0 + xb1) * 0.5f, 1080, 3, 0, 0x806CE0FFu);
    }
    p_noise(im, 0, 330, 1920, 1080, 4, 9);
    for (int i = 0; i < 60; i++) { float x = rr(R, 0, 1920), y = rr(R, 340, 1080); p_ell(im, x, y, 2.4f, 1.6f, 0, 0x50B0C0F0u); }
    for (int i = 0; i < 14; i++) { float x = rr(R, 0, 1920), y = rr(R, 360, 1070); p_ell(im, x, y, rr(R, 24, 60), rr(R, 5, 12), 0, 0x188090E8u); }
}

/* ---------------------------------------------------------- placement */
static float hot_x[16], hot_y[16], hot_s[16];
static int nhot;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static float gauss(Rng *R) { return (rf(R) + rf(R) + rf(R) + rf(R) - 2.0f) * 1.2f; }

static void rand_pos(Rng *R, float y0, float y1, float *x, float *y, float hotp)
{
    if (nhot > 0 && rf(R) < hotp) {
        int h = ri(R, 0, nhot - 1);
        *x = clampf(hot_x[h] + gauss(R) * hot_s[h], 30, 1890);
        *y = clampf(hot_y[h] + gauss(R) * hot_s[h] * 0.55f, y0, y1);
    } else {
        *x = rr(R, 30, 1890);
        *y = rr(R, y0, y1);
    }
}

static bool hits_finn(const Ent *e)
{
    if (e->sy < FY - 6) return false;
    return fabsf(e->x - FX) < e->bw + 18 && e->y - e->bh < FY + 6 && e->y > FY - 62;
}

static bool solid_clear(float x, float y, float fw)
{
    for (int i = 0; i < nE; i++) {
        const Ent *o = &E[i];
        if (o->fw <= 0) continue;
        if (fabsf(x - o->x) < (fw + o->fw) * 0.9f + 2 && fabsf(y - o->y) < 16) return false;
    }
    return true;
}

static Ent *new_ent(void) { if (nE >= MAXE) return NULL; Ent *e = &E[nE++]; memset(e, 0, sizeof *e); return e; }

static void spawn_props(Rng *R, int th, int type, int n, float y0, float y1, float s0, float s1, float bw, float bh, float fw, bool flat, float hotp)
{
    for (int i = 0; i < n; i++) {
        for (int tries = 0; tries < 30; tries++) {
            float x, y; rand_pos(R, y0, y1, &x, &y, hotp);
            float s = rr(R, s0, s1);
            if (fw > 0 && !solid_clear(x, y, fw * s)) continue;
            Ent *e = new_ent(); if (!e) return;
            e->kind = K_PROP; e->th = (uint8_t)th; e->type = (uint8_t)type; e->x = x; e->y = y; e->s = s;
            e->sy = flat ? y - 400 : y; e->bw = bw * s; e->bh = bh * s; e->fw = fw * s;
            e->c1 = BRIGHT[ri(R, 0, NA(BRIGHT) - 1)]; e->c2 = BRIGHT[ri(R, 0, NA(BRIGHT) - 1)]; e->c3 = rn(R);
            if (e->c1 == e->c2) e->c2 = 0xFFF2F0E8u;
            if (!flat && hits_finn(e)) { nE--; continue; }
            break;
        }
    }
}

static void place_props(Rng *R, int th)
{
    static const uint32_t GOODS[] = { 0xFFE0453C, 0xFF9BCB3B, 0xFFF29A2E, 0xFFE8D03A, 0xFF7A4FB5, 0xFFE97BA8 };
    switch (th) {
    case TH_BEACH:
        spawn_props(R, th, B_TOWEL, 20, 480, 1060, 0.9f, 1.15f, 40, 18, 0, true, 0.5f);
        spawn_props(R, th, B_PALM, 9, 470, 700, 0.9f, 1.15f, 70, 190, 9, false, 0.1f);
        spawn_props(R, th, B_HUT, 2, 480, 560, 0.95f, 1.05f, 50, 120, 36, false, 0);
        spawn_props(R, th, B_CASTLE, 7, 520, 1040, 0.9f, 1.3f, 30, 60, 24, false, 0.3f);
        spawn_props(R, th, B_UMB, 15, 520, 1060, 0.9f, 1.2f, 42, 98, 6, false, 0.5f);
        spawn_props(R, th, B_CHAIR, 9, 500, 1060, 0.9f, 1.15f, 18, 40, 14, false, 0.3f);
        spawn_props(R, th, B_BOARD, 9, 500, 1060, 0.9f, 1.15f, 12, 72, 6, false, 0.2f);
        spawn_props(R, th, B_BALL, 8, 480, 1060, 0.9f, 1.3f, 12, 22, 0, false, 0.3f);
        spawn_props(R, th, B_CART, 2, 500, 700, 1.0f, 1.1f, 36, 66, 30, false, 0);
        for (int i = 0; i < 9; i++) spawn_props(R, th, B_CRAB, 1, 470, 1060, 0.9f, 1.2f, 12, 16, 0, false, 0);
        spawn_props(R, th, B_GULL, 9, 470, 1060, 0.9f, 1.2f, 10, 18, 0, false, 0.2f);
        spawn_props(R, th, B_DOG, 5, 480, 1060, 0.9f, 1.1f, 16, 22, 0, false, 0.3f);
        break;
    case TH_MARKET:
        spawn_props(R, th, M_FOUNT, 1, 700, 760, 1.0f, 1.0f, 90, 130, 80, false, 0);
        spawn_props(R, th, M_STALL, 15, 430, 960, 0.95f, 1.2f, 56, 105, 50, false, 0.5f);
        spawn_props(R, th, M_LAMP, 9, 420, 1050, 0.95f, 1.15f, 14, 106, 6, false, 0);
        spawn_props(R, th, M_TREE, 6, 430, 900, 0.95f, 1.2f, 34, 130, 14, false, 0);
        spawn_props(R, th, M_CARTM, 5, 450, 1040, 0.95f, 1.15f, 40, 46, 30, false, 0.3f);
        spawn_props(R, th, M_BARREL, 14, 420, 1060, 0.95f, 1.2f, 14, 30, 12, false, 0.3f);
        spawn_props(R, th, M_CRATE, 18, 420, 1060, 0.95f, 1.2f, 18, 32, 14, false, 0.4f);
        spawn_props(R, th, M_SACK, 9, 420, 1060, 0.95f, 1.2f, 14, 30, 10, false, 0.3f);
        spawn_props(R, th, M_FLOWERS, 9, 420, 1060, 0.95f, 1.2f, 14, 46, 10, false, 0.3f);
        spawn_props(R, th, M_PIGEON, 16, 420, 1060, 0.95f, 1.2f, 8, 14, 0, false, 0.2f);
        spawn_props(R, th, M_CAT, 5, 420, 1060, 0.95f, 1.2f, 12, 22, 0, false, 0.2f);
        for (int i = 0; i < nE; i++) if (E[i].th == TH_MARKET && E[i].kind == K_PROP) {
            Ent *e = &E[i];
            if (e->type == M_STALL) e->c3 = GOODS[(e->c3 >> 8) % 6];
            else if (e->type == M_CRATE || e->type == M_CARTM) e->c3 = (e->c3 & 3) ? GOODS[(e->c3 >> 8) % 6] : 0;
            else if (e->type == M_TREE) e->c1 = 0xFF3F9A4Cu;
            else if (e->type == M_CAT) e->c1 = (e->c3 & 1) ? 0xFFE8883Au : 0xFF8D96A0u;
            else if (e->type == M_SACK) e->c1 = (e->c3 & 1) ? 0xFFD8C08Au : 0xFFB89868u;
            else if (e->type == M_FLOWERS) e->c1 = BRIGHT[(e->c3 >> 8) % NA(BRIGHT)];
        }
        break;
    case TH_SKI:
        spawn_props(R, th, S_CHALET, 2, 440, 470, 0.95f, 1.05f, 80, 130, 70, false, 0);
        spawn_props(R, th, S_PINE, 24, 440, 1030, 0.9f, 1.3f, 34, 110, 8, false, 0.1f);
        spawn_props(R, th, S_IGLOO, 2, 520, 900, 0.95f, 1.1f, 56, 50, 50, false, 0);
        spawn_props(R, th, S_SNOWMAN, 9, 480, 1050, 0.9f, 1.3f, 20, 76, 14, false, 0.3f);
        spawn_props(R, th, S_SLED, 11, 480, 1060, 0.9f, 1.2f, 30, 22, 0, false, 0.3f);
        spawn_props(R, th, S_MOUND, 16, 440, 1060, 0.9f, 1.3f, 30, 22, 0, false, 0.2f);
        spawn_props(R, th, S_GATE, 4, 480, 1000, 0.95f, 1.1f, 32, 60, 0, false, 0);
        spawn_props(R, th, S_PENGUIN, 6, 440, 1060, 0.95f, 1.2f, 9, 24, 0, false, 0.2f);
        spawn_props(R, th, S_SKIS, 7, 440, 1060, 0.95f, 1.2f, 16, 16, 0, false, 0.2f);
        spawn_props(R, th, S_DOG, 4, 440, 1060, 0.95f, 1.1f, 16, 22, 0, false, 0.2f);
        for (int i = 0; i < nE; i++) if (E[i].th == TH_SKI && E[i].kind == K_PROP) {
            Ent *e = &E[i];
            if (e->type == S_PINE) e->c1 = (e->c3 & 1) ? 0xFF1F5A44u : 0xFF2A6E50u;
            else if (e->type == S_SNOWMAN) {
                uint32_t r = (e->c3 >> 4) % 6;               /* some snowmen dress like Finn: one feature at most */
                e->c1 = r == 0 ? C_YEL : CLOTH[(e->c3 >> 8) % NCLOTH]; e->c2 = (r == 1) ? C_ORG : (r == 2 ? 0 : CLOTH[(e->c3 >> 12) % NCLOTH]);
                if (e->c1 == C_YEL && e->c2 == C_ORG) e->c2 = 0;
            }
            else if (e->type == S_DOG) { e->c1 = (e->c3 & 2) ? 0xFFD8D4C8u : 0xFF8A5A33u; e->c2 = (e->c3 & 2) ? 0xFF3A3A44u : 0xFFE8D8B0u; }
        }
        break;
    default:
        spawn_props(R, th, X_ROCKET, 1, 520, 700, 1.0f, 1.0f, 36, 110, 30, false, 0);
        spawn_props(R, th, X_CONSOLE, 11, 420, 1040, 0.95f, 1.2f, 46, 74, 40, false, 0.4f);
        spawn_props(R, th, X_POD, 7, 420, 900, 0.95f, 1.15f, 20, 110, 20, false, 0.1f);
        spawn_props(R, th, X_PIPE, 7, 420, 1060, 0.95f, 1.2f, 12, 195, 8, false, 0);
        spawn_props(R, th, X_DOME, 7, 420, 1040, 0.95f, 1.2f, 30, 70, 26, false, 0.2f);
        spawn_props(R, th, X_CRATE, 15, 420, 1060, 0.95f, 1.2f, 20, 30, 18, false, 0.4f);
        spawn_props(R, th, X_ROBOT, 14, 420, 1060, 0.95f, 1.2f, 14, 62, 10, false, 0.3f);
        spawn_props(R, th, X_ALIEN, 16, 420, 1060, 0.95f, 1.25f, 11, 40, 0, false, 0.4f);
        spawn_props(R, th, X_DRONE, 9, 420, 1060, 0.95f, 1.2f, 18, 50, 0, false, 0.2f);
        spawn_props(R, th, X_DOG, 2, 420, 1060, 0.95f, 1.1f, 16, 22, 0, false, 0.2f);
        for (int i = 0; i < nE; i++) if (E[i].th == TH_SPACE && E[i].kind == K_PROP) {
            Ent *e = &E[i];
            static const uint32_t SC[] = { 0xFF6CE0FF, 0xFF7FE08A, 0xFFFFD36A, 0xFFE97BA8 };
            static const uint32_t RB[] = { 0xFFB8C0D0, 0xFFD43A3A, 0xFF5BA3E0, 0xFF7A4FB5, 0xFFE8E8F0, 0xFF1FA7A0 };
            static const uint32_t CR[] = { 0xFF7A8AB0, 0xFFB8503A, 0xFF4A8A8A, 0xFF8A6AB0 };
            static const uint32_t AL[] = { 0xFF7FD05A, 0xFFB46AE0, 0xFF5AD0C8, 0xFFE87AB0 };
            if (e->type == X_CONSOLE || e->type == X_POD) e->c1 = SC[(e->c3 >> 8) & 3];
            else if (e->type == X_ROBOT) { e->c1 = RB[(e->c3 >> 8) % 6]; e->c2 = SC[(e->c3 >> 12) & 3]; }
            else if (e->type == X_CRATE) e->c1 = CR[(e->c3 >> 8) & 3];
            else if (e->type == X_ALIEN) e->c1 = AL[(e->c3 >> 8) & 3];
            else if (e->type == X_DOG) { e->c1 = 0xFFB8C0D0u; e->c2 = 0xFF6CE0FFu; }
        }
        break;
    }
    if (th == TH_BEACH) for (int i = 0; i < nE; i++) if (E[i].th == TH_BEACH && E[i].kind == K_PROP && E[i].type == B_DOG) { E[i].c1 = (E[i].c3 & 2) ? 0xFFC8884Au : 0xFF4A3A30u; E[i].c2 = 0xFFF0E0C0u; }
}

static int cmp_ent(const void *a, const void *b)
{
    float d = ((const Ent *)a)->sy - ((const Ent *)b)->sy;
    return d < 0 ? -1 : d > 0 ? 1 : 0;
}

void scene_paint(Img *im, int th, uint32_t seed, SceneInfo *out)
{
    Rng R = { seed ? seed : 1u };
    for (int i = 0; i < 6; i++) rn(&R);
    nE = 0;
    p_ol = 0xFF2B2030u;
    static const float zy0[4] = { 470, 400, 430, 410 };
    float y0 = zy0[th], y1 = 1062;
    switch (th) { case TH_BEACH: bg_beach(im, &R); break; case TH_MARKET: bg_market(im, &R); break; case TH_SKI: bg_ski(im, &R); break; default: bg_space(im, &R); break; }

    nhot = 14;
    for (int i = 0; i < nhot; i++) { hot_x[i] = rr(&R, 100, 1820); hot_y[i] = rr(&R, y0 + 40, y1 - 40); hot_s[i] = rr(&R, 70, 170); }

    /* Finn: never near the card (bottom-left), the star row (bottom-right), the top corners or the edges */
    Person fp; person_finn(&fp);
    for (;;) {
        FX = rr(&R, 90, 1830); FY = rr(&R, y0 + 50, 1040);
        if (FX < 330 && FY > 700) continue;
        if (FX > 1220 && FY > 960) continue;
        break;
    }
    fp.pose = ri(&R, 0, 1) ? POSE_WALK : POSE_STAND; fp.face = ri(&R, 0, 1) ? 1 : -1; fp.ph = rf(&R);
    float fs = dscale(FY);
    Ent *fe = new_ent();
    person_ent(fe, FX, FY, fs); fe->p = fp;

    place_props(&R, th);

    /* the crowd */
    int total = th == TH_SPACE ? 420 : 500;
    int made = 0, guard = 0;
    while (made < total && guard < total * 30) {
        guard++;
        float x, y;
        bool near = made < 14;                                  /* a handful of decoys right around Finn */
        if (near) { x = FX + gauss(&R) * 90; y = FY + gauss(&R) * 45; if (x < 30 || x > 1890 || y < y0 || y > y1) continue; }
        else rand_pos(&R, y0, y1, &x, &y, 0.55f);
        if (fabsf(x - FX) < 20 && fabsf(y - FY) < 12) continue;
        if (x < 300 && y > 740 && ri(&R, 0, 2) == 0) continue;   /* a little thinner behind the card */
        bool ok = true;
        for (int i = 0; i < nE && ok; i++) {
            const Ent *o = &E[i];
            if (o->kind == K_PERSON) { float dx = (x - o->x) / 17.0f, dy = (y - o->y) / 8.0f; if (dx * dx + dy * dy < 1.0f) ok = false; }
            else if (o->fw > 0 && fabsf(x - o->x) < o->fw + 6 && fabsf(y - o->y) < 14) ok = false;
        }
        if (!ok) continue;
        Ent t; memset(&t, 0, sizeof t);
        bool kid = ri(&R, 0, 99) < 14;
        float s = dscale(y) * rr(&R, 0.95f, 1.05f) * (kid ? 0.78f : 1.0f);
        person_ent(&t, x, y, s);
        if (hits_finn(&t)) continue;
        Ent *e = new_ent(); if (!e) break;
        *e = t;
        rand_person(&R, th, &e->p);
        int dr = ri(&R, 0, 99);
        if (near && made < 14) make_decoy(&R, &e->p, made % 7);
        else if (dr < 15) make_decoy(&R, &e->p, ri(&R, 0, 6) < 3 ? ri(&R, 0, 2) : ri(&R, 0, 6));
        if (kid) e->p.beard = 0;
        made++;
    }
    qsort(E, (size_t)nE, sizeof E[0], cmp_ent);
    for (int i = 0; i < nE; i++) {
        const Ent *e = &E[i];
        if (e->kind == K_PROP) prop_render(im, e);
        else person_draw(im, e->x, e->y, e->s, &e->p);
    }
    /* vignette and a little paper grain */
    for (int y = 0; y < im->h; y++) {
        float dy = ((float)y - 540.0f) / 540.0f;
        uint32_t *row = im->px + y * im->w;
        for (int x = 0; x < im->w; x++) {
            float dx = ((float)x - 960.0f) / 960.0f;
            float k = 1.0f - 0.16f * (dx * dx * 0.7f + dy * dy * 0.9f);
            uint32_t c = row[x];
            int r = (int)(((c >> 16) & 255) * k), g = (int)(((c >> 8) & 255) * k), b = (int)((c & 255) * k);
            int n = (int)(hsh((uint32_t)x, (uint32_t)y, 3) & 7) - 3;
            r += n; g += n; b += n;
            r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
            row[x] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
    out->feet_x = FX; out->feet_y = FY;
    out->fx = FX + 0; out->fy = FY - 26.0f * fs;
}

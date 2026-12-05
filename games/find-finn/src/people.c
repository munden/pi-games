/* people.c - palettes, random people, Finn's decoys and the signatures that keep everybody unique. */
#include "person_int.h"
#include <math.h>
#include <string.h>

static const uint32_t PAL[PC_COUNT] = {
    0xFFD43A3A, 0xFF9E2A3B, 0xFFE97BA8, 0xFF7A4FB5, 0xFF2B3F8F, 0xFF5BA3E0, 0xFF2E8B4A, 0xFF9BCB3B, 0xFFC9A227,
    0xFF8A5A33, 0xFFF2F0E8, 0xFF8D96A0, 0xFF2A2A33, 0xFFF08A6A, 0xFF14606B, 0xFF3A7A5A, 0xFFB8B0D8, 0xFFE8506A,
    0xFFF2791F, 0xFFD25A0A, 0xFF1FA7A0, 0xFFFFC83D, 0xFF8EDDB8, 0xFF3F6AA8, 0xFFD9A800, 0xFF2F6FD0, 0xFFC03A90,
    0xFFD8C08A, 0xFF6A7A3A, 0xFF6A2038, 0xFF4FC4C8, 0xFFFFF1CE, 0xFFA6E22E,
};
static const uint32_t SKIN[8] = { 0xFFF7D3B8, 0xFFF4C8A0, 0xFFE8B088, 0xFFD39A6E, 0xFFB87850, 0xFF8D5A3A, 0xFF6B4228, 0xFF4E2E1C };
static const uint32_t HAIRC[14] = { 0xFF1E1A1E, 0xFF3A2618, 0xFF5E3A20, 0xFF8A5A2A, 0xFFD9B060, 0xFFB8B8C0, 0xFFA8451E, 0xFFF0E8D0, 0xFF2A2A44,
                                    0xFFE0509A, 0xFF3A7AD0, 0xFF7A4FB5, 0xFF9A4A22, 0xFFE8D8A0 };
static const uint32_t EYEC[5] = { 0xFF3A2414, 0xFF2C5C9A, 0xFF3A7A4A, 0xFF7A5A22, 0xFF28242C };

uint32_t pal(int i) { return PAL[i]; }
uint32_t skin_col(int i) { return SKIN[i & 7]; }
uint32_t hair_col(int i) { return HAIRC[i % 14]; }
uint32_t eye_col(int i) { return EYEC[i % 5]; }
#define HAIR_AUBURN 12

#define NA(a) ((int)(sizeof(a) / sizeof((a)[0])))

static bool orangeish(uint32_t c)
{
    float r = (float)(c >> 16 & 255) / 255.0f, g = (float)(c >> 8 & 255) / 255.0f, b = (float)(c & 255) / 255.0f;
    float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
    if (d < 0.01f || mx < 0.55f || d / mx < 0.45f || mx != r) return false;
    float h = 60.0f * (g - b) / d;
    if (h < 0) h += 360.0f;
    return h >= 8.0f && h <= 46.0f;
}
static bool orange_idx(int i) { return orangeish(PAL[i]); }

static float lum(uint32_t c) { return 0.3f * (float)(c >> 16 & 255) + 0.59f * (float)(c >> 8 & 255) + 0.11f * (float)(c & 255); }

static int wpick(Rng *R, const uint8_t *w, int n)
{
    int tot = 0;
    for (int i = 0; i < n; i++) tot += w[i];
    int r = ri(R, 0, tot - 1);
    for (int i = 0; i < n; i++) { if (r < w[i]) return i; r -= w[i]; }
    return 0;
}

static int rcol(Rng *R) { return ri(R, 0, PC_COUNT - 3); }       /* never Finn's lime */

/* ------------------------------------------------------------ weights */
static const uint8_t W_BODY[BODY_COUNT] = { 22, 11, 9, 10, 8, 14, 9, 8, 7, 3 };
static const uint8_t W_POSE[POSE_COUNT] = { 16, 24, 5, 7, 6, 6, 7, 4, 7, 4, 3, 8 };
static const uint8_t W_EXPR[EX_COUNT] = { 30, 25, 8, 7, 6, 6, 10, 8 };
static const uint8_t W_HAIR[HAIR_COUNT] = { 4, 12, 10, 8, 8, 10, 7, 5, 6, 5, 6, 3, 6, 5, 4, 5, 5 };
static const uint8_t W_HAIRC[12] = { 20, 18, 16, 10, 12, 6, 7, 2, 4, 2, 2, 2 };
/* garment weights per theme */
static const uint8_t W_GAR[4][GAR_COUNT] = {
    /*        tee shirt hood dress sktop dung coat jump sund swim ski  space apron cover */
    /*beach*/ { 20, 10, 3, 6, 6, 2, 0, 0, 14, 36, 0, 0, 3, 0 },
    /*mkt  */ { 10, 14, 9, 9, 7, 7, 12, 12, 2, 0, 0, 0, 16, 2 },
    /*ski  */ { 0, 0, 14, 0, 0, 4, 18, 12, 0, 0, 40, 0, 0, 6 },
    /*space*/ { 10, 8, 6, 3, 0, 5, 0, 6, 0, 0, 0, 38, 0, 24 },
};
/* pattern weights per garment */
static const uint8_t W_PAT[GAR_COUNT][PAT_COUNT] = {
    /*      sol hst vst dia dot chk pld zig flo str blk arg swl wav */
    /*tee */ { 24, 16, 5, 3, 8, 6, 3, 5, 7, 7, 8, 1, 6, 4 },
    /*shirt*/{ 18, 10, 8, 2, 4, 12, 16, 3, 10, 3, 4, 2, 2, 2 },
    /*hood*/ { 40, 12, 3, 2, 3, 3, 3, 4, 2, 5, 14, 1, 6, 2 },
    /*dress*/{ 10, 8, 4, 2, 16, 8, 3, 3, 24, 8, 3, 3, 4, 4 },
    /*sktop*/{ 18, 14, 4, 2, 8, 6, 3, 4, 10, 8, 8, 2, 4, 3 },
    /*dung*/ { 26, 18, 4, 2, 6, 8, 6, 4, 4, 6, 6, 2, 4, 4 },
    /*coat*/ { 46, 3, 5, 2, 2, 8, 12, 4, 0, 0, 6, 4, 0, 0 },
    /*jump*/ { 20, 18, 3, 2, 3, 3, 3, 14, 0, 8, 6, 14, 0, 4 },
    /*sund*/ { 8, 10, 2, 2, 18, 8, 2, 2, 28, 6, 2, 2, 6, 8 },
    /*swim*/ { 12, 18, 3, 3, 12, 3, 0, 8, 14, 8, 8, 0, 6, 12 },
    /*ski */ { 34, 6, 3, 8, 2, 0, 0, 14, 0, 4, 28, 0, 0, 4 },
    /*spc */ { 66, 4, 0, 0, 0, 0, 0, 2, 0, 6, 28, 0, 0, 0 },
    /*apr */ { 30, 22, 4, 0, 8, 14, 4, 0, 4, 2, 4, 0, 0, 0 },
    /*cov */ { 70, 8, 2, 0, 2, 2, 2, 4, 0, 2, 10, 0, 0, 0 },
};
static const uint8_t TROUSER_COL[] = { PC_DENIM, PC_NAVY, PC_CHARCOAL, PC_BROWN, PC_SAND, PC_OLIVE, PC_GREY, PC_BURGUNDY, PC_FOREST, PC_BLUE, PC_DEEPTEAL, PC_RED, PC_MUSTARD, PC_PURPLE, PC_WHITE };

static int pick_hat(Rng *R, int th)
{
    static const uint8_t wb[HAT_COUNT] = { 28, 6, 3, 18, 22, 4, 3, 0, 0, 0, 0, 7, 0, 6, 0 };
    static const uint8_t wm[HAT_COUNT] = { 28, 8, 4, 16, 3, 4, 0, 0, 8, 4, 12, 4, 0, 6, 3 };
    static const uint8_t ws[HAT_COUNT] = { 10, 22, 14, 3, 0, 0, 0, 30, 0, 0, 0, 6, 0, 2, 13 };
    static const uint8_t wx[HAT_COUNT] = { 30, 6, 2, 10, 0, 0, 0, 14, 0, 6, 0, 3, 24, 0, 5 };
    return wpick(R, th == TH_BEACH ? wb : th == TH_MARKET ? wm : th == TH_SKI ? ws : wx, HAT_COUNT);
}

static void pick_cols(Rng *R, Person *p)
{
    for (int tries = 0; tries < 8; tries++) {
        p->c1 = (uint8_t)rcol(R); p->c2 = (uint8_t)rcol(R); p->c3 = (uint8_t)rcol(R);
        if (p->c1 == p->c2 || p->c3 == p->c1) continue;
        if (fabsf(lum(PAL[p->c1]) - lum(PAL[p->c2])) < 38.0f && p->pat != PAT_SOLID) continue;
        break;
    }
    if (p->c1 == p->c2) p->c2 = PC_WHITE;
    if (p->c3 == p->c1) p->c3 = PC_CHARCOAL;
}

/* make a line pattern / stripe never orange (Finn's orange stripes are his alone) */
static void deorange(uint8_t *c, int fallback) { if (orange_idx(*c)) *c = (uint8_t)fallback; }

static bool line_pat(int pat) { return pat == PAT_HSTRIPE || pat == PAT_WAVES || pat == PAT_ZIGZAG || pat == PAT_DIAG || pat == PAT_ARGYLE; }

static void canon(Person *p)
{
    if (p->face == 0) p->face = 1;
    if (p->hat == HAT_NONE) p->hat_c = p->hat_c2 = p->hat_pat = 0;
    if (p->hat != HAT_BEANIE && p->hat != HAT_BOBBLE && p->hat != HAT_CONE && p->hat != HAT_BUCKET && p->hat != HAT_SUN) p->hat_pat = 0;
    if (p->pat == PAT_SOLID) p->patscale = p->patvar = 0;
    if (p->pat != PAT_BLOCK && p->pat != PAT_SWIRL) p->patvar = 0;
    if (p->glasses == GL_NONE) p->glass_c = 0;
    if (p->prop == PROP_NONE) p->prop_c = 0;
    if (!p->pack) p->pack_c = 0;
    if (!p->scarf) p->scarf_c = 0;
    if (p->bottom == BT_BARE) p->bot_c = p->bpat = 0;
    if (p->bottom == BT_TIGHTS) p->bpat = 0;
    if (p->hair == HAIR_BALD) p->hair_c = (uint8_t)(p->hair_c % 8 == 0 ? 0 : p->hair_c);
    if (p->beard == BEARD_NONE && p->stache == STACHE_NONE && p->hair == HAIR_BALD) p->hair_c = 0;
    if (p->body == BODY_CHILD || p->body == BODY_TODDLER) { p->beard = BEARD_NONE; p->stache = STACHE_NONE; }
}

static void sanitize(Person *p)
{
    if (p->finn) return;
    if (line_pat(p->pat)) { deorange(&p->c1, PC_NAVY); deorange(&p->c2, PC_WHITE); }
    if (p->bpat == 4) deorange(&p->bot_c, PC_NAVY);
    if (p->hat_pat == 1) { deorange(&p->hat_c, PC_NAVY); deorange(&p->hat_c2, PC_WHITE); }
    if (p->hat_pat == 3) { deorange(&p->hat_c, PC_NAVY); deorange(&p->hat_c2, PC_WHITE); }
    if (p->c1 == p->c2) p->c2 = PC_WHITE;
    if (p->c1 == PC_WHITE && p->c2 == PC_WHITE) p->c2 = PC_NAVY;
    /* big hair and hats do not mix */
    bool tall = p->hair == HAIR_AFRO || p->hair == HAIR_MOHAWK || p->hair == HAIR_SPIKY || p->hair == HAIR_BUN;
    if (tall && p->hat != HAT_NONE && p->hat != HAT_BAND) p->hat = HAT_NONE;
    if (p->hair == HAIR_CURLS && (p->hat == HAT_TOP || p->hat == HAT_CHEF || p->hat == HAT_CONE || p->hat == HAT_BERET || p->hat == HAT_BUBBLE)) p->hat = HAT_NONE;
    if ((p->hat == HAT_BUBBLE || p->hat == HAT_SKIHELM || p->hat == HAT_HARD || p->hat == HAT_MUFFS) && (p->hair == HAIR_PIGS || p->hair == HAIR_PONY || p->hair == HAIR_BUN)) p->hair = HAIR_CROP;
    if (p->hat == HAT_SUN && (p->hair == HAIR_PIGS)) p->hair = HAIR_BOB;
    if (p->hat == HAT_BUBBLE) p->scarf = 0;
    if (p->glasses == GL_SHADES && p->expr == EX_WINK) p->expr = EX_HAPPY;
    if (p->skis) { p->pose = POSE_STAND; if (p->prop != PROP_POLES) p->prop = PROP_NONE; }
    else if (p->prop == PROP_POLES) p->prop = PROP_NONE;
    if (p->pose == POSE_CARRY) p->prop = PROP_BOX; else if (p->prop == PROP_BOX) p->prop = PROP_NONE;
    if (p->pose != POSE_STAND && p->pose != POSE_WALK && p->prop != PROP_BOX && p->prop != PROP_NONE) p->prop = PROP_NONE;
    canon(p);
}

void person_random(Rng *R, int th, Person *p)
{
    memset(p, 0, sizeof *p);
    p->theme = (uint8_t)th;
    p->body = (uint8_t)wpick(R, W_BODY, BODY_COUNT);
    p->pose = (uint8_t)wpick(R, W_POSE, POSE_COUNT);
    if ((p->body == BODY_ELDER) && (p->pose == POSE_RUN || p->pose == POSE_DANCE || p->pose == POSE_CHEER)) p->pose = POSE_WALK;
    if (p->body == BODY_TODDLER && p->pose == POSE_CARRY) p->pose = POSE_STAND;
    p->pv = (uint8_t)ri(R, 0, 2);
    p->face = ri(R, 0, 1) ? 1 : -1;
    p->head = (uint8_t)ri(R, 0, HEAD_COUNT - 1);
    p->nose = (uint8_t)ri(R, 0, NOSE_COUNT - 1);
    p->eyes = (uint8_t)ri(R, 0, EYES_COUNT - 1);
    p->expr = (uint8_t)wpick(R, W_EXPR, EX_COUNT);
    p->mouth = (uint8_t)ri(R, 0, 2);
    p->brows = (uint8_t)ri(R, 0, BROW_COUNT - 1);
    p->eyec = (uint8_t)ri(R, 0, 4);
    p->skin = (uint8_t)ri(R, 0, 7);
    bool kid = p->body == BODY_CHILD || p->body == BODY_TODDLER;
    p->hair = (uint8_t)wpick(R, W_HAIR, HAIR_COUNT);
    if (kid && (p->hair == HAIR_BUZZ || p->hair == HAIR_BALD || p->hair == HAIR_MOHAWK)) p->hair = HAIR_CROP;
    if (p->body == BODY_ELDER && ri(R, 0, 99) < 22) p->hair = HAIR_BALD;
    if (p->body == BODY_ELDER) p->hair_c = (uint8_t)(ri(R, 0, 99) < 75 ? (ri(R, 0, 1) ? 5 : 7) : wpick(R, W_HAIRC, 12));
    else p->hair_c = (uint8_t)(ri(R, 0, 99) < 94 ? wpick(R, W_HAIRC, 9) : ri(R, 9, 11));
    if (p->hair_c == 12) p->hair_c = 2;
    if (p->hair == HAIR_TUFTS && p->hair_c == 6) p->hair_c = 3;      /* ginger tufts are Finn's; decoys get them on purpose */
    int r = ri(R, 0, 99);
    if (r < 12) p->glasses = (uint8_t)ri(R, GL_ROUND, GL_HALF);
    else if (th == TH_BEACH && r < 34) p->glasses = GL_SHADES;
    else if (th == TH_SKI && r < 24) p->glasses = GL_SHADES;
    p->glass_c = (uint8_t)ri(R, 0, 5);
    if (!kid) {
        r = ri(R, 0, 99);
        p->beard = (uint8_t)(r < 10 ? BEARD_FULL : r < 18 ? BEARD_GOATEE : r < 28 ? BEARD_STUBBLE : 0);
        r = ri(R, 0, 99);
        p->stache = (uint8_t)(r < 8 ? ri(R, 1, 3) : 0);
    }
    p->freckles = (uint8_t)(ri(R, 0, 99) < 12);
    p->earring = (uint8_t)(ri(R, 0, 99) < 8);
    p->hat = (uint8_t)pick_hat(R, th);
    p->hat_c = (uint8_t)rcol(R); p->hat_c2 = (uint8_t)rcol(R);
    if (p->hat_c == p->hat_c2) p->hat_c2 = PC_WHITE;
    r = ri(R, 0, 99);
    p->hat_pat = (uint8_t)(r < 68 ? 0 : r < 82 ? 1 : r < 92 ? 2 : 3);
    if (p->hat == HAT_BEANIE && p->hat_c == PC_TEAL && p->hat_pat == 0) p->hat_c = PC_DEEPTEAL;      /* Finn's plain teal beanie is rare */
    if (p->hat == HAT_SKIHELM || p->hat == HAT_BUBBLE || p->hat == HAT_HARD) {
        static const uint8_t hc[] = { PC_WHITE, PC_RED, PC_NAVY, PC_GREY, PC_CHARCOAL, PC_YELLOW, PC_SKY, PC_LIME, PC_PINK, PC_PURPLE };
        p->hat_c = hc[ri(R, 0, NA(hc) - 1)];
    }
    if (p->hat == HAT_CHEF) p->hat_c = PC_WHITE;
    /* clothes */
    p->garment = (uint8_t)wpick(R, W_GAR[th], GAR_COUNT);
    p->pat = (uint8_t)wpick(R, W_PAT[p->garment], PAT_COUNT);
    p->patscale = (uint8_t)ri(R, 0, 2); p->patvar = (uint8_t)ri(R, 0, 3);
    pick_cols(R, p);
    switch (p->garment) {
    case GAR_TSHIRT: case GAR_SHIRT: case GAR_SKIRTTOP: case GAR_APRON: case GAR_COVERALL: p->sleeve = (uint8_t)(ri(R, 0, 99) < 62 ? 1 : 2); break;
    case GAR_DRESS: p->sleeve = (uint8_t)ri(R, 0, 2); break;
    case GAR_SWIM: p->sleeve = (uint8_t)ri(R, 0, 1); break;
    case GAR_SUNDRESS: p->sleeve = 0; break;
    default: p->sleeve = 2; break;
    }
    p->len = (uint8_t)ri(R, 0, 2);
    switch (p->garment) {
    case GAR_DRESS: case GAR_SUNDRESS: case GAR_SKIRTTOP: p->bottom = (uint8_t)(ri(R, 0, 99) < 55 ? BT_BARE : BT_TIGHTS); break;
    case GAR_SWIM: p->bottom = BT_SHORTS; break;
    case GAR_SKISUIT: case GAR_SPACESUIT: case GAR_COVERALL: p->bottom = BT_TROUSERS; break;
    default: p->bottom = (uint8_t)(ri(R, 0, 99) < (th == TH_BEACH ? 75 : 30) ? BT_SHORTS : BT_TROUSERS); break;
    }
    if (p->garment == GAR_COAT || p->garment == GAR_HOODIE) { if (p->bottom == BT_SHORTS && th != TH_BEACH) p->bottom = BT_TROUSERS; }
    p->bot_c = TROUSER_COL[ri(R, 0, NA(TROUSER_COL) - 1)];
    if (p->bottom == BT_SHORTS && ri(R, 0, 2) == 0) p->bot_c = (uint8_t)rcol(R);
    if (p->bottom == BT_TIGHTS) p->bot_c = (uint8_t)(ri(R, 0, 1) ? PC_CHARCOAL : rcol(R));
    if (p->garment == GAR_SKISUIT || p->garment == GAR_SPACESUIT || p->garment == GAR_COVERALL) p->bot_c = ri(R, 0, 99) < 60 ? p->c1 : (ri(R, 0, 1) ? p->c2 : PC_CHARCOAL);
    if (p->garment == GAR_SPACESUIT && ri(R, 0, 99) < 40) { p->c1 = ri(R, 0, 1) ? PC_WHITE : PC_GREY; if (p->c2 == p->c1) p->c2 = PC_SKY; if (p->pat != PAT_SOLID && p->pat != PAT_BLOCK) p->pat = PAT_SOLID; p->bot_c = p->c1; }
    r = ri(R, 0, 99);
    p->bpat = (uint8_t)(r < 80 ? 0 : r < 85 ? 1 : r < 91 ? 2 : r < 95 ? 3 : 4);
    if (p->garment == GAR_SKISUIT || p->garment == GAR_SPACESUIT || p->garment == GAR_COVERALL || p->garment == GAR_DUNGAREES) p->bpat = 0;
    {
        static const uint8_t wsh[4][SHOE_COUNT] = { { 40, 4, 48, 8, 0 }, { 38, 26, 8, 28, 0 }, { 10, 34, 0, 0, 56 }, { 40, 50, 0, 0, 10 } };
        p->shoe = (uint8_t)wpick(R, wsh[th], SHOE_COUNT);
        static const uint8_t sc[] = { PC_WHITE, PC_BROWN, PC_CHARCOAL, PC_RED, PC_NAVY, PC_GREY, PC_BLUE, PC_SAND, PC_PURPLE, PC_YELLOW };
        p->shoe_c = sc[ri(R, 0, NA(sc) - 1)];
    }
    p->prop_c = (uint8_t)rcol(R);
    if (ri(R, 0, 99) < 30 && (p->pose == POSE_STAND || p->pose == POSE_WALK)) {
        static const uint8_t pw[4][4] = { { 30, 40, 20, 10 }, { 20, 8, 20, 52 }, { 30, 10, 20, 40 }, { 40, 0, 40, 20 } };
        static const uint8_t pm[4] = { PROP_BALLOON, PROP_ICE, PROP_FLAG, PROP_BAG };
        p->prop = pm[wpick(R, pw[th], 4)];
    }
    if (ri(R, 0, 99) < (th == TH_BEACH ? 6 : 14)) { p->pack = 1; p->pack_c = (uint8_t)rcol(R); }
    { int sc = th == TH_SKI ? 40 : th == TH_MARKET ? 12 : 4; if (ri(R, 0, 99) < sc) { p->scarf = 1; p->scarf_c = (uint8_t)rcol(R); } }
    if (th == TH_SKI) { if (ri(R, 0, 99) < 60) { p->gloves = 1; } if (ri(R, 0, 99) < 30) { p->skis = 1; p->prop = ri(R, 0, 1) ? PROP_POLES : PROP_NONE; p->prop_c = (uint8_t)rcol(R); } }
    if (th == TH_SPACE && ri(R, 0, 99) < 55) p->gloves = 1;
    if (p->garment == GAR_SKISUIT || p->garment == GAR_SPACESUIT) p->gloves = (uint8_t)(ri(R, 0, 99) < 70);
    p->scarf_c = p->scarf ? p->scarf_c : 0;
    sanitize(p);
}

/* ------------------------------------------------------------ Finn */
void person_finn(Person *p)
{
    memset(p, 0, sizeof *p);
    p->finn = 1; p->face = 1;
    p->body = BODY_AVERAGE; p->pose = POSE_STAND; p->head = HEAD_ROUND; p->nose = NOSE_BUTTON; p->eyes = EYES_ROUND; p->expr = EX_HAPPY; p->mouth = 1; p->brows = BROW_THIN;
    p->eyec = 0; p->skin = 1;
    p->hair = HAIR_TUFTS; p->hair_c = HAIR_AUBURN;
    p->hat = HAT_BEANIE; p->hat_c = PC_TEAL; p->hat_c2 = PC_DEEPTEAL; p->hat_pat = 0;
    p->garment = GAR_TSHIRT; p->sleeve = 2; p->pat = PAT_HSTRIPE; p->patscale = 1; p->c1 = PC_ORANGE; p->c2 = PC_CREAM; p->c3 = PC_DORANGE;
    p->bottom = BT_TROUSERS; p->bot_c = PC_DENIM; p->bpat = 0;
    p->shoe = SHOE_SNEAKER; p->shoe_c = PC_LIME2;
    p->pack = 1; p->pack_c = PC_MUSTARD;
    p->freckles = 1;
}

/* ------------------------------------------------------------ decoys: Finn's features, one or two at a time */
static void feature(Rng *R, Person *p, int f)
{
    switch (f) {
    case 0: p->pat = PAT_SOLID; p->c1 = (uint8_t)(ri(R, 0, 3) ? PC_ORANGE : PC_DORANGE); p->patscale = p->patvar = 0; break;                   /* plain orange shirt */
    case 1: p->pat = PAT_VSTRIPE; p->c1 = PC_ORANGE; p->c2 = (uint8_t)(ri(R, 0, 1) ? PC_CREAM : PC_WHITE); p->patscale = (uint8_t)ri(R, 0, 2); break;   /* vertical orange stripes */
    case 2: { static const uint8_t bc[] = { PC_BLUE, PC_GREEN, PC_NAVY, PC_DENIM, PC_SKY, PC_FOREST, PC_DEEPTEAL };
              p->pat = PAT_HSTRIPE; p->c1 = bc[ri(R, 0, NA(bc) - 1)]; p->c2 = (uint8_t)(ri(R, 0, 1) ? PC_CREAM : PC_WHITE); p->patscale = 1; break; }   /* blue / green stripes */
    case 3: p->hat = HAT_BEANIE; p->hat_c = PC_TEAL; p->hat_c2 = PC_DEEPTEAL; p->hat_pat = 0; break;                                          /* his beanie */
    case 4: p->hair = HAIR_TUFTS; p->hair_c = HAIR_AUBURN; break;                                                                             /* his hair */
    case 5: p->pack = 1; p->pack_c = PC_MUSTARD; break;                                                                                       /* his backpack */
    default: p->shoe = SHOE_SNEAKER; p->shoe_c = PC_LIME2; break;                                                                              /* his shoes */
    }
}

void person_decoy(Rng *R, Person *p, int mode)
{
    if (mode < 7) feature(R, p, mode);
    else {
        int a = ri(R, 0, 6), b;
        do b = ri(R, 0, 6); while (b == a || (a <= 2 && b <= 2));
        feature(R, p, a); feature(R, p, b);
    }
    if (p->garment == GAR_SWIM && p->pat == PAT_SOLID && p->c1 == PC_ORANGE) p->c1 = PC_DORANGE;
    sanitize(p);
    /* the hat/hair rules may have undone a feature: that only makes the decoy less like him */
}

/* ------------------------------------------------------------ signatures */
uint64_t person_sig(const Person *p)
{
    uint64_t h = 1469598103934665603ull;
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < sizeof *p; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

uint32_t person_outfit(const Person *p)
{
    uint32_t v[14] = { p->garment, p->pat, p->patscale, p->patvar, p->c1, p->pat != PAT_SOLID ? p->c2 : 255u, p->c3, p->bottom, p->bot_c, p->bpat, p->hat, p->hat_c, p->sleeve, p->len };
    uint32_t h = 2166136261u;
    for (int i = 0; i < 14; i++) { h ^= v[i]; h *= 16777619u; h ^= h >> 15; }
    return h;
}

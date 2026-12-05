/* world_kit_frost2.c - Frost and Wild kit, part 2: fjord, desert, rainforest and volcano props, and the snow plough.  Same conventions as part 1:
 * local frame x away from the road, y up, z along the route; RF_ROAD props stand on the centre line with x across.  Everything is built from
 * boxes, prisms and cones (no flat cards except steam, ash and light shafts); nothing allocates. */
#include "kit_frost.h"

static float SZ(const KCtx *c, float def) { return (c->p0 > 0.05f ? c->p0 : def) * (c->scale > 0.01f ? c->scale : 1.0f); }
static void rod(KCtx *c, int role, PG_V3 a, PG_V3 b, float r, int n) { kprism_a(c, role, a, b, r, r, n, 1.0f, 0); }
static void bx(KCtx *c, int role, int top, float cx, float cz, float hx, float hz, float y0, float y1, float mul)
{
    kbox(c, role, top, cx, cz, hx, hz, y0, y1, 0, 0, mul, 31);
}
static void glow(KCtx *c, int role, PG_V3 a, PG_V3 b, float ra, float rb, int n)
{
    br_mb_prism(kmb(c, role), a, b, ra, rb, n, KU(role), pg_rgb(255, 255, 255), 1);
}

/* ---------------------------------------------------------------- Glacier Pass: the snow plough (a gritter with a blade and an amber beacon) */
static void kf_plough(KCtx *c)
{
    float s = SZ(c, 1.0f), x = 5.0f * s;
    bx(c, KR_LIVERY, KR_ROOF_FLAT, x, 0, 1.3f * s, 3.4f * s, 0.7f * s, 2.5f * s, 1.0f);                    /* the load box */
    bx(c, KR_LIVERY, KR_ROOF_FLAT, x, 3.9f * s, 1.25f * s, 1.0f * s, 0.7f * s, 3.0f * s, 0.95f);            /* the cab */
    kwall(c, KR_CARCAB, x - 1.26f * s, 4.9f * s, x - 1.26f * s, 2.9f * s, 1.9f * s, 2.8f * s, 0, 0, 1.0f, 0);
    bx(c, KR_HAZARD, KR_HAZARD, x, 5.7f * s, 1.55f * s, 0.25f * s, 0.7f * s, 1.9f * s, 1.0f);              /* the blade */
    if (c->lod < 2) {
        for (int i = 0; i < 4; i++) {
            float z = (i < 2 ? -2.4f : 3.8f) * s, xx = x + (i & 1 ? 1.4f : -1.4f) * s;
            kprism_a(c, KR_POLE, kp(c, xx - 0.25f, 0.55f, z), kp(c, xx + 0.25f, 0.55f, z), 0.55f * s, 0.55f * s, 6, 0.6f, 1);
        }
        glow(c, KR_SPARK, kp(c, x, 3.0f * s, 3.6f * s), kp(c, x, 3.5f * s, 3.6f * s), 0.22f, 0.18f, 5);
    }
}

/* ---------------------------------------------------------------- Fjord Shelf */
static void kf_stilt(KCtx *c)              /* fish-farm house on stilts, RF_WATER */
{
    float s = SZ(c, 1.0f), x = 7.0f;
    for (int i = 0; i < 6; i++)
        kprismv(c, KRF_WOOD, x + (i & 1 ? 2.8f : -2.8f) * s, (float)(i / 2 - 1) * 4.0f * s, -3.0f, 2.8f * s, 0.2f, 0.17f, 4, 0.8f, 0);
    bx(c, KRF_WOOD, KRF_WOOD, x, 0, 3.6f * s, 5.0f * s, 2.4f * s, 2.8f * s, 0.9f);
    kbox(c, KRF_LOGWALL, KRF_LOGWALL, x, 0, 3.0f * s, 4.2f * s, 2.8f * s, 5.4f * s, 8.0f, 2.6f * s, 1.0f, 15);
    kroof_gable(c, KRF_ROOF, KRF_LOGWALL, x, 0, 3.5f * s, 4.8f * s, 5.4f * s, 2.0f * s, 1.0f);
    if (c->lod == 0) {                                                              /* a crate and an orange buoy on the deck */
        bx(c, KRF_WOOD, KRF_WOOD, x - 2.6f * s, -3.4f * s, 0.6f, 0.6f, 2.8f * s, 3.5f * s, 0.9f);
        kprism_a(c, KR_HAZARD, kp(c, x + 2.6f * s, 3.0f * s, 3.8f * s), kp(c, x + 2.6f * s, 4.1f * s, 3.8f * s), 0.45f, 0.45f, 6, 1.0f, 1);
    }
}
static void kf_truck(KCtx *c)              /* box truck with a trailer, parked, along the verge */
{
    float x = 4.0f;
    bx(c, KR_LIVERY, KR_ROOF_FLAT, x, 3.2f, 1.25f, 1.0f, 0.5f, 2.8f, 1.0f);
    kwall(c, KR_CARCAB, x - 1.26f, 4.1f, x - 1.26f, 2.3f, 1.7f, 2.7f, 0, 0, 1.0f, 0);
    kbox(c, KR_CONT0, KR_ROOF_FLAT, x, -3.4f, 1.3f, 5.6f, 0.9f, 3.6f, 12.0f, 2.7f, 1.0f, 31);
    if (c->lod < 2) for (int i = 0; i < 5; i++) {
        float z = i == 0 ? 3.4f : -1.5f - (float)(i - 1) * 1.4f - 3.0f;
        kprism_a(c, KR_POLE, kp(c, x - 0.35f, 0.5f, z), kp(c, x + 0.35f, 0.5f, z), 0.5f, 0.5f, 6, 0.55f, 1);
    }
}
static void kf_rocknet(KCtx *c)            /* a steel gallery of posts and rails over the road, a sloped mesh roof */
{
    float L = SZ(c, 40.0f), hz = L * 0.5f, rd = c->rd + 0.8f;
    for (float z = -hz + 2.0f; z <= hz; z += 8.0f) {
        for (int k = -1; k <= 1; k += 2) kbox(c, KR_STEEL, KR_STEEL, (float)k * rd, z, 0.45f, 0.45f, -1.0f, 7.0f, 0, 0, 0.9f, c->lod == 0 ? 15 : 5);
        bx(c, KR_STEEL, KR_STEEL, 0, z, rd, 0.3f, 7.0f, 7.5f, 0.85f);
    }
    for (int k = -1; k <= 1; k += 2) kbox(c, KR_STEEL, KR_STEEL, (float)k * rd, 0, 0.2f, hz, 6.7f, 7.0f, 0, 0, 0.9f, 3 | 4 | 8 | 16);
    kroof_flat(c, KR_HAZARD, 0, 0, rd, hz, 7.6f, 0.8f);
}
static void portal_base(KCtx *c, int role, int top, float side, float H)
{
    float rd = c->rd + 0.4f;
    kbox(c, role, top, -(rd + side * 0.5f), 0, side * 0.5f, 1.6f, -1.0f, H, 6, 6, 1.0f, 4 | 8 | 16 | 1);
    kbox(c, role, top, rd + side * 0.5f, 0, side * 0.5f, 1.6f, -1.0f, H, 6, 6, 0.95f, 4 | 8 | 16 | 1);
}
static void kf_portal_arch(KCtx *c)        /* round stone mouth: a stepped arch of voussoirs */
{
    float rd = c->rd + 0.4f;
    portal_base(c, KR_CLIFF, KR_ROCK, 7.0f, 12.0f);
    for (int i = 0; i < 9; i++) {
        float f = (float)i / 8.0f, x = -rd + 2.0f * rd * f, y = 6.8f + 3.4f * sinf(f * PG_PI);
        kbox(c, KR_ROCK, KR_ROCK, x, -0.2f, 2.0f * rd / 9.0f * 0.6f, 1.8f, y, y + 1.6f, 0, 0, 0.95f, 31);
    }
    kbox(c, KR_ROCK, KR_ROCK, 0, -0.2f, rd + 6.0f, 1.9f, 12.0f, 13.2f, 0, 0, 0.9f, 31);
}
static void kf_portal_timber(KCtx *c)      /* timber frame: posts, a heavy lintel and braces */
{
    float rd = c->rd + 0.4f;
    portal_base(c, KR_CLIFF, KR_ROCK, 5.0f, 11.0f);
    for (int k = -1; k <= 1; k += 2) kbox(c, KRF_WOOD, KRF_WOOD, (float)k * rd, -1.4f, 0.7f, 0.7f, -0.5f, 7.4f, 0, 0, 1.0f, 31);
    bx(c, KRF_WOOD, KRF_WOOD, 0, -1.4f, rd + 0.7f, 0.8f, 7.4f, 8.6f, 1.0f);
    if (c->lod == 0) for (int k = -1; k <= 1; k += 2) rod(c, KRF_WOOD, kp(c, (float)k * rd, 5.8f, -1.4f), kp(c, (float)k * rd * 0.45f, 7.4f, -1.4f), 0.2f, 4);
}

/* ---------------------------------------------------------------- Redrock Canyon */
static void kf_archrock(KCtx *c)           /* a natural arch across the road (RF_ROAD): two ledged piers and a lintel with a ragged underside */
{
    float hw = c->rd + 9.0f, H = SZ(c, 26.0f), z = 0;
    for (int k = -1; k <= 1; k += 2) {
        float x = (float)k * (hw + 4.0f);
        kprism_a(c, KRF_STRATA, kp(c, x, -4.0f, z), kp(c, x * 0.98f, H * 0.62f, z + 1.0f), 9.0f, 7.0f, 7, 0.95f, 0);
        kprism_a(c, KRF_STRATA2, kp(c, x * 0.98f, H * 0.62f, z + 1.0f), kp(c, x * 0.86f, H * 0.80f, z), 7.0f, 6.0f, 7, 0.9f, 0);
    }
    kbox(c, KRF_STRATA, KRF_TOP, 0, z, hw + 6.0f, 5.5f, H * 0.78f, H * 0.78f + 5.0f, 12.0f, 6.0f, 1.0f, 31);
    kbox(c, KRF_STRATA2, KRF_TOP, 0, z + 0.5f, hw * 0.55f, 4.0f, H * 0.78f - 1.6f, H * 0.78f, 12.0f, 3.0f, 0.9f, 31);
}
static void kf_hoodoo(KCtx *c)             /* three sandstone pillars with caprocks */
{
    float H = SZ(c, 16.0f);
    int np = c->lod == 0 ? 3 : c->lod == 1 ? 2 : 1, sd = c->lod == 0 ? 7 : c->lod == 1 ? 6 : 5;
    for (int i = 0; i < np; i++) {
        float x = 6.0f + (float)i * 4.5f + kr(c, 3 + i) * 2.0f, z = ((float)i - 1.0f) * 6.0f + kr(c, 7 + i) * 3.0f, h = H * (0.6f + 0.4f * kr(c, 11 + i)), r = 1.8f + 1.2f * kr(c, 13 + i);
        kprism_a(c, KRF_STRATA, kp(c, x, -2.0f, z), kp(c, x, h * 0.55f, z), r * 1.3f, r * 0.8f, sd, 0.95f, 0);
        kprism_a(c, KRF_STRATA2, kp(c, x, h * 0.55f, z), kp(c, x, h * 0.9f, z), r * 0.8f, r * 0.9f, sd, 0.92f, 0);
        kprism_a(c, KRF_STRATA, kp(c, x, h * 0.9f, z), kp(c, x, h + 0.9f, z), r * 1.5f, r * 1.2f, sd, 1.0f, 1);
    }
}
static void kf_saguaro(KCtx *c)
{
    float h = SZ(c, 1.0f) * (5.0f + 3.0f * kr(c, 1)), r = 0.42f * SZ(c, 1.0f);
    int n = c->lod == 0 ? 7 : 5;
    kprismv(c, KR_BUSH, 0, 0, -0.3f, h, r, r * 0.8f, n, 1.0f, 1);
    if (c->lod == 2) return;
    for (int k = -1; k <= 1; k += 2) {
        float y = h * (0.35f + 0.2f * kr(c, 2 + (k > 0)));
        PG_V3 a = kp(c, 0, y, 0), b = kp(c, (float)k * h * 0.32f, y + 0.4f, 0), t = kp(c, (float)k * h * 0.34f, y + h * 0.45f, 0);
        rod(c, KR_BUSH, a, b, r * 0.7f, n);
        kprism_a(c, KR_BUSH, b, t, r * 0.7f, r * 0.5f, n, 0.95f, 1);
    }
}
static void kf_scrub(KCtx *c)
{
    float s = SZ(c, 1.0f);
    for (int i = 0; i < (c->lod == 0 ? 3 : 1); i++)
        kprism_a(c, KR_BUSH, kp(c, (float)i * 1.2f - 1.0f, -0.2f, (float)(i - 1) * 1.1f), kp(c, (float)i * 1.2f - 1.0f, (0.9f + 0.4f * kr(c, i + 1)) * s, (float)(i - 1) * 1.1f), 1.3f * s, 0.5f * s, c->lod == 0 ? 6 : 4, 0.9f, 1);
}
static void kf_juniper(KCtx *c)            /* twisted dark conifer: a leaning trunk, two lobes of needles */
{
    float h = SZ(c, 1.0f) * (5.0f + 2.5f * kr(c, 1)), lean = (kr(c, 2) - 0.5f) * 2.4f;
    kprism_a(c, KR_BARK, kp(c, 0, -0.3f, 0), kp(c, lean, h * 0.6f, 0), 0.34f, 0.2f, 5, 0.8f, 0);
    kprism_a(c, KRF_NEEDLE, kp(c, lean * 0.5f, h * 0.3f, 0), kp(c, lean * 0.9f, h * 0.75f, 0.4f), h * 0.3f, h * 0.12f, 6, 0.95f, 1);
    if (c->lod < 2) kprism_a(c, KRF_NEEDLE, kp(c, lean, h * 0.55f, 0), kp(c, lean * 1.2f, h, 0), h * 0.24f, 0.1f, 6, 1.0f, 0);
}
static void kf_westfront(KCtx *c)          /* ghost-town false front: a tall flat facade, weathered boards, a sagging porch */
{
    float hx = 6.0f, hz = 6.5f, x0 = 4.5f, fh = 6.4f;
    kwall(c, KRF_WIN, x0, hz, x0, -hz, 0, 3.3f, hz * 0.5f, 3.3f, 1.0f, 0);
    kwall(c, KRF_LOGWALL, x0, hz, x0, -hz, 3.3f, fh, hz * 0.5f, 3.1f, 0.95f, 0);                 /* the false front above the porch roof */
    kwall(c, KRF_LOGWALL, x0, hz, x0 + 2 * hx, hz, 0, 4.6f, 8.0f, 4.0f, 0.86f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0, -hz, 0, 4.6f, 8.0f, 4.0f, 0.8f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, hz, x0 + 2 * hx, -hz, 0, 4.6f, 8.0f, 4.0f, 0.74f, 0);
    kroof_flat(c, KRF_ROOF, x0 + hx, 0, hx, hz, 4.6f, 0.95f);
    kbox(c, KRF_WOOD, KRF_ROOF, x0 - 1.4f, 0, 1.4f, hz, 3.0f, 3.3f, 0, 0, 0.95f, 31);           /* porch roof */
    if (c->lod == 0) for (int i = -2; i <= 2; i += 2) kprismv(c, KRF_WOOD, x0 - 2.6f, (float)i * hz * 0.4f, -0.2f, 3.0f, 0.12f, 0.12f, 4, 0.9f, 0);
}
static void kf_headframe(KCtx *c)          /* mine headframe: an A-frame of steel, a sheave wheel, a shed and two rail trucks */
{
    float x = 8.0f, h = SZ(c, 16.0f);
    for (int k = -1; k <= 1; k += 2) {
        rod(c, KR_STEEL, kp(c, x - 3.0f, -0.5f, (float)k * 4.0f), kp(c, x + 1.0f, h, (float)k * 0.6f), 0.28f, 4);
        rod(c, KR_STEEL, kp(c, x + 5.0f, -0.5f, (float)k * 4.0f), kp(c, x + 1.0f, h, (float)k * 0.6f), 0.28f, 4);
    }
    if (c->lod < 2) {
        kprism_a(c, KR_STEEL, kp(c, x + 1.0f, h, -1.4f), kp(c, x + 1.0f, h, 1.4f), 1.6f, 1.6f, 8, 0.9f, 1);
        rod(c, KR_STEEL, kp(c, x - 2.0f, 4.0f, 3.2f), kp(c, x + 4.0f, 4.0f, -3.2f), 0.15f, 3);
        rod(c, KR_STEEL, kp(c, x - 2.0f, 4.0f, -3.2f), kp(c, x + 4.0f, 4.0f, 3.2f), 0.15f, 3);
    }
    kbox(c, KRF_LOGWALL, KRF_ROOF, x + 9.0f, 0, 3.0f, 4.0f, -0.2f, 3.4f, 8.0f, 3.4f, 0.9f, 31);
    if (c->lod == 0) for (int i = 0; i < 2; i++) kbox(c, KR_STEEL, KR_STEEL, x - 6.5f, -3.0f + (float)i * 3.2f, 0.9f, 1.3f, 0.5f, 1.6f, 0, 0, 0.8f, 31);
}
static void kf_lightshaft(KCtx *c)         /* beams of light in the slot canyon (soft cards from the rim to the floor) */
{
    for (int i = 0; i < 3; i++) {
        float z = ((float)i - 1.0f) * 7.0f + kr(c, i + 1) * 3.0f, x = 3.0f + 6.0f * kr(c, i + 4), top = 18.0f + 6.0f * kr(c, i + 8);
        PG_V3 a = kp(c, x, 0.0f, z), b = kp(c, x + 5.0f, 0.0f, z + 1.5f), cc = kp(c, x + 8.0f, top, z + 1.5f), d = kp(c, x + 3.0f, top, z);
        kquad(c, KRF_BEAM, a, b, cc, d, 1.3f, pg_v3(0, 0, 1), 1);
    }
}

/* ---------------------------------------------------------------- Rainforest Spur */
/* a rounded crown: an ellipsoid of stacked frusta, dark underneath and bright on top, so it reads as a volume and not as a card.  (cx,cy,cz) is its centre,
 * rx/ry the radii, `layers` stacked rings of n sides; jit shifts every ring a little so no crown is a perfect stack */
static void crown(KCtx *c, float cx, float cy, float cz, float rx, float ry, int layers, int n, float mlo, float mhi, float jit)
{
    for (int i = 0; i < layers; i++) {
        float t0 = (float)i / (float)layers, t1 = (float)(i + 1) / (float)layers;
        float a0 = -1.22f + 2.44f * t0, a1 = -1.22f + 2.44f * t1;
        float m = mlo + (mhi - mlo) * 0.5f * (t0 + t1);
        float ox = (kr(c, 20 + i) - 0.5f) * jit, oz = (kr(c, 30 + i) - 0.5f) * jit;
        kprism_a(c, KRF_LEAF, kp(c, cx + ox, cy + ry * sinf(a0), cz + oz), kp(c, cx + ox, cy + ry * sinf(a1), cz + oz), rx * cosf(a0), rx * cosf(a1), n, m, i == layers - 1);
    }
}
static void kf_jtree(KCtx *c)              /* three rainforest trees (var chosen per instance): an emergent giant with a wide umbrella, a round broadleaf, a tiered column */
{
    int shape = (int)(kr(c, 2) * 3.0f);
    if (shape > 2) shape = 2;
    float sz = SZ(c, 1.0f);
    int n = c->lod == 0 ? 7 : c->lod == 1 ? 6 : 5, L = c->lod == 0 ? 3 : 2, nt = c->lod == 0 ? 6 : 5;
    if (shape == 0) {                                                       /* emergent giant: straight buttressed trunk, flat wide umbrella, hanging vines */
        float h = sz * (22.0f + 8.0f * kr(c, 1)), r = h * 0.032f;
        kprism_a(c, KR_BARK, kp(c, 0, -0.5f, 0), kp(c, 0, h * 0.8f, 0), r * 1.9f, r * 0.8f, nt, 0.9f, 0);
        if (c->lod < 2) for (int i = 0; i < 3; i++) {
            float a = 2.1f * (float)i + kr(c, 5) * 3.0f;
            kprism_a(c, KR_BARK, kp(c, cosf(a) * r * 3.2f, -0.4f, sinf(a) * r * 3.2f), kp(c, cosf(a) * r * 0.5f, h * 0.2f, sinf(a) * r * 0.5f), r * 0.55f, r * 0.12f, 3, 0.85f, 0);
        }
        crown(c, 0, h * 0.86f, 0, h * 0.30f, h * 0.085f, L, n, 0.55f, 1.18f, h * 0.05f);
        if (c->lod < 2) crown(c, h * 0.2f, h * 0.80f, h * 0.12f, h * 0.17f, h * 0.06f, 2, n, 0.55f, 1.1f, h * 0.04f);
        if (c->lod == 0) {
            crown(c, -h * 0.18f, h * 0.78f, -h * 0.1f, h * 0.15f, h * 0.055f, 2, n, 0.55f, 1.1f, h * 0.04f);
            for (int i = 0; i < 3; i++) {
                float a = 2.0f * (float)i + 1.0f;
                kprism_a(c, KRF_LEAF, kp(c, cosf(a) * h * 0.2f, h * 0.8f, sinf(a) * h * 0.2f), kp(c, cosf(a) * h * 0.2f, h * 0.45f, sinf(a) * h * 0.2f), 0.08f, 0.05f, 3, 0.8f, 0);
            }
        }
    } else if (shape == 1) {                                                /* round broadleaf: a short trunk, a fat dome in three lobes */
        float h = sz * (9.0f + 4.0f * kr(c, 1)), r = h * 0.055f;
        kprism_a(c, KR_BARK, kp(c, 0, -0.5f, 0), kp(c, 0, h * 0.55f, 0), r * 1.6f, r * 0.8f, nt, 0.9f, 0);
        if (c->lod < 2) kprism_a(c, KR_BARK, kp(c, 0, h * 0.4f, 0), kp(c, h * 0.2f, h * 0.62f, h * 0.08f), r * 0.55f, r * 0.3f, 3, 0.85f, 0);
        crown(c, 0, h * 0.70f, 0, h * 0.34f, h * 0.30f, L + 1, n, 0.50f, 1.22f, h * 0.05f);
        if (c->lod < 2) crown(c, h * 0.24f, h * 0.60f, h * 0.14f, h * 0.22f, h * 0.2f, L, n, 0.5f, 1.15f, h * 0.04f);
        if (c->lod == 0) crown(c, -h * 0.22f, h * 0.58f, -h * 0.1f, h * 0.2f, h * 0.18f, L, n, 0.5f, 1.15f, h * 0.04f);
    } else {                                                                /* tiered column: a tall slim trunk with three flat tiers and a spire */
        float h = sz * (15.0f + 6.0f * kr(c, 1)), r = h * 0.03f;
        kprism_a(c, KR_BARK, kp(c, 0, -0.5f, 0), kp(c, 0, h * 0.9f, 0), r * 1.5f, r * 0.7f, nt, 0.9f, 0);
        crown(c, 0, h * 0.50f, 0, h * 0.30f, h * 0.06f, 2, n, 0.5f, 1.15f, h * 0.03f);
        crown(c, h * 0.02f, h * 0.67f, 0, h * 0.22f, h * 0.06f, 2, n, 0.55f, 1.2f, h * 0.03f);
        crown(c, 0, h * 0.82f, -h * 0.02f, h * 0.14f, h * 0.06f, 2, n, 0.6f, 1.22f, h * 0.02f);
        if (c->lod < 2) kprism_a(c, KRF_LEAF, kp(c, 0, h * 0.84f, 0), kp(c, 0, h * 1.0f, 0), h * 0.07f, 0.05f, 5, 1.2f, 1);
    }
}
static void kf_fern(KCtx *c)               /* undergrowth: a tree fern (scaly trunk, leafy crown), a ground fern mound, or a banana-leaf plant; sizes vary 2x */
{
    float s = SZ(c, 1.0f), h = s * (2.2f + 2.2f * kr(c, 1));
    int ns = c->lod == 0 ? 7 : c->lod == 1 ? 6 : 5;
    float k2 = kr(c, 2);
    if (k2 > 0.62f) {                                                       /* tree fern */
        if (c->lod < 2) kprismv(c, KR_BARK, 0, 0, -0.3f, h * 0.8f, 0.3f * s, 0.2f * s, 5, 0.8f, 0);
        crown(c, 0, h * 0.82f, 0, h * 0.62f, h * 0.14f, 2, ns, 0.6f, 1.2f, 0.2f);
        if (c->lod == 0) crown(c, 0.15f * h, h * 1.02f, 0.1f * h, h * 0.3f, h * 0.12f, 2, ns, 0.8f, 1.3f, 0.1f);
    } else if (k2 > 0.30f) {                                                /* ground fern mound: wide and low, bright at the rim of the fronds */
        crown(c, 0, h * 0.18f, 0, h * 0.85f, h * 0.30f, 2, ns, 0.55f, 1.15f, 0.3f);
        if (c->lod == 0) crown(c, h * 0.35f, h * 0.15f, h * 0.2f, h * 0.45f, h * 0.2f, 2, 6, 0.6f, 1.2f, 0.2f);
    } else {                                                                /* banana plant: a pseudo-trunk with a tuft of big leaves on spokes */
        if (c->lod < 2) kprismv(c, KR_BARK, 0, 0, -0.3f, h * 0.9f, 0.2f * s, 0.14f * s, 5, 1.05f, 0);
        for (int i = 0; i < (c->lod == 0 ? 5 : 3); i++) {
            float a = 1.25f * (float)i + kr(c, 6) * 3.0f;
            kprism_a(c, KRF_LEAF, kp(c, 0, h * 0.9f, 0), kp(c, cosf(a) * h * 0.85f, h * 0.7f, sinf(a) * h * 0.85f), 0.05f * s, h * 0.2f, 4, 1.15f, 0);
        }
    }
}
static void kf_fallen(KCtx *c)             /* a fallen trunk with a root plate, a mossy top and snapped branches, lying beside the road */
{
    float s = SZ(c, 1.0f), len = s * (6.0f + 5.0f * kr(c, 1)), r = 0.5f * s, x = 4.0f + 3.0f * kr(c, 3), a = (kr(c, 2) - 0.5f) * 1.3f;
    float dx = cosf(a) * len * 0.5f, dz = sinf(a) * len * 0.5f;
    kprism_a(c, KR_BARK, kp(c, x - dx, r * 0.9f, -dz), kp(c, x + dx, r * 0.75f, dz), r, r * 0.7f, c->lod == 0 ? 7 : 5, 0.85f, 1);
    if (c->lod == 2) return;
    kprism_a(c, KRF_LEAF, kp(c, x - dx * 0.8f, r * 1.55f, -dz * 0.8f), kp(c, x + dx * 0.5f, r * 1.35f, dz * 0.5f), r * 0.55f, r * 0.45f, 5, 1.0f, 1);
    kprism_a(c, KR_BARK, kp(c, x - dx - 0.2f, r * 1.1f, -dz), kp(c, x - dx + 0.15f, r * 1.1f, -dz), r * 1.7f, r * 1.5f, 6, 0.7f, 1);
    if (c->lod == 0) for (int i = 0; i < 2; i++) {
        float t = 0.3f + 0.4f * (float)i;
        kprism_a(c, KR_BARK, kp(c, x + dx * (2 * t - 1), r * 1.2f, dz * (2 * t - 1)), kp(c, x + dx * (2 * t - 1) + 0.9f, r * 1.2f + 1.0f, dz * (2 * t - 1) + 0.5f), r * 0.2f, r * 0.08f, 3, 0.8f, 0);
    }
}
static void kf_bush(KCtx *c)               /* broad leafy shrub: two or three dark-to-bright domes */
{
    float s = SZ(c, 1.0f), h = s * (1.6f + 1.2f * kr(c, 1));
    int n = c->lod == 0 ? 7 : 5;
    crown(c, 0, h * 0.5f, 0, h * 0.8f, h * 0.5f, 3, n, 0.5f, 1.2f, h * 0.1f);
    if (c->lod < 2) crown(c, h * 0.7f, h * 0.35f, h * 0.3f, h * 0.5f, h * 0.35f, 2, 6, 0.5f, 1.15f, h * 0.05f);
}
static void kf_stream(KCtx *c)             /* a stream glimpsed between the trees: a winding strip of water on the ground, mossy boulders along its bank */
{
    float x = 4.0f + 3.0f * kr(c, 3), hw = 2.2f + 1.0f * kr(c, 1), z0 = -30.0f;
    int seg = 6;
    for (int i = 0; i < seg; i++) {
        float za = z0 + 10.0f * (float)i, zb = za + 10.0f;
        float xa = x + 3.0f * sinf((float)i * 1.1f + kr(c, 2) * 6.0f), xb = x + 3.0f * sinf((float)(i + 1) * 1.1f + kr(c, 2) * 6.0f);
        kquad(c, KR_WATER, kp(c, xa - hw, 0.22f, za), kp(c, xa + hw, 0.22f, za), kp(c, xb + hw, 0.22f, zb), kp(c, xb - hw, 0.22f, zb), 1.1f, pg_v3(0, 1, 0), 1);
        if (c->lod < 2) {
            float bx0 = xa - hw - 0.8f, bz = za + 4.0f * kr(c, 10 + i);
            kprism_a(c, KR_ROCK, kp(c, bx0, 0, bz), kp(c, bx0, 0.9f + 0.6f * kr(c, 20 + i), bz), 0.9f, 0.5f, 5, 0.9f, 1);
            kprism_a(c, KRF_LEAF, kp(c, bx0, 0.85f, bz), kp(c, bx0, 1.2f, bz), 0.55f, 0.3f, 5, 1.0f, 1);
        }
    }
}
static void kf_cabin(KCtx *c)              /* log cabin with a porch and a stone chimney */
{
    float s = SZ(c, 1.0f), hx = 4.4f * s, hz = 5.2f * s, x0 = 4.5f;
    kwall(c, KRF_WIN2, x0, hz, x0, -hz, 0, 3.0f * s, hz * 0.5f, 3.0f * s, 1.0f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0 + 2 * hx, hz, 0, 3.0f * s, 8.0f, 3.0f * s, 0.74f, 0);
    kwall(c, KRF_LOGWALL, x0, hz, x0 + 2 * hx, hz, 0, 3.0f * s, 8.0f, 3.0f * s, 0.88f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0, -hz, 0, 3.0f * s, 8.0f, 3.0f * s, 0.8f, 0);
    kroof_gable(c, KRF_ROOF, KRF_LOGWALL, x0 + hx, 0, hx + 1.2f, hz + 0.8f, 3.0f * s, 2.4f * s, 1.0f);
    if (c->lod == 0) {
        kbox(c, KR_BRICK, KR_BRICK, x0 + 2 * hx - 0.8f, hz * 0.4f, 0.6f, 0.6f, 0, 6.0f * s, 0, 0, 0.9f, 31);
        bx(c, KRF_WOOD, KRF_WOOD, x0 - 1.4f, 0, 1.4f, hz * 0.8f, 0.0f, 0.3f, 0.95f);
    }
}
static void kf_logs(KCtx *c)               /* a stacked log pile: three rows of cylinders and the cut ends facing the road */
{
    int rows = c->lod == 0 ? 3 : c->lod == 1 ? 2 : 1, ns = c->lod == 0 ? 6 : 5;
    for (int r = 0; r < rows; r++)
        for (int i = 0; i < 4 - r; i++) {
            float x = 3.0f + (float)i * 1.15f + (float)r * 0.57f, y = 0.55f + (float)r * 1.0f;
            kprism_a(c, KR_BARK, kp(c, x, y, -3.4f), kp(c, x, y, 3.4f), 0.56f, 0.52f, ns, 0.9f, 1);
        }
}
static void kf_station(KCtx *c)            /* research station: a long two-storey block with lit windows, a lean-to and a radio mast */
{
    float hx = 5.0f, hz = 9.0f, x0 = 6.0f;
    kwall(c, KRF_WIN, x0, hz, x0, -hz, 0, 3.3f, hz * 0.5f, 3.3f, 1.0f, 0);
    kwall(c, KRF_WIN, x0, hz, x0, -hz, 3.3f, 6.6f, hz * 0.5f, 3.3f, 0.95f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0 + 2 * hx, hz, 0, 6.6f, 8.0f, 3.3f, 0.72f, 0);
    kwall(c, KRF_LOGWALL, x0, hz, x0 + 2 * hx, hz, 0, 6.6f, 8.0f, 3.3f, 0.86f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0, -hz, 0, 6.6f, 8.0f, 3.3f, 0.8f, 0);
    kroof_hip(c, KRF_ROOF, x0 + hx, 0, hx + 0.8f, hz + 0.8f, 6.6f, 2.2f, 0.8f, 1.0f);
    if (c->lod < 2) {
        rod(c, KR_STEEL, kp(c, x0 + hx, 7.0f, hz * 0.5f), kp(c, x0 + hx, 21.0f, hz * 0.5f), 0.16f, 4);
        glow(c, KR_NEON0, kp(c, x0 + hx, 21.0f, hz * 0.5f), kp(c, x0 + hx, 21.6f, hz * 0.5f), 0.24f, 0.2f, 5);
    }
}
static void kf_timberrail(KCtx *c)         /* plank bridge rail: two posts and two rails along 6 m, standing on the deck edge */
{
    for (int k = 0; k < 2; k++) kprismv(c, KRF_WOOD, 0, -3.0f + 6.0f * (float)k, 0.0f, 1.25f, 0.1f, 0.09f, 4, 0.9f, 1);
    for (int r = 0; r < 2; r++) kbox(c, KRF_WOOD, KRF_WOOD, 0, 0, 0.06f, 3.0f, 0.5f + 0.5f * (float)r, 0.62f + 0.5f * (float)r, 0, 0, 0.9f, 31);
}
static void kf_ropebridge(KCtx *c)         /* a rope bridge across the gorge beside the road: planks hung between two post pairs */
{
    float L = SZ(c, 34.0f), y = 1.4f;
    for (int k = -1; k <= 1; k += 2) {
        kprismv(c, KRF_WOOD, 6.0f, (float)k * 1.2f, -2.0f, y + 2.4f, 0.16f, 0.13f, 4, 0.9f, 1);
        kprismv(c, KRF_WOOD, 6.0f + L, (float)k * 1.2f, -2.0f, y + 2.4f, 0.16f, 0.13f, 4, 0.9f, 1);
        rod(c, KR_POLE, kp(c, 6.0f, y + 2.3f, (float)k * 1.2f), kp(c, 6.0f + L * 0.5f, y + 0.9f, (float)k * 1.2f), 0.05f, 3);
        rod(c, KR_POLE, kp(c, 6.0f + L * 0.5f, y + 0.9f, (float)k * 1.2f), kp(c, 6.0f + L, y + 2.3f, (float)k * 1.2f), 0.05f, 3);
    }
    int n = c->lod == 0 ? 7 : 3;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)(n - 1), x = 6.0f + L * t, sag = 1.4f * sinf(t * PG_PI);
        kbox(c, KRF_WOOD, KRF_WOOD, x, 0, L / (float)n * 0.5f, 1.3f, y - sag, y - sag + 0.1f, 0, 0, 0.9f, 31);
    }
}

/* ---------------------------------------------------------------- Cinder Rim */
static void kf_lavarock(KCtx *c)           /* black boulders with glowing seams */
{
    float s = SZ(c, 1.0f);
    int n = c->lod == 0 ? 3 : 2;
    for (int i = 0; i < n; i++) {
        float x = 3.0f + (float)i * 2.2f * s, z = ((float)i - 1.0f) * 2.4f * s, r = (1.6f + 1.2f * kr(c, i + 1)) * s;
        kprism_a(c, KR_ROCK, kp(c, x, -0.4f, z), kp(c, x, r * 1.1f, z), r, r * 0.45f, 6, 0.7f, 1);
        if (c->lod < 2) glow(c, KR_LAVA, kp(c, x, r * 0.55f, z + r * 0.3f), kp(c, x + r * 0.2f, r * 0.62f, z + r * 0.34f), r * 0.55f, r * 0.2f, 4);
    }
}
static void kf_steam(KCtx *c)              /* a steam vent: a cracked mound and a column of soft puffs */
{
    kprism_a(c, KR_ROCK, kp(c, 4.0f, -0.4f, 0), kp(c, 4.0f, 1.0f, 0), 1.7f, 0.9f, 6, 0.7f, 1);
    float h = SZ(c, 9.0f);
    if (c->lod == 2) { kcards(c, KRF_MIST, 4.0f, 0, 2.0f, 5.0f, h * 0.7f, kr(c, 1) * 3.0f, 1.1f, 2); return; }
    for (int i = 0; i < 3; i++) kcards(c, KRF_MIST, 4.0f + 0.5f * (float)i, 0, 1.2f + (float)i * h * 0.28f, 3.5f + 1.6f * (float)i, 4.0f + 1.6f * (float)i, kr(c, 2 + i) * 3.0f, 1.15f, 2);
}
static void kf_visitor(KCtx *c)            /* visitor centre: a long low block, a sloped glass roof lit red, an entrance canopy */
{
    float hx = 7.0f, hz = 15.0f, x0 = 8.0f;
    kwall(c, KRF_WIN, x0, hz, x0, -hz, 0, 4.0f, hz * 0.4f, 4.0f, 1.0f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0 + 2 * hx, hz, 0, 4.0f, 8.0f, 4.0f, 0.7f, 0);
    kwall(c, KRF_LOGWALL, x0, hz, x0 + 2 * hx, hz, 0, 4.0f, 8.0f, 4.0f, 0.84f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0, -hz, 0, 4.0f, 8.0f, 4.0f, 0.78f, 0);
    kroof_hip(c, KR_GLASS, x0 + hx, 0, hx + 0.6f, hz + 0.6f, 4.0f, 3.0f, 0.9f, 1.15f);
    bx(c, KR_STEEL, KR_STEEL, x0 - 2.2f, 0, 2.2f, 5.0f, 3.6f, 3.9f, 0.9f);
    if (c->lod == 0) for (int k = -1; k <= 1; k += 2) kprismv(c, KR_STEEL, x0 - 4.0f, (float)k * 4.6f, 0, 3.6f, 0.16f, 0.16f, 4, 0.9f, 0);
}
static void kf_observatory(KCtx *c)        /* a drum and a dome (a stack of rings) on a small hill */
{
    float s = SZ(c, 1.0f), x = 9.0f;
    kprismv(c, KR_CONC, x, 0, -1.0f, 6.0f * s, 5.5f * s, 5.2f * s, c->lod == 0 ? 10 : 6, 0.95f, 0);
    kprism_a(c, KR_STEEL, kp(c, x, 6.0f * s, 0), kp(c, x, 6.8f * s, 0), 5.6f * s, 5.6f * s, c->lod == 0 ? 10 : 6, 0.85f, 0);
    int rings = c->lod == 0 ? 4 : 2;
    for (int i = 0; i < rings; i++) {
        float t0 = (float)i / (float)rings, t1 = (float)(i + 1) / (float)rings, r0 = 5.4f * s * cosf(t0 * 1.45f), r1 = 5.4f * s * cosf(t1 * 1.45f);
        kprism_a(c, KR_ROOF_METAL, kp(c, x, 6.8f * s + 4.6f * s * sinf(t0 * 1.45f), 0), kp(c, x, 6.8f * s + 4.6f * s * sinf(t1 * 1.45f), 0), r0, r1, c->lod == 0 ? 10 : 6, 0.95f, i == rings - 1);
    }
    if (c->lod == 0) bx(c, KR_GLASS, KR_GLASS, x - 2.0f * s, 0, 0.5f, 1.4f * s, 6.8f * s, 11.2f * s, 0.7f);   /* the slit */
}
static void kf_staypylon(KCtx *c)          /* cable-stayed pylon beside the deck: a tall mast and a fan of stays toward the road */
{
    float h = SZ(c, 38.0f), x = 5.0f;
    for (int k = 0; k < 2; k++) kprism_a(c, KR_CONC, kp(c, x + (float)k * 0.1f, -1.0f, (float)(k * 2 - 1) * 1.6f), kp(c, x - 0.3f, h, (float)(k * 2 - 1) * 0.5f), 1.0f, 0.6f, 5, 0.9f, 1);
    if (c->lod == 2) return;
    for (int i = 1; i <= 5; i++) for (int sg = -1; sg <= 1; sg += 2) {
        float z = (float)sg * (float)i * 11.0f, y0 = h * (0.97f - 0.03f * (float)i);
        rod(c, KR_STEEL, kp(c, x - 0.3f, y0, 0), kp(c, -2.0f, 0.4f, z), 0.07f, 3);
    }
}
static void kf_snag(KCtx *c)               /* burnt dead tree: a black trunk and bare branches */
{
    float h = SZ(c, 1.0f) * (5.0f + 3.0f * kr(c, 1));
    kprism_a(c, KR_BARK, kp(c, 0, -0.3f, 0), kp(c, (kr(c, 2) - 0.5f), h, 0), 0.3f, 0.07f, 5, 0.45f, 0);
    if (c->lod == 2) return;
    for (int i = 0; i < 3; i++) {
        float y = h * (0.45f + 0.17f * (float)i), a = 2.2f * (float)i + kr(c, 3) * 4.0f;
        rod(c, KR_BARK, kp(c, 0, y, 0), kp(c, cosf(a) * 1.7f, y + 1.3f, sinf(a) * 1.7f), 0.07f, 3);
    }
}
static void kf_ashcloud(KCtx *c)           /* low drifting ash: soft dark cards at head height beside and over the road */
{
    for (int i = 0; i < 3; i++)
        kcards(c, KRF_BEAM, 4.0f + 6.0f * kr(c, i + 1), (kr(c, i + 4) - 0.5f) * 14.0f, 2.0f + 3.0f * kr(c, i + 7), 9.0f + 4.0f * kr(c, i + 9), 5.0f + 2.5f * kr(c, i + 11), kr(c, i + 13) * 3.0f, 0.9f, 2);
}

/* ---------------------------------------------------------------- Fjord Shelf village */
static void kf_church(KCtx *c)             /* stone nave, a front tower and a tall spire: the landmark of the village */
{
    float s = SZ(c, 1.0f), hx = 4.5f * s, hz = 7.5f * s, x0 = 7.0f, wh = 5.0f * s;
    kwall(c, KRF_WIN, x0, hz, x0, -hz, 0, wh, hz * 0.5f, wh, 1.0f, 0);
    kwall(c, KRF_WIN, x0 + 2 * hx, -hz, x0 + 2 * hx, hz, 0, wh, 8.0f, wh, 0.72f, 0);
    kwall(c, KRF_WIN, x0, hz, x0 + 2 * hx, hz, 0, wh, 8.0f, wh, 0.88f, 0);
    kwall(c, KRF_WIN, x0 + 2 * hx, -hz, x0, -hz, 0, wh, 8.0f, wh, 0.8f, 0);
    kroof_gable(c, KRF_ROOF, KRF_WIN, x0 + hx, 0, hx + 0.8f, hz + 0.8f, wh, 3.2f * s, 1.0f);
    kbox(c, KRF_WIN, KRF_WIN, x0 + hx, hz + 2.0f * s, 2.3f * s, 2.3f * s, 0, 11.0f * s, 8, 5, 0.95f, 31);
    kprism_a(c, KRF_ROOF, kp(c, x0 + hx, 11.0f * s, hz + 2.0f * s), kp(c, x0 + hx, 20.0f * s, hz + 2.0f * s), 3.2f * s, 0.06f, 4, 1.0f, 0);
}
static void kf_fishrack(KCtx *c)           /* three A-frames, two long poles and rows of fish hung out to dry */
{
    for (int k = 0; k < 3; k++) {
        float z = -6.0f + 6.0f * (float)k;
        rod(c, KRF_WOOD, kp(c, 3.2f, 0, z), kp(c, 4.2f, 3.4f, z), 0.1f, 4);
        rod(c, KRF_WOOD, kp(c, 5.2f, 0, z), kp(c, 4.2f, 3.4f, z), 0.1f, 4);
    }
    rod(c, KRF_WOOD, kp(c, 4.2f, 3.3f, -6.5f), kp(c, 4.2f, 3.3f, 6.5f), 0.08f, 4);
    if (c->lod < 2)
        for (int j = 0; j < 8; j++) kbox(c, KRF_ROOF, KRF_ROOF, 4.2f, -5.2f + 1.5f * (float)j, 0.06f, 0.3f, 1.9f, 3.2f, 0, 0, 0.95f, 31);
}

/* ---------------------------------------------------------------- the table */
static const KPropDef KT2[KPX_SPAN] = {
    [KPX_PLOUGH - KPX_FROST0] = { "f-plough", kf_plough, 8, 0 },
    [KPX_STILT - KPX_FROST0] = { "f-stilt", kf_stilt, 10, 0 },
    [KPX_TRUCK - KPX_FROST0] = { "f-truck", kf_truck, 8, 0 },
    [KPX_ROCKNET - KPX_FROST0] = { "f-rocknet", kf_rocknet, 24, 0 },
    [KPX_PORTAL_ARCH - KPX_FROST0] = { "f-portal-arch", kf_portal_arch, 14, 0 },
    [KPX_PORTAL_TIMBER - KPX_FROST0] = { "f-portal-timber", kf_portal_timber, 14, 0 },
    [KPX_ARCHROCK - KPX_FROST0] = { "f-archrock", kf_archrock, 36, 0 },
    [KPX_HOODOO - KPX_FROST0] = { "f-hoodoo", kf_hoodoo, 12, 0 },
    [KPX_SAGUARO - KPX_FROST0] = { "f-saguaro", kf_saguaro, 4, 0 },
    [KPX_SCRUB - KPX_FROST0] = { "f-scrub", kf_scrub, 3, 0 },
    [KPX_JUNIPER - KPX_FROST0] = { "f-juniper", kf_juniper, 5, 0 },
    [KPX_WESTFRONT - KPX_FROST0] = { "f-westfront", kf_westfront, 12, 0 },
    [KPX_HEADFRAME - KPX_FROST0] = { "f-headframe", kf_headframe, 16, 0 },
    [KPX_LIGHTSHAFT - KPX_FROST0] = { "f-lightshaft", kf_lightshaft, 12, 0 },
    [KPX_JTREE - KPX_FROST0] = { "f-jtree", kf_jtree, 9, 0 },
    [KPX_FERN - KPX_FROST0] = { "f-fern", kf_fern, 5, 0 },
    [KPX_CABIN - KPX_FROST0] = { "f-cabin", kf_cabin, 10, 0 },
    [KPX_LOGS - KPX_FROST0] = { "f-logs", kf_logs, 6, 0 },
    [KPX_STATION - KPX_FROST0] = { "f-station", kf_station, 14, 0 },
    [KPX_TIMBERRAIL - KPX_FROST0] = { "f-timberrail", kf_timberrail, 4, 0 },
    [KPX_ROPEBRIDGE - KPX_FROST0] = { "f-ropebridge", kf_ropebridge, 24, 0 },
    [KPX_LAVAROCK - KPX_FROST0] = { "f-lavarock", kf_lavarock, 6, 0 },
    [KPX_STEAM - KPX_FROST0] = { "f-steam", kf_steam, 8, 0 },
    [KPX_VISITOR - KPX_FROST0] = { "f-visitor", kf_visitor, 20, 0 },
    [KPX_OBSERVATORY - KPX_FROST0] = { "f-observatory", kf_observatory, 10, 0 },
    [KPX_STAYPYLON - KPX_FROST0] = { "f-staypylon", kf_staypylon, 20, 0 },
    [KPX_SNAG - KPX_FROST0] = { "f-snag", kf_snag, 3, 0 },
    [KPX_ASHCLOUD - KPX_FROST0] = { "f-ashcloud", kf_ashcloud, 10, 0 },
    [KPX_CHURCH - KPX_FROST0] = { "f-church", kf_church, 14, 0 },
    [KPX_FISHRACK - KPX_FROST0] = { "f-fishrack", kf_fishrack, 8, 0 },
    [KPX_FALLEN - KPX_FROST0] = { "f-fallen", kf_fallen, 8, 0 },
    [KPX_BUSH - KPX_FROST0] = { "f-bush", kf_bush, 3, 0 },
    [KPX_STREAM - KPX_FROST0] = { "f-stream", kf_stream, 32, 0 },
};

const KPropDef *kitx_frost2(int id)
{
    int k = id - KPX_FROST0;
    if (k < 0 || k >= KPX_SPAN || !KT2[k].build) return NULL;
    return &KT2[k];
}

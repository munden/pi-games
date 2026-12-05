/* world_kit_props.c - the structure and street-furniture builders of the kit, and the prop table.
 *
 * Local frame of every builder: x away from the road (the road face of a building is at x = 0), y up, z along the route.  p0 is the
 * size parameter chosen by the rule (floors, height, scale).  LOD: 0 < 70 m, 1 < 200 m, 2 beyond; tiny details go first.
 * Triangle costs (one instance, measured by BR_KITCOST=1) are in the README table. */
#include "world_kit.h"

void kn_palm(KCtx *c); void kn_broad(KCtx *c); void kn_pine(KCtx *c); void kn_cypress(KCtx *c); void kn_bush(KCtx *c);
void kn_rock(KCtx *c); void kn_rockface(KCtx *c); void kn_reeds(KCtx *c); void kn_boat(KCtx *c); void kn_pier(KCtx *c); void kn_buoy(KCtx *c);
void kn_umbrellas(KCtx *c);

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/* ---------------------------------------------------------------- generic building */
enum { ROOF_FLAT, ROOF_HIP, ROOF_GABLE };
/* rooftop clutter on a flat roof at height H: stair head, a water tank on legs, aerial, boxes (nearer LODs only) */
static void roof_clutter(KCtx *c, float hd, float hw, float H)
{
    if (c->lod > 1) return;
    float k = kr(c, 21);
    kbox(c, KR_CONC, KR_ROOF_FLAT, hd * 0.55f, hw * (kr(c, 22) - 0.5f), 1.4f, 1.8f, H, H + 2.5f, 3, 3, 0.9f, 1 | 2 | 4 | 8 | 16);      /* stair head */
    if (c->lod == 1) return;
    if (k < 0.6f) {                                                  /* a water tank on four legs */
        float tz = hw * (0.35f + 0.3f * kr(c, 23)) * (k < 0.3f ? 1.0f : -1.0f);
        for (int i = 0; i < 4; i++) kprismv(c, KR_STEEL, hd * 0.2f + ((i & 1) ? 0.9f : -0.9f), tz + ((i & 2) ? 0.9f : -0.9f), H, H + 1.3f, 0.07f, 0.07f, 3, 0.9f, 0);
        kprismv(c, KR_BARK, hd * 0.2f, tz, H + 1.3f, H + 3.4f, 1.3f, 1.3f, 7, 0.95f, 1);
    } else {                                                         /* a cluster of vents and an aerial */
        for (int i = 0; i < 3; i++) kbox(c, KR_STEEL, KR_STEEL, -hd * 0.3f + (float)i * 1.4f, hw * (0.2f + 0.2f * (float)i) - hw * 0.3f, 0.5f, 0.6f, H, H + 0.9f, 2, 2, 0.9f, 1 | 4 | 8 | 16);
        kprismv(c, KR_POLE, hd * 0.2f, -hw * 0.5f, H, H + 6.0f, 0.07f, 0.04f, 3, 1.0f, 0);
    }
}
/* balconies on one floor: slab and rail, projecting towards the road */
static void balconies(KCtx *c, float hw, float y0, int n)
{
    for (int i = 0; i < n; i++) {
        float z = hw - (hw * 2.0f / (float)n) * ((float)i + 0.5f);
        kbox(c, KR_CONC, KR_CONC, -0.85f, z, 0.9f, 1.5f, y0, y0 + 0.22f, 3, 3, 0.95f, 1 | 4 | 8 | 16);
        if (c->lod == 0) {
            kwall(c, KR_STEEL, -1.75f, z + 1.5f, -1.75f, z - 1.5f, y0 + 0.22f, y0 + 1.05f, 0, 0, 0.9f, 1);
            kwall(c, KR_STEEL, -1.75f, z + 1.5f, 0.0f, z + 1.5f, y0 + 0.22f, y0 + 1.05f, 0, 0, 0.85f, 1);
            kwall(c, KR_STEEL, -1.75f, z - 1.5f, 0.0f, z - 1.5f, y0 + 0.22f, y0 + 1.05f, 0, 0, 0.85f, 1);
        }
    }
}
static void building(KCtx *c, float w, float dpt, int floors, int fac, int roof, int shop)
{
    float H = (float)floors * 3.0f, hw = w * 0.5f, hd = dpt * 0.5f, g = 0.0f;
    int lod = c->lod;
    /* a varied building line: some fronts stand back, so the street has depth and the corners have shadows */
    float xo = (c->var & 3) == 1 ? 1.8f : (c->var & 3) == 2 ? 0.9f : 0.0f;
    PG_V3 o0 = c->o;
    if (xo > 0.0f) c->o = pg_v3_add(c->o, pg_v3_scale(c->U, xo));
    float mul = 0.86f + 0.2f * kr(c, 5);
    kskirt(c, hd, 0, hd, hw, 0.3f);
    float y0 = 0.0f;
    if (shop) {                                                   /* a shop front on the road face, awnings and signs in front */
        int nb = (int)(w / 7.0f);
        if (nb < 1) nb = 1;
        float bw = w / (float)nb;
        for (int b = 0; b < nb; b++) {
            float z0 = hw - (float)b * bw, z1 = z0 - bw;
            kwall(c, KR_SHOP0 + ((c->var + b) & 1), 0, z0, 0, z1, 0, 3.5f, 0, 0, 1.0f, 0);
            if (lod <= 1) {
                int ar = KR_AWN0 + ((c->var + b * 3) & 3);
                PG_V3 a = kp(c, 0, 3.1f, z0 - 0.15f), bb = kp(c, 0, 3.1f, z1 + 0.15f), cc = kp(c, -1.7f, 2.45f, z1 + 0.15f), d = kp(c, -1.7f, 2.45f, z0 - 0.15f);
                kquad(c, ar, a, bb, cc, d, 1.05f, pg_v3(0, 1, 0), 1);
                /* the fascia sign above the shop window, and for some bays a blade sign on a bracket */
                kwall(c, KR_SIGN0 + ((c->var + b * 5) & 3), -0.08f, z0 - 0.3f, -0.08f, z1 + 0.3f, 3.3f, 4.2f, 0, 0, 1.1f, 0);
                if (kr(c, 30 + b) < 0.55f) {
                    float bz = (kr(c, 40 + b) < 0.5f) ? z0 - 0.2f : z1 + 0.2f;
                    kquad(c, KR_NEON0 + ((c->var + b) & 3), kp(c, -0.1f, 4.4f, bz), kp(c, -1.15f, 4.4f, bz), kp(c, -1.15f, 5.6f, bz), kp(c, -0.1f, 5.6f, bz), 1.15f, pg_v3(0, 0, 1), 1);
                }
            }
        }
        y0 = 3.5f; g = 3.5f;
        if (floors > 1) kwall(c, fac, 0, hw, 0, -hw, y0, H, 14, 12, mul, 0);
    } else kwall(c, fac, 0, hw, 0, -hw, 0, H, 14, 12, mul, 0);
    (void)g;
    if (lod <= 1) {                                               /* the side walls: windows above the shop level, so no blank flank faces the street */
        float ys = shop ? 3.5f : 0.0f;
        if (shop) {
            kwall(c, KR_WALL, 0, -hw, dpt, -hw, 0, ys, 14, 12, 0.8f, 0);
            kwall(c, KR_WALL, dpt, hw, 0, hw, 0, ys, 14, 12, 0.85f, 0);
        }
        if (!shop || floors > 1) {
            kwall(c, fac, 0, -hw, dpt, -hw, ys, H, 14, 12, 0.84f * mul, 0);
            kwall(c, fac, dpt, hw, 0, hw, ys, H, 14, 12, 0.88f * mul, 0);
        }
    }
    if (lod == 0) kwall(c, KR_WALL, dpt, -hw, dpt, hw, 0, H, 14, 12, 0.78f, 0);
    if (lod <= 1) {                                               /* plinth and cornice: the building has a top and a bottom */
        kbox(c, KR_CONC, KR_CONC, -0.12f, 0, 0.14f, hw + 0.1f, 0, 0.7f, 4, 4, 0.8f, 1 | 4 | 8 | 16);
        kbox(c, KR_CONC, KR_CONC, -0.35f, 0, 0.45f, hw + 0.2f, H - 0.45f, H + 0.15f, 4, 4, 0.95f, 1 | 4 | 8 | 16);
    }
    if (lod == 0 && floors >= 2) {                                /* balconies above the street */
        int nbal = 1 + (int)(w / 12.0f);
        if (!shop && (c->var & 1)) balconies(c, hw, 3.2f, nbal);
        if (floors >= 3 && ((c->var >> 1) & 1)) balconies(c, hw, 6.2f, nbal);
        if (shop && floors >= 3 && (c->var & 2)) balconies(c, hw, 6.5f, nbal);
    }
    switch (roof) {
    case ROOF_HIP:
        kroof_hip(c, KR_ROOF_TILE, hd, 0, hd + 0.5f, hw + 0.5f, H, 3.2f, 0.6f, 1.0f);
        if (lod <= 1) kbox(c, KR_BRICK, KR_CONC, hd * 0.7f, hw * (kr(c, 25) - 0.5f), 0.55f, 0.55f, H + 0.5f, H + 3.4f, 1.2f, 2.0f, 0.9f, 1 | 2 | 4 | 8 | 16);   /* chimney */
        break;
    case ROOF_GABLE: kroof_gable(c, KR_ROOF_TILE, KR_WALL, hd, 0, hd + 0.4f, hw + 0.4f, H, 3.0f, 1.0f); break;
    default:
        kroof_flat(c, KR_ROOF_FLAT, hd, 0, hd, hw, H, 1.0f);
        if (lod == 0) {                                           /* parapet */
            kbox(c, KR_CONC, -1, hd, hw - 0.15f, hd + 0.15f, 0.15f, H, H + 0.8f, 4, 4, 0.95f, 1 | 2 | 4 | 8);
            kbox(c, KR_CONC, -1, hd, -hw + 0.15f, hd + 0.15f, 0.15f, H, H + 0.8f, 4, 4, 0.95f, 1 | 2 | 4 | 8);
            kbox(c, KR_CONC, -1, 0.15f, 0, 0.15f, hw, H, H + 0.8f, 4, 4, 0.98f, 1 | 4 | 8);
        }
        roof_clutter(c, hd, hw, H);
        break;
    }
    c->o = o0;
    (void)y0;
}

static void b_terrace(KCtx *c)
{
    int fl = (int)(c->p0 + 0.5f);
    float w = 14.0f + 7.0f * (float)(c->var % 3);
    building(c, w, 12.0f, fl < 2 ? 2 : fl, KR_FAC0 + ((c->var & 1) ? 1 : 0), (c->var & 4) ? ROOF_GABLE : ROOF_HIP, 0);
    if (c->lod == 0)                                              /* chimney stacks */
        for (int i = 0; i < 2; i++) kbox(c, KR_BRICK, KR_CONC, 6.0f, -w * 0.25f + (float)i * w * 0.5f, 0.5f, 0.5f, (float)fl * 3.0f + 2.0f, (float)fl * 3.0f + 4.6f, 1.2f, 2.0f, 0.9f, 1 | 2 | 4 | 8 | 16);
}
static void b_shoprow(KCtx *c)
{
    int fl = (int)(c->p0 + 0.5f);
    building(c, 7.0f * (float)(2 + c->var % 3), 13.0f, fl < 2 ? 2 : fl, KR_FAC0 + (c->var % 4 == 3 ? 3 : c->var & 1), (c->var & 4) ? ROOF_FLAT : ROOF_HIP, 1);
}
static void b_tower(KCtx *c)
{
    int fl = (int)(c->p0 + 0.5f);
    if (fl < 6) fl = 6;
    float H = (float)fl * 3.0f;
    int lod = c->lod;
    float w = 22.0f, hw = w * 0.5f;
    kskirt(c, hw, 0, hw, hw, 0.3f);
    int lower = fl - 4;
    float Hl = (float)lower * 3.0f;
    kbox(c, KR_FAC2, KR_ROOF_FLAT, hw, 0, hw, hw, 0, Hl, 14, 12, 1.0f, lod == 2 ? (1 | 4 | 16) : (1 | 2 | 4 | 8 | 16));
    float w2 = 15.0f, hw2 = w2 * 0.5f;                            /* setback crown */
    kbox(c, KR_FAC2, KR_ROOF_FLAT, hw, 0, hw2, hw2, Hl, H, 14, 12, 0.96f, lod == 2 ? (1 | 4 | 16) : (1 | 2 | 4 | 8 | 16));
    if (lod <= 1) {
        kbox(c, KR_STEEL, KR_STEEL, hw, 0, 2.2f, 2.2f, H, H + 3.0f, 4, 4, 0.9f, 1 | 2 | 4 | 8 | 16);
        kprismv(c, KR_POLE, hw, 0, H + 3.0f, H + 11.0f, 0.18f, 0.08f, 4, 1.0f, 0);
    }
    if (lod == 0) kbox(c, KR_CONC, -1, 6.0f, 0, 6.0f, hw + 0.6f, 0, 1.2f, 4, 4, 1.0f, 1 | 4 | 8 | 16);   /* podium step */
}
static void b_hotel(KCtx *c)
{
    int fl = (int)(c->p0 + 0.5f);
    if (fl < 4) fl = 4;
    float w = 38.0f, dpt = 18.0f, hw = w * 0.5f, H = (float)fl * 3.0f;
    int lod = c->lod;
    kskirt(c, dpt * 0.5f, 0, dpt * 0.5f, hw, 0.3f);
    kwall(c, KR_FAC3, 0, hw, 0, -hw, 4.0f, H, 14, 12, 1.0f, 0);
    kwall(c, KR_SHOP1, 0, 8, 0, -8, 0, 4.0f, 0, 0, 1.0f, 0);      /* the lobby: a lit glass front */
    kwall(c, KR_SHOP0, 0, hw, 0, 8, 0, 4.0f, 0, 0, 0.9f, 0);
    kwall(c, KR_SHOP0, 0, -8, 0, -hw, 0, 4.0f, 0, 0, 0.9f, 0);
    if (lod <= 1) {
        kwall(c, KR_FAC3, 0, -hw, dpt, -hw, 0, H, 14, 12, 0.84f, 0);
        kwall(c, KR_FAC3, dpt, hw, 0, hw, 0, H, 14, 12, 0.88f, 0);
    }
    kroof_flat(c, KR_ROOF_FLAT, dpt * 0.5f, 0, dpt * 0.5f, hw, H, 1.0f);
    /* porte-cochere: a flat canopy on four columns over the drive, reaching 9 m towards the road */
    float cy = 4.6f;
    kbox(c, KR_CONC, KR_ROOF_FLAT, -4.5f, 0, 4.5f, 8.5f, cy, cy + 0.7f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
    if (lod <= 1) {
        kwall(c, KR_AWN0, -9.0f, 8.5f, -9.0f, -8.5f, cy - 0.5f, cy, 0, 0, 1.0f, 0);
        for (int i = 0; i < 4; i++) kprismv(c, KR_CONC, -8.2f, -7.5f + (float)i * 5.0f, 0, cy, 0.35f, 0.35f, 6, 0.95f, 0);
    }
    if (lod == 0) {
        kbox(c, KR_STEEL, KR_STEEL, 0.5f, 0, 0.5f, 3.0f, 3.8f, 4.1f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
        for (int i = 0; i < 5; i++) kwall(c, KR_FLAG, -1.0f, 6.0f - (float)i * 3.0f, -1.0f, 6.0f - (float)i * 3.0f - 1.6f, H - 1.5f, H + 0.2f, 0, 0, 1.0f, 1);
    }
}
static void b_warehouse(KCtx *c)
{
    float w = 36.0f + 14.0f * kr(c, 1), dpt = 26.0f, hw = w * 0.5f, H = c->p0 > 4.0f ? c->p0 : 8.0f;
    int lod = c->lod;
    kskirt(c, dpt * 0.5f, 0, dpt * 0.5f, hw, 0.3f);
    kwall(c, KR_CONC, 0, hw, 0, -hw, 0, H, 4, 4, 1.0f, 0);
    if (lod <= 1) { kwall(c, KR_CONC, 0, -hw, dpt, -hw, 0, H, 4, 4, 0.84f, 0); kwall(c, KR_CONC, dpt, hw, 0, hw, 0, H, 4, 4, 0.88f, 0); }
    kroof_gable(c, KR_ROOF_METAL, KR_CONC, dpt * 0.5f, 0, dpt * 0.5f + 0.4f, hw + 0.4f, H, 3.0f, 1.0f);
    if (lod <= 1) for (int i = 0; i < 3; i++) {                  /* roller doors */
        float z = -hw + (float)(i + 1) * w / 4.0f;
        kwall(c, KR_HAZARD, -0.05f, z + 2.5f, -0.05f, z - 2.5f, 0, 4.2f, 0, 0, 0.9f, 0);
    }
}
static void b_house(KCtx *c)
{
    int fl = (int)(c->p0 + 0.5f);
    building(c, 9.0f, 8.0f, fl < 1 ? 1 : fl, KR_FAC0 + (c->var & 1), ROOF_GABLE, 0);
}
static void b_villa(KCtx *c)
{
    int lod = c->lod;
    float w = 14.0f, dpt = 10.0f, hw = w * 0.5f;
    float H = 6.2f;
    kskirt(c, dpt * 0.5f, 0, dpt * 0.5f, hw, 0.3f);
    kwall(c, KR_FAC0 + (c->var & 1), 0, hw, 0, -hw, 0, H, 14, 12, 1.0f, 0);
    if (lod <= 1) { kwall(c, KR_FAC0, 0, -hw, dpt, -hw, 0, H, 14, 12, 0.84f, 0); kwall(c, KR_FAC0, dpt, hw, 0, hw, 0, H, 14, 12, 0.88f, 0); }
    kroof_hip(c, KR_ROOF_TILE, dpt * 0.5f, 0, dpt * 0.5f + 0.6f, hw + 0.6f, H, 2.6f, 0.55f, 1.0f);
    if (lod == 0) {                                              /* terrace with awning-striped pergola */
        kbox(c, KR_CONC, KR_CONC, -2.5f, 0, 2.5f, 5.0f, 0, 0.35f, 4, 4, 1.0f, 1 | 4 | 8 | 16);
        for (int k = 0; k < 4; k++) kprismv(c, KR_POLE, -4.6f, -4.5f + (float)k * 3.0f, 0, 3.0f, 0.1f, 0.1f, 4, 1.0f, 0);
        kquad(c, KR_AWN0 + (c->var & 3), kp(c, -4.8f, 3.1f, 5.0f), kp(c, -4.8f, 3.1f, -5.0f), kp(c, 0, 3.4f, -5.0f), kp(c, 0, 3.4f, 5.0f), 1.0f, pg_v3(0, 1, 0), 1);
    }
}
static void b_lighthouse(KCtx *c)
{
    float H = c->p0 > 8.0f ? c->p0 : 30.0f, r = H * 0.14f, sc = c->scale > 0.1f ? c->scale : 1.0f;
    H *= sc; r *= sc;
    int n = c->lod == 2 ? 6 : 10;
    kbox(c, KR_ROCK, KR_ROCK, 0, 0, r * 1.9f, r * 1.9f, -2.0f, 1.6f * sc, 6, 6, 0.9f, 1 | 2 | 4 | 8 | 16);
    int bands = 4;
    for (int b = 0; b < bands; b++) {
        float y0 = H * 0.9f * (float)b / (float)bands, y1 = H * 0.9f * (float)(b + 1) / (float)bands;
        float r0 = lerpf(r, r * 0.62f, y0 / (H * 0.9f)), r1 = lerpf(r, r * 0.62f, y1 / (H * 0.9f));
        kprismv(c, (b & 1) ? KR_BRICK : KR_WALL, 0, 0, y0 + 1.5f * sc, y1 + 1.5f * sc, r0, r1, n, 1.0f, 0);
    }
    float yg = H * 0.9f + 1.5f * sc;
    kprismv(c, KR_CONC, 0, 0, yg, yg + 0.5f * sc, r * 0.95f, r * 0.95f, n, 1.0f, 1);                    /* gallery */
    kprismv(c, KR_GLASS, 0, 0, yg + 0.5f * sc, yg + 0.5f * sc + H * 0.1f, r * 0.45f, r * 0.45f, n, 1.2f, 0);   /* lamp room */
    kprismv(c, KR_ROOF_METAL, 0, 0, yg + 0.5f * sc + H * 0.1f, yg + 0.5f * sc + H * 0.17f, r * 0.55f, 0.05f, n, 1.0f, 0);
}
static void b_containers(KCtx *c)
{
    int lod = c->lod;
    int cols = 2 + (int)(kr(c, 3) * 2.0f), hmax = 2 + (int)(kr(c, 4) * 2.0f);
    for (int i = 0; i < cols; i++)
        for (int j = 0; j < 2; j++) {
            int h = 1 + (int)(kr(c, 10 + i * 2 + j) * (float)hmax);
            for (int k = 0; k < h; k++) {
                int role = KR_CONT0 + (i * 3 + j + k + c->var) % 3;
                float z = (float)i * 2.7f - (float)cols * 1.35f, x = 3.2f + (float)j * 6.2f;
                kbox(c, role, role, x, z, 3.0f, 1.3f, (float)k * 2.6f, (float)(k + 1) * 2.6f, 6.0f, 2.6f, 1.0f, lod == 2 ? (1 | 16) : (1 | 2 | 4 | 8 | 16));
            }
        }
}
static void b_crane(KCtx *c)
{
    float H = c->p0 > 10 ? c->p0 : 26.0f;
    for (int sx = 0; sx < 2; sx++) for (int sz = 0; sz < 2; sz++) {
        PG_V3 a = kp(c, 4.0f + (float)sx * 12.0f, 0, -6.0f + (float)sz * 12.0f), b = kp(c, 6.0f + (float)sx * 8.0f, H, -4.0f + (float)sz * 8.0f);
        kprism_a(c, KR_STEEL, a, b, 0.45f, 0.35f, 4, 1.0f, 0);
    }
    kbox(c, KR_STEEL, KR_STEEL, 10.0f, 0, 5.0f, 5.5f, H, H + 1.6f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
    kbox(c, KR_HAZARD, KR_HAZARD, -6.0f, 0, 22.0f, 1.3f, H + 1.6f, H + 3.0f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);  /* the jib out over the water */
    if (c->lod == 0) kprism_a(c, KR_POLE, kp(c, -26.0f, H + 1.6f, 0), kp(c, -26.0f, H - 8.0f, 0), 0.06f, 0.06f, 3, 1.0f, 0);
}
static void b_parkdeck(KCtx *c)
{
    float w = 34.0f, dpt = 20.0f, hw = w * 0.5f;
    int lv = 4;
    kskirt(c, dpt * 0.5f, 0, dpt * 0.5f, hw, 0.3f);
    for (int i = 0; i < lv; i++) {
        float y = (float)i * 3.0f;
        kwall(c, KR_CONC, 0, hw, 0, -hw, y + 2.0f, y + 3.0f, 4, 1, 1.0f, 0);                 /* slab edge */
        kwall(c, KR_GLASS, -0.1f, hw - 1.0f, -0.1f, -hw + 1.0f, y + 0.2f, y + 2.0f, 0, 0, 0.8f, 0);   /* the open dark deck */
        if (c->lod == 0) for (int k = 0; k < 6; k++) kprismv(c, KR_CONC, 0.4f, -hw + 1.5f + (float)k * (w - 3.0f) / 5.0f, y, y + 2.0f, 0.4f, 0.4f, 4, 0.95f, 0);
    }
    kwall(c, KR_CONC, 0, -hw, dpt, -hw, 0, 12.0f, 4, 4, 0.84f, 0); kwall(c, KR_CONC, dpt, hw, 0, hw, 0, 12.0f, 4, 4, 0.88f, 0);
    kroof_flat(c, KR_ROOF_FLAT, dpt * 0.5f, 0, dpt * 0.5f, hw, 12.0f, 1.0f);
}
static void b_silo(KCtx *c)
{
    float H = c->p0 > 6 ? c->p0 : 22.0f;
    for (int i = 0; i < 3; i++) {
        float z = (float)(i - 1) * 7.0f;
        kprismv(c, KR_CONC, 5.0f, z, 0, H, 3.4f, 3.4f, c->lod == 2 ? 6 : 10, 1.0f, 0);
        kprismv(c, KR_ROOF_METAL, 5.0f, z, H, H + 2.0f, 3.5f, 0.3f, c->lod == 2 ? 6 : 10, 1.0f, 0);
    }
    kbox(c, KR_STEEL, KR_STEEL, 5.0f, 0, 1.0f, 11.0f, H + 2.0f, H + 3.0f, 4, 4, 0.95f, 1 | 2 | 4 | 8 | 16);
}
static void b_chimney(KCtx *c)
{
    float H = c->p0 > 10 ? c->p0 : 40.0f;
    kprismv(c, KR_BRICK, 6.0f, 0, 0, H, 2.6f, 1.6f, c->lod == 2 ? 6 : 10, 1.0f, 0);
    kprismv(c, KR_HAZARD, 6.0f, 0, H - 4.0f, H - 1.0f, 1.75f, 1.65f, c->lod == 2 ? 6 : 10, 1.0f, 0);
}
static void b_pylon(KCtx *c)
{
    float H = c->p0 > 10 ? c->p0 : 32.0f;
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) {
        PG_V3 a = kp(c, 2.5f + (float)i * 5.0f, 0, -2.5f + (float)j * 5.0f), b = kp(c, 4.2f + (float)i * 1.6f, H * 0.82f, -0.8f + (float)j * 1.6f);
        kprism_a(c, KR_STEEL, a, b, 0.3f, 0.15f, 3, 1.0f, 0);
    }
    kbox(c, KR_STEEL, KR_STEEL, 5.0f, 0, 1.0f, 9.0f, H * 0.82f, H * 0.82f + 0.5f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
    kbox(c, KR_STEEL, KR_STEEL, 5.0f, 0, 1.0f, 6.0f, H * 0.62f, H * 0.62f + 0.4f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
}
static void b_watertower(KCtx *c)
{
    float H = c->p0 > 8 ? c->p0 : 22.0f;
    for (int i = 0; i < 4; i++) {
        float a = PG_PI * 0.5f * (float)i + 0.78f;
        kprism_a(c, KR_STEEL, kp(c, 5.0f + cosf(a) * 3.2f, 0, sinf(a) * 3.2f), kp(c, 5.0f + cosf(a) * 2.2f, H, sinf(a) * 2.2f), 0.3f, 0.25f, 3, 1.0f, 0);
    }
    kprismv(c, KR_ROOF_METAL, 5.0f, 0, H, H + 6.0f, 4.6f, 4.6f, c->lod == 2 ? 6 : 10, 1.0f, 1);
    kprismv(c, KR_ROOF_METAL, 5.0f, 0, H + 6.0f, H + 8.0f, 4.6f, 0.4f, c->lod == 2 ? 6 : 10, 1.0f, 0);
}

/* ---------------------------------------------------------------- street furniture */
static void st_lamp(KCtx *c, int style)
{
    float h = c->p0 > 4.0f ? c->p0 : 9.0f;
    int n = c->lod == 0 ? 5 : 3;
    kprismv(c, KR_POLE, 0, 0, 0, h, 0.14f, 0.08f, n, 1.0f, 0);
    float al = style == 2 ? 0.0f : 2.8f;
    PG_V3 top = kp(c, 0, h, 0), tip = kp(c, -al, h + (al > 0 ? 0.5f : 0.0f), 0);
    if (al > 0) kprism_a(c, KR_POLE, top, tip, 0.07f, 0.06f, 3, 1.0f, 0);
    if (style == 2) {                                              /* a glowing globe on top */
        kprismv(c, KR_FLAG, 0, 0, h, h + 0.9f, 0.45f, 0.45f, c->lod == 0 ? 6 : 4, 1.4f, 1);
        kprismv(c, KR_POLE, 0, 0, h + 0.9f, h + 1.2f, 0.4f, 0.12f, 4, 1.0f, 0);
    } else {
        PG_V3 f = pg_v3_sub(kp(c, 0, 0, 0.5f), kp(c, 0, 0, 0));
        PG_V3 a = pg_v3_sub(tip, pg_v3_scale(f, 0.5f)), b = pg_v3_add(tip, pg_v3_scale(f, 0.5f));
        PG_V3 sx = pg_v3_scale(pg_v3_sub(kp(c, 0.35f, 0, 0), kp(c, 0, 0, 0)), 1.0f);
        PG_V3 q[4] = { pg_v3_sub(a, sx), pg_v3_add(a, sx), pg_v3_add(b, sx), pg_v3_sub(b, sx) };
        for (int i = 0; i < 4; i++) q[i].y = tip.y - 0.12f;
        kquad(c, KR_POLE, q[0], q[1], q[2], q[3], 1.3f, pg_v3(0, -1, 0), 0);
        if (style == 1 && c->lod == 0) {
            PG_V3 top2 = kp(c, al, h + 0.5f, 0);
            kprism_a(c, KR_POLE, top, top2, 0.07f, 0.06f, 3, 1.0f, 0);
        }
    }
}
static void st_cobra(KCtx *c) { st_lamp(c, 0); }
static void st_double(KCtx *c) { st_lamp(c, 1); }
static void st_globe(KCtx *c) { c->p0 = c->p0 > 4 ? c->p0 : 5.0f; st_lamp(c, 2); }
void kit_lamp_style(KCtx *c, int style, float h) { c->p0 = h; st_lamp(c, style); }

static void st_trafficlight(KCtx *c)
{
    kprismv(c, KR_POLE, 0, 0, 0, 5.6f, 0.1f, 0.08f, 4, 1.0f, 0);
    kprism_a(c, KR_POLE, kp(c, 0, 5.4f, 0), kp(c, -2.6f, 5.4f, 0), 0.06f, 0.05f, 3, 1.0f, 0);
    kbox(c, KR_STEEL, KR_STEEL, -2.6f, 0, 0.18f, 0.18f, 4.4f, 5.4f, 0, 0, 0.8f, 1 | 2 | 4 | 8 | 16);
    kbox(c, KR_NEON0, KR_NEON0, 0.1f, 0, 0.18f, 0.18f, 3.4f, 4.4f, 0, 0, 1.0f, 1 | 4 | 8);
}
static void st_busstop(KCtx *c)
{
    kbox(c, KR_STEEL, KR_STEEL, 0.9f, 0, 0.05f, 1.9f, 0, 2.5f, 0, 0, 0.9f, 1 | 2);
    kquad(c, KR_GLASS, kp(c, 1.8f, 0.2f, 1.9f), kp(c, 1.8f, 0.2f, -1.9f), kp(c, 1.8f, 2.3f, -1.9f), kp(c, 1.8f, 2.3f, 1.9f), 0.8f, pg_v3_sub(kp(c, -1, 0, 0), kp(c, 0, 0, 0)), 1);
    kbox(c, KR_ROOF_METAL, KR_ROOF_METAL, 0.9f, 0, 1.2f, 2.1f, 2.5f, 2.7f, 0, 0, 1.0f, 1 | 2 | 4 | 8 | 16);
    if (c->lod == 0) kwall(c, KR_SIGN0 + (c->var & 3), 0.3f, 1.9f, 0.3f, 0.7f, 1.2f, 2.2f, 0, 0, 1.1f, 1);
}
static void st_tramstop(KCtx *c)
{
    kbox(c, KR_CONC, KR_CONC, 0.5f, 0, 0.5f, 7.0f, 0, 0.4f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);   /* platform */
    for (int i = 0; i < 3; i++) kprismv(c, KR_STEEL, 0.5f, -4.0f + (float)i * 4.0f, 0.4f, 3.2f, 0.09f, 0.09f, 4, 1.0f, 0);
    kbox(c, KR_ROOF_METAL, KR_ROOF_METAL, 0.5f, 0, 1.4f, 5.0f, 3.2f, 3.5f, 0, 0, 1.0f, 1 | 2 | 4 | 8 | 16);
    if (c->lod == 0) kwall(c, KR_NEON1, -0.9f, 4.8f, -0.9f, 1.4f, 3.45f, 4.0f, 0, 0, 1.2f, 1);
}
static void st_bollards(KCtx *c)
{
    int n = c->lod == 0 ? 4 : 2;
    for (int i = 0; i < n; i++) kprismv(c, KR_HAZARD, 0, (float)i * 2.2f - 3.0f, 0, 0.9f, 0.14f, 0.12f, 4, 1.0f, 1);
}
static void st_bench(KCtx *c)
{
    kbox(c, KR_PLANK, KR_PLANK, 0, 0, 0.25f, 0.9f, 0.42f, 0.5f, 0, 0, 1.0f, 1 | 4 | 8 | 16);
    kbox(c, KR_PLANK, KR_PLANK, 0.3f, 0, 0.04f, 0.9f, 0.5f, 0.95f, 0, 0, 0.95f, 1 | 2);
    kbox(c, KR_STEEL, KR_STEEL, 0, -0.75f, 0.2f, 0.04f, 0, 0.42f, 0, 0, 0.8f, 1 | 4 | 8);
    kbox(c, KR_STEEL, KR_STEEL, 0, 0.75f, 0.2f, 0.04f, 0, 0.42f, 0, 0, 0.8f, 1 | 4 | 8);
}
static void st_bin(KCtx *c) { kprismv(c, KR_STEEL, 0, 0, 0, 0.95f, 0.3f, 0.34f, c->lod == 0 ? 6 : 4, 0.9f, 1); }
static void st_kiosk(KCtx *c)
{
    kbox(c, KR_FAC3, KR_ROOF_FLAT, 1.5f, 0, 1.5f, 2.0f, 0, 2.6f, 4, 3, 1.0f, 1 | 2 | 4 | 8 | 16);
    kwall(c, KR_SHOP1, 0, 1.8f, 0, -1.8f, 0.6f, 2.3f, 0, 0, 1.0f, 0);
    kquad(c, KR_AWN0 + (c->var & 3), kp(c, 0, 2.5f, 2.0f), kp(c, 0, 2.5f, -2.0f), kp(c, -1.6f, 2.0f, -2.0f), kp(c, -1.6f, 2.0f, 2.0f), 1.0f, pg_v3(0, 1, 0), 1);
}
static void st_hoarding(KCtx *c)
{
    float w = 9.0f, h = 4.5f, y0 = c->p0 > 1.0f ? c->p0 : 2.5f;
    kprismv(c, KR_STEEL, 0.3f, -w * 0.4f, 0, y0 + h, 0.15f, 0.15f, 4, 0.9f, 0);
    kprismv(c, KR_STEEL, 0.3f, w * 0.4f, 0, y0 + h, 0.15f, 0.15f, 4, 0.9f, 0);
    kwall(c, KR_SIGN0 + (c->var & 3), 0, w * 0.5f, 0, -w * 0.5f, y0, y0 + h, 0, 0, 1.15f, 0);
    kbox(c, KR_STEEL, KR_STEEL, 0.25f, 0, 0.12f, w * 0.5f + 0.1f, y0 - 0.2f, y0, 0, 0, 0.8f, 1 | 2 | 16);
}
static PG_Color tint6(int k)
{
    static const uint8_t T[6][3] = { { 200, 40, 36 }, { 40, 90, 190 }, { 232, 232, 236 }, { 36, 38, 44 }, { 220, 170, 40 }, { 60, 140, 80 } };
    return pg_rgb(T[k][0], T[k][1], T[k][2]);
}
static void st_parked(KCtx *c)
{
    /* five body shapes (sedan, hatch, van, pickup, coupe) in six paints, wheels on the ground; the neutral texture is tinted */
    static const float LEN[5] = { 4.5f, 4.0f, 4.9f, 5.2f, 4.2f }, CAB0[5] = { -0.9f, -0.7f, -1.9f, -0.5f, -0.6f }, CAB1[5] = { 1.0f, 1.9f, 2.4f, 0.6f, 0.9f }, TOP[5] = { 1.42f, 1.45f, 1.95f, 1.5f, 1.3f };
    int shape = (int)(kr(c, 1) * 4.999f), col = (int)(kr(c, 2) * 5.999f);
    PG_Color keep = c->base, t = tint6(col);
    c->base = pg_rgb((uint8_t)((int)keep.r * t.r / 255), (uint8_t)((int)keep.g * t.g / 255), (uint8_t)((int)keep.b * t.b / 255));
    float len = LEN[shape], wd = 1.8f, hl = len * 0.5f, hw = wd * 0.5f, ytop = 0.9f;
    kwall(c, KR_CARBODY, 0.0f, hl, 0.0f, -hl, 0.14f, ytop, 0, 0, 1.0f, 0);                         /* road side: body + wheels */
    kwall(c, KR_CARBODY, wd, -hl, wd, hl, 0.14f, ytop, 0, 0, 0.9f, 0);
    kwall(c, KR_STEEL, 0.0f, -hl, wd, -hl, 0.2f, ytop, 0, 0, 0.8f, 0);
    kwall(c, KR_STEEL, wd, hl, 0.0f, hl, 0.2f, ytop, 0, 0, 0.85f, 0);
    kroof_flat(c, KR_STEEL, hw, 0, hw, hl, ytop, 1.0f);
    float z0 = CAB0[shape], z1 = CAB1[shape], ct = TOP[shape], in = 0.1f;
    if (shape == 3) z1 = 0.4f;
    kwall(c, KR_CARCAB, in, z1, in, z0, ytop, ct, 0, 0, 1.0f, 0);                                  /* cabin glass band */
    kwall(c, KR_CARCAB, wd - in, z0, wd - in, z1, ytop, ct, 0, 0, 0.9f, 0);
    kroof_flat(c, KR_STEEL, hw, (z0 + z1) * 0.5f, hw - in, (z1 - z0) * 0.5f - 0.35f, ct, 1.05f);
    PG_V3 hn = pg_v3(0, 1, 0);
    kquad(c, KR_CARCAB, kp(c, in, ytop, z1), kp(c, wd - in, ytop, z1), kp(c, wd - in, ct, z1 - 0.35f), kp(c, in, ct, z1 - 0.35f), 0.8f, kp(c, 0, 0.4f, 1.0f), 0);   /* windscreen */
    kquad(c, KR_CARCAB, kp(c, wd - in, ytop, z0), kp(c, in, ytop, z0), kp(c, in, ct, z0 + 0.35f), kp(c, wd - in, ct, z0 + 0.35f), 0.8f, kp(c, 0, 0.4f, -1.0f), 0);
    (void)hn;
    c->base = keep;
}
static void st_cones(KCtx *c)
{
    int n = c->lod == 0 ? 3 : 2;
    for (int i = 0; i < n; i++) kprismv(c, KR_HAZARD, 0, (float)i * 2.0f - 2.0f, 0, 0.7f, 0.22f, 0.04f, 5, 1.0f, 1);
}
static void st_fence(KCtx *c)
{
    /* two rail ribbons and flat triangular posts, all double sided: a fence from any angle for 14 to 26 triangles a piece (the old box and
     * prism version cost 46 to 57).  Posts every ~8 m; none at all in the far lod, where the rails alone carry the line. */
    float L = c->p0 > 2 ? c->p0 : 8.0f;
    PG_V3 hint = pg_v3_sub(kp(c, -1, 0, 0), kp(c, 0, 0, 0));
    for (int r = 0; r < 2; r++) {
        float y = r ? 1.18f : 0.62f;
        kquad(c, KR_STEEL, kp(c, 0, y, -L * 0.5f), kp(c, 0, y, L * 0.5f), kp(c, 0, y + 0.13f, L * 0.5f), kp(c, 0, y + 0.13f, -L * 0.5f), 0.9f, hint, 1);
    }
    if (c->lod == 2) return;
    int np = c->lod == 0 ? (int)(L / 8.0f) + 2 : 2;
    if (np < 2) np = 2;
    BR_UV u = KU(KR_POLE);
    float t0[6] = { u.u0, u.v1, u.u1, u.v1, 0.5f * (u.u0 + u.u1), u.v0 };
    PG_V3 side = pg_v3_sub(kp(c, 0, 0, 1), kp(c, 0, 0, 0)), lat = pg_v3_sub(kp(c, 1, 0, 0), kp(c, 0, 0, 0));
    for (int i = 0; i < np; i++) {
        float z = -L * 0.5f + (float)i * L / (float)(np - 1);
        br_mb_tri(kmb(c, KR_POLE), kp(c, 0, 0, z - 0.09f), kp(c, 0, 0, z + 0.09f), kp(c, 0, 1.45f, z), t0, kcol(c, 0.9f), &lat, 1);
    }
    (void)side;
}
static void st_hedge(KCtx *c)
{
    float L = c->p0 > 2 ? c->p0 : 8.0f;
    kbox(c, KR_BUSH, KR_BUSH, 0.4f, 0, 0.4f, L * 0.5f, 0, 1.3f, 0, 0, 0.9f, 1 | 4 | 8 | 16);
}
static void st_planter(KCtx *c)
{
    kbox(c, KR_CONC, KR_ROCK, 0, 0, 0.5f, 1.2f, 0, 0.6f, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
    if (c->lod <= 1) kcards(c, KR_BUSH, 0, 0, 0.5f, 1.6f, 1.2f, kr(c, 2) * 3.0f, 1.0f, 2);
}
static void st_flags(KCtx *c)
{
    float h = c->p0 > 3 ? c->p0 : 7.0f;
    kprismv(c, KR_POLE, 0, 0, 0, h, 0.1f, 0.06f, 4, 1.0f, 0);
    kwall(c, KR_FLAG, -0.1f, 0.0f, -0.1f, 1.8f, h - 1.6f, h - 0.1f, 0, 0, 1.15f, 1);
}
static void st_catenary(KCtx *c)
{
    /* a tram mast with a span arm over the track at the median (RF_ROAD: centred on the road line) */
    float h = 6.4f;
    kprismv(c, KR_POLE, 0, 0, 0, h, 0.14f, 0.1f, c->lod == 0 ? 5 : 3, 1.0f, 0);
    kprism_a(c, KR_POLE, kp(c, 0, h - 0.2f, 0), kp(c, -0.2f, h - 0.4f, 0), 0.05f, 0.05f, 3, 1.0f, 0);
}
static void st_umbrellas(KCtx *c)   /* declared here: terrace tables with striped parasols */
{
    kn_umbrellas(c);
}

const KPropDef K_PROPS[KP_COUNT] = {
    [KP_NONE] = { "none", NULL, 1, 0 },
    [KP_TERRACE] = { "terrace", b_terrace, 22, 0 }, [KP_SHOPROW] = { "shoprow", b_shoprow, 22, 0 }, [KP_TOWER] = { "tower", b_tower, 20, 0 },
    [KP_HOTEL] = { "hotel", b_hotel, 30, 0 }, [KP_WAREHOUSE] = { "warehouse", b_warehouse, 30, 0 }, [KP_HOUSE] = { "house", b_house, 10, 0 },
    [KP_VILLA] = { "villa", b_villa, 12, 0 }, [KP_LIGHTHOUSE] = { "lighthouse", b_lighthouse, 14, 0 }, [KP_CONTAINERS] = { "containers", b_containers, 12, 0 },
    [KP_CRANE] = { "crane", b_crane, 30, 0 }, [KP_PARKDECK] = { "parkdeck", b_parkdeck, 22, 0 }, [KP_SILO] = { "silo", b_silo, 14, 0 },
    [KP_CHIMNEY] = { "chimney", b_chimney, 4, 0 }, [KP_PYLON] = { "pylon", b_pylon, 8, 0 }, [KP_WATERTOWER] = { "watertower", b_watertower, 8, 0 },
    [KP_LAMP_COBRA] = { "lamp-cobra", st_cobra, 3, 0 }, [KP_LAMP_DOUBLE] = { "lamp-double", st_double, 3, 0 }, [KP_LAMP_GLOBE] = { "lamp-globe", st_globe, 1, 0 },
    [KP_TRAFFICLIGHT] = { "trafficlight", st_trafficlight, 3, 0 }, [KP_BUSSTOP] = { "busstop", st_busstop, 3, 0 }, [KP_TRAMSTOP] = { "tramstop", st_tramstop, 7, 0 },
    [KP_BOLLARDS] = { "bollards", st_bollards, 3, 0 }, [KP_BENCH] = { "bench", st_bench, 1, 0 }, [KP_BIN] = { "bin", st_bin, 1, 0 },
    [KP_KIOSK] = { "kiosk", st_kiosk, 3, 0 }, [KP_HOARDING] = { "hoarding", st_hoarding, 5, 0 }, [KP_PARKED] = { "parked", st_parked, 3, 0 },
    [KP_CONES] = { "cones", st_cones, 2, 0 }, [KP_FENCE] = { "fence", st_fence, 5, 0 }, [KP_HEDGE] = { "hedge", st_hedge, 5, 0 },
    [KP_PLANTER] = { "planter", st_planter, 2, 0 }, [KP_FLAGS] = { "flags", st_flags, 2, 0 }, [KP_CATENARY] = { "catenary", st_catenary, 2, 0 },
    [KP_UMBRELLAS] = { "umbrellas", st_umbrellas, 4, 0 },
    [KP_PALM] = { "palm", kn_palm, 5, 0 }, [KP_PINE] = { "pine", kn_pine, 4, 0 }, [KP_BROAD] = { "broad", kn_broad, 6, 0 }, [KP_CYPRESS] = { "cypress", kn_cypress, 3, 0 },
    [KP_BUSH] = { "bush", kn_bush, 2, 0 }, [KP_ROCK] = { "rock", kn_rock, 3, 0 }, [KP_ROCKFACE] = { "rockface", kn_rockface, 12, 0 }, [KP_REEDS] = { "reeds", kn_reeds, 2, 0 },
    [KP_BOAT] = { "boat", kn_boat, 6, 0 }, [KP_PIER] = { "pier", kn_pier, 12, 0 }, [KP_BUOY] = { "buoy", kn_buoy, 1, 0 },

    [KP_HANGAR] = { "hangar", kx_hangar, 30, 0 },
    [KP_TANK] = { "tank", kx_tank, 24, 0 },
    [KP_PIPERACK] = { "piperack", kx_piperack, 16, 0 },
    [KP_COLUMN] = { "column", kx_column, 14, 0 },
    [KP_FLARE] = { "flare", kx_flare, 3, 0 },
    [KP_GRANDSTAND] = { "grandstand", kx_grandstand, 22, 0 },
    [KP_PETROL] = { "petrol", kx_petrol, 14, 0 },
    [KP_CHALET] = { "chalet", kx_chalet, 9, 0 },
    [KP_BARN] = { "barn", kx_barn, 14, 0 },
    [KP_GRAINELEV] = { "grainelev", kx_grainelev, 16, 0 },
    [KP_CTOWER] = { "ctower", kx_ctower, 6, 0 },
    [KP_MAST] = { "mast", kx_mast, 4, 0 },
    [KP_FERRIS] = { "ferris", kx_ferris, 18, 0 },
    [KP_TOLL] = { "toll", kx_toll, 12, 0 },
    [KP_SHIP] = { "ship", kx_ship, 55, 0 },
    [KP_DAMWALL] = { "damwall", kx_damwall, 60, 0 },
    [KP_SUSPTOWER] = { "susptower", kx_susptower, 6, 0 },
    [KP_INTERCHANGE] = { "interchange", kx_interchange, 55, 0 },
    [KP_AIRCRAFT] = { "aircraft", kx_aircraft, 22, 0 },
    [KP_RUNWAYLIGHTS] = { "runwaylights", kx_runwaylights, 8, 0 },
    [KP_WINDSOCK] = { "windsock", kx_windsock, 3, 0 },
    [KP_LIGHTTOWER] = { "lighttower", kx_lighttower, 2, 0 },
    [KP_REEFERS] = { "reefers", kx_reefers, 16, 0 },
    [KP_ARCHRIB] = { "archrib", kx_archrib, 30, 0 },
    [KP_FARMFENCE] = { "farmfence", kx_farmfence, 6, 0 },
    [KP_FIELD] = { "field", kx_field, 24, 0 },
    [KP_RAILTRACK] = { "railtrack", kx_railtrack, 15, 0 },
    [KP_BIRCH] = { "birch", kx_birch, 4, 0 },
    [KP_JUNGLE] = { "jungle", kx_jungle, 8, 0 },
    [KP_DEAD] = { "dead", kx_dead, 3, 0 },
    [KP_CACTUS] = { "cactus", kx_cactus, 2, 0 },
    [KP_SCREE] = { "scree", kx_scree, 8, 0 },
    [KP_CANYONWALL] = { "canyonwall", kx_canyonwall, 26, 0 },
    [KP_SNOWBANK] = { "snowbank", kx_snowbank, 6, 0 },
    [KP_ICEWALL] = { "icewall", kx_icewall, 18, 0 },
    [KP_WATERFALL] = { "waterfall", kx_waterfall, 14, 0 },
    [KP_LAVA] = { "lava", kx_lava, 8, 0 },
    [KP_CANOPY] = { "canopy", kx_canopy, 30, 0 },
    [KP_PORTAL_ROCK] = { "portal_rock", kx_portal_rock, 14, 0 },
    [KP_PORTAL_CONC] = { "portal_conc", kx_portal_conc, 14, 0 },
    [KP_PORTAL_BRICK] = { "portal_brick", kx_portal_brick, 14, 0 },
    [KP_GALLERY] = { "gallery", kx_gallery, 24, 0 },
    [KP_RAILBRIDGE] = { "railbridge", kx_railbridge, 20, 0 },
    [KP_TRAIN] = { "train", kx_train, 50, 0 },
    [KP_TURBINE] = { "turbine", kx_turbine, 5, 0 },
};

/* world_kit_frost.c - prop builders of region C ("Frost and Wild"), part 1: trees, mountains, stepped rock masses and the alpine village pieces.
 * Local frame as everywhere in the kit (x away from the road, y up, z along the route); RF_ROAD props stand on the centre line with x across.
 * Everything is volumetric: cone stacks and lobes instead of crossed cards, ledged walls instead of one flat slab.  Nothing allocates. */
#include "kit_frost.h"

static float SZ(const KCtx *c, float def) { return (c->p0 > 0.05f ? c->p0 : def) * (c->scale > 0.01f ? c->scale : 1.0f); }
static void rod(KCtx *c, int role, PG_V3 a, PG_V3 b, float r, int n) { kprism_a(c, role, a, b, r, r, n, 1.0f, 0); }
/* bright prism (does not take the baked light): glowing things */
static void glow_prism(KCtx *c, int role, PG_V3 a, PG_V3 b, float ra, float rb, int n, int cap)
{
    br_mb_prism(kmb(c, role), a, b, ra, rb, n, KU(role), pg_rgb(255, 255, 255), cap);
}

/* ---------------------------------------------------------------- trees */
/* a conifer: a slim trunk and four overlapping cone tiers, each tilted a little, the tile texture running tip to rim (snow on the tip side) */
void kf_spruce(KCtx *c)
{
    float s = SZ(c, 1.0f), h = (8.5f + 5.0f * kr(c, 1)) * s;
    float lx = (kr(c, 4) - 0.5f) * 0.06f * h, lz = (kr(c, 5) - 0.5f) * 0.06f * h;
    int nt = c->lod == 0 ? 3 : c->lod == 1 ? 2 : 1, ns = c->lod == 0 ? 5 : 4;
    float R = h * (0.21f + 0.05f * kr(c, 2)), mul = 0.9f + 0.14f * kr(c, 3);
    if (c->lod < 1) kprismv(c, KRF_BARK, 0, 0, -0.4f, h * 0.22f, 0.24f * s, 0.17f * s, 4, 0.85f, 0);
    if (nt == 1) {
        kprism_a(c, KRF_NEEDLE, kp(c, 0, h * 0.08f, 0), kp(c, lx, h, lz), R * 1.15f, 0.03f * h, ns, mul, 0);
        return;
    }
    for (int i = 0; i < nt; i++) {
        float t = (float)i / (float)nt, yb = h * (0.12f + 0.58f * t), yt = i == nt - 1 ? h : yb + h * (0.40f - 0.08f * t);
        float rb = R * (1.0f - 0.70f * t);
        kprism_a(c, KRF_NEEDLE, kp(c, lx * t, yb, lz * t), kp(c, lx * (t + 0.25f), yt, lz * (t + 0.25f)), rb, 0.04f * h, ns, mul * (0.88f + 0.12f * t), 0);
    }
}

/* ---------------------------------------------------------------- mountains.  var 0 alpine (rock, snow crown), 1 volcano, 2 mesa, 3 ice peak */
static void peak_one(KCtx *c, float cx, float cz, float H, float w, int var, int n, float lean)
{
    float lx = lean * kr(c, 11) * w * 0.4f, lz = (kr(c, 12) - 0.5f) * lean * w * 0.5f;
    float sink = -6.0f;
    if (var == 2) {                                                            /* mesa: stepped, flat top */
        kprism_a(c, KRF_STRATA, kp(c, cx, sink, cz), kp(c, cx, H * 0.55f, cz), w * 0.9f, w * 0.66f, n, 1.0f, 0);
        kprism_a(c, KRF_STRATA2, kp(c, cx, H * 0.55f, cz), kp(c, cx, H * 0.86f, cz), w * 0.78f, w * 0.6f, n, 0.95f, 0);
        kprism_a(c, KRF_STRATA, kp(c, cx, H * 0.86f, cz), kp(c, cx, H, cz), w * 0.62f, w * 0.58f, n, 1.0f, 1);
        return;
    }
    if (var == 1) {                                                            /* volcano: a wide black cone, a crater rim, a glowing crown */
        kprism_a(c, KRF_ROCK, kp(c, cx, sink, cz), kp(c, cx + lx * 0.3f, H * 0.72f, cz + lz * 0.3f), w, w * 0.32f, n, 0.95f, 0);
        kprism_a(c, KRF_STRATA2, kp(c, cx + lx * 0.3f, H * 0.72f, cz + lz * 0.3f), kp(c, cx, H * 0.84f, cz), w * 0.32f, w * 0.24f, n, 0.9f, 0);
        glow_prism(c, KR_LAVA, kp(c, cx, H * 0.83f, cz), kp(c, cx, H * 0.88f, cz), w * 0.23f, w * 0.15f, n, 1);
        if (c->lod < 2)
            for (int k = 0; k < 4; k++) {                                       /* lava flows down the flanks */
                float a = (float)k * 1.571f + kr(c, 30 + k) * 0.8f, ca = cosf(a), sa = sinf(a);
                glow_prism(c, KR_LAVA, kp(c, cx + ca * w * 0.2f, H * 0.82f, cz + sa * w * 0.2f), kp(c, cx + ca * w * 0.62f, H * 0.30f, cz + sa * w * 0.62f), w * 0.022f, w * 0.05f, 4, 0);
            }
        return;
    }
    int face = var == 3 ? KR_ICE : KRF_ROCK, face2 = var == 3 ? KR_ICE : KRF_STRATA2;
    kprism_a(c, face, kp(c, cx, sink, cz), kp(c, cx + lx * 0.4f, H * 0.46f, cz + lz * 0.4f), w, w * 0.54f, n, 0.95f, 0);
    kprism_a(c, face2, kp(c, cx + lx * 0.4f, H * 0.46f, cz + lz * 0.4f), kp(c, cx + lx, H * 0.78f, cz + lz), w * 0.54f, w * 0.26f, n, 0.9f, 0);
    kprism_a(c, KR_SNOW, kp(c, cx + lx, H * 0.78f, cz + lz), kp(c, cx + lx * 1.1f, H, cz + lz * 1.1f), w * 0.26f, w * 0.02f, n, 1.0f, 0);
}
void kf_peak(KCtx *c)
{
    float H = SZ(c, 60.0f);
    int var = c->var & 3, n = 6 + (int)(kr(c, 1) * 3.0f);
    float w = H * (0.85f + 0.3f * kr(c, 2));
    if (var == 2) w = H * 0.7f;
    if (c->lod == 2) n = 5;
    peak_one(c, 0, 0, H, w, var, n, 1.0f);
    if (c->lod == 0 && var != 1) peak_one(c, w * 0.5f, w * (kr(c, 3) > 0.5f ? 0.9f : -0.9f), H * 0.62f, w * 0.62f, var, 6, 0.5f);
}

/* ---------------------------------------------------------------- a ledged wall: terraces with ragged faces, sloped ledges on top.
 * var: 0 strata + top, 1 second face + top, 2 ice + snow, 3 rock + top.  p0 = height.  Both ends have the same profile, so neighbours join. */
static void qrows(KCtx *c, int role, PG_V3 a0, PG_V3 b0, PG_V3 a1, PG_V3 b1, float mul, PG_V3 hint)
{
    /* texel density: about one tile (32 texels) per 4.5 m of height and one per 8 m across.  A near face (lod 0) gets as many rows as that needs; the far
     * lods keep the old coarse rows (they are seen small).  The old 11 m rows capped at three made a 40 m face magnify the strata 2.5x, which read as
     * giant blurred bricks beside the road. */
    float hh = fmaxf(a1.y - a0.y, b1.y - b0.y), wid = sqrtf((b0.x - a0.x) * (b0.x - a0.x) + (b0.z - a0.z) * (b0.z - a0.z));
    float row_h = c->lod == 0 ? (role == KRF_ROCK ? 2.4f : 4.5f) : 11.0f;       /* the rock tile has half the texels of the strata tile */
    int rows = (int)ceilf(hh / row_h);
    if (rows < 1) rows = 1;
    if (rows > (c->lod == 0 ? 8 : 3)) rows = c->lod == 0 ? 8 : 3;
    float fu = c->lod == 0 ? fminf(1.0f, fmaxf(0.5f, wid / 8.0f)) : 0.5f;
    for (int r = 0; r < rows; r++) {
        float f0 = (float)r / (float)rows, f1 = (float)(r + 1) / (float)rows;
        PG_V3 l0 = pg_v3(a0.x + (a1.x - a0.x) * f0, a0.y + (a1.y - a0.y) * f0, a0.z + (a1.z - a0.z) * f0);
        PG_V3 l1 = pg_v3(a0.x + (a1.x - a0.x) * f1, a0.y + (a1.y - a0.y) * f1, a0.z + (a1.z - a0.z) * f1);
        PG_V3 r0 = pg_v3(b0.x + (b1.x - b0.x) * f0, b0.y + (b1.y - b0.y) * f0, b0.z + (b1.z - b0.z) * f0);
        PG_V3 r1 = pg_v3(b0.x + (b1.x - b0.x) * f1, b0.y + (b1.y - b0.y) * f1, b0.z + (b1.z - b0.z) * f1);
        kquad_crop(c, role, l0, r0, r1, l1, fu, 1.0f, mul, hint, 0);
    }
}
void kf_mass(KCtx *c)
{
    int var = c->var;
    /* var 3 is a rock BAND between two strata tiers (it used to be rock on every tier: one grey face of 32 texels over 40 m, which read as a blurred grey block) */
    int fa = var == 8 ? KR_ICE : var == 3 ? KRF_STRATA2 : KRF_STRATA, fb = var == 8 ? KR_ICE : (var == 1 || var == 3) ? KRF_STRATA2 : KRF_STRATA2;
    int top = var == 8 ? KR_SNOW : KRF_TOP;
    float H = SZ(c, 26.0f), L = 44.0f;
    int tiers = c->lod == 0 ? 3 : c->lod == 1 ? 2 : 1, nseg = c->lod == 0 ? 6 : c->lod == 1 ? 3 : 2;
    {   /* a straight mass beside a bend: the road swings toward its front plane along its length; push the piece out by the worst approach */
        BR_TrackPoint t0;
        br_track_at(c->s, &t0);
        float m = 0.0f;
        for (int k = -4; k <= 4; k++) {
            BR_TrackPoint tk;
            br_track_at(c->s + (float)k * (L * 0.5f + 4.0f) / 4.0f, &tk);
            float lat = (tk.pos.x - t0.pos.x) * c->U.x + (tk.pos.z - t0.pos.z) * c->U.z;
            if (lat > m) m = lat;
        }
        if (m > 0.0f) c->o = pg_v3_add(c->o, pg_v3_scale(c->U, m * 1.15f + 1.0f));
    }
    float depth = 4.5f + 0.1f * H;
    float ybot = fmaxf(fminf(c->ylo - c->o.y - 2.0f, -2.0f - 0.3f * H), -3.5f);   /* never far below the foot: a face drawn deeper than the ground paints over the near road and kerb (BG ground is drawn first) */
    float xs[3][8], ys[4][8], zs[8];
    for (int i = 0; i <= nseg; i++) {
        int end = i == 0 || i == nseg;
        zs[i] = -L * 0.5f + L * (float)i / (float)nseg;
        ys[0][i] = ybot;
        for (int t = 0; t < tiers; t++) {
            float ft = (float)(t + 1) / (float)tiers, hv = 0.84f + 0.12f * kr(c, 20 + t);          /* one height per tier: a ledge is level along its length (per-vertex heights tilted the tops into thin wedges seen edge-on) */
            float top_y = H * ft * hv + 1.5f * (float)t;
            if (t > 0 && top_y < ys[t][i] + 2.0f) top_y = ys[t][i] + 2.0f;
            ys[t + 1][i] = top_y;
            xs[t][i] = (float)t * depth + (end ? 0.0f : (kr(c, 50 + i * 3 + t) - 0.5f) * 2.0f * (1.4f + 0.04f * H));
        }
    }
    PG_V3 toward = pg_v3_sub(kp(c, -1, 0, 0), kp(c, 0, 0, 0)), up = pg_v3(0, 1, 0);
    for (int t = 0; t < tiers; t++)
        for (int i = 0; i < nseg; i++) {
            PG_V3 a0 = kp(c, xs[t][i], ys[t][i], zs[i]), b0 = kp(c, xs[t][i + 1], ys[t][i + 1], zs[i + 1]);
            PG_V3 a1 = kp(c, xs[t][i], ys[t + 1][i], zs[i]), b1 = kp(c, xs[t][i + 1], ys[t + 1][i + 1], zs[i + 1]);
            qrows(c, (var == 3 && t == 1) ? KRF_ROCK : (t & 1) ? fb : fa, a0, b0, a1, b1, 0.86f + 0.12f * (float)t, toward);
            float xn0 = t + 1 < tiers ? xs[t + 1][i] : xs[t][i] + depth * 1.3f, xn1 = t + 1 < tiers ? xs[t + 1][i + 1] : xs[t][i + 1] + depth * 1.3f;
            kquad(c, top, a1, b1, kp(c, xn1, ys[t + 1][i + 1], zs[i + 1]), kp(c, xn0, ys[t + 1][i], zs[i]), 1.05f, up, 0);
        }
}

/* ---------------------------------------------------------------- the alpine village */
void kf_lodge(KCtx *c)
{
    float s = c->p0 > 0.05f ? c->p0 : 1.0f;
    float hx = 6.5f * s, hz = 8.5f * s, x0 = 5.0f, fh = 3.4f, uh = 3.2f;
    int v = c->var & 1;
    /* ground floor: stone with lit windows (front), a door tile, stone sides */
    kwall(c, KRF_WIN, x0, hz, x0, 0, 0, fh, hz * 0.5f, fh, 1.0f, 0);
    kwall(c, KRF_WIN2, x0, 0, x0, -hz, 0, fh, hz * 0.5f, fh, 1.0f, 0);
    kwall(c, KRF_WIN, x0 + 2 * hx, -hz, x0 + 2 * hx, hz, 0, fh, 9.0f, fh, 0.72f, 0);
    kwall(c, KRF_WIN, x0, hz, x0 + 2 * hx, hz, 0, fh, 9.0f, fh, 0.88f, 0);
    kwall(c, KRF_WIN, x0 + 2 * hx, -hz, x0, -hz, 0, fh, 9.0f, fh, 0.8f, 0);
    /* upper floor: log walls with shuttered windows, overhanging at the front where a balcony runs along */
    float ux = x0 - 0.7f;
    kwall(c, KRF_LOGWALL, ux, hz, ux, -hz, fh, fh + uh, hz * 0.5f, uh, 1.0f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, x0 + 2 * hx, hz, fh, fh + uh, 8.0f, uh, 0.74f, 0);
    kwall(c, KRF_LOGWALL, ux, hz, x0 + 2 * hx, hz, fh, fh + uh, 8.0f, uh, 0.86f, 0);
    kwall(c, KRF_LOGWALL, x0 + 2 * hx, -hz, ux, -hz, fh, fh + uh, 8.0f, uh, 0.8f, 0);
    kbox(c, KRF_WOOD, KRF_WOOD, x0 - 0.7f, 0, 0.9f, hz + 0.4f, fh - 0.2f, fh + 0.1f, 3, 3, 0.95f, 1 | 4 | 8 | 16);       /* balcony slab */
    if (c->lod == 0) for (int i = -4; i <= 4; i++) kprismv(c, KRF_WOOD, x0 - 1.5f, (float)i * hz * 0.22f, fh + 0.1f, fh + 1.1f, 0.06f, 0.06f, 3, 0.95f, 0);
    kbox(c, KRF_WOOD, KRF_WOOD, x0 - 1.5f, 0, 0.07f, hz + 0.4f, fh + 1.05f, fh + 1.15f, 0, 0, 0.95f, 1 | 2 | 16);
    /* gable roof, ridge along the length, deep eaves and a snow roof */
    float ry = fh + uh;
    kroof_gable(c, KRF_ROOF, KRF_LOGWALL, ux + hx + 0.35f, 0, hx + 1.8f, hz + 0.9f, ry, 3.2f * s + 0.4f * (float)v, 1.0f);
    if (c->lod == 0) {
        kbox(c, KR_BRICK, KR_BRICK, x0 + hx * 1.5f, hz * 0.4f, 0.55f, 0.55f, ry, ry + 3.6f, 0, 0, 0.9f, 15);        /* chimney */
        kbox(c, KR_SNOW, KR_SNOW, x0 + hx * 1.5f, hz * 0.4f, 0.7f, 0.7f, ry + 3.6f, ry + 3.8f, 0, 0, 1.0f, 16);
        kroof_hip(c, KR_SNOW, 1.0f, 0, 1.6f, hz * 0.9f, -0.3f, 1.5f, 0.85f, 1.0f);                                 /* a drift against the front */
    }
}
void kf_liftstation(KCtx *c)
{
    float hx = 7.0f, hz = 9.0f, x0 = 6.0f;
    kbox(c, KR_CONC, KR_CONC, x0 + hx, 0, hx, hz, 0, 6.2f, 6, 6, 0.95f, 2 | 4 | 8);
    kwall(c, KR_GLASS, x0, hz, x0, -hz, 0.3f, 5.4f, 0, 0, 0.8f, 0);                          /* the big glass front */
    kwall(c, KR_HAZARD, x0 - 0.05f, hz, x0 - 0.05f, -hz, 5.4f, 6.2f, 6, 1, 1.0f, 0);
    kroof_gable(c, KRF_ROOF, KR_CONC, x0 + hx, 0, hx + 0.8f, hz + 0.6f, 6.2f, 2.6f, 1.0f);
    if (c->lod < 2) {
        kprismv(c, KR_STEEL, x0 + hx * 0.5f, 0, 6.2f, 13.0f, 0.4f, 0.3f, 5, 1.0f, 1);               /* the pylon over the roof */
        rod(c, KR_STEEL, kp(c, x0 + hx * 0.5f, 12.8f, -hz * 2.2f), kp(c, x0 + hx * 0.5f, 12.8f, hz * 2.2f), 0.09f, 3);
    }
}
/* the cable car: two lattice pylons outside the barriers and a cable across the road, a cabin hanging in the middle of the span */
void kf_gondola(KCtx *c)
{
    float rd = c->rd + 4.0f, hh = 17.0f;
    for (int k = -1; k <= 1; k += 2) {
        float x = (float)k * rd;
        PG_V3 base = kp(c, x, -1.5f, 0), top = kp(c, x, hh, 0);
        for (int q = 0; q < 4; q++) {
            float dx = (q & 1 ? 0.6f : -0.6f), dz = (q & 2 ? 0.6f : -0.6f);
            kprism_a(c, KR_STEEL, kp(c, x + dx * 2.0f, -1.5f, dz * 2.0f), kp(c, x + dx * 0.5f, hh, dz * 0.5f), 0.13f, 0.1f, 3, 0.95f, 0);
        }
        if (c->lod == 0) for (int y = 0; y < 4; y++) {
            float yy = 2.0f + (float)y * 3.6f, w = 1.2f - 0.25f * (float)y;
            rod(c, KR_STEEL, kp(c, x - w, yy, -w), kp(c, x + w, yy + 3.0f, w), 0.05f, 3);
        }
        kbox(c, KR_STEEL, KR_STEEL, x, 0, 0.35f, 3.0f, hh, hh + 0.4f, 0, 0, 0.9f, 15);        /* the cross arm */
        (void)base; (void)top;
        PG_V3 far = kp(c, x + (float)k * 120.0f, hh + 28.0f, 0);                                  /* the line climbs away to the next pylon */
        if (c->lod < 2) rod(c, KR_POLE, kp(c, x, hh + 0.3f, 0.0f), far, 0.07f, 3);
    }
    PG_V3 a = kp(c, -rd, hh + 0.3f, 0), b = kp(c, rd, hh + 0.3f, 0);
    rod(c, KR_POLE, a, b, 0.08f, 3);
    rod(c, KR_POLE, kp(c, -rd, hh + 0.3f, 0.5f), kp(c, rd, hh + 0.3f, 0.5f), 0.06f, 3);
    if (c->lod < 2) {
        float cx = (kr(c, 7) - 0.5f) * rd * 1.0f;
        rod(c, KR_STEEL, kp(c, cx, hh + 0.2f, 0.2f), kp(c, cx, hh - 1.8f, 0.2f), 0.05f, 3);
        kbox(c, KR_LIVERY, KR_ROOF_FLAT, cx, 0.2f, 1.1f, 0.9f, hh - 4.2f, hh - 1.8f, 3, 2, 1.0f, 15 | 16);
    }
}
/* red-white posts along the verge (a row of four) */
void kf_delin(KCtx *c)
{
    int n = c->lod == 0 ? 4 : 2;
    for (int i = 0; i < n; i++) {
        float z = ((float)i - 0.5f * (float)(n - 1)) * 7.0f;
        kprismv(c, KR_HAZARD, 0, z, -0.3f, 1.5f, 0.07f, 0.06f, 3, 1.0f, 1);
    }
}
void kf_snowfence(KCtx *c)
{
    float L = 12.0f;
    int posts = c->lod == 0 ? 5 : 3;
    for (int i = 0; i < posts; i++) kprismv(c, KRF_WOOD, 0, -L * 0.5f + L * (float)i / (float)(posts - 1), -0.3f, 3.0f, 0.1f, 0.09f, 3, 0.9f, 0);
    for (int r = 0; r < (c->lod == 0 ? 4 : 2); r++) {
        float y = 0.7f + (float)r * 0.7f;
        kbox(c, KRF_WOOD, KRF_WOOD, 0.1f, 0, 0.05f, L * 0.5f, y, y + 0.18f, 0, 0, 0.95f, 1 | 2 | 16);
    }
    if (c->lod == 0) kroof_hip(c, KR_SNOW, 1.3f, 0, 1.3f, L * 0.45f, -0.2f, 1.2f, 0.8f, 1.0f);
}

/* ---------------------------------------------------------------- the table */
static const KPropDef KT[KPX_SPAN] = {
    [KPX_SPRUCE - KPX_FROST0] = { "f-spruce", kf_spruce, 4, 0 },
    [KPX_PEAK - KPX_FROST0] = { "f-peak", kf_peak, 40, 0 },
    [KPX_MASS - KPX_FROST0] = { "f-mass", kf_mass, 28, 0 },
    [KPX_LODGE - KPX_FROST0] = { "f-lodge", kf_lodge, 14, 0 },
    [KPX_GONDOLA - KPX_FROST0] = { "f-gondola", kf_gondola, 14, 0 },
    [KPX_LIFTSTATION - KPX_FROST0] = { "f-liftstation", kf_liftstation, 14, 0 },
    [KPX_DELIN - KPX_FROST0] = { "f-delin", kf_delin, 2, 0 },
    [KPX_SNOWFENCE - KPX_FROST0] = { "f-snowfence", kf_snowfence, 6, 0 },
};
const KPropDef *kitx_frost2(int id);
const KPropDef *kitx_frost(int id)
{
    int k = id - KPX_FROST0;
    if (k < 0 || k >= KPX_SPAN) return NULL;
    if (KT[k].build) return &KT[k];
    return kitx_frost2(id);
}
KIT_EXT(ext_frost, KPX_FROST0, KPX_SPAN, kitx_frost);

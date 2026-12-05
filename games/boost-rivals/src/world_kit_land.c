/* world_kit_land.c - the landmark kit: eight big bespoke silhouettes (lighthouse, windmill, bell tower, cement works, excavator, canal lock,
 * canal mill, four-level stack interchange).  Same conventions as the rest of the kit: local frame x away from the road, y up, z along the
 * route; built from boxes, prisms and cones into the shared meshes; nothing allocates.  Textures are the shared kit roles, which each
 * location's paint hook turns into its own stone, tile, timber and paint (so the Gull Head tower is whitewashed limestone and the Quarry
 * excavator carries the orange machine paint).  Registered with KIT_EXT. */
#include "kit_land.h"

static float SZ(const KCtx *c, float def) { return (c->p0 > 0.05f ? c->p0 : def) * (c->scale > 0.01f ? c->scale : 1.0f); }
static float lerp1(float a, float b, float t) { return a + (b - a) * t; }
static void bx(KCtx *c, int side, int top, float cx, float cz, float hx, float hz, float y0, float y1, float tw, float th, float mul)
{
    kbox(c, side, top, cx, cz, hx, hz, y0, y1, tw, th, mul, 31);
}
/* bright prism (does not take the baked light): lamps and lit glass */
static void lamp(KCtx *c, int role, PG_V3 a, PG_V3 b, float ra, float rb, int n, int cap)
{
    br_mb_prism(kmb(c, role), a, b, ra, rb, n, KU(role), pg_rgb(255, 255, 255), cap);
}
/* a box turned by yaw (radians) about its own centre: four tiled walls and a top */
static void rbox(KCtx *c, int rs, int rt, float cx, float cz, float hx, float hz, float y0, float y1, float yaw, float tw, float th, float mul, int top)
{
    float ca = cosf(yaw), sa = sinf(yaw);
    static const float LX[4] = { -1, -1, 1, 1 }, LZ[4] = { 1, -1, -1, 1 }, SH[4] = { 1.0f, 0.84f, 0.78f, 0.88f };
    float px[4], pz[4];
    for (int i = 0; i < 4; i++) {
        float x = LX[i] * hx, z = LZ[i] * hz;
        px[i] = cx + x * ca - z * sa; pz[i] = cz + x * sa + z * ca;
    }
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        kwall(c, rs, px[i], pz[i], px[j], pz[j], y0, y1, tw, th, mul * SH[i], 0);
    }
    if (top && rt >= 0) kquad(c, rt, kp(c, px[1], y1, pz[1]), kp(c, px[0], y1, pz[0]), kp(c, px[3], y1, pz[3]), kp(c, px[2], y1, pz[2]), mul * 1.08f, pg_v3(0, 1, 0), 0);
}
static void rod(KCtx *c, int role, PG_V3 a, PG_V3 b, float r, int n) { kprism_a(c, role, a, b, r, r, n, 1.0f, 0); }

/* ---------------------------------------------------------------- the lighthouse: reads from the whole bay */
static void kl_lighthouse(KCtx *c)
{
    float H = SZ(c, 52.0f), r = H * 0.085f, py = H * 0.05f;
    int n = c->lod == 2 ? 8 : 12, nb = c->lod == 2 ? 4 : 6;
    int ra = c->var == 1 ? KR_WALL : KR_ROOF_TILE, rb = c->var == 1 ? KR_STEEL : KR_WALL;
    kprismv(c, KR_ROCK, 0, 0, -9.0f, py, r * 3.0f, r * 1.9f, 8, 0.92f, 1);                                  /* the rock plinth */
    float yt = py + H * 0.72f, rt = r * 0.62f;
    for (int b = 0; b < nb; b++) {                                                                          /* the banded, tapering tower */
        float t0 = (float)b / (float)nb, t1 = (float)(b + 1) / (float)nb;
        kprismv(c, (b & 1) ? rb : ra, 0, 0, lerp1(py, yt, t0), lerp1(py, yt, t1), lerp1(r, rt, t0), lerp1(r, rt, t1), n, 1.0f, 0);
    }
    float g = H * 0.022f;
    kprismv(c, KR_CONC, 0, 0, yt, yt + g, rt * 1.7f, rt * 1.55f, n, 0.95f, 1);                              /* gallery slab */
    kprismv(c, KR_STEEL, 0, 0, yt + g, yt + g * 2.6f, rt * 1.62f, rt * 1.62f, n, 0.9f, 0);                  /* its rail */
    float yl = yt + g, hl = H * 0.085f;
    lamp(c, KR_GLASS, kp(c, 0, yl, 0), kp(c, 0, yl + hl, 0), rt * 0.82f, rt * 0.82f, n, 0);                 /* the lantern room, lit */
    kprismv(c, KR_ROOF_METAL, 0, 0, yl + hl, yl + hl + H * 0.07f, rt * 1.05f, rt * 0.05f, n, 1.0f, 0);      /* its roof */
    kprismv(c, KR_STEEL, 0, 0, yl + hl + H * 0.07f, yl + hl + H * 0.1f, 0.12f * r, 0.05f * r, 4, 1.0f, 0);
    if (c->lod < 2) {                                                                                       /* the keeper's house */
        float hx = r * 1.3f, hz = r * 1.7f, xh = r * 3.3f, hh = H * 0.07f;
        bx(c, KR_WALL, KR_WALL, xh, 0, hx, hz, py - 1.0f, py + hh, 5.0f, 3.0f, 0.95f);
        kroof_gable(c, KR_ROOF_TILE, KR_WALL, xh, 0, hx * 1.08f, hz * 1.08f, py + hh, hh * 0.55f, 1.0f);
    }
}

/* ---------------------------------------------------------------- the windmill: a stone tower, a tiled cap, four sails facing the road */
static void kl_windmill(KCtx *c)
{
    float s = SZ(c, 1.0f), H = 15.0f * s, r0 = 5.2f * s, r1 = 3.3f * s;
    int n = c->lod == 2 ? 6 : 8;
    kprismv(c, KR_WALL, 0, 0, -3.0f, H, r0, r1, n, 1.0f, 0);
    kprismv(c, KR_CONC, 0, 0, H, H + 0.5f * s, r1 * 1.18f, r1 * 1.18f, n, 0.9f, 1);
    kprismv(c, KR_ROOF_TILE, 0, 0, H + 0.5f * s, H + 4.6f * s, r1 * 1.12f, 0.15f * s, n, 1.0f, 0);          /* the cap */
    bx(c, KR_WALL, KR_ROOF_TILE, -r0 - 0.3f * s, 0, 0.7f * s, 1.2f * s, -1.0f, 3.2f * s, 3.0f, 3.0f, 0.95f); /* a door shed against the tower */
    float xh = -r1 - 1.5f * s, yh = H + 1.4f * s, L = 13.5f * s;
    kprism_a(c, KR_STEEL, kp(c, -r1 * 0.5f, yh, 0), kp(c, xh - 0.6f * s, yh, 0), 0.5f * s, 0.4f * s, 6, 1.0f, 1);   /* the axle */
    float a0 = 0.45f + 0.5f * kr(c, 3);
    PG_V3 face = pg_v3_sub(kp(c, -1, 0, 0), kp(c, 0, 0, 0));
    for (int k = 0; k < 4; k++) {
        float a = a0 + (float)k * PG_PI * 0.5f, dz = sinf(a), dy = cosf(a), pz = dy, py = -dz;      /* arm direction and its perpendicular, in (z, y) */
        PG_V3 h0 = kp(c, xh, yh, 0);
        PG_V3 tip = kp(c, xh, yh + dy * L, dz * L);
        kprism_a(c, KR_PLANK, h0, tip, 0.22f * s, 0.16f * s, 4, 0.9f, 0);
        if (c->lod == 2) continue;
        float t0 = 2.6f * s, t1 = L, w0 = 0.25f * s, w1 = 2.5f * s;
        PG_V3 q[4];
        float tt[4] = { t0, t1, t1, t0 }, ww[4] = { w0, w0, w1, w1 };
        for (int i = 0; i < 4; i++) q[i] = kp(c, xh - 0.05f, yh + dy * tt[i] + py * ww[i], dz * tt[i] + pz * ww[i]);
        kquad(c, KR_PLANK, q[0], q[1], q[2], q[3], 0.95f, face, 1);
    }
}

/* ---------------------------------------------------------------- the bell tower: a brick campanile with an arched belfry and a small chapel */
static void kl_belltower(KCtx *c)
{
    float H = SZ(c, 34.0f), hw = H * 0.1f;
    kskirt(c, 0, 0, hw * 1.2f, hw * 1.2f, 0.3f);
    kbox(c, KR_BRICK, KR_BRICK, 0, 0, hw, hw, 0, H, 6.0f, 6.0f, 1.0f, 15);                                    /* the shaft */
    kbox(c, KR_WALL, KR_WALL, 0, 0, hw * 1.12f, hw * 1.12f, H * 0.62f, H * 0.64f, 0, 0, 1.0f, 31);          /* a string course */
    float yb = H, hb = H * 0.2f, hb2 = hw * 0.92f;
    bx(c, KR_BRICK, KR_WALL, 0, 0, hb2, hb2, yb, yb + hb, 6.0f, 6.0f, 0.96f);                               /* the belfry */
    static const float DX[4] = { -1, 1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
    for (int i = 0; i < 4; i++) {                                                                            /* one arched, dark opening per face */
        float fx = DX[i] * (hb2 + 0.06f), fz = DZ[i] * (hb2 + 0.06f), ax = DZ[i] != 0 ? 1.0f : 0.0f, az = DX[i] != 0 ? 1.0f : 0.0f;
        float w = hb2 * 0.36f, y0 = yb + hb * 0.18f, y1 = yb + hb * 0.78f;
        PG_V3 hint = pg_v3_sub(kp(c, DX[i], 0, DZ[i]), kp(c, 0, 0, 0));
        kquad(c, KR_GLASS, kp(c, fx - ax * w, y0, fz - az * w), kp(c, fx + ax * w, y0, fz + az * w), kp(c, fx + ax * w, y1, fz + az * w), kp(c, fx - ax * w, y1, fz - az * w), 0.55f, hint, 1);
    }
    kroof_hip(c, KR_ROOF_TILE, 0, 0, hb2 * 1.12f, hb2 * 1.12f, yb + hb, H * 0.2f, 0.0f, 1.0f);              /* the pyramid roof */
    kprismv(c, KR_STEEL, 0, 0, yb + hb + H * 0.2f, yb + hb + H * 0.3f, 0.12f, 0.05f, 4, 1.0f, 0);
    if (c->lod < 2) {
        float cx = hw * 3.2f;                                                                                /* the chapel nave beside it */
        bx(c, KR_WALL, KR_WALL, cx, 0, hw * 1.7f, hw * 2.6f, 0, H * 0.24f, 6.0f, 4.0f, 0.98f);
        kroof_gable(c, KR_ROOF_TILE, KR_WALL, cx, 0, hw * 1.85f, hw * 2.75f, H * 0.24f, H * 0.12f, 1.0f);
    }
}

/* ---------------------------------------------------------------- the cement works: stack, kiln, cyclone tower, silos, conveyor */
static void kl_cementworks(KCtx *c)
{
    float H = SZ(c, 96.0f), r = H * 0.045f;
    int n = c->lod == 2 ? 8 : 12;
    float yb = H * 0.74f;
    kprismv(c, KR_CONC, 0, 0, -3.0f, yb, r * 1.25f, r * 0.82f, n, 1.0f, 0);                                  /* the stack: concrete, then red and white bands */
    for (int b = 0; b < 4; b++) {
        float t0 = (float)b / 4.0f, t1 = (float)(b + 1) / 4.0f;
        kprismv(c, (b & 1) ? KR_WALL : KR_ROOF_TILE, 0, 0, lerp1(yb, H, t0), lerp1(yb, H, t1), lerp1(r * 0.82f, r * 0.7f, t0), lerp1(r * 0.82f, r * 0.7f, t1), n, 1.0f, b == 3);
    }
    float x1 = r * 7.5f;
    bx(c, KR_STEEL, KR_STEEL, x1, 0, 1.4f, 1.4f, 0, H * 0.46f, 4.0f, 6.0f, 0.9f);                           /* cyclone tower: a core with floors and cones */
    for (int f = 0; f < 4; f++) {
        float y = H * (0.12f + 0.11f * (float)f);
        bx(c, KR_CONC, KR_CONC, x1, 0, 5.0f, 5.0f, y, y + 1.0f, 0, 0, 0.9f);
        if (c->lod < 2) kprismv(c, KR_STEEL, x1 + (f & 1 ? 2.8f : -2.8f), (f & 2) ? 2.8f : -2.8f, y + 1.0f, y + 1.0f + H * 0.07f, 1.6f, 0.35f, 8, 1.0f, 0);
    }
    for (int i = 0; i < 4; i++) rod(c, KR_STEEL, kp(c, x1 + (i & 1 ? 5.0f : -5.0f), 0, (i & 2) ? 5.0f : -5.0f), kp(c, x1 + (i & 1 ? 5.0f : -5.0f), H * 0.46f, (i & 2) ? 5.0f : -5.0f), 0.28f, 4);
    kprism_a(c, KR_STEEL, kp(c, x1 + 15.0f, H * 0.09f, -34.0f), kp(c, x1 + 15.0f, H * 0.075f, 22.0f), 3.8f, 3.8f, 10, 0.88f, 1);   /* the rotary kiln */
    bx(c, KR_CONC, KR_CONC, x1 + 15.0f, -24.0f, 3.0f, 2.2f, 0, H * 0.075f, 0, 0, 0.9f);
    bx(c, KR_CONC, KR_CONC, x1 + 15.0f, 6.0f, 3.0f, 2.2f, 0, H * 0.08f, 0, 0, 0.9f);
    for (int i = 0; i < 4; i++) {                                                                            /* the silos */
        float z = -26.0f + (float)i * 14.5f, hs = 24.0f + (float)(i & 1) * 6.0f;
        kprismv(c, KR_TANK, x1 + 40.0f, z, -2.0f, hs, 6.2f, 6.2f, n, 1.0f, 0);
        kprismv(c, KR_ROOF_METAL, x1 + 40.0f, z, hs, hs + 4.0f, 6.4f, 1.0f, n, 0.95f, 0);
    }
    kprism_a(c, KR_STEEL, kp(c, x1 + 7.0f, H * 0.4f, 0), kp(c, x1 + 38.0f, 29.0f, -6.0f), 1.5f, 1.5f, 4, 0.9f, 0);   /* the conveyor gallery */
    if (c->lod < 2) bx(c, KR_HAZARD, KR_ROOF_FLAT, x1 + 16.0f, 40.0f, 10.0f, 7.0f, 0, 12.0f, 6.0f, 6.0f, 0.95f);       /* the packing shed */
}

/* ---------------------------------------------------------------- the excavator: a giant mining shovel, boom raised over the pit */
static void kl_excavator(KCtx *c)
{
    float s = SZ(c, 1.0f);
    int paint = KR_HAZARD;
    for (int k = 0; k < 2; k++) {                                                                            /* the two crawler tracks */
        float z = (k ? 4.4f : -4.4f) * s;
        bx(c, KR_STEEL, KR_STEEL, 0, z, 6.2f * s, 1.5f * s, 0.2f, 3.2f * s, 6.0f, 3.0f, 0.78f);
        if (c->lod < 2) {
            kprism_a(c, KR_POLE, kp(c, -6.2f * s, 1.6f * s, z - 1.6f * s), kp(c, -6.2f * s, 1.6f * s, z + 1.6f * s), 1.6f * s, 1.6f * s, 8, 0.7f, 1);
            kprism_a(c, KR_POLE, kp(c, 6.2f * s, 1.6f * s, z - 1.6f * s), kp(c, 6.2f * s, 1.6f * s, z + 1.6f * s), 1.6f * s, 1.6f * s, 8, 0.7f, 1);
        }
    }
    bx(c, KR_STEEL, KR_STEEL, 0, 0, 4.0f * s, 3.4f * s, 1.5f * s, 3.6f * s, 6.0f, 3.0f, 0.7f);              /* the undercarriage */
    bx(c, paint, paint, 1.5f * s, 0, 5.2f * s, 4.6f * s, 3.6f * s, 8.4f * s, 6.0f, 5.0f, 1.0f);             /* the house */
    bx(c, paint, paint, 8.0f * s, 0, 2.4f * s, 4.4f * s, 3.6f * s, 7.4f * s, 6.0f, 5.0f, 0.92f);            /* the counterweight, behind */
    bx(c, paint, KR_STEEL, -2.4f * s, -2.4f * s, 2.0f * s, 1.9f * s, 8.4f * s, 12.0f * s, 4.0f, 4.0f, 1.0f);   /* the cab on the front corner */
    kwall(c, KR_CARCAB, -4.41f * s, -0.5f * s, -4.41f * s, -4.3f * s, 9.2f * s, 11.4f * s, 0, 0, 1.0f, 0);
    float bz = 1.2f * s;                                                                                     /* boom, stick and bucket toward the road */
    PG_V3 p0 = kp(c, -3.0f * s, 6.0f * s, bz), p1 = kp(c, -16.0f * s, 15.5f * s, bz), p2 = kp(c, -24.0f * s, 6.0f * s, bz);
    PG_V3 q0 = kp(c, -3.0f * s, 6.0f * s, -bz), q1 = kp(c, -16.0f * s, 15.5f * s, -bz), q2 = kp(c, -24.0f * s, 6.0f * s, -bz);
    kprism_a(c, paint, p0, p1, 1.1f * s, 0.8f * s, 6, 1.0f, 0);
    kprism_a(c, paint, q0, q1, 1.1f * s, 0.8f * s, 6, 1.0f, 0);
    kprism_a(c, KR_STEEL, p1, p2, 0.7f * s, 0.7f * s, 6, 0.9f, 0);
    kprism_a(c, KR_STEEL, q1, q2, 0.7f * s, 0.7f * s, 6, 0.9f, 0);
    kprism_a(c, KR_STEEL, kp(c, -6.0f * s, 5.0f * s, 0), kp(c, -15.0f * s, 12.5f * s, 0), 0.45f * s, 0.45f * s, 5, 0.8f, 0);   /* hydraulic ram */
    bx(c, KR_STEEL, KR_STEEL, -24.8f * s, 0, 1.6f * s, 3.4f * s, 2.0f * s, 6.4f * s, 4.0f, 4.0f, 0.75f);    /* the bucket */
    if (c->lod < 2) for (int i = 0; i < 4; i++) bx(c, KR_POLE, KR_POLE, -26.6f * s, (-2.4f + 1.6f * (float)i) * s, 0.5f * s, 0.25f * s, 1.2f * s, 2.2f * s, 0, 0, 0.7f);
}

/* ---------------------------------------------------------------- the canal lock: stone chamber, water, mitre gates, balance beams, cottage */
static void kl_lock(KCtx *c)
{
    float s = SZ(c, 1.0f), cl = 22.0f * s, cw = 4.4f * s, x = 14.0f * s, wh = 2.6f * s;
    kskirt(c, x, 0, cw + 3.0f * s, cl + 3.0f * s, wh);
    for (int k = 0; k < 2; k++) {                                                                            /* the two chamber walls, with timber coping */
        float xx = x + (k ? cw + 1.6f * s : -cw - 1.6f * s);
        bx(c, KR_BRICK, KR_PLANK, xx, 0, 1.6f * s, cl, -1.5f, wh, 6.0f, 3.0f, 0.95f);
    }
    PG_V3 w0 = kp(c, x - cw, wh * 0.28f, -cl), w1 = kp(c, x - cw, wh * 0.28f, cl), w2 = kp(c, x + cw, wh * 0.28f, cl), w3 = kp(c, x + cw, wh * 0.28f, -cl);
    kquad(c, KR_WATER, w0, w1, w2, w3, 1.1f, pg_v3(0, 1, 0), 0);                                              /* the water */
    for (int e = 0; e < 2; e++) {                                                                            /* a pair of mitre gate leaves at each end */
        float z = e ? cl : -cl, dz = e ? -1.0f : 1.0f;
        for (int k = 0; k < 2; k++) {
            float side = k ? 1.0f : -1.0f, hl = cw * 0.56f;
            rbox(c, KR_PLANK, KR_PLANK, x + side * cw * 0.5f, z + dz * 1.4f * s, hl, 0.28f * s, -0.8f, wh + 0.9f * s, -side * dz * 0.42f, 0, 0, 0.88f, 1);
            if (c->lod < 2) kprism_a(c, KR_PLANK, kp(c, x + side * cw * 0.95f, wh + 0.7f * s, z + dz * 1.0f * s), kp(c, x + side * (cw + 6.0f * s), wh + 1.0f * s, z + dz * (1.0f + 5.0f) * s), 0.2f * s, 0.15f * s, 4, 0.85f, 0);   /* balance beam */
        }
    }
    if (c->lod < 2) {
        float hx = x + cw + 9.0f * s;                                                                        /* the lock keeper's cottage */
        bx(c, KR_BRICK, KR_BRICK, hx, -cl * 0.35f, 4.2f * s, 5.0f * s, 0, 4.4f * s, 5.0f, 3.0f, 0.97f);
        kroof_gable(c, KR_ROOF_TILE, KR_BRICK, hx, -cl * 0.35f, 4.7f * s, 5.5f * s, 4.4f * s, 2.4f * s, 1.0f);
        bx(c, KR_BRICK, KR_CONC, hx + 2.0f * s, -cl * 0.35f + 2.0f * s, 0.6f * s, 0.6f * s, 4.4f * s, 8.0f * s, 3.0f, 3.0f, 0.95f);
        for (int k = 0; k < 2; k++) {                                                                        /* two lit windows towards the road */
            float zc = -cl * 0.35f + (k ? 2.6f : -2.6f) * s;
            lamp(c, KR_GLASS, kp(c, hx - 4.25f * s, 2.3f * s, zc), kp(c, hx - 4.05f * s, 2.3f * s, zc), 0.95f * s, 0.95f * s, 4, 1);
        }
        for (int k = 0; k < 4; k++) {                                                                        /* lantern posts along the chamber, bright heads */
            float zz = -cl + (float)k * cl * 0.66f, xx = x - cw - 3.6f * s;
            rod(c, KR_STEEL, kp(c, xx, wh - 1.0f, zz), kp(c, xx, wh + 4.6f * s, zz), 0.16f * s, 5);
            lamp(c, KR_GLASS, kp(c, xx, wh + 4.6f * s, zz), kp(c, xx, wh + 5.6f * s, zz), 0.5f * s, 0.3f * s, 6, 1);
        }
    }
}

/* ---------------------------------------------------------------- the canal mill: brick mill house, hoist gable, chimney, water wheel */
static void kl_mill(KCtx *c)
{
    float s = SZ(c, 1.0f), hx = 8.5f * s, hz = 12.0f * s, h = 15.0f * s, x = 12.0f * s;
    kskirt(c, x, 0, hx + 1.0f, hz + 1.0f, 0.4f);
    bx(c, KR_FAC1, KR_FAC1, x, 0, hx, hz, 0, h, 8.0f, 4.0f, 1.0f);                                          /* the mill house: brick with windows */
    kroof_gable(c, KR_ROOF_TILE, KR_FAC1, x, 0, hx * 1.06f, hz * 1.06f, h, h * 0.36f, 1.0f);
    bx(c, KR_PLANK, KR_ROOF_TILE, x - hx * 0.4f, hz * 0.1f, 2.2f * s, 2.2f * s, h * 0.58f, h * 1.12f, 3.0f, 3.0f, 0.95f);     /* the hoist gable */
    kroof_gable(c, KR_ROOF_TILE, KR_PLANK, x - hx * 0.4f - 0.3f * s, hz * 0.1f, 2.5f * s, 2.5f * s, h * 1.12f, 2.2f * s, 1.0f);
    kprismv(c, KR_BRICK, x + hx * 0.3f, -hz * 0.55f, h * 0.6f, h * 1.9f, 1.3f * s, 0.9f * s, 8, 0.95f, 0);   /* the chimney */
    float wr = 6.4f * s, wx = x - hx - 1.4f * s;                                                             /* the water wheel on the road side */
    kprism_a(c, KR_PLANK, kp(c, wx, wr + 0.2f, -2.4f * s), kp(c, wx, wr + 0.2f, 2.4f * s), wr, wr, c->lod == 2 ? 8 : 14, 0.9f, 1);
    kprism_a(c, KR_STEEL, kp(c, wx, wr + 0.2f, -3.6f * s), kp(c, wx, wr + 0.2f, 3.6f * s), 0.5f * s, 0.5f * s, 6, 0.85f, 1);
    if (c->lod < 2) {
        for (int k = 0; k < 8; k++) {                                                                        /* the paddles around the rim */
            float aa = (float)k * PG_PI / 4.0f, ya = wr + 0.2f + sinf(aa) * wr, xa = wx + cosf(aa) * wr;
            bx(c, KR_PLANK, KR_PLANK, xa, 0, 0.35f * s, 2.4f * s, ya - 0.35f * s, ya + 0.35f * s, 0, 0, 0.8f);
        }
    }
    if (c->lod < 2) bx(c, KR_BRICK, KR_ROOF_TILE, x + hx + 4.5f * s, hz * 0.4f, 3.6f * s, 4.5f * s, 0, 4.2f * s, 5.0f, 3.0f, 0.97f);   /* a store */
    for (int f = 0; f < 3; f++)                                                                              /* lit windows up the road face */
        for (int k = 0; k < 3; k++) {
            float zc = (float)(k - 1) * hz * 0.55f, yc = h * (0.2f + 0.26f * (float)f);
            if (f == 0 && k == 1) continue;
            lamp(c, KR_GLASS, kp(c, x - hx - 0.1f, yc, zc), kp(c, x - hx + 0.1f, yc, zc), 1.0f * s, 1.0f * s, 4, 1);
        }
}

/* ---------------------------------------------------------------- the stack interchange: four crossing decks on piers and loop ramps */
static void kl_stack(KCtx *c)
{
    float L = SZ(c, 230.0f), hl = L * 0.5f, hw = 9.0f;
    static const float YAW[4] = { 0.0f, 0.785f, 1.571f, 2.356f }, LV[4] = { 14.0f, 29.0f, 44.0f, 59.0f }, LEN[4] = { 1.0f, 0.92f, 1.0f, 0.88f };
    for (int d = 0; d < 4; d++) {
        float l = hl * LEN[d], h = LV[d], yw = YAW[d] + 0.12f * (kr(c, d) - 0.5f);
        rbox(c, KR_CONC, KR_ASPHALT, 0, 0, l, hw, h - 2.4f, h, yw, 30.0f, 2.4f, 1.0f, 1);
        for (int k = 0; k < 2; k++) {
            float z = (k ? 1.0f : -1.0f) * (hw - 0.45f);
            rbox(c, KR_NEON1, KR_CONC, -z * sinf(yw), z * cosf(yw), l, 0.45f, h, h + 1.6f, yw, 32.0f, 1.6f, 2.4f, 1);   /* a lit fascia: the deck edges read at night */
        }
        float ca = cosf(yw), sa = sinf(yw);
        for (int k = 0; k < 2; k++) {                                                                        /* glowing lamp rails along both deck edges, and a lit sign bar: the stack reads at night */
            float z = (k ? 1.0f : -1.0f) * (hw - 0.5f), t0 = -0.96f * l, t1 = 0.96f * l;
            int role = (d + k) & 1 ? KR_NEON1 : KR_NEON2;
            lamp(c, role, kp(c, -z * sa + t0 * ca, h + 1.1f, z * ca + t0 * sa), kp(c, -z * sa + t1 * ca, h + 1.1f, z * ca + t1 * sa), 0.9f, 0.9f, 4, 1);
            float tt = (k ? 0.42f : -0.3f) * l, tl = 0.18f * l;
            lamp(c, KR_NEON3, kp(c, -z * sa + (tt - tl) * ca, h + 6.0f, z * ca + (tt - tl) * sa), kp(c, -z * sa + (tt + tl) * ca, h + 6.0f, z * ca + (tt + tl) * sa), 2.0f, 2.0f, 4, 1);
        }
        for (int k = 0; k < 2; k++) {                                                                        /* two piers per deck */
            float t = (k ? 0.62f : -0.62f) * l;
            kprismv(c, KR_CONC, t * ca, t * sa, -6.0f, h - 2.4f, 2.0f, 1.7f, 6, 0.9f, 0);
        }
    }
    kprismv(c, KR_CONC, 0, 0, -6.0f, LV[3], 4.4f, 3.4f, 8, 0.92f, 0);                                       /* the central column the decks cross on */
    if (c->lod == 2) return;
    for (int r = 0; r < 2; r++) {                                                                            /* two climbing loop ramps */
        float cx = (r ? -1.0f : 1.0f) * L * 0.34f, cz = (r ? 1.0f : -1.0f) * L * 0.34f, rad = L * 0.2f;
        int ns = 8;
        for (int i = 0; i < ns; i++) {
            float a = (float)i / (float)ns * 4.7f + (r ? 3.14f : 0.0f), a2 = a + 0.5f * 4.7f / (float)ns;
            float h = lerp1(LV[0], LV[2], ((float)i + 0.5f) / (float)ns);
            float px = cx + cosf(a2) * rad, pz = cz + sinf(a2) * rad;
            rbox(c, KR_CONC, KR_ASPHALT, px, pz, rad * 4.7f / (float)ns * 0.56f, 4.2f, h - 1.8f, h, a2 + 1.5708f, 12.0f, 1.8f, 0.96f, 1);
            if ((i & 1) == 0) kprismv(c, KR_CONC, px, pz, -6.0f, h - 1.8f, 1.4f, 1.2f, 6, 0.9f, 0);
        }
    }
}

static const KPropDef KL[KPX_LAND_SPAN] = {
    [KPL_LIGHTHOUSE - KPX_LAND0] = { "l-lighthouse", kl_lighthouse, 30, 0 },
    [KPL_WINDMILL - KPX_LAND0] = { "l-windmill", kl_windmill, 16, 0 },
    [KPL_BELLTOWER - KPX_LAND0] = { "l-belltower", kl_belltower, 16, 0 },
    [KPL_CEMENTWORKS - KPX_LAND0] = { "l-cementworks", kl_cementworks, 60, 0 },
    [KPL_EXCAVATOR - KPX_LAND0] = { "l-excavator", kl_excavator, 28, 0 },
    [KPL_LOCK - KPX_LAND0] = { "l-lock", kl_lock, 30, 0 },
    [KPL_MILL - KPX_LAND0] = { "l-mill", kl_mill, 20, 0 },
    [KPL_STACK - KPX_LAND0] = { "l-stack", kl_stack, 90, 0 },
};
static const KPropDef *kitx_land(int id)
{
    int k = id - KPX_LAND0;
    if (k < 0 || k >= KPX_LAND_SPAN || !KL[k].build) return NULL;
    return &KL[k];
}
KIT_EXT(ext_land, KPX_LAND0, KPX_LAND_SPAN, kitx_land);

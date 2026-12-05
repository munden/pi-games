/* world_kit_more.c - round-two builders of the prop kit: industry, airfield, farm, leisure, extreme nature, tunnel portals, rail.
 * Local frame as everywhere in the kit: x away from the road (road face of a building at x = 0), y up, z along the route.  p0 is a size
 * parameter (see the README catalogue); 0 = default.  Props marked RF_ROAD stand at the road centre line (rules with side = RS_MEDIAN):
 * their local x runs across the road and c->rd is the half road width.  Nothing here allocates. */
#include "world_kit.h"

static float sz(const KCtx *c, float def) { return c->p0 > 0.05f ? c->p0 : def; }
static void box(KCtx *c, int role, float cx, float cz, float hx, float hz, float y0, float y1, float mul)
{
    kbox(c, role, role, cx, cz, hx, hz, y0, y1, 0, 0, mul, 1 | 2 | 4 | 8 | 16);
}
static void rod(KCtx *c, int role, PG_V3 a, PG_V3 b, float r, int n) { kprism_a(c, role, a, b, r, r, n, 1.0f, 0); }

/* ---------------------------------------------------------------- industry */
void kx_hangar(KCtx *c)
{
    float hx = 13.0f, hz = 18.0f, h = 8.0f;
    kbox(c, KR_STEEL, -1, hx, 0, hx, hz, 0, h, 8, 8, 1.0f, 1 | 2 | 4 | 8);
    kroof_gable(c, KR_ROOF_METAL, KR_STEEL, hx, 0, hx + 0.6f, hz + 0.4f, h, 3.4f, 1.0f);
    BR_UV u = KU(KR_GLASS); (void)u;
    kwall(c, KR_GLASS, -0.15f, 9.0f, -0.15f, -9.0f, 0.0f, 6.2f, 0, 0, 0.55f, 1);                /* the big door, dark glass */
    kwall(c, KR_HAZARD, -0.2f, 9.5f, -0.2f, -9.5f, 6.2f, 7.2f, 6.0f, 1.0f, 1.0f, 1);
    if (c->lod == 0) { box(c, KR_CONC, hx, hz + 3.0f, 5.0f, 3.0f, 0, 3.4f, 0.95f); }
}
void kx_tank(KCtx *c)
{
    int n = c->lod == 0 ? 16 : 10;
    static const float tr[3] = { 8.8f, 8.8f, 11.0f }, th[3] = { 11.5f, 11.5f, 14.5f };
    static const float tx[3] = { 10.5f, 10.5f, 30.0f }, tz[3] = { -12.0f, 12.0f, 0.0f };
    int cnt = c->lod == 0 ? 3 : 2;
    for (int i = 0; i < cnt; i++) {
        float r = tr[i], h = th[i];
        kprismv(c, KR_TANK, tx[i], tz[i], 0, h * 0.5f, r, r, n, 1.0f, 0);
        kprismv(c, KR_TANK, tx[i], tz[i], h * 0.5f, h, r, r, n, 0.86f, 0);                       /* a darker upper course: the shell reads as rings */
        kprismv(c, KR_STEEL, tx[i], tz[i], h * 0.5f - 0.25f, h * 0.5f + 0.25f, r + 0.25f, r + 0.25f, n, 0.8f, 0);
        if (c->lod < 2) kprismv(c, KR_STEEL, tx[i], tz[i], h, h + (i == 2 ? 2.6f : 1.2f), r + 0.2f, i == 2 ? r * 0.15f : r * 0.9f, n, 0.92f, 1);   /* domed or floating roof */
        if (c->lod == 0) {
            rod(c, KR_POLE, kp(c, tx[i] - r, 0.4f, tz[i]), kp(c, tx[i] - r * 0.7f, h, tz[i] + r * 0.7f), 0.14f, 3);   /* the stair */
            kprismv(c, KR_STEEL, tx[i] + r * 0.2f, tz[i] - r * 0.3f, h + 1.0f, h + 1.8f, 0.5f, 0.5f, 6, 0.9f, 1);
        }
    }
    if (c->lod == 0) rod(c, KR_STEEL, kp(c, 10.5f, 2.2f, -4.0f), kp(c, 10.5f, 2.2f, 4.0f), 0.35f, 4);
}
void kx_piperack(KCtx *c)
{
    float L = sz(c, 30.0f);
    int posts = (int)(L / 6.0f) + 1;
    for (int i = 0; i < posts; i++) {
        float z = -L * 0.5f + (float)i * 6.0f;
        kbox(c, KR_STEEL, KR_STEEL, 3.0f, z, 0.25f, 0.25f, 0, 5.6f, 0, 0, 1.0f, c->lod == 0 ? 15 : 5);
        if (c->lod == 0) kbox(c, KR_STEEL, KR_STEEL, 3.0f, z, 1.3f, 0.2f, 5.0f, 5.4f, 0, 0, 0.9f, 1 | 2 | 16);
    }
    for (int k = 0; k < 3; k++) rod(c, k == 1 ? KR_CONT1 : KR_STEEL, kp(c, 2.2f + 0.9f * (float)k, 5.9f, -L * 0.5f), kp(c, 2.2f + 0.9f * (float)k, 5.9f, L * 0.5f), 0.3f, c->lod == 0 ? 5 : 3);
    if (c->lod == 0) rod(c, KR_HAZARD, kp(c, 4.2f, 5.6f, -L * 0.5f), kp(c, 4.2f, 5.6f, L * 0.5f), 0.22f, 4);
}
void kx_column(KCtx *c)
{
    int n = c->lod == 0 ? 10 : 6;
    kprismv(c, KR_TANK, 7.0f, 0, 0, sz(c, 1.0f) * 28.0f, 2.0f, 1.6f, n, 1.0f, 1);
    kprismv(c, KR_TANK, 12.0f, 3.0f, 0, 19.0f, 1.5f, 1.3f, n, 0.95f, 1);
    if (c->lod == 0) {
        box(c, KR_STEEL, 12.0f, -4.0f, 4.0f, 2.5f, 0, 6.0f, 0.9f);
        for (int k = 0; k < 4; k++) kprismv(c, KR_STEEL, 7.0f, 0, 5.0f + 6.0f * (float)k, 5.4f + 6.0f * (float)k, 2.5f, 2.5f, n, 0.85f, 0);
        rod(c, KR_STEEL, kp(c, 7.0f, 20.0f, 0), kp(c, 12.0f, 14.0f, 3.0f), 0.25f, 4);
    }
}
void kx_flare(KCtx *c)
{
    float S = c->scale > 0.01f ? c->scale : 1.0f, h = sz(c, 34.0f) * S;
    kprismv(c, KR_STEEL, 0, 0, 0, h, 0.5f * S, 0.3f * S, c->lod == 0 ? 6 : 4, 1.0f, 0);
    BR_UV u = KU(KR_LAVA);
    float t[6] = { u.u0, u.v1, u.u1, u.v1, 0.5f * (u.u0 + u.u1), u.v0 };
    PG_Color col = pg_rgb(255, 255, 255);
    for (int k = 0; k < 3; k++) {                       /* a flame: three crossed bright tongues, unlit so it reads as glow */
        float a = PG_PI / 3.0f * (float)k + 0.4f, dx = cosf(a) * 2.4f * S, dz = sinf(a) * 2.4f * S;
        PG_V3 hint = pg_v3_sub(kp(c, dz, 0, -dx), kp(c, 0, 0, 0));
        br_mb_tri(kmb(c, KR_LAVA), kp(c, -dx, h, -dz), kp(c, dx, h, dz), kp(c, 0.3f, h + 10.0f * S, 0), t, col, &hint, 1);
    }
}
void kx_lighttower(KCtx *c)
{
    float h = sz(c, 22.0f);
    kprismv(c, KR_POLE, 0, 0, 0, h, 0.3f, 0.2f, c->lod == 0 ? 6 : 4, 1.0f, 0);
    box(c, KR_NEON1, 0, 0, 1.6f, 0.3f, h, h + 1.3f, 1.2f);
    if (c->lod == 0) box(c, KR_STEEL, 0, 0, 0.4f, 0.4f, 0, 1.0f, 0.9f);
}
void kx_reefers(KCtx *c)
{
    int levels = c->p0 > 2.0f ? (int)c->p0 : 4, slots = 5;
    float cl = 6.0f, ch = 2.6f, cw = 2.5f;
    for (int row = 0; row < (c->lod == 2 ? 1 : 2); row++) {
        float x0 = (float)row * (cw + 0.3f) + 2.5f;
        for (int lv = 0; lv < (c->lod == 0 ? levels : 0); lv++)
            for (int sl = 0; sl < slots; sl++) {
                int role = KR_CONT0 + (int)(kr(c, 3 + lv * 5 + sl + row * 31) * 2.999f);
                float z0 = (float)sl * cl - cl * 2.5f;
                kwall(c, role, x0, z0 + cl, x0, z0, (float)lv * ch, (float)(lv + 1) * ch, 0, 0, 0.9f - 0.04f * (float)row, 0);
            }
        kbox(c, KR_CONT0 + row, KR_CONT1, x0 + cw * 0.5f, 0, cw * 0.5f, cl * 2.5f, 0, (float)levels * ch, 0, 0, 0.84f, 4 | 8 | 16);
    }
}
void kx_grainelev(KCtx *c)
{
    int n = c->lod == 0 ? 10 : 7;
    for (int i = 0; i < 3; i++) kprismv(c, KR_CONC, 9.0f, -7.0f + 7.0f * (float)i, 0, 17.0f, 3.4f, 3.4f, n, 1.0f, 1);
    box(c, KR_CONC, 15.0f, 0, 3.0f, 3.5f, 0, 26.0f, 0.95f);
    kroof_flat(c, KR_ROOF_METAL, 15.0f, 0, 3.4f, 3.9f, 26.4f, 1.0f);
    if (c->lod == 0) rod(c, KR_STEEL, kp(c, 9.0f, 18.0f, -7.0f), kp(c, 15.0f, 26.0f, 0), 0.4f, 4);
}
void kx_ctower(KCtx *c)
{
    /* a hyperbolic cooling tower: wide base, narrow waist, flared lip, rim of lamps and a steam cap */
    static const float R[7] = { 14.0f, 11.8f, 10.0f, 9.0f, 9.2f, 10.4f, 11.6f }, Y[7] = { 0, 6.0f, 12.0f, 18.0f, 24.0f, 30.0f, 36.0f };
    int n = c->lod == 0 ? 16 : c->lod == 1 ? 11 : 7, segs = c->lod == 2 ? 3 : 6;
    float S = c->scale > 0.01f ? c->scale : 1.0f, cx = 17.0f * S;
    if (c->lod == 2) {
        kprismv(c, KR_CONC, cx, 0, 0, 18.0f * S, R[0] * S, R[3] * S, n, 1.0f, 0);
        kprismv(c, KR_CONC, cx, 0, 18.0f * S, 36.0f * S, R[3] * S, R[6] * S, n, 0.95f, 1);
        return;
    }
    for (int i = 0; i < segs; i++) kprismv(c, KR_CONC, cx, 0, Y[i] * S, Y[i + 1] * S, R[i] * S, R[i + 1] * S, n, i & 1 ? 0.9f : 1.0f, i == segs - 1);
    kprismv(c, KR_STEEL, cx, 0, 35.6f * S, 37.0f * S, (R[6] + 0.3f) * S, (R[6] + 0.3f) * S, n, 0.85f, 1);               /* the lip */
    kprismv(c, KR_CONC, cx, 0, -0.4f, 2.0f * S, (R[0] + 0.5f) * S, (R[0] + 0.3f) * S, n, 0.8f, 0);                  /* plinth */
    if (c->lod == 0) {
        for (int k = 0; k < 4; k++) {                                                               /* inlet arches and lit slots at the foot */
            float a = (float)k * PG_PI * 0.5f - 0.7854f;
            box(c, KR_GLASS, cx + cosf(a) * (R[0] - 0.4f) * S, sinf(a) * (R[0] - 0.4f) * S, 0.9f * S, 0.9f * S, 0.4f, 3.2f * S, 0.7f);
        }
        rod(c, KR_STEEL, kp(c, cx, 37.0f * S, 0), kp(c, cx, 44.0f * S, 0), 0.15f, 3);
    }
}
void kx_mast(KCtx *c)
{
    float h = sz(c, 60.0f), b = 2.6f;
    PG_V3 foot[3] = { kp(c, 0, 0, b), kp(c, -b * 0.87f, 0, -b * 0.5f), kp(c, b * 0.87f, 0, -b * 0.5f) };
    PG_V3 top = kp(c, 0, h, 0);
    if (c->lod == 2) { kprismv(c, KR_STEEL, 0, 0, 0, h, 0.9f, 0.3f, 3, 1.0f, 0); return; }
    for (int i = 0; i < 3; i++) kprism_a(c, KR_STEEL, foot[i], kp(c, 0, h, 0), 0.22f, 0.12f, 3, 1.0f, 0);
    if (c->lod == 0)
        for (int lv = 1; lv < 5; lv++) {
            float f = (float)lv / 5.0f, y = h * f, r = b * (1.0f - f) + 0.2f;
            PG_V3 p0 = kp(c, 0, y, r), p1 = kp(c, -r * 0.87f, y, -r * 0.5f), p2 = kp(c, r * 0.87f, y, -r * 0.5f);
            rod(c, lv & 1 ? KR_HAZARD : KR_STEEL, p0, p1, 0.1f, 3); rod(c, KR_STEEL, p1, p2, 0.1f, 3); rod(c, KR_STEEL, p2, p0, 0.1f, 3);
        }
    (void)top;
    box(c, KR_NEON0, 0, 0, 0.5f, 0.5f, h, h + 0.8f, 1.2f);
}
void kx_ferris(KCtx *c)
{
    float R = sz(c, 15.0f), cy = R + 3.0f, cx = 10.0f;
    int seg = c->lod == 0 ? 16 : 10;
    for (int i = 0; i < seg; i++) {
        float a0 = PG_TAU * (float)i / (float)seg, a1 = PG_TAU * (float)(i + 1) / (float)seg;
        PG_V3 p0 = kp(c, cx, cy + sinf(a0) * R, cosf(a0) * R), p1 = kp(c, cx, cy + sinf(a1) * R, cosf(a1) * R);
        rod(c, KR_STEEL, p0, p1, 0.32f, 3);
        if (c->lod == 0 && (i & 1) == 0) {
            rod(c, KR_POLE, kp(c, cx, cy, 0), p0, 0.12f, 3);
            PG_V3 g = kp(c, cx + 1.2f, cy + sinf(a0) * R - 1.6f, cosf(a0) * R);
            kprism_a(c, KR_NEON0 + (i / 2) % 4, g, pg_v3_add(g, pg_v3(0, 1.4f, 0)), 0.7f, 0.7f, 4, 1.1f, 1);
        }
    }
    rod(c, KR_STEEL, kp(c, cx, 0, -R * 0.7f), kp(c, cx, cy, 0), 0.4f, 4); rod(c, KR_STEEL, kp(c, cx, 0, R * 0.7f), kp(c, cx, cy, 0), 0.4f, 4);
    rod(c, KR_STEEL, kp(c, cx + 2.5f, 0, -R * 0.7f), kp(c, cx + 2.5f, cy, 0), 0.4f, 4); rod(c, KR_STEEL, kp(c, cx + 2.5f, 0, R * 0.7f), kp(c, cx + 2.5f, cy, 0), 0.4f, 4);
    kprism_a(c, KR_STEEL, kp(c, cx, cy, 0), kp(c, cx + 2.5f, cy, 0), 1.0f, 1.0f, 6, 1.0f, 1);
}
void kx_toll(KCtx *c)
{
    float hx = 7.0f, hz = 10.0f;
    box(c, KR_CONC, 7.0f, 0, hx, hz, 5.2f, 6.2f, 1.0f);
    for (int i = 0; i < 4; i++) kprismv(c, KR_STEEL, 7.0f + (i & 1 ? 5.5f : -5.5f), (i < 2 ? -8.0f : 8.0f), 0, 5.2f, 0.3f, 0.3f, c->lod == 0 ? 5 : 3, 1.0f, 0);
    kbox(c, KR_GLASS, KR_STEEL, 7.0f, -4.0f, 1.0f, 1.5f, 0, 2.6f, 0, 0, 0.8f, 15);
    kbox(c, KR_GLASS, KR_STEEL, 7.0f, 4.0f, 1.0f, 1.5f, 0, 2.6f, 0, 0, 0.8f, 15);
    kwall(c, KR_SIGN1, -0.1f, 9.0f, -0.1f, -9.0f, 4.2f, 6.2f, 0, 0, 1.1f, 1);
}
void kx_ship(KCtx *c)
{
    float L = sz(c, 100.0f), hl = L * 0.5f, hw = 10.0f, hh = 12.0f;
    float x = 2.0f + hw;
    kwall(c, KR_HULL, x - hw, hl, x - hw, -hl, -2.0f, hh, 24.0f, 12.0f, 1.0f, 0);
    kwall(c, KR_HULL, x + hw, -hl, x + hw, hl, -2.0f, hh, 24.0f, 12.0f, 0.7f, 0);
    kwall(c, KR_HULL, x - hw, -hl, x + hw, -hl, -2.0f, hh, 0, 0, 0.8f, 0);                      /* stern */
    PG_V3 bow = kp(c, x, hh, hl + 18.0f), a = kp(c, x - hw, hh, hl), b = kp(c, x + hw, hh, hl), w0 = kp(c, x, -2.0f, hl + 12.0f);
    float t0[6] = { 0.1f, 0.9f, 0.9f, 0.9f, 0.5f, 0.1f };
    PG_V3 hint = pg_v3(0, 1, 0);
    br_mb_tri(kmb(c, KR_HULL), a, b, bow, t0, kcol(c, 1.0f), &hint, 1);
    hint = pg_v3_sub(kp(c, 1, 0, 1), kp(c, 0, 0, 0));
    br_mb_tri(kmb(c, KR_HULL), a, kp(c, x - hw, -2.0f, hl), w0, t0, kcol(c, 0.9f), &hint, 1);
    kroof_flat(c, KR_STEEL, x, 0, hw, hl, hh, 0.9f);
    kbox(c, KR_FAC2, KR_WALL, x, -hl + 14.0f, 7.0f, 9.0f, hh, hh + 14.0f, 0, 0, 0.95f, 1 | 2 | 4 | 8 | 16);
    kprismv(c, KR_CONT1, x, -hl + 22.0f, hh + 14.0f, hh + 22.0f, 2.2f, 1.8f, c->lod == 0 ? 8 : 5, 1.0f, 1);
    int stacks = c->lod == 0 ? 6 : 3;
    for (int i = 0; i < stacks; i++)
        for (int lv = 0; lv < 3; lv++) {
            int role = KR_CONT0 + ((i + lv) % 3);
            float z = -hl + 34.0f + (float)i * 9.0f;
            kbox(c, role, role, x, z, 7.5f, 3.5f, hh + (float)lv * 2.6f, hh + (float)(lv + 1) * 2.6f, 0, 0, 0.9f, 1 | 4 | 16);
        }
}
void kx_damwall(KCtx *c)
{
    /* round 2: a dam, not a tan slab: the face is split into panels of slightly different tone (stained and sun-bleached), full-height piers between them,
     * three dark construction courses, a row of dark spill gates at the foot and a crest parapet */
    float L = 120.0f, h = sz(c, 42.0f);
    int np = c->lod == 0 ? 8 : 4;
    float pw = L / (float)np;
    for (int i = 0; i < np; i++) {
        float z0 = -L * 0.5f + pw * (float)i, z1 = z0 + pw;
        kwall(c, KR_CLIFF, 0, z1, 0, z0, -6.0f, h, pw, 12.0f, 0.64f + 0.38f * kr(c, 40 + i), 0);
    }
    kroof_flat(c, KR_CONC, 3.0f, 0, 3.0f, L * 0.5f, h, 1.0f);
    if (c->lod < 2) {
        for (int i = 0; i <= np; i++) box(c, KR_CONC, -0.6f, -L * 0.5f + pw * (float)i, 0.6f, 0.9f, -6.0f, h - 1.0f, 0.66f);
        box(c, KR_CONC, -0.45f, 0, 0.45f, L * 0.5f, h, h + 1.1f, 0.88f);
        for (int k = 0; k < 3; k++) { float y = h * (0.27f + 0.24f * (float)k); kwall(c, KR_CONC, -0.06f, L * 0.5f, -0.06f, -L * 0.5f, y, y + 1.3f, 0, 0, 0.42f, 0); }
    }
    if (c->lod == 0) for (int i = 0; i < np; i++) {
        float zc = -L * 0.5f + pw * ((float)i + 0.5f);
        kwall(c, KR_STEEL, -0.08f, zc + 2.4f, -0.08f, zc - 2.4f, 0.0f, 5.5f, 0, 0, 0.22f, 0);
        kwall(c, KR_CONC, -0.1f, zc + 2.8f, -0.1f, zc - 2.8f, 5.5f, 6.4f, 0, 0, 0.5f, 0);
        for (int k = 0; k < 2; k++) {                                          /* water stains running down from the courses: dark streaks of different length */
            float zs = zc + (k ? 4.0f : -4.2f) + (kr(c, 60 + i * 2 + k) - 0.5f) * 2.0f;
            kwall(c, KR_CONC, -0.07f, zs + 0.55f, -0.07f, zs - 0.55f, h * (0.35f + 0.3f * kr(c, 80 + i * 2 + k)), h * 0.95f, 0, 0, 0.5f, 0);
        }
    }
    if (c->lod < 2) kwall(c, KR_WATER, 5.0f, 40.0f, 5.0f, -40.0f, h - 0.5f, h + 0.1f, 0, 0, 0.8f, 1);
}
void kx_susptower(KCtx *c)
{
    float h = sz(c, 55.0f);
    box(c, KR_STEEL, 1.0f, 0, 1.3f, 2.2f, 0, h, 0.95f);
    box(c, KR_STEEL, 1.0f, 0, 1.7f, 2.6f, h, h + 3.0f, 0.85f);
    if (c->lod == 2) return;
    for (int k = -1; k <= 1; k += 2) {
        PG_V3 top = kp(c, 0.2f, h + 2.5f, 0.0f);
        rod(c, KR_STEEL, top, kp(c, 0.2f, h * 0.25f, (float)k * 70.0f), 0.28f, 3);
        rod(c, KR_STEEL, kp(c, 0.2f, h * 0.25f, (float)k * 70.0f), kp(c, 0.2f, 7.0f, (float)k * 140.0f), 0.28f, 3);
    }
    if (c->lod == 0) for (int k = 1; k <= 6; k++) for (int sdn = -1; sdn <= 1; sdn += 2) {
        float z = (float)sdn * (float)k * 9.0f, y = h + 2.5f - (h + 2.5f - h * 0.25f) * (fabsf(z) / 70.0f);
        rod(c, KR_POLE, kp(c, 0.2f, y, z), kp(c, 0.2f, 6.5f, z), 0.05f, 3);
    }
}
void kx_interchange(KCtx *c)
{
    float H = sz(c, 9.0f), L = c->lod == 2 ? 120.0f : 100.0f;
    float x0 = 6.0f;
    box(c, KR_CONC, x0 + L * 0.5f, 0, L * 0.5f, 8.0f, H, H + 1.3f, 0.9f);
    kroof_flat(c, KR_ASPHALT, x0 + L * 0.5f, 0, L * 0.5f, 7.4f, H + 1.35f, 1.0f);
    kbox(c, KR_CONC, KR_CONC, x0 + L * 0.5f, 7.9f, L * 0.5f, 0.3f, H + 1.3f, H + 2.3f, 0, 0, 0.9f, 1 | 2 | 4 | 8 | 16);
    kbox(c, KR_CONC, KR_CONC, x0 + L * 0.5f, -7.9f, L * 0.5f, 0.3f, H + 1.3f, H + 2.3f, 0, 0, 0.9f, 1 | 2 | 4 | 8 | 16);
    int posts = (int)(L / 14.0f);
    for (int i = 0; i <= posts; i++) kbox(c, KR_CONC, KR_CONC, x0 + (float)i * 14.0f, 0, 1.0f, 2.2f, 0, H, 0, 0, 0.9f, c->lod == 0 ? 15 : 5);
}
void kx_aircraft(KCtx *c)
{
    float s = sz(c, 1.0f), L = 34.0f * s, cx = 16.0f * s;
    int n = c->lod == 0 ? 8 : 5;
    kprism_a(c, KR_STEEL, kp(c, cx, 3.0f * s, -L * 0.5f), kp(c, cx, 3.3f * s, L * 0.35f), 2.2f * s, 2.3f * s, n, 1.15f, 1);
    kprism_a(c, KR_STEEL, kp(c, cx, 3.3f * s, L * 0.35f), kp(c, cx, 3.7f * s, L * 0.5f), 2.3f * s, 0.5f * s, n, 1.0f, 1);
    kprism_a(c, KR_STEEL, kp(c, cx, 3.0f * s, -L * 0.5f), kp(c, cx, 3.0f * s, -L * 0.5f - 2.0f * s), 0.4f * s, 0.2f * s, n, 1.0f, 1);
    box(c, KR_STEEL, cx, -1.0f * s, 16.0f * s, 3.0f * s, 2.5f * s, 2.8f * s, 1.0f);                  /* the wing */
    box(c, KR_LIVERY, cx, L * 0.46f, 0.3f * s, 2.0f * s, 3.8f * s, 10.0f * s, 1.0f);                  /* fin */
    box(c, KR_STEEL, cx, L * 0.46f, 6.0f * s, 1.6f * s, 4.8f * s, 5.0f * s, 1.0f);                    /* tail plane */
    if (c->lod == 0) for (int k = -1; k <= 1; k += 2) kprism_a(c, KR_POLE, kp(c, cx + (float)k * 7.0f * s, 1.8f * s, 0.2f * s), kp(c, cx + (float)k * 7.0f * s, 1.8f * s, -3.4f * s), 1.1f * s, 0.9f * s, 6, 1.0f, 1);
}
void kx_runwaylights(KCtx *c)
{
    for (int i = 0; i < 6; i++) {
        float z = ((float)i - 2.5f) * 6.0f;
        box(c, i & 1 ? KR_NEON1 : KR_NEON0, 1.5f, z, 0.25f, 0.25f, 0, 0.45f, 1.3f);
    }
    if (c->lod == 0) kroof_flat(c, KR_ASPHALT, 3.0f, 0, 4.0f, 18.0f, 0.04f, 1.0f);
}
void kx_windsock(KCtx *c)
{
    kprismv(c, KR_POLE, 0, 0, 0, 6.5f, 0.1f, 0.07f, 4, 1.0f, 0);
    kprism_a(c, KR_HAZARD, kp(c, 0, 6.2f, 0), kp(c, 0, 6.0f, 3.2f), 0.6f, 0.25f, c->lod == 0 ? 6 : 4, 1.1f, 0);
}
void kx_farmfence(KCtx *c)
{
    float L = sz(c, 12.0f);
    int posts = (int)(L / 3.0f) + 1;
    for (int i = 0; i < posts; i++) kprismv(c, KR_PLANK, 0, -L * 0.5f + (float)i * 3.0f, 0, 1.3f, 0.09f, 0.08f, 3, 1.0f, 1);
    if (c->lod < 2) { rod(c, KR_PLANK, kp(c, 0, 1.1f, -L * 0.5f), kp(c, 0, 1.1f, L * 0.5f), 0.05f, 3); rod(c, KR_PLANK, kp(c, 0, 0.65f, -L * 0.5f), kp(c, 0, 0.65f, L * 0.5f), 0.05f, 3); }
}
void kx_field(KCtx *c)
{
    float L = sz(c, 36.0f);
    kroof_flat(c, KR_FIELD, 1.0f + L * 0.5f, 0, L * 0.5f, L * 0.5f, 0.06f, 0.95f + 0.1f * kr(c, 4));
}
void kx_railtrack(KCtx *c)
{
    float L = sz(c, 30.0f);
    kroof_flat(c, KR_ASPHALT, 3.0f, 0, 2.2f, L * 0.5f, 0.1f, 0.85f);
    for (int k = -1; k <= 1; k += 2) rod(c, KR_STEEL, kp(c, 3.0f + (float)k * 0.72f, 0.25f, -L * 0.5f), kp(c, 3.0f + (float)k * 0.72f, 0.25f, L * 0.5f), 0.07f, 3);
    if (c->lod == 0) for (float z = -L * 0.5f + 0.5f; z < L * 0.5f; z += 1.5f) kbox(c, KR_PLANK, KR_PLANK, 3.0f, z, 1.2f, 0.12f, 0.1f, 0.2f, 0, 0, 0.9f, 16);
}

/* ---------------------------------------------------------------- leisure / buildings */
void kx_grandstand(KCtx *c)
{
    float hz = 20.0f;
    for (int i = 0; i < 6; i++) {
        float x = 2.0f + (float)i * 1.8f;
        kbox(c, KR_CONC, KR_FLAG, x + 0.9f, 0, 0.9f, hz, 0, 0.9f + (float)i * 0.75f, 0, 0, 0.9f, 1 | 4 | 8 | 16);
    }
    for (int k = 0; k < 4; k++) kprismv(c, KR_STEEL, 3.0f + (float)(k & 1) * 0.0f, -hz + 4.0f + (float)k * 10.5f, 0, 8.4f, 0.22f, 0.2f, 4, 1.0f, 0);
    kbox(c, KR_ROOF_METAL, KR_ROOF_METAL, 9.0f, 0, 7.0f, hz + 0.6f, 8.4f, 8.8f, 0, 0, 0.9f, 1 | 4 | 8 | 16);
    kwall(c, KR_SIGN0, 2.0f, hz, 2.0f, -hz, 7.0f, 8.4f, 0, 0, 1.0f, 1);
}
void kx_petrol(KCtx *c)
{
    box(c, KR_LIVERY, 10.0f, 0, 6.0f, 8.0f, 5.0f, 5.9f, 1.0f);
    for (int i = 0; i < 4; i++) kprismv(c, KR_POLE, 6.0f + (i & 1 ? 8.0f : 0.0f), (i < 2 ? -6.0f : 6.0f), 0, 5.0f, 0.22f, 0.2f, 4, 1.0f, 0);
    for (int i = 0; i < 2; i++) kbox(c, KR_CARBODY, KR_CARBODY, 10.0f, -3.0f + (float)i * 6.0f, 0.5f, 0.4f, 0, 1.5f, 0, 0, 1.0f, 15);
    kbox(c, KR_SHOP0, KR_ROOF_FLAT, 18.0f, 0, 3.5f, 6.0f, 0, 3.4f, 0, 0, 0.95f, 1 | 2 | 4 | 8 | 16);
    kwall(c, KR_NEON2, 4.1f, 8.0f, 4.1f, -8.0f, 5.2f, 5.8f, 0, 0, 1.2f, 1);
}
void kx_chalet(KCtx *c)
{
    float hx = 5.0f, hz = 6.0f;
    box(c, KR_PLANK, 6.0f + hx, 0, hx, hz, 0, 3.2f, 0.95f);
    kbox(c, KR_PLANK, KR_PLANK, 6.0f + hx - 0.6f, 0, hx + 0.8f, hz + 0.8f, 3.2f, 3.5f, 0, 0, 0.9f, 1 | 2 | 4 | 8);
    kroof_gable(c, KR_ROOF_METAL, KR_PLANK, 6.0f + hx, 0, hx + 1.4f, hz + 1.2f, 3.5f, 2.8f, 1.0f);
    kwall(c, KR_FAC1, 6.0f - 0.05f, 4.0f, 6.0f - 0.05f, -4.0f, 0.4f, 2.8f, 0, 0, 0.8f, 1);
    if (c->lod == 0) kbox(c, KR_PLANK, KR_PLANK, 5.0f, 0, 1.0f, 3.5f, 2.0f, 2.2f, 0, 0, 0.95f, 1 | 4 | 8 | 16);
    if (c->lod == 0) kbox(c, KR_BRICK, KR_BRICK, 6.0f + hx + 2.5f, hz - 1.4f, 0.5f, 0.5f, 3.2f, 7.0f, 0, 0, 0.9f, 15);
}
void kx_barn(KCtx *c)
{
    float hx = 7.0f, hz = 10.0f;
    kwall(c, KR_BARN, 5.0f, hz, 5.0f, -hz, 0, 5.0f, 0, 0, 1.0f, 0);
    kwall(c, KR_BARN, 5.0f + 2 * hx, -hz, 5.0f + 2 * hx, hz, 0, 5.0f, 0, 0, 0.7f, 0);
    kwall(c, KR_BARN, 5.0f, hz, 5.0f + 2 * hx, hz, 0, 5.0f, 0, 0, 0.85f, 0);
    kwall(c, KR_BARN, 5.0f + 2 * hx, -hz, 5.0f, -hz, 0, 5.0f, 0, 0, 0.8f, 0);
    kroof_gable(c, KR_ROOF_METAL, KR_BARN, 5.0f + hx, 0, hx + 0.5f, hz + 0.5f, 5.0f, 4.0f, 1.0f);
    if (c->lod == 0) kprismv(c, KR_CONC, 5.0f + 2 * hx + 3.0f, 0, 0, 12.0f, 1.6f, 1.6f, 8, 1.0f, 1);
}
void kx_archrib(KCtx *c)
{
    float span = sz(c, 60.0f), H = span * 0.34f;
    int seg = c->lod == 0 ? 10 : 6;
    PG_V3 prev = kp(c, 0.4f, 0, -span * 0.5f);
    for (int i = 1; i <= seg; i++) {
        float f = (float)i / (float)seg, z = -span * 0.5f + span * f, y = H * 4.0f * f * (1.0f - f);
        PG_V3 cur = kp(c, 0.4f, y + 0.0f, z);
        rod(c, KR_STEEL, prev, cur, 0.45f, 4);
        if (c->lod == 0 && i < seg) rod(c, KR_POLE, kp(c, 0.4f, 1.0f, z), cur, 0.07f, 3);
        prev = cur;
    }
    box(c, KR_STEEL, 0.4f, 0, 0.5f, span * 0.5f, 0.0f, 1.0f, 0.9f);
}

/* ---------------------------------------------------------------- nature */
static int ncards(const KCtx *c) { return c->lod < 2 ? 2 : 1; }
void kx_birch(KCtx *c) { float s = sz(c, 1.0f), h = (7.5f + 2.5f * kr(c, 1)) * s; kcards(c, KR_T_BIRCH, 0, 0, 0, h * 0.8f, h, kr(c, 2) * PG_PI, 0.95f + 0.1f * kr(c, 3), ncards(c)); }
void kx_jungle(KCtx *c) { float s = sz(c, 1.0f), h = (13.0f + 4.0f * kr(c, 1)) * s; kcards(c, KR_T_JUNGLE, 0, 0, 0, h * 1.1f, h, kr(c, 2) * PG_PI, 0.9f + 0.15f * kr(c, 3), ncards(c)); }
void kx_dead(KCtx *c) { float s = sz(c, 1.0f), h = (6.0f + 3.0f * kr(c, 1)) * s; kcards(c, KR_T_DEAD, 0, 0, 0, h * 0.9f, h, kr(c, 2) * PG_PI, 1.0f, ncards(c)); }
void kx_cactus(KCtx *c) { float s = sz(c, 1.0f), h = (3.5f + 2.0f * kr(c, 1)) * s; if (c->lod == 2) return; kcards(c, KR_CACTUS, 0, 0, 0, h * 0.9f, h, kr(c, 2) * PG_PI, 1.0f, 2); }
void kx_scree(KCtx *c)
{
    int n = c->lod == 0 ? 9 : c->lod == 1 ? 5 : 2;
    for (int i = 0; i < n; i++) {
        float x = 1.0f + kr(c, 10 + i) * 12.0f, z = (kr(c, 30 + i) - 0.5f) * 14.0f, r = 0.5f + 1.1f * kr(c, 50 + i);
        kprism_a(c, KR_ROCK, kp(c, x, -0.2f, z), kp(c, x + 0.1f * r, r * 0.9f, z), r * 1.2f, r * 0.45f, 4, 0.8f + 0.25f * kr(c, 70 + i), 1);
    }
}
/* the road-facing face of a butte tier, cut into short strips along the road: the kit sorts faces by their centre, and one 56 m face has its centre nearer the
 * camera than the kerb it stands behind, so it was drawn over the kerb and barrier.  Short strips sort correctly. */
static void cw_face(KCtx *c, float x, float zc, float hz, float y0, float y1, float tw, float th, float mul, int nseg)
{
    float dz = 2.0f * hz / (float)nseg;
    for (int i = 0; i < nseg; i++) {
        float za = zc - hz + dz * (float)i;
        kwall(c, KR_CANYON, x, za + dz, x, za, y0, y1, tw, th, mul, 0);
    }
}
void kx_canyonwall(KCtx *c)
{
    /* round 3/4: a stepped butte with thickness, behind the barrier (the rules set 8 m of ground between barrier and rock; the front plane never moves toward
     * the road).  Tier heights, set-backs, lengths and the strata offset change per piece so neighbours never line up into one ledge. */
    float L = 50.0f + 12.0f * kr(c, 8), h = sz(c, 34.0f);
    {   /* a straight piece beside a bend: the road swings toward (or away from) its front plane along its length.  Push the whole piece out by the
         * worst approach so that the rock keeps its 8 m of ground from the barrier at every point of the road, not only at the middle. */
        BR_TrackPoint t0;
        br_track_at(c->s, &t0);
        float m = 0.0f;
        for (int k = -4; k <= 4; k++) {
            BR_TrackPoint tk;
            br_track_at(c->s + (float)k * (L * 0.5f + 6.0f) / 4.0f * (kr(c, 99) > 2.0f ? -1.0f : 1.0f), &tk);
            float lat = (tk.pos.x - t0.pos.x) * c->U.x + (tk.pos.z - t0.pos.z) * c->U.z;
            if (lat > m) m = lat;
        }
        if (m > 0.0f) c->o = pg_v3_add(c->o, pg_v3_scale(c->U, m * 1.15f + 1.0f));
        c->o = pg_v3_add(c->o, pg_v3_scale(c->U, 12.0f));              /* clear ground between the barrier and the rock */
        if (getenv("BR_CWLOG")) {                                      /* dev: the smallest gap between the front plane and the barrier over the piece (m) */
            float g = 1e9f;
            for (int k = -8; k <= 8; k++) {
                BR_TrackPoint tk;
                br_track_at(c->s + (float)k * (L * 0.5f) / 8.0f, &tk);
                float gap = (c->o.x - tk.pos.x) * c->U.x + (c->o.z - tk.pos.z) * c->U.z - (c->side < 0 ? tk.wall_l : tk.wall_r);
                if (gap < g) g = gap;
            }
            pg_log("CWLOG s=%.0f side=%d mingap=%.2f", c->s, c->side, g);
        }
    }
    float h0 = h * (0.20f + 0.28f * kr(c, 1)), h1 = h * (0.50f + 0.30f * kr(c, 2));
    float zo1 = (kr(c, 3) - 0.5f) * 14.0f, zo2 = (kr(c, 4) - 0.5f) * 20.0f;
    float tw = 9.0f + 6.0f * kr(c, 9), th = 6.0f + 5.0f * kr(c, 10);
    float dep0 = 16.0f + 8.0f * kr(c, 11), x1 = 2.0f + 6.0f * kr(c, 12), x2 = x1 + 2.0f + 5.0f * kr(c, 13);
    float l1 = L * (0.26f + 0.12f * kr(c, 5)), l2 = L * (0.12f + 0.10f * kr(c, 6));
    int nseg = c->lod == 0 ? 16 : c->lod == 1 ? 10 : 5;
    cw_face(c, 0.0f, 0.0f, L * 0.5f, -1.5f, h0, tw, th, 1.0f, nseg);
    kbox(c, KR_CANYON, KR_ROCK, dep0 * 0.5f, 0, dep0 * 0.5f, L * 0.5f, -1.5f, h0, tw, th, 1.0f, 2 | 4 | 8 | 16);
    if (c->lod < 2) {
        cw_face(c, x1 + 6.0f, zo1, l1, h0, h1, tw, th, 0.9f, nseg > 4 ? 4 : nseg);
        kbox(c, KR_CANYON, KR_ROCK, x1 + 6.0f + 7.0f, zo1, 7.0f, l1, h0, h1, tw, th, 0.9f, 2 | 4 | 8 | 16);
        cw_face(c, x2 + 10.0f, zo2, l2, h1, h, tw, th, 0.82f, 3);
        kbox(c, KR_CANYON, KR_CLIFF, x2 + 10.0f + 5.0f, zo2, 5.0f, l2, h1, h, tw, th, 0.82f, 2 | 4 | 8 | 16);
    }
    if (c->lod == 0) {
        if (kr(c, 14) > 0.35f) kbox(c, KR_ROCK, KR_ROCK, x2 + 14.0f, zo2 + L * 0.1f, 1.6f, 3.0f, h, h + 3.0f + 3.0f * kr(c, 7), 4.0f, 4.0f, 0.78f, 1 | 2 | 4 | 8 | 16);
        for (int i = 0; i < 5; i++) {                                           /* talus at the foot, in front of the rock, never nearer the road than 6 m */
            float z = -L * 0.45f + L * 0.9f * ((float)i + kr(c, 20 + i)) / 5.0f, r = 1.4f + 1.8f * kr(c, 30 + i);
            kprism_a(c, KR_ROCK, kp(c, 2.0f + 2.0f * kr(c, 40 + i), -0.3f, z), kp(c, 2.4f + 2.0f * kr(c, 40 + i), r * 0.9f, z), r * 1.5f, r * 0.5f, 5, 0.8f + 0.2f * kr(c, 50 + i), 1);
        }
    }
}
void kx_snowbank(KCtx *c)
{
    float L = sz(c, 12.0f);
    kroof_hip(c, KR_SNOW, 1.8f, 0, 1.8f, L * 0.5f, -0.2f, 1.6f, 0.8f, 1.0f);
    if (c->lod == 0) kroof_hip(c, KR_SNOW, 3.6f, L * 0.2f, 1.5f, L * 0.3f, -0.2f, 1.2f, 0.8f, 0.95f);
}
void kx_icewall(KCtx *c)
{
    float L = 34.0f, h = sz(c, 16.0f);
    float hs[4] = { 0.7f, 1.0f, 0.8f, 0.95f };
    for (int i = 0; i < 4; i++) {
        float z0 = -L * 0.5f + (float)i * L * 0.25f, z1 = z0 + L * 0.25f;
        float hh = h * hs[i] * (0.9f + 0.2f * kr(c, i + 4));
        kwall(c, KR_ICE, 0.0f + 0.8f * (float)(i & 1), z1, 0.0f + 0.8f * (float)(i & 1), z0, -1.0f, hh, 0, 0, 1.0f, 0);
        kroof_flat(c, KR_SNOW, 1.5f, (z0 + z1) * 0.5f, 1.5f, L * 0.125f, hh, 1.0f);
    }
}
void kx_waterfall(KCtx *c)
{
    float h = sz(c, 26.0f);
    kwall(c, KR_CLIFF, 6.0f, 12.0f, 6.0f, -12.0f, -1.0f, h, 12.0f, 12.0f, 0.9f, 0);
    kwall(c, KR_FALLS, 5.9f, 3.0f, 5.9f, -3.0f, 1.0f, h - 1.0f, 0, 0, 1.0f, 1);                  /* the animated overlay is drawn by world_atmo.c */
    kroof_flat(c, KR_WATER, 4.0f, 0, 3.4f, 5.0f, 0.12f, 1.0f);
}
void kx_lava(KCtx *c)
{
    kroof_flat(c, KR_LAVA, 7.0f, 0, 6.0f, 5.0f, 0.15f, 1.1f);
    int n = c->lod == 0 ? 6 : 3;
    for (int i = 0; i < n; i++) {
        float a = PG_TAU * (float)i / (float)n, x = 7.0f + cosf(a) * 6.2f, z = sinf(a) * 5.4f;
        kprism_a(c, KR_ROCK, kp(c, x, -0.2f, z), kp(c, x, 1.4f, z), 1.2f, 0.6f, 4, 0.6f, 1);
    }
}
void kx_canopy(KCtx *c)
{
    float hw = c->rd + 12.0f;
    kroof_flat(c, KR_T_JUNGLE, 0, 0, hw, 9.0f, 12.0f + 2.0f * kr(c, 1), 0.85f);
    if (c->lod == 0) {
        kroof_flat(c, KR_T_JUNGLE, 0, 3.0f, hw * 0.8f, 7.0f, 15.0f, 0.75f);
        for (int i = 0; i < 4; i++) kcards(c, KR_T_JUNGLE, (kr(c, 5 + i) - 0.5f) * (c->rd + 6.0f) * 2.0f, (kr(c, 9 + i) - 0.5f) * 10.0f, 7.0f, 3.0f, 5.0f, kr(c, 13 + i) * PG_PI, 0.8f, 1);
    }
}

/* ---------------------------------------------------------------- tunnel portals (RF_ROAD: placed on the road centre just before the mouth) */
static void portal(KCtx *c, int role, int top, float rimh)
{
    float rd = c->rd + 0.4f, side = 9.0f, H = 15.0f;
    int mask = 4 | 8 | 16 | 1;
    kbox(c, role, top, -(rd + side * 0.5f), 0, side * 0.5f, 1.6f, -1.0f, H, 6, 6, 1.0f, mask);
    kbox(c, role, top, rd + side * 0.5f, 0, side * 0.5f, 1.6f, -1.0f, H, 6, 6, 0.95f, mask);
    kbox(c, role, top, 0, 0, rd, 1.6f, 7.4f, H, 6, 6, 1.0f, mask);
    if (rimh > 0) kbox(c, KR_CONC, KR_CONC, 0, -0.2f, rd + side + 0.6f, 1.9f, H, H + rimh, 0, 0, 0.95f, 1 | 4 | 8 | 16);
}
void kx_portal_rock(KCtx *c)
{
    portal(c, KR_CLIFF, KR_ROCK, 0);
    float rd = c->rd + 9.4f;
    kprism_a(c, KR_ROCK, kp(c, -rd - 2.0f, 12.0f, 0), kp(c, -rd - 2.0f, 21.0f, 2.0f), 5.0f, 2.5f, 5, 0.85f, 1);
    kprism_a(c, KR_ROCK, kp(c, rd + 2.0f, 12.0f, 0), kp(c, rd + 2.0f, 19.0f, 1.0f), 4.5f, 2.2f, 5, 0.9f, 1);
    kbox(c, KR_ROCK, KR_ROCK, 0, 3.0f, rd, 5.0f, 13.0f, 20.0f, 0, 0, 0.8f, 16 | 4);
}
void kx_portal_conc(KCtx *c)
{
    portal(c, KR_CONC, KR_CONC, 1.3f);
    float rd = c->rd + 0.4f;
    kbox(c, KR_HAZARD, KR_HAZARD, 0, -1.7f, rd, 0.08f, 7.4f, 8.2f, 4.0f, 1.0f, 1.0f, 4);
    kbox(c, KR_NEON1, KR_NEON1, 0, -1.75f, rd * 0.9f, 0.05f, 6.7f, 7.0f, 0, 0, 1.2f, 4);
}
void kx_portal_brick(KCtx *c)
{
    portal(c, KR_BRICK, KR_CONC, 1.0f);
    float rd = c->rd + 0.4f;
    for (int i = 0; i < 7; i++) {                                                  /* voussoirs: a stepped arch above the opening */
        float f = (float)i / 6.0f, x = -rd + 2.0f * rd * f, y = 7.4f + 2.6f * sinf(f * PG_PI);
        kbox(c, KR_CONC, KR_CONC, x, -1.65f, rd * 0.18f, 0.12f, y, y + 0.9f, 0, 0, 0.95f, 4 | 16);
    }
}
void kx_gallery(KCtx *c)
{
    float L = sz(c, 40.0f), hz = L * 0.5f, rd = c->rd + 0.6f;
    box(c, KR_CONC, 0, 0, rd + 3.0f, hz, 7.4f, 8.6f, 0.9f);
    kbox(c, KR_SNOW, KR_SNOW, 0, 0, rd + 3.0f, hz, 8.6f, 9.0f, 0, 0, 1.0f, 16);
    for (float z = -hz + 2.0f; z <= hz; z += 8.0f) {
        kbox(c, KR_CONC, KR_CONC, -rd, z, 0.7f, 0.9f, -1.0f, 7.4f, 0, 0, 0.95f, c->lod == 0 ? 15 : 5);
        kbox(c, KR_CONC, KR_CONC, rd, z, 0.7f, 0.9f, -1.0f, 7.4f, 0, 0, 0.9f, c->lod == 0 ? 15 : 5);
    }
    kwall(c, KR_CONC, -rd - 3.0f, hz, rd + 3.0f, hz, 7.4f, 8.6f, 0, 0, 0.8f, 0);
}
void kx_railbridge(KCtx *c)
{
    float hw = c->rd + 6.0f;
    box(c, KR_STEEL, 0, 0, hw, 2.6f, 8.2f, 9.4f, 0.95f);
    box(c, KR_CONC, -hw, 0, 2.0f, 3.0f, -1.0f, 8.2f, 0.9f);
    box(c, KR_CONC, hw, 0, 2.0f, 3.0f, -1.0f, 8.2f, 0.9f);
    if (c->lod == 0) for (int k = -1; k <= 1; k += 2) kbox(c, KR_STEEL, KR_STEEL, 0, (float)k * 2.6f, hw, 0.12f, 9.4f, 10.8f, 4, 1.4f, 0.9f, 4 | 8);
}
void kx_train(KCtx *c)
{
    float hw = c->rd + 6.0f;
    int cars = c->lod == 0 ? 5 : 3;
    for (int k = 0; k < cars; k++) {
        float cx = -hw - 4.0f + (float)k * 19.0f;
        kbox(c, KR_TRAIN, KR_ROOF_METAL, cx, 0, 9.0f, 1.45f, 9.5f, 13.0f, 18.0f, 3.5f, 1.0f, 4 | 8 | 16);
    }
}

/* wind turbine: tower, nacelle and hub; the three blades turn slowly and are drawn each frame by world_atmo.c (near ones only) */
void kx_turbine(KCtx *c)
{
    float h = sz(c, 46.0f);
    kprismv(c, KR_CONC, 0, 0, 0, h, 1.7f, 0.9f, c->lod == 0 ? 8 : 5, 1.1f, 0);
    box(c, KR_CONC, 0, 0, 0.9f, 2.4f, h, h + 2.2f, 1.1f);
    kprism_a(c, KR_STEEL, kp(c, -0.9f, h + 1.1f, 0), kp(c, -2.6f, h + 1.1f, 0), 0.9f, 0.5f, 6, 1.1f, 1);
}

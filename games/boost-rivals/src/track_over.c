/* track_over.c - overhead structures (the WOver tags of a location): gantry, footbridge, rail bridge, truss, pipe rack, canopy.
 *
 * Contract: nothing hangs lower than OV_CLEAR (6.2 m) over the road surface of any lane, columns stand outside the barriers (hw = the
 * larger barrier distance + 0.9 m) or are absent, so a car can never touch one.  `trk_overhead_cell` emits the parts whose anchor lies
 * in [s_a, s_a + cell); a structure is made of anchors every few metres, so it needs no state. */
#include "track_priv.h"

#define OV_CLEAR 6.2f

static PG_V3 hrt(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(-p->tan.z, 0, p->tan.x)); }
static PG_V3 fwd(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(p->tan.x, 0, p->tan.z)); }

typedef struct { BR_MB *mb; BR_TrackPoint p; PG_V3 ax, az; float hw; BR_UV conc, steel, jer; } Ctx;

static void box(Ctx *c, float lat, float dy, float along, float hx, float hy, float hz, BR_UV uv, PG_Color col)
{
    PG_V3 ctr = pg_v3_add(c->p.pos, pg_v3_add(pg_v3_scale(c->ax, lat), pg_v3_scale(c->az, along)));
    ctr.y = c->p.pos.y + dy - lat * sinf(c->p.bank) * 0.0f;
    br_mb_box(c->mb, ctr, c->ax, pg_v3(0, 1, 0), c->az, hx, hy, hz, uv, col, 0);
}

static void ctx_at(Ctx *c, BR_MB *mb, float s)
{
    c->mb = mb;
    br_track_at(s, &c->p);
    c->ax = hrt(&c->p); c->az = fwd(&c->p);
    c->hw = fmaxf(c->p.wall_l, c->p.wall_r) + 0.9f;
    c->conc = w1_uv(W1_CONCRETE); c->steel = w1_uv(W1_BARRIER); c->jer = w1_uv(W1_JERSEY);
}

static void gantry(BR_MB *mb, float s)
{
    Ctx c; ctx_at(&c, mb, s);
    PG_Color grey = pg_rgb(215, 220, 228), dark = pg_rgb(170, 176, 190);
    float hw = c.hw;
    for (int side = -1; side <= 1; side += 2) {                                             /* painted steel columns on concrete plinths, hazard-banded at the foot */
        float x = (float)side * hw;
        box(&c, x, 3.9f, 0, 0.40f, 4.0f, 0.40f, c.steel, grey);
        box(&c, x, 0.55f, 0, 0.66f, 0.55f, 0.66f, c.conc, pg_rgb(200, 202, 206));
        box(&c, x, 1.45f, 0, 0.46f, 0.18f, 0.46f, c.steel, pg_rgb(235, 190, 40));
        box(&c, x, 6.2f, 0, 0.50f, 0.22f, 0.50f, c.steel, dark);                           /* capping flange under the beam */
    }
    box(&c, 0, 7.45f, 0, hw + 0.3f, 0.6f, 0.45f, c.steel, grey);                           /* beam, underside at 6.85 m */
    for (int k = -1; k <= 1; k += 2) box(&c, (float)k * hw * 0.5f, 9.1f, 0, hw * 0.4f, 1.15f, 0.12f, c.conc, dark);     /* sign boards above the beam */
}

static void footbridge(BR_MB *mb, float s)
{
    Ctx c; ctx_at(&c, mb, s);
    PG_Color grey = pg_rgb(205, 210, 220);
    float hw = c.hw + 1.4f;
    box(&c, 0, 6.65f, 0, hw, 0.28f, 1.3f, c.conc, grey);                                   /* deck, underside at 6.37 m */
    for (int side = -1; side <= 1; side += 2) {
        box(&c, (float)side * hw, 3.3f, 0, 0.45f, 3.4f, 0.45f, c.conc, grey);               /* towers */
        box(&c, 0, 7.45f, (float)side * 1.3f, hw, 0.5f, 0.07f, c.steel, grey);             /* railings */
    }
    for (int side = -1; side <= 1; side += 2) {                                             /* ramps down to the verge */
        PG_V3 a = pg_v3_add(c.p.pos, pg_v3_scale(c.ax, (float)side * hw)), b = pg_v3_add(c.p.pos, pg_v3_scale(c.ax, (float)side * (hw + 16.0f)));
        a.y = c.p.pos.y + 6.4f; b.y = c.p.pos.y + 0.3f;
        PG_V3 w = pg_v3_scale(c.az, 1.1f);
        PG_V3 q[4] = { pg_v3_sub(a, w), pg_v3_sub(b, w), pg_v3_add(b, w), pg_v3_add(a, w) };
        PG_V3 up = pg_v3(0, 1, 0);
        br_mb_quad_uv(mb, q, c.conc, NULL, &up, 1);
    }
}

static void rail(BR_MB *mb, float s0, float s1)
{
    float sm = 0.5f * (s0 + s1);
    Ctx c; ctx_at(&c, mb, sm);
    float hl = 0.5f * (s1 - s0);
    PG_Color grey = pg_rgb(190, 195, 205), dark = pg_rgb(120, 118, 125);
    float hw = c.hw + 0.5f;
    box(&c, 0, 7.5f, 0, hw + 6.0f, 0.9f, hl, c.conc, grey);                                 /* deck, underside at 6.6 m (a railway crosses over) */
    for (int side = -1; side <= 1; side += 2) box(&c, (float)side * (hw + 0.4f), 0.9f, 0, 1.0f, 7.5f, hl + 0.2f, c.conc, grey);   /* abutments */
    box(&c, 0, 8.55f, 0, hw + 6.0f, 0.12f, hl * 0.9f, c.jer, dark);                          /* ballast */
    for (int k = -1; k <= 1; k += 2) box(&c, 0, 8.75f, (float)k * 0.72f * 0.0f + (float)k * hl * 0.0f, hw + 6.0f, 0.1f, 0.06f, c.steel, pg_rgb(110, 110, 120));
}

static void truss(BR_MB *mb, float s0, float s1)
{
    PG_Color grey = pg_rgb(200, 205, 215);
    for (float s = s0, once = 1; once > 0; once = 0) {
        Ctx c; ctx_at(&c, mb, s);
        float hw = c.hw;
        for (int side = -1; side <= 1; side += 2) box(&c, (float)side * hw, 4.7f, 0, 0.3f, 4.8f, 0.3f, c.steel, grey);
        box(&c, 0, 9.3f, 0, hw + 0.3f, 0.35f, 0.3f, c.steel, grey);                          /* portal top chord, clear height 9 m */
        if (s1 > s + 0.5f) {
            Ctx d; ctx_at(&d, mb, 0.5f * (s + s1));
            for (int side = -1; side <= 1; side += 2) {
                box(&d, (float)side * hw, 9.3f, 0, 0.25f, 0.28f, 4.6f, c.steel, grey);       /* longitudinal chords */
                box(&d, (float)side * hw, 1.1f, 0, 0.22f, 0.25f, 4.6f, c.steel, grey);
                Ctx a, b; ctx_at(&a, mb, s); ctx_at(&b, mb, s1);                         /* diagonal */
                PG_V3 p0 = pg_v3_add(a.p.pos, pg_v3_scale(a.ax, (float)side * hw)), p1 = pg_v3_add(b.p.pos, pg_v3_scale(b.ax, (float)side * hw));
                p0.y = a.p.pos.y + 1.1f; p1.y = b.p.pos.y + 9.0f;
                PG_V3 w = pg_v3_scale(a.ax, 0.13f);
                PG_V3 q[4] = { pg_v3_sub(p0, w), pg_v3_add(p0, w), pg_v3_add(p1, w), pg_v3_sub(p1, w) };
                br_mb_quad_uv(mb, q, c.steel, NULL, NULL, 1);
            }
        }
    }
}

static void pipes(BR_MB *mb, float s0, float s1)
{
    PG_Color grey = pg_rgb(200, 205, 212);
    static const PG_Color pc[4] = { { 210, 70, 50, 255 }, { 230, 190, 60, 255 }, { 70, 120, 200, 255 }, { 170, 175, 185, 255 } };
    for (float s = s0; s <= s1 + 0.01f; s += 12.0f) {
        Ctx c; ctx_at(&c, mb, s);
        float hw = c.hw + 0.4f;
        for (int side = -1; side <= 1; side += 2) box(&c, (float)side * hw, 4.2f, 0, 0.3f, 4.3f, 0.3f, c.steel, grey);
        box(&c, 0, 8.7f, 0, hw + 0.3f, 0.25f, 0.4f, c.steel, grey);                          /* rack beam */
        for (int k = 0; k < 4; k++) {                                                          /* the pipes: underside 7.1 m */
            float off = (float)(k - 1) * 0.55f * 1.0f - 0.2f;
            PG_V3 a = pg_v3_add(c.p.pos, pg_v3_add(pg_v3_scale(c.ax, -hw), pg_v3_scale(c.az, off))), b = pg_v3_add(c.p.pos, pg_v3_add(pg_v3_scale(c.ax, hw), pg_v3_scale(c.az, off)));
            a.y = b.y = c.p.pos.y + 7.55f + (k & 1 ? 0.45f : 0.0f);
            br_mb_prism(mb, a, b, 0.42f, 0.42f, 6, c.steel, pc[k], 0);
        }
    }
}

static void canopy(BR_MB *mb, float s0, float s1)
{
    float sm = 0.5f * (s0 + s1), hl = 0.5f * (s1 - s0);
    Ctx c; ctx_at(&c, mb, sm);
    PG_Color grey = pg_rgb(225, 228, 235);
    float hw = c.hw;
    box(&c, 0, 7.6f, 0, hw + 2.5f, 0.4f, hl, c.conc, grey);                                  /* roof, underside at 7.2 m */
    box(&c, 0, 8.1f, 0, hw + 2.5f, 0.15f, hl + 0.4f, c.steel, pg_rgb(230, 70, 60));
    for (int side = -1; side <= 1; side += 2)
        for (int e = -1; e <= 1; e += 2) box(&c, (float)side * (hw + 1.3f), 3.7f, (float)e * (hl - 1.0f), 0.4f, 3.8f, 0.4f, c.conc, grey);
}

void trk_overhead_cell(BR_MB *mb, float s_a, float cell)
{
    for (int i = 0; i < NOV; i++) {
        float a = OVT[i].s0, b = OVT[i].s1;
        switch (OVT[i].kind) {
        case OV_GANTRY:     if (a >= s_a && a < s_a + cell) gantry(mb, a); break;
        case OV_FOOTBRIDGE: if (a >= s_a && a < s_a + cell) footbridge(mb, a); break;
        case OV_RAIL:       { float m = 0.5f * (a + b); if (m >= s_a && m < s_a + cell) rail(mb, a, b); } break;
        case OV_CANOPY:     { float m = 0.5f * (a + b); if (m >= s_a && m < s_a + cell) canopy(mb, a, b); } break;
        case OV_TRUSS:      for (float s = a; s <= b + 0.01f; s += 9.0f) if (s >= s_a && s < s_a + cell) { truss(mb, s, s + 9.0f > b ? s : fminf(b, s + 9.0f)); } break;
        case OV_PIPE:       for (float s = a; s <= b + 0.01f; s += 12.0f) if (s >= s_a && s < s_a + cell) pipes(mb, s, s); break;
        default: break;
        }
    }
}

/* the lowest point of every structure over the road: dev validator input */
float trk_overhead_clearance(int i)
{
    static const float low[OV_COUNT] = { 6.85f, 6.37f, 6.6f, 9.0f, 7.1f, 7.2f };
    int k = OVT[i].kind;
    return k >= 0 && k < OV_COUNT ? low[k] : 0.0f;
}
float trk_overhead_min(void) { return OV_CLEAR; }

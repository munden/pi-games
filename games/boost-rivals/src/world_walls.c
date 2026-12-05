/* world_walls.c - what closes the road in: continuous strips of trees, hedges, fences and railings, the city canyon (facade
 * tiles with shop fronts, awnings, set-back towers, rooftop neon) and the overhead gantries.
 *
 * Everything is cheap geometry baked into segment meshes by scenery.c: vertical strips that follow the road in 12 m chords (24 m
 * far away), textured with alpha-cut painted silhouettes or facade tiles, drawn unlit with a baked brightness (the lamp pools and
 * the theme tint of w_shade), several layers deep so there is parallax.  The placement depends only on the track and a hash, so
 * the meshes and the light lists always agree and nothing pops: the same objects exist at every level of detail. */
#include "world.h"
#include "loc.h"

static float rnd(uint32_t a, uint32_t b, uint32_t c) { return (float)(w_hsh(a * 73856093u ^ b * 19349663u ^ c * 83492791u) & 0xFFFFu) / 65535.0f; }
static PG_V3 hdir(const BR_TrackPoint *t) { return pg_v3_norm(pg_v3(-t->tan.z, 0, t->tan.x)); }
static PG_V3 fdir(const BR_TrackPoint *t) { return pg_v3_norm(pg_v3(t->tan.x, 0, t->tan.z)); }

static void place(float s, int side, float o, PG_V3 *p)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 h = hdir(&t);
    *p = pg_v3_add(pg_v3(t.pos.x, 0, t.pos.z), pg_v3_scale(h, (float)side * ((side < 0 ? t.wall_l : t.wall_r) + 0.35f + o)));
    p->y = br_track_ground(s, side, o);
}
static float off_d(float s, int side, float o) { BR_TrackPoint t; br_track_at(s, &t); return (float)side * ((side < 0 ? t.wall_l : t.wall_r) + 0.35f + o); }

static void blk(BR_MB *mbs[SC_N]) { for (int c = 0; c < SC_N; c++) br_mb_block(mbs[c]); }

/* ---------------------------------------------------------------- strips */
static void wall_strip(BR_MB *mb, float s0, float s1, int side, float o, float h, float sink, BR_UV uv, float mul, float chord, uint32_t seed, float gap)
{
    int n = (int)ceilf((s1 - s0) / chord - 0.01f);
    if (n < 1) n = 1;
    for (int k = 0; k < n; k++) {
        if (gap > 0 && rnd(seed, (uint32_t)k, 3) < gap) continue;
        float sa = s0 + (s1 - s0) * (float)k / (float)n, sb = s0 + (s1 - s0) * (float)(k + 1) / (float)n;
        float oo = o + (rnd(seed, (uint32_t)k, 9) - 0.5f) * 2.4f;
        PG_V3 pa, pb; place(sa, side, oo, &pa); place(sb, side, oo, &pb);
        float hh = h * (0.82f + 0.36f * rnd(seed, (uint32_t)k, 5));
        PG_V3 p[4] = { pg_v3(pa.x, pa.y - sink, pa.z), pg_v3(pb.x, pb.y - sink, pb.z), pg_v3(pb.x, pb.y + hh, pb.z), pg_v3(pa.x, pa.y + hh, pa.z) };
        float da = off_d(sa, side, oo), db = off_d(sb, side, oo);
        PG_Color lo = w_shade(sa, da, mul * 0.78f), lob = w_shade(sb, db, mul * 0.78f), hi = w_shade(sb, db, mul), hia = w_shade(sa, da, mul);
        PG_Color c[4] = { lo, lob, hi, hia };
        BR_UV u = uv;
        if (rnd(seed, (uint32_t)k, 7) < 0.5f) { u.u0 = uv.u1; u.u1 = uv.u0; }
        br_mb_quad_uv(mb, p, u, c, NULL, 0);
        br_mb_block(mb);
    }
}

typedef struct { int tex; float o, h, sink, mul, gap; } Layer;

static void layers(BR_MB *mbs[SC_N], float s0, float s1, int side, const Layer *L, int n, int lod, uint32_t seed)
{
    float chord = lod < 2 ? 12.0f : 24.0f;
    for (int i = n - 1; i >= 0; i--) {                                   /* far to near */
        if (lod == 2 && n > 2 && i == n - 2) continue;                    /* fewer layers far away */
        int c = L[i].tex < WT_HEDGE ? SC_TREE : SC_LOW;
        wall_strip(mbs[c], s0, s1, side, L[i].o, L[i].h, L[i].sink, wt_uv(L[i].tex), L[i].mul, chord, seed + (uint32_t)i * 101u, L[i].gap);
    }
}

/* ---------------------------------------------------------------- city */
int w_bld_get(int seg, int side, WBld *b)
{
    uint32_t sd = (uint32_t)seg * 131u + (uint32_t)(side + 2) * 977u + 5u;
    b->s = br_track_seg_s0(seg) + 0.5f * BR_SEG_LEN;
    float r = rnd(sd, 6, 1);
    b->lot = rnd(sd, 1, 1) < 0.09f;
    float q = rnd(sd, 5, 1);
    b->o = q < 0.60f ? 7.5f : q < 0.82f ? 10.0f : 12.5f;
    b->nf = b->lot ? 2 + (int)(rnd(sd, 2, 2) * 2.0f) : 5 + (int)(r * r * 17.0f);
    b->var = (int)(rnd(sd, 7, 1) * (float)WF_COUNT) % WF_COUNT;
    b->shop = (int)(rnd(sd, 3, 7) * (float)WSF_COUNT) % WSF_COUNT;
    b->neon = (!b->lot && rnd(sd, 8, 1) < 0.40f) ? 1 + (int)(rnd(sd, 9, 1) * 8.0f) % 8 : 0;
    b->tower = (!b->lot && (seg & 1) == (side > 0) && rnd(sd, 11, 3) < 0.75f);
    return 1;
}

static void facade_face(BR_MB *mbs[SC_N], PG_V3 a, PG_V3 b, float y0, int nf, int var, PG_Color col, PG_V3 hint, float ufrac, int flip)
{
    BR_UV uv = wf_uv(var);
    BR_MB *mb = mbs[SC_FA0 + wf_sheet(var)];
    float uu = uv.u0 + (uv.u1 - uv.u0) * ufrac;
    float ua = flip ? uu : uv.u0, ub = flip ? uv.u0 : uu;
    float yy = y0;
    while (nf > 0) {
        int n8 = nf > 8 ? 8 : nf;
        float hh = (float)n8 * 3.0f;
        float vt = uv.v1 - (uv.v1 - uv.v0) * (float)n8 / 8.0f;
        PG_V3 p[4] = { pg_v3(a.x, yy, a.z), pg_v3(b.x, yy, b.z), pg_v3(b.x, yy + hh, b.z), pg_v3(a.x, yy + hh, a.z) };
        PG_Color c[4] = { col, col, col, col };
        float t[8] = { ua, uv.v1, ub, uv.v1, ub, vt, ua, vt };
        br_mb_quad(mb, p, t, c, &hint, 0);
        yy += hh; nf -= n8;
    }
}

static PG_Color tint(float k) { return pg_rgb((uint8_t)(255.0f * (k > 1 ? 1 : k)), (uint8_t)(255.0f * (k > 1 ? 1 : k)), (uint8_t)(255.0f * (k > 1 ? 1 : k))); }

void w_bld_neon(int seg, int side, PG_V3 *centre, float *w, float *pw, PG_V3 *toroad, PG_V3 *across)
{
    WBld b; w_bld_get(seg, side, &b);
    BR_TrackPoint t; br_track_at(b.s, &t);
    PG_V3 fr; place(b.s, side, b.o, &fr);
    *toroad = pg_v3_scale(hdir(&t), (float)-side);
    *across = fdir(&t);
    float H = 3.4f + (float)b.nf * 3.0f;
    float ph = 6.0f + (H - 12.0f) * 0.35f * rnd((uint32_t)seg, (uint32_t)side, 91);
    *pw = 5.5f + 2.5f * rnd((uint32_t)seg, (uint32_t)side, 93);
    PG_V3 c = pg_v3_add(fr, pg_v3_scale(*toroad, 0.15f)); c.y = fr.y - 0.5f + ph + *pw * 0.5f;
    *centre = c; *w = *pw;
}

static void city_side(BR_MB *mbs[SC_N], int seg, int side, int lod)
{
    float s0 = br_track_seg_s0(seg), s1 = s0 + BR_SEG_LEN;
    WBld b; w_bld_get(seg, side, &b);
    BR_TrackPoint t; br_track_at(b.s, &t);
    if (t.flags & (BR_TF_TUNNEL | BR_TF_BRIDGE | BR_TF_UNDERPASS | BR_TF_DAM)) return;
    if ((side < 0 ? t.side_l : t.side_r) != BR_SIDE_CITY) return;
    uint32_t sd = (uint32_t)seg * 977u + (uint32_t)(side + 2) * 31u;
    int pieces = lod < 2 ? 2 : 1;
    float shadek = 0.80f + 0.20f * rnd((uint32_t)seg, (uint32_t)side + 5u, 77);
    if (lod == 2) shadek *= 0.95f;
    PG_Color cb = tint(shadek);

    /* street trees on the pavement, then the tower row set back behind the buildings, far to near */
    if (lod < 2 && !b.lot && rnd(sd, 21, 1) < 0.55f) {
        Layer tr = { WT_BROAD, 3.4f, 6.5f, 0.6f, 0.95f, 0.30f };
        layers(mbs, s0, s1, side, &tr, 1, lod, sd + 7u);
    }
    if (b.tower) {
        float o = 30.0f + 16.0f * rnd(sd, 31, 1), th = 14.0f + (float)(int)(rnd(sd, 32, 1) * 22.0f) + 14.0f;
        int nf = (int)th;
        int var = (b.var + 2) % WF_COUNT;
        PG_V3 a, c; place(s0 - 4.0f, side, o, &a); place(s1 + 4.0f, side, o, &c);
        PG_V3 toroad = pg_v3_scale(hdir(&t), (float)-side);
        facade_face(mbs, a, pg_v3_lerp(a, c, 0.5f), a.y - 1.0f, nf, var, cb, toroad, 1.0f, 0);
        facade_face(mbs, pg_v3_lerp(a, c, 0.5f), c, a.y - 1.0f, nf, (var + 1) % WF_COUNT, cb, toroad, 1.0f, 1);
        if (lod < 2) {
            PG_V3 back = pg_v3_scale(hdir(&t), (float)side * 22.0f);
            PG_V3 a2 = pg_v3_add(a, back), c2 = pg_v3_add(c, back);
            PG_V3 f = fdir(&t);
            facade_face(mbs, a2, a, a.y - 1.0f, nf, var, tint(shadek * 0.8f), pg_v3_scale(f, -1.0f), 1.0f, 0);
            facade_face(mbs, c, c2, a.y - 1.0f, nf, var, tint(shadek * 0.8f), f, 1.0f, 1);
        }
        blk(mbs);
    }
    /* the building itself: shop front, facade tiles, awnings, set-back side faces */
    PG_V3 pa[3];
    for (int k = 0; k <= pieces; k++) place(s0 + BR_SEG_LEN * (float)k / (float)pieces, side, b.o, &pa[k]);
    PG_V3 toroad = pg_v3_scale(hdir(&t), (float)-side);
    float shop_h = 3.4f;
    for (int k = 0; k < pieces; k++) {
        PG_V3 a = pa[k], c = pa[k + 1];
        if (b.lot) continue;
        BR_UV su = wsf_uv((b.shop + k) % WSF_COUNT);
        if (rnd(sd, 41 + (uint32_t)k, 2) < 0.5f) { float tmp = su.u0; su.u0 = su.u1; su.u1 = tmp; }
        PG_V3 sp[4] = { pg_v3(a.x, a.y - 0.4f, a.z), pg_v3(c.x, c.y - 0.4f, c.z), pg_v3(c.x, c.y - 0.4f + shop_h, c.z), pg_v3(a.x, a.y - 0.4f + shop_h, a.z) };
        PG_Color sc4[4] = { cb, cb, cb, cb };
        br_mb_quad_uv(mbs[SC_SHOP], sp, su, sc4, &toroad, 0);
        facade_face(mbs, pg_v3(a.x, a.y - 0.4f + shop_h, a.z), pg_v3(c.x, c.y - 0.4f + shop_h, c.z), a.y - 0.4f + shop_h, b.nf, (b.var + k) % WF_COUNT, cb, toroad, 1.0f, (int)(rnd(sd, 51 + (uint32_t)k, 2) * 2.0f));
        if (lod < 2) {                                                      /* awning over the shop windows */
            PG_V3 a1 = pg_v3_lerp(a, c, 0.12f), c1 = pg_v3_lerp(a, c, 0.88f);
            PG_V3 out = pg_v3_scale(toroad, 1.5f);
            PG_V3 ap[4] = { pg_v3(a1.x, a1.y - 0.4f + 3.0f, a1.z), pg_v3(c1.x, c1.y - 0.4f + 3.0f, c1.z),
                            pg_v3(c1.x + out.x, c1.y - 0.4f + 2.5f, c1.z + out.z), pg_v3(a1.x + out.x, a1.y - 0.4f + 2.5f, a1.z + out.z) };
            PG_Color ac[4] = { cb, cb, cb, cb };
            BR_UV au = wp_uv(WP_AWN0 + (int)(rnd(sd, 61 + (uint32_t)k, 2) * 4.0f) % 4);
            PG_V3 up = pg_v3(0, 1, 0);
            br_mb_quad_uv(mbs[SC_PROP], ap, au, ac, &up, 0);
        }
    }
    float H = shop_h + (float)b.nf * 3.0f - 0.4f;
    (void)H;
    /* side faces where a neighbour stands further back */
    for (int e = 0; e < 2; e++) {
        WBld nb; w_bld_get(seg + (e ? 1 : -1), side, &nb);
        if (nb.lot || nb.o <= b.o + 0.5f || b.lot) continue;
        float s_e = e ? s1 : s0;
        PG_V3 f0, f1; place(s_e, side, b.o, &f0); place(s_e, side, nb.o, &f1);
        PG_V3 fd = fdir(&t);
        float frac = (nb.o - b.o) / 12.0f; if (frac > 1) frac = 1;
        facade_face(mbs, e ? f0 : f1, e ? f1 : f0, f0.y - 0.4f + shop_h, b.nf, b.var, tint(shadek * 0.78f), pg_v3_scale(fd, e ? 1.0f : -1.0f), frac, e);
    }
    /* rooftop neon panel facing the road */
    if (b.neon && lod < 2) {
        PG_V3 c, tr, ac; float w, pw;
        w_bld_neon(seg, side, &c, &w, &pw, &tr, &ac);
        PG_V3 sx = pg_v3_scale(ac, pw * 0.5f);
        PG_V3 q[4] = { pg_v3_sub(pg_v3(c.x, c.y - pw * 0.5f, c.z), sx), pg_v3_add(pg_v3(c.x, c.y - pw * 0.5f, c.z), sx), pg_v3_add(pg_v3(c.x, c.y + pw * 0.5f, c.z), sx), pg_v3_sub(pg_v3(c.x, c.y + pw * 0.5f, c.z), sx) };
        br_mb_quad_uv(mbs[SC_SGN], q, ws_uv(WS_NEON0 + b.neon - 1), NULL, &tr, 0);
    }
    blk(mbs);
}

/* ---------------------------------------------------------------- non-city sides */
static void open_side(BR_MB *mbs[SC_N], int seg, int side, int lod)
{
    float s0 = br_track_seg_s0(seg), s1 = s0 + BR_SEG_LEN;
    BR_TrackPoint t; br_track_at(s0 + 0.5f * BR_SEG_LEN, &t);
    int type = side < 0 ? t.side_l : t.side_r;
    int region = w_track_region();
    uint32_t sd = (uint32_t)seg * 977u + (uint32_t)(side + 2) * 31u + 3u;
    if (t.flags & (BR_TF_TUNNEL | BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS)) return;
    switch (type) {
    case BR_SIDE_FOREST: {
        Layer L[3] = { { WT_PINE, 3.6f, 9.0f, 1.2f, 0.98f, 0.06f }, { WT_PINE, 11.0f, 14.0f, 1.6f, 0.80f, 0.04f }, { WT_PINE, 22.0f, 19.0f, 2.0f, 0.62f, 0.0f } };
        layers(mbs, s0, s1, side, L, 3, lod, sd); break; }
    case BR_SIDE_HILL: {
        if (region == BR_REGION_COAST) {
            Layer L[3] = { { WT_HEDGE, 1.7f, 1.5f, 0.5f, 0.98f, 0.25f }, { WT_BROAD, 7.0f, 7.0f, 1.5f, 0.85f, 0.15f }, { WT_BROAD, 17.0f, 11.0f, 2.0f, 0.66f, 0.1f } };
            layers(mbs, s0, s1, side, L, 3, lod, sd);
        } else {
            Layer L[3] = { { WT_HEDGE, 1.7f, 1.4f, 0.5f, 0.95f, 0.3f }, { WT_PINE, 8.0f, 10.0f, 1.8f, 0.85f, 0.1f }, { WT_PINE, 19.0f, 15.0f, 2.2f, 0.65f, 0.0f } };
            layers(mbs, s0, s1, side, L, 3, lod, sd);
        }
        break; }
    case BR_SIDE_ROCKCUT: {
        Layer L[2] = { { WT_PINE, 9.5f, 9.0f, 1.0f, 0.7f, 0.0f }, { WT_PINE, 22.0f, 16.0f, 2.0f, 0.55f, 0.0f } };
        layers(mbs, s0, s1, side, L, 2, lod, sd); break; }
    case BR_SIDE_DROP: {
        Layer L[2] = { { WT_PINE, 8.0f, 15.0f, 2.0f, 0.75f, 0.0f }, { WT_PINE, 22.0f, 26.0f, 3.0f, 0.58f, 0.0f } };
        layers(mbs, s0, s1, side, L, 2, lod, sd); break; }
    case BR_SIDE_CLIFF: {
        Layer L[1] = { { WT_HEDGE, 1.9f, 1.4f, 0.4f, 0.98f, 0.35f } };
        layers(mbs, s0, s1, side, L, 1, lod, sd); break; }
    case BR_SIDE_FLAT: {
        Layer L[3] = { { WT_HEDGE, 1.9f, 1.5f, 0.4f, 0.98f, 0.30f }, { WT_BROAD, 8.0f, 6.5f, 1.0f, 0.82f, 0.20f }, { WT_BROAD, 22.0f, 9.0f, 1.5f, 0.62f, 0.15f } };
        layers(mbs, s0, s1, side, L, 3, lod, sd); break; }
    case BR_SIDE_WATER: {
        Layer L[2] = { { WT_RAIL, 0.5f, 1.15f, 0.2f, 0.95f, 0.0f }, { WT_BROAD, 4.0f, 6.0f, 0.5f, 0.9f, 0.7f } };
        if (region == BR_REGION_MOUNTAIN) { L[0].tex = WT_FENCE; L[0].o = 0.6f; }
        layers(mbs, s0, s1, side, L, region == BR_REGION_MOUNTAIN ? 1 : 2, lod, sd); break; }
    default: break;
    }
    blk(mbs);
}

/* ---------------------------------------------------------------- gantries */
static float gan_s[32];
static int   ngan;

void w_gantry_gen(void)
{
    float L = br_track_length();
    int n = (int)floorf(L / 420.0f + 0.5f);
    ngan = 0;
    for (int i = 0; i < n && ngan < 32; i++) {
        float s = (float)i * L / (float)n + 150.0f + 40.0f * rnd((uint32_t)i, 3, 3);
        s = br_track_wrap(s);
        int ok = 1;
        for (float d = -30.0f; d <= 30.0f; d += 15.0f) {
            BR_TrackPoint p; br_track_at(s + d, &p);
            if (p.flags & (BR_TF_TUNNEL | BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS | BR_TF_JUMP)) ok = 0;
            if (fabsf(p.curv) > 1.0f / 350.0f) ok = 0;
        }
        if (ok) gan_s[ngan++] = s;
    }
}
int   w_gantry_count(void) { return ngan; }
float w_gantry_s(int i) { return gan_s[i]; }

static void gantry(BR_MB *mbs[SC_N], float s)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 ax = hdir(&t), az = fdir(&t), f = az;
    float hw = fmaxf(t.wall_l, t.wall_r) + 0.55f;
    BR_UV pier = wp_uv(WP_PIER), truss = wp_uv(WP_TRUSS), board = wp_uv(WP_GANTRY);
    for (int side = -1; side <= 1; side += 2) {
        PG_V3 c = pg_v3_add(t.pos, pg_v3_scale(ax, (float)side * hw)); c.y = t.pos.y + 4.1f;
        br_mb_box(mbs[SC_PROP], c, ax, pg_v3(0, 1, 0), az, 0.40f, 4.2f, 0.40f, truss, pg_rgb(235, 235, 235), 0);          /* lattice-painted column */
        PG_V3 pc = c; pc.y = t.pos.y + 0.45f;
        br_mb_box(mbs[SC_PROP], pc, ax, pg_v3(0, 1, 0), az, 0.62f, 0.45f, 0.62f, pier, pg_rgb(235, 235, 235), 0);          /* concrete plinth */
        pc.y = t.pos.y + 1.15f;
        br_mb_box(mbs[SC_PROP], pc, ax, pg_v3(0, 1, 0), az, 0.46f, 0.12f, 0.46f, pier, pg_rgb(190, 175, 60), 0);           /* yellow collar */
    }
    PG_V3 l = pg_v3_add(t.pos, pg_v3_scale(ax, -hw)), r = pg_v3_add(t.pos, pg_v3_scale(ax, hw));
    PG_V3 tp[4] = { pg_v3(l.x, t.pos.y + 7.0f, l.z), pg_v3(r.x, t.pos.y + 7.0f, r.z), pg_v3(r.x, t.pos.y + 8.3f, r.z), pg_v3(l.x, t.pos.y + 8.3f, l.z) };
    PG_Color wc[4] = { w_shade(s, 0, 0.95f), w_shade(s, 0, 0.95f), w_shade(s, 0, 0.95f), w_shade(s, 0, 0.95f) };
    float tt[8] = { truss.u0, truss.v1, truss.u1, truss.v1, truss.u1, truss.v0, truss.u0, truss.v0 };
    br_mb_quad(mbs[SC_PROP], tp, tt, wc, &f, 0);
    for (int k = 0; k < 2; k++) {
        float dc = k ? 3.6f : -3.6f;
        PG_V3 a = pg_v3_add(t.pos, pg_v3_scale(ax, dc - 3.4f)), b = pg_v3_add(t.pos, pg_v3_scale(ax, dc + 3.4f));
        PG_V3 bp[4] = { pg_v3(a.x, t.pos.y + 4.0f, a.z), pg_v3(b.x, t.pos.y + 4.0f, b.z), pg_v3(b.x, t.pos.y + 7.0f, b.z), pg_v3(a.x, t.pos.y + 7.0f, a.z) };
        PG_Color bc[4] = { tint(0.9f), tint(0.9f), tint(0.9f), tint(0.9f) };
        float bt[8] = { board.u0, board.v1, board.u1, board.v1, board.u1, board.v0, board.u0, board.v0 };
        br_mb_quad(mbs[SC_PROP], bp, bt, bc, &f, 0);
        /* the back (seen when the road is driven in reverse): grey sheet metal, not the sign's mirrored face */
        PG_V3 bk = pg_v3_scale(f, -0.06f), nf = pg_v3_scale(f, -1.0f);
        PG_V3 bq[4] = { pg_v3_add(bp[1], bk), pg_v3_add(bp[0], bk), pg_v3_add(bp[3], bk), pg_v3_add(bp[2], bk) };
        float bu[8] = { truss.u0, truss.v1, truss.u1, truss.v1, truss.u1, truss.v0, truss.u0, truss.v0 };
        PG_Color gc[4] = { tint(0.62f), tint(0.62f), tint(0.62f), tint(0.62f) };
        br_mb_quad(mbs[SC_PROP], bq, bu, gc, &nf, 0);
    }
    br_mb_block(mbs[SC_PROP]);
}

/* ---------------------------------------------------------------- one segment */
/* 1 if the road is open (fork gore, junction cross street) on that side anywhere in the segment: no buildings, hedges or trees there */
static int seg_open(int seg, int side)
{
    float s0 = br_track_seg_s0(seg);
    for (int k = 0; k <= 4; k++) {
        BR_TrackPoint p; br_track_at(s0 + BR_SEG_LEN * (float)k / 4.0f, &p);
        if (p.xflags & (side < 0 ? BR_XF_OPEN_L : BR_XF_OPEN_R)) return 1;
    }
    return 0;
}

void w_walls_segment(BR_MB *mbs[SC_N], int seg, int lod)
{
    float s0 = br_track_seg_s0(seg), s1 = s0 + BR_SEG_LEN;
    for (int side = -1; side <= 1 && !w_kit_active_at(s0 + 0.5f * BR_SEG_LEN); side += 2) {      /* a location's kit places the roadside itself */
        BR_TrackPoint t; br_track_at(s0 + 0.5f * BR_SEG_LEN, &t);
        int type = side < 0 ? t.side_l : t.side_r;
        if (seg_open(seg, side)) continue;
        if (type == BR_SIDE_CITY) city_side(mbs, seg, side, lod);
        else open_side(mbs, seg, side, lod);
    }
    for (int i = 0; i < ngan; i++)
        if (gan_s[i] >= s0 && gan_s[i] < s1) gantry(mbs, gan_s[i]);
}

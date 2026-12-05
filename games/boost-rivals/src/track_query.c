/* track_query.c - the query API (br.h) over the strand tables of track_build.c.  Every query takes the extended s (strand * 32768 +
 * local metres); see the T8 block of br.h for what that means for the arithmetic on s.  All queries are O(1) or touch a bounded number
 * of samples, whatever the length of the track. */
#include "track_priv.h"

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

int trk_route_prefer(int k);

/* ---------------------------------------------------------------- strand resolution */
static const TStrand *resolve(float s, float *local)
{
    if (!isfinite(s)) s = 0;
    int k = strand_of(s);
    if (k + 1 < NST && s - (float)k * STRIDE > STRIDE - 8192.0f) k++;           /* a little before the base of the next strand */
    const TStrand *st = &ST[k];
    float l = s - st->base;
    if (k == 0) {
        if (st->closed) {
            float L = (float)st->n;
            l = fmodf(l, L); if (l < 0) l += L;
            for (int i = 1; i < NST; i++)
                if (ST[i].kind == TK_BRANCH && trk_route_prefer(i) && l >= ST[i].pa && l < ST[i].pb) {
                    *local = (l - ST[i].pa) * (float)ST[i].n / (ST[i].pb - ST[i].pa);
                    return &ST[i];
                }
        } else l = l < 0 ? 0 : l > (float)st->n ? (float)st->n : l;
        *local = l; return st;
    }
    if (st->kind == TK_BRANCH) {                                                /* continue onto the spine past either end */
        float L = (float)ST[0].n;
        if (l > (float)st->n) { float q = st->pb + (l - (float)st->n); if (ST[0].closed) q = fmodf(q, L); *local = q; return &ST[0]; }
        if (l < 0) { float q = st->pa + l; if (ST[0].closed && q < 0) q += L; *local = q; return &ST[0]; }
    }
    *local = l < 0 ? 0 : l > (float)st->n ? (float)st->n : l;
    return st;
}

float trk_local(float s, int *strand_out) { float l; const TStrand *st = resolve(s, &l); if (strand_out) *strand_out = (int)(st - ST); return l; }
float trk_norm(float s) { float l; const TStrand *st = resolve(s, &l); return st->base + l; }

float trk_progress(float s)
{
    if (!isfinite(s)) return 0;
    int k = strand_of(s);
    if (k + 1 < NST && s - (float)k * STRIDE > STRIDE - 8192.0f) k++;
    const TStrand *st = &ST[k];
    float l = s - st->base;
    if (k == 0) {
        if (st->closed) { float L = (float)st->n; l = fmodf(l, L); if (l < 0) l += L; if (l >= L) l = 0; return l; }
        return l < 0 ? 0 : l > (float)st->n ? (float)st->n : l;
    }
    if (st->kind == TK_BRANCH) {
        float t = l / (float)st->n;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        return st->pa + t * (st->pb - st->pa);
    }
    for (int j = 0; j < NJN; j++) if (JN[j].strand == k) return JN[j].s;
    return 0;
}

float br_track_length(void) { return ST[0].S ? (float)ST[0].n : 0.0f; }
int   br_track_segments(void) { return NSEGS; }
int   br_track_seg_count(void) { return NSEGS; }
float br_track_wrap(float s) { return trk_progress(s); }
float br_track_norm(float s) { return trk_norm(s); }
float br_track_progress(float s) { return trk_progress(s); }
float br_track_pdelta(float a, float b)
{
    float d = trk_progress(b) - trk_progress(a);
    if (ST[0].closed) { float L = (float)ST[0].n; if (d > L * 0.5f) d -= L; if (d < -L * 0.5f) d += L; }
    return d;
}
float br_track_delta(float a, float b)
{
    if (!isfinite(a) || !isfinite(b)) return 0.0f;
    int ka = strand_of(a), kb = strand_of(b);
    if (ka == kb) {
        float d = b - a;
        if (ka == 0 && ST[0].closed) { float L = (float)ST[0].n; d = fmodf(d, L); if (d > L * 0.5f) d -= L; if (d < -L * 0.5f) d += L; }
        return d;
    }
    return br_track_pdelta(a, b);
}
float br_track_seg_s0(int seg) { if (seg < 0 || seg >= NSEGS) return 0; return ST[SEG_STR[seg]].base + (float)SEG_K0[seg]; }
int   br_track_seg_strand(int seg) { return seg < 0 || seg >= NSEGS ? 0 : SEG_STR[seg]; }
float br_track_seg_mid(int seg) { return br_track_seg_s0(seg) + BR_SEG_LEN * 0.5f; }
int   br_track_strand_count(void) { return NST; }
int   br_track_strand(float s) { int k; trk_local(s, &k); return k; }
int   br_track_strand_kind(int k) { return k < 0 || k >= NST ? 0 : ST[k].kind; }
float br_track_strand_len(int k) { return k < 0 || k >= NST ? 0 : (float)ST[k].n * ST[k].ds; }
float br_track_strand_base(int k) { return k < 0 || k >= NST ? 0 : ST[k].base; }
int   br_track_on_branch(float s) { int k = strand_of(s); return k > 0 && ST[k].kind == TK_BRANCH ? k : 0; }
float br_track_start_s(void) { return g_start_s; }
float br_track_finish_s(void) { return g_finish_s; }
int   br_track_is_open(void) { return !ST[0].closed; }
int   br_track_reversed(void) { return T_reverse; }

float br_lane_centre(int lane) { static const float c[BR_LANES] = { 5.4f, 1.8f, -1.8f, -5.4f }; return c[lane < 0 ? 0 : lane >= BR_LANES ? BR_LANES - 1 : lane]; }
int   br_lane_dir(int lane) { return lane < 2 ? 1 : -1; }
int   br_lane_at(float d) { int l = (int)floorf((BR_ROAD_HALF - d) / BR_LANE_W); return l < 0 ? 0 : l >= BR_LANES ? BR_LANES - 1 : l; }

/* ---------------------------------------------------------------- interpolation */
void trk_point(const TStrand *st, float local, BR_TrackPoint *o)
{
    const Smp *a, *b; float f;
    trk_samples_at(st, local, &a, &b, &f);
    float tx = lerpf(a->tx, b->tx, f), tz = lerpf(a->tz, b->tz, f), l = hypotf(tx, tz);
    if (l < 1e-6f) { tx = a->tx; tz = a->tz; l = 1; }
    tx /= l; tz /= l;
    float slope = lerpf(a->slope, b->slope, f), bank = lerpf(a->bank, b->bank, f);
    o->pos = pg_v3(lerpf(a->x, b->x, f), lerpf(a->y, b->y, f), lerpf(a->z, b->z, f));
    float cth = 1.0f / sqrtf(1 + slope * slope), sth = slope * cth;
    o->tan = pg_v3(tx * cth, sth, tz * cth);
    float cb = cosf(bank), sb = sinf(bank);
    o->right = pg_v3(-tz * cb, -sb, tx * cb);
    o->up = pg_v3_norm(pg_v3_cross(o->right, o->tan));
    o->yaw = atan2f(tx, -tz);
    o->curv = lerpf(a->curv, b->curv, f);
    o->slope = slope; o->bank = bank;
    o->wall_l = lerpf(a->wl, b->wl, f); o->wall_r = lerpf(a->wr, b->wr, f);
    o->wall = o->wall_l > o->wall_r ? o->wall_l : o->wall_r;
    o->el = lerpf(a->el, b->el, f); o->er = lerpf(a->er, b->er, f);
    o->med_half = lerpf(a->mh, b->mh, f);
    o->flags = (int)(f < 0.5f ? a->flags : b->flags) | (int)((a->flags | b->flags) & (BR_TF_JUNCTION | BR_TF_OVER | BR_TF_UNDER));
    o->side_l = a->sl; o->side_r = a->sr;
    o->strand = (int)(st - ST);
    o->xflags = (int)(f < 0.5f ? a->xf : b->xf);
    if ((a->xf & XF_OPEN_L) || (b->xf & XF_OPEN_L)) o->xflags |= BR_XF_OPEN_L;
    if ((a->xf & XF_OPEN_R) || (b->xf & XF_OPEN_R)) o->xflags |= BR_XF_OPEN_R;
}

static const Smp *smp_near(float s, float *local, const TStrand **stp)
{
    const TStrand *st = resolve(s, local);
    const Smp *a, *b; float f;
    trk_samples_at(st, *local, &a, &b, &f);
    if (stp) *stp = st;
    return f < 0.5f ? a : b;
}

void br_track_at(float s, BR_TrackPoint *o)
{
    float l; const TStrand *st = resolve(s, &l);
    trk_point(st, l, o);
}

PG_V3 trk_world(const TStrand *st, float local, float d)
{
    BR_TrackPoint p; trk_point(st, local, &p);
    return pg_v3_add(p.pos, pg_v3_scale(p.right, d));
}

float br_track_height(float s, float d)
{
    float l; const TStrand *st = resolve(s, &l);
    const Smp *a, *b; float f;
    trk_samples_at(st, l, &a, &b, &f);
    return lerpf(a->y, b->y, f) - d * sinf(lerpf(a->bank, b->bank, f));
}

PG_V3 br_track_world(float s, float d)
{
    BR_TrackPoint p; br_track_at(s, &p);
    return pg_v3_add(p.pos, pg_v3_scale(p.right, d));
}

float br_track_wall(float s) { float l; const Smp *a = smp_near(s, &l, NULL); return a->wl > a->wr ? a->wl : a->wr; }
float br_track_wall_side(float s, int side)
{
    float l; const TStrand *st;
    smp_near(s, &l, &st);
    const Smp *a, *b; float f;
    trk_samples_at(st, l, &a, &b, &f);
    return side < 0 ? lerpf(a->wl, b->wl, f) : lerpf(a->wr, b->wr, f);
}

int br_track_surface(float s, float d)
{
    BR_TrackPoint p; br_track_at(s, &p);
    float el = p.el, er = p.er;
    if (d >= el - 0.02f && d <= er + 0.02f) return BR_SURF_ROAD;
    float out = d < el ? el - d : d - er;
    float sh = d < el ? p.wall_l + el : p.wall_r - er;          /* shoulder width (wall measured from d = 0 on each side) */
    if (d < el) sh = p.wall_l + el; else sh = p.wall_r - er;
    if (out <= BR_KERB_W && sh > BR_KERB_W) return BR_SURF_KERB;
    float w = d < 0 ? p.wall_l : p.wall_r;
    if (fabsf(d) <= w) return BR_SURF_VERGE;
    return BR_SURF_WALL;
}

/* ---------------------------------------------------------------- nearest */
typedef struct { float s, d, off; int clamp; float along; } Hit;

static void newton(const TStrand *st, float x, float z, float s, Hit *h)
{
    float L = (float)st->n;
    h->clamp = 0; h->along = 0;
    for (int it = 0; it < 7; it++) {
        const Smp *a, *b; float f;
        trk_samples_at(st, s, &a, &b, &f);
        float px = lerpf(a->x, b->x, f), pz = lerpf(a->z, b->z, f);
        float tx = lerpf(a->tx, b->tx, f), tz = lerpf(a->tz, b->tz, f), l = hypotf(tx, tz); tx /= l; tz /= l;
        float curv = lerpf(a->curv, b->curv, f);
        float dx = x - px, dz = z - pz;
        float along = dx * tx + dz * tz, dd = -dx * tz + dz * tx;
        float den = 1.0f - curv * dd; if (den < 0.3f) den = 0.3f;
        float step = along / den;
        if (step > 8) step = 8; else if (step < -8) step = -8;
        s += step;
        if (!st->closed) {
            if (s < 0) { s = 0; h->clamp = -1; h->along = along; }
            else if (s > L) { s = L; h->clamp = 1; h->along = along; }
            else h->clamp = 0;
        }
        if (fabsf(step) < 0.005f) break;
    }
    const Smp *a, *b; float f;
    trk_samples_at(st, s, &a, &b, &f);
    float px = lerpf(a->x, b->x, f), pz = lerpf(a->z, b->z, f);
    float tx = lerpf(a->tx, b->tx, f), tz = lerpf(a->tz, b->tz, f), l = hypotf(tx, tz); tx /= l; tz /= l;
    float d = -(x - px) * tz + (z - pz) * tx;
    float el = lerpf(a->el, b->el, f), er = lerpf(a->er, b->er, f);
    h->s = s; h->d = d;
    h->off = d < el ? el - d : d > er ? d - er : 0.0f;
    if (st->closed) { s = fmodf(s, L); if (s < 0) s += L; h->s = s; }
}

/* the closest sample of a strand to (x, z) among k0..k1 (step k), or -1 */
static int scan(const TStrand *st, float x, float z, int k0, int k1, int step, float *best_d2)
{
    int bk = -1; float best = 1e30f;
    if (k0 < 0) k0 = 0;
    if (k1 > st->n) k1 = st->n;
    for (int k = k0; k <= k1; k += step) {
        float dx = x - st->S[k].x, dz = z - st->S[k].z, d2 = dx * dx + dz * dz;
        if (d2 < best) { best = d2; bk = k; }
    }
    *best_d2 = best;
    return bk;
}

/* race_only: only strands a race car can be on (spine, open branches); a cross street or a closed ramp is never returned, and a hint that lies on
 * one starts a global search of the race strands instead */
static float nearest_impl(float x, float z, float hint, float *dout, int race_only)
{
    if (!isfinite(x) || !isfinite(z)) {                      /* never search with NaN: answer the hint (or 0) on the centre line */
        if (dout) *dout = 0.0f;
        return hint < 0 ? 0.0f : trk_norm(hint);
    }
    Hit h; int hk;
    if (race_only && hint >= 0) { int own0; trk_local(hint, &own0); if (!trk_strand_race_ok(own0)) hint = -1.0f; }
    if (hint < 0) {                                          /* global search: every strand, coarse then local */
        float best = 1e30f; int bs = 0, bk = 0;
        for (int i = 0; i < NST; i++) {
            if (race_only && !trk_strand_race_ok(i)) continue;
            float d2; int k = scan(&ST[i], x, z, 0, ST[i].n, ST[i].n > 600 ? 4 : 2, &d2);
            if (k >= 0 && d2 < best) { best = d2; bs = i; bk = k; }
        }
        newton(&ST[bs], x, z, (float)bk, &h); hk = bs;
        if (dout) *dout = h.d;
        return ST[hk].base + h.s;
    }
    float l; const TStrand *st = resolve(hint, &l);
    if (strand_of(hint) != (int)(st - ST) && st != &ST[0]) { /* a lookahead remap must not move the car: use the hint's own strand */ }
    int own = strand_of(hint);
    if (own + 1 < NST && hint - (float)own * STRIDE > STRIDE - 8192.0f) own++;
    st = &ST[own];
    float lo = hint - st->base;
    if (st->closed) { float L = (float)st->n; lo = fmodf(lo, L); if (lo < 0) lo += L; }
    else lo = lo < 0 ? 0 : lo > (float)st->n ? (float)st->n : lo;
    newton(st, x, z, lo, &h); hk = own;
    if (NST > 1) {
        /* other strands that overlap this area: windows of samples around the equivalent place */
        Hit bh = h; int bs = own;
        for (int i = 0; i < NST; i++) {
            if (i == own || (race_only && !trk_strand_race_ok(i))) continue;
            const TStrand *o = &ST[i];
            int k0, k1;
            if (o->kind == TK_MAIN) {
                float p = trk_progress(st->base + h.s);
                k0 = (int)p - 120; k1 = (int)p + 120;
                if (own != 0 && st->kind == TK_BRANCH) { k0 = (int)st->pa - 100; k1 = (int)st->pb + 100; }
                if (o->closed && (k0 < 0 || k1 > o->n)) { k0 = 0; k1 = o->n - 1; }   /* near the seam: scan it all */
            } else { k0 = 0; k1 = o->n; }
            float d2; int k = scan(o, x, z, k0, k1, o->kind == TK_MAIN ? 6 : 4, &d2);
            if (k < 0 || d2 > 60.0f * 60.0f) continue;
            Hit c; newton(o, x, z, (float)k, &c);
            int better = c.off + 0.5f < bh.off || (h.clamp != 0 && c.off < 6.0f && c.clamp == 0 && (bs == own));
            if (own == 0 && c.clamp != 0) better = 0;           /* never switch from the spine onto the end of a side road beyond its end */
            if (better) { bh = c; bs = i; }
        }
        h = bh; hk = bs;
    }
    if (dout) *dout = h.d;
    return ST[hk].base + h.s;
}

float br_track_nearest(float x, float z, float hint, float *dout) { return nearest_impl(x, z, hint, dout, 0); }
float br_track_nearest_race(float x, float z, float hint, float *dout) { return nearest_impl(x, z, hint, dout, 1); }

/* ---------------------------------------------------------------- visibility */
void br_track_visible(PG_V3 eye, float yaw, float fov_deg, float dist, BR_Vis *out)
{
    static int idx[BR_MAX_SEGS]; static float dd_[BR_MAX_SEGS];
    out->n = 0;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float hf = atanf(tanf(fov_deg * 0.5f * PG_PI / 180.0f) * (float)PG_W / (float)PG_H) + 0.2f;
    int m = 0;
    for (int i = 0; i < NSEGS; i++) {
        const TStrand *st = &ST[SEG_STR[i]];
        int k = SEG_K0[i] + (int)(BR_SEG_LEN * 0.5f);
        const Smp *q = &st->S[k];
        float dx = q->x - eye.x, dz = q->z - eye.z;
        if (fabsf(dx) > dist + 24 || fabsf(dz) > dist + 24) continue;
        float dd = hypotf(dx, dz);
        if (dd > dist + 24) continue;
        if (dd > 70.0f) {
            float c = (dx * fx + dz * fz) / dd;
            float widen = asinf(fminf(1.0f, 60.0f / dd));
            float ang = acosf(c > 1 ? 1 : c < -1 ? -1 : c);
            if (ang > hf + widen) continue;
        }
        if (m < BR_MAX_SEGS) { idx[m] = i; dd_[m] = dd; m++; }
    }
    for (int i = 1; i < m; i++) {                               /* far to near */
        int sg = idx[i]; float dd = dd_[i]; int j = i - 1;
        while (j >= 0 && dd_[j] < dd) { idx[j + 1] = idx[j]; dd_[j + 1] = dd_[j]; j--; }
        idx[j + 1] = sg; dd_[j + 1] = dd;
    }
    int drop = m > BR_MAX_VIS ? m - BR_MAX_VIS : 0;             /* too many: the farthest go */
    for (int i = drop; i < m; i++) { out->seg[out->n] = idx[i]; out->dist[out->n] = dd_[i]; out->n++; }
    trk_xing_adjust(out->n, out->seg, out->dist, eye.y);
}

void trk_build_grid(void) { }

/* ---------------------------------------------------------------- features */
int br_track_feature(int flag, int nth, float *s0, float *s1)
{
    for (int i = 0; i < nfeats; i++)
        if ((feats[i].flag & flag) == flag && nth-- == 0) { if (s0) *s0 = feats[i].s0; if (s1) *s1 = feats[i].s1; return 1; }
    return 0;
}

float br_track_tunnel(float s)
{
    float best = 0;
    float p = trk_progress(s);
    for (int i = 0; i < nfeats; i++) {
        if (feats[i].flag != BR_TF_TUNNEL) continue;
        float d = p - feats[i].s0, l = feats[i].s1 - feats[i].s0;
        if (ST[0].closed) { float L = (float)ST[0].n; d = fmodf(d, L); if (d > L * 0.5f) d -= L; if (d < -L * 0.5f) d += L; }
        float v = smooth01((d + 6.0f) / 16.0f) * (1.0f - smooth01((d - l - 6.0f) / 16.0f));
        if (v > best) best = v;
    }
    return best;
}

const BR_TrackRules *br_track_rules(void) { return &rules; }

static int in_feature(int flag, float p, float before, float after)
{
    for (int i = 0; i < nfeats; i++)
        if (feats[i].flag & flag) {
            float a = p - (feats[i].s0 - before), l = feats[i].s1 - feats[i].s0 + before + after;
            if (ST[0].closed) { float L = (float)ST[0].n; a = fmodf(a, L); if (a < 0) a += L; }
            if (a >= 0 && a <= l) return 1;
        }
    return 0;
}

int br_track_traffic_ok(float s)
{
    int k = strand_of(s);
    if (k > 0 && ST[k].kind == TK_BRANCH && !ST[k].open_traffic) return 0;
    float l; const TStrand *st = resolve(s, &l);
    const Smp *a, *b; float f;
    trk_samples_at(st, l, &a, &b, &f);
    if ((a->xf | b->xf) & (XF_JUNC | XF_GORE_L | XF_GORE_R)) return 0;
    if (st == &ST[0] && trk_in_junction(0, l, 10.0f)) return 0;
    float p = trk_progress(s);
    if (in_feature(BR_TF_JUMP, p, 30.0f, 70.0f)) return 0;
    if (in_feature(BR_TF_UNDERPASS, p, 10.0f, 10.0f)) return 0;
    return 1;
}

/* ---------------------------------------------------------------- lanes */
void br_track_lanes(float s, BR_Lanes *out)
{
    float l; const TStrand *st;
    smp_near(s, &l, &st);
    const Smp *a, *b; float f;
    trk_samples_at(st, l, &a, &b, &f);
    float nl = lerpf(a->nl, b->nl, f), nr = lerpf(a->nr, b->nr, f), lw = lerpf(a->lw, b->lw, f), mh = lerpf(a->mh, b->mh, f);
    const Smp *c = f < 0.5f ? a : b;
    memset(out, 0, sizeof *out);
    int n = 0;
    int nri = (int)ceilf(nr - 0.001f), nli = (int)ceilf(nl - 0.001f);
    float wr_[BR_MAX_LANES], wl_[BR_MAX_LANES];
    for (int i = nri - 1; i >= 0 && n < BR_MAX_LANES; i--) {          /* right half, rightmost first */
        float w = lw * (nr - (float)i > 1 ? 1 : nr - (float)i);
        if (w < 1.0f) continue;
        float d0 = mh + lw * (float)i;                                  /* inner edge (tapering lanes shrink towards the outside) */
        out->d[n] = d0 + 0.5f * w; out->w[n] = w; out->dir[n] = c->dr; out->ends[n] = 999.0f;
        if (w < lw - 0.01f) out->kind[n] |= BR_LANE_TAPER;
        if (i == nri - 1 && (c->pf & PF_BUS)) out->kind[n] |= BR_LANE_BUS;
        if (i == 0 && (c->pf & PF_TRAM)) out->kind[n] |= BR_LANE_TRAM;
        wr_[n] = (float)i;
        n++;
    }
    for (int i = 0; i < nli && n < BR_MAX_LANES; i++) {               /* left half, innermost first */
        float w = lw * (nl - (float)i > 1 ? 1 : nl - (float)i);
        if (w < 1.0f) continue;
        out->d[n] = -(mh + lw * (float)i + 0.5f * w); out->w[n] = w; out->dir[n] = c->dl; out->ends[n] = 999.0f;
        if (w < lw - 0.01f) out->kind[n] |= BR_LANE_TAPER;
        wl_[n] = (float)i;
        n++;
    }
    out->n = n;
    /* metres until a tapering lane is gone (in the direction of travel of that lane) */
    for (int i = 0; i < n; i++) {
        if (!(out->kind[i] & BR_LANE_TAPER)) continue;
        int right = out->d[i] > 0; float idx = right ? wr_[i] : wl_[i];
        float step = out->dir[i] >= 0 ? 6.0f : -6.0f;
        for (int k = 1; k <= 34; k++) {
            float ll = l + step * (float)k;
            if (!st->closed && (ll < 0 || ll > (float)st->n)) break;
            const Smp *p, *q; float ff;
            trk_samples_at(st, ll, &p, &q, &ff);
            float cnt = right ? lerpf(p->nr, q->nr, ff) : lerpf(p->nl, q->nl, ff);
            if (cnt - idx < 0.05f) { out->ends[i] = fabsf(step) * (float)k; break; }
        }
        if (out->w[i] > lw - 0.5f) out->ends[i] = out->ends[i];
    }
}

void br_track_xs(float s, BR_RoadXS *o)
{
    float l; const TStrand *st;
    smp_near(s, &l, &st);
    const Smp *a, *b; float f;
    trk_samples_at(st, l, &a, &b, &f);
    const Smp *c = f < 0.5f ? a : b;
    o->el = lerpf(a->el, b->el, f); o->er = lerpf(a->er, b->er, f);
    o->wl = lerpf(a->wl, b->wl, f); o->wr = lerpf(a->wr, b->wr, f);
    o->med_half = lerpf(a->mh, b->mh, f); o->med = c->med;
    o->edge_l = c->ed_l; o->edge_r = c->ed_r; o->lane_w = c->lw;
    o->lanes_left = (int)ceilf(lerpf(a->nl, b->nl, f) - 0.001f); o->lanes_right = (int)ceilf(lerpf(a->nr, b->nr, f) - 0.001f);
    o->open_l = (c->xf & XF_OPEN_L) != 0; o->open_r = (c->xf & XF_OPEN_R) != 0;
    o->divided = c->med >= BR_MED_KERB && o->med_half > 0.3f;
    o->park_l = c->pkl; o->park_r = c->pkr; o->flags = c->pf;
    o->nl_f = lerpf(a->nl, b->nl, f); o->nr_f = lerpf(a->nr, b->nr, f);
}

int br_track_barrier_between(float s) { BR_RoadXS x; br_track_xs(s, &x); return x.med == BR_MED_BARRIER && x.med_half > 0.3f; }

int br_track_lanes_for(float s, int dir, int *idx, int max)
{
    BR_Lanes L; br_track_lanes(s, &L);
    int n = 0;
    for (int i = 0; i < L.n && n < max; i++) if (L.dir[i] == dir && !(L.kind[i] & (BR_LANE_WORKS | BR_LANE_TRAM))) idx[n++] = i;
    return n;
}

float br_track_snap_lane(float s, float d, int dir)
{
    BR_Lanes L; br_track_lanes(s, &L);
    float best = d, bd = 1e30f;
    for (int i = 0; i < L.n; i++) {
        if (L.dir[i] != dir || (L.kind[i] & (BR_LANE_WORKS | BR_LANE_TRAM | BR_LANE_BUS))) continue;
        float e = fabsf(L.d[i] - d);
        if (e < bd) { bd = e; best = L.d[i]; }
    }
    return best;
}

int br_track_oncoming(float s, float d)
{
    BR_Lanes L; br_track_lanes(s, &L);
    for (int i = 0; i < L.n; i++)
        if (fabsf(d - L.d[i]) <= 0.5f * L.w[i] + 0.01f) return L.dir[i] < 0;
    BR_TrackPoint p; br_track_at(s, &p);
    return p.med_half + 0.01f < -d + 0.0f && d < -BR_ONCOMING_D ? 1 : 0;
}

int br_track_parking(float s, int side, float *dc, float *w)
{
    BR_RoadXS x; br_track_xs(s, &x);
    float pw = side < 0 ? x.park_l : x.park_r;
    if (pw < 1.0f) return 0;
    float edge = side < 0 ? -(x.med_half + x.lane_w * (float)x.lanes_left) : x.med_half + x.lane_w * (float)x.lanes_right;
    if (dc) *dc = edge + (side < 0 ? -0.5f * pw : 0.5f * pw);
    if (w) *w = pw;
    return 1;
}

/* ---------------------------------------------------------------- grid, respawn */
int br_track_grid(int n, BR_GridSlot *out)
{
    if (n > 6) n = 6;
    for (int i = 0; i < n; i++) {
        int row = i / 2, col = i % 2;
        float s = g_start_s - (6.0f + 9.0f * (float)row + 4.5f * (float)col);
        if (ST[0].closed) { float L = (float)ST[0].n; s = fmodf(s, L); if (s < 0) s += L; } else if (s < 1.0f) s = 1.0f;
        BR_Lanes L; br_track_lanes(s, &L);
        int idx[BR_MAX_LANES], m = br_track_lanes_for(s, 1, idx, BR_MAX_LANES);
        int pick = m > 0 ? (col == 0 ? idx[m - 1] : idx[m > 1 ? m - 2 : 0]) : 0;
        if (m == 0) { out[i].lane = col == 0 ? 1 : 0; out[i].d = br_lane_centre(out[i].lane); }
        else { out[i].lane = col == 0 ? 1 : 0; out[i].d = L.d[pick]; }
        out[i].s = s; out[i].row = row;
    }
    return n;
}

void br_track_respawn(float s, BR_Respawn *out)
{
    int k = strand_of(s);
    s = trk_norm(s);
    int safe = 1;
    if (k == 0) {
        for (int i = 0; i < nfeats; i++) {
            if (!(feats[i].flag & BR_TF_JUMP)) continue;
            float a = s - (feats[i].s0 - 60.0f), L = (float)ST[0].n, l = feats[i].s1 - feats[i].s0 + 120.0f;
            if (ST[0].closed) { a = fmodf(a, L); if (a < 0) a += L; }
            if (a >= 0 && a <= l) { s = feats[i].s0 - 70.0f; if (ST[0].closed && s < 0) s += L; safe = 0; }
        }
        int j = trk_in_junction(0, s, 12.0f);                               /* never in the middle of a crossing */
        if (j) { s = JN[j - 1].s - JN[j - 1].spine_half - 24.0f; if (ST[0].closed && s < 0) s += (float)ST[0].n; safe = 0; }
    }
    BR_TrackPoint p; br_track_at(s, &p);
    BR_Lanes L; br_track_lanes(s, &L);
    float d = 3.6f;
    int idx[BR_MAX_LANES], m = br_track_lanes_for(s, 1, idx, BR_MAX_LANES);
    if (m > 0) { float sum = 0; for (int i = 0; i < m; i++) sum += L.d[idx[i]]; d = sum / (float)m; if (m >= 2) d = L.d[idx[m - 1]] + 0.5f * (L.d[idx[0]] - L.d[idx[m - 1]]); }
    out->s = s; out->d = d; out->yaw = p.yaw; out->pos = br_track_world(s, d); out->safe = safe;
}

/* ---------------------------------------------------------------- map helpers */
int br_track_polyline(int strand, float step, float *xz, int max_pts)
{
    if (strand < 0 || strand >= NST || step < 1.0f) return 0;
    const TStrand *st = &ST[strand];
    int n = 0, stp = (int)(step / st->ds + 0.5f); if (stp < 1) stp = 1;
    for (int k = 0; k <= st->n && n < max_pts; k += stp) { xz[2 * n] = st->S[k].x; xz[2 * n + 1] = st->S[k].z; n++; }
    if (st->closed && n < max_pts) { xz[2 * n] = st->S[0].x; xz[2 * n + 1] = st->S[0].z; n++; }
    return n;
}

void br_track_bounds(float *x0, float *z0, float *x1, float *z1)
{
    float a = 1e30f, b = 1e30f, c = -1e30f, d = -1e30f;
    for (int i = 0; i < NST; i++)
        for (int k = 0; k < ST[i].n; k += 4) {
            const Smp *q = &ST[i].S[k];
            a = fminf(a, q->x); c = fmaxf(c, q->x); b = fminf(b, q->z); d = fmaxf(d, q->z);
        }
    if (x0) *x0 = a;
    if (z0) *z0 = b;
    if (x1) *x1 = c;
    if (z1) *z1 = d;
}

/* track.c - the circuits: six data-driven layouts, the query API of br.h, and the road meshes.
 *
 * Build (br_track_load): the layout's control polygon is a closed uniform cubic B-spline -> dense curve -> 1 m samples (length rounded
 * to a multiple of BR_SEG_LEN, s = 0 at the start line) -> tangents, curvature, bank, elevation (periodic cubic Hermite knots in s),
 * flags and side types.  The road is cut into 24 m segments; each gets three LOD meshes in "painter" block order (cells far to
 * near for either look direction), separately for the ground (sheet w2) and the road (sheet w1), plus the tunnel shell, and the
 * structures (bridge, viaduct, underpass, dam).  Meshes are vertex-baked in segment-local space.
 *
 * Road markings are real geometry (thin solid-colour quads over the asphalt), never painted into the asphalt texture: the affine
 * texture warp across a long near quad used to bend the lane lines near the camera, and quads cannot bend.
 *
 * Every segment is painted far to near in PG3D_BG order (no depth buffer), and scenery.c paints its own per-segment meshes from
 * inside br_track_render() through br_scenery_segment().
 */
#include "world.h"

#include <stdio.h>

#define MAXS    6144
#define MAXCP   96
#define DPS     128                       /* dense steps per control interval */

/* ================================================================ samples */
typedef struct {
    float x, y, z;          /* centre line, y = surface at the centre */
    float tx, tz;           /* unit plan tangent */
    float curv, slope, bank, wall;
    uint16_t flags; uint8_t sl, sr;
} Smp;

static Smp  S[MAXS];
static int  NS, NSEG;
static float Ltrue, DS;
typedef struct { int flag; float s0, s1; } Feat;
static Feat feats[48]; static int nfeats;
static const WTrackDef *T;
static int cur = -1;
static BR_TrackRules rules;

float br_track_length(void) { return (float)NS; }
int   br_track_segments(void) { return NSEG; }
/* A non-finite s (a car that carried NaN into a query) answers 0 instead of indexing outside the sample table. */
float br_track_wrap(float s) { float L = (float)NS; if (!isfinite(s)) return 0.0f; s = fmodf(s, L); if (s < 0) s += L; return s >= L ? 0.0f : s; }
float br_track_delta(float a, float b) { float L = (float)NS, d = fmodf(b - a, L); if (!isfinite(d)) return 0.0f; if (d > L * 0.5f) d -= L; if (d < -L * 0.5f) d += L; return d; }
float br_track_seg_mid(int seg) { return ((float)seg + 0.5f) * BR_SEG_LEN; }
float br_lane_centre(int lane) { static const float c[BR_LANES] = { 5.4f, 1.8f, -1.8f, -5.4f }; return c[lane < 0 ? 0 : lane >= BR_LANES ? BR_LANES - 1 : lane]; }
int   br_lane_dir(int lane) { return lane < 2 ? 1 : -1; }
int   br_lane_at(float d) { int l = (int)floorf((BR_ROAD_HALF - d) / BR_LANE_W); return l < 0 ? 0 : l >= BR_LANES ? BR_LANES - 1 : l; }

int   br_track_count(void) { return W_NTRACKS; }
int   br_track_index(void) { return cur; }
const char *br_track_id(int i) { return W_TRACKS[i < 0 ? 0 : i >= W_NTRACKS ? W_NTRACKS - 1 : i].id; }
int   br_track_region(int i) { return W_TRACKS[i < 0 ? 0 : i >= W_NTRACKS ? W_NTRACKS - 1 : i].region; }
int   w_track_theme(void) { return T ? T->theme : 0; }
int   w_track_region(void) { return T ? T->region : 0; }
float w_track_snow(void) { return T ? T->snow_y : 0.0f; }

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

/* ---- spline */
static void bspl(float u, float *x, float *y)
{
    int n = T->ncp;
    float fl = floorf(u); int i = (int)fl; float t = u - fl;
    int i0 = ((i - 1) % n + n) % n, i1 = ((i) % n + n) % n, i2 = ((i + 1) % n + n) % n, i3 = ((i + 2) % n + n) % n;
    float b0 = (1 - t) * (1 - t) * (1 - t) / 6.0f, b1 = (3 * t * t * t - 6 * t * t + 4) / 6.0f;
    float b2 = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6.0f, b3 = t * t * t / 6.0f;
    *x = b0 * T->cp[i0][0] + b1 * T->cp[i1][0] + b2 * T->cp[i2][0] + b3 * T->cp[i3][0];
    *y = b0 * T->cp[i0][1] + b1 * T->cp[i1][1] + b2 * T->cp[i2][1] + b3 * T->cp[i3][1];
}

static void build_samples(void)
{
    static float dx_[MAXCP * DPS + 1], dz_[MAXCP * DPS + 1], cum[MAXCP * DPS + 1];
    int nd = T->ncp * DPS;
    for (int j = 0; j <= nd; j++) {
        float x, y;
        bspl((float)j / (float)DPS, &x, &y);
        dx_[j] = x; dz_[j] = -y;
        cum[j] = j == 0 ? 0 : cum[j - 1] + hypotf(dx_[j] - dx_[j - 1], dz_[j] - dz_[j - 1]);
    }
    Ltrue = cum[nd];
    NSEG = (int)floorf(Ltrue / BR_SEG_LEN + 0.5f);
    NS = NSEG * (int)BR_SEG_LEN;
    if (NS > MAXS || NSEG > BR_MAX_SEGS) pg_fatal("track too long (%d samples)", NS);
    DS = Ltrue / (float)NS;
    int shift = (int)T->start_off;
    for (int k = 0; k < NS; k++) {
        float a = (float)((k + shift) % NS) * DS;
        int lo = 0, hi = nd - 1;
        while (lo < hi) { int mid = (lo + hi + 1) / 2; if (cum[mid] <= a) lo = mid; else hi = mid - 1; }
        float seg = cum[lo + 1] - cum[lo], f = seg > 0 ? (a - cum[lo]) / seg : 0;
        S[k].x = dx_[lo] + (dx_[lo + 1] - dx_[lo]) * f; S[k].z = dz_[lo] + (dz_[lo + 1] - dz_[lo]) * f;
    }
    static float ang[MAXS], cv[MAXS];
    for (int k = 0; k < NS; k++) {
        int a = (k + NS - 1) % NS, b = (k + 1) % NS;
        float tx = S[b].x - S[a].x, tz = S[b].z - S[a].z, l = hypotf(tx, tz);
        S[k].tx = tx / l; S[k].tz = tz / l;
        ang[k] = atan2f(S[k].tx, -S[k].tz);
    }
    for (int k = 0; k < NS; k++) {
        int a = (k + NS - 1) % NS, b = (k + 1) % NS;
        cv[k] = wrap_pi(ang[b] - ang[a]) / (2.0f * DS);
    }
    for (int k = 0; k < NS; k++) {           /* smooth +-6 samples */
        float sum = 0;
        for (int o = -6; o <= 6; o++) sum += cv[(k + o + NS) % NS];
        S[k].curv = sum / 13.0f;
        float b = S[k].curv * 2.5f; b = b < -0.07f ? -0.07f : b > 0.07f ? 0.07f : b;
        S[k].bank = b;
    }
}

static void build_elevation(void)
{
    int n = T->nkn;
    const WKnot *K = T->kn;
    for (int k = 0; k < NS; k++) {
        float s = (float)k;
        const WKnot *a, *b; float sa, sb;
        if (s < K[0].s) { a = &K[n - 1]; sa = K[n - 1].s - (float)NS; b = &K[0]; sb = K[0].s; }
        else {
            int i = 0;
            while (i < n - 1 && s >= K[i + 1].s) i++;
            a = &K[i]; sa = K[i].s;
            if (i == n - 1) { b = &K[0]; sb = K[0].s + (float)NS; } else { b = &K[i + 1]; sb = K[i + 1].s; }
        }
        float h = sb - sa, t = (s - sa) / h, t2 = t * t, t3 = t2 * t;
        float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
        S[k].y = h00 * a->y + h10 * h * a->m + h01 * b->y + h11 * h * b->m;
        float d00 = 6 * t2 - 6 * t, d10 = 3 * t2 - 4 * t + 1, d01 = -6 * t2 + 6 * t, d11 = 3 * t2 - 2 * t;
        S[k].slope = (d00 * a->y + d10 * h * a->m + d01 * b->y + d11 * h * b->m) / h;
    }
}

static void build_features(void)
{
    static float wraw[MAXS];
    for (int k = 0; k < NS; k++) { S[k].flags = 0; S[k].sl = (uint8_t)T->side_l; S[k].sr = (uint8_t)T->side_r; wraw[k] = BR_WALL_HALF; }
    nfeats = 0;
    for (int i = 0; i < T->nft && nfeats < 48; i++) {
        const WFeat *f = &T->ft[i];
        feats[nfeats].flag = f->flag; feats[nfeats].s0 = f->s0; feats[nfeats].s1 = f->s1; nfeats++;
        int a = (int)ceilf(f->s0), b = (int)floorf(f->s1);
        if (b > NS - 1) b = NS - 1;
        for (int k = a; k <= b; k++) {
            S[k].flags |= (uint16_t)f->flag;
            if (f->flag & BR_TF_BRIDGE) wraw[k] = 8.4f;
            else if (f->flag == BR_TF_TUNNEL) wraw[k] = 8.5f;
            else if (f->flag == BR_TF_UNDERPASS) wraw[k] = 9.0f;
            else if (f->flag == BR_TF_WIDE) wraw[k] = 14.0f;
        }
    }
    for (int i = 0; i < T->nsd; i++) {
        int a = (int)ceilf(T->sd[i].s0), b = (int)floorf(T->sd[i].s1);
        if (b > NS - 1) b = NS - 1;
        for (int k = a; k <= b; k++) { S[k].sl = (uint8_t)T->sd[i].left; S[k].sr = (uint8_t)T->sd[i].right; }
    }
    for (int k = 0; k < NS; k++) {           /* soften wall width changes over +-12 samples */
        float sum = 0;
        for (int o = -12; o <= 12; o++) sum += wraw[(k + o + NS) % NS];
        S[k].wall = sum / 25.0f;
    }
}

int br_track_feature(int flag, int nth, float *s0, float *s1)
{
    for (int i = 0; i < nfeats; i++)
        if ((feats[i].flag & flag) == flag && nth-- == 0) { if (s0) *s0 = feats[i].s0; if (s1) *s1 = feats[i].s1; return 1; }
    return 0;
}

float br_track_tunnel(float s)
{
    float best = 0;
    for (int i = 0; i < nfeats; i++) {
        if (feats[i].flag != BR_TF_TUNNEL) continue;
        float d = br_track_delta(feats[i].s0, s), l = feats[i].s1 - feats[i].s0;
        float v = smooth01((d + 6.0f) / 16.0f) * (1.0f - smooth01((d - l - 6.0f) / 16.0f));
        if (v > best) best = v;
    }
    return best;
}

/* ================================================================ queries */
static inline void lerp_idx(float s, int *k0, int *k1, float *f)
{
    s = br_track_wrap(s);
    int k = (int)s; if (k >= NS) k = NS - 1;
    *k0 = k; *k1 = (k + 1) % NS; *f = s - (float)k;
}

void br_track_at(float s, BR_TrackPoint *o)
{
    int k0, k1; float f;
    lerp_idx(s, &k0, &k1, &f);
    const Smp *a = &S[k0], *b = &S[k1];
    float tx = a->tx + (b->tx - a->tx) * f, tz = a->tz + (b->tz - a->tz) * f, l = hypotf(tx, tz);
    tx /= l; tz /= l;
    float slope = a->slope + (b->slope - a->slope) * f, bank = a->bank + (b->bank - a->bank) * f;
    o->pos = pg_v3(a->x + (b->x - a->x) * f, a->y + (b->y - a->y) * f, a->z + (b->z - a->z) * f);
    float cth = 1.0f / sqrtf(1 + slope * slope), sth = slope * cth;
    o->tan = pg_v3(tx * cth, sth, tz * cth);
    float cb = cosf(bank), sb = sinf(bank);
    o->right = pg_v3(-tz * cb, -sb, tx * cb);
    o->up = pg_v3_norm(pg_v3_cross(o->right, o->tan));
    o->yaw = atan2f(tx, -tz);
    o->curv = a->curv + (b->curv - a->curv) * f;
    o->slope = slope; o->bank = bank;
    o->wall = a->wall + (b->wall - a->wall) * f;
    o->flags = a->flags; o->side_l = a->sl; o->side_r = a->sr;
}

float br_track_height(float s, float d)
{
    int k0, k1; float f;
    lerp_idx(s, &k0, &k1, &f);
    float y = S[k0].y + (S[k1].y - S[k0].y) * f, bank = S[k0].bank + (S[k1].bank - S[k0].bank) * f;
    return y - d * sinf(bank);
}

PG_V3 br_track_world(float s, float d)
{
    BR_TrackPoint p;
    br_track_at(s, &p);
    return pg_v3_add(p.pos, pg_v3_scale(p.right, d));
}

float br_track_wall(float s) { int k0, k1; float f; lerp_idx(s, &k0, &k1, &f); return S[k0].wall + (S[k1].wall - S[k0].wall) * f; }

int br_track_surface(float s, float d)
{
    float a = fabsf(d);
    if (a <= BR_ROAD_HALF) return BR_SURF_ROAD;
    if (a <= BR_ROAD_HALF + BR_KERB_W) return BR_SURF_KERB;
    if (a <= br_track_wall(s)) return BR_SURF_VERGE;
    return BR_SURF_WALL;
}

float br_track_nearest(float x, float z, float hint, float *dout)
{
    if (!isfinite(x) || !isfinite(z)) {                       /* never search with NaN: answer the hint (or 0) on the centre line */
        if (dout) *dout = 0.0f;
        return br_track_wrap(hint < 0 ? 0.0f : hint);
    }
    float s = hint;
    if (hint < 0) {                           /* global search, coarse then local */
        float best = 1e30f; int bk = 0;
        for (int k = 0; k < NS; k += 4) {
            float dx = x - S[k].x, dz = z - S[k].z, d2 = dx * dx + dz * dz;
            if (d2 < best) { best = d2; bk = k; }
        }
        s = (float)bk;
    }
    for (int it = 0; it < 6; it++) {
        int k0, k1; float f;
        lerp_idx(s, &k0, &k1, &f);
        const Smp *a = &S[k0], *b = &S[k1];
        float px = a->x + (b->x - a->x) * f, pz = a->z + (b->z - a->z) * f;
        float tx = a->tx + (b->tx - a->tx) * f, tz = a->tz + (b->tz - a->tz) * f, l = hypotf(tx, tz); tx /= l; tz /= l;
        float curv = a->curv + (b->curv - a->curv) * f;
        float dx = x - px, dz = z - pz;
        float along = dx * tx + dz * tz, dd = -dx * tz + dz * tx;
        float den = 1.0f - curv * dd; if (den < 0.3f) den = 0.3f;
        float step = along / den;
        if (step > 8) step = 8; else if (step < -8) step = -8;
        s += step;
        if (fabsf(step) < 0.005f) break;
    }
    if (dout) {
        int k0, k1; float f;
        lerp_idx(s, &k0, &k1, &f);
        const Smp *a = &S[k0], *b = &S[k1];
        float px = a->x + (b->x - a->x) * f, pz = a->z + (b->z - a->z) * f;
        float tx = a->tx + (b->tx - a->tx) * f, tz = a->tz + (b->tz - a->tz) * f, l = hypotf(tx, tz); tx /= l; tz /= l;
        *dout = -(x - px) * tz + (z - pz) * tx;
    }
    return br_track_wrap(s);
}

void br_track_visible(PG_V3 eye, float yaw, float fov_deg, float dist, BR_Vis *out)
{
    out->n = 0;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float hf = atanf(tanf(fov_deg * 0.5f * PG_PI / 180.0f) * (float)PG_W / (float)PG_H) + 0.2f;   /* half horizontal fov + margin */
    for (int i = 0; i < NSEG; i++) {
        int k = (int)(((float)i + 0.5f) * BR_SEG_LEN);
        float dx = S[k].x - eye.x, dz = S[k].z - eye.z, dd = hypotf(dx, dz);
        if (dd > dist + 24) continue;
        if (dd > 70.0f) {
            float c = (dx * fx + dz * fz) / dd;
            float widen = asinf(fminf(1.0f, 60.0f / dd));         /* apparent size of a 24 m segment plus its verges */
            float ang = acosf(c > 1 ? 1 : c < -1 ? -1 : c);
            if (ang > hf + widen) continue;
        }
        if (out->n < BR_MAX_VIS) { out->seg[out->n] = i; out->dist[out->n] = dd; out->n++; }
    }
    for (int i = 1; i < out->n; i++) {                            /* far to near (insertion sort: at most ~70 entries) */
        int sg = out->seg[i]; float dd = out->dist[i]; int j = i - 1;
        while (j >= 0 && out->dist[j] < dd) { out->seg[j + 1] = out->seg[j]; out->dist[j + 1] = out->dist[j]; j--; }
        out->seg[j + 1] = sg; out->dist[j + 1] = dd;
    }
}

/* ================================================================ rules, grid, respawn, lanes */
const BR_TrackRules *br_track_rules(void) { return &rules; }

static int in_feature(int flag, float s, float before, float after)
{
    for (int i = 0; i < nfeats; i++)
        if (feats[i].flag & flag) {
            float a = br_track_delta(feats[i].s0 - before, s), l = feats[i].s1 - feats[i].s0 + before + after;
            if (a >= 0 && a <= l) return 1;
        }
    return 0;
}

int br_track_traffic_ok(float s)
{
    if (in_feature(BR_TF_JUMP, s, 30.0f, 70.0f)) return 0;
    if (in_feature(BR_TF_UNDERPASS, s, 10.0f, 10.0f)) return 0;
    return 1;
}

int br_track_grid(int n, BR_GridSlot *out)
{
    if (n > 6) n = 6;
    for (int i = 0; i < n; i++) {
        int row = i / 2, col = i % 2;
        float s = -(6.0f + 9.0f * (float)row + 4.5f * (float)col);
        out[i].s = br_track_wrap(s);
        out[i].lane = col == 0 ? 1 : 0;
        out[i].d = br_lane_centre(out[i].lane);
        out[i].row = row;
    }
    return n;
}

void br_track_respawn(float s, BR_Respawn *out)
{
    s = br_track_wrap(s);
    int safe = 1;
    for (int i = 0; i < nfeats; i++) {
        if (!(feats[i].flag & BR_TF_JUMP)) continue;
        float a = br_track_delta(feats[i].s0 - 60.0f, s), l = feats[i].s1 - feats[i].s0 + 60.0f + 60.0f;
        if (a >= 0 && a <= l) { s = br_track_wrap(feats[i].s0 - 70.0f); safe = 0; }      /* before the valley, never in the air */
    }
    BR_TrackPoint p; br_track_at(s, &p);
    out->s = s; out->d = 3.6f; out->yaw = p.yaw; out->pos = br_track_world(s, 3.6f); out->safe = safe;
}

void br_track_lanes(float s, BR_Lanes *out)
{
    (void)s;
    for (int i = 0; i < BR_LANES; i++) { out->d[i] = br_lane_centre(i); out->dir[i] = br_lane_dir(i); }
}

/* ================================================================ ground profile */
typedef struct { float o, y; int mat; PG_Color tint; } GPt;
#define GT(o_, y_, m_, r, g, b) (GPt){ (o_), (y_), (m_), { (r), (g), (b), 255 } }

int w_track_ground_mat(int type, float y_avg, int base)
{
    float sy = T ? T->snow_y : 0.0f;
    (void)type;
    if (sy <= 0 || y_avg < sy) return base;
    if (base == W2_ROCK || base == W2_CUT || base == W2_CLIFF) return W2_SNOWROCK;
    if (base == W2_GRASS || base == W2_HILL || base == W2_FOREST || base == W2_VALLEY || base == W2_GRAVEL) return W2_SNOW;
    return base;
}

/* points from the barrier outward; strip i (between points i and i+1) is painted with out[i].mat */
static int ground_profile(int side, float ye, GPt out[5])
{
    int region = T->region;
    switch (side) {
    case BR_SIDE_CLIFF: {
        float drop = ye - 1.8f - (BR_SEA_Y + 0.35f);
        if (drop < 0.6f) drop = 0.6f;
        float run = drop / 1.15f;
        out[0] = GT(0.0f, ye - 0.15f, W2_GRASS, 255, 255, 255);
        out[1] = GT(3.0f, ye - 0.55f, W2_GRASS, 235, 240, 225);
        out[2] = GT(6.0f, ye - 1.8f, W2_CLIFF, 255, 255, 255);
        out[3] = GT(6.0f + run, BR_SEA_Y + 0.35f, W2_SAND, 255, 255, 255);
        out[4] = GT(6.0f + run + 9.0f, BR_SEA_Y + 0.12f, 0, 255, 255, 255);
        return 5;
    }
    case BR_SIDE_HILL:
        out[0] = GT(0.0f, ye - 0.15f, W2_GRASS, 255, 255, 255);
        out[1] = GT(4.0f, ye - 0.35f, W2_HILL, 255, 255, 255);
        out[2] = GT(22.0f, ye + 7.5f, W2_HILL, 215, 215, 205);
        out[3] = GT(52.0f, ye + 19.0f, W2_ROCK, 170, 165, 160);
        out[4] = GT(90.0f, ye + 27.0f, 0, 150, 150, 150);
        return 5;
    case BR_SIDE_FLAT:
        out[0] = GT(0.0f, ye - 0.15f, W2_GRASS, 255, 255, 255);
        out[1] = GT(5.0f, ye - 0.40f, W2_GRASS, 240, 245, 230);
        out[2] = GT(28.0f, ye - 0.9f, W2_SAND, 255, 255, 255);
        return 3;
    case BR_SIDE_CITY:
        out[0] = GT(0.0f, ye - 0.15f, W2_PAVE, 255, 255, 255);
        out[1] = GT(5.0f, ye - 0.15f, W2_CITY, 255, 255, 255);
        out[2] = GT(60.0f, ye - 0.15f, W2_CITY, 220, 220, 230);
        return 3;
    case BR_SIDE_ROCKCUT:
        out[0] = GT(0.0f, ye - 0.3f, W2_GRAVEL, 255, 255, 255);
        out[1] = GT(2.4f, ye - 0.5f, W2_CUT, 255, 255, 255);
        out[2] = GT(9.0f, ye + 14.0f, W2_CUT, 235, 235, 235);
        out[3] = GT(26.0f, ye + 30.0f, W2_ROCK, 200, 200, 205);
        out[4] = GT(70.0f, ye + 46.0f, 0, 170, 175, 185);
        return 5;
    case BR_SIDE_FOREST:
        out[0] = GT(0.0f, ye - 0.15f, W2_GRASS, 255, 255, 255);
        out[1] = GT(4.0f, ye - 0.3f, W2_FOREST, 255, 255, 255);
        out[2] = GT(30.0f, ye + 3.0f, W2_FOREST, 230, 235, 230);
        out[3] = GT(80.0f, ye + 16.0f, W2_FOREST, 190, 195, 200);
        return 4;
    case BR_SIDE_DROP: {
        float low = ye - 110.0f; if (low < 3.0f) low = 3.0f;
        out[0] = GT(0.0f, ye - 0.2f, W2_GRASS, 255, 255, 255);
        out[1] = GT(2.5f, ye - 0.5f, W2_FOREST, 255, 255, 255);
        out[2] = GT(8.0f, ye - 14.0f, W2_FOREST, 215, 215, 215);
        out[3] = GT(26.0f, ye - 48.0f > low ? ye - 48.0f : low, W2_VALLEY, 190, 195, 200);
        out[4] = GT(70.0f, low, 0, 170, 175, 185);
        return 5;
    }
    case BR_SIDE_WATER:
        if (region == BR_REGION_MOUNTAIN) {                       /* the reservoir: a lake just below the crest */
            float wl = ye - 2.8f;
            out[0] = GT(0.0f, ye - 0.2f, W2_GRASS, 255, 255, 255);
            out[1] = GT(2.5f, ye - 0.5f, W2_GRAVEL, 255, 255, 255);
            out[2] = GT(3.6f, wl, W2_WATER, 255, 255, 255);
            out[3] = GT(110.0f, wl, 0, 255, 255, 255);
            return 4;
        }
        out[0] = GT(0.0f, ye - 0.15f, W2_PAVE, 255, 255, 255);        /* a quay and the harbour */
        out[1] = GT(3.4f, ye - 0.15f, W2_PAVE, 255, 255, 255);
        out[2] = GT(3.8f, BR_SEA_Y + 0.35f, W2_WATER, 255, 255, 255);
        out[3] = GT(110.0f, BR_SEA_Y + 0.3f, 0, 255, 255, 255);
        return 4;
    case BR_SIDE_DAMFACE: {
        float low = ye - 90.0f; if (low < 3.0f) low = 3.0f;
        out[0] = GT(0.0f, ye - 0.2f, W2_DAM, 255, 255, 255);
        out[1] = GT(1.6f, ye - 1.2f, W2_DAM, 245, 245, 245);
        out[2] = GT(14.0f, ye - 70.0f > low ? ye - 70.0f : low, W2_DAM, 215, 215, 220);
        out[3] = GT(40.0f, low, W2_VALLEY, 190, 195, 200);
        return 4;
    }
    default:
        return 0;
    }
}

float br_track_ground(float s, int side, float o)
{
    BR_TrackPoint p; br_track_at(s, &p);
    PG_V3 e = pg_v3_add(p.pos, pg_v3_scale(p.right, side * p.wall));
    GPt g[5];
    int n = ground_profile(side < 0 ? p.side_l : p.side_r, e.y, g);
    if (n == 0) return BR_SEA_Y;
    if (o <= 0) return g[0].y;
    for (int i = 0; i + 1 < n; i++)
        if (o <= g[i + 1].o) { float f = (o - g[i].o) / (g[i + 1].o - g[i].o); return g[i].y + (g[i + 1].y - g[i].y) * f; }
    return g[n - 1].y;
}

/* ================================================================ road meshes */
typedef struct {
    PG_Mesh *g_a[3], *g_b[3];                  /* ground [lod]: as built (ascending s) / blocks reversed (descending s) */
    PG_Mesh *r_a[3], *r_b[3];                  /* road, kerbs, barriers */
    PG_Mesh *t_a[3], *t_b[3];                  /* tunnel shell (unlit) */
    PG_Mesh *u_a, *u_b;                        /* structures under the road surface (deck underside, piers): drawn before the road */
    PG_Mesh *s_a, *s_b;                        /* structures over it (towers, cables, underpass cross-road, dam tower): drawn after */
    PG_V3 origin;
} SegMesh;
static SegMesh *SM;
static const float RCELL[3] = { 3.0f, 12.0f, 24.0f };      /* road cells: short near the camera (the software rasteriser loses huge clipped quads) */
static const float GCELL[3] = { 4.0f, 24.0f, 24.0f };
static const float TCELL[3] = { 6.0f, 12.0f, 24.0f };

static PG_V3 rowp(const BR_TrackPoint *p, float d) { return pg_v3_add(p->pos, pg_v3_scale(p->right, d)); }
static PG_V3 rowh(const BR_TrackPoint *p, float d, float dy) { PG_V3 v = rowp(p, d); v.y += dy; return v; }
static PG_V3 hright(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(-p->tan.z, 0, p->tan.x)); }
static PG_Color mulc(PG_Color a, PG_Color t, float m)
{
    float r = a.r * t.r / 255.0f * m, g = a.g * t.g / 255.0f * m, b = a.b * t.b / 255.0f * m;
    return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b));
}

static float lamp_b(float s, int lod)          /* tunnel lighting pools: 1 under a lamp (every 12 m), 0.5 between; averaged when cells are long */
{
    if (lod > 0) return 0.78f;
    float ph = fmodf(s, 12.0f) / 12.0f;
    float t = ph < 0.5f ? ph * 2 : (1 - ph) * 2;
    return 1.0f - 0.5f * t;
}

static float under_dark(float s)               /* darkening beneath the cross-road of an underpass */
{
    float f = 1.0f;
    for (int i = 0; i < nfeats; i++) {
        if (feats[i].flag != BR_TF_UNDERPASS) continue;
        float mid = 0.5f * (feats[i].s0 + feats[i].s1), ds = fabsf(br_track_delta(mid, s));
        f *= 1.0f - 0.55f * smooth01(1.0f - ds / 12.0f);
    }
    return f;
}

typedef struct { int tun, lod; } CCtx;
static PG_Color cell_col(const CCtx *c, float s, float d, float mul)
{
    if (c->tun) { float l = lamp_b(s, c->lod) * mul; l = l > 1 ? 1 : l; return pg_rgb((uint8_t)(255 * l), (uint8_t)(244 * l), (uint8_t)(222 * l)); }
    return w_shade(s, d, mul * under_dark(s));
}

/* quad spanning d0..d1 across the road between samples A and B, uv rect `uv` (u across, v along) */
static void road_quad(BR_MB *mb, const BR_TrackPoint *A, const BR_TrackPoint *B, float sa, float sb, float d0, float d1, float dy, BR_UV uv, const CCtx *c)
{
    PG_V3 up = pg_v3(0, 1, 0);
    PG_V3 p[4] = { rowh(A, d0, dy), rowh(A, d1, dy), rowh(B, d1, dy), rowh(B, d0, dy) };
    PG_Color col[4] = { cell_col(c, sa, d0, 1.0f), cell_col(c, sa, d1, 1.0f), cell_col(c, sb, d1, 1.0f), cell_col(c, sb, d0, 1.0f) };
    float t[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
    br_mb_quad(mb, p, t, col, &up, 0);
}

static int jersey_here(const BR_TrackPoint *A) { return T->region == BR_REGION_CITY || (A->flags & (BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS | BR_TF_VIADUCT)); }

static void road_cell(BR_MB *mb, float s_a, float cell, int lod)
{
    BR_TrackPoint A, B;
    float s_b = s_a + cell;
    br_track_at(s_a, &A); br_track_at(s_b, &B);
    CCtx cc = { ((A.flags | B.flags) & BR_TF_TUNNEL) != 0, lod };
    float wA = A.wall, wB = B.wall;
    PG_V3 up = pg_v3(0, 1, 0);

    if (lod == 0) {                                                  /* near: four strips, so no quad is huge once clipped */
        BR_UV au = w1_uv(W1_ASPHALT);
        for (int q = 0; q < 4; q++) {
            float f0 = (float)q / 4.0f, f1 = (float)(q + 1) / 4.0f;
            BR_UV sub = { au.u0 + (au.u1 - au.u0) * f0, au.v0, au.u0 + (au.u1 - au.u0) * f1, au.v1 };
            road_quad(mb, &A, &B, s_a, s_b, -BR_ROAD_HALF + 2.0f * BR_ROAD_HALF * f0, -BR_ROAD_HALF + 2.0f * BR_ROAD_HALF * f1, 0.0f, sub, &cc);
        }
    } else road_quad(mb, &A, &B, s_a, s_b, -BR_ROAD_HALF, BR_ROAD_HALF, 0.0f, w1_uv(W1_ASPHALT), &cc);
    /* markings: edge lines, double centre line, dashed lane lines (3.6 m either side of the centre) with a 12 m period at every LOD */
    BR_UV white = w1_uv(W1_WHITE), dbl = w1_uv(W1_DBL);
    for (int side = -1; side <= 1; side += 2) {
        float e0 = side * 6.62f, e1 = side * 6.90f;
        road_quad(mb, &A, &B, s_a, s_b, e0 < e1 ? e0 : e1, e0 < e1 ? e1 : e0, 0.014f, white, &cc);
    }
    road_quad(mb, &A, &B, s_a, s_b, -0.45f, 0.45f, 0.014f, dbl, &cc);
    for (float sd = floorf(s_a / 12.0f) * 12.0f; sd < s_b; sd += 12.0f) {
        float a0 = sd < s_a ? s_a : sd, a1 = sd + 6.0f > s_b ? s_b : sd + 6.0f;
        if (a1 <= a0 + 0.01f) continue;
        BR_TrackPoint P, Q;
        br_track_at(a0, &P); br_track_at(a1, &Q);
        for (int side = -1; side <= 1; side += 2) road_quad(mb, &P, &Q, a0, a1, side * 3.5f - 0.1f, side * 3.5f + 0.1f, 0.014f, white, &cc);
    }
    /* kerb and shoulder */
    for (int side = -1; side <= 1; side += 2) {
        BR_UV uv = w1_uv(W1_KERB);
        float kerb_end = BR_ROAD_HALF + BR_KERB_W;
        float wl = wA < wB ? wA : wB;
        float k1A = wA < 9.65f ? wA : 9.6f, k1B = wB < 9.65f ? wB : 9.6f;
        float uw = uv.u1 - uv.u0, fa = (k1A - BR_ROAD_HALF) / 2.4f, fb = (k1B - BR_ROAD_HALF) / 2.4f;
        float f = 0.5f * (fa + fb); if (f > 1) f = 1;
        PG_V3 p[4] = { rowh(&A, side * BR_ROAD_HALF, 0.012f), rowh(&A, side * k1A, 0.0f), rowh(&B, side * k1B, 0.0f), rowh(&B, side * BR_ROAD_HALF, 0.012f) };
        PG_Color col[4] = { cell_col(&cc, s_a, side * BR_ROAD_HALF, 1), cell_col(&cc, s_a, side * k1A, 1), cell_col(&cc, s_b, side * k1B, 1), cell_col(&cc, s_b, side * BR_ROAD_HALF, 1) };
        float t[8] = { uv.u0, uv.v1, uv.u0 + uw * f, uv.v1, uv.u0 + uw * f, uv.v0, uv.u0, uv.v0 };
        br_mb_quad(mb, p, t, col, &up, 0);
        (void)kerb_end; (void)wl;
        if (wA > 9.7f || wB > 9.7f) {                              /* gravel run-off between the kerb and a set-back barrier */
            float g0A = 9.6f, g0B = 9.6f, g1A = wA > 9.6f ? wA : 9.6f, g1B = wB > 9.6f ? wB : 9.6f;
            PG_V3 q[4] = { rowh(&A, side * g0A, 0.0f), rowh(&A, side * g1A, -0.05f), rowh(&B, side * g1B, -0.05f), rowh(&B, side * g0B, 0.0f) };
            PG_Color gc[4] = { cell_col(&cc, s_a, side * g0A, 1), cell_col(&cc, s_a, side * g1A, 1), cell_col(&cc, s_b, side * g1B, 1), cell_col(&cc, s_b, side * g0B, 1) };
            BR_UV gu = w1_uv(W1_GRAVEL);
            float gt[8] = { gu.u0, gu.v1, gu.u1, gu.v1, gu.u1, gu.v0, gu.u0, gu.v0 };
            br_mb_quad(mb, q, gt, gc, &up, 0);
        }
    }
    if (cc.tun) return;                                            /* the tunnel shell takes the place of the barrier */
    /* barriers: inner face and top */
    int jersey = jersey_here(&A);
    float h = jersey ? 0.85f : 0.9f;
    BR_UV uvf = w1_uv(jersey ? W1_JERSEY : W1_BARRIER);
    for (int side = -1; side <= 1; side += 2) {
        PG_V3 inward = pg_v3_scale(hright(&A), (float)-side);
        PG_V3 p[4] = { rowh(&A, side * wA, 0), rowh(&B, side * wB, 0), rowh(&B, side * wB, h), rowh(&A, side * wA, h) };
        PG_Color col[4] = { cell_col(&cc, s_a, side * wA, 1), cell_col(&cc, s_b, side * wB, 1), cell_col(&cc, s_b, side * wB, 1), cell_col(&cc, s_a, side * wA, 1) };
        float t[8] = { uvf.u0, uvf.v0, uvf.u0, uvf.v1, uvf.u1, uvf.v1, uvf.u1, uvf.v0 };
        br_mb_quad(mb, p, t, col, &inward, 0);
        float tu = uvf.u0 + 0.55f * (uvf.u1 - uvf.u0), tw = 0.04f * (uvf.u1 - uvf.u0);
        PG_V3 q[4] = { rowh(&A, side * wA, h), rowh(&A, side * (wA + 0.35f), h), rowh(&B, side * (wB + 0.35f), h), rowh(&B, side * wB, h) };
        float tt[8] = { tu, uvf.v0, tu + tw, uvf.v0, tu + tw, uvf.v1, tu, uvf.v1 };
        br_mb_quad(mb, q, tt, col, &up, 0);
    }
}

/* ---- ground beside the road */
static void ground_cell(BR_MB *mb, float s_a, float cell)
{
    BR_TrackPoint A, B;
    float s_b = s_a + cell;
    br_track_at(s_a, &A); br_track_at(s_b, &B);
    int tun = (A.flags & BR_TF_TUNNEL) != 0 && (B.flags & BR_TF_TUNNEL) != 0;
    float wA = A.wall, wB = B.wall;
    PG_V3 up = pg_v3(0, 1, 0);
    uint32_t seed = (uint32_t)(s_a * 7.0f) * 2654435761u;
    float jit = 0.92f + 0.16f * (float)((seed >> 8) & 255u) / 255.0f;

    for (int side = -1; side <= 1; side += 2) {
        int type = side < 0 ? A.side_l : A.side_r, typeB = side < 0 ? B.side_l : B.side_r;
        if (type == BR_SIDE_NONE || typeB == BR_SIDE_NONE) continue;
        GPt ga[5], gb[5];
        float yeA = rowp(&A, side * wA).y, yeB = rowp(&B, side * wB).y;
        int na = ground_profile(type, yeA, ga), nb = ground_profile(typeB, yeB, gb);
        int n = na < nb ? na : nb;
        PG_V3 hA = hright(&A), hB = hright(&B);
        PG_V3 sa = pg_v3_add(pg_v3(A.pos.x, 0, A.pos.z), pg_v3_scale(hA, side * (wA + 0.35f))), sb = pg_v3_add(pg_v3(B.pos.x, 0, B.pos.z), pg_v3_scale(hB, side * (wB + 0.35f)));
        for (int i = 0; i + 1 < n; i++) {
            PG_V3 p[4];
            p[0] = pg_v3_add(sa, pg_v3_scale(hA, side * ga[i].o)); p[0].y = ga[i].y;
            p[1] = pg_v3_add(sa, pg_v3_scale(hA, side * ga[i + 1].o)); p[1].y = ga[i + 1].y;
            p[2] = pg_v3_add(sb, pg_v3_scale(hB, side * gb[i + 1].o)); p[2].y = gb[i + 1].y;
            p[3] = pg_v3_add(sb, pg_v3_scale(hB, side * gb[i].o)); p[3].y = gb[i].y;
            float yavg = 0.25f * (p[0].y + p[1].y + p[2].y + p[3].y);
            int mat = w_track_ground_mat(type, yavg, ga[i].mat);
            int snow = mat == W2_SNOW || mat == W2_SNOWROCK;
            PG_Color c[4];
            for (int k = 0; k < 4; k++) {
                int sec = (k == 0 || k == 3) ? i : i + 1;
                PG_Color t = (k < 2 ? ga : gb)[sec].tint;
                if (snow) t = pg_rgb(255, 255, 255);
                float so = side * ((k < 2 ? wA : wB) + 0.35f + (k < 2 ? ga : gb)[sec].o);
                float sk = k < 2 ? s_a : s_b;
                c[k] = mulc(w_shade(sk, so, jit), t, 1.0f);
            }
            BR_UV uv = w2_uv(mat);
            if (((int)(s_a / cell)) & 1) { float t0 = uv.u0; uv.u0 = uv.u1; uv.u1 = t0; }
            br_mb_quad_uv(mb, p, uv, c, &up, 0);
        }
    }
    if (!tun) return;
    /* the block over the tunnel (lit, drawn over the ground) */
    static const float prof_hill[7][2] = { { -30, -1.5f }, { -23, 6 }, { -12, 10.5f }, { 0, 12 }, { 12, 10.5f }, { 23, 6 }, { 30, -1.5f } };
    static const float prof_slab[7][2] = { { -30, -1.5f }, { -29, 8.5f }, { -12, 9.2f }, { 0, 9.2f }, { 12, 9.2f }, { 29, 8.5f }, { 30, -1.5f } };
    const float (*prof)[2] = T->region == BR_REGION_CITY ? prof_slab : prof_hill;
    int topmat = T->region == BR_REGION_CITY ? W2_PAVE : T->region == BR_REGION_MOUNTAIN ? W2_ROCK : W2_HILL;
    int sidemat = T->region == BR_REGION_CITY ? W2_CITY : W2_ROCK;
    topmat = w_track_ground_mat(0, A.pos.y + 10.0f, topmat);
    sidemat = w_track_ground_mat(0, A.pos.y + 6.0f, sidemat);
    for (int i = 0; i + 1 < 7; i++) {
        PG_V3 p[4];
        p[0] = rowp(&A, prof[i][0]); p[0].y = A.pos.y + prof[i][1]; p[1] = rowp(&A, prof[i + 1][0]); p[1].y = A.pos.y + prof[i + 1][1];
        p[2] = rowp(&B, prof[i + 1][0]); p[2].y = B.pos.y + prof[i + 1][1]; p[3] = rowp(&B, prof[i][0]); p[3].y = B.pos.y + prof[i][1];
        PG_Color c[4];
        for (int k = 0; k < 4; k++) c[k] = w_shade(k < 2 ? s_a : s_b, prof[i + (k == 1 || k == 2)][0], 0.9f);
        br_mb_quad_uv(mb, p, w2_uv((i == 2 || i == 3) ? topmat : sidemat), c, &up, 0);
    }
    if (T->region == BR_REGION_COAST)
        for (int side = -1; side <= 1; side += 2) {          /* sheer skirts down to the sea beside the block */
            float o = side * 30.0f;
            PG_V3 p[4] = { rowp(&A, o), rowp(&B, o), rowp(&B, o), rowp(&A, o) };
            p[0].y = A.pos.y - 1.5f; p[1].y = B.pos.y - 1.5f; p[2].y = BR_SEA_Y + 0.3f; p[3].y = BR_SEA_Y + 0.3f;
            PG_V3 out = pg_v3_scale(hright(&A), (float)side);
            br_mb_quad_uv(mb, p, w2_uv(W2_CLIFF), NULL, &out, 0);
        }
}

/* ---- tunnel shell */
#define RING 9
static void ring_pts(const BR_TrackPoint *p, PG_V3 out[RING], float shrink)
{
    float wx = p->wall - shrink;
    static const float cs[7] = { -1.0f, -0.8660254f, -0.5f, 0.0f, 0.5f, 0.8660254f, 1.0f };
    static const float sn[7] = { 0.0f, 0.5f, 0.8660254f, 1.0f, 0.8660254f, 0.5f, 0.0f };
    out[0] = rowh(p, -wx, 0.0f);
    for (int j = 0; j < 7; j++) out[1 + j] = rowh(p, cs[j] * wx, 2.6f + sn[j] * 4.6f);
    out[8] = rowh(p, wx, 0.0f);
}

static void tunnel_cell(BR_MB *mb, float s_a, float cell, int lod)
{
    BR_TrackPoint A, B;
    br_track_at(s_a, &A); br_track_at(s_a + cell, &B);
    if (!(A.flags & BR_TF_TUNNEL) || !(B.flags & BR_TF_TUNNEL)) return;
    PG_V3 ra[RING], rb[RING];
    ring_pts(&A, ra, 0); ring_pts(&B, rb, 0);
    float la = lamp_b(s_a, lod), lb = lamp_b(s_a + cell, lod);
    BR_UV uv = w1_uv(W1_TUNNEL);
    for (int j = 0; j + 1 < RING; j++) {
        PG_V3 inward = pg_v3_norm(pg_v3_sub(rowh(&A, 0, 3.0f), pg_v3_scale(pg_v3_add(ra[j], ra[j + 1]), 0.5f)));
        if (j == 0 || j == RING - 2) inward = pg_v3_scale(hright(&A), j == 0 ? 1.0f : -1.0f);
        PG_V3 p[4] = { ra[j], ra[j + 1], rb[j + 1], rb[j] };
        float shade0 = 0.55f + 0.30f * (float)j / 4.0f, shade1 = 0.55f + 0.30f * (float)(j + 1) / 4.0f;
        if (j >= 4) { shade0 = 0.55f + 0.30f * (float)(8 - j) / 4.0f; shade1 = 0.55f + 0.30f * (float)(7 - j) / 4.0f; }
        PG_Color c[4];
        float f[4] = { shade0 * la, shade1 * la, shade1 * lb, shade0 * lb };
        for (int k = 0; k < 4; k++) { float v = f[k] > 1 ? 1 : f[k]; c[k] = pg_rgb((uint8_t)(255 * v), (uint8_t)(238 * v), (uint8_t)(205 * v)); }
        float t[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
        br_mb_quad(mb, p, t, c, &inward, 0);
    }
    /* ceiling lamp strip: lamps every 12 m */
    for (float sl = ceilf(s_a / 12.0f) * 12.0f; sl < s_a + cell - 0.01f; sl += 12.0f) {
        BR_TrackPoint L0, L1;
        br_track_at(sl - 0.6f, &L0); br_track_at(sl + 0.6f, &L1);
        PG_V3 p[4] = { rowh(&L0, -1.0f, 7.1f), rowh(&L0, 1.0f, 7.1f), rowh(&L1, 1.0f, 7.1f), rowh(&L1, -1.0f, 7.1f) };
        PG_V3 down = pg_v3(0, -1, 0);
        br_mb_quad_uv(mb, p, w1_uv(W1_LAMP), NULL, &down, 0);
    }
}

/* portal faces: the wall around the arch where the road enters / leaves the block (lit) */
static void emit_portal(BR_MB *mb, float s, int facing)
{
    BR_TrackPoint P; br_track_at(s, &P);
    static const float prof[7][2] = { { -30, -1.5f }, { -23, 6 }, { -12, 10.5f }, { 0, 12 }, { 12, 10.5f }, { 23, 6 }, { 30, -1.5f } };
    static const float slab[7][2] = { { -30, -1.5f }, { -29, 8.5f }, { -12, 9.2f }, { 0, 9.2f }, { 12, 9.2f }, { 29, 8.5f }, { 30, -1.5f } };
    const float (*pr)[2] = T->region == BR_REGION_CITY ? slab : prof;
    PG_V3 arch[RING];
    ring_pts(&P, arch, -0.5f);
    PG_V3 outline[7];
    for (int i = 0; i < 7; i++) { outline[i] = rowp(&P, pr[i][0]); outline[i].y = P.pos.y + pr[i][1]; }
    float cum[7] = { 0 };
    for (int i = 1; i < 7; i++) cum[i] = cum[i - 1] + pg_v3_len(pg_v3_sub(outline[i], outline[i - 1]));
    PG_V3 op[RING];
    for (int j = 0; j < RING; j++) {
        float a = cum[6] * (float)j / (float)(RING - 1);
        int i = 0; while (i < 5 && cum[i + 1] < a) i++;
        float f = (a - cum[i]) / (cum[i + 1] - cum[i]);
        op[j] = pg_v3_lerp(outline[i], outline[i + 1], f);
    }
    PG_V3 hint = pg_v3_scale(P.tan, (float)facing);
    BR_UV uv = w1_uv(W1_CONCRETE);
    for (int j = 0; j + 1 < RING; j++) {
        PG_V3 p[4] = { op[j], op[j + 1], arch[j + 1], arch[j] };
        PG_Color c[4]; for (int k = 0; k < 4; k++) c[k] = w_shade(s, 0, 1.0f);
        br_mb_quad_uv(mb, p, uv, c, &hint, 0);
    }
}

/* ---- structures: bridge deck, towers and cables; viaduct piers; underpass cross-road; dam intake tower */
static int feat_at(int flag, float s, float *s0, float *s1)
{
    for (int i = 0; i < nfeats; i++)
        if (feats[i].flag == flag || ((feats[i].flag & flag) == flag && flag != BR_TF_BRIDGE)) {
            float a = br_track_delta(feats[i].s0, s);
            if (a >= 0 && a <= feats[i].s1 - feats[i].s0) { *s0 = feats[i].s0; *s1 = feats[i].s1; return 1; }
        }
    return 0;
}

static float floor_y(void) { return T->region == BR_REGION_COAST ? BR_SEA_Y - 1.0f : 0.0f; }

static void structure_cell(BR_MB *mb, float s_a, float cell, int pass)
{
    BR_TrackPoint A, B;
    br_track_at(s_a, &A); br_track_at(s_a + cell, &B);
    PG_V3 down = pg_v3(0, -1, 0);
    BR_UV cu = w1_uv(W1_CONCRETE);
    float mid = s_a + cell * 0.5f;
    if ((A.flags & BR_TF_BRIDGE) && pass == 0) {
        int viaduct = (A.flags & BR_TF_VIADUCT) != 0;
        float hw = 9.2f, th = viaduct ? 2.2f : 1.7f;
        PG_Color cA = w_shade(s_a, 0, 0.8f), cB = w_shade(s_a + cell, 0, 0.8f);
        PG_Color cf[4] = { cA, cA, cB, cB };
        PG_V3 p[4] = { rowh(&A, -hw, -th), rowh(&A, hw, -th), rowh(&B, hw, -th), rowh(&B, -hw, -th) };
        br_mb_quad_uv(mb, p, cu, cf, &down, 0);                                     /* underside */
        for (int side = -1; side <= 1; side += 2) {                                 /* fascia */
            PG_V3 out = pg_v3_scale(hright(&A), (float)side);
            PG_V3 f[4] = { rowh(&A, side * hw, -th), rowh(&B, side * hw, -th), rowh(&B, side * hw, 0.1f), rowh(&A, side * hw, 0.1f) };
            br_mb_quad_uv(mb, f, cu, cf, &out, 0);
        }
        float pitch = viaduct ? 60.0f : 48.0f;
        if (fmodf(mid + 12.0f, pitch) < cell) {                                     /* pier */
            PG_V3 c = pg_v3_lerp(rowp(&A, 0), rowp(&B, 0), 0.5f);
            float top = c.y - th, bot = floor_y();
            PG_V3 ax = pg_v3_norm(pg_v3(-A.tan.z, 0, A.tan.x)), az = pg_v3_norm(pg_v3(A.tan.x, 0, A.tan.z));
            float wpier = viaduct ? 1.4f + (top - bot) * 0.010f : 1.5f;
            for (int side = -1; side <= 1; side += 2) {
                PG_V3 cc = pg_v3_add(c, pg_v3_scale(ax, side * 5.2f));
                cc.y = (top + bot) * 0.5f;
                br_mb_box(mb, cc, ax, pg_v3(0, 1, 0), az, wpier, (top - bot) * 0.5f, wpier * 0.9f, cu, pg_rgb(235, 235, 235), 0);
            }
            PG_V3 bc = c; bc.y = top - 0.5f;
            br_mb_box(mb, bc, ax, pg_v3(0, 1, 0), az, 7.0f, 0.5f, 1.2f, cu, pg_rgb(225, 225, 225), 0);
        }
    }
    if ((A.flags & BR_TF_BRIDGE) && pass == 1) {
        int viaduct = (A.flags & BR_TF_VIADUCT) != 0;
        float b0, b1;
        if (!viaduct && feat_at(BR_TF_BRIDGE, mid, &b0, &b1)) {                     /* towers and cables (suspension look) */
            float ts[2] = { b0 + (b1 - b0) * 0.33f, b0 + (b1 - b0) * 0.67f };
            for (int ti = 0; ti < 2; ti++) {
                float dt = ts[ti] - s_a;
                if (dt < 0 || dt >= cell) continue;
                BR_TrackPoint Tp; br_track_at(ts[ti], &Tp);
                PG_V3 ax = hright(&Tp), az = pg_v3_norm(pg_v3(Tp.tan.x, 0, Tp.tan.z));
                float H = 26.0f;
                for (int side = -1; side <= 1; side += 2) {
                    PG_V3 c = rowp(&Tp, side * 10.6f); c.y = Tp.pos.y + H * 0.5f - 1.5f;
                    br_mb_box(mb, c, ax, pg_v3(0, 1, 0), az, 0.9f, H * 0.5f + 1.5f, 1.1f, cu, pg_rgb(250, 250, 250), 1);
                }
                PG_V3 cbar = Tp.pos; cbar.y = Tp.pos.y + H - 2.0f;
                br_mb_box(mb, cbar, ax, pg_v3(0, 1, 0), az, 11.5f, 0.9f, 1.0f, cu, pg_rgb(250, 250, 250), 0);
                for (int dir = -1; dir <= 1; dir += 2)
                    for (int k = 1; k <= 5; k++) {
                        BR_TrackPoint Q; br_track_at(ts[ti] + dir * 11.0f * (float)k, &Q);
                        for (int side = -1; side <= 1; side += 2) {
                            PG_V3 tp = rowp(&Tp, side * 10.6f); tp.y = Tp.pos.y + H - 1.5f;
                            PG_V3 dp = rowp(&Q, side * 9.0f); dp.y += 0.9f;
                            PG_V3 w = pg_v3_scale(ax, 0.07f);
                            PG_V3 q[4] = { pg_v3_sub(tp, w), pg_v3_add(tp, w), pg_v3_add(dp, w), pg_v3_sub(dp, w) };
                            br_mb_quad_uv(mb, q, cu, NULL, NULL, 1);
                        }
                    }
            }
        }
    }
    float u0, u1;
    if (pass == 1 && feat_at(BR_TF_UNDERPASS, mid, &u0, &u1)) {                                  /* the cross-road over the carriageway */
        float sc = 0.5f * (u0 + u1), dt = sc - s_a;
        if (dt >= 0 && dt < cell) {
            BR_TrackPoint C; br_track_at(sc, &C);
            PG_V3 ax = hright(&C), az = pg_v3_norm(pg_v3(C.tan.x, 0, C.tan.z));
            float yb = C.pos.y + 5.4f, yt = C.pos.y + 6.9f, hl = 7.0f, hw = 30.0f;
            BR_TrackPoint L0, L1; br_track_at(sc - hl, &L0); br_track_at(sc + hl, &L1);
            PG_Color dark = w_shade(sc, 0, 0.55f), lit = w_shade(sc, 0, 1.0f);
            PG_Color cd[4] = { dark, dark, dark, dark };
            PG_V3 under[4] = { rowh(&L0, -hw, 5.4f), rowh(&L0, hw, 5.4f), rowh(&L1, hw, 5.4f), rowh(&L1, -hw, 5.4f) };
            under[0].y = under[1].y = under[2].y = under[3].y = yb;
            br_mb_quad_uv(mb, under, cu, cd, &down, 0);
            PG_V3 top[4] = { rowp(&L0, -hw), rowp(&L0, hw), rowp(&L1, hw), rowp(&L1, -hw) };
            top[0].y = top[1].y = top[2].y = top[3].y = yt;
            PG_V3 upv = pg_v3(0, 1, 0);
            PG_Color ct[4] = { lit, lit, lit, lit };
            br_mb_quad_uv(mb, top, w1_uv(W1_ASPHALT), ct, &upv, 0);
            for (int side = -1; side <= 1; side += 2) {                              /* fascias along the cross-road edges */
                PG_V3 f[4] = { rowp(&L0, side * hw), rowp(&L1, side * hw), rowp(&L1, side * hw), rowp(&L0, side * hw) };
                f[0].y = f[1].y = yb; f[2].y = f[3].y = yt;
                PG_V3 o = pg_v3_scale(ax, (float)side);
                br_mb_quad_uv(mb, f, cu, cd, &o, 0);
            }
            for (int e = -1; e <= 1; e += 2) {                                       /* fascias facing the traffic and the rear */
                BR_TrackPoint E = e < 0 ? L0 : L1;
                PG_V3 f[4] = { rowp(&E, -hw), rowp(&E, hw), rowp(&E, hw), rowp(&E, -hw) };
                f[0].y = f[1].y = yb; f[2].y = f[3].y = yt;
                PG_V3 o = pg_v3_scale(az, (float)e);
                br_mb_quad_uv(mb, f, cu, cd, &o, 0);
            }
            for (int side = -1; side <= 1; side += 2) {                              /* abutments just outside the barriers */
                PG_V3 c = rowp(&C, side * 11.2f); c.y = 0.5f * (yb + C.pos.y - 1.0f);
                br_mb_box(mb, c, ax, pg_v3(0, 1, 0), az, 1.1f, 0.5f * (yb - C.pos.y + 1.0f), hl, cu, pg_rgb(230, 230, 230), 0);
            }
        }
    }
    float d0, d1;
    if (pass == 1 && feat_at(BR_TF_DAM, mid, &d0, &d1)) {                                         /* intake tower standing in the reservoir */
        float sc = 0.5f * (d0 + d1), dt = sc - s_a;
        if (dt >= 0 && dt < cell) {
            BR_TrackPoint C; br_track_at(sc, &C);
            PG_V3 ax = hright(&C), az = pg_v3_norm(pg_v3(C.tan.x, 0, C.tan.z));
            PG_V3 c = rowp(&C, -34.0f); c.y = C.pos.y + 4.0f;
            br_mb_box(mb, c, ax, pg_v3(0, 1, 0), az, 3.2f, 8.0f, 3.2f, cu, pg_rgb(235, 235, 235), 1);
            PG_V3 br = rowp(&C, -20.0f); br.y = C.pos.y - 1.2f;
            br_mb_box(mb, br, ax, pg_v3(0, 1, 0), az, 11.0f, 0.5f, 0.9f, cu, pg_rgb(220, 220, 220), 0);       /* service gangway */
        }
    }
}

static void build_meshes(void)
{
    SM = calloc((size_t)NSEG, sizeof *SM);
    if (!SM) pg_fatal("out of memory (track meshes)");
    BR_MB *mb = br_mb_new();
    for (int i = 0; i < NSEG; i++) {
        SegMesh *sm = &SM[i];
        float s0 = (float)i * BR_SEG_LEN;
        BR_TrackPoint M; br_track_at(s0 + BR_SEG_LEN * 0.5f, &M);
        sm->origin = M.pos;
        for (int lod = 0; lod < 3; lod++) {
            br_mb_reset(mb);
            int n = (int)(BR_SEG_LEN / GCELL[lod]);
            for (int j = 0; j < n; j++) { ground_cell(mb, s0 + (float)j * GCELL[lod], GCELL[lod]); br_mb_block(mb); }
            if (br_mb_tris(mb) > 0) sm->g_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->g_b[lod]);
            br_mb_reset(mb);
            n = (int)(BR_SEG_LEN / RCELL[lod]);
            for (int j = 0; j < n; j++) { road_cell(mb, s0 + (float)j * RCELL[lod], RCELL[lod], lod); br_mb_block(mb); }
            for (int f = 0; f < nfeats; f++) {                                   /* portals belong to the first/last cell of a tunnel */
                if (feats[f].flag != BR_TF_TUNNEL) continue;
                if (feats[f].s0 >= s0 && feats[f].s0 < s0 + BR_SEG_LEN) { emit_portal(mb, feats[f].s0, -1); br_mb_block(mb); }
                if (feats[f].s1 >= s0 && feats[f].s1 < s0 + BR_SEG_LEN) { emit_portal(mb, feats[f].s1, +1); br_mb_block(mb); }
            }
            sm->r_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->r_b[lod]);
            br_mb_reset(mb);
            float tc = TCELL[lod];
            n = (int)(BR_SEG_LEN / tc);
            for (int j = 0; j < n; j++) { tunnel_cell(mb, s0 + (float)j * tc, tc, lod); br_mb_block(mb); }
            if (br_mb_tris(mb) > 0) sm->t_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->t_b[lod]);
        }
        br_mb_reset(mb);
        for (int j = 0; j < 4; j++) { structure_cell(mb, s0 + (float)j * 6.0f, 6.0f, 0); br_mb_block(mb); }
        if (br_mb_tris(mb) > 0) sm->u_a = br_mb_finish_pair(mb, sm->origin, &sm->u_b);
        br_mb_reset(mb);
        for (int j = 0; j < 4; j++) { structure_cell(mb, s0 + (float)j * 6.0f, 6.0f, 1); br_mb_block(mb); }
        if (br_mb_tris(mb) > 0) sm->s_a = br_mb_finish_pair(mb, sm->origin, &sm->s_b);
    }
    br_mb_free(mb);
}

static void free_meshes(void)
{
    if (!SM) return;
    for (int i = 0; i < NSEG; i++) {
        for (int l = 0; l < 3; l++) {
            br_mesh_free_pair(SM[i].g_a[l], SM[i].g_b[l]);
            br_mesh_free_pair(SM[i].r_a[l], SM[i].r_b[l]);
            br_mesh_free_pair(SM[i].t_a[l], SM[i].t_b[l]);
        }
        br_mesh_free_pair(SM[i].s_a, SM[i].s_b);
        br_mesh_free_pair(SM[i].u_a, SM[i].u_b);
    }
    free(SM); SM = NULL;
}

/* ================================================================ module */
static void build_rules(void)
{
    memset(&rules, 0, sizeof rules);
    rules.traffic_class = T->traffic_class;
    rules.traffic_per_10s = T->traffic_class ? 4.0f : 2.0f;
    rules.lanes = BR_LANES;
    rules.start_speed = 80.0f / BR_KMH;
    rules.length = (float)NS;
    rules.lap_estimate = (float)NS / 54.7f;
    rules.region = T->region;
    rules.junction_free = 1;
}

int br_track_load(int index)
{
    if (index < 0 || index >= W_NTRACKS) index = 0;
    int first = (cur < 0);
    free_meshes();
    T = &W_TRACKS[index];
    cur = index;
    w_tex_init();
    build_samples();
    build_elevation();
    build_features();
    w_theme_set(T->theme);
    w_world_prepare();
    build_rules();
    build_meshes();
    pg_log("track %s: %.0f m in %d segments", T->id, (double)NS, NSEG);
    if (!first) br_scenery_rebuild();
    return 0;
}

int br_track_init(void)
{
    const char *e = getenv("BR_TRACK");
    return br_track_load(e ? atoi(e) : 0);
}
void br_track_update(void) {}

void br_track_render(SDL_Renderer *r, int phase)
{
    (void)r;
    if (phase != BR_PH_WORLD) return;
    {   /* dev only: BR_TRACKSWAP=n loads the next layout after n frames (exercises the rebuild path under the sanitizers) */
        static int frames = 0, swap_at = -2;
        if (swap_at == -2) { const char *e = getenv("BR_TRACKSWAP"); swap_at = e ? atoi(e) : -1; }
        if (swap_at > 0 && ++frames == swap_at) { br_track_load((cur + 1) % W_NTRACKS); return; }
    }
    const BR_View *v = br_view();
    BR_Vis vis;
    br_track_visible(v->eye, v->yaw, v->fov, BR_DRAW_DIST, &vis);
    const WTex *tx = w_tex();
    PG_Color white = pg_rgb(255, 255, 255);
    for (int i = 0; i < vis.n; i++) {
        int sg = vis.seg[i];
        SegMesh *sm = &SM[sg];
        float d = vis.dist[i];
        int lod = d < 70.0f ? 0 : d < 200.0f ? 1 : 2;
        BR_TrackPoint M; br_track_at(br_track_seg_mid(sg), &M);
        PG_V3 to_eye = pg_v3_sub(v->eye, M.pos);
        int against = pg_v3_dot(to_eye, M.tan) > 0;       /* camera ahead of the segment, looking against the direction of play */
        PG_M4 m = pg_m4_translate(sm->origin.x, sm->origin.y, sm->origin.z);
        if (sm->g_a[lod]) pg3d_mesh(against ? sm->g_a[lod] : sm->g_b[lod], tx->w2, &m, white, PG3D_BG);
        if (sm->u_a && lod < 2) pg3d_mesh(against ? sm->u_a : sm->u_b, tx->w1, &m, white, PG3D_BG);
        pg3d_mesh(against ? sm->r_a[lod] : sm->r_b[lod], tx->w1, &m, white, PG3D_BG);
        if (sm->s_a && lod < 2) pg3d_mesh(against ? sm->s_a : sm->s_b, tx->w1, &m, white, PG3D_BG);
        if (sm->t_a[lod]) pg3d_mesh(against ? sm->t_a[lod] : sm->t_b[lod], tx->w1, &m, white, PG3D_BG | PG3D_UNLIT);
        br_scenery_segment(sg, lod, against);
    }
}

void br_track_shutdown(void)
{
    free_meshes();
}

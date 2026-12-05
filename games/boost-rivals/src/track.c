/* track.c - the coast circuit: a closed B-spline in the plan, an elevation profile, banking, features (bridge, tunnel, crest
 * jump, hairpin), the query API from br.h and the road meshes.
 *
 * Build (init): control polygon -> dense curve -> 1 m samples (length rounded to a multiple of BR_SEG_LEN) -> tangents,
 * curvature, bank, elevation (cubic Hermite knots in s), flags and side types.  The road is cut into 24 m segments; each
 * segment gets three LOD meshes (3 m, 6 m, 12 m cells) in "painter" block order (cells far-to-near for either look
 * direction), plus optional structure meshes (tunnel shell, bridge).  Meshes are vertex-baked in segment-local space.
 *
 * Every segment is painted far to near in PG3D_BG order (no depth buffer), and scenery.c paints its own per-segment meshes
 * from inside br_track_render() through br_scenery_segment().
 */
#include "br.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================ layout data */
#define NCP     22
#define DPS     160                      /* dense steps per control interval */
#define MAXS    6144

/* control polygon in map metres (x east, y north); world z = -y.  Counter-clockwise loop, ~4.3 km. */
static const float CP[NCP][2] = {
    { 0, 0 }, { 300, 0 }, { 600, 0 }, { 950, 0 }, { 1200, 10 }, { 1370, 130 }, { 1420, 350 },
    { 1400, 580 }, { 1340, 790 }, { 1285, 880 }, { 1225, 905 }, { 1185, 850 }, { 1190, 740 },
    { 1140, 590 }, { 1000, 430 }, { 790, 340 }, { 560, 330 }, { 300, 330 }, { 40, 330 },
    { -130, 290 }, { -210, 170 }, { -150, 40 } };
#define U_START 1.0f                      /* s = 0 at the control parameter u = 1: on the long start straight */

/* elevation knots: u (control numbering, 1..23), height above the sea, slope dy/ds at the knot */
typedef struct { float u, y, m; } Knot;
static const Knot KN[] = {
    { 1.0f, 12.0f, 0.0f }, { 3.0f, 16.0f, 0.0f }, { 4.6f, 21.0f, 0.0f }, { 6.0f, 26.0f, 0.0f }, { 7.0f, 25.0f, 0.0f },
    { 8.0f, 27.0f, 0.0f }, { 9.4f, 31.0f, 0.0f }, { 10.4f, 32.0f, 0.0f }, { 11.6f, 29.0f, 0.0f }, { 12.6f, 26.0f, 0.0f },
    { 13.45f, 21.0f, 0.0f }, { 14.4f, 26.0f, 0.0f }, { 15.15f, 22.0f, 0.0f },
    { 15.75f, 14.5f, 0.0f },                      /* valley before the ramp (compression)           */
    { 16.35f, 19.5f, 0.085f },                    /* the lip: rising 4.9 degrees as the road falls away */
    { 16.9f, 10.0f, -0.06f },                     /* landing slope                                    */
    { 17.9f, 8.0f, 0.0f }, { 19.0f, 8.0f, 0.0f }, { 20.0f, 9.0f, 0.0f }, { 21.0f, 11.0f, 0.0f }, { 22.2f, 12.0f, 0.0f },
    { 23.0f, 12.0f, 0.0f } };
#define NKN ((int)(sizeof KN / sizeof KN[0]))

typedef struct { int flag; float u0, u1; } FeatU;
static const FeatU FEAT_U[] = { { BR_TF_BRIDGE, 6.35f, 7.75f }, { BR_TF_TUNNEL, 13.75f, 14.95f }, { BR_TF_JUMP, 15.9f, 16.9f } };
typedef struct { float u0, u1; int left, right; } SideU;
static const SideU SIDE_U[] = {
    { 6.35f, 7.75f, BR_SIDE_NONE, BR_SIDE_NONE },
    { 11.2f, 13.75f, BR_SIDE_HILL, BR_SIDE_HILL },
    { 13.75f, 14.95f, BR_SIDE_HILL, BR_SIDE_HILL },
    { 1.2f, 3.0f, BR_SIDE_HILL, BR_SIDE_FLAT },
    { 18.7f, 22.9f, BR_SIDE_HILL, BR_SIDE_FLAT } };

/* ================================================================ samples */
typedef struct {
    float x, y, z;          /* centre line, y = surface at the centre */
    float tx, tz;           /* unit plan tangent */
    float curv, slope, bank, wall, u;
    uint16_t flags; uint8_t sl, sr;
} Smp;

static Smp  S[MAXS];
static int  NS, NSEG;
static float Ltrue, DS;
typedef struct { int flag; float s0, s1; } Feat;
static Feat feats[16]; static int nfeats;

float br_track_length(void) { return (float)NS; }
int   br_track_segments(void) { return NSEG; }
float br_track_wrap(float s) { float L = (float)NS; s = fmodf(s, L); return s < 0 ? s + L : s; }
float br_track_delta(float a, float b) { float L = (float)NS, d = fmodf(b - a, L); if (d > L * 0.5f) d -= L; if (d < -L * 0.5f) d += L; return d; }
float br_track_seg_mid(int seg) { return ((float)seg + 0.5f) * BR_SEG_LEN; }
float br_lane_centre(int lane) { static const float c[BR_LANES] = { 5.4f, 1.8f, -1.8f, -5.4f }; return c[lane < 0 ? 0 : lane >= BR_LANES ? BR_LANES - 1 : lane]; }
int   br_lane_dir(int lane) { return lane < 2 ? 1 : -1; }
int   br_lane_at(float d) { int l = (int)floorf((BR_ROAD_HALF - d) / BR_LANE_W); return l < 0 ? 0 : l >= BR_LANES ? BR_LANES - 1 : l; }

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

/* ---- spline */
static void bspl(float u, float *x, float *y)
{
    float fl = floorf(u); int i = (int)fl; float t = u - fl;
    int i0 = ((i - 1) % NCP + NCP) % NCP, i1 = ((i) % NCP + NCP) % NCP, i2 = ((i + 1) % NCP + NCP) % NCP, i3 = ((i + 2) % NCP + NCP) % NCP;
    float b0 = (1 - t) * (1 - t) * (1 - t) / 6.0f, b1 = (3 * t * t * t - 6 * t * t + 4) / 6.0f;
    float b2 = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6.0f, b3 = t * t * t / 6.0f;
    *x = b0 * CP[i0][0] + b1 * CP[i1][0] + b2 * CP[i2][0] + b3 * CP[i3][0];
    *y = b0 * CP[i0][1] + b1 * CP[i1][1] + b2 * CP[i2][1] + b3 * CP[i3][1];
}

static float urel_to_s(float urel)       /* u (0..NCP) relative to U_START -> s */
{
    urel = fmodf(urel, (float)NCP); if (urel < 0) urel += (float)NCP;
    int lo = 0, hi = NS - 1;
    while (lo < hi) { int mid = (lo + hi + 1) / 2; if (S[mid].u <= urel) lo = mid; else hi = mid - 1; }
    int k = lo, k1 = (k + 1) % NS;
    float u0 = S[k].u, u1 = S[k1].u; if (k1 == 0) u1 += (float)NCP;
    float f = u1 > u0 ? (urel - u0) / (u1 - u0) : 0;
    return (float)k + f;
}

static void build_samples(void)
{
    static float dx_[NCP * DPS + 1], dz_[NCP * DPS + 1], cum[NCP * DPS + 1];
    int nd = NCP * DPS;
    int j0 = (int)(U_START * DPS);
    for (int j = 0; j <= nd; j++) {          /* dense curve starting at U_START */
        float u = U_START + (float)j / (float)DPS, x, y;
        bspl(u, &x, &y);
        dx_[j] = x; dz_[j] = -y;
        cum[j] = j == 0 ? 0 : cum[j - 1] + hypotf(dx_[j] - dx_[j - 1], dz_[j] - dz_[j - 1]);
    }
    (void)j0;
    Ltrue = cum[nd];
    NSEG = (int)floorf(Ltrue / BR_SEG_LEN + 0.5f);
    NS = NSEG * (int)BR_SEG_LEN;
    if (NS > MAXS || NSEG > BR_MAX_SEGS) pg_fatal("track too long (%d samples)", NS);
    DS = Ltrue / (float)NS;
    int j = 0;
    for (int k = 0; k < NS; k++) {
        float a = (float)k * DS;
        while (j < nd - 1 && cum[j + 1] < a) j++;
        float seg = cum[j + 1] - cum[j], f = seg > 0 ? (a - cum[j]) / seg : 0;
        S[k].x = dx_[j] + (dx_[j + 1] - dx_[j]) * f; S[k].z = dz_[j] + (dz_[j + 1] - dz_[j]) * f;
        S[k].u = ((float)j + f) / (float)DPS;                                /* relative to U_START, 0..NCP */
    }
    /* tangents and curvature from the samples */
    static float ang[MAXS];
    for (int k = 0; k < NS; k++) {
        int a = (k + NS - 1) % NS, b = (k + 1) % NS;
        float tx = S[b].x - S[a].x, tz = S[b].z - S[a].z, l = hypotf(tx, tz);
        S[k].tx = tx / l; S[k].tz = tz / l;
        ang[k] = atan2f(S[k].tx, -S[k].tz);
    }
    for (int k = 1; k < NS; k++) { float d = ang[k] - ang[k - 1]; while (d > PG_PI) d -= PG_TAU; while (d < -PG_PI) d += PG_TAU; ang[k] = ang[k - 1] + d; }
    static float cv[MAXS];
    for (int k = 0; k < NS; k++) {
        int a = (k + NS - 1) % NS, b = (k + 1) % NS;
        float da = ang[b] - ang[a];
        if (k == 0) da = ang[1] - ang[0] + (ang[1] - ang[0]);            /* wrap-safe at the seam: use a forward difference */
        if (k == NS - 1) da = 2 * (ang[k] - ang[k - 1]);
        cv[k] = da / (2.0f * DS);
    }
    for (int k = 0; k < NS; k++) {           /* smooth +-6 samples */
        float sum = 0; int n = 0;
        for (int o = -6; o <= 6; o++) { sum += cv[(k + o + NS) % NS]; n++; }
        S[k].curv = sum / (float)n;
        float b = S[k].curv * 2.5f; b = b < -0.07f ? -0.07f : b > 0.07f ? 0.07f : b;
        S[k].bank = b;
    }
}

static void build_elevation(void)
{
    float ks[NKN];
    for (int i = 0; i < NKN; i++) ks[i] = urel_to_s(KN[i].u - U_START);
    /* the knot at u = 23 is the knot at u = 1 again: make the profile periodic by treating the last as s + L */
    ks[NKN - 1] = (float)NS + ks[0];
    for (int k = 0; k < NS; k++) {
        float s = (float)k;
        int i = 0;
        float sa, sb; const Knot *a, *b;
        if (s < ks[0]) { a = &KN[NKN - 2]; b = &KN[0]; sa = ks[NKN - 2] - (float)NS; sb = ks[0]; }
        else {
            for (i = 0; i < NKN - 1; i++) if (s >= ks[i] && s < ks[i + 1]) break;
            if (i >= NKN - 1) i = NKN - 2;
            a = &KN[i]; b = &KN[i + 1]; sa = ks[i]; sb = ks[i + 1];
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
    for (int k = 0; k < NS; k++) { S[k].flags = 0; S[k].sl = BR_SIDE_HILL; S[k].sr = BR_SIDE_CLIFF; wraw[k] = BR_WALL_HALF; }
    nfeats = 0;
    for (size_t i = 0; i < sizeof FEAT_U / sizeof FEAT_U[0]; i++) {
        float s0 = urel_to_s(FEAT_U[i].u0 - U_START), s1 = urel_to_s(FEAT_U[i].u1 - U_START);
        feats[nfeats].flag = FEAT_U[i].flag; feats[nfeats].s0 = s0; feats[nfeats].s1 = s1; nfeats++;
        for (int k = (int)s0; k <= (int)s1; k++) {
            S[k].flags |= (uint16_t)FEAT_U[i].flag;
            if (FEAT_U[i].flag == BR_TF_BRIDGE) wraw[k] = 8.4f;
            if (FEAT_U[i].flag == BR_TF_TUNNEL) wraw[k] = 8.5f;
        }
    }
    for (size_t i = 0; i < sizeof SIDE_U / sizeof SIDE_U[0]; i++) {
        int s0 = (int)urel_to_s(SIDE_U[i].u0 - U_START), s1 = (int)urel_to_s(SIDE_U[i].u1 - U_START);
        for (int k = s0; k <= s1; k++) { S[k].sl = (uint8_t)SIDE_U[i].left; S[k].sr = (uint8_t)SIDE_U[i].right; }
    }
    /* hairpin: the longest run with radius under 60 m */
    int best0 = -1, best_len = 0, run0 = -1;
    for (int k = 0; k <= NS; k++) {
        int hot = k < NS && fabsf(S[k].curv) > 1.0f / 60.0f;
        if (hot && run0 < 0) run0 = k;
        if (!hot && run0 >= 0) { if (k - run0 > best_len) { best_len = k - run0; best0 = run0; } run0 = -1; }
    }
    if (best0 >= 0) {
        feats[nfeats].flag = BR_TF_HAIRPIN; feats[nfeats].s0 = (float)best0; feats[nfeats].s1 = (float)(best0 + best_len); nfeats++;
        for (int k = best0; k < best0 + best_len; k++) S[k].flags |= BR_TF_HAIRPIN;
    }
    for (int k = 0; k < NS; k++) {           /* soften wall width changes over +-12 samples */
        float sum = 0;
        for (int o = -12; o <= 12; o++) sum += wraw[(k + o + NS) % NS];
        S[k].wall = sum / 25.0f;
    }
}

int br_track_feature(int flag, int nth, float *s0, float *s1)
{
    for (int i = 0; i < nfeats; i++) if (feats[i].flag == flag && nth-- == 0) { if (s0) *s0 = feats[i].s0; if (s1) *s1 = feats[i].s1; return 1; }
    return 0;
}

float br_track_tunnel(float s)
{
    float s0, s1;
    if (!br_track_feature(BR_TF_TUNNEL, 0, &s0, &s1)) return 0;
    float d = br_track_delta(s0, s);                    /* distance past the entrance */
    float l = s1 - s0;
    return smooth01((d + 6.0f) / 16.0f) * (1.0f - smooth01((d - l - 6.0f) / 16.0f));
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
    float cos_lim = cosf(hf > 1.5f ? 1.5f : hf);
    for (int i = 0; i < NSEG; i++) {
        int k = (int)(((float)i + 0.5f) * BR_SEG_LEN);
        float dx = S[k].x - eye.x, dz = S[k].z - eye.z, dd = hypotf(dx, dz);
        if (dd > dist + 24) continue;
        if (dd > 70.0f) {
            float c = (dx * fx + dz * fz) / dd;
            /* widen the cone with the apparent size of a 24 m segment plus its 50 m wide verges */
            float widen = asinf(fminf(1.0f, 60.0f / dd));
            float ang = acosf(c > 1 ? 1 : c < -1 ? -1 : c);
            if (ang > hf + widen) continue;
            (void)cos_lim;
        }
        if (out->n < BR_MAX_VIS) { out->seg[out->n] = i; out->dist[out->n] = dd; out->n++; }
    }
    /* far to near (insertion sort: at most ~70 entries) */
    for (int i = 1; i < out->n; i++) {
        int sg = out->seg[i]; float dd = out->dist[i]; int j = i - 1;
        while (j >= 0 && out->dist[j] < dd) { out->seg[j + 1] = out->seg[j]; out->dist[j + 1] = out->dist[j]; j--; }
        out->seg[j + 1] = sg; out->dist[j + 1] = dd;
    }
}

/* ================================================================ road meshes */
typedef struct {
    PG_Mesh *main_a[3], *main_b[3];            /* [lod]: as built (ascending s) / blocks reversed (descending s) */
    PG_Mesh *tun_a, *tun_b;                    /* tunnel shell (unlit) */
    PG_Mesh *br_a, *br_b;                      /* bridge deck and towers (lit) */
    PG_V3 origin;
    int tris[3];
} SegMesh;
static SegMesh *SM;
static const float CELL[3] = { 3.0f, 6.0f, 12.0f };

static PG_V3 rowp(const BR_TrackPoint *p, float d) { return pg_v3_add(p->pos, pg_v3_scale(p->right, d)); }
static PG_V3 rowh(const BR_TrackPoint *p, float d, float dy) { PG_V3 v = rowp(p, d); v.y += dy; return v; }
static PG_V3 hright(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(-p->tan.z, 0, p->tan.x)); }

static float lamp_b(float s)                   /* tunnel lighting pools: 1 under a lamp (every 12 m), 0.5 between */
{
    float ph = fmodf(s, 12.0f) / 12.0f;
    float t = ph < 0.5f ? ph * 2 : (1 - ph) * 2;       /* 0 at the lamp, 1 midway */
    return 1.0f - 0.5f * t;
}

typedef struct { float o, y; int mat; PG_Color tint; } GPt;
/* ground profile beside the barrier for one side: points from the barrier outward; mat[i] is the material of strip i */
static int ground_profile(int side, const BR_TrackPoint *p, float ye, GPt out[5])
{
    float yc = p->pos.y;
    (void)yc;
    switch (side) {
    case BR_SIDE_CLIFF: {
        float drop = ye - 1.8f - (BR_SEA_Y + 0.35f);           /* height of the cliff face */
        if (drop < 0.6f) drop = 0.6f;
        float run = drop / 1.15f;
        out[0] = (GPt){ 0.0f, ye - 0.15f, BRW_GRASS, { 255, 255, 255, 255 } };
        out[1] = (GPt){ 3.0f, ye - 0.55f, BRW_GRASS, { 235, 240, 225, 255 } };
        out[2] = (GPt){ 6.0f, ye - 1.8f, BRW_CLIFF, { 255, 255, 255, 255 } };
        out[3] = (GPt){ 6.0f + run, BR_SEA_Y + 0.35f, BRW_SAND, { 255, 255, 255, 255 } };
        out[4] = (GPt){ 6.0f + run + 9.0f, BR_SEA_Y + 0.12f, 0, { 255, 255, 255, 255 } };
        return 5;
    }
    case BR_SIDE_HILL:
        out[0] = (GPt){ 0.0f, ye - 0.15f, BRW_GRASS, { 255, 255, 255, 255 } };
        out[1] = (GPt){ 4.0f, ye - 0.35f, BRW_HILL, { 255, 255, 255, 255 } };
        out[2] = (GPt){ 22.0f, ye + 7.5f, BRW_HILL, { 215, 215, 205, 255 } };
        out[3] = (GPt){ 52.0f, ye + 19.0f, BRW_ROCK, { 170, 165, 160, 255 } };
        out[4] = (GPt){ 90.0f, ye + 27.0f, 0, { 150, 150, 150, 255 } };
        return 5;
    case BR_SIDE_FLAT:
        out[0] = (GPt){ 0.0f, ye - 0.15f, BRW_GRASS, { 255, 255, 255, 255 } };
        out[1] = (GPt){ 5.0f, ye - 0.40f, BRW_GRASS, { 240, 245, 230, 255 } };
        out[2] = (GPt){ 28.0f, ye - 0.9f, BRW_SAND, { 255, 255, 255, 255 } };
        return 3;
    default:
        return 0;
    }
}

static float v_for(float s_a, float cell, int *half)   /* texture v for a 6 m-period texture: whole texture or one half */
{
    *half = cell < 5.0f ? (((int)floorf(s_a / cell + 0.001f)) & 1) : -1;
    return 0;
}

/* texture v-range of a cell: returns v at A and v at B given the sheet-relative rect */
static void cell_v(float s_a, float cell, BR_UV uv, float *va, float *vb)
{
    int half; v_for(s_a, cell, &half);
    float vm = 0.5f * (uv.v0 + uv.v1);
    if (half < 0) { *va = uv.v0; *vb = uv.v1; }
    else if (half == 0) { *va = uv.v0; *vb = vm; }
    else { *va = vm; *vb = uv.v1; }
}

static void emit_cell(BR_MB *mb, float s_a, float cell, int lod)
{
    BR_TrackPoint A, B;
    br_track_at(s_a, &A); br_track_at(s_a + cell, &B);
    int tun = (A.flags & BR_TF_TUNNEL) != 0 || (B.flags & BR_TF_TUNNEL) != 0;
    int bridge = (A.flags & BR_TF_BRIDGE) != 0;
    float la = tun ? lamp_b(s_a) : 1.0f, lb = tun ? lamp_b(s_a + cell) : 1.0f;
    PG_Color ca = pg_rgb((uint8_t)(255 * la), (uint8_t)(255 * la), (uint8_t)(255 * la)), cb_ = pg_rgb((uint8_t)(255 * lb), (uint8_t)(255 * lb), (uint8_t)(255 * lb));
    PG_V3 up = pg_v3(0, 1, 0);
    float wA = A.wall, wB = B.wall;
    uint32_t seed = (uint32_t)(s_a * 7.0f) * 2654435761u;

    /* ground beside the road (drawn first), left (-1) and right (+1) */
    for (int side = -1; side <= 1; side += 2) {
        int type = side < 0 ? A.side_l : A.side_r;
        int typeB = side < 0 ? B.side_l : B.side_r;
        if (type == BR_SIDE_NONE || typeB == BR_SIDE_NONE) continue;
        GPt ga[5], gb[5];
        float yeA = rowp(&A, side * wA).y, yeB = rowp(&B, side * wB).y;
        int na = ground_profile(type, &A, yeA, ga), nb = ground_profile(typeB, &B, yeB, gb);
        int n = na < nb ? na : nb;
        PG_V3 hA = hright(&A), hB = hright(&B);
        PG_V3 start_a = pg_v3_add(pg_v3(A.pos.x, 0, A.pos.z), pg_v3_scale(hA, side * (wA + 0.35f))), start_b = pg_v3_add(pg_v3(B.pos.x, 0, B.pos.z), pg_v3_scale(hB, side * (wB + 0.35f)));
        float jit = 0.92f + 0.16f * (float)((seed >> 8) & 255u) / 255.0f;
        for (int i = 0; i + 1 < n; i++) {
            PG_V3 p[4];
            p[0] = pg_v3_add(start_a, pg_v3_scale(hA, side * ga[i].o)); p[0].y = ga[i].y;
            p[1] = pg_v3_add(start_a, pg_v3_scale(hA, side * ga[i + 1].o)); p[1].y = ga[i + 1].y;
            p[2] = pg_v3_add(start_b, pg_v3_scale(hB, side * gb[i + 1].o)); p[2].y = gb[i + 1].y;
            p[3] = pg_v3_add(start_b, pg_v3_scale(hB, side * gb[i].o)); p[3].y = gb[i].y;
            float rr = 1.0f;
            PG_Color c[4];
            for (int k = 0; k < 4; k++) {
                PG_Color t = (k == 0 || k == 3) ? ga[i].tint : ga[i + 1].tint;
                c[k] = pg_rgb((uint8_t)(t.r * jit * rr > 255 ? 255 : t.r * jit * rr), (uint8_t)(t.g * jit > 255 ? 255 : t.g * jit), (uint8_t)(t.b * jit > 255 ? 255 : t.b * jit));
            }
            BR_UV uv = br_uv_world(ga[i].mat);
            /* ground textures are not periodic along the road: map the whole tile once per cell, flipping it on odd cells */
            if (((int)(s_a / cell)) & 1) { float t0 = uv.u0; uv.u0 = uv.u1; uv.u1 = t0; }
            br_mb_quad_uv(mb, p, uv, c, &up, 0);
        }
    }

    /* the mountain block over the tunnel (lit, drawn over the ground) */
    if (tun) {
        static const float prof[7][2] = { { -30, -1.5f }, { -23, 6 }, { -12, 10.5f }, { 0, 12 }, { 12, 10.5f }, { 23, 6 }, { 30, -1.5f } };
        BR_UV uvh = br_uv_world(BRW_HILL), uvr = br_uv_world(BRW_ROCK);
        for (int i = 0; i + 1 < 7; i++) {
            PG_V3 p[4];
            p[0] = rowp(&A, prof[i][0]); p[0].y = A.pos.y + prof[i][1]; p[1] = rowp(&A, prof[i + 1][0]); p[1].y = A.pos.y + prof[i + 1][1];
            p[2] = rowp(&B, prof[i + 1][0]); p[2].y = B.pos.y + prof[i + 1][1]; p[3] = rowp(&B, prof[i][0]); p[3].y = B.pos.y + prof[i][1];
            br_mb_quad_uv(mb, p, (i == 2 || i == 3) ? uvh : uvr, NULL, &up, 0);
        }
        for (int side = -1; side <= 1; side += 2) {          /* sheer skirts down to the sea beside the block */
            float o = side * 30.0f;
            PG_V3 p[4] = { rowp(&A, o), rowp(&B, o), rowp(&B, o), rowp(&A, o) };
            p[0].y = A.pos.y - 1.5f; p[1].y = B.pos.y - 1.5f; p[2].y = BR_SEA_Y + 0.3f; p[3].y = BR_SEA_Y + 0.3f;
            PG_V3 out = pg_v3_scale(hright(&A), (float)side);
            br_mb_quad_uv(mb, p, br_uv_world(BRW_CLIFF), NULL, &out, 0);
        }
    }

    /* road surface */
    {
        BR_UV uv = br_uv_world(BRW_ROAD); float va, vb; cell_v(s_a, cell, uv, &va, &vb);
        int strips = cell < 4.0f ? 4 : 1;           /* near cells: lane-wide strips keep the affine texture warp small */
        for (int k = 0; k < strips; k++) {
            float f0 = (float)k / (float)strips, f1 = (float)(k + 1) / (float)strips;
            float dl = -BR_ROAD_HALF + 2.0f * BR_ROAD_HALF * f0, dr = -BR_ROAD_HALF + 2.0f * BR_ROAD_HALF * f1;
            float ul = uv.u0 + (uv.u1 - uv.u0) * f0, ur = uv.u0 + (uv.u1 - uv.u0) * f1;
            PG_V3 p[4] = { rowp(&A, dl), rowp(&A, dr), rowp(&B, dr), rowp(&B, dl) };
            float t[8] = { ul, va, ur, va, ur, vb, ul, vb };
            PG_Color c[4] = { ca, ca, cb_, cb_ };
            br_mb_quad(mb, p, t, c, &up, 0);
        }
    }
    /* kerb + shoulder strips */
    for (int side = -1; side <= 1; side += 2) {
        BR_UV uv = br_uv_world(BRW_EDGE); float va, vb; cell_v(s_a, cell, uv, &va, &vb);
        float d0 = BR_ROAD_HALF, d1A = wA, d1B = wB;
        PG_V3 p[4] = { rowh(&A, side * d0, 0.012f), rowh(&A, side * d1A, 0), rowh(&B, side * d1B, 0), rowh(&B, side * d0, 0.012f) };
        float t[8] = { uv.u0, va, uv.u1, va, uv.u1, vb, uv.u0, vb };
        PG_Color c[4] = { ca, ca, cb_, cb_ };
        br_mb_quad(mb, p, t, c, &up, 0);
    }
    if (tun) return;                                       /* the tunnel shell takes the place of the barrier */
    /* barriers: inner face and top */
    for (int side = -1; side <= 1; side += 2) {
        float h = bridge ? 1.05f : 0.9f;
        BR_UV uvf = br_uv_world(bridge ? BRW_CONCRETE : BRW_BARRIER); float va, vb; cell_v(s_a, cell, uvf, &va, &vb);
        if (bridge) { va = uvf.v0; vb = uvf.v1; }
        PG_V3 inward = pg_v3_scale(hright(&A), (float)-side);
        PG_V3 p[4] = { rowh(&A, side * wA, 0), rowh(&B, side * wB, 0), rowh(&B, side * wB, h), rowh(&A, side * wA, h) };
        float t[8];
        if (bridge) { float t2[8] = { uvf.u0, uvf.v1, uvf.u1, uvf.v1, uvf.u1, uvf.v0, uvf.u0, uvf.v0 }; memcpy(t, t2, sizeof t); }
        else { float t2[8] = { uvf.u0, va, uvf.u0, vb, uvf.u1, vb, uvf.u1, va }; memcpy(t, t2, sizeof t); }
        br_mb_quad(mb, p, t, NULL, &inward, 0);
        BR_UV uvt = br_uv_world(bridge ? BRW_CONCRETE : BRW_BARRIER_TOP); float ta, tb; cell_v(s_a, cell, uvt, &ta, &tb);
        PG_V3 q[4] = { rowh(&A, side * wA, h), rowh(&A, side * (wA + 0.35f), h), rowh(&B, side * (wB + 0.35f), h), rowh(&B, side * wB, h) };
        float tt[8] = { uvt.u0, ta, uvt.u1, ta, uvt.u1, tb, uvt.u0, tb };
        br_mb_quad(mb, q, tt, NULL, &up, 0);
        if (lod == 0 || bridge) {                          /* outer face (seen from the look-back and from bridges) */
            PG_V3 outward = pg_v3_scale(hright(&A), (float)side);
            PG_V3 o[4] = { rowh(&A, side * (wA + 0.35f), 0), rowh(&B, side * (wB + 0.35f), 0), rowh(&B, side * (wB + 0.35f), h), rowh(&A, side * (wA + 0.35f), h) };
            br_mb_quad(mb, o, t, NULL, &outward, 0);
        }
    }
}

float br_track_ground(float s, int side, float o)
{
    BR_TrackPoint p; br_track_at(s, &p);
    float ye = rowp(&p, side * p.wall).y;
    GPt g[5];
    int n = ground_profile(side < 0 ? p.side_l : p.side_r, &p, ye, g);
    if (n == 0) return BR_SEA_Y;
    if (o <= 0) return g[0].y;
    for (int i = 0; i + 1 < n; i++)
        if (o <= g[i + 1].o) { float f = (o - g[i].o) / (g[i + 1].o - g[i].o); return g[i].y + (g[i + 1].y - g[i].y) * f; }
    return g[n - 1].y;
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

static void emit_tunnel_cell(BR_MB *mb, float s_a, float cell)
{
    BR_TrackPoint A, B;
    br_track_at(s_a, &A); br_track_at(s_a + cell, &B);
    if (!(A.flags & BR_TF_TUNNEL) || !(B.flags & BR_TF_TUNNEL)) return;
    PG_V3 ra[RING], rb[RING];
    ring_pts(&A, ra, 0); ring_pts(&B, rb, 0);
    float la = lamp_b(s_a), lb = lamp_b(s_a + cell);
    BR_UV uv = br_uv_world(BRW_TUNNEL);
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
    /* ceiling lamp strip on every lamp cell */
    if (la > 0.99f || lb > 0.99f || (fmodf(s_a, 12.0f) < 0.01f)) {
        PG_V3 p[4] = { rowh(&A, -0.9f, 7.15f), rowh(&A, 0.9f, 7.15f), rowh(&B, 0.9f, 7.15f), rowh(&B, -0.9f, 7.15f) };
        PG_V3 down = pg_v3(0, -1, 0);
        PG_Color w = pg_rgb(255, 245, 200);
        br_mb_quad_uv(mb, p, br_uv_world(BRW_LIGHT), NULL, &down, 0);
        (void)w;
    }
}

/* portal faces: the wall around the arch where the road enters / leaves the mountain block (lit) */
static void emit_portal(BR_MB *mb, float s, int facing)       /* facing +1 looks along +s, -1 against */
{
    BR_TrackPoint P; br_track_at(s, &P);
    static const float prof[7][2] = { { -30, -1.5f }, { -23, 6 }, { -12, 10.5f }, { 0, 12 }, { 12, 10.5f }, { 23, 6 }, { 30, -1.5f } };
    PG_V3 arch[RING];
    ring_pts(&P, arch, -0.5f);
    PG_V3 outline[7];
    for (int i = 0; i < 7; i++) { outline[i] = rowp(&P, prof[i][0]); outline[i].y = P.pos.y + prof[i][1]; }
    /* resample the outline to RING points by cumulative length */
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
    BR_UV uv = br_uv_world(BRW_CONCRETE);
    for (int j = 0; j + 1 < RING; j++) {
        PG_V3 p[4] = { op[j], op[j + 1], arch[j + 1], arch[j] };
        br_mb_quad_uv(mb, p, uv, NULL, &hint, 0);
    }
    /* a dark frame ring just inside the arch so the opening reads as a hole */
    (void)0;
}

/* ---- bridge: deck, piers, towers with cables */
static void emit_bridge_cell(BR_MB *mb, float s_a, float cell, float s_t1, float s_t2)
{
    BR_TrackPoint A, B;
    br_track_at(s_a, &A); br_track_at(s_a + cell, &B);
    if (!(A.flags & BR_TF_BRIDGE)) return;
    PG_V3 down = pg_v3(0, -1, 0);
    float hw = 9.2f, th = 1.7f;
    BR_UV cu = br_uv_world(BRW_CONCRETE), st = br_uv_scn(BRS_STEEL);
    (void)st;
    PG_V3 p[4] = { rowh(&A, -hw, -th), rowh(&A, hw, -th), rowh(&B, hw, -th), rowh(&B, -hw, -th) };
    br_mb_quad_uv(mb, p, cu, NULL, &down, 0);                                      /* underside */
    for (int side = -1; side <= 1; side += 2) {                                    /* fascia */
        PG_V3 out = pg_v3_scale(hright(&A), (float)side);
        PG_V3 f[4] = { rowh(&A, side * hw, -th), rowh(&B, side * hw, -th), rowh(&B, side * hw, 0.1f), rowh(&A, side * hw, 0.1f) };
        br_mb_quad_uv(mb, f, cu, NULL, &out, 0);
    }
    /* pier every 48 m at the middle of every other cell group */
    float mid = s_a + cell * 0.5f;
    if (fmodf(mid + 12.0f, 48.0f) < cell) {
        PG_V3 c = rowp(&A, 0);
        c = pg_v3_lerp(c, rowp(&B, 0), 0.5f);
        float top = c.y - th, bot = BR_SEA_Y - 1.0f;
        PG_V3 ax = pg_v3_norm(pg_v3(-A.tan.z, 0, A.tan.x)), az = pg_v3_norm(pg_v3(A.tan.x, 0, A.tan.z));
        for (int side = -1; side <= 1; side += 2) {
            PG_V3 cc = pg_v3_add(c, pg_v3_scale(ax, side * 5.2f));
            cc.y = (top + bot) * 0.5f;
            br_mb_box(mb, cc, ax, pg_v3(0, 1, 0), az, 1.5f, (top - bot) * 0.5f, 1.3f, cu, pg_rgb(235, 235, 235), 0);
        }
        PG_V3 bc = c; bc.y = top - 0.5f;                                           /* crossbeam under the deck */
        br_mb_box(mb, bc, ax, pg_v3(0, 1, 0), az, 7.0f, 0.5f, 1.2f, cu, pg_rgb(225, 225, 225), 0);
    }
    /* towers and cables */
    float ts[2] = { s_t1, s_t2 };
    for (int ti = 0; ti < 2; ti++) {
        float dt = ts[ti] - s_a;
        if (dt >= 0 && dt < cell) {
            BR_TrackPoint T; br_track_at(ts[ti], &T);
            PG_V3 ax = hright(&T), az = pg_v3_norm(pg_v3(T.tan.x, 0, T.tan.z));
            float H = 26.0f;
            BR_UV su = br_uv_scn(BRS_STEEL);
            (void)su;
            for (int side = -1; side <= 1; side += 2) {
                PG_V3 c = rowp(&T, side * 10.6f); c.y = T.pos.y + H * 0.5f - 1.5f;
                br_mb_box(mb, c, ax, pg_v3(0, 1, 0), az, 0.9f, H * 0.5f + 1.5f, 1.1f, cu, pg_rgb(250, 250, 250), 1);
                PG_V3 cb2 = rowp(&T, side * 10.6f); cb2.y = T.pos.y - 3.0f;
                (void)cb2;
            }
            PG_V3 cbar = T.pos; cbar.y = T.pos.y + H - 2.0f;
            br_mb_box(mb, cbar, ax, pg_v3(0, 1, 0), az, 11.5f, 0.9f, 1.0f, cu, pg_rgb(250, 250, 250), 0);
            PG_V3 top = rowp(&T, 0); top.y = T.pos.y + H - 1.0f;
            for (int dir = -1; dir <= 1; dir += 2)
                for (int k = 1; k <= 6; k++) {
                    float sa = ts[ti] + dir * 9.0f * (float)k;
                    BR_TrackPoint Q; br_track_at(sa, &Q);
                    for (int side = -1; side <= 1; side += 2) {
                        PG_V3 tp = rowp(&T, side * 10.6f); tp.y = T.pos.y + H - 1.5f;
                        PG_V3 dp = rowp(&Q, side * 9.0f); dp.y += 0.9f;
                        PG_V3 w = pg_v3_scale(ax, 0.07f);
                        PG_V3 q[4] = { pg_v3_sub(tp, w), pg_v3_add(tp, w), pg_v3_add(dp, w), pg_v3_sub(dp, w) };
                        PG_V3 any = pg_v3(0, 0, 0);
                        (void)any;
                        br_mb_quad_uv(mb, q, br_uv_world(BRW_CONCRETE), NULL, NULL, 1);
                    }
                }
            (void)top;
        }
    }
}

static void build_meshes(void)
{
    SM = calloc((size_t)NSEG, sizeof *SM);
    if (!SM) pg_fatal("out of memory (track meshes)");
    BR_MB *mb = br_mb_new();
    float t1 = 0, t2 = 0, b0 = 0, b1 = 0;
    if (br_track_feature(BR_TF_BRIDGE, 0, &b0, &b1)) { t1 = b0 + (b1 - b0) * 0.33f; t2 = b0 + (b1 - b0) * 0.67f; }
    for (int i = 0; i < NSEG; i++) {
        SegMesh *sm = &SM[i];
        float s0 = (float)i * BR_SEG_LEN;
        BR_TrackPoint M; br_track_at(s0 + BR_SEG_LEN * 0.5f, &M);
        sm->origin = M.pos;
        for (int lod = 0; lod < 3; lod++) {
            br_mb_reset(mb);
            int n = (int)(BR_SEG_LEN / CELL[lod]);
            for (int j = 0; j < n; j++) { emit_cell(mb, s0 + (float)j * CELL[lod], CELL[lod], lod); br_mb_block(mb); }
            if (lod == 0 && i == 0) { /* nothing special */ }
            /* portals belong to the first/last cell of the tunnel, in every lod */
            float f0, f1;
            if (br_track_feature(BR_TF_TUNNEL, 0, &f0, &f1)) {
                if (f0 >= s0 && f0 < s0 + BR_SEG_LEN) { emit_portal(mb, f0, -1); br_mb_block(mb); }
                if (f1 >= s0 && f1 < s0 + BR_SEG_LEN) { emit_portal(mb, f1, +1); br_mb_block(mb); }
            }
            sm->tris[lod] = br_mb_tris(mb);
            sm->main_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->main_b[lod]);
        }
        /* tunnel shell, 6 m cells, unlit */
        br_mb_reset(mb);
        for (int j = 0; j < 4; j++) { emit_tunnel_cell(mb, s0 + (float)j * 6.0f, 6.0f); br_mb_block(mb); }
        if (br_mb_tris(mb) > 0) sm->tun_a = br_mb_finish_pair(mb, sm->origin, &sm->tun_b);
        br_mb_reset(mb);
        for (int j = 0; j < 4; j++) { emit_bridge_cell(mb, s0 + (float)j * 6.0f, 6.0f, t1, t2); br_mb_block(mb); }
        if (br_mb_tris(mb) > 0) sm->br_a = br_mb_finish_pair(mb, sm->origin, &sm->br_b);
    }
    br_mb_free(mb);
}

/* ================================================================ module */
int br_track_init(void)
{
    build_samples();
    build_elevation();
    build_features();
    build_meshes();
    pg_log("track: %.0f m in %d segments", (double)NS, NSEG);
    return 0;
}
void br_track_update(void) {}

void br_track_render(SDL_Renderer *r, int phase)
{
    (void)r;
    if (phase != BR_PH_WORLD) return;
    const BR_View *v = br_view();
    BR_Vis vis;
    br_track_visible(v->eye, v->yaw, v->fov, BR_DRAW_DIST, &vis);
    const BR_Tex *tx = br_tex();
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
        pg3d_mesh(against ? sm->main_a[lod] : sm->main_b[lod], tx->world, &m, white, PG3D_BG);
        if (sm->br_a && lod < 2) pg3d_mesh(against ? sm->br_a : sm->br_b, tx->world, &m, white, PG3D_BG);
        if (sm->tun_a) pg3d_mesh(against ? sm->tun_a : sm->tun_b, tx->world, &m, white, PG3D_BG | PG3D_UNLIT);
        br_scenery_segment(sg, lod, against);
    }
}

void br_track_shutdown(void)
{
    if (SM) {
        for (int i = 0; i < NSEG; i++) {
            for (int l = 0; l < 3; l++) br_mesh_free_pair(SM[i].main_a[l], SM[i].main_b[l]);
            br_mesh_free_pair(SM[i].tun_a, SM[i].tun_b);
            br_mesh_free_pair(SM[i].br_a, SM[i].br_b);
        }
        free(SM); SM = NULL;
    }
}

/* track.c - the road meshes of the track engine, the lazily built segment cache, and the module entry points (load / render).
 *
 * The geometry itself lives elsewhere: track_build.c builds the strands (spine, branches, cross streets) and their per-metre road
 * profile, track_query.c answers br.h's queries on them, track_junc.c owns forks, junctions and crossings, track_dev.c the developer
 * tools, track_data.c the test tracks.  This file turns a dense segment (24 m of one strand) into meshes:
 *   - ground beside the road (profile by side type, per side: barrier distances differ now), tunnel block and shell, portals;
 *   - structures: bridge decks, towers, piers, underpass cross-road, dam tower, and the overhead tags (gantry, footbridge, rail bridge,
 *     truss, pipe rack, canopy) with at least 6 m of clearance over the road surface and columns outside the barriers;
 *   - the road itself through world_road.c (profile-driven asphalt, markings, kerbs, barriers, decals).
 * Segments are built on demand when they come into view (about 6 ms per 24 m on a dev machine for everything, a few per frame at
 * most) and evicted least-recently-used beyond CACHE_MAX, so memory is bounded by what can be seen, not by the length of the track.
 * Every segment is painted far to near in PG3D_BG order (no depth buffer); scenery.c paints its own per-segment meshes from inside
 * br_track_render() through br_scenery_segment(). */
#include "track_priv.h"
#include "loc.h"

#include <stdio.h>

#define T TD                                    /* the loaded definition */
#define CACHE_MAX 140                           /* built segments kept (the view needs about 60) */
#define BUILD_PER_FRAME 3
static int cur = -1;

int   br_track_count(void) { return W_NTRACKS; }
int   br_track_index(void) { return cur; }
const WTrackDef *trk_def_of(int index);
const char *br_track_id(int i) { return trk_def_of(i < 0 ? 0 : i)->id; }
int   br_track_region(int i) { return trk_def_of(i < 0 ? 0 : i)->region; }
int   w_track_theme(void) { return T ? T->theme : 0; }
int   w_track_region(void) { return T ? T->region : 0; }
float w_track_snow(void) { return T ? T->snow_y : 0.0f; }

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

/* ================================================================ ground profile */
typedef struct { float o, y; int mat; PG_Color tint; int far; } GPt;      /* far: the strip that ends here is a distant shelf (one quad, never subdivided) */
#define GT(o_, y_, m_, r, g, b) (GPt){ (o_), (y_), (m_), { (r), (g), (b), 255 }, 0 }
int w_track_inland(void) { return T ? T->inland : 0; }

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
static float g_gs;                                           /* route s of the ground cell being built (kit mode can differ along a link route) */
static int ground_profile0(int side, float ye, GPt out[5]);
#define GP_MAX 8
/* an inland location: the profile does not end where the terrain stops being interesting but runs on to the horizon (two far shelves that
 * sink towards the plain), so no sea plane and no drop shows behind a hill or a field */
static int ground_profile(int side, float ye, GPt out[GP_MAX])
{
    int n = ground_profile0(side, ye, out);
    if (n >= 2 && n < GP_MAX && T && !T->inland && side != BR_SIDE_WATER && side != BR_SIDE_CLIFF && side != BR_SIDE_DAMFACE && out[n - 1].y > BR_SEA_Y + 1.5f) {
        /* a seaside location: a hill, a rock cut or a forest edge ends in the air at the end of its profile, and seen edge-on from the road that
         * free edge is a thin tilted sheet over the horizon.  Close it with one long, far shelf that comes down to the water. */
        GPt last = out[n - 1];
        if (last.mat == 0) last.mat = out[n - 2].mat;
        out[n - 1].mat = last.mat;
        out[n] = last; out[n].o = last.o + 140.0f; out[n].y = BR_SEA_Y + 0.4f; out[n].far = 1;
        out[n].tint = pg_rgb((uint8_t)(last.tint.r * 0.8f), (uint8_t)(last.tint.g * 0.8f), (uint8_t)(last.tint.b * 0.85f));
        return n + 1;
    }
    if (n < 2 || !T || !T->inland || side == BR_SIDE_WATER || side == BR_SIDE_CLIFF || side == BR_SIDE_DAMFACE) return n;
    GPt last = out[n - 1];
    if (last.mat == 0) last.mat = out[n - 2].mat;
    out[n - 1].mat = last.mat;
    float plain = BR_SEA_Y + 2.5f;
    float y1 = last.y > plain ? last.y + (plain - last.y) * 0.3f : last.y, y2 = last.y > plain ? plain : last.y;
    out[n] = last; out[n].o = last.o + 180.0f; out[n].y = y1; out[n].tint = pg_rgb((uint8_t)(last.tint.r * 0.92f), (uint8_t)(last.tint.g * 0.92f), (uint8_t)(last.tint.b * 0.95f)); out[n].far = 1;
    out[n + 1] = last; out[n + 1].o = last.o + 1300.0f; out[n + 1].y = y2; out[n + 1].tint = pg_rgb((uint8_t)(last.tint.r * 0.85f), (uint8_t)(last.tint.g * 0.85f), (uint8_t)(last.tint.b * 0.9f)); out[n + 1].far = 1;
    return n + 2;
}
static int ground_profile0(int side, float ye, GPt out[5])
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
        if (w_kit_active_at(g_gs)) {                                    /* a kit location builds its own blocks: the ground is yards and tarmac, not a far-off city carpet */
            out[1] = GT(5.0f, ye - 0.15f, W2_PAVE, 175, 168, 170);
            out[2] = GT(60.0f, ye - 0.15f, W2_PAVE, 120, 116, 124);
            return 3;
        }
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

/* ================================================================ road meshes */
typedef struct {
    PG_Mesh *g_a[3][4], *g_b[3][4];            /* ground [lod][sheet]: as built (ascending s) / blocks reversed (descending s) */
    PG_Mesh *ra_a[4], *ra_b[4];                /* lane asphalt, [road lod] */
    PG_Mesh *rd_a[2], *rd_b[2];                /* road decals (alpha) */
    PG_Mesh *r_a[4], *r_b[4];                  /* markings, kerbs, barriers [road lod] */
    PG_Mesh *po_a, *po_b;                      /* tunnel portal faces */
    PG_Mesh *t_a[3], *t_b[3];                  /* tunnel shell (unlit) */
    PG_Mesh *u_a, *u_b;                        /* structures under the road surface (deck underside, piers): drawn before the road */
    PG_Mesh *s_a, *s_b;                        /* structures over it (towers, cables, underpass cross-road, dam tower): drawn after */
    PG_V3 origin;
    int built; uint32_t used;                  /* lazily built; frame of last use (LRU) */
} SegMesh;
static SegMesh *SM;
static const float RLOD_D[3] = { 30.0f, 75.0f, 160.0f };   /* road level of detail by segment distance (cells: W_RCELL) */
static const float GCELL[3] = { 6.0f, 24.0f, 24.0f };
static const float TCELL[3] = { 6.0f, 12.0f, 24.0f };

static PG_V3 rowp(const BR_TrackPoint *p, float d) { return pg_v3_add(p->pos, pg_v3_scale(p->right, d)); }
static PG_V3 rowh(const BR_TrackPoint *p, float d, float dy) { PG_V3 v = rowp(p, d); v.y += dy; return v; }
static PG_V3 hright(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(-p->tan.z, 0, p->tan.x)); }
static PG_Color mulc(PG_Color a, PG_Color t, float m)
{
    float r = a.r * t.r / 255.0f * m, g = a.g * t.g / 255.0f * m, b = a.b * t.b / 255.0f * m;
    return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b));
}

static float tun_pitch(void) { const WTheme *t = w_theme(); return t->tun_pitch > 2.0f ? t->tun_pitch : 12.0f; }   /* a location may set the lamp rhythm */
static float tun_amp(void) { const WTheme *t = w_theme(); return t->tun_amp > 0.01f ? t->tun_amp : 0.5f; }
static float lamp_b(float s, int lod)          /* tunnel lighting pools: 1 under a lamp (every 12 m), 0.5 between; averaged when cells are long */
{
    if (lod > 0) return 1.0f - 0.56f * tun_amp();
    float P = tun_pitch(), ph = fmodf(s, P) / P;
    float t = ph < 0.5f ? ph * 2 : (1 - ph) * 2;
    return 1.0f - tun_amp() * t;
}

/* ---- ground beside the road */
static PG_Color lerpc(PG_Color a, PG_Color b, float t)
{
    return pg_rgb((uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t));
}

/* one profile strip (p0 p1 = inner / outer at A, p2 p3 = outer / inner at B), split across its width so wide slopes keep their texel density */
static void ground_strip(BR_MB **mb, const PG_V3 p[4], const PG_Color c[4], int mat, int lod, int phase, int far)
{
    PG_V3 up = pg_v3(0, 1, 0);
    float width = 0.5f * (pg_v3_len(pg_v3_sub(p[1], p[0])) + pg_v3_len(pg_v3_sub(p[2], p[3])));
    int n = lod == 0 ? (int)ceilf(width / 8.0f) : lod == 1 ? (int)ceilf(width / 16.0f) : 1;
    if (n < 1 || far) n = 1;
    if (n > 5) n = 5;
    /* a mid-distance cell is 24 m long: one tile over 24 m x 8-16 m stretched a banded rock texture into long streaks down a steep slope.  Cut the cell
     * lengthwise too, so a tile never covers more than about 12 m of slope (lod 1) or 18 m (lod 2); the road side strips of lod 0 are 6 m cells already. */
    float slen = 0.5f * (pg_v3_len(pg_v3_sub(p[3], p[0])) + pg_v3_len(pg_v3_sub(p[2], p[1])));
    int ns = far || lod == 0 ? 1 : (int)ceilf(slen / (lod == 1 ? 12.0f : 18.0f));
    if (ns < 1) ns = 1;
    if (ns > 3) ns = 3;
    BR_UV uv0 = w2_uv(mat);
    int sh = w2_sheet(mat);
    for (int j = 0; j < ns; j++) {
        float u0_ = (float)j / (float)ns, u1_ = (float)(j + 1) / (float)ns;
        PG_V3 P0 = pg_v3_lerp(p[0], p[3], u0_), P3 = pg_v3_lerp(p[0], p[3], u1_), P1 = pg_v3_lerp(p[1], p[2], u0_), P2 = pg_v3_lerp(p[1], p[2], u1_);
        PG_Color C0 = lerpc(c[0], c[3], u0_), C3 = lerpc(c[0], c[3], u1_), C1 = lerpc(c[1], c[2], u0_), C2 = lerpc(c[1], c[2], u1_);
        for (int k = 0; k < n; k++) {
            float t0 = (float)k / (float)n, t1 = (float)(k + 1) / (float)n;
            PG_V3 q[4] = { pg_v3_lerp(P0, P1, t0), pg_v3_lerp(P0, P1, t1), pg_v3_lerp(P3, P2, t1), pg_v3_lerp(P3, P2, t0) };
            PG_Color qc[4] = { lerpc(C0, C1, t0), lerpc(C0, C1, t1), lerpc(C3, C2, t1), lerpc(C3, C2, t0) };
            BR_UV uv = uv0;
            int h = (int)(w_hsh((uint32_t)(phase * 31 + k * 7 + j * 13 + mat)) & 3u);
            if (h & 1) { uv.u0 = uv0.u1; uv.u1 = uv0.u0; }
            if (h & 2) { uv.v0 = uv0.v1; uv.v1 = uv0.v0; }
            br_mb_quad_uv(mb[sh], q, uv, qc, &up, 0);
        }
    }
}

/* ---- forks.  The ground of a fork belongs to the spine alone.  Between the roads a level bench runs from the spine's barrier to the
 * branch's near edge (heights follow the two road edges, so the hill beside the spine can never rise over the branch), under the branch
 * there is no ground at all (the painter's order has no depth test), and the terrain beside the branch (its own side type) continues from the branch's far barrier.
 * The branch strand itself builds no ground.  Where the fork begins and ends the bench and the branch strip shrink to nothing, so the
 * spine's ordinary profile and the composite one meet without a hole.  Build time only (a probe walks the branch). */
typedef struct { int found, inside; float near, far, y_near, y_far; int type; } FkEnd;

static int fork_probe(const BR_TrackPoint *A, float s_a, int side, FkEnd *o)
{
    memset(o, 0, sizeof *o);
    if (A->strand != 0 || !(A->flags & BR_TF_FORK)) return 0;
    PG_V3 hA = hright(A), tA = pg_v3_norm(pg_v3(A->tan.x, 0, A->tan.z));
    int nbr = br_track_branch_count();
    for (int i = 0; i < nbr; i++) {
        BR_Branch bb;
        if (!br_track_branch(i, &bb)) continue;
        if (s_a < bb.s_from - 26.0f || s_a > bb.s_to + 26.0f) continue;        /* a cell that straddles an end of the fork is composite at both ends */
        float bu = -1.0f, bd = 1e9f;
        if (s_a <= bb.s_from) { bu = 0.0f; bd = 0.0f; }
        else if (s_a >= bb.s_to) { bu = bb.len; bd = 0.0f; }
        else
            for (int pass = 0; pass < 3; pass++) {
                float step = pass == 0 ? 8.0f : pass == 1 ? 1.0f : 0.125f;
                float u0 = pass == 0 ? 0.0f : bu - (pass == 1 ? 8.0f : 1.0f), u1 = pass == 0 ? bb.len : bu + (pass == 1 ? 8.0f : 1.0f);
                if (pass > 0 && bu < 0.0f) break;
                for (float u = u0; u <= u1 + 0.001f; u += step) {
                    float uu = u < 0.0f ? 0.0f : u > bb.len ? bb.len : u;
                    BR_TrackPoint Q; br_track_at(bb.s_enter + uu, &Q);
                    PG_V3 d = pg_v3_sub(Q.pos, A->pos);
                    float lat = pg_v3_dot(d, hA) * (float)side, al = fabsf(pg_v3_dot(d, tA));
                    if (lat < 0.2f || lat > 90.0f) continue;
                    if (al < bd) { bd = al; bu = uu; }
                }
            }
        if (bu < 0.0f || bd > 1.5f) continue;
        BR_TrackPoint Q; br_track_at(bb.s_enter + bu, &Q);
        PG_V3 e[4] = { rowp(&Q, Q.el), rowp(&Q, Q.er), rowp(&Q, -Q.wall_l), rowp(&Q, Q.wall_r) };
        float lat[4];
        for (int k = 0; k < 4; k++) lat[k] = pg_v3_dot(pg_v3_sub(e[k], A->pos), hA) * (float)side;
        int kn = lat[0] < lat[1] ? 0 : 1, kf = lat[2] > lat[3] ? 2 : 3;
        o->found = 1; o->inside = s_a > bb.s_from && s_a < bb.s_to; o->near = lat[kn]; o->far = lat[kf]; o->y_near = e[kn].y; o->y_far = e[kf].y;
        o->type = kf == 3 ? Q.side_r : Q.side_l;
        if (o->type == BR_SIDE_NONE) o->type = side < 0 ? A->side_l : A->side_r;
        return 1;
    }
    return 0;
}

/* the profile of one side at one cell end: the spine's ordinary one, or (fork) bench + branch strip + the branch's terrain.  Points are
 * offsets from the outer face of the spine's barrier (+0.35).  `f` may be a not-found end of a cell that is a fork elsewhere: zero widths. */
static int side_profile(const BR_TrackPoint *A, int side, int type, float wall, int fork, const FkEnd *f, int tout, GPt out[GP_MAX + 4])
{
    float ye = rowp(A, side * wall).y;
    GPt base[GP_MAX];
    int nb = ground_profile(type, ye, base);
    if (!fork) { for (int i = 0; i < nb; i++) out[i] = base[i]; return nb; }
    float sa = wall + 0.35f;
    int in = f->found && f->inside;                                 /* outside the fork proper (the cells next to its ends) the widths are zero */
    float near_o = in ? f->near - sa : 0.0f, far_o = in ? f->far + 0.35f - sa : 0.0f;
    if (near_o < 0.0f) near_o = 0.0f;
    if (far_o < near_o) far_o = near_o;
    float yf = in ? f->y_far : ye;
    GPt outer[GP_MAX];
    int no = ground_profile(f->found ? f->type : tout, yf, outer);
    if (no < 2) no = 0;
    int n = 0;
    out[n] = base[0]; out[n].o = -0.5f; n++;                          /* tucked under the spine's barrier or kerb: no crack of sea between them */
    out[n] = base[0]; out[n].o = near_o; out[n].y = in ? f->y_near - 0.25f : base[0].y; n++;
    out[n] = base[0]; out[n].o = far_o; out[n].y = outer[0].y; if (no) out[n].mat = outer[0].mat; n++;
    for (int i = 1; i < no; i++) { out[n] = outer[i]; out[n].o += far_o; n++; }
    return n;
}

/* for the prop kit: is there a fork's other road beside the spine at s on `side`?  The band between the barrier-face offsets near_o .. far_o
 * (measured like a prop setback, from the spine's barrier + 0.35) is the branch's asphalt and barriers; props must not stand in it. */
int trk_fork_band(float s, int side, float *near_o, float *far_o)
{
    BR_TrackPoint p; br_track_at(s, &p);
    if (p.strand != 0 || !(p.flags & BR_TF_FORK)) return 0;
    FkEnd f;
    if (!fork_probe(&p, s, side, &f) || !f.inside) return 0;
    float wall = side < 0 ? p.wall_l : p.wall_r;
    *near_o = f.near - (wall + 0.35f); *far_o = f.far + 0.35f - (wall + 0.35f);
    if (*near_o < 0.0f) *near_o = 0.0f;
    if (*far_o < *near_o) *far_o = *near_o;
    return 1;
}

float br_track_ground(float s, int side, float o)
{
    BR_TrackPoint p; br_track_at(s, &p);
    int type = side < 0 ? p.side_l : p.side_r;
    float wall = side < 0 ? p.wall_l : p.wall_r;
    FkEnd f; int fork = 0;
    if (p.strand == 0 && (p.flags & BR_TF_FORK)) {
        fork_probe(&p, s, side, &f);
        fork = f.found;
        if (fork && (p.xflags & (side < 0 ? BR_XF_OPEN_L : BR_XF_OPEN_R)) && wall > 30.0f) wall -= 30.0f;
    }
    GPt g[GP_MAX + 4];
    int n = side_profile(&p, side, type, wall, fork, &f, 0, g);
    if (n == 0) return BR_SEA_Y;
    if (o <= 0) return g[0].y;
    for (int i = 0; i + 1 < n; i++)
        if (o <= g[i + 1].o) { float d = g[i + 1].o - g[i].o; float t = d > 1e-4f ? (o - g[i].o) / d : 1.0f; return g[i].y + (g[i + 1].y - g[i].y) * t; }
    return g[n - 1].y;
}

static void ground_cell(BR_MB **mb, float s_a, float cell, int lod)
{
    g_gs = s_a + 0.5f * cell;
    BR_TrackPoint A, B;
    float s_b = s_a + cell;
    br_track_at(s_a, &A); br_track_at(s_b, &B);
    int tun = (A.flags & BR_TF_TUNNEL) != 0 && (B.flags & BR_TF_TUNNEL) != 0;
    PG_V3 up = pg_v3(0, 1, 0);
    uint32_t seed = (uint32_t)(s_a * 7.0f) * 2654435761u;
    float jit = 0.92f + 0.16f * (float)((seed >> 8) & 255u) / 255.0f;
    (void)up; (void)jit;
    int on_branch = A.strand != 0 && br_track_strand_kind(A.strand) == BR_STRAND_BRANCH;
    if (on_branch && !tun) goto tunnel_part;                   /* a branch's ground is built by the spine (see fork_probe) */
    for (int side = -1; side <= 1; side += 2) {
        int type = side < 0 ? A.side_l : A.side_r, typeB = side < 0 ? B.side_l : B.side_r;
        if (type == BR_SIDE_NONE || typeB == BR_SIDE_NONE) continue;
        int open = side < 0 ? BR_XF_OPEN_L : BR_XF_OPEN_R;
        FkEnd fa, fb;
        memset(&fa, 0, sizeof fa); memset(&fb, 0, sizeof fb);
        if (!tun && ((A.flags | B.flags) & BR_TF_FORK)) { fork_probe(&A, s_a, side, &fa); fork_probe(&B, s_b, side, &fb); }
        int fork = fa.found || fb.found;
        int tout = fa.found ? fa.type : fb.found ? fb.type : 0;
        float wA = side < 0 ? A.wall_l : A.wall_r, wB = side < 0 ? B.wall_l : B.wall_r;
        if ((A.xflags | B.xflags) & open) {                    /* fork gore / junction opening */
            if (!fork || ((A.xflags | B.xflags) & BR_XF_JUNC)) continue;
            wA = wA > 30.0f ? wA - 30.0f : wA; wB = wB > 30.0f ? wB - 30.0f : wB;
        }
        GPt ga[GP_MAX + 4], gb[GP_MAX + 4];
        int na = side_profile(&A, side, type, wA, fork, &fa, tout, ga), nb = side_profile(&B, side, typeB, wB, fork, &fb, tout, gb);
        int n = na < nb ? na : nb;
        PG_V3 hA = hright(&A), hB = hright(&B);
        PG_V3 sa = pg_v3_add(pg_v3(A.pos.x, 0, A.pos.z), pg_v3_scale(hA, side * (wA + 0.35f))), sb = pg_v3_add(pg_v3(B.pos.x, 0, B.pos.z), pg_v3_scale(hB, side * (wB + 0.35f)));
        for (int i = 0; i + 1 < n; i++) {
            PG_V3 p[4];
            p[0] = pg_v3_add(sa, pg_v3_scale(hA, side * ga[i].o)); p[0].y = ga[i].y;
            p[1] = pg_v3_add(sa, pg_v3_scale(hA, side * ga[i + 1].o)); p[1].y = ga[i + 1].y;
            p[2] = pg_v3_add(sb, pg_v3_scale(hB, side * gb[i + 1].o)); p[2].y = gb[i + 1].y;
            p[3] = pg_v3_add(sb, pg_v3_scale(hB, side * gb[i].o)); p[3].y = gb[i].y;
            if (fork && i == 1 && fa.inside && fb.inside) continue;                      /* under the branch's asphalt: no ground (the painter's order would lay it over the road) */
            if (fork && fabsf(ga[i + 1].o - ga[i].o) < 0.05f && fabsf(gb[i + 1].o - gb[i].o) < 0.05f) continue;   /* a collapsed strip at the ends of a fork */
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
            ground_strip(mb, p, c, mat, lod, (int)(s_a / cell) * 5 + i + (side > 0 ? 3 : 0), ga[i + 1].far || gb[i + 1].far);
        }
    }
tunnel_part:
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
        int tm = (i == 2 || i == 3) ? topmat : sidemat;
        br_mb_quad_uv(mb[w2_sheet(tm)], p, w2_uv(tm), c, &up, 0);
    }
    if (T->region == BR_REGION_COAST)
        for (int side = -1; side <= 1; side += 2) {          /* sheer skirts down to the sea beside the block */
            float o = side * 30.0f;
            PG_V3 p[4] = { rowp(&A, o), rowp(&B, o), rowp(&B, o), rowp(&A, o) };
            p[0].y = A.pos.y - 1.5f; p[1].y = B.pos.y - 1.5f; p[2].y = BR_SEA_Y + 0.3f; p[3].y = BR_SEA_Y + 0.3f;
            PG_V3 out = pg_v3_scale(hright(&A), (float)side);
            br_mb_quad_uv(mb[w2_sheet(W2_CLIFF)], p, w2_uv(W2_CLIFF), NULL, &out, 0);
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
        const WTheme *tw = w_theme();
        int own = tw->tun_wall.r | tw->tun_wall.g | tw->tun_wall.b;
        float wr = own ? (float)tw->tun_wall.r : 255.0f, wg = own ? (float)tw->tun_wall.g : 238.0f, wb = own ? (float)tw->tun_wall.b : 205.0f;
        for (int k = 0; k < 4; k++) { float v = f[k] > 1 ? 1 : f[k]; c[k] = pg_rgb((uint8_t)(wr * v), (uint8_t)(wg * v), (uint8_t)(wb * v)); }
        float t[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
        br_mb_quad(mb, p, t, c, &inward, 0);
    }
    /* ceiling lamp strip: lamps every 12 m */
    for (float sl = ceilf(s_a / tun_pitch()) * tun_pitch(); sl < s_a + cell - 0.01f; sl += tun_pitch()) {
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
    if (strand_of(s) != 0) return 0;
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
    if (pass == 1 && strand_of(s_a) == 0) trk_overhead_cell(mb, s_a, cell);
    if ((A.flags & BR_TF_BRIDGE) && pass == 0) {
        int viaduct = (A.flags & BR_TF_VIADUCT) != 0;
        float hw = fmaxf(A.wall, B.wall) + 0.8f, th = viaduct ? 2.2f : 1.7f;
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
        if (fmodf(mid + 12.0f, pitch) < cell && !((A.xflags | B.xflags) & XF_OVER)) {      /* pier (none where the deck spans another road) */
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

/* ================================================================ module */
static BR_MB *g_mb, *g_gb[4];
static int nbuilt;
static uint32_t frame_no;
static int g_fresh;
static int cur_route, cur_rev;

static void build_seg(int i)
{
    SegMesh *sm = &SM[i];
    BR_MB *mb = g_mb, **gb = g_gb;
    int strand = SEG_STR[i];
    float s0 = br_track_seg_s0(i), sl0 = (float)SEG_K0[i];
    BR_TrackPoint M; br_track_at(s0 + BR_SEG_LEN * 0.5f, &M);
    sm->origin = M.pos;
    for (int lod = 0; lod < 3; lod++) {
        for (int k = 0; k < 4; k++) br_mb_reset(gb[k]);
        int n = (int)(BR_SEG_LEN / GCELL[lod]);
        for (int j = 0; j < n; j++) { ground_cell(gb, s0 + (float)j * GCELL[lod], GCELL[lod], lod); for (int k = 0; k < 4; k++) br_mb_block(gb[k]); }
        for (int k = 0; k < 4; k++) if (br_mb_tris(gb[k]) > 0) sm->g_a[lod][k] = br_mb_finish_pair(gb[k], sm->origin, &sm->g_b[lod][k]);
        br_mb_reset(mb);
        float tc = TCELL[lod];
        n = (int)(BR_SEG_LEN / tc);
        for (int j = 0; j < n; j++) { tunnel_cell(mb, s0 + (float)j * tc, tc, lod); br_mb_block(mb); }
        if (br_mb_tris(mb) > 0) sm->t_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->t_b[lod]);
    }
    for (int lod = 0; lod < 4; lod++) {
        int n = (int)floorf(BR_SEG_LEN / W_RCELL[lod] + 0.5f);
        float cell = BR_SEG_LEN / (float)n;
        br_mb_reset(mb);
        for (int j = 0; j < n; j++) { w_road_asphalt(mb, s0 + (float)j * cell, cell, lod); br_mb_block(mb); }
        sm->ra_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->ra_b[lod]);
        br_mb_reset(mb);
        for (int j = 0; j < n; j++) { w_road_marks(mb, s0 + (float)j * cell, cell, lod); br_mb_block(mb); }        sm->r_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->r_b[lod]);
        if (lod < 2) {
            br_mb_reset(mb);
            w_road_decals(mb, s0, s0 + BR_SEG_LEN); br_mb_block(mb);
            if (br_mb_tris(mb) > 0) sm->rd_a[lod] = br_mb_finish_pair(mb, sm->origin, &sm->rd_b[lod]);
        }
    }
    br_mb_reset(mb);
    if (strand == 0)
        for (int f = 0; f < nfeats; f++) {                                   /* portals belong to the first/last cell of a tunnel */
            if (feats[f].flag != BR_TF_TUNNEL) continue;
            if (feats[f].s0 >= sl0 && feats[f].s0 < sl0 + BR_SEG_LEN) { emit_portal(mb, feats[f].s0, -1); br_mb_block(mb); }
            if (feats[f].s1 >= sl0 && feats[f].s1 < sl0 + BR_SEG_LEN) { emit_portal(mb, feats[f].s1, +1); br_mb_block(mb); }
        }
    if (br_mb_tris(mb) > 0) sm->po_a = br_mb_finish_pair(mb, sm->origin, &sm->po_b);
    br_mb_reset(mb);
    for (int j = 0; j < 4; j++) { structure_cell(mb, s0 + (float)j * 6.0f, 6.0f, 0); br_mb_block(mb); }
    if (br_mb_tris(mb) > 0) sm->u_a = br_mb_finish_pair(mb, sm->origin, &sm->u_b);
    br_mb_reset(mb);
    for (int j = 0; j < 4; j++) { structure_cell(mb, s0 + (float)j * 6.0f, 6.0f, 1); br_mb_block(mb); }
    if (br_mb_tris(mb) > 0) sm->s_a = br_mb_finish_pair(mb, sm->origin, &sm->s_b);
    br_scenery_build_seg(i);
    sm->built = 1; sm->used = frame_no; nbuilt++;
}

static void free_seg(int i)
{
    SegMesh *sm = &SM[i];
    for (int l = 0; l < 3; l++) {
        for (int k = 0; k < 4; k++) br_mesh_free_pair(sm->g_a[l][k], sm->g_b[l][k]);
        br_mesh_free_pair(sm->t_a[l], sm->t_b[l]);
    }
    for (int l = 0; l < 4; l++) { br_mesh_free_pair(sm->ra_a[l], sm->ra_b[l]); br_mesh_free_pair(sm->r_a[l], sm->r_b[l]); }
    for (int l = 0; l < 2; l++) br_mesh_free_pair(sm->rd_a[l], sm->rd_b[l]);
    br_mesh_free_pair(sm->po_a, sm->po_b);
    br_mesh_free_pair(sm->s_a, sm->s_b);
    br_mesh_free_pair(sm->u_a, sm->u_b);
    if (sm->built) br_scenery_free_seg(i);
    memset(sm, 0, sizeof *sm);
    nbuilt--;
}

static void free_meshes(void)
{
    if (SM) {
        for (int i = 0; i < NSEGS; i++) if (SM[i].built) free_seg(i);
        free(SM); SM = NULL;
    }
    nbuilt = 0;
    if (g_mb) { br_mb_free(g_mb); g_mb = NULL; }
    for (int k = 0; k < 4; k++) if (g_gb[k]) { br_mb_free(g_gb[k]); g_gb[k] = NULL; }
}

/* layout index space: see loc.h (0..5 legacy, 6 test, 7 long, 8 chain, 9 kit showroom, 10.. locations, then link routes) */
static const WTrackDef *legacy_for(int index, int region)
{
    int base = region == BR_REGION_CITY ? 2 : region == BR_REGION_MOUNTAIN ? 4 : 0;
    return &W_TRACKS[base + (index & 1)];
}
const WTrackDef *trk_def_of(int index)
{
    static WTrackDef lng; static int have_long;
    if (index == W_NTRACKS) return &W_TEST_TRACK;                 /* 6: the engine test location (dev only, not in the menu) */
    if (index == W_NTRACKS + 1) {                                 /* 7: a synthetic 16 km loop */
        if (!have_long) { const char *k = getenv("BR_LONGKM"); trk_make_long(&lng, k ? (float)atof(k) : 16.0f); have_long = 1; }
        return &lng;
    }
    if (index == W_NTRACKS + 2) return trk_chain_test();         /* 8: a chained link route of two ranges */
    if (index == BR_LAYOUT_KITSHOW) return LOC_kitshow.built ? &LOC_kitshow.track : &W_TEST_TRACK;
    if (index >= BR_LAYOUT_LOC0 && index < BR_LAYOUT_LINK0) {
        const WLoc *l = w_loc(index - BR_LAYOUT_LOC0);
        if (l->built) return &l->track;
        return legacy_for(index, l->region);                      /* not built yet: a legacy layout of the same region stands in */
    }
    if (index >= BR_LAYOUT_LINK0 && index < BR_LAYOUT_COUNT) {
        const WTrackDef *d = w_link_def(index - BR_LAYOUT_LINK0);
        if (d) return d;
        return legacy_for(index, BR_REGION_COAST);
    }
    if (index < 0 || index >= BR_LAYOUT_COUNT) index = 0;
    return &W_TRACKS[index < W_NTRACKS ? index : 0];
}
int br_track_route_count(int track) { const WTrackDef *d = trk_def_of(track); return 1 + (d->routes ? d->nroutes : 0); }
const char *br_track_route_name(int track, int route)
{
    const WTrackDef *d = trk_def_of(track);
    if (route <= 0 || !d->routes || route > d->nroutes) return "lap";
    return d->routes[route - 1].name;
}
int br_track_route_index(void) { return cur_route; }

int br_track_load_route(int index, int route, int reverse)
{
    if (index < 0 || index >= BR_LAYOUT_COUNT) index = 0;
    int first = (cur < 0);
    free_meshes();
    trk_route_prefer_clear();
    const WTrackDef *def = trk_def_of(index);
    if (def->nlegs > 0 && route == 0) route = 1;        /* a composed (chained) definition is only its link route */
    cur = index; cur_route = route; cur_rev = reverse;
    w_tex_init();
    double t_load0 = (double)SDL_GetTicks();
    trk_build_all(def, reverse, route);
    const WLoc *loc = w_loc_of_def(def);
    if (loc) w_theme_use(&loc->theme); else w_theme_set(def->theme);
    w_world_prepare();
    lt_request(loc);                                         /* the location's textures are painted by the first frame (world_ltex.c) */
    if (loc && def == &loc->track) w_kit_load(loc);
    else {
        float r0 = 0, la = 0, lb = 0;
        if (loc && def->nlegs > 0 && trk_chain_leg(0, &r0, &la, &lb)) w_kit_load_leg(loc, la, lb, r0);     /* a link route: the first leg's kit ... */
        else w_kit_load(NULL);
        if (def->nlegs > 1 && trk_chain_leg(1, &r0, &la, &lb)) {                                          /* ... and its theme blends into the second leg's */
            const WTrackDef *d1 = def->legs[1].def;
            const WLoc *l1 = NULL;
            for (int i = 0; i < BR_LOC_COUNT && !l1; i++) { const WLoc *q = w_loc(i); if (q && q->built && d1 == &q->track) l1 = q; }
            WTheme tb;
            if (l1) tb = l1->theme; else w_theme_of_index(&tb, d1->theme);
            w_theme_link(&tb, r0, 170.0f, reverse);
        }
    }
    SM = calloc((size_t)NSEGS, sizeof *SM);
    if (!SM) pg_fatal("out of memory (track meshes)");
    g_mb = br_mb_new();
    for (int k = 0; k < 4; k++) g_gb[k] = br_mb_new();
    g_fresh = 1; frame_no = 0;
    pg_log("track %s%s%s: %.0f m, %d strands, %d segments, loaded in %.0f ms", def->id, route ? " route " : "", route ? br_track_route_name(index, route) : "", (double)ST[0].n, NST, NSEGS, (double)SDL_GetTicks() - t_load0);
    if (!first) br_scenery_rebuild();
    trk_dev_loaded();
    if (getenv("BR_TAKEFORK")) for (int b = 0; b < br_track_branch_count(); b++) { BR_Branch bb; if (br_track_branch(b, &bb)) br_track_route_prefer(bb.strand, 1); }   /* dev: lookahead takes every fork */
    return 0;
}

int br_track_load(int index)
{
    const char *r = getenv("BR_ROUTE"), *v = getenv("BR_REVERSE"), *f = getenv("BR_TRACKFORCE");   /* dev: BR_TRACKFORCE=n loads layout n whatever the flow asks for */
    if (f) index = atoi(f);
    return br_track_load_route(index, r ? atoi(r) : 0, v ? atoi(v) : 0);
}

int br_track_init(void)
{
    const char *e = getenv("BR_TRACK");
    return br_track_load(e ? atoi(e) : 0);
}
void br_track_update(void) {}

#define BG_TRIS    8000          /* the SDK's BG triangle capacity (sdk/pg3d.c MAX_BG) */
#define BG_MARGIN  120           /* headroom for the estimate (rounding, billboards that count as BG) */
static int g_cull_dropped;       /* dev: far segments the last frame dropped for the triangle budget */
static int mesh_tris(const PG_Mesh *m) { return m ? m->ni / 3 : 0; }
int br_track_cull_dropped(void) { return g_cull_dropped; }
static int wskip(const char *n) { const char *e = getenv("BR_WSKIP"); return e && strstr(e, n); }
void br_track_render(SDL_Renderer *r, int phase)
{
    if (phase == BR_PH_OVERLAY) { trk_dev_render_map(r); return; }
    if (phase == BR_PH_FX) { if (SM && !trk_dev_map_active()) w_atmo_draw(); return; }
    if (phase != BR_PH_WORLD || !SM) return;
    {   /* dev only: BR_TRACKSWAP=n loads the next layout after n frames (exercises the rebuild path under the sanitizers) */
        static int frames = 0, swap_at = -2;
        if (swap_at == -2) { const char *e = getenv("BR_TRACKSWAP"); swap_at = e ? atoi(e) : -1; }
        if (swap_at > 0 && ++frames % swap_at == 0) { br_track_load((cur + 1) % BR_LAYOUT_COUNT); return; }
    }
    if (trk_dev_map_active()) return;                    /* the top-down debug map replaces the 3D world */
    const BR_View *v = br_view();
    BR_Vis vis;
    br_track_visible(v->eye, v->yaw, v->fov, BR_DRAW_DIST, &vis);
    const WTex *tx = w_tex();
    PG_Color white = pg_rgb(255, 255, 255);
    int budget = g_fresh ? 100000 : BUILD_PER_FRAME;
    g_fresh = 0;
    frame_no++;
    /* The SDK keeps BG_TRIS triangles per frame and drops whatever is submitted after that; the draw below is far to near, so an overfull frame
     * would lose the NEAR road and walls first.  Hence the frame is planned before it is drawn: (1) the essentials of every visible segment (ground,
     * road, walls, structures) are counted, and if they do not fit the farthest segments go; (2) the roadside objects get what is left, the NEAR
     * segments first, each at its distance's detail level, else one level coarser, else none.  Far props degrade first; the road never does. */
    static int ess[BR_MAX_VIS], plod[BR_MAX_VIS];
    static uint8_t lodv[BR_MAX_VIS], rlv[BR_MAX_VIS], agv[BR_MAX_VIS];
    int total = 0, first = 0;
    for (int i = 0; i < vis.n; i++) {
        int sg = vis.seg[i];
        SegMesh *sm = &SM[sg];
        ess[i] = 0; plod[i] = -1;
        if (!sm->built) {
            if (budget <= 0) continue;
            budget--; build_seg(sg);
        }
        sm->used = frame_no;
        float d = vis.dist[i];
        int lod = d < 42.0f ? 0 : d < 110.0f ? 1 : 2;
        int rl = d < RLOD_D[0] ? 0 : d < RLOD_D[1] ? 1 : d < RLOD_D[2] ? 2 : 3;
        BR_TrackPoint M; br_track_at(br_track_seg_mid(sg), &M);
        int against = pg_v3_dot(pg_v3_sub(v->eye, M.pos), M.tan) > 0;       /* camera ahead of the segment, looking against the direction of play */
        lodv[i] = (uint8_t)lod; rlv[i] = (uint8_t)rl; agv[i] = (uint8_t)against;
        int n = 0;
        for (int k = 0; k < 4; k++) n += mesh_tris(against ? sm->g_a[lod][k] : sm->g_b[lod][k]);
        if (lod < 2) n += mesh_tris(against ? sm->u_a : sm->u_b) + mesh_tris(against ? sm->s_a : sm->s_b);
        n += mesh_tris(against ? sm->ra_a[rl] : sm->ra_b[rl]) + mesh_tris(against ? sm->r_a[rl] : sm->r_b[rl]) + mesh_tris(against ? sm->po_a : sm->po_b);
        if (rl < 2) n += mesh_tris(against ? sm->rd_a[rl] : sm->rd_b[rl]);
        n += mesh_tris(against ? sm->t_a[lod] : sm->t_b[lod]);
        ess[i] = n; total += n;
        plod[i] = lod;
    }
    const int limit = BG_TRIS - BG_MARGIN - br_scenery_bg_front();
    while (total > limit && first < vis.n) total -= ess[first++];            /* too much road even without props: the farthest segments go */
    int left = limit - total;
    for (int i = vis.n - 1; i >= first; i--) {                                /* near to far */
        if (plod[i] < 0) continue;
        int want = plod[i], c = br_scenery_segment_tris(vis.seg[i], want, agv[i]);
        if (c > left && want < 2) { want++; c = br_scenery_segment_tris(vis.seg[i], want, agv[i]); }
        if (c > left) { plod[i] = -1; continue; }
        left -= c; plod[i] = want;
    }
    g_cull_dropped = first;
    for (int i = first; i < vis.n; i++) {
        int sg = vis.seg[i];
        SegMesh *sm = &SM[sg];
        if (!sm->built) continue;
        int lod = lodv[i], rl = rlv[i], against = agv[i];
        PG_M4 m = pg_m4_translate(sm->origin.x, sm->origin.y, sm->origin.z);
        if (!wskip("ground"))
            for (int k = 0; k < 4; k++)
                if (sm->g_a[lod][k]) pg3d_mesh(against ? sm->g_a[lod][k] : sm->g_b[lod][k], w2_sheet_tex(k), &m, white, PG3D_BG);
        if (sm->u_a && lod < 2) pg3d_mesh(against ? sm->u_a : sm->u_b, tx->w1, &m, white, PG3D_BG);
        if (!wskip("road")) {
            pg3d_mesh(against ? sm->ra_a[rl] : sm->ra_b[rl], rl == 0 ? tx->rd0 : tx->rd1, &m, white, PG3D_BG);
            if (rl < 2 && sm->rd_a[rl]) pg3d_mesh(against ? sm->rd_a[rl] : sm->rd_b[rl], tx->rdc, &m, white, PG3D_BG);
            pg3d_mesh(against ? sm->r_a[rl] : sm->r_b[rl], tx->wm, &m, white, PG3D_BG);
            if (sm->po_a) pg3d_mesh(against ? sm->po_a : sm->po_b, tx->w1, &m, white, PG3D_BG);
        }
        if (sm->s_a && lod < 2 && !wskip("struct")) pg3d_mesh(against ? sm->s_a : sm->s_b, tx->w1, &m, white, PG3D_BG);
        if (sm->t_a[lod]) pg3d_mesh(against ? sm->t_a[lod] : sm->t_b[lod], tx->w1, &m, white, PG3D_BG | PG3D_UNLIT);
        if (!wskip("scen")) br_scenery_segment_ex(sg, plod[i], against);
    }
    while (nbuilt > CACHE_MAX) {                          /* evict the least recently used segment that was not drawn this frame */
        int worst = -1; uint32_t wu = frame_no;
        for (int i = 0; i < NSEGS; i++) if (SM[i].built && SM[i].used < wu) { wu = SM[i].used; worst = i; }
        if (worst < 0) break;
        free_seg(worst);
    }
}

void br_track_shutdown(void)
{
    free_meshes();
    trk_free_all();
    cur = -1;
}

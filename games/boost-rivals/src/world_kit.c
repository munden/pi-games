/* world_kit.c - the prop kit engine: turns a location's rule table into placements on the loaded route (forward, reversed, range
 * loop) and emits them per dense segment into the same lazily built, fixed-pool meshes the scenery uses.
 *
 *  - placements are generated ONCE at load in the SOURCE frame of the definition (rule s ranges are spine metres), mapped through
 *    the route (range, reverse: s -> L - s and left <-> right) and stored sorted by extended s (about 24 bytes each);
 *  - emission looks the segment up by binary search; nothing is allocated per frame, the per-segment builders reuse scenery.c's BR_MBs;
 *  - nothing is placed in tunnels, on bridges (unless RF_DECK), in fork and junction openings, or where the engine has no ground
 *    (unless RF_ANYSIDE / RF_WATER);
 *  - engine leftovers are automatic: lamps on branches and cross streets, trees in tree medians, parked cars in parking lanes,
 *    traffic lights at junction corners and trees along forks. */
#include "world_kit.h"
#include "kit_frost.h"
#include "track_priv.h"

float trk_route_rel(float s);
float trk_route_len(void);
void kit_lamp_style(KCtx *c, int style, float h);

enum { KF_ABSD = 0x100, KF_LAMP = 0x200, KF_AUTO = 0x400 };
typedef struct { float s, o, p; uint16_t prop, flags; int8_t side; uint8_t var; uint16_t seed; } KPl;
#define PL_MAX 30000
static KPl *PL;
static int NPL;
static const WLoc *cur;
static PG_Mesh *lm_mesh[SC_N];
static int lamp_style = -1;      /* the lamp prop of the location (rule table), -1 = engine default */
static float lamp_h = 9.0f;

const WLoc *w_loc_current(void) { return cur; }
int w_kit_active(void) { return cur != NULL && PL != NULL; }
/* a link route carries the kit of its first leg only: lk_* is that leg (route s lk_r0 .. lk_r0 + lk_b - lk_a, in the forward frame) */
static int lk_on;
static float lk_a, lk_b, lk_r0;
int w_kit_active_at(float s)
{
    if (!w_kit_active()) return 0;
    if (!lk_on) return 1;
    float L = br_track_length(), r1 = lk_r0 + (lk_b - lk_a);
    float lo = T_reverse ? L - r1 : lk_r0, hi = T_reverse ? L - lk_r0 : r1;
    return s >= lo - 1.0f && s <= hi + 1.0f;
}
/* extension props (region kits, ids above the shared catalogue) are served by the KIT_EXT descriptors the region files register (world_kit.h) */
extern const KitExt __start_br_kit_ext[] __attribute__((weak));
extern const KitExt __stop_br_kit_ext[] __attribute__((weak));
static const KPropDef *kdef(int p)
{
    if (p > KP_NONE && p < KP_COUNT) return &K_PROPS[p];
    if (p < KP_COUNT || p >= KP_ID_END) return NULL;
    for (const KitExt *e = __start_br_kit_ext; e && e < __stop_br_kit_ext; e++)
        if (p >= e->id0 && p < e->id0 + e->span) return e->lookup(p);
    return NULL;
}
const char *w_kit_prop_name(int prop) { const KPropDef *d = kdef(prop); return d ? d->name : "none"; }

static PG_V3 hdir(const BR_TrackPoint *t) { return pg_v3_norm(pg_v3(-t->tan.z, 0, t->tan.x)); }
static PG_V3 fdir(const BR_TrackPoint *t) { return pg_v3_norm(pg_v3(t->tan.x, 0, t->tan.z)); }

static void kit_audit(void);
static int is_tree(int p) { return p == KP_PALM || p == KP_PINE || p == KP_BROAD || p == KP_CYPRESS; }
static int is_small(int p)
{
    switch (p) {
    case KP_PALM: case KP_PINE: case KP_BROAD: case KP_CYPRESS: case KP_BUSH: case KP_ROCK: case KP_HEDGE: case KP_BIN: case KP_BENCH:
    case KP_PLANTER: case KP_FLAGS: case KP_BOLLARDS: case KP_CONES: case KP_REEDS: case KP_FENCE: return 1;
    default: return 0;
    }
}
static int is_lamp(int p) { return p == KP_LAMP_COBRA || p == KP_LAMP_DOUBLE || p == KP_LAMP_GLOBE; }

static void add(float s, int prop, int side, float o, float p, int var, unsigned fl, uint32_t seed)
{
    if (NPL >= PL_MAX) return;
    KPl *k = &PL[NPL++];
    k->s = s; k->o = o; k->p = p; k->prop = (uint16_t)prop; k->flags = (uint16_t)fl; k->side = (int8_t)side; k->var = (uint8_t)var; k->seed = (uint16_t)(seed & 0xFFFFu);
}
static int cmp_pl(const void *a, const void *b)
{
    const KPl *x = a, *y = b;
    return x->s < y->s ? -1 : x->s > y->s ? 1 : (int)x->prop - (int)y->prop;
}

/* source spine s -> route s (strand 0).  Returns 0 when the point is not on the route. */
static int map_s(float s_src, float *r)
{
    if (lk_on) {
        float L = br_track_length(), v = lk_r0 + s_src - lk_a;
        if (s_src < lk_a + 1.0f || s_src > lk_b - 1.0f || v < 1.0f || v > L - 1.0f) return 0;
        *r = T_reverse ? L - v : v;
        return 1;
    }
    float v = trk_route_rel(s_src), rl = trk_route_len(), L = br_track_length();
    if (rl > 0.0f && (v < 1.0f || v > rl - 1.0f)) return 0;
    if (v < 1.0f || v > L - 1.0f) return 0;
    *r = T_reverse ? L - v : v;
    return 1;
}

/* may a prop of this rule stand at route point r on `side`?  Returns the ground check result in *ground */
static int site_ok(float r, int side, float o, unsigned fl, int prop, float *ground)
{
    BR_TrackPoint t; br_track_at(r, &t);
    if (t.strand != 0 && !(fl & KF_AUTO)) return 0;
    if ((t.flags & BR_TF_TUNNEL) && !(fl & RF_INTUNNEL)) return 0;
    if ((t.flags & BR_TF_UNDERPASS) && !(fl & RF_INTUNNEL)) return 0;
    if ((t.flags & (BR_TF_BRIDGE | BR_TF_VIADUCT | BR_TF_DAM)) && !(fl & (RF_DECK | RF_ANYSIDE | RF_WATER))) return 0;
    if (t.xflags & BR_XF_JUNC) return 0;
    if (side < 0 ? (t.xflags & BR_XF_OPEN_L) : (t.xflags & BR_XF_OPEN_R)) return 0;
    if (t.flags & BR_TF_JUMP) return 0;
    int type = side < 0 ? t.side_l : t.side_r;
    if (fl & RF_DECK) { *ground = br_track_height(r, side * (side < 0 ? t.wall_l : t.wall_r)); return 1; }
    if (type == BR_SIDE_NONE && !(fl & (RF_ANYSIDE | RF_WATER))) return 0;
    float g = br_track_ground(r, side, o);
    int water = g <= BR_SEA_Y + 0.6f;
    if (fl & RF_WATER) { if (!water) return 0; }
    else if (water && !(fl & RF_ANYSIDE)) return 0;
    (void)prop;
    *ground = g;
    return 1;
}

static uint32_t loc_seed(const WLoc *l)
{
    uint32_t h = 2166136261u;
    for (const char *p = l->id; *p; p++) h = (h ^ (uint32_t)(unsigned char)*p) * 16777619u;
    return h;
}

static int tree_prop(const WLoc *l)
{
    for (int i = 0; i < l->nrules; i++) if (is_tree(l->rules[i].prop)) return l->rules[i].prop;
    return KP_BROAD;
}

static void gen_rules(const WLoc *l)
{
    const WTrackDef *T = &l->track;
    uint32_t base = loc_seed(l);
    for (int i = 0; i < l->nrules; i++) {
        const WRule *r = &l->rules[i];
        if (!kdef(r->prop) || r->spacing < 2.5f) continue;
        if (is_lamp(r->prop)) continue;                          /* lamp rules only pick the style: the theme lamp table places them */
        int idx = 0;
        float rl = trk_route_len(), cl = br_track_length() - rl;                /* a ranged route is closed by a connector: route s rl .. rl + cl */
        int conn_rule = (r->flags & RF_CONN) != 0;
        if (conn_rule && (lk_on || rl <= 0.0f || cl < 8.0f)) continue;
        for (float s = r->s0 + r->spacing * 0.5f; s < r->s1; s += r->spacing, idx++) {
            uint32_t h = w_hsh(base + (uint32_t)i * 7919u + (uint32_t)idx * 104729u);
            for (int sd = 0; sd < 2; sd++) {
                int side;                                                  /* the side in the SOURCE frame: -1 left, +1 right */
                switch (r->side) {
                case RS_LEFT: side = -1; break;
                case RS_RIGHT: side = 1; break;
                case RS_ALT: side = (idx & 1) ? 1 : -1; break;
                case RS_MEDIAN: side = 1; break;
                default: side = sd ? 1 : -1; break;
                }
                if (sd == 1 && (r->side != RS_BOTH)) break;
                uint32_t hs = h + (uint32_t)sd * 15485863u;
                if (w_hf(hs + 1u) < r->skip) continue;
                float ss = s + (w_hf(hs + 2u) * 2.0f - 1.0f) * r->jit_s;
                if (ss < r->s0 || ss > r->s1) continue;
                float o = r->setback + (w_hf(hs + 3u) * 2.0f - 1.0f) * r->jit_o;
                if (o < 0 && r->side != RS_MEDIAN) o = 0;
                int skip = 0;
                for (int j = 0; j < T->njn && !lk_on; j++)                    /* keep clear of cross streets */
                    if (fabsf(ss - T->jn[j].s) < 26.0f && o < 36.0f && !(r->flags & RF_ROAD)) skip = 1;
                if (skip) continue;
                float rr;
                if (conn_rule) {
                    if (ss < 1.0f || ss > cl - 1.0f) continue;
                    rr = T_reverse ? br_track_length() - (rl + ss) : rl + ss;
                } else if (!map_s(ss, &rr)) continue;
                int rside = T_reverse ? -side : side;
                float ground = 0.0f;
                unsigned fl = r->flags;
                if (r->side != RS_MEDIAN && !(fl & RF_ROAD)) {          /* beside a fork: nothing on the branch's asphalt, big things stand beyond it */
                    float no, fo;
                    if (trk_fork_band(rr, rside, &no, &fo) && (!is_small(r->prop) ? o < fo + 1.5f : (o + 1.5f > no && o - 1.5f < fo))) o += fo + 1.5f;
                }
                if (r->side == RS_MEDIAN) {
                    BR_RoadXS xs; br_track_xs(rr, &xs);
                    if (xs.med_half < 0.5f && !(fl & RF_ROAD)) continue;
                    BR_TrackPoint t; br_track_at(rr, &t);
                    if ((t.flags & (BR_TF_TUNNEL | BR_TF_UNDERPASS)) && !(fl & RF_INTUNNEL)) continue;
                    if (t.xflags & BR_XF_JUNC) continue;
                    add(rr, r->prop, 1, o, r->p0 + (r->p1 - r->p0) * w_hf(hs + 4u), r->var >= 0 ? r->var : (int)(w_hf(hs + 5u) * 8.0f), fl | KF_ABSD, hs);
                    continue;
                }
                if (!site_ok(rr, rside, o, fl, r->prop, &ground)) continue;
                add(rr, r->prop, rside, o, r->p0 + (r->p1 - r->p0) * w_hf(hs + 4u), r->var >= 0 ? r->var : (int)(w_hf(hs + 5u) * 8.0f), fl, hs);
            }
        }
    }
}

static void gen_auto(const WLoc *l)
{
    uint32_t base = loc_seed(l) ^ 0x5bd1e995u;
    float L = br_track_length();
    int tp = tree_prop(l);
    /* lamps on branches and cross streets (the spine's lamps come from the theme's lamp table) */
    if (l->theme.lamp_mode != 0)
        for (int k = 1; k < br_track_strand_count(); k++) {
            float b0 = br_track_strand_base(k), len = br_track_strand_len(k);
            for (float s = 14.0f; s < len - 10.0f; s += 34.0f)
                for (int side = -1; side <= 1; side += 2) {
                    float g;
                    if (!site_ok(b0 + s, side, 0.9f, KF_AUTO, KP_LAMP_COBRA, &g)) continue;
                    add(b0 + s, lamp_style > 0 ? lamp_style : KP_LAMP_COBRA, side, 0.9f, lamp_h, 0, KF_LAMP | KF_AUTO, w_hsh(base + (uint32_t)(k * 1000) + (uint32_t)s));
                }
            /* and trees along the outer side of a fork, both sides of a cross street */
            for (float s = 20.0f; s < len - 14.0f; s += 21.0f) {
                int sides = br_track_strand_kind(k) == BR_STRAND_CROSS ? 2 : 1;
                for (int q = 0; q < sides; q++) {
                    int side = q ? -1 : 1;
                    if (br_track_strand_kind(k) == BR_STRAND_BRANCH) {       /* the outer side of a fork: right when it leaves right, left in the reverse direction */
                        BR_Branch bb;
                        for (int bi = 0; br_track_branch(bi, &bb); bi++) if (bb.strand == k) { side = bb.side; break; }
                    }
                    float g;
                    uint32_t h = w_hsh(base + 77u + (uint32_t)(k * 1009) + (uint32_t)s * 3u + (uint32_t)q);
                    if (w_hf(h) < 0.25f || !site_ok(b0 + s, side, 5.0f, KF_AUTO, tp, &g)) continue;
                    add(b0 + s, tp, side, 4.0f + 4.0f * w_hf(h + 1u), 0, (int)(w_hf(h + 2u) * 8.0f), KF_AUTO, h);
                }
            }
        }
    /* trees in the median, parked cars in parking lanes */
    for (float s = 10.0f; s < L - 6.0f; s += 15.0f) {
        BR_RoadXS xs; br_track_xs(s, &xs);
        BR_TrackPoint t; br_track_at(s, &t);
        if (t.flags & (BR_TF_TUNNEL | BR_TF_UNDERPASS | BR_TF_BRIDGE) || (t.xflags & BR_XF_JUNC)) continue;
        if (xs.med == BR_MED_TREES && xs.med_half > 1.0f) {
            uint32_t h = w_hsh(base + 31u + (uint32_t)s);
            add(s, tp, 1, 0.0f, 0.8f, (int)(w_hf(h) * 8.0f), KF_ABSD | KF_AUTO, h);
        }
    }
    for (float s = 8.0f; s < L - 6.0f; s += 8.6f) {
        BR_TrackPoint t; br_track_at(s, &t);
        if (t.flags & (BR_TF_TUNNEL | BR_TF_UNDERPASS | BR_TF_BRIDGE)) continue;
        if (t.xflags & (BR_XF_JUNC | BR_XF_OPEN_L | BR_XF_OPEN_R)) continue;
        for (int side = -1; side <= 1; side += 2) {
            float dc, w;
            if (!br_track_parking(s, side, &dc, &w)) continue;
            if (br_track_ground(s, side, 0.5f) <= BR_SEA_Y + 0.6f) continue;     /* no parked cars on a quay or causeway */
            uint32_t h = w_hsh(base + 911u + (uint32_t)(s * 3.0f) * 2u + (uint32_t)(side + 1));
            if (w_hf(h) < 0.5f) continue;
            add(s + (w_hf(h + 1u) - 0.5f) * 1.2f, KP_PARKED, side, dc, 0, (int)(w_hf(h + 2u) * 8.0f), KF_ABSD | KF_AUTO, h);
        }
    }
    /* junction corners: a traffic light and a lamp-free corner planter on each corner */
    for (int j = 0; j < NJN; j++) {
        float sj = JN[j].s, off = JN[j].spine_half + 3.2f;
        for (int a = -1; a <= 1; a += 2) for (int side = -1; side <= 1; side += 2) {
            float g, ss = sj + (float)a * off;
            uint32_t h = w_hsh(base + 4001u + (uint32_t)(j * 17 + (a + 1) * 3 + (side + 1)));
            if (!site_ok(ss, side, 0.8f, KF_AUTO | RF_ANYSIDE, KP_TRAFFICLIGHT, &g)) continue;
            add(ss, KP_TRAFFICLIGHT, side, 0.8f, 0, 0, KF_AUTO, h);
            if (!site_ok(ss + (float)a * 7.0f, side, 2.0f, KF_AUTO, KP_PLANTER, &g)) continue;
            add(ss + (float)a * 7.0f, KP_PLANTER, side, 2.0f, 0, 0, KF_AUTO, h + 1u);
        }
    }
}

/* ---------------------------------------------------------------- cost table */
static BR_MB *scratch[SC_N];
int w_kit_cost(int prop, int lod)
{
    if (!kdef(prop) || !kdef(prop)->build) return 0;
    for (int c = SC_KA0; c <= SC_KD1; c++) { if (!scratch[c]) scratch[c] = br_mb_new(); br_mb_reset(scratch[c]); }
    KCtx k;
    memset(&k, 0, sizeof k);
    for (int c = SC_KA0; c <= SC_KD1; c++) k.mb[c] = scratch[c];
    k.U = pg_v3(1, 0, 0); k.W = pg_v3(0, 0, 1); k.o = pg_v3(0, 0, 0); k.ylo = 0; k.lod = lod; k.seed = 12345u; k.base = pg_rgb(255, 255, 255); k.scale = 1.0f;
    k.p0 = prop == KP_TERRACE || prop == KP_SHOPROW || prop == KP_HOUSE ? 4.0f : prop == KP_TOWER ? 14.0f : prop == KP_HOTEL ? 7.0f : 0.0f;
    kdef(prop)->build(&k);
    int n = 0;
    for (int c = SC_KA0; c <= SC_KD1; c++) n += br_mb_tris(scratch[c]);
    return n;
}

/* ---------------------------------------------------------------- landmarks */
static void build_landmarks(const WLoc *l)
{
    for (int c = 0; c < SC_N; c++) if (lm_mesh[c]) { pg_mesh_free(lm_mesh[c]); lm_mesh[c] = NULL; }
    if (l->nlandmarks <= 0) return;
    BR_MB *mbs[SC_N];
    memset(mbs, 0, sizeof mbs);
    for (int c = SC_KA0; c <= SC_KD1; c++) mbs[c] = br_mb_new();
    for (int i = 0; i < l->nlandmarks; i++) {
        const WLandmark *m = &l->landmarks[i];
        float rr;
        if (!kdef(m->prop) || !map_s(m->s, &rr)) continue;
        int side = m->off < 0 ? -1 : 1, rside = T_reverse ? -side : side;
        BR_TrackPoint t; br_track_at(rr, &t);
        PG_V3 H = hdir(&t), F = fdir(&t);
        float lat = rside * (fabsf(m->off));
        KCtx k;
        memset(&k, 0, sizeof k);
        for (int c = SC_KA0; c <= SC_KD1; c++) k.mb[c] = mbs[c];
        k.o = pg_v3(t.pos.x + H.x * lat, t.pos.y + m->p1, t.pos.z + H.z * lat);
        k.ylo = k.o.y; k.s = rr; k.d = lat; k.side = rside; k.seed = w_hsh(loc_seed(l) + (uint32_t)i); k.var = m->var;
        k.U = pg_v3_scale(H, (float)rside); k.W = F;
        float a = m->yaw_deg * PG_PI / 180.0f, ca = cosf(a), sa = sinf(a);
        PG_V3 U = k.U, W = k.W;
        k.U = pg_v3(U.x * ca + W.x * sa, 0, U.z * ca + W.z * sa); k.W = pg_v3(W.x * ca - U.x * sa, 0, W.z * ca - U.z * sa);
        k.p0 = m->p0; k.scale = m->scale > 0.01f ? m->scale : 1.0f; k.lod = 0;
        k.base = w_shade(rr, lat, 1.0f);
        kdef(m->prop)->build(&k);
        if (getenv("BR_LMLOG")) {                /* dev: where along the approach does this landmark sit in the view (bearing from the heading, range)? */
            PG_V3 wp = k.o;
            for (int back = 100; back <= 700; back += 100) {
                BR_TrackPoint a; br_track_at(T_reverse ? rr + (float)back : rr - (float)back, &a);
                float dx = wp.x - a.pos.x, dz = wp.z - a.pos.z, hx = T_reverse ? -a.tan.x : a.tan.x, hz = T_reverse ? -a.tan.z : a.tan.z;
                float ang = (atan2f(dx, dz) - atan2f(hx, hz)) * 57.2958f;
                while (ang > 180.0f) ang -= 360.0f;
                while (ang < -180.0f) ang += 360.0f;
                pg_log("landmark %d (%s) route s %d: from %d m back bearing %+.0f deg (+ = left of the heading), range %d m", i, kdef(m->prop)->name, (int)rr, back, (double)ang, (int)sqrtf(dx * dx + dz * dz));
            }
        }
    }
    for (int c = SC_KA0; c <= SC_KD1; c++) {
        if (br_mb_tris(mbs[c]) > 0) { br_mb_block(mbs[c]); lm_mesh[c] = br_mb_finish(mbs[c], pg_v3(0, 0, 0), 0); }
        br_mb_free(mbs[c]);
    }
    if (getenv("BR_LMLOG")) { int n = 0; for (int c = 0; c < SC_N; c++) if (lm_mesh[c]) n += lm_mesh[c]->ni / 3; pg_log("landmarks: %d triangles", n); }
}

/* dev: BR_LMSCAN=s0,s1,v0,v1 prints, for anchors every 100 m of s0..s1 and offsets -250..250, the bearing (+ = left of the heading) and range of the
 * point as seen from viewers every 100 m of v0..v1 (the approach).  Used to place a landmark where the approach looks at it. */
static void landmark_scan(void)
{
    const char *e = getenv("BR_LMSCAN");
    if (!e || !cur) return;
    float s0 = 0, s1 = 0, v0 = 0, v1 = 0;
    if (sscanf(e, "%f,%f,%f,%f", &s0, &s1, &v0, &v1) != 4) return;
    static const float OFF[] = { -250, -150, -90, -50, 50, 90, 150, 250 };
    for (float s = s0; s <= s1; s += 100.0f) {
        BR_TrackPoint t; br_track_at(s, &t);
        PG_V3 H = hdir(&t);
        for (int k = 0; k < 8; k++) {
            float x = t.pos.x + H.x * OFF[k], z = t.pos.z + H.z * OFF[k];
            char line[600]; int n = snprintf(line, sizeof line, "scan s %d off %+d:", (int)s, (int)OFF[k]);
            for (float v = v0; v <= v1; v += 100.0f) {
                BR_TrackPoint a; br_track_at(v, &a);
                float dx = x - a.pos.x, dz = z - a.pos.z, hx = T_reverse ? -a.tan.x : a.tan.x, hz = T_reverse ? -a.tan.z : a.tan.z;
                float ang = (atan2f(dx, dz) - atan2f(hx, hz)) * 57.2958f;
                while (ang > 180.0f) ang -= 360.0f;
                while (ang < -180.0f) ang += 360.0f;
                n += snprintf(line + n, sizeof line - (size_t)n, " v%d:%+.0f/%d", (int)v, (double)ang, (int)sqrtf(dx * dx + dz * dz));
            }
            pg_log("%s", line);
        }
    }
}

int w_kit_backdrop(void)
{
    PG_M4 id = pg_m4_identity();
    PG_Color white = pg_rgb(255, 255, 255);
    int n = 0;
    for (int c = SC_KA0; c <= SC_KD1; c++)
        if (lm_mesh[c]) { pg3d_mesh(lm_mesh[c], lt_tex(c), &id, white, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED); n += lm_mesh[c]->ni / 3; }
    return n;
}

/* ---------------------------------------------------------------- load / free */
void w_kit_free(void)
{
    free(PL); PL = NULL; NPL = 0; cur = NULL; lk_on = 0;
    for (int c = 0; c < SC_N; c++) if (lm_mesh[c]) { pg_mesh_free(lm_mesh[c]); lm_mesh[c] = NULL; }
}

static void kit_load(const WLoc *l);
void w_kit_load(const WLoc *l)
{
    w_kit_free();
    if (!l || !l->built || TD != &l->track) return;
    kit_load(l);
}
void w_kit_load_leg(const WLoc *l, float src_a, float src_b, float route_s0)
{
    w_kit_free();
    if (!l || !l->built) return;
    lk_on = 1; lk_a = src_a; lk_b = src_b; lk_r0 = route_s0;
    pg_log("kit leg: source %.0f..%.0f at route s %.0f", (double)src_a, (double)src_b, (double)route_s0);
    kit_load(l);
}
static void kit_load(const WLoc *l)
{
    PL = malloc(sizeof(KPl) * PL_MAX);
    if (!PL) pg_fatal("out of memory (kit placements)");
    NPL = 0;
    cur = l;
    lamp_style = -1; lamp_h = 9.0f;
    for (int i = 0; i < l->nrules; i++) if (is_lamp(l->rules[i].prop)) { lamp_style = l->rules[i].prop; if (l->rules[i].p0 > 4.0f) lamp_h = l->rules[i].p0; break; }
    gen_rules(l);
    gen_auto(l);
    qsort(PL, (size_t)NPL, sizeof *PL, cmp_pl);
    build_landmarks(l);
    landmark_scan();
    if (!lk_on) kit_audit();
    int counts[KP_ID_END];
    memset(counts, 0, sizeof counts);
    for (int i = 0; i < NPL; i++) counts[PL[i].prop]++;
    if (trk_route_len() > 0.0f && !lk_on) pg_log("kit: route connector at route s %d..%d (RF_CONN rules use 0..%d)", (int)trk_route_len(), (int)br_track_length(), (int)(br_track_length() - trk_route_len()));
    pg_log("kit: %d placements (%d KB), %d rules, %d landmarks", NPL, (int)(sizeof(KPl) * (size_t)NPL / 1024u), l->nrules, l->nlandmarks);
    if (getenv("BR_KITCOST")) {
        for (int p = 1; p < KP_ID_END; p++) {
            if (!kdef(p)) continue;
            pg_log("kitcost %-12s lod0 %4d  lod1 %4d  lod2 %4d  placed %d", kdef(p)->name, w_kit_cost(p, 0), w_kit_cost(p, 1), w_kit_cost(p, 2), counts[p]);
        }
    }
}

/* ---------------------------------------------------------------- emission */
static int lower_bound(float s)
{
    int lo = 0, hi = NPL;
    while (lo < hi) { int m = (lo + hi) >> 1; if (PL[m].s < s) lo = m + 1; else hi = m; }
    return lo;
}

/* the empty-stretch audit (logged at every load): any 150 m of the spine with no prop of 3.5 m radius or more within 25 m of the road edge
 * on either side is reported, merged into stretches.  A deliberate open vista is fine, but it has to be a decision and show up here. */
static void kit_audit(void)
{
    float L = br_track_length();
    int n = 0;
    float r0 = -1.0f, r1 = -1.0f;
    for (float a = 0.0f; a + 150.0f <= L + 0.1f; a += 25.0f) {
        BR_TrackPoint t; br_track_at(a + 75.0f, &t);
        if (t.flags & BR_TF_TUNNEL) continue;
        int near[2] = { 0, 0 };
        for (int i = lower_bound(a); i < NPL && PL[i].s < a + 150.0f; i++) {
            const KPl *p = &PL[i];
            if ((p->flags & KF_LAMP) || kdef(p->prop)->radius < 3.5f) continue;
            if (!(p->flags & KF_ABSD) && p->o > 25.0f) continue;
            near[p->side > 0]++;
        }
        if (near[0] || near[1]) continue;
        if (r0 >= 0.0f && a <= r1) { r1 = a + 150.0f; continue; }
        if (r0 >= 0.0f) { pg_log("kit audit: EMPTY s=%d..%d (%d m)", (int)r0, (int)r1, (int)(r1 - r0)); n++; }
        r0 = a; r1 = a + 150.0f;
    }
    if (r0 >= 0.0f) { pg_log("kit audit: EMPTY s=%d..%d (%d m)", (int)r0, (int)r1, (int)(r1 - r0)); n++; }
    pg_log("kit audit: %d empty stretch(es) of >= 150 m", n);
}

/* fill the context of placement k; returns 0 when it cannot stand */
static int ctx_of(const KPl *p, KCtx *c)
{
    BR_TrackPoint t; br_track_at(p->s, &t);
    PG_V3 H = hdir(&t), F = fdir(&t);
    int side = p->side;
    float wall = side < 0 ? t.wall_l : t.wall_r, lat, y, y2;
    if (p->flags & KF_ABSD) {
        lat = p->o;
        if (p->prop == KP_PARKED) lat = p->o - (float)side * 0.9f;
        y = br_track_height(p->s, lat); y2 = y;
        c->U = pg_v3_scale(H, (float)side);
    } else if (p->flags & RF_DECK) {
        lat = (float)side * (wall - 0.25f); y = br_track_height(p->s, lat); y2 = y;
        c->U = pg_v3_scale(H, (float)side);
    } else {
        lat = (float)side * (wall + 0.35f + p->o);
        y = br_track_ground(p->s, side, p->o);
        y2 = br_track_ground(p->s, side, p->o + 7.0f);
        c->U = pg_v3_scale(H, (float)side);
    }
    c->W = F;
    if (p->flags & RF_FLIP) { c->U = pg_v3_scale(c->U, -1.0f); c->W = pg_v3_scale(c->W, -1.0f); }
    c->o = pg_v3(t.pos.x + H.x * lat, y, t.pos.z + H.z * lat);
    c->ylo = fminf(y, y2);
    c->s = p->s; c->d = lat; c->side = side; c->var = p->var; c->seed = (uint32_t)p->seed * 2246822519u + (uint32_t)(p->s * 10.0f);
    c->p0 = p->p; c->scale = 1.0f;
    c->rd = wall;
    return 1;
}

static int kblocks[SC_N];
void w_kit_segment(BR_MB *mbs[SC_N], int seg, int lod)
{
    if (!PL || !cur) return;
    float s0 = br_track_seg_s0(seg), s1 = s0 + BR_SEG_LEN;
    memset(kblocks, 0, sizeof kblocks);
    int tris0[SC_N];
    for (int i = lower_bound(s0); i < NPL && PL[i].s < s1; i++) {
        const KPl *p = &PL[i];
        const KPropDef *d = kdef(p->prop);
        if (!d || !d->build) continue;
        if (lod == 2 && d->radius < 3.2f) continue;                 /* tiny things are dropped at distance */
        if (lod == 1 && d->radius < 1.8f && p->prop != KP_BUSH) continue;
        KCtx c;
        memset(&c, 0, sizeof c);
        if (!ctx_of(p, &c)) continue;
        for (int k = SC_KA0; k <= SC_KD1; k++) { c.mb[k] = mbs[k]; tris0[k] = br_mb_tris(mbs[k]); }
        c.lod = lod; c.pal = &cur->pal;
        c.base = w_shade(c.s, c.d, 1.0f);
        d->build(&c);
        for (int k = SC_KA0; k <= SC_KD1; k++)
            if (br_mb_tris(mbs[k]) > tris0[k]) {
                if (kblocks[k] < 220) { br_mb_block(mbs[k]); kblocks[k]++; }
            }
    }
}

/* the engine's lamp table decides where the lamps of the spine stand; this gives them the location's style */
int w_kit_lamp(BR_MB *mbs[SC_N], float s, int side, int deck, int lod)
{
    if (!PL || !cur || lamp_style < 0 || deck || !w_kit_active_at(s)) return 0;
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 H = hdir(&t);
    float lat = (float)side * ((side < 0 ? t.wall_l : t.wall_r) + 0.9f);
    KCtx c;
    memset(&c, 0, sizeof c);
    for (int k = SC_KA0; k <= SC_KD1; k++) c.mb[k] = mbs[k];
    c.o = pg_v3(t.pos.x + H.x * lat, br_track_ground(s, side, 0.55f), t.pos.z + H.z * lat);
    c.U = pg_v3_scale(H, (float)side); c.W = fdir(&t);
    c.lod = lod; c.pal = &cur->pal; c.s = s; c.d = lat; c.seed = (uint32_t)(s * 7.0f); c.base = w_shade(s, lat, 1.0f);
    int tris0[SC_N];
    for (int k = SC_KA0; k <= SC_KD1; k++) tris0[k] = br_mb_tris(mbs[k]);
    kit_lamp_style(&c, lamp_style == KP_LAMP_GLOBE ? 2 : lamp_style == KP_LAMP_DOUBLE ? 1 : 0, lamp_h);
    for (int k = SC_KA0; k <= SC_KD1; k++) if (br_mb_tris(mbs[k]) > tris0[k]) br_mb_block(mbs[k]);
    return 1;
}

/* lamps standing on branches and cross streets carry a glow of their own */
int w_kit_lights(int seg, PG_V3 *pos, int max)
{
    if (!PL || !cur) return 0;
    float s0 = br_track_seg_s0(seg), s1 = s0 + BR_SEG_LEN;
    int n = 0;
    for (int i = lower_bound(s0); i < NPL && PL[i].s < s1 && n < max; i++) {
        if (!(PL[i].flags & KF_LAMP)) continue;
        KCtx c;
        memset(&c, 0, sizeof c);
        if (!ctx_of(&PL[i], &c)) continue;
        float h = PL[i].p > 4.0f ? PL[i].p : 9.0f;
        pos[n++] = kp(&c, -2.8f, h + 0.3f, 0);
    }
    return n;
}

/* the placements of one prop within `range` metres of s (animated props: turbine blades, waterfalls) */
int w_kit_near(int prop, float s, float range, PG_V3 *pos, PG_V3 *U, PG_V3 *W, float *p0, int max)
{
    int n = 0;
    if (!PL) return 0;
    for (int i = lower_bound(s - range); i < NPL && PL[i].s < s + range && n < max; i++) {
        if (PL[i].prop != prop) continue;
        KCtx c;
        memset(&c, 0, sizeof c);
        if (!ctx_of(&PL[i], &c)) continue;
        pos[n] = c.o; U[n] = c.U; W[n] = c.W; p0[n] = c.p0; n++;
    }
    return n;
}

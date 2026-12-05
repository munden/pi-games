/* traffic.c - lane traffic in both directions (rewritten by the AI work; see the "AI" section of the README).
 *
 * Reference: both directions on two-way roads, seven size classes, about 4 vehicles passed per 10 s in a city and 1 to 2 on a mountain
 * road.  Density is vehicles PASSED per 10 s (br_traffic_set_density).  Up to BR_TRAFFIC_MAX live vehicles; they use the car array
 * (slots 8..23) but not br_car_step(): they are placed on the road each tick.
 *
 * What a traffic car does:
 *   - lane discipline: it drives on the centre of the nearest lane of its direction, asked per position (any lane count; the lane
 *     description is only read through ai_road_at), with a small wander.  Heavy vehicles use the outermost lane of their direction.
 *   - following: a braking envelope behind whatever is ahead in its lane (traffic, racers, wrecks).  Moving leaders are followed at a
 *     safe gap; a wreck or a stopped vehicle is noticed at 70 m after a reaction delay, with a braking limit, so a wreck that appears
 *     close ahead is hit: the chain reaction is a real pile-up (br_traffic_pileups counts them).
 *   - lane changes: a slower vehicle ahead makes it want the next lane; a signal period of 1 s (br_traffic_signal, indicator) and then a
 *     2.2 s smooth move, only into a lane that is free of racers (220 m) and of other traffic (35 m).  Never in the 10 s after one.
 *   - late reactions: a fast racer closing from behind in its lane gets a brake-light tap and a small swerve (<= 0.55 m) after a
 *     0.5 to 0.9 s delay.  Small enough that it never removes a near miss.
 *   - spawning: only ahead of the front-most live racer, beyond the draw distance, never on a path a racer could not avoid
 *     (the fairness test below), never where br_track_traffic_ok says no.  The first batch is placed 160 m or more ahead of the leader
 *     and away from the start grid.  Retire: far behind the last racer and the player, or far ahead of the first.
 * Cross traffic (junctions) is a boundary only: traffic_cross.c. */
#include "ai_priv.h"

#include <stdlib.h>
#include <string.h>

#define SPAWN_MIN      430.0f     /* m ahead of the front racer: beyond BR_DRAW_DIST (400 m) */
#define SPAWN_MAX      520.0f
#define RETIRE_BEHIND  300.0f     /* behind the LAST racer */
#define RETIRE_AHEAD   750.0f     /* ahead of the FIRST racer (and ahead of the player) */
#define WANDER_AMP     0.28f      /* m */
#define FOLLOW_GAP     12.0f      /* m the traffic keeps to the car ahead in its lane */
#define DEFAULT_DENSITY 3.0f
#define T_SAFE         5.5f       /* fairness: a racer needs at least this long to reach a spawn */
#define LC_SIGNAL      1.0f
#define LC_MOVE        2.2f
#define LC_COOL        10.0f
#define PARK_JAM_T     8.0f       /* s a parked wreck may block a standing player before it is cleared (deadlock breaker) */
#define PARK_MAX       6          /* parked wrecks kept: beyond this the oldest one far ahead goes first */
#define WRECK_HOLD     40.0f      /* a wreck nobody retired */
#define RIVAL_JAM_T    2.0f       /* s a rival racer may queue behind a traffic wreck before the wreck is taken away (the racers are not allowed to deadlock) */

/* ai[] slots of a traffic car */
enum { T_CRUISE, T_LANE_D, T_PHASE, T_FREQ, T_PREV_REL, T_VNOW, T_LC_T, T_LC_FROM, T_LC_TO, T_LC_COOL, T_REACT_T, T_REACT_OFF,
       T_SEEN, T_REACT_DONE, T_N };
/* ai_i[] */
enum { TI_VCLASS, TI_LANE, TI_SIG, TI_CROSS, TI_PARK };      /* TI_CROSS: on a cross street (traffic_cross.c drives it); TI_PARK: parked at the kerb */

static float density = DEFAULT_DENSITY;
static float spawn_acc;
static int   prepop_done, live_n, passed_n;
static float pass_t[64]; static int pass_head;
static float tclock;
static int unfair_n, inview_n, prepop_active, pileups;
static void (*retire_orig)(int);
static uint8_t parked[BR_MAX_CARS];                    /* a wrecked car crash.c has finished with but the player can still see: it stays as an obstacle */
static float jam_t[BR_MAX_CARS];                 /* s a rival has been queueing behind this wreck */
static int   hook_set;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float smooth01(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

/* ---------------------------------------------------------------- audit (dev measurement) */
static int is_racer(const BR_Car *r) { return (r->role == BR_ROLE_PLAYER || r->role == BR_ROLE_RIVAL) && !(r->flags & BR_CF_WRECKED); }

/* would any live racer reach t within T_SAFE (given its own speed and the closing speed) on a path that overlaps its lane?  A spawn on another strand
 * than the racer is judged by progress alone (the racer may take that branch). */
static int spawn_is_fair(float s, float d, float v_t, int dir, float half_len)
{
    const BR_Car *cs = br_cars();
    int ks = br_track_strand(s);
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        const BR_Car *r = &cs[i];
        if (!is_racer(r)) continue;
        int same = br_track_strand(r->s) == ks;
        float rel = same ? br_track_delta(r->s, s) : br_track_pdelta(r->s, s);          /* + = the spawn is ahead of the racer */
        if (rel <= -half_len - 8.0f || rel > 700.0f) continue;
        if (same && fabsf(d - r->d) > 3.4f) continue;
        float vt = v_t * (float)dir;
        float vr = fmaxf(r->speed - vt, 0.0f);
        float need = fmaxf(vr, 20.0f) * T_SAFE + 40.0f;
        if (rel < need) return 0;
    }
    return 1;
}
static void audit_spawn(const BR_Car *t)
{
    const BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        const BR_Car *r = &cs[i];
        if (!is_racer(r)) continue;
        float rel_s, rel_d;
        if (!geo_rel(r, t, &rel_s, &rel_d)) continue;
        if (rel_s <= -t->half_len || rel_s > 400.0f) continue;
        if (fabsf(rel_d) > 3.2f) continue;
        float vt = t->speed * (float)t->dir, vr = fmaxf(r->speed - vt, 0.0f);
        if (rel_s < vr * 1.5f + 20.0f) { unfair_n++; return; }
    }
}
int br_traffic_unfair_count(void) { return unfair_n; }
float br_traffic_unfair(void) { return (float)unfair_n; }
int br_traffic_in_view_events(void) { return inview_n; }
int br_traffic_pileups(void) { return pileups; }
/* a racer is stuck against a parked wreck: remove the parked wrecks within r metres of it (never a stall) */
int br_traffic_free_parked_near(const BR_Car *c, float r)
{
    int n = 0;
    BR_Car *cs = br_cars();
    for (int i = 8; i < BR_MAX_CARS; i++) if (parked[i] && cs[i].role == BR_ROLE_TRAFFIC && fabsf(br_track_pdelta(c->s, cs[i].s)) < r) { parked[i] = 0; cs[i].flags &= ~(uint32_t)BR_CF_WRECKED; br_car_free(i); n++; }
    return n;
}
int br_traffic_signal(int car)
{
    if (car < 0 || car >= BR_MAX_CARS) return 0;
    const BR_Car *c = &br_cars()[car];
    return c->role == BR_ROLE_TRAFFIC && c->ai[T_LC_T] < LC_MOVE * 0.5f && c->ai_i[TI_SIG] != 0 ? c->ai_i[TI_SIG] : 0;
}
/* a traffic car's lane change in progress, for the racers' planners: the d it is heading for and the seconds left */
int br_traffic_intent(const BR_Car *c, float *d_target, float *t_left)
{
    if (c->role != BR_ROLE_TRAFFIC || c->ai_i[TI_SIG] == 0) return 0;
    *d_target = c->ai[T_LC_TO];
    *t_left = fmaxf(LC_MOVE - c->ai[T_LC_T], 0.0f) + (c->ai[T_LC_T] < 0 ? -c->ai[T_LC_T] : 0.0f);
    return 1;
}

void  br_traffic_set_density(float per10s) { density = clampf(per10s, 0.0f, 8.0f); }
float br_traffic_density(void) { return density; }
int   br_traffic_live(void) { return live_n; }
int   br_traffic_passed(void) { return passed_n; }
int   br_traffic_vehicle(const BR_Car *c) { return c->ai_i[TI_VCLASS]; }
int   br_traffic_vclass(int car) { return br_cars()[car].ai_i[TI_VCLASS]; }
float br_traffic_measured(void)
{
    int n = 0;
    for (int i = 0; i < 64; i++) if (pass_t[i] > 0 && tclock - pass_t[i] <= 30.0f) n++;
    float window = fminf(30.0f, tclock);
    return window > 5.0f ? (float)n * 10.0f / window : 0.0f;
}

void br_traffic_clear(void)
{
    BR_Car *cs = br_cars();
    for (int i = 8; i < BR_MAX_CARS; i++) if (cs[i].role == BR_ROLE_TRAFFIC) br_car_free(i);
    memset(parked, 0, sizeof parked); memset(jam_t, 0, sizeof jam_t);
    live_n = 0; spawn_acc = 0; prepop_done = 0; passed_n = 0; memset(pass_t, 0, sizeof pass_t); pass_head = 0; tclock = 0;
}

int br_traffic_init(void)
{
    density = DEFAULT_DENSITY;
    float e = br_dev_traffic();
    if (e >= 0) density = clampf(e, 0.0f, 8.0f);
    hook_set = 0;
    br_traffic_clear();
    return 0;
}
void br_traffic_shutdown(void) { br_traffic_clear(); }
void br_traffic_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

/* crash.c retires a traffic wreck through this hook: count the retirements the player could see (dev audit), then do what it did */
static int in_view(const BR_Car *c)
{
    const BR_Car *P = br_player();
    float rel = br_track_pdelta(P->s, c->s);
    return rel > -12.0f && rel < 380.0f;
}
static void retire_hook(int car)
{
    if (car >= 0 && car < BR_MAX_CARS) {
        BR_Car *c = &br_cars()[car];
        if (c->role == BR_ROLE_TRAFFIC && in_view(c)) {            /* never vanish in front of the player: park the wreck until it is out of view */
            c->flags |= BR_CF_WRECKED; c->speed = 0.0f; parked[car] = 1;
            int n = 0, old = -1; float oldest = -1.0f;
            for (int i = 8; i < BR_MAX_CARS; i++) if (parked[i]) {
                n++;
                BR_Car *o = &br_cars()[i];
                float rel = br_track_pdelta(br_player()->s, o->s);
                if (i != car && rel > 120.0f && o->wreck_t > oldest) { oldest = o->wreck_t; old = i; }   /* the oldest, and a long way off */
            }
            if (n > PARK_MAX && old >= 0) { parked[old] = 0; br_cars()[old].flags &= ~(uint32_t)BR_CF_WRECKED; br_car_free(old); }
            return;
        }
        parked[car] = 0;
    }
    if (retire_orig) retire_orig(car); else br_car_free(car);
}

/* ---------------------------------------------------------------- lanes */
/* a lane this vehicle may use: not a works lane or a tram track, a bus lane only for a bus, and not a lane that ends within 120 m while another lane of
 * the direction is left (merge early) */
static int lane_ok(const AiRoad *r, int i, int vc, int dir)
{
    if (r->kind[i] & (BR_LANE_WORKS | BR_LANE_TRAM)) return 0;
    if ((r->kind[i] & BR_LANE_BUS) && vc != BR_VEH_BUS) return 0;
    if (r->ends[i] < 120.0f) { int others = 0; for (int k = 0; k < r->n; k++) if (k != i && r->dir[k] == dir && r->ends[k] >= 120.0f) others++; if (others) return 0; }
    return 1;
}
static int lane_nearest_ok(const AiRoad *r, float d, int dir, int vc)
{
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < r->n; i++) {
        if (r->dir[i] != dir || !lane_ok(r, i, vc, dir)) continue;
        float x = fabsf(r->d[i] - d);
        if (x < bd) { bd = x; best = i; }
    }
    if (best < 0) best = ai_lane_nearest(r, d, dir);
    return best;
}
/* the lane of c's direction closest to d at s; *outer = the outermost lane of that direction */
static float lane_centre_for(float s, float d, int dir, int want_outer, int vc, float *lane_w)
{
    AiRoad r; ai_road_at(s, &r);
    if (lane_w) *lane_w = r.lane_w;
    if (want_outer) {
        float best = d, bm = -1;
        for (int i = 0; i < r.n; i++) if (r.dir[i] == dir && lane_ok(&r, i, vc, dir) && fabsf(r.d[i]) > bm) { bm = fabsf(r.d[i]); best = r.d[i]; }
        return best;
    }
    int k = lane_nearest_ok(&r, d, dir, vc);
    return k >= 0 ? r.d[k] : d;
}
/* the neighbouring lane of the same direction on the side `side` (+1 = larger d); returns 0 when there is none */
static int lane_neighbour(float s, float d, int dir, int side, int vc, float *out)
{
    AiRoad r; ai_road_at(s, &r);
    int k = lane_nearest_ok(&r, d, dir, vc);
    if (k < 0) return 0;
    float best = 1e9f; int bi = -1;
    for (int i = 0; i < r.n; i++) {
        if (r.dir[i] != dir || i == k || !lane_ok(&r, i, vc, dir)) continue;
        float dd = (r.d[i] - r.d[k]) * (float)side;
        if (dd > 0.5f && dd < best) { best = dd; bi = i; }
    }
    if (bi < 0) return 0;
    *out = r.d[bi];
    return 1;
}

static int pick_class(void)
{
    float tot = 0;
    for (int i = 0; i < BR_VEH_COUNT; i++) tot += br_vehicle_info(i)->weight;
    float x = pg_randf() * tot;
    for (int i = 0; i < BR_VEH_COUNT; i++) { x -= br_vehicle_info(i)->weight; if (x <= 0) return i; }
    return BR_VEH_SMALL;
}

static int lane_clear(float s, float d, float len)
{
    const BR_Car *cs = br_cars();
    int ks = br_track_strand(s);
    for (int i = 0; i < BR_MAX_CARS; i++) {
        const BR_Car *o = &cs[i];
        if (o->role == BR_ROLE_NONE) continue;
        if (br_track_strand(o->s) != ks) continue;
        if (fabsf(o->d - d) > 2.2f) continue;
        if (fabsf(br_track_delta(s, o->s)) < len + o->half_len + 30.0f) return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- spawning */
/* the cars of the traffic: a vehicle placed on the road (moving or parked) */
int traffic_make_car(float s, float d, float v, int dir, int vc_hint, int cross)
{
    int vc = vc_hint >= 0 ? vc_hint : pick_class();
    const BR_VehicleInfo *vi = br_vehicle_info(vc);
    int idx = br_car_alloc(BR_ROLE_TRAFFIC);
    if (idx >= 0 && idx < BR_MAX_CARS) parked[idx] = 0;
    if (idx < 0) return -1;
    BR_Car *c = &br_cars()[idx];
    c->half_len = vi->half_len; c->half_wid = vi->half_wid; c->mass = vi->mass;
    static const int MODEL_OF[BR_VEH_COUNT] = { BR_TRAF_SMALL, BR_TRAF_ESTATE, BR_TRAF_VAN, BR_TRAF_PICKUP, BR_TRAF_COACH, BR_TRAF_BOX, BR_TRAF_ARTIC };
    c->model = MODEL_OF[vc];
    if (vc == BR_VEH_ESTATE && pg_randf() < 0.4f) c->model = BR_TRAF_TAXI;
    c->paint = pg_rand_int(0, 15);
    {   /* the collision box follows the drawn vehicle, so a touch looks like a touch */
        float hl = 0, hw = 0;
        br_cars_dims(c->model, &hl, &hw, NULL);
        if (hl > 0.5f && hw > 0.3f) { c->half_len = hl; c->half_wid = hw; }
    }
    br_car_place(c, s, d, v, dir);
    c->ai_i[TI_VCLASS] = vc; c->ai_i[TI_LANE] = 0; c->ai_i[TI_SIG] = 0; c->ai_i[TI_CROSS] = cross; c->ai_i[TI_PARK] = 0;
    for (int k = 0; k < 16; k++) c->ai[k] = 0;
    c->ai[T_CRUISE] = v; c->ai[T_LANE_D] = d; c->ai[T_PHASE] = pg_randf() * PG_TAU; c->ai[T_FREQ] = pg_rand_range(0.25f, 0.55f);
    c->ai[T_VNOW] = v; c->ai[T_LC_T] = LC_MOVE; c->ai[T_LC_COOL] = pg_rand_range(2.0f, 8.0f);
    c->ai[T_PREV_REL] = br_track_pdelta(br_player()->s, s);
    return idx;
}

/* a branch that is open to traffic whose window on the spine contains spine s: the matching extended s on the branch (or s itself) */
static float maybe_branch(float s, float *prob_out)
{
    *prob_out = 0;
    for (int i = 0; i < br_track_branch_count(); i++) {
        BR_Branch b;
        if (!br_track_branch(i, &b) || !b.open_traffic || b.closed_race) continue;
        if (s > b.s_from + 20.0f && s < b.s_to - 20.0f && b.len > 60.0f) {
            *prob_out = 0.45f;
            return b.s_enter + (s - b.s_from) * (b.s_exit - b.s_enter) / (b.s_to - b.s_from);
        }
    }
    return s;
}

/* a parked vehicle in the parking lane (the profile's parking: br_track_parking is the one shared query; the world draws its static props there too) */
static int spawn_parked(float s)
{
    int side = pg_randf() < 0.5f ? 1 : -1;
    float pd, pw;
    if (!br_track_parking(s, side, &pd, &pw)) { side = -side; if (!br_track_parking(s, side, &pd, &pw)) return -1; }
    int vc = pg_randf() < 0.7f ? BR_VEH_SMALL : pg_randf() < 0.6f ? BR_VEH_ESTATE : BR_VEH_VAN;
    if (!lane_clear(s, pd, br_vehicle_info(vc)->half_len)) return -1;
    if (!spawn_is_fair(s, pd, 0.0f, 1, br_vehicle_info(vc)->half_len)) return -1;
    int idx = traffic_make_car(s, pd, 0.0f, 1, vc, 0);
    if (idx < 0) return -1;
    BR_Car *c = &br_cars()[idx];
    c->ai_i[TI_PARK] = 1; c->speed = 0.0f; c->ai[T_VNOW] = 0.0f; c->ai[T_CRUISE] = 0.0f;
    return idx;
}

/* s_ref = the race coordinate the offset is measured from (the front-most racer for live spawns, the player for the first batch) */
static int spawn_one(float s_ref, float s_ahead)
{
    int vc = pick_class();
    const BR_VehicleInfo *vi = br_vehicle_info(vc);
    float s0 = s_ref + s_ahead;
    if (br_track_is_open() && s0 > br_track_finish_s() - 80.0f) return -1;           /* nothing spawns near or past the finish line of a link route */
    float s = br_track_norm(s0);
    if (!br_track_traffic_ok(s)) return -1;                         /* no spawns on jump landings, in underpasses or tunnel mouths */
    if (pg_randf() < 0.22f) { int pi = spawn_parked(s); if (pi >= 0) return pi; }
    float bp; float sb = maybe_branch(s, &bp);
    if (sb != s && pg_randf() < bp) s = sb;                         /* a branch open to traffic gets its share */
    AiRoad road; ai_road_at(s, &road);
    int dir = (road.n_onc > 0 && pg_randf() < 0.5f) ? -1 : 1;
    if (road.n_with == 0) dir = -1;
    int heavy = vc >= BR_VEH_BUS;
    int outer = pg_randf() < (heavy ? 0.9f : 0.45f);
    /* pick a lane of that direction: the outermost or a random other one */
    int idx_l[AI_MAX_LANES], nl = 0, outer_i = -1; float bm = -1;
    for (int i = 0; i < road.n; i++) if (road.dir[i] == dir && lane_ok(&road, i, vc, dir)) { idx_l[nl++] = i; if (fabsf(road.d[i]) > bm) { bm = fabsf(road.d[i]); outer_i = i; } }
    if (!nl) return -1;
    int lane = outer ? outer_i : idx_l[pg_rand_int(0, nl - 1)];
    float d = road.d[lane];
    if (!lane_clear(s, d, vi->half_len)) {
        if (nl < 2) return -1;
        lane = idx_l[(pg_rand_int(0, nl - 1) + 1) % nl];
        d = road.d[lane];
        if (!lane_clear(s, d, vi->half_len)) return -1;
    }
    float v = pg_rand_range(vi->v_min, vi->v_max);
    if (!prepop_active && !spawn_is_fair(s, d, v, dir, vi->half_len)) return -1;
    if (prepop_active) {                                            /* the first batch: not within 160 m of any racer, and not in the grid lanes */
        const BR_Car *cs = br_cars();
        for (int i = 0; i < BR_MAX_RACERS; i++) {
            if (!is_racer(&cs[i])) continue;
            float rel = br_track_pdelta(cs[i].s, s);
            if (rel > -80.0f && rel < 160.0f) return -1;
        }
    }
    int idx = traffic_make_car(s, d, v, dir, vc, 0);
    if (idx < 0) return -1;
    BR_Car *c = &br_cars()[idx];
    c->ai_i[TI_LANE] = lane;
    if (!prepop_active) audit_spawn(c);
    return idx;
}

/* ---------------------------------------------------------------- one tick */
static void note_pass(void)
{
    passed_n++;
    pass_t[pass_head] = tclock; pass_head = (pass_head + 1) & 63;
}

/* what is ahead of c in its lane: nearest gap, that thing's speed along c's direction, whether it is a wreck / stopped */
typedef struct { float gap, vo; int still; } Lead;
static Lead find_lead(const BR_Car *c, int self, float d_for)
{
    const BR_Car *cs = br_cars();
    Lead L = { 1e9f, 0, 0 };
    for (int j = 0; j < BR_MAX_CARS; j++) {
        const BR_Car *o = &cs[j];
        if (j == self || o->role == BR_ROLE_NONE) continue;
        int wreck = (o->flags & BR_CF_WRECKED) != 0;
        if (!wreck && o->dir != c->dir) continue;
        if (o->ai_i[TI_CROSS] && o->role == BR_ROLE_TRAFFIC) continue;          /* cross traffic is not in my lane (the racers deal with it) */
        float rs, rd;
        if (!geo_rel(c, o, &rs, &rd)) continue;                                 /* another level */
        if (fabsf(rd + c->d - d_for) > 0.5f * (c->half_wid + o->half_wid) + 1.6f) continue;
        float ahead = rs * (float)c->dir;
        if (ahead <= 0) continue;
        float gap = ahead - o->half_len - c->half_len;
        if (gap < L.gap) {
            L.gap = gap;
            L.still = wreck || fabsf(o->speed) < 2.5f;
            L.vo = L.still ? 0.0f : fmaxf(o->speed * (float)o->dir * (float)c->dir, 0.0f);
            if (o->dir == c->dir && !wreck) L.vo = fmaxf(o->speed, 0.0f);
        }
    }
    return L;
}

static int lane_free_for_change(const BR_Car *c, int self, float d_to)
{
    const BR_Car *cs = br_cars();
    for (int j = 0; j < BR_MAX_CARS; j++) {
        const BR_Car *o = &cs[j];
        if (j == self || o->role == BR_ROLE_NONE) continue;
        float rs, rd;
        if (!geo_rel(c, o, &rs, &rd)) continue;
        float od = c->d + rd;
        if (fabsf(od - d_to) > 2.4f && !(o->role != BR_ROLE_TRAFFIC && fabsf(od - d_to) < 3.0f)) continue;
        float rel = rs * (float)c->dir;                              /* + = ahead of me */
        if (o->role == BR_ROLE_TRAFFIC) { if (rel > -35.0f - o->half_len && rel < 35.0f + o->half_len) return 0; }
        else if (rel > -220.0f && rel < 60.0f) return 0;            /* a racer (or a wreck) near the lane */
    }
    return 1;
}

static void wreck_chain(int i, BR_Car *c, const BR_Car *cs)
{
    /* a moving traffic car that overlaps a wreck wrecks too (the chain reaction) */
    for (int j = 0; j < BR_MAX_CARS; j++) {
        const BR_Car *o = &cs[j];
        if (j == i || !(o->flags & BR_CF_WRECKED) || o->role == BR_ROLE_NONE) continue;
        float rs, rd;
        if (!geo_rel(c, o, &rs, &rd)) continue;
        if (fabsf(rs) > c->half_len + o->half_len + 1.0f) continue;
        if (fabsf(rd) > c->half_wid + o->half_wid + 0.3f) continue;
        if (fabsf(c->speed) < 5.0f) continue;
        pileups++;
        br_crash_begin(i, BR_WRECK_HIT_WRECK, -1);
        return;
    }
}

static Uint64 prof_ticks; static long prof_n;
double traffic_prof_us(void) { return prof_n ? (double)prof_ticks * 1.0e6 / (double)SDL_GetPerformanceFrequency() / (double)prof_n : 0.0; }

void br_traffic_update(void)
{
    const BR_Game *g = br_game();
    if (g->mode != BR_MODE_DRIVE) return;
    Uint64 prof0 = SDL_GetPerformanceCounter();
    float dt = br_dt();
    BR_Car *cs = br_cars();
    BR_Car *P = br_player();
    tclock += dt;
    if (!hook_set) {
        BR_CrashHooks *h = br_crash_hooks();
        if (h && h->retire_car != retire_hook) { retire_orig = h->retire_car; h->retire_car = retire_hook; }
        hook_set = 1;
    }

    /* the racers' extremes along the road, measured from the player's position (a signed distance) */
    float rf = 0, rb = 0;
    const float pp = br_track_progress(P->s);                          /* the player's race coordinate: spawns are placed by progress, whatever strand it is on */
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        if (cs[i].role != BR_ROLE_PLAYER && cs[i].role != BR_ROLE_RIVAL) continue;
        float rel = br_track_pdelta(P->s, cs[i].s);
        if (rel > rf) rf = rel;
        if (rel < rb) rb = rel;
    }

    /* spawning */
    if (density > 0.001f) {
        if (!prepop_done) {
            prepop_done = 1; prepop_active = 1;
            int n = (int)(density * 2.2f + 0.5f);
            for (int k = 0; k < n * 2 && live_n < BR_TRAFFIC_MAX && k < 40; k++) {
                if (spawn_one(pp, pg_rand_range(160.0f, SPAWN_MAX)) >= 0) live_n++;
                if (live_n >= n) break;
            }
            prepop_active = 0;
        }
        spawn_acc += density / 10.0f * dt;
        if (spawn_acc >= 1.0f && live_n < BR_TRAFFIC_MAX) {
            if (spawn_one(pp, rf + pg_rand_range(SPAWN_MIN, SPAWN_MAX)) >= 0) spawn_acc -= 1.0f;
            else if (spawn_acc > 3.0f) spawn_acc = 3.0f;
        }
        if (spawn_acc > 3.0f) spawn_acc = 3.0f;
    }

    /* movement */
    live_n = 0;
    for (int i = 8; i < BR_MAX_CARS; i++) {
        BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_TRAFFIC) continue;
        float rel = br_track_pdelta(P->s, c->s);
        if (c->ai[T_PREV_REL] > 0 && rel <= 0) note_pass();
        c->ai[T_PREV_REL] = rel;
        if (c->flags & BR_CF_WRECKED) {                             /* crash.c owns a wrecked car's body */
            live_n++;
            c->wreck_t += dt;
            if (c->ai_i[7] == BR_DEV_DUMMY) continue;
            {   /* a rival queueing right behind this wreck, crawling: after RIVAL_JAM_T the wreck leaves (out of the player's close view; after 2.5x that, wherever it is) */
                int blocked = 0;
                for (int j = 1; j < BR_MAX_RACERS && !blocked; j++) {
                    const BR_Car *r = &cs[j];
                    if (r->role != BR_ROLE_RIVAL || (r->flags & (BR_CF_WRECKED | BR_CF_GHOST)) || fabsf(r->speed) > 7.0f) continue;
                    float ahead = br_track_pdelta(r->s, c->s);
                    if (ahead > -2.0f && ahead < 30.0f && fabsf(r->d - c->d) < 5.0f) blocked = 1;
                }
                if (blocked) jam_t[i] += dt; else jam_t[i] = 0.0f;
                if (jam_t[i] > RIVAL_JAM_T && (jam_t[i] > 2.5f * RIVAL_JAM_T || br_track_pdelta(P->s, c->s) > 60.0f || br_track_pdelta(P->s, c->s) < -12.0f)) { parked[i] = 0; jam_t[i] = 0.0f; br_car_free(i); continue; }
            }
            if (parked[i]) {
                c->speed = 0.0f;
                /* leaves when out of view; a dead-end breaker: a jam the player has been stuck in front of for a long time is cleared */
                int stuck_jam = c->wreck_t > PARK_JAM_T && fabsf(P->speed) < 5.0f;
                if (!in_view(c) || stuck_jam) { parked[i] = 0; br_car_free(i); }
                continue;
            }
            if (c->wreck_t > WRECK_HOLD && !in_view(c)) br_car_free(i);
            continue;
        }
        if (rel < rb - RETIRE_BEHIND && rel < -RETIRE_BEHIND) { br_car_free(i); continue; }
        if (rel > rf + RETIRE_AHEAD && rel > RETIRE_AHEAD) { br_car_free(i); continue; }
        live_n++;
        if (c->ai_i[7] == BR_DEV_DUMMY) continue;                   /* crash_dev drives it itself */
        if (c->ai_i[TI_PARK]) continue;                             /* parked at the kerb: an obstacle, it does not move */
        if (c->ai_i[TI_CROSS]) { traffic_cross_step(c, dt); continue; }
        if (br_track_is_open() && br_track_strand(c->s) == 0 && (c->s > br_track_length() - 6.0f || c->s < 6.0f)) { br_car_free(i); continue; }   /* the end of a link route */

        BR_TrackPoint tp;
        br_track_at(c->s, &tp);
        const int heavy = c->ai_i[TI_VCLASS] >= BR_VEH_BUS;

        /* ---- lane (target d) */
        float lane_w = BR_LANE_W;
        c->ai[T_LC_COOL] -= dt;
        if (c->ai_i[TI_SIG] == 0) {
            /* keep to the nearest lane centre of my direction (it can move as the lane count changes), a heavy vehicle to the outer lane */
            float tgt = lane_centre_for(c->s, c->ai[T_LANE_D], c->dir, heavy && c->ai[T_LC_COOL] < 0, c->ai_i[TI_VCLASS], &lane_w);
            float dl = tgt - c->ai[T_LANE_D];
            c->ai[T_LANE_D] += clampf(dl, -1.2f * dt, 1.2f * dt);
        }

        /* ---- what is ahead */
        Lead L = find_lead(c, i, c->d);
        float vt = c->ai[T_CRUISE];
        if (L.gap < 150.0f) {
            if (L.still) {
                if (L.gap < 70.0f) {                                /* noticed late: a reaction delay, then a limited brake */
                    c->ai[T_SEEN] += dt;
                    float delay = 0.6f + 0.8f * (float)((i * 7) % 5) / 4.0f;
                    if (c->ai[T_SEEN] > delay) vt = fminf(vt, sqrtf(2.0f * 9.0f * fmaxf(L.gap - 5.0f, 0.0f)));
                } else c->ai[T_SEEN] = 0;
            } else {
                c->ai[T_SEEN] = 0;
                float lim = L.vo + sqrtf(fmaxf(0.0f, 2.0f * 6.0f * fmaxf(L.gap - FOLLOW_GAP, 0.0f)) + 0.0f) * 0.35f;
                if (L.gap < FOLLOW_GAP + 8.0f) lim = L.vo * 0.97f;
                vt = fminf(vt, lim);
            }
        } else c->ai[T_SEEN] = 0;

        /* ---- lane change: a slower vehicle ahead, not just after another change, never heavy into the fast lane */
        if (c->ai_i[TI_SIG] == 0 && c->ai[T_LC_COOL] < 0 && L.gap < 55.0f && !L.still && L.vo < c->ai[T_CRUISE] - 3.0f && !heavy
            && c->ai_i[7] != BR_DEV_DUMMY) {
            int side = (c->d >= 0) == (c->dir > 0) ? -1 : 1;        /* prefer the lane toward the centre line */
            float to = 0;
            int ok = lane_neighbour(c->s, c->d, c->dir, side, c->ai_i[TI_VCLASS], &to);
            if (!ok) { side = -side; ok = lane_neighbour(c->s, c->d, c->dir, side, c->ai_i[TI_VCLASS], &to); }
            if (ok && lane_free_for_change(c, i, to)) {
                c->ai_i[TI_SIG] = side; c->ai[T_LC_T] = -LC_SIGNAL; c->ai[T_LC_FROM] = c->ai[T_LANE_D]; c->ai[T_LC_TO] = to;
            } else c->ai[T_LC_COOL] = 1.5f;
        }
        if (c->ai_i[TI_SIG] != 0) {
            if (c->ai[T_LC_T] < 0 && !lane_free_for_change(c, i, c->ai[T_LC_TO]) && c->ai[T_LC_T] > -0.4f) {   /* the gap closed: back out */
                c->ai_i[TI_SIG] = 0; c->ai[T_LC_T] = LC_MOVE; c->ai[T_LC_COOL] = 4.0f;
            } else {
                c->ai[T_LC_T] += dt;
                if (c->ai[T_LC_T] >= 0) c->ai[T_LANE_D] = c->ai[T_LC_FROM] + (c->ai[T_LC_TO] - c->ai[T_LC_FROM]) * smooth01(c->ai[T_LC_T] / LC_MOVE);
                if (c->ai[T_LC_T] >= LC_MOVE) { c->ai_i[TI_SIG] = 0; c->ai[T_LANE_D] = c->ai[T_LC_TO]; c->ai[T_LC_COOL] = LC_COOL; }
            }
        }

        /* ---- late reaction to a fast racer coming up behind in my lane */
        {
            float *rt = &c->ai[T_REACT_T];
            if (*rt > 0) { *rt -= dt; if (*rt <= 0) { c->ai[T_REACT_DONE] = 1.4f; c->flags |= BR_CF_BRAKING; } }
            else if (c->ai[T_REACT_DONE] > 0) {
                c->ai[T_REACT_DONE] -= dt;
                if (c->ai[T_REACT_DONE] <= 0) c->ai[T_REACT_OFF] = 0;
            } else {
                for (int j = 0; j < BR_MAX_RACERS; j++) {
                    const BR_Car *r = &cs[j];
                    if (!is_racer(r) || br_track_strand(r->s) != br_track_strand(c->s) || fabsf(r->d - c->d) > 2.2f) continue;
                    float rs_, rd_;
                    if (!geo_rel(c, r, &rs_, &rd_)) continue;
                    float behind = -rs_ * (float)c->dir;
                    float clos = r->speed * (float)r->dir - c->speed * (float)c->dir;
                    clos = (r->speed - c->speed * (float)c->dir * (float)r->dir);
                    if (c->dir > 0 && behind > 5.0f && behind < 70.0f && clos > 15.0f) {
                        *rt = pg_rand_range(0.5f, 0.9f);
                        c->ai[T_REACT_OFF] = (c->d >= r->d ? 1.0f : -1.0f) * 0.55f;
                        break;
                    }
                }
            }
        }
        float react = 0;
        if (c->ai[T_REACT_DONE] > 0) react = c->ai[T_REACT_OFF] * smooth01(fminf(1.4f - c->ai[T_REACT_DONE], 0.5f) / 0.5f) * smooth01(c->ai[T_REACT_DONE] / 0.5f);

        /* ---- speed */
        float v = c->ai[T_VNOW];
        float dv = clampf(vt - v, -9.0f * dt, 3.0f * dt);
        v += dv; c->ai[T_VNOW] = v;

        c->ai[T_PHASE] += c->ai[T_FREQ] * dt * PG_TAU * 0.35f;
        float d_prev = c->d;
        float d_t = c->ai[T_LANE_D] + WANDER_AMP * sinf(c->ai[T_PHASE]) + react;
        float den = clampf(1.0f - c->d * tp.curv, 0.5f, 1.5f);               /* the lane's path is longer outside a bend */
        float ds = (float)c->dir * v * dt / den;
        float s_new = geo_advance(c->s, ds);
        c->s_total += ds * (float)c->dir;
        if (br_track_strand(s_new) != br_track_strand(c->s)) {      /* a branch merges (or a fork begins): re-find the lateral position in the new strand's frame */
            float dn; float sn = br_track_nearest(c->pos.x, c->pos.z, s_new, &dn);
            if (br_track_strand(sn) == br_track_strand(s_new)) { s_new = sn; d_t = dn; c->ai[T_LANE_D] = dn; d_prev = dn; }
        }
        c->s = s_new; c->d = d_t;
        br_track_at(s_new, &tp);
        c->pos = br_track_world(s_new, d_t);
        float dd_dt = (d_t - d_prev) / dt;
        float yaw = tp.yaw + (c->dir < 0 ? PG_PI : 0.0f) + (float)c->dir * atan2f(dd_dt, fmaxf(v, 5.0f));
        c->heading = yaw; c->yaw = yaw; c->speed = v; c->slip = 0; c->yaw_rate = 0;
        c->pitch = atanf(tp.slope * (float)c->dir); c->roll = -tp.bank * 0.9f * (float)c->dir;
        c->wheel_rot += v / 0.34f * dt;
        if (!(c->ai[T_REACT_DONE] > 0)) c->flags &= ~(uint32_t)(BR_CF_BRAKING);
        if (dv < -2.0f * dt) c->flags |= BR_CF_BRAKING;

        wreck_chain(i, c, cs);
    }

    /* cross traffic at junctions (traffic_cross.c) */
    traffic_cross_clock(tclock);
    (void)traffic_cross_spawn(P->s);

    prof_ticks += SDL_GetPerformanceCounter() - prof0; prof_n++;

    /* contacts, risks, race bookkeeping: once per tick, after everything has moved */
    br_drive_tick(dt);
    traffic_cross_account_events();
    br_auto_account_events();
}

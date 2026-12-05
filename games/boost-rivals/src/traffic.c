/* traffic.c - lane traffic in both directions.
 *
 * Reference section 6.2: both directions on two-way roads, seven size classes, "drives straight at steady speed", about 4
 * vehicles passed per 10 s in a city and 1 to 2 on a mountain road.  Density is defined as vehicles PASSED per 10 s (2 rural,
 * 4 city; default 3 when the track says nothing) and set with br_traffic_set_density().
 *
 * Up to 12 live vehicles; they are spawned 430 to 520 m ahead of the player (beyond the fog) and retired 250 m behind or 700 m
 * ahead.  Each keeps its lane at its own cruising speed with a small sine wander, slows down for anything ahead in its lane
 * (so they never pile into each other, and never run into a slow player), and never changes lanes (the plan's "no lane
 * changes into the player unfairly" is met by not having any: reference traffic never dodges).  A hit on traffic is judged in
 * drive_contact.c; near misses, horns and light flashes in drive_risk.c.  Traffic cars use the car array (slots 8..19) but not
 * br_car_step(): they are placed on the road each tick. */
#include "br.h"
#include "drive_priv.h"

#include <stdlib.h>
#include <string.h>

#define SPAWN_MIN      430.0f     /* m ahead of the player: beyond BR_DRAW_DIST (400 m) */
#define SPAWN_MAX      520.0f
#define RETIRE_BEHIND  250.0f
#define RETIRE_AHEAD   700.0f
#define WANDER_AMP     0.30f      /* m */
#define LANE_CLEAR     28.0f      /* m of free lane (plus both half-lengths) needed to spawn */
#define FOLLOW_GAP     14.0f      /* m the traffic keeps to the car ahead in its lane */
#define DEFAULT_DENSITY 3.0f

/* ai[] slots of a traffic car (ai.c leaves traffic cars alone) */
enum { T_CRUISE, T_LANE_D, T_PHASE, T_FREQ, T_PREV_REL, T_VNOW, T_N };
/* ai_i[] */
enum { TI_VCLASS, TI_LANE };

static float density = DEFAULT_DENSITY;
static float spawn_acc;
static int   prepop_done, live_n, passed_n;
static float pass_t[64]; static int pass_head;
static float tclock;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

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
    live_n = 0; spawn_acc = 0; prepop_done = 0; passed_n = 0; memset(pass_t, 0, sizeof pass_t); pass_head = 0; tclock = 0;
}

int br_traffic_init(void)
{
    density = DEFAULT_DENSITY;
    float e = br_dev_traffic();
    if (e >= 0) density = clampf(e, 0.0f, 8.0f);
    br_traffic_clear();
    return 0;
}
void br_traffic_shutdown(void) { br_traffic_clear(); }
void br_traffic_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

/* ---------------------------------------------------------------- spawning */
static int pick_class(void)
{
    float tot = 0;
    for (int i = 0; i < BR_VEH_COUNT; i++) tot += br_vehicle_info(i)->weight;
    float x = pg_randf() * tot;
    for (int i = 0; i < BR_VEH_COUNT; i++) { x -= br_vehicle_info(i)->weight; if (x <= 0) return i; }
    return BR_VEH_SMALL;
}

static int lane_clear(float s, int lane, float len)
{
    const BR_Car *cs = br_cars();
    float d = br_lane_centre(lane);
    for (int i = 0; i < BR_MAX_CARS; i++) {
        const BR_Car *o = &cs[i];
        if (o->role == BR_ROLE_NONE) continue;
        if (fabsf(o->d - d) > 2.2f) continue;
        if (fabsf(br_track_delta(s, o->s)) < len + o->half_len + LANE_CLEAR) return 0;
    }
    return 1;
}

static int spawn_one(float s_ahead)
{
    const BR_Car *P = br_player();
    int vc = pick_class();
    const BR_VehicleInfo *vi = br_vehicle_info(vc);
    int dir = pg_randf() < 0.5f ? 1 : -1;
    int heavy = vc >= BR_VEH_BUS;
    int outer = pg_randf() < (heavy ? 0.85f : 0.45f);
    int lane = dir > 0 ? (outer ? 0 : 1) : (outer ? 3 : 2);
    float s = br_track_wrap(P->s + s_ahead);
    if (!br_track_traffic_ok(s)) return -1;                         /* no spawns on jump landings, in underpasses or tunnel mouths */
    if (!lane_clear(s, lane, vi->half_len)) {                       /* try the other lane of the same direction */
        lane = dir > 0 ? 1 - lane : 5 - lane;
        if (!lane_clear(s, lane, vi->half_len)) return -1;
    }
    int idx = br_car_alloc(BR_ROLE_TRAFFIC);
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
    float v = pg_rand_range(vi->v_min, vi->v_max);
    float d = br_lane_centre(lane);
    br_car_place(c, s, d, v, dir);
    c->ai_i[TI_VCLASS] = vc; c->ai_i[TI_LANE] = lane;
    c->ai[T_CRUISE] = v; c->ai[T_LANE_D] = d; c->ai[T_PHASE] = pg_randf() * PG_TAU; c->ai[T_FREQ] = pg_rand_range(0.25f, 0.55f);
    c->ai[T_VNOW] = v;
    c->ai[T_PREV_REL] = br_track_delta(P->s, s);
    return idx;
}

/* ---------------------------------------------------------------- one tick */
static void note_pass(void)
{
    passed_n++;
    pass_t[pass_head] = tclock; pass_head = (pass_head + 1) & 63;
}

void br_traffic_update(void)
{
    const BR_Game *g = br_game();
    if (g->mode != BR_MODE_DRIVE) return;
    float dt = br_dt();
    BR_Car *cs = br_cars();
    BR_Car *P = br_player();
    tclock += dt;

    /* spawning */
    if (density > 0.001f) {
        if (!prepop_done) {
            prepop_done = 1;
            int n = (int)(density * 2.2f + 0.5f);
            for (int k = 0; k < n && live_n < BR_TRAFFIC_MAX; k++) spawn_one(pg_rand_range(90.0f, SPAWN_MAX));
        }
        spawn_acc += density / 10.0f * dt;
        if (spawn_acc >= 1.0f && live_n < BR_TRAFFIC_MAX) {
            if (spawn_one(pg_rand_range(SPAWN_MIN, SPAWN_MAX)) >= 0) spawn_acc -= 1.0f;
            else if (spawn_acc > 3.0f) spawn_acc = 3.0f;                       /* blocked: try again next tick, but do not store a burst */
        }
        if (spawn_acc > 3.0f) spawn_acc = 3.0f;
    }

    /* movement */
    live_n = 0;
    for (int i = 8; i < BR_MAX_CARS; i++) {
        BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_TRAFFIC) continue;
        float rel = br_track_delta(P->s, c->s);
        if (rel < -RETIRE_BEHIND || rel > RETIRE_AHEAD) { br_car_free(i); continue; }
        if (c->ai[T_PREV_REL] > 0 && rel <= 0) note_pass();
        c->ai[T_PREV_REL] = rel;
        live_n++;
        if (c->ai_i[7] == BR_DEV_DUMMY) continue;                   /* crash_dev drives it itself */
        if (c->flags & BR_CF_WRECKED) {                             /* crash.c owns a wrecked car's body: no lane following, no road pose */
            c->wreck_t += dt;
            if (c->wreck_t > 12.0f) br_car_free(i);                 /* a wreck nobody is animating any more */
            continue;
        }

        /* keep clear of whatever is ahead in my lane (traffic, racers, wrecks) */
        float vt = c->ai[T_CRUISE];
        for (int j = 0; j < BR_MAX_CARS; j++) {
            const BR_Car *o = &cs[j];
            if (j == i || o->role == BR_ROLE_NONE || o->dir != c->dir) continue;
            if (fabsf(o->d - c->d) > 2.0f) continue;
            float ahead = br_track_delta(c->s, o->s) * (float)c->dir;       /* distance in my direction of travel */
            float gap = ahead - o->half_len - c->half_len;
            if (ahead > 0 && gap < 60.0f) {
                float vo = o->speed < 0 ? 0 : o->speed;
                float lim = vo + (gap - FOLLOW_GAP) * 0.7f;
                if (lim < vt) vt = lim < 0 ? 0 : lim;
            }
        }
        float v = c->ai[T_VNOW];
        float dv = clampf(vt - v, -8.0f * dt, 3.0f * dt);
        v += dv; c->ai[T_VNOW] = v;

        BR_TrackPoint tp;
        br_track_at(c->s, &tp);
        c->ai[T_PHASE] += c->ai[T_FREQ] * dt * PG_TAU * 0.35f;
        float d_prev = c->d;
        float d_t = c->ai[T_LANE_D] + WANDER_AMP * sinf(c->ai[T_PHASE]);
        float den = clampf(1.0f - c->d * tp.curv, 0.5f, 1.5f);               /* the lane's path is longer outside a bend */
        float ds = (float)c->dir * v * dt / den;
        float s_new = br_track_wrap(c->s + ds);
        c->s_total += ds * (float)c->dir;
        c->s = s_new; c->d = d_t;
        br_track_at(s_new, &tp);
        c->pos = br_track_world(s_new, d_t);
        float dd_dt = (d_t - d_prev) / dt;
        float yaw = tp.yaw + (c->dir < 0 ? PG_PI : 0.0f) + (float)c->dir * atan2f(dd_dt, fmaxf(v, 5.0f));
        c->heading = yaw; c->yaw = yaw; c->speed = v; c->slip = 0; c->yaw_rate = 0;
        c->pitch = atanf(tp.slope * (float)c->dir); c->roll = -tp.bank * 0.9f * (float)c->dir;
        c->wheel_rot += v / 0.34f * dt;
        c->flags &= ~(uint32_t)(BR_CF_BRAKING);
        if (dv < -2.0f * dt) c->flags |= BR_CF_BRAKING;
    }

    /* contacts, risks, race bookkeeping: once per tick, after everything has moved */
    br_drive_tick(dt);
    br_auto_account_events();
}

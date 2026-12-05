/* car.c - the vehicle model (arcade, not pg_phys), the car array, the event queue, the boost meter and the player's input.
 *
 * The model works in the plan with a vertical state:  position (x, z) integrates the velocity (speed along `heading`);
 * the body points at yaw = heading + slip.  Grip mode: the travel direction turns at yaw rate = steer * w_cap(speed) where
 * w_cap = min(steer_low, grip / speed) (so the lateral acceleration never exceeds `grip`), and the body leads the motion by a
 * small slip angle.  Drift mode (a brake tap or the handbrake while steering at speed): the slip angle is regulated to a
 * target that grows with steering into the turn and falls with counter-steer; the path still bends (at 55%..105% of lock)
 * and only a little speed is scrubbed.  Barriers are tested with the body's lateral extent against the wall distance.
 * Heights: the car follows the road surface until the road falls away faster than gravity allows, then flies.
 */
#include "br.h"

#include <string.h>

/* ---------------------------------------------------------------- shared tuning */
static const BR_Handling HD_DEFAULT = {
    .top_speed = 80.7f, .accel = 5.6f, .brake = 24.0f, .grip = 24.0f, .drift_grip = 1.14f, .steer_low = 1.9f,
    .boost_speed = BR_BOOST_SPEED, .boost_accel = 1.7f };
const BR_Handling *br_handling(int car_class) { (void)car_class; return &HD_DEFAULT; }

#define DRIFT_MIN_SPEED   24.0f       /* m/s to start a drift (86 km/h) */
#define DRIFT_REWARD      0.060f      /* bars per second of drifting */
#define AIR_REWARD        0.100f      /* bars per second of air time */
#define ONCOMING_REWARD   0.040f      /* bars per second in the oncoming half */
#define ONCOMING_MIN      27.8f       /* m/s (100 km/h) */

/* sim[] slots (private to this file) */
enum { SM_STEER, SM_BRAKE_PREV, SM_TAP_T, SM_EXIT_T, SM_WALL_PREV, SM_ONC_T, SM_BOOST_PREV, SM_HB_PREV, SM_PITCH_AV, SM_ONC_TOT, SM_LOW_THR_T, SM_N };

/* ---------------------------------------------------------------- events */
#define EVQ 128
static BR_Event evq[EVQ];
static int nev;
void br_event(int kind, int a, int b, float value)
{
    if (nev >= EVQ) return;
    evq[nev].kind = kind; evq[nev].a = a; evq[nev].b = b; evq[nev].value = value; nev++;
}
int br_event_count(void) { return nev; }
const BR_Event *br_events(void) { return evq; }
void br_events_clear(void) { nev = 0; }

/* ---------------------------------------------------------------- the car array */
static BR_Car cars[BR_MAX_CARS];
BR_Car *br_cars(void) { return cars; }
BR_Car *br_player(void) { return &cars[BR_PLAYER]; }

int br_car_alloc(int role)
{
    int lo = 0, hi = 0;
    switch (role) {
        case BR_ROLE_PLAYER: lo = 0; hi = 0; break;
        case BR_ROLE_RIVAL: lo = 1; hi = 7; break;
        case BR_ROLE_TRAFFIC: lo = 8; hi = BR_MAX_CARS - 1; break;
        default: return -1;
    }
    for (int i = lo; i <= hi; i++)
        if (cars[i].role == BR_ROLE_NONE) {
            memset(&cars[i], 0, sizeof cars[i]);
            cars[i].role = role; cars[i].index = i; cars[i].hd = &HD_DEFAULT;
            cars[i].half_len = 2.2f; cars[i].half_wid = 0.98f; cars[i].mass = 1.0f; cars[i].dir = 1; cars[i].lap = 1;
            cars[i].boost_cap = BR_BOOST_CAP0; cars[i].last_hit_by = -1;
            return i;
        }
    return -1;
}
void br_car_free(int index) { if (index >= 0 && index < BR_MAX_CARS) { cars[index].role = BR_ROLE_NONE; } }

/* ---------------------------------------------------------------- helpers */
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float sgn(float v) { return v < 0 ? -1.0f : 1.0f; }
static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }
static float approach(float v, float target, float rate, float dt) { return v + (target - v) * (1.0f - expf(-rate * dt)); }

/* ---------------------------------------------------------------- boost meter */
const char *br_reward_name(int reason)
{
    static const char *const n[BR_RW_COUNT] = { "DRIFT", "AIR", "ONCOMING", "NEAR MISS", "TAILGATE", "TAKEDOWN" };
    return reason >= 0 && reason < BR_RW_COUNT ? n[reason] : "";
}

/* continuous rewards would flood the event queue: gather per car and reason, announce at most every 0.6 s */
static float rw_acc[BR_MAX_CARS][BR_RW_COUNT], rw_t[BR_MAX_CARS][BR_RW_COUNT];

void br_boost_add(BR_Car *c, int reason, float bars)
{
    if (bars <= 0 || (c->flags & BR_CF_WRECKED) || reason < 0 || reason >= BR_RW_COUNT) return;
    float room = c->boost_cap - c->boost;
    float add = bars < room ? bars : room;
    c->boost += add;
    if (c->flags & BR_CF_BOOSTING) c->burn_earned += bars;        /* counts for the chain even when the bar is full */
    int i = c->index;
    rw_acc[i][reason] += bars;
    if (rw_t[i][reason] <= 0 || bars >= 0.04f) {                   /* first of a run, or a lump: announce now */
        br_event(EV_REWARD, i, reason, rw_acc[i][reason]);
        rw_acc[i][reason] = 0; rw_t[i][reason] = 0.6f;
    }
}
static void rewards_tick(BR_Car *c, float dt)
{
    int i = c->index;
    for (int r = 0; r < BR_RW_COUNT; r++) {
        if (rw_t[i][r] > 0) {
            rw_t[i][r] -= dt;
            if (rw_t[i][r] <= 0 && rw_acc[i][r] > 0.001f) { br_event(EV_REWARD, i, r, rw_acc[i][r]); rw_acc[i][r] = 0; rw_t[i][r] = 0.6f; }
            else if (rw_t[i][r] <= 0) rw_t[i][r] = 0;
        }
    }
}
float br_boost_frac(const BR_Car *c) { return c->boost_cap > 0 ? clampf(c->boost / c->boost_cap, 0, 1) : 0; }
void br_boost_grow(BR_Car *c) { c->boost_cap = fminf(BR_BOOST_CAPMAX, c->boost_cap + BR_BOOST_CAPSTEP); }
void br_boost_lose(BR_Car *c) { c->boost = 0; c->flags &= ~(uint32_t)BR_CF_BOOSTING; }

static void boost_update(BR_Car *c, float dt)
{
    int want = c->ctl.boost > 0.5f && !(c->flags & BR_CF_WRECKED);
    int on = (c->flags & BR_CF_BOOSTING) != 0;
    if (want && c->boost > 0.0005f) {
        if (!on) {
            c->flags |= BR_CF_BOOSTING; c->burn_time = 0; c->burn_earned = 0; c->burn_start = c->boost;
            br_event(EV_BOOST_START, c->index, -1, c->boost);
        }
        c->boost -= dt / BR_BOOST_SECONDS;
        c->burn_time += dt;
        if (c->boost <= 0) {                                      /* the bar ran dry */
            c->boost = 0;
            int full = c->burn_start >= 0.9f * c->boost_cap;
            br_event(EV_BOOST_END, c->index, -1, c->burn_time);
            c->flags &= ~(uint32_t)BR_CF_BOOSTING;
            if (full && c->burn_earned >= 0.03f) {                 /* the chain: risks taken during a full burn refill part of the bar */
                float refill = fminf(0.6f * c->boost_cap, c->burn_earned * 1.2f);
                c->boost = refill;
                br_event(EV_CHAIN, c->index, -1, refill);
                if (want) {                                       /* button still held: roll straight into the next burn, still a chain */
                    c->flags |= BR_CF_BOOSTING; c->burn_time = 0; c->burn_earned = 0; c->burn_start = c->boost_cap;
                    br_event(EV_BOOST_START, c->index, -1, c->boost);
                }
            }
        }
    } else if (on) {
        c->flags &= ~(uint32_t)BR_CF_BOOSTING;
        br_event(EV_BOOST_END, c->index, -1, c->burn_time);
    }
    c->boost_fx = approach(c->boost_fx, (c->flags & BR_CF_BOOSTING) ? 1.0f : 0.0f, 7.0f, dt);
}

/* ---------------------------------------------------------------- placing and the model matrix */
void br_car_place(BR_Car *c, float s, float d, float speed, int dir)
{
    BR_TrackPoint tp;
    br_track_at(s, &tp);
    c->s = br_track_wrap(s); c->d = d; c->dir = dir;
    c->pos = br_track_world(s, d);
    c->heading = tp.yaw + (dir < 0 ? PG_PI : 0.0f);
    c->yaw = c->heading; c->slip = 0; c->yaw_rate = 0;
    c->speed = speed; c->vy = 0; c->air_time = 0; c->pitch = 0; c->roll = 0; c->susp = 0;
    c->flags &= ~(uint32_t)(BR_CF_AIRBORNE | BR_CF_DRIFTING | BR_CF_BOOSTING | BR_CF_SCRAPING);
    c->drift_dir = 0; c->drift_time = 0; c->boost_fx = 0;
    memset(c->sim, 0, sizeof c->sim);
    c->s_total = s;
}

void br_car_matrix(const BR_Car *c, PG_M4 *out)
{
    PG_M4 m = pg_m4_translate(c->pos.x, c->pos.y, c->pos.z);
    m = pg_m4_mul(m, pg_m4_rot_y(-c->yaw));
    m = pg_m4_mul(m, pg_m4_rot_x(c->pitch));
    m = pg_m4_mul(m, pg_m4_rot_z(c->roll));
    float sq = 1.0f - 0.10f * c->susp;
    m = pg_m4_mul(m, pg_m4_scale(1.0f, sq, 1.0f));
    *out = m;
}

/* ---------------------------------------------------------------- the model */
static void wall_collide(BR_Car *c, const BR_TrackPoint *tp, float dt, float *u, float *heading_io)
{
    float wall = tp->wall;
    float rel = wrap_pi(c->yaw - tp->yaw);
    float e = c->half_wid * fabsf(cosf(rel)) + c->half_len * fabsf(sinf(rel));
    float side = c->d >= 0 ? 1.0f : -1.0f;
    float pen = fabsf(c->d) + e - wall;
    int prev = c->sim[SM_WALL_PREV] > 0.5f;
    if (pen < -0.02f) { c->sim[SM_WALL_PREV] = 0; c->flags &= ~(uint32_t)BR_CF_SCRAPING; return; }

    /* geometry */
    PG_V3 hr = pg_v3_norm(pg_v3(tp->right.x, 0, tp->right.z));              /* horizontal right */
    PG_V3 nw = pg_v3_scale(hr, -side);                                       /* wall normal, pointing into the road */
    PG_V3 tg = pg_v3_norm(pg_v3(tp->tan.x, 0, tp->tan.z));
    float vx = *u * sinf(*heading_io), vz = -*u * cosf(*heading_io);
    float vn = vx * nw.x + vz * nw.z;                                        /* < 0 = moving into the wall */
    float vt = vx * tg.x + vz * tg.z;
    float v_into = vn < 0 ? -vn : 0;
    if (pen > 0) { c->pos.x += nw.x * pen; c->pos.z += nw.z * pen; c->d -= side * pen; }
    c->flags |= BR_CF_SCRAPING;
    c->sim[SM_WALL_PREV] = 1;

    float ang = atan2f(v_into, fabsf(vt) + 1e-3f);
    if (v_into > 0.4f && !prev) {
        c->wall_angle = ang;
        br_event(EV_HIT_WALL, c->index, -1, v_into);
    }
    if (v_into > 0.4f) {                                                      /* the impact itself */
        float sev = clampf((ang - 0.30f) / 0.35f, 0, 1); sev = sev * sev * (3 - 2 * sev);
        float loss = 0.04f + 0.12f * clampf(v_into / 10.0f, 0, 1) + 0.75f * sev;
        float vt_new = vt * (1.0f - clampf(loss, 0, 0.95f));
        /* the travel direction becomes parallel to the wall (hard hits also turn a little back toward the road) */
        float wall_dir = atan2f(tg.x, -tg.z);
        float usign = *u >= 0 ? 1.0f : -1.0f;
        float along = (vt_new >= 0 ? 1.0f : -1.0f) * usign;             /* +1: heading follows the wall tangent, -1: against it */
        float h_new = wall_dir + (along > 0 ? 0.0f : PG_PI);
        h_new -= side * along * 0.05f * sev;
        float old_yaw = c->yaw;
        *heading_io = h_new;
        *u = usign * fabsf(vt_new);
        c->slip = clampf(wrap_pi(old_yaw - *heading_io), -0.7f, 0.7f);
        if (c->flags & BR_CF_DRIFTING) { c->flags &= ~(uint32_t)BR_CF_DRIFTING; br_event(EV_DRIFT_END, c->index, -1, c->drift_time); c->drift_dir = 0; }
    }
    /* scraping: rubbing along the wall costs speed continuously */
    float vt_abs = fabsf(*u);
    *u -= sgn(*u) * (5.0f + 0.05f * vt_abs) * dt;
    if (fabsf(*u) < 0.2f) *u = 0;
    br_event(EV_SCRAPE, c->index, -1, vt_abs);
}

void br_car_step(BR_Car *c, float dt)
{
    if (c->role == BR_ROLE_NONE || (c->flags & BR_CF_WRECKED)) return;
    const BR_Handling *hd = c->hd ? c->hd : &HD_DEFAULT;
    BR_Controls in = c->ctl;
    in.steer = clampf(in.steer, -1, 1); in.throttle = clampf(in.throttle, 0, 1); in.brake = clampf(in.brake, 0, 1);
    in.boost = clampf(in.boost, 0, 1); in.handbrake = clampf(in.handbrake, 0, 1);
    float u = c->speed, au = fabsf(u);
    int air = (c->flags & BR_CF_AIRBORNE) != 0;
    int boosting;

    boost_update(c, dt);
    boosting = (c->flags & BR_CF_BOOSTING) != 0;

    /* steering input smoothing: d-pad steps and stick jitter become a rack that takes ~0.15 s */
    float ss = c->sim[SM_STEER];
    float rate = fabsf(in.steer) > fabsf(ss) ? 7.5f : 11.0f;
    ss += clampf(in.steer - ss, -rate * dt, rate * dt);
    c->sim[SM_STEER] = ss;

    /* ---- brake tap / handbrake edge -> drift */
    int brake_edge = in.brake > 0.30f && c->sim[SM_BRAKE_PREV] <= 0.30f;
    int hb_edge = in.handbrake > 0.5f && c->sim[SM_HB_PREV] <= 0.5f;
    c->sim[SM_BRAKE_PREV] = in.brake; c->sim[SM_HB_PREV] = in.handbrake;
    if (brake_edge) c->sim[SM_TAP_T] = 0.0f; else c->sim[SM_TAP_T] += dt;
    int drifting = (c->flags & BR_CF_DRIFTING) != 0;
    if (!drifting && !air && u > DRIFT_MIN_SPEED && fabsf(ss) > 0.20f && (brake_edge || hb_edge)) {
        drifting = 1;
        c->flags |= BR_CF_DRIFTING; c->drift_dir = ss < 0 ? -1 : 1; c->drift_time = 0; c->sim[SM_EXIT_T] = 0; c->sim[SM_LOW_THR_T] = 0;
        c->slip += c->drift_dir * 0.14f;                                  /* the tail steps out */
        br_event(EV_DRIFT, c->index, -1, u);
    }

    /* ---- longitudinal */
    float thr = boosting ? 1.0f : in.throttle;
    float vcap = hd->top_speed * (boosting ? hd->boost_speed : 1.0f);
    float acc = 0;
    if (u > 0.8f) {
        float r = clampf(au / vcap, 0, 1);
        acc += thr * hd->accel * (boosting ? hd->boost_accel : 1.0f) * (1.0f - powf(r, 3.0f));
        if (au > vcap) acc -= (au - vcap) * 0.8f;
        if (thr < 0.05f) acc -= 1.0f + 0.00055f * au * au;               /* coasting: engine braking + air drag */
        else acc -= 0.0002f * au * au;
        float tap = (c->sim[SM_TAP_T] < 0.28f && au > DRIFT_MIN_SPEED && fabsf(ss) > 0.2f) ? 0.25f : 1.0f;   /* a tap is not a stop */
        acc -= in.brake * hd->brake * tap;
        if (drifting) acc -= 1.0f + 4.0f * fabsf(c->slip);
    } else if (u < -0.8f) {
        acc += thr * 14.0f * (0.4f + 0.6f * clampf(au / 8.0f, 0, 1));    /* throttle brakes the reverse roll */
        acc -= in.brake * 8.0f * clampf(1.0f - au / 14.0f, 0, 1);
        acc += 0.6f;
    } else {
        if (in.brake > 0.1f && thr < 0.1f) acc = -in.brake * 8.0f;
        else acc = thr * hd->accel * 0.9f;
    }
    int verge = !air && br_track_surface(c->s, c->d) >= BR_SURF_VERGE;
    if (verge) { acc -= 3.0f * sgn(u); c->flags |= BR_CF_ON_VERGE; } else c->flags &= ~(uint32_t)BR_CF_ON_VERGE;
    u += acc * dt;
    if (u < -14.0f) u = -14.0f;
    if (c->speed > 0 && u < 0 && in.brake <= 0.1f && thr < 0.1f) u = 0;
    au = fabsf(u);

    /* ---- yaw / path */
    float omega_path = 0, slip_target = 0, slip_rate = 9.0f;
    float steer_gain = air ? 0.25f : 1.0f;
    if (drifting) {
        float dir = (float)c->drift_dir, rel = ss * dir;
        float acap = hd->grip * hd->drift_grip;
        float wcap = fminf(hd->steer_low, acap / fmaxf(au, 6.0f));
        omega_path = dir * wcap * clampf(0.55f + 0.50f * rel, 0.0f, 1.05f) * steer_gain;
        slip_target = dir * clampf(0.18f + 0.30f * rel, 0.05f, 0.55f);
        slip_rate = 5.5f;
        c->drift_time += dt;
        /* leaving the drift: counter-steer, lifting, hands off, or too slow */
        c->sim[SM_EXIT_T] = fabsf(ss) < 0.12f ? c->sim[SM_EXIT_T] + dt : 0.0f;
        c->sim[SM_LOW_THR_T] = in.throttle < 0.12f && !boosting ? c->sim[SM_LOW_THR_T] + dt : 0.0f;
        if (!air && (rel < -0.55f || au < 15.0f || c->sim[SM_EXIT_T] > 0.6f || c->sim[SM_LOW_THR_T] > 0.4f)) {
            c->flags &= ~(uint32_t)BR_CF_DRIFTING; drifting = 0;
            br_event(EV_DRIFT_END, c->index, -1, c->drift_time);
            c->drift_dir = 0;
        }
        if (drifting && c->drift_time > 0.15f && fabsf(c->slip) > 0.10f && au > 20.0f) {
            br_boost_add(c, BR_RW_DRIFT, DRIFT_REWARD * dt);
        }
    }
    if (!drifting) {
        float wcap = fminf(hd->steer_low, hd->grip / fmaxf(au, 8.0f)) * clampf(au / 6.0f, 0, 1);
        omega_path = ss * wcap * (u >= 0 ? 1.0f : -1.0f) * steer_gain;
        slip_target = clampf(omega_path * 0.07f, -0.10f, 0.10f);
        slip_rate = fabsf(c->slip) > 0.15f ? 6.0f : 9.0f;
    }
    float slip_prev = c->slip;
    c->slip = approach(c->slip, slip_target, slip_rate, dt);
    float heading = c->heading + omega_path * dt;

    /* ---- integrate */
    c->pos.x += u * sinf(heading) * dt;
    c->pos.z += -u * cosf(heading) * dt;
    float s_prev = c->s;
    float d;
    c->s = br_track_nearest(c->pos.x, c->pos.z, c->s, &d);
    c->d = d;
    BR_TrackPoint tp;
    br_track_at(c->s, &tp);
    c->yaw = heading + c->slip;
    wall_collide(c, &tp, dt, &u, &heading);
    c->yaw = heading + c->slip;
    c->heading = heading;
    c->speed = u;
    c->yaw_rate = omega_path + (c->slip - slip_prev) / dt;
    c->lat_g = omega_path * u / BR_G;
    float ds = br_track_delta(s_prev, c->s);
    c->s_total += ds * (float)c->dir;
    c->lap_time += dt;
    if (u < -0.5f) c->flags |= BR_CF_REVERSE; else c->flags &= ~(uint32_t)BR_CF_REVERSE;
    if (in.brake > 0.1f || (u < -0.5f)) c->flags |= BR_CF_BRAKING; else c->flags &= ~(uint32_t)BR_CF_BRAKING;

    /* ---- oncoming half */
    if (c->dir > 0 && c->d < -BR_ONCOMING_D && u > ONCOMING_MIN && !air && c->d > -BR_ROAD_HALF - 0.5f) {
        c->flags |= BR_CF_ONCOMING;
        c->sim[SM_ONC_T] += dt; c->sim[SM_ONC_TOT] += dt;
        br_boost_add(c, BR_RW_ONCOMING, ONCOMING_REWARD * dt);
        if (c->sim[SM_ONC_T] >= 1.0f) { c->sim[SM_ONC_T] -= 1.0f; br_event(EV_ONCOMING, c->index, -1, c->sim[SM_ONC_TOT]); }
    } else {
        c->flags &= ~(uint32_t)BR_CF_ONCOMING; c->sim[SM_ONC_T] = 0; c->sim[SM_ONC_TOT] = 0;
    }

    /* ---- vertical: follow the road until it drops away faster than gravity, then fly */
    float ys = tp.pos.y - c->d * sinf(tp.bank);
    float slope_dir = tp.slope * (float)c->dir;
    if (!air) {
        float vy_prev = c->vy;
        float vy_road = clampf((ys - c->pos.y) / dt, -40.0f, 40.0f);
        float ay = (vy_road - vy_prev) / dt;                               /* vertical acceleration the road asks for */
        float y_ball = c->pos.y + vy_prev * dt - 0.5f * BR_G * dt * dt;
        if (au > 12.0f && ay < -1.0f * BR_G && vy_prev > -2.0f && (y_ball > ys + 0.0005f || ay < -1.4f * BR_G)) {
            /* the road falls away faster than gravity can pull the car down: take off with the speed it had */
            c->flags |= BR_CF_AIRBORNE; c->air_time = 0; c->vy = vy_prev - BR_G * dt; c->pos.y = y_ball;
            air = 1;
        } else {
            c->vy = vy_road;
            c->pos.y = ys;
            c->air_time = 0;
        }
    } else {
        c->vy -= BR_G * dt;
        c->pos.y += c->vy * dt;
        c->air_time += dt;
        if (c->air_time > 0.3f) br_boost_add(c, BR_RW_AIR, AIR_REWARD * dt);
        if (c->pos.y <= ys) {
            float road_vy = slope_dir * u;
            float impact = fmaxf(0.0f, -(c->vy - road_vy));
            c->pos.y = ys; c->vy = road_vy;
            c->flags &= ~(uint32_t)BR_CF_AIRBORNE;
            c->susp = clampf(impact / 11.0f, 0, 1);
            u *= 1.0f - clampf(impact * 0.004f, 0, 0.08f);
            c->speed = u;
            br_event(EV_LAND, c->index, -1, impact);
            if (c->air_time > 0.35f) br_event(EV_AIR, c->index, -1, c->air_time);
            c->air_time = 0;
            air = 0;
        }
    }

    /* ---- attitude and wheels (visual only) */
    float pitch_t = air ? atan2f(c->vy, fmaxf(au, 5.0f)) : atanf(slope_dir) * (u >= 0 ? 1.0f : -1.0f) + clampf(acc * 0.0045f, -0.07f, 0.05f);
    c->pitch = approach(c->pitch, pitch_t, air ? 3.0f : 9.0f, dt);
    float roll_t = clampf(c->lat_g * 0.075f, -0.12f, 0.12f) - tp.bank * 0.9f;
    c->roll = approach(c->roll, roll_t, 8.0f, dt);
    c->susp = approach(c->susp, 0.0f, 6.0f, dt);
    c->wheel_rot += u / 0.34f * dt;
    c->steer_vis = approach(c->steer_vis, ss * 0.5f * (1.0f - 0.5f * clampf(au / 60.0f, 0, 1)) + (drifting ? -c->slip * 0.7f : 0.0f), 14.0f, dt);

    c->flags = air ? (c->flags | BR_CF_AIRBORNE) : (c->flags & ~(uint32_t)BR_CF_AIRBORNE);
    rewards_tick(c, dt);

    /* ---- laps (distance driven in the direction of play) */
    if (c->role == BR_ROLE_PLAYER || c->role == BR_ROLE_RIVAL) {
        float L = br_track_length();
        if (c->s_total >= (float)c->lap * L) {
            float lt = c->lap_time;
            c->lap_time = 0;
            if (c->lap >= BR_LAPS) { br_event(EV_FINISH, c->index, -1, lt); c->lap++; }
            else { c->lap++; br_event(EV_LAP, c->index, -1, lt); }
        }
    }
}

/* ---------------------------------------------------------------- player input */
void br_input_read(BR_Input *in, BR_Controls *out)
{
    memset(in, 0, sizeof *in);
    memset(out, 0, sizeof *out);
    in->pad = -1;
    if (br_dev_auto()) {
        in->connected = 1;
        br_auto_controls(br_player(), out);
        return;
    }
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_Pad *p = pg_pad(i);
        if (!p->connected) continue;
        in->connected = 1; in->pad = i;
        float lx = p->lx;
        float steer = copysignf(powf(fabsf(lx), 1.25f), lx);
        if (p->held & PG_PAD_LEFT) steer = -1.0f;
        if (p->held & PG_PAD_RIGHT) steer = 1.0f;
        out->steer = clampf(steer, -1, 1);
        out->throttle = p->rt;
        out->brake = p->lt;
        out->boost = (p->held & PG_PAD_A) ? 1.0f : 0.0f;
        out->handbrake = (p->held & (PG_PAD_B | PG_PAD_RB)) ? 1.0f : 0.0f;
        in->look_back = (p->held & PG_PAD_X) != 0;
        in->pause_pressed = (p->pressed & PG_PAD_START) != 0;
        break;
    }
}

/* ---------------------------------------------------------------- module hooks */
int br_car_init(void)
{
    memset(cars, 0, sizeof cars);
    memset(rw_acc, 0, sizeof rw_acc); memset(rw_t, 0, sizeof rw_t);
    br_events_clear();
    int i = br_car_alloc(BR_ROLE_PLAYER);
    BR_Car *p = &cars[i];
    p->model = BR_MODEL_PLAYER;
    float s0 = br_dev_start_s();
    br_car_place(p, s0 >= 0 ? s0 : 0.0f, br_lane_centre(0), 0.0f, 1);
    float sp = br_dev_start_speed();
    if (sp >= 0) p->speed = sp / BR_KMH;
    p->boost = 0.0f;
    return 0;
}

void br_car_update(void)
{
    const BR_Game *g = br_game();
    float dt = br_dt();
    BR_Car *p = br_player();
    if (g->mode != BR_MODE_DRIVE) {
        /* paused or no controller: the world holds still (no pad = the car idles at the start) */
        return;
    }
    BR_Input in; BR_Controls ctl;
    br_input_read(&in, &ctl);
    p->ctl = ctl;
    for (int i = 0; i < BR_MAX_CARS; i++)
        if (cars[i].role == BR_ROLE_PLAYER || cars[i].role == BR_ROLE_RIVAL) br_car_step(&cars[i], dt);
}
void br_car_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_car_shutdown(void) { memset(cars, 0, sizeof cars); }

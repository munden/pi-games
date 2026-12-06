/* car.c - the vehicle model (arcade, not pg_phys), the car array, the event queue, the boost bar and the player's input.
 *
 * The model works in the plan with a vertical state:  position (x, z) integrates the velocity (speed along `heading`);
 * the body points at yaw = heading + slip.  Grip mode: the travel direction turns at yaw rate = steer * w_cap(speed) where
 * w_cap = min(steer_low, grip / speed) (so the lateral acceleration never exceeds `grip`), and the body leads the motion by a
 * small slip angle.  Drift mode (brake, then accelerate while steering, or the handbrake): the slip angle is regulated to a
 * target that grows with steering into the turn and falls with counter-steer; the path still bends (at 55%..105% of lock)
 * and only a little speed is scrubbed.  Barriers are tested with the body's lateral extent against the wall distance.
 * Heights: the car follows the road surface until the road falls away faster than gravity allows, then flies.
 *
 * T3 (phase 2): handling retuned to docs/plans/boost-rivals-reference.md (sections 3 and 4), three car classes, the four-step
 * boost bar and its rules, car-to-car state lives in drive_contact.c, risk rewards in drive_risk.c.
 */
#include "br.h"
#include <stdlib.h>
#include "drive_priv.h"

#include <string.h>

/* =================================================================================================================
 * TUNING.  Every handling number of every car class is in this one table.  (The traffic vehicle sizes follow it.)
 * Speeds are m/s (km/h = x 3.6).  The measured targets (docs/plans/boost-rivals-reference.md) are in the comments; `make`
 * `BR_TEST=accel` and `BR_TEST=corner` log what the model really does.
 *
 *   h.top_speed     no-boost top speed (reached asymptotically; the reference compact sits at 117..124 mph = 188..200 km/h)
 *   h.accel         m/s^2 at standstill, full throttle; falls as 1 - (v/top)^accel_exp (reference: 80 -> 160 km/h in ~5 s)
 *   h.brake         m/s^2 at full brake
 *   h.grip          max lateral acceleration in grip mode (R_min = v^2 / grip); drift_grip scales it while sliding
 *   h.steer_low     yaw-rate cap at low speed, rad/s
 *   h.boost_speed   multiplier on top speed while boosting; a HARD flat cap (reference ratio 1.30 for the compact)
 *   h.boost_accel   informational: boost_acc / accel
 *   boost_acc       m/s^2 at the start of a boost; falls as 1 - (v/(top*boost_speed))^boost_exp (reference 160 -> 255 km/h in ~2 s)
 *   drift_scrub0/1  speed lost while sliding: scrub0 + scrub1 * |slip| m/s^2  (reference: a drift costs ~10 km/h over ~1.5 s)
 *   half_len/wid    collision box; mass: relative shove weight
 * ================================================================================================================= */
typedef struct {
    BR_Handling h;
    const char *name;
    float half_len, half_wid, mass;
    float accel_exp;
    float boost_acc, boost_exp;
    float drift_scrub0, drift_scrub1;
} CarClass;

static const CarClass CLASSES[BR_CLASS_COUNT] = {
    /* compact: 196 km/h, boosted 255 km/h (x1.30); 80->160 in ~5.0 s; 160->250 on boost in ~2.0 s */
    { { .top_speed = 54.4f, .accel = 7.8f, .brake = 24.0f, .grip = 25.0f, .drift_grip = 1.12f, .steer_low = 1.90f,
        .boost_speed = 1.30f, .boost_accel = 24.0f / 7.8f },
      "compact", 2.20f, 0.98f, 1.00f, 2.0f, 24.0f, 6.0f, 0.70f, 3.0f },
    /* sport: 209 km/h, boosted 272 km/h */
    { { .top_speed = 58.0f, .accel = 8.6f, .brake = 26.0f, .grip = 27.0f, .drift_grip = 1.12f, .steer_low = 2.00f,
        .boost_speed = 1.30f, .boost_accel = 26.0f / 8.6f },
      "sport", 2.30f, 1.00f, 1.15f, 2.0f, 26.0f, 6.0f, 0.70f, 3.0f },
    /* super: 252 km/h, boosted 328 km/h (the reference's loaned top-class car reads 325) */
    { { .top_speed = 70.0f, .accel = 11.0f, .brake = 30.0f, .grip = 34.0f, .drift_grip = 1.12f, .steer_low = 2.10f,
        .boost_speed = 1.30f, .boost_accel = 32.0f / 11.0f },
      "super", 2.35f, 1.02f, 1.30f, 2.0f, 32.0f, 6.0f, 0.70f, 3.0f },
};

/* traffic vehicle sizes: reference section 6.2 (small car, taxi/saloon, van, pickup, box truck, coach, articulated tanker).
 * Cruising speeds are a guess (the reference only says "steady speed"); the player's compact is 54 m/s, so all of it is slower. */
static const BR_VehicleInfo VEHICLES[BR_VEH_COUNT] = {
    /* name       half_len half_wid height mass  v_min v_max weight */
    { "small car",   1.95f, 0.88f, 1.35f, 0.90f, 24.0f, 36.0f, 0.28f },
    { "estate",      2.30f, 0.95f, 1.50f, 1.10f, 24.0f, 34.0f, 0.20f },
    { "van",         2.60f, 1.00f, 2.00f, 1.60f, 22.0f, 30.0f, 0.14f },
    { "pickup",      2.60f, 1.00f, 1.80f, 1.50f, 22.0f, 32.0f, 0.12f },
    { "bus",         5.20f, 1.30f, 3.00f, 5.00f, 18.0f, 25.0f, 0.07f },
    { "truck",       3.80f, 1.25f, 3.00f, 6.00f, 18.0f, 26.0f, 0.10f },
    { "long truck",  7.50f, 1.30f, 3.30f, 9.00f, 18.0f, 24.0f, 0.09f },
};

/* risk rewards that are NOT in drive_risk.c's table are the continuous ones of the model itself: none (all moved there). */
#define DRIFT_MIN_SPEED   24.0f       /* m/s to start a drift (86 km/h) */
#define DRIFT_PRIME_S     0.70f       /* a brake press at speed arms the drift for this long; throttle + steering then starts it */
#define DRIFT_COOLDOWN_S  0.45f
#define ONCOMING_MIN      27.8f       /* m/s (100 km/h) */

/* sim[] slots (private to this file) */
enum { SM_STEER, SM_BRAKE_PREV, SM_TAP_T, SM_EXIT_T, SM_WALL_PREV, SM_ONC_T, SM_PRIME, SM_HB_PREV, SM_DCOOL, SM_ONC_TOT, SM_LOW_THR_T, SM_KERB_T, SM_N };

const BR_Handling *br_handling(int car_class)
{
    if (car_class < 0 || car_class >= BR_CLASS_COUNT) car_class = 0;
    return &CLASSES[car_class].h;
}
const char *br_class_name(int car_class) { return car_class >= 0 && car_class < BR_CLASS_COUNT ? CLASSES[car_class].name : ""; }
const BR_VehicleInfo *br_vehicle_info(int vclass) { return &VEHICLES[vclass < 0 || vclass >= BR_VEH_COUNT ? 0 : vclass]; }
static const CarClass *cls_of(const BR_Car *c)
{
    for (int i = 0; i < BR_CLASS_COUNT; i++) if (c->hd == &CLASSES[i].h) return &CLASSES[i];
    return &CLASSES[0];
}
int br_car_class(const BR_Car *c) { return (int)(cls_of(c) - CLASSES); }
void br_car_set_class(BR_Car *c, int car_class)
{
    if (car_class < 0 || car_class >= BR_CLASS_COUNT) car_class = 0;
    const CarClass *k = &CLASSES[car_class];
    c->hd = &k->h; c->half_len = k->half_len; c->half_wid = k->half_wid; c->mass = k->mass;
}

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
            cars[i].role = role; cars[i].index = i; cars[i].dir = 1; cars[i].lap = 1;
            br_car_set_class(&cars[i], BR_CLASS_COMPACT);
            cars[i].boost_cap = BR_BOOST_CAP0; cars[i].last_hit_by = -1;
            br_drive_car_reset(i);
            return i;
        }
    return -1;
}
void br_car_free(int index) { if (index >= 0 && index < BR_MAX_CARS) { cars[index].role = BR_ROLE_NONE; br_drive_car_reset(index); } }

/* ---------------------------------------------------------------- helpers */
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float sgn(float v) { return v < 0 ? -1.0f : 1.0f; }
static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }
static float approach(float v, float target, float rate, float dt) { return v + (target - v) * (1.0f - expf(-rate * dt)); }

/* ---------------------------------------------------------------- boost bar
 * Reference section 4: the bar starts one unit long and empty; risk fills it while driving AND while burning; one unit burns in
 * 6..8 s; a rival wreck fills it completely and adds one unit (max four); a crash removes one unit of length and about half the
 * content; steering the wreck into a rival cancels that penalty.  There is no separate "chain" rule: with constant risk the bar
 * simply refills as fast as it burns. */
const char *br_reward_name(int reason)
{
    static const char *const n[BR_RW_ALL] = { "DRIFT", "AIR", "ONCOMING", "NEAR MISS", "TAILGATE", "TAKEDOWN", "RAM", "RUB", "OVERTAKE" };
    return reason >= 0 && reason < BR_RW_ALL ? n[reason] : "";
}

/* continuous rewards would flood the event queue: gather per car and reason, announce at most every 0.6 s */
static float rw_acc[BR_MAX_CARS][BR_RW_ALL], rw_t[BR_MAX_CARS][BR_RW_ALL];
static float pen_cap[BR_MAX_CARS], pen_level[BR_MAX_CARS];       /* the bar before the last crash penalty (cap 0 = none to cancel) */
static uint8_t unlimited[BR_MAX_CARS];

void br_boost_add(BR_Car *c, int reason, float bars)
{
    if (bars <= 0 || (c->flags & BR_CF_WRECKED) || reason < 0 || reason >= BR_RW_ALL) return;
    float room = c->boost_cap - c->boost;
    float add = bars < room ? bars : room;
    c->boost += add;
    if (c->flags & BR_CF_BOOSTING) c->burn_earned += bars;
    int i = c->index;
    br_stats_rw(i)->boost_earned[reason] += bars;
    rw_acc[i][reason] += bars;
    if (rw_t[i][reason] <= 0 || bars >= 0.04f) {                   /* first of a run, or a lump: announce now */
        br_event(EV_REWARD, i, reason, rw_acc[i][reason]);
        rw_acc[i][reason] = 0; rw_t[i][reason] = 0.6f;
    }
}
static void rewards_tick(BR_Car *c, float dt)
{
    int i = c->index;
    for (int r = 0; r < BR_RW_ALL; r++) {
        if (rw_t[i][r] > 0) {
            rw_t[i][r] -= dt;
            if (rw_t[i][r] <= 0 && rw_acc[i][r] > 0.001f) { br_event(EV_REWARD, i, r, rw_acc[i][r]); rw_acc[i][r] = 0; rw_t[i][r] = 0.6f; }
            else if (rw_t[i][r] <= 0) rw_t[i][r] = 0;
        }
    }
}
float br_boost_frac(const BR_Car *c) { return c->boost_cap > 0 ? clampf(c->boost / c->boost_cap, 0, 1) : 0; }
void br_boost_grow(BR_Car *c) { c->boost_cap = fminf(BR_BAR_MAX_UNITS, c->boost_cap + 1.0f); }
void br_boost_wreck_reward(BR_Car *c)
{
    c->boost_cap = fminf(BR_BAR_MAX_UNITS, c->boost_cap + 1.0f);
    c->boost = c->boost_cap;
    pen_cap[c->index] = 0;
    br_stats_rw(c->index)->boost_earned[BR_RW_TAKEDOWN] += c->boost_cap;
    br_event(EV_REWARD, c->index, BR_RW_TAKEDOWN, c->boost_cap);
}
void br_boost_crash_penalty(BR_Car *c)
{
    int i = c->index;
    pen_cap[i] = c->boost_cap; pen_level[i] = c->boost;
    float newcap = fmaxf(BR_BOOST_CAP0, c->boost_cap - 1.0f);
    c->boost = 0.5f * fminf(c->boost, newcap);
    c->boost_cap = newcap;
    c->flags &= ~(uint32_t)BR_CF_BOOSTING;
}
void br_boost_penalty_cancel(BR_Car *c)
{
    int i = c->index;
    if (pen_cap[i] <= 0) return;
    c->boost_cap = pen_cap[i]; c->boost = pen_level[i]; pen_cap[i] = 0;
}
void br_boost_lose(BR_Car *c) { br_boost_crash_penalty(c); }
void br_boost_unlimited(BR_Car *c, int on) { unlimited[c->index] = on != 0; if (on) { c->boost_cap = BR_BAR_MAX_UNITS; c->boost = BR_BAR_MAX_UNITS; } }

static void boost_update(BR_Car *c, float dt)
{
    int i = c->index;
    if (unlimited[i]) { c->boost_cap = BR_BAR_MAX_UNITS; c->boost = BR_BAR_MAX_UNITS; }
    int want = c->ctl.boost > 0.5f && !(c->flags & BR_CF_WRECKED);
    int on = (c->flags & BR_CF_BOOSTING) != 0;
    if (want && c->boost > 0.0005f) {
        if (!on) {
            c->flags |= BR_CF_BOOSTING; c->burn_time = 0; c->burn_earned = 0; c->burn_start = c->boost;
            br_event(EV_BOOST_START, i, -1, c->boost);
        }
        if (!unlimited[i]) c->boost -= dt / BR_BURN_SECONDS;
        c->burn_time += dt;
        br_stats_rw(i)->boost_burned += dt;
        if (c->boost <= 0) {                                      /* the bar ran dry */
            c->boost = 0;
            br_event(EV_BOOST_END, i, -1, c->burn_time);
            c->flags &= ~(uint32_t)BR_CF_BOOSTING;
        }
    } else if (on) {
        c->flags &= ~(uint32_t)BR_CF_BOOSTING;
        br_event(EV_BOOST_END, i, -1, c->burn_time);
    }
    c->boost_fx = approach(c->boost_fx, (c->flags & BR_CF_BOOSTING) ? 1.0f : 0.0f, 7.0f, dt);
}

/* ---------------------------------------------------------------- placing and the model matrix */
void br_car_place(BR_Car *c, float s, float d, float speed, int dir)
{
    BR_TrackPoint tp;
    br_track_at(s, &tp);
    c->s = br_track_norm(s); c->d = d; c->dir = dir;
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
static inline int air_flag(const BR_Car *c) { return (c->flags & BR_CF_AIRBORNE) != 0; }

/* One wall response.  `wside` = +1 when the wall is to the right of the car's centre, -1 to the left (the outer wall on the car's side, or the
 * median barrier toward the centre of the road); `pen` = metres of the body inside it, `e` = the body's lateral half extent. */
static void wall_response(BR_Car *c, const BR_TrackPoint *tp, float dt, float *u, float *heading_io, int wside, float pen, float e)
{
    float side = (float)wside;
    int prev = c->sim[SM_WALL_PREV] > 0.5f;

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
        PG_V3 at = pg_v3_add(c->pos, pg_v3_scale(hr, side * e));               /* the body's extent on the wall side */
        br_drive_wall_hit(c, v_into, ang, at);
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

/* The walls of the cross-section at the car: the outer barrier on its side (distance per side, absent where the edge is open), the median
 * barrier between the carriageways (a solid wall: never crossed), a kerb median (a bump), and an open edge over a drop or water (a wreck). */
static void wall_collide(BR_Car *c, const BR_TrackPoint *tp, float dt, float *u, float *heading_io)
{
    BR_RoadXS x; br_track_xs(c->s, &x);
    float rel = wrap_pi(c->yaw - tp->yaw);
    float e = c->half_wid * fabsf(cosf(rel)) + c->half_len * fabsf(sinf(rel));
    int side = c->d >= 0 ? 1 : -1;
    float wd = side > 0 ? x.wr : x.wl;
    int open_x = side > 0 ? x.open_r : x.open_l;                             /* a fork / merge / junction opening: no barrier here */
    int edge = side > 0 ? x.edge_r : x.edge_l;
    int terr = side > 0 ? tp->side_r : tp->side_l;
    float ad = fabsf(c->d);
    float pen_o = open_x ? -9.0f : ad + e - wd;
    float pen_m = -9.0f;
    int both = x.lanes_left > 0 && x.lanes_right > 0;
    int solid_med = (x.med == BR_MED_BARRIER || x.med == BR_MED_TREES) && x.med_half > 0.3f && both;
    if (solid_med) pen_m = x.med_half - (ad - e);
    if (x.med == BR_MED_KERB && x.med_half > 0.3f && both) {                  /* a raised kerb strip: crossing it is a bump */
        int on = ad - e < x.med_half - 0.02f;
        if (on) {
            if (c->sim[SM_KERB_T] <= 0.0f && fabsf(*u) > 5.0f) { c->susp = clampf(0.25f + 0.02f * fabsf(*u), 0.3f, 0.8f); br_camera_shake(0.12f + 0.004f * fabsf(*u)); br_event(EV_SCRAPE, c->index, -1, fabsf(*u) * 0.5f); }
            c->sim[SM_KERB_T] = 0.5f;
            *u -= sgn(*u) * 4.0f * dt;
        } else if (c->sim[SM_KERB_T] > 0) c->sim[SM_KERB_T] -= dt;
    } else c->sim[SM_KERB_T] = 0;
    /* an open edge over a drop or water: past the edge the car is gone (a wreck, the crash module takes the body over) */
    if (!open_x && edge == BR_EDGE_OPEN && (terr == BR_SIDE_CLIFF || terr == BR_SIDE_DROP || terr == BR_SIDE_WATER) && pen_o > 0.25f && !air_flag(c)) {
        if (fabsf(*u) > 4.0f) br_drive_wreck(c->index, -1, BR_WRECK_OFFROAD, fabsf(*u));
        c->sim[SM_WALL_PREV] = 0; c->flags &= ~(uint32_t)BR_CF_SCRAPING;
        return;
    }
    if (pen_o < -0.02f && pen_m < -0.02f) { c->sim[SM_WALL_PREV] = 0; c->flags &= ~(uint32_t)BR_CF_SCRAPING; return; }
    if (pen_m > pen_o) wall_response(c, tp, dt, u, heading_io, -side, pen_m, e);
    else wall_response(c, tp, dt, u, heading_io, side, pen_o, e);
}

/* ---------------------------------------------------------------- finite-state guard
 * No car may ever carry a NaN or an infinity into the track queries.  The controls are sanitised on the way in, the state is
 * checked before the position is integrated, and a car that is found broken is put back on the road at the last good s with a
 * sane speed (logged once).  The track queries themselves also answer safely for non-finite input (track.c). */
static inline float finf(float v, float fallback) { return isfinite(v) ? v : fallback; }
int br_car_finite(const BR_Car *c)
{
    return isfinite(c->pos.x) && isfinite(c->pos.y) && isfinite(c->pos.z) && isfinite(c->yaw) && isfinite(c->heading) && isfinite(c->speed) &&
           isfinite(c->slip) && isfinite(c->yaw_rate) && isfinite(c->vy) && isfinite(c->pitch) && isfinite(c->roll) && isfinite(c->s) && isfinite(c->d) &&
           isfinite(c->lat_g) && isfinite(c->sim[SM_STEER]);
}
void br_car_recover(BR_Car *c)
{
    static int logged;
    if (!logged) { logged = 1; pg_log("car %d: non-finite state repaired (flags %x)", c->index, (unsigned)c->flags); }
    float s = finf(c->s, 0.0f);
    BR_RoadXS rx; br_track_xs(s, &rx);
    float d = clampf(finf(c->d, 3.6f), rx.el, rx.er);
    float sp = clampf(finf(c->speed, 20.0f), -14.0f, 90.0f);
    float total = finf(c->s_total, s);
    uint32_t keep = c->flags & (BR_CF_GHOST | BR_CF_WRECKED);
    br_car_place(c, s, d, sp, c->dir < 0 ? -1 : 1);
    c->s_total = total; c->flags |= keep;
    memset(&c->ctl, 0, sizeof c->ctl);
}

void br_car_step(BR_Car *c, float dt)
{
    if (c->role == BR_ROLE_NONE || (c->flags & BR_CF_WRECKED)) return;
    if (!br_car_finite(c)) br_car_recover(c);
    const CarClass *cc = cls_of(c);
    const BR_Handling *hd = &cc->h;
    BR_Controls in = c->ctl;
    in.steer = finf(in.steer, 0.0f); in.throttle = finf(in.throttle, 0.0f); in.brake = finf(in.brake, 0.0f);
    in.boost = finf(in.boost, 0.0f); in.handbrake = finf(in.handbrake, 0.0f);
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

    /* ---- drift entry: brake at speed (arms for DRIFT_PRIME_S), then accelerate while steering; or the handbrake edge */
    int brake_edge = in.brake > 0.30f && c->sim[SM_BRAKE_PREV] <= 0.30f;
    int hb_edge = in.handbrake > 0.5f && c->sim[SM_HB_PREV] <= 0.5f;
    c->sim[SM_BRAKE_PREV] = in.brake; c->sim[SM_HB_PREV] = in.handbrake;
    if (brake_edge) c->sim[SM_TAP_T] = 0.0f; else c->sim[SM_TAP_T] += dt;
    if (in.brake > 0.30f && au > DRIFT_MIN_SPEED) c->sim[SM_PRIME] = DRIFT_PRIME_S;
    else if (c->sim[SM_PRIME] > 0) c->sim[SM_PRIME] -= dt;
    if (c->sim[SM_DCOOL] > 0) c->sim[SM_DCOOL] -= dt;
    int drifting = (c->flags & BR_CF_DRIFTING) != 0;
    int primed = c->sim[SM_PRIME] > 0 && in.throttle > 0.5f;
    if (!drifting && !air && u > DRIFT_MIN_SPEED && fabsf(ss) > 0.20f && c->sim[SM_DCOOL] <= 0 && (primed || hb_edge)) {
        drifting = 1;
        c->flags |= BR_CF_DRIFTING; c->drift_dir = ss < 0 ? -1 : 1; c->drift_time = 0; c->sim[SM_EXIT_T] = 0; c->sim[SM_LOW_THR_T] = 0;
        c->sim[SM_PRIME] = 0;
        c->slip += c->drift_dir * 0.14f;                                  /* the tail steps out */
        br_event(EV_DRIFT, c->index, -1, u);
    }

    /* ---- longitudinal */
    float thr = boosting ? 1.0f : in.throttle;
    float vb = hd->top_speed * hd->boost_speed;                           /* the boosted cap: a hard, flat ceiling */
    float acc = 0;
    if (u > 0.8f) {
        float r = clampf(au / hd->top_speed, 0, 1.35f);
        float a_eng = thr * hd->accel * (1.0f - powf(r, cc->accel_exp)); /* negative above the cap: the pull-back after a boost */
        if (c->boost_fx > 0.01f) {                                         /* boost: its own, much stronger curve, blended in with the flame */
            float rb = clampf(au / vb, 0, 1.2f);
            float a_b = cc->boost_acc * (1.0f - powf(rb, cc->boost_exp));
            a_eng = a_eng + (a_b - a_eng) * c->boost_fx;
        }
        acc += a_eng;
        if (thr < 0.05f) acc -= 1.0f + 0.00055f * au * au;               /* coasting: engine braking + air drag */
        float tap = (c->sim[SM_TAP_T] < 0.28f && au > DRIFT_MIN_SPEED && fabsf(ss) > 0.2f) ? 0.25f : 1.0f;   /* a tap is not a stop */
        acc -= in.brake * hd->brake * tap;
        if (drifting) acc -= cc->drift_scrub0 + cc->drift_scrub1 * fabsf(c->slip);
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
    if (u > vb) u = vb;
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
            c->drift_dir = 0; c->sim[SM_DCOOL] = DRIFT_COOLDOWN_S;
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
    if (!isfinite(u) || !isfinite(heading) || !isfinite(c->slip) || !isfinite(omega_path)) { br_car_recover(c); return; }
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
    float ds = br_track_pdelta(s_prev, c->s);
    c->s_total += ds * (float)c->dir;
    if (c->role != BR_ROLE_PLAYER || !br_crash_clock_paused()) c->lap_time += dt;
    if (u < -0.5f) c->flags |= BR_CF_REVERSE; else c->flags &= ~(uint32_t)BR_CF_REVERSE;
    if (in.brake > 0.1f || (u < -0.5f)) c->flags |= BR_CF_BRAKING; else c->flags &= ~(uint32_t)BR_CF_BRAKING;

    /* ---- oncoming half (the reward itself is measured as distance in drive_risk.c) */
    if (c->dir > 0 && u > ONCOMING_MIN && !air && br_track_oncoming(c->s, c->d)) {   /* none on divided or one-way roads: the engine's lane list decides */
        c->flags |= BR_CF_ONCOMING;
        c->sim[SM_ONC_T] += dt; c->sim[SM_ONC_TOT] += dt;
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
        if (c->pos.y <= ys) {
            float road_vy = slope_dir * u;
            float impact = fmaxf(0.0f, -(c->vy - road_vy));
            c->pos.y = ys; c->vy = road_vy;
            c->flags &= ~(uint32_t)BR_CF_AIRBORNE;
            c->susp = clampf(impact / 11.0f, 0, 1);
            u *= 1.0f - clampf(impact * 0.004f, 0, 0.08f);
            c->speed = u;
            br_event(EV_LAND, c->index, -1, impact);
            if (c->air_time > 0.25f) br_event(EV_AIR, c->index, -1, c->air_time);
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

    /* ---- laps (distance driven in the direction of play); a finished car keeps driving without more events */
    if (c->role == BR_ROLE_PLAYER || c->role == BR_ROLE_RIVAL) {
        float L = geo_lap_len();
        int laps = br_race_lap_count();
        int crossed = 0;
        if (br_track_is_open()) {                                   /* a link route: one run.  The finish line is crossed by position, not by the odometer (a respawn must not cost a car its finish) */
            laps = 1;
            float fin = br_track_finish_s();
            if (br_track_strand(c->s) == 0 && br_track_strand(s_prev) == 0 && s_prev < fin && c->s >= fin && c->speed > 0) { crossed = 1; if (c->s_total < L) c->s_total = L; }
            else if (c->s_total >= L && br_track_progress(c->s) >= fin - 1.0f) crossed = 1;
        } else if (c->s_total >= (float)c->lap * L) crossed = 1;
        if (c->lap <= laps && crossed) {
            float lt = c->lap_time;
            c->lap_time = 0;
            br_drive_lap_done(c, lt, c->lap >= laps);
            if (c->lap >= laps) { br_event(EV_FINISH, c->index, -1, lt); c->lap++; }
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
    /* the pad in use: the one driving stays the driver; another pad takes over when it is used (a Bluetooth pad may sit in any slot) */
    static int drv = -1;
    if (drv >= 0 && !pg_pad(drv)->connected) drv = -1;
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_Pad *q = pg_pad(i);
        if (!q->connected || i == drv) continue;
        if (drv < 0 || q->pressed || q->rt > 0.5f || q->lt > 0.5f) { drv = i; break; }
    }
    for (int i = drv; i >= 0 && i == drv; i++) {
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
    memset(pen_cap, 0, sizeof pen_cap); memset(pen_level, 0, sizeof pen_level); memset(unlimited, 0, sizeof unlimited);
    br_events_clear();
    int i = br_car_alloc(BR_ROLE_PLAYER);
    BR_Car *p = &cars[i];
    p->model = BR_MODEL_PLAYER;
    if (getenv("BR_PMODEL")) { int m = atoi(getenv("BR_PMODEL")); p->model = m < 0 ? 0 : m >= BR_NUM_RACE_MODELS ? BR_NUM_RACE_MODELS - 1 : m; }   /* dev: choose the player's car model (0..7) */
    if (getenv("BR_PPAINT")) p->paint = atoi(getenv("BR_PPAINT"));
    float s0 = br_dev_start_s();
    float ss0 = s0 >= 0 ? s0 : (br_track_is_open() ? br_track_start_s() : 0.0f);
    br_car_place(p, ss0, br_track_snap_lane(ss0, br_lane_centre(0), 1), 0.0f, 1);
    float sp = br_dev_start_speed();
    if (sp >= 0) p->speed = sp / BR_KMH;
    p->boost = 0.0f;
    br_car_set_class(p, br_dev_class());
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
    { BR_Controls ap; if (br_crash_autopilot(p, &ap)) p->ctl = ap; }      /* a rival-wreck cutaway: the car drives itself (crash.c) */
    br_ai_think(dt);                         /* the rivals' controls for this tick (same controls struct as the player) */
    for (int i = 0; i < BR_MAX_CARS; i++)
        if (cars[i].role == BR_ROLE_PLAYER || cars[i].role == BR_ROLE_RIVAL) br_car_step(&cars[i], dt);
}
void br_car_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_car_shutdown(void) { memset(cars, 0, sizeof cars); }

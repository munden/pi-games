/* drive_contact.c - car-to-car contact as oriented boxes (separating-axis test), shove impulses, sparks-and-scrape losses,
 * and the judgement of which contacts are wreck candidates.
 *
 * Reference section 3.5: a side contact with a rival or a ram from behind is NOT a crash (dense sparks, 118 -> 102 km/h in a
 * second, rewards); a glancing wall contact is not a crash; a blunt or head-on wall hit is; any hit on traffic at speed is.
 * The plan adds: a shove that puts a car into a wall or traffic at speed is a wreck credited to the shover.
 *
 * Cars have no velocity vector (speed along heading), so an impulse is applied to the vector and turned back into a heading
 * change; the body keeps its yaw, so the car slides sideways for a moment (slip) and the normal model straightens it. */
#include "br.h"
#include "drive_priv.h"
#include "ai_priv.h"

#include <string.h>

/* ---------------------------------------------------------------- tuning (all guesses except the reference notes) */
#define RESTITUTION        0.15f     /* bounce of car against car */
#define SCRUB_REL          6.0f      /* m/s^2: sliding speed between two touching cars converges at this rate */
#define SCRUB_BOTH         3.5f      /* m/s^2 lost by each car while touching (reference: 118 -> 102 km/h in 1 s of rubbing, ~7 m/s^2 in all) */
#define SPIN_GAIN          0.045f    /* rad of body yaw per m/s of lateral velocity change at the full lever arm */
#define TRAFFIC_WRECK_V    9.0f      /* m/s relative speed (32 km/h): any traffic hit above this wrecks the car */
#define RACER_WRECK_V      16.0f     /* m/s closing speed along the contact normal for car-against-car to wreck both (head-on only) */
#define SHOVED_TRAFFIC_V   4.5f      /* a car that was shoved within the credit window wrecks on traffic at this relative speed */
#define STOPPED_V          5.0f      /* a car slower than this counts as (nearly) stopped for the rear-end rule */
#define STOPPED_HIT_V      14.0f     /* closing speed into a nearly stopped car that wrecks the car that hits it */
#define AGG_SHARE          0.30f     /* the aggressor takes this share of the impulse a symmetric contact would give it; the victim takes (2 - this) */
#define PUSH_ACC           16.0f      /* m/s^2: a car that keeps steering into another one keeps pushing it along the contact normal */
#define PUSH_CAP           9.0f      /* m/s: the most the push adds to the victim's speed along the normal */
#define VICTIM_SPIN        2.2f      /* the victim's yaw kick relative to the plain contact spin */
#define PIN_TIME           0.45f     /* s a shoved car is pinned to a wall while the push continues before it wrecks */
#define VERGE_SHOVED_V     14.0f     /* a shoved car that is pushed onto the verge above this speed wrecks (off the road) */
#define WRECK_OBSTACLE_V   8.0f      /* m/s into a wrecked car */
#define CREDIT_WINDOW      2.5f      /* s: a car shoved this recently is wrecked "by" the shover */
#define SHOVE_WALL_WINDOW  2.5f      /* s: a shoved car touching a wall at speed wrecks with small thresholds ... */
#define SIDE_KICK 3.5f             /* m/s: the lateral throw of a fresh sideways shove */
#define SHOVE_WALL_V 1.0f      /* ... into-wall speed (m/s) */
#define SHOVE_WALL_ANG 0.02f     /* ... and angle (rad) */
#define WALL_WRECK_ANGLE   0.50f     /* blunt wall hit: rad between travel and the wall (29 degrees) */
#define WALL_WRECK_SPEED   10.0f     /* ... and m/s into the wall (36 km/h) */


/* ---------------------------------------------------------------- crash resilience
 * Owner feedback from the real device: "a single hit and you explode".  A hit is no longer a wreck by itself.  Every racer has a damage
 * reserve (0..1) that heavy hits fill and that drains again in a few seconds; a wreck happens when it overflows, or on one genuinely
 * catastrophic hit (near head-on at a very high closing speed, a nearly square hit on a heavy vehicle at speed, a near-perpendicular wall
 * hit at speed).  After any heavy hit a short grace period lets no further hit wreck the car (chain hits cannot explode you), and a respawn
 * already ghosts the car for two seconds.  Hits that wreck a car which somebody is credited for (a shove into a wall or traffic, a rival
 * under pressure) keep the old takedown rules: only self-inflicted wrecks and everything that happens to the player are hardened. */
#define RES_LIGHT        6.0f      /* load (m/s) below which a hit is just a bump: no damage */
#define RES_HEAVY       12.0f      /* load from which a hit costs speed, shakes the car and starts the grace period */
#define RES_GRACE        1.7f      /* s after a heavy hit in which no further hit can wreck the car (catastrophic ones excepted) */
#define CAT_HEADON      55.0f      /* m/s closing: near head-on (hulls within 53 degrees of square on both cars) with oncoming traffic or a racer */
#define CAT_HEAVY       30.0f      /* m/s closing into a bus or truck hit nearly square */
#define CAT_OBST        42.0f      /* m/s closing into a wreck / stopped car hit nearly square */
#define CAT_WALL_ANG     1.10f     /* rad between travel and the wall (63 degrees) ... */
#define CAT_WALL_V      30.0f      /* ... and m/s into the wall */
#define PUNT_V           7.0f      /* m/s relative speed from which a light traffic car is knocked out of the way (it becomes a tumbling wreck) */
#define OOC_PLAYER_S     0.5f      /* s the player's steering is taken by a hard shove (the autopilot used 1.3) */
#define AMP_SHOVED       1.8f      /* a hit while shoved or out of control counts this much more (the player's "hard secondary impact") */

static float dmg[BR_MAX_CARS], grace[BR_MAX_CARS], pend_loss[BR_MAX_CARS], light_cd[BR_MAX_CARS];
static struct { int cat, heavy, overflow, punts; } res_n;     /* dev counters: catastrophic wrecks, heavy hits, reserve overflows, traffic cars punted */
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
enum { RK_TRAFFIC, RK_OBSTACLE, RK_RACER, RK_WALL };

static BR_Contact last_c[BR_MAX_CARS];
static uint8_t    pair_n[BR_MAX_CARS][BR_MAX_CARS];
static float      pin_t[BR_MAX_CARS];                      /* seconds pinned to a wall while being pushed */
static float      side_t[BR_MAX_CARS];                      /* seconds since the car was shoved sideways by a racer */
static float      pushed_t[BR_MAX_CARS];                    /* seconds since the last push by a racer (the push contact itself) */       /* consecutive ticks in contact (saturating) */

/* out of control: a hard shove or a rear shunt takes the steering for a while; any contact in this state wrecks the car, credited to the shover */
static float      ooc_t[BR_MAX_CARS], ooc_len[BR_MAX_CARS];
static int        ooc_by[BR_MAX_CARS];
static BR_ContactFunnel funnel;

typedef struct { float x, z, fx, fz, rx, rz, hl, hw, hx, hz; } Box;


static float res_scale(void) { return AI_TUNE("RESS", 65.0f); }          /* load (m/s) above the light limit that fills the reserve */
static float res_recover(void) { return AI_TUNE("RESR", 0.24f); }        /* reserve drained per second */
static float res_wallk(void) { return AI_TUNE("RESW", 1.5f); }           /* a wall hit counts this much more per m/s than a car hit */

/* dev: BR_RESSHOT=heavy|wall|wreck [BR_RESSHOT_N=n] [BR_RESSHOT_DELAY=ticks]: end the run a few ticks after the player's n-th such hit, so that --screenshot shows it */
static int shot_left = -1, shot_count;
static void shot_event(const BR_Car *c, int what)             /* 1 heavy car hit, 2 heavy wall hit, 3 wreck */
{
    static int want = -1, nth = 1, delay = 10;
    if (c->role != BR_ROLE_PLAYER) return;
    if (want < 0) {
        const char *e = getenv("BR_RESSHOT");
        want = !e ? 0 : !strcmp(e, "heavy") ? 1 : !strcmp(e, "wall") ? 2 : !strcmp(e, "wreck") ? 3 : 0;
        if (getenv("BR_RESSHOT_N")) nth = atoi(getenv("BR_RESSHOT_N"));
        if (getenv("BR_RESSHOT_DELAY")) delay = atoi(getenv("BR_RESSHOT_DELAY"));
    }
    if (want == what && shot_left < 0 && ++shot_count >= nth) shot_left = delay;
}

/* The judgement of one hit on a racer: 1 = this hit wrecks it.  a = how square the hit is (0..1; for a wall the angle in rad),
 * amp = 1 normally, AMP_SHOVED while shoved or out of control (the player only). */
static int resilient(BR_Car *c, int kind, float closing, float a, float mass, int head_on, float amp, PG_V3 at)
{
    int i = c->index;
    float m = mass < 1.0f ? 1.0f : mass > 6.0f ? 6.0f : mass;
    int cat = 0;
    switch (kind) {
    case RK_TRAFFIC:  cat = (head_on && a >= 0.60f && closing >= CAT_HEADON) || (mass >= 3.5f && a >= 0.85f && closing >= CAT_HEAVY); break;
    case RK_RACER:    cat = head_on && a >= 0.60f && closing >= CAT_HEADON; break;
    case RK_OBSTACLE: cat = a >= 0.80f && closing >= CAT_OBST; break;
    case RK_WALL:     cat = a >= CAT_WALL_ANG && closing >= CAT_WALL_V; break;
    }
    if (cat) { shot_event(c, 3); res_n.cat++; if (c->role == BR_ROLE_PLAYER && getenv("BR_RESLOG")) pg_log("RESCAT t=%.1f kind=%d closing=%.1f a=%.2f mass=%.1f", br_race_clock(), kind, closing, a, mass); return 1; }
    if (grace[i] > 0.0f) return 0;
    float load = closing * (1.0f + 0.10f * (m - 1.0f)) * amp * (kind == RK_WALL ? res_wallk() : 1.0f);
    if (load < RES_LIGHT) return 0;
    if (load < RES_HEAVY) { if (light_cd[i] > 0.0f) return 0; light_cd[i] = 0.3f; }          /* bumps count once, not once per tick or per wreck in a pile */
    dmg[i] += (load - RES_LIGHT) / res_scale();
    if (load >= RES_HEAVY) {
        grace[i] = RES_GRACE;
        res_n.heavy++;
        shot_event(c, kind == RK_WALL ? 2 : 1);
        if (kind != RK_WALL) {                                           /* a wall hit already costs speed in car.c */
            float keep = 1.0f - clampf(0.011f * load, 0.0f, 0.30f);
            if (keep < pend_loss[i]) pend_loss[i] = keep;
            if (c->role == BR_ROLE_PLAYER) {                             /* thump: sparks, a shove of rumble, the shake comes with EV_HIT_CAR */
                float sev = clampf(load / 40.0f, 0.2f, 1.0f);
                PG_V3 dir = pg_v3(-sinf(c->heading), 0.25f, cosf(c->heading));
                br_fx_sparks(at, dir, 14 + (int)(26.0f * sev), 7.0f + 0.3f * fabsf(c->speed));
                br_fx_burst(at, 0.6f + sev);
                br_camera_shake(0.35f + 0.35f * sev);
                br_event(EV_CRASH_IMPACT, c->index, BR_HIT_CAR_BODY, sev);
                br_audio_impact(0.35f + 0.5f * sev, at);
                pg_pad_rumble(br_game()->pad >= 0 ? br_game()->pad : 0, 0.5f + 0.5f * sev, 0.5f * sev, 140 + (int)(240.0f * sev));
            }
        }
    }
    if (c->role == BR_ROLE_PLAYER && getenv("BR_RESLOG")) pg_log("RESHIT tick=%llu t=%.1f s=%.0f d=%.1f v=%.1f kind=%d closing=%.1f load=%.1f a=%.2f dmg=%.2f", (unsigned long long)pg_ticks(), br_race_clock(), c->s, c->d, c->speed, kind, closing, load, a, dmg[i]);
    if (dmg[i] > 1.0f) { shot_event(c, 3); res_n.overflow++; return 1; }
    return 0;
}
/* the hardening applies to the player always, to a rival when nobody is credited for its wreck */
static int hardened_for(const BR_Car *c, int credited) { return c->role == BR_ROLE_PLAYER || !credited; }
static int shoved_recently(const BR_Car *c) { return c->last_hit_by >= 0 && c->last_hit_t < CREDIT_WINDOW; }
static float amp_of(const BR_Car *c) { return c->role == BR_ROLE_PLAYER && (ooc_t[c->index] > 0.0f || shoved_recently(c)) ? AMP_SHOVED : 1.0f; }

/* crash.c asks T3 to wreck a car for a landing or for running into a flying wreck: the same hardening (credited ones pass) */
int br_contact_gate(int v, int culprit, int reason, float rel_speed)
{
    if (v < 0 || v >= BR_MAX_CARS || culprit >= 0) return 1;
    BR_Car *c = &br_cars()[v];
    if (reason == BR_WRECK_LANDING) return resilient(c, RK_OBSTACLE, rel_speed, 1.0f, 1.0f, 0, 1.0f, c->pos) || rel_speed >= 24.0f;
    if (reason == BR_WRECK_HIT_WRECK) return resilient(c, RK_OBSTACLE, rel_speed, 0.5f, 1.5f, 0, amp_of(c), c->pos);
    return 1;
}
/* a respawn: a fresh car, no damage, a little grace on top of the ghost time */
void br_contact_respawned(int car)
{
    if (car < 0 || car >= BR_MAX_CARS) return;
    dmg[car] = 0.0f; grace[car] = 1.0f; pend_loss[car] = 1.0f; ooc_t[car] = 0.0f; pin_t[car] = 0.0f;
}
float br_contact_damage(int car) { return car >= 0 && car < BR_MAX_CARS ? dmg[car] : 0.0f; }
void br_contact_res_counts(int *cat, int *heavy, int *overflow, int *punts) { *cat = res_n.cat; *heavy = res_n.heavy; *overflow = res_n.overflow; *punts = res_n.punts; }

void br_contact_reset(void)
{
    memset(last_c, 0, sizeof last_c); memset(pair_n, 0, sizeof pair_n); memset(pin_t, 0, sizeof pin_t);
    memset(dmg, 0, sizeof dmg); memset(grace, 0, sizeof grace); memset(light_cd, 0, sizeof light_cd);
    for (int i = 0; i < BR_MAX_CARS; i++) pend_loss[i] = 1.0f;
    for (int i = 0; i < BR_MAX_CARS; i++) { pushed_t[i] = 9.0f; side_t[i] = 9.0f; ooc_t[i] = 0; ooc_len[i] = 1.0f; ooc_by[i] = -1; }
}
float br_contact_side_push_t(int i) { return i >= 0 && i < BR_MAX_CARS ? side_t[i] : 9.0f; }
/* 0 = in control, 1 = just lost it: the share of the out-of-control time still to run */
float br_contact_ooc(int i) { return i >= 0 && i < BR_MAX_CARS && ooc_t[i] > 0 ? ooc_t[i] / ooc_len[i] : 0.0f; }
const BR_ContactFunnel *br_contact_funnel(void) { return &funnel; }
void br_contact_funnel_reset(void) { memset(&funnel, 0, sizeof funnel); }
void br_ai_funnel_attempt(int alongside) { if (alongside) funnel.alongside++; else funnel.attempts++; }

/* put a racer out of control: the next contact of any kind wrecks it, credited to by */
static void go_ooc(BR_Car *v, int by, float len, int kind)
{
    int i = v->index;
    if (ooc_t[i] > 0.3f) return;
    ooc_t[i] = len; ooc_len[i] = len; ooc_by[i] = by;
    if (getenv("BR_WRECKLOG")) pg_log("OOCLOG tick=%llu victim=%d by=%d kind=%s len=%.2f", (unsigned long long)pg_ticks(), i, by, kind ? "rear" : "hard", len);
    funnel.ooc++;
}
/* distance from the car to the nearest hazard on one side (the wall, or a traffic car or wreck alongside the lane ahead) */
static float hazard_dist(const BR_Car *v, int side)           /* side: +1 = track right, -1 = left */
{
    BR_RoadXS x; br_track_xs(v->s, &x);
    float wall = side > 0 ? (x.open_r ? 30.0f : x.wr) : (x.open_l ? 30.0f : x.wl);        /* the wall on that side (none at a fork or an opening) */
    float dwall = wall - (float)side * v->d - v->half_wid;
    if (x.divided && x.med_half > 0.3f && x.med != BR_MED_KERB && x.lanes_left > 0 && x.lanes_right > 0) {   /* a median barrier is a wall too */
        if ((v->d >= 0) == (side < 0)) { float dmed = fabsf(v->d) - x.med_half - v->half_wid; if (dmed < dwall) dwall = dmed; }
    }
    float best = dwall < 0.3f ? 0.3f : dwall;
    const BR_Car *cs = br_cars();
    for (int j = 8; j < BR_MAX_CARS; j++) {
        const BR_Car *t = &cs[j];
        if (t->role != BR_ROLE_TRAFFIC) continue;
        float ds, dl;
        if (!geo_rel(v, t, &ds, &dl)) continue;
        if (ds < -4.0f || ds > 30.0f) continue;
        float gap = (dl * (float)side) - v->half_wid - t->half_wid;
        if (gap > -0.2f && gap < best) best = gap < 0.3f ? 0.3f : gap;
    }
    return best;
}
BR_Contact *br_contact_rw(int car) { return &last_c[car]; }
int br_contact_last(int car, BR_Contact *out)
{
    if (car < 0 || car >= BR_MAX_CARS || !last_c[car].valid) return 0;
    *out = last_c[car];
    return 1;
}
void br_drive_contact_forget(int car)
{
    if (car < 0 || car >= BR_MAX_CARS) return;
    memset(&last_c[car], 0, sizeof last_c[car]);
    for (int j = 0; j < BR_MAX_CARS; j++) { pair_n[car][j] = 0; pair_n[j][car] = 0; }
}

static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

static void box_of(const BR_Car *c, Box *b)
{
    float sy = sinf(c->yaw), cy = cosf(c->yaw);
    b->x = c->pos.x; b->z = c->pos.z; b->fx = sy; b->fz = -cy; b->rx = cy; b->rz = sy; b->hl = c->half_len; b->hw = c->half_wid;
    b->hx = sinf(c->heading); b->hz = -cosf(c->heading);          /* the travel direction (differs from the body by the slip) */
}
static inline float radius_on(const Box *b, float nx, float nz)
{
    return b->hl * fabsf(b->fx * nx + b->fz * nz) + b->hw * fabsf(b->rx * nx + b->rz * nz);
}
/* separating-axis test; the normal points from a to b */
static int sat(const Box *a, const Box *b, float *nx, float *nz, float *pen, float *ra_out)
{
    float dx = b->x - a->x, dz = b->z - a->z;
    const float ax[4][2] = { { a->fx, a->fz }, { a->rx, a->rz }, { b->fx, b->fz }, { b->rx, b->rz } };
    float best = 1e9f, bx = 0, bz = 0, bra = 0;
    for (int k = 0; k < 4; k++) {
        float ux = ax[k][0], uz = ax[k][1];
        float ra = radius_on(a, ux, uz), rb = radius_on(b, ux, uz);
        float dist = dx * ux + dz * uz;
        float ov = ra + rb - fabsf(dist);
        if (ov <= 0) return 0;
        if (ov < best) { best = ov; bx = dist < 0 ? -ux : ux; bz = dist < 0 ? -uz : uz; bra = ra; }
    }
    *nx = bx; *nz = bz; *pen = best; *ra_out = bra;
    return 1;
}

static void note(int car, int other, int against, float nx, float nz, const BR_Car *me, float rel_n, float rel_total, PG_V3 at,
                 int wreck, int culprit, int reason)
{
    BR_Contact *r = &last_c[car];
    float sy = sinf(me->yaw), cy = cosf(me->yaw);
    float lx = nx * sy + nz * (-cy), ly = nx * cy + nz * sy;          /* the direction to the other car in my frame: forward, right */
    r->valid = 1; r->car = car; r->other = other; r->against = against;
    r->where = fabsf(lx) > fabsf(ly) ? (lx > 0 ? BR_HIT_FRONT : BR_HIT_REAR) : (ly > 0 ? BR_HIT_RIGHT : BR_HIT_LEFT);
    r->oncoming = 0;
    r->rel_speed = rel_n > 0 ? rel_n : 0; r->rel_total = rel_total;
    float vx = sinf(me->heading), vz = -cosf(me->heading);
    r->angle = asinf(clampf(fabsf(vx * nx + vz * nz), 0, 1));
    r->wreck = wreck; r->culprit = culprit; r->reason = reason; r->point = at; r->age = 0;
}

static int is_racer(const BR_Car *c) { return c->role == BR_ROLE_PLAYER || c->role == BR_ROLE_RIVAL; }

/* no racer may leave a contact (or a push from behind) faster than its class can go boosted */
static void clamp_cap(BR_Car *c)
{
    if (!c->hd || !is_racer(c)) return;
    float cap = c->hd->top_speed * c->hd->boost_speed * 0.998f;
    if (c->speed > cap) c->speed = cap; else if (c->speed < -cap) c->speed = -cap;
}

/* velocity <-> (heading, speed, slip) */
static void set_velocity(BR_Car *c, float vx, float vz, float spin)
{
    float sp = sqrtf(vx * vx + vz * vz);
    float fx = sinf(c->heading), fz = -cosf(c->heading);
    float sign = (vx * fx + vz * fz) >= 0 ? 1.0f : -1.0f;
    if (sp > 1.0f) {
        float yaw_old = c->yaw;
        float h = atan2f(vx, -vz);
        if (sign < 0) h = atan2f(-vx, vz);                              /* reversing: keep the nose where it was */
        c->heading = h;
        c->slip = clampf(wrap_pi(yaw_old - h) + spin, -0.8f, 0.8f);
        c->yaw = c->heading + c->slip;
    }
    c->speed = sp * sign;
    clamp_cap(c);
}

static void move_car(BR_Car *c, float dx, float dz)
{
    c->pos.x += dx; c->pos.z += dz;
    float d;
    c->s = br_track_nearest(c->pos.x, c->pos.z, c->s, &d);
    c->d = d;
}

void br_drive_wall_hit(BR_Car *c, float v_into, float ang, PG_V3 at)
{
    if (!is_racer(c)) return;
    int shoved = c->last_hit_by >= 0 && c->last_hit_t < SHOVE_WALL_WINDOW && fabsf(c->speed) > 12.0f;
    int credited = shoved || shoved_recently(c) || (c->role == BR_ROLE_RIVAL && br_drive_pressure_by(c->index) >= 0);
    int safe = c->flags & BR_CF_GHOST || br_drive_ghost(c->index);
    int blunt, pushed, lost;
    if (hardened_for(c, credited)) {            /* the player, or a rival nobody is credited for: scrapes and blunt hits bounce, only a near-perpendicular hit at speed wrecks */
        blunt = !safe && resilient(c, RK_WALL, v_into, ang, 1.0f, 0, amp_of(c), at);
        pushed = lost = 0;
        if (c->role == BR_ROLE_RIVAL && ooc_t[c->index] > 0.0f && fabsf(c->speed) > 8.0f) lost = 1;   /* a rival that was shoved out of control is still finished by the wall */
        if (c->role == BR_ROLE_RIVAL && shoved && v_into >= SHOVE_WALL_V && ang >= SHOVE_WALL_ANG) pushed = 1;
    } else {
        blunt = v_into >= WALL_WRECK_SPEED && ang >= WALL_WRECK_ANGLE;
        pushed = shoved && v_into >= SHOVE_WALL_V && ang >= SHOVE_WALL_ANG;
        lost = ooc_t[c->index] > 0.0f && fabsf(c->speed) > 8.0f;            /* out of control: the wall finishes it */
    }
    int wreck = (blunt || pushed || lost) && !safe;
    int culprit = shoved && wreck ? c->last_hit_by : -1;
    if (wreck && lost && ooc_by[c->index] >= 0) { culprit = ooc_by[c->index]; funnel.ooc_wreck++; }
    if (wreck && culprit < 0 && c->last_hit_by >= 0 && c->last_hit_t < CREDIT_WINDOW) culprit = c->last_hit_by;
    if (wreck && culprit < 0 && c->role == BR_ROLE_RIVAL) culprit = br_drive_pressure_by(c->index);   /* "rival crashes under pressure" */
    note(c->index, -1, BR_AGAINST_WALL, 0, 0, c, v_into, fabsf(c->speed), at, wreck, culprit, BR_WRECK_WALL);
    BR_Contact *r = &last_c[c->index];
    /* the wall normal is not at hand here: derive the side from where the wall is (the car's d) */
    r->where = c->d >= 0 ? BR_HIT_RIGHT : BR_HIT_LEFT;
    if (wreck) br_drive_wreck(c->index, culprit, BR_WRECK_WALL, v_into);
}

void br_contact_update(float dt)
{
    BR_Car *cs = br_cars();
    Box box[BR_MAX_CARS];
    for (int i = 0; i < BR_MAX_CARS; i++) {
        if (last_c[i].valid) last_c[i].age += dt;
        if (cs[i].role != BR_ROLE_NONE) box_of(&cs[i], &box[i]);
    }
    for (int i = 0; i < BR_MAX_CARS; i++) {
        BR_Car *A = &cs[i];
        if (A->role == BR_ROLE_NONE) continue;
        for (int j = i + 1; j < BR_MAX_CARS; j++) {
            BR_Car *B = &cs[j];
            if (B->role == BR_ROLE_NONE) continue;
            if (A->role == BR_ROLE_TRAFFIC && B->role == BR_ROLE_TRAFFIC) continue;
            int wa = (A->flags & BR_CF_WRECKED) != 0, wb = (B->flags & BR_CF_WRECKED) != 0;
            if (wa && wb) { pair_n[i][j] = 0; continue; }
            float dx = B->pos.x - A->pos.x, dz = B->pos.z - A->pos.z;
            float rr = A->half_len + B->half_len + 1.5f;
            if (dx * dx + dz * dz > rr * rr || fabsf(B->pos.y - A->pos.y) > 1.8f) { pair_n[i][j] = 0; continue; }
            if ((A->flags | B->flags) & BR_CF_GHOST) { pair_n[i][j] = 0; continue; }
            if (br_drive_ghost(i) || br_drive_ghost(j)) { pair_n[i][j] = 0; continue; }
            float nx, nz, pen, ra;
            if (!sat(&box[i], &box[j], &nx, &nz, &pen, &ra)) { pair_n[i][j] = 0; continue; }

            /* ---- who is who */
            int ta = A->role == BR_ROLE_TRAFFIC, tb = B->role == BR_ROLE_TRAFFIC;
            float ima = (ta || wa) ? 0.0f : 1.0f / A->mass, imb = (tb || wb) ? 0.0f : 1.0f / B->mass;
            float isum = ima + imb;
            float vax = A->speed * box[i].hx, vaz = A->speed * box[i].hz, vbx = B->speed * box[j].hx, vbz = B->speed * box[j].hz;
            float rvx = vbx - vax, rvz = vbz - vaz;
            float vn = rvx * nx + rvz * nz;                                  /* < 0: closing */
            float closing = vn < 0 ? -vn : 0.0f;
            float rel_total = sqrtf(rvx * rvx + rvz * rvz);
            float px = A->pos.x + nx * (ra - 0.5f * pen), pz = A->pos.z + nz * (ra - 0.5f * pen);
            PG_V3 at = pg_v3(px, 0.5f * (A->pos.y + B->pos.y) + 0.5f, pz);
            int first = pair_n[i][j] == 0;
            if (pair_n[i][j] < 255) pair_n[i][j]++;

            /* ---- who pushed whom (credit) */
            float pa = vax * nx + vaz * nz, pb = -(vbx * nx + vbz * nz);        /* each car's speed toward the other */
            int a_shover = pa > pb + 0.5f, b_shover = pb > pa + 0.5f;
            if (is_racer(A) && is_racer(B)) {              /* the one that pushes is credited; an even push credits both */
                int even = !a_shover && !b_shover;
                if (b_shover || even) { A->last_hit_by = j; A->last_hit_t = 0; }
                if (a_shover || even) { B->last_hit_by = i; B->last_hit_t = 0; }
            }
            /* the aggressor: the car pushing harder toward the other (a boosting car counts for more); it keeps its line, the other is displaced */
            int agg = 0;                                                /* 0 none, 1 = A, 2 = B */
            if (is_racer(A) && is_racer(B)) {
                float sa = pa + ((A->flags & BR_CF_BOOSTING) ? 3.0f : 0.0f), sb = pb + ((B->flags & BR_CF_BOOSTING) ? 3.0f : 0.0f);
                if (sa > sb + 0.8f) agg = 1; else if (sb > sa + 0.8f) agg = 2;
            }

            /* ---- wreck judgement */
            int wreck_a = 0, wreck_b = 0, reason = BR_WRECK_SHUNT, culprit_a = -1, culprit_b = -1, against_a = BR_AGAINST_RIVAL, against_b = BR_AGAINST_RIVAL;
            if (ta || tb) {
                BR_Car *R = ta ? B : A; int ri = ta ? j : i;
                int was_shoved = R->last_hit_by >= 0 && R->last_hit_t < CREDIT_WINDOW;   (void)ri;
                if (is_racer(R) && !(R->flags & BR_CF_WRECKED)) {
                    int cul = R->last_hit_by >= 0 && R->last_hit_t < CREDIT_WINDOW ? R->last_hit_by : (R->role == BR_ROLE_RIVAL ? br_drive_pressure_by(ri) : -1);
                    BR_Car *T = ta ? A : B;
                    int w;
                    if (hardened_for(R, cul >= 0)) {
                        float sq = fabsf(nx * box[ri].fx + nz * box[ri].fz);
                        int head = box[i].hx * box[j].hx + box[i].hz * box[j].hz < -0.6f;
                        float tang = rel_total > closing ? rel_total - closing : 0.0f;
                        w = (first || closing >= RES_HEAVY) && resilient(R, RK_TRAFFIC, closing + 0.12f * tang, sq, T->mass, head, amp_of(R), at);
                    } else w = rel_total >= (was_shoved ? SHOVED_TRAFFIC_V : TRAFFIC_WRECK_V);
                    if (w) {
                        if (ta) { wreck_b = 1; culprit_b = cul; } else { wreck_a = 1; culprit_a = cul; }
                        reason = BR_WRECK_TRAFFIC;
                    }
                }
                if (ta) { against_b = BR_AGAINST_TRAFFIC; } else { against_a = BR_AGAINST_TRAFFIC; }
            } else if (wa || wb) {
                BR_Car *R = wa ? B : A; int ri = wa ? j : i; int wi = wa ? i : j;
                int own_debris = cs[wi].last_hit_by == ri && cs[wi].last_hit_t < 5.0f;      /* the wreck a car has just made is no crash for that car */
                int cul0 = is_racer(&cs[wi]) && (cs[wi].role == BR_ROLE_PLAYER || R->role == BR_ROLE_PLAYER) ? wi : -1;
                if (R->role == BR_ROLE_PLAYER) cul0 = -1;                    /* running into a wreck is the player's own crash */
                int hit_w = rel_total >= WRECK_OBSTACLE_V;
                if (hit_w && hardened_for(R, cul0 >= 0)) {
                    float sq = fabsf(nx * box[ri].fx + nz * box[ri].fz);
                    hit_w = (first || rel_total >= RES_HEAVY) && resilient(R, RK_OBSTACLE, rel_total, sq, cs[wi].mass, 0, amp_of(R), at);
                }
                if (is_racer(R) && hit_w && !own_debris) {
                    int cul = cul0;
                    if (wa) { wreck_b = 1; culprit_b = cul; } else { wreck_a = 1; culprit_a = cul; }
                    (void)ri;
                    reason = BR_WRECK_SHUNT;
                }
                if (wa) { against_b = BR_AGAINST_WRECK; } else { against_a = BR_AGAINST_WRECK; }
            } else if (is_racer(A) && is_racer(B)) {
                /* mutual wrecks are rare: only head-on, or the car that hits a nearly stopped one at speed */
                float hh = box[i].hx * box[j].hx + box[i].hz * box[j].hz;
                float sqa = fabsf(nx * box[i].fx + nz * box[i].fz), sqb = fabsf(nx * box[j].fx + nz * box[j].fz);
                if (hh < -0.3f && fabsf(A->speed) > 3.0f && fabsf(B->speed) > 3.0f && closing >= RACER_WRECK_V) {
                    wreck_a = A->role != BR_ROLE_PLAYER || ((first || closing >= RES_HEAVY) && resilient(A, RK_RACER, closing, sqa, B->mass, hh < -0.6f, amp_of(A), at));
                    wreck_b = B->role != BR_ROLE_PLAYER || ((first || closing >= RES_HEAVY) && resilient(B, RK_RACER, closing, sqb, A->mass, hh < -0.6f, amp_of(B), at));
                    if (wreck_a) culprit_a = j;
                    if (wreck_b) culprit_b = i;
                    reason = BR_WRECK_SHUNT;
                } else if (closing >= STOPPED_HIT_V) {
                    if (fabsf(B->speed) < STOPPED_V && fabsf(A->speed) >= STOPPED_V) { wreck_a = (first || closing >= RES_HEAVY) && resilient(A, RK_OBSTACLE, closing, sqa, B->mass, 0, amp_of(A), at); culprit_a = -1; reason = BR_WRECK_SHUNT; }
                    else if (fabsf(A->speed) < STOPPED_V && fabsf(B->speed) >= STOPPED_V) { wreck_b = (first || closing >= RES_HEAVY) && resilient(B, RK_OBSTACLE, closing, sqb, A->mass, 0, amp_of(B), at); culprit_b = -1; reason = BR_WRECK_SHUNT; }
                }
            }

            /* ---- a car that is out of control wrecks on ANY contact (not the shove that put it there), credited to the shover */
            {
                float gone_a = ooc_len[i] - ooc_t[i], gone_b = ooc_len[j] - ooc_t[j];
                if (A->role == BR_ROLE_RIVAL && ooc_t[i] > 0 && !wreck_a && !wa && (gone_a > 0.15f || ooc_by[i] != j)) {
                    wreck_a = 1; culprit_a = ooc_by[i] == i ? -1 : ooc_by[i]; reason = tb ? BR_WRECK_TRAFFIC : BR_WRECK_SHUNT; funnel.ooc_wreck++;
                }
                if (B->role == BR_ROLE_RIVAL && ooc_t[j] > 0 && !wreck_b && !wb && (gone_b > 0.15f || ooc_by[j] != i)) {
                    wreck_b = 1; culprit_b = ooc_by[j] == j ? -1 : ooc_by[j]; reason = ta ? BR_WRECK_TRAFFIC : BR_WRECK_SHUNT; funnel.ooc_wreck++;
                }
            }
            float spin_extra_a = 0.0f, spin_extra_b = 0.0f, kick_a = 0.0f, kick_b = 0.0f;   /* hard shove / rear shunt: set below, used in the response */
            if (agg && is_racer(A) && is_racer(B) && !wa && !wb) {
                int vi = agg == 1 ? j : i;
                BR_Car *V = &cs[vi], *Ag = &cs[agg == 1 ? i : j];
                float push_x = agg == 1 ? nx : -nx, push_z = agg == 1 ? nz : -nz;           /* the direction the victim is pushed */
                float vf = fabsf(nx * box[vi].fx + nz * box[vi].fz);
                float lat = push_x * box[vi].rx + push_z * box[vi].rz;
                float lever = (px - V->pos.x) * box[vi].fx + (pz - V->pos.z) * box[vi].fz;
                float diff = br_ai_difficulty();
                float cons = V->role == BR_ROLE_RIVAL ? ai_character(br_ai_character(V->index))->cons : 0.5f;
                int human = V->role == BR_ROLE_PLAYER;                  /* the autopilot stands in for a person: it gets the person's treatment (shorter loss of control, gentler throw) */
                int ai_i = br_ai_intent(Ag->index);
                int intended = Ag->role == BR_ROLE_PLAYER || ai_i == BR_AIINT_SHOVE || ai_i == BR_AIINT_REVENGE;   /* a rival only takes a car out on purpose; bumping in the pack is just a bump */
                if (vf < 0.8f) {                                                    /* a side contact */
                    int hard = (closing > 1.5f || (Ag->flags & BR_CF_BOOSTING) || pair_n[i][j] >= 12) && intended;
                    if (first || pair_n[i][j] == 1) funnel.alongside++;
                    if (hard && ooc_t[vi] <= 0.3f && !(V->flags & BR_CF_WRECKED)) {
                        int dside = (lat > 0 ? 1 : -1) * (V->dir >= 0 ? 1 : -1);
                        float dist = hazard_dist(V, dside);
                        float t_reach = 0.65f + 0.30f * (V->role == BR_ROLE_RIVAL ? diff : 0.5f);
                        float vt = clampf(dist / t_reach, 3.0f, human ? 6.0f : 10.0f);
                        float vcur = V->speed * (box[vi].hx * push_x + box[vi].hz * push_z);
                        float kick = fmaxf(0.0f, vt - vcur);
                        float len = V->role == BR_ROLE_RIVAL ? (1.65f - 0.40f * diff - 0.25f * (cons - 0.5f)) * AI_TUNE("OOCL", 1.0f) : (human ? OOC_PLAYER_S : 1.3f);
                        if (vi == j) kick_b = kick; else kick_a = kick;
                        float sp_extra = 0.30f * (lat > 0 ? 1.0f : -1.0f) * (lever >= 0 ? 1.0f : -1.0f);
                        if (vi == j) spin_extra_b = sp_extra; else spin_extra_a = sp_extra;
                        go_ooc(V, agg == 1 ? i : j, len, 0);
                        funnel.hard++;
                        side_t[vi] = 0;
                    }
                } else if (intended && closing > 5.0f && fabsf(Ag->speed) > 15.0f && fabsf(lever) > 0.0f) {   /* a rear shunt */
                    float off = (px - V->pos.x) * box[vi].rx + (pz - V->pos.z) * box[vi].rz;            /* how far off-centre the hit is */
                    float sp_extra = clampf(0.55f * off / V->half_wid, -0.7f, 0.7f);
                    if (fabsf(sp_extra) < 0.15f) sp_extra = (pg_randf() < 0.5f ? -0.2f : 0.2f);
                    if (vi == j) spin_extra_b = sp_extra; else spin_extra_a = sp_extra;
                    if (ooc_t[vi] <= 0.3f && !human) {
                        go_ooc(V, agg == 1 ? i : j, 1.3f + 0.6f * fabsf(off) / V->half_wid - 0.3f * (V->role == BR_ROLE_RIVAL ? diff : 0.5f), 1);
                        funnel.rear++;
                    }
                }
            }

            /* ---- a racer that survives a hit on a traffic car shoves it: the car gets a finite mass (not an immovable wall), and a light one
             * that is hit hard is knocked out of the way as a tumbling wreck (sparks, thump and the speed loss come from the impulse) */
            int punt = -1;
            if ((ta || tb) && !wreck_a && !wreck_b) {
                BR_Car *R = ta ? B : A, *T = ta ? A : B;
                if (is_racer(R) && !(R->flags & BR_CF_WRECKED) && !(T->flags & (BR_CF_WRECKED | BR_CF_GHOST)) && rel_total >= 3.0f) {
                    float it = 1.0f / (T->mass > 0.5f ? T->mass : 0.5f);
                    if (ta) ima = it; else imb = it;
                    isum = ima + imb;
                    if (rel_total >= AI_TUNE("PUNT", PUNT_V) && T->mass < 3.0f) punt = ta ? i : j;
                }
            }

            /* ---- response: impulse along the normal, sliding scrub, spin */
            if (isum > 0) {
                float jn = vn < 0 ? -(1.0f + RESTITUTION) * vn / isum : 0.0f;
                float wA = ima / isum, wB = imb / isum;
                float fa = agg == 1 ? AGG_SHARE : agg == 2 ? 2.0f - AGG_SHARE : 1.0f, fb = agg == 2 ? AGG_SHARE : agg == 1 ? 2.0f - AGG_SHARE : 1.0f;
                float tx = -nz, tz = nx;
                float vt = rvx * tx + rvz * tz;
                float dvt = clampf(vt, -SCRUB_REL * dt, SCRUB_REL * dt);
                float ax_ = (-jn * ima * nx + tx * wA * dvt) * fa, az_ = (-jn * ima * nz + tz * wA * dvt) * fa;
                float bx_ = (jn * imb * nx - tx * wB * dvt) * fb, bz_ = (jn * imb * nz - tz * wB * dvt) * fb;
                if (agg) {                                                /* the aggressor keeps pushing: the victim is driven along the normal */
                    float push = PUSH_ACC * dt;
                    if (agg == 1) { if (vbx * nx + vbz * nz < PUSH_CAP) { bx_ += nx * push; bz_ += nz * push; } }
                    else if (-(vax * nx + vaz * nz) < PUSH_CAP) { ax_ -= nx * push; az_ -= nz * push; }
                    /* a fresh sideways shove throws the victim: a one-off lateral kick, so a shove is felt and a wall is a few tenths away */
                    if (agg == 1) { bx_ += nx * kick_b; bz_ += nz * kick_b; } else { ax_ -= nx * kick_a; az_ -= nz * kick_a; }
                }
                if (ima > 0 && !wreck_a) {                                  /* a car that wrecks now keeps its speed: the tumble starts from it */
                    float ux = vax + ax_, uz = vaz + az_;
                    float spd = sqrtf(ux * ux + uz * uz);
                    float k = spd > 1.0f ? clampf(1.0f - SCRUB_BOTH * (agg == 1 ? 0.3f : 1.0f) * dt / spd, 0.0f, 1.0f) : 1.0f;
                    /* spin: a lateral push at the front or the rear swings the nose; the victim gets a bigger kick */
                    float lat = ax_ * box[i].rx + az_ * box[i].rz, lever = (px - A->pos.x) * box[i].fx + (pz - A->pos.z) * box[i].fz;
                    set_velocity(A, ux * k, uz * k, SPIN_GAIN * lat * clampf(lever / A->half_len, -1, 1) * (agg == 2 ? VICTIM_SPIN : 1.0f) + spin_extra_a);
                    move_car(A, -nx * pen * (imb > 0 ? wA : 1.0f) * fa, -nz * pen * (imb > 0 ? wA : 1.0f) * fa);
                }
                if (imb > 0 && !wreck_b) {
                    float ux = vbx + bx_, uz = vbz + bz_;
                    float spd = sqrtf(ux * ux + uz * uz);
                    float k = spd > 1.0f ? clampf(1.0f - SCRUB_BOTH * (agg == 2 ? 0.3f : 1.0f) * dt / spd, 0.0f, 1.0f) : 1.0f;
                    float lat = bx_ * box[j].rx + bz_ * box[j].rz, lever = (px - B->pos.x) * box[j].fx + (pz - B->pos.z) * box[j].fz;
                    set_velocity(B, ux * k, uz * k, SPIN_GAIN * lat * clampf(lever / B->half_len, -1, 1) * (agg == 1 ? VICTIM_SPIN : 1.0f) + spin_extra_b);
                    move_car(B, nx * pen * (ima > 0 ? wB : 1.0f) * fb, nz * pen * (ima > 0 ? wB : 1.0f) * fb);
                }
            }

            if (pend_loss[i] < 1.0f) { if (!wreck_a) A->speed *= pend_loss[i]; pend_loss[i] = 1.0f; }
            if (pend_loss[j] < 1.0f) { if (!wreck_b) B->speed *= pend_loss[j]; pend_loss[j] = 1.0f; }
            if (punt >= 0 && !(cs[punt].flags & BR_CF_WRECKED)) {
                cs[punt].speed *= 1.25f;                                      /* the tumble starts at 0.7 of it */
                br_crash_begin(punt, BR_WRECK_TRAFFIC, -1);
                res_n.punts++;
            }

            if (agg == 1) pushed_t[j] = 0; else if (agg == 2) pushed_t[i] = 0;
            if (agg) {                                                    /* a sideways shove: the victim loses its steering for a moment */
                int vi = agg == 1 ? j : i;
                float vf = fabsf(nx * box[vi].fx + nz * box[vi].fz);
                if (vf < 0.8f && closing > 0.3f) side_t[vi] = 0;
            }
            /* ---- records, events, risk, grudges */
            note(i, j, against_a, nx, nz, A, closing, rel_total, at, wreck_a, culprit_a, reason);
            note(j, i, against_b, -nx, -nz, B, closing, rel_total, at, wreck_b, culprit_b, reason);
            if (ta || tb) {
                BR_Contact *r = &last_c[ta ? j : i];
                BR_Car *T = ta ? A : B, *R = ta ? B : A;
                r->oncoming = (T->dir != R->dir) || (T->speed * R->speed < 0) ? 1 : 0;
                if (box[i].hx * box[j].hx + box[i].hz * box[j].hz < -0.3f) r->oncoming = 1;
            }
            if (first) br_event(EV_HIT_CAR, i, j, closing);
            br_crash_report_contact(i, j, closing, pg_v3(-nx, 0, -nz), pg_v3(px, 0.5f * (A->pos.y + B->pos.y), pz));
            if (pair_n[i][j] % 3 == 1 && !(ta || tb) && !(wa || wb)) {
                float tx = -nz, tz = nx;
                br_event(EV_CAR_RUB, i, j, fabsf(rvx * tx + rvz * tz));
            }
            if (is_racer(A) && is_racer(B) && !wa && !wb) {
                br_risk_contact(i, j, nx, nz, closing, dt);
                if (first && closing > 2.0f) { br_ai_notice_hit(i, j, closing); br_ai_notice_hit(j, i, closing); }
            }
            if (wreck_a) br_drive_wreck(i, culprit_a, reason, closing > 0 ? closing : rel_total);
            if (wreck_b) br_drive_wreck(j, culprit_b, reason, closing > 0 ? closing : rel_total);
        }
    }

    for (int i = 0; i < BR_MAX_CARS; i++) if (!(cs[i].flags & BR_CF_AIRBORNE)) clamp_cap(&cs[i]);

    if (shot_left > 0 && --shot_left == 0) pg_quit();

    {   /* the only damage cue: a thin wisp of smoke from the bonnet while the player's reserve is more than half full (it fades as it recovers) */
        const BR_Car *p = &cs[BR_PLAYER];
        float dm = dmg[BR_PLAYER];
        if (p->role == BR_ROLE_PLAYER && !(p->flags & (BR_CF_WRECKED | BR_CF_GHOST)) && dm > 0.5f && (pg_ticks() & 7) == 0) {
            float fx = sinf(p->yaw), fz = -cosf(p->yaw);
            br_fx_smoke(pg_v3(p->pos.x + fx * p->half_len * 0.6f, p->pos.y + 0.9f, p->pos.z + fz * p->half_len * 0.6f), pg_v3(0.0f, 1.5f, 0.0f),
                        0.7f + 0.5f * (dm - 0.5f), 1.1f, 0.18f + 0.5f * (dm - 0.5f));
        }
    }

    /* a shoved car that stays pinned to a wall while the push continues, or is pushed onto the verge, wrecks: credited to the pusher */
    for (int i = 0; i < BR_MAX_CARS; i++) {
        BR_Car *c = &cs[i];
        if (grace[i] > 0.0f) grace[i] -= dt;
        if (light_cd[i] > 0.0f) light_cd[i] -= dt;
        if (dmg[i] > 0.0f) { dmg[i] -= res_recover() * dt; if (dmg[i] < 0.0f) dmg[i] = 0.0f; }
        if (pushed_t[i] < 9.0f) pushed_t[i] += dt;
        if (side_t[i] < 9.0f) side_t[i] += dt;
        if (ooc_t[i] > 0.0f) ooc_t[i] -= dt;
        if (!is_racer(c) || (c->flags & (BR_CF_WRECKED | BR_CF_GHOST)) || br_drive_ghost(i)) { pin_t[i] = 0; if (c->flags & BR_CF_WRECKED) ooc_t[i] = 0; continue; }
        int shoved = c->last_hit_by >= 0 && c->last_hit_t < SHOVE_WALL_WINDOW && is_racer(&cs[c->last_hit_by]);
        int lost = ooc_t[i] > 0.0f;
        if (shoved && (c->flags & BR_CF_SCRAPING) && pushed_t[i] < 0.5f) { if (pin_t[i] <= 0.0f) funnel.pins++; pin_t[i] += dt; } else pin_t[i] = fmaxf(0.0f, pin_t[i] - dt);
        if (c->role == BR_ROLE_PLAYER) { pin_t[i] = 0; if (c->flags & BR_CF_ON_VERGE && (shoved || lost) && fabsf(c->speed) > 36.0f) { br_drive_wreck(i, lost && ooc_by[i] >= 0 ? ooc_by[i] : c->last_hit_by, BR_WRECK_OFFROAD, fabsf(c->speed)); } continue; }   /* the player is never pinned or spun out of the race: only a very fast launch off the road */
        if (shoved && pin_t[i] > PIN_TIME) { pin_t[i] = 0; funnel.pin_wreck++; br_drive_wreck(i, c->last_hit_by, BR_WRECK_WALL, 8.0f); continue; }
        if ((shoved || lost) && (c->flags & BR_CF_ON_VERGE) && fabsf(c->speed) > (lost ? 12.0f : VERGE_SHOVED_V)) { br_drive_wreck(i, lost && ooc_by[i] >= 0 ? ooc_by[i] : c->last_hit_by, BR_WRECK_OFFROAD, fabsf(c->speed)); if (lost) funnel.ooc_wreck++; continue; }
        if (lost && fabsf(c->speed) > 35.0f && fabsf(c->slip) > 0.55f) { funnel.spun++; funnel.ooc_wreck++; br_drive_wreck(i, ooc_by[i], BR_WRECK_WALL, fabsf(c->speed)); continue; }   /* spun out */
    }
}

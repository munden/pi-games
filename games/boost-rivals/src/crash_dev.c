/* crash_dev.c - developer trigger for the crash system (T4).  Nothing here runs for a player: every switch is an environment variable.
 *
 *   BR_CRASH=wall|traffic|oncoming|shunt|rival|land|stress     force that kind of wreck
 *       wall      the player is turned into the right-hand barrier at speed (the real wall detection decides)
 *       traffic   a dummy traffic car 55 m ahead in the player's lane at 22 m/s: the player drives into its tail (same direction)
 *       oncoming  a dummy traffic car comes straight at the player in the player's lane (head-on)
 *       shunt     a dummy rival alongside shoves the player into the right-hand barrier (credit goes to the rival)
 *       rival     a dummy rival 22 m ahead is shoved into the barrier BY the player: takedown, boost reward, slow-motion cutaway
 *       land      the player drops 1.8 m onto the road while drifting: a bad landing
 *       stress    every 2 s another kind of wreck on whichever car can take one (player, dummy rivals, dummy traffic)
 *   BR_CRASH_AT=tick   when to force it (default 150)      BR_CRASH_SPEED=m/s  player speed at that moment (default 55)
 *   BR_CRASH_MODE=rampage   3.0 s crash camera instead of 5.0 s
 *   BR_CRASH_LOG=1     one log line per phase change with ticks (for the timeline tables)
 * The dummy cars are driven kinematically along the track (they are not the real traffic or AI, which belong to T3).
 */
#include "crash_priv.h"

#include <stdlib.h>
#include <string.h>

enum { K_NONE, K_WALL, K_TRAFFIC, K_ONCOMING, K_SHUNT, K_RIVAL, K_LAND, K_STRESS };
#define NDUM 8
typedef struct { int idx; int kin; float s, d, speed; int dir; } Dummy;

static struct { int loaded, kind, at, log; float speed; } env;
static Dummy dum[NDUM];
static int fired, seq, last_state, last_cut, last_shot;
static float last_scale;

static void load_env(void)
{
    if (env.loaded) return;
    env.loaded = 1;
    const char *k = getenv("BR_CRASH");
    env.kind = K_NONE;
    if (k) {
        env.kind = !strcmp(k, "wall") ? K_WALL : !strcmp(k, "traffic") ? K_TRAFFIC : !strcmp(k, "oncoming") ? K_ONCOMING : !strcmp(k, "shunt") ? K_SHUNT
                 : !strcmp(k, "rival") ? K_RIVAL : !strcmp(k, "land") ? K_LAND : !strcmp(k, "stress") ? K_STRESS : K_NONE;
    }
    const char *a = getenv("BR_CRASH_AT"), *s = getenv("BR_CRASH_SPEED"), *m = getenv("BR_CRASH_MODE"), *l = getenv("BR_CRASH_LOG");
    env.at = a ? atoi(a) : 150;
    env.speed = s ? (float)atof(s) : 55.0f;
    env.log = l ? atoi(l) : 0;
    if (m && !strcmp(m, "rampage")) br_crash_set_mode(BR_CRASHMODE_RAMPAGE);
}

void crash_dev_init(void)
{
    load_env();
    memset(dum, 0, sizeof dum);
    fired = 0; seq = 0; last_state = 0; last_cut = 0; last_shot = 0; last_scale = 1.0f;
    for (int i = 0; i < NDUM; i++) dum[i].idx = -1;
}
void crash_dev_shutdown(void) {}

static Dummy *spawn(int role, float s, float d, float speed, int dir, float half_len)
{
    for (int i = 0; i < NDUM; i++) {
        if (dum[i].idx >= 0 && br_cars()[dum[i].idx].role != BR_ROLE_NONE) continue;
        int idx = br_car_alloc(role);
        if (idx < 0) return NULL;
        BR_Car *c = &br_cars()[idx];
        c->half_len = half_len; c->mass = half_len > 3.0f ? 3.0f : 1.0f;
        c->model = BR_MODEL_PLAYER;
        br_car_place(c, s, d, speed, dir);
        c->ai_i[7] = BR_DEV_DUMMY;
        c->ctl.throttle = 1.0f;
        dum[i] = (Dummy){ .idx = idx, .kin = 1, .s = s, .d = d, .speed = speed, .dir = dir };
        return &dum[i];
    }
    return NULL;
}

static void drive_dummies(void)
{
    float dt = br_dt();
    BR_Car *p = br_player();
    for (int i = 0; i < NDUM; i++) {
        if (dum[i].idx < 0) continue;
        BR_Car *c = &br_cars()[dum[i].idx];
        if (c->role == BR_ROLE_NONE) { dum[i].idx = -1; continue; }
        if (!dum[i].kin || (c->flags & BR_CF_WRECKED)) continue;
        dum[i].s += (float)dum[i].dir * dum[i].speed * dt;
        uint32_t keep = c->flags & (BR_CF_GHOST);
        br_car_place(c, dum[i].s, dum[i].d, dum[i].speed, dum[i].dir);
        c->flags |= keep; c->ctl.throttle = 1.0f;
        if (env.kind == K_STRESS) {                                   /* keep the dummies around the player */
            float rel = br_track_delta(p->s, br_track_wrap(dum[i].s));
            if (rel < -80.0f || rel > 260.0f) {
                int role = c->role;
                br_car_free(dum[i].idx); dum[i].idx = -1;
                float s = p->s + 90.0f + (float)(i * 23 % 70);
                int lane = i & 3;
                spawn(role, s, br_lane_centre(lane), role == BR_ROLE_TRAFFIC ? 24.0f : fmaxf(p->speed * 0.85f, 25.0f), br_lane_dir(lane), 2.3f);
            }
        }
    }
}

static void force_speed(BR_Car *p)
{
    if (p->speed < env.speed) p->speed = env.speed;
    p->boost_fx = 0;
}

static void log_phase(void)
{
    if (!env.log) return;
    int st = br_crash_state(), cut = br_crash_cutaway();
    float ts = br_timescale();
    unsigned long long t = (unsigned long long)pg_ticks();
    {
        const BR_Car *q = br_player();
        static int nanlogged;
        if (!nanlogged && (!isfinite(q->pos.x) || !isfinite(q->pos.z) || !isfinite(q->heading) || !isfinite(q->speed) || !isfinite(q->yaw))) {
            nanlogged = 1;
            pg_log("CRASHDEV tick %llu: NON-FINITE player pos=(%g %g %g) heading=%g yaw=%g speed=%g flags=%x state=%d", t, q->pos.x, q->pos.y, q->pos.z, q->heading, q->yaw, q->speed, (unsigned)q->flags, st);
        }
    }
    if (st != last_state) { pg_log("CRASHDEV tick %llu: state %d -> %d (timescale %.2f)", t, last_state, st, ts); last_state = st; }
    if (cut != last_cut) { pg_log("CRASHDEV tick %llu: cutaway %d -> %d", t, last_cut, cut); last_cut = cut; }
    if (fabsf(ts - last_scale) > 0.02f) { pg_log("CRASHDEV tick %llu: timescale %.2f -> %.2f  player at s=%.1f d=%.1f pos=(%.1f %.1f %.1f)", t, last_scale, ts, br_player()->s, br_player()->d, br_player()->pos.x, br_player()->pos.y, br_player()->pos.z); last_scale = ts; }
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->kind == EV_CRASH_CUT && e->a != last_shot) { pg_log("CRASHDEV tick %llu: camera cut -> shot %d", t, e->a); last_shot = e->a; }
        if (e->kind == EV_CRASH_START) pg_log("CRASHDEV tick %llu: crash start cause %d credit %d", t, (int)e->value, e->b);
        if (e->kind == EV_CRASH_END) pg_log("CRASHDEV tick %llu: respawn, consolation %d", t, (int)e->value);
        if (e->kind == EV_CUTAWAY_START) pg_log("CRASHDEV tick %llu: cutaway start (rival %d)", t, e->a);
        if (e->kind == EV_CUTAWAY_END) pg_log("CRASHDEV tick %llu: cutaway end", t);
        if (e->kind == EV_TAKEDOWN) pg_log("CRASHDEV tick %llu: takedown car %d by %d, %d points", t, e->b, e->a, (int)e->value);
        if (e->kind == EV_WRECK) pg_log("CRASHDEV tick %llu: EV_WRECK victim %d culprit %d reason %d", t, e->a, e->b, (int)e->value);
    }
}

static void turn_toward_wall(BR_Car *c, float angle, int side)
{
    BR_TrackPoint tp; br_track_at(c->s, &tp);
    float h = tp.yaw + (float)side * angle;
    c->heading = h; c->yaw = h; c->slip = 0;
}

static void fire(int kind, BR_Car *p)
{
    switch (kind) {
    case K_WALL:
        force_speed(p);
        turn_toward_wall(p, 0.75f, 1);
        break;
    case K_TRAFFIC:
        force_speed(p);
        spawn(BR_ROLE_TRAFFIC, p->s + 55.0f, p->d, 22.0f, 1, 2.4f);
        break;
    case K_ONCOMING:
        force_speed(p);
        spawn(BR_ROLE_TRAFFIC, p->s + 120.0f, p->d, 28.0f, -1, 2.4f);
        break;
    case K_SHUNT:
        force_speed(p);
        spawn(BR_ROLE_RIVAL, p->s - 1.0f, p->d - 3.6f, p->speed, 1, 2.2f);
        break;
    case K_RIVAL:
        force_speed(p);
        spawn(BR_ROLE_RIVAL, p->s + 22.0f, p->d, p->speed * 0.9f, 1, 2.2f);
        break;
    case K_LAND:
        /* a sloppy touchdown, reported through the same event the car model raises (the car model is not asked to fake a jump) */
        p->flags |= BR_CF_DRIFTING; p->slip = 0.5f; p->roll = 0.4f;
        if (p->speed < 30.0f) p->speed = 40.0f;
        if (getenv("BR_REPRO")) { p->flags |= BR_CF_AIRBORNE; p->vy = -9.0f; p->pos.y += 1.0f; }
        else br_event(EV_LAND, p->index, -1, 9.0f);
        break;
    default: break;
    }
}

void crash_dev_update(void)
{
    load_env();
    if (env.kind == K_NONE) return;
    BR_Car *p = br_player();
    uint64_t tick = pg_ticks();
    drive_dummies();
    log_phase();
    if (env.kind != K_STRESS) {
        if (!fired && (int)tick >= env.at && !(p->flags & BR_CF_WRECKED)) { fired = 1; fire(env.kind, p); seq = (env.kind == K_SHUNT || env.kind == K_RIVAL) ? 1 : 0; }
        /* second stage of the two-car scenes, 25 ticks after the set-up: the shove */
        if (fired && seq == 1 && (int)tick >= env.at + 25) {
            seq = 2;
            for (int i = 0; i < NDUM; i++) {
                if (dum[i].idx < 0) continue;
                BR_Car *c = &br_cars()[dum[i].idx];
                if (c->role != BR_ROLE_RIVAL) continue;
                PG_V3 n = pg_v3_norm(pg_v3_sub(p->pos, c->pos));
                if (env.kind == K_SHUNT) {
                    br_crash_report_contact(c->index, BR_PLAYER, 12.0f, n, p->pos);          /* the dummy shoves the player */
                    p->last_hit_by = c->index; p->last_hit_t = 0;                             /* what T3's contact code records for a real shove */
                    turn_toward_wall(p, 0.55f, 1);
                    p->speed = fmaxf(p->speed, env.speed);
                } else if (env.kind == K_RIVAL) {
                    br_crash_report_contact(BR_PLAYER, c->index, 12.0f, n, c->pos);          /* the player shoves the dummy */
                    c->last_hit_by = BR_PLAYER; c->last_hit_t = 0;
                    dum[i].kin = 0;                                                        /* the real car model carries it into the barrier */
                    turn_toward_wall(c, 0.6f, 1);
                    c->speed = p->speed * 0.9f;
                }
            }
        }
        return;
    }
    /* stress: every 120 ticks a different wreck, on whatever can take one */
    for (int i = 0; i < 2; i++) {                                       /* keep a few dummies alive around the player */
        int have = 0;
        for (int k = 0; k < NDUM; k++) if (dum[k].idx >= 0 && br_cars()[dum[k].idx].role == (i == 0 ? BR_ROLE_RIVAL : BR_ROLE_TRAFFIC)) have++;
        if ((i == 0 && have < 2) || (i == 1 && have < 3))
            spawn(i == 0 ? BR_ROLE_RIVAL : BR_ROLE_TRAFFIC, p->s + 60.0f + (float)(i * 40), br_lane_centre((seq + i) & 3), i == 0 ? fmaxf(p->speed * 0.9f, 28.0f) : 24.0f, i == 0 ? 1 : br_lane_dir((seq + i) & 3), 2.3f);
    }
    if ((int)tick >= env.at && ((int)tick - env.at) % 120 == 0) {
        int k = K_WALL + (seq % 6);
        seq++;
        int can_player = br_crash_state() == BR_CS_NONE && !(p->flags & (BR_CF_WRECKED | BR_CF_GHOST));
        if (can_player && k != K_SHUNT && k != K_RIVAL) { fire(k, p); }
        else {                                                           /* the player is busy: wreck a dummy instead */
            for (int i = 0; i < NDUM; i++) {
                if (dum[i].idx < 0) continue;
                BR_Car *c = &br_cars()[dum[i].idx];
                if (c->role == BR_ROLE_NONE || (c->flags & (BR_CF_WRECKED | BR_CF_GHOST))) continue;
                br_crash_begin(c->index, k == K_WALL ? BR_WRECK_WALL : k == K_LAND ? BR_WRECK_LANDING : k == K_SHUNT ? BR_WRECK_SHUNT : BR_WRECK_TRAFFIC,
                               (c->role == BR_ROLE_RIVAL && (k == K_RIVAL || k == K_SHUNT)) ? BR_PLAYER : -1);
                break;
            }
        }
    }
}

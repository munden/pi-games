/* drive_race.c - race bookkeeping and the life of a wreck on the T3 side: grid and rolling start, places, gaps at the lap line,
 * finish order, elimination, the wreck counter and its escalating values, crash penalty / wreck reward / penalty cancel,
 * respawn, ghost time, and the stand-in that keeps the game running while no crash module reacts to EV_WRECK.
 *
 * Wreck values (reference 5.3, 8.1): 150 for the first wreck, rising through the event.  Event 1 paid 6,050 for 9 wrecks; the
 * rule was not isolated.  Fit used: base(n) = 150 + 100 (n-1), capped at 1,500; nine wrecks pay 4,950 plus type bonuses
 * (streak, revenge, double, steered), which lands near the 6,050 read.  All of it is a GUESS inside the measured range. */
#include "ai_priv.h"

#include <string.h>

#define MAXLAP 12
#define GRID_ROW_GAP     10.0f        /* m between rows (2.3 car lengths: "rivals 1 to 3 car lengths ahead") */
#define GRID_LINE_GAP    8.0f         /* m from the front row to the lap line */
#define STREAK_WINDOW    12.0f        /* s between wrecks of one streak */
#define WRECK_VALUE_MAX  1500
#define STANDIN_RIVAL_S  2.4f         /* the rival wreck cutaway length (reference 7.5) */
#define GHOST_S          2.0f
#define RESPAWN_SPEED    15.0f        /* m/s used by the stand-in (54 km/h: the reference respawns at 50 to 55 mph... T4 passes its own) */

static struct {
    int   laps, nfinished;
    float clock;
    int   finish_place[BR_MAX_RACERS];
    float finish_time[BR_MAX_RACERS];
    int   eliminated[BR_MAX_RACERS];
    int   place[BR_MAX_RACERS], order[BR_MAX_RACERS], nord;
    float cross_t[BR_MAX_RACERS][MAXLAP + 2];
    int   last_lap[BR_MAX_RACERS];
    int   wreck_n[BR_MAX_RACERS], streak[BR_MAX_RACERS];
    float streak_t[BR_MAX_RACERS];
    int   last_wrecker_of[BR_MAX_RACERS];
    float odo_s[BR_MAX_CARS];                       /* where a rival last was when it was not wrecked (the odometer follows it, not the wreck's slide) */
    uint8_t reg[BR_MAX_CARS], standin[BR_MAX_CARS], we_ghost[BR_MAX_CARS];
    float reg_t[BR_MAX_CARS], ghost_t[BR_MAX_CARS];
    int   press_by[BR_MAX_CARS]; float press_t[BR_MAX_CARS], press_acc[BR_MAX_CARS];
    BR_WreckInfo last; int have_last;
} R;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int is_racer_idx(int i) { return i >= 0 && i < BR_MAX_RACERS && (br_cars()[i].role == BR_ROLE_PLAYER || br_cars()[i].role == BR_ROLE_RIVAL); }

void br_drive_contact_forget(int car);
void br_drive_risk_forget(int car);

void br_drive_car_reset(int i)
{
    if (i < 0 || i >= BR_MAX_CARS) return;
    R.reg[i] = 0; R.standin[i] = 0; R.we_ghost[i] = 0; R.reg_t[i] = 0; R.ghost_t[i] = 0; R.press_by[i] = -1; R.press_t[i] = 0; R.press_acc[i] = 0;
    if (i < BR_MAX_RACERS) {
        R.finish_place[i] = 0; R.finish_time[i] = 0; R.eliminated[i] = 0; R.last_lap[i] = 1; R.wreck_n[i] = 0; R.streak[i] = 0; R.streak_t[i] = 99.0f;
        R.last_wrecker_of[i] = -1; memset(R.cross_t[i], 0, sizeof R.cross_t[i]);
    }
    br_drive_contact_forget(i);
    br_drive_risk_forget(i);
}

/* ---------------------------------------------------------------- wreck values and queries */
int br_wreck_value(int n) { if (n < 1) n = 1; int v = 150 + 100 * (n - 1); return v > WRECK_VALUE_MAX ? WRECK_VALUE_MAX : v; }
int br_race_wrecks(int car) { return car >= 0 && car < BR_MAX_RACERS ? R.wreck_n[car] : 0; }
int br_race_next_wreck_value(int car) { return br_wreck_value(br_race_wrecks(car) + 1); }
int br_wreck_last(BR_WreckInfo *out) { if (!R.have_last) return 0; *out = R.last; return 1; }
int br_drive_ghost(int car) { return car >= 0 && car < BR_MAX_CARS && R.ghost_t[car] > 0; }
int br_drive_is_down(int car)
{
    if (car < 0 || car >= BR_MAX_CARS) return 0;
    return R.reg[car] || (br_cars()[car].flags & BR_CF_WRECKED) != 0;
}
int br_drive_standin(int car) { return car >= 0 && car < BR_MAX_CARS && R.standin[car]; }
float br_drive_wreck_t(int car) { return car >= 0 && car < BR_MAX_CARS && R.reg[car] ? R.reg_t[car] : -1.0f; }
int br_drive_pressure_by(int v) { return v >= 0 && v < BR_MAX_CARS && R.press_t[v] > 0 && R.press_acc[v] >= 1.0f ? R.press_by[v] : -1; }
void br_drive_pressure_note(int v, int by)
{
    if (v < 0 || v >= BR_MAX_CARS) return;
    if (R.press_by[v] != by) { R.press_by[v] = by; R.press_acc[v] = 0; }
    R.press_acc[v] += br_dt(); R.press_t[v] = 1.5f;
}

/* ---------------------------------------------------------------- wreck bookkeeping */
void br_drive_wreck(int v, int culprit, int reason, float rel_speed)
{
    BR_Car *cs = br_cars();
    if (!is_racer_idx(v) || R.reg[v] || R.ghost_t[v] > 0 || (cs[v].flags & BR_CF_GHOST)) return;
    if (culprit == v || (culprit >= 0 && !is_racer_idx(culprit))) culprit = -1;
    if ((reason == BR_WRECK_LANDING || reason == BR_WRECK_HIT_WRECK) && !br_contact_gate(v, culprit, reason, rel_speed)) return;   /* crash resilience */
    BR_Car *V = &cs[v];
    if (getenv("BR_WRECKLOG")) pg_log("WRECKLOG tick=%llu victim=%d culprit=%d reason=%d", (unsigned long long)pg_ticks(), v, culprit, reason);
    R.reg[v] = 1; R.reg_t[v] = 0; R.standin[v] = 0;
    BR_Stats *vs = br_stats_rw(v);
    vs->crashes++;
    br_risk_award_points(v, 2, reason == BR_WRECK_TRAFFIC ? 40 : 25);          /* the crash consolation, named by the crash type (reference 5.2) */
    br_boost_crash_penalty(V);
    br_risk_clear_car(v);

    BR_WreckInfo w; memset(&w, 0, sizeof w);
    w.victim = v; w.culprit = culprit; w.reason = reason; w.rel_speed = rel_speed; w.type = BR_WT_SELF;
    if (culprit >= 0) {
        BR_Car *C = &cs[culprit];
        int shoved = V->last_hit_by == culprit && V->last_hit_t < 3.0f;
        int steered = br_drive_is_down(culprit);
        R.streak[culprit] = R.streak_t[culprit] < STREAK_WINDOW ? R.streak[culprit] + 1 : 1;
        R.streak_t[culprit] = 0;
        int n = ++R.wreck_n[culprit];
        int bonus = 0;
        int type = reason == BR_WRECK_WALL ? BR_WT_WALL : reason == BR_WRECK_TRAFFIC ? BR_WT_TRAFFIC : BR_WT_PLAIN;
        if (!shoved && !steered) type = BR_WT_PRESSURE;
        if (R.streak[culprit] >= 2 && type != BR_WT_PRESSURE) { type = BR_WT_STREAK; bonus = 200 * (R.streak[culprit] - 1); }
        if (R.last_wrecker_of[culprit] == v) { type = BR_WT_REVENGE; bonus = 800; }
        if (steered) { type = BR_WT_STEERED; bonus = 1000; }
        if (type == BR_WT_PRESSURE) bonus = 100 * (n > 3 ? 3 : n);
        int value = br_wreck_value(n) + bonus;
        w.type = type; w.number = n; w.streak = R.streak[culprit]; w.value = value;
        BR_Stats *cstat = br_stats_rw(culprit);
        cstat->wrecks++; cstat->wrecks_by[reason & 3]++;
        if (R.streak[culprit] > cstat->best_streak) cstat->best_streak = R.streak[culprit];
        if (type == BR_WT_STEERED) cstat->wrecks_steered++;
        if (type == BR_WT_PRESSURE) cstat->wrecks_pressure++;
        if (type == BR_WT_REVENGE) cstat->wrecks_revenge++;
        br_risk_award_points(culprit, 3, value);
        if (steered) br_boost_penalty_cancel(C);                 /* steering the wreck into a rival cancels the bar penalty (reference 7.4): BEFORE the reward, which clears it */
        br_boost_wreck_reward(C);
        R.last_wrecker_of[v] = culprit;
        br_event(EV_TAKEDOWN, culprit, v, (float)value);
        br_ai_notice_wreck(v, culprit);
    }
    R.last = w; R.have_last = 1;
    br_event(EV_WRECK, v, culprit, (float)reason);
}

void br_drive_wreck_steered(int wreck_car, int rival)
{
    if (!is_racer_idx(rival) || !is_racer_idx(wreck_car)) return;
    br_drive_wreck(rival, wreck_car, BR_WRECK_SHUNT, 20.0f);
}

/* ---------------------------------------------------------------- respawn */
static int spot_free(const BR_Car *self, float s, float d)
{
    const BR_Car *cs = br_cars();
    PG_V3 w = br_track_world(s, d);                                           /* the candidate in world space: right on every strand */
    BR_TrackPoint tp; br_track_at(s, &tp);
    PG_V3 t = pg_v3_norm(pg_v3(tp.tan.x, 0, tp.tan.z)), rr = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
    for (int j = 0; j < BR_MAX_CARS; j++) {
        const BR_Car *o = &cs[j];
        if (o == self || o->role == BR_ROLE_NONE) continue;      /* ghosts count: cars respawned in the same tick must not stack */
        float dx = o->pos.x - w.x, dz = o->pos.z - w.z;
        if (fabsf(o->pos.y - w.y) > 3.2f) continue;               /* another level */
        float a = dx * t.x + dz * t.z, l = dx * rr.x + dz * rr.z;
        if (fabsf(a) < o->half_len + self->half_len + 6.0f && fabsf(l) < o->half_wid + self->half_wid + 0.8f) return 0;
    }
    return 1;
}

static float respawn_advance;                                                  /* a stuck racer is put back this many metres further on */
void br_drive_respawn(BR_Car *c, float speed);
void br_drive_respawn_ahead(BR_Car *c, float speed, float ahead) { respawn_advance = ahead; br_drive_respawn(c, speed); respawn_advance = 0.0f; }
void br_drive_respawn(BR_Car *c, float speed)
{
    int i = c->index;
    float d;
    float s = br_track_nearest_race(c->pos.x, c->pos.z, -1.0f, &d);                 /* a race strand only: never a cross street or a closed ramp */
    {
        float sr = geo_race_s(s);
        if (sr != s) { s = sr; d = 0.0f; }                                       /* it came to rest on a cross street / a closed ramp: back to the road the race uses */
        BR_RoadXS x; br_track_xs(s, &x);
        if (d < x.el - 0.5f || d > x.er + 0.5f) s = geo_advance(s, 40.0f);      /* left the road: come back a little further on */
    }
    s = geo_advance(s, respawn_advance);
    {   /* never inside a jump or a crossing; the spot is then checked lane by lane below */
        BR_Respawn rsp; br_track_respawn(s, &rsp);
        s = rsp.s;
        if (br_track_is_open()) { float fin = br_track_finish_s(); if (fin > 0 && br_track_strand(s) == 0 && s > fin - 30.0f) s = fin - 30.0f; }   /* not past the finish line */
    }
    float old_total = c->s_total, old_s = c->s;
    float use_d = 0, use_s = s;
    int found = 0;
    {   /* rampage: a wrecked rival comes back in reach of the player (ai_race.c) */
        float rs, rd, rsp;
        if (ai_race_rampage_respawn(c, &rs, &rd, &rsp))
            for (int k = 0; k < 6 && !found; k++) if (spot_free(c, rs + 16.0f * (float)k, rd)) { use_s = rs + 16.0f * (float)k; use_d = rd; speed = rsp; found = 1; }
    }
    for (int k = 0; k < 6 && !found; k++) {        /* the nearest free place in a lane that runs with the play direction, a little further back each time */
        float ss = geo_advance(s, -12.0f * (float)k);
        AiRoad rd; ai_road_at(ss, &rd);
        int used[AI_MAX_LANES] = { 0 };
        for (int pass = 0; pass < rd.n && !found; pass++) {
            int best = -1; float bd = 1e9f;
            for (int l = 0; l < rd.n; l++) if (rd.dir[l] > 0 && !used[l] && fabsf(rd.d[l] - d) < bd) { bd = fabsf(rd.d[l] - d); best = l; }
            if (best < 0) break;
            used[best] = 1;
            if (spot_free(c, ss, rd.d[best])) { use_s = ss; use_d = rd.d[best]; found = 1; }
        }
    }
    if (!found) { AiRoad rd; ai_road_at(s, &rd); int l = ai_lane_nearest(&rd, d, 1); use_s = s; use_d = l >= 0 ? rd.d[l] : 3.6f; }
    br_car_place(c, use_s, use_d, speed, 1);
    {   /* the odometer is re-derived from the position: a wreck's own travel is not in it, so adding a delta would make the car lose metres at every respawn */
        float pos = br_track_progress(use_s) - br_track_start_s();
        if (br_track_is_open()) c->s_total = pos;
        else {
            /* the odometer does not follow a rival's wreck sliding down the road (the wreck already costs its time out of the race): count the slide as travel,
             * or a rival that tumbled 300 m looks 300 m behind a player it is standing next to, and the pack falls apart */
            if (c->role == BR_ROLE_RIVAL) { float slide = geo_total_delta(R.odo_s[i], old_s); if (slide > 0.0f && slide < 400.0f) old_total += slide; }
            c->s_total = old_total + geo_total_delta(old_s, use_s);
        }          /* a loop keeps the established accounting: a wreck costs the metres it cost before */
    }
    if (getenv("BR_AIS_DBG3")) pg_log("RESP wr=%d odo=%.0f car %d old_s=%.0f old_tot=%.0f use_s=%.0f new_tot=%.0f adv=%.0f found=%d delta=%.0f", 0, R.odo_s[i], i, old_s, old_total, use_s, c->s_total, respawn_advance, found, geo_total_delta(old_s, use_s));
    c->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_DRIFTING | BR_CF_BOOSTING | BR_CF_AIRBORNE | BR_CF_SCRAPING | BR_CF_REVERSE | BR_CF_BRAKING);
    c->flags |= BR_CF_GHOST;
    memset(&c->ctl, 0, sizeof c->ctl);
    c->wreck_t = 0; c->boost_fx = 0;
    R.we_ghost[i] = 1; R.ghost_t[i] = GHOST_S;
    R.reg[i] = 0; R.standin[i] = 0; R.reg_t[i] = 0;
    br_risk_clear_car(i);
    br_contact_respawned(i);
    if (c->role == BR_ROLE_RIVAL) br_ai_respawned(i);
}

/* ---------------------------------------------------------------- lap line */
void br_drive_lap_done(BR_Car *c, float lap_time, int finish)
{
    (void)finish;
    br_stats_lap(c->index, lap_time);
}


/* ---------------------------------------------------------------- places */
static void rank(void)
{
    BR_Car *cs = br_cars();
    int n = 0; float key[BR_MAX_RACERS];
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        R.place[i] = 0;
        if ((cs[i].role != BR_ROLE_PLAYER && cs[i].role != BR_ROLE_RIVAL) || R.eliminated[i]) continue;
        float k = R.finish_place[i] ? 1.0e7f - (float)R.finish_place[i] : cs[i].s_total;
        int p = n++;
        while (p > 0 && key[p - 1] < k) { key[p] = key[p - 1]; R.order[p] = R.order[p - 1]; p--; }
        key[p] = k; R.order[p] = i;
    }
    R.nord = n;
    for (int p = 0; p < n; p++) R.place[R.order[p]] = p + 1;
}
int   br_race_count(void) { return R.nord; }
int   br_race_place(int car) { return car >= 0 && car < BR_MAX_RACERS ? R.place[car] : 0; }
int   br_race_car_at(int place) { return place >= 1 && place <= R.nord ? R.order[place - 1] : -1; }
int   br_race_finished(int car) { return car >= 0 && car < BR_MAX_RACERS ? R.finish_place[car] : 0; }
float br_race_finish_time(int car) { return car >= 0 && car < BR_MAX_RACERS ? R.finish_time[car] : 0.0f; }
float br_race_clock(void) { return R.clock; }
int   br_race_lap_count(void) { if (br_track_is_open()) return 1; return R.laps > 0 ? R.laps : BR_LAPS; }   /* a link route has no laps: one run from the start to the finish line */
int   br_race_eliminated(int car) { return car >= 0 && car < BR_MAX_RACERS ? R.eliminated[car] : 0; }

static float gap_between(int ahead, int behind)
{
    BR_Car *cs = br_cars();
    float ds = cs[ahead].s_total - cs[behind].s_total;
    float v = fmaxf(fabsf(cs[behind].speed), 15.0f);
    return ds > 0 ? ds / v : 0.0f;
}
float br_race_gap_ahead(int car)
{
    int p = br_race_place(car);
    if (p <= 1) return -1.0f;
    return gap_between(R.order[p - 2], car);
}
float br_race_gap_behind(int car)
{
    int p = br_race_place(car);
    if (p < 1 || p >= R.nord) return -1.0f;
    return gap_between(car, R.order[p]);
}

int br_race_eliminate_last(void)
{
    rank();
    for (int p = R.nord - 1; p >= 0; p--) {
        int i = R.order[p];
        if (R.finish_place[i]) continue;
        R.eliminated[i] = 1;
        ai_race_note_eliminated();
        br_event(EV_ELIMINATED, i, -1, (float)(p + 1));
        if (br_cars()[i].role == BR_ROLE_RIVAL) { br_ai_removed(i); br_car_free(i); R.eliminated[i] = 1; }
        rank();
        return i;
    }
    return -1;
}

/* ---------------------------------------------------------------- the tick */
static void lap_lines(void)
{
    BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_PLAYER && c->role != BR_ROLE_RIVAL) continue;
        if (c->lap > R.last_lap[i]) {
            int idx = c->lap - 1;                        /* number of line crossings so far */
            if (idx > MAXLAP + 1) idx = MAXLAP + 1;
            R.cross_t[i][idx] = R.clock;
            R.last_lap[i] = c->lap;
            if (c->lap > br_race_lap_count() && !R.finish_place[i]) { R.finish_place[i] = ++R.nfinished; R.finish_time[i] = R.clock; }
            if (i == BR_PLAYER) {                        /* the gap messages: whole seconds to the cars around us */
                int ahead = -1; float best = -1.0f;
                for (int j = 0; j < BR_MAX_RACERS; j++) {
                    if (j == i || R.cross_t[j][idx] <= 0 || R.cross_t[j][idx] > R.clock) continue;
                    if (R.cross_t[j][idx] >= R.clock - 0.0001f) continue;
                    if (R.cross_t[j][idx] > best) { best = R.cross_t[j][idx]; ahead = j; }
                }
                if (ahead >= 0) br_event(EV_GAP, i, ahead, R.clock - best);
                int p = R.place[i];
                if (p >= 1 && p < R.nord) br_event(EV_GAP, i, R.order[p], -gap_between(i, R.order[p]));
            }
        }
    }
}

void br_drive_tick(float dt)
{
    BR_Car *cs = br_cars();
    if (!br_crash_clock_paused()) R.clock += dt;                            /* the rival-wreck cutaway stops the race clock */
    for (int i = 0; i < BR_MAX_CARS; i++) {
        if (cs[i].role == BR_ROLE_NONE) continue;
        if (cs[i].last_hit_by >= 0) cs[i].last_hit_t += dt;
        if (!(cs[i].flags & BR_CF_WRECKED)) R.odo_s[i] = cs[i].s;
        if (R.press_t[i] > 0) { R.press_t[i] -= dt; if (R.press_t[i] <= 0) R.press_acc[i] = 0; }
        if (i < BR_MAX_RACERS) R.streak_t[i] += dt;
        if (R.ghost_t[i] > 0) { R.ghost_t[i] -= dt; if (R.ghost_t[i] <= 0) { R.ghost_t[i] = 0; if (R.we_ghost[i]) { cs[i].flags &= ~(uint32_t)BR_CF_GHOST; R.we_ghost[i] = 0; } } }
    }
    rank();
    br_contact_update(dt);
    br_risk_update(dt);
    lap_lines();
    rank();
    /* wrecks nobody reacted to: stand in */
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        if (!R.reg[i]) continue;
        BR_Car *c = &cs[i];
        R.reg_t[i] += dt;
        if (c->flags & BR_CF_WRECKED) {
            R.standin[i] = 0;
            if (R.reg_t[i] > 12.0f) br_drive_respawn(c, 15.0f);          /* safety net: nobody ever respawned it */
        } else if (R.reg_t[i] > 1.5f * dt) {
            if (!R.standin[i]) { R.standin[i] = 1; if (c->role == BR_ROLE_PLAYER) c->speed *= 0.35f; }    /* phase-1 behaviour: a hard speed loss */
            if (c->role == BR_ROLE_PLAYER) {
                if (R.reg_t[i] > 1.0f) { R.reg[i] = 0; R.standin[i] = 0; R.ghost_t[i] = 1.5f; c->flags |= BR_CF_GHOST; R.we_ghost[i] = 1; }
            } else if (R.reg_t[i] > STANDIN_RIVAL_S) br_drive_respawn(c, RESPAWN_SPEED);
        }
    }
}

/* ---------------------------------------------------------------- the grid */
void br_race_setup(int rivals, int laps, int player_place, float start_kmh)
{
    BR_Car *cs = br_cars();
    if (rivals < 0) rivals = 0;
    if (rivals > 7) rivals = 7;
    if (laps < 1) laps = 1;
    if (laps > MAXLAP) laps = MAXLAP;
    int n = rivals + 1;
    if (player_place < 1) player_place = 1;
    if (player_place > n) player_place = n;
    br_traffic_clear();
    for (int i = 1; i < BR_MAX_CARS; i++) if (cs[i].role == BR_ROLE_RIVAL) { br_ai_removed(i); br_car_free(i); }
    memset(&R, 0, sizeof R);
    for (int i = 0; i < BR_MAX_CARS; i++) { R.press_by[i] = -1; }
    for (int i = 0; i < BR_MAX_RACERS; i++) { R.last_wrecker_of[i] = -1; R.streak_t[i] = 99.0f; R.last_lap[i] = 1; }
    br_contact_reset(); br_risk_reset();
    ai_race_begin(rivals, br_car_class(br_player()));                          /* mode, difficulty and the order of the characters */
    R.laps = laps;
    ((BR_Game *)br_game())->laps_total = laps;                                 /* the HUD reads it from main.c's state */

    float L = br_track_length();
    float v = start_kmh / BR_KMH;
    BR_Car *P = br_player();
    float ps = br_dev_start_s();
    int prow = (player_place - 1) / 2;
    float start_s = br_track_start_s();                                    /* 0 on a loop; after the lead-in on a link route */
    float line_s = ps >= 0 ? ps + GRID_LINE_GAP + GRID_ROW_GAP * (float)prow : start_s;       /* BR_START: the grid is built around the player */
    if (br_track_is_open()) laps = 1;
    R.laps = laps; ((BR_Game *)br_game())->laps_total = laps;
    P->boost = 0; P->boost_cap = BR_BOOST_CAP0; P->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_GHOST); P->lap = 1; P->lap_time = 0;
    float sp = br_dev_start_speed();
    int ri = 0;
    BR_GridSlot slot[6];
    int nslot = br_track_grid(n, slot);                                    /* T2's rolling-start grid: slot 3 (the 4th) is where the player starts */
    for (int place = 1; place <= n; place++) {
        float off, d; int col = (place - 1) % 2;
        if (place <= nslot) { off = -br_track_delta(start_s, slot[place - 1].s); d = slot[place - 1].d; }
        else { off = GRID_LINE_GAP + GRID_ROW_GAP * (float)((place - 1) / 2); d = br_track_snap_lane(geo_advance(line_s, -off), br_lane_centre(col == 0 ? 1 : 0), 1); }   /* a 7th/8th car (dev only) */
        float s = geo_advance(line_s, -off);
        if (s < 1.0f && br_track_is_open()) s = 1.0f;
        BR_Car *c;
        if (place == player_place) c = P;
        else {
            ri++;
            int idx = br_ai_spawn(ri, br_car_class(P), s, d, v);
            if (idx < 0) continue;
            c = &cs[idx];
        }
        float speed = (c == P && sp >= 0) ? sp / BR_KMH : v;
        br_car_place(c, s, d, speed, 1);
        c->s_total = -off;
        c->lap = 1; c->lap_time = 0;
        R.last_lap[c->index] = 1;
    }
    (void)L;
}

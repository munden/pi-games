/* drive_risk.c - risk rewards: what the boost bar is fed by, how each risk is MEASURED, its star grades, its points, and the
 * statistics the results screen needs.
 *
 * Reference section 5: drift and oncoming-lane driving are measured as continuous distance, near misses and air as counts,
 * tailgating as time close behind a rival; every risk has three star grades and pays more per grade; ongoing risks show a
 * label with stars above the bar while they last, awards pop up in the middle.  The exact thresholds were not readable in the
 * video (reference 5.2 and open question 4): the grade thresholds, the points above 1 star and every boost fill rate below
 * are our own choices, marked GUESS.  Calibrated against the reference where it gives a number:
 *   - tailgating fills an x1 bar in about 3.5 s (0.28 unit/s);  drift 20 points at 1 star;  oncoming 75 points at 2 stars;
 *   - near miss 10 points;  air 10 points at 1 star and 50 at 2 stars;  ram 20;  rub 5 / 15;  overtake 100 into 3rd, 200 into 2nd;
 *   - with drift + oncoming + near misses together the bar refills about as fast as it burns (1 unit / 7 s = 0.14 unit/s).
 * Only the player's risks raise events (rivals earn bar and statistics silently). */
#include "br.h"
#include "drive_priv.h"

#include <string.h>

typedef struct {
    const char *name;
    float t[3];            /* grade thresholds: metres (drift, oncoming), seconds (tailgate, rub, air), count (near miss chain) */
    int   pts[3];          /* points of the award at grade 1, 2, 3 (a grade reached later pays the difference) */
    float fill;            /* bar units: per metre (drift, oncoming), per second (tailgate, rub, air), per star (near miss, ram, overtake) */
    int   cat;             /* points line: 0 driving skills, 1 aggressive driving */
    float grace;           /* s the risk may pause before it counts as ended */
    int   rw;              /* BR_RW_* reason for the bar */
} RiskDef;

static const RiskDef RD[BR_RISK_COUNT] = {
    /*                 name         thresholds           points            fill      cat  grace  reward reason      */
    [BR_RISK_DRIFT]    = { "DRIFT",     { 40, 110, 220 },     { 20, 60, 140 },    0.0010f, 0, 0.30f, BR_RW_DRIFT },       /* m; GUESS thresholds (reference: best drifts 148..230 m) */
    [BR_RISK_ONCOMING] = { "ONCOMING",  { 120, 300, 600 },    { 30, 75, 150 },    0.0010f, 0, 0.60f, BR_RW_ONCOMING },    /* m; 75 at 2 stars is the reference */
    [BR_RISK_NEAR_MISS]= { "NEAR MISS", { 1, 2, 4 },          { 10, 25, 50 },     0.060f,  0, 3.00f, BR_RW_NEAR_MISS },   /* chain count within 3 s; 10 is the reference */
    [BR_RISK_AIR]      = { "AIR",       { 0.25f, 0.6f, 1.2f },{ 10, 50, 120 },    0.100f,  0, 0.00f, BR_RW_AIR },         /* s; 10 / 50 at 1 / 2 stars is the reference */
    [BR_RISK_TAILGATE] = { "TAILGATE",  { 1.5f, 3.5f, 6.0f }, { 5, 10, 20 },      0.280f,  1, 0.35f, BR_RW_TAILGATE },    /* s; 5 / 10 and 3.5 s per unit are the reference */
    [BR_RISK_RAM]      = { "RAM",       { 1, 2, 3 },          { 20, 30, 50 },     0.100f,  1, 0.00f, BR_RW_RAM },         /* by closing speed < 5, < 10, faster; 20 is the reference */
    [BR_RISK_RUB]      = { "RUB",       { 0.4f, 1.2f, 2.5f }, { 5, 15, 30 },      0.050f,  1, 0.40f, BR_RW_RUB },         /* s of side contact; 5 / 15 is the reference */
    [BR_RISK_OVERTAKE] = { "OVERTAKE",  { 1, 2, 3 },          { 100, 200, 300 },  0.050f,  1, 0.00f, BR_RW_OVERTAKE },    /* by the place gained into; 100 / 200 are the reference */
};

/* geometry of the measured risks (GUESS except where the reference gives a hint) */
#define NM_GAP        1.2f      /* m edge-to-edge when passing: "within roughly half a car width of the player's side" (reference 6.2) */
#define NM_MIN_V      8.0f      /* m/s relative speed for a pass to count */
#define NM_WINDOW     2.0f      /* m beyond the two half-lengths in which the pass is tracked */
#define NM_CHAIN_T    3.0f      /* s between near misses of one chain */
#define HORN_GAP      2.2f      /* m edge gap at which a traffic car warns */
#define TAIL_GAP      9.0f      /* m bumper to bumper: "close behind a rival" */
#define TAIL_LAT      1.5f      /* m lateral offset */
#define TAIL_MIN_V    22.0f     /* m/s: both cars */
#define OT_MARGIN     1.5f      /* m of lead needed to flip the order of two cars */
#define OT_COOL       5.0f      /* s between awards for the same pair */
#define LIT_T         1.8f      /* s a count-type label stays lit */

typedef struct { float metric; int stars; float grace; float lit; } Trk;
static Trk       trk[BR_MAX_CARS][BR_RISK_COUNT];
static BR_Stats  stats[BR_MAX_CARS];
static float     nm_min[BR_MAX_CARS][BR_MAX_CARS];       /* racer x traffic: smallest edge gap during the pass in progress, > 90 = none */
static int8_t    nm_side[BR_MAX_CARS][BR_MAX_CARS];
static float     nm_vrel[BR_MAX_CARS][BR_MAX_CARS];
static float     nm_chain_t[BR_MAX_CARS];
static int       nm_chain[BR_MAX_CARS];
static uint8_t   signalled[BR_MAX_CARS];                 /* a traffic car has already honked / flashed */
static int8_t    ot_state[BR_MAX_CARS][BR_MAX_CARS];
static float     ot_cool[BR_MAX_CARS][BR_MAX_CARS];
static float     ram_cool[BR_MAX_CARS];
static uint8_t   rub_now[BR_MAX_CARS];
static int       tail_prev_sec[BR_MAX_CARS];

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int emit_for(int car) { return car == BR_PLAYER; }

const char *br_risk_name(int risk) { return risk >= 0 && risk < BR_RISK_COUNT ? RD[risk].name : ""; }
BR_Stats *br_stats_rw(int car) { return &stats[car < 0 || car >= BR_MAX_CARS ? 0 : car]; }
const BR_Stats *br_stats(int car) { return &stats[car < 0 || car >= BR_MAX_CARS ? 0 : car]; }
int br_stats_points(int car) { const BR_Stats *s = br_stats(car); return s->pts_wreck + s->pts_aggressive + s->pts_crash + s->pts_skill; }
int br_risk_stars(int car, int risk)
{
    if (car < 0 || car >= BR_MAX_CARS || risk < 0 || risk >= BR_RISK_COUNT) return 0;
    const Trk *t = &trk[car][risk];
    return (t->lit > 0 || t->metric > 0) ? t->stars : 0;
}
float br_risk_metric(int car, int risk)
{
    if (car < 0 || car >= BR_MAX_CARS || risk < 0 || risk >= BR_RISK_COUNT) return 0;
    return trk[car][risk].metric;
}

void br_stats_lap(int car, float lap_time)
{
    BR_Stats *s = br_stats_rw(car);
    if (lap_time > 5.0f && (s->best_lap <= 0 || lap_time < s->best_lap)) s->best_lap = lap_time;
}

void br_risk_award_points(int car, int category, int pts)
{
    BR_Stats *s = br_stats_rw(car);
    switch (category) { case 0: s->pts_skill += pts; break; case 1: s->pts_aggressive += pts; break; case 2: s->pts_crash += pts; break; default: s->pts_wreck += pts; break; }
}

void br_risk_reset(void)
{
    memset(trk, 0, sizeof trk); memset(stats, 0, sizeof stats); memset(nm_chain_t, 0, sizeof nm_chain_t); memset(nm_chain, 0, sizeof nm_chain);
    memset(signalled, 0, sizeof signalled); memset(ot_state, 0, sizeof ot_state); memset(ot_cool, 0, sizeof ot_cool);
    memset(ram_cool, 0, sizeof ram_cool); memset(rub_now, 0, sizeof rub_now); memset(tail_prev_sec, 0, sizeof tail_prev_sec);
    for (int i = 0; i < BR_MAX_CARS; i++) for (int j = 0; j < BR_MAX_CARS; j++) { nm_min[i][j] = 99.0f; nm_side[i][j] = 0; }
}

/* an award: points, popup event (player only), and the bar */
static void award(int car, int type, int stars, int total_pts, int delta_pts, float fill_units)
{
    BR_Stats *s = br_stats_rw(car);
    br_risk_award_points(car, RD[type].cat, delta_pts);
    (void)s;
    if (emit_for(car)) br_event(EV_RISK_AWARD, car, BR_RISK_B(type, stars), (float)total_pts);
    if (fill_units > 0) br_boost_add(&br_cars()[car], RD[type].rw, fill_units);
}

/* stop an ongoing risk of a car */
static void end_risk(int car, int type)
{
    Trk *t = &trk[car][type];
    BR_Stats *s = br_stats_rw(car);
    if (type == BR_RISK_DRIFT) { if (t->metric > s->longest_drift) s->longest_drift = t->metric; }
    else if (type == BR_RISK_ONCOMING) { if (t->metric > s->longest_oncoming) s->longest_oncoming = t->metric; }
    if (t->stars > 0 && emit_for(car)) br_event(EV_RISK_STAGE, car, type, 0);
    t->metric = 0; t->stars = 0; t->grace = 0;
}

/* one tick of a continuous risk (distance or time).  inc = metres or seconds this tick, fill = units fed this tick */
static void cont(int car, int type, int active, float inc, float dt)
{
    Trk *t = &trk[car][type];
    const RiskDef *d = &RD[type];
    BR_Stats *s = br_stats_rw(car);
    if (active) {
        t->grace = d->grace;
        t->metric += inc;
        if (type == BR_RISK_DRIFT) { s->drift_total += inc; if (t->metric > s->longest_drift) s->longest_drift = t->metric; }
        else if (type == BR_RISK_ONCOMING) { s->oncoming_total += inc; if (t->metric > s->longest_oncoming) s->longest_oncoming = t->metric; }
        else if (type == BR_RISK_TAILGATE) s->tailgate_total += inc;
        else if (type == BR_RISK_RUB) s->rub_total += inc;
        br_boost_add(&br_cars()[car], d->rw, d->fill * inc);
        int st = t->metric >= d->t[2] ? 3 : t->metric >= d->t[1] ? 2 : t->metric >= d->t[0] ? 1 : 0;
        if (st > t->stars) {
            int add = d->pts[st - 1] - (t->stars ? d->pts[t->stars - 1] : 0);
            t->stars = st;
            if (emit_for(car)) br_event(EV_RISK_STAGE, car, type, (float)st);
            award(car, type, st, d->pts[st - 1], add, 0.0f);
            if (type == BR_RISK_RUB) s->rubs++;
        }
    } else if (t->metric > 0 || t->stars > 0) {
        t->grace -= dt;
        if (t->grace <= 0) end_risk(car, type);
    }
}

/* count-type award with a fresh grade; the label stays lit for LIT_T */
static void count_award(int car, int type, int stars)
{
    const RiskDef *d = &RD[type];
    Trk *t = &trk[car][type];
    if (stars < 1) stars = 1;
    if (stars > 3) stars = 3;
    t->stars = stars; t->lit = LIT_T;
    if (emit_for(car)) br_event(EV_RISK_STAGE, car, type, (float)stars);
    award(car, type, stars, d->pts[stars - 1], d->pts[stars - 1], d->fill * (float)stars);
}

void br_risk_clear_car(int car)
{
    if (car < 0 || car >= BR_MAX_CARS) return;
    for (int r = 0; r < BR_RISK_COUNT; r++) if (trk[car][r].metric > 0 || trk[car][r].stars > 0) end_risk(car, r);
    for (int r = 0; r < BR_RISK_COUNT; r++) trk[car][r].lit = 0;
    nm_chain[car] = 0; nm_chain_t[car] = 0; rub_now[car] = 0; tail_prev_sec[car] = 0;
    for (int j = 0; j < BR_MAX_CARS; j++) { nm_min[car][j] = 99.0f; nm_side[car][j] = 0; ot_state[car][j] = 0; ot_state[j][car] = 0; }
}
void br_drive_risk_forget(int car)       /* slot reallocated / freed (also for traffic slots) */
{
    if (car < 0 || car >= BR_MAX_CARS) return;
    br_risk_clear_car(car);
    signalled[car] = 0;
    for (int i = 0; i < BR_MAX_CARS; i++) { nm_min[i][car] = 99.0f; nm_side[i][car] = 0; }
}

/* ---- from the contact code: a ram or a rub */
void br_risk_contact(int a, int b, float nx, float nz, float closing, float dt)
{
    BR_Car *A = &br_cars()[a], *B = &br_cars()[b];
    float fax = sinf(A->yaw), faz = -cosf(A->yaw), fbx = sinf(B->yaw), fbz = -cosf(B->yaw);
    float along_a = nx * fax + nz * faz;                 /* + : b lies in front of a */
    float along_b = -(nx * fbx + nz * fbz);              /* + : a lies in front of b */
    (void)dt;
    if (along_a > 0.75f && A->speed > B->speed + 1.0f && ram_cool[a] <= 0) {
        ram_cool[a] = 1.5f; br_stats_rw(a)->rams++;
        count_award(a, BR_RISK_RAM, closing < 5.0f ? 1 : closing < 10.0f ? 2 : 3);
    } else if (along_b > 0.75f && B->speed > A->speed + 1.0f && ram_cool[b] <= 0) {
        ram_cool[b] = 1.5f; br_stats_rw(b)->rams++;
        count_award(b, BR_RISK_RAM, closing < 5.0f ? 1 : closing < 10.0f ? 2 : 3);
    } else if (fabsf(along_a) < 0.65f) {
        rub_now[a] = 1; rub_now[b] = 1;
    }
}

void br_risk_overtake(int car, int passed, int place)
{
    br_stats_rw(car)->overtakes++;
    int stars = place >= 3 ? 1 : place == 2 ? 2 : 3;
    int pts = place >= 4 ? 50 : place == 3 ? 100 : place == 2 ? 200 : 300;
    Trk *t = &trk[car][BR_RISK_OVERTAKE];
    t->stars = stars; t->lit = LIT_T;
    if (emit_for(car)) { br_event(EV_RISK_STAGE, car, BR_RISK_OVERTAKE, (float)stars); br_event(EV_OVERTAKE, car, passed, (float)place); }
    else if (passed == BR_PLAYER) br_event(EV_OVERTAKE, car, passed, (float)place);
    award(car, BR_RISK_OVERTAKE, stars, pts, pts, RD[BR_RISK_OVERTAKE].fill * (float)stars);
}

/* ---------------------------------------------------------------- the per-tick scan */
static void scan_traffic(BR_Car *R, float dt)
{
    BR_Car *cs = br_cars();
    int ri = R->index;
    float sy = sinf(R->yaw), cy = cosf(R->yaw);
    float fx = sy, fz = -cy, rx = cy, rz = sy;
    for (int j = 8; j < BR_MAX_CARS; j++) {
        BR_Car *T = &cs[j];
        if (T->role != BR_ROLE_TRAFFIC) { nm_min[ri][j] = 99.0f; continue; }
        float dx = T->pos.x - R->pos.x, dz = T->pos.z - R->pos.z;
        if (fabsf(T->pos.y - R->pos.y) > 3.0f && dx * dx + dz * dz < 2500.0f) { nm_min[ri][j] = 99.0f; continue; }     /* a road over or under this one: not a near miss */
        if (T->dir != R->dir && br_track_strand(T->s) == br_track_strand(R->s) && br_track_barrier_between(R->s)) { nm_min[ri][j] = 99.0f; continue; }   /* across a median barrier */
        float lx = dx * fx + dz * fz, ly = dx * rx + dz * rz;
        float win = R->half_len + T->half_len + NM_WINDOW;
        float gap = fabsf(ly) - R->half_wid - T->half_wid;
        float vx = R->speed * sinf(R->heading) - T->speed * sinf(T->heading), vz = -R->speed * cosf(R->heading) + T->speed * cosf(T->heading);
        float vrel = sqrtf(vx * vx + vz * vz);
        int inside = fabsf(lx) < win && fabsf(ly) < 6.0f;
        if (inside) {
            if (nm_min[ri][j] > 90.0f) { nm_side[ri][j] = lx >= 0 ? 1 : -1; nm_vrel[ri][j] = vrel; }
            if (gap < nm_min[ri][j]) nm_min[ri][j] = gap;
            if (vrel > nm_vrel[ri][j]) nm_vrel[ri][j] = vrel;
        } else if (nm_min[ri][j] < 90.0f) {
            int passed = (lx >= 0 ? 1 : -1) != nm_side[ri][j];
            float mg = nm_min[ri][j];
            nm_min[ri][j] = 99.0f;
            if (passed && mg > 0.03f && mg <= NM_GAP && nm_vrel[ri][j] >= NM_MIN_V && !(R->flags & (BR_CF_WRECKED | BR_CF_GHOST))) {
                nm_chain[ri] = nm_chain_t[ri] > 0 ? nm_chain[ri] + 1 : 1;
                nm_chain_t[ri] = NM_CHAIN_T;
                br_stats_rw(ri)->near_misses++;
                br_event(EV_NEAR_MISS, ri, j, mg);
                count_award(ri, BR_RISK_NEAR_MISS, nm_chain[ri] >= 4 ? 3 : nm_chain[ri] >= 2 ? 2 : 1);
            }
        }
        /* a traffic car warns the player when about to be brushed */
        if (ri == BR_PLAYER && !signalled[j] && lx > 6.0f && lx < 60.0f && gap < HORN_GAP && vrel > 12.0f && !(R->flags & BR_CF_GHOST)) {
            int oncoming = (T->dir != R->dir);
            if ((oncoming && lx < 60.0f) || (!oncoming && lx < 40.0f && R->speed > T->speed + 8.0f)) {
                signalled[j] = 1;
                br_event(oncoming ? EV_FLASH : EV_HORN, j, ri, gap);
            }
        }
    }
    (void)dt;
}

static void scan_tailgate(BR_Car *R, float dt)
{
    BR_Car *cs = br_cars();
    int ri = R->index, best = -1; float bgap = 1e9f;
    if (!(R->flags & (BR_CF_AIRBORNE)) && R->speed > TAIL_MIN_V)
        for (int j = 0; j < BR_MAX_RACERS; j++) {
            BR_Car *Q = &cs[j];
            if (j == ri || (Q->role != BR_ROLE_PLAYER && Q->role != BR_ROLE_RIVAL) || (Q->flags & (BR_CF_WRECKED | BR_CF_GHOST)) || Q->speed < TAIL_MIN_V) continue;
            float ahead, lat;
            if (!geo_rel(R, Q, &ahead, &lat)) continue;                          /* strand and level aware: a car on a branch or another deck is not ahead of me */
            float gap = ahead - R->half_len - Q->half_len;
            if (gap > 0 && gap < TAIL_GAP && fabsf(lat) < TAIL_LAT && gap < bgap) { bgap = gap; best = j; }
        }
    int active = best >= 0;
    Trk *t = &trk[ri][BR_RISK_TAILGATE];
    cont(ri, BR_RISK_TAILGATE, active, dt, dt);
    if (active) {
        br_drive_pressure_note(best, ri);
        int sec = (int)t->metric;
        if (sec > tail_prev_sec[ri]) { tail_prev_sec[ri] = sec; br_event(EV_TAILGATE, ri, best, t->metric); }
    } else if (t->metric <= 0) tail_prev_sec[ri] = 0;
}

static void scan_overtakes(float dt)
{
    BR_Car *cs = br_cars();
    for (int a = 0; a < BR_MAX_RACERS; a++) {
        if (cs[a].role != BR_ROLE_PLAYER && cs[a].role != BR_ROLE_RIVAL) continue;
        for (int b = a + 1; b < BR_MAX_RACERS; b++) {
            if (cs[b].role != BR_ROLE_PLAYER && cs[b].role != BR_ROLE_RIVAL) continue;
            if (ot_cool[a][b] > 0) ot_cool[a][b] -= dt;
            if ((cs[a].flags | cs[b].flags) & BR_CF_WRECKED) { ot_state[a][b] = 0; continue; }
            if (br_drive_ghost(a) || br_drive_ghost(b)) { ot_state[a][b] = 0; continue; }
            float d = cs[a].s_total - cs[b].s_total;
            int8_t st = ot_state[a][b];
            if (st == 0) { ot_state[a][b] = d >= 0 ? 1 : -1; continue; }
            if (st > 0 && d < -OT_MARGIN) { ot_state[a][b] = -1; if (ot_cool[a][b] <= 0) { ot_cool[a][b] = OT_COOL; br_risk_overtake(b, a, br_race_place(b)); } }
            else if (st < 0 && d > OT_MARGIN) { ot_state[a][b] = 1; if (ot_cool[a][b] <= 0) { ot_cool[a][b] = OT_COOL; br_risk_overtake(a, b, br_race_place(a)); } }
        }
    }
}

void br_risk_update(float dt)
{
    BR_Car *cs = br_cars();
    /* air: counted at the landing */
    for (int e = 0; e < br_event_count(); e++) {
        const BR_Event *ev = &br_events()[e];
        if (ev->kind != EV_AIR || ev->a < 0 || ev->a >= BR_MAX_RACERS) continue;
        BR_Car *c = &cs[ev->a];
        if (c->role != BR_ROLE_PLAYER && c->role != BR_ROLE_RIVAL) continue;
        BR_Stats *s = br_stats_rw(c->index);
        s->airs++; s->air_total += ev->value;
        count_award(c->index, BR_RISK_AIR, ev->value >= RD[BR_RISK_AIR].t[2] ? 3 : ev->value >= RD[BR_RISK_AIR].t[1] ? 2 : 1);
        trk[c->index][BR_RISK_AIR].metric = ev->value;
    }
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_PLAYER && c->role != BR_ROLE_RIVAL) { rub_now[i] = 0; continue; }
        if (ram_cool[i] > 0) ram_cool[i] -= dt;
        if (nm_chain_t[i] > 0) { nm_chain_t[i] -= dt; if (nm_chain_t[i] <= 0) nm_chain[i] = 0; }
        for (int r = 0; r < BR_RISK_COUNT; r++) if (trk[i][r].lit > 0) { trk[i][r].lit -= dt; if (trk[i][r].lit <= 0) { trk[i][r].lit = 0; if (r == BR_RISK_NEAR_MISS || r == BR_RISK_AIR || r == BR_RISK_RAM || r == BR_RISK_OVERTAKE) { trk[i][r].stars = 0; trk[i][r].metric = 0; if (emit_for(i)) br_event(EV_RISK_STAGE, i, r, 0.0f); } } }
        if (c->flags & BR_CF_WRECKED) {          /* a wreck ends everything at once */
            for (int r = 0; r < BR_RISK_COUNT; r++) if (trk[i][r].metric > 0 || trk[i][r].stars > 0) end_risk(i, r);
            rub_now[i] = 0;
            continue;
        }
        float au = fabsf(c->speed), ds = au * dt;
        int air = (c->flags & BR_CF_AIRBORNE) != 0;
        int drift = (c->flags & BR_CF_DRIFTING) && c->drift_time > 0.15f && fabsf(c->slip) > 0.10f && au > 20.0f && !air;
        cont(i, BR_RISK_DRIFT, drift, ds, dt);
        cont(i, BR_RISK_ONCOMING, (c->flags & BR_CF_ONCOMING) != 0, ds, dt);
        cont(i, BR_RISK_RUB, rub_now[i], dt, dt);
        rub_now[i] = 0;
        if (air && c->air_time > 0.25f) br_boost_add(c, BR_RW_AIR, RD[BR_RISK_AIR].fill * dt);
        scan_tailgate(c, dt);
        scan_traffic(c, dt);
    }
    scan_overtakes(dt);
}

/* traffic_cross.c - cross traffic at junctions.
 *
 * A junction is a cross street over the spine (br_junction_*).  Its signal cycles route green / amber / cross green / amber; the racers do not
 * obey it (this is a race) but the cross traffic does: it stands at the stop line until the cross street has green.  When the cross street
 * turns green a BURST of 2 to 4 vehicles is released, one every 1 to 2 s, from the far ends of the cross street.  Rules that keep it fair:
 *   - a vehicle is only released if every racer approaching the junction either gets through before the vehicle reaches the road (with a 2.5 s margin
 *     on a pessimistic arrival time) or arrives clearly after it has left (2 s margin on an optimistic one); otherwise the release waits;
 *   - the vehicles are ordinary traffic cars: they appear in the racers' perception (ai_gather) with their real velocity, are wreckable, and can be
 *     seen for the whole length of the cross street (up to the draw distance);
 *   - "junction fairness": a vehicle that enters the conflict zone while a racer is less than 2.2 s from the junction is counted as unfair (the stats
 *     harness requires 0).
 * The vehicle drives on its own path (br_junction_paths): a lateral offset on the cross strand, and brakes for a vehicle or a wreck ahead. */
#include "ai_priv.h"

#define MAXJ 8
/* slots of BR_Car.ai / ai_i that a cross vehicle uses (they mirror traffic.c: ai_i[3] = TI_CROSS, ai[0] = T_CRUISE, ai[5] = T_VNOW; ai_i[2] is the
 * indicator, which a cross vehicle never shows, so the junction and the path live in ai_i[5] and ai_i[6]) */
#define XI_CROSS 3
#define XI_JUNC 5
#define XI_PATH 6
#define XA_CRUISE 0
#define XA_VNOW 5
#define XA_ENTERED 15

static float tnow;
static BR_CrossStats CS;
static struct { int cycle; int left; float next_t; } JS[MAXJ];

void  traffic_cross_clock(float t) { tnow = t; }
void  br_traffic_cross_stats(BR_CrossStats *out) { *out = CS; }
void  br_traffic_cross_stats_reset(void) { memset(&CS, 0, sizeof CS); for (int i = 0; i < MAXJ; i++) { JS[i].cycle = -1; JS[i].left = 0; JS[i].next_t = 0; } }
int   traffic_make_car(float s, float d, float v, int dir, int vc_hint, int cross);

static int is_racer(const BR_Car *r) { return (r->role == BR_ROLE_PLAYER || r->role == BR_ROLE_RIVAL) && !(r->flags & BR_CF_WRECKED); }

/* may a vehicle on path p be released now?  (timing of every racer on its way to the junction) */
static int release_ok(const BR_Junction *J, const BR_XPath *p)
{
    const float vx = 13.0f;
    float near_s = p->dir > 0 ? J->conflict_a : J->conflict_b, far_s = p->dir > 0 ? J->conflict_b : J->conflict_a;
    float t_enter = fabsf(near_s - p->s_enter) / vx + 0.5f, t_exit = (fabsf(far_s - p->s_enter) + 6.0f) / vx + 0.5f;
    const BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        const BR_Car *r = &cs[i];
        if (!is_racer(r)) continue;
        float dist = br_track_pdelta(r->s, J->s);
        if (dist < -40.0f || dist > 1300.0f) continue;
        if (dist < 25.0f) return 0;                                  /* in the junction right now */
        float v = fmaxf(r->speed, 20.0f);
        float eta_hi = dist / fmaxf(v * 0.8f, 12.0f), eta_lo = dist / (v * 1.25f + 8.0f);
        if (eta_hi < t_enter - 2.5f) continue;                       /* through before the vehicle reaches the road */
        if (eta_lo > t_exit + 2.0f) continue;                        /* arrives after it has cleared */
        return 0;
    }
    return 1;
}

int traffic_cross_spawn(float s_player)
{
    (void)s_player;
    if (br_track_rules()->junction_free) return -1;
    int nj = br_junction_count();
    if (nj > MAXJ) nj = MAXJ;
    const BR_Car *cs = br_cars();
    int made = -1;
    for (int j = 0; j < nj; j++) {
        BR_Junction J;
        if (!br_junction(j, &J) || J.cycle < 5.0f) continue;
        /* only where someone can see it: a racer within 1300 m before or 120 m after */
        int near = 0;
        for (int i = 0; i < BR_MAX_RACERS; i++) if (is_racer(&cs[i])) { float dd = br_track_pdelta(cs[i].s, J.s); if (dd > -120.0f && dd < 1300.0f) { near = 1; break; } }
        if (!near) { JS[j].left = 0; continue; }
        int sig = br_junction_signal(j, tnow);
        int cyc = (int)(tnow / J.cycle);
        if (sig == 2 && JS[j].cycle != cyc) { JS[j].cycle = cyc; JS[j].left = 2 + pg_rand_int(0, 2); JS[j].next_t = tnow; }
        if (sig != 2 && sig != 3) JS[j].left = 0;
        if (JS[j].left <= 0 || tnow < JS[j].next_t) continue;
        BR_XPath paths[8];
        int np = br_junction_paths(j, paths, 8);
        if (np <= 0) { JS[j].left = 0; continue; }
        const BR_XPath *p = &paths[pg_rand_int(0, np - 1)];
        if (!release_ok(&J, p)) { JS[j].next_t = tnow + 0.4f; continue; }
        /* the entry must be empty */
        int clear = 1;
        for (int i = 8; i < BR_MAX_CARS; i++) if (cs[i].role == BR_ROLE_TRAFFIC && cs[i].ai_i[XI_CROSS] && br_track_strand(cs[i].s) == p->strand && fabsf(cs[i].s - p->s_enter) < 22.0f) clear = 0;
        if (!clear) { JS[j].next_t = tnow + 0.5f; continue; }
        static const int VC[4] = { BR_VEH_SMALL, BR_VEH_ESTATE, BR_VEH_VAN, BR_VEH_PICKUP };
        int idx = traffic_make_car(p->s_enter, p->d, 11.0f, p->dir, VC[pg_rand_int(0, 3)], 1);
        if (idx < 0) { JS[j].next_t = tnow + 1.0f; continue; }
        BR_Car *c = &br_cars()[idx];
        c->ai_i[XI_JUNC] = j;
        c->ai_i[XI_PATH] = (int)(p - paths);
        c->ai[XA_CRUISE] = pg_rand_range(12.0f, 15.0f);
        c->ai[XA_VNOW] = 11.0f;
        c->ai[XA_ENTERED] = 0.0f;                                    /* entered the conflict zone? */
        CS.spawned++; JS[j].left--; JS[j].next_t = tnow + pg_rand_range(0.9f, 1.8f);
        made = idx;
    }
    return made;
}

void traffic_cross_step(BR_Car *c, float dt)
{
    int j = c->ai_i[XI_JUNC];
    BR_Junction J;
    BR_XPath paths[8];
    if (j < 0 || j >= br_junction_count() || !br_junction(j, &J)) { br_car_free(c->index); return; }
    int np = br_junction_paths(j, paths, 8);
    int pi = c->ai_i[XI_PATH];
    if (pi < 0 || pi >= np) { br_car_free(c->index); return; }
    const BR_XPath *p = &paths[pi];
    float dir = (float)p->dir;
    const BR_Car *cs = br_cars();
    int sig = br_junction_signal(j, tnow);
    float v = c->ai[XA_VNOW], vt = c->ai[XA_CRUISE];
    float stop = p->dir > 0 ? J.stop_a : J.stop_b;
    float to_stop = (stop - c->s) * dir - c->half_len;               /* + = the stop line is still ahead of the nose */
    float conf_in = p->dir > 0 ? J.conflict_a : J.conflict_b;
    if (to_stop > -1.0f && !c->ai[XA_ENTERED]) {
        int go = sig == 2 || (sig == 3 && to_stop < v * 1.2f);
        if (!go) vt = fminf(vt, sqrtf(2.0f * 3.5f * fmaxf(to_stop - 1.0f, 0.0f)));
    }
    /* a vehicle or wreck ahead on the same path */
    for (int i = 0; i < BR_MAX_CARS; i++) {
        const BR_Car *o = &cs[i];
        if (o == c || o->role == BR_ROLE_NONE) continue;
        if (br_track_strand(o->s) != p->strand || fabsf(o->d - p->d) > 1.6f) continue;
        float ahead = (o->s - c->s) * dir;
        if (ahead <= 0) continue;
        float gap = ahead - o->half_len - c->half_len;
        float vo = (o->flags & BR_CF_WRECKED) ? 0.0f : fmaxf(o->speed, 0.0f);
        if (gap < 40.0f) vt = fminf(vt, vo + sqrtf(2.0f * 5.0f * fmaxf(gap - 6.0f, 0.0f)) * 0.5f);
        if (gap < 6.0f) vt = fminf(vt, vo * 0.9f);
    }
    float dv = vt - v; v += dv > 0 ? fminf(dv, 3.0f * dt) : fmaxf(dv, -8.0f * dt);
    if (v < 0) v = 0;
    c->ai[XA_VNOW] = v;
    c->s += dir * v * dt;
    /* fairness audit: entering the conflict zone while a racer is about to arrive */
    if (!c->ai[XA_ENTERED] && (c->s - conf_in) * dir >= 0) {
        c->ai[XA_ENTERED] = 1;
        for (int i = 0; i < BR_MAX_RACERS; i++) {
            const BR_Car *r = &cs[i];
            if (!is_racer(r)) continue;
            float dist = br_track_pdelta(r->s, J.s);
            if (dist > 0 && dist / fmaxf(r->speed, 8.0f) < 2.2f) { CS.unfair++; break; }
        }
    }
    if ((c->s - p->s_exit) * dir >= 0) { CS.passed++; br_car_free(c->index); return; }
    BR_TrackPoint tp;
    br_track_at(c->s, &tp);
    c->d = p->d; c->dir = p->dir; c->speed = v;
    c->pos = br_track_world(c->s, p->d);
    float yaw = tp.yaw + (p->dir < 0 ? PG_PI : 0.0f);
    c->heading = yaw; c->yaw = yaw; c->slip = 0; c->yaw_rate = 0;
    c->pitch = atanf(tp.slope * dir); c->roll = -tp.bank * 0.9f * dir;
    c->wheel_rot += v / 0.34f * dt;
    if (dv < -2.0f * dt) c->flags |= BR_CF_BRAKING; else c->flags &= ~(uint32_t)BR_CF_BRAKING;
}

/* after the contacts of the tick: collisions between a cross vehicle and a racer */
void traffic_cross_account_events(void)
{
    const BR_Car *cs = br_cars();
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->kind != EV_HIT_CAR) continue;
        const BR_Car *A = &cs[e->a], *B = &cs[e->b];
        if ((A->role == BR_ROLE_TRAFFIC && A->ai_i[XI_CROSS] && is_racer(B)) || (B->role == BR_ROLE_TRAFFIC && B->ai_i[XI_CROSS] && is_racer(A))) CS.racer_hits++;
    }
}

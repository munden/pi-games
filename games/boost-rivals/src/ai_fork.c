/* ai_fork.c - forks and merges for the computer drivers (rivals and the autopilot).
 *
 * The engine's branches leave the spine on the right of the direction of play and rejoin it further on.  A driver on the spine decides
 * ONCE per fork (when the fork first comes within reach) whether to take the branch.  The decision follows the character (risk, a taste for
 * the shorter way) and the profile speeds of both ways; a developer or an event can force it (br_ai_set_fork_policy).  A branch that is
 * closed to racing (a reversed route turns it into a wrong-way ramp) is never taken.
 *
 * Once committed, everything the driver looks ahead at (the speed profile, the road extents, the pursuit point) is read along ITS path:
 * the spine up to the gore, then the branch, then the spine again past the merge (ai_look).  br_track_route_prefer() is never used for
 * this: it is one global flag and would corrupt every other car's queries.  The car changes strand by itself when the road under it does
 * (br_track_nearest); the plan keeps the lateral goal in the frame of the strand that the lookahead point lies on.
 *
 * ai_fork_speed_cap() carries the braking of the next piece of road back over the joint: the per-strand tables only brake inside their
 * own strand, so a sharp bend right after a gore (or after a merge) would be entered too fast without it. */
#include "ai_priv.h"

static int g_policy = -1;                       /* -1 by character, 0 never take a branch, 1 always */
void br_ai_set_fork_policy(int p) { g_policy = p < 0 ? -1 : p ? 1 : 0; }
int  br_ai_fork_policy(void) { return g_policy; }
static int g_taken;
int  br_ai_forks_taken(void) { return g_taken; }

void ai_fork_reset(AiDriver *d)
{
    for (int i = 0; i < AI_FORK_MAX; i++) d->fork_pick[i] = -1;
    d->fork_on = 0;
}

/* average profile speed over a stretch of one strand, a handful of samples */
static float avg_speed(int cls, float s0, float len)
{
    float sum = 0;
    for (int i = 0; i < 8; i++) sum += br_line_speed(cls, s0 + len * ((float)i + 0.5f) / 8.0f);
    return sum / 8.0f;
}

static int decide(const BR_Car *c, const AiDriver *d, const BR_Branch *b)
{
    if (b->closed_race || b->len < 20.0f || b->lanes < 1) return 0;
    if (g_policy >= 0) return g_policy;
    int cls = br_car_class(c);
    float span = b->s_to - b->s_from;
    if (span < 20.0f) return 0;
    float tb = b->len / fmaxf(avg_speed(cls, b->s_enter, b->len), 12.0f);
    float ts = span / fmaxf(avg_speed(cls, b->s_from, span), 12.0f);
    float p = 0.5f + 3.0f * (ts - tb) / ts + 0.35f * (d->risk - 0.5f);
    p = ai_clampf(p, 0.05f, 0.95f);
    return pg_randf() < p;
}

/* lane of the branch the driver heads for (its own lateral frame) */
static float branch_lane_d(const BR_Branch *b)
{
    AiRoad r; ai_road_at(b->s_enter + fminf(30.0f, 0.5f * b->len), &r);
    int idx[AI_MAX_LANES], n = 0;
    for (int i = 0; i < r.n; i++) if (r.dir[i] > 0) idx[n++] = i;
    if (!n) return r.d[0];
    return r.d[idx[(n - 1) / 2]];
}

/* once per tick: track the fork ahead, decide, and set d->fork_on while the driver is on the spine and committed */
void ai_fork_update(const BR_Car *c, AiDriver *d)
{
    int k = br_track_strand(c->s);
    if (k != 0) {
        if (br_track_strand_kind(k) == BR_STRAND_BRANCH && k < AI_FORK_MAX) d->fork_pick[k] = 1;        /* it is on that branch: whatever the reason, it drives it */
        d->fork_on = 0;
        return;
    }
    if (d->fork_on) {                                               /* committed: keep going until the merge is behind */
        if (br_track_delta(c->s, d->fk.s_to) < 0.0f) d->fork_on = 0;
        else return;
    }
    BR_Branch b;
    if (!br_track_fork_ahead(c->s, 420.0f, &b) || b.strand < 1 || b.strand >= AI_FORK_MAX) return;
    if (br_track_delta(c->s, b.s_from) < -2.0f) return;             /* already past the gore on the spine: this fork is decided (spine) */
    if (d->fork_pick[b.strand] >= 0 && c->s_total - d->fork_t[b.strand] > 1000.0f) d->fork_pick[b.strand] = -1;     /* last lap's decision */
    if (d->fork_pick[b.strand] < 0) { d->fork_pick[b.strand] = (int8_t)decide(c, d, &b); d->fork_t[b.strand] = c->s_total; }
    if (d->fork_pick[b.strand] == 1) {
        d->fk = b; d->fork_on = 1; g_taken++;
        d->fk_d = branch_lane_d(&b);
    }
}

/* the extended s that a lookahead of `ahead` metres along the driver's own path reaches */
float ai_look(const BR_Car *c, const AiDriver *d, float ahead)
{
    if (d->fork_on && br_track_strand(c->s) == 0) {
        const BR_Branch *b = &d->fk;
        float x = ahead - br_track_delta(c->s, b->s_from);          /* metres past the gore */
        if (x >= 0.0f) {
            if (x < b->len) return b->s_enter + x * (b->s_exit - b->s_enter) / b->len;
            return geo_advance(b->s_to, x - b->len);
        }
    }
    return geo_advance(c->s, ahead);
}

/* the lateral goal for a point of the path in the frame of the strand that point lies on: while the point is on the branch and the car is
 * still on the spine, the branch's lane (the plan's own d_cmd lives in the spine frame) */
int ai_look_on_branch(const BR_Car *c, const AiDriver *d, float s_look)
{
    return d->fork_on && br_track_strand(c->s) == 0 && br_track_strand(s_look) == d->fk.strand;
}

/* brake early for the speed the next strand allows */
float ai_fork_speed_cap(const BR_Car *c, const AiDriver *d, int cls)
{
    const float dec = c->hd->brake * 0.55f;
    float cap = 1e9f;
    int k = br_track_strand(c->s);
    if (k == 0 && d->fork_on) {
        float dist = br_track_delta(c->s, d->fk.s_from);
        if (dist > 0 && dist < 260.0f)
            for (int i = 0; i < 5; i++) {
                float x = 40.0f * (float)i;
                float v = br_line_speed(cls, d->fk.s_enter + x * (d->fk.s_exit - d->fk.s_enter) / d->fk.len);
                float lim = sqrtf(v * v + 2.0f * dec * (dist + x));
                if (lim < cap) cap = lim;
            }
    } else if (k != 0 && br_track_strand_kind(k) == BR_STRAND_BRANCH) {
        float len = br_track_strand_len(k), dist = len - (c->s - br_track_strand_base(k));
        if (dist > 0 && dist < 260.0f)
            for (int i = 0; i < 5; i++) {
                float x = 40.0f * (float)i;
                float v = br_line_speed(cls, c->s + dist + x + 0.5f);      /* beyond the end of the branch the lookahead is the spine */
                float lim = sqrtf(v * v + 2.0f * dec * (dist + x));
                if (lim < cap) cap = lim;
            }
    }
    return cap;
}

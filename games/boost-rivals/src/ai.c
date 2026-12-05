/* ai.c - the rival drivers.
 *
 * A rival is an ordinary car driven through the same BR_Controls struct as the player (br_car_step does the rest).  Each tick
 * (br_ai_think, called by br_car_update before the cars step) a rival
 *   1. looks at everything around it and picks a lateral target among a few candidates (its racing line first) that is free of
 *      traffic, wrecks and other racers: that is how it overtakes, queues behind, or slots between traffic;
 *   2. turns the track's curvature-limited speed into a target speed, scaled by its skill, by the pack rubber band and by a
 *      mistake if one is running;
 *   3. may decide to lean on a neighbour (shove, preferably from the side that pushes it toward a wall), to block a chaser,
 *      or to hold a grudge against whoever hit it;
 *   4. steers by pure pursuit, brakes or lifts for its speed target, taps the brake to drift long bends, and boosts on straights.
 *
 * Rubber band, kept honest (reference D16 / 6.1: "leader gap 1 to 2 s, pack within about 5 s"): the NEAREST rival holds about
 * 1.2 s behind a leading player, the others 1.9 s to 4.3 s; a rival that is more than 3.5 s ahead of the player slows down
 * progressively and is held under about 10 s.  It works only through pace (profile speed x up to 1.06, boost allowed more often,
 * a small free refill of the rival's own bar while catching up, none of it visible): nothing teleports, a wrecked rival
 * respawns where it crashed.  Every number marked GUESS is ours; the reference only gives the targets. */
#include "br.h"
#include "drive_priv.h"

#include <string.h>

int br_drive_standin(int car);

/* ---------------------------------------------------------------- tuning */
#define RB_UP          0.060f     /* GUESS: extra pace fraction at full catch-up */
#define RB_DOWN        0.220f     /* GUESS: pace given up when far ahead of the player */
#define RB_AHEAD_START 3.5f       /* s ahead of the player at which a rival starts to ease */
#define RB_HARD        9.0f       /* s ahead: speed is held under the player's speed x 0.88 */
#define RB_REFILL      0.060f     /* units/s of free bar while catching up with an empty bar (GUESS, invisible) */
#define LAT_RATE       3.5f       /* m/s lateral speed of the target (lane change takes ~1 s) */
#define D_MIN          1.30f      /* m: rivals stay in the with-direction half */
#define D_MAX          6.10f
#define SHOVE_RANGE_AHEAD 32.0f   /* m */
#define SHOVE_RANGE_BEHIND 8.0f
#define STUCK_S        3.0f

typedef struct {
    float skill, aggr, bias, mistake_rate, drift_p, slot;       /* personality */
    float d_cmd, steer_est, drift_cool, mistake_t, mistake_dir, shove_t, block_t, stuck_t, boost_hold, rb, lead_s;
    float grudge[BR_MAX_RACERS];
    int   tap_ticks, mistake_kind, target, goal_k;
    float d_goal;
} Rival;

static Rival rv[BR_MAX_RACERS];
static float g_aggr = 0.6f, g_skill = 1.0f;
static int   frozen;

/* personalities of the rivals in the order they are created (GUESS): skill = share of the curvature speed they use */
static const struct { float skill, aggr, bias, mistake, drift, slot; } PERS[7] = {
    { 0.985f, 0.55f,  0.0f, 1.0f / 110.0f, 0.60f, 1.2f },
    { 0.975f, 0.85f, -0.5f, 1.0f /  90.0f, 0.45f, 1.9f },
    { 0.965f, 0.40f,  0.6f, 1.0f / 100.0f, 0.70f, 2.7f },
    { 0.955f, 0.70f, -0.3f, 1.0f /  80.0f, 0.50f, 3.5f },
    { 0.945f, 0.30f,  0.4f, 1.0f /  95.0f, 0.55f, 4.3f },
    { 0.935f, 0.60f, -0.6f, 1.0f /  85.0f, 0.50f, 5.1f },
    { 0.925f, 0.50f,  0.2f, 1.0f /  90.0f, 0.50f, 5.9f },
};

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void br_ai_set_aggression(float k) { g_aggr = clampf(k, 0.0f, 1.0f); }
void br_ai_set_skill(float k) { g_skill = clampf(k, 0.9f, 1.1f); }
void br_ai_freeze(int on) { frozen = on != 0; }

float br_ai_gap_to_player(int i)
{
    const BR_Car *cs = br_cars();
    if (i < 0 || i >= BR_MAX_RACERS || cs[i].role != BR_ROLE_RIVAL) return 0.0f;
    float v = fmaxf(fabsf(cs[BR_PLAYER].speed), 25.0f);
    return (cs[i].s_total - cs[BR_PLAYER].s_total) / v;
}

/* ---------------------------------------------------------------- lifecycle */
int br_ai_init(void)
{
    memset(rv, 0, sizeof rv);
    br_line_init();
    /* the race itself is set up by main.c's br_race_start() once every module is up */
    return 0;
}
void br_ai_shutdown(void) { br_line_shutdown(); }
void br_ai_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

int br_ai_spawn(int slot_hint, int car_class, float s, float d, float speed)
{
    int idx = br_car_alloc(BR_ROLE_RIVAL);
    if (idx < 0) return -1;
    BR_Car *c = &br_cars()[idx];
    br_car_set_class(c, car_class);
    {   /* a model of the right class, a different one per rival where the class has several */
        int pick[BR_NUM_RACE_MODELS], n = 0;
        for (int m = 0; m < BR_NUM_RACE_MODELS; m++) if (br_cars_model_class(m) == car_class) pick[n++] = m;
        c->model = n ? pick[idx % n] : BR_MODEL_PLAYER;
        c->paint = idx + idx / (n ? n : 1);
    }
    br_car_place(c, s, d, speed, 1);
    int k = (slot_hint > 0 ? slot_hint - 1 : idx - 1) % 7;
    Rival *r = &rv[idx];
    memset(r, 0, sizeof *r);
    r->skill = PERS[k].skill; r->aggr = PERS[k].aggr; r->bias = PERS[k].bias; r->mistake_rate = PERS[k].mistake; r->drift_p = PERS[k].drift; r->slot = PERS[k].slot;
    r->d_cmd = d; r->target = -1; r->d_goal = d;
    return idx;
}
void br_ai_removed(int i) { if (i >= 0 && i < BR_MAX_RACERS) { float s = rv[i].skill; memset(&rv[i], 0, sizeof rv[i]); rv[i].skill = s; } }
void br_ai_respawned(int i)
{
    if (i < 0 || i >= BR_MAX_RACERS) return;
    Rival *r = &rv[i];
    r->d_cmd = br_cars()[i].d; r->d_goal = r->d_cmd; r->steer_est = 0; r->mistake_t = 0; r->shove_t = 0; r->block_t = 0; r->target = -1; r->tap_ticks = 0;
    r->stuck_t = 0; r->drift_cool = 2.0f;
}

void br_ai_notice_hit(int victim, int by, float closing)
{
    if (victim < 1 || victim >= BR_MAX_RACERS || by < 0 || by >= BR_MAX_RACERS || victim == by) return;
    float *g = &rv[victim].grudge[by];
    *g = clampf(*g + 0.22f + 0.025f * closing, 0.0f, 1.0f);
}
void br_ai_notice_wreck(int victim, int culprit)
{
    if (victim < 1 || victim >= BR_MAX_RACERS || culprit < 0 || culprit >= BR_MAX_RACERS) return;
    rv[victim].grudge[culprit] = 1.0f;
}

void br_ai_update(void)
{
    if (br_game()->mode != BR_MODE_DRIVE) return;
    float dt = br_dt();
    for (int i = 1; i < BR_MAX_RACERS; i++) for (int j = 0; j < BR_MAX_RACERS; j++) rv[i].grudge[j] = fmaxf(0.0f, rv[i].grudge[j] - 0.012f * dt);
}

/* ---------------------------------------------------------------- one rival */
static void think_one(BR_Car *c, Rival *r, float dt)
{
    const BR_Car *cs = br_cars();
    const BR_Car *P = &cs[BR_PLAYER];
    BR_Controls *o = &c->ctl;
    float v = c->speed, s = c->s;
    int cls = br_car_class(c);
    const BR_Handling *hd = c->hd;
    float clock = br_race_clock();

    /* ---- the pack rubber band */
    float lead = br_ai_gap_to_player(c->index);
    r->lead_s = lead;
    float pace = r->skill * g_skill, vcap_pack = 1e9f;
    int catching = 0;
    if (!(P->flags & BR_CF_WRECKED) || lead > 0) {
        if (lead <= 0) {
            float over = -lead - r->slot;
            float up = clampf(over / 3.5f, 0.0f, 1.0f);
            pace *= 1.0f + RB_UP * up;
            catching = up > 0.15f;
        } else {
            float down = clampf((lead - RB_AHEAD_START) / 6.0f, 0.0f, 1.0f);
            pace *= 1.0f - RB_DOWN * down;
            if (lead > RB_HARD) vcap_pack = fmaxf(8.0f, fabsf(P->speed) * 0.88f);
        }
    }
    r->rb = pace / (r->skill * g_skill);

    /* ---- mistakes (GUESS rates; a rival that is far behind the player does not make them) */
    if (r->mistake_t > 0) r->mistake_t -= dt;
    else if (clock > 6.0f && lead > -6.0f && pg_randf() < r->mistake_rate * dt) {
        float kmax = br_line_kmax(s, 90.0f);
        r->mistake_t = pg_rand_range(0.9f, 1.5f);
        r->mistake_dir = pg_randf() < 0.5f ? -1.0f : 1.0f;
        r->mistake_kind = kmax > 0.003f ? 0 : (pg_randf() < 0.6f ? 2 : 1);
    }
    int mist = r->mistake_t > 0;
    if (mist && r->mistake_kind == 0) pace *= 1.22f;                               /* late on the brakes into a bend */

    /* ---- perception */
    BR_Obs ob[24];
    int n = br_line_gather(c, ob, 24, 0);

    /* ---- shove / block intents */
    if (r->shove_t > 0) r->shove_t -= dt;
    if (r->block_t > 0) r->block_t -= dt;
    if (r->shove_t <= 0) r->target = -1;
    if (r->shove_t <= 0 && clock > 5.0f && frozen == 0) {
        for (int k = 0; k < n; k++) {
            if (!ob[k].racer) continue;
            const BR_Car *t = ob[k].o;
            if (t->flags & BR_CF_WRECKED) continue;
            float rs = ob[k].rel_s;
            if (rs > SHOVE_RANGE_AHEAD || rs < -SHOVE_RANGE_BEHIND || fabsf(t->d - c->d) > 6.5f) continue;
            float g = ob[k].idx < BR_MAX_RACERS ? r->grudge[ob[k].idx] : 0.0f;
            float w = g_aggr * r->aggr * (0.08f + 0.9f * g) * (t->role == BR_ROLE_PLAYER ? 1.25f : 1.0f);
            if (pg_randf() < w * 0.55f * dt) { r->target = ob[k].idx; r->shove_t = 3.2f; break; }
        }
    }
    if (r->block_t <= 0 && r->target < 0 && clock > 5.0f) {
        for (int k = 0; k < n; k++) {
            if (!ob[k].racer || ob[k].rel_s > -4.0f || ob[k].rel_s < -30.0f) continue;
            const BR_Car *t = ob[k].o;
            if (t->speed < v - 1.0f || fabsf(t->d - c->d) > 4.5f) continue;
            float g = ob[k].idx < BR_MAX_RACERS ? r->grudge[ob[k].idx] : 0.0f;
            if (pg_randf() < g_aggr * r->aggr * (0.10f + 0.5f * g) * dt) { r->block_t = 2.2f; r->target = ob[k].idx; break; }
        }
    }

    /* ---- lateral target */
    float d_base = clampf(br_line_d(s + 14.0f) + r->bias, D_MIN, D_MAX);
    float d_goal = d_base;
    int ignore = -1;
    const BR_Car *tg = r->target >= 0 ? &cs[r->target] : NULL;
    if (tg && (tg->role == BR_ROLE_NONE || (tg->flags & BR_CF_WRECKED))) tg = NULL;
    int intent = tg != NULL;
    float v_intent = 0;
    if (intent && r->shove_t > 0) {
        float hw = c->half_wid + tg->half_wid;
        float rel = br_track_delta(c->s, tg->s);
        int wall_side = tg->d >= 3.4f ? 1 : -1;                                    /* push it toward the nearer barrier */
        float aim = tg->d - (float)wall_side * (hw - 0.30f);
        d_goal = clampf(aim, D_MIN, D_MAX);
        if (fabsf(rel) < 9.0f) ignore = r->target;                                 /* we mean to touch it */
        v_intent = tg->speed + (rel > 0 ? 6.0f : 0.0f);
    } else if (intent && r->block_t > 0) {
        d_goal = clampf(tg->d, D_MIN, D_MAX);                                      /* sit in front of the chaser */
    }
    if (mist && r->mistake_kind == 1) d_goal = clampf(c->d + r->mistake_dir * 3.5f, D_MIN, D_MAX);
    float gap_ahead = 1e9f, v_obs = 0;
    if (!(mist && r->mistake_kind == 2)) {
        static const float cand[5] = { 1.6f, 2.8f, 3.9f, 5.0f, 6.0f };         /* the wanted offset first, then a spread over the half road */
        d_goal = br_line_plan(c, ob, n, d_goal, r->d_goal, ignore, cand, 5, &gap_ahead, &v_obs);
    }
    r->d_goal = d_goal;
    float rate = (intent && r->shove_t > 0) ? 5.5f : LAT_RATE;
    r->d_cmd += clampf(d_goal - r->d_cmd, -rate * dt, rate * dt);
    r->d_cmd = clampf(r->d_cmd, D_MIN - 0.3f, D_MAX + 0.3f);
    o->steer = br_line_steer(c, r->d_cmd, NULL);

    /* ---- speed */
    float vprof = br_line_speed(cls, s + 4.0f + 0.12f * fabsf(v));
    float vt = vprof * pace;
    if (vt > vcap_pack) vt = vcap_pack;
    if (v_intent > 0 && vt < v_intent) vt = fminf(v_intent, vprof * 1.05f);
    if (gap_ahead < 1e8f) {                                                        /* something in my path: follow it */
        float lim = v_obs + (gap_ahead - 5.0f) * 0.9f;
        if (lim < vt) vt = lim < 3.0f ? 3.0f : lim;
    }
    o->boost = 0; o->handbrake = 0; o->brake = 0; o->throttle = 1.0f;
    br_line_speed_ctl(c, o, vt);
    if (mist && r->mistake_kind == 0 && o->brake > 0) o->brake *= 0.2f;           /* the mistake: brakes too little */

    /* ---- drifting a long bend (earns bar like the player) */
    r->steer_est += (o->steer - r->steer_est) * 0.12f;
    if (r->drift_cool > 0) r->drift_cool -= dt;
    if (!(c->flags & (BR_CF_DRIFTING | BR_CF_AIRBORNE)) && v > 28.0f && r->drift_cool <= 0 && fabsf(r->steer_est) > 0.32f && r->tap_ticks == 0 && !intent) {
        float kk = br_line_curv(s, 60.0f);
        if (fabsf(kk) > 0.0045f && kk * r->steer_est > 0) {
            if (pg_randf() < r->drift_p) r->tap_ticks = 6;
            r->drift_cool = 4.0f;
        }
    }
    if (r->tap_ticks > 0) { r->tap_ticks--; o->brake = 1.0f; o->throttle = 1.0f; }

    /* ---- boost: on straights, when the bar is worth spending, when catching up, when leaning on someone */
    int boosting = (c->flags & BR_CF_BOOSTING) != 0;
    float kmax = br_line_kmax(s, 160.0f);
    int straight = kmax < 0.0015f, gentle = kmax < 0.0040f;
    float frac = br_boost_frac(c);
    int ahead_easy = lead > RB_AHEAD_START;
    int want = 0;
    if (!(c->flags & BR_CF_AIRBORNE) && !(c->flags & BR_CF_DRIFTING)) {
        if (boosting) want = c->boost > 0.01f && (straight || (catching && gentle));
        else if (straight && frac > 0.45f && !ahead_easy) want = 1;
        else if (catching && gentle && c->boost > 0.05f) want = 1;
        else if (straight && frac > 0.97f) want = 1;
        else if (intent && frac > 0.30f && gentle) want = 1;
    }
    o->boost = want ? 1.0f : 0.0f;
    if (catching && frac < 0.30f && !boosting) br_boost_add(c, BR_RW_TAILGATE, RB_REFILL * dt);     /* invisible catch-up help */

    /* ---- never stuck */
    if (fabsf(v) < 4.0f && clock > 5.0f) { r->stuck_t += dt; if (r->stuck_t > STUCK_S) { r->stuck_t = 0; br_drive_respawn(c, 15.0f); } }
    else r->stuck_t = 0;
    (void)hd;
}

void br_ai_think(float dt)
{
    BR_Car *cs = br_cars();
    for (int i = 1; i < BR_MAX_RACERS; i++) {
        BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_RIVAL || c->ai_i[7] == BR_DEV_DUMMY) continue;
        if (c->flags & BR_CF_WRECKED) { memset(&c->ctl, 0, sizeof c->ctl); continue; }
        if (br_drive_standin(i) || frozen) { memset(&c->ctl, 0, sizeof c->ctl); c->ctl.brake = 1.0f; continue; }
        think_one(c, &rv[i], dt);
    }
}

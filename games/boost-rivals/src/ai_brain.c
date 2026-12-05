/* ai_brain.c - one computer driver: what it notices, the path it chooses, the speed it holds, how it steers, drifts and boosts.
 * Shared by the five rivals (ai.c) and by the dev autopilot (auto.c), which is why the player's model and the opponents drive alike.
 *
 * Per tick (ai_drive):
 *   1. mistakes and lapses of attention: a driver that has a lapse keeps its last plan for 0.5 to 1 s; a mistake is a swerve or a late
 *      brake into a bend.  Rates come from the character's consistency, scaled by difficulty.
 *   2. every third tick (every tick when in danger) it looks around (ai_gather), lets the racecraft code pick an intent (ai_race.c) and
 *      plans a lateral position and a speed limit (ai_plan.c) from what it noticed.
 *   3. speed target = curvature-limited profile x its pace x the pack factor, capped by the class's boosted top, raised by an intent,
 *      lowered by what is ahead in the chosen path; a speed controller turns that into throttle and brake.
 *   4. the lateral target moves smoothly (limited lateral acceleration, no teleporting); pure pursuit steers to it.
 *   5. a brake tap starts a drift in a sustained bend, boost is burned on straights when the bar is worth it. */
#include "ai_priv.h"

#include <string.h>
#include <stdlib.h>

#define LAT_RATE_NORMAL   4.0f         /* m/s the lateral target may move */
#define LAT_RATE_FIRM     6.0f         /* a shove or a block */
#define LAT_ACCEL         9.0f         /* m/s^2 */
#define PLAN_TICKS        3

static float env_pace_adj(void)
{
    static int loaded; static float v;
    if (!loaded) { loaded = 1; const char *e = getenv("BR_AI_PACE"); v = e ? (float)atof(e) : 0.0f; }
    return v;
}

void ai_driver_reset(AiDriver *d, const BR_Car *c)
{
    d->d_cmd = c->d; d->d_goal = c->d; d->d_prev = c->d; d->d_vel = 0; d->steer_est = 0; d->drift_cool = 1.0f; d->plan_t = 0; d->lapse_t = 0;
    d->stuck_t = 0; d->mistake_t = 0; d->tap_ticks = 0; d->target = -1; d->intent = AI_I_DRIVE; d->intent_t = 0; d->has_d_want = 0; d->v_want = 0;
    d->v_allow = 1e9f; d->gap_ahead = 1e9f; d->v_obs = 0; d->danger = 0; d->obs_car = -1; d->wrong = 0; d->changing = 0; d->nob = 0;
    d->defend_cool = d->shove_cool = d->follow_cool = 0; d->boost_hold = 0; d->catching = 0; d->recover_t = 0;
    ai_fork_reset(d); d->last_strand = br_track_strand(c->s);
    d->wrong_t = 0; d->noprog_t = 0; d->prog_ref = c->s_total; d->prog_t = 0;
}

void ai_driver_setup(AiDriver *d, int ch, float dd, int is_rival)
{
    const AiCharacter *k = ai_character(ch);
    float g[BR_MAX_RACERS]; memcpy(g, d->grudge, sizeof g);
    memset(d, 0, sizeof *d);
    memcpy(d->grudge, g, sizeof g);
    d->char_idx = ch; d->is_rival = is_rival;
    d->pace = k->pace; d->aggr = k->aggr; d->risk = k->risk; d->cons = k->cons; d->defend = k->defend; d->grudge_k = k->grudge; d->drift_p = k->drift; d->boost_k = k->boost;
    d->pace_f = 0.885f + 0.062f * k->pace + AI_TUNE("PACED", 0.08f) * dd + env_pace_adj();
    d->notice_m = 115.0f + 95.0f * k->cons + 45.0f * dd;
    d->lapse_rate = AI_TUNE("LAPSE", 1.0f) * (1.0f - AI_TUNE("LAPSED", 0.8f) * dd) * (0.003f + (1.0f - k->cons) * 0.026f * (1.15f - 0.7f * dd));
    d->mistake_rate = AI_TUNE("MIST", 1.0f) * (1.0f - AI_TUNE("MISTD", 0.9f) * dd) * (0.0020f + (1.0f - k->cons) * 0.018f * (1.2f - 0.8f * dd));
    d->lat_margin = 1.15f - 0.75f * k->risk;
    d->head_t = 0.85f - 0.50f * k->risk;
    d->allow_oncoming = k->risk >= 0.30f;
    d->wander = (pg_randf() - 0.5f) * 1.2f;
    d->pace_mul = 1.0f; d->aggr_now = d->aggr; d->push_dir = 0;
    d->target = -1; d->boosting_plan = 0;
    d->v_allow = 1e9f; d->gap_ahead = 1e9f; d->obs_car = -1;
    ai_fork_reset(d); d->last_strand = -1;
}

static int notice(const AiDriver *d, const AiObj *o)
{
    float lim = d->notice_m;
    if (o->vs < -3.0f) lim *= 2.1f;                       /* oncoming traffic comes up twice as fast: it is seen earlier */
    if (o->kind == AI_K_WRECK) lim *= 1.1f;
    return o->s <= lim;
}

void ai_drive(BR_Car *c, AiDriver *d, BR_Controls *o, float dt)
{
    br_line_sync();
    memset(o, 0, sizeof *o);
    d->ticks++;
    geo_reseat_spine(c);
    ai_fork_update(c, d);
    {   int ks = br_track_strand(c->s);                                 /* the road under the car changed strand: its lateral frame changed with it */
        if (ks != d->last_strand) { d->d_cmd = d->d_goal = d->d_prev = c->d; d->d_vel = 0; d->last_strand = ks; }
    }
    const float s = c->s, v = c->speed;
    const int cls = br_car_class(c);
    const float clock = br_race_clock();
    AiExtent ext;
    ai_extent(geo_advance(s, 15.0f), c->half_wid, &ext);

    /* ---- mistakes and lapses */
    if (d->mistake_t > 0) d->mistake_t -= dt;
    else if (clock > 6.0f && d->mistake_rate > 0 && pg_randf() < d->mistake_rate * dt) {
        float kmax = br_line_kmax(s, 90.0f);
        d->mistake_t = pg_rand_range(0.9f, 1.4f);
        d->mistake_dir = pg_randf() < 0.5f ? -1.0f : 1.0f;
        d->mistake_kind = kmax > 0.003f ? 0 : 1;
    }
    int mist = d->mistake_t > 0;
    if (d->lapse_t > 0) d->lapse_t -= dt;
    else if (clock > 6.0f && pg_randf() < d->lapse_rate * dt) d->lapse_t = pg_rand_range(0.5f, 1.0f);
    int blind = d->lapse_t > 0;

    /* ---- the speed I would like to hold */
    float vprof = br_line_speed(cls, ai_look(c, d, 4.0f + 0.12f * fabsf(v)));
    { float fc = ai_fork_speed_cap(c, d, cls); if (fc < vprof) vprof = fc; }                  /* brake early for the next strand's first bend */
    d->v_prof = vprof;
    float vt = vprof * d->pace_f * d->pace_mul;
    if (mist && d->mistake_kind == 0) vt *= 1.20f;                                   /* late on the brakes into a bend */
    float vcap = d->v_cap > 0 ? d->v_cap : c->hd->top_speed * c->hd->boost_speed * 0.995f;
    if (vt > vcap) vt = vcap;
    float vt0 = vt;

    /* ---- look around and plan */
    d->plan_t -= dt;
    if (!blind && (d->plan_t <= 0 || d->danger > 0.2f)) {
        d->plan_t = (float)PLAN_TICKS * dt;
        d->nob = ai_gather(c, d->ob, AI_MAX_OBJ, 45.0f, 230.0f, 470.0f);
        ai_race_intents(c, d, d->ob, d->nob, dt * (float)PLAN_TICKS);
        AiObj seen[AI_MAX_OBJ]; int ns = 0;
        for (int i = 0; i < d->nob; i++) if (notice(d, &d->ob[i])) seen[ns++] = d->ob[i];

        AiPlanIn in; memset(&in, 0, sizeof in);
        in.d0 = ai_clampf(d->d_cmd, c->d - 1.5f, c->d + 1.5f);
        in.v = fmaxf(v, 8.0f); in.hl = c->half_len; in.hw = c->half_wid;
        in.lat_margin = d->lat_margin; in.head_t = d->head_t + d->d_ahead_extra;
        in.gap_min = 3.5f; in.racer_gap_min = d->intent == AI_I_FOLLOW ? 5.0f : 4.5f;
        in.horizon = 4.6f; in.brake = c->hd->brake * 0.55f;
        in.lat_rate = (d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE || d->intent == AI_I_DEFEND) ? LAT_RATE_FIRM : LAT_RATE_NORMAL;
        float line = br_line_d_in(geo_advance(s, 14.0f), ext.w_lo, ext.w_hi) + d->wander;
        if (d->fork_on && br_track_delta(s, d->fk.s_from) < 260.0f) line = ext.w_hi;          /* committed to a branch (always on the right): get into the outside lane early */
        in.d_line = ai_clampf(d->has_d_want ? d->d_want : line, ext.w_lo, ext.w_hi);
        if (d->has_d_want && ext.can_cross && d->d_want < ext.w_lo) in.d_line = ai_clampf(d->d_want, ext.a_lo, ext.a_hi);
        in.d_prev = d->d_goal; in.v_ref = vt0;
        in.w_line = d->has_d_want ? 3.5f : 1.1f;
        in.wrong_cost = (d->allow_oncoming && ext.can_cross) ? 22.0f * (1.0f - 0.75f * d->risk) : 9999.0f;
        in.contact_ok = (d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE) ? 1.0f : 0.15f * d->aggr_now;
        in.ignore = (d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE) ? d->target : -1; in.ignore2 = -1;
        in.ext = &ext;
        {   /* candidates: every lane centre the driver may use */
            AiRoad rd; ai_road_at(geo_advance(s, 15.0f), &rd);
            for (int i = 0; i < rd.n && in.ncand < AI_MAX_CAND; i++)
                if (rd.dir[i] > 0 || (d->allow_oncoming && ext.can_cross)) in.cand[in.ncand++] = ai_clampf(rd.d[i], ext.a_lo, ext.a_hi);
            if (mist && d->mistake_kind == 1) in.d_line = ai_clampf(c->d + d->mistake_dir * 3.5f, ext.w_lo, ext.w_hi);
        }
        AiPlanOut out;
        ai_plan(&in, seen, ns, &out);
        d->d_prev = d->d_goal; d->d_goal = out.d_goal;
        d->v_allow = out.v_allow; d->gap_ahead = out.gap; d->v_obs = out.v_obs; d->obs_car = out.obs; d->danger = out.danger;
        d->wrong = out.wrong; d->changing = out.changing;
        /* the chosen path may be a lane change: until the car has actually left its present lane, whatever is ahead in THIS lane still limits the speed */
        {
            const float a_c = c->hd->brake * 0.5f;
            for (int i = 0; i < ns; i++) {
                const AiObj *o = &seen[i];
                if (o->s <= 0 || o->vs < -3.0f) continue;
                if ((d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE) && o->idx == d->target) continue;
                if (fabsf(o->d - c->d) >= c->half_wid + o->hw + 0.6f) continue;
                float gap = o->s - o->hl - c->half_len;
                float vo = o->kind == AI_K_WRECK ? 0.0f : fmaxf(o->vs, 0.0f);
                float lim = vo + sqrtf(2.0f * a_c * fmaxf(gap - 4.0f, 0.0f));
                if (lim < d->v_allow) { d->v_allow = lim; d->gap_ahead = gap; d->v_obs = vo; }
            }
        }
    } else if (blind) {
        d->danger *= 0.98f;
    }

    /* ---- the lateral target moves smoothly; steering follows it by pure pursuit */
    {
        float rate = (d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE || d->intent == AI_I_DEFEND) ? LAT_RATE_FIRM : LAT_RATE_NORMAL;
        if (d->danger > 0.5f) rate = 6.5f;
        float goal = ai_clampf(d->d_goal, d->wrong ? ext.a_lo : ext.w_lo, d->wrong ? ext.a_hi : ext.w_hi);
        if (c->flags & (BR_CF_SCRAPING | BR_CF_ON_VERGE)) goal = 0.5f * (ext.w_lo + ext.w_hi);           /* off the wall, back on the road */
        float want_v = ai_clampf((goal - d->d_cmd) * 2.4f, -rate, rate);
        float dv = ai_clampf(want_v - d->d_vel, -LAT_ACCEL * dt, LAT_ACCEL * dt);
        d->d_vel += dv;
        d->d_cmd += d->d_vel * dt;
        d->d_cmd = ai_clampf(d->d_cmd, ext.a_lo - 0.4f, ext.a_hi + 0.4f);
        d->d_cmd = ai_clampf(d->d_cmd, c->d - 3.0f, c->d + 3.0f);
    }
    {
        float s_look = ai_look(c, d, br_line_la(c));
        if (ai_look_on_branch(c, d, s_look)) o->steer = br_line_steer_s(c, s_look, d->fk_d, NULL);      /* the branch's own lane */
        else o->steer = br_line_steer_s(c, s_look, d->d_cmd, NULL);
    }
    if (d->is_rival) {   /* shoved sideways: the car slides on, the driver has lost the steering for a moment (a person at the pad keeps the stick: the autopilot is a stand-in for a person) */
        float st = br_contact_side_push_t(c->index);
        if (st < 0.5f && fabsf(c->speed) > 15.0f) o->steer *= (st / 0.5f) * (st / 0.5f);
        float oc = br_contact_ooc(c->index);                         /* out of control: no steering, regained over the last part of the state */
        if (oc > 0.0f) { float auth = oc > 0.4f ? 0.0f : 1.0f - oc / 0.4f; o->steer *= auth * auth; o->throttle *= 0.7f; }
    }

    /* ---- speed */
    if (d->v_want > 0 && vt < d->v_want) vt = fminf(fminf(d->v_want, vprof * 1.25f), vcap);
    int limited = 0;
    if (d->v_allow < vt) { vt = d->v_allow < 3.0f ? 3.0f : d->v_allow; limited = 1; }
    if (c->flags & (BR_CF_SCRAPING | BR_CF_ON_VERGE)) vt *= 0.85f;
    if (br_track_is_open() && br_race_finished(c->index) && br_track_strand(c->s) == 0) {       /* past the finish line of a link route: run out and stop before the end of the road */
        float rem = br_track_length() - c->s - 14.0f;
        float vs = sqrtf(2.0f * 0.5f * c->hd->brake * (rem > 0 ? rem : 0.0f));
        if (vs < vt) vt = vs < 2.0f ? 0.0f : vs;
    }
    d->v_target = vt;
    o->throttle = 1.0f;
    br_line_speed_ctl(c, o, vt);
    if (mist && d->mistake_kind == 0 && o->brake > 0) o->brake *= 0.2f;               /* the mistake: it brakes too little */
    if (d->danger > 0.8f && v > 10.0f && limited) { o->brake = 1.0f; o->throttle = 0; }

    /* ---- drifting a long bend (earns bar like the player) */
    d->steer_est += (o->steer - d->steer_est) * 0.12f;
    if (d->drift_cool > 0) d->drift_cool -= dt;
    int calm = d->danger < 0.1f && !limited && d->intent != AI_I_SHOVE && d->intent != AI_I_REVENGE;
    if (!d->no_drift && calm && !(c->flags & (BR_CF_DRIFTING | BR_CF_AIRBORNE)) && v > 28.0f && d->drift_cool <= 0 && fabsf(d->steer_est) > 0.32f && d->tap_ticks == 0) {
        float kk = br_line_curv(s, 60.0f);
        if (fabsf(kk) > 0.0045f && kk * d->steer_est > 0) { if (pg_randf() < d->drift_p) d->tap_ticks = 6; d->drift_cool = 4.0f; }
    }
    if (d->tap_ticks > 0) { d->tap_ticks--; o->brake = 1.0f; o->throttle = 1.0f; }

    /* ---- boost: on straights when the bar is worth spending, when catching up, when leaning on someone, to pass */
    {
        int boosting = (c->flags & BR_CF_BOOSTING) != 0;
        float kmax = br_line_kmax(s, 165.0f);
        int straight = kmax < 0.0015f, gentle = kmax < 0.0040f;
        float frac = br_boost_frac(c);
        int free_road = d->v_allow >= vt0 * 0.93f;
        int attack = d->intent == AI_I_PASS || d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE;
        int want = 0;
        if (!(c->flags & (BR_CF_AIRBORNE | BR_CF_DRIFTING)) && !d->no_boost) {
            float thr = 0.62f - 0.36f * d->boost_k;
            if (d->far_behind && free_road && !limited) { want = 1; if (c->boost < 0.3f) c->boost = 0.3f; }     /* a rival well behind the pack boosts as long as it needs (never past the class cap) */
            else if (d->force_boost && c->boost > 0.02f && gentle && ((free_road && !limited) || (ai_race_mode() == BR_AIMODE_RAMPAGE && AI_TUNE("RAMPB", 1.0f) > 0.5f))) want = 1;     /* a rampage hunt boosts into the pack whatever is on the road (wrecks cost nothing there) */
            else if (boosting) want = c->boost > 0.01f && free_road && (straight || (gentle && (d->catching || attack)));
            else if (free_road && straight && frac > thr) want = 1;
            else if (free_road && gentle && frac > 0.97f) want = 1;
            else if (free_road && gentle && (attack || d->catching) && frac > 0.30f) want = 1;
        }
        o->boost = want ? 1.0f : 0.0f;
        d->boosting_plan = want;
    }
    if (fabsf(v) < 3.0f && fabsf(o->steer) < 0.2f) o->throttle = 1.0f;
}

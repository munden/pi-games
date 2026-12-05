/* ai_plan.c - perception and the candidate-path planner of the computer drivers.
 *
 * ai_gather() turns the car array into a list of objects as seen from one driver: everything within reach in both directions, with its
 * position and ground speed along the driver's direction of travel, wrecks as stationary obstacles that grow with their age, and a
 * lane change of a traffic car as a lateral target.
 *
 * ai_plan() scores a small set of candidate lateral positions (lane centres, the racing line, the intent offset, where the car is now,
 * the previous goal).  For each one the car is assumed to move there along a smooth path and every object is moved on at constant
 * speed; the time interval in which the two bodies overlap longitudinally is computed analytically (so a head-on closing speed of
 * 100 m/s cannot tunnel through a car) and the lateral gap during it is looked at.
 *   - a slower vehicle ahead in the path is a LEADER: it caps the speed with a braking envelope (v = v_lead + sqrt(2 a gap)), which costs
 *     progress; this is what makes a driver queue, and what makes the neighbouring lane attractive.
 *   - everything else that overlaps (oncoming, from behind, beside, a leader the car cannot stop for) is a COLLISION with a severity that
 *     grows as the time to it shrinks.
 * The cost is collision + lost progress + distance from the wanted line + effort + a penalty for the oncoming half + hysteresis.  The
 * cheapest candidate wins.  A driver that is allowed into the oncoming half therefore overtakes through gaps in oncoming traffic and
 * returns when the gap closes (the planner is rerun every few ticks from where the car is), and a driver that is cornered by a closing
 * gap picks the least bad path and brakes (that is where a rival still hits traffic). */
#include "ai_priv.h"

#define HIST_W      2.2f      /* cost of leaving the previous goal (hysteresis)          */
#define W_COLL      70.0f     /* collision cost at severity 1                              */
#define W_PROG      34.0f     /* cost of losing all of the wanted speed                    */

int br_traffic_intent(const BR_Car *c, float *d_target, float *t_left);

int ai_gather(const BR_Car *me, AiObj *out, int max, float behind, float ahead, float onc_ahead)
{
    const BR_Car *cs = br_cars();
    float md = (float)(me->dir >= 0 ? 1 : -1);
    int n = 0;
    for (int j = 0; j < BR_MAX_CARS && n < max; j++) {
        const BR_Car *o = &cs[j];
        if (o == me || o->role == BR_ROLE_NONE || o->ai_i[7] == BR_DEV_DUMMY) continue;
        int wreck = (o->flags & BR_CF_WRECKED) != 0 || br_drive_standin(j);
        float rel_s, rel_d;
        if (!geo_rel(me, o, &rel_s, &rel_d)) continue;               /* another level (a deck over this road): not on my road */
        float rel = rel_s * md;
        int onc = !wreck && o->dir != me->dir;
        float lim = onc ? onc_ahead : ahead;
        if (rel > lim || rel < -behind) continue;
        AiObj *b = &out[n++];
        b->idx = j;
        b->kind = wreck ? AI_K_WRECK : o->role == BR_ROLE_TRAFFIC ? AI_K_TRAFFIC : o->role == BR_ROLE_PLAYER ? AI_K_PLAYER : AI_K_RACER;
        b->s = rel; b->d = me->d + rel_d;
        b->vs = wreck ? 0.0f : o->speed * (float)o->dir * md;
        b->hl = o->half_len; b->hw = o->half_wid;
        b->age = wreck ? (o->wreck_t > 0 ? o->wreck_t : br_drive_wreck_t(j) > 0 ? br_drive_wreck_t(j) : 0.0f) : 0.0f;
        b->mass = o->mass;
        b->ghost = (uint8_t)(((o->flags & BR_CF_GHOST) != 0) || br_drive_ghost(j));
        b->d_target = b->d; b->t_lc = 0;
        if (!wreck && br_track_strand(me->s) != br_track_strand(o->s) && fabsf(o->speed) > 1.0f) {
            /* on another strand (a cross street, a branch alongside): its velocity in MY frame.  A car crossing my road moves sideways, which the
             * planner models as a lateral move that arrives in t_lc seconds. */
            BR_TrackPoint tp; br_track_at(me->s, &tp);
            PG_V3 t = pg_v3_norm(pg_v3(tp.tan.x, 0, tp.tan.z)), r = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
            float vx = o->speed * sinf(o->heading), vz = -o->speed * cosf(o->heading);
            float va = vx * t.x + vz * t.z, vl = vx * r.x + vz * r.z;
            b->vs = va * md;
            onc = va * md < -3.0f && !(br_track_strand_kind(br_track_strand(o->s)) == BR_STRAND_CROSS);
            if (fabsf(vl) > 2.0f) { b->d_target = b->d + vl * 4.0f; b->t_lc = 4.0f; }
        }
        if (o->role == BR_ROLE_TRAFFIC && !wreck) {
            float dt_, tl;
            if (br_traffic_intent(o, &dt_, &tl) && tl > 0.05f) { b->d_target = dt_ + (b->d - o->d); b->t_lc = tl; }
        }
    }
    return n;
}

typedef struct { float cost, v_allow, gap, v_obs, danger; int obs; } CandEval;

static float lat_at(float d0, float dk, float Ttr, float t)
{
    if (Ttr <= 0.02f) return dk;
    return d0 + (dk - d0) * ai_smooth(t / Ttr);
}

static void eval_cand(const AiPlanIn *in, const AiObj *ob, int n, float dk, CandEval *ev)
{
    const float H = in->horizon;
    const float v = in->v;
    float Ttr = fabsf(dk - in->d0) < 0.25f ? 0.0f : ai_clampf(fabsf(dk - in->d0) / in->lat_rate, 0.7f, 3.0f);
    float coll = 0, v_allow = 1e9f, gap_lim = 1e9f, v_obs = 0, danger = 0;
    int obs = -1;
    for (int k = 0; k < n; k++) {
        const AiObj *o = &ob[k];
        if (o->idx == in->ignore || o->idx == in->ignore2) continue;
        int wreck = o->kind == AI_K_WRECK, racer = o->kind == AI_K_RACER || o->kind == AI_K_PLAYER;
        float hwsum = o->hw + in->hw;
        float margin = in->lat_margin;
        if (wreck) margin += AI_TUNE("WMARG", 0.5f) + (o->age < 3.5f ? AI_TUNE("WMARGF", 0.9f) : 0.0f);
        if (racer) margin = in->lat_margin * 0.7f;
        if (o->vs < -3.0f) margin += 0.35f;                                        /* something coming toward us gets more room */
        float vrel = o->vs - v;
        float L = o->hl + in->hl;
        float dgap_now = fabsf(o->d - dk) - hwsum;                                  /* final lateral gap, used for the leader test */

        /* a slower vehicle ahead is a leader; so is one that is (still) a little faster than we are NOW when we want to go much faster than it does */
        int lead_wish = !racer && o->vs < in->v_ref - 3.0f && AI_TUNE("LEADW", 1.0f) > 0.5f;
        if (o->s > 0.0f && o->vs > -3.0f && (vrel < 0.4f || lead_wish)) {
            /* ------ same direction, ahead, not faster than we are: a possible leader.  Test the lateral gap where we will meet it. */
            float bump = o->s - L;                                                    /* bumper gap now */
            float tmeet = vrel < -0.3f ? ai_clampf(bump / -vrel, 0.0f, H) : 0.5f;
            float dm = lat_at(in->d0, dk, Ttr, tmeet), dom = o->d + (o->t_lc > 0.05f ? (o->d_target - o->d) * ai_smooth(tmeet / o->t_lc) : 0.0f);
            float lg = fabsf(dom - dm) - hwsum;
            float lead_margin = margin * (racer ? 0.6f : 0.8f) + (wreck ? 0.5f : 0.0f);
            if (lg >= lead_margin) { if (lg < margin && bump < 14.0f) coll += 4.0f * (margin - lg); continue; }
            float gmin = (racer ? in->racer_gap_min : in->gap_min) + (wreck ? 6.0f : 0.0f);
            float vo = o->vs < 0 ? 0.0f : o->vs;
            float want = gmin + in->head_t * vo * (racer ? 0.35f : 1.0f);
            float avail = bump - want;
            float va;
            if (avail > 0) va = vo + sqrtf(2.0f * in->brake * avail);
            else va = vo - ai_clampf(-avail * 0.5f, 0.0f, vo);                         /* too close: slower than it is, to open the gap */
            if (va < v_allow) { v_allow = va; gap_lim = bump; v_obs = vo; obs = o->idx; }
            /* can we still stop for it?  if not, a collision of a severity that grows with the speed we cannot lose */
            float closing = v - vo;
            if (closing > 0.5f) {
                float need = closing * closing / (2.0f * fmaxf(bump - 0.8f, 0.2f));      /* deceleration to match its speed at contact */
                float cap = 0.92f * in->brake / 0.55f;                                     /* about the car's real brake */
                if (need > cap) { float sev = ai_clampf((need / cap - 1.0f) * 1.2f + 0.25f, 0.0f, 3.0f); coll += W_COLL * sev * (racer ? 0.4f : 1.0f); danger = fmaxf(danger, sev); }
                else if (need > 0.7f * cap) { coll += W_COLL * 0.06f * (need / cap); danger = fmaxf(danger, 0.15f); }
            }
            (void)dgap_now;
            continue;
        }

        /* ------ everything else: longitudinal overlap interval, then the lateral gap inside it */
        float t1, t2;
        if (fabsf(vrel) < 0.5f) { if (fabsf(o->s) >= L + 0.5f) continue; t1 = 0; t2 = H; }
        else {
            float ta = (-L - o->s) / vrel, tb = (L - o->s) / vrel;
            t1 = fminf(ta, tb); t2 = fmaxf(ta, tb);
            if (t2 < 0.0f || t1 > H) continue;
            if (t1 < 0) t1 = 0;
            if (t2 > H) t2 = H;
        }
        float tm = 0.5f * (t1 + t2);
        float ts[3] = { t1, tm, t2 };
        float gmin_lat = 1e9f;
        for (int q = 0; q < 3; q++) {
            float dm = lat_at(in->d0, dk, Ttr, ts[q]);
            float dom = o->d + (o->t_lc > 0.05f ? (o->d_target - o->d) * ai_smooth(ts[q] / o->t_lc) : 0.0f);
            float g = fabsf(dom - dm) - hwsum;
            if (g < gmin_lat) gmin_lat = g;
        }
        if (gmin_lat >= margin) continue;
        float w = 1.0f;
        if (racer && o->s < 0.0f) w = 0.30f;                                         /* a racer coming up from behind: it has to find its own way */
        if (o->ghost) w *= 0.5f;
        if (racer && in->contact_ok > 0.0f) w *= 1.0f - 0.6f * in->contact_ok;
        float tc = t1;
        float sev = expf(-tc / 1.8f) * (0.55f + fminf(fabsf(vrel) / 30.0f, 2.5f));
        float depth = gmin_lat < 0 ? 1.0f : 0.35f * (margin - gmin_lat) / margin + 0.0f;
        if (gmin_lat < 0.0f) depth = 1.0f;
        coll += W_COLL * sev * depth * w;
        if (sev * depth * w > danger) danger = sev * depth * w;
    }
    ev->cost = coll; ev->v_allow = v_allow; ev->gap = gap_lim; ev->v_obs = v_obs; ev->danger = danger; ev->obs = obs;
}

void ai_plan(const AiPlanIn *in, const AiObj *ob, int n, AiPlanOut *out)
{
    const AiExtent *x = in->ext;
    float cand[AI_MAX_CAND + 4]; int nc = 0;
    float lo = x->can_cross && in->wrong_cost < 900.0f ? x->a_lo : x->w_lo, hi = x->can_cross && in->wrong_cost < 900.0f ? x->a_hi : x->w_hi;
    float list[AI_MAX_CAND + 3]; int nl = 0;
    list[nl++] = in->d0; list[nl++] = in->d_line; list[nl++] = in->d_prev;
    for (int i = 0; i < in->ncand && nl < AI_MAX_CAND + 3; i++) list[nl++] = in->cand[i];
    for (int i = 0; i < nl; i++) {
        float d = ai_clampf(list[i], lo, hi);
        int dup = 0;
        for (int j = 0; j < nc; j++) if (fabsf(cand[j] - d) < 0.30f) { dup = 1; break; }
        if (!dup && nc < AI_MAX_CAND + 4) cand[nc++] = d;
    }
    float best = 1e30f, stay = 1e30f;
    CandEval be; be.v_allow = 1e9f; be.gap = 1e9f; be.v_obs = 0; be.danger = 0; be.obs = -1; be.cost = 0;
    float bd = in->d0; int bwrong = 0;
    for (int k = 0; k < nc; k++) {
        CandEval ev;
        eval_cand(in, ob, n, cand[k], &ev);
        float c = ev.cost;
        float vref = fmaxf(in->v_ref, 5.0f);
        float lost = ai_clampf((vref - ev.v_allow) / vref, 0.0f, 1.0f);
        c += W_PROG * lost;
        c += in->w_line * fabsf(cand[k] - in->d_line);
        c += 0.9f * fabsf(cand[k] - in->d0);
        if (fabsf(cand[k] - in->d_prev) > 0.6f) c += HIST_W * (in->commit ? 3.0f : 1.0f);
        int wrong = cand[k] < x->w_lo - 0.45f || cand[k] > x->w_hi + 0.45f;
        if (wrong) c += in->wrong_cost;
        if (cand[k] < lo + 0.35f || cand[k] > hi - 0.35f) c += 1.2f;
        if (fabsf(cand[k] - in->d_prev) <= 0.6f) stay = c;
        if (c < best) { best = c; bd = cand[k]; be = ev; bwrong = wrong; be.cost = c; }
    }
    (void)stay;
    out->d_goal = bd; out->v_allow = be.v_allow; out->gap = be.gap; out->v_obs = be.v_obs; out->obs = be.obs;
    out->danger = be.danger; out->cost = be.cost; out->wrong = bwrong; out->changing = fabsf(bd - in->d0) > 0.6f;
}

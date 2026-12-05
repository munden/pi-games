/* ai_race.c - racecraft and pack management of the rivals (and of the dev autopilot, which uses the same intents).
 *
 * CHARACTERS.  Eight named drivers with six stats (pace, aggression, traffic risk, consistency, defending, grudge) plus a taste for drifting
 * and for burning boost; the stats become behaviour in ai_driver_setup() (ai_brain.c): pace = share of the curvature-limited speed, risk =
 * room left to traffic and willingness to use the oncoming lane, consistency = rate of lapses and mistakes, aggression / defending / grudge
 * = how often the intents below start.  A race gets the characters in a shuffled order (pg_rand), a duel gets one of the three strongest.
 *
 * INTENTS (picked about 20 times a second, each with a duration so that nothing twitches):
 *   FOLLOW   slipstream a racer ahead at 5 m (tailgating fills the bar, as for the player), then PASS with boost on the free side
 *   DEFEND   cover the line of a chaser that is closing (cooldown 3.5 s: no weaving)
 *   SHOVE    lean on a racer from beside or behind, from the side that pushes it toward the nearer wall, a traffic car or the oncoming lane
 *   REVENGE  the same, against a car that hit this one recently (a grudge that fades in about 80 s, faster for forgiving characters)
 *   RECOVER  after a scrape, a slide or a respawn: no tricks for a moment
 *
 * PACK MANAGEMENT ("rubber band").  Reference 6.1: the pack runs within about 5 s of the player, the leader reads 1 to 2 s behind.  Only
 * pace changes, never position: a rival that is ahead of the player by more than EASE_FROM seconds slows towards -RB_DOWN of its pace (and is
 * held under 0.88 of the player's speed beyond RB_HARD), one that is behind by more than its slot pushes up to +RB_UP and may boost more
 * freely.  Nothing exceeds the class's boosted top speed, nobody teleports, and the numbers are scaled by difficulty (a harder event eases
 * less).  When the player is down (a wreck in progress) the rivals ahead hold back more.  In a duel the band is tighter; in a rampage the
 * whole pack stays within a few seconds so that there is always someone to wreck. */
#include "ai_priv.h"
#include <stdlib.h>

#include <string.h>

/* ---------------------------------------------------------------- the eight characters (names and people are our own) */
static const AiCharacter CHARS[AI_NCHAR] = {
    /*  name           pace  aggr  risk  cons  defd  grdg  drift boost   blurb */
    { "MARA VOSS",     0.95f, 0.45f, 0.35f, 0.95f, 0.60f, 0.30f, 0.60f, 0.80f, "the ace: fast, tidy, hard to pass" },
    { "DEX KOMA",      0.78f, 0.95f, 0.60f, 0.60f, 0.50f, 0.90f, 0.40f, 0.50f, "the bruiser: leans on everyone" },
    { "JUNO BRAND",    0.85f, 0.55f, 0.95f, 0.50f, 0.30f, 0.40f, 0.55f, 0.70f, "the daredevil: lives in the oncoming lane" },
    { "OTTO LINDQVIST",0.80f, 0.50f, 0.25f, 0.85f, 0.95f, 0.50f, 0.50f, 0.40f, "the wall: sits in the line and does not move" },
    { "SABLE REYES",   0.85f, 0.65f, 0.50f, 0.70f, 0.50f, 0.60f, 0.50f, 0.90f, "the shadow: tows behind you, then boosts past" },
    { "KIT HALLORAN",  0.70f, 0.40f, 0.40f, 0.35f, 0.30f, 0.20f, 0.45f, 0.40f, "the rookie: quick on a good day, errors on a bad one" },
    { "BRUNO TEAGUE",  0.80f, 0.80f, 0.50f, 0.65f, 0.60f, 1.00f, 0.40f, 0.50f, "the grudge: never forgets a bump" },
    { "NELL OKAFOR",   0.88f, 0.30f, 0.45f, 0.90f, 0.55f, 0.20f, 0.90f, 0.60f, "the drifter: sideways through every bend" },
};
const AiCharacter *ai_character(int i) { return &CHARS[i < 0 ? 0 : i >= AI_NCHAR ? AI_NCHAR - 1 : i]; }
const char *br_ai_character_name(int idx) { return idx >= 0 && idx < AI_NCHAR ? CHARS[idx].name : ""; }

/* ---------------------------------------------------------------- race state: mode, difficulty, order of characters */
static int   g_mode = BR_AIMODE_RACE, req_mode, req_mode_set, g_rivals;
static float g_diff = 0.4f, req_diff = -9.0f;           /* req_diff: -9 = not requested; an event may ask for a negative difficulty (rivals handicapped) */
static int   perm[AI_NCHAR], next_char;

void  br_ai_set_mode(int m) { req_mode = m < 0 || m >= BR_AIMODE_COUNT ? BR_AIMODE_RACE : m; req_mode_set = 1; }
int   br_ai_mode(void) { return g_mode; }
void  br_ai_set_difficulty(float k) { req_diff = ai_clampf(k, -0.6f, 1.0f); }
float br_ai_difficulty(void) { return g_diff; }
int   ai_race_mode(void) { return g_mode; }
float ai_race_difficulty(void) { return g_diff; }
void  ai_race_note_eliminated(void) { if (g_mode == BR_AIMODE_RACE || g_mode == BR_AIMODE_SERIES) g_mode = BR_AIMODE_ELIM; }

void ai_race_begin(int rivals, int player_class)
{
    g_rivals = rivals;
    g_mode = req_mode_set ? req_mode : br_crash_mode() == BR_CRASHMODE_RAMPAGE ? BR_AIMODE_RAMPAGE : rivals == 1 ? BR_AIMODE_DUEL : rivals == 0 ? BR_AIMODE_HOTLAP : BR_AIMODE_RACE;
    req_mode_set = 0;
    if (req_diff > -5.0f) g_diff = req_diff;
    else {   /* inferred: rises with the class and with the track (the tour goes coast, city, mountain) */
        int ti = br_track_index();
        g_diff = ai_clampf(0.22f + 0.24f * (float)player_class + 0.03f * (float)(ti < 0 ? 0 : ti), 0.1f, 0.9f);
        if (g_mode == BR_AIMODE_DUEL) g_diff = ai_clampf(g_diff + 0.10f, 0.0f, 1.0f);
    }
    req_diff = -9.0f;
    for (int i = 0; i < AI_NCHAR; i++) perm[i] = i;
    for (int i = AI_NCHAR - 1; i > 0; i--) { int j = pg_rand_int(0, i); int t = perm[i]; perm[i] = perm[j]; perm[j] = t; }
    if (g_mode == BR_AIMODE_DUEL) {                    /* a duel rival is one of the three fastest and cleanest */
        static const int strong[3] = { 0, 7, 4 };
        perm[0] = strong[pg_rand_int(0, 2)];
        for (int i = 1; i < AI_NCHAR; i++) if (perm[i] == perm[0]) { perm[i] = perm[1 % AI_NCHAR] == perm[0] ? 3 : perm[1]; break; }
    }
    next_char = 0;
}
int ai_race_pick_character(int slot)
{
    (void)slot;
    return perm[(next_char++) % AI_NCHAR];
}
/* how far behind a leading player the character likes to run (s): the fast ones hold the pack's front, the rest are spread behind */
float ai_race_slot(int ch)
{
    const AiCharacter *k = ai_character(ch);
    return 0.25f + 0.9f * (1.0f - k->pace) + 0.25f * (1.0f - k->cons);
}

/* ---------------------------------------------------------------- pace of the pack */
#define EASE_FROM   0.55f      /* s ahead of the player at which a rival starts to ease                          */
#define EASE_SPAN   1.6f      /* s over which the full easing is reached                                        */
#define RB_DOWN     0.40f     /* share of its pace a rival far ahead gives up (GUESS, the reference only gives the result) */
#define RB_UP       0.15f     /* share of extra pace for a rival far behind: the catch-up factor limit          */
#define RB_HARD     6.5f      /* s ahead: held under the player's speed x 0.88                                  */

float ai_race_pace_mul(const BR_Car *c, AiDriver *d, float *vcap_out, int *catching)
{
    const BR_Car *P = br_player();
    const float clock = br_race_clock();
    float pm = 1.0f;
    int catch_up = 0;
    float vcap = c->hd->top_speed * c->hd->boost_speed * 0.995f;
    float lead = br_ai_gap_to_player(c->index);                 /* + = rival ahead of the player */
    int p_down = (P->flags & BR_CF_WRECKED) != 0;
    float dd = g_diff;
    float ease_from = EASE_FROM + AI_TUNE("EASEF", 1.2f) * dd, down = RB_DOWN * (1.0f - AI_TUNE("RBD", 0.5f) * dd);
    float slot = d->slot;
    if (g_mode == BR_AIMODE_DUEL) { ease_from = 1.0f; slot = 0.9f; down = 0.22f; }
    else if (g_mode == BR_AIMODE_RAMPAGE) { ease_from = 0.5f; slot = 0.15f + 0.2f * (float)(c->index % 4); down = 0.22f; }
    if (br_race_count() <= 1) { *catching = 0; *vcap_out = vcap; return 1.0f; }

    d->far_behind = 0;
    if (g_mode == BR_AIMODE_DUEL) {
        /* the duel is a match: the rival runs at its own pace and only eases when it is more than ~60 m clear (a distance, not a time, so it holds at every speed) */
        float gap_m = c->s_total - P->s_total;
        float vp = fmaxf(fabsf(P->speed), 20.0f);
        float dgap = AI_TUNE("DGAP", 60.0f), dspan = AI_TUNE("DSPAN", 80.0f);
        pm *= AI_TUNE("DUELP", 1.20f);
        if (gap_m > 0.0f) {
            float e = ai_clampf((gap_m - dgap) / dspan, 0.0f, 1.0f);
            if (p_down) e = fmaxf(e, ai_clampf((gap_m - 15.0f) / 40.0f, 0.0f, 1.0f));
            pm *= 1.0f - AI_TUNE("DUELD", 0.30f) * e;
            if (gap_m > dgap + dspan) vcap = fminf(vcap, fmaxf(10.0f, vp * (p_down ? 0.40f : AI_TUNE("DUELV", 0.93f))));
        } else if (!p_down) {
            float up = ai_clampf((-gap_m - AI_TUNE("DUPG", 30.0f)) / AI_TUNE("DUPS", 70.0f), 0.0f, 1.0f);       /* behind by more than ~30 m: catch up, boosting while it is behind */
            pm *= 1.0f + AI_TUNE("DUELU", 0.20f) * up;
            d->far_behind = d->is_rival && -gap_m > dgap;
            catch_up = up > 0.15f;
        }
    } else
    if (lead > 0.0f) {
        float e = ai_clampf((lead - ease_from) / EASE_SPAN, 0.0f, 1.0f);
        if (p_down) e = fmaxf(e, ai_clampf((lead - 0.25f) / 1.0f, 0.0f, 1.0f));
        pm *= 1.0f - down * e;
        if (lead > 3.0f) vcap = fminf(vcap, fmaxf(10.0f, fabsf(P->speed) * 0.6f));          /* far ahead: wait for the player */
        if (lead > (g_mode == BR_AIMODE_RAMPAGE ? 0.8f : g_mode == BR_AIMODE_DUEL ? 2.0f : 1.0f)) vcap = fminf(vcap, fmaxf(10.0f, fabsf(P->speed) * (p_down ? 0.40f : 0.92f)));
    } else if (!p_down) {
        float over = -lead - slot;
        float span = g_mode == BR_AIMODE_DUEL ? 2.0f : 1.2f;
        float up = ai_clampf(over / span, 0.0f, 1.0f);
        float up_max = (AI_TUNE("RBUP", 0.15f) + AI_TUNE("RBUPD", 0.0f) * dd) * (g_mode == BR_AIMODE_DUEL ? 1.3f : 1.0f);
        pm *= 1.0f + up_max * up;
        d->far_behind = g_mode != BR_AIMODE_HOTLAP && d->is_rival && -lead > slot + 1.0f;
        catch_up = up > 0.15f;
    }
    /* elimination: the one in last place near the lap line fights for its life */
    d->urgency = 0;
    if (g_mode == BR_AIMODE_ELIM && !br_race_eliminated(c->index)) {
        int n = br_race_count(), pl = br_race_place(c->index);
        if (n >= 3 && pl >= n - 1 && c->lap >= 1 && c->lap < br_race_lap_count()) {
            float to_line = br_track_length() - c->s;
            float u = ai_clampf(1.0f - to_line / (fmaxf(c->speed, 30.0f) * 28.0f), 0.0f, 1.0f);
            if (pl == n) u = fminf(1.0f, u * 1.15f); else u *= 0.6f;
            d->urgency = u;
            pm *= 1.0f + 0.06f * u;
            catch_up = catch_up || u > 0.3f;
            if (u > 0.2f) vcap = c->hd->top_speed * c->hd->boost_speed * 0.995f;
        }
    }
    /* never faster than the class can be */
    *catching = catch_up;
    *vcap_out = vcap;
    (void)clock;
    return pm;
}

int ai_race_rampage_respawn(BR_Car *c, float *s, float *d, float *speed)
{
    if (g_mode == BR_AIMODE_HOTLAP || c->role != BR_ROLE_RIVAL) return 0;
    const BR_Car *P = br_player();
    float ahead;
    float vp = fmaxf(fabsf(P->speed), 30.0f);
    if (g_mode == BR_AIMODE_RAMPAGE) ahead = pg_rand_range(45.0f, 80.0f);
    else ahead = -pg_rand_range(1.0f, 2.3f) * vp;                    /* a wrecked rival rejoins 1 to 2.3 s behind the player, out of its view, ghosted, at pack speed */
    AiRoad rd; *s = geo_advance(P->s, ahead); ai_road_at(*s, &rd);
    int lane = -1; int pick = pg_rand_int(0, 7);
    for (int k = 0; k < rd.n; k++) { int i = (pick + k) % rd.n; if (rd.dir[i] > 0) { lane = i; break; } }
    if (lane < 0) return 0;
    *d = rd.d[lane];
    *speed = g_mode == BR_AIMODE_RAMPAGE ? fmaxf(20.0f, 0.55f * fabsf(P->speed)) : fmaxf(20.0f, 0.95f * fabsf(P->speed));
    return 1;
}

/* ---------------------------------------------------------------- intents */
static int is_racer_obj(const AiObj *o) { return (o->kind == AI_K_RACER || o->kind == AI_K_PLAYER) && !o->ghost; }

static float squeeze(const AiObj *o, const AiObj *ob, int n, const AiExtent *x, int *dir_out)
{
    float space_r = x->w_hi - o->d + 1.0f, space_l = o->d - x->w_lo + 1.0f;
    int dir = space_r < space_l ? 1 : -1;
    float space = fminf(space_r, space_l);
    float score = ai_clampf(1.0f - space / 4.5f, 0.0f, 1.0f) * 0.7f;
    for (int k = 0; k < n; k++) {
        const AiObj *t = &ob[k];
        if (t->kind != AI_K_TRAFFIC && t->kind != AI_K_WRECK) continue;
        float side = (t->d - o->d) * (float)dir;
        if (t->s > o->s - 8.0f && t->s < o->s + 34.0f && side > 1.2f && side < 5.5f) { score += 0.55f; break; }
    }
    *dir_out = dir;
    return ai_clampf(score, 0.0f, 1.0f);
}

static void end_intent(AiDriver *d) { d->force_boost = 0; d->intent = AI_I_DRIVE; d->target = -1; d->has_d_want = 0; d->v_want = 0; d->intent_t = 0; }

void ai_race_intents(BR_Car *c, AiDriver *d, const AiObj *ob, int n, float dt)
{
    const float clock = br_race_clock();
    AiExtent x; ai_extent(c->s + 12.0f, c->half_wid, &x);
    d->intent_t -= dt;
    d->defend_cool -= dt; d->shove_cool -= dt; d->follow_cool -= dt;
    if (d->intent_t <= 0 && d->intent != AI_I_DRIVE && d->intent != AI_I_RECOVER) { if (!d->is_rival && d->intent == AI_I_SHOVE && getenv("BR_AIS_SHOVES")) pg_log("AISEND timeout"); end_intent(d); }

    /* ---- the start: a rolling grid.  Hold the lane for the first 2.5 s (the player is on the grid too) */
    if (d->is_rival && clock < 2.5f) { end_intent(d); d->has_d_want = 1; d->d_want = d->d_start; return; }

    /* ---- recovery after a scrape, a slide, a respawn */
    if (d->recover_t > 0.0f) { d->recover_t -= dt; if (d->intent != AI_I_RECOVER) end_intent(d); d->intent = AI_I_RECOVER; if (d->recover_t <= 0) end_intent(d); return; }
    if ((c->flags & (BR_CF_SCRAPING | BR_CF_ON_VERGE)) || fabsf(c->slip) > 0.38f) { end_intent(d); d->recover_t = 1.0f; d->intent = AI_I_RECOVER; return; }
    if (d->intent == AI_I_RECOVER) end_intent(d);

    const AiObj *tg = NULL;
    if (d->target >= 0) for (int k = 0; k < n; k++) if (ob[k].idx == d->target) { tg = &ob[k]; break; }

    /* ---- an intent in progress: keep it up to date, or end it */
    if (d->intent == AI_I_SHOVE || d->intent == AI_I_REVENGE) {
        if (!tg || !is_racer_obj(tg) || tg->s > 100.0f || tg->s < -12.0f || fabsf(tg->d - c->d) > 9.0f) { if (!d->is_rival && getenv("BR_AIS_SHOVES")) pg_log("AISEND lost tg=%d s=%.0f dlat=%.1f t_left=%.1f", tg ? tg->idx : -1, tg ? tg->s : 0.0f, tg ? fabsf(tg->d - c->d) : 0.0f, d->intent_t); end_intent(d); d->shove_cool = 2.0f; }
        else {
            float hw = c->half_wid + tg->hw;
            { int nd; squeeze(tg, ob, n, &x, &nd); if (nd != d->push_dir && tg->s > 2.0f) d->push_dir = nd; }
            float aim = tg->d - (float)d->push_dir * (tg->s > 4.0f ? hw + 0.5f : hw - 1.3f);
            if (!d->is_rival && getenv("BR_AIS_SHOVES")) pg_log("AISSTEP t=%.1f tgt=%d s=%.1f tgt_d=%.1f me_d=%.1f aim=%.1f vs=%.1f me_v=%.1f wlo=%.1f whi=%.1f", br_race_clock(), tg->idx, tg->s, tg->d, c->d, aim, tg->vs, c->speed, x.w_lo, x.w_hi);
            d->d_want = ai_clampf(aim, x.w_lo, x.w_hi); d->has_d_want = 1;
            d->v_want = tg->s > 4.0f ? tg->vs + 16.0f : tg->vs + 4.0f;
            d->force_boost = tg->s > 4.0f;
            return;
        }
    } else if (d->intent == AI_I_DEFEND) {
        if (!tg || tg->s > -2.0f || tg->s < -34.0f) end_intent(d);
        else { d->d_want = ai_clampf(tg->d, x.w_lo, x.w_hi); d->has_d_want = 1; return; }
    } else if (d->intent == AI_I_FOLLOW) {
        if (!tg || !is_racer_obj(tg) || tg->s < 3.0f || tg->s > 55.0f || fabsf(tg->d - c->d) > 4.0f) { end_intent(d); }
        else if (d->intent_t < 0.6f || br_boost_frac(c) > 0.85f) {            /* done towing: pull out and pass with boost */
            float side = (tg->d - x.w_lo) > (x.w_hi - tg->d) ? -1.0f : 1.0f;
            d->d_want = ai_clampf(tg->d + side * 3.4f, x.w_lo, x.w_hi); d->has_d_want = 1;
            d->intent = AI_I_PASS; d->intent_t = 2.6f; d->v_want = 0; d->follow_cool = 6.0f;
            return;
        } else { d->d_want = ai_clampf(tg->d, x.w_lo, x.w_hi); d->has_d_want = 1; return; }
    } else if (d->intent == AI_I_PASS) {
        return;
    }
    if (d->intent == AI_I_DRIVE) { d->has_d_want = 0; d->v_want = 0; }

    /* ---- choose a new intent among the racers in reach */
    float ag = d->aggr_now;
    int hunting = !d->is_rival && g_mode == BR_AIMODE_RAMPAGE;
    if (ag < 0.03f && !hunting && d->follow_cool > 0) return;
    float best_w = 0.0f; int best_k = -1, best_kind = 0, best_dir = 0;
    for (int k = 0; k < n; k++) {
        const AiObj *o = &ob[k];
        if (!is_racer_obj(o)) continue;
        if (!d->is_rival && o->kind == AI_K_PLAYER) continue;
        float dlat = fabsf(o->d - c->d);
        if (d->is_rival) {
            float g = o->idx < BR_MAX_RACERS ? d->grudge[o->idx] : 0.0f;
            /* revenge */
            if (g > 0.45f && d->shove_cool <= 0 && o->s > -8.0f && o->s < 38.0f && dlat < 7.0f) {
                float w = d->grudge_k * g * 1.4f * dt * (o->kind == AI_K_PLAYER ? 4.0f : 1.2f) * AI_TUNE("REVG", 1.0f);
                if (w > best_w && pg_randf() < w) { int dir; squeeze(o, ob, n, &x, &dir); best_w = w; best_k = k; best_kind = 2; best_dir = dir; }
            }
            /* opportunistic shove */
            if (d->shove_cool <= 0 && ag > 0.03f && o->s > -6.0f && o->s < 30.0f && dlat < 6.5f) {
                int dir; float sc = squeeze(o, ob, n, &x, &dir);
                float rate = ag * (0.035f + 0.55f * sc);
                if (o->kind == AI_K_PLAYER) rate *= AI_TUNE("AGGP", 0.7f) * (AI_TUNE("AGGP0", 0.8f) + AI_TUNE("AGGP1", 1.2f) * g_diff); else rate *= AI_TUNE("AGGR", 0.15f);     /* rivals mostly leave each other alone: the player is the target */
                if (g_mode == BR_AIMODE_RAMPAGE) rate *= o->kind == AI_K_PLAYER ? 2.2f : 1.4f;
                if (d->urgency > 0.3f && o->s > 2.0f) rate *= 1.0f + 3.0f * d->urgency;
                float w = rate * dt;
                if (w > best_w && pg_randf() < w) { best_w = w; best_k = k; best_kind = 1; best_dir = dir; }
            }
            /* defend against a chaser that is closing */
            if (d->defend_cool <= 0 && o->s < -5.0f && o->s > -26.0f && dlat < 4.5f && o->vs > c->speed - 2.0f && best_kind == 0) {
                float w = d->defend * (0.25f + 0.75f * ag) * 0.9f * dt;
                if (pg_randf() < w) { best_k = k; best_kind = 3; best_w = w; }
            }
        } else {
            /* the autopilot: hunt a rival ahead or alongside (not at the start) */
            if (clock > 8.0f && d->shove_cool <= 0 && o->s > -5.0f && o->s < AI_TUNE("HUNTS", 55.0f) && dlat < AI_TUNE("HUNTL", 9.0f)) {
                int dir; float sc = squeeze(o, ob, n, &x, &dir);
                float rate = d->skill_aggr * (1.5f + 2.0f * sc) * AI_TUNE("HUNTR", 1.0f);
                if (hunting) rate = d->skill_aggr * (3.0f + 2.0f * sc);
                float w = rate * dt;
                if (w > best_w && pg_randf() < w) { best_w = w; best_k = k; best_kind = 1; best_dir = dir; }
            }
        }
        /* slipstream a racer ahead while the bar is low */
        if (best_kind == 0 && d->follow_cool <= 0 && o->s > 8.0f && o->s < 45.0f && dlat < 2.2f && o->vs > c->speed * 0.8f && br_boost_frac(c) < 0.7f) {
            float w = (0.20f + 0.45f * d->boost_k) * dt;
            if (pg_randf() < w) { best_k = k; best_kind = 4; best_w = w; }
        }
    }
    if (best_k < 0) return;
    const AiObj *o = &ob[best_k];
    d->target = o->idx;
    switch (best_kind) {
    case 1: case 2:
        if (!d->is_rival && getenv("BR_AIS_SHOVES")) pg_log("AISSHOVE t=%.0f tgt=%d s=%.1f d=%.1f me_d=%.1f dir=%d", br_race_clock(), o->idx, o->s, o->d, c->d, best_dir);
        d->intent = best_kind == 2 ? AI_I_REVENGE : AI_I_SHOVE; d->intent_t = d->is_rival ? pg_rand_range(3.6f, 5.0f) : pg_rand_range(5.5f, 7.5f); d->push_dir = best_dir;
        br_ai_funnel_attempt(0);
        d->shove_cool = d->is_rival ? 6.0f : ai_clampf(5.0f - 4.5f * d->skill_aggr, 0.4f, 5.0f); if (best_kind == 2) d->grudge[o->idx] *= 0.5f;
        break;
    case 3: d->intent = AI_I_DEFEND; d->intent_t = pg_rand_range(1.4f, 2.2f); d->defend_cool = 3.5f; break;
    case 4: d->intent = AI_I_FOLLOW; d->intent_t = pg_rand_range(4.0f, 7.0f); d->follow_cool = 4.0f; break;
    default: break;
    }
}

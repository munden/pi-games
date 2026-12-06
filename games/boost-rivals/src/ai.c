/* ai.c - the rival drivers: lifecycle, the public API of br.h ("AI additions"), and the per-tick loop that wraps the shared driver brain
 * (ai_brain.c) with what only a rival has: a character, the pack's pace, a grudge, a rolling start, recovery after a respawn.
 *
 * A rival is an ordinary car driven through the same BR_Controls struct as the player (br_car_step does the rest).  The pieces:
 *   ai_road.c    lanes and extents (any lane count)     drive_line.c  speed profile, racing line, steering
 *   ai_plan.c    perception and the candidate planner   ai_brain.c    one driver per tick
 *   ai_race.c    characters, intents, pack management   (this file)   the rival loop, never-stuck, API
 * See the "AI" section of the README for the design and the measured numbers. */
#include "ai_priv.h"

#include <stdio.h>
#include <string.h>

int br_drive_standin(int car);

#define STUCK_S        2.2f
#define RECOV_STUCK_S  3.0f          /* no 6 m of progress for this long: reset to the race path */
#define RECOV_WRONG_S  2.5f          /* facing / driving the wrong way for this long: reset */
static int g_recov_stuck, g_recov_wrong;
int  br_ai_recoveries(int *stuck, int *wrong) { if (stuck) *stuck = g_recov_stuck; if (wrong) *wrong = g_recov_wrong; return g_recov_stuck + g_recov_wrong; }
void br_ai_recoveries_clear(void) { g_recov_stuck = g_recov_wrong = 0; }

static AiDriver drv[BR_MAX_RACERS];
static float g_aggr = 0.6f, g_skill = 1.0f;
static int   frozen;

void br_ai_set_aggression(float k) { g_aggr = ai_clampf(k, 0.0f, 1.0f); }
void br_ai_set_skill(float k) { g_skill = ai_clampf(k, 0.9f, 1.1f); }
void br_ai_freeze(int on) { frozen = on != 0; }

float br_ai_gap_to_player(int i)
{
    const BR_Car *cs = br_cars();
    if (i < 0 || i >= BR_MAX_RACERS || cs[i].role != BR_ROLE_RIVAL) return 0.0f;
    float v = fmaxf(fabsf(cs[BR_PLAYER].speed), 25.0f);
    return (cs[i].s_total - cs[BR_PLAYER].s_total) / v;
}

int br_ai_character(int car) { return car >= 1 && car < BR_MAX_RACERS && br_cars()[car].role == BR_ROLE_RIVAL ? drv[car].char_idx : -1; }
const char *br_ai_name(int car) { int k = br_ai_character(car); return k >= 0 ? ai_character(k)->name : ""; }
int br_ai_intent(int car)
{
    if (car < 1 || car >= BR_MAX_RACERS || br_cars()[car].role != BR_ROLE_RIVAL) return BR_AIINT_DRIVE;
    int i = drv[car].intent;
    if (i == AI_I_DRIVE && drv[car].wrong) return BR_AIINT_WRONG;
    return i;
}

/* dev: the state of a rival's driver brain, for the stats harness */
void ai_debug_line(int car, char *buf, int n)
{
    if (car < 1 || car >= BR_MAX_RACERS) { buf[0] = 0; return; }
    const AiDriver *d = &drv[car];
    const BR_Car *c = &br_cars()[car];
    snprintf(buf, (size_t)n, "v=%.0f vt=%.0f allow=%.0f gap=%.0f vobs=%.0f danger=%.2f obs=%d d=%.1f goal=%.1f cmd=%.1f wrong=%d lapse=%.1f mist=%.1f(%d) nob=%d plan_ch=%d rec=%.1f ghost=%d int=%d",
             c->speed, d->v_target, d->v_allow > 1e8f ? 999.0f : d->v_allow, d->gap_ahead > 1e8f ? 999.0f : d->gap_ahead, d->v_obs, d->danger, d->obs_car, c->d, d->d_goal, d->d_cmd,
             d->wrong, d->lapse_t, d->mistake_t, d->mistake_kind, d->nob, d->changing, d->recover_t, br_drive_ghost(car), d->intent);
}

/* dev: what a rival's driver knows about the cars around it (those within 15 m behind to 90 m ahead), for the stats harness */
void ai_debug_objs(int car, char *buf, int n)
{
    buf[0] = 0;
    if (car < 1 || car >= BR_MAX_RACERS) return;
    const AiDriver *d = &drv[car];
    int o = 0;
    for (int k = 0; k < d->nob && o < n - 48; k++) {
        const AiObj *b = &d->ob[k];
        if (b->s < -15.0f || b->s > 90.0f) continue;
        o += snprintf(buf + o, (size_t)(n - o), " [%c%d s%.0f d%.1f v%.0f%s]", b->kind == AI_K_TRAFFIC ? 'T' : b->kind == AI_K_RACER ? 'R' : b->kind == AI_K_PLAYER ? 'P' : 'W', b->idx, b->s, b->d, b->vs, b->t_lc > 0 ? "lc" : "");
    }
}

/* ---------------------------------------------------------------- lifecycle */
int br_ai_init(void)
{
    memset(drv, 0, sizeof drv);
    br_line_init();
    /* the race itself is set up by main.c's br_race_start() / flow's setup_race() through br_race_setup() */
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
    br_line_sync();
    AiDriver *r = &drv[idx];
    memset(r->grudge, 0, sizeof r->grudge);
    int ch = ai_race_pick_character(slot_hint);
    ai_driver_setup(r, ch, ai_race_difficulty(), 1);
    r->slot = ai_race_slot(ch);
    ai_driver_reset(r, c);
    r->d_start = d;
    return idx;
}
void br_ai_removed(int i)
{
    if (i < 0 || i >= BR_MAX_RACERS) return;
    int ch = drv[i].char_idx;
    memset(&drv[i], 0, sizeof drv[i]);
    drv[i].char_idx = ch;
}
void br_ai_respawned(int i)
{
    if (i < 0 || i >= BR_MAX_RACERS) return;
    AiDriver *r = &drv[i];
    float g[BR_MAX_RACERS]; memcpy(g, r->grudge, sizeof g);
    ai_driver_reset(r, &br_cars()[i]);
    memcpy(r->grudge, g, sizeof g);
    r->recover_t = 3.5f; r->stuck_t = 0; r->drift_cool = 2.0f;
}

void br_ai_notice_hit(int victim, int by, float closing)
{
    if (victim < 1 || victim >= BR_MAX_RACERS || by < 0 || by >= BR_MAX_RACERS || victim == by) return;
    AiDriver *r = &drv[victim];
    float *g = &r->grudge[by];
    *g = ai_clampf(*g + (0.12f + 0.20f * r->grudge_k) + 0.02f * closing, 0.0f, 1.0f);
}
void br_ai_notice_wreck(int victim, int culprit)
{
    if (victim < 1 || victim >= BR_MAX_RACERS || culprit < 0 || culprit >= BR_MAX_RACERS) return;
    drv[victim].grudge[culprit] = 1.0f;
}

void br_ai_update(void)
{
    if (br_game()->mode != BR_MODE_DRIVE) return;
    float dt = br_dt();
    for (int i = 1; i < BR_MAX_RACERS; i++) {
        AiDriver *r = &drv[i];
        float decay = 0.045f * (1.3f - r->grudge_k) * dt;
        for (int j = 0; j < BR_MAX_RACERS; j++) r->grudge[j] = fmaxf(0.0f, r->grudge[j] - decay);
    }
}

/* a wreck right ahead in the car's way: it is a queue, not a fault (wrecks leave: rivals' after their cutaway, traffic wrecks after RIVAL_JAM_T in traffic.c) */
static int wreck_ahead(const BR_Car *c)
{
    const BR_Car *cs = br_cars();
    for (int j = 0; j < BR_MAX_CARS; j++) {
        const BR_Car *o = &cs[j];
        if (o == c || o->role == BR_ROLE_NONE || !(o->flags & BR_CF_WRECKED) || o->wreck_t > 9.0f) continue;
        float a = br_track_pdelta(c->s, o->s);
        if (a > -3.0f && a < 25.0f && fabsf(o->d - c->d) < 6.0f) return 1;
    }
    return 0;
}

/* a wreck (still leaving) anywhere close around the car: spinning and turning round beside it is part of the same queue */
static int wreck_near(const BR_Car *c)
{
    const BR_Car *cs = br_cars();
    for (int j = 0; j < BR_MAX_CARS; j++) {
        const BR_Car *o = &cs[j];
        if (o == c || o->role == BR_ROLE_NONE || !(o->flags & BR_CF_WRECKED) || o->wreck_t > 9.0f) continue;
        if (fabsf(br_track_pdelta(c->s, o->s)) < 22.0f && fabsf(o->d - c->d) < 8.0f) return 1;
    }
    return 0;
}

/* A stuck rival is put back where the player cannot watch it appear: within the player's close view (a little behind it to 160 m ahead) it rejoins 1 to 2.3 s behind the
 * player, ghosted, at pack speed (the straggler rule); out of view it is simply moved a little further along the road. */
static void respawn_fair(BR_Car *c, float speed, float ahead)
{
    float rel = br_track_pdelta(br_player()->s, c->s);
    if (rel > -40.0f && rel < 160.0f && br_race_clock() > 6.0f) br_drive_respawn(c, 0.95f * fabsf(br_player()->speed));
    else br_drive_respawn_ahead(c, speed, ahead);
}

/* ---------------------------------------------------------------- one rival */
static void think_one(BR_Car *c, AiDriver *d, float dt)
{
    const float clock = br_race_clock();
    int mode = ai_race_mode();
    float dd = ai_race_difficulty();

    /* pack management */
    float vcap; int catching;
    float pm = ai_race_pace_mul(c, d, &vcap, &catching);
    d->pace_mul = pm * g_skill;
    d->catching = catching;
    /* the rolling start: hold the grid speed for the first second (the player is under the intro camera too) */
    if (clock < 1.0f) { float v0 = br_track_rules()->start_speed; vcap = fminf(vcap, v0 * 1.03f); }
    /* a rival that just came back from a wreck drives gently for a while */
    if (d->recover_t > 0) d->pace_mul *= 0.90f + 0.10f * ai_clampf(1.0f - d->recover_t / 3.5f, 0.0f, 1.0f);
    d->v_cap = vcap;

    /* aggression: by character, mode and difficulty; none at the start, none while recovering */
    float ramp = ai_clampf((clock - 8.0f) / 12.0f, 0.0f, 1.0f);
    float mm = mode == BR_AIMODE_RAMPAGE ? 1.7f : mode == BR_AIMODE_DUEL ? AI_TUNE("DUELA", 1.6f) : mode == BR_AIMODE_ELIM ? 1.0f + 0.8f * d->urgency : 1.0f;
    float ag = d->aggr * (g_aggr / 0.6f) * (0.45f + 0.9f * dd) * mm * ramp;
    if (d->recover_t > 0) ag = 0;
    d->aggr_now = ai_clampf(ag, 0.0f, 1.0f);
    if (d->aggr_now < 0.02f) d->v_want = 0;

    /* pressure: a rival with the player on its bumper makes mistakes (the reference rivals crash under pressure); the wreck is credited to the
     * player by the contact code (br_drive_pressure_by).  Much more in rampage, where the rivals are there to be taken down. */
    float mr0 = d->mistake_rate;
    if (mode == BR_AIMODE_DUEL) d->mistake_rate *= AI_TUNE("DUELM", 0.25f);   /* the duel rival is the clean one: it should not decide the duel by wrecking in traffic */
    if (clock > 8.0f && br_drive_pressure_by(c->index) == BR_PLAYER) d->mistake_rate = d->mistake_rate * (mode == BR_AIMODE_RAMPAGE ? 16.0f : 5.0f) * (0.6f + 0.8f * (1.0f - d->cons)) + 0.02f;
    BR_Controls o;
    ai_drive(c, d, &o, dt);
    d->mistake_rate = mr0;
    c->ctl = o;

    /* the safety net: a rival that has made no progress for RECOV_STUCK_S, or has faced (or driven) the wrong way for RECOV_WRONG_S, is put back on the race path
     * (br_drive_respawn: br_track_nearest_race, a free lane, ghosted).  Wrecks, ghosts, the stand-in and the finished are not judged. */
    {
        int judged = clock > 3.0f && !(c->flags & (BR_CF_WRECKED | BR_CF_GHOST)) && !br_drive_standin(c->index) && !br_race_finished(c->index) && !br_race_eliminated(c->index);
        if (!judged) { d->wrong_t = 0; d->noprog_t = 0; d->prog_ref = c->s_total; }
        else {
            BR_TrackPoint tp; br_track_at(c->s, &tp);
            float da = c->heading - tp.yaw; while (da > PG_PI) da -= PG_TAU; while (da < -PG_PI) da += PG_TAU;
            int wrong = (fabsf(da) > 2.0f && fabsf(c->speed) > 2.0f) || c->speed < -3.0f;
            d->wrong_t = wrong ? d->wrong_t + ((c->speed < -3.0f && fabsf(da) <= 2.0f) || wreck_near(c) ? 0.4f * dt : dt) : 0.0f;
            if (c->s_total - d->prog_ref > 6.0f) { d->prog_ref = c->s_total; d->noprog_t = 0; } else d->noprog_t += wreck_ahead(c) ? 0.3f * dt : dt;
            int is_wrong = d->wrong_t > RECOV_WRONG_S, is_stuck = d->noprog_t > RECOV_STUCK_S;
            if (is_wrong || is_stuck) {
                if (is_wrong) g_recov_wrong++; else g_recov_stuck++;
                if (getenv("BR_AIS_ROWS")) pg_log("AISRECOV car %d %s at s=%.0f d=%.1f v=%.1f t=%.0f int=%d vwant=%.0f vcap=%.0f fl=%x strand=%d", c->index, is_wrong ? "wrong way" : "no progress", c->s, c->d, c->speed, clock, d->intent, d->v_want, d->v_cap, (unsigned)c->flags, br_track_strand(c->s));
                if (getenv("BR_AIS_RECDBG")) {
                    const BR_Car *cs = br_cars();
                    for (int j = 0; j < BR_MAX_CARS; j++) {
                        const BR_Car *o = &cs[j];
                        if (j == c->index || o->role == BR_ROLE_NONE) continue;
                        float ds = br_track_delta(c->s, o->s);
                        if (fabsf(ds) < 30.0f) pg_log("  RECNEAR car %d role %d ds=%.1f d=%.1f v=%.1f fl=%x wreck_t=%.1f", j, o->role, ds, o->d, o->speed, (unsigned)o->flags, o->wreck_t);
                    }
                }
                d->wrong_t = 0; d->noprog_t = 0;
                br_traffic_free_parked_near(c, 14.0f);
                respawn_fair(c, 20.0f, fmaxf(18.0f, 0.55f * fabsf(br_player()->speed)));
                return;
            }
        }
    }
    /* never stuck */
    if (fabsf(c->speed) < 4.0f && clock > 5.0f) { d->stuck_t += wreck_ahead(c) ? 0.3f * dt : dt; if (d->stuck_t > 1.2f && d->stuck_t < 1.2f + dt * 1.5f) br_traffic_free_parked_near(c, 14.0f); if (d->stuck_t > STUCK_S) { d->stuck_t = 0; respawn_fair(c, 22.0f, 30.0f); } }
    else d->stuck_t = 0;

    /* a straggler: more than 5.5 s behind the player for a few seconds (far out of its view) rejoins 1 to 2.3 s behind it, ghosted, at pack speed */
    {
        static float strag_t[BR_MAX_CARS];
        int i = c->index;
        float lead = br_ai_gap_to_player(i);
        if (clock > 15.0f && lead < (mode == BR_AIMODE_RAMPAGE ? -2.5f : -AI_TUNE("STRAG", 4.0f)) && !(br_player()->flags & BR_CF_WRECKED) && !(c->flags & (BR_CF_WRECKED | BR_CF_GHOST))) {
            strag_t[i] += dt;
            if (strag_t[i] > AI_TUNE("STRAGT", 2.0f)) { strag_t[i] = -10.0f; if (getenv("BR_AIS_DBG")) pg_log("STRAG car %d lead %.1f t=%.0f", i, lead, clock); { float s0 = c->s, t0 = c->s_total; br_drive_respawn(c, 0.95f * fabsf(br_player()->speed)); if (getenv("BR_AIS_DBG")) pg_log("STRAGR car %d s %.0f->%.0f total %.0f->%.0f player s=%.0f total=%.0f", i, s0, c->s, t0, c->s_total, br_player()->s, br_player()->s_total); } }
        } else if (strag_t[i] < 0.0f) strag_t[i] = fminf(0.0f, strag_t[i] + dt);
        else strag_t[i] = 0.0f;
    }
}

static Uint64 prof_ticks; static long prof_n;
double ai_prof_us(void) { return prof_n ? (double)prof_ticks * 1.0e6 / (double)SDL_GetPerformanceFrequency() / (double)prof_n : 0.0; }
static void br_ai_think_impl(float dt);
void br_ai_think(float dt)
{
    Uint64 t0 = SDL_GetPerformanceCounter();
    br_ai_think_impl(dt);
    prof_ticks += SDL_GetPerformanceCounter() - t0; prof_n++;
}
static void br_ai_think_impl(float dt)
{
    BR_Car *cs = br_cars();
    for (int i = 1; i < BR_MAX_RACERS; i++) {
        BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_RIVAL || c->ai_i[7] == BR_DEV_DUMMY) continue;
        if (c->flags & BR_CF_WRECKED) { memset(&c->ctl, 0, sizeof c->ctl); continue; }
        if (br_drive_standin(i) || frozen) { memset(&c->ctl, 0, sizeof c->ctl); c->ctl.brake = 1.0f; continue; }
        think_one(c, &drv[i], dt);
    }
}

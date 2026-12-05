/* ai_priv.h - internals of the computer drivers (rivals, the dev autopilot) and of the traffic.  Not part of the contract with other
 * modules (that is the "AI additions" block at the end of br.h).
 *
 * The pieces:
 *   ai_road.c    the road as the drivers see it: lanes at s (count, centres, directions), drivable extents.  The ONLY place that knows how
 *                lanes are described: when the track engine changes (2..6 lanes, one-way, divided carriageways) it is fixed here.
 *   drive_line.c curvature-limited speed profile per class, racing line, pure pursuit, speed controller (tables rebuilt when the track changes)
 *   ai_plan.c    perception (objects with kinematics, both directions) and the candidate-path planner (safety, progress, line, intent)
 *   ai_brain.c   one driver: perception lapses, plan, speed, steering, drifting, boost.  Shared by rivals and by the autopilot
 *   ai_race.c    racecraft: intents (pass, defend, shove, revenge, slipstream), pack management ("rubber band"), modes, characters
 *   ai.c         lifecycle, the public API of br.h, the rival loop
 *   traffic.c / traffic_flow.c / traffic_cross.c   the traffic */
#ifndef AI_PRIV_H
#define AI_PRIV_H

#include "br.h"
#include "drive_priv.h"

#define AI_MAX_LANES 8
#define AI_MAX_OBJ   24
#define AI_MAX_CAND  12
#define AI_FORK_MAX  12

static inline float ai_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float ai_sqr(float x) { return x * x; }
static inline float ai_smooth(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3.0f - 2.0f * x); }

/* a tuning constant that a developer can override with the environment variable BR_T_<name> (read once; ignored when unset): the balance work
 * of the README ("Balance and QA") was done with these, the defaults are the shipped values. */
#define AI_TUNE(name, def) ({ static int tl_; static float tv_; if (!tl_) { tl_ = 1; const char *te_ = getenv("BR_T_" name); tv_ = te_ && *te_ ? (float)atof(te_) : (float)(def); } tv_; })

/* ================================================================ road (ai_road.c) */
typedef struct {
    int   n;                          /* lanes at s                                                               */
    float d[AI_MAX_LANES];            /* lane centre offsets, d > 0 = right of the direction of play               */
    int   dir[AI_MAX_LANES];          /* +1 with the play direction, -1 oncoming                                   */
    float lane_w;                     /* lane width                                                               */
    float wall;                       /* half width to the barrier at s                                           */
    int   n_with, n_onc;              /* lanes by direction                                                       */
    int   oneway;                     /* no oncoming lane here                                                    */
    int   divided;                    /* oncoming lanes exist but cannot be entered (median)                      */
    float w[AI_MAX_LANES];            /* lane width now (a tapering lane is narrower)                              */
    float ends[AI_MAX_LANES];         /* metres until the lane ends (999 = lasts)                                  */
    unsigned char kind[AI_MAX_LANES]; /* BR_LANE_* bits                                                           */
    float wall_l, wall_r;             /* barrier distance each side (open sides read wider)                       */
    float el, er;                     /* asphalt edges, el <= 0 <= er                                             */
    float park_l, park_r;             /* parking lane widths                                                      */
} AiRoad;
void ai_road_at(float s, AiRoad *r);

/* what a car of half width hw may use: centre offsets */
typedef struct {
    float w_lo, w_hi;                 /* the with-direction carriageway (lo = left / negative d, hi = right)       */
    float a_lo, a_hi;                 /* the whole drivable road (both directions when crossing is allowed)         */
    int   can_cross;                  /* the oncoming lanes may be used                                            */
} AiExtent;
void ai_extent(float s, float hw, AiExtent *e);
int  ai_lane_nearest(const AiRoad *r, float d, int dir);       /* index of the lane centre nearest to d among lanes of that direction, -1 none */

/* ================================================================ perception (ai_plan.c) */
enum { AI_K_TRAFFIC, AI_K_RACER, AI_K_PLAYER, AI_K_WRECK };
typedef struct {
    int   idx, kind;
    float s;                          /* centre distance along MY travel direction (+ = ahead)                       */
    float d;                          /* lateral offset                                                              */
    float vs;                         /* ground speed along my travel direction (negative = coming toward me)         */
    float d_target, t_lc;             /* it is moving laterally to d_target and arrives in t_lc seconds (0 = no)      */
    float hl, hw;
    float age;                        /* a wreck: seconds since it crashed                                           */
    float mass;
    uint8_t ghost;
} AiObj;
int ai_gather(const BR_Car *me, AiObj *out, int max, float behind, float ahead, float onc_ahead);

typedef struct {
    float d0, v, hl, hw;
    float lat_margin;                 /* edge gap a driver wants to keep to something it passes (m)                  */
    float head_t;                     /* following time gap (s)                                                      */
    float gap_min;                    /* following distance at standstill speed (m)                                  */
    float racer_gap_min;              /* the same behind a racer                                                     */
    float horizon;                    /* planning horizon (s)                                                        */
    float cand[AI_MAX_CAND]; int ncand;
    float d_line;                     /* wanted offset: racing line / intent                                         */
    float d_prev;                     /* the previous goal                                                            */
    float v_ref;                      /* the speed this driver would like to hold                                    */
    float w_line;                     /* weight of the distance from d_line                                          */
    float wrong_cost;                 /* cost of being in the oncoming half                                          */
    float brake;                      /* braking the driver plans on (m/s^2)                                         */
    float contact_ok;                 /* 0..1: willing to touch racers                                               */
    int   ignore, ignore2;            /* car indices ignored (shove target)                                          */
    const AiExtent *ext;
    float lat_rate;                   /* lateral speed used to model the lane change (m/s)                           */
    int   commit;                     /* keep d_prev unless there is danger                                          */
} AiPlanIn;
typedef struct {
    float d_goal;
    float v_allow;                    /* speed limit from what is ahead in the chosen path (1e9 = none)              */
    float gap;                        /* bumper gap to the one that limits it                                         */
    float v_obs;
    int   obs;                        /* its car index, -1                                                           */
    float danger;                     /* 0..1+ remaining collision risk of the chosen path                           */
    float cost;
    int   wrong;                      /* the goal is in the oncoming half                                             */
    int   changing;                   /* the goal differs from where the car is by more than 0.6 m                    */
} AiPlanOut;
void ai_plan(const AiPlanIn *in, const AiObj *ob, int n, AiPlanOut *out);

/* ================================================================ characters and drivers (ai_race.c, ai_brain.c) */
typedef struct {
    const char *name;
    float pace, aggr, risk, cons, defend, grudge;       /* the six stats, 0..1                                        */
    float drift, boost;                                  /* taste for drifting long bends, for burning boost           */
    const char *blurb;
} AiCharacter;
#define AI_NCHAR 8
const AiCharacter *ai_character(int i);

enum { AI_I_DRIVE, AI_I_FOLLOW, AI_I_PASS, AI_I_DEFEND, AI_I_SHOVE, AI_I_REVENGE, AI_I_RECOVER, AI_I_WRONG, AI_I_COUNT };

typedef struct AiDriver {
    /* ---- the character, scaled by difficulty and mode at the start of the race (ai_driver_setup) */
    float pace, aggr, risk, cons, defend, grudge_k, drift_p, boost_k;
    float pace_f;                     /* fraction of the curvature-limited speed the driver uses                     */
    float notice_m;                   /* how far it sees things that matter                                          */
    float lapse_rate, mistake_rate;   /* inattention episodes and driving mistakes per second                         */
    float lat_margin, head_t;         /* the room it leaves to what it passes, its following time gap                 */
    int   is_rival, char_idx, allow_oncoming;
    float wander;                     /* a personal habit of lateral position (m): keeps the field from lining up      */
    float skill_aggr;                 /* autopilot: appetite for takedowns 0..1                                       */
    /* ---- set by the caller before every ai_drive() */
    float pace_mul;                   /* pack management: multiplies the profile speed                                */
    float v_cap;                      /* absolute speed cap (the class's boosted top), 0 = none                        */
    float aggr_now;                   /* aggression 0..1 after mode, difficulty and the start of the race             */
    float d_ahead_extra;              /* extra following distance (a driver that is backing off)                      */
    int   no_drift, no_boost, force_boost, far_behind;
    /* ---- racecraft state (ai_race.c) */
    int   target;                     /* car to shove / defend against / follow, -1                                    */
    int   intent;                     /* AI_I_*                                                                       */
    float intent_t;                   /* s left of the intent                                                         */
    float d_want; int has_d_want;     /* intent offset                                                                */
    float v_want;                     /* intent speed (a shove closes at this), 0 = none                              */
    float defend_cool, shove_cool, follow_cool;
    float grudge[BR_MAX_RACERS];
    int   push_dir;
    /* ---- driving state */
    float d_cmd, d_vel, d_goal, d_prev, steer_est, drift_cool, plan_t, lapse_t, recover_t, stuck_t, mistake_t, mistake_dir, boost_hold;
    int   mistake_kind, tap_ticks;
    float v_allow, gap_ahead, v_obs, danger;
    int   obs_car, wrong, changing, catching;
    float v_target, v_prof;
    int   boosting_plan, ticks;
    AiObj ob[AI_MAX_OBJ];
    int   nob;
    float follow_t, slot, d_start, urgency;
    /* ---- forks (ai_fork.c) */
    int8_t fork_pick[AI_FORK_MAX];    /* per branch strand: -1 undecided, 0 stay on the spine, 1 take the branch */
    float  fork_t[AI_FORK_MAX];       /* s_total when it was decided                                              */
    int    fork_on;                   /* committed to fk and still on the spine before the merge                  */
    BR_Branch fk; float fk_d;         /* the branch and the lane (its own frame) the driver heads for             */
    int    last_strand;
    /* ---- the safety net (ai.c): a rival that faces the wrong way, or makes no progress, for a few seconds is put back on the race path */
    float  wrong_t, noprog_t, prog_ref, prog_t;
} AiDriver;
int br_ai_recoveries(int *stuck, int *wrong);                /* dev: rivals reset by the safety net since the counters were cleared */
void br_ai_recoveries_clear(void);

void  ai_driver_reset(AiDriver *d, const BR_Car *c);
void  ai_driver_setup(AiDriver *d, int char_idx, float difficulty, int is_rival);
/* one tick of one driver: fills c->ctl-like output.  `plan_now` = replan this tick */
void  ai_drive(BR_Car *c, AiDriver *d, BR_Controls *out, float dt);
void  ai_debug_line(int car, char *buf, int n);
void  ai_debug_objs(int car, char *buf, int n);                 /* dev: the cars a rival's driver sees around it */
double ai_prof_us(void);                                     /* dev: mean microseconds per tick spent in the rivals' think */
double traffic_prof_us(void);                                /* dev: mean microseconds per tick in the traffic movement */             /* dev: one line of a rival's brain state */

/* ================================================================ forks (ai_fork.c) */
void  ai_fork_reset(AiDriver *d);
void  ai_fork_update(const BR_Car *c, AiDriver *d);            /* once per tick: decide at a fork, commit */
float ai_look(const BR_Car *c, const AiDriver *d, float ahead);   /* extended s `ahead` metres along the driver's own path (through its chosen branch) */
int   ai_look_on_branch(const BR_Car *c, const AiDriver *d, float s_look);
float ai_fork_speed_cap(const BR_Car *c, const AiDriver *d, int cls);
float br_line_steer_s(const BR_Car *c, float s_look, float d_t, float *wcap_out);   /* pure pursuit toward lateral d_t at the extended s s_look */

/* ================================================================ drive_line.c additions */
void  br_line_sync(void);                                   /* rebuild the tables when the loaded track changed (cheap check) */
float br_line_d_in(float s, float lo, float hi);            /* racing line placed inside a carriageway [lo, hi] */
float br_line_speed_at(int cls, float s, float lat_frac);   /* speed profile scaled to another fraction of the grip */
float br_line_k_at(float s);                                /* signed curvature */
int   br_line_hairpin_near(float s, float span);

/* ================================================================ racecraft (ai_race.c) */
typedef struct { int n; float gap_s[8]; } AiPack;
void  ai_race_begin(int rivals, int player_class);          /* br_race_setup: mode inference, characters, formation */
int   ai_race_pick_character(int slot);                     /* the character of the next rival */
float ai_race_difficulty(void);
int   ai_race_mode(void);
void  ai_race_note_eliminated(void);
int   ai_race_rampage_respawn(BR_Car *c, float *s, float *d, float *speed);   /* rampage: where a wrecked rival comes back (1 = use it) */
float ai_race_slot(int char_idx);
float ai_race_pace_mul(const BR_Car *c, AiDriver *d, float *v_cap_out, int *catching);
void  ai_race_intents(BR_Car *c, AiDriver *d, const AiObj *ob, int n, float dt);

/* ================================================================ traffic (traffic*.c) */
int   br_traffic_intent(const BR_Car *c, float *d_target, float *t_left);   /* 1 while a lane change is under way */
void  traffic_cross_step(BR_Car *c, float dt);   /* drive a vehicle that is on a cross street (traffic_cross.c) */
void  traffic_cross_clock(float t);              /* the traffic clock, for the junction signals */
void  traffic_cross_account_events(void);        /* dev stats: racers hitting cross vehicles */
int   traffic_make_car(float s, float d, float v, int dir, int vc_hint, int cross);    /* traffic.c: place a vehicle (class vc_hint or random) on the road */
int   traffic_cross_spawn(float s_player);       /* returns the car index or -1; no junctions exist yet */
float br_traffic_unfair(void);                   /* dev: unfair spawns counted so far */
int   br_traffic_unfair_count(void);
int   br_traffic_in_view_events(void);          /* dev: spawns / removals the player could see */

#endif

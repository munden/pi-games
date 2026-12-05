/* drive_priv.h - T3 internal declarations shared by car.c, ai.c, traffic.c, auto.c and the drive_*.c files.
 * Nothing here is part of the contract with other modules (that is the T3 block at the end of br.h). */
#ifndef DRIVE_PRIV_H
#define DRIVE_PRIV_H

#include "br.h"

#define BR_MAX_RACERS 8                    /* player + up to 7 rivals: car slots 0..7 */
#define BR_TRAFFIC_MAX 12                  /* live traffic vehicles */

/* ---- drive_race.c: race state, wreck bookkeeping, respawn, grid */
void  br_drive_car_reset(int index);                 /* a slot was (re)allocated or freed: forget everything about it */
void  br_drive_tick(float dt);                       /* once per tick after the traffic moved: contacts, risks, race */
void  br_drive_lap_done(BR_Car *c, float lap_time, int finish);     /* from br_car_step */
void  br_drive_wall_hit(BR_Car *c, float v_into, float ang, PG_V3 at);   /* from the wall code (judges a wall wreck) */
int   br_drive_ghost(int car);                       /* respawn grace running */
int   br_drive_standin(int car);                     /* the T3 stand-in for a wreck nobody animates is running (rivals brake to a stop) */
float br_drive_wreck_t(int car);                     /* seconds since this car was registered as wrecked, < 0 when not */
int   br_drive_pressure_by(int victim);              /* car that has been pressing the victim recently, -1 */
void  br_drive_pressure_note(int victim, int by);    /* ai/risk: `by` is tailgating `victim` */

/* ---- drive_contact.c: oriented boxes between cars */
void  br_contact_reset(void);
void  br_contact_update(float dt);                   /* all pairs; shoves, scrubs, wreck candidates */
BR_Contact *br_contact_rw(int car);
void  br_drive_contact_forget(int car);

/* ---- drive_risk.c: risk rewards, statistics */
void  br_risk_reset(void);
void  br_risk_update(float dt);
BR_Stats *br_stats_rw(int car);
void  br_stats_lap(int car, float lap_time);
void  br_risk_contact(int a, int b, float nx, float nz, float closing, float dt);   /* from drive_contact (normal a -> b): ram / rub */
void  br_risk_award_points(int car, int category, int pts);         /* 0 skill, 1 aggressive, 2 crash, 3 wreck */
void  br_risk_overtake(int car, int passed, int new_place);
void  br_risk_clear_car(int car);
void  br_drive_risk_forget(int car);

/* ---- drive_line.c: curvature-limited speed profiles, racing line, pure pursuit.  Shared by the autopilot and the rivals */
void  br_line_init(void);
void  br_line_shutdown(void);
float br_line_speed(int car_class, float s);         /* m/s the track curvature allows at s for the class (grip mode, no pace factor) */
float br_line_curv(float s, float span);             /* mean signed curvature over [s, s+span], 1/m, + = right */
float br_line_kmax(float s, float span);             /* max |curvature| over [s, s+span] */
float br_line_d(float s);                            /* racing-line lateral offset (d, with-direction half) */
float br_line_steer(const BR_Car *c, float d_target, float *wcap);   /* pure pursuit: steering -1..1 */
void  br_line_speed_ctl(const BR_Car *c, BR_Controls *o, float v_target);
float br_line_la(const BR_Car *c);                   /* look-ahead distance used by the pursuit */
/* perception and lateral planning shared by rivals and the autopilot */
typedef struct { const BR_Car *o; float rel_s, speed; int racer, idx; } BR_Obs;      /* speed is along MY direction of travel (negative = oncoming) */
int   br_line_gather(const BR_Car *c, BR_Obs *out, int max, int with_oncoming);
float br_line_eval(const BR_Car *c, const BR_Obs *ob, int n, float dk, int ignore, float *gap_out, float *vobs_out);
/* picks the cheapest lateral offset among the wanted one and `cand`; returns it, with the gap to and speed of what is in the way */
float br_line_plan(const BR_Car *c, const BR_Obs *ob, int n, float d_want, float d_prev, int ignore, const float *cand, int ncand, float *gap_out, float *vobs_out);

/* ---- ai.c */
void  br_ai_think(float dt);                         /* sets the controls of every rival for this tick (called by br_car_update) */
void  br_ai_respawned(int car);                      /* a rival is back on the road */
void  br_ai_removed(int car);
int   br_ai_spawn(int slot_hint, int car_class, float s, float d, float speed);   /* a new rival car; returns index or -1 */
void  br_ai_notice_hit(int victim, int by, float closing);     /* grudges */
void  br_ai_notice_wreck(int victim, int culprit);

/* ---- traffic.c */
int   br_traffic_vclass(int car);
void  br_traffic_clear(void);

/* ---- auto.c */
int   br_dev_class(void);                            /* BR_CLASS env: car class of the player */
int   br_dev_rivals(void);                           /* BR_RIVALS env (default 5) */
float br_dev_traffic(void);                          /* BR_TRAFFIC env: passes per 10 s, < 0 = default */
int   br_dev_evlog(void);                          /* BR_EVLOG env: log the wreck events with their tick */
int   br_dev_laps(void);                             /* BR_LAPS env, 0 = default */
void  br_auto_account_events(void);                  /* dev statistics: called at the end of every traffic update */

#endif

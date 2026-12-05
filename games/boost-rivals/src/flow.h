/* flow.h - T7 internal header: the tour (event table, cars, milestones), the save record, the menu input, and the screens.
 * Not part of the cross-module contract (that is the "T7 additions" block at the end of br.h). */
#ifndef FLOW_H
#define FLOW_H

#include "hud_gfx.h"

/* ================================================================================================ the tour */
enum { EM_RACE, EM_RAMPAGE, EM_DUEL, EM_HOTLAP, EM_ELIM, EM_SERIES, EM_COUNT };
#define BR_NEV 40              /* save slots for events (36 used) */
#define BR_NCARS 8
#define BR_NTRACKS 6

typedef struct {
    const char *name;
    int mode, track, cls, laps, rivals;
    int gate, gate_medal;               /* prerequisite: event index (-1 none) and the medal it needs (1 bronze .. 3 gold) */
    int legs, leg_track[3], leg_laps[3];/* series: three races */
    int loan_model;                     /* hot lap: the loaned car (a model id), -1 otherwise */
    int reward_car;                     /* a car (index in the car table) that gold / a win unlocks, -1 */
    int reward_class;                   /* a class that gold opens, -1 */
} BR_EventDef;
int  br_ev_count(void);
const BR_EventDef *br_ev(int i);
const char *br_mode_name(int mode);
const char *br_track_title(int track);       /* display names of the six places */
const char *br_region_title(int region);
const char *br_class_title(int cls);

typedef struct { const char *name; int model, cls; const char *how; } BR_CarDef;
const BR_CarDef *br_cardef(int i);
typedef struct { int kind; int at; const char *reward; } BR_Milestone;       /* kind 0 = career points, 1 = career wrecks */
int  br_milestone_count(void);
const BR_Milestone *br_milestone(int i);

/* ================================================================================================ the save record (fixed size, checksummed) */
#define BR_SAVE_MAGIC 0x31535242u            /* "BRS1" */
#define BR_SAVE_VERSION 1
typedef struct {
    uint32_t magic;
    uint16_t version, size;
    uint8_t  medal[BR_NEV];                  /* 0 none, 1 bronze, 2 silver, 3 gold */
    uint32_t hot_ms[BR_NEV];                 /* best hot lap time per event, 0 none */
    uint32_t best_lap_ms[BR_NTRACKS];
    uint32_t career_points, career_wrecks;
    uint32_t best_drift_m, best_oncoming_m;
    uint32_t cars_seen, ms_seen;             /* unlock presentations already shown (cars bitmask, milestones bitmask) */
    uint32_t events_seen[2];                 /* events already announced as open */
    uint32_t classes_seen;                   /* class unlock presentations shown (bit per class) */
    uint8_t  sel_car, sel_paint[BR_NCARS];
    uint8_t  music, rumble, tips_seen, boost_hint_seen;
    uint8_t  last_region, last_event;
    uint8_t  pad[26];
    uint32_t checksum;
} BR_SaveData;
BR_SaveData *br_sd(void);
void br_save_commit(const char *why);        /* write now (after results, on a settings change) */
void br_save_preset(const char *name);       /* dev: "fresh" "mid" "all" (in memory, written on the next commit) */
int  br_save_status(void);                   /* 0 fresh start, 1 loaded, 2 file was corrupt or truncated (started fresh) */
int  br_save_writes(void);                   /* how many times the file was written this run */
int  br_save_check(const BR_SaveData *d);    /* 1 when magic, version, size and checksum are right */

/* ---- progress rules (derived from the record, so nothing can get out of step) */
int  br_prog_event_open(int ev, char *why, int why_n);     /* 1 when the event can be played; otherwise `why` says what is needed */
int  br_prog_class_open(int cls);
int  br_prog_car_open(int car);
int  br_prog_paint_open(int paint);
int  br_prog_region_open(int region);
int  br_prog_region_medals(int region, int *have, int *total);
int  br_prog_rank(void);                                  /* 0.. number of milestones met */
const char *br_prog_rank_name(int rank);
/* next milestone of a counter: returns the index or -1 */
int  br_prog_next_milestone(int kind);
/* medal targets */
int   br_target_rampage(int cls, int medal);            /* wrecks for medal 1..3 */
float br_target_hotlap(int ev, int medal);              /* seconds */
int   br_series_points(int place);                      /* 6 4 3 2 1 0 */
/* the car a given paint of a model is shown in */
int  br_car_of_model(int model);

/* ================================================================================================ results of an event */
typedef struct {
    int   ev, mode, leg;
    int   place, nracers, eliminated, timeup, won;
    float time, hot_time, best_lap, longest_drift, longest_oncoming;
    int   wrecks, wrecks_by[4], steered, pressure, revenge, best_streak, crashes, doubles;
    int   pts_wreck, pts_aggr, pts_crash, pts_skill, pts_total;
    int   medal, prev_medal, new_record;
    int   career_points_before, career_points_after, career_wrecks_before, career_wrecks_after;
    uint32_t new_cars;                       /* bit per car */
    uint32_t new_ms;                         /* milestones reached */
    int   new_events, new_class, new_region;
    int   series_pts[8], series_total[8], series_rank[8], series_final;
    int   continue_ok;                       /* 0 for a fail screen where only retry makes sense */
} BR_Result;

/* ================================================================================================ menu input */
typedef struct { int up, down, left, right, a, b, x, y, start, any; float sx, sy; int a_held; } BR_Nav;
void br_nav_poll(BR_Nav *n);                 /* once per rendered tick: edges, stick repeat, dev auto-confirm */
int  br_nav_connected(void);                 /* a controller (or the dev autopilot) is present */
int  br_nav_pad(void);                       /* index of the pad in use, -1 */
void br_nav_auto_hint(int want_a);           /* the dev auto player: ask for an A press on the next poll */

/* ================================================================================================ flow state shared with the menus */
enum {
    SC_NOPAD, SC_TITLE, SC_MAP, SC_CAR, SC_CARD, SC_RACE, SC_RESULTS, SC_STANDINGS, SC_FAIL, SC_COUNT
};
enum { SCENE_FLAT, SCENE_WORLD, SCENE_GARAGE };
enum { RP_INTRO, RP_DRIVE, RP_FINISH, RP_COUNT };

typedef struct {
    int   screen; float t;                    /* screen and seconds since it began (real time) */
    int   scene;
    int   ev;                                 /* selected event (index into the table), -1 none */
    int   car, paint;                         /* the car being used (model index into the car table, paint) */
    int   leg;                                /* series leg 0..2 */
    int   phase; float phase_t;               /* race phase */
    int   paused, pause_sel;                  /* pause menu */
    int   loaned;                             /* the player drives a hot-lap loan */
    int   loaded;                             /* the track of the card is loaded */
    BR_Result res;
    int   page, npages; float page_t;         /* results pages */
    int   series_pts[8];                      /* running totals per racer slot over the legs */
    int   series_places[3][8];
    int   nopad_return;
} BR_Flow;
const BR_Flow *br_flowp(void);
BR_Flow *br_flow_rw(void);

/* screens: update(nav) and render(r) for each; flow.c routes */
/* menu_title.c */
void menu_title_enter(void); void menu_title_update(const BR_Nav *n); void menu_title_render(SDL_Renderer *r);
void menu_nopad_render(SDL_Renderer *r, float t);
/* menu_map.c */
void menu_map_enter(void); void menu_map_update(const BR_Nav *n); void menu_map_render(SDL_Renderer *r);
void menu_map_select(int region, int track, int ev);
void menu_map_screen_level(int level);          /* dev: 0 regions, 1 places, 2 events */
/* menu_car.c */
void menu_car_enter_ex(int pick_for_race); void menu_garage_show(int car);
void menu_car_enter(void); void menu_car_update(const BR_Nav *n); void menu_car_render(SDL_Renderer *r);
void menu_car_render_scene(SDL_Renderer *r);
/* menu_card.c: the loading / intro card */
void menu_card_render(SDL_Renderer *r, float t, int loaded);
const char *menu_tip(int i); int menu_tip_count(void);
/* menu_results.c */
void menu_results_enter(void); void menu_results_update(const BR_Nav *n); void menu_results_render(SDL_Renderer *r);
void menu_standings_enter(void); void menu_standings_update(const BR_Nav *n); void menu_standings_render(SDL_Renderer *r);
void menu_fail_render(SDL_Renderer *r, float t);
void menu_results_goto(const char *which);       /* dev: jump to a results page: unlock class points medal results end standings fail */
/* menu_pause.c */
void menu_pause_update(const BR_Nav *n); void menu_pause_render(SDL_Renderer *r);
/* flow.c services for the screens */
void flow_goto(int screen);
void flow_start_event(int ev, int car, int paint);          /* card -> race */
void flow_event_done(void);                                 /* results finished: continue */
void flow_retry(void);
void flow_quit_to_map(void);
void flow_next_leg(void);
void flow_restart_series(void);
void flow_autoconfirm(float dwell);                          /* dev auto player: confirm this screen after a dwell */
void flow_pause_resume(void);
void flow_pause_restart(void);
const char *flow_driver_name(int car_index);
void flow_cam_orbit(const BR_Car *p, float ang, float dist, float h, float fov, float blend);   /* one-tick camera orbit round a car */
/* hud.c, hud_rewards.c */
void hud_draw_race(SDL_Renderer *r);                        /* the in-race HUD for the current mode */
void hud_race_reset(void);
void hud_notice_eliminated(int car, int left);
void hud_cue(const char *text, float seconds);              /* big mid-screen cue (READY / GO) */
int  hud_result_snapshot(BR_Result *res);                   /* fills the race numbers the HUD kept */

#endif

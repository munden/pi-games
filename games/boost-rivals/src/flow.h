/* flow.h - T7 internal header: the tour (event table, cars, milestones), the save record, the menu input, and the screens.
 * Not part of the cross-module contract (that is the "T7 additions" block at the end of br.h). */
#ifndef FLOW_H
#define FLOW_H

#include "hud_gfx.h"

/* ================================================================================================ the tour */
enum { EM_RACE, EM_RAMPAGE, EM_DUEL, EM_HOTLAP, EM_ELIM, EM_SERIES, EM_COUNT };
#define BR_NEV 128             /* save slots for events (the table must not be longer; checked at start) */
#define BR_NCARS 8
#define BR_NREG 3
#define BR_NLOC 15
#define BR_LOC_PER_REG 5
#define BR_NLAYOUT 35          /* layout ids of the world: 10..24 locations, 25..34 link routes (0..9 are dev / legacy layouts) */
#define BR_NROUTEKEY (BR_NLAYOUT * 8)    /* best time per (layout, route 0..3, direction) */

/* what opens an event: nothing, a medal in another event, a count of medals / golds in the whole tour, career points */
enum { CO_NONE, CO_EVENT, CO_MEDALS, CO_GOLDS, CO_POINTS };
typedef struct { int kind, a, b; } BR_Cond;      /* CO_EVENT: a = event index (resolved at start), b = least medal; others: a = the count */
enum { EF_INVITE = 1 };                           /* playable while its location (or region) is still closed: a special invitation */

typedef struct {
    const char *name;
    int mode;
    int loc;                            /* the location the event is listed under (0..14) */
    int layout, route, rev;             /* the road: layout id (10..34), route (0 = the full lap or the link itself), direction */
    int cls, laps, rivals;
    BR_Cond gate; const char *gate_key; /* the event's own condition; gate_key names an event, resolved to gate.a at start */
    int flags;
    int legs, leg_layout[3], leg_route[3], leg_rev[3], leg_laps[3];   /* series: three races on three roads */
    int loan_model;                     /* hot lap: the loaned car (a model id), -1 otherwise */
    int reward_car;                     /* a car (index in the car table) that gold / a win unlocks, -1 */
    int reward_class;                   /* a class that gold opens, -1 */
    const char *key;                    /* short name other events refer to */
} BR_EventDef;
int  br_ev_count(void);
const BR_EventDef *br_ev(int i);
const char *br_mode_name(int mode);
const char *br_class_title(int cls);
/* geography of the tour (flow_data.c, flow_tour.c) */
const char *br_region_title(int region);                   /* "SUNWARD COAST" "IRON BASIN" "FROST AND WILD" */
const char *br_loc_title(int loc);                         /* display name of a location, capitals */
int  br_ev_layout(const BR_EventDef *e, int leg);          /* road of the event (a series: of the leg) */
int  br_ev_route(const BR_EventDef *e, int leg);
int  br_ev_rev(const BR_EventDef *e, int leg);
int  br_ev_laps(const BR_EventDef *e, int leg);
int  br_ev_loc_of_layout(int layout);                      /* registry index 0..14 of a location layout, the start end of a link, -1 */
int  br_ev_available(int ev);                              /* 1 when every road of the event exists in this build (location built, route there, mode allowed) */
int  tour_force_all(void);                                 /* dev self test: every location counts as built */
float br_ev_difficulty(int ev);                            /* 0..1, the rivals of this event (a function of the event only) */
int  br_tour_loc_events(int loc, int *out, int max);       /* the available events listed under a location, in table order */
int  br_tour_loc_built(int loc);
int  br_tour_loc_open(int loc, char *why, int why_n);      /* 1 when the location (and its region) is open; else `why` says what is needed */
int  br_tour_loc_invited(int loc);                         /* 1 when the location is closed but one of its events is open by invitation */
void br_tour_loc_medals(int loc, int *have, int *total, int *golds);
void br_tour_region_medals(int region, int *have, int *total, int *golds);
int  br_tour_region_open(int region, char *why, int why_n);
int  br_tour_region_locs(int region, int *out, int max);   /* the five locations of a region (0..14) */
int  br_tour_total_medals(int *golds);
typedef struct {
    int layout, route, rev, open;       /* open: a link route */
    char name[40];                      /* "FULL LAP" "REVERSE" "PARK CUT" "TO STACK INTERCHANGE" */
    float len_m;
    uint32_t best_ms;                   /* 0 none */
    int nev, have;                      /* events on it, events with a medal */
    float gold_s, silver_s, bronze_s;   /* hot lap targets of this road, 0 when none (open roads) */
    float par_s[3];                     /* the autopilot's lap in each class (open roads: its run) */
} BR_RouteInfo;
int  br_tour_loc_routes(int loc, BR_RouteInfo *out, int max);       /* the distinct roads of a location's events, full lap first */
void br_tour_route_info(int layout, int route, int rev, BR_RouteInfo *out);
float br_route_len(int layout, int route);                           /* metres, measured (table) or estimated */
void br_tour_describe(const BR_EventDef *e, int leg, char *buf, int n);   /* "SILO PLAINS  DOG-LEG CUT  REVERSE" */
/* measured pace tables (flow_targets.c, generated by BR_TOURMEASURE=1) */
typedef struct { int16_t layout; int8_t route, rev; float len; float hot[3]; float par[3]; } BR_PaceRow;
const BR_PaceRow *br_pace_row(int layout, int route, int rev);       /* NULL when the road was not measured */
float br_pace_estimate(int layout, int route, int rev, int kind);    /* fallback from the length: 0..2 hot gold/silver/bronze, 3..5 par per class */

typedef struct { const char *name; int model, cls; const char *how; } BR_CarDef;
const BR_CarDef *br_cardef(int i);
typedef struct { int kind; int at; const char *reward; } BR_Milestone;       /* kind 0 = career points, 1 = career wrecks */
int  br_milestone_count(void);
const BR_Milestone *br_milestone(int i);

/* ================================================================================================ the save record (fixed size, checksummed) */
#define BR_SAVE_MAGIC 0x32535242u            /* "BRS2" (version 1, "BRS1", was the six-track tour: migrated, see save.c) */
#define BR_SAVE_VERSION 2
typedef struct {
    uint32_t magic;
    uint16_t version, size;
    uint8_t  medal[BR_NEV];                  /* 0 none, 1 bronze, 2 silver, 3 gold */
    uint32_t hot_ms[BR_NEV];                 /* best time per event: hot lap time, else the race finish time (0 none) */
    uint32_t route_ms[BR_NROUTEKEY];         /* best lap (closed road) or best finish (link route) per road: key = (layout * 4 + route) * 2 + reverse */
    uint32_t career_points, career_wrecks;
    uint32_t best_drift_m, best_oncoming_m;
    uint32_t cars_seen, ms_seen;             /* unlock presentations already shown (cars bitmask, milestones bitmask) */
    uint32_t events_seen[BR_NEV / 32];       /* events already announced as open */
    uint32_t classes_seen;                   /* class unlock presentations shown (bit per class) */
    uint32_t locs_seen, regions_seen;        /* locations / regions already announced as open */
    uint8_t  sel_car, sel_paint[BR_NCARS];
    uint8_t  music, rumble, tips_seen, boost_hint_seen;
    uint8_t  last_region, last_loc, last_event;
    uint8_t  pad[24];
    uint32_t checksum;
} BR_SaveData;
BR_SaveData *br_sd(void);
void br_save_commit(const char *why);        /* write now (after results, on a settings change) */
void br_save_preset(const char *name);       /* dev: "fresh" "mid" "all" "iron" (in memory, written on the next commit) */
int  br_save_status(void);                   /* 0 fresh start, 1 loaded, 2 file was corrupt or truncated (started fresh), 3 old record migrated */
int  br_save_writes(void);                   /* how many times the file was written this run */
int  br_save_check(const BR_SaveData *d);    /* 1 when magic, version, size and checksum are right */
int  br_route_key(int layout, int route, int rev);   /* index into route_ms, -1 when out of range */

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
/* what a medal in this event leads to (one short line for the map: "OPENS STACK INTERCHANGE", "CAR PICO", ...; "" when nothing) */
void br_prog_reward_hint(int ev, char *buf, int n);
/* medal targets */
int   br_target_rampage(int cls, int medal);            /* wrecks for medal 1..3 */
float br_target_hotlap(int ev, int medal);              /* seconds */
float br_target_par(int ev, int leg);                   /* the autopilot's lap on this road in the event's class, seconds (0 unknown) */
int   br_series_points(int place);                      /* 6 4 3 2 1 0 */
/* the car a given paint of a model is shown in */
int  br_car_of_model(int model);
/* the real handling numbers of a class (br_handling), for the garage */
typedef struct { float top_kmh, boost_kmh, accel, grip, mass; } BR_ClassStats;
void br_class_stats(int cls, BR_ClassStats *out);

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
    uint32_t new_locs;                       /* bit per location opened by this result */
    int   series_pts[8], series_total[8], series_rank[8], series_final;
    int   continue_ok;                       /* 0 for a fail screen where only retry makes sense */
} BR_Result;

/* ================================================================================================ menu input */
typedef struct { int up, down, left, right, a, b, x, y, start, any; int lb, rb; float sx, sy; int a_held; } BR_Nav;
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
/* menu_pad.c: controller information (pg_pad_info): chip, details page, toasts, pictures */
void br_pad_ui_reset(void);
void br_pad_ui_tick(void);                                   /* once per tick: connect / disconnect / low battery toasts */
int  br_pad_chip(SDL_Renderer *r, float x, float y, float maxw, int align);   /* align 0 left, 1 centre, 2 right; y = top; 34 px high; 0 = no pad */
void br_pad_page_render(SDL_Renderer *r, float y0);          /* the pause menu's CONTROLLER page */
void br_pad_toast_render(SDL_Renderer *r);
int  br_pad_diag_words(const char **l1, const char **l2);    /* friendly lines for pg_pad_diag(); returns its code */
void br_pad_icon_bt(SDL_Renderer *r, float cx, float cy, float h, PG_Color c);
void br_pad_icon_usb(SDL_Renderer *r, float cx, float cy, float h, PG_Color c);
float br_pad_icon_battery(SDL_Renderer *r, float x, float cy, float w, float h, int pct, int charging, int wired);
/* menu_map.c */
void menu_map_enter(void); void menu_map_update(const BR_Nav *n); void menu_map_render(SDL_Renderer *r);
void menu_map_select(int region, int loc, int ev);
void menu_map_screen_level(int level);          /* dev: 0 world, 1 region, 2 location */
void menu_map_dev(int a, int b);                /* dev: BR_MAPSEL=a,b (selection helpers, see menu_map.c) */
/* menu_map_art.c: procedural art of the map */
void mapart_region_backdrop(SDL_Renderer *r, int region, float x, float y, float w, float h, float t, float dim);
void mapart_pictogram(SDL_Renderer *r, int loc, float cx, float cy, float size, float t, int lit);
void mapart_route_shape(SDL_Renderer *r, int loc, float x, float y, float w, float h, PG_Color col, float thick);
/* menu_car.c */
void menu_car_enter_ex(int pick_for_race); void menu_garage_show(int car);
void menu_car_enter(void); void menu_car_update(const BR_Nav *n); void menu_car_render(SDL_Renderer *r);
void menu_car_render_scene(SDL_Renderer *r);
/* menu_card.c: the loading / intro card */
void menu_card_render(SDL_Renderer *r, float t, int loaded);
const char *menu_tip(int i); int menu_tip_count(void);
PG_Color menu_mode_color(int mode);
const char *menu_mode_goal(int mode);
void menu_target_text(int ev, int medal, char *buf, int n);   /* "1ST" "10 WRECKS" "1:52.3" */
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
/* flow_tour.c dev tools */
void tour_dump_routes(void);                                 /* BR_TOURDUMP=1 */
void tour_measure(void);                                     /* BR_TOURMEASURE=1 (needs BR_AUTO=1) */
void tour_selftest(void);                                    /* BR_TOURTEST=1: table checks */
int  br_flow_load_road(int layout, int route, int rev, int mode);   /* flow_route.c: load a road safely */

#endif

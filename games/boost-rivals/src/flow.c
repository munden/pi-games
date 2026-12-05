/* flow.c - T7: the game structure.  A small state machine around the driving systems:
 *
 *   NOPAD -> TITLE (live attract flyby) -> MAP (regions, places, events) -> CAR (turntable) -> CARD (loading + intro card)
 *         -> RACE (rolling start, drive, finish camera) -> RESULTS (finish panel, points, unlock presentations, continue / retry)
 *         -> MAP.   Pause (Start) is a menu over the race; a lost controller pauses.
 *
 * The event modes (Race, Rampage, Duel, Hot Lap, Elimination, Series) are all the same race code with different rules, decided here:
 * laps, rivals, class, the loaned car, the 3:00 rampage clock, the elimination at every lap line, the three-race series with 6/4/3/2/1/0
 * points, medals by place / wrecks / time.  `br_flow_update()` runs once per rendered tick (input, screens, camera); `br_flow_tick()`
 * runs at the end of every simulation tick (events of that tick: laps, finish, wrecks, clock).
 *
 * Dev switches (nothing happens unless set): BR_SCREEN=<title|nopad|map|events|car|card|race|finish|results|points|medal|unlock|class|end|fail|standings|pause>,
 * BR_EVENT=<1..36> (jump to that event's card), BR_SAVE_PRESET=<fresh|mid|all>, BR_AUTO=1 (autopilot drives and every screen confirms itself),
 * BR_AUTO_ONCE=1 (quit when the map is reached again), BR_AUTO_EVENTS=a,b,c (play these events one after the other), BR_CAR / BR_PAINT. */
#include "flow.h"
#include "drive_priv.h"
#include "loc.h"

#include <stdlib.h>
#include <string.h>

static BR_Flow F;
static BR_Nav nav;
static int lost;                       /* the controller went away */
static int dev_screen_hold;            /* BR_SCREEN: do not auto-advance */
static float load_delay;
static int auto_events[16], auto_n, auto_i, auto_once;
static int title_ready;
static int boost_unlimited_on;
static int race_serial;
static float cut_clock;                /* seconds into the finish camera */
static int results_pending;

const BR_Flow *br_flowp(void) { return &F; }
BR_Flow *br_flow_rw(void) { return &F; }
int br_flow_scene(void) { return F.scene; }
int br_flow_hud_on(void) { return F.screen == SC_RACE && !lost; }
int br_flow_race_active(void) { return F.screen == SC_RACE && F.phase != RP_FINISH; }
int br_flow_pause_active(void) { return F.paused; }
int br_flow_lost_pad(void) { return lost; }
int br_flow_screen(void) { return F.screen; }
int br_flow_in_race(void) { return F.screen == SC_RACE; }
int br_flow_pad(void) { return br_nav_pad(); }

/* names of the five rivals (own handles, no real names) */
static const char *DRIVERS[8] = { "YOU", "BLITZ", "KESTREL", "MAGNA", "ZEPHYR", "COBALT", "EMBER", "VANDAL" };
const char *flow_driver_name(int i) { return DRIVERS[i < 0 ? 0 : i > 7 ? 7 : i]; }

static void recompute_series(int upto);

/* ================================================================================================ camera helpers */
void flow_cam_orbit(const BR_Car *p, float ang, float dist, float h, float fov, float blend);
#define cam_orbit flow_cam_orbit
void flow_cam_orbit(const BR_Car *p, float ang, float dist, float h, float fov, float blend)
{
    float yaw = p->yaw, a = yaw + ang;
    PG_V3 t = pg_v3(p->pos.x, p->pos.y + 0.9f, p->pos.z);
    PG_V3 e = pg_v3(t.x + sinf(a) * dist, t.y + h, t.z - cosf(a) * dist);
    br_camera_override(e, t, fov, 0.0f, blend);
}

/* the camera over a frozen grid: a slow orbit round the player's car on its slot */
static void cam_grid(float t)
{
    const BR_Car *p = br_player();
    cam_orbit(p, 3.14159f - 1.35f + t * 0.22f, 6.4f - 0.2f * sinf(t * 0.5f), 1.4f + 0.15f * sinf(t * 0.7f), 52.0f, 1.0f);
}

/* ================================================================================================ screens and modes */
static void set_mode_for_screen(void)
{
    BR_Game *g = (BR_Game *)br_game();
    int m = BR_MODE_PAUSED;
    switch (F.screen) {
    case SC_TITLE: m = BR_MODE_DRIVE; break;
    case SC_RACE: m = (F.paused || F.phase == RP_COUNT) ? BR_MODE_PAUSED : BR_MODE_DRIVE; break;
    case SC_NOPAD: m = BR_MODE_NOPAD; break;
    default: break;
    }
    if (lost) m = BR_MODE_NOPAD;
    g->mode = m;
}

static void pilot_set(int on) { br_auto_pilot(on); }

static void sfx_bus(float v) { pg_bus_volume(PG_BUS_SFX, v); }

void flow_goto(int screen)
{
    int prev = F.screen;
    F.screen = screen; F.t = 0; F.page = 0; F.page_t = 0;
    switch (screen) {
    case SC_NOPAD: F.scene = SCENE_FLAT; break;
    case SC_TITLE: F.scene = SCENE_WORLD; break;
    case SC_MAP: F.scene = SCENE_FLAT; break;
    case SC_CAR: F.scene = SCENE_GARAGE; break;
    case SC_CARD: F.scene = SCENE_FLAT; break;
    case SC_RACE: case SC_RESULTS: case SC_FAIL: case SC_STANDINGS: F.scene = SCENE_WORLD; break;
    default: break;
    }
    if (prev == SC_TITLE && screen != SC_TITLE) { pilot_set(0); sfx_bus(1.0f); }
    if (screen != SC_RACE) F.paused = 0;
    set_mode_for_screen();
    pg_log("FLOW screen %d", screen);
}

/* ---------------------------------------------------------------------------------------------- the world for an event */
/* how dark the car lights should be: the location's own palette says how late in the day it is (a link route: the mean of its two ends) */
static float night_of_layout(int layout)
{
    int a = -1, b = -1;
    if (layout >= BR_LINK_FIRST && layout < BR_LINK_FIRST + BR_LINK_N) br_loc_link_ends(layout - BR_LINK_FIRST, &a, &b);
    else if (layout >= BR_LOC_FIRST && layout < BR_LOC_FIRST + BR_LOC_N) a = layout - BR_LOC_FIRST;
    float s = 0; int n = 0;
    if (a >= 0 && w_loc(a) && w_loc(a)->built) { s += w_loc(a)->pal.dusk; n++; }
    if (b >= 0 && w_loc(b) && w_loc(b)->built) { s += w_loc(b)->pal.dusk; n++; }
    return n ? s / (float)n : 0.5f;
}

static int class_of_event(const BR_EventDef *e) { return e->mode == EM_HOTLAP ? BR_CLASS_SUPER : e->cls; }

/* Build the race of the current event / series leg on the loaded track.  Like br_race_start() (main.c) but with the event's own numbers. */
static void setup_race(void)
{
    const BR_EventDef *e = br_ev(F.ev);
    BR_Car *p = br_player();
    int track = br_ev_layout(e, F.leg);
    int laps = br_ev_laps(e, F.leg);
    int cls = class_of_event(e);
    const BR_TrackRules *tr = br_track_rules();
    int model = F.car >= 0 ? br_cardef(F.car)->model : BR_CAR_ROOK;
    int paint = F.paint;
    if (e->mode == EM_HOTLAP) { model = e->loan_model; paint = 0; }
    F.loaned = e->mode == EM_HOTLAP;

    br_set_timescale(1.0f);
    br_boost_unlimited(p, 0); boost_unlimited_on = 0;
    br_crash_set_mode(e->mode == EM_RAMPAGE ? BR_CRASHMODE_RAMPAGE : BR_CRASHMODE_RACE);
    br_crash_reset();
    br_fx_clear();
    br_traffic_clear();
    br_traffic_set_density(br_dev_traffic() >= 0 ? br_dev_traffic() : tr->traffic_per_10s);
    if (!getenv("BR_NIGHT")) br_cars_set_night(night_of_layout(track));
    p->model = model; p->paint = paint;
    p->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_GHOST);
    br_car_set_class(p, cls);
    int rivals = br_dev_rivals() != 5 ? br_dev_rivals() : e->rivals;
    int place = e->mode == EM_DUEL ? 1 : e->mode == EM_HOTLAP ? 1 : 4;
    {   /* the rivals' driving: the event's mode, and a difficulty that rises over the events (a function of the event only, so a retry is the same race) */
        static const int AIMODE[EM_COUNT] = { BR_AIMODE_RACE, BR_AIMODE_RAMPAGE, BR_AIMODE_DUEL, BR_AIMODE_HOTLAP, BR_AIMODE_ELIM, BR_AIMODE_SERIES };
        float k = br_ev_difficulty(F.ev) + (e->mode == EM_SERIES ? 0.02f * (float)F.leg : 0.0f);
        br_ai_set_mode(AIMODE[e->mode < 0 || e->mode >= EM_COUNT ? 0 : e->mode]);
        br_ai_set_difficulty(k > 1.0f ? 1.0f : k);
    }
    br_race_setup(rivals, laps, place, tr->start_speed * BR_KMH);
    BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        if (cs[i].role != BR_ROLE_PLAYER && cs[i].role != BR_ROLE_RIVAL) continue;
        int k = br_car_class(&cs[i]);
        br_audio_set_class(i, k == BR_CLASS_SUPER ? BR_ENG_SUPER : k == BR_CLASS_SPORT ? BR_ENG_SPORT : BR_ENG_COMPACT);
    }
    br_camera_snap();
    hud_race_reset();
    F.phase = RP_INTRO; F.phase_t = 0;
    race_serial++;
}

static void load_event_world(void)
{
    const BR_EventDef *e = br_ev(F.ev);
    int track = br_ev_layout(e, F.leg), route = br_ev_route(e, F.leg), rev = br_ev_rev(e, F.leg);
    {   /* the road: layout + route + direction from the table (flow_route.c loads it safely; BR_ROUTE / BR_REVERSE / BR_TRACKFORCE are the dev overrides) */
        if (e->mode != EM_SERIES) br_flow_event_route(F.ev, &route, &rev);
        int want_route = route;
        if (track >= BR_LINK_FIRST) want_route = 1;                  /* the engine runs a link as its route 1 */
        if (getenv("BR_TRACKFORCE") || track != br_track_index() || want_route != br_track_route_index() || rev != br_track_reversed()) br_flow_load_road(track, route, rev, e->mode);
    }
    setup_race();
    F.loaded = 1;
    {
        char road[96]; br_tour_describe(e, F.leg, road, sizeof road);
        pg_log("FLOW event %d '%s' mode %s road [%s] layout %d route %d%s track %s laps %d rivals %d class %s car %s diff %.2f", F.ev + 1, e->name, br_mode_name(e->mode), road, track, route, rev ? " reversed" : "",
               br_track_id(br_track_index()), br_race_lap_count(), br_dev_rivals() != 5 ? br_dev_rivals() : e->rivals,
               br_class_title(class_of_event(e)), F.loaned ? "LOAN" : br_cardef(F.car)->name, (double)br_ai_difficulty());
    }
}

static int region_music(int track)
{
    int reg = br_track_region(track);
    return reg == BR_REGION_CITY ? BR_TRK_CITY : reg == BR_REGION_MOUNTAIN ? BR_TRK_MOUNTAIN : BR_TRK_COAST;
}

static void enter_title_world(void)
{
    /* attract mode: the coast track, three rivals, light traffic, the autopilot driving */
    if (br_track_index() != BR_LOC_FIRST || br_track_route_index() != 0) br_flow_load_road(BR_LOC_FIRST, 0, 0, EM_RACE);
    BR_Car *p = br_player();
    br_set_timescale(1.0f);
    br_boost_unlimited(p, 0);
    br_crash_set_mode(BR_CRASHMODE_RACE);
    br_crash_reset(); br_fx_clear(); br_traffic_clear();
    br_traffic_set_density(1.0f);
    br_cars_set_night(0.30f);
    p->model = BR_CAR_ROOK; p->paint = 0;
    p->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_GHOST);
    br_car_set_class(p, BR_CLASS_SPORT);
    br_race_setup(3, 12, 3, 90.0f);
    BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) if (cs[i].role == BR_ROLE_PLAYER || cs[i].role == BR_ROLE_RIVAL) br_audio_set_class(i, BR_ENG_SPORT);
    br_camera_snap();
    pilot_set(1);
    sfx_bus(0.0f);
}

/* ================================================================================================ starting, retrying, leaving */
void flow_start_event(int ev, int car, int paint)
{
    const BR_EventDef *e = br_ev(ev);
    if (e->mode != EM_HOTLAP && br_cardef(car)->cls != e->cls) {      /* the event is for another class (dev auto player, a stale choice): the best open car of its class */
        int pick = -1;
        for (int c = 0; c < BR_NCARS; c++) if (br_cardef(c)->cls == e->cls) { if (pick < 0) pick = c; if (br_prog_car_open(c)) pick = c; }
        if (pick >= 0) { car = pick; paint = br_sd()->sel_paint[pick]; }
    }
    F.ev = ev; F.car = car; F.paint = paint; F.leg = 0; F.loaded = 0;
    memset(F.series_pts, 0, sizeof F.series_pts);
    memset(F.series_places, 0, sizeof F.series_places);
    load_delay = 0.25f;
    br_music_stop();
    flow_goto(SC_CARD);
}

void flow_retry(void)
{
    F.loaded = 0; load_delay = 0.2f;
    br_music_stop();
    if (br_ev(F.ev)->mode == EM_SERIES) {
        /* retry race: the same leg again (the standings of the legs before it stay) */
        recompute_series(F.leg);
    }
    flow_goto(SC_CARD);
}
void flow_next_leg(void)
{
    F.leg++; F.loaded = 0; load_delay = 0.2f;
    br_music_stop();
    flow_goto(SC_CARD);
}
void flow_restart_series(void)
{
    F.leg = 0; F.loaded = 0; load_delay = 0.2f;
    memset(F.series_pts, 0, sizeof F.series_pts);
    memset(F.series_places, 0, sizeof F.series_places);
    br_music_stop();
    flow_goto(SC_CARD);
}
void flow_quit_to_map(void)
{
    pilot_set(0);
    br_set_timescale(1.0f);
    br_audio_crashcam(0); br_audio_rivalcam(0);
    br_music_play(BR_TRK_MENU);
    menu_map_enter();
    flow_goto(SC_MAP);
    if (auto_once) { pg_log("FLOW back at the map (BR_AUTO_ONCE): done"); pg_quit(); }
}
void flow_event_done(void)
{
    if (auto_n > 0 && auto_i < auto_n) {            /* BR_AUTO_EVENTS: the dev auto player plays the next event of its list */
        int ev = auto_events[auto_i++];
        pg_log("FLOW back at the map; auto player continues with event %d", ev + 1);
        menu_map_enter();
        F.ev = ev;
        flow_start_event(ev, br_sd()->sel_car, br_sd()->sel_paint[br_sd()->sel_car]);
        return;
    }
    flow_quit_to_map();
}

/* ================================================================================================ results */
static int medal_from_place(int place) { return place == 1 ? 3 : place == 2 ? 2 : place == 3 ? 1 : 0; }

static void recompute_series(int upto)
{
    for (int i = 0; i < 8; i++) {
        F.series_pts[i] = 0;
        for (int l = 0; l < upto && l < 3; l++) F.series_pts[i] += br_series_points(F.series_places[l][i]);
    }
}

static void count_unlocks(BR_Result *R)
{
    BR_SaveData *s = br_sd();
    R->new_cars = 0; R->new_ms = 0; R->new_events = 0; R->new_class = -1; R->new_region = -1;
    for (int c = 0; c < BR_NCARS; c++) if (br_prog_car_open(c) && !(s->cars_seen & (1u << c))) R->new_cars |= 1u << c;
    for (int m = 0; m < br_milestone_count(); m++) {
        const BR_Milestone *ms = br_milestone(m);
        uint32_t v = ms->kind == 0 ? s->career_points : s->career_wrecks;
        if (v >= (uint32_t)ms->at && !(s->ms_seen & (1u << m))) R->new_ms |= 1u << m;
    }
    for (int e = 0; e < br_ev_count(); e++)
        if (br_prog_event_open(e, NULL, 0) && !(s->events_seen[e >> 5] & (1u << (e & 31)))) R->new_events++;
    for (int c = 1; c < 3; c++) if (br_prog_class_open(c) && !(s->classes_seen & (1u << c))) R->new_class = c;
    R->new_locs = 0;
    for (int g = 0; g < 3; g++) if (br_prog_region_open(g) && !(s->regions_seen & (1u << g))) R->new_region = g;
    for (int l = 0; l < BR_LOC_N; l++) if (br_tour_loc_open(l, NULL, 0) && br_loc_built(l) && !(s->locs_seen & (1u << l))) R->new_locs |= 1u << l;
}
static void mark_unlocks_seen(void)
{
    BR_SaveData *s = br_sd();
    for (int c = 0; c < BR_NCARS; c++) if (br_prog_car_open(c)) s->cars_seen |= 1u << c;
    for (int m = 0; m < br_milestone_count(); m++) {
        const BR_Milestone *ms = br_milestone(m);
        if ((ms->kind == 0 ? s->career_points : s->career_wrecks) >= (uint32_t)ms->at) s->ms_seen |= 1u << m;
    }
    for (int e = 0; e < br_ev_count(); e++) if (br_prog_event_open(e, NULL, 0)) s->events_seen[e >> 5] |= 1u << (e & 31);
    for (int c = 0; c < 3; c++) if (br_prog_class_open(c)) s->classes_seen |= 1u << c;
    for (int g = 0; g < 3; g++) if (br_prog_region_open(g)) s->regions_seen |= 1u << g;
    for (int l = 0; l < BR_LOC_N; l++) if (br_tour_loc_open(l, NULL, 0)) s->locs_seen |= 1u << l;
}

static int medal_count(void)
{
    int n = 0;
    for (int i = 0; i < BR_NEV; i++) if (br_sd()->medal[i]) n++;
    return n;
}

/* The player's numbers for the finished (or failed) race into F.res.  `kind`: 0 finished, 1 time up (rampage), 2 eliminated. */
static void build_result(int kind)
{
    BR_Result *R = &F.res;
    const BR_EventDef *e = br_ev(F.ev);
    BR_SaveData *s = br_sd();
    const BR_Stats *st = br_stats(BR_PLAYER);
    memset(R, 0, sizeof *R);
    R->ev = F.ev; R->mode = e->mode; R->leg = F.leg;
    R->nracers = br_race_count() + 0;
    R->eliminated = kind == 2; R->timeup = kind == 1;
    R->place = kind == 2 ? 0 : br_race_finished(BR_PLAYER) ? br_race_finished(BR_PLAYER) : br_race_place(BR_PLAYER);
    R->time = br_race_finish_time(BR_PLAYER) > 0 ? br_race_finish_time(BR_PLAYER) : br_race_clock();
    R->hot_time = R->time;
    R->best_lap = st->best_lap; R->longest_drift = st->longest_drift; R->longest_oncoming = st->longest_oncoming;
    R->wrecks = st->wrecks; for (int i = 0; i < 4; i++) R->wrecks_by[i] = st->wrecks_by[i];
    R->steered = st->wrecks_steered; R->pressure = st->wrecks_pressure; R->revenge = st->wrecks_revenge; R->best_streak = st->best_streak; R->crashes = st->crashes;
    R->doubles = br_crash_stats()->double_wrecks;
    R->pts_wreck = st->pts_wreck; R->pts_aggr = st->pts_aggressive; R->pts_crash = st->pts_crash; R->pts_skill = st->pts_skill;
    R->pts_total = br_stats_points(BR_PLAYER);
    R->continue_ok = 1;
    R->prev_medal = s->medal[F.ev];
    /* the field's order at this moment (series standings) */
    int mine[8];
    for (int i = 0; i < BR_MAX_RACERS; i++) mine[i] = br_race_place(i);
    /* eliminated racers are last */
    for (int i = 0; i < BR_MAX_RACERS; i++) if (mine[i] == 0 && br_cars()[i].role != BR_ROLE_NONE) mine[i] = 7;
    if (e->mode == EM_SERIES) {
        int total_n = br_race_count();
        for (int i = 0; i < BR_MAX_RACERS; i++) {
            if (br_cars()[i].role != BR_ROLE_PLAYER && br_cars()[i].role != BR_ROLE_RIVAL) continue;
            F.series_places[F.leg][i] = mine[i];
        }
        recompute_series(F.leg + 1);
        (void)total_n;
        for (int i = 0; i < 8; i++) R->series_pts[i] = br_series_points(F.series_places[F.leg][i]);
        for (int i = 0; i < 8; i++) R->series_total[i] = F.series_pts[i];
        /* ranks by total, ties by this leg's place */
        for (int i = 0; i < 8; i++) {
            int rank = 1;
            for (int j = 0; j < 8; j++) {
                if (j == i || (br_cars()[j].role != BR_ROLE_PLAYER && br_cars()[j].role != BR_ROLE_RIVAL)) continue;
                if (F.series_pts[j] > F.series_pts[i] || (F.series_pts[j] == F.series_pts[i] && F.series_places[F.leg][j] < F.series_places[F.leg][i])) rank++;
            }
            R->series_rank[i] = rank;
        }
        R->series_final = F.leg == e->legs - 1;
        R->place = R->series_rank[BR_PLAYER];
        if (!R->series_final) R->place = br_race_finished(BR_PLAYER) ? br_race_finished(BR_PLAYER) : br_race_place(BR_PLAYER);
    }
    /* medal */
    int medal = 0;
    switch (e->mode) {
    case EM_RACE: case EM_ELIM: medal = kind == 2 ? 0 : medal_from_place(R->place); break;
    case EM_SERIES: medal = R->series_final ? medal_from_place(R->series_rank[BR_PLAYER]) : 0; break;
    case EM_DUEL: R->won = R->place == 1; medal = R->won ? 3 : 0; break;
    case EM_RAMPAGE: {
        int w = br_race_wrecks(BR_PLAYER); R->wrecks = w > R->wrecks ? w : R->wrecks;
        for (int m = 3; m >= 1; m--) if (w >= br_target_rampage(e->cls, m)) { medal = m; break; }
        break;
    }
    case EM_HOTLAP:
        for (int m = 3; m >= 1; m--) if (R->hot_time <= br_target_hotlap(F.ev, m)) { medal = m; break; }
        if (kind != 0) medal = 0;
        break;
    }
    R->medal = medal;
    /* career, records */
    R->career_points_before = (int)s->career_points; R->career_wrecks_before = (int)s->career_wrecks;
    s->career_points += (uint32_t)R->pts_total; s->career_wrecks += (uint32_t)R->wrecks;
    R->career_points_after = (int)s->career_points; R->career_wrecks_after = (int)s->career_wrecks;
    {   /* the road's record: best lap of a closed road, best finish of a link route (never a lap time that a crash made absurd) */
        int lay = br_track_index(), rt = br_track_is_open() ? 0 : br_track_route_index(), rv = br_track_reversed();
        if (br_track_is_open()) rt = 0;
        if (br_track_is_open()) { if (kind == 0 && br_race_finish_time(BR_PLAYER) > 0 && br_route_record(lay, rt, rv, br_race_finish_time(BR_PLAYER))) R->new_record = 1; }
        else if (R->best_lap > 0 && br_route_record(lay, rt, rv, R->best_lap)) R->new_record = 1;
    }
    if (R->longest_drift > (float)s->best_drift_m) { s->best_drift_m = (uint32_t)R->longest_drift; R->new_record = 1; }
    if (R->longest_oncoming > (float)s->best_oncoming_m) { s->best_oncoming_m = (uint32_t)R->longest_oncoming; R->new_record = 1; }
    if ((e->mode == EM_HOTLAP && kind == 0) || (e->mode == EM_RACE && kind == 0)) { float tsec = e->mode == EM_HOTLAP ? R->hot_time : br_race_finish_time(BR_PLAYER); uint32_t ms = (uint32_t)(tsec * 1000.0f); if (ms > 1000 && (s->hot_ms[F.ev] == 0 || ms < s->hot_ms[F.ev])) s->hot_ms[F.ev] = ms; }
    if (medal > s->medal[F.ev]) s->medal[F.ev] = (uint8_t)medal;
    count_unlocks(R);
    /* stay within the leg: the unlock parade belongs to the end of a series, not to its middle legs */
    if (e->mode == EM_SERIES && !R->series_final) { R->new_cars = 0; R->new_ms = 0; R->new_events = 0; R->new_class = -1; R->new_region = -1; R->medal = 0; }
    else mark_unlocks_seen();
    F.npages = 0;
    pg_log("FLOW result: event %d '%s' mode %s%s place %d/%d time %.2f wrecks %d (wall %d traffic %d shunt %d offroad %d, steered %d) crashes %d", F.ev + 1, e->name, br_mode_name(e->mode),
           kind == 1 ? " TIME UP" : kind == 2 ? " ELIMINATED" : "", R->place, R->nracers, R->time, R->wrecks, R->wrecks_by[0], R->wrecks_by[1], R->wrecks_by[2], R->wrecks_by[3], R->steered, R->crashes);
    pg_log("FLOW points: wreck %d aggressive %d crash %d skill %d = %d | career %d -> %d points, %d -> %d wrecks", R->pts_wreck, R->pts_aggr, R->pts_crash, R->pts_skill, R->pts_total,
           R->career_points_before, R->career_points_after, R->career_wrecks_before, R->career_wrecks_after);
    pg_log("FLOW medal: %d (was %d)%s | unlocks: cars 0x%x, class %d, region %d, %d new events, milestones 0x%x", R->medal, R->prev_medal, R->new_record ? " NEW RECORD" : "", (unsigned)R->new_cars, R->new_class, R->new_region, R->new_events, (unsigned)R->new_ms);
    if (e->mode == EM_SERIES) {
        pg_log("FLOW series leg %d: your place %d, points this leg %d, total %d, standing %d", F.leg + 1, br_race_finished(BR_PLAYER) ? br_race_finished(BR_PLAYER) : br_race_place(BR_PLAYER), R->series_pts[BR_PLAYER], R->series_total[BR_PLAYER], R->series_rank[BR_PLAYER]);
    }
    br_save_commit("event result");
    (void)medal_count;
}

static void race_over(int kind)
{
    if (F.phase == RP_FINISH) return;
    build_result(kind);
    F.phase = RP_FINISH; F.phase_t = 0; cut_clock = 0;
    results_pending = kind == 2 ? 2 : 1;
    pilot_set(1);                                          /* the car drives itself while the camera pulls round it */
    br_audio_sting(kind == 2 ? BR_STING_RESPAWN : BR_STING_FINISH);
    hud_cue(kind == 1 ? "TIME UP" : kind == 2 ? "ELIMINATED" : "FINISH", 3.0f);
    if (kind == 2) { F.res.continue_ok = 0; }
}

/* ================================================================================================ per-tick race logic (end of every simulation tick) */
void br_flow_tick(void)
{
    BR_Game *g = (BR_Game *)br_game();
    /* the rumble setting (pause menu) governs every rumble the crash module starts: with it off, cancel the pulse as soon as an event that
     * starts one has fired (crash.c rumbles on a wreck start and end, a wall hit, a boost start and a landing, on the pad the game uses).
     * This runs before the early returns below so a wreck in the crash camera (another game mode) is covered as well. */
    if (!br_sd()->rumble) {
        for (int i = 0; i < br_event_count(); i++) {
            int k = br_events()[i].kind;
            if (k == EV_CRASH_START || k == EV_CRASH_END || k == EV_CRASH_IMPACT || k == EV_HIT_WALL || k == EV_BOOST_START || k == EV_LAND) {
                int pad = g->pad >= 0 ? g->pad : 0;
                pg_pad_rumble(pad, 0, 0, 1);
                if (br_nav_pad() >= 0 && br_nav_pad() != pad) pg_pad_rumble(br_nav_pad(), 0, 0, 1);
                break;
            }
        }
    }
    if (F.screen != SC_RACE || F.paused || lost || g->mode != BR_MODE_DRIVE) return;
    const BR_EventDef *e = br_ev(F.ev);
    BR_Car *p = br_player();
    if (F.phase == RP_FINISH) return;
    if (e->mode == EM_HOTLAP && !boost_unlimited_on && br_race_clock() > 4.0f) { br_boost_unlimited(p, 1); boost_unlimited_on = 1; }
    /* the first use of boost ends the hint */
    if ((p->flags & BR_CF_BOOSTING) && !br_sd()->boost_hint_seen) br_sd()->boost_hint_seen = 1;
    switch (e->mode) {
    case EM_RAMPAGE:
        if (br_race_clock() >= 180.0f) race_over(1);
        else if (br_race_finished(BR_PLAYER)) race_over(0);
        break;
    case EM_ELIM:
        for (int i = 0; i < br_event_count(); i++) {
            const BR_Event *ev = &br_events()[i];
            if (ev->kind == EV_LAP && ev->a == BR_PLAYER && p->lap >= 2 && p->lap <= br_race_lap_count()) {
                int out = br_race_eliminate_last();
                if (getenv("BR_ELIM_ME")) out = BR_PLAYER;          /* dev: the player is the one who goes out (tests the fail screen and retry) */
                pg_log("FLOW elimination at the end of lap %d: car %d out, %d left", p->lap - 1, out, br_race_count());
                if (out == BR_PLAYER) { race_over(2); return; }
                hud_notice_eliminated(out, br_race_count());
            }
        }
        if (br_race_finished(BR_PLAYER)) race_over(0);
        break;
    default:
        if (br_race_finished(BR_PLAYER)) race_over(0);
        break;
    }
}

/* ================================================================================================ per-frame update */
static void apply_pause(int on)
{
    F.paused = on; F.pause_sel = 0;
    set_mode_for_screen();
    pg_log("FLOW %s: race clock %.3f s, player lap time %.3f s, speed %.1f m/s", on ? "paused" : "resumed", br_race_clock(), br_player()->lap_time, br_player()->speed);
}

void flow_autoconfirm(float dwell)
{
    if (!br_dev_auto_env() || dev_screen_hold) return;
    if (F.t > dwell && ((int)(F.t * 60.0f) % 14) == 0) br_nav_auto_hint(1);
}

static void update_race(void)
{
    BR_Game *g = (BR_Game *)br_game();
    const BR_EventDef *e = br_ev(F.ev);
    F.phase_t += PG_DT;
    (void)e;
    if (F.paused) { menu_pause_update(&nav); return; }
    if (nav.start && F.phase != RP_FINISH) { apply_pause(1);  return; }
    if (F.phase == RP_INTRO) {
        /* the rolling start: the camera swings in from the front quarter and settles behind in 1.6 s; READY, then GO */
        float k = F.phase_t / 1.6f;
        if (k < 1.0f) {
            const BR_Car *p = br_player();
            float ang = 3.14159f - (1.0f - gx_smooth(k)) * 2.1f;
            cam_orbit(p, ang, 5.6f + 0.2f * (1.0f - k), 1.6f + 0.8f * (1.0f - k), 58.0f, 1.0f - gx_smooth((k - 0.45f) / 0.55f));
        }
        if (F.phase_t > 0.45f && F.phase_t < 0.47f) hud_cue("READY", 0.55f);
        if (F.phase_t > 1.0f && F.phase_t < 1.02f) hud_cue("GO", 0.7f);
        if (F.phase_t > 1.6f) { F.phase = RP_DRIVE; F.phase_t = 0; }
    }
    if (F.phase == RP_FINISH) {
        cut_clock += PG_DT;
        const BR_Car *p = br_player();
        float k = cut_clock;
        float ang = 3.14159f - k * 0.85f;
        cam_orbit(p, ang, 6.6f + k * 1.2f, 1.3f + 0.45f * k, 56.0f - k * 2.0f, 1.0f);
        int skip = nav.a && cut_clock > 0.8f;
        if (cut_clock > 3.4f || skip) {
            pilot_set(0);
            br_set_timescale(1.0f);
            menu_results_enter(); flow_goto(SC_RESULTS);
            results_pending = 0;
        }
        flow_autoconfirm(1.0f);
        (void)g;
    }
}

static void update_card(void)
{
    if (!F.loaded) {
        load_delay -= PG_DT;
        if (load_delay <= 0) {
            load_event_world();
            F.t = 0;
            br_music_stop();
            set_mode_for_screen();
        }
        return;
    }
    /* the world is built: the card shows over a slow orbit round the frozen grid; A (or 4.5 s) starts the rolling start */
    cam_grid(F.t);
    F.scene = SCENE_WORLD;
    if (F.t > 4.6f || (nav.a && F.t > 1.0f)) {
        flow_goto(SC_RACE);
        F.phase = RP_INTRO; F.phase_t = 0;
        F.paused = 0;
        br_music_play(region_music(br_ev_layout(br_ev(F.ev), F.leg)));
        set_mode_for_screen();
        pg_log("FLOW race start (serial %d)", race_serial);
        return;
    }
    flow_autoconfirm(1.2f);
}

void br_flow_update(void)
{
    br_nav_poll(&nav);
    br_pad_ui_tick();                                   /* connect / disconnect / low battery toasts */
    int conn = br_nav_connected();
    F.t += PG_DT;
    if (F.screen == SC_NOPAD) {
        if (conn) { enter_title_world(); br_music_play(BR_TRK_MENU); menu_title_enter(); flow_goto(SC_TITLE); }
        set_mode_for_screen();
        return;
    }
    if (!conn) {
        if (!lost) {
            lost = 1;
            pg_log("FLOW controller lost");
            if (F.screen == SC_RACE && F.phase != RP_FINISH) { F.paused = 1; F.pause_sel = 0; }
        }
        set_mode_for_screen();
        return;
    }
    if (lost) { lost = 0; pg_log("FLOW controller back"); set_mode_for_screen(); }

    switch (F.screen) {
    case SC_TITLE: menu_title_update(&nav); flow_autoconfirm(1.0f); break;
    case SC_MAP: menu_map_update(&nav); break;
    case SC_CAR: menu_car_update(&nav); break;
    case SC_CARD: update_card(); break;
    case SC_RACE: update_race(); break;
    case SC_RESULTS: menu_results_update(&nav); break;
    default: break;
    }
    set_mode_for_screen();
}

/* ================================================================================================ pause menu actions (menu_pause.c calls these) */
void flow_pause_resume(void) { apply_pause(0); }
void flow_pause_restart(void) { apply_pause(0); flow_retry(); }

/* ================================================================================================ init */
static void parse_dev(void)
{
    const char *ae = getenv("BR_AUTO_EVENTS");
    auto_n = 0; auto_i = 0;
    if (ae) {
        const char *p = ae;
        while (*p && auto_n < 16) { int v = atoi(p); if (v >= 1 && v <= br_ev_count()) auto_events[auto_n++] = v - 1; while (*p && *p != ',') p++; if (*p == ',') p++; }
    }
    auto_once = getenv("BR_AUTO_ONCE") != NULL;
}

static void fake_results(int kind, int medal)
{
    BR_Result *R = &F.res; const BR_EventDef *e = br_ev(F.ev);
    memset(R, 0, sizeof *R);
    R->ev = F.ev; R->mode = e->mode; R->place = medal ? 4 - medal : 5; R->nracers = 6; R->time = 212.4f; R->hot_time = 81.55f; R->won = 1;
    R->best_lap = 101.04f; R->longest_drift = 262; R->longest_oncoming = 311;
    R->wrecks = 7; R->wrecks_by[0] = 3; R->wrecks_by[1] = 2; R->wrecks_by[2] = 2; R->steered = 1; R->pressure = 1; R->revenge = 1; R->best_streak = 3; R->crashes = 2;
    R->pts_wreck = 6050; R->pts_aggr = 610; R->pts_crash = 40; R->pts_skill = 1160; R->pts_total = 7860;
    R->medal = medal; R->prev_medal = 0; R->new_record = 1;
    R->career_points_before = 7600; R->career_points_after = 15460; R->career_wrecks_before = 11; R->career_wrecks_after = 18;
    R->new_cars = 1u << 2; R->new_events = 3; R->new_class = 1; R->new_region = 1; R->new_locs = (1u << 5) | (1u << 6); R->new_ms = 1u; R->continue_ok = kind != 2;
    R->eliminated = kind == 2; R->timeup = kind == 1;
    for (int i = 0; i < 8; i++) { R->series_pts[i] = br_series_points(i + 1); R->series_total[i] = 6 + (7 - i) * 2; R->series_rank[i] = i + 1; }
    R->series_final = 1;
    F.leg = 0;
    for (int i = 0; i < 8; i++) { F.series_pts[i] = R->series_total[i]; F.series_places[0][i] = i + 1; }
    menu_results_enter();
}

int br_flow_init(void)
{
    memset(&F, 0, sizeof F);
    F.ev = 0; F.car = 0; F.screen = SC_NOPAD; F.scene = SCENE_FLAT;
    lost = 0; dev_screen_hold = 0; title_ready = 0; race_serial = 0; results_pending = 0;
    br_pad_ui_reset();
    parse_dev();
    if (gx_init() != 0) return 1;
    return 0;
}

/* called by main.c after every module is up and the save is loaded */
void br_flow_start(void)
{
    BR_SaveData *s = br_sd();
    if (getenv("BR_TOURDUMP")) { tour_dump_routes(); pg_quit(); return; }
    if (getenv("BR_TOURMEASURE")) { tour_measure(); pg_quit(); return; }
    if (getenv("BR_TOURTEST")) { tour_selftest(); pg_quit(); return; }
    br_music_set_enabled(s->music);
    F.car = s->sel_car < BR_NCARS && br_prog_car_open(s->sel_car) ? s->sel_car : 0;
    F.paint = s->sel_paint[F.car];
    if (getenv("BR_CAR")) { F.car = atoi(getenv("BR_CAR")) % BR_NCARS; }
    if (getenv("BR_PAINT")) F.paint = atoi(getenv("BR_PAINT")) & 3;
    menu_map_enter();
    const char *scr = getenv("BR_SCREEN");
    const char *evs = getenv("BR_EVENT");
    int ev = evs ? atoi(evs) - 1 : -1;
    if (ev >= br_ev_count()) ev = br_ev_count() - 1;
    if (scr) dev_screen_hold = 1;
    if (!scr && ev < 0) {                                /* also BR_EVENT=0 or garbage (events are numbered from 1) */
        /* normal start: with no controller the "connect a controller" picture, otherwise straight to the title */
        if (br_nav_connected()) { enter_title_world(); br_music_play(BR_TRK_MENU); menu_title_enter(); flow_goto(SC_TITLE); }
        else flow_goto(SC_NOPAD);
        return;
    }
    if (ev >= 0) F.ev = ev;
    if (!scr && ev >= 0) {                               /* BR_EVENT alone: straight to that event's card (dev) */
        if (auto_n > 0) auto_i = 0;
        flow_start_event(ev, F.car, F.paint);
        return;
    }
    if (!strcmp(scr, "nopad")) { flow_goto(SC_NOPAD); return; }
    if (!strcmp(scr, "title")) { enter_title_world(); br_music_play(BR_TRK_MENU); menu_title_enter(); flow_goto(SC_TITLE); return; }
    if (!strcmp(scr, "map") || !strcmp(scr, "events") || !strcmp(scr, "regions")) {
        menu_map_enter(); if (ev >= 0) menu_map_select(br_loc_region(br_ev(ev)->loc), br_ev(ev)->loc, ev);
        menu_map_screen_level(!strcmp(scr, "events") ? 1 : 0);                  /* map / regions = the world, events = the location of the selected event */
        if (getenv("BR_MAPSEL")) { int a = 0, b = 0; if (sscanf(getenv("BR_MAPSEL"), "%d,%d", &a, &b) >= 1) menu_map_dev(a, b); }
        flow_goto(SC_MAP); return;
    }
    if (!strcmp(scr, "car")) { menu_car_enter(); flow_goto(SC_CAR); return; }
    if (!strcmp(scr, "unlock") || !strcmp(scr, "class") || !strcmp(scr, "points") || !strcmp(scr, "medal") || !strcmp(scr, "results") || !strcmp(scr, "end") || !strcmp(scr, "standings") || !strcmp(scr, "fail") || !strcmp(scr, "misc")) {
        if (ev < 0) F.ev = !strcmp(scr, "standings") ? 3 : 0;
        enter_title_world(); pilot_set(0); sfx_bus(1.0f);
        br_race_setup(5, 2, 4, 80.0f);
        fake_results(!strcmp(scr, "fail") ? 2 : 0, 3);
        menu_results_goto(scr);
        flow_goto(SC_RESULTS);
        return;
    }
    /* card, race, finish, pause: these need the event world */
    if (ev < 0) F.ev = 0;
    pilot_set(0); sfx_bus(1.0f);
    flow_start_event(F.ev, F.car, F.paint);
    if (!strcmp(scr, "card")) return;
    load_delay = 0;
    br_flow_update();                                  /* builds the world now */
    if (!strcmp(scr, "race") || !strcmp(scr, "pause") || !strcmp(scr, "finish")) {
        flow_goto(SC_RACE); F.phase = RP_DRIVE; F.phase_t = 0;
        if (!strcmp(scr, "pause")) apply_pause(1);
        if (!strcmp(scr, "finish")) { build_result(0); F.phase = RP_FINISH; cut_clock = 1.6f; results_pending = 1; hud_cue("FINISH", 9.0f); pilot_set(1); }
        set_mode_for_screen();
    }
}

void br_flow_render(SDL_Renderer *r, int phase)
{
    if (phase != BR_PH_OVERLAY) return;
    gx_frame_begin(r);
    switch (F.screen) {
    case SC_NOPAD: menu_nopad_render(r, F.t); break;
    case SC_TITLE: menu_title_render(r); break;
    case SC_MAP: menu_map_render(r); break;
    case SC_CAR: menu_car_render(r); break;
    case SC_CARD: menu_card_render(r, F.t, F.loaded); break;
    case SC_RACE:
        hud_draw_race(r);
        if (F.paused) menu_pause_render(r);
        break;
    case SC_RESULTS: menu_results_render(r); break;
    default: break;
    }
    if (lost && F.screen != SC_NOPAD) menu_nopad_render(r, F.t);
    br_pad_toast_render(r);                             /* last: a small slab at the top centre, over everything */
}

void br_flow_render_scene(SDL_Renderer *r)
{
    /* non-world backgrounds: the map draws itself fully in the overlay; the garage is a 3D scene */
    if (F.scene == SCENE_GARAGE) menu_car_render_scene(r);
}

void br_flow_shutdown(void) { gx_shutdown(); }

/* main.c - Boost Rivals: glue between the SDK and the modules.  Owns BR_Game, the time scale, the mode, the module order
 * and the render phases.  Nothing else lives here: game rules belong to the modules (see br.h). */
#include "br.h"
#include "drive_priv.h"

#include <stdlib.h>
#include <string.h>

static BR_Game game_state;
static float tscale = 1.0f;
static int tris_lap_max, tris_peak;

const BR_Game *br_game(void) { return &game_state; }
void  br_set_mode(int mode) { game_state.mode = mode; }
float br_dt(void) { return PG_DT * tscale; }
float br_timescale(void) { return tscale; }
void  br_set_timescale(float k) { tscale = k < 0.05f ? 0.05f : k > 2.0f ? 2.0f : k; }

#define MODULES(X) X(paint) X(track) X(scenery) X(cars) X(car) X(camera) X(traffic) X(ai) X(crash) X(debris) X(pileup) \
                   X(fx) X(audio) X(music) X(hud) X(flow) X(save) X(auto)

static void shutdown_all(int upto);

/* dev only: BR_SKIP=track,cars,fx,... leaves modules out of the render to measure what each one costs in triangles */
static int skipped(const char *name)
{
    static const char *list; static int loaded;
    if (!loaded) { list = getenv("BR_SKIP"); loaded = 1; }
    return list && strstr(list, name) != NULL;
}

/* A race starts here (T7's flow calls this too, after br_track_load() when the layout changes): the rules of the loaded track decide the
 * traffic density, the lap count (race length 3 to 4.5 min) and the rolling start; the night level, the region's music, the engine
 * sounds and the camera follow.  Dev vars (BR_LAPS, BR_RIVALS, BR_TRAFFIC, BR_NIGHT) still win. */
void br_race_start(void)
{
    const BR_TrackRules *tr = br_track_rules();
    static const float NIGHT[6] = { 0.30f, 1.00f, 1.00f, 0.45f, 0.50f, 0.30f };
    int ti = br_track_index();
    int laps = br_dev_laps() > 0 ? br_dev_laps() : (int)(225.0f / (tr->lap_estimate > 20.0f ? tr->lap_estimate : 20.0f) + 0.5f);
    if (laps < 2) laps = 2;
    if (laps > 6) laps = 6;
    br_crash_reset();
    br_fx_clear();
    br_traffic_clear();
    br_traffic_set_density(br_dev_traffic() >= 0 ? br_dev_traffic() : tr->traffic_per_10s);
    if (!getenv("BR_NIGHT")) br_cars_set_night(NIGHT[(ti < 0 ? 0 : ti) % 6]);
    br_race_setup(br_dev_rivals(), laps, 4, tr->start_speed * BR_KMH);
    game_state.finished = 0; game_state.race_time = 0; game_state.laps_total = laps;
    BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        if (cs[i].role != BR_ROLE_PLAYER && cs[i].role != BR_ROLE_RIVAL) continue;
        int k = br_car_class(&cs[i]);
        br_audio_set_class(i, k == BR_CLASS_SUPER ? BR_ENG_SUPER : k == BR_CLASS_SPORT ? BR_ENG_SPORT : BR_ENG_COMPACT);
    }
    int reg = br_track_region(ti < 0 ? 0 : ti);
    br_music_play(reg == BR_REGION_CITY ? BR_TRK_CITY : reg == BR_REGION_MOUNTAIN ? BR_TRK_MOUNTAIN : BR_TRK_COAST);
    if (getenv("BR_BOOST")) { BR_Car *p = br_player(); p->boost = p->boost_cap * (float)atof(getenv("BR_BOOST")); }   /* dev: a charged bar at the start */
    br_camera_snap();
}

static int game_init(SDL_Renderer *r)
{
    (void)r;
    memset(&game_state, 0, sizeof game_state);
    game_state.laps_total = BR_LAPS; game_state.pad = -1; game_state.dev_auto = br_dev_auto_env();
    game_state.mode = BR_MODE_NOPAD;
    tscale = 1.0f; tris_lap_max = tris_peak = 0;
    pg_pad_pointer(false);
#define INIT(m) if (br_##m##_init() != 0) pg_fatal("boost-rivals: module " #m " failed to initialise");
    MODULES(INIT)
#undef INIT
    br_save_init();
    br_flow_start();
    br_camera_update();
    pg_log("boost-rivals: ready (car %d tris)", br_cars_tris());
    return 0;
}

static void game_update(void)
{
    BR_Game *g = &game_state;
    BR_Input in; BR_Controls ctl;
    memset(&in, 0, sizeof in);
    if (!g->dev_auto) br_input_read(&in, &ctl);
    br_events_clear();
    br_flow_update();                                 /* T7: input, screens, modes, pause, camera for the screens (sets g->mode) */
    g->pad = br_flow_pad();
    br_camera_look_back(in.look_back && br_flow_in_race());
    br_auto_update();                                 /* dev: BR_SIMX runs extra whole ticks through br_sim_tick() first */
    br_sim_tick();
}

/* One whole simulation tick of everything that moves, sounds or is drawn from state (all modules but flow and auto), in the order that
 * matters.  game_update() calls it once; BR_SIMX calls it n-1 more times before that, so a long headless race exercises the camera, fx,
 * audio, music and HUD under the sanitizers as well. */
static const char *ev_name(int k)
{
    switch (k) {
    case EV_WRECK: return "WRECK"; case EV_TAKEDOWN: return "TAKEDOWN"; case EV_REWARD: return "REWARD"; case EV_CRASH_START: return "CRASH_START";
    case EV_CRASH_END: return "CRASH_END"; case EV_LAND: return "LAND"; case EV_CUTAWAY_START: return "CUTAWAY_START"; case EV_CUTAWAY_END: return "CUTAWAY_END";
    case EV_WRECK_GONE: return "WRECK_GONE"; case EV_CRASH_BONUS: return "CRASH_BONUS"; default: return "?";
    }
}
void br_sim_tick(void)
{
    BR_Game *g = &game_state;
    if (g->mode == BR_MODE_DRIVE && !g->finished && !br_crash_clock_paused()) g->race_time += br_dt();
    br_car_update();
    br_ai_update();
    br_traffic_update();
    br_crash_update();
    br_debris_update();
    br_pileup_update();
    br_camera_update();
    br_fx_update();
    br_audio_update();
    br_music_update();
    br_hud_update();
    br_save_update();
    br_flow_tick();                                    /* T7: lap / finish / wreck / clock rules of the event modes for this tick */

    if (br_dev_evlog()) {                              /* BR_EVLOG=1: the wreck / reward / crash events with their tick (evidence logs) */
        for (int i = 0; i < br_event_count(); i++) {
            const BR_Event *e = &br_events()[i];
            switch (e->kind) {
            case EV_WRECK: case EV_TAKEDOWN: case EV_REWARD: case EV_CRASH_START: case EV_CRASH_END: case EV_CUTAWAY_START: case EV_CUTAWAY_END:
            case EV_WRECK_GONE: case EV_CRASH_BONUS: case EV_LAND:
                pg_log("EV t=%llu %s a=%d b=%d value=%.2f | player bar %.2f/%.2f flags=%x | car a: s=%.1f d=%.1f v=%.1f y=%.2f", (unsigned long long)pg_ticks(), ev_name(e->kind), e->a, e->b, e->value, br_player()->boost, br_player()->boost_cap, (unsigned)br_player()->flags, e->a >= 0 && e->a < BR_MAX_CARS ? br_cars()[e->a].s : 0.0f, e->a >= 0 && e->a < BR_MAX_CARS ? br_cars()[e->a].d : 0.0f, e->a >= 0 && e->a < BR_MAX_CARS ? br_cars()[e->a].speed : 0.0f, e->a >= 0 && e->a < BR_MAX_CARS ? br_cars()[e->a].pos.y : 0.0f); break;
            default: break;
            }
        }
    }
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->a != BR_PLAYER) continue;
        if (e->kind == EV_FINISH) g->finished = 1;
        if ((e->kind == EV_LAP || e->kind == EV_FINISH) && br_dev_log() >= 1) {
            pg_log("lap %d done in %.1f s, tris max this lap %d", br_player()->lap - 1, e->value, tris_lap_max);
            tris_lap_max = 0;
        }
    }
}

static void game_render(SDL_Renderer *r)
{
    int scene = br_flow_scene();
    if (scene == 1) {
        const BR_View *v = br_view();
        pg3d_begin(&v->cam);
        for (int ph = BR_PH_BACKDROP; ph <= BR_PH_FX; ph++) {
#define DRAW(m) if (!skipped(#m)) br_##m##_render(r, ph);
            MODULES(DRAW)
        }
        pg3d_end(r);
        {   /* overlay: every module in order, the crash overlay (letterbox, banner, popup) LAST so nothing paints over it */
            int ph = BR_PH_OVERLAY;
#define DRAWO(m) if (!skipped(#m) && strcmp(#m, "crash") != 0) br_##m##_render(r, ph);
            MODULES(DRAWO)
#undef DRAWO
            if (!skipped("crash") && br_flow_in_race()) br_crash_render(r, ph);
#undef DRAW
        }
    } else {
        /* menus: a flat backdrop or the garage; only the flow draws */
        SDL_SetRenderDrawColor(r, 6, 8, 24, 255);
        SDL_RenderClear(r);
        if (scene == 2) br_flow_render_scene(r);
        br_flow_render(r, BR_PH_OVERLAY);
    }
    int t = pg3d_last_tris();
    if (t > tris_lap_max) tris_lap_max = t;
    if (t > tris_peak) tris_peak = t;
}

static void shutdown_all(int upto)
{
    (void)upto;
#define DOWN(m) br_##m##_shutdown();
    /* reverse of init */
    br_auto_shutdown(); br_save_shutdown(); br_flow_shutdown(); br_hud_shutdown(); br_music_shutdown(); br_audio_shutdown();
    br_fx_shutdown(); br_pileup_shutdown(); br_debris_shutdown(); br_crash_shutdown(); br_ai_shutdown(); br_traffic_shutdown();
    br_camera_shutdown(); br_car_shutdown(); br_cars_shutdown(); br_scenery_shutdown(); br_track_shutdown(); br_paint_shutdown();
#undef DOWN
}

static void game_shutdown(void)
{
    if (br_dev_log() >= 1) pg_log("tris peak over the run: %d", tris_peak);
    shutdown_all(0);
}

static const PG_Game game = { "boost-rivals", "Boost Rivals", game_init, game_update, game_render, game_shutdown };

int main(int argc, char **argv) { return pg_run(&game, argc, argv); }

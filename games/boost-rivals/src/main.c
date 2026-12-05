/* main.c - Boost Rivals: glue between the SDK and the modules.  Owns BR_Game, the time scale, the mode, the module order
 * and the render phases.  Nothing else lives here: game rules belong to the modules (see br.h). */
#include "br.h"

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

static int game_init(SDL_Renderer *r)
{
    (void)r;
    memset(&game_state, 0, sizeof game_state);
    game_state.laps_total = BR_LAPS; game_state.pad = -1; game_state.dev_auto = br_dev_auto();
    game_state.mode = game_state.dev_auto ? BR_MODE_DRIVE : BR_MODE_NOPAD;
    tscale = 1.0f; tris_lap_max = tris_peak = 0;
    pg_pad_pointer(false);
#define INIT(m) if (br_##m##_init() != 0) pg_fatal("boost-rivals: module " #m " failed to initialise");
    MODULES(INIT)
#undef INIT
    br_camera_snap();
    br_camera_update();
    pg_log("boost-rivals: ready (car %d tris)", br_cars_tris());
    return 0;
}

static void game_update(void)
{
    BR_Game *g = &game_state;
    BR_Input in; BR_Controls ctl;
    if (g->dev_auto) { memset(&in, 0, sizeof in); in.connected = 1; in.pad = -1; }
    else br_input_read(&in, &ctl);
    g->pad = in.pad;
    if (g->mode == BR_MODE_NOPAD && in.connected) g->mode = BR_MODE_DRIVE;
    else if (g->mode != BR_MODE_NOPAD && !in.connected) g->mode = BR_MODE_NOPAD;
    if (in.pause_pressed) {
        if (g->mode == BR_MODE_DRIVE) g->mode = BR_MODE_PAUSED;
        else if (g->mode == BR_MODE_PAUSED) g->mode = BR_MODE_DRIVE;
    }
    br_camera_look_back(in.look_back);
    br_events_clear();
    if (g->mode == BR_MODE_DRIVE && !g->finished) g->race_time += br_dt();

    br_flow_update();
    br_auto_update();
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
    const BR_View *v = br_view();
    pg3d_begin(&v->cam);
    for (int ph = BR_PH_BACKDROP; ph <= BR_PH_FX; ph++) {
#define DRAW(m) if (!skipped(#m)) br_##m##_render(r, ph);
        MODULES(DRAW)
    }
    pg3d_end(r);
    {
        int ph = BR_PH_OVERLAY;
        MODULES(DRAW)
#undef DRAW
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

/* flow_route.c - which road shape an event is driven on: (layout, route, reverse), the modes an open route allows, and the per-route best times.
 *
 * The event table (flow_data.c) names a layout only.  A route (a sub-loop, a point-to-point link) and the direction are chosen here:
 *   br_flow_set_event_route(ev, route, reverse)   override for one event (route < 0 = the layout's default 0; reverse is 0 or 1)
 *   br_flow_event_route(ev, &route, &reverse)     what the event will use (override, else the dev env BR_ROUTE / BR_REVERSE, else 0/0)
 *   br_flow_load_for_event(ev, layout, mode)      loads the layout with that route and direction (safe: an unknown route falls back to 0,
 *                                                 a failed load falls back to the forward default route)
 * Modes: a closed route allows every mode.  An OPEN (link) route allows RACE, DUEL and SERIES legs; RAMPAGE, ELIM and HOTLAP are not allowed on
 * it (br_flow_mode_allowed) because they count laps or need a lap line that an open route does not have; the flow falls back to the layout's
 * closed route for those.  Best times for a route are kept in their own save record "routes" (small, written only when a record falls). */
#include "br.h"
#include "flow.h"

#define NEVMAX 64
static struct { int8_t set, route, reverse; } OV[NEVMAX];

void br_flow_set_event_route(int ev, int route, int reverse)
{
    if (ev < 0 || ev >= NEVMAX) return;
    OV[ev].set = 1; OV[ev].route = (int8_t)(route < 0 || route > 100 ? 0 : route); OV[ev].reverse = reverse ? 1 : 0;
}

void br_flow_event_route(int ev, int *route, int *reverse)
{
    int r = 0, v = 0;
    const char *er = getenv("BR_ROUTE"), *evr = getenv("BR_REVERSE");
    if (er) r = atoi(er);
    if (evr) v = atoi(evr) ? 1 : 0;
    if (ev >= 0 && ev < NEVMAX && OV[ev].set) { r = OV[ev].route; v = OV[ev].reverse; }
    if (route) *route = r;
    if (reverse) *reverse = v;
}

/* 1 if the event mode may be driven on a route (an open route is race / duel / series only) */
int br_flow_mode_allowed(int mode, int open_route)
{
    if (!open_route) return 1;
    return mode == EM_RACE || mode == EM_DUEL || mode == EM_SERIES;
}

int br_flow_load_for_event(int ev, int layout, int mode)
{
    int r, v;
    br_flow_event_route(ev, &r, &v);
    if (getenv("BR_TRACKFORCE")) layout = atoi(getenv("BR_TRACKFORCE"));        /* dev: the same override br_track_load honours */
    if (r < 0 || r >= br_track_route_count(layout)) r = 0;
    int rc = br_track_load_route(layout, r, v);
    if (rc == 0 && br_track_is_open() && !br_flow_mode_allowed(mode, 1)) rc = br_track_load_route(layout, 0, v);
    if (rc != 0) rc = br_track_load_route(layout, 0, 0);
    return rc;
}

/* ---- best times per route: key = layout*16 + route*2 + reverse */
#define NKEY (12 * 16)                   /* layouts 0..11 */
typedef struct { uint32_t magic; uint32_t ms[NKEY]; } RouteSave;
static RouteSave RS;
static int loaded;
static void load(void)
{
    if (loaded) return;
    loaded = 1;
    RouteSave t;
    if (pg_load("routes", &t, sizeof t) && t.magic == 0x42525254u) RS = t;
}
static int key(int layout, int route, int rev) { return layout * 16 + (route & 7) * 2 + (rev ? 1 : 0); }
uint32_t br_route_best_ms(int layout, int route, int rev) { load(); int k = key(layout, route, rev); return k >= 0 && k < NKEY ? RS.ms[k] : 0; }
/* returns 1 if it is a new record (and saves it) */
int br_route_record(int layout, int route, int rev, float seconds)
{
    load();
    int k = key(layout, route, rev);
    if (k < 0 || k >= NKEY || seconds <= 1.0f) return 0;
    uint32_t ms = (uint32_t)(seconds * 1000.0f);
    if (RS.ms[k] && RS.ms[k] <= ms) return 0;
    RS.magic = 0x42525254u; RS.ms[k] = ms;
    pg_save("routes", &RS, sizeof RS);
    return 1;
}

/* flow_route.c - which road an event is driven on: (layout, route, reverse), the modes an open route allows, and the per-road best times.
 *
 * The event table (flow_data.c) names the road of every event (and of every leg of a series).  This file loads it safely and keeps the records:
 *   br_flow_set_event_route(ev, route, reverse)   override for one event (dev / tests; route < 0 = the table's, reverse 0 or 1)
 *   br_flow_event_route(ev, &route, &reverse)     what the event will use for its first road (override, else the dev env BR_ROUTE / BR_REVERSE, else the table)
 *   br_flow_load_road(layout, route, rev, mode)   loads a road (safe: an unknown route falls back to 0, a failed load to the forward full road, then to Gull Head)
 *   br_flow_load_for_event(ev, layout, mode)      the same for the first road of an event
 * Modes: a closed route allows every mode.  An OPEN (link) route allows RACE, DUEL and SERIES legs only (br_flow_mode_allowed): rampage, elimination and
 * hot lap count laps or need a lap line.  The tour never puts those on a link; the flow falls back to the layout's closed route if a dev switch does.
 * Best times per road live in the main save record (route_ms, key from br_route_key): the best lap of a closed road, the best finish of a link. */
#include "br.h"
#include "flow.h"

#define NEVMAX BR_NEV
static struct { int8_t set, route, reverse; } OV[NEVMAX];

void br_flow_set_event_route(int ev, int route, int reverse)
{
    if (ev < 0 || ev >= NEVMAX) return;
    OV[ev].set = 1; OV[ev].route = (int8_t)(route < 0 || route > 100 ? -1 : route); OV[ev].reverse = reverse ? 1 : 0;
}

void br_flow_event_route(int ev, int *route, int *reverse)
{
    const BR_EventDef *e = br_ev(ev);
    int r = br_ev_route(e, 0), v = br_ev_rev(e, 0);
    const char *er = getenv("BR_ROUTE"), *evr = getenv("BR_REVERSE");
    if (er) r = atoi(er);
    if (evr) v = atoi(evr) ? 1 : 0;
    if (ev >= 0 && ev < NEVMAX && OV[ev].set) { if (OV[ev].route >= 0) r = OV[ev].route; v = OV[ev].reverse; }
    if (route) *route = r;
    if (reverse) *reverse = v;
}

/* 1 if the event mode may be driven on a route (an open route is race / duel / series only) */
int br_flow_mode_allowed(int mode, int open_route)
{
    if (!open_route) return 1;
    return mode == EM_RACE || mode == EM_DUEL || mode == EM_SERIES;
}

int br_flow_load_road(int layout, int route, int rev, int mode)
{
    if (getenv("BR_TRACKFORCE")) layout = atoi(getenv("BR_TRACKFORCE"));        /* dev: the same override br_track_load honours (this is how the legacy layouts are reached) */
    if (route < 0 || route >= br_track_route_count(layout)) route = 0;
    int rc = br_track_load_route(layout, route, rev);
    if (rc == 0 && br_track_is_open() && !br_flow_mode_allowed(mode, 1)) rc = br_track_load_route(layout, 0, rev);
    if (rc != 0) rc = br_track_load_route(layout, 0, 0);
    if (rc != 0) { pg_log("FLOW road %d/%d could not be loaded: Gull Head instead", layout, route); rc = br_track_load_route(BR_LOC_FIRST, 0, 0); }
    return rc;
}

int br_flow_load_for_event(int ev, int layout, int mode)
{
    int r, v;
    br_flow_event_route(ev, &r, &v);
    return br_flow_load_road(layout, r, v, mode);
}

/* ---- best times per road */
uint32_t br_route_best_ms(int layout, int route, int rev) { int k = br_route_key(layout, route, rev); return k >= 0 ? br_sd()->route_ms[k] : 0; }
/* returns 1 if it is a new record (the caller commits the save) */
int br_route_record(int layout, int route, int rev, float seconds)
{
    int k = br_route_key(layout, route, rev);
    if (k < 0 || seconds <= 1.0f || seconds > 3500.0f) return 0;
    uint32_t ms = (uint32_t)(seconds * 1000.0f);
    if (br_sd()->route_ms[k] && br_sd()->route_ms[k] <= ms) return 0;
    br_sd()->route_ms[k] = ms;
    return 1;
}

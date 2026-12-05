/* flow_tour.c - the tour's geography and availability: which roads an event uses, whether it can be played in this build, the roads of a location with
 * their length, best time and targets, and three developer tools:
 *   BR_TOURDUMP=1     print every road of the world (layout, route, direction, length, lap estimate)
 *   BR_TOURMEASURE=1  (with BR_AUTO=1) drive every road the tour uses with the autopilot and print the pace table (flow_targets.c is made from it)
 *   BR_TOURTEST=1     check the unlock flow: play the whole table with perfect results and see that everything opens (BR_TOURTEST_ALL=1: as if every location were built) */
#include "flow.h"
#include "drive_priv.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const BR_PaceRow BR_PACE[];
extern const int BR_PACE_N;

static int force_all;                    /* tour_selftest: pretend every location is built */
int tour_force_all(void) { return force_all; }

/* ---------------------------------------------------------------------------------------------- availability */
int br_ev_loc_of_layout(int layout)
{
    if (layout >= BR_LOC_FIRST && layout < BR_LOC_FIRST + BR_LOC_N) return layout - BR_LOC_FIRST;
    if (layout >= BR_LINK_FIRST && layout < BR_LINK_FIRST + BR_LINK_N) { int a = -1; br_loc_link_ends(layout - BR_LINK_FIRST, &a, NULL); return a; }
    return -1;
}

static int road_ok(int layout, int route, int mode)
{
    if (layout >= BR_LOC_FIRST && layout < BR_LOC_FIRST + BR_LOC_N) {
        if (force_all) return 1;
        if (!br_loc_built(layout - BR_LOC_FIRST)) return 0;
        return route >= 0 && route < br_track_route_count(layout);
    }
    if (layout >= BR_LINK_FIRST && layout < BR_LINK_FIRST + BR_LINK_N) {
        if (force_all) return mode == EM_RACE || mode == EM_DUEL || mode == EM_SERIES;
        if (!br_loc_link_ends(layout - BR_LINK_FIRST, NULL, NULL)) return 0;
        return route == 0 && br_flow_mode_allowed(mode, 1);            /* an open road allows race, duel and series legs only */
    }
    return 0;                                                           /* the legacy layouts are not part of the tour */
}

int br_ev_available(int ev)
{
    static int8_t cache[BR_NEV];
    static int init;
    int n = br_ev_count();
    if (!init) { memset(cache, -1, sizeof cache); init = 1; }
    if (ev < 0 || ev >= n) return 0;
    if (force_all) {
        const BR_EventDef *e = br_ev(ev);
        for (int l = 0; l < (e->mode == EM_SERIES ? 3 : 1); l++) if (!road_ok(br_ev_layout(e, l), br_ev_route(e, l), e->mode)) return 0;
        return 1;
    }
    if (cache[ev] < 0) {
        const BR_EventDef *e = br_ev(ev);
        int ok = 1;
        for (int l = 0; l < (e->mode == EM_SERIES ? 3 : 1); l++) if (!road_ok(br_ev_layout(e, l), br_ev_route(e, l), e->mode)) ok = 0;
        cache[ev] = (int8_t)ok;
    }
    return cache[ev];
}

/* ---------------------------------------------------------------------------------------------- pace tables */
const BR_PaceRow *br_pace_row(int layout, int route, int rev)
{
    for (int i = 0; i < BR_PACE_N; i++) if (BR_PACE[i].layout == layout && BR_PACE[i].route == route && BR_PACE[i].rev == (rev ? 1 : 0)) return &BR_PACE[i];
    return NULL;
}
float br_route_len(int layout, int route)
{
    const BR_PaceRow *r = br_pace_row(layout, route, 0);
    if (r && r->len > 0) return r->len;
    int loc = br_ev_loc_of_layout(layout);
    if (layout >= BR_LINK_FIRST) return 2400.0f;
    float full = loc >= 0 ? br_loc_length(loc) : 0.0f;
    return full > 0 ? (route == 0 ? full : full * 0.5f) : 6000.0f;
}
/* No measured row (a road that appeared after the table was made): from the length with the average speeds the table shows.  Fitted to the measured rows
 * (README, "Tour expansion"): hot lap gold 62.5 m/s on average, silver +8 %, bronze +17 %; autopilot laps (class 0..2) 47.5 / 50.5 / 58 m/s. */
float br_pace_estimate(int layout, int route, int rev, int kind)
{
    (void)rev;
    float len = br_route_len(layout, route);
    static const float v[6] = { 62.5f, 62.5f / 1.08f, 62.5f / 1.17f, 47.5f, 50.5f, 58.0f };
    return len / v[kind < 0 ? 0 : kind > 5 ? 5 : kind];
}

/* ---------------------------------------------------------------------------------------------- roads of a location */
void br_tour_route_info(int layout, int route, int rev, BR_RouteInfo *o)
{
    memset(o, 0, sizeof *o);
    o->layout = layout; o->route = route; o->rev = rev ? 1 : 0;
    o->open = layout >= BR_LINK_FIRST;
    o->len_m = br_route_len(layout, route);
    int k = br_route_key(layout, route, rev);
    o->best_ms = k >= 0 ? br_sd()->route_ms[k] : 0;
    if (o->open) {
        int a = -1, b = -1;
        br_loc_link_ends(layout - BR_LINK_FIRST, &a, &b);
        snprintf(o->name, sizeof o->name, "LINK TO %s", br_loc_title(rev ? a : b));
    } else if (route == 0) {
        snprintf(o->name, sizeof o->name, "%s", rev ? "FULL LAP REVERSE" : "FULL LAP");
    } else {
        const char *n = br_track_route_name(layout, route);
        char up[32]; size_t i = 0;
        for (; n[i] && i < sizeof up - 1; i++) up[i] = (char)(n[i] >= 'a' && n[i] <= 'z' ? n[i] - 32 : n[i]);
        up[i] = 0;
        snprintf(o->name, sizeof o->name, "%s%s", up, rev ? " REVERSE" : "");
    }
    const BR_PaceRow *r = br_pace_row(layout, route, rev);
    for (int c = 0; c < 3; c++) o->par_s[c] = r && r->par[c] > 0 ? r->par[c] : br_pace_estimate(layout, route, rev, 3 + c);
    if (!o->open) {
        o->gold_s = r && r->hot[0] > 0 ? r->hot[0] : br_pace_estimate(layout, route, rev, 0);
        o->silver_s = r && r->hot[1] > 0 ? r->hot[1] : br_pace_estimate(layout, route, rev, 1);
        o->bronze_s = r && r->hot[2] > 0 ? r->hot[2] : br_pace_estimate(layout, route, rev, 2);
    }
}

int br_tour_loc_routes(int loc, BR_RouteInfo *out, int max)
{
    int n = 0, evs[64];
    int ne = br_tour_loc_events(loc, evs, 64);
    for (int i = 0; i < ne; i++) {
        const BR_EventDef *e = br_ev(evs[i]);
        if (e->mode == EM_SERIES) continue;
        int found = -1;
        for (int j = 0; j < n; j++) if (out[j].layout == e->layout && out[j].route == e->route && out[j].rev == e->rev) found = j;
        if (found < 0) {
            if (n >= max) continue;
            br_tour_route_info(e->layout, e->route, e->rev, &out[n]);
            found = n++;
        }
        out[found].nev++;
        if (br_sd()->medal[evs[i]]) out[found].have++;
    }
    /* order: loops by route then direction, links last */
    for (int i = 1; i < n; i++) {
        BR_RouteInfo t = out[i];
        int key = (t.open ? 100 : 0) + t.route * 2 + t.rev, j = i - 1;
        while (j >= 0 && ((out[j].open ? 100 : 0) + out[j].route * 2 + out[j].rev) > key) { out[j + 1] = out[j]; j--; }
        out[j + 1] = t;
    }
    return n;
}

void br_tour_describe(const BR_EventDef *e, int leg, char *buf, int n)
{
    int lay = br_ev_layout(e, leg), rt = br_ev_route(e, leg), rv = br_ev_rev(e, leg);
    BR_RouteInfo ri;
    br_tour_route_info(lay, rt, rv, &ri);
    int loc = br_ev_loc_of_layout(lay);
    if (ri.open) snprintf(buf, (size_t)n, "%s  %s", br_loc_title(loc), ri.name);
    else snprintf(buf, (size_t)n, "%s  %s", br_loc_title(loc), ri.name);
}

/* ================================================================================================ dev: the dump of every road */
void tour_dump_routes(void)
{
    for (int lay = BR_LOC_FIRST; lay < BR_LINK_FIRST + BR_LINK_N; lay++) {
        int nr = br_track_route_count(lay);
        for (int r = 0; r < nr; r++) for (int rev = 0; rev < 2; rev++) {
            br_track_load_route(lay, r, rev);
            const BR_TrackRules *tr = br_track_rules();
            printf("ROUTE layout %d %s route %d '%s' rev %d len %.0f open %d lap_est %.1f traffic %.1f branches %d junctions %d valid %d\n", lay, br_track_id(lay), r,
                   br_track_route_name(lay, r), rev, br_track_length(), tr->open_route, tr->lap_estimate, tr->traffic_per_10s, tr->branches, tr->junctions, br_track_valid());
        }
    }
    fflush(stdout);
}

/* ================================================================================================ dev: measure the pace of every road */
static void tick_lean(void)
{
    br_car_update();
    br_ai_update();
    br_traffic_update();
    br_crash_update();
    br_debris_update();
}

/* one run: 1 lap (a loop) or the whole road (a link), no rivals, the road's own traffic.  cls: 0 compact (ROOK) 1 sport (VESPER) 2 super (HALCYON).  hot: the loan
 * (unlimited boost after 4 s).  Returns the finish time, *crashes the player's wrecks, 0 when the run did not finish. */
static float run_one(int cls, int skill, int seed, int hot, int *crashes)
{
    pg_srand((uint32_t)seed * 2654435761u + 17u);
    const BR_TrackRules *tr = br_track_rules();
    BR_Car *p = br_player();
    br_set_timescale(1.0f);
    br_boost_unlimited(p, 0);
    p->model = cls == 0 ? BR_CAR_ROOK : cls == 1 ? BR_CAR_VESPER : BR_CAR_HALCYON;
    p->paint = 0;
    p->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_GHOST);
    br_car_set_class(p, cls);
    br_crash_set_mode(BR_CRASHMODE_RACE);
    br_crash_reset();
    br_fx_clear();
    br_traffic_clear();
    br_traffic_set_density(tr->traffic_per_10s);
    br_ai_set_mode(hot ? BR_AIMODE_HOTLAP : BR_AIMODE_RACE);
    br_ai_set_difficulty(0.5f);
    br_race_setup(0, 1, 1, tr->start_speed * BR_KMH);
    br_auto_set_skill(skill);
    br_set_mode(BR_MODE_DRIVE);
    int unl = 0;
    long maxticks = 60L * 60 * 10;                      /* ten minutes */
    for (long t = 0; t < maxticks; t++) {
        br_events_clear();
        tick_lean();
        if (hot && !unl && br_race_clock() > 4.0f) { br_boost_unlimited(p, 1); unl = 1; }
        if (br_race_finished(BR_PLAYER)) {
            if (crashes) *crashes = br_stats(BR_PLAYER)->crashes;
            return br_race_finish_time(BR_PLAYER);
        }
    }
    if (crashes) *crashes = br_stats(BR_PLAYER)->crashes;
    return 0.0f;
}

static int cmp_f(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static float median(float *v, int n) { qsort(v, (size_t)n, sizeof *v, cmp_f); return v[n / 2]; }
#define CRASH_S 4.0f             /* seconds a wreck costs (the reference's respawn, README) */

void tour_measure(void)
{
    if (!br_dev_auto()) { printf("TOURMEASURE needs BR_AUTO=1\n"); return; }
    int seeds = getenv("BR_TM_SEEDS") ? atoi(getenv("BR_TM_SEEDS")) : 3;
    if (seeds < 1) seeds = 1;
    if (seeds > 9) seeds = 9;
    int only[40], nonly = 0;
    const char *lst = getenv("BR_TM_LAYOUTS");
    while (lst && *lst && nonly < 40) { only[nonly++] = atoi(lst); while (*lst && *lst != ',') lst++; if (*lst == ',') lst++; }
    int all = getenv("BR_TM_ALL") != NULL;
    for (int lay = BR_LOC_FIRST; lay < BR_LINK_FIRST + BR_LINK_N; lay++) {
        if (nonly) { int ok = 0; for (int i = 0; i < nonly; i++) if (only[i] == lay) ok = 1; if (!ok) continue; }
        if (lay < BR_LINK_FIRST ? !br_loc_built(lay - BR_LOC_FIRST) : !br_loc_link_ends(lay - BR_LINK_FIRST, NULL, NULL)) continue;
        int nr = lay >= BR_LINK_FIRST ? 1 : br_track_route_count(lay);
        for (int r = 0; r < nr && r < 4; r++) for (int rev = 0; rev < 2; rev++) {
            int used = all;
            for (int i = 0; i < br_ev_count() && !used; i++) {
                const BR_EventDef *e = br_ev(i);
                for (int l = 0; l < (e->mode == EM_SERIES ? 3 : 1); l++)
                    if (br_ev_layout(e, l) == lay && br_ev_route(e, l) == r && br_ev_rev(e, l) == rev) used = 1;
            }
            if (!used) continue;
            br_track_load_route(lay, r, rev);
            int open = br_track_rules()->open_route;
            float len = br_track_length();
            float hot_med[3] = { 0, 0, 0 }, par[3] = { 0, 0, 0 };
            char raw[240]; int o = 0; raw[0] = 0;
            if (!open) {
                for (int sk = 0; sk < 3; sk++) {
                    float v[9]; int nv = 0, nc = 0;
                    for (int sd = 1; sd <= seeds; sd++) {
                        int cr = 0; float t = run_one(2, sk, sd, 1, &cr);
                        if (t > 0) { v[nv++] = t - CRASH_S * (float)cr; nc += cr; }
                    }
                    hot_med[sk] = nv ? median(v, nv) : 0.0f;
                    o += snprintf(raw + o, sizeof raw - (size_t)o, " s%d=%.1f(%dcr)", sk, (double)hot_med[sk], nc);
                }
            }
            for (int c = 0; c < 3; c++) {
                float v[9]; int nv = 0;
                for (int sd = 1; sd <= seeds; sd++) { float t = run_one(c, 1, sd, 0, NULL); if (t > 0) v[nv++] = t; }
                par[c] = nv ? median(v, nv) : 0.0f;
            }
            /* medals: gold a hair under the expert autopilot (crash time taken out), silver the average autopilot, bronze the novice; at least 7 % and 8 % apart */
            float fast = hot_med[1] > 0 && hot_med[2] > 0 ? fminf(hot_med[1], hot_med[2]) : hot_med[2] > 0 ? hot_med[2] : hot_med[1];
            float slow = fmaxf(hot_med[1], hot_med[2]);
            float g = fast * 0.98f, s = slow, b = hot_med[0];
            if (!open) {
                /* the ladder stays humane: the autopilots are erratic (a crash or a stall can add a minute), so each step is held to 7..30 % / 8..25 % */
                if (s < g * 1.07f) s = g * 1.07f;
                if (s > g * 1.30f) s = g * 1.30f;
                if (b < s * 1.08f) b = s * 1.08f;
                if (b > s * 1.25f) b = s * 1.25f;
                g = floorf(g * 10.0f + 0.5f) / 10.0f; s = floorf(s * 10.0f + 0.5f) / 10.0f; b = floorf(b * 10.0f + 0.5f) / 10.0f;
            }
            printf("TTRAW layout %d route %d rev %d len %.0f open %d hot(%s) par %.1f/%.1f/%.1f\n", lay, r, rev, (double)len, open, raw, (double)par[0], (double)par[1], (double)par[2]);
            printf("TT    { %d, %d, %d, %.1ff, { %.1ff, %.1ff, %.1ff }, { %.1ff, %.1ff, %.1ff } },\n", lay, r, rev, (double)len, (double)g, (double)s, (double)b, (double)par[0], (double)par[1], (double)par[2]);
            fflush(stdout);
        }
    }
}

/* ================================================================================================ dev: the unlock flow */
void tour_selftest(void)
{
    BR_SaveData *s = br_sd();
    int n = br_ev_count();
    if (getenv("BR_TOURTEST_ALL")) force_all = 1;
    br_save_preset("fresh");
    int avail = 0, norder = 0;
    for (int i = 0; i < n; i++) if (br_ev_available(i)) avail++;
    printf("TOURTEST events %d available %d (%s)\n", n, avail, force_all ? "all locations pretended built" : "this build");
    /* play: every round earn gold in every event that is open; repeat until nothing new opens */
    int done[BR_NEV] = { 0 };
    for (int round = 1; round <= 200; round++) {
        int any = 0;
        for (int i = 0; i < n; i++) {
            if (done[i] || !br_ev_available(i) || !br_prog_event_open(i, NULL, 0)) continue;
            s->medal[i] = 3; done[i] = 1; any = 1; norder++;
        }
        if (!any) break;
    }
    int stuck = 0;
    for (int i = 0; i < n; i++) if (br_ev_available(i) && !done[i]) {
        char why[96]; br_prog_event_open(i, why, sizeof why);
        printf("TOURTEST NEVER OPENS: #%d %s  (%s)\n", i + 1, br_ev(i)->name, why); stuck++;
    }
    int cars_ok = 0;
    for (int c = 0; c < BR_NCARS; c++) cars_ok += br_prog_car_open(c);
    int cls_ok = br_prog_class_open(1) + br_prog_class_open(2);
    printf("TOURTEST after perfect play: %d of %d events opened, %d never open, cars open %d/8 (wasp and talon need counters), classes open %d/2\n", norder, avail, stuck, cars_ok, cls_ok);
    /* the first events: what a fresh save can play */
    br_save_preset("fresh");
    int open0 = 0;
    for (int i = 0; i < n; i++) if (br_ev_available(i) && br_prog_event_open(i, NULL, 0)) { open0++; printf("TOURTEST open at the start: #%d %s\n", i + 1, br_ev(i)->name); }
    printf("TOURTEST open at the start: %d\n", open0);
    /* by mode and region */
    int cnt[BR_NREG][EM_COUNT]; memset(cnt, 0, sizeof cnt);
    for (int i = 0; i < n; i++) if (br_ev_available(i)) cnt[br_ev(i)->loc / BR_LOC_PER_REG][br_ev(i)->mode]++;
    for (int g = 0; g < BR_NREG; g++) {
        printf("TOURTEST region %d %-15s", g, br_region_title(g));
        int tot = 0;
        for (int m = 0; m < EM_COUNT; m++) { printf(" %s %d", br_mode_name(m), cnt[g][m]); tot += cnt[g][m]; }
        printf("  total %d\n", tot);
    }
    /* sanity of each event */
    int bad = 0;
    for (int i = 0; i < n; i++) {
        const BR_EventDef *e = br_ev(i);
        if (!br_ev_available(i)) continue;
        for (int l = 0; l < (e->mode == EM_SERIES ? 3 : 1); l++) {
            int lay = br_ev_layout(e, l);
            if (lay >= BR_LINK_FIRST && !br_flow_mode_allowed(e->mode, 1)) { printf("TOURTEST BAD mode on a link: %s\n", e->name); bad++; }
        }
        if (e->mode == EM_RAMPAGE && e->rivals != 7) { printf("TOURTEST BAD rampage rivals: %s\n", e->name); bad++; }
    }
    printf("TOURTEST bad %d\n", bad);
    force_all = 0;
    br_save_preset("fresh");
    fflush(stdout);
}

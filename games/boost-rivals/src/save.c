/* save.c - T7 / tour expansion: persistence through pg_save / pg_load only.  One fixed-size record named "progress": magic, version, size and an
 * FNV-1a checksum.  A missing, truncated, corrupt or foreign-version file means a fresh start (never a crash).  Written only on events: after the
 * results screen and when a setting changes.  Nothing about the player is stored beyond medals, best times, counters, the chosen car and the settings;
 * in headless runs the SDK reads and writes nothing unless $PG_SAVE_DIR is set.
 *
 * Version 2 ("BRS2"): 128 event slots (medal, best time), a best time per road (layout, route, direction), seen-masks for events, locations and regions.
 * Version 1 ("BRS1", 316 bytes) belonged to the six-track tour, whose event numbers mean nothing in the new table: when a valid version 1 file is found
 * the career counters, best drift and oncoming, the settings, the chosen car and its paint are kept, medals and times start again (status 3).  The old
 * separate "routes" file is not read any more. */
#include "flow.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static BR_SaveData sd;
static int status, writes;

_Static_assert(offsetof(BR_SaveData, checksum) % 4 == 0 && sizeof(BR_SaveData) == offsetof(BR_SaveData, checksum) + 4, "save record has no hidden padding");

/* the version 1 record, exactly as the old build wrote it */
#define V1_MAGIC 0x31535242u
typedef struct {
    uint32_t magic;
    uint16_t version, size;
    uint8_t  medal[40];
    uint32_t hot_ms[40];
    uint32_t best_lap_ms[6];
    uint32_t career_points, career_wrecks;
    uint32_t best_drift_m, best_oncoming_m;
    uint32_t cars_seen, ms_seen;
    uint32_t events_seen[2];
    uint32_t classes_seen;
    uint8_t  sel_car, sel_paint[8];
    uint8_t  music, rumble, tips_seen, boost_hint_seen;
    uint8_t  last_region, last_event;
    uint8_t  pad[26];
    uint32_t checksum;
} BR_SaveV1;
_Static_assert(sizeof(BR_SaveV1) == 316, "version 1 record is 316 bytes");

static uint32_t fnv(const void *p, size_t n)
{
    const uint8_t *b = p; uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}
static uint32_t record_sum(const BR_SaveData *d) { return fnv(d, offsetof(BR_SaveData, checksum)); }

int br_save_check(const BR_SaveData *d)
{
    return d->magic == BR_SAVE_MAGIC && d->version == BR_SAVE_VERSION && d->size == sizeof(BR_SaveData) && d->checksum == record_sum(d);
}
int br_route_key(int layout, int route, int rev)
{
    if (layout < 0 || layout >= BR_NLAYOUT || route < 0 || route > 3) return -1;
    return (layout * 4 + route) * 2 + (rev ? 1 : 0);
}

static void mark_seen_all(void)
{
    BR_SaveData *s = &sd;
    for (int c = 0; c < BR_NCARS; c++) if (br_prog_car_open(c)) s->cars_seen |= 1u << c;
    for (int m = 0; m < br_milestone_count(); m++) {
        const BR_Milestone *ms = br_milestone(m);
        if ((ms->kind == 0 ? s->career_points : s->career_wrecks) >= (uint32_t)ms->at) s->ms_seen |= 1u << m;
    }
    for (int e = 0; e < br_ev_count(); e++) if (br_prog_event_open(e, NULL, 0)) s->events_seen[e >> 5] |= 1u << (e & 31);
    for (int c = 0; c < 3; c++) if (br_prog_class_open(c)) s->classes_seen |= 1u << c;
    for (int l = 0; l < BR_NLOC; l++) if (br_tour_loc_open(l, NULL, 0)) s->locs_seen |= 1u << l;
    for (int g = 0; g < BR_NREG; g++) if (br_tour_region_open(g, NULL, 0)) s->regions_seen |= 1u << g;
}

static void fresh(void)
{
    memset(&sd, 0, sizeof sd);
    sd.magic = BR_SAVE_MAGIC; sd.version = BR_SAVE_VERSION; sd.size = sizeof(BR_SaveData);
    sd.music = 1; sd.rumble = 1; sd.sel_car = 0;
    sd.cars_seen = 1u;                                   /* the starting car is not an unlock */
    sd.classes_seen = 1u;
    mark_seen_all();                                     /* what is open at the start is not an unlock either */
}

BR_SaveData *br_sd(void) { return &sd; }
int br_save_status(void) { return status; }
int br_save_writes(void) { return writes; }

/* sanity after a load: the checksum protects against bit rot, this protects against a record that was made by a buggy build */
static void sanitise(void)
{
    for (int i = 0; i < BR_NEV; i++) if (sd.medal[i] > 3) sd.medal[i] = 0;
    if (sd.sel_car >= BR_NCARS) sd.sel_car = 0;
    for (int i = 0; i < BR_NCARS; i++) if (sd.sel_paint[i] > 3) sd.sel_paint[i] = 0;
    sd.music = sd.music ? 1 : 0; sd.rumble = sd.rumble ? 1 : 0;
    if (sd.career_points > 99999999u) sd.career_points = 99999999u;
    if (sd.career_wrecks > 999999u) sd.career_wrecks = 999999u;
    for (int i = 0; i < BR_NROUTEKEY; i++) if (sd.route_ms[i] > 3600000u) sd.route_ms[i] = 0;
    for (int i = 0; i < BR_NEV; i++) if (sd.hot_ms[i] > 3600000u) sd.hot_ms[i] = 0;
}

void br_save_commit(const char *why)
{
    sd.magic = BR_SAVE_MAGIC; sd.version = BR_SAVE_VERSION; sd.size = sizeof(BR_SaveData);
    sd.checksum = record_sum(&sd);
    int ok = pg_save("progress", &sd, sizeof sd);
    if (ok) writes++;
    int medals = 0;
    for (int i = 0; i < BR_NEV; i++) if (sd.medal[i]) medals++;
    pg_log("SAVE %s (%s): career %u points %u wrecks, medals %d", ok ? "written" : "not written (no save dir)", why ? why : "?", (unsigned)sd.career_points, (unsigned)sd.career_wrecks, medals);
}

/* dev presets.  fresh: a new career.  mid: most of Sunward Coast.  iron: all of Sunward and half of Iron Basin.  all: everything, gold with a silver now and then. */
void br_save_preset(const char *name)
{
    if (!name) return;
    uint8_t m = sd.music, r = sd.rumble;
    fresh();
    sd.music = m; sd.rumble = r;
    if (!strcmp(name, "fresh")) return;
    int mode = !strcmp(name, "all") ? 3 : !strcmp(name, "iron") ? 2 : 1;
    int given = 0;
    for (int i = 0; i < br_ev_count(); i++) {
        if (!br_ev_available(i)) continue;
        int reg = br_ev(i)->loc / BR_LOC_PER_REG;
        int give = mode == 3 ? 1 : mode == 2 ? (reg == 0 || (reg == 1 && given < 36)) : (reg == 0 && given < 24);
        if (!give) continue;
        const BR_EventDef *e = br_ev(i);
        sd.medal[i] = (uint8_t)(e->mode == EM_DUEL || e->mode == EM_SERIES || e->mode == EM_HOTLAP || i % 3 == 0 ? 3 : (mode == 3 && i % 4 == 3) ? 2 : 1 + i % 3);
        given++;
    }
    sd.career_points = mode == 3 ? 61000u : 12400u;
    sd.career_wrecks = mode == 3 ? 64u : 17u;
    mark_seen_all();
}

int br_save_migrate_v1(const void *old, size_t n)
{
    BR_SaveV1 o;
    if (n != sizeof o) return 0;
    memcpy(&o, old, sizeof o);
    if (o.magic != V1_MAGIC || o.version != 1 || o.size != sizeof o || o.checksum != fnv(&o, offsetof(BR_SaveV1, checksum))) return 0;
    fresh();
    sd.career_points = o.career_points; sd.career_wrecks = o.career_wrecks;
    sd.best_drift_m = o.best_drift_m; sd.best_oncoming_m = o.best_oncoming_m;
    sd.music = o.music ? 1 : 0; sd.rumble = o.rumble ? 1 : 0;
    sd.tips_seen = o.tips_seen; sd.boost_hint_seen = o.boost_hint_seen;
    for (int i = 0; i < BR_NCARS; i++) sd.sel_paint[i] = o.sel_paint[i] <= 3 ? o.sel_paint[i] : 0;
    sd.sel_car = o.sel_car < BR_NCARS ? o.sel_car : 0;
    sanitise();
    if (!br_prog_car_open(sd.sel_car)) sd.sel_car = 0;
    mark_seen_all();                                     /* counters carried over may already have opened cars and paints: not announced again */
    return 1;
}

int br_save_init(void)
{
    fresh(); status = 0; writes = 0;
    static BR_SaveData tmp;                              /* 1.8 KB: static, not on the stack */
    memset(&tmp, 0, sizeof tmp);
    if (pg_load("progress", &tmp, sizeof tmp)) {
        if (br_save_check(&tmp)) { sd = tmp; sanitise(); status = 1; pg_log("SAVE loaded: career %u points %u wrecks", (unsigned)sd.career_points, (unsigned)sd.career_wrecks); }
        else { status = 2; pg_log("SAVE file is corrupt (magic/version/checksum): starting fresh"); }
    } else {
        BR_SaveV1 old;
        memset(&old, 0, sizeof old);
        if (pg_load("progress", &old, sizeof old) && br_save_migrate_v1(&old, sizeof old)) {
            status = 3;
            pg_log("SAVE old six-track record migrated: kept career %u points %u wrecks and the settings; medals start again", (unsigned)sd.career_points, (unsigned)sd.career_wrecks);
        } else {
            /* nothing, or a truncated file (pg_load wants exactly the record size): the SDK cannot tell us which, both mean fresh */
            status = 0;
            pg_log("SAVE no usable save file (missing, truncated or unreadable): starting fresh");
        }
    }
    if (getenv("BR_SAVE_PRESET")) { br_save_preset(getenv("BR_SAVE_PRESET")); pg_log("SAVE preset: %s", getenv("BR_SAVE_PRESET")); }
    return 0;
}
void br_save_update(void) {}
void br_save_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_save_shutdown(void) {}

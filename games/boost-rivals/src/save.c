/* save.c - T7: persistence through pg_save / pg_load only.  One fixed-size record named "progress": magic, version, size and an FNV-1a
 * checksum.  A missing, truncated, corrupt or foreign-version file means a fresh start (never a crash).  Written only on events:
 * after the results screen and when a setting changes.  Nothing about the player is stored beyond medals, counters, the chosen car and
 * the settings; in headless runs the SDK reads and writes nothing unless $PG_SAVE_DIR is set. */
#include "flow.h"

#include <stdlib.h>
#include <string.h>

static BR_SaveData sd;
static int status, writes;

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

static void fresh(void)
{
    memset(&sd, 0, sizeof sd);
    sd.magic = BR_SAVE_MAGIC; sd.version = BR_SAVE_VERSION; sd.size = sizeof(BR_SaveData);
    sd.music = 1; sd.rumble = 1; sd.sel_car = 0;
    sd.cars_seen = 1u;                                   /* the starting car is not an unlock */
    sd.classes_seen = 1u;
    for (int e = 0; e < br_ev_count(); e++) if (br_ev(e)->gate < 0) sd.events_seen[e >> 5] |= 1u << (e & 31);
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

void br_save_preset(const char *name)
{
    if (!name) return;
    if (!strcmp(name, "fresh")) { uint8_t m = sd.music, r = sd.rumble; fresh(); sd.music = m; sd.rumble = r; return; }
    int upto = !strcmp(name, "all") ? br_ev_count() : !strcmp(name, "mid") ? 11 : 0;
    fresh();
    for (int i = 0; i < upto && i < BR_NEV; i++) { sd.medal[i] = (uint8_t)(1 + (i % 3)); if (br_ev(i)->mode == EM_DUEL || br_ev(i)->mode == EM_SERIES || i == 0) sd.medal[i] = 3; }
    if (!strcmp(name, "all")) for (int i = 0; i < br_ev_count(); i++) sd.medal[i] = (uint8_t)(i % 4 == 3 ? 2 : 3);
    sd.career_points = !strcmp(name, "all") ? 61000u : 12400u;
    sd.career_wrecks = !strcmp(name, "all") ? 64u : 17u;
    for (int i = 0; i < br_ev_count(); i++) if (sd.medal[i]) sd.hot_ms[i] = 0;
    /* what has been seen: everything that is open right now (so a preset does not start with a parade) */
    for (int c = 0; c < BR_NCARS; c++) if (br_prog_car_open(c)) sd.cars_seen |= 1u << c;
    for (int m = 0; m < br_milestone_count(); m++) {
        const BR_Milestone *ms = br_milestone(m);
        if ((ms->kind == 0 ? sd.career_points : sd.career_wrecks) >= (uint32_t)ms->at) sd.ms_seen |= 1u << m;
    }
    for (int e = 0; e < br_ev_count(); e++) if (br_prog_event_open(e, NULL, 0)) sd.events_seen[e >> 5] |= 1u << (e & 31);
    for (int c = 0; c < 3; c++) if (br_prog_class_open(c)) sd.classes_seen |= 1u << c;
}

int br_save_init(void)
{
    fresh(); status = 0; writes = 0;
    BR_SaveData tmp;
    memset(&tmp, 0, sizeof tmp);
    if (pg_load("progress", &tmp, sizeof tmp)) {
        if (br_save_check(&tmp)) { sd = tmp; sanitise(); status = 1; pg_log("SAVE loaded: career %u points %u wrecks", (unsigned)sd.career_points, (unsigned)sd.career_wrecks); }
        else { status = 2; pg_log("SAVE file is corrupt (magic/version/checksum): starting fresh"); }
    } else {
        /* nothing, or a truncated file (pg_load wants exactly the record size): the SDK cannot tell us which, both mean fresh */
        status = 0;
        pg_log("SAVE no usable save file (missing, truncated or unreadable): starting fresh");
    }
    if (getenv("BR_SAVE_PRESET")) { br_save_preset(getenv("BR_SAVE_PRESET")); pg_log("SAVE preset: %s", getenv("BR_SAVE_PRESET")); }
    return 0;
}
void br_save_update(void) {}
void br_save_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_save_shutdown(void) {}

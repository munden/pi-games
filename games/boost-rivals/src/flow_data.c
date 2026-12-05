/* flow_data.c - T7: the tour.  36 events over three regions and three classes, the eight cars and what unlocks them, the career milestones,
 * the medal targets, and the progress rules (all derived from the save record).
 *
 * Structure follows the reference (docs/plans/boost-rivals-reference.md sections 2, 8, 12): a first Race in the compact class, then a Rampage, a Duel
 * that pays the rival's car, a special Hot Lap in a loaned far faster car, a three-race Series (points 6/4/3/2/1/0) whose gold opens the next class,
 * Eliminations, and so on.  Names, wording and layout are our own. */
#include "flow.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------------------------- places */
static const char *TRACK_TITLE[BR_NTRACKS] = { "CAPE EMBER", "SALT PIER", "NEON QUARTER", "CHROME DOCKS", "EAGLE PASS", "CINDER DAM" };
const char *br_track_title(int t) { return t >= 0 && t < BR_NTRACKS ? TRACK_TITLE[t] : "?"; }
const char *br_region_title(int g) { static const char *n[3] = { "COAST", "CITY", "MOUNTAINS" }; return g >= 0 && g < 3 ? n[g] : "?"; }
const char *br_class_title(int c) { static const char *n[3] = { "COMPACT", "SPORT", "SUPER" }; return c >= 0 && c < 3 ? n[c] : "?"; }
const char *br_mode_name(int m)
{
    static const char *n[EM_COUNT] = { "RACE", "RAMPAGE", "DUEL", "HOT LAP", "ELIMINATION", "SERIES" };
    return m >= 0 && m < EM_COUNT ? n[m] : "?";
}

/* ---------------------------------------------------------------------------------------------- events */
#define NO -1
#define RACE(n, t, c, l, g, gm)       { n, EM_RACE, t, c, l, 5, g, gm, 0, { 0, 0, 0 }, { 0, 0, 0 }, -1, -1, -1 }
#define RAMP(n, t, c, g, gm)          { n, EM_RAMPAGE, t, c, 12, 5, g, gm, 0, { 0, 0, 0 }, { 0, 0, 0 }, -1, -1, -1 }
#define DUEL(n, t, c, g, gm, car)     { n, EM_DUEL, t, c, 1, 1, g, gm, 0, { 0, 0, 0 }, { 0, 0, 0 }, -1, car, -1 }
#define HOT(n, t, g, gm, loan)        { n, EM_HOTLAP, t, 2, 1, 0, g, gm, 0, { 0, 0, 0 }, { 0, 0, 0 }, loan, -1, -1 }
#define ELIM(n, t, c, g, gm)          { n, EM_ELIM, t, c, 3, 5, g, gm, 0, { 0, 0, 0 }, { 0, 0, 0 }, -1, -1, -1 }
#define SER(n, t, c, g, gm, a, b, d, la, lb, ld, cls)  { n, EM_SERIES, t, c, 0, 5, g, gm, 3, { a, b, d }, { la, lb, ld }, -1, -1, cls }

static const BR_EventDef EV[] = {
    /*  0 */ RACE("OPENING RUN",      0, 0, 2, NO, 0),
    /*  1 */ RAMP("WRECK WARM-UP",    0, 0, 0, 1),
    /*  2 */ DUEL("HEAD TO HEAD",     0, 0, 0, 1, 1),
    /*  3 */ SER("CAPE CUP",          0, 0, 1, 1, 0, 1, 0, 2, 1, 2, 1),
    /*  4 */ ELIM("KNOCKOUT",         0, 0, 2, 1),
    /*  5 */ HOT("ROCKET LOAN",       0, 2, 3, BR_CAR_HALCYON),
    /*  6 */ RACE("PIER DASH",        1, 0, 2, 1, 1),
    /*  7 */ RAMP("SALT RAMPAGE",     1, 0, 6, 1),
    /*  8 */ RACE("LONG PIER",        1, 0, 3, 7, 1),
    /*  9 */ ELIM("PIER KNOCKOUT",    1, 0, 3, 1),
    /* 10 */ RACE("SPORT DEBUT",      1, 1, 2, 3, 3),
    /* 11 */ HOT("ROCKET LOAN II",    1, 4, 1, BR_CAR_HALCYON),
    /* 12 */ RACE("NEON OPENER",      2, 0, 2, 3, 1),
    /* 13 */ RAMP("NIGHT RAMPAGE",    2, 0, 12, 1),
    /* 14 */ RACE("NEON SPORT",       2, 1, 2, 3, 3),
    /* 15 */ RAMP("NEON WRECKFEST",   2, 1, 14, 1),
    /* 16 */ ELIM("NEON KNOCKOUT",    2, 1, 15, 1),
    /* 17 */ DUEL("DOCK DUEL",        3, 1, 14, 1, 4),
    /* 18 */ SER("DOCK CUP",          2, 1, 16, 1, 2, 3, 2, 2, 1, 2, 2),
    /* 19 */ RACE("CHROME RUN",       3, 1, 2, 17, 1),
    /* 20 */ RAMP("CHROME RAMPAGE",   3, 1, 19, 1),
    /* 21 */ HOT("ROCKET LOAN III",   3, 17, 3, BR_CAR_HALCYON),
    /* 22 */ RACE("RIDGE RUN",        4, 1, 2, 18, 1),
    /* 23 */ RACE("SUPER DEBUT",      4, 2, 2, 18, 3),
    /* 24 */ RAMP("RIDGE RAMPAGE",    4, 2, 23, 1),
    /* 25 */ ELIM("RIDGE KNOCKOUT",   4, 2, 24, 1),
    /* 26 */ DUEL("SUMMIT DUEL",      4, 2, 23, 1, 7),
    /* 27 */ HOT("ROCKET LOAN IV",    4, 26, 3, BR_CAR_NIMBUS),
    /* 28 */ RACE("DAM DASH",         5, 2, 2, 23, 1),
    /* 29 */ RAMP("DAM RAMPAGE",      5, 2, 28, 1),
    /* 30 */ SER("PASS CUP",          4, 2, 28, 1, 4, 5, 4, 2, 1, 2, -1),
    /* 31 */ ELIM("DAM KNOCKOUT",     5, 2, 30, 1),
    /* 32 */ RACE("DAM MARATHON",     5, 2, 3, 29, 1),
    /* 33 */ RAMP("CHAMPION RAMPAGE", 5, 2, 31, 1),
    /* 34 */ DUEL("FINAL DUEL",       5, 2, 30, 3, -1),
    /* 35 */ SER("GRAND CUP",         5, 2, 34, 1, 5, 4, 5, 2, 2, 2, -1),
};
#define NEV_USED ((int)(sizeof EV / sizeof EV[0]))
int br_ev_count(void) { return NEV_USED; }
const BR_EventDef *br_ev(int i) { return &EV[i < 0 ? 0 : i >= NEV_USED ? NEV_USED - 1 : i]; }

/* ---------------------------------------------------------------------------------------------- cars */
static const BR_CarDef CARS[BR_NCARS] = {
    { "ROOK",    BR_CAR_ROOK,    0, "YOUR STARTING CAR" },
    { "PICO",    BR_CAR_PICO,    0, "WIN HEAD TO HEAD" },
    { "WASP",    BR_CAR_WASP,    0, "15 CAREER WRECKS" },
    { "VESPER",  BR_CAR_VESPER,  1, "GOLD IN CAPE CUP" },
    { "ARGO",    BR_CAR_ARGO,    1, "WIN DOCK DUEL" },
    { "TALON",   BR_CAR_TALON,   1, "25,000 CAREER POINTS" },
    { "HALCYON", BR_CAR_HALCYON, 2, "GOLD IN DOCK CUP" },
    { "NIMBUS",  BR_CAR_NIMBUS,  2, "WIN SUMMIT DUEL" },
};
const BR_CarDef *br_cardef(int i) { return &CARS[i < 0 ? 0 : i >= BR_NCARS ? BR_NCARS - 1 : i]; }
int br_car_of_model(int model) { for (int i = 0; i < BR_NCARS; i++) if (CARS[i].model == model) return i; return 0; }

static const BR_Milestone MS[] = {
    { 0, 10000, "PAINT 2" }, { 1, 15, "WASP" }, { 0, 25000, "TALON" }, { 1, 30, "PAINT 3" }, { 0, 50000, "PAINT 4" },
    { 1, 60, "WRECKER RANK" }, { 0, 100000, "LEGEND RANK" }, { 1, 100, "DEMOLISHER RANK" },
};
int br_milestone_count(void) { return (int)(sizeof MS / sizeof MS[0]); }
const BR_Milestone *br_milestone(int i) { return &MS[i < 0 ? 0 : i >= br_milestone_count() ? br_milestone_count() - 1 : i]; }

/* ---------------------------------------------------------------------------------------------- progress rules */
int br_prog_class_open(int cls)
{
    const BR_SaveData *s = br_sd();
    if (cls <= 0) return 1;
    if (cls == 1) return s->medal[3] >= 3;
    return s->medal[18] >= 3;
}

int br_prog_event_open(int ev, char *why, int n)
{
    const BR_SaveData *s = br_sd();
    const BR_EventDef *e = br_ev(ev);
    if (why && n > 0) why[0] = 0;
    if (e->gate < 0) return 1;
    if (s->medal[e->gate] >= e->gate_medal) return 1;
    if (why && n > 0) {
        const BR_EventDef *g = br_ev(e->gate);
        const char *what = e->gate_medal >= 3 ? (g->mode == EM_DUEL ? "WIN" : "GOLD IN") : "ANY MEDAL IN";
        snprintf(why, (size_t)n, "%s %s", what, g->name);
    }
    return 0;
}

int br_prog_car_open(int car)
{
    const BR_SaveData *s = br_sd();
    switch (car) {
    case 0: return 1;
    case 1: return s->medal[2] >= 3;
    case 2: return s->career_wrecks >= 15;
    case 3: return s->medal[3] >= 3;
    case 4: return s->medal[17] >= 3;
    case 5: return s->career_points >= 25000;
    case 6: return s->medal[18] >= 3;
    case 7: return s->medal[26] >= 3;
    }
    return 0;
}
int br_prog_paint_open(int p)
{
    const BR_SaveData *s = br_sd();
    switch (p) { case 0: return 1; case 1: return s->career_points >= 10000; case 2: return s->career_wrecks >= 30; case 3: return s->career_points >= 50000; }
    return 0;
}
int br_prog_region_open(int g)
{
    /* a region opens with the first event of one of its places */
    for (int i = 0; i < NEV_USED; i++) if ((EV[i].track / 2) == g && br_prog_event_open(i, NULL, 0)) return 1;
    return 0;
}
int br_prog_region_medals(int g, int *have, int *total)
{
    int h = 0, t = 0;
    for (int i = 0; i < NEV_USED; i++)
        if ((EV[i].track / 2) == g) { t++; if (br_sd()->medal[i]) h++; }
    if (have) *have = h;
    if (total) *total = t;
    return h;
}
int br_prog_rank(void)
{
    int r = 0;
    for (int i = 0; i < br_milestone_count(); i++) {
        const BR_Milestone *m = &MS[i];
        if ((m->kind == 0 ? br_sd()->career_points : br_sd()->career_wrecks) >= (uint32_t)m->at) r++;
    }
    return r;
}
const char *br_prog_rank_name(int rank)
{
    static const char *n[] = { "ROOKIE", "DRIVER", "CONTENDER", "RIVAL", "ACE", "WRECKER", "HOTSHOT", "LEGEND", "CHAMPION" };
    return n[rank < 0 ? 0 : rank > 8 ? 8 : rank];
}
int br_prog_next_milestone(int kind)
{
    uint32_t v = kind == 0 ? br_sd()->career_points : br_sd()->career_wrecks;
    int best = -1;
    for (int i = 0; i < br_milestone_count(); i++)
        if (MS[i].kind == kind && v < (uint32_t)MS[i].at && (best < 0 || MS[i].at < MS[best].at)) best = i;
    return best;
}

/* ---------------------------------------------------------------------------------------------- medal targets */
/* Rampage (reference 2.3): first class 1 / 3 / 5 wrecks, second class 3 / 7 / 10; our third class 5 / 10 / 15. */
int br_target_rampage(int cls, int medal)
{
    static const int t[3][3] = { { 1, 3, 5 }, { 3, 7, 10 }, { 5, 10, 15 } };
    return t[cls < 0 ? 0 : cls > 2 ? 2 : cls][medal < 1 ? 0 : medal > 3 ? 2 : medal - 1];
}

/* Hot lap times.  GOLD = the reference lap of that track for the loaned car with unlimited boost, SILVER = gold x 1.10, BRONZE = gold x 1.22
 * (reference: 1:13 / 1:20 / 1:28 is 1 : 1.096 : 1.205 and 1:35 / 1:45 / 2:00 is 1 : 1.105 : 1.263).  The gold times are calibrated on the dev
 * autopilot (BR_AUTO=1, loaned car, unlimited boost after 4 s, measured on this machine, see README): its lap x 0.97 with its crash time taken
 * out (about 4 s per crash).  A clean human lap can beat gold, the autopilot lands on silver.  Measured laps: coast-a 83.89 s (0 crashes),
 * coast-b 83.55 s (0), city-b 127.13 s (2 crashes), mountain-a 94.06 s (1 crash).  Columns: Halcyon, Nimbus. */
static const float HOT_REF[BR_NTRACKS][2] = {
    { 81.4f, 81.4f }, { 81.0f, 81.0f }, { 100.0f, 100.0f }, { 115.5f, 115.5f }, { 88.0f, 87.3f }, { 100.0f, 100.0f },
};
float br_target_hotlap(int ev, int medal)
{
    const BR_EventDef *e = br_ev(ev);
    float g = HOT_REF[e->track < 0 ? 0 : e->track % BR_NTRACKS][e->loan_model == BR_CAR_NIMBUS ? 1 : 0];
    float f = medal >= 3 ? 1.0f : medal == 2 ? 1.10f : 1.22f;
    return g * f;
}

int br_series_points(int place)
{
    static const int p[6] = { 6, 4, 3, 2, 1, 0 };
    return place >= 1 && place <= 6 ? p[place - 1] : 0;
}

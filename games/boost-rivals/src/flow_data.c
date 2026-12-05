/* flow_data.c - T7 / tour expansion: the tour.  120 events over the fifteen locations of the world (three regions of five), the ten link routes
 * between them, nine series, the eight cars and what unlocks them, the career milestones, the medal targets, and the progress rules (all derived
 * from the save record, so nothing can get out of step).
 *
 * Structure follows the reference (docs/plans/boost-rivals-reference.md sections 2, 8, 12): each location has an opener race, a longer race, a
 * Rampage, a Duel that pays a rival's car, an Elimination where a short loop exists, a Hot Lap in a loaned car, and link routes to its neighbours;
 * three-race Series chain locations through the link routes; a series gold opens the next car class; an invitation (a special hot lap) shows
 * a region before it opens; the last event is a grand series across all three regions.  Names, wording and layout are our own.
 *
 * Roads: every event names a layout (10..24 a location, 25..34 a link route), a route of it (0 = the full lap) and a direction.  An event whose
 * location is not built yet, or whose route the location does not have, is simply not available (hidden by the menus, never started). */
#include "flow.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------------------------- names */
const char *br_region_title(int g) { static const char *n[BR_NREG] = { "SUNWARD COAST", "IRON BASIN", "FROST AND WILD" }; return g >= 0 && g < BR_NREG ? n[g] : "?"; }
const char *br_class_title(int c) { static const char *n[3] = { "COMPACT", "SPORT", "SUPER" }; return c >= 0 && c < 3 ? n[c] : "?"; }
const char *br_mode_name(int m)
{
    static const char *n[EM_COUNT] = { "RACE", "RAMPAGE", "DUEL", "HOT LAP", "ELIMINATION", "SERIES" };
    return m >= 0 && m < EM_COUNT ? n[m] : "?";
}
const char *br_loc_title(int loc)
{
    static const char *n[BR_NLOC] = { "GULL HEAD", "TERRACOTTA HILLS", "MARINA MILE", "QUARRY RUN", "OLD CANAL TOWN",
                                      "SKYLINE LOOP", "STACK INTERCHANGE", "REFINERY MILE", "AIRFIELD RUN", "SILO PLAINS",
                                      "GLACIER PASS", "FJORD SHELF", "REDROCK CANYON", "RAINFOREST SPUR", "CINDER RIM" };
    return loc >= 0 && loc < BR_NLOC ? n[loc] : "?";
}

/* ---------------------------------------------------------------------------------------------- events */
enum { GH, TH, MM, QR, OC, SL, SI, RM, AR, SP, GP, FS, RC, RS, CR };              /* locations */
#define LAY(l) (10 + (l))
#define LK(k) (25 + (k))                                                           /* link k: 0 GH>TH, 1 TH>MM, 2 MM>QR, 3 QR>OC, 4 SL>SI, 5 SI>RM, 6 RM>AR, 7 AR>SP, 8 GP>FS, 9 RC>RS */
#define NO (-1)

#define GN       .gate = { CO_NONE, 0, 0 }, .gate_key = NULL
#define GA(k)    .gate = { CO_EVENT, -1, 1 }, .gate_key = k
#define GG(k)    .gate = { CO_EVENT, -1, 3 }, .gate_key = k
#define GM(n)    .gate = { CO_MEDALS, n, 0 }, .gate_key = NULL
#define GAI(k)   .gate = { CO_EVENT, -1, 1 }, .gate_key = k, .flags = EF_INVITE
#define GGI(k)   .gate = { CO_EVENT, -1, 3 }, .gate_key = k, .flags = EF_INVITE

#define RACE(key_, nm, l, ly, rt, rv, c, lp, g)   { .key = key_, .name = nm, .mode = EM_RACE, .loc = l, .layout = ly, .route = rt, .rev = rv, .cls = c, .laps = lp, .rivals = 5, g, .loan_model = NO, .reward_car = NO, .reward_class = NO }
#define RAMP(key_, nm, l, ly, rt, rv, c, g)       { .key = key_, .name = nm, .mode = EM_RAMPAGE, .loc = l, .layout = ly, .route = rt, .rev = rv, .cls = c, .laps = 12, .rivals = 7, g, .loan_model = NO, .reward_car = NO, .reward_class = NO }
#define DUEL(key_, nm, l, ly, rt, rv, c, lp, g, car) { .key = key_, .name = nm, .mode = EM_DUEL, .loc = l, .layout = ly, .route = rt, .rev = rv, .cls = c, .laps = lp, .rivals = 1, g, .loan_model = NO, .reward_car = car, .reward_class = NO }
#define HOT(key_, nm, l, ly, rt, rv, g, loan)     { .key = key_, .name = nm, .mode = EM_HOTLAP, .loc = l, .layout = ly, .route = rt, .rev = rv, .cls = 2, .laps = 1, .rivals = 0, g, .loan_model = loan, .reward_car = NO, .reward_class = NO }
#define ELIM(key_, nm, l, ly, rt, rv, c, g)       { .key = key_, .name = nm, .mode = EM_ELIM, .loc = l, .layout = ly, .route = rt, .rev = rv, .cls = c, .laps = 3, .rivals = 5, g, .loan_model = NO, .reward_car = NO, .reward_class = NO }
/* a series: three legs (layout, route, reverse, laps) */
#define SER(key_, nm, l, c, g, ly0, rt0, rv0, lp0, ly1, rt1, rv1, lp1, ly2, rt2, rv2, lp2, rcls) \
    { .key = key_, .name = nm, .mode = EM_SERIES, .loc = l, .layout = ly0, .route = rt0, .rev = rv0, .cls = c, .laps = 0, .rivals = 5, g, .legs = 3, \
      .leg_layout = { ly0, ly1, ly2 }, .leg_route = { rt0, rt1, rt2 }, .leg_rev = { rv0, rv1, rv2 }, .leg_laps = { lp0, lp1, lp2 }, .loan_model = NO, .reward_car = NO, .reward_class = rcls }

static BR_EventDef EV[] = {
    /* ================================================================ SUNWARD COAST: warm and open, compact cars, sport from the Coast Cup */
    /* ---- Gull Head: village short (route 1), headland loop (route 2) */
    RACE("gh1", "HARBOUR OPENER",      GH, LAY(GH), 2, 0, 0, 3, GN),
    RACE("gh2", "VILLAGE SPRINT",      GH, LAY(GH), 1, 0, 0, 2, GA("gh1")),
    RAMP("gh3", "SURF WRECKERS",       GH, LAY(GH), 1, 0, 0, GA("gh1")),
    DUEL("gh4", "KEEPER DUEL",         GH, LAY(GH), 1, 1, 0, 1, GA("gh2"), 1),
    ELIM("gh5", "HEADLAND KNOCKOUT",   GH, LAY(GH), 2, 1, 0, GG("gh4")),
    RACE("gh6", "FULL COAST RUN",      GH, LAY(GH), 0, 0, 0, 1, GA("gh3")),
    HOT ("gh7", "ROCKET LOAN",         GH, LAY(GH), 0, 0, GG("gh4"), BR_CAR_HALCYON),
    RACE("lk0", "TERRACOTTA ROAD",     GH, LK(0), 0, 0, 0, 1, GA("gh2")),
    /* ---- Terracotta Hills: hill loop (1), valley loop (2) */
    RACE("th1", "CYPRESS OPENER",      TH, LAY(TH), 1, 0, 0, 2, GN),
    RACE("th2", "VALLEY RUN",          TH, LAY(TH), 2, 0, 0, 2, GA("th1")),
    RAMP("th3", "VINEYARD WRECKERS",   TH, LAY(TH), 2, 0, 0, GA("th1")),
    DUEL("th4", "ARCH DUEL",           TH, LAY(TH), 1, 1, 0, 2, GA("th2"), NO),
    ELIM("th5", "HILLTOP KNOCKOUT",    TH, LAY(TH), 1, 0, 0, GA("th3")),
    RACE("th6", "TERRACOTTA GRAND",    TH, LAY(TH), 0, 0, 0, 1, GA("th2")),
    HOT ("th7", "ROCKET LOAN II",      TH, LAY(TH), 2, 0, GG("th4"), BR_CAR_HALCYON),
    RACE("lk1", "MARINA ROAD",         TH, LK(1), 0, 0, 0, 1, GA("th6")),
    RACE("lk0r", "GULL ROAD",          TH, LK(0), 0, 1, 0, 1, GA("th1")),
    /* ---- Marina Mile: cliff loop (1) */
    RACE("mm1", "PROMENADE OPENER",    MM, LAY(MM), 1, 0, 0, 3, GN),
    RACE("mm2", "MARINA GRAND",        MM, LAY(MM), 0, 0, 0, 1, GA("mm1")),
    RAMP("mm3", "BOULEVARD WRECKERS",  MM, LAY(MM), 0, 0, 0, GA("mm1")),
    DUEL("mm4", "TRAM DUEL",           MM, LAY(MM), 0, 1, 0, 1, GA("mm2"), NO),
    ELIM("mm5", "CLIFF KNOCKOUT",      MM, LAY(MM), 1, 1, 0, GA("mm3")),
    RACE("mm6", "MARINA REVERSED",     MM, LAY(MM), 0, 1, 0, 1, GA("mm2")),
    HOT ("mm7", "ROCKET LOAN III",     MM, LAY(MM), 1, 0, GG("mm4"), BR_CAR_HALCYON),
    RACE("lk2", "QUARRY TRACK",        MM, LK(2), 0, 0, 0, 1, GA("mm2")),
    RACE("lk1r", "HILLS CLIMB",        MM, LK(1), 0, 1, 0, 1, GA("mm1")),
    /* ---- Quarry Run: one road */
    RACE("qr1", "GATEHOUSE RUN",       QR, LAY(QR), 0, 0, 1, 2, GN),
    RACE("qr2", "PIT SPIRAL",          QR, LAY(QR), 0, 1, 1, 2, GA("qr1")),
    RAMP("qr3", "DUST WRECKERS",       QR, LAY(QR), 0, 0, 1, GA("qr1")),
    DUEL("qr4", "HAUL ROAD DUEL",      QR, LAY(QR), 0, 1, 1, 1, GA("qr2"), NO),
    HOT ("qr5", "ROCKET LOAN IV",      QR, LAY(QR), 0, 0, GG("qr4"), BR_CAR_HALCYON),
    RACE("lk3", "CANAL TRACK",         QR, LK(3), 0, 0, 1, 1, GA("qr2")),
    RACE("lk2r", "MARINA RETURN",      QR, LK(2), 0, 1, 1, 1, GA("qr1")),
    /* ---- Old Canal Town: one road */
    RACE("oc1", "GATE TUNNEL RUN",     OC, LAY(OC), 0, 0, 1, 1, GN),
    RACE("oc2", "CANAL REVERSED",      OC, LAY(OC), 0, 1, 1, 1, GA("oc1")),
    RAMP("oc3", "STONE WRECKERS",      OC, LAY(OC), 0, 0, 1, GA("oc1")),
    DUEL("oc4", "BRIDGE DUEL",         OC, LAY(OC), 0, 1, 1, 1, GA("oc2"), NO),
    ELIM("oc5", "WALL RING KNOCKOUT",  OC, LAY(OC), 0, 0, 1, GA("oc3")),
    HOT ("oc6", "ROCKET LOAN V",       OC, LAY(OC), 0, 0, GG("oc4"), BR_CAR_HALCYON),
    DUEL("lk3r", "QUARRY BACKROAD",    OC, LK(3), 0, 1, 1, 1, GA("oc1"), NO),
    /* ---- Sunward series: three roads, two locations */
    SER("coastcup", "COAST CUP",       TH, 0, GM(8),     LAY(GH), 2, 0, 2,  LK(0), 0, 0, 1,  LAY(TH), 1, 0, 2, 1),
    SER("sunwardcup", "SUNWARD CUP",   OC, 1, GG("coastcup"), LAY(QR), 0, 0, 1,  LK(3), 0, 0, 1,  LAY(OC), 0, 0, 1, NO),

    /* ================================================================ IRON BASIN: night, steel and rain, sport cars, super from the Iron Cup */
    /* ---- Skyline Loop: park cut (1) */
    RACE("sl1", "TOWER OPENER",        SL, LAY(SL), 1, 0, 1, 3, GN),
    RACE("sl2", "SKYLINE GRAND",       SL, LAY(SL), 0, 0, 1, 2, GA("sl1")),
    RAMP("sl3", "RAIN WRECKERS",       SL, LAY(SL), 1, 0, 1, GA("sl1")),
    DUEL("sl4", "PLAZA DUEL",          SL, LAY(SL), 1, 1, 1, 2, GA("sl2"), NO),
    ELIM("sl5", "PARK KNOCKOUT",       SL, LAY(SL), 1, 0, 1, GA("sl3")),
    HOT ("sl6", "NEON LOAN",           SL, LAY(SL), 0, 0, GG("sl4"), BR_CAR_HALCYON),
    HOT ("slinv", "NEON INVITATION",   SL, LAY(SL), 1, 0, GGI("th4"), BR_CAR_HALCYON),
    RACE("lk4", "ELEVATED ROAD",       SL, LK(4), 0, 0, 1, 1, GA("sl2")),
    /* ---- Stack Interchange: short cut (1) */
    RACE("si1", "RAMP OPENER",         SI, LAY(SI), 1, 0, 1, 2, GN),
    RACE("si2", "STACK GRAND",         SI, LAY(SI), 0, 0, 1, 2, GA("si1")),
    RAMP("si3", "INTERCHANGE WRECKERS", SI, LAY(SI), 1, 0, 1, GA("si1")),
    DUEL("si4", "FLYOVER DUEL",        SI, LAY(SI), 0, 1, 1, 1, GA("si2"), 4),
    ELIM("si5", "RAMP KNOCKOUT",       SI, LAY(SI), 1, 0, 1, GA("si3")),
    HOT ("si6", "STACK LOAN",          SI, LAY(SI), 1, 0, GG("si4"), BR_CAR_HALCYON),
    RACE("lk4r", "SKYLINE RETURN",     SI, LK(4), 0, 1, 1, 1, GA("si1")),
    RACE("lk5", "PIPELINE ROAD",       SI, LK(5), 0, 0, 1, 1, GA("si2")),
    /* ---- Refinery Mile: tank farm (1) */
    RACE("rm1", "TANK FARM OPENER",    RM, LAY(RM), 1, 0, 1, 3, GN),
    RACE("rm2", "REFINERY GRAND",      RM, LAY(RM), 0, 0, 1, 2, GA("rm1")),
    RAMP("rm3", "STEAM WRECKERS",      RM, LAY(RM), 1, 0, 1, GA("rm1")),
    DUEL("rm4", "COOLING TOWER DUEL",  RM, LAY(RM), 0, 1, 1, 1, GA("rm2"), NO),
    ELIM("rm5", "TANK KNOCKOUT",       RM, LAY(RM), 1, 1, 1, GA("rm3")),
    HOT ("rm6", "FLARE LOAN",          RM, LAY(RM), 0, 0, GG("rm4"), BR_CAR_HALCYON),
    RACE("lk5r", "STACK RETURN",       RM, LK(5), 0, 1, 1, 1, GA("rm1")),
    RACE("lk6", "AIRFIELD ROAD",       RM, LK(6), 0, 0, 1, 1, GA("rm2")),
    /* ---- Airfield Run: apron cut (1) */
    RACE("ar1", "APRON OPENER",        AR, LAY(AR), 1, 0, 2, 1, GN),
    RACE("ar2", "AIRFIELD GRAND",      AR, LAY(AR), 0, 0, 2, 1, GA("ar1")),
    RAMP("ar3", "HANGAR WRECKERS",     AR, LAY(AR), 1, 0, 2, GA("ar1")),
    DUEL("ar4", "RUNWAY DUEL",         AR, LAY(AR), 0, 1, 2, 1, GA("ar2"), NO),
    RACE("ar5", "AIRFIELD REVERSED",   AR, LAY(AR), 0, 1, 2, 1, GA("ar2")),
    HOT ("ar6", "TOWER LOAN",          AR, LAY(AR), 0, 0, GG("ar4"), BR_CAR_HALCYON),
    RACE("lk6r", "REFINERY BACKROAD",  AR, LK(6), 0, 1, 2, 1, GA("ar1")),
    RACE("lk7", "SILO ROAD",           AR, LK(7), 0, 0, 2, 1, GA("ar2")),
    /* ---- Silo Plains: dog-leg cut (1) */
    RACE("sp1", "DOG-LEG OPENER",      SP, LAY(SP), 1, 0, 2, 1, GN),
    RACE("sp2", "SILO GRAND",          SP, LAY(SP), 0, 0, 2, 1, GA("sp1")),
    RAMP("sp3", "STORM WRECKERS",      SP, LAY(SP), 1, 0, 2, GA("sp1")),
    DUEL("sp4", "ELEVATOR DUEL",       SP, LAY(SP), 0, 1, 2, 1, GA("sp2"), NO),
    HOT ("sp5", "TURBINE LOAN",        SP, LAY(SP), 0, 0, GG("sp4"), BR_CAR_HALCYON),
    RACE("lk7r", "PLAINS RETURN",      SP, LK(7), 0, 1, 2, 1, GA("sp1")),
    /* ---- Iron series */
    SER("skylinecup", "SKYLINE CUP",   SI, 1, GA("sl2"),        LAY(SL), 1, 0, 2,  LK(4), 0, 0, 1,  LAY(SI), 1, 0, 2, NO),
    SER("ironcup", "IRON CUP",         RM, 1, GA("skylinecup"), LAY(SI), 1, 0, 2,  LK(5), 0, 0, 1,  LAY(RM), 1, 0, 2, 2),
    SER("runwaycup", "RUNWAY CUP",     SP, 2, GG("ironcup"),    LAY(AR), 1, 0, 1,  LK(7), 0, 0, 1,  LAY(SP), 1, 0, 1, NO),
    SER("irongrand", "IRON GRAND SERIES", SP, 2, GG("runwaycup"), LAY(SL), 0, 0, 1,  LAY(RM), 0, 1, 1,  LAY(SP), 0, 0, 1, NO),

    /* ================================================================ FROST AND WILD: super cars on the long, hard roads */
    /* ---- Glacier Pass: short (1) */
    RACE("gp1", "GLACIER OPENER",      GP, LAY(GP), 1, 0, 2, 3, GN),
    RACE("gp2", "GLACIER GRAND",       GP, LAY(GP), 0, 0, 2, 1, GA("gp1")),
    RAMP("gp3", "BLIZZARD WRECKERS",   GP, LAY(GP), 1, 0, 2, GA("gp1")),
    DUEL("gp4", "ICE DUEL",            GP, LAY(GP), 0, 1, 2, 1, GA("gp2"), 7),
    ELIM("gp5", "GLACIER KNOCKOUT",    GP, LAY(GP), 1, 0, 2, GA("gp3")),
    HOT ("gp6", "GLACIER LOAN",        GP, LAY(GP), 0, 0, GG("gp4"), BR_CAR_NIMBUS),
    HOT ("gpinv", "GLACIER INVITATION", GP, LAY(GP), 1, 0, GGI("si4"), BR_CAR_NIMBUS),
    RACE("lk8", "FJORD ROAD",          GP, LK(8), 0, 0, 2, 1, GA("gp2")),
    /* ---- Fjord Shelf: one road */
    RACE("fs1", "FJORD OPENER",        FS, LAY(FS), 1, 0, 2, 1, GN),
    RACE("fs2", "FJORD REVERSED",      FS, LAY(FS), 1, 1, 2, 1, GA("fs1")),
    RAMP("fs3", "SHELF WRECKERS",      FS, LAY(FS), 0, 0, 2, GA("fs1")),
    DUEL("fs4", "FERRY DUEL",          FS, LAY(FS), 1, 1, 2, 1, GA("fs2"), NO),
    HOT ("fs5", "FJORD LOAN",          FS, LAY(FS), 0, 0, GG("fs4"), BR_CAR_NIMBUS),
    RACE("lk8r", "PASS ROAD",          FS, LK(8), 0, 1, 2, 1, GA("fs1")),
    /* ---- Redrock Canyon: short (1) */
    RACE("rc1", "CANYON OPENER",       RC, LAY(RC), 1, 0, 2, 3, GN),
    RACE("rc2", "CANYON GRAND",        RC, LAY(RC), 0, 0, 2, 1, GA("rc1")),
    RAMP("rc3", "ARCH WRECKERS",       RC, LAY(RC), 1, 0, 2, GA("rc1")),
    DUEL("rc4", "DRY RIVER DUEL",      RC, LAY(RC), 0, 1, 2, 1, GA("rc2"), NO),
    ELIM("rc5", "CANYON KNOCKOUT",     RC, LAY(RC), 1, 1, 2, GA("rc3")),
    HOT ("rc6", "CANYON LOAN",         RC, LAY(RC), 0, 0, GG("rc4"), BR_CAR_NIMBUS),
    RACE("lk9", "JUNGLE ROAD",         RC, LK(9), 0, 0, 2, 1, GA("rc2")),
    /* ---- Rainforest Spur: one road */
    RACE("rs1", "FOREST OPENER",       RS, LAY(RS), 1, 0, 2, 1, GN),
    RACE("rs2", "FOREST REVERSED",     RS, LAY(RS), 1, 1, 2, 1, GA("rs1")),
    RAMP("rs3", "WATERFALL WRECKERS",  RS, LAY(RS), 0, 0, 2, GA("rs1")),
    DUEL("rs4", "TIMBER DUEL",         RS, LAY(RS), 1, 1, 2, 1, GA("rs2"), NO),
    HOT ("rs5", "FOREST LOAN",         RS, LAY(RS), 0, 0, GG("rs4"), BR_CAR_NIMBUS),
    RACE("lk9r", "DESERT ROAD",        RS, LK(9), 0, 1, 2, 1, GA("rs1")),
    /* ---- Cinder Rim: short (1) */
    RACE("cr1", "CRATER OPENER",       CR, LAY(CR), 1, 0, 2, 3, GN),
    RACE("cr2", "CRATER GRAND",        CR, LAY(CR), 0, 0, 2, 1, GA("cr1")),
    RAMP("cr3", "LAVA WRECKERS",       CR, LAY(CR), 1, 0, 2, GA("cr1")),
    DUEL("cr4", "EMBER DUEL",          CR, LAY(CR), 0, 1, 2, 1, GA("cr2"), NO),
    ELIM("cr5", "CRATER KNOCKOUT",     CR, LAY(CR), 1, 1, 2, GA("cr3")),
    HOT ("cr6", "CRATER LOAN",         CR, LAY(CR), 0, 0, GG("cr4"), BR_CAR_NIMBUS),
    /* ---- Frost series and the grand series across all three regions */
    SER("glaciercup", "GLACIER CUP",   FS, 2, GA("gp2"),        LAY(GP), 1, 0, 2,  LK(8), 0, 0, 1,  LAY(FS), 1, 0, 1, NO),
    SER("redrockcup", "REDROCK CUP",   RS, 2, GA("rc2"),        LAY(RC), 1, 0, 2,  LK(9), 0, 0, 1,  LAY(RS), 1, 0, 1, NO),
    SER("worldgrand", "WORLD GRAND SERIES", CR, 2, GG("irongrand"), LAY(GH), 0, 0, 1,  LAY(SP), 0, 1, 1,  LAY(CR), 0, 0, 1, NO),
};
#define NEV_USED ((int)(sizeof EV / sizeof EV[0]))
static int resolved;
static float DIFF[BR_NEV];

/* locations open with medals of their own region; a region opens with medals of the one before it */
static const int LOC_MEDALS[BR_NLOC] = { 0, 3, 8, 14, 20,   0, 4, 9, 15, 21,   0, 4, 9, 15, 21 };
static const int REG_MEDALS[BR_NREG] = { 0, 22, 24 };            /* medals needed in region g-1 */

#ifndef DIFF_COAST
#define DIFF_COAST (-0.35f)
#define DIFF_IRON  (-0.12f)
#define DIFF_FROST 0.0f
#endif
static void resolve(void)
{
    if (resolved) return;
    resolved = 1;
    if (NEV_USED > BR_NEV) pg_fatal("flow_data: %d events, the save has %d slots", NEV_USED, BR_NEV);
    for (int i = 0; i < NEV_USED; i++) {
        BR_EventDef *e = &EV[i];
        if (e->gate.kind == CO_EVENT) {
            int k = -1;
            for (int j = 0; j < NEV_USED; j++) if (j != i && EV[j].key && e->gate_key && !strcmp(EV[j].key, e->gate_key)) k = j;
            if (k < 0) pg_fatal("flow_data: event '%s' names an unknown gate '%s'", e->name, e->gate_key ? e->gate_key : "?");
            e->gate.a = k;
        }
    }
    /* the difficulty of the rivals rises with the position of the event in the tour: location order, then the order inside the location */
    int per[BR_NLOC] = { 0 }, seen[BR_NLOC] = { 0 };
    for (int i = 0; i < NEV_USED; i++) per[EV[i].loc]++;
    for (int i = 0; i < NEV_USED; i++) {
        int l = EV[i].loc;
        float within = per[l] > 1 ? (float)seen[l]++ / (float)(per[l] - 1) : 0.5f;
        float pos = ((float)l + within * 0.9f) / (float)(BR_NLOC - 1);
        int grand = EV[i].name && (strstr(EV[i].name, "GRAND") || strstr(EV[i].name, "CUP") || strstr(EV[i].name, "FINAL"));       /* class finals and the grand series are the hardest of their place */
        float k = 0.10f + 0.80f * pos + (EV[i].mode == EM_SERIES ? 0.03f : 0.0f) + (grand ? 0.06f : 0.0f);
        k += (l < 5 ? DIFF_COAST : l < 10 ? DIFF_IRON : DIFF_FROST);          /* the roads of a region are not equally hard to win on: a negative value handicaps the rivals (mistakes, shoving, pace) */
        DIFF[i] = k > 0.95f ? 0.95f : k < -0.55f ? -0.55f : k;
    }
}
int br_ev_count(void) { resolve(); return NEV_USED; }
const BR_EventDef *br_ev(int i) { resolve(); return &EV[i < 0 ? 0 : i >= NEV_USED ? NEV_USED - 1 : i]; }
float br_ev_difficulty(int ev) { resolve(); return ev >= 0 && ev < NEV_USED ? DIFF[ev] : 0.5f; }

int br_ev_layout(const BR_EventDef *e, int leg) { return e->mode == EM_SERIES ? e->leg_layout[leg < 0 ? 0 : leg > 2 ? 2 : leg] : e->layout; }
int br_ev_route(const BR_EventDef *e, int leg)  { return e->mode == EM_SERIES ? e->leg_route[leg < 0 ? 0 : leg > 2 ? 2 : leg] : e->route; }
int br_ev_rev(const BR_EventDef *e, int leg)    { return e->mode == EM_SERIES ? e->leg_rev[leg < 0 ? 0 : leg > 2 ? 2 : leg] : e->rev; }
int br_ev_laps(const BR_EventDef *e, int leg)   { return e->mode == EM_SERIES ? e->leg_laps[leg < 0 ? 0 : leg > 2 ? 2 : leg] : e->laps; }

/* ---------------------------------------------------------------------------------------------- cars */
static BR_CarDef CARS[BR_NCARS] = {
    { "ROOK",    BR_CAR_ROOK,    0, "YOUR STARTING CAR" },
    { "PICO",    BR_CAR_PICO,    0, "" },
    { "WASP",    BR_CAR_WASP,    0, "15 CAREER WRECKS" },
    { "VESPER",  BR_CAR_VESPER,  1, "" },
    { "ARGO",    BR_CAR_ARGO,    1, "" },
    { "TALON",   BR_CAR_TALON,   1, "25,000 CAREER POINTS" },
    { "HALCYON", BR_CAR_HALCYON, 2, "" },
    { "NIMBUS",  BR_CAR_NIMBUS,  2, "" },
};
static char HOW[BR_NCARS][48];
/* the car a medal opens: the event that names it as its reward, else (for the class cars) the first event of the class that opens it */
static int reward_event_of_car(int car)
{
    for (int i = 0; i < NEV_USED; i++) if (EV[i].reward_car == car) return i;
    return -1;
}
static int class_event(int cls)
{
    for (int i = 0; i < NEV_USED; i++) if (EV[i].reward_class == cls) return i;
    return -1;
}
const BR_CarDef *br_cardef(int i)
{
    resolve();
    i = i < 0 ? 0 : i >= BR_NCARS ? BR_NCARS - 1 : i;
    if (!CARS[i].how[0]) {
        int e = reward_event_of_car(i);
        if (e >= 0) snprintf(HOW[i], sizeof HOW[i], "%s %s", EV[e].mode == EM_DUEL ? "WIN" : "GOLD IN", EV[e].name);
        else {
            int c = CARS[i].cls > 0 ? class_event(CARS[i].cls) : -1;
            if (c >= 0) snprintf(HOW[i], sizeof HOW[i], "GOLD IN %s", EV[c].name);
            else snprintf(HOW[i], sizeof HOW[i], "KEEP RACING");
        }
        CARS[i].how = HOW[i];
    }
    return &CARS[i];
}
int br_car_of_model(int model) { for (int i = 0; i < BR_NCARS; i++) if (CARS[i].model == model) return i; return 0; }

/* the real handling of a class: what br_car_set_class gives the car (the garage bars show these) */
void br_class_stats(int cls, BR_ClassStats *o)
{
    const BR_Handling *h = br_handling(cls);
    o->top_kmh = h->top_speed * 3.6f;
    o->boost_kmh = h->top_speed * h->boost_speed * 3.6f;
    o->accel = h->accel;
    o->grip = h->grip;
    BR_Car c; memset(&c, 0, sizeof c); br_car_set_class(&c, cls);
    o->mass = c.mass;
}

static const BR_Milestone MS[] = {
    { 0, 10000, "PAINT 2" }, { 1, 15, "WASP" }, { 0, 25000, "TALON" }, { 1, 30, "PAINT 3" }, { 0, 50000, "PAINT 4" },
    { 1, 60, "WRECKER RANK" }, { 0, 100000, "LEGEND RANK" }, { 1, 100, "DEMOLISHER RANK" },
};
int br_milestone_count(void) { return (int)(sizeof MS / sizeof MS[0]); }
const BR_Milestone *br_milestone(int i) { return &MS[i < 0 ? 0 : i >= br_milestone_count() ? br_milestone_count() - 1 : i]; }

/* ---------------------------------------------------------------------------------------------- progress rules */
static int gate_met(const BR_Cond *c)
{
    const BR_SaveData *s = br_sd();
    int g;
    switch (c->kind) {
    case CO_NONE: return 1;
    case CO_EVENT: return s->medal[c->a] >= c->b;
    case CO_MEDALS: return br_tour_total_medals(&g) >= c->a;
    case CO_GOLDS: br_tour_total_medals(&g); return g >= c->a;
    case CO_POINTS: return (int)s->career_points >= c->a;
    }
    return 1;
}
static void gate_text(const BR_Cond *c, char *b, int n)
{
    int g, m;
    switch (c->kind) {
    case CO_EVENT: {
        const BR_EventDef *x = &EV[c->a];
        snprintf(b, (size_t)n, "%s %s", c->b >= 3 ? (x->mode == EM_DUEL ? "WIN" : "GOLD IN") : "ANY MEDAL IN", x->name);
        break; }
    case CO_MEDALS: m = br_tour_total_medals(&g); snprintf(b, (size_t)n, "EARN %d MEDALS (%d/%d)", c->a, m, c->a); break;
    case CO_GOLDS: br_tour_total_medals(&g); snprintf(b, (size_t)n, "EARN %d GOLDS (%d/%d)", c->a, g, c->a); break;
    case CO_POINTS: snprintf(b, (size_t)n, "%d CAREER POINTS", c->a); break;
    default: b[0] = 0;
    }
}

int br_prog_class_open(int cls)
{
    if (cls <= 0) return 1;
    int e = class_event(cls);
    return e < 0 ? 0 : br_sd()->medal[e] >= 3;
}
int br_prog_car_open(int car)
{
    const BR_SaveData *s = br_sd();
    if (car == 0) return 1;
    if (car == 2) return s->career_wrecks >= 15;
    if (car == 5) return s->career_points >= 25000;
    int e = reward_event_of_car(car);
    if (e >= 0) return s->medal[e] >= 3;
    int c = CARS[car < 0 ? 0 : car >= BR_NCARS ? BR_NCARS - 1 : car].cls;
    return c > 0 && br_prog_class_open(c) && car == (c == 1 ? 3 : 6);          /* the first car of a class comes with the class */
}
int br_prog_paint_open(int p)
{
    const BR_SaveData *s = br_sd();
    switch (p) { case 0: return 1; case 1: return s->career_points >= 10000; case 2: return s->career_wrecks >= 30; case 3: return s->career_points >= 50000; }
    return 0;
}

/* the locations an event needs open: its own, every leg's, both ends of a link */
static int event_locs(const BR_EventDef *e, int *out)
{
    int n = 0, legs = e->mode == EM_SERIES ? 3 : 1;
    for (int l = 0; l < legs; l++) {
        int lay = br_ev_layout(e, l);
        if (lay >= BR_LINK_FIRST) {
            int a = -1, b = -1;
            br_loc_link_ends(lay - BR_LINK_FIRST, &a, &b);
            if (a >= 0) out[n++] = a;
            if (b >= 0) out[n++] = b;
        } else if (lay >= BR_LOC_FIRST) out[n++] = lay - BR_LOC_FIRST;
    }
    return n;
}

int br_prog_event_open(int ev, char *why, int n)
{
    resolve();
    const BR_SaveData *s = br_sd();
    if (why && n > 0) why[0] = 0;
    if (ev < 0 || ev >= NEV_USED) return 0;
    const BR_EventDef *e = &EV[ev];
    if (!br_ev_available(ev)) { if (why && n > 0) snprintf(why, (size_t)n, "COMING SOON"); return 0; }
    if (!(e->flags & EF_INVITE)) {
        int locs[8], nl = event_locs(e, locs);
        for (int i = 0; i < nl; i++) if (!br_tour_loc_open(locs[i], why, n)) return 0;
    }
    if (!gate_met(&e->gate)) { if (why && n > 0) gate_text(&e->gate, why, n); return 0; }
    if (!br_prog_class_open(e->mode == EM_HOTLAP ? 0 : e->cls)) {
        if (why && n > 0) { int c = class_event(e->cls); snprintf(why, (size_t)n, "%s CLASS  GOLD IN %s", br_class_title(e->cls), c >= 0 ? EV[c].name : "?"); }
        return 0;
    }
    (void)s;
    return 1;
}

int br_tour_loc_built(int loc) { return br_loc_built(loc) || tour_force_all(); }
int br_tour_region_locs(int g, int *out, int max)
{
    int n = 0;
    for (int i = 0; i < BR_LOC_PER_REG && n < max; i++) out[n++] = g * BR_LOC_PER_REG + i;
    return n;
}
void br_tour_loc_medals(int loc, int *have, int *total, int *golds)
{
    int h = 0, t = 0, g = 0;
    for (int i = 0; i < NEV_USED; i++)
        if (EV[i].loc == loc && br_ev_available(i)) { t++; if (br_sd()->medal[i]) h++; if (br_sd()->medal[i] >= 3) g++; }
    if (have) *have = h;
    if (total) *total = t;
    if (golds) *golds = g;
}
void br_tour_region_medals(int region, int *have, int *total, int *golds)
{
    int h = 0, t = 0, g = 0;
    for (int i = 0; i < NEV_USED; i++)
        if (EV[i].loc / BR_LOC_PER_REG == region && br_ev_available(i)) { t++; if (br_sd()->medal[i]) h++; if (br_sd()->medal[i] >= 3) g++; }
    if (have) *have = h;
    if (total) *total = t;
    if (golds) *golds = g;
}
int br_tour_total_medals(int *golds)
{
    int h = 0, g = 0;
    for (int i = 0; i < NEV_USED; i++) if (br_sd()->medal[i] && br_ev_available(i)) { h++; if (br_sd()->medal[i] >= 3) g++; }
    if (golds) *golds = g;
    return h;
}
int br_tour_region_open(int g, char *why, int n)
{
    if (why && n > 0) why[0] = 0;
    if (g <= 0) return 1;
    int h, t;
    br_tour_region_medals(g - 1, &h, &t, NULL);
    if (h >= REG_MEDALS[g]) return 1;
    if (why && n > 0) snprintf(why, (size_t)n, "EARN %d MEDALS IN %s (%d/%d)", REG_MEDALS[g], br_region_title(g - 1), h, REG_MEDALS[g]);
    return 0;
}
int br_tour_loc_open(int loc, char *why, int n)
{
    if (why && n > 0) why[0] = 0;
    if (loc < 0 || loc >= BR_NLOC) return 0;
    if (!br_loc_built(loc) && !tour_force_all()) { if (why && n > 0) snprintf(why, (size_t)n, "COMING SOON"); return 0; }
    int g = loc / BR_LOC_PER_REG;
    if (!br_tour_region_open(g, why, n)) return 0;
    int h, t;
    br_tour_region_medals(g, &h, &t, NULL);
    if (h < LOC_MEDALS[loc]) {
        if (why && n > 0) snprintf(why, (size_t)n, "EARN %d MEDALS IN %s (%d/%d)", LOC_MEDALS[loc], br_region_title(g), h, LOC_MEDALS[loc]);
        return 0;
    }
    return 1;
}
int br_tour_loc_invited(int loc)
{
    if (br_tour_loc_open(loc, NULL, 0)) return 0;
    for (int i = 0; i < NEV_USED; i++)
        if (EV[i].loc == loc && (EV[i].flags & EF_INVITE) && br_prog_event_open(i, NULL, 0)) return 1;
    return 0;
}
int br_tour_loc_events(int loc, int *out, int max)
{
    resolve();
    int n = 0;
    for (int i = 0; i < NEV_USED && n < max; i++) if (EV[i].loc == loc && br_ev_available(i)) out[n++] = i;
    return n;
}
int br_prog_region_open(int g) { return br_tour_region_open(g, NULL, 0); }
int br_prog_region_medals(int g, int *have, int *total) { br_tour_region_medals(g, have, total, NULL); return have ? *have : 0; }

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

/* one line for the map: what a medal in this event leads to */
void br_prog_reward_hint(int ev, char *b, int n)
{
    resolve();
    b[0] = 0;
    if (ev < 0 || ev >= NEV_USED) return;
    const BR_EventDef *e = &EV[ev];
    if (e->reward_car >= 0) { snprintf(b, (size_t)n, "%s CAR %s", e->mode == EM_DUEL ? "WIN FOR" : "GOLD FOR", br_cardef(e->reward_car)->name); return; }
    if (e->reward_class >= 0) { snprintf(b, (size_t)n, "GOLD OPENS %s CLASS", br_class_title(e->reward_class)); return; }
    /* an event that this one opens */
    for (int i = 0; i < NEV_USED; i++)
        if (EV[i].gate.kind == CO_EVENT && EV[i].gate.a == ev && !(br_sd()->medal[ev] >= EV[i].gate.b) && br_ev_available(i)) {
            snprintf(b, (size_t)n, "%s OPENS %s", EV[i].gate.b >= 3 ? (e->mode == EM_DUEL ? "A WIN" : "GOLD") : "ANY MEDAL", EV[i].name);
            return;
        }
}

/* ---------------------------------------------------------------------------------------------- medal targets */
/* Rampage (reference 2.3: 1 / 3 / 5 and 3 / 7 / 10 per class): set to what the autopilots take down in 3 minutes after round 3 (novice 4, average 5, expert 7 on average): the novice earns bronze, the average silver, and the gold takes hunting. */
int br_target_rampage(int cls, int medal)
{
    static const int t[3][3] = { { 3, 5, 8 }, { 3, 6, 9 }, { 4, 6, 9 } };
    return t[cls < 0 ? 0 : cls > 2 ? 2 : cls][medal < 1 ? 0 : medal > 3 ? 2 : medal - 1];
}

/* Hot lap times: measured per road (flow_targets.c, BR_TOURMEASURE=1, method in the README); roads without a row get the estimate from the length. */
float br_target_hotlap(int ev, int medal)
{
    const BR_EventDef *e = br_ev(ev);
    int k = medal >= 3 ? 0 : medal == 2 ? 1 : 2;
    const BR_PaceRow *r = br_pace_row(br_ev_layout(e, 0), br_ev_route(e, 0), br_ev_rev(e, 0));
    if (r && r->hot[k] > 0) return r->hot[k];
    return br_pace_estimate(br_ev_layout(e, 0), br_ev_route(e, 0), br_ev_rev(e, 0), k);
}
/* the autopilot's lap in the class of the event on the road of the leg */
float br_target_par(int ev, int leg)
{
    const BR_EventDef *e = br_ev(ev);
    int c = e->mode == EM_HOTLAP ? 2 : e->cls < 0 ? 0 : e->cls > 2 ? 2 : e->cls;
    const BR_PaceRow *r = br_pace_row(br_ev_layout(e, leg), br_ev_route(e, leg), br_ev_rev(e, leg));
    if (r && r->par[c] > 0) return r->par[c];
    return br_pace_estimate(br_ev_layout(e, leg), br_ev_route(e, leg), br_ev_rev(e, leg), 3 + c);
}

int br_series_points(int place)
{
    static const int p[6] = { 6, 4, 3, 2, 1, 0 };
    return place >= 1 && place <= 6 ? p[place - 1] : 0;
}

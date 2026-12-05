/* loc_refinery_mile.c - REFINERY MILE, Iron Basin.  A petrochemical works at dawn: orange sky, hazy steam, pipe racks over the road, rows of
 * round tanks behind bund walls, a rail yard with a goods train on an overhead deck, cooling towers, a flare stack that you climb towards,
 * a truck marshalling yard with parked lorries on both sides and, at the end of the lap, a conveyor and pipe bridge that carries the first
 * road over the last one.
 *
 * SHAPE: a figure of eight with unequal lobes, 7,017 m (lap about 125 s).  The two roads cross once at 80 degrees: the pipe bridge
 * (s = 6,162, 14 m up) passes over the tank-farm road (s = 2,654).  The curve is fitted with arcs of R 160 m and more.
 * Route 1 "tank farm" is the short way: 6,352 over the gate and the first 2,464 m, closed by a 150 m connector under the bridge.
 *
 *   s       set piece
 *   0       gate and weighbridge: the road runs through a toll-style weighbridge, hazard kerbs, a guard hut, lorries queueing on the right
 *   450     tank alley (1 + 1 between bund walls, s = 600 to 1,200): round tanks right up to the wall, a chicane of tanks
 *   1200    pipe-rack tunnel (s = 1,200 to 1,500): pipes over the road, flames in the distance
 *   1560    rail yard: goods wagons beside the road, a goods train on a deck overhead (s = 1,700), a signalled crossing street (s = 1,900)
 *   2100    refining units, then the road runs under the pipe bridge (s = 2,654)
 *   2700    cooling tower plaza (s = 2,700 to 3,300): giant towers with steam, a wide bend
 *   3300    truck marshalling yard: parked lorries and containers both sides (s = 3,300 to 3,700)
 *   3700    flare stack climb (s = 3,700 to 4,700): a ramp up to a road beside a tall flare
 *   4850    truck bypass fork (s = 4,900 to 5,280): the outer lane is a second one-way road past the tank farm
 *   5300    distillation columns, chimneys, a crane road
 *   5950    the conveyor and pipe bridge (viaduct s = 5,950 to 6,400) over the first road, then the gate */
#include "loc.h"
#include "kit_iron.h"

static const TCmd path[] = {
    T_ARC(252.7f, -34.0f), T_ARC(452.7f, -19.0f), T_ARC(964.7f, -16.0f), T_ARC(1519.1f, -10.9f), T_ARC(1161.7f, -14.3f),
    T_ARC(518.4f, -16.6f), T_ARC(238.8f, -21.6f), T_ARC(161.3f, -49.7f), T_ARC(295.8f, -17.4f), T_ARC(682.3f, -13.4f),
    T_STRAIGHT(16.3f), T_ARC(1925.1f, -8.6f), T_ARC(5429.9f, -3.1f), T_ARC(20385.2f, -0.8f), T_ARC(19179.8f, 0.9f),
    T_ARC(5274.2f, 3.2f), T_ARC(1859.7f, 8.9f), T_ARC(647.3f, 14.2f), T_ARC(277.1f, 18.6f), T_ARC(164.4f, 55.8f),
    T_ARC(302.8f, 18.9f), T_ARC(675.9f, 15.3f), T_ARC(1338.0f, 12.4f), T_ARC(1446.0f, 11.5f), T_ARC(824.9f, 16.7f),
    T_ARC(389.1f, 20.6f), T_ARC(252.9f, 49.9f), T_ARC(462.3f, 17.4f), T_ARC(1126.7f, 11.7f), T_STRAIGHT(19.7f),
    T_ARC(3736.6f, 4.4f), T_ARC(16259.6f, -1.0f), T_ARC(2097.8f, -7.9f), T_ARC(731.6f, -14.1f), T_ARC(336.3f, -22.2f),
    T_ARC(241.7f, -9.5f),
    T_END
};

static const WKnot kn[] = {
    { 0, 5.0f, 0 }, { 2300, 5.0f, 0 }, { 2654, 4.5f, 0 }, { 3000, 5.0f, 0 }, { 3700, 5.0f, 0 }, { 4050, 11.0f, 0 }, { 4350, 11.0f, 0 },
    { 4700, 5.5f, 0 }, { 5500, 6.0f, 0 }, { 5950, 13.5f, 0 }, { 6400, 13.5f, 0 }, { 6800, 6.0f, 0 }, { 7017, 5.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 5950, 6400 }, { BR_TF_VIADUCT, 5950, 6400 },
};
static const WProfile prof[] = {
    /* 0 service road: 2 + 2, kerbs and a pavement */
    { 2, 2, 3.5f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.5f, 2.5f, 0, 0, 0 },
    /* 1 tank alley: 1 + 1 between bund walls */
    { 1, 1, 3.8f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 2 marshalling yard: parked lorries both sides */
    { 2, 2, 3.4f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 2.6f, 2.6f, PF_PARKED },
    /* 3 cooling tower plaza: wide, kerbed median */
    { 3, 3, 3.5f, 3.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 4 bridge deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 5 truck bypass (one way, two lanes) */
    { 0, 2, 3.5f, 0, MED_NONE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, PF_NOARROWS },
    /* 6 the crossing street */
    { 1, 1, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 600, 1, 50 }, { 1220, 0, 50 }, { 2700, 3, 60 }, { 3300, 2, 40 }, { 3720, 0, 50 }, { 5950, 4, 40 }, { 6400, 0, 50 },
};
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 34.0f }, { 0.88f, 10.0f } };
static const WBranch br[] = { { 4900, 5280, 5, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc rf_jn[] = { { 1900, 90.0f, 6, 200.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 6162, 2654 } };
static const WKitSec kit[] = { { 0, 440, KIT_PORT }, { 5300, 5900, KIT_PORT } };
static const WOver ov[] = {
    { 20, 24, OV_GANTRY }, { 1200, 1500, OV_PIPE }, { 1700, 1726, OV_RAIL }, { 2120, 2144, OV_PIPE }, { 3000, 3004, OV_GANTRY },
    { 4600, 4604, OV_GANTRY }, { 5700, 5704, OV_GANTRY }, { 6700, 6740, OV_PIPE }, { 560, 580, OV_PIPE }, { 900, 920, OV_PIPE }, { 3330, 3350, OV_PIPE }, { 4560, 4580, OV_PIPE }, { 5260, 5280, OV_PIPE }, { 5840, 5860, OV_PIPE }, { 6900, 6904, OV_GANTRY },
};
static const WRoute routes[] = { { "tank farm", ROUTE_RANGE_LOOP, 6352, 2464, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7017, KP_LAMP_DOUBLE, RS_BOTH, 42, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Gate and weighbridge 0..450 */
    RULE(70, 90, KP_TOLL, RS_RIGHT, 40, 7.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(10, 450, KP_WAREHOUSE, RS_LEFT, 70, 14.0f, 3, 1.0f, 0.0f, 8, 12, -1, 0),
    RULE(10, 450, KP_CONTAINERS, RS_RIGHT, 40, 10.0f, 3, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(10, 450, KP_CONES, RS_BOTH, 40, 0.7f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(10, 450, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(10, 450, KP_HOARDING, RS_RIGHT, 90, 3.0f, 4, 0, 0.2f, 3.6f, 3.6f, -1, 0),
    RULE(10, 450, KP_CHIMNEY, RS_LEFT, 180, 40.0f, 10, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(10, 450, KP_TANK, RS_RIGHT, 80, 40.0f, 4, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 450, KP_BUSH, RS_BOTH, 22, 5.0f, 3, 1.0f, 0.3f, 1.0f, 1.2f, 0, 0),

    /* ---- Tank alley 450..1200: round tanks as walls, bund fences, a chicane of tanks */
    RULE(450, 1200, KP_TANK, RS_BOTH, 36, 12.0f, 3, 1.5f, 0.0f, 0, 0, -1, 0),
    RULE(450, 1200, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(450, 1200, KP_PIPERACK, RS_LEFT, 130, 8.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(450, 1200, KP_CHIMNEY, RS_RIGHT, 260, 44.0f, 10, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(450, 1200, KP_CONES, RS_BOTH, 90, 0.7f, 4, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(450, 1200, KP_LIGHTTOWER, RS_BOTH, 120, 4.0f, 4, 0, 0.0f, 22, 26, 0, 0),

    /* ---- Pipe-rack tunnel 1200..1550: rack columns both sides, a flare in the distance */
    RULE(1200, 1560, KP_PIPERACK, RS_BOTH, 60, 5.5f, 0, 0, 0.0f, 30, 30, -1, 0),
    RULE(1200, 1560, KP_TANK, RS_BOTH, 80, 22.0f, 4, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(1200, 1560, KP_FLARE, RS_LEFT, 300, 60.0f, 8, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(1200, 1560, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),

    /* ---- Rail yard 1560..2100 */
    RULE(1560, 2100, KP_RAILTRACK, RS_RIGHT, 30, 10.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(1560, 2100, KP_RAILTRACK, RS_LEFT, 30, 14.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(1560, 2100, KP_CONTAINERS, RS_RIGHT, 50, 22.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(1560, 2100, KP_WAREHOUSE, RS_LEFT, 90, 26.0f, 3, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(1560, 2100, KP_LIGHTTOWER, RS_BOTH, 90, 8.0f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(1560, 2100, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(1700, 1730, KP_TRAIN, RS_MEDIAN, 40, 0, 0, 0, 0.0f, 0, 0, -1, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(1560, 2100, KP_CHIMNEY, RS_RIGHT, 230, 50.0f, 10, 6.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Refining units 2100..2700 and the road under the pipe bridge */
    RULE(2100, 2700, KP_PIPERACK, RS_BOTH, 120, 7.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(2100, 2700, KP_TANK, RS_BOTH, 70, 18.0f, 4, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(2100, 2700, KP_COLUMN, RS_BOTH, 110, 6.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(2100, 2700, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(2100, 2700, KP_CHIMNEY, RS_LEFT, 200, 46.0f, 10, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(2100, 2700, KP_CONES, RS_RIGHT, 110, 0.7f, 6, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Cooling tower plaza 2700..3300 */
    RULE(2700, 3300, KP_CTOWER, RS_BOTH, 110, 30.0f, 6, 8.0f, 0.0f, 0, 0, -1, 0),
    RULE(2700, 3300, KP_WATERTOWER, RS_LEFT, 280, 34.0f, 8, 4.0f, 0.0f, 0, 0, 0, 0),
    RULE(2700, 3300, KP_PIPERACK, RS_RIGHT, 140, 10.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(2700, 3300, KP_BROAD, RS_BOTH, 40, 8.0f, 4, 2.0f, 0.2f, 1.0f, 1.3f, -1, 0),
    RULE(2700, 3300, KP_LIGHTTOWER, RS_BOTH, 90, 4.0f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(2700, 3300, KP_HOARDING, RS_BOTH, 130, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),

    /* ---- Truck marshalling yard 3300..3700 */
    RULE(3300, 3700, KP_CONTAINERS, RS_BOTH, 36, 14.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(3300, 3700, KP_REEFERS, RS_BOTH, 60, 22.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(3300, 3700, KP_WAREHOUSE, RS_LEFT, 90, 30.0f, 3, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(3300, 3700, KP_CRANE, RS_RIGHT, 180, 28.0f, 10, 4.0f, 0.0f, 24, 30, 0, 0),
    RULE(3300, 3700, KP_LIGHTTOWER, RS_BOTH, 80, 8.0f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(3300, 3700, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),

    /* ---- Flare stack climb 3700..4700 */
    RULE(3700, 4700, KP_FLARE, RS_RIGHT, 340, 24.0f, 12, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(3700, 4700, KP_TANK, RS_LEFT, 60, 16.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3700, 4700, KP_PIPERACK, RS_RIGHT, 100, 9.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(3700, 4700, KP_CHIMNEY, RS_BOTH, 220, 34.0f, 10, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(3700, 4700, KP_CONES, RS_RIGHT, 100, 0.7f, 6, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(3700, 4700, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(3700, 4700, KP_LIGHTTOWER, RS_BOTH, 100, 5.0f, 4, 0, 0.0f, 22, 26, 0, RF_ANYSIDE),

    /* ---- Tank farm and truck bypass 4700..5300 */
    RULE(4700, 5300, KP_TANK, RS_BOTH, 54, 18.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(4700, 5300, KP_PIPERACK, RS_LEFT, 120, 9.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(4700, 5300, KP_CONTAINERS, RS_RIGHT, 70, 40.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(4700, 5300, KP_LIGHTTOWER, RS_BOTH, 100, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(4700, 5300, KP_CONES, RS_RIGHT, 80, 0.7f, 6, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Distillation columns and the crane road 5300..5950 */
    RULE(5300, 5950, KP_CHIMNEY, RS_BOTH, 110, 22.0f, 8, 4.0f, 0.0f, 0, 0, 0, 0),
    RULE(5300, 5950, KP_TANK, RS_BOTH, 80, 20.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(5300, 5950, KP_CRANE, RS_BOTH, 200, 26.0f, 10, 4.0f, 0.0f, 24, 30, 0, 0),
    RULE(5300, 5950, KP_PIPERACK, RS_RIGHT, 110, 9.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(5300, 5950, KP_LIGHTTOWER, RS_BOTH, 100, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(5300, 5950, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),

    /* ---- The pipe bridge 5950..6400 (the deck: no ground below, towers and tanks around it) */
    RULE(5950, 6420, KP_TANK, RS_BOTH, 120, 24.0f, 4, 2.0f, 0.0f, 0, 0, -1, RF_ANYSIDE),
    RULE(5950, 6420, KP_PIPERACK, RS_BOTH, 90, 6.0f, 0, 0, 0.0f, 30, 30, -1, RF_ANYSIDE),
    RULE(5950, 6420, KP_LIGHTTOWER, RS_BOTH, 110, 1.0f, 4, 0, 0.0f, 24, 30, 0, RF_DECK),

    /* ---- Run to the gate 6400..7017 */
    RULE(6420, 7017, KP_TANK, RS_BOTH, 70, 18.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(6420, 7017, KP_PIPERACK, RS_LEFT, 120, 8.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(6420, 7017, KP_WAREHOUSE, RS_RIGHT, 100, 24.0f, 3, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(6420, 7017, KP_CONTAINERS, RS_LEFT, 60, 20.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(6420, 7017, KP_CHIMNEY, RS_RIGHT, 220, 40.0f, 10, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(6420, 7017, KP_CONES, RS_RIGHT, 100, 0.7f, 6, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(6420, 7017, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
};

/* the cooling towers and the great flare: far-visible landmarks */
static const WLandmark landmarks[] = {
    { KP_CTOWER, 3000.0f, -200.0f, 2.2f, 0.0f, 0, 0, 0 },
    { KP_CTOWER, 3140.0f, -240.0f, 2.2f, 25.0f, 0, 0, 0 },
    { KP_FLARE, 4200.0f, 150.0f, 1.6f, 0.0f, 0, 0, 0 },
    { KP_CTOWER, 2900.0f, -110.0f, 1.9f, 10.0f, 0, 0, 0 },
    { KP_CTOWER, 3080.0f, -130.0f, 1.9f, 40.0f, 0, 0, 0 },
    { KP_CTOWER, 3250.0f, -100.0f, 1.8f, 70.0f, 0, 0, 0 },
    { KP_FLARE, 1800.0f, -140.0f, 1.8f, 0.0f, 0, 0, 0 },
    { KP_FLARE, 5500.0f, 130.0f, 1.8f, 0.0f, 0, 0, 0 },
};

const WLoc LOC_refinery_mile = {
    .id = "refinery-mile", .name = "Refinery Mile", .region = BR_REGION_CITY, .built = 1,
    .track = {
        .id = "refinery-mile", .region = BR_REGION_CITY, .theme = 3, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof kn / sizeof kn[0]), .kn = kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = 0, .sd = NULL, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = rf_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.035f, .traffic_per_10s = 3.0f, .lap_estimate = 125.0f,
    },
    .theme = {
        .sky_zen = { 0x2A, 0x38, 0x6A, 255 }, .sky_mid = { 0xA4, 0x6C, 0x78, 255 }, .sky_hor = { 0xFF, 0xA8, 0x58, 255 },
        .fog = { 0xC0, 0x8C, 0x70, 255 }, .fog0 = 90, .fog1 = 470,
        .key_dir = { -0.70f, 0.30f, 0.55f }, .key = { 0xFF, 0xB0, 0x78, 255 }, .amb_up = { 0x90, 0x98, 0xB8, 255 }, .amb_dn = { 0x6A, 0x56, 0x50, 255 },
        .tun_key = { 0x80, 0x68, 0x50, 255 }, .tun_up = { 0xD0, 0xA0, 0x70, 255 }, .tun_dn = { 0x80, 0x68, 0x58, 255 }, .tun_fog = { 0x24, 0x1C, 0x18, 255 },
        .base = 0.72f, .base_tint = { 0xFF, 0xE0, 0xC8, 255 }, .lamp_col = { 0xFF, 0xC8, 0x80, 255 }, .lamp_mode = 1, .lamp_sp = 44,
        .stars = 0, .orb_dir = { -0.70f, 0.18f, 0.55f }, .orb_col = { 0xFF, 0xE0, 0xA8, 255 }, .orb_glow = { 0xFF, 0x98, 0x50, 255 }, .orb_size = 340,
        .backdrop = 1, .ridge_tint = { 0x9A, 0x70, 0x68, 255 }, .floor_tint = { 0xFF, 0xC8, 0xA0, 255 }, .ridge_h = 120,
        .wet = 0.15f, .weather = WW_FOG, .weather_amt = 0.35f,
        .tun_pitch = 9.0f, .tun_amp = 0.5f, .tun_wall = { 220, 200, 170, 255 },
        .haze = { 0xC8, 0x98, 0x78, 255 },
    },
    .pal = {
        .wall = { 0xA89C8C, 0x8A8C94, 0x9C7A5E, 0xB4B0A4 }, .roof = { 0x5A5A62, 0x6E6A60 }, .trim = 0xE8E0D0,
        .glass = { 0x4A6A80, 0x24323E }, .lit = { 0xFFD890, 0xFFF4D0 },
        .neon = { 0xFFC020, 0xFF5A18, 0xE8E8E0, 0x40B0FF }, .awning = { 0xE8A020, 0x30343E, 0xC03A2A, 0x6E7A80 },
        .paint = { 0xE8B020, 0x30343E, 0xC8C8C0, 0xD84A18 }, .leaf = { 0x3C4A2A, 0x5A6A34, 0x7C8A44 },
        .bark = 0x4A3A2E, .rock = 0x7A7468, .sand = 0xA8987C, .water0 = 0x2A3C4E, .water1 = 0x5A7488, .accent = 0xFFC020,
        .lit_frac = 0.35f, .dusk = 0.45f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .paint = iron_paint_refinery,
    .link_out = { 4700, 5900 }, .link_in = { 0, 900 },
    .landmark_name = "the cooling towers",
};

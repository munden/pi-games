/* loc_skyline_loop.c - SKYLINE LOOP, Iron Basin.  A bay-front glass tower district at night in light rain: wet roads that reflect every
 * lamp, an elevated railway that crosses the avenue overhead, a river with three kinds of bridge, a tunnel under the park with a slip
 * road that splits and rejoins inside it, a plaza chicane, skybridges, a stadium forecourt and an expressway that flies over the
 * avenue you drove a minute earlier.
 *
 * SHAPE: a lopsided figure eight of 7,058 m (lap about 124 s), built from a closed polygon with fillets (the fillet radii are the bends).
 * The crossing is at 61 degrees: the expressway VIADUCT (s = 4,157) passes over the avenue (s = 450).  Route 1 "Park cut" is the lobe
 * that holds the park tunnel (s = 4,350 over the start line to 260, closed by a 150 m connector).
 *
 *   s       set piece
 *   0       start line, Rail Yard Row: avenue 3 + 3 under two elevated rail decks (s = 56, 212), brick lofts left, glass towers right
 *   450     under the Expressway: the avenue passes beneath the deck of the crossing
 *   560     Glass Canyon: 550 m of towers both sides up to 130 m, the twisted tower with its light ring (landmark), signal junction (s = 820)
 *   1108    Canal Row bends, then the Plaza Chicane (s = 1,367 to 1,625): shop rows, planters, benches, parked cars
 *   1649    Harbour Bend (R300) and the LIFT BRIDGE (s = 2,050 to 2,260) with its two lamp towers
 *   2267    Riverside promenade (river left, hotels right, a ferris wheel), then the Stadium Forecourt (s = 2,657 to 3,290): floodlights, stands, canopy
 *   3290    Expressway ramp: the road climbs between towers and car decks, sign gantries, a rail deck, then the STACKED EXPRESSWAY (s = 3,960 to 4,400)
 *   4470    Park Tunnel, 710 m, white strips; the SLIP ROAD fork splits and rejoins inside it (s = 4,700 to 5,000)
 *   5180    Park Edge, then the CABLE-STAYED BRIDGE (s = 5,270 to 5,690) on a left-hand sweep
 *   5700    Finance Bay: tower cluster, SKYBRIDGE pair (s = 5,740 and 6,660), the STEEL ARCH BRIDGE (s = 6,200 to 6,540)
 *   6556    Neon Strip: shop rows, neon, flags, back to the start line
 * Textures: one set for the lap (palette below) plus the rain-wet shop signs painted in world_ltex_iron.c. */
#include "loc.h"
#include "kit_iron.h"

static const TCmd path[] = {
    T_STRAIGHT(1107.9f), T_ARC(230.0f, 28.8f), T_STRAIGHT(143.1f), T_ARC(120.0f, -30.3f), T_STRAIGHT(134.1f), T_ARC(120.0f, 28.9f),
    T_STRAIGHT(23.8f), T_ARC(300.0f, 74.2f), T_STRAIGHT(229.5f), T_ARC(280.0f, 79.9f), T_STRAIGHT(358.2f), T_ARC(260.0f, 59.8f),
    T_STRAIGHT(1545.7f), T_ARC(250.0f, -22.3f), T_STRAIGHT(316.9f), T_ARC(300.0f, -85.8f), T_STRAIGHT(102.5f),
    T_ARC(280.0f, -78.9f), T_STRAIGHT(371.4f), T_ARC(260.0f, -54.4f), T_STRAIGHT(255.5f),
    T_END
};

static const WKnot kn[] = {
    { 0, 6.0f, 0 }, { 900, 6.0f, 0 }, { 1150, 5.5f, 0 }, { 1700, 5.0f, 0 }, { 1930, 5.2f, 0 }, { 2060, 9.8f, 0 }, { 2255, 9.8f, 0 },
    { 2370, 5.4f, 0 }, { 3000, 5.4f, 0 }, { 3330, 6.0f, 0 }, { 3640, 11.0f, 0 }, { 3930, 15.0f, 0 }, { 4350, 15.0f, 0 }, { 4470, 9.0f, 0 },
    { 4620, 3.2f, 0 }, { 5000, 3.2f, 0 }, { 5190, 5.0f, 0 }, { 5270, 5.5f, 0 }, { 5330, 8.4f, 0 }, { 5640, 8.4f, 0 }, { 5750, 5.5f, 0 },
    { 6150, 5.5f, 0 }, { 6235, 8.2f, 0 }, { 6510, 8.2f, 0 }, { 6600, 5.6f, 0 }, { 6800, 6.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 2050, 2260 }, { BR_TF_VIADUCT, 2050, 2260 },
    { BR_TF_BRIDGE, 3960, 4400 }, { BR_TF_VIADUCT, 3960, 4400 },
    { BR_TF_TUNNEL, 4470, 5180 },
    { BR_TF_BRIDGE, 5270, 5690 },
    { BR_TF_BRIDGE, 6200, 6540 }, { BR_TF_VIADUCT, 6200, 6540 },
};
static const WSide sd[] = {
    { 1830, 2420, BR_SIDE_WATER, BR_SIDE_WATER },        /* the river at the lift bridge */
    { 2420, 2660, BR_SIDE_WATER, BR_SIDE_CITY },         /* the riverside promenade */
    { 5190, 5800, BR_SIDE_WATER, BR_SIDE_WATER },        /* the cable-stayed bridge */
    { 6100, 6640, BR_SIDE_WATER, BR_SIDE_WATER },        /* the steel arch bridge */
};
static const WProfile prof[] = {
    /* 0 avenue under the rail: 3 + 3, kerbed median, pavements */
    { 3, 3, 3.5f, 4.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 1 glass canyon boulevard: wider median with planters, lay-bys */
    { 3, 3, 3.4f, 5.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.5f, 3.5f, 0, 0, 0 },
    /* 2 plaza street: parking lanes both sides */
    { 2, 2, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.2f, 3.2f, 2.3f, 2.3f, PF_PARKED },
    /* 3 bridge deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 4 riverside: the quay on the left */
    { 3, 2, 3.5f, 0, MED_DOUBLE, EDGE_WATER, EDGE_KERB, 3.0f, 3.5f, 0, 0, 0 },
    /* 5 park tunnel */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 6 expressway: barrier-divided 3 + 3 */
    { 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 7 the slip road (one way, two lanes) */
    { 0, 2, 3.5f, 0, MED_NONE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, PF_NOARROWS },
    /* 8 cross street */
    { 2, 2, 3.2f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_NOARROWS },
    /* 9 stadium forecourt: wide pavements */
    { 3, 3, 3.6f, 4.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 5.5f, 5.5f, 0, 0, 0 },
    /* 10 neon strip: wide pavements, the shop rows come right up to them */
    { 2, 2, 3.5f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 4.0f, 4.0f, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 560, 1, 70 }, { 1180, 0, 60 }, { 1340, 2, 50 }, { 1680, 4, 60 }, { 2030, 3, 40 }, { 2275, 4, 50 }, { 2660, 9, 70 },
    { 3300, 6, 80 }, { 4440, 5, 40 }, { 5200, 0, 50 }, { 5270, 3, 40 }, { 5700, 1, 60 }, { 6190, 3, 40 }, { 6550, 10, 60 },
};
static const WKnotF fk_offs[] = { { 0.12f, 9.0f }, { 0.5f, 22.0f }, { 0.88f, 9.0f } };
static const WBranch br[] = { { 4720, 5010, 7, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, BR_TF_TUNNEL, 1, 0 } };
static const WJunc sk_jn[] = { { 820, 90.0f, 8, 220.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 4157, 450 } };
static const WKitSec kit[] = {
    { 560, 1100, KIT_BOULEVARD }, { 1380, 1640, KIT_TOWN }, { 2670, 3290, KIT_BOULEVARD }, { 5710, 6190, KIT_BOULEVARD }, { 6560, 7050, KIT_TOWN },
};
static const WOver ov[] = {
    { 44, 70, OV_RAIL }, { 200, 226, OV_RAIL }, { 320, 324, OV_GANTRY }, { 1010, 1036, OV_RAIL },
    { 2062, 2090, OV_TRUSS }, { 2228, 2256, OV_TRUSS },
    { 2820, 2866, OV_CANOPY },
    { 3400, 3404, OV_GANTRY }, { 3560, 3564, OV_GANTRY }, { 3735, 3761, OV_RAIL },
    { 5740, 5743, OV_FOOTBRIDGE }, { 6660, 6663, OV_FOOTBRIDGE },
    { 6860, 6886, OV_RAIL },
};
static const WRoute routes[] = { { "park cut", ROUTE_RANGE_LOOP, 4350, 260, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7058, KP_LAMP_DOUBLE, RS_BOTH, 40, 0.9f, 0, 0, 0, 10.0f, 10.0f, 0, 0),

    /* ---- Rail Yard Row 0..360: brick lofts left, glass towers right, planters and columns in the median */
    RULE(8, 350, KP_TOWER, RS_RIGHT, 38, 8.0f, 3, 1.0f, 0.05f, 12, 22, -1, 0),
    RULE(8, 350, KP_TERRACE, RS_LEFT, 26, 5.5f, 0, 0.5f, 0.08f, 4, 6, 1, 0),
    RULE(60, 350, KP_WAREHOUSE, RS_LEFT, 120, 4.0f, 4, 1.0f, 0.0f, 9, 12, -1, 0),
    RULE(8, 350, KP_PLANTER, RS_MEDIAN, 15, 0, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(8, 350, KP_HOARDING, RS_RIGHT, 70, 1.5f, 4, 0, 0.2f, 3.0f, 3.0f, -1, 0),
    RULE(8, 350, KP_BROAD, RS_LEFT, 18, -2.0f, 2, 0.3f, 0.25f, 0.9f, 1.15f, -1, 0),
    RULE(8, 350, KP_BIN, RS_BOTH, 60, -1.2f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(8, 350, KP_BUSSTOP, RS_RIGHT, 150, -1.5f, 0, 0, 0, 0, 0, 1, 0),
    RULE(8, 350, KP_PARKDECK, RS_RIGHT, 190, 36.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(8, 350, KP_FLAGS, RS_BOTH, 26, 0.5f, 1, 0, 0.3f, 7, 8, -1, 0),

    /* ---- approach to the crossing 360..540 and the avenue under the expressway: nothing tall within the footprint of the other road */
    RULE(360, 405, KP_TERRACE, RS_LEFT, 26, 5.5f, 0, 0.5f, 0.0f, 4, 5, 1, 0),
    RULE(360, 405, KP_SHOPROW, RS_RIGHT, 29, 3.0f, 0, 0.4f, 0.0f, 3, 4, -1, 0),
    RULE(500, 545, KP_TERRACE, RS_LEFT, 26, 5.5f, 0, 0.5f, 0.0f, 4, 5, 1, 0),
    RULE(500, 545, KP_SHOPROW, RS_RIGHT, 29, 3.0f, 0, 0.4f, 0.0f, 3, 4, -1, 0),

    /* ---- Glass Canyon 560..1108: towers on both sides, podium lights between, planters in the median */
    RULE(560, 1108, KP_TOWER, RS_RIGHT, 34, 7.0f, 3, 1.5f, 0.0f, 20, 44, -1, 0),
    RULE(560, 1108, KP_TOWER, RS_LEFT, 38, 7.0f, 3, 1.5f, 0.0f, 20, 42, -1, 0),
    RULE(560, 1108, KP_HOTEL, RS_LEFT, 150, 12.0f, 0, 0, 0.0f, 10, 12, 1, 0),
    RULE(560, 1108, KP_PLANTER, RS_MEDIAN, 14, 0, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(560, 1108, KP_HOARDING, RS_BOTH, 90, 1.5f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(560, 1108, KP_BROAD, RS_BOTH, 16, -2.2f, 2, 0.3f, 0.2f, 0.9f, 1.15f, -1, 0),
    RULE(560, 1108, KP_BENCH, RS_BOTH, 44, -1.4f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(560, 1108, KP_FLAGS, RS_BOTH, 30, 0.5f, 1, 0, 0.2f, 8, 9, -1, 0),
    RULE(560, 1108, KP_BUSSTOP, RS_BOTH, 190, -1.5f, 0, 0, 0, 0, 0, 1, 0),

    /* ---- Canal Row 1108..1367: mid-rise offices and bars, then the plaza chicane */
    RULE(1108, 1370, KP_SHOPROW, RS_BOTH, 29, 3.0f, 0, 0.4f, 0.04f, 4, 6, -1, 0),
    RULE(1108, 1370, KP_TOWER, RS_BOTH, 44, 24.0f, 3, 1.0f, 0.1f, 14, 24, -1, 0),
    RULE(1108, 1370, KP_BROAD, RS_BOTH, 14, -2.0f, 2, 0.3f, 0.2f, 0.9f, 1.2f, -1, 0),
    RULE(1108, 1370, KP_HOARDING, RS_RIGHT, 80, 1.5f, 4, 0, 0.2f, 3.0f, 3.0f, -1, 0),

    /* ---- Plaza Chicane 1370..1650: shop rows tight to the street, planters on the pavement, kiosks and benches */
    RULE(1370, 1660, KP_SHOPROW, RS_BOTH, 29, 2.0f, 0, 0.2f, 0.0f, 4, 7, -1, 0),
    RULE(1370, 1660, KP_PLANTER, RS_BOTH, 10, -1.6f, 1, 0.2f, 0.15f, 0, 0, 0, 0),
    RULE(1370, 1660, KP_BENCH, RS_BOTH, 30, -0.9f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(1370, 1660, KP_KIOSK, RS_ALT, 70, -0.3f, 3, 0, 0.1f, 0, 0, -1, 0),
    RULE(1370, 1660, KP_BOLLARDS, RS_BOTH, 18, -0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(1370, 1660, KP_FLAGS, RS_BOTH, 18, 0.6f, 1, 0, 0.2f, 7, 8, -1, 0),
    RULE(1370, 1660, KP_BROAD, RS_BOTH, 22, -2.4f, 2, 0.3f, 0.3f, 0.9f, 1.2f, -1, 0),
    RULE(1370, 1660, KP_TOWER, RS_BOTH, 80, 26.0f, 3, 1.0f, 0.0f, 18, 28, -1, 0),

    /* ---- Harbour Bend 1660..2040: the river on both sides, hotels and offices on the quay, boats, cranes */
    RULE(1660, 1830, KP_HOTEL, RS_RIGHT, 52, 14.0f, 0, 0, 0.0f, 7, 9, 1, 0),
    RULE(1660, 1830, KP_TOWER, RS_LEFT, 36, 8.0f, 3, 1.0f, 0.1f, 14, 26, -1, 0),
    RULE(1660, 2040, KP_BROAD, RS_RIGHT, 16, -2.2f, 2, 0.3f, 0.2f, 0.9f, 1.15f, -1, 0),
    RULE(1830, 2040, KP_BOAT, RS_BOTH, 26, 10.0f, 5, 6.0f, 0.1f, 0.9f, 1.6f, -1, RF_WATER),
    RULE(1830, 2040, KP_PIER, RS_BOTH, 90, 3.9f, 6, 0, 0.1f, 22, 28, 0, RF_WATER),
    RULE(1830, 2040, KP_BOLLARDS, RS_BOTH, 20, -0.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(1830, 2040, KP_LIGHTTOWER, RS_BOTH, 90, 2.0f, 4, 0, 0.0f, 18, 22, 0, RF_ANYSIDE),
    RULE(1830, 2040, KP_BUOY, RS_BOTH, 34, 18.0f, 6, 8.0f, 0.2f, 1.0f, 1.4f, 0, RF_WATER),

    /* ---- Lift Bridge 2050..2260: a ship under the lift span, boats, lamp towers, flags on the deck */
    RULE(2040, 2270, KP_BOAT, RS_BOTH, 30, 14.0f, 6, 6.0f, 0.2f, 0.9f, 1.8f, -1, RF_WATER),
    RULE(2040, 2270, KP_SHIP, RS_LEFT, 300, 40.0f, 10, 0, 0.0f, 80, 100, 0, RF_WATER),
    RULE(2040, 2270, KP_BUOY, RS_BOTH, 32, 12.0f, 4, 3.0f, 0.2f, 1.0f, 1.4f, 0, RF_WATER),
    RULE(2056, 2260, KP_FLAGS, RS_BOTH, 22, 0, 0, 0, 0.2f, 7, 7, -1, RF_DECK),
    RULE(2056, 2260, KP_LIGHTTOWER, RS_BOTH, 120, 0.2f, 0, 0, 0.0f, 26, 30, 0, RF_DECK),

    /* ---- Riverside promenade 2267..2660: hotels and a ferris wheel on the right, quay and boats on the left */
    RULE(2270, 2420, KP_BOAT, RS_BOTH, 30, 12.0f, 6, 6.0f, 0.2f, 0.9f, 1.8f, -1, RF_WATER),
    RULE(2420, 2660, KP_BOAT, RS_LEFT, 30, 12.0f, 6, 6.0f, 0.2f, 0.9f, 1.8f, -1, RF_WATER),
    RULE(2420, 2660, KP_PIER, RS_LEFT, 100, 3.9f, 6, 0, 0.1f, 22, 28, 0, RF_WATER),
    RULE(2270, 2660, KP_HOTEL, RS_RIGHT, 60, 14.0f, 0, 0, 0.1f, 6, 9, -1, 0),
    RULE(2270, 2660, KP_TOWER, RS_RIGHT, 80, 38.0f, 3, 2.0f, 0.0f, 20, 34, -1, 0),
    RULE(2270, 2660, KP_BROAD, RS_RIGHT, 16, -2.2f, 2, 0.3f, 0.2f, 0.9f, 1.15f, -1, 0),
    RULE(2420, 2660, KP_BROAD, RS_LEFT, 18, -2.6f, 2, 0.3f, 0.2f, 0.9f, 1.15f, -1, 0),
    RULE(2270, 2660, KP_BOLLARDS, RS_LEFT, 18, -0.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(2420, 2660, KP_BENCH, RS_LEFT, 40, -1.4f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(2440, 2660, KP_FERRIS, RS_RIGHT, 260, 42.0f, 4, 0, 0.0f, 22, 22, 0, 0),
    RULE(2270, 2660, KP_BUOY, RS_LEFT, 40, 18.0f, 6, 6.0f, 0.2f, 1.0f, 1.4f, 0, RF_WATER),

    /* ---- Stadium Forecourt 2660..3290: stands, floodlight masts, car decks, banners */
    RULE(2680, 3290, KP_GRANDSTAND, RS_RIGHT, 52, 14.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(2680, 3290, KP_PARKDECK, RS_LEFT, 66, 12.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(2670, 3290, KP_LIGHTTOWER, RS_BOTH, 70, 3.0f, 4, 0, 0.0f, 32, 38, 0, 0),
    RULE(2670, 3290, KP_FLAGS, RS_BOTH, 16, 0.5f, 1, 0, 0.1f, 8, 9, -1, 0),
    RULE(2670, 3290, KP_BROAD, RS_BOTH, 18, -2.4f, 2, 0.3f, 0.3f, 0.9f, 1.2f, -1, 0),
    RULE(2670, 3290, KP_KIOSK, RS_BOTH, 90, -0.4f, 3, 0, 0.2f, 0, 0, -1, 0),
    RULE(2670, 3290, KP_HOARDING, RS_BOTH, 60, 1.5f, 3, 0, 0.2f, 3.6f, 3.6f, -1, 0),
    RULE(2670, 3290, KP_TOWER, RS_RIGHT, 64, 40.0f, 3, 3.0f, 0.0f, 16, 30, -1, 0),
    RULE(2670, 3290, KP_PLANTER, RS_MEDIAN, 16, 0, 1, 0, 0.1f, 0, 0, 0, 0),

    /* ---- Expressway ramp 3290..3960: towers and car decks behind a noise fence, gantries, a rail deck overhead */
    RULE(3300, 3950, KP_TOWER, RS_BOTH, 40, 11.0f, 3, 2.0f, 0.05f, 16, 36, -1, 0),
    RULE(3300, 3950, KP_PARKDECK, RS_BOTH, 170, 22.0f, 10, 0, 0.0f, 0, 0, 0, 0),
    RULE(3300, 3950, KP_FENCE, RS_BOTH, 16, 1.2f, 0, 0, 0.0f, 16, 16, 0, 0),
    RULE(3300, 3950, KP_HOARDING, RS_BOTH, 110, 2.5f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(3300, 3950, KP_LIGHTTOWER, RS_BOTH, 130, 4.0f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(3300, 3950, KP_CONES, RS_RIGHT, 160, 0.4f, 6, 0.2f, 0.0f, 0, 0, 0, 0),

    /* ---- Stacked Expressway 3960..4400: the city below and beside the deck (no ground under a viaduct: ANYSIDE) */
    RULE(3960, 4400, KP_TOWER, RS_BOTH, 46, 26.0f, 3, 3.0f, 0.0f, 10, 22, -1, RF_ANYSIDE),
    RULE(3960, 4400, KP_SHOPROW, RS_BOTH, 52, 12.0f, 3, 2.0f, 0.1f, 3, 5, -1, RF_ANYSIDE),
    RULE(3960, 4400, KP_LIGHTTOWER, RS_BOTH, 110, 1.0f, 4, 0, 0.0f, 24, 30, 0, RF_DECK),
    RULE(3960, 4400, KP_FLAGS, RS_BOTH, 60, 0.2f, 0, 0, 0.0f, 7, 8, -1, RF_DECK),
    RULE(4400, 4470, KP_TOWER, RS_BOTH, 40, 12.0f, 2, 1.0f, 0.0f, 12, 20, -1, 0),

    /* ---- Park Edge 5180..5270: trees, a bench, the park gate */
    RULE(5190, 5275, KP_BROAD, RS_BOTH, 12, 3.0f, 2, 1.5f, 0.1f, 1.1f, 1.4f, -1, 0),
    RULE(5190, 5275, KP_BUSH, RS_BOTH, 10, 2.0f, 2, 0.5f, 0.1f, 1.0f, 1.3f, 0, 0),
    RULE(5190, 5275, KP_BENCH, RS_BOTH, 30, 3.0f, 2, 0.5f, 0.2f, 0, 0, 0, 0),

    /* ---- Cable-stayed bridge 5270..5690: boats, a tower block skyline on the quays, buoys */
    RULE(5190, 5800, KP_BOAT, RS_BOTH, 28, 14.0f, 6, 6.0f, 0.2f, 0.9f, 1.8f, -1, RF_WATER),
    RULE(5270, 5800, KP_SHIP, RS_RIGHT, 340, 44.0f, 10, 0, 0.0f, 80, 100, 0, RF_WATER),
    RULE(5190, 5800, KP_BUOY, RS_BOTH, 34, 14.0f, 6, 6.0f, 0.2f, 1.0f, 1.4f, 0, RF_WATER),
    RULE(5190, 5800, KP_PIER, RS_BOTH, 120, 3.9f, 6, 0, 0.2f, 22, 28, 0, RF_WATER),
    RULE(5280, 5690, KP_FLAGS, RS_BOTH, 26, 0, 0, 0, 0.2f, 7, 7, -1, RF_DECK),

    /* ---- Finance Bay 5700..6190: the tower cluster, planter rows, skybridges overhead */
    RULE(5800, 6190, KP_TOWER, RS_BOTH, 34, 8.0f, 3, 1.5f, 0.0f, 24, 46, -1, 0),
    RULE(5800, 6190, KP_HOTEL, RS_RIGHT, 150, 20.0f, 0, 0, 0.0f, 12, 14, 1, 0),
    RULE(5800, 6190, KP_PLANTER, RS_MEDIAN, 14, 0, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(5800, 6190, KP_BROAD, RS_BOTH, 16, -2.2f, 2, 0.3f, 0.2f, 0.9f, 1.15f, -1, 0),
    RULE(5800, 6190, KP_HOARDING, RS_BOTH, 90, 1.5f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(5800, 6190, KP_FLAGS, RS_BOTH, 28, 0.5f, 1, 0, 0.2f, 8, 9, -1, 0),

    /* ---- Steel arch bridge 6200..6540: arch ribs on both sides of the deck, boats below */
    RULE(6205, 6540, KP_ARCHRIB, RS_BOTH, 112, 0, 0, 0, 0.0f, 112, 112, 0, RF_DECK),
    RULE(6100, 6640, KP_BOAT, RS_BOTH, 28, 14.0f, 6, 6.0f, 0.2f, 0.9f, 1.8f, -1, RF_WATER),
    RULE(6100, 6640, KP_BUOY, RS_BOTH, 36, 14.0f, 6, 6.0f, 0.2f, 1.0f, 1.4f, 0, RF_WATER),
    RULE(6100, 6640, KP_PIER, RS_LEFT, 120, 3.9f, 6, 0, 0.2f, 22, 28, 0, RF_WATER),
    RULE(6100, 6640, KP_CRANE, RS_RIGHT, 220, 46.0f, 12, 6.0f, 0.0f, 24, 30, 0, RF_WATER | RF_ANYSIDE),

    /* ---- Neon Strip 6556..7058 and the run to the line: shop rows with neon and awnings, banners */
    RULE(6640, 7058, KP_SHOPROW, RS_BOTH, 29, 2.5f, 0, 0.3f, 0.03f, 4, 6, -1, 0),
    RULE(6640, 7058, KP_TOWER, RS_RIGHT, 70, 36.0f, 3, 2.0f, 0.0f, 16, 28, -1, 0),
    RULE(6640, 7058, KP_HOARDING, RS_BOTH, 60, -0.2f, 3, 0, 0.2f, 3.6f, 3.6f, -1, 0),
    RULE(6640, 7058, KP_BROAD, RS_BOTH, 18, -2.4f, 2, 0.3f, 0.25f, 0.9f, 1.15f, -1, 0),
    RULE(6640, 7058, KP_FLAGS, RS_BOTH, 20, 0.6f, 1, 0, 0.2f, 7, 8, -1, 0),
    RULE(6640, 7058, KP_BIN, RS_BOTH, 60, -1.2f, 4, 0, 0.2f, 0, 0, 0, 0),
};

/* the twisted tower: two towers turned against each other, a light ring round the crown (a ferris ring, lit) */
static const WLandmark landmarks[] = {
    { KP_TOWER, 940.0f, -210.0f, 1.0f, 0.0f, 52.0f, 0, 0 },
    { KP_TOWER, 940.0f, -210.0f, 1.0f, 38.0f, 46.0f, 0, 0 },
    { KP_FERRIS, 940.0f, -210.0f, 1.0f, 90.0f, 34.0f, 100.0f, 0 },
};

const WLoc LOC_skyline_loop = {
    .id = "skyline-loop", .name = "Skyline Loop", .region = BR_REGION_CITY, .built = 1,
    .track = {
        .id = "skyline-loop", .region = BR_REGION_CITY, .theme = 2, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof kn / sizeof kn[0]), .kn = kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = sk_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.035f, .traffic_per_10s = 4.0f, .lap_estimate = 124.0f,
    },
    .theme = {
        .sky_zen = { 0x05, 0x08, 0x20, 255 }, .sky_mid = { 0x1C, 0x1A, 0x52, 255 }, .sky_hor = { 0x7A, 0x2E, 0x7C, 255 },
        .fog = { 0x2C, 0x1E, 0x52, 255 }, .fog0 = 90, .fog1 = 470,
        .key_dir = { 0.45f, 0.55f, -0.70f }, .key = { 0x70, 0x80, 0xC8, 255 }, .amb_up = { 0x52, 0x5C, 0xA8, 255 }, .amb_dn = { 0x30, 0x2C, 0x58, 255 },
        .tun_key = { 0x60, 0x68, 0x80, 255 }, .tun_up = { 0xA8, 0xC4, 0xE8, 255 }, .tun_dn = { 0x70, 0x80, 0xA0, 255 }, .tun_fog = { 0x14, 0x1A, 0x2C, 255 },
        .base = 0.50f, .base_tint = { 0xC0, 0xCC, 0xFA, 255 }, .lamp_col = { 0xFF, 0xC0, 0x78, 255 }, .lamp_mode = 1, .lamp_sp = 30,
        .stars = 0, .orb_dir = { 0.45f, 0.55f, -0.70f }, .orb_col = { 0xD8, 0xE0, 0xFF, 255 }, .orb_glow = { 0x80, 0x90, 0xE0, 255 }, .orb_size = 0,
        .backdrop = 1, .ridge_tint = { 0x4C, 0x5C, 0xAE, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 170,
        .wet = 0.85f, .weather = WW_RAIN, .weather_amt = 0.7f,
        .tun_pitch = 9.0f, .tun_amp = 0.5f, .tun_wall = { 190, 220, 255, 255 },
        .haze = { 0x4A, 0x3A, 0x7A, 255 },
    },
    .pal = {
        .wall = { 0x7A8CA8, 0x6C6A8A, 0x7C3E3A, 0x8A92A0 }, .roof = { 0x4A3C5A, 0x56606E }, .trim = 0xC8D4E8,
        .glass = { 0x2E6EA8, 0x14264A }, .lit = { 0xFFCE78, 0x9EE4FF },
        .neon = { 0xFF3AB8, 0x30E4FF, 0xFFB020, 0xA060FF }, .awning = { 0x1E8A9E, 0xC03A8A, 0x30344E, 0xE8A020 },
        .paint = { 0x5A708E, 0xC03A32, 0x2C6AA8, 0xE8E4D8 }, .leaf = { 0x143C3A, 0x1F6A4C, 0x3C9A66 },
        .bark = 0x4A3A2E, .rock = 0x6A6C7A, .sand = 0x9A9484, .water0 = 0x0C2850, .water1 = 0x2468A0, .accent = 0xFF7A18,
        .lit_frac = 0.74f, .dusk = 0.92f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .paint = iron_paint_skyline,
    .link_out = { 3290, 5240 }, .link_in = { 0, 1100 },
    .landmark_name = "the twisted tower",
};

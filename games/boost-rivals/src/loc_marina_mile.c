/* loc_marina_mile.c - MARINA MILE, Sunward Coast.  The first complete location of the world pipeline and the worked example for the
 * other fourteen.  Dusk over a resort harbour: stucco hotels and palms, trams on a boulevard, a neon arcade, a causeway between
 * boat pontoons, a swing bridge, a lighthouse headland, an old-town tunnel, back streets with a shortcut, and a dockside viaduct that
 * flies over the road you will drive a minute later.
 *
 * SHAPE: a figure eight, 7,548 m.  Lobe A (clockwise, north east): promenade, plaza bend, boulevard, arcade, causeway, swing bridge,
 * lighthouse corner.  The crossing: the dockside VIADUCT (s = 4,453, 10.5 m up) passes over the back streets (s = 7,110).  Lobe B
 * (counter-clockwise, south west): dockside, cliff road, tunnel, back streets with a fork.  Route 1 "Cliff loop" is lobe B alone.
 * The turtle path below was solved numerically so that it closes (see the README: "closing a loop").
 *
 *   s       set piece                                                          cross-section
 *   0       start line, Sol Promenade, 3 + 3 with a tram median, quay on the left     0
 *   60      lane gantry;  250 hotel with porte-cochere;  380 footbridge;  520 tram level crossing (junction, signals)
 *   720     Fountain Circle: a 90 degree plaza bend with planters and palms            1
 *   877     boulevard (3 + 3, tree median), towers
 *   1163    Terrace Lane, a gentle S-bend between terraced houses and cypresses        2
 *   1461    Neon Arcade: narrow 2 + 2 street, shop rows, awnings, neon, parked cars    3
 *   1828    Hotel Corner: towers and a petrol canopy                                   1
 *   2032    Marina Causeway: water both sides, pontoons, boats, a crane far off        4
 *   2870    Swing Bridge: truss over a raised deck (viaduct piers)                     5 (4 either side)
 *   3087    Lighthouse Point: sea left, rocks and beach grass right; the lighthouse stands on its islet 230 m off
 *   3322    Dockside: containers, warehouses, cranes; harbour on the left               11
 *   4290    Dockside Viaduct: elevated 3 + 3, flies over the back streets at s = 4,453 9
 *   4990    Cliff Road: sea on the right (cliff), hillside villas on the left, cypresses 6
 *   5920    Old Town Tunnel, 340 m with an amber lamp rhythm                           7
 *   6494    Back Streets: terraces, a fork (6,600 to 7,000) as a one-way shortcut      2 (branch: 8)
 *   7110    the road under the viaduct, then the promenade again to the start line     0
 *
 * KIT CHANGES per lap (the rule table swaps props section by section): promenade, plaza, boulevard towers, terraces, arcade, hotel
 * corner, causeway marina, headland, dockside, cliff, old town: eleven different roadsides.  Textures: one set for the lap. */
#include "loc.h"

static const TCmd path[] = {
    T_STRAIGHT(519.5f), T_ARC(260.0f, 22.0f), T_ARC(150.0f, 30.0f), T_ARC(100.0f, 38.0f), T_STRAIGHT(200.0f), T_ARC(250.0f, -25.0f),
    T_STRAIGHT(80.0f), T_ARC(250.0f, 25.0f), T_STRAIGHT(330.0f), T_ARC(380.0f, 90.0f), T_STRAIGHT(135.9f), T_ARC(300.0f, -28.0f),
    T_STRAIGHT(90.0f), T_ARC(300.0f, 28.0f), T_STRAIGHT(105.9f), T_ARC(420.0f, 30.0f), T_ARC(230.0f, 30.0f), T_ARC(130.0f, 30.0f),
    T_STRAIGHT(731.2f), T_ARC(450.0f, -14.0f), T_ARC(450.0f, 14.0f), T_STRAIGHT(761.2f), T_ARC(220.0f, -50.0f),
    T_ARC(120.0f, -40.0f), T_STRAIGHT(192.6f), T_ARC(320.0f, 22.0f), T_ARC(320.0f, -22.0f), T_STRAIGHT(222.6f),
    T_ARC(135.0f, -90.0f), T_STRAIGHT(370.0f), T_ARC(150.0f, -60.0f), T_ARC(150.0f, -30.0f), T_STRAIGHT(380.0f),
    T_ARC(170.0f, 32.0f), T_STRAIGHT(35.0f), T_ARC(170.0f, -32.0f), T_STRAIGHT(746.3f),
    T_END
};

static const WKnot m_kn[] = {
    { 0, 4.0f, 0 }, { 1620, 4.0f, 0 }, { 1780, 6.5f, 0 }, { 1960, 9.5f, 0 }, { 2060, 9.5f, 0 }, { 2150, 6.0f, 0 }, { 2260, 3.4f, 0 },
    { 2429, 2.8f, 0 }, { 2590, 3.0f, 0 }, { 2650, 5.5f, 0 }, { 2690, 7.4f, 0 }, { 2760, 7.4f, 0 }, { 2800, 5.5f, 0 }, { 2850, 3.2f, 0 },
    { 3142, 3.4f, 0 }, { 4114, 3.4f, 0 }, { 4278, 6.0f, 0 }, { 4380, 9.8f, 0 },
    { 4453, 10.5f, 0 }, { 4540, 9.8f, 0 }, { 4648, 6.0f, 0 }, { 4775, 3.6f, 0 }, { 4935, 3.6f, 0 }, { 5211, 4.0f, 0 }, { 5575, 14.0f, 0 },
    { 5793, 19.0f, 0 }, { 6050, 22.0f, 0 }, { 6280, 22.0f, 0 }, { 6489, 19.0f, 0 }, { 6689, 11.0f, 0 }, { 6960, 6.0f, 0 }, { 7289, 4.0f, 0 },
    { 7500, 3.0f, 0 }, { 7734, 3.2f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 2640, 2810 }, { BR_TF_VIADUCT, 2640, 2810 },
    { BR_TF_BRIDGE, 4330, 4580 }, { BR_TF_VIADUCT, 4330, 4580 },
    { BR_TF_TUNNEL, 6100, 6440 },
};
static const WSide sd[] = {
    { 0, 764, BR_SIDE_WATER, BR_SIDE_CITY },             /* the promenade: quay and harbour on the left */
    { 2189, 2814, BR_SIDE_WATER, BR_SIDE_WATER },        /* the causeway: water both sides */
    { 2814, 3223, BR_SIDE_WATER, BR_SIDE_FLAT },         /* lighthouse point: sea left, beach grass right */
    { 3223, 4290, BR_SIDE_WATER, BR_SIDE_CITY },         /* dockside: harbour left, yards right */
    { 4640, 4935, BR_SIDE_WATER, BR_SIDE_CITY },
    { 4935, 6100, BR_SIDE_HILL, BR_SIDE_CLIFF },         /* cliff road: hillside left, sea on the right */
    { 6440, 6776, BR_SIDE_HILL, BR_SIDE_CITY },
};
static const WProfile prof[] = {
    /* 0 promenade boulevard: 3 + 3, kerbed tram median (rails in the inner right lane, bus lane outside), 7 m promenade to the quay */
    { 3, 3, 3.4f, 6.0f, MED_KERB, EDGE_WATER, EDGE_KERB, 7.0f, 3.0f, 0, 0, PF_TRAM | PF_BUS },
    /* 1 boulevard with a tree median */
    { 3, 3, 3.4f, 5.0f, MED_TREES, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 2 terrace street */
    { 2, 2, 3.4f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 3 neon arcade: parked cars both sides */
    { 2, 2, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.2f, 3.2f, 2.4f, 2.4f, PF_PARKED },
    /* 4 causeway */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WATER, EDGE_WATER, 2.6f, 2.6f, 0, 0, 0 },
    /* 5 swing bridge deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 6 cliff road */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 7 tunnel */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 8 the fork's one-way road */
    { 0, 2, 3.4f, 0, MED_NONE, EDGE_KERB, EDGE_KERB, 2.6f, 2.6f, 0, 0, PF_NOARROWS },
    /* 9 the elevated dual carriageway */
    { 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 10 the tram cross street */
    { 2, 2, 3.2f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_TRAM | PF_NOARROWS },
    /* 11 dockside road */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WATER, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 520, 1, 70 }, { 964, 2, 60 }, { 1262, 3, 60 }, { 1592, 1, 60 }, { 2206, 4, 70 }, { 2630, 5, 40 }, { 2820, 4, 40 },
    { 3142, 11, 70 }, { 4290, 9, 60 }, { 4640, 11, 60 }, { 4935, 6, 70 }, { 6050, 7, 60 }, { 6493, 6, 60 }, { 6689, 2, 70 }, { 7734, 0, 70 },
};
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 36.0f }, { 0.88f, 10.0f } };
static const WBranch br[] = { { 6715, 7045, 8, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc m_jn[] = { { 375, 90.0f, 10, 220.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 4453, 7500 } };
static const WKitSec kit[] = {
    { 764, 964, KIT_BOULEVARD }, { 964, 1592, KIT_TOWN }, { 1592, 2189, KIT_BOULEVARD }, { 5212, 6100, KIT_COAST }, { 6689, 7734, KIT_TOWN },
};
static const WOver ov[] = {
    { 43, 46, OV_GANTRY }, { 274, 277, OV_FOOTBRIDGE }, { 1477, 1481, OV_FOOTBRIDGE }, { 1920, 2014, OV_CANOPY }, { 2655, 2795, OV_TRUSS },
    { 3598, 3603, OV_GANTRY }, { 5450, 5455, OV_GANTRY }, { 7330, 7344, OV_RAIL },
};
static const WRoute routes[] = { { "cliff loop", ROUTE_RANGE_LOOP, 4660, 7340, 150.0f } };

/* ---------------------------------------------------------------- the roadside: which prop where.  RULE(s0, s1, prop, side, spacing,
 * setback, jit_s, jit_o, skip, p0, p1, var, flags).  Side: RS_LEFT / RS_RIGHT / RS_BOTH / RS_ALT / RS_MEDIAN (SOURCE frame: the route
 * may run reversed, the kit mirrors them).  Setback is metres beyond the barrier line; negative = on the pavement inside it. */
#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    /* the lamps: style only (positions come from the theme's lamp table) */
    RULE(0, 8041, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Sol Promenade 0..720: quay left, hotels and shop rows right, tram median */
    RULE(7, 173, KP_TOWER, RS_RIGHT, 40, 9.0f, 3, 1.0f, 0.15f, 9, 14, -1, 0),
    RULE(178, 214, KP_HOTEL, RS_RIGHT, 52, 17.0f, 0, 0, 0, 7, 7, 1, 0),
    RULE(216, 520, KP_SHOPROW, RS_RIGHT, 29, 3.5f, 0, 0.4f, 0.08f, 3, 5, -1, 0),
    RULE(7, 520, KP_PALM, RS_LEFT, 17, -3.2f, 2, 0.6f, 0.12f, 1.0f, 1.3f, -1, 0),
    RULE(7, 520, KP_PALM, RS_RIGHT, 24, -1.3f, 3, 0.4f, 0.3f, 0.9f, 1.15f, -1, 0),
    RULE(14, 520, KP_BOLLARDS, RS_LEFT, 22, -0.4f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(29, 520, KP_BENCH, RS_LEFT, 36, -1.6f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(43, 520, KP_BIN, RS_LEFT, 54, -1.2f, 4, 0, 0.1f, 0, 0, 0, 0),
    RULE(22, 520, KP_BOAT, RS_LEFT, 36, 13.0f, 4, 5.0f, 0.25f, 0.9f, 1.4f, -1, RF_WATER),
    RULE(72, 520, KP_PIER, RS_LEFT, 120, 3.9f, 0, 0, 0.15f, 22, 28, 0, RF_WATER),
    RULE(22, 520, KP_CATENARY, RS_MEDIAN, 36, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(328, 343, KP_TRAMSTOP, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(440, 455, KP_TRAMSTOP, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(51, 216, KP_HOARDING, RS_RIGHT, 80, 1.2f, 4, 0, 0.3f, 2.5f, 2.5f, -1, 0),
    RULE(491, 766, KP_FLAGS, RS_BOTH, 16, 0.6f, 1, 0, 0.1f, 7, 8, -1, 0),
    RULE(0, 520, KP_PLANTER, RS_RIGHT, 21, -1.3f, 2, 0.1f, 0.5f, 0, 0, 0, 0),

    /* ---- Fountain Circle 720..877 and the boulevard 877..1163: planters, palms, towers */
    RULE(523, 766, KP_PALM, RS_LEFT, 12, -2.8f, 2, 0.5f, 0.1f, 1.1f, 1.4f, -1, 0),
    RULE(523, 766, KP_PLANTER, RS_RIGHT, 13, -1.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(523, 766, KP_UMBRELLAS, RS_RIGHT, 28, 5.0f, 2, 0.5f, 0.1f, 0, 0, -1, 0),
    RULE(523, 766, KP_KIOSK, RS_RIGHT, 70, 4.5f, 2, 0, 0.1f, 0, 0, -1, 0),
    RULE(551, 964, KP_TOWER, RS_RIGHT, 38, 8.0f, 3, 1.2f, 0.1f, 12, 20, -1, 0),
    RULE(780, 964, KP_TERRACE, RS_LEFT, 25, 4.0f, 0, 0.4f, 0.1f, 3, 4, -1, 0),
    RULE(766, 964, KP_BROAD, RS_BOTH, 18, -1.0f, 2, 0.4f, 0.25f, 0.9f, 1.2f, -1, 0),
    RULE(766, 964, KP_BUSSTOP, RS_RIGHT, 120, -1.5f, 0, 0, 0, 0, 0, 1, 0),

    /* ---- Terrace Lane 1163..1461: terraced houses, cypresses, hedges */
    RULE(964, 1262, KP_TERRACE, RS_BOTH, 25, 4.5f, 0, 0.5f, 0.08f, 2, 4, -1, 0),
    RULE(964, 1262, KP_CYPRESS, RS_BOTH, 14, 1.8f, 2, 0.6f, 0.3f, 0.9f, 1.3f, -1, 0),
    RULE(964, 1262, KP_HEDGE, RS_ALT, 10, 2.6f, 1, 0.2f, 0.4f, 8, 10, 0, 0),
    RULE(964, 1262, KP_PARKED, RS_ALT, 36, -1.0f, 3, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Neon Arcade 1461..1828: shop rows tight to the street, hoardings, awnings, kiosks */
    RULE(1262, 1592, KP_SHOPROW, RS_BOTH, 29, 1.2f, 0, 0.2f, 0.04f, 3, 5, -1, 0),
    RULE(1270, 1585, KP_HOARDING, RS_ALT, 60, -0.2f, 3, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(1270, 1585, KP_BIN, RS_BOTH, 50, -1.0f, 4, 0, 0.2f, 0, 0, 0, 0),

    /* ---- Hotel Corner 1828..2032: towers and a petrol canopy beyond */
    RULE(1598, 2189, KP_TOWER, RS_RIGHT, 40, 10.0f, 2, 1.0f, 0.0f, 16, 22, -1, 0),
    RULE(1598, 2189, KP_TERRACE, RS_LEFT, 25, 4.0f, 0, 0.4f, 0.1f, 4, 6, -1, 0),
    RULE(1598, 2189, KP_FLAGS, RS_LEFT, 14, 0.5f, 1, 0, 0.1f, 7, 9, -1, 0),
    RULE(1598, 2189, KP_BROAD, RS_RIGHT, 20, -0.8f, 2, 0.4f, 0.3f, 1.0f, 1.2f, -1, 0),

    /* ---- Marina Causeway 2032..3087: boats and pontoons both sides, reeds, a crane across the basin */
    RULE(2194, 2814, KP_BOAT, RS_BOTH, 26, 12.0f, 6, 8.0f, 0.2f, 0.8f, 1.7f, -1, RF_WATER),
    RULE(2194, 2814, KP_PIER, RS_BOTH, 90, 3.9f, 8, 0, 0.1f, 22, 30, 0, RF_WATER),
    RULE(2194, 2814, KP_BUOY, RS_BOTH, 30, 38.0f, 6, 12.0f, 0.3f, 1.0f, 1.5f, 0, RF_WATER),
    RULE(2194, 2814, KP_PALM, RS_ALT, 40, -1.2f, 4, 0.2f, 0.2f, 1.0f, 1.3f, -1, RF_ANYSIDE),
    RULE(2289, 2814, KP_CRANE, RS_RIGHT, 220, 46.0f, 12, 6.0f, 0.0f, 24, 30, 0, RF_WATER | RF_ANYSIDE),
    RULE(2194, 2814, KP_BOLLARDS, RS_BOTH, 28, -0.4f, 2, 0, 0.2f, 0, 0, 0, 0),

    /* ---- Swing Bridge 2870..3030: lamps and flags on the deck */
    RULE(2645, 2805, KP_FLAGS, RS_BOTH, 26, 0, 0, 0, 0.2f, 6, 6, -1, RF_DECK),

    /* ---- Lighthouse Point 3087..3380: rocks, beach grass, a few cypresses */
    RULE(2819, 3223, KP_ROCK, RS_BOTH, 14, 3.0f, 3, 1.5f, 0.2f, 0.8f, 1.8f, 0, 0),
    RULE(2819, 3223, KP_BUSH, RS_RIGHT, 9, 4.5f, 2, 2.0f, 0.3f, 0.8f, 1.2f, 0, 0),
    RULE(2819, 3223, KP_CYPRESS, RS_RIGHT, 24, 9.0f, 3, 2.0f, 0.3f, 1.0f, 1.4f, -1, 0),
    RULE(2819, 3223, KP_REEDS, RS_RIGHT, 12, 2.2f, 3, 0.6f, 0.2f, 1.0f, 1.5f, 0, 0),

    /* ---- Dockside 3380..4290 and 4640..4990: containers, warehouses, cranes, harbour on the left */
    RULE(3234, 4290, KP_WAREHOUSE, RS_RIGHT, 56, 8.0f, 4, 1.5f, 0.1f, 8, 11, -1, 0),
    RULE(3234, 4290, KP_CONTAINERS, RS_RIGHT, 24, 40.0f, 3, 4.0f, 0.3f, 0, 0, 0, 0),
    RULE(3234, 4290, KP_CRANE, RS_LEFT, 180, 14.0f, 10, 3.0f, 0.0f, 24, 30, 0, RF_WATER | RF_ANYSIDE),
    RULE(3234, 4290, KP_BOAT, RS_LEFT, 44, 16.0f, 5, 5.0f, 0.4f, 1.6f, 2.4f, -1, RF_WATER),
    RULE(3234, 4290, KP_FENCE, RS_RIGHT, 10, 1.0f, 0, 0, 0.0f, 8, 8, 0, 0),
    RULE(4640, 4935, KP_WAREHOUSE, RS_RIGHT, 56, 8.0f, 4, 1.5f, 0.1f, 8, 11, -1, 0),
    RULE(4640, 4935, KP_CONTAINERS, RS_RIGHT, 26, 38.0f, 3, 4.0f, 0.3f, 0, 0, 0, 0),
    RULE(4640, 4935, KP_BOAT, RS_LEFT, 44, 16.0f, 5, 5.0f, 0.4f, 1.6f, 2.4f, -1, RF_WATER),

    /* ---- Dockside Viaduct 4330..4580: yards below, silos beyond (ANYSIDE: no ground under a viaduct) */
    RULE(4300, 4620, KP_CONTAINERS, RS_BOTH, 30, 3.0f, 3, 2.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(4300, 4620, KP_WAREHOUSE, RS_RIGHT, 60, 16.0f, 4, 1.0f, 0.2f, 8, 10, -1, RF_ANYSIDE),

    /* ---- Cliff Road 4990..5920: sea on the right, hillside villas on the left, cypresses, rocks */
    RULE(4940, 6100, KP_VILLA, RS_LEFT, 44, 9.0f, 8, 3.0f, 0.2f, 0, 0, -1, 0),
    RULE(4940, 6100, KP_CYPRESS, RS_LEFT, 16, 4.0f, 3, 2.5f, 0.2f, 1.0f, 1.5f, -1, 0),
    RULE(4940, 6100, KP_BROAD, RS_LEFT, 28, 11.0f, 5, 3.0f, 0.3f, 1.0f, 1.3f, -1, 0),
    RULE(4940, 6100, KP_ROCK, RS_RIGHT, 20, 2.0f, 4, 1.0f, 0.3f, 1.0f, 1.8f, 0, 0),
    RULE(4940, 6100, KP_BUSH, RS_RIGHT, 14, 3.5f, 3, 1.0f, 0.4f, 0.8f, 1.2f, 0, 0),
    RULE(4940, 5450, KP_ROCKFACE, RS_LEFT, 40, 1.8f, 5, 0.5f, 0.3f, 1.0f, 1.4f, 0, 0),

    /* ---- Back Streets 6494..7548 (and a promenade run-in): terraces, cypresses, parked cars, a kiosk */
    RULE(6697, 8041, KP_TERRACE, RS_BOTH, 25, 4.2f, 0, 0.5f, 0.1f, 2, 4, -1, 0),
    RULE(6697, 8041, KP_CYPRESS, RS_BOTH, 18, 1.8f, 2, 0.5f, 0.35f, 0.9f, 1.3f, -1, 0),
    RULE(6697, 8041, KP_HEDGE, RS_ALT, 10, 2.6f, 1, 0.2f, 0.5f, 8, 10, 0, 0),
    RULE(7537, 8041, KP_TOWER, RS_RIGHT, 40, 10.0f, 3, 1.0f, 0.1f, 8, 12, -1, 0),
    RULE(7734, 8041, KP_PALM, RS_LEFT, 17, -3.2f, 2, 0.6f, 0.12f, 1.0f, 1.3f, -1, 0),
    RULE(7772, 8041, KP_SHOPROW, RS_RIGHT, 29, 3.5f, 0, 0.4f, 0.08f, 3, 5, -1, 0),
};

static const WLandmark landmarks[] = {
    { KP_LIGHTHOUSE, 2972.0f, -232.0f, 1.25f, 0.0f, 34.0f, -3.1f, 0 },
};

const WLoc LOC_marina_mile = {
    .id = "marina-mile", .name = "Marina Mile", .region = BR_REGION_COAST, .built = 1,
    .track = {
        .id = "marina-mile", .region = BR_REGION_COAST, .theme = 3, .traffic_class = 1,
        .nkn = (int)(sizeof m_kn / sizeof m_kn[0]), .kn = m_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = m_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.035f, .traffic_per_10s = 3.2f, .lap_estimate = 140.0f,
    },
    .theme = {
        .sky_zen = { 0x1B, 0x2A, 0x6E, 255 }, .sky_mid = { 0x8C, 0x4F, 0x8E, 255 }, .sky_hor = { 0xFF, 0x9C, 0x6E, 255 },
        .fog = { 0xC2, 0x7B, 0x86, 255 }, .fog0 = 150, .fog1 = 520,
        .key_dir = { -0.70f, 0.25f, -0.55f }, .key = { 0xFF, 0xA9, 0x7C, 255 }, .amb_up = { 0x7F, 0x72, 0xB0, 255 }, .amb_dn = { 0x5A, 0x44, 0x50, 255 },
        .tun_key = { 0x46, 0x3E, 0x30, 255 }, .tun_up = { 0x96, 0x7D, 0x5A, 255 }, .tun_dn = { 0x6E, 0x5A, 0x3E, 255 }, .tun_fog = { 0x28, 0x1E, 0x14, 255 },
        .base = 0.62f, .base_tint = { 0xFF, 0xDC, 0xD0, 255 }, .lamp_col = { 0xFF, 0xC6, 0x86, 255 }, .lamp_mode = 1, .lamp_sp = 34,
        .stars = 0, .orb_dir = { -0.70f, 0.25f, -0.55f }, .orb_col = { 0xFF, 0xC8, 0x90, 255 }, .orb_glow = { 0xFF, 0x8A, 0x5A, 255 }, .orb_size = 300,
        .backdrop = 1, .ridge_tint = { 0x8F, 0x5A, 0x84, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 120,
        .tun_pitch = 9.0f, .tun_amp = 0.55f, .tun_wall = { 255, 200, 140, 255 },
    },
    .pal = {
        .wall = { 0xE9C9A0, 0xF1A98C, 0xB8553A, 0xC9C4BC }, .roof = { 0xC0452F, 0x6F7B86 }, .trim = 0xF4EFE2,
        .glass = { 0x2C5C8E, 0x1A2D4E }, .lit = { 0xFFD27A, 0xBFE6FF },
        .neon = { 0xFF3FA8, 0x2FD8FF, 0xFFB020, 0x6CFF7A }, .awning = { 0xD8453A, 0x1FA79A, 0xF2E4C0, 0xF28A1E },
        .paint = { 0x5E7C94, 0xC0392B, 0xD4372F, 0xF0E6D2 }, .leaf = { 0x1F5A3A, 0x2F8A4A, 0x6FC060 },
        .bark = 0x6B4A32, .rock = 0x8A7F78, .sand = 0xE8D4A0, .water0 = 0x1F4F86, .water1 = 0x3C8FB8, .accent = 0x1FA79A,
        .lit_frac = 0.55f, .dusk = 0.5f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 1,
    .link_out = { 6689, 8041 }, .link_in = { 0, 964 },
    .landmark_name = "the lighthouse",
};

/* RELAYOUT_DONE */

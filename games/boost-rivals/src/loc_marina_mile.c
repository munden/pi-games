/* loc_marina_mile.c - MARINA MILE, Sunward Coast.  The first complete location of the world pipeline, the worked example for the
 * other fourteen and the quality bar of the pipeline (README: "Quality bar").  Dusk over a resort harbour: stucco hotels and palms,
 * trams on a boulevard, a neon arcade, a causeway between boat pontoons, a swing bridge, a lighthouse headland, a container dock, a
 * viaduct that flies over the road you will drive a minute later, a cliff road, an old-town tunnel and back streets with a shortcut.
 *
 * SHAPE: an irregular figure eight, 8,466 m, no straight longer than 1,100 m and no two bends alike.  The crossing is at about 75
 * degrees: the dockside VIADUCT (s = 4,655) passes over the back streets (s = 8,180).  Route 1 "Cliff loop" (s = 4,855 to 7,960,
 * closed by a 150 m connector) is the second lobe alone.  The turtle path was solved numerically so that it closes with free
 * crossing offsets (see the README: "closing a loop").
 *
 *   s       set piece
 *   0       start line, Sol Promenade: 3 + 3, tram median, quay and harbour on the left, hotel, footbridge, tram level crossing (s = 406)
 *   563     two long sweeping bends (R300, R170) into the boulevard (200 m, tree median, towers)
 *   1000    S1 (R250, -20 / +20 degrees) through Terrace Lane, a street of terraces with parking lanes (profile 12)
 *   1370    Neon Arcade: narrow street, shop rows, awnings, neon
 *   1595    the bay bend: R380, 95 degrees, a long accelerating curve with the bay on the outside, crest at s = 1,900
 *   2223    Marina Causeway (water both sides, pontoons, boats, a crane far off) with the swing bridge (s = 2,560 to 2,800) and S2
 *   2806    Lighthouse Point: sea left, rocks and beach grass right, the lighthouse on its islet (landmark s = 2,971)
 *   3255    Dockside: the SE corner tightens (R420, R230, R130), then 1,080 m of container yard, warehouses, gantry cranes, a ship
 *   4532    Dockside Viaduct (elevated, over the crossing at s = 4,655), then S3
 *   4842    the coast road: warehouses, yards, a long downhill to the cliffs
 *   5449    Cliff Road: hillside left, sea right; cliff S (+22 / -22), R150 -70 hairpin-like bend
 *   6460    Old Town Tunnel, 340 m (amber lamp rhythm)
 *   7060    Back Streets with a fork (7,060 to 7,390): the branch is a one-way shortcut; terraces, cypresses, hedges
 *   8180    under the viaduct, the chicane (+30, 35 m straight, -50), then the promenade again to the start line
 *
 * KIT CHANGES per lap (the rule table swaps props section by section): promenade, plaza, boulevard towers, terraces, arcade, bay,
 * causeway marina, headland, dockside, viaduct yard, cliff, old town: twelve different roadsides.  Textures: one set for the lap. */
#include "loc.h"
#include "kit_sunward.h"

static const TCmd path[] = {
    T_STRAIGHT(562.7f), T_ARC(300.0f, 28.0f), T_ARC(170.0f, 32.0f), T_STRAIGHT(200.0f), T_ARC(250.0f, -20.0f), T_STRAIGHT(80.0f),
    T_ARC(250.0f, 20.0f), T_STRAIGHT(330.0f), T_ARC(380.0f, 95.0f), T_STRAIGHT(156.8f), T_ARC(300.0f, 24.0f), T_STRAIGHT(90.0f),
    T_ARC(300.0f, -24.0f), T_STRAIGHT(84.5f), T_ARC(420.0f, 30.0f), T_ARC(230.0f, 35.0f), T_ARC(130.0f, 35.0f), T_STRAIGHT(1083.9f),
    T_ARC(450.0f, -14.0f), T_ARC(450.0f, 14.0f), T_STRAIGHT(904.1f), T_ARC(220.0f, -45.0f), T_ARC(130.0f, -35.0f),
    T_STRAIGHT(188.5f), T_ARC(320.0f, 22.0f), T_ARC(320.0f, -22.0f), T_STRAIGHT(124.7f), T_ARC(150.0f, -70.0f), T_STRAIGHT(370.0f),
    T_ARC(150.0f, -50.0f), T_ARC(150.0f, -35.0f), T_STRAIGHT(380.0f), T_ARC(170.0f, 30.0f), T_STRAIGHT(35.0f),
    T_ARC(170.0f, -50.0f), T_STRAIGHT(777.9f),
    T_END
};

static const WKnot m_kn[] = {
    { 0, 4.0f, 0 }, { 1620, 4.0f, 0 }, { 1780, 6.5f, 0 }, { 1960, 9.5f, 0 }, { 2060, 9.5f, 0 }, { 2150, 6.0f, 0 }, { 2260, 3.4f, 0 },
    { 2400, 2.8f, 0 }, { 2500, 3.0f, 0 }, { 2550, 5.5f, 0 }, { 2600, 7.4f, 0 }, { 2760, 7.4f, 0 }, { 2800, 5.5f, 0 }, { 2850, 3.2f, 0 },
    { 3154, 3.4f, 0 }, { 4286, 3.4f, 0 }, { 4478, 6.0f, 0 }, { 4582, 9.8f, 0 },
    { 4655, 10.5f, 0 }, { 4742, 9.8f, 0 }, { 4859, 6.0f, 0 }, { 5120, 3.6f, 0 }, { 5449, 3.6f, 0 }, { 5701, 4.0f, 0 }, { 6012, 14.0f, 0 },
    { 6198, 19.0f, 0 }, { 6417, 22.0f, 0 }, { 6640, 22.0f, 0 }, { 6846, 19.0f, 0 }, { 7036, 11.0f, 0 }, { 7419, 6.0f, 0 }, { 7883, 4.0f, 0 },
    { 8180, 3.0f, 0 }, { 8304, 3.2f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 2560, 2800 }, { BR_TF_VIADUCT, 2560, 2800 },
    { BR_TF_BRIDGE, 4532, 4782 }, { BR_TF_VIADUCT, 4532, 4782 },
    { BR_TF_TUNNEL, 6460, 6800 },
};
static const WSide sd[] = {
    { 0, 804, BR_SIDE_WATER, BR_SIDE_CITY },             /* the promenade: quay and harbour on the left */
    { 1780, 2219, BR_SIDE_WATER, BR_SIDE_CITY },         /* the bay bend: the bay on the outside of the curve */
    { 2219, 2802, BR_SIDE_WATER, BR_SIDE_WATER },        /* the causeway: water both sides */
    { 2802, 3241, BR_SIDE_WATER, BR_SIDE_FLAT },         /* lighthouse point: sea left, beach grass right */
    { 3241, 4492, BR_SIDE_WATER, BR_SIDE_CITY },         /* dockside: harbour left, yards right */
    { 4842, 5449, BR_SIDE_WATER, BR_SIDE_CITY },
    { 5449, 6460, BR_SIDE_HILL, BR_SIDE_CLIFF },         /* cliff road: hillside left, sea on the right */
    { 6800, 7159, BR_SIDE_HILL, BR_SIDE_CITY },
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
    /* 12 terrace lane: a parking lane on each side (traffic parks real cars in it) */
    { 2, 2, 3.4f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 2.3f, 2.3f, PF_PARKED },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 563, 1, 70 }, { 1004, 12, 60 }, { 1259, 3, 60 }, { 1589, 1, 60 }, { 2234, 4, 70 }, { 2540, 5, 40 }, { 2820, 4, 40 },
    { 3154, 11, 70 }, { 4492, 9, 60 }, { 4842, 11, 60 }, { 5449, 6, 70 }, { 6417, 7, 60 }, { 6850, 6, 60 }, { 7036, 2, 70 }, { 7960, 12, 40 }, { 8304, 0, 70 },
};
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 36.0f }, { 0.88f, 10.0f } };
static const WBranch br[] = { { 7060, 7390, 8, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc m_jn[] = { { 406, 90.0f, 10, 220.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 4655, 8180 } };
static const WKitSec kit[] = {
    { 804, 1004, KIT_BOULEVARD }, { 1004, 1589, KIT_TOWN }, { 1589, 2219, KIT_BOULEVARD }, { 5702, 6460, KIT_COAST }, { 7036, 8304, KIT_TOWN },
};
static const WOver ov[] = {
    { 47, 50, OV_GANTRY }, { 297, 300, OV_FOOTBRIDGE }, { 1474, 1477, OV_FOOTBRIDGE }, { 1556, 1588, OV_CANOPY }, { 2580, 2780, OV_TRUSS },
    { 3330, 3336, OV_GANTRY }, { 3480, 3486, OV_GANTRY }, { 3681, 3687, OV_GANTRY }, { 3850, 3856, OV_GANTRY }, { 4030, 4036, OV_GANTRY },
    { 4210, 4216, OV_GANTRY }, { 5800, 5804, OV_GANTRY }, { 7900, 7914, OV_RAIL }, { 7992, 7996, OV_GANTRY }, { 8044, 8048, OV_FOOTBRIDGE }, { 8090, 8120, OV_CANOPY },
};
static const WRoute routes[] = { { "cliff loop", ROUTE_RANGE_LOOP, 4855, 7960, 150.0f } };

/* ---------------------------------------------------------------- the roadside: which prop where.  RULE(s0, s1, prop, side, spacing,
 * setback, jit_s, jit_o, skip, p0, p1, var, flags).  Side: RS_LEFT / RS_RIGHT / RS_BOTH / RS_ALT / RS_MEDIAN (SOURCE frame: the route
 * may run reversed, the kit mirrors them).  Setback is metres beyond the barrier line; negative = on the pavement inside it. */
#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    /* the lamps: style only (positions come from the theme's lamp table) */
    RULE(0, 8466, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Sol Promenade 0..720: quay left, hotels and shop rows right, tram median */
    RULE(8, 188, KP_TOWER, RS_RIGHT, 54, 9.0f, 3, 1.0f, 0.15f, 9, 14, -1, 0),
    RULE(192, 231, KP_HOTEL, RS_RIGHT, 52, 17.0f, 0, 0, 0, 7, 7, 1, 0),
    RULE(234, 563, KP_SHOPROW, RS_RIGHT, 29, 3.5f, 0, 0.4f, 0.08f, 3, 5, -1, 0),
    RULE(8, 563, KP_PALM, RS_LEFT, 17, -3.2f, 2, 0.6f, 0.12f, 1.0f, 1.3f, -1, 0),
    RULE(8, 563, KP_PALM, RS_RIGHT, 24, -1.3f, 3, 0.4f, 0.3f, 0.9f, 1.15f, -1, 0),
    RULE(16, 563, KP_BOLLARDS, RS_LEFT, 22, -0.4f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(31, 563, KP_BENCH, RS_LEFT, 36, -1.6f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(47, 563, KP_BIN, RS_LEFT, 54, -1.2f, 4, 0, 0.1f, 0, 0, 0, 0),
    RULE(23, 563, KP_BOAT, RS_LEFT, 36, 13.0f, 4, 5.0f, 0.25f, 0.9f, 1.4f, -1, RF_WATER),
    RULE(78, 563, KP_PIER, RS_LEFT, 120, 3.9f, 0, 0, 0.15f, 22, 28, 0, RF_WATER),
    RULE(23, 563, KP_CATENARY, RS_MEDIAN, 36, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(356, 371, KP_TRAMSTOP, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(477, 492, KP_TRAMSTOP, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(55, 234, KP_HOARDING, RS_RIGHT, 80, 1.2f, 4, 0, 0.3f, 2.5f, 2.5f, -1, 0),
    RULE(531, 806, KP_FLAGS, RS_BOTH, 16, 0.6f, 1, 0, 0.1f, 7, 8, -1, 0),
    RULE(0, 563, KP_PLANTER, RS_RIGHT, 21, -1.3f, 2, 0.1f, 0.5f, 0, 0, 0, 0),

    /* ---- Fountain Circle 720..877 and the boulevard 877..1163: planters, palms, towers */
    RULE(566, 806, KP_PALM, RS_LEFT, 12, -2.8f, 2, 0.5f, 0.1f, 1.1f, 1.4f, -1, 0),
    RULE(566, 806, KP_PLANTER, RS_RIGHT, 13, -1.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(566, 806, KP_UMBRELLAS, RS_RIGHT, 28, 5.0f, 2, 0.5f, 0.1f, 0, 0, -1, 0),
    RULE(566, 806, KP_KIOSK, RS_RIGHT, 70, 4.5f, 2, 0, 0.1f, 0, 0, -1, 0),
    RULE(593, 1004, KP_TOWER, RS_RIGHT, 38, 8.0f, 3, 1.2f, 0.1f, 12, 20, -1, 0),
    RULE(820, 1004, KP_TERRACE, RS_LEFT, 25, 4.0f, 0, 0.4f, 0.1f, 3, 4, -1, 0),
    RULE(806, 1004, KP_BROAD, RS_BOTH, 18, -1.0f, 2, 0.4f, 0.25f, 0.9f, 1.2f, -1, 0),
    RULE(806, 1004, KP_BUSSTOP, RS_RIGHT, 120, -1.5f, 0, 0, 0, 0, 0, 1, 0),

    /* ---- Terrace Lane 1163..1461: terraced houses, cypresses, hedges */
    RULE(1004, 1259, KP_TERRACE, RS_BOTH, 25, 4.5f, 0, 0.5f, 0.08f, 2, 4, -1, 0),
    RULE(1004, 1259, KP_CYPRESS, RS_BOTH, 14, 1.8f, 2, 0.6f, 0.3f, 0.9f, 1.3f, -1, 0),
    RULE(1004, 1259, KP_HEDGE, RS_ALT, 10, 2.6f, 1, 0.2f, 0.4f, 8, 10, 0, 0),

    /* ---- Neon Arcade 1461..1828: shop rows tight to the street, hoardings, awnings, kiosks */
    RULE(1259, 1589, KP_SHOPROW, RS_BOTH, 29, 1.2f, 0, 0.2f, 0.04f, 3, 5, -1, 0),
    RULE(1267, 1582, KP_HOARDING, RS_ALT, 60, -0.2f, 3, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(1267, 1582, KP_BIN, RS_BOTH, 50, -1.0f, 4, 0, 0.2f, 0, 0, 0, 0),

    /* ---- Hotel Corner 1828..2032: towers and a petrol canopy beyond */
    RULE(1595, 2219, KP_TOWER, RS_RIGHT, 40, 10.0f, 2, 1.0f, 0.0f, 16, 22, -1, 0),
    RULE(1595, 1775, KP_TERRACE, RS_LEFT, 25, 4.0f, 0, 0.4f, 0.1f, 4, 6, -1, 0),
    RULE(1595, 1775, KP_FLAGS, RS_LEFT, 14, 0.5f, 1, 0, 0.1f, 7, 9, -1, 0),
    RULE(1595, 2219, KP_BROAD, RS_RIGHT, 20, -0.8f, 2, 0.4f, 0.3f, 1.0f, 1.2f, -1, 0),

    /* ---- Bay Bend: the bay on the left, hotels on the right */
    RULE(1790, 2219, KP_BOAT, RS_LEFT, 30, 12.0f, 5, 6.0f, 0.2f, 0.9f, 1.6f, -1, RF_WATER),
    RULE(1790, 2219, KP_PIER, RS_LEFT, 100, 3.9f, 8, 0, 0.1f, 22, 28, 0, RF_WATER),
    RULE(1790, 2219, KP_BUOY, RS_LEFT, 40, 22.0f, 6, 8.0f, 0.2f, 1.0f, 1.4f, 0, RF_WATER),
    RULE(1790, 2219, KP_PALM, RS_LEFT, 17, -3.2f, 2, 0.6f, 0.12f, 1.0f, 1.3f, -1, 0),
    RULE(1790, 2219, KP_BOLLARDS, RS_LEFT, 22, -0.4f, 2, 0, 0.1f, 0, 0, 0, 0),

    /* ---- the fork's island: palms, hedges, a kiosk on the gore */
    RULE(7090, 7350, KP_PALM, RS_RIGHT, 16, 5.0f, 3, 1.0f, 0.1f, 1.0f, 1.3f, -1, RF_ANYSIDE),
    RULE(7090, 7350, KP_HEDGE, RS_RIGHT, 12, 2.4f, 1, 0.2f, 0.2f, 8, 10, 0, RF_ANYSIDE),
    RULE(7090, 7350, KP_KIOSK, RS_RIGHT, 90, 8.0f, 4, 0, 0.0f, 0, 0, -1, RF_ANYSIDE),
    RULE(7090, 7350, KP_BENCH, RS_RIGHT, 40, 3.2f, 3, 0.3f, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(7040, 7410, KP_TERRACE, RS_RIGHT, 27, 50.0f, 0, 0.5f, 0.08f, 2, 4, -1, 0),
    RULE(7040, 7410, KP_CYPRESS, RS_RIGHT, 14, 47.0f, 3, 1.0f, 0.3f, 0.9f, 1.3f, -1, 0),

    /* ---- Marina Causeway 2032..3087: boats and pontoons both sides, reeds, a crane across the basin */
    RULE(2223, 2555, KP_BOAT, RS_BOTH, 26, 12.0f, 6, 8.0f, 0.2f, 0.8f, 1.7f, -1, RF_WATER),
    RULE(2555, 2802, KP_BOAT, RS_BOTH, 30, 24.0f, 6, 5.0f, 0.2f, 0.8f, 1.7f, -1, RF_WATER),
    RULE(2223, 2802, KP_PIER, RS_BOTH, 90, 3.9f, 8, 0, 0.1f, 22, 30, 0, RF_WATER),
    RULE(2223, 2802, KP_BUOY, RS_BOTH, 30, 38.0f, 6, 12.0f, 0.3f, 1.0f, 1.5f, 0, RF_WATER),
    RULE(2223, 2802, KP_PALM, RS_ALT, 40, -1.2f, 4, 0.2f, 0.2f, 1.0f, 1.3f, -1, RF_ANYSIDE),
    RULE(2312, 2802, KP_CRANE, RS_RIGHT, 220, 46.0f, 12, 6.0f, 0.0f, 24, 30, 0, RF_WATER | RF_ANYSIDE),
    RULE(2223, 2802, KP_BOLLARDS, RS_BOTH, 28, -0.4f, 2, 0, 0.2f, 0, 0, 0, 0),
    RULE(2240, 2550, KP_ARCHRIB, RS_ALT, 44, 0, 0, 0, 0.0f, 0, 0, 0, RF_DECK),
    RULE(2223, 2802, KP_BUOY, RS_BOTH, 36, 9.0f, 4, 2.0f, 0.1f, 1.1f, 1.5f, 0, RF_WATER),
    RULE(2223, 2802, KP_BOAT, RS_BOTH, 52, 24.0f, 6, 6.0f, 0.2f, 1.8f, 2.6f, -1, RF_WATER),
    RULE(2223, 2560, KP_PIER, RS_RIGHT, 70, 16.0f, 6, 0, 0.0f, 30, 40, 0, RF_WATER),
    RULE(2223, 2802, KP_SHIP, RS_LEFT, 300, 60.0f, 20, 0, 0.0f, 85, 110, 0, RF_WATER),
    RULE(2223, 2802, KP_LIGHTTOWER, RS_RIGHT, 140, 22.0f, 10, 0, 0.0f, 20, 24, 0, RF_WATER | RF_ANYSIDE),

    /* ---- Swing Bridge 2870..3030: lamps and flags on the deck */
    RULE(2565, 2795, KP_FLAGS, RS_BOTH, 26, 0, 0, 0, 0.2f, 6, 6, -1, RF_DECK),

    /* ---- Lighthouse Point 3087..3380: rocks, beach grass, a few cypresses */
    RULE(2806, 3241, KP_ROCK, RS_BOTH, 14, 3.0f, 3, 1.5f, 0.2f, 0.8f, 1.8f, 0, 0),
    RULE(2806, 3241, KP_BUSH, RS_RIGHT, 9, 4.5f, 2, 2.0f, 0.3f, 0.8f, 1.2f, 0, 0),
    RULE(2806, 3241, KP_CYPRESS, RS_RIGHT, 24, 9.0f, 3, 2.0f, 0.3f, 1.0f, 1.4f, -1, 0),
    RULE(2806, 3241, KP_REEDS, RS_RIGHT, 12, 2.2f, 3, 0.6f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(2806, 3241, KP_PALM, RS_RIGHT, 22, 6.0f, 4, 2.0f, 0.15f, 1.0f, 1.4f, -1, 0),
    RULE(2806, 3241, KP_CHALET, RS_RIGHT, 64, 13.0f, 6, 2.0f, 0.1f, 0, 0, -1, 0),
    RULE(2806, 3241, KP_UMBRELLAS, RS_RIGHT, 36, 6.5f, 4, 1.0f, 0.2f, 0, 0, -1, 0),
    RULE(2806, 3241, KP_BOAT, RS_LEFT, 40, 14.0f, 6, 5.0f, 0.2f, 1.0f, 2.0f, -1, RF_WATER),
    RULE(2806, 3241, KP_PIER, RS_LEFT, 90, 3.9f, 6, 0, 0.1f, 22, 30, 0, RF_WATER),
    RULE(2806, 3241, KP_BUOY, RS_LEFT, 40, 12.0f, 6, 4.0f, 0.2f, 1.1f, 1.5f, 0, RF_WATER),

    /* ---- Tunnel exit and the hill bends 6460..7047: villas on the hill, terraces and cypresses */
    RULE(6806, 7047, KP_VILLA, RS_LEFT, 40, 8.0f, 6, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(6806, 7047, KP_CYPRESS, RS_BOTH, 14, 3.0f, 3, 1.5f, 0.2f, 1.0f, 1.5f, -1, 0),
    RULE(6806, 7047, KP_TERRACE, RS_RIGHT, 27, 5.0f, 0, 0.5f, 0.1f, 2, 4, -1, 0),
    RULE(6806, 7047, KP_ROCKFACE, RS_LEFT, 36, 2.0f, 5, 0.5f, 0.3f, 1.0f, 1.4f, 0, 0),

    /* ---- Dockside 3380..4290 and 4640..4990: containers, warehouses, cranes, harbour on the left */
    RULE(3255, 3560, KP_WAREHOUSE, RS_RIGHT, 130, 6.0f, 3, 1.0f, 0.0f, 7, 9, -1, 0),
    RULE(3560, 3880, KP_REEFERS, RS_RIGHT, 56, 3.0f, 1, 0.4f, 0.0f, 3, 5, -1, 0),
    RULE(3880, 4200, KP_WAREHOUSE, RS_RIGHT, 104, 6.0f, 3, 1.0f, 0.0f, 7, 9, -1, 0),
    RULE(4200, 4492, KP_REEFERS, RS_RIGHT, 56, 3.0f, 1, 0.4f, 0.0f, 3, 5, -1, 0),
    RULE(3255, 4492, KP_CONTAINERS, RS_RIGHT, 44, 24.0f, 3, 3.0f, 0.1f, 0, 0, 0, 0),
    RULE(3255, 4492, KP_PIPERACK, RS_RIGHT, 120, 16.0f, 4, 0.5f, 0.2f, 30, 30, 0, 0),
    RULE(3255, 4492, KP_LIGHTTOWER, RS_RIGHT, 110, 8.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(3255, 4492, KP_LIGHTTOWER, RS_LEFT, 90, 1.5f, 6, 0.3f, 0.0f, 16, 18, 0, 0),
    RULE(3255, 4492, KP_RAILTRACK, RS_RIGHT, 15, 6.0f, 0, 0, 0.0f, 15, 15, 0, 0),
    RULE(3255, 4492, KP_BOLLARDS, RS_LEFT, 18, -0.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(3255, 4492, KP_CRANE, RS_LEFT, 220, 6.0f, 8, 2.0f, 0.0f, 26, 32, 0, RF_WATER | RF_ANYSIDE),
    RULE(3255, 4492, KP_BOAT, RS_LEFT, 70, 28.0f, 5, 6.0f, 0.4f, 1.6f, 2.4f, -1, RF_WATER),
    RULE(3300, 4420, KP_SHIP, RS_LEFT, 380, 10.0f, 30, 0, 0.0f, 85, 110, 0, RF_WATER),
    RULE(3255, 4492, KP_FENCE, RS_RIGHT, 16, 1.2f, 0, 0, 0.0f, 16, 16, 0, 0),
    RULE(4842, 5449, KP_WAREHOUSE, RS_RIGHT, 92, 6.0f, 4, 1.5f, 0.1f, 7, 9, -1, 0),
    RULE(4842, 5449, KP_CONTAINERS, RS_RIGHT, 34, 14.0f, 3, 3.0f, 0.1f, 0, 0, 0, 0),
    RULE(4842, 5449, KP_LIGHTTOWER, RS_RIGHT, 80, 8.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(4842, 5449, KP_BOAT, RS_LEFT, 34, 16.0f, 5, 5.0f, 0.3f, 1.6f, 2.4f, -1, RF_WATER),
    RULE(4842, 5449, KP_SHIP, RS_LEFT, 420, 60.0f, 30, 0, 0.0f, 90, 110, 0, RF_WATER),

    /* ---- the dock rework: a second row of sheds behind the first, hoardings, tank farm, chimney, flags, lamp rows, a petrol stop */
    RULE(3262, 4492, KP_WAREHOUSE, RS_RIGHT, 84, 26.0f, 4, 2.0f, 0.0f, 8, 10, -1, 0),
    RULE(3262, 4492, KP_HOARDING, RS_RIGHT, 52, 1.6f, 4, 0, 0.15f, 3.0f, 3.4f, -1, 0),
    RULE(3262, 4492, KP_TANK, RS_RIGHT, 150, 52.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(3262, 4492, KP_CHIMNEY, RS_RIGHT, 340, 60.0f, 20, 4.0f, 0.0f, 0, 0, 0, 0),
    RULE(3262, 4492, KP_FLAGS, RS_LEFT, 36, -0.3f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(3262, 4492, KP_CONTAINERS, RS_LEFT, 90, 3.0f, 8, 0, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(3262, 4492, KP_BIN, RS_LEFT, 60, -1.0f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(3340, 3420, KP_PETROL, RS_RIGHT, 100, 12.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(4842, 5449, KP_WAREHOUSE, RS_RIGHT, 100, 26.0f, 4, 2.0f, 0.0f, 8, 10, -1, 0),
    RULE(4842, 5449, KP_HOARDING, RS_RIGHT, 56, 1.6f, 4, 0, 0.15f, 3.0f, 3.4f, -1, 0),
    RULE(4842, 5449, KP_TANK, RS_RIGHT, 160, 52.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(4842, 5449, KP_FLAGS, RS_LEFT, 36, -0.3f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(4842, 5449, KP_BOLLARDS, RS_LEFT, 18, -0.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(4842, 5449, KP_CRANE, RS_LEFT, 240, 6.0f, 8, 2.0f, 0.0f, 26, 32, 0, RF_WATER | RF_ANYSIDE),
    RULE(4842, 5449, KP_FENCE, RS_RIGHT, 16, 1.2f, 0, 0, 0.0f, 16, 16, 0, 0),
    RULE(4502, 4822, KP_WAREHOUSE, RS_BOTH, 120, 22.0f, 4, 2.0f, 0.0f, 8, 10, -1, RF_ANYSIDE),
    RULE(4502, 4822, KP_FLAGS, RS_BOTH, 40, 0.6f, 2, 0, 0.1f, 6, 7, -1, RF_ANYSIDE),

    /* ---- Dockside Viaduct 4330..4580: yards below, silos beyond (ANYSIDE: no ground under a viaduct) */
    RULE(4502, 4822, KP_REEFERS, RS_BOTH, 64, 3.0f, 2, 0.5f, 0.1f, 3, 5, -1, RF_ANYSIDE),
    RULE(4502, 4822, KP_CONTAINERS, RS_BOTH, 46, 14.0f, 3, 2.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(4502, 4822, KP_LIGHTTOWER, RS_BOTH, 120, 9.0f, 6, 0.5f, 0.0f, 22, 26, 0, RF_ANYSIDE),
    RULE(4502, 4822, KP_SILO, RS_RIGHT, 170, 30.0f, 10, 3.0f, 0.0f, 0, 0, 0, RF_ANYSIDE),

    /* ---- Cliff Road 4990..5920: sea on the right, hillside villas on the left, cypresses, rocks */
    RULE(5454, 6460, KP_VILLA, RS_LEFT, 44, 9.0f, 8, 3.0f, 0.2f, 0, 0, -1, 0),
    RULE(5454, 6460, KP_CYPRESS, RS_LEFT, 16, 4.0f, 3, 2.5f, 0.2f, 1.0f, 1.5f, -1, 0),
    RULE(5454, 6460, KP_BROAD, RS_LEFT, 28, 11.0f, 5, 3.0f, 0.3f, 1.0f, 1.3f, -1, 0),
    RULE(5454, 6460, KP_ROCK, RS_RIGHT, 20, 2.0f, 4, 1.0f, 0.3f, 1.0f, 1.8f, 0, 0),
    RULE(5454, 6460, KP_BUSH, RS_RIGHT, 14, 3.5f, 3, 1.0f, 0.4f, 0.8f, 1.2f, 0, 0),
    RULE(5454, 5905, KP_ROCKFACE, RS_LEFT, 40, 1.8f, 5, 0.5f, 0.3f, 1.0f, 1.4f, 0, 0),

    /* ---- Back Streets 6494..7548 (and a promenade run-in): terraces, cypresses, parked cars, a kiosk */
    RULE(7047, 8466, KP_TERRACE, RS_BOTH, 30, 4.2f, 0, 0.5f, 0.1f, 2, 4, -1, 0),
    RULE(7047, 8466, KP_CYPRESS, RS_BOTH, 26, 1.8f, 2, 0.5f, 0.35f, 0.9f, 1.3f, -1, 0),
    RULE(7047, 8466, KP_HEDGE, RS_ALT, 16, 2.6f, 1, 0.2f, 0.5f, 14, 16, 0, 0),
    RULE(8200, 8466, KP_TOWER, RS_RIGHT, 70, 10.0f, 3, 1.0f, 0.1f, 8, 12, -1, 0),
    RULE(8304, 8466, KP_PALM, RS_LEFT, 17, -3.2f, 2, 0.6f, 0.12f, 1.0f, 1.3f, -1, 0),
    RULE(8324, 8466, KP_SHOPROW, RS_RIGHT, 46, 3.5f, 0, 0.4f, 0.08f, 3, 5, -1, 0),
    /* ---- the short route's connector (RF_CONN): back-street terraces, cypresses and hedges like the streets it joins */
    RULE(0, 310, KP_TERRACE, RS_BOTH, 30, 4.2f, 0, 0.5f, 0.1f, 2, 4, -1, RF_CONN),
    RULE(0, 310, KP_CYPRESS, RS_BOTH, 26, 1.8f, 2, 0.5f, 0.35f, 0.9f, 1.3f, -1, RF_CONN),
    RULE(0, 310, KP_HEDGE, RS_ALT, 16, 2.6f, 1, 0.2f, 0.5f, 14, 16, 0, RF_CONN),
    RULE(0, 310, KP_PLANTER, RS_BOTH, 28, 1.2f, 2, 0.2f, 0.3f, 0, 0, 0, RF_CONN),
    RULE(120, 310, KP_TOWER, RS_RIGHT, 70, 10.0f, 3, 1.0f, 0.1f, 8, 12, -1, RF_CONN),
};

static const WLandmark landmarks[] = {
    { KP_LIGHTHOUSE, 2971.0f, -232.0f, 1.25f, 0.0f, 34.0f, -3.1f, 0 },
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
        .bank_gain = 1.0f, .bank_max = 0.035f, .traffic_per_10s = 3.2f, .lap_estimate = 160.0f,
    },
    .theme = {
        .sky_zen = { 0x1B, 0x2A, 0x6E, 255 }, .sky_mid = { 0x8C, 0x4F, 0x8E, 255 }, .sky_hor = { 0xFF, 0x9C, 0x6E, 255 },
        .fog = { 0xC2, 0x7B, 0x86, 255 }, .fog0 = 150, .fog1 = 520,
        .key_dir = { -0.70f, 0.25f, -0.55f }, .key = { 0xFF, 0xA9, 0x7C, 255 }, .amb_up = { 0x7F, 0x72, 0xB0, 255 }, .amb_dn = { 0x5A, 0x44, 0x50, 255 },
        .tun_key = { 0x46, 0x3E, 0x30, 255 }, .tun_up = { 0x96, 0x7D, 0x5A, 255 }, .tun_dn = { 0x6E, 0x5A, 0x3E, 255 }, .tun_fog = { 0x28, 0x1E, 0x14, 255 },
        .base = 0.62f, .base_tint = { 0xFF, 0xDC, 0xD0, 255 }, .lamp_col = { 0xFF, 0xC6, 0x86, 255 }, .lamp_mode = 1, .lamp_sp = 34,
        .stars = 0, .orb_dir = { -0.70f, 0.25f, -0.55f }, .orb_col = { 0xFF, 0xC8, 0x90, 255 }, .orb_glow = { 0xFF, 0x8A, 0x5A, 255 }, .orb_size = 300,
        .backdrop = 1, .ridge_tint = { 0x8F, 0x5A, 0x84, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 120,
        .tun_pitch = 9.0f, .tun_amp = 0.55f, .tun_wall = { 255, 200, 140, 255 }, .shimmer = 0.85f,
    },
    .pal = {
        .wall = { 0xE9C9A0, 0xF1A98C, 0xB8553A, 0xC9C4BC }, .roof = { 0xC0452F, 0x6F7B86 }, .trim = 0xF4EFE2,
        .glass = { 0x2C5C8E, 0x1A2D4E }, .lit = { 0xFFD27A, 0xBFE6FF },
        .neon = { 0xFF3FA8, 0x2FD8FF, 0xFFB020, 0x6CFF7A }, .awning = { 0xD8453A, 0x1FA79A, 0xF2E4C0, 0xF28A1E },
        .paint = { 0x5E7C94, 0xC0392B, 0xD4372F, 0xF0E6D2 }, .leaf = { 0x1F5A3A, 0x2F8A4A, 0x6FC060 },
        .bark = 0x6B4A32, .rock = 0x8A7F78, .sand = 0xE8D4A0, .water0 = 0x1F4F86, .water1 = 0x3C8FB8, .accent = 0x1FA79A,
        .lit_frac = 0.62f, .dusk = 0.68f,
    },
    .paint = sw_paint_marina,
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 1,
    .link_out = { 7036, 8466 }, .link_in = { 0, 1004 },
    .landmark_name = "the lighthouse",
};

/* RELAYOUT_DONE */

/* loc_rainforest_spur.c - RAINFOREST SPUR, Frost and Wild.  A rainy evening in the jungle: a logging camp with stacked logs, mud bends between buttressed
 * giants, a canopy where the crowns meet over the road, a research station with lit windows and a radio mast, a timber bridge over a gorge with a
 * waterfall at its far end, a river ford, a mud hairpin pair, and a long gorge run with a rope bridge and a ford cut-off (the fork).
 *
 * SHAPE: one big clockwise loop of 7,663 m, a hairpin pair in the south-east, the longest straight 1,578 m.  The interior is open forest with the cloud mesa.
 *
 *   s       set piece
 *   0       Logging Camp: 2 + 2 clearing, log stacks, cabins, parked trucks, start line (it comes round again at 7,362)
 *   550     Mud Bends: 1 + 1 forest road between buttressed trees and tree ferns
 *   1493    Canopy Run: the crowns meet over the road, green light
 *   2330    Research Station: lit windows, a radio mast on the right
 *   3030    Gorge Bridge 3,150 to 3,450: a plank deck with low timber rails over the gorge, the waterfall at its far end
 *   3860    River Ford and the Mud Hairpins: a shallow dip, then two R100 switchbacks climbing out
 *   5260    Gorge Run: 1,578 m with a rope bridge across the gorge on the right (5,850 to 6,150) and the ford cut-off fork (5,400 to 5,700)
 *   6839    Camp Bend: the last bend back to the clearing */
#include "loc.h"
#include "kit_frost.h"

static const TCmd path[] = {
    T_STRAIGHT(300.0f), T_STRAIGHT(250.0f), T_ARC(200.0f, 30.00f), T_STRAIGHT(150.0f), T_ARC(150.0f, -50.00f), T_STRAIGHT(100.0f), T_ARC(150.0f, 60.00f),
    T_STRAIGHT(300.0f), T_ARC(300.0f, 50.00f), T_ARC(200.0f, -40.00f), T_STRAIGHT(150.0f), T_ARC(200.0f, 40.00f), T_STRAIGHT(146.7f), T_ARC(250.0f, 40.00f),
    T_STRAIGHT(300.0f), T_ARC(120.0f, -30.00f), T_STRAIGHT(100.0f), T_ARC(120.0f, 30.00f), T_STRAIGHT(650.0f), T_ARC(200.0f, 50.00f), T_STRAIGHT(200.0f),
    T_ARC(100.0f, 180.00f), T_STRAIGHT(120.0f), T_ARC(100.0f, -180.00f), T_STRAIGHT(300.0f), T_ARC(150.0f, 60.00f), T_STRAIGHT(1578.5f),
    T_ARC(250.0f, 119.99f), T_STRAIGHT(300.0f),
    T_END
};

static const WKnot j_kn[] = {
    { 0, 20.0f, 0.0000f }, { 300, 20.0f, 0.0057f }, { 700, 24.0f, 0.0125f }, { 1100, 30.0f, 0.0150f },
    { 1500, 36.0f, 0.0044f }, { 2000, 34.0f, -0.0060f }, { 2500, 30.0f, -0.0058f }, { 3030, 28.0f, 0.0062f },
    { 3150, 34.0f, 0.0143f }, { 3450, 34.0f, -0.0113f }, { 3680, 28.0f, -0.0419f }, { 3880, 16.0f, -0.0433f },
    { 3980, 15.0f, 0.0114f }, { 4055, 18.0f, 0.0310f }, { 4400, 28.0f, 0.0348f }, { 4803, 44.0f, 0.0233f },
    { 5260, 48.0f, 0.0000f }, { 5700, 44.0f, -0.0149f }, { 6200, 34.0f, -0.0176f }, { 6839, 24.0f, -0.0120f },
    { 7362, 20.0f, -0.0049f },
};
static const WFeat ft[] = {
    { BR_TF_VIADUCT, 3150, 3450 },
};
static const WSide sd[] = {
    { 0, 560, BR_SIDE_FLAT, BR_SIDE_FLAT },              /* the camp clearing */
    { 3070, 3540, BR_SIDE_DROP, BR_SIDE_DROP },          /* the gorge */
    { 3860, 4880, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* ford and the hairpins (legs 200 m apart) */
    { 5850, 6150, BR_SIDE_FOREST, BR_SIDE_DROP },        /* the rope-bridge gorge */
    { 7300, 7662.7f, BR_SIDE_FLAT, BR_SIDE_FLAT },
};
static const WProfile prof[] = {
    /* 0 camp: 2 + 2 dirt clearing */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_OPEN, EDGE_OPEN, 2.0f, 2.0f, 0, 0, 0 },
    /* 1 forest road: 1 + 1, open verges */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_OPEN, EDGE_OPEN, 1.6f, 1.6f, 0, 0, 0 },
    /* 2 timber bridge: 1 + 1, low timber rails */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 3 the ford cut-off: one way */
    { 0, 1, 3.8f, 0, MED_NONE, EDGE_OPEN, EDGE_OPEN, 1.4f, 1.4f, 0, 0, PF_NOARROWS },
    /* 4 the station: 1 + 1 with a gravel apron */
    { 1, 1, 3.8f, 0, MED_DOUBLE, EDGE_OPEN, EDGE_OPEN, 2.8f, 2.8f, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 560, 1, 60 }, { 2400, 4, 40 }, { 3000, 1, 40 }, { 3150, 2, 20 }, { 3450, 1, 20 }, { 7300, 0, 60 },
};
static const WKnotF fk_offs[] = { { 0.12f, 9.0f }, { 0.5f, 28.0f }, { 0.88f, 9.0f } };
static const WBranch br[] = { { 5400, 5700, 3, fk_offs, 3, NULL, 0, BR_SIDE_FLAT, BR_SIDE_FOREST, 0, 1, 0 } };
static const WOver ov[] = { { 60, 64, OV_GANTRY }, { 7600, 7604, OV_GANTRY } };
/* one big clockwise loop with no two roads close together (nearest 1.5 km): the short race is a sprint from the gorge bridge over the ford, the hairpins and the gorge run to the camp (4.3 km) */
static const WRoute routes[] = { { "gorge sprint", ROUTE_LINK, 3100, 7362, 0 } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    /* ---- Logging Camp 0..560 and 7300..7662: log stacks, cabins, trucks, giants round the clearing */
    RULE(8, 550, KPX_LOGS, RS_LEFT, 30, 9.0f, 3, 1.5f, 0.1f, 1.0f, 1.3f, -1, 0),
    RULE(8, 550, KPX_CABIN, RS_LEFT, 64, 20.0f, 6, 2.0f, 0.1f, 1.0f, 1.2f, -1, 0),
    RULE(8, 550, KPX_TRUCK, RS_RIGHT, 52, 7.0f, 4, 1.0f, 0.2f, 0, 0, 0, 0),
    RULE(8, 550, KPX_JTREE, RS_BOTH, 24, 30.0f, 9.1, 6.0f, 0.22f, 1.0f, 1.5f, -1, 0),
    RULE(8, 550, KPX_FERN, RS_BOTH, 17, 6.0f, 6.5, 2.0f, 0.30f, 1.0f, 1.6f, -1, 0),
    RULE(560, 1493, KP_BIRCH, RS_BOTH, 31, 9.0f, 5, 2.5f, 0.15f, 0.9f, 1.3f, 0, 0),
    RULE(560, 1493, KPX_LOGS, RS_LEFT, 110, 8.0f, 8, 2.0f, 0.0f, 1.0f, 1.4f, -1, 0),
    RULE(560, 1493, KPX_CABIN, RS_RIGHT, 330, 22.0f, 12, 3.0f, 0.0f, 1.0f, 1.2f, -1, 0),
    RULE(1493, 2330, KP_BIRCH, RS_BOTH, 31, 9.0f, 5, 2.5f, 0.15f, 0.9f, 1.3f, 0, 0),
    RULE(1493, 2330, KPX_LOGS, RS_RIGHT, 110, 8.0f, 8, 2.0f, 0.0f, 1.0f, 1.4f, -1, 0),
    RULE(1493, 2330, KPX_CABIN, RS_LEFT, 330, 22.0f, 12, 3.0f, 0.0f, 1.0f, 1.2f, -1, 0),
    RULE(3680, 5260, KP_BIRCH, RS_BOTH, 31, 9.0f, 5, 2.5f, 0.15f, 0.9f, 1.3f, 0, 0),
    RULE(3680, 5260, KPX_LOGS, RS_LEFT, 110, 8.0f, 8, 2.0f, 0.0f, 1.0f, 1.4f, -1, 0),
    RULE(3680, 5260, KPX_CABIN, RS_RIGHT, 330, 22.0f, 12, 3.0f, 0.0f, 1.0f, 1.2f, -1, 0),
    RULE(5260, 6839, KP_BIRCH, RS_BOTH, 31, 9.0f, 5, 2.5f, 0.15f, 0.9f, 1.3f, 0, 0),
    RULE(5260, 6839, KPX_LOGS, RS_RIGHT, 110, 8.0f, 8, 2.0f, 0.0f, 1.0f, 1.4f, -1, 0),
    RULE(5260, 6839, KPX_CABIN, RS_LEFT, 330, 22.0f, 12, 3.0f, 0.0f, 1.0f, 1.2f, -1, 0),
    RULE(6839, 7300, KP_BIRCH, RS_BOTH, 31, 9.0f, 5, 2.5f, 0.15f, 0.9f, 1.3f, 0, 0),
    RULE(6839, 7300, KPX_LOGS, RS_LEFT, 110, 8.0f, 8, 2.0f, 0.0f, 1.0f, 1.4f, -1, 0),
    RULE(6839, 7300, KPX_CABIN, RS_RIGHT, 330, 22.0f, 12, 3.0f, 0.0f, 1.0f, 1.2f, -1, 0),
    RULE(7300, 7655, KPX_LOGS, RS_RIGHT, 30, 9.0f, 3, 1.5f, 0.1f, 1.0f, 1.3f, -1, 0),
    RULE(7300, 7655, KPX_CABIN, RS_RIGHT, 70, 20.0f, 6, 2.0f, 0.1f, 1.0f, 1.2f, -1, 0),
    RULE(7300, 7655, KPX_JTREE, RS_BOTH, 24, 30.0f, 9.1, 6.0f, 0.22f, 1.0f, 1.5f, -1, 0),
    RULE(7300, 7655, KPX_FERN, RS_BOTH, 17, 6.0f, 6.5, 2.0f, 0.30f, 1.0f, 1.6f, -1, 0),

    /* ---- Mud Bends 560..1493 */
    RULE(560, 1493, KPX_JTREE, RS_BOTH, 20, 5.0f, 7.6, 1.5f, 0.22f, 0.8f, 1.2f, -1, 0),
    RULE(560, 1493, KPX_JTREE, RS_BOTH, 44, 16.0f, 16.7, 4.0f, 0.22f, 1.1f, 1.6f, -1, 0),
    RULE(560, 1493, KPX_FERN, RS_BOTH, 17, 3.5f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),
    RULE(560, 1493, KP_ROCK, RS_BOTH, 40, 2.5f, 5, 1.5f, 0.3f, 0.8f, 1.6f, 0, 0),

    /* ---- Canopy Run 1493..2330: tall crowns meeting over the road */
    RULE(1493, 2330, KPX_JTREE, RS_BOTH, 15, 3.6f, 5.7, 0.8f, 0.22f, 1.15f, 1.5f, -1, 0),
    RULE(1493, 2330, KPX_JTREE, RS_BOTH, 44, 14.0f, 16.7, 4.0f, 0.22f, 1.1f, 1.5f, -1, 0),
    RULE(1493, 2330, KPX_FERN, RS_BOTH, 17, 3.2f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),

    /* ---- round 2: undergrowth variety over the whole drive (fallen trunks, flowering shrubs, stream glimpses, extra tree clumps) */
    RULE(560, 3030, KPX_FALLEN, RS_BOTH, 95, 7.0f, 30, 4.0f, 0.2f, 0.9f, 1.4f, -1, 0),
    RULE(3450, 7300, KPX_FALLEN, RS_BOTH, 105, 7.0f, 34, 4.0f, 0.2f, 0.9f, 1.4f, -1, 0),
    RULE(560, 3030, KPX_BUSH, RS_BOTH, 27, 5.5f, 11, 2.5f, 0.3f, 0.8f, 1.5f, -1, 0),
    RULE(3450, 7300, KPX_BUSH, RS_BOTH, 29, 5.5f, 11, 2.5f, 0.3f, 0.8f, 1.5f, -1, 0),
    RULE(560, 3030, KPX_STREAM, RS_BOTH, 170, 6.0f, 50, 3.0f, 0.1f, 1.0f, 1.0f, -1, 0),
    RULE(3880, 5300, KPX_STREAM, RS_BOTH, 170, 6.0f, 50, 3.0f, 0.1f, 1.0f, 1.0f, -1, 0),
    RULE(5300, 7300, KPX_STREAM, RS_BOTH, 170, 6.0f, 50, 3.0f, 0.1f, 1.0f, 1.0f, -1, 0),
    RULE(560, 7300, KPX_JTREE, RS_BOTH, 71, 24.0f, 30, 6.0f, 0.15f, 0.7f, 2.0f, -1, 0),

    /* ---- Research Station 2330..3030 */
    RULE(2480, 2800, KPX_STATION, RS_RIGHT, 150, 18.0f, 0, 0, 0, 1.0f, 1.0f, 0, 0),
    RULE(2400, 2900, KP_MAST, RS_RIGHT, 220, 34.0f, 0, 0, 0, 42, 42, 0, 0),
    RULE(2330, 3030, KPX_CABIN, RS_LEFT, 80, 14.0f, 6, 2.0f, 0.2f, 0.9f, 1.1f, -1, 0),
    RULE(2330, 3030, KPX_JTREE, RS_BOTH, 22, 6.0f, 8.4, 1.5f, 0.22f, 0.9f, 1.3f, -1, 0),
    RULE(2330, 3030, KPX_FERN, RS_BOTH, 17, 3.5f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),

    /* ---- Gorge Bridge 3030..3680 */
    RULE(3030, 3150, KPX_JTREE, RS_BOTH, 20, 5.0f, 7.6, 1.5f, 0.22f, 0.9f, 1.3f, -1, 0),
    RULE(3030, 3150, KPX_FERN, RS_BOTH, 17, 3.5f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),
    RULE(3150, 3450, KPX_TIMBERRAIL, RS_BOTH, 12, 0.6f, 0, 0, 0, 0, 0, 0, RF_DECK),
    RULE(3150, 3450, KPX_ROPEBRIDGE, RS_RIGHT, 300, 22.0f, 0, 0, 0, 0, 0, 0, RF_ANYSIDE),
    RULE(3450, 3680, KPX_JTREE, RS_BOTH, 20, 5.0f, 7.6, 1.5f, 0.22f, 0.9f, 1.3f, -1, 0),
    RULE(3450, 3680, KPX_FERN, RS_BOTH, 17, 3.5f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),
    RULE(3540, 3680, KP_WATERFALL, RS_LEFT, 140, 3.0f, 0, 0, 0, 30, 30, 0, 0),

    /* ---- River Ford and the Mud Hairpins 3680..5260 */
    RULE(3680, 5260, KPX_JTREE, RS_BOTH, 24, 8.0f, 9.1, 2.0f, 0.22f, 0.9f, 1.4f, -1, 0),
    RULE(3680, 5260, KPX_JTREE, RS_BOTH, 50, 22.0f, 19, 4.0f, 0.22f, 1.2f, 1.7f, -1, 0),
    RULE(3680, 5260, KPX_FERN, RS_BOTH, 17, 4.5f, 6.5, 1.5f, 0.30f, 1.0f, 1.6f, -1, 0),
    RULE(3680, 5260, KP_ROCK, RS_BOTH, 36, 3.0f, 5, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(3860, 4000, KP_REEDS, RS_BOTH, 14, 3.0f, 3, 1.0f, 0.2f, 0, 0, 0, 0),
    RULE(4055, 4803, KPX_SNAG, RS_BOTH, 90, 10.0f, 10, 3.0f, 0.2f, 0, 0, 0, 0),

    /* ---- Gorge Run 5260..6839 */
    RULE(5260, 6839, KPX_JTREE, RS_BOTH, 20, 5.0f, 7.6, 1.5f, 0.22f, 0.9f, 1.4f, -1, 0),
    RULE(5260, 6839, KPX_JTREE, RS_BOTH, 46, 18.0f, 17.5, 4.0f, 0.22f, 1.2f, 1.7f, -1, 0),
    RULE(5260, 6839, KPX_FERN, RS_BOTH, 17, 3.6f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),
    RULE(5260, 6839, KP_ROCK, RS_BOTH, 44, 3.0f, 5, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(5850, 6150, KPX_ROPEBRIDGE, RS_RIGHT, 300, 24.0f, 0, 0, 0, 0, 0, 0, RF_ANYSIDE),
    /* gorge walls, falls and mist: the viaduct gorge 3070..3540 and the rope-bridge gorge 5850..6150 */
    RULE(3070, 3540, KPX_MASS, RS_BOTH, 40, 30.0f, 0, 0, 0, 30.0f, 44.0f, 1, RF_ANYSIDE),
    RULE(3070, 3540, KP_WATERFALL, RS_BOTH, 120, 26.0f, 8, 2.0f, 0.1f, 30, 30, 0, RF_ANYSIDE),
    RULE(3070, 3540, KPX_JTREE, RS_BOTH, 40, 22.0f, 15.2, 3.0f, 0.22f, 0.8f, 1.2f, -1, RF_ANYSIDE),
    RULE(3070, 3540, KPX_ASHCLOUD, RS_BOTH, 60, 16.0f, 6, 3.0f, 0.1f, 1.0f, 1.4f, 0, RF_ANYSIDE),
    RULE(5850, 6150, KPX_MASS, RS_RIGHT, 40, 30.0f, 0, 0, 0, 30.0f, 44.0f, 1, RF_ANYSIDE),
    RULE(5850, 6150, KP_WATERFALL, RS_RIGHT, 110, 26.0f, 8, 2.0f, 0.1f, 30, 30, 0, RF_ANYSIDE),
    RULE(5850, 6150, KPX_ASHCLOUD, RS_RIGHT, 60, 16.0f, 6, 3.0f, 0.1f, 1.0f, 1.4f, 0, RF_ANYSIDE),
    /* the canopy: crowns that meet over the road */
    /* ruins and mist */
    RULE(4100, 4800, KP_COLUMN, RS_RIGHT, 60, 12.0f, 6, 3.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(560, 1493, KPX_ASHCLOUD, RS_BOTH, 70, 10.0f, 8, 3.0f, 0.1f, 1.0f, 1.3f, 0, RF_ANYSIDE),
    RULE(3680, 5260, KPX_ASHCLOUD, RS_BOTH, 70, 10.0f, 8, 3.0f, 0.1f, 1.0f, 1.3f, 0, RF_ANYSIDE),
    RULE(6150, 6839, KPX_ASHCLOUD, RS_BOTH, 70, 10.0f, 8, 3.0f, 0.1f, 1.0f, 1.3f, 0, RF_ANYSIDE),
    RULE(5400, 5700, KPX_JTREE, RS_RIGHT, 22, 14.0f, 8.4, 2.0f, 0.22f, 1.0f, 1.4f, -1, RF_ANYSIDE),
    RULE(5400, 5700, KPX_FERN, RS_RIGHT, 9, 12.0f, 4, 3.0f, 0.30f, 1.0f, 1.6f, -1, RF_ANYSIDE),
    RULE(6839, 7300, KPX_JTREE, RS_BOTH, 22, 6.0f, 8.4, 1.5f, 0.22f, 0.9f, 1.4f, -1, 0),
    RULE(6839, 7300, KPX_FERN, RS_BOTH, 17, 3.6f, 6.5, 1.0f, 0.30f, 1.0f, 1.6f, -1, 0),
};

static const WLandmark landmarks[] = {
    { KPX_PEAK, 5800.0f, 450.0f, 1.0f, 0.0f, 200.0f, -10.0f, 2 },
    { KPX_PEAK, 1000.0f, 500.0f, 1.0f, 0.0f, 150.0f, -10.0f, 2 },
    { KP_MAST, 2650.0f, 160.0f, 1.0f, 0.0f, 110.0f, 0.0f, 0 },
};

const WLoc LOC_rainforest_spur = {
    .id = "rainforest-spur", .name = "Rainforest Spur", .region = BR_REGION_MOUNTAIN, .built = 1,
    .track = {
        .id = "rainforest-spur", .region = BR_REGION_MOUNTAIN, .theme = 4, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof j_kn / sizeof j_kn[0]), .kn = j_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_FOREST, .side_r = BR_SIDE_FOREST, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .routes = routes, .nroutes = 1,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.05f, .traffic_per_10s = 2.4f, .lap_estimate = 230.0f,
    },
    .theme = {
        .sky_zen = { 0x30, 0x58, 0x74, 255 }, .sky_mid = { 0x70, 0x98, 0xA8, 255 }, .sky_hor = { 0xF0, 0xD8, 0xA0, 255 },
        .fog = { 0x92, 0xAE, 0xA0, 255 }, .fog0 = 70, .fog1 = 480,
        .key_dir = { 0.50f, 0.30f, -0.60f }, .key = { 0xFF, 0xE8, 0xB0, 255 }, .amb_up = { 0xA0, 0xC4, 0xB0, 255 }, .amb_dn = { 0x58, 0x70, 0x58, 255 },
        .tun_key = { 0x48, 0x58, 0x48, 255 }, .tun_up = { 0x70, 0x88, 0x70, 255 }, .tun_dn = { 0x30, 0x40, 0x30, 255 }, .tun_fog = { 0x18, 0x24, 0x1C, 255 },
        .base = 0.90f, .base_tint = { 0xE0, 0xF0, 0xDC, 255 }, .lamp_col = { 0xFF, 0xC8, 0x78, 255 }, .lamp_mode = 2, .lamp_sp = 48,
        .stars = 0, .orb_dir = { 0.50f, 0.30f, -0.60f }, .orb_col = { 0xE8, 0xD8, 0xB0, 255 }, .orb_glow = { 0xB8, 0xA8, 0x80, 255 }, .orb_size = 110,
        .backdrop = 2, .ridge_tint = { 0x4C, 0x6C, 0x5C, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 210,
        .tun_pitch = 11.0f, .tun_amp = 0.4f, .tun_wall = { 160, 180, 160, 255 }, .weather = WW_RAIN, .weather_amt = 0.40f, .wet = 0.85f, .shimmer = 0.0f,
    },
    .pal = {
        .wall = { 0x6A5238, 0x8A7254, 0x4C5A44, 0x5A4630 }, .roof = { 0x2C3A30, 0x5A4430 }, .trim = 0xD8CCA8,
        .glass = { 0x2C4C44, 0x1A2E2C }, .lit = { 0xFFC670, 0xBFE0FF },
        .neon = { 0xFF6FA8, 0x6FD8FF, 0xFFB020, 0x9CFF9A }, .awning = { 0xC0392B, 0x2F6FA8, 0xF2E4C0, 0xF28A1E },
        .paint = { 0x4C6C58, 0xE8A020, 0xC8501E, 0xE8E4D0 }, .leaf = { 0x1C5C30, 0x2E8C46, 0x70C458 },
        .bark = 0x4A3A28, .rock = 0x4C5A50, .sand = 0x8A9078, .water0 = 0x1C4A3C, .water1 = 0x3E7C64, .accent = 0xF2B84A,
        .lit_frac = 0.8f, .dusk = 0.9f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 3,
    .paint = lf_paint_rainforest,
    .link_in = { 0, 1190 },
    .landmark_name = "the cloud mesa",
};

/* loc_terracotta_hills.c - TERRACOTTA HILLS, Sunward Coast.  Warm afternoon haze over an inland wine country: cypress avenues, vineyards in rows,
 * a stone viaduct across the valley, hairpin switchbacks up the terraced hillside, a hill village under a water tower, a plane-tree valley road with a
 * farm yard, an ochre gorge and tunnel, a windmill-ridge hairpin and a long olive descent.
 *
 * SHAPE: an irregular figure eight, 8,512 m.  The VIADUCT (s = 1,020 to 1,150, deck 9 m up) flies over the valley road (s = 4,028) that you
 * drive about two minutes later.  Route 1 "Hill loop" is the lobe with the switchbacks and the village (s = 1,143 to 3,951); route 2 "Valley loop"
 * is the other lobe (s = 4,100 round through the start line to 1,025); each is closed by a 220 m connector.  The turtle path was solved
 * numerically so that it closes (a search over arc radii and angles with free straights; the crossing is on two straights).
 *
 *   s       set piece
 *   0       Cypress Avenue: a straight, cypress both sides, vineyards behind, barns, a gantry at the start
 *   759     Valley Viaduct: stone arches over the valley road (deck s = 1,020 to 1,150), vineyards below
 *   1292    Terrace Hairpins: two R90 switchbacks (s = 1,735 to 1,971 and 2,171 to 2,406), retaining walls, olive groves, cypresses
 *   2557    Hill Village: arc and straight, stone terraces tight to the road, cafe umbrellas, market square junction (s = 3,150), the water tower
 *   3336    the run down to the valley, then the Plane Road: 1,200 m of plane trees, farm yard, grain elevator, fork (s = 4,300 to 4,750) with a
 *           gravel cut-through behind the barn
 *   4860    Ochre Gorge: rock cut, rocks, a 260 m tunnel (s = 5,300 to 5,560)
 *   5741    Windmill Ridge: the third hairpin (R150, -95), barns, farm fence
 *   6333    Olive Descent: long sweepers (R490, R410), olive groves, villas, vineyards; home through the avenue again */
#include "loc.h"
#include "kit_land.h"
#include "kit_sunward.h"

static const TCmd path[] = {
    T_STRAIGHT(450.0f), T_ARC(250.0f, 30.0f), T_ARC(340.0f, -30.0f), T_STRAIGHT(533.3f), T_ARC(210.0f, 80.0f), T_STRAIGHT(150.0f),
    T_ARC(90.0f, -150.0f), T_STRAIGHT(200.0f), T_ARC(90.0f, 150.0f), T_STRAIGHT(150.0f), T_ARC(240.0f, 105.0f), T_STRAIGHT(339.8f),
    T_ARC(250.0f, 75.0f), T_STRAIGHT(1196.8f), T_ARC(260.0f, -55.0f), T_STRAIGHT(631.0f), T_ARC(150.0f, -95.0f), T_STRAIGHT(160.0f),
    T_ARC(150.0f, 70.0f), T_STRAIGHT(266.7f), T_ARC(490.0f, -65.0f), T_ARC(410.0f, -115.0f), T_STRAIGHT(533.3f),
    T_END
};

static const WKnot t_kn[] = {
    { 0, 22.0f, 0 }, { 450, 22.0f, 0 }, { 759, 24.0f, 0 }, { 1020, 30.0f, 0 }, { 1083, 31.0f, 0 }, { 1150, 31.5f, 0 }, { 1292, 35.0f, 0 },
    { 1585, 42.0f, 0 }, { 1735, 46.0f, 0 }, { 1971, 50.0f, 0 }, { 2171, 55.0f, 0 }, { 2406, 60.0f, 0 }, { 2557, 64.0f, 0 }, { 2996, 64.0f, 0 },
    { 3336, 58.0f, 0 }, { 3664, 44.0f, 0 }, { 3900, 30.0f, 0 }, { 4028, 22.0f, 0 }, { 4300, 20.0f, 0 }, { 4860, 20.0f, 0 }, { 5110, 20.0f, 0 },
    { 5300, 25.0f, 0 }, { 5430, 31.0f, 0 }, { 5560, 31.0f, 0 }, { 5741, 26.0f, 0 }, { 5990, 30.0f, 0 }, { 6150, 36.0f, 0 }, { 6333, 36.0f, 0 },
    { 6600, 30.0f, 0 }, { 7156, 25.0f, 0 }, { 7978, 22.0f, 0 }, { 8512, 22.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 1020, 1150 }, { BR_TF_VIADUCT, 1020, 1150 },
    { BR_TF_TUNNEL, 5300, 5560 },
    { BR_TF_HAIRPIN, 1735, 1971 }, { BR_TF_HAIRPIN, 2171, 2406 }, { BR_TF_HAIRPIN, 5741, 5990 },
};
static const WSide sd[] = {
    { 0, 1292, BR_SIDE_FLAT, BR_SIDE_FLAT },             /* the avenue and the valley: vineyards both sides */
    { 1292, 2557, BR_SIDE_HILL, BR_SIDE_CLIFF },         /* the switchbacks: terraced hill on the left, the valley dropping away on the right */
    { 2557, 3336, BR_SIDE_HILL, BR_SIDE_CLIFF },         /* the village on the hill, the view on the right */
    { 3336, 3664, BR_SIDE_HILL, BR_SIDE_CLIFF },
    { 3664, 4230, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* plane road */
    { 4230, 4820, BR_SIDE_HILL, BR_SIDE_HILL },          /* farm yard knoll around the fork */
    { 4820, 5150, BR_SIDE_FLAT, BR_SIDE_FLAT },
    { 5150, 5300, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },    /* ochre gorge */
    { 5560, 5741, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },
    { 5741, 6600, BR_SIDE_HILL, BR_SIDE_CLIFF },         /* windmill ridge */
    { 6600, 7978, BR_SIDE_FLAT, BR_SIDE_HILL },          /* olive descent */
    { 7978, 8512, BR_SIDE_FLAT, BR_SIDE_FLAT },
};
static const WProfile prof[] = {
    /* 0 cypress avenue: 2 + 2, kerbs */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 1 valley road: 2 + 2 under plane trees, beams */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 2 hill climb: 1 + 1 */
    { 1, 1, 4.0f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 3 viaduct deck: stone parapets */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 4 village street: 1 + 1, parked cars both sides */
    { 1, 1, 3.5f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 2.3f, 2.3f, PF_PARKED },
    /* 5 tunnel */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 6 market square street (the junction's cross road) */
    { 1, 1, 3.4f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_NOARROWS },
    /* 7 the fork's gravel cut-through: one way */
    { 0, 2, 3.6f, 0, MED_NONE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, PF_NOARROWS },
    /* 8 plane avenue: 2 + 2 with a tree median */
    { 2, 2, 3.6f, 4.0f, MED_TREES, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 9 gorge cut */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 759, 3, 40 }, { 1290, 2, 70 }, { 2557, 4, 70 }, { 3336, 2, 60 }, { 3664, 8, 90 }, { 4860, 1, 60 }, { 5150, 9, 60 },
    { 5300, 5, 30 }, { 5560, 9, 30 }, { 5741, 1, 70 }, { 6600, 1, 40 }, { 7978, 0, 80 },
};
static const WKnotF fk_offs[] = { { 0.12f, 9.0f }, { 0.5f, 30.0f }, { 0.88f, 9.0f } };
static const WBranch br[] = { { 4300, 4750, 7, fk_offs, 3, NULL, 0, BR_SIDE_HILL, BR_SIDE_HILL, 0, 1, 0 } };
static const WJunc t_jn[] = { { 3150, 90.0f, 6, 200.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 1083, 4028 } };
static const WOver ov[] = {
    { 47, 50, OV_GANTRY }, { 2880, 2884, OV_FOOTBRIDGE }, { 4160, 4164, OV_GANTRY }, { 8300, 8304, OV_GANTRY },
};
static const WRoute routes[] = {
    { "hill loop", ROUTE_RANGE_LOOP, 1143, 3951, 220.0f },
    { "valley loop", ROUTE_RANGE_LOOP, 4100, 1025, 220.0f },
};

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 8512, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Cypress Avenue 0..759 */
    RULE(8, 759, KP_CYPRESS, RS_BOTH, 9, 2.6f, 1, 0.5f, 0.05f, 1.2f, 1.7f, -1, 0),
    RULE(8, 759, KP_FIELD, RS_BOTH, 38, 5.0f, 4, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(8, 759, KP_FIELD, RS_BOTH, 38, 5.0f, 4, 1.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(8, 759, KP_HEDGE, RS_BOTH, 16, 1.6f, 1, 0.2f, 0.15f, 12, 14, 0, 0),
    RULE(60, 440, KP_BARN, RS_RIGHT, 120, 14.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(200, 759, KP_HOUSE, RS_LEFT, 90, 18.0f, 8, 4.0f, 0.0f, 1, 2, -1, 0),
    RULE(8, 759, KP_BUSH, RS_BOTH, 12, 4.5f, 3, 1.5f, 0.3f, 0.9f, 1.3f, 0, 0),
    RULE(8, 759, KP_BROAD, RS_BOTH, 40, 14.0f, 8, 4.0f, 0.2f, 1.1f, 1.5f, -1, 0),
    RULE(16, 759, KP_HEDGE, RS_BOTH, 18, 1.8f, 1, 0.2f, 0.4f, 12, 14, 0, 0),
    RULE(430, 759, KP_TERRACE, RS_RIGHT, 60, 24.0f, 6, 3.0f, 0.1f, 2, 3, -1, 0),
    RULE(8, 440, KP_FLAGS, RS_LEFT, 40, 0.6f, 2, 0, 0.2f, 6, 7, -1, 0),

    /* ---- Valley Viaduct 759..1292 */
    RULE(759, 1292, KP_CYPRESS, RS_BOTH, 11, 2.8f, 1, 0.5f, 0.1f, 1.2f, 1.7f, -1, 0),
    RULE(759, 1292, KP_FIELD, RS_BOTH, 38, 5.0f, 4, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(759, 1292, KP_FIELD, RS_BOTH, 38, 5.0f, 4, 1.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(759, 1010, KP_HEDGE, RS_BOTH, 16, 1.6f, 1, 0.2f, 0.15f, 12, 14, 0, 0),
    RULE(1160, 1292, KP_HEDGE, RS_BOTH, 16, 1.6f, 1, 0.2f, 0.15f, 12, 14, 0, 0),
    RULE(790, 1010, KP_BARN, RS_LEFT, 100, 16.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(1160, 1290, KP_HOUSE, RS_RIGHT, 70, 16.0f, 6, 3.0f, 0.0f, 1, 2, -1, 0),
    RULE(759, 1292, KP_BUSH, RS_BOTH, 12, 4.5f, 3, 1.5f, 0.3f, 0.9f, 1.3f, 0, 0),
    RULE(1020, 1150, KP_ARCHRIB, RS_ALT, 44, 0, 0, 0, 0.0f, 0, 0, 0, RF_DECK),
    RULE(1020, 1150, KP_FLAGS, RS_BOTH, 30, 0, 0, 0, 0.2f, 6, 6, -1, RF_DECK),
    RULE(1010, 1160, KP_ROCK, RS_BOTH, 16, 3.0f, 3, 1.5f, 0.2f, 0.8f, 1.6f, 0, RF_ANYSIDE),
    RULE(1010, 1160, KP_BROAD, RS_BOTH, 40, 12.0f, 8, 3.0f, 0.1f, 1.1f, 1.5f, -1, RF_ANYSIDE),

    /* ---- Terrace Hairpins 1292..2557 */
    RULE(1292, 2557, KP_ROCKFACE, RS_LEFT, 24, 1.6f, 4, 0.4f, 0.1f, 1.0f, 1.5f, 0, 0),
    RULE(1292, 2557, KP_TERRACE, RS_LEFT, 56, 8.0f, 6, 2.0f, 0.1f, 2, 3, -1, 0),
    RULE(1292, 2557, KP_CYPRESS, RS_BOTH, 12, 3.0f, 2, 1.5f, 0.2f, 1.1f, 1.7f, -1, 0),
    RULE(1292, 2557, KP_BUSH, RS_BOTH, 9, 3.2f, 2, 1.5f, 0.2f, 0.8f, 1.3f, 0, 0),
    RULE(1292, 2557, KP_ROCK, RS_RIGHT, 18, 2.5f, 3, 1.0f, 0.3f, 0.8f, 1.7f, 0, 0),
    RULE(1292, 2557, KP_HEDGE, RS_RIGHT, 14, 1.0f, 1, 0.2f, 0.1f, 10, 12, 0, 0),
    RULE(1292, 2557, KP_FIELD, RS_RIGHT, 40, 12.0f, 6, 2.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(1292, 2557, KP_HEDGE, RS_LEFT, 14, 3.0f, 1, 0.2f, 0.3f, 10, 12, 0, 0),
    RULE(1300, 1730, KP_VILLA, RS_RIGHT, 70, 22.0f, 8, 3.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(1740, 1970, KP_HOUSE, RS_BOTH, 40, 18.0f, 6, 3.0f, 0.1f, 1, 2, -1, RF_ANYSIDE),
    RULE(2180, 2400, KP_HOUSE, RS_BOTH, 40, 18.0f, 6, 3.0f, 0.1f, 1, 2, -1, RF_ANYSIDE),
    RULE(1980, 2170, KP_BARN, RS_LEFT, 120, 12.0f, 6, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(2420, 2557, KP_CHALET, RS_LEFT, 60, 10.0f, 6, 2.0f, 0.1f, 0, 0, -1, 0),
    RULE(1292, 2557, KP_BENCH, RS_LEFT, 120, 1.5f, 6, 0.3f, 0.3f, 0, 0, 0, 0),

    /* ---- Hill Village 2557..3336 */
    RULE(2557, 3336, KP_TERRACE, RS_LEFT, 30, 3.0f, 0, 0.3f, 0.05f, 2, 4, -1, 0),
    RULE(2557, 3336, KP_HOUSE, RS_LEFT, 14, 3.2f, 1, 0.4f, 0.15f, 1, 3, -1, 0),
    RULE(2557, 3336, KP_VILLA, RS_LEFT, 48, 16.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(2557, 3336, KP_SHOPROW, RS_LEFT, 50, 3.4f, 0, 0.3f, 0.2f, 2, 3, -1, 0),
    RULE(2557, 3336, KP_ROCKFACE, RS_LEFT, 40, 12.0f, 4, 1.0f, 0.2f, 1.0f, 1.4f, 0, 0),
    RULE(2557, 3336, KP_UMBRELLAS, RS_LEFT, 56, -0.4f, 3, 0.3f, 0.2f, 0, 0, -1, 0),
    RULE(2557, 3336, KP_PLANTER, RS_LEFT, 22, -0.4f, 2, 0.1f, 0.3f, 0, 0, 0, 0),
    RULE(2557, 3336, KP_FLAGS, RS_BOTH, 28, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(2557, 3336, KP_BROAD, RS_RIGHT, 22, 2.8f, 3, 1.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(2557, 3336, KP_CYPRESS, RS_RIGHT, 16, 3.6f, 3, 1.0f, 0.2f, 1.2f, 1.8f, -1, 0),
    RULE(2557, 3336, KP_HEDGE, RS_RIGHT, 12, 0.8f, 1, 0.2f, 0.0f, 10, 12, 0, 0),
    RULE(2557, 3336, KP_ROCK, RS_RIGHT, 24, 5.0f, 4, 1.5f, 0.3f, 1.0f, 2.0f, 0, 0),
    RULE(2640, 3330, KP_KIOSK, RS_LEFT, 180, -1.8f, 8, 0, 0.0f, 0, 0, -1, 0),
    RULE(2557, 3336, KP_BENCH, RS_LEFT, 60, -1.6f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(2557, 3336, KP_BIN, RS_LEFT, 80, -1.0f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(2557, 3336, KP_HEDGE, RS_RIGHT, 18, 2.0f, 1, 0.2f, 0.4f, 10, 12, 0, 0),
    RULE(2557, 3336, KP_FIELD, RS_RIGHT, 40, 20.0f, 6, 2.0f, 0.2f, 0, 0, -1, RF_ANYSIDE),

    /* ---- the run down 3336..3664 */
    RULE(3336, 3664, KP_ROCKFACE, RS_LEFT, 26, 1.8f, 4, 0.4f, 0.1f, 1.0f, 1.5f, 0, 0),
    RULE(3336, 3664, KP_CYPRESS, RS_BOTH, 11, 3.0f, 2, 1.5f, 0.2f, 1.1f, 1.7f, -1, 0),
    RULE(3336, 3664, KP_BUSH, RS_BOTH, 9, 3.2f, 2, 1.5f, 0.2f, 0.8f, 1.3f, 0, 0),
    RULE(3336, 3664, KP_ROCK, RS_RIGHT, 18, 2.5f, 3, 1.0f, 0.3f, 0.8f, 1.7f, 0, 0),
    RULE(3336, 3664, KP_HEDGE, RS_RIGHT, 14, 1.0f, 1, 0.2f, 0.1f, 10, 12, 0, 0),
    RULE(3340, 3660, KP_VILLA, RS_LEFT, 64, 14.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(3336, 3664, KP_FIELD, RS_RIGHT, 40, 14.0f, 6, 2.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),

    /* ---- Plane Road 3664..4860 (viaduct overhead at 4028, farm yard, fork 4300..4750) */
    RULE(3664, 4860, KP_BROAD, RS_BOTH, 11, 2.0f, 1, 0.6f, 0.05f, 1.2f, 1.7f, -1, 0),
    RULE(3664, 4860, KP_FIELD, RS_BOTH, 38, 6.0f, 4, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(3664, 4860, KP_FIELD, RS_BOTH, 38, 6.0f, 4, 1.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(3664, 4860, KP_HEDGE, RS_BOTH, 16, 1.6f, 1, 0.2f, 0.15f, 12, 14, 0, 0),
    RULE(3700, 3990, KP_BARN, RS_RIGHT, 70, 14.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(3700, 3990, KP_GRAINELEV, RS_RIGHT, 200, 28.0f, 8, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(3700, 3990, KP_SILO, RS_LEFT, 140, 26.0f, 8, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(3700, 3990, KP_HOUSE, RS_LEFT, 60, 12.0f, 6, 3.0f, 0.1f, 1, 2, -1, 0),
    RULE(4060, 4300, KP_BARN, RS_LEFT, 110, 14.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(4060, 4300, KP_HOUSE, RS_RIGHT, 60, 14.0f, 6, 3.0f, 0.1f, 1, 2, -1, 0),
    RULE(3664, 4860, KP_CYPRESS, RS_BOTH, 30, 5.0f, 4, 1.5f, 0.3f, 1.2f, 1.7f, -1, 0),
    RULE(3664, 4860, KP_BUSH, RS_BOTH, 11, 4.2f, 3, 1.5f, 0.3f, 0.9f, 1.3f, 0, 0),
    RULE(3664, 4860, KP_HEDGE, RS_BOTH, 16, 1.8f, 1, 0.2f, 0.4f, 12, 14, 0, 0),
    RULE(4010, 4048, KP_ROCK, RS_BOTH, 16, 3.0f, 3, 1.0f, 0.2f, 0.8f, 1.5f, 0, RF_ANYSIDE),
    RULE(4760, 4860, KP_TERRACE, RS_RIGHT, 30, 12.0f, 0, 0.3f, 0.1f, 2, 3, -1, 0),

    /* ---- Ochre Gorge 4860..5741 */
    RULE(4860, 5150, KP_CYPRESS, RS_BOTH, 12, 3.0f, 2, 1.5f, 0.2f, 1.1f, 1.7f, -1, 0),
    RULE(4860, 5150, KP_ROCK, RS_BOTH, 18, 2.5f, 3, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(4860, 5150, KP_ROCKFACE, RS_RIGHT, 30, 4.0f, 4, 1.0f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(4860, 5150, KP_FIELD, RS_LEFT, 38, 8.0f, 4, 1.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(5150, 5300, KP_ROCKFACE, RS_BOTH, 20, 1.5f, 4, 0.5f, 0.1f, 1.2f, 1.7f, 0, 0),
    RULE(5150, 5300, KP_ROCK, RS_BOTH, 22, 5.0f, 3, 1.5f, 0.3f, 1.0f, 2.0f, 0, 0),
    RULE(5295, 5296, KP_PORTAL_ROCK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(5557, 5558, KP_PORTAL_ROCK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE | RF_FLIP),
    RULE(5560, 5741, KP_ROCKFACE, RS_BOTH, 20, 1.5f, 4, 0.5f, 0.1f, 1.2f, 1.7f, 0, 0),
    RULE(5560, 5741, KP_ROCK, RS_BOTH, 22, 5.0f, 3, 1.5f, 0.3f, 1.0f, 2.0f, 0, 0),
    RULE(5560, 5741, KP_CYPRESS, RS_BOTH, 14, 6.0f, 3, 3.0f, 0.2f, 1.2f, 1.7f, -1, 0),

    /* ---- Windmill Ridge 5741..6600 */
    RULE(5741, 6600, KP_ROCKFACE, RS_LEFT, 28, 1.8f, 4, 0.5f, 0.15f, 1.0f, 1.5f, 0, 0),
    RULE(5741, 6600, KP_CYPRESS, RS_BOTH, 12, 3.0f, 2, 1.5f, 0.2f, 1.1f, 1.7f, -1, 0),
    RULE(5741, 6600, KP_BUSH, RS_BOTH, 9, 3.2f, 2, 1.5f, 0.2f, 0.8f, 1.3f, 0, 0),
    RULE(5741, 6600, KP_ROCK, RS_RIGHT, 18, 2.5f, 3, 1.0f, 0.3f, 0.8f, 1.7f, 0, 0),
    RULE(5741, 6600, KP_HEDGE, RS_RIGHT, 14, 1.0f, 1, 0.2f, 0.1f, 10, 12, 0, 0),
    RULE(5760, 6000, KP_BARN, RS_RIGHT, 100, 20.0f, 6, 3.0f, 0.0f, 0, 0, -1, RF_ANYSIDE),
    RULE(5741, 6600, KP_FIELD, RS_RIGHT, 40, 14.0f, 6, 2.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(6000, 6330, KP_HOUSE, RS_LEFT, 56, 12.0f, 6, 3.0f, 0.1f, 1, 2, -1, 0),
    RULE(6000, 6330, KP_GRAINELEV, RS_LEFT, 240, 30.0f, 8, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(6333, 6600, KP_VILLA, RS_LEFT, 60, 12.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(5741, 6600, KP_HEDGE, RS_LEFT, 14, 3.0f, 1, 0.2f, 0.3f, 10, 12, 0, 0),

    /* ---- Olive Descent 6600..7978 */
    RULE(6600, 7978, KP_BUSH, RS_BOTH, 7, 3.2f, 2, 1.5f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(6600, 7978, KP_BROAD, RS_BOTH, 16, 4.0f, 3, 2.0f, 0.2f, 0.9f, 1.3f, -1, 0),
    RULE(6600, 7978, KP_FIELD, RS_BOTH, 38, 6.0f, 4, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(6600, 7978, KP_FIELD, RS_BOTH, 38, 6.0f, 4, 1.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(6600, 7978, KP_CYPRESS, RS_BOTH, 24, 5.0f, 3, 1.5f, 0.2f, 1.2f, 1.8f, -1, 0),
    RULE(6600, 7978, KP_HEDGE, RS_BOTH, 16, 1.6f, 1, 0.2f, 0.15f, 12, 14, 0, 0),
    RULE(6620, 7900, KP_VILLA, RS_RIGHT, 80, 14.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(6620, 7900, KP_BARN, RS_LEFT, 140, 16.0f, 8, 3.0f, 0.0f, 0, 0, -1, RF_ANYSIDE),
    RULE(6620, 7900, KP_ROCK, RS_BOTH, 22, 3.0f, 3, 1.5f, 0.3f, 0.8f, 1.7f, 0, 0),
    RULE(6620, 7900, KP_ROCKFACE, RS_RIGHT, 36, 3.0f, 4, 0.5f, 0.2f, 1.0f, 1.4f, 0, 0),
    RULE(6620, 7900, KP_HOUSE, RS_LEFT, 80, 22.0f, 8, 4.0f, 0.1f, 1, 2, -1, RF_ANYSIDE),
    RULE(6620, 7900, KP_HEDGE, RS_BOTH, 16, 1.8f, 1, 0.2f, 0.4f, 12, 14, 0, 0),

    /* ---- the return avenue 7978..8512 */
    RULE(7978, 8512, KP_CYPRESS, RS_BOTH, 9, 2.6f, 1, 0.5f, 0.05f, 1.2f, 1.7f, -1, 0),
    RULE(7978, 8512, KP_FIELD, RS_BOTH, 38, 5.0f, 4, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(7978, 8512, KP_HEDGE, RS_BOTH, 16, 1.6f, 1, 0.2f, 0.15f, 12, 14, 0, 0),
    RULE(7990, 8512, KP_VILLA, RS_BOTH, 60, 12.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(8000, 8512, KP_BUSH, RS_BOTH, 11, 4.0f, 3, 1.5f, 0.3f, 0.9f, 1.3f, 0, 0),
    RULE(8100, 8512, KP_FLAGS, RS_BOTH, 28, 0.6f, 1, 0, 0.1f, 6, 7, -1, 0),
    RULE(8300, 8512, KP_TERRACE, RS_RIGHT, 40, 8.0f, 0, 0.3f, 0.05f, 2, 3, -1, 0),
    /* ---- the route connectors (RF_CONN): vineyard, cypress rows and a farm hedge */
    RULE(0, 230, KP_CYPRESS, RS_BOTH, 12, 3.0f, 2, 1.0f, 0.15f, 1.2f, 1.7f, -1, RF_CONN),
    RULE(0, 230, KP_BUSH, RS_BOTH, 9, 4.0f, 3, 1.5f, 0.3f, 0.9f, 1.3f, 0, RF_CONN),
    RULE(0, 230, KP_HEDGE, RS_BOTH, 16, 1.8f, 1, 0.2f, 0.3f, 12, 14, 0, RF_CONN),
    RULE(0, 230, KP_FIELD, RS_BOTH, 38, 6.0f, 4, 1.0f, 0.1f, 0, 0, -1, RF_CONN),
    RULE(0, 230, KP_HOUSE, RS_RIGHT, 60, 14.0f, 6, 3.0f, 0.2f, 1, 2, -1, RF_CONN),
    RULE(0, 230, KP_ROCK, RS_BOTH, 30, 4.0f, 3, 1.5f, 0.3f, 0.8f, 1.5f, 0, RF_CONN),
};

static const WLandmark landmarks[] = {
    { KPL_WINDMILL, 2700.0f, -90.0f, 2.6f, 0.0f, 0.0f, 0.0f, 0 },
    { KPL_BELLTOWER, 1500.0f, -90.0f, 1.3f, 0.0f, 44.0f, 0.0f, 0 },
};

const WLoc LOC_terracotta_hills = {
    .id = "terracotta-hills", .name = "Terracotta Hills", .region = BR_REGION_COAST, .built = 1,
    .track = {
        .id = "terracotta-hills", .region = BR_REGION_COAST, .theme = 3, .traffic_class = 0, .inland = 1,
        .nkn = (int)(sizeof t_kn / sizeof t_kn[0]), .kn = t_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_FLAT, .side_r = BR_SIDE_FLAT, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = t_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 2, .kit = NULL, .nkit = 0,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.04f, .traffic_per_10s = 1.8f, .lap_estimate = 158.0f,
    },
    .theme = {
        .sky_zen = { 0x34, 0x6A, 0xB4, 255 }, .sky_mid = { 0xE6, 0xB4, 0x8C, 255 }, .sky_hor = { 0xFF, 0xE4, 0xB0, 255 },
        .fog = { 0xEC, 0xD4, 0xA8, 255 }, .fog0 = 200, .fog1 = 640,
        .key_dir = { 0.55f, 0.60f, 0.45f }, .key = { 0xFF, 0xE4, 0xB4, 255 }, .amb_up = { 0xB0, 0xC0, 0xE0, 255 }, .amb_dn = { 0x8A, 0x70, 0x56, 255 },
        .tun_key = { 0x4A, 0x3C, 0x2A, 255 }, .tun_up = { 0x9A, 0x7A, 0x50, 255 }, .tun_dn = { 0x6E, 0x58, 0x3A, 255 }, .tun_fog = { 0x2A, 0x1C, 0x10, 255 },
        .base = 0.92f, .base_tint = { 0xFF, 0xEE, 0xD4, 255 }, .lamp_col = { 0xFF, 0xC8, 0x86, 255 }, .lamp_mode = 0, .lamp_sp = 44,
        .stars = 0, .orb_dir = { 0.55f, 0.60f, 0.45f }, .orb_col = { 0xFF, 0xF0, 0xC8, 255 }, .orb_glow = { 0xFF, 0xD0, 0x90, 255 }, .orb_size = 300,
        .backdrop = 0, .ridge_tint = { 0xB8, 0x98, 0x90, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 130,
        .tun_pitch = 10.0f, .tun_amp = 0.55f, .tun_wall = { 255, 205, 150, 255 }, .shimmer = 0.0f,
    },
    .pal = {
        .wall = { 0xE8C898, 0xD9A064, 0xC4673A, 0xF0E4C8 }, .roof = { 0xB8482E, 0x8A4A3A }, .trim = 0xFFF4DC,
        .glass = { 0x3C5A78, 0x20324A }, .lit = { 0xFFD58A, 0xCFEAFF },
        .neon = { 0xFF7A3C, 0x38D6C8, 0xFFC040, 0xFF5A70 }, .awning = { 0x3F7A4A, 0xC4673A, 0xF4EAD0, 0xE0A030 },
        .paint = { 0x7A6A5A, 0xA83A2A, 0x3A6A4A, 0xF0E8D4 }, .leaf = { 0x2E5A32, 0x5E8E3A, 0xB4C45A },
        .bark = 0x5E4430, .rock = 0xC8A07A, .sand = 0xE0C088, .water0 = 0x4E7A52, .water1 = 0x8CB070, .accent = 0x3F7A4A,
        .lit_frac = 0.1f, .dusk = 0.1f,
    },
    .paint = sw_paint_terracotta,
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .link_out = { 7370, 8512 }, .link_in = { 0, 1016 },
    .landmark_name = "the water tower",
};

/* loc_silo_plains.c - SILO PLAINS, Iron Basin.  Open farmland under a stormy dusk: purple cloud banks with a gold slot of sky on the horizon, rain in
 * the air, a wind farm, grain silos, a long railway beside the road, a red truss bridge over a river, a small town, and a farm road that
 * kinks through hay bales.  The fastest location of the basin: sight lines are as long as the fog allows.
 *
 * SHAPE: a long racetrack, 8,690 m (lap about 150 s): two straights of 2.5 km and more joined by a tight east end and a looser west end.  The dog-leg
 * is a notch in the south straight (s = 5,614 to 6,262).  Route 1 "dog-leg cut" skips it: 6,280 over the line and round to 5,600, closed
 * by a long connector across the base of the notch.
 *
 *   s       set piece
 *   0       grain elevator start: elevator and silo bank on the left, a queue of lorries on the right, a left-hand bend
 *   500     turbine avenue (500 to 1,950): 20 turbines in a row, blades turning
 *   1900    level crossing (s = 2,100): the railway runs beside the road, a goods train on its deck above the road
 *   2400    the long straight (to 2,900): fence posts, fields, pylons and the storm ahead
 *   2950    truss bridge over the river (2,950 to 3,350): a red truss, a barge below
 *   3600    prairie sweep and the east bend (3,700 to 4,530)
 *   4650    small-town main street (4,650 to 5,320): 1 + 1, gas station, diner, shops, the water tower, a junction at 5,000
 *   5614    the farm dog-leg (to 6,262): hay bales, a barn, farm fences
 *   6300    second straight (6,300 to 7,900): rail overpass at 7,400, a hump at 7,150, turbines in the fields
 *   7900    silo cluster and the rail overpass over the road (8,100), then the bend back to the elevator */
#include "loc.h"
#include "kit_iron.h"

static const TCmd path[] = {
    T_ARC(232.7f, -29.5f), T_ARC(424.0f, -18.9f), T_ARC(941.7f, -14.6f), T_ARC(1955.5f, -8.5f), T_ARC(3170.1f, -5.2f),
    T_ARC(4278.0f, -3.9f), T_ARC(5158.0f, -3.2f), T_ARC(5734.0f, -2.9f), T_STRAIGHT(1.2f), T_ARC(5964.0f, -2.8f),
    T_ARC(5830.0f, -2.9f), T_ARC(5342.0f, -3.1f), T_ARC(4536.0f, -3.7f), T_ARC(3478.0f, -4.8f), T_ARC(2277.0f, -7.3f),
    T_ARC(1127.0f, -14.2f), T_ARC(494.0f, -17.4f), T_ARC(257.0f, -26.8f), T_ARC(223.0f, -38.6f), T_ARC(401.0f, -18.6f),
    T_ARC(860.0f, -14.7f), T_ARC(1804.0f, -9.2f), T_ARC(3020.0f, -5.5f), T_ARC(4319.0f, -3.8f), T_ARC(596.0f, 4.8f),
    T_ARC(85.0f, 13.5f), T_ARC(58.0f, 29.5f), T_ARC(156.0f, 11.0f), T_ARC(5598.0f, -0.5f), T_ARC(136.0f, -12.6f),
    T_ARC(59.0f, -38.8f), T_ARC(210.0f, -8.2f), T_ARC(1240.0f, -7.4f), T_ARC(83.0f, -13.8f), T_ARC(44.0f, -38.6f),
    T_ARC(129.0f, -13.3f), T_STRAIGHT(28.9f), T_ARC(125.0f, 13.7f), T_ARC(46.0f, 25.0f), T_ARC(54.0f, 21.3f), T_ARC(226.0f, 7.6f),
    T_ARC(9365.0f, -1.8f), T_ARC(5919.0f, -2.8f), T_ARC(5555.0f, -3.0f), T_ARC(4856.0f, -3.4f), T_ARC(3879.0f, -4.3f),
    T_ARC(2714.0f, -6.1f), T_ARC(1504.0f, -11.0f), T_ARC(684.0f, -15.9f), T_ARC(330.0f, -20.8f), T_ARC(216.0f, -23.8f),
    T_END
};

static const WKnot kn[] = {
    { 0, 3.0f, 0 }, { 2700, 3.0f, 0 }, { 2950, 9.0f, 0 }, { 3350, 9.0f, 0 }, { 3620, 3.0f, 0 }, { 6800, 3.0f, 0 },
    { 7150, 7.0f, 0 }, { 7500, 3.0f, 0 }, { 8687, 3.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 2950, 3350 }, { BR_TF_VIADUCT, 2950, 3350 },
};
static const WSide sd[] = {
    { 2900, 3400, BR_SIDE_WATER, BR_SIDE_WATER },
};
static const WProfile prof[] = {
    /* 0 highway: 2 + 2 across a grass verge */
    { 2, 2, 3.7f, 4.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 1 farm road: 1 + 1 */
    { 1, 1, 4.2f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.5f, 2.5f, 0, 0, PF_NOARROWS },
    /* 2 main street: 1 + 1 with wide pavements */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.5f, 3.5f, 0, 0, 0 },
    /* 3 truss bridge deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 4 the crossing street in town */
    { 1, 1, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 2940, 3, 20 }, { 3360, 0, 20 }, { 4650, 2, 40 }, { 5330, 0, 40 }, { 5560, 1, 40 }, { 6330, 0, 50 },
};
static const WJunc sp_jn[] = { { 5000, 90.0f, 4, 160.0f, 30.0f, 4.0f } };
static const WKitSec kit[] = { { 4650, 5330, KIT_TOWN } };
static const WOver ov[] = {
    { 20, 24, OV_GANTRY }, { 2100, 2126, OV_RAIL }, { 3010, 3290, OV_TRUSS }, { 7400, 7426, OV_RAIL }, { 8100, 8126, OV_RAIL },
    { 1000, 1004, OV_GANTRY }, { 4000, 4004, OV_GANTRY }, { 6700, 6704, OV_GANTRY },
};
static const WRoute routes[] = { { "dog-leg cut", ROUTE_RANGE_LOOP, 6280, 5600, 690.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 8700, KP_LAMP_DOUBLE, RS_BOTH, 60, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),
    RULE(0, 8700, KP_FARMFENCE, RS_BOTH, 22, 6.0f, 0, 0, 0.0f, 12, 12, 0, 0),
    RULE(0, 8700, KP_FIELD, RS_BOTH, 60, 12.0f, 3, 1.0f, 0.0f, 30, 44, -1, 0),

    /* ---- Grain elevator start 0..500 */
    RULE(10, 500, KP_GRAINELEV, RS_LEFT, 150, 26.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 500, KP_SILO, RS_LEFT, 40, 18.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 500, KP_REEFERS, RS_RIGHT, 50, 12.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 500, KP_BARN, RS_RIGHT, 140, 40.0f, 5, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 500, KP_PYLON, RS_RIGHT, 220, 22.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Turbine avenue 500..1950: 20 turbines, one every 72 m, alternating sides */
    RULE(500, 1950, KP_TURBINE, RS_ALT, 72, 28.0f, 0, 0, 0.0f, 40, 50, 0, 0),
    RULE(500, 1950, KP_BUSH, RS_BOTH, 50, 9.0f, 4, 2.0f, 0.3f, 1.0f, 1.3f, 0, 0),
    RULE(500, 1950, KP_PINE, RS_BOTH, 30, 13.0f, 6, 3.0f, 0.15f, 1.0f, 1.5f, 0, 0),           /* windbreak rows along the avenue */
    RULE(500, 1950, KP_BARN, RS_RIGHT, 190, 34.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(500, 1950, KP_HOUSE, RS_LEFT, 170, 36.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(500, 1950, KP_PYLON, RS_LEFT, 260, 30.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Level crossing and railway 1950..2500 */
    RULE(1950, 2500, KP_RAILTRACK, RS_RIGHT, 30, 14.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(1950, 2500, KP_RAILTRACK, RS_LEFT, 30, 14.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(2100, 2130, KP_TRAIN, RS_MEDIAN, 40, 0, 0, 0, 0.0f, 0, 0, -1, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(1950, 2500, KP_LIGHTTOWER, RS_BOTH, 120, 8.0f, 4, 0, 0.0f, 20, 24, 0, 0),
    RULE(1950, 2500, KP_BARN, RS_LEFT, 150, 40.0f, 5, 3.0f, 0.0f, 0, 0, -1, 0),

    /* ---- The long straight 2500..2900 and the prairie sweep 3600..3700 */
    RULE(2500, 2900, KP_PYLON, RS_RIGHT, 140, 26.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(2500, 2900, KP_TURBINE, RS_LEFT, 110, 60.0f, 10, 8.0f, 0.0f, 44, 52, 0, 0),
    RULE(2500, 2900, KP_BROAD, RS_RIGHT, 50, 14.0f, 6, 3.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(2500, 2900, KP_PINE, RS_LEFT, 36, 14.0f, 6, 3.0f, 0.15f, 1.0f, 1.5f, 0, 0),
    RULE(2500, 2900, KP_BARN, RS_LEFT, 150, 40.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),

    /* ---- River bridge 2900..3400: barge below, trusses above */
    RULE(2950, 3350, KP_LIGHTTOWER, RS_BOTH, 130, 1.0f, 4, 0, 0.0f, 20, 24, 0, RF_DECK),
    RULE(2950, 3350, KP_SHIP, RS_LEFT, 400, 24.0f, 0, 0, 0.0f, 0, 0, -1, RF_WATER),
    RULE(2950, 3350, KP_REEDS, RS_BOTH, 30, 40.0f, 4, 2.0f, 0.2f, 1.0f, 1.4f, -1, RF_WATER),

    /* ---- Prairie and the east bend 3400..4650 */
    RULE(3400, 4650, KP_TURBINE, RS_LEFT, 150, 55.0f, 12, 8.0f, 0.0f, 44, 52, 0, 0),
    RULE(3400, 4650, KP_BARN, RS_RIGHT, 220, 36.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(3400, 4650, KP_SILO, RS_RIGHT, 100, 30.0f, 6, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3400, 4650, KP_BROAD, RS_BOTH, 60, 12.0f, 6, 3.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(3400, 4650, KP_PINE, RS_BOTH, 34, 14.0f, 6, 3.0f, 0.15f, 1.0f, 1.5f, 0, 0),
    RULE(3400, 4650, KP_HOUSE, RS_LEFT, 190, 34.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(3400, 4650, KP_PYLON, RS_LEFT, 240, 28.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Small-town main street 4650..5330 */
    RULE(4650, 5330, KP_SHOPROW, RS_BOTH, 46, 8.0f, 2, 1.0f, 0.0f, 2, 3, -1, 0),
    RULE(4650, 5330, KP_HOUSE, RS_BOTH, 36, 20.0f, 2, 1.0f, 0.2f, 0, 0, -1, 0),
    RULE(4650, 5330, KP_PETROL, RS_RIGHT, 260, 10.0f, 10, 1.0f, 0.0f, 0, 0, 0, 0),
    RULE(4650, 5330, KP_WATERTOWER, RS_LEFT, 420, 26.0f, 10, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(4650, 5330, KP_KIOSK, RS_LEFT, 120, 5.0f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(4650, 5330, KP_BUSSTOP, RS_RIGHT, 150, 5.0f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(4650, 5330, KP_BROAD, RS_BOTH, 24, 6.0f, 3, 1.0f, 0.3f, 1.0f, 1.3f, 0, 0),
    RULE(4650, 5330, KP_BENCH, RS_BOTH, 60, 4.0f, 4, 0, 0.3f, 0, 0, 0, 0),

    /* ---- Farm dog-leg 5330..6330: hay bales, barns, fences */
    RULE(5330, 6330, KP_BARN, RS_BOTH, 120, 26.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(5330, 6330, KP_ROCK, RS_BOTH, 22, 6.5f, 3, 1.0f, 0.1f, 0.7f, 1.0f, 0, 0),
    RULE(5330, 6330, KP_BUSH, RS_BOTH, 40, 8.0f, 4, 2.0f, 0.3f, 1.0f, 1.3f, 0, 0),

    /* ---- Second straight 6330..7900 */
    RULE(6330, 7900, KP_TURBINE, RS_ALT, 160, 46.0f, 12, 8.0f, 0.0f, 44, 52, 0, 0),
    RULE(6330, 7900, KP_PYLON, RS_RIGHT, 200, 24.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(6330, 7900, KP_BARN, RS_LEFT, 240, 36.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(6330, 7900, KP_BROAD, RS_BOTH, 60, 12.0f, 6, 3.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(6330, 7900, KP_PINE, RS_BOTH, 36, 14.0f, 6, 3.0f, 0.15f, 1.0f, 1.5f, 0, 0),
    RULE(6330, 7900, KP_SILO, RS_RIGHT, 150, 40.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(6330, 7900, KP_HOUSE, RS_LEFT, 200, 34.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(7350, 7480, KP_RAILTRACK, RS_BOTH, 30, 14.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(7400, 7430, KP_TRAIN, RS_MEDIAN, 40, 0, 0, 0, 0.0f, 0, 0, -1, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),

    /* ---- Silo cluster and rail overpass 7900..8700 */
    RULE(7900, 8700, KP_SILO, RS_BOTH, 46, 20.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(7900, 8700, KP_GRAINELEV, RS_RIGHT, 190, 30.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(8000, 8250, KP_RAILTRACK, RS_BOTH, 30, 14.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(8100, 8130, KP_TRAIN, RS_MEDIAN, 40, 0, 0, 0, 0.0f, 0, 0, -1, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(7900, 8700, KP_REEFERS, RS_LEFT, 60, 14.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(7900, 8700, KP_LIGHTTOWER, RS_BOTH, 120, 6.0f, 4, 0, 0.0f, 20, 24, 0, 0),
    /* ---- the dog-leg cut's long connector (RF_CONN): fields, barns, a silo, pylons, turbines and a tree belt */
    RULE(0, 570, KP_BARN, RS_BOTH, 130, 24.0f, 8, 3.0f, 0.0f, 0, 0, -1, RF_CONN),
    RULE(0, 570, KP_SILO, RS_RIGHT, 90, 22.0f, 6, 2.0f, 0.0f, 0, 0, -1, RF_CONN),
    RULE(0, 570, KP_PYLON, RS_LEFT, 170, 24.0f, 10, 3.0f, 0.0f, 0, 0, 0, RF_CONN),
    RULE(0, 570, KP_TURBINE, RS_ALT, 150, 46.0f, 12, 8.0f, 0.0f, 44, 52, 0, RF_CONN),
    RULE(0, 570, KP_BROAD, RS_BOTH, 40, 10.0f, 6, 3.0f, 0.2f, 1.0f, 1.4f, -1, RF_CONN),
    RULE(0, 570, KP_BUSH, RS_BOTH, 30, 8.0f, 4, 2.0f, 0.3f, 1.0f, 1.3f, 0, RF_CONN),
    RULE(0, 570, KP_REEFERS, RS_RIGHT, 80, 14.0f, 3, 1.0f, 0.3f, 0, 0, -1, RF_CONN),
    RULE(0, 570, KP_LIGHTTOWER, RS_BOTH, 130, 8.0f, 4, 0, 0.0f, 20, 24, 0, RF_CONN),
};

/* the grain elevator and the water tower: far-visible landmarks */
static const WLandmark landmarks[] = {
    { KP_GRAINELEV, 150.0f, 70.0f, 2.2f, 0.0f, 0, 0, 0 },
    { KP_WATERTOWER, 5000.0f, -90.0f, 1.8f, 0.0f, 0, 0, 0 },
    { KP_SILO, 8350.0f, 60.0f, 2.0f, 20.0f, 0, 0, 0 },
};

const WLoc LOC_silo_plains = {
    .id = "silo-plains", .name = "Silo Plains", .region = BR_REGION_CITY, .built = 1,
    .track = {
        .id = "silo-plains", .region = BR_REGION_CITY, .theme = 3, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof kn / sizeof kn[0]), .kn = kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_FLAT, .side_r = BR_SIDE_FLAT, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = NULL, .nbr = 0, .jn = sp_jn, .njn = 1, .xg = NULL, .nxg = 0,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.03f, .traffic_per_10s = 3.0f, .lap_estimate = 150.0f,
    },
    .theme = {
        .sky_zen = { 0x1E, 0x18, 0x3C, 255 }, .sky_mid = { 0x5E, 0x3C, 0x6E, 255 }, .sky_hor = { 0xF0, 0x9A, 0x50, 255 },
        .fog = { 0x70, 0x54, 0x74, 255 }, .fog0 = 90, .fog1 = 400,
        .key_dir = { -0.55f, 0.30f, 0.60f }, .key = { 0xFF, 0xB0, 0x70, 255 }, .amb_up = { 0x78, 0x6C, 0x98, 255 }, .amb_dn = { 0x4A, 0x3C, 0x48, 255 },
        .tun_key = { 0x80, 0x68, 0x50, 255 }, .tun_up = { 0xC0, 0xA0, 0x78, 255 }, .tun_dn = { 0x78, 0x68, 0x60, 255 }, .tun_fog = { 0x20, 0x18, 0x1C, 255 },
        .base = 0.60f, .base_tint = { 0xFF, 0xD8, 0xB0, 255 }, .lamp_col = { 0xFF, 0xC8, 0x80, 255 }, .lamp_mode = 1, .lamp_sp = 60,
        .stars = 0, .orb_dir = { -0.55f, 0.10f, 0.60f }, .orb_col = { 0xFF, 0xC8, 0x90, 255 }, .orb_glow = { 0xFF, 0x90, 0x58, 255 }, .orb_size = 300,
        .backdrop = 2, .ridge_tint = { 0x58, 0x44, 0x68, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 70,
        .wet = 0.45f, .weather = WW_RAIN, .weather_amt = 0.40f,
        .tun_pitch = 9.0f, .tun_amp = 0.5f, .tun_wall = { 210, 190, 170, 255 },
        .haze = { 0x84, 0x60, 0x70, 255 },
    },
    .pal = {
        .wall = { 0xB8A486, 0x9A4A38, 0xC8C0B0, 0x7A7468 }, .roof = { 0x5A4A44, 0x7A3A30 }, .trim = 0xE8E0D0,
        .glass = { 0x4A5A78, 0x20283C }, .lit = { 0xFFC870, 0xFFE8B0 },
        .neon = { 0xE83A30, 0xFFC020, 0xF0F0E8, 0x40B0FF }, .awning = { 0xC03A2A, 0xE8B020, 0x3A5A44, 0xE8E0D0 },
        .paint = { 0xE8E8E4, 0xB8302A, 0x3A4A5A, 0xD8A820 }, .leaf = { 0x3A4A22, 0x66742C, 0xB09A3C },
        .bark = 0x4A3A2E, .rock = 0x7A7468, .sand = 0xC0A860, .water0 = 0x2A2C48, .water1 = 0x6A5C80, .accent = 0xD8A820,
        .lit_frac = 0.45f, .dusk = 0.70f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .paint = iron_paint_silo,
    .link_out = { 7200, 8300 }, .link_in = { 0, 900 },
    .landmark_name = "the grain elevator",
};

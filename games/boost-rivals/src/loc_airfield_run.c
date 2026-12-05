/* loc_airfield_run.c - AIRFIELD RUN, Iron Basin.  A regional airport at first light: pale mist lying on the apron, a low sun, runway lights in white,
 * green and blue, hangars with big dark doors, a control tower that you see from half the lap, a fuel farm and, at the end, a spiral
 * ramp round a car park that drops under a runway.
 *
 * SHAPE: a loop with one inner twist, 7,500 m (lap about 130 s).  The big outer lobe is a long, fast, nearly straight perimeter road
 * (radius 800 to 1,400 m); the inner twist is the car-park spiral (radius down to 33 m).  The road crosses itself once, at 67 degrees:
 * the runway viaduct (s = 6,447, 13.5 m up, carrying a row of runway lights) passes over the runway underpass tunnel (s = 7,033, 4 m).
 * Route 1 "apron cut" skips the spiral and the tunnel: 7,150 over the line and round to 6,150, closed by a 150 m connector.
 *
 *   s       set piece
 *   0       terminal forecourt: 3 + 3 approach, a canopy over the road, flags, the glass terminal, a car-park deck, start
 *   330     perimeter fence straight beside the main runway: 2 + 2, runway lights on the left, a plane rolling out beyond the fence
 *   1150    taxiway crossing: a signalled junction, aircraft held on either side, blue taxiway lights
 *   1700    hangar row (s = 1,700 to 2,600): apron road 1 + 1 with huge doors and light spill; fork: the right branch skips the apron
 *   2600    control tower bend: the tower (landmark), terminal two and a long gentle left
 *   3300    main runway straight (3,300 to 4,500): 2 + 2, approach lights, windsocks, a plane at the threshold
 *   4500    fuel farm: round tanks and pipe racks, a petrol depot, a fire-service road bend (5,500 to 6,000)
 *   6150    ramp up to the runway viaduct (6,350 to 6,560), runway lights on the deck
 *   6620    the car-park spiral: R 33 to R 360 left-hander round the deck, falling to the tunnel
 *   6990    runway underpass: a 300 m tunnel, then back to the forecourt */
#include "loc.h"
#include "kit_iron.h"

static const TCmd path[] = {
    T_ARC(587.6f, -28.3f), T_ARC(838.1f, -19.8f), T_ARC(1092.3f, -15.2f), T_ARC(1281.6f, -13.0f), T_ARC(1374.0f, -12.1f),
    T_ARC(1366.2f, -12.2f), T_ARC(1276.3f, -13.0f), T_ARC(1138.6f, -14.6f), T_ARC(997.2f, -16.7f),
    T_ARC(897.2f, -18.5f), T_ARC(871.2f, -19.1f), T_ARC(927.8f, -17.9f), T_ARC(1048.4f, -15.9f), T_ARC(1193.9f, -13.9f),
    T_ARC(1318.3f, -12.6f), T_ARC(1380.2f, -12.0f), T_ARC(1351.1f, -12.3f), T_ARC(1220.1f, -13.6f), T_ARC(1000.5f, -16.6f),
    T_ARC(737.5f, -22.5f), T_ARC(513.0f, -32.4f), T_ARC(400.4f, -41.5f), T_STRAIGHT(5.7f), T_ARC(325.4f, -37.0f),
    T_ARC(183.1f, -25.0f), T_ARC(82.6f, -27.8f), T_ARC(41.4f, -27.7f), T_ARC(33.0f, -52.1f), T_ARC(59.8f, -28.7f),
    T_ARC(127.2f, -22.5f), T_ARC(240.5f, -23.8f), T_ARC(361.6f, -45.9f), T_ARC(432.8f, -35.7f),
    T_END
};

static const WKnot kn[] = {
    { 0, 5.0f, 0 }, { 1700, 5.0f, 0 }, { 2300, 9.0f, 0 }, { 3000, 9.0f, 0 }, { 3700, 5.0f, 0 }, { 6000, 5.0f, 0 },
    { 6350, 13.5f, 0 }, { 6560, 13.5f, 0 }, { 6960, 4.0f, 0 }, { 7240, 4.0f, 0 }, { 7400, 5.0f, 0 }, { 7511, 5.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 6350, 6560 }, { BR_TF_VIADUCT, 6350, 6560 },
    { BR_TF_TUNNEL, 6990, 7290 },
};
static const WProfile prof[] = {
    /* 0 terminal approach: 3 + 3 with a kerbed verge */
    { 3, 3, 3.6f, 3.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.5f, 3.5f, 0, 0, 0 },
    /* 1 perimeter road: 2 + 2 */
    { 2, 2, 3.6f, 2.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 2 apron road: 1 + 1 with painted lines and a kerbed verge */
    { 1, 1, 4.4f, 1.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_NOARROWS },
    /* 3 viaduct deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 4 runway underpass */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 5 apron bypass (one way, two lanes) */
    { 0, 2, 3.5f, 0, MED_NONE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, PF_NOARROWS },
    /* 6 the taxiway street */
    { 1, 1, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
    /* 7 fuel farm road */
    { 2, 2, 3.5f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.5f, 2.5f, 0, 0, 0 },
    /* 8 the car-park spiral: 1 + 1 */
    { 1, 1, 4.0f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 330, 1, 80 }, { 1180, 1, 0 }, { 1700, 2, 50 }, { 2600, 1, 60 }, { 3300, 1, 0 }, { 4500, 7, 60 }, { 6000, 1, 60 },
    { 6340, 3, 20 }, { 6570, 8, 40 }, { 6990, 4, 20 }, { 7300, 1, 50 }, { 7420, 0, 60 },
};
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 38.0f }, { 0.88f, 10.0f } };
static const WBranch br[] = { { 1700, 2600, 5, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc af_jn[] = { { 1420, 90.0f, 6, 200.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 6447, 7033 } };
static const WKitSec kit[] = { { 0, 330, KIT_BOULEVARD }, { 4500, 6000, KIT_PORT } };
static const WOver ov[] = {
    { 40, 90, OV_CANOPY }, { 20, 24, OV_GANTRY }, { 600, 604, OV_GANTRY }, { 2640, 2644, OV_GANTRY }, { 3400, 3404, OV_GANTRY },
    { 4500, 4504, OV_GANTRY }, { 5400, 5404, OV_GANTRY }, { 7340, 7344, OV_GANTRY },
};
static const WRoute routes[] = { { "apron cut", ROUTE_RANGE_LOOP, 7150, 6150, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7511, KP_LAMP_DOUBLE, RS_BOTH, 42, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Terminal forecourt 0..330 */
    RULE(10, 330, KP_HOTEL, RS_LEFT, 64, 18.0f, 3, 1.0f, 0.0f, 5, 7, -1, 0),
    RULE(10, 330, KP_PARKDECK, RS_RIGHT, 90, 26.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 330, KP_FLAGS, RS_BOTH, 30, 4.2f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(10, 330, KP_PLANTER, RS_BOTH, 26, 3.0f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(10, 330, KP_BUSSTOP, RS_LEFT, 80, 5.0f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(10, 330, KP_KIOSK, RS_RIGHT, 100, 7.0f, 4, 0, 0.3f, 0, 0, 0, 0),
    RULE(10, 330, KP_BUSH, RS_BOTH, 24, 6.0f, 3, 1.0f, 0.3f, 1.0f, 1.2f, 0, 0),

    /* ---- Perimeter fence straight 330..1150: runway lights and a plane beyond the fence */
    RULE(330, 1150, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(330, 1150, KP_RUNWAYLIGHTS, RS_LEFT, 36, 12.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(330, 1150, KP_AIRCRAFT, RS_LEFT, 120, 30.0f, 8, 4.0f, 0.0f, 0, 0, -1, 0),
    RULE(330, 1150, KP_HANGAR, RS_RIGHT, 56, 15.0f, 4, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(330, 1150, KP_WINDSOCK, RS_BOTH, 140, 9.0f, 20, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(330, 1150, KP_LIGHTTOWER, RS_RIGHT, 130, 5.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(330, 1150, KP_BUSH, RS_RIGHT, 36, 8.0f, 4, 2.0f, 0.2f, 1.0f, 1.3f, 0, 0),

    /* ---- Taxiway crossing 1150..1700 */
    RULE(1150, 1700, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(1150, 1700, KP_AIRCRAFT, RS_BOTH, 120, 24.0f, 8, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(1150, 1700, KP_RUNWAYLIGHTS, RS_BOTH, 36, 12.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(1150, 1700, KP_LIGHTTOWER, RS_BOTH, 110, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(1150, 1700, KP_CONES, RS_BOTH, 90, 0.7f, 4, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(1150, 1700, KP_WINDSOCK, RS_LEFT, 300, 10.0f, 20, 2.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Hangar row 1700..2600: doors on the left, parked jets beyond the bypass on the right */
    RULE(1700, 2600, KP_HANGAR, RS_LEFT, 40, 13.0f, 2, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(1700, 2600, KP_AIRCRAFT, RS_RIGHT, 80, 56.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(1700, 2600, KP_LIGHTTOWER, RS_BOTH, 90, 6.0f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(1700, 2600, KP_CONES, RS_LEFT, 70, 0.7f, 4, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(1700, 2600, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(1700, 2600, KP_BUSH, RS_LEFT, 30, 6.0f, 3, 1.0f, 0.5f, 1.0f, 1.2f, 0, 0),

    /* ---- Control tower bend 2600..3300 */
    RULE(2600, 3300, KP_HOTEL, RS_LEFT, 80, 30.0f, 3, 2.0f, 0.0f, 4, 6, -1, 0),
    RULE(2600, 3300, KP_PARKDECK, RS_LEFT, 150, 42.0f, 4, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(2600, 3300, KP_AIRCRAFT, RS_RIGHT, 100, 30.0f, 6, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(2600, 3300, KP_RUNWAYLIGHTS, RS_RIGHT, 36, 12.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(2600, 3300, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(2600, 3300, KP_BROAD, RS_LEFT, 34, 9.0f, 4, 2.0f, 0.2f, 1.0f, 1.3f, -1, 0),
    RULE(2600, 3300, KP_LIGHTTOWER, RS_BOTH, 110, 6.0f, 4, 0, 0.0f, 24, 28, 0, 0),

    /* ---- Main runway straight 3300..4500 */
    RULE(3300, 4500, KP_RUNWAYLIGHTS, RS_BOTH, 36, 12.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(3300, 4500, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(3300, 4500, KP_AIRCRAFT, RS_LEFT, 170, 32.0f, 10, 4.0f, 0.0f, 0, 0, -1, 0),
    RULE(3300, 4500, KP_WINDSOCK, RS_BOTH, 200, 10.0f, 20, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(3300, 4500, KP_MAST, RS_BOTH, 120, 8.0f, 12, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(3300, 4500, KP_HANGAR, RS_RIGHT, 60, 16.0f, 4, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3300, 4500, KP_BUSH, RS_RIGHT, 40, 10.0f, 4, 2.0f, 0.2f, 1.0f, 1.3f, 0, 0),

    /* ---- Fuel farm 4500..6000 */
    RULE(4500, 6000, KP_TANK, RS_BOTH, 46, 14.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(4500, 6000, KP_PIPERACK, RS_LEFT, 120, 9.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(4500, 6000, KP_PETROL, RS_RIGHT, 220, 12.0f, 10, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(4500, 6000, KP_REEFERS, RS_RIGHT, 80, 34.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(4500, 6000, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(4500, 6000, KP_LIGHTTOWER, RS_BOTH, 100, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(4500, 6000, KP_CONES, RS_RIGHT, 90, 0.7f, 6, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Ramp to the viaduct 6000..6350 and the deck 6350..6560 */
    RULE(6000, 6340, KP_TANK, RS_RIGHT, 90, 20.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(6000, 6340, KP_LIGHTTOWER, RS_BOTH, 120, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(6350, 6560, KP_RUNWAYLIGHTS, RS_BOTH, 36, 2.0f, 0, 0, 0.0f, 0, 0, -1, RF_DECK),

    /* ---- The car-park spiral 6560..6990 */
    RULE(6570, 6990, KP_PARKDECK, RS_RIGHT, 110, 22.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(6570, 6990, KP_PLANTER, RS_LEFT, 26, 2.5f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(6570, 6990, KP_BOLLARDS, RS_RIGHT, 24, 2.2f, 0, 0, 0.1f, 0, 0, 0, 0),
    RULE(6570, 6990, KP_LIGHTTOWER, RS_RIGHT, 90, 5.0f, 4, 0, 0.0f, 22, 26, 0, 0),

    /* ---- Runway underpass and the run back to the forecourt 7300..7511 */
    RULE(7300, 7511, KP_HOTEL, RS_LEFT, 70, 20.0f, 3, 1.0f, 0.0f, 5, 7, -1, 0),
    RULE(7300, 7511, KP_PARKDECK, RS_RIGHT, 100, 28.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(7300, 7511, KP_FLAGS, RS_BOTH, 36, 4.2f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(7300, 7511, KP_PLANTER, RS_BOTH, 30, 3.0f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
};

/* the control tower, tall and white with a beacon: visible from the far end of the perimeter */
static const WLandmark landmarks[] = {
    { KP_LIGHTHOUSE, 2900.0f, -80.0f, 3.2f, 0.0f, 0, 0, 0 },
    { KP_LIGHTHOUSE, 2960.0f, -120.0f, 1.8f, 30.0f, 0, 0, 0 },
};

const WLoc LOC_airfield_run = {
    .id = "airfield-run", .name = "Airfield Run", .region = BR_REGION_CITY, .built = 1,
    .track = {
        .id = "airfield-run", .region = BR_REGION_CITY, .theme = 3, .traffic_class = 1,
        .nkn = (int)(sizeof kn / sizeof kn[0]), .kn = kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = 0, .sd = NULL, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = af_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.035f, .traffic_per_10s = 3.0f, .lap_estimate = 130.0f,
    },
    .theme = {
        .sky_zen = { 0x58, 0x7E, 0xC0, 255 }, .sky_mid = { 0xC4, 0xB8, 0xD4, 255 }, .sky_hor = { 0xFF, 0xDC, 0xBC, 255 },
        .fog = { 0xD8, 0xD6, 0xE0, 255 }, .fog0 = 40, .fog1 = 340,
        .key_dir = { -0.75f, 0.22f, 0.50f }, .key = { 0xFF, 0xD8, 0xB0, 255 }, .amb_up = { 0xB8, 0xC4, 0xE0, 255 }, .amb_dn = { 0x90, 0x88, 0x90, 255 },
        .tun_key = { 0x90, 0x98, 0xA0, 255 }, .tun_up = { 0xC8, 0xD0, 0xD8, 255 }, .tun_dn = { 0x88, 0x90, 0x98, 255 }, .tun_fog = { 0x30, 0x34, 0x3C, 255 },
        .base = 0.80f, .base_tint = { 0xF4, 0xF0, 0xF4, 255 }, .lamp_col = { 0xFF, 0xE8, 0xC0, 255 }, .lamp_mode = 1, .lamp_sp = 42,
        .stars = 0, .orb_dir = { -0.75f, 0.12f, 0.50f }, .orb_col = { 0xFF, 0xF0, 0xD0, 255 }, .orb_glow = { 0xFF, 0xC8, 0x98, 255 }, .orb_size = 360,
        .backdrop = 1, .ridge_tint = { 0xA8, 0xA8, 0xC0, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 90,
        .wet = 0.10f, .weather = WW_FOG, .weather_amt = 0.60f,
        .tun_pitch = 8.0f, .tun_amp = 0.4f, .tun_wall = { 200, 204, 208, 255 },
        .haze = { 0xE0, 0xDC, 0xE4, 255 },
    },
    .pal = {
        .wall = { 0xC8CCD0, 0xB0B4B8, 0xE8E8EA, 0x9CA4AC }, .roof = { 0x70767E, 0xA8ACB0 }, .trim = 0xF0F0F0,
        .glass = { 0x5A7E96, 0x2A3A48 }, .lit = { 0xFFE4A8, 0xE8F4FF },
        .neon = { 0xE83030, 0xF4F4F4, 0x30D870, 0x3890FF }, .awning = { 0xE83030, 0xF0F0F0, 0x3A4A5E, 0xE8B020 },
        .paint = { 0xF0F0F0, 0x30343E, 0xE83030, 0xF0C020 }, .leaf = { 0x3C5A30, 0x5E7C3C, 0x8CA050 },
        .bark = 0x4E4034, .rock = 0x8A8A88, .sand = 0xB8AC94, .water0 = 0x3A506A, .water1 = 0x7C98B0, .accent = 0xE83030,
        .lit_frac = 0.25f, .dusk = 0.12f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .paint = iron_paint_airfield,
    .link_out = { 4900, 6000 }, .link_in = { 0, 900 },
    .landmark_name = "the control tower",
};

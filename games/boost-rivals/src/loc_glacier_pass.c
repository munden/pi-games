/* loc_glacier_pass.c - GLACIER PASS, Frost and Wild.  A blue-dawn snow pass: a 3+3 valley motorway that climbs under gantries and
 * snow-laden spruce, a cliff bend, four hairpins, a viewpoint under a glacier wall, a 1.2 km tunnel with a daylight hall, a ski village
 * with a gondola over the street, a steep descent past the snow ploughs, a long bridge over a frozen gorge, a lobe of three avalanche
 * galleries and the motorway back down to the valley.
 *
 * SHAPE: a figure eight, 9,356 m.  The gorge bridge (s = 6,333) passes over the valley motorway (s = 8,621) at about 75 degrees.
 * Route 1 "gallery loop" (s = 6,540 to 8,400, closed by a connector) is the lobe of galleries alone: the shortcut.
 *
 *   s       set piece
 *   0       start line on the valley motorway (3 + 3, barrier median), hamlet and lift station left, gantries
 *   1604    Cliff Bend: a 88 degree right bend under a ledged rock wall, the road shelf over a drop
 *   2062    Hairpin Stack: four R55 switchbacks with red-white posts, snow fences and a chalet
 *   3383    Glacier Viewpoint: ice wall on the inside of a 95 degree right bend, the glacier tongue (landmark peak far left)
 *   4000    Ridge Tunnel, 1,200 m, with a 60 m open ventilation hall at s = 4,560 to 4,620
 *   5200    Ski Village: 1 + 1 street, lodges, lift stations, the gondola cable over the street
 *   5640    Plough Descent: 8 per cent down through spruce
 *   6054    Gorge Bridge over the crossing (s = 6,333): a long viaduct over the frozen gorge
 *   6648    Gallery Lobe: three R240 left bends, each under an avalanche gallery with its open side to the drop (the shortcut loop)
 *   8355    Valley Run: the motorway downhill, passing under the gorge bridge (s = 8,621), back to the start line */
#include "loc.h"
#include "kit_frost.h"

static const TCmd path[] = {
    T_STRAIGHT(388.2f), T_ARC(900.0f, 7.0f), T_STRAIGHT(200.0f), T_ARC(800.0f, -12.0f), T_STRAIGHT(200.0f), T_ARC(900.0f, 5.0f),
    T_STRAIGHT(100.0f), T_STRAIGHT(360.0f), T_ARC(220.0f, 88.0f), T_STRAIGHT(120.0f),
    T_ARC(55.0f, 180.0f), T_STRAIGHT(210.0f), T_ARC(55.0f, -180.0f), T_STRAIGHT(210.0f), T_ARC(55.0f, 180.0f), T_STRAIGHT(210.0f),
    T_ARC(55.0f, -180.0f), T_STRAIGHT(150.0f), T_ARC(250.0f, 95.0f), T_STRAIGHT(500.0f), T_ARC(600.0f, -8.0f), T_STRAIGHT(600.0f),
    T_ARC(200.0f, 20.0f), T_STRAIGHT(100.0f), T_ARC(100.0f, -50.0f), T_STRAIGHT(60.0f), T_ARC(100.0f, 50.0f), T_STRAIGHT(100.0f),
    T_ARC(300.0f, 80.0f), T_STRAIGHT(593.6f), T_ARC(240.0f, -90.0f), T_STRAIGHT(250.0f), T_ARC(240.0f, -90.0f), T_STRAIGHT(100.0f),
    T_ARC(240.0f, -90.0f), T_STRAIGHT(200.0f), T_ARC(300.0f, -5.0f), T_STRAIGHT(1000.0f),
    T_END
};

static const WKnot g_kn[] = {
    { 0, 6.0f, 0.0070f }, { 500, 21.0f, 0.0310f }, { 1000, 37.0f, 0.0312f }, { 1300, 46.0f, 0.0281f },
    { 1604, 54.0f, 0.0312f }, { 1942, 66.0f, 0.0306f }, { 2062, 68.0f, 0.0218f }, { 2400, 76.0f, 0.0244f },
    { 2800, 86.0f, 0.0250f }, { 3200, 96.0f, 0.0240f }, { 3383, 100.0f, 0.0240f }, { 3700, 108.0f, 0.0283f },
    { 3948, 116.0f, 0.0333f }, { 4000, 118.0f, 0.0088f }, { 4400, 120.0f, 0.0017f }, { 4600, 119.0f, -0.0100f },
    { 5000, 114.0f, -0.0150f }, { 5200, 110.0f, -0.0250f }, { 5400, 104.0f, -0.0322f }, { 5635, 96.0f, -0.0578f },
    { 5850, 78.0f, -0.0859f }, { 6054, 60.0f, -0.0787f }, { 6333, 40.0f, -0.0455f }, { 6648, 33.0f, -0.0130f },
    { 7025, 31.0f, -0.0035f }, { 7500, 30.0f, -0.0009f }, { 8129, 30.0f, -0.0012f }, { 8355, 29.0f, -0.0081f },
    { 8621, 26.0f, -0.0217f }, { 9000, 15.0f, -0.0272f },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 6150, 6520 }, { BR_TF_VIADUCT, 6150, 6520 },
    { BR_TF_TUNNEL, 4000, 4560 }, { BR_TF_TUNNEL, 4620, 5200 },
};
static const WSide sd[] = {
    { 1942, 3383, BR_SIDE_FLAT, BR_SIDE_FLAT },
    { 1604, 1942, BR_SIDE_ROCKCUT, BR_SIDE_DROP },       /* the cliff bend: rock wall on the inside, the road on a shelf over the drop */
    { 3383, 4000, BR_SIDE_DROP, BR_SIDE_ROCKCUT },       /* the viewpoint: the ice wall on the inside of the bend */
    { 4560, 4620, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },    /* the daylight hall between the two tunnel bores */
    { 5200, 5640, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* the village sits on a shoulder of the mountain */
    { 6040, 6700, BR_SIDE_DROP, BR_SIDE_DROP },          /* the gorge */
    { 6700, 8129, BR_SIDE_ROCKCUT, BR_SIDE_DROP },       /* the gallery lobe */
};
static const WProfile prof[] = {
    /* 0 valley motorway: 3 + 3, barrier median, beam rails and a wide snow verge */
    { 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_BEAM, EDGE_BEAM, 1.6f, 1.6f, 0, 0, 0 },
    /* 1 pass road: 2 + 2 */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 2 hairpin road: 1 + 1, beam rails */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 3 tunnel */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 4 village street: 1 + 1 with a parking lane each side */
    { 1, 1, 3.6f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.6f, 2.6f, 2.2f, 2.2f, PF_PARKED },
    /* 5 gorge bridge */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 1604, 1, 70 }, { 1942, 2, 50 }, { 3383, 1, 70 }, { 4000, 3, 30 }, { 5200, 4, 40 }, { 5640, 1, 60 }, { 6054, 5, 40 },
    { 6700, 1, 70 }, { 8355, 0, 90 },
};
static const WXing xg[] = { { 6333, 8621 } };
static const WOver ov[] = {
    { 120, 124, OV_GANTRY }, { 520, 524, OV_GANTRY }, { 880, 884, OV_GANTRY }, { 1250, 1254, OV_GANTRY }, { 8420, 8424, OV_GANTRY },
    { 8830, 8834, OV_GANTRY }, { 9180, 9184, OV_GANTRY },
};
static const WRoute routes[] = { { "gallery loop", ROUTE_RANGE_LOOP, 6540, 8400, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 9356, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Valley Motorway 0..1604: snow-laden spruce in three layers, snow banks, delineators, a hamlet and a lift station */
    RULE(8, 1604, KPX_SPRUCE, RS_BOTH, 14, 4.0f, 3, 1.5f, 0.15f, 0.8f, 1.2f, -1, 0),
    RULE(8, 1604, KPX_SPRUCE, RS_BOTH, 22, 13.0f, 4, 3.0f, 0.10f, 1.1f, 1.6f, -1, 0),
    RULE(8, 1604, KPX_SPRUCE, RS_BOTH, 40, 28.0f, 6, 6.0f, 0.10f, 1.5f, 2.2f, -1, 0),
    RULE(8, 1604, KP_SNOWBANK, RS_BOTH, 40, 0.6f, 3, 0.3f, 0.20f, 0, 0, 0, 0),
    RULE(40, 1604, KPX_DELIN, RS_BOTH, 100, 0.4f, 3, 0, 0.1f, 0, 0, 0, 0),
    RULE(700, 1604, KPX_SNOWFENCE, RS_RIGHT, 120, 3.6f, 0, 0.2f, 0.1f, 0, 0, 0, 0),
    RULE(30, 640, KPX_LODGE, RS_LEFT, 46, 9.0f, 5, 1.5f, 0.12f, 1.0f, 1.25f, -1, 0),
    RULE(60, 600, KPX_LODGE, RS_RIGHT, 58, 14.0f, 5, 1.5f, 0.15f, 1.0f, 1.2f, -1, 0),
    RULE(280, 330, KPX_LIFTSTATION, RS_RIGHT, 50, 22.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(8, 1604, KPX_PEAK, RS_LEFT, 170, 140.0f, 40, 30.0f, 0.0f, 70.0f, 110.0f, 3, RF_ANYSIDE),
    RULE(8, 1250, KPX_PEAK, RS_RIGHT, 170, 140.0f, 40, 30.0f, 0.0f, 70.0f, 110.0f, 3, RF_ANYSIDE),
    RULE(8, 1604, KPX_PEAK, RS_LEFT, 210, 200.0f, 40, 30.0f, 0.0f, 90.0f, 140.0f, 0, RF_ANYSIDE),
    RULE(8, 1250, KPX_PEAK, RS_RIGHT, 210, 200.0f, 40, 30.0f, 0.0f, 90.0f, 140.0f, 0, RF_ANYSIDE),

    /* ---- Cliff Bend 1604..1942: ledged rock above, a drop below */
    RULE(1604, 1942, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 26.0f, 34.0f, -1, 0),
    RULE(1604, 1942, KPX_SPRUCE, RS_RIGHT, 9, 3.0f, 2, 1.0f, 0.1f, 0.8f, 1.2f, -1, 0),
    RULE(1604, 1942, KPX_SPRUCE, RS_RIGHT, 12, 11.0f, 3, 2.0f, 0.1f, 1.2f, 1.7f, -1, 0),
    RULE(1604, 1942, KPX_DELIN, RS_BOTH, 100, 0.4f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(1604, 1942, KPX_SPRUCE, RS_LEFT, 10, 14.0f, 3, 2.0f, 0.2f, 1.2f, 1.7f, -1, 0),

    /* ---- Hairpin Stack 1942..3383 */
    RULE(1942, 3383, KPX_SPRUCE, RS_BOTH, 36, 3.5f, 3, 1.5f, 0.12f, 0.8f, 1.2f, -1, 0),
    RULE(1942, 3383, KPX_SPRUCE, RS_BOTH, 90, 12.0f, 4, 3.0f, 0.10f, 1.1f, 1.7f, -1, 0),
    RULE(1942, 3383, KPX_DELIN, RS_BOTH, 140, 0.4f, 2, 0, 0.05f, 0, 0, 0, 0),
    RULE(1942, 3383, KPX_SNOWFENCE, RS_BOTH, 120, 3.2f, 0, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(1942, 3383, KP_SNOWBANK, RS_BOTH, 60, 0.6f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(1942, 3383, KP_ROCK, RS_BOTH, 60, 2.0f, 5, 1.5f, 0.3f, 0.8f, 1.6f, 0, 0),
    RULE(2250, 3350, KP_CHALET, RS_BOTH, 260, 22.0f, 20, 3.0f, 0.1f, 0, 0, -1, 0),

    /* ---- Glacier Viewpoint 3383..4000: ice wall on the inside, blue light */
    RULE(3383, 4000, KP_ICEWALL, RS_RIGHT, 34, 2.0f, 0, 0.3f, 0.0f, 18.0f, 24.0f, 0, 0),
    RULE(3383, 4000, KPX_MASS, RS_RIGHT, 44, 14.0f, 0, 2.0f, 0.0f, 38.0f, 50.0f, 2, 0),
    RULE(3383, 4000, KPX_SPRUCE, RS_LEFT, 9, 3.0f, 2, 1.0f, 0.1f, 0.8f, 1.2f, -1, 0),
    RULE(3383, 4000, KPX_SPRUCE, RS_LEFT, 13, 12.0f, 3, 2.0f, 0.1f, 1.2f, 1.7f, -1, 0),
    RULE(3383, 4000, KPX_DELIN, RS_LEFT, 100, 0.4f, 2, 0, 0.1f, 0, 0, 0, 0),

    /* ---- the tunnel hall and its portals */
    RULE(4560, 4620, KPX_MASS, RS_BOTH, 30, 3.0f, 0, 0, 0, 22.0f, 26.0f, 3, 0),
    RULE(3960, 4000, KP_SNOWBANK, RS_BOTH, 40, 1.0f, 2, 0.3f, 0.1f, 0, 0, 0, 0),
    RULE(5200, 5236, KP_SNOWBANK, RS_BOTH, 40, 1.0f, 2, 0.3f, 0.1f, 0, 0, 0, 0),

    /* ---- Ski Village 5200..5640 */
    RULE(5200, 5640, KPX_LODGE, RS_LEFT, 30, 5.0f, 2, 1.0f, 0.0f, 1.0f, 1.3f, -1, 0),
    RULE(5200, 5640, KPX_LODGE, RS_RIGHT, 34, 5.0f, 2, 1.0f, 0.0f, 1.0f, 1.3f, -1, 0),
    RULE(5200, 5640, KPX_SPRUCE, RS_BOTH, 12, 22.0f, 4, 3.0f, 0.1f, 1.2f, 1.8f, -1, 0),
    RULE(5200, 5640, KP_SNOWBANK, RS_BOTH, 40, 0.6f, 2, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(5240, 5300, KPX_LIFTSTATION, RS_RIGHT, 80, 16.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(5400, 5600, KPX_GONDOLA, RS_RIGHT, 100, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),

    /* ---- Plough Descent 5640..6054 */
    RULE(5640, 6054, KPX_SPRUCE, RS_BOTH, 10, 4.0f, 3, 1.5f, 0.12f, 0.9f, 1.3f, -1, 0),
    RULE(5640, 6054, KPX_SPRUCE, RS_BOTH, 13, 13.0f, 4, 3.0f, 0.10f, 1.2f, 1.8f, -1, 0),
    RULE(5640, 6054, KP_SNOWBANK, RS_BOTH, 40, 0.6f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(5640, 6054, KPX_DELIN, RS_BOTH, 100, 0.4f, 3, 0, 0.1f, 0, 0, 0, 0),
    RULE(5640, 6054, KP_ROCK, RS_BOTH, 24, 2.0f, 5, 1.5f, 0.3f, 0.8f, 1.6f, 0, 0),

    /* ---- Gorge Bridge 6054..6648: ice walls of the gorge */
    RULE(6060, 6270, KPX_MASS, RS_BOTH, 44, 16.0f, 3, 3.0f, 0.0f, 40.0f, 56.0f, -1, RF_ANYSIDE),
    RULE(6400, 6640, KPX_MASS, RS_BOTH, 44, 16.0f, 3, 3.0f, 0.0f, 40.0f, 56.0f, -1, RF_ANYSIDE),

    /* ---- Gallery Lobe 6648..8355 */
    RULE(6700, 7000, KP_GALLERY, RS_RIGHT, 40, 0, 0, 0, 0, 40.0f, 40.0f, 0, RF_ROAD),
    RULE(7300, 7620, KP_GALLERY, RS_RIGHT, 40, 0, 0, 0, 0, 40.0f, 40.0f, 0, RF_ROAD),
    RULE(7780, 8100, KP_GALLERY, RS_RIGHT, 40, 0, 0, 0, 0, 40.0f, 40.0f, 0, RF_ROAD),
    RULE(6648, 8355, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 24.0f, 34.0f, -1, 0),
    RULE(6648, 8355, KPX_SPRUCE, RS_RIGHT, 10, 3.0f, 2, 1.0f, 0.1f, 0.8f, 1.2f, -1, 0),
    RULE(6648, 8355, KPX_SPRUCE, RS_RIGHT, 12, 12.0f, 3, 2.0f, 0.1f, 1.2f, 1.7f, -1, 0),
    RULE(6648, 8355, KPX_SPRUCE, RS_LEFT, 12, 14.0f, 3, 2.0f, 0.15f, 1.2f, 1.8f, -1, 0),
    RULE(6648, 8355, KPX_DELIN, RS_BOTH, 100, 0.4f, 3, 0, 0.1f, 0, 0, 0, 0),
    RULE(6648, 8355, KPX_SNOWFENCE, RS_RIGHT, 120, 3.2f, 0, 0.2f, 0.2f, 0, 0, 0, 0),

    /* ---- Valley Run 8355..9356 (and the bridge above at 8621) */
    RULE(8355, 8570, KPX_SPRUCE, RS_BOTH, 14, 4.0f, 3, 1.5f, 0.15f, 0.8f, 1.2f, -1, 0),
    RULE(8690, 9356, KPX_SPRUCE, RS_BOTH, 14, 4.0f, 3, 1.5f, 0.15f, 0.8f, 1.2f, -1, 0),
    RULE(8355, 8570, KPX_SPRUCE, RS_BOTH, 22, 13.0f, 4, 3.0f, 0.10f, 1.1f, 1.6f, -1, 0),
    RULE(8690, 9356, KPX_SPRUCE, RS_BOTH, 22, 13.0f, 4, 3.0f, 0.10f, 1.1f, 1.6f, -1, 0),
    RULE(8355, 8570, KPX_SPRUCE, RS_BOTH, 40, 28.0f, 6, 6.0f, 0.10f, 1.5f, 2.2f, -1, 0),
    RULE(8690, 9356, KPX_SPRUCE, RS_BOTH, 40, 28.0f, 6, 6.0f, 0.10f, 1.5f, 2.2f, -1, 0),
    RULE(8355, 8570, KP_SNOWBANK, RS_BOTH, 40, 0.6f, 3, 0.3f, 0.20f, 0, 0, 0, 0),
    RULE(8690, 9356, KP_SNOWBANK, RS_BOTH, 40, 0.6f, 3, 0.3f, 0.20f, 0, 0, 0, 0),
    RULE(8355, 8570, KPX_DELIN, RS_BOTH, 100, 0.4f, 3, 0, 0.1f, 0, 0, 0, 0),
    RULE(8690, 9356, KPX_DELIN, RS_BOTH, 100, 0.4f, 3, 0, 0.1f, 0, 0, 0, 0),
    RULE(8700, 9356, KPX_LODGE, RS_LEFT, 60, 12.0f, 5, 1.5f, 0.2f, 1.0f, 1.25f, -1, 0),
    RULE(8800, 9356, KPX_PEAK, RS_BOTH, 170, 140.0f, 40, 30.0f, 0.0f, 70.0f, 110.0f, 3, RF_ANYSIDE),
};

static const WLandmark landmarks[] = {
    { KPX_PEAK, 3500.0f, -850.0f, 1.0f, 0.0f, 230.0f, 0.0f, 3 },
};

const WLoc LOC_glacier_pass = {
    .id = "glacier-pass", .name = "Glacier Pass", .region = BR_REGION_MOUNTAIN, .built = 1,
    .track = {
        .id = "glacier-pass", .region = BR_REGION_MOUNTAIN, .theme = 4, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof g_kn / sizeof g_kn[0]), .kn = g_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_FOREST, .side_r = BR_SIDE_FOREST, .start_off = 0, .snow_y = 1.0f,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 1,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.05f, .traffic_per_10s = 3.0f, .lap_estimate = 200.0f,
    },
    .theme = {
        .sky_zen = { 0x1E, 0x32, 0x78, 255 }, .sky_mid = { 0x84, 0x88, 0xC8, 255 }, .sky_hor = { 0xFF, 0xB8, 0xB4, 255 },
        .fog = { 0xC0, 0xC8, 0xE6, 255 }, .fog0 = 110, .fog1 = 470,
        .key_dir = { 0.65f, 0.28f, -0.60f }, .key = { 0xFF, 0xC4, 0xB0, 255 }, .amb_up = { 0x8C, 0xA2, 0xE0, 255 }, .amb_dn = { 0x70, 0x78, 0x96, 255 },
        .tun_key = { 0x58, 0x58, 0x5C, 255 }, .tun_up = { 0xA0, 0x9C, 0x98, 255 }, .tun_dn = { 0x70, 0x6C, 0x6A, 255 }, .tun_fog = { 0x30, 0x28, 0x1E, 255 },
        .base = 0.80f, .base_tint = { 0xE4, 0xEC, 0xFF, 255 }, .lamp_col = { 0xFF, 0xC6, 0x86, 255 }, .lamp_mode = 1, .lamp_sp = 56,
        .stars = 0, .orb_dir = { 0.65f, 0.28f, -0.60f }, .orb_col = { 0xFF, 0xDC, 0xC8, 255 }, .orb_glow = { 0xFF, 0x9C, 0x90, 255 }, .orb_size = 280,
        .backdrop = 2, .ridge_tint = { 0x6C, 0x7C, 0xB8, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 220,
        .tun_pitch = 12.0f, .tun_amp = 0.5f, .tun_wall = { 232, 226, 214, 255 }, .weather = WW_SNOW, .weather_amt = 0.45f,
    },
    .pal = {
        .wall = { 0xD8DEEC, 0x8A5A44, 0xC9B8A2, 0x6E7686 }, .roof = { 0xE8EEF8, 0x4A505E }, .trim = 0xF2F0EA,
        .glass = { 0x2C4C80, 0x1A2A4A }, .lit = { 0xFFC670, 0xBFE0FF },
        .neon = { 0xFF6FA8, 0x6FD8FF, 0xFFB020, 0x9CFF9A }, .awning = { 0xC0392B, 0x2F6FA8, 0xF2E4C0, 0xF28A1E },
        .paint = { 0x6C7C90, 0xD64030, 0xE8742A, 0xF4F4F6 }, .leaf = { 0x143A2C, 0x23634A, 0x4C8F6A },
        .bark = 0x4A3A30, .rock = 0x7A828E, .sand = 0xE6ECF6, .water0 = 0x244C80, .water1 = 0x5A92C0, .accent = 0xE0507C,
        .lit_frac = 0.55f, .dusk = 0.55f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 1,
    .paint = lf_paint_glacier,
    .link_out = { 7700, 9350 }, .link_in = { 0, 1604 },
    .landmark_name = "the glacier peak",
};

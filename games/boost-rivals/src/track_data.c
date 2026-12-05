/* track_data.c - the engine's own test location (BR_TRACK=6), a synthetic 16 km loop (BR_TRACK=7), a chained link route (BR_TRACK=8),
 * and the function that composes chained routes.  None of them is listed in the menu (br_track_count() stays at the six real layouts).
 *
 * THE TEST TRACK is a figure eight of two lobes of R = 250 m, the crossing at s = 250 (the lower road) and s = 1928 (the deck, 9 m up).
 * It is the complete example of the authoring format: every table below is one feature of the engine.
 *
 *    s        what
 *    0        start line, grid behind it; profile 0 (2 + 2, double centre line); junction at s = 140 (cross street, signals)
 *    250      the lower road of the declared crossing (WXing)
 *    330      gantry
 *    560-960  a fork on the right (a shorter inner road, one-way 2 lanes), exit lane and entry lane on the spine
 *    1000     profile 1: 3 + 3 lanes, barrier-divided carriageways (6 lanes);  kit change to motorway
 *    1200-1450 explicit banking 9 degrees;  1320 rail bridge;  1700-1790 truss
 *    1500     profile 2: boulevard, kerb median, parking lanes, bus lane, tram rails, pavement kerbs
 *    1928     the deck of the crossing (the road passes over itself)
 *    2260     profile 3: 1 + 2 lanes (an uneven split), dashed centre, wall on the left, cliff on the right
 *    2300-3000 long tunnel (700 m);  2880 profile 4: 2 + 3 lanes;  3100-3180 roadworks;  3240 footbridge
 *    3150     profile 0 again to the start line.  Kits: town, forest, motorway, boulevard, rock, port.
 *
 * Routes: 1 = "lobe loop" (a sub-loop of the first lobe closed with a connector), 2 = "link" (point to point 100 .. 2900 m). */
#include "track_priv.h"

#define R_ 250.0f

static const TCmd path_test[] = {
    T_STRAIGHT(2 * R_), T_ARC(R_, 270.0f), T_STRAIGHT(2 * R_), T_ARC(R_, -270.0f), T_END
};

static const WKnot kn_test[] = {
    { 0, 10.0f, 0 }, { 300, 10.0f, 0 }, { 1500, 10.0f, 0 }, { 1750, 10.0f, 0 }, { 1928, 19.0f, 0 }, { 2110, 10.0f, 0 },
    { 2600, 6.0f, 0 }, { 2900, 14.0f, 0 }, { 3200, 10.0f, 0 }, { 3350, 10.0f, 0 },
};
static const WFeat ft_test[] = { { BR_TF_TUNNEL, 2300, 3000 } };
static const WProfile prof_test[] = {
    /* 0 */ { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_AUTO, EDGE_AUTO, 0, 0, 0, 0, 0 },
    /* 1 */ { 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 2 */ { 2, 2, 3.4f, 2.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 0, 0, 2.4f, 2.4f, PF_BUS | PF_TRAM | PF_PARKED },
    /* 3 */ { 1, 2, 3.6f, 0, MED_DASH, EDGE_WALL, EDGE_CLIFF, 0, 0, 0, 0, 0 },
    /* 4 */ { 2, 3, 3.6f, 0, MED_DOUBLE, EDGE_KERB, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 5 */ { 0, 2, 3.6f, 0, MED_NONE, EDGE_AUTO, EDGE_AUTO, 0, 0, 0, 0, 0 },          /* the fork's road: one way, two lanes */
    /* 6 */ { 2, 2, 3.2f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },   /* the cross street */
};
static const WPSec ps_test[] = { { 0, 0, 0 }, { 1000, 1, 70 }, { 1500, 2, 70 }, { 1830, 0, 70 }, { 2260, 3, 70 }, { 2880, 4, 70 }, { 3150, 0, 70 } };
static const WBank bk_test[] = { { 1200, 1450, 9.0f } };
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 26.0f }, { 0.88f, 10.0f } };
static const WBranch br_test[] = { { 560, 960, 5, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc jn_test[] = { { 140, 90.0f, 6, 240.0f, 20.0f, 6.0f } };
static const WXing xg_test[] = { { 1928, 250 } };
static const WWorks wk_test[] = { { 3100, 3180 } };
static const WKitSec kit_test[] = {
    { 0, 400, KIT_TOWN }, { 400, 1000, KIT_FOREST }, { 1000, 1500, KIT_MOTORWAY }, { 1500, 1830, KIT_BOULEVARD }, { 1830, 2300, KIT_ROCK },
    { 2300, 3000, KIT_ROCK }, { 3000, 3360, KIT_PORT },
};
static const WOver ov_test[] = {
    { 380, 384, OV_GANTRY }, { 1320, 1334, OV_RAIL }, { 1700, 1790, OV_TRUSS }, { 2230, 2290, OV_PIPE }, { 3030, 3066, OV_CANOPY }, { 3240, 3244, OV_FOOTBRIDGE },
};
static const WRoute rt_test[] = { { "lobe loop", ROUTE_RANGE_LOOP, 500, 1678, 150.0f }, { "link", ROUTE_LINK, 100, 2900, 0 } };

const WTrackDef W_TEST_TRACK = {
    .id = "engine-test", .region = BR_REGION_CITY, .theme = 2, .traffic_class = 1,
    .nkn = (int)(sizeof kn_test / sizeof kn_test[0]), .kn = kn_test, .nft = 1, .ft = ft_test,
    .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
    .path = path_test, .npath = (int)(sizeof path_test / sizeof path_test[0]),
    .prof = prof_test, .nprof = (int)(sizeof prof_test / sizeof prof_test[0]),
    .ps = ps_test, .nps = (int)(sizeof ps_test / sizeof ps_test[0]),
    .bk = bk_test, .nbk = 1, .br = br_test, .nbr = 1, .jn = jn_test, .njn = 1, .xg = xg_test, .nxg = 1, .wk = wk_test, .nwk = 1,
    .routes = rt_test, .nroutes = 2, .kit = kit_test, .nkit = (int)(sizeof kit_test / sizeof kit_test[0]),
    .ov = ov_test, .nov = (int)(sizeof ov_test / sizeof ov_test[0]),
};

/* ================================================================ a synthetic long loop: a rectangle of sides L/4 with S-bends, rolling hills, a profile change per km */
#define LONG_MAXC 160
static TCmd g_lpath[LONG_MAXC];
static WKnot g_lkn[64];
static WProfile g_lprof[3];
static WPSec g_lps[40];
static WKitSec g_lkit[40];
static WFeat g_lft[8];
void trk_make_long(WTrackDef *o, float km)
{
    int n = 0;
    float side = km * 1000.0f / 4.0f - 2.0f * 3.14159f * 200.0f / 4.0f - 150.0f;       /* straight length per side, corners R = 200 */
    for (int c = 0; c < 4 && n < LONG_MAXC - 12; c++) {
        float rest = side;
        int bends = (int)(side / 900.0f);
        for (int b = 0; b < bends && n < LONG_MAXC - 12; b++) {
            g_lpath[n++] = (TCmd)T_STRAIGHT(300.0f);
            g_lpath[n++] = (TCmd)T_ARC(500.0f, (b & 1) ? -28.0f : 28.0f);
            g_lpath[n++] = (TCmd)T_STRAIGHT(100.0f);
            g_lpath[n++] = (TCmd)T_ARC(500.0f, (b & 1) ? 28.0f : -28.0f);
            rest -= 400.0f + 2.0f * 500.0f * 28.0f * 3.14159f / 180.0f;
        }
        g_lpath[n++] = (TCmd)T_STRAIGHT(rest > 20.0f ? rest : 20.0f);
        g_lpath[n++] = (TCmd)T_ARC(200.0f, 90.0f);
    }
    g_lpath[n++] = (TCmd)T_END;
    g_lprof[0] = (WProfile){ 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_AUTO, EDGE_AUTO, 0, 0, 0, 0, 0 };
    g_lprof[1] = (WProfile){ 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 };
    g_lprof[2] = (WProfile){ 2, 3, 3.6f, 0, MED_DOUBLE, EDGE_KERB, EDGE_WALL, 0, 0, 0, 0, 0 };
    float L = km * 1000.0f;
    int nk = 0;
    for (float s = 0; s < L - 300.0f && nk < 62; s += 400.0f) { g_lkn[nk].s = s; g_lkn[nk].y = 20.0f + 12.0f * sinf(s * 0.0021f) + 5.0f * sinf(s * 0.0071f); g_lkn[nk].m = 0; nk++; }
    int np = 0, nkt = 0;
    for (float s = 0; s < L - 600.0f && np < 38; s += 1000.0f, np++) { g_lps[np].s0 = s; g_lps[np].prof = np % 3; g_lps[np].taper = 80.0f; g_lkit[nkt].s0 = s; g_lkit[nkt].s1 = s + 1000.0f; g_lkit[nkt].kit = 1 + np % 7; nkt++; }
    g_lft[0] = (WFeat){ BR_TF_TUNNEL, 3000, 4200 };
    memset(o, 0, sizeof *o);
    o->id = "long-synth"; o->region = BR_REGION_COAST; o->theme = 0; o->traffic_class = 0;
    o->nkn = nk; o->kn = g_lkn; o->nft = 1; o->ft = g_lft; o->side_l = BR_SIDE_HILL; o->side_r = BR_SIDE_FOREST;
    o->path = g_lpath; o->npath = n; o->prof = g_lprof; o->nprof = 3; o->ps = g_lps; o->nps = np; o->kit = g_lkit; o->nkit = nkt;
}

/* ================================================================ chained routes */
#define CH_PATH 320
static TCmd c_path[CH_PATH];
static WKnot c_kn[128];
static WFeat c_ft[16];
static WProfile c_prof[24];
static WPSec c_ps[24];
static WKitSec c_kit[24];
static WRoute c_rt[1];
static TCmd c_leg[240];                                   /* a legacy leg as turtle commands (one leg at a time) */
static WSide c_sd[24];
static float c_leg_off[8], c_leg_a[8], c_leg_b[8];       /* per leg: route s where it starts, source range */
static char c_id[64];
static WTrackDef g_chain;

static float cmd_len(const TCmd *c) { return c->op == TC_STRAIGHT ? c->a : c->op == TC_ARC ? c->a * fabsf(c->b) * 3.14159265f / 180.0f : 0.0f; }

/* a link route from the ranges of several path-based definitions: leg k + 1 starts where leg k ends with its heading; heights are
 * shifted so the road is continuous.  Branches, junctions and crossings of the source definitions are not carried over. */
const WTrackDef *trk_compose(const WLeg *legs, int n, float lead, float run)
{
    memset(&g_chain, 0, sizeof g_chain);
    int np = 0, nk = 0, nf = 0, npr = 0, nps = 0, nkt = 0, nsd = 0;
    float off = lead, yshift = 0, last_y = 0;
    c_path[np++] = (TCmd)T_STRAIGHT(lead);
    for (int l = 0; l < n; l++) {
        const WTrackDef *d = legs[l].def;
        float a = legs[l].s0, b = legs[l].s1, acc = 0;
        const TCmd *lp = d->path; int ln = d->npath;
        float pa = a, pb = b;
        if (!(d->path && d->npath > 0)) {                      /* a legacy control polygon: its range becomes short arcs */
            ln = trk_cp_to_path(d, a, b, c_leg, 240); lp = c_leg; pa = 0; pb = 1e9f;
        }
        if (l < 8) { c_leg_off[l] = off; c_leg_a[l] = a; c_leg_b[l] = b; }
        for (int i = 0; i < ln && lp[i].op != TC_END && np < CH_PATH - 3; i++) {
            float len = cmd_len(&lp[i]), c0 = acc, c1 = acc + len; acc = c1;
            float lo = fmaxf(pa, c0), hi = fminf(pb, c1);
            if (hi <= lo + 0.01f) continue;
            if (lp[i].op == TC_STRAIGHT) c_path[np++] = (TCmd)T_STRAIGHT(hi - lo);
            else c_path[np++] = (TCmd){ TC_ARC, lp[i].a, lp[i].b * (hi - lo) / len };
        }
        int pbase = npr;
        for (int i = 0; i < (d->nprof ? d->nprof : 1) && npr < 24; i++) c_prof[npr++] = d->nprof ? d->prof[i] : (WProfile){ 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_AUTO, EDGE_AUTO, 0, 0, 0, 0, 0 };
        float yfirst = 0; int have = 0;
        for (int i = 0; i < d->nkn && nk < 126; i++)
            if (d->kn[i].s >= a && d->kn[i].s <= b) {
                if (!have) { yfirst = d->kn[i].y; have = 1; yshift = (nk > 0 ? last_y : d->kn[i].y) - yfirst; }
                c_kn[nk].s = off + d->kn[i].s - a; c_kn[nk].y = d->kn[i].y + yshift; c_kn[nk].m = d->kn[i].m; last_y = c_kn[nk].y; nk++;
            }
        for (int i = 0; i < d->nft && nf < 16; i++)
            if (d->ft[i].s0 >= a && d->ft[i].s1 <= b) { c_ft[nf].flag = d->ft[i].flag; c_ft[nf].s0 = off + d->ft[i].s0 - a; c_ft[nf].s1 = off + d->ft[i].s1 - a; nf++; }
        for (int i = 0; i < d->nps && nps < 24; i++)
            if (d->ps[i].s0 >= a && d->ps[i].s0 < b) { c_ps[nps].s0 = off + d->ps[i].s0 - a; c_ps[nps].prof = d->ps[i].prof + pbase; c_ps[nps].taper = d->ps[i].taper; nps++; }
        {                                                       /* the profile in force where the leg starts (a legacy leg: its default road) */
            int have_at = 0, act = 0;
            for (int i = 0; i < nps; i++) if (c_ps[i].s0 <= off + 0.5f && c_ps[i].s0 >= off - 0.5f) have_at = 1;
            for (int i = 0; i < d->nps; i++) if (d->ps[i].s0 <= a + 1e-3f) act = d->ps[i].prof;
            if (!have_at && nps < 24) { c_ps[nps].s0 = off; c_ps[nps].prof = pbase + act; c_ps[nps].taper = 70.0f; nps++; }
        }
        if (l > 0 && nsd < 24) { c_sd[nsd++] = (WSide){ off, off + (b - a), d->side_l, d->side_r }; }     /* the roadside of the leg, then its own sections */
        for (int i = 0; i < d->nsd && nsd < 24; i++)
            if (d->sd[i].s1 > a && d->sd[i].s0 < b) c_sd[nsd++] = (WSide){ off + fmaxf(d->sd[i].s0, a) - a, off + fminf(d->sd[i].s1, b) - a, d->sd[i].left, d->sd[i].right };
        for (int i = 0; i < d->nkit && nkt < 24; i++)
            if (d->kit[i].s1 > a && d->kit[i].s0 < b) { c_kit[nkt].s0 = off + fmaxf(d->kit[i].s0, a) - a; c_kit[nkt].s1 = off + fminf(d->kit[i].s1, b) - a; c_kit[nkt].kit = d->kit[i].kit; nkt++; }
        off += b - a;
        if (getenv("BR_CHAINDBG")) { float tl = 0; for (int i = 0; i < np; i++) tl += cmd_len(&c_path[i]); pg_log("chain leg %d: range %.0f..%.0f, %d cmds, path so far %.0f m, off %.0f", l, a, b, np, tl, off); }
    }
    c_path[np++] = (TCmd)T_STRAIGHT(run);
    c_path[np++] = (TCmd)T_END;
    /* ps entries must be sorted and start at 0 */
    for (int i = 1; i < nps; i++) { WPSec v = c_ps[i]; int j = i - 1; while (j >= 0 && c_ps[j].s0 > v.s0) { c_ps[j + 1] = c_ps[j]; j--; } c_ps[j + 1] = v; }
    c_ps[0].s0 = 0;
    if (nk < 2) { c_kn[0] = (WKnot){ 0, 10, 0 }; c_kn[1] = (WKnot){ off + run, 10, 0 }; nk = 2; }
    c_rt[0] = (WRoute){ "chain", ROUTE_LINK, lead, off, 0 };
    if (n == 2 && legs[0].def->id && legs[1].def->id) snprintf(c_id, sizeof c_id, "link-%s-%s", legs[0].def->id, legs[1].def->id); else snprintf(c_id, sizeof c_id, "chain-test");
    g_chain.id = c_id; g_chain.region = legs[0].def->region; g_chain.theme = legs[0].def->theme; g_chain.traffic_class = legs[0].def->traffic_class;
    g_chain.nkn = nk; g_chain.kn = c_kn; g_chain.nft = nf; g_chain.ft = c_ft; g_chain.side_l = legs[0].def->side_l; g_chain.side_r = legs[0].def->side_r;
    g_chain.path = c_path; g_chain.npath = np; g_chain.prof = c_prof; g_chain.nprof = npr; g_chain.ps = c_ps; g_chain.nps = nps;
    g_chain.kit = c_kit; g_chain.nsd = nsd; g_chain.sd = c_sd; g_chain.nkit = nkt; g_chain.routes = c_rt; g_chain.nroutes = 1;
    g_chain.lead_in = lead; g_chain.run_out = run;
    static WLeg keep[8];
    for (int i = 0; i < n && i < 8; i++) keep[i] = legs[i];
    g_chain.legs = keep; g_chain.nlegs = n;
    return &g_chain;
}

const WTrackDef *trk_chain_test(void)
{
    static const WLeg legs[2] = { { &W_TEST_TRACK, 1000, 1678 }, { &W_TEST_TRACK, 2880, 3300 } };   /* an S: 155 degrees right, then 96 left: no self crossing */
    return trk_compose(legs, 2, 72.0f, 120.0f);
}

/* where the legs of the last composed route lie: route s where leg l starts and the source range it was cut from */
int trk_chain_leg(int l, float *route_s0, float *src_a, float *src_b)
{
    if (l < 0 || l >= 8 || l >= g_chain.nlegs) return 0;
    *route_s0 = c_leg_off[l]; *src_a = c_leg_a[l]; *src_b = c_leg_b[l];
    return 1;
}

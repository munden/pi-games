/* ai_stats.c - the headless measurement batch for the computer drivers (BR_AISTATS=1).  Developer tool: nothing here runs unless the
 * variable is set, and then it runs INSTEAD of the game (the batch is played from br_auto_init, the process is meant to be started with
 * --frames 1 and exits normally afterwards).
 *
 *   BR_AISTATS=1                  run the batch
 *   BR_AIS_TRACKS=0,1,2           track indexes (default: all)
 *   BR_AIS_CLASSES=0,1,2|tour     player car classes: "tour" (default) uses the classes the tour drives on each track, otherwise the list
 *   BR_AIS_MODES=race,rampage,duel,elim     (default race)
 *   BR_AIS_SKILLS=0,1,2           autopilot skill: 0 novice, 1 average, 2 expert (default all three)
 *   BR_AIS_SEEDS=5                seeds per combination (seed numbers 1..n)
 *   BR_AIS_LAPS=2                 laps of a race
 *   BR_AIS_FULL=1                 step with br_sim_tick() (camera, fx, audio, hud as in the game: sanitizer soaks) instead of the lean tick
 *   BR_AIS_ROWS=1                 print one line per race besides the table
 *   BR_AIS_MAXMIN=n               cap each race at n minutes of game time (default 12)
 *   BR_AIS_DIFF=x                 force the difficulty (0..1)
 *
 * What is counted per race (see the column list printed with the table): the player's place, the spread of the field at the finish, how far
 * the leader was ahead of the player, rival wrecks by cause (traffic, wall, other, by another rival), the player's takedowns and crashes,
 * rivals that took the player down, and the faults that must stay at zero: a rival without progress for 4 s, a rival driving the wrong way,
 * a rival faster than its class cap, traffic that spawned where a racer could not avoid it or in the player's view. */
#include "ai_priv.h"
#include "flow.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

enum {
    F_PLACE, F_WIN, F_PODIUM, F_SPREAD, F_GAPMAX, F_GAP5, F_LEAD12, F_RV_TRAF, F_RV_WALL, F_RV_OTH, F_RR, F_TD, F_RTP, F_PCR, F_PCR_TRAF, F_PCR_WALL,
    F_STUCK, F_WRONG, F_OVERCAP, F_UNFAIR, F_VIS, F_DUELGAP, F_WRECKS, F_ELIMLAP, F_TIME, F_NEAR, F_PILEUP, F_HITS_PR, F_HITS_RR, F_TRAF_PASSED, F_TDW, F_TDT, F_TDO, F_TDM, F_N30, F_N40, F_FATT, F_FALONG, F_FHARD, F_FREAR, F_FOOC, F_FOOCW, F_FPIN, F_FPINW, F_FSPUN, F_FIN, F_FELL, F_WLVL, F_MEDX, F_PCR_OFF, F_PCR_SHUNT, F_JFAIR, F_XSPAWN, F_XHIT, F_FORKT, F_RECS, F_RECW, F_COUNT
};
static const char *FN[F_COUNT] = {
    "place", "win%", "pod%", "spread", "gapmax", "gap>5%", "lead>12", "rv/trf", "rv/wall", "rv/oth", "rr", "tdwn", "r>pl", "pl_cr", "pl/trf", "pl/wall",
    "stuck", "wrong", "overcap", "unfair", "inview", "duelgap", "wrecks", "elimlap", "time", "near", "pileup", "hit_pr", "hit_rr", "tpass", "td_wall", "td_trf", "td_oth", "td_mut", "n30", "n40", "f_att", "f_alng", "f_hard", "f_rear", "f_ooc", "f_oocw", "f_pin", "f_pinw", "f_spun", "finish%", "fell", "wronglvl", "medx", "pl/off", "pl/shnt", "jfair", "xspawn", "xhit", "forktkn", "rec_stk", "rec_wr"
};

typedef struct { int mode, track, route, rev, fork, cls, skill, n; double v[F_COUNT]; } Group;
static Group groups[192];
static int ngroups;

static const char *MODE_NAME[4] = { "race", "rampage", "duel", "elim" };

static int env_int(const char *n, int def) { const char *e = getenv(n); return e && *e ? atoi(e) : def; }
static int parse_list(const char *e, int *out, int max)
{
    int n = 0;
    while (e && *e && n < max) { out[n++] = atoi(e); while (*e && *e != ',') e++; if (*e == ',') e++; }
    return n;
}

typedef struct { char line[420]; } Snap;
static Snap ring[BR_MAX_RACERS][180];
void br_auto_debug_line(char *buf, int n);
float br_auto_shove_ago(void);
static int ring_head, ring_dumped;
static void ring_push(void)
{
    if (!getenv("BR_AIS_TRACE") && !getenv("BR_AIS_PTRACE")) return;
    for (int i = 1; i < BR_MAX_RACERS; i++) ai_debug_line(i, ring[i][ring_head].line, 400);
    br_auto_debug_line(ring[0][ring_head].line, 400);
    ring_head = (ring_head + 1) % 180;
}
static void ring_dump(int car)
{
    if (!(getenv("BR_AIS_TRACE") || getenv("BR_AIS_PTRACE")) || ring_dumped >= env_int(getenv("BR_AIS_PTRACE") ? "BR_AIS_PTRACE" : "BR_AIS_TRACE", 4)) return;
    ring_dumped++;
    pg_log("AISTRACE ---- car %d", car);
    for (int k = 150; k >= 0; k -= 15) pg_log("AISTRACE -%.2fs %s", (double)k / 60.0, ring[car][(ring_head + 180 - 1 - k) % 180].line);
}

static void tick_lean(void)
{
    br_car_update();
    br_ai_update();
    br_traffic_update();
    br_crash_update();
    br_debris_update();
}

static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

typedef struct {
    float prog_ref[BR_MAX_RACERS], prog_t[BR_MAX_RACERS], wrong_t[BR_MAX_RACERS];
    uint8_t over[BR_MAX_RACERS], stuck_flag[BR_MAX_RACERS];
} Watch;

static int   ov_laps = -1, ov_rivals = -1, ov_aimode = -1;                  /* event batch: the event's own numbers (-1 = the batch defaults) */
static float ov_diff = -9.0f;
static int   ov_place = -1;

static void run_race(int mode, int track, int route, int rev, int fork, int cls, int skill, int seed, double *F, int full)
{
    memset(F, 0, sizeof(double) * F_COUNT);
    pg_srand((uint32_t)seed * 2654435761u + 17u);
    if (br_track_index() != track || br_track_route_index() != route || br_track_reversed() != rev) br_track_load_route(track, route, rev);
    br_ai_set_fork_policy(fork);
    if (getenv("BR_AIS_BRANCHES")) {
        pg_log("AISBR track %s route %d rev %d length %.0f open %d strands %d", br_track_id(track), route, rev, (double)br_track_length(), br_track_is_open(), br_track_strand_count());
        for (int k = 0; k < br_track_strand_count(); k++) pg_log("AISBR  strand %d kind %d base %.0f len %.0f", k, br_track_strand_kind(k), (double)br_track_strand_base(k), (double)br_track_strand_len(k));
        for (int bi = 0; bi < br_track_branch_count(); bi++) {
            BR_Branch b; br_track_branch(bi, &b);
            pg_log("AISBR  branch %d strand %d spine s %.0f..%.0f len %.0f side %d lanes %d traffic %d closed_race %d d_enter %.1f", bi, b.strand, (double)b.s_from, (double)b.s_to, (double)b.len, b.side, b.lanes, b.open_traffic, b.closed_race, (double)b.d_enter);
        }
    }
    const BR_TrackRules *tr = br_track_rules();
    int rivals = mode == 2 ? 1 : 5;
    int laps = mode == 2 ? 1 : mode == 3 ? 3 : mode == 1 ? 12 : env_int("BR_AIS_LAPS", 2);
    int place = mode == 2 ? 1 : 4;
    if (ov_rivals >= 0) rivals = ov_rivals;
    if (ov_laps > 0) laps = ov_laps;
    if (ov_place > 0) place = ov_place;
    BR_Car *p = br_player();
    br_set_timescale(1.0f);
    br_boost_unlimited(p, 0);
    p->model = cls == 0 ? BR_CAR_ROOK : cls == 1 ? BR_CAR_VESPER : BR_CAR_HALCYON;
    p->paint = 0;
    p->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_GHOST);
    br_car_set_class(p, cls);
    br_crash_set_mode(mode == 1 ? BR_CRASHMODE_RAMPAGE : BR_CRASHMODE_RACE);
    br_crash_reset();
    br_fx_clear();
    br_traffic_clear();
    br_traffic_set_density(tr->traffic_per_10s);
    br_ai_set_mode(ov_aimode >= 0 ? ov_aimode : mode == 1 ? BR_AIMODE_RAMPAGE : mode == 2 ? BR_AIMODE_DUEL : mode == 3 ? BR_AIMODE_ELIM : BR_AIMODE_RACE);
    if (ov_diff > -5.0f) br_ai_set_difficulty(ov_diff);
    else if (getenv("BR_AIS_DIFF")) br_ai_set_difficulty((float)atof(getenv("BR_AIS_DIFF")));
    br_race_setup(rivals, laps, place, tr->start_speed * BR_KMH);
    br_auto_set_skill(skill);
    br_set_mode(BR_MODE_DRIVE);
    BR_Car *cs = br_cars();

    Watch W; memset(&W, 0, sizeof W);
    long n30_t = 0, n40_t = 0, n_t = 0, hist[6] = { 0, 0, 0, 0, 0, 0 };
    br_contact_funnel_reset();
    int ev_before_unfair = br_traffic_unfair_count(), ev_before_pile = br_traffic_pileups(), ev_before_vis = br_traffic_in_view_events();
    double clock_limit = (mode == 1 ? 180.0 : 60.0 * env_int("BR_AIS_MAXMIN", 12));
    long maxticks = (long)(clock_limit * 60.0 * 1.6) + 4000;
    float sample_t = 0, finish_wait = 0;
    int gap_samples = 0, gap_over5 = 0, lead_samples = 0, lead_over12 = 0, lap_elim_done = 0;
    float gap_max = 0, fin_player = 0, fin_first_rival = 0;
    int n_alive_rivals = rivals;
    int player_out = 0;
    double tdw = 0, tdt = 0, tdo = 0, tdm = 0;
    double rv_traf = 0, rv_wall = 0, rv_oth = 0, rr = 0, td = 0, rtp = 0, pcr = 0, pcr_traf = 0, pcr_wall = 0, hits_pr = 0, hits_rr = 0;
    long t;
    uint8_t fell[BR_MAX_CARS] = { 0 };
    float prev_d[BR_MAX_CARS]; int prev_k[BR_MAX_CARS];
    double wlvl = 0, medx = 0, fellc = 0, pcr_off = 0, pcr_sh = 0;
    for (int i = 0; i < BR_MAX_CARS; i++) { prev_d[i] = cs[i].d; prev_k[i] = br_track_strand(cs[i].s); }
    br_traffic_cross_stats_reset(); br_ai_recoveries_clear();
    for (t = 0; t < maxticks; t++) {
        br_events_clear();
        if (full) br_sim_tick(); else tick_lean();
        ring_push();
        for (int i = 0; i < br_event_count(); i++) {
            const BR_Event *e = &br_events()[i];
            if (e->kind == EV_WRECK) {
                int v = e->a, cul = e->b, reason = (int)e->value;
                if (getenv("BR_AIS_WRECKS") && v < BR_MAX_RACERS && v > 0) { char dl[256]; ai_debug_line(v, dl, sizeof dl); pg_log("AISBRAIN %s", dl); } if (getenv("BR_AIS_WRECKS") && v < BR_MAX_RACERS) pg_log("AISWRECK t=%.0f v=%d cul=%d reason=%d spd=%.0f vint=%d cint=%d vs=%.0f vd=%.1f cs=%.0f cd=%.1f", br_race_clock(), v, cul, reason, e->value,
                    br_ai_intent(v), cul >= 0 && cul < BR_MAX_RACERS ? br_ai_intent(cul) : -1, cs[v].s, cs[v].d, cul >= 0 && cul < BR_MAX_RACERS ? cs[cul].s : 0.0f, cul >= 0 && cul < BR_MAX_RACERS ? cs[cul].d : 0.0f);
                if (v >= 1 && v < BR_MAX_RACERS && cul < 0 && reason == BR_WRECK_TRAFFIC) ring_dump(v);
                if (v >= 1 && v < BR_MAX_RACERS) {
                    if (cul == BR_PLAYER) {
                        td++;
                        if (reason == BR_WRECK_WALL) tdw++; else if (reason == BR_WRECK_TRAFFIC) tdt++; else tdo++;
                        for (int k = 0; k < br_event_count(); k++) { const BR_Event *e2 = &br_events()[k]; if (e2->kind == EV_WRECK && e2->a == BR_PLAYER && e2->b == v) { tdm++; break; } }
                    }
                    else if (cul >= 1 && cul < BR_MAX_RACERS) rr++;
                    else if (reason == BR_WRECK_TRAFFIC) rv_traf++;
                    else if (reason == BR_WRECK_WALL) rv_wall++;
                    else rv_oth++;
                } else if (v == BR_PLAYER) {
                    pcr++;
                    if (getenv("BR_AIS_PTRACE") && (reason == env_int("BR_AIS_PTR_R", BR_WRECK_TRAFFIC))) ring_dump(0);
                    if (getenv("BR_AIS_ROWS")) {        /* every wreck of the autopilot: where, why, and the nearest traffic car */
                        const BR_Car *pp = &cs[BR_PLAYER]; int nt = -1; float nd = 40.0f;
                        for (int q = 8; q < BR_MAX_CARS; q++) if (cs[q].role == BR_ROLE_TRAFFIC) { float dsq = fabsf(br_track_pdelta(pp->s, cs[q].s)); if (dsq < nd) { nd = dsq; nt = q; } }
                        pg_log("AISPW t=%.0f s=%.0f d=%.1f v=%.0f reason=%d cul=%d fl=%x air=%d traffic: %s rel_s=%.0f rel_v=%.0f dd=%.1f shv=%.1f cint=%d", br_race_clock(), pp->s, pp->d, pp->speed, reason, cul, (unsigned)pp->flags, (pp->flags & BR_CF_AIRBORNE) != 0,
                               nt < 0 ? "none" : "near", nt < 0 ? 0.0f : br_track_pdelta(pp->s, cs[nt].s), nt < 0 ? 0.0f : cs[nt].speed * (float)cs[nt].dir - pp->speed, nt < 0 ? 0.0f : cs[nt].d - pp->d, (double)br_auto_shove_ago(), cul >= 1 && cul < BR_MAX_RACERS ? br_ai_intent(cul) : -1);
                    }
                    if (cul >= 1 && cul < BR_MAX_RACERS) rtp++;
                    else if (reason == BR_WRECK_TRAFFIC) pcr_traf++;
                    else if (reason == BR_WRECK_WALL) pcr_wall++;
                    else if (reason == BR_WRECK_OFFROAD) pcr_off++;
                    else if (reason == BR_WRECK_SHUNT) pcr_sh++;
                }
            } else if (e->kind == EV_HIT_CAR) {
                const BR_Car *A = &cs[e->a], *B = &cs[e->b];
                if (A->role != BR_ROLE_TRAFFIC && B->role != BR_ROLE_TRAFFIC) { if (e->a == BR_PLAYER || e->b == BR_PLAYER) hits_pr++; else hits_rr++; }
                if (fabsf(A->pos.y - B->pos.y) > 2.8f && !((A->flags | B->flags) & BR_CF_GHOST)) { wlvl++; if (getenv("BR_AIS_DBG")) pg_log("AISWLVL t=%.1f a=%d(%d s=%.0f y=%.1f fl=%x) b=%d(%d s=%.0f y=%.1f fl=%x) closing=%.1f", br_race_clock(), e->a, A->role, A->s, A->pos.y, (unsigned)A->flags, e->b, B->role, B->s, B->pos.y, (unsigned)B->flags, e->value); }                      /* a contact between two cars that are on different levels */
            } else if (e->kind == EV_LAP && e->a == BR_PLAYER && mode == 3 && p->lap >= 2 && p->lap <= laps) {
                int out = br_race_eliminate_last();
                lap_elim_done++;
                if (out == BR_PLAYER) { player_out = 1; F[F_ELIMLAP] = p->lap - 1; }
                n_alive_rivals = br_race_count() - 1;
            }
        }
        if (br_race_clock() > 8.0f && !(p->flags & BR_CF_WRECKED)) {          /* are there targets? rivals within 30 m / 40 m of the player */
            int c30 = 0, c40 = 0;
            for (int i = 1; i < BR_MAX_RACERS; i++) {
                if (cs[i].role != BR_ROLE_RIVAL || (cs[i].flags & (BR_CF_WRECKED | BR_CF_GHOST))) continue;
                float dx = cs[i].pos.x - p->pos.x, dz = cs[i].pos.z - p->pos.z, dd = sqrtf(dx * dx + dz * dz);
                if (getenv("BR_AIS_HIST")) { int b = dd < 30 ? 0 : dd < 60 ? 1 : dd < 120 ? 2 : dd < 250 ? 3 : 4; hist[b]++; if (cs[i].s_total > p->s_total) hist[5]++; }
                if (dd < 30.0f) c30++;
                if (dd < 40.0f) c40++;
            }
            if (getenv("BR_AIS_HIST") && t % 900 == 0) {
                char b2[200]; int o = 0;
                for (int i = 1; i < BR_MAX_RACERS; i++) o += snprintf(b2 + o, sizeof b2 - (size_t)o, " %c%.0f/%.0f%s", cs[i].flags & BR_CF_WRECKED ? 'W' : ' ', cs[i].s_total - p->s_total, cs[i].speed - p->speed, cs[i].flags & BR_CF_BOOSTING ? "b" : "");
                pg_log("AISGAPS t=%.0f psp=%.0f:%s", br_race_clock(), p->speed, b2);
            }
            n_t++; if (c30 >= 2) n30_t++; if (c40 >= 3) n40_t++;
        }
        float clock = br_race_clock();
        for (int i = 0; i < BR_MAX_CARS; i++) {
            const BR_Car *c = &cs[i];
            if (c->role == BR_ROLE_NONE || c->role == BR_ROLE_TRAFFIC || (c->flags & (BR_CF_WRECKED | BR_CF_GHOST))) { prev_d[i] = c->d; prev_k[i] = br_track_strand(c->s); continue; }
            int k = br_track_strand(c->s);
            if (!fell[i] && !(c->flags & BR_CF_AIRBORNE) && c->pos.y < br_track_height(c->s, c->d) - 5.0f) { fell[i] = 1; fellc++; if (getenv("BR_AIS_ROWS")) pg_log("AISFAULT fell through car %d at s=%.0f d=%.1f y=%.1f", i, c->s, c->d, c->pos.y); }
            if (k == prev_k[i] && br_track_barrier_between(c->s)) {          /* a solid median between the directions: the sign of d must not change */
                BR_RoadXS x; br_track_xs(c->s, &x);
                if (x.divided && x.med_half > 0.3f && x.med != BR_MED_KERB && prev_d[i] * c->d < 0 && fabsf(c->d) < 8.0f && fabsf(prev_d[i]) < 8.0f) { medx++; if (getenv("BR_AIS_ROWS")) pg_log("AISFAULT median crossed car %d at s=%.0f d=%.1f->%.1f", i, c->s, prev_d[i], c->d); }
            }
            prev_d[i] = c->d; prev_k[i] = k;
        }
        if (getenv("BR_AIS_DBG") && t == 0) {
            char b2[1200]; int o = 0;
            for (float ss = 0; ss < br_track_length() && o < 1100; ss += 120.0f) { BR_TrackPoint tq; br_track_at(ss, &tq); o += snprintf(b2 + o, sizeof b2 - (size_t)o, " %.0f:%.0f/%.4f/%.3f", ss, br_line_speed(0, ss), br_line_k_at(ss), tq.slope); }
            pg_log("AISPROF%s", b2);
        }
        if (getenv("BR_AIS_DBG") && t % 300 == 0 && t < 21600) {
            for (int i = 0; i < 6; i++) {
                char dl[256]; ai_debug_line(i, dl, sizeof dl);
                pg_log("AISDBG t=%.0f car%d s=%.1f (strand %d) d=%.1f spd=%.1f yaw=%.2f flags=%x total=%.0f pos=%.0f,%.0f,%.0f | %s", clock, i, cs[i].s, br_track_strand(cs[i].s), cs[i].d, cs[i].speed, cs[i].heading, (unsigned)cs[i].flags, cs[i].s_total, (double)cs[i].pos.x, (double)cs[i].pos.y, (double)cs[i].pos.z, dl);
            }
        }
        if (getenv("BR_AIS_WATCH")) {                       /* BR_AIS_WATCH=car,t0,t1: one line every 0.25 s for one car */
            int wc = 0; float w0 = 0, w1 = 0;
            if (sscanf(getenv("BR_AIS_WATCH"), "%d,%f,%f", &wc, &w0, &w1) == 3 && wc >= 0 && wc < BR_MAX_CARS && clock >= w0 && clock <= w1 && t % 15 == 0) {
                char dl[256]; ai_debug_line(wc, dl, sizeof dl);
                char ol[400]; ai_debug_objs(wc, ol, sizeof ol);
                BR_RoadXS wx; br_track_xs(cs[wc].s, &wx); BR_TrackPoint wtp; br_track_at(cs[wc].s, &wtp);
                pg_log("AISWATCH t=%.2f car%d s=%.1f st=%d d=%.1f spd=%.1f head=%.2f yaw=%.2f trk_yaw=%.2f fl=%x tot=%.0f xs[el %.1f er %.1f wl %.1f wr %.1f openL %d openR %d] | %s", clock, wc, cs[wc].s, br_track_strand(cs[wc].s), cs[wc].d, cs[wc].speed, cs[wc].heading, cs[wc].yaw, wtp.yaw, (unsigned)cs[wc].flags, cs[wc].s_total, wx.el, wx.er, wx.wl, wx.wr, wx.open_l, wx.open_r, dl); pg_log("AISOBJS%s", ol);
            }
        }
        /* faults */
        for (int i = 1; i < BR_MAX_RACERS; i++) {
            BR_Car *c = &cs[i];
            if (c->role != BR_ROLE_RIVAL || br_race_eliminated(i)) continue;
            const BR_Handling *hd = c->hd;
            if (!W.over[i] && fabsf(c->speed) > hd->top_speed * hd->boost_speed * 1.012f) { W.over[i] = 1; F[F_OVERCAP]++; if (getenv("BR_AIS_ROWS")) pg_log("AISFAULT overcap car %d %.1f > %.1f flags=%x s=%.0f vy=%.1f air=%d boosting=%d t=%.0f", i, c->speed, hd->top_speed * hd->boost_speed, (unsigned)c->flags, c->s, c->vy, (c->flags & BR_CF_AIRBORNE) != 0, (c->flags & BR_CF_BOOSTING) != 0, br_race_clock()); }
            int queued = 0;          /* waiting behind a wreck that is still leaving (a queue, not a fault) */
            for (int j = 0; j < BR_MAX_CARS && !queued; j++) {
                const BR_Car *o = &cs[j];
                if (o == c || o->role == BR_ROLE_NONE || !(o->flags & BR_CF_WRECKED) || o->wreck_t > 9.0f) continue;
                float a = br_track_pdelta(c->s, o->s);
                if (a > -3.0f && a < 25.0f && fabsf(o->d - c->d) < 6.0f) queued = 1;
            }
            int quiet = queued || (c->flags & (BR_CF_WRECKED | BR_CF_GHOST)) || br_drive_standin(i) || br_race_finished(i) || clock < 6.0f;
            if (quiet) { W.prog_ref[i] = c->s_total; W.prog_t[i] = clock; }
            else if (c->s_total - W.prog_ref[i] > 8.0f) { W.prog_ref[i] = c->s_total; W.prog_t[i] = clock; }
            else if (clock - W.prog_t[i] > 4.0f) { F[F_STUCK]++; W.prog_ref[i] = c->s_total; W.prog_t[i] = clock; if (getenv("BR_AIS_ROWS")) { char dl[256]; ai_debug_line(i, dl, sizeof dl); pg_log("AISFAULT stuck car %d at s=%.0f d=%.1f v=%.1f t=%.0f flags=%x brain: %s", i, c->s, c->d, c->speed, clock, (unsigned)c->flags, dl); } }
            BR_TrackPoint tp; br_track_at(c->s, &tp);
            if (!quiet && fabsf(wrap_pi(c->heading - tp.yaw)) > 2.2f && fabsf(c->speed) > 3.0f) { W.wrong_t[i] += PG_DT; if (W.wrong_t[i] > 3.5f) { F[F_WRONG]++; W.wrong_t[i] = -5.0f; if (getenv("BR_AIS_ROWS")) pg_log("AISFAULT wrong way car %d at s=%.0f", i, c->s); } }
            else if (W.wrong_t[i] > 0) W.wrong_t[i] = 0;
        }
        /* pack sampling */
        sample_t += PG_DT;
        if (sample_t >= 1.0f && clock > 8.0f) {
            sample_t -= 1.0f;
            if (!(p->flags & BR_CF_WRECKED) && !br_race_finished(BR_PLAYER) && !br_race_eliminated(BR_PLAYER) && br_race_count() > 1) {
                int pl = br_race_place(BR_PLAYER);
                float vv = fmaxf(fabsf(p->speed), 25.0f);
                if (pl > 1) {
                    int lead = br_race_car_at(1);
                    float g = (cs[lead].s_total - p->s_total) / vv;
                    gap_samples++; if (g > 5.0f) gap_over5++; if (g > gap_max) gap_max = g;
                }
                float mx = -1e9f, mn = 1e9f;
                for (int i = 0; i < BR_MAX_RACERS; i++) if ((cs[i].role == BR_ROLE_RIVAL || i == 0) && !br_race_eliminated(i)) { mx = fmaxf(mx, cs[i].s_total); mn = fminf(mn, cs[i].s_total); }
                lead_samples++; if ((mx - mn) / vv > 12.0f) lead_over12++;
            }
        }
        /* end conditions */
        if (mode == 1) { if (clock >= 180.0f) break; }
        else {
            if (player_out) break;
            if (br_race_finished(BR_PLAYER)) {
                if (fin_player <= 0) fin_player = br_race_finish_time(BR_PLAYER);
                int allf = 1;
                for (int i = 1; i < BR_MAX_RACERS; i++) if (cs[i].role == BR_ROLE_RIVAL && !br_race_eliminated(i) && !br_race_finished(i)) allf = 0;
                if (allf) break;
                finish_wait += PG_DT;
                if (finish_wait > 60.0f) break;
            }
            if (clock > clock_limit) break;
        }
    }
    float clock = br_race_clock();
    F[F_TIME] = clock;
    F[F_RV_TRAF] = rv_traf / (double)(rivals > 0 ? rivals : 1);
    F[F_RV_WALL] = rv_wall / (double)(rivals > 0 ? rivals : 1);
    F[F_RV_OTH] = rv_oth / (double)(rivals > 0 ? rivals : 1);
    F[F_RR] = rr; F[F_TD] = td; F[F_TDW] = tdw; F[F_TDT] = tdt; F[F_TDO] = tdo; F[F_TDM] = tdm; F[F_TDW] = tdw; F[F_TDT] = tdt; F[F_TDO] = tdo; F[F_TDM] = tdm; F[F_RTP] = rtp; F[F_PCR] = pcr; F[F_PCR_TRAF] = pcr_traf; F[F_PCR_WALL] = pcr_wall; F[F_HITS_PR] = hits_pr; F[F_HITS_RR] = hits_rr;
    F[F_WRECKS] = br_race_wrecks(BR_PLAYER);
    if (getenv("BR_AIS_HIST") && n_t) pg_log("AISHIST rival-ticks per tick: <30m %.2f 30-60 %.2f 60-120 %.2f 120-250 %.2f >250 %.2f (ahead of player %.2f)", (double)hist[0] / n_t, (double)hist[1] / n_t, (double)hist[2] / n_t, (double)hist[3] / n_t, (double)hist[4] / n_t, (double)hist[5] / n_t);
    F[F_N30] = n_t ? 100.0 * n30_t / n_t : 0; F[F_N40] = n_t ? 100.0 * n40_t / n_t : 0;
    {
        const BR_ContactFunnel *fu = br_contact_funnel();
        F[F_FATT] = fu->attempts; F[F_FALONG] = fu->alongside; F[F_FHARD] = fu->hard; F[F_FREAR] = fu->rear; F[F_FOOC] = fu->ooc;
        F[F_FOOCW] = fu->ooc_wreck; F[F_FPIN] = fu->pins; F[F_FPINW] = fu->pin_wreck; F[F_FSPUN] = fu->spun;
    }
    F[F_NEAR] = br_stats(BR_PLAYER)->near_misses;
    F[F_PILEUP] = br_traffic_pileups() - ev_before_pile;
    F[F_TRAF_PASSED] = br_traffic_passed();
    F[F_UNFAIR] = br_traffic_unfair_count() - ev_before_unfair;
    F[F_GAPMAX] = gap_max;
    F[F_GAP5] = gap_samples ? 100.0 * gap_over5 / gap_samples : 0;
    F[F_LEAD12] = lead_samples ? 100.0 * lead_over12 / lead_samples : 0;
    int pl = br_race_finished(BR_PLAYER) ? br_race_finished(BR_PLAYER) : br_race_place(BR_PLAYER);
    F[F_PLACE] = pl; F[F_WIN] = pl == 1 ? 100 : 0; F[F_PODIUM] = pl <= 3 ? 100 : 0;
    if (mode == 0 || mode == 3) {
        float mn = 1e9f, mx = 0;
        for (int i = 0; i < BR_MAX_RACERS; i++) if (br_race_finished(i)) { float ft = br_race_finish_time(i); mn = fminf(mn, ft); mx = fmaxf(mx, ft); }
        F[F_SPREAD] = mx > mn ? mx - mn : 0;
    }
    if (mode == 2) {
        float tp = br_race_finish_time(BR_PLAYER), tr1 = br_race_finish_time(1);
        if (tp > 0 && tr1 > 0) F[F_DUELGAP] = fabsf(tp - tr1);
        else { float v = fmaxf(fabsf(p->speed), 25.0f); F[F_DUELGAP] = fabsf(p->s_total - cs[1].s_total) / v; }
    }
    F[F_VIS] = br_traffic_in_view_events() - ev_before_vis;
    {
        int nr = 0, nf = 0;
        for (int i = 0; i < BR_MAX_RACERS; i++) if (cs[i].role == BR_ROLE_PLAYER || cs[i].role == BR_ROLE_RIVAL) { nr++; if (br_race_finished(i)) nf++; }
        F[F_FIN] = mode == 1 ? 100.0 : nr ? 100.0 * nf / nr : 0;
        F[F_FELL] = fellc; F[F_WLVL] = wlvl; F[F_MEDX] = medx; F[F_PCR_OFF] = pcr_off; F[F_PCR_SHUNT] = pcr_sh;
        BR_CrossStats xs; br_traffic_cross_stats(&xs);
        F[F_JFAIR] = xs.unfair; F[F_XSPAWN] = xs.spawned; F[F_XHIT] = xs.racer_hits;
        F[F_FORKT] = br_ai_forks_taken(); { int rs = 0, rw = 0; br_ai_recoveries(&rs, &rw); F[F_RECS] = rs; F[F_RECW] = rw; }
    }
    (void)fin_first_rival; (void)lap_elim_done; (void)n_alive_rivals;
}

static void add_group(int mode, int track, int route, int rev, int fork, int cls, int skill, const double *F)
{
    Group *g = NULL;
    for (int i = 0; i < ngroups; i++) if (groups[i].mode == mode && groups[i].track == track && groups[i].route == route && groups[i].rev == rev && groups[i].fork == fork && groups[i].cls == cls && groups[i].skill == skill) g = &groups[i];
    if (!g && ngroups < 192) { g = &groups[ngroups++]; memset(g, 0, sizeof *g); g->mode = mode; g->track = track; g->route = route; g->rev = rev; g->fork = fork; g->cls = cls; g->skill = skill; }
    if (!g) return;
    g->n++;
    for (int k = 0; k < F_COUNT; k++) g->v[k] += F[k];
}

static void label(char *b, size_t n, int track, int route, int rev, int fork)
{
    snprintf(b, n, "%s%s%s%s", br_track_id(track), route ? (route == 1 ? "/r1" : route == 2 ? "/r2" : "/r3") : "", rev ? "/rev" : "", fork < 0 ? "" : fork ? "/fork" : "/nofork");
}

static void print_table(const int *cols, int ncols)
{
    char line[512]; int n = 0;
    n += snprintf(line + n, sizeof line - (size_t)n, "AIT %-7s %-22s %-3s %-2s %2s", "mode", "track", "cls", "sk", "n");
    for (int c = 0; c < ncols; c++) n += snprintf(line + n, sizeof line - (size_t)n, " %7s", FN[cols[c]]);
    pg_log("%s", line);
    for (int i = 0; i < ngroups; i++) {
        const Group *g = &groups[i];
        char lab[64]; label(lab, sizeof lab, g->track, g->route, g->rev, g->fork);
        n = snprintf(line, sizeof line, "AIT %-7s %-22s %-3d %-2d %2d", MODE_NAME[g->mode], lab, g->cls, g->skill, g->n);
        for (int c = 0; c < ncols; c++) n += snprintf(line + n, sizeof line - (size_t)n, " %7.2f", g->v[cols[c]] / (double)(g->n ? g->n : 1));
        pg_log("%s", line);
    }
}

/* BR_AIS_EVENTS=1: play the tour's own events (road, mode, class, laps, rivals, difficulty) with the autopilot at the chosen skills and seeds.
 * BR_AIS_EV=a-b or a,b,c (1-based event numbers, default all).  One AIEV line per (event or series leg, skill); hot laps are skipped. */
static void run_events(int seeds, int full)
{
    int ns = 0, skills[8];
    ns = getenv("BR_AIS_SKILLS") ? parse_list(getenv("BR_AIS_SKILLS"), skills, 8) : 0;
    if (!ns) { skills[0] = 0; skills[1] = 1; skills[2] = 2; ns = 3; }
    int sel[160], nsel = 0, nev = br_ev_count();
    const char *e = getenv("BR_AIS_EV");
    if (e && *e) {
        while (*e && nsel < 160) {
            int a = atoi(e); while (*e && *e != ',' && *e != '-') e++;
            int b = a;
            if (*e == '-') { e++; b = atoi(e); while (*e && *e != ',') e++; }
            if (*e == ',') e++;
            for (int k = a; k <= b && nsel < 160; k++) if (k >= 1 && k <= nev) sel[nsel++] = k - 1;
        }
    } else for (int k = 0; k < nev && nsel < 160; k++) sel[nsel++] = k;
    static const int MODE_OF[EM_COUNT] = { 0, 1, 2, -1, 3, 0 };
    static const int AIMODE_OF[EM_COUNT] = { BR_AIMODE_RACE, BR_AIMODE_RAMPAGE, BR_AIMODE_DUEL, BR_AIMODE_HOTLAP, BR_AIMODE_ELIM, BR_AIMODE_SERIES };
    double tot[3][3][8]; memset(tot, 0, sizeof tot);          /* [skill][region][place, gold, medal, td, rtp, pcr, n, spread] */
    pg_log("AIEV  ev key     mode     road                   cls lap  diff  sk  n  place  win%% medal%%  tdwn   r>pl  pl_cr spread   time stuck wrong fell  fin%%   n30");
    for (int si = 0; si < nsel; si++) {
        int ev = sel[si];
        const BR_EventDef *d = br_ev(ev);
        if (d->mode == EM_HOTLAP || !br_ev_available(ev)) continue;
        int legs = d->mode == EM_SERIES ? 3 : 1;
        for (int leg = 0; leg < legs; leg++) {
            int lay = br_ev_layout(d, leg), rt = br_ev_route(d, leg), rv = br_ev_rev(d, leg), laps = br_ev_laps(d, leg);
            float dk = br_ev_difficulty(ev) + (d->mode == EM_SERIES ? 0.02f * (float)leg : 0.0f);
            if (dk > 1.0f) dk = 1.0f;
            int mode = MODE_OF[d->mode];
            br_track_load_route(lay, rt, rv);
            int open_route = br_track_is_open();
            if (open_route && (mode == 1 || mode == 3)) continue;
            ov_laps = laps; ov_rivals = d->rivals; ov_aimode = AIMODE_OF[d->mode]; ov_diff = dk; ov_place = d->mode == EM_DUEL ? 1 : 4;
            for (int k = 0; k < ns; k++) {
                double sum[F_COUNT]; memset(sum, 0, sizeof sum);
                double medal = 0, gold = 0;
                for (int seed = env_int("BR_AIS_SEED0", 1); seed < env_int("BR_AIS_SEED0", 1) + seeds; seed++) {
                    double F[F_COUNT];
                    run_race(mode, lay, rt, rv, -1, d->cls, skills[k], seed, F, full);
                    for (int q = 0; q < F_COUNT; q++) sum[q] += F[q];
                    if (mode == 1) { int w = (int)F[F_WRECKS]; if (w >= br_target_rampage(d->cls, 1)) medal++; if (w >= br_target_rampage(d->cls, 3)) gold++; }
                    else if (mode == 2) { if (F[F_PLACE] <= 1.0) { medal++; gold++; } }
                    else { if (F[F_PLACE] <= 3.0) medal++; if (F[F_PLACE] <= 1.0) gold++; }
                }
                double n = seeds;
                int reg = d->loc / BR_LOC_PER_REG;
                char road[40]; snprintf(road, sizeof road, "%s%s%s", br_track_id(lay), rt ? (rt == 1 ? "/r1" : rt == 2 ? "/r2" : "/r3") : "", rv ? "/rev" : "");
                pg_log("AIEV %3d %-7s %-8s %-22s %d   %2d  %.2f  %d  %2d  %5.2f %5.0f %5.0f  %5.2f  %5.2f  %5.2f %6.1f %6.0f %5.2f %5.2f %4.2f %5.0f %5.1f",
                       ev + 1, d->key ? d->key : "?", br_mode_name(d->mode), road, d->cls, laps, (double)dk, skills[k], seeds,
                       sum[F_PLACE] / n, 100.0 * gold / n, 100.0 * medal / n, sum[F_TD] / n, sum[F_RTP] / n, sum[F_PCR] / n, sum[F_SPREAD] / n, sum[F_TIME] / n,
                       sum[F_STUCK] / n, sum[F_WRONG] / n, sum[F_FELL] / n, sum[F_FIN] / n, sum[F_N30] / n);
                if (skills[k] >= 0 && skills[k] < 3 && reg >= 0 && reg < 3) {
                    double *t = tot[skills[k]][reg];
                    t[0] += sum[F_PLACE] / n; t[1] += gold / n; t[2] += medal / n; t[3] += sum[F_TD] / n; t[4] += sum[F_RTP] / n; t[5] += sum[F_PCR] / n; t[6] += 1; t[7] += sum[F_SPREAD] / n;
                }
            }
        }
    }
    ov_laps = ov_rivals = ov_aimode = ov_place = -1; ov_diff = -9.0f;
    for (int k = 0; k < 3; k++) for (int g = 0; g < 3; g++) {
        const double *t = tot[k][g];
        if (t[6] > 0) pg_log("AIEVSUM skill %d region %d legs %.0f place %.2f gold %.0f%% medal %.0f%% takedowns %.2f taken_by_rivals %.2f player_crashes %.2f spread %.1f", k, g, t[6], t[0] / t[6], 100.0 * t[1] / t[6], 100.0 * t[2] / t[6], t[3] / t[6], t[4] / t[6], t[5] / t[6], t[7] / t[6]);
    }
}

void br_ai_stats_run(void)
{
    if (env_int("BR_AIS_EVENTS", 0)) { run_events(env_int("BR_AIS_SEEDS", 5), env_int("BR_AIS_FULL", 0)); pg_log("AIS batch done"); return; }
    int tracks[16], classes[8], skills[8], modes[4];
    int nt = getenv("BR_AIS_TRACKS") ? parse_list(getenv("BR_AIS_TRACKS"), tracks, 16) : 0;
    if (!nt) for (int i = 0; i < br_track_count() && i < 16; i++) tracks[nt++] = i;
    int tour = !getenv("BR_AIS_CLASSES") || !strcmp(getenv("BR_AIS_CLASSES"), "tour");
    int nc = tour ? 0 : parse_list(getenv("BR_AIS_CLASSES"), classes, 8);
    int ns = getenv("BR_AIS_SKILLS") ? parse_list(getenv("BR_AIS_SKILLS"), skills, 8) : 0;
    if (!ns) { skills[0] = 0; skills[1] = 1; skills[2] = 2; ns = 3; }
    int nm = 0;
    {
        const char *e = getenv("BR_AIS_MODES");
        if (!e || !*e) e = "race";
        char buf[64]; snprintf(buf, sizeof buf, "%s", e);
        for (char *tok = strtok(buf, ","); tok && nm < 4; tok = strtok(NULL, ",")) for (int m = 0; m < 4; m++) if (!strcmp(tok, MODE_NAME[m])) modes[nm++] = m;
    }
    int seeds = env_int("BR_AIS_SEEDS", 5), rows = env_int("BR_AIS_ROWS", 0), full = env_int("BR_AIS_FULL", 0);
    int routes[8], nroutes = getenv("BR_AIS_ROUTES") ? parse_list(getenv("BR_AIS_ROUTES"), routes, 8) : 0;      /* route indexes (default 0 = the lap) */
    int revs[2], nrevs = getenv("BR_AIS_REVERSE") ? parse_list(getenv("BR_AIS_REVERSE"), revs, 2) : 0;          /* 0,1 (default 0) */
    int forks[3], nforks = getenv("BR_AIS_FORK") ? parse_list(getenv("BR_AIS_FORK"), forks, 3) : 0;             /* -1 by character, 0 never, 1 always (default -1) */
    if (!nroutes) { routes[0] = 0; nroutes = 1; }
    if (!nrevs) { revs[0] = 0; nrevs = 1; }
    if (!nforks) { forks[0] = -1; nforks = 1; }
    /* the classes the tour drives on each track (flow_data.c); the engine test layouts use all three */
    static const int TOUR[6][3] = { { 0, -1, -1 }, { 0, 1, -1 }, { 0, 1, -1 }, { 1, -1, -1 }, { 1, 2, -1 }, { 2, -1, -1 } };
    pg_log("AIS batch: %d tracks, skills %d, modes %d, %d seeds, %s tick", nt, ns, nm, seeds, full ? "full" : "lean");
    for (int ti = 0; ti < nt; ti++) {
        int track = tracks[ti];
        int cl[8], ncl = 0;
        if (tour && track < 6) { for (int k = 0; k < 3; k++) { if (TOUR[track][k] >= 0) cl[ncl++] = TOUR[track][k]; } }
        else if (tour) { cl[ncl++] = 1; }
        else for (int k = 0; k < nc; k++) cl[ncl++] = classes[k];
        for (int ri = 0; ri < nroutes; ri++) {
            if (routes[ri] >= br_track_route_count(track)) continue;
            for (int vi = 0; vi < nrevs; vi++)
                for (int fi = 0; fi < nforks; fi++)
                    for (int mi = 0; mi < nm; mi++) {
                        int open_route = 0;
                        if (br_track_index() != track || br_track_route_index() != routes[ri] || br_track_reversed() != revs[vi]) br_track_load_route(track, routes[ri], revs[vi]);
                        open_route = br_track_is_open();
                        if (open_route && (modes[mi] == 1 || modes[mi] == 3)) continue;           /* open routes: race and duel only */
                        for (int ci = 0; ci < ncl; ci++)
                            for (int si = 0; si < ns; si++)
                                for (int seed = env_int("BR_AIS_SEED0", 1); seed < env_int("BR_AIS_SEED0", 1) + seeds; seed++) {
                                    double F[F_COUNT];
                                    int rc0[4]; br_contact_res_counts(&rc0[0], &rc0[1], &rc0[2], &rc0[3]);
                                    run_race(modes[mi], track, routes[ri], revs[vi], forks[fi], cl[ci], skills[si], seed, F, full);
                                    int rc1[4]; br_contact_res_counts(&rc1[0], &rc1[1], &rc1[2], &rc1[3]);
                                    add_group(modes[mi], track, routes[ri], revs[vi], forks[fi], cl[ci], skills[si], F);
                                    if (rows) {
                                        char lab[64]; label(lab, sizeof lab, track, routes[ri], revs[vi], forks[fi]);
                                        pg_log("AISROW %s %s cls%d sk%d seed%d: place %.0f spread %.1f gapmax %.1f rv traf %.2f wall %.2f oth %.2f rr %.0f takedowns %.0f rtp %.0f pl-crash %.0f stuck %.0f wrong %.0f overcap %.0f unfair %.0f inview %.0f fin %.0f fell %.0f wlvl %.0f medx %.0f jfair %.0f recov %.0f/%.0f time %.0f",
                                               MODE_NAME[modes[mi]], lab, cl[ci], skills[si], seed, F[F_PLACE], F[F_SPREAD], F[F_GAPMAX], F[F_RV_TRAF], F[F_RV_WALL], F[F_RV_OTH], F[F_RR], F[F_TD], F[F_RTP], F[F_PCR],
                                               F[F_STUCK], F[F_WRONG], F[F_OVERCAP], F[F_UNFAIR], F[F_VIS], F[F_FIN], F[F_FELL], F[F_WLVL], F[F_MEDX], F[F_JFAIR], F[F_RECS], F[F_RECW], F[F_TIME]);
                                        pg_log("AISRES %s sk%d seed%d: catastrophic %d heavy %d overflow %d punts %d", lab, skills[si], seed, rc1[0] - rc0[0], rc1[1] - rc0[1], rc1[2] - rc0[2], rc1[3] - rc0[3]);
                                    }
                                }
                    }
        }
    }
    static const int C1[] = { F_PLACE, F_WIN, F_PODIUM, F_SPREAD, F_GAPMAX, F_GAP5, F_LEAD12, F_RV_TRAF, F_RV_WALL, F_RV_OTH, F_RR, F_TD, F_RTP, F_PCR };
    static const int C2[] = { F_PCR_TRAF, F_PCR_WALL, F_STUCK, F_WRONG, F_OVERCAP, F_UNFAIR, F_VIS, F_DUELGAP, F_WRECKS, F_ELIMLAP, F_TIME, F_NEAR, F_PILEUP, F_HITS_PR, F_HITS_RR, F_TRAF_PASSED };
    print_table(C1, (int)(sizeof C1 / sizeof C1[0]));
    print_table(C2, (int)(sizeof C2 / sizeof C2[0]));
    static const int C3[] = { F_TD, F_TDW, F_TDT, F_TDO, F_TDM, F_RTP, F_PCR, F_RV_TRAF, F_RR, F_WRECKS };
    print_table(C3, (int)(sizeof C3 / sizeof C3[0]));
    static const int C4[] = { F_N30, F_N40, F_FATT, F_FALONG, F_FHARD, F_FREAR, F_FOOC, F_FOOCW, F_FPIN, F_FPINW, F_FSPUN };
    print_table(C4, (int)(sizeof C4 / sizeof C4[0]));
    static const int C5[] = { F_FIN, F_STUCK, F_WRONG, F_FELL, F_WLVL, F_MEDX, F_PCR, F_PCR_TRAF, F_PCR_WALL, F_PCR_OFF, F_PCR_SHUNT, F_TD, F_UNFAIR, F_JFAIR, F_XSPAWN, F_XHIT, F_FORKT, F_OVERCAP, F_RECS, F_RECW };
    print_table(C5, (int)(sizeof C5 / sizeof C5[0]));
    pg_log("AIS cost: rivals think %.1f us/tick, traffic %.1f us/tick (dev machine, whole batch mean)", ai_prof_us(), traffic_prof_us());
    pg_log("AIS batch done");
}

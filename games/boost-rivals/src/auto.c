/* auto.c - developer tools: the autopilot (BR_AUTO), the handling tests (BR_TEST), telemetry (BR_LOG), the simulation-only fast
 * mode (BR_SIMX) and the screenshot switches (BR_START, BR_SPEED, BR_CAMANG/BR_CAMDIST/BR_CAMH).  None of this runs for a
 * player: every switch is an environment variable read lazily, and without them the module does nothing.
 *
 *   BR_AUTO=1   autopilot drives the player through the normal controls struct (racing line, brake-tap drifts, boost on straights,
 *               steers around traffic and rivals)
 *   BR_AUTO=2   same, but also takes the long straight in the oncoming half (to see the ONCOMING reward)
 *   BR_AUTO=3   risk taker: oncoming runs, hugs traffic for near misses, tailgates rivals, drifts every long bend, boosts eagerly
 *   BR_AUTO=4   as 3, and rams / shoves the rival it has been tailgating (to test contacts, shoves, wrecks by shunting)
 *   BR_TEST=accel|corner|fill   handling measurements, logged with pg_log (see README); they run without rivals and traffic
 *   BR_START=s  start distance in metres        BR_SPEED=kmh  start speed
 *   BR_BOOST=f  start with the bar f full (0..1)
 *   BR_LOG=1|2|3  lap summaries and a race report at the end / per-second telemetry / the race table every 10 s
 *   BR_SIMX=n   run n simulation ticks per rendered tick (the render is the slow part headless): a 5 minute race costs seconds
 *   BR_RIVALS=n (default 5)  BR_TRAFFIC=passes per 10 s (default 3, 0 = none)  BR_LAPS=n  BR_CLASS=0|1|2 (player's car class)
 *   BR_CAMANG=deg BR_CAMDIST=m BR_CAMH=m   orbit camera around the player car (screenshots of the car)
 */
#include "ai_priv.h"

#include <stdlib.h>
#include <string.h>

enum { T_NONE, T_ACCEL, T_CORNER, T_FILL };

static struct {
    int loaded, autop, test, log, cam, simx, rivals, laps, cls;
    float start_s, start_kmh, ang, dist, h, traffic;
} env;

static void load_env(void)
{
    if (env.loaded) return;
    env.loaded = 1;
    const char *a = getenv("BR_AUTO"), *t = getenv("BR_TEST"), *s = getenv("BR_START"), *v = getenv("BR_SPEED"), *l = getenv("BR_LOG");
    env.autop = a ? atoi(a) : 0;
    env.test = T_NONE;
    if (t) { env.test = !strcmp(t, "accel") ? T_ACCEL : !strcmp(t, "corner") ? T_CORNER : !strcmp(t, "fill") ? T_FILL : T_NONE; if (env.test && !env.autop) env.autop = 1; }
    env.start_s = s ? (float)atof(s) : -1.0f;
    env.start_kmh = v ? (float)atof(v) : -1.0f;
    env.log = l ? atoi(l) : 0;
    const char *ca = getenv("BR_CAMANG"), *cd = getenv("BR_CAMDIST"), *ch = getenv("BR_CAMH");
    env.cam = ca != NULL; env.ang = ca ? (float)atof(ca) : 0; env.dist = cd ? (float)atof(cd) : 7.0f; env.h = ch ? (float)atof(ch) : 2.2f;
    const char *sx = getenv("BR_SIMX"), *rv = getenv("BR_RIVALS"), *tr = getenv("BR_TRAFFIC"), *lp = getenv("BR_LAPS"), *cl = getenv("BR_CLASS");
    env.simx = sx ? atoi(sx) : 1; if (env.simx < 1) env.simx = 1; if (env.simx > 200) env.simx = 200;
    env.rivals = rv ? atoi(rv) : 5; if (env.rivals < 0) env.rivals = 0; if (env.rivals > 7) env.rivals = 7;
    env.traffic = tr ? (float)atof(tr) : -1.0f;
    env.laps = lp ? atoi(lp) : 0;
    env.cls = cl ? atoi(cl) : 0;
    if (env.test) { env.rivals = 0; env.traffic = 0.0f; }                  /* handling tests want an empty road */
}
static int pilot_override;                       /* T7: the title attract flyby drives on autopilot */
int   br_dev_auto(void)        { load_env(); return env.autop ? env.autop : pilot_override; }
int   br_dev_auto_env(void)    { load_env(); return env.autop; }          /* the developer's BR_AUTO only (menus auto-confirm on it) */
void  br_auto_pilot(int on)    { pilot_override = on ? 1 : 0; }
float br_dev_start_s(void)     { load_env(); return env.start_s; }
float br_dev_start_speed(void) { load_env(); return env.start_kmh; }
int   br_dev_log(void)         { load_env(); return env.log; }
int   br_dev_evlog(void)       { static int v = -1; if (v < 0) v = getenv("BR_EVLOG") != NULL; return v; }
int   br_dev_simx(void)        { load_env(); return env.simx; }
int   br_dev_class(void)       { load_env(); return env.cls; }
int   br_dev_rivals(void)      { load_env(); return env.rivals; }
float br_dev_traffic(void)     { load_env(); return env.traffic; }
int   br_dev_laps(void)        { load_env(); return env.laps; }
int   br_dev_camera(float *angle_deg, float *dist, float *height)
{
    load_env();
    if (!env.cam) return 0;
    *angle_deg = env.ang; *dist = env.dist; *height = env.h;
    return 1;
}

/* ---------------------------------------------------------------- helpers */

static float straight_s0, straight_s1, sweep_a, sweep_b, hair_a, hair_b;
static int   have_hair, have_sweep, np;
#define STEP 4.0f

static int g_skill = -1, ap_init;
void br_auto_set_skill(int level) { g_skill = level < 0 ? 0 : level > 2 ? 2 : level; ap_init = 0; }
int  br_auto_skill(void) { if (g_skill < 0) { const char *e = getenv("BR_AUTO_SKILL"); g_skill = e ? atoi(e) : 1; if (g_skill < 0) g_skill = 0; if (g_skill > 2) g_skill = 2; } return g_skill; }

int br_auto_init(void)
{
    load_env();
    if (getenv("BR_BOOST")) { BR_Car *p = br_player(); p->boost = p->boost_cap * (float)atof(getenv("BR_BOOST")); }   /* dev: start with a charged bar */
    float L = br_track_length();
    np = (int)(L / STEP);
    if (np < 8) { np = 0; return 0; }
    /* longest straight (|curvature| tiny) */
    int best = 0, bi = 0;
    for (int i = 0; i < np; i++) {
        int n = 0;
        while (n < np && br_line_kmax((float)((i + n) % np) * STEP, 0.0f) < 0.0006f) n++;
        if (n > best) { best = n; bi = i; }
    }
    straight_s0 = (float)bi * STEP; straight_s1 = straight_s0 + (float)best * STEP;
    have_hair = br_track_feature(BR_TF_HAIRPIN, 0, &hair_a, &hair_b);
    /* the fastest sustained bend: 80 m windows with mean |k| in 0.0025..0.007 and one sign */
    float bestk = 0; have_sweep = 0;
    for (int i = 0; i < np; i++) {
        float sum = 0, sg = 0; int ok = 1;
        for (int k = 0; k < 20; k++) {
            BR_TrackPoint tp; br_track_at(((float)i + (float)k) * STEP, &tp);
            sum += fabsf(tp.curv); sg += tp.curv;
            if (fabsf(tp.curv) < 0.0015f) ok = 0;
        }
        float mean = sum / 20.0f;
        if (ok && fabsf(sg) > 0.98f * sum && mean > 0.0025f && mean < 0.007f && mean > bestk) { bestk = mean; sweep_a = (float)i * STEP; sweep_b = sweep_a + 80.0f; have_sweep = 1; }
    }
    pg_log("auto: %d samples, longest straight s=%.0f..%.0f (%.0f m), hairpin %s %.0f..%.0f, sweeper %s %.0f..%.0f (R~%.0f m)",
           np, straight_s0, straight_s1, straight_s1 - straight_s0, have_hair ? "yes" : "no", hair_a, hair_b,
           have_sweep ? "yes" : "no", sweep_a, sweep_b, bestk > 0 ? 1.0f / bestk : 0.0f);
    {
        static const char *nm[4] = { "tunnel", "bridge", "jump", "hairpin" };
        static const int fl[4] = { BR_TF_TUNNEL, BR_TF_BRIDGE, BR_TF_JUMP, BR_TF_HAIRPIN };
        for (int f = 0; f < 4; f++) { float a, b; for (int n = 0; br_track_feature(fl[f], n, &a, &b); n++) pg_log("auto: feature %s #%d s=%.0f..%.0f", nm[f], n, a, b); }
    }
    if (getenv("BR_JUMPLOG")) {
        float a, b;
        if (br_track_feature(BR_TF_JUMP, 0, &a, &b))
            for (float x = a - 40.0f; x < b + 40.0f; x += 12.0f) {
                BR_TrackPoint t0, t1, t2; br_track_at(x - 6, &t0); br_track_at(x, &t1); br_track_at(x + 6, &t2);
                float kv = (t2.slope - t0.slope) / 12.0f;
                pg_log("jump s=%.0f y=%.2f slope=%.3f vert_curv=%.5f  g-limit speed=%.0f km/h", x, t1.pos.y, t1.slope, kv, kv < 0 ? sqrtf(BR_G / -kv) * 3.6f : 0.0f);
            }
    }
    if (getenv("BR_AISTATS")) br_ai_stats_run();
    return 0;
}

/* ---------------------------------------------------------------- driving */
/* The autopilot is a human-like player model: the shared driver brain (ai_brain.c) with a skill profile.  novice: slow, inattentive, rarely
 * boosts, never drifts, hardly hunts; average: the pace of a decent player, drifts long bends, boosts straights, takes a rival down now and
 * then; expert: near the limit, boosts and drifts eagerly, hunts rivals.  BR_AUTO=3/4 (the old risk-taker levels) add the oncoming lane
 * and more appetite for takedowns.  BR_AUTO_SKILL=0|1|2 sets the skill, br_auto_set_skill() does the same. */
static AiDriver ap;
static float ap_shove_clk = -99.0f;
float br_auto_shove_ago(void) { return br_race_clock() - ap_shove_clk; }
static int      ap_wrecked;
static float    ap_clock, ap_stot;

static float want_d(float s, int oncoming_ok)
{
    (void)oncoming_ok;
    return br_line_d(s + 14.0f);
}

static void ap_setup(const BR_Car *c)
{
    static const float PF[3]   = { 0.800f, 0.930f, 0.995f };      /* share of the curvature-limited speed */
    static const float NOT[3]  = { 95.0f, 150.0f, 230.0f };       /* how far it notices things (m) */
    static const float LAP[3]  = { 0.050f, 0.015f, 0.004f };      /* inattention per s */
    static const float MIS[3]  = { 0.030f, 0.009f, 0.002f };      /* mistakes per s */
    static const float AGG[3]  = { 0.05f, 0.70f, 1.00f };         /* appetite for takedowns */
    static const float BST[3]  = { 0.10f, 0.55f, 0.90f };
    static const float DRF[3]  = { 0.0f, 0.55f, 0.90f };
    static const float RSK[3]  = { 0.20f, 0.45f, 0.65f };
    int k = br_auto_skill();
    ai_driver_setup(&ap, 0, 0.5f, 0);
    ap.pace_f = PF[k]; ap.notice_m = NOT[k]; ap.lapse_rate = LAP[k]; ap.mistake_rate = MIS[k];
    if (k == 0) { ap.lapse_rate *= AI_TUNE("LAPK0", 1.0f); ap.mistake_rate *= AI_TUNE("MISK0", 1.0f); ap.pace_f += AI_TUNE("PFK0", 0.0f); }
    if (k == 1) { ap.lapse_rate *= AI_TUNE("LAPK1", 1.0f); ap.mistake_rate *= AI_TUNE("MISK1", 1.0f); }
    ap.skill_aggr = AGG[k]; ap.boost_k = BST[k]; ap.drift_p = DRF[k]; ap.risk = RSK[k];
    ap.lat_margin = 1.15f - 0.75f * RSK[k]; ap.head_t = 0.85f - 0.5f * RSK[k];
    ap.allow_oncoming = k >= 1; ap.aggr = ap.aggr_now = AGG[k];
    ap.pace_mul = 1.0f; ap.v_cap = 0; ap.wander = 0;
    if (k == 0) ap.no_drift = 1;
    if (env.autop >= 2) ap.allow_oncoming = 1;
    if (env.autop >= 3) { ap.skill_aggr = fmaxf(ap.skill_aggr, 0.30f); ap.boost_k = 0.9f; ap.drift_p = 0.9f; ap.risk = 0.8f; ap.allow_oncoming = 1; }
    if (env.autop >= 4) ap.skill_aggr = 0.6f;
    if (getenv("BR_AUTO_CARELESS")) {      /* dev: a careless driver for the crash-resilience measurement: full pace, sees nothing (no traffic, no rivals), weaves into both walls */
        ap.pace_f = 0.995f; ap.notice_m = -1000.0f; ap.lapse_rate = 0; ap.mistake_rate = 0; ap.skill_aggr = 0; ap.aggr = ap.aggr_now = 0; ap.no_drift = 1;
    }
    ai_driver_reset(&ap, c);
    ap_init = 1;
}

static void normal_drive(BR_Car *c, BR_Controls *o, int allow_drift, int allow_boost)
{
    float dt = br_dt();
    float clk = br_race_clock();
    if (!ap_init || clk < ap_clock - 0.5f || fabsf(c->s_total - ap_stot) > 400.0f || ap.skill_aggr < 0) ap_setup(c);
    ap_clock = clk; ap_stot = c->s_total;
    if (ap_wrecked && !(c->flags & BR_CF_WRECKED)) { ap.recover_t = 2.0f; ap.d_cmd = c->d; ap.d_vel = 0; }
    ap_wrecked = (c->flags & BR_CF_WRECKED) != 0;
    ap.no_boost = !allow_boost; if (!allow_drift) ap.no_drift = 1;
    ap.pace_mul = 1.0f;
    if (getenv("BR_AUTO_CARELESS")) { ap.notice_m = -1000.0f; ap.wander = 7.5f * sinf(clk * 0.45f); }
    ai_drive(c, &ap, o, dt);
    if (ap.intent == AI_I_SHOVE || ap.intent == AI_I_REVENGE) ap_shove_clk = clk;
    {   /* a human who is wedged against a wall reverses out; so does the stand-in.  2 s without moving: back off for 1.4 s steering away from the nearer wall, 6 s: put back */
        static float still_t, back_t, back_dir; static int rev_done;
        if (clk < 3.0f || (c->flags & BR_CF_WRECKED)) { still_t = 0; back_t = 0; rev_done = 0; }
        else if (back_t > 0.0f) {
            back_t -= dt; o->throttle = 0.0f; o->brake = 1.0f; o->steer = back_dir; o->boost = 0.0f;
            if (back_t <= 0.0f) { rev_done = 1; ap.recover_t = 1.0f; ap.d_cmd = c->d; ap.d_vel = 0; }
        } else {
            if (fabsf(c->speed) < 2.0f) still_t += dt; else { still_t = 0; rev_done = 0; }
            if (still_t > 2.0f && !rev_done) { back_t = 1.4f; { BR_RoadXS xs; br_track_xs(c->s, &xs); back_dir = c->d > 0.5f * (xs.el + xs.er) ? 1.0f : -1.0f; } }
            else if (still_t > 6.0f) { still_t = 0; rev_done = 0; br_drive_respawn_ahead(c, 25.0f, 12.0f); }
        }
    }
    {   /* a person who has turned round and is bouncing down the road the wrong way, or who has made no headway for a while, drives back; the stand-in is put back on the road
         * (before crash resilience such a car was wrecked and respawned by the first wall it hit) */
        static float wrong_t, prog_t, prog_ref;
        if (clk < 3.0f || (c->flags & (BR_CF_WRECKED | BR_CF_GHOST))) { wrong_t = 0; prog_t = 0; prog_ref = c->s_total; }
        else {
            BR_TrackPoint tp; br_track_at(c->s, &tp);
            float da = c->heading - tp.yaw; while (da > PG_PI) da -= PG_TAU; while (da < -PG_PI) da += PG_TAU;
            wrong_t = (fabsf(da) > 2.0f && fabsf(c->speed) > 2.0f) ? wrong_t + dt : 0.0f;
            if (c->s_total - prog_ref > 6.0f) { prog_ref = c->s_total; prog_t = 0; } else prog_t += dt;
            if (wrong_t > 2.5f || prog_t > 8.0f) { wrong_t = 0; prog_t = 0; prog_ref = c->s_total; br_drive_respawn_ahead(c, 25.0f, 12.0f); ap.recover_t = 1.0f; ap.d_cmd = c->d; ap.d_vel = 0; }
        }
    }
    if (getenv("BR_AIS_DBG") && ((int)(clk * 60.0f) % 300) == 0 && clk < 40.0f)
        pg_log("AUTODBG t=%.1f s=%.1f d=%.1f v=%.1f vt=%.1f allow=%.0f gap=%.0f danger=%.2f goal=%.1f cmd=%.1f steer=%.2f thr=%.2f brk=%.2f nob=%d lapse=%.1f", clk, c->s, c->d, c->speed, ap.v_target, ap.v_allow > 1e8f ? 999.0f : ap.v_allow, ap.gap_ahead > 1e8f ? 999.0f : ap.gap_ahead, ap.danger, ap.d_goal, ap.d_cmd, o->steer, o->throttle, o->brake, ap.nob, ap.lapse_t);
}

/* ---- handling tests */
enum { AS_INIT, AS_RUN, AS_DONE };
static struct { int st; float t, last_v, last_t, top; int boost_phase, wrapcount; float t100, t200, t80, t160, t250, t_b160, t_b250; } acc;
static struct { int st, which, trial; float best, entry_s; float prog; } cor;
static int fill_done;

static void test_accel(BR_Car *c, BR_Controls *o)
{
    if (acc.st == AS_INIT) {
        br_car_place(c, straight_s0 + 10.0f, br_lane_centre(1), 0.0f, 1);
        memset(&acc, 0, sizeof acc); acc.st = AS_RUN; acc.last_t = 0; acc.last_v = 0;
        pg_log("TEST accel: class %s starting at s=%.0f", br_class_name(br_car_class(c)), straight_s0 + 10.0f);
    }
    if (acc.st == AS_DONE) { o->brake = 1.0f; return; }
    acc.t += PG_DT;
    float kmh = br_car_kmh(c);
    if (!acc.t100 && kmh >= 100.0f) { acc.t100 = acc.t; pg_log("TEST accel: 0-100 km/h in %.2f s", acc.t100); }
    if (!acc.t80 && kmh >= 80.0f) acc.t80 = acc.t;
    if (!acc.t160 && kmh >= 160.0f) { acc.t160 = acc.t; pg_log("TEST accel: 80-160 km/h in %.2f s", acc.t160 - acc.t80); }
    if (!acc.t250 && kmh >= 250.0f) { acc.t250 = acc.t; pg_log("TEST accel: 160-250 km/h in %.2f s (no boost)", acc.t250 - acc.t160); }
    if (!acc.t200 && kmh >= 200.0f) { acc.t200 = acc.t; pg_log("TEST accel: 0-200 km/h in %.2f s", acc.t200); }
    if (acc.boost_phase && !acc.t_b160 && kmh >= 160.0f) acc.t_b160 = acc.t;
    if (acc.boost_phase && !acc.t_b250 && kmh >= 250.0f) { acc.t_b250 = acc.t; pg_log("TEST accel: BOOST 160-250 km/h in %.2f s", acc.t_b250 - acc.t_b160); }
    o->steer = br_line_steer(c, br_lane_centre(1), NULL);
    o->throttle = 1.0f;
    if (acc.boost_phase) { o->boost = 1.0f; c->boost = c->boost_cap; }
    if (br_track_wrap(c->s - straight_s0) > (straight_s1 - straight_s0) - 80.0f) {                                        /* keep the run on the straight, speed preserved */
        float sp = c->speed; br_car_place(c, straight_s0 + 10.0f, br_lane_centre(1), sp, 1); acc.wrapcount++;
    }
    if (acc.t - acc.last_t >= 3.0f) {                                        /* settled? */
        if (fabsf(c->speed - acc.last_v) < 0.06f || acc.t > 160.0f) {
            if (!acc.boost_phase) {
                pg_log("TEST accel: top speed without boost %.1f km/h (reached in %.1f s)", kmh, acc.t);
                acc.boost_phase = 1; acc.top = kmh;
                /* the boost run starts from 160 km/h, like the reference measurement */
                c->speed = 160.0f / BR_KMH; acc.t_b160 = acc.t;
            } else {
                pg_log("TEST accel: top speed with boost %.1f km/h (x%.2f)", kmh, kmh / acc.top);
                acc.st = AS_DONE;
            }
        }
        acc.last_t = acc.t; acc.last_v = c->speed;
    }
}

static void test_corner(BR_Car *c, BR_Controls *o)
{
    const char *name[2] = { "hairpin", "sweeper" };
    float a[2] = { hair_a, sweep_a }, b[2] = { hair_b, sweep_b };
    int have[2] = { have_hair, have_sweep };
    while (cor.st != 2 && cor.which < 2 && !have[cor.which]) cor.which++;
    if (cor.which >= 2) { if (cor.st != 2) { cor.st = 2; pg_log("TEST corner: done"); } o->brake = 1.0f; return; }
    int w = cor.which;
    float V = (w == 0 ? 70.0f : 140.0f) + 4.0f * (float)cor.trial;
    if (cor.st == 0) {
        float len = b[w] - a[w];
        cor.entry_s = br_track_wrap(a[w] - 70.0f);
        br_car_place(c, cor.entry_s, 3.0f, V / BR_KMH, 1);
        cor.prog = 0; cor.st = 1; (void)len;
    }
    float ds = br_track_delta(cor.entry_s, c->s);
    cor.prog = ds;
    int fail = (c->flags & BR_CF_SCRAPING) || fabsf(c->d) > BR_ROAD_HALF + 0.3f;
    if (fail) {
        pg_log("TEST corner %s: %.0f km/h FAILS (wall/verge at +%.0f m); best clean pass %.0f km/h = %.1f m/s",
               name[w], V, ds, cor.best, cor.best / BR_KMH);
        cor.which++; cor.trial = 0; cor.best = 0; cor.st = 0;
        return;
    }
    if (ds > (b[w] - a[w]) + 110.0f) {
        cor.best = V; cor.trial++; cor.st = 0;
        pg_log("TEST corner %s: %.0f km/h clean", name[w], V);
        if (V > 330.0f) { pg_log("TEST corner %s: no limit below 330 km/h", name[w]); cor.which++; cor.trial = 0; cor.best = 0; }
        return;
    }
    float st = br_line_steer(c, want_d(c->s, 0), NULL);
    o->steer = st;
    float err = c->speed - V / BR_KMH;
    o->throttle = err < 0 ? 1.0f : 0.0f;
}

/* ---------------------------------------------------------------- hooks */
/* dev: the stand-in's driver state for the stats harness (what it sees and plans) */
void br_auto_debug_line(char *buf, int n)
{
    const BR_Car *c = &br_cars()[BR_PLAYER];
    int o = snprintf(buf, (size_t)n, "v=%.0f vt=%.0f allow=%.0f gap=%.0f danger=%.2f d=%.1f goal=%.1f cmd=%.1f wrong=%d lapse=%.1f int=%d bst=%d |", c->speed, ap.v_target, ap.v_allow > 1e8f ? 999.0f : ap.v_allow,
                     ap.gap_ahead > 1e8f ? 999.0f : ap.gap_ahead, ap.danger, c->d, ap.d_goal, ap.d_cmd, ap.wrong, ap.lapse_t, ap.intent, (c->flags & BR_CF_BOOSTING) != 0);
    for (int k = 0; k < ap.nob && o < n - 48; k++) {
        const AiObj *b = &ap.ob[k];
        if (b->s < -15.0f || b->s > 120.0f) continue;
        o += snprintf(buf + o, (size_t)(n - o), " [%c%d s%.0f d%.1f v%.0f%s]", b->kind == AI_K_TRAFFIC ? 'T' : b->kind == AI_K_RACER ? 'R' : b->kind == AI_K_PLAYER ? 'P' : 'W', b->idx, b->s, b->d, b->vs, b->t_lc > 0 ? "lc" : "");
    }
}

void br_auto_controls(BR_Car *c, BR_Controls *out)
{
    memset(out, 0, sizeof *out);
    load_env();
    if (np < 8 || !c) return;
    if (env.test == T_ACCEL) { test_accel(c, out); return; }
    if (env.test == T_CORNER) { test_corner(c, out); return; }
    normal_drive(c, out, 1, env.test != T_FILL);
}

/* ---------------------------------------------------------------- telemetry */
static struct { int ticks, hits, off, drifts, drift_ticks, airs, boost_ticks; float top, dist0; uint32_t pf; int lap; float lap_t, drift_entry; } tm;
static float total_t, drift_speed_sum, drift_loss_sum; static int drift_n;

/* the race report: counts of what happened, gathered from the event queue at the end of every traffic update */
static struct {
    int hit_pr, hit_rr, hit_traffic, wreck[2][4][3];          /* [victim is the player][reason][culprit: none, player, rival] */
    int takedown[BR_MAX_RACERS], near_miss, overtakes, awards[BR_RISK_COUNT], horns, flashes, rival_self;
    int place_samples, lead_in2, lead_in4, lead_over4, trail_samples, trail_over10, trail_over6;
    float lead_max_behind, trail_max_ahead, lead_sum_behind;
    int pass_samples;
    float sample_t;
    int places_changed, last_place;
    float boost_s[BR_MAX_RACERS];
} rep;

void br_auto_account_events(void)
{
    if (!env.autop && env.log < 1) return;
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        switch (e->kind) {
        case EV_HIT_CAR: {
            const BR_Car *A = &br_cars()[e->a], *B = &br_cars()[e->b];
            if (A->role == BR_ROLE_TRAFFIC || B->role == BR_ROLE_TRAFFIC) rep.hit_traffic++;
            else if (A->role == BR_ROLE_PLAYER || B->role == BR_ROLE_PLAYER) rep.hit_pr++;
            else rep.hit_rr++;
            break; }
        case EV_WRECK: {
            int reason = (int)e->value & 3;
            int cul = e->b < 0 ? 0 : e->b == BR_PLAYER ? 1 : 2;
            rep.wreck[e->a == BR_PLAYER][reason][cul]++;
            if (e->a != BR_PLAYER && e->b < 0) rep.rival_self++;
            break; }
        case EV_TAKEDOWN: if (e->a >= 0 && e->a < BR_MAX_RACERS) rep.takedown[e->a]++; break;
        case EV_NEAR_MISS: rep.near_miss++; break;
        case EV_OVERTAKE: rep.overtakes++; break;
        case EV_RISK_AWARD: rep.awards[BR_RISK_B_TYPE(e->b)]++; break;
        case EV_HORN: rep.horns++; break;
        case EV_FLASH: rep.flashes++; break;
        default: break;
        }
    }
}

static void sample_pack(void)
{
    BR_Car *cs = br_cars();
    BR_Car *p = br_player();
    int pl = br_race_place(BR_PLAYER);
    if (br_race_count() < 2 || (p->flags & BR_CF_WRECKED)) return;
    if (pl == 1) {                                    /* leading: how far behind is the nearest rival? */
        float nearest = 1e9f;
        for (int i = 1; i < BR_MAX_RACERS; i++) if (cs[i].role == BR_ROLE_RIVAL && !br_race_eliminated(i)) nearest = fminf(nearest, -br_ai_gap_to_player(i));
        if (nearest < 1e8f) {
            rep.place_samples++; rep.lead_sum_behind += nearest;
            if (nearest <= 2.0f) rep.lead_in2++;
            if (nearest <= 4.0f) rep.lead_in4++;
            if (nearest > 4.0f) rep.lead_over4++;
            if (nearest > rep.lead_max_behind) rep.lead_max_behind = nearest;
        }
    } else {                                          /* trailing: how far ahead is the leader? */
        float far_ = 0;
        for (int i = 1; i < BR_MAX_RACERS; i++) if (cs[i].role == BR_ROLE_RIVAL && !br_race_eliminated(i)) far_ = fmaxf(far_, br_ai_gap_to_player(i));
        rep.trail_samples++;
        if (far_ > 6.0f) rep.trail_over6++;
        if (far_ > 10.0f) rep.trail_over10++;
        if (far_ > rep.trail_max_ahead) rep.trail_max_ahead = far_;
    }
}

static void telemetry(void)
{
    const BR_Game *g = br_game();
    BR_Car *c = br_player();
    float kmh = br_car_kmh(c);
    total_t += br_dt(); tm.ticks++; tm.lap_t += br_dt();
    if (kmh > tm.top) tm.top = kmh;
    if (tm.lap == 0) tm.lap = c->lap;
    uint32_t f = c->flags, r = f & ~tm.pf;
    if (r & BR_CF_SCRAPING) tm.hits++;
    if (f & BR_CF_ON_VERGE) tm.off++;
    if (r & BR_CF_AIRBORNE) tm.airs++;
    if (f & BR_CF_BOOSTING) tm.boost_ticks++;
    if (f & BR_CF_DRIFTING) tm.drift_ticks++;
    if (r & BR_CF_DRIFTING) { tm.drifts++; tm.drift_entry = kmh; }
    if ((tm.pf & BR_CF_DRIFTING) && !(f & BR_CF_DRIFTING)) {
        drift_n++; drift_speed_sum += tm.drift_entry; drift_loss_sum += tm.drift_entry - kmh;
        if (env.log >= 1) pg_log("drift at s=%.0f: entry %.0f km/h, exit %.0f km/h (loss %.0f), lasted %.1f s", c->s, tm.drift_entry, kmh, tm.drift_entry - kmh, c->drift_time);
    }
    tm.pf = f;
    if (!fill_done && c->boost >= c->boost_cap - 0.002f && env.test == T_FILL) {
        fill_done = 1;
        pg_log("TEST fill: bar full after %.1f s of driving (%.1f s drifting)", total_t, (float)tm.drift_ticks * PG_DT);
    }
    rep.sample_t += br_dt();
    if (rep.sample_t >= 1.0f) { rep.sample_t -= 1.0f; sample_pack(); }
    int pl = br_race_place(BR_PLAYER);
    if (pl != rep.last_place) { if (rep.last_place) rep.places_changed++; rep.last_place = pl; }
    if (env.log >= 2 && (tm.ticks % 60) == 0)
        pg_log("t=%.0f s=%.0f d=%.1f v=%.0f%s%s%s%s boost=%.2f/%.0f place=%d", total_t, c->s, c->d, kmh, f & BR_CF_DRIFTING ? " DRIFT" : "", f & BR_CF_BOOSTING ? " BOOST" : "",
               f & BR_CF_AIRBORNE ? " AIR" : "", f & BR_CF_SCRAPING ? " WALL" : "", c->boost, c->boost_cap, pl);
    if (env.log >= 3 && (tm.ticks % 600) == 0) {
        char line[256]; int n = 0;
        for (int p = 1; p <= br_race_count(); p++) {
            int i = br_race_car_at(p); BR_Car *x = &br_cars()[i];
            n += snprintf(line + n, sizeof line - (size_t)n, " %d:%s%d(L%d %.0fkm/h %+.1fs b%.1f/%.0f)", p, i == BR_PLAYER ? "P" : "R", i, x->lap, br_car_kmh(x), i == BR_PLAYER ? 0.0f : br_ai_gap_to_player(i), x->boost, x->boost_cap);
            if (n > 220) break;
        }
        pg_log("RACE t=%.0f live traffic %d:%s", total_t, br_traffic_live(), line);
    }
    if (c->lap != tm.lap && env.test == T_NONE) {
        float L = br_track_length();
        pg_log("AUTO lap %d: %.2f s, avg %.1f km/h, top %.0f km/h, wall contacts %d, verge ticks %d, drifts %d (%.1f s), jumps %d, boost %.1f s",
               tm.lap, tm.lap_t, L / tm.lap_t * BR_KMH, tm.top, tm.hits, tm.off, tm.drifts, (float)tm.drift_ticks * PG_DT, tm.airs, (float)tm.boost_ticks * PG_DT);
        memset(&tm, 0, sizeof tm); tm.lap = c->lap;
        if (drift_n && c->lap > g->laps_total) pg_log("AUTO drifts: %d, mean entry %.0f km/h, mean loss %.1f km/h", drift_n, drift_speed_sum / (float)drift_n, drift_loss_sum / (float)drift_n);
    }
}

void br_auto_update(void)
{
    if (!env.autop || np < 8) return;
    const BR_Game *g = br_game();
    if (g->mode != BR_MODE_DRIVE) return;
    telemetry();
    /* BR_SIMX: the world is stepped n-1 more times before the normal tick of this frame (no rendering, no camera) */
    for (int k = 1; k < env.simx; k++) {
        br_events_clear();
        br_sim_tick();
        telemetry();
    }
    if (env.simx > 1) br_events_clear();
}

void br_auto_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

void br_auto_shutdown(void)
{
    if (env.log < 1 || !env.autop) return;
    BR_Car *cs = br_cars();
    pg_log("REPORT: %.0f s simulated, %d rivals, traffic density %.1f (measured %.1f passes/10 s, %d live now), laps %d", total_t, env.rivals, br_traffic_density(),
           br_traffic_measured(), br_traffic_live(), br_race_lap_count());
    pg_log("REPORT: contacts player-rival %d, rival-rival %d, with traffic %d; overtakes (player involved) %d; place changes of the player %d; horns %d flashes %d",
           rep.hit_pr, rep.hit_rr, rep.hit_traffic, rep.overtakes, rep.places_changed, rep.horns, rep.flashes);
    static const char *rn[4] = { "wall", "traffic", "shunt", "offroad" };
    for (int pv = 0; pv < 2; pv++)
        for (int r = 0; r < 4; r++) {
            int *w = rep.wreck[pv][r];
            if (w[0] + w[1] + w[2]) pg_log("REPORT: wrecks of %s by %-7s: self %d, by the player %d, by a rival %d", pv ? "the player" : "rivals   ", rn[r], w[0], w[1], w[2]);
        }
    pg_log("REPORT: player near misses %d, awards drift %d oncoming %d near %d air %d tail %d ram %d rub %d overtake %d", rep.near_miss, rep.awards[0], rep.awards[1], rep.awards[2], rep.awards[3], rep.awards[4], rep.awards[5], rep.awards[6], rep.awards[7]);
    if (rep.place_samples) pg_log("REPORT: player leading for %d s: nearest rival behind by %.1f s on average, max %.1f s; within 2 s %d%%, within 4 s %d%%, over 4 s %d%%",
                                  rep.place_samples, rep.lead_sum_behind / (float)rep.place_samples, rep.lead_max_behind, 100 * rep.lead_in2 / rep.place_samples, 100 * rep.lead_in4 / rep.place_samples, 100 * rep.lead_over4 / rep.place_samples);
    if (rep.trail_samples) pg_log("REPORT: player trailing for %d s: leader ahead by at most %.1f s; over 6 s for %d%%, over 10 s for %d%% of the time", rep.trail_samples, rep.trail_max_ahead, 100 * rep.trail_over6 / rep.trail_samples, 100 * rep.trail_over10 / rep.trail_samples);
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        const BR_Car *c = &cs[i];
        if (c->role != BR_ROLE_PLAYER && c->role != BR_ROLE_RIVAL) continue;
        const BR_Stats *st = br_stats(i);
        pg_log("REPORT: car %d (%s) place %d lap %d, finish %s%d, best lap %.1f s, wrecks made %d (%d wall %d traffic %d shunt; %d pressure %d revenge %d steered), crashes %d, points %d (wreck %d aggr %d crash %d skill %d), boost burned %.0f s, "
               "longest drift %.0f m, longest oncoming %.0f m, near misses %d, rams %d, rubs %d, airs %d, bar x%.0f",
               i, i == BR_PLAYER ? "player" : "rival", br_race_place(i), c->lap, br_race_finished(i) ? "#" : "-", br_race_finished(i), st->best_lap, st->wrecks, st->wrecks_by[0], st->wrecks_by[1], st->wrecks_by[2],
               st->wrecks_pressure, st->wrecks_revenge, st->wrecks_steered, st->crashes, br_stats_points(i), st->pts_wreck, st->pts_aggressive, st->pts_crash, st->pts_skill, st->boost_burned,
               st->longest_drift, st->longest_oncoming, st->near_misses, st->rams, st->rubs, st->airs, c->boost_cap);
    }
    if (drift_n) pg_log("REPORT: player drifts %d, mean entry %.0f km/h, mean loss %.1f km/h", drift_n, drift_speed_sum / (float)drift_n, drift_loss_sum / (float)drift_n);
    (void)rn;
}

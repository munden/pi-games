/* auto.c - developer tools: the autopilot (BR_AUTO), the handling tests (BR_TEST), telemetry (BR_LOG) and the screenshot
 * switches (BR_START, BR_SPEED, BR_CAMANG/BR_CAMDIST/BR_CAMH).  None of this runs for a player: every switch is an
 * environment variable read lazily, and without them the module does nothing.
 *
 *   BR_AUTO=1   autopilot drives the player through the normal controls struct (racing line, brake-tap drifts, boost on straights)
 *   BR_AUTO=2   same, but also takes the long straight in the oncoming half (to see the ONCOMING reward)
 *   BR_TEST=accel|corner|fill   handling measurements, logged with pg_log (see README)
 *   BR_START=s  start distance in metres        BR_SPEED=kmh  start speed
 *   BR_BOOST=f  start with the bar f full (0..1)
 *   BR_LOG=1|2  lap summaries / per-second telemetry
 *   BR_CAMANG=deg BR_CAMDIST=m BR_CAMH=m   orbit camera around the player car (screenshots of the car)
 */
#include "br.h"

#include <stdlib.h>
#include <string.h>

#define STEP     4.0f
#define MAXP     1600
enum { T_NONE, T_ACCEL, T_CORNER, T_FILL };

static struct {
    int loaded, autop, test, log, cam;
    float start_s, start_kmh, ang, dist, h;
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
}
int   br_dev_auto(void)        { load_env(); return env.autop; }
float br_dev_start_s(void)     { load_env(); return env.start_s; }
float br_dev_start_speed(void) { load_env(); return env.start_kmh; }
int   br_dev_log(void)         { load_env(); return env.log; }
int   br_dev_camera(float *angle_deg, float *dist, float *height)
{
    load_env();
    if (!env.cam) return 0;
    *angle_deg = env.ang; *dist = env.dist; *height = env.h;
    return 1;
}

/* ---------------------------------------------------------------- helpers */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

/* ---------------------------------------------------------------- the speed profile */
static float vlim[MAXP], kabs[MAXP];
static int   np;
static float straight_s0, straight_s1, sweep_a, sweep_b, hair_a, hair_b;
static int   have_hair, have_sweep;

static float prof(float s)
{
    float x = br_track_wrap(s) / STEP;
    int i = (int)x; float f = x - (float)i;
    int j = (i + 1) % np; i %= np;
    return vlim[i] + (vlim[j] - vlim[i]) * f;
}

int br_auto_init(void)
{
    load_env();
    if (getenv("BR_BOOST")) { BR_Car *p = br_player(); p->boost = p->boost_cap * (float)atof(getenv("BR_BOOST")); }   /* dev: start with a charged bar */
    float L = br_track_length();
    np = (int)(L / STEP);
    if (np > MAXP) np = MAXP;
    if (np < 8) return 0;
    for (int i = 0; i < np; i++) { BR_TrackPoint tp; br_track_at((float)i * STEP, &tp); kabs[i] = fabsf(tp.curv); }
    static float km[MAXP];
    for (int i = 0; i < np; i++) { float m = 0; for (int k = -3; k <= 3; k++) m = fmaxf(m, kabs[(i + k + np) % np]); km[i] = m; }
    const float A_LAT = 19.0f, DEC = 15.0f, VMAX = 112.0f;
    for (int i = 0; i < np; i++) vlim[i] = km[i] > 1e-5f ? clampf(sqrtf(A_LAT / km[i]), 12.0f, VMAX) : VMAX;
    for (int pass = 0; pass < 3; pass++)
        for (int i = np - 1; i >= -np; i--) {
            int a = (i + 2 * np) % np, b = (i + 1 + 2 * np) % np;
            float lim = sqrtf(vlim[b] * vlim[b] + 2.0f * DEC * STEP);
            if (vlim[a] > lim) vlim[a] = lim;
        }
    /* longest straight (|curvature| tiny) */
    int best = 0, bi = 0;
    for (int i = 0; i < np; i++) {
        int n = 0;
        while (n < np && km[(i + n) % np] < 0.0006f) n++;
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
    return 0;
}

/* ---------------------------------------------------------------- driving */
static float want_d(float s, int oncoming_ok)
{
    float rel = br_track_wrap(s - straight_s0);
    if (oncoming_ok && env.autop == 2 && rel > 160.0f && rel < (straight_s1 - straight_s0) - 320.0f) return -3.6f;
    float k = 0;
    for (int i = 0; i < 5; i++) { BR_TrackPoint tp; br_track_at(s + 10.0f * (float)i, &tp); k += tp.curv; }
    k /= 5.0f;
    return 3.0f + 2.9f * clampf(k / 0.008f, -1.0f, 1.0f);
}

static float steer_for(const BR_Car *c, float d_t, float *wcap_out)
{
    float v = c->speed;
    float la = clampf(10.0f + 0.5f * fabsf(v), 14.0f, 60.0f);
    PG_V3 P = br_track_world(c->s + la, d_t);
    float dx = P.x - c->pos.x, dz = P.z - c->pos.z;
    float dist = sqrtf(dx * dx + dz * dz) + 0.01f;
    float err = wrap_pi(atan2f(dx, -dz) - c->heading);
    float omega = 2.0f * sinf(err) / dist * fmaxf(v, 1.0f);
    const BR_Handling *hd = c->hd;
    float au = fabsf(v);
    if (c->flags & BR_CF_DRIFTING) {
        float dir = (float)c->drift_dir;
        float wcap = fminf(hd->steer_low, hd->grip * hd->drift_grip / fmaxf(au, 6.0f));
        if (wcap_out) *wcap_out = wcap;
        float rel = (omega / dir / wcap - 0.55f) / 0.50f;
        return clampf(dir * rel, -1.0f, 1.0f);
    }
    float wcap = fminf(hd->steer_low, hd->grip / fmaxf(au, 8.0f)) * clampf(au / 6.0f, 0, 1);
    if (wcap_out) *wcap_out = wcap;
    return wcap > 0.02f ? clampf(omega / wcap, -1.0f, 1.0f) : 0.0f;
}

static void speed_control(const BR_Car *c, BR_Controls *o, float vt)
{
    float err = c->speed - vt;
    if (err > 0.6f) { o->brake = clampf(err / 5.0f, 0.0f, 1.0f); o->throttle = 0; }
    else o->throttle = 1.0f;
    if ((c->flags & BR_CF_DRIFTING) && o->throttle < 0.5f) o->throttle = 0.5f;   /* lifting would end the drift */
}

static float steer_est, tap_t, drift_cool, wasd_d;
static int tap_ticks;

static void normal_drive(BR_Car *c, BR_Controls *o, int allow_drift, int allow_boost)
{
    float s = c->s, v = c->speed;
    float st = steer_for(c, want_d(s + 0.0f, 1), NULL);
    o->steer = st;
    speed_control(c, o, prof(s + 4.0f + 0.12f * fabsf(v)));
    steer_est += (st - steer_est) * 0.12f;
    if (drift_cool > 0) drift_cool -= PG_DT;
    /* a deliberate brake tap starts a drift in a sustained bend */
    if (allow_drift && !(c->flags & (BR_CF_DRIFTING | BR_CF_AIRBORNE)) && v > 28.0f && drift_cool <= 0 && fabsf(steer_est) > 0.32f) {
        float kk = 0;
        for (int i = 0; i < 4; i++) { BR_TrackPoint tp; br_track_at(s + 15.0f * (float)i, &tp); kk += tp.curv; }
        if (fabsf(kk) / 4.0f > 0.0045f && kk * steer_est > 0) tap_ticks = 6;
    }
    if (tap_ticks > 0) { tap_ticks--; o->brake = 1.0f; o->throttle = 1.0f; drift_cool = 4.0f; }
    /* boost on the straights: hold until a bend is near */
    if (allow_boost) {
        float kmax = 0;
        for (int i = 0; i < 8; i++) { BR_TrackPoint tp; br_track_at(s + 25.0f * (float)i, &tp); kmax = fmaxf(kmax, fabsf(tp.curv)); }
        int straight = kmax < 0.0015f;
        if (!(c->flags & BR_CF_AIRBORNE) && straight && (c->flags & BR_CF_BOOSTING ? c->boost > 0.01f : br_boost_frac(c) > 0.45f)) o->boost = 1.0f;
    }
    if (c->speed < 3.0f && fabsf(o->steer) < 0.2f) o->throttle = 1.0f;
    (void)tap_t; (void)wasd_d;
}

/* ---- handling tests */
enum { AS_INIT, AS_RUN, AS_DONE };
static struct { int st; float t, v100, v200, last_v, last_t, top; int boost_phase, wrapcount; float t100, t200, t80, t160, t250; } acc;
static struct { int st, which, trial; float best, entry_s; int ntr; float prog; } cor;
static int fill_done;

static void test_accel(BR_Car *c, BR_Controls *o)
{
    if (acc.st == AS_INIT) {
        br_car_place(c, straight_s0 + 10.0f, br_lane_centre(1), 0.0f, 1);
        memset(&acc, 0, sizeof acc); acc.st = AS_RUN; acc.last_t = 0; acc.last_v = 0;
        pg_log("TEST accel: starting at s=%.0f", straight_s0 + 10.0f);
    }
    if (acc.st == AS_DONE) { o->brake = 1.0f; return; }
    acc.t += PG_DT;
    float kmh = br_car_kmh(c);
    if (!acc.t100 && kmh >= 100.0f) { acc.t100 = acc.t; pg_log("TEST accel: 0-100 km/h in %.2f s", acc.t100); }
    if (!acc.t80 && kmh >= 80.0f) acc.t80 = acc.t;
    if (!acc.t160 && kmh >= 160.0f) { acc.t160 = acc.t; pg_log("TEST accel: 80-160 km/h in %.2f s", acc.t160 - acc.t80); }
    if (!acc.t250 && kmh >= 250.0f) { acc.t250 = acc.t; pg_log("TEST accel: 160-250 km/h in %.2f s", acc.t250 - acc.t160); }
    if (!acc.t200 && kmh >= 200.0f) { acc.t200 = acc.t; pg_log("TEST accel: 0-200 km/h in %.2f s", acc.t200); }
    o->steer = steer_for(c, br_lane_centre(1), NULL);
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
            } else {
                pg_log("TEST accel: top speed with boost %.1f km/h (+%.0f%%)", kmh, (kmh / acc.top - 1.0f) * 100.0f);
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
        pg_log("TEST corner %s: %.0f km/h FAILS (wall/verge at +%.0f m); best clean pass %.0f km/h = %.1f m/s, lateral %.2f g at R=%.0f m",
               name[w], V, ds, cor.best, cor.best / BR_KMH, 0.0f, 0.0f);
        cor.which++; cor.trial = 0; cor.best = 0; cor.st = 0;
        return;
    }
    if (ds > (b[w] - a[w]) + 110.0f) {
        cor.best = V; cor.trial++; cor.st = 0;
        pg_log("TEST corner %s: %.0f km/h clean", name[w], V);
        if (V > 330.0f) { pg_log("TEST corner %s: no limit below 330 km/h", name[w]); cor.which++; cor.trial = 0; cor.best = 0; }
        return;
    }
    float st = steer_for(c, want_d(c->s, 0), NULL);
    o->steer = st;
    float err = c->speed - V / BR_KMH;
    o->throttle = err < 0 ? 1.0f : 0.0f;
}

/* ---------------------------------------------------------------- hooks */
void br_auto_controls(BR_Car *c, BR_Controls *out)
{
    memset(out, 0, sizeof *out);
    load_env();
    if (np < 8 || !c) return;
    if (env.test == T_ACCEL) { test_accel(c, out); return; }
    if (env.test == T_CORNER) { test_corner(c, out); return; }
    normal_drive(c, out, 1, env.test != T_FILL);
}

/* telemetry */
static struct { int ticks, hits, off, drifts, drift_ticks, airs, boost_ticks; float top, dist0; uint32_t pf; int lap; float lap_t, drift_entry; } tm;
static float total_t, drift_speed_sum, drift_loss_sum; static int drift_n;

int br_auto_update_dummy;
void br_auto_update(void)
{
    if (!env.autop || np < 8) return;
    const BR_Game *g = br_game();
    if (g->mode != BR_MODE_DRIVE) return;
    BR_Car *c = br_player();
    float kmh = br_car_kmh(c);
    total_t += PG_DT; tm.ticks++; tm.lap_t += PG_DT;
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
        pg_log("TEST fill: bar full after %.1f s of driving (%.1f s drifting, drift reward %.3f bars/s)", total_t, (float)tm.drift_ticks * PG_DT, 0.060f);
    }
    if (env.log >= 2 && (tm.ticks % 60) == 0)
        pg_log("t=%.0f s=%.0f d=%.1f v=%.0f%s%s%s%s boost=%.2f", total_t, c->s, c->d, kmh, f & BR_CF_DRIFTING ? " DRIFT" : "", f & BR_CF_BOOSTING ? " BOOST" : "",
               f & BR_CF_AIRBORNE ? " AIR" : "", f & BR_CF_SCRAPING ? " WALL" : "", c->boost);
    if (c->lap != tm.lap && env.test == T_NONE) {
        float L = br_track_length();
        pg_log("AUTO lap %d: %.2f s, avg %.1f km/h, top %.0f km/h, wall contacts %d, verge ticks %d, drifts %d (%.1f s), jumps %d, boost %.1f s",
               tm.lap, tm.lap_t, L / tm.lap_t * BR_KMH, tm.top, tm.hits, tm.off, tm.drifts, (float)tm.drift_ticks * PG_DT, tm.airs, (float)tm.boost_ticks * PG_DT);
        memset(&tm, 0, sizeof tm); tm.lap = c->lap;
        if (drift_n && c->lap > g->laps_total) pg_log("AUTO drifts: %d, mean entry %.0f km/h, mean loss %.1f km/h", drift_n, drift_speed_sum / (float)drift_n, drift_loss_sum / (float)drift_n);
    }
}
void br_auto_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_auto_shutdown(void) {}

/* drive_line.c - what a computer driver needs from the track: the speed the curvature allows (per car class, with braking propagated
 * backwards), the racing line (where in the carriageway to be), pure-pursuit steering and a speed controller.  Shared by the rivals
 * (ai.c, ai_brain.c) and the dev autopilot (auto.c); the tables are built from the loaded track and rebuilt whenever another track is
 * loaded (br_line_sync(), called by every driver each tick: the check is two compares).  No per-frame allocation.
 *
 * The racing line is stored as a number in -1..+1 across whatever carriageway the driver may use at that s, so it is correct for any lane
 * count: br_line_d_in(s, lo, hi) turns it into a lateral offset inside [lo, hi].  +1 is the inside of a right bend. */
#include "ai_priv.h"

#include <stdlib.h>
#include <string.h>

#define STEP        4.0f          /* m between samples */
#define A_LAT_FRAC  0.80f         /* fraction of the grip a driver plans to use in a bend (no drifting) */
#define DEC_FRAC    0.62f         /* fraction of the brake a driver plans to use */
#define MAXTAB      12            /* strands with their own tables: the spine and the first branches (others borrow the spine's) */

/* one table set per strand: a branch has its own bends, so its cars must not read the spine's profile.  Index i = metres local / STEP. */
typedef struct { int np; float len; int closed; float *vl[BR_CLASS_COUNT], *kc, *kabs, *dl; } Tab;
static Tab tabs[MAXTAB];
static int ntab;
static int    tab_track = -1;         /* the track the tables were built for */
static int    tab_route = -1, tab_rev = -1;
static float  tab_len, tab_sig;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

static inline int tidx(const Tab *t, int i) { return t->closed ? ((i % t->np) + t->np) % t->np : (i < 0 ? 0 : i >= t->np ? t->np - 1 : i); }

/* the table and the local metres for an extended s.  Past the end of a branch the spine's table continues (where the branch merges). */
static const Tab *where(float s, float *local)
{
    int k = br_track_strand(s);
    const Tab *t;
    float loc;
    if (k < 0 || k >= ntab || !tabs[k].np) { t = &tabs[0]; loc = br_track_progress(s); }      /* a cross street (or an unknown strand): the spine's table at the same progress */
    else {
        t = &tabs[k]; loc = s - br_track_strand_base(k);
        if (k != 0 && loc >= t->len - 1.0f) {                 /* beyond the end of a branch: carry on on the spine at the merge */
            loc = br_track_progress(br_track_strand_base(k) + t->len - 1.0f) + (loc - t->len + 1.0f);
            t = &tabs[0];
        }
    }
    if (t->closed) { loc = fmodf(loc, t->len); if (loc < 0) loc += t->len; }
    else loc = clampf(loc, 0.0f, t->len);
    *local = loc;
    return t;
}

static float samp(int which, int cls, float s)
{
    float loc; const Tab *t = where(s, &loc);
    if (t->np < 8) return which == 3 ? 80.0f : 0.0f;
    const float *a = which == 0 ? t->kc : which == 1 ? t->kabs : which == 2 ? t->dl : t->vl[cls < 0 || cls >= BR_CLASS_COUNT ? 0 : cls];
    float x = loc / STEP;
    int i = (int)x; float f = x - (float)i;
    int j = tidx(t, i + 1); i = tidx(t, i);
    return a[i] + (a[j] - a[i]) * f;
}

static void tab_free(Tab *t)
{
    for (int k = 0; k < BR_CLASS_COUNT; k++) { free(t->vl[k]); t->vl[k] = NULL; }
    free(t->kc); free(t->kabs); free(t->dl); t->kc = t->kabs = t->dl = NULL; t->np = 0;
}

void br_line_shutdown(void)
{
    for (int k = 0; k < MAXTAB; k++) tab_free(&tabs[k]);
    ntab = 0; tab_track = -1;
}

static float track_signature(void)
{
    float sg = 0, L = br_track_length();
    for (int i = 0; i < 16; i++) { BR_TrackPoint tp; br_track_at(L * (float)i / 16.0f + 3.0f, &tp); sg += tp.curv * 1000.0f * (float)(i + 1); }
    return sg;
}

static void tab_build(int strand)
{
    Tab *t = &tabs[strand];
    float len = br_track_strand_len(strand), base = br_track_strand_base(strand);
    t->len = len; t->closed = strand == 0 && !br_track_is_open();
    int np = (int)(len / STEP);
    if (np < 8) { t->np = 0; return; }
    t->kc = malloc(sizeof(float) * (size_t)np); t->kabs = malloc(sizeof(float) * (size_t)np); t->dl = malloc(sizeof(float) * (size_t)np);
    for (int k = 0; k < BR_CLASS_COUNT; k++) t->vl[k] = malloc(sizeof(float) * (size_t)np);
    if (!t->kc || !t->kabs || !t->dl || !t->vl[0] || !t->vl[1] || !t->vl[2]) pg_fatal("boost-rivals: out of memory (drive line)");
    t->np = np;
    float *kv = malloc(sizeof(float) * (size_t)np), *bk = malloc(sizeof(float) * (size_t)np), *sl = malloc(sizeof(float) * (size_t)np);
    uint8_t *jmp = malloc((size_t)np);
    if (!kv || !bk || !sl || !jmp) pg_fatal("boost-rivals: out of memory (drive line)");
    for (int i = 0; i < np; i++) {
        BR_TrackPoint tp; br_track_at(base + (float)i * STEP, &tp);
        t->kc[i] = tp.curv; sl[i] = tp.slope; bk[i] = tp.bank; jmp[i] = (tp.flags & BR_TF_JUMP) != 0;
    }
    for (int i = 0; i < np; i++) {                               /* vertical curvature (crests: positive) */
        float d = (sl[tidx(t, i + 1)] - sl[tidx(t, i - 1)]) / (2.0f * STEP);
        kv[i] = -d;
    }
    for (int i = 0; i < np; i++) { float m = 0; for (int k = -3; k <= 3; k++) m = fmaxf(m, fabsf(t->kc[tidx(t, i + k)])); t->kabs[i] = m; }
    for (int cl = 0; cl < BR_CLASS_COUNT; cl++) {
        const BR_Handling *hd = br_handling(cl);
        const float a_lat = hd->grip * A_LAT_FRAC, dec = hd->brake * DEC_FRAC, vmax = hd->top_speed * hd->boost_speed;
        float *v = t->vl[cl];
        for (int i = 0; i < np; i++) {
            float a = a_lat;
            float kk = t->kc[i] * bk[i];                          /* banking into the bend adds grip, banking against it takes it away */
            if (kk > 0) a += 0.5f * BR_G * clampf(bk[i] * (t->kc[i] > 0 ? 1.0f : -1.0f), 0.0f, 0.35f);
            else if (kk < 0) a -= 0.5f * BR_G * clampf(-bk[i] * (t->kc[i] > 0 ? 1.0f : -1.0f), 0.0f, 0.35f);
            float vc = t->kabs[i] > 1e-5f ? clampf(sqrtf(a / t->kabs[i]), 12.0f, vmax) : vmax;
            if (kv[i] > 1e-4f && !jmp[i]) { float vcr = sqrtf(0.55f * BR_G / kv[i]); if (vcr < vc) vc = fmaxf(vcr, 18.0f); }   /* a crest the car would be launched from */
            v[i] = vc;
        }
        int passes = t->closed ? 3 : 1;
        for (int pass = 0; pass < passes; pass++)
            for (int i = t->closed ? np - 1 : np - 2; i >= (t->closed ? -np : 0); i--) {
                int a = tidx(t, t->closed ? i + 2 * np : i), b = tidx(t, t->closed ? i + 1 + 2 * np : i + 1);
                float lim = sqrtf(v[b] * v[b] + 2.0f * dec * STEP);
                if (v[a] > lim) v[a] = lim;
            }
    }
    /* racing line: the inside of the coming bend (mean curvature over the next 48 m) and, before a bend that is still far, a move to
     * the outside to set it up (out - in - out).  The result is a fraction of the carriageway half width. */
    for (int i = 0; i < np; i++) {
        float kn = 0, kf = 0;
        for (int j = 0; j < 12; j++) kn += t->kc[tidx(t, i + j)];
        for (int j = 12; j < 30; j++) kf += t->kc[tidx(t, i + j)];
        kn /= 12.0f; kf /= 18.0f;
        float in = clampf(kn / 0.008f, -1.0f, 1.0f);
        float setup = -0.5f * clampf(kf / 0.008f, -1.0f, 1.0f) * (1.0f - fabsf(in));
        t->dl[i] = clampf(0.92f * in + setup, -1.0f, 1.0f);
    }
    free(kv); free(bk); free(sl); free(jmp);
}

void br_line_init(void)
{
    br_line_shutdown();
    float L = br_track_length();
    int ns = br_track_strand_count();
    ntab = ns < MAXTAB ? ns : MAXTAB;
    for (int k = 0; k < ntab; k++) {
        if (k == 0 || br_track_strand_kind(k) == BR_STRAND_BRANCH) tab_build(k);
    }
    tab_track = br_track_index(); tab_route = br_track_route_index(); tab_rev = br_track_reversed();
    tab_len = L; tab_sig = track_signature();
}

void br_line_sync(void)
{
    if (tabs[0].np >= 8 && tab_track == br_track_index() && tab_route == br_track_route_index() && tab_rev == br_track_reversed() && fabsf(tab_len - br_track_length()) < 0.5f) return;
    if (tabs[0].np < 8 && tab_track == -2) return;
    br_line_init();
    if (tabs[0].np < 8) tab_track = -2;
}

float br_line_speed(int cls, float s) { return samp(3, cls, s); }
float br_line_speed_at(int cls, float s, float lat_frac) { return br_line_speed(cls, s) * sqrtf(lat_frac / A_LAT_FRAC); }
float br_line_k_at(float s) { return samp(0, 0, s); }
float br_line_d_in(float s, float lo, float hi) { float t = samp(2, 0, s); return lo + (hi - lo) * (0.5f + 0.5f * t); }
float br_line_d(float s)
{
    AiExtent e; ai_extent(s, 1.0f, &e);
    return br_line_d_in(s, e.w_lo, e.w_hi);
}
float br_line_curv(float s, float span)
{
    int n = (int)(span / STEP) + 1; float sum = 0;
    for (int i = 0; i < n; i++) sum += samp(0, 0, s + (float)i * STEP);
    return sum / (float)n;
}
float br_line_kmax(float s, float span)
{
    int n = (int)(span / STEP) + 1; float m = 0;
    for (int i = 0; i < n; i++) m = fmaxf(m, samp(1, 0, s + (float)i * STEP));
    return m;
}
int br_line_hairpin_near(float s, float span) { return br_line_kmax(s, span) > 0.012f; }

float br_line_la(const BR_Car *c) { return clampf(10.0f + 0.5f * fabsf(c->speed), 14.0f, 60.0f); }

float br_line_steer(const BR_Car *c, float d_t, float *wcap_out) { return br_line_steer_s(c, br_track_norm(c->s + br_line_la(c)), d_t, wcap_out); }

float br_line_steer_s(const BR_Car *c, float s_look, float d_t, float *wcap_out)
{
    float v = c->speed;
    PG_V3 P = br_track_world(s_look, d_t);
    float dx = P.x - c->pos.x, dz = P.z - c->pos.z;
    float dist = sqrtf(dx * dx + dz * dz) + 0.01f;
    float err = wrap_pi(atan2f(dx, -dz) - c->heading);
    float omega = 2.0f * sinf(err) / dist * fmaxf(v, 1.0f);
    const BR_Handling *hd = c->hd;
    float au = fabsf(v);
    if ((c->flags & BR_CF_DRIFTING) && c->drift_dir != 0) {          /* (a drift flag without a direction would divide by zero) */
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

/* speed controller: brakes in proportion to the excess, eases the throttle near the target so that following does not chatter */
void br_line_speed_ctl(const BR_Car *c, BR_Controls *o, float vt)
{
    float err = c->speed - vt;
    if (err > 0.6f) { o->brake = clampf(0.12f + err / 4.5f, 0.0f, 1.0f); o->throttle = 0; }
    else { o->brake = 0; o->throttle = err <= -1.5f ? 1.0f : clampf(0.15f - (err - 0.6f) * 0.405f, 0.15f, 1.0f); }
    if ((c->flags & BR_CF_DRIFTING) && o->throttle < 0.5f) o->throttle = 0.5f;   /* lifting would end the drift */
}

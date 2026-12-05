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

static float *vl[BR_CLASS_COUNT];     /* curvature-limited speed per class */
static float *kc, *kabs, *dl;         /* signed curvature, |curvature| windowed (max over +-12 m), racing line -1..+1 */
static int    np;
static int    tab_track = -1;         /* the track the tables were built for */
static float  tab_len, tab_sig;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }

static float samp(const float *a, float s)
{
    float x = br_track_wrap(s) / STEP;
    int i = (int)x; float f = x - (float)i;
    int j = (i + 1) % np; i %= np;
    return a[i] + (a[j] - a[i]) * f;
}

void br_line_shutdown(void)
{
    for (int k = 0; k < BR_CLASS_COUNT; k++) { free(vl[k]); vl[k] = NULL; }
    free(kc); free(kabs); free(dl); kc = kabs = dl = NULL; np = 0; tab_track = -1;
}

static float track_signature(void)
{
    float sg = 0, L = br_track_length();
    for (int i = 0; i < 16; i++) { BR_TrackPoint tp; br_track_at(L * (float)i / 16.0f + 3.0f, &tp); sg += tp.curv * 1000.0f * (float)(i + 1); }
    return sg;
}

void br_line_init(void)
{
    br_line_shutdown();
    float L = br_track_length();
    np = (int)(L / STEP);
    if (np < 8) { np = 0; return; }
    kc = malloc(sizeof(float) * (size_t)np); kabs = malloc(sizeof(float) * (size_t)np); dl = malloc(sizeof(float) * (size_t)np);
    for (int k = 0; k < BR_CLASS_COUNT; k++) vl[k] = malloc(sizeof(float) * (size_t)np);
    if (!kc || !kabs || !dl || !vl[0] || !vl[1] || !vl[2]) pg_fatal("boost-rivals: out of memory (drive line)");
    for (int i = 0; i < np; i++) { BR_TrackPoint tp; br_track_at((float)i * STEP, &tp); kc[i] = tp.curv; }
    for (int i = 0; i < np; i++) { float m = 0; for (int k = -3; k <= 3; k++) m = fmaxf(m, fabsf(kc[(i + k + np) % np])); kabs[i] = m; }
    for (int cl = 0; cl < BR_CLASS_COUNT; cl++) {
        const BR_Handling *hd = br_handling(cl);
        const float a_lat = hd->grip * A_LAT_FRAC, dec = hd->brake * DEC_FRAC, vmax = hd->top_speed * hd->boost_speed;
        float *v = vl[cl];
        for (int i = 0; i < np; i++) v[i] = kabs[i] > 1e-5f ? clampf(sqrtf(a_lat / kabs[i]), 12.0f, vmax) : vmax;
        for (int pass = 0; pass < 3; pass++)
            for (int i = np - 1; i >= -np; i--) {
                int a = (i + 2 * np) % np, b = (i + 1 + 2 * np) % np;
                float lim = sqrtf(v[b] * v[b] + 2.0f * dec * STEP);
                if (v[a] > lim) v[a] = lim;
            }
    }
    /* racing line: the inside of the coming bend (mean curvature over the next 48 m) and, before a bend that is still far, a move to
     * the outside to set it up (out - in - out).  The result is a fraction of the carriageway half width. */
    for (int i = 0; i < np; i++) {
        float kn = 0, kf = 0;
        for (int j = 0; j < 12; j++) kn += kc[(i + j) % np];
        for (int j = 12; j < 30; j++) kf += kc[(i + j) % np];
        kn /= 12.0f; kf /= 18.0f;
        float in = clampf(kn / 0.008f, -1.0f, 1.0f);
        float setup = -0.5f * clampf(kf / 0.008f, -1.0f, 1.0f) * (1.0f - fabsf(in));
        dl[i] = clampf(0.92f * in + setup, -1.0f, 1.0f);
    }
    tab_track = br_track_index(); tab_len = L; tab_sig = track_signature();
}

void br_line_sync(void)
{
    if (np >= 8 && tab_track == br_track_index() && fabsf(tab_len - br_track_length()) < 0.5f) return;
    if (np < 8 && tab_track == -2) return;
    br_line_init();
    if (np < 8) tab_track = -2;
}

float br_line_speed(int cls, float s) { if (np < 8) return 80.0f; return samp(vl[cls < 0 || cls >= BR_CLASS_COUNT ? 0 : cls], s); }
float br_line_speed_at(int cls, float s, float lat_frac) { return br_line_speed(cls, s) * sqrtf(lat_frac / A_LAT_FRAC); }
float br_line_k_at(float s) { return np < 8 ? 0.0f : samp(kc, s); }
float br_line_d_in(float s, float lo, float hi) { float t = np < 8 ? 0.0f : samp(dl, s); return lo + (hi - lo) * (0.5f + 0.5f * t); }
float br_line_d(float s)
{
    AiExtent e; ai_extent(s, 1.0f, &e);
    return br_line_d_in(s, e.w_lo, e.w_hi);
}
float br_line_curv(float s, float span)
{
    if (np < 8) return 0;
    int n = (int)(span / STEP) + 1; float sum = 0;
    for (int i = 0; i < n; i++) sum += samp(kc, s + (float)i * STEP);
    return sum / (float)n;
}
float br_line_kmax(float s, float span)
{
    if (np < 8) return 0;
    int n = (int)(span / STEP) + 1; float m = 0;
    for (int i = 0; i < n; i++) m = fmaxf(m, samp(kabs, s + (float)i * STEP));
    return m;
}
int br_line_hairpin_near(float s, float span) { return br_line_kmax(s, span) > 0.012f; }

float br_line_la(const BR_Car *c) { return clampf(10.0f + 0.5f * fabsf(c->speed), 14.0f, 60.0f); }

float br_line_steer(const BR_Car *c, float d_t, float *wcap_out)
{
    float v = c->speed;
    float la = br_line_la(c);
    PG_V3 P = br_track_world(c->s + la, d_t);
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

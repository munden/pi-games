/* drive_line.c - what a computer driver needs from the track: the speed the curvature allows (per car class, with braking
 * propagated backwards), the racing line (which side of the road to hug), pure-pursuit steering and a speed controller.
 * Shared by the rivals (ai.c) and the dev autopilot (auto.c); everything is built once at init (no per-frame allocation). */
#include "br.h"
#include "drive_priv.h"

#include <stdlib.h>
#include <string.h>

#define STEP        4.0f          /* m between samples */
#define A_LAT_FRAC  0.80f         /* fraction of the grip a driver plans to use in a bend (no drifting) */
#define DEC_FRAC    0.62f         /* fraction of the brake a driver plans to use */

static float *vl[BR_CLASS_COUNT];     /* curvature-limited speed per class */
static float *kc, *kabs, *dl;         /* signed curvature, |curvature| windowed (max over +-12 m), racing-line offset */
static int    np;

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
    free(kc); free(kabs); free(dl); kc = kabs = dl = NULL; np = 0;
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
    /* racing line: hug the inside of the coming bend (mean curvature over the next 48 m) */
    for (int i = 0; i < np; i++) {
        float k = 0;
        for (int j = 0; j < 12; j++) k += kc[(i + j) % np];
        k /= 12.0f;
        dl[i] = 3.0f + 2.7f * clampf(k / 0.008f, -1.0f, 1.0f);
    }
}

float br_line_speed(int cls, float s) { if (np < 8) return 80.0f; return samp(vl[cls < 0 || cls >= BR_CLASS_COUNT ? 0 : cls], s); }
float br_line_d(float s) { if (np < 8) return 3.0f; return samp(dl, s); }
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

/* ---------------------------------------------------------------- perception and lateral planning */
#define AVOID_TTC 2.8f        /* s of closing time a driver leaves itself */

int br_line_gather(const BR_Car *c, BR_Obs *out, int max, int with_oncoming)
{
    const BR_Car *cs = br_cars();
    int n = 0;
    for (int j = 0; j < BR_MAX_CARS && n < max; j++) {
        const BR_Car *o = &cs[j];
        if (o == c || o->role == BR_ROLE_NONE || (o->flags & BR_CF_GHOST) || br_drive_ghost(j) || o->ai_i[7] == BR_DEV_DUMMY) continue;
        int same = o->dir == c->dir;
        if (!same && !with_oncoming) continue;
        float rel = br_track_delta(c->s, o->s) * (float)c->dir;        /* + = ahead in my direction of travel */
        if (rel > 170.0f || rel < -40.0f) continue;
        int down = (o->flags & BR_CF_WRECKED) || br_drive_standin(j);
        out[n].o = o; out[n].rel_s = rel; out[n].idx = j;
        out[n].speed = down ? 0.0f : (same ? o->speed : -o->speed);
        out[n].racer = o->role == BR_ROLE_PLAYER || o->role == BR_ROLE_RIVAL;
        n++;
    }
    return n;
}

/* cost of driving at lateral offset dk; also the smallest bumper gap and the speed of the obstacle that makes it */
float br_line_eval(const BR_Car *c, const BR_Obs *ob, int n, float dk, int ignore, float *gap_out, float *vobs_out)
{
    float cost = 0, worst = 1e9f, vo = 0;
    float v = c->speed;
    for (int k = 0; k < n; k++) {
        const BR_Car *o = ob[k].o;
        if (ob[k].idx == ignore) continue;
        float ov = c->half_wid + o->half_wid + 0.55f - fabsf(dk - o->d);
        if (ov <= 0) continue;
        float gap = ob[k].rel_s - c->half_len - o->half_len;
        if (ob[k].rel_s < -(c->half_len + o->half_len) - 1.0f) continue;       /* already past it */
        float closing = v - ob[k].speed;
        if (gap > 0 && closing <= 0.5f && gap > 12.0f) continue;               /* it is pulling away */
        float horizon = clampf(10.0f + fmaxf(closing, 0.0f) * AVOID_TTC, 10.0f, 130.0f);
        if (gap > horizon) continue;
        cost += 20.0f + 100.0f * (1.0f - clampf(gap / horizon, 0.0f, 1.0f));
        if (gap < worst) { worst = gap; vo = ob[k].speed; }
    }
    if (gap_out) *gap_out = worst;
    if (vobs_out) *vobs_out = vo;
    return cost;
}

float br_line_plan(const BR_Car *c, const BR_Obs *ob, int n, float d_want, float d_prev, int ignore, const float *cand, int ncand, float *gap_out, float *vobs_out)
{
    float best = 1e30f, bg = 1e9f, bv = 0, dk = d_want;
    for (int k = -1; k < ncand; k++) {
        float x = k < 0 ? d_want : cand[k], g, vo;
        float cost = br_line_eval(c, ob, n, x, ignore, &g, &vo) + 1.4f * fabsf(x - d_want) + 0.7f * fabsf(x - d_prev);
        if (cost < best) { best = cost; dk = x; bg = g; bv = vo; }
    }
    if (gap_out) *gap_out = bg;
    if (vobs_out) *vobs_out = bv;
    return dk;
}

void br_line_speed_ctl(const BR_Car *c, BR_Controls *o, float vt)
{
    float err = c->speed - vt;
    if (err > 0.6f) { o->brake = clampf(err / 5.0f, 0.0f, 1.0f); o->throttle = 0; }
    else o->throttle = 1.0f;
    if ((c->flags & BR_CF_DRIFTING) && o->throttle < 0.5f) o->throttle = 0.5f;   /* lifting would end the drift */
}

/* snd_synth.c - T6: synthesis of every sound effect sample, once, in init.  All mono 16-bit PCM at 24 kHz, no files.
 *
 * Engines: a 4-stroke pulse-train model.  Every cylinder fires once per 720 degrees; each firing is an impulse that rings
 * three exhaust/intake resonators and a body low-pass; intake noise rides on the pulse envelope; a drive stage adds load
 * harmonics.  The loop holds a whole number of engine cycles, so it repeats without a click.  Three classes differ in
 * cylinder count, firing irregularity, resonances and brightness; four rev bands each are crossfaded at runtime.
 * Everything else is noise shaping, damped sines and short additive recipes.  Dev tool: BR_AUDIODUMP_SAMPLES writes them out. */
#include "snd_synth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SndBank snd;
const float snd_band_rpm[SND_BANDS] = { 1200.0f, 2400.0f, 5040.0f, 8640.0f };

#define R SND_RATE
#define ENG_L 24000            /* one second per engine loop: rpm of a band = 120 * cycles in the loop */

/* ================================================================== small tools */
float *snd_noise(int slot, int n)
{
    float *b = snd_scratch(slot, n);
    for (int i = 0; i < n; i++) b[i] = snd_rand();
    return b;
}
void snd_normalise_dc(float *b, int n)
{
    double m = 0; for (int i = 0; i < n; i++) m += b[i];
    float mean = (float)(m / n);
    for (int i = 0; i < n; i++) b[i] -= mean;
}
static float rms_of(const float *b, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)b[i] * b[i]; return (float)sqrt(s / (n > 0 ? n : 1)); }
static float fast_exp(float x) { return expf(x); }

/* band-passed white noise (unit RMS) into scratch slot `slot` */
static float *filt_noise(int slot, int n, float hp, float lp)
{
    float *b = snd_noise(slot, n);
    SndBq h, l; snd_bq_hp(&h, hp, 0.7f); snd_bq_lp(&l, lp, 0.7f);
    for (int i = 0; i < n; i++) { float v = b[i]; if (hp > 0) v = snd_bq_run(&h, v); if (lp > 0) v = snd_bq_run(&l, v); b[i] = v; }
    float r = rms_of(b, n); if (r > 1e-9f) for (int i = 0; i < n; i++) b[i] /= r;
    return b;
}
/* damped sinusoid starting at t0 seconds */
static void add_dsin(float *b, int n, float t0, float f, float amp, float decay, float ph)
{
    int i0 = (int)(t0 * R); if (i0 < 0) i0 = 0;
    float w = PG_TAU * f / R;
    for (int i = i0; i < n; i++) {
        float t = (float)(i - i0) / R, e = fast_exp(-decay * t);
        if (e < 0.0015f) break;
        b[i] += amp * e * sinf(w * (float)(i - i0) + ph);
    }
}
/* a short filtered noise tick */
static void add_tick(float *b, int n, float t0, float amp, float decay, const float *nz, int nzn)
{
    int i0 = (int)(t0 * R);
    for (int i = i0; i < n; i++) {
        float t = (float)(i - i0) / R, e = fast_exp(-decay * t);
        if (e < 0.003f) break;
        b[i] += amp * e * nz[(i * 7 + i0) % nzn];
    }
}
static void softclip(float *b, int n, float drive) { for (int i = 0; i < n; i++) b[i] = tanhf(b[i] * drive); }
static void fade_out(float *b, int n, int len) { for (int i = 0; i < len && i < n; i++) b[n - 1 - i] *= (float)i / (float)len; }
static void fade_in(float *b, int n, int len) { for (int i = 0; i < len && i < n; i++) b[i] *= (float)i / (float)len; }

/* ================================================================== engines */
typedef struct {
    int   ncyl;
    float jit[8], amp[8];             /* firing-time irregularity (fraction of the cylinder spacing), relative pulse strength */
    float rf[3], rq[3], rg[3];        /* resonators: Hz, Q, gain                                                  */
    float lp_lo, lp_hi, lp_g;         /* direct body low-pass cutoff at band 0 and band 3, gain                   */
    float nz_lo, nz_hi, noise_a, noise_b;   /* intake noise band, ratio to the pipe RMS at band 0 / band 3        */
    float drive, hp;
} EngSpec;

static const EngSpec ENG[3] = {
    /* compact: small four, buzzy mid-range, regular */
    { 4, { 0, 0.02f, -0.02f, 0.01f }, { 1, 0.95f, 1.05f, 0.97f },
      { 230, 640, 1500 }, { 3.0f, 2.5f, 2.0f }, { 1.0f, 0.9f, 0.5f }, 420, 1700, 0.55f, 500, 2800, 0.35f, 0.65f, 1.7f, 38 },
    /* sport: flat six, smooth, wails high */
    { 6, { 0, 0.01f, -0.01f, 0.01f, 0, -0.01f }, { 1, 1.0f, 0.98f, 1.02f, 0.99f, 1.0f },
      { 310, 880, 2100 }, { 3.5f, 3.0f, 2.5f }, { 1.0f, 1.0f, 0.65f }, 520, 2300, 0.5f, 700, 3600, 0.30f, 0.55f, 1.5f, 42 },
    /* super: big uneven eight, deep burble at low revs, loud and rich */
    { 8, { 0, 0.18f, -0.12f, 0.10f, -0.05f, 0.16f, -0.14f, 0.04f }, { 1.0f, 0.8f, 1.1f, 0.85f, 1.05f, 0.8f, 1.1f, 0.9f },
      { 140, 380, 1100 }, { 3.0f, 2.5f, 2.0f }, { 1.3f, 1.0f, 0.6f }, 300, 1500, 0.65f, 400, 3000, 0.35f, 0.50f, 2.1f, 34 }
};

/* one loop: K cycles in ENG_L frames.  `rough` scales noise and drive for the growl layer */
static void eng_loop(const EngSpec *e, int band, int K, float noise_scale, float drive_scale, float hp_extra, uint32_t seed, float *out)
{
    const int L = ENG_L, L3 = 3 * L;
    snd_seed(seed);
    float *x = snd_scratch(0, L3), *pipe = snd_scratch(1, L3), *nz = snd_scratch(2, L3), *pe = snd_scratch(3, L3);
    float cyc = (float)L / (float)K;
    static float ja[640];
    int np = K * e->ncyl; if (np > 640) np = 640;
    for (int n = 0; n < np; n++) ja[n] = 1.0f + 0.05f * snd_rand();
    for (int rep = 0; rep < 3; rep++)
        for (int k = 0; k < K; k++)
            for (int j = 0; j < e->ncyl; j++) {
                float pos = ((float)(rep * K + k) + ((float)j + e->jit[j]) / (float)e->ncyl) * cyc;
                int i = (int)pos; float fr = pos - (float)i;
                float a = e->amp[j] * ja[(k * e->ncyl + j) % 640];
                if (i >= 0 && i + 1 < L3) { x[i] += a * (1 - fr); x[i + 1] += a * fr; }
            }
    float t = (float)band / 3.0f;
    SndBq r[3], lp; float lpc = snd_lerp(e->lp_lo, e->lp_hi, t);
    for (int q = 0; q < 3; q++) snd_bq_bp(&r[q], e->rf[q] * (1.0f + 0.25f * t), e->rq[q]);
    snd_bq_lp(&lp, lpc, 0.6f);
    for (int i = 0; i < L3; i++) {
        float s = x[i];
        pipe[i] = e->rg[0] * snd_bq_run(&r[0], s) * 3.0f + e->rg[1] * snd_bq_run(&r[1], s) * 2.5f + e->rg[2] * snd_bq_run(&r[2], s) * 2.0f
                + e->lp_g * snd_bq_run(&lp, s) * 0.6f;
    }
    /* intake noise, periodic in L, riding on the pulse envelope */
    for (int i = 0; i < L; i++) nz[i] = snd_rand();
    for (int i = L; i < L3; i++) nz[i] = nz[i - L];
    SndBq nh, nl; snd_bq_hp(&nh, e->nz_lo, 0.7f); snd_bq_lp(&nl, e->nz_hi, 0.7f);
    float pa = 1.0f - expf(-PG_TAU * (float)(K * e->ncyl) * 1.6f / R), z = 0, pmax = 1e-9f;
    for (int i = 0; i < L3; i++) { nz[i] = snd_bq_run(&nl, snd_bq_run(&nh, nz[i])); z += pa * (x[i] - z); pe[i] = z; }
    for (int i = 2 * L; i < L3; i++) if (pe[i] > pmax) pmax = pe[i];
    float pr = rms_of(pipe + 2 * L, L), nr = rms_of(nz + 2 * L, L);
    float ratio = snd_lerp(e->noise_a, e->noise_b, t) * noise_scale * (pr / (nr + 1e-9f));
    SndBq hp2; snd_bq_hp(&hp2, e->hp + hp_extra, 0.7f);
    double acc = 0;
    for (int i = 0; i < L3; i++) {
        float mod = 0.35f + 0.65f * snd_clamp(pe[i] / pmax, 0, 1);
        float v = pipe[i] + ratio * nz[i] * mod;
        pipe[i] = v;
        if (i >= 2 * L) acc += (double)v * v;
    }
    float rr = (float)sqrt(acc / L) + 1e-9f;
    for (int i = 0; i < L3; i++) pipe[i] = snd_bq_run(&hp2, tanhf(e->drive * drive_scale * pipe[i] / rr) * 0.9f);
    memcpy(out, pipe + 2 * L, (size_t)L * sizeof(float));
    snd_normalise_dc(out, L);
}

static void make_engines(void)
{
    static const int KB[SND_BANDS] = { 10, 20, 42, 72 };
    static const char *cn[3] = { "cmp", "spt", "sup" };
    float *buf = (float *)malloc(ENG_L * sizeof(float));
    if (!buf) pg_fatal("boost-rivals: out of memory making sounds");
    char name[24];
    for (int c = 0; c < 3; c++) {
        for (int b = 0; b < SND_BANDS; b++) {
            eng_loop(&ENG[c], b, KB[b], 1.0f, 1.0f, 0, 1000u + (uint32_t)(c * 10 + b), buf);
            snprintf(name, sizeof name, "eng_%s_b%d", cn[c], b);
            snd.eng[c][b] = snd_commit(name, buf, ENG_L, 0.20f, 0.95f, 0, ENG_L);
        }
        /* growl: the intake roar under load, rasping and raw (band 2 pulse rate), no body */
        eng_loop(&ENG[c], 2, 42, 2.2f, 2.6f, 260, 2000u + (uint32_t)c, buf);
        snprintf(name, sizeof name, "growl_%s", cn[c]);
        snd.growl[c] = snd_commit(name, buf, ENG_L, 0.17f, 0.95f, 0, ENG_L);
    }
    /* traffic: an ordinary slow four at about 1440 rpm; played at 0.6..1.6 for road users */
    EngSpec tr = ENG[0]; tr.lp_hi = 900; tr.drive = 1.2f; tr.noise_a = 0.5f; tr.noise_b = 0.5f; tr.rg[2] = 0.25f;
    eng_loop(&tr, 0, 12, 1.0f, 1.0f, 0, 3000u, buf);
    snd.eng_traffic = snd_commit("eng_traffic", buf, ENG_L, 0.18f, 0.95f, 0, ENG_L);
    free(buf);
}

/* ================================================================== boost */
static void make_boost(void)
{
    /* turbine: a whine (1800 Hz with beating partners and harmonics) over a band of air; integer cycles in 1 s */
    int n = R;
    float *b = snd_scratch(0, n), *air = filt_noise(1, n, 2400, 7000);
    for (int i = 0; i < n; i++) {
        float t = (float)i / R;
        float w = sinf(PG_TAU * 1800 * t) * 1.0f + sinf(PG_TAU * 1805 * t) * 0.6f + sinf(PG_TAU * 3600 * t) * 0.30f + sinf(PG_TAU * 3611 * t) * 0.15f
                + sinf(PG_TAU * 5400 * t) * 0.10f;
        float flut = 0.82f + 0.18f * sinf(PG_TAU * 23 * t);
        b[i] = w * 0.30f * flut + air[(i * 5) % n] * 0.30f * (0.7f + 0.3f * sinf(PG_TAU * 7 * t + 1));
    }
    snd.turbine = snd_commit("turbine", b, n, 0.16f, 0.95f, 0, n);

    /* kick at the start of a boost: hard low punch + click, a thump of air and a rising whoosh behind it */
    n = (int)(1.0f * R);
    b = snd_scratch(0, n);
    float *lo = filt_noise(1, n, 40, 420), *hi = filt_noise(2, n, 2500, 9000), *wh = snd_noise(3, n);
    float ph = 0; SndBq bp; snd_bq_bp(&bp, 400, 1.2f);
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, f = 38.0f + 110.0f * fast_exp(-t * 22.0f);
        ph += PG_TAU * f / R;
        float kick = sinf(ph) * fast_exp(-t * 9.0f) * 1.0f;
        float air_thump = lo[i] * fast_exp(-t * 8.0f) * 0.55f;
        float click = hi[i] * fast_exp(-t * 160.0f) * 0.35f;
        if ((i & 15) == 0) SND_RETUNE(bp, snd_bq_bp(&bp, 350.0f + 3200.0f * t * t, 1.4f));
        float rise = sinf(PG_PI * snd_clamp(t / 1.0f, 0, 1)); rise *= rise * (0.2f + 0.8f * t);
        float whoosh = snd_bq_run(&bp, wh[i]) * rise * 0.9f;
        b[i] = tanhf((kick + air_thump + click) * 1.4f) * 0.9f + whoosh * 0.55f;
    }
    fade_out(b, n, 600);
    snd.boost_kick = snd_commit("boost_kick", b, n, 0, 0.95f, 0, 0);

    /* flutter at the end: a blow-off stutter, pulses at 15 Hz dying away, with a hiss */
    n = (int)(0.9f * R);
    b = snd_scratch(0, n);
    float *mid = filt_noise(1, n, 900, 3600), *hs = filt_noise(2, n, 3500, 9500);
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, p = sinf(PG_PI * 15.0f * t); p *= p; p = p * p;
        b[i] = mid[i] * p * fast_exp(-t * 3.2f) * 0.8f + hs[i] * fast_exp(-t * 5.5f) * 0.30f * (0.4f + 0.6f * p);
    }
    fade_in(b, n, 40); fade_out(b, n, 400);
    snd.boost_flutter = snd_commit("boost_flutter", b, n, 0, 0.85f, 0, 0);

    /* exhaust pop (one) and burble (several), for the overrun */
    n = (int)(0.22f * R);
    b = snd_scratch(0, n);
    float *nzp = filt_noise(1, n, 300, 3000);
    for (int k = 0; k < 2; k++) {
        float t0 = 0.0f + 0.07f * (float)k;
        add_dsin(b, n, t0, 170.0f - 30.0f * k, 1.0f - 0.35f * k, 55.0f, 0);
        add_tick(b, n, t0, 0.8f - 0.3f * k, 150.0f, nzp, n);
    }
    softclip(b, n, 1.5f); fade_out(b, n, 200);
    snd.pop = snd_commit("pop", b, n, 0, 0.85f, 0, 0);

    n = (int)(0.8f * R);
    b = snd_scratch(0, n);
    nzp = filt_noise(1, n, 250, 2800);
    static const float tb[8] = { 0.00f, 0.09f, 0.16f, 0.30f, 0.41f, 0.50f, 0.66f, 0.74f };
    for (int k = 0; k < 8; k++) {
        float a = (1.0f - 0.08f * (float)k) * (0.7f + 0.3f * snd_rand01());
        add_dsin(b, n, tb[k], 130.0f + 60.0f * snd_rand01(), a, 45.0f, 0);
        add_tick(b, n, tb[k], a * 0.7f, 130.0f, nzp, n);
    }
    softclip(b, n, 1.4f); fade_out(b, n, 300);
    snd.burble = snd_commit("burble", b, n, 0, 0.85f, 0, 0);
}

/* ================================================================== tyres and road */
static void make_road(void)
{
    int n = 2 * R;
    /* wind: air rushing, a body at 300..900 Hz with a hiss on top, slow gusting (integer cycles in 2 s) */
    int fade = 4800;
    float *b = snd_scratch(0, n + fade), *w = filt_noise(1, n + fade, 120, 2600), *h = filt_noise(2, n + fade, 1800, 8000);
    SndBq body; snd_bq_peak(&body, 520, 0.8f, 6.0f);
    for (int i = 0; i < n + fade; i++) b[i] = snd_bq_run(&body, w[i]) * 0.8f + h[i] * 0.35f;
    snd_xfade_loop(b, n, fade);
    for (int i = 0; i < n; i++) { float t = (float)i / R; b[i] *= 1.0f + 0.12f * sinf(PG_TAU * 0.5f * t) + 0.07f * sinf(PG_TAU * 1.5f * t + 1.0f); }
    snd.wind = snd_commit("wind", b, n, 0.17f, 0.95f, 0, n);

    /* tyre squeal: three inharmonic whistle partials with a slow wobble over a band of rubber noise, integer cycles in 1 s */
    n = R;
    b = snd_scratch(0, n);
    float *hn = filt_noise(1, n, 1700, 5200);
    for (int i = 0; i < n; i++) {
        float t = (float)i / R;
        float fm = 1.0f + 0.018f * sinf(PG_TAU * 3.0f * t) + 0.006f * sinf(PG_TAU * 11.0f * t);
        float ph = PG_TAU * 880.0f * t * fm;
        float v = sinf(ph) * 0.5f + sinf(ph * 1.5f + 0.7f) * 0.30f + sinf(ph * 2.01f + 1.1f) * 0.22f;
        float am = 0.75f + 0.25f * sinf(PG_TAU * 7.0f * t);
        b[i] = v * am * 0.5f + hn[(i * 3) % n] * 0.34f * (0.6f + 0.4f * sinf(PG_TAU * 5.0f * t + 2.0f));
    }
    softclip(b, n, 1.3f);
    snd.squeal = snd_commit("squeal", b, n, 0.15f, 0.95f, 0, n);

    /* drift scrub: rubber tearing across the road, a stick-slip tremble of about 24 Hz, no whistle */
    fade = 3600; n = R;
    b = snd_scratch(0, n + fade);
    float *m = filt_noise(1, n + fade, 350, 2300), *low = filt_noise(2, n + fade, 60, 220);
    for (int i = 0; i < n + fade; i++) {
        float t = (float)i / R;
        float ss = 0.55f + 0.45f * sinf(PG_TAU * 24.0f * t + 1.7f * sinf(PG_TAU * 2.0f * t));
        b[i] = m[i] * ss + low[i] * 0.45f;
    }
    snd_xfade_loop(b, n, fade);
    snd.scrub = snd_commit("scrub", b, n, 0.16f, 0.95f, 0, n);

    /* gravel / verge: a low rumble with a dense scatter of stones */
    n = (int)(1.6f * R); fade = 4800;
    b = snd_scratch(0, n + fade);
    float *rum = filt_noise(1, n + fade, 50, 650), *st = filt_noise(2, n + fade, 1400, 6500);
    float *cr = snd_scratch(3, n + fade);
    for (int i = 0; i < n + fade; i++) if (snd_rand01() < 420.0f / R) cr[i] = (0.3f + 0.7f * snd_rand01());
    float cz = 0;
    for (int i = 0; i < n + fade; i++) { cz += 0.35f * (cr[i] - cz); cr[i] = cz * 3.0f; }
    for (int i = 0; i < n + fade; i++) b[i] = rum[i] * 0.55f + st[i] * fabsf(cr[i]) * 1.1f;
    snd_xfade_loop(b, n, fade);
    snd.gravel = snd_commit("gravel", b, n, 0.15f, 0.95f, 0, n);

    /* kerb rattle: 80 bumps a second (at pitch 1 = 30 m/s), each a dull thud with a short clack; integer pulses in 1 s */
    n = R;
    b = snd_scratch(0, n);
    for (int k = 0; k < 80; k++) {
        float t0 = (float)k / 80.0f, a = 0.75f + 0.25f * ((k * 7) % 5) / 4.0f;
        add_dsin(b, n, t0, 150.0f, a, 140.0f, 0);
        add_dsin(b, n, t0, 640.0f, a * 0.4f, 330.0f, 0.8f);
        add_dsin(b, n, t0, 1900.0f, a * 0.18f, 600.0f, 0.3f);
        /* wrap the tail of the last bump onto the start: it is periodic */
    }
    snd.kerb = snd_commit("kerb", b, n, 0.15f, 0.95f, 0, n);

    /* wall scrape: metal ground along concrete.  Grinding noise 1..6 kHz, ringing partials, and a scatter of spark crackles */
    n = (int)(1.2f * R); fade = 3600;
    b = snd_scratch(0, n + fade);
    float *g = filt_noise(1, n + fade, 900, 6200), *gl = filt_noise(2, n + fade, 120, 600);
    float *sp = snd_scratch(3, n + fade);
    for (int i = 0; i < n + fade; i++) if (snd_rand01() < 90.0f / R) sp[i] = 1.0f;
    for (int i = 0; i < n + fade; i++) { float t = (float)i / R;
        float grind = 0.5f + 0.5f * sinf(PG_TAU * 53.0f * t + 2.0f * sinf(PG_TAU * 3.0f * t)); grind = 0.4f + 0.6f * grind * grind;
        float ring = sinf(PG_TAU * 2300.0f * t) * 0.10f + sinf(PG_TAU * 2790.0f * t) * 0.08f + sinf(PG_TAU * 3410.0f * t) * 0.06f;
        b[i] = g[i] * grind * 0.8f + gl[i] * 0.25f + ring * (0.6f + 0.4f * sinf(PG_TAU * 1.0f * t)); }
    float sz = 0;
    for (int i = 0; i < n + fade; i++) { sz += 0.55f * (sp[i] - sz); b[i] += (g[(i + 1000) % (n + fade)]) * sz * 2.4f; }
    snd_xfade_loop(b, n, fade);
    snd.scrape = snd_commit("scrape", b, n, 0.16f, 0.95f, 0, n);

    /* tunnel: a diffuse reverberant bed (three combs on filtered noise) with a low drone */
    n = 2 * R; fade = 4800;
    b = snd_scratch(0, n + fade);
    float *tn = filt_noise(1, n + fade, 90, 1400);
    static const int cd[3] = { 1010, 1297, 1613 };
    for (int c = 0; c < 3; c++)
        for (int i = cd[c]; i < n + fade; i++) tn[i] += 0.62f * tn[i - cd[c]] * (c == 0 ? 1.0f : 0.8f);
    for (int i = 0; i < n + fade; i++) b[i] = tn[i];
    snd_xfade_loop(b, n, fade);
    for (int i = 0; i < n; i++) { float t = (float)i / R; b[i] = b[i] * 0.7f + 0.25f * sinf(PG_TAU * 62.0f * t) + 0.15f * sinf(PG_TAU * 93.0f * t + 1.0f); }
    snd.tunnel = snd_commit("tunnel", b, n, 0.14f, 0.95f, 0, n);
}

/* ================================================================== traffic: horns and pass-bys */
static void make_traffic(void)
{
    for (int v = 0; v < 2; v++) {
        float f1 = v ? 292.0f : 420.0f, f2 = v ? 369.0f : 528.0f;
        int n = (int)((v ? 1.15f : 0.85f) * R);
        float *b = snd_scratch(0, n);
        float *nz = filt_noise(1, n, 700, 4000);
        for (int i = 0; i < n; i++) {
            float t = (float)i / R, a = 0;
            for (int hh = 1; hh <= 9; hh++) {
                float amp = 1.0f / (float)hh * (hh > 5 ? 0.5f : 1.0f);
                a += amp * (sinf(PG_TAU * f1 * (float)hh * t) + 0.9f * sinf(PG_TAU * f2 * (float)hh * t + 0.5f));
            }
            float rasp = 1.0f + 0.10f * sinf(PG_TAU * (v ? 61.0f : 87.0f) * t);
            float env = fminf(t / 0.014f, 1.0f) * (t < (float)n / R - 0.22f ? 1.0f : fmaxf(0, ((float)n / R - t) / 0.22f));
            b[i] = (a * 0.5f * rasp + nz[i] * 0.05f) * env;
        }
        SndBq lp; snd_bq_lp(&lp, 3300, 0.7f);
        for (int i = 0; i < n; i++) b[i] = snd_bq_run(&lp, b[i]);
        softclip(b, n, 1.2f);
        snd.horn[v] = snd_commit(v ? "horn_truck" : "horn_car", b, n, 0, 0.8f, 0, 0);
    }
    /* pass-by: an engine note whose pitch falls through the closest approach (baked, 1.0 -> 0.72), a hiss of tyre and air */
    for (int v = 0; v < 2; v++) {
        int n = (int)(1.0f * R);
        float *b = snd_scratch(0, n), *air = filt_noise(1, n, 500, v ? 2500 : 4200);
        float f0 = v ? 78.0f : 150.0f, ph = 0, tc = 0.42f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / R;
            float k = 1.0f / (1.0f + expf(-(t - tc) * 11.0f));            /* 0 -> 1 around the pass */
            float f = f0 * snd_lerp(1.0f, 0.72f, k);
            ph += PG_TAU * f / R;
            float dist2 = 1.0f + ((t - tc) / 0.13f) * ((t - tc) / 0.13f);
            float env = 1.0f / sqrtf(dist2);
            float s = 0;
            for (int hh = 1; hh <= 7; hh++) s += sinf(ph * (float)hh + (float)hh) / (float)hh * (hh == 2 ? 1.2f : 1.0f);
            if (v) s *= 0.8f + 0.5f * sinf(ph * 0.5f);                  /* lumpy diesel */
            float hiss = air[i] * env * env * 0.55f;
            b[i] = s * env * 0.5f + hiss;
        }
        fade_in(b, n, 800); fade_out(b, n, 1500);
        snd.pass[v] = snd_commit(v ? "pass_truck" : "pass_car", b, n, 0, 0.8f, 0, 0);
    }
}

/* ================================================================== impacts */
static void body_thump(float *b, int n, float t0, float f_hi, float f_lo, float amp, float decay)
{
    int i0 = (int)(t0 * R); float ph = 0;
    for (int i = i0; i < n; i++) {
        float t = (float)(i - i0) / R, e = fast_exp(-decay * t);
        if (e < 0.002f) break;
        ph += PG_TAU * (f_lo + (f_hi - f_lo) * fast_exp(-t * 26.0f)) / R;
        b[i] += amp * e * sinf(ph);
    }
}
static void metal_cluster(float *b, int n, float t0, int count, float flo, float fhi, float amp, float dlo, float dhi)
{
    for (int k = 0; k < count; k++) {
        float f = flo * powf(fhi / flo, snd_rand01()), d = snd_lerp(dlo, dhi, snd_rand01());
        add_dsin(b, n, t0 + 0.004f * snd_rand01(), f, amp * (0.4f + 0.6f * snd_rand01()), d, PG_TAU * snd_rand01());
    }
}
static void glass(float *b, int n, float t0, float t1, int count, float amp)
{
    for (int k = 0; k < count; k++) {
        float tt = t0 + (t1 - t0) * powf(snd_rand01(), 1.6f);
        float a = amp * (0.35f + 0.65f * snd_rand01()) * (1.0f - 0.6f * (tt - t0) / (t1 - t0));
        add_dsin(b, n, tt, 3200.0f + 6200.0f * snd_rand01(), a, 45.0f + 90.0f * snd_rand01(), PG_TAU * snd_rand01());
    }
}
static void debris_ticks(float *b, int n, float t0, float t1, int count, float amp, const float *nz, int nzn)
{
    for (int k = 0; k < count; k++) {
        float tt = t0 + (t1 - t0) * powf(snd_rand01(), 1.35f);
        float a = amp * (0.3f + 0.7f * snd_rand01()) * (1.0f - 0.7f * (tt - t0) / (t1 - t0));
        add_tick(b, n, tt, a, 220.0f + 380.0f * snd_rand01(), nz, nzn);
        if (snd_rand01() < 0.5f) add_dsin(b, n, tt, 700.0f + 3400.0f * snd_rand01(), a * 0.35f, 150.0f + 250.0f * snd_rand01(), 0);
    }
}
static void burst(float *b, int n, float t0, float amp, float decay, const float *nz)
{
    int i0 = (int)(t0 * R);
    for (int i = i0; i < n; i++) { float t = (float)(i - i0) / R, e = fast_exp(-decay * t); if (e < 0.003f) break; b[i] += amp * e * nz[i]; }
}

static void make_impacts(void)
{
    int n;
    float *b, *nz;
    /* light tap: a short knock */
    n = (int)(0.24f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 400, 3500);
    body_thump(b, n, 0, 190, 100, 1.0f, 38.0f);
    burst(b, n, 0, 0.7f, 110.0f, nz);
    fade_out(b, n, 300);
    snd.thump_l = snd_commit("thump_l", b, n, 0, 0.75f, 0, 0);

    /* heavy thud: body, knock, a crack */
    n = (int)(0.75f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 60, 1100);
    float *crk = filt_noise(2, n, 1500, 7000);
    body_thump(b, n, 0, 130, 40, 1.0f, 8.5f);
    add_dsin(b, n, 0, 185.0f, 0.5f, 26.0f, 0);
    burst(b, n, 0, 0.7f, 16.0f, nz);
    burst(b, n, 0, 0.55f, 85.0f, crk);
    softclip(b, n, 1.6f); fade_out(b, n, 300);
    snd.thump_h = snd_commit("thump_h", b, n, 0, 0.9f, 0, 0);

    /* landing: suspension bottoming, a soft low thunk with a short rattle */
    n = (int)(0.42f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 50, 700);
    body_thump(b, n, 0, 85, 44, 1.0f, 12.0f);
    burst(b, n, 0, 0.5f, 30.0f, nz);
    add_dsin(b, n, 0.02f, 310.0f, 0.18f, 40.0f, 0); add_dsin(b, n, 0.05f, 520.0f, 0.1f, 70.0f, 1.0f);
    softclip(b, n, 1.3f); fade_out(b, n, 300);
    snd.land = snd_commit("land", b, n, 0, 0.8f, 0, 0);

    /* crunch (mid): crumpling metal, a little glass, parts skittering */
    n = (int)(1.15f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 250, 5200);
    float *tk = filt_noise(2, n, 900, 5000);
    snd_seed(77);
    burst(b, n, 0, 1.0f, 38.0f, nz);
    body_thump(b, n, 0, 120, 52, 0.9f, 11.0f);
    metal_cluster(b, n, 0.0f, 14, 500, 5200, 0.22f, 6.0f, 16.0f);
    glass(b, n, 0.03f, 0.85f, 22, 0.16f);
    debris_ticks(b, n, 0.10f, 1.05f, 14, 0.55f, tk, n);
    softclip(b, n, 1.25f); fade_out(b, n, 500);
    snd.crunch_m = snd_commit("crunch_m", b, n, 0, 0.92f, 0, 0);

    /* crunch (big): heavier, with a deep boom, a groan of folding steel, a longer tail */
    n = (int)(2.0f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 150, 6200);
    tk = filt_noise(2, n, 900, 5200); float *gr = filt_noise(3, n, 180, 900);
    snd_seed(78);
    burst(b, n, 0, 1.0f, 26.0f, nz);
    body_thump(b, n, 0, 105, 34, 1.15f, 5.5f);
    for (int i = 0; i < n; i++) { float t = (float)i / R; b[i] += gr[i] * 0.55f * sinf(PG_PI * snd_clamp(t / 0.55f, 0, 1)) * (t < 0.55f ? 1.0f : 0.0f) * (0.6f + 0.4f * sinf(PG_TAU * 37.0f * t)); }
    metal_cluster(b, n, 0.0f, 22, 380, 5800, 0.2f, 2.8f, 12.0f);
    glass(b, n, 0.02f, 1.5f, 42, 0.17f);
    debris_ticks(b, n, 0.12f, 1.9f, 30, 0.5f, tk, n);
    softclip(b, n, 1.3f); fade_out(b, n, 700);
    snd.crunch_b = snd_commit("crunch_b", b, n, 0, 0.95f, 0, 0);

    /* car to car shunt: a duller bang with a metallic clank and a few bits */
    n = (int)(0.8f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 300, 3200); tk = filt_noise(2, n, 800, 4500);
    snd_seed(79);
    burst(b, n, 0, 0.9f, 34.0f, nz);
    body_thump(b, n, 0, 150, 70, 0.9f, 14.0f);
    metal_cluster(b, n, 0.0f, 7, 420, 2600, 0.35f, 9.0f, 20.0f);
    debris_ticks(b, n, 0.08f, 0.7f, 6, 0.4f, tk, n);
    softclip(b, n, 1.3f); fade_out(b, n, 400);
    snd.shunt = snd_commit("shunt", b, n, 0, 0.9f, 0, 0);

    /* debris clatter: parts bouncing and settling, three different ones */
    for (int v = 0; v < 3; v++) {
        n = (int)((0.55f + 0.12f * (float)v) * R); b = snd_scratch(0, n); tk = filt_noise(1, n, 700, 5500);
        snd_seed(90u + (uint32_t)v);
        float t = 0.0f, gap = 0.085f + 0.02f * (float)v, a = 1.0f;
        while (t < (float)n / R - 0.05f) {
            add_tick(b, n, t, a * 0.8f, 260.0f, tk, n);
            add_dsin(b, n, t, 650.0f + 2800.0f * snd_rand01(), a * 0.4f, 140.0f + 160.0f * snd_rand01(), 0);
            t += gap; gap *= 0.80f; a *= 0.78f;
            if (gap < 0.012f) break;
        }
        fade_out(b, n, 300);
        char nm[16]; snprintf(nm, sizeof nm, "clatter%d", v);
        snd.clatter[v] = snd_commit(nm, b, n, 0, 0.7f, 0, 0);
    }

    /* the big wreck, first part (0 to 2.4 s): the hit, a boom, a storm of metal, a shower of glass, parts landing */
    n = (int)(2.5f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 120, 6800); tk = filt_noise(2, n, 900, 5500);
    gr = filt_noise(3, n, 150, 800);
    snd_seed(101);
    burst(b, n, 0, 1.0f, 12.0f, nz);
    body_thump(b, n, 0, 100, 30, 1.2f, 3.2f);
    for (int i = 0; i < n; i++) { float t = (float)i / R; b[i] += gr[i] * 0.55f * fminf(t / 0.05f, 1) * fast_exp(-t * 1.6f) * (0.55f + 0.45f * sinf(PG_TAU * 29.0f * t)); }
    metal_cluster(b, n, 0.0f, 28, 330, 6200, 0.2f, 1.6f, 9.0f);
    glass(b, n, 0.02f, 1.9f, 60, 0.15f);
    debris_ticks(b, n, 0.1f, 2.3f, 44, 0.5f, tk, n);
    body_thump(b, n, 0.62f, 90, 44, 0.45f, 8.0f);
    softclip(b, n, 1.3f); fade_out(b, n, 900);
    snd.wreck_hit = snd_commit("wreck_hit", b, n, 0, 0.97f, 0, 0);

    /* tumble (0 to 4.6 s): the car rolling, secondary impacts decaying, a scraping slide, parts, then ticking to rest */
    n = (int)(4.6f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 100, 5500); tk = filt_noise(2, n, 900, 5200);
    float *sl = filt_noise(3, n, 700, 3400);
    snd_seed(102);
    static const float tt[8] = { 0.32f, 0.82f, 1.34f, 1.84f, 2.36f, 2.98f, 3.62f, 4.1f };
    for (int k = 0; k < 8; k++) {
        float a = 0.85f * powf(0.78f, (float)k);
        burst(b, n, tt[k], a * 0.7f, 30.0f, nz);
        body_thump(b, n, tt[k], 110.0f - 6.0f * (float)k, 48.0f, a * 0.9f, 9.0f + (float)k);
        metal_cluster(b, n, tt[k], 5, 450, 3600, a * 0.25f, 6.0f, 16.0f);
    }
    for (int i = 0; i < n; i++) { float t = (float)i / R;
        float sw = snd_clamp(t / 0.5f, 0, 1) * (t < 1.4f ? 1.0f : fast_exp(-(t - 1.4f) * 1.1f));
        b[i] += sl[i] * 0.26f * sw * (0.5f + 0.5f * sinf(PG_TAU * 47.0f * t + 3.0f * sinf(PG_TAU * 1.7f * t))); }
    glass(b, n, 0.3f, 3.5f, 30, 0.10f);
    debris_ticks(b, n, 0.3f, 4.5f, 40, 0.34f, tk, n);
    softclip(b, n, 1.2f); fade_out(b, n, 1200);
    snd.wreck_tumble = snd_commit("wreck_tumble", b, n, 0, 0.85f, 0, 0);

    /* boom: the low stamp when the boost bar grows (60..250 Hz) */
    n = (int)(1.5f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 40, 260);
    body_thump(b, n, 0, 92, 36, 1.0f, 2.8f);
    add_dsin(b, n, 0, 72.0f, 0.5f, 3.0f, 0); add_dsin(b, n, 0, 118.0f, 0.35f, 4.2f, 0.4f); add_dsin(b, n, 0, 164.0f, 0.18f, 6.0f, 1.0f);
    burst(b, n, 0, 0.35f, 7.0f, nz);
    add_dsin(b, n, 0, 210.0f, 0.5f, 7.0f, 0.3f); add_dsin(b, n, 0, 330.0f, 0.22f, 10.0f, 1.1f);        /* mid body: small TV speakers do not reproduce 40 Hz */
    softclip(b, n, 2.6f);                                                  /* saturation: harmonics of the stamp */
    for (int i = 0; i < n; i++) b[i] *= 0.30f;                              /* the sub is felt, not heard: keep it below the mid body */
    {   float *mid = filt_noise(2, n, 140, 700), ph = 0;                    /* the audible part: a falling 260..90 Hz thud and a band of noise */
        for (int i = 0; i < n; i++) {
            float t = (float)i / R, f = 90.0f + 170.0f * fast_exp(-t * 14.0f);
            ph += PG_TAU * f / R;
            b[i] += 0.80f * sinf(ph) * fast_exp(-t * 6.5f) + 0.60f * mid[i] * fast_exp(-t * 9.0f);
        }
    }
    fade_in(b, n, 100); fade_out(b, n, 900);
    snd.boom = snd_commit("boom", b, n, 0, 0.9f, 0, 0);
}

/* ================================================================== sting building blocks */
static void make_stingparts(void)
{
    int n;
    float *b, *nz;
    /* low hit */
    n = (int)(0.9f * R); b = snd_scratch(0, n); nz = filt_noise(1, n, 40, 400);
    body_thump(b, n, 0, 120, 44, 1.0f, 4.5f); burst(b, n, 0, 0.35f, 14.0f, nz);
    fade_out(b, n, 400);
    snd.subhit = snd_commit("subhit", b, n, 0, 0.9f, 0, 0);

    /* riser: noise and a tone climbing for 1.2 s, then a soft cut */
    n = (int)(1.2f * R); b = snd_scratch(0, n);
    float *wn = snd_noise(1, n); SndBq bp; snd_bq_bp(&bp, 300, 1.5f); float ph = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, k = t / 1.2f;
        if ((i & 15) == 0) SND_RETUNE(bp, snd_bq_bp(&bp, 300.0f + 4500.0f * k * k, 1.6f));
        ph += PG_TAU * (260.0f + 1500.0f * k * k) / R;
        b[i] = snd_bq_run(&bp, wn[i]) * (0.1f + k * k) * 1.1f + sinf(ph) * 0.18f * k;
    }
    fade_in(b, n, 400); fade_out(b, n, 500);
    snd.riser = snd_commit("riser", b, n, 0, 0.8f, 0, 0);

    /* a short air swoosh for the rolling-start cue */
    n = (int)(0.8f * R); b = snd_scratch(0, n); wn = snd_noise(1, n); snd_bq_bp(&bp, 500, 1.1f);
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, k = t / 0.8f; float env = sinf(PG_PI * snd_clamp(k, 0, 1)); env *= env;
        if ((i & 15) == 0) SND_RETUNE(bp, snd_bq_bp(&bp, 500.0f + 2400.0f * k, 1.2f));
        b[i] = snd_bq_run(&bp, wn[i]) * env;
    }
    snd.whoosh_in = snd_commit("whoosh_in", b, n, 0, 0.7f, 0, 0);
}

int snd_synth_sfx(void)
{
    memset(&snd, 0, sizeof snd);
    make_engines();
    make_boost();
    make_road();
    make_traffic();
    make_impacts();
    make_stingparts();
    return 0;
}

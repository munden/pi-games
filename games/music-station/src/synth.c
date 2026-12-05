/* synth.c - physical-model synthesis of the nine instruments (see synth.h).
 *   bars (xylophone / marimba / kalimba / bells): modal synthesis with the real inharmonic partials
 *   handpan, piano: additive partials (handpan 1:2:3 with slow beating, piano with stretch + two-stage decay)
 *   zither: Karplus-Strong with pick-position comb, damping filter, fractional-delay tuning, detuned string pair
 *   alto sax: additive reed spectrum shaped by three formants, breath noise, vibrato, seamless integer-cycle loop
 *   drums: tuned membrane modes with an onset pitch drop plus stick and shell noise */
#include "synth.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SR ((double)MS_RATE)
#define TAU 6.283185307179586

static uint32_t rng_s = 1;
static void seed(uint32_t s) { rng_s = s * 2654435761u + 12345u; }
static float frand(void) { rng_s = rng_s * 1664525u + 1013904223u; return (float)(rng_s >> 8) * (1.0f / 8388608.0f) - 1.0f; }

static const int k_midi[MS_NOTES] = { 60, 62, 64, 65, 67, 69, 71, 72, 74, 76 };
static const int k_roots[MS_ROOTS] = { 60, 64, 67, 71, 74 };

int ms_midi(int inst, int note)
{
    if (note < 0) note = 0;
    if (note >= MS_NOTES) note = MS_NOTES - 1;
    return k_midi[note] - (inst == I_DRUMS ? 12 : 0);
}
float ms_hz(int midi) { return 440.0f * powf(2.0f, (float)(midi - 69) / 12.0f); }

/* playback gain per instrument, measured so that every instrument has a similar loudness (see report) */
static const float k_vol[I_COUNT] = { 0.30f, 0.46f, 0.34f, 0.34f, 0.34f, 0.40f, 0.40f, 0.40f, 0.40f };
float ms_play_vol(int inst) { return k_vol[inst]; }

/* ------------------------------------------------------------ helpers */
typedef struct { double ratio, amp, t60, beat; } Mode;       /* t60 in seconds at 261 Hz; beat = detuned twin (Hz), 0 = none */

static void add_modes(float *o, int n, double f0, const Mode *m, int nm, double pitch_exp)
{
    for (int k = 0; k < nm; k++) {
        double f = m[k].ratio * f0;
        if (f > 0.45 * SR) continue;
        double t60 = m[k].t60 * pow(261.6 / f0, pitch_exp);
        double dec = exp(-6.907755 / (t60 * SR));
        for (int twin = 0; twin < (m[k].beat != 0 ? 2 : 1); twin++) {
            double ff = f + (twin ? m[k].beat : 0.0), a = m[k].amp * (twin ? 0.7 : 1.0);
            double w = TAU * ff / SR, c = cos(w), s = sin(w), x = 0, y = 1.0, env = a;   /* x = sin, y = cos */
            for (int i = 0; i < n; i++) {
                o[i] += (float)(x * env);
                double nx = x * c + y * s, ny = y * c - x * s;
                x = nx; y = ny; env *= dec;
                if (env < 1e-6) break;
            }
        }
    }
}

static void add_click(float *o, int n, double amp, int len, double lp)
{
    double st = 0;
    for (int i = 0; i < len && i < n; i++) {
        double e = 1.0 - (double)i / len;
        st += lp * (frand() - st);
        o[i] += (float)(st * amp * e * e);
    }
}

static void normalise(float *o, int n, float peak)
{
    double mean = 0; for (int i = 0; i < n; i++) mean += o[i]; mean /= n;
    float mx = 1e-9f;
    for (int i = 0; i < n; i++) { o[i] -= (float)mean; if (fabsf(o[i]) > mx) mx = fabsf(o[i]); }
    float k = peak / mx;
    for (int i = 0; i < n; i++) o[i] *= k;
}

static int16_t *to_pcm(float *o, int n, int fade)
{
    int16_t *p = malloc(sizeof(int16_t) * (size_t)n);
    if (!p) return NULL;
    for (int i = 0; i < n; i++) {
        float g = (fade > 0 && i > n - fade) ? (float)(n - i) / (float)fade : 1.0f;
        float v = o[i] * g * 32000.0f;
        p[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : lrintf(v));
    }
    return p;
}

/* ------------------------------------------------------------ models */
static void bars(float *o, int n, int inst, double f0)
{
    switch (inst) {
    case I_XYLO: {
        Mode m[] = { { 1, 1.0, 1.5, 0 }, { 3.92, 0.55, 0.45, 0 }, { 9.2, 0.28, 0.14, 0 } };
        add_modes(o, n, f0, m, 3, 0.6); add_click(o, n, 0.55, 90, 0.7); break; }
    case I_MARIMBA: {
        Mode m[] = { { 1, 1.0, 2.0, 0 }, { 3.99, 0.30, 0.45, 0 }, { 9.9, 0.10, 0.16, 0 }, { 1, 0.55, 3.2, 1.1 } };  /* last: tube resonator */
        add_modes(o, n, f0, m, 4, 0.5); add_click(o, n, 0.30, 140, 0.18); break; }
    case I_KALIMBA: {
        Mode m[] = { { 1, 1.0, 2.4, 1.4 }, { 6.27, 0.16, 0.5, 0 }, { 17.55, 0.04, 0.14, 0 } };
        add_modes(o, n, f0, m, 3, 0.5); add_click(o, n, 0.30, 70, 0.35); break; }
    default: {                                                                    /* tubular bells */
        Mode m[] = { { 0.62, 0.22, 2.2, 0 }, { 1.0, 0.55, 2.6, 0.9 }, { 2.0, 1.0, 2.6, 0 }, { 2.99, 0.80, 2.0, 0 }, { 4.17, 0.50, 1.2, 0 }, { 5.5, 0.25, 0.7, 0 } };
        add_modes(o, n, f0, m, 6, 0.35); add_click(o, n, 0.30, 60, 0.85); break; }
    }
}

static void handpan(float *o, int n, double f0)
{
    Mode m[] = { { 1, 1.0, 2.6, 0.8 }, { 2, 0.55, 1.9, 1.5 }, { 3, 0.24, 1.2, 1.1 } };
    add_modes(o, n, f0, m, 3, 0.4);
    add_click(o, n, 0.22, 300, 0.12);                  /* soft hand strike: low-passed thump */
}

static void piano(float *o, int n, double f0, int seedv)
{
    seed((uint32_t)seedv);
    const double B = 0.00035;
    for (int h = 1; h <= 18; h++) {
        double f = h * f0 * sqrt(1.0 + B * h * h);
        if (f > 9000.0) break;
        double a = fabs(sin(3.14159265 * h / 7.0)) / pow(h, 0.75);     /* hammer strikes at 1/7 of the string */
        double t1 = 1.6 * pow(261.6 / f0, 0.5) / (0.6 + 0.35 * h), t2 = t1 * 3.5;
        for (int s = 0; s < 2; s++) {                                 /* two slightly detuned strings: beating + after-sound */
            double ff = f * (1.0 + (s ? 0.0006 : -0.0004));
            double w = TAU * ff / SR, c = cos(w), sn = sin(w), x = 0, y = 1;
            double d1 = exp(-6.9078 / (t1 * SR)), d2 = exp(-6.9078 / (t2 * SR)), e1 = 0.75 * a, e2 = 0.25 * a;
            for (int i = 0; i < n; i++) {
                o[i] += (float)(x * (e1 + e2));
                double nx = x * c + y * sn, ny = y * c - x * sn; x = nx; y = ny; e1 *= d1; e2 *= d2;
            }
        }
    }
    add_click(o, n, 0.35, 120, 0.2);                                   /* hammer thump */
}

static int zither(float *o, int n, double f0, int seedv)
{
    seed((uint32_t)seedv);
    double s = 0.42, D = SR / f0;
    for (int string = 0; string < 2; string++) {
        double Df = D / (1.0 + (string ? 0.0008 : -0.0008));
        int N = (int)floor(Df - s - 0.5);
        double w0 = TAU / Df, pdl = atan2(s * sin(w0), (1.0 - s) + s * cos(w0)) / w0;    /* exact phase delay of the damping filter at f0 */
        double want = Df - N - pdl, alo = -0.95, ahi = 0.95, a = 0;                       /* bisect the allpass coefficient for the rest */
        for (int it = 0; it < 40; it++) {
            a = 0.5 * (alo + ahi);
            double arg = atan2(-sin(w0), a + cos(w0)) - atan2(-a * sin(w0), 1.0 + a * cos(w0)), pd = -arg / w0;
            if (pd > want) alo = a; else ahi = a;                                          /* larger a -> smaller delay */
        }
        float *ring = malloc(sizeof(float) * (size_t)N);
        if (!ring) return -1;
        float lp = 0, mean = 0;
        for (int i = 0; i < N; i++) { lp += 0.8f * (frand() - lp); ring[i] = lp; }
        int pp = (int)(0.16 * N); if (pp < 1) pp = 1;                      /* pick position comb */
        float *tmp = malloc(sizeof(float) * (size_t)N);
        if (!tmp) { free(ring); return -1; }
        for (int i = 0; i < N; i++) {                                    /* plucked triangle + pick-position-combed noise */
            double tri = i < pp ? (double)i / pp : (double)(N - i) / (double)(N - pp);
            tmp[i] = (float)(1.3 * tri + 0.45 * (ring[i] - ring[(i + N - pp) % N])); mean += tmp[i];
        }
        mean /= (float)N;
        for (int i = 0; i < N; i++) ring[i] = tmp[i] - mean;
        free(tmp);
        double t60 = 3.4 * pow(261.6 / f0, 0.45), g = pow(10.0, -3.0 / (t60 * f0));
        double px = 0, pv = 0, pw = 0; int idx = 0;
        for (int i = 0; i < n; i++) {
            double x = ring[idx];
            double v = (1.0 - s) * x + s * px; px = x;
            double w = a * v + pv - a * pw; pv = v; pw = w;
            ring[idx] = (float)(w * g);
            o[i] += (float)x;
            if (++idx == N) idx = 0;
        }
        free(ring);
    }
    add_click(o, n, 0.25, 40, 0.6);
    return 0;
}

static void drum(float *o, int n, double f0, int seedv)
{
    seed((uint32_t)seedv);
    static const double ratio[5] = { 1.0, 1.59, 2.14, 2.30, 2.65 }, amp[5] = { 1.0, 0.55, 0.36, 0.30, 0.18 }, t60[5] = { 0.50, 0.28, 0.20, 0.18, 0.12 };
    for (int k = 0; k < 5; k++) {
        double f = ratio[k] * f0, dec = exp(-6.9078 / (t60[k] * SR)), env = amp[k], ph = 0;
        for (int i = 0; i < n; i++) {
            double t = (double)i / SR, drop = 1.0 + 0.10 * exp(-t / 0.018);        /* the head is tight right after the hit */
            ph += TAU * f * drop / SR;
            o[i] += (float)(sin(ph) * env);
            env *= dec;
            if (env < 1e-6) break;
        }
    }
    add_click(o, n, 0.35, 140, 0.5);                                              /* stick */
    float st = 0;                                                                 /* shell */
    for (int i = 0; i < 1400 && i < n; i++) { st += 0.12f * (frand() - st); o[i] += st * 0.5f * (1.0f - (float)i / 1400.0f); }
}

/* ---- alto sax: a looped sustain. loop = L frames = exactly 2 vibrato cycles and K carrier cycles, so it is seamless */
static double formant_gain(double f)
{
    static const double fc[3] = { 620, 1350, 2700 }, bw[3] = { 300, 420, 700 }, ga[3] = { 1.0, 0.75, 0.38 };
    double g = 0.10;
    for (int i = 0; i < 3; i++) { double d = (f - fc[i]) / (bw[i] * 0.5); g += ga[i] / (1.0 + d * d); }
    return g;
}

static int sax(MsSample *out, double f_nom, int seedv)
{
    seed((uint32_t)seedv);
    const int P = (int)(0.12 * SR), L = (int)(0.40 * SR), n = P + L;
    double Ls = (double)L / SR, fv = 2.0 / Ls;
    double K = floor(f_nom * Ls + 0.5), f0 = K / Ls;                 /* integer number of cycles in the loop */
    float *o = calloc((size_t)n, sizeof(float));
    if (!o) return -1;
    int nh = (int)floor(5500.0 / f0); if (nh > 28) nh = 28;
    double hamp[32];
    for (int h = 1; h <= nh; h++) hamp[h] = formant_gain(h * f0) * exp(-h / 22.0) / pow(h, 0.85);
    const double depth = 0.006;                                      /* +-0.6 % vibrato */
    for (int i = 0; i < n; i++) {
        double t = (double)i / SR;
        double ph = f0 * (t + depth / (TAU * fv) * (1.0 - cos(TAU * fv * t)) * 1.0) * 1.0;
        /* the vibrato integral above has amplitude depth/(2 pi fv): derivative = f0 (1 + depth sin(2 pi fv t)) */
        double trem = 1.0 + 0.05 * sin(TAU * fv * t + 0.6);
        double s = 0;
        for (int h = 1; h <= nh; h++) s += hamp[h] * sin(TAU * h * ph + 0.3 * h);
        o[i] = (float)(s * trem);
    }
    /* breath: sum of sines on exact multiples of fv/2 under the same formant envelope: exactly periodic */
    double df = 1.0 / Ls;
    for (int b = 0; b < 56; b++) {
        double fb = 300.0 + b * 85.0, fbq = floor(fb / df + 0.5) * df, ph0 = TAU * (frand() * 0.5 + 0.5), a = 0.0032 * formant_gain(fbq);
        for (int i = 0; i < n; i++) o[i] += (float)(a * sin(TAU * fbq * (double)i / SR + ph0));
    }
    /* soft ~40 ms attack with a small reed "spit" overshoot; the loop starts after it */
    int A = (int)(0.040 * SR);
    for (int i = 0; i < A; i++) { double u = (double)i / A; double e = u * u * (3 - 2 * u); o[i] *= (float)e; }
    normalise(o, n, 0.72f);
    out->pcm = to_pcm(o, n, 0);
    free(o);
    if (!out->pcm) return -1;
    out->frames = n; out->rate = MS_RATE; out->loop_start = P; out->loop_end = P + L; out->root_hz = (float)f0;
    return 0;
}

/* ------------------------------------------------------------ drivers */
int ms_synth_instrument(int inst, MsSet *set)
{
    memset(set, 0, sizeof *set);
    static const double len[I_COUNT] = { 0, 1.1, 2.3, 2.3, 2.2, 2.3, 2.4, 1.3, 2.4 };
    static const float peak[I_COUNT] = { 0.72f, 0.90f, 0.90f, 0.90f, 0.90f, 0.90f, 0.85f, 0.90f, 0.88f };
    for (int r = 0; r < MS_ROOTS; r++) {
        int midi = k_roots[r] - (inst == I_DRUMS ? 12 : 0);
        double f0 = ms_hz(midi);
        MsSample *s = &set->s[r];
        s->midi = midi;
        if (inst == I_SAX) { if (sax(s, f0, 100 + r)) return -1; continue; }
        int n = (int)(len[inst] * SR);
        float *o = calloc((size_t)n, sizeof(float));
        if (!o) return -1;
        switch (inst) {
        case I_DRUMS:   drum(o, n, f0, 7 + r); break;
        case I_HANDPAN: handpan(o, n, f0); break;
        case I_PIANO:   piano(o, n, f0, 3 + r); break;
        case I_ZITHER:  if (zither(o, n, f0, 11 + r)) { free(o); return -1; } break;
        default:        bars(o, n, inst, f0); break;
        }
        normalise(o, n, peak[inst]);
        s->pcm = to_pcm(o, n, (int)(0.35 * SR));
        free(o);
        if (!s->pcm) return -1;
        s->frames = n; s->rate = MS_RATE; s->loop_start = s->loop_end = 0; s->root_hz = (float)f0;
    }
    return 0;
}

void ms_synth_free(MsSet *set)
{
    for (int r = 0; r < MS_ROOTS; r++) { free(set->s[r].pcm); set->s[r].pcm = NULL; }
}

const MsSample *ms_pick(const MsSet *set, int inst, int note, float *pitch)
{
    int midi = ms_midi(inst, note), best = 0, bd = 1000;
    for (int r = 0; r < MS_ROOTS; r++) {
        int d = abs(set->s[r].midi - midi);
        if (d <= bd) { bd = d; best = r; }                     /* ties: the higher root (pitching down keeps the timbre) */
    }
    if (pitch) *pitch = ms_hz(midi) / set->s[best].root_hz;
    return &set->s[best];
}

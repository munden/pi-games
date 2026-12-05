/* snd_inst.c - T6: the instruments of the music, synthesised once in init: a drum kit, two basses, rhythm guitars (palm-muted and
 * open power chords through distortion and a cabinet filter), two sustained leads, pads, a pluck and the stab and bell used by
 * the stings.  Pitched instruments are recorded at one to three pitches ("zones") and resampled by the sequencer.
 * Looped instruments (lead, pad) are built additively so that every partial has a whole number of cycles in the loop: no click,
 * a gentle beating between the detuned partials, and no filter state to settle. */
#include "snd_synth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define R SND_RATE

static float midi_hz(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }
static float hz_midi(float f) { return 69.0f + 12.0f * log2f(f / 440.0f); }
static float rms_of(const float *b, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)b[i] * b[i]; return (float)sqrt(s / (n > 0 ? n : 1)); }

static float *noise_f(int slot, int n, float hp, float lp)
{
    float *b = snd_noise(slot, n);
    SndBq h, l; snd_bq_hp(&h, hp, 0.7f); snd_bq_lp(&l, lp, 0.7f);
    for (int i = 0; i < n; i++) { float v = b[i]; if (hp > 0) v = snd_bq_run(&h, v); if (lp > 0) v = snd_bq_run(&l, v); b[i] = v; }
    float r = rms_of(b, n); if (r > 1e-9f) for (int i = 0; i < n; i++) b[i] /= r;
    return b;
}

/* b[i] += amp * sin(w*i + ph) by a rotating phasor (cheap; double state keeps long runs exact enough for loops) */
static void add_partial(float *b, int n, double w, float amp, double ph)
{
    double c = cos(w), sn = sin(w), x = sin(ph), y = cos(ph);
    for (int i = 0; i < n; i++) {
        b[i] += amp * (float)x;
        double nx = x * c + y * sn; y = y * c - x * sn; x = nx;
    }
}

/* polyBLEP sawtooth: phase 0..1, dt = f / rate */
static inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static inline float saw_bl(float ph, float dt) { return 2.0f * ph - 1.0f - blep(ph, dt); }
static inline float pulse_bl(float ph, float dt, float w)
{
    float p2 = ph + w; if (p2 >= 1.0f) p2 -= 1.0f;
    return saw_bl(ph, dt) - saw_bl(p2, dt);
}

/* ================================================================== drums */
static void make_drums(void)
{
    int n; float *b, *nz;
    /* kick: a sine dropping from ~210 to 46 Hz, a click, driven for weight */
    n = (int)(0.42f * R); b = snd_scratch(0, n); nz = noise_f(1, n, 2500, 9000);
    float ph = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, f = 46.0f + 175.0f * expf(-t * 34.0f);
        ph += PG_TAU * f / R;
        b[i] = tanhf((sinf(ph) * expf(-t * 8.5f) * 1.2f + nz[i] * expf(-t * 380.0f) * 0.30f) * 1.9f);
    }
    for (int i = 0; i < 80; i++) b[n - 1 - i] *= (float)i / 80.0f;
    snd.kick = snd_commit("kick", b, n, 0, 0.9f, 0, 0);

    /* snare: a 190 Hz body, a noise band 1..9 kHz, a rim crack */
    n = (int)(0.34f * R); b = snd_scratch(0, n); nz = noise_f(1, n, 1100, 9500);
    for (int i = 0; i < n; i++) {
        float t = (float)i / R;
        float body = sinf(PG_TAU * (175.0f + 40.0f * expf(-t * 40.0f)) * t) * expf(-t * 26.0f) * 0.75f + sinf(PG_TAU * 330.0f * t) * expf(-t * 40.0f) * 0.25f;
        b[i] = tanhf((body + nz[i] * expf(-t * 17.0f) * 0.85f + nz[(i * 3) % n] * expf(-t * 150.0f) * 0.4f) * 1.4f);
    }
    for (int i = 0; i < 100; i++) b[n - 1 - i] *= (float)i / 100.0f;
    snd.snare = snd_commit("snare", b, n, 0, 0.85f, 0, 0);

    /* clap: four quick noise bursts then a tail */
    n = (int)(0.32f * R); b = snd_scratch(0, n); nz = noise_f(1, n, 900, 4200);
    static const float ct[4] = { 0.0f, 0.011f, 0.022f, 0.034f };
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, e = expf(-(t - ct[3]) * 20.0f) * (t >= ct[3] ? 1.0f : 0.0f);
        for (int k = 0; k < 3; k++) if (t >= ct[k] && t < ct[k + 1]) e += expf(-(t - ct[k]) * 260.0f);
        b[i] = nz[i] * e * 0.8f;
    }
    for (int i = 0; i < 100; i++) b[n - 1 - i] *= (float)i / 100.0f;
    snd.clap = snd_commit("clap", b, n, 0, 0.8f, 0, 0);

    /* hats: six detuned squares (metal) plus noise, high-passed */
    for (int open = 0; open < 2; open++) {
        n = (int)((open ? 0.42f : 0.075f) * R); b = snd_scratch(0, n); nz = noise_f(1, n, 5500, 11000);
        static const float hf[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
        for (int i = 0; i < n; i++) {
            float t = (float)i / R, m = 0;
            for (int k = 0; k < 6; k++) m += (fmodf(t * hf[k] * 6.0f, 1.0f) < 0.5f) ? 1.0f : -1.0f;
            float e = open ? (expf(-t * 7.0f) * 0.8f + expf(-t * 60.0f) * 0.5f) : expf(-t * 62.0f);
            b[i] = (m * 0.10f + nz[i] * 0.6f) * e;
        }
        SndBq hp; snd_bq_hp(&hp, 5200, 0.8f);
        for (int i = 0; i < n; i++) b[i] = snd_bq_run(&hp, b[i]);
        for (int i = 0; i < 60 && i < n; i++) b[n - 1 - i] *= (float)i / 60.0f;
        snd.hat_c = open ? snd.hat_c : snd_commit("hat_c", b, n, 0, 0.55f, 0, 0);
        snd.hat_o = open ? snd_commit("hat_o", b, n, 0, 0.55f, 0, 0) : snd.hat_o;
    }

    /* crash: noise and a shimmer of inharmonic partials */
    n = (int)(1.9f * R); b = snd_scratch(0, n); nz = noise_f(1, n, 2800, 11000);
    snd_seed(555);
    for (int k = 0; k < 14; k++) {
        float f = 2800.0f + 6500.0f * snd_rand01(), d = 1.4f + 2.2f * snd_rand01();
        for (int i = 0; i < n; i++) { float t = (float)i / R, e = expf(-d * t); if (e < 0.003f) break; b[i] += 0.07f * e * sinf(PG_TAU * f * t + 6.0f * snd_rand01()); }
    }
    for (int i = 0; i < n; i++) { float t = (float)i / R; b[i] += nz[i] * 0.55f * fminf(t / 0.004f, 1.0f) * (expf(-t * 2.3f) * 0.8f + expf(-t * 18.0f) * 0.6f); }
    for (int i = 0; i < 2000; i++) b[n - 1 - i] *= (float)i / 2000.0f;
    snd.crash = snd_commit("crash", b, n, 0, 0.55f, 0, 0);

    /* tom */
    n = (int)(0.5f * R); b = snd_scratch(0, n); nz = noise_f(1, n, 1500, 7000); ph = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / R, f = 100.0f + 70.0f * expf(-t * 16.0f);
        ph += PG_TAU * f / R;
        b[i] = tanhf((sinf(ph) * expf(-t * 7.5f) + nz[i] * expf(-t * 220.0f) * 0.3f) * 1.4f);
    }
    for (int i = 0; i < 100; i++) b[n - 1 - i] *= (float)i / 100.0f;
    snd.tom = snd_commit("tom", b, n, 0, 0.85f, 0, 0);
}

/* ================================================================== basses */
static void make_basses(void)
{
    static const float zm[2] = { 31.0f, 40.0f };                  /* G1, E2 */
    for (int style = 0; style < 2; style++)
        for (int z = 0; z < 2; z++) {
            float f = midi_hz(zm[z]);
            int n = (int)((style ? 0.40f : 0.62f) * R);
            float *b = snd_scratch(0, n);
            float ph1 = 0, ph2 = 0, ph3 = 0, dt = f / R;
            SndBq lp;
            for (int i = 0; i < n; i++) {
                float t = (float)i / R;
                if ((i & 15) == 0) SND_RETUNE(lp, snd_bq_lp(&lp, style ? 450.0f + 2800.0f * expf(-t * 22.0f) : 330.0f + 2300.0f * expf(-t * 15.0f), style ? 2.2f : 1.4f));
                float o = style ? pulse_bl(ph1, dt, 0.42f) * 0.8f + saw_bl(ph2, dt * 1.004f) * 0.4f
                                : saw_bl(ph1, dt) * 0.7f + saw_bl(ph2, dt * 0.997f) * 0.5f;
                float sub = sinf(PG_TAU * ph3) * 0.85f;                  /* sine an octave below */
                float v = snd_bq_run(&lp, o) + sub;
                float env = fminf(t / 0.004f, 1.0f) * expf(-t * (style ? 6.0f : 3.6f));
                b[i] = tanhf(v * env * 1.5f);
                ph1 += dt; if (ph1 >= 1) ph1 -= 1; ph2 += dt * 1.001f; if (ph2 >= 1) ph2 -= 1; ph3 += dt * 0.5f; if (ph3 >= 1) ph3 -= 1;
            }
            for (int i = 0; i < 200; i++) b[n - 1 - i] *= (float)i / 200.0f;
            char nm[20]; snprintf(nm, sizeof nm, "bass%d_z%d", style, z);
            snd.bass[style].z[z] = snd_commit(nm, b, n, 0, 0.85f, 0, 0);
            snd.bass[style].base[z] = zm[z];
        }
    snd.bass[0].n = snd.bass[1].n = 2;
}

/* ================================================================== guitars */
static void make_guitars(void)
{
    static const float zm[2] = { 41.0f, 49.0f };                  /* F2, C#3: roots 38..53 are within 7 semitones of a zone */
    for (int style = 0; style < 2; style++)
        for (int pm = 0; pm < 2; pm++)
            for (int z = 0; z < 2; z++) {
                float f = midi_hz(zm[z]);
                int n = (int)((pm ? 0.24f : 1.05f) * R);
                float *b = snd_scratch(0, n), *nz = noise_f(1, n, 1500, 6000);
                static const float ratio[3] = { 1.0f, 1.49831f, 2.0f };
                float ph[6] = { 0 }, det[6] = { 0.9965f, 1.0035f, 0.9968f, 1.0032f, 0.9962f, 1.0038f };
                float amp[3] = { 1.0f, 0.8f, 0.55f };
                SndBq pre; snd_bq_hp(&pre, 70, 0.7f);
                for (int i = 0; i < n; i++) {
                    float t = (float)i / R, v = 0;
                    for (int k = 0; k < 6; k++) {
                        float fk = f * ratio[k >> 1] * det[k];
                        v += saw_bl(ph[k], fk / R) * amp[k >> 1];
                        ph[k] += fk / R; if (ph[k] >= 1) ph[k] -= 1;
                    }
                    v = snd_bq_run(&pre, v) * 0.22f;
                    float env = pm ? fminf(t / 0.002f, 1.0f) * expf(-t * 21.0f) : fminf(t / 0.003f, 1.0f) * (expf(-t * 2.6f) * 0.85f + 0.15f * expf(-t * 12.0f));
                    float drive = style ? 13.0f : 5.0f;
                    b[i] = tanhf(v * drive * (pm ? 1.0f : 0.8f + 0.2f * expf(-t * 3.0f))) * env + nz[i] * expf(-t * 150.0f) * 0.10f;
                }
                /* cabinet: roll off the fizz, a presence bump, a thud of low mids */
                SndBq lp, pk, lo; snd_bq_lp(&lp, style ? 3600.0f : 5000.0f, 0.7f); snd_bq_peak(&pk, style ? 1500.0f : 2100.0f, 0.9f, 5.0f);
                snd_bq_peak(&lo, 160.0f, 0.8f, style ? 5.0f : 2.0f);
                SndBq mute; snd_bq_lp(&mute, 1500, 0.7f);
                for (int i = 0; i < n; i++) {
                    float v = snd_bq_run(&lo, snd_bq_run(&pk, snd_bq_run(&lp, b[i])));
                    if (pm) v = snd_bq_run(&mute, v) * 0.7f + v * 0.3f;
                    b[i] = v;
                }
                for (int i = 0; i < 240; i++) b[n - 1 - i] *= (float)i / 240.0f;
                char nm[24]; snprintf(nm, sizeof nm, "gtr%d_%s_z%d", style, pm ? "pm" : "op", z);
                SndInst *ins = pm ? &snd.gtr_pm[style] : &snd.gtr_op[style];
                ins->z[z] = snd_commit(nm, b, n, 0, 0.8f, 0, 0);
                ins->base[z] = zm[z]; ins->n = 2;
            }
}

/* ================================================================== leads, pads, pluck, stab, bell */
static void make_leads(void)
{
    /* loop length 4800 frames (0.2 s): partials at multiples of 5 Hz repeat exactly */
    const int LP = 4800, ATT = 2400;
    static const float fz[3] = { 295.0f, 440.0f, 660.0f };
    for (int style = 0; style < 2; style++)
        for (int z = 0; z < 3; z++) {
            int n = ATT + LP;
            float *b = snd_scratch(0, n);
            static const float dtn[3] = { -5.0f, 0.0f, 5.0f };
            for (int k = 0; k < 3; k++) {
                float f = fz[z] + dtn[k];
                for (int hh = 1; hh * f < 10500.0f; hh++) {
                    float fh = f * (float)hh;
                    float a;
                    if (style == 0) a = 1.0f / (float)hh * (1.0f + 1.2f * expf(-powf((fh - 1700.0f) / 700.0f, 2.0f)));          /* guitar-like: saw with a vocal bump */
                    else a = (hh & 1) ? 1.0f / (float)hh * (1.0f + 0.6f * expf(-powf((fh - 2400.0f) / 900.0f, 2.0f))) : 0.06f / (float)hh;   /* hollow synth lead */
                    a *= expf(-powf(fh / 7500.0f, 2.0f));
                    add_partial(b, n, (double)PG_TAU * fh / R, a * (k == 1 ? 1.0f : 0.7f), 0.7 * hh * (k + 1));
                }
            }
            float pk = 0; for (int i = 0; i < n; i++) if (fabsf(b[i]) > pk) pk = fabsf(b[i]);
            for (int i = 0; i < n; i++) {
                float v = b[i] / (pk + 1e-9f);
                b[i] = tanhf(v * (style ? 1.7f : 3.2f));
                if (i < ATT) b[i] *= fminf((float)i / 160.0f, 1.0f) * (1.0f + 0.25f * expf(-(float)i / 900.0f));      /* pick: a small overshoot at the attack */
            }
            char nm[20]; snprintf(nm, sizeof nm, "lead%d_z%d", style, z);
            snd.lead[style].z[z] = snd_commit(nm, b, n, 0, 0.8f, ATT, n);
            snd.lead[style].base[z] = hz_midi(fz[z]);
        }
    snd.lead[0].n = snd.lead[1].n = 3;
}

static void make_pads(void)
{
    /* 2 s loop: partials at multiples of 0.5 Hz.  Root 147 Hz (D3); minor / major third and fifth, octave on top; slow attack. */
    const int LP = 2 * R, ATT = 9000;
    for (int q = 0; q < 2; q++) {
        int n = ATT + LP;
        float *b = snd_scratch(0, n);
        float tones[4] = { 147.0f, q ? 185.0f : 175.0f, 220.5f, 294.0f };
        float tg[4] = { 1.0f, 0.75f, 0.85f, 0.55f };
        for (int c = 0; c < 4; c++)
            for (int d = -1; d <= 1; d++) {
                float f = tones[c] + 0.5f * (float)d;
                for (int hh = 1; hh * f < 9000.0f; hh++) {
                    float fh = f * (float)hh, a = tg[c] / (float)hh * expf(-powf(fh / 2200.0f, 2.0f)) * (d == 0 ? 1.0f : 0.6f);
                    if (a < 0.002f) continue;
                    add_partial(b, n, (double)PG_TAU * fh / R, a, 1.3 * (hh + c * 3 + d));
                }
            }
        for (int i = 0; i < ATT; i++) { float k = (float)i / ATT; b[i] *= k * k * (3 - 2 * k); }
        snd.pad[q].z[0] = snd_commit(q ? "pad_maj" : "pad_min", b, n, 0.20f, 0.9f, ATT, n);
        snd.pad[q].base[0] = hz_midi(147.0f); snd.pad[q].n = 1;
    }
}

static void softclip_buf(float *b, int n, float drive) { float k = 1.0f / tanhf(drive); for (int i = 0; i < n; i++) b[i] = tanhf(b[i] * drive) * k; }
static void make_pluck_stab_bell(void)
{
    /* pluck: saw + pulse through a closing filter; zones A3, A4, A5 */
    static const float pm[3] = { 57.0f, 69.0f, 81.0f };
    for (int z = 0; z < 3; z++) {
        float f = midi_hz(pm[z]);
        int n = (int)(0.42f * R);
        float *b = snd_scratch(0, n);
        float p1 = 0, p2 = 0, dt = f / R; SndBq lp;
        for (int i = 0; i < n; i++) {
            float t = (float)i / R;
            if ((i & 7) == 0) SND_RETUNE(lp, snd_bq_lp(&lp, 900.0f + 6000.0f * expf(-t * 22.0f), 1.8f));
            float o = saw_bl(p1, dt) * 0.6f + pulse_bl(p2, dt * 1.003f, 0.35f) * 0.5f;
            b[i] = snd_bq_run(&lp, o) * fminf(t / 0.002f, 1.0f) * expf(-t * 9.0f);
            p1 += dt; if (p1 >= 1) p1 -= 1; p2 += dt * 1.003f; if (p2 >= 1) p2 -= 1;
        }
        for (int i = 0; i < 200; i++) b[n - 1 - i] *= (float)i / 200.0f;
        char nm[16]; snprintf(nm, sizeof nm, "pluck_z%d", z);
        snd.pluck.z[z] = snd_commit(nm, b, n, 0, 0.8f, 0, 0); snd.pluck.base[z] = pm[z];
    }
    snd.pluck.n = 3;

    /* stab: a bright saw chord-ish stack, filter closing; zones A3, A4 */
    static const float sm[2] = { 57.0f, 69.0f };
    for (int z = 0; z < 2; z++) {
        float f = midi_hz(sm[z]);
        int n = (int)(0.55f * R);
        float *b = snd_scratch(0, n);
        float p[4] = { 0 }, dt[4] = { f * 0.996f / R, f * 1.004f / R, f * 2.0f / R, f * 1.5f / R }; SndBq lp;
        static const float ga[4] = { 0.7f, 0.7f, 0.35f, 0.3f };
        for (int i = 0; i < n; i++) {
            float t = (float)i / R, o = 0;
            if ((i & 7) == 0) SND_RETUNE(lp, snd_bq_lp(&lp, 1400.0f + 6500.0f * expf(-t * 12.0f), 1.2f));
            for (int k = 0; k < 4; k++) { o += saw_bl(p[k], dt[k]) * ga[k]; p[k] += dt[k]; if (p[k] >= 1) p[k] -= 1; }
            b[i] = snd_bq_run(&lp, o) * fminf(t / 0.003f, 1.0f) * (expf(-t * 4.8f) * 0.8f + 0.2f * expf(-t * 22.0f));
        }
        for (int i = 0; i < 300; i++) b[n - 1 - i] *= (float)i / 300.0f;
        char nm[16]; snprintf(nm, sizeof nm, "stab_z%d", z);
        softclip_buf(b, n, 2.4f); snd.stab.z[z] = snd_commit(nm, b, n, 0, 0.95f, 0, 0); snd.stab.base[z] = sm[z];
    }
    snd.stab.n = 2;

    /* bell: two operator FM, a bright strike that mellows; zones A4, A5 */
    for (int z = 0; z < 2; z++) {
        float f = midi_hz(69.0f + 12.0f * (float)z);
        int n = (int)(1.3f * R);
        float *b = snd_scratch(0, n);
        for (int i = 0; i < n; i++) {
            float t = (float)i / R, idx = 3.2f * expf(-t * 5.0f) + 0.25f;
            float m = sinf(PG_TAU * f * 3.5f * t) * idx;
            b[i] = (sinf(PG_TAU * f * t + m) * expf(-t * 2.6f) + 0.25f * sinf(PG_TAU * f * 2.0f * t + 0.5f * m) * expf(-t * 4.0f)) * fminf(t / 0.002f, 1.0f);
        }
        for (int i = 0; i < 400; i++) b[n - 1 - i] *= (float)i / 400.0f;
        char nm[16]; snprintf(nm, sizeof nm, "bell_z%d", z);
        snd.bell.z[z] = snd_commit(nm, b, n, 0, 0.9f, 0, 0); snd.bell.base[z] = 69.0f + 12.0f * (float)z;
    }
    snd.bell.n = 2;
}

int snd_synth_music(void)
{
    make_drums();
    make_basses();
    make_guitars();
    make_leads();
    make_pads();
    make_pluck_stab_bell();
    return 0;
}

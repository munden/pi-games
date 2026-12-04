/* pg_audio.c - tiny synthesiser + mixer.
 *
 * One SDL audio device (48 kHz, S16, stereo) is opened at start and streams silence for the whole
 * run, so the HDMI sink never has to wake up for the first sound. Voices are generated live:
 * sine / triangle / inharmonic bell / low-passed noise, each with a short attack and a smooth
 * decay (no clicks). The sum is scaled by a child-safe master volume and soft-limited.
 * If the device cannot be opened every call is a silent no-op.
 */
#include "pg_internal.h"

#include <math.h>
#include <string.h>

#define RATE        48000
#define MAX_VOICES  24
#define BLOCK       64

typedef struct {
    bool     active;
    PG_Wave  wave;
    float    f0, f1, f;
    float    dur, t, delay, attack;
    float    vol;
    float    ph1, ph2, ph3;
    float    lp;
    uint32_t rng, serial;
    int      bus;
    float    fade, dfade;                /* 1 normally; pg_bus_stop ramps it to 0 */
} Voice;

/* sample voices: game-made PCM, resampled with linear interpolation, 16.16-style position in a double-free way */
#define MAX_SVOICES 24
typedef struct {
    bool     active;
    const int16_t *pcm;
    uint32_t frames, loop_a, loop_b;
    uint64_t pos, step;                  /* 32.32 fixed point, in source frames */
    float    gain, vol, target;          /* gain: attack/release ramp 0..1; vol slides to target */
    float    dgain;                      /* per output frame; negative while releasing */
    int      handle, bus;
    double   unit;                       /* step at pitch 1 */
    uint64_t tstep;                      /* pitch target: step glides to it */
} SVoice;
static SVoice svoices[MAX_SVOICES];
static int    shandle_ctr;

static SDL_AudioDeviceID dev;
static Voice    voices[MAX_VOICES];
static float    master = 0.5f;
static uint32_t serial_ctr;
static int      cur_bus;
static float    bus_gain[2] = { 1, 1 }, bus_target[2] = { 1, 1 };

static inline float fast_tanh(float x)
{
    if (x > 3.0f) x = 3.0f; else if (x < -3.0f) x = -3.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static void audio_cb(void *ud, Uint8 *stream, int len)
{
    (void)ud;
    int16_t *out = (int16_t *)stream;
    int frames = len / 4;
    for (int base = 0; base < frames; base += BLOCK) {
        int n = frames - base < BLOCK ? frames - base : BLOCK;
        float mix[BLOCK];
        memset(mix, 0, sizeof mix);
        for (int b = 0; b < 2; b++) bus_gain[b] += (bus_target[b] - bus_gain[b]) * 0.02f;
        for (int vi = 0; vi < MAX_VOICES; vi++) {
            Voice *v = &voices[vi];
            if (!v->active) continue;
            float p = v->t / v->dur; p = p < 0 ? 0 : p > 1 ? 1 : p;
            v->f = v->f0 * powf(v->f1 / v->f0, p);
            float inc = v->f / RATE;
            float lpa = 0;
            if (v->wave == PG_WAVE_NOISE) { lpa = 6.2831853f * v->f / RATE; if (lpa > 0.95f) lpa = 0.95f; }
            for (int i = 0; i < n; i++) {
                if (v->delay > 0) { v->delay -= 1.0f / RATE; continue; }
                float e;
                if (v->t < v->attack) e = v->t / v->attack;
                else { e = 1.0f - (v->t - v->attack) / (v->dur - v->attack); if (e < 0) e = 0; e *= e; }
                float s;
                switch (v->wave) {
                case PG_WAVE_SINE: s = sinf(6.2831853f * v->ph1); break;
                case PG_WAVE_TRI:  s = 4.0f * fabsf(v->ph1 - 0.5f) - 1.0f; break;
                case PG_WAVE_BELL:
                    s = sinf(6.2831853f * v->ph1) + 0.45f * sinf(6.2831853f * v->ph2) * e + 0.2f * sinf(6.2831853f * v->ph3) * e * e;
                    s *= 0.75f; break;
                case PG_WAVE_SAW:    s = (2.0f * v->ph1 - 1.0f) * 0.6f; break;
                case PG_WAVE_SQUARE: s = v->ph1 < 0.5f ? 0.5f : -0.5f; break;
                default: {
                    v->rng ^= v->rng << 13; v->rng ^= v->rng >> 17; v->rng ^= v->rng << 5;
                    float w = (float)(int32_t)v->rng * (1.0f / 2147483648.0f);
                    v->lp += lpa * (w - v->lp);
                    s = v->lp * 2.2f;
                }}
                mix[i] += s * e * v->vol * v->fade * bus_gain[v->bus];
                if (v->dfade > 0) { v->fade -= v->dfade; if (v->fade <= 0) { v->active = false; break; } }
                v->ph1 += inc; if (v->ph1 >= 1.0f) v->ph1 -= 1.0f;
                v->ph2 += inc * 2.76f; if (v->ph2 >= 1.0f) v->ph2 -= floorf(v->ph2);
                v->ph3 += inc * 5.40f; if (v->ph3 >= 1.0f) v->ph3 -= floorf(v->ph3);
                v->t += 1.0f / RATE;
                if (v->t >= v->dur) { v->active = false; break; }
            }
        }
        for (int vi = 0; vi < MAX_SVOICES; vi++) {
            SVoice *v = &svoices[vi];
            if (!v->active) continue;
            if (v->step != v->tstep) {                 /* glide about 90% of the way in 10 ms */
                int64_t d = (int64_t)(v->tstep - v->step);
                v->step = (d > -4096 && d < 4096) ? v->tstep : (uint64_t)((int64_t)v->step + d / 4);
            }
            for (int i = 0; i < n; i++) {
                uint32_t ip = (uint32_t)(v->pos >> 32);
                if (v->loop_b) { if (ip >= v->loop_b) { v->pos -= (uint64_t)(v->loop_b - v->loop_a) << 32; ip = (uint32_t)(v->pos >> 32); } }
                else if (ip + 1 >= v->frames) { v->active = false; break; }
                uint32_t ip1 = ip + 1;
                if (v->loop_b && ip1 >= v->loop_b) ip1 = v->loop_a;
                float fr = (float)(uint32_t)(v->pos & 0xFFFFFFFFu) * (1.0f / 4294967296.0f);
                float a = (float)v->pcm[ip], b = (float)v->pcm[ip1];
                v->vol += (v->target - v->vol) * 0.002f;
                mix[i] += (a + (b - a) * fr) * (1.0f / 32768.0f) * v->gain * v->vol * bus_gain[v->bus];
                v->gain += v->dgain;
                if (v->gain >= 1.0f) { v->gain = 1.0f; if (v->dgain > 0) v->dgain = 0; }
                if (v->gain <= 0.0f && v->dgain < 0) { v->active = false; break; }
                v->pos += v->step;
            }
        }
        for (int i = 0; i < n; i++) {
            float y = fast_tanh(mix[i] * master) * 0.85f;
            int16_t s16 = (int16_t)(y * 32767.0f);
            out[(base + i) * 2] = s16; out[(base + i) * 2 + 1] = s16;
        }
    }
}

void pg_audio_init(bool headless)
{
    (void)headless;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { pg_log("audio unavailable (%s): running silent", SDL_GetError()); return; }
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);     /* 0: SDL converts if the hardware differs */
    if (!dev) { pg_log("no audio device (%s): running silent", SDL_GetError()); return; }
    pg_log("audio=%s %dHz ch=%d buf=%d", SDL_GetCurrentAudioDriver(), have.freq, have.channels, have.samples);
    SDL_PauseAudioDevice(dev, 0);
}

void pg_audio_shutdown(void)
{
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; }
    memset(voices, 0, sizeof voices);
    memset(svoices, 0, sizeof svoices);
}

void pg_audio_samples_off(void)
{
    if (dev) SDL_LockAudioDevice(dev);
    memset(svoices, 0, sizeof svoices);
    if (dev) SDL_UnlockAudioDevice(dev);
}

int pg_sample_play(const PG_Sample *s, float pitch, float vol)
{
    if (!dev || !s || !s->pcm || s->frames < 2 || s->rate < 1000) return 0;
    pitch = pitch < 0.05f ? 0.05f : pitch > 16.0f ? 16.0f : pitch;
    vol = vol < 0 ? 0 : vol > 1 ? 1 : vol;
    SDL_LockAudioDevice(dev);
    int pick = 0, oldest = 0x7FFFFFFF;
    for (int i = 0; i < MAX_SVOICES; i++) {
        if (!svoices[i].active) { pick = i; break; }
        if (svoices[i].handle < oldest) { oldest = svoices[i].handle; pick = i; }
    }
    SVoice *v = &svoices[pick];
    memset(v, 0, sizeof *v);
    v->pcm = s->pcm; v->frames = (uint32_t)s->frames;
    if (s->loop_end > s->loop_start + 1 && s->loop_start >= 0 && s->loop_end < s->frames) { v->loop_a = (uint32_t)s->loop_start; v->loop_b = (uint32_t)s->loop_end; }
    v->unit = (double)s->rate / (double)RATE * 4294967296.0;
    v->step = (uint64_t)((double)pitch * v->unit);
    v->tstep = v->step; v->bus = cur_bus;
    v->vol = v->target = vol;
    v->dgain = 1.0f / (0.002f * RATE);                 /* 2 ms attack ramp: no click even if the PCM starts loud */
    if (++shandle_ctr <= 0) shandle_ctr = 1;
    v->handle = shandle_ctr;
    v->active = true;
    int h = v->handle;
    SDL_UnlockAudioDevice(dev);
    return h;
}

void pg_sample_stop(int handle, float release_ms)
{
    if (!dev || handle <= 0) return;
    release_ms = release_ms < 3 ? 3 : release_ms > 3000 ? 3000 : release_ms;
    SDL_LockAudioDevice(dev);
    for (int i = 0; i < MAX_SVOICES; i++)
        if (svoices[i].active && svoices[i].handle == handle) svoices[i].dgain = -1.0f / (release_ms * 0.001f * RATE);
    SDL_UnlockAudioDevice(dev);
}

void pg_sample_volume(int handle, float vol)
{
    if (!dev || handle <= 0) return;
    vol = vol < 0 ? 0 : vol > 1 ? 1 : vol;
    SDL_LockAudioDevice(dev);
    for (int i = 0; i < MAX_SVOICES; i++)
        if (svoices[i].active && svoices[i].handle == handle) svoices[i].target = vol;
    SDL_UnlockAudioDevice(dev);
}

void pg_sample_pitch(int handle, float pitch)
{
    if (!dev || handle <= 0) return;
    pitch = pitch < 0.05f ? 0.05f : pitch > 16.0f ? 16.0f : pitch;
    SDL_LockAudioDevice(dev);
    for (int i = 0; i < MAX_SVOICES; i++)
        if (svoices[i].active && svoices[i].handle == handle) svoices[i].tstep = (uint64_t)((double)pitch * svoices[i].unit);
    SDL_UnlockAudioDevice(dev);
}

void pg_audio_bus(int bus) { cur_bus = bus == PG_BUS_MUSIC ? PG_BUS_MUSIC : PG_BUS_SFX; }
void pg_bus_volume(int bus, float vol)
{
    if (bus < 0 || bus > 1) return;
    vol = vol < 0 ? 0 : vol > 1 ? 1 : vol;
    if (dev) SDL_LockAudioDevice(dev);
    bus_target[bus] = vol;
    if (dev) SDL_UnlockAudioDevice(dev);
}
void pg_bus_stop(int bus, float release_ms)
{
    if (!dev || bus < 0 || bus > 1) return;
    release_ms = release_ms < 3 ? 3 : release_ms > 3000 ? 3000 : release_ms;
    SDL_LockAudioDevice(dev);
    for (int i = 0; i < MAX_SVOICES; i++)
        if (svoices[i].active && svoices[i].bus == bus) svoices[i].dgain = -1.0f / (release_ms * 0.001f * RATE);
    for (int i = 0; i < MAX_VOICES; i++)
        if (voices[i].active && voices[i].bus == bus) {          /* shorten the tone so it ends within the release */
            Voice *v = &voices[i];
            if (v->delay > 0) { v->active = false; continue; }
            v->dfade = 1.0f / (release_ms * 0.001f * RATE);
        }
    SDL_UnlockAudioDevice(dev);
}

static void voice_start(PG_Wave w, float f0, float f1, float ms, float vol, float attack_ms, float delay_ms)
{
    if (!dev) return;
    f0 = f0 < 20 ? 20 : f0; f1 = f1 < 20 ? 20 : f1;
    ms = ms < 10 ? 10 : ms;
    vol = vol < 0 ? 0 : vol > 1 ? 1 : vol;
    SDL_LockAudioDevice(dev);
    int pick = -1; uint32_t oldest = 0xFFFFFFFFu;
    for (int i = 0; i < MAX_VOICES; i++) {
        if (!voices[i].active) { pick = i; break; }
        if (voices[i].serial < oldest) { oldest = voices[i].serial; pick = i; }
    }
    Voice *v = &voices[pick];
    memset(v, 0, sizeof *v);
    v->active = true; v->wave = w; v->f0 = f0; v->f1 = f1; v->f = f0;
    v->dur = ms / 1000.0f;
    v->attack = attack_ms / 1000.0f; if (v->attack > v->dur * 0.5f) v->attack = v->dur * 0.5f;
    if (v->attack < 0.002f) v->attack = 0.002f;
    v->delay = delay_ms / 1000.0f;
    v->bus = cur_bus; v->fade = 1.0f;
    v->vol = vol; v->rng = 0x1234567u + (++serial_ctr) * 2654435761u; v->serial = serial_ctr;
    SDL_UnlockAudioDevice(dev);
}

void pg_tone(PG_Wave wave, float f0, float f1, float ms, float vol) { voice_start(wave, f0, f1, ms, vol, 4.0f, 0.0f); }

float pg_note_hz(int step)
{
    static const int offs[5] = { 0, 2, 4, 7, 9 };
    int oct = step >= 0 ? step / 5 : -((-step + 4) / 5);
    int idx = step - oct * 5;
    return 261.6256f * powf(2.0f, (12.0f * (float)oct + (float)offs[idx]) / 12.0f);
}

void pg_audio_set_master(float v) { master = v < 0 ? 0 : v > 1 ? 1 : v; }

/* ---- presets: each has a minimum retrigger interval so 10 fingers cannot make a wall of noise */
enum { K_POP, K_BOING, K_THUD, K_TAP, K_WHOOSH, K_CHIME, K_SQUISH, K_SPARKLE, K_COUNT };
static uint32_t last_ms[K_COUNT];
static bool gate(int kind, uint32_t min_ms)
{
    uint32_t now = SDL_GetTicks();
    if (now - last_ms[kind] < min_ms) return false;
    last_ms[kind] = now;
    return true;
}

void pg_sfx_pop(float vol)
{
    if (!gate(K_POP, 25)) return;
    voice_start(PG_WAVE_NOISE, 3200, 700, 90, vol * 0.8f, 2, 0);
    voice_start(PG_WAVE_SINE, 560, 170, 80, vol * 0.5f, 2, 0);
}

void pg_sfx_boing(float vol, float pitch)
{
    if (!gate(K_BOING, 40)) return;
    voice_start(PG_WAVE_SINE, 170 * pitch, 520 * pitch, 150, vol * 0.55f, 4, 0);
    voice_start(PG_WAVE_TRI, 340 * pitch, 1040 * pitch, 130, vol * 0.10f, 4, 0);
}

void pg_sfx_thud(float vol)
{
    if (!gate(K_THUD, 50)) return;
    voice_start(PG_WAVE_SINE, 115, 52, 170, vol * 0.8f, 3, 0);
    voice_start(PG_WAVE_NOISE, 500, 120, 70, vol * 0.35f, 2, 0);
}

void pg_sfx_tap(float vol)
{
    if (!gate(K_TAP, 30)) return;
    voice_start(PG_WAVE_TRI, 880, 560, 45, vol * 0.35f, 2, 0);
    voice_start(PG_WAVE_NOISE, 2600, 1400, 25, vol * 0.18f, 1, 0);
}

void pg_sfx_whoosh(float vol)
{
    if (!gate(K_WHOOSH, 120)) return;
    voice_start(PG_WAVE_NOISE, 260, 2300, 420, vol * 0.5f, 140, 0);
}

void pg_sfx_chime(int step, float vol)
{
    if (!gate(K_CHIME, 20)) return;
    float f = pg_note_hz(step);
    voice_start(PG_WAVE_BELL, f, f, 1100, vol * 0.55f, 3, 0);
}

void pg_sfx_squish(float vol, float pitch)
{
    if (!gate(K_SQUISH, 60)) return;
    voice_start(PG_WAVE_SINE, 190 * pitch, 440 * pitch, 120, vol * 0.5f, 6, 0);
    voice_start(PG_WAVE_SINE, 380 * pitch, 880 * pitch, 90, vol * 0.12f, 6, 0);
}

void pg_sfx_sparkle(float vol)
{
    if (!gate(K_SPARKLE, 150)) return;
    for (int i = 0; i < 4; i++) {
        float f = pg_note_hz(7 + i * 2 + (i & 1));
        voice_start(PG_WAVE_BELL, f, f, 520, vol * 0.32f, 2, 55.0f * (float)i);
    }
}

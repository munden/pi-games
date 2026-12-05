/* roll-up: sound. Pickup chirps, animal voices, and an original bouncy loop that plays only while the ball rolls.
 * Everything is synthesised here; the music uses a mallet sample made in snd_init and the SDK's music bus.
 * Maintainer decision for this game: music plays while the child is rolling the ball and fades out a few seconds
 * after the ball comes to rest, so the child starts and stops it just by playing. */
#include "rollup.h"
#include <string.h>

/* ---------------------------------------------------------------- delayed tones */
typedef struct { int t, bus; PG_Wave w; float f0, f1, ms, vol; } Later;
static Later later[32];
static int   nlater;

static void tone_on(int bus, PG_Wave w, float f0, float f1, float ms, float vol)
{
    if (bus != PG_BUS_SFX) pg_audio_bus(bus);
    pg_tone(w, f0, f1, ms, vol);
    if (bus != PG_BUS_SFX) pg_audio_bus(PG_BUS_SFX);
}
static void later_bus(int ticks, int bus, PG_Wave w, float f0, float f1, float ms, float vol)
{
    if (nlater >= (int)(sizeof later / sizeof later[0])) return;          /* full: drop it, nothing depends on it */
    later[nlater++] = (Later){ ticks, bus, w, f0, f1, ms, vol };
}
void snd_later(int ticks, PG_Wave w, float f0, float f1, float ms, float vol) { later_bus(ticks, PG_BUS_SFX, w, f0, f1, ms, vol); }

/* ---------------------------------------------------------------- effects */
/* A pickup: a quick upward "bwip" that rings for a moment. Small things are high, big things low; all notes
 * are in C major pentatonic, so a stream of them over the music never clashes. */
void snd_pickup(int cls)
{
    int step = 11 - cls + pg_rand_int(-1, 1);
    if (step < 1) step = 1;
    if (step > 12) step = 12;
    float hz = pg_note_hz(step);
    float vol = 0.09f + 0.025f * (float)cls; if (vol > 0.3f) vol = 0.3f;
    pg_tone(PG_WAVE_TRI, hz * 0.7f, hz * 1.05f, 60.0f, vol * 0.75f);
    snd_later(2, PG_WAVE_BELL, hz * 1.05f, hz * 0.97f, 110.0f + 14.0f * (float)cls, vol);
    if (cls >= 5) pg_tone(PG_WAVE_SINE, hz * 0.5f, hz * 0.42f, 140.0f, vol * 0.5f);     /* big things get a little body */
}

void snd_animal(int cr)
{
    static int last_t[CR_COUNT];
    int now = (int)pg_ticks();
    if (cr <= CR_NONE || cr >= CR_COUNT || now - last_t[cr] < 24) return;
    last_t[cr] = now;
    switch (cr) {
    case CR_MOUSE:                                                     /* squeak squeak */
        pg_tone(PG_WAVE_TRI, 1150, 1500, 70, 0.10f); snd_later(6, PG_WAVE_TRI, 1250, 1600, 60, 0.08f); break;
    case CR_CHICK:                                                     /* cheep cheep */
        pg_tone(PG_WAVE_SINE, 1300, 1750, 80, 0.12f); snd_later(8, PG_WAVE_SINE, 1350, 1800, 80, 0.10f); break;
    case CR_PUPPY:                                                     /* yip yip */
        pg_tone(PG_WAVE_TRI, 720, 470, 90, 0.14f); pg_tone(PG_WAVE_SAW, 720, 470, 90, 0.05f);
        snd_later(9, PG_WAVE_TRI, 780, 500, 90, 0.12f); snd_later(9, PG_WAVE_SAW, 780, 500, 90, 0.04f); break;
    case CR_SHEEP:                                                     /* baa */
        pg_tone(PG_WAVE_TRI, 340, 300, 380, 0.13f); pg_tone(PG_WAVE_SAW, 342, 302, 380, 0.05f); break;
    case CR_COW:                                                       /* moo */
        pg_tone(PG_WAVE_TRI, 170, 128, 620, 0.16f); pg_tone(PG_WAVE_SAW, 170, 128, 620, 0.05f); break;
    case CR_ELEPHANT:                                                  /* a happy toot */
        pg_tone(PG_WAVE_SQUARE, 262, 400, 260, 0.06f); pg_tone(PG_WAVE_TRI, 262, 400, 260, 0.10f);
        snd_later(16, PG_WAVE_SQUARE, 400, 370, 340, 0.05f); snd_later(16, PG_WAVE_TRI, 400, 370, 340, 0.09f); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- music */
/* 16 bars of 16 sixteenth steps at about 129 bpm, C major. Melody: (MIDI note, length in sixteenths), 0 = rest. */
typedef struct { uint8_t n, len; } Note;
static const Note MELODY[] = {
    /* A */
    {76,2},{79,2},{81,1},{79,1},{76,2},{72,2},{74,1},{76,1},{79,4},
    {81,2},{79,2},{76,2},{72,2},{74,2},{76,2},{72,2},{0,2},
    {77,2},{81,2},{84,2},{81,2},{79,1},{81,1},{79,1},{77,1},{76,2},{74,2},
    {74,2},{79,2},{83,2},{86,2},{83,2},{79,2},{0,4},
    {76,2},{79,2},{81,1},{79,1},{76,2},{72,2},{74,1},{76,1},{79,4},
    {84,2},{83,2},{81,2},{76,2},{81,2},{83,2},{84,2},{0,2},
    {77,2},{76,2},{74,2},{77,2},{79,2},{81,2},{83,2},{86,2},
    {84,4},{79,2},{76,2},{72,4},{0,4},
    /* B */
    {81,3},{79,1},{77,2},{81,2},{84,4},{81,4},
    {83,3},{81,1},{79,2},{83,2},{86,4},{83,4},
    {79,2},{76,2},{79,2},{83,2},{81,2},{79,2},{76,4},
    {81,2},{84,2},{83,2},{81,2},{76,4},{0,4},
    {77,2},{81,2},{84,2},{81,2},{77,2},{79,2},{81,2},{84,2},
    {86,4},{83,2},{79,2},{81,2},{83,2},{79,2},{74,2},
    {76,2},{79,2},{84,2},{79,2},{76,2},{79,2},{84,2},{88,2},
    {86,2},{83,2},{79,2},{74,2},{79,2},{83,2},{86,4},
};
/* chord roots per half bar (MIDI, bass octave) and the fifth above */
static const uint8_t ROOT[32] = {
    48, 48, 45, 45, 41, 41, 43, 43, 48, 48, 45, 45, 50, 43, 48, 48,
    41, 41, 43, 43, 40, 40, 45, 45, 41, 41, 43, 43, 48, 48, 43, 43,
};
#define STEPS      256
#define STEP_TICKS 7
static int8_t  mel_note[STEPS];          /* note starting at this step, or 0 */
static uint8_t mel_len[STEPS];

static int16_t mallet_pcm[24000 * 45 / 100];
static PG_Sample mallet;
static int   pos, sub;
static float gain, idle_t, silent_t;

static float midi_hz(int n) { return 440.0f * powf(2.0f, (float)(n - 69) / 12.0f); }

void snd_init(void)
{
    nlater = 0;
    /* melody table */
    memset(mel_note, 0, sizeof mel_note); memset(mel_len, 0, sizeof mel_len);
    int at = 0;
    for (size_t i = 0; i < sizeof MELODY / sizeof MELODY[0] && at < STEPS; i++) {
        if (MELODY[i].n) { mel_note[at] = (int8_t)MELODY[i].n; mel_len[at] = MELODY[i].len; }
        at += MELODY[i].len;
    }
    if (at != STEPS) pg_log("roll-up: melody is %d steps, expected %d", at, STEPS);
    /* a soft mallet: sine + a quickly fading 4th harmonic "tock", gentle exponential decay */
    const int rate = 24000, n = (int)(sizeof mallet_pcm / sizeof mallet_pcm[0]);
    const float f = 523.25f;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)rate;
        float env = expf(-t / 0.15f) * fminf(1.0f, t / 0.002f);
        float v = sinf(PG_TAU * f * t) + 0.35f * expf(-t / 0.018f) * sinf(PG_TAU * 4.0f * f * t) + 0.12f * expf(-t / 0.06f) * sinf(PG_TAU * 2.0f * f * t);
        mallet_pcm[i] = (int16_t)(v * env * 0.6f * 32767.0f);
    }
    mallet = (PG_Sample){ mallet_pcm, n, rate, 0, 0 };
    pos = sub = 0; gain = 0; idle_t = 0; silent_t = 10;
}

static void play_step(int s, float g)
{
    int bar = s / 16, in = s % 16, half = bar * 2 + (in >= 8);
    float step_ms = 1000.0f * STEP_TICKS / 60.0f;
    pg_audio_bus(PG_BUS_MUSIC);
    if (mel_note[s]) pg_sample_play(&mallet, midi_hz(mel_note[s]) / 523.25f, 0.20f * g);
    /* bass: root, fifth, root, fifth + octave pickup: a bouncing walk */
    int r = ROOT[half], bn = -1, bl = 3;
    if (in == 0 || in == 8) bn = r;
    else if (in == 4) bn = r + 7;
    else if (in == 12) { bn = r + 7; bl = 2; }
    else if (in == 14) { bn = r + 12; bl = 2; }
    if (bn >= 0) pg_tone(PG_WAVE_TRI, midi_hz(bn), midi_hz(bn), step_ms * (float)bl * 0.95f, 0.17f * g);
    /* light drums: kick on 1 and 3, a soft snap on 2 and 4, ticks on the off-beats */
    if (in == 0 || in == 8) pg_tone(PG_WAVE_SINE, 150, 48, 110, 0.15f * g);
    if (in == 4 || in == 12) pg_tone(PG_WAVE_NOISE, 2600, 1400, 70, 0.045f * g);
    if ((in & 3) == 2) pg_tone(PG_WAVE_NOISE, 9000, 8000, 25, 0.022f * g);
    pg_audio_bus(PG_BUS_SFX);
}

void snd_tick(float roll, bool finale)
{
    const float dt = PG_DT;
    for (int i = 0; i < nlater; ) {
        if (--later[i].t <= 0) { Later l = later[i]; later[i] = later[--nlater]; tone_on(l.bus, l.w, l.f0, l.f1, l.ms, l.vol); }
        else i++;
    }
    float target = finale ? 1.0f : roll > 0.12f ? fminf(1.0f, 0.6f + 0.5f * roll) : 0.0f;
    if (target > 0.01f) idle_t = 0; else idle_t += dt;
    if (target > gain) gain += (target - gain) * (1.0f - expf(-dt / 0.45f));
    else if (idle_t > 1.2f) gain += (target - gain) * (1.0f - expf(-dt / 1.1f));   /* rest a moment, then fade over ~3 s */
    if (gain < 0.02f) {
        gain = gain < 0.001f ? 0.0f : gain;
        silent_t += dt;
        if (silent_t > 4.0f) { pos = 0; sub = 0; }                  /* after a real pause the tune starts from the top */
        return;
    }
    silent_t = 0;
    if (sub == 0) play_step(pos, gain);
    if (++sub >= STEP_TICKS) { sub = 0; pos = (pos + 1) % STEPS; }
}

/* sound.c - synthesised effects and three short original chiptune loops (square lead, triangle bass) on
 * the music bus, so the pause menu can switch the music off. Every volume stays well under 0.8. */
#include "dd.h"

static bool muted;

void sfx_mute(bool on) { muted = on; }

static float midi_hz(int n) { return 440.0f * powf(2.0f, (float)(n - 69) / 12.0f); }

static void tone(PG_Wave w, float f0, float f1, float ms, float vol)
{
    if (muted) vol *= 0.25f;
    pg_tone(w, f0, f1, ms, vol);
}

void sfx(int id, int arg)
{
    pg_audio_bus(PG_BUS_SFX);
    switch (id) {
    case SFX_MOVE:    tone(PG_WAVE_TRI, 520, 520, 28, 0.10f); break;
    case SFX_ROTATE:  tone(PG_WAVE_SQUARE, 700, 980, 40, 0.06f); break;
    case SFX_LOCK:    tone(PG_WAVE_NOISE, 1800, 400, 70, 0.16f); tone(PG_WAVE_TRI, arg ? 260 : 180, arg ? 200 : 120, 90, 0.18f); break;
    case SFX_CLEAR:
        for (int i = 0; i < arg && i < 3; i++) tone(PG_WAVE_SQUARE, midi_hz(72 + i * 4), midi_hz(72 + i * 4), 140 + 60 * i, 0.07f);
        tone(PG_WAVE_NOISE, 3000, 800, 260, 0.10f);
        break;
    case SFX_QUAD:
        for (int i = 0; i < 4; i++) tone(PG_WAVE_SQUARE, midi_hz(72 + i * 5), midi_hz(76 + i * 5), 260 + 80 * i, 0.07f);
        pg_sfx_sparkle(0.35f);
        tone(PG_WAVE_NOISE, 4000, 600, 500, 0.12f);
        break;
    case SFX_LEVEL:   tone(PG_WAVE_SQUARE, midi_hz(76), midi_hz(88), 260, 0.08f); tone(PG_WAVE_TRI, midi_hz(64), midi_hz(76), 300, 0.12f); break;
    case SFX_TOPOUT:  tone(PG_WAVE_SAW, 420, 70, 900, 0.14f); tone(PG_WAVE_NOISE, 900, 120, 900, 0.10f); break;
    case SFX_POP:     pg_sfx_pop(0.30f + (arg > 0 ? 0.08f : 0.0f)); if (arg > 0) tone(PG_WAVE_SQUARE, midi_hz(79), midi_hz(84), 120, 0.06f); break;
    case SFX_CHAIN:   pg_sfx_pop(0.32f); tone(PG_WAVE_SQUARE, midi_hz(84), midi_hz(91), 200, 0.07f); pg_sfx_sparkle(0.25f); break;
    case SFX_SPEEDUP: tone(PG_WAVE_SQUARE, midi_hz(81), midi_hz(81), 70, 0.06f); tone(PG_WAVE_SQUARE, midi_hz(86), midi_hz(86), 140, 0.05f); break;
    case SFX_JUNK:    tone(PG_WAVE_NOISE, 600, 90, 260, 0.20f); tone(PG_WAVE_TRI, 110, 55, 260, 0.24f); break;
    case SFX_MENU:    tone(PG_WAVE_TRI, 660, 660, 35, 0.10f); break;
    case SFX_SELECT:  tone(PG_WAVE_SQUARE, midi_hz(76), midi_hz(83), 120, 0.07f); break;
    case SFX_BACK:    tone(PG_WAVE_SQUARE, midi_hz(76), midi_hz(69), 120, 0.06f); break;
    case SFX_PAUSE:   tone(PG_WAVE_SQUARE, midi_hz(88), midi_hz(88), 60, 0.05f); tone(PG_WAVE_SQUARE, midi_hz(81), midi_hz(81), 120, 0.05f); break;
    case SFX_WIN:
        for (int i = 0; i < 5; i++) tone(PG_WAVE_SQUARE, midi_hz(72 + (int[]){ 0, 4, 7, 12, 16 }[i]), midi_hz(72 + (int[]){ 0, 4, 7, 12, 16 }[i]), 200 + 120 * i, 0.06f);
        pg_sfx_sparkle(0.3f);
        break;
    case SFX_STAGE:   for (int i = 0; i < 4; i++) tone(PG_WAVE_TRI, midi_hz(67 + i * 5), midi_hz(67 + i * 5), 300 + 100 * i, 0.16f); pg_sfx_sparkle(0.3f); break;
    case SFX_LAND:    tone(PG_WAVE_TRI, 200, 150, 50, 0.08f); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- music: {note, eighths}; 0 = rest */
typedef struct { uint8_t n, len; } Note;
typedef struct { const Note *lead; int nlead; const Note *bass; int nbass; int ticks8; } Tune;

/* BLOCKS: D dorian, driving */
static const Note A_LEAD[] = {
    {74,1},{0,1},{74,1},{77,1},{79,2},{81,1},{79,1},  {77,1},{74,1},{72,2},{74,4},
    {69,1},{72,1},{74,1},{77,1},{76,2},{72,2},        {74,6},{0,2},
    {79,1},{0,1},{79,1},{81,1},{83,2},{84,1},{81,1},  {79,1},{77,1},{76,2},{77,2},{79,2},
    {81,2},{79,1},{77,1},{76,1},{74,1},{72,2},        {74,6},{0,2} };
static const Note A_BASS[] = {
    {50,1},{50,1},{62,1},{50,1},{50,1},{62,1},{50,1},{57,1},  {48,1},{48,1},{60,1},{48,1},{50,1},{50,1},{62,1},{50,1},
    {45,1},{45,1},{57,1},{45,1},{48,1},{48,1},{60,1},{48,1},  {50,1},{50,1},{62,1},{50,1},{57,1},{55,1},{53,1},{52,1},
    {43,1},{43,1},{55,1},{43,1},{43,1},{43,1},{55,1},{47,1},  {48,1},{48,1},{60,1},{48,1},{48,1},{48,1},{60,1},{52,1},
    {45,1},{45,1},{57,1},{45,1},{53,1},{53,1},{65,1},{53,1},  {50,1},{50,1},{62,1},{50,1},{50,1},{57,1},{50,1},{0,1} };
/* GERMS: F major, bouncy */
static const Note B_LEAD[] = {
    {72,1},{77,1},{81,1},{77,1},{79,1},{76,1},{72,2},  {74,1},{77,1},{81,1},{79,1},{77,4},
    {72,1},{76,1},{79,1},{76,1},{77,1},{74,1},{70,2},  {69,1},{72,1},{74,1},{76,1},{77,4},
    {81,1},{81,1},{79,1},{77,1},{79,2},{72,2},         {77,1},{76,1},{74,1},{72,1},{74,2},{77,2},
    {76,1},{79,1},{84,1},{82,1},{81,1},{79,1},{77,1},{76,1},  {77,4},{72,2},{65,2} };
static const Note B_BASS[] = {
    {41,2},{53,2},{41,2},{48,2},  {46,2},{58,2},{46,2},{53,2},  {48,2},{60,2},{48,2},{55,2},  {41,2},{53,2},{41,2},{48,2},
    {41,2},{53,2},{41,2},{48,2},  {46,2},{58,2},{46,2},{53,2},  {48,2},{60,2},{48,2},{55,2},  {41,2},{48,2},{41,4} };
/* MENU: calm arpeggios, A minor - F - C - G */
static const Note C_LEAD[] = {
    {69,1},{72,1},{76,1},{79,1},{76,1},{72,1},{69,2},  {65,1},{69,1},{72,1},{76,1},{72,1},{69,1},{65,2},
    {67,1},{72,1},{76,1},{79,1},{84,2},{79,2},         {67,1},{71,1},{74,1},{79,1},{74,2},{0,2} };
static const Note C_BASS[] = { {45,4},{45,4},{41,4},{41,4},{48,4},{48,4},{43,4},{43,4} };

static const Tune TUNES[4] = {
    { NULL, 0, NULL, 0, 12 },
    { C_LEAD, (int)(sizeof C_LEAD / sizeof C_LEAD[0]), C_BASS, (int)(sizeof C_BASS / sizeof C_BASS[0]), 15 },
    { A_LEAD, (int)(sizeof A_LEAD / sizeof A_LEAD[0]), A_BASS, (int)(sizeof A_BASS / sizeof A_BASS[0]), 11 },
    { B_LEAD, (int)(sizeof B_LEAD / sizeof B_LEAD[0]), B_BASS, (int)(sizeof B_BASS / sizeof B_BASS[0]), 11 },
};

static int cur = TUNE_NONE, li, bi;
static float lt, bt;                               /* ticks left on the current notes */
static bool was_on;

void music_play(int tune)
{
    if (tune == cur) return;
    cur = tune; li = bi = 0; lt = bt = 0;
    pg_bus_stop(PG_BUS_MUSIC, 120);
}

void music_tick(bool on, bool danger)
{
    if (!on || cur == TUNE_NONE) {
        if (was_on) { pg_bus_stop(PG_BUS_MUSIC, 150); was_on = false; }
        return;
    }
    was_on = true;
    const Tune *t = &TUNES[cur];
    float step = danger ? 1.35f : 1.0f;            /* the music hurries when a stack gets high */
    float vol = muted ? 0.25f : 1.0f;
    pg_audio_bus(PG_BUS_MUSIC);
    lt -= step;
    if (lt <= 0) {
        const Note *n = &t->lead[li];
        float ticks = (float)(n->len * t->ticks8);
        if (n->n) pg_tone(cur == TUNE_MENU ? PG_WAVE_TRI : PG_WAVE_SQUARE, midi_hz(n->n), midi_hz(n->n), ticks / step * 16.0f, (cur == TUNE_MENU ? 0.10f : 0.045f) * vol);
        lt += ticks;
        li = (li + 1) % t->nlead;
    }
    bt -= step;
    if (bt <= 0) {
        const Note *n = &t->bass[bi];
        float ticks = (float)(n->len * t->ticks8);
        if (n->n) pg_tone(PG_WAVE_TRI, midi_hz(n->n), midi_hz(n->n), ticks / step * 15.0f, 0.13f * vol);
        bt += ticks;
        bi = (bi + 1) % t->nbass;
    }
    pg_audio_bus(PG_BUS_SFX);
}

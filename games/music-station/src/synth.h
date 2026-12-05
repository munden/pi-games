/* synth.h - offline physical-model sample synthesis for the music station (no SDK dependency).
 * Every instrument is rendered once at start-up into a few mono 16-bit samples (one per 3-4 semitones). */
#ifndef MS_SYNTH_H
#define MS_SYNTH_H
#include <stdint.h>

#define MS_RATE      24000
#define MS_NOTES     10          /* scale degrees C4 D4 E4 F4 G4 A4 B4 C5 D5 E5 */
#define MS_ROOTS     5

enum { I_SAX, I_DRUMS, I_HANDPAN, I_KALIMBA, I_MARIMBA, I_PIANO, I_BELLS, I_XYLO, I_ZITHER, I_COUNT };

typedef struct {
    int16_t *pcm;
    int frames, rate, loop_start, loop_end;
    float root_hz;              /* the pitch the recording really has (may differ a hair from nominal for looped samples) */
    int midi;                   /* nominal root note */
} MsSample;

typedef struct { MsSample s[MS_ROOTS]; } MsSet;

int   ms_midi(int inst, int note);                   /* MIDI number of scale degree `note` (0..9) on `inst` */
float ms_hz(int midi);
float ms_play_vol(int inst);                         /* per-instrument playback gain (peak*vol is ~0.3) */
int   ms_synth_instrument(int inst, MsSet *out);     /* malloc's the PCM; returns 0 on success */
void  ms_synth_free(MsSet *set);
/* which sample to use for `note`, and the pitch ratio to play it at */
const MsSample *ms_pick(const MsSet *set, int inst, int note, float *pitch);
#endif

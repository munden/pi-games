/* snd_synth.h - T6: the bank of synthesised samples (all made once in init) and the instrument zone helper. */
#ifndef SND_SYNTH_H
#define SND_SYNTH_H

#include "snd_core.h"

/* an instrument is recorded at 1..3 pitches (zones); a note plays the nearest zone resampled */
typedef struct { SndSmp *z[3]; float base[3]; int n; } SndInst;      /* base: midi note number of the recorded pitch (may be fractional) */
static inline const SndSmp *snd_inst_pick(const SndInst *in, int midi, float *pitch)
{
    int best = 0; float bd = 1000.0f;
    for (int i = 0; i < in->n; i++) { float d = fabsf((float)midi - in->base[i]); if (d < bd) { bd = d; best = i; } }
    *pitch = powf(2.0f, ((float)midi - in->base[best]) / 12.0f);
    return in->z[best];
}

#define SND_BANDS 4
extern const float snd_band_rpm[SND_BANDS];       /* rpm each engine band sample was recorded at */

typedef struct {
    /* engines: three classes (compact, sport, super), four rev bands each, a load growl layer; one traffic engine */
    SndSmp *eng[3][SND_BANDS], *growl[3], *eng_traffic;
    /* boost */
    SndSmp *turbine, *boost_kick, *boost_flutter, *pop, *burble;
    /* road and tyres */
    SndSmp *wind, *squeal, *scrub, *gravel, *kerb, *scrape, *tunnel;
    /* traffic */
    SndSmp *horn[2], *pass[2];
    /* impacts */
    SndSmp *thump_l, *thump_h, *land, *crunch_m, *crunch_b, *shunt, *clatter[3], *wreck_hit, *wreck_tumble, *boom;
    /* shared one shots for stings and the start cue */
    SndSmp *subhit, *riser, *whoosh_in;
    SndInst stab, bell;
    /* music instruments (snd_inst.c) */
    SndSmp *kick, *snare, *clap, *hat_c, *hat_o, *crash, *tom;
    SndInst bass[2], gtr_pm[2], gtr_op[2], lead[2], pad[2], pluck;     /* styles: 0/1; pad: 0 minor third, 1 major third */
} SndBank;
extern SndBank snd;

int  snd_synth_sfx(void);                         /* snd_synth.c */
int  snd_synth_music(void);                       /* snd_inst.c */

/* shared by snd_synth.c and snd_inst.c */
float *snd_noise(int slot, int n);                /* scratch slot filled with white noise (-1..1) */
void   snd_normalise_dc(float *b, int n);

#endif

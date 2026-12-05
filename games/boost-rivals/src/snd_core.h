/* snd_core.h - T6 audio internals shared by audio.c, music.c and the snd_*.c files.  Not part of the game contract (br.h):
 * only the audio files include this.
 *
 *  - init-time DSP helpers (biquads, noise, loops) and the sample registry,
 *  - the voice layer: every sample the game plays goes through snd_play/snd_stop/snd_vol/snd_pitch.  It keeps a ledger
 *    of the SDK's 24 sample voices (the SDK replaces the OLDEST voice when full, which would be the engine), applies
 *    priorities, and mirrors the SDK mixer offline when BR_AUDIODUMP is set (developer tool, see README "Audio (T6)"). */
#ifndef SND_CORE_H
#define SND_CORE_H

#include "br.h"

#define SND_RATE       24000          /* rate of every synthesised sample                                           */
#define SND_OUT_RATE   48000          /* the SDK mixer's rate (the offline mirror runs at this rate too)             */
#define SND_MAX_SMP    220
#define SND_CAP        22             /* sample voices we ever hold at once (the SDK pool has 24)                    */
#define SND_MUSIC_MAX  10             /* music never holds more than this                                            */
#define SND_MUSIC_SLACK 3             /* music is refused when fewer than this many voices are free below SND_CAP     */

/* priorities: higher wins when the pool is full.  Music is always below every effect. */
enum {
    SP_WRECK = 100, SP_IMPACT = 98, SP_ENGINE = 95, SP_BOOST = 90, SP_STING = 85, SP_HORN = 80,
    SP_RIVAL = 70, SP_TRAFFIC = 66, SP_TYRE = 62, SP_ROAD = 58, SP_WIND = 56, SP_AMBIENT = 50,
    SP_M_KICK = 76, SP_M_SNARE = 75, SP_M_BASS = 74, SP_M_LEAD = 70, SP_M_TOM = 64, SP_M_CLAP = 62, SP_M_GTR = 66,
    SP_M_PAD = 60, SP_M_ARP = 58, SP_M_HAT = 50, SP_M_CRASH = 45
};

typedef struct {
    PG_Sample s;                      /* must stay first: &SndSmp == &PG_Sample                                      */
    char      name[24];
    int16_t  *pcm;
    float     peak, rms, secs;        /* of the whole sample (rms of the loop part when looped)                        */
    int       loop;
} SndSmp;

/* ---------------------------------------------------------------- init-time helpers */
void   snd_seed(uint32_t s);
float  snd_rand(void);                /* -1..1  */
float  snd_rand01(void);              /* 0..1   */
static inline float snd_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float snd_lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float snd_mix_db(float db) { return powf(10.0f, db * 0.05f); }

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } SndBq;
void   snd_bq_lp(SndBq *q, float fc, float Q);
void   snd_bq_hp(SndBq *q, float fc, float Q);
void   snd_bq_bp(SndBq *q, float fc, float Q);      /* constant 0 dB peak gain */
void   snd_bq_peak(SndBq *q, float fc, float Q, float gain_db);
static inline float snd_bq_run(SndBq *q, float x)
{
    float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}
void   snd_bq_reset(SndBq *q);
/* the setters above start from silence; to move the cutoff while a signal runs through the filter keep its state: */
#define SND_RETUNE(q, ...) do { float z1_ = (q).z1, z2_ = (q).z2; __VA_ARGS__; (q).z1 = z1_; (q).z2 = z2_; } while (0)

float *snd_scratch(int slot, int n);                 /* zeroed float scratch buffers (slots 0..3), valid until the next call with the same slot */
void   snd_xfade_loop(float *buf, int n, int fade);  /* buf holds n+fade frames of noise-like signal: blend the tail into the head (equal power) so n frames loop */

/* Turn a float buffer (-1..1 nominal) into a registered sample.  rms_target > 0 scales the loudness to that RMS (computed
 * over the loop part for loops), peak_cap limits the peak (the gain is reduced when exceeded). */
SndSmp *snd_commit(const char *name, const float *buf, int frames, float rms_target, float peak_cap, int loop_a, int loop_b);
int     snd_sample_count(void);
SndSmp *snd_sample_at(int i);
void    snd_free_all(void);
int     snd_pcm_bytes(void);

/* ---------------------------------------------------------------- the voice layer */
void snd_reset(void);                                /* forget all voices (a new run) */
int  snd_play(const SndSmp *s, float pitch, float vol, int bus, int prio);    /* returns an id > 0, or 0 when refused */
void snd_stop(int id, float release_ms);
void snd_vol(int id, float v);
void snd_pitch(int id, float p);
int  snd_alive(int id);                              /* still sounding according to the ledger */
void snd_bus_volume(int bus, float v);
void snd_stop_bus(int bus, float release_ms);        /* fade out everything of a bus (ledger and SDK) and forget its timed actions */
/* timed actions: start a sample after a delay, optionally stop it after `hold_ms` (release `rel_ms`); also stop an existing voice later.
 * Resolution is the game tick (16.7 ms).  Dropped silently when the table is full. */
void snd_sched(float delay_ms, const SndSmp *s, float pitch, float vol, int bus, int prio, float hold_ms, float rel_ms);
void snd_stop_at(int id, float after_ms, float rel_ms);
int  snd_play_for(const SndSmp *s, float pitch, float vol, int bus, int prio, float hold_ms, float rel_ms);   /* play now, stop later */
#define SND_SFX_TRIM 0.55f                           /* the effects bus level: the samples are normalised hot, the worst-case mix is kept under the limiter knee with this */
#define SND_MAX_VOL 0.8f                             /* AGENTS.md 3a: vol <= 0.8 per call; every wrapper clamps to this */
void snd_tick(void);                                 /* once per game tick: expire voices, advance the offline mirror, statistics */
int  snd_voices(void);                               /* active now (all) */
int  snd_voices_bus(int bus);
long snd_tick_count(void);

/* statistics for the report (cleared by snd_stats_reset) */
typedef struct {
    long ticks; double sum_all, sum_music; int max_all, max_music, hist[SND_CAP + 4];
    long refused, evicted, plays;
    float pre_peak, pre_rms_acc; long pre_n;      /* offline mirror only: pre-master mix peak and rms accumulators */
    float post_peak;
} SndStats;
void snd_stats_reset(void);
const SndStats *snd_stats(void);

/* mix state shared between audio.c (writes) and music.c (reads) */
typedef struct {
    float sfx_gain;       /* linear gain applied to the looping effects (engine, wind, tyres, rivals) by the duck envelopes */
    float music_gain;     /* linear gain for the music bus from the duck envelopes                                           */
    float dull;           /* 0..1: "low-passed" feel requested (crash camera): music drops hats and lead, engines lose highs  */
    float slow;           /* time scale seen by the audio (1 = normal); sustained sounds are pitched by it                    */
} SndMix;
extern SndMix snd_mix;

/* ---------------------------------------------------------------- developer dump (BR_AUDIODUMP) */
int  snd_dump_open(const char *path);                /* mixdown of everything played, mono s16le at 48 kHz */
void snd_dump_close(void);
int  snd_dump_active(void);
void snd_dump_marker(const char *what);              /* logs "t=<seconds> what" (headless run log) */
void snd_dump_samples(const char *dir);              /* every registered sample as <dir>/<name>.raw (mono s16le at 24 kHz) and a table on stdout */
void snd_dev_init(void);                             /* snd_dev.c: reads BR_AUDIODUMP / BR_AUDIODUMP_SAMPLES / BR_AUDIOTEST at the end of br_audio_init */
void snd_dev_shutdown(void);
void snd_dev_run(void);                              /* snd_dev.c: runs the BR_AUDIOTEST scenarios once (called from br_music_update) */

#endif

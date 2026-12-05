/* snd_tracks.h - T6: the format of the music data (the compositions themselves are in snd_tracks.c).
 *
 * A track is a list of sections; a section is a number of bars with one chord (a scale degree) per bar, cycling through `prog`,
 * and one pattern string per part.  Every pattern has 16 characters per bar (sixteenth notes; '|' and ' ' are ignored so bars
 * can be written apart) and cycles when the section is longer than the pattern.  Characters:
 *
 *  drums   k: x kick, X accent, '.' none            s: x snare, X accent, g ghost, c clap, b snare+clap     h: x closed hat, X accent, o open hat
 *  bass    '0'..'6' scale steps above the chord root, '7' octave, 'a'..'c' one to three steps below; '.' rest (cuts the note),
 *          '-' holds.  Notes are monophonic and always follow the chord (diatonic).
 *  guitar  '0'..'6' palm-muted power chord on the step above the chord root; 'a'..'g' the same, open and ringing (steps 0..6);
 *          '.' rest (cuts a ringing chord), '-' holds.
 *  lead    '1'..'9','a'..'f' = scale degree 1..15 counted from the tonic (1 = tonic, 8 = octave): absolute notes of the mode,
 *          so the melody is written like a melody.  '.' rest, '-' hold.   (arp: chord-relative steps '0'..'9' above the chord root, plucked)
 *
 * Chords and the mode are diatonic, so every note of every part is inside the key by construction; guitar and bass play roots
 * and fifths, the pad adds the diatonic third. */
#ifndef SND_TRACKS_H
#define SND_TRACKS_H

enum { SF_PAD = 1, SF_CRASH = 2, SF_FILL_TOMS = 4, SF_FILL_ROLL = 8, SF_NODRUMS = 16, SF_HALF_TIME = 32 };

typedef struct {
    int bars;
    const char *prog;            /* chord degree (0..6) for each bar, cycling                             */
    const char *k, *s, *h;       /* drums                                                                  */
    const char *bass, *gtr, *lead, *arp;
    unsigned flags;
    float gd, gb, gg, gl, ga, gp; /* section levels (multipliers, 0 means 1.0; silence a part with an empty pattern): drums, bass, guitar, lead, arp, pad */
} SndSect;

typedef struct {
    const char *name;
    int bpm;
    int tonic_pc;                /* 0..11                                                                  */
    const int *mode;             /* seven semitone offsets                                                 */
    int bass_style, gtr_style, lead_style;
    float gain;                  /* the track's loudness on the music bus                                  */
    int nsect;
    const SndSect *sect;
} SndTrack;

#define SND_TRACKS 4             /* coast, city, mountain, menu (the BR_TRK_* order in br.h) */
extern const SndTrack snd_tracks[SND_TRACKS];

#endif

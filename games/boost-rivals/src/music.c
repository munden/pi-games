/* music.c - the pattern player for the original music (T6).  The compositions are data (snd_tracks.c); the instruments are samples
 * synthesised in init (snd_inst.c); here a small sequencer steps sixteenth notes at the track's tempo and starts the samples on
 * PG_BUS_MUSIC, always through the voice ledger (snd_core.c): music holds at most 10 sample voices, never takes a voice an effect
 * could use, and gives up the quietest parts (hats, crash, arps, pads) first when the pool is busy.
 *
 * The clock is the game tick (60 Hz), not br_dt(): slow motion does not slow the music (the crash camera ducks it instead).
 * Notes start on the tick that contains them, so timing is quantised to 16.7 ms (an SDK request: a start offset for samples).
 * br_music_set_enabled(0) stops the voices and stops stepping, so the position is kept for when it is switched on again. */
#include "snd_synth.h"
#include "snd_tracks.h"

#include <string.h>

/* instrument levels (the track's loudness is the bus volume, the section levels scale the parts) */
#define G_KICK  0.60f
#define G_SNARE 0.62f
#define G_CLAP  0.50f
#define G_HAT   0.34f
#define G_OPEN  0.32f
#define G_CRASH 0.50f
#define G_TOM   0.70f
#define G_BASS  0.46f
#define G_GPM   0.62f
#define G_GOP   0.52f
#define G_LEAD  0.62f
#define G_ARP   0.50f
#define G_PAD   0.40f

static int   cur = -1;                     /* current BR_TRK_*, -1 none                                      */
static int   enabled = 1;
static float user_vol = 1.0f;
static const SndTrack *T;
static float step_ticks, acc;              /* ticks per sixteenth, accumulator                                */
static int   bar_g, step16, sect_i, bar_in_sect, total_bars;
static int   start_delay;                  /* ticks before a newly chosen track starts                        */
static int   then_track = -2; static int then_delay;   /* after the results sting                              */
static int   bass_id, lead_id, gtr_id, pad_id, pad_deg = -1;
static int   lead_age, lead_midi; static float lead_pitch0, lead_last;
static float bus_last = -1.0f;
static int   chord_deg;                    /* degree of the current bar's chord                               */

/* ---------------------------------------------------------------- notation helpers */
static int scale_semi(const int *m, int k)
{
    int o = k >= 0 ? k / 7 : -((-k + 6) / 7), r = k - o * 7;
    return m[r] + 12 * o;
}
static int fit(int pc, int lo) { return lo + (((pc - lo) % 12) + 12) % 12; }
static int step_interval(const SndTrack *t, int deg, int d) { return scale_semi(t->mode, deg + d) - scale_semi(t->mode, deg); }

/* character n of a pattern, ignoring '|' and ' '; patterns cycle */
static int pat_bars(const char *p)
{
    int n = 0; for (; p && *p; p++) if (*p != '|' && *p != ' ') n++;
    return n / 16;
}
static char pat_at(const char *p, int bar, int step)
{
    int nb = pat_bars(p);
    if (nb <= 0) return '.';
    int want = (bar % nb) * 16 + step, n = 0;
    for (; *p; p++) {
        if (*p == '|' || *p == ' ') continue;
        if (n == want) return *p;
        n++;
    }
    return '.';
}
static int lv_is(float x) { return x > 0.0f; }
static float lv(float x) { return lv_is(x) ? x : 1.0f; }

/* ---------------------------------------------------------------- parts */
static void drum(const SndSmp *s, float pitch, float vol, int prio, float hold_ms)
{
    snd_play_for(s, pitch, vol * (0.94f + 0.06f * pg_randf()), PG_BUS_MUSIC, prio, hold_ms, 45.0f);
}

static void step_drums(const SndSect *S, int dull)
{
    int last_bar = bar_in_sect == S->bars - 1;
    int toms = last_bar && (S->flags & SF_FILL_TOMS) && step16 >= 12;
    int roll = last_bar && (S->flags & SF_FILL_ROLL) && step16 >= 8;
    float gd = lv(S->gd);
    char k = pat_at(S->k, bar_in_sect, step16), s = pat_at(S->s, bar_in_sect, step16), h = pat_at(S->h, bar_in_sect, step16);
    if (S->flags & SF_NODRUMS) return;
    if (step16 == 0 && bar_in_sect == 0 && (S->flags & SF_CRASH) && !dull) drum(snd.crash, 1.0f, G_CRASH * gd, SP_M_CRASH, 1500.0f);
    if (toms) {
        static const float tp[4] = { 1.35f, 1.15f, 0.95f, 0.80f };
        drum(snd.tom, tp[step16 - 12], G_TOM * gd * (0.8f + 0.05f * (float)(step16 - 12)), SP_M_TOM, 330.0f);
        if (step16 == 12 && k != '.') drum(snd.kick, 1.0f, G_KICK * gd, SP_M_KICK, 260.0f);
        return;
    }
    if (k == 'x' || k == 'X') drum(snd.kick, 1.0f, G_KICK * gd * (k == 'X' ? 1.0f : 0.82f), SP_M_KICK, 260.0f);
    if (roll) { drum(snd.snare, 1.0f, G_SNARE * gd * (0.30f + 0.07f * (float)(step16 - 8)), SP_M_SNARE, 220.0f); return; }
    if (s == 'x' || s == 'X' || s == 'b') drum(snd.snare, 1.0f, G_SNARE * gd * (s == 'x' ? 0.82f : 1.0f), SP_M_SNARE, 220.0f);
    else if (s == 'g') drum(snd.snare, 1.0f, G_SNARE * gd * 0.30f, SP_M_SNARE, 160.0f);
    if (s == 'c' || s == 'b') drum(snd.clap, 1.0f, G_CLAP * gd, SP_M_CLAP, 240.0f);
    if (dull) return;                                              /* "low-passed": the high parts go */
    if (h == 'x' || h == 'X') drum(snd.hat_c, 1.0f, G_HAT * gd * (h == 'X' ? 1.0f : 0.72f), SP_M_HAT, 0.0f);
    else if (h == 'o') drum(snd.hat_o, 1.0f, G_OPEN * gd, SP_M_HAT, 280.0f);
}

static void step_bass(const SndSect *S)
{
    if (!S->bass || !*S->bass) return;
    char c = pat_at(S->bass, bar_in_sect, step16);
    if (c == '-') return;
    if (bass_id) { snd_stop(bass_id, c == '.' ? 40.0f : 22.0f); bass_id = 0; }
    if (c == '.') return;
    int d = c >= '0' && c <= '7' ? c - '0' : c == 'a' ? -1 : c == 'b' ? -2 : c == 'c' ? -3 : 0;
    int pc = (T->tonic_pc + T->mode[chord_deg]) % 12;
    int midi = fit(pc, 34) + step_interval(T, chord_deg, d);
    float pitch; const SndSmp *s = snd_inst_pick(&snd.bass[T->bass_style], midi, &pitch);
    bass_id = snd_play(s, pitch, G_BASS * lv(S->gb), PG_BUS_MUSIC, SP_M_BASS);
}

static void step_gtr(const SndSect *S)
{
    if (!S->gtr || !*S->gtr) return;
    char c = pat_at(S->gtr, bar_in_sect, step16);
    if (c == '-') return;
    if (gtr_id) { snd_stop(gtr_id, 35.0f); gtr_id = 0; }
    if (c == '.') return;
    int open = c >= 'a' && c <= 'g';
    int d = open ? c - 'a' : c - '0';
    if (d < 0 || d > 6) return;
    int pc = (T->tonic_pc + T->mode[chord_deg]) % 12;
    int midi = fit(pc, 40) + step_interval(T, chord_deg, d);
    float pitch; const SndSmp *s = snd_inst_pick(open ? &snd.gtr_op[T->gtr_style] : &snd.gtr_pm[T->gtr_style], midi, &pitch);
    gtr_id = snd_play(s, pitch, (open ? G_GOP : G_GPM) * lv(S->gg), PG_BUS_MUSIC, SP_M_GTR);
}

static void step_lead(const SndSect *S, int dull)
{
    if (!S->lead || !*S->lead) return;
    char c = pat_at(S->lead, bar_in_sect, step16);
    if (c == '-') return;
    if (lead_id) { snd_stop(lead_id, c == '.' ? 70.0f : 28.0f); lead_id = 0; }
    if (c == '.' || dull) return;
    int deg = c >= '1' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : 0;
    if (!deg) return;
    int midi = 60 + T->tonic_pc + scale_semi(T->mode, deg - 1);
    float pitch; const SndSmp *s = snd_inst_pick(&snd.lead[T->lead_style], midi, &pitch);
    lead_id = snd_play(s, pitch, G_LEAD * lv(S->gl), PG_BUS_MUSIC, SP_M_LEAD);
    lead_age = 0; lead_pitch0 = pitch; lead_last = pitch; lead_midi = midi;
}

static void step_arp(const SndSect *S, int dull)
{
    if (!S->arp || !*S->arp || dull) return;
    char c = pat_at(S->arp, bar_in_sect, step16);
    if (c == '.' || c == '-') return;
    int d = c - '0';
    if (d < 0 || d > 9) return;
    int pc = (T->tonic_pc + T->mode[chord_deg]) % 12;
    int midi = fit(pc, 55) + step_interval(T, chord_deg, d);
    float pitch; const SndSmp *s = snd_inst_pick(&snd.pluck, midi, &pitch);
    snd_play_for(s, pitch, G_ARP * lv(S->ga), PG_BUS_MUSIC, SP_M_ARP, step_ticks * 1.7f * 16.7f, 40.0f);
}

static void step_pad(const SndSect *S)
{
    /* once per bar: keep the pad while the chord stays, change it with the chord */
    int want = (S->flags & SF_PAD) != 0;
    if (!want) { if (pad_id) { snd_stop(pad_id, 900.0f); pad_id = 0; } pad_deg = -1; return; }
    if (pad_id && !snd_alive(pad_id)) pad_id = 0;
    if (pad_id && pad_deg == chord_deg) return;
    if (pad_id) snd_stop(pad_id, 750.0f);
    int third = scale_semi(T->mode, chord_deg + 2) - scale_semi(T->mode, chord_deg);
    int pc = (T->tonic_pc + T->mode[chord_deg]) % 12;
    int midi = fit(pc, 45);
    float pitch; const SndSmp *s = snd_inst_pick(&snd.pad[third >= 4 ? 1 : 0], midi, &pitch);
    pad_id = snd_play(s, pitch, G_PAD * lv(S->gp), PG_BUS_MUSIC, SP_M_PAD);
    pad_deg = chord_deg;
}

/* ---------------------------------------------------------------- sequencer */
static void locate(int bar)
{
    int b = bar % total_bars;
    for (int i = 0; i < T->nsect; i++) {
        if (b < T->sect[i].bars) { sect_i = i; bar_in_sect = b; return; }
        b -= T->sect[i].bars;
    }
    sect_i = 0; bar_in_sect = 0;
}

static void do_step(void)
{
    int dull = snd_mix.dull > 0.5f;
    const SndSect *S;
    if (step16 == 0) {
        locate(bar_g);
        S = &T->sect[sect_i];
        const char *pg = S->prog; int n = (int)strlen(pg);
        chord_deg = pg[bar_in_sect % n] - '0';
        if (chord_deg < 0 || chord_deg > 6) chord_deg = 0;
        step_pad(S);
    }
    S = &T->sect[sect_i];
    step_drums(S, dull);
    step_bass(S);
    step_gtr(S);
    step_lead(S, dull);
    step_arp(S, dull);
    if (++step16 >= 16) { step16 = 0; bar_g = (bar_g + 1) % total_bars; }
}

static void begin(int track)
{
    cur = track; T = &snd_tracks[track];
    total_bars = 0; for (int i = 0; i < T->nsect; i++) total_bars += T->sect[i].bars;
    step_ticks = 900.0f / (float)T->bpm;                        /* 60 s / (bpm * 4) * 60 ticks */
    acc = step_ticks; bar_g = 0; step16 = 0; bass_id = lead_id = gtr_id = pad_id = 0; pad_deg = -1;
    sect_i = 0; bar_in_sect = 0; chord_deg = 0;
}

void br_music_play(int track)
{
    if (track < 0 || track >= BR_TRK_COUNT) return;
    if (track == cur && then_track == -2) return;                  /* idempotent: safe to call every frame */
    then_track = -2;
    if (cur >= 0) snd_stop_bus(PG_BUS_MUSIC, 450.0f);
    begin(track);
    start_delay = cur >= 0 ? 24 : 2;
    snd_dump_marker(T->name);
}
void br_music_stop(void)
{
    snd_stop_bus(PG_BUS_MUSIC, 600.0f);
    cur = -1; then_track = -2; bass_id = lead_id = gtr_id = pad_id = 0; pad_deg = -1;
}
void br_music_set_enabled(int on)
{
    on = on != 0;
    if (on == enabled) return;
    enabled = on;
    if (!enabled) { snd_stop_bus(PG_BUS_MUSIC, 350.0f); bass_id = lead_id = gtr_id = pad_id = 0; pad_deg = -1; }
}
int  br_music_enabled(void) { return enabled; }
int  br_music_playing(void) { return cur; }
int  br_music_key(void) { return cur >= 0 ? T->tonic_pc : -1; }
void br_music_volume(float v) { user_vol = snd_clamp(v, 0.0f, 1.0f); }

/* a short original sting for the results screen, on the music bus (so it obeys the music switch) */
void br_music_results(int then)
{
    int pc = cur >= 0 ? T->tonic_pc : 4;
    int prev = cur;
    snd_stop_bus(PG_BUS_MUSIC, 350.0f);
    bass_id = lead_id = gtr_id = pad_id = 0; pad_deg = -1;
    then_track = then; then_delay = 230;                                  /* the sting lasts about 3.5 s */
    cur = -1;
    if (!enabled) { if (then >= 0) { then_track = -2; cur = then; begin(then); start_delay = 0; } (void)prev; return; }
    int r = 60 + pc;
    static const int iv[6] = { 0, 7, 12, 19, 24, 31 };
    const float vol = 0.5f;
    snd_sched(0, snd.subhit, 0.9f, 0.6f, PG_BUS_MUSIC, SP_M_KICK + 12, 0, 0);
    for (int i = 0; i < 6; i++) {
        float pitch; const SndSmp *s = snd_inst_pick(&snd.stab, r + iv[i], &pitch);
        snd_sched(380.0f + 150.0f * (float)i, s, pitch, vol * (0.8f + 0.04f * (float)i), PG_BUS_MUSIC, SP_M_KICK + 11, 0, 0);
        s = snd_inst_pick(&snd.bell, r + iv[i] + 12, &pitch);
        snd_sched(400.0f + 150.0f * (float)i, s, pitch, 0.30f, PG_BUS_MUSIC, SP_M_KICK + 10, 0, 0);
    }
    float pp; const SndSmp *ps = snd_inst_pick(&snd.pad[0], fit(pc, 45), &pp);
    snd_sched(300.0f, ps, pp, 0.30f, PG_BUS_MUSIC, SP_M_KICK + 9, 2600.0f, 900.0f);
    snd_sched(1700.0f, snd.crash, 1.0f, 0.40f, PG_BUS_MUSIC, SP_M_KICK + 9, 1500.0f, 400.0f);
    snd_dump_marker("results sting");
}

int br_music_init(void)
{
    cur = -1; T = NULL; enabled = 1; user_vol = 1.0f; start_delay = 0; then_track = -2; bus_last = -1.0f;
    bass_id = lead_id = gtr_id = pad_id = 0; pad_deg = -1;
    return 0;
}
void br_music_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_music_shutdown(void) { snd_stop_bus(PG_BUS_MUSIC, 20.0f); cur = -1; }

void br_music_update(void)
{
    snd_dev_run();
    /* bus volume: the track's loudness, the user's level, the ducks of audio.c */
    int sting = cur < 0 && then_track != -2;                               /* the results sting plays at its own level */
    float tg = sting ? 0.8f : cur >= 0 ? T->gain : 0.4f;
    float target = enabled ? user_vol * tg * snd_mix.music_gain : 0.0f;
    if (fabsf(target - bus_last) > 0.004f) { snd_bus_volume(PG_BUS_MUSIC, target); bus_last = target; }

    if (!enabled) return;
    if (then_track != -2) {                                                 /* waiting for the results sting to end */
        if (--then_delay <= 0) {
            int t = then_track; then_track = -2;
            if (t >= 0) { begin(t); start_delay = 0; }
        }
        return;
    }
    if (cur < 0) return;
    if (start_delay > 0) { start_delay--; return; }
    acc += 1.0f;
    while (acc >= step_ticks) { acc -= step_ticks; do_step(); }
    /* lead vibrato (a gentle 5.8 Hz) and the lead's pitch follows the zone it was started in */
    if (lead_id) {
        if (!snd_alive(lead_id)) lead_id = 0;
        else if ((++lead_age & 1) == 0) {
            float t = (float)lead_age / 60.0f, k = snd_clamp((t - 0.18f) / 0.3f, 0, 1);
            float p = lead_pitch0 * (1.0f + 0.0042f * k * sinf(t * PG_TAU * 5.8f));
            if (fabsf(p - lead_last) > 0.0004f * p) { snd_pitch(lead_id, p); lead_last = p; }
        }
    }
}

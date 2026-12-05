/* snd_core.c - T6 audio internals: DSP helpers, sample registry, voice ledger, offline mirror of the SDK mixer.
 *
 * WHY A LEDGER: the SDK has 24 sample voices and replaces the OLDEST one when a new sound starts and none is free.  The oldest
 * voices in this game are the engine loops, so the game must never fill the pool.  Every sample goes through snd_play(), which
 * knows (from sample length, pitch and the stop calls) which voices are still sounding, keeps SND_CAP of them at most, and
 * decides who gives way by priority.  Music can only ever take voices below SND_CAP - SND_MUSIC_SLACK and never evicts an effect.
 *
 * OFFLINE MIRROR: with BR_AUDIODUMP=<file> every voice is also rendered here with the SDK mixer's own arithmetic (linear
 * interpolation, 2 ms attack, the vol/pitch/bus smoothing constants, master 0.5, soft limiter) at 48 kHz into a raw mono
 * s16le file, one game tick at a time.  It exists only to analyse the sound without ears (spectrograms, levels). */
#include "snd_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================================ helpers */
static uint32_t rng_state = 0x2545F491u;
void  snd_seed(uint32_t s) { rng_state = s ? s : 0x2545F491u; }
static inline uint32_t rnext(void) { rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5; return rng_state; }
float snd_rand(void) { return (float)(int32_t)rnext() * (1.0f / 2147483648.0f); }
float snd_rand01(void) { return (float)(rnext() & 0xFFFFFFu) * (1.0f / 16777216.0f); }

void snd_bq_reset(SndBq *q) { q->z1 = q->z2 = 0; }
static void bq_set(SndBq *q, float b0, float b1, float b2, float a0, float a1, float a2)
{
    q->b0 = b0 / a0; q->b1 = b1 / a0; q->b2 = b2 / a0; q->a1 = a1 / a0; q->a2 = a2 / a0;
    q->z1 = q->z2 = 0.0f;                    /* coefficient setters always start from silence (callers declare SndBq uninitialised) */
}
static void bq_prep(float fc, float Q, float *cw, float *alpha)
{
    if (fc < 10.0f) fc = 10.0f;
    if (fc > SND_RATE * 0.45f) fc = SND_RATE * 0.45f;
    if (Q < 0.2f) Q = 0.2f;
    float w0 = PG_TAU * fc / (float)SND_RATE;
    *cw = cosf(w0); *alpha = sinf(w0) / (2.0f * Q);
}
void snd_bq_lp(SndBq *q, float fc, float Q) { float c, a; bq_prep(fc, Q, &c, &a); bq_set(q, (1 - c) * 0.5f, 1 - c, (1 - c) * 0.5f, 1 + a, -2 * c, 1 - a); }
void snd_bq_hp(SndBq *q, float fc, float Q) { float c, a; bq_prep(fc, Q, &c, &a); bq_set(q, (1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + a, -2 * c, 1 - a); }
void snd_bq_bp(SndBq *q, float fc, float Q) { float c, a; bq_prep(fc, Q, &c, &a); bq_set(q, a, 0, -a, 1 + a, -2 * c, 1 - a); }
void snd_bq_peak(SndBq *q, float fc, float Q, float gain_db)
{
    float c, a; bq_prep(fc, Q, &c, &a);
    float A = powf(10.0f, gain_db / 40.0f);
    bq_set(q, 1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
}

float *snd_scratch(int slot, int n)
{
    static float *buf[4]; static int cap[4];
    if (slot < 0 || slot > 3) slot = 0;
    if (n > cap[slot]) {
        free(buf[slot]);
        buf[slot] = (float *)malloc((size_t)n * sizeof(float));
        cap[slot] = buf[slot] ? n : 0;
        if (!buf[slot]) pg_fatal("boost-rivals: out of memory in audio synthesis");
    }
    memset(buf[slot], 0, (size_t)n * sizeof(float));
    return buf[slot];
}

void snd_xfade_loop(float *buf, int n, int fade)
{
    for (int i = 0; i < fade; i++) {
        float k = (float)(i + 1) / (float)(fade + 1), a = cosf(k * PG_PI * 0.5f), b = sinf(k * PG_PI * 0.5f);
        buf[i] = buf[i] * b + buf[n + i] * a;
    }
}

/* ============================================================================================ registry */
static SndSmp reg[SND_MAX_SMP];
static int nreg;
static int pcm_bytes;

SndSmp *snd_commit(const char *name, const float *buf, int frames, float rms_target, float peak_cap, int loop_a, int loop_b)
{
    if (nreg >= SND_MAX_SMP || frames < 4) pg_fatal("boost-rivals: too many audio samples");
    SndSmp *s = &reg[nreg++];
    memset(s, 0, sizeof *s);
    snprintf(s->name, sizeof s->name, "%s", name);
    int a = loop_b > loop_a ? loop_a : 0, b = loop_b > loop_a ? loop_b : frames;
    double sum = 0; float pk = 0;
    for (int i = a; i < b; i++) sum += (double)buf[i] * buf[i];
    for (int i = 0; i < frames; i++) { float v = fabsf(buf[i]); if (v > pk) pk = v; }
    float rms = (float)sqrt(sum / (double)(b - a));
    float g = 1.0f;
    if (rms_target > 0 && rms > 1e-9f) g = rms_target / rms;
    else if (pk > 1e-9f) g = peak_cap / pk;
    if (pk * g > peak_cap) g = peak_cap / pk;
    s->pcm = (int16_t *)malloc((size_t)frames * sizeof(int16_t));
    if (!s->pcm) pg_fatal("boost-rivals: out of memory making sounds");
    for (int i = 0; i < frames; i++) s->pcm[i] = (int16_t)lrintf(snd_clamp(buf[i] * g, -0.98f, 0.98f) * 32767.0f);
    s->s.pcm = s->pcm; s->s.frames = frames; s->s.rate = SND_RATE;
    if (loop_b > loop_a) { s->s.loop_start = loop_a; s->s.loop_end = loop_b; s->loop = 1; }
    s->peak = pk * g; s->rms = rms * g; s->secs = (float)frames / (float)SND_RATE;
    pcm_bytes += frames * 2;
    return s;
}
int     snd_sample_count(void) { return nreg; }
SndSmp *snd_sample_at(int i) { return (i >= 0 && i < nreg) ? &reg[i] : NULL; }
int     snd_pcm_bytes(void) { return pcm_bytes; }
void    snd_free_all(void)
{
    for (int i = 0; i < nreg; i++) { free(reg[i].pcm); reg[i].pcm = NULL; }
    nreg = 0; pcm_bytes = 0;
    for (int k = 0; k < 4; k++) (void)snd_scratch(k, 1);
}

/* ============================================================================================ voice ledger + offline mirror */
#define NV (SND_CAP + 10)
#define NS 96
typedef struct {
    int used, id, sdk, bus, prio, ending;
    const SndSmp *sm;
    long end_tick;                         /* when an ending voice is gone (ticks) */
    double pos, step, tstep;               /* source frames; source frames per output frame */
    float vol, tvol, gain, dgain;
} Vox;
typedef struct { int used; long due; const SndSmp *s; float pitch, vol, hold_ms, rel_ms; int bus, prio, stop_id; } Sched;
static Vox vx[NV];
static Sched sch[NS];
static int next_id = 1;
static long now_tick;
static SndStats st;

static FILE *dump;
static float bus_gain[2] = { 1, 1 }, bus_tgt[2] = { 1, 1 };

long snd_tick_count(void) { return now_tick; }
void snd_stats_reset(void) { memset(&st, 0, sizeof st); }
const SndStats *snd_stats(void) { return &st; }

void snd_reset(void)
{
    memset(sch, 0, sizeof sch);
    for (int i = 0; i < NV; i++) {
        if (vx[i].used && vx[i].sdk) pg_sample_stop(vx[i].sdk, 5);
        vx[i].used = 0;
    }
    pg_bus_stop(PG_BUS_MUSIC, 5);
    bus_gain[0] = bus_gain[1] = bus_tgt[0] = bus_tgt[1] = 1;
}

static int count_voices(int bus)
{
    int n = 0;
    for (int i = 0; i < NV; i++) if (vx[i].used && (bus < 0 || vx[i].bus == bus)) n++;
    return n;
}
int snd_voices(void) { return count_voices(-1); }
int snd_voices_bus(int bus) { return count_voices(bus); }

static Vox *find(int id)
{
    if (id <= 0) return NULL;
    for (int i = 0; i < NV; i++) if (vx[i].used && vx[i].id == id) return &vx[i];
    return NULL;
}
int snd_alive(int id) { Vox *v = find(id); return v && !v->ending; }

static void kill_voice(Vox *v, float ms)
{
    if (v->sdk) pg_sample_stop(v->sdk, ms);
    v->ending = 1; v->end_tick = now_tick + (long)(ms * 0.06f) + 1;
    v->dgain = -1.0f / (ms * 0.001f * SND_OUT_RATE);
    st.evicted++;
}

/* the lowest-priority voice below `prio` (music: only music voices) that is not already ending; NULL when none */
static Vox *victim(int prio, int music_only)
{
    Vox *best = NULL;
    for (int i = 0; i < NV; i++) {
        Vox *v = &vx[i];
        if (!v->used || v->ending || v->prio >= prio) continue;
        if (music_only && v->bus != PG_BUS_MUSIC) continue;
        if (!best || v->prio < best->prio || (v->prio == best->prio && v->id < best->id)) best = v;
    }
    return best;
}

int snd_play(const SndSmp *s, float pitch, float vol, int bus, int prio)
{
    if (!s || !s->pcm) return 0;
    st.plays++;
    int total = count_voices(-1), music = count_voices(PG_BUS_MUSIC);
    if (bus == PG_BUS_MUSIC) {
        if (music >= SND_MUSIC_MAX || total >= SND_CAP - SND_MUSIC_SLACK) {
            Vox *v = victim(prio, 1);
            if (!v) { st.refused++; return 0; }
            kill_voice(v, 6.0f);
        }
    } else if (total >= SND_CAP) {
        Vox *v = victim(prio, 0);
        if (!v && prio < SP_BOOST) { st.refused++; return 0; }
        if (v) kill_voice(v, 6.0f);
        else st.evicted++;                                  /* an essential sound is allowed over the cap (the SDK keeps 2 spare voices) */
    }
    Vox *slot = NULL;
    for (int i = 0; i < NV; i++) if (!vx[i].used) { slot = &vx[i]; break; }
    if (!slot) { st.refused++; return 0; }
    pitch = snd_clamp(pitch, 0.05f, 16.0f); vol = snd_clamp(vol, 0.0f, SND_MAX_VOL);
    memset(slot, 0, sizeof *slot);
    pg_audio_bus(bus);
    slot->sdk = pg_sample_play(&s->s, pitch, vol);
    pg_audio_bus(PG_BUS_SFX);
    slot->used = 1; slot->id = next_id++; if (next_id <= 0) next_id = 1;
    slot->bus = bus; slot->prio = prio; slot->sm = s;
    slot->step = slot->tstep = (double)pitch * s->s.rate / SND_OUT_RATE;
    slot->vol = slot->tvol = vol;
    slot->gain = 0.0f; slot->dgain = 1.0f / (0.002f * SND_OUT_RATE);
    return slot->id;
}

void snd_stop(int id, float ms)
{
    Vox *v = find(id);
    if (!v || v->ending) return;
    ms = snd_clamp(ms, 3.0f, 3000.0f);
    if (v->sdk) pg_sample_stop(v->sdk, ms);
    v->ending = 1; v->end_tick = now_tick + (long)(ms * 0.06f) + 1;
    v->dgain = -1.0f / (ms * 0.001f * SND_OUT_RATE);
}
void snd_vol(int id, float vol) { Vox *v = find(id); if (!v) return; vol = snd_clamp(vol, 0, SND_MAX_VOL); v->tvol = vol; if (v->sdk) pg_sample_volume(v->sdk, vol); }
void snd_pitch(int id, float p)
{
    Vox *v = find(id); if (!v) return;
    p = snd_clamp(p, 0.05f, 16.0f);
    v->tstep = (double)p * v->sm->s.rate / SND_OUT_RATE;
    if (v->sdk) pg_sample_pitch(v->sdk, p);
}
void snd_bus_volume(int bus, float vol)
{
    if (bus < 0 || bus > 1) return;
    vol = snd_clamp(vol, 0, 1); bus_tgt[bus] = vol; pg_bus_volume(bus, vol);
}
void snd_stop_bus(int bus, float ms)
{
    ms = snd_clamp(ms, 3.0f, 3000.0f);
    for (int i = 0; i < NV; i++) {
        Vox *v = &vx[i];
        if (!v->used || v->bus != bus || v->ending) continue;
        v->ending = 1; v->end_tick = now_tick + (long)(ms * 0.06f) + 1; v->dgain = -1.0f / (ms * 0.001f * SND_OUT_RATE);
    }
    for (int i = 0; i < NS; i++) if (sch[i].used && !sch[i].stop_id && sch[i].bus == bus) sch[i].used = 0;
    pg_bus_stop(bus, ms);
}

/* ---- timed actions */
static void sched_add(const Sched *n)
{
    for (int i = 0; i < NS; i++) if (!sch[i].used) { sch[i] = *n; sch[i].used = 1; return; }
}
void snd_sched(float delay_ms, const SndSmp *s, float pitch, float vol, int bus, int prio, float hold_ms, float rel_ms)
{
    Sched n; memset(&n, 0, sizeof n);
    n.due = now_tick + (long)(delay_ms * 0.06f + 0.5f); n.s = s; n.pitch = pitch; n.vol = vol; n.bus = bus; n.prio = prio;
    n.hold_ms = hold_ms; n.rel_ms = rel_ms;
    sched_add(&n);
}
void snd_stop_at(int id, float after_ms, float rel_ms)
{
    if (id <= 0) return;
    Sched n; memset(&n, 0, sizeof n);
    n.due = now_tick + (long)(after_ms * 0.06f + 0.5f); n.stop_id = id; n.rel_ms = rel_ms;
    sched_add(&n);
}
int snd_play_for(const SndSmp *s, float pitch, float vol, int bus, int prio, float hold_ms, float rel_ms)
{
    int id = snd_play(s, pitch, vol, bus, prio);
    if (id && hold_ms > 0) snd_stop_at(id, hold_ms, rel_ms);
    return id;
}
static void sched_run(void)
{
    for (int i = 0; i < NS; i++) {
        Sched *e = &sch[i];
        if (!e->used || e->due > now_tick) continue;
        e->used = 0;
        if (e->stop_id) snd_stop(e->stop_id, e->rel_ms);
        else snd_play_for(e->s, e->pitch, e->vol, e->bus, e->prio, e->hold_ms, e->rel_ms);
    }
}

static inline float fast_tanh(float x)                      /* the SDK's limiter curve */
{
    if (x > 3.0f) x = 3.0f; else if (x < -3.0f) x = -3.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

/* render one tick (SND_OUT_RATE / 60 frames) of the mirror, mono.  Same arithmetic as pg_audio.c's sample voices. */
static void mirror_tick(void)
{
    const int N = SND_OUT_RATE / 60;
    static int16_t outbuf[SND_OUT_RATE / 60];
    float mix[64];
    for (int base = 0; base < N; base += 64) {
        int n = N - base < 64 ? N - base : 64;
        memset(mix, 0, sizeof mix);
        for (int b = 0; b < 2; b++) bus_gain[b] += (bus_tgt[b] - bus_gain[b]) * 0.02f;
        for (int vi = 0; vi < NV; vi++) {
            Vox *v = &vx[vi];
            if (!v->used) continue;
            const SndSmp *sm = v->sm;
            if (v->step != v->tstep) { double d = v->tstep - v->step; v->step = (fabs(d) < 1e-6) ? v->tstep : v->step + d * 0.25; }
            int lb = sm->s.loop_end, la = sm->s.loop_start;
            for (int i = 0; i < n; i++) {
                long ip = (long)v->pos;
                if (lb) { if (ip >= lb) { v->pos -= (double)(lb - la); ip = (long)v->pos; } }
                else if (ip + 1 >= sm->s.frames) { v->used = 0; break; }
                long ip1 = ip + 1;
                if (lb && ip1 >= lb) ip1 = la;
                float fr = (float)(v->pos - (double)ip);
                float a = (float)sm->pcm[ip], b = (float)sm->pcm[ip1];
                v->vol += (v->tvol - v->vol) * 0.002f;
                mix[i] += (a + (b - a) * fr) * (1.0f / 32768.0f) * v->gain * v->vol * bus_gain[v->bus];
                v->gain += v->dgain;
                if (v->gain >= 1.0f) { v->gain = 1.0f; if (v->dgain > 0) v->dgain = 0; }
                if (v->gain <= 0.0f && v->dgain < 0) { v->used = 0; break; }
                v->pos += v->step;
            }
        }
        for (int i = 0; i < n; i++) {
            float x = mix[i], ax = fabsf(x);
            if (ax > st.pre_peak) st.pre_peak = ax;
            st.pre_rms_acc += x * x; st.pre_n++;
            float y = fast_tanh(x * 0.5f) * 0.85f;
            if (fabsf(y) > st.post_peak) st.post_peak = fabsf(y);
            outbuf[base + i] = (int16_t)(y * 32767.0f);
        }
    }
    fwrite(outbuf, sizeof(int16_t), (size_t)N, dump);
}

void snd_tick(void)
{
    now_tick++;
    sched_run();
    if (dump) mirror_tick();
    else {                                              /* ledger only: advance positions by time */
        for (int i = 0; i < NV; i++) {
            Vox *v = &vx[i];
            if (!v->used) continue;
            v->step = v->tstep;
            v->pos += v->step * (SND_OUT_RATE / 60);
            if (!v->sm->s.loop_end && v->pos + 1 >= v->sm->s.frames) v->used = 0;
        }
    }
    for (int i = 0; i < NV; i++) if (vx[i].used && vx[i].ending && now_tick >= vx[i].end_tick) vx[i].used = 0;
    int all = count_voices(-1), mus = count_voices(PG_BUS_MUSIC);
    st.ticks++; st.sum_all += all; st.sum_music += mus;
    if (all > st.max_all) st.max_all = all;
    if (mus > st.max_music) st.max_music = mus;
    st.hist[all > SND_CAP + 3 ? SND_CAP + 3 : all]++;
}

/* ============================================================================================ dump */
int snd_dump_open(const char *path)
{
    if (dump) fclose(dump);
    dump = fopen(path, "wb");
    return dump != NULL;
}
void snd_dump_close(void) { if (dump) { fclose(dump); dump = NULL; } }
int  snd_dump_active(void) { return dump != NULL; }
static int audiolog = -1;
void snd_dump_marker(const char *what) { if (audiolog < 0) audiolog = getenv("BR_AUDIOLOG") != NULL; if (dump || audiolog) pg_log("audio t=%.2f %s", (double)now_tick / 60.0, what); }

void snd_dump_samples(const char *dir)
{
    char path[512];
    pg_log("audio samples: %d, %.2f MB of PCM", nreg, (double)pcm_bytes / 1048576.0);
    for (int i = 0; i < nreg; i++) {
        const SndSmp *s = &reg[i];
        float seam = 0.0f;
        if (s->loop) {                                   /* the step across the loop point against the largest step inside the loop (pulse trains have steps) */
            int a = s->s.loop_start, b = s->s.loop_end; double mx = 1.0;
            for (int k = a + 1; k < b; k++) { double d = fabs((double)s->pcm[k] - (double)s->pcm[k - 1]); if (d > mx) mx = d; }
            seam = (float)(fabs((double)s->pcm[a] - (double)s->pcm[b - 1]) / mx);
        }
        pg_log("  %-16s %5.2f s  peak %.3f (%6.1f dBFS)  rms %.3f (%6.1f dBFS)%s", s->name, s->secs, s->peak,
               20 * log10f(s->peak + 1e-9f), s->rms, 20 * log10f(s->rms + 1e-9f), s->loop ? "  loop" : "");
        if (s->loop && seam > 1.25f) pg_log("  !! %s: loop seam step is %.2f x the largest step inside the loop", s->name, seam);
        if (!dir) continue;
        snprintf(path, sizeof path, "%s/%s.raw", dir, s->name);
        FILE *f = fopen(path, "wb");
        if (!f) continue;
        fwrite(s->pcm, sizeof(int16_t), (size_t)s->s.frames, f);
        fclose(f);
    }
}

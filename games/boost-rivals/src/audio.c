/* audio.c - the basic soundscape (T6 refines it): a synthesised engine loop pitched by revs and gears, wind, tyre squeal,
 * barrier scrape (continuous loops whose volume follows the car), wall thump / landing thump and the boost whoosh (one shots).
 * Everything is mono 16-bit PCM made once in init and played with pg_sample_*; all on the default bus, volumes <= 0.8.
 * Audio may be missing (handles are 0): the game runs the same in silence. */
#include "br.h"

#include <stdlib.h>
#include <string.h>

#define RATE 24000

enum { S_ENGINE, S_WIND, S_SQUEAL, S_SCRAPE, S_THUMP, S_WHOOSH, S_COUNT };
static PG_Sample smp[S_COUNT];
static int16_t *pcm[S_COUNT];
static int h_engine, h_wind, h_squeal, h_scrape;
static float rpm_s, vol_engine, vol_wind, vol_squeal, vol_scrape;
static int started;
static uint32_t rng = 0x1234567u;

static float frand(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng & 0xFFFFFF) / 8388608.0f - 1.0f; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int16_t to16(float v) { v = clampf(v, -1.0f, 1.0f); return (int16_t)(v * 30000.0f); }

static int alloc_sample(int id, int frames)
{
    pcm[id] = (int16_t *)calloc((size_t)frames, sizeof(int16_t));
    if (!pcm[id]) return -1;
    smp[id].pcm = pcm[id]; smp[id].frames = frames; smp[id].rate = RATE;
    return 0;
}

/* make a noise buffer loop without a click: blend the tail into the head */
static void loop_noise(float *buf, int n, int fade)
{
    for (int i = 0; i < fade; i++) { float k = (float)i / (float)fade; buf[i] = buf[n + i] * (1.0f - k) + buf[i] * k; }
}

static int make_engine(void)
{
    const int N = 2400;                              /* 8 cycles of 80 Hz at 24 kHz: seamless */
    if (alloc_sample(S_ENGINE, N)) return -1;
    for (int i = 0; i < N; i++) {
        float t = (float)i / (float)RATE, ph = PG_TAU * 80.0f * t, v = 0;
        static const float A[9] = { 1.0f, 0.62f, 0.78f, 0.34f, 0.40f, 0.18f, 0.22f, 0.10f, 0.09f };
        for (int h = 0; h < 9; h++) v += A[h] * sinf(ph * (float)(h + 1) + 0.6f * (float)h * sinf(PG_TAU * 40.0f * t));
        v += 0.35f * sinf(PG_TAU * 40.0f * t);                        /* firing-order rumble */
        v *= 0.30f * (1.0f + 0.25f * sinf(PG_TAU * 160.0f * t));       /* cylinder pulse */
        pcm[S_ENGINE][i] = to16(tanhf(v * 1.4f) * 0.8f);
    }
    smp[S_ENGINE].loop_start = 0; smp[S_ENGINE].loop_end = N;
    return 0;
}

static int make_noise_loop(int id, int seconds_x10, float lp, float hp, float gain)
{
    int n = RATE * seconds_x10 / 10, fade = 2400;
    float *b = (float *)malloc((size_t)(n + fade) * sizeof(float));
    if (!b) return -1;
    if (alloc_sample(id, n)) { free(b); return -1; }
    float y = 0, z = 0;
    for (int i = 0; i < n + fade; i++) { y += (frand() - y) * lp; z += (y - z) * hp; b[i] = (y - z) * gain; }
    loop_noise(b, n, fade);
    for (int i = 0; i < n; i++) pcm[id][i] = to16(b[i]);
    free(b);
    smp[id].loop_start = 0; smp[id].loop_end = n;
    return 0;
}

static int make_squeal(void)
{
    int n = RATE;                                     /* 1 s; 700 Hz fundamental = 700 whole cycles */
    if (alloc_sample(S_SQUEAL, n)) return -1;
    float nz = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE;
        float wob = 1.0f + 0.04f * sinf(PG_TAU * 5.0f * t);
        float v = sinf(PG_TAU * 700.0f * t + 1.6f * sinf(PG_TAU * 3.0f * t)) * 0.45f + sinf(PG_TAU * 1050.0f * t) * 0.18f * wob;
        nz += (frand() - nz) * 0.25f;
        pcm[S_SQUEAL][i] = to16((v + nz * 0.55f) * 0.5f);
    }
    smp[S_SQUEAL].loop_start = 0; smp[S_SQUEAL].loop_end = n;
    return 0;
}

static int make_thump(void)
{
    int n = RATE * 3 / 10;
    if (alloc_sample(S_THUMP, n)) return -1;
    float ph = 0, nz = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE, f = 40.0f + 90.0f * expf(-t * 22.0f);
        ph += PG_TAU * f / (float)RATE;
        float env = expf(-t * 14.0f), env2 = expf(-t * 45.0f);
        nz += (frand() - nz) * 0.35f;
        float v = sinf(ph) * env * 0.9f + nz * env2 * 0.8f;
        float att = clampf(t * 600.0f, 0, 1);
        pcm[S_THUMP][i] = to16(tanhf(v * 1.3f) * att);
    }
    return 0;
}

static int make_whoosh(void)
{
    int n = RATE * 11 / 10;
    if (alloc_sample(S_WHOOSH, n)) return -1;
    float y = 0, z = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)RATE, k = t / 1.1f;
        float lp = 0.05f + 0.28f * sinf(PG_PI * clampf(k, 0, 1)) ;               /* the filter opens and closes */
        float env = sinf(PG_PI * clampf(k, 0, 1)); env *= env;
        y += (frand() - y) * lp; z += (y - z) * 0.01f;
        float tone = sinf(PG_TAU * (120.0f + 220.0f * k) * t) * 0.18f;
        pcm[S_WHOOSH][i] = to16(((y - z) * 1.8f + tone) * env * 0.8f);
    }
    return 0;
}

int br_audio_init(void)
{
    memset(smp, 0, sizeof smp); memset(pcm, 0, sizeof pcm);
    h_engine = h_wind = h_squeal = h_scrape = 0; started = 0; rpm_s = 0.0f;
    vol_engine = vol_wind = vol_squeal = vol_scrape = 0;
    if (make_engine() || make_noise_loop(S_WIND, 20, 0.22f, 0.02f, 3.0f) || make_squeal() || make_noise_loop(S_SCRAPE, 10, 0.55f, 0.15f, 2.2f)
        || make_thump() || make_whoosh())
        pg_fatal("boost-rivals: out of memory making sounds");
    return 0;
}

/* gear model: engine revs (0..1) from road speed, shifting through six gears */
static float revs_for(float speed, float throttle)
{
    static const float G[7] = { 0, 18, 34, 50, 64, 78, 100 };
    float u = fabsf(speed);
    int g = 5;
    for (int i = 0; i < 6; i++) if (u < G[i + 1]) { g = i; break; }
    float f = clampf((u - G[g]) / (G[g + 1] - G[g]), 0, 1);
    float r = 0.30f + 0.70f * f;
    if (g == 0) r = 0.12f + 0.88f * f;
    return r * (0.82f + 0.18f * throttle);
}

static void set_vol(int h, float *cur, float target)
{
    *cur += (target - *cur) * 0.25f;
    if (h) pg_sample_volume(h, *cur);
}

void br_audio_update(void)
{
    const BR_Game *g = br_game();
    const BR_Car *p = br_player();
    int live = g->mode == BR_MODE_DRIVE;
    if (!started) {
        h_engine = pg_sample_play(&smp[S_ENGINE], 0.7f, 0.0f);
        h_wind = pg_sample_play(&smp[S_WIND], 1.0f, 0.0f);
        h_squeal = pg_sample_play(&smp[S_SQUEAL], 1.0f, 0.0f);
        h_scrape = pg_sample_play(&smp[S_SCRAPE], 1.0f, 0.0f);
        started = 1;
    }
    float thr = p->ctl.throttle;
    if (p->flags & BR_CF_BOOSTING) thr = 1.0f;
    float rpm_t = live ? revs_for(p->speed, thr) : 0.0f;
    rpm_s += (rpm_t - rpm_s) * 0.18f;
    float pitch = 0.62f + 2.0f * rpm_s + (p->flags & BR_CF_BOOSTING ? 0.12f : 0.0f);
    if (h_engine) pg_sample_pitch(h_engine, pitch);
    float tun = br_track_tunnel(p->s);
    float v = clampf(fabsf(p->speed) / (BR_VTOP * BR_BOOST_SPEED), 0, 1);
    float eng = live ? (0.20f + 0.18f * thr + 0.10f * rpm_s) * (1.0f + 0.3f * tun) : 0.0f;
    set_vol(h_engine, &vol_engine, clampf(eng, 0, 0.6f));
    if (h_wind) pg_sample_pitch(h_wind, 0.8f + 0.6f * v);
    set_vol(h_wind, &vol_wind, live ? clampf(v * v * 0.55f * (1.0f + 0.2f * tun), 0, 0.6f) : 0.0f);

    float slide = 0;
    if (!(p->flags & BR_CF_AIRBORNE)) {
        slide = clampf((fabsf(p->slip) - 0.07f) * 3.5f, 0, 1) * clampf(fabsf(p->speed) / 30.0f, 0, 1);
        slide = fmaxf(slide, clampf((fabsf(p->lat_g) - 0.9f) * 0.6f, 0, 0.5f));
    }
    if (h_squeal) pg_sample_pitch(h_squeal, 0.85f + 0.35f * v);
    set_vol(h_squeal, &vol_squeal, live ? slide * 0.38f : 0.0f);
    int scr = (p->flags & BR_CF_SCRAPING) != 0;
    if (h_scrape) pg_sample_pitch(h_scrape, 0.8f + 0.5f * v);
    set_vol(h_scrape, &vol_scrape, live && scr ? clampf(0.25f + fabsf(p->speed) / 90.0f * 0.4f, 0, 0.6f) : 0.0f);

    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->a != BR_PLAYER) continue;
        switch (e->kind) {
        case EV_HIT_WALL: pg_sample_play(&smp[S_THUMP], 0.8f + 0.3f * pg_randf(), clampf(0.25f + e->value / 18.0f, 0.25f, 0.8f)); break;
        case EV_LAND:     if (e->value > 3.0f) pg_sample_play(&smp[S_THUMP], 0.55f, clampf(0.2f + e->value / 22.0f, 0.2f, 0.7f)); break;
        case EV_BOOST_START: pg_sample_play(&smp[S_WHOOSH], 1.0f, 0.6f); break;
        default: break;
        }
    }
}

void br_audio_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

void br_audio_shutdown(void)
{
    if (h_engine) pg_sample_stop(h_engine, 50);
    if (h_wind) pg_sample_stop(h_wind, 50);
    if (h_squeal) pg_sample_stop(h_squeal, 50);
    if (h_scrape) pg_sample_stop(h_scrape, 50);
    h_engine = h_wind = h_squeal = h_scrape = 0;
    for (int i = 0; i < S_COUNT; i++) { free(pcm[i]); pcm[i] = NULL; smp[i].pcm = NULL; }
}

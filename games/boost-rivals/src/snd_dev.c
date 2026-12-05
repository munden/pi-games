/* snd_dev.c - developer tooling for the audio (T6).  Nothing here runs unless an environment variable is set:
 *
 *   BR_AUDIODUMP=<path>          the mirror mixer writes what the game plays as mono s16le at 48 kHz.  ONLY the game writes this file,
 *                                and only when the variable is set; with BR_AUDIOTEST every scenario gets <path>.<scenario>.raw.
 *   BR_AUDIODUMP_SAMPLES=<dir>   every synthesised sample as <dir>/<name>.raw (mono s16le, 24 kHz) and the sample table in the log.
 *   BR_AUDIOTEST=<list>          comma list of scenarios (or "all") driven through the REAL audio code: they set the car array, queue
 *                                events with br_event(), call br_audio_update()/br_music_update() once per tick and restore the game
 *                                state afterwards.  Used for the evidence in README "Audio (T6)".  Names: see SCENARIOS below.
 *   BR_AUDIOTEST_MUSIC_SECS=<n>  length of the music scenarios (default 90 s).
 *
 * The scenarios run once, inside the first br_music_update() (everything is initialised by then), headless or not. */
#include "snd_synth.h"
#include "snd_tracks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *dump_base;
static int         ran, running;
static char        cur_name[48];
static double upd_sum, upd_max; static long upd_n;       /* wall time of br_audio_update + br_music_update (no mirror: measured only without a dump) */

void snd_dev_init(void)
{
    const char *d = getenv("BR_AUDIODUMP"), *dir = getenv("BR_AUDIODUMP_SAMPLES");
    dump_base = (d && *d) ? d : NULL;
    ran = running = 0;
    if (dir && *dir) snd_dump_samples(dir);
    else if (getenv("BR_AUDIOTEST") || dump_base) snd_dump_samples(NULL);
    if (dump_base && !getenv("BR_AUDIOTEST")) {
        if (snd_dump_open(dump_base)) pg_log("audio: dumping the mixdown to %s (mono s16le, 48 kHz)", dump_base);
        else pg_log("audio: cannot open %s", dump_base);
    }
}

static void print_stats(const char *what)
{
    const SndStats *s = snd_stats();
    if (!s->ticks) return;
    double rms = s->pre_n ? sqrt((double)s->pre_rms_acc / (double)s->pre_n) : 0.0;
    pg_log("audio stats [%s]: %ld ticks, voices mean %.1f max %d (music mean %.1f max %d), plays %ld refused %ld evicted %ld, "
           "pre-master peak %.3f rms %.3f, post-limiter peak %.3f",
           what, s->ticks, s->sum_all / (double)s->ticks, s->max_all, s->sum_music / (double)s->ticks, s->max_music,
           s->plays, s->refused, s->evicted, (double)s->pre_peak, rms, (double)s->post_peak);
    if (upd_n && !dump_base) pg_log("audio update cost [%s]: mean %.4f ms, max %.4f ms per tick (audio + music, this machine)", what, upd_sum / (double)upd_n, upd_max);
    upd_sum = upd_max = 0; upd_n = 0;
    char line[256]; int n = 0;
    for (int i = 0; i < SND_CAP + 4; i++) if (s->hist[i]) n += snprintf(line + n, sizeof line - (size_t)n, " %d:%d", i, s->hist[i]);
    pg_log("audio voice histogram [%s] (voices:ticks)%s", what, line);
}

void snd_dev_shutdown(void)
{
    if (!snd_dump_active() && !snd_stats()->ticks) return;
    if (dump_base || getenv("BR_AUDIOTEST")) print_stats("whole run");
    snd_dump_close();
}

/* ================================================================== scenario plumbing */
static BR_Car  saved_cars[BR_MAX_CARS];
static float   saved_scale;
static int     saved_mode;

static void tick(void)
{
    uint64_t t0 = SDL_GetPerformanceCounter();
    br_audio_update();
    br_music_update();
    double ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / (double)SDL_GetPerformanceFrequency();
    upd_sum += ms; upd_n++; if (ms > upd_max) upd_max = ms;
    br_events_clear();
}
static void ticks(int n) { for (int i = 0; i < n; i++) tick(); }
static void secs(float s) { ticks((int)(s * 60.0f + 0.5f)); }

static BR_Car *place(int idx, int role, float s, float d, float speed, int dir)
{
    BR_Car *c = &br_cars()[idx];
    memset(c, 0, sizeof *c);
    c->role = role; c->index = idx; c->dir = dir; c->s = br_track_wrap(s); c->d = d; c->speed = speed; c->mass = 1.0f;
    c->hd = br_handling(0); c->lap = 1; c->boost_cap = 1.0f;
    c->last_hit_by = -1;
    c->pos = br_track_world(c->s, d);
    return c;
}
static void advance(BR_Car *c)
{
    c->s = br_track_wrap(c->s + c->speed * (float)c->dir * br_dt());
    c->pos = br_track_world(c->s, c->d);
}
static void begin_scn(const char *name)
{
    snprintf(cur_name, sizeof cur_name, "%s", name);
    if (dump_base) {
        char path[600];
        snprintf(path, sizeof path, "%s.%s.raw", dump_base, name);
        if (!snd_dump_open(path)) pg_log("audio: cannot open %s", path);
    }
    snd_stats_reset();
    memset(br_cars(), 0, sizeof saved_cars);
    br_set_mode(BR_MODE_DRIVE);
    br_set_timescale(1.0f);
    br_music_stop();
    pg_log("audio scenario: %s", name);
}
static void end_scn(void)
{
    secs(0.5f);
    print_stats(cur_name);
    snd_dump_close();
    snd_stop_bus(PG_BUS_SFX, 30.0f);
    snd_stop_bus(PG_BUS_MUSIC, 30.0f);
    br_audio_crashcam(0); br_audio_rivalcam(0); br_audio_slowmo(1.0f);
    ticks(30);
}

static float vmax_of(const BR_Car *p) { return (p->hd ? p->hd->top_speed : BR_VTOP) * (p->hd ? p->hd->boost_speed : BR_BOOST_SPEED); }

/* ================================================================== scenarios */
static void scn_engine(int cls)
{
    char nm[32]; snprintf(nm, sizeof nm, "engine-%s", cls == 0 ? "compact" : cls == 1 ? "sport" : "super");
    begin_scn(nm);
    BR_Car *p = place(0, BR_ROLE_PLAYER, 200.0f, 0.0f, 0.0f, 1);
    br_audio_set_class(0, cls);
    float vmax = vmax_of(p);
    p->ctl.throttle = 1.0f;
    snd_dump_marker("idle");
    p->ctl.throttle = 0.0f; secs(1.5f);
    snd_dump_marker("launch and pull through the gears");
    p->ctl.throttle = 1.0f;
    for (int i = 0; i < 60 * 16; i++) {                           /* standing start to the redline of the top gear */
        float want = 0.99f * vmax * (1.0f - expf(-(float)i / 60.0f / 6.0f));
        p->speed += (want - p->speed) * 0.02f; advance(p); tick();
    }
    snd_dump_marker("limiter");
    for (int i = 0; i < 60 * 2; i++) { p->speed = vmax * 1.01f; advance(p); tick(); }
    snd_dump_marker("lift off: overrun");
    p->ctl.throttle = 0.0f;
    for (int i = 0; i < 60 * 3; i++) { p->speed *= 0.995f; advance(p); tick(); }
    snd_dump_marker("back on the power (kick down to a lower gear)");
    p->ctl.throttle = 1.0f;
    for (int i = 0; i < 60 * 3; i++) { p->speed += 0.2f; advance(p); tick(); }
    snd_dump_marker("boost: kick, turbine, flutter");
    p->flags |= BR_CF_BOOSTING; p->boost_fx = 1.0f;
    br_event(EV_BOOST_START, 0, -1, 1.0f); tick();
    for (int i = 0; i < 60 * 3; i++) { p->burn_time += br_dt(); p->speed = fminf(p->speed + 0.5f, vmax); advance(p); tick(); }
    p->flags &= ~(uint32_t)BR_CF_BOOSTING; p->boost_fx = 0.0f;
    br_event(EV_BOOST_END, 0, -1, 3.0f); tick();
    secs(2.0f);
    end_scn();
}

static void scn_road(void)
{
    begin_scn("road");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 300.0f, 0.0f, 50.0f, 1);
    float vmax = vmax_of(p);
    p->ctl.throttle = 0.7f;
    snd_dump_marker("cruise: wind and engine"); for (int i = 0; i < 60 * 3; i++) { p->speed = 50.0f; advance(p); tick(); }
    snd_dump_marker("grip limit: squeal");
    for (int i = 0; i < 60 * 3; i++) { p->slip = 0.18f * sinf((float)i * 0.05f); p->lat_g = 1.1f; advance(p); tick(); }
    snd_dump_marker("drift: scrub"); p->flags |= BR_CF_DRIFTING;
    br_event(EV_DRIFT, 0, -1, 50.0f);
    for (int i = 0; i < 60 * 3; i++) { p->slip = 0.35f; p->lat_g = 1.0f; advance(p); tick(); }
    p->flags &= ~(uint32_t)BR_CF_DRIFTING; p->slip = 0; p->lat_g = 0;
    br_event(EV_DRIFT_END, 0, -1, 3.0f);
    snd_dump_marker("verge: gravel"); p->flags |= BR_CF_ON_VERGE;
    for (int i = 0; i < 60 * 3; i++) { advance(p); tick(); }
    p->flags &= ~(uint32_t)BR_CF_ON_VERGE;
    snd_dump_marker("kerb rattle");
    {   float dk = 0;                                                  /* the first lateral offset whose surface is the kerb */
        for (float d = 0; d < 20.0f; d += 0.25f) if (br_track_surface(p->s, d) == BR_SURF_KERB) { dk = d; break; }
        p->d = dk; p->pos = br_track_world(p->s, dk);
        for (int i = 0; i < 60 * 3; i++) { advance(p); tick(); }
        p->d = 0; p->pos = br_track_world(p->s, 0); }
    snd_dump_marker("wall scrape with sparks"); p->flags |= BR_CF_SCRAPING;
    for (int i = 0; i < 60 * 3; i++) { br_event(EV_SCRAPE, 0, -1, 30.0f); advance(p); tick(); }
    p->flags &= ~(uint32_t)BR_CF_SCRAPING;
    snd_dump_marker("jump and landing"); p->flags |= BR_CF_AIRBORNE;
    secs(0.7f);
    p->flags &= ~(uint32_t)BR_CF_AIRBORNE; br_event(EV_LAND, 0, -1, 9.0f); br_event(EV_AIR, 0, -1, 0.7f); tick();
    secs(1.5f);
    float s0 = 0, s1 = 0;
    if (br_track_feature(BR_TF_TUNNEL, 0, &s0, &s1)) {
        snd_dump_marker("tunnel: bed and slapback");
        p->s = br_track_wrap(s0 - 80.0f); p->speed = 0.8f * vmax; p->ctl.throttle = 1.0f;
        for (int i = 0; i < 60 * 9; i++) { advance(p); tick(); }
    } else pg_log("audio scenario road: no tunnel on this track");
    end_scn();
}

static void scn_impacts(void)
{
    begin_scn("impacts");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 400.0f, 0.0f, 45.0f, 1);
    p->ctl.throttle = 0.6f;
    const float st[] = { 0.1f, 0.35f, 0.65f, 0.95f };
    for (int k = 0; k < 4; k++) {
        snd_dump_marker("wall hit");
        br_event(EV_HIT_WALL, 0, -1, st[k] * 22.0f); tick();
        for (int i = 0; i < 60 * 2; i++) { advance(p); tick(); }
    }
    snd_dump_marker("car to car shunt");
    place(8, BR_ROLE_TRAFFIC, p->s + 2.0f, 2.0f, 40.0f, 1);
    br_event(EV_HIT_CAR, 0, 8, 12.0f); tick(); secs(1.5f);
    br_event(EV_HIT_CAR, 0, 8, 28.0f); tick(); secs(2.0f);
    snd_dump_marker("debris"); br_audio_debris(0.7f, p->pos); secs(2.0f);
    snd_dump_marker("landing"); br_event(EV_LAND, 0, -1, 4.0f); tick(); secs(1.0f);
    br_event(EV_LAND, 0, -1, 13.0f); tick(); secs(1.5f);
    end_scn();
}

/* the ducks without any wreck sample: how deep, how fast back.  Steady engine + city music + rival; read the levels from the dump. */
static void scn_ducks(void)
{
    begin_scn("ducks");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 1200.0f, 0.0f, 55.0f, 1);
    p->ctl.throttle = 0.7f;
    place(1, BR_ROLE_RIVAL, 1200.0f + 25.0f, 3.0f, 55.0f, 1)->ctl.throttle = 0.7f;
    br_music_play(BR_TRK_COAST);
    BR_Car *r1 = &br_cars()[1];
    for (int i = 0; i < 60 * 8; i++) { advance(p); advance(r1); tick(); }
    snd_dump_marker("steady state ends: crash camera on at t=8 s");
    br_audio_crashcam(1);
    for (int i = 0; i < 60 * 6; i++) { advance(p); advance(r1); tick(); }
    snd_dump_marker("crash camera off at t=14 s (released over 0.5 s)");
    br_audio_crashcam(0);
    for (int i = 0; i < 60 * 6; i++) { advance(p); advance(r1); tick(); }
    snd_dump_marker("rival camera on at t=20 s");
    br_audio_rivalcam(1);
    for (int i = 0; i < 60 * 4; i++) { advance(p); advance(r1); tick(); }
    snd_dump_marker("rival camera off at t=24 s");
    br_audio_rivalcam(0);
    for (int i = 0; i < 60 * 4; i++) { advance(p); advance(r1); tick(); }
    snd_dump_marker("slow motion 0.3 at t=28 s, normal at t=32 s");
    br_set_timescale(0.3f); br_audio_slowmo(0.3f);
    for (int i = 0; i < 60 * 4; i++) { advance(p); advance(r1); tick(); }
    br_set_timescale(1.0f); br_audio_slowmo(1.0f);
    secs(4.0f);
    end_scn();
}

static void scn_wreck(void)
{
    begin_scn("wreck");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 500.0f, 0.0f, 70.0f, 1);
    p->ctl.throttle = 1.0f;
    br_music_play(BR_TRK_CITY);
    secs(3.0f);
    snd_dump_marker("player wreck: crash camera, ducks");
    p->flags |= BR_CF_WRECKED; br_event(EV_HIT_WALL, 0, -1, 24.0f); br_event(EV_WRECK, 0, -1, (float)BR_WRECK_WALL);
    br_set_timescale(0.3f); br_audio_slowmo(0.3f); br_audio_crashcam(1);
    for (int i = 0; i < 60 * 3; i++) { p->speed *= 0.99f; advance(p); tick(); if (i % 40 == 10) br_audio_debris(0.6f, p->pos); }
    snd_dump_marker("respawn: back in 0.5 s");
    br_set_timescale(1.0f); br_audio_slowmo(1.0f); br_audio_crashcam(0);
    p->flags &= ~(uint32_t)BR_CF_WRECKED; p->speed = 25.0f; p->wreck_t = 0;
    br_audio_respawn(); br_event(EV_BOOST_END, 0, -1, 0.0f); br_audio_sting(BR_STING_RESPAWN);
    secs(4.0f);
    end_scn();
}

static void scn_rivals(void)
{
    begin_scn("rivals");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 600.0f, 0.0f, 60.0f, 1);
    p->ctl.throttle = 0.9f;
    br_music_play(BR_TRK_COAST);
    BR_Car *r1 = place(1, BR_ROLE_RIVAL, 600.0f - 90.0f, 3.0f, 72.0f, 1);
    BR_Car *r2 = place(2, BR_ROLE_RIVAL, 600.0f + 60.0f, -3.0f, 50.0f, 1);
    r1->ctl.throttle = r2->ctl.throttle = 1.0f;
    snd_dump_marker("rival overtakes (distance and Doppler)");
    for (int i = 0; i < 60 * 8; i++) { advance(p); advance(r1); advance(r2); tick(); }
    snd_dump_marker("rival wreck cutaway, then the boom");
    r1->flags |= BR_CF_WRECKED;
    br_event(EV_WRECK, 1, 0, (float)BR_WRECK_SHUNT); br_event(EV_TAKEDOWN, 0, 1, 0); br_event(EV_REWARD, 0, BR_RW_TAKEDOWN, 1.0f); tick();
    for (int i = 0; i < 60 * 6; i++) { advance(p); advance(r2); tick(); }
    end_scn();
}

static void scn_traffic(void)
{
    begin_scn("traffic");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 700.0f, 0.0f, 65.0f, 1);
    p->ctl.throttle = 0.8f;
    BR_Car *t1 = place(8, BR_ROLE_TRAFFIC, 700.0f + 70.0f, 4.0f, 28.0f, 1);
    BR_Car *t2 = place(9, BR_ROLE_TRAFFIC, 700.0f + 400.0f, -4.0f, 30.0f, -1);
    BR_Car *t3 = place(10, BR_ROLE_TRAFFIC, 700.0f + 150.0f, 0.0f, 22.0f, 1);
    t3->mass = 6.0f; t3->half_len = 6.0f;
    snd_dump_marker("pass: pitch drop, near miss, horn");
    for (int i = 0; i < 60 * 14; i++) {
        advance(p); advance(t1); advance(t2); advance(t3);
        if (i == 60 * 2 + 40) { br_event(EV_NEAR_MISS, 0, 8, 1.4f); br_event(EV_REWARD, 0, BR_RW_NEAR_MISS, 1.0f); }
        if (i == 60 * 6) { br_event(EV_NEAR_MISS, 0, 9, 1.0f); }
        if (i == 60 * 8) { br_event(EV_NEAR_MISS, 0, 10, 2.0f); }
        tick();
    }
    end_scn();
}

static void scn_stings(void)
{
    begin_scn("stings");
    place(0, BR_ROLE_PLAYER, 800.0f, 0.0f, 0.0f, 1);
    if (!getenv("BR_AUDIOTEST_SOLO")) br_music_play(BR_TRK_COAST);      /* BR_AUDIOTEST_SOLO=1: the stings alone, for level measurements */
    secs(2.0f);
    for (int g = 0; g < 4; g++) { snd_dump_marker("reward grade"); br_audio_reward(g); secs(1.6f); }
    static const char *nm[BR_STING_COUNT] = { "lap", "finish", "medal bronze", "medal silver", "medal gold", "start", "takedown", "respawn", "unlock" };
    for (int k = 0; k < BR_STING_COUNT; k++) { snd_dump_marker(nm[k]); br_audio_sting(k); secs(k == BR_STING_FINISH ? 4.0f : 3.0f); }
    snd_dump_marker("boom"); br_audio_boom(); secs(2.5f);
    snd_dump_marker("results sting then the menu loop"); br_music_results(BR_TRK_MENU); secs(14.0f);
    end_scn();
}

static void scn_music(int trk)
{
    static const char *nm[BR_TRK_COUNT] = { "music-coast", "music-city", "music-mountain", "music-menu" };
    begin_scn(nm[trk]);
    {   const SndTrack *t = &snd_tracks[trk]; int bars = 0;
        for (int i = 0; i < t->nsect; i++) bars += t->sect[i].bars;
        pg_log("audio track %s: %d bpm, tonic pitch class %d, %d sections, %d bars, one pass %.1f s, bus gain %.2f", t->name, t->bpm, t->tonic_pc, t->nsect, bars, (double)bars * 4.0 * 60.0 / (double)t->bpm, (double)t->gain); }
    place(0, BR_ROLE_PLAYER, 900.0f, 0.0f, 0.0f, 1);
    br_set_mode(BR_MODE_PAUSED);                                  /* the track alone: no engine */
    br_music_play(trk);
    const char *e = getenv("BR_AUDIOTEST_MUSIC_SECS");
    float len = e ? (float)atof(e) : 90.0f;
    if (len < 5.0f) len = 5.0f;
    br_audio_update(); br_set_mode(BR_MODE_DRIVE);
    secs(len);
    snd_dump_marker("music disabled"); br_music_set_enabled(0); secs(1.5f);
    snd_dump_marker("music enabled again"); br_music_set_enabled(1); secs(2.0f);
    end_scn();
}

/* everything at once: the loudest the mix can reasonably get */
static void scn_worst(void)
{
    begin_scn("worst");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 1000.0f, 0.0f, 0.0f, 1);
    br_audio_set_class(0, BR_ENG_SUPER);
    float vmax = vmax_of(p);
    br_music_play(BR_TRK_CITY);
    BR_Car *r1 = place(1, BR_ROLE_RIVAL, 1000.0f + 10.0f, 3.0f, 0.9f * vmax, 1);
    BR_Car *r2 = place(2, BR_ROLE_RIVAL, 1000.0f - 12.0f, -3.0f, 0.9f * vmax, 1);
    BR_Car *t1 = place(8, BR_ROLE_TRAFFIC, 1000.0f + 40.0f, 4.0f, 25.0f, 1);
    float s0 = 0, s1 = 0;
    if (br_track_feature(BR_TF_TUNNEL, 0, &s0, &s1)) {
        p->s = s0 + 40.0f; r1->s = p->s + 10.0f; r2->s = p->s - 12.0f; t1->s = p->s + 40.0f;
    }
    p->ctl.throttle = 1.0f; r1->ctl.throttle = r2->ctl.throttle = 1.0f;
    p->flags |= BR_CF_BOOSTING; p->boost_fx = 1.0f; p->speed = vmax;
    br_event(EV_BOOST_START, 0, -1, 1.0f); tick();
    for (int i = 0; i < 60 * 10; i++) {
        p->burn_time += br_dt();
        p->flags |= BR_CF_DRIFTING | BR_CF_SCRAPING; p->slip = 0.3f; p->lat_g = 1.4f;
        advance(p); advance(r1); advance(r2); advance(t1);
        if (i % 50 == 0) { br_event(EV_SCRAPE, 0, -1, 40.0f); br_audio_reward(2); }
        if (i == 120) { br_event(EV_NEAR_MISS, 0, 8, 1.0f); br_event(EV_HIT_CAR, 0, 1, 25.0f); }
        if (i == 240) { br_event(EV_HIT_WALL, 0, -1, 24.0f); }
        tick();
    }
    snd_dump_marker("worst: player wreck on top of everything");
    p->flags |= BR_CF_WRECKED; p->flags &= ~(uint32_t)(BR_CF_BOOSTING | BR_CF_DRIFTING | BR_CF_SCRAPING);
    br_event(EV_WRECK, 0, -1, (float)BR_WRECK_WALL); br_event(EV_HIT_WALL, 0, -1, 24.0f); br_event(EV_HIT_CAR, 0, 8, 30.0f); tick();
    br_audio_debris(1.0f, p->pos);
    secs(6.0f);
    end_scn();
}

/* a scripted lap: speed changes, drifts, near misses, wrecks of rivals; gives the voice-count statistics */
static void scn_lap(void)
{
    begin_scn("lap");
    BR_Car *p = place(0, BR_ROLE_PLAYER, 0.0f, 0.0f, 20.0f, 1);
    float vmax = vmax_of(p);
    br_music_play(BR_TRK_COAST);
    BR_Car *r1 = place(1, BR_ROLE_RIVAL, 40.0f, 3.0f, 60.0f, 1);
    BR_Car *r2 = place(2, BR_ROLE_RIVAL, -60.0f, -3.0f, 58.0f, 1);
    BR_Car *t[5];
    for (int i = 0; i < 5; i++) t[i] = place(8 + i, BR_ROLE_TRAFFIC, 150.0f + 260.0f * (float)i, (i & 1) ? 4.0f : -4.0f, 22.0f + 4.0f * (float)i, (i & 1) ? -1 : 1);
    int n = 70 * 60;
    for (int i = 0; i < n; i++) {
        float ph = (float)i / 60.0f;
        float want = (0.55f + 0.35f * sinf(ph * 0.35f)) * vmax;
        p->ctl.throttle = want > p->speed ? 1.0f : 0.0f;
        p->speed += (want - p->speed) * 0.03f;
        r1->speed = 55.0f + 15.0f * sinf(ph * 0.21f); r2->speed = 57.0f + 12.0f * sinf(ph * 0.17f + 1.0f);
        int drift = fmodf(ph, 13.0f) > 9.0f;
        if (drift) { p->flags |= BR_CF_DRIFTING; p->slip = 0.3f; p->lat_g = 1.1f; } else { p->flags &= ~(uint32_t)BR_CF_DRIFTING; p->slip = 0.02f; p->lat_g = 0.2f; }
        int boost = fmodf(ph, 17.0f) > 12.0f;
        if (boost && !(p->flags & BR_CF_BOOSTING)) { p->flags |= BR_CF_BOOSTING; p->boost_fx = 1; p->burn_time = 0; br_event(EV_BOOST_START, 0, -1, 1.0f); }
        if (!boost && (p->flags & BR_CF_BOOSTING)) { p->flags &= ~(uint32_t)BR_CF_BOOSTING; p->boost_fx = 0; br_event(EV_BOOST_END, 0, -1, 5.0f); }
        if (boost) p->burn_time += br_dt();
        if (fmodf(ph, 11.0f) > 10.97f) { br_event(EV_NEAR_MISS, 0, 8 + (i / 700) % 5, 1.5f); br_event(EV_REWARD, 0, BR_RW_NEAR_MISS, 1.0f); }
        if (i == 60 * 30) { r1->flags |= BR_CF_WRECKED; br_event(EV_WRECK, 1, 0, (float)BR_WRECK_SHUNT); br_event(EV_TAKEDOWN, 0, 1, 0); }
        if (i == 60 * 31) r1->flags &= ~(uint32_t)BR_CF_WRECKED;
        if (i == 60 * 50) br_event(EV_LAP, 0, -1, 49.0f);
        advance(p); advance(r1); advance(r2); for (int k = 0; k < 5; k++) advance(t[k]);
        tick();
    }
    end_scn();
}

typedef struct { const char *name; void (*fn)(void); int arg; } Scn;
static const Scn scenarios[] = {
    { "engine-compact", NULL, 0 }, { "engine-sport", NULL, 1 }, { "engine-super", NULL, 2 },
    { "ducks", scn_ducks, 0 }, { "road", scn_road, 0 }, { "impacts", scn_impacts, 0 }, { "wreck", scn_wreck, 0 }, { "rivals", scn_rivals, 0 },
    { "traffic", scn_traffic, 0 }, { "stings", scn_stings, 0 },
    { "music-coast", NULL, 100 }, { "music-city", NULL, 101 }, { "music-mountain", NULL, 102 }, { "music-menu", NULL, 103 },
    { "worst", scn_worst, 0 }, { "lap", scn_lap, 0 }
};

static int wanted(const char *list, const char *name)
{
    if (!list) return 0;
    if (!strcmp(list, "all")) return 1;
    size_t n = strlen(name);
    for (const char *p = list; (p = strstr(p, name)) != NULL; p += n)
        if ((p == list || p[-1] == ',') && (p[n] == 0 || p[n] == ',')) return 1;
    return 0;
}

void snd_dev_run(void)
{
    if (ran || running) return;
    const char *list = getenv("BR_AUDIOTEST");
    if (!list || !*list) { ran = 1; return; }
    ran = running = 1;
    memcpy(saved_cars, br_cars(), sizeof saved_cars);
    saved_scale = br_timescale(); saved_mode = br_game()->mode;
    for (size_t i = 0; i < sizeof scenarios / sizeof scenarios[0]; i++) {
        const Scn *s = &scenarios[i];
        if (!wanted(list, s->name)) continue;
        if (s->fn) s->fn();
        else if (s->arg < 100) scn_engine(s->arg);
        else scn_music(s->arg - 100);
    }
    memcpy(br_cars(), saved_cars, sizeof saved_cars);
    br_set_timescale(saved_scale); br_set_mode(saved_mode);
    br_audio_set_class(0, BR_ENG_SPORT);
    running = 0;
    pg_log("audio scenarios finished");
}

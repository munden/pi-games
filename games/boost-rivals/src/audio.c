/* audio.c - Boost Rivals sound effects (T6): engines with a simulated gearbox, boost, tyres and road, traffic and rivals with
 * distance and Doppler, impacts and wrecks, the mix behaviour of the reference (ducks, "low-passed" feel, slow motion) and the
 * stings.  Everything is synthesised once in init (snd_synth.c, snd_inst.c); here the samples are only scheduled.
 *
 * Voices: the SDK has 24 sample voices and replaces the oldest one when full, so every sample goes through the ledger in
 * snd_core.c (cap 22, priorities, music below every effect).  Loops are started when audible and stopped when silent, so a quiet
 * moment uses few voices.  Audio may be missing (handles 0): the logic runs the same and the game is silent.
 *
 * Mix levels: every sample is normalised in its own file; volumes here are always <= 0.8 (AGENTS.md 3a) and the master volume is
 * never touched.  The worst-case sum is measured offline (README "Audio (T6)"). */
#include "snd_synth.h"

#include <stdlib.h>
#include <string.h>

SndMix snd_mix = { 1.0f, 1.0f, 0.0f, 1.0f };

#define DT60 (1.0f / 60.0f)

/* ============================================================================================ tuning (one table each) */
typedef struct { float idle, red; float burble; float level; } EngClass;
static const EngClass ECLS[BR_ENG_COUNT] = {
    /* idle rpm, redline rpm, overrun burble 0..1, loudness */
    { 900.0f, 7800.0f, 0.0f, 0.90f },      /* compact */
    { 950.0f, 8400.0f, 0.6f, 1.00f },      /* sport   */
    { 800.0f, 7800.0f, 1.0f, 1.05f }       /* super   */
};
/* OUR CHOICE (the reference could not confirm gears): six gears, speed at redline as a share of the boost top speed.
 * Shifts are kept soft (SHIFT_TAU) because the reference found no audible steps in the revs. */
static const float GEAR_REDLINE[6] = { 0.30f, 0.44f, 0.58f, 0.72f, 0.86f, 1.02f };
#define UPSHIFT_AT   0.92f              /* revs share at which the box shifts up   */
#define DOWNSHIFT_AT 0.52f              /* speed share of the lower gear's redline below which it shifts down */
#define SHIFT_TAU    0.11f              /* seconds: glide of the revs during a shift  */

#define SND_SPEED_OF_SOUND 343.0f
#define SND_DB_CRASH   (-11.5f)         /* reference: 10 to 13 dB below driving for the static crash shot */
#define SND_DB_RIVAL   (-7.5f)          /* reference: 6 to 9 dB during a rival wreck cutaway                */
#define SND_RELEASE_S  0.5f             /* back to full level within 0.5 s of the respawn                   */

/* ============================================================================================ loops */
typedef struct { int id; const SndSmp *smp; float vol, pitch; int idle, cool; } Loop;

static void loop_drive(Loop *L, const SndSmp *s, float vol, float pitch, int prio)
{
    vol = snd_clamp(vol, 0.0f, SND_MAX_VOL);
    if (L->id && !snd_alive(L->id)) { L->id = 0; L->cool = 12; }
    if (L->id && s != L->smp) { snd_stop(L->id, 90.0f); L->id = 0; }
    L->smp = s;
    if (vol > 0.010f) {
        L->idle = 0;
        if (!L->id) {
            if (L->cool > 0) { L->cool--; return; }
            L->id = snd_play(s, pitch, 0.0f, PG_BUS_SFX, prio);          /* start silent, the SDK slides to the target: no click */
            if (!L->id) { L->cool = 15; return; }
            snd_vol(L->id, vol); L->vol = vol; L->pitch = pitch;
            snd_dump_marker(s->name);                                  /* dev log: this loop started */
        } else {
            if (fabsf(vol - L->vol) > 0.006f) { snd_vol(L->id, vol); L->vol = vol; }
            if (fabsf(pitch - L->pitch) > 0.002f * L->pitch) { snd_pitch(L->id, pitch); L->pitch = pitch; }
        }
    } else if (L->id) {
        if (L->vol > 0.0f) { snd_vol(L->id, 0.0f); L->vol = 0.0f; }
        if (++L->idle > 8) { snd_stop(L->id, 60.0f); L->id = 0; }
    }
}
static void loop_kill(Loop *L) { if (L->id) snd_stop(L->id, 40.0f); L->id = 0; L->vol = 0; }

/* ============================================================================================ state */
static Loop eng[SND_BANDS], growl, turbine, wind, squeal, scrub, gravel, kerb, scrape, tunnel, wslide, riv[2], trf;
static int   eng_cls[BR_MAX_CARS];
static int   inited;

/* player engine */
static int   gear;
static float rpm_s, load_s, shift_t, lim_t, thr_prev;
static long  last_pop_tick, last_shift_tick;
static float respawn_fast_t;                         /* revs rise fast for a moment after a respawn */
static int   live_prev;
/* other cars */
static float prev_dist[BR_MAX_CARS], vr_s[BR_MAX_CARS], prev_dx[BR_MAX_CARS], pass_cd[BR_MAX_CARS];
static int   riv_car[2], riv_band[2];
/* horn */
static int   horn_id; static float horn_t, horn_base; static long horn_cool; static int near_count;
/* events and mix */
static float wreck_lock[BR_MAX_CARS];
static int   cam_player_api, cam_rival_api, cam_player_auto, cam_rival_auto;
static float cam_rival_timer, boom_timer, slowmo_override;
static int   slowmo_api;
static float slide_t;                                 /* wreck slide envelope */
static long  last_sting_tick, last_impact_tick, last_land_tick, last_boom_tick, last_wreck_tick = -1000;
static int   start_latched;
static float pause_g;

/* duck envelopes */
typedef struct { int active, sustain; float depth, att, hold, rel, t; } Duck;
static Duck duck[8];
static float dull_cam, dull_pause;

static float db_lin(float db) { return powf(10.0f, db * 0.05f); }

static int duck_add(float db, float att_ms, float hold_ms, float rel_ms, int sustain)
{
    int slot = -1;
    for (int i = 0; i < 8; i++) if (!duck[i].active) { slot = i; break; }
    if (slot < 0) slot = 0;
    Duck *d = &duck[slot];
    d->active = 1; d->sustain = sustain; d->depth = -fabsf(db); d->att = fmaxf(att_ms, 1.0f) * 0.001f;
    d->hold = hold_ms * 0.001f; d->rel = fmaxf(rel_ms, 1.0f) * 0.001f; d->t = 0;
    return slot;
}
static void duck_release(int slot, float rel_ms)
{
    if (slot < 0 || !duck[slot].active || !duck[slot].sustain) return;
    Duck *d = &duck[slot];
    d->sustain = 0; d->hold = fmaxf(0.0f, d->t - d->att); d->rel = fmaxf(rel_ms, 1.0f) * 0.001f;
}
static float duck_db_now(void)
{
    float db = 0;
    for (int i = 0; i < 8; i++) {
        Duck *d = &duck[i];
        if (!d->active) continue;
        float e;
        if (d->t < d->att) e = d->depth * (d->t / d->att);
        else if (d->sustain || d->t < d->att + d->hold) e = d->depth;
        else if (d->t < d->att + d->hold + d->rel) e = d->depth * (1.0f - (d->t - d->att - d->hold) / d->rel);
        else { d->active = 0; continue; }
        d->t += DT60;
        if (d->sustain && d->t > 8.5f) { d->sustain = 0; d->hold = d->t - d->att; }       /* failsafe: a camera that never says it has ended */
        if (e < db) db = e;
    }
    return db;
}
static int duck_crash = -1, duck_rival = -1;

/* ============================================================================================ geometry helpers */
static float dist_to_player(const BR_Car *c, float *dx_out, float *dd_out)
{
    const BR_Car *p = br_player();
    float dx = br_track_delta(p->s, c->s), dd = c->d - p->d, dy = c->pos.y - p->pos.y;
    if (dx_out) *dx_out = dx;
    if (dd_out) *dd_out = dd;
    return sqrtf(dx * dx + dd * dd + dy * dy + 1.0f);
}
static float atten_at(PG_V3 pos)
{
    const BR_Car *p = br_player();
    if (pos.x == 0.0f && pos.y == 0.0f && pos.z == 0.0f) return 1.0f;
    float dx = pos.x - p->pos.x, dy = pos.y - p->pos.y, dz = pos.z - p->pos.z;
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    return snd_clamp(1.0f / (1.0f + d / 24.0f), 0.18f, 1.0f);
}
static float rpm_frac_for(float speed, float vmax)
{
    int g = 5;
    for (int i = 0; i < 6; i++) if (speed < UPSHIFT_AT * GEAR_REDLINE[i] * vmax) { g = i; break; }
    return snd_clamp(speed / (GEAR_REDLINE[g] * vmax), 0.12f, 1.0f);
}

/* ============================================================================================ one shots */
static float tunnel_now;                                /* 0..1 at the player, set each tick */

/* play a one shot with its tunnel slapback; returns the voice id */
static int shot(const SndSmp *s, float pitch, float vol, int prio, float hold_ms, float rel_ms)
{
    if (!s || vol < 0.01f) return 0;
    pitch *= powf(snd_mix.slow, 0.45f);
    int id = snd_play_for(s, pitch, vol, PG_BUS_SFX, prio, hold_ms, rel_ms);
    if (tunnel_now > 0.35f) snd_sched(68.0f, s, pitch * 0.985f, vol * 0.34f * tunnel_now, PG_BUS_SFX, prio - 5, hold_ms, rel_ms);
    return id;
}

#define STING_K 1.3f                    /* stings sit on the (trimmed) effects bus but must stand out over the music: hotter than the other effects (snd_play clamps at 0.8) */
/* stings: notes of power chords (root, fifth, octave: no third, so they fit major and minor tracks) in the key of the music */
static int sting_root(void) { int pc = br_music_key(); return 60 + (pc >= 0 ? pc : 4); }
static void note(const SndInst *in, int midi, float vol, float delay_ms, float hold_ms)
{
    float pitch; const SndSmp *s = snd_inst_pick(in, midi, &pitch);
    snd_sched(delay_ms, s, pitch, vol * STING_K, PG_BUS_SFX, SP_STING, hold_ms, 120.0f);
}
static void sting_notes(const SndInst *in, const int *iv, int n, float vol, float step_ms, float t0)
{
    int r = sting_root();
    for (int i = 0; i < n; i++) note(in, r + iv[i], vol * (0.85f + 0.15f * (float)i / (float)(n > 1 ? n - 1 : 1)), t0 + step_ms * (float)i, 0);
}

static void duck_music_briefly(float db, float ms) { duck_add(db, 20.0f, ms, 300.0f, 0); }

void br_audio_reward(int grade)
{
    long now = snd_tick_count();
    if (now - last_sting_tick < (grade == 0 ? 25 : 10)) return;
    last_sting_tick = now;
    static const int I1[] = { 7, 12 }, I2[] = { 0, 7, 12 }, I3[] = { 0, 7, 12, 19 };
    switch (grade < 0 ? 0 : grade > 3 ? 3 : grade) {
    case 0: note(&snd.bell, sting_root() + 12, 0.20f, 0, 0); break;
    case 1: sting_notes(&snd.bell, I1, 2, 0.42f, 80.0f, 0); break;
    case 2: sting_notes(&snd.bell, I2, 3, 0.46f, 70.0f, 0); note(&snd.stab, sting_root() + 12, 0.34f, 150.0f, 0); duck_music_briefly(-3.0f, 500); break;
    default: snd_sched(0, snd.subhit, 1.0f, 0.70f, PG_BUS_SFX, SP_STING, 0, 0);
             sting_notes(&snd.stab, I3, 4, 0.52f, 65.0f, 0); sting_notes(&snd.bell, I3, 4, 0.30f, 65.0f, 20.0f); duck_music_briefly(-4.5f, 800); break;
    }
}

void br_audio_sting(int kind)
{
    static const int G0[] = { 0, 7 }, G1[] = { 0, 7, 12 }, G2[] = { 0, 7, 12, 19, 24 }, FIN[] = { 0, 7, 12, 19, 24, 31 };
    int r = sting_root();
    last_sting_tick = snd_tick_count();
    switch (kind) {
    case BR_STING_LAP:
        sting_notes(&snd.stab, G1, 3, 0.50f, 80.0f, 0); note(&snd.bell, r + 24, 0.30f, 240.0f, 0); duck_music_briefly(-3.5f, 600); break;
    case BR_STING_FINISH:
        snd_sched(0, snd.subhit, 1.0f, 0.70f, PG_BUS_SFX, SP_STING, 0, 0);
        snd_sched(0, snd.riser, 1.0f, 0.54f, PG_BUS_SFX, SP_STING, 0, 0);
        sting_notes(&snd.stab, FIN, 6, 0.50f, 105.0f, 600.0f); sting_notes(&snd.bell, FIN, 6, 0.28f, 105.0f, 620.0f);
        note(&snd.bell, r + 36, 0.30f, 1250.0f, 0); duck_music_briefly(-5.0f, 2000); break;
    case BR_STING_MEDAL_BRONZE: sting_notes(&snd.stab, G0, 2, 0.46f, 120.0f, 0); sting_notes(&snd.bell, G0, 2, 0.26f, 120.0f, 10.0f); break;
    case BR_STING_MEDAL_SILVER: sting_notes(&snd.stab, G1, 3, 0.48f, 110.0f, 0); sting_notes(&snd.bell, G1, 3, 0.28f, 110.0f, 10.0f); break;
    case BR_STING_MEDAL_GOLD:
        snd_sched(0, snd.subhit, 1.0f, 0.70f, PG_BUS_SFX, SP_STING, 0, 0);
        sting_notes(&snd.stab, G2, 5, 0.50f, 95.0f, 0); sting_notes(&snd.bell, G2, 5, 0.30f, 95.0f, 10.0f);
        note(&snd.bell, r + 31, 0.26f, 560.0f, 0); note(&snd.bell, r + 36, 0.24f, 700.0f, 0); duck_music_briefly(-4.0f, 1200); break;
    case BR_STING_START:                                  /* a rolling start: no countdown, a rush of air and a bright pair of notes */
        snd_sched(0, snd.whoosh_in, 1.0f, 0.67f, PG_BUS_SFX, SP_STING, 0, 0);
        snd_sched(0, snd.subhit, 1.1f, 0.64f, PG_BUS_SFX, SP_STING, 0, 0);
        note(&snd.stab, r + 12, 0.46f, 260.0f, 0); note(&snd.stab, r + 19, 0.46f, 260.0f, 0); note(&snd.bell, r + 24, 0.26f, 300.0f, 0); break;
    case BR_STING_TAKEDOWN:
        note(&snd.stab, r + 12, 0.46f, 0, 0); note(&snd.stab, r + 19, 0.46f, 70.0f, 0); note(&snd.bell, r + 24, 0.28f, 120.0f, 0); break;
    case BR_STING_RESPAWN:
        snd_sched(0, snd.whoosh_in, 1.25f, 0.48f, PG_BUS_SFX, SP_STING, 0, 0); break;
    case BR_STING_UNLOCK:
        sting_notes(&snd.bell, G2, 5, 0.40f, 90.0f, 0); note(&snd.stab, r + 24, 0.36f, 440.0f, 0); break;
    default: break;
    }
}

/* ============================================================================================ impacts and wrecks */
void br_audio_impact(float strength, PG_V3 pos)
{
    long now = snd_tick_count();
    if (now - last_impact_tick < 5) return;
    last_impact_tick = now;
    strength = snd_clamp(strength, 0.0f, 1.0f);
    float at = atten_at(pos), vol = (0.34f + 0.50f * strength) * at, pitch = 0.95f + 0.1f * pg_randf();
    if (now - last_wreck_tick < 18) vol *= 0.5f;                  /* the wreck sample carries its own first impact */
    if (strength < 0.20f) shot(snd.thump_l, pitch, vol, SP_IMPACT, 0, 0);
    else if (strength < 0.50f) shot(snd.thump_h, pitch, vol, SP_IMPACT, 0, 0);
    else if (strength < 0.80f) shot(snd.crunch_m, pitch, vol, SP_IMPACT, 0, 0);
    else shot(snd.crunch_b, pitch, vol, SP_IMPACT, 0, 0);
    if (strength >= 0.5f) snd_sched(260.0f, snd.clatter[pg_rand_int(0, 2)], 0.95f + 0.1f * pg_randf(), 0.30f * strength * at, PG_BUS_SFX, SP_IMPACT - 8, 0, 0);
    snd_dump_marker("impact");
}
void br_audio_shunt(float strength, PG_V3 pos)
{
    strength = snd_clamp(strength, 0.0f, 1.0f);
    float at = atten_at(pos);
    shot(snd.shunt, 0.92f + 0.16f * pg_randf(), (0.32f + 0.50f * strength) * at * (snd_tick_count() - last_wreck_tick < 18 ? 0.5f : 1.0f), SP_IMPACT, 0, 0);
    if (strength > 0.6f) snd_sched(180.0f, snd.clatter[pg_rand_int(0, 2)], 1.0f, 0.28f * at, PG_BUS_SFX, SP_IMPACT - 8, 0, 0);
    snd_dump_marker("shunt");
}
void br_audio_debris(float strength, PG_V3 pos)
{
    snd_dump_marker("debris");
    strength = snd_clamp(strength, 0.0f, 1.0f);
    shot(snd.clatter[pg_rand_int(0, 2)], 0.9f + 0.2f * pg_randf(), (0.16f + 0.45f * strength) * atten_at(pos), SP_IMPACT - 8, 0, 0);
}

void br_audio_boom(void)
{
    long now = snd_tick_count();
    if (now - last_boom_tick < 40) return;
    last_boom_tick = now; boom_timer = 0;                     /* an explicit call cancels the automatic one */
    shot(snd.boom, 1.0f, 0.78f, SP_IMPACT, 0, 0);
    snd_dump_marker("boom");
}

void br_audio_wreck(int victim, int reason)
{
    if (victim < 0 || victim >= BR_MAX_CARS) return;
    if (wreck_lock[victim] > 0) return;
    wreck_lock[victim] = 3.0f;
    last_wreck_tick = snd_tick_count();
    const BR_Car *c = &br_cars()[victim];
    int me = victim == BR_PLAYER;
    float at = me ? 1.0f : snd_clamp(atten_at(c->pos) * 1.6f, 0.30f, 0.80f);   /* a rival's wreck is shown close up in the cutaway */
    if (reason == BR_WRECK_TRAFFIC || reason == BR_WRECK_SHUNT) shot(snd.shunt, 0.95f, 0.62f * at, SP_WRECK, 0, 0);
    if (reason != BR_WRECK_OFFROAD) shot(snd.wreck_hit, 0.97f + 0.06f * pg_randf(), 0.72f * at, SP_WRECK, 0, 0);
    else shot(snd.thump_h, 0.8f, 0.7f * at, SP_WRECK, 0, 0);
    snd_sched(120.0f, snd.wreck_tumble, 0.98f + 0.04f * pg_randf(), 0.74f * at, PG_BUS_SFX, SP_WRECK, 0, 0);
    static const float cl[3] = { 1100.0f, 2000.0f, 3000.0f };
    for (int i = 0; i < 3; i++) snd_sched(cl[i], snd.clatter[i], 0.9f + 0.2f * pg_randf(), (0.30f - 0.07f * (float)i) * at, PG_BUS_SFX, SP_IMPACT - 8, 0, 0);
    if (me) slide_t = 2.3f;
    if (me) { cam_player_auto = 1; if (duck_crash < 0 || !duck[duck_crash].active) duck_crash = duck_add(SND_DB_CRASH, 180.0f, 0, 500.0f, 1); }
    snd_dump_marker(me ? "wreck (player)" : "wreck (rival)");
}

/* ============================================================================================ mix control API */
void br_audio_duck(float db, float attack_ms, float hold_ms, float release_ms) { duck_add(db, attack_ms, hold_ms, release_ms, 0); }

void br_audio_crashcam(int on)
{
    if (on) {
        cam_player_api = 1;
        if (duck_crash < 0 || !duck[duck_crash].active || !duck[duck_crash].sustain) duck_crash = duck_add(SND_DB_CRASH, 120.0f, 0, 500.0f, 1);
        snd_dump_marker("crash camera on");
    } else {
        cam_player_api = 0;
        if (!cam_player_auto) duck_release(duck_crash, SND_RELEASE_S * 1000.0f);
        snd_dump_marker("crash camera off");
    }
}
void br_audio_rivalcam(int on)
{
    if (on) {
        cam_rival_api = 1;
        if (duck_rival < 0 || !duck[duck_rival].active || !duck[duck_rival].sustain) duck_rival = duck_add(SND_DB_RIVAL, 100.0f, 0, 250.0f, 1);
        snd_dump_marker("rival camera on");
    } else {
        cam_rival_api = 0;
        if (!cam_rival_auto) duck_release(duck_rival, 250.0f);
        snd_dump_marker("rival camera off");
    }
}
void br_audio_slowmo(float factor)
{
    int on = !(factor <= 0.0f || factor >= 0.999f);
    if (on != slowmo_api) snd_dump_marker(on ? "slowmo on" : "slowmo off");
    if (!on) { slowmo_api = 0; return; }
    slowmo_api = 1; slowmo_override = snd_clamp(factor, 0.1f, 1.0f);
}
void br_audio_respawn(void)
{
    cam_player_auto = 0;
    if (!cam_player_api) duck_release(duck_crash, SND_RELEASE_S * 1000.0f);
    wreck_lock[BR_PLAYER] = 0;
    respawn_fast_t = 1.4f;
    rpm_s = 0.12f; shift_t = 0; gear = 0;                   /* the revs restart low and climb */
    br_audio_sting(BR_STING_RESPAWN);
    snd_dump_marker("respawn");
}
void br_audio_set_class(int car, int cls)
{
    if (car < 0 || car >= BR_MAX_CARS) return;
    eng_cls[car] = cls < 0 ? 0 : cls >= BR_ENG_COUNT ? BR_ENG_COUNT - 1 : cls;
}

static void horn_play(const BR_Car *other, float gap)
{
    long now = snd_tick_count();
    if (now < horn_cool) return;
    horn_cool = now + 90;
    int truck = other && other->mass >= 2.0f;
    float at = snd_clamp(1.0f / (1.0f + gap / 7.0f), 0.3f, 1.0f);
    horn_base = truck ? 0.95f : 1.0f + 0.04f * pg_randf();
    horn_id = snd_play(snd.horn[truck], horn_base * 1.05f, (truck ? 0.60f : 0.56f) * at, PG_BUS_SFX, SP_HORN);
    horn_t = 0;
    if (tunnel_now > 0.35f) snd_sched(70.0f, snd.horn[truck], horn_base, 0.2f * tunnel_now, PG_BUS_SFX, SP_HORN - 5, 0, 0);
    snd_dump_marker("horn");
}

/* ============================================================================================ init / shutdown */
int br_audio_init(void)
{
    uint64_t t0 = SDL_GetPerformanceCounter();
    snd_free_all(); snd_reset(); snd_stats_reset();
    snd_seed(0xB005u);
    snd_bus_volume(PG_BUS_SFX, SND_SFX_TRIM);
    snd_synth_sfx();
    snd_synth_music();
    memset(eng, 0, sizeof eng); memset(&growl, 0, sizeof growl); memset(&turbine, 0, sizeof turbine); memset(&wind, 0, sizeof wind);
    memset(&squeal, 0, sizeof squeal); memset(&scrub, 0, sizeof scrub); memset(&gravel, 0, sizeof gravel); memset(&kerb, 0, sizeof kerb);
    memset(&scrape, 0, sizeof scrape); memset(&tunnel, 0, sizeof tunnel); memset(&wslide, 0, sizeof wslide);
    memset(riv, 0, sizeof riv); memset(&trf, 0, sizeof trf);
    for (int i = 0; i < BR_MAX_CARS; i++) { eng_cls[i] = (i == BR_PLAYER) ? BR_ENG_SPORT : (i % 3); prev_dist[i] = 0; vr_s[i] = 0; prev_dx[i] = 0; pass_cd[i] = 0; wreck_lock[i] = 0; }
    memset(duck, 0, sizeof duck); duck_crash = duck_rival = -1;
    snd_mix.sfx_gain = snd_mix.music_gain = 1.0f; snd_mix.dull = 0.0f; snd_mix.slow = 1.0f;
    gear = 0; rpm_s = 0.12f; load_s = 0; shift_t = 0; lim_t = 0; thr_prev = 0; respawn_fast_t = 0; live_prev = 0;
    horn_id = 0; horn_cool = 0; near_count = 0; slide_t = 0; boom_timer = 0; cam_player_api = cam_rival_api = cam_player_auto = cam_rival_auto = 0;
    slowmo_api = 0; start_latched = 0; pause_g = 1.0f; dull_cam = dull_pause = 0; last_pop_tick = last_shift_tick = last_sting_tick = last_impact_tick = last_land_tick = last_boom_tick = last_wreck_tick = -1000;
    riv_car[0] = riv_car[1] = -1; riv_band[0] = riv_band[1] = 2;
    inited = 1;
    double ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / (double)SDL_GetPerformanceFrequency();
    pg_log("audio: %d samples, %.2f MB PCM, synthesised in %.0f ms", snd_sample_count(), (double)snd_pcm_bytes() / 1048576.0, ms);
    snd_dev_init();
    return 0;
}

void br_audio_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

void br_audio_shutdown(void)
{
    if (!inited) return;
    snd_dev_shutdown();
    Loop *all[] = { &growl, &turbine, &wind, &squeal, &scrub, &gravel, &kerb, &scrape, &tunnel, &wslide, &riv[0], &riv[1], &trf };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) loop_kill(all[i]);
    for (int i = 0; i < SND_BANDS; i++) loop_kill(&eng[i]);
    snd_bus_volume(PG_BUS_SFX, 1.0f);
    snd_reset();
    snd_free_all();
    inited = 0;
}

/* ============================================================================================ per tick */
static void band_weights(float rpm, float bias, float w[SND_BANDS])
{
    float lc[SND_BANDS], x = logf(rpm * bias);
    for (int i = 0; i < SND_BANDS; i++) { lc[i] = logf(snd_band_rpm[i]); w[i] = 0; }
    if (x <= lc[0]) { w[0] = 1; return; }
    if (x >= lc[SND_BANDS - 1]) { w[SND_BANDS - 1] = 1; return; }
    for (int i = 0; i < SND_BANDS - 1; i++)
        if (x < lc[i + 1]) {
            float t = (x - lc[i]) / (lc[i + 1] - lc[i]);
            t = snd_clamp((t - 0.30f) / 0.40f, 0.0f, 1.0f);
            float a = t * PG_PI * 0.5f;
            w[i] = cosf(a); w[i + 1] = sinf(a);
            return;
        }
}

static void update_mix(const BR_Game *g)
{
    int paused = g->mode == BR_MODE_PAUSED;
    float db = duck_db_now();
    cam_player_auto = cam_player_auto && (br_player()->flags & BR_CF_WRECKED) != 0;
    /* the wreck flag itself is a camera signal when nobody called br_audio_crashcam() */
    int wrecked = (br_player()->flags & BR_CF_WRECKED) != 0;
    static int wrecked_prev;
    if (wrecked && !wrecked_prev) {
        if (!cam_player_api) { cam_player_auto = 1; if (duck_crash < 0 || !duck[duck_crash].active) duck_crash = duck_add(SND_DB_CRASH, 150.0f, 0, 500.0f, 1); }
        if (wreck_lock[BR_PLAYER] <= 0) br_audio_wreck(BR_PLAYER, BR_WRECK_WALL);
    }
    if (!wrecked && wrecked_prev) br_audio_respawn();
    wrecked_prev = wrecked;
    if (cam_rival_auto) { cam_rival_timer -= DT60; if (cam_rival_timer <= 0) { cam_rival_auto = 0; if (!cam_rival_api) duck_release(duck_rival, 250.0f); } }
    pause_g += ((paused ? 0.5f : 1.0f) - pause_g) * 0.12f;
    float tgt_dull_cam = (duck_crash >= 0 && duck[duck_crash].active && (duck[duck_crash].sustain || duck[duck_crash].t < duck[duck_crash].att + duck[duck_crash].hold + duck[duck_crash].rel)) ? 1.0f : 0.0f;
    float tgt_dull_riv = (duck_rival >= 0 && duck[duck_rival].active) ? 0.35f : 0.0f;
    float tgt = fmaxf(tgt_dull_cam, tgt_dull_riv);
    dull_cam += (tgt - dull_cam) * (tgt > dull_cam ? 0.20f : 0.07f);
    dull_pause += ((paused ? 0.6f : 0.0f) - dull_pause) * 0.12f;
    snd_mix.dull = fmaxf(dull_cam, dull_pause);
    float g_lin = db_lin(db);
    snd_mix.sfx_gain = g_lin; snd_mix.music_gain = g_lin * (paused ? 0.55f : 1.0f);
    /* slow motion follows the game's time scale unless the API overrides it */
    float k = slowmo_api ? slowmo_override : br_timescale();
    snd_mix.slow += (snd_clamp(k, 0.1f, 1.0f) - snd_mix.slow) * 0.12f;
}

static void engine_step(const BR_Car *p, int live, float pm)
{
    const EngClass *ec = &ECLS[eng_cls[BR_PLAYER]];
    float vtop = p->hd ? p->hd->top_speed : BR_VTOP, vmax = vtop * (p->hd ? p->hd->boost_speed : BR_BOOST_SPEED);
    float spd = fabsf(p->speed);
    float thr = p->ctl.throttle;
    int boosting = (p->flags & BR_CF_BOOSTING) != 0;
    if (boosting) thr = 1.0f;
    load_s += (thr - load_s) * (thr > load_s ? 0.30f : 0.16f);

    /* gearbox: shifts up near the redline, down when the road speed falls below half the lower gear's */
    int g = gear;
    if (g < 5 && spd > UPSHIFT_AT * GEAR_REDLINE[g] * vmax) { g++; shift_t = 0.16f; last_shift_tick = snd_tick_count(); }
    while (g > 0 && spd < DOWNSHIFT_AT * GEAR_REDLINE[g - 1] * vmax) { g--; shift_t = 0.10f; }
    int upshift = g > gear;
    gear = g;
    float frac = spd / (GEAR_REDLINE[g] * vmax);
    if (g == 0 && spd < 7.0f) frac = fmaxf(frac, 0.14f + 0.50f * thr);             /* launch: clutch slip lets the revs run up */
    frac = snd_clamp(frac, 0.0f, 1.04f);
    /* limiter: at the top of the top gear (boost top speed) the revs bounce against the cut */
    int limiter = g == 5 && frac > 0.985f && thr > 0.5f;
    if (limiter) { lim_t += DT60; frac = 0.975f + 0.02f * sinf(lim_t * 70.0f); } else lim_t = 0;
    /* off-throttle in gear: the revs fall a little below the road-speed revs (engine braking) */
    float target = frac;
    if (shift_t > 0) shift_t -= DT60;
    float tau = shift_t > 0 ? SHIFT_TAU : (target > rpm_s ? 0.075f : 0.14f);
    if (respawn_fast_t > 0) { respawn_fast_t -= DT60; tau = 0.40f; }
    rpm_s += (target - rpm_s) * (1.0f - expf(-DT60 / tau));
    float rpm = ec->idle + snd_clamp(rpm_s, 0.0f, 1.02f) * (ec->red - ec->idle);

    /* load vs overrun timbre: the band crossfade follows the revs, shifted darker when the throttle is off */
    float bias = 0.80f + 0.20f * load_s;
    float w[SND_BANDS]; band_weights(rpm, bias, w);
    float lvl = (0.30f + 0.36f * load_s) * (0.78f + 0.40f * rpm_s) * ec->level;
    float tun = tunnel_now; lvl *= 1.0f + 0.22f * tun;
    if (boosting) lvl *= 1.15f;                                        /* the reference: sustained boost sections are 1 to 3 dB louder */
    if (shift_t > 0.07f) lvl *= 0.62f;                                 /* torque cut */
    if (limiter) lvl *= (sinf(lim_t * 88.0f) > 0.2f) ? 1.0f : 0.40f;   /* the cut itself, about 14 times a second */
    lvl *= snd_mix.sfx_gain * (1.0f - 0.55f * snd_mix.dull) * (live ? 1.0f : 0.0f);
    for (int i = 0; i < SND_BANDS; i++) loop_drive(&eng[i], snd.eng[eng_cls[BR_PLAYER]][i], lvl * w[i], rpm / snd_band_rpm[i] * pm, SP_ENGINE);
    /* growl: the roar of the intake under load */
    float gr = load_s * load_s * snd_clamp((rpm_s - 0.12f) / 0.4f, 0.0f, 1.0f) * 0.62f * ec->level;
    gr *= snd_mix.sfx_gain * (1.0f - snd_mix.dull) * (shift_t > 0.07f ? 0.5f : 1.0f) * (live ? 1.0f : 0.0f);
    loop_drive(&growl, snd.growl[eng_cls[BR_PLAYER]], gr, snd_clamp(rpm / 5040.0f, 0.4f, 1.7f) * pm, SP_ENGINE);

    /* overrun: pops when the throttle is lifted at high revs, a burble after upshifts under power */
    long now = snd_tick_count();
    if (live && ec->burble > 0.0f && thr_prev > 0.6f && thr < 0.2f && rpm_s > 0.55f && now - last_pop_tick > 24 && pg_randf() < ec->burble) {
        last_pop_tick = now;
        snd_sched(90.0f, pg_randf() < 0.5f ? snd.burble : snd.pop, 0.95f + 0.1f * pg_randf(), 0.34f * ec->burble * snd_mix.sfx_gain, PG_BUS_SFX, SP_ENGINE - 8, 0, 0);
        snd_dump_marker("overrun pop");
    }
    if (live && upshift && ec->burble > 0.5f && thr > 0.8f && rpm_s > 0.0f && frac > 0.0f && now - last_pop_tick > 30 && pg_randf() < 0.35f) {
        last_pop_tick = now;
        snd_sched(60.0f, snd.pop, 1.1f, 0.26f * snd_mix.sfx_gain, PG_BUS_SFX, SP_ENGINE - 8, 0, 0);
    }
    thr_prev = thr;

    /* boost: a turbine whine rising while it burns */
    float bfx = snd_clamp(p->boost_fx, 0.0f, 1.0f);
    float tv = bfx * (0.50f + 0.20f * snd_clamp(spd / vmax, 0, 1)) * snd_mix.sfx_gain * (1.0f - 0.7f * snd_mix.dull) * (live ? 1.0f : 0.0f);
    float tp = (0.50f + 0.95f * snd_clamp(p->burn_time / 3.0f, 0.0f, 1.0f)) * (0.85f + 0.3f * snd_clamp(spd / vmax, 0, 1));
    loop_drive(&turbine, snd.turbine, tv, tp * pm, SP_BOOST);
}

static void road_step(const BR_Car *p, int live, float pm)
{
    float vtop = p->hd ? p->hd->top_speed : BR_VTOP, vmax = vtop * (p->hd ? p->hd->boost_speed : BR_BOOST_SPEED);
    float spd = fabsf(p->speed), v = snd_clamp(spd / vmax, 0, 1);
    float sg = snd_mix.sfx_gain, dl = snd_mix.dull;
    int air = (p->flags & BR_CF_AIRBORNE) != 0, boosting = (p->flags & BR_CF_BOOSTING) != 0;
    float tun = tunnel_now;
    int wrecked = (p->flags & BR_CF_WRECKED) != 0;

    /* wind: rises with speed squared; in a wreck only a thin ambience stays */
    float wv = live ? v * v * 0.50f * (1.0f + 0.15f * (boosting ? 1.0f : 0.0f)) * (1.0f - 0.7f * dl) : 0.0f;
    if (wrecked) wv = 0.10f * (1.0f - 0.0f * dl);
    loop_drive(&wind, snd.wind, wv * sg, (0.75f + 0.70f * v) * pm, SP_WIND);

    /* tyres: squeal near the grip limit, a different scrub while drifting */
    float slide = 0;
    if (live && !air && !wrecked) {
        slide = snd_clamp((fabsf(p->slip) - 0.06f) * 3.2f, 0, 1) * snd_clamp(spd / 28.0f, 0, 1);
        slide = fmaxf(slide, snd_clamp((fabsf(p->lat_g) - 0.85f) * 0.7f, 0, 0.55f) * snd_clamp(spd / 25.0f, 0, 1));
    }
    int drifting = (p->flags & BR_CF_DRIFTING) != 0;
    float sq = slide * (drifting ? 0.55f : 1.0f) * 0.40f;
    float sc = (live && drifting && !air && !wrecked) ? snd_clamp(0.18f + fabsf(p->slip) * 2.2f, 0, 1) * snd_clamp(spd / 30.0f, 0, 1) * 0.52f : 0.0f;
    loop_drive(&squeal, snd.squeal, sq * sg * (1.0f - dl), (0.78f + 0.60f * v - 0.18f * fabsf(p->slip)) * pm, SP_TYRE);
    loop_drive(&scrub, snd.scrub, sc * sg * (1.0f - 0.6f * dl), (0.85f + 0.45f * v) * pm, SP_TYRE);

    /* verge gravel, kerb rattle */
    int surf = (live && !air && !wrecked) ? br_track_surface(p->s, p->d) : BR_SURF_ROAD;
    int verge = live && !air && !wrecked && ((p->flags & BR_CF_ON_VERGE) || surf == BR_SURF_VERGE);
    loop_drive(&gravel, snd.gravel, verge ? snd_clamp(0.14f + spd / 55.0f, 0, 1) * 0.58f * sg : 0.0f, (0.65f + 0.75f * v) * pm, SP_ROAD);
    float kv = (surf == BR_SURF_KERB) ? snd_clamp(spd / 18.0f, 0, 1) * 0.55f * sg : 0.0f;
    loop_drive(&kerb, snd.kerb, kv, snd_clamp(spd / 30.0f, 0.3f, 2.4f) * pm, SP_ROAD);

    /* wall scrape with its sparks */
    float scv = (live && (p->flags & BR_CF_SCRAPING)) ? snd_clamp(0.24f + spd / 90.0f * 0.45f, 0, 0.62f) : 0.0f;
    loop_drive(&scrape, snd.scrape, scv * (1.0f - 0.5f * dl), (0.80f + 0.50f * v) * pm, SP_TYRE);

    /* the tunnel: a reverberant bed that follows how loud the car is */
    float tb = tun * (live ? (0.10f + 0.22f * v + 0.16f * load_s) : 0.06f) * sg;
    loop_drive(&tunnel, snd.tunnel, tb, (0.92f + 0.2f * rpm_s) * pm, SP_AMBIENT);

    /* a wreck slides: the scrape loop at low pitch dying away over the tumble */
    if (slide_t > 0) {
        slide_t -= DT60;
        float k = snd_clamp(slide_t / 2.3f, 0, 1);
        loop_drive(&wslide, snd.scrape, 0.46f * k * k, (0.55f + 0.30f * k) * pm, SP_WRECK - 5);
    } else loop_drive(&wslide, snd.scrape, 0.0f, 0.6f, SP_WRECK - 5);
}

static void others_step(const BR_Car *p, int live, float pm)
{
    BR_Car *cars = br_cars();
    const float dt_real = DT60;
    int best[2] = { -1, -1 }; float bd[2] = { 1e9f, 1e9f };
    int near_trf = -1; float near_trf_d = 1e9f;
    for (int i = 1; i < BR_MAX_CARS; i++) {
        BR_Car *c = &cars[i];
        if (pass_cd[i] > 0) pass_cd[i] -= dt_real;
        if (c->role == BR_ROLE_NONE || (c->flags & BR_CF_WRECKED)) { prev_dist[i] = 0; continue; }
        float dx, dd, d = dist_to_player(c, &dx, &dd);
        float vr = prev_dist[i] > 0 ? (d - prev_dist[i]) / dt_real : 0.0f;               /* + receding */
        prev_dist[i] = d;
        vr_s[i] += (snd_clamp(vr, -90.0f, 90.0f) - vr_s[i]) * 0.22f;
        if (c->role == BR_ROLE_RIVAL) {
            if (d < bd[0]) { bd[1] = bd[0]; best[1] = best[0]; bd[0] = d; best[0] = i; }
            else if (d < bd[1]) { bd[1] = d; best[1] = i; }
        } else if (c->role == BR_ROLE_TRAFFIC) {
            if (d < near_trf_d) { near_trf_d = d; near_trf = i; }
            /* a pass: the gap along the track changes sign while the car is beside the player's side of the road */
            if (live && prev_dx[i] != 0.0f && ((prev_dx[i] > 0) != (dx > 0)) && fabsf(dx) < 14.0f && fabsf(dd) < 9.0f && pass_cd[i] <= 0) {
                float rel = fabsf(c->speed * (float)c->dir - p->speed);
                if (rel > 9.0f) {
                    int truck = c->mass >= 2.0f;
                    float close = 1.0f / (1.0f + (fabsf(dd) / 4.5f) * (fabsf(dd) / 4.5f));
                    shot(snd.pass[truck], snd_clamp(0.72f + rel / 70.0f, 0.7f, 1.35f), (0.20f + 0.50f * snd_clamp(rel / 55.0f, 0, 1)) * (0.45f + 0.55f * close), SP_TRAFFIC, 0, 0);
                    pass_cd[i] = 1.0f;
                    snd_dump_marker(truck ? "traffic pass (truck)" : "traffic pass (car)");
                }
            }
            prev_dx[i] = dx;
        }
    }
    float vtop_p = p->hd ? p->hd->top_speed : BR_VTOP;
    for (int k = 0; k < 2; k++) {
        float vol = 0, pitch = 1.0f; const SndSmp *smp = snd.eng[1][2];
        int i = best[k];
        if (live && i >= 0 && bd[k] < 150.0f) {
            BR_Car *c = &cars[i];
            const EngClass *ec = &ECLS[eng_cls[i]];
            float vmax = (c->hd ? c->hd->top_speed : vtop_p) * (c->hd ? c->hd->boost_speed : BR_BOOST_SPEED);
            float frac = rpm_frac_for(fabsf(c->speed), vmax);
            float rpm = ec->idle + frac * (ec->red - ec->idle);
            /* the band whose recorded revs are nearest (in log), with a little hysteresis so it does not chatter */
            int band = riv_car[k] == i ? riv_band[k] : 2; float bestd = 1e9f;
            for (int b = 0; b < SND_BANDS; b++) { float dl = fabsf(logf(rpm / snd_band_rpm[b])) + (riv_car[k] == i && b == riv_band[k] ? -0.12f : 0.0f); if (dl < bestd) { bestd = dl; band = b; } }
            riv_car[k] = i; riv_band[k] = band;
            float dop = snd_clamp(SND_SPEED_OF_SOUND / (SND_SPEED_OF_SOUND + vr_s[i]), 0.82f, 1.22f);
            pitch = rpm / snd_band_rpm[band] * dop * pm;
            smp = snd.eng[eng_cls[i]][band];
            float at = 1.0f / (1.0f + bd[k] / 16.0f);
            vol = 0.62f * at * (0.70f + 0.30f * c->ctl.throttle) * ec->level * (k == 0 ? 1.0f : 0.8f);
            vol *= snd_mix.sfx_gain * (1.0f - 0.8f * snd_mix.dull);
        } else if (!(i >= 0)) riv_car[k] = -1;
        loop_drive(&riv[k], smp, vol, pitch, SP_RIVAL);
    }
    /* the nearest road user: an ordinary engine whose pitch falls as it goes by */
    {
        float vol = 0, pitch = 1.0f;
        if (live && near_trf >= 0 && near_trf_d < 90.0f) {
            BR_Car *c = &cars[near_trf];
            float dop = snd_clamp(SND_SPEED_OF_SOUND / (SND_SPEED_OF_SOUND + vr_s[near_trf]), 0.8f, 1.25f);
            float base = 0.62f + 0.040f * fabsf(c->speed);
            if (c->mass >= 2.0f) base *= 0.66f;
            pitch = base * dop * pm;
            vol = 0.46f / (1.0f + near_trf_d / 14.0f) * snd_mix.sfx_gain * (1.0f - 0.8f * snd_mix.dull);
        }
        loop_drive(&trf, snd.eng_traffic, vol, pitch, SP_TRAFFIC);
    }
    /* the horn keeps falling in pitch as the car passes */
    if (horn_id) {
        horn_t += DT60;
        if (!snd_alive(horn_id) || horn_t > 1.2f) horn_id = 0;
        else snd_pitch(horn_id, horn_base * (1.05f - 0.14f * snd_clamp((horn_t - 0.10f) / 0.5f, 0, 1)) * powf(snd_mix.slow, 0.45f));
    }
}

static void handle_events(const BR_Game *g)
{
    const BR_Car *p = br_player();
    BR_Car *cars = br_cars();
    for (int i = 0; i < br_event_count(); i++)                 /* a wreck this tick: the impacts queued with it play at half level */
        if (br_events()[i].kind == EV_WRECK && br_events()[i].a == BR_PLAYER && wreck_lock[BR_PLAYER] <= 0) last_wreck_tick = snd_tick_count();
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        int mine = e->a == BR_PLAYER;
        switch (e->kind) {
        case EV_HIT_WALL:
            if (mine) {
                float s = snd_clamp(e->value / 22.0f, 0, 1);
                br_audio_impact(s, cars[e->a].pos);
                snd_dump_marker("EV_HIT_WALL");
            }
            break;
        case EV_LAND:
            if (mine && e->value > 2.5f && snd_tick_count() - last_land_tick > 6) {
                last_land_tick = snd_tick_count();
                shot(snd.land, 1.12f - 0.35f * snd_clamp(e->value / 14.0f, 0, 1), snd_clamp(0.22f + e->value / 16.0f, 0, 0.78f), SP_IMPACT, 0, 0);
                if (e->value > 9.0f) shot(snd.thump_h, 1.0f, 0.5f * snd_clamp(e->value / 14.0f, 0, 1), SP_IMPACT, 0, 0);
                snd_dump_marker("EV_LAND");
            }
            break;
        case EV_HIT_CAR:
            if (e->a >= 0 && e->a < BR_MAX_CARS) {
                float s = snd_clamp(e->value / 30.0f, 0, 1);
                PG_V3 pos = cars[e->a].pos;
                br_audio_shunt(s, pos);
                if (s > 0.55f) br_audio_impact(0.5f + 0.4f * s, pos);
                snd_dump_marker("EV_HIT_CAR");
            }
            break;
        case EV_WRECK:
            if (e->a >= 0 && e->a < BR_MAX_CARS) {
                br_audio_wreck(e->a, (int)e->value);
                if (e->a != BR_PLAYER && cars[e->a].role == BR_ROLE_RIVAL && e->b == BR_PLAYER) {   /* the rival wreck cutaway: only a wreck the player caused */
                    cam_rival_auto = 1; cam_rival_timer = 2.3f;
                    if (!cam_rival_api && (duck_rival < 0 || !duck[duck_rival].active)) duck_rival = duck_add(SND_DB_RIVAL, 100.0f, 0, 250.0f, 1);
                }
                snd_dump_marker("EV_WRECK");
            }
            break;
        case EV_TAKEDOWN:
            if (e->a == BR_PLAYER && boom_timer <= 0) { boom_timer = 1.9f; snd_dump_marker("EV_TAKEDOWN"); }   /* the boom lands with the bar extension, at the end of the cutaway */
            break;
        case EV_BOOST_START:
            if (mine) { shot(snd.boost_kick, 1.0f, 0.72f, SP_BOOST, 0, 0); snd_dump_marker("EV_BOOST_START"); }
            break;
        case EV_BOOST_END:
            if (mine) { shot(snd.boost_flutter, 1.0f, 0.55f, SP_BOOST, 0, 0); snd_dump_marker("EV_BOOST_END"); }
            break;
        case EV_REWARD:
            if (mine) {
                int grade = 0;
                switch (e->b) {
                case BR_RW_NEAR_MISS: case BR_RW_TAILGATE: grade = 1; break;
                case BR_RW_AIR: grade = e->value > 0.12f ? 2 : 1; break;
                case BR_RW_TAKEDOWN: grade = -1; break;       /* a takedown has its own cutaway, boom and sting (EV_TAKEDOWN) */
                default: grade = 0; break;
                }
                if (grade >= 0) br_audio_reward(grade);
                snd_dump_marker(grade >= 0 ? "EV_REWARD" : "EV_REWARD (takedown: left to the boom and sting)");
            }
            break;
        case EV_CHAIN: if (mine) { br_audio_reward(2); snd_dump_marker("EV_CHAIN"); } break;
        case EV_LAP:    if (mine) { br_audio_sting(BR_STING_LAP); snd_dump_marker("EV_LAP"); } break;
        case EV_FINISH: if (mine) { br_audio_sting(BR_STING_FINISH); snd_dump_marker("EV_FINISH"); } break;
        case EV_NEAR_MISS:
            if (e->a == BR_PLAYER && e->b >= 0 && e->b < BR_MAX_CARS && cars[e->b].role == BR_ROLE_TRAFFIC && e->value < 3.2f) {
                if ((near_count++ & 1) == 0) horn_play(&cars[e->b], e->value);
                snd_dump_marker("EV_NEAR_MISS");
            }
            break;
        default: break;
        }
    }
    (void)g; (void)p;
}

void br_audio_update(void)
{
    if (!inited) return;
    const BR_Game *g = br_game();
    const BR_Car *p = br_player();
    snd_tick();
    int live = g->mode == BR_MODE_DRIVE && !(p->flags & BR_CF_WRECKED);
    tunnel_now = g->mode == BR_MODE_DRIVE ? br_track_tunnel(p->s) : 0.0f;
    handle_events(g);                                     /* events first: they carry the wreck reason that the flag edge in update_mix lacks */
    update_mix(g);
    float pm = powf(snd_mix.slow, 0.65f);
    for (int i = 0; i < BR_MAX_CARS; i++) if (wreck_lock[i] > 0) wreck_lock[i] -= DT60;

    /* the rolling start: one cue when the event clock starts */
    if (g->mode == BR_MODE_DRIVE && g->race_time < 0.05f && !start_latched && !g->finished) { start_latched = 1; br_audio_sting(BR_STING_START); snd_dump_marker("start cue"); }
    if (g->race_time > 1.0f) start_latched = start_latched == 1 ? 2 : start_latched;
    if (g->race_time < 0.02f && start_latched == 2) start_latched = 0;

    engine_step(p, live, pm);
    road_step(p, live || (p->flags & BR_CF_WRECKED), pm);
    others_step(p, g->mode == BR_MODE_DRIVE, pm);
    if (boom_timer > 0) { boom_timer -= DT60; if (boom_timer <= 0) { br_audio_boom(); br_audio_sting(BR_STING_TAKEDOWN); } }
    live_prev = live;
}

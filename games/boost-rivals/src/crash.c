/* crash.c - wrecks, the player's crash sequence, steer-the-wreck, rival-wreck cutaways and the contact rules (T4).
 *
 * ONE wreck path (integration pass): T3's drive code (drive_contact.c: walls, traffic, shoves, wrecks; drive_race.c) DECIDES who is a wreck
 * and registers it with br_drive_wreck(), which already pays the bar penalty / reward, the points and raises EV_WRECK once.  This module
 * only SHOWS it: it consumes EV_WRECK (and the two causes T3 does not judge, a bad landing and being hit by a flying wreck, which it
 * routes through br_drive_wreck() first), sets BR_CF_WRECKED (br_car_step, the AI and the contact code then treat the car as an obstacle),
 * and when the sequence is over hands the car back with T3's br_drive_respawn().  Nothing here touches the boost bar.
 * A car becomes a wreck (BR_CF_WRECKED: br_car_step ignores it) when
 *   - T3 judged a wall, traffic or shove contact a wreck (EV_WRECK);
 *   - it lands badly after a jump (EV_LAND), or is hit by a flying wreck;
 *   - or it is made one directly with br_crash_begin() (the dev trigger).
 * It then becomes a rigid box (crash_body.c) that tumbles on the road, scrapes sparks off it and loses panels (debris.c).  The hull keeps
 * being drawn by cars.c: every tick the body's pose is written back into the BR_Car (pos, yaw, pitch, roll), so the car appears to tumble.
 *
 * The PLAYER's wreck runs the measured crash sequence (reference section 7): letterbox, two close shots and a wide shot with hard cuts,
 * slow motion for the first 2 s, a live description line, respawn rolling at 40 % of boosted top speed, a steady-transparency grace period,
 * and a crash-type pop-up with consolation points.  While the player's wreck tumbles in slow motion, holding the boost button lets the
 * stick shove it (limited budget).  A RIVAL wrecked by the player gets a 2.4 s slow-motion cutaway while the player's car drives itself.
 * All numbers are in the table T just below.
 */
#include "crash_priv.h"
#include "drive_priv.h"

#include <stdio.h>
#include <string.h>

/* ================================================================= tuning (one table) */
static const struct {
    /* --- what is a wreck (walls, traffic and shoves are judged by T3 in drive_contact.c; these two causes are ours) */
    float shove_window;         /* s: a shove credits the shover for this long                                                     */
    float shove_closing;        /* m/s: car-to-car closing speed that counts as a shove                                            */
    float wreck_hit_closing;    /* m/s: a driving car hitting a wreck at this closing speed becomes a wreck itself                */
    float land_impact_min;      /* m/s vertical: a landing this hard wrecks when sloppy (drifting / sliding / rolled)              */
    float land_impact_any;      /* m/s vertical: ... and this hard it wrecks any landing (the jumps land at ~15 m/s: a clean landing is never a wreck)                                         */
    float land_slip, land_roll; /* rad: "sloppy"                                                                                    */
    /* --- the player's crash camera (real seconds) */
    float total_race, total_rampage;
    float slow_time, slow_scale, steer_scale, slow_ramp;
    float close_a, close_b;
    float bar_top, bar_bottom;  /* letterbox, share of the screen height                                                           */
    float respawn_speed;        /* m/s: the car rolls back onto the road at this speed (reference 7.2: 50 to 55 mph = 80 to 88 km/h)  */
    float respawn_ahead, respawn_ahead_off;   /* m ahead of the wreck's resting place / when it left the road                      */
    float ghost_time, popup_time;
    /* --- steer the wreck */
    float steer_budget, steer_accel;          /* m/s of velocity change in all, m/s^2 at full stick                                */
    /* --- rival cutaway */
    float cut_total, cut_total_rampage, cut_whip, cut_scale, cut_cooldown, cut_range;
    /* --- bodies */
    float life_rival, life_traffic;           /* s a resting wreck stays before it is retired                                      */
    float retire_far;                         /* m behind the player: a wreck farther than this is retired at once                 */
    /* --- points */
    int   take_base, take_step, take_max;
} T = {
    .shove_window = 1.5f, .shove_closing = 6.0f,
    .wreck_hit_closing = 7.0f, .land_impact_min = 6.0f, .land_impact_any = 22.0f, .land_slip = 0.20f, .land_roll = 0.25f,
    .total_race = 5.0f, .total_rampage = 3.0f, .slow_time = 2.0f, .slow_scale = 0.40f, .steer_scale = 0.28f, .slow_ramp = 0.25f,
    .close_a = 0.5f, .close_b = 0.5f, .bar_top = 0.12f, .bar_bottom = 0.125f,
    .respawn_speed = 24.0f, .respawn_ahead = 8.0f, .respawn_ahead_off = 60.0f, .ghost_time = 2.0f, .popup_time = 1.8f,
    .steer_budget = 14.0f, .steer_accel = 20.0f,
    .cut_total = 2.4f, .cut_total_rampage = 2.0f, .cut_whip = 0.2f, .cut_scale = 0.40f, .cut_cooldown = 1.0f, .cut_range = 140.0f,
    .life_rival = 5.5f, .life_traffic = 3.5f, .retire_far = 220.0f,
    .take_base = 150, .take_step = 50, .take_max = 1500,
};

#define MAXW 8
#define NCARS BR_MAX_CARS

typedef struct {
    int    active, car, cause, credit;
    RBody  b;
    float  cy;                      /* centre of mass above the model origin along the body's up axis */
    float  age, real_age, rest;
    int    parts;                   /* BR_PART_* that have flown off */
    float  crush[5], level;         /* front rear left right roof, overall */
    float  air, slide, roll_acc, pitch_acc;
    int    last_air_txt, last_slide_txt;
    int    rivals_hit, traffic_hit, double_done, oncoming, left_road, splashed;
    float  impact_cd, smoke_t;
    float  s_total0, s0;
    int    took_credit;
    int    is_rival_credit;         /* the player's wreck took out a rival */
} Wreck;

static Wreck W[MAXW];
static float shove_t[NCARS]; static int shove_by[NCARS];
static float pair_cd[NCARS][NCARS];
static BR_CrashHooks hooks;                       /* never cleared by init: T2/T3 fill it in their own init */
static BR_CrashStats stats;
static int g_mode, wreck_count_event;

/* the player's crash */
static int   pstate, pshot, steer_held;
static float pclock, ptotal, ghost_t, steer_left;
static float ts_set;                              /* the time scale this module last set (0 = none) */
static int   p_double;                            /* the player's wreck took a rival out while it tumbled (a double wreck) */
static PG_V3 wide_eye; static int wide_init; static PG_V3 shotA_eye, shotB_eye;
static float p_s_total0, p_s0;
static BR_CrashPopup popup;
static CrashView view;
static CrashLine line;

/* rival cutaway */
static int   cut_active, cut_car; static float cut_t, cut_len, cut_cd, cut_speed0, cut_boost0;
static char  cut_title[32]; static int cut_points;
static PG_V3 cut_eye_prev;
static int   crash_log;              /* BR_CRASH_LOG=1: log every call this module makes into the audio and into T3 */

/* ================================================================= small helpers */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static PG_V3 v3(float x, float y, float z) { return pg_v3(x, y, z); }
static PG_V3 horiz(PG_V3 a) { return pg_v3(a.x, 0, a.z); }
static PG_V3 car_dir(const BR_Car *c) { return pg_v3(sinf(c->heading), 0, -cosf(c->heading)); }
static PG_V3 car_vel(const BR_Car *c) { float s = c->speed; return pg_v3(sinf(c->heading) * s, c->vy, -cosf(c->heading) * s); }
static float body_hy(const BR_Car *c) { return clampf(0.26f * c->half_len, 0.50f, 1.60f); }

BR_CrashHooks *br_crash_hooks(void) { return &hooks; }
void  br_crash_set_mode(int m) { g_mode = m == BR_CRASHMODE_RAMPAGE ? BR_CRASHMODE_RAMPAGE : BR_CRASHMODE_RACE; }
int   br_crash_mode(void) { return g_mode; }
int   br_crash_state(void) { return pstate; }
int   br_crash_cutaway(void) { return cut_active; }
int   br_crash_clock_paused(void) { return cut_active; }
int   br_crash_hud_hidden(void) { return pstate == BR_CS_CRASH || cut_active; }
float br_crash_letterbox(void) { return (pstate == BR_CS_CRASH || cut_active) ? 1.0f : 0.0f; }
const BR_CrashPopup *br_crash_popup(void) { return &popup; }
const BR_CrashStats *br_crash_stats(void) { return &stats; }
const CrashView *crash_view(void) { return &view; }

static Wreck *wreck_of(int car)
{
    for (int i = 0; i < MAXW; i++) if (W[i].active && W[i].car == car) return &W[i];
    return NULL;
}
int br_crash_is_wreck(int car) { return wreck_of(car) != NULL; }

float br_crash_ghost_alpha(int car)
{
    if (car != BR_PLAYER || pstate != BR_CS_RESPAWN || ghost_t <= 0) return 1.0f;
    float a = 0.50f;                                          /* steady, then a smooth return in the last half second */
    if (ghost_t < 0.5f) a = 0.50f + 0.50f * (1.0f - ghost_t / 0.5f);
    return a;
}
void br_crash_damage(int car, BR_Damage *out)
{
    memset(out, 0, sizeof *out);
    Wreck *w = wreck_of(car);
    if (!w) return;
    out->front = w->crush[0]; out->rear = w->crush[1]; out->left = w->crush[2]; out->right = w->crush[3]; out->roof = w->crush[4]; out->level = w->level;
}
int br_crash_part_mask(int car) { Wreck *w = wreck_of(car); return w ? w->parts : 0; }

static void wreck_matrix(const Wreck *w, PG_M4 *m)
{
    PG_V3 origin = pg_v3_sub(w->b.p, m3_mul(&w->b.R, pg_v3(0, w->cy, 0)));
    *m = m3_to_m4(&w->b.R, origin);
    float sq = 1.0f - 0.34f * w->crush[4] - 0.10f * w->level;
    float sz = 1.0f - 0.10f * (w->crush[0] + w->crush[1]), sx = 1.0f - 0.06f * (w->crush[2] + w->crush[3]);
    *m = pg_m4_mul(*m, pg_m4_scale(sx, sq, sz));
}
int br_crash_matrix(const BR_Car *c, PG_M4 *m)
{
    Wreck *w = wreck_of(c->index);
    if (!w) return 0;
    wreck_matrix(w, m);
    return 1;
}
float br_crash_ground_y(const BR_Car *c)
{
    Wreck *w = wreck_of(c->index);
    return w ? w->b.ground_y : c->pos.y;
}

/* ================================================================= the description line */
static void line_put(int kind, const char *text, int bump)
{
    for (int i = 0; i < line.n; i++)
        if (line.it[i].kind == kind) {
            if (strcmp(line.it[i].text, text) != 0) {
                snprintf(line.it[i].text, sizeof line.it[i].text, "%s", text);
                if (bump) line.it[i].born = view.now;
            }
            return;
        }
    if (line.n == CRASH_ITEMS) { memmove(&line.it[0], &line.it[1], sizeof(CrashItem) * (CRASH_ITEMS - 1)); line.n--; }
    CrashItem *it = &line.it[line.n++];
    snprintf(it->text, sizeof it->text, "%s", text);
    it->kind = kind; it->born = view.now;
}
int br_crash_description(char *buf, int n)
{
    if (n > 0) buf[0] = 0;
    if (!line.n || pstate != BR_CS_CRASH) return 0;
    int len = 0;
    for (int i = 0; i < line.n && len < n - 1; i++)
        len += snprintf(buf + len, (size_t)(n - len), "%s%s", i ? " + " : "", line.it[i].text);
    return line.n;
}

/* ================================================================= events and points */
static int escalated_points(void)
{
    int pts = T.take_base + T.take_step * wreck_count_event;
    return pts > T.take_max ? T.take_max : pts;
}
void br_crash_reset(void)
{
    for (int i = 0; i < MAXW; i++)
        if (W[i].active) { BR_Car *c = &br_cars()[W[i].car]; c->flags &= ~(uint32_t)BR_CF_WRECKED; W[i].active = 0; }
    br_debris_clear();
    memset(&stats, 0, sizeof stats);
    wreck_count_event = 0; pstate = BR_CS_NONE; cut_active = 0; ts_set = 0; ghost_t = 0; cut_cd = 0;
    memset(&popup, 0, sizeof popup);
    br_set_timescale(1.0f);
}

/* ================================================================= making a wreck */
typedef struct { int kind; PG_V3 n, at; float vn; int other; PG_V3 vo; float inv_m_o; } Hit;
enum { HIT_NONE, HIT_WALL, HIT_CAR, HIT_LAND };

static void spawn_parts(Wreck *w, const BR_Car *c, PG_V3 at, PG_V3 n, float strength)
{
    /* parts in car-local coordinates (x right, y up from the road, -z forward), picked by closeness to the impact */
    static const struct { int kind, bit; float x, y, z; } P[10] = {
        { DB_BONNET, BR_PART_BONNET, 0, 0.80f, -1.30f }, { DB_BOOT, BR_PART_BOOT, 0, 0.82f, 1.55f },
        { DB_BUMPER_F, BR_PART_BUMPER_F, 0, 0.36f, -2.15f }, { DB_BUMPER_R, BR_PART_BUMPER_R, 0, 0.36f, 2.15f },
        { DB_DOOR_L, BR_PART_DOOR_L, -0.96f, 0.55f, 0.20f }, { DB_DOOR_R, BR_PART_DOOR_R, 0.96f, 0.55f, 0.20f },
        { DB_WHEEL, BR_PART_WHEEL0, -0.88f, 0.34f, -1.35f }, { DB_WHEEL, BR_PART_WHEEL1, 0.88f, 0.34f, -1.35f },
        { DB_WHEEL, BR_PART_WHEEL2, -0.88f, 0.34f, 1.35f }, { DB_WHEEL, BR_PART_WHEEL3, 0.88f, 0.34f, 1.35f } };
    int want = 6 + (strength > 0.55f ? 2 : 0) + (strength > 0.85f ? 2 : 0);
    PG_V3 il = m3_mul_t(&w->b.R, pg_v3_sub(at, w->b.p));                 /* impact point in body axes */
    float k = c->half_len / 2.2f;
    int used = 0; int taken[10] = { 0 };
    for (int pass = 0; pass < want && pass < 10; pass++) {
        int best = -1; float bd = 1e9f;
        for (int i = 0; i < 10; i++) {
            if (taken[i] || (w->parts & P[i].bit)) continue;
            float dx = P[i].x - il.x, dy = (P[i].y - w->cy) - il.y, dz = P[i].z * k - il.z;
            float d2 = dx * dx + dy * dy * 0.5f + dz * dz + pg_rand_range(0.0f, 2.5f);           /* a little randomness: not always the same parts */
            if (d2 < bd) { bd = d2; best = i; }
        }
        if (best < 0) break;
        taken[best] = 1; used++;
        w->parts |= P[best].bit;
        BR_Panel pn; int real = br_cars_panel(c->model, c->paint, best, &pn);
        PG_V3 loc = real ? pg_v3(pn.centre.x, pn.centre.y - w->cy, pn.centre.z) : pg_v3(P[best].x, P[best].y - w->cy, P[best].z * k);
        PG_V3 wr = m3_mul(&w->b.R, loc);
        PG_V3 pos = pg_v3_add(w->b.p, wr);
        PG_V3 vel = pg_v3_add(rb_vel_at(&w->b, pos), pg_v3_add(pg_v3_scale(pg_v3_norm(wr), 2.0f + 5.0f * strength), pg_v3_scale(n, 1.0f + 5.0f * strength)));
        vel.y += 1.5f + 5.0f * strength * pg_randf();
        PG_V3 spin = pg_v3(pg_rand_range(-12, 12), pg_rand_range(-12, 12), pg_rand_range(-12, 12));
        br_debris_spawn(P[best].kind, c->index, pos, vel, spin, &w->b.R, 1.0f, c->model, c->paint, best);
    }
    if (used && w->real_age > 0.3f) br_audio_debris(clampf(0.3f + strength * 0.6f, 0.0f, 1.0f), at);    /* a later hit shed more parts (the first hit's clatter is in the wreck sample) */
}

static void hit_effects(Wreck *w, BR_Car *c, PG_V3 at, PG_V3 n, float strength, int what)
{
    PG_V3 vdir = pg_v3_norm(pg_v3_add(pg_v3_scale(n, 0.7f), pg_v3(0, 0.5f, 0)));
    br_fx_sparks(at, vdir, 10 + (int)(22 * strength), 7.0f + 12.0f * strength);
    br_fx_burst(at, 0.8f + 1.3f * strength);
    br_debris_burst(c->index, at, w->b.v, 8 + (int)(10 * strength), 5.0f + 10.0f * strength);
    if (c->index == BR_PLAYER) br_camera_shake(0.5f + 0.5f * strength);
    br_fx_impact(at, n, strength);                                   /* the first impact's sound is the wreck sample's own (audio.c, from EV_WRECK) */
    br_event(EV_CRASH_IMPACT, c->index, what, strength);
}

static const char *cause_text(const Wreck *w)
{
    switch (w->cause) {
    case BR_WRECK_WALL: return "HIT WALL";
    case BR_WRECK_TRAFFIC: return w->oncoming ? "HEAD ON" : "HIT TRAFFIC";
    case BR_WRECK_SHUNT: return "SHOVED";
    case BR_WRECK_LANDING: return "BAD LANDING";
    case BR_WRECK_HIT_WRECK: return "HIT A WRECK";
    default: return "WRECKED";
    }
}

static void player_begin(Wreck *w, BR_Car *c);
static void cutaway_begin(Wreck *w, BR_Car *victim);

static Wreck *wreck_alloc(void)
{
    for (int i = 0; i < MAXW; i++) if (!W[i].active) return &W[i];
    /* full: the oldest non-player wreck is retired on the spot ("comes to rest and fades") */
    int best = -1; float age = -1;
    for (int i = 0; i < MAXW; i++)
        if (W[i].car != BR_PLAYER && W[i].real_age > age) { age = W[i].real_age; best = i; }
    if (best < 0) return NULL;
    BR_Car *c = &br_cars()[W[best].car];
    W[best].active = 0;
    if (c->role == BR_ROLE_TRAFFIC) { c->flags &= ~(uint32_t)BR_CF_WRECKED; if (hooks.retire_car) hooks.retire_car(c->index); else br_car_free(c->index); }
    else if (c->role == BR_ROLE_RIVAL) { c->flags &= ~(uint32_t)BR_CF_WRECKED; if (hooks.respawn_car) hooks.respawn_car(c->index); }
    br_event(EV_WRECK_GONE, c->index, -1, 0);
    return &W[best];
}

static int credit_for(const BR_Car *c)
{
    if (shove_t[c->index] < T.shove_window && shove_by[c->index] >= 0) return shove_by[c->index];
    if (c->last_hit_by >= 0 && c->last_hit_by < NCARS && c->last_hit_t < T.shove_window && c->last_hit_by != c->index) return c->last_hit_by;
    return -1;
}

/* ---- the explicit part of each kind of collision: an impulse on the freshly made body */
static void apply_hit(Wreck *w, BR_Car *c, const Hit *h)
{
    RBody *b = &w->b;
    float m = 1.0f / b->inv_m;
    if (h->kind == HIT_WALL) {
        PG_V3 n = h->n;
        float vin = h->vn, ang = c->wall_angle;
        PG_V3 vdir = pg_v3_norm(horiz(car_dir(c)));
        if (c->speed < 0) vdir = pg_v3_scale(vdir, -1.0f);
        float vt = ang > 0.06f ? vin / tanf(ang) : fabsf(c->speed);
        vt = clampf(vt, 0.3f * vin, 95.0f);
        b->v = pg_v3_add(pg_v3_scale(vdir, vt), pg_v3_add(pg_v3_scale(n, -vin), v3(0, c->vy, 0)));
        int bi = 0; float bd = 1e9f;                                     /* the corner nearest the wall takes the blow */
        PG_V3 at = b->p;
        for (int i = 0; i < b->npts; i++) {
            PG_V3 pos = pg_v3_add(b->p, m3_mul(&b->R, b->pt[i]));
            float dd = pg_v3_dot(n, pos);
            if (dd < bd) { bd = dd; bi = i; at = pos; }
        }
        (void)bi;
        float Jn = m * (1.0f + b->e_w) * vin * 0.85f;
        rb_impulse(b, pg_v3_scale(n, Jn), at);
        rb_impulse(b, pg_v3_scale(vdir, -b->mu_w * Jn), at);
        /* a steep hit at speed throws the car up and over: lift on the corner that hit */
        rb_impulse(b, v3(0, m * 0.10f * vin, 0), at);
        float st = clampf(vin / 22.0f, 0.2f, 1.0f);
        hit_effects(w, c, at, n, st, BR_HIT_BARRIER);
        spawn_parts(w, c, at, n, st);
        float side = pg_v3_dot(n, m3_col(&b->R, 0)) > 0 ? -1.0f : 1.0f;      /* which flank met the wall */
        w->crush[side > 0 ? 3 : 2] = clampf(w->crush[side > 0 ? 3 : 2] + 0.5f * st, 0, 1);
        w->level = clampf(w->level + 0.5f * st, 0, 1);
    } else if (h->kind == HIT_CAR) {
        PG_V3 n = h->n;                                                  /* from the other car to this one, horizontal */
        PG_V3 vrel = pg_v3_sub(b->v, h->vo);
        float closing = -pg_v3_dot(vrel, n);
        if (closing < 1.0f) closing = fmaxf(1.0f, h->vn);
        float Jn = (1.0f + 0.25f) * closing / (b->inv_m + h->inv_m_o);
        PG_V3 at = h->at; at.y = w->b.ground_y + 0.35f;
        PG_V3 low = pg_v3_add(b->p, pg_v3_scale(n, -0.0f));
        (void)low;
        rb_impulse(b, pg_v3_scale(n, Jn), at);
        rb_impulse(b, v3(0, m * 0.12f * fminf(closing, 60.0f), 0), at);   /* a car hit low at speed is thrown up */
        float st = clampf(closing / 40.0f, 0.3f, 1.0f);
        hit_effects(w, c, at, n, st, BR_HIT_CAR_BODY);
        spawn_parts(w, c, at, n, st);
        PG_V3 fl = m3_mul_t(&b->R, n);
        if (fl.z > 0.4f) w->crush[0] = clampf(w->crush[0] + 0.6f * st, 0, 1);       /* hit on the nose */
        else if (fl.z < -0.4f) w->crush[1] = clampf(w->crush[1] + 0.6f * st, 0, 1);
        else w->crush[fl.x > 0 ? 2 : 3] = clampf(w->crush[fl.x > 0 ? 2 : 3] + 0.5f * st, 0, 1);
        w->level = clampf(w->level + 0.6f * st, 0, 1);
    } else if (h->kind == HIT_LAND) {
        float im = h->vn;
        float rs = c->slip != 0 ? (c->slip > 0 ? 1.0f : -1.0f) : (c->roll >= 0 ? 1.0f : -1.0f);
        PG_V3 fwd = m3_col(&b->R, 2);                                    /* body z axis = backwards */
        b->v.y = fmaxf(b->v.y, 0.0f) + 0.30f * im;                      /* it bounces back up off its nose/roof */
        b->w = pg_v3_add(b->w, pg_v3_scale(fwd, -rs * (2.5f + 0.35f * im)));
        float st = clampf(im / 14.0f, 0.35f, 1.0f);
        PG_V3 at = pg_v3_add(b->p, v3(0, -b->half.y, 0));
        hit_effects(w, c, at, v3(0, 1, 0), st, BR_HIT_GROUND);
        spawn_parts(w, c, at, v3(0, 1, 0), st * 0.8f);
        w->crush[4] = clampf(w->crush[4] + 0.5f * st, 0, 1);
        w->level = clampf(w->level + 0.5f * st, 0, 1);
    } else {                                                             /* generic: a lurch and a spin */
        b->v = pg_v3_scale(b->v, 0.7f);
        b->v.y += 3.0f;
        b->w = pg_v3_add(b->w, v3(0, pg_rand_range(-2, 2), 0));
        PG_V3 at = b->p;
        hit_effects(w, c, at, v3(0, 1, 0), 0.5f, BR_HIT_GROUND);
        spawn_parts(w, c, at, v3(0, 1, 0), 0.5f);
    }
}

/* The takedown itself (bar reward, points, EV_TAKEDOWN) was paid by T3 in br_drive_wreck(); this only keeps our own tally and
 * words the banner of the cutaway with the value T3 awarded. */
static void takedown_note(Wreck *w, BR_Car *victim, int culprit)
{
    if (victim->role != BR_ROLE_RIVAL) return;
    BR_WreckInfo wi;
    int have = br_wreck_last(&wi) && wi.victim == victim->index;
    int pts = have ? wi.value : escalated_points();
    wreck_count_event++;
    stats.wrecks_caused++;
    if (pstate == BR_CS_CRASH) {                                              /* the player's own wreck took a rival out: a double wreck */
        stats.double_wrecks++; ++w->rivals_hit; p_double = 1;
        br_event(EV_CRASH_BONUS, BR_PLAYER, BR_BONUS_DOUBLE, (float)pts);
    }
    stats.bonus_points += pts;
    br_event(EV_CRASH_BONUS, BR_PLAYER, BR_BONUS_TAKEDOWN, (float)pts);
    w->took_credit = 1;
    snprintf(cut_title, sizeof cut_title, "%s", have && wi.type == BR_WT_STEERED ? "DOUBLE WRECK"
              : w->cause == BR_WRECK_WALL || (w->cause == BR_WRECK_SHUNT && w->oncoming == 0 && w->traffic_hit == 0) ? "RIVAL INTO WALL"
              : w->cause == BR_WRECK_TRAFFIC || w->traffic_hit ? "RIVAL INTO TRAFFIC" : "RIVAL WRECKED");
    cut_points = pts;
    (void)culprit;
}

/* The one place a car becomes a wreck on this side: the body, the camera sequence (player) or the cutaway (rival wrecked by the player).
 * The decision and its bookkeeping are T3's (br_drive_wreck); callers outside this function never set BR_CF_WRECKED. */
static Wreck *crash_start(BR_Car *c, int cause, int credit, const Hit *h)
{
    if (c->role == BR_ROLE_NONE || (c->flags & BR_CF_WRECKED)) return NULL;
    if (c->flags & BR_CF_GHOST) return NULL;                                   /* respawn grace: nothing wrecks it */
    if (c->index == BR_PLAYER && pstate == BR_CS_RESPAWN && ghost_t > 0) return NULL;
    if (!br_car_finite(c)) br_car_recover(c);
    Wreck *w = wreck_alloc();
    if (!w) return NULL;
    memset(w, 0, sizeof *w);
    w->active = 1; w->car = c->index; w->cause = cause; w->credit = credit;
    float hy = body_hy(c);
    w->cy = hy + 0.03f;
    float mass = 1000.0f * (c->mass > 0.2f ? c->mass : 1.0f);
    rb_box(&w->b, pg_v3(c->half_wid, hy, c->half_len), mass);
    w->b.R = m3_euler(c->yaw, c->pitch, c->roll);
    w->b.p = pg_v3_add(c->pos, m3_mul(&w->b.R, pg_v3(0, w->cy, 0)));
    w->b.v = car_vel(c);
    w->b.w = v3(0, -c->yaw_rate * 0.5f, 0);
    w->b.s_hint = c->s;
    w->s_total0 = c->s_total; w->s0 = c->s;
    w->oncoming = (h && h->kind == HIT_CAR && h->other >= 0 && br_cars()[h->other].role == BR_ROLE_TRAFFIC && br_cars()[h->other].dir != c->dir);
    c->flags |= BR_CF_WRECKED;
    c->flags &= ~(uint32_t)(BR_CF_BOOSTING | BR_CF_DRIFTING | BR_CF_BRAKING | BR_CF_SCRAPING | BR_CF_ONCOMING);
    c->boost_fx = 0; c->wreck_t = 0; c->drift_dir = 0;
    if (c->index != BR_PLAYER) { memset(&c->ctl, 0, sizeof c->ctl); }
    rb_step(&w->b, 0.0f);                                                         /* fills the track frame, nothing moves */
    w->b.state &= ~RB_ASLEEP;
    if (h) apply_hit(w, c, h);
    /* EV_WRECK is raised by T3's br_drive_wreck() for every racer (once); traffic wrecks are not race events and raise nothing */
    if (c->index == BR_PLAYER) player_begin(w, c);
    else if (credit == BR_PLAYER && c->role == BR_ROLE_RIVAL) {
        takedown_note(w, c, credit);
        if (!cut_active && pstate != BR_CS_CRASH && cut_cd <= 0) {
            BR_Car *p = br_player();
            float dx = c->pos.x - p->pos.x, dz = c->pos.z - p->pos.z;
            if (dx * dx + dz * dz < T.cut_range * T.cut_range) cutaway_begin(w, c);
        }
    }
    return w;
}

static int is_racer(const BR_Car *c) { return c->role == BR_ROLE_PLAYER || c->role == BR_ROLE_RIVAL; }
static int is_traffic(const BR_Car *c) { return c->role == BR_ROLE_TRAFFIC; }

/* A wreck this module wants (a bad landing, a flying wreck hitting a car, the dev trigger).  A racer goes through T3 first so that
 * its penalty, reward, points and the single EV_WRECK happen exactly once; T3 may refuse (respawn grace, already down). */
static Wreck *wreck_request(BR_Car *c, int cause, int credit, const Hit *h, float rel_speed)
{
    if (c->role == BR_ROLE_NONE || (c->flags & (BR_CF_WRECKED | BR_CF_GHOST))) return NULL;
    if (!is_racer(c)) return crash_start(c, cause, credit, h);
    if (br_drive_is_down(c->index)) return NULL;
    br_drive_wreck(c->index, credit, cause, rel_speed);
    if (!br_drive_is_down(c->index)) return NULL;
    return crash_start(c, cause, credit, h);
}

/* ================================================================= detection */
static void shove_note(int victim, int by)
{
    if (victim < 0 || victim >= NCARS || by < 0 || by >= NCARS) return;
    shove_by[victim] = by; shove_t[victim] = 0;
}

void br_crash_report_contact(int a, int b, float closing, PG_V3 normal, PG_V3 point)
{
    (void)point;
    if (a < 0 || b < 0 || a >= NCARS || b >= NCARS || a == b) return;
    if (pair_cd[a][b] > 0 || pair_cd[b][a] > 0) return;
    pair_cd[a][b] = pair_cd[b][a] = 0.25f;
    BR_Car *ca = &br_cars()[a], *cb = &br_cars()[b];
    if (ca->role == BR_ROLE_NONE || cb->role == BR_ROLE_NONE) return;
    (void)normal;
    if (closing >= T.shove_closing) {
        /* whoever is moving faster toward the other is the shover; both are remembered when it is close */
        float va = fabsf(ca->speed), vb = fabsf(cb->speed);
        if (ca->role != BR_ROLE_TRAFFIC && cb->role != BR_ROLE_TRAFFIC) {
            if (va >= vb) shove_note(b, a); else shove_note(a, b);
            if (fabsf(va - vb) < 2.0f) { shove_note(a, b); shove_note(b, a); }
        }
    }
}

static float inv_mass_of(const BR_Car *c) { return 1.0f / (1000.0f * (c->mass > 0.2f ? c->mass : 1.0f)); }

static void consider_landing(BR_Car *c, float impact)
{
    if (c->flags & (BR_CF_WRECKED | BR_CF_GHOST)) return;
    int sloppy = (c->flags & BR_CF_DRIFTING) || fabsf(c->slip) > T.land_slip || fabsf(c->roll) > T.land_roll;
    if (!((impact >= T.land_impact_min && sloppy) || impact >= T.land_impact_any)) return;
    Hit h = { .kind = HIT_LAND, .n = v3(0, 1, 0), .at = c->pos, .vn = impact, .other = -1 };
    wreck_request(c, BR_WRECK_LANDING, credit_for(c), &h, impact);
}

/* What T3 recorded about the contact that wrecked `c` (br_contact_last), turned into the impact the body is hit with. */
static Hit hit_from_contact(BR_Car *c)
{
    Hit h = { .kind = HIT_NONE, .other = -1 };
    BR_Contact k;
    if (!br_contact_last(c->index, &k) || k.age > 0.25f) return h;
    if (k.against == BR_AGAINST_WALL) {
        BR_TrackPoint tp; br_track_at(c->s, &tp);
        float side = c->d >= 0 ? 1.0f : -1.0f;
        PG_V3 hr = pg_v3_norm(horiz(tp.right));
        h = (Hit){ .kind = HIT_WALL, .n = pg_v3_scale(hr, -side), .at = c->pos, .vn = k.rel_speed, .other = -1 };
    } else if (k.other >= 0 && k.other < NCARS && br_cars()[k.other].role != BR_ROLE_NONE) {
        const BR_Car *o = &br_cars()[k.other];
        PG_V3 n = pg_v3_norm(horiz(pg_v3_sub(c->pos, o->pos)));
        float closing = k.rel_speed > 1.0f ? k.rel_speed : 0.5f * k.rel_total;
        h = (Hit){ .kind = HIT_CAR, .n = n, .at = k.point, .vn = closing, .other = k.other, .vo = car_vel(o), .inv_m_o = inv_mass_of(o) };
    }
    return h;
}

/* T3 decided (EV_WRECK, once per wreck): show it.  A traffic car the victim hit is knocked over with it. */
static void consume_wreck_event(int victim, int cause, int credit)
{
    BR_Car *c = &br_cars()[victim];
    if (c->role == BR_ROLE_NONE || (c->flags & BR_CF_WRECKED) || wreck_of(victim)) return;
    Hit h = hit_from_contact(c);
    Wreck *w = crash_start(c, cause, credit, &h);
    if (!w) return;
    if (h.kind == HIT_CAR && h.other >= 0) {
        BR_Car *t = &br_cars()[h.other];
        if (is_traffic(t)) {
            w->traffic_hit++;
            if (!(t->flags & (BR_CF_WRECKED | BR_CF_GHOST))) {
                Hit ht = { .kind = HIT_CAR, .n = pg_v3_scale(h.n, -1.0f), .at = h.at, .vn = h.vn, .other = victim, .vo = car_vel(c), .inv_m_o = inv_mass_of(c) };
                crash_start(t, BR_WRECK_TRAFFIC, -1, &ht);
            }
        }
    }
}

/* ================================================================= wreck vs cars, wreck vs wreck */
/* A tumbling wreck hit something AFTER its first impact (that one is carried by the wreck sample and T3's hit events): the event for
 * the HUD and fx, and the matching impact sound (rate limited inside the audio module). */
static void tumble_impact(int car, int what, float strength, PG_V3 at)
{
    br_event(EV_CRASH_IMPACT, car, what, strength);
    br_audio_impact(strength, at);
    if (crash_log) pg_log("[crash] impact car=%d what=%d strength=%.2f", car, what, strength);
}

static void wreck_vs_cars(Wreck *w, BR_Car *wc)
{
    BR_Car *cs = br_cars();
    for (int i = 0; i < NCARS; i++) {
        BR_Car *o = &cs[i];
        if (o->role == BR_ROLE_NONE || i == w->car || (o->flags & (BR_CF_WRECKED | BR_CF_GHOST))) continue;
        float dx = o->pos.x - w->b.p.x, dz = o->pos.z - w->b.p.z;
        float reach = w->b.radius + o->half_len + 0.5f;
        if (dx * dx + dz * dz > reach * reach) continue;
        if (fabsf(o->pos.y + 0.6f - w->b.p.y) > 2.6f) continue;
        if (pair_cd[w->car][i] > 0) continue;
        /* the wreck's corners against the car's box in the plan */
        float sy = sinf(o->yaw), cy2 = cosf(o->yaw);
        int hit = 0; PG_V3 hp = w->b.p;
        for (int k = 0; k < w->b.npts && !hit; k++) {
            PG_V3 pos = pg_v3_add(w->b.p, m3_mul(&w->b.R, w->b.pt[k]));
            float px = pos.x - o->pos.x, pz = pos.z - o->pos.z;
            float lf = px * sy + pz * -cy2, lr = px * cy2 + pz * sy;
            if (fabsf(lf) < o->half_len && fabsf(lr) < o->half_wid && pos.y > o->pos.y - 0.2f && pos.y < o->pos.y + 1.7f) { hit = 1; hp = pos; }
        }
        if (!hit) continue;
        pair_cd[w->car][i] = pair_cd[i][w->car] = 0.35f;
        PG_V3 vo = car_vel(o);
        PG_V3 n = pg_v3_norm(horiz(pg_v3_sub(o->pos, w->b.p)));              /* wreck -> car */
        PG_V3 vrel = pg_v3_sub(vo, rb_vel_at(&w->b, hp));
        float closing = -pg_v3_dot(vrel, n);
        if (closing < 0.5f) continue;
        float st = clampf(closing / 30.0f, 0.15f, 1.0f);
        if (closing >= T.wreck_hit_closing) {
            /* a car runs into the wreck (or the flying wreck into the car): it wrecks too.  The PLAYER's own wreck steered into a rival is
             * "steer the wreck": T3 pays it as a takedown credited to the player and cancels the player's bar penalty. */
            Hit h = { .kind = HIT_CAR, .n = n, .at = hp, .vn = closing, .other = w->car, .vo = rb_vel_at(&w->b, hp), .inv_m_o = w->b.inv_m };
            Wreck *wo;
            if (is_traffic(o)) wo = crash_start(o, BR_WRECK_TRAFFIC, -1, &h);
            else wo = wreck_request(o, BR_WRECK_HIT_WRECK, w->car == BR_PLAYER && pstate == BR_CS_CRASH ? BR_PLAYER : -1, &h, closing);
            if (wo && w->car == BR_PLAYER) { w->rivals_hit += o->role == BR_ROLE_RIVAL; w->traffic_hit += is_traffic(o); }
            if (wo && w->car == BR_PLAYER && is_traffic(o)) line_put(LK_TRAFFIC, "TRAFFIC", 1);
            /* the wreck takes the reaction: pushed back along the contact normal */
            rb_impulse(&w->b, pg_v3_scale(n, -0.6f * closing / (w->b.inv_m + h.inv_m_o) * 0.5f), hp);
        } else {
            rb_impulse(&w->b, pg_v3_scale(n, -closing / (w->b.inv_m + 1.0f / (1000.0f * o->mass)) * 0.6f), hp);
            o->speed *= 0.85f;
        }
        tumble_impact(w->car, BR_HIT_CAR_BODY, st, hp);
        br_fx_sparks(hp, v3(0, 0.6f, 0), 8, 8.0f);
    }
}

static void wreck_vs_wreck(void)
{
    for (int i = 0; i < MAXW; i++) {
        if (!W[i].active) continue;
        for (int j = i + 1; j < MAXW; j++) {
            if (!W[j].active) continue;
            RBody *a = &W[i].b, *b = &W[j].b;
            PG_V3 d = pg_v3_sub(b->p, a->p);
            float dist = sqrtf(d.x * d.x + d.z * d.z), rr = (a->half.z + b->half.z) * 0.78f;
            if (dist >= rr || fabsf(d.y) > 1.8f) continue;
            PG_V3 n = dist > 0.05f ? pg_v3(d.x / dist, 0, d.z / dist) : pg_v3(1, 0, 0);
            float vn = pg_v3_dot(pg_v3_sub(a->v, b->v), n);
            if (vn <= 0.8f) continue;
            float J = (1.0f + 0.30f) * vn / (a->inv_m + b->inv_m);
            PG_V3 at = pg_v3_lerp(a->p, b->p, 0.5f);
            rb_impulse(a, pg_v3_scale(n, -J), at);
            rb_impulse(b, pg_v3_scale(n, J), at);
            br_fx_sparks(at, v3(0, 0.6f, 0), 8, 7.0f);
            tumble_impact(W[i].car, BR_HIT_CAR_BODY, clampf(vn / 25.0f, 0.1f, 1.0f), at);
        }
    }
}

/* ================================================================= per-tick wreck update */
static void wreck_sync(Wreck *w, BR_Car *c)
{
    RBody *b = &w->b;
    PG_V3 origin = pg_v3_sub(b->p, m3_mul(&b->R, pg_v3(0, w->cy, 0)));
    float y, p, r;
    m3_to_euler(&b->R, &y, &p, &r);
    c->pos = origin; c->yaw = y; c->pitch = p; c->roll = r; c->heading = y;
    PG_V3 f = pg_v3(sinf(y), 0, -cosf(y));
    c->speed = b->v.x * f.x + b->v.z * f.z; c->vy = b->v.y;
    if (c->hd) { float cap = c->hd->top_speed * c->hd->boost_speed; if (c->speed > cap) c->speed = cap; else if (c->speed < -cap) c->speed = -cap; }
    c->s = b->s; c->d = b->d; c->yaw_rate = -b->w.y;
    c->susp = 3.0f * (0.45f * w->crush[4] + 0.20f * w->level);               /* vertical squash through br_car_matrix until cars.c asks br_crash_matrix */
    c->air_time = (b->air_t > 0.05f) ? b->air_t : 0.0f;
    if (b->air_t > 0.05f) c->flags |= BR_CF_AIRBORNE; else c->flags &= ~(uint32_t)BR_CF_AIRBORNE;
    c->wreck_t = w->real_age;
    c->boost_fx = 0;
}

static void wreck_smoke(Wreck *w, BR_Car *c)
{
    /* effects polish: a layered dust cloud trails every moving wreck (dust while it slides, darker smoke with damage) */
    float sp = pg_v3_len(w->b.v);
    if (sp < 3.0f && w->level < 0.25f) return;
    w->smoke_t -= PG_DT;
    if (w->smoke_t > 0 || w->real_age > 12.0f) return;
    w->smoke_t = 0.04f + 0.06f * (1.0f - w->level);
    PG_V3 at = pg_v3_add(w->b.p, m3_mul(&w->b.R, pg_v3(0, 0.1f, -1.3f * c->half_len / 2.2f)));
    br_fx_wreck_cloud(at, w->b.v, 1.1f + 0.8f * w->level, w->level);
}

static void retire(Wreck *w)
{
    BR_Car *c = &br_cars()[w->car];
    w->active = 0;
    br_event(EV_WRECK_GONE, c->index, -1, 0);
    if (c->index == BR_PLAYER) return;
    c->flags &= ~(uint32_t)BR_CF_WRECKED;
    if (c->role == BR_ROLE_TRAFFIC) { if (hooks.retire_car) hooks.retire_car(c->index); else br_car_free(c->index); }
    else if (c->role == BR_ROLE_RIVAL) {
        if (hooks.respawn_car) hooks.respawn_car(c->index);
        else {                                                                     /* default: rolling respawn on the road ahead of the wreck */
            const BR_Handling *hd = c->hd;
            float vmax = hd ? hd->top_speed * hd->boost_speed : 80.0f;
            c->susp = 0; c->boost = 0;
            { float rs = geo_advance(geo_race_s(w->b.s), 50.0f); br_car_place(c, rs, br_track_snap_lane(rs, br_lane_centre(1), 1), T.respawn_speed * vmax, 1); }
            c->flags |= BR_CF_GHOST; c->wreck_t = 0;
        }
    }
}

static void update_wrecks(void)
{
    BR_Car *cs = br_cars();
    float dt = br_dt();
    BR_Car *p = br_player();
    for (int i = 0; i < MAXW; i++) {
        Wreck *w = &W[i];
        if (!w->active) continue;
        BR_Car *c = &cs[w->car];
        if (c->role == BR_ROLE_NONE) { w->active = 0; continue; }
        w->age += dt; w->real_age += PG_DT;
        if (w->impact_cd > 0) w->impact_cd -= PG_DT;
        int was_ground = w->b.state & RB_ON_GROUND;
        rb_step(&w->b, dt);
        RBody *b = &w->b;
        wreck_sync(w, c);
        /* counters for the description */
        float sp = pg_v3_len(b->v);
        if (b->air_t > 0.05f) w->air += dt;
        w->roll_acc += pg_v3_dot(b->w, m3_col(&b->R, 2)) * dt * -1.0f;
        w->pitch_acc += pg_v3_dot(b->w, m3_col(&b->R, 0)) * dt;
        if ((b->state & RB_ON_GROUND) && sp > 2.0f) w->slide += sqrtf(b->v.x * b->v.x + b->v.z * b->v.z) * dt;
        if (b->state & RB_OFF_ROAD) w->left_road = 1;
        /* impacts */
        if (b->imp_ground > 4.0f && w->impact_cd <= 0 && !was_ground) {
            float st = clampf(b->imp_ground / 16.0f, 0.1f, 1.0f);
            w->impact_cd = 0.18f;
            tumble_impact(c->index, BR_HIT_GROUND, st, b->scrape_at);
            br_fx_impact(b->scrape_at, v3(0, 1, 0), st);
            br_fx_burst(b->scrape_at, 0.5f + st);
            if (c->index == BR_PLAYER) br_camera_shake(0.15f * st);
            w->level = clampf(w->level + 0.06f * st, 0, 1);
            w->crush[4] = clampf(w->crush[4] + 0.12f * st, 0, 1);
            if (st > 0.45f && pg_v3_dot(m3_col(&b->R, 1), v3(0, 1, 0)) < 0.2f) {                /* a hard hit while not on its wheels: another panel goes */
                PG_V3 at = b->scrape_at;
                spawn_parts(w, c, at, v3(0, 1, 0), st * 0.5f);
            }
        }
        if (b->imp_wall > 4.0f && w->impact_cd <= 0) {
            float st = clampf(b->imp_wall / 16.0f, 0.1f, 1.0f);
            w->impact_cd = 0.18f;
            tumble_impact(c->index, BR_HIT_BARRIER, st, b->wall_at);
            br_fx_impact(b->wall_at, v3(0, 0.3f, 0), st);
            br_fx_sparks(b->wall_at, v3(0, 0.5f, 0), 8 + (int)(10 * st), 8.0f + 8.0f * st);
            if (c->index == BR_PLAYER) br_camera_shake(0.2f * st);
            w->level = clampf(w->level + 0.08f * st, 0, 1);
        }
        if (b->scrape > 4.0f && (b->state & RB_ON_GROUND) && ((int)(w->real_age * 60.0f) & 1) == 0) {
            PG_V3 dir = pg_v3_norm(pg_v3_add(pg_v3_scale(pg_v3_norm(horiz(b->v)), -1.0f), v3(0, 0.35f, 0)));
            br_fx_scrape(b->scrape_at, pg_v3_norm(horiz(b->v)), b->scrape);
            br_fx_sparks(b->scrape_at, dir, 1, 4.0f + 0.35f * b->scrape);
        }
        if (b->wall_scrape > 4.0f && ((int)(w->real_age * 60.0f) & 1) == 0) {
            PG_V3 dir = pg_v3_norm(pg_v3_add(pg_v3_scale(pg_v3_norm(horiz(b->v)), -1.0f), v3(0, 0.4f, 0)));
            br_fx_scrape(b->wall_at, pg_v3_norm(horiz(b->v)), b->wall_scrape);
            br_fx_sparks(b->wall_at, dir, 1, 5.0f + 0.3f * b->wall_scrape);
        }
        if ((b->state & RB_SPLASH) && !w->splashed) {                     /* it came down in the sea: spray, then it settles */
            w->splashed = 1;
            for (int k = 0; k < 4; k++) br_fx_burst(pg_v3_add(b->p, v3(pg_rand_range(-1, 1), 0.3f, pg_rand_range(-1, 1))), 2.4f);
            b->v = pg_v3_scale(b->v, 0.15f); b->w = pg_v3_scale(b->w, 0.25f);
            tumble_impact(c->index, BR_HIT_GROUND, 1.0f, b->p);
        }
        wreck_smoke(w, c);
        wreck_vs_cars(w, c);
        /* rest and retirement */
        if (b->state & RB_ASLEEP) w->rest += PG_DT; else w->rest = 0;
        if (w->car != BR_PLAYER) {
            float life = c->role == BR_ROLE_TRAFFIC ? T.life_traffic : T.life_rival;
            float dx = c->pos.x - p->pos.x, dz = c->pos.z - p->pos.z;
            if (w->rest > life || w->real_age > 10.0f || dx * dx + dz * dz > T.retire_far * T.retire_far || (w->splashed && w->real_age > 2.5f)) retire(w);
        }
    }
    wreck_vs_wreck();
}

/* description counters for the player's wreck */
static void player_line(Wreck *w)
{
    char t[28];
    if (w->air > 0.25f) {
        int tenths = (int)(w->air * 10.0f);
        if (tenths != w->last_air_txt) { w->last_air_txt = tenths; snprintf(t, sizeof t, "AIR %d.%d S", tenths / 10, tenths % 10); line_put(LK_AIR, t, 1); }
    }
    int rolls = (int)(fabsf(w->roll_acc) / PG_TAU + 0.30f);
    if (rolls >= 1) { snprintf(t, sizeof t, rolls == 1 ? "ROLLOVER" : "ROLLS %d", rolls); line_put(LK_ROLL, t, 1); }
    int flips = (int)(fabsf(w->pitch_acc) / PG_TAU + 0.30f);
    if (flips >= 1) { snprintf(t, sizeof t, "%s%s", w->pitch_acc < 0 ? "FRONT FLIP" : "BACK FLIP", flips > 1 ? " X2" : ""); line_put(LK_FLIP, t, 1); }
    int sl = (int)w->slide;
    if (sl >= 6 && sl != w->last_slide_txt) { w->last_slide_txt = sl; snprintf(t, sizeof t, "SLIDE %d M", sl); line_put(LK_SLIDE, t, 1); }
    if (w->left_road) line_put(LK_EDGE, "OFF THE ROAD", 1);
}

/* ================================================================= the player's crash */
static float total_len(void) { return g_mode == BR_CRASHMODE_RAMPAGE ? T.total_rampage : T.total_race; }

static void set_timescale(float k)
{
    br_set_timescale(k);
    br_audio_slowmo(k);
    ts_set = k;
}

static void player_begin(Wreck *w, BR_Car *c)
{
    (void)c;
    if (cut_active) { cut_active = 0; cut_cd = 0; br_audio_rivalcam(0); br_event(EV_CUTAWAY_END, cut_car, BR_PLAYER, 0); }
    pstate = BR_CS_CRASH; pclock = 0; ptotal = total_len(); pshot = BR_SHOT_NONE;
    steer_left = T.steer_budget; steer_held = 0; wide_init = 0;
    p_double = 0;
    p_s_total0 = w->s_total0; p_s0 = w->s0;
    memset(&line, 0, sizeof line);
    memset(&popup, 0, sizeof popup);
    stats.own_crashes++;
    line_put(LK_CAUSE, cause_text(w), 1);
    if (w->cause == BR_WRECK_SHUNT) line_put(LK_WALL, w->traffic_hit ? "TRAFFIC" : "WALL", 1);
    set_timescale(T.slow_scale);
    br_audio_crashcam(1);
    br_event(EV_CRASH_START, BR_PLAYER, w->credit, (float)w->cause);
    br_event(EV_CRASH_SLOWMO, 1, -1, T.slow_scale);
    pg_pad_rumble(br_game()->pad >= 0 ? br_game()->pad : 0, 0.9f, 0.7f, 380);
}

static void consolation(const Wreck *w, char *title, size_t tn, int *points)
{
    int pts = 25; const char *t = "WALL SMASH";
    switch (w->cause) {
    case BR_WRECK_WALL: pts = 25; t = "WALL SMASH"; break;
    case BR_WRECK_TRAFFIC: pts = w->oncoming ? 50 : 40; t = w->oncoming ? "HEAD ON" : "REAR END"; break;
    case BR_WRECK_SHUNT: pts = 40; t = "SHOVED OFF"; break;
    case BR_WRECK_LANDING: pts = 25; t = "BAD LANDING"; break;
    default: pts = 25; t = "WRECK CRASH"; break;
    }
    if (w->left_road) { t = "OVER THE EDGE"; pts += 25; }
    else if (w->pitch_acc * w->pitch_acc > PG_TAU * PG_TAU * 0.5f) { }
    pts += (int)clampf(w->air, 0, 2.0f) * 10;
    int rolls = (int)(fabsf(w->roll_acc) / PG_TAU + 0.30f);
    pts += (rolls > 4 ? 4 : rolls) * 5;
    if (pts > 90) pts = 90;
    snprintf(title, tn, "%s", t);
    *points = pts;
}

static void player_respawn(Wreck *w, BR_Car *p)
{
    const BR_Handling *hd = p->hd;
    float vmax = hd ? hd->top_speed * hd->boost_speed : 80.0f;
    float s_site = w ? w->b.s : p->s, s, d, frac = T.respawn_speed;
    int off = w && (w->left_road || (w->b.state & RB_OFF_ROAD));
    s = geo_advance(geo_race_s(s_site), off ? T.respawn_ahead_off : T.respawn_ahead);
    d = br_track_snap_lane(s, br_lane_centre(1), 1);
    if (hooks.respawn_pose) {
        float hs = s, hd2 = d, hf = frac;
        if (hooks.respawn_pose(s_site, &hs, &hd2, &hf)) { s = hs; d = hd2; frac = hf; }
    }
    char title[28]; int pts = 0;
    if (w) consolation(w, title, sizeof title, &pts); else { snprintf(title, sizeof title, "CRASH"); pts = 25; }
    float total0 = p_s_total0; float s0 = p_s0;
    if (w) { w->active = 0; br_fx_burst(w->b.p, 1.6f); }
    /* T2 picks the spot (rolling respawn pose); T3 owns the hand-back (flags, ghost, ai, bookkeeping).  The bar was already settled by
     * br_drive_wreck() when the wreck was registered: nothing is paid or refunded here. */
    p->flags &= ~(uint32_t)(BR_CF_WRECKED | BR_CF_AIRBORNE);
    br_car_place(p, s, d, frac * vmax, 1);
    p->s_total = total0 + geo_total_delta(s0, p->s);                         /* the lap count must not lose what was driven before the crash */
    br_drive_respawn(p, T.respawn_speed);
    p->susp = 0; p->boost_fx = 0; p->wreck_t = 0; p->air_time = 0;
    br_audio_crashcam(0);                                                  /* the respawn sting itself comes from audio.c when the WRECKED flag drops */
    pstate = BR_CS_RESPAWN; ghost_t = T.ghost_time; p->flags |= BR_CF_GHOST;
    br_camera_snap();
    set_timescale(1.0f); ts_set = 0;
    br_event(EV_CRASH_SLOWMO, 0, -1, 1.0f);
    br_event(EV_CRASH_CUT, BR_SHOT_BACK_TO_CHASE, -1, 0);
    snprintf(popup.title, sizeof popup.title, "%s", title);
    popup.points = pts; popup.age = 0; popup.active = 1;
    stats.bonus_points += pts;
    br_event(EV_CRASH_BONUS, BR_PLAYER, BR_BONUS_CRASH, (float)pts);
    br_event(EV_CRASH_END, BR_PLAYER, -1, (float)pts);
    pg_pad_rumble(br_game()->pad >= 0 ? br_game()->pad : 0, 0.0f, 0.4f, 120);
}

/* the road frame around a point of the track: forward (direction of play), right, and the side toward the road centre */
static void frame_at(float s, float d, PG_V3 *T_, PG_V3 *R_, PG_V3 *inward)
{
    BR_TrackPoint tp; br_track_at(s, &tp);
    *T_ = pg_v3_norm(horiz(tp.tan)); *R_ = pg_v3_norm(horiz(tp.right));
    *inward = pg_v3_scale(*R_, d >= 0 ? -1.0f : 1.0f);
}

static void player_camera(Wreck *w)
{
    PG_V3 Tt, Rr, in;
    frame_at(w->b.s, w->b.d, &Tt, &Rr, &in);
    PG_V3 wp = w->b.p, tgt = pg_v3_add(wp, v3(0, 0.5f, 0));
    PG_V3 eye; float fov = 48.0f;
    float lim = 6.0f;
    if (pshot == BR_SHOT_CLOSE_A) {
        /* effects polish: close A follows the wreck (lag-compensated) so it stays large instead of flying out of a fixed frame */
        PG_V3 wantA = pg_v3_add(wp, pg_v3_add(pg_v3_scale(Tt, -4.2f), pg_v3_add(pg_v3_scale(in, 5.6f), v3(0, 2.2f, 0))));
        wantA = pg_v3_add(wantA, pg_v3_scale(horiz(w->b.v), 1.0f / 9.0f));
        if (pclock <= PG_DT * 1.5f || shotA_eye.y == 0) shotA_eye = wantA;
        float kA = 1.0f - expf(-9.0f * PG_DT);
        shotA_eye.x += (wantA.x - shotA_eye.x) * kA; shotA_eye.z += (wantA.z - shotA_eye.z) * kA; shotA_eye.y += (wantA.y - shotA_eye.y) * kA;
        eye = shotA_eye; fov = 50.0f;
    } else if (pshot == BR_SHOT_CLOSE_B) {
        if (pclock < T.close_a + PG_DT * 1.5f || shotB_eye.y == 0) shotB_eye = pg_v3_add(wp, pg_v3_add(pg_v3_scale(Tt, 15.0f), pg_v3_add(pg_v3_scale(in, 4.0f), v3(0, 1.8f, 0))));
        eye = shotB_eye; fov = 46.0f;
    } else {
        /* effects polish: the wide shot follows the wreck closely (it was 23 m back and left the wreck tiny in the frame) */
        PG_V3 want = pg_v3_add(wp, pg_v3_add(pg_v3_scale(Tt, -12.5f), pg_v3_add(pg_v3_scale(in, 4.8f), v3(0, 3.6f, 0))));
        want = pg_v3_add(want, pg_v3_scale(horiz(w->b.v), 1.0f / 6.5f));          /* lead the wreck by the smoothing lag so the distance stays constant */
        if (!wide_init) { wide_eye = want; wide_init = 1; }
        float k = 1.0f - expf(-6.5f * PG_DT);
        wide_eye.x += (want.x - wide_eye.x) * k; wide_eye.z += (want.z - wide_eye.z) * k;
        float ky = 1.0f - expf(-3.5f * PG_DT);
        wide_eye.y += (want.y - wide_eye.y) * ky;
        eye = wide_eye; fov = 47.0f;
        if (w->b.state & RB_OFF_ROAD) { eye.y = fmaxf(eye.y, wp.y + 3.5f); }
    }
    /* keep the eye above the road and inside the barrier line */
    float es, ed;
    es = br_track_nearest(eye.x, eye.z, w->b.s, &ed);
    BR_TrackPoint tp; br_track_at(es, &tp);
    float wl = tp.wall - 1.0f;
    if (fabsf(ed) > wl && !(w->b.state & RB_OFF_ROAD)) {
        PG_V3 R2 = pg_v3_norm(horiz(tp.right));
        float over = fabsf(ed) - wl, sgn = ed >= 0 ? 1.0f : -1.0f;
        eye.x -= R2.x * over * sgn; eye.z -= R2.z * over * sgn;
    }
    float gy = br_track_height(es, clampf(ed, -lim - 2.0f, lim + 2.0f));
    if (eye.y < gy + 1.1f && !(w->b.state & RB_OFF_ROAD)) eye.y = gy + 1.1f;
    br_camera_override(eye, tgt, fov, 0.0f, 1.0f);
}

static void player_update(void)
{
    BR_Car *p = br_player();
    Wreck *w = wreck_of(BR_PLAYER);
    if (pstate == BR_CS_CRASH) {
        if (!w) { player_respawn(NULL, p); return; }
        pclock += PG_DT;
        int shot = pclock < T.close_a ? BR_SHOT_CLOSE_A : pclock < T.close_a + T.close_b ? BR_SHOT_CLOSE_B : BR_SHOT_WIDE;
        if (shot != pshot) { pshot = shot; br_event(EV_CRASH_CUT, shot, -1, 0); }
        /* steer the wreck: boost button held during the slow motion, the stick shoves it (limited budget) */
        steer_held = p->ctl.boost > 0.5f && pclock < T.slow_time && steer_left > 0.0f;
        view.steer_x = view.steer_y = 0;
        if (steer_held) {
            float sx = p->ctl.steer, sy = p->ctl.throttle - p->ctl.brake;
            float mag = sqrtf(sx * sx + sy * sy);
            if (mag > 1.0f) { sx /= mag; sy /= mag; mag = 1.0f; }
            if (mag > 0.06f) {
                float dv = T.steer_accel * mag * br_dt();
                if (dv > steer_left) dv = steer_left;
                steer_left -= dv;
                PG_V3 Tt, Rr, in;
                frame_at(w->b.s, w->b.d, &Tt, &Rr, &in);
                PG_V3 dir = pg_v3_norm(pg_v3_add(pg_v3_scale(Rr, sx), pg_v3_scale(Tt, sy)));
                w->b.v = pg_v3_add(w->b.v, pg_v3_scale(dir, dv));
                w->b.v.y += dv * 0.10f;                      /* a nudge lifts it a little so it does not just grind */
                w->b.state &= ~RB_ASLEEP; w->b.rest_t = 0;
                view.steer_x = sx; view.steer_y = sy;
            }
        }
        /* time: slow for the first 2 s (a little slower still while steering), then back to real time */
        float want = steer_held ? T.steer_scale : T.slow_scale;
        float k = smooth01((pclock - T.slow_time) / T.slow_ramp);
        float ts = want + (1.0f - want) * k;
        if (fabsf(ts - ts_set) > 0.001f) {
            if (ts_set <= T.slow_scale + 0.001f && ts > 0.99f) br_event(EV_CRASH_SLOWMO, 0, -1, 1.0f);
            set_timescale(ts);
        }
        player_line(w);
        player_camera(w);
        if (pclock >= ptotal) player_respawn(w, p);
    } else if (pstate == BR_CS_RESPAWN) {
        ghost_t -= PG_DT; popup.age += PG_DT;
        if (popup.age > T.popup_time) popup.active = 0;
        if (ghost_t <= 0) { pstate = BR_CS_NONE; p->flags &= ~(uint32_t)BR_CF_GHOST; popup.active = popup.active && popup.age < T.popup_time; }
    }
}

/* ================================================================= rival cutaway */
int br_crash_autopilot(BR_Car *p, BR_Controls *out)
{
    if (!cut_active || (p->flags & BR_CF_WRECKED)) return 0;
    br_auto_controls(p, out);
    float err = cut_speed0 - p->speed;
    out->throttle = err > 0.0f ? clampf(err * 0.5f, 0.0f, 1.0f) : 0.0f;
    out->brake = err < -4.0f ? 0.35f : 0.0f;
    out->handbrake = 0.0f;
    out->boost = cut_boost0;
    return 1;
}

static void cutaway_begin(Wreck *w, BR_Car *victim)
{
    (void)w; (void)victim;
    BR_Car *p = br_player();
    cut_active = 1; cut_car = victim->index; cut_t = 0;
    cut_len = g_mode == BR_CRASHMODE_RAMPAGE ? T.cut_total_rampage : T.cut_total;
    cut_speed0 = p->speed; cut_boost0 = (p->flags & BR_CF_BOOSTING) ? 1.0f : 0.0f;
    set_timescale(T.cut_scale);
    br_audio_rivalcam(1);
    br_event(EV_CUTAWAY_START, victim->index, BR_PLAYER, cut_points);
    br_event(EV_CRASH_SLOWMO, 1, -1, T.cut_scale);
    br_event(EV_CRASH_CUT, BR_SHOT_CUTAWAY, -1, 0);
}

static void cutaway_update(void)
{
    BR_Car *p = br_player();
    if (!cut_active) { if (cut_cd > 0) cut_cd -= PG_DT; return; }
    if (pstate == BR_CS_CRASH || (p->flags & BR_CF_WRECKED)) { cut_active = 0; br_audio_rivalcam(0); br_event(EV_CUTAWAY_END, cut_car, BR_PLAYER, 0); return; }
    cut_t += PG_DT;
    Wreck *w = wreck_of(cut_car);
    float blend = 1.0f;
    if (cut_t < T.cut_whip) blend = cut_t / T.cut_whip;
    else if (cut_t > cut_len - T.cut_whip) blend = (cut_len - cut_t) / T.cut_whip;
    if (w) {
        PG_V3 Tt, Rr, in;
        frame_at(w->b.s, w->b.d, &Tt, &Rr, &in);
        float th = 0.55f + 0.55f * cut_t;                                        /* a slow swing from behind-side to front-side */
        PG_V3 off = pg_v3_add(pg_v3_scale(Tt, -cosf(th) * 7.5f), pg_v3_add(pg_v3_scale(in, sinf(th) * 7.5f), v3(0, 2.4f, 0)));
        PG_V3 eye = pg_v3_add(w->b.p, off);
        float es, ed; es = br_track_nearest(eye.x, eye.z, w->b.s, &ed);
        BR_TrackPoint tp; br_track_at(es, &tp);
        if (fabsf(ed) > tp.wall - 0.8f) { PG_V3 R2 = pg_v3_norm(horiz(tp.right)); float over = fabsf(ed) - (tp.wall - 0.8f), sg = ed >= 0 ? 1.0f : -1.0f; eye.x -= R2.x * over * sg; eye.z -= R2.z * over * sg; }
        float gy = br_track_height(es, clampf(ed, -7.0f, 7.0f));
        if (eye.y < gy + 1.2f) eye.y = gy + 1.2f;
        br_camera_override(eye, pg_v3_add(w->b.p, v3(0, 0.5f, 0)), 46.0f, 0.0f, blend);
        cut_eye_prev = eye;
    } else br_camera_override(cut_eye_prev, p->pos, 46.0f, 0.0f, blend);
    if (cut_t >= cut_len) {
        cut_active = 0; cut_cd = T.cut_cooldown;
        set_timescale(1.0f); ts_set = 0;
        br_audio_rivalcam(0);
        br_event(EV_CUTAWAY_END, cut_car, BR_PLAYER, 0);
        br_event(EV_CRASH_SLOWMO, 0, -1, 1.0f);
        br_event(EV_CRASH_CUT, BR_SHOT_BACK_TO_CHASE, -1, 0);
    }
}

/* ================================================================= module hooks */
/* ---- T3 / T2 plugged into the hooks.  The bar hooks stay filled for anyone who calls them, but this module does not: br_drive_wreck()
 * (T3) books the penalty, the reward and the cancel the moment the wreck is registered, so there is exactly one of each. */
static void hk_penalty(BR_Car *p) { br_boost_crash_penalty(p); }
static void hk_cancel(BR_Car *p) { br_boost_penalty_cancel(p); }
static void hk_reward(BR_Car *p, int victim) { (void)victim; br_boost_wreck_reward(p); }
static int  hk_pose(float near_s, float *s, float *d, float *frac)
{
    BR_Respawn r; (void)frac;
    br_track_respawn(geo_advance(geo_race_s(near_s), T.respawn_ahead), &r);               /* T2: the road centre of the player's half, never inside a jump or a crossing */
    {   /* never on a gore: if a fork's divergence is just ahead on the spine, come back a little earlier */
        BR_Branch b;
        if (br_track_strand(r.s) == 0 && br_track_fork_ahead(r.s, 60.0f, &b) && br_track_delta(r.s, b.s_from) < 50.0f && br_track_delta(r.s, b.s_to) > 0.0f) br_track_respawn(geo_advance(r.s, -90.0f), &r);
    }
    if (br_track_is_open() && br_track_strand(r.s) == 0 && r.s > br_track_finish_s() - 40.0f) br_track_respawn(br_track_finish_s() - 60.0f, &r);   /* not past the finish line */
    *s = r.s; *d = r.d;
    return 1;
}
static void hk_respawn_car(int car) { br_drive_respawn(&br_cars()[car], T.respawn_speed); }   /* T3: rolling respawn with its ghost + AI reset */
static void hk_retire_car(int car) { br_car_free(car); }

int br_crash_init(void)
{
    hooks.boost_penalty = hk_penalty; hooks.boost_cancel_penalty = hk_cancel; hooks.boost_reward = hk_reward;
    hooks.respawn_pose = hk_pose; hooks.respawn_car = hk_respawn_car; hooks.retire_car = hk_retire_car;
    memset(W, 0, sizeof W); memset(shove_t, 0, sizeof shove_t); memset(pair_cd, 0, sizeof pair_cd);
    for (int i = 0; i < NCARS; i++) { shove_by[i] = -1; shove_t[i] = 99.0f; }
    memset(&stats, 0, sizeof stats); memset(&popup, 0, sizeof popup); memset(&line, 0, sizeof line);
    pstate = BR_CS_NONE; cut_active = 0; ts_set = 0; ghost_t = 0; cut_cd = 0; wreck_count_event = 0; crash_log = getenv("BR_CRASH_LOG") != NULL;
    crash_dev_init();
    return 0;
}

static int rumble_pad(void) { return br_game()->pad >= 0 ? br_game()->pad : 0; }

static void generic_player_feedback(void)
{
    BR_Car *p = br_player();
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->a != BR_PLAYER) continue;
        switch (e->kind) {
        case EV_HIT_WALL: {
            if (p->flags & BR_CF_WRECKED) break;
            float v = e->value, sev = fminf(1.0f, v / 14.0f);
            BR_TrackPoint tp; br_track_at(p->s, &tp);
            float side = p->d >= 0 ? 1.0f : -1.0f;
            PG_V3 hr = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
            PG_V3 at = pg_v3_add(p->pos, pg_v3_add(pg_v3_scale(hr, side * (p->half_wid + 0.1f)), pg_v3(0, 0.5f, 0)));
            PG_V3 tg = pg_v3_norm(pg_v3(sinf(p->heading), 0.15f, -cosf(p->heading)));
            br_fx_sparks(at, tg, 10 + (int)(24 * sev), 8.0f + 0.4f * fabsf(p->speed));
            br_fx_burst(at, 0.7f + sev);
            br_camera_shake(0.25f + 0.75f * sev);
            pg_pad_rumble(rumble_pad(), 0.4f + 0.6f * sev, 0.5f * sev, 120 + (int)(260 * sev));
            break; }
        case EV_SCRAPE:
            if (p->flags & BR_CF_WRECKED) break;
            if (((int)(p->lap_time * 60.0f) & 3) == 0) {
                BR_TrackPoint tp; br_track_at(p->s, &tp);
                float side = p->d >= 0 ? 1.0f : -1.0f;
                PG_V3 hr = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
                PG_V3 at = pg_v3_add(p->pos, pg_v3_add(pg_v3_scale(hr, side * (p->half_wid + 0.1f)), pg_v3(0, 0.4f, 0)));
                PG_V3 back = pg_v3(-sinf(p->heading) * 0.6f, 0.25f, cosf(p->heading) * 0.6f);
                br_fx_sparks(at, back, 2, 5.0f + 0.25f * e->value);
            }
            br_camera_shake(0.10f);
            break;
        case EV_BOOST_START:
            pg_pad_rumble(rumble_pad(), 0.0f, 0.7f, 220);          /* a rumble only: the camera does not shake on boost */
            break;
        case EV_LAND:
            if (e->value > 5.0f && !(p->flags & BR_CF_WRECKED)) {
                float sev = fminf(1.0f, e->value / 12.0f);
                br_camera_shake(0.2f + 0.5f * sev);
                pg_pad_rumble(rumble_pad(), 0.3f + 0.5f * sev, 0.2f, 160);
            }
            break;
        case EV_HIT_CAR:
            br_camera_shake(0.35f);
            break;
        default: break;
        }
    }
}

void br_crash_update(void)
{
    view.now += PG_DT;
    if (br_game()->mode != BR_MODE_DRIVE) return;
    BR_Car *cs = br_cars();
    float dt = PG_DT;
    for (int i = 0; i < NCARS; i++) {
        if (shove_t[i] < 90.0f) shove_t[i] += dt;
        for (int j = 0; j < NCARS; j++) if (pair_cd[i][j] > 0) pair_cd[i][j] -= dt;
    }
    crash_dev_update();

    generic_player_feedback();
    /* react to what the contact code raised earlier in this tick (the queue also grows while we run: only look at what is there now) */
    int n = br_event_count();
    for (int i = 0; i < n; i++) {
        BR_Event e = br_events()[i];
        BR_Car *a = e.a >= 0 && e.a < NCARS ? &cs[e.a] : NULL;
        if (!a || a->role == BR_ROLE_NONE) continue;
        switch (e.kind) {
        case EV_LAND: consider_landing(a, e.value); break;
        case EV_WRECK:                                                    /* T3 decided and booked it: show it (ours are not in this part of the queue) */
            consume_wreck_event(e.a, (int)e.value, e.b);
            break;
        default: break;
        }
    }
    update_wrecks();
    player_update();
    cutaway_update();

    /* time scale back to normal when nothing of ours is running (T7 may use the scale for pause) */
    if (pstate != BR_CS_CRASH && !cut_active && ts_set != 0) { br_set_timescale(1.0f); ts_set = 0; }

    /* the view data for the overlay */
    view.state = pstate; view.cutaway = cut_active; view.clock = pclock; view.total = ptotal; view.shot = pshot;
    view.bar = (pstate == BR_CS_CRASH || cut_active) ? 1.0f : 0.0f;
    view.bar_translucent = cut_active && pstate != BR_CS_CRASH;
    view.line = line;
    view.steer_on = pstate == BR_CS_CRASH && pclock < T.slow_time + 0.8f;
    view.steer_held = steer_held; view.steer_left = steer_left / T.steer_budget;
    view.popup = popup;
    if (pstate == BR_CS_CRASH) {
        snprintf(view.banner, sizeof view.banner, "CRASHED"); view.banner_pts = 0; view.banner_age = pclock; view.banner_life = ptotal;
    } else if (cut_active) {
        snprintf(view.banner, sizeof view.banner, "%s", cut_title); view.banner_pts = cut_points; view.banner_age = cut_t; view.banner_life = cut_len;
    } else view.banner[0] = 0;
}

void br_crash_begin(int car, int cause, int credit)
{
    if (car < 0 || car >= NCARS) return;
    BR_Car *c = &br_cars()[car];
    if (c->role == BR_ROLE_NONE) return;
    Hit h = { .kind = HIT_NONE, .other = -1 };
    crash_start(c, cause, credit, &h);
}

void br_crash_render(SDL_Renderer *r, int phase)
{
    if (phase == BR_PH_SHADOW) {
        /* a proper blob shadow on the ground under each wreck (the hull's own is drawn at hull height by cars.c) */
        for (int i = 0; i < MAXW; i++) {
            if (!W[i].active) continue;
            const RBody *b = &W[i].b;
            float h = b->p.y - b->ground_y;
            float a = clampf(0.55f - 0.04f * h, 0.15f, 0.55f);
            pg3d_blob_shadow(b->p.x, b->ground_y + 0.04f, b->p.z, 2.2f + 0.05f * h, a);
        }
    } else if (phase == BR_PH_FX) {
        /* the respawned car's grace: a steady soft cyan glow around it (never flickers) */
        BR_Car *p = br_player();
        if (pstate == BR_CS_RESPAWN && ghost_t > 0) {
            float a = br_crash_ghost_alpha(BR_PLAYER);
            float k = 1.0f - (a - 0.5f) * 2.0f;                      /* 1 steady, fades to 0 over the last half second */
            PG_V3 c = pg_v3_add(p->pos, v3(0, 0.7f, 0));
            pg3d_sprite(br_tex()->flame, c, 6.0f, 3.2f, 0, pg_rgba(90, 200, 255, (uint8_t)(70.0f * k)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
    } else if (phase == BR_PH_OVERLAY) {
        crash_ui_overlay(r);
    }
}

void br_crash_shutdown(void)
{
    crash_dev_shutdown();
    if (ts_set != 0) br_set_timescale(1.0f);
    ts_set = 0;
}

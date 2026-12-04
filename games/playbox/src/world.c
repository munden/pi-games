/* world.c - the machine room of Playbox 2.0: six zones (3 across x 2 levels) of fixed machinery that runs by itself.
 *
 *   upper level (y 500..890):  A dispensers + funnel + plinko + xylophone stairs | B paddle wheel, seesaw, gates | C pinball bumpers + hop pad
 *   lower level (y 0..380):    A lift pit, pump, bells                          | B cannon, chimes, hop pad     | C fan vents, rocket, chute
 *
 * Balls circulate: dispensers -> belts (upper bus, right) -> chute -> belts (lower bus, left) -> lift -> stairs -> belts ...
 * Everything that matters for physics is a static or kinematic pg_phys body registered as K_FIXED (the Bin never removes it);
 * the machine logic (belts, vents, lift, pads, seesaw, gates, dispensers, triggers) is plain per-tick code on the body list. */
#include "pb.h"

#include <stdlib.h>

enum { M_BELT, M_PAD, M_VENT, M_LIFT, M_WHEEL, M_SEESAW, M_GATE, M_DISP, M_BUMPER, M_CHIME, M_BELL, M_SPIN, M_MAGNET, M_POPPER,
       M_HATCH, M_CANNON, M_ROCKET, M_BUTTON, M_DRUM, M_PUMP };

typedef struct {
    int   type, alive, gadget;
    float x, y;                    /* anchor (belt/pad/vent: centre of the top surface) */
    float w, h;                    /* half length / reach */
    float a, b, c, d;              /* type specific parameters */
    float t, glow, kick, anim;     /* state */
    float hr;                      /* trigger hit radius */
    int   note, cd, birth;
    PG_Body *bd[9];
    int   nbd;
} Mach;

#define MMAX 220
static Mach mach[MMAX];
static int  nmach;
static int  n_fixed_mach;          /* machines built at init; the rest are the child's gadgets */

typedef struct { float x, y, hx, hy, ang; uint32_t tint; } Beam;
#define BMAX 120
static Beam beams[BMAX];
static int  nbeams;
typedef struct { float x, y; } Peg;
#define PMAX 40
static Peg pegs[PMAX];
static int npegs;

static PG_Tex t_wall, t_floor, t_beam, t_belt, t_steel, t_bump, t_pad, t_cog, t_tank, t_lift, t_chime, t_fan, t_arrow;
static PG_Mesh *m_quad, *m_box, *m_bbox, *m_cyl, *m_cyl16, *m_cone, *m_sph, *m_tile, *m_dome;

static float belt_k = 1.0f, boost_k = 1.0f, rev_t;     /* conveyor direction (+1 forward, -1 reversed) and fan boost */
static int   lift_passes;
static int   sfx_chime_last = -100, sfx_pad_last = -100;
static uint32_t lift_ser[MAXB];
static int      lift_t[MAXB];
static PG_Body *dyn[MAXB];
static int      ndyn;

static const uint32_t zone_acc[2][3] = { { 0x9CF050, 0x4C8CFF, 0xFF6838 }, { 0xFF9A30, 0x30D8F0, 0xE048E0 } };   /* [level 0 lower / 1 upper][zone] */
static const uint32_t zone_tint[2][3] = { { 0xE6FFB0, 0xB0C0FF, 0xFFC4A8 }, { 0xFFD8B8, 0xB0EEFF, 0xFFB4EE } };

static PG_Color col_of(uint32_t rgb) { return pg_hex(rgb); }
static PG_Color shade(uint32_t rgb, float k) { PG_Color c = pg_hex(rgb); return pg_rgb((uint8_t)clampf((float)c.r * k, 0, 255), (uint8_t)clampf((float)c.g * k, 0, 255), (uint8_t)clampf((float)c.b * k, 0, 255)); }
static float ext_of(const PG_Body *b) { return b->kind == PG_BODY_CIRCLE ? b->radius : fabsf(b->c) * b->hy + fabsf(b->s) * b->hx; }
static int vis(float x0, float x1, float y0, float y1, float margin)
{
    return x1 >= view_x - 480 - margin && x0 <= view_x + 480 + margin && y1 >= view_y - 270 - margin && y0 <= view_y + 270 + margin;
}
static int vis_deco(float x, float y, float r, float z)         /* back-layer things move less on screen: widen the window */
{
    float s = view_d / (view_d - z), m = r + 40.0f;
    return fabsf(x - view_x) * s <= 480 + m && fabsf(y - view_y) * s <= 270 + m;
}

/* ================================================================ building */
static int madd(int type, float x, float y)
{
    if (nmach >= MMAX) pg_fatal("too many machines");
    Mach *m = &mach[nmach];
    memset(m, 0, sizeof *m);
    m->type = type; m->alive = 1; m->x = x; m->y = y; m->birth = (int)pg_ticks();
    return nmach++;
}

static PG_Body *fixed(PG_Body *b, int mi, int kinematic)
{
    if (!b) pg_fatal("body cap while building the room");
    reg_body(b, K_FIXED, O_USER, 0, (uint8_t)kinematic);
    meta[bidx(b)].aux = mi >= 0 ? mi + 1 : 0;
    return b;
}

static PG_Body *sbox(float x, float y, float hx, float hy, float ang, float fr, float rest, int mi, int stamp)
{
    PG_Body *b = fixed(pg_world_add_box(W, x, y, hx, hy, ang, 0), mi, 0);
    b->friction = fr; b->restitution = rest;
    if (stamp) sand_stamp_box(x, y, hx, hy, ang, 2);
    return b;
}

static PG_Body *scirc(float x, float y, float r, float rest, int mi)
{
    PG_Body *b = fixed(pg_world_add_circle(W, x, y, r, 0), mi, 0);
    b->friction = 0.3f; b->restitution = rest;
    sand_stamp_circle(x, y, r, 2);
    return b;
}

static void beam(float ax, float ay, float bx, float by, float hy, uint32_t tint)
{
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy), ang = atan2f(dy, dx);
    if (nbeams >= BMAX) pg_fatal("too many beams");
    beams[nbeams++] = (Beam){ (ax + bx) * 0.5f, (ay + by) * 0.5f, len * 0.5f, hy, ang, tint };
    sbox((ax + bx) * 0.5f, (ay + by) * 0.5f, len * 0.5f, hy, ang, 0.35f, 0.25f, -1, 1);
}

static void peg(float x, float y)
{
    if (npegs >= PMAX) pg_fatal("too many pegs");
    pegs[npegs++] = (Peg){ x, y };
    scirc(x, y, 9, 0.45f, -1);
}

/* a conveyor segment: the visible deck/floor block under it is part of the same body (thickness 2*hb) */
static int belt(float x0, float x1, float top, float dir, float hb, float speed)
{
    int mi = madd(M_BELT, (x0 + x1) * 0.5f, top);
    Mach *m = &mach[mi];
    m->w = (x1 - x0) * 0.5f; m->h = hb; m->a = dir; m->b = speed;
    m->bd[m->nbd++] = sbox(m->x, top - hb, m->w, hb, 0, 0.6f, 0.15f, mi, 1);
    return mi;
}

static void belt_run(float x0, float x1, float top, float dir, float hb, float speed)
{
    int n = (int)ceilf((x1 - x0) / 330.0f);
    if (n < 1) n = 1;
    for (int i = 0; i < n; i++) belt(x0 + (x1 - x0) * (float)i / (float)n, x0 + (x1 - x0) * (float)(i + 1) / (float)n, top, dir, hb, speed);
}

static int pad(float x, float top, float w, float hb, float kick)
{
    int mi = madd(M_PAD, x, top);
    Mach *m = &mach[mi];
    m->w = w; m->h = hb; m->a = kick;
    m->bd[m->nbd++] = sbox(x, top - hb, w, hb, 0, 0.5f, 0.2f, mi, 1);
    return mi;
}

static int vent(float x, float top, float w, float hb, float reach, float power)
{
    int mi = madd(M_VENT, x, top);
    Mach *m = &mach[mi];
    m->w = w; m->h = reach; m->a = power; m->b = hb;
    m->bd[m->nbd++] = sbox(x, top - hb, w, hb, 0, 0.6f, 0.15f, mi, 1);
    return mi;
}

static int bumper(float x, float y, float r, int note)
{
    int mi = madd(M_BUMPER, x, y);
    mach[mi].w = r; mach[mi].note = note;
    mach[mi].bd[mach[mi].nbd++] = scirc(x, y, r, 0.9f, mi);
    return mi;
}

static void chime(float x, float y, float hx, int note)
{
    int mi = madd(M_CHIME, x, y);
    Mach *m = &mach[mi];
    m->w = hx; m->h = 9; m->note = note;
    m->bd[m->nbd++] = sbox(x, y, hx, 9, 0, 0.3f, 0.45f, mi, 1);
}

static void chime_tilted(float x, float y, float hx, float ang, int note)
{
    int mi = madd(M_CHIME, x, y);
    Mach *m = &mach[mi];
    m->w = hx; m->h = 8; m->note = note; m->a = ang;
    m->bd[m->nbd++] = sbox(x, y, hx, 8, ang, 0.3f, 0.3f, mi, 1);
}

static void bell(float x, float y, int note)
{
    int mi = madd(M_BELL, x, y);
    Mach *m = &mach[mi];
    m->w = 26; m->note = note;
    m->bd[m->nbd++] = scirc(x, y - 6, 26, 0.5f, mi);
}

static void disp(float x, float y, float period, float phase)
{
    int mi = madd(M_DISP, x, y);
    mach[mi].a = period; mach[mi].t = phase;
}

static int trig(int type, float x, float y, float hr)
{
    int mi = madd(type, x, y);
    mach[mi].hr = hr;
    return mi;
}

void world_build(void)
{
    nmach = nbeams = npegs = 0;
    PG_Body *b;
    /* ---- the box: floor, ceiling, walls */
    b = fixed(pg_world_add_box(W, WORLD_W * 0.5f, -50, WORLD_W * 0.5f + 80, 50, 0, 0), -1, 0); b->friction = 0.7f; b->restitution = 0.2f;
    sand_stamp_box(WORLD_W * 0.5f, -50, WORLD_W * 0.5f, 50, 0, 2);
    b = fixed(pg_world_add_box(W, WORLD_W * 0.5f, WORLD_H + 50, WORLD_W * 0.5f + 80, 50, 0, 0), -1, 0); b->restitution = 0.2f;
    b = fixed(pg_world_add_box(W, -60, WORLD_H * 0.5f, 60, WORLD_H, 0, 0), -1, 0); b->restitution = 0.3f;
    b = fixed(pg_world_add_box(W, WORLD_W + 60, WORLD_H * 0.5f, 60, WORLD_H, 0, 0), -1, 0); b->restitution = 0.3f;
    sand_stamp_box(WORLD_W * 0.5f, WORLD_H + 50, WORLD_W * 0.5f, 50, 0, 2);

    /* ---- UPPER BUS: belts moving right on the deck (deck = 120 thick slab under the belt), a hole at the right for the chute */
    belt_run(132, 2330, DECK_TOP, +1, 60, 140);
    pad(2390, DECK_TOP, 60, 60, 760);
    belt_run(2450, 2740, DECK_TOP, +1, 60, 140);
    sbox(2870, DECK_TOP - 60, 10, 60, 0, 0.5f, 0.2f, -1, 1);

    /* ---- LOWER BUS: floor belts moving left towards the lift pit */
    belt_run(135, 300, 0, -1, 50, 140);
    vent(345, 0, 46, 50, 230, 1500);
    belt_run(391, 640, 0, -1, 50, 140);
    pad(690, 0, 50, 50, 760);
    belt_run(740, 1470, 0, -1, 50, 140);
    pad(1520, 0, 50, 50, 760);
    belt_run(1570, 1750, 0, -1, 50, 140);
    vent(1795, 0, 46, 50, 230, 1500);
    belt_run(1841, 2100, 0, -1, 50, 140);
    vent(2145, 0, 46, 50, 240, 1560);
    belt_run(2191, 2290, 0, -1, 50, 140);
    vent(2335, 0, 46, 50, 240, 1560);
    belt_run(2381, 2870, 0, -1, 50, 140);

    /* ---- the lift: a tube on the left wall; the field carries anything up and over the tube wall onto the stairs */
    {
        int mi = madd(M_LIFT, 60, 0);
        Mach *m = &mach[mi];
        m->w = 60; m->h = 800; m->a = 120; m->b = 800;           /* centre, wall top, tube inner width, wall top */
        sbox(126, 450, 6, 355, 0, 0.1f, 0.1f, mi, 1);            /* tube wall y 95..805 */
        beams[nbeams++] = (Beam){ 126, 450, 6, 355, 0, 0x7088A8 };
    }

    /* ---- A-upper: xylophone stairs (balls leaving the lift), dispensers, funnel, plinko, hatch */
    for (int k = 0; k < 6; k++) chime_tilted(190.0f + 58.0f * (float)k, 782.0f - 30.0f * (float)k, 34, -0.2f, k % 5);
    beam(520, 745, 700, 690, 8, 0xC8B8A0);
    beam(940, 745, 780, 690, 8, 0xC8B8A0);
    for (int r = 0; r < 3; r++) {
        float y = 640.0f - 44.0f * (float)r;
        int cols = (r & 1) ? 4 : 5;
        for (int c = 0; c < cols; c++) peg(740.0f + (float)(c - (cols - 1) / 2.0f) * 84.0f, y);
    }
    disp(560, 868, 11.0f, 1.5f);
    disp(920, 868, 12.0f, 5.5f);
    int hatch = trig(M_HATCH, 740, 828, 72); (void)hatch;

    /* ---- B-upper: paddle wheel, seesaw, gates */
    {
        int mi = madd(M_WHEEL, 1120, 665);
        Mach *m = &mach[mi];
        m->w = 100; m->a = -0.55f;                                 /* blade length, angular speed */
        for (int k = 0; k < 4; k++) {
            PG_Body *bl = fixed(pg_world_add_box(W, 1120, 665, 50, 8, 0, 0), mi, 1);
            bl->friction = 0.5f; bl->restitution = 0.15f; m->bd[m->nbd++] = bl;
        }
        m->bd[m->nbd++] = fixed(pg_world_add_circle(W, 1120, 665, 22, 0), mi, 1);
        disp(1120, 868, 12.5f, 7.0f);
    }
    {
        int mi = madd(M_SEESAW, 1400, 650);
        Mach *m = &mach[mi];
        m->w = 125;
        m->bd[m->nbd++] = fixed(pg_world_add_box(W, 1400, 650, 125, 9, 0, 0), mi, 1);
        m->bd[0]->friction = 0.7f; m->bd[0]->restitution = 0.15f;
        disp(1400, 868, 13.0f, 9.0f);
    }
    for (int k = 0; k < 2; k++) {
        int mi = madd(M_GATE, 1640.0f + 120.0f * (float)k, 640);
        Mach *m = &mach[mi];
        m->w = 138; m->a = 0.95f; m->b = 3.6f; m->c = (float)k * PG_PI;
        m->bd[m->nbd++] = fixed(pg_world_add_box(W, m->x, m->y - 69, 7, 69, 0, 0), mi, 1);
        m->bd[0]->friction = 0.4f; m->bd[0]->restitution = 0.2f;
    }
    trig(M_BUTTON, 1270, 790, 66);

    /* ---- C-upper: pinball bumpers, a dispenser, the drum */
    {
        static const float bx[6] = { 2040, 2170, 2300, 2430, 2560, 2690 }, by[6] = { 640, 725, 645, 735, 650, 725 };
        for (int k = 0; k < 6; k++) bumper(bx[k], by[k], 30, (k * 2) % 5 + 1);
        disp(2230, 868, 11.5f, 3.0f);
        trig(M_DRUM, 2770, 745, 64);
    }

    /* ---- A-lower: pump, bells */
    trig(M_PUMP, 480, 150, 64);
    bell(610, 322, 0); bell(690, 304, 2); bell(770, 322, 4);

    /* ---- B-lower: cannon, hanging chimes above the hop pad */
    trig(M_CANNON, 1170, 160, 66);
    for (int k = 0; k < 5; k++) chime(1430.0f + 62.0f * (float)k, 318.0f - 14.0f * (float)(k & 1), 30, (k * 2) % 5);

    /* ---- C-lower: rocket, baffles under the chute */
    trig(M_ROCKET, 2440, 70, 66);
    beam(2860, 300, 2630, 245, 8, 0xC8B8A0);
    beam(2570, 175, 2830, 120, 8, 0xC8B8A0);

    n_fixed_mach = nmach;
}

/* ================================================================ state, seeding */
static void machines_reset_state(void)
{
    belt_k = 1; boost_k = 1; rev_t = 0; lift_passes = 0;
    for (int i = 0; i < n_fixed_mach; i++) {
        Mach *m = &mach[i];
        m->glow = m->kick = m->anim = 0; m->cd = 0;
        if (m->type == M_HATCH || m->type == M_DRUM || m->type == M_PUMP || m->type == M_BUTTON) m->t = 0;
        if (m->type == M_ROCKET) { m->d = 0; m->b = 0; m->c = 0; m->t = 0; }
        if (m->type == M_SEESAW) { m->t = 0; m->kick = 0; }
        if (m->type == M_WHEEL) m->t = 0;
    }
}

static void seed_ball_at(float x, float y, float vx, float vy)
{
    int type = pg_randf() < 0.45f ? BT_STEEL : BT_RUBBER;
    float r = type == BT_STEEL ? 16.0f : 19.0f;
    spawn_ball(x, y + r, vx, vy, type, O_MACHINE);
}

void world_reset(void)
{
    machines_reset_state();
    for (int i = 0; i < n_fixed_mach; i++)
        if (mach[i].type == M_DISP) mach[i].t = 0.4f + 0.55f * mach[i].t;     /* first drops within a second or two */
    for (int k = 0; k < 13; k++) {                                             /* upper bus */
        float x = 300.0f + 150.0f * (float)k;
        if (x > 2300 && x < 2480) continue;
        seed_ball_at(x, DECK_TOP + 2, 140, 0);
    }
    for (int k = 0; k < 13; k++) {                                             /* lower bus */
        float x = 400.0f + 160.0f * (float)k;
        if ((x > 1440 && x < 1600) || (x > 1740 && x < 1850) || (x > 2090 && x < 2150) || (x > 2290 && x < 2400)) continue;
        seed_ball_at(x, 2, -140, 0);
    }
    for (int k = 0; k < 4; k++) { float y = 150.0f + 150.0f * (float)k; seed_ball_at(60, y, 0, 300); }   /* in the lift */
    seed_ball_at(260, 740, 0, 0);
    seed_ball_at(420, 640, 0, 0);
}

/* ================================================================ per-tick machinery */
static void kick_sound(int *last, int step, float vol)
{
    if (!sfx_ok(last, 5)) return;
    pg_sfx_chime(step, vol);
}

static void apply_accel(PG_Body *b, float ax, float ay) { float m = 1.0f / b->inv_mass; pg_body_apply_force(b, ax * m, ay * m); }

static void set_kin(PG_Body *b, float x, float y, float ang, float vx, float vy, float w)
{
    b->x = x; b->y = y; b->angle = ang; b->c = cosf(ang); b->s = sinf(ang);
    b->vx = vx; b->vy = vy; b->w = w;
}

static void spawn_stream_ball(float x, float y, float vx, float vy)
{
    int type = pg_randf() < 0.45f ? BT_STEEL : BT_RUBBER;
    float r = type == BT_STEEL ? pg_rand_range(14, 18) : pg_rand_range(17, 22);
    PG_Body *b = spawn_ball(x, y, vx, vy, type, O_MACHINE);
    (void)r; (void)b;
}

static void machine_cap(void)
{
    int cap = frame_slow() ? 24 : 46;
    while (count_of(K_BALL, O_MACHINE) >= cap) evict_oldest(K_BALL, O_MACHINE);
}

void world_pre_step(void)
{
    const float dt = PG_DT, tm = pg_time();
    ndyn = 0;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (b->alive && b->inv_mass > 0) dyn[ndyn++] = b;
    }
    if (rev_t > 0) rev_t -= dt;
    belt_k += ((rev_t > 0 ? -1.0f : 1.0f) - belt_k) * 0.03f;
    boost_k += ((rev_t > 0 ? 1.65f : 1.0f) - boost_k) * 0.03f;

    for (int mi = 0; mi < nmach; mi++) {
        Mach *m = &mach[mi];
        if (!m->alive) continue;
        m->glow *= 0.93f; m->kick *= 0.9f;
        switch (m->type) {
        case M_BELT:
            m->t += m->a * belt_k * m->b * dt;
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                if (meta[bidx(b)].held || kind_of(b) == K_BALLOON || fabsf(b->x - m->x) > m->w) continue;
                float bot = b->y - ext_of(b);
                if (bot > m->y + 5 || bot < m->y - 8) continue;
                b->vx += (m->a * belt_k * m->b - b->vx) * 0.10f;
            }
            break;
        case M_PAD:
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                if (meta[bidx(b)].held || fabsf(b->x - m->x) > m->w) continue;
                float bot = b->y - ext_of(b);
                if (bot > m->y + 5 || bot < m->y - 12 || b->vy > 120) continue;
                if (kind_of(b) == K_BALLOON) continue;
                b->vy = m->a * (kind_of(b) == K_BLOCK ? 0.8f : 1.0f); b->vx *= 0.9f;
                m->glow = 1; m->kick = 1;
                if (near_view(m->x, m->y, 80) && sfx_ok(&sfx_pad_last, 6)) pg_sfx_boing(0.32f, 1.1f);
            }
            break;
        case M_VENT:
            m->anim += 0.35f * (m->gadget ? 1.0f : boost_k);
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                if (meta[bidx(b)].held || fabsf(b->x - m->x) > m->w + 4) continue;
                float hh = b->y - m->y, H = m->h * (m->gadget ? 1.0f : 0.6f + 0.4f * boost_k);
                if (hh < -8 || hh > H || b->vy > 560) continue;
                float f = 1.0f - 0.40f * hh / H, p = m->a * (m->gadget ? 1.0f : boost_k);
                apply_accel(b, 650.0f * sinf(tm * 2.3f + (float)bidx(b) * 1.7f) * (0.3f + hh / H), p * f);
            }
            break;
        case M_LIFT: {
            const float x1 = m->a, wt = m->b;
            m->anim += dt;
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                int bi = bidx(b);
                if (meta[bi].held) continue;
                int in_tube = b->x > -6 && b->x < x1 + 4 && b->y > -30 && b->y < WORLD_H + 20;
                int in_mouth = b->x >= x1 && b->x < x1 + 46 && b->y < 92 && b->y > -10;
                if (!in_tube && !in_mouth) continue;
                if (in_mouth && !in_tube) { b->vx += (-170 - b->vx) * 0.12f; continue; }
                if (lift_ser[bi] != meta[bi].serial) { lift_ser[bi] = meta[bi].serial; lift_t[bi] = 0; }
                lift_t[bi]++;
                float ext = ext_of(b), clear = ext < 30 ? ext : 30;
                if (b->y - clear < wt + 4) {
                    b->vy += (300 - b->vy) * 0.18f;
                    b->vx += (((m->x - b->x) * 5.0f) - b->vx) * 0.12f;
                    if (b->y > 495 && b->y < 505 && b->vy > 100 && kind_of(b) == K_BALL && meta[bi].origin == O_MACHINE) lift_passes++;
                } else {
                    b->vx += (260 - b->vx) * 0.15f;
                    b->vy += ((b->y + ext > WORLD_H - 4 ? -40.0f : 20.0f) - b->vy) * 0.2f;
                }
                b->w *= 0.92f;
                if (lift_t[bi] > 900) {                                         /* lodged for 15 s: let it go (never jam the loop) */
                    fx_burst(b->x, b->y, 6, pg_rgb(150, 220, 255), 160);
                    pg_world_remove(W, b);
                }
            }
            break;
        }
        case M_WHEEL: {
            m->t += m->a * dt;
            for (int k = 0; k < 4; k++) {
                float phi = m->t + (float)k * PG_PI * 0.5f, r = m->w * 0.5f;
                set_kin(m->bd[k], m->x + cosf(phi) * r, m->y + sinf(phi) * r, phi, -m->a * r * sinf(phi), m->a * r * cosf(phi), m->a);
            }
            break;
        }
        case M_SEESAW: {
            PG_Body *pl = m->bd[0];
            float moment = 0, c = cosf(m->t), s = sinf(m->t);
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                if (meta[bidx(b)].held || kind_of(b) == K_BALLOON) continue;
                float dx = b->x - m->x, dy = b->y - m->y;
                float lx = c * dx + s * dy, ly = -s * dx + c * dy;
                if (fabsf(lx) > m->w + 6 || ly < 0 || ly - ext_of(b) > 14) continue;
                moment += (1.0f / b->inv_mass) * lx;
            }
            float target = 0.36f * tanhf(moment / 60000.0f) + 0.05f * sinf(tm * 1.1f);
            m->kick += ((target - m->t) * 14.0f - m->kick * 3.2f) * dt;         /* spring-damper on the angle (kick = angular velocity) */
            m->t += m->kick * dt;
            m->t = clampf(m->t, -0.40f, 0.40f);
            set_kin(pl, m->x, m->y, m->t, 0, 0, m->kick);
            break;
        }
        case M_GATE: {
            float al = m->a * sinf(tm * PG_TAU / m->b + m->c), om = m->a * PG_TAU / m->b * cosf(tm * PG_TAU / m->b + m->c);
            float hl = m->w * 0.5f;
            set_kin(m->bd[0], m->x + sinf(al) * hl, m->y - cosf(al) * hl, al, om * hl * cosf(al), om * hl * sinf(al), om);
            m->t = al;
            break;
        }
        case M_DISP:
            m->t -= dt;
            if (m->t < 0.55f) m->glow = fmaxf(m->glow, 1.0f - m->t / 0.55f);
            if (m->t <= 0) {
                m->t = m->a;
                if (!frame_slow()) { machine_cap(); spawn_stream_ball(m->x + pg_rand_range(-4, 4), m->y - 12, pg_rand_range(-20, 20), -60); }
                m->kick = 1;
            }
            break;
        case M_SPIN: {
            m->t += m->a * dt;
            set_kin(m->bd[0], m->x, m->y, m->t, 0, 0, m->a);
            break;
        }
        case M_MAGNET: {
            float ph = fmodf(tm + m->c, 6.0f);
            int on = ph < 4.3f;
            m->d += ((on ? 1.0f : 0.0f) - m->d) * 0.1f;
            if (!on) break;
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                int bi = bidx(b);
                if (meta[bi].held || kind_of(b) != K_BALL || meta[bi].type != BT_STEEL) continue;
                float dx = m->x - b->x, dy = m->y - b->y, d = sqrtf(dx * dx + dy * dy);
                if (d > 250 || d < 1) continue;
                float f = (1.0f - d / 250.0f);
                apply_accel(b, dx / d * 2300 * f * f + 0, dy / d * 2300 * f * f + 900 * f);   /* the +900 f cancels gravity near it */
                if (d < 44) { b->vx *= 0.85f; b->vy *= 0.85f; m->glow = 0.6f; }
            }
            break;
        }
        case M_POPPER: {
            if (m->cd > 0) m->cd--;
            m->anim *= 0.9f;
            if (m->cd > 0) break;
            for (int k = 0; k < ndyn; k++) {
                PG_Body *b = dyn[k];
                if (meta[bidx(b)].held) continue;
                float dx = b->x - m->x, dy = b->y - m->y;
                if (dx * dx + dy * dy > (m->w + ext_of(b) + 5) * (m->w + ext_of(b) + 5)) continue;
                for (int j = 0; j < ndyn; j++) {                                  /* a friendly puff shoves nearby things away */
                    PG_Body *o = dyn[j];
                    float ox = o->x - m->x, oy = o->y - m->y, d = sqrtf(ox * ox + oy * oy);
                    if (d > 200 || d < 1 || meta[bidx(o)].held) continue;
                    float f = 1.0f - d / 200.0f;
                    o->vx += ox / d * (520 * f + 120); o->vy += oy / d * (520 * f + 120) + 80 * f;
                }
                m->cd = 50; m->anim = 1; m->glow = 1;
                fx_burst(m->x, m->y + 10, 7, pg_rgb(255, 240, 200), 220);
                if (near_view(m->x, m->y, 60)) pg_sfx_boing(0.35f, 1.4f);
                break;
            }
            break;
        }
        case M_HATCH:
            if (m->t > 0) {
                m->t -= dt;
                if (((int)pg_ticks() % 7) == 0 && !frame_slow()) { machine_cap(); spawn_stream_ball(m->x + pg_rand_range(-34, 34), m->y - 52, pg_rand_range(-30, 30), -80); }
                m->anim += (1.0f - m->anim) * 0.2f;
            } else m->anim *= 0.9f;
            break;
        case M_CANNON:
            if (m->cd > 0) m->cd--;
            m->a = 0.50f + 0.07f * sinf(tm * 0.8f);
            break;
        case M_ROCKET:
            if (m->d == 1) {                                                      /* burn and climb */
                m->t += dt;
                m->c += (m->t < 0.5f ? 330.0f : 460.0f) * dt;                     /* speed grows */
                if (m->c > 600) m->c = 600;
                m->b += m->c * dt;
                if (((int)pg_ticks() & 1) == 0) fx_burst(m->x, m->y + m->b - 50, 1, pg_rgb(255, 190, 90), 120);
                if (m->b > 290 || m->t > 1.5f) { m->d = 2; m->c = 0; pg_sfx_chime(4, 0.30f); fx_burst(m->x, m->y + m->b + 20, 10, pg_rgb(255, 230, 160), 180); }
            } else if (m->d == 2) {                                               /* parachute home */
                m->c = fminf(m->c + 90.0f * dt, 85.0f);
                m->b -= m->c * dt;
                if (m->b <= 0) { m->b = 0; m->d = 0; m->kick = 1; pg_sfx_chime(2, 0.30f); fx_burst(m->x, m->y + 30, 12, pg_hsv(pg_rand_range(0, 360), 0.5f, 1), 200); }
            }
            break;
        case M_BUTTON:
            m->t = fmaxf(0.0f, m->t - dt * 2.0f);
            break;
        case M_DRUM:
            if (m->t > 0) {
                m->t -= dt;
                if (((int)pg_ticks() % 8) == 0 && m->t > 0.25f && !frame_slow()) { machine_cap(); spawn_stream_ball(m->x + pg_rand_range(-20, 20), m->y + 52, pg_rand_range(-160, 160), pg_rand_range(180, 300)); }
            }
            break;
        case M_PUMP:
            if (m->t > 0) {
                m->t -= dt;
                if (((int)pg_ticks() % 12) == 0 && m->t > 0.2f && !frame_slow() && count_of(K_BALLOON, O_MACHINE) < 8) {
                    PG_Body *b = spawn_balloon(m->x + 38 + pg_rand_range(-4, 4), m->y + 110, O_MACHINE);
                    if (b) { b->vx = pg_rand_range(-40, 60); b->vy = 120; }
                }
            }
            break;
        default: break;
        }
    }
}

/* ================================================================ gadgets (the child's own machines) */
#define GADGET_CAP 14

static void gadget_remove(int mi)
{
    Mach *m = &mach[mi];
    for (int k = 0; k < m->nbd; k++) {
        PG_Body *b = m->bd[k];
        if (!b || !b->alive || meta[bidx(b)].aux != mi + 1 || kind_of(b) != K_GADGET) continue;
        if (b->kind == PG_BODY_BOX && b->inv_mass == 0 && meta[bidx(b)].var == 0) sand_stamp_box(b->x, b->y, b->hx, b->hy, b->angle, 0);
        if (b->kind == PG_BODY_CIRCLE) sand_stamp_circle(b->x, b->y, b->radius, 0);
        fx_burst(b->x, b->y, 4, pg_rgb(160, 210, 255), 160);
        pg_world_remove(W, b);
    }
    fx_burst(m->x, m->y, 6, pg_rgb(160, 210, 255), 180);
    m->alive = 0; m->nbd = 0;
}

static PG_Body *gbody_box(int mi, float x, float y, float hx, float hy, int kin)
{
    PG_Body *b = reg_body(pg_world_add_box(W, x, y, hx, hy, 0, 0), K_GADGET, O_USER, 0, (uint8_t)kin);
    if (!b) return NULL;
    meta[bidx(b)].aux = mi + 1; b->friction = 0.5f; b->restitution = 0.25f;
    if (!kin) sand_stamp_box(x, y, hx, hy, 0, 1);
    return b;
}

static PG_Body *gbody_circ(int mi, float x, float y, float r)
{
    PG_Body *b = reg_body(pg_world_add_circle(W, x, y, r, 0), K_GADGET, O_USER, 0, 0);
    if (!b) return NULL;
    meta[bidx(b)].aux = mi + 1; b->friction = 0.3f; b->restitution = 0.5f;
    sand_stamp_circle(x, y, r, 1);
    return b;
}

int gadget_type_count(void) { return GD_COUNT; }

int gadget_add(int type, float x, float y)
{
    int n = 0, oldest = -1;
    for (int i = n_fixed_mach; i < nmach; i++) if (mach[i].alive) { n++; if (oldest < 0 || mach[i].birth < mach[oldest].birth) oldest = i; }
    int cap = frame_slow() ? 8 : GADGET_CAP;
    while (n >= cap && oldest >= 0) {
        gadget_remove(oldest); n--; oldest = -1;
        for (int i = n_fixed_mach; i < nmach; i++) if (mach[i].alive && (oldest < 0 || mach[i].birth < mach[oldest].birth)) oldest = i;
    }
    if (pg_world_count(W) > MAXB - 24) return -1;
    int mi = -1;
    for (int i = n_fixed_mach; i < nmach; i++) if (!mach[i].alive) { mi = i; break; }
    if (mi < 0) { if (nmach >= MMAX) return -1; mi = nmach++; }
    Mach *m = &mach[mi];
    memset(m, 0, sizeof *m);
    m->alive = 1; m->gadget = 1; m->x = x; m->y = y; m->birth = (int)pg_ticks();
    switch (type) {
    case GD_FAN:
        m->type = M_VENT; m->y = y + 12; m->w = 34; m->h = 230; m->a = 1450; m->b = 12;
        m->bd[m->nbd++] = gbody_box(mi, x, y, 34, 12, 0);
        break;
    case GD_TRAMP:
        m->type = M_PAD; m->y = y + 8; m->w = 52; m->h = 8; m->a = 720;
        m->bd[m->nbd++] = gbody_box(mi, x, y, 52, 8, 0);
        break;
    case GD_BUMPER:
        m->type = M_BUMPER; m->w = 27; m->note = pg_rand_int(0, 4);
        m->bd[m->nbd++] = gbody_circ(mi, x, y, 27);
        break;
    case GD_SPIN:
        m->type = M_SPIN; m->a = (pg_rand() & 1 ? 2.0f : -2.0f); m->w = 62;
        m->bd[m->nbd++] = gbody_box(mi, x, y, 62, 7, 1);
        break;
    case GD_MAGNET:
        m->type = M_MAGNET; m->c = pg_rand_range(0, 6); m->w = 30;
        break;
    default:
        m->type = M_POPPER; m->w = 30;
        m->bd[m->nbd++] = gbody_circ(mi, x, y, 30);
        break;
    }
    if (m->nbd > 0 && !m->bd[0] && m->type != M_MAGNET) { m->alive = 0; m->nbd = 0; return -1; }
    fx_burst(x, y, 6, pg_rgb(255, 240, 180), 140);
    return mi;
}

int gadget_erase(float x, float y, float r)
{
    int n = 0;
    for (int i = n_fixed_mach; i < nmach; i++) {
        Mach *m = &mach[i];
        if (!m->alive) continue;
        float sz = m->type == M_SPIN ? 62 : m->type == M_PAD || m->type == M_VENT ? 50 : 34;
        if (hypotf(m->x - x, m->y - y) < r + sz * 0.7f) { gadget_remove(i); n++; }
    }
    return n;
}

void world_clear_user(void)
{
    for (int i = n_fixed_mach; i < nmach; i++) if (mach[i].alive) gadget_remove(i);
    nmach = n_fixed_mach;
}

int world_lift_passes(void) { return lift_passes; }
int world_mach_bodies(void) { int n = 0; for (int i = 0; i < nmach; i++) if (mach[i].alive) n += mach[i].nbd; return n; }

void world_restamp(void)
{
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || kind_of(b) != K_FIXED || b->inv_mass != 0 || meta[i].var) continue;
        if (b->kind == PG_BODY_BOX) sand_stamp_box(b->x, b->y, b->hx, b->hy, b->angle, 2);
        else if (b->kind == PG_BODY_CIRCLE) sand_stamp_circle(b->x, b->y, b->radius, 2);
    }
}

/* ================================================================ contacts */
int world_contact(PG_Body *a, PG_Body *b, float speed)
{
    for (int pass = 0; pass < 2; pass++) {
        PG_Body *f = pass ? b : a, *o = pass ? a : b;
        int fk = kind_of(f);
        if (fk != K_FIXED && fk != K_GADGET) continue;
        int mi = meta[bidx(f)].aux - 1;
        if (mi < 0 || mi >= nmach || !mach[mi].alive) continue;
        Mach *m = &mach[mi];
        int audible = near_view(f->x, f->y, 60);
        switch (m->type) {
        case M_BUMPER:
            if (o->inv_mass > 0) {
                float dx = o->x - f->x, dy = o->y - f->y, d = sqrtf(dx * dx + dy * dy);
                if (d > 1) { o->vx += dx / d * 300; o->vy += dy / d * 300; }
                float sp = pg_body_speed(o);
                if (sp > 950) { o->vx *= 950 / sp; o->vy *= 950 / sp; }
            }
            m->glow = 1; m->kick = 1;
            if (audible) kick_sound(&sfx_chime_last, m->note, clampf(0.2f + speed / 2400.0f, 0.2f, 0.42f));
            return 1;
        case M_CHIME:
            m->glow = 1; m->kick = 1;
            if (audible) kick_sound(&sfx_chime_last, m->note, clampf(0.16f + speed / 2400.0f, 0.16f, 0.4f));
            return 1;
        case M_BELL:
            m->glow = 1; m->kick = 1;
            if (audible) kick_sound(&sfx_chime_last, m->note - 5, clampf(0.2f + speed / 2400.0f, 0.2f, 0.42f));
            return 1;
        case M_POPPER:
            return 1;
        default: break;
        }
    }
    return 0;
}

/* ================================================================ triggers */
int world_trigger_at(float x, float y)
{
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < n_fixed_mach; i++) {
        const Mach *m = &mach[i];
        if (m->hr <= 0) continue;
        float d = hypotf(x - m->x, y - m->y);
        if (d < m->hr && d < bd) { bd = d; best = i; }
    }
    return best;
}

int world_trigger_near(float x, float y, float *tx, float *ty)
{
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < n_fixed_mach; i++) {
        const Mach *m = &mach[i];
        if (m->hr <= 0) continue;
        float d = hypotf(x - m->x, (y - m->y) * 1.4f);
        if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0) { *tx = mach[best].x; *ty = mach[best].y; }
    return best;
}

void world_trigger_fire(int mi)
{
    if (mi < 0 || mi >= nmach) return;
    Mach *m = &mach[mi];
    m->kick = 1.0f;
    switch (m->type) {
    case M_HATCH:
        m->t = 2.4f; m->glow = 1;
        pg_sfx_whoosh(0.32f);
        break;
    case M_CANNON:
        if (m->cd > 0) break;
        m->cd = 30;
        {
            float a = m->a, ca = cosf(a), sa = sinf(a);
            machine_cap();
            PG_Body *b = spawn_ball(m->x + ca * 104, m->y + sa * 104 + 6, ca * 900, sa * 900, pg_randf() < 0.5f ? BT_STEEL : BT_RUBBER, O_MACHINE);
            (void)b;
            fx_burst(m->x + ca * 112, m->y + sa * 112 + 6, 9, pg_rgb(255, 210, 120), 260);
            pg_sfx_thud(0.45f); pg_sfx_whoosh(0.25f);
        }
        break;
    case M_ROCKET:
        if (m->d == 0) { m->d = 1; m->t = 0; m->c = 0; m->b = 0; pg_sfx_whoosh(0.4f); }
        break;
    case M_BUTTON:
        rev_t = 8.0f; m->t = 1.0f; m->glow = 1;
        pg_sfx_whoosh(0.4f); pg_sfx_chime(1, 0.3f);
        break;
    case M_DRUM:
        m->t = 0.6f; m->glow = 1;
        pg_tone(PG_WAVE_SINE, 190, 70, 260, 0.55f);
        break;
    case M_PUMP:
        m->t = 0.9f; m->glow = 1;
        pg_sfx_pop(0.25f);
        break;
    default: break;
    }
}

/* ================================================================ drawing */
static PG_Mesh *m_cyl8;

void world_init(SDL_Renderer *r)
{
    (void)r;
    art_icons_init(); art_signs_init(); art_mach_init();
    t_wall = art_wall(); t_floor = art_floor(); t_beam = art_beam(); t_belt = art_belt(); t_steel = art_steel(); t_bump = art_bumper();
    t_pad = art_pad(); t_cog = art_cog(); t_tank = art_tank(); t_lift = art_lift(); t_chime = art_chime(); t_fan = art_fan();
    t_arrow = art_icon(IC_ARROW);
    m_quad = pg_mesh_quad(1, 1); m_box = pg_mesh_box(1, 1, 1); m_bbox = pg_mesh_bevel_box(1, 1, 1, 0.2f);
    m_cyl = pg_mesh_cylinder(1, 1, 12); m_cyl16 = pg_mesh_cylinder(1, 1, 16); m_cyl8 = pg_mesh_cylinder(1, 1, 8);
    m_cone = pg_mesh_cone(1, 1, 12); m_sph = pg_mesh_sphere(1, 12, 8); m_dome = pg_mesh_sphere(1, 10, 6);
    m_tile = m_quad;
}

void world_shutdown(void)
{
    pg_mesh_free(m_quad); pg_mesh_free(m_box); pg_mesh_free(m_bbox); pg_mesh_free(m_cyl); pg_mesh_free(m_cyl16); pg_mesh_free(m_cyl8);
    pg_mesh_free(m_cone); pg_mesh_free(m_sph); pg_mesh_free(m_dome);
}

static const PG_Color WHITE = { 255, 255, 255, 255 };

static void dmesh(const PG_Mesh *m, PG_Tex t, float x, float y, float z, float ang, float sx, float sy, float sz, PG_Color tint, unsigned fl)
{
    PG_M4 mm = pg_m4_trs2(x, y, z, ang, sx, sy, sz);
    pg3d_mesh(m, t, &mm, tint, fl);
}
static void dcylz(const PG_Mesh *m, PG_Tex t, float x, float y, float z, float r, float hd, PG_Color tint, unsigned fl)   /* axis along z */
{
    PG_M4 mm = pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(r, hd, r)));
    pg3d_mesh(m, t, &mm, tint, fl);
}
static void dcylx(PG_Tex t, float x, float y, float z, float r, float hl, PG_Color tint, unsigned fl)                      /* axis along x */
{
    PG_M4 mm = pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_mul(pg_m4_rot_z(PG_PI * 0.5f), pg_m4_scale(r, hl, r)));
    pg3d_mesh(m_cyl, t, &mm, tint, fl);
}
static void dcylv(const PG_Mesh *m, PG_Tex t, float x, float y, float z, float r, float hh, PG_Color tint, unsigned fl)   /* axis along y */
{
    dmesh(m, t, x, y, z, 0, r, hh, r, tint, fl);
}
static void glow(float x, float y, float z, float w, float h, PG_Color c, float a)
{
    if (a <= 0.01f) return;
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, z), w, h, 0, pg_alpha(c, a), PG3D_ADDITIVE);
}
static void sprite_t(PG_Tex t, float x, float y, float z, float w, float h, float roll, PG_Color c, unsigned fl)
{
    pg3d_sprite(t, pg_v3(x, y, z), w, h, roll, c, fl);
}

/* ---- the room (all PG3D_BG: drawn first, in submission order) */
static void draw_wall(void)
{
    const float tw = 190, th = 215, x0 = -285, y0 = -110, s = (view_d - WALL_Z) / view_d;
    int i0 = (int)floorf((view_x - 480 * s - 40 - x0) / tw), i1 = (int)floorf((view_x + 480 * s + 40 - x0) / tw);
    int j0 = (int)floorf((view_y - 270 * s - 40 - y0) / th), j1 = (int)floorf((view_y + 270 * s + 40 - y0) / th);
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    for (int j = j0; j <= j1 && j < 6; j++)
        for (int i = i0; i <= i1 && i < 18; i++) {
            float cx = x0 + ((float)i + 0.5f) * tw, cy = y0 + ((float)j + 0.5f) * th;
            int zc = (int)clampf(floorf(cx / 960.0f), 0, 2), lv = cy >= 440 ? 1 : 0;
            float sh = 0.78f + 0.22f * (float)((i * 5 + j * 3) % 4) / 3.0f;
            PG_Color t = shade(zone_tint[lv][zc], sh * clampf(1.1f - 0.1f * fabsf((float)j - (lv ? 3.2f : 1.0f)), 0.55f, 1.0f));
            dmesh(m_quad, t_wall, cx, cy, WALL_Z, 0, tw * 0.5f, th * 0.5f, 1, t, PG3D_BG);
        }
}

static void pipe_h(float x0, float x1, float y, float z, float r, uint32_t col)
{
    if (!vis_deco((x0 + x1) * 0.5f, y, (x1 - x0) * 0.5f + r, z)) return;
    dcylx(t_steel, (x0 + x1) * 0.5f, y, z, r, (x1 - x0) * 0.5f, col_of(col), PG3D_BG);
    for (float x = x0 + 60; x < x1 - 20; x += 190) dcylx(t_steel, x, y, z, r + 4, 7, shade(col, 0.7f), PG3D_BG);     /* flanges */
}
static void pipe_v(float x, float y0, float y1, float z, float r, uint32_t col)
{
    if (!vis_deco(x, (y0 + y1) * 0.5f, (y1 - y0) * 0.5f + r, z)) return;
    dcylv(m_cyl, t_steel, x, (y0 + y1) * 0.5f, z, r, (y1 - y0) * 0.5f, col_of(col), PG3D_BG);
    for (float y = y0 + 40; y < y1 - 10; y += 150) dcylv(m_cyl, t_steel, x, y, z, r + 4, 7, shade(col, 0.7f), PG3D_BG);
}
static void tank(float x, float y, float r, float hh, float z, uint32_t col)
{
    if (!vis_deco(x, y, hh + r, z)) return;
    dcylv(m_cyl16, t_tank, x, y, z, r, hh, col_of(col), PG3D_BG);
    dmesh(m_dome, t_steel, x, y + hh, z, 0, r, r * 0.35f, r, shade(col, 0.8f), PG3D_BG);
}
static void cog(float x, float y, float size, float speed, float z, uint32_t col, float tm)
{
    if (!vis_deco(x, y, size * 0.6f, z)) return;
    PG_Color c = col_of(col);
    PG_M4 m = pg_m4_mul(pg_m4_translate(x, y, z - 10), pg_m4_mul(pg_m4_rot_z(tm * speed), pg_m4_scale(size * 0.5f, size * 0.5f, 1)));
    pg3d_mesh(m_quad, t_cog, &m, shade(col, 0.55f), PG3D_BG | PG3D_TWOSIDED);
    m = pg_m4_mul(pg_m4_translate(x, y, z + 6), pg_m4_mul(pg_m4_rot_z(tm * speed), pg_m4_scale(size * 0.5f, size * 0.5f, 1)));
    pg3d_mesh(m_quad, t_cog, &m, c, PG3D_BG | PG3D_TWOSIDED);
}
static void sign(float x, float y, float size, int idx, uint32_t accent)
{
    if (!vis_deco(x, y, size, WALL_Z)) return;
    dmesh(m_quad, art_sign(idx), x, y, WALL_Z + 6, 0, size * 0.5f, size * 0.5f, 1, WHITE, PG3D_BG | PG3D_UNLIT);
    glow(x, y, WALL_Z + 20, size * 2.0f, size * 2.0f, col_of(accent), 0.30f);
}

static void zone_decor(int lv, int zc, float tm)
{
    float x0 = 960.0f * (float)zc;
    uint32_t acc = zone_acc[lv][zc];
    if (lv == 1) {
        switch (zc) {
        case 0:
            pipe_h(140, 960, 850, -190, 13, 0xD07828); pipe_h(140, 520, 815, -185, 9, 0x8A5420);
            pipe_v(300, 505, 850, -188, 11, 0xB86820); pipe_v(900, 790, 850, -188, 10, 0xD07828);
            tank(390, 650, 54, 78, -170, 0xE0A060); tank(450, 650, 40, 62, -165, 0xC88848);
            sign(250, 580, 112, 0, acc);
            break;
        case 1:
            pipe_h(960, 1920, 856, -190, 13, 0x20A8B0); pipe_h(960, 1500, 822, -185, 9, 0x187880);
            cog(1120, 760, 250, 0.35f, -150, 0x4CC8D8, tm); cog(1295, 560, 130, -0.7f, -145, 0x3A9CB0, tm);
            cog(1520, 800, 200, -0.42f, -155, 0x4CC8D8, tm); cog(1740, 690, 110, 0.8f, -145, 0x3A9CB0, tm);
            cog(1850, 560, 150, -0.55f, -150, 0x4CC8D8, tm);
            sign(1010, 560, 108, 1, acc);
            break;
        default:
            pipe_h(1920, 2880, 856, -190, 13, 0xB03CB8); pipe_h(2300, 2880, 822, -185, 9, 0x782880);
            pipe_v(2020, 560, 856, -188, 10, 0xB03CB8); pipe_v(2800, 560, 856, -188, 10, 0xB03CB8);
            for (int k = 0; k < 8; k++)                                                     /* marquee lamps */
                for (int j = 0; j < 2; j++) {
                    float x = 2000.0f + 108.0f * (float)k, y = 790.0f - 64.0f * (float)j;
                    if (!vis_deco(x, y, 30, -200)) continue;
                    float p = 0.5f + 0.5f * sinf(tm * 1.3f + (float)k * 0.8f + (float)j * 1.7f);
                    glow(x, y, -200, 46, 46, col_of(k % 2 ? 0xFFD060 : 0xFF70E0), 0.25f + 0.4f * p);
                    glow(x, y, -200, 14, 14, pg_rgb(255, 255, 255), 0.5f * p + 0.2f);
                }
            sign(1990, 600, 108, 2, acc);
            break;
        }
    } else {
        switch (zc) {
        case 0:
            pipe_v(260, 0, 380, -190, 12, 0x58B040); pipe_h(150, 960, 342, -185, 11, 0x489030); pipe_v(930, 0, 342, -185, 9, 0x58B040);
            tank(860, 130, 62, 100, -170, 0xA0D880); tank(780, 100, 42, 72, -165, 0x88C068);
            sign(330, 250, 108, 3, acc);
            break;
        case 1:
            for (int k = 0; k < 9; k++) {                                                    /* organ pipes */
                float h = 90.0f + 24.0f * (float)((k * 3) % 5);
                pipe_v(1010.0f + 36.0f * (float)k, 0, h * 2, -185, 13, k % 2 ? 0x4C78E0 : 0x6C98F0);
            }
            pipe_h(960, 1920, 350, -185, 10, 0x3C60B8);
            sign(1260, 250, 108, 4, acc);
            break;
        default:
            pipe_h(1920, 2880, 345, -185, 12, 0xC85030); pipe_v(2020, 0, 345, -188, 10, 0xA84028);
            cog(2150, 200, 190, 0.9f, -160, 0xFF8858, tm); cog(2330, 200, 190, -0.9f, -160, 0xFF8858, tm);
            for (int k = 0; k < 6; k++) {
                float x = 2100.0f + 80.0f * (float)k;
                if (vis_deco(x, 36, 40, -150)) dmesh(m_box, t_beam, x, 36, -150, 0, 36, 7, 10, WHITE, PG3D_BG);
            }
            sign(2640, 330, 100, 5, acc);
            break;
        }
    }
    (void)x0;
    /* a coloured light pool over each zone */
    {
        float cx = x0 + 480, cy = lv ? 760.0f : 300.0f, p = 0.55f + 0.12f * sinf(tm * 0.7f + (float)zc * 2 + (float)lv * 4);
        if (vis_deco(cx, cy, 460, WALL_Z + 30)) glow(cx, cy, WALL_Z + 30, 900, 520, col_of(acc), p * 0.34f);
    }
}

static void draw_tiles_box(float xa, float xb, float yc, float hy, uint32_t col)
{
    for (float x = floorf(xa / 160.0f) * 160.0f; x < xb; x += 160.0f) {
        if (x + 160 < view_x - 520 || x > view_x + 520) continue;
        float l = fmaxf(x, xa), r = fminf(x + 160, xb);
        if (r <= l) continue;
        dmesh(m_box, t_floor, (l + r) * 0.5f, yc, -80, 0, (r - l) * 0.5f, hy, 110, col_of(col), PG3D_BG);
    }
}

static void draw_beam_piece(const Beam *b)
{
    int n = (int)ceilf(b->hx / 34.0f);
    if (n < 1) n = 1;
    float ca = cosf(b->ang), sa = sinf(b->ang), pl = b->hx / (float)n;
    for (int k = 0; k < n; k++) {
        float o = -b->hx + pl * (2.0f * (float)k + 1.0f);
        dmesh(m_box, t_beam, b->x + ca * o, b->y + sa * o, 0, b->ang, pl, b->hy, 26, col_of(b->tint), PG3D_BG);
    }
}

static void belt_draw(const Mach *m, float tm)
{
    float x0 = m->x - m->w, x1 = m->x + m->w, top = m->y;
    uint32_t acc = zone_acc[top > 300 ? 1 : 0][(int)clampf(floorf(m->x / 960.0f), 0, 2)];
    dmesh(m_box, t_belt, m->x, top - 5, 0, 0, m->w, 5, 36, pg_rgb(60, 66, 80), PG3D_BG);          /* belt strip */
    const float sp = 24.0f;
    float off = fmodf(m->t, sp);
    if (off < 0) off += sp;
    for (float x = x0 - sp + off; x < x1; x += sp) {
        float xa = fmaxf(x, x0), xb = fminf(x + 12, x1);
        if (xb <= xa) continue;
        dmesh(m_quad, t_belt, (xa + xb) * 0.5f, top - 5, 36.5f, 0, (xb - xa) * 0.5f, 4.5f, 1, WHITE, PG3D_BG | PG3D_UNLIT);
    }
    float dir = m->a * belt_k;
    for (float x = x0 - 90 + fmodf(m->t * 1.0f + 900.0f, 90.0f); x < x1; x += 90) {                 /* chevrons marching along the belt */
        if (x < x0 + 8 || x > x1 - 8) continue;
        sprite_t(t_arrow, x, top - 5, 38, 11, 11, dir >= 0 ? 0 : PG_PI, pg_alpha(col_of(acc), 0.9f), PG3D_BG | PG3D_UNLIT);
    }
    (void)tm;
}

void world_draw_back(float tm)
{
    draw_wall();
    for (int lv = 0; lv < 2; lv++) for (int zc = 0; zc < 3; zc++) zone_decor(lv, zc, tm);
    /* floor, deck, ceiling, side walls */
    draw_tiles_box(-100, WORLD_W + 100, -50, 50, 0xB0B8C8);
    draw_tiles_box(132, 2740, 440, 60, 0xA8B0C4);
    draw_tiles_box(2860, 2880, 440, 60, 0xA8B0C4);
    draw_tiles_box(-100, WORLD_W + 100, WORLD_H + 40, 40, 0x9098B0);
    if (view_x < 700) dmesh(m_box, t_floor, -30, 450, -80, 0, 30, 500, 110, col_of(0x8890A8), PG3D_BG);
    if (view_x > WORLD_W - 700) dmesh(m_box, t_floor, WORLD_W + 30, 450, -80, 0, 30, 500, 110, col_of(0x8890A8), PG3D_BG);
    /* the chute hole walls, beams */
    for (int i = 0; i < nmach; i++) {
        const Mach *m = &mach[i];
        if (m->type == M_BELT && vis(m->x - m->w, m->x + m->w, m->y - 70, m->y + 30, 60)) belt_draw(m, tm);
    }
    for (int i = 0; i < nbeams; i++) {
        const Beam *b = &beams[i];
        if (vis(b->x - b->hx - 10, b->x + b->hx + 10, b->y - b->hx - 10, b->y + b->hx + 10, 40)) draw_beam_piece(b);
    }
    /* the lift tube back plate */
    if (view_x < 760) {
        for (float y = 0; y < 810; y += 128) {
            if (y + 128 < view_y - 300 || y > view_y + 300) continue;
            dmesh(m_quad, t_lift, 60, y + 64, -70, 0, 60, 64, 1, WHITE, PG3D_BG);
        }
    }
    for (int i = 0; i < npegs; i++) {
        if (!vis(pegs[i].x - 12, pegs[i].x + 12, pegs[i].y - 12, pegs[i].y + 12, 40)) continue;
        dcylz(m_cyl8, t_steel, pegs[i].x, pegs[i].y, 0, 9, 13, WHITE, PG3D_BG);
        dmesh(m_quad, t_steel, pegs[i].x, pegs[i].y, 14, 0, 7, 7, 1, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT);
    }
    /* dispenser pipes from the ceiling */
    for (int i = 0; i < nmach; i++) {
        const Mach *m = &mach[i];
        if (m->type != M_DISP || !vis(m->x - 40, m->x + 40, m->y - 30, WORLD_H, 40)) continue;
        float hl = (WORLD_H - m->y + 16) * 0.5f;
        dcylv(m_cyl, t_steel, m->x, m->y + hl - 16, -22, 17, hl, col_of(0xB0BCD0), PG3D_BG);
        dcylv(m_cyl, t_steel, m->x, m->y - 6, -22, 25, 9, col_of(0x7C8CA8), PG3D_BG);
        dcylv(m_cyl, t_steel, m->x, m->y + 40, -22, 22, 8, col_of(0x7C8CA8), PG3D_BG);
        dmesh(m_quad, t_steel, m->x, m->y - 11, -22 + 18, 0, 17, 2, 1, pg_rgb(40, 50, 70), PG3D_BG | PG3D_UNLIT);
    }
}

/* ---- machines (sorted with the toys) */
static void draw_trigger(const Mach *m, float tm);

static void air_streaks(float x, float y, float w, float h, int n, float tm, float seed, float alpha)
{
    for (int k = 0; k < n; k++) {
        float u = fmodf(tm * 0.9f + (float)k / (float)n + seed, 1.0f);
        float xo = sinf((float)k * 12.9f + seed * 5.0f) * w * 0.8f;
        sprite_t(pg3d_builtin(PG3D_TEX_GLOW), x + xo, y + u * h, 10, 8, 38, 0, pg_rgba(190, 240, 255, (uint8_t)(255.0f * alpha * sinf(u * PG_PI))), PG3D_ADDITIVE);
    }
}

static void draw_halo(const Mach *m, float tm, float y, float size)
{
    float p = 0.5f + 0.5f * sinf(tm * 3.0f + m->x * 0.01f);
    glow(m->x, y, 30, size * (1.0f + 0.15f * p), size * (1.0f + 0.15f * p), pg_rgb(255, 240, 170), 0.18f + 0.16f * p + 0.4f * m->glow);
}

static void draw_machine(const Mach *m, float tm, int mi)
{
    uint32_t acc = zone_acc[m->y > 450 ? 1 : 0][(int)clampf(floorf(m->x / 960.0f), 0, 2)];
    float x = m->x, y = m->y;
    switch (m->type) {
    case M_BUMPER: {
        float r = m->w, lit = m->glow, pop = 1.0f + 0.14f * m->kick;
        dcylz(m_cyl, t_steel, x, y, 0, r + 7, 16, pg_rgb(150, 160, 190), 0);
        dcylz(m_cyl, t_bump, x, y, 0, r * pop, 26, pg_rgb((uint8_t)(200 + 55 * lit), (uint8_t)(180 + 60 * lit), (uint8_t)(190 + 50 * lit)), 0);
        dmesh(m_dome, t_bump, x, y, 22, 0, r * 0.8f * pop, r * 0.8f * pop, 11, pg_rgb(255, (uint8_t)(220 + 35 * lit), (uint8_t)(225 + 30 * lit)), 0);
        glow(x, y, 40, r * 4.4f, r * 4.4f, pg_rgb(255, 70, 120), 0.18f + 0.5f * lit);
        break;
    }
    case M_PAD: {
        float dip = 5.0f * m->kick, hw = m->w;
        dmesh(m_box, t_pad, x, y - 6 + 0 - dip * 0.0f, 0, 0, hw, 6.0f - dip * 0.5f, 34, WHITE, PG3D_BG);
        float pulse = fmodf(tm * 1.3f + x * 0.01f, 1.0f);
        sprite_t(t_arrow, x, y + 16 + pulse * 34, 38, 22, 22, PG_PI * 0.5f, pg_rgba(255, 220, 90, (uint8_t)(230.0f * (1.0f - pulse))), PG3D_UNLIT);
        glow(x, y + 6, 20, hw * 3.0f, 40, pg_rgb(255, 210, 60), 0.12f + 0.45f * m->glow);
        if (m->gadget) {                                                         /* a freestanding trampoline: spring and legs */
            for (int k = 0; k < 4; k++) dmesh(m_box, t_steel, x - hw * 0.7f + hw * 0.47f * (float)k, y - 14, 0, 0, 3, 8, 14, WHITE, 0);
        }
        break;
    }
    case M_VENT: {
        float hw = m->w, on = m->gadget ? 1.0f : 0.6f + 0.4f * boost_k;
        dmesh(m_box, t_steel, x, y - 6, 0, 0, hw, 6, 34, pg_rgb(150, 160, 180), PG3D_BG);
        for (int k = -2; k <= 2; k++) dmesh(m_quad, t_steel, x + (float)k * hw * 0.38f, y + 0.5f, 35, 0, hw * 0.12f, 5, 1, pg_rgb(30, 40, 56), PG3D_UNLIT | PG3D_BG);
        glow(x, y + 4, 30, hw * 2.6f, 50, pg_rgb(100, 220, 255), 0.35f * on);
        PG_M4 fm = pg_m4_mul(pg_m4_translate(x, y - 24, 37), pg_m4_mul(pg_m4_rot_z(m->anim), pg_m4_scale(hw * 0.52f, hw * 0.52f, 1)));
        if (!m->gadget) pg3d_mesh(m_quad, t_fan, &fm, WHITE, PG3D_UNLIT | PG3D_TWOSIDED);
        air_streaks(x, y + 4, hw, m->h * (m->gadget ? 0.9f : 0.5f + 0.4f * boost_k), 7, tm * on, (float)mi * 0.37f, 0.5f);
        if (m->gadget) {
            dmesh(m_bbox, t_steel, x, y - 6, 0, 0, hw, 12, 24, pg_rgb(170, 180, 200), 0);
            PG_M4 gm = pg_m4_mul(pg_m4_translate(x, y - 6, 26), pg_m4_mul(pg_m4_rot_z(m->anim), pg_m4_scale(24, 24, 1)));
            pg3d_mesh(m_quad, t_fan, &gm, WHITE, PG3D_UNLIT | PG3D_TWOSIDED);
        }
        break;
    }
    case M_LIFT: {
        for (int k = 0; k < 4; k++) {                                          /* glass bands in front of the tube */
            float yy = 100.0f + 230.0f * (float)k;
            dmesh(m_box, t_steel, 60, yy, 34, 0, 61, 5, 4, pg_rgb(190, 205, 230), 0);
        }
        for (int k = 0; k < 13; k++) {                                         /* auger flights climbing the shaft */
            float yy = fmodf(m->anim * 95.0f + (float)k * 66.0f, 840.0f);
            if (yy < view_y - 300 || yy > view_y + 300) continue;
            glow(60, yy, -40, 120, 20, pg_rgb(60, 230, 255), 0.55f * clampf(sinf(yy / 840.0f * PG_PI) * 2.0f, 0.2f, 1.0f));
        }
        for (int k = 0; k < 4; k++) {                                          /* arrows up the tube */
            float u = fmodf(tm * 0.5f + 0.25f * (float)k, 1.0f), yy = 60 + u * 760;
            if (yy < view_y - 300 || yy > view_y + 300) continue;
            sprite_t(t_arrow, 60, yy, -30, 34, 34, PG_PI * 0.5f, pg_rgba(180, 255, 255, (uint8_t)(200.0f * sinf(u * PG_PI))), PG3D_UNLIT);
        }
        glow(60, 40, 0, 150, 90, pg_rgb(80, 240, 255), 0.35f);                 /* pit light */
        glow(60, 850, 0, 160, 80, pg_rgb(120, 255, 160), 0.30f);               /* exit light */
        dmesh(m_bbox, t_steel, 60, 24, 0, 0, 62, 24, 30, pg_rgb(130, 150, 180), PG3D_BG);   /* pit base */
        break;
    }
    case M_WHEEL: {
        uint32_t wc = acc;
        for (int k = 0; k < 4; k++) {
            const PG_Body *b = m->bd[k];
            dmesh(m_box, t_beam, b->x, b->y, 0, b->angle, 50, 8, 22, shade(wc, 1.0f), 0);
            float c = cosf(b->angle), s = sinf(b->angle);
            dmesh(m_box, t_beam, b->x + c * 46, b->y + s * 46, 0, b->angle, 6, 15, 22, shade(wc, 1.2f), 0);       /* cup lip at the tip */
        }
        dcylz(m_cyl16, t_steel, x, y, 0, 30, 28, WHITE, 0);
        dcylz(m_cyl, t_steel, x, y, 0, 12, 34, pg_rgb(255, 230, 120), 0);
        glow(x, y, 40, 260, 260, col_of(acc), 0.15f);
        break;
    }
    case M_SEESAW: {
        const PG_Body *p = m->bd[0];
        float h = y - DECK_TOP;
        dmesh(m_bbox, t_steel, x, DECK_TOP + h * 0.5f, 0, 0, 14, h * 0.5f, 18, pg_rgb(150, 160, 190), 0);
        dmesh(m_box, t_beam, p->x, p->y, 0, p->angle, 125, 9, 26, col_of(0xF0F4FF), 0);
        float c = cosf(p->angle), s = sinf(p->angle);
        for (int sd = -1; sd <= 1; sd += 2) dmesh(m_box, t_beam, p->x + c * 118.0f * (float)sd, p->y + s * 118.0f * (float)sd, 0, p->angle, 5, 17, 26, col_of(acc), 0);
        dcylz(m_cyl, t_steel, x, y, 0, 18, 32, pg_rgb(255, 230, 120), 0);
        break;
    }
    case M_GATE: {
        const PG_Body *p = m->bd[0];
        dmesh(m_box, t_beam, p->x, p->y, 0, p->angle, 7, m->w * 0.5f, 22, WHITE, 0);
        dcylz(m_cyl, t_steel, x, y, 0, 15, 26, WHITE, 0);
        glow(x + sinf(m->t) * m->w, y - cosf(m->t) * m->w, 30, 60, 60, col_of(0xFFB830), 0.25f);
        break;
    }
    case M_CHIME: {
        const PG_Body *p = m->bd[0];
        float lit = m->glow;
        dmesh(m_bbox, t_chime, p->x, p->y, 0, p->angle, m->w, 9, 14, pg_rgb((uint8_t)(220 + 35 * lit), (uint8_t)(210 + 45 * lit), (uint8_t)(190 + 40 * lit)), 0);
        if (m->y > 250 && m->a == 0) {                                          /* hanging bars: two thin chains to the ceiling */
            for (int sd = -1; sd <= 1; sd += 2) dmesh(m_quad, t_steel, p->x + (float)sd * m->w * 0.6f, (p->y + L_CEIL) * 0.5f, -2, 0, 1.6f, (L_CEIL - p->y) * 0.5f, 1, pg_rgb(160, 170, 190), PG3D_UNLIT | PG3D_TWOSIDED);
        }
        glow(p->x, p->y, 30, m->w * 3.0f, 50, pg_rgb(255, 220, 120), 0.1f + 0.6f * lit);
        break;
    }
    case M_BELL: {
        float sw = sinf(tm * 14.0f) * 0.45f * m->kick;
        dmesh(m_quad, t_steel, x, (y + L_CEIL) * 0.5f, -2, 0, 1.6f, (L_CEIL - y) * 0.5f, 1, pg_rgb(160, 170, 190), PG3D_UNLIT | PG3D_TWOSIDED);
        PG_M4 bm = pg_m4_mul(pg_m4_translate(x, y + 22, 0), pg_m4_mul(pg_m4_rot_z(sw), pg_m4_translate(0, -26, 0)));
        PG_M4 sc = pg_m4_mul(bm, pg_m4_scale(25, 22, 25));
        pg3d_mesh(m_cone, art_mach(3), &sc, pg_rgb((uint8_t)(230 + 25 * m->glow), (uint8_t)(220 + 35 * m->glow), 200), 0);
        PG_M4 cl = pg_m4_mul(bm, pg_m4_mul(pg_m4_translate(0, -22, 0), pg_m4_scale(7, 7, 7)));
        pg3d_mesh(m_sph, art_mach(3), &cl, WHITE, 0);
        glow(x, y, 30, 120, 120, pg_rgb(255, 220, 120), 0.1f + 0.5f * m->glow);
        break;
    }
    case M_SPIN: {
        const PG_Body *p = m->bd[0];
        dmesh(m_bbox, t_beam, p->x, p->y, 0, p->angle, 62, 7, 18, col_of(0x40D0F0), 0);
        dmesh(m_box, t_beam, p->x, p->y, 0, p->angle, 8, 15, 20, col_of(0xFFB030), 0);
        dcylz(m_cyl, t_steel, x, y, 0, 13, 26, WHITE, 0);
        break;
    }
    case M_MAGNET: {
        float on = m->d;
        PG_M4 mm = pg_m4_mul(pg_m4_translate(x, y, 4), pg_m4_mul(pg_m4_rot_z(PG_PI), pg_m4_scale(22, 22, 14)));
        static PG_Mesh *tor; if (!tor) tor = pg_mesh_torus(1, 0.38f, 14, 8);
        pg3d_mesh(tor, t_steel, &mm, pg_rgb(235, 60, 70), 0);
        dmesh(m_box, t_steel, x - 22, y + 14, 4, 0, 8, 14, 14, pg_rgb(235, 240, 255), 0);
        dmesh(m_box, t_steel, x + 22, y + 14, 4, 0, 8, 14, 14, pg_rgb(235, 240, 255), 0);
        for (int k = 0; k < 3; k++) {                                         /* field rings drawn in to the magnet */
            float u = fmodf(tm * 0.7f + (float)k / 3.0f, 1.0f);
            float rr = (1.0f - u) * 250.0f;
            glow(x, y, 20, rr * 1.6f, rr * 1.6f, pg_rgb(130, 160, 255), 0.18f * on * sinf(u * PG_PI));
        }
        glow(x, y, 30, 110, 110, pg_rgb(130, 160, 255), 0.25f + 0.5f * on * 0.5f);
        break;
    }
    case M_POPPER: {
        float sq = 1.0f - 0.35f * m->anim;
        for (int k = 0; k < 5; k++) dmesh(m_box, t_steel, x, y - 20 + (float)k * 5 * sq - 4, 0, 0, 14 - (float)(k & 1) * 2, 2, 12, WHITE, 0);
        dmesh(m_dome, t_bump, x, y + 4, 0, 0, 30, 24 * sq + 6, 22, pg_rgb(255, 150, 70), 0);
        if (m->anim > 0.05f) {
            float rr = 60 + (1.0f - m->anim) * 340;
            glow(x, y, 40, rr * 2, rr * 2, pg_rgb(255, 235, 190), 0.5f * m->anim);
        }
        break;
    }
    case M_DISP: {
        if (m->glow > 0.02f) glow(m->x, m->y - 8, 20, 110, 110, col_of(0x60FFB0), 0.7f * m->glow);
        break;
    }
    default:
        if (m->hr > 0) draw_trigger(m, tm);
        break;
    }
}

/* ---- the six tap-to-trigger machines (wall mounted, z behind the toys) */
static void draw_trigger(const Mach *m, float tm)
{
    float x = m->x, y = m->y, ph = x * 0.013f, wob = sinf(tm * 3.2f + ph) * 0.035f, sc = 1.0f + 0.12f * m->kick;
    switch (m->type) {
    case M_HATCH: {
        float open = m->anim;
        dmesh(m_bbox, t_beam, x, y + 38, -24, 0, 88, 52, 26, WHITE, 0);                        /* the hopper on the ceiling */
        dmesh(m_box, t_floor, x, y + 38, -24 + 27, 0, 70, 38, 1, pg_rgb(60, 70, 90), PG3D_UNLIT);
        for (int sd = -1; sd <= 1; sd += 2) {                                                  /* two flaps hinged at the bottom edges */
            PG_M4 fm = pg_m4_mul(pg_m4_translate(x + 76.0f * (float)sd, y - 14, -22), pg_m4_mul(pg_m4_rot_z((float)sd * open * 1.35f),
                       pg_m4_mul(pg_m4_translate(-(float)sd * 40.0f, 0, 0), pg_m4_scale(40, 6, 24))));
            pg3d_mesh(m_box, t_beam, &fm, col_of(0xFFC830), 0);
        }
        for (int k = 0; k < 6; k++) dmesh(m_quad, t_beam, x - 80 + 32.0f * (float)k, y - 22, -24 + 27, 0, 12, 6, 1, WHITE, PG3D_UNLIT);
        if (open > 0.1f) glow(x, y - 70, 30, 150, 150, pg_rgb(255, 230, 150), 0.45f * open);
        glow(x, y + 20, 30, 260, 180, pg_rgb(255, 210, 120), 0.18f + 0.3f * m->glow);
        draw_halo(m, tm, y + 6, 180);
        break;
    }
    case M_CANNON: {
        float a = m->a, ca = cosf(a), sa = sinf(a), rec = m->kick * 14.0f;
        glow(x, y, -40, 280, 240, pg_rgb(255, 150, 80), 0.16f + 0.2f * m->glow);
        dmesh(m_bbox, t_beam, x, y - 6, -20, 0, 56, 26, 28, pg_rgb(150, 160, 190), 0);
        for (int sd = -1; sd <= 1; sd += 2) dcylz(m_cyl16, art_mach(2), x + 34.0f * (float)sd, y - 28, -20, 26, 8, pg_rgb(120, 90, 70), 0);
        PG_M4 bm = pg_m4_mul(pg_m4_translate(x - ca * rec, y + 14 - sa * rec, -20), pg_m4_mul(pg_m4_rot_z(a - PG_PI * 0.5f), pg_m4_translate(0, 52, 0)));
        PG_M4 b1 = pg_m4_mul(bm, pg_m4_scale(19, 52, 19));
        pg3d_mesh(m_cyl16, t_steel, &b1, pg_rgb(120, 130, 160), 0);
        PG_M4 b2 = pg_m4_mul(bm, pg_m4_mul(pg_m4_translate(0, 50, 0), pg_m4_scale(24, 8, 24)));
        pg3d_mesh(m_cyl16, art_mach(3), &b2, WHITE, 0);
        PG_M4 b3 = pg_m4_mul(bm, pg_m4_mul(pg_m4_translate(0, -52, 0), pg_m4_scale(23, 23, 23)));
        pg3d_mesh(m_sph, t_steel, &b3, pg_rgb(100, 108, 135), 0);
        if (m->kick > 0.3f) glow(x + ca * 114, y + sa * 114 + 8, 30, 120 * m->kick, 120 * m->kick, pg_rgb(255, 220, 140), 0.8f * m->kick);
        draw_halo(m, tm, y, 190);
        (void)wob; (void)sc;
        break;
    }
    case M_ROCKET: {
        float ry = y + m->b + 10;
        dmesh(m_bbox, t_beam, x, y - 62, -34, 0, 50, 10, 34, WHITE, 0);                       /* launch pad */
        for (int sd = -1; sd <= 1; sd += 2) dmesh(m_bbox, t_steel, x + 48.0f * (float)sd, y - 6, -34, 0, 5, 60, 8, pg_rgb(150, 160, 190), 0);
        if (m->d >= 0) {
            dcylv(m_cyl16, art_mach(0), x, ry, -20, 21, 44, WHITE, 0);
            dmesh(m_cone, art_mach(0), x, ry + 62, -20, 0, 21, 20, 21, pg_rgb(255, 80, 80), 0);
            for (int sd = -1; sd <= 1; sd += 2) {
                PG_Vertex a = { x + 19.0f * (float)sd, ry - 6, -20, 0, 0, 1, 0, 0, pg_rgb(235, 60, 70) }, b = { x + 44.0f * (float)sd, ry - 44, -20, 0, 0, 1, 1, 1, pg_rgb(235, 60, 70) };
                PG_Vertex c = { x + 19.0f * (float)sd, ry - 40, -20, 0, 0, 1, 0, 1, pg_rgb(200, 40, 50) };
                pg3d_tri(t_steel, &a, &b, &c, PG3D_UNLIT | PG3D_TWOSIDED);
            }
        }
        if (m->d == 1) {
            float fl = 0.8f + 0.2f * sinf(tm * 17.0f);
            glow(x, ry - 62, 20, 70 * fl, 140 * fl, pg_rgb(255, 160, 50), 0.9f);
            glow(x, ry - 52, 24, 34, 70, pg_rgb(255, 255, 220), 0.9f);
        }
        if (m->d == 2) {
            dmesh(m_dome, art_mach(1), x, ry + 128, -18, 0, 62, 42, 20, pg_rgb(255, 240, 200), 0);
            for (int sd = -1; sd <= 1; sd += 2) {
                PG_Vertex a = { x + 60.0f * (float)sd, ry + 118, -18, 0, 0, 1, 0, 0, pg_rgb(235, 235, 245) }, b = { x + 1.2f, ry + 50, -18, 0, 0, 1, 1, 0, pg_rgb(235, 235, 245) };
                PG_Vertex c = { x - 1.2f, ry + 50, -18, 0, 0, 1, 1, 1, pg_rgb(235, 235, 245) };
                pg3d_tri(pg3d_white(), &a, &b, &c, PG3D_UNLIT | PG3D_TWOSIDED);
            }
        }
        glow(x, y + 20, -40, 240, 300, pg_rgb(255, 120, 80), 0.16f + 0.3f * m->glow);
        if (m->d == 0) draw_halo(m, tm, y + 8, 200);
        break;
    }
    case M_BUTTON: {
        float dn = 9.0f * m->t, on = rev_t > 0 ? 1.0f : 0.0f;
        glow(x, y, -40, 280, 280, pg_rgb(255, 80, 70), 0.14f + 0.3f * on);
        dmesh(m_bbox, t_beam, x, y, -22, 0, 82, 82, 12, pg_rgb(150, 160, 190), 0);
        dcylz(m_cyl16, t_steel, x, y, -10, 60, 8, WHITE, 0);
        dcylz(m_cyl16, art_mach(1), x, y, 2 - dn, 47, 12, pg_rgb(255, (uint8_t)(210 + 45 * on), (uint8_t)(210 + 45 * on)), 0);
        PG_M4 tm4 = pg_m4_mul(pg_m4_translate(x, y, 15 - dn), pg_m4_scale(46, 46, 1));
        pg3d_mesh(m_quad, art_mach(1), &tm4, WHITE, PG3D_UNLIT);
        for (int k = 0; k < 6; k++) {                                          /* two little arrows: conveyors turn around */
            float a = (float)k * PG_TAU / 6.0f + tm * (on ? 2.0f : 0.4f);
            glow(x + cosf(a) * 70, y + sinf(a) * 70, 10, 16, 16, pg_rgb(255, 230, 120), 0.5f * (0.3f + on));
        }
        draw_halo(m, tm, y, 190);
        break;
    }
    case M_DRUM: {
        float sq = 1.0f - 0.18f * clampf(m->t * 1.4f, 0, 1);
        glow(x, y, -40, 300, 300, pg_rgb(255, 200, 80), 0.14f + 0.35f * m->glow);
        dcylz(m_cyl16, art_mach(3), x, y, -22, 62, 24, WHITE, 0);
        dcylz(m_cyl16, art_mach(2), x, y, -4 - (1.0f - sq) * 8.0f, 54, 4, WHITE, 0);
        PG_M4 sk = pg_m4_mul(pg_m4_translate(x, y, 2 - (1.0f - sq) * 8.0f), pg_m4_scale(54, 54, 1));
        pg3d_mesh(m_quad, art_mach(2), &sk, WHITE, PG3D_UNLIT);
        for (int k = 0; k < 8; k++) { float a = (float)k * PG_TAU / 8.0f; dmesh(m_box, t_steel, x + cosf(a) * 60, y + sinf(a) * 60, 4, a, 5, 3, 5, WHITE, 0); }
        draw_halo(m, tm, y, 200);
        break;
    }
    case M_PUMP: {
        float sq = 1.0f - 0.18f * clampf(m->t, 0, 1) * (0.5f + 0.5f * sinf(tm * 24.0f));
        glow(x, y, -40, 300, 300, pg_rgb(255, 120, 200), 0.14f + 0.3f * m->glow);
        dcylv(m_cyl16, t_tank, x, y, -22, 46, 52 * sq, WHITE, 0);
        dmesh(m_dome, t_steel, x, y + 52 * sq, -22, 0, 46, 22, 46, pg_rgb(200, 210, 230), 0);
        dmesh(m_bbox, t_beam, x, y - 58, -22, 0, 56, 8, 30, WHITE, 0);
        dcylv(m_cyl, t_steel, x + 38, y + 80, -22, 9, 32, pg_rgb(200, 210, 230), 0);               /* hose and nozzle */
        dcylx(t_steel, x + 52, y + 110, -22, 11, 14, pg_rgb(255, 120, 190), 0);
        PG_M4 hm = pg_m4_mul(pg_m4_translate(x, y + 76, -10), pg_m4_mul(pg_m4_rot_z(-0.4f + 0.2f * sinf(tm * 3.0f)), pg_m4_scale(5, 28, 5)));
        pg3d_mesh(m_box, t_steel, &hm, pg_rgb(220, 60, 80), 0);
        draw_halo(m, tm, y, 190);
        break;
    }
    default: break;
    }
}

void world_draw_front(float tm, int lod)
{
    (void)lod;
    for (int i = 0; i < nmach; i++) {
        const Mach *m = &mach[i];
        if (!m->alive || m->type == M_BELT) continue;
        float r = m->type == M_LIFT ? 500 : m->type == M_WHEEL ? 140 : m->type == M_SEESAW ? 150 : m->type == M_GATE ? 160 : 150;
        float cy = m->type == M_LIFT ? 400 : m->y;
        if (!vis(m->x - r, m->x + r, cy - r, cy + r + (m->type == M_VENT ? m->h : 0) + (m->type == M_ROCKET ? 330 : 0), 60)) continue;
        draw_machine(m, tm, i);
    }
}

/* ---- tiny pictorial minimap */
void world_minimap(SDL_Renderer *r, float x, float y, float w, float h)
{
    pg_rect(r, x + w * 0.5f, y + h * 0.5f, w + 8, h + 8, 0, pg_rgba(8, 14, 28, 200));
    float cw = w / 3.0f, ch = h / 2.0f;
    for (int lv = 0; lv < 2; lv++)
        for (int zc = 0; zc < 3; zc++) {
            PG_Color c = col_of(zone_acc[lv][zc]);
            pg_rect(r, x + cw * ((float)zc + 0.5f), y + ch * ((float)(1 - lv) + 0.5f), cw - 3, ch - 3, 0, pg_rgba((uint8_t)(c.r * 0.45f), (uint8_t)(c.g * 0.45f), (uint8_t)(c.b * 0.45f), 255));
        }
    float sx = w / WORLD_W, sy = h / (WORLD_H + 110);
    for (int i = 0; i < n_fixed_mach; i++)
        if (mach[i].hr > 0) pg_disc(r, x + mach[i].x * sx, y + (WORLD_H + 20 - mach[i].y) * sy, 2.6f, pg_rgb(255, 255, 255));
    int n = 0;
    for (int i = 0; i < pg_world_capacity(W) && n < 150; i++) {
        const PG_Body *b = pg_world_body(W, i);
        if (!b->alive || b->inv_mass == 0) continue;
        int k = kind_of(b);
        if (k != K_BALL && k != K_BLOCK && k != K_BALLOON) continue;
        n++;
        pg_rect(r, x + b->x * sx, y + (WORLD_H + 20 - b->y) * sy, 2.4f, 2.4f, 0, k == K_BALL && meta[i].origin == O_MACHINE ? pg_rgb(255, 235, 140) : pg_rgb(150, 235, 255));
    }
    float vx0 = x + (view_x - 480) * sx, vx1 = x + (view_x + 480) * sx, vy0 = y + (WORLD_H + 20 - (view_y + 270)) * sy, vy1 = y + (WORLD_H + 20 - (view_y - 170)) * sy;
    pg_line(r, vx0, vy0, vx1, vy0, 1.6f, pg_rgb(255, 255, 255)); pg_line(r, vx0, vy1, vx1, vy1, 1.6f, pg_rgb(255, 255, 255));
    pg_line(r, vx0, vy0, vx0, vy1, 1.6f, pg_rgb(255, 255, 255)); pg_line(r, vx1, vy0, vx1, vy1, 1.6f, pg_rgb(255, 255, 255));
}

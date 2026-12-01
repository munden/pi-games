/* levels.c - the three stages as plain tables (camera stops + target timelines), and their scenery.
 * To add a level: write a StopDef[] with TargetDef[] per stop, add a LevelDef, add a theme case in level_build()
 * (and a backdrop in main.c) - nothing else in the game needs to change. */
#include "game.h"
#include <stdint.h>

/* helpers for the tables:  BRD board, BOT bot, DRN drone.  t = seconds after arriving at the stop */
#define BRD(t, dx, dd, cov, life)            { t, K_BOARD, cov, 0, 0, dx, 0, dd, 0, life, 0 }
#define BRV(t, dx, dd, cov, life, vx)        { t, K_BOARD, cov, 0, 0, dx, 0, dd, vx, life, 0 }
#define BOT(t, dx, dd, cov, wind, tint)      { t, K_BOT, cov, tint, 0, dx, 0, dd, 0, 0, wind }
#define DRN(t, dx, dy, dd, vx, wind, tint)   { t, K_DRONE, 0, tint, 0, dx, dy, dd, vx, 6, wind }
#define STOPS(a) (a), (int)(sizeof(a) / sizeof((a)[0]))

/* ------------------------------------------------------------------ stage 1: harbour at sunset */
static const TargetDef h0[] = {
    BRD(0.4, -20, 450, COV_BOX, 6.5f), BRD(0.9, -200, 340, COV_CRATE, 6.5f), BRD(1.5, 170, 380, COV_BARREL, 6.5f),
    BRD(3.4, -300, 430, COV_BARREL, 6), BRD(4.2, 290, 440, COV_CRATE, 6) };
static const TargetDef h1[] = {
    BRD(0.5, -260, 360, COV_CRATE, 5), BOT(1.0, 170, 330, COV_BOX, 2.6f, 0), BRV(2.0, -40, 460, COV_BARREL, 5, 40),
    BOT(3.0, -230, 420, COV_CRATE, 2.4f, 1), BRD(3.8, 260, 430, COV_CRATE, 5), BOT(4.8, 40, 500, COV_BARREL, 2.2f, 2), BRD(5.4, -300, 360, COV_BOX, 4) };
static const TargetDef h2[] = {
    DRN(0.4, -320, 230, 400, 45, 2.6f, 1), BOT(0.9, 150, 340, COV_BARREL, 2.5f, 0), BRD(1.8, -170, 420, COV_CRATE, 5),
    DRN(2.6, 330, 260, 420, -45, 2.4f, 2), BOT(3.4, -250, 360, COV_BOX, 2.2f, 3), BRD(4.2, 60, 470, COV_CRATE, 4.5f),
    BOT(5.0, 250, 440, COV_BOX, 2.2f, 4), BRD(5.8, -60, 330, COV_BARREL, 4) };
static const TargetDef h3[] = {
    BOT(0.4, -260, 360, COV_BOX, 2.2f, 0), BOT(0.8, 240, 380, COV_CRATE, 2.3f, 1), DRN(1.6, 0, 250, 450, 60, 2.2f, 2),
    BRD(2.2, -120, 330, COV_BARREL, 4), BOT(3.0, 120, 470, COV_BARREL, 2.0f, 3), DRN(3.6, -340, 210, 380, 50, 2.2f, 4),
    BRD(4.4, 300, 360, COV_BOX, 4), BOT(5.2, -30, 520, COV_BOX, 2.0f, 0), BOT(6.0, -300, 450, COV_CRATE, 2.0f, 1) };
static const TargetDef h4[] = {
    BOT(0.4, -300, 380, COV_CRATE, 2.3f, 0), BOT(0.7, 0, 430, COV_BOX, 2.3f, 1), BOT(1.0, 300, 380, COV_BARREL, 2.3f, 2),
    DRN(2.0, -340, 240, 420, 50, 2.0f, 3), DRN(2.4, 340, 260, 420, -50, 2.0f, 4), BRD(3.2, -150, 330, COV_BARREL, 4),
    BRD(3.2, 150, 330, COV_CRATE, 4), BOT(4.2, -200, 500, COV_BOX, 2.0f, 0), BOT(4.6, 200, 500, COV_BOX, 2.0f, 1),
    DRN(5.4, 0, 280, 460, 80, 2.0f, 2), BOT(6.2, 0, 350, COV_BARREL, 1.9f, 3) };
static const StopDef stops1[] = {
    { 0, 0, 0.00f, 0.06f, 1.6f, 10.5f, STOPS(h0), 0 },
    { 70, -650, 0.20f, 0.06f, 2.4f, 10.5f, STOPS(h1), 0 },
    { -60, -1300, -0.22f, 0.06f, 2.4f, 10.5f, STOPS(h2), 0 },
    { 40, -1950, 0.14f, 0.06f, 2.4f, 10.5f, STOPS(h3), 0 },
    { 0, -2600, -0.06f, 0.06f, 2.4f, 12, STOPS(h4), 0 } };

/* ------------------------------------------------------------------ stage 2: neon rooftops */
static const TargetDef r0[] = {
    BOT(0.5, -220, 350, COV_VENT, 2.4f, 0), BRD(1.2, 200, 380, COV_BARRIER, 5), BRV(2.0, 0, 450, COV_BOX, 5, -45),
    BOT(3.0, 280, 400, COV_BARRIER, 2.2f, 1), BRD(3.8, -300, 430, COV_VENT, 5), DRN(4.4, 0, 240, 430, 50, 2.4f, 2), BRD(5.2, 120, 330, COV_BOX, 4) };
static const TargetDef r1[] = {
    DRN(0.4, -330, 240, 400, 55, 2.2f, 1), DRN(0.8, 330, 220, 400, -55, 2.2f, 2), BOT(1.4, 0, 400, COV_VENT, 2.2f, 3),
    BRD(2.2, -200, 340, COV_BARRIER, 4.5f), BRD(2.6, 200, 340, COV_BOX, 4.5f), BOT(3.4, -280, 470, COV_BOX, 2.0f, 4),
    BOT(4.0, 280, 470, COV_VENT, 2.0f, 0), DRN(4.8, 0, 270, 450, 70, 2.0f, 1), BOT(5.6, 0, 520, COV_BARRIER, 1.9f, 2) };
static const TargetDef r2[] = {
    BOT(0.4, -300, 380, COV_BARRIER, 2.0f, 0), BOT(0.7, 300, 380, COV_VENT, 2.0f, 1), BRV(1.4, -100, 460, COV_BOX, 5, 50),
    DRN(2.0, -340, 230, 400, 60, 2.0f, 2), DRN(2.4, 340, 250, 400, -60, 2.0f, 3), BOT(3.2, 0, 350, COV_BARRIER, 1.9f, 4),
    BRD(3.8, -220, 330, COV_VENT, 4), BRD(3.8, 220, 330, COV_BOX, 4), BOT(4.8, -150, 500, COV_VENT, 1.9f, 0), BOT(5.2, 150, 500, COV_BARRIER, 1.9f, 1),
    DRN(6.0, 0, 290, 470, 90, 1.9f, 2) };
static const TargetDef r3[] = {
    DRN(0.3, -340, 240, 380, 60, 1.9f, 0), DRN(0.6, 0, 280, 440, 60, 1.9f, 1), DRN(0.9, 340, 230, 380, -60, 1.9f, 2),
    BOT(1.8, -250, 360, COV_VENT, 1.9f, 3), BOT(2.2, 250, 360, COV_BOX, 1.9f, 4), BRD(2.8, 0, 340, COV_BARRIER, 3.5f),
    BOT(3.6, -120, 480, COV_BARRIER, 1.8f, 0), BOT(4.0, 120, 480, COV_VENT, 1.8f, 1), DRN(4.8, 0, 220, 360, 100, 1.8f, 2),
    BOT(5.6, -300, 430, COV_BOX, 1.8f, 3), BOT(6.0, 300, 430, COV_BOX, 1.8f, 4) };
static const TargetDef r4[] = {
    BOT(0.3, -330, 400, COV_VENT, 1.9f, 0), BOT(0.6, -110, 340, COV_BARRIER, 1.9f, 1), BOT(0.9, 110, 340, COV_BARRIER, 1.9f, 2), BOT(1.2, 330, 400, COV_VENT, 1.9f, 3),
    DRN(2.2, -300, 240, 430, 70, 1.8f, 4), DRN(2.6, 300, 260, 430, -70, 1.8f, 0), BRD(3.4, 0, 450, COV_BOX, 4),
    BOT(4.2, -220, 500, COV_BOX, 1.8f, 1), BOT(4.5, 220, 500, COV_BOX, 1.8f, 2), DRN(5.4, 0, 250, 400, 90, 1.8f, 3), DRN(5.8, 0, 300, 480, -90, 1.8f, 4),
    BOT(6.6, 0, 360, COV_VENT, 1.8f, 0) };
static const StopDef stops2[] = {
    { 0, 0, 0.00f, 0.06f, 2.0f, 9.5f, STOPS(r0), 0 },
    { -80, -650, -0.20f, 0.06f, 2.4f, 9.5f, STOPS(r1), 0 },
    { 70, -1300, 0.22f, 0.06f, 2.4f, 9.5f, STOPS(r2), 0 },
    { -40, -1950, -0.14f, 0.06f, 2.4f, 9.5f, STOPS(r3), 0 },
    { 0, -2600, 0.08f, 0.06f, 2.4f, 12, STOPS(r4), 0 } };

/* ------------------------------------------------------------------ stage 3: robot lab and the big machine */
static const TargetDef l0[] = {
    BOT(0.4, -250, 360, COV_CONSOLE, 2.0f, 0), BOT(0.8, 250, 360, COV_CONSOLE, 2.0f, 1), BRD(1.6, 0, 440, COV_BARREL, 4.5f),
    DRN(2.4, -330, 230, 400, 60, 2.0f, 2), BOT(3.2, 0, 350, COV_BARRIER, 1.9f, 3), DRN(3.8, 330, 250, 420, -60, 1.9f, 4),
    BRD(4.6, -250, 430, COV_BARREL, 4), BOT(5.4, 250, 440, COV_CONSOLE, 1.9f, 0) };
static const TargetDef l1[] = {
    BRV(0.4, -300, 400, COV_CONSOLE, 5, 50), BOT(0.8, -100, 340, COV_BARREL, 1.9f, 1), BOT(1.2, 120, 340, COV_BARRIER, 1.9f, 2),
    DRN(2.0, 0, 260, 450, 70, 1.9f, 3), BOT(2.8, 300, 400, COV_CONSOLE, 1.8f, 4), BOT(3.2, -300, 400, COV_CONSOLE, 1.8f, 0),
    DRN(4.0, -340, 220, 380, 60, 1.8f, 1), DRN(4.4, 340, 250, 380, -60, 1.8f, 2), BOT(5.2, 0, 500, COV_BARREL, 1.8f, 3), BRD(5.8, 200, 340, COV_BARRIER, 3.5f) };
static const TargetDef l2[] = {
    DRN(0.3, -330, 240, 400, 70, 1.8f, 0), DRN(0.6, 330, 240, 400, -70, 1.8f, 1), BOT(1.4, -200, 350, COV_BARREL, 1.8f, 2), BOT(1.7, 200, 350, COV_BARREL, 1.8f, 3),
    BOT(2.6, 0, 480, COV_CONSOLE, 1.7f, 4), BRD(3.2, -320, 420, COV_BARRIER, 3.5f), BRD(3.2, 320, 420, COV_BARRIER, 3.5f),
    DRN(4.0, 0, 230, 360, 100, 1.7f, 0), BOT(4.8, -240, 500, COV_CONSOLE, 1.7f, 1), BOT(5.1, 240, 500, COV_CONSOLE, 1.7f, 2), BOT(6.0, 0, 340, COV_BARREL, 1.7f, 3) };
static const TargetDef l3[] = {
    BOT(0.3, -320, 400, COV_CONSOLE, 1.8f, 0), BOT(0.6, -110, 340, COV_BARREL, 1.8f, 1), BOT(0.9, 110, 340, COV_BARREL, 1.8f, 2), BOT(1.2, 320, 400, COV_CONSOLE, 1.8f, 3),
    DRN(2.0, -300, 240, 430, 80, 1.7f, 4), DRN(2.3, 0, 280, 480, 80, 1.7f, 0), DRN(2.6, 300, 250, 430, -80, 1.7f, 1),
    BOT(3.6, -200, 500, COV_BARRIER, 1.7f, 2), BOT(3.9, 200, 500, COV_BARRIER, 1.7f, 3), DRN(4.8, 0, 220, 360, 110, 1.6f, 4),
    BOT(5.4, -300, 380, COV_CONSOLE, 1.6f, 0), BOT(5.7, 300, 380, COV_CONSOLE, 1.6f, 1) };
static const TargetDef l4[] = {            /* the finale: helpers join in while the machine's three weak points open one by one */
    DRN(6.0, -330, 240, 380, 60, 2.4f, 0), DRN(16.0, 330, 240, 380, -60, 2.4f, 1), DRN(26.0, 0, 270, 400, 70, 2.4f, 2) };
static const StopDef stops3[] = {
    { 0, 0, 0.00f, 0.06f, 2.0f, 9.5f, STOPS(l0), 0 },
    { 60, -600, 0.20f, 0.06f, 2.4f, 9.5f, STOPS(l1), 0 },
    { -60, -1200, -0.22f, 0.06f, 2.4f, 9.5f, STOPS(l2), 0 },
    { 30, -1800, 0.12f, 0.06f, 2.4f, 9.5f, STOPS(l3), 0 },
    { 0, -2450, 0.00f, -0.03f, 2.8f, 100, STOPS(l4), 1 } };

const LevelDef LEVELS[LEVEL_COUNT] = {
    { "Harbour", TH_HARBOUR, { 52, 44, 112, 255 }, { 255, 150, 84, 255 }, { 226, 132, 98, 255 }, 650, 2300,
      { 0.45f, 0.7f, 0.55f }, { 255, 214, 170, 255 }, { 150, 140, 190, 255 }, { 120, 96, 90, 255 }, STOPS(stops1) },
    { "Rooftops", TH_ROOF, { 14, 12, 46, 255 }, { 190, 66, 150, 255 }, { 70, 38, 104, 255 }, 600, 2100,
      { 0.4f, 0.75f, 0.5f }, { 214, 196, 255, 255 }, { 120, 120, 200, 255 }, { 70, 56, 100, 255 }, STOPS(stops2) },
    { "Lab", TH_LAB, { 18, 30, 44, 255 }, { 28, 60, 76, 255 }, { 22, 52, 66, 255 }, 700, 2400,
      { 0.3f, 0.8f, 0.55f }, { 236, 244, 240, 255 }, { 150, 176, 190, 255 }, { 70, 90, 98, 255 }, STOPS(stops3) },
};

/* ------------------------------------------------------------------ scenery */
static uint32_t rs;
static float rnd(void) { rs = rs * 1664525u + 1013904223u; return (float)((rs >> 8) & 0xFFFF) / 65536.0f; }
static float rr(float a, float b) { return a + (b - a) * rnd(); }

/* is (x,z) inside a camera's playfield (the fan in front of each stop) or on the way between stops? keep scenery out of it */
static int blocked(const LevelDef *L, float x, float z, float r)
{
    for (int i = 0; i < L->nstops; i++) {
        const StopDef *s = &L->stops[i];
        float fx = sinf(s->yaw), fz = -cosf(s->yaw), rx = cosf(s->yaw), rz = sinf(s->yaw);
        float dx = x - s->ex, dz = z - s->ez;
        float d = dx * fx + dz * fz, l = dx * rx + dz * rz;
        if (d > -260 && d < 720 && fabsf(l) < 250 + 0.55f * (d > 0 ? d : 0) + r) return 1;
        if (i + 1 < L->nstops) {
            const StopDef *n = &L->stops[i + 1];
            float sx = n->ex - s->ex, sz = n->ez - s->ez, len2 = sx * sx + sz * sz;
            float t = ((x - s->ex) * sx + (z - s->ez) * sz) / len2; t = t < 0 ? 0 : t > 1 ? 1 : t;
            float px = s->ex + sx * t - x, pz = s->ez + sz * t - z;
            if (px * px + pz * pz < (330 + r) * (330 + r)) return 1;
        }
    }
    return 0;
}

static Prop *addp(Scene *s, int m, int t, float x, float y, float z, float yaw, float sx, float sy, float sz, PG_Color tint, unsigned fl)
{
    if (s->nprops >= MAX_PROPS) return NULL;
    Prop *p = &s->props[s->nprops++];
    p->mesh = (uint8_t)m; p->tex = (uint8_t)t; p->flags = (uint16_t)fl; p->x = x; p->y = y; p->z = z; p->yaw = yaw;
    p->sx = sx; p->sy = sy; p->sz = sz; p->tint = tint;
    p->radius = 0.5f * sqrtf(sx * sx + sy * sy + sz * sz);
    return p;
}
static void addc(Scene *s, int m, int t, float x, float y, float z, float yaw, float scale, PG_Color tint, float radius)
{
    Prop *p = addp(s, m, t, x, y, z, yaw, scale, scale, scale, tint, 0);
    if (p) p->radius = radius * scale;
}
static void glow(Scene *s, float x, float y, float z, float size, PG_Color c, float pulse)
{
    if (s->nglows >= MAX_GLOWS) return;
    s->glows[s->nglows++] = (Glow){ x, y, z, size, c, pulse };
}
static PG_Color cw(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }

static void floor_tiles(Scene *s, int tex, float x0, float x1, float z0, float z1, float y, float size, PG_Color tint, unsigned fl)
{
    for (float z = z0; z > z1; z -= size)
        for (float x = x0; x < x1; x += size)
            addp(s, M_FLOOR, tex, x + size * 0.5f, y, z - size * 0.5f, 0, size, 1, size, tint, PG3D_BG | fl);
}

static void build_harbour(Scene *s, const LevelDef *L)
{
    PG_Color white = cw(255, 255, 255);
    /* water first, then the quay on top (BG draws in submission order) */
    floor_tiles(s, TX_WATER, -2600, 2600, 1200, -3800, -55, 400, cw(200, 190, 230), 0);
    floor_tiles(s, TX_PLANK, -900, 900, 1160, -3420, 0, 260, white, 0);
    for (float z = 1100; z > -3500; z -= 520) {                    /* quay walls */
        addp(s, M_QUAD, TX_METAL, -900, -27, z - 260, 1.5708f, 520, 56, 1, cw(90, 100, 130), PG3D_BG);
        addp(s, M_QUAD, TX_METAL, 900, -27, z - 260, -1.5708f, 520, 56, 1, cw(90, 100, 130), PG3D_BG);
    }
    static const PG_Color box_col[6] = { { 214, 62, 48, 255 }, { 52, 108, 214, 255 }, { 238, 150, 40, 255 }, { 60, 170, 110, 255 }, { 150, 70, 190, 255 }, { 230, 210, 80, 255 } };
    /* container stacks along both quays */
    for (int side = -1; side <= 1; side += 2)
        for (float z = 240; z > -3300; z -= rr(150, 250)) {
            float x = (float)side * rr(740, 830);
            if (blocked(L, x, z, 140)) continue;
            int hgt = 1 + (int)(rnd() * 2.6f);
            for (int k = 0; k < hgt; k++) addp(s, M_BOX, TX_CONTAINER, x + rr(-6, 6), 52 + (float)k * 104, z, rr(-0.04f, 0.04f), 100, 100, 240, box_col[(int)(rnd() * 6) % 6], 0);
        }
    /* warehouses further out */
    for (int side = -1; side <= 1; side += 2)
        for (float z = -250; z > -3200; z -= 700)
            if (!blocked(L, (float)side * 1000, z, 200)) addp(s, M_BOX, TX_WAREHOUSE, (float)side * (920 + 20), 130, z, 0, 120, 260, 520, cw(235, 215, 200), 0);
    /* cranes on the far quay and ship stacks across the water */
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < 4; i++) addc(s, M_CRANE, TX_CRANE, (float)side * 1080, 0, -300 - (float)i * 850, side * 1.5708f, 1.5f, white, 520);
        for (float z = 100; z > -3600; z -= 330) {
            addp(s, M_BOX, TX_METAL, (float)side * 1500, -10, z, 0, 220, 110, 300, cw(60, 70, 110), 0);
            for (int k = 0; k < 2; k++) if (rnd() > 0.2f) addp(s, M_BOX, TX_CONTAINER, (float)side * 1500 + rr(-30, 30), 95 + (float)k * 104, z + rr(-40, 40), 0, 100, 100, 240, box_col[(int)(rnd() * 6) % 6], 0);
        }
    }
    /* lamps, bollards, barrels, crates at the quay edge */
    for (int side = -1; side <= 1; side += 2) {
        for (float z = 200; z > -3300; z -= 330) {
            float x = (float)side * 700;
            if (!blocked(L, x, z, 40)) { addc(s, M_LAMP, TX_METAL, x, 0, z, side > 0 ? 3.14159f : 0, 1.0f, cw(150, 160, 190), 250); glow(s, x - (float)side * 40, 216, z, 150, cw(255, 210, 130), 0.0f); }
        }
        for (float z = 100; z > -3300; z -= 140) {
            float x = (float)side * 878;
            if (!blocked(L, x, z, 30)) addp(s, M_CYL10, TX_METAL, x, 18, z, 0, 22, 36, 22, cw(120, 130, 160), 0);
        }
        for (float z = 20; z > -3200; z -= rr(280, 460)) {
            float x = (float)side * rr(600, 690);
            if (blocked(L, x, z, 70)) continue;
            if (rnd() > 0.5f) addp(s, M_BOX, TX_CRATE, x, 35, z, rr(0, 3), 70, 70, 70, white, 0);
            else addp(s, M_CYL, TX_BARREL, x, 38, z, 0, 62, 76, 62, white, 0);
        }
    }
}

static void build_roof(Scene *s, const LevelDef *L)
{
    PG_Color white = cw(255, 255, 255);
    /* distant city: tall towers around the roof, below the roof line there is only dark */
    addp(s, M_FLOOR, TX_METAL, 0, -700, -1700, 0, 6000, 1, 6000, cw(30, 14, 60), PG3D_BG);
    for (int side = -1; side <= 1; side += 2)
        for (float z = 500; z > -4200; z -= rr(260, 420)) {
            float h = rr(700, 1900), w = rr(240, 380);
            addp(s, M_BOX, TX_BLDG, (float)side * rr(1250, 1900), -700 + h * 0.5f, z, 0, w, h, rr(240, 360), cw((int)rr(170, 255), (int)rr(170, 255), 255), PG3D_BG);
        }
    for (int i = -3; i <= 3; i++) addp(s, M_BOX, TX_BLDG, (float)i * 480, -700 + rr(500, 1100), -3900 - rr(0, 300), 0, 440, rr(1000, 2200), 300, cw((int)rr(170, 255), (int)rr(170, 255), 255), PG3D_BG);
    floor_tiles(s, TX_ROOF, -800, 800, 1160, -3420, 0, 260, white, 0);
    for (float z = 1100; z > -3450; z -= 260) {                     /* parapets */
        addp(s, M_BOX, TX_BARRIER, -815, 32, z - 130, 0, 36, 64, 262, cw(150, 140, 190), 0);
        addp(s, M_BOX, TX_BARRIER, 815, 32, z - 130, 0, 36, 64, 262, cw(150, 140, 190), 0);
    }
    for (int side = -1; side <= 1; side += 2) {
        /* rooftop clutter: air units, tanks, billboards, masts, skylights */
        for (float z = 250; z > -3300; z -= rr(230, 400)) {
            float x = (float)side * rr(640, 760);
            if (blocked(L, x, z, 110)) continue;
            float k = rnd();
            if (k < 0.34f) { addp(s, M_BOX, TX_VENT, x, 50, z, 0, 120, 100, 100, white, 0); addp(s, M_CYL, TX_VENT, x, 108, z, 0, 80, 14, 80, white, 0); }
            else if (k < 0.62f) { addc(s, M_TANKLEG, TX_METAL, x, 0, z, 0, 1.0f, cw(150, 150, 170), 150); addp(s, M_CYL, TX_TANK, x, 160, z, 0, 100, 100, 100, white, 0); addp(s, M_CONE, TX_METAL, x, 228, z, 0, 108, 36, 108, cw(150, 150, 170), 0); }
            else if (k < 0.82f) { addc(s, M_BILLPOST, TX_METAL, x, 0, z, side > 0 ? 1.4f : -1.4f, 1.0f, cw(150, 150, 170), 260); addp(s, M_QUAD, TX_BILL, x, 215, z + 3, side > 0 ? 1.4f : -1.4f, 220, 130, 1, cw(255, 255, 255), PG3D_TWOSIDED | PG3D_NOFOG); glow(s, x, 215, z, 340, cw(255, 90, 220), 1.0f); }
            else { addc(s, M_MAST, TX_METAL, x, 0, z, 0, 1.1f, cw(150, 150, 170), 330); glow(s, x, 330, z, 80, cw(255, 40, 40), 2.0f); }
        }
        for (float z = 100; z > -3300; z -= 180) {                 /* edge lights */
            float x = (float)side * 770;
            if (!blocked(L, x, z, 20)) { addp(s, M_BOX, TX_METAL, x, 8, z, 0, 18, 16, 18, cw(110, 110, 150), 0); glow(s, x, 22, z, 70, side > 0 ? cw(80, 230, 255) : cw(255, 90, 220), 0.0f); }
        }
    }
}

static void build_lab(Scene *s, const LevelDef *L)
{
    PG_Color white = cw(255, 255, 255);
    const float hw = 780, ceil_y = 440, back = -3350;
    floor_tiles(s, TX_LABFLOOR, -hw, hw, 1160, back, 0, 260, white, 0);
    floor_tiles(s, TX_CEIL, -hw, hw, 1160, back, ceil_y, 260, cw(190, 200, 215), PG3D_TWOSIDED);
    for (float z = 1160; z > back; z -= 260) {
        addp(s, M_QUAD, TX_LABWALL, -hw, ceil_y * 0.5f, z - 130, 1.5708f, 260, ceil_y, 1, white, PG3D_BG);
        addp(s, M_QUAD, TX_LABWALL, hw, ceil_y * 0.5f, z - 130, -1.5708f, 260, ceil_y, 1, white, PG3D_BG);
    }
    for (float x = -hw; x < hw; x += 260) addp(s, M_QUAD, TX_LABWALL, x + 130, ceil_y * 0.5f, back, 0, 260, ceil_y, 1, cw(190, 205, 215), PG3D_BG);
    addp(s, M_QUAD, TX_DOOR, 0, 230, back + 3, 0, 560, 560, 1, white, 0);
    glow(s, 0, 230, back + 20, 520, cw(255, 90, 50), 1.0f);
    for (int side = -1; side <= 1; side += 2) {
        for (float z = 300; z < 340 && z > back; z -= 260) {
            for (int k = 0; k < 2; k++) addp(s, M_CYL10, TX_PIPE, (float)side * (hw - 38 - (float)k * 6), 330 + (float)k * 48, z - 130, 0, 26, 262, 26, white, 0);
        }
        for (float z = 200; z > back + 100; z -= rr(380, 520)) {                   /* glass tanks */
            float x = (float)side * (hw - 110);
            if (blocked(L, x, z, 80)) continue;
            addp(s, M_CYL, TX_METAL, x, 14, z, 0, 130, 28, 130, cw(150, 160, 180), 0);
            addp(s, M_CYL, TX_GLASS, x, 160, z, 0, 108, 260, 108, white, 0);
            addp(s, M_CYL, TX_METAL, x, 304, z, 0, 130, 24, 130, cw(150, 160, 180), 0);
            glow(s, x, 160, z + 60, 260, cw(60, 255, 170), 0.5f);
        }
        for (float z = 120; z > back + 100; z -= rr(260, 380)) {                   /* consoles and crates along the walls */
            float x = (float)side * rr(640, 700);
            if (blocked(L, x, z, 70)) continue;
            if (rnd() > 0.4f) addp(s, M_BOX, TX_CONSOLE, x, 45, z, side > 0 ? -1.5708f : 1.5708f, 90, 90, 160, white, 0);
            else addp(s, M_BOX, TX_METAL, x, 40, z, rr(0, 1.5f), 80, 80, 80, white, 0);
        }
    }
    for (float z = 100; z > back + 150; z -= 330) {                                 /* hanging arms from the ceiling */
        float x = rr(-420, 420);
        if (blocked(L, x, z, 60)) continue;
        addp(s, M_CYL10, TX_METAL, x, ceil_y - 40, z, 0, 22, 80, 22, white, 0);
        addp(s, M_BOX, TX_BOSS, x, ceil_y - 100, z, 0, 90, 36, 60, white, 0);
        glow(s, x, ceil_y - 128, z, 120, cw(255, 200, 90), 0.0f);
    }
    for (int i = 0; i < 4; i++) glow(s, (float)(i - 2) * 300 + 150, ceil_y - 10, -(float)i * 700 - 200, 420, cw(190, 235, 255), 0.0f);
}

void level_build(int lv, Scene *s)
{
    s->nprops = 0; s->nglows = 0;
    const LevelDef *L = &LEVELS[lv];
    rs = 0x1234567u + (uint32_t)lv * 7919u;
    switch (L->theme) {
    case TH_HARBOUR: build_harbour(s, L); break;
    case TH_ROOF: build_roof(s, L); break;
    default: build_lab(s, L); break;
    }
}

float level_eye_height(void) { return EYE_H; }

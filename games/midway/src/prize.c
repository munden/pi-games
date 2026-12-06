/* prize.c - cheers, the plush prize ceremony, the row of prizes hanging under the awning, and the save file. */
#include "core.h"
#include <string.h>

#define KINDS 6
#define SLOTS 7
#define RAIL_Y  230.0f          /* inside the booth, high: the top edge of the play view */
#define RAIL_Z  -72.0f
#define HS        0.78f          /* hanging prizes are a little smaller than the ceremony plush */
#define CORD      8.0f
#define BUSY_S    2.5f
#define SAVE_MAGIC 0x4D575031u        /* "MWP1" */

typedef struct { uint32_t magic, total; uint8_t kind[SLOTS]; uint8_t pad; } Save;

static PG_Mesh *g_hi[KINDS], *g_lo[KINDS], *g_rail;
static const float g_top[KINDS] = { 26, 38, 25, 24, 26, 20 };          /* head-top height above the model origin */

static PG_Vertex g_pv[4000];
static uint16_t  g_pi[12000];

/* ------------------------------------------------------------------ plush modelling */
static bool g_detail;
static void ell(MwiMB *b, PG_V3 c, float rx, float ry, float rz, float rot, int segs, int rings, PG_Color col)
{
    int base = b->nv;
    float cr = cosf(rot), sr = sinf(rot);
    for (int j = 0; j <= rings; j++) {
        float th = PG_PI * (float)j / (float)rings;
        for (int i = 0; i <= segs; i++) {
            float ph = -PG_PI + PG_TAU * (float)i / (float)segs;
            PG_V3 n0 = pg_v3(sinf(th) * sinf(ph), cosf(th), sinf(th) * cosf(ph));
            PG_V3 p = pg_v3(rx * n0.x, ry * n0.y, rz * n0.z);
            PG_V3 n = pg_v3_norm(pg_v3(n0.x / rx, n0.y / ry, n0.z / rz));
            PG_V3 pr = pg_v3(p.x * cr - p.y * sr + c.x, p.x * sr + p.y * cr + c.y, p.z + c.z);
            PG_V3 nr = pg_v3(n.x * cr - n.y * sr, n.x * sr + n.y * cr, n.z);
            mwi_mb_vert(b, pr, nr, (float)i / (float)segs, (float)j / (float)rings, col);
        }
    }
    for (int j = 0; j < rings; j++)
        for (int i = 0; i < segs; i++) {
            int a = base + j * (segs + 1) + i, c2 = a + 1, d = a + segs + 1, e = d + 1;
            mwi_mb_tri(b, a, d, e); mwi_mb_tri(b, a, e, c2);
        }
}
#define BIG(x, y, z, rx, ry, rz, rot, col) ell(&b, pg_v3(x, y, z), rx, ry, rz, rot, g_detail ? 12 : 10, g_detail ? 8 : 6, col)
#define SML(x, y, z, rx, ry, rz, rot, col) ell(&b, pg_v3(x, y, z), rx, ry, rz, rot, g_detail ? 8 : 7, g_detail ? 6 : 4, col)

static PG_Mesh *build_plush(int kind, bool hi)
{
    g_detail = hi;
    MwiMB b; mwi_mb_begin(&b, g_pv, 4000, g_pi, 12000);
    const PG_Color dark = pg_rgb(26, 20, 24), W = pg_rgb(250, 248, 244);
    switch (kind) {
    case 0: {                                                                    /* bear */
        PG_Color f = pg_rgb(158, 96, 50), l = pg_rgb(228, 190, 138);
        BIG(0, -3, 0, 11.5f, 12, 9.5f, 0, f);  BIG(0, 13, 1.5f, 10.5f, 9.6f, 9.2f, 0, f);
        SML(-8, 21, 0, 4.4f, 4.4f, 3.2f, 0, f); SML(8, 21, 0, 4.4f, 4.4f, 3.2f, 0, f);
        SML(-8, 21, 1.6f, 2.6f, 2.6f, 2.0f, 0, l); SML(8, 21, 1.6f, 2.6f, 2.6f, 2.0f, 0, l);
        SML(0, -3, 8, 6.8f, 7.4f, 3.0f, 0, l);
        SML(0, 10.4f, 9.8f, 4.8f, 3.6f, 3.8f, 0, l); SML(0, 11.6f, 13, 1.9f, 1.4f, 1.2f, 0, dark);
        SML(-4.4f, 14.8f, 10.0f, 1.5f, 1.7f, 1.2f, 0, dark); SML(4.4f, 14.8f, 10.0f, 1.5f, 1.7f, 1.2f, 0, dark);
        SML(-12, -2, 2, 3.6f, 6.5f, 4.0f, 0.35f, f); SML(12, -2, 2, 3.6f, 6.5f, 4.0f, -0.35f, f);
        SML(-6, -14, 4, 4.2f, 3.4f, 5.2f, 0, f); SML(6, -14, 4, 4.2f, 3.4f, 5.2f, 0, f);
    } break;
    case 1: {                                                                    /* bunny */
        PG_Color f = pg_rgb(236, 230, 218), p = pg_rgb(224, 128, 150);
        BIG(0, -3, 0, 10.5f, 11.5f, 9.0f, 0, f); BIG(0, 12.5f, 1.5f, 9.4f, 9.0f, 8.6f, 0, f);
        SML(-4.6f, 28, 0, 3.3f, 11, 2.3f, 0.16f, f); SML(4.6f, 28, 0, 3.3f, 11, 2.3f, -0.16f, f);
        SML(-4.6f, 27.5f, 1.6f, 1.8f, 8.6f, 1.0f, 0.16f, p); SML(4.6f, 27.5f, 1.6f, 1.8f, 8.6f, 1.0f, -0.16f, p);
        SML(0, 9.6f, 9.4f, 4.2f, 3.2f, 3.2f, 0, f); SML(0, 10.8f, 12, 1.6f, 1.2f, 1.1f, 0, p);
        SML(-4.0f, 14.2f, 9.2f, 1.5f, 1.7f, 1.2f, 0, dark); SML(4.0f, 14.2f, 9.2f, 1.5f, 1.7f, 1.2f, 0, dark);
        SML(0, -5, -9.4f, 4.6f, 4.6f, 4.4f, 0, W);
        SML(-6, -14, 4, 4.0f, 3.2f, 5.6f, 0, f); SML(6, -14, 4, 4.0f, 3.2f, 5.6f, 0, f);
        SML(-11, -1, 2, 3.0f, 6.0f, 3.6f, 0.3f, f); SML(11, -1, 2, 3.0f, 6.0f, 3.6f, -0.3f, f);
    } break;
    case 2: {                                                                    /* frog */
        PG_Color f = pg_rgb(66, 168, 74), l = pg_rgb(220, 226, 130);
        BIG(0, -3, 0, 12, 11.5f, 9.5f, 0, f); BIG(0, 11, 2, 12.5f, 8.2f, 9.0f, 0, f);
        SML(0, -3, 8.6f, 7.4f, 7.6f, 3.0f, 0, l);
        SML(-6.6f, 19, 3, 4.0f, 3.8f, 4.0f, 0, f); SML(6.6f, 19, 3, 4.0f, 3.8f, 4.0f, 0, f);
        SML(-6.6f, 20.2f, 6.4f, 1.9f, 2.0f, 1.5f, 0, dark); SML(6.6f, 20.2f, 6.4f, 1.9f, 2.0f, 1.5f, 0, dark);
        SML(0, 8.0f, 10.3f, 7.0f, 0.9f, 1.0f, 0, pg_rgb(40, 90, 44));
        SML(-12, -4, 3, 3.2f, 6.5f, 3.6f, 0.4f, f); SML(12, -4, 3, 3.2f, 6.5f, 3.6f, -0.4f, f);
        SML(-8.5f, -14, 6, 5.2f, 2.4f, 6.2f, 0, f); SML(8.5f, -14, 6, 5.2f, 2.4f, 6.2f, 0, f);
    } break;
    case 3: {                                                                    /* duck */
        PG_Color y = pg_rgb(252, 200, 34), y2 = pg_rgb(236, 168, 24), o = pg_rgb(250, 118, 28);
        BIG(0, -3, -1, 11.5f, 11, 11.5f, 0, y); BIG(0, 14, 2, 9.2f, 9.0f, 9.0f, 0, y);
        SML(0, 11.2f, 11, 4.8f, 1.9f, 4.6f, 0, o);
        SML(-3.9f, 16.2f, 9.2f, 1.4f, 1.6f, 1.2f, 0, dark); SML(3.9f, 16.2f, 9.2f, 1.4f, 1.6f, 1.2f, 0, dark);
        SML(-11.5f, -2, -1, 2.8f, 7.5f, 6.0f, 0.3f, y2); SML(11.5f, -2, -1, 2.8f, 7.5f, 6.0f, -0.3f, y2);
        SML(0, -5, -13.5f, 3.4f, 4.0f, 4.6f, 0, y2);
        SML(-6, -14, 4, 4.6f, 2.2f, 6.0f, 0, o); SML(6, -14, 4, 4.6f, 2.2f, 6.0f, 0, o);
    } break;
    case 4: {                                                                    /* elephant */
        PG_Color f = pg_rgb(112, 138, 190), f2 = pg_rgb(92, 116, 168), p = pg_rgb(196, 146, 156);
        BIG(0, -3, 0, 11.5f, 12, 10, 0, f); BIG(0, 13, 1.5f, 10.2f, 9.6f, 9.2f, 0, f);
        SML(-13, 16, 0.5f, 8.2f, 8.8f, 2.0f, 0.22f, f2); SML(13, 16, 0.5f, 8.2f, 8.8f, 2.0f, -0.22f, f2);
        SML(-12.4f, 16, 2.0f, 5.6f, 6.4f, 1.0f, 0.22f, p); SML(12.4f, 16, 2.0f, 5.6f, 6.4f, 1.0f, -0.22f, p);
        SML(0, 8.4f, 10.0f, 3.6f, 3.6f, 3.6f, 0, f); SML(0, 5.0f, 12.0f, 3.2f, 3.2f, 3.2f, 0, f); SML(0, 2.0f, 12.8f, 2.9f, 2.9f, 2.9f, 0, f);
        SML(-4.8f, 15.2f, 9.2f, 1.5f, 1.7f, 1.2f, 0, dark); SML(4.8f, 15.2f, 9.2f, 1.5f, 1.7f, 1.2f, 0, dark);
        SML(-6, -14, 4, 4.4f, 3.6f, 5.4f, 0, f); SML(6, -14, 4, 4.4f, 3.6f, 5.4f, 0, f);
    } break;
    default: {                                                                   /* starfish */
        PG_Color f = pg_rgb(240, 94, 50), s = pg_rgb(255, 190, 120);
        BIG(0, 0, 0, 8.4f, 8.4f, 5.4f, 0, f);
        for (int k = 0; k < 5; k++) {
            float a = PG_PI * 0.5f + PG_TAU * (float)k / 5.0f, ca = cosf(a), sa = sinf(a);
            ell(&b, pg_v3(ca * 11.0f, sa * 11.0f, 0), 4.6f, 9.4f, 3.9f, a - PG_PI * 0.5f, g_detail ? 8 : 7, g_detail ? 6 : 4, f);
            SML(ca * 11.0f, sa * 11.0f, 3.4f, 1.1f, 1.1f, 1.0f, 0, s); SML(ca * 17.0f, sa * 17.0f, 2.6f, 1.0f, 1.0f, 0.9f, 0, s);
        }
        SML(-3.4f, 2.6f, 5.0f, 1.5f, 1.7f, 1.2f, 0, dark); SML(3.4f, 2.6f, 5.0f, 1.5f, 1.7f, 1.2f, 0, dark);
        SML(0, -1.4f, 5.2f, 2.4f, 0.8f, 0.8f, 0, pg_rgb(150, 40, 30));
    } break;
    }
    return mwi_mb_finish(&b);
}

/* ------------------------------------------------------------------ state */
typedef struct { int kind; float scale; float amp, ph; bool on; } Slot;
typedef struct { bool on; int kind, slot; float t; PG_V3 from; } Fly;
typedef struct { bool on; int kind, slot; float t, x; } Drop;

static Slot g_slot[SLOTS];
static Fly  g_fly[2];
static Drop g_drop[SLOTS];
static Save g_save;
static int  g_total;
static float g_busy, g_clock;
static uint64_t g_cheer_tick;
static int g_combo;

int  mw_prizes_won(void) { return g_total; }
bool mw_prize_busy(void) { return g_busy > 0; }

static float slot_x(int s) { return -120.0f + 40.0f * (float)s; }

static void persist(void)
{
    g_save.magic = SAVE_MAGIC; g_save.total = (uint32_t)g_total;
    for (int i = 0; i < SLOTS; i++) g_save.kind[i] = g_slot[i].on ? (uint8_t)g_slot[i].kind : 255;
    pg_save("prizes", &g_save, sizeof g_save);
}

void mwi_prize_init(void)
{
    for (int k = 0; k < KINDS; k++) { g_hi[k] = build_plush(k, true); g_lo[k] = build_plush(k, false); }
    g_rail = pg_mesh_bevel_box(140, 2.0f, 2.0f, 0.9f);
    memset(g_slot, 0, sizeof g_slot); memset(g_fly, 0, sizeof g_fly); memset(g_drop, 0, sizeof g_drop);
    g_total = 0; g_busy = 0; g_combo = 0; g_cheer_tick = 0;
    Save s;
    if (pg_load("prizes", &s, sizeof s) && s.magic == SAVE_MAGIC) {
        g_total = (int)s.total;
        for (int i = 0; i < SLOTS; i++)
            if (s.kind[i] < KINDS) { g_slot[i].on = true; g_slot[i].kind = s.kind[i]; g_slot[i].scale = 1.0f; g_slot[i].ph = (float)i * 1.7f; g_slot[i].amp = 0; }
    }
}

void mwi_prize_shutdown(void)
{
    for (int k = 0; k < KINDS; k++) { pg_mesh_free(g_hi[k]); pg_mesh_free(g_lo[k]); g_hi[k] = g_lo[k] = NULL; }
    pg_mesh_free(g_rail); g_rail = NULL;
}

/* ------------------------------------------------------------------ cheer and prize */
void mw_cheer(PG_V3 at)
{
    static const uint8_t pal[4][3] = { { 255, 214, 70 }, { 255, 140, 70 }, { 255, 90, 120 }, { 120, 220, 255 } };
    uint64_t now = pg_ticks();
    if (now - g_cheer_tick > 200) g_combo = 0;                       /* the chime climbs while cheers follow each other */
    g_cheer_tick = now;
    const uint8_t *c = pal[g_combo & 3];
    mw_fx_stars(at, 9, pg_rgb(c[0], c[1], c[2]));
    mw_fx_ring(at, 70, pg_rgb(255, 224, 140));
    int step = g_combo < 8 ? g_combo : 8;
    mwi_snd_after(0, 0, 2 + step, 0.5f);
    g_combo++;
}

static PG_V3 slot_origin(int slot, int kind, float sway)       /* where the plush origin hangs for this slot */
{
    float cs = cosf(sway), sn = sinf(sway), d = (CORD + g_top[kind]) * HS;
    return pg_v3(slot_x(slot) + sn * d, RAIL_Y - cs * d, RAIL_Z);
}

void mw_prize(PG_V3 at)
{
    mw_fx_confetti(at, 70);
    mw_fx_confetti(pg_v3(0, 236, -30), 46);
    mw_fx_stars(at, 12, pg_rgb(255, 214, 80));
    mw_fx_ring(at, 90, pg_rgb(255, 220, 130));
    mwi_snd_after(0, 3, 3, 0.42f); mwi_snd_after(7, 3, 5, 0.42f); mwi_snd_after(14, 3, 7, 0.42f);
    mwi_snd_after(22, 3, 8, 0.46f); mwi_snd_after(30, 3, 10, 0.5f); mwi_snd_after(30, 1, 0, 0.35f);
    int f = 0;
    if (g_fly[0].on) f = 1;
    g_fly[f].on = true; g_fly[f].kind = g_total % KINDS; g_fly[f].slot = g_total % SLOTS; g_fly[f].t = 0; g_fly[f].from = at;
    g_total++;
    g_busy = BUSY_S;
    g_combo = 0;
}

static void land(Fly *f)
{
    Slot *s = &g_slot[f->slot];
    s->on = true; s->kind = f->kind; s->scale = 1.0f; s->amp = 0.34f; s->ph = (float)f->slot * 1.7f;
    f->on = false;
    mwi_snd_after(0, 2, 0, 0.3f);
    persist();
}

static void start_drop(Fly *f)
{
    Slot *s = &g_slot[f->slot];
    if (!s->on) return;
    for (int i = 0; i < SLOTS; i++) if (!g_drop[i].on) { g_drop[i].on = true; g_drop[i].kind = s->kind; g_drop[i].slot = f->slot; g_drop[i].t = 0; g_drop[i].x = slot_x(f->slot); break; }
    s->on = false;
}

void mwi_prize_clear(void)
{
    for (int i = 0; i < 2; i++) if (g_fly[i].on) { start_drop(&g_fly[i]); land(&g_fly[i]); }
    g_busy = 0;
}

static float ease(float u) { u = u < 0 ? 0 : u > 1 ? 1 : u; return u * u * (3 - 2 * u); }

void mwi_prize_update(void)
{
    g_clock += PG_DT;
    if (g_busy > 0) g_busy -= PG_DT;
    for (int i = 0; i < 2; i++) {
        Fly *f = &g_fly[i];
        if (!f->on) continue;
        float before = f->t;
        f->t += PG_DT;
        if (before < 1.78f && f->t >= 1.78f) start_drop(f);
        if (f->t >= BUSY_S - 0.02f) land(f);
    }
    for (int i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if (s->on) s->amp *= 1.0f - 0.45f * PG_DT;
        if (g_drop[i].on) { g_drop[i].t += PG_DT; if (g_drop[i].t > 0.6f) g_drop[i].on = false; }
    }
}

/* ------------------------------------------------------------------ drawing */
static void cord(PG_V3 a, PG_V3 b)
{
    PG_Color c = pg_rgb(96, 62, 40);
    PG_V3 d = pg_v3(0.5f, 0, 0);
    PG_Vertex v[4] = { { a.x - d.x, a.y, a.z, 0, 0, 1, 0, 0, c }, { a.x + d.x, a.y, a.z, 0, 0, 1, 1, 0, c }, { b.x + d.x, b.y, b.z, 0, 0, 1, 1, 1, c }, { b.x - d.x, b.y, b.z, 0, 0, 1, 0, 1, c } };
    mw_tri(mwi_tex_flat(), &v[0], &v[1], &v[2], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    mw_tri(mwi_tex_flat(), &v[0], &v[2], &v[3], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
}

static void draw_hanging(int slot, int kind, float scale, float sway, float yaw_extra)
{
    scale *= HS;
    float d = CORD + g_top[kind];
    PG_V3 pivot = pg_v3(slot_x(slot), RAIL_Y, RAIL_Z);
    PG_M4 m = pg_m4_mul(pg_m4_translate(pivot.x, pivot.y, pivot.z),
              pg_m4_mul(pg_m4_rot_z(sway), pg_m4_mul(pg_m4_translate(0, -d * scale, 0), pg_m4_mul(pg_m4_rot_y(yaw_extra), pg_m4_scale(scale, scale, scale)))));
    mw_mesh(g_lo[kind], mw_tex(MW_TEX_FELT), &m, pg_rgb(255, 255, 255), 0);
    cord(pivot, pg_v3(pivot.x + sinf(sway) * CORD * scale, pivot.y - cosf(sway) * (CORD * scale), pivot.z));
}

void mwi_prize_draw_row(void)
{
    PG_M4 mr = pg_m4_translate(0, RAIL_Y + 1.0f, RAIL_Z);
    mw_mesh(g_rail, mw_tex(MW_TEX_WOOD_DARK), &mr, pg_rgb(255, 230, 210), 0);
    cord(pg_v3(-132, RAIL_Y, RAIL_Z), pg_v3(-132, MW_CEIL_Y, RAIL_Z - 1)); cord(pg_v3(132, RAIL_Y, RAIL_Z), pg_v3(132, MW_CEIL_Y, RAIL_Z - 1));
    for (int i = 0; i < SLOTS; i++) {
        const Slot *s = &g_slot[i];
        if (s->on) {
            float sway = s->amp * sinf(g_clock * 2.2f + s->ph) + 0.045f * sinf(g_clock * 1.1f + s->ph * 1.7f);
            draw_hanging(i, s->kind, s->scale, sway, 0.10f * sinf(g_clock * 0.6f + s->ph));
        }
        const Drop *dr = &g_drop[i];
        if (dr->on) {                                             /* the replaced prize swings off and shrinks away */
            float u = dr->t / 0.6f;
            float sc = HS * (1.0f - ease(u));
            PG_V3 o = slot_origin(dr->slot, dr->kind, 0.0f);
            PG_M4 m = pg_m4_mul(pg_m4_translate(o.x, o.y - 40.0f * u * u, o.z + 30.0f * u), pg_m4_mul(pg_m4_rot_z(u * 1.2f), pg_m4_scale(sc, sc, sc)));
            mw_mesh(g_lo[dr->kind], mw_tex(MW_TEX_FELT), &m, pg_rgb(255, 255, 255), 0);
        }
    }
}

void mwi_prize_draw_flying(void)
{
    for (int i = 0; i < 2; i++) {
        const Fly *f = &g_fly[i];
        if (!f->on) continue;
        const PG_V3 show = pg_v3(0, 146, 0);
        PG_V3 hang = slot_origin(f->slot, f->kind, 0.0f);
        PG_V3 p; float sx = 1, sy = 1, yaw = 0, sc = 1, tilt = 0;
        float t = f->t;
        PG_V3 a0 = pg_v3(f->from.x, f->from.y + 24.0f, f->from.z);
        if (t < 0.30f) {                                           /* pops up where the last target fell */
            float u = t / 0.30f, e = ease(u);
            p = pg_v3(f->from.x, f->from.y + 24.0f * e, f->from.z);
            sc = 0.7f * (e + 0.25f * sinf(u * PG_PI)); sy = 1.0f + 0.22f * sinf(u * PG_PI);
        } else if (t < 1.50f) {                                    /* comes toward the child, turning once, calmly */
            float u = (t - 0.30f) / 1.20f, e = ease(u);
            p = pg_v3_lerp(a0, show, e); p.y += 14.0f * sinf(u * PG_PI);
            sc = 0.7f + 0.45f * e; yaw = PG_TAU * e;
            sy = 1.0f + 0.07f * sinf(u * PG_TAU * 2.0f);
        } else if (t < 1.78f) {                                    /* a proud little bounce */
            float u = (t - 1.50f) / 0.28f;
            p = pg_v3(show.x, show.y + 5.0f * sinf(u * PG_PI), show.z); sc = 1.15f; sy = 1.0f + 0.08f * sinf(u * PG_TAU);
        } else {                                                   /* swings up to the rail */
            float u = (t - 1.78f) / 0.72f, e = ease(u);
            p = pg_v3_lerp(show, hang, e); p.y += 34.0f * sinf(u * PG_PI);
            sc = 1.15f - (1.15f - HS) * e; tilt = 0.5f * sinf(u * PG_PI) * (1.0f - u);
            yaw = 0.4f * sinf(u * PG_PI);
        }
        sx = 1.0f / sqrtf(sy);
        PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z),
                  pg_m4_mul(pg_m4_rot_z(tilt), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_scale(sc * sx, sc * sy, sc * sx))));
        mw_mesh(g_hi[f->kind], mw_tex(MW_TEX_FELT), &m, pg_rgb(255, 255, 255), 0);
        if (t > 0.3f && t < 1.9f) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(p.x, p.y, p.z - 14), 60 * sc, 60 * sc, 0, pg_rgba(255, 220, 140, 70), PG3D_ADDITIVE);
    }
}

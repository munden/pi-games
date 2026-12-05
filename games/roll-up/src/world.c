/* roll-up world: object placement from the type table, and the spatial grid. */
#include "rollup.h"
#include <string.h>

Obj g_objs[MAX_OBJS];
int g_nobjs;
Mover g_movers[MAX_MOVERS];
int   g_nmovers;

static int      cell_start[GRID_N * GRID_N + 1];
static uint16_t cell_idx[MAX_OBJS];

static const float ZONE_MUL[NZONES] = { 1.4f, 1.7f, 1.8f, 2.0f, 2.6f };   /* dense: there is always something just small enough nearby */
static const float ZONE_EDGE[NZONES + 1] = { 0, 40, 120, 320, 720, WORLD_HALF };

int world_zone(float x, float z)
{
    float m = fmaxf(fabsf(x), fabsf(z));
    for (int i = 0; i < NZONES - 1; i++) if (m < ZONE_EDGE[i + 1]) return i;
    return NZONES - 1;
}

/* objects of a cell are stored contiguously */
const uint16_t *world_cell(int cx, int cz, int *count)
{
    int c = cz * GRID_N + cx;
    *count = cell_start[c + 1] - cell_start[c];
    return &cell_idx[cell_start[c]];
}

static void place_type(int t, int zone, int count)
{
    const TypeInfo *ti = &g_types[t];
    float inner = ZONE_EDGE[zone], outer = ZONE_EDGE[zone + 1] - 6.0f;
    count = (int)((float)count * ZONE_MUL[zone] + 0.5f);
    for (int k = 0; k < count && g_nobjs < MAX_OBJS - 100; k++) {
        float s = ti->size * pg_rand_range(0.88f, 1.14f), foot = ti->foot * s;
        float x = 0, z = 0;
        bool ok = false;
        for (int tries = 0; tries < 14 && !ok; tries++) {
            x = pg_rand_range(-outer, outer); z = pg_rand_range(-outer, outer);
            if (fmaxf(fabsf(x), fabsf(z)) < inner) continue;
            ok = true;
            if (s >= 2.5f) {                                   /* keep big things from overlapping each other */
                /* the grid is not built yet during generation: scan the most recent big objects */
                for (int q = g_nobjs - 1; q >= 0 && q >= g_nobjs - 900; q--) {
                    const Obj *o = &g_objs[q];
                    if (o->s < 2.5f) continue;
                    float dx = o->x - x, dz = o->z - z, rr = (foot + g_types[o->type].foot * o->s) * 1.05f;
                    if (dx * dx + dz * dz < rr * rr) { ok = false; break; }
                }
            }
        }
        if (!ok) continue;
        float yaw = pg_rand_range(0, PG_TAU);
        Obj *o = &g_objs[g_nobjs++];
        o->x = x; o->z = z; o->s = s; o->cs = cosf(yaw); o->sn = sinf(yaw);
        o->type = (uint16_t)t; o->var = (uint8_t)pg_rand_int(0, ti->variants - 1); o->alive = 1;
    }
}

/* animals go into the mover list: a few per zone, anywhere in their ring */
static void place_movers(int t, int zone, int count)
{
    const TypeInfo *ti = &g_types[t];
    float inner = ZONE_EDGE[zone], outer = ZONE_EDGE[zone + 1] - 10.0f;
    for (int k = 0; k < count && g_nmovers < MAX_MOVERS - MAX_LOOSE; k++) {
        float x = 0, z = 0;
        for (int tries = 0; tries < 20; tries++) {
            x = pg_rand_range(-outer, outer); z = pg_rand_range(-outer, outer);
            if (fmaxf(fabsf(x), fabsf(z)) >= inner) break;
        }
        Mover *m = &g_movers[g_nmovers++];
        memset(m, 0, sizeof *m);
        m->kind = MV_CRITTER; m->alive = 1; m->type = (uint16_t)t; m->var = (uint8_t)pg_rand_int(0, ti->variants - 1);
        m->s = ti->size * pg_rand_range(0.9f, 1.1f);
        m->x = x; m->z = z; m->y = 0;
        m->yaw = m->tyaw = pg_rand_range(0, PG_TAU);
        m->timer = pg_rand_range(0.5f, 4.0f); m->gait = pg_rand_range(0, PG_TAU);
    }
}

bool world_blocked(float x, float z, float foot, float s)
{
    int cx = world_cell_of(x), cz = world_cell_of(z), n;
    const uint16_t *ids = world_cell(cx, cz, &n);
    for (int k = 0; k < n; k++) {
        const Obj *o = &g_objs[ids[k]];
        if (!o->alive || o->s < 1.3f * s) continue;
        const TypeInfo *ti = &g_types[o->type];
        float dx = o->x - x, dz = o->z - z, r = ti->foot * o->s + foot;
        if (dx * dx + dz * dz < r * r) return true;
    }
    return false;
}

void world_generate(void)
{
    g_nobjs = 0; g_nmovers = 0;
    memset(g_movers, 0, sizeof g_movers);
    for (int t = 0; t < g_ntypes; t++) {
        const TypeInfo *ti = &g_types[t];
        if (ti->zone < 0) continue;
        if (ti->anim) {
            place_movers(t, ti->zone, ti->count);
            if (ti->zone < NZONES - 1) place_movers(t, ti->zone + 1, ti->count / 3);
            continue;
        }
        place_type(t, ti->zone, ti->count);
        if (ti->zone < NZONES - 1) place_type(t, ti->zone + 1, ti->count / 4);
    }
    /* big hills all around the edge: scenery and a soft wall */
    int hill = art_type_by_name("hill");
    for (int side = 0; side < 4; side++)
        for (float a = -WORLD_HALF - 220.0f; a <= WORLD_HALF + 220.0f; a += 150.0f) {
            float off = WORLD_HALF + pg_rand_range(100.0f, 140.0f), j = a + pg_rand_range(-30, 30);
            float x = side == 0 ? j : side == 1 ? j : side == 2 ? -off : off, z = side == 0 ? -off : side == 1 ? off : j;
            if (g_nobjs >= MAX_OBJS) break;
            Obj *o = &g_objs[g_nobjs++];
            float yaw = pg_rand_range(0, PG_TAU);
            o->x = x; o->z = z; o->s = pg_rand_range(125.0f, 175.0f); o->cs = cosf(yaw); o->sn = sinf(yaw);
            o->type = (uint16_t)hill; o->var = 0; o->alive = 1;
        }
    /* counting sort into grid cells */
    memset(cell_start, 0, sizeof cell_start);
    for (int i = 0; i < g_nobjs; i++) cell_start[world_cell_of(g_objs[i].z) * GRID_N + world_cell_of(g_objs[i].x) + 1]++;
    for (int c = 0; c < GRID_N * GRID_N; c++) cell_start[c + 1] += cell_start[c];
    static int fill[GRID_N * GRID_N];
    memset(fill, 0, sizeof fill);
    for (int i = 0; i < g_nobjs; i++) {
        int c = world_cell_of(g_objs[i].z) * GRID_N + world_cell_of(g_objs[i].x);
        cell_idx[cell_start[c] + fill[c]++] = (uint16_t)i;
    }
}

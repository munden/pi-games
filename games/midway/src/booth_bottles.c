/* booth_bottles.c - MILK BOTTLE KNOCKDOWN.
 *
 * Heavy old-fashioned milk bottles stand in pyramids on stout striped drums.  A thrown ball knocks them off:
 * phys3 rigid bodies (four spheres each), asleep until hit, resting on each other through mw_body_rests_on.
 * A bottle that has left its drum or tilted past ~50 degrees counts (one cheer each).  All down: the prize,
 * then the drums sink away and the next round rises: bottles hop back in one by one with a soft clink.
 *
 * Rounds (cycle of five, the colour set changes every cycle):
 *   1 one pyramid 3-2-1          2 two pyramids 2-1 left and right      3 2-1 / 3-2-1 / a lone tall bottle
 *   4 a 4-3-2-1 wall             5 pyramid with a golden bonus bottle on top (a big star burst)
 * Helping: aim() accepts rays within 1.4x of any standing bottle sphere; after 25 s without a fall the lying
 * ones count; after 40 s with leftovers the same round is quietly re-racked.
 *
 * Booth space notes: the stage "deck" is at y = 64 (behind the counter, whose sight line hides anything lower),
 * drum tops sit around y = 100..136, z = -160..-185.  Static boxes: deck, front lip, back wall, two side walls,
 * ceiling, up to three drums, two crates = 11 of MW_RB_BOXES (12).
 */
#include "midway.h"

#include <math.h>
#include <string.h>

#define DECK_Y     64.0f
#define TIER_DY    26.5f
#define SPACING    23.0f
#define MAXB       14
#define MAXP       3
#define BACK_Z     (-304.0f)
#define FRONT_Z    (-50.0f)
#define SIDE_X     154.0f

enum { PH_PLAY, PH_WIN, PH_CLEAR, PH_BUILD };

typedef struct { float x, z, r, top; } Ped;
typedef struct {
    float x, y, z;               /* home origin (base of the bottle) */
    int   set, ped, tier, bi;    /* colour set 0..3, drum, row, body index */
    int   sup0, sup1;
    bool  golden, down, landed;
} Bot;

static MwWorld g_w;
static Bot  g_b[MAXB];
static Ped  g_p[MAXP];
static int  g_nb, g_np;
static int  g_round, g_phase;
static float g_t, g_idle, g_away, g_clock;
static bool g_active, g_rerack, g_disturbed;
static int  g_remaining_down;

static PG_Mesh *g_bottle, *g_bottle_lo, *g_drum, *g_floor, *g_board, *g_crate, *g_bar_h, *g_bar_v;
static PG_Tex   g_tbottle[4], g_tdrum, g_tboard, g_tdeck;

/* bottle profile: (radius, y) from the bottom up; 40 cm tall, 17 cm wide */
static const float PROF[] = {
    0.01f, 0.0f,  6.3f, 0.0f,  8.4f, 2.0f,  8.5f, 21.0f,  7.0f, 26.0f,
    3.9f, 30.0f,  3.5f, 36.0f,  4.6f, 38.0f,  3.4f, 40.0f,  0.01f, 39.3f
};
#define PROF_N 10
static const float PROF_LO[] = { 0.01f, 0.0f, 8.4f, 1.0f, 8.5f, 21.0f, 4.0f, 30.0f, 3.5f, 36.0f, 4.4f, 39.0f, 0.01f, 39.5f };
#define PROF_LO_N 7
static const float DRUM_PROF[] = { 37.0f, 0.0f, 40.0f, 3.0f, 40.0f, 37.0f, 43.5f, 39.5f, 43.5f, 44.0f, 0.01f, 44.0f };
#define DRUM_N 6

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

/* ------------------------------------------------------------------ painting */
/* arc-length parameter of a profile, same rule as mw_mesh_lathe, so the painted rows match the mesh */
static void arc_at(const float *prof, int n, float v, int *seg, float *t)
{
    float acc[16], total = 0;
    acc[0] = 0;
    for (int k = 1; k < n; k++) {
        float dr = prof[k * 2] - prof[k * 2 - 2], dy = prof[k * 2 + 1] - prof[k * 2 - 1];
        total += sqrtf(dr * dr + dy * dy); acc[k] = total;
    }
    float s = v * total;
    int k = 0;
    while (k < n - 2 && acc[k + 1] < s) k++;
    float len = acc[k + 1] - acc[k];
    *seg = k; *t = len > 1e-6f ? clampf((s - acc[k]) / len, 0, 1) : 0;
}

static uint32_t rgb32(int r, int g, int b)
{
    r = r < 0 ? 0 : (r > 255 ? 255 : r); g = g < 0 ? 0 : (g > 255 ? 255 : g); b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return PG_ARGB(255, r, g, b);
}

static PG_Tex paint_bottle(int set)
{
    static const int band[4][3] = { { 205, 36, 40 }, { 36, 92, 190 }, { 30, 150, 96 }, { 205, 36, 40 } };
    static const int thin[4][3] = { { 40, 88, 170 }, { 214, 54, 48 }, { 236, 190, 60 }, { 250, 236, 200 } };
    const int W = 64, H = 128;
    PG_Image *im = pg_img_new(W, H, 0xFFFFFFFFu);
    for (int py = 0; py < H; py++) {
        int seg; float t;
        arc_at(PROF, PROF_N, ((float)py + 0.5f) / (float)H, &seg, &t);
        float y = PROF[seg * 2 + 1] + (PROF[seg * 2 + 3] - PROF[seg * 2 + 1]) * t;
        for (int px = 0; px < W; px++) {
            float u = ((float)px + 0.5f) / (float)W;
            int r = 252, g = 246, b = 232;                         /* cream enamel */
            if (set == 3) { r = 244; g = 196; b = 62; }             /* golden */
            float sh = 1.0f - 0.10f * (0.5f - 0.5f * cosf(u * PG_TAU * 2.0f)) - 0.06f * sinf(u * PG_TAU);
            float vv = ((float)py + 0.5f) / (float)H;
            sh *= 0.96f + 0.06f * vv;
            if (y < 0.3f) { r = 196; g = 186; b = 166; }            /* flat underside */
            else if (y > 36.6f) { r = band[set][0]; g = band[set][1]; b = band[set][2]; }        /* foil cap */
            else if ((y > 11.0f && y < 17.5f)) { r = band[set][0]; g = band[set][1]; b = band[set][2]; }
            else if ((y > 9.2f && y < 10.4f) || (y > 18.2f && y < 19.4f)) { r = thin[set][0]; g = thin[set][1]; b = thin[set][2]; }
            else if (y > 30.4f && y < 31.4f) { r = thin[set][0]; g = thin[set][1]; b = thin[set][2]; }
            r = (int)((float)r * sh); g = (int)((float)g * sh); b = (int)((float)b * sh);
            float d = (u - 0.30f) * 9.0f;                           /* soft highlight streak */
            float hl = expf(-d * d) * (y > 3.0f && y < 28.0f ? 1.0f : 0.25f);
            r += (int)(46.0f * hl); g += (int)(46.0f * hl); b += (int)(44.0f * hl);
            im->px[py * W + px] = rgb32(r, g, b);
        }
    }
    pg_img_noise(im, 6, 11u + (uint32_t)set);
    for (int i = 0; i < 26; i++) {                                  /* a little wear: chips near the foot and the lip */
        int x = (int)(pg_rand() % (uint32_t)W), y = (i & 1) ? 4 + (int)(pg_rand() % 14u) : 110 + (int)(pg_rand() % 14u);
        im->px[y * W + x] = rgb32(176, 160, 136);
        if (x + 1 < W) im->px[y * W + x + 1] = rgb32(196, 182, 158);
    }
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

static PG_Tex paint_drum(void)
{
    const int W = 64, H = 64;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int py = 0; py < H; py++) {
        int seg; float t;
        arc_at(DRUM_PROF, DRUM_N, ((float)py + 0.5f) / (float)H, &seg, &t);
        float rad = DRUM_PROF[seg * 2] + (DRUM_PROF[seg * 2 + 2] - DRUM_PROF[seg * 2]) * t;
        for (int px = 0; px < W; px++) {
            int r, g, b;
            if (seg == 1) {                                         /* side: red and cream stripes */
                bool red = ((px * 8) / W) & 1;
                r = red ? 192 : 240; g = red ? 34 : 226; b = red ? 40 : 190;
                float sh = 0.86f + 0.14f * sinf(((float)px / (float)W) * PG_TAU * 8.0f + 1.57f);
                r = (int)((float)r * sh); g = (int)((float)g * sh); b = (int)((float)b * sh);
            } else if (seg == 0 || seg == 2) { r = 120; g = 70; b = 34; }       /* dark wood trim */
            else if (seg == 3) { r = 222; g = 170; b = 52; }                    /* gold rim */
            else {                                                              /* top: end-grain rings */
                float ring = 0.5f + 0.5f * sinf(rad * 0.95f);
                r = (int)(176.0f - 40.0f * ring); g = (int)(116.0f - 34.0f * ring); b = (int)(60.0f - 24.0f * ring);
                if (rad > 39.0f) { r = 214; g = 164; b = 50; }                  /* gold edge band */
                else if (rad > 36.0f) { r = 120; g = 70; b = 34; }
            }
            im->px[py * W + px] = rgb32(r, g, b);
        }
    }
    pg_img_noise(im, 9, 77u);
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

static PG_Tex paint_board(void)
{
    const int W = 128, H = 72;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int py = 0; py < H; py++)
        for (int px = 0; px < W; px++) {
            float dx = (float)px - 64.0f, dy = (float)py - 56.0f;
            float ang = atan2f(dy, dx), rad = sqrtf(dx * dx + dy * dy);
            int ray = (int)floorf((ang + PG_PI) / PG_TAU * 20.0f);
            bool a = ray & 1;
            float r = a ? 22.0f : 112.0f, g = a ? 74.0f : 28.0f, b = a ? 86.0f : 40.0f;
            float glow = expf(-rad * rad / 900.0f);                 /* warm light behind the drum */
            r += 120.0f * glow; g += 80.0f * glow; b += 20.0f * glow;
            float vig = 1.0f - 0.45f * clampf((rad - 40.0f) / 70.0f, 0, 1);
            r *= vig; g *= vig; b *= vig;
            int ex = px < W - 1 - px ? px : W - 1 - px, ey = py < H - 1 - py ? py : H - 1 - py;
            int e = ex < ey ? ex : ey;
            if (e < 8) {                                            /* harlequin border */
                bool d = (((px + py) / 4) + ((px - py + 256) / 4)) & 1;
                if (e < 2) { r = 214; g = 160; b = 44; }
                else if (e < 7) { r = d ? 214.0f : 26.0f; g = d ? 156.0f : 76.0f; b = d ? 52.0f : 90.0f; r *= d ? 0.8f : 1.0f; g *= d ? 0.8f : 1.0f; b *= d ? 0.8f : 1.0f; }
                else { r = 214; g = 160; b = 44; }
            }
            im->px[py * W + px] = rgb32((int)r, (int)g, (int)b);
        }
    pg_img_noise(im, 7, 5u);
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

static PG_Tex paint_deck(void)
{
    PG_Image *im = pg_img_new(128, 128, PG_ARGB(255, 178, 140, 88));
    for (int i = 0; i < 900; i++) {                                 /* sawdust flecks */
        int x = (int)(pg_rand() % 128u), y = (int)(pg_rand() % 128u), k = (int)(pg_rand() % 3u);
        uint32_t c = k == 0 ? rgb32(214, 178, 118) : (k == 1 ? rgb32(140, 104, 62) : rgb32(232, 202, 146));
        im->px[y * 128 + x] = c;
        if (k == 0 && x + 1 < 128) im->px[y * 128 + x + 1] = c;
    }
    pg_img_noise(im, 12, 3u);
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

static PG_Mesh *make_board(float hw, float hh)
{
    enum { NX = 8, NY = 4 };
    PG_Vertex v[(NX + 1) * (NY + 1)];
    uint16_t idx[NX * NY * 6];
    int n = 0, ni = 0;
    for (int j = 0; j <= NY; j++)
        for (int i = 0; i <= NX; i++) {
            float fu = (float)i / NX, fv = (float)j / NY;
            PG_Vertex *p = &v[n++];
            p->x = -hw + 2 * hw * fu; p->y = hh - 2 * hh * fv; p->z = 0; p->nx = 0; p->ny = 0; p->nz = 1;
            p->u = fu; p->v = fv; p->c = pg_rgb(255, 255, 255);
        }
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            int a = j * (NX + 1) + i, b = a + 1, c = a + NX + 1, d = c + 1;
            idx[ni++] = (uint16_t)a; idx[ni++] = (uint16_t)c; idx[ni++] = (uint16_t)d;
            idx[ni++] = (uint16_t)a; idx[ni++] = (uint16_t)d; idx[ni++] = (uint16_t)b;
        }
    return pg_mesh_build(v, n, idx, ni);
}

/* ------------------------------------------------------------------ rounds */
static void add_ped(float x, float z, float r, float top)
{
    if (g_np >= MAXP) return;
    g_p[g_np].x = x; g_p[g_np].z = z; g_p[g_np].r = r; g_p[g_np].top = top; g_np++;
}

static void add_pyramid(int ped, float cx, int rows)
{
    int start[6] = { 0 };
    for (int k = 0; k < rows && k < 6; k++) {
        int cnt = rows - k;
        start[k] = g_nb;
        for (int i = 0; i < cnt && g_nb < MAXB; i++) {
            Bot *b = &g_b[g_nb];
            memset(b, 0, sizeof *b);
            b->x = cx + ((float)i - 0.5f * (float)(cnt - 1)) * SPACING;
            b->y = g_p[ped].top + (float)k * TIER_DY;
            b->z = g_p[ped].z;
            b->ped = ped; b->tier = k; b->sup0 = b->sup1 = -1;
            if (k > 0) { b->sup0 = start[k - 1] + i; b->sup1 = start[k - 1] + i + 1; }
            g_nb++;
        }
    }
}

static void layout(int rnd)
{
    g_nb = 0; g_np = 0;
    switch (rnd % 5) {
    case 0: add_ped(0, -160, 40, 108); add_pyramid(0, 0, 3); break;
    case 1:
        add_ped(-72, -160, 31, 108); add_ped(72, -160, 31, 100);
        add_pyramid(0, -72, 2); add_pyramid(1, 72, 2);
        break;
    case 2:
        add_ped(-104, -165, 28, 98); add_ped(0, -165, 40, 108); add_ped(108, -165, 17, 136);
        add_pyramid(0, -104, 2); add_pyramid(1, 0, 3); add_pyramid(2, 108, 1);
        break;
    case 3: add_ped(0, -188, 56, 96); add_pyramid(0, 0, 4); break;
    default: add_ped(0, -160, 40, 108); add_pyramid(0, 0, 3); g_b[g_nb - 1].golden = true; break;
    }
    int cyc = (rnd / 5) % 3;
    for (int i = 0; i < g_nb; i++) {
        Bot *b = &g_b[i];
        b->set = cyc == 0 ? 0 : (cyc == 1 ? 1 : ((i + b->tier) % 3 == 0 ? 0 : ((i + b->tier) % 3 == 1 ? 1 : 2)));
        if (b->golden) b->set = 3;
    }
}

static void build_round(int rnd)
{
    layout(rnd);
    mw_world_init(&g_w);
    mw_world_box(&g_w, pg_v3(-182, 50, BACK_Z - 12), pg_v3(182, DECK_Y, FRONT_Z));              /* deck */
    mw_world_box(&g_w, pg_v3(-182, DECK_Y, FRONT_Z - 10), pg_v3(182, 84, FRONT_Z));             /* front lip */
    mw_world_box(&g_w, pg_v3(-182, 0, BACK_Z - 12), pg_v3(182, 300, BACK_Z));                   /* back wall */
    mw_world_box(&g_w, pg_v3(-SIDE_X - 28, 0, BACK_Z - 12), pg_v3(-SIDE_X, 300, FRONT_Z));      /* sides */
    mw_world_box(&g_w, pg_v3(SIDE_X, 0, BACK_Z - 12), pg_v3(SIDE_X + 28, 300, FRONT_Z));
    mw_world_box(&g_w, pg_v3(-182, 262, BACK_Z - 12), pg_v3(182, 280, FRONT_Z));                /* ceiling */
    for (int i = 0; i < g_np; i++) {
        float h = g_p[i].r * 0.85f;
        mw_world_box(&g_w, pg_v3(g_p[i].x - h, DECK_Y, g_p[i].z - h), pg_v3(g_p[i].x + h, g_p[i].top, g_p[i].z + h));
    }
    for (int s = -1; s <= 1; s += 2)                                                            /* crates */
        mw_world_box(&g_w, pg_v3((float)s * 122.0f - 20, DECK_Y, -266), pg_v3((float)s * 122.0f + 20, DECK_Y + 24, -234));
    for (int i = 0; i < g_nb; i++) {
        Bot *bt = &g_b[i];
        MwBody *b = mw_body_add(&g_w, pg_v3(bt->x, bt->y, bt->z), 2.6f);
        if (!b) { bt->down = true; bt->bi = 0; continue; }
        mw_body_sphere(b, pg_v3(0, 8.5f, 0), 8.3f);
        mw_body_sphere(b, pg_v3(0, 19.0f, 0), 7.6f);
        mw_body_sphere(b, pg_v3(0, 26.5f, 0), 5.8f);
        mw_body_sphere(b, pg_v3(0, 34.0f, 0), 3.4f);
        mw_body_done(b);
        b->restitution = 0.2f; b->friction = 0.7f; b->user = i;
        bt->bi = (int)(b - g_w.b);
        if (bt->sup0 >= 0) mw_body_rests_on(&g_w, b, &g_w.b[g_b[bt->sup0].bi]);
        if (bt->sup1 >= 0) mw_body_rests_on(&g_w, b, &g_w.b[g_b[bt->sup1].bi]);
    }
    g_remaining_down = 0; g_idle = 0; g_disturbed = false;
}

static void begin_build(void) { g_phase = PH_BUILD; g_t = 0; for (int i = 0; i < g_nb; i++) g_b[i].landed = false; }
static void begin_clear(bool rerack) { g_phase = PH_CLEAR; g_t = 0; g_rerack = rerack; }

static PG_V3 bot_pos(const Bot *b) { const MwBody *m = &g_w.b[b->bi]; return m->p; }

static void init(void)
{
    g_bottle = mw_mesh_lathe(PROF, PROF_N, 12, false, false);
    g_bottle_lo = mw_mesh_lathe(PROF_LO, PROF_LO_N, 8, false, false);
    g_drum = mw_mesh_lathe(DRUM_PROF, DRUM_N, 14, false, false);
    g_floor = pg_mesh_floor(156.0f, (FRONT_Z - BACK_Z) * 0.5f, 6, 6);
    g_board = make_board(140.0f, 79.0f);
    g_crate = pg_mesh_bevel_box(20, 12, 16, 1.6f);
    g_bar_h = pg_mesh_bevel_box(146, 3.5f, 2.5f, 1.0f);
    g_bar_v = pg_mesh_bevel_box(3.5f, 82.0f, 2.5f, 1.0f);
    for (int s = 0; s < 4; s++) g_tbottle[s] = paint_bottle(s);
    g_tdrum = paint_drum(); g_tboard = paint_board(); g_tdeck = paint_deck();
    g_round = 0; g_clock = 0; g_away = 0;
    build_round(g_round);
    g_phase = PH_PLAY;
}

static void shutdown(void)
{
    pg_mesh_free(g_bottle); pg_mesh_free(g_bottle_lo); pg_mesh_free(g_drum); pg_mesh_free(g_floor);
    pg_mesh_free(g_board); pg_mesh_free(g_crate); pg_mesh_free(g_bar_h); pg_mesh_free(g_bar_v);
}

static void enter(void) {}

/* ------------------------------------------------------------------ play */
static int standing_count(void)
{
    int n = 0;
    for (int i = 0; i < g_nb; i++) if (!g_b[i].down) n++;
    return n;
}

static void mark_down(int i)
{
    Bot *bt = &g_b[i];
    if (bt->down) return;
    bt->down = true; g_idle = 0;
    PG_V3 p = bot_pos(bt);
    mw_cheer(p);
    if (bt->golden) {                                              /* the bonus: a big burst */
        mw_fx_stars(p, 26, pg_rgb(255, 214, 70));
        mw_fx_confetti(p, 40);
        mw_fx_ring(p, 130, pg_rgb(255, 230, 140));
        pg_sfx_sparkle(0.5f);
        pg_sfx_chime(9, 0.5f);
    }
    if (standing_count() == 0) { mw_prize(p); g_phase = PH_WIN; g_t = 0; }
}

static void check_down(void)
{
    for (int i = 0; i < g_nb; i++) {
        Bot *bt = &g_b[i];
        if (bt->down) continue;
        const MwBody *b = &g_w.b[bt->bi];
        if (b->asleep) continue;
        g_disturbed = true;
        const Ped *pd = &g_p[bt->ped];
        float dx = b->p.x - pd->x, dz = b->p.z - pd->z;
        bool off = dx * dx + dz * dz > (pd->r + 2.0f) * (pd->r + 2.0f) || b->p.y < pd->top + 3.0f;
        if (off || !mw_body_upright(b, 0.87f)) mark_down(i);
    }
}

static void hear(void)
{
    float best = 0; bool wood = false;
    for (int i = 0; i < g_nb; i++) {
        const MwBody *b = &g_w.b[g_b[i].bi];
        if (b->asleep || b->knock <= best) continue;
        best = b->knock; wood = b->p.y < DECK_Y + 14.0f && b->knock > 60.0f;
    }
    if (best > 40.0f) { if (wood) mw_snd_knock_wood(best); else mw_snd_clink_glass(best); }
}

static void update(bool active)
{
    g_clock += PG_DT; g_active = active;
    if (!active) {
        g_away += PG_DT;
        if (g_phase == PH_WIN && !mw_prize_busy()) { g_round++; build_round(g_round); g_phase = PH_PLAY; }
        else if (g_phase == PH_CLEAR || g_phase == PH_BUILD) { if (g_phase == PH_CLEAR && !g_rerack) g_round++; build_round(g_round); g_phase = PH_PLAY; }
        else if (g_phase == PH_PLAY && g_disturbed) {
            if (g_away < 1.5f) mw_world_step(&g_w);
            else { build_round(g_round); g_phase = PH_PLAY; }
        }
        return;
    }
    g_away = 0;
    switch (g_phase) {
    case PH_PLAY:
        mw_world_step(&g_w);
        hear();
        check_down();
        if (g_phase != PH_PLAY) break;
        g_idle += PG_DT;
        if (g_idle > 25.0f && g_disturbed) {                        /* leaning / lying ones count */
            for (int i = 0; i < g_nb; i++) {
                if (g_b[i].down || g_w.b[g_b[i].bi].asleep) continue;
                if (!mw_body_upright(&g_w.b[g_b[i].bi], 0.52f)) { mark_down(i); break; }
            }
        }
        if (g_phase == PH_PLAY && g_idle > 40.0f && g_disturbed) begin_clear(true);
        break;
    case PH_WIN:
        mw_world_step(&g_w); hear();
        g_t += PG_DT;
        if (g_t > 0.8f && !mw_prize_busy()) begin_clear(false);
        break;
    case PH_CLEAR:
        mw_world_step(&g_w);
        g_t += PG_DT;
        if (g_t >= 0.75f) { if (!g_rerack) g_round++; build_round(g_round); begin_build(); }
        break;
    case PH_BUILD:
        g_t += PG_DT;
        for (int i = 0; i < g_nb; i++) {
            Bot *bt = &g_b[i];
            if (!bt->landed && g_t > 0.55f + 0.11f * (float)i + 0.3f) {
                bt->landed = true;
                mw_snd_clink_glass(75.0f);
                mw_fx_puff(pg_v3(bt->x, bt->y + 1.0f, bt->z + 6.0f), 12.0f, pg_rgb(236, 220, 186));
            }
        }
        if (g_t > 0.55f + 0.11f * (float)g_nb + 0.45f) g_phase = PH_PLAY;
        break;
    }
}

static void ball(MwBall *b, float dt)
{
    if (g_phase == PH_PLAY || g_phase == PH_WIN) mw_world_ball(&g_w, b, 0.6f);
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    if (g_phase != PH_PLAY) return false;
    float best_t = 1e30f;
    for (int i = 0; i < g_nb; i++) {
        const Bot *bt = &g_b[i];
        if (bt->down) continue;
        const MwBody *b = &g_w.b[bt->bi];
        for (int s = 0; s < b->ns; s++) {
            PG_V3 c = pg_v3_add(b->p, mw_quat_rotate(b->q, b->sc[s]));
            float R = b->sr[s];
            float t = pg_v3_dot(pg_v3_sub(c, ro), rd);
            if (t < 1.0f) continue;
            PG_V3 closest = pg_v3_add(ro, pg_v3_scale(rd, t));
            PG_V3 d = pg_v3_sub(closest, c);
            float dist = pg_v3_len(d);
            if (dist > R * 1.4f) continue;
            PG_V3 pt;
            if (dist < R) pt = pg_v3_add(ro, pg_v3_scale(rd, t - sqrtf(R * R - dist * dist)));
            else pt = pg_v3_add(c, pg_v3_scale(pg_v3_norm(d), R));
            if (t < best_t) { best_t = t; *hit = pt; }
        }
    }
    return best_t < 1e29f;
}

static PG_V3 hint(void)
{
    int lo = 99;
    float sx = 0; int n = 0;
    for (int i = 0; i < g_nb; i++) if (!g_b[i].down && g_b[i].tier < lo) lo = g_b[i].tier;
    for (int i = 0; i < g_nb; i++) if (!g_b[i].down && g_b[i].tier == lo) { sx += g_b[i].x; n++; }
    if (!n) return pg_v3(0, 130, -160);
    sx /= (float)n;
    int pick = -1; float bd = 1e30f;
    for (int i = 0; i < g_nb; i++) {
        if (g_b[i].down || g_b[i].tier != lo) continue;
        float d = fabsf(g_b[i].x - sx);
        if (d < bd) { bd = d; pick = i; }
    }
    PG_V3 p = bot_pos(&g_b[pick]);
    return pg_v3(p.x, p.y - 2.0f, p.z + 6.0f);
}

/* ------------------------------------------------------------------ drawing */
static float ease_back(float u)                                     /* 0..1 with a small overshoot */
{
    float k = u - 1.0f;
    return 1.0f + 2.2f * k * k * k + 1.2f * k * k;
}

static void draw_ped(const Ped *p, float s)
{
    if (s < 0.03f) return;
    float ys = (p->top - DECK_Y) / 44.0f * s, xs = p->r / 40.0f * (0.9f + 0.1f * clampf(s, 0, 1.2f));
    PG_M4 m = pg_m4_mul(pg_m4_translate(p->x, DECK_Y, p->z), pg_m4_scale(xs, ys, xs));
    mw_mesh(g_drum, g_tdrum, &m, MW_WHITE, 0);
    mw_shadow(p->x, DECK_Y + 0.15f, p->z, p->r * 1.3f, 0.55f * clampf(s, 0, 1));
}

static void draw_bottle_matrix(const MwBody *b, const PG_M4 *pre, int set, bool lo)
{
    PG_M4 m = mw_body_matrix(b);
    if (pre) m = pg_m4_mul(*pre, m);
    mw_mesh(lo ? g_bottle_lo : g_bottle, g_tbottle[set], &m, MW_WHITE, 0);
}

static void draw_set(bool active)
{
    /* deck, backboard, frame */
    PG_M4 m = pg_m4_translate(0, DECK_Y, (FRONT_Z + BACK_Z) * 0.5f);
    mw_mesh(g_floor, g_tdeck, &m, MW_WHITE, PG3D_BG);
    m = pg_m4_translate(0, 147.0f, BACK_Z + 1.0f);
    mw_mesh(g_board, g_tboard, &m, pg_rgb(255, 255, 255), PG3D_BG);
    PG_Color gold = pg_rgb(214, 160, 44);
    m = pg_m4_translate(0, 147.0f + 82.0f, BACK_Z + 3.0f); mw_mesh(g_bar_h, mw_tex(MW_TEX_PAINT), &m, gold, 0);
    m = pg_m4_translate(0, 147.0f - 79.0f, BACK_Z + 3.0f); mw_mesh(g_bar_h, mw_tex(MW_TEX_PAINT), &m, gold, 0);
    m = pg_m4_translate(-143.5f, 147.0f, BACK_Z + 3.0f);   mw_mesh(g_bar_v, mw_tex(MW_TEX_PAINT), &m, gold, 0);
    m = pg_m4_translate(143.5f, 147.0f, BACK_Z + 3.0f);    mw_mesh(g_bar_v, mw_tex(MW_TEX_PAINT), &m, gold, 0);

    /* crates with spare bottles on top */
    for (int s = -1; s <= 1; s += 2) {
        float cx = (float)s * 122.0f;
        m = pg_m4_translate(cx, DECK_Y + 12.0f, -250); mw_mesh(g_crate, mw_tex(MW_TEX_WOOD_DARK), &m, MW_WHITE, 0);
        mw_shadow(cx, DECK_Y + 0.15f, -250, 30, 0.5f);
        for (int k = 0; k < 2; k++) {
            m = pg_m4_translate(cx + (k ? 8.0f : -8.0f), DECK_Y + 24.0f, -250 + (k ? 3.0f : -2.0f));
            mw_mesh(g_bottle_lo, g_tbottle[(s < 0 ? 0 : 1) + (k ? 2 : 0)], &m, MW_WHITE, 0);
        }
    }
    (void)active;
}

static void draw(bool active)
{
    draw_set(active);
    float bt_t = g_t;
    bool clearing = g_phase == PH_CLEAR, building = g_phase == PH_BUILD;
    if (!active) {                                                    /* street: still, cheap */
        for (int i = 0; i < g_np; i++) draw_ped(&g_p[i], 1.0f);
        for (int i = 0; i < g_nb; i++) {
            const Bot *b = &g_b[i];
            if (b->down) continue;
            PG_M4 m = pg_m4_translate(b->x, b->y, b->z);
            mw_mesh(g_bottle_lo, g_tbottle[b->set], &m, MW_WHITE, 0);
        }
        return;
    }
    /* drums */
    for (int i = 0; i < g_np; i++) {
        float s = 1.0f;
        if (building) s = ease_back(clampf(bt_t / 0.5f, 0, 1));
        else if (clearing) s = 1.0f - clampf((bt_t - 0.35f) / 0.4f, 0, 1);
        draw_ped(&g_p[i], s);
    }
    /* bottles */
    for (int i = 0; i < g_nb; i++) {
        const Bot *bt = &g_b[i];
        const MwBody *b = &g_w.b[bt->bi];
        if (building) {
            float u = clampf((bt_t - 0.55f - 0.11f * (float)i) / 0.3f, 0, 1);
            if (u <= 0.0f) continue;
            float drop = (1.0f - u) * (1.0f - u) * 34.0f;
            float sq = u >= 1.0f ? 1.0f + 0.10f * expf(-(bt_t - 0.85f - 0.11f * (float)i) * 14.0f) * sinf((bt_t - 0.85f - 0.11f * (float)i) * 40.0f) : 1.0f;
            PG_M4 pre = pg_m4_mul(pg_m4_translate(bt->x, bt->y + drop, bt->z),
                          pg_m4_mul(pg_m4_scale(1.0f / sq, sq, 1.0f / sq), pg_m4_translate(-bt->x, -bt->y, -bt->z)));
            draw_bottle_matrix(b, &pre, bt->set, false);
            mw_shadow(bt->x, g_p[bt->ped].top + 0.2f, bt->z, 11.0f, 0.5f * u);
            continue;
        }
        if (clearing) {
            float s = 1.0f - clampf(bt_t / 0.55f, 0, 1);
            s = s * s;
            if (s < 0.02f) continue;
            PG_M4 pre = pg_m4_mul(pg_m4_translate(b->p.x, b->p.y, b->p.z), pg_m4_mul(pg_m4_scale(s, s, s), pg_m4_translate(-b->p.x, -b->p.y, -b->p.z)));
            draw_bottle_matrix(b, &pre, bt->set, false);
            continue;
        }
        draw_bottle_matrix(b, NULL, bt->set, false);
        /* blob shadow: on the drum top (standing) or on the deck / drum under a tumbling bottle */
        const Ped *pd = &g_p[bt->ped];
        float fy = DECK_Y;
        for (int k = 0; k < g_np; k++) {
            float dx = b->p.x - g_p[k].x, dz = b->p.z - g_p[k].z;
            if (dx * dx + dz * dz < g_p[k].r * g_p[k].r && b->p.y > g_p[k].top) fy = g_p[k].top;
        }
        float h = b->p.y - fy;
        if (bt->tier == 0 && b->asleep) mw_shadow(bt->x, pd->top + 0.2f, bt->z, 11.0f, 0.5f);
        else if (h < 44.0f && (bt->tier == 0 || !b->asleep)) mw_shadow(b->p.x, fy + 0.2f, b->p.z, 11.0f, 0.5f * (1.0f - h / 50.0f));
        /* glossy glint on the enamel */
        PG_V3 c = pg_v3_add(b->p, mw_quat_rotate(b->q, b->sc[1]));
        mw_shine(pg_v3_add(c, pg_v3(-2.0f, 1.0f, 4.0f)), 7.0f, 0.45f);
        if (bt->golden && !bt->down) {
            float pulse = 0.65f + 0.35f * sinf(g_clock * 3.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(c.x, c.y + 6.0f, c.z + 10.0f), 52.0f * pulse + 26.0f, 52.0f * pulse + 26.0f, 0, pg_rgb(255, 200, 80), PG3D_ADDITIVE);
        }
    }
    /* idle life: bulbs around the backboard and a glint travelling from bottle to bottle */
    for (int i = 0; i < 33; i++) {
        float x, y;
        if (i < 17) { x = -136.0f + 17.0f * (float)i; y = 147.0f + 76.0f; }
        else { int j = i - 17; x = j < 8 ? -136.0f : 136.0f; y = 147.0f + 76.0f - 17.0f * (float)((j % 8) + 1) * 0.9f; }
        float br = 0.5f + 0.5f * sinf(g_clock * 2.2f - (float)i * 0.7f);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, BACK_Z + 6.0f), 10.0f + 6.0f * br, 10.0f + 6.0f * br, 0,
                  pg_rgb((uint8_t)(120 + 120 * br), (uint8_t)(90 + 90 * br), (uint8_t)(40 + 30 * br)), PG3D_ADDITIVE);
    }
    if (g_phase == PH_PLAY && g_nb > 0) {
        int k = ((int)(g_clock / 1.8f)) % g_nb;
        float ph = fmodf(g_clock, 1.8f);
        if (!g_b[k].down && ph < 0.5f) {
            PG_V3 c = pg_v3_add(g_w.b[g_b[k].bi].p, pg_v3(-3.0f, 3.0f, 9.0f));
            float sz = 14.0f * sinf(ph / 0.5f * PG_PI);
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), c, sz, sz, ph * 2.0f, pg_rgb(255, 250, 220), PG3D_ADDITIVE);
        }
    }
}

const MwBooth mw_booth_bottles = {
    "bottles",
    { { 200, 36, 40, 255 }, { 246, 228, 192, 255 }, { 70, 138, 166, 255 }, { 158, 34, 34, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }          /* the default play view */
};

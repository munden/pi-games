/* germs.c - the GERMS rules: an 8x16 tank seeded with germs, two-colour capsules, line up four of a colour.
 *
 * Mechanics follow the NES-era capsule puzzle: germs are placed bottom-up with no germ two cells away (in
 * the four directions) sharing its colour, 4 x (level + 1) germs up to 84, highest row 10..13 by level;
 * a 128-long capsule sequence shared by both players; capsules turn inside a 2x2 box whose bottom-left
 * cell stays filled, with a one-cell kick to the left when turning flat against something on the right;
 * gravity from an 81-entry frames-per-row table starting at index 15 / 25 / 31 (LOW / MED / HI), one step
 * faster every 10 capsules (49 steps at most); loose halves fall 4 rows a second; germ points double for
 * each germ in the same turn (100..3200 at LOW, x2 MED, x3 HI). Versus: a turn with 2+ matches sends that
 * many single halves (up to 4) in the cleared colours to the other tank.
 */
#include "dd.h"

static const uint8_t GRAV[81] = {
    70, 68, 66, 64, 62, 60, 58, 56, 54, 52, 50, 48, 46, 44, 42, 40, 38, 36, 34, 32, 30, 28, 26, 24, 22, 20,
    19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 10, 9, 9, 8, 8, 7, 7, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1 };
static const int START_INDEX[3] = { 15, 25, 31 };
static const int BASE_POINTS[3] = { 100, 200, 300 };
#define CASCADE_FRAMES 15                         /* loose halves fall 4 rows per second */
#define POP_FRAMES 20

int germs_max_level(void) { return 20; }

int germs_gravity(const Germs *g)
{
    int i = START_INDEX[g->speed] + g->speedups;
    return GRAV[i > 80 ? 80 : i];
}

void germs_make_sequence(uint8_t *seq, int n, uint32_t seed)
{
    uint32_t s = seed | 1u;
    for (int i = 0; i < n; i++) seq[i] = (uint8_t)((dd_rng(&s) >> 8) % 9u);
}

static bool cell_free(const Germs *g, int x, int y)
{
    if (x < 0 || x >= GW || y >= GH) return false;
    if (y < 0) return true;                        /* the row above the tank is open while a capsule turns */
    return g->c[y][x].kind == GK_EMPTY;
}

void germs_capsule_cells(int x, int y, int o, const uint8_t col[2], int out[2][2], uint8_t oc[2], uint8_t link[2])
{
    switch (o & 3) {
    case 0: out[0][0] = x; out[0][1] = y;     out[1][0] = x + 1; out[1][1] = y; oc[0] = col[0]; oc[1] = col[1]; link[0] = GL_RIGHT; link[1] = GL_LEFT; break;
    case 1: out[0][0] = x; out[0][1] = y - 1; out[1][0] = x;     out[1][1] = y; oc[0] = col[0]; oc[1] = col[1]; link[0] = GL_DOWN;  link[1] = GL_UP;   break;
    case 2: out[0][0] = x; out[0][1] = y;     out[1][0] = x + 1; out[1][1] = y; oc[0] = col[1]; oc[1] = col[0]; link[0] = GL_RIGHT; link[1] = GL_LEFT; break;
    default:out[0][0] = x; out[0][1] = y - 1; out[1][0] = x;     out[1][1] = y; oc[0] = col[1]; oc[1] = col[0]; link[0] = GL_DOWN;  link[1] = GL_UP;   break;
    }
}

bool germs_capsule_fits(const Germs *g, int x, int y, int o)
{
    if (o & 1) return cell_free(g, x, y) && cell_free(g, x, y - 1);
    return cell_free(g, x, y) && cell_free(g, x + 1, y);
}

bool germs_danger(const Germs *g)
{
    if (g->state == GS_DEAD || g->state == GS_CLEAR) return false;
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < GW; x++) if (g->c[y][x].kind == GK_PILL) return true;
    return false;
}

static float cell_cx(const Germs *g, int x) { return g->view.x + (x + 0.5f) * g->view.cell; }
static float cell_cy(const Germs *g, int y) { return g->view.y + (y + 0.5f) * g->view.cell; }

/* ---------------------------------------------------------------- germ placement */
static bool near_same(const Germs *g, int x, int y, int col)
{
    static const int d[4][2] = { { 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 } };
    for (int i = 0; i < 4; i++) {
        int nx = x + d[i][0], ny = y + d[i][1];
        if (nx < 0 || nx >= GW || ny < 0 || ny >= GH) continue;
        if (g->c[ny][nx].kind == GK_GERM && g->c[ny][nx].color == col) return true;
    }
    return false;
}

static void place_germs(Germs *g)
{
    static const uint8_t TABLE[16] = { 0, 1, 2, 2, 1, 0, 0, 1, 2, 2, 1, 0, 0, 1, 2, 1 };
    int lv = g->level;
    int maxrow = lv <= 14 ? 10 : lv <= 16 ? 11 : lv <= 18 ? 12 : 13;
    int remaining = 4 * (lv + 1);
    if (remaining > 84) remaining = 84;
    int top = GH - maxrow;                         /* highest row index germs may use */
    int guard = 0;
    while (remaining > 0 && guard++ < 20000) {
        int yb = (int)((dd_rng(&g->rng) >> 8) % (uint32_t)maxrow) + 1;
        int x = (int)((dd_rng(&g->rng) >> 8) % GW);
        int y = GH - yb;
        int col = remaining % 4;
        if (col == 3) col = TABLE[(dd_rng(&g->rng) >> 8) % 16u];
        bool placed = false, out = false;
        while (!placed && !out) {
            while (g->c[y][x].kind != GK_EMPTY) {
                if (++x == GW) { x = 0; if (--y < top) { out = true; break; } }
            }
            if (out) break;
            int c = col;
            for (int k = 0; k < 3; k++, c = (c + 2) % 3)
                if (!near_same(g, x, y, c)) { g->c[y][x] = (GCell){ GK_GERM, (uint8_t)c, GL_NONE }; placed = true; break; }
            if (!placed && ++x == GW) { x = 0; if (--y < top) out = true; }
        }
        if (placed) { remaining--; g->germs++; }
    }
    g->germs_start = g->germs;
}

/* ---------------------------------------------------------------- turn flow */
static void spawn(Germs *g)
{
    g->col[0] = g->next[0]; g->col[1] = g->next[1];
    int e = g->seq[g->seq_pos++ % CAPSEQ_LEN];
    g->next[0] = (uint8_t)(e / 3); g->next[1] = (uint8_t)(e % 3);
    g->x = 3; g->y = 0; g->o = 0;
    g->fall = 0; g->soft_ok = false;
    g->caps++;
    if (g->caps % 10 == 0 && g->speedups < 49) { g->speedups++; g->speedup_t = 70; sfx(SFX_SPEEDUP, 0); }
    g->state = GS_FALL;
    if (!cell_free(g, 3, 0) || !cell_free(g, 4, 0)) { g->state = GS_DEAD; sfx(SFX_TOPOUT, 0); }
}

void germs_reset(Germs *g, int level, int speed, const uint8_t *seq, uint32_t seed, DD_View view)
{
    memset(g, 0, sizeof *g);
    g->level = level < 0 ? 0 : level > 20 ? 20 : level;
    g->speed = speed;
    g->seq = seq;
    g->rng = seed | 1u;
    g->view = view;
    place_germs(g);
    int e = seq[g->seq_pos++];
    g->next[0] = (uint8_t)(e / 3); g->next[1] = (uint8_t)(e % 3);
    spawn(g);
}

static void end_turn(Germs *g)
{
    if (g->turn_groups >= 2) {
        g->out_n = g->turn_groups > 4 ? 4 : g->turn_groups;
        memcpy(g->out_colors, g->turn_colors, sizeof g->out_colors);
    }
    g->turn_groups = g->turn_germs = 0;
    g->chain_n = 0;
    if (g->germs == 0) { g->state = GS_CLEAR; sfx(SFX_STAGE, 0); return; }
    if (g->in_n > 0) {                             /* halves sent by the other player drop in now */
        int cols[GW];
        for (int i = 0; i < GW; i++) cols[i] = i;
        for (int i = GW - 1; i > 0; i--) { int j = (int)((dd_rng(&g->rng) >> 8) % (uint32_t)(i + 1)); int t = cols[i]; cols[i] = cols[j]; cols[j] = t; }
        for (int i = 0; i < g->in_n; i++) {
            int x = cols[i];
            if (g->c[0][x].kind == GK_EMPTY) g->c[0][x] = (GCell){ GK_PILL, g->in_colors[i], GL_NONE };
        }
        g->in_n = 0;
        g->hit_t = 20;
        sfx(SFX_JUNK, 0);
        g->state = GS_CASCADE;
        g->timer = CASCADE_FRAMES;
        return;
    }
    g->state = GS_NEXT;
    g->timer = 12;
}

/* four or more of a colour in a row or column: burst them. Returns true if anything burst. */
static bool resolve(Germs *g)
{
    uint8_t mark[GH][GW];
    memset(mark, 0, sizeof mark);
    int groups = 0;
    uint8_t gcol[16];
    for (int y = 0; y < GH; y++)
        for (int x = 0; x < GW; ) {
            if (g->c[y][x].kind == GK_EMPTY) { x++; continue; }
            int e = x + 1;
            while (e < GW && g->c[y][e].kind != GK_EMPTY && g->c[y][e].color == g->c[y][x].color) e++;
            if (e - x >= 4) { for (int k = x; k < e; k++) mark[y][k] = 1; if (groups < 16) gcol[groups] = g->c[y][x].color; groups++; }
            x = e;
        }
    for (int x = 0; x < GW; x++)
        for (int y = 0; y < GH; ) {
            if (g->c[y][x].kind == GK_EMPTY) { y++; continue; }
            int e = y + 1;
            while (e < GH && g->c[e][x].kind != GK_EMPTY && g->c[e][x].color == g->c[y][x].color) e++;
            if (e - y >= 4) { for (int k = y; k < e; k++) mark[k][x] = 1; if (groups < 16) gcol[groups] = g->c[y][x].color; groups++; }
            y = e;
        }
    if (!groups) return false;
    for (int i = 0; i < groups && i < 16; i++)
        if (g->turn_groups + i < 4) g->turn_colors[g->turn_groups + i] = gcol[i];
    g->turn_groups += groups;
    g->chain_n++;
    if (g->chain_n >= 2) g->chain_t = 70;
    int germs_hit = 0;
    for (int y = 0; y < GH; y++)
        for (int x = 0; x < GW; x++) {
            if (!mark[y][x]) continue;
            GCell *c = &g->c[y][x];
            if (c->kind == GK_GERM) {
                int n = ++g->turn_germs;
                g->score += BASE_POINTS[g->speed] << ((n > 6 ? 6 : n) - 1);
                g->germs--;
                germs_hit++;
            } else if (c->link != GL_NONE) {
                int px = x + (c->link == GL_RIGHT) - (c->link == GL_LEFT), py = y + (c->link == GL_DOWN) - (c->link == GL_UP);
                if (px >= 0 && px < GW && py >= 0 && py < GH) g->c[py][px].link = GL_NONE;
            }
            g->pop[y][x] = POP_FRAMES;
            g->popc[y][x] = (uint8_t)(c->color | (c->kind << 4));
            fx_burst(cell_cx(g, x), cell_cy(g, y), dd_germ_color(c->color), c->kind == GK_GERM ? 9 : 5, c->kind == GK_GERM ? 200.0f : 140.0f);
            *c = (GCell){ GK_EMPTY, 0, GL_NONE };
        }
    sfx(g->chain_n >= 2 ? SFX_CHAIN : SFX_POP, germs_hit);
    g->state = GS_POP;
    g->timer = POP_FRAMES;
    return true;
}

/* everything loose drops one row; pairs move together */
static bool step_fall(Germs *g)
{
    bool moved = false;
    for (int y = GH - 2; y >= 0; y--)
        for (int x = 0; x < GW; x++) {
            GCell *c = &g->c[y][x];
            if (c->kind != GK_PILL) continue;
            if (c->link == GL_NONE) {
                if (g->c[y + 1][x].kind == GK_EMPTY) { g->c[y + 1][x] = *c; *c = (GCell){ 0, 0, 0 }; moved = true; }
            } else if (c->link == GL_UP) {          /* bottom half of a standing capsule carries the top */
                if (g->c[y + 1][x].kind == GK_EMPTY && y >= 1) {
                    g->c[y + 1][x] = *c; *c = g->c[y - 1][x]; g->c[y - 1][x] = (GCell){ 0, 0, 0 }; moved = true;
                }
            } else if (c->link == GL_RIGHT && x + 1 < GW) {
                if (g->c[y + 1][x].kind == GK_EMPTY && g->c[y + 1][x + 1].kind == GK_EMPTY) {
                    g->c[y + 1][x] = *c; g->c[y + 1][x + 1] = g->c[y][x + 1];
                    *c = (GCell){ 0, 0, 0 }; g->c[y][x + 1] = (GCell){ 0, 0, 0 }; moved = true;
                }
            }
        }
    return moved;
}

static void lock_capsule(Germs *g)
{
    int p[2][2]; uint8_t oc[2], lk[2];
    germs_capsule_cells(g->x, g->y, g->o, g->col, p, oc, lk);
    bool over = false;
    for (int i = 0; i < 2; i++) {
        if (p[i][1] < 0) { over = true; continue; }
        g->c[p[i][1]][p[i][0]] = (GCell){ GK_PILL, oc[i], lk[i] };
    }
    if (over) {                                    /* a half stuck out of the top: the other half is on its own */
        for (int i = 0; i < 2; i++) if (p[i][1] >= 0) g->c[p[i][1]][p[i][0]].link = GL_NONE;
        g->state = GS_DEAD; sfx(SFX_TOPOUT, 0); return;
    }
    sfx(SFX_LOCK, 1);
    g->turn_groups = g->turn_germs = 0;
    g->chain_n = 0;
    if (!resolve(g)) end_turn(g);
}

static bool try_move(Germs *g, int dx, int dy)
{
    if (!germs_capsule_fits(g, g->x + dx, g->y + dy, g->o)) return false;
    g->x += dx; g->y += dy;
    return true;
}

static void try_rotate(Germs *g, int dir)
{
    int no = (g->o + dir + 4) & 3;
    if (no & 1) {                                  /* flat -> standing: no kick */
        if (germs_capsule_fits(g, g->x, g->y, no)) { g->o = no; sfx(SFX_ROTATE, 0); }
    } else {                                       /* standing -> flat: kick left if the right is blocked */
        if (germs_capsule_fits(g, g->x, g->y, no)) { g->o = no; sfx(SFX_ROTATE, 0); }
        else if (germs_capsule_fits(g, g->x - 1, g->y, no)) { g->x--; g->o = no; sfx(SFX_ROTATE, 0); }
    }
}

static void active_tick(Germs *g, DD_Input in)
{
    uint32_t h = in.held, p = in.pressed;
    int dir = (p & VB_LEFT) ? -1 : (p & VB_RIGHT) ? 1 : 0;
    if (dir) {
        g->das = 0;
        if (try_move(g, dir, 0)) sfx(SFX_MOVE, 0); else g->das = DAS_DELAY;
    } else if (!(h & VB_LEFT) != !(h & VB_RIGHT)) {
        int d = (h & VB_LEFT) ? -1 : 1;
        if (++g->das >= DAS_DELAY) {
            if (try_move(g, d, 0)) { g->das = DAS_DELAY - DAS_REPEAT; sfx(SFX_MOVE, 0); }
            else g->das = DAS_DELAY;
        }
    }
    if (p & VB_CW) try_rotate(g, 1);
    else if (p & VB_CCW) try_rotate(g, -1);
    if (p & VB_DOWN) g->soft_ok = true;
    bool soft = g->soft_ok && (h & VB_DOWN) && !(h & (VB_LEFT | VB_RIGHT));
    int gr = germs_gravity(g);
    int thr = soft && gr > 2 ? 2 : gr;
    if (++g->fall >= thr) {
        g->fall = 0;
        if (!try_move(g, 0, 1)) lock_capsule(g);
    }
}

void germs_update(Germs *g, DD_Input in)
{
    for (int y = 0; y < GH; y++)
        for (int x = 0; x < GW; x++) if (g->pop[y][x]) g->pop[y][x]--;
    if (g->speedup_t > 0) g->speedup_t--;
    if (g->chain_t > 0) g->chain_t--;
    if (g->hit_t > 0) g->hit_t--;
    switch (g->state) {
    case GS_FALL: active_tick(g, in); break;
    case GS_POP:
        if (--g->timer <= 0) { g->state = GS_CASCADE; g->timer = 1; }
        break;
    case GS_CASCADE:
        if (--g->timer <= 0) {
            if (step_fall(g)) g->timer = CASCADE_FRAMES;
            else if (!resolve(g)) end_turn(g);
        }
        break;
    case GS_NEXT: if (--g->timer <= 0) spawn(g); break;
    case GS_CLEAR: case GS_DEAD: break;
    }
}

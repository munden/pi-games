/* blocks.c - the BLOCKS rules: a 10x20 well, four-cell pieces, NES-era timing.
 *
 * Timing follows the 1989 console version: gravity in frames per row by level, 16/6 auto-repeat with the
 * counter kept between pieces (and "charged" when a shift is blocked), soft drop at one row per 2 frames
 * that needs a fresh press for each piece, no lock delay (a piece locks on the gravity step it cannot
 * make), no hold, no hard drop, no wall kicks, one piece of preview, entry delay 10..18 frames by the
 * height of the lock, about 18 frames for a line clear, and 40/100/300/1200 x (level+1) points.
 */
#include "dd.h"

/* Rotation states, right-handed: state 0 is the spawn orientation and state+1 is one turn clockwise.
 * Order of pieces as on the original: T J Z O S L I. */
static const int8_t SHAPES[PIECE_COUNT][4][4][2] = {
    [PIECE_T] = { { {-1,0},{0,0},{1,0},{0,1} }, { {0,-1},{-1,0},{0,0},{0,1} }, { {-1,0},{0,0},{1,0},{0,-1} }, { {0,-1},{0,0},{1,0},{0,1} } },
    [PIECE_J] = { { {-1,0},{0,0},{1,0},{1,1} }, { {0,-1},{0,0},{-1,1},{0,1} }, { {-1,-1},{-1,0},{0,0},{1,0} }, { {0,-1},{1,-1},{0,0},{0,1} } },
    [PIECE_Z] = { { {-1,0},{0,0},{0,1},{1,1} }, { {1,-1},{0,0},{1,0},{0,1} } },
    [PIECE_O] = { { {-1,0},{0,0},{-1,1},{0,1} } },
    [PIECE_S] = { { {0,0},{1,0},{-1,1},{0,1} }, { {0,-1},{0,0},{1,0},{1,1} } },
    [PIECE_L] = { { {-1,0},{0,0},{1,0},{-1,1} }, { {-1,-1},{0,-1},{0,0},{0,1} }, { {1,-1},{-1,0},{0,0},{1,0} }, { {0,-1},{0,0},{0,1},{1,1} } },
    [PIECE_I] = { { {-2,0},{-1,0},{0,0},{1,0} }, { {0,-2},{0,-1},{0,0},{0,1} } },
};
static const int NROT[PIECE_COUNT] = { 4, 4, 2, 1, 2, 4, 2 };
static const int LINE_POINTS[5] = { 0, 40, 100, 300, 1200 };
static const int JUNK_SENT[5] = { 0, 0, 1, 2, 4 };      /* versus: rows pushed to the other well */

uint32_t dd_rng(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

int  blocks_rotations(int piece) { return NROT[piece]; }

void blocks_cells(int piece, int rot, int out[4][2])
{
    rot %= NROT[piece];
    for (int i = 0; i < 4; i++) { out[i][0] = SHAPES[piece][rot][i][0]; out[i][1] = SHAPES[piece][rot][i][1]; }
}

int blocks_gravity(int level)
{
    static const int G[10] = { 48, 43, 38, 33, 28, 23, 18, 13, 8, 6 };
    if (level < 10) return G[level < 0 ? 0 : level];
    if (level <= 12) return 5;
    if (level <= 15) return 4;
    if (level <= 18) return 3;
    if (level <= 28) return 2;
    return 1;
}

/* the original's randomizer: roll 0..7; a 7 or a repeat of the last piece rolls once more over 0..6 */
void blocks_make_sequence(uint8_t *seq, int n, uint32_t seed)
{
    uint32_t s = seed | 1u;
    int prev = 7;
    for (int i = 0; i < n; i++) {
        int r = (int)((dd_rng(&s) >> 8) % 8u);
        if (r == 7 || r == prev) r = (int)((dd_rng(&s) >> 8) % 7u);
        seq[i] = (uint8_t)r;
        prev = r;
    }
}

bool blocks_fits(const Blocks *b, int piece, int rot, int px, int py)
{
    int c[4][2];
    blocks_cells(piece, rot, c);
    for (int i = 0; i < 4; i++) {
        int x = px + c[i][0], y = py + c[i][1];
        if (x < 0 || x >= BW || y >= BH) return false;
        if (y >= 0 && b->cell[y][x]) return false;          /* above the top is open space */
    }
    return true;
}

bool blocks_danger(const Blocks *b)
{
    if (b->state == BS_DEAD) return false;
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < BW; x++) if (b->cell[y][x]) return true;
    return false;
}

static int first_levelup(int s)
{
    int a = s * 10 + 10, c = s * 10 - 50;
    if (c < 100) c = 100;
    return a < c ? a : c;
}

static float cell_cx(const Blocks *b, int x) { return b->view.x + (x + 0.5f) * b->view.cell; }
static float cell_cy(const Blocks *b, int y) { return b->view.y + (y + 0.5f) * b->view.cell; }

static void apply_garbage(Blocks *b)
{
    int n = b->garbage_in > 8 ? 8 : b->garbage_in;
    if (n <= 0) return;
    b->garbage_in -= n;
    int hole = (int)((dd_rng(&b->rng) >> 8) % BW);
    bool spill = false;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < BW; x++) if (b->cell[y][x]) spill = true;
    memmove(&b->cell[0][0], &b->cell[n][0], (size_t)(BH - n) * BW);
    for (int y = BH - n; y < BH; y++)
        for (int x = 0; x < BW; x++) b->cell[y][x] = x == hole ? 0 : CELL_JUNK;
    b->hit_t = 20;
    sfx(SFX_JUNK, n);
    if (spill) { b->state = BS_DEAD; sfx(SFX_TOPOUT, 0); }
}

static void spawn(Blocks *b)
{
    apply_garbage(b);
    if (b->state == BS_DEAD) return;
    b->piece = b->next;
    b->next = b->seq[b->seq_pos++ % SEQ_LEN];
    b->rot = 0; b->px = 5; b->py = 0;
    b->fall = 0; b->soft_rows = 0; b->soft_ok = false;
    b->pieces++;
    b->state = BS_FALL;
    if (!blocks_fits(b, b->piece, b->rot, b->px, b->py)) { b->state = BS_DEAD; sfx(SFX_TOPOUT, 0); }
}

void blocks_reset(Blocks *b, int start_level, const uint8_t *seq, uint32_t seed, DD_View view)
{
    memset(b, 0, sizeof *b);
    b->seq = seq;
    b->rng = seed | 1u;
    b->view = view;
    b->level = b->start_level = start_level;
    b->next = seq[b->seq_pos++];
    spawn(b);
}

static bool try_move(Blocks *b, int dx, int dy)
{
    if (!blocks_fits(b, b->piece, b->rot, b->px + dx, b->py + dy)) return false;
    b->px += dx; b->py += dy;
    return true;
}

static void try_rotate(Blocks *b, int dir)
{
    int n = NROT[b->piece];
    if (n == 1) return;
    int r = (b->rot + dir + n) % n;
    if (blocks_fits(b, b->piece, r, b->px, b->py)) { b->rot = r; sfx(SFX_ROTATE, 0); }
}

static void lock_piece(Blocks *b)
{
    int c[4][2];
    blocks_cells(b->piece, b->rot, c);
    bool over = false;
    for (int i = 0; i < 4; i++) {
        int x = b->px + c[i][0], y = b->py + c[i][1];
        if (y < 0) { over = true; continue; }
        b->cell[y][x] = (uint8_t)(b->piece + 1);
    }
    b->score += b->soft_rows;                       /* push-down points */
    b->soft_rows = 0;
    if (over) { b->state = BS_DEAD; sfx(SFX_TOPOUT, 0); return; }
    int rows_up = BH - 1 - b->py;
    b->are = 10 + 2 * ((rows_up + 2) / 4);
    if (b->are > 18) b->are = 18;
    b->nclear = 0;
    for (int y = 0; y < BH; y++) {
        bool full = true;
        for (int x = 0; x < BW && full; x++) full = b->cell[y][x] != 0;
        if (full && b->nclear < 4) b->clear_rows[b->nclear++] = y;
    }
    sfx(SFX_LOCK, 0);
    if (b->nclear) { b->state = BS_CLEAR; b->timer = 18; b->clear_step = -1; sfx(b->nclear == 4 ? SFX_QUAD : SFX_CLEAR, b->nclear); }
    else { b->state = BS_ARE; b->timer = b->are; }
}

static void finish_clear(Blocks *b)
{
    int n = b->nclear;
    for (int k = 0; k < n; k++) {                   /* rows are in increasing y: shift everything above each one down */
        int row = b->clear_rows[k];
        memmove(&b->cell[1][0], &b->cell[0][0], (size_t)row * BW);
        memset(&b->cell[0][0], 0, BW);
    }
    b->lines += n;
    b->score += LINE_POINTS[n] * (b->level + 1);
    int t = first_levelup(b->start_level);
    int lv = b->lines < t ? b->start_level : b->start_level + 1 + (b->lines - t) / 10;
    if (lv > b->level) { b->level = lv; b->levelup_t = 90; sfx(SFX_LEVEL, lv); }
    int send = JUNK_SENT[n];
    int cancel = send < b->garbage_in ? send : b->garbage_in;   /* clearing first cancels junk on its way in */
    b->garbage_in -= cancel;
    b->garbage_out += send - cancel;
    if (n == 4) b->quad_t = 80;
    b->last_clear = n;
    b->nclear = 0;
    b->state = BS_ARE;
    b->timer = b->are;
}

static void active_tick(Blocks *b, DD_Input in)
{
    uint32_t h = in.held, p = in.pressed;
    /* shift: a tap moves at once and restarts the counter; holding repeats after 16 then every 6 */
    int dir = (p & VB_LEFT) ? -1 : (p & VB_RIGHT) ? 1 : 0;
    if (dir) {
        b->das = 0;
        if (try_move(b, dir, 0)) sfx(SFX_MOVE, 0); else b->das = DAS_DELAY;
    } else if (!(h & VB_LEFT) != !(h & VB_RIGHT)) {
        int d = (h & VB_LEFT) ? -1 : 1;
        if (++b->das >= DAS_DELAY) {
            if (try_move(b, d, 0)) { b->das = DAS_DELAY - DAS_REPEAT; sfx(SFX_MOVE, 0); }
            else b->das = DAS_DELAY;
        }
    }
    if (p & VB_CW) try_rotate(b, 1);
    else if (p & VB_CCW) try_rotate(b, -1);

    if (p & VB_DOWN) b->soft_ok = true;
    bool soft = b->soft_ok && (h & VB_DOWN) && !(h & (VB_LEFT | VB_RIGHT));
    if (!soft) b->soft_rows = 0;
    int g = blocks_gravity(b->level);
    int thr = soft && g > 2 ? 2 : g;
    if (++b->fall >= thr) {
        b->fall = 0;
        if (try_move(b, 0, 1)) { if (soft) b->soft_rows++; }
        else lock_piece(b);
    }
}

void blocks_update(Blocks *b, DD_Input in)
{
    if (b->quad_t > 0) b->quad_t--;
    if (b->levelup_t > 0) b->levelup_t--;
    if (b->hit_t > 0) b->hit_t--;
    switch (b->state) {
    case BS_FALL: active_tick(b, in); break;
    case BS_CLEAR: {
        /* five steps from the middle outwards, one every 4 frames; sparks as each pair of columns goes */
        int step = (18 - b->timer) / 4;
        if (step > 4) step = 4;
        if (step != b->clear_step) {
            b->clear_step = step;
            for (int k = 0; k < b->nclear; k++) {
                int y = b->clear_rows[k];
                int xs[2] = { 4 - step, 5 + step };
                for (int j = 0; j < 2; j++) {
                    int x = xs[j];
                    int v = b->cell[y][x];
                    fx_burst(cell_cx(b, x), cell_cy(b, y), dd_piece_color(v ? v - 1 : 0), b->nclear == 4 ? 7 : 4, b->nclear == 4 ? 220.0f : 150.0f);
                }
            }
        }
        if (--b->timer <= 0) finish_clear(b);
        break;
    }
    case BS_ARE: if (--b->timer <= 0) spawn(b); break;
    case BS_DEAD: break;
    }
}

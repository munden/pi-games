/* ai.c - a modest computer player for the title-screen demo (and for long headless test runs).
 * It picks a placement when a piece appears, then taps rotate / left / right like a person would and
 * holds down once it is lined up. It is deliberately not perfect. */
#include "dd.h"

/* turn held bits into a press pattern: a button already held last tick is released first */
static DD_Input emit(DD_Bot *bot, uint32_t want)
{
    uint32_t held = want & ~(bot->prev & (VB_CW | VB_CCW | VB_LEFT | VB_RIGHT));   /* taps need a release */
    held |= want & bot->prev & VB_DOWN;                                              /* down may stay held */
    if ((want & VB_DOWN) && !(bot->prev & VB_DOWN)) held |= VB_DOWN;
    DD_Input in = { held, held & ~bot->prev };
    bot->prev = held;
    return in;
}

/* ---------------------------------------------------------------- BLOCKS */
static float eval_board(uint8_t cell[BH][BW], int *lines_out)
{
    int lines = 0;
    for (int y = 0; y < BH; y++) {                 /* take full rows out first, as the game will */
        bool full = true;
        for (int x = 0; x < BW && full; x++) full = cell[y][x] != 0;
        if (!full) continue;
        lines++;
        memmove(&cell[1][0], &cell[0][0], (size_t)y * BW);
        memset(&cell[0][0], 0, BW);
    }
    int heights[BW], holes = 0, agg = 0, bump = 0;
    for (int x = 0; x < BW; x++) {
        int h = 0;
        for (int y = 0; y < BH; y++) if (cell[y][x]) { h = BH - y; break; }
        heights[x] = h; agg += h;
        bool seen = false;
        for (int y = 0; y < BH; y++) { if (cell[y][x]) seen = true; else if (seen) holes++; }
    }
    for (int x = 0; x + 1 < BW; x++) bump += abs(heights[x] - heights[x + 1]);
    *lines_out = lines;
    return -0.51f * (float)agg + 0.76f * (float)lines - 0.36f * (float)holes - 0.18f * (float)bump;
}

static void plan_blocks(DD_Bot *bot, const Blocks *b)
{
    float best = -1e9f;
    bot->target_rot = b->rot; bot->target_x = b->px;
    static uint8_t tmp[BH][BW];
    for (int r = 0; r < blocks_rotations(b->piece); r++) {
        if (!blocks_fits(b, b->piece, r, b->px, b->py)) continue;
        for (int x = -2; x < BW + 2; x++) {
            /* reachable: slide sideways at the current row */
            bool ok = true;
            int step = x > b->px ? 1 : -1;
            for (int cx = b->px; cx != x && ok; cx += step) ok = blocks_fits(b, b->piece, r, cx + step, b->py);
            if (!ok || !blocks_fits(b, b->piece, r, x, b->py)) continue;
            int y = b->py;
            while (blocks_fits(b, b->piece, r, x, y + 1)) y++;
            memcpy(tmp, b->cell, sizeof tmp);
            int c[4][2];
            blocks_cells(b->piece, r, c);
            bool above = false;
            for (int i = 0; i < 4; i++) {
                int yy = y + c[i][1];
                if (yy < 0) above = true; else tmp[yy][x + c[i][0]] = 1;
            }
            if (above) continue;
            int lines;
            float s = eval_board(tmp, &lines);
            s += (float)(dd_rng(&bot->rng) & 7) * 0.01f;    /* a little variety */
            if (s > best) { best = s; bot->target_rot = r; bot->target_x = x; }
        }
    }
    bot->planned = true;
}

DD_Input bot_blocks(DD_Bot *bot, const Blocks *b)
{
    if (b->state != BS_FALL) { bot->planned = false; return emit(bot, 0); }
    if (bot->piece_id != b->pieces) { bot->piece_id = b->pieces; bot->planned = false; bot->wait = 6; }
    if (bot->wait > 0) { bot->wait--; return emit(bot, 0); }
    if (!bot->planned) plan_blocks(bot, b);
    uint32_t want = 0;
    if (b->rot != bot->target_rot) want |= VB_CW;
    else if (b->px < bot->target_x) want |= VB_RIGHT;
    else if (b->px > bot->target_x) want |= VB_LEFT;
    else want |= VB_DOWN;
    return emit(bot, want);
}

/* ---------------------------------------------------------------- GERMS */
static int run_len(const Germs *g, uint8_t col, int x, int y, int dx, int dy, const int ex[2][2], const uint8_t ec[2])
{
    int n = 0;
    for (int k = 1; k < 8; k++) {
        int nx = x + dx * k, ny = y + dy * k;
        if (nx < 0 || nx >= GW || ny < 0 || ny >= GH) break;
        int c = -1;
        if (g->c[ny][nx].kind != GK_EMPTY) c = g->c[ny][nx].color;
        for (int i = 0; i < 2; i++) if (ex[i][0] == nx && ex[i][1] == ny) c = ec[i];
        if (c != col) break;
        n++;
    }
    return n;
}

static void plan_germs(DD_Bot *bot, const Germs *g)
{
    float best = -1e9f;
    bot->target_rot = g->o; bot->target_x = g->x;
    for (int o = 0; o < 4; o++)
        for (int x = -1; x < GW; x++) {
            if (!germs_capsule_fits(g, x, g->y, o)) continue;
            bool ok = true;
            int step = x > g->x ? 1 : -1;
            for (int cx = g->x; cx != x && ok; cx += step) ok = germs_capsule_fits(g, cx + step, g->y, o);
            if (!ok) continue;
            int y = g->y;
            while (germs_capsule_fits(g, x, y + 1, o)) y++;
            int p[2][2]; uint8_t oc[2], lk[2];
            germs_capsule_cells(x, y, o, g->col, p, oc, lk);
            if (p[0][1] < 0 || p[1][1] < 0) continue;
            float s = (float)y * 0.6f;
            for (int i = 0; i < 2; i++) {
                int h = 1 + run_len(g, oc[i], p[i][0], p[i][1], 1, 0, p, oc) + run_len(g, oc[i], p[i][0], p[i][1], -1, 0, p, oc);
                int v = 1 + run_len(g, oc[i], p[i][0], p[i][1], 0, 1, p, oc) + run_len(g, oc[i], p[i][0], p[i][1], 0, -1, p, oc);
                s += (float)(h * h + v * v);
                if (h >= 4 || v >= 4) s += 60.0f;
                int by = p[i][1] + 1;                      /* resting on a different colour buries it */
                if (by < GH && g->c[by][p[i][0]].kind != GK_EMPTY && g->c[by][p[i][0]].color != oc[i]) s -= 4.0f;
            }
            if (oc[0] == oc[1] && (o & 1)) s += 1.0f;
            s += (float)(dd_rng(&bot->rng) % 100u) * 0.03f;   /* so two demo players do not play the same game */
            if (s > best) { best = s; bot->target_rot = o; bot->target_x = x; }
        }
    bot->planned = true;
}

DD_Input bot_germs(DD_Bot *bot, const Germs *g)
{
    if (g->state != GS_FALL) { bot->planned = false; return emit(bot, 0); }
    if (bot->piece_id != g->caps) { bot->piece_id = g->caps; bot->planned = false; bot->wait = 8; }
    if (bot->wait > 0) { bot->wait--; return emit(bot, 0); }
    if (!bot->planned) plan_germs(bot, g);
    uint32_t want = 0;
    if (g->o != bot->target_rot) want |= VB_CW;
    else if (g->x < bot->target_x) want |= VB_RIGHT;
    else if (g->x > bot->target_x) want |= VB_LEFT;
    else want |= VB_DOWN;
    return emit(bot, want);
}

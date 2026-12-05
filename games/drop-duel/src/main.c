/* Drop Duel - two falling-piece puzzles with NES-era timing, for one player or two side by side.
 * Controller only (AGENTS.md section 3a): with no controller it shows a picture asking for one.
 *
 *   BLOCKS  stack four-cell pieces in a 10x20 well and clear rows. 2P: clearing 2/3/4 rows pushes 1/2/4 rows
 *           of junk into the other well; first to top out loses the round.
 *   GERMS   clear every germ from an 8x16 tank by lining up four of a colour with capsules. 2P: a turn with
 *           two or more matches drops halves into the other tank; first to clear their germs wins the round.
 *   Versus matches are first to 3 rounds. Solo keeps a best score per mode.
 *
 * Controls: d-pad or left stick moves, down drops faster, B / Y turn clockwise, A / X turn the other way,
 * START pauses (music on/off and quit are in the pause menu). Hold START + BACK for 2 s to leave (SDK).
 * Files: main.c (menus, match flow, HUD)  blocks.c / germs.c (rules)  ai.c (demo player)  draw.c  sound.c
 */
#include "dd.h"

#include <stdarg.h>
#include <stdio.h>

enum { ST_TITLE, ST_MENU, ST_SETUP, ST_READY, ST_PLAY, ST_PAUSE, ST_ROUND, ST_MATCH, ST_OVER, ST_STAGE, ST_DEMO };
enum { MODE_BLOCKS, MODE_GERMS };
#define WINS_NEEDED 3
#define DEMO_IDLE_TICKS 900
#define DEMO_LENGTH 2700

typedef struct {
    int pad;
    int level, speed;                              /* chosen in setup */
    int sel;                                       /* setup row */
    bool ready;
    int wins;
    Blocks b;
    Germs g;
    DD_Bot bot;
} Player;

typedef struct { uint32_t magic, best_blocks, best_germs, music; } Save;
#define SAVE_MAGIC 0x44444431u                    /* "DDD1" */

static Player P[2];
static int state, st_t, mode, nplayers = 1, menu_sel, owner_pad = -1, pause_sel, pause_by, round_winner, demo_mode;
static bool music_on = true, new_best, disconnected;
static Save save;
static uint8_t seq_b[SEQ_LEN], seq_g[CAPSEQ_LEN];
static uint32_t pad_held[PG_MAX_PADS], pad_press[PG_MAX_PADS];
static int pad_rep[PG_MAX_PADS];
static float tsec;

/* ---------------------------------------------------------------- controllers */
static uint32_t read_pad(int i)
{
    const PG_Pad *p = pg_pad(i);
    if (!p->connected) return 0;
    uint32_t h = p->held, b = 0;
    if (h & PG_PAD_LEFT) b |= VB_LEFT;
    if (h & PG_PAD_RIGHT) b |= VB_RIGHT;
    if (h & PG_PAD_UP) b |= VB_UP;
    if (h & PG_PAD_DOWN) b |= VB_DOWN;
    float ax = fabsf(p->lx), ay = fabsf(p->ly);    /* the stick counts along its stronger axis only */
    if (ax > 0.5f && ax >= ay) b |= p->lx < 0 ? VB_LEFT : VB_RIGHT;
    if (ay > 0.5f && ay > ax) b |= p->ly < 0 ? VB_UP : VB_DOWN;
    if (h & (PG_PAD_B | PG_PAD_Y)) b |= VB_CW;
    if (h & (PG_PAD_A | PG_PAD_X)) b |= VB_CCW;
    if (h & PG_PAD_START) b |= VB_START;
    if (h & PG_PAD_A) b |= VB_OK;
    if (h & PG_PAD_B) b |= VB_BACK;
    return b;
}

static void pads_tick(void)
{
    for (int i = 0; i < PG_MAX_PADS; i++) {
        uint32_t h = read_pad(i);
        pad_press[i] = h & ~pad_held[i];
        pad_held[i] = h;
        if (h & (VB_LEFT | VB_RIGHT | VB_UP | VB_DOWN)) pad_rep[i]++; else pad_rep[i] = 0;
    }
}

static bool pad_on(int i) { return i >= 0 && i < PG_MAX_PADS && pg_pad(i)->connected; }
static int  pads_connected(void) { int n = 0; for (int i = 0; i < PG_MAX_PADS; i++) n += pad_on(i); return n; }
static int  any_press(uint32_t mask) { for (int i = 0; i < PG_MAX_PADS; i++) if (pad_press[i] & mask) return i; return -1; }

/* menu direction with auto-repeat: -1 / +1 for left/right (or up/down), 0 otherwise */
static int menu_axis(int pad, uint32_t neg, uint32_t pos)
{
    if (pad < 0 || pad >= PG_MAX_PADS) return 0;
    if (pad_press[pad] & neg) return -1;
    if (pad_press[pad] & pos) return 1;
    int r = pad_rep[pad];
    if (r >= 18 && (r - 18) % 5 == 0) { if (pad_held[pad] & neg) return -1; if (pad_held[pad] & pos) return 1; }
    return 0;
}

static DD_Input player_input(int i)
{
    int p = P[i].pad;
    if (p < 0 || p >= PG_MAX_PADS) return (DD_Input){ 0, 0 };
    return (DD_Input){ pad_held[p], pad_press[p] };
}

static int other_pad(int not_this)
{
    for (int i = 0; i < PG_MAX_PADS; i++) if (i != not_this && pad_on(i)) return i;
    return -1;
}

/* ---------------------------------------------------------------- layout */
static DD_View view_for(int player)
{
    if (mode == MODE_BLOCKS) {
        if (nplayers == 1) return (DD_View){ 360, 30, 24 };
        return player == 0 ? (DD_View){ 96, 30, 24 } : (DD_View){ 624, 30, 24 };
    }
    if (nplayers == 1) return (DD_View){ 368, 66, 28 };
    return player == 0 ? (DD_View){ 100, 66, 28 } : (DD_View){ 636, 66, 28 };
}

/* ---------------------------------------------------------------- flow */
static void set_state(int s) { state = s; st_t = 0; }

static void load_save(void)
{
    Save s;
    if (pg_load("best", &s, sizeof s) && s.magic == SAVE_MAGIC) save = s;
    else save = (Save){ SAVE_MAGIC, 0, 0, 1 };
    music_on = save.music != 0;
}

static void write_save(void) { save.magic = SAVE_MAGIC; save.music = music_on; pg_save("best", &save, sizeof save); }

static void start_round(void)
{
    uint32_t seed = pg_rand() | 1u;
    blocks_make_sequence(seq_b, SEQ_LEN, seed);
    germs_make_sequence(seq_g, CAPSEQ_LEN, seed * 2654435761u);
    for (int i = 0; i < nplayers; i++) {
        if (mode == MODE_BLOCKS) blocks_reset(&P[i].b, P[i].level, seq_b, seed + (uint32_t)i * 977u, view_for(i));
        else germs_reset(&P[i].g, P[i].level, P[i].speed, seq_g, seed, view_for(i));   /* same seed: same tank at the same level */
        memset(&P[i].bot, 0, sizeof P[i].bot);
        P[i].bot.rng = seed + (uint32_t)i;
    }
    fx_clear();
    new_best = false;
    if (state != ST_DEMO) set_state(ST_READY);
}

static void start_match(void)
{
    for (int i = 0; i < 2; i++) P[i].wins = 0;
    start_round();
}

static struct { int mode, nplayers, level[2], speed[2]; } before_demo;   /* the menu choices the demo borrows */

static void start_demo(void)
{
    before_demo.mode = mode; before_demo.nplayers = nplayers;
    for (int i = 0; i < 2; i++) { before_demo.level[i] = P[i].level; before_demo.speed[i] = P[i].speed; }
    demo_mode = !demo_mode;
    mode = demo_mode ? MODE_BLOCKS : MODE_GERMS;
    nplayers = 2;
    P[0].level = P[1].level = 6;
    P[0].speed = P[1].speed = SPEED_MED;
    P[0].pad = P[1].pad = -1;
    sfx_mute(true);
    set_state(ST_DEMO);
    start_round();
}

static void leave_demo(void)
{
    sfx_mute(false);
    mode = before_demo.mode; nplayers = before_demo.nplayers;
    for (int i = 0; i < 2; i++) { P[i].level = before_demo.level[i]; P[i].speed = before_demo.speed[i]; P[i].wins = 0; }
    fx_clear();
    set_state(ST_TITLE);
}

static bool player_dead(int i) { return mode == MODE_BLOCKS ? P[i].b.state == BS_DEAD : P[i].g.state == GS_DEAD; }
static bool player_cleared(int i) { return mode == MODE_GERMS && P[i].g.state == GS_CLEAR; }
static int  player_score(int i) { return mode == MODE_BLOCKS ? P[i].b.score : P[i].g.score; }

static void exchange_garbage(void)
{
    if (nplayers < 2) { P[0].b.garbage_out = 0; P[0].g.out_n = 0; return; }
    for (int i = 0; i < 2; i++) {
        Player *me = &P[i], *op = &P[1 - i];
        if (mode == MODE_BLOCKS && me->b.garbage_out > 0) {
            op->b.garbage_in += me->b.garbage_out;
            if (op->b.garbage_in > 20) op->b.garbage_in = 20;
            if (op->pad >= 0) pg_pad_rumble(op->pad, 0.5f, 0.2f, 160);
            me->b.garbage_out = 0;
        }
        if (mode == MODE_GERMS && me->g.out_n > 0) {
            for (int k = 0; k < me->g.out_n && op->g.in_n < 4; k++) op->g.in_colors[op->g.in_n++] = me->g.out_colors[k];
            if (op->pad >= 0) pg_pad_rumble(op->pad, 0.4f, 0.2f, 140);
            me->g.out_n = 0;
        }
    }
}

static void check_round_end(void)
{
    if (nplayers == 1) {
        if (player_dead(0)) {
            uint32_t s = (uint32_t)player_score(0);
            uint32_t *best = mode == MODE_BLOCKS ? &save.best_blocks : &save.best_germs;
            if (s > *best) { *best = s; new_best = true; write_save(); }
            pg_log("drop-duel: game over mode=%s score=%u level=%d lines=%d pieces=%d", mode == MODE_BLOCKS ? "blocks" : "germs", s,
                   mode == MODE_BLOCKS ? P[0].b.level : P[0].g.level, P[0].b.lines, mode == MODE_BLOCKS ? P[0].b.pieces : P[0].g.caps);
            set_state(ST_OVER);
        } else if (player_cleared(0)) {
            pg_log("drop-duel: stage clear level=%d score=%d caps=%d", P[0].g.level, P[0].g.score, P[0].g.caps);
            set_state(ST_STAGE);
        }
        return;
    }
    bool d0 = player_dead(0) || player_cleared(1), d1 = player_dead(1) || player_cleared(0);
    if (!d0 && !d1) return;
    round_winner = d0 && d1 ? -1 : d0 ? 1 : 0;
    if (state == ST_DEMO) { st_t = DEMO_LENGTH - 150; return; }
    if (round_winner >= 0) P[round_winner].wins++;
    pg_log("drop-duel: round over mode=%s winner=%d wins=%d-%d scores=%d,%d", mode == MODE_BLOCKS ? "blocks" : "germs", round_winner + 1,
           P[0].wins, P[1].wins, player_score(0), player_score(1));
    sfx(SFX_WIN, 0);
    set_state(round_winner >= 0 && P[round_winner].wins >= WINS_NEEDED ? ST_MATCH : ST_ROUND);
}

static void play_tick(bool bots)
{
    for (int i = 0; i < nplayers; i++) {
        DD_Input in = bots ? (mode == MODE_BLOCKS ? bot_blocks(&P[i].bot, &P[i].b) : bot_germs(&P[i].bot, &P[i].g)) : player_input(i);
        if (mode == MODE_BLOCKS) blocks_update(&P[i].b, in); else germs_update(&P[i].g, in);
    }
    exchange_garbage();
    check_round_end();
}

static bool any_danger(void)
{
    if (state != ST_PLAY) return false;
    for (int i = 0; i < nplayers; i++)
        if (mode == MODE_BLOCKS ? blocks_danger(&P[i].b) : germs_danger(&P[i].g)) return true;
    return false;
}

/* ---------------------------------------------------------------- state updates */
static void update_title(void)
{
    int p = any_press(VB_START | VB_OK);
    if (p >= 0) { owner_pad = p; menu_sel = 0; sfx(SFX_SELECT, 0); set_state(ST_MENU); return; }
    if (st_t >= DEMO_IDLE_TICKS) start_demo();
}

static void update_menu(void)
{
    if (!pad_on(owner_pad)) { owner_pad = -1; set_state(ST_TITLE); return; }
    int dy = menu_axis(owner_pad, VB_UP, VB_DOWN);
    if (dy) { menu_sel = (menu_sel + dy + 4) % 4; sfx(SFX_MENU, 0); }
    int dx = menu_axis(owner_pad, VB_LEFT, VB_RIGHT);
    if (dx && pad_press[owner_pad] & (VB_LEFT | VB_RIGHT)) {
        if (menu_sel == 0) { mode ^= 1; sfx(SFX_MENU, 0); }
        if (menu_sel == 1) { nplayers = nplayers == 1 ? 2 : 1; sfx(SFX_MENU, 0); }
        if (menu_sel == 2) { music_on = !music_on; write_save(); sfx(SFX_MENU, 0); }
    }
    uint32_t pr = pad_press[owner_pad];
    if (pr & VB_BACK) { sfx(SFX_BACK, 0); set_state(ST_TITLE); return; }
    if ((pr & VB_OK) && menu_sel < 3) {
        if (menu_sel == 0) mode ^= 1;
        if (menu_sel == 1) nplayers = nplayers == 1 ? 2 : 1;
        if (menu_sel == 2) { music_on = !music_on; write_save(); }
        sfx(SFX_MENU, 0);
        return;
    }
    if ((pr & VB_START) || ((pr & VB_OK) && menu_sel == 3)) {
        if (nplayers == 2 && other_pad(owner_pad) < 0) { sfx(SFX_BACK, 0); return; }
        P[0].pad = owner_pad;
        P[1].pad = nplayers == 2 ? other_pad(owner_pad) : -1;
        for (int i = 0; i < 2; i++) {
            P[i].ready = false; P[i].sel = 0;
            if (P[i].level > (mode == MODE_BLOCKS ? 19 : germs_max_level())) P[i].level = 0;
        }
        sfx(SFX_SELECT, 0);
        set_state(ST_SETUP);
    }
}

static void update_setup(void)
{
    for (int i = 0; i < nplayers; i++) {
        Player *pl = &P[i];
        if (!pad_on(pl->pad)) { set_state(ST_MENU); return; }
        uint32_t pr = pad_press[pl->pad];
        int rows = mode == MODE_GERMS ? 2 : 1;
        if (!pl->ready) {
            int dy = menu_axis(pl->pad, VB_UP, VB_DOWN);
            if (dy && rows > 1) { pl->sel = (pl->sel + dy + rows) % rows; sfx(SFX_MENU, 0); }
            int dx = menu_axis(pl->pad, VB_LEFT, VB_RIGHT);
            if (dx) {
                if (pl->sel == 0) {
                    int maxl = mode == MODE_BLOCKS ? 19 : germs_max_level();
                    pl->level = (pl->level + dx + maxl + 1) % (maxl + 1);
                } else pl->speed = (pl->speed + dx + 3) % 3;
                sfx(SFX_MENU, 0);
            }
            if (pr & (VB_OK | VB_START)) { pl->ready = true; sfx(SFX_SELECT, 0); }
            else if (pr & VB_BACK) { sfx(SFX_BACK, 0); if (i == 0) { set_state(ST_MENU); return; } }
        } else if (pr & VB_BACK) { pl->ready = false; sfx(SFX_BACK, 0); }
    }
    bool all = true;
    for (int i = 0; i < nplayers; i++) all = all && P[i].ready;
    if (all && st_t > 10) start_match();
}

static void update_play(void)
{
    for (int i = 0; i < nplayers; i++)
        if (!pad_on(P[i].pad)) { disconnected = true; pause_by = i; pause_sel = 0; sfx(SFX_PAUSE, 0); set_state(ST_PAUSE); return; }
    for (int i = 0; i < nplayers; i++)
        if (pad_press[P[i].pad] & VB_START) { disconnected = false; pause_by = i; pause_sel = 0; sfx(SFX_PAUSE, 0); set_state(ST_PAUSE); return; }
    play_tick(false);
}

static void update_pause(void)
{
    bool all = true;
    for (int i = 0; i < nplayers; i++) all = all && pad_on(P[i].pad);
    if (!all) { disconnected = true; return; }
    if (disconnected) { disconnected = false; pause_sel = 0; }
    int pad = P[pause_by].pad;
    int dy = menu_axis(pad, VB_UP, VB_DOWN);
    if (dy) { pause_sel = (pause_sel + dy + 3) % 3; sfx(SFX_MENU, 0); }
    uint32_t pr = pad_press[pad];
    if ((pr & VB_START) || ((pr & VB_OK) && pause_sel == 0)) { sfx(SFX_SELECT, 0); set_state(ST_PLAY); return; }
    if ((pr & (VB_OK | VB_LEFT | VB_RIGHT)) && pause_sel == 1) { music_on = !music_on; write_save(); sfx(SFX_MENU, 0); }
    if ((pr & VB_OK) && pause_sel == 2) { sfx(SFX_BACK, 0); set_state(ST_MENU); }
}

static void update_after(void)
{
    if (st_t < 50) return;
    int p = -1;
    for (int i = 0; i < nplayers; i++) if (pad_press[P[i].pad] & (VB_OK | VB_START | VB_BACK)) { p = P[i].pad; break; }
    if (p < 0) return;
    uint32_t pr = pad_press[p];
    if (state == ST_ROUND && (pr & (VB_OK | VB_START))) { start_round(); return; }
    if (state == ST_STAGE && (pr & (VB_OK | VB_START))) {
        int s = P[0].g.score, lv = P[0].g.level + 1;
        P[0].level = lv > germs_max_level() ? germs_max_level() : lv;
        start_round();
        P[0].g.score = s;
        return;
    }
    if ((state == ST_OVER || state == ST_MATCH) && (pr & (VB_OK | VB_START))) { start_match(); return; }
    if (pr & VB_BACK) { set_state(ST_MENU); sfx(SFX_BACK, 0); }
}

static void update(void)
{
    tsec = pg_time();
    pads_tick();
    st_t++;
    fx_tick();
    switch (state) {
    case ST_TITLE: update_title(); break;
    case ST_MENU:  update_menu(); break;
    case ST_SETUP: update_setup(); break;
    case ST_READY: if (st_t >= 70) set_state(ST_PLAY); break;
    case ST_PLAY:  update_play(); break;
    case ST_PAUSE: update_pause(); break;
    case ST_ROUND: case ST_MATCH: case ST_OVER: case ST_STAGE: update_after(); break;
    case ST_DEMO:
        play_tick(true);
        if (any_press(VB_START | VB_OK | VB_BACK) >= 0 || st_t >= DEMO_LENGTH) leave_demo();
        break;
    }
    int tune = state == ST_TITLE || state == ST_MENU || state == ST_SETUP ? TUNE_MENU
             : state == ST_PAUSE ? TUNE_NONE
             : mode == MODE_BLOCKS ? TUNE_BLOCKS : TUNE_GERMS;
    if (state == ST_OVER || state == ST_MATCH) tune = TUNE_NONE;
    music_play(tune);
    music_tick(music_on, any_danger());
}

/* ---------------------------------------------------------------- HUD: one layout, drawn in two passes */
static SDL_Renderer *R;
static int PASS;                                   /* 0 = 3D panels and pieces, 1 = text */
static const PG_Color C_LABEL = { 150, 172, 255, 255 }, C_VALUE = { 255, 255, 255, 255 }, C_GOLD = { 255, 212, 96, 255 },
                      C_DIM = { 120, 128, 170, 255 }, C_RED = { 255, 110, 110, 255 };

static void panel(float x, float y, float w, float h) { if (PASS == 0) draw_plaque(x, y, w, h, pg_rgb(255, 255, 255)); }
static void panel_front(float x, float y, float w, float h) { if (PASS == 0) draw_plaque_z(x, y, w, h, pg_rgb(255, 255, 255), 24); }
static void txt(float x, float y, int s, PG_Color c, const char *fmt, ...) __attribute__((format(printf, 5, 6)));
static void txt(float x, float y, int s, PG_Color c, const char *fmt, ...)
{
    if (PASS != 1) return;
    char buf[96]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    text_shadow(R, x, y, s, c, buf);
}
static void txtc(float cx, float y, int s, PG_Color c, const char *fmt, ...) __attribute__((format(printf, 5, 6)));
static void txtc(float cx, float y, int s, PG_Color c, const char *fmt, ...)
{
    if (PASS != 1) return;
    char buf[96]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    text_center(R, cx, y, s, c, buf);
}

static void stat_box(float x, float y, float w, const char *label, const char *fmt, int value, PG_Color vc)
{
    panel(x, y, w, 58);
    txt(x + 12, y + 9, 2, C_LABEL, "%s", label);
    char buf[32]; snprintf(buf, sizeof buf, fmt, value);
    txt(x + w - 12 - (float)strlen(buf) * 18.0f + 3, y + 28, 3, vc, "%s", buf);
}

static void win_pips(float cx, float y, int wins)
{
    if (PASS != 0) return;
    for (int k = 0; k < WINS_NEEDED; k++)
        draw_tile(cx + ((float)k - 1.0f) * 20.0f, y, 15, wins > k ? PIECE_O : CELL_JUNK - 1, 4, wins > k ? pg_rgb(255, 255, 255) : pg_rgb(90, 90, 110));
}

static void junk_meter(float x, float bottom, float cell, int n)
{
    if (n <= 0) return;
    if (PASS == 0)
        for (int k = 0; k < n && k < 20; k++) draw_tile(x, bottom - ((float)k + 0.5f) * cell * 0.5f, cell * 0.45f, CELL_JUNK - 1, 6, pg_rgb(255, 120, 110));
}

static void hud_blocks_solo(void)
{
    const Blocks *b = &P[0].b;
    panel(650, 34, 200, 128);
    txt(664, 44, 2, C_LABEL, "NEXT");
    if (PASS == 0 && state != ST_PAUSE) draw_piece_preview(b->next, 750, 108, 24);
    stat_box(650, 176, 200, "SCORE", "%06d", b->score, C_VALUE);
    stat_box(650, 246, 200, "LINES", "%03d", b->lines, C_VALUE);
    stat_box(650, 316, 200, "LEVEL", "%02d", b->level, b->levelup_t > 0 && (b->levelup_t / 8) % 2 ? C_GOLD : C_VALUE);
    stat_box(110, 34, 220, "TOP", "%06d", (int)save.best_blocks, C_GOLD);
    panel(110, 106, 220, 44);
    txtc(220, 120, 2, C_GOLD, "BLOCKS");
    panel(110, 370, 220, 140);
    txt(124, 384, 2, C_LABEL, "B/Y");  txt(184, 384, 2, C_DIM, "TURN RIGHT");
    txt(124, 408, 2, C_LABEL, "A/X");  txt(184, 408, 2, C_DIM, "TURN LEFT");
    txt(124, 432, 2, C_LABEL, "DOWN"); txt(184, 432, 2, C_DIM, "DROP");
    txt(124, 456, 2, C_LABEL, "START"); txt(196, 456, 2, C_DIM, "PAUSE");
    txt(124, 482, 1, C_DIM, "HOLD START+BACK TO EXIT");
    if (b->quad_t > 0) { txtc(480, 236, 4, C_GOLD, "QUAD!"); }
}

static void hud_germs_solo(void)
{
    const Germs *g = &P[0].g;
    panel(428, 10, 104, 46);
    if (PASS == 0 && state != ST_PAUSE) draw_capsule_preview(g->next, 480, 33, 24);
    stat_box(650, 66, 200, "SCORE", "%07d", g->score, C_VALUE);
    stat_box(650, 136, 200, "LEVEL", "%02d", g->level, C_VALUE);
    static const char *SPD[3] = { "LOW", "MED", "HI" };
    panel(650, 206, 200, 58);
    txt(662, 215, 2, C_LABEL, "SPEED");
    txt(838 - (float)strlen(SPD[g->speed]) * 18.0f + 3, 234, 3, g->speedup_t > 0 && (g->speedup_t / 8) % 2 ? C_GOLD : C_VALUE, "%s", SPD[g->speed]);
    stat_box(650, 276, 200, "GERMS", "%02d", g->germs, C_GOLD);
    if (PASS == 0) for (int c = 0; c < 3; c++) draw_germ(690.0f + (float)c * 60.0f, 380, 44, c, tsec + (float)c, 4);
    stat_box(110, 66, 220, "TOP", "%07d", (int)save.best_germs, C_GOLD);
    panel(110, 138, 220, 44);
    txtc(220, 152, 2, C_GOLD, "GERMS");
    panel(110, 370, 220, 140);
    txt(124, 384, 2, C_LABEL, "B/Y");  txt(184, 384, 2, C_DIM, "TURN RIGHT");
    txt(124, 408, 2, C_LABEL, "A/X");  txt(184, 408, 2, C_DIM, "TURN LEFT");
    txt(124, 432, 2, C_LABEL, "DOWN"); txt(184, 432, 2, C_DIM, "DROP");
    txt(124, 456, 2, C_LABEL, "START"); txt(196, 456, 2, C_DIM, "PAUSE");
    txt(124, 482, 1, C_DIM, "HOLD START+BACK TO EXIT");
    if (g->chain_t > 0 && g->chain_n >= 2) txtc(480, 236, 3, C_GOLD, "CHAIN x%d", g->chain_n);
}

static void hud_versus(void)
{
    for (int i = 0; i < 2; i++) {
        float x = i == 0 ? 362 : 486, w = 112, cx = x + w * 0.5f;
        PG_Color pc = i == 0 ? pg_rgb(120, 200, 255) : pg_rgb(255, 150, 120);
        panel(x, 26, w, 64);
        txtc(cx, 36, 2, pc, "P%d", i + 1);
        win_pips(cx, 72, P[i].wins);
        if (mode == MODE_BLOCKS) {
            const Blocks *b = &P[i].b;
            panel(x, 98, w, 96);
            txtc(cx, 106, 2, C_LABEL, "NEXT");
            if (PASS == 0 && state != ST_PAUSE) draw_piece_preview(b->next, cx, 156, 18);
            panel(x, 202, w, 58); txtc(cx, 210, 2, C_LABEL, "SCORE"); txtc(cx, 232, 2, C_VALUE, "%06d", b->score);
            panel(x, 268, w, 58); txtc(cx, 276, 2, C_LABEL, "LINES"); txtc(cx, 298, 2, C_VALUE, "%03d", b->lines);
            panel(x, 334, w, 58); txtc(cx, 342, 2, C_LABEL, "LEVEL"); txtc(cx, 364, 2, b->levelup_t > 0 ? C_GOLD : C_VALUE, "%02d", b->level);
            junk_meter(i == 0 ? b->view.x - 34 : b->view.x + BW * b->view.cell + 34, b->view.y + BH * b->view.cell, b->view.cell, b->garbage_in);
            if (b->quad_t > 0) txtc(b->view.x + BW * b->view.cell * 0.5f, 200, 3, C_GOLD, "QUAD!");
        } else {
            const Germs *g = &P[i].g;
            panel(g->view.x + 60, 10, 104, 46);
            if (PASS == 0 && state != ST_PAUSE) draw_capsule_preview(g->next, g->view.x + 112, 33, 24);
            panel(x, 98, w, 58); txtc(cx, 106, 2, C_LABEL, "SCORE"); txtc(cx, 128, 2, C_VALUE, "%07d", g->score);
            panel(x, 164, w, 74); txtc(cx, 172, 2, C_LABEL, "GERMS"); txtc(cx, 196, 4, C_GOLD, "%02d", g->germs);
            static const char *SPD[3] = { "LOW", "MED", "HI" };
            panel(x, 246, w, 58); txtc(cx, 254, 2, C_LABEL, "LV %02d", g->level); txtc(cx, 276, 2, C_VALUE, "%s", SPD[g->speed]);
            if (PASS == 0)                         /* halves on their way in, beside the tank */
                for (int k = 0; k < g->in_n; k++)
                    draw_pill(i == 0 ? g->view.x - 36 : g->view.x + GW * g->view.cell + 36, g->view.y + 14.0f + (float)k * 24.0f, 20, g->in_colors[k], GL_NONE, 6);
            if (g->chain_t > 0 && g->chain_n >= 2) txtc(g->view.x + GW * g->view.cell * 0.5f, 220, 3, C_GOLD, "CHAIN x%d", g->chain_n);
        }
    }
    panel(362, 412, 236, 100);
    txtc(480, 424, 2, C_GOLD, mode == MODE_BLOCKS ? "BLOCKS" : "GERMS");
    txtc(480, 448, 1, C_DIM, "FIRST TO 3 WINS");
    txtc(480, 466, 1, C_DIM, "START PAUSES");
    txtc(480, 484, 1, C_DIM, "HOLD START+BACK TO EXIT");
}

static void banner(float cy, float h, const char *l1, PG_Color c1, const char *l2, const char *l3)
{
    panel_front(250, cy - h * 0.5f, 460, h);
    float y = cy - h * 0.5f + 18;
    txtc(480, y, 4, c1, "%s", l1);
    if (l2) txtc(480, y + 44, 2, C_VALUE, "%s", l2);
    if (l3) txtc(480, y + (l2 ? 72 : 44), 2, C_LABEL, "%s", l3);
}

static void hud_menu(void)
{
    panel(300, 286, 360, 222);
    static const char *MODES[2] = { "BLOCKS", "GERMS" };
    char line[4][40];
    snprintf(line[0], sizeof line[0], "GAME     < %s >", MODES[mode]);
    snprintf(line[1], sizeof line[1], "PLAYERS  < %d >", nplayers);
    snprintf(line[2], sizeof line[2], "MUSIC    < %s >", music_on ? "ON" : "OFF");
    snprintf(line[3], sizeof line[3], "START");
    for (int i = 0; i < 4; i++) {
        float y = 304.0f + (float)i * 40.0f;
        bool sel = menu_sel == i;
        if (sel && PASS == 0) draw_tile(326, y + 7, 16, PIECE_O, 4, pg_rgb(255, 255, 255));
        txt(348, y, 2, sel ? C_GOLD : C_VALUE, "%s", line[i]);
    }
    if (nplayers == 2 && other_pad(owner_pad) < 0) txtc(480, 464, 2, C_RED, "CONNECT A 2ND CONTROLLER");
    else txtc(480, 464, 2, C_DIM, mode == MODE_BLOCKS ? "CLEAR ROWS. 2P: SEND JUNK" : "CLEAR GERMS. 2P: SEND HALVES");
    txtc(480, 490, 1, C_DIM, "A SELECT   B BACK   START GO");
}

static void hud_setup(void)
{
    static const char *SPD[3] = { "LOW", "MED", "HI" };
    for (int i = 0; i < nplayers; i++) {
        Player *pl = &P[i];
        float w = 300, x = nplayers == 1 ? 330 : (i == 0 ? 150 : 510), cx = x + w * 0.5f;
        panel(x, 286, w, 200);
        txtc(cx, 300, 3, i == 0 ? pg_rgb(120, 200, 255) : pg_rgb(255, 150, 120), "PLAYER %d", i + 1);
        float y = 346;
        bool s0 = pl->sel == 0 && !pl->ready;
        txt(x + 30, y, 2, s0 ? C_GOLD : C_VALUE, mode == MODE_BLOCKS ? "LEVEL   < %02d >" : "LEVEL   < %02d >", pl->level);
        if (mode == MODE_GERMS) {
            bool s1 = pl->sel == 1 && !pl->ready;
            txt(x + 30, y + 30, 2, s1 ? C_GOLD : C_VALUE, "SPEED   < %s >", SPD[pl->speed]);
            int n = 4 * (pl->level + 1); if (n > 84) n = 84;
            txt(x + 30, y + 60, 2, C_DIM, "GERMS     %d", n);
        } else {
            txt(x + 30, y + 30, 2, C_DIM, "SPEED     %d FRAMES", blocks_gravity(pl->level));
        }
        if (pl->ready) txtc(cx, 446, 3, C_GOLD, "READY!");
        else txtc(cx, 452, 2, C_LABEL, "A WHEN READY");
    }
}

/* the boards, the HUD and the menus */
static void scene_main(bool menuish, bool hidden)
{
    if (menuish) {
        if (PASS == 0) draw_logo(480, state == ST_TITLE ? 168 : 146, (float)st_t / 60.0f + (state == ST_TITLE ? 0 : 5));
        if (state == ST_TITLE) {
            if (pads_connected() == 0) {
                if (PASS == 0) draw_pad_picture(480, 380, tsec);
                txtc(480, 470, 3, C_GOLD, "CONNECT A CONTROLLER");
                txtc(480, 504, 2, C_DIM, "1 OR 2 PLAYERS");
            } else {
                panel(330, 340, 300, 64);
                if ((st_t / 40) % 2 == 0) txtc(480, 358, 3, C_GOLD, "PRESS START");
                txtc(480, 430, 2, C_LABEL, "BLOCKS  -  GERMS");
                txtc(480, 456, 2, C_DIM, "SOLO OR 2 PLAYER VERSUS");
                txtc(480, 504, 1, C_DIM, "HOLD START+BACK TO EXIT");
            }
        } else if (state == ST_MENU) hud_menu();
        else hud_setup();
        return;
    }
    if (PASS == 0)
        for (int i = 0; i < nplayers; i++) {
            if (mode == MODE_BLOCKS) draw_blocks_board(&P[i].b, tsec, hidden);
            else draw_germs_board(&P[i].g, tsec, hidden);
        }
    if (nplayers == 1) { if (mode == MODE_BLOCKS) hud_blocks_solo(); else hud_germs_solo(); }
    else hud_versus();
}

/* banners and the pause menu, drawn over everything */
static void scene_overlay(void)
{
    char buf[64];
    switch (state) {
    case ST_READY: banner(260, 80, "READY", C_GOLD, NULL, NULL); break;
    case ST_PAUSE:
        if (disconnected) { snprintf(buf, sizeof buf, "RECONNECT P%d CONTROLLER", pause_by + 1); banner(260, 120, "PAUSED", C_GOLD, buf, NULL); break; }
        panel_front(300, 170, 360, 200);
        txtc(480, 186, 4, C_GOLD, "PAUSED");
        for (int i = 0; i < 3; i++) {
            const char *it[3] = { "CONTINUE", music_on ? "MUSIC  ON" : "MUSIC  OFF", "QUIT TO MENU" };
            txtc(480, 240.0f + (float)i * 36.0f, 2, pause_sel == i ? C_GOLD : C_VALUE, "%s", it[i]);
            if (pause_sel == i && PASS == 0) draw_tile(350, 247.0f + (float)i * 36.0f, 14, PIECE_O, 30, pg_rgb(255, 255, 255));
        }
        if (nplayers == 2) txtc(480, 346, 1, C_DIM, pause_by == 0 ? "P1 PAUSED THE GAME" : "P2 PAUSED THE GAME");
        break;
    case ST_ROUND:
        snprintf(buf, sizeof buf, "ROUNDS  %d - %d", P[0].wins, P[1].wins);
        banner(260, 130, round_winner < 0 ? "DRAW" : round_winner == 0 ? "P1 WINS" : "P2 WINS", C_GOLD, buf, st_t > 50 ? "A: NEXT ROUND   B: MENU" : NULL);
        break;
    case ST_MATCH:
        snprintf(buf, sizeof buf, "P%d TAKES THE MATCH %d - %d", round_winner + 1, P[round_winner].wins, P[1 - round_winner].wins);
        banner(260, 130, "VICTORY!", C_GOLD, buf, st_t > 50 ? "A: REMATCH   B: MENU" : NULL);
        break;
    case ST_OVER:
        snprintf(buf, sizeof buf, "SCORE %d", player_score(0));
        banner(260, 130, "GAME OVER", C_RED, buf, st_t > 50 ? (new_best ? "NEW BEST!  A: RETRY  B: MENU" : "A: RETRY   B: MENU") : (new_best ? "NEW BEST!" : NULL));
        break;
    case ST_STAGE:
        snprintf(buf, sizeof buf, "LEVEL %d CLEARED", P[0].g.level);
        banner(260, 130, "STAGE CLEAR!", C_GOLD, buf, st_t > 50 ? "A: NEXT LEVEL   B: MENU" : NULL);
        break;
    case ST_DEMO:
        panel_front(386, 420, 188, 74);
        txtc(480, 432, 3, C_GOLD, "DEMO");
        if ((st_t / 40) % 2 == 0) txtc(480, 466, 2, C_VALUE, "PRESS START");
        break;
    default: break;
    }
}

static void render(SDL_Renderer *r)
{
    R = r;
    PG_Camera cam = pg3d_camera_2d();
    bool menuish = state == ST_TITLE || state == ST_MENU || state == ST_SETUP;
    if (menuish) {                                 /* a slow drift on the menus only; play keeps a still camera */
        cam.eye.x += sinf(tsec * 0.25f) * 22.0f;
        cam.eye.y += sinf(tsec * 0.19f) * 10.0f;
    }
    pg3d_begin(&cam);
    draw_backdrop(tsec, menuish ? 2 : mode);
    bool hidden = state == ST_PAUSE;
    PASS = 0; scene_main(menuish, hidden);
    pg3d_flush(r);
    PASS = 1; scene_main(menuish, hidden);
    PASS = 0; scene_overlay();
    pg3d_end(r);
    PASS = 1; scene_overlay();
}

static int init(SDL_Renderer *r)
{
    pg_pad_pointer(false);                         /* the sticks are ours, never a pointer */
    if (draw_init() != 0) return -1;
    load_save();
    set_state(ST_TITLE);
    return 0;
}

static void shutdown(void) { draw_shutdown(); }

static const PG_Game game = { "drop-duel", "Drop Duel", init, update, render, shutdown };

int main(int argc, char **argv) { return pg_run(&game, argc, argv); }

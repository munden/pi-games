/* Music Station - nine real-sounding instruments in three little venues, with play-along songs that light up what to hit.
 * Touch an instrument and it plays. Pick a song (a picture) and the next thing to hit glows and waits for you.
 * Rooms are ray traced at start-up (shadows, ambient occlusion, a coloured bounce) for eight times of the day and blended live. */
#include "ms.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ songs */
#define MAX_SONG 48
typedef struct { const char *name; const char *notes; int n; uint8_t deg[MAX_SONG], dur[MAX_SONG]; } Song;
static Song songs[] = {
    { "twinkle", "C C G G A A G- F F E E D D C- G G F F E E D- G G F F E E D- C C G G A A G- F F E E D D C-", 0, {0}, {0} },
    { "ode", "E E F G G F E D C C D E E. D, D- E E F G G F E D C C D E D. C, C- D D E C D E, F, E C D E, F, E D C D G- E E F G G F E D C C D E D. C, C-", 0, {0}, {0} },
    { "lamb", "E D C D E E E- D D D- E G G- E D C D E E E E D D E D C-", 0, {0}, {0} },
    { "frere", "C D E C C D E C E F G- E F G- G, A, G, F, E C G, A, G, F, E C C G C- C G C-", 0, {0}, {0} },
    { "buns", "E D C- E D C- C, C, C, C, D, D, D, D, E D C-", 0, {0}, {0} },
    { "boat", "C C C. D, E- E. D, E. F, G- c c c G G G E E E C C C G. F, E. D, C-", 0, {0}, {0} },
    { "macdonald", "C C C G A A G- E E D D C- C C C G A A G- E E D D C- G, G, C C C G A A G- E E D D C-", 0, {0}, {0} },
    { "bridge", "G A G F E F G- D E F- E F G- G A G F E F G- D G E C-", 0, {0}, {0} },
    { "bells", "E E E- E E E- E G C. D, E- F F F. F, F E E E, E, E D D E D- G-", 0, {0}, {0} },
    { "saints", "C E F G- C E F G- C E F G E C E D- E E D D C-", 0, {0}, {0} },
};
#define N_SONGS ((int)(sizeof songs / sizeof songs[0]))

static void parse_songs(void)
{
    for (int s = 0; s < N_SONGS; s++) {
        Song *g = &songs[s];
        g->n = 0;
        for (const char *p = g->notes; *p && g->n < MAX_SONG; p++) {
            int d = -1;
            if (*p >= 'C' && *p <= 'G') d = *p - 'C'; else if (*p == 'A') d = 5; else if (*p == 'B') d = 6;
            else if (*p == 'c') d = 7; else if (*p == 'd') d = 8; else if (*p == 'e') d = 9;
            if (*p == 'A') d = 5;
            if (d < 0) continue;
            if (*p >= 'C' && *p <= 'G') d = *p - 'C'; /* C D E F G -> 0..4 */
            int dur = 2;
            if (p[1] == '-') dur = 4; else if (p[1] == ',') dur = 1; else if (p[1] == '.') dur = 3; else if (p[1] == '=') dur = 8;
            /* letters C..G map to 0,1,2,3,4 because scale degrees are consecutive white keys; A is 5, B is 6 */
            g->deg[g->n] = (uint8_t)d; g->dur[g->n] = (uint8_t)dur; g->n++;
        }
    }
}

/* ------------------------------------------------------------------ state */
enum { M_FREE, M_PICK, M_SONG, M_LISTEN };
enum { OWN_NONE = -1, OWN_INST = 100, OWN_PICK = 101, OWN_MENUBTN = 102, OWN_DEAD = 103 };
/* The only always-visible control is a small dim menu button in the bottom-left corner; it opens on a 0.8 s press-and-hold.
 * The options live in a panel: previous / next instrument, venue, time of day, songs, listen, and (in a song) free play. */
enum { B_PREV, B_NEXT, B_VENUE, B_TIME, B_SONG, B_LISTEN, B_FREE, B_CLOSE, N_BTN };
static const float btn_x[N_BTN] = { 261, 407, 553, 699, 334, 480, 626, 480 }, btn_y[N_BTN] = { 190, 190, 190, 190, 320, 320, 320, 462 };
#define BTN_R   58.0f
#define CLOSE_R 50.0f
#define MENU_X  60.0f
#define MENU_Y  480.0f
#define MENU_VIS_R 36.0f
#define MENU_HIT_R 48.0f
#define MENU_HOLD  0.8f
#define MENU_IDLE  8.0f

static MsSet sets[I_COUNT];
static PG_Sample psamp[I_COUNT][MS_ROOTS];
static float synth_ms;

static int cur_inst = I_XYLO, prev_inst = -1, venue = 0, mode = M_FREE;
static float slide = 1.0f, slide_dir = 1.0f;
static int venue_next = -1; static float vfade;              /* 0..1 dark; fading out while venue_next >= 0 */
static float day = 0.27f, day_goal = -1.0f;
static float hit[MS_NOTES], glow[MS_NOTES], glow_goal[MS_NOTES];
static float prev_hit[MS_NOTES], prev_glow[MS_NOTES]; static bool prev_down[MS_NOTES];
static bool down[MS_NOTES];
static int own[PG_MAX_TOUCH], last_note[PG_MAX_TOUCH], voice[PG_MAX_TOUCH];
static int btn_cd[N_BTN];
static bool menu_open; static float menu_fade, menu_idle, hold_t; static int hold_id = -1;
static float idle_t, dots_t = 2.6f;
static int live[24], live_n;

static int song_i = 0, step = 0;
static float celeb;
static int ls_idx, ls_tick, ls_stop_tick, ls_voice, ls_note = -1;
static struct { int tick, note; } flour[8]; static int flour_n;
static float pick_pop;

typedef struct { PG_V3 p, v; float life, life0, size, rot, spin; PG_Color c; int kind; } Spark;
#define MAX_SPARK 200
static Spark sparks[MAX_SPARK];
static int spark_head;

static SDL_Texture *song_icon[N_SONGS];

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------------ icons for the song picker (painted once) */
static void icon_bg(PG_Image *im, uint32_t top, uint32_t bot)
{
    pg_img_gradient_v(im, 0, 0, 64, 64, top, bot);
    pg_img_frame(im, 0, 0, 64, 64, 2, 0xFFE8C46Au);
    pg_img_frame(im, 2, 2, 60, 60, 1, 0x66FFFFFFu);
}
static SDL_Texture *paint_icon(SDL_Renderer *r, int s)
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    switch (s) {
    case 0:  /* twinkle: stars in the night */
        icon_bg(im, 0xFF1A2A6CU, 0xFF3A2A7AU);
        pg_img_gradient_radial(im, 32, 32, 26, 0x88FFE070u, 0x00000000u);
        pg_img_star(im, 32, 33, 20, 8.5f, 5, -0.3f, 0xFFFFD84Au); pg_img_star(im, 32, 33, 12, 5, 5, -0.3f, 0xFFFFF0A0u);
        pg_img_star(im, 12, 14, 6, 2.5f, 4, 0.2f, 0xFFFFFFFFu); pg_img_star(im, 52, 12, 5, 2, 4, 0.5f, 0xFFFFFFFFu); pg_img_star(im, 50, 52, 5, 2, 4, 0.1f, 0xFFFFFFFFu);
        break;
    case 1:  /* ode to joy: a bright sun */
        icon_bg(im, 0xFF3A9AEAU, 0xFF9AD8FFU);
        for (int i = 0; i < 12; i++) { float a = (float)i * PG_TAU / 12; pg_img_line(im, 32 + cosf(a) * 15, 32 + sinf(a) * 15, 32 + cosf(a) * 25, 32 + sinf(a) * 25, 3, 0xFFFFC21Au); }
        pg_img_disc(im, 32, 32, 14, 0xFFFFE15Au); pg_img_disc(im, 32, 32, 10, 0xFFFFF4A8u);
        pg_img_disc(im, 27, 29, 2, 0xFF7A4A10u); pg_img_disc(im, 37, 29, 2, 0xFF7A4A10u); pg_img_ring(im, 32, 33, 6, 1.6f, 0xFF7A4A10u);
        break;
    case 2:  /* mary's lamb */
        icon_bg(im, 0xFF4AA84AU, 0xFF9AD86AU);
        pg_img_rect(im, 22, 40, 4, 12, 0xFF3A2A22u); pg_img_rect(im, 40, 40, 4, 12, 0xFF3A2A22u);
        for (int i = 0; i < 7; i++) pg_img_disc(im, 20.0f + (float)(i % 4) * 8 + (float)(i / 4) * 4, 34.0f + (float)(i / 4) * 8, 9, 0xFFFFFFFFu);
        pg_img_disc(im, 46, 28, 8, 0xFF3A2A22u); pg_img_disc(im, 43, 24, 4, 0xFFFFFFFFu); pg_img_disc(im, 48, 27, 1.5f, 0xFFFFFFFFu);
        break;
    case 3:  /* frere jacques: the morning bell tower clock */
        icon_bg(im, 0xFF6A4AA8U, 0xFFE89A7AU);
        pg_img_rect(im, 20, 14, 24, 42, 0xFFB08A5AU); pg_img_disc(im, 32, 24, 11, 0xFFFFF4DAU); pg_img_ring(im, 32, 24, 11, 2, 0xFF6A4A2AU);
        pg_img_line(im, 32, 24, 32, 17, 2, 0xFF3A2A1AU); pg_img_line(im, 32, 24, 38, 27, 2, 0xFF3A2A1AU);
        pg_img_disc(im, 32, 46, 6, 0xFFE8B83AU); pg_img_rect(im, 26, 46, 12, 6, 0xFFE8B83AU);
        break;
    case 4:  /* hot cross buns: a glazed bun on a plate */
        icon_bg(im, 0xFF1F3A5AU, 0xFF4A7AA0U);
        pg_img_disc(im, 32, 45, 26, 0xFFE8E4DCU); pg_img_disc(im, 32, 44, 22, 0xFFF8F4ECU);                 /* plate */
        pg_img_disc(im, 32, 36, 20, 0xFF7A3A14U);                                                         /* bun */
        pg_img_disc(im, 32, 34, 19, 0xFFC4782CU); pg_img_disc(im, 32, 31, 15, 0xFFDC9440U);
        pg_img_gradient_radial(im, 25, 24, 12, 0x99FFE8B0u, 0x00000000u);
        pg_img_line(im, 16, 33, 48, 33, 5, 0xFFFFF8E8U); pg_img_line(im, 32, 17, 32, 49, 5, 0xFFFFF8E8U);   /* the white cross */
        pg_img_line(im, 16, 33, 48, 33, 1.5f, 0xFFE8DCC0U);
        pg_img_disc(im, 22, 22, 2, 0x88FFFFFFu); pg_img_disc(im, 46, 20, 3, 0xAAFFFFFFu);                    /* steam */
        break;
    case 5:  /* row your boat */
        icon_bg(im, 0xFFEAA85AU, 0xFF3A7ACAU);
        pg_img_disc(im, 46, 16, 7, 0xFFFFF0A0u);
        pg_img_rect(im, 0, 40, 64, 24, 0xFF2A62B0u);
        pg_img_line(im, 12, 38, 52, 38, 5, 0xFFB5552Du); pg_img_line(im, 16, 43, 48, 43, 5, 0xFF8A3A1Du);
        pg_img_line(im, 32, 38, 32, 14, 2, 0xFF3A2A1Au); pg_img_star(im, 40, 24, 9, 4, 3, 0.5f, 0xFFFFFFFFu);
        for (int i = 0; i < 5; i++) pg_img_ring(im, 8.0f + (float)i * 13, 52, 5, 1.6f, 0xAAFFFFFFu);
        break;
    case 6:  /* old macdonald: the barn */
        icon_bg(im, 0xFF6AB8F0U, 0xFFA8E08AU);
        pg_img_rect(im, 14, 28, 36, 26, 0xFFC0372Au);
        pg_img_line(im, 10, 30, 32, 12, 5, 0xFF8A2018U); pg_img_line(im, 54, 30, 32, 12, 5, 0xFF8A2018U); pg_img_rect(im, 14, 26, 36, 6, 0xFF8A2018U);
        pg_img_rect(im, 25, 36, 14, 18, 0xFFF4EAD0u); pg_img_line(im, 25, 36, 39, 54, 2, 0xFFC0372Au); pg_img_line(im, 39, 36, 25, 54, 2, 0xFFC0372Au);
        pg_img_disc(im, 48, 52, 5, 0xFFFFD84Au);
        break;
    case 7:  /* london bridge */
        icon_bg(im, 0xFF7A8AB0U, 0xFFC0C8D8U);
        pg_img_rect(im, 0, 44, 64, 20, 0xFF3A6AA8U);
        pg_img_rect(im, 8, 18, 10, 30, 0xFF8A8478U); pg_img_rect(im, 46, 18, 10, 30, 0xFF8A8478U);
        pg_img_star(im, 13, 14, 7, 1, 3, -PG_PI / 2, 0xFF6A6458U); pg_img_star(im, 51, 14, 7, 1, 3, -PG_PI / 2, 0xFF6A6458U);
        pg_img_rect(im, 14, 36, 36, 6, 0xFFA8A090U); pg_img_ring(im, 32, 46, 14, 3, 0xFFA8A090U);
        break;
    case 8:  /* jingle bells: two shiny bells with holly */
        icon_bg(im, 0xFF4A1218U, 0xFF9A2A32U);
        for (int b = 0; b < 2; b++) {
            float cx = b ? 42.0f : 24.0f, cy = b ? 30.0f : 27.0f, sc = b ? 0.9f : 1.0f;
            pg_img_disc(im, cx, cy - 2, 11 * sc, 0xFFC8901Eu);                                          /* dome */
            for (int y = 0; y < 17; y++) { float w = (11.0f + (float)y * 0.34f) * sc; pg_img_rect(im, (int)(cx - w), (int)(cy - 2 + (float)y * sc), (int)(2 * w), 2, 0xFFC8901Eu); }
            pg_img_rect(im, (int)(cx - 17 * sc), (int)(cy + 14 * sc), (int)(34 * sc), 4, 0xFF9A6A10u);   /* the lip */
            pg_img_disc(im, cx, cy + 20 * sc, 4, 0xFF6A4A10u);                                          /* clapper */
            pg_img_rect(im, (int)(cx - 8 * sc), (int)(cy - 6), 5, 20, 0x99FFF0B0u);                    /* shine */
            pg_img_disc(im, cx, cy - 13 * sc, 3, 0xFFE8C040u);
        }
        pg_img_star(im, 33, 12, 9, 3, 3, -0.5f, 0xFF2E8A3Eu); pg_img_star(im, 33, 12, 9, 3, 3, 0.6f, 0xFF3AA84Au);
        pg_img_disc(im, 33, 13, 3, 0xFFE02A2Au); pg_img_disc(im, 29, 15, 2.5f, 0xFFE02A2Au);
        pg_img_line(im, 20, 50, 46, 52, 3, 0xFFF0F0E0u);
        break;
    default: /* when the saints go marching: a drum and a flag */
        icon_bg(im, 0xFF2A3A7AU, 0xFF6A7ACAU);
        pg_img_rect(im, 14, 34, 30, 20, 0xFFC0372Au); pg_img_disc(im, 29, 34, 15, 0xFFF4EAD0u); pg_img_rect(im, 14, 34, 30, 3, 0xFFA02A20U);
        pg_img_line(im, 20, 52, 38, 36, 2, 0xFFFFF0D0u); pg_img_line(im, 38, 52, 20, 36, 2, 0xFFFFF0D0u);
        pg_img_line(im, 50, 8, 50, 40, 3, 0xFF8A6A3Au); pg_img_rect(im, 50, 8, 12, 5, 0xFFD8382Au); pg_img_rect(im, 50, 13, 12, 5, 0xFFFFFFFFu); pg_img_rect(im, 50, 18, 12, 5, 0xFFD8382Au);
        break;
    }
    SDL_Texture *t = pg_texture_from_image(r, im, true);
    pg_img_free(im);
    return t;
}

/* ------------------------------------------------------------------ sparks */
static void spawn(PG_V3 p, PG_V3 v, float life, float size, PG_Color c, int kind)
{
    Spark *s = &sparks[spark_head]; spark_head = (spark_head + 1) % MAX_SPARK;
    *s = (Spark){ p, v, life, life, size, pg_rand_range(0, PG_TAU), pg_rand_range(-4, 4), c, kind };
}
static void burst(PG_V3 p, int n, PG_Color base, float speed)
{
    if (pg_frame_ms() > 12.0f) n /= 2;
    for (int i = 0; i < n; i++) {
        float a = pg_rand_range(0, PG_TAU), sp = pg_rand_range(speed * 0.4f, speed);
        PG_Color c = pg_color_lerp(base, pg_rgb(255, 255, 255), pg_randf() * 0.5f);
        spawn(p, pg_v3(cosf(a) * sp, sinf(a) * sp + 60, pg_rand_range(-20, 40)), pg_rand_range(0.5f, 0.95f), pg_rand_range(14, 26), c, 0);
    }
}

/* ------------------------------------------------------------------ sound */
static void remember(int h)
{
    if (h <= 0) return;
    if (live_n < 24) live[live_n++] = h; else { memmove(live, live + 1, sizeof(int) * 23); live[23] = h; }
}
static void stop_all(float release_ms)
{
    for (int i = 0; i < live_n; i++) pg_sample_stop(live[i], release_ms);
    live_n = 0;
    for (int i = 0; i < PG_MAX_TOUCH; i++) voice[i] = 0;
    ls_voice = 0;
}

static int play_note(int inst, int n, float vol)
{
    float pitch = 1.0f;
    const MsSample *s = ms_pick(&sets[inst], inst, n, &pitch);
    int ri = (int)(s - sets[inst].s);
    int h = pg_sample_play(&psamp[inst][ri], pitch, ms_play_vol(inst) * vol * pg_rand_range(0.93f, 1.0f));
    remember(h);
    return h;
}

/* a note was struck (by a finger, the demo or the flourish) */
static int strike(int n, bool by_child, int touch)
{
    if (n >= g_inst[cur_inst].n) n = g_inst[cur_inst].n - 1;       /* the handpan has 8 notes */
    int h = play_note(cur_inst, n, 1.0f);
    hit[n] = 1.0f;
    PG_V3 p = inst_note_pos(cur_inst, n);
    burst(p, by_child ? 7 : 4, inst_note_color(cur_inst, n), 190);
    if (touch >= 0 && g_inst[cur_inst].held) voice[touch] = h;
    return h;
}

static void start_celebration(void)
{
    celeb = 3.4f;
    flour_n = 0;
    static const int arp[6] = { 0, 2, 4, 7, 9, 7 };
    for (int i = 0; i < 6; i++) { flour[flour_n].tick = (int)pg_ticks() + 14 + i * 8; flour[flour_n].note = arp[i]; flour_n++; }
    flour[flour_n].tick = (int)pg_ticks() + 14 + 6 * 8 + 6; flour[flour_n].note = 4; flour_n++;
    flour[flour_n].tick = (int)pg_ticks() + 14 + 6 * 8 + 6; flour[flour_n].note = 7; flour_n++;
    mode = M_FREE;
    for (int i = 0; i < MS_NOTES; i++) glow_goal[i] = 0;
}

static void song_note_hit(int n)
{
    if (mode != M_SONG) return;
    const Song *g = &songs[song_i];
    if (n != g->deg[step]) return;
    PG_V3 p = inst_note_pos(cur_inst, n);
    burst(p, 8, pg_rgb(255, 225, 120), 230);
    step++;
    if (step >= g->n) { step = 0; start_celebration(); }
}

static void set_mode_free(void)
{
    mode = M_FREE; step = 0;
    for (int i = 0; i < MS_NOTES; i++) glow_goal[i] = 0;
}

static void begin_song(int s)
{
    song_i = s; step = 0; mode = M_SONG;
    stop_all(60);
}

static void start_listen(void)
{
    stop_all(60);
    mode = M_LISTEN; ls_idx = 0; ls_tick = (int)pg_ticks() + 30; ls_stop_tick = 0; ls_note = -1;
    step = 0;
}

static void switch_instrument(int dir)
{
    if (slide < 1.0f) return;
    prev_inst = cur_inst; memcpy(prev_hit, hit, sizeof hit); memcpy(prev_glow, glow, sizeof glow); memcpy(prev_down, down, sizeof down);
    cur_inst = (cur_inst + dir + I_COUNT) % I_COUNT;
    slide = 0.0f; slide_dir = (float)dir; dots_t = 3.0f;
    stop_all(70);
    memset(hit, 0, sizeof hit); memset(glow, 0, sizeof glow); memset(down, 0, sizeof down);
    for (int i = 0; i < PG_MAX_TOUCH; i++) { own[i] = OWN_NONE; last_note[i] = -1; }
    if (mode == M_LISTEN) { mode = M_SONG; step = 0; }
}

/* ------------------------------------------------------------------ init */
static int init(SDL_Renderer *r)
{
    Uint64 t0 = SDL_GetPerformanceCounter();
    paint_all();
    inst_init();
    for (int i = 0; i < I_COUNT; i++) {
        if (ms_synth_instrument(i, &sets[i])) pg_fatal("out of memory (instrument samples)");
        for (int k = 0; k < MS_ROOTS; k++) {
            const MsSample *s = &sets[i].s[k];
            psamp[i][k] = (PG_Sample){ s->pcm, s->frames, s->rate, s->loop_start, s->loop_end };
        }
    }
    Uint64 t1 = SDL_GetPerformanceCounter();
    synth_ms = (float)((double)(t1 - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    scene_init();
    parse_songs();
    for (int i = 0; i < N_SONGS; i++) song_icon[i] = paint_icon(r, i);
    for (int i = 0; i < PG_MAX_TOUCH; i++) { own[i] = OWN_NONE; last_note[i] = -1; }
    const char *e;
    if ((e = getenv("MS_VENUE"))) venue = atoi(e) % N_VENUES;
    if ((e = getenv("MS_DAY"))) day = (float)atof(e);
    if ((e = getenv("MS_INST"))) cur_inst = atoi(e) % I_COUNT;
    if ((e = getenv("MS_AUDIT"))) inst_audit(atoi(e));            /* developer: log target sizes and gaps (2 = positions too) */
    Uint64 t2 = SDL_GetPerformanceCounter();
    pg_log("init: samples+paint %.0f ms, bake %.0f ms, total %.0f ms", (double)synth_ms, (double)scene_bake_ms(), (double)(t2 - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    return 0;
}

/* ------------------------------------------------------------------ update */
static bool in_btn(const PG_Touch *t, int b) { float dx = t->x - btn_x[b], dy = t->y - btn_y[b], R = (b == B_CLOSE ? CLOSE_R : BTN_R) + 4.0f; return dx * dx + dy * dy <= R * R; }
static bool btn_shown(int b) { return b != B_FREE || mode == M_SONG || mode == M_LISTEN; }
static bool in_menu_btn(const PG_Touch *t) { float dx = t->x - MENU_X, dy = t->y - MENU_Y; return dx * dx + dy * dy <= MENU_HIT_R * MENU_HIT_R; }

static const float PK_X0 = 157, PK_Y0 = 125, PK_STEP = 132, PK_CARD = 118;
static int pick_hit(const PG_Touch *t)
{
    for (int i = 0; i < N_SONGS; i++) {
        float x = PK_X0 + (float)(i % 5) * PK_STEP, y = PK_Y0 + (float)(i / 5) * PK_STEP;
        if (pg_touch_in(t, x - 6, y - 6, PK_CARD + 12, PK_CARD + 12)) return i;
    }
    return -1;
}

static void button_press(int b)
{
    if (btn_cd[b] > 0) return;
    btn_cd[b] = 24;
    switch (b) {
    case B_PREV: switch_instrument(-1); break;
    case B_NEXT: switch_instrument(1); break;
    case B_VENUE: if (venue_next == -1) { venue_next = (venue + 1) % N_VENUES; vfade = 0; } break;
    case B_TIME: day_goal = (floorf(day * (float)NK) + 1.0f) / (float)NK; break;
    case B_SONG: menu_open = false; stop_all(60); mode = M_PICK; pick_pop = 0; break;
    case B_LISTEN: menu_open = false; start_listen(); break;
    case B_FREE: menu_open = false; stop_all(60); set_mode_free(); break;
    case B_CLOSE: menu_open = false; break;
    }
}

static void open_menu(void)
{
    menu_open = true; menu_idle = 0;
    stop_all(60);
    if (mode == M_LISTEN) { mode = M_SONG; step = 0; }
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (t[i].state != PG_TOUCH_NONE) { own[i] = OWN_DEAD; last_note[i] = -1; }
    memset(down, 0, sizeof down);
}

static void update_touch(void)
{
    const PG_Touch *t = pg_touches();
    bool any_inst = false;
    memset(down, 0, sizeof down);
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *tc = &t[i];
        if (tc->state == PG_TOUCH_NONE) { own[i] = OWN_NONE; continue; }
        PG_V3 w; bool ok = pg3d_plane_z(tc->x, tc->y, 0, &w);
        if (tc->state == PG_TOUCH_DOWN) {
            own[i] = OWN_NONE; last_note[i] = -1; voice[i] = 0;
            if (menu_open) {                                   /* the panel: buttons, or a tap outside closes it */
                menu_idle = 0; own[i] = OWN_DEAD;
                int b = -1;
                for (int k = 0; k < N_BTN; k++) if (btn_shown(k) && in_btn(tc, k)) b = k;
                if (b >= 0) button_press(b);
                else if (!pg_touch_in(tc, 170, 105, 620, 430)) menu_open = false;
                continue;
            }
            if (mode != M_PICK && hold_id < 0 && in_menu_btn(tc)) {   /* the menu button: needs a long press, never plays a note */
                own[i] = OWN_MENUBTN; hold_id = i; hold_t = 0;
                continue;
            }
            if (mode == M_PICK) {
                int c = pick_hit(tc);
                if (c >= 0) { begin_song(c); }
                else set_mode_free();
                own[i] = OWN_PICK;
                continue;
            }
            if (slide < 1.0f || !ok) continue;
            own[i] = OWN_INST; idle_t = 0;
            if (mode == M_LISTEN) { stop_all(60); mode = M_SONG; step = 0; }
            int n = inst_hit_test(cur_inst, w.x, w.y, false);
            if (n >= 0) { strike(n, true, i); last_note[i] = n; song_note_hit(n); }
        } else if (own[i] == OWN_INST && tc->state != PG_TOUCH_UP && ok) {
            idle_t = 0;
            int n = inst_hit_test(cur_inst, w.x, w.y, true);
            if (n >= 0 && n != last_note[i]) {
                if (g_inst[cur_inst].held) { if (voice[i]) pg_sample_stop(voice[i], 80); voice[i] = 0; }
                if (g_inst[cur_inst].drag) { strike(n, true, i); song_note_hit(n); }
                last_note[i] = n;
            }
        }
        if (own[i] == OWN_INST) {
            any_inst = true;
            if (tc->state == PG_TOUCH_UP) {
                if (voice[i]) { pg_sample_stop(voice[i], 80); voice[i] = 0; }
                last_note[i] = -1;
            } else if (last_note[i] >= 0 && g_inst[cur_inst].held) down[last_note[i]] = true;
        }
    }
    if (any_inst) idle_t = 0;
    if (hold_id >= 0) {                                                  /* the press-and-hold on the menu button */
        const PG_Touch *h = &t[hold_id];
        if (h->state == PG_TOUCH_NONE || h->state == PG_TOUCH_UP || own[hold_id] != OWN_MENUBTN || !in_menu_btn(h)) {
            if (own[hold_id] == OWN_MENUBTN && h->state != PG_TOUCH_NONE) own[hold_id] = OWN_DEAD;   /* slid off: dead until released */
            hold_id = -1; hold_t = 0;
        } else {
            hold_t += PG_DT;
            if (hold_t >= MENU_HOLD) { int id = hold_id; hold_id = -1; hold_t = 0; open_menu(); own[id] = OWN_DEAD; }
        }
    }
    if (menu_open) {
        if (pg_touch_count() > 0) menu_idle = 0; else menu_idle += PG_DT;
        if (menu_idle >= MENU_IDLE) menu_open = false;
    }
    menu_fade += menu_open ? PG_DT / 0.18f : -PG_DT / 0.18f;
    menu_fade = clampf(menu_fade, 0.0f, 1.0f);
}

static void update_song_state(void)
{
    const int now = (int)pg_ticks();
    if (mode == M_SONG) {
        const Song *g = &songs[song_i];
        for (int i = 0; i < MS_NOTES; i++) glow_goal[i] = 0;
        glow_goal[g->deg[step]] = 1.0f;
        if (step + 1 < g->n && g->deg[step + 1] != g->deg[step]) glow_goal[g->deg[step + 1]] = 0.32f;
    } else if (mode == M_LISTEN) {
        const Song *g = &songs[song_i];
        for (int i = 0; i < MS_NOTES; i++) glow_goal[i] = 0;
        if (ls_stop_tick && now >= ls_stop_tick) { if (ls_voice) pg_sample_stop(ls_voice, 90); ls_voice = 0; ls_stop_tick = 0; }
        if (ls_idx < g->n && now >= ls_tick) {
            int n = g->deg[ls_idx];
            ls_voice = strike(n, false, -1);
            ls_note = n;
            float unit = 18.0f;                                                /* ticks per eighth: 100 bpm */
            if (g_inst[cur_inst].held) ls_stop_tick = now + (int)((float)g->dur[ls_idx] * unit * 0.88f);
            else ls_voice = 0;
            ls_tick = now + (int)((float)g->dur[ls_idx] * unit);
            ls_idx++;
        }
        if (ls_note >= 0) glow_goal[ls_note] = 1.0f;
        if (ls_idx >= g->n && now >= ls_tick) { mode = M_SONG; step = 0; ls_note = -1; }
    } else {
        for (int i = 0; i < MS_NOTES; i++) glow_goal[i] = 0;
        if (mode == M_FREE && idle_t > 2.0f && celeb <= 0 && !menu_open) {                   /* an inviting cue */
            int c = (int)((idle_t - 2.0f) / 1.1f) % g_inst[cur_inst].n;
            glow_goal[c] = 0.8f;
        }
    }
    for (int i = 0; i < flour_n; i++) if (flour[i].tick > 0 && now >= flour[i].tick) { strike(flour[i].note, false, -1); flour[i].tick = 0; }
}

static void update(void)
{
    const float dt = PG_DT;
    idle_t += dt;
    if (dots_t > 0) dots_t -= dt;
    for (int b = 0; b < N_BTN; b++) if (btn_cd[b] > 0) btn_cd[b]--;
    day += dt / DAY_SECONDS;
    if (day_goal >= 0) { float d = 0.05f * dt; if (day_goal - day > d) day += d; else { day = day_goal; day_goal = -1; } }
    if (day >= 1.0f) day -= 1.0f;
    if (day_goal >= 0 && day_goal >= 1.0f && day < 0.5f) { day_goal -= 1.0f; }
    scene_update(venue, day);
    if (slide < 1.0f) { slide += dt / 0.75f; if (slide >= 1.0f) { slide = 1.0f; prev_inst = -1; } }
    if (venue_next >= 0) {
        vfade += dt / 0.55f;
        if (vfade >= 1.0f) { venue = venue_next; venue_next = -2; scene_update(venue, day); }
    } else if (venue_next == -2) { vfade -= dt / 0.55f; if (vfade <= 0) { vfade = 0; venue_next = -1; } }
    update_touch();
    update_song_state();
    if (celeb > 0) {
        celeb -= dt;
        for (int k = 0; k < 2; k++) {
            PG_V3 p = pg_v3(pg_rand_range(-440, 440), 300, pg_rand_range(-20, 80));
            spawn(p, pg_v3(pg_rand_range(-40, 40), pg_rand_range(-190, -90), 0), 2.6f, pg_rand_range(14, 24), pg_hsv(pg_rand_range(0, 360), 0.7f, 1.0f), 1);
        }
        if (((int)(celeb * 60.0f)) % 28 == 0) burst(pg_v3(pg_rand_range(-300, 300), pg_rand_range(40, 200), 40), 14, pg_hsv(pg_rand_range(0, 360), 0.5f, 1.0f), 260);
    }
    for (int i = 0; i < MS_NOTES; i++) {
        hit[i] = hit[i] > 0 ? hit[i] - dt * 2.3f : 0;
        if (hit[i] < 0) hit[i] = 0;
        glow[i] += (glow_goal[i] - glow[i]) * 0.18f;
        if (prev_hit[i] > 0) prev_hit[i] -= dt * 2.3f;
    }
    for (int i = 0; i < MAX_SPARK; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->life -= dt;
        s->v.y -= (s->kind == 1 ? 40.0f : 330.0f) * dt;
        if (s->kind == 1) { s->v.x += sinf(s->life * 3.0f + s->rot) * 20 * dt; if (s->v.y < -170) s->v.y = -170; }
        s->p = pg_v3_add(s->p, pg_v3_scale(s->v, dt)); s->rot += s->spin * dt;
    }
}

/* ------------------------------------------------------------------ render */
static void glass_button(SDL_Renderer *r, int b, float x, float y, float R0, bool active)
{
    float pop = btn_cd[b] > 0 ? 1.0f + 0.08f * sinf((float)btn_cd[b] * 0.13f) : 1.0f;
    float R = R0 * pop;
    pg_glow(r, x, y, R * 1.7f, pg_rgba(120, 170, 255, active ? 120 : 50));
    pg_disc(r, x, y + 3, R + 3, pg_rgba(0, 0, 0, 90));
    pg_disc(r, x, y, R, pg_rgba(22, 26, 52, 235));
    pg_disc(r, x, y, R - 5, pg_rgba(40, 48, 92, 240));
    pg_disc(r, x, y - R * 0.38f, R * 0.62f, pg_rgba(255, 255, 255, 26));
    pg_ring(r, x, y, R - 2, 4, active ? pg_rgba(255, 220, 120, 255) : pg_rgba(150, 185, 255, 220));
}

static void tri_fill(SDL_Renderer *r, float x0, float y0, float x1, float y1, float x2, float y2, PG_Color c)
{
    for (int i = 0; i <= 16; i++) {
        float u = (float)i / 16.0f;
        float ax = x0 + (x1 - x0) * u, ay = y0 + (y1 - y0) * u, bx = x0 + (x2 - x0) * u, by = y0 + (y2 - y0) * u;
        pg_line(r, ax, ay, bx, by, 4.5f, c);
    }
}

static void draw_glyph(SDL_Renderer *r, int b, float x, float y, float t)
{
    PG_Color w = pg_rgb(255, 255, 255), g = pg_rgb(255, 214, 90);
    switch (b) {
    case B_PREV: pg_line(r, x + 10, y - 24, x - 12, y, 9, w); pg_line(r, x - 12, y, x + 10, y + 24, 9, w); break;
    case B_NEXT: pg_line(r, x - 10, y - 24, x + 12, y, 9, w); pg_line(r, x + 12, y, x - 10, y + 24, 9, w); break;
    case B_VENUE:
        if (venue == 0) {                                        /* loft: skyline */
            pg_rect(r, x - 18, y + 4, 12, 30, 0, pg_rgb(150, 200, 255)); pg_rect(r, x - 2, y - 6, 14, 50, 0, pg_rgb(190, 220, 255)); pg_rect(r, x + 17, y + 8, 12, 26, 0, pg_rgb(150, 200, 255));
            pg_disc(r, x + 12, y - 22, 4, g);
        } else if (venue == 1) {                                 /* park: a tree */
            pg_rect(r, x, y + 14, 8, 26, 0, pg_rgb(150, 100, 60)); pg_disc(r, x, y - 4, 20, pg_rgb(90, 200, 100)); pg_disc(r, x - 10, y + 4, 12, pg_rgb(70, 180, 90)); pg_disc(r, x + 10, y + 4, 12, pg_rgb(70, 180, 90));
        } else {                                                 /* home: a house */
            pg_rect(r, x, y + 8, 38, 28, 0, pg_rgb(240, 200, 150));
            pg_line(r, x - 24, y - 4, x, y - 24, 8, pg_rgb(220, 90, 70)); pg_line(r, x + 24, y - 4, x, y - 24, 8, pg_rgb(220, 90, 70));
            pg_rect(r, x, y + 16, 10, 16, 0, pg_rgb(120, 80, 50)); pg_rect(r, x + 12, y + 4, 8, 8, 0, g);
        }
        break;
    case B_TIME: {
        Key k = key_blend(day);
        if (k.star < 0.5f) {
            pg_disc(r, x, y, 15, g);
            for (int i = 0; i < 8; i++) { float a = (float)i * PG_TAU / 8 + t * 0.2f; pg_line(r, x + cosf(a) * 21, y + sinf(a) * 21, x + cosf(a) * 30, y + sinf(a) * 30, 5, g); }
        } else {
            pg_disc(r, x, y, 22, pg_rgb(230, 235, 255)); pg_disc(r, x + 10, y - 6, 19, pg_rgb(40, 48, 92));
            pg_disc(r, x + 24, y + 18, 3, w); pg_disc(r, x - 20, y - 20, 2.5f, w);
        }
        break; }
    case B_SONG:                                        /* two beamed notes */
        pg_disc(r, x - 14, y + 18, 9, w); pg_disc(r, x + 14, y + 12, 9, w);
        pg_line(r, x - 7, y + 17, x - 7, y - 22, 5, w); pg_line(r, x + 21, y + 11, x + 21, y - 28, 5, w); pg_line(r, x - 7, y - 22, x + 21, y - 28, 7, w);
        break;
    case B_LISTEN:
        tri_fill(r, x - 12, y - 24, x - 12, y + 24, x + 24, y, pg_rgb(130, 240, 150));
        break;
    case B_FREE:                                        /* a little keyboard: play freely */
        for (int k = 0; k < 4; k++) pg_rect(r, x - 24 + 16.0f * (float)k, y + 4, 13, 44, 0, w);
        for (int k = 0; k < 3; k++) pg_rect(r, x - 16 + 16.0f * (float)k, y - 6, 9, 24, 0, pg_rgb(40, 40, 60));
        break;
    case B_CLOSE:
        pg_line(r, x - 18, y - 18, x + 18, y + 18, 9, w); pg_line(r, x + 18, y - 18, x - 18, y + 18, 9, w);
        break;
    }
}

static void draw_progress(SDL_Renderer *r, float t)
{
    const Song *g = &songs[song_i];
    float frac = mode == M_LISTEN ? (float)ls_idx / (float)g->n : (float)step / (float)g->n;
    SDL_Rect dst = { 132, 6, 52, 52 };
    SDL_RenderCopy(r, song_icon[song_i], NULL, &dst);
    for (int i = 0; i < 12; i++) {
        float x = 220.0f + (float)i * 47.0f, y = 32;
        bool lit = frac >= (float)(i + 1) / 12.0f - 0.001f, cur = !lit && frac >= (float)i / 12.0f;
        PG_Color c = pg_hsv((float)i * 30.0f, 0.55f, 1.0f);
        float pulse = cur ? 1.0f + 0.12f * sinf(t * PG_TAU * 1.3f) : 1.0f;
        pg_disc(r, x, y, 17 * pulse, pg_rgba(10, 12, 30, 170));
        if (lit) { pg_glow(r, x, y, 26, pg_alpha(c, 0.5f)); pg_disc(r, x, y, 13, c); pg_disc(r, x - 3, y - 4, 5, pg_rgba(255, 255, 255, 120)); }
        else pg_ring(r, x, y, 12 * pulse, 3, pg_alpha(c, cur ? 0.95f : 0.4f));
    }
}

static void draw_picker(SDL_Renderer *r, float t)
{
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 8, 8, 22, 150);
    SDL_Rect all = { 0, 0, PG_W, PG_H };
    SDL_RenderFillRect(r, &all);
    float pw = 5 * PK_STEP - 14 + 60, ph = 2 * PK_STEP - 14 + 60;
    pg_rect(r, PG_W * 0.5f, PK_Y0 - 30 + ph * 0.5f, pw + 8, ph + 8, 0, pg_rgba(255, 214, 120, 120));
    pg_rect(r, PG_W * 0.5f, PK_Y0 - 30 + ph * 0.5f, pw, ph, 0, pg_rgba(18, 20, 44, 235));
    for (int i = 0; i < N_SONGS; i++) {
        float x = PK_X0 + (float)(i % 5) * PK_STEP, y = PK_Y0 + (float)(i / 5) * PK_STEP;
        float pop = 1.0f + 0.03f * sinf(t * 2.0f + (float)i);
        float sz = PK_CARD * pop;
        SDL_Rect d = { (int)(x + PK_CARD * 0.5f - sz * 0.5f), (int)(y + PK_CARD * 0.5f - sz * 0.5f), (int)sz, (int)sz };
        SDL_RenderCopy(r, song_icon[i], NULL, &d);
    }
}

static void draw_dots(SDL_Renderer *r)
{
    if (dots_t <= 0) return;
    float fa = clampf(dots_t, 0, 1);
    for (int i = 0; i < I_COUNT; i++) {
        float x = PG_W * 0.5f + ((float)i - (I_COUNT - 1) * 0.5f) * 26.0f;
        bool on = i == cur_inst;
        pg_disc(r, x, 522, on ? 7.0f : 4.5f, on ? pg_rgba(255, 224, 130, (uint8_t)(255 * fa)) : pg_rgba(210, 225, 255, (uint8_t)(120 * fa)));
    }
}

static void render_scene_instruments(SDL_Renderer *r, float t)
{
    (void)r;
    float e = slide < 1.0f ? slide * slide * (3 - 2 * slide) : 1.0f;
    float off_new = (1.0f - e) * 1100.0f * slide_dir, off_old = -e * 1100.0f * slide_dir;
    bool refl = scene_reflect(venue) > 0.01f;
    if (refl) {
        inst_render(cur_inst, off_new, hit, glow, down, true, t);
        if (prev_inst >= 0) inst_render(prev_inst, off_old, prev_hit, prev_glow, prev_down, true, t);
    }
    scene_floor(venue, day, t);
    float fx, fz, rx, rz, h;
    inst_footprint(cur_inst, &fx, &fz, &rx, &rz, &h);
    scene_shadow(venue, day, fx + off_new, fz, rx, rz, h);
    if (prev_inst >= 0) { inst_footprint(prev_inst, &fx, &fz, &rx, &rz, &h); scene_shadow(venue, day, fx + off_old, fz, rx, rz, h); }
    inst_render(cur_inst, off_new, hit, glow, down, false, t);
    if (prev_inst >= 0) inst_render(prev_inst, off_old, prev_hit, prev_glow, prev_down, false, t);
}

static void render(SDL_Renderer *r)
{
    float t = pg_time();
    PG_Camera cam = pg3d_camera_2d();
    cam.eye.x = sinf(t * 0.27f) * 14.0f; cam.eye.y = sinf(t * 0.19f) * 6.0f;
    pg3d_begin(&cam);
    scene_sky(venue, day);
    scene_light_instrument(venue, day);
    scene_render(venue, day, t, false);
    render_scene_instruments(r, t);
    scene_props(venue, day, t);
    for (int i = 0; i < MAX_SPARK; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        float k = s->life0 > 0 ? clampf(s->life / (s->life0 * 0.35f), 0, 1) : 0;
        if (s->kind == 1) {
            pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), s->p, s->size, s->size, s->rot, pg_alpha(s->c, k), PG3D_UNLIT | PG3D_NOFOG);
        } else {
            pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), s->p, s->size * k, s->size * k, s->rot, pg_alpha(s->c, 1.0f), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), s->p, s->size * 2.2f * k, s->size * 2.2f * k, 0, pg_alpha(s->c, 0.5f), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
    }
    const PG_Touch *tc = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        PG_V3 w;
        if ((tc[i].state == PG_TOUCH_DOWN || tc[i].state == PG_TOUCH_HELD) && own[i] == OWN_INST && pg3d_plane_z(tc[i].x, tc[i].y, 0, &w)) {
            w.z = 50;
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), w, 90, 90, 0, pg_rgba(255, 240, 200, 70), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
    }
    pg3d_end(r);

    if (mode == M_PICK) draw_picker(r, t);
    /* the small dim menu button, with a ring that fills while it is held */
    if (mode != M_PICK) {
        float prog = hold_id >= 0 ? clampf(hold_t / MENU_HOLD, 0, 1) : 0;
        pg_disc(r, MENU_X, MENU_Y, MENU_VIS_R, pg_rgba(20, 24, 48, 110));
        pg_ring(r, MENU_X, MENU_Y, MENU_VIS_R - 1, 2.5f, pg_rgba(150, 185, 255, 110));
        for (int k = 0; k < 3; k++) pg_disc(r, MENU_X - 13 + 13.0f * (float)k, MENU_Y, 3.6f, pg_rgba(255, 255, 255, 140));
        int dots = (int)(prog * 40.0f);
        for (int k = 0; k < dots; k++) {
            float a = -PG_PI * 0.5f + PG_TAU * (float)k / 40.0f;
            pg_disc(r, MENU_X + cosf(a) * (MENU_VIS_R + 8), MENU_Y + sinf(a) * (MENU_VIS_R + 8), 3.6f, pg_rgba(255, 224, 130, 235));
        }
    }
    if (menu_fade > 0.01f) {
        float f = menu_fade * menu_fade * (3 - 2 * menu_fade);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 8, 8, 22, (Uint8)(120.0f * f));
        SDL_Rect all = { 0, 0, PG_W, PG_H };
        SDL_RenderFillRect(r, &all);
        pg_rect(r, 480, 320, 628, 438, 0, pg_rgba(255, 214, 120, (uint8_t)(90 * f)));
        pg_rect(r, 480, 320, 620, 430, 0, pg_rgba(18, 20, 44, (uint8_t)(225 * f)));
        for (int b = 0; b < N_BTN; b++) {
            if (!btn_shown(b)) continue;
            float R0 = (b == B_CLOSE ? CLOSE_R : BTN_R) * (0.82f + 0.18f * f);
            glass_button(r, b, btn_x[b], btn_y[b], R0, b == B_SONG && mode != M_FREE);
            draw_glyph(r, b, btn_x[b], btn_y[b], t);
        }
    }
    if (mode == M_SONG || mode == M_LISTEN) draw_progress(r, t);
    draw_dots(r);
    if (venue_next != -1) {
        float a = clampf(vfade, 0, 1);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 14, 12, 26, (Uint8)(255.0f * a * a * (3 - 2 * a)));
        SDL_Rect all = { 0, 0, PG_W, PG_H };
        SDL_RenderFillRect(r, &all);
    }
}

static void shutdown(void)
{
    stop_all(10);
    for (int i = 0; i < N_SONGS; i++) if (song_icon[i]) SDL_DestroyTexture(song_icon[i]);
    for (int i = 0; i < I_COUNT; i++) ms_synth_free(&sets[i]);
    inst_shutdown();
    scene_shutdown();
}

static const PG_Game game = { "music-station", "Music Station", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }

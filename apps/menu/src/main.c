/* menu - the on-screen game picker for the easel. Big 3D toy blocks, one per installed game, painted with the game's icon.
 * Tap a block to play it. Touch only, no text. The menu does not start games itself: it prints the chosen id on stdout and
 * exits 0; `tools/pg menu` runs the game and then starts the menu again, so a parent leaving a game (both top corners)
 * lands back here, and leaving the menu the same way ends the loop.
 * Input list: file named by $PG_MENU_LIST, one "id<TAB>path/to/icon.bmp" per line. */
#include "pg3d.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ITEMS 32
#define PER_PAGE  8
#define MAX_SPARKS 64

typedef struct { char id[48]; PG_Tex tex; float phase; } Item;
typedef struct { PG_V3 p, v; float life, hue; } Spark;

static Item items[MAX_ITEMS];
static int n_items, page, n_pages;
static PG_Mesh *m_block, *m_wall, *m_floor, *m_arrow;
static PG_Tex t_wall, t_floor, t_arrow;
static int chosen = -1, chosen_t, idle_ticks;
static float slide;                    /* page transition 0..1 */
static int slide_dir;
static Spark sparks[MAX_SPARKS];
static int corner_hold, reveal;         /* grown-up tags: hidden until both bottom corners are held for 1.5 s */
#define REVEAL_TICKS 600
#define CORNER 96.0f       /* grown-up tags at the bottom: hold 1.5 s */
#define TAG_Y 520.0f
#define TAG_WIFI_X 225.0f
#define TAG_SETUP_X 395.0f
#define TAG_UPDATE_X 565.0f
#define TAG_PAD_X 735.0f
#define HOLD_TICKS 90
extern const PG_Game wifi_game, padmenu_game, padmap_game;
void pad_art(SDL_Renderer *r, float cx, float cy, float s, int style, uint32_t hl);

static void slot(int k, int count, float *x, float *y)
{
    int rows = count <= 4 ? 1 : 2, row = k / 4, in_row = row == 0 ? (count < 4 ? count : 4) : count - 4, col = k % 4;
    *x = ((float)col - (float)(in_row - 1) * 0.5f) * 225.0f;
    *y = rows == 1 ? -10.0f : (row == 0 ? 85.0f : -125.0f);
}

static int page_count(int p) { int c = n_items - p * PER_PAGE; return c > PER_PAGE ? PER_PAGE : c; }

static PG_Tex load_icon(const char *path)
{
    PG_Image *im = pg_img_new(128, 128, PG_RGB24(0xFFFFFF));
    SDL_Surface *s = SDL_LoadBMP(path);
    if (s) {
        SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(s);
        if (c) {
            for (int y = 0; y < 128; y++)
                for (int x = 0; x < 128; x++) {
                    int sx = x * c->w / 128, sy = y * c->h / 128;
                    im->px[y * 128 + x] = 0xFF000000u | (((const uint32_t *)((const uint8_t *)c->pixels + sy * c->pitch))[sx] & 0xFFFFFFu);
                }
            SDL_FreeSurface(c);
        }
    }
    pg_img_frame(im, 0, 0, 128, 128, 4, PG_RGB24(0xFFF4D8));
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static int load_list(void)
{
    const char *path = getenv("PG_MENU_LIST");
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) { pg_log("menu: set PG_MENU_LIST to a file of 'id<TAB>icon.bmp' lines (tools/pg menu does this)"); return 1; }
    char line[512];
    while (n_items < MAX_ITEMS && fgets(line, sizeof line, f)) {
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        char *ic = tab + 1;
        ic[strcspn(ic, "\r\n")] = 0;
        snprintf(items[n_items].id, sizeof items[n_items].id, "%.47s", line);
        items[n_items].tex = load_icon(ic);
        items[n_items].phase = (float)n_items * 1.3f;
        n_items++;
    }
    fclose(f);
    return n_items ? 0 : 1;
}

static int init(SDL_Renderer *r)
{
    (void)r;
    PG_Image *im = pg_img_new(128, 64, PG_RGB24(0xFFE9C4));
    pg_img_stripes(im, 8, 0, PG_RGB24(0xFFE9C4), PG_RGB24(0xFFD9A8));
    for (int i = 0; i < 7; i++) pg_img_star(im, 10.0f + 18.0f * (float)i, 14.0f + 22.0f * (float)(i & 1), 6, 2.5f, 5, 0.3f * (float)i, PG_RGB24(0xFFFFFF));
    pg_img_noise(im, 5, 3); pg_img_ps1(im); t_wall = pg3d_texture(im); pg_img_free(im);
    im = pg_img_new(64, 64, PG_RGB24(0xD9A05B));
    pg_img_stripes(im, 8, 0, PG_RGB24(0xD9A05B), PG_RGB24(0xC98E48));
    pg_img_rect(im, 0, 31, 64, 2, PG_ARGB(70, 90, 50, 20));
    pg_img_noise(im, 9, 7); pg_img_ps1(im); t_floor = pg3d_texture(im); pg_img_free(im);
    im = pg_img_new(32, 32, PG_RGB24(0xFFC928));
    pg_img_stripes(im, 4, 0, PG_RGB24(0xFFC928), PG_RGB24(0xFF9F1C)); pg_img_ps1(im); t_arrow = pg3d_texture(im); pg_img_free(im);

    m_block = pg_mesh_bevel_box(80, 80, 34, 14);
    m_wall = pg_mesh_quad(920, 380);
    m_floor = pg_mesh_floor(700, 520, 8, 8);
    m_arrow = pg_mesh_cone(46, 52, 12);
    pg3d_sky(pg_hex(0x7EC8FF), pg_hex(0xFFE9C2));
    pg3d_light(pg_v3(0.5f, 0.8f, 0.6f), pg_hex(0xB8B2A4), pg_hex(0x8C96B0), pg_hex(0x6A645C));
    PG_Camera cam = pg3d_camera_2d_fov(48);
    pg3d_begin(&cam);                                  /* so touches on the very first tick can be mapped */
    n_pages = 0;
    if (load_list() != 0) return 1;
    n_pages = (n_items + PER_PAGE - 1) / PER_PAGE;
    return 0;
}

static void burst(float x, float y, int n)
{
    for (int i = 0, k = 0; i < MAX_SPARKS && k < n; i++) {
        if (sparks[i].life > 0) continue;
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(70, 240);
        sparks[i] = (Spark){ pg_v3(x, y, 60), pg_v3(cosf(a) * s, sinf(a) * s + 90, 0), 1.0f, pg_rand_range(0, 360) };
        k++;
    }
}

static void update(void)
{
    if (slide > 0) slide -= PG_DT * 3.0f;
    const PG_Touch *t = pg_touches();
    bool any = false;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE) continue;
        any = true;
        if (t[i].state != PG_TOUCH_DOWN || chosen >= 0) continue;
        if (t[i].y > PG_H - CORNER && (t[i].x < CORNER || t[i].x > PG_W - CORNER)) continue;      /* grown-up corners */
        if (reveal > 0 && fabsf(t[i].y - TAG_Y) < 30) continue;
        PG_V3 w;
        if (!pg3d_plane_z(t[i].x, t[i].y, 0, &w)) continue;
        bool hit = false;
        if (n_pages > 1) {
            if (page > 0 && hypotf(w.x + 420, w.y + 20) < 80)           { page--; slide = 1; slide_dir = -1; hit = true; pg_sfx_whoosh(0.4f); }
            else if (page < n_pages - 1 && hypotf(w.x - 420, w.y + 20) < 80) { page++; slide = 1; slide_dir = 1; hit = true; pg_sfx_whoosh(0.4f); }
        }
        int cnt = page_count(page);
        for (int k = 0; k < cnt && !hit; k++) {
            float x, y;
            slot(k, cnt, &x, &y);
            if (fabsf(w.x - x) < 95 && fabsf(w.y - y) < 95) {
                chosen = page * PER_PAGE + k; chosen_t = 0; hit = true;
                pg_sfx_sparkle(0.5f); burst(x, y, 24);                 /* the one sound: a game was chosen */
            }
        }
        if (!hit) burst(w.x, w.y, 8);                                  /* a touch on nothing is silent */
    }
    idle_ticks = any ? 0 : idle_ticks + 1;
    bool bl = false, br = false;
    const char *pick = NULL;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE || t[i].state == PG_TOUCH_UP) continue;
        if (t[i].y > PG_H - CORNER && t[i].x < CORNER) bl = true;
        if (t[i].y > PG_H - CORNER && t[i].x > PG_W - CORNER) br = true;
        if (reveal > 0 && t[i].state == PG_TOUCH_DOWN && fabsf(t[i].y - TAG_Y) < 30) {
            if (fabsf(t[i].x - TAG_WIFI_X) < 80) pick = "@wifi";
            else if (fabsf(t[i].x - TAG_SETUP_X) < 80) pick = "@setup";
            else if (fabsf(t[i].x - TAG_UPDATE_X) < 80) pick = "@update";
            else if (fabsf(t[i].x - TAG_PAD_X) < 80) pick = "@pad";
        }
    }
    corner_hold = (bl && br) ? corner_hold + 1 : 0;
    if (corner_hold == HOLD_TICKS) { reveal = REVEAL_TICKS; pg_sfx_tap(0.5f); }
    if (reveal > 0) reveal--;
    if (chosen < 0 && pick) {
        printf("%s\n", pick);
        fflush(stdout);
        pg_quit();
    }
    for (int i = 0; i < MAX_SPARKS; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->v.y -= 500 * PG_DT; s->p = pg_v3_add(s->p, pg_v3_scale(s->v, PG_DT)); s->life -= PG_DT;
    }
    if (chosen >= 0 && ++chosen_t >= 40) {
        printf("%s\n", items[chosen].id);
        fflush(stdout);
        pg_quit();
    }
}

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    PG_Camera cam = pg3d_camera_2d_fov(48);
    cam.eye.x = sinf(tm * 0.35f) * 40; cam.eye.y = 40 + sinf(tm * 0.23f) * 10; cam.target.y = -20;
    pg3d_begin(&cam);
    PG_M4 mw = pg_m4_translate(0, 20, -300), mf = pg_m4_translate(0, -230, -120);
    pg3d_mesh(m_wall, t_wall, &mw, pg_rgb(255, 255, 255), PG3D_BG);
    pg3d_mesh(m_floor, t_floor, &mf, pg_rgb(255, 255, 255), PG3D_BG);

    int cnt = page_count(page);
    float ease = slide > 0 ? slide * slide : 0;
    for (int k = 0; k < cnt; k++) {
        const Item *it = &items[page * PER_PAGE + k];
        float x, y;
        slot(k, cnt, &x, &y);
        x += slide_dir * 500.0f * ease * 1.0f;                 /* slide in from the side after a page change */
        bool sel = (page * PER_PAGE + k) == chosen;
        float pop = sel ? fminf((float)chosen_t / 14.0f, 1.0f) : 0.0f;
        float bob = sinf(tm * 1.6f + it->phase) * 7.0f;
        float sc = 1.0f + 0.45f * pop;
        PG_M4 m = pg_m4_mul(pg_m4_trs2(x, y + bob + 30 * pop, 60.0f * pop, sinf(tm * 0.9f + it->phase) * 0.06f, sc, sc, sc), pg_m4_rot_y(sinf(tm * 0.7f + it->phase) * 0.28f + pop * 6.0f));
        pg3d_blob_shadow(x, -229, 0, 110 + 30 * pop, 0.45f);
        pg3d_mesh(m_block, it->tex, &m, pg_rgb(255, 255, 255), 0);
        if (k == 0 && idle_ticks > 150 && chosen < 0) {            /* hint: a pulsing star above the first block */
            float pulse = 0.5f + 0.5f * sinf(tm * 5.0f);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(x, y + 125 + 8 * pulse, 90), 56 + 10 * pulse, 56 + 10 * pulse, tm, pg_rgb(255, 224, 96), 0);
        }
    }
    if (n_pages > 1) {
        for (int side = -1; side <= 1; side += 2) {
            if ((side < 0 && page == 0) || (side > 0 && page == n_pages - 1)) continue;
            float pulse = 1.0f + 0.08f * sinf(tm * 4.0f);
            PG_M4 m = pg_m4_mul(pg_m4_translate(side * 420.0f, -20, 40), pg_m4_mul(pg_m4_rot_z(-side * PG_PI * 0.5f), pg_m4_scale(pulse, pulse, 0.7f)));
            pg3d_mesh(m_arrow, t_arrow, &m, pg_rgb(255, 255, 255), 0);
        }
        for (int p = 0; p < n_pages; p++)
            pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(((float)p - (float)(n_pages - 1) * 0.5f) * 36.0f, -205, 60), p == page ? 24 : 14, p == page ? 24 : 14, 0, p == page ? pg_rgb(255, 255, 255) : pg_rgb(255, 255, 255), 0);
    }
    for (int i = 0; i < MAX_SPARKS; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        PG_Color c = pg_hsv(s->hue, 0.55f, 1.0f);
        float k = s->life > 0.3f ? 1.0f : s->life / 0.3f;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), s->p, 30 * k, 30 * k, s->life * 4, c, 0);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), s->p, 60 * k, 60 * k, 0, pg_alpha(c, 0.6f), PG3D_ADDITIVE);
    }
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        PG_V3 w;
        if (t[i].state != PG_TOUCH_NONE && t[i].state != PG_TOUCH_UP && pg3d_plane_z(t[i].x, t[i].y, 0, &w)) {
            w.z = 80;
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), w, 140, 140, 0, pg_alpha(pg_hsv(40.0f + 60.0f * (float)i, 0.4f, 1), 0.8f), PG3D_ADDITIVE);
        }
    }
    pg3d_end(r);
    /* grown-up tags: invisible until both bottom corners have been held for 1.5 s, then shown for 10 s */
    if (corner_hold > 10 && reveal == 0) {
        float k = (float)corner_hold / HOLD_TICKS;
        pg_ring(r, 44, PG_H - 44, 12 + 26 * k, 5, pg_rgba(255, 255, 255, 170));
        pg_ring(r, PG_W - 44, PG_H - 44, 12 + 26 * k, 5, pg_rgba(255, 255, 255, 170));
    }
    if (reveal > 0) {
        const float tx[4] = { TAG_WIFI_X, TAG_SETUP_X, TAG_UPDATE_X, TAG_PAD_X };
        const char *tl[4] = { "WI-FI", "SCREEN", "UPDATE", "GAMEPAD" };
        for (int k = 0; k < 4; k++) {
            pg_rect(r, tx[k], TAG_Y - 4, 150, 44, 0, pg_rgba(30, 36, 70, 225));
            pg_text(r, tx[k] - (float)pg_text_width_px(tl[k], 3) * 0.5f, TAG_Y - 14, 3, pg_rgb(235, 240, 255), "%s", tl[k]);
        }
    }
}

static void shutdown(void)
{
    pg_mesh_free(m_block); pg_mesh_free(m_wall); pg_mesh_free(m_floor); pg_mesh_free(m_arrow);
}

static const PG_Game game = { "menu", "Games", init, update, render, shutdown };
/* Message / progress screen shown while tools/pg works. Text from $PG_MENU_MSG ('|' splits lines). If $PG_MENU_LOG names
 * a log file it is re-read twice a second: lines "== TOTAL n" and "== words" set the step, lines starting "cc " are counted
 * as build progress, and the last lines are shown, so the grown-up can see it is alive and how far it is. */
static char msg_buf[256], step_buf[64], tail[3][72];
static int  prog_n, prog_total, last_change_tick;
static long last_size = -1;

static void log_scan(void)
{
    const char *path = getenv("PG_MENU_LOG");
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return;
    char line[512];
    int n = 0; long size = 0;
    tail[0][0] = tail[1][0] = tail[2][0] = 0;
    while (fgets(line, sizeof line, f)) {
        size += (long)strlen(line);
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "== TOTAL ", 9)) { prog_total = atoi(line + 9); continue; }
        if (!strncmp(line, "== ", 3)) { snprintf(step_buf, sizeof step_buf, "%.60s", line + 3); continue; }
        const char *show = line;
        if (!strncmp(line, "cc ", 3)) {                      /* show just the file being compiled */
            n++;
            const char *c = strstr(line, " -c ");
            if (c) { show = c + 4; }
            else { const char *o = strstr(line, " -o "); if (o) show = o + 4; }
        }
        if (!line[0]) continue;
        memmove(tail[0], tail[1], sizeof tail[0]); memmove(tail[1], tail[2], sizeof tail[0]);
        snprintf(tail[2], sizeof tail[2], "%.70s", show);
        char *sp = strchr(tail[2], ' ');
        if (show != line && sp) *sp = 0;
        for (char *q = tail[2]; *q; q++) if ((unsigned char)*q < 32 || (unsigned char)*q > 126) *q = '?';
    }
    fclose(f);
    prog_n = n;
    if (size != last_size) { last_size = size; last_change_tick = (int)pg_ticks(); }
}

static int msg_init(SDL_Renderer *r) { (void)r; const char *m = getenv("PG_MENU_MSG"); snprintf(msg_buf, sizeof msg_buf, "%.250s", m ? m : "PLEASE WAIT"); return 0; }
static void msg_update(void) { if (pg_ticks() % 30 == 0) log_scan(); }
static void msg_render(SDL_Renderer *r)
{
    PG_Color w = pg_rgb(235, 240, 255), dim = pg_rgb(150, 160, 200);
    SDL_SetRenderDrawColor(r, 18, 22, 48, 255);
    SDL_RenderClear(r);
    bool has_log = getenv("PG_MENU_LOG") != NULL;
    const char *art = getenv("PG_MENU_ART");          /* ps5 | xbox: show the controller and which buttons to hold */
    char tmp[256]; snprintf(tmp, sizeof tmp, "%s", msg_buf);
    float y = art ? 24 : has_log ? 70 : 210;
    for (char *line = tmp; line; ) {
        char *bar = strchr(line, '|');
        if (bar) *bar = 0;
        pg_text(r, (PG_W - (float)pg_text_width_px(line, 3)) * 0.5f, y, 3, w, "%s", line);
        y += 36; line = bar ? bar + 1 : NULL;
    }
    if (art) {
        char buf[96];
        int secs = (int)pg_time();
        pad_art(r, 480, 300, 1.2f, !strcmp(art, "xbox") ? 1 : 0, (1u << 30) | (1u << 31));
        snprintf(buf, sizeof buf, "%s   %d:%02d", step_buf[0] ? step_buf : "STARTING", secs / 60, secs % 60);
        pg_text(r, (PG_W - (float)pg_text_width_px(buf, 2)) * 0.5f, 430, 2, pg_rgb(255, 220, 120), "%s", buf);
        pg_text(r, (PG_W - (float)pg_text_width_px(tail[2], 2)) * 0.5f, 456, 2, dim, "%s", tail[2]);
        y = 470;
    } else if (has_log) {
        char buf[96];
        int secs = (int)pg_time(), quiet = ((int)pg_ticks() - last_change_tick) / 60;
        snprintf(buf, sizeof buf, "%s", step_buf[0] ? step_buf : "STARTING");
        pg_text(r, (PG_W - (float)pg_text_width_px(buf, 3)) * 0.5f, 170, 3, pg_rgb(255, 220, 120), "%s", buf);
        pg_rect(r, 480, 240, 704, 40, 0, pg_rgb(50, 60, 110));                                   /* progress bar */
        float frac = prog_total > 0 ? (float)prog_n / (float)prog_total : 0.0f;
        if (frac > 1) frac = 1;
        if (frac > 0) pg_rect(r, 130 + 350 * frac, 240, 700 * frac, 36, 0, pg_rgb(70, 200, 120));
        if (prog_total > 0) snprintf(buf, sizeof buf, "%d OF %d FILES   %d%%", prog_n, prog_total, (int)(frac * 100));
        else snprintf(buf, sizeof buf, "GETTING READY");
        pg_text(r, (PG_W - (float)pg_text_width_px(buf, 2)) * 0.5f, 272, 2, w, "%s", buf);
        snprintf(buf, sizeof buf, "TIME SO FAR  %d:%02d", secs / 60, secs % 60);
        pg_text(r, (PG_W - (float)pg_text_width_px(buf, 2)) * 0.5f, 304, 2, dim, "%s", buf);
        for (int k = 0; k < 3; k++) pg_text(r, 60, 356 + 22.0f * (float)k, 2, k == 2 ? w : dim, "%s", tail[k]);
        if (quiet >= 20) {
            snprintf(buf, sizeof buf, "NO NEW OUTPUT FOR %d S (BIG FILES CAN TAKE A MINUTE)", quiet);
            pg_text(r, (PG_W - (float)pg_text_width_px(buf, 2)) * 0.5f, 440, 2, pg_rgb(255, 170, 120), "%s", buf);
        }
        y = 470;
    }
    for (int k = 0; k < 5; k++) {                          /* moving dots: if these move, the screen is not frozen */
        float al = 0.35f + 0.65f * (0.5f + 0.5f * sinf(pg_time() * 4.0f - (float)k * 0.9f));
        pg_disc(r, 400.0f + 40.0f * (float)k, y + 30, 9, pg_rgba(120, 200, 150, (uint8_t)(al * 255.0f)));
    }
}
static const PG_Game msg_game = { "menu-msg", "Please wait", msg_init, msg_update, msg_render, NULL };

int main(int argc, char **argv)
{
    const char *mode = getenv("PG_MENU_MODE");
    if (mode && !strcmp(mode, "msg")) return pg_run(&msg_game, argc, argv);
    if (mode && !strcmp(mode, "padmenu")) return pg_run(&padmenu_game, argc, argv);
    if (mode && !strcmp(mode, "padmap")) return pg_run(&padmap_game, argc, argv);
    return pg_run(mode && !strcmp(mode, "wifi") ? &wifi_game : &game, argc, argv);
}

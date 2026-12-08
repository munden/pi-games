/* menu - the on-screen front door of the easel.
 * Main screen (bubbles.c): two big glass bubbles. The right one holds every touch game, the left one every controller
 * game (tagged `controller` in its game.ini). Tap a bubble: it opens to fill the screen and its games become cover-art
 * cards; tap a card to play, or the back bubble to close it again. A small gear bubble opens the grown-up settings
 * (settings.c): tick games on or off, show or hide the gear, Wi-Fi, screen, update, gamepad. With the gear hidden, hold
 * both bottom corners for 1.5 s to get to the settings.
 * Rescue: hold one finger still anywhere for 25 s. A bubble grows from it until it fills the screen; at 15 s and 20 s
 * a chime and a banner warn, and at 25 s every setting goes back to its default (all games ticked, gear shown).
 * The menu does not start games itself: it prints the chosen id (or @wifi, @setup, @update, @pad) on stdout and exits
 * 0; `tools/pg menu` runs it and then starts the menu again, so a parent leaving a game (both top corners) lands back
 * here, and leaving the menu the same way ends the loop.
 * Input list: file named by $PG_MENU_LIST, one "id<TAB>path/to/icon.bmp" per line; the name and tags come from the
 * game.ini that sits next to the icon. Up to 18 games are shown (more are logged and left out). */
#include "menu.h"

#include <ctype.h>

#define ICON 256
#define HOLD_TICKS 90                    /* both bottom corners held for 1.5 s: the settings */
#define RESCUE_SHOW 180                  /* one finger held still: the rescue bubble appears after 3 s, */
#define RESCUE_WARN1 900                 /* warns at 15 s */
#define RESCUE_WARN2 1200                /* and at 20 s, */
#define RESCUE_RESET 1500                /* and at 25 s puts every setting back to its default */
#define RESCUE_SLOP 48.0f                /* a finger that wanders further than this from where it pressed starts over */
#define RESCUE_DONE 240                  /* how long "settings reset" stays up */

Item items[MAX_ITEMS];
int n_items;
SDL_Texture *t_mask;

static int corner_hold;
static int hold_t[PG_MAX_TOUCH];         /* ticks each finger has been held still; -1: it already reset, wait for release */
static float hold_x[PG_MAX_TOUCH], hold_y[PG_MAX_TOUCH];
static int rescue_t, rescue_done;
static float rescue_x = PG_W * 0.5f, rescue_y = PG_H * 0.5f;

/* rounded-square coverage 0..1 for a pixel of an n x n image with corner radius rad */
static float round_cov(int x, int y, int n, float rad)
{
    float px = (float)x + 0.5f, py = (float)y + 0.5f, h = (float)n * 0.5f;
    float dx = fabsf(px - h) - (h - rad), dy = fabsf(py - h) - (h - rad);
    float d = (dx > 0 && dy > 0) ? hypotf(dx, dy) - rad : (dx > dy ? dx : dy) - rad;
    return d <= -1 ? 1.0f : d >= 0 ? 0.0f : -d;
}

static int load_icon(SDL_Renderer *r, Item *it, const char *path)
{
    PG_Image *im = pg_img_new(ICON, ICON, PG_RGB24(0x3A4270));
    if (!im) return 1;
    SDL_Surface *s = SDL_LoadBMP(path);
    uint32_t sr = 0, sg = 0, sb = 0;
    if (s) {
        SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(s);
        if (c) {
            for (int y = 0; y < ICON; y++)
                for (int x = 0; x < ICON; x++) {
                    int sx = x * c->w / ICON, sy = y * c->h / ICON;
                    im->px[y * ICON + x] = 0xFF000000u | (((const uint32_t *)((const uint8_t *)c->pixels + sy * c->pitch))[sx] & 0xFFFFFFu);
                }
            SDL_FreeSurface(c);
        }
    }
    for (int y = 0; y < ICON; y++)
        for (int x = 0; x < ICON; x++) {
            uint32_t p = im->px[y * ICON + x];
            float rr = (float)((p >> 16) & 255), gg = (float)((p >> 8) & 255), bb = (float)(p & 255);
            sr += (uint32_t)rr; sg += (uint32_t)gg; sb += (uint32_t)bb;
            float cov = round_cov(x, y, ICON, 30), in = cov - (x > 4 && y > 4 && x < ICON - 5 && y < ICON - 5 ? round_cov(x - 5, y - 5, ICON - 10, 26) : 0.0f);
            float edge = in > 0 ? in * 0.55f : 0.0f;                   /* a thin light rim, like the lip of a game case */
            float top = y < 90 ? (1.0f - (float)y / 90.0f) * 0.10f : 0.0f;  /* soft light from above */
            float k = edge + top;
            rr += (255 - rr) * k; gg += (255 - gg) * k; bb += (255 - bb) * k;
            im->px[y * ICON + x] = PG_ARGB((uint32_t)(cov * 255.0f), (uint32_t)rr, (uint32_t)gg, (uint32_t)bb);
        }
    it->tex = pg_texture_from_image(r, im, true);
    pg_img_free(im);
    uint32_t n = ICON * ICON;
    PG_Color avg = pg_rgb((uint8_t)(sr / n), (uint8_t)(sg / n), (uint8_t)(sb / n));
    it->tint = pg_color_lerp(avg, pg_rgb(255, 255, 255), 0.25f);
    return it->tex ? 0 : 1;
}

/* The game.ini next to the icon: `name = ...` (else the id), upper case for the 5x7 font; `tags = ...` with the word
 * `controller` puts the game in the controller bubble. */
static void load_ini(Item *it, const char *icon_path)
{
    char p[600];
    snprintf(p, sizeof p, "%.580s", icon_path);
    char *sl = strrchr(p, '/');
    snprintf(sl ? sl + 1 : p, 16, "game.ini");
    size_t idn = strlen(it->id); if (idn > 40) idn = 40;
    memcpy(it->name, it->id, idn); it->name[idn] = 0;
    for (char *c = it->name; *c; c++) if (*c == '-') *c = ' ';
    it->kind = KIND_TOUCH;
    FILE *f = fopen(p, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            bool is_name = !strncmp(line, "name", 4), is_tags = !strncmp(line, "tags", 4);
            if (!is_name && !is_tags) continue;
            char *e = line + 4;
            while (*e == ' ' || *e == '\t') e++;
            if (*e != '=') continue;
            e++;
            while (*e == ' ' || *e == '\t') e++;
            e[strcspn(e, "\r\n")] = 0;
            if (is_name) { if (*e) snprintf(it->name, sizeof it->name, "%.40s", e); continue; }
            for (char *tok = e; *tok; ) {                        /* tags: comma separated words */
                while (*tok == ' ' || *tok == ',') tok++;
                size_t len = strcspn(tok, ", ");
                if (len == 10 && !strncmp(tok, "controller", 10)) it->kind = KIND_PAD;
                tok += len;
            }
        }
        fclose(f);
    }
    for (char *c = it->name; *c; c++) *c = (char)toupper((unsigned char)*c);
}

static int load_list(SDL_Renderer *r)
{
    const char *path = getenv("PG_MENU_LIST");
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) { pg_log("menu: set PG_MENU_LIST to a file of 'id<TAB>icon.bmp' lines (tools/pg menu does this)"); return 1; }
    char line[512];
    int skipped = 0;
    while (fgets(line, sizeof line, f)) {
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        if (n_items >= MAX_ITEMS) { skipped++; continue; }
        *tab = 0;
        char *ic = tab + 1;
        ic[strcspn(ic, "\r\n")] = 0;
        Item *it = &items[n_items];
        snprintf(it->id, sizeof it->id, "%.47s", line);
        if (load_icon(r, it, ic) != 0) { fclose(f); return 1; }
        load_ini(it, ic);
        it->phase = (float)n_items * 1.7f;
        n_items++;
    }
    fclose(f);
    if (skipped) pg_log("menu: %d more game(s) do not fit and are not shown", skipped);
    return n_items ? 0 : 1;
}

void menu_finish(const char *out)
{
    settings_flush();
    printf("%s\n", out);
    fflush(stdout);
    pg_quit();
}

void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s)
{
    pg_text(r, cx - (float)pg_text_width_px(s, scale) * 0.5f, y, scale, c, "%s", s);
}

void panel(SDL_Renderer *r, float cx, float cy, float w, float h, float rad, PG_Color c)
{
    float hw = w * 0.5f - rad, hh = h * 0.5f - rad;
    pg_rect(r, cx, cy, w - 2.0f * rad + 2.0f, h, 0, c);
    pg_rect(r, cx, cy, w, h - 2.0f * rad + 2.0f, 0, c);
    for (int k = 0; k < 4; k++) pg_disc(r, cx + (k & 1 ? hw : -hw), cy + (k & 2 ? hh : -hh), rad, c);
}

static PG_Color shade(PG_Color c, float k) { return pg_rgb((uint8_t)((float)c.r * k), (uint8_t)((float)c.g * k), (uint8_t)((float)c.b * k)); }

void backdrop(SDL_Renderer *r, float tm, PG_Color tint, float k)
{
    /* a deep evening gradient with slow drifting lights: a console dashboard, not a nursery */
    PG_Color top = pg_rgb(16, 20, 48), mid = pg_rgb(38, 30, 84), bot = pg_rgb(12, 14, 34);
    if (k > 0) {                                                 /* inside an opened bubble the sky takes its colour */
        top = pg_color_lerp(top, shade(tint, 0.20f), k);
        mid = pg_color_lerp(mid, shade(tint, 0.38f), k);
        bot = pg_color_lerp(bot, shade(tint, 0.12f), k);
    }
    SDL_Vertex v[6] = {
        { { 0, 0 }, { top.r, top.g, top.b, 255 }, { 0, 0 } }, { { PG_W, 0 }, { top.r, top.g, top.b, 255 }, { 0, 0 } },
        { { 0, PG_H * 0.62f }, { mid.r, mid.g, mid.b, 255 }, { 0, 0 } }, { { PG_W, PG_H * 0.62f }, { mid.r, mid.g, mid.b, 255 }, { 0, 0 } },
        { { 0, PG_H }, { bot.r, bot.g, bot.b, 255 }, { 0, 0 } }, { { PG_W, PG_H }, { bot.r, bot.g, bot.b, 255 }, { 0, 0 } },
    };
    const int idx[12] = { 0, 1, 2, 1, 3, 2, 2, 3, 4, 3, 5, 4 };
    SDL_RenderGeometry(r, NULL, v, 6, idx, 12);
    static const uint32_t hues[5] = { 0x3D6BFF, 0xB04DFF, 0x20C8D8, 0xFF5E8A, 0xFFB03A };
    for (int i = 0; i < 9; i++) {
        float fi = (float)i;
        float x = fmodf(120.0f * fi + tm * (6.0f + 2.5f * (float)(i % 4)) + 400.0f * sinf(fi * 2.1f), PG_W + 400.0f) - 200.0f;
        float y = 270.0f + 220.0f * sinf(fi * 1.37f + tm * 0.05f);
        pg_glow(r, x, y, 150.0f + 40.0f * sinf(fi * 0.9f), pg_alpha(pg_hex(hues[i % 5]), 0.10f));
    }
    for (int i = 0; i < 26; i++) {                               /* a few slow dust lights */
        float fi = (float)i, x = fmodf(fi * 97.0f + tm * (4.0f + (float)(i % 5)), PG_W), y = fmodf(fi * 53.0f + 540.0f - tm * (3.0f + (float)(i % 3)) + 5400.0f, PG_H);
        pg_disc(r, x, y, 1.5f + (float)(i % 3) * 0.6f, pg_rgba(200, 215, 255, (uint8_t)(50 + 30 * (i % 3))));
    }
}

/* ---------------------------------------------------------------- rescue */
static void full_reset(void)
{
    settings_defaults();
    bubbles_layout();
    bubbles_home();
    pg_log("menu: rescue reset, every setting is back to its default");
}

/* The finger held still the longest drives the rescue. Any finger counts, on any screen of the menu, so it works even
 * if the touch calibration is off and nothing else can be hit. */
static void rescue_update(const PG_Touch *t)
{
    int best = -1, bt = 0, prev = rescue_t;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE || t[i].state == PG_TOUCH_UP) { hold_t[i] = 0; continue; }
        if (t[i].state == PG_TOUCH_DOWN) { hold_t[i] = 1; hold_x[i] = t[i].x; hold_y[i] = t[i].y; }
        else if (hold_t[i] >= 0) {
            if (hypotf(t[i].x - hold_x[i], t[i].y - hold_y[i]) > RESCUE_SLOP) { hold_t[i] = 1; hold_x[i] = t[i].x; hold_y[i] = t[i].y; }
            else hold_t[i]++;
        }
        if (hold_t[i] > bt) { bt = hold_t[i]; best = i; }
    }
    rescue_t = bt;
    if (best >= 0) { rescue_x = t[best].x; rescue_y = t[best].y; }
    if (prev < RESCUE_WARN1 && rescue_t >= RESCUE_WARN1) pg_sfx_chime(4, 0.5f);       /* first warning */
    if (prev < RESCUE_WARN2 && rescue_t >= RESCUE_WARN2) pg_sfx_chime(2, 0.55f);      /* second warning */
    if (rescue_t >= RESCUE_RESET && best >= 0) {
        full_reset();
        hold_t[best] = -1;                                       /* one reset per hold: let go to start another */
        rescue_t = 0;
        rescue_done = RESCUE_DONE;
        pg_sfx_sparkle(0.6f);
    }
    if (rescue_done > 0) rescue_done--;
}

static void rescue_render(SDL_Renderer *r)
{
    bool growing = rescue_t >= RESCUE_SHOW, after = rescue_done > RESCUE_DONE - 60;
    if (growing || after) {
        float k = growing ? (float)(rescue_t - RESCUE_SHOW) / (float)(RESCUE_RESET - RESCUE_SHOW) : 1.0f;
        float fade = growing ? 1.0f : (float)(rescue_done - (RESCUE_DONE - 60)) / 60.0f;    /* the full bubble melts away */
        float warn = growing ? fminf(1.0f, fmaxf(0.0f, (float)(rescue_t - RESCUE_WARN1) / (float)(RESCUE_RESET - RESCUE_WARN1))) : 1.0f;
        float dx = fmaxf(rescue_x, PG_W - rescue_x), dy = fmaxf(rescue_y, PG_H - rescue_y);
        float full = hypotf(dx, dy) + 40.0f;                     /* big enough to cover every corner of the screen */
        float rad = 40.0f + (full - 40.0f) * powf(k, 1.6f);
        PG_Color tint = pg_color_lerp(pg_rgb(80, 200, 255), pg_rgb(255, 150, 70), warn);     /* cool blue, warming to amber */
        bubble_draw(r, rescue_x, rescue_y, rad, tint, (0.30f + 0.45f * k) * fade, (1.0f - 0.5f * k) * fade);
    }
    if (rescue_t >= RESCUE_WARN1) {
        int secs = (RESCUE_RESET - rescue_t + 59) / 60;
        float a = fminf(1.0f, (float)(rescue_t - RESCUE_WARN1) / 20.0f);
        bool second = rescue_t >= RESCUE_WARN2;
        char buf[64];
        panel(r, 480, 270, 760, 150, 18, second ? pg_rgb(110, 46, 30) : pg_rgb(34, 40, 90));
        snprintf(buf, sizeof buf, "RESET IN %d", secs);
        text_c(r, 480, 214, 5, pg_rgba(255, second ? 210 : 235, second ? 150 : 255, (uint8_t)(255.0f * a)), buf);
        text_c(r, 480, 274, 2, pg_rgba(235, 240, 255, (uint8_t)(255.0f * a)), "KEEP HOLDING TO PUT EVERY SETTING BACK TO DEFAULT");
        text_c(r, 480, 298, 2, pg_rgba(180, 190, 230, (uint8_t)(255.0f * a)), "ALL GAMES TICKED, SETTINGS BUBBLE SHOWN. LET GO TO CANCEL");
    } else if (rescue_done > 0) {
        float a = fminf(1.0f, (float)rescue_done / 30.0f);
        panel(r, 480, 270, 760, 130, 18, pg_rgb(30, 90, 70));
        text_c(r, 480, 226, 5, pg_rgba(235, 255, 240, (uint8_t)(255.0f * a)), "SETTINGS RESET");
        text_c(r, 480, 288, 2, pg_rgba(200, 240, 215, (uint8_t)(255.0f * a)), "ALL GAMES ARE TICKED AND THE SETTINGS BUBBLE IS BACK");
    }
}

/* ------------------------------------------------------------- the game */
static int init(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    if (!im) return 1;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) im->px[y * 64 + x] = PG_ARGB((uint32_t)(round_cov(x, y, 64, 8) * 255.0f), 255, 255, 255);
    t_mask = pg_texture_from_image(r, im, true);
    pg_img_free(im);
    if (!t_mask || load_list(r) != 0) return 1;
    settings_load();
    return bubbles_init(r);
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    rescue_update(t);
    if (settings_is_open()) { corner_hold = 0; settings_update(); return; }
    bool bl = false, br = false;                                 /* grown-up hold: both bottom corners for 1.5 s */
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE || t[i].state == PG_TOUCH_UP || t[i].y <= PG_H - CORNER) continue;
        if (t[i].x < CORNER) bl = true;
        if (t[i].x > PG_W - CORNER) br = true;
    }
    corner_hold = (bl && br) ? corner_hold + 1 : 0;
    if (corner_hold == HOLD_TICKS && !bubbles_launching()) { settings_open(); pg_sfx_tap(0.5f); return; }
    bubbles_update();
}

static void render(SDL_Renderer *r)
{
    bool in_settings = settings_is_open();
    if (in_settings) settings_render(r); else bubbles_render(r);
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (t[i].state != PG_TOUCH_NONE && t[i].state != PG_TOUCH_UP) pg_glow(r, t[i].x, t[i].y, 46, pg_rgba(150, 190, 255, 120));
    if (!in_settings) {
        if (corner_hold > 10) {                                  /* the hold fills two rings, one per corner */
            float k = (float)corner_hold / HOLD_TICKS;
            pg_ring(r, 44, PG_H - 44, 12 + 26 * k, 5, pg_rgba(255, 255, 255, 170));
            pg_ring(r, PG_W - 44, PG_H - 44, 12 + 26 * k, 5, pg_rgba(255, 255, 255, 170));
        } else if (!settings_gear_shown()) {                     /* gear hidden: two faint marks remind the grown-up */
            pg_ring(r, 0, PG_H, 40, 3, pg_rgba(190, 200, 255, 46));
            pg_ring(r, PG_W, PG_H, 40, 3, pg_rgba(190, 200, 255, 46));
        }
    }
    rescue_render(r);
}

static void shutdown(void)
{
    settings_flush();
    bubbles_shutdown();
    for (int i = 0; i < n_items; i++) if (items[i].tex) { SDL_DestroyTexture(items[i].tex); items[i].tex = NULL; }
    if (t_mask) { SDL_DestroyTexture(t_mask); t_mask = NULL; }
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
    if (mode && !strcmp(mode, "choose")) return pg_run(&choose_game, argc, argv);
    if (mode && !strcmp(mode, "padresult")) return pg_run(&padresult_game, argc, argv);
    return pg_run(mode && !strcmp(mode, "wifi") ? &wifi_game : &game, argc, argv);
}

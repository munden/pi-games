/* settings.c - the grown-up settings screen and the saved settings.
 * One tile per game: tap it to tick the game on or off (unticked games are not shown in the bubbles). Below: show or
 * hide the gear bubble on the main screen (hidden: hold both bottom corners for 1.5 s to get here), and the Wi-Fi,
 * screen, update and gamepad screens, which tools/pg runs. Settings close by themselves after 90 s untouched.
 * Saved with pg_save("settings") when something changed, never per frame. Defaults: every game ticked, gear shown;
 * newly installed games start ticked because only the unticked ids are stored.
 * Controller: d-pad / left stick moves the focus frame, A presses what it is on, B is DONE. */
#include "menu.h"
#include "nav.h"

#define SAVE_MAGIC 0x31534750u           /* "PGS1" */
#define MAX_HIDDEN 32
#define GEAR_HIDDEN 1u
#define AUTO_CLOSE (90 * 60)
#define BTN_Y 490.0f
#define BTN_W 104.0f
#define BTN_H 68.0f

typedef struct { uint32_t magic, flags; char hidden[MAX_HIDDEN][48]; } Saved;
enum { B_WIFI, B_SCREEN, B_UPDATE, B_PAD, B_FPS, B_OC, B_GEAR, B_DONE, BUTTONS };

static Saved sv;
static bool dirty, is_open, warned;
static int idle, order[MAX_ITEMS], n_tiles, foc;   /* foc: a tile, or n_tiles + a button */
static float tile_x[MAX_ITEMS], tile_y[MAX_ITEMS], tile_w, tile_h, tile_icon;
static const char *btn_label[BUTTONS] = { "WI-FI", "SCREEN", "UPDATE", "GAMEPAD", NULL, NULL, NULL, "DONE" };
static const char *btn_out[BUTTONS] = { "@wifi", "@setup", "@update", "@pad", "@fps", "@oc", NULL, NULL };

/* tools/pg says how these two stand when it starts the menu (PG_MENU_FPS, PG_MENU_OC) and acts on "@fps" / "@oc":
 * the FPS readout is a marker file, the overclock a line in the firmware's config.txt followed by a restart. */
static bool env_on(const char *name) { const char *e = getenv(name); return e && *e == '1'; }

static float btn_x(int b) { return PG_W * 0.5f + ((float)b - (float)(BUTTONS - 1) * 0.5f) * (BTN_W + 10.0f); }

static bool listed(const char *id)
{
    for (int k = 0; k < MAX_HIDDEN; k++) if (sv.hidden[k][0] && !strcmp(sv.hidden[k], id)) return true;
    return false;
}

static void set_hidden(const char *id, bool hide)
{
    for (int k = 0; k < MAX_HIDDEN; k++)
        if (sv.hidden[k][0] && !strcmp(sv.hidden[k], id)) { if (hide) return; memset(sv.hidden[k], 0, sizeof sv.hidden[k]); }
    if (!hide) return;
    for (int k = 0; k < MAX_HIDDEN; k++) if (!sv.hidden[k][0]) { snprintf(sv.hidden[k], sizeof sv.hidden[k], "%s", id); return; }
    pg_log("menu: too many unticked games to remember; %s stays ticked after a restart", id);
}

static void blank(void) { memset(&sv, 0, sizeof sv); sv.magic = SAVE_MAGIC; }

void settings_flush(void)
{
    if (!dirty) return;
    dirty = false;
    if (!pg_save("settings", &sv, sizeof sv) && !warned) { warned = true; pg_log("menu: could not save the settings (headless runs save only with PG_SAVE_DIR)"); }
}

void settings_load(void)
{
    Saved d;
    blank();
    if (pg_load("settings", &d, sizeof d) && d.magic == SAVE_MAGIC) {
        sv = d;
        for (int k = 0; k < MAX_HIDDEN; k++) sv.hidden[k][sizeof sv.hidden[k] - 1] = 0;
    }
    for (int i = 0; i < n_items; i++) items[i].hidden = listed(items[i].id);
}

bool settings_gear_shown(void) { return !(sv.flags & GEAR_HIDDEN); }
bool settings_is_open(void) { return is_open; }

/* tiles: controller games first, then touch games, as on the main screen (left to right) */
static void layout(void)
{
    n_tiles = 0;
    for (int k = 0; k < KINDS; k++) for (int i = 0; i < n_items; i++) if (items[i].kind == k) order[n_tiles++] = i;
    int n = n_tiles, cols = n <= 6 ? (n > 0 ? n : 1) : n <= 10 ? 5 : 6, rows = (n + cols - 1) / cols;
    tile_w = 136;
    tile_h = rows <= 1 ? 160.0f : rows == 2 ? 146.0f : 100.0f;
    tile_icon = rows <= 1 ? 104.0f : rows == 2 ? 92.0f : 58.0f;
    float gap = rows >= 3 ? 4.0f : 10.0f, top = 96.0f, area = 404.0f - top;
    float y0 = top + (area - (float)rows * tile_h - (float)(rows - 1) * gap) * 0.5f + tile_h * 0.5f;
    for (int j = 0; j < n; j++) {
        int row = j / cols, col = j % cols, in_row = n - row * cols;
        if (in_row > cols) in_row = cols;
        tile_x[j] = PG_W * 0.5f + ((float)col - (float)(in_row - 1) * 0.5f) * (tile_w + 10.0f);
        tile_y[j] = y0 + (float)row * (tile_h + gap);
    }
}

void settings_open(void) { layout(); is_open = true; idle = 0; foc = n_tiles + B_DONE; }

static void close_settings(void)
{
    settings_flush();
    is_open = false;
    bubbles_layout();
    bubbles_home();
}

static void press(int b)
{
    if (b == B_GEAR) { sv.flags ^= GEAR_HIDDEN; dirty = true; pg_sfx_tap(0.4f); return; }
    if (b == B_DONE) { close_settings(); pg_sfx_tap(0.4f); return; }
    menu_finish(btn_out[b]);                                     /* tools/pg runs that screen, then the menu again */
}

static void toggle(int j)
{
    Item *it = &items[order[j]];
    it->hidden = !it->hidden;
    set_hidden(it->id, it->hidden);
    dirty = true;
    pg_sfx_tap(0.4f);
}

void settings_update(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false;
    int dx, dy;
    uint32_t pr;
    if (nav_read(&dx, &dy, &pr) && is_open) {
        float xs[MAX_ITEMS + BUTTONS], ys[MAX_ITEMS + BUTTONS];
        any = true;
        for (int j = 0; j < n_tiles; j++) { xs[j] = tile_x[j]; ys[j] = tile_y[j]; }
        for (int b = 0; b < BUTTONS; b++) { xs[n_tiles + b] = btn_x(b); ys[n_tiles + b] = BTN_Y; }
        foc = nav_move(xs, ys, n_tiles + BUTTONS, foc, dx, dy);
        if (pr & PG_PAD_B) { press(B_DONE); return; }
        if (pr & (PG_PAD_A | PG_PAD_START)) { if (foc < n_tiles) toggle(foc); else { press(foc - n_tiles); return; } }
    }
    for (int i = 0; i < PG_MAX_TOUCH && is_open; i++) {
        if (t[i].state == PG_TOUCH_NONE) continue;
        any = true;
        if (t[i].state != PG_TOUCH_DOWN) continue;
        float x = t[i].x, y = t[i].y;
        bool hit = false;
        for (int j = 0; j < n_tiles && !hit; j++) {
            if (fabsf(x - tile_x[j]) > tile_w * 0.5f || fabsf(y - tile_y[j]) > tile_h * 0.5f) continue;
            toggle(j); hit = true;
        }
        for (int b = 0; b < BUTTONS && !hit; b++)
            if (fabsf(x - btn_x(b)) < BTN_W * 0.5f + 4.0f && fabsf(y - BTN_Y) < BTN_H * 0.5f + 6.0f) { press(b); return; }
    }
    idle = any ? 0 : idle + 1;
    if (is_open && idle >= AUTO_CLOSE) close_settings();         /* walked away: back to the games */
}

/* a game's name under its tile: one line at size 2, else two lines at size 2 (tall tiles), else one small line */
static void tile_name(SDL_Renderer *r, float cx, float y, float maxw, bool tall, PG_Color c, const char *name)
{
    if ((float)pg_text_width_px(name, 2) <= maxw) { text_c(r, cx, y, 2, c, name); return; }
    const char *sp = NULL;
    float mid = (float)strlen(name) * 0.5f;
    for (const char *q = name; tall && *q; q++)
        if (*q == ' ' && (!sp || fabsf((float)(q - name) - mid) < fabsf((float)(sp - name) - mid))) sp = q;
    if (sp) {
        char a[48], b[48];
        snprintf(a, sizeof a, "%.*s", (int)(sp - name), name);
        snprintf(b, sizeof b, "%s", sp + 1);
        if ((float)pg_text_width_px(a, 2) <= maxw && (float)pg_text_width_px(b, 2) <= maxw) {
            text_c(r, cx, y, 2, c, a);
            text_c(r, cx, y + 17.0f, 2, c, b);
            return;
        }
    }
    text_c(r, cx, y + 3.0f, 1, c, name);
}

static void tick(SDL_Renderer *r, float x, float y, bool on)
{
    pg_disc(r, x, y, 17, pg_rgb(12, 14, 30));
    if (on) {
        pg_disc(r, x, y, 14, pg_rgb(56, 196, 108));
        pg_line(r, x - 6.5f, y + 0.5f, x - 2.0f, y + 5.5f, 4.0f, pg_rgb(255, 255, 255));
        pg_line(r, x - 2.0f, y + 5.5f, x + 7.0f, y - 5.5f, 4.0f, pg_rgb(255, 255, 255));
    } else pg_ring(r, x, y, 11.5f, 3.0f, pg_rgb(140, 150, 190));
}

void settings_render(SDL_Renderer *r)
{
    PG_Color w = pg_rgb(235, 240, 255), dim = pg_rgb(150, 160, 205);
    backdrop(r, pg_time(), pg_rgb(0, 0, 0), 0.0f);
    text_c(r, PG_W * 0.5f, 16, 4, w, "SETTINGS");
    const char *url = getenv("PG_REMOTE_URL");                  /* set by tools/pg while the web remote runs */
    bool has_url = url && *url && strlen(url) < 60;
    text_c(r, PG_W * 0.5f, has_url ? 52.0f : 60.0f, 2, dim, "TAP A GAME TO SHOW OR HIDE IT");
    if (has_url) {
        char buf[96];
        snprintf(buf, sizeof buf, "WEB REMOTE  %s", url);
        text_c(r, PG_W * 0.5f, 72, 2, pg_rgb(150, 200, 255), buf);
    }
    for (int j = 0; j < n_tiles; j++) {
        const Item *it = &items[order[j]];
        float cx = tile_x[j], cy = tile_y[j], is = tile_icon, iy = cy - tile_h * 0.5f + 10.0f + is * 0.5f;
        panel(r, cx, cy, tile_w, tile_h, 12, it->hidden ? pg_rgb(22, 24, 42) : pg_rgb(40, 50, 104));
        SDL_FRect d = { cx - is * 0.5f, iy - is * 0.5f, is, is };
        uint8_t m = it->hidden ? 80 : 255;
        SDL_SetTextureColorMod(it->tex, m, m, m);
        SDL_SetTextureAlphaMod(it->tex, it->hidden ? 170 : 255);
        SDL_RenderCopyF(r, it->tex, NULL, &d);
        SDL_SetTextureColorMod(it->tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(it->tex, 255);
        tick(r, cx + is * 0.5f - 2.0f, iy - is * 0.5f + 4.0f, !it->hidden);
        kind_icon(r, it->kind, cx - tile_w * 0.5f + 17.0f, cy - tile_h * 0.5f + 17.0f, 24, it->hidden ? 0.4f : 0.9f);
        tile_name(r, cx, iy + is * 0.5f + (tile_h > 120 ? 8.0f : 6.0f), tile_w - 12.0f, tile_h > 120, it->hidden ? pg_rgb(110, 116, 150) : w, it->name);
    }
    text_c(r, PG_W * 0.5f, 410, 2, dim, settings_gear_shown() ? "GEAR ON: THE SETTINGS BUBBLE SHOWS ON THE MAIN SCREEN"
                                                              : "GEAR OFF: HOLD BOTH BOTTOM CORNERS FOR 1.5 S TO OPEN SETTINGS");
    for (int b = 0; b < BUTTONS; b++) {
        float x = btn_x(b);
        bool gear_on = settings_gear_shown();
        PG_Color c = b == B_DONE ? pg_rgb(40, 160, 90) : b == B_GEAR ? (gear_on ? pg_rgb(44, 120, 150) : pg_rgb(70, 72, 96)) : pg_rgb(52, 68, 148);
        panel(r, x, BTN_Y, BTN_W, BTN_H, 12, pg_color_lerp(c, pg_rgb(255, 255, 255), 0.12f));
        panel(r, x, BTN_Y + 3.0f, BTN_W - 6.0f, BTN_H - 10.0f, 10, c);
        if (b == B_GEAR) {
            gear_icon(r, x, BTN_Y - 9.0f, 34, 0, gear_on ? 1.0f : 0.5f);
            text_c(r, x, BTN_Y + 14.0f, 2, w, gear_on ? "GEAR ON" : "GEAR OFF");
        } else if (b == B_FPS || b == B_OC) {
            bool on = env_on(b == B_FPS ? "PG_MENU_FPS" : "PG_MENU_OC");
            text_c(r, x, BTN_Y - 16.0f, 2, w, b == B_FPS ? "FPS" : "TURBO");
            text_c(r, x, BTN_Y + 6.0f, 2, on ? pg_rgb(120, 240, 150) : dim, on ? "ON" : "OFF");
        } else text_c(r, x, BTN_Y - 7.0f, 2, w, btn_label[b]);
    }
    if (nav_active()) {
        if (foc < n_tiles) nav_frame(r, tile_x[foc], tile_y[foc], tile_w + 4.0f, tile_h + 4.0f);
        else nav_frame(r, btn_x(foc - n_tiles), BTN_Y, BTN_W + 6.0f, BTN_H + 6.0f);
    }
}

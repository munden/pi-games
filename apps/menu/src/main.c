/* menu - the on-screen game picker for the easel. Every installed game is a cover-art card (the game's icon, full size,
 * on a slowly rocking game case) with its name underneath, all on ONE screen: no pages, nothing to scroll. Tap a card to
 * play. The menu does not start games itself: it prints the chosen id on stdout and exits 0; `tools/pg menu` runs the
 * game and then starts the menu again, so a parent leaving a game (both top corners) lands back here, and leaving the
 * menu the same way ends the loop.
 * Input list: file named by $PG_MENU_LIST, one "id<TAB>path/to/icon.bmp" per line; the name comes from the game.ini that
 * sits next to the icon. Up to 18 games fit (6 x 3); more than that are not shown (logged). */
#include "pg.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ITEMS 18
#define MAX_SPARKS 64
#define ICON 256
#define GRID 6                          /* a card is a GRID x GRID quad mesh so the perspective rock looks right */

typedef struct { char id[48], name[44]; SDL_Texture *tex; float phase, x, y; PG_Color tint; } Item;
typedef struct { float x, y, vx, vy, life, hue; } Spark;

static Item items[MAX_ITEMS];
static int n_items;
static SDL_Texture *t_mask;            /* white rounded square: shadows (black) and the sheen (additive copy) */
static SDL_Texture *t_sheen;
static float card_size, label_gap, pitch;
static int label_scale;
static int chosen = -1, chosen_t, idle_ticks;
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
extern const PG_Game wifi_game, padmenu_game, padmap_game, padresult_game;
void pad_art(SDL_Renderer *r, float cx, float cy, float s, int style, uint32_t hl);

/* rounded-square coverage 0..1 for a pixel of an n x n image with corner radius rad */
static float round_cov(int x, int y, int n, float rad)
{
    float px = (float)x + 0.5f, py = (float)y + 0.5f, h = (float)n * 0.5f;
    float dx = fabsf(px - h) - (h - rad), dy = fabsf(py - h) - (h - rad);
    float d = (dx > 0 && dy > 0) ? hypotf(dx, dy) - rad : (dx > dy ? dx : dy) - rad;
    return d <= -1 ? 1.0f : d >= 0 ? 0.0f : -d;
}

static void load_icon(SDL_Renderer *r, Item *it, const char *path)
{
    PG_Image *im = pg_img_new(ICON, ICON, PG_RGB24(0x3A4270));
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
            float cov = round_cov(x, y, ICON, 30), in = round_cov(x, y, ICON, 30) - (x > 4 && y > 4 && x < ICON - 5 && y < ICON - 5 ? round_cov(x - 5, y - 5, ICON - 10, 26) : 0.0f);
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
}

/* the game's display name: `name = ...` in the game.ini next to the icon, else the id; upper case for the 5x7 font */
static void load_name(Item *it, const char *icon_path)
{
    char p[600];
    snprintf(p, sizeof p, "%.580s", icon_path);
    char *sl = strrchr(p, '/');
    snprintf(sl ? sl + 1 : p, 16, "game.ini");
    size_t idn = strlen(it->id); if (idn > 40) idn = 40;
    memcpy(it->name, it->id, idn); it->name[idn] = 0;
    for (char *c = it->name; *c; c++) if (*c == '-') *c = ' ';
    FILE *f = fopen(p, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            if (strncmp(line, "name", 4)) continue;
            char *e = line + 4;
            while (*e == ' ' || *e == '\t') e++;
            if (*e != '=') continue;
            e++;
            while (*e == ' ' || *e == '\t') e++;
            e[strcspn(e, "\r\n")] = 0;
            if (*e) snprintf(it->name, sizeof it->name, "%.40s", e);
            break;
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
        load_icon(r, it, ic);
        load_name(it, ic);
        it->phase = (float)n_items * 1.7f;
        n_items++;
    }
    fclose(f);
    if (skipped) pg_log("menu: %d more game(s) do not fit on the screen and are not shown", skipped);
    return n_items ? 0 : 1;
}

/* everything on one screen: the grid grows with the number of games and the cards shrink to fit (never under 112 px) */
static void layout(void)
{
    int cols, rows;
    if (n_items <= 3)       { cols = n_items; rows = 1; card_size = 210; }
    else if (n_items <= 4)  { cols = 4; rows = 1; card_size = 190; }
    else if (n_items <= 8)  { cols = 4; rows = 2; card_size = 164; }
    else if (n_items <= 10) { cols = 5; rows = 2; card_size = 152; }
    else if (n_items <= 15) { cols = 5; rows = 3; card_size = 116; }
    else                    { cols = 6; rows = 3; card_size = 112; }
    label_scale = 2; label_gap = rows == 3 ? 8.0f : 12.0f;
    float pitch_x = rows == 1 ? card_size + 40 : (cols >= 6 ? 152.0f : cols == 5 ? 178.0f : 212.0f);
    pitch = pitch_x;
    float cell_h = card_size + label_gap + 14.0f + (rows == 3 ? 14.0f : 28.0f);
    float top = (PG_H - (float)rows * cell_h) * 0.5f + 14.0f;
    if (rows == 2 && top < 100.0f) top = 100.0f;                           /* keep clear of the top corners: they are the gate's */
    if (rows == 3) top = 66.0f;
    for (int k = 0; k < n_items; k++) {
        int row = k / cols, col = k % cols;
        int in_row = (row == rows - 1) ? n_items - row * cols : cols;
        if (in_row > cols) in_row = cols;
        items[k].x = PG_W * 0.5f + ((float)col - (float)(in_row - 1) * 0.5f) * pitch_x;
        items[k].y = top + (float)row * cell_h + card_size * 0.5f;
    }
}

static int init(SDL_Renderer *r)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) im->px[y * 64 + x] = PG_ARGB((uint32_t)(round_cov(x, y, 64, 8) * 255.0f), 255, 255, 255);
    t_mask = pg_texture_from_image(r, im, true);
    t_sheen = pg_texture_from_image(r, im, true);
    SDL_SetTextureBlendMode(t_sheen, SDL_BLENDMODE_ADD);
    pg_img_free(im);
    if (load_list(r) != 0) return 1;
    layout();
    return 0;
}

static void burst(float x, float y, int n)
{
    for (int i = 0, k = 0; i < MAX_SPARKS && k < n; i++) {
        if (sparks[i].life > 0) continue;
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(60, 260);
        sparks[i] = (Spark){ x, y, cosf(a) * s, sinf(a) * s - 80, 1.0f, pg_rand_range(0, 360) };
        k++;
    }
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE) continue;
        any = true;
        if (t[i].state != PG_TOUCH_DOWN || chosen >= 0) continue;
        if (t[i].y > PG_H - CORNER && (t[i].x < CORNER || t[i].x > PG_W - CORNER)) continue;      /* grown-up corners */
        if (reveal > 0 && fabsf(t[i].y - TAG_Y) < 30) continue;
        if (t[i].y < CORNER && (t[i].x < CORNER || t[i].x > PG_W - CORNER)) continue;               /* the parent gate's corners */
        float h = card_size * 0.5f + 6.0f;
        for (int k = 0; k < n_items; k++)
            if (fabsf(t[i].x - items[k].x) < h && t[i].y > items[k].y - h && t[i].y < items[k].y + h + label_gap + 16.0f) {
                chosen = k; chosen_t = 0;
                pg_sfx_sparkle(0.5f); burst(items[k].x, items[k].y, 26);      /* the one sound: a game was chosen */
                break;
            }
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
        s->vy += 420 * PG_DT; s->x += s->vx * PG_DT; s->y += s->vy * PG_DT; s->life -= PG_DT * 1.3f;
    }
    if (chosen >= 0 && ++chosen_t >= 46) {
        printf("%s\n", items[chosen].id);
        fflush(stdout);
        pg_quit();
    }
}

/* One face of a card: a size x size square centred on (cx,cy), rocked by `yaw` about its vertical axis and pushed
 * `depth` px back along its own normal, with a simple perspective. `sheen` (-1..2, or < -5 for none) is where a soft
 * highlight band crosses it. */
static void card_face(SDL_Renderer *r, SDL_Texture *tex, float cx, float cy, float size, float yaw, float depth, PG_Color col, float sheen)
{
    SDL_Vertex v[(GRID + 1) * (GRID + 1)];
    int idx[GRID * GRID * 6], ni = 0;
    float h = size * 0.5f, cs = cosf(yaw), sn = sinf(yaw);
    const float F = 620.0f;
    for (int j = 0; j <= GRID; j++)
        for (int i = 0; i <= GRID; i++) {
            float u = (float)i / GRID, w = (float)j / GRID, lx = (u * 2 - 1) * h;
            float x = lx * cs + depth * sn, z = lx * sn + depth * cs, p = F / (F + z);
            SDL_Vertex *q = &v[j * (GRID + 1) + i];
            q->position.x = cx + x * p; q->position.y = cy + (w * 2 - 1) * h * p;
            q->tex_coord.x = u; q->tex_coord.y = w;
            PG_Color c = col;
            if (sheen > -5) {
                float d = fabsf(u * 0.7f + w * 0.3f - sheen) / 0.22f;
                c.a = (uint8_t)((d < 1 ? (1 - d) * (1 - d) : 0) * (float)col.a);
            }
            q->color = (SDL_Color){ c.r, c.g, c.b, c.a };
        }
    for (int j = 0; j < GRID; j++)
        for (int i = 0; i < GRID; i++) {
            int a = j * (GRID + 1) + i, b = a + 1, c = a + GRID + 1, d = c + 1;
            idx[ni++] = a; idx[ni++] = b; idx[ni++] = c; idx[ni++] = b; idx[ni++] = d; idx[ni++] = c;
        }
    SDL_RenderGeometry(r, tex, v, (GRID + 1) * (GRID + 1), idx, ni);
}

static void backdrop(SDL_Renderer *r, float tm)
{
    /* a deep evening gradient with slow drifting lights: a console dashboard, not a nursery */
    const SDL_Color top = { 16, 20, 48, 255 }, mid = { 38, 30, 84, 255 }, bot = { 12, 14, 34, 255 };
    SDL_Vertex v[6] = {
        { { 0, 0 }, top, { 0, 0 } }, { { PG_W, 0 }, top, { 0, 0 } },
        { { 0, PG_H * 0.62f }, mid, { 0, 0 } }, { { PG_W, PG_H * 0.62f }, mid, { 0, 0 } },
        { { 0, PG_H }, bot, { 0, 0 } }, { { PG_W, PG_H }, bot, { 0, 0 } },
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

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    float sel = chosen >= 0 ? fminf((float)chosen_t / 26.0f, 1.0f) : 0.0f;
    sel = sel * sel * (3 - 2 * sel);
    backdrop(r, tm);
    int hint = (idle_ticks > 150 && chosen < 0 && n_items > 0) ? ((idle_ticks - 150) / 110) % n_items : -1;   /* cards take turns */
    float hint_k = hint >= 0 ? sinf(PG_PI * (float)((idle_ticks - 150) % 110) / 110.0f) : 0.0f;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < n_items; k++) {
            const Item *it = &items[k];
            bool me = k == chosen;
            if ((pass == 1) != me) continue;                      /* the chosen card is drawn last, on top */
            float fade = me ? 1.0f : 1.0f - 0.8f * sel;
            float x = it->x, y = it->y + sinf(tm * 1.1f + it->phase) * 2.5f, size = card_size;
            float yaw = sinf(tm * 0.55f + it->phase) * 0.20f;
            if (k == hint) { size *= 1.0f + 0.10f * hint_k; y -= 10.0f * hint_k; }
            if (me) {
                x += (PG_W * 0.5f - x) * sel; y += (PG_H * 0.5f - 6.0f - y) * sel;
                size += (330.0f - size) * sel; yaw *= 1.0f - sel;
            }
            uint8_t a = (uint8_t)(255.0f * fade);
            card_face(r, t_mask, x + size * 0.05f, y + size * 0.08f, size * 1.04f, yaw, 0, pg_rgba(0, 0, 0, (uint8_t)(80.0f * fade)), -9);
            card_face(r, t_mask, x + size * 0.02f, y + size * 0.04f, size * 1.02f, yaw, 0, pg_rgba(0, 0, 0, (uint8_t)(70.0f * fade)), -9);
            PG_Color side = pg_color_lerp(it->tint, pg_rgb(10, 12, 30), 0.55f); side.a = a;
            card_face(r, t_mask, x, y, size, yaw, size * 0.09f, side, -9);            /* the back of the case shows as its edge */
            uint8_t lit = (uint8_t)(232.0f + 23.0f * cosf(yaw * 4.0f));
            card_face(r, it->tex, x, y, size, yaw, 0, pg_rgba(lit, lit, lit, a), -9);
            float sweep = fmodf(tm * 0.22f + it->phase * 0.37f, 2.6f) - 0.6f;         /* a slow highlight crosses each cover now and then */
            if (k == hint) sweep = -0.3f + 1.6f * (float)((idle_ticks - 150) % 110) / 110.0f;
            if (sweep > -0.3f && sweep < 1.3f) card_face(r, t_sheen, x, y, size, yaw, 0, pg_rgba(255, 255, 255, (uint8_t)(70.0f * fade)), sweep);
            if (!me || sel < 0.5f) {
                float la = me ? 1.0f - sel * 2.0f : fade;
                int ls = pg_text_width_px(it->name, label_scale) > (int)pitch - 12 ? 1 : label_scale;    /* long names step down a size */
                float lw = (float)pg_text_width_px(it->name, ls);
                pg_text(r, it->x - lw * 0.5f, it->y + card_size * 0.5f + label_gap + (ls == 1 ? 3.0f : 0.0f), ls, pg_rgba(232, 238, 255, (uint8_t)(235.0f * la)), "%s", it->name);
            }
        }
    for (int i = 0; i < MAX_SPARKS; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        PG_Color c = pg_hsv(s->hue, 0.5f, 1.0f);
        float k = s->life > 0.3f ? 1.0f : s->life / 0.3f;
        pg_glow(r, s->x, s->y, 16 * k, pg_alpha(c, 0.7f));
        pg_disc(r, s->x, s->y, 3.5f * k, c);
    }
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (t[i].state != PG_TOUCH_NONE && t[i].state != PG_TOUCH_UP) pg_glow(r, t[i].x, t[i].y, 46, pg_rgba(150, 190, 255, 120));
    /* grown-up tags: invisible until both bottom corners have been held for 1.5 s, then shown for 10 s */
    if (corner_hold > 10 && reveal == 0) {
        float k = (float)corner_hold / HOLD_TICKS;
        pg_ring(r, 44, PG_H - 44, 12 + 26 * k, 5, pg_rgba(255, 255, 255, 170));
        pg_ring(r, PG_W - 44, PG_H - 44, 12 + 26 * k, 5, pg_rgba(255, 255, 255, 170));
    }
    if (reveal > 0) {
        const float tx[4] = { TAG_WIFI_X, TAG_SETUP_X, TAG_UPDATE_X, TAG_PAD_X };
        const char *tl[4] = { "WI-FI", "SCREEN", "UPDATE", "GAMEPAD" };
        const char *url = getenv("PG_REMOTE_URL");            /* set by tools/pg while the web remote runs */
        if (url && *url && strlen(url) < 60) {
            float w = (float)pg_text_width_px(url, 3) + 150;
            pg_rect(r, PG_W * 0.5f, TAG_Y - 62, w, 40, 0, pg_rgba(30, 36, 70, 235));
            pg_text(r, PG_W * 0.5f - w * 0.5f + 12, TAG_Y - 72, 3, pg_rgb(150, 200, 255), "REMOTE %s", url);
        }
        for (int k = 0; k < 4; k++) {
            pg_rect(r, tx[k], TAG_Y - 4, 150, 44, 0, pg_rgba(30, 36, 70, 235));
            pg_text(r, tx[k] - (float)pg_text_width_px(tl[k], 3) * 0.5f, TAG_Y - 14, 3, pg_rgb(235, 240, 255), "%s", tl[k]);
        }
    }
}

static void shutdown(void)
{
    for (int i = 0; i < n_items; i++) if (items[i].tex) SDL_DestroyTexture(items[i].tex);
    if (t_mask) SDL_DestroyTexture(t_mask);
    if (t_sheen) SDL_DestroyTexture(t_sheen);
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
    if (mode && !strcmp(mode, "padresult")) return pg_run(&padresult_game, argc, argv);
    return pg_run(mode && !strcmp(mode, "wifi") ? &wifi_game : &game, argc, argv);
}

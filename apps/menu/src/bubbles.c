/* bubbles.c - the menu's main screen. Two big glass bubbles hold the games: controller games on the left, touch games
 * on the right (a bubble with no ticked games is left out and the other moves to the middle). Inside each, the games'
 * covers float in a slow swirl, and a badge on the rim shows what plays them: a hand or a controller. Tap a bubble: it
 * opens to fill the screen and its covers fly out into a row of cards; tap a card to play it, or the back bubble
 * (bottom left) to close it again. The small gear bubble opens the grown-up settings, unless they hid it. All the art
 * (glass, hand, gear, arrow) is painted at init.
 * A controller works too: d-pad or left stick moves a focus frame, A (or Start) opens / plays, B goes back. */
#include "menu.h"
#include "nav.h"

#define TB 320                           /* bubble textures are TB x TB */
#define BUB_R 190.0f
#define BUB_Y 250.0f
#define GEAR_R 50.0f
#define BACK_X 150.0f
#define BACK_Y 476.0f
#define BACK_R 52.0f
#define HIT_PAD 12.0f
#define OPEN_TICKS 22
#define CHOOSE_TICKS 46
#define GRID 6                           /* a card is a GRID x GRID quad mesh so the perspective rock looks right */
#define MAX_SPARKS 64

typedef struct { float x, y, vx, vy, life, hue; } Spark;
typedef struct { float ax, ay, bx, by, r; } Cap;  /* a capsule: the art below is unions of these */

static SDL_Texture *t_body, *t_glass, *t_film, *t_hand, *t_gear, *t_arrow, *t_pad, *t_sheen;
static const PG_Color tint_of[KINDS] = { { 40, 120, 255, 255 }, { 255, 56, 140, 255 } };   /* controller blue, touch magenta */
static const PG_Color steel = { 150, 166, 210, 255 };
static int vis[KINDS][MAX_ITEMS], n_vis[KINDS];
static bool shown[KINDS];
static float bub_x[KINDS], gear_x, gear_y, pitch[KINDS];
static int open_k = -1, open_dir;
static float open_t;                     /* 0: the main screen .. 1: the bubble fills the screen */
static int chosen = -1, chosen_t, idle_ticks, gear_guard;
static int wob[KINDS + 2] = { 999, 999, 999, 999 };   /* ticks since touched: the two bubbles, the gear, back */
static Spark sparks[MAX_SPARKS];
static int foc_main = -1, foc_card;      /* controller focus: a bubble (KINDS = the gear); a card (n = back) */

static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float smooth(float e0, float e1, float x) { float t = clamp01((x - e0) / (e1 - e0)); return t * t * (3 - 2 * t); }

/* ------------------------------------------------------------------ art */
static uint32_t over(uint32_t dst, uint32_t src)    /* straight-alpha "src over dst" */
{
    float sa = (float)(src >> 24) / 255.0f, da = (float)(dst >> 24) / 255.0f, oa = sa + da * (1 - sa);
    if (oa <= 0) return 0;
    uint32_t out = (uint32_t)(oa * 255.0f + 0.5f) << 24;
    for (int s = 0; s <= 16; s += 8) {
        float sc = (float)((src >> s) & 255), dc = (float)((dst >> s) & 255);
        out |= (uint32_t)((sc * sa + dc * da * (1 - sa)) / oa + 0.5f) << s;
    }
    return out;
}

static void put(PG_Image *im, int x, int y, uint32_t rgb, float cov)
{
    if (cov <= 0) return;
    uint32_t *p = &im->px[y * im->w + x];
    *p = over(*p, (rgb & 0xFFFFFFu) | ((uint32_t)(clamp01(cov) * 255.0f + 0.5f) << 24));
}

static float sd_caps(const Cap *c, int n, float px, float py)
{
    float d = 1e9f;
    for (int i = 0; i < n; i++) {
        float vx = c[i].bx - c[i].ax, vy = c[i].by - c[i].ay, wx = px - c[i].ax, wy = py - c[i].ay;
        float l2 = vx * vx + vy * vy, t = l2 > 0 ? clamp01((wx * vx + wy * vy) / l2) : 0;
        float e = hypotf(wx - vx * t, wy - vy * t) - c[i].r;
        if (e < d) d = e;
    }
    return d;
}

static uint32_t mix(uint32_t a, uint32_t b, float t) { return pg_argb_lerp(a, b, clamp01(t)) & 0xFFFFFFu; }

static SDL_Texture *upload(SDL_Renderer *r, PG_Image *im, SDL_BlendMode mode)
{
    if (!im) return NULL;
    SDL_Texture *t = pg_texture_from_image(r, im, true);
    pg_img_free(im);
    if (t) SDL_SetTextureBlendMode(t, mode);
    return t;
}

/* layer 0: the body, dark glass that is denser and brighter towards the rim (multiplied by the bubble's colour);
 * layer 1: the glass, rim light and window highlights (added); layer 2: a thin rainbow film on the rim (added, turns) */
static SDL_Texture *paint_bubble(SDL_Renderer *r, int layer)
{
    PG_Image *im = pg_img_new(TB, TB, 0);
    if (!im) return NULL;
    float c = TB * 0.5f, rad = TB * 0.5f - 2.0f;
    for (int y = 0; y < TB; y++)
        for (int x = 0; x < TB; x++) {
            float nx = ((float)x + 0.5f - c) / rad, ny = ((float)y + 0.5f - c) / rad, d = sqrtf(nx * nx + ny * ny);
            float cov = clamp01((1.0f - d) * rad + 0.5f);
            if (cov <= 0) continue;
            if (layer == 0) {
                float v = 0.34f + 0.66f * powf(d, 2.6f) + 0.12f * clamp01(ny) * (1.0f - d);
                float a = (0.66f + 0.32f * powf(d, 3.0f)) * cov;
                uint32_t g = (uint32_t)(clamp01(v) * 255.0f);
                im->px[y * TB + x] = PG_ARGB((uint32_t)(a * 255.0f), g, g, g);
            } else if (layer == 1) {
                float ang = atan2f(ny, nx);
                float rim = smooth(0.80f, 0.99f, d) * 0.42f;
                float w = powf(fmaxf(0.0f, cosf(ang + 2.36f)), 5.0f);                 /* upper left */
                float arc = smooth(0.56f, 0.70f, d) * (1.0f - smooth(0.80f, 0.90f, d)) * w * 0.62f;
                float sx = nx + 0.30f, sy = ny + 0.46f;
                float spot = (1.0f - smooth(0.05f, 0.10f, sqrtf(sx * sx * 0.6f + sy * sy * 1.6f))) * 0.9f;
                float lw = powf(fmaxf(0.0f, cosf(ang - 0.79f)), 3.0f);                /* lower right: light through the glass */
                float low = smooth(0.70f, 0.88f, d) * (1.0f - smooth(0.92f, 1.0f, d)) * lw * 0.32f;
                float a = clamp01(rim + arc + spot + low) * cov;
                im->px[y * TB + x] = PG_ARGB((uint32_t)(a * 255.0f), 255, 255, 255);
            } else {
                float band = 1.0f - smooth(0.0f, 0.04f, fabsf(d - 0.95f));
                PG_Color col = pg_hsv(atan2f(ny, nx) * 57.29578f + 180.0f, 0.55f, 1.0f);
                im->px[y * TB + x] = PG_ARGB((uint32_t)(band * 0.50f * cov * 255.0f), col.r, col.g, col.b);
            }
        }
    return upload(r, im, layer ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
}

/* fill a shape given as a signed distance (px) with an outline: one sample per pixel, edges anti-aliased */
#define OUTLINE 0x161A34u

/* a pointing hand, the classic "tap here" pointer: index finger up on the left, three curled fingers showing their
 * knuckles on the right, the thumb folded across the front, a blue cuff */
static SDL_Texture *paint_hand(SDL_Renderer *r)
{
    enum { N = 128 };
    PG_Image *im = pg_img_new(N, N, 0);
    if (!im) return NULL;
    static const Cap cuff[] = { { 50, 112, 86, 112, 12 } };
    static const Cap glove[] = {
        { 46, 13, 46, 70, 11 },                                  /* index finger */
        { 56, 84, 86, 84, 21 },                                  /* fist */
        { 64, 66, 64, 68, 10 }, { 80, 67, 80, 69, 10 }, { 95, 73, 95, 75, 10 },   /* curled fingers */
    };
    static const Cap thumb[] = { { 34, 74, 64, 94, 9 } };
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float dc = sd_caps(cuff, 1, px, py), dg = sd_caps(glove, 5, px, py), dt = sd_caps(thumb, 1, px, py);
            float sh = (px - 30.0f) / 76.0f * 0.7f + (py - 50.0f) / 70.0f * 0.3f;  /* lit from the upper left */
            put(im, x, y, OUTLINE, 0.5f - (fminf(fminf(dc, dg), dt) - 4.0f));
            put(im, x, y, mix(0x5CA8FF, 0x2C66D8, (py - 100.0f) / 24.0f), 0.5f - dc);
            put(im, x, y, OUTLINE, 0.5f - (dg - 3.0f));
            put(im, x, y, mix(0xFFFFFF, 0xB4BEDC, sh), 0.5f - dg);
            put(im, x, y, OUTLINE, 0.5f - (dt - 3.0f));
            put(im, x, y, mix(0xFFFFFF, 0xC4CCE6, sh - 0.15f), 0.5f - dt);
        }
    pg_img_line(im, 72.0f, 70.0f, 72.0f, 78.0f, 3.0f, 0xFF161A34u);   /* gaps between the knuckles */
    pg_img_line(im, 88.0f, 72.0f, 88.0f, 80.0f, 3.0f, 0xFF161A34u);
    pg_img_line(im, 41.0f, 20.0f, 41.0f, 56.0f, 3.0f, 0x90FFFFFFu);   /* shine on the finger */
    return upload(r, im, SDL_BLENDMODE_BLEND);
}

static SDL_Texture *paint_gear(SDL_Renderer *r)
{
    enum { N = 128 };
    PG_Image *im = pg_img_new(N, N, 0);
    if (!im) return NULL;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float px = (float)x + 0.5f - 64.0f, py = (float)y + 0.5f - 64.0f, rr = hypotf(px, py), ang = atan2f(py, px);
            float outer = 42.0f + 13.0f * smooth(-0.25f, 0.30f, cosf(ang * 8.0f));
            float d = fmaxf(rr - outer, 15.0f - rr);
            put(im, x, y, OUTLINE, 0.5f - (d - 4.0f));
            uint32_t col = mix(0xF4F7FF, 0xA4B0D0, (py + 50.0f) / 100.0f);
            if (rr > 25.0f && rr < 31.0f) col = mix(col, 0x7C88B0, 0.45f);                    /* a groove */
            put(im, x, y, col, 0.5f - d);
        }
    return upload(r, im, SDL_BLENDMODE_BLEND);
}

static SDL_Texture *paint_arrow(SDL_Renderer *r)
{
    enum { N = 128 };
    PG_Image *im = pg_img_new(N, N, 0);
    if (!im) return NULL;
    static const Cap arrow[] = { { 36, 64, 96, 64, 12 }, { 36, 64, 64, 36, 12 }, { 36, 64, 64, 92, 12 } };
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f, d = sd_caps(arrow, 3, px, py);
            put(im, x, y, OUTLINE, 0.5f - (d - 4.0f));
            put(im, x, y, mix(0xFFFFFF, 0xB8C4E4, (py - 36.0f) / 56.0f), 0.5f - d);
        }
    return upload(r, im, SDL_BLENDMODE_BLEND);
}

/* the controller badge: pads.c draws it with shapes; draw it once into a texture so it can fade */
static SDL_Texture *paint_pad(SDL_Renderer *r)
{
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, 184, 108);
    if (!t) return NULL;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(r, t);
    SDL_RenderSetScale(r, 1.0f, 1.0f);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 236, 238, 244, 0);                 /* clear to the body colour, see-through: no dark fringe */
    SDL_RenderClear(r);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    pad_art(r, 92, 56, 0.5f, 0, 0);
    pg_canvas_restore(r);
    return t;
}

int bubbles_init(SDL_Renderer *r)
{
    t_body = paint_bubble(r, 0);
    t_glass = paint_bubble(r, 1);
    t_film = paint_bubble(r, 2);
    t_hand = paint_hand(r);
    t_gear = paint_gear(r);
    t_arrow = paint_arrow(r);
    t_pad = paint_pad(r);
    PG_Image *im = pg_img_new(64, 64, 0);
    if (im) for (int i = 0; i < 64 * 64; i++) im->px[i] = 0xFFFFFFFFu;
    t_sheen = upload(r, im, SDL_BLENDMODE_ADD);
    if (!t_body || !t_glass || !t_film || !t_hand || !t_gear || !t_arrow || !t_pad || !t_sheen) { pg_log("menu: could not paint the bubbles"); return 1; }
    bubbles_layout();
    return 0;
}

void bubbles_shutdown(void)
{
    SDL_Texture **all[] = { &t_body, &t_glass, &t_film, &t_hand, &t_gear, &t_arrow, &t_pad, &t_sheen };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (*all[i]) { SDL_DestroyTexture(*all[i]); *all[i] = NULL; }
}

/* ---------------------------------------------------------------- layout */
/* covers inside a closed bubble: polar positions around its centre, sized so they never leave the glass */
static void slot_layout(int k)
{
    int n = n_vis[k];
    for (int j = 0; j < n; j++) {
        Item *it = &items[vis[k][j]];
        float rr = 0, a = 0, s;
        if (n == 1) s = 150;
        else if (n == 2) { rr = 62; a = (float)j * PG_PI; s = 106; }
        else if (n == 3) { rr = 66; a = -PG_PI * 0.5f + (float)j * PG_TAU / 3.0f; s = 96; }
        else if (n == 4) { rr = 74; a = -PG_PI * 0.75f + (float)j * PG_PI * 0.5f; s = 90; }
        else if (n <= 9) {                                       /* one in the middle, a ring around it */
            int m = n - 1;
            float ring = m <= 5 ? 92.0f : 106.0f;
            if (j > 0) { rr = ring; a = -PG_PI * 0.5f + (float)(j - 1) * PG_TAU / (float)m; }
            s = fminf(80.0f, 0.84f * PG_TAU * ring / (float)m);
        } else {                                                 /* one in the middle, six around it, the rest outside */
            if (j >= 1 && j <= 6) { rr = 64; a = -PG_PI * 0.5f + (float)(j - 1) * PG_TAU / 6.0f; }
            else if (j > 6) { rr = 126; a = -PG_PI * 0.5f + (float)(j - 7) * PG_TAU / (float)(n - 7); }
            s = fminf(54.0f, 0.84f * PG_TAU * 126.0f / (float)(n - 7));
        }
        it->br = rr; it->ba = a; it->bsize = s;
    }
}

/* cards of an opened bubble: everything on one screen, above the back bubble */
static void grid_layout(int k)
{
    int n = n_vis[k], cols, rows;
    float size, px;
    if (n <= 3)       { cols = n > 0 ? n : 1; rows = 1; size = 200; px = 250; }
    else if (n == 4)  { cols = 4; rows = 1; size = 176; px = 212; }
    else if (n <= 8)  { cols = 4; rows = 2; size = 150; px = 200; }
    else if (n <= 10) { cols = 5; rows = 2; size = 140; px = 172; }
    else if (n <= 15) { cols = 5; rows = 3; size = 100; px = 160; }
    else              { cols = 6; rows = 3; size = 96; px = 136; }
    float cell = size + (rows == 3 ? 34.0f : 52.0f), top = 24.0f + (396.0f - (float)rows * cell) * 0.5f;
    pitch[k] = px;
    for (int j = 0; j < n; j++) {
        Item *it = &items[vis[k][j]];
        int row = j / cols, col = j % cols, in_row = n - row * cols;
        if (in_row > cols) in_row = cols;
        it->gx = PG_W * 0.5f + ((float)col - (float)(in_row - 1) * 0.5f) * px;
        it->gy = top + (float)row * cell + size * 0.5f;
        it->gsize = size;
    }
}

void bubbles_layout(void)
{
    n_vis[0] = n_vis[1] = 0;
    for (int i = 0; i < n_items; i++) if (!items[i].hidden) { int k = items[i].kind; vis[k][n_vis[k]++] = i; }
    for (int k = 0; k < KINDS; k++) shown[k] = n_vis[k] > 0;
    if (!shown[0] && !shown[1]) shown[0] = shown[1] = true;      /* nothing ticked: two empty bubbles, not a blank screen */
    if (shown[0] && shown[1]) { bub_x[KIND_PAD] = 250; bub_x[KIND_TOUCH] = 710; gear_x = 480; gear_y = 474; }
    else { bub_x[0] = bub_x[1] = 480; gear_x = 790; gear_y = 452; }
    for (int k = 0; k < KINDS; k++) { slot_layout(k); grid_layout(k); }
}

void bubbles_home(void) { open_k = -1; open_t = 0; open_dir = 0; chosen = -1; idle_ticks = 0; gear_guard = 30; }
bool bubbles_launching(void) { return chosen >= 0; }

static float bub_y(int k, float tm) { return BUB_Y + 4.0f * sinf(tm * 0.8f + (float)k * 1.9f); }

/* ----------------------------------------------------------------- input */
static void burst(float x, float y, int n)
{
    for (int i = 0, k = 0; i < MAX_SPARKS && k < n; i++) {
        if (sparks[i].life > 0) continue;
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(60, 260);
        sparks[i] = (Spark){ x, y, cosf(a) * s, sinf(a) * s - 80, 1.0f, pg_rand_range(0, 360) };
        k++;
    }
}

static bool in_corner(float x, float y) { return (x < CORNER || x > PG_W - CORNER) && (y < CORNER || y > PG_H - CORNER); }

static void open_bubble(int k, float x, float y)
{
    wob[k] = 0;
    if (n_vis[k] > 0) { open_k = k; open_dir = 1; foc_card = 0; pg_sfx_pop(0.5f); burst(x, y, 18); }   /* the bubble opens */
}

static void go_back(void) { wob[KINDS + 1] = 0; open_dir = -1; pg_sfx_squish(0.45f, 1.1f); }

static void choose_card(int j)
{
    const Item *it = &items[vis[open_k][j]];
    chosen = vis[open_k][j]; chosen_t = 0;
    pg_sfx_sparkle(0.5f); burst(it->gx, it->gy, 26);            /* a game was chosen */
}

/* the controller: returns true when the settings were opened */
static bool pad_update(float tm, bool *any)
{
    int dx, dy;
    uint32_t pr;
    if (nav_read(&dx, &dy, &pr)) *any = true;
    if (chosen >= 0 || open_dir) return false;
    float xs[MAX_ITEMS + 1], ys[MAX_ITEMS + 1];
    if (open_k < 0) {                                            /* the main screen: the bubbles and the gear */
        int id[KINDS + 1], n = 0, cur = 0;
        for (int k = 0; k < KINDS; k++) if (shown[k]) { xs[n] = bub_x[k]; ys[n] = bub_y(k, tm); id[n++] = k; }
        if (settings_gear_shown()) { xs[n] = gear_x; ys[n] = gear_y; id[n++] = KINDS; }
        if (!n) return false;
        for (int j = 0; j < n; j++) if (id[j] == foc_main) cur = j;
        if (dx && !dy && id[cur] == KINDS && gear_x < 600) cur = dx < 0 ? 0 : n - 2;   /* gear between the bubbles: sideways leaves it */
        else cur = nav_move(xs, ys, n, cur, dx, dy);
        foc_main = id[cur];
        if (!(pr & (PG_PAD_A | PG_PAD_START))) return false;
        if (foc_main < KINDS) open_bubble(foc_main, xs[cur], ys[cur]);
        else if (!gear_guard) { wob[KINDS] = 0; settings_open(); pg_sfx_tap(0.5f); return true; }
    } else if (open_t >= 1) {                                    /* an opened bubble: its cards and the back bubble */
        int n = n_vis[open_k];
        for (int j = 0; j < n; j++) { xs[j] = items[vis[open_k][j]].gx; ys[j] = items[vis[open_k][j]].gy; }
        xs[n] = BACK_X; ys[n] = BACK_Y;
        if (foc_card < 0 || foc_card > n) foc_card = 0;
        foc_card = nav_move(xs, ys, n + 1, foc_card, dx, dy);
        if (pr & PG_PAD_B) go_back();
        else if (pr & (PG_PAD_A | PG_PAD_START)) { if (foc_card == n) go_back(); else choose_card(foc_card); }
    }
    return false;
}

void bubbles_update(void)
{
    const PG_Touch *t = pg_touches();
    float tm = pg_time();
    bool any = false;
    for (int k = 0; k < KINDS + 2; k++) if (wob[k] < 999) wob[k]++;
    if (gear_guard > 0) gear_guard--;
    if (open_dir) {
        open_t += (float)open_dir / OPEN_TICKS;
        if (open_t >= 1) { open_t = 1; open_dir = 0; }
        else if (open_t <= 0) { open_t = 0; open_dir = 0; open_k = -1; gear_guard = 30; }   /* no gear tap right after back */
    }
    if (pad_update(tm, &any)) return;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE) continue;
        any = true;
        if (t[i].state != PG_TOUCH_DOWN || chosen >= 0 || open_dir || in_corner(t[i].x, t[i].y)) continue;
        float x = t[i].x, y = t[i].y;
        if (open_k < 0) {                                        /* the main screen */
            for (int k = 0; k < KINDS; k++) {
                if (!shown[k] || hypotf(x - bub_x[k], y - bub_y(k, tm)) > BUB_R + HIT_PAD) continue;
                open_bubble(k, x, y);
                break;
            }
            if (open_k < 0 && settings_gear_shown() && !gear_guard && hypotf(x - gear_x, y - gear_y) < GEAR_R + HIT_PAD) {
                wob[KINDS] = 0;
                settings_open();
                pg_sfx_tap(0.5f);
                return;
            }
        } else if (open_t >= 1) {                                /* inside an opened bubble */
            if (hypotf(x - BACK_X, y - BACK_Y) < BACK_R + HIT_PAD) { go_back(); continue; }
            for (int j = 0; j < n_vis[open_k]; j++) {
                const Item *it = &items[vis[open_k][j]];
                float h = it->gsize * 0.5f + HIT_PAD * 0.5f;
                if (fabsf(x - it->gx) < h && y > it->gy - h && y < it->gy + h + 26.0f) {
                    choose_card(j);
                    break;
                }
            }
        }
    }
    idle_ticks = any ? 0 : idle_ticks + 1;
    for (int i = 0; i < MAX_SPARKS; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->vy += 420 * PG_DT; s->x += s->vx * PG_DT; s->y += s->vy * PG_DT; s->life -= PG_DT * 1.3f;
    }
    if (chosen >= 0 && ++chosen_t >= CHOOSE_TICKS) menu_finish(items[chosen].id);
}

/* ---------------------------------------------------------------- drawing */
static float wobble(int k) { float w = (float)wob[k]; return w >= 999 ? 0.0f : 0.09f * expf(-w / 11.0f) * cosf(w * 0.55f); }

static void copy_scaled(SDL_Renderer *r, SDL_Texture *t, float cx, float cy, float w, float h, PG_Color c, float a, double angle)
{
    if (!t || a <= 0.004f) return;
    SDL_FRect d = { cx - w * 0.5f, cy - h * 0.5f, w, h };
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, (uint8_t)(clamp01(a) * 255.0f));
    SDL_RenderCopyExF(r, t, NULL, &d, angle, NULL, SDL_FLIP_NONE);
}

static void bubble_back(SDL_Renderer *r, float cx, float cy, float rad, PG_Color tint, float a, float sq)
{
    copy_scaled(r, t_body, cx, cy, rad * 2.0f * (1.0f + sq), rad * 2.0f * (1.0f - sq), tint, a, 0);
}

static void bubble_front(SDL_Renderer *r, float cx, float cy, float rad, float a, float sq)
{
    float w = rad * 2.0f * (1.0f + sq), h = rad * 2.0f * (1.0f - sq);
    PG_Color white = { 255, 255, 255, 255 };
    copy_scaled(r, t_film, cx, cy, w, h, white, a * 0.9f, fmod((double)pg_time() * 7.0, 360.0));   /* the film turns slowly */
    copy_scaled(r, t_glass, cx, cy, w, h, white, a, 0);
}

void bubble_draw(SDL_Renderer *r, float cx, float cy, float rad, PG_Color tint, float body_a, float glass_a)
{
    bubble_back(r, cx, cy, rad, tint, body_a, 0);
    bubble_front(r, cx, cy, rad, glass_a, 0);
}

void kind_icon(SDL_Renderer *r, int kind, float cx, float cy, float size, float alpha)
{
    SDL_Texture *t = kind == KIND_PAD ? t_pad : t_hand;
    int w, h;
    if (!t || SDL_QueryTexture(t, NULL, NULL, &w, &h) != 0) return;
    float k = size / (float)(w > h ? w : h);
    copy_scaled(r, t, cx, cy, (float)w * k, (float)h * k, (PG_Color){ 255, 255, 255, 255 }, alpha, 0);
}

void gear_icon(SDL_Renderer *r, float cx, float cy, float size, float angle_deg, float alpha)
{
    copy_scaled(r, t_gear, cx, cy, size, size, (PG_Color){ 255, 255, 255, 255 }, alpha, angle_deg);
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

/* a cover as a rocking game case: shadow, edge, face, and now and then a highlight sweeping across */
static void draw_card(SDL_Renderer *r, const Item *it, float x, float y, float size, float yaw, float fade, float shadow, float sweep)
{
    uint8_t a = (uint8_t)(255.0f * clamp01(fade));
    if (shadow > 0) {
        card_face(r, t_mask, x + size * 0.05f, y + size * 0.08f, size * 1.04f, yaw, 0, pg_rgba(0, 0, 0, (uint8_t)(80.0f * fade * shadow)), -9);
        card_face(r, t_mask, x + size * 0.02f, y + size * 0.04f, size * 1.02f, yaw, 0, pg_rgba(0, 0, 0, (uint8_t)(70.0f * fade * shadow)), -9);
    }
    PG_Color side = pg_color_lerp(it->tint, pg_rgb(10, 12, 30), 0.55f); side.a = a;
    card_face(r, t_mask, x, y, size, yaw, size * 0.09f, side, -9);          /* the back of the case shows as its edge */
    uint8_t lit = (uint8_t)(232.0f + 23.0f * cosf(yaw * 4.0f));
    card_face(r, it->tex, x, y, size, yaw, 0, pg_rgba(lit, lit, lit, a), -9);
    if (sweep > -0.3f && sweep < 1.3f) card_face(r, t_sheen, x, y, size, yaw, 0, pg_rgba(255, 255, 255, (uint8_t)(70.0f * fade)), sweep);
}

/* where a cover floats inside a closed bubble at (cx,cy) of radius rad */
static void slot_pos(const Item *it, float cx, float cy, float rad, float tm, float *x, float *y, float *s)
{
    float k = rad / BUB_R, a = it->ba + tm * 0.05f;
    *x = cx + cosf(a) * it->br * k;
    *y = cy + sinf(a) * it->br * k + 2.5f * sinf(tm * 1.1f + it->phase);
    *s = it->bsize * k;
}

static void badge(SDL_Renderer *r, int k, float cx, float cy, float a)
{
    if (a <= 0.004f) return;
    PG_Color rim = pg_color_lerp(tint_of[k], pg_rgb(255, 255, 255), 0.35f), core = pg_color_lerp(tint_of[k], pg_rgb(8, 10, 26), 0.72f);
    pg_glow(r, cx, cy, 64, pg_alpha(tint_of[k], 0.30f * a));
    pg_disc(r, cx, cy, 37, pg_alpha(rim, a));
    pg_disc(r, cx, cy, 33, pg_alpha(core, a));
    kind_icon(r, k, cx, cy + (k == KIND_TOUCH ? 1.0f : 2.0f), k == KIND_TOUCH ? 50.0f : 56.0f, a);
}

static void closed_bubble(SDL_Renderer *r, int k, float tm, float a, float cue)
{
    if (a <= 0.004f) return;
    float cx = bub_x[k], cy = bub_y(k, tm);
    float rad = BUB_R * (1.0f + 0.010f * sinf(tm * 1.3f + (float)k) + 0.06f * cue) * (0.85f + 0.15f * a);
    float sq = wobble(k) + 0.012f * sinf(tm * 1.7f + (float)k * 2.0f);
    pg_glow(r, cx, cy + 10, rad * 1.30f, pg_alpha(tint_of[k], 0.16f * a));
    bubble_back(r, cx, cy, rad, tint_of[k], 0.96f * a, sq);
    for (int j = 0; j < n_vis[k]; j++) {
        const Item *it = &items[vis[k][j]];
        float x, y, s;
        slot_pos(it, cx, cy, rad, tm, &x, &y, &s);
        draw_card(r, it, x, y, s, sinf(tm * 0.55f + it->phase) * 0.14f, a, 0.6f, -9);
    }
    bubble_front(r, cx, cy, rad, a, sq);
    if (cue > 0) {                                               /* idle: a ring rolls out from the bubble */
        float ph = clamp01(cue);
        pg_ring(r, cx, cy, rad * (1.02f + 0.20f * (1.0f - ph)), 4, pg_alpha(pg_color_lerp(tint_of[k], pg_rgb(255, 255, 255), 0.5f), 0.45f * ph * a));
    }
    badge(r, k, cx, cy + rad - 6.0f, a);
    if (nav_active() && foc_main == k && a > 0.9f) nav_circle(r, cx, cy, rad + 8.0f);
}

static void small_bubble(SDL_Renderer *r, float cx, float cy, float rad, float a, int wk, bool gear, float tm)
{
    if (a <= 0.004f) return;
    float sq = wobble(wk) + 0.015f * sinf(tm * 1.9f + cx);
    pg_glow(r, cx, cy, rad * 1.5f, pg_alpha(steel, 0.18f * a));
    bubble_back(r, cx, cy, rad, steel, 0.96f * a, sq);
    if (gear) gear_icon(r, cx, cy, rad * 1.28f, tm * 12.0f, a);
    else copy_scaled(r, t_arrow, cx, cy, rad * 1.30f, rad * 1.30f, (PG_Color){ 255, 255, 255, 255 }, a, 0);
    bubble_front(r, cx, cy, rad, a, sq);
}

/* the bubble that is opening, open or closing: it grows past the screen while its covers fly out into cards */
static void opened_bubble(SDL_Renderer *r, int k, float tm, float e)
{
    float cx0 = bub_x[k], cy0 = bub_y(k, tm);
    float cx = cx0 + (PG_W * 0.5f - cx0) * e, cy = cy0 + (PG_H * 0.5f - cy0) * e;
    float rad = BUB_R + (660.0f - BUB_R) * e;
    float sel = chosen >= 0 ? fminf((float)chosen_t / 26.0f, 1.0f) : 0.0f;
    sel = sel * sel * (3 - 2 * sel);
    bubble_back(r, cx, cy, rad, tint_of[k], 0.96f * (1.0f - e), 0);
    int hint = (idle_ticks > 150 && chosen < 0 && e >= 1 && n_vis[k] > 0) ? ((idle_ticks - 150) / 110) % n_vis[k] : -1;   /* cards take turns */
    float hint_k = hint >= 0 ? sinf(PG_PI * (float)((idle_ticks - 150) % 110) / 110.0f) : 0.0f;
    for (int pass = 0; pass < 2; pass++)
        for (int j = 0; j < n_vis[k]; j++) {
            int i = vis[k][j];
            const Item *it = &items[i];
            bool me = i == chosen;
            if ((pass == 1) != me) continue;                     /* the chosen card is drawn last, on top */
            float bx, by, bs;
            slot_pos(it, cx0, cy0, BUB_R, tm, &bx, &by, &bs);
            float gy = it->gy + sinf(tm * 1.1f + it->phase) * 2.5f;
            float x = bx + (it->gx - bx) * e, y = by + (gy - by) * e, size = bs + (it->gsize - bs) * e;
            float yaw = sinf(tm * 0.55f + it->phase) * (0.14f + 0.06f * e);
            float fade = me ? 1.0f : 1.0f - 0.8f * sel;
            if (j == hint) { size *= 1.0f + 0.10f * hint_k; y -= 10.0f * hint_k; }
            if (me) {
                x += (PG_W * 0.5f - x) * sel; y += (PG_H * 0.5f - 6.0f - y) * sel;
                size += (330.0f - size) * sel; yaw *= 1.0f - sel;
            }
            float sweep = fmodf(tm * 0.22f + it->phase * 0.37f, 2.6f) - 0.6f;   /* a slow highlight crosses each cover now and then */
            if (j == hint) sweep = -0.3f + 1.6f * (float)((idle_ticks - 150) % 110) / 110.0f;
            bool focus = nav_active() && j == foc_card && chosen < 0 && e >= 1;
            if (focus) size *= 1.07f;
            draw_card(r, it, x, y, size, yaw, fade, 0.6f + 0.4f * e, e >= 1 ? sweep : -9);
            if (focus) nav_frame(r, x, y, size + 16.0f, size + 16.0f);
            float la = (me ? 1.0f - sel * 2.0f : fade) * clamp01((e - 0.8f) / 0.2f);
            if (la > 0.01f) {                                    /* names under the cards (for the grown-ups) */
                int ls = pg_text_width_px(it->name, 2) > (int)pitch[k] - 12 ? 1 : 2;
                float lw = (float)pg_text_width_px(it->name, ls);
                pg_text(r, it->gx - lw * 0.5f, it->gy + it->gsize * 0.5f + (it->gsize < 110 ? 8.0f : 12.0f) + (ls == 1 ? 3.0f : 0.0f), ls,
                        pg_rgba(232, 238, 255, (uint8_t)(235.0f * la)), "%s", it->name);
            }
        }
    bubble_front(r, cx, cy, rad, 1.0f - e, 0);
    badge(r, k, cx, cy + rad - 6.0f, 1.0f - 2.0f * e);
    float ba = clamp01(e * 2.0f - 1.0f) * (1.0f - sel);
    small_bubble(r, BACK_X, BACK_Y, BACK_R * (0.7f + 0.3f * ba), ba, KINDS + 1, false, tm);
    if (nav_active() && foc_card == n_vis[k] && chosen < 0 && e >= 1) nav_circle(r, BACK_X, BACK_Y, BACK_R + 7.0f);
}

void bubbles_render(SDL_Renderer *r)
{
    float tm = pg_time();
    float e = open_t * open_t * (3 - 2 * open_t);
    backdrop(r, tm, open_k >= 0 ? tint_of[open_k] : tint_of[KIND_TOUCH], open_k >= 0 ? 0.6f * e : 0.0f);
    int cue = -1;
    float cue_k = 0;
    if (open_k < 0 && idle_ticks > 150) {                        /* idle: the child's bubble (touch) swells every 2 s */
        cue = shown[KIND_TOUCH] && n_vis[KIND_TOUCH] ? KIND_TOUCH : KIND_PAD;
        cue_k = sinf(PG_PI * (float)((idle_ticks - 150) % 120) / 120.0f);
    }
    for (int k = 0; k < KINDS; k++) if (shown[k] && k != open_k) closed_bubble(r, k, tm, 1.0f - e, k == cue ? cue_k : 0.0f);
    if (settings_gear_shown()) small_bubble(r, gear_x, gear_y, GEAR_R, 1.0f - e, KINDS, true, tm);
    if (settings_gear_shown() && nav_active() && foc_main == KINDS && open_k < 0) nav_circle(r, gear_x, gear_y, GEAR_R + 7.0f);
    if (open_k >= 0) opened_bubble(r, open_k, tm, e);
    for (int i = 0; i < MAX_SPARKS; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        PG_Color c = pg_hsv(s->hue, 0.5f, 1.0f);
        float k = s->life > 0.3f ? 1.0f : s->life / 0.3f;
        pg_glow(r, s->x, s->y, 16 * k, pg_alpha(c, 0.7f));
        pg_disc(r, s->x, s->y, 3.5f * k, c);
    }
}

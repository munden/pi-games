/* pads.c - controller screens of the menu (for the grown-up):
 *   padmenu: choose PS5, XBOX or CUSTOM. Prints "ps5", "xbox" or "custom" on stdout (nothing = back).
 *   padmap:  a blank controller you teach button by button. It watches the first joystick, asks for each control in turn,
 *            and writes an SDL mapping line to the file named by $PG_PADMAP_FILE (the SDK loads that file at start).
 * pad_art() draws a controller and is also used by the pairing message screen. */
#include "pg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ART_PS5, ART_XBOX, ART_BLANK };
enum { C_A, C_B, C_X, C_Y, C_LB, C_RB, C_LT, C_RT, C_BACK, C_START, C_UP, C_DOWN, C_LEFT, C_RIGHT, C_LSX, C_LSY, C_COUNT, C_PAIR1 = 30, C_PAIR2 = 31 };

void pad_art(SDL_Renderer *r, float cx, float cy, float s, int style, uint32_t hl);

static const struct { float x, y; } cpos[C_COUNT] = {
    { 98, 10 }, { 118, -10 }, { 78, -10 }, { 98, -30 }, { -98, -66 }, { 98, -66 }, { -98, -86 }, { 98, -86 },
    { -52, -40 }, { 52, -40 }, { -98, -26 }, { -98, 6 }, { -114, -10 }, { -82, -10 }, { -48, 38 }, { -48, 38 },
};

static void dot(SDL_Renderer *r, float x, float y, float rad, PG_Color c, bool lit)
{
    if (lit) {
        float p = 0.5f + 0.5f * sinf(pg_time() * 7.0f);
        pg_glow(r, x, y, rad * (2.6f + p), pg_rgb(255, 210, 60));
        pg_disc(r, x, y, rad + 2, pg_rgb(255, 235, 120));
    } else pg_disc(r, x, y, rad, c);
}

void pad_art(SDL_Renderer *r, float cx, float cy, float s, int style, uint32_t hl)
{
    #define X(v) (cx + (v) * s)
    #define Y(v) (cy + (v) * s)
    #define LIT(c) ((hl >> (c)) & 1u)
    PG_Color body = style == ART_PS5 ? pg_rgb(236, 238, 244) : style == ART_XBOX ? pg_rgb(52, 56, 66) : pg_rgb(96, 108, 150);
    PG_Color dark = style == ART_PS5 ? pg_rgb(40, 42, 52) : style == ART_XBOX ? pg_rgb(22, 24, 30) : pg_rgb(50, 58, 90);
    PG_Color key = style == ART_XBOX ? pg_rgb(92, 98, 112) : style == ART_PS5 ? pg_rgb(200, 204, 214) : pg_rgb(150, 160, 200);
    /* shoulders and triggers peek out behind the body */
    for (int side = -1; side <= 1; side += 2) {
        int lt = side < 0 ? C_LT : C_RT, lb = side < 0 ? C_LB : C_RB;
        pg_rect(r, X(side * 98), Y(-84), 56 * s, 22 * s, 0, LIT(lt) ? pg_rgb(255, 225, 90) : dark);
        pg_rect(r, X(side * 98), Y(-66), 70 * s, 16 * s, 0, LIT(lb) ? pg_rgb(255, 225, 90) : key);
    }
    pg_disc(r, X(-112), Y(-4), 62 * s, body); pg_disc(r, X(112), Y(-4), 62 * s, body);
    pg_rect(r, X(0), Y(-12), 224 * s, 100 * s, 0, body);
    pg_disc(r, X(-124), Y(52), 44 * s, body); pg_disc(r, X(124), Y(52), 44 * s, body);
    pg_rect(r, X(-140), Y(26), 56 * s, 60 * s, 0, body); pg_rect(r, X(140), Y(26), 56 * s, 60 * s, 0, body);
    /* d-pad and sticks: Xbox has the left stick on top, the others the d-pad */
    float dx = style == ART_XBOX ? -52 : -98, dy = style == ART_XBOX ? 38 : -10;
    float lsx = style == ART_XBOX ? -98 : -48, lsy = style == ART_XBOX ? -10 : 38;
    pg_rect(r, X(dx), Y(dy), 46 * s, 15 * s, 0, dark); pg_rect(r, X(dx), Y(dy), 15 * s, 46 * s, 0, dark);
    if (style == ART_BLANK) {
        if (LIT(C_UP)) dot(r, X(dx), Y(dy - 16), 8 * s, dark, true);
        if (LIT(C_DOWN)) dot(r, X(dx), Y(dy + 16), 8 * s, dark, true);
        if (LIT(C_LEFT)) dot(r, X(dx - 16), Y(dy), 8 * s, dark, true);
        if (LIT(C_RIGHT)) dot(r, X(dx + 16), Y(dy), 8 * s, dark, true);
    }
    pg_disc(r, X(lsx), Y(lsy), 24 * s, dark); dot(r, X(lsx), Y(lsy), 15 * s, key, LIT(C_LSX) || LIT(C_LSY));
    pg_disc(r, X(48), Y(38), 24 * s, dark); pg_disc(r, X(48), Y(38), 15 * s, key);
    /* face buttons */
    static const uint32_t xb[4] = { 0x6BCB3C, 0xE2473C, 0x3C8BE2, 0xF2C230 };
    for (int k = 0; k < 4; k++) {
        PG_Color c = style == ART_XBOX ? pg_hex(xb[k]) : key;
        dot(r, X(cpos[k].x), Y(cpos[k].y), 10 * s, c, LIT(k));
    }
    /* centre: touchpad / logo, small buttons */
    if (style == ART_PS5) {
        pg_rect(r, X(0), Y(-26), 92 * s, 46 * s, 0, dark);
        dot(r, X(-58), Y(-44), 6 * s, dark, LIT(C_PAIR1));                 /* Create */
        pg_disc(r, X(58), Y(-44), 6 * s, dark);
        dot(r, X(0), Y(22), 10 * s, dark, LIT(C_PAIR2));                   /* PS */
    } else if (style == ART_XBOX) {
        dot(r, X(0), Y(-34), 15 * s, pg_rgb(230, 232, 238), LIT(C_PAIR2)); /* Xbox logo */
        pg_disc(r, X(-26), Y(-8), 6 * s, key); pg_disc(r, X(26), Y(-8), 6 * s, key);
        dot(r, X(-44), Y(-66), 7 * s, key, LIT(C_PAIR1));                  /* pair button on the top edge */
    } else {
        dot(r, X(cpos[C_BACK].x), Y(cpos[C_BACK].y), 7 * s, dark, LIT(C_BACK));
        dot(r, X(cpos[C_START].x), Y(cpos[C_START].y), 7 * s, dark, LIT(C_START));
    }
    #undef X
    #undef Y
    #undef LIT
}

static void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *m)
{
    pg_text(r, cx - (float)pg_text_width_px(m, scale) * 0.5f, y, scale, c, "%s", m);
}

/* ---------------------------------------------------------------- chooser */
static void menu_update(void)
{
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN) continue;
        const char *out = NULL;
        if (t[i].y > 90 && t[i].y < 430) out = t[i].x < 320 ? "ps5" : t[i].x < 640 ? "xbox" : "custom";
        else if (t[i].y >= 450 && fabsf(t[i].x - 480) < 130) out = "";
        if (out) { printf("%s\n", out); fflush(stdout); pg_quit(); return; }
    }
}

static void menu_render(SDL_Renderer *r)
{
    PG_Color w = pg_rgb(235, 240, 255);
    SDL_SetRenderDrawColor(r, 18, 22, 48, 255);
    SDL_RenderClear(r);
    text_c(r, 480, 28, 4, w, "WHICH CONTROLLER?");
    static const char *name[3] = { "PS5", "XBOX", "OTHER" }, *sub[3] = { "PAIR BY BLUETOOTH", "PAIR BY BLUETOOTH", "TEACH THE BUTTONS" };
    for (int k = 0; k < 3; k++) {
        float cx = 160.0f + 320.0f * (float)k;
        pg_rect(r, cx, 260, 296, 330, 0, pg_rgb(34, 42, 86));
        pad_art(r, cx, 230, 0.78f, k, 0);
        text_c(r, cx, 340, 4, w, name[k]);
        text_c(r, cx, 384, 2, pg_rgb(150, 160, 200), sub[k]);
    }
    pg_rect(r, 480, 490, 240, 54, 0, pg_rgb(120, 70, 70));
    text_c(r, 480, 480, 3, w, "BACK");
}

const PG_Game padmenu_game = { "menu-pads", "Controllers", NULL, menu_update, menu_render, NULL };

/* ----------------------------------------------------------------- teach */
static const char *ask[C_COUNT] = {
    "PRESS THE BOTTOM BUTTON (A / CROSS)", "PRESS THE RIGHT BUTTON (B / CIRCLE)", "PRESS THE LEFT BUTTON (X / SQUARE)", "PRESS THE TOP BUTTON (Y / TRIANGLE)",
    "PRESS THE LEFT SHOULDER BUTTON", "PRESS THE RIGHT SHOULDER BUTTON", "PULL THE LEFT TRIGGER", "PULL THE RIGHT TRIGGER",
    "PRESS BACK / SELECT / SHARE", "PRESS START / OPTIONS", "PRESS UP ON THE D-PAD", "PRESS DOWN ON THE D-PAD", "PRESS LEFT ON THE D-PAD", "PRESS RIGHT ON THE D-PAD",
    "PUSH THE LEFT STICK TO THE RIGHT", "PUSH THE LEFT STICK DOWN",
};
static const char *sdl_name[C_COUNT] = { "a", "b", "x", "y", "leftshoulder", "rightshoulder", "lefttrigger", "righttrigger", "back", "start",
                                         "dpup", "dpdown", "dpleft", "dpright", "leftx", "lefty" };
static SDL_Joystick *joy;
static int step, quiet, done_t;
static char bind[C_COUNT][16];
static Sint16 rest[32];
static bool saved;

static void rest_capture(void)
{
    int na = joy ? SDL_JoystickNumAxes(joy) : 0;
    for (int a = 0; a < na && a < 32; a++) rest[a] = SDL_JoystickGetAxis(joy, a);
}

static bool nothing_held(void)
{
    if (!joy) return true;
    for (int b = 0; b < SDL_JoystickNumButtons(joy); b++) if (SDL_JoystickGetButton(joy, b)) return false;
    for (int h = 0; h < SDL_JoystickNumHats(joy); h++) if (SDL_JoystickGetHat(joy, h) != SDL_HAT_CENTERED) return false;
    for (int a = 0; a < SDL_JoystickNumAxes(joy) && a < 32; a++) if (abs((int)SDL_JoystickGetAxis(joy, a) - (int)rest[a]) > 9000) return false;
    return true;
}

static void save_mapping(void)
{
    const char *path = getenv("PG_PADMAP_FILE");
    if (!path || !joy) return;
    char guid[64];
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joy), guid, sizeof guid);
    FILE *f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "%s,Custom controller,", guid);
    for (int c = 0; c < C_COUNT; c++) if (bind[c][0]) fprintf(f, "%s:%s,", sdl_name[c], bind[c]);
    fprintf(f, "platform:Linux,\n");
    saved = fclose(f) == 0;
}

static int map_init(SDL_Renderer *r) { (void)r; step = 0; quiet = 0; done_t = 0; saved = false; memset(bind, 0, sizeof bind); return 0; }

static void map_update(void)
{
    const PG_Touch *t = pg_touches();
    if (done_t > 0) { if (--done_t == 0) pg_quit(); return; }
    if (!joy) {
        if (SDL_NumJoysticks() > 0) { joy = SDL_JoystickOpen(0); rest_capture(); }
    } else if (!SDL_JoystickGetAttached(joy)) { SDL_JoystickClose(joy); joy = NULL; }
    bool skip = false;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN) continue;
        if (t[i].y > 460 && t[i].x > 660) { pg_quit(); return; }                 /* CANCEL */
        if (t[i].y > 460 && t[i].x < 300) skip = true;                           /* SKIP THIS ONE */
    }
    if (!joy || step >= C_COUNT) return;
    if (nothing_held()) quiet++; else if (quiet < 12) quiet = 0;
    char got[16] = "";
    if (quiet >= 12) {                                                           /* only listen once everything was released */
        for (int b = 0; b < SDL_JoystickNumButtons(joy) && !got[0]; b++) if (SDL_JoystickGetButton(joy, b)) snprintf(got, sizeof got, "b%d", b);
        for (int h = 0; h < SDL_JoystickNumHats(joy) && !got[0]; h++) { int v = SDL_JoystickGetHat(joy, h); if (v == 1 || v == 2 || v == 4 || v == 8) snprintf(got, sizeof got, "h%d.%d", h, v); }
        for (int a = 0; a < SDL_JoystickNumAxes(joy) && a < 32 && !got[0]; a++) {
            int d = (int)SDL_JoystickGetAxis(joy, a) - (int)rest[a];
            if (abs(d) > 20000) snprintf(got, sizeof got, (step >= C_LSX && d < 0) ? "a%d~" : "a%d", a);     /* '~' = inverted stick axis */
        }
    }
    if (got[0] || skip) {
        if (got[0]) { snprintf(bind[step], sizeof bind[step], "%s", got); pg_sfx_tap(0.5f); }
        step++; quiet = 0;
        if (step >= C_COUNT) { save_mapping(); done_t = 200; }
    }
}

static void map_render(SDL_Renderer *r)
{
    PG_Color w = pg_rgb(235, 240, 255), dim = pg_rgb(150, 160, 200);
    SDL_SetRenderDrawColor(r, 18, 22, 48, 255);
    SDL_RenderClear(r);
    if (done_t > 0) {
        text_c(r, 480, 230, 4, w, saved ? "SAVED" : "COULD NOT SAVE");
        text_c(r, 480, 280, 2, dim, saved ? "THE CONTROLLER WORKS IN EVERY GAME FROM NOW ON" : "CHECK THE LOG");
        return;
    }
    text_c(r, 480, 22, 3, w, "TEACH THE CONTROLLER");
    if (!joy) {
        text_c(r, 480, 80, 2, pg_rgb(255, 200, 120), "PLUG IN OR CONNECT A CONTROLLER");
        pad_art(r, 480, 280, 1.25f, ART_BLANK, 0);
    } else {
        char buf[64];
        const char *nm = SDL_JoystickName(joy);
        snprintf(buf, sizeof buf, "%.40s", nm ? nm : "CONTROLLER");
        for (char *q = buf; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
        text_c(r, 480, 56, 2, dim, buf);
        text_c(r, 480, 92, 3, pg_rgb(255, 225, 90), ask[step < C_COUNT ? step : C_COUNT - 1]);
        pad_art(r, 480, 290, 1.25f, ART_BLANK, step < C_COUNT ? 1u << step : 0);
        snprintf(buf, sizeof buf, "%d OF %d", (step < C_COUNT ? step : C_COUNT - 1) + 1, C_COUNT);
        text_c(r, 480, 440, 2, dim, buf);
    }
    pg_rect(r, 150, 498, 270, 54, 0, pg_rgb(70, 80, 120)); text_c(r, 150, 488, 3, w, "SKIP THIS ONE");
    pg_rect(r, 810, 498, 270, 54, 0, pg_rgb(120, 70, 70)); text_c(r, 810, 488, 3, w, "CANCEL");
}

static void map_shutdown(void) { if (joy) SDL_JoystickClose(joy); joy = NULL; }

const PG_Game padmap_game = { "menu-padmap", "Teach controller", map_init, map_update, map_render, map_shutdown };

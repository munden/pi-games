/* wifi.c - the grown-up's Wi-Fi screen of the menu: pick a network from a list, type the password on an on-screen
 * keyboard. This program never touches the network itself: it prints the chosen network name on the first line of
 * stdout and the password on the second, then exits; tools/pg does the connecting. Other results on line 1:
 * "@rescan" (look for networks again) or nothing (skip).
 * Controller: d-pad / left stick moves the focus frame, A presses it; on the keyboard X deletes, Y is shift, Start joins,
 * B goes back.
 * Input: $PG_WIFI_LIST = file with one network name per line; $PG_WIFI_MSG = optional message (e.g. "COULD NOT CONNECT"). */
#include "pg.h"
#include "nav.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_NET 7
#define MAX_PW  63
#define KW 92.0f
#define KH 62.0f
#define KX0 20.0f
#define KY0 170.0f

static char nets[MAX_NET][64];
static int n_nets, chosen = -1, page, flash_key = -1, flash_t;
static char pw[MAX_PW + 1];
static const char *msg;
static bool done;
static int foc_list, foc_key;             /* controller focus: list (networks, LOOK AGAIN, SKIP); key 0..39, 40..45 bottom row */
static const float bot_x[6] = { 80, 230, 420, 610, 760, 895 }, bot_w[6] = { 140, 140, 220, 140, 140, 110 };
static const char *pages[3][4] = {
    { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-" },
    { "1234567890", "QWERTYUIOP", "ASDFGHJKL\"", "ZXCVBNM<>_" },
    { "!@#$%^&*()", "-_=+[]{};:", "'\",.<>/?\\|", "~`        " },
};

static void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *m)
{
    pg_text(r, cx - (float)pg_text_width_px(m, scale) * 0.5f, y, scale, c, "%s", m);
}

static void box(SDL_Renderer *r, float cx, float cy, float w, float h, PG_Color c, const char *label, int scale)
{
    pg_rect(r, cx, cy, w, h, 0, c);
    text_c(r, cx, cy - 3.5f * (float)scale, scale, pg_rgb(255, 255, 255), label);
}

static bool hit(const PG_Touch *t, float cx, float cy, float w, float h) { return fabsf(t->x - cx) < w * 0.5f && fabsf(t->y - cy) < h * 0.5f; }

static void finish(const char *line1, const char *line2)
{
    if (done) return;
    done = true;
    printf("%s\n%s\n", line1, line2);
    fflush(stdout);
    pg_quit();
}

static int init(SDL_Renderer *r)
{
    (void)r;
    msg = getenv("PG_WIFI_MSG");
    const char *path = getenv("PG_WIFI_LIST");
    FILE *f = path ? fopen(path, "r") : NULL;
    if (f) {
        char line[128];
        while (n_nets < MAX_NET && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0]) snprintf(nets[n_nets++], sizeof nets[0], "%.63s", line);
        }
        fclose(f);
    }
    return 0;
}

static void pick_net(int k) { chosen = k; pw[0] = 0; page = 0; foc_key = 15; pg_sfx_tap(0.5f); }

/* a key: 0..39 the letters, 40 shift, 41 symbols, 42 space, 43 delete, 44 back, 45 join */
static void key(int id)
{
    size_t len = strlen(pw);
    if (id < 40) {
        char ch = pages[page][id / 10][id % 10];
        if (ch == ' ') return;
        if (len < MAX_PW) { pw[len] = ch; pw[len + 1] = 0; }
        flash_key = id; flash_t = 8;
    }
    else if (id == 40) page = page == 1 ? 0 : 1;
    else if (id == 41) page = page == 2 ? 0 : 2;
    else if (id == 42) { if (len < MAX_PW) { pw[len] = ' '; pw[len + 1] = 0; } }
    else if (id == 43) { if (len > 0) pw[len - 1] = 0; }
    else if (id == 44) chosen = -1;
    else finish(nets[chosen], pw);
}

static void pad_update(void)
{
    int dx, dy;
    uint32_t pr;
    float xs[46], ys[46];
    if (!nav_read(&dx, &dy, &pr)) return;
    bool go = (pr & PG_PAD_A) != 0;
    if (chosen < 0) {                                                  /* network list */
        for (int k = 0; k < n_nets; k++) { xs[k] = 480; ys[k] = 110.0f + 54.0f * (float)k; }
        xs[n_nets] = 300; ys[n_nets] = 505; xs[n_nets + 1] = 660; ys[n_nets + 1] = 505;
        foc_list = nav_move(xs, ys, n_nets + 2, foc_list, dx, dy);
        if (pr & PG_PAD_B) finish("", "");
        else if (go || (pr & PG_PAD_START)) {
            if (foc_list < n_nets) pick_net(foc_list);
            else if (foc_list == n_nets) finish("@rescan", "");
            else finish("", "");
        }
        return;
    }
    int n = 0, id[46], cur = 0;                                        /* keyboard: blank keys are not targets */
    for (int k = 0; k < 46; k++) {
        if (k < 40 && pages[page][k / 10][k % 10] == ' ') continue;
        xs[n] = k < 40 ? KX0 + KW * ((float)(k % 10) + 0.5f) : bot_x[k - 40];
        ys[n] = k < 40 ? KY0 + KH * ((float)(k / 10) + 0.5f) : KY0 + KH * 4.5f + 8;
        if (k == foc_key) cur = n;
        id[n++] = k;
    }
    foc_key = id[nav_move(xs, ys, n, cur, dx, dy)];
    if (pr & PG_PAD_B) key(44);
    else if (pr & PG_PAD_START) key(45);
    else if (pr & PG_PAD_X) key(43);
    else if (pr & PG_PAD_Y) key(40);
    else if (go) key(foc_key);
}

static void update(void)
{
    if (flash_t > 0) flash_t--;
    int before = chosen;
    pad_update();
    if (done || chosen != before) return;
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN) continue;
        if (chosen < 0) {                                              /* network list */
            for (int k = 0; k < n_nets; k++)
                if (hit(&t[i], 480, 110.0f + 54.0f * (float)k, 700, 48)) { pick_net(k); return; }
            if (hit(&t[i], 300, 505, 240, 54)) { finish("@rescan", ""); return; }
            if (hit(&t[i], 660, 505, 240, 54)) { finish("", ""); return; }
            continue;
        }
        size_t len = strlen(pw);                                        /* keyboard */
        for (int row = 0; row < 4; row++)
            for (int col = 0; col < 10; col++) {
                char ch = pages[page][row][col];
                if (ch == ' ') continue;
                if (hit(&t[i], KX0 + KW * ((float)col + 0.5f), KY0 + KH * ((float)row + 0.5f), KW, KH)) {
                    if (len < MAX_PW) { pw[len] = ch; pw[len + 1] = 0; }
                    flash_key = row * 10 + col; flash_t = 8;
                    return;
                }
            }
        float by = KY0 + KH * 4.5f + 8;
        if (hit(&t[i], 80, by, 140, KH))       page = page == 1 ? 0 : 1;                       /* SHIFT */
        else if (hit(&t[i], 230, by, 140, KH)) page = page == 2 ? 0 : 2;                       /* #+= */
        else if (hit(&t[i], 420, by, 220, KH)) { if (len < MAX_PW) { pw[len] = ' '; pw[len + 1] = 0; } }
        else if (hit(&t[i], 610, by, 140, KH)) { if (len > 0) pw[len - 1] = 0; }               /* delete */
        else if (hit(&t[i], 760, by, 140, KH)) { chosen = -1; }                                /* back */
        else if (hit(&t[i], 895, by, 110, KH)) { finish(nets[chosen], pw); }                   /* connect */
        return;
    }
}

static void render(SDL_Renderer *r)
{
    PG_Color w = pg_rgb(255, 255, 255), dim = pg_rgb(150, 160, 200);
    SDL_SetRenderDrawColor(r, 18, 22, 48, 255);
    SDL_RenderClear(r);
    if (chosen < 0) {
        text_c(r, 480, 28, 4, w, "WI-FI");
        text_c(r, 480, 64, 2, msg && *msg ? pg_rgb(255, 170, 120) : dim, msg && *msg ? msg : (n_nets ? "CHOOSE YOUR NETWORK" : "NO NETWORKS FOUND"));
        for (int k = 0; k < n_nets; k++) box(r, 480, 110.0f + 54.0f * (float)k, 700, 48, pg_rgb(50, 70, 150), nets[k], 3);
        box(r, 300, 505, 240, 54, pg_rgb(40, 130, 110), "LOOK AGAIN", 3);
        box(r, 660, 505, 240, 54, pg_rgb(120, 70, 70), "SKIP", 3);
        if (nav_active()) {
            if (foc_list < n_nets) nav_frame(r, 480, 110.0f + 54.0f * (float)foc_list, 706, 54);
            else nav_frame(r, foc_list == n_nets ? 300.0f : 660.0f, 505, 246, 60);
        }
        return;
    }
    text_c(r, 480, 16, 3, w, nets[chosen]);
    text_c(r, 480, 48, 2, dim, "TYPE THE PASSWORD, THEN PRESS JOIN");
    pg_rect(r, 480, 112, 900, 56, 0, pg_rgb(240, 240, 250));
    {
        size_t len = strlen(pw);
        int scale = len > 36 ? 2 : len > 24 ? 3 : 4;
        char shown[MAX_PW + 2];
        snprintf(shown, sizeof shown, "%s%s", pw, (pg_ticks() / 30) % 2 ? "_" : " ");
        pg_text(r, 44, 112 - 3.5f * (float)scale, scale, pg_rgb(20, 24, 60), "%s", shown);
    }
    for (int row = 0; row < 4; row++)
        for (int col = 0; col < 10; col++) {
            char ch = pages[page][row][col];
            if (ch == ' ') continue;
            char s[2] = { ch, 0 };
            bool lit = flash_t > 0 && flash_key == row * 10 + col;
            box(r, KX0 + KW * ((float)col + 0.5f), KY0 + KH * ((float)row + 0.5f), KW - 6, KH - 6, lit ? pg_rgb(120, 150, 255) : pg_rgb(50, 70, 150), s, 4);
        }
    float by = KY0 + KH * 4.5f + 8;
    box(r, 80, by, 134, KH - 6, page == 1 ? pg_rgb(120, 150, 255) : pg_rgb(70, 80, 120), "ABC", 3);
    box(r, 230, by, 134, KH - 6, page == 2 ? pg_rgb(120, 150, 255) : pg_rgb(70, 80, 120), "#+=", 3);
    box(r, 420, by, 214, KH - 6, pg_rgb(70, 80, 120), "SPACE", 3);
    box(r, 610, by, 134, KH - 6, pg_rgb(120, 70, 70), "DEL", 3);
    box(r, 760, by, 134, KH - 6, pg_rgb(70, 80, 120), "BACK", 3);
    box(r, 895, by, 104, KH - 6, pg_rgb(40, 170, 90), "JOIN", 3);
    if (nav_active()) {
        if (foc_key < 40) nav_frame(r, KX0 + KW * ((float)(foc_key % 10) + 0.5f), KY0 + KH * ((float)(foc_key / 10) + 0.5f), KW, KH);
        else nav_frame(r, bot_x[foc_key - 40], by, bot_w[foc_key - 40], KH);
    }
}

const PG_Game wifi_game = { "menu-wifi", "Wi-Fi", init, update, render, NULL };

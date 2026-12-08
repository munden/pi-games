/* choose.c - a picker the launcher shows before a game that has a setting to choose (PG_MENU_MODE=choose).
 * Up to 8 big tiles, an optional on/off switch and BACK. Touch a tile, or use a controller: d-pad or stick moves the
 * highlight, A picks, X flips the switch, B goes back.
 *   $PG_MENU_TITLE    headline
 *   $PG_MENU_CHOICES  "value|LABEL|SMALL LINE;value|LABEL|SMALL LINE;..."
 *   $PG_MENU_CURRENT  the value that is in use now (starts highlighted)
 *   $PG_MENU_SWITCH   optional "LABEL WHEN OFF|LABEL WHEN ON", $PG_MENU_SWITCH_ON=1 when it is on now
 * Prints "value" (or "value<TAB>0|1" with a switch) on stdout; prints nothing when BACK was chosen. */
#include "menu.h"

#define MAX_CH 8
typedef struct { char value[32], label[24], sub[32]; } Choice;
static Choice ch[MAX_CH];
static int n_ch, sel, repeat_t;
static bool has_sw, sw_on;
static char sw_off_l[28], sw_on_l[28], title[48];

static void upper(char *s) { for (; *s; s++) if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32); }

static void tile_rect(int k, float *cx, float *cy, float *w, float *h)
{
    int cols = n_ch <= 3 ? n_ch : n_ch <= 6 ? 3 : 4, rows = (n_ch + cols - 1) / cols;
    *w = cols == 4 ? 216.0f : 280.0f; *h = rows == 1 ? 220.0f : 150.0f;
    float gx = *w + 16.0f, gy = *h + 16.0f;
    *cx = 480.0f + ((float)(k % cols) - (float)(cols - 1) * 0.5f) * gx;
    *cy = 258.0f + ((float)(k / cols) - (float)(rows - 1) * 0.5f) * gy;
}

static int init(SDL_Renderer *r)
{
    (void)r;
    const char *t = getenv("PG_MENU_TITLE"), *c = getenv("PG_MENU_CHOICES"), *cur = getenv("PG_MENU_CURRENT"), *sw = getenv("PG_MENU_SWITCH"), *so = getenv("PG_MENU_SWITCH_ON");
    snprintf(title, sizeof title, "%s", t ? t : "CHOOSE"); upper(title);
    while (c && *c && n_ch < MAX_CH) {
        const char *end = strchr(c, ';');
        size_t len = end ? (size_t)(end - c) : strlen(c);
        char item[96];
        if (len > 0 && len < sizeof item) {
            memcpy(item, c, len); item[len] = 0;
            Choice *o = &ch[n_ch];
            char *p1 = strchr(item, '|'), *p2 = p1 ? strchr(p1 + 1, '|') : NULL;
            if (p1) *p1 = 0;
            if (p2) *p2 = 0;
            snprintf(o->value, sizeof o->value, "%.31s", item);
            snprintf(o->label, sizeof o->label, "%.23s", p1 ? p1 + 1 : item); upper(o->label);
            snprintf(o->sub, sizeof o->sub, "%.31s", p2 ? p2 + 1 : ""); upper(o->sub);
            if (cur && !strcmp(cur, o->value)) sel = n_ch;
            n_ch++;
        }
        c = end ? end + 1 : NULL;
    }
    if (sw && *sw) {
        const char *bar = strchr(sw, '|');
        snprintf(sw_off_l, sizeof sw_off_l, "%.*s", bar ? (int)(bar - sw) : (int)strlen(sw), sw); upper(sw_off_l);
        snprintf(sw_on_l, sizeof sw_on_l, "%s", bar ? bar + 1 : sw); upper(sw_on_l);
        has_sw = true; sw_on = so && so[0] == '1';
    }
    return n_ch > 0 ? 0 : -1;
}

static void finish(int k)
{
    if (k >= 0) { if (has_sw) printf("%s\t%d\n", ch[k].value, sw_on ? 1 : 0); else printf("%s\n", ch[k].value); }
    fflush(stdout);
    pg_quit();
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN) continue;
        if (t[i].y > 430) {
            if (fabsf(t[i].x - (has_sw ? 300.0f : 480.0f)) < 150) { finish(-1); return; }
            if (has_sw && fabsf(t[i].x - 660.0f) < 170) sw_on = !sw_on;
            continue;
        }
        for (int k = 0; k < n_ch; k++) {
            float cx, cy, w, h;
            tile_rect(k, &cx, &cy, &w, &h);
            if (fabsf(t[i].x - cx) < w * 0.5f + 6 && fabsf(t[i].y - cy) < h * 0.5f + 6) { sel = k; finish(k); return; }
        }
    }
    int cols = n_ch <= 3 ? n_ch : n_ch <= 6 ? 3 : 4, dx = 0, dy = 0;
    uint32_t pressed = 0;
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_Pad *p = pg_pad(i);
        if (!p->connected) continue;
        pressed |= p->pressed;
        if ((p->held & PG_PAD_LEFT) || p->lx < -0.6f) dx = -1;
        if ((p->held & PG_PAD_RIGHT) || p->lx > 0.6f) dx = 1;
        if ((p->held & PG_PAD_UP) || p->ly < -0.6f) dy = -1;
        if ((p->held & PG_PAD_DOWN) || p->ly > 0.6f) dy = 1;
    }
    if (!dx && !dy) repeat_t = 0;
    else if (repeat_t-- <= 0) {
        repeat_t = 16;
        int n = sel + dx + dy * cols;
        if (n >= 0 && n < n_ch && !(dx && n / cols != sel / cols)) sel = n;
    }
    if (pressed & PG_PAD_X) sw_on = !sw_on;
    if (pressed & PG_PAD_B) { finish(-1); return; }
    if (pressed & (PG_PAD_A | PG_PAD_START)) finish(sel);
}

static void render(SDL_Renderer *r)
{
    PG_Color w = pg_rgb(235, 240, 255);
    backdrop(r, pg_time(), pg_rgb(40, 60, 140), 0.5f);
    text_c(r, 480, 30, 4, w, title);
    for (int k = 0; k < n_ch; k++) {
        float cx, cy, tw, th;
        tile_rect(k, &cx, &cy, &tw, &th);
        bool on = k == sel;
        if (on) panel(r, cx, cy, tw + 12, th + 12, 22, pg_rgb(255, 214, 80));
        panel(r, cx, cy, tw, th, 18, on ? pg_rgb(58, 84, 170) : pg_rgb(34, 42, 86));
        int sc = pg_text_width_px(ch[k].label, 4) < (int)tw - 16 ? 4 : 3;
        text_c(r, cx, cy - 26, sc, w, ch[k].label);
        text_c(r, cx, cy + 22, 2, pg_rgb(160, 176, 220), ch[k].sub);
    }
    float bx = has_sw ? 300.0f : 480.0f;
    panel(r, bx, 482, 260, 76, 18, pg_rgb(120, 70, 70));
    text_c(r, bx, 472, 3, w, "BACK");
    if (has_sw) {
        panel(r, 660, 482, 320, 76, 18, sw_on ? pg_rgb(60, 130, 90) : pg_rgb(60, 70, 120));
        text_c(r, 660, 472, 3, w, sw_on ? sw_on_l : sw_off_l);
    }
}

const PG_Game choose_game = { "menu-choose", "Choose", init, update, render, NULL };

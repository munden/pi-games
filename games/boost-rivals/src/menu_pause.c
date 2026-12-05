/* menu_pause.c - T7: the pause menu over the race.  Resume, Restart, Music on/off, Rumble on/off, Controller (details page), Quit to map.  Game time is fully stopped
 * by the flow (mode PAUSED) while it is up.  Settings are saved the moment they change. */
#include "flow.h"

#include <stdio.h>

enum { PI_RESUME, PI_RESTART, PI_MUSIC, PI_RUMBLE, PI_CONTROLLER, PI_QUIT, PI_COUNT };
static int page;                    /* 0 the rows, 1 the controller details */

void menu_pause_update(const BR_Nav *n)
{
    BR_Flow *f = br_flow_rw();
    BR_SaveData *s = br_sd();
    if (page == 1) {                                   /* controller details: B, A or START go back to the rows */
        if (n->b || n->a || n->start) page = 0;
        return;
    }
    if (n->up) f->pause_sel = (f->pause_sel + PI_COUNT - 1) % PI_COUNT;
    if (n->down) f->pause_sel = (f->pause_sel + 1) % PI_COUNT;
    if (n->start || n->b) { pg_log("FLOW pause menu: resume (start/b)"); page = 0; flow_pause_resume(); return; }
    int sel = f->pause_sel;
    if (n->a) pg_log("FLOW pause menu: %s", sel == PI_RESUME ? "resume" : sel == PI_RESTART ? "restart" : sel == PI_MUSIC ? "music toggle" : sel == PI_RUMBLE ? "rumble toggle" : sel == PI_CONTROLLER ? "controller details" : "quit to map");
    int toggle = n->a || n->left || n->right;
    if (sel == PI_MUSIC && toggle) { s->music = !s->music; br_music_set_enabled(s->music); br_save_commit("music setting"); }
    else if (sel == PI_RUMBLE && toggle) {
        s->rumble = !s->rumble;
        if (!s->rumble && br_nav_pad() >= 0) pg_pad_rumble(br_nav_pad(), 0, 0, 1);
        br_save_commit("rumble setting");
    }
    else if (n->a) {
        if (sel == PI_RESUME) { page = 0; flow_pause_resume(); }
        else if (sel == PI_RESTART) { page = 0; flow_pause_restart(); }
        else if (sel == PI_CONTROLLER) page = 1;
        else if (sel == PI_QUIT) { page = 0; f->paused = 0; flow_quit_to_map(); }
    }
}

static void row(SDL_Renderer *r, float x, float y, float w, const char *label, int sel, int toggle, int on)
{
    float h = 44;
    if (sel) {
        gx_glow(r, x + w * 0.5f, y + h * 0.5f, w * 0.55f, GXA(255, 140, 50, 40));
        gx_slab(r, x - 6, y - 3, w + 12, h + 6, 14.0f, GX_GOLD, GX_ORANGE);
        gx_slab(r, x, y, w, h, 14.0f, GXC(40, 52, 130), GXC(14, 18, 60));
    } else {
        gx_slab(r, x, y, w, h, 14.0f, GXA(24, 30, 80, 220), GXA(8, 10, 34, 220));
    }
    gx_text(r, x + 34, y + 9, 28, sel ? GX_WHITE : GXC(200, 214, 250), sel ? GXC(255, 220, 140) : GXC(130, 160, 230), GXT_LEFT, label);
    if (toggle) {
        float px = x + w - 100;
        gx_slab(r, px, y + 9, 76, 28, 10.0f, on ? GXC(70, 214, 110) : GXC(70, 76, 110), on ? GXC(30, 140, 70) : GXC(36, 40, 70));
        gx_text(r, px + 38, y + 14, 18, GX_WHITE, GX_WHITE, GXT_CENTER | GXT_NOSHADOW, on ? "ON" : "OFF");
    }
}

void menu_pause_render(SDL_Renderer *r)
{
    const BR_Flow *f = br_flowp();
    BR_SaveData *s = br_sd();
    gx_dim(r, 0.62f);
    float w = 420, x = PG_W * 0.5f - w * 0.5f, y0 = 134;
    gx_rect_grad(r, 0, 70, PG_W, 6, GXA(70, 214, 255, 0), GXA(70, 214, 255, 0));
    gx_text(r, PG_W * 0.5f, 78, 46, GX_WHITE, GXC(150, 200, 255), GXT_CENTER, page == 1 ? "CONTROLLER" : "PAUSED");
    if (page == 1) {
        br_pad_page_render(r, 134);
        float cy = 462, px = 380;
        gx_prompt(r, px, cy, GXB_B, "BACK");
        return;
    }
    static const char *names[PI_COUNT] = { "RESUME", "RESTART", "MUSIC", "RUMBLE", "CONTROLLER", "QUIT TO MAP" };
    for (int i = 0; i < PI_COUNT; i++) {
        row(r, x, y0 + (float)i * 52, w, names[i], f->pause_sel == i, i == PI_MUSIC || i == PI_RUMBLE, i == PI_MUSIC ? s->music : s->rumble);
        if (i == PI_CONTROLLER) {                      /* a small arrow: this row opens a page */
            float ax = x + w - 40, ay = y0 + (float)i * 52 + 22;
            gx_line(r, ax - 7, ay - 9, ax + 5, ay, 4, f->pause_sel == i ? GX_GOLD : GXC(150, 170, 230));
            gx_line(r, ax + 5, ay, ax - 7, ay + 9, 4, f->pause_sel == i ? GX_GOLD : GXC(150, 170, 230));
        }
    }
    float cy = 462, px = 300;
    px = gx_prompt(r, px, cy, GXB_STICK, "CHOOSE") + 24;
    px = gx_prompt(r, px, cy, GXB_A, "SELECT") + 24;
    gx_prompt(r, px, cy, GXB_START, "RESUME");
    br_pad_chip(r, 560, 490, 300, 1);                  /* which pad is in use, how it is connected, how full it is (x 410..710: clear of the boost bar and the speed) */
}

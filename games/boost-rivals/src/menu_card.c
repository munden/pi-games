/* menu_card.c - T7: the pre-race card: event, place, goal, medal targets and one mechanic tip, over the frozen grid (or a loading bar while
 * the track is built).  A starts the rolling start; it also starts by itself after a few seconds. */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const char *GENERAL[] = {
    "TAP BRAKE IN A BEND TO DRIFT. DRIFTING FILLS THE BOOST BAR",
    "HOLD A TO BURN BOOST. EACH WRECK YOU CAUSE FILLS THE BAR AND MAKES IT LONGER",
    "THE ONCOMING LANE PAYS BIG BOOST. BUT TRAFFIC FIGHTS BACK",
    "NEAR MISSES, AIR TIME AND SLIPSTREAMS ALL FEED THE BOOST BAR",
    "SHOVE RIVALS INTO WALLS AND TRAFFIC TO WRECK THEM",
    "X LOOKS BACK. B OR RB IS THE HANDBRAKE",
};
const char *menu_tip(int i) { return GENERAL[((i % 6) + 6) % 6]; }
int menu_tip_count(void) { return 6; }

static const char *mode_goal(int mode)
{
    switch (mode) {
    case EM_RACE:    return "FINISH IN THE TOP THREE";
    case EM_RAMPAGE: return "WRECK AS MANY RIVALS AS YOU CAN IN 3 MINUTES";
    case EM_DUEL:    return "BEAT YOUR RIVAL TO THE LINE";
    case EM_HOTLAP:  return "SET A FAST LAP IN THE LOANED CAR";
    case EM_ELIM:    return "THE LAST CAR IS OUT AT EACH LAP LINE";
    case EM_SERIES:  return "THREE RACES. POINTS 6 4 3 2 1 0";
    }
    return "";
}

static PG_Color mode_color(int mode)
{
    switch (mode) {
    case EM_RAMPAGE: return GX_ORANGE;
    case EM_DUEL: return GX_RED;
    case EM_HOTLAP: return GX_GOLD;
    case EM_ELIM: return GXC(190, 90, 255);
    case EM_SERIES: return GX_GREEN;
    default: return GX_CYAN;
    }
}

static void spinner(SDL_Renderer *r, float cx, float cy, float t)
{
    for (int i = 0; i < 8; i++) {
        float a = t * 4.0f + (float)i * 0.785398f;
        float k = (float)i / 8.0f;
        gx_diamond(r, cx + cosf(a) * 26.0f, cy + sinf(a) * 26.0f, 5.0f + 4.0f * k, GXA(255, 200, 70, (uint8_t)(60 + 195 * k)), GXA(255, 120, 36, (uint8_t)(60 + 195 * k)));
    }
}

void menu_card_render(SDL_Renderer *r, float t, int loaded)
{
    const BR_Flow *f = br_flowp();
    const BR_EventDef *e = br_ev(f->ev);
    int track = e->mode == EM_SERIES ? e->leg_track[f->leg] : e->track;
    int laps = e->mode == EM_SERIES ? e->leg_laps[f->leg] : e->laps;
    PG_Color mc = mode_color(e->mode);
    char b[96];
    if (!loaded) {
        gx_rect_grad(r, 0, 0, PG_W, PG_H, GXC(14, 20, 60), GXC(3, 4, 16));
        gx_grid(r, 0.12f);
    } else {
        gx_rect_grad(r, 0, 0, PG_W, 130, GXA(2, 4, 20, 215), GXA(2, 4, 20, 0));
        gx_rect_grad(r, 0, 300, PG_W, 240, GXA(2, 4, 20, 0), GXA(2, 4, 20, 225));
    }
    float in = gx_ease_out(fminf(t / 0.5f, 1.0f)); if (!loaded) in = gx_ease_out(fminf(f->t / 0.5f, 1.0f));
    float ox = (1.0f - in) * -300.0f;
    /* the title band */
    gx_slab(r, 96 + ox, 26, 590, 84, 22.0f, GXA(mc.r, mc.g, mc.b, 255), GXA(mc.r / 2, mc.g / 2, mc.b / 2, 255));
    gx_slab(r, 104 + ox, 32, 574, 72, 22.0f, GXC(22, 28, 80), GXC(8, 10, 34));
    snprintf(b, sizeof b, "%s", br_mode_name(e->mode));
    gx_text(r, 140 + ox, 38, 16, mc, mc, GXT_LEFT | GXT_NOSHADOW, b);
    snprintf(b, sizeof b, "EVENT %d", f->ev + 1);
    gx_text(r, 650 + ox, 40, 18, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, b);
    gx_text(r, 136 + ox, 66, 34, GX_WHITE, GXC(170, 205, 255), GXT_LEFT, e->name);
    if (!loaded) {
        spinner(r, PG_W * 0.5f, 300, f->t);
        gx_text(r, PG_W * 0.5f, 340, 20, GX_LAV, GX_LAV, GXT_CENTER | GXT_NOSHADOW, "GETTING READY");
        return;
    }
    /* place, laps, class, rivals */
    float y = 140;
    gx_slab(r, 96 + ox, y, 420, 150, 18.0f, GXA(18, 24, 70, 225), GXA(6, 8, 30, 225));
    gx_text(r, 134 + ox, y + 14, 16, GX_LAV, GX_LAV, GXT_NOSHADOW, "PLACE");
    gx_text(r, 134 + ox, y + 34, 30, GX_WHITE, GX_CYAN, GXT_LEFT, br_track_title(track));
    if (e->mode == EM_HOTLAP) snprintf(b, sizeof b, "1 LAP   LOANED CAR");
    else if (e->mode == EM_RAMPAGE) snprintf(b, sizeof b, "3:00   %d RIVALS", e->rivals);
    else if (e->mode == EM_DUEL) snprintf(b, sizeof b, "1 RIVAL   %d LAP%s", laps, laps == 1 ? "" : "S");
    else if (e->mode == EM_SERIES) snprintf(b, sizeof b, "RACE %d OF 3   %d LAPS", f->leg + 1, laps);
    else snprintf(b, sizeof b, "%d LAPS   %d RIVALS", laps, e->rivals);
    gx_text(r, 134 + ox, y + 78, 20, GXC(230, 238, 255), GXC(150, 180, 240), GXT_LEFT, b);
    int cls = e->mode == EM_HOTLAP ? 2 : e->cls;
    snprintf(b, sizeof b, "CLASS  %s", br_class_title(cls));
    gx_text(r, 134 + ox, y + 108, 18, GX_GOLD, GX_ORANGE, GXT_LEFT, b);
    /* the goal */
    gx_text(r, 96 + ox, 306, 18, GX_WHITE, GXC(200, 215, 255), GXT_LEFT, mode_goal(e->mode));
    /* medal targets */
    float mx = 96 + ox;
    for (int m = 3; m >= 1; m--) {
        const char *lab; char tb[24];
        switch (e->mode) {
        case EM_RAMPAGE: snprintf(tb, sizeof tb, "%d WRECKS", br_target_rampage(e->cls, m)); lab = tb; break;
        case EM_HOTLAP: { gx_fmt_time(tb, sizeof tb, br_target_hotlap(f->ev, m), 1); lab = tb; break; }
        case EM_DUEL: snprintf(tb, sizeof tb, "WIN"); lab = tb; break;
        default: lab = m == 3 ? "1ST" : m == 2 ? "2ND" : "3RD"; break;
        }
        if (e->mode == EM_DUEL && m < 3) continue;
        gx_slab(r, mx, 338, 150, 52, 12.0f, GXA(18, 24, 70, 230), GXA(6, 8, 30, 230));
        gx_medal(r, m, mx + 30, 364, 30, 0.0f);
        gx_text(r, mx + 56, 351, 18, GX_WHITE, GXC(210, 225, 255), GXT_LEFT | GXT_NOSHADOW, lab);
        mx += 160;
    }
    /* a tip */
    int tip = f->ev % 6;
    gx_slab(r, 96, 408, 768, 44, 14.0f, GXA(10, 14, 50, 230), GXA(4, 6, 24, 230));
    gx_star(r, 126, 430, 10.0f, GX_GOLD);
    gx_text(r, 150, 420, 16, GXC(240, 246, 255), GXC(190, 210, 255), GXT_LEFT | GXT_NOSHADOW, menu_tip(tip));
    /* start prompt */
    float br = 0.6f + 0.4f * sinf(gx_clock() * 3.2f);
    gx_prompt(r, 600, 492, GXB_A, "START");
    (void)br;
}

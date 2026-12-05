/* menu_map.c - the tour map, two levels.
 *   WORLD     three region panels (Sunward Coast, Iron Basin, Frost and Wild) of five location pins each: a landmark pictogram, the name, the
 *             medals earned, a lock if the place is not open yet, "SOON" if it is not built yet.  Stick: up / down within a region, left /
 *             right between regions (LB / RB too).  A opens the location.
 *   LOCATION  the road outline and the route list of the place (length, direction, best time), its event list, and the card of the selected
 *             event (mode, road, laps, rivals, class, medal targets, best, what gold leads to, or what is needed to open it).  Up / down
 *             picks an event, left / right (LB / RB) the neighbour location, A races it (garage first, a hot lap goes straight in), B goes
 *             back to the world, Y or X opens the garage on its own.
 * Locked events are listed too and say what opens them, so the whole tour is readable from the first minute.  Everything is read from the
 * event table and the save record: this file keeps only the cursor. */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { LV_WORLD, LV_LOC };
#define MAXEV 40
#define MAXRT 10
#define ROWS 8

static int lvl, sel_loc, sel_row, scroll;
static float lock_msg_t, pin_t, lvl_t;
static char lock_msg[112];
static int evs[MAXEV], nev;
static BR_RouteInfo rts[MAXRT];
static int nrt;

static int region_of(int loc) { return loc / BR_LOC_PER_REG; }

static void refresh(void)
{
    nev = br_tour_loc_events(sel_loc, evs, MAXEV);
    nrt = br_tour_loc_routes(sel_loc, rts, MAXRT);
    if (sel_row >= nev) sel_row = nev > 0 ? nev - 1 : 0;
    if (sel_row < 0) sel_row = 0;
    if (sel_row < scroll) scroll = sel_row;
    if (sel_row > scroll + ROWS - 1) scroll = sel_row - (ROWS - 1);
    if (nev <= ROWS) scroll = 0;
}

void menu_map_screen_level(int level) { lvl = level >= 1 ? LV_LOC : LV_WORLD; lvl_t = 0; refresh(); }
void menu_map_dev(int a, int b) { sel_loc = a < 0 ? 0 : a >= BR_NLOC ? BR_NLOC - 1 : a; sel_row = b < 0 ? 0 : b; scroll = 0; refresh(); }

void menu_map_select(int region, int loc, int ev)
{
    (void)region;
    sel_loc = loc < 0 ? 0 : loc >= BR_NLOC ? BR_NLOC - 1 : loc;
    refresh();
    sel_row = 0;
    for (int i = 0; i < nev; i++) if (evs[i] == ev) sel_row = i;
    scroll = 0;
    refresh();
}

void menu_map_enter(void)
{
    BR_SaveData *s = br_sd();
    int ev = s->last_event < br_ev_count() ? s->last_event : 0;
    int any = 0;
    for (int i = 0; i < BR_NEV; i++) if (s->medal[i]) any = 1;
    int loc = br_ev(ev)->loc;
    if (!br_tour_loc_built(loc)) { loc = 0; ev = -1; }
    menu_map_select(region_of(loc), loc, ev);
    lvl = any ? LV_LOC : LV_WORLD;
    lock_msg_t = 0; pin_t = 0; lvl_t = 0;
}

static void say(const char *s) { snprintf(lock_msg, sizeof lock_msg, "%s", s); lock_msg_t = 2.8f; }

/* an open event is chosen: a hot lap starts in its loaned car, every other mode goes through the garage */
static void go_event(int ev)
{
    BR_Flow *f = br_flow_rw();
    f->ev = ev;
    br_sd()->last_event = (uint8_t)ev;
    br_sd()->last_loc = (uint8_t)br_ev(ev)->loc;
    if (br_ev(ev)->mode == EM_HOTLAP) { flow_start_event(ev, br_sd()->sel_car, 0); return; }
    menu_car_enter_ex(1);
    flow_goto(SC_CAR);
}

/* the dev auto player (BR_AUTO): plays the open events in table order, each once per run, so a headless run walks the whole career */
static int auto_pick(void)
{
    static uint8_t tried[BR_NEV];
    for (int i = 0; i < br_ev_count() && i < BR_NEV; i++)
        if (!tried[i] && br_ev_available(i) && br_prog_event_open(i, NULL, 0)) { tried[i] = 1; return i; }
    return -1;
}

static int loc_is_new(int loc)
{
    return br_tour_loc_built(loc) && br_tour_loc_open(loc, NULL, 0) && !(br_sd()->locs_seen & (1u << loc)) && (br_sd()->locs_seen != 0 || br_sd()->regions_seen != 0);
}

void menu_map_update(const BR_Nav *n)
{
    BR_Flow *f = br_flow_rw();
    pin_t += PG_DT; lvl_t += PG_DT;
    if (lock_msg_t > 0) lock_msg_t -= PG_DT;
    if (n->y || n->x) { menu_car_enter_ex(0); flow_goto(SC_CAR); return; }
    if (br_dev_auto_env() && !getenv("BR_SCREEN") && f->t > 1.2f) {
        int ev = auto_pick();
        if (ev >= 0) { menu_map_select(region_of(br_ev(ev)->loc), br_ev(ev)->loc, ev); go_event(ev); return; }
    }

    if (lvl == LV_WORLD) {
        int reg = region_of(sel_loc), row = sel_loc % BR_LOC_PER_REG;
        if (n->up) row = (row + BR_LOC_PER_REG - 1) % BR_LOC_PER_REG;
        if (n->down) row = (row + 1) % BR_LOC_PER_REG;
        if (n->left || n->lb) reg = (reg + BR_NREG - 1) % BR_NREG;
        if (n->right || n->rb) reg = (reg + 1) % BR_NREG;
        sel_loc = reg * BR_LOC_PER_REG + row;
        if (n->a) {
            if (!br_tour_loc_built(sel_loc)) { say("COMING SOON"); return; }
            sel_row = 0; scroll = 0; refresh();
            /* start on the first event that is open and not done, else the first */
            for (int i = 0; i < nev; i++) if (br_prog_event_open(evs[i], NULL, 0) && !br_sd()->medal[evs[i]]) { sel_row = i; break; }
            refresh();
            lvl = LV_LOC; lvl_t = 0;
        }
        return;
    }
    /* location level */
    int nl = sel_loc;
    if (n->left || n->lb) nl = region_of(sel_loc) * BR_LOC_PER_REG + (sel_loc % BR_LOC_PER_REG + BR_LOC_PER_REG - 1) % BR_LOC_PER_REG;
    if (n->right || n->rb) nl = region_of(sel_loc) * BR_LOC_PER_REG + (sel_loc % BR_LOC_PER_REG + 1) % BR_LOC_PER_REG;
    if (nl != sel_loc) { sel_loc = nl; sel_row = 0; scroll = 0; refresh(); lvl_t = 0; }
    if (n->b) { lvl = LV_WORLD; lvl_t = 0; return; }
    if (nev > 0) {
        if (n->up) sel_row = (sel_row + nev - 1) % nev;
        if (n->down) sel_row = (sel_row + 1) % nev;
        refresh();
    }
    if (n->a) {
        if (nev == 0) { say(br_tour_loc_built(sel_loc) ? "NOTHING HERE YET" : "COMING SOON"); return; }
        int ev = evs[sel_row];
        char why[96], b[112];
        if (!br_prog_event_open(ev, why, sizeof why)) { snprintf(b, sizeof b, "LOCKED  %s", why); say(b); return; }
        go_event(ev);
    }
}

/* ---------------------------------------------------------------------------------------------- drawing helpers */
/* text that shrinks to fit a width */
static float ftext(SDL_Renderer *r, float x, float y, float h, float maxw, PG_Color top, PG_Color bot, int flags, const char *s)
{
    float w = gx_text_w(h, s);
    if (w > maxw && w > 1) { float k = maxw / w; y += h * (1.0f - k) * 0.5f; h *= k; }
    return gx_text(r, x, y, h, top, bot, flags, s);
}

/* the region accent colours */
static PG_Color region_col(int g) { return g == 0 ? GXC(255, 170, 60) : g == 1 ? GXC(214, 110, 200) : GXC(100, 200, 255); }

static void pin_xy(int loc, float *x, float *y)
{
    static const float FX[BR_LOC_PER_REG] = { 0.30f, 0.70f, 0.30f, 0.68f, 0.38f };
    int g = region_of(loc), k = loc % BR_LOC_PER_REG;
    float px = 24.0f + (float)g * 308.0f;
    *x = px + 296.0f * FX[k];
    *y = 98.0f + 56.0f + (float)k * 49.0f;
}

static void kmtext(char *b, int n, float m) { snprintf(b, (size_t)n, "%.1f KM", (double)m / 1000.0); }

/* a road direction chevron: > forward, < reverse; a bar-tail arrow for a link */
static void dir_mark(SDL_Renderer *r, float cx, float cy, int rev, int open, PG_Color c)
{
    float d = rev ? -1.0f : 1.0f;
    gx_line(r, cx - 6 * d, cy, cx + 6 * d, cy, 2.0f, c);
    float tri[] = { cx + 7 * d, cy, cx + 1 * d, cy - 5, cx + 1 * d, cy + 5 };
    gx_poly(r, tri, 3, c);
    if (open) gx_rect(r, cx - 9 * d - 1, cy - 5, 2, 10, c);
}

/* ---------------------------------------------------------------------------------------------- the world */
static void draw_world(SDL_Renderer *r, float a)
{
    const BR_SaveData *s = br_sd();
    char b[112];
    for (int g = 0; g < BR_NREG; g++) {
        float px = 24.0f + (float)g * 308.0f, py = 98.0f, pw = 296.0f, ph = 314.0f;
        int ropen = br_tour_region_open(g, NULL, 0);
        int have, total, golds;
        br_tour_region_medals(g, &have, &total, &golds);
        PG_Color rc = region_col(g);
        int selr = region_of(sel_loc) == g;
        gx_slab(r, px - 3, py - 3, pw + 6, ph + 6, 0, selr ? GX_GOLD : GXC(70, 90, 170), selr ? GX_ORANGE : GXC(30, 40, 100));
        mapart_region_backdrop(r, g, px, py, pw, ph, gx_clock(), ropen ? 0.12f : 0.45f);
        /* header strip */
        gx_rect_grad(r, px, py, pw, 30, GXA(6, 8, 30, 235), GXA(14, 18, 54, 200));
        gx_rect(r, px, py + 30, pw, 2, GXA(rc.r, rc.g, rc.b, 255));
        ftext(r, px + 12, py + 7, 15, 190, GX_WHITE, GXC(200, 220, 255), GXT_LEFT, br_region_title(g));
        if (total > 0) {
            float rx = px + pw - (ropen ? 12.0f : 40.0f);
            snprintf(b, sizeof b, "%d/%d", have, total);
            float tw = gx_text_w(13, b);
            gx_text(r, rx, py + 8, 13, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, b);
            gx_medal(r, golds > 0 ? 3 : have > 0 ? 1 : 0, rx - 8 - tw, py + 15, 16, 0.0f);
        } else gx_text(r, px + pw - 12, py + 8, 13, GX_GREY, GX_GREY, GXT_RIGHT | GXT_NOSHADOW, "SOON");
        /* the road between the pins (the link routes): solid where the link exists, dotted otherwise */
        for (int k = 0; k + 1 < BR_LOC_PER_REG; k++) {
            int l0 = g * BR_LOC_PER_REG + k, l1 = l0 + 1;
            float x0, y0, x1, y1; pin_xy(l0, &x0, &y0); pin_xy(l1, &x1, &y1);
            int built = br_tour_loc_built(l0) && br_tour_loc_built(l1);
            float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
            int segs = (int)(len / 10.0f);
            for (int q = 0; q < segs; q++) {
                float u0 = ((float)q + 0.1f) / (float)segs, u1 = ((float)q + (built ? 1.05f : 0.55f)) / (float)segs;
                gx_line(r, x0 + dx * u0, y0 + dy * u0, x0 + dx * u1, y0 + dy * u1, built ? 4.0f : 3.0f, built ? GXA(255, 240, 190, 200) : GXA(255, 255, 255, 70));
            }
        }
        /* pins */
        for (int k = 0; k < BR_LOC_PER_REG; k++) {
            int loc = g * BR_LOC_PER_REG + k;
            float cx, cy; pin_xy(loc, &cx, &cy);
            int built = br_tour_loc_built(loc), open = built && br_tour_loc_open(loc, NULL, 0), invited = built && !open && br_tour_loc_invited(loc);
            int lh, lt, lg; br_tour_loc_medals(loc, &lh, &lt, &lg);
            int sel = loc == sel_loc;
            float pulse = 0.5f + 0.5f * sinf(pin_t * 2.6f);
            gx_circle(r, cx + 2, cy + 5, 26, GXA(0, 0, 0, 110), GXA(0, 0, 0, 0));
            if (sel) { gx_glow(r, cx, cy, 44 + 6 * pulse, GXA(255, 220, 90, 120)); gx_circle(r, cx, cy, 28 + 1.5f * pulse, GX_GOLD, GX_ORANGE); }
            else gx_circle(r, cx, cy, 26, open ? GX_CYAN : GXC(90, 98, 140), open ? GX_CYAN_D : GXC(50, 56, 90));
            gx_circle(r, cx, cy, 23, open || invited ? GXC(46, 60, 150) : GXC(40, 46, 80), open || invited ? GXC(14, 18, 66) : GXC(18, 20, 40));
            mapart_pictogram(r, loc, cx, cy, 32, gx_clock(), open || invited);
            if (built && !open && !invited) { gx_circle(r, cx + 18, cy + 16, 11, GXC(20, 24, 56), GXC(8, 10, 30)); gx_lock(r, cx + 18, cy + 16, 15, GXC(220, 226, 250)); }
            else if (lt > 0 && lh >= lt) { gx_circle(r, cx + 18, cy + 16, 10, GX_GREEN, GXC(30, 140, 70)); gx_check(r, cx + 18, cy + 16, 13, GX_WHITE); }
            if (loc_is_new(loc)) { gx_slab(r, cx - 46, cy - 30, 34, 14, 6, GX_GREEN, GXC(30, 140, 70)); gx_text(r, cx - 29, cy - 29, 9, GX_WHITE, GX_WHITE, GXT_CENTER | GXT_NOSHADOW, "NEW"); }
            /* name plate */
            const char *nm = br_loc_title(loc);
            float nh = sel ? 13.0f : 11.0f;
            float tw = gx_text_w(nh, nm) + 14;
            float ny = cy + 30;
            gx_slab(r, cx - tw * 0.5f, ny - 2, tw, nh + 6, 6, GXA(4, 6, 24, 190), GXA(8, 10, 40, 190));
            gx_text(r, cx, ny + 1, nh, open || invited || !built ? GX_WHITE : GX_GREY, open || invited ? GXC(200, 222, 255) : GX_GREY, GXT_CENTER | GXT_NOSHADOW, nm);
            if (built && lt > 0) {
                snprintf(b, sizeof b, "%d/%d", lh, lt);
                gx_text(r, cx, ny + nh + 8, 10, open ? GX_GOLD : GX_GREY, open ? GXC(255, 190, 70) : GX_GREY, GXT_CENTER | GXT_NOSHADOW, b);
            } else if (!built) gx_text(r, cx, ny + nh + 8, 10, GX_GREY, GX_GREY, GXT_CENTER | GXT_NOSHADOW, "SOON");
            else if (invited) gx_text(r, cx, ny + nh + 8, 10, GX_GOLD, GX_ORANGE, GXT_CENTER | GXT_NOSHADOW, "INVITED");
        }
        if (!ropen && total > 0) gx_lock(r, px + pw - 22, py + 16, 18, GXC(255, 200, 180));      /* the reason is in the strip below once a place of it is selected */
        (void)a;
    }
    /* the strip about the selected place */
    float sy = 418, sh = 44;
    gx_slab(r, 24, sy, 912, sh, 12, GXA(18, 24, 76, 240), GXA(6, 8, 32, 240));
    gx_slab_edge(r, 24, sy, 912, sh, 12, 2, GXA(70, 214, 255, 200));
    int built = br_tour_loc_built(sel_loc), open = built && br_tour_loc_open(sel_loc, NULL, 0);
    int lh, lt, lg; br_tour_loc_medals(sel_loc, &lh, &lt, &lg);
    ftext(r, 52, sy + 6, 20, 330, GX_WHITE, GXC(170, 205, 255), GXT_LEFT, br_loc_title(sel_loc));
    const char *lm = built ? br_loc_landmark(sel_loc) : "";
    if (lm && lm[0]) { snprintf(b, sizeof b, "LANDMARK  %s", lm); ftext(r, 52, sy + 29, 10, 330, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, b); }
    else gx_text(r, 52, sy + 29, 10, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, br_region_title(region_of(sel_loc)));
    if (built) {
        snprintf(b, sizeof b, "%d/%d", lh, lt);
        gx_medal(r, lg > 0 ? 3 : lh > 0 ? 1 : 0, 440, sy + 22, 22, 0.0f);
        gx_text(r, 460, sy + 14, 16, GX_WHITE, GXC(210, 225, 255), GXT_LEFT | GXT_NOSHADOW, b);
        snprintf(b, sizeof b, "%d GOLD", lg);
        gx_text(r, 460, sy + 32, 10, GX_GOLD, GXC(255, 190, 70), GXT_LEFT | GXT_NOSHADOW, b);
    }
    char why[96] = "";
    if (!built) snprintf(why, sizeof why, "NOT BUILT YET");
    else if (!open) br_tour_loc_open(sel_loc, why, sizeof why);
    if (why[0]) { gx_lock(r, 570, sy + 22, 18, GXC(255, 190, 170)); ftext(r, 586, sy + 15, 13, 336, GX_GOLD, GX_ORANGE, GXT_LEFT | GXT_NOSHADOW, why); }
    else { snprintf(b, sizeof b, "%d EVENTS", nev); gx_text(r, 912, sy + 15, 13, GX_CYAN, GX_CYAN_D, GXT_RIGHT | GXT_NOSHADOW, b); }
    (void)s;
}

/* ---------------------------------------------------------------------------------------------- the location */
static void draw_loc(SDL_Renderer *r, float a)
{
    const BR_SaveData *s = br_sd();
    char b[112];
    int g = region_of(sel_loc);
    PG_Color rc = region_col(g);
    int built = br_tour_loc_built(sel_loc), lopen = built && br_tour_loc_open(sel_loc, NULL, 0);
    int lh, lt, lg; br_tour_loc_medals(sel_loc, &lh, &lt, &lg);
    float y0 = 98, ph = 358;
    (void)a;

    /* ---- left: the place and its roads */
    float lx = 24, lw = 296;
    gx_slab(r, lx - 3, y0 - 3, lw + 6, ph + 6, 0, GXC(70, 90, 170), GXC(30, 40, 100));
    mapart_region_backdrop(r, g, lx, y0, lw, ph, gx_clock(), 0.62f);
    gx_rect_grad(r, lx, y0, lw, 62, GXA(6, 8, 30, 235), GXA(10, 14, 48, 210));
    gx_rect(r, lx, y0 + 62, lw, 2, rc);
    gx_circle(r, lx + 34, y0 + 31, 26, GX_CYAN, GX_CYAN_D);
    gx_circle(r, lx + 34, y0 + 31, 23, GXC(46, 60, 150), GXC(14, 18, 66));
    mapart_pictogram(r, sel_loc, lx + 34, y0 + 31, 32, gx_clock(), lopen);
    ftext(r, lx + 68, y0 + 8, 19, lw - 78, GX_WHITE, GXC(170, 205, 255), GXT_LEFT, br_loc_title(sel_loc));
    snprintf(b, sizeof b, "%s", br_region_title(g));
    gx_text(r, lx + 68, y0 + 33, 10, rc, rc, GXT_LEFT | GXT_NOSHADOW, b);
    gx_medal(r, lg > 0 ? 3 : lh > 0 ? 1 : 0, lx + 76, y0 + 52, 14, 0.0f);
    snprintf(b, sizeof b, "%d/%d MEDALS", lh, lt);
    gx_text(r, lx + 90, y0 + 46, 10, GX_WHITE, GXC(200, 215, 255), GXT_LEFT | GXT_NOSHADOW, b);
    /* the outline of the spine */
    float sx = lx + 14, sy = y0 + 74, sw = lw - 28, sh = 92;
    gx_rect(r, sx - 4, sy - 4, sw + 8, sh + 8, GXA(4, 6, 24, 150));
    PG_Color road = lopen ? GXC(255, 214, 90) : GXC(150, 170, 210);
    int selroad = -1;
    if (nev > 0) { const BR_EventDef *e = br_ev(evs[sel_row]); (void)e; }
    mapart_route_shape(r, sel_loc, sx, sy, sw, sh, road, 3.0f);
    /* route list */
    float ry = y0 + 184;
    gx_rect_grad(r, lx, ry - 8, lw, y0 + ph - ry + 8, GXA(4, 6, 24, 215), GXA(4, 6, 24, 240));
    gx_text(r, lx + 14, ry, 11, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "ROUTES");
    gx_text(r, lx + 196, ry, 10, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, "LENGTH");
    gx_text(r, lx + lw - 12, ry, 10, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, "BEST");
    gx_rect(r, lx + 10, ry + 15, lw - 20, 1, GXA(160, 190, 255, 120));
    if (nev > 0) {
        const BR_EventDef *se = br_ev(evs[sel_row]);
        for (int i = 0; i < nrt; i++) if (rts[i].layout == br_ev_layout(se, 0) && rts[i].route == br_ev_route(se, 0) && rts[i].rev == br_ev_rev(se, 0)) selroad = i;
    }
    for (int i = 0; i < nrt && i < 9; i++) {
        float yy = ry + 20 + (float)i * 16;
        int on = i == selroad;
        if (on) gx_slab(r, lx + 8, yy - 3, lw - 16, 16, 6, GXA(255, 190, 60, 90), GXA(255, 120, 36, 70));
        dir_mark(r, lx + 20, yy + 5, rts[i].rev, rts[i].open, on ? GX_GOLD : rts[i].open ? GXC(255, 214, 90) : GX_CYAN);
        {   /* the arrow already says "reverse"; a link reads "TO <place>" */
            char nm[48]; snprintf(nm, sizeof nm, "%s", rts[i].name);
            size_t nl = strlen(nm);
            if (nl > 8 && !strcmp(nm + nl - 8, " REVERSE")) nm[nl - 8] = 0;
            if (!strncmp(nm, "LINK TO ", 8)) memmove(nm + 3, nm + 8, strlen(nm + 8) + 1), memcpy(nm, "TO ", 3);
            ftext(r, lx + 36, yy, 10, 110, on ? GX_WHITE : GXC(220, 230, 255), on ? GX_WHITE : GXC(170, 190, 240), GXT_LEFT | GXT_NOSHADOW, nm);
        }
        kmtext(b, sizeof b, rts[i].len_m);
        gx_text(r, lx + 196, yy + 1, 10, GXC(200, 214, 250), GXC(200, 214, 250), GXT_RIGHT | GXT_NOSHADOW, b);
        if (rts[i].best_ms) { gx_fmt_time(b, sizeof b, (float)rts[i].best_ms / 1000.0f, 1); gx_text(r, lx + lw - 12, yy, 11, GX_GOLD, GXC(255, 190, 70), GXT_RIGHT | GXT_NOSHADOW, b); }
        else gx_text(r, lx + lw - 12, yy, 11, GX_GREY, GX_GREY, GXT_RIGHT | GXT_NOSHADOW, "--");
    }
    if (nrt == 0) gx_text(r, lx + 14, ry + 24, 11, GX_GREY, GX_GREY, GXT_LEFT | GXT_NOSHADOW, built ? "NO ROUTES LISTED" : "THIS ROAD IS NOT BUILT YET");

    /* ---- middle: events */
    float ex = 332, ew = 292;
    gx_panel(r, ex, y0, ew, ph, 0, 0.96f);
    gx_text(r, ex + 14, y0 + 8, 13, GX_WHITE, GXC(200, 220, 255), GXT_LEFT | GXT_NOSHADOW, "EVENTS");
    snprintf(b, sizeof b, "%d", nev);
    gx_text(r, ex + ew - 14, y0 + 9, 11, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, b);
    float rowh = 40, yy = y0 + 32;
    for (int i = scroll; i < nev && i < scroll + ROWS; i++) {
        int ev = evs[i], open = br_prog_event_open(ev, NULL, 0), sel = i == sel_row;
        const BR_EventDef *e = br_ev(ev);
        float rx = ex + 8, rw = ew - 16;
        if (sel) {
            gx_glow(r, rx + rw * 0.5f, yy + 17, rw * 0.5f, GXA(255, 150, 50, 36));
            gx_slab(r, rx - 3, yy - 2, rw + 6, rowh - 2, 10, GX_GOLD, GX_ORANGE);
            gx_slab(r, rx, yy, rw, rowh - 6, 10, GXC(44, 56, 140), GXC(16, 20, 70));
        } else gx_slab(r, rx, yy, rw, rowh - 6, 10, GXA(24, 30, 80, 220), GXA(8, 10, 36, 220));
        if (open) gx_medal(r, s->medal[ev], rx + 24, yy + 17, 24, sel ? 0.5f : 0.0f);
        else gx_lock(r, rx + 24, yy + 17, 20, GX_GREY);
        ftext(r, rx + 48, yy + 4, 14, rw - 100, open ? GX_WHITE : GX_GREY, open ? (sel ? GXC(255, 225, 150) : GXC(190, 210, 255)) : GX_GREY, GXT_LEFT | GXT_NOSHADOW, e->name);
        PG_Color mc = menu_mode_color(e->mode);
        gx_rect(r, rx + 48, yy + 23, 4, 9, open ? mc : GX_GREY);
        snprintf(b, sizeof b, "%s  %s", br_mode_name(e->mode), br_class_title(e->mode == EM_HOTLAP ? BR_CLASS_SUPER : e->cls));
        ftext(r, rx + 57, yy + 23, 9, rw - 110, open ? GX_LAV : GX_GREY, open ? GX_LAV : GX_GREY, GXT_LEFT | GXT_NOSHADOW, b);
        if (open && !(s->events_seen[ev >> 5] & (1u << (ev & 31))) && s->medal[ev] == 0) {
            gx_slab(r, rx + rw - 44, yy + 8, 38, 15, 7, GX_GREEN, GXC(30, 140, 70));
            gx_text(r, rx + rw - 25, yy + 10, 10, GX_WHITE, GX_WHITE, GXT_CENTER | GXT_NOSHADOW, "NEW");
        } else if (open && (e->flags & EF_INVITE)) {
            gx_star(r, rx + rw - 24, yy + 16, 9, GX_GOLD);
        }
        yy += rowh;
    }
    if (nev == 0) gx_text(r, ex + ew * 0.5f, y0 + 120, 14, GX_GREY, GX_GREY, GXT_CENTER | GXT_NOSHADOW, built ? "NO EVENTS HERE" : "COMING SOON");
    if (nev > ROWS) {
        if (scroll > 0) { float t3[] = { ex + ew - 50, y0 + 10, ex + ew - 56, y0 + 19, ex + ew - 44, y0 + 19 }; gx_poly(r, t3, 3, GX_GOLD); }
        if (scroll + ROWS < nev) { float t3[] = { ex + ew - 20, y0 + ph - 8, ex + ew - 26, y0 + ph - 16, ex + ew - 14, y0 + ph - 16 }; gx_poly(r, t3, 3, GX_GOLD); }
    }

    /* ---- right: the card of the selected event */
    float cx0 = 636, cw = 300;
    gx_panel(r, cx0, y0, cw, ph, 0, 0.98f);
    if (nev == 0) return;
    int ev = evs[sel_row];
    const BR_EventDef *e = br_ev(ev);
    PG_Color mc = menu_mode_color(e->mode);
    int open = br_prog_event_open(ev, NULL, 0);
    gx_slab(r, cx0 + 8, y0 + 8, cw - 16, 24, 8, GXA(mc.r, mc.g, mc.b, 255), GXA(mc.r / 2, mc.g / 2, mc.b / 2, 255));
    gx_text(r, cx0 + 22, y0 + 13, 13, GX_WHITE, GXC(240, 240, 255), GXT_LEFT | GXT_NOSHADOW, br_mode_name(e->mode));
    snprintf(b, sizeof b, "CLASS %s", br_class_title(e->mode == EM_HOTLAP ? BR_CLASS_SUPER : e->cls));
    gx_text(r, cx0 + cw - 22, y0 + 14, 11, GX_WHITE, GXC(240, 240, 255), GXT_RIGHT | GXT_NOSHADOW, b);
    ftext(r, cx0 + 14, y0 + 40, 19, cw - 28, GX_WHITE, GXC(170, 205, 255), GXT_LEFT, e->name);
    {
        char road_s[96];
        br_tour_describe(e, 0, road_s, sizeof road_s);
        ftext(r, cx0 + 14, y0 + 66, 11, cw - 28, GXC(200, 220, 255), GXC(150, 180, 240), GXT_LEFT | GXT_NOSHADOW, road_s);
    }
    /* laps, rivals, distance */
    {
        int laps = br_ev_laps(e, 0);
        float lenm = br_route_len(br_ev_layout(e, 0), br_ev_route(e, 0));
        if (e->mode == EM_SERIES) { snprintf(b, sizeof b, "3 RACES   %d RIVALS", e->rivals); }
        else if (e->mode == EM_RAMPAGE) snprintf(b, sizeof b, "3:00   %d RIVALS", e->rivals);
        else if (e->mode == EM_HOTLAP) snprintf(b, sizeof b, "1 LAP   %.1f KM   LOAN CAR", (double)lenm / 1000.0);
        else if (e->mode == EM_DUEL) snprintf(b, sizeof b, "1 RIVAL   %d LAP%s   %.1f KM", laps, laps == 1 ? "" : "S", (double)lenm * laps / 1000.0);
        else snprintf(b, sizeof b, "%d LAP%s   %d RIVALS   %.1f KM", laps, laps == 1 ? "" : "S", e->rivals, (double)lenm * laps / 1000.0);
        ftext(r, cx0 + 14, y0 + 88, 12, cw - 28, GX_WHITE, GXC(190, 210, 255), GXT_LEFT | GXT_NOSHADOW, b);
    }
    float cy = y0 + 112;
    if (e->mode == EM_SERIES) {
        for (int l = 0; l < e->legs && l < 3; l++) {
            char d[96]; br_tour_describe(e, l, d, sizeof d);
            snprintf(b, sizeof b, "%d", l + 1);
            gx_circle(r, cx0 + 24, cy + 7 + (float)l * 20, 8, GXC(60, 80, 170), GXC(24, 30, 90));
            gx_text(r, cx0 + 24, cy + 2 + (float)l * 20, 9, GX_WHITE, GX_WHITE, GXT_CENTER | GXT_NOSHADOW | GXT_UPRIGHT, b);
            ftext(r, cx0 + 38, cy + 2 + (float)l * 20, 10, cw - 56, GXC(214, 226, 255), GXC(170, 190, 240), GXT_LEFT | GXT_NOSHADOW, d);
        }
        cy += 62;
    } else {
        ftext(r, cx0 + 14, cy + 2, 10, cw - 28, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, menu_mode_goal(e->mode));
        cy += 24;
    }
    /* medal targets */
    {
        int shown = e->mode == EM_DUEL ? 1 : 3;
        float cwid = (cw - 28 - 8.0f * (float)(shown - 1)) / (float)shown;
        for (int q = 0; q < shown; q++) {
            int m = 3 - q;
            char lab[24]; menu_target_text(ev, m, lab, sizeof lab);
            float mx = cx0 + 14 + (float)q * (cwid + 8);
            gx_slab(r, mx, cy, cwid, 38, 8, GXA(18, 24, 70, 235), GXA(6, 8, 30, 235));
            gx_medal(r, m, mx + 18, cy + 19, 22, 0.0f);
            int got = s->medal[ev] >= m;
            ftext(r, mx + 34, cy + 12, 13, cwid - 38, got ? GX_GOLD : GX_WHITE, got ? GXC(255, 190, 70) : GXC(210, 225, 255), GXT_LEFT | GXT_NOSHADOW, lab);
            if (got) gx_check(r, mx + cwid - 10, cy + 8, 9, GX_GREEN);
        }
        cy += 48;
    }
    /* best */
    {
        uint32_t bm = 0;
        if (e->mode == EM_HOTLAP || e->mode == EM_RACE) bm = s->hot_ms[ev];
        if (bm) {
            gx_fmt_time(b, sizeof b, (float)bm / 1000.0f, 1);
            gx_text(r, cx0 + 14, cy, 11, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, e->mode == EM_HOTLAP ? "BEST LAP" : "BEST TIME");
            gx_text(r, cx0 + cw - 14, cy - 2, 14, GX_GOLD, GXC(255, 190, 70), GXT_RIGHT | GXT_NOSHADOW, b);
        } else if (s->medal[ev]) {
            gx_text(r, cx0 + 14, cy, 11, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "BEST MEDAL");
            gx_medal(r, s->medal[ev], cx0 + cw - 26, cy + 6, 18, 0.0f);
        } else gx_text(r, cx0 + 14, cy, 11, GX_GREY, GX_GREY, GXT_LEFT | GXT_NOSHADOW, "NOT PLAYED YET");
        cy += 24;
    }
    /* how hard the rivals are (a function of the event only, so a retry is the same race) */
    if (e->mode != EM_HOTLAP) {
        gx_text(r, cx0 + 14, cy, 11, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "RIVALS");
        float dk = br_ev_difficulty(ev);
        gx_bar_stat(r, cx0 + 84, cy + 1, cw - 98, dk < 0.08f ? 0.08f : dk, dk < 0.4f ? GX_GREEN : dk < 0.7f ? GX_GOLD : GX_RED);
        cy += 24;
        if (e->mode == EM_RACE || e->mode == EM_DUEL || e->mode == EM_ELIM) {
            /* the measured pace of the road in this class (the autopilot's lap, flow_targets.c) times the laps: a time a clean race is about */
            float par = br_target_par(ev, 0);
            if (par > 0) {
                int laps = br_ev_laps(e, 0);
                gx_fmt_time(b, sizeof b, par * (float)(laps > 0 ? laps : 1), 0);
                gx_text(r, cx0 + 14, cy, 11, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "PAR TIME");
                gx_text(r, cx0 + cw - 14, cy - 2, 14, GX_WHITE, GXC(200, 215, 255), GXT_RIGHT | GXT_NOSHADOW, b);
                cy += 22;
            }
        }
    }
    /* what a medal leads to, or what opens the event */
    if (!open) {
        char why[96]; br_prog_event_open(ev, why, sizeof why);
        gx_slab(r, cx0 + 10, y0 + ph - 54, cw - 20, 44, 10, GXA(100, 24, 36, 240), GXA(46, 10, 18, 240));
        gx_lock(r, cx0 + 30, y0 + ph - 32, 20, GXC(255, 190, 170));
        ftext(r, cx0 + 50, y0 + ph - 46, 11, cw - 70, GX_WHITE, GXC(255, 210, 200), GXT_LEFT | GXT_NOSHADOW, "LOCKED");
        ftext(r, cx0 + 50, y0 + ph - 30, 10, cw - 70, GXC(255, 220, 210), GXC(255, 200, 190), GXT_LEFT | GXT_NOSHADOW, why);
    } else {
        char hint[96]; br_prog_reward_hint(ev, hint, sizeof hint);
        if (hint[0]) {
            gx_slab(r, cx0 + 10, y0 + ph - 54, cw - 20, 44, 10, GXA(40, 54, 130, 240), GXA(14, 18, 66, 240));
            gx_star(r, cx0 + 30, y0 + ph - 32, 10, GX_GOLD);
            ftext(r, cx0 + 48, y0 + ph - 38, 11, cw - 66, GX_WHITE, GXC(200, 220, 255), GXT_LEFT | GXT_NOSHADOW, hint);
        } else if (e->flags & EF_INVITE) {
            gx_slab(r, cx0 + 10, y0 + ph - 54, cw - 20, 44, 10, GXA(40, 54, 130, 240), GXA(14, 18, 66, 240));
            gx_star(r, cx0 + 30, y0 + ph - 32, 10, GX_GOLD);
            gx_text(r, cx0 + 48, y0 + ph - 38, 11, GX_WHITE, GXC(200, 220, 255), GXT_LEFT | GXT_NOSHADOW, "SPECIAL INVITATION");
        }
    }
}

void menu_map_render(SDL_Renderer *r)
{
    const BR_Flow *f = br_flowp();
    const BR_SaveData *s = br_sd();
    float a = gx_smooth(fminf(f->t / 0.35f, 1.0f));
    char b[112];
    gx_rect_grad(r, 0, 0, PG_W, PG_H, GXC(16, 20, 56), GXC(4, 5, 20));
    gx_grid(r, 0.08f);
    if (lvl == LV_WORLD) draw_world(r, a); else draw_loc(r, a);
    /* career, in the frame's subtitle */
    char pb[24], wb[24];
    gx_fmt_int(pb, sizeof pb, (int)s->career_points); gx_fmt_int(wb, sizeof wb, (int)s->career_wrecks);
    int tm = 0, tg = 0; tm = br_tour_total_medals(&tg);
    snprintf(b, sizeof b, "%s   %s PTS   %s WRECKS   %d MEDALS", br_prog_rank_name(br_prog_rank()), pb, wb, tm);
    gx_frame(r, lvl == LV_WORLD ? "WORLD TOUR" : br_loc_title(sel_loc), b, a);
    /* a lock message */
    if (lock_msg_t > 0) {
        float al = fminf(lock_msg_t / 0.4f, 1.0f);
        float w = gx_text_w(14, lock_msg) + 54;
        if (w > 900) w = 900;
        gx_slab(r, PG_W * 0.5f - w * 0.5f, 424, w, 34, 12.0f, GXA(150, 30, 40, (uint8_t)(240 * al)), GXA(70, 10, 18, (uint8_t)(240 * al)));
        ftext(r, PG_W * 0.5f, 432, 14, w - 40, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(255, 200, 190, (uint8_t)(255 * al)), GXT_CENTER | GXT_NOSHADOW, lock_msg);
    }
    float px = 24, cy = 502;
    if (lvl == LV_WORLD) {
        px = gx_prompt(r, px, cy, GXB_STICK, "CHOOSE") + 16;
        px = gx_prompt(r, px, cy, GXB_A, "OPEN") + 16;
        px += gx_button(r, GXB_LB, px + 19, cy, 28) + 6;
        px = gx_prompt(r, px, cy, GXB_RB, "REGION") + 16;
        gx_prompt(r, px, cy, GXB_Y, "GARAGE");
    } else {
        px = gx_prompt(r, px, cy, GXB_STICK, "CHOOSE") + 16;
        px = gx_prompt(r, px, cy, GXB_A, "RACE") + 16;
        px += gx_button(r, GXB_LB, px + 19, cy, 28) + 6;
        px = gx_prompt(r, px, cy, GXB_RB, "PLACE") + 16;
        px = gx_prompt(r, px, cy, GXB_B, "WORLD") + 16;
        gx_prompt(r, px, cy, GXB_Y, "GARAGE");
    }
}

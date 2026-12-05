/* menu_map.c - T7: the tour map.  A painted map of three regions (coast, city, mountains) with six place pins, and the list of events of the
 * selected place with their medals.  Left / right moves between places, up / down between events, A picks the event (then the garage),
 * Y opens the garage on its own.  Events that are still locked say what unlocks them. */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

static int sel_place, sel_row, scroll, level_dev;
static float lock_msg_t, pin_t;
static char lock_msg[96];

static const float PIN[BR_NTRACKS][2] = {
    { 118, 332 }, { 150, 196 },      /* coast: cape, pier */
    { 318, 196 }, { 338, 340 },      /* city: neon quarter, docks */
    { 506, 178 }, { 500, 332 },      /* mountains: pass, dam */
};

static int events_of(int place, int *out, int max)
{
    int n = 0;
    for (int i = 0; i < br_ev_count() && n < max; i++) if (br_ev(i)->track == place) out[n++] = i;
    return n;
}

void menu_map_screen_level(int level) { level_dev = level; }

void menu_map_select(int region, int track, int ev)
{
    (void)region;
    sel_place = track < 0 ? 0 : track >= BR_NTRACKS ? BR_NTRACKS - 1 : track;
    int list[24]; int n = events_of(sel_place, list, 24);
    sel_row = 0;
    for (int i = 0; i < n; i++) if (list[i] == ev) sel_row = i;
    scroll = 0;
}

void menu_map_enter(void)
{
    BR_SaveData *s = br_sd();
    int ev = s->last_event < br_ev_count() ? s->last_event : 0;
    menu_map_select(br_ev(ev)->track / 2, br_ev(ev)->track, ev);
    lock_msg_t = 0; pin_t = 0;
    /* first visit with nothing played: select the first open event of the first place */
}

static int cur_event(void)
{
    int list[24]; int n = events_of(sel_place, list, 24);
    if (n == 0) return 0;
    if (sel_row >= n) sel_row = n - 1;
    return list[sel_row];
}

void menu_map_update(const BR_Nav *n)
{
    BR_Flow *f = br_flow_rw();
    int list[24]; int cnt = events_of(sel_place, list, 24);
    pin_t += PG_DT;
    if (lock_msg_t > 0) lock_msg_t -= PG_DT;
    if (n->left) { sel_place = (sel_place + BR_NTRACKS - 1) % BR_NTRACKS; sel_row = 0; scroll = 0; }
    if (n->right) { sel_place = (sel_place + 1) % BR_NTRACKS; sel_row = 0; scroll = 0; }
    cnt = events_of(sel_place, list, 24);
    if (cnt > 0) {
        if (n->up) sel_row = (sel_row + cnt - 1) % cnt;
        if (n->down) sel_row = (sel_row + 1) % cnt;
        if (sel_row < scroll) scroll = sel_row;
        if (sel_row > scroll + 6) scroll = sel_row - 6;
        if (cnt <= 7) scroll = 0;
    }
    if (n->y || n->x) { menu_car_enter_ex(0); flow_goto(SC_CAR); return; }
    if (n->a && cnt > 0) {
        int ev = list[sel_row];
        char why[80];
        if (!br_prog_event_open(ev, why, sizeof why)) {
            snprintf(lock_msg, sizeof lock_msg, "LOCKED  %s", why);
            lock_msg_t = 2.6f;
            return;
        }
        f->ev = ev;
        br_sd()->last_event = (uint8_t)ev;
        if (br_ev(ev)->mode == EM_HOTLAP) { flow_start_event(ev, br_sd()->sel_car, 0); return; }
        menu_car_enter_ex(1);
        flow_goto(SC_CAR);
    }
}

/* ---------------------------------------------------------------------------------------------- drawing */
static void paint_land(SDL_Renderer *r, float t)
{
    /* the map panel: x 40..580, y 96..450 */
    float x0 = 40, y0 = 100, w = 540, h = 330;
    gx_slab(r, x0 - 3, y0 - 3, w + 6, h + 6, 0, GXC(110, 130, 220), GXC(40, 50, 120));
    gx_rect_grad(r, x0, y0, w, h, GXC(24, 90, 170), GXC(8, 36, 96));
    /* sea ripples */
    for (int i = 0; i < 9; i++) {
        float yy = y0 + 20 + (float)i * 36, ph = t * 0.5f + (float)i * 1.7f;
        for (int k = 0; k < 4; k++) gx_line(r, x0 + 14 + (float)k * 60 + sinf(ph) * 6, yy, x0 + 44 + (float)k * 60 + sinf(ph) * 6, yy, 2.0f, GXA(140, 200, 255, 38));
    }
    /* land: the coast strip on the left, then the city plain, then mountains (three overlapping convex polygons) */
    float coast[] = { 205, 100, 330, 100, 330, 430, 150, 430, 120, 390, 170, 330, 140, 270, 188, 200, 168, 150 };
    gx_poly(r, coast, 9, GXC(86, 160, 86));
    float sand[] = { 168, 150, 188, 200, 140, 270, 170, 330, 120, 396, 150, 440, 134, 440, 98, 390, 150, 330, 118, 270, 160, 198, 142, 150 };
    (void)sand;
    float plain[] = { 300, 100, 440, 100, 440, 430, 300, 430 };
    gx_poly(r, plain, 4, GXC(82, 92, 126));
    gx_rect_grad(r, 300, 100, 140, 330, GXA(70, 80, 120, 255), GXA(34, 40, 80, 255));
    float mount[] = { 420, 100, 580, 100, 580, 430, 420, 430, 436, 330, 410, 250, 440, 180 };
    gx_poly(r, mount, 7, GXC(120, 104, 96));
    /* city blocks */
    for (int i = 0; i < 6; i++) for (int j = 0; j < 8; j++) {
        float bx = 308 + (float)i * 22, by = 108 + (float)j * 41 + (float)((i * 7 + j * 3) % 5) * 2;
        float bh = 14 + (float)((i * 13 + j * 7) % 5) * 5;
        gx_rect_grad(r, bx, by + 30 - bh, 15, bh, GXC(70, 84, 150), GXC(36, 44, 96));
        if (((i + j) & 1) == 0) gx_rect(r, bx + 3, by + 33 - bh, 3, 3, GXC(255, 220, 120));
    }
    /* mountains: triangles with snow caps */
    for (int i = 0; i < 6; i++) {
        float bx = 452 + (float)(i % 3) * 44, by = 130 + (float)(i / 3) * 190, hh = 80 + (float)((i * 11) % 4) * 14;
        float tri[] = { bx - 38, by + 80, bx, by + 80 - hh, bx + 38, by + 80 };
        gx_poly(r, tri, 3, GXC(98, 84, 86));
        float tri2[] = { bx, by + 80 - hh, bx + 38, by + 80, bx + 6, by + 80 };
        gx_poly(r, tri2, 3, GXC(70, 60, 66));
        float cap[] = { bx - 9, by + 80 - hh + 22, bx, by + 80 - hh, bx + 9, by + 80 - hh + 22 };
        gx_poly(r, cap, 3, GXC(240, 246, 255));
    }
    /* palm-ish trees along the coast */
    for (int i = 0; i < 7; i++) { float tx = 210 + (float)(i % 3) * 28, ty = 130 + (float)i * 42; gx_circle(r, tx, ty, 7, GXC(40, 130, 60), GXC(20, 80, 40)); }
    /* region labels */
    gx_text(r, 100, 106, 12, GXA(255, 255, 255, 190), GXA(190, 215, 255, 190), GXT_CENTER | GXT_NOSHADOW, "COAST");
    gx_text(r, 340, 108, 12, GXA(255, 255, 255, 190), GXA(190, 215, 255, 190), GXT_CENTER | GXT_NOSHADOW, "CITY");
    gx_text(r, 510, 108, 12, GXA(255, 255, 255, 190), GXA(190, 215, 255, 190), GXT_CENTER | GXT_NOSHADOW, "MOUNTAINS");
}

static void paint_road(SDL_Renderer *r)
{
    /* a dotted road linking the pins in tour order */
    static const int ord[6] = { 0, 1, 2, 3, 5, 4 };
    for (int i = 0; i < 5; i++) {
        float ax = PIN[ord[i]][0], ay = PIN[ord[i]][1], bx = PIN[ord[i + 1]][0], by = PIN[ord[i + 1]][1];
        float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
        int segs = (int)(len / 14.0f);
        for (int s = 0; s < segs; s++) {
            float u0 = (float)s / (float)segs, u1 = ((float)s + 0.55f) / (float)segs;
            gx_line(r, ax + dx * u0, ay + dy * u0, ax + dx * u1, ay + dy * u1, 4.0f, GXA(255, 235, 170, 190));
        }
    }
}

/* a small stylised outline of each place's circuit (own shapes) */
static void outline(SDL_Renderer *r, int place, float cx, float cy, float sc, PG_Color c)
{
    float px = 0, py = 0;
    for (int i = 0; i <= 48; i++) {
        float a = (float)i / 48.0f * 2.0f * PI_F;
        float rad = 1.0f + 0.35f * sinf(a * (2.0f + (float)(place % 3)) + (float)place) + 0.2f * cosf(a * 3.0f + (float)place * 1.7f);
        float x = cx + cosf(a) * rad * sc * 1.25f, y = cy + sinf(a) * rad * sc * 0.8f;
        if (i) gx_line(r, px, py, x, y, 3.0f, c);
        px = x; py = y;
    }
}

void menu_map_render(SDL_Renderer *r)
{
    const BR_Flow *f = br_flowp();
    const BR_SaveData *s = br_sd();
    float a = gx_smooth(fminf(f->t / 0.35f, 1.0f));
    gx_rect_grad(r, 0, 0, PG_W, PG_H, GXC(16, 20, 56), GXC(4, 5, 20));
    gx_grid(r, 0.08f);
    char b[96];
    paint_land(r, gx_clock());
    paint_road(r);
    /* pins */
    for (int p = 0; p < BR_NTRACKS; p++) {
        int list[24]; int n = events_of(p, list, 24), open = 0, done = 0;
        for (int i = 0; i < n; i++) { if (br_prog_event_open(list[i], NULL, 0)) open = 1; if (s->medal[list[i]]) done++; }
        int st = p == sel_place ? 3 : !open ? 0 : done >= n ? 2 : 1;
        gx_pin(r, PIN[p][0], PIN[p][1], 34.0f, p + 1, st, 0.5f + 0.5f * sinf(pin_t * 3.0f));
        gx_text(r, PIN[p][0], PIN[p][1] + 26, 12, st == 0 ? GX_GREY : GX_WHITE, st == 0 ? GX_GREY : GXC(200, 220, 255), GXT_CENTER, br_track_title(p));
    }
    /* the right-hand list */
    int list[24]; int n = events_of(sel_place, list, 24);
    float lx = 604, ly = 100, lw = 320;
    gx_slab(r, lx, ly, lw, 56, 14.0f, GXC(255, 190, 60), GXC(255, 120, 36));
    gx_slab(r, lx + 5, ly + 4, lw - 10, 48, 14.0f, GXC(20, 26, 84), GXC(8, 10, 40));
    outline(r, sel_place, lx + 44, ly + 28, 14, GX_CYAN);
    gx_text(r, lx + 80, ly + 10, 22, GX_WHITE, GXC(170, 205, 255), GXT_LEFT, br_track_title(sel_place));
    int have = 0; for (int i = 0; i < n; i++) if (s->medal[list[i]]) have++;
    snprintf(b, sizeof b, "%s   %d/%d", br_region_title(sel_place / 2), have, n);
    gx_text(r, lx + 80, ly + 36, 11, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, b);
    float rowh = 40, y = ly + 66;
    for (int i = scroll; i < n && i < scroll + 7; i++) {
        int ev = list[i], open = br_prog_event_open(ev, NULL, 0), sel = i == sel_row;
        const BR_EventDef *e = br_ev(ev);
        if (sel) {
            gx_glow(r, lx + lw * 0.5f, y + 18, lw * 0.5f, GXA(255, 150, 50, 36));
            gx_slab(r, lx - 4, y - 2, lw + 8, rowh - 2, 12.0f, GX_GOLD, GX_ORANGE);
            gx_slab(r, lx, y, lw, rowh - 6, 12.0f, GXC(44, 56, 140), GXC(16, 20, 70));
        } else gx_slab(r, lx, y, lw, rowh - 6, 12.0f, GXA(24, 30, 80, 220), GXA(8, 10, 36, 220));
        if (open) gx_medal(r, s->medal[ev], lx + 26, y + 17, 24, sel ? 0.5f : 0.0f);
        else gx_lock(r, lx + 26, y + 17, 22, GX_GREY);
        gx_text(r, lx + 50, y + 4, 16, open ? GX_WHITE : GX_GREY, open ? (sel ? GXC(255, 225, 150) : GXC(190, 210, 255)) : GX_GREY, GXT_LEFT | GXT_NOSHADOW, e->name);
        gx_text(r, lx + 52, y + 22, 10, open ? GX_LAV : GX_GREY, open ? GX_LAV : GX_GREY, GXT_LEFT | GXT_NOSHADOW, br_mode_name(e->mode));
        if (open && !(s->events_seen[ev >> 5] & (1u << (ev & 31))) && s->medal[ev] == 0) {
            gx_slab(r, lx + lw - 58, y + 8, 46, 16, 8.0f, GX_GREEN, GXC(30, 140, 70));
            gx_text(r, lx + lw - 35, y + 10, 10, GX_WHITE, GX_WHITE, GXT_CENTER | GXT_NOSHADOW, "NEW");
        }
        y += rowh;
    }
    if (n > 7) {
        if (scroll > 0) gx_diamond(r, lx + lw + 10, ly + 76, 5, GX_GOLD, GX_ORANGE);
        if (scroll + 7 < n) gx_diamond(r, lx + lw + 10, ly + 66 + 7 * rowh - 12, 5, GX_GOLD, GX_ORANGE);
    }
    /* career strip */
    char pb[24], wb[24];
    gx_fmt_int(pb, sizeof pb, (int)s->career_points); gx_fmt_int(wb, sizeof wb, (int)s->career_wrecks);
    snprintf(b, sizeof b, "%s    %s PTS    %s WRECKS", br_prog_rank_name(br_prog_rank()), pb, wb);
    gx_text(r, 40, 442, 14, GXC(200, 214, 250), GXC(140, 170, 235), GXT_LEFT | GXT_NOSHADOW, b);
    /* the hint line: why a selected event is locked, or what it is */
    char why[80];
    int ev = cur_event();
    if (lock_msg_t > 0) {
        float al = fminf(lock_msg_t / 0.4f, 1.0f);
        float w = gx_text_w(16, lock_msg) + 50;
        gx_slab(r, PG_W * 0.5f - w * 0.5f, 420, w, 34, 12.0f, GXA(150, 30, 40, (uint8_t)(235 * al)), GXA(70, 10, 18, (uint8_t)(235 * al)));
        gx_text(r, PG_W * 0.5f, 428, 16, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(255, 200, 190, (uint8_t)(255 * al)), GXT_CENTER | GXT_NOSHADOW, lock_msg);
    } else if (!br_prog_event_open(ev, why, sizeof why)) {
        snprintf(b, sizeof b, "LOCKED   %s", why);
        gx_text(r, 40, 424, 14, GX_GOLD, GX_ORANGE, GXT_CENTER | GXT_NOSHADOW, b);
    }
    gx_frame(r, "TOUR", "CHOOSE AN EVENT", a);
    float px = 520, cy = 514;
    px = gx_prompt(r, px, cy, GXB_STICK, "CHOOSE") + 18;
    px = gx_prompt(r, px, cy, GXB_A, "SELECT") + 18;
    gx_prompt(r, px, cy, GXB_Y, "GARAGE");
    (void)level_dev;
}

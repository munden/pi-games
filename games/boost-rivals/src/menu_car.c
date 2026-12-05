/* menu_car.c - T7: car select.  A 3D turntable (the real vehicle meshes of cars.c under a spot on a dark showroom floor), locked cars as dark
 * silhouettes with the condition that opens them, four paints, four stat bars.  Entered from an event (pick a car of that event's class and go
 * to the card) or from the map's garage button (browse all eight, nothing starts). */
#include "flow.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static const char *PAINT_HOW[4] = { "STARTING PAINT", "10,000 CAREER POINTS", "30 CAREER WRECKS", "50,000 CAREER POINTS" };
static const PG_Color SWATCH[4] = { { 220, 60, 60, 255 }, { 60, 120, 230, 255 }, { 240, 200, 60, 255 }, { 70, 200, 190, 255 } };

static int pick, list[BR_NCARS], nlist, idx, paint;
#ifndef CAR_Y
#define CAR_Y (-0.3f)
#endif
static float yaw, swap_t, msg_t;
static int centered;
static char msg[96];
static PG_Mesh *m_plat, *m_ring, *m_floor;

static void rebuild_list(void)
{
    const BR_Flow *f = br_flowp();
    int cls = pick ? br_ev(f->ev)->cls : -1;
    nlist = 0;
    for (int i = 0; i < BR_NCARS; i++) if (cls < 0 || br_cardef(i)->cls == cls) list[nlist++] = i;
}

void menu_car_enter_ex(int pick_for_race)
{
    BR_SaveData *s = br_sd();
    pick = pick_for_race;
    rebuild_list();
    int want = br_flowp()->car;
    idx = 0;
    for (int i = 0; i < nlist; i++) if (list[i] == want) idx = i;
    if (pick && br_cardef(list[idx])->cls != br_ev(br_flowp()->ev)->cls) idx = 0;
    paint = s->sel_paint[list[idx]];
    yaw = 0.6f; swap_t = 0; msg_t = 0; centered = 0;
}
void menu_car_enter(void) { menu_car_enter_ex(0); }
void menu_garage_show(int car)
{
    pick = 0; rebuild_list();
    idx = 0;
    for (int i = 0; i < nlist; i++) if (list[i] == car) idx = i;
    paint = br_sd()->sel_paint[car];
    swap_t = 0; centered = 1;
}

static void confirm(void)
{
    BR_Flow *f = br_flow_rw();
    BR_SaveData *s = br_sd();
    int car = list[idx];
    s->sel_car = (uint8_t)car; s->sel_paint[car] = (uint8_t)paint;
    f->car = car; f->paint = paint;
    br_save_commit("car choice");
    if (pick) flow_start_event(f->ev, car, paint);
    else { menu_map_enter(); flow_goto(SC_MAP); }
}

void menu_car_update(const BR_Nav *n)
{
    BR_Flow *f = br_flow_rw();
    BR_SaveData *s = br_sd();
    yaw += PG_DT * 0.45f; swap_t += PG_DT; if (msg_t > 0) msg_t -= PG_DT;
    if (getenv("BR_CARYAW")) yaw = (float)atof(getenv("BR_CARYAW")) * PG_PI / 180.0f;      /* dev: freeze the turntable at this angle (screenshots) */
    int moved = 0;
    if (n->left) { idx = (idx + nlist - 1) % nlist; moved = 1; }
    if (n->right) { idx = (idx + 1) % nlist; moved = 1; }
    if (moved) { paint = s->sel_paint[list[idx]]; swap_t = 0; }
    if (n->up) paint = (paint + 3) & 3;
    if (n->down) paint = (paint + 1) & 3;
    (void)f;
    if (n->b) { menu_map_enter(); flow_goto(SC_MAP); return; }
    if (n->a) {
        int car = list[idx];
        if (!br_prog_car_open(car)) { snprintf(msg, sizeof msg, "LOCKED  %s", br_cardef(car)->how); msg_t = 2.4f; return; }
        if (!br_prog_paint_open(paint)) { snprintf(msg, sizeof msg, "LOCKED  %s", PAINT_HOW[paint & 3]); msg_t = 2.4f; return; }
        confirm();
        return;
    }
    flow_autoconfirm(1.2f);
}

/* ---------------------------------------------------------------------------------------------- the 3D scene */
void menu_car_render_scene(SDL_Renderer *r)
{
    if (!m_plat) {
        m_plat = pg_mesh_cylinder(3.3f, 0.12f, 40); pg_mesh_gradient_y(m_plat, GXC(60, 66, 96), GXC(120, 130, 170));
        m_ring = pg_mesh_torus(3.3f, 0.07f, 48, 6);
        m_floor = pg_mesh_floor(30.0f, 30.0f, 6, 6); pg_mesh_tint(m_floor, GXC(26, 30, 62));
    }
    int car = list[idx];
    float t = gx_clock();
    float sway = sinf(t * 0.4f) * 0.25f;
    float tx = centered ? 0.0f : -1.6f;
    PG_Camera cam = { pg_v3(tx + sinf(sway) * (centered ? 9.2f : 9.4f), centered ? 2.4f : 2.1f, cosf(sway) * (centered ? 9.2f : 9.4f)), pg_v3(tx, centered ? -0.25f : 0.3f, 0), pg_v3(0, 1, 0), 36.0f, 0.1f, 120.0f };
    pg3d_begin(&cam);
    pg3d_sky(GXC(6, 8, 30), GXC(40, 52, 120));
    pg3d_light(pg_v3(-0.45f, 0.8f, 0.55f), GXC(255, 244, 226), GXC(120, 132, 190), GXC(50, 42, 80));
    pg3d_fog(GXC(14, 18, 56), 18.0f, 60.0f);
    PG_Tex w = pg3d_white();
    PG_M4 id = pg_m4_identity();
    PG_M4 mf = pg_m4_translate(0, -0.26f, 0);
    pg3d_mesh(m_floor, w, &mf, GXC(255, 255, 255), PG3D_BG);
    PG_M4 mp = pg_m4_translate(0, -0.12f, 0);
    pg3d_mesh(m_plat, w, &mp, GXC(255, 255, 255), PG3D_BG);
    PG_M4 mr = pg_m4_translate(0, 0.0f, 0);
    pg3d_mesh(m_ring, w, &mr, GXC(70, 214, 255), PG3D_UNLIT | PG3D_NOFOG);
    pg3d_blob_shadow(0.0f, 0.01f, 0.0f, 2.8f, 0.55f);
    /* the back glow: a big soft light behind the car */
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-1.5f, 2.4f, -7.0f), 20.0f, 11.0f, 0, GXA(90, 140, 255, 140), PG3D_ADDITIVE | PG3D_NOFOG);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(4.0f, 1.0f, -6.0f), 9.0f, 6.0f, 0, GXA(255, 140, 60, 90), PG3D_ADDITIVE | PG3D_NOFOG);
    /* the car */
    float pop = gx_ease_out(fminf(swap_t / 0.35f, 1.0f));
    PG_M4 m = pg_m4_mul(pg_m4_translate(0, CAR_Y, 0), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_scale(0.88f + 0.12f * pop, 0.88f + 0.12f * pop, 0.88f + 0.12f * pop)));
    BR_CarDraw cd;
    memset(&cd, 0, sizeof cd);
    cd.model = br_cardef(car)->model; cd.paint = paint; cd.headlight = 0.35f; cd.lod = 0; cd.matrix = &m;
    int open = br_prog_car_open(car);
    cd.tint = open ? (br_prog_paint_open(paint) ? GXC(255, 255, 255) : GXC(120, 120, 140)) : GXC(14, 16, 40);
    br_cars_draw_ex(&cd);
    (void)id;
    pg3d_end(r);
}

/* ---------------------------------------------------------------------------------------------- the 2D layer */
void menu_car_render(SDL_Renderer *r)
{
    const BR_Flow *f = br_flowp();
    const BR_SaveData *s = br_sd();
    float a = gx_smooth(fminf(f->t / 0.35f, 1.0f));
    int car = list[idx], open = br_prog_car_open(car);
    const BR_CarDef *cd = br_cardef(car);
    gx_rect_gradh(r, 0, 100, 400, 320, GXA(2, 4, 20, 215), GXA(2, 4, 20, 0));
    gx_rect_grad(r, 0, 380, PG_W, 160, GXA(2, 4, 20, 0), GXA(2, 4, 20, 190));
    /* name and class */
    gx_text(r, 60, 122, 50, open ? GX_WHITE : GXC(200, 206, 235), open ? GXC(150, 200, 255) : GX_GREY, GXT_LEFT, cd->name);
    gx_slab(r, 60, 184, 130, 26, 12.0f, cd->cls == 2 ? GX_RED : cd->cls == 1 ? GX_ORANGE : GX_CYAN_D, cd->cls == 2 ? GXC(130, 20, 30) : cd->cls == 1 ? GXC(180, 70, 20) : GXC(20, 70, 130));
    gx_text(r, 125, 190, 14, GX_WHITE, GX_WHITE, GXT_CENTER | GXT_NOSHADOW, br_class_title(cd->cls));
    /* stats */
    {   /* the real numbers of the car's class (br_handling): every car of a class drives the same; bars are scaled to the best class */
        static const char *lab[5] = { "TOP SPEED", "BOOST", "ACCEL", "GRIP", "STEER" };
        BR_ClassStats cs[3]; const BR_Handling *hd[3];
        float mx[5] = { 0, 0, 0, 0, 0 };
        for (int c = 0; c < 3; c++) {
            br_class_stats(c, &cs[c]); hd[c] = br_handling(c);
            float vv[5] = { cs[c].top_kmh, cs[c].boost_kmh, cs[c].accel, cs[c].grip, hd[c]->steer_low };
            for (int i = 0; i < 5; i++) if (vv[i] > mx[i]) mx[i] = vv[i];
        }
        int c = cd->cls < 0 || cd->cls > 2 ? 0 : cd->cls;
        float v[5] = { cs[c].top_kmh, cs[c].boost_kmh, cs[c].accel, cs[c].grip, hd[c]->steer_low };
        for (int i = 0; i < 5; i++) {
            float y = 226 + (float)i * 28;
            gx_text(r, 60, y, 12, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, lab[i]);
            gx_bar_stat(r, 160, y - 1, 150, open ? v[i] / (mx[i] > 0 ? mx[i] : 1.0f) : 0.0f, i == 0 ? GX_ORANGE : i == 1 ? GX_GOLD : i == 2 ? GX_GREEN : i == 3 ? GX_CYAN : GXC(190, 120, 255));
            if (open && i < 2) { char nb[24]; snprintf(nb, sizeof nb, "%d", (int)(v[i] + 0.5f)); gx_text(r, 322, y, 11, GX_WHITE, GXC(200, 215, 255), GXT_LEFT | GXT_NOSHADOW, nb); }
        }
    }
    /* the condition for a locked car */
    if (!open) {
        gx_lock(r, 78, 392, 34, GX_GOLD);
        gx_text(r, 104, 372, 14, GX_GOLD, GX_ORANGE, GXT_LEFT | GXT_NOSHADOW, "UNLOCK");
        gx_text(r, 104, 392, 16, GX_WHITE, GXC(200, 215, 255), GXT_LEFT | GXT_NOSHADOW, cd->how);
    }
    /* paints */
    for (int p = 0; p < 4; p++) {
        float cx = 760 + (float)p * 44, cy = 160;
        int po = br_prog_paint_open(p);
        if (p == paint) gx_ring(r, cx, cy, 20, 3.0f, GX_GOLD);
        gx_circle(r, cx, cy, 15, po ? SWATCH[p] : GXC(60, 64, 90), po ? GXC(SWATCH[p].r / 2, SWATCH[p].g / 2, SWATCH[p].b / 2) : GXC(30, 32, 50));
        if (!po) gx_lock(r, cx, cy, 14, GX_GREY);
    }
    gx_text(r, 760 + 66, 190, 12, GX_LAV, GX_LAV, GXT_CENTER | GXT_NOSHADOW, "PAINT");
    if (!br_prog_paint_open(paint)) gx_text(r, 826, 212, 11, GX_GOLD, GX_GOLD, GXT_CENTER | GXT_NOSHADOW, PAINT_HOW[paint & 3]);
    /* the car chips */
    float cw = 104, gap = 8, total = (float)nlist * cw + (float)(nlist - 1) * gap, x0 = PG_W * 0.5f - total * 0.5f;
    for (int i = 0; i < nlist; i++) {
        int c = list[i], op = br_prog_car_open(c), sel = i == idx;
        float x = x0 + (float)i * (cw + gap), y = 420;
        if (sel) gx_slab(r, x - 4, y - 4, cw + 8, 46, 12.0f, GX_GOLD, GX_ORANGE);
        gx_slab(r, x, y, cw, 38, 12.0f, sel ? GXC(44, 56, 140) : GXA(20, 26, 76, 230), sel ? GXC(16, 20, 70) : GXA(8, 10, 34, 230));
        gx_text(r, x + (op ? cw * 0.5f : cw * 0.5f + 8), y + 11, 16, op ? GX_WHITE : GX_GREY, op ? GXC(190, 210, 255) : GX_GREY, GXT_CENTER | GXT_NOSHADOW, br_cardef(c)->name);
        if (!op) gx_lock(r, x + 18, y + 19, 14, GX_GREY);
        if (c == s->sel_car) gx_check(r, x + cw - 16, y + 8, 10, GX_GREEN);
    }
    if (msg_t > 0) {
        float al = fminf(msg_t / 0.4f, 1.0f), w = gx_text_w(16, msg) + 50;
        gx_slab(r, PG_W * 0.5f - w * 0.5f, 388, w, 34, 12.0f, GXA(150, 30, 40, (uint8_t)(235 * al)), GXA(70, 10, 18, (uint8_t)(235 * al)));
        gx_text(r, PG_W * 0.5f, 396, 16, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(255, 200, 190, (uint8_t)(255 * al)), GXT_CENTER | GXT_NOSHADOW, msg);
    }
    gx_frame(r, "GARAGE", pick ? "CHOOSE YOUR CAR" : "YOUR CARS", a);
    float px = 420, cy = 514;
    px = gx_prompt(r, px, cy, GXB_STICK, "CAR AND PAINT") + 14;
    px = gx_prompt(r, px, cy, GXB_A, pick ? "RACE" : "USE") + 14;
    gx_prompt(r, px, cy, GXB_B, "BACK");
}

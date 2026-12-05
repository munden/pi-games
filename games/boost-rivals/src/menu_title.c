/* menu_title.c - T7: the "connect a controller" picture (with what the SDK found, USB and Bluetooth) and the title screen (logo over a live attract flyby of the coast track). */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

static float clampf_(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static PG_Color mixc_(PG_Color a, PG_Color b, float t)
{
    return (PG_Color){ (uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t), 255 };
}

/* ================================================================================================ no controller */
static void arc(SDL_Renderer *r, float cx, float cy, float rad, float a0, float a1, float w, PG_Color c)
{
    const int N = 14;
    for (int i = 0; i < N; i++) {
        float t0 = a0 + (a1 - a0) * (float)i / (float)N, t1 = a0 + (a1 - a0) * (float)(i + 1) / (float)N;
        gx_line(r, cx + cosf(t0) * rad, cy + sinf(t0) * rad, cx + cosf(t1) * rad, cy + sinf(t1) * rad, w, c);
    }
}

static void draw_pad(SDL_Renderer *r, float cx, float cy, float k, float t)
{
    float pulse = 0.5f + 0.5f * sinf(t * 2.4f);
    PG_Color body_t = GXC(96, 106, 156), edge = GXC(170, 184, 230);
    gx_glow(r, cx, cy, 250.0f * k, GXA(70, 150, 255, (uint8_t)(50 + 30 * pulse)));
    gx_circle(r, cx, cy + 118.0f * k, 130.0f * k, GXA(0, 0, 0, 90), GXA(0, 0, 0, 0));
    PG_Color mid = GXC(52, 58, 102);
    for (int s = -1; s <= 1; s += 2) {                           /* triggers and bumpers sit behind the body */
        float x = cx + (float)s * 100.0f * k;
        gx_slab(r, x - 42.0f * k, cy - 96.0f * k, 84.0f * k, 30.0f * k, (float)s * 6.0f * k, GXC(120, 130, 180), GXC(70, 78, 124));
        float glow = s > 0 ? pulse : 0.0f;
        gx_slab(r, x - 36.0f * k, cy - 122.0f * k, 72.0f * k, 32.0f * k, (float)s * 6.0f * k, mixc_(GXC(150, 160, 210), GX_GOLD, glow), mixc_(GXC(80, 88, 140), GX_ORANGE, glow));
    }
    for (int s = -1; s <= 1; s += 2) gx_circle(r, cx + (float)s * 114.0f * k, cy + 48.0f * k, 66.0f * k + 3.0f, edge, edge);
    {
        static const float P[16] = { -150, -62, -128, -82, 128, -82, 150, -62, 154, 30, 122, 58, -122, 58, -154, 30 };
        float o[16], f[16];
        for (int i = 0; i < 8; i++) { o[2 * i] = cx + P[2 * i] * k; o[2 * i + 1] = cy + P[2 * i + 1] * k; f[2 * i] = cx + P[2 * i] * 0.975f * k; f[2 * i + 1] = cy + (P[2 * i + 1] + (P[2 * i + 1] < 0 ? 3.0f : -3.0f)) * k; }
        gx_poly(r, o, 8, edge);
        for (int s2 = -1; s2 <= 1; s2 += 2) gx_circle(r, cx + (float)s2 * 114.0f * k, cy + 48.0f * k, 63.0f * k, mid, mid);
        gx_poly(r, f, 8, mixc_(body_t, mid, 0.35f));
        gx_slab(r, cx - 140.0f * k, cy - 76.0f * k, 280.0f * k, 60.0f * k, 0, GXA(255, 255, 255, 46), GXA(255, 255, 255, 0));
        gx_slab(r, cx - 140.0f * k, cy + 10.0f * k, 280.0f * k, 44.0f * k, 0, GXA(0, 0, 20, 0), GXA(0, 0, 20, 90));
    }
    gx_glow(r, cx - 84.0f * k, cy - 16.0f * k, (50.0f + 12.0f * pulse) * k, GXA(255, 150, 40, (uint8_t)(70 + 90 * pulse)));
    gx_circle(r, cx - 84.0f * k, cy - 16.0f * k, 30.0f * k, GXC(20, 22, 44), GXC(8, 10, 24));
    gx_circle(r, cx - 84.0f * k, cy - 16.0f * k, 21.0f * k, GXC(190, 198, 230), GXC(96, 104, 150));
    gx_circle(r, cx + 54.0f * k, cy + 36.0f * k, 26.0f * k, GXC(20, 22, 44), GXC(8, 10, 24));
    gx_circle(r, cx + 54.0f * k, cy + 36.0f * k, 18.0f * k, GXC(170, 178, 210), GXC(86, 94, 140));
    gx_rect(r, cx - 62.0f * k, cy + 28.0f * k, 44.0f * k, 14.0f * k, GXC(14, 16, 36));
    gx_rect(r, cx - 47.0f * k, cy + 13.0f * k, 14.0f * k, 44.0f * k, GXC(14, 16, 36));
    gx_glow(r, cx + 100.0f * k, cy + 2.0f * k, (30.0f + 6.0f * pulse) * k, GXA(80, 230, 130, (uint8_t)(60 + 90 * pulse)));
    gx_button(r, GXB_A, cx + 100.0f * k, cy + 2.0f * k, 30.0f * k);
    gx_button(r, GXB_B, cx + 124.0f * k, cy - 22.0f * k, 30.0f * k);
    gx_button(r, GXB_X, cx + 76.0f * k, cy - 22.0f * k, 30.0f * k);
    gx_button(r, GXB_Y, cx + 100.0f * k, cy - 46.0f * k, 30.0f * k);
    /* the link: waves rising from the controller (a generic wireless symbol) */
    for (int i = 0; i < 3; i++) {
        float ph = fmodf(t * 0.9f - (float)i * 0.28f, 1.0f); if (ph < 0) ph += 1.0f;
        float a = 0.45f + 0.55f * (1.0f - ph);
        arc(r, cx, cy - 136.0f * k, (22.0f + (float)i * 22.0f) * k, -PI_F * 0.80f, -PI_F * 0.20f, 5.0f * k, GXA(70, 214, 255, (uint8_t)(255.0f * a)));
    }
    gx_circle(r, cx, cy - 136.0f * k, 6.0f * k, GX_WHITE, GX_CYAN);
}

void menu_nopad_render(SDL_Renderer *r, float t)
{
    const BR_Flow *f = br_flowp();
    int full = f->screen == SC_NOPAD;
    gx_rect_grad(r, 0, 0, PG_W, PG_H, GXA(10, 14, 44, full ? 255 : 225), GXA(2, 3, 14, full ? 255 : 245));
    gx_grid(r, 0.10f);
    draw_pad(r, PG_W * 0.5f, 214.0f, 1.0f, t);
    gx_text(r, PG_W * 0.5f, 356.0f, 34.0f, GXC(255, 255, 255), GXC(170, 200, 255), GXT_CENTER, "CONNECT A CONTROLLER");
    gx_rect_gradh(r, PG_W * 0.5f - 260.0f, 402.0f, 260.0f, 3, GXA(70, 214, 255, 0), GXA(70, 214, 255, 220));
    gx_rect_gradh(r, PG_W * 0.5f, 402.0f, 260.0f, 3, GXA(70, 214, 255, 220), GXA(70, 214, 255, 0));
    /* both ways work: a cable, or Bluetooth */
    {
        float cy = 438.0f, hh = 22.0f;
        float w1 = gx_text_w(16.0f, "USB CABLE"), w2 = gx_text_w(16.0f, "BLUETOOTH"), wor = gx_text_w(14.0f, "OR");
        float total = 52.0f + w1 + 30.0f + wor + 30.0f + 30.0f + w2;
        float x = PG_W * 0.5f - total * 0.5f;
        br_pad_icon_usb(r, x + 22.0f, cy, hh * 1.5f, GX_CYAN);
        gx_text(r, x + 52.0f, cy - 8.0f, 16.0f, GX_WHITE, GXC(190, 208, 255), GXT_NOSHADOW, "USB CABLE");
        gx_text(r, x + 52.0f + w1 + 30.0f, cy - 7.0f, 14.0f, GX_GREY, GX_GREY, GXT_NOSHADOW, "OR");
        float bx = x + 52.0f + w1 + 30.0f + wor + 30.0f;
        br_pad_icon_bt(r, bx + 10.0f, cy, hh * 1.4f, GX_CYAN);
        gx_text(r, bx + 30.0f, cy - 8.0f, 16.0f, GX_WHITE, GXC(190, 208, 255), GXT_NOSHADOW, "BLUETOOTH");
    }
    /* what the SDK found (or did not): the line that tells a parent where to look */
    const char *l1, *l2;
    int code = br_pad_diag_words(&l1, &l2);
    PG_Color c1 = code == 1 ? GXC(190, 208, 255) : GX_GOLD, c2 = code == 1 ? GX_CYAN : GX_ORANGE;
    gx_text(r, PG_W * 0.5f, 470.0f, 17.0f, c1, c2, GXT_CENTER | GXT_NOSHADOW, l1);
    if (l2[0]) gx_text(r, PG_W * 0.5f, 498.0f, 14.0f, GX_GREY, GX_GREY, GXT_CENTER | GXT_NOSHADOW, l2);
}

/* ================================================================================================ title */
static int shot;
static float shot_t, eye_s, eye_side;

void menu_title_enter(void) { shot = 0; shot_t = 0; eye_s = 0; eye_side = 1; }

static void title_camera(void)
{
    const BR_Car *p = br_player();
    shot_t += PG_DT;
    switch (shot) {
    case 0: {                                                    /* a slow orbit behind and to the left */
        float k = shot_t;
        flow_cam_orbit(p, PI_F - 0.8f + k * 0.10f, 7.0f + k * 0.25f, 1.5f + 0.1f * k, 54.0f, 1.0f);
        if (shot_t > 6.5f) { shot = 1; shot_t = 0; eye_s = 0; }
        break;
    }
    case 1: {                                                    /* a trackside camera ahead of the car: it flies past */
        if (eye_s == 0) { eye_s = br_track_wrap(p->s + 75.0f + 0.5f * p->speed); eye_side = 1.0f; }
        PG_V3 e = br_track_world(eye_s, 10.2f * eye_side); e.y += 1.2f;
        PG_V3 t = pg_v3(p->pos.x, p->pos.y + 0.9f, p->pos.z);
        br_camera_override(e, t, 46.0f - clampf_(shot_t * 1.5f, 0, 10.0f), 0.0f, 1.0f);
        float ahead = br_track_delta(p->s, eye_s);
        if (ahead < -10.0f || shot_t > 8.0f) { shot = 2; shot_t = 0; }
        break;
    }
    case 2: {                                                    /* low front three-quarter, then it swings round */
        flow_cam_orbit(p, 0.45f + shot_t * 0.16f, 6.2f, 0.9f, 50.0f, 1.0f);
        if (shot_t > 5.5f) { shot = 3; shot_t = 0; }
        break;
    }
    default: {                                                   /* high chase */
        flow_cam_orbit(p, PI_F + 0.25f * sinf(shot_t * 0.5f), 10.0f, 4.2f - 0.2f * shot_t, 58.0f, 1.0f);
        if (shot_t > 5.0f) { shot = 0; shot_t = 0; }
        break;
    }
    }
}

void menu_title_update(const BR_Nav *n)
{
    title_camera();
    if (n->a || n->start) {
        br_audio_sting(BR_STING_START);
        menu_map_enter();
        flow_goto(SC_MAP);
    }
}

void menu_title_render(SDL_Renderer *r)
{
    const BR_Flow *f = br_flowp();
    float t = f->t, a = gx_smooth(clampf_(t / 0.8f, 0, 1));
    gx_rect_grad(r, 0, 0, PG_W, 190, GXA(2, 4, 20, (uint8_t)(190 * a)), GXA(2, 4, 20, 0));
    gx_rect_grad(r, 0, 360, PG_W, 180, GXA(2, 4, 20, 0), GXA(2, 4, 20, (uint8_t)(215 * a)));
    float slide = 1.0f - gx_ease_out(clampf_(t / 0.9f, 0, 1));
    gx_logo(r, PG_W * 0.5f - 140.0f * slide, 150.0f, 1.0f, gx_clock());
    float br = 0.55f + 0.45f * sinf(gx_clock() * 3.2f);          /* breathes at about 0.5 Hz */
    float ty = 428.0f, tw = gx_text_w(30.0f, "PRESS START");
    gx_text(r, PG_W * 0.5f + 20.0f, ty, 30.0f, GXA(255, 255, 255, (uint8_t)(120 + 135 * br)), GXA(255, 214, 80, (uint8_t)(120 + 135 * br)), GXT_CENTER, "PRESS START");
    gx_button(r, GXB_START, PG_W * 0.5f + 20.0f - tw * 0.5f - 34.0f, ty + 15.0f, 34.0f);
    char b[64]; int med = br_tour_total_medals(NULL), total = 0;
    for (int i = 0; i < br_ev_count(); i++) if (br_ev_available(i)) total++;
    snprintf(b, sizeof b, "RANK %s    MEDALS %d / %d", br_prog_rank_name(br_prog_rank()), med, total);
    gx_text(r, PG_W * 0.5f - 60.0f, 500.0f, 15.0f, GXC(190, 208, 255), GXC(120, 150, 230), GXT_CENTER, b);
    br_pad_chip(r, PG_W - 24.0f, 490.0f, 300.0f, 2);               /* which pad is in use, how it is connected, how full it is */
}

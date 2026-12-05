/* hud.c - heads-up display (placeholder quality, T7 replaces it): speed, boost bar, lap and lap time, reward pop-ups,
 * pause overlay and the "connect a controller" screen.  Everything is drawn in BR_PH_OVERLAY with pg_text / pg_rect. */
#include "br.h"

#include <string.h>

#define NPOP 5
typedef struct { char text[16]; float t, amount; int reason; } Pop;
static Pop pops[NPOP];
static float speed_disp, bar_disp, chain_t, finish_t;
static float lap_flash, callout_t, callout_amt; static char callout[16];

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static void push_pop(int reason, float amount, const char *label)
{
    if (reason >= 0)
        for (int i = 0; i < NPOP; i++)                      /* the same reward keeps counting in its pop-up */
            if (pops[i].t > 0 && pops[i].reason == reason && pops[i].t > 0.5f) { pops[i].amount += amount; pops[i].t = 1.6f; return; }
    int slot = 0; float oldest = 1e9f;
    for (int i = 0; i < NPOP; i++) { if (pops[i].t <= 0) { slot = i; break; } if (pops[i].t < oldest) { oldest = pops[i].t; slot = i; } }
    strncpy(callout, label, sizeof callout - 1); callout[sizeof callout - 1] = 0; callout_t = 1.5f; callout_amt = amount;
    Pop *p = &pops[slot];
    p->t = 1.6f; p->amount = amount; p->reason = reason;
    strncpy(p->text, label, sizeof p->text - 1); p->text[sizeof p->text - 1] = 0;
}

int br_hud_init(void) { memset(pops, 0, sizeof pops); speed_disp = bar_disp = chain_t = finish_t = lap_flash = 0; return 0; }

void br_hud_update(void)
{
    const BR_Car *p = br_player();
    float dt = PG_DT;
    speed_disp += (br_car_kmh(p) - speed_disp) * (1.0f - expf(-12.0f * dt));
    bar_disp += (br_boost_frac(p) - bar_disp) * (1.0f - expf(-14.0f * dt));
    for (int i = 0; i < NPOP; i++) if (pops[i].t > 0) pops[i].t -= dt;
    if (chain_t > 0) chain_t -= dt;
    if (callout_t > 0) callout_t -= dt;
    if (lap_flash > 0) lap_flash -= dt;
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->a != BR_PLAYER) continue;
        if (e->kind == EV_REWARD) push_pop(e->b, e->value, br_reward_name(e->b));
        else if (e->kind == EV_CHAIN) { chain_t = 1.8f; }
        else if (e->kind == EV_LAP) lap_flash = 3.0f;
        else if (e->kind == EV_FINISH) { finish_t = 1.0f; lap_flash = 3.0f; }
    }
}

static void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s)
{
    pg_text(r, cx - (float)pg_text_width_px(s, scale) * 0.5f, y, scale, c, "%s", s);
}
static void text_shadow(SDL_Renderer *r, float x, float y, int scale, PG_Color c, const char *s)
{
    pg_text(r, x + (float)scale, y + (float)scale, scale, pg_rgba(0, 0, 0, 170), "%s", s);
    pg_text(r, x, y, scale, c, "%s", s);
}
static void text_shadow_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s)
{
    text_shadow(r, cx - (float)pg_text_width_px(s, scale) * 0.5f, y, scale, c, s);
}

static void draw_pad_picture(SDL_Renderer *r)
{
    float cx = PG_W * 0.5f, cy = 186.0f;
    float pulse = 0.5f + 0.5f * sinf(pg_time() * 2.6f);                /* slow, never a strobe */
    PG_Color body = pg_rgb(58, 62, 78), edge = pg_rgb(96, 104, 130), dark = pg_rgb(30, 33, 44);
    /* triggers and bumpers */
    pg_rect(r, cx - 112, cy - 78, 70, 20, 0, edge); pg_rect(r, cx + 112, cy - 78, 70, 20, 0, edge);
    pg_rect(r, cx - 112, cy - 106, 56, 30, 0, pg_rgb(80, 88, 112)); pg_rect(r, cx + 112, cy - 106, 56, 30, 0, pg_rgb(80, 88, 112));
    /* grips and body */
    pg_disc(r, cx - 138, cy + 40, 66, edge); pg_disc(r, cx + 138, cy + 40, 66, edge);
    pg_disc(r, cx - 138, cy + 40, 62, body); pg_disc(r, cx + 138, cy + 40, 62, body);
    pg_rect(r, cx, cy - 8, 300, 150, 0, edge); pg_rect(r, cx, cy - 8, 292, 142, 0, body);
    pg_disc(r, cx - 146, cy - 8, 71, body); pg_disc(r, cx + 146, cy - 8, 71, body);
    /* left stick glows: this is what steers */
    pg_glow(r, cx - 92, cy - 16, 52.0f + 10.0f * pulse, pg_rgba(255, 150, 40, (uint8_t)(70 + 90 * pulse)));
    pg_disc(r, cx - 92, cy - 16, 31, dark); pg_disc(r, cx - 92, cy - 16, 22, pg_rgb(120, 126, 150));
    /* right stick */
    pg_disc(r, cx + 58, cy + 36, 28, dark); pg_disc(r, cx + 58, cy + 36, 20, pg_rgb(120, 126, 150));
    /* d-pad */
    pg_rect(r, cx - 50, cy + 36, 46, 14, 0, dark); pg_rect(r, cx - 50, cy + 36, 14, 46, 0, dark);
    /* face buttons, A glows (boost) */
    pg_glow(r, cx + 112, cy + 2, 30.0f + 6.0f * pulse, pg_rgba(80, 220, 120, (uint8_t)(60 + 90 * pulse)));
    pg_disc(r, cx + 112, cy + 2, 14, pg_rgb(70, 190, 100));
    pg_disc(r, cx + 136, cy - 22, 12, pg_rgb(210, 70, 70)); pg_disc(r, cx + 88, cy - 22, 12, pg_rgb(70, 120, 220));
    pg_disc(r, cx + 112, cy - 46, 12, pg_rgb(230, 190, 60));
    /* the right trigger glows too (throttle) */
    pg_glow(r, cx + 112, cy - 106, 38.0f, pg_rgba(255, 230, 120, (uint8_t)(50 + 70 * pulse)));
}

static void draw_nopad(SDL_Renderer *r)
{
    pg_rect(r, PG_W * 0.5f, 150.0f, PG_W, 300.0f, 0, pg_rgba(8, 10, 24, 150));
    draw_pad_picture(r);
    text_c(r, PG_W * 0.5f, 20, 4, pg_rgb(255, 255, 255), "CONNECT A CONTROLLER");
    text_c(r, PG_W * 0.5f, 430, 2, pg_rgb(200, 210, 235), "LEFT STICK STEER   RT GAS   LT BRAKE   A BOOST");
    text_c(r, PG_W * 0.5f, 454, 2, pg_rgb(200, 210, 235), "TAP BRAKE IN A BEND TO DRIFT   X LOOK BACK   START PAUSE");
}

static void draw_pause(SDL_Renderer *r)
{
    pg_rect(r, PG_W * 0.5f, PG_H * 0.5f, PG_W, PG_H, 0, pg_rgba(6, 8, 20, 170));
    pg_rect(r, PG_W * 0.5f - 22, 230, 18, 64, 0, pg_rgb(255, 255, 255));
    pg_rect(r, PG_W * 0.5f + 22, 230, 18, 64, 0, pg_rgb(255, 255, 255));
    text_c(r, PG_W * 0.5f, 290, 5, pg_rgb(255, 255, 255), "PAUSED");
    text_c(r, PG_W * 0.5f, 340, 2, pg_rgb(200, 210, 235), "PRESS START TO DRIVE");
}

static void fmt_time(char *buf, size_t n, float t)
{
    int m = (int)(t / 60.0f); float s = t - (float)m * 60.0f;
    snprintf(buf, n, "%d:%04.1f", m, s);
}

void br_hud_render(SDL_Renderer *r, int phase)
{
    if (phase != BR_PH_OVERLAY) return;
    const BR_Game *g = br_game();
    const BR_Car *p = br_player();
    char buf[64];

    if (br_crash_hud_hidden()) {                                           /* shots and cutaways: the letterbox, banner and popup are crash.c's */
        if (g->mode == BR_MODE_NOPAD) draw_nopad(r);
        else if (g->mode == BR_MODE_PAUSED) draw_pause(r);
        return;
    }

    /* speed, bottom right */
    snprintf(buf, sizeof buf, "%d", (int)(speed_disp + 0.5f));
    int sc = 7;
    int w = pg_text_width_px(buf, sc);
    PG_Color sc_col = (p->flags & BR_CF_BOOSTING) ? pg_rgb(150, 215, 255) : pg_rgb(255, 255, 255);
    text_shadow(r, 900.0f - (float)w, 430.0f, sc, sc_col, buf);
    text_shadow(r, 900.0f - (float)pg_text_width_px("KM/H", 2), 486.0f, 2, pg_rgb(255, 190, 70), "KM/H");

    /* boost bar, bottom left: the painted four-cell frame at 2x.  Fill = units / 4; cells above the bar's current capacity are shaded. */
    {
        const float sc2 = 2.0f, fw = 200.0f * sc2, fh = 28.0f * sc2, fx = 40.0f, fy = 482.0f;
        float cap = clampf(p->boost_cap, 1.0f, (float)BR_BAR_MAX_UNITS);
        int boosting = (p->flags & BR_CF_BOOSTING) != 0;
        br_art_draw(r, BRA_BOOST_FRAME, fx, fy, fw, fh, pg_rgb(255, 255, 255));
        float fill = clampf(bar_disp * cap / (float)BR_BAR_MAX_UNITS, 0, 1);
        PG_Color fc = boosting ? pg_rgb(255, 255, 255) : (bar_disp > 0.98f ? pg_rgb(255, 236, 150) : pg_rgb(210, 230, 255));
        if (fill > 0.002f) br_art_draw_frac(r, BRA_BOOST_FILL, fx + 4.0f * sc2, fy + 5.0f * sc2, 192.0f * sc2, 18.0f * sc2, fill, fc);
        if (cap < (float)BR_BAR_MAX_UNITS - 0.01f) {
            float x0 = fx + (4.0f + 192.0f * cap / (float)BR_BAR_MAX_UNITS) * sc2, x1 = fx + 196.0f * sc2;
            pg_rect(r, 0.5f * (x0 + x1), fy + 14.0f * sc2, x1 - x0, 18.0f * sc2, 0, pg_rgba(8, 10, 20, 150));
        }
        if (chain_t > 0) text_shadow(r, fx + fw + 14.0f, fy + 6.0f, 2, pg_rgb(255, 214, 70), "CHAIN");
    }
    /* race position, top left of centre (the top corners belong to the parent gate / exit) */
    {
        int place = br_race_place(BR_PLAYER), cnt = br_race_count();
        if (place > 0 && cnt > 0) {
            snprintf(buf, sizeof buf, "%d/%d", place, cnt);
            br_art_draw(r, BRA_PLATE_POS, 112.0f, 20.0f, 144.0f, 60.0f, pg_rgb(255, 255, 255));
            br_art_text(r, 184.0f - br_art_text_width(30.0f, buf) * 0.5f, 35.0f, 30.0f, pg_rgb(255, 255, 255), buf);
        }
    }

    /* lap and lap time, top right (clear of the corner, which the SDK's parent gate owns) */
    int lap = p->lap > g->laps_total ? g->laps_total : p->lap;
    snprintf(buf, sizeof buf, "LAP %d/%d", lap, g->laps_total);
    text_shadow(r, 860.0f - (float)pg_text_width_px(buf, 3), 22.0f, 3, pg_rgb(255, 255, 255), buf);
    fmt_time(buf, sizeof buf, p->lap_time);
    text_shadow(r, 860.0f - (float)pg_text_width_px(buf, 3), 52.0f, 3, pg_rgb(255, 210, 120), buf);
    if (lap_flash > 0 && !g->finished) text_shadow(r, 860.0f - (float)pg_text_width_px("LAP DONE", 2), 82.0f, 2, pg_rgb(150, 255, 170), "LAP DONE");
    if (g->finished) {
        fmt_time(buf, sizeof buf, g->race_time);
        text_shadow_c(r, PG_W * 0.5f, 110.0f, 5, pg_rgb(255, 214, 70), "FINISH");
        text_shadow_c(r, PG_W * 0.5f, 160.0f, 3, pg_rgb(255, 255, 255), buf);
    }

    /* active rewards: small words just above the bar; one big callout upper centre for 1.5 s */
    int row = 0;
    for (int i = 0; i < NPOP; i++) {
        const Pop *q = &pops[i];
        if (q->t <= 0) continue;
        float a = clampf(q->t / 0.5f, 0, 1);
        snprintf(buf, sizeof buf, "%.12s +%d%%", q->text, (int)(q->amount * 100.0f + 0.5f));
        PG_Color c = pg_rgba(120, 235, 255, (uint8_t)(255.0f * a));
        if (q->reason == BR_RW_DRIFT) c = pg_rgba(255, 170, 60, (uint8_t)(255.0f * a));
        else if (q->reason == BR_RW_ONCOMING) c = pg_rgba(255, 90, 90, (uint8_t)(255.0f * a));
        pg_text(r, 42, 466.0f - 20.0f * (float)row + 2, 2, pg_rgba(0, 0, 0, (uint8_t)(150.0f * a)), "%s", buf);
        pg_text(r, 40, 466.0f - 20.0f * (float)row, 2, c, "%s", buf);
        row++;
    }
    if (callout_t > 0) {
        float a = clampf(callout_t / 0.4f, 0, 1), pop = 1.0f + 0.25f * clampf((callout_t - 1.3f) / 0.2f, 0, 1);
        int sc = pop > 1.1f ? 6 : 5;
        snprintf(buf, sizeof buf, "%s", callout);
        float w = (float)pg_text_width_px(buf, sc);
        pg_text(r, PG_W * 0.5f - w * 0.5f + 4, 104.0f + 4, sc, pg_rgba(0, 0, 0, (uint8_t)(160.0f * a)), "%s", buf);
        pg_text(r, PG_W * 0.5f - w * 0.5f, 104.0f, sc, pg_rgba(255, 236, 140, (uint8_t)(255.0f * a)), "%s", buf);
        (void)callout_amt;
    }

    if (g->mode == BR_MODE_NOPAD) draw_nopad(r);
    else if (g->mode == BR_MODE_PAUSED) draw_pause(r);
}
void br_hud_shutdown(void) {}

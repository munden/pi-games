/* hud.c - T7: the in-race heads-up display for every event mode.  Own italic display font and slanted panels (hud_gfx.c), drawn in the 2D
 * overlay.  Layout keeps both top corners (96 px) free for the parent gate:
 *   top left of centre : position plate (4/6), rival gap tags below it
 *   top right of centre: lap plate with the running lap time (rampage: the 3:00 clock, hot lap: the big timer)
 *   bottom left        : the flame boost bar with its unit multiplier, ongoing risk labels with stars above it
 *   bottom right       : speed
 *   centre             : READY / GO / FINAL LAP / award pop-ups (stars and points), eliminated notices
 * State is gathered from the event list once per simulation tick in br_hud_update(); nothing is allocated while playing. */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define NAW 4
typedef struct { int type, stars, pts; float t; } Award;
typedef struct { char who[16]; float secs; float t; int ahead; } GapTag;

static Award aw[NAW];
static GapTag gap_ahead, gap_behind;
static char cue_text[24]; static float cue_t, cue_max;
static char note_text[40]; static float note_t;
static float lap_split_t, lap_split_time; static int lap_split_no, lap_split_best;
static float speed_disp, bar_disp, place_pop, final_t;
static int last_place, medal_seen, banner_medal; static float banner_t;
static float hint_t;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void hud_race_reset(void)
{
    hud_route_reset();
    memset(aw, 0, sizeof aw); memset(&gap_ahead, 0, sizeof gap_ahead); memset(&gap_behind, 0, sizeof gap_behind);
    cue_t = 0; note_t = 0; lap_split_t = 0; place_pop = 0; final_t = 0; last_place = 0; medal_seen = 0; banner_medal = 0; banner_t = 0; hint_t = 0;
    speed_disp = br_car_kmh(br_player()); bar_disp = br_boost_frac(br_player());
}

void hud_cue(const char *text, float seconds)
{
    snprintf(cue_text, sizeof cue_text, "%s", text); cue_t = cue_max = seconds;
}

void hud_notice_eliminated(int car, int left)
{
    snprintf(note_text, sizeof note_text, "%s OUT   %d LEFT", flow_driver_name(car), left);
    note_t = 3.2f;
}

int br_hud_init(void) { hud_race_reset(); return 0; }
void br_hud_shutdown(void) {}

static const char *award_name(int type)
{
    return br_risk_name(type);
}

void br_hud_update(void)
{
    const BR_Game *g = br_game();
    const BR_Car *p = br_player();
    float dt = g->mode == BR_MODE_DRIVE ? PG_DT : 0.0f;
    speed_disp += (br_car_kmh(p) - speed_disp) * (1.0f - expf(-12.0f * PG_DT));
    bar_disp += (br_boost_frac(p) - bar_disp) * (1.0f - expf(-14.0f * PG_DT));
    for (int i = 0; i < NAW; i++) if (aw[i].t > 0) aw[i].t -= dt;
    if (cue_t > 0) cue_t -= PG_DT;
    if (note_t > 0) note_t -= dt;
    if (lap_split_t > 0) lap_split_t -= dt;
    hud_route_update();
if (gap_ahead.t > 0) gap_ahead.t -= dt;
    if (gap_behind.t > 0) gap_behind.t -= dt;
    if (place_pop > 0) place_pop -= dt;
    if (banner_t > 0) banner_t -= dt;
    if (final_t > 0) final_t -= dt;
    if (br_flow_race_active() && g->mode == BR_MODE_DRIVE && !br_sd()->boost_hint_seen) hint_t += dt; else if (br_sd()->boost_hint_seen) hint_t = 0;
    int pl = br_race_place(BR_PLAYER);
    if (pl != last_place) { if (last_place && pl && pl < last_place) place_pop = 1.2f; last_place = pl; }
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        switch (e->kind) {
        case EV_RISK_AWARD:
            if (e->a != BR_PLAYER) break;
            {
                int slot = 0; float oldest = 1e9f;
                for (int k = 0; k < NAW; k++) { if (aw[k].t <= 0) { slot = k; break; } if (aw[k].t < oldest) { oldest = aw[k].t; slot = k; } }
                aw[slot].type = BR_RISK_B_TYPE(e->b); aw[slot].stars = BR_RISK_B_STARS(e->b); aw[slot].pts = (int)e->value; aw[slot].t = 2.1f;
            }
            break;
        case EV_GAP:
            if (e->a != BR_PLAYER) break;
            {
                GapTag *t = e->value > 0 ? &gap_ahead : &gap_behind;
                { const char *nm = br_ai_name(e->b); snprintf(t->who, sizeof t->who, "%s", nm && nm[0] ? nm : flow_driver_name(e->b)); } t->secs = fabsf(e->value); t->t = 4.0f; t->ahead = e->value > 0;
            }
            break;
        case EV_LAP:
            if (e->a != BR_PLAYER) break;
            lap_split_no = p->lap - 1; lap_split_time = e->value; lap_split_t = 3.6f;
            lap_split_best = br_stats(BR_PLAYER)->best_lap > 0 && e->value <= br_stats(BR_PLAYER)->best_lap + 0.001f;
            if (p->lap == br_race_lap_count() && br_race_lap_count() > 1) { final_t = 4.0f; hud_cue("FINAL LAP", 1.8f); }
            break;
        default: break;
        }
    }
}
void br_hud_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }

/* ================================================================================================ pieces */
static void plate(SDL_Renderer *r, float x, float y, float w, float h, PG_Color accent)
{
    gx_slab(r, x - 2, y - 2, w + 4, h + 4, 14.0f, GXA(0, 0, 0, 120), GXA(0, 0, 0, 120));
    gx_slab(r, x, y, w, h, 14.0f, GXA(34, 44, 110, 235), GXA(8, 10, 34, 235));
    gx_slab(r, x, y, w, 3.0f, 14.0f, accent, accent);
    gx_slab(r, x, y + h - 3, w, 3.0f, 14.0f, GXA(0, 0, 0, 160), GXA(0, 0, 0, 160));
}

static void draw_position(SDL_Renderer *r, const BR_EventDef *e)
{
    int place = br_race_place(BR_PLAYER), cnt = br_race_count();
    if (place <= 0) return;
    float x = 116, y = 16, pop = clampf(place_pop, 0, 1);
    PG_Color accent = place == 1 ? GX_GOLD : place_pop > 0 ? GX_GREEN : GX_CYAN;
    plate(r, x, y, 168, 66, accent);
    char b[16];
    snprintf(b, sizeof b, "%d", place);
    float hh = 46.0f + 8.0f * pop;
    float w = gx_text(r, x + 30, y + 10 - 4 * pop, hh, GX_WHITE, place == 1 ? GX_GOLD : GXC(150, 200, 255), GXT_LEFT, b);
    snprintf(b, sizeof b, "/%d", cnt);
    gx_text(r, x + 30 + w + 6, y + 30, 22, GXC(190, 208, 255), GXC(110, 140, 220), GXT_LEFT, b);
    if (e->mode == EM_ELIM) {
        gx_textf(r, x + 30, y + 74, 14, GX_LAV, GX_LAV, GXT_NOSHADOW, "%d LEFT", cnt);
    }
    /* rival gap tags under the plate */
    float ty = y + 72 + (e->mode == EM_ELIM ? 20 : 0);
    const GapTag *tags[2] = { &gap_ahead, &gap_behind };
    for (int i = 0; i < 2; i++) {
        const GapTag *t = tags[i];
        if (t->t <= 0) continue;
        float a = clampf(t->t / 0.5f, 0, 1);
        PG_Color c = t->ahead ? GXC(255, 130, 90) : GXC(110, 220, 255);
        gx_slab(r, x, ty, 190, 24, 10.0f, GXA(8, 10, 34, (uint8_t)(200 * a)), GXA(8, 10, 34, (uint8_t)(200 * a)));
        gx_slab(r, x, ty, 5, 24, 10.0f, GXA(c.r, c.g, c.b, (uint8_t)(255 * a)), GXA(c.r, c.g, c.b, (uint8_t)(255 * a)));
        gx_textf(r, x + 16, ty + 5, 14, GXA(255, 255, 255, (uint8_t)(255 * a)), GXA(c.r, c.g, c.b, (uint8_t)(255 * a)), GXT_NOSHADOW, "%s  %s%.1f", t->who, t->ahead ? "+" : "-", t->secs);
        ty += 28;
    }
}

static void draw_lap_plate(SDL_Renderer *r, const BR_EventDef *e)
{
    const BR_Car *p = br_player();
    float w = 236, x = 960 - 116 - w, y = 16;
    char b[32];
    int laps = br_race_lap_count();
    if (e->mode == EM_RAMPAGE) {
        float left = 180.0f - br_race_clock(); if (left < 0) left = 0;
        plate(r, x, y, w, 66, left < 20 ? GX_RED : GX_GOLD);
        gx_fmt_time(b, sizeof b, left, 0);
        gx_text(r, x + w - 24, y + 11, 44, GX_WHITE, left < 20 ? GXC(255, 150, 130) : GXC(255, 226, 140), GXT_RIGHT, b);
        gx_text(r, x + 28, y + 14, 14, GX_LAV, GX_LAV, GXT_NOSHADOW, "TIME");
        return;
    }
    if (e->mode == EM_HOTLAP) {
        plate(r, x - 20, y, w + 20, 84, GX_GOLD);
        gx_fmt_time(b, sizeof b, p->lap_time, 1);
        gx_text(r, x + w - 24, y + 10, 40, GX_WHITE, GXC(255, 226, 140), GXT_RIGHT, b);
        int ev = br_flowp()->ev, next = 1;
        for (int m = 3; m >= 1; m--) if (p->lap_time <= br_target_hotlap(ev, m)) { next = m; break; }
        float need = br_target_hotlap(ev, next);
        gx_fmt_time(b, sizeof b, need, 1);
        gx_medal(r, next, x + 6, y + 64, 22, 0.0f);
        gx_textf(r, x + 26, y + 58, 14, GX_LAV, GX_LAV, GXT_NOSHADOW, "%s", b);
        gx_textf(r, x + w - 24, y + 58, 14, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, "LAP %d/%d", p->lap > laps ? laps : p->lap, laps);
        return;
    }
    plate(r, x, y, w, 66, final_t > 0 ? GX_ORANGE : GX_CYAN);
    int lap = p->lap > laps ? laps : p->lap;
    gx_text(r, x + 26, y + 10, 14, GX_LAV, GX_LAV, GXT_NOSHADOW, "LAP");
    gx_textf(r, x + 26, y + 26, 30, GX_WHITE, GXC(150, 200, 255), GXT_LEFT, "%d/%d", lap, laps);
    gx_fmt_time(b, sizeof b, p->lap_time, 1);
    gx_text(r, x + w - 22, y + 22, 24, GXC(255, 240, 200), GXC(255, 200, 100), GXT_RIGHT, b);
    if (lap_split_t > 0) {
        float a = clampf(lap_split_t / 0.5f, 0, 1);
        gx_slab(r, x, y + 70, w, 24, 14.0f, GXA(8, 10, 34, (uint8_t)(210 * a)), GXA(8, 10, 34, (uint8_t)(210 * a)));
        gx_fmt_time(b, sizeof b, lap_split_time, 1);
        PG_Color c = lap_split_best ? GX_GREEN : GX_WHITE;
        gx_textf(r, x + 24, y + 75, 14, GXA(c.r, c.g, c.b, (uint8_t)(255 * a)), GXA(c.r, c.g, c.b, (uint8_t)(255 * a)), GXT_NOSHADOW, "LAP %d   %s%s", lap_split_no, b, lap_split_best ? "   BEST" : "");
    }
}

static void draw_rampage_counter(SDL_Renderer *r, const BR_EventDef *e)
{
    int w = br_race_wrecks(BR_PLAYER);
    float x = 116, y = 16;
    plate(r, x, y, 214, 66, GX_ORANGE);
    gx_text(r, x + 28, y + 10, 14, GX_LAV, GX_LAV, GXT_NOSHADOW, "WRECKS");
    char b[16]; snprintf(b, sizeof b, "%d", w);
    gx_text(r, x + 28, y + 26, 34, GX_WHITE, GXC(255, 190, 120), GXT_LEFT, b);
    /* medal targets as small pins: filled once reached */
    for (int m = 1; m <= 3; m++) {
        int need = br_target_rampage(e->cls, m), got = w >= need;
        float cx = x + 112 + (float)(m - 1) * 34;
        gx_medal(r, got ? m : 0, cx, y + 44, got ? 26 : 22, 0.0f);
        gx_textf(r, cx - 8, y + 54, 11, got ? GX_WHITE : GX_GREY, got ? GX_WHITE : GX_GREY, GXT_NOSHADOW, "%d", need);
    }
    int nv = br_race_next_wreck_value(BR_PLAYER);
    if (nv > 0) gx_textf(r, x + 24, y + 74, 14, GX_GOLD, GX_GOLD, GXT_NOSHADOW, "NEXT +%d", nv);
    int level = 0;
    for (int m = 3; m >= 1; m--) if (w >= br_target_rampage(e->cls, m)) { level = m; break; }
    if (level > medal_seen) { medal_seen = level; banner_medal = level; banner_t = 2.6f; br_audio_sting(level == 3 ? BR_STING_MEDAL_GOLD : level == 2 ? BR_STING_MEDAL_SILVER : BR_STING_MEDAL_BRONZE); }
}

static void draw_speed(SDL_Renderer *r)
{
    const BR_Car *p = br_player();
    char b[16]; snprintf(b, sizeof b, "%d", (int)(speed_disp + 0.5f));
    int boosting = (p->flags & BR_CF_BOOSTING) != 0;
    PG_Color t = boosting ? GX_WHITE : GX_WHITE, bt = boosting ? GXC(120, 220, 255) : GXC(190, 208, 255);
    gx_text(r, 904, 428, 58, t, bt, GXT_RIGHT, b);
    gx_text(r, 904, 492, 14, GX_ORANGE, GX_GOLD, GXT_RIGHT, "KM/H");
}

static void draw_boost(SDL_Renderer *r)
{
    const BR_Car *p = br_player();
    float cap = clampf(p->boost_cap, 1.0f, BR_BAR_MAX_UNITS);
    float units = clampf(bar_disp * cap, 0, BR_BAR_MAX_UNITS);
    int boosting = (p->flags & BR_CF_BOOSTING) != 0;
    const float x = 56, y = 478, w = 320, h = 22, slant = 12;
    /* the socket */
    gx_slab(r, x - 4, y - 4, w + 8, h + 8, slant, GXA(0, 0, 0, 150), GXA(0, 0, 0, 150));
    gx_slab(r, x, y, w, h, slant, GXC(24, 30, 74), GXC(8, 10, 30));
    /* capacity that is not unlocked yet (the bar grows with wrecks): hatched */
    if (cap < BR_BAR_MAX_UNITS - 0.01f) {
        float cx = x + w * cap / BR_BAR_MAX_UNITS;
        gx_slab(r, cx, y, x + w - cx, h, slant, GXA(60, 60, 80, 180), GXA(30, 30, 44, 180));
    }
    gx_flame_bar(r, x + 3, y + 3, (w - 6) * 1.0f, h - 6, units / BR_BAR_MAX_UNITS, boosting ? 1.0f : 0.0f);
    /* unit dividers */
    for (int i = 1; i < 4; i++) {
        float dx = x + w * (float)i / 4.0f + slant * 0.5f * (1.0f - 2.0f * 0.5f);
        gx_line(r, dx + slant * 0.5f, y + 1, dx - slant * 0.5f, y + h - 1, 2.0f, GXA(0, 0, 0, 200));
    }
    gx_slab_edge(r, x, y, w, h, slant, 2.0f, boosting ? GXC(255, 240, 180) : GXC(150, 170, 230));
    /* the unit multiplier (how long the bar is right now) and a gleam when full */
    char b[8]; snprintf(b, sizeof b, "x%d", (int)(cap + 0.5f));
    gx_slab(r, x - 40, y - 8, 46, 38, slant, GX_ORANGE, GXC(190, 60, 20));
    gx_text(r, x - 30, y - 1, 22, GX_WHITE, GXC(255, 230, 160), GXT_LEFT, b);
    if (units > cap - 0.02f && !boosting) gx_glow(r, x + w * cap / BR_BAR_MAX_UNITS - 4, y + h * 0.5f, 26.0f, GXA(255, 220, 120, 90));
    /* first-time hint: the A button pulses beside the bar once the bar has something in it */
    if (!br_sd()->boost_hint_seen && hint_t > 4.0f && units > 0.5f) {
        float pu = 0.5f + 0.5f * sinf(gx_clock() * 4.0f);
        gx_glow(r, x + w + 40, y + h * 0.5f, 30.0f + 6.0f * pu, GXA(80, 230, 130, (uint8_t)(70 + 80 * pu)));
        gx_button(r, GXB_A, x + w + 40, y + h * 0.5f, 34.0f);
        gx_text(r, x + w + 64, y + 3, 16, GX_WHITE, GX_GOLD, GXT_LEFT, "BOOST");
    }
}

static void draw_risks(SDL_Renderer *r)
{
    float y = 440;
    for (int k = 0; k < BR_RISK_COUNT; k++) {
        int st = br_risk_stars(BR_PLAYER, k);
        if (st <= 0) continue;
        float m = br_risk_metric(BR_PLAYER, k);
        PG_Color c = k == BR_RISK_DRIFT ? GX_ORANGE : k == BR_RISK_ONCOMING ? GX_RED : k == BR_RISK_AIR ? GX_CYAN : k == BR_RISK_NEAR_MISS ? GX_GREEN : GX_GOLD;
        gx_slab(r, 56, y, 250, 26, 10.0f, GXA(8, 10, 34, 205), GXA(8, 10, 34, 205));
        gx_slab(r, 56, y, 6, 26, 10.0f, c, c);
        gx_text(r, 76, y + 6, 15, GX_WHITE, c, GXT_NOSHADOW, br_risk_name(k));
        for (int s = 0; s < 3; s++) gx_star(r, 218 + (float)s * 20, y + 13, s < st ? 9.0f : 6.0f, s < st ? GX_GOLD : GXC(70, 76, 120));
        if (k == BR_RISK_DRIFT || k == BR_RISK_ONCOMING) gx_textf(r, 290, y + 6, 14, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, "%dM", (int)m);
        y -= 30;
        if (y < 340) break;
    }
}

static void draw_awards(SDL_Renderer *r)
{
    float y = 112;
    for (int i = 0; i < NAW; i++) {
        const Award *a = &aw[i];
        if (a->t <= 0) continue;
        float al = clampf(a->t / 0.4f, 0, 1), pop = 1.0f + 0.3f * clampf((a->t - 1.85f) / 0.25f, 0, 1);
        PG_Color c = a->type == BR_RISK_DRIFT ? GX_ORANGE : a->type == BR_RISK_ONCOMING ? GX_RED : a->type == BR_RISK_AIR ? GX_CYAN : GX_GOLD;
        float h = 24.0f * pop;
        const char *nm = award_name(a->type);
        char pts[16]; snprintf(pts, sizeof pts, "+%d", a->pts);
        float w1 = gx_text_w(h, nm), w2 = gx_text_w(h, pts), tot = w1 + 18 + w2 + (float)a->stars * 22;
        float x = PG_W * 0.5f - tot * 0.5f;
        gx_slab(r, x - 20, y - 6, tot + 40, h + 14, 12.0f, GXA(8, 10, 34, (uint8_t)(190 * al)), GXA(8, 10, 34, (uint8_t)(190 * al)));
        gx_text(r, x, y, h, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(c.r, c.g, c.b, (uint8_t)(255 * al)), GXT_LEFT, nm);
        float sx = x + w1 + 14;
        for (int s = 0; s < a->stars; s++) gx_star(r, sx + 9 + (float)s * 22, y + h * 0.5f, 10.0f * pop, GXA(255, 214, 60, (uint8_t)(255 * al)));
        gx_text(r, x + tot - w2, y, h, GXA(255, 240, 160, (uint8_t)(255 * al)), GXA(255, 190, 60, (uint8_t)(255 * al)), GXT_LEFT, pts);
        y += h + 16;
    }
}

static void draw_cue(SDL_Renderer *r)
{
    if (cue_t > 0 && cue_text[0]) {
        float k = 1.0f - cue_t / (cue_max > 0 ? cue_max : 1);
        float a = clampf(cue_t / 0.3f, 0, 1) * clampf(k / 0.08f, 0, 1);
        float h = 74.0f * (1.0f + 0.35f * (1.0f - gx_ease_out(clampf(k / 0.18f, 0, 1))));
        PG_Color top = !strcmp(cue_text, "GO") ? GX_GREEN : !strcmp(cue_text, "ELIMINATED") ? GXC(255, 120, 110) : GX_WHITE;
        PG_Color bot = !strcmp(cue_text, "GO") ? GXC(30, 160, 80) : !strcmp(cue_text, "FINAL LAP") ? GX_ORANGE : GX_GOLD;
        gx_text(r, PG_W * 0.5f, 180, h, GXA(top.r, top.g, top.b, (uint8_t)(255 * a)), GXA(bot.r, bot.g, bot.b, (uint8_t)(255 * a)), GXT_CENTER, cue_text);
    }
    if (note_t > 0) {
        float a = clampf(note_t / 0.4f, 0, 1);
        float w = gx_text_w(24, note_text) + 60;
        gx_slab(r, PG_W * 0.5f - w * 0.5f, 270, w, 44, 14.0f, GXA(120, 20, 30, (uint8_t)(220 * a)), GXA(50, 8, 16, (uint8_t)(220 * a)));
        gx_text(r, PG_W * 0.5f, 280, 24, GXA(255, 255, 255, (uint8_t)(255 * a)), GXA(255, 190, 180, (uint8_t)(255 * a)), GXT_CENTER, note_text);
    }
    if (banner_t > 0) {
        float a = clampf(banner_t / 0.4f, 0, 1);
        static const char *nm[4] = { "", "BRONZE", "SILVER", "GOLD" };
        gx_medal(r, banner_medal, PG_W * 0.5f - 90, 250, 54, 0.5f);
        gx_text(r, PG_W * 0.5f - 50, 232, 40, GXA(255, 255, 255, (uint8_t)(255 * a)), GXA(255, 210, 90, (uint8_t)(255 * a)), GXT_LEFT, nm[banner_medal & 3]);
    }
}

static void draw_hot_targets(SDL_Renderer *r) { (void)r; }

void hud_draw_race(SDL_Renderer *r)
{
    if (br_crash_hud_hidden() || br_flow_lost_pad()) return;
    if (br_flow_screen() != SC_RACE) return;
    const BR_EventDef *e = br_ev(br_flowp()->ev);
    if (e->mode == EM_RAMPAGE) draw_rampage_counter(r, e); else draw_position(r, e);
    if (br_track_is_open() && e->mode != EM_RAMPAGE && e->mode != EM_HOTLAP) hud_draw_route_plate(r, plate); else draw_lap_plate(r, e);
    if (e->mode == EM_DUEL) {
        int rival = br_race_car_at(br_race_place(BR_PLAYER) == 1 ? 2 : 1);
        if (rival >= 0) gx_textf(r, 132, 92, 14, GX_LAV, GX_LAV, GXT_NOSHADOW, "VS %s", flow_driver_name(rival));
    }
    draw_speed(r);
    draw_boost(r);
    draw_risks(r);
    if (!br_crash_popup()->active) draw_awards(r);
    hud_draw_minimap(r);                                   /* after the pop-ups, so nothing the HUD shows can sit on top of the map */
    draw_cue(r);
    draw_hot_targets(r);
    if (br_car_kmh(br_player()) > 8.0f && (br_player()->flags & BR_CF_REVERSE)) {
        gx_slab(r, PG_W * 0.5f - 130, 330, 260, 44, 14.0f, GXA(150, 20, 30, 220), GXA(70, 8, 16, 220));
        gx_text(r, PG_W * 0.5f, 340, 24, GX_WHITE, GXC(255, 190, 180), GXT_CENTER, "WRONG WAY");
    }
}

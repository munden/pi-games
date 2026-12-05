/* menu_results.c - T7: the results screens after an event.  Pages: finish (placing, medal), points (counting up, wreck tally, records),
 * series standings, one page per unlocked car (3D turntable), class / region / milestone unlocks, career totals with the next thresholds,
 * and the end menu (Continue / Retry).  A moves on (or completes a count-up), holding A skips to the end menu.  An elimination shows the
 * fail page with Retry first. */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PK_FINISH, PK_POINTS, PK_STAND, PK_UCAR, PK_UCLASS, PK_UMISC, PK_CAREER, PK_END, PK_FAIL };
typedef struct { int kind, arg; } Page;
static Page pages[16];
static int np, cur, end_sel;
static float pt, hold_a, medal_t;
static int medal_played;

static const char *ordinal(int n)
{
    static char buf[4][8]; static int k;
    char *b = buf[k++ & 3];
    int m100 = n % 100;
    const char *sfx = (m100 >= 11 && m100 <= 13) ? "TH" : n % 10 == 1 ? "ST" : n % 10 == 2 ? "ND" : n % 10 == 3 ? "RD" : "TH";
    snprintf(b, 8, "%d%s", n, sfx);
    return b;
}

static void add(int kind, int arg) { if (np < 16) { pages[np].kind = kind; pages[np].arg = arg; np++; } }

static int series_mid(const BR_Result *R) { return R->mode == EM_SERIES && !R->series_final; }

void menu_results_enter(void)
{
    const BR_Result *R = &br_flowp()->res;
    np = 0; cur = 0; end_sel = 0; pt = 0; hold_a = 0; medal_t = 0; medal_played = 0;
    if (R->eliminated) { add(PK_FAIL, 0); }
    else {
        add(PK_FINISH, 0);
        if (R->pts_total > 0 && R->mode != EM_HOTLAP) add(PK_POINTS, 0); else if (R->mode == EM_HOTLAP) add(PK_POINTS, 1);
        if (R->mode == EM_SERIES) add(PK_STAND, 0);
        for (int c = 0; c < BR_NCARS; c++) if (R->new_cars & (1u << c)) add(PK_UCAR, c);
        if (R->new_class > 0) add(PK_UCLASS, R->new_class);
        if (R->new_ms || R->new_events > 0 || R->new_region >= 0 || R->new_locs) add(PK_UMISC, 0);
        if (!series_mid(R)) add(PK_CAREER, 0);
        add(PK_END, 0);
    }
    BR_Flow *f = br_flow_rw();
    f->page = 0; f->npages = np;
}

void menu_results_goto(const char *w)
{
    int want = -1;
    if (!strcmp(w, "points")) want = PK_POINTS; else if (!strcmp(w, "unlock")) want = PK_UCAR; else if (!strcmp(w, "class")) want = PK_UCLASS;
    else if (!strcmp(w, "end")) want = PK_END; else if (!strcmp(w, "standings")) want = PK_STAND; else if (!strcmp(w, "results") || !strcmp(w, "medal")) want = PK_FINISH;
    else if (!strcmp(w, "fail")) want = PK_FAIL; else if (!strcmp(w, "misc")) want = PK_UMISC;
    for (int i = 0; i < np; i++) if (pages[i].kind == want) { cur = i; pt = 0; break; }
    if (want == PK_CAREER) for (int i = 0; i < np; i++) if (pages[i].kind == PK_CAREER) { cur = i; pt = 0; }
}

static void enter_page(void)
{
    pt = 0; medal_t = 0; medal_played = 0;
    BR_Flow *f = br_flow_rw();
    f->page = cur;
    if (pages[cur].kind == PK_UCAR) { menu_garage_show(pages[cur].arg); f->scene = SCENE_GARAGE; br_audio_sting(BR_STING_UNLOCK); }
    else f->scene = SCENE_WORLD;
}

static float ready_time(const Page *p, const BR_Result *R)
{
    switch (p->kind) {
    case PK_POINTS: return 0.5f + 4 * 0.5f + 0.9f;
    case PK_FINISH: return R->medal > 0 ? 1.6f : 0.8f;
    case PK_CAREER: return 2.2f;
    default: return 0.7f;
    }
}

static void options(const BR_Result *R, const char *out[2])
{
    if (R->eliminated) { out[0] = "RETRY"; out[1] = "QUIT TO MAP"; }
    else if (series_mid(R)) { out[0] = "NEXT RACE"; out[1] = "RETRY RACE"; }
    else if (R->mode == EM_SERIES) { out[0] = "CONTINUE"; out[1] = "RETRY SERIES"; }
    else { out[0] = "CONTINUE"; out[1] = "RETRY"; }
}

static void do_option(const BR_Result *R, int sel)
{
    if (R->eliminated) { if (sel == 0) flow_retry(); else flow_quit_to_map(); return; }
    if (series_mid(R)) { if (sel == 0) flow_next_leg(); else flow_retry(); return; }
    if (R->mode == EM_SERIES) { if (sel == 0) flow_event_done(); else flow_restart_series(); return; }
    if (sel == 0) flow_event_done(); else flow_retry();
}

void menu_results_update(const BR_Nav *n)
{
    const BR_Result *R = &br_flowp()->res;
    BR_Flow *f = br_flow_rw();
    pt += PG_DT; medal_t += PG_DT;
    if (f->t < 0.02f) enter_page();
    /* the world behind turns slowly */
    flow_cam_orbit(br_player(), 3.14159f - 1.0f + gx_clock() * 0.12f, 7.4f, 1.7f, 54.0f, 1.0f);
    const Page *p = &pages[cur];
    if (n->a_held) hold_a += PG_DT; else hold_a = 0;
    if (hold_a > 0.9f && p->kind != PK_END && p->kind != PK_FAIL && !series_mid(R)) { for (int i = 0; i < np; i++) if (pages[i].kind == PK_END) { cur = i; enter_page(); hold_a = -10.0f; break; } return; }
    if (hold_a > 0.9f && series_mid(R) && p->kind != PK_END) { cur = np - 1; enter_page(); hold_a = -10.0f; return; }
    if (p->kind == PK_END || p->kind == PK_FAIL) {
        if (R->eliminated && getenv("BR_FAIL_PICK") && pt < 0.1f) end_sel = atoi(getenv("BR_FAIL_PICK")) ? 1 : 0;      /* dev auto player */
        if (n->left || n->up) end_sel = 0;
        if (n->right || n->down) end_sel = 1;
        if (n->a && pt > 0.4f) { do_option(R, end_sel); return; }
        flow_autoconfirm(1.2f);
        return;
    }
    if (n->a && pt > 0.15f) {
        if (pt < ready_time(p, R)) { pt = ready_time(p, R); return; }
        if (cur + 1 < np) { cur++; enter_page(); }
        return;
    }
    flow_autoconfirm(ready_time(p, R) + 0.8f);
}

/* ---------------------------------------------------------------------------------------------- drawing */
static int count_to(int v, float t0, float dur)
{
    float k = (pt - t0) / dur;
    if (k <= 0) return 0;
    if (k >= 1) return v;
    return (int)((float)v * gx_ease_out(k));
}

static void banner(SDL_Renderer *r, float y, float h, PG_Color c0, PG_Color c1, float k)
{
    float w = PG_W * gx_ease_out(k > 1 ? 1 : k < 0 ? 0 : k);
    gx_slab(r, -40, y, w + 60, h, 40.0f, c0, c1);
}

static void draw_finish(SDL_Renderer *r, const BR_Result *R)
{
    float k = gx_ease_out(fminf(pt / 0.5f, 1.0f));
    char b[64], t[32];
    banner(r, 120, 190, GXA(20, 28, 90, 235), GXA(6, 8, 34, 235), pt / 0.4f);
    banner(r, 120, 8, GX_GOLD, GX_ORANGE, pt / 0.5f);
    banner(r, 302, 8, GX_ORANGE, GX_GOLD, pt / 0.5f);
    float bx = 90 - (1.0f - k) * 400;
    if (R->mode == EM_RAMPAGE) {
        gx_text(r, bx, 134, 22, R->timeup ? GX_GOLD : GX_GREEN, R->timeup ? GX_ORANGE : GXC(30, 160, 80), GXT_LEFT, R->timeup ? "TIME UP" : "COMPLETE");
        snprintf(b, sizeof b, "%d", R->wrecks);
        float w = gx_text(r, bx, 170, 100, GX_WHITE, GXC(255, 190, 120), GXT_LEFT, b);
        gx_text(r, bx + w + 16, 232, 34, GX_WHITE, GX_LAV, GXT_LEFT, R->wrecks == 1 ? "WRECK" : "WRECKS");
    } else if (R->mode == EM_DUEL) {
        gx_text(r, bx, 134, 22, GX_LAV, GX_LAV, GXT_LEFT, "HEAD TO HEAD");
        gx_text(r, bx, 170, 100, R->won ? GX_WHITE : GXC(210, 220, 255), R->won ? GX_GOLD : GXC(130, 150, 220), GXT_LEFT, R->won ? "YOU WIN" : "SO CLOSE");
    } else if (R->mode == EM_HOTLAP) {
        gx_text(r, bx, 134, 22, GX_LAV, GX_LAV, GXT_LEFT, "LAP TIME");
        gx_fmt_time(t, sizeof t, R->hot_time, 1);
        gx_text(r, bx, 170, 100, GX_WHITE, GXC(255, 220, 130), GXT_LEFT, t);
    } else if (R->mode == EM_SERIES && R->series_final) {
        gx_text(r, bx, 134, 22, GX_GREEN, GXC(30, 160, 80), GXT_LEFT, "SERIES COMPLETE");
        float w = gx_text(r, bx, 170, 100, GX_WHITE, GXC(150, 200, 255), GXT_LEFT, ordinal(R->series_rank[BR_PLAYER]));
        gx_text(r, bx + w + 16, 232, 30, GX_WHITE, GX_LAV, GXT_LEFT, "OVERALL");
    } else {
        if (R->mode == EM_SERIES) snprintf(b, sizeof b, "RACE %d OF 3", R->leg + 1); else snprintf(b, sizeof b, "%s", R->mode == EM_ELIM ? "ELIMINATION" : "RACE");
        gx_text(r, bx, 134, 22, GX_LAV, GX_LAV, GXT_LEFT, b);
        float w = gx_text(r, bx, 170, 100, GX_WHITE, R->place == 1 ? GX_GOLD : GXC(150, 200, 255), GXT_LEFT, ordinal(R->place > 0 ? R->place : 1));
        snprintf(b, sizeof b, "OF %d", R->nracers > 0 ? R->nracers : 6);
        gx_text(r, bx + w + 16, 232, 30, GX_WHITE, GX_LAV, GXT_LEFT, b);
    }
    /* the medal drops in */
    if (!(R->mode == EM_SERIES && !R->series_final)) {
        float mk = (pt - 0.6f) / 0.5f;
        if (mk > 0) {
            float s = 1.0f + 0.5f * (1.0f - gx_ease_out(fminf(mk, 1.0f)));
            float my = 196 - (1.0f - gx_ease_out(fminf(mk, 1.0f))) * 140;
            gx_glow(r, 780, my, 130.0f * s, GXA(255, 220, 120, R->medal ? 80 : 0));
            gx_medal(r, R->medal, 780, my, 120.0f * s, fminf(mk, 1.0f));
            static const char *nm[4] = { "NO MEDAL", "BRONZE", "SILVER", "GOLD" };
            gx_text(r, 780, 266, 22, GX_WHITE, R->medal ? GX_GOLD : GX_GREY, GXT_CENTER, nm[R->medal & 3]);
            if (R->medal > R->prev_medal) gx_text(r, 780, 322, 14, GX_GREEN, GX_GREEN, GXT_CENTER, "NEW");
            if (!medal_played && mk > 0.6f) { medal_played = 1; if (R->medal) br_audio_sting(R->medal == 3 ? BR_STING_MEDAL_GOLD : R->medal == 2 ? BR_STING_MEDAL_SILVER : BR_STING_MEDAL_BRONZE); }
        }
    }
    /* small facts */
    float y = 336;
    if (R->mode != EM_RAMPAGE && R->mode != EM_HOTLAP) { gx_fmt_time(t, sizeof t, R->time, 1); snprintf(b, sizeof b, "TOTAL TIME   %s", t); gx_text(r, 90, y, 20, GX_WHITE, GX_LAV, GXT_LEFT, b); y += 32; }
    if (R->best_lap > 0 && !br_track_is_open()) { gx_fmt_time(t, sizeof t, R->best_lap, 1); snprintf(b, sizeof b, "BEST LAP   %s", t); gx_text(r, 90, y, 20, GX_WHITE, GX_LAV, GXT_LEFT, b); y += 32; }
    if (R->new_record) gx_text(r, 90, y, 20, GX_GREEN, GXC(30, 160, 80), GXT_LEFT, "NEW PERSONAL BEST");
}

static void draw_points(SDL_Renderer *r, const BR_Result *R, int records_only)
{
    char b[64], n[24];
    gx_panel(r, 60, 100, 500, 350, 16.0f, 1.0f);
    gx_text(r, 92, 114, 18, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, records_only ? "RECORDS" : "POINTS");
    if (!records_only) {
        const char *lab[4] = { "WRECKS", "AGGRESSION", "CRASH BONUS", "SKILL" };
        int val[4] = { R->pts_wreck, R->pts_aggr, R->pts_crash, R->pts_skill };
        PG_Color col[4] = { GX_ORANGE, GX_RED, GXC(190, 90, 255), GX_CYAN };
        for (int i = 0; i < 4; i++) {
            float y = 146 + (float)i * 50, t0 = 0.3f + (float)i * 0.5f;
            float al = fminf(fmaxf((pt - t0 + 0.2f) / 0.2f, 0), 1);
            gx_slab(r, 84, y, 440, 40, 12.0f, GXA(24, 30, 90, (uint8_t)(230 * al)), GXA(8, 10, 40, (uint8_t)(230 * al)));
            gx_slab(r, 84, y, 8, 40, 12.0f, GXA(col[i].r, col[i].g, col[i].b, (uint8_t)(255 * al)), GXA(col[i].r, col[i].g, col[i].b, (uint8_t)(255 * al)));
            gx_text(r, 112, y + 11, 18, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(190, 210, 255, (uint8_t)(255 * al)), GXT_LEFT | GXT_NOSHADOW, lab[i]);
            gx_fmt_int(n, sizeof n, count_to(val[i], t0, 0.7f));
            gx_text(r, 504, y + 7, 26, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(255, 220, 140, (uint8_t)(255 * al)), GXT_RIGHT, n);
        }
        float al = fminf(fmaxf((pt - 2.6f) / 0.3f, 0), 1);
        gx_slab(r, 84, 352, 440, 66, 14.0f, GXA(255, 190, 60, (uint8_t)(255 * al)), GXA(255, 120, 36, (uint8_t)(255 * al)));
        gx_text(r, 112, 376, 20, GX_INK, GX_INK, GXT_LEFT | GXT_NOSHADOW, "TOTAL");
        gx_fmt_int(n, sizeof n, count_to(R->pts_total, 2.6f, 0.9f));
        gx_text(r, 504, 364, 44, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(255, 240, 190, (uint8_t)(255 * al)), GXT_RIGHT, n);
    } else {
        gx_fmt_time(n, sizeof n, R->hot_time, 1);
        gx_text(r, 92, 160, 16, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "THIS LAP");
        gx_text(r, 92, 182, 54, GX_WHITE, GXC(255, 220, 130), GXT_LEFT, n);
        for (int m = 3; m >= 1; m--) {
            float y = 270 + (float)(3 - m) * 50;
            gx_medal(r, R->medal >= m ? m : 0, 112, y + 18, 34, 0.0f);
            gx_fmt_time(n, sizeof n, br_target_hotlap(R->ev, m), 1);
            gx_text(r, 150, y + 6, 22, R->medal >= m ? GX_WHITE : GX_GREY, R->medal >= m ? GX_GOLD : GX_GREY, GXT_LEFT | GXT_NOSHADOW, n);
        }
    }
    /* right: the wreck tally and records */
    gx_panel(r, 590, 100, 310, 350, 16.0f, 1.0f);
    gx_text(r, 620, 114, 18, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, records_only ? "BEST" : "WRECK TALLY");
    if (!records_only) gx_textf(r, 620, 142, 50, GX_WHITE, GXC(255, 190, 120), GXT_LEFT, "%d", R->wrecks);
    static const char *why[4] = { "WALL", "TRAFFIC", "SHUNT", "OFFROAD" };
    for (int i = 0; i < 4 && !records_only; i++) {
        float x = 620 + (float)(i % 2) * 130, y = 214 + (float)(i / 2) * 30;
        gx_textf(r, x, y, 15, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "%s %d", why[i], R->wrecks_by[i]);
    }
    char t[24];
    float y = records_only ? 150 : 290;
    if (R->best_lap > 0 && !br_track_is_open()) { gx_fmt_time(t, sizeof t, R->best_lap, 1); gx_text(r, 620, y, 13, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "BEST LAP"); gx_text(r, 880, y - 2, 18, GX_WHITE, GX_WHITE, GXT_RIGHT | GXT_NOSHADOW, t); y += 34; }
    snprintf(b, sizeof b, "%d M", (int)R->longest_drift); gx_text(r, 620, y, 13, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "LONGEST DRIFT"); gx_text(r, 880, y - 2, 18, GX_ORANGE, GX_ORANGE, GXT_RIGHT | GXT_NOSHADOW, b); y += 34;
    snprintf(b, sizeof b, "%d M", (int)R->longest_oncoming); gx_text(r, 620, y, 13, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "LONGEST ONCOMING"); gx_text(r, 880, y - 2, 18, GX_RED, GX_RED, GXT_RIGHT | GXT_NOSHADOW, b);
}

static void draw_stand(SDL_Renderer *r, const BR_Result *R)
{
    int order[8], n = 0;
    for (int rank = 1; rank <= 8 && n < 8; rank++)
        for (int i = 0; i < 8; i++) if (R->series_rank[i] == rank && (i == BR_PLAYER || br_cars()[i].role == BR_ROLE_RIVAL || br_cars()[i].role == BR_ROLE_PLAYER)) { order[n++] = i; }
    gx_panel(r, 150, 96, 660, 360, 16.0f, 1.0f);
    gx_text(r, 190, 110, 18, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, R->series_final ? "FINAL STANDINGS" : "STANDINGS");
    gx_text(r, 640, 112, 13, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, "THIS RACE");
    gx_text(r, 770, 112, 13, GX_LAV, GX_LAV, GXT_RIGHT | GXT_NOSHADOW, "TOTAL");
    for (int k = 0; k < n; k++) {
        int i = order[k];
        float y = 140 + (float)k * 50, al = fminf(fmaxf((pt - 0.1f * (float)k) / 0.2f, 0), 1);
        int me = i == BR_PLAYER;
        gx_slab(r, 174, y, 612, 42, 12.0f, me ? GXA(255, 190, 60, (uint8_t)(255 * al)) : GXA(24, 30, 90, (uint8_t)(220 * al)), me ? GXA(255, 120, 36, (uint8_t)(255 * al)) : GXA(8, 10, 40, (uint8_t)(220 * al)));
        gx_textf(r, 212, y + 8, 26, GXA(255, 255, 255, (uint8_t)(255 * al)), me ? GXA(255, 240, 200, (uint8_t)(255 * al)) : GXA(150, 200, 255, (uint8_t)(255 * al)), GXT_LEFT, "%d", k + 1);
        gx_text(r, 270, y + 12, 20, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(220, 232, 255, (uint8_t)(255 * al)), GXT_LEFT | GXT_NOSHADOW, flow_driver_name(i));
        gx_textf(r, 640, y + 10, 22, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(220, 232, 255, (uint8_t)(255 * al)), GXT_RIGHT | GXT_NOSHADOW, "+%d", R->series_pts[i]);
        gx_textf(r, 770, y + 6, 28, GXA(255, 255, 255, (uint8_t)(255 * al)), GXA(255, 224, 150, (uint8_t)(255 * al)), GXT_RIGHT, "%d", R->series_total[i]);
    }
}

static void draw_ucar(SDL_Renderer *r, const BR_Result *R)
{
    (void)R;
    int c = pages[cur].arg;
    float k = gx_ease_out(fminf(pt / 0.5f, 1.0f));
    gx_rect_grad(r, 0, 380, PG_W, 160, GXA(2, 4, 20, 0), GXA(2, 4, 20, 220));
    banner(r, 96, 74, GX_GOLD, GX_ORANGE, pt / 0.4f);
    gx_text(r, 60 - (1.0f - k) * 300, 106, 34, GX_INK, GX_INK, GXT_LEFT | GXT_NOSHADOW | GXT_UPRIGHT, "NEW CAR UNLOCKED");
    gx_text(r, PG_W * 0.5f, 376, 50, GX_WHITE, GXC(150, 200, 255), GXT_CENTER, br_cardef(c)->name);
    gx_textf(r, PG_W * 0.5f, 438, 16, GX_GOLD, GX_ORANGE, GXT_CENTER | GXT_NOSHADOW, "%s CLASS    FIND IT IN THE GARAGE", br_class_title(br_cardef(c)->cls));
}

static void draw_uclass(SDL_Renderer *r, const BR_Result *R)
{
    int c = pages[cur].arg;
    (void)R;
    gx_dim(r, 0.45f);
    float k = gx_ease_out(fminf(pt / 0.5f, 1.0f));
    banner(r, 150, 210, GXA(20, 28, 90, 240), GXA(6, 8, 34, 240), pt / 0.4f);
    banner(r, 150, 8, GX_GOLD, GX_ORANGE, pt / 0.5f);
    gx_text(r, 90 - (1.0f - k) * 400, 172, 22, GX_LAV, GX_LAV, GXT_LEFT, "NEW CLASS");
    gx_text(r, 90 - (1.0f - k) * 400, 206, 88, GX_WHITE, c == 2 ? GXC(255, 130, 130) : GXC(255, 190, 110), GXT_LEFT, br_class_title(c));
    gx_text(r, 90 - (1.0f - k) * 400, 306, 20, GX_WHITE, GX_LAV, GXT_LEFT, "FASTER CARS AND NEW EVENTS ARE OPEN");
    int x = 90;
    for (int i = 0; i < BR_NCARS; i++) if (br_cardef(i)->cls == c) { gx_slab(r, (float)x, 340, 130, 40, 12.0f, GX_GOLD, GX_ORANGE); gx_text(r, (float)x + 65, 351, 16, GX_INK, GX_INK, GXT_CENTER | GXT_NOSHADOW, br_cardef(i)->name); x += 144; }
}

static void draw_umisc(SDL_Renderer *r, const BR_Result *R)
{
    gx_panel(r, 200, 110, 560, 330, 16.0f, 1.0f);
    gx_text(r, 240, 128, 22, GX_GOLD, GX_ORANGE, GXT_LEFT, "UNLOCKED");
    float y = 180;
    char b[80];
    if (R->new_region >= 0) { snprintf(b, sizeof b, "NEW REGION  %s", br_region_title(R->new_region)); gx_diamond(r, 252, y + 11, 9, GX_CYAN, GX_CYAN_D); gx_text(r, 280, y, 20, GX_WHITE, GX_CYAN, GXT_LEFT, b); y += 40; }
    for (int l = 0; l < BR_NLOC && y < 300; l++) if (R->new_locs & (1u << l)) {
        snprintf(b, sizeof b, "NEW PLACE  %s", br_loc_title(l));
        mapart_pictogram(r, l, 252, y + 12, 28, gx_clock(), 1);
        gx_text(r, 280, y, 20, GX_WHITE, GX_CYAN, GXT_LEFT, b); y += 40;
    }
    if (R->new_events > 0) { snprintf(b, sizeof b, "%d NEW EVENT%s", R->new_events, R->new_events == 1 ? "" : "S"); gx_diamond(r, 252, y + 11, 9, GXC(150, 200, 255), GX_CYAN_D); gx_text(r, 280, y, 20, GX_WHITE, GXC(150, 200, 255), GXT_LEFT, b); y += 40; }
    for (int m = 0; m < br_milestone_count(); m++) if (R->new_ms & (1u << m)) {
        const BR_Milestone *ms = br_milestone(m);
        char n[24]; gx_fmt_int(n, sizeof n, ms->at);
        snprintf(b, sizeof b, "%s %s   %s", n, ms->kind == 0 ? "POINTS" : "WRECKS", ms->reward);
        gx_diamond(r, 250, y + 10, 8, GX_GOLD, GX_ORANGE);
        gx_text(r, 272, y, 18, GX_WHITE, GXC(255, 224, 150), GXT_LEFT, b); y += 36;
        if (y > 420) break;
    }
}

static void bar(SDL_Renderer *r, float x, float y, float w, float v, PG_Color c)
{
    gx_slab(r, x, y, w, 16, 8.0f, GXC(20, 24, 66), GXC(8, 10, 30));
    if (v > 0.01f) gx_slab(r, x + 2, y + 2, (w - 4) * (v > 1 ? 1 : v), 12, 8.0f, GXC((c.r + 255) / 2, (c.g + 255) / 2, (c.b + 255) / 2), c);
}

static void draw_career(SDL_Renderer *r, const BR_Result *R)
{
    gx_panel(r, 120, 100, 720, 350, 16.0f, 1.0f);
    gx_text(r, 160, 116, 18, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "CAREER");
    gx_text(r, 800, 112, 26, GX_GOLD, GX_ORANGE, GXT_RIGHT, br_prog_rank_name(br_prog_rank()));
    char n[24], m[24];
    for (int kind = 0; kind < 2; kind++) {
        float y = 170 + (float)kind * 120;
        int before = kind == 0 ? R->career_points_before : R->career_wrecks_before, after = kind == 0 ? R->career_points_after : R->career_wrecks_after;
        int shown = before + (int)((float)(after - before) * gx_ease_out(fminf(fmaxf((pt - 0.4f) / 1.2f, 0), 1)));
        gx_text(r, 160, y, 16, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, kind == 0 ? "CAREER POINTS" : "CAREER WRECKS");
        gx_fmt_int(n, sizeof n, shown);
        gx_text(r, 800, y - 6, 40, GX_WHITE, kind == 0 ? GXC(255, 200, 120) : GXC(255, 150, 120), GXT_RIGHT, n);
        int nx = br_prog_next_milestone(kind);
        float lo = 0, hi = 1;
        if (nx >= 0) {
            hi = (float)br_milestone(nx)->at;
            for (int i = 0; i < br_milestone_count(); i++) if (br_milestone(i)->kind == kind && (float)br_milestone(i)->at <= (float)shown && (float)br_milestone(i)->at > lo) lo = (float)br_milestone(i)->at;
        }
        bar(r, 160, y + 52, 640, nx >= 0 ? ((float)shown - lo) / (hi - lo) : 1.0f, kind == 0 ? GX_ORANGE : GX_RED);
        if (nx >= 0) {
            gx_fmt_int(m, sizeof m, br_milestone(nx)->at);
            gx_textf(r, 160, y + 76, 14, GX_GOLD, GX_ORANGE, GXT_LEFT | GXT_NOSHADOW, "NEXT  %s   %s", m, br_milestone(nx)->reward);
        } else gx_text(r, 160, y + 76, 14, GX_GREEN, GX_GREEN, GXT_LEFT | GXT_NOSHADOW, "ALL REWARDS EARNED");
    }
}

static void draw_menu(SDL_Renderer *r, const BR_Result *R, float y0, int fail)
{
    const char *o[2]; options(R, o);
    for (int i = 0; i < 2; i++) {
        float w = 330, x = PG_W * 0.5f - w * 0.5f, y = y0 + (float)i * 62;
        int sel = i == end_sel;
        if (sel) { gx_glow(r, x + w * 0.5f, y + 24, w * 0.6f, GXA(255, 140, 50, 40)); gx_slab(r, x - 6, y - 3, w + 12, 54, 14.0f, GX_GOLD, GX_ORANGE); gx_slab(r, x, y, w, 48, 14.0f, GXC(44, 56, 140), GXC(16, 20, 70)); }
        else gx_slab(r, x, y, w, 48, 14.0f, GXA(24, 30, 80, 230), GXA(8, 10, 36, 230));
        gx_text(r, PG_W * 0.5f, y + 9, 30, sel ? GX_WHITE : GXC(200, 214, 250), sel ? GXC(255, 220, 140) : GXC(130, 160, 230), GXT_CENTER, o[i]);
    }
    (void)fail;
}

void menu_results_render(SDL_Renderer *r)
{
    const BR_Result *R = &br_flowp()->res;
    const BR_Flow *f = br_flowp();
    float a = gx_smooth(fminf(f->t / 0.3f, 1.0f));
    const Page *p = &pages[cur];
    if (p->kind != PK_UCAR) gx_dim(r, p->kind == PK_FINISH || p->kind == PK_UCLASS ? 0.25f : 0.5f);
    const char *title = br_ev(R->ev)->name;
    char subbuf[120];
    {   /* the subtitle names the mode and the road that was driven (a series: the leg) */
        char road[96];
        br_tour_describe(br_ev(R->ev), R->mode == EM_SERIES ? R->leg : 0, road, sizeof road);
        snprintf(subbuf, sizeof subbuf, "%s   %s", br_mode_name(R->mode), road);
    }
    const char *sub = subbuf;
    switch (p->kind) {
    case PK_FINISH: draw_finish(r, R); break;
    case PK_POINTS: draw_points(r, R, p->arg); break;
    case PK_STAND: draw_stand(r, R); break;
    case PK_UCAR: draw_ucar(r, R); break;
    case PK_UCLASS: draw_uclass(r, R); break;
    case PK_UMISC: draw_umisc(r, R); break;
    case PK_CAREER: draw_career(r, R); break;
    case PK_END: {
        gx_dim(r, 0.35f);
        const char *line = R->eliminated ? "" : "WELL DRIVEN";
        gx_text(r, PG_W * 0.5f, 120, 50, GX_WHITE, GXC(150, 200, 255), GXT_CENTER, line);
        if (R->medal > 0 && !series_mid(R)) gx_medal(r, R->medal, PG_W * 0.5f, 250, 80, 0.5f);
        draw_menu(r, R, 330, 0);
        break;
    }
    case PK_FAIL: {
        gx_dim(r, 0.55f);
        banner(r, 130, 150, GXA(120, 14, 28, 240), GXA(50, 6, 14, 240), pt / 0.4f);
        gx_text(r, 90, 150, 70, GX_WHITE, GXC(255, 150, 140), GXT_LEFT, "ELIMINATED");
        gx_text(r, 94, 244, 18, GXC(255, 220, 215), GXC(255, 170, 160), GXT_LEFT | GXT_NOSHADOW, "LAST PLACE GOES OUT AT EVERY LAP LINE");
        draw_menu(r, R, 330, 1);
        break;
    }
    }
    gx_frame(r, title, sub, a);
    float px = 560, cy = 514;
    if (p->kind == PK_END || p->kind == PK_FAIL) { px = gx_prompt(r, px, cy, GXB_STICK, "CHOOSE") + 20; gx_prompt(r, px, cy, GXB_A, "SELECT"); }
    else { px = gx_prompt(r, px, cy, GXB_A, "NEXT") + 20; gx_text(r, px, cy - 8, 14, GX_LAV, GX_LAV, GXT_LEFT | GXT_NOSHADOW, "HOLD A TO SKIP"); }
    /* page dots */
    if (np > 1 && p->kind != PK_FAIL) for (int i = 0; i < np; i++) gx_circle(r, 60 + (float)i * 16, 514, i == cur ? 5.0f : 3.0f, i == cur ? GX_GOLD : GXC(90, 100, 150), i == cur ? GX_ORANGE : GXC(60, 70, 110));
}

/* the standings screen is a results page; these are kept for the flow's table of screens */
void menu_standings_enter(void) {}
void menu_standings_update(const BR_Nav *n) { (void)n; }
void menu_standings_render(SDL_Renderer *r) { (void)r; }
void menu_fail_render(SDL_Renderer *r, float t) { (void)r; (void)t; }

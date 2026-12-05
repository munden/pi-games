/* find-finn - a big crowded picture, one small boy in an orange-and-cream striped shirt, a teal beanie and a mustard backpack.
 *
 * Touch and hold: the picture zooms in around your finger (the point under the finger stays under it) and a ring fills
 * over 3 seconds while the finger stays on the same spot. Drag while holding to look around. Let go and it zooms back
 * out. When the ring is full that spot is the answer: right = Finn jumps for joy, confetti, fanfare, a curtain and a new
 * picture; wrong = a gentle shake and the ring starts over. After 45 s without a find a glow narrows in on him.
 *
 * Maintainer-specified exception to the house style: this game is 2D and uses press-and-hold (AGENTS.md section 3).
 * The picture is painted once per round into a 1920x1080 CPU image and shown through one streaming texture. */
#include "scene.h"

#include <math.h>
#include <string.h>

#define ZOOM        3.0f
#define RING_SEC    3.0f
#define TOL_PX      18.0f            /* finger may wander this far (canvas px) before the ring restarts */
#define PAN_GAIN    0.7f
#define HINT_TICKS  (45 * 60)
#define HIT_PAD     9.0f             /* scene px around Finn's drawn silhouette (bounding box) that count as "found" */
#define WIN_TICKS   280
#define CLOSE_TICKS 40
#define OPEN_TICKS  46
#define N_CONF      160
#define CARD_W      140
#define CARD_H      176
#define SPR_W       130
#define SPR_H       215
#define SPR_FX      65
#define SPR_FY      205

enum { PH_PLAY, PH_WIN, PH_CLOSE, PH_OPEN };
typedef struct { float x, y, vx, vy, rot, vr, w, h; PG_Color c; int life; } Conf;

static Img *scene_img, *card_img;
static SDL_Texture *scene_tex, *card_tex, *spr_tex[2], *star_tex[2];
static SceneInfo info;
static int theme, round_no, start_theme, found, phase, ph_t, hint_t, idle_t, star_pop, wrong_t;
static float zoom = 1.0f, tlx, tly, lastfx, lastfy, ring_t, ring_px, ring_py, ring_fade, shake, win_glow;
static int master = -1;
static bool zooming;
static Conf conf[N_CONF];
static float gen_ms;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

/* ---------------------------------------------------------------- camera */
static void clamp_cam(void)
{
    float s = 0.5f * zoom, vw = PG_W / s, vh = PG_H / s;
    tlx = clampf(tlx, 0, SC_W - vw);
    tly = clampf(tly, 0, SC_H - vh);
}

/* change the zoom keeping the scene point under canvas (fx,fy) where it is */
static void set_zoom(float nz, float fx, float fy)
{
    float s0 = 0.5f * zoom, px = tlx + fx / s0, py = tly + fy / s0;
    zoom = nz;
    float s1 = 0.5f * zoom;
    tlx = px - fx / s1; tly = py - fy / s1;
    clamp_cam();
}

static float cam_x(float sx) { return (sx - tlx) * 0.5f * zoom; }
static float cam_y(float sy) { return (sy - tly) * 0.5f * zoom; }

/* ----------------------------------------------------------------- rounds */
static void new_round(void)
{
    uint32_t seed = pg_rand();
    theme = (start_theme + round_no) % N_THEMES;
    uint64_t t0 = SDL_GetPerformanceCounter();
    scene_paint(scene_img, theme, seed, &info);
    SDL_UpdateTexture(scene_tex, NULL, scene_img->px, SC_W * 4);
    gen_ms = (float)((double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    pg_log("find-finn: round=%d theme=%d finn_canvas=%d,%d scene=%d,%d box=%d,%d-%d,%d gen=%.0fms", round_no, theme,
           (int)(info.fx * 0.5f), (int)(info.fy * 0.5f), (int)info.fx, (int)info.fy, (int)info.bx0, (int)info.by0, (int)info.bx1, (int)info.by1, gen_ms);
    round_no++;
    zoom = 1.0f; tlx = tly = 0; ring_t = 0; ring_fade = 0; hint_t = 0; idle_t = 0; shake = 0; wrong_t = 0; master = -1; zooming = false;
}

static void spawn_confetti(float cx, float cy, int n)
{
    static const uint32_t cols[] = { 0xFFE0453C, 0xFFFFC83D, 0xFF2F8FE0, 0xFF3AB55A, 0xFFE97BA8, 0xFFF2F0E8, 0xFFF29A2E, 0xFF1FA7A0 };
    for (int i = 0, made = 0; i < N_CONF && made < n; i++) {
        if (conf[i].life > 0) continue;
        float a = -PG_PI * 0.5f + (pg_randf() - 0.5f) * 2.4f, sp = pg_rand_range(180, 520);
        conf[i] = (Conf){ cx, cy, cosf(a) * sp, sinf(a) * sp, pg_randf() * PG_TAU, pg_rand_range(-8, 8), pg_rand_range(5, 9), pg_rand_range(3, 5),
                          pg_hex(cols[pg_rand_int(0, 7)] & 0xFFFFFFu), pg_rand_int(110, 190) };
        made++;
    }
}

static void resolve(float px, float py)
{
    if (px > info.bx0 - HIT_PAD && px < info.bx1 + HIT_PAD && py > info.by0 - HIT_PAD && py < info.by1 + HIT_PAD) {
        phase = PH_WIN; ph_t = 0; found++; star_pop = 60; win_glow = 0;
        master = -1; zooming = false;
        float s = 0.5f * zoom;
        spawn_confetti((info.fx - tlx) * s, (info.fy - tly) * s - 20, 90);
        pg_sfx_chime(2, 0.6f);
    } else {
        wrong_t = 40; shake = 1.0f; ring_t = 0; ring_px = px; ring_py = py;
        pg_tone(PG_WAVE_SINE, 300, 190, 240, 0.22f);
    }
}

/* ----------------------------------------------------------------- update */
static const PG_Touch *pick_master(const PG_Touch *t)
{
    const PG_Touch *m = NULL;
    if (master >= 0 && (t[master].state == PG_TOUCH_DOWN || t[master].state == PG_TOUCH_HELD)) return &t[master];
    master = -1;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN && t[i].state != PG_TOUCH_HELD) continue;
        if (t[i].sy < 110 && (t[i].sx < 110 || t[i].sx > PG_W - 110)) continue;          /* parent's corners */
        if (!m || t[i].ticks > m->ticks) m = &t[i];
    }
    if (m) master = m->id;
    return m;
}

static void update(void)
{
    /* confetti */
    for (int i = 0; i < N_CONF; i++) if (conf[i].life > 0) {
        Conf *c = &conf[i];
        c->vy += 520 * PG_DT; c->vx *= 0.992f; c->vy *= 0.992f;
        c->x += c->vx * PG_DT; c->y += c->vy * PG_DT; c->rot += c->vr * PG_DT; c->life--;
        if (c->y > PG_H + 20) c->life = 0;
    }
    if (star_pop > 0) star_pop--;
    if (shake > 0) shake = fmaxf(0, shake - PG_DT * 2.2f);
    if (wrong_t > 0) wrong_t--;

    if (phase == PH_PLAY) {
        hint_t++;
        const PG_Touch *t = pg_touches();
        const PG_Touch *m = pick_master(t);
        if (m) {
            bool fresh = !zooming;
            idle_t = 0;
            float nz = zoom + (ZOOM - zoom) * 0.07f;
            if (ZOOM - nz < 0.004f) nz = ZOOM;
            set_zoom(nz, m->x, m->y);
            float s = 0.5f * zoom;
            if (!fresh) { tlx += PAN_GAIN * (m->x - lastfx) / s; tly += PAN_GAIN * (m->y - lastfy) / s; clamp_cam(); }
            lastfx = m->x; lastfy = m->y;
            float px = tlx + m->x / s, py = tly + m->y / s;
            if (fresh) { ring_px = px; ring_py = py; ring_t = 0; zooming = true; }
            float dx = px - ring_px, dy = py - ring_py;
            if (sqrtf(dx * dx + dy * dy) * s > TOL_PX) { ring_px = px; ring_py = py; ring_t = 0; }
            else if (wrong_t == 0) ring_t += PG_DT;
            ring_fade = fminf(1.0f, ring_fade + 0.12f);
            if (ring_t >= RING_SEC) { ring_t = 0; resolve(px, py); }
        } else {
            zooming = false; ring_t = 0;
            ring_fade = fmaxf(0.0f, ring_fade - 0.1f);
            idle_t++;
            if (zoom > 1.0f) {
                float nz = zoom + (1.0f - zoom) * 0.09f;
                if (nz - 1.0f < 0.004f) nz = 1.0f;
                set_zoom(nz, lastfx, lastfy);
            }
        }
    } else if (phase == PH_WIN) {
        ph_t++;
        win_glow = fminf(1.0f, win_glow + 0.04f);
        float tz = 2.5f; zoom += (tz - zoom) * 0.05f;
        float s = 0.5f * zoom, gx = info.fx - PG_W * 0.5f / s, gy = info.fy - PG_H * 0.5f / s;
        tlx += (gx - tlx) * 0.06f; tly += (gy - tly) * 0.06f; clamp_cam();
        ring_fade = fmaxf(0.0f, ring_fade - 0.1f);
        static const int notes[] = { 3, 4, 5, 7 };
        if (ph_t == 9 || ph_t == 18 || ph_t == 27 || ph_t == 36) pg_sfx_chime(notes[ph_t / 9 - 1], 0.55f);
        if (ph_t == 40) pg_sfx_sparkle(0.45f);
        if (ph_t == 24 || ph_t == 60 || ph_t == 100) spawn_confetti(PG_W * (ph_t == 24 ? 0.3f : ph_t == 60 ? 0.7f : 0.5f), PG_H * 0.8f, 40);
        if (ph_t >= WIN_TICKS) { phase = PH_CLOSE; ph_t = 0; pg_sfx_whoosh(0.3f); }
    } else if (phase == PH_CLOSE) {
        ph_t++;
        if (ph_t >= CLOSE_TICKS) { new_round(); phase = PH_OPEN; ph_t = 0; }
    } else {
        ph_t++;
        if (ph_t == 10) pg_sfx_chime(5, 0.3f);
        if (ph_t >= OPEN_TICKS) { phase = PH_PLAY; ph_t = 0; }
    }
}

/* ----------------------------------------------------------------- render */
static void arc_band(SDL_Renderer *r, float cx, float cy, float rad, float th, float a0, float a1, PG_Color c)
{
    enum { MAXN = 96 };
    SDL_Vertex v[(MAXN + 1) * 2];
    int idx[MAXN * 6];
    int n = (int)((a1 - a0) / 0.1f) + 1;
    if (n < 1) n = 1;
    if (n > MAXN) n = MAXN;
    SDL_Color col = { c.r, c.g, c.b, c.a };
    for (int i = 0; i <= n; i++) {
        float a = a0 + (a1 - a0) * (float)i / (float)n, ca = cosf(a), sa = sinf(a);
        v[2 * i].position = (SDL_FPoint){ cx + ca * (rad - th * 0.5f), cy + sa * (rad - th * 0.5f) };
        v[2 * i + 1].position = (SDL_FPoint){ cx + ca * (rad + th * 0.5f), cy + sa * (rad + th * 0.5f) };
        v[2 * i].color = v[2 * i + 1].color = col;
        v[2 * i].tex_coord = v[2 * i + 1].tex_coord = (SDL_FPoint){ 0, 0 };
    }
    for (int i = 0; i < n; i++) {
        int k = i * 6, b = i * 2;
        idx[k] = b; idx[k + 1] = b + 1; idx[k + 2] = b + 2; idx[k + 3] = b + 1; idx[k + 4] = b + 3; idx[k + 5] = b + 2;
    }
    SDL_RenderGeometry(r, NULL, v, (n + 1) * 2, idx, n * 6);
}

static void draw_ring(SDL_Renderer *r, float cx, float cy, float frac, float alpha, float t)
{
    float rad = 46.0f;
    pg_ring(r, cx, cy, rad, 13, pg_rgba(20, 16, 36, (uint8_t)(150 * alpha)));
    pg_ring(r, cx, cy, rad + 7.5f, 2.2f, pg_rgba(255, 255, 255, (uint8_t)(150 * alpha)));
    pg_ring(r, cx, cy, rad - 7.5f, 2.2f, pg_rgba(255, 255, 255, (uint8_t)(120 * alpha)));
    if (frac > 0.003f) {
        float a0 = -PG_PI * 0.5f, a1 = a0 + PG_TAU * frac;
        PG_Color c = pg_color_lerp(pg_rgb(255, 214, 80), pg_rgb(255, 150, 60), frac);
        c.a = (uint8_t)(255 * alpha);
        arc_band(r, cx, cy, rad, 9.5f, a0, a1, c);
        pg_disc(r, cx + cosf(a1) * rad, cy + sinf(a1) * rad, 6.0f, pg_rgba(255, 244, 200, (uint8_t)(255 * alpha)));
        if (frac > 0.75f) pg_glow(r, cx, cy, 70 + 8 * sinf(t * 9.0f), pg_rgba(255, 200, 90, (uint8_t)(70 * alpha)));
    }
}

static void draw_curtain(SDL_Renderer *r, float amt)
{
    if (amt <= 0.001f) return;
    float w = PG_W * 0.5f * amt;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    for (int side = 0; side < 2; side++) {
        float x0 = side ? PG_W - w : 0;
        for (int i = 0; i < 16; i++) {
            float a = x0 + w * (float)i / 16.0f, b = x0 + w * (float)(i + 1) / 16.0f;
            int k = (i + (side ? 1 : 0)) % 4;
            static const uint8_t sh[4] = { 150, 190, 230, 175 };
            SDL_SetRenderDrawColor(r, (uint8_t)(sh[k] * 0.62f), (uint8_t)(sh[k] * 0.07f), (uint8_t)(sh[k] * 0.14f), 255);
            SDL_FRect rc = { a, 0, b - a + 1, PG_H };
            SDL_RenderFillRectF(r, &rc);
        }
        SDL_SetRenderDrawColor(r, 232, 184, 64, 255);
        SDL_FRect edge = { side ? x0 : x0 + w - 8, 0, 8, PG_H };
        SDL_RenderFillRectF(r, &edge);
        SDL_SetRenderDrawColor(r, 150, 100, 20, 255);
        SDL_FRect edge2 = { side ? x0 + 8 : x0 + w - 11, 0, 3, PG_H };
        SDL_RenderFillRectF(r, &edge2);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

static void render(SDL_Renderer *r)
{
    float t = pg_time(), s = 0.5f * zoom;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 20, 16, 30, 255);
    SDL_RenderClear(r);
    float shx = sinf(t * 38.0f) * 6.0f * shake * shake;
    SDL_FRect dst = { -tlx * s + shx, -tly * s, SC_W * s, SC_H * s };
    SDL_RenderCopyF(r, scene_tex, NULL, &dst);

    float fsx = cam_x(info.fx) + shx, fsy = cam_y(info.fy);

    /* hint glow after 45 s */
    if (phase == PH_PLAY && hint_t >= HINT_TICKS) {
        float u = clampf((float)(hint_t - HINT_TICKS) / 3600.0f, 0, 1), rad = 320.0f - 230.0f * u;
        float ang = info.fx * 0.013f, off = 150.0f * (rad - 90.0f) / 230.0f;
        float gx = cam_x(info.fx + cosf(ang) * off) + shx, gy = cam_y(info.fy + sinf(ang) * off);
        float pulse = 0.65f + 0.35f * sinf(t * 2.6f), fade = smooth((float)(hint_t - HINT_TICKS) / 120.0f);
        pg_glow(r, gx, gy, rad * s * 1.25f, pg_rgba(255, 220, 130, (uint8_t)(230 * pulse * fade)));
        pg_glow(r, gx, gy, rad * s * 0.7f, pg_rgba(255, 236, 170, (uint8_t)(170 * pulse * fade)));
        pg_ring(r, gx, gy, rad * s * 0.8f, 5.0f, pg_rgba(255, 244, 200, (uint8_t)(230 * pulse * fade)));
    }

    /* the ring */
    if (ring_fade > 0.01f && phase == PH_PLAY) {
        float frac = clampf(ring_t / RING_SEC, 0, 1);
        float rx = lastfx + (wrong_t > 0 ? sinf(t * 50.0f) * 5.0f * (float)wrong_t / 40.0f : 0), ry = lastfy;
        draw_ring(r, rx, ry, frac, ring_fade, t);
        if (wrong_t > 0) {      /* soft "not here" puff: a fading grey ring */
            float k = 1.0f - (float)wrong_t / 40.0f;
            pg_ring(r, lastfx, lastfy, 46 + 40 * k, 6.0f * (1 - k) + 1, pg_rgba(190, 200, 225, (uint8_t)(170 * (1 - k))));
        }
    }

    /* idle cue: a magnifier that wanders over the picture */
    if (phase == PH_PLAY && idle_t > 180 && ring_fade < 0.05f) {
        float a = smooth((float)(idle_t - 180) / 40.0f);
        float mx = 480 + 330 * sinf(t * 0.45f), my = 250 + 130 * sinf(t * 0.7f + 1.0f) + 6 * sinf(t * 3.0f);
        pg_disc(r, mx + 6, my + 8, 31, pg_rgba(10, 10, 30, (uint8_t)(70 * a)));
        pg_line(r, mx + 20, my + 20, mx + 50, my + 50, 11, pg_rgba(120, 76, 40, (uint8_t)(255 * a)));
        pg_disc(r, mx, my, 30, pg_rgba(190, 235, 255, (uint8_t)(80 * a)));
        pg_ring(r, mx, my, 28, 7, pg_rgba(214, 160, 52, (uint8_t)(255 * a)));
        pg_ring(r, mx, my, 33, 1.6f, pg_rgba(60, 36, 20, (uint8_t)(255 * a)));
        pg_disc(r, mx - 10, my - 11, 5, pg_rgba(255, 255, 255, (uint8_t)(160 * a)));
        pg_ring(r, mx + 62, my + 62, 14 + 3 * sinf(t * 4), 3, pg_rgba(255, 255, 255, (uint8_t)(120 * a)));
    }

    /* celebration */
    if (phase == PH_WIN || (phase == PH_CLOSE)) {
        float dim = phase == PH_WIN ? win_glow : 1.0f;
        SDL_SetRenderDrawColor(r, 12, 8, 30, (uint8_t)(120 * dim));
        SDL_FRect all = { 0, 0, PG_W, PG_H };
        SDL_RenderFillRectF(r, &all);
        pg_glow(r, fsx, fsy - 10, 190 * dim, pg_rgba(255, 214, 120, 150));
        for (int i = 0; i < 12; i++) {
            float a = t * 0.5f + (float)i * PG_TAU / 12.0f;
            pg_line(r, fsx + cosf(a) * 60, fsy - 14 + sinf(a) * 60, fsx + cosf(a) * 170, fsy - 14 + sinf(a) * 170, 5, pg_rgba(255, 230, 150, (uint8_t)(70 * dim)));
        }
        float hop = fabsf(sinf((float)ph_t * 0.13f)), k = s / 2.4f * 1.9f;
        float sq = 1.0f + 0.06f * (1.0f - hop);
        int fr = (ph_t / 20) & 1;
        float feetx = cam_x(info.feet_x) + shx, feety = cam_y(info.feet_y) - hop * 26 * s * 0.5f;
        SDL_FRect sp = { feetx - SPR_FX * k * sq, feety - SPR_FY * k * (2.0f - sq), SPR_W * k * sq, SPR_H * k * (2.0f - sq) };
        SDL_RenderCopyF(r, spr_tex[fr], NULL, &sp);
    }

    /* confetti */
    for (int i = 0; i < N_CONF; i++) if (conf[i].life > 0) {
        Conf *c = &conf[i];
        PG_Color col = c->c; col.a = (uint8_t)(c->life > 40 ? 255 : c->life * 6);
        float sqz = 0.4f + 0.6f * fabsf(cosf(c->rot * 1.7f));
        pg_rect(r, c->x, c->y, c->w, c->h * sqz * 2, c->rot, col);
    }

    /* card with Finn (bottom-left) */
    {
        float sway = sinf(t * 1.3f) * 1.4f, bob = sinf(t * 2.1f) * 1.5f;
        SDL_FRect sh = { 16, 360 + 6, CARD_W, CARD_H };
        SDL_SetRenderDrawColor(r, 0, 0, 0, 90);
        SDL_RenderFillRectF(r, &sh);
        SDL_FRect cr = { 12, 358 + bob, CARD_W, CARD_H };
        SDL_FPoint pivot = { CARD_W * 0.5f, CARD_H };
        SDL_RenderCopyExF(r, card_tex, NULL, &cr, sway, &pivot, SDL_FLIP_NONE);
    }
    /* stars (bottom-right) */
    {
        SDL_FRect pill = { 640, 492, 312, 40 };
        SDL_SetRenderDrawColor(r, 14, 10, 30, 130);
        SDL_RenderFillRectF(r, &pill);
        int filled = found == 0 ? 0 : ((found - 1) % 10) + 1;
        for (int i = 0; i < 10; i++) {
            float k = 1.0f;
            if (i == filled - 1 && star_pop > 0) k = 1.0f + 0.7f * sinf((float)star_pop / 60.0f * PG_PI);
            float tw = i < filled ? 1.0f + 0.04f * sinf(t * 2.0f + (float)i) : 1.0f;
            SDL_FRect sr = { 648 + (float)i * 30.4f + 15 - 14 * k * tw, 512 - 14 * k * tw, 28 * k * tw, 28 * k * tw };
            SDL_RenderCopyF(r, star_tex[i < filled ? 1 : 0], NULL, &sr);
        }
    }
    float amt = 0;
    if (phase == PH_CLOSE) amt = smooth((float)ph_t / CLOSE_TICKS);
    else if (phase == PH_OPEN) amt = 1.0f - smooth((float)ph_t / OPEN_TICKS);
    draw_curtain(r, amt);
}

/* ---------------------------------------------------------------- init */
static SDL_Texture *tex_from(SDL_Renderer *r, const Img *im, bool linear)
{
    SDL_Texture *t = pg_texture_from_image(r, im, linear);
    if (!t) pg_fatal("find-finn: texture failed: %s", SDL_GetError());
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

static int init(SDL_Renderer *r)
{
    scene_img = pg_img_new(SC_W, SC_H, 0xFF000000u);
    if (!scene_img) pg_fatal("find-finn: out of memory");
    scene_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SC_W, SC_H);
    if (!scene_tex) pg_fatal("find-finn: scene texture failed: %s", SDL_GetError());
    SDL_SetTextureScaleMode(scene_tex, SDL_ScaleModeLinear);
    SDL_SetTextureBlendMode(scene_tex, SDL_BLENDMODE_NONE);

    /* the wanted card */
    card_img = pg_img_new(CARD_W, CARD_H, 0x00000000u);
    p_rrect(card_img, CARD_W * 0.5f, CARD_H * 0.5f, CARD_W, CARD_H, 12, 0, 0xFF3C2A12u);
    p_rrect(card_img, CARD_W * 0.5f, CARD_H * 0.5f, CARD_W - 5, CARD_H - 5, 10, 0, 0xFFE8B840u);
    p_rrect(card_img, CARD_W * 0.5f, CARD_H * 0.5f, CARD_W - 12, CARD_H - 12, 7, 0, 0xFF1C2250u);
    for (int i = 0; i < 6; i++) p_ell(card_img, CARD_W * 0.5f, 90, 64 - (float)i * 8, 64 - (float)i * 8, 0, 0x16FFE8A0u);
    for (int i = 0; i < 14; i++) {             /* rays */
        float a = (float)i * PG_TAU / 14.0f;
        p_cap(card_img, CARD_W * 0.5f + cosf(a) * 14, 94 + sinf(a) * 14, CARD_W * 0.5f + cosf(a) * 58, 94 + sinf(a) * 58, 4, 0, 0x14FFE8A0u);
    }
    Person fp; person_finn(&fp); fp.pose = POSE_STAND; fp.face = 1; fp.expr = EX_HAPPY;
    person_draw(card_img, CARD_W * 0.5f + 2, CARD_H - 16, 1.95f, &fp);
    card_tex = tex_from(r, card_img, true);

    for (int i = 0; i < 2; i++) {
        Img *sp = pg_img_new(SPR_W, SPR_H, 0x00000000u);
        Person p; person_finn(&p); p.pose = i ? POSE_CHEER : POSE_WAVE; p.face = 1; p.expr = EX_LAUGH; p.pv = (uint8_t)(i ? 0 : 2);
        person_draw(sp, SPR_FX, SPR_FY, 2.4f, &p);
        spr_tex[i] = tex_from(r, sp, true);
        pg_img_free(sp);
    }
    for (int i = 0; i < 2; i++) {
        Img *st = pg_img_new(32, 32, 0x00000000u);
        if (i) { pg_img_star(st, 16, 17, 15, 6.5f, 5, 0, 0xFF3A2410u); pg_img_star(st, 16, 17, 12.5f, 5.2f, 5, 0, 0xFFFFC83Du); pg_img_star(st, 14, 14, 5, 2, 5, 0, 0x90FFF4B0u); }
        else { pg_img_star(st, 16, 17, 14, 6, 5, 0, 0x60FFFFFFu); pg_img_star(st, 16, 17, 11.8f, 4.8f, 5, 0, 0xFF2A2A5Au); }
        star_tex[i] = tex_from(r, st, true);
        pg_img_free(st);
    }
    start_theme = pg_rand_int(0, N_THEMES - 1);
    new_round();
    phase = PH_OPEN; ph_t = 0;
    return 0;
}

static void shutdown(void)
{
    if (scene_tex) SDL_DestroyTexture(scene_tex);
    if (card_tex) SDL_DestroyTexture(card_tex);
    for (int i = 0; i < 2; i++) { if (spr_tex[i]) SDL_DestroyTexture(spr_tex[i]); if (star_tex[i]) SDL_DestroyTexture(star_tex[i]); }
    pg_img_free(scene_img);
    pg_img_free(card_img);
    scene_tex = card_tex = NULL;
}

static const PG_Game game = { "find-finn", "Find Finn", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }

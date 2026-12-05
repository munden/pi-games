/* finger-paint - a big sheet of paper on a wooden easel. Every finger paints; up to ten at once.
 *
 * The paper is a CPU pixel buffer (plus a "wet" mask of where paint is). Strokes are anti-aliased capsules stamped into
 * it, so lines are smooth, and because the pixels are readable the paint can mix and be smudged. Only the rectangle that
 * changed is uploaded to the texture each frame.
 *
 * Bottom row: paint pots (the 8th is a rainbow) and a bare finger that only smudges.
 * Right column: three brush sizes, the mixing switch (paint blends with wet paint under it), and a clean sheet.
 * Sound only for events: choosing something, and the clean sheet. Painting itself is silent.
 */
#include "pg3d.h"

#include <stdlib.h>
#include <string.h>

#define PAPER_X 22
#define PAPER_Y 18
#define PAPER_W 808
#define PAPER_H 408
#define PAPER_RGB 0xFFFCFAF4u
#define N_POTS  9                 /* 0..6 colours, 7 rainbow, 8 bare finger (smudge only) */
#define POT_RAINBOW 7
#define POT_FINGER  8
#define POT_Y   484.0f
#define POT_R   38.0f
#define COL_X   895.0f
#define WIPE_TICKS 24

typedef struct { bool on; int pot; float r, g, b, hue, load, radius; } Brush;

static const uint32_t pot_rgb[7] = { 0xE8312F, 0xFF8A1E, 0xFFD21F, 0x35B84B, 0x2E7BEA, 0x8A4BD8, 0x6B4226 };
static const float size_r[3] = { 6.0f, 12.0f, 22.0f };
static const float size_y[3] = { 130.0f, 215.0f, 300.0f };
#define MIX_Y 392.0f
#define NEW_Y 484.0f

static SDL_Texture *paper;
static uint32_t *pix;             /* PAPER_W * PAPER_H, 0xFFRRGGBB */
static uint8_t  *wet;             /* how much paint is on each pixel */
static int dx0, dy0, dx1, dy1;    /* dirty rectangle (x1,y1 exclusive); empty when dx1 <= dx0 */
static Brush brush[PG_MAX_TOUCH];
static int cur_pot = 4, cur_size = 1, wipe, idle_ticks;
static bool mixing, painted;
static float pot_kick[N_POTS], size_kick[3], mix_kick, new_kick, rainbow_hue;

static PG_Mesh *m_pot, *m_blob, *m_bar, *m_post, *m_btn, *m_wall;
static PG_Tex t_pot, t_paint, t_wood, t_wall, t_sheet, t_mix, t_plate;

static float pot_x(int i) { return 60.0f + 90.0f * (float)i; }
static PG_V3 w3(float cx, float cy, float z) { return pg_v3(cx - PG_W * 0.5f, PG_H * 0.5f - cy, z); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static PG_Color pot_color(int i, float hue)
{
    if (i == POT_RAINBOW) return pg_hsv(hue, 0.85f, 1.0f);
    if (i == POT_FINGER) return pg_hex(0xF2C3A2);
    return pg_hex(pot_rgb[i]);
}

/* ------------------------------------------------------------------ paper */
static void dirty(int x0, int y0, int x1, int y1)
{
    if (dx1 <= dx0) { dx0 = x0; dy0 = y0; dx1 = x1; dy1 = y1; return; }
    if (x0 < dx0) dx0 = x0;
    if (y0 < dy0) dy0 = y0;
    if (x1 > dx1) dx1 = x1;
    if (y1 > dy1) dy1 = y1;
}

static void clear_columns(int x0, int x1)
{
    x0 = x0 < 0 ? 0 : x0; x1 = x1 > PAPER_W ? PAPER_W : x1;
    if (x1 <= x0) return;
    for (int y = 0; y < PAPER_H; y++)
        for (int x = x0; x < x1; x++) { pix[y * PAPER_W + x] = PAPER_RGB; wet[y * PAPER_W + x] = 0; }
    dirty(x0, 0, x1, PAPER_H);
}

/* Anti-aliased capsule from (x0,y0) to (x1,y1) in paper pixels, blended toward (r,g,b) by `strength`. */
/* skip_start: leave out the round cap at the start point, so see-through strokes do not double up where pieces join. */
static void stamp(float x0, float y0, float x1, float y1, float rad, float r, float g, float b, float strength, bool skip_start)
{
    int bx0 = (int)floorf(fminf(x0, x1) - rad - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + rad + 1);
    int by0 = (int)floorf(fminf(y0, y1) - rad - 1), by1 = (int)ceilf(fmaxf(y0, y1) + rad + 1);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > PAPER_W) bx1 = PAPER_W;
    if (by1 > PAPER_H) by1 = PAPER_H;
    if (bx1 <= bx0 || by1 <= by0) return;
    float ex = x1 - x0, ey = y1 - y0, len2 = ex * ex + ey * ey, inv = len2 > 1e-6f ? 1.0f / len2 : 0.0f;
    for (int y = by0; y < by1; y++) {
        uint32_t *row = pix + y * PAPER_W;
        uint8_t *wr = wet + y * PAPER_W;
        float py = (float)y + 0.5f - y0;
        for (int x = bx0; x < bx1; x++) {
            float px = (float)x + 0.5f - x0;
            float tr = (px * ex + py * ey) * inv;
            if (skip_start && tr <= 0.0f) continue;
            float t = clampf(tr, 0.0f, 1.0f);
            float qx = px - ex * t, qy = py - ey * t;
            float d2 = qx * qx + qy * qy, lim = rad + 0.5f;
            if (d2 >= lim * lim) continue;
            float cov = clampf(lim - sqrtf(d2), 0.0f, 1.0f), a = cov * strength;
            uint32_t o = row[x];
            float orr = (float)((o >> 16) & 255), og = (float)((o >> 8) & 255), ob = (float)(o & 255);
            uint32_t nr = (uint32_t)(orr + (r - orr) * a + 0.5f), ng = (uint32_t)(og + (g - og) * a + 0.5f), nb = (uint32_t)(ob + (b - ob) * a + 0.5f);
            row[x] = 0xFF000000u | (nr << 16) | (ng << 8) | nb;
            int w = (int)(cov * 255.0f);
            if (w > wr[x]) wr[x] = (uint8_t)w;
        }
    }
    dirty(bx0, by0, bx1, by1);
}

/* Average colour of the paint under a point; returns how much paint is there (0..1). */
static float sample(float x, float y, float *r, float *g, float *b)
{
    int cx = (int)x, cy = (int)y, n = 0;
    float sr = 0, sg = 0, sb = 0, sw = 0;
    for (int j = -3; j <= 3; j += 3)
        for (int i = -3; i <= 3; i += 3) {
            int px = cx + i, py = cy + j;
            if (px < 0 || py < 0 || px >= PAPER_W || py >= PAPER_H) continue;
            float w = (float)wet[py * PAPER_W + px] * (1.0f / 255.0f);
            uint32_t c = pix[py * PAPER_W + px];
            sr += (float)((c >> 16) & 255) * w; sg += (float)((c >> 8) & 255) * w; sb += (float)(c & 255) * w; sw += w; n++;
        }
    if (sw < 0.05f || n == 0) return 0.0f;
    *r = sr / sw; *g = sg / sw; *b = sb / sw;
    return sw / (float)n;
}

/* Pigment-like mixing (geometric mean): blue + yellow gives green, not grey. */
static float pmix(float a, float b, float t) { return powf(fmaxf(a, 2.0f), 1.0f - t) * powf(fmaxf(b, 2.0f), t); }

/* ------------------------------------------------------------------- game */
static PG_Tex paint_tex(uint32_t a, uint32_t b, int kind)
{
    PG_Image *im = pg_img_new(64, 64, PG_RGB24(a));
    if (kind == 0) pg_img_stripes(im, 9, 0, PG_RGB24(a), PG_RGB24(b));
    else if (kind == 1) pg_img_gradient_v(im, 0, 0, 64, 64, PG_RGB24(a), PG_RGB24(b));
    else if (kind == 2) { pg_img_frame(im, 0, 0, 64, 64, 5, PG_RGB24(b)); pg_img_rect(im, 14, 20, 36, 4, PG_RGB24(b)); pg_img_rect(im, 14, 32, 36, 4, PG_RGB24(b)); pg_img_rect(im, 14, 44, 24, 4, PG_RGB24(b)); }
    else if (kind == 3) {                                  /* mixing switch: blue and yellow blobs with green where they meet */
        pg_img_frame(im, 0, 0, 64, 64, 4, PG_RGB24(b));
        pg_img_disc(im, 24, 34, 15, PG_RGB24(0x2E7BEA)); pg_img_disc(im, 40, 34, 15, PG_RGB24(0xFFD21F));
        for (int y = 18; y < 50; y++) for (int x = 24; x < 40; x++)
            if (hypotf((float)x - 24, (float)y - 34) < 15 && hypotf((float)x - 40, (float)y - 34) < 15) im->px[y * 64 + x] = PG_RGB24(0x35B84B);
    } else pg_img_frame(im, 0, 0, 64, 64, 4, PG_RGB24(b));
    pg_img_noise(im, 6, 5 + (uint32_t)kind);
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static int init(SDL_Renderer *r)
{
    paper = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, PAPER_W, PAPER_H);
    pix = malloc((size_t)PAPER_W * PAPER_H * sizeof *pix);
    wet = malloc((size_t)PAPER_W * PAPER_H);
    if (!paper || !pix || !wet) pg_fatal("finger-paint: cannot allocate the paper");
    SDL_SetTextureScaleMode(paper, SDL_ScaleModeNearest);
    SDL_SetTextureBlendMode(paper, SDL_BLENDMODE_NONE);
    clear_columns(0, PAPER_W);
    t_wood = paint_tex(0xC98E48, 0xB57A38, 0);
    t_wall = paint_tex(0xBFE6F5, 0xFFE9C2, 1);
    t_pot = paint_tex(0xF4F4F4, 0xB9C0CC, 1);
    t_paint = paint_tex(0xFFFFFF, 0xDDDDDD, 1);
    t_sheet = paint_tex(0xFFFFFF, 0x9FB6D8, 2);
    t_mix = paint_tex(0xFFFFFF, 0x9FB6D8, 3);
    t_plate = paint_tex(0xFFF6E0, 0xD9B98A, 4);
    m_pot = pg_mesh_cylinder(POT_R, 28, 14);
    m_blob = pg_mesh_sphere(1.0f, 12, 8);
    m_bar = pg_mesh_bevel_box(PAPER_W * 0.5f + 20, 10, 16, 5);
    m_post = pg_mesh_bevel_box(10, PAPER_H * 0.5f + 20, 16, 5);
    m_btn = pg_mesh_bevel_box(38, 38, 12, 9);
    m_wall = pg_mesh_quad(700, 400);
    pg3d_light(pg_v3(0.4f, 0.8f, 0.7f), pg_hex(0xB8B2A4), pg_hex(0x9AA2B8), pg_hex(0x6A645C));
    PG_Camera cam = pg3d_camera_2d();
    pg3d_begin(&cam);
    return 0;
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false;
    rainbow_hue = fmodf(rainbow_hue + 1.2f, 360.0f);
    for (int i = 0; i < N_POTS; i++) pot_kick[i] *= 0.90f;
    for (int i = 0; i < 3; i++) size_kick[i] *= 0.90f;
    mix_kick *= 0.90f; new_kick *= 0.90f;
    if (wipe > 0) {                                        /* a clean sheet sweeps across; pixels are really reset, no ghost */
        int a = (WIPE_TICKS - wipe) * PAPER_W / WIPE_TICKS, b = (WIPE_TICKS - wipe + 1) * PAPER_W / WIPE_TICKS;
        clear_columns(a, b);
        wipe--;
    }

    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *f = &t[i];
        Brush *b = &brush[i];
        if (f->state == PG_TOUCH_NONE) { b->on = false; continue; }
        any = true;
        float x = f->x - PAPER_X, y = f->y - PAPER_Y;
        if (f->state == PG_TOUCH_DOWN) {
            b->on = false;
            bool ui = false;
            if (hypotf(f->x - COL_X, f->y - NEW_Y) < 52) { wipe = WIPE_TICKS; new_kick = 1; painted = false; ui = true; pg_sfx_whoosh(0.45f); }
            else if (hypotf(f->x - COL_X, f->y - MIX_Y) < 50) { mixing = !mixing; mix_kick = 1; ui = true; pg_sfx_tap(0.5f); }
            for (int k = 0; k < 3 && !ui; k++)
                if (hypotf(f->x - COL_X, f->y - size_y[k]) < 44) { cur_size = k; size_kick[k] = 1; ui = true; pg_sfx_tap(0.5f); }
            for (int k = 0; k < N_POTS && !ui; k++)
                if (hypotf(f->x - pot_x(k), f->y - POT_Y) < POT_R + 8) { cur_pot = k; pot_kick[k] = 1; ui = true; pg_sfx_tap(0.5f); }
            if (ui || wipe > 0 || x < 0 || y < 0 || x >= PAPER_W || y >= PAPER_H) continue;
            b->on = true; b->pot = cur_pot; b->radius = size_r[cur_size]; b->hue = rainbow_hue + 40.0f * (float)i;
            PG_Color c = pot_color(b->pot, b->hue);
            b->r = c.r; b->g = c.g; b->b = c.b; b->load = 0;
            if (b->pot == POT_FINGER) { float sr, sg, sb, w = sample(x, y, &sr, &sg, &sb); if (w > 0) { b->r = sr; b->g = sg; b->b = sb; b->load = w; } }
            else { stamp(x, y, x, y, b->radius, b->r, b->g, b->b, 1.0f, false); painted = true; }
        } else if (b->on) {
            float ox = f->px - PAPER_X, oy = f->py - PAPER_Y, d = hypotf(x - ox, y - oy);
            if (d > 0.3f) {
                /* look just ahead of the brush, otherwise it only ever finds the paint it laid down a moment ago */
                float ahead = (b->radius + 5.0f) / d, sr = 0, sg = 0, sb = 0;
                float w = sample(x + (x - ox) * ahead, y + (y - oy) * ahead, &sr, &sg, &sb);
                if (b->pot == POT_FINGER) {                /* smudge: carry what is under the finger and drag it along */
                    if (w > 0) {
                        float k = b->load < 0.05f ? 1.0f : 0.35f * w;
                        b->r += (sr - b->r) * k; b->g += (sg - b->g) * k; b->b += (sb - b->b) * k;
                        if (w > b->load) b->load = w;
                    }
                    b->load *= 0.985f;
                    if (b->load > 0.04f) stamp(ox, oy, x, y, b->radius + 4, b->r, b->g, b->b, clampf(0.7f * b->load, 0, 0.7f), true);
                } else {
                    if (b->pot == POT_RAINBOW) { b->hue = fmodf(b->hue + d * 0.35f, 360.0f); PG_Color c = pot_color(POT_RAINBOW, b->hue); if (!mixing) { b->r = c.r; b->g = c.g; b->b = c.b; } }
                    if (mixing) {                          /* the brush picks up wet paint and slowly returns to its own colour */
                        PG_Color c = pot_color(b->pot, b->hue);
                        if (w > 0) { float k = 0.6f * w; b->r = pmix(b->r, sr, k); b->g = pmix(b->g, sg, k); b->b = pmix(b->b, sb, k); }
                        b->r += ((float)c.r - b->r) * 0.012f; b->g += ((float)c.g - b->g) * 0.012f; b->b += ((float)c.b - b->b) * 0.012f;
                    }
                    stamp(ox, oy, x, y, b->radius, b->r, b->g, b->b, 1.0f, false);
                    painted = true;
                }
            }
            if (f->state == PG_TOUCH_UP) b->on = false;
        }
    }
    idle_ticks = any ? 0 : idle_ticks + 1;
}

static void button(float y, PG_Tex tex, float kick, bool lit, float tm)
{
    PG_V3 p = w3(COL_X, y, 0);
    float s = 1.0f + 0.2f * kick + (lit ? 0.04f * sinf(tm * 3.0f) : 0.0f);
    PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, lit ? 14.0f : 6.0f), pg_m4_scale(s, s, 1));
    pg3d_mesh(m_btn, tex, &m, lit ? pg_rgb(255, 255, 255) : pg_rgb(170, 170, 176), 0);
}

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    if (dx1 > dx0) {
        SDL_Rect rc = { dx0, dy0, dx1 - dx0, dy1 - dy0 };
        SDL_UpdateTexture(paper, &rc, pix + dy0 * PAPER_W + dx0, PAPER_W * 4);
        dx0 = dx1 = dy0 = dy1 = 0;
    }
    PG_Camera cam = pg3d_camera_2d();
    pg3d_begin(&cam);
    PG_M4 m = pg_m4_translate(0, 0, -120);
    pg3d_mesh(m_wall, t_wall, &m, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT);
    pg3d_flush(r);

    SDL_Rect dst = { PAPER_X, PAPER_Y, PAPER_W, PAPER_H }, sh = { PAPER_X + 6, PAPER_Y + 8, PAPER_W, PAPER_H };
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 60, 50, 40, 70);
    SDL_RenderFillRect(r, &sh);
    SDL_RenderCopy(r, paper, NULL, &dst);

    float cx = PAPER_X + PAPER_W * 0.5f, cy = PAPER_Y + PAPER_H * 0.5f;
    PG_V3 p = w3(cx, PAPER_Y - 6, 8);              m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_bar, t_wood, &m, pg_rgb(255, 255, 255), 0);
    p = w3(cx, PAPER_Y + PAPER_H + 6, 8);          m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_bar, t_wood, &m, pg_rgb(255, 255, 255), 0);
    p = w3(PAPER_X - 6, cy, 8);                    m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_post, t_wood, &m, pg_rgb(255, 255, 255), 0);
    p = w3(PAPER_X + PAPER_W + 6, cy, 8);          m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_post, t_wood, &m, pg_rgb(255, 255, 255), 0);

    for (int i = 0; i < N_POTS; i++) {                     /* pots; the last one is a bare fingertip for smudging */
        bool sel = i == cur_pot;
        float lift = (sel ? 12.0f + 3.0f * sinf(tm * 4.0f) : 0.0f) + 14.0f * pot_kick[i], sq = 1.0f + 0.18f * pot_kick[i];
        p = w3(pot_x(i), POT_Y - lift, 0);
        pg3d_blob_shadow(p.x, PG_H * 0.5f - (POT_Y + 42), 0, 46, 0.35f);
        m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_x(0.55f), pg_m4_scale(sq, 2.0f - sq, sq)));
        pg3d_mesh(m_pot, t_pot, &m, pg_rgb(255, 255, 255), 0);
        float bw = POT_R * 0.80f;
        PG_M4 mb = i == POT_FINGER ? pg_m4_mul(pg_m4_translate(p.x, p.y + 24, 16), pg_m4_scale(bw * 0.42f, bw * 1.0f, bw * 0.42f))
                                   : pg_m4_mul(pg_m4_translate(p.x, p.y + 12, 16), pg_m4_scale(bw * sq, bw * 0.55f, bw * sq));
        pg3d_mesh(m_blob, t_paint, &mb, pot_color(i, rainbow_hue), 0);
        if (i != POT_FINGER) pg3d_shine(pg_v3(p.x, p.y + 14, 22), POT_R * 0.6f, 0.7f);
        if (sel) pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(p.x, p.y + 62, 30), 28, 28, tm * 2, pg_rgb(255, 232, 110), 0);
    }
    for (int k = 0; k < 3; k++) {                          /* brush sizes: a dot of the real size on a plate */
        bool sel = k == cur_size;
        button(size_y[k], t_plate, size_kick[k], sel, tm);
        p = w3(COL_X, size_y[k], 30);
        float dsz = size_r[k] * 2.0f * (1.0f + 0.2f * size_kick[k]);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), p, dsz, dsz, 0, pot_color(cur_pot == POT_FINGER ? 6 : cur_pot, rainbow_hue), PG3D_NOFOG);
    }
    button(MIX_Y, t_mix, mix_kick, mixing, tm);
    if (mixing) pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), w3(COL_X + 30, MIX_Y - 30, 34), 24, 24, tm * 2, pg_rgb(255, 232, 110), 0);
    button(NEW_Y, t_sheet, new_kick, true, tm);

    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (brush[i].on && t[i].state != PG_TOUCH_NONE)
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), w3(t[i].x, t[i].y, 30), 60, 60, 0, pg_rgba((uint8_t)brush[i].r, (uint8_t)brush[i].g, (uint8_t)brush[i].b, 110), PG3D_ADDITIVE);
    if (!painted && idle_ticks > 120) {                    /* a star scribbles where to paint */
        float a = tm * 1.6f, hx = cx + 220.0f * sinf(a), hy = cy + 70.0f * sinf(a * 2.0f);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), w3(hx, hy, 34), 54, 54, tm * 2, pg_rgb(255, 224, 96), 0);
    }
    pg3d_end(r);
}

static void shutdown(void)
{
    if (paper) SDL_DestroyTexture(paper);
    free(pix); free(wet);
    paper = NULL; pix = NULL; wet = NULL;
    pg_mesh_free(m_pot); pg_mesh_free(m_blob); pg_mesh_free(m_bar); pg_mesh_free(m_post); pg_mesh_free(m_btn); pg_mesh_free(m_wall);
}

static const PG_Game game = { "finger-paint", "Finger Paint", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }

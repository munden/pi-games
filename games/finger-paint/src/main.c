/* finger-paint - a big sheet of paper on a wooden easel and a row of paint pots. Every finger paints; up to ten at once.
 *
 * The paper is a persistent render-target texture: new paint is stamped into it as fingers move, so the cost per frame
 * is only the new strokes. The easel frame, the paint pots and the "new paper" button are pg3d meshes drawn around it.
 * Tap a pot to choose the colour for the fingers that touch the paper next (the rainbow pot changes colour as you go).
 * Tap the paper-stack button for a clean sheet. Nothing else to learn.
 */
#include "pg3d.h"

#define PAPER_X 30
#define PAPER_Y 18
#define PAPER_W 900
#define PAPER_H 408
#define N_POTS  8                 /* 7 colours + rainbow */
#define POT_Y   484.0f
#define POT_R   42.0f
#define BTN_X   894.0f
#define BTN_Y   484.0f
#define MAX_SEG 512

typedef struct { float x0, y0, x1, y1, w; PG_Color c; } Seg;
typedef struct { bool on; float w, hue; int pot; } Brush;

static const uint32_t pot_rgb[N_POTS] = { 0xE8312F, 0xFF8A1E, 0xFFD21F, 0x35B84B, 0x2E7BEA, 0x8A4BD8, 0x6B4226, 0xFFFFFF };
static SDL_Texture *paper;
static bool paper_ready;
static Seg segs[MAX_SEG];
static int n_seg;
static Brush brush[PG_MAX_TOUCH];
static int cur_pot = 4, wipe_ticks, idle_ticks, last_swish;
static float pot_kick[N_POTS], btn_kick, rainbow_hue;
static bool painted;

static PG_Mesh *m_pot, *m_paint, *m_bar, *m_post, *m_btn, *m_wall;
static PG_Tex t_pot, t_paint, t_wood, t_wall, t_sheet;

static float pot_x(int i) { return 78.0f + 98.0f * (float)i; }
static PG_Color pot_color(int i, float hue) { return i == N_POTS - 1 ? pg_hsv(hue, 0.85f, 1.0f) : pg_hex(pot_rgb[i]); }
static PG_V3 w3(float cx, float cy, float z) { return pg_v3(cx - PG_W * 0.5f, PG_H * 0.5f - cy, z); }

static PG_Tex paint_tex(uint32_t a, uint32_t b, int kind)
{
    PG_Image *im = pg_img_new(64, 64, PG_RGB24(a));
    if (kind == 0) pg_img_stripes(im, 9, 0, PG_RGB24(a), PG_RGB24(b));                 /* wood planks */
    else if (kind == 1) pg_img_gradient_v(im, 0, 0, 64, 64, PG_RGB24(a), PG_RGB24(b)); /* shaded pot / wall */
    else { pg_img_frame(im, 0, 0, 64, 64, 5, PG_RGB24(b)); pg_img_rect(im, 14, 20, 36, 4, PG_RGB24(b)); pg_img_rect(im, 14, 32, 36, 4, PG_RGB24(b)); pg_img_rect(im, 14, 44, 24, 4, PG_RGB24(b)); }
    pg_img_noise(im, 7, 5 + (uint32_t)kind);
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static int init(SDL_Renderer *r)
{
    paper = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, PAPER_W, PAPER_H);
    if (!paper) pg_fatal("finger-paint: paper texture: %s", SDL_GetError());
    SDL_SetTextureScaleMode(paper, SDL_ScaleModeNearest);
    t_wood = paint_tex(0xC98E48, 0xB57A38, 0);
    t_wall = paint_tex(0xBFE6F5, 0xFFE9C2, 1);
    t_pot = paint_tex(0xF4F4F4, 0xB9C0CC, 1);
    t_paint = paint_tex(0xFFFFFF, 0xDDDDDD, 1);
    t_sheet = paint_tex(0xFFFFFF, 0x9FB6D8, 2);
    m_pot = pg_mesh_cylinder(POT_R, 30, 14);
    m_paint = pg_mesh_sphere(POT_R * 0.80f, 12, 8);
    m_bar = pg_mesh_bevel_box(PAPER_W * 0.5f + 22, 11, 16, 5);
    m_post = pg_mesh_bevel_box(11, PAPER_H * 0.5f + 22, 16, 5);
    m_btn = pg_mesh_bevel_box(40, 40, 14, 9);
    m_wall = pg_mesh_quad(700, 400);
    pg3d_light(pg_v3(0.4f, 0.8f, 0.7f), pg_hex(0xB8B2A4), pg_hex(0x9AA2B8), pg_hex(0x6A645C));
    PG_Camera cam = pg3d_camera_2d();
    pg3d_begin(&cam);
    idle_ticks = 60;
    return 0;
}

static void add_seg(float x0, float y0, float x1, float y1, float w, PG_Color c)
{
    if (n_seg < MAX_SEG) segs[n_seg++] = (Seg){ x0 - PAPER_X, y0 - PAPER_Y, x1 - PAPER_X, y1 - PAPER_Y, w, c };
}

static bool on_paper(float x, float y) { return x >= PAPER_X && x < PAPER_X + PAPER_W && y >= PAPER_Y && y < PAPER_Y + PAPER_H; }

static void update(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false;
    rainbow_hue = fmodf(rainbow_hue + 1.2f, 360.0f);
    for (int i = 0; i < N_POTS; i++) pot_kick[i] *= 0.90f;
    btn_kick *= 0.90f;
    if (wipe_ticks > 0) wipe_ticks--;

    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *f = &t[i];
        Brush *b = &brush[i];
        if (f->state == PG_TOUCH_NONE) { b->on = false; continue; }
        any = true;
        if (f->state == PG_TOUCH_DOWN) {
            b->on = false;
            if (hypotf(f->x - BTN_X, f->y - BTN_Y) < 62) {                       /* new paper */
                wipe_ticks = 30; btn_kick = 1; painted = false; n_seg = 0;
                pg_sfx_whoosh(0.5f); pg_sfx_chime(6, 0.4f);
                continue;
            }
            bool pot_hit = false;
            for (int k = 0; k < N_POTS; k++)
                if (hypotf(f->x - pot_x(k), f->y - POT_Y) < POT_R + 10) { cur_pot = k; pot_kick[k] = 1; pot_hit = true; pg_sfx_chime(k, 0.6f); }
            if (pot_hit || !on_paper(f->x, f->y) || wipe_ticks > 0) continue;
            b->on = true; b->pot = cur_pot; b->w = 20; b->hue = rainbow_hue + 40.0f * (float)i;
            add_seg(f->x, f->y, f->x, f->y, 22, pot_color(b->pot, b->hue));
            pg_sfx_chime(b->pot + 2, 0.35f);
            painted = true;
        } else if (b->on) {
            float d = hypotf(f->x - f->px, f->y - f->py);
            if (d > 0.5f) {
                float target = 24.0f - d * 0.45f;                                   /* fast strokes thin out like real paint */
                if (target < 9) target = 9;
                b->w += (target - b->w) * 0.25f;
                b->hue = fmodf(b->hue + d * 0.35f, 360.0f);
                add_seg(f->px, f->py, f->x, f->y, b->w, pot_color(b->pot, b->hue));
                if (d > 4 && (int)pg_ticks() - last_swish > 9) { last_swish = (int)pg_ticks(); pg_tone(PG_WAVE_NOISE, 500 + d * 20, 300, 90, 0.05f); }
            }
            if (f->state == PG_TOUCH_UP) b->on = false;
        }
    }
    idle_ticks = any ? 0 : idle_ticks + 1;
}

static void stamp_strokes(SDL_Renderer *r)
{
    if (!paper_ready || wipe_ticks > 0) {
        SDL_SetRenderTarget(r, paper);
        if (!paper_ready) { SDL_SetRenderDrawColor(r, 252, 250, 244, 255); SDL_RenderClear(r); paper_ready = true; }
        else pg_rect(r, PAPER_W * 0.5f, PAPER_H * 0.5f, PAPER_W, PAPER_H, 0, pg_rgba(252, 250, 244, 46));   /* soft fade to clean */
        SDL_SetRenderTarget(r, pg_canvas());
    }
    if (n_seg == 0) return;
    SDL_SetRenderTarget(r, paper);
    for (int i = 0; i < n_seg; i++) {
        const Seg *s = &segs[i];
        pg_line(r, s->x0, s->y0, s->x1, s->y1, s->w, s->c);
        pg_line(r, s->x0 - s->w * 0.18f, s->y0 - s->w * 0.18f, s->x1 - s->w * 0.18f, s->y1 - s->w * 0.18f, s->w * 0.45f,
                pg_alpha(pg_color_lerp(s->c, pg_rgb(255, 255, 255), 0.35f), 0.55f));     /* wet highlight streak */
    }
    n_seg = 0;
    SDL_SetRenderTarget(r, pg_canvas());
}

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    stamp_strokes(r);

    PG_Camera cam = pg3d_camera_2d();
    pg3d_begin(&cam);
    PG_M4 m = pg_m4_translate(0, 0, -120);
    pg3d_mesh(m_wall, t_wall, &m, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT);
    pg3d_flush(r);

    SDL_Rect dst = { PAPER_X, PAPER_Y, PAPER_W, PAPER_H };
    SDL_SetRenderDrawColor(r, 60, 50, 40, 70);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_Rect sh = { PAPER_X + 6, PAPER_Y + 8, PAPER_W, PAPER_H };
    SDL_RenderFillRect(r, &sh);                                                         /* drop shadow under the sheet */
    SDL_RenderCopy(r, paper, NULL, &dst);

    /* easel frame */
    float cx = PAPER_X + PAPER_W * 0.5f, cy = PAPER_Y + PAPER_H * 0.5f;
    PG_V3 p = w3(cx, PAPER_Y - 6, 8);              m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_bar, t_wood, &m, pg_rgb(255, 255, 255), 0);
    p = w3(cx, PAPER_Y + PAPER_H + 6, 8);          m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_bar, t_wood, &m, pg_rgb(255, 255, 255), 0);
    p = w3(PAPER_X - 6, cy, 8);                    m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_post, t_wood, &m, pg_rgb(255, 255, 255), 0);
    p = w3(PAPER_X + PAPER_W + 6, cy, 8);          m = pg_m4_translate(p.x, p.y, p.z); pg3d_mesh(m_post, t_wood, &m, pg_rgb(255, 255, 255), 0);

    /* paint pots */
    for (int i = 0; i < N_POTS; i++) {
        bool sel = i == cur_pot;
        float lift = (sel ? 12.0f + 3.0f * sinf(tm * 4.0f) : 0.0f) + 14.0f * pot_kick[i];
        float sq = 1.0f + 0.18f * pot_kick[i];
        PG_Color c = pot_color(i, rainbow_hue + 0.0f);
        p = w3(pot_x(i), POT_Y - lift, 0);
        pg3d_blob_shadow(p.x, PG_H * 0.5f - (POT_Y + 44), 0, 50, 0.35f);
        m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_x(0.55f), pg_m4_scale(sq, 2.0f - sq, sq)));
        pg3d_mesh(m_pot, t_pot, &m, pg_rgb(255, 255, 255), 0);
        PG_M4 mp = pg_m4_mul(pg_m4_translate(p.x, p.y + 12, 16), pg_m4_scale(sq, 0.55f, sq));
        pg3d_mesh(m_paint, t_paint, &mp, c, 0);
        pg3d_shine(pg_v3(p.x, p.y + 14, 22), POT_R * 0.6f, 0.7f);
        if (sel) pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(p.x, p.y + 62, 30), 30, 30, tm * 2, pg_rgb(255, 232, 110), 0);
    }
    /* new-paper button */
    p = w3(BTN_X, BTN_Y, 0);
    float bs = 1.0f + 0.2f * btn_kick + 0.03f * sinf(tm * 3.0f);
    m = pg_m4_mul(pg_m4_translate(p.x, p.y + 6 * btn_kick, 10), pg_m4_mul(pg_m4_rot_z(0.08f * sinf(tm * 1.7f)), pg_m4_scale(bs, bs, 1)));
    pg3d_mesh(m_btn, t_sheet, &m, pg_rgb(255, 255, 255), 0);

    /* finger glows and the idle hint */
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (brush[i].on && t[i].state != PG_TOUCH_NONE) {
            PG_V3 g = w3(t[i].x, t[i].y, 30);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), g, 70, 70, 0, pg_alpha(pot_color(brush[i].pot, brush[i].hue), 0.5f), PG3D_ADDITIVE);
        }
    if (!painted && idle_ticks > 120) {                                                 /* a star scribbles where to paint */
        float a = tm * 1.6f, hx = cx + 220.0f * sinf(a), hy = cy + 70.0f * sinf(a * 2.0f);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), w3(hx, hy, 30), 110, 110, 0, pg_alpha(pot_color(cur_pot, rainbow_hue), 0.6f), PG3D_ADDITIVE);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), w3(hx, hy, 34), 54, 54, tm * 2, pg_rgb(255, 224, 96), 0);
    }
    pg3d_end(r);
}

static void shutdown(void)
{
    if (paper) SDL_DestroyTexture(paper);
    paper = NULL; paper_ready = false;
    pg_mesh_free(m_pot); pg_mesh_free(m_paint); pg_mesh_free(m_bar); pg_mesh_free(m_post); pg_mesh_free(m_btn); pg_mesh_free(m_wall);
}

static const PG_Game game = { "finger-paint", "Finger Paint", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }

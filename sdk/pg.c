/* pg.c - Pi Games SDK runtime: SDL setup, fixed-step loop, touch, headless mode, screenshots.
 *
 * Design notes
 *  - Every game draws into one fixed 960x540 render-target texture (the "canvas"). The
 *    SDK scales it to the real output (2x on 1080p, bilinear). This keeps physical sizes
 *    identical in every game and makes screenshots deterministic. A game may opt in to a
 *    native 1920x1080 canvas (PG_Game.canvas_scale = 2): coordinates stay in 960x540 units
 *    through a render scale of 2, and on a 1080p display the canvas is shown 1:1.
 *  - Touch is the only required input. Contacts are normalised, optionally corrected by
 *    a 2x3 affine calibration, mapped through the letterbox rect to canvas pixels and run
 *    through a small state machine that guarantees DOWN / HELD / UP are each seen by update().
 *  - --headless uses the dummy SDL drivers and a software renderer on a plain surface, runs
 *    exactly one tick per frame without sleeping and seeds the RNG, so make check is fast
 *    and reproducible on any build machine.
 */
#include "pg_internal.h"
#include "pg_padinfo.h"
#include "pg3d.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define GATE_BOX    96            /* px square in each top corner */
#define GATE_TICKS  120           /* hold both corners this long (2 s) to leave the game */
#define MOUSE_FINGER   ((int64_t)-1)
#define SCRIPT_FINGER  ((int64_t)1000000)
#define REMOTE_FINGER  ((int64_t)2000000)

static struct {
    const PG_Game *game;
    SDL_Window    *win;
    SDL_Renderer  *ren;
    SDL_Texture   *canvas;
    int            cscale;              /* canvas pixels per 960x540 unit: 1, or 2 (opt-in native 1080p) */
    SDL_Surface   *hsurf;               /* headless render surface */
    bool headless, fullscreen, windowed, show_fps, calibrate, setup, info_only;
    bool vsync, mouse_touch, quit, kms, seed_set, evdev, hide_cursor;
    uint32_t max_frames, seed;
    const char *script_path, *shot_path, *icon_path;
    uint64_t tick;
    int   out_w, out_h;
    SDL_FRect dest;
    float scale;
    float frame_ms;
    double work_acc_ms;                 /* update ms accumulated for the current frame */
    double stat_sum, stat_max, stat_upd, stat_3d; uint32_t stat_n; uint64_t stat_tris, stat_tris_max;
    int   gate_ticks;
    double fps_t0; uint32_t fps_frames; double fps_work;
} G;

/* ------------------------------------------------------------------ logging */
void pg_log(const char *fmt, ...)
{
    va_list ap;
    fputs("[pg] ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void pg_fatal(const char *fmt, ...)
{
    va_list ap;
    fputs("[pg] FATAL: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    if (SDL_WasInit(0)) SDL_Quit();
    exit(2);
}

static double now_s(void) { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }

/* ------------------------------------------------------------------- random */
static uint32_t rng_state = 2463534242u;
void     pg_srand(uint32_t seed) { rng_state = seed ? seed : 0x9E3779B9u; for (int i = 0; i < 4; i++) (void)pg_rand(); }
uint32_t pg_rand(void) { uint32_t x = rng_state; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng_state = x; }
float    pg_randf(void) { return (float)(pg_rand() >> 8) * (1.0f / 16777216.0f); }
float    pg_rand_range(float lo, float hi) { return lo + (hi - lo) * pg_randf(); }
int      pg_rand_int(int lo, int hi) { return hi <= lo ? lo : lo + (int)(pg_rand() % (uint32_t)(hi - lo + 1)); }

/* ------------------------------------------------------------------- colors */
PG_Color pg_hsv(float h, float s, float v)
{
    h = fmodf(h, 360.0f); if (h < 0) h += 360.0f;
    float c = v * s, x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f)), m = v - c, r = 0, g = 0, b = 0;
    if      (h < 60)  { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else              { r = c; b = x; }
    return pg_rgb((uint8_t)((r + m) * 255.0f + 0.5f), (uint8_t)((g + m) * 255.0f + 0.5f), (uint8_t)((b + m) * 255.0f + 0.5f));
}

PG_Color pg_color_lerp(PG_Color a, PG_Color b, float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return pg_rgba((uint8_t)(a.r + (b.r - a.r) * t + 0.5f), (uint8_t)(a.g + (b.g - a.g) * t + 0.5f),
                   (uint8_t)(a.b + (b.b - a.b) * t + 0.5f), (uint8_t)(a.a + (b.a - a.a) * t + 0.5f));
}

/* ------------------------------------------------------------ simple getters */
uint64_t     pg_ticks(void)     { return G.tick; }
float        pg_time(void)      { return (float)G.tick * PG_DT; }
float        pg_frame_ms(void)  { return G.frame_ms; }

/* ---- the small FPS readout, top left --------------------------------------------------------------------------
 * For the grown-up tuning the Pi, not for the child: off unless the file ~/.config/pi-games/fps exists ("pg fps on")
 * or PG_FPS=1. Shows the frames presented in the last second and, when the Pi is overclocked (its top CPU speed is
 * above the stock 1000 MHz of the Zero 2 W), the CPU temperature. Both files are read once a second, never per frame. */
static struct { int on; double t0; int frames, fps, temp, oc; } hud = { -1, 0, 0, 0, 0, 0 };

static long hud_read_long(const char *path)
{
    long v = -1;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    if (fscanf(f, "%ld", &v) != 1) v = -1;
    fclose(f);
    return v;
}

static void hud_draw(SDL_Renderer *r)
{
    if (hud.on < 0) {
        const char *e = getenv("PG_FPS"), *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
        char path[600];
        if (x && *x) snprintf(path, sizeof path, "%s/pi-games/fps", x);
        else snprintf(path, sizeof path, "%s/.config/pi-games/fps", h && *h ? h : ".");
        hud.on = e ? atoi(e) != 0 : 0;
        if (!e) { FILE *f = fopen(path, "r"); if (f) { hud.on = 1; fclose(f); } }
        if (G.headless && !e) hud.on = 0;                 /* screenshots and tests stay clean */
        hud.oc = hud_read_long("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq") > 1000000;
        hud.t0 = now_s();
    }
    if (!hud.on) return;
    hud.frames++;
    double t = now_s();
    if (t - hud.t0 >= 1.0) {
        hud.fps = (int)((double)hud.frames / (t - hud.t0) + 0.5);
        hud.frames = 0; hud.t0 = t;
        if (hud.oc) { long m = hud_read_long("/sys/class/thermal/thermal_zone0/temp"); hud.temp = m > 0 ? (int)(m / 1000) : 0; }
    }
    char txt[32];
    if (hud.oc && hud.temp > 0) snprintf(txt, sizeof txt, "%d FPS %dC", hud.fps, hud.temp);
    else snprintf(txt, sizeof txt, "%d FPS", hud.fps);
    float w = (float)pg_text_width_px(txt, 2) + 8;
    pg_rect(r, 4 + w * 0.5f, 13, w, 20, 0, pg_rgba(0, 0, 0, 150));
    pg_text(r, 8, 6, 2, hud.oc && hud.temp >= 75 ? pg_rgb(255, 110, 60) : pg_rgb(255, 235, 90), "%s", txt);
}

void         pg_quit(void)      { G.quit = true; }
SDL_Texture *pg_canvas(void)    { return G.canvas; }
int  pg_canvas_scale(void)      { return G.cscale > 1 ? G.cscale : 1; }
void pg_canvas_restore(SDL_Renderer *r)
{
    SDL_SetRenderTarget(r, G.canvas);
    if (G.cscale > 1) SDL_RenderSetScale(r, (float)G.cscale, (float)G.cscale);   /* a new target resets the scale to 1 */
}

/* ====================================================================== saves */
static bool save_path(const char *name, char *out, size_t n, bool make_dirs)
{
    if (!name || !*name || strlen(name) > 32 || !G.game || !G.game->id) return false;
    for (const char *q = name; *q; q++) if (!(isalnum((unsigned char)*q) || *q == '-' || *q == '_')) return false;
    const char *d = getenv("PG_SAVE_DIR");
    char dir[560];
    if (d && *d) snprintf(dir, sizeof dir, "%s", d);
    else if (G.headless) return false;
    else {
        const char *x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
        if (x && *x) snprintf(dir, sizeof dir, "%s/pi-games/saves/%s", x, G.game->id);
        else if (h && *h) snprintf(dir, sizeof dir, "%s/.local/share/pi-games/saves/%s", h, G.game->id);
        else return false;
    }
    if (make_dirs) {
        char tmp[580]; snprintf(tmp, sizeof tmp, "%s/", dir);
        for (char *q = tmp + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(tmp, 0755); *q = '/'; }
    }
    return snprintf(out, n, "%s/%s.sav", dir, name) < (int)n;
}

bool pg_save(const char *name, const void *data, size_t size)
{
    char path[640], tmp[660];
    if (!data || size == 0 || size > 4096 || !save_path(name, path, sizeof path, true)) return false;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (ok) ok = rename(tmp, path) == 0;
    if (!ok) remove(tmp);
    return ok;
}

bool pg_load(const char *name, void *data, size_t size)
{
    char path[640];
    if (!data || size == 0 || size > 4096 || !save_path(name, path, sizeof path, false)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    unsigned char buf[4097];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n != size) return false;
    memcpy(data, buf, size);
    return true;
}

/* ====================================================================== touch */
typedef struct {
    bool    mapped;                 /* an SDL finger currently feeds this slot */
    int64_t finger;
    bool    down_pending, up_pending;
    float   rx, ry;                 /* latest canvas position */
    float   ddx, ddy;               /* device-normalised position at DOWN, before calibration (for --calibrate) */
} RawSlot;

static RawSlot  raw[PG_MAX_TOUCH];
static PG_Touch touch[PG_MAX_TOUCH];

/* 2x3 affine: device-normalised -> screen-normalised. Identity unless calibrated. */
static float cal[6] = { 1, 0, 0, 0, 1, 0 };
static bool  cal_on;
static char  cal_path[600];

static void cal_resolve_path(void)
{
    const char *e = getenv("PG_TOUCH_CAL");
    if (e && *e) { snprintf(cal_path, sizeof cal_path, "%s", e); return; }
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x)      snprintf(cal_path, sizeof cal_path, "%s/pi-games/touch.cal", x);
    else if (h && *h) snprintf(cal_path, sizeof cal_path, "%s/.config/pi-games/touch.cal", h);
    else              cal_path[0] = 0;
}

static bool cal_sane(const float *c)
{
    float det = c[0] * c[4] - c[1] * c[3];
    return fabsf(det) > 0.3f && fabsf(det) < 3.0f && fabsf(c[2]) < 1.5f && fabsf(c[5]) < 1.5f;
}

static void cal_load(void)
{
    cal_resolve_path();
    if (!cal_path[0]) return;
    FILE *f = fopen(cal_path, "r");
    if (!f) return;
    float c[6];
    int n = fscanf(f, "%f %f %f %f %f %f", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]);
    fclose(f);
    if (n == 6 && cal_sane(c)) { memcpy(cal, c, sizeof cal); cal_on = true; pg_log("touch calibration loaded from %s", cal_path); }
    else pg_log("ignoring bad touch calibration file %s", cal_path);
}

static bool cal_save(const float *c)
{
    if (!cal_path[0]) return false;
    char tmp[620];
    snprintf(tmp, sizeof tmp, "%s", cal_path);
    for (char *p = tmp + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    FILE *f = fopen(cal_path, "w");
    if (!f) return false;
    fprintf(f, "%.6f %.6f %.6f %.6f %.6f %.6f\n", c[0], c[1], c[2], c[3], c[4], c[5]);
    return fclose(f) == 0;
}

/* Display fit: how far the picture is pulled in from each edge of the video output (fractions of the output size:
 * left, top, right, bottom). Set by --setup when the monitor crops or shifts the picture. All zero = normal letterbox fit. */
static float fit[4];
static bool  fit_on;
static char  fit_path[620];

static void fit_load(void)
{
    if (!cal_path[0]) return;
    snprintf(fit_path, sizeof fit_path, "%s.fit", cal_path);
    FILE *f = fopen(fit_path, "r");
    if (!f) return;
    float v[4];
    int n = fscanf(f, "%f %f %f %f", &v[0], &v[1], &v[2], &v[3]);
    fclose(f);
    bool ok = n == 4;
    for (int k = 0; ok && k < 4; k++) ok = v[k] >= 0.0f && v[k] <= 0.25f;
    if (ok) { memcpy(fit, v, sizeof fit); fit_on = true; pg_log("display fit loaded from %s", fit_path); }
    else pg_log("ignoring bad display fit file %s", fit_path);
}

static bool fit_save(void)
{
    if (!fit_path[0]) return false;
    char tmp[640];
    snprintf(tmp, sizeof tmp, "%s", fit_path);
    for (char *q = tmp + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(tmp, 0755); *q = '/'; }
    FILE *f = fopen(fit_path, "w");
    if (!f) return false;
    fprintf(f, "%.5f %.5f %.5f %.5f\n", fit[0], fit[1], fit[2], fit[3]);
    return fclose(f) == 0;
}

static void norm_to_canvas(float nx, float ny, bool use_cal, float *ox, float *oy)
{
    if (use_cal && cal_on) {
        float ax = cal[0] * nx + cal[1] * ny + cal[2];
        float ay = cal[3] * nx + cal[4] * ny + cal[5];
        nx = ax; ny = ay;
    }
    float cx = (nx * (float)G.out_w - G.dest.x) * (float)PG_W / G.dest.w;
    float cy = (ny * (float)G.out_h - G.dest.y) * (float)PG_H / G.dest.h;
    cx = cx < 0 ? 0 : cx > PG_W - 1 ? PG_W - 1 : cx;
    cy = cy < 0 ? 0 : cy > PG_H - 1 ? PG_H - 1 : cy;
    *ox = cx; *oy = cy;
}

static int slot_find(int64_t finger)
{
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (raw[i].mapped && raw[i].finger == finger) return i;
    return -1;
}

static int slot_alloc(void)
{
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (!raw[i].mapped && !raw[i].down_pending && !raw[i].up_pending && touch[i].state == PG_TOUCH_NONE) return i;
    return -1;
}

static void touch_down(int64_t finger, float nx, float ny, bool use_cal)
{
    if (slot_find(finger) >= 0) return;
    int i = slot_alloc();
    if (i < 0) return;                       /* more than 16 blobs: ignore the rest */
    RawSlot *s = &raw[i];
    s->mapped = true; s->finger = finger; s->down_pending = true; s->ddx = nx; s->ddy = ny;
    norm_to_canvas(nx, ny, use_cal, &s->rx, &s->ry);
}

static void touch_move(int64_t finger, float nx, float ny, bool use_cal)
{
    int i = slot_find(finger);
    if (i >= 0) norm_to_canvas(nx, ny, use_cal, &raw[i].rx, &raw[i].ry);
}

static void touch_up(int64_t finger, float nx, float ny, bool use_cal)
{
    int i = slot_find(finger);
    if (i < 0) return;
    norm_to_canvas(nx, ny, use_cal, &raw[i].rx, &raw[i].ry);
    raw[i].mapped = false;
    raw[i].up_pending = true;
}

/* Called once at the start of every update tick. */
static void touch_tick_begin(void)
{
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        PG_Touch *t = &touch[i];
        RawSlot  *s = &raw[i];
        t->px = t->x; t->py = t->y;
        if (t->state == PG_TOUCH_UP)        t->state = PG_TOUCH_NONE;
        else if (t->state == PG_TOUCH_DOWN) t->state = PG_TOUCH_HELD;

        if (t->state == PG_TOUCH_HELD) {
            t->x = s->rx; t->y = s->ry;
            t->ticks++;
            if (s->up_pending) { t->state = PG_TOUCH_UP; s->up_pending = false; }
            float vx = (t->x - t->px) / PG_DT, vy = (t->y - t->py) / PG_DT;
            t->vx = 0.6f * t->vx + 0.4f * vx;
            t->vy = 0.6f * t->vy + 0.4f * vy;
        } else if (t->state == PG_TOUCH_NONE && s->down_pending) {
            s->down_pending = false;
            t->id = i; t->state = PG_TOUCH_DOWN; t->ticks = 0;
            t->x = t->px = t->sx = s->rx;
            t->y = t->py = t->sy = s->ry;
            t->vx = t->vy = 0;
        }
    }
}

const PG_Touch *pg_touches(void) { return touch; }
int pg_touch_count(void)
{
    int n = 0;
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (touch[i].state != PG_TOUCH_NONE) n++;
    return n;
}

/* ============================================================== touch script */
enum { EV_DOWN, EV_MOVE, EV_UP, EV_PAD_AXIS, EV_PAD_BTN, EV_PAD_ON, EV_PAD_BATTERY };
typedef struct { uint32_t tick, order; int slot, type; float x, y; } ScriptEv;
static ScriptEv *sev; static size_t sev_n, sev_cap, sev_next;

static void sev_add(uint32_t tick, int slot, int type, float x, float y)
{
    if (sev_n == sev_cap) {
        sev_cap = sev_cap ? sev_cap * 2 : 1024;
        sev = realloc(sev, sev_cap * sizeof *sev);
        if (!sev) pg_fatal("out of memory (touch script)");
    }
    sev[sev_n] = (ScriptEv){ tick, (uint32_t)sev_n, slot, type, x, y };
    sev_n++;
}

static int sev_cmp(const void *a, const void *b)
{
    const ScriptEv *x = a, *y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    return x->order < y->order ? -1 : x->order > y->order;
}

static void script_drag(uint32_t t, int dur, int slot, float x0, float y0, float x1, float y1)
{
    if (dur < 2) dur = 2;
    sev_add(t, slot, EV_DOWN, x0, y0);
    for (int k = 1; k < dur; k++) {
        float f = (float)k / (float)dur;
        sev_add(t + (uint32_t)k, slot, EV_MOVE, x0 + (x1 - x0) * f, y0 + (y1 - y0) * f);
    }
    sev_add(t + (uint32_t)dur, slot, EV_UP, x1, y1);
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* scripted controllers: `pad` lines in a touch script drive pg_pad() when no real controller sits in that slot */
static struct { bool on; float ax[6]; uint32_t held; int bat; } spad[4];   /* bat: 0 = default (env or unknown), else battery % + 2 */
static int pad_axis_code(const char *n)
{
    static const char *const names[6] = { "lx", "ly", "rx", "ry", "lt", "rt" };
    for (int i = 0; i < 6; i++) if (!strcmp(n, names[i])) return i;
    return -1;
}
static uint32_t pad_btn_bit(const char *n)
{
    static const struct { const char *n; uint32_t bit; } m[] = {
        { "a", PG_PAD_A }, { "b", PG_PAD_B }, { "x", PG_PAD_X }, { "y", PG_PAD_Y }, { "lb", PG_PAD_LB }, { "rb", PG_PAD_RB },
        { "back", PG_PAD_BACK }, { "start", PG_PAD_START }, { "up", PG_PAD_UP }, { "down", PG_PAD_DOWN },
        { "left", PG_PAD_LEFT }, { "right", PG_PAD_RIGHT }, { "ls", PG_PAD_LSTICK }, { "rs", PG_PAD_RSTICK } };
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) if (!strcmp(n, m[i].n)) return m[i].bit;
    return 0;
}

static void script_load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) pg_fatal("cannot open touch script %s", path);
    char line[256];
    int ln = 0;
    while (fgets(line, sizeof line, f)) {
        ln++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char cmd[16];
        if (sscanf(line, "%15s", cmd) != 1) continue;
        unsigned t; int d, s, n; float a, b, c, e, g, h;
        const char *args = line + strcspn(line, " \t");
        char w1[16], w2[16];
        if (!strcmp(cmd, "pad")) {                    /* pad T IDX axis NAME V | pad T IDX down|up|press NAME */
            bool ok = false;
            if (sscanf(args, "%u %d %15s %15s", &t, &s, w1, w2) == 3 && s >= 0 && s < 4 && (!strcmp(w1, "on") || !strcmp(w1, "off"))) {
                sev_add(t, s, EV_PAD_ON, 0, !strcmp(w1, "on") ? 1.0f : 0.0f); ok = true;           /* pad T IDX on|off: plug / unplug the scripted pad */
            } else if (sscanf(args, "%u %d %15s %d", &t, &s, w1, &n) == 4 && s >= 0 && s < 4 && !strcmp(w1, "battery")) {
                sev_add(t, s, EV_PAD_BATTERY, 0, (float)(n < -1 ? -1 : n > 100 ? 100 : n)); ok = true;   /* pad T IDX battery 0..100 (-1 unknown) */
            } else if (sscanf(args, "%u %d %15s %15s %f", &t, &s, w1, w2, &a) >= 4 && s >= 0 && s < 4) {
                if (!strcmp(w1, "axis") && pad_axis_code(w2) >= 0 && sscanf(args, "%u %d %15s %15s %f", &t, &s, w1, w2, &a) == 5) {
                    sev_add(t, s, EV_PAD_AXIS, (float)pad_axis_code(w2), a < -1 ? -1 : a > 1 ? 1 : a); ok = true;
                } else if (pad_btn_bit(w2)) {
                    float bit = (float)pad_btn_bit(w2);
                    if (!strcmp(w1, "down")) { sev_add(t, s, EV_PAD_BTN, bit, 1); ok = true; }
                    else if (!strcmp(w1, "up")) { sev_add(t, s, EV_PAD_BTN, bit, 0); ok = true; }
                    else if (!strcmp(w1, "press")) { sev_add(t, s, EV_PAD_BTN, bit, 1); sev_add(t + 4, s, EV_PAD_BTN, bit, 0); ok = true; }
                }
            }
            if (!ok) { fclose(f); pg_fatal("touch script %s line %d: cannot parse pad line", path, ln); }
        } else if (!strcmp(cmd, "tap") && sscanf(args, "%u %d %f %f", &t, &s, &a, &b) == 4) {
            sev_add(t, s, EV_DOWN, a, b); sev_add(t + 4, s, EV_UP, a, b);
        } else if (!strcmp(cmd, "hold") && sscanf(args, "%u %d %d %f %f", &t, &d, &s, &a, &b) == 5) {
            sev_add(t, s, EV_DOWN, a, b); sev_add(t + (uint32_t)(d < 2 ? 2 : d), s, EV_UP, a, b);
        } else if (!strcmp(cmd, "drag") && sscanf(args, "%u %d %d %f %f %f %f", &t, &d, &s, &a, &b, &c, &e) == 7) {
            script_drag(t, d, s, a, b, c, e);
        } else if (!strcmp(cmd, "wave") && sscanf(args, "%u %d %d %f %f %f %f", &t, &d, &s, &a, &b, &c, &e) == 7) {
            if (d < 2) d = 2;
            sev_add(t, s, EV_DOWN, a + c, b);
            for (int k = 1; k < d; k++) {
                float ang = PG_TAU * e * (float)k / (float)d;
                sev_add(t + (uint32_t)k, s, EV_MOVE, a + c * cosf(ang), b + c * sinf(ang));
            }
            sev_add(t + (uint32_t)d, s, EV_UP, a + c * cosf(PG_TAU * e), b + c * sinf(PG_TAU * e));
        } else if (!strcmp(cmd, "down") && sscanf(args, "%u %d %f %f", &t, &s, &a, &b) == 4) {
            sev_add(t, s, EV_DOWN, a, b);
        } else if (!strcmp(cmd, "move") && sscanf(args, "%u %d %f %f", &t, &s, &a, &b) == 4) {
            sev_add(t, s, EV_MOVE, a, b);
        } else if (!strcmp(cmd, "up") && sscanf(args, "%u %d %f %f", &t, &s, &a, &b) == 4) {
            sev_add(t, s, EV_UP, a, b);
        } else if (!strcmp(cmd, "fuzz") && sscanf(args, "%u %d %d", &t, &d, &n) == 3) {
            /* n independent fingers making random drags for d ticks; private LCG so the game RNG is untouched */
            uint32_t st = 12345u + t * 7919u + (uint32_t)n * 104729u;
            #define LCG() (st = st * 1664525u + 1013904223u, (st >> 8) & 0xFFFF)
            for (int i = 0; i < n && i < PG_MAX_TOUCH; i++) {
                uint32_t tt = t + LCG() % 20u;
                while (tt < t + (uint32_t)d) {
                    int dur = 8 + (int)(LCG() % 50u);
                    g = 40 + (float)(LCG() % (PG_W - 80)); h = 40 + (float)(LCG() % (PG_H - 80));
                    float x1 = clampf(g + ((float)(LCG() % 400) - 200.0f), 10, PG_W - 10);
                    float y1 = clampf(h + ((float)(LCG() % 300) - 150.0f), 10, PG_H - 10);
                    script_drag(tt, dur, i, g, h, x1, y1);
                    tt += (uint32_t)dur + 2u + LCG() % 25u;
                }
            }
            #undef LCG
        } else {
            fclose(f);
            pg_fatal("touch script %s line %d: cannot parse '%s'", path, ln, cmd);
        }
    }
    fclose(f);
    if (sev_n) qsort(sev, sev_n, sizeof *sev, sev_cmp);
    sev_next = 0;
    pg_log("touch script: %zu events", sev_n);
}

static void script_apply(uint64_t tick)
{
    while (sev_next < sev_n && sev[sev_next].tick <= tick) {
        const ScriptEv *e = &sev[sev_next++];
        if (e->type == EV_PAD_ON) {
            if (e->y > 0) spad[e->slot].on = true;
            else { int b = spad[e->slot].bat; memset(&spad[e->slot], 0, sizeof spad[e->slot]); spad[e->slot].bat = b; }
            continue;
        }
        if (e->type == EV_PAD_BATTERY) { spad[e->slot].on = true; spad[e->slot].bat = (int)e->y + 2; continue; }
        if (e->type == EV_PAD_AXIS) { spad[e->slot].on = true; spad[e->slot].ax[(int)e->x] = e->y; continue; }
        if (e->type == EV_PAD_BTN) {
            spad[e->slot].on = true;
            if (e->y > 0) spad[e->slot].held |= (uint32_t)e->x; else spad[e->slot].held &= ~(uint32_t)e->x;
            continue;
        }
        float nx = e->x / (float)PG_W, ny = e->y / (float)PG_H;
        int64_t fid = SCRIPT_FINGER + e->slot;
        if (e->type == EV_DOWN) touch_down(fid, nx, ny, true);
        else if (e->type == EV_MOVE) touch_move(fid, nx, ny, true);
        else touch_up(fid, nx, ny, true);
    }
}

/* ============================================================== web remote */
/* Commands from tools/pgweb.c through the pipe of pg_remote.c, in canvas pixels:
 *   d SLOT X Y | m SLOT X Y | u SLOT      a finger (SLOT 0..9)
 *   p IDX LX LY RX RY LT RT HELD          controller IDX (0..3) state; HELD is the PG_PAD_* bit mask in decimal
 *   P IDX                                 that controller is gone
 *   q                                     leave the program (same as the parent gate)
 *   s [width]                             write one preview picture (width 320, 480, 640 or 960; 320 when left out) */
static bool remote_on, remote_shot;
static SDL_Texture *remote_tex;
static int remote_w = 320, remote_want = 320;          /* preview width: 320, 480, 640 or 960 (always 16:9) */
#define REMOTE_MAX_W 960
#define REMOTE_MAX_H 540
static void remote_tick(void)
{
    static float last[10][2];                /* a finger lifts where it last was */
    char ln[128];
    int guard = 0;
    while (guard++ < 256 && pg_remote_line(ln, sizeof ln)) {
        int a = 0; float x = 0, y = 0;
        if ((ln[0] == 'd' || ln[0] == 'm') && sscanf(ln + 1, "%d %f %f", &a, &x, &y) == 3 && a >= 0 && a < 10) {
            float nx = (G.dest.x + x * G.dest.w / (float)PG_W) / (float)G.out_w;
            float ny = (G.dest.y + y * G.dest.h / (float)PG_H) / (float)G.out_h;
            last[a][0] = nx; last[a][1] = ny;
            if (ln[0] == 'd') touch_down(REMOTE_FINGER + a, nx, ny, false); else touch_move(REMOTE_FINGER + a, nx, ny, false);
        } else if (ln[0] == 'u' && sscanf(ln + 1, "%d", &a) == 1 && a >= 0 && a < 10) {
            touch_up(REMOTE_FINGER + a, last[a][0], last[a][1], false);
        } else if (ln[0] == 'p') {
            float v[6]; unsigned held = 0;
            if (sscanf(ln + 1, "%d %f %f %f %f %f %f %u", &a, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &held) == 8 && a >= 0 && a < 4) {
                spad[a].on = true; spad[a].held = held & 0x3FFFu;
                for (int k = 0; k < 6; k++) spad[a].ax[k] = v[k] < -1 ? -1 : v[k] > 1 ? 1 : v[k];
            }
        } else if (ln[0] == 'P' && sscanf(ln + 1, "%d", &a) == 1 && a >= 0 && a < 4) {
            memset(&spad[a], 0, sizeof spad[a]);
        } else if (ln[0] == 'q') {
            pg_log("web remote: leaving"); G.quit = true;
        } else if (ln[0] == 's') {
            int w = 320;
            if (sscanf(ln + 1, "%d", &w) != 1) w = 320;
            remote_want = w >= 960 ? 960 : w >= 640 ? 640 : w >= 480 ? 480 : 320;
            remote_shot = true;
        }
    }
}

static void remote_picture(void)
{
    static uint32_t px[REMOTE_MAX_W * REMOTE_MAX_H];
    remote_shot = false;
    if (remote_tex && remote_w != remote_want) { SDL_DestroyTexture(remote_tex); remote_tex = NULL; }
    remote_w = remote_want;
    int w = remote_w, h = remote_w * 9 / 16;
    if (!remote_tex) {
        remote_tex = SDL_CreateTexture(G.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (!remote_tex) return;
    }
    SDL_SetRenderTarget(G.ren, remote_tex);
    SDL_RenderCopy(G.ren, G.canvas, NULL, NULL);
    if (SDL_RenderReadPixels(G.ren, NULL, SDL_PIXELFORMAT_ARGB8888, px, w * 4) == 0) pg_remote_frame(px, w, h);
    pg_canvas_restore(G.ren);
}

/* ========================================================= events and window */
static void update_metrics(void)
{
    if (G.win && !G.headless) SDL_GetRendererOutputSize(G.ren, &G.out_w, &G.out_h);
    else { G.out_w = PG_W; G.out_h = PG_H; }
    float sx = (float)G.out_w / PG_W, sy = (float)G.out_h / PG_H;
    G.scale = sx < sy ? sx : sy;
    G.dest.w = PG_W * G.scale; G.dest.h = PG_H * G.scale;
    G.dest.x = ((float)G.out_w - G.dest.w) * 0.5f;
    G.dest.y = ((float)G.out_h - G.dest.h) * 0.5f;
    if (fit_on && !G.headless) {                       /* --setup: the picture fills exactly the fitted rectangle */
        G.dest.x = fit[0] * (float)G.out_w; G.dest.y = fit[1] * (float)G.out_h;
        G.dest.w = (1.0f - fit[0] - fit[2]) * (float)G.out_w; G.dest.h = (1.0f - fit[1] - fit[3]) * (float)G.out_h;
    }
}

/* fallback touch source (pg_evdev.c): same pipeline as SDL finger events */
static void evdev_inject(int kind, int64_t id, float nx, float ny)
{
    int64_t fid = id + 5000000;
    if (kind == PG_INJECT_DOWN) touch_down(fid, nx, ny, true);
    else if (kind == PG_INJECT_MOVE) touch_move(fid, nx, ny, true);
    else touch_up(fid, nx, ny, true);
}

/* ============================================================ game controllers */
/* PS5 / Xbox (any SDL game controller, USB or Bluetooth). Each controller drives an on-screen pointer that acts as one
 * finger, so every touch game works unchanged: left stick or d-pad moves it, A / Cross (or either trigger) presses.
 * Hold START + BACK/SHARE for 2 s to leave the game (the controller's version of the parent gate). */
#define MAX_PADS PG_MAX_PADS
#define PAD_FINGER ((int64_t)9000000)
typedef struct { SDL_GameController *gc; SDL_JoystickID id; float x, y; bool down; int idle, quit_hold; } Pad;
static Pad pads[MAX_PADS];
static void *pad_gc(int i) { return i >= 0 && i < MAX_PADS ? pads[i].gc : NULL; }
static PG_Pad pad_state[MAX_PADS];
static PG_PadInfo pad_infos[MAX_PADS];
static bool pad_pointer = true;
static bool pad_pointer_allowed;        /* $PG_PAD_POINTER=1: off by default, the device is touch only */

const PG_Pad *pg_pad(int i) { static const PG_Pad none; return i >= 0 && i < MAX_PADS ? &pad_state[i] : &none; }
void pg_pad_pointer(bool on) { pad_pointer = on; }
static void *pad_gc(int i);
void pg_pad_rumble(int i, float low, float high, int ms)
{
    SDL_GameController *gc = pad_gc(i);
    if (!gc) return;
    low = low < 0 ? 0 : low > 1 ? 1 : low; high = high < 0 ? 0 : high > 1 ? 1 : high;
    ms = ms < 0 ? 0 : ms > 2000 ? 2000 : ms;
    SDL_GameControllerRumble(gc, (Uint16)(low * 65535.0f), (Uint16)(high * 65535.0f), (Uint32)ms);   /* unsupported: no-op */
}

static float stick(SDL_GameController *gc, SDL_GameControllerAxis a)
{
    float v = (float)SDL_GameControllerGetAxis(gc, a) / 32767.0f, m = fabsf(v);
    if (m < 0.16f) return 0.0f;
    m = (m - 0.16f) / 0.84f;
    return v < 0 ? -(m > 1 ? 1 : m) : (m > 1 ? 1 : m);
}

static void pad_fake_info(int i);
static void pad_remove(SDL_JoystickID id);
/* Input buffer. A tick looks at what is held at that moment, which loses a tap that starts and ends between two looks
 * (a dropped frame is enough) and merges "let go and press again" into one hold. SDL reports every press as an event, so
 * each one is kept until a tick has shown it: a lost tap is held for one tick, a second press shows as a release for one
 * tick and then the press. */
static uint32_t pad_buf_down[MAX_PADS], pad_buf_redo[MAX_PADS];
static const struct { SDL_GameControllerButton b; uint32_t bit; } pad_map[] = {
    { SDL_CONTROLLER_BUTTON_A, PG_PAD_A }, { SDL_CONTROLLER_BUTTON_B, PG_PAD_B }, { SDL_CONTROLLER_BUTTON_X, PG_PAD_X }, { SDL_CONTROLLER_BUTTON_Y, PG_PAD_Y },
    { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, PG_PAD_LB }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, PG_PAD_RB },
    { SDL_CONTROLLER_BUTTON_BACK, PG_PAD_BACK }, { SDL_CONTROLLER_BUTTON_START, PG_PAD_START },
    { SDL_CONTROLLER_BUTTON_DPAD_UP, PG_PAD_UP }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, PG_PAD_DOWN },
    { SDL_CONTROLLER_BUTTON_DPAD_LEFT, PG_PAD_LEFT }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, PG_PAD_RIGHT },
    { SDL_CONTROLLER_BUTTON_LEFTSTICK, PG_PAD_LSTICK }, { SDL_CONTROLLER_BUTTON_RIGHTSTICK, PG_PAD_RSTICK },
};

/* A keyboard, when one is plugged in, also works as the first controller's buttons: arrows = d-pad, Enter / Space = A,
 * Backspace = B, X and Y = X and Y, Tab = START. So every menu and every controller game can be driven with it. It counts
 * as a connected controller from the first of those keys on. (Esc still leaves, as before.) */
static const struct { SDL_Scancode sc; uint32_t bit; } kb_map[] = {
    { SDL_SCANCODE_UP, PG_PAD_UP }, { SDL_SCANCODE_DOWN, PG_PAD_DOWN }, { SDL_SCANCODE_LEFT, PG_PAD_LEFT }, { SDL_SCANCODE_RIGHT, PG_PAD_RIGHT },
    { SDL_SCANCODE_RETURN, PG_PAD_A }, { SDL_SCANCODE_KP_ENTER, PG_PAD_A }, { SDL_SCANCODE_SPACE, PG_PAD_A },
    { SDL_SCANCODE_BACKSPACE, PG_PAD_B }, { SDL_SCANCODE_X, PG_PAD_X }, { SDL_SCANCODE_Y, PG_PAD_Y }, { SDL_SCANCODE_TAB, PG_PAD_START },
};
static uint32_t kb_down;       /* presses since the last tick, so a quick tap is never lost */
static bool kb_seen;
static void kb_press(SDL_Scancode sc)
{
    for (size_t k = 0; k < sizeof kb_map / sizeof kb_map[0]; k++) if (kb_map[k].sc == sc) { kb_down |= kb_map[k].bit; kb_seen = true; }
}
static uint32_t kb_bits(void)
{
    uint32_t held = kb_down;
    kb_down = 0;
    if (!kb_seen || G.headless) return held;
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    for (size_t k = 0; ks && k < sizeof kb_map / sizeof kb_map[0]; k++) if (ks[kb_map[k].sc]) held |= kb_map[k].bit;
    return held;
}

static void pad_public(int i)
{
    PG_Pad *o = &pad_state[i];
    SDL_GameController *gc = pads[i].gc;
    uint32_t kb = i == 0 ? kb_bits() : 0;
    if (!gc) {
        pad_buf_down[i] = pad_buf_redo[i] = 0;
        if (!spad[i].on && i == 0 && kb_seen) {
            PG_PadInfo *pi = &pad_infos[i];
            if (!pi->connected || strcmp(pi->name, "KEYBOARD")) { memset(pi, 0, sizeof *pi); snprintf(pi->name, sizeof pi->name, "KEYBOARD"); pi->connected = true; pi->bus = PG_PAD_BUS_USB; pi->battery = -1; pi->mapped = true; }
            uint32_t was = o->connected ? o->held : 0;
            memset(o, 0, sizeof *o);
            o->pressed = kb & ~was; o->held = kb; o->connected = true;
            return;
        }
        if (!spad[i].on) { memset(o, 0, sizeof *o); pad_infos[i].connected = false; return; }
        pad_fake_info(i);
        o->pressed = (spad[i].held | kb) & ~o->held; o->held = spad[i].held | kb; o->connected = true;
        o->lx = spad[i].ax[0]; o->ly = spad[i].ax[1]; o->rx = spad[i].ax[2]; o->ry = spad[i].ax[3];
        o->lt = spad[i].ax[4] < 0 ? 0 : spad[i].ax[4]; o->rt = spad[i].ax[5] < 0 ? 0 : spad[i].ax[5];
        return;
    }
    uint32_t held = 0;
    for (size_t k = 0; k < sizeof pad_map / sizeof pad_map[0]; k++) if (SDL_GameControllerGetButton(gc, pad_map[k].b)) held |= pad_map[k].bit;
    uint32_t again = pad_buf_down[i] & o->held & ~pad_buf_redo[i];           /* pressed again while still shown as held */
    held = ((held | pad_buf_down[i] | pad_buf_redo[i]) & ~again) | kb;
    pad_buf_redo[i] = again; pad_buf_down[i] = 0;
    o->pressed = held & ~o->held; o->held = held; o->connected = true;
    o->lx = stick(gc, SDL_CONTROLLER_AXIS_LEFTX); o->ly = stick(gc, SDL_CONTROLLER_AXIS_LEFTY);
    o->rx = stick(gc, SDL_CONTROLLER_AXIS_RIGHTX); o->ry = stick(gc, SDL_CONTROLLER_AXIS_RIGHTY);
    o->lt = (float)SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0f;
    o->rt = (float)SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.0f;
}

static void pad_finger(int i, int kind)
{
    float nx = (G.dest.x + pads[i].x * G.dest.w / (float)PG_W) / (float)G.out_w;
    float ny = (G.dest.y + pads[i].y * G.dest.h / (float)PG_H) / (float)G.out_h;
    if (kind == 0) touch_down(PAD_FINGER + i, nx, ny, false);
    else if (kind == 1) touch_move(PAD_FINGER + i, nx, ny, false);
    else touch_up(PAD_FINGER + i, nx, ny, false);
}

/* ---- controller information, detection and recovery ---------------------------------------------------------------------------
 * Every layer reports what it sees through pg_log, because "the pad is not recognised" can mean several different things:
 *   1. the kernel has no input node (pairing / driver problem: the menu's GAMEPAD screen and `tools/pg gamepad-doctor` cover it)
 *   2. there is a node but this user cannot read it (group `input`)                       -> pg_pad_diag() code 2
 *   3. a readable node exists but SDL does not list it as a joystick (udev tags)          -> code 4 (SDL_JOYSTICK_DEVICE is set at start)
 *   4. SDL lists a joystick it has no mapping for: we teach it a generic mapping          -> pad_generic_map()
 *   5. the pad connected late, was asleep, or dropped and came back: rescan every 2 s, a returning pad gets its old slot back
 * HIDAPI: SDL's defaults are kept. HIDAPI only takes a device when it can open its hidraw node; on Pi OS Lite that usually needs
 * udev rules the user does not have, and then SDL leaves the device to the kernel's evdev driver, which is what we rely on. Where
 * HIDAPI does work it adds rumble and the right mapping for PS5 / Switch pads. If it ever hides a pad that evdev would show, set
 * PG_PAD_HIDAPI=0 (or =1 to force it); the choice is logged. */
#define PAD_RESCAN_TICKS   120      /* 2 s */
#define PAD_BATTERY_TICKS  300      /* 5 s */
#define PAD_REJECTED       16
static char  pad_slot_guid[MAX_PADS][33];      /* the pad that last used a slot: a reconnecting pad gets it back */
static char  pad_slot_mac[MAX_PADS][13];
static char  pad_mac[MAX_PADS][13];
static SDL_JoystickID pad_rejected[PAD_REJECTED];
static int   pad_nrejected;
static uint64_t pad_next_scan, pad_next_battery;
static int   pad_diag_code = 1;
static char  pad_diag_text[220] = "no controller seen";
static char  pad_diag_logged[220];
static const char *pad_sysroot, *pad_devroot;
static struct { const char *name; int bus; int battery; bool charging; int diag; } pad_fake = { NULL, PG_PAD_BUS_USB, -1, false, -1 };

static int pad_open_count(void) { int n = 0; for (int i = 0; i < MAX_PADS; i++) if (pads[i].gc) n++; return n; }
static int pad_find_id(SDL_JoystickID id) { for (int i = 0; i < MAX_PADS; i++) if (pads[i].gc && pads[i].id == id) return i; return -1; }
static bool pad_was_rejected(SDL_JoystickID id) { for (int i = 0; i < pad_nrejected; i++) if (pad_rejected[i] == id) return true; return false; }
static void pad_reject(SDL_JoystickID id) { if (pad_nrejected < PAD_REJECTED) pad_rejected[pad_nrejected++] = id; }

const PG_PadInfo *pg_pad_info(int i) { static const PG_PadInfo none; return i >= 0 && i < MAX_PADS ? &pad_infos[i] : &none; }

static int pad_any_connected(void)
{
    for (int i = 0; i < MAX_PADS; i++) if (pad_state[i].connected) return 1;
    return 0;
}

/* Look at /dev/input the way the kernel offers it and decide what to tell the player (see pg_pad_diag). */
static void pad_diag_refresh(void)
{
    PGPI_Scan sc;
    memset(&sc, 0, sizeof sc);
    if (G.headless) {                                  /* deterministic: a canned scan chosen by $PG_PAD_FAKE_DIAG, for screenshots */
        sc.nodes = 7; sc.readable = 7;
        if (pad_fake.diag == 2) { sc.readable = 6; sc.pads = 1; snprintf(sc.pad_bad_node, sizeof sc.pad_bad_node, "event5"); snprintf(sc.pad_bad_name, sizeof sc.pad_bad_name, "Wireless Controller"); }
        else if (pad_fake.diag == 3) sc.padlike_names = 1;
        else if (pad_fake.diag == 4) { sc.pads = 1; sc.pads_readable = 1; snprintf(sc.pad_node, sizeof sc.pad_node, "event5"); snprintf(sc.pad_name, sizeof sc.pad_name, "Wireless Controller"); }
        pad_diag_code = pgpi_diag(&sc, 0, pad_diag_text, sizeof pad_diag_text);
        return;
    }
    pgpi_scan_input(pad_sysroot, pad_devroot, 0, &sc);
    pad_diag_code = pgpi_diag(&sc, pad_open_count(), pad_diag_text, sizeof pad_diag_text);
    if (strcmp(pad_diag_text, pad_diag_logged)) { snprintf(pad_diag_logged, sizeof pad_diag_logged, "%s", pad_diag_text); pg_log("controllers: %s", pad_diag_text); }
}

int pg_pad_diag(char *out, size_t cap)
{
    int code = pad_any_connected() ? 0 : pad_diag_code;
    if (out && cap) {
        if (code == 0) {
            const PG_PadInfo *pi = NULL;
            for (int i = 0; i < MAX_PADS && !pi; i++) if (pad_state[i].connected) pi = &pad_infos[i];
            snprintf(out, cap, "controller connected: %s", pi && pi->name[0] ? pi->name : "?");
        } else snprintf(out, cap, "%s", pad_diag_text);
    }
    return code;
}

/* a joystick SDL has no mapping for: if it looks like a gamepad, teach SDL a generic layout for its GUID */
static bool pad_generic_map(int idx, const char *name, const char *guid, uint16_t vendor)
{
    SDL_Joystick *js = SDL_JoystickOpen(idx);
    if (!js) { pg_log("joystick '%s': cannot open it (%s)", name, SDL_GetError()); return false; }
    int ax = SDL_JoystickNumAxes(js), bt = SDL_JoystickNumButtons(js), ht = SDL_JoystickNumHats(js);
    SDL_JoystickClose(js);
    char map[640]; const char *layout = "";
    if (pgpi_make_mapping(map, sizeof map, guid, name, vendor, ax, bt, ht, &layout) != 0) {
        pg_log("ignoring joystick '%s' (%s): %d axes, %d buttons, %d hats: not a gamepad", name, guid, ax, bt, ht);
        return false;
    }
    if (SDL_GameControllerAddMapping(map) < 0) { pg_log("joystick '%s': SDL refused the generic mapping (%s)", name, SDL_GetError()); return false; }
    pg_log("joystick '%s' (%s) is not in SDL's controller database: generic %s mapping, %d axes, %d buttons, %d hats", name, guid, layout, ax, bt, ht);
    return SDL_IsGameController(idx) == SDL_TRUE;
}

static int pad_pick_slot(const char *guid, const char *mac)
{
    for (int i = 0; i < MAX_PADS; i++)                 /* its old slot, when that is free */
        if (!pads[i].gc && pad_slot_guid[i][0] && !strcmp(pad_slot_guid[i], guid) && (!mac[0] || !pad_slot_mac[i][0] || !strcmp(mac, pad_slot_mac[i]))) return i;
    for (int i = 0; i < MAX_PADS; i++) if (!pads[i].gc && !pad_slot_guid[i][0]) return i;
    for (int i = 0; i < MAX_PADS; i++) if (!pads[i].gc) return i;
    return -1;
}

/* battery and power: SDL's coarse level, replaced by the precise value of the kernel's power_supply entry when one can be matched */
static void pad_power_refresh(void)
{
    PGPI_Battery b[PGPI_MAX_BATT];
    int nb = pgpi_scan_batteries(pad_sysroot, b, PGPI_MAX_BATT), open = pad_open_count();
    for (int i = 0; i < MAX_PADS; i++) {
        if (!pads[i].gc) continue;
        PG_PadInfo *pi = &pad_infos[i];
        int lvl = (int)SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(pads[i].gc));
        pi->battery = -1; pi->charging = false; pi->wired_power = false;
        if (lvl == (int)SDL_JOYSTICK_POWER_EMPTY) pi->battery = 5;
        else if (lvl == (int)SDL_JOYSTICK_POWER_LOW) pi->battery = 25;
        else if (lvl == (int)SDL_JOYSTICK_POWER_MEDIUM) pi->battery = 60;
        else if (lvl == (int)SDL_JOYSTICK_POWER_FULL) pi->battery = 100;
        else if (lvl == (int)SDL_JOYSTICK_POWER_WIRED) pi->wired_power = true;
        int k = pgpi_pick_battery(b, nb, pad_mac[i], open);
        if (k >= 0) {
            if (b[k].capacity >= 0) pi->battery = b[k].capacity;
            pi->charging = b[k].status == PGPI_ST_CHARGING;
            if (pi->bus == PG_PAD_BUS_USB && (b[k].status == PGPI_ST_CHARGING || b[k].status == PGPI_ST_FULL)) pi->wired_power = true;
        }
    }
}

/* open the joystick at SDL device index idx as a pad (once: a second event for the same device does nothing) */
static void pad_open_index(int idx)
{
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(idx);
    if (id < 0 || pad_find_id(id) >= 0 || pad_was_rejected(id)) return;
    const char *nm = SDL_JoystickNameForIndex(idx);
    char name[48]; snprintf(name, sizeof name, "%s", nm && nm[0] ? nm : "Controller");
    char guid[33]; SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(idx), guid, sizeof guid);
    if (pgpi_name_is_sensor(name)) { pad_reject(id); return; }
    const char *path = SDL_JoystickPathForIndex(idx);
    if (pgpi_name_is_touch(name) || pgpi_node_is_touch(pad_sysroot, path, 0)) {        /* the touch frame must never become a pad (a pad moves a pointer and can leave the game) */
        pg_log("ignoring joystick '%s': it is a touch screen", name);
        pad_reject(id); return;
    }
    bool mapped = SDL_IsGameController(idx) == SDL_TRUE;
    if (!mapped && !pad_generic_map(idx, name, guid, SDL_JoystickGetDeviceVendor(idx))) { pad_reject(id); return; }
    char mac[13] = "";
    if (path) pgpi_input_mac(pad_sysroot, path, mac);
    int slot = pad_pick_slot(guid, mac);
    if (slot < 0) return;                              /* four pads are open already; it is picked up when one leaves */
    SDL_GameController *gc = SDL_GameControllerOpen(idx);
    if (!gc) { pg_log("controller '%s': cannot open it (%s)", name, SDL_GetError()); pad_reject(id); return; }
    pads[slot] = (Pad){ gc, id, PG_W * 0.5f, PG_H * 0.5f, false, 100000, 0 };
    snprintf(pad_slot_guid[slot], sizeof pad_slot_guid[slot], "%s", guid);
    snprintf(pad_slot_mac[slot], sizeof pad_slot_mac[slot], "%s", mac);
    snprintf(pad_mac[slot], sizeof pad_mac[slot], "%s", mac);
    PG_PadInfo *pi = &pad_infos[slot];
    memset(pi, 0, sizeof *pi);
    const char *gn = SDL_GameControllerName(gc);
    snprintf(pi->name, sizeof pi->name, "%s", gn && gn[0] ? gn : name);
    int bus = pgpi_guid_bus(guid);
    pi->bus = bus == 3 ? PG_PAD_BUS_USB : bus == 5 ? PG_PAD_BUS_BLUETOOTH : PG_PAD_BUS_OTHER;
    SDL_Joystick *js = SDL_GameControllerGetJoystick(gc);
    pi->vendor = SDL_JoystickGetVendor(js);
    pi->product = SDL_JoystickGetProduct(js);
    if (!pi->vendor && !pi->product) pgpi_guid_ids(guid, &pi->vendor, &pi->product);
    pi->mapped = mapped;
    pi->rumble = SDL_GameControllerHasRumble(gc) == SDL_TRUE;
    pi->battery = -1;
    pi->connected = true;
    pad_power_refresh();
    pg_log("controller %d connected: '%s' via %s, id %04x:%04x, %s mapping, rumble %s, battery %d%%%s", slot, pi->name,
           pi->bus == PG_PAD_BUS_USB ? "USB" : pi->bus == PG_PAD_BUS_BLUETOOTH ? "Bluetooth" : "other bus", pi->vendor, pi->product,
           pi->mapped ? "SDL" : "generic", pi->rumble ? "yes" : "no", pi->battery, pi->wired_power ? " (wired)" : pi->charging ? " (charging)" : "");
}

static void pad_remove(SDL_JoystickID id)
{
    int i = pad_find_id(id);
    if (i < 0) return;
    if (pads[i].down) pad_finger(i, 2);
    SDL_GameControllerClose(pads[i].gc);
    memset(&pads[i], 0, sizeof pads[i]);
    pad_infos[i].connected = false;                    /* the name stays, for "<name> disconnected" messages */
    pad_infos[i].battery = -1; pad_infos[i].charging = false; pad_infos[i].wired_power = false;
    pg_log("controller %d disconnected: '%s'", i, pad_infos[i].name);
}

/* every 2 s: pick up pads whose event never came (asleep, connected late), drop pads whose remove event never came */
static void pad_rescan(void)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i].gc && SDL_GameControllerGetAttached(pads[i].gc) == SDL_FALSE) { pg_log("controller %d: no longer attached", i); pad_remove(pads[i].id); }
    if (pad_open_count() < MAX_PADS) {
        int n = SDL_NumJoysticks();
        for (int k = 0; k < n; k++) pad_open_index(k);
    }
    if (!pad_open_count()) pad_diag_refresh();
}

/* scripted (headless) and web-remote pads report a fixed description so screenshots can show the UI */
static void pad_fake_info(int i)
{
    PG_PadInfo *pi = &pad_infos[i];
    if (pi->connected) { if (spad[i].bat) pi->battery = spad[i].bat - 2; return; }
    memset(pi, 0, sizeof *pi);
    snprintf(pi->name, sizeof pi->name, "%s", pad_fake.name ? pad_fake.name : G.headless ? "SCRIPT PAD" : "WEB REMOTE");
    pi->connected = true; pi->bus = pad_fake.bus; pi->battery = spad[i].bat ? spad[i].bat - 2 : pad_fake.battery;
    pi->charging = pad_fake.charging; pi->mapped = true; pi->rumble = true;
}

static void pad_env_init(void)
{
    pad_sysroot = getenv("PG_SYSFS_ROOT");
    pad_devroot = getenv("PG_DEV_ROOT");
    const char *v = getenv("PG_PAD_FAKE_NAME");
    if (v && *v) pad_fake.name = v;
    v = getenv("PG_PAD_FAKE_BUS");
    if (v && (v[0] == 'b' || v[0] == 'B')) pad_fake.bus = PG_PAD_BUS_BLUETOOTH;
    v = getenv("PG_PAD_FAKE_BATTERY");
    if (v && *v) { int b = atoi(v); pad_fake.battery = b < 0 ? -1 : b > 100 ? 100 : b; }
    v = getenv("PG_PAD_FAKE_CHARGING");
    pad_fake.charging = v && atoi(v) != 0;
    v = getenv("PG_PAD_FAKE_DIAG");
    pad_fake.diag = v && *v ? atoi(v) : -1;
}

/* once per tick */
static void pads_tick(void)
{
    if (!G.headless && G.tick >= pad_next_scan) { pad_next_scan = G.tick + PAD_RESCAN_TICKS; pad_rescan(); }
    if (!G.headless && G.tick >= pad_next_battery) { pad_next_battery = G.tick + PAD_BATTERY_TICKS; if (pad_open_count()) pad_power_refresh(); }
    for (int i = 0; i < MAX_PADS; i++) {
        Pad *p = &pads[i];
        pad_public(i);
        if (!p->gc) continue;
        if (!pad_pointer || !pad_pointer_allowed) { if (p->down) { p->down = false; pad_finger(i, 2); } p->idle = 100000; goto leave_check; }
        float ax = (float)SDL_GameControllerGetAxis(p->gc, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
        float ay = (float)SDL_GameControllerGetAxis(p->gc, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
        float m = sqrtf(ax * ax + ay * ay);
        if (m < 0.18f) ax = ay = 0;
        else { float k = (m - 0.18f) / 0.82f; k = k > 1 ? 1 : k; ax = ax / m * k * k; ay = ay / m * k * k; }     /* fine near the centre, fast at the edge */
        if (SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  ax = -0.45f;
        if (SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) ax = 0.45f;
        if (SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_DPAD_UP))    ay = -0.45f;
        if (SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  ay = 0.45f;
        bool moved = ax != 0 || ay != 0;
        p->x += ax * 780.0f * PG_DT; p->y += ay * 780.0f * PG_DT;
        p->x = p->x < 0 ? 0 : p->x > PG_W - 1 ? PG_W - 1 : p->x;
        p->y = p->y < 0 ? 0 : p->y > PG_H - 1 ? PG_H - 1 : p->y;
        bool press = SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_A)
                  || SDL_GameControllerGetAxis(p->gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000
                  || SDL_GameControllerGetAxis(p->gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000;
        if (press && !p->down) { p->down = true; pad_finger(i, 0); }
        else if (!press && p->down) { p->down = false; pad_finger(i, 2); }
        else if (p->down && moved) pad_finger(i, 1);
        p->idle = (moved || press) ? 0 : p->idle + 1;
        leave_check:;
        bool leave = SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_START) && SDL_GameControllerGetButton(p->gc, SDL_CONTROLLER_BUTTON_BACK);
        p->quit_hold = leave ? p->quit_hold + 1 : 0;
        if (p->quit_hold >= GATE_TICKS) { pg_log("controller exit: leaving"); G.quit = true; }
    }
}

static void pads_draw(SDL_Renderer *r)
{
    static const uint32_t col[MAX_PADS] = { 0x4DD2FF, 0xFF7AB0, 0xFFD24D, 0x7DFF8A };
    for (int i = 0; i < MAX_PADS; i++) {
        const Pad *p = &pads[i];
        if (!p->gc || !pad_pointer_allowed || p->idle > 60 * 6) continue;                 /* the pointer hides after 6 s without input */
        PG_Color c = pg_hex(col[i]);
        pg_ring(r, p->x, p->y, p->down ? 13.0f : 18.0f, 5, pg_rgba(20, 24, 40, 200));
        pg_ring(r, p->x, p->y, p->down ? 13.0f : 18.0f, 3, c);
        pg_disc(r, p->x, p->y, 3.5f, c);
        if (p->quit_hold > 20) pg_ring(r, p->x, p->y, 22.0f + 30.0f * (float)p->quit_hold / GATE_TICKS, 4, pg_rgba(255, 255, 255, 170));
    }
}

static void pump_events(void)
{
    if (G.evdev) {
        if (SDL_GetNumTouchDevices() > 0) { pg_evdev_stop(evdev_inject); G.evdev = false; pg_log("SDL now sees a touch device; native evdev fallback off"); }
        else pg_evdev_poll(evdev_inject);
    }
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT: G.quit = true; break;
        case SDL_CONTROLLERDEVICEADDED:   pad_open_index(ev.cdevice.which); break;
        case SDL_JOYDEVICEADDED:          pad_open_index(ev.jdevice.which); break;       /* also pads SDL has no mapping for */
        case SDL_CONTROLLERDEVICEREMOVED: pad_remove(ev.cdevice.which); break;
        case SDL_JOYDEVICEREMOVED:        pad_remove(ev.jdevice.which); break;
        case SDL_CONTROLLERBUTTONDOWN: {
            int i = pad_find_id(ev.cbutton.which);
            for (size_t k = 0; i >= 0 && k < sizeof pad_map / sizeof pad_map[0]; k++) if (pad_map[k].b == ev.cbutton.button) pad_buf_down[i] |= pad_map[k].bit;
            break;
        }
        case SDL_KEYDOWN:
            if (ev.key.keysym.sym == SDLK_ESCAPE) G.quit = true;
            else if (!ev.key.repeat) kb_press(ev.key.keysym.scancode);
            break;
        case SDL_FINGERDOWN:   touch_down(ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y, true); break;
        case SDL_FINGERMOTION: touch_move(ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y, true); break;
        case SDL_FINGERUP:     touch_up(ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y, true); break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
        case SDL_MOUSEMOTION: {
            if (G.hide_cursor && SDL_ShowCursor(SDL_QUERY) != SDL_DISABLE) SDL_ShowCursor(SDL_DISABLE);
            if (!G.mouse_touch || ev.motion.which == SDL_TOUCH_MOUSEID) break;
            int ww = PG_W, wh = PG_H;
            if (G.win) SDL_GetWindowSize(G.win, &ww, &wh);
            float x = (ev.type == SDL_MOUSEMOTION ? ev.motion.x : ev.button.x) / (float)ww;
            float y = (ev.type == SDL_MOUSEMOTION ? ev.motion.y : ev.button.y) / (float)wh;
            if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) touch_down(MOUSE_FINGER, x, y, false);
            else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) touch_up(MOUSE_FINGER, x, y, false);
            else if (ev.type == SDL_MOUSEMOTION && (ev.motion.state & SDL_BUTTON_LMASK)) touch_move(MOUSE_FINGER, x, y, false);
            break;
        }
        default: break;
        }
    }
}

/* ============================================================== parent gate */
static void gate_update(void)
{
    static int gate_off = -1;                       /* PG_GATE=0: busy screens that must not be closed by the exit gesture */
    if (gate_off < 0) { const char *e = getenv("PG_GATE"); gate_off = e && e[0] == '0'; }
    if (gate_off) return;
    bool tl = false, tr = false;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *t = &touch[i];
        if (t->state != PG_TOUCH_DOWN && t->state != PG_TOUCH_HELD) continue;
        if (t->y < GATE_BOX && t->x < GATE_BOX) tl = true;
        if (t->y < GATE_BOX && t->x > PG_W - GATE_BOX) tr = true;
    }
    if (tl && tr) { if (++G.gate_ticks >= GATE_TICKS) { pg_log("parent gate: leaving"); G.quit = true; } }
    else if (G.gate_ticks > 0) G.gate_ticks -= 4, G.gate_ticks = G.gate_ticks < 0 ? 0 : G.gate_ticks;
}

static void gate_draw(SDL_Renderer *r)
{
    if (G.gate_ticks < 20) return;
    float p = (float)G.gate_ticks / (float)GATE_TICKS;
    PG_Color c = pg_rgba(255, 255, 255, 170);
    pg_ring(r, 48, 48, 14 + 34 * p, 5, c);
    pg_ring(r, PG_W - 48, 48, 14 + 34 * p, 5, c);
}

/* =============================================================== PNG output */
static uint32_t crc_tab[256];
static void crc_init(void)
{
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_tab[n] = c;
    }
}
static uint32_t crc_update(uint32_t crc, const uint8_t *d, size_t n)
{
    crc = ~crc;
    while (n--) crc = crc_tab[(crc ^ *d++) & 255] ^ (crc >> 8);
    return ~crc;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void png_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8]; put32(hdr, len); memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    uint32_t crc = crc_update(0, (const uint8_t *)type, 4);
    crc = crc_update(crc, data, len);
    uint8_t c4[4]; put32(c4, crc); fwrite(c4, 1, 4, f);
}

/* Uncompressed (stored-block) PNG: big but dependency-free; screenshots are not committed. */
static bool write_png(const char *path, const uint8_t *rgb, int w, int h)
{
    crc_init();
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13]; put32(ihdr, (uint32_t)w); put32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_chunk(f, "IHDR", ihdr, 13);
    size_t rowlen = (size_t)w * 3 + 1, rawlen = rowlen * (size_t)h;
    uint8_t *raw_data = malloc(rawlen);
    if (!raw_data) { fclose(f); return false; }
    for (int y = 0; y < h; y++) { raw_data[y * rowlen] = 0; memcpy(raw_data + y * rowlen + 1, rgb + (size_t)y * w * 3, (size_t)w * 3); }
    size_t nblk = (rawlen + 65534) / 65535;
    size_t zlen = 2 + rawlen + nblk * 5 + 4;
    uint8_t *z = malloc(zlen);
    if (!z) { free(raw_data); fclose(f); return false; }
    size_t zp = 0; z[zp++] = 0x78; z[zp++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t off = 0; off < rawlen; off += 65535) {
        size_t n = rawlen - off < 65535 ? rawlen - off : 65535;
        z[zp++] = (off + n >= rawlen) ? 1 : 0;
        z[zp++] = (uint8_t)(n & 255); z[zp++] = (uint8_t)(n >> 8);
        z[zp++] = (uint8_t)(~n & 255); z[zp++] = (uint8_t)((~n >> 8) & 255);
        memcpy(z + zp, raw_data + off, n); zp += n;
    }
    for (size_t i = 0; i < rawlen; i++) { a = (a + raw_data[i]) % 65521u; b = (b + a) % 65521u; }
    put32(z + zp, (b << 16) | a); zp += 4;
    png_chunk(f, "IDAT", z, (uint32_t)zp);
    png_chunk(f, "IEND", NULL, 0);
    free(z); free(raw_data);
    return fclose(f) == 0;
}

/* Read the canvas (or another target) as tightly packed RGB. */
static uint8_t *capture_rgb(SDL_Texture *target, int w, int h)
{
    uint32_t *px = malloc((size_t)w * h * 4);
    uint8_t  *rgb = malloc((size_t)w * h * 3);
    if (!px || !rgb) { free(px); free(rgb); return NULL; }
    SDL_SetRenderTarget(G.ren, target);
    if (SDL_RenderReadPixels(G.ren, NULL, SDL_PIXELFORMAT_ARGB8888, px, w * 4) != 0) {
        pg_log("screenshot: SDL_RenderReadPixels failed: %s", SDL_GetError());
        free(px); free(rgb); return NULL;
    }
    for (int i = 0; i < w * h; i++) { rgb[i * 3] = (uint8_t)(px[i] >> 16); rgb[i * 3 + 1] = (uint8_t)(px[i] >> 8); rgb[i * 3 + 2] = (uint8_t)px[i]; }
    free(px);
    return rgb;
}

static bool ends_with(const char *s, const char *suf)
{
    size_t a = strlen(s), b = strlen(suf);
    if (a < b) return false;
    for (size_t i = 0; i < b; i++) if (tolower((unsigned char)s[a - b + i]) != suf[i]) return false;
    return true;
}

static void save_rgb(const char *path, uint8_t *rgb, int w, int h)
{
    bool ok;
    if (ends_with(path, ".bmp")) {
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(rgb, w, h, 24, w * 3, SDL_PIXELFORMAT_RGB24);
        ok = s && SDL_SaveBMP(s, path) == 0;
        if (s) SDL_FreeSurface(s);
    } else ok = write_png(path, rgb, w, h);
    if (ok) pg_log("wrote %s", path); else pg_log("could not write %s", path);
}

static void write_outputs(void)
{
    int cw = PG_W * pg_canvas_scale(), ch = PG_H * pg_canvas_scale();   /* a native 1080p game saves 1920x1080 */
    if (G.shot_path) {
        uint8_t *rgb = capture_rgb(G.canvas, cw, ch);
        if (rgb) { save_rgb(G.shot_path, rgb, cw, ch); free(rgb); }
    }
    if (G.icon_path) {
        SDL_Texture *icon = SDL_CreateTexture(G.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, 256, 256);
        if (icon) {
            SDL_SetRenderTarget(G.ren, icon);
            SDL_Rect src = { (cw - ch) / 2, 0, ch, ch };
            SDL_RenderCopy(G.ren, G.canvas, &src, NULL);
            uint8_t *rgb = capture_rgb(icon, 256, 256);
            if (rgb) { save_rgb(G.icon_path, rgb, 256, 256); free(rgb); }
            SDL_SetRenderTarget(G.ren, NULL);
            SDL_DestroyTexture(icon);
        }
    }
}

/* ================================================================ calibration */
static int   cal_step;
static float cal_u[4], cal_v[4];
static int   cal_msg_ticks;          /* >0: showing result, then quit */
static bool  cal_ok;
static float cal_tx[4], cal_ty[4];        /* screen-normalised target positions */
static const float cal_cx[4] = { 110, 850, 110, 850 }, cal_cy[4] = { 80, 80, 460, 460 };   /* same targets in canvas px */

static bool solve3(double A[3][4], double out[3])
{
    for (int c = 0; c < 3; c++) {
        int piv = c;
        for (int r = c + 1; r < 3; r++) if (fabs(A[r][c]) > fabs(A[piv][c])) piv = r;
        if (fabs(A[piv][c]) < 1e-9) return false;
        if (piv != c) for (int k = 0; k < 4; k++) { double t = A[c][k]; A[c][k] = A[piv][k]; A[piv][k] = t; }
        for (int r = 0; r < 3; r++) {
            if (r == c) continue;
            double f = A[r][c] / A[c][c];
            for (int k = c; k < 4; k++) A[r][k] -= f * A[c][k];
        }
    }
    for (int i = 0; i < 3; i++) out[i] = A[i][3] / A[i][i];
    return true;
}

/* Least-squares affine fit: device (u,v) -> screen (x,y), x = a*u + b*v + c. */
static bool fit_affine(const float *u, const float *v, const float *x, const float *y, int n, float *out)
{
    double M[3][4] = {{0}}, N[3][4] = {{0}}, ox[3], oy[3];
    for (int i = 0; i < n; i++) {
        double r[3] = { u[i], v[i], 1.0 };
        for (int a = 0; a < 3; a++) {
            for (int b = 0; b < 3; b++) { M[a][b] += r[a] * r[b]; N[a][b] += r[a] * r[b]; }
            M[a][3] += r[a] * x[i];
            N[a][3] += r[a] * y[i];
        }
    }
    if (!solve3(M, ox) || !solve3(N, oy)) return false;
    for (int i = 0; i < 3; i++) { out[i] = (float)ox[i]; out[3 + i] = (float)oy[i]; }
    return true;
}

/* --setup = fit the picture to the screen (step -1), then the four touch targets (steps 0..3). --calibrate = targets only. */
typedef struct { float x, y; int edge; float d; const char *label; } FitBtn;
static const FitBtn fit_btn[8] = {
    { 150, 270, 0, -1, "<" }, { 270, 270, 0, +1, ">" },       /* left edge: out / in */
    { 690, 270, 2, +1, "<" }, { 810, 270, 2, -1, ">" },       /* right edge: in / out */
    { 420, 105, 1, -1, "^" }, { 540, 105, 1, +1, "V" },       /* top edge: out / in */
    { 420, 472, 3, +1, "^" }, { 540, 472, 3, -1, "V" },       /* bottom edge: in / out */
};
#define FIT_BW 104.0f
#define FIT_BH 84.0f

static void cal_targets(void)
{
    for (int k = 0; k < 4; k++) {
        cal_tx[k] = (G.dest.x + cal_cx[k] * G.dest.w / (float)PG_W) / (float)G.out_w;
        cal_ty[k] = (G.dest.y + cal_cy[k] * G.dest.h / (float)PG_H) / (float)G.out_h;
    }
}

static int calib_init(SDL_Renderer *r)
{
    (void)r;
    cal_on = false; cal_msg_ticks = 0;
    cal_step = G.setup ? -1 : 0;
    if (G.setup) fit_on = true;
    return 0;
}

static bool in_box(const PG_Touch *t, float cx, float cy, float w, float h) { return fabsf(t->x - cx) < w * 0.5f && fabsf(t->y - cy) < h * 0.5f; }

static void calib_update(void)
{
    if (cal_msg_ticks > 0) { if (--cal_msg_ticks == 0) { if (cal_ok) pg_quit(); else cal_step = 0; } return; }
    if (cal_step == -1) {                                  /* fit the picture */
        for (int i = 0; i < PG_MAX_TOUCH; i++) {
            const PG_Touch *t = &touch[i];
            if (t->state == PG_TOUCH_NONE || t->state == PG_TOUCH_UP) continue;
            bool fire = t->state == PG_TOUCH_DOWN || (t->ticks > 24 && t->ticks % 4 == 0);     /* hold to repeat */
            for (int k = 0; k < 8 && fire; k++) {
                if (!in_box(t, fit_btn[k].x, fit_btn[k].y, FIT_BW + 16, FIT_BH + 16)) continue;
                float v = fit[fit_btn[k].edge] + fit_btn[k].d * 0.002f;
                fit[fit_btn[k].edge] = v < 0 ? 0 : v > 0.2f ? 0.2f : v;
                if (t->state == PG_TOUCH_DOWN) pg_sfx_tap(0.5f);
            }
            if (t->state != PG_TOUCH_DOWN) continue;
            if (in_box(t, 480, 345, 200, 70)) { memset(fit, 0, sizeof fit); pg_sfx_tap(0.5f); }               /* RESET */
            else if (in_box(t, 480, 250, 260, 90)) {                                                             /* NEXT */
                if (!fit_save()) pg_log("could not save display fit to %s", fit_path);
                else pg_log("display fit saved to %s", fit_path);
                pg_sfx_chime(4, 0.5f);
                cal_step = 0;
                return;                                   /* the tap that pressed NEXT must not count as target 1 */
            }
        }
        return;
    }
    cal_targets();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (touch[i].state != PG_TOUCH_DOWN || cal_step >= 4) continue;
        cal_u[cal_step] = raw[i].ddx; cal_v[cal_step] = raw[i].ddy;
        pg_sfx_chime(cal_step + 2, 0.5f);
        cal_step++;
        break;
    }
    if (cal_step == 4) {
        float out[6];
        cal_ok = fit_affine(cal_u, cal_v, cal_tx, cal_ty, 4, out) && cal_sane(out);
        if (cal_ok) {
            cal_ok = cal_save(out);
            if (cal_ok) pg_log("calibration saved to %s", cal_path);
            else pg_log("could not save calibration to %s", cal_path);
        } else pg_log("calibration result looks wrong - try again");
        cal_msg_ticks = 120;
        cal_step = 4;
    }
}

static void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *m)
{
    pg_text(r, cx - (float)pg_text_width_px(m, scale) * 0.5f, y, scale, c, "%s", m);
}

static void calib_render(SDL_Renderer *r)
{
    SDL_SetRenderDrawColor(r, 18, 22, 48, 255);
    SDL_RenderClear(r);
    if (cal_msg_ticks > 0) {
        text_c(r, PG_W / 2.0f, PG_H / 2.0f - 14, 4, pg_rgb(255, 255, 255), cal_ok ? "SAVED. THANK YOU!" : "THAT LOOKED WRONG. TRY AGAIN.");
        return;
    }
    if (cal_step == -1) {
        PG_Color g = pg_rgb(60, 255, 120), w = pg_rgb(255, 255, 255);
        pg_rect(r, PG_W / 2.0f, 4, PG_W, 8, 0, g); pg_rect(r, PG_W / 2.0f, PG_H - 4, PG_W, 8, 0, g);
        pg_rect(r, 4, PG_H / 2.0f, 8, PG_H, 0, g); pg_rect(r, PG_W - 4, PG_H / 2.0f, 8, PG_H, 0, g);
        for (int k = 0; k < 4; k++) {                      /* corner blocks: all four must be fully visible */
            float x = (k & 1) ? PG_W - 22.0f : 22.0f, y = (k & 2) ? PG_H - 22.0f : 22.0f;
            pg_rect(r, x, y, 44, 44, 0, g);
        }
        text_c(r, PG_W / 2.0f, 165, 2, w, "MOVE EACH EDGE UNTIL THE GREEN BORDER");
        text_c(r, PG_W / 2.0f, 187, 2, w, "JUST TOUCHES THE EDGE OF THE SCREEN");
        for (int k = 0; k < 8; k++) {
            pg_rect(r, fit_btn[k].x, fit_btn[k].y, FIT_BW, FIT_BH, 0, pg_rgb(70, 90, 170));
            text_c(r, fit_btn[k].x + 3, fit_btn[k].y - 21, 6, w, fit_btn[k].label);
        }
        pg_rect(r, 480, 250, 244, 76, 0, pg_rgb(40, 170, 90));  text_c(r, 480, 236, 4, w, "NEXT");
        pg_rect(r, 480, 345, 184, 56, 0, pg_rgb(120, 70, 70));  text_c(r, 480, 335, 3, w, "RESET");
        char buf[64];
        snprintf(buf, sizeof buf, "L %.1f  T %.1f  R %.1f  B %.1f %%", fit[0] * 100, fit[1] * 100, fit[2] * 100, fit[3] * 100);
        text_c(r, PG_W / 2.0f, 390, 2, pg_rgb(150, 160, 200), buf);
        return;
    }
    if (cal_step < 4) {
        float x = cal_cx[cal_step], y = cal_cy[cal_step];
        float pulse = 1.0f + 0.12f * sinf(pg_time() * 6.0f);
        pg_glow(r, x, y, 90 * pulse, pg_rgb(80, 160, 255));
        pg_ring(r, x, y, 38 * pulse, 6, pg_rgb(255, 255, 255));
        pg_disc(r, x, y, 10, pg_rgb(255, 220, 80));
        char buf[48]; snprintf(buf, sizeof buf, "TOUCH THE CIRCLE  %d/4", cal_step + 1);
        text_c(r, PG_W / 2.0f, PG_H / 2.0f - 10, 3, pg_rgb(200, 215, 255), buf);
        text_c(r, PG_W / 2.0f, PG_H / 2.0f + 30, 2, pg_rgb(120, 130, 170), "PRESS ESC TO CANCEL");
    }
}

static const PG_Game calib_game = { "calibrate", "Screen setup", calib_init, calib_update, calib_render, NULL };

/* ============================================================== diagnostics */
static int do_info(void)
{
    SDL_version v; SDL_GetVersion(&v);
    printf("SDL %d.%d.%d (built against %d.%d.%d)\n", v.major, v.minor, v.patch, SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL);
    if (!getenv("SDL_VIDEODRIVER") && !getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) SDL_setenv("SDL_VIDEODRIVER", "kmsdrm", 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) { printf("SDL_Init failed: %s\n", SDL_GetError()); return 1; }
    printf("video driver: %s\n", SDL_GetCurrentVideoDriver());
    for (int d = 0; d < SDL_GetNumVideoDisplays(); d++) {
        SDL_DisplayMode m;
        const char *nm = SDL_GetDisplayName(d);
        if (SDL_GetDesktopDisplayMode(d, &m) == 0) printf("display %d: %s  %dx%d @%dHz  (%d modes)\n", d, nm ? nm : "?", m.w, m.h, m.refresh_rate, SDL_GetNumDisplayModes(d));
    }
    printf("audio driver: %s\n", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(none)");
    for (int i = 0; i < SDL_GetNumAudioDevices(0); i++) printf("audio out %d: %s\n", i, SDL_GetAudioDeviceName(i, 0));
    int nt = SDL_GetNumTouchDevices();
    printf("touch devices: %d\n", nt);
    for (int i = 0; i < nt; i++) { const char *n = SDL_GetTouchName(i); printf("  touch %d: %s\n", i, n ? n : "?"); }
    pad_env_init();
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0) {
        int nj = SDL_NumJoysticks(), shown = 0;
        for (int i = 0; i < nj; i++) {
            const char *jn = SDL_JoystickNameForIndex(i);
            char gs[33]; SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), gs, sizeof gs);
            printf("  joystick %d: %s  guid %s  %s%s\n", i, jn ? jn : "?", gs, SDL_IsGameController(i) ? "(known game controller)" : "(no SDL mapping: the SDK builds a generic one if it looks like a gamepad)",
                   pgpi_name_is_sensor(jn) ? " [sensor/touchpad part, ignored]" : "");
            shown++;
        }
        printf("joysticks SDL sees: %d\n", shown);
        PGPI_Scan sc; char line[220];
        pgpi_scan_input(pad_sysroot, pad_devroot, 0, &sc);
        int code = pgpi_diag(&sc, 0, line, sizeof line);
        printf("controller scan of /dev/input: code %d: %s\n", code, line);
    }
    pg_evdev_start();
    int ne = pg_evdev_count();
    printf("native evdev touch devices (fallback reader): %d\n", ne);
    pg_evdev_stop(NULL);
    if (nt == 0 && ne == 0) printf("  (none found: check the USB cable and that this user is in the 'input' group)\n");
    SDL_Quit();
    return 0;
}

/* ================================================================ main loop */
static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s [options]\n"
        "  --headless          dummy audio/video, software renderer, deterministic\n"
        "  --frames N          stop after N update ticks\n"
        "  --touch-script F    inject touches from script F\n"
        "  --screenshot P      write last frame to P (.png or .bmp)\n"
        "  --icon P.bmp        write a 256x256 launcher icon\n"
        "  --seed N            seed the random generator\n"
        "  --windowed | --fullscreen\n"
        "  --fps               log performance every 2 s\n"
        "  --setup             fit the picture to the screen, then touch calibration (for the grown-up)\n"
        "  --calibrate         touch calibration only\n"
        "  --info              list video, audio and touch devices\n", prog);
}

static bool parse_args(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        #define NEED() do { if (i + 1 >= argc) { fprintf(stderr, "%s needs a value\n", a); return false; } } while (0)
        if (!strcmp(a, "--headless")) G.headless = true;
        else if (!strcmp(a, "--frames"))       { NEED(); G.max_frames = (uint32_t)strtoul(argv[++i], NULL, 10); }
        else if (!strcmp(a, "--touch-script")) { NEED(); G.script_path = argv[++i]; }
        else if (!strcmp(a, "--screenshot"))   { NEED(); G.shot_path = argv[++i]; }
        else if (!strcmp(a, "--icon"))         { NEED(); G.icon_path = argv[++i]; }
        else if (!strcmp(a, "--seed"))         { NEED(); G.seed = (uint32_t)strtoul(argv[++i], NULL, 10); G.seed_set = true; }
        else if (!strcmp(a, "--windowed"))     G.windowed = true;
        else if (!strcmp(a, "--fullscreen"))   G.fullscreen = true;
        else if (!strcmp(a, "--fps"))          G.show_fps = true;
        else if (!strcmp(a, "--calibrate"))    G.calibrate = true;
        else if (!strcmp(a, "--setup"))        G.calibrate = G.setup = true;
        else if (!strcmp(a, "--info"))         G.info_only = true;
        else { fprintf(stderr, "unknown option %s\n", a); return false; }
        #undef NEED
    }
    return true;
}

static bool init_video(const char *title)
{
    if (G.headless) {
        SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
        SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    } else if (!getenv("SDL_VIDEODRIVER") && !getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) {
        SDL_setenv("SDL_VIDEODRIVER", "kmsdrm", 0);        /* Pi OS Lite: no desktop, draw straight to the display */
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");         /* we use finger events only */
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    pad_env_init();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");     /* a pad keeps working while no window has focus (KMSDRM has none) */
    {
        const char *hid = getenv("PG_PAD_HIDAPI");                    /* see "controller information" above: SDL's default unless told */
        if (hid && (hid[0] == '0' || hid[0] == '1') && !hid[1]) { SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, hid); pg_log("controllers: HIDAPI %s (PG_PAD_HIDAPI)", hid[0] == '1' ? "forced on" : "off"); }
    }
    if (!G.headless) {                                                /* a readable gamepad node udev did not tag: ask SDL to take it anyway */
        PGPI_Scan sc;
        pgpi_scan_input(pad_sysroot, pad_devroot, 0, &sc);
        if (sc.readable_pad_path[0]) { SDL_setenv("SDL_JOYSTICK_DEVICE", sc.readable_pad_path, 0); pg_log("controllers: gamepad node %s is readable", sc.readable_pad_path); }
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { pg_log("SDL_Init failed: %s", SDL_GetError()); return false; }
    if (!G.headless) {
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) pg_log("no game controller support (%s)", SDL_GetError());
        else {                                         /* mappings taught on the menu's "OTHER" controller screen */
            char mp[640]; const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
            if (x && *x) snprintf(mp, sizeof mp, "%s/pi-games/gamecontrollerdb.txt", x);
            else snprintf(mp, sizeof mp, "%s/.config/pi-games/gamecontrollerdb.txt", h ? h : ".");
            int n = SDL_GameControllerAddMappingsFromFile(mp);
            if (n > 0) pg_log("loaded %d custom controller mapping(s)", n);
        }
    }
    pad_diag_refresh();                                /* the first line of the controller story: what /dev/input holds */
    const char *drv = SDL_GetCurrentVideoDriver();
    G.kms = drv && !SDL_strcasecmp(drv, "kmsdrm");     /* SDL spells its name "KMSDRM" */
    const char *pp = getenv("PG_PAD_POINTER");
    pad_pointer_allowed = pp && atoi(pp) != 0;
    const char *mt = getenv("PG_MOUSE_TOUCH");
    G.mouse_touch = mt ? atoi(mt) != 0 : !G.kms && !G.headless;   /* desktop dev: mouse acts as a finger */

    if (G.headless) {
        G.hsurf = SDL_CreateRGBSurfaceWithFormat(0, PG_W, PG_H, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!G.hsurf) { pg_log("surface: %s", SDL_GetError()); return false; }
        G.ren = SDL_CreateSoftwareRenderer(G.hsurf);
    } else {
        Uint32 wf = SDL_WINDOW_SHOWN;
        int ww = PG_W, wh = PG_H;
        SDL_DisplayMode want, desk;
        bool own_mode = false;
        if (G.kms && !G.windowed && SDL_GetDesktopDisplayMode(0, &desk) == 0) {
            /* On KMS/DRM the "desktop" mode is whatever mode the display was left in, and a program that ran before
             * (an outside game in a small window) can leave it in a 4:3 one. Ask for the monitor's best mode up to
             * 1920x1080 instead (SDL lists the largest first; PG_VIDEO_MODE=WxH names another). */
            int fw = 1920, fh = 1080, n = SDL_GetNumDisplayModes(0);
            const char *vm = getenv("PG_VIDEO_MODE");
            bool forced = vm && sscanf(vm, "%dx%d", &fw, &fh) == 2 && fw >= 320 && fh >= 200;
            if (!forced) { fw = 1920; fh = 1080; }
            for (int i = 0; i < n && !own_mode; i++) {
                if (SDL_GetDisplayMode(0, i, &want) != 0 || want.refresh_rate > 60) continue;
                if (forced ? (want.w == fw && want.h == fh) : (want.w <= fw && want.h <= fh)) own_mode = true;
            }
            if (own_mode && want.w == desk.w && want.h == desk.h) own_mode = false;      /* already there */
            if (own_mode) pg_log("display was left at %dx%d; using %dx%d @%dHz", desk.w, desk.h, want.w, want.h, want.refresh_rate);
        }
        if (own_mode) { wf |= SDL_WINDOW_FULLSCREEN; ww = want.w; wh = want.h; }
        else if ((G.kms || G.fullscreen) && !G.windowed) wf |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        else wf |= SDL_WINDOW_RESIZABLE;
        G.win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, wf);
        if (G.win && own_mode) SDL_SetWindowDisplayMode(G.win, &want);
        if (!G.win) { pg_log("window: %s", SDL_GetError()); return false; }
        if (G.kms && !getenv("SDL_RENDER_DRIVER")) SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
        G.ren = SDL_CreateRenderer(G.win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!G.ren) {
            pg_log("accelerated renderer unavailable (%s); using software", SDL_GetError());
            G.ren = SDL_CreateRenderer(G.win, -1, SDL_RENDERER_SOFTWARE);
        }
        if (G.kms || G.fullscreen || !G.mouse_touch) {
            /* No pointer, ever: the device is touch only. Hiding alone has not been enough on KMS/DRM (an IR touch frame
             * also reports itself as a mouse and the hardware cursor plane came back), so the cursor image itself is
             * replaced by a fully transparent one and hiding is repeated whenever a mouse event arrives. */
            SDL_Surface *cs = SDL_CreateRGBSurfaceWithFormat(0, 8, 8, 32, SDL_PIXELFORMAT_ARGB8888);
            if (cs) {
                SDL_FillRect(cs, NULL, 0);
                SDL_Cursor *blank = SDL_CreateColorCursor(cs, 0, 0);
                if (blank) SDL_SetCursor(blank);
                SDL_FreeSurface(cs);
            }
            SDL_ShowCursor(SDL_DISABLE);
            G.hide_cursor = true;
        }
    }
    if (!G.ren) { pg_log("renderer: %s", SDL_GetError()); return false; }

    SDL_RendererInfo info;
    SDL_GetRendererInfo(G.ren, &info);
    G.vsync = (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0;
    if (!(info.flags & SDL_RENDERER_TARGETTEXTURE)) { pg_log("renderer %s cannot render to textures", info.name); return false; }
    pg_log("video=%s renderer=%s vsync=%d headless=%d", drv ? drv : "?", info.name, G.vsync, G.headless);

    G.canvas = SDL_CreateTexture(G.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, PG_W * G.cscale, PG_H * G.cscale);
    if (!G.canvas) { pg_log("canvas: %s", SDL_GetError()); return false; }
    SDL_SetTextureScaleMode(G.canvas, SDL_ScaleModeLinear);
    update_metrics();
    return true;
}

static void tick_once(const PG_Game *g)
{
    script_apply(G.tick);
    if (remote_on) remote_tick();
    touch_tick_begin();
    pads_tick();
    gate_update();
    double t0 = now_s();
    g->update();
    G.work_acc_ms += (now_s() - t0) * 1000.0;
    G.tick++;
}

static void render_frame(const PG_Game *g)
{
    update_metrics();
    double t0 = now_s();
    pg_canvas_restore(G.ren);
    SDL_SetRenderDrawBlendMode(G.ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(G.ren, 0, 0, 0, 255);
    SDL_RenderClear(G.ren);
    g->render(G.ren);
    pg_canvas_restore(G.ren);
    gate_draw(G.ren);
    pads_draw(G.ren);
    if (G.show_fps && !G.headless) pg_text(G.ren, 8, PG_H - 18, 2, pg_rgb(255, 255, 0), "%.1f MS", G.frame_ms);
    hud_draw(G.ren);
    double upd_ms = G.work_acc_ms;
    double work = G.work_acc_ms + (now_s() - t0) * 1000.0;
    G.work_acc_ms = 0;
    G.stat_upd += upd_ms; G.stat_3d += pg3d_cpu_ms();
    { int tr = pg3d_last_tris(); G.stat_tris += (uint64_t)tr; if ((uint64_t)tr > G.stat_tris_max) G.stat_tris_max = (uint64_t)tr; }
    /* headless renders in software, which says nothing about the device: report only the game's own CPU there,
     * so code that sheds load above ~12 ms behaves in tests as it would on a healthy Pi */
    double fm = G.headless ? upd_ms + (double)pg3d_cpu_ms() : work;
    G.frame_ms = G.frame_ms == 0 ? (float)fm : G.frame_ms * 0.9f + (float)fm * 0.1f;
    G.stat_sum += work; if (work > G.stat_max) G.stat_max = work; G.stat_n++;

    if (remote_shot) remote_picture();
    if (!G.headless) {
        SDL_SetRenderTarget(G.ren, NULL);
        SDL_SetRenderDrawColor(G.ren, 0, 0, 0, 255);
        SDL_RenderClear(G.ren);
        SDL_RenderCopyF(G.ren, G.canvas, NULL, &G.dest);
        SDL_RenderPresent(G.ren);
    }
    if (G.show_fps) {
        G.fps_frames++; G.fps_work += work;
        double t = now_s();
        if (G.fps_t0 == 0) G.fps_t0 = t;
        if (t - G.fps_t0 >= 2.0) {
            pg_log("fps=%.1f work=%.2fms touches=%d", G.fps_frames / (t - G.fps_t0), G.fps_work / G.fps_frames, pg_touch_count());
            G.fps_t0 = t; G.fps_frames = 0; G.fps_work = 0;
        }
    }
}

static void main_loop(const PG_Game *g)
{
    double last = now_s(), acc = 0;
    while (!G.quit) {
        pump_events();
        if (G.quit) break;
        int steps = 1;
        if (!G.headless) {
            double t = now_s();
            acc += t - last; last = t;
            if (acc > 0.1) acc = 0.1;                     /* after a stall, do not fast-forward */
            steps = (int)(acc / PG_DT);
            acc -= steps * PG_DT;
            if (steps == 0) { SDL_Delay(1); continue; }
        }
        for (int i = 0; i < steps; i++) tick_once(g);
        render_frame(g);
        if (G.max_frames && G.tick >= G.max_frames) break;
    }
}

int pg_run(const PG_Game *game, int argc, char **argv)
{
    memset(&G, 0, sizeof G);
    G.game = game;
    if (!game || !game->update || !game->render) { fprintf(stderr, "pg_run: game needs update and render\n"); return 64; }
    if (!parse_args(argc, argv)) { usage(argv[0]); return 64; }
    if (G.info_only) return do_info();

    pg_srand(G.seed_set ? G.seed : G.headless ? 1u : (uint32_t)time(NULL) ^ (uint32_t)SDL_GetTicks());
    cal_load();
    fit_load();
    if (G.script_path && !G.headless && G.max_frames == 0) pg_log("note: touch script without --frames runs until you quit");

    const PG_Game *g = G.calibrate ? &calib_game : game;
    G.cscale = g->canvas_scale == 2 ? 2 : 1;
    if (!init_video(g->title ? g->title : "pi-games")) { if (SDL_WasInit(0)) SDL_Quit(); return 1; }
    pg_gfx_init(G.ren);
    pg3d_init(G.ren);
    pg_audio_init(G.headless);
    if (!G.headless && !getenv("PG_NO_EVDEV") && SDL_GetNumTouchDevices() == 0) {
        pg_log("SDL reports no touch device; trying to read /dev/input directly (set PG_NO_EVDEV=1 to disable)");
        pg_evdev_start();
        G.evdev = true;
    }
    if (G.script_path) script_load(G.script_path);
    { const char *rm = getenv("PG_REMOTE"); if (rm && atoi(rm) != 0) { remote_on = pg_remote_start(g->id); if (remote_on) pg_log("web remote channel on"); } }

    int rc = 0;
    pg_canvas_restore(G.ren);
    if (g->init && g->init(G.ren) != 0) { pg_log("%s: init failed", g->id ? g->id : "game"); rc = 2; }
    else {
        main_loop(g);
        write_outputs();
        if (G.max_frames && G.stat_n)
            pg_log("done: ticks=%llu avg_work=%.2fms max_work=%.2fms update=%.2fms cpu3d=%.2fms tris_avg=%llu tris_max=%llu (this machine; "
                   "work includes software rasterising; the Pi Zero 2 W runs update+cpu3d roughly 8x slower)",
                   (unsigned long long)G.tick, G.stat_sum / G.stat_n, G.stat_max, G.stat_upd / G.stat_n, G.stat_3d / G.stat_n,
                   (unsigned long long)(G.stat_tris / G.stat_n), (unsigned long long)G.stat_tris_max);
        pg_audio_samples_off();
        if (g->shutdown) g->shutdown();
    }

    if (G.evdev) pg_evdev_stop(NULL);
    if (remote_on) { pg_remote_stop(); if (remote_tex) SDL_DestroyTexture(remote_tex); remote_tex = NULL; remote_on = false; }
    pg_audio_shutdown();
    pg3d_shutdown();
    pg_gfx_shutdown();
    if (G.canvas) SDL_DestroyTexture(G.canvas);
    if (G.ren) SDL_DestroyRenderer(G.ren);
    if (G.win) SDL_DestroyWindow(G.win);
    if (G.hsurf) SDL_FreeSurface(G.hsurf);
    SDL_Quit();
    free(sev); sev = NULL; sev_n = sev_cap = 0;
    return rc;
}

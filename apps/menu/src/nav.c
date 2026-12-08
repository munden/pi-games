/* nav.c - see nav.h */
#include "nav.h"

#include <math.h>

static bool active, was;
static int rep;

bool nav_active(void) { return active; }

bool nav_read(int *dx, int *dy, uint32_t *pressed)
{
    int x = 0, y = 0;
    uint32_t pr = 0;
    *dx = *dy = 0; *pressed = 0;
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_Pad *p = pg_pad(i);
        if (!p->connected) continue;
        pr |= p->pressed;
        if ((p->held & PG_PAD_LEFT) || p->lx < -0.6f) x = -1;
        if ((p->held & PG_PAD_RIGHT) || p->lx > 0.6f) x = 1;
        if ((p->held & PG_PAD_UP) || p->ly < -0.6f) y = -1;
        if ((p->held & PG_PAD_DOWN) || p->ly > 0.6f) y = 1;
    }
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (t[i].state == PG_TOUCH_DOWN) active = false;   /* fingers took over */
    bool step = false;
    if (!x && !y) { was = false; rep = 0; }
    else if (!was) { was = true; rep = 22; step = true; }        /* first step at once, then repeat while held */
    else if (--rep <= 0) { rep = 8; step = true; }
    if (!x && !y && !pr) return false;
    if (!active) { active = true; return true; }                 /* the first input only shows where the focus is */
    if (step) { *dx = x; *dy = x ? 0 : y; }
    *pressed = pr;
    return true;
}

static int best(const float *x, const float *y, int n, int cur, int dx, int dy, float cone)
{
    int b = -1;
    float bs = 1e9f;
    for (int i = 0; i < n; i++) {
        if (i == cur) continue;
        float ex = x[i] - x[cur], ey = y[i] - y[cur];
        float along = ex * (float)dx + ey * (float)dy, cross = fabsf(ex * (float)dy - ey * (float)dx);
        if (along < 4.0f || along < cross * cone) continue;
        float s = along + 2.5f * cross;
        if (s < bs) { bs = s; b = i; }
    }
    return b;
}

int nav_move(const float *x, const float *y, int n, int cur, int dx, int dy)
{
    if (n <= 0 || (!dx && !dy)) return cur;
    if (cur < 0 || cur >= n) return 0;
    int b = best(x, y, n, cur, dx, dy, 0.5f);
    if (b < 0) b = best(x, y, n, cur, dx, dy, 0.0f);             /* nothing straight ahead: anything on that side */
    return b < 0 ? cur : b;
}

static PG_Color glow(void)
{
    float k = 0.5f + 0.5f * sinf(pg_time() * 4.0f);              /* a slow pulse, well under 1 Hz */
    return pg_rgba(255, (uint8_t)(226.0f + 20.0f * k), (uint8_t)(120.0f + 60.0f * k), 255);
}

void nav_frame(SDL_Renderer *r, float cx, float cy, float w, float h)
{
    PG_Color c = glow();
    float x0 = cx - w * 0.5f, x1 = cx + w * 0.5f, y0 = cy - h * 0.5f, y1 = cy + h * 0.5f, th = 5.0f;
    pg_line(r, x0, y0, x1, y0, th, c); pg_line(r, x1, y0, x1, y1, th, c);
    pg_line(r, x1, y1, x0, y1, th, c); pg_line(r, x0, y1, x0, y0, th, c);
}

void nav_circle(SDL_Renderer *r, float cx, float cy, float rad) { pg_ring(r, cx, cy, rad, 5.0f, glow()); }

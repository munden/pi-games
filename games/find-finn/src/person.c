/* person.c - bodies, poses and clothes. Heads, hair and hats live in face.c.
 *
 * Everything is built in a local frame (feet at 0,0, y up is negative, +x is the way the person faces) and mapped to the
 * picture through Path's affine transform; limbs are stroke polygons through joints, garments are silhouettes cut from
 * the body profile and filled through a pattern shader (stripes follow the cloth: across the sleeves, down the torso). */
#include "person_int.h"
#include <math.h>
#include <string.h>

static const Body BODIES[BODY_COUNT] = {
    /* leg torso neck  hr   sh    ch    wa    hi    arm  limb stoop */
    { 25, 20.0f, 1.8f, 7.1f, 8.0f, 7.2f, 6.3f, 7.0f, 10.0f, 1.00f, 0.0f },     /* average */
    { 31, 21.5f, 2.4f, 6.4f, 7.0f, 5.9f, 5.0f, 5.9f, 11.5f, 0.88f, 0.0f },     /* tall, slim */
    { 25, 20.5f, 1.4f, 7.6f, 10.6f, 10.0f, 9.2f, 8.6f, 10.4f, 1.20f, 0.0f },   /* broad */
    { 19, 17.5f, 1.2f, 7.4f, 8.8f, 8.8f, 8.4f, 8.2f, 8.6f, 1.12f, 0.0f },      /* short, stocky */
    { 22, 20.0f, 1.4f, 7.4f, 8.8f, 10.2f, 11.2f, 9.6f, 9.2f, 1.10f, 0.0f },    /* round */
    { 15, 13.5f, 0.9f, 7.3f, 5.9f, 5.4f, 5.0f, 5.5f, 7.2f, 0.82f, 0.0f },      /* child */
    { 23, 17.5f, 1.4f, 6.9f, 7.2f, 6.6f, 6.5f, 6.8f, 9.6f, 0.92f, 3.8f },      /* elderly, stooped */
    { 28, 20.5f, 2.0f, 7.0f, 9.8f, 8.6f, 5.8f, 6.6f, 10.6f, 1.05f, 0.0f },     /* athletic */
    { 27, 19.5f, 2.0f, 6.9f, 7.2f, 7.6f, 4.4f, 9.2f, 9.6f, 0.95f, 0.0f },      /* curvy */
    { 11, 11.5f, 0.7f, 7.0f, 5.1f, 4.9f, 4.9f, 5.0f, 6.0f, 0.78f, 0.0f },      /* toddler */
};

typedef struct { float leg[2][2], arm[2][2], lean, hop, tilt; } PoseDef;     /* degrees from straight down, + = the way it faces */
static const PoseDef POSES[POSE_COUNT] = {
    /* stand  */ { { { 4, 0 }, { -5, 0 } }, { { -9, -4 }, { 9, 4 } }, 0, 0, 0 },
    /* walk   */ { { { -20, -38 }, { 22, 12 } }, { { -18, -8 }, { 16, 30 } }, 1.5f, 0, 0 },
    /* wave   */ { { { 4, 0 }, { -5, 0 } }, { { -9, -4 }, { 125, 166 } }, 0, 0, 0 },
    /* sit    */ { { { 68, 96 }, { 82, 88 } }, { { -14, -4 }, { 24, 50 } }, 0, 0, 0 },
    /* carry  */ { { { 12, 4 }, { -10, -8 } }, { { -6, 74 }, { 6, -74 } }, 0, 0, 0 },
    /* point  */ { { { 4, 0 }, { -5, 0 } }, { { -9, -4 }, { 82, 86 } }, 0, 0, 0 },
    /* run    */ { { { -38, -100 }, { 54, 12 } }, { { -56, -34 }, { 54, 122 } }, 6, 3.0f, 0 },
    /* dance  */ { { { -18, 0 }, { 26, 42 } }, { { -128, -160 }, { 112, 150 } }, -2, 1.5f, 0 },
    /* cross  */ { { { 3, 0 }, { -3, 0 } }, { { 12, 98 }, { -12, -98 } }, 0, 0, 0 },
    /* lookup */ { { { 4, 0 }, { -5, 0 } }, { { -9, -4 }, { 100, -152 } }, -1, 0, 1 },
    /* cheer  */ { { { -8, 0 }, { 8, 0 } }, { { -150, -172 }, { 150, 172 } }, 0, 1.5f, 0 },
    /* hips   */ { { { -6, 0 }, { 6, 0 } }, { { -46, 32 }, { 46, -32 } }, 0, 0, 0 },
};

static float bx0, by0, bx1, by1;
void person_bounds(float *x0, float *y0, float *x1, float *y1) { *x0 = bx0; *y0 = by0; *x1 = bx1; *y1 = by1; }

void pbegin(Path *P, const Geo *g) { path_begin(P, g->ox, g->oy, g->sx, g->sy); }
uint32_t olc_(uint32_t c) { return p_olc(c); }

void shape_(Img *im, const Path *P, uint32_t ol, float olw, Shd *s)
{
    for (int i = 0; i < P->n; i++) {
        if (P->x[i] < bx0) bx0 = P->x[i];
        if (P->x[i] > bx1) bx1 = P->x[i];
        if (P->y[i] < by0) by0 = P->y[i];
        if (P->y[i] > by1) by1 = P->y[i];
    }
    p_shape(im, P, ol, olw, s);
}

static Path P1, P2;
static inline float rad(float d) { return d * (PG_PI / 180.0f); }
static inline float sm(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

static void W(const Geo *g, float lx, float ly, float *x, float *y) { *x = g->ox + lx * g->sx; *y = g->oy + ly * g->sy; }
static void line_l(Img *im, const Geo *g, float x0, float y0, float x1, float y1, float w, uint32_t c)
{
    float ax, ay, bx, by;
    W(g, x0, y0, &ax, &ay); W(g, x1, y1, &bx, &by);
    p_cap(im, ax, ay, bx, by, w * g->s, 0, c);
}
static void ell_l(Img *im, const Geo *g, float cx, float cy, float rx, float ry, uint32_t c, bool outline, float lit)
{
    Shd sh; shd_flat(&sh, c, lit);
    pbegin(&P1, g); path_ell(&P1, cx, cy, rx, ry, 14);
    shape_(im, &P1, outline ? p_olc(c) : 0, g->olw, &sh);
}
static void rrect_path(Path *P, float cx, float cy, float w, float h, float r)
{
    float hw = w * 0.5f, hh = h * 0.5f;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    float c[] = { cx - hw + r, cy - hh, cx + hw - r, cy - hh, cx + hw, cy - hh + r, cx + hw, cy + hh - r, cx + hw - r, cy + hh, cx - hw + r, cy + hh, cx - hw, cy + hh - r, cx - hw, cy - hh + r };
    for (int i = 0; i < 8; i++) path_add(P, c[2 * i], c[2 * i + 1]);
}
static void rrect_l(Img *im, const Geo *g, float cx, float cy, float w, float h, float r, uint32_t c, bool outline, float lit)
{
    Shd sh; shd_flat(&sh, c, lit);
    pbegin(&P1, g); rrect_path(&P1, cx, cy, w, h, r);
    shape_(im, &P1, outline ? p_olc(c) : 0, g->olw, &sh);
}

/* ---------------------------------------------------------------- geometry */
static void geo_make(Geo *g, const Person *p, float x, float y, float s)
{
    const Body *b = &BODIES[p->body];
    PoseDef pd = POSES[p->pose];
    memset(g, 0, sizeof *g);
    g->p = p; g->b = b; g->f = (float)p->face; g->s = s; g->ox = x; g->oy = y; g->sx = s * g->f; g->sy = s;
    g->olw = 2.3f * (s < 1.0f ? 1.0f : 0.3f + 0.7f * s);
    if (p->pose == POSE_WALK || p->pose == POSE_RUN || p->pose == POSE_DANCE) {
        float k = p->pv == 0 ? 0.78f : p->pv == 1 ? 1.0f : 1.22f;
        for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) { pd.leg[i][j] *= k; if (p->pose != POSE_DANCE) pd.arm[i][j] *= k; }
    } else if (p->pose == POSE_WAVE || p->pose == POSE_CHEER) {
        pd.arm[1][1] += ((float)p->pv - 1.0f) * 16.0f; pd.arm[0][1] -= ((float)p->pv - 1.0f) * 10.0f * (p->pose == POSE_CHEER);
    } else if (p->pose != POSE_SIT && p->pose != POSE_CARRY) {
        pd.arm[0][0] -= ((float)p->pv - 1.0f) * 5.0f; pd.arm[1][0] += ((float)p->pv - 1.0f) * 5.0f;
    }
    float thigh = (b->leg - 2.4f) * 0.5f, shin = thigh, drop = 0, rk[2], ra[2];
    for (int i = 0; i < 2; i++) {
        float a1 = rad(pd.leg[i][0]), a2 = rad(pd.leg[i][1]);
        g->hipx[i] = (i ? 1.0f : -1.0f) * b->hi * 0.5f;
        g->kx[i] = g->hipx[i] + thigh * sinf(a1); rk[i] = thigh * cosf(a1);
        g->ax[i] = g->kx[i] + shin * sinf(a2); ra[i] = rk[i] + shin * cosf(a2);
        g->aang[i] = a2;
        if (ra[i] + 2.4f > drop) drop = ra[i] + 2.4f;
    }
    g->hipy = -(drop + pd.hop);
    for (int i = 0; i < 2; i++) { g->ky[i] = g->hipy + rk[i]; g->ay[i] = g->hipy + ra[i]; }
    float lean = pd.lean + (b->stoop > 0 ? 12.0f : 0.0f);
    g->lean = b->torso * sinf(rad(lean));
    g->ys = g->hipy - b->torso * cosf(rad(lean));
    float L1 = b->arm, L2 = 0.9f * b->arm;
    for (int i = 0; i < 2; i++) {
        g->jx[i] = g->lean + (i ? 1.0f : -1.0f) * (b->sh - 1.7f); g->jy[i] = g->ys + 2.0f;
        float a1 = rad(pd.arm[i][0]), a2 = rad(pd.arm[i][1]);
        g->ex[i] = g->jx[i] + L1 * sinf(a1); g->ey[i] = g->jy[i] + L1 * cosf(a1);
        g->wx[i] = g->ex[i] + L2 * sinf(a2); g->wy[i] = g->ey[i] + L2 * cosf(a2);
        g->hdx[i] = g->wx[i] + 1.5f * sinf(a2); g->hdy[i] = g->wy[i] + 1.5f * cosf(a2);
    }
    g->neckx = g->lean; g->necky = g->ys - 0.5f;
    static const float HW[HEAD_COUNT] = { 0.93f, 1.0f, 0.97f, 1.0f, 0.84f, 1.03f }, HH[HEAD_COUNT] = { 1.05f, 0.97f, 1.0f, 1.04f, 1.17f, 0.95f };
    g->hw = b->hr * HW[p->head]; g->hh = b->hr * HH[p->head];
    g->tilt = pd.tilt;
    g->hcx = g->neckx + b->stoop * 0.9f - pd.tilt * 0.6f;
    g->hcy = g->ys - b->neck - g->hh + 1.0f;
}

/* ---------------------------------------------------------------- torso profile */
static float prof(const Geo *g, float t)
{
    const Body *b = g->b;
    float w0 = b->sh * 0.93f, w1 = b->ch, w2 = b->wa, w3 = b->hi;
    if (t <= 0) return w0;
    if (t < 0.2f) return w0 + (w1 - w0) * sm(t / 0.2f);
    if (t < 0.62f) return w1 + (w2 - w1) * sm((t - 0.2f) / 0.42f);
    if (t < 1.0f) return w2 + (w3 - w2) * sm((t - 0.62f) / 0.38f);
    return w3;
}
static float ty_(const Geo *g, float t) { return g->ys + t * (g->hipy - g->ys); }
static float tx_(const Geo *g, float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return g->lean * (1.0f - t); }

/* silhouette of the torso from t_top to t_bot (0 = shoulder line, 1 = hip joint); hem_dy: px of cloth below the hips */
static void torso_path(Path *P, const Geo *g, float t_top, float t_bot, float grow, float hem_dy, float flare, float nw, float nd)
{
    float L[64], R[64];
    int nl = 0, nr = 0;
    float x0 = tx_(g, 0), ys = g->ys, w0 = prof(g, 0) + grow;
    if (t_top <= 0.001f) {
        L[nl++] = x0 - nw; L[nl++] = ys - 1.3f;
        L[nl++] = x0 - g->b->sh * 0.55f; L[nl++] = ys - 0.7f;
        L[nl++] = x0 - w0; L[nl++] = ys + 1.4f;
        R[nr++] = x0 + w0; R[nr++] = ys + 1.4f;
        R[nr++] = x0 + g->b->sh * 0.55f; R[nr++] = ys - 0.7f;
        R[nr++] = x0 + nw; R[nr++] = ys - 1.3f;
    }
    static const float T[] = { 0.12f, 0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f };
    float last_t = t_top;
    if (t_top > 0.001f) { float w = prof(g, t_top) + grow; L[nl++] = tx_(g, t_top) - w; L[nl++] = ty_(g, t_top); R[nr++] = tx_(g, t_top) + w; R[nr++] = ty_(g, t_top); }
    for (int i = 0; i < 7; i++) {
        float t = T[i];
        if (t <= t_top + 0.02f) continue;
        if (t > t_bot + 0.001f) break;
        float w = prof(g, t) + grow, y = ty_(g, t);
        L[nl++] = tx_(g, t) - w; L[nl++] = y; R[nr++] = tx_(g, t) + w; R[nr++] = y;
        last_t = t;
    }
    if (t_bot < 1.0f && last_t < t_bot - 0.02f) {
        float w = prof(g, t_bot) + grow, y = ty_(g, t_bot);
        L[nl++] = tx_(g, t_bot) - w; L[nl++] = y; R[nr++] = tx_(g, t_bot) + w; R[nr++] = y;
    }
    float ybot;
    if (t_bot >= 1.0f && hem_dy > 0.01f) {
        float wh = g->b->hi + grow;
        L[nl++] = -wh - flare * 0.5f; L[nl++] = g->hipy + hem_dy * 0.5f; R[nr++] = wh + flare * 0.5f; R[nr++] = g->hipy + hem_dy * 0.5f;
        L[nl++] = -wh - flare; L[nl++] = g->hipy + hem_dy; R[nr++] = wh + flare; R[nr++] = g->hipy + hem_dy;
        ybot = g->hipy + hem_dy;
    } else ybot = nl ? L[nl - 1] : g->hipy;
    path_cr(P, L, nl / 2, 0, 2);
    float lbx = L[nl - 2], rbx = R[nr - 2];
    path_add(P, (lbx + rbx) * 0.5f, ybot + 0.7f);
    float RR[64];
    for (int i = 0; i < nr / 2; i++) { RR[2 * i] = R[nr - 2 - 2 * i]; RR[2 * i + 1] = R[nr - 1 - 2 * i]; }
    path_cr(P, RR, nr / 2, 0, 2);
    if (t_top <= 0.001f && nd > 0.05f) {
        float c[] = { x0 + nw, ys - 1.3f, x0, ys - 1.3f + nd, x0 - nw, ys - 1.3f };
        path_add(P, x0 + nw * 0.6f, ys - 1.3f + nd * 0.55f);
        path_add(P, x0, ys - 1.3f + nd);
        path_add(P, x0 - nw * 0.6f, ys - 1.3f + nd * 0.55f);
        (void)c;
    }
}

/* ---------------------------------------------------------------- shaders for cloth */
static float base_period(int pat)
{
    switch (pat) {
    case PAT_HSTRIPE: return 5.2f; case PAT_VSTRIPE: return 4.8f; case PAT_DIAG: return 5.6f; case PAT_DOTS: return 4.4f;
    case PAT_CHECK: return 3.8f; case PAT_PLAID: return 4.0f; case PAT_ZIGZAG: return 4.4f; case PAT_FLORAL: return 4.2f;
    case PAT_STARS: return 4.0f; case PAT_ARGYLE: return 5.6f; case PAT_WAVES: return 4.6f; default: return 5.0f;
    }
}

/* the person's garment pattern; the frame is given in local coordinates (origin and a unit axis along the cloth) */
static void cloth_shd(Shd *sh, const Geo *g, float ox, float oy, float ax, float ay)
{
    const Person *p = g->p;
    static const float SC[3] = { 0.8f, 1.0f, 1.35f };
    float per = base_period(p->pat) * SC[p->patscale > 2 ? 1 : p->patscale] * g->s;
    float wx, wy, wx2, wy2;
    W(g, ox, oy, &wx, &wy); W(g, ox + ax, oy + ay, &wx2, &wy2);
    shd_pat(sh, p->pat, pal(p->c1), pal(p->c2), pal(p->c3), per, 0.17f);
    shd_frame(sh, wx, wy, wx2 - wx, wy2 - wy);
    sh->var = p->patvar;
    sh->frac = (p->pat == PAT_HSTRIPE || p->pat == PAT_VSTRIPE || p->pat == PAT_DIAG || p->pat == PAT_WAVES || p->pat == PAT_ZIGZAG) ? ((p->patvar & 1) ? 0.36f : 0.5f) : 0.5f;
    if (p->finn) { sh->per = 6.4f * g->s; sh->frac = 0.54f; }
}

static void bottom_shd(Shd *sh, const Geo *g, float ox, float oy, float ax, float ay)
{
    const Person *p = g->p;
    uint32_t c = pal(p->bot_c);
    uint32_t c2 = (c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255) < 1100 ? mix(c, 0xFFFFFFFFu, 0.5f) : shade(c, 0.62f);
    static const uint8_t PM[5] = { PAT_SOLID, PAT_VSTRIPE, PAT_CHECK, PAT_DOTS, PAT_HSTRIPE };
    float wx, wy, wx2, wy2;
    W(g, ox, oy, &wx, &wy); W(g, ox + ax, oy + ay, &wx2, &wy2);
    shd_pat(sh, PM[p->bpat > 4 ? 0 : p->bpat], c, c2, c2, (p->bpat == 1 ? 3.6f : p->bpat == 2 ? 3.4f : 4.4f) * g->s, 0.16f);
    shd_frame(sh, wx, wy, wx2 - wx, wy2 - wy);
    sh->frac = 0.5f;
}

static void skin_shd(Shd *sh, const Geo *g) { shd_flat(sh, skin_col(g->p->skin), 0.13f); }

/* ---------------------------------------------------------------- legs, shoes */
static void leg_poly(Path *P, const Geo *g, int i, float grow, float flare, float upto)     /* hip -> knee -> ankle, optionally cut at upto (fraction of the thigh, >1 goes past the knee) */
{
    const Body *b = g->b;
    float r0 = 3.15f * b->limb + 0.3f + grow, r1 = 2.6f * b->limb + 0.3f + grow, r2 = 1.95f * b->limb + 0.3f + grow + flare;
    float q[6] = { g->hipx[i], g->hipy + 1.0f, g->kx[i], g->ky[i], g->ax[i], g->ay[i] }, rr_[3] = { r0, r1, r2 };
    pbegin(P, g);
    if (upto <= 0) { path_limb(P, q, rr_, 3, 3); return; }
    if (upto <= 1.0f) {
        float t = upto, cx = q[0] + (q[2] - q[0]) * t, cy = q[1] + (q[3] - q[1]) * t;
        float q2[4] = { q[0], q[1], cx, cy }, r2_[2] = { r0, r0 + (r1 - r0) * t };
        path_limb(P, q2, r2_, 2, 1);
    } else {
        float t = upto - 1.0f, cx = q[2] + (q[4] - q[2]) * t, cy = q[3] + (q[5] - q[3]) * t;
        float q3[6] = { q[0], q[1], q[2], q[3], cx, cy }, r3_[3] = { r0, r1, r1 + (r2 - r1) * t };
        path_limb(P, q3, r3_, 3, 1);
    }
}

static void shoe_draw(Img *im, const Geo *g, int i)
{
    const Person *p = g->p;
    float a = g->aang[i], dx = cosf(a), dy = -sinf(a), nx = sinf(a), ny = cosf(a);   /* d: toe direction, n: down the shin */
    float ax = g->ax[i], ay = g->ay[i];
    uint32_t c = pal(p->shoe_c);
    Shd sh;
    #define FP(u, v) (ax + dx * (u) + nx * (v)), (ay + dy * (u) + ny * (v))
    if (p->shoe == SHOE_SANDAL) {
        skin_shd(&sh, g);
        pbegin(&P1, g);
        float pts[] = { FP(-2.4f, -0.6f), FP(-2.6f, 1.4f), FP(-1.6f, 2.6f), FP(3.0f, 2.8f), FP(5.4f, 2.4f), FP(5.8f, 1.0f), FP(3.6f, -0.2f) };
        for (int k = 0; k < 7; k++) path_add(&P1, pts[2 * k], pts[2 * k + 1]);
        shape_(im, &P1, p_olc(skin_col(p->skin)), g->olw, &sh);
        line_l(im, g, FP(-1.0f, -0.4f), FP(2.8f, 1.0f), 1.1f, c);
        line_l(im, g, FP(2.8f, 1.0f), FP(1.0f, 2.8f), 1.0f, c);
        return;
    }
    bool boot = p->shoe == SHOE_BOOT || p->shoe == SHOE_SKIBOOT;
    float sole = p->shoe == SHOE_SKIBOOT ? 3.0f : 2.7f, toe = p->shoe == SHOE_SKIBOOT ? 6.2f : p->shoe == SHOE_LOAFER ? 5.6f : 5.8f;
    float top = boot ? -4.6f : -1.7f;
    shd_flat(&sh, c, 0.17f);
    pbegin(&P1, g);
    float pts[] = { FP(-2.8f, top), FP(-3.2f, 0.2f), FP(-3.0f, sole), FP(0.5f, sole + 0.2f), FP(toe - 1.2f, sole), FP(toe, sole - 1.3f), FP(toe - 0.4f, 0.4f), FP(toe - 2.6f, -0.9f), FP(1.4f, -1.7f), FP(1.0f, top) };
    for (int k = 0; k < 10; k++) path_add(&P1, pts[2 * k], pts[2 * k + 1]);
    shape_(im, &P1, p_olc(c), g->olw, &sh);
    if (p->shoe == SHOE_SNEAKER || p->shoe == SHOE_SKIBOOT) {      /* pale sole and a lace flick */
        uint32_t sc = p->shoe == SHOE_SKIBOOT ? 0xFF3A3A44u : 0xFFF4F0E4u;
        line_l(im, g, FP(-3.0f, sole - 0.5f), FP(toe - 1.0f, sole - 0.6f), 1.15f, sc);
        line_l(im, g, FP(0.4f, -1.2f), FP(2.2f, -0.2f), 0.7f, 0xE0FFFFFFu);
        line_l(im, g, FP(1.2f, -0.2f), FP(3.0f, 0.6f), 0.7f, 0xE0FFFFFFu);
    }
    if (p->shoe == SHOE_SKIBOOT) { line_l(im, g, FP(-2.6f, top + 1.6f), FP(1.0f, top + 1.6f), 1.0f, 0xFFD9DDE6u); }
    if (boot) line_l(im, g, FP(-2.8f, top + 0.4f), FP(1.0f, top + 0.4f), 1.2f, shade(c, 0.7f));
    #undef FP
}

static void legs_draw(Img *im, const Geo *g)
{
    const Person *p = g->p;
    const float thigh = (g->b->leg - 2.4f) * 0.5f;
    Shd sh;
    if (p->skis) {
        uint32_t sc = pal(p->prop_c);
        for (int i = 0; i < 2; i++) {
            float yy = i ? -0.1f : 1.0f, x0 = g->ax[i] - 12.0f, x1 = g->ax[i] + 17.0f;
            shd_flat(&sh, sc, 0.2f);
            pbegin(&P1, g);
            float c[] = { x0, yy - 0.9f, x1 - 2.0f, yy - 0.9f, x1 + 2.5f, yy - 2.6f, x1 + 2.8f, yy - 1.2f, x1, yy + 0.9f, x0, yy + 0.9f };
            for (int k = 0; k < 6; k++) path_add(&P1, c[2 * k], c[2 * k + 1]);
            shape_(im, &P1, p_olc(sc), g->olw, &sh);
        }
    }
    for (int i = 0; i < 2; i++) shoe_draw(im, g, i);
    float flare = p->bottom == BT_TROUSERS ? 0.5f : 0;
    for (int i = 0; i < 2; i++) {
        float axx, axy, axx2, axy2;
        W(g, g->hipx[i], g->hipy, &axx, &axy); W(g, g->ax[i], g->ay[i], &axx2, &axy2);
        float dl = sqrtf((axx2 - axx) * (axx2 - axx) + (axy2 - axy) * (axy2 - axy)) + 1e-3f;
        float ux = (axx2 - axx) / dl, uy = (axy2 - axy) / dl;
        (void)ux; (void)uy;
        switch (p->bottom) {
        case BT_TROUSERS: {
            bottom_shd(&sh, g, g->hipx[i], g->hipy, (g->ax[i] - g->hipx[i]) / (dl / g->s), (g->ay[i] - g->hipy) / (dl / g->s));
            leg_poly(&P1, g, i, 0.5f, flare, 0);
            shape_(im, &P1, p_olc(pal(p->bot_c)), g->olw, &sh);
            break; }
        case BT_TIGHTS: {
            shd_flat(&sh, pal(p->bot_c), 0.16);
            leg_poly(&P1, g, i, 0.0f, 0, 0);
            shape_(im, &P1, p_olc(pal(p->bot_c)), g->olw, &sh);
            break; }
        default: {
            skin_shd(&sh, g);
            leg_poly(&P1, g, i, 0.0f, 0, 0);
            shape_(im, &P1, p_olc(skin_col(p->skin)), g->olw, &sh);
            if (p->bottom == BT_SHORTS) {
                static const float LEN[3] = { 0.5f, 0.72f, 1.25f };
                bottom_shd(&sh, g, g->hipx[i], g->hipy, (g->kx[i] - g->hipx[i]) / thigh, (g->ky[i] - g->hipy) / thigh);
                leg_poly(&P2, g, i, 0.95f, 0, LEN[p->len > 2 ? 2 : p->len]);
                shape_(im, &P2, p_olc(pal(p->bot_c)), g->olw, &sh);
            }
            break; }
        }
    }
    /* pelvis */
    if (p->bottom == BT_TROUSERS || p->bottom == BT_SHORTS) {
        bottom_shd(&sh, g, 0, g->ys, 0, 1);
        pbegin(&P1, g);
        torso_path(&P1, g, 0.5f, 1.0f, 0.45f, 2.6f, 0.2f, 0, 0);
        shape_(im, &P1, p_olc(pal(p->bot_c)), g->olw, &sh);
        /* centre seam */
        line_l(im, g, 0, g->hipy - 1.0f, 0, g->hipy + 2.6f, 0.7f, with_alpha(shade(pal(p->bot_c), 0.6f), 120));
    }
}

/* ---------------------------------------------------------------- arms */
typedef struct { float grow, hem, flare, nw, nd, puff; } GarDef;
static const GarDef GD[GAR_COUNT] = {
    /* tshirt  */ { 0.6f, 3.0f, 0.3f, 2.3f, 1.1f, 1.15f },
    /* shirt   */ { 0.6f, 4.0f, 0.2f, 2.5f, 1.0f, 1.1f },
    /* hoodie  */ { 1.3f, 4.0f, 0.4f, 3.0f, 1.0f, 1.35f },
    /* dress   */ { 0.3f, 0.0f, 0.0f, 2.4f, 1.4f, 1.0f },
    /* skirttop*/ { 0.5f, 0.0f, 0.0f, 2.4f, 1.2f, 1.1f },
    /* dungar. */ { 0.6f, 3.0f, 0.3f, 2.4f, 1.0f, 1.1f },
    /* coat    */ { 1.8f, 14.0f, 2.4f, 3.2f, 2.4f, 1.4f },
    /* jumper  */ { 1.2f, 4.0f, 0.2f, 2.7f, 0.5f, 1.3f },
    /* sundress*/ { 0.2f, 0.0f, 0.0f, 4.3f, 3.6f, 0.0f },
    /* swim    */ { 0.3f, 1.0f, 0.0f, 2.6f, 2.0f, 1.0f },
    /* skisuit */ { 1.7f, 6.0f, 0.8f, 3.2f, 1.2f, 1.6f },
    /* spacesu.*/ { 1.5f, 5.0f, 0.2f, 3.2f, 0.9f, 1.5f },
    /* apron   */ { 0.6f, 3.0f, 0.3f, 2.4f, 1.1f, 1.1f },
    /* coverall*/ { 1.0f, 5.0f, 0.3f, 2.8f, 1.2f, 1.25f },
};

static bool cuffed(int gar) { return gar == GAR_HOODIE || gar == GAR_JUMPER || gar == GAR_SKISUIT || gar == GAR_SPACESUIT || gar == GAR_COAT || gar == GAR_COVERALL; }

static void arm_draw(Img *im, const Geo *g, int i)
{
    const Person *p = g->p;
    const Body *b = g->b;
    const GarDef *gd = &GD[p->garment];
    Shd sh;
    float r1 = 2.5f * b->limb, r2 = 2.15f * b->limb, r3 = 1.7f * b->limb;
    float q[6] = { g->jx[i], g->jy[i], g->ex[i], g->ey[i], g->wx[i], g->wy[i] }, r[3] = { r1, r2, r3 };
    skin_shd(&sh, g);
    pbegin(&P1, g); path_limb(&P1, q, r, 3, 3);
    shape_(im, &P1, p_olc(skin_col(p->skin)), g->olw, &sh);
    int sl = gd->puff > 0 ? p->sleeve : 0;
    if (p->garment == GAR_SKISUIT || p->garment == GAR_SPACESUIT || p->garment == GAR_JUMPER || p->garment == GAR_HOODIE || p->garment == GAR_COAT) sl = 2;
    if (sl > 0) {
        float puff = gd->puff * 0.8f;
        float ax = g->wx[i] - g->jx[i], ay = g->wy[i] - g->jy[i], l = sqrtf(ax * ax + ay * ay) + 1e-3f;
        cloth_shd(&sh, g, g->jx[i], g->jy[i], ax / l, ay / l);
        pbegin(&P2, g);
        float cutx, cuty, rc;
        if (sl == 1) {
            float t = 0.55f; cutx = q[0] + (q[2] - q[0]) * t; cuty = q[1] + (q[3] - q[1]) * t; rc = r1 + puff * 0.6f;
            float q2[4] = { q[0], q[1], cutx, cuty }, rr2[2] = { r1 + puff, rc };
            path_limb(&P2, q2, rr2, 2, 1);
        } else {
            cutx = q[2] + (q[4] - q[2]) * 0.9f; cuty = q[3] + (q[5] - q[3]) * 0.9f; rc = r3 + 0.45f + (cuffed(p->garment) ? 0.2f : 0.0f);
            float q3[6] = { q[0], q[1], q[2], q[3], cutx, cuty }, rr3[3] = { r1 + puff, r2 + puff * 0.85f, rc };
            path_limb(&P2, q3, rr3, 3, 1);
        }
        shape_(im, &P2, p_olc(pal(p->c1)), g->olw, &sh);
        /* elbow crease on long sleeves */
        if (sl == 2) {
            float dx = q[4] - q[2], dy = q[5] - q[3], d2 = sqrtf(dx * dx + dy * dy) + 1e-3f;
            line_l(im, g, q[2] - dy / d2 * (r2 + 0.5f) * 0.6f, q[3] + dx / d2 * (r2 + 0.5f) * 0.6f, q[2] + dy / d2 * (r2 + 0.5f) * 0.3f, q[3] - dx / d2 * (r2 + 0.5f) * 0.3f, 0.7f, with_alpha(shade(pal(p->c1), 0.55f), 95));
        }
        /* cuff */
        bool cf = cuffed(p->garment) || (p->garment == GAR_SHIRT && sl == 2);
        if (cf || sl == 1) {
            float dx = cutx - (sl == 1 ? q[0] : q[2]), dy = cuty - (sl == 1 ? q[1] : q[3]), d2 = sqrtf(dx * dx + dy * dy) + 1e-3f, nx = -dy / d2, ny = dx / d2;
            uint32_t cc = p->garment == GAR_SPACESUIT ? pal(p->c2) : p->garment == GAR_SKISUIT ? pal(p->c2) : p->garment == GAR_SHIRT ? shade(pal(p->c1), 0.8f) : shade(pal(p->c1), 0.72f);
            if (p->finn) cc = pal(PC_DORANGE);
            line_l(im, g, cutx - nx * (rc - 0.3f), cuty - ny * (rc - 0.3f), cutx + nx * (rc - 0.3f), cuty + ny * (rc - 0.3f), sl == 1 ? 1.1f : 1.9f, sl == 1 ? with_alpha(shade(pal(p->c1), 0.7f), 150) : cc);
        }
    }
    /* hand */
    uint32_t hc = p->gloves ? pal(p->c3 == p->c1 ? PC_CHARCOAL : p->c3) : skin_col(p->skin);
    float hr = (p->gloves ? 2.2f : 1.95f) * b->limb + 0.1f;
    shd_flat(&sh, hc, 0.15f);
    pbegin(&P1, g); path_ell(&P1, g->hdx[i] - 0.3f * sinf(0.0f), g->hdy[i], hr, hr * 1.1f, 12);
    shape_(im, &P1, p_olc(hc), g->olw, &sh);
    float a2 = atan2f(g->wx[i] - g->ex[i], g->wy[i] - g->ey[i]);
    float tx = g->hdx[i] + cosf(a2) * hr * 0.9f * (i ? -1.0f : 1.0f), ty = g->hdy[i] - sinf(a2) * hr * 0.9f * (i ? -1.0f : 1.0f) * 0.0f;
    shd_flat(&sh, hc, 0.15f);
    pbegin(&P1, g); path_ell(&P1, tx, ty - 0.2f, hr * 0.5f, hr * 0.62f, 8);
    shape_(im, &P1, 0, g->olw, &sh);
    /* gloves get a cuff ring */
    if (p->gloves) line_l(im, g, g->wx[i] - 1.2f, g->wy[i], g->wx[i] + 1.2f, g->wy[i], 1.5f, shade(hc, 0.7f));
}

/* ---------------------------------------------------------------- garments */
static void neck_draw(Img *im, const Geo *g)
{
    const Person *p = g->p;
    const GarDef *gd = &GD[p->garment];
    Shd sh; skin_shd(&sh, g);
    float nw = g->hw * 0.36f + 0.2f, top = g->hcy + g->hh * 0.6f, bot = g->ys + gd->nd + 0.5f;
    pbegin(&P1, g);
    path_add(&P1, g->hcx - nw, top); path_add(&P1, g->hcx + nw, top);
    path_add(&P1, g->neckx + nw * 1.25f + (gd->nd > 2.0f ? 1.6f : 0), bot - (gd->nd > 2.0f ? 1.0f : 0.0f));
    path_add(&P1, g->neckx, bot + (gd->nd > 2.0f ? 0.8f : 0.0f));
    path_add(&P1, g->neckx - nw * 1.25f - (gd->nd > 2.0f ? 1.6f : 0), bot - (gd->nd > 2.0f ? 1.0f : 0.0f));
    shape_(im, &P1, p_olc(skin_col(p->skin)), g->olw, &sh);
}

static void folds(Img *im, const Geo *g, uint32_t c, float t0, float t1)
{
    const Body *b = g->b;
    uint32_t fc = with_alpha(shade(c, 0.55f), 100);
    float xa = tx_(g, t0) - prof(g, t0) * 0.7f, ya = ty_(g, t0), xb = tx_(g, t1) - prof(g, t1) * 0.35f, yb = ty_(g, t1);
    line_l(im, g, xa, ya, (xa + xb) * 0.5f - 0.6f, (ya + yb) * 0.5f, 0.8f, fc);
    line_l(im, g, (xa + xb) * 0.5f - 0.6f, (ya + yb) * 0.5f, xb, yb, 0.8f, fc);
    line_l(im, g, tx_(g, t0) + b->ch * 0.55f, ty_(g, t0 + 0.05f), tx_(g, t1) + b->wa * 0.45f, ty_(g, t1), 0.8f, with_alpha(shade(c, 0.6f), 80));
}

static void garment_draw(Img *im, const Geo *g)
{
    const Person *p = g->p;
    const Body *b = g->b;
    const GarDef *gd = &GD[p->garment];
    Shd sh;
    uint32_t c1 = pal(p->c1), c2 = pal(p->c2), c3 = pal(p->c3);
    float x0 = tx_(g, 0), ys = g->ys;
    float thigh = (b->leg - 2.4f) * 0.5f;
    uint32_t ol = p_olc(c1);
    switch (p->garment) {
    case GAR_DRESS: case GAR_SUNDRESS: {
        const float tb = 0.62f, wh = b->hi + 2.4f + (float)p->len * 1.7f, hy = g->hipy + thigh * (0.95f + (float)p->len * 0.5f), wy = ty_(g, tb);
        static const float TS[4] = { 0.12f, 0.3f, 0.5f, 0.62f };
        float L[40], R[40];
        int n = 0;
        L[n] = x0 - gd->nw; R[n] = x0 + gd->nw; L[n + 1] = R[n + 1] = ys - 1.3f; n += 2;
        L[n] = x0 - b->sh * 0.55f; R[n] = x0 + b->sh * 0.55f; L[n + 1] = R[n + 1] = ys - 0.7f; n += 2;
        L[n] = x0 - prof(g, 0) - gd->grow; R[n] = x0 + prof(g, 0) + gd->grow; L[n + 1] = R[n + 1] = ys + 1.4f; n += 2;
        for (int k = 0; k < 4; k++) { float w = prof(g, TS[k]) + gd->grow; L[n] = tx_(g, TS[k]) - w; R[n] = tx_(g, TS[k]) + w; L[n + 1] = R[n + 1] = ty_(g, TS[k]); n += 2; }
        L[n] = -(b->hi + 1.2f); R[n] = b->hi + 1.2f; L[n + 1] = R[n + 1] = wy + (hy - wy) * 0.4f; n += 2;
        L[n] = -wh; R[n] = wh; L[n + 1] = R[n + 1] = hy; n += 2;
        cloth_shd(&sh, g, x0, ys, 0, 1);
        pbegin(&P1, g);
        path_cr(&P1, L, n / 2, 0, 2);
        for (int k = 1; k < 5; k++) { float fx = -wh + 2.0f * wh * (float)k / 5.0f; path_add(&P1, fx, hy + 0.5f + 0.7f * sinf((float)k * 2.1f + 0.5f)); }
        float RR[40];
        for (int k = 0; k < n / 2; k++) { RR[2 * k] = R[n - 2 - 2 * k]; RR[2 * k + 1] = R[n - 1 - 2 * k]; }
        path_cr(&P1, RR, n / 2, 0, 2);
        path_add(&P1, x0 + gd->nw * 0.6f, ys - 1.3f + gd->nd * 0.55f); path_add(&P1, x0, ys - 1.3f + gd->nd); path_add(&P1, x0 - gd->nw * 0.6f, ys - 1.3f + gd->nd * 0.55f);
        shape_(im, &P1, ol, g->olw, &sh);
        /* waist band, skirt folds */
        line_l(im, g, -b->wa - 0.6f, wy, b->wa + 0.6f, wy, 1.5f, p->garment == GAR_DRESS ? c2 : shade(c1, 0.6f));
        for (int k = -1; k <= 1; k++) line_l(im, g, (float)k * 2.6f, wy + 1.5f, (float)k * (wh * 0.62f), hy - 0.8f, 0.8f, with_alpha(shade(c1, 0.55f), 85));
        if (p->garment == GAR_SUNDRESS) {
            line_l(im, g, x0 - gd->nw * 0.8f, ys - 0.8f, x0 - gd->nw * 0.7f, ys + 3.0f, 1.2f, shade(c1, 0.7f));
            line_l(im, g, x0 + gd->nw * 0.8f, ys - 0.8f, x0 + gd->nw * 0.7f, ys + 3.0f, 1.2f, shade(c1, 0.7f));
        }
        return; }
    case GAR_SKIRTTOP: {
        float wy = ty_(g, 0.6f), hy = g->hipy + thigh * (0.5f + (float)p->len * 0.5f), wh = b->hi + 1.8f + (float)p->len * 1.2f;
        bottom_shd(&sh, g, 0, wy, 0, 1);
        pbegin(&P1, g);
        float L[] = { -b->wa - 0.2f, wy, -wh * 0.85f, wy + (hy - wy) * 0.5f, -wh, hy };
        path_cr(&P1, L, 3, 0, 3);
        for (int k = 1; k < 5; k++) { float fx = -wh + 2.0f * wh * (float)k / 5.0f; path_add(&P1, fx, hy + 0.4f + 0.7f * sinf((float)k * 2.1f)); }
        float RR[] = { wh, hy, wh * 0.85f, wy + (hy - wy) * 0.5f, b->wa + 0.2f, wy };
        path_cr(&P1, RR, 3, 0, 3);
        shape_(im, &P1, p_olc(pal(p->bot_c)), g->olw, &sh);
        for (int k = -2; k <= 2; k++) line_l(im, g, k * 1.8f, wy + 1.2f, k * (wh * 0.42f), hy - 0.6f, 0.7f, with_alpha(shade(pal(p->bot_c), 0.55f), 90));
        break; }
    default: break;
    }
    /* the garment body (top) */
    float tb = 1.0f, hem = gd->hem, grow = gd->grow;
    if (p->garment == GAR_SKIRTTOP) { tb = 0.9f; hem = 0; }
    if (p->garment == GAR_DRESS || p->garment == GAR_SUNDRESS) return;
    if (p->garment == GAR_SKIRTTOP) tb = 0.84f;
    if (p->garment == GAR_COAT) hem += (float)p->len * 3.0f;
    cloth_shd(&sh, g, x0, ys, 0, 1);
    pbegin(&P1, g);
    torso_path(&P1, g, 0, tb, grow, hem, gd->flare, gd->nw, gd->nd);
    shape_(im, &P1, ol, g->olw, &sh);
    float yh = g->hipy + (hem > 0 ? hem : 0);
    switch (p->garment) {
    case GAR_TSHIRT: case GAR_APRON: case GAR_SKIRTTOP:
        line_l(im, g, x0 - gd->nw * 0.95f, ys - 1.0f, x0, ys - 1.2f + gd->nd * 1.0f, 1.1f, p->finn ? c3 : shade(c1, 0.62f));
        line_l(im, g, x0, ys - 1.2f + gd->nd * 1.0f, x0 + gd->nw * 0.95f, ys - 1.0f, 1.1f, p->finn ? c3 : shade(c1, 0.62f));
        if (p->garment == GAR_TSHIRT) line_l(im, g, -b->hi - 0.2f, yh - 0.5f, b->hi + 0.2f, yh - 0.5f, 0.8f, with_alpha(shade(c1, 0.6f), 110));
        break;
    case GAR_SHIRT:
        { uint32_t cc = c1; (void)cc;
          pbegin(&P2, g);                                     /* collar */
          path_add(&P2, x0 - gd->nw - 0.4f, ys - 1.7f); path_add(&P2, x0 - 0.2f, ys - 0.4f); path_add(&P2, x0 - gd->nw * 0.3f, ys + 3.4f); path_add(&P2, x0 - gd->nw - 2.2f, ys + 1.6f);
          Shd cs; shd_flat(&cs, mix(c1, 0xFFFFFFFFu, 0.35f), 0.12f);
          shape_(im, &P2, p_olc(c1), g->olw * 0.9f, &cs);
          pbegin(&P2, g);
          path_add(&P2, x0 + gd->nw + 0.4f, ys - 1.7f); path_add(&P2, x0 + 0.2f, ys - 0.4f); path_add(&P2, x0 + gd->nw * 0.3f, ys + 3.4f); path_add(&P2, x0 + gd->nw + 2.2f, ys + 1.6f);
          shape_(im, &P2, p_olc(c1), g->olw * 0.9f, &cs); }
        line_l(im, g, x0 + 0.1f, ys + 3.2f, x0 - tx_(g, 1) * 0.0f, yh - 1.0f, 0.8f, with_alpha(shade(c1, 0.45f), 150));
        for (int k = 0; k < 3; k++) { float t = 0.3f + (float)k * 0.22f; ell_l(im, g, x0 * (1 - t), ty_(g, t), 0.55f, 0.55f, 0xFFF4F0E4u, false, 0); }
        if (p->patvar & 2) rrect_l(im, g, x0 + b->ch * 0.45f, ys + 7.0f, 3.6f, 3.4f, 0.8f, shade(c1, 0.88f), true, 0.1f);
        break;
    case GAR_HOODIE: {
        uint32_t hc = shade(c1, 0.8f);
        ell_l(im, g, x0 - 0.3f, ys - 0.2f, b->sh * 0.78f, 3.2f, hc, true, 0.1f);
        ell_l(im, g, x0, ys + 0.4f, b->sh * 0.48f, 1.9f, shade(c1, 0.42f), false, 0);
        line_l(im, g, x0 - 2.0f, ys + 2.0f, x0 - 2.3f, ys + 8.5f, 0.9f, 0xFFF4F0E4u);
        line_l(im, g, x0 + 2.0f, ys + 2.0f, x0 + 2.3f, ys + 8.5f, 0.9f, 0xFFF4F0E4u);
        pbegin(&P2, g);
        { float t0 = 0.58f, t1 = 0.95f, w0 = prof(g, t0) * 0.72f, w1 = prof(g, t1) * 0.86f;
          path_add(&P2, tx_(g, t0) - w0, ty_(g, t0)); path_add(&P2, tx_(g, t0) + w0, ty_(g, t0)); path_add(&P2, w1, ty_(g, t1)); path_add(&P2, -w1, ty_(g, t1)); }
        Shd ps; shd_flat(&ps, shade(c1, 0.88f), 0.1f);
        shape_(im, &P2, p_olc(c1), g->olw * 0.85f, &ps);
        line_l(im, g, -b->hi - 0.2f, yh - 0.6f, b->hi + 0.2f, yh - 0.6f, 1.5f, shade(c1, 0.72f));
        break; }
    case GAR_JUMPER:
        ell_l(im, g, x0, ys - 0.4f, gd->nw + 1.0f, 1.6f, shade(c1, 0.78f), true, 0.1f);
        line_l(im, g, -b->hi - 0.4f, yh - 0.9f, b->hi + 0.4f, yh - 0.9f, 2.0f, shade(c1, 0.74f));
        for (int k = -3; k <= 3; k++) line_l(im, g, k * 2.3f, yh - 1.8f, k * 2.3f, yh - 0.1f, 0.5f, with_alpha(shade(c1, 0.5f), 120));
        break;
    case GAR_COAT: {
        line_l(im, g, x0, ys + 0.5f, 0, yh - 0.5f, 0.9f, with_alpha(shade(c1, 0.4f), 200));
        Shd ls; shd_flat(&ls, shade(c1, 0.85f), 0.12f);
        pbegin(&P2, g);
        path_add(&P2, x0 - gd->nw - 0.5f, ys - 1.4f); path_add(&P2, x0 - 0.2f, ys + 0.2f); path_add(&P2, x0 - 0.2f, ys + 9.0f); path_add(&P2, x0 - gd->nw - 3.6f, ys + 5.6f);
        shape_(im, &P2, p_olc(c1), g->olw * 0.9f, &ls);
        pbegin(&P2, g);
        path_add(&P2, x0 + gd->nw + 0.5f, ys - 1.4f); path_add(&P2, x0 + 0.2f, ys + 0.2f); path_add(&P2, x0 + 0.2f, ys + 9.0f); path_add(&P2, x0 + gd->nw + 3.6f, ys + 5.6f);
        shape_(im, &P2, p_olc(c1), g->olw * 0.9f, &ls);
        for (int k = 0; k < 3; k++) { float t = 0.42f + (float)k * 0.2f; ell_l(im, g, tx_(g, t) + (k & 1 ? 0.0f : 0.0f), ty_(g, t) + 1.0f, 0.8f, 0.8f, c3, false, 0); }
        line_l(im, g, -b->wa - 0.6f, ty_(g, 0.6f), b->wa + 0.6f, ty_(g, 0.6f), 1.5f, with_alpha(shade(c1, 0.5f), 200));
        break; }
    case GAR_DUNGAREES: {
        uint32_t bc = pal(p->bot_c), bo = p_olc(bc);
        Shd bs; bottom_shd(&bs, g, 0, ys, 0, 1);
        pbegin(&P2, g);
        { float t0 = 0.3f, t1 = 0.7f, w0 = prof(g, t0) * 0.66f, w1 = prof(g, t1) * 0.98f;
          path_add(&P2, tx_(g, t0) - w0, ty_(g, t0)); path_add(&P2, tx_(g, t0) + w0, ty_(g, t0)); path_add(&P2, tx_(g, t1) + w1, ty_(g, t1)); path_add(&P2, tx_(g, t1) - w1, ty_(g, t1)); }
        shape_(im, &P2, bo, g->olw, &bs);
        float t0 = 0.3f, w0 = prof(g, t0) * 0.66f;
        line_l(im, g, tx_(g, t0) - w0 + 0.6f, ty_(g, t0), x0 - gd->nw - 1.2f, ys + 0.2f, 1.7f, bc);
        line_l(im, g, tx_(g, t0) + w0 - 0.6f, ty_(g, t0), x0 + gd->nw + 1.2f, ys + 0.2f, 1.7f, bc);
        ell_l(im, g, tx_(g, t0) - w0 + 0.8f, ty_(g, t0) + 0.6f, 0.8f, 0.8f, 0xFFE8C860u, false, 0);
        ell_l(im, g, tx_(g, t0) + w0 - 0.8f, ty_(g, t0) + 0.6f, 0.8f, 0.8f, 0xFFE8C860u, false, 0);
        rrect_l(im, g, x0 * 0.6f, ty_(g, 0.5f), 3.8f, 3.2f, 0.7f, shade(bc, 1.15f), true, 0.1f);
        break; }
    case GAR_SWIM:
        line_l(im, g, x0 - gd->nw * 0.9f, ys - 1.0f, x0, ys - 1.2f + gd->nd, 1.0f, shade(c1, 0.65f));
        line_l(im, g, x0, ys - 1.2f + gd->nd, x0 + gd->nw * 0.9f, ys - 1.0f, 1.0f, shade(c1, 0.65f));
        break;
    case GAR_SKISUIT:
        for (int k = 0; k < 3; k++) { float t = 0.3f + (float)k * 0.25f; line_l(im, g, tx_(g, t) - prof(g, t) - 0.6f, ty_(g, t), tx_(g, t) + prof(g, t) + 0.6f, ty_(g, t) + 0.5f, 0.8f, with_alpha(shade(c1, 0.5f), 105)); }
        ell_l(im, g, x0, ys - 0.7f, gd->nw + 1.3f, 2.1f, shade(c1, 0.86f), true, 0.1f);
        line_l(im, g, x0, ys + 1.0f, 0, yh - 0.5f, 0.9f, 0xFFD9DDE6u);
        line_l(im, g, -b->hi - 0.9f, ty_(g, 0.93f), b->hi + 0.9f, ty_(g, 0.93f), 1.7f, c2);
        break;
    case GAR_SPACESUIT:
        ell_l(im, g, x0, ys - 0.6f, gd->nw + 1.4f, 2.2f, 0xFFB8C0D0u, true, 0.1f);
        rrect_l(im, g, x0 + 0.2f, ys + 8.0f, 6.0f, 5.0f, 1.0f, 0xFF2A3350u, true, 0.1f);
        ell_l(im, g, x0 - 1.4f, ys + 7.2f, 0.7f, 0.7f, 0xFFE0453Cu, false, 0);
        ell_l(im, g, x0 + 0.2f, ys + 7.2f, 0.7f, 0.7f, 0xFF7FE08Au, false, 0);
        ell_l(im, g, x0 + 1.8f, ys + 7.2f, 0.7f, 0.7f, 0xFFFFD36Au, false, 0);
        line_l(im, g, x0 - 1.6f, ys + 9.2f, x0 + 2.0f, ys + 9.2f, 0.7f, 0xFF6CE0FFu);
        line_l(im, g, -b->hi - 0.9f, ty_(g, 0.92f), b->hi + 0.9f, ty_(g, 0.92f), 2.0f, 0xFF59647Eu);
        ell_l(im, g, x0 - prof(g, 0.1f) * 0.8f, ys + 4.2f, 1.8f, 1.8f, c2, true, 0.1f);
        break;
    case GAR_COVERALL:
        line_l(im, g, x0, ys + 0.5f, 0, yh - 0.5f, 0.9f, with_alpha(shade(c1, 0.45f), 170));
        line_l(im, g, -b->wa - 0.6f, ty_(g, 0.62f), b->wa + 0.6f, ty_(g, 0.62f), 1.4f, shade(c1, 0.62f));
        rrect_l(im, g, x0 + b->ch * 0.5f, ys + 6.5f, 3.6f, 3.4f, 0.8f, shade(c1, 0.85f), true, 0.1f);
        ell_l(im, g, x0 - prof(g, 0.1f) * 0.75f, ys + 3.6f, 1.4f, 1.4f, c2, false, 0);
        break;
    default: break;
    }
    if (p->garment == GAR_APRON) {
        uint32_t ac = pal(p->c3 == p->c1 || p->c3 == p->c2 ? PC_WHITE : p->c3);
        Shd as; shd_flat(&as, ac, 0.16f);
        float hy = g->hipy + thigh * (0.85f + (float)p->len * 0.3f), wh = b->hi + 1.8f;
        pbegin(&P2, g);
        { float t0 = 0.18f, w0 = prof(g, t0) * 0.62f, tw = prof(g, 0.62f) + 0.4f;
          path_add(&P2, tx_(g, t0) - w0, ty_(g, t0)); path_add(&P2, tx_(g, t0) + w0, ty_(g, t0));
          path_add(&P2, tx_(g, 0.62f) + tw, ty_(g, 0.62f)); path_add(&P2, wh, hy); path_add(&P2, 0, hy + 0.9f); path_add(&P2, -wh, hy); path_add(&P2, tx_(g, 0.62f) - tw, ty_(g, 0.62f)); }
        shape_(im, &P2, p_olc(ac), g->olw, &as);
        float t0 = 0.18f, w0 = prof(g, t0) * 0.62f;
        line_l(im, g, tx_(g, t0) - w0 + 0.5f, ty_(g, t0), x0 - gd->nw * 0.9f, ys - 0.8f, 1.0f, shade(ac, 0.75f));
        line_l(im, g, tx_(g, t0) + w0 - 0.5f, ty_(g, t0), x0 + gd->nw * 0.9f, ys - 0.8f, 1.0f, shade(ac, 0.75f));
        rrect_l(im, g, 0, ty_(g, 0.85f) + 1.0f, 6.4f, 3.8f, 0.8f, shade(ac, 0.9f), true, 0.1f);
        line_l(im, g, -b->wa - 0.2f, ty_(g, 0.62f), b->wa + 0.2f, ty_(g, 0.62f), 1.0f, shade(ac, 0.7f));
    }
    if (hem > 0 || p->garment == GAR_COAT) folds(im, g, c1, 0.28f, 0.7f);
}

/* ---------------------------------------------------------------- accessories */
static void pack_draw(Img *im, const Geo *g)
{
    const Body *b = g->b;
    uint32_t c = pal(g->p->pack_c);
    float cx = tx_(g, 0.35f) - b->ch - 1.5f, cy = ty_(g, 0.32f) + 1.0f, h = b->torso * 0.66f, w = 6.4f * (b->ch / 7.2f + 0.2f);
    Shd sh; shd_flat(&sh, c, 0.18f);
    pbegin(&P1, g); rrect_path(&P1, cx, cy, w, h, 2.4f);
    shape_(im, &P1, p_olc(c), g->olw, &sh);
    rrect_l(im, g, cx - 0.2f, cy + h * 0.2f, w * 0.7f, h * 0.36f, 1.0f, shade(c, 0.82f), true, 0.1f);
    line_l(im, g, cx - w * 0.3f, cy - h * 0.18f, cx + w * 0.3f, cy - h * 0.18f, 0.7f, shade(c, 0.6f));
}

static void pack_straps(Img *im, const Geo *g)
{
    const Body *b = g->b;
    uint32_t c = shade(pal(g->p->pack_c), 0.85f);
    float x0 = tx_(g, 0);
    line_l(im, g, x0 - b->sh * 0.45f, g->ys + 0.4f, tx_(g, 0.5f) - b->wa * 0.9f, ty_(g, 0.5f), 1.5f, c);
    line_l(im, g, x0 - b->sh * 0.45f + 1.6f, g->ys + 0.4f, tx_(g, 0.5f) - b->wa * 0.9f + 1.6f, ty_(g, 0.5f), 1.2f, shade(c, 0.8f));
}

static void scarf_draw(Img *im, const Geo *g)
{
    const Person *p = g->p;
    uint32_t c = pal(p->scarf_c);
    Shd sh; shd_flat(&sh, c, 0.16f);
    pbegin(&P1, g);
    path_ell(&P1, g->neckx + 0.2f, g->ys - 0.6f, g->b->sh * 0.62f + 0.6f, 2.5f, 14);
    shape_(im, &P1, p_olc(c), g->olw, &sh);
    float q[4] = { g->neckx + 2.8f, g->ys + 0.4f, g->neckx + 3.6f, g->ys + 8.8f }, r[2] = { 1.9f, 1.7f };
    pbegin(&P2, g); path_limb(&P2, q, r, 2, 3);
    shape_(im, &P2, p_olc(c), g->olw, &sh);
    line_l(im, g, g->neckx + 1.5f, g->ys + 7.0f, g->neckx + 5.0f, g->ys + 7.2f, 0.8f, shade(c, 0.65f));
}

static void prop_draw(Img *im, const Geo *g)
{
    const Person *p = g->p;
    uint32_t c = pal(p->prop_c);
    float hx = g->hdx[1], hy = g->hdy[1];
    Shd sh;
    switch (p->prop) {
    case PROP_BALLOON:
        line_l(im, g, hx, hy, hx + 1.2f, hy - 16.0f, 0.55f, 0xFFE8E8E8u);
        ell_l(im, g, hx + 1.4f, hy - 23.0f, 5.4f, 6.6f, c, true, 0.2f);
        ell_l(im, g, hx - 0.4f, hy - 25.5f, 1.3f, 2.0f, 0x99FFFFFFu, false, 0);
        break;
    case PROP_ICE:
        shd_flat(&sh, 0xFFD9A25Au, 0.12);
        pbegin(&P1, g); path_add(&P1, hx - 2.4f, hy - 2.6f); path_add(&P1, hx + 2.4f, hy - 2.6f); path_add(&P1, hx, hy + 4.2f);
        shape_(im, &P1, p_olc(0xFFD9A25Au), g->olw, &sh);
        ell_l(im, g, hx, hy - 4.8f, 3.5f, 3.2f, c, true, 0.18f);
        ell_l(im, g, hx + 0.3f, hy - 8.2f, 2.7f, 2.5f, shade(c, 1.12f), true, 0.18f);
        break;
    case PROP_FLAG:
        line_l(im, g, hx, hy + 3.0f, hx, hy - 20.0f, 1.2f, 0xFFD8C9A8u);
        shd_flat(&sh, c, 0.12);
        pbegin(&P1, g); path_add(&P1, hx, hy - 20.0f); path_add(&P1, hx + 10.0f, hy - 18.0f); path_add(&P1, hx + 8.5f, hy - 14.5f); path_add(&P1, hx, hy - 12.0f);
        shape_(im, &P1, p_olc(c), g->olw, &sh);
        break;
    case PROP_BAG:
        line_l(im, g, hx - 1.8f, hy + 1.6f, hx, hy + 3.4f, 0.8f, shade(c, 0.6f));
        line_l(im, g, hx + 1.8f, hy + 1.6f, hx, hy + 3.4f, 0.8f, shade(c, 0.6f));
        rrect_l(im, g, hx, hy + 8.8f, 7.6f, 8.8f, 1.2f, c, true, 0.2f);
        line_l(im, g, hx - 3.0f, hy + 8.0f, hx + 3.0f, hy + 8.0f, 1.0f, 0x90FFFFFFu);
        break;
    case PROP_POLES:
        for (int i = 0; i < 2; i++) {
            float px = g->hdx[i] + (i ? 5.0f : -3.0f), py = 0;
            line_l(im, g, g->hdx[i], g->hdy[i], px, py, 1.1f, p_ol);
            line_l(im, g, g->hdx[i], g->hdy[i], px, py, 0.7f, 0xFFC9CED6u);
            ell_l(im, g, px, py - 1.0f, 1.8f, 0.7f, 0xFF3A3A44u, false, 0);
        }
        break;
    case PROP_BOX: {
        float cx = (g->hdx[0] + g->hdx[1]) * 0.5f, cy = (g->hdy[0] + g->hdy[1]) * 0.5f - 1.6f;
        rrect_l(im, g, cx, cy, 11.0f, 8.0f, 0.8f, 0xFFC8924Au, true, 0.16f);
        line_l(im, g, cx - 5.0f, cy - 1.2f, cx + 5.0f, cy - 1.2f, 0.7f, 0xFF8A5A2Au);
        line_l(im, g, cx - 5.0f, cy + 1.8f, cx + 5.0f, cy + 1.8f, 0.7f, 0xFF8A5A2Au);
        break; }
    default: break;
    }
}

/* ---------------------------------------------------------------- the whole person */
void person_draw(Img *im, float x, float y, float s, const Person *p)
{
    Geo g;
    geo_make(&g, p, x, y, s);
    bx0 = by0 = 1e9f; bx1 = by1 = -1e9f;
    const Body *b = g.b;
    /* ground shadow */
    {
        float lo = 0, hi = 0;
        for (int i = 0; i < 2; i++) { if (g.ax[i] < lo) lo = g.ax[i]; if (g.ax[i] > hi) hi = g.ax[i]; }
        float cx = (lo + hi) * 0.5f, rx = 7.5f + (hi - lo) * 0.5f + b->hi * 0.5f + (p->skis ? 6.0f : 0.0f);
        Shd sh;
        shd_flat(&sh, 0x40201830u, 0); pbegin(&P1, &g); path_ell(&P1, cx + 0.8f, 0.5f, rx + 1.5f, 3.4f, 18); p_fill(im, &P1, &sh);
        shd_flat(&sh, 0x60201830u, 0); pbegin(&P1, &g); path_ell(&P1, cx + 0.5f, 0.3f, rx - 1.0f, 2.2f, 18); p_fill(im, &P1, &sh);
    }
    if (p->pack) pack_draw(im, &g);
    face_back(im, &g);
    legs_draw(im, &g);
    neck_draw(im, &g);
    garment_draw(im, &g);
    if (p->pack) pack_straps(im, &g);
    arm_draw(im, &g, 0);
    arm_draw(im, &g, 1);
    if (p->prop) prop_draw(im, &g);
    if (p->scarf) scarf_draw(im, &g);
    face_locks(im, &g);
    face_front(im, &g);
    (void)bx0;
}

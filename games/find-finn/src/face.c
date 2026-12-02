/* face.c - heads (jaw, cheeks, ears), faces, hair styles and hats, all as drawn silhouettes. Hat/hair coordinates are
 * relative to the head: u in half-widths from the centre (+u is the way the person faces), v in half-heights (-1 = crown). */
#include "person_int.h"
#include <math.h>
#include <string.h>

extern void shape_(Img *im, const Path *P, uint32_t ol, float olw, Shd *s);
static Path HP, HQ;

typedef struct { float T, W, cheek, jaw, chinw, chiny; } HeadDef;
static const HeadDef HEADS[HEAD_COUNT] = {
    { 0.95f, 0.96f, 0.97f, 0.78f, 0.38f, 1.00f },   /* oval */
    { 1.00f, 1.00f, 1.03f, 0.92f, 0.60f, 0.99f },   /* round */
    { 1.00f, 0.98f, 0.99f, 0.94f, 0.74f, 0.97f },   /* square jaw */
    { 1.00f, 1.00f, 0.90f, 0.62f, 0.22f, 1.02f },   /* heart: wide brow, pointed chin */
    { 0.92f, 0.90f, 0.92f, 0.78f, 0.42f, 1.00f },   /* long */
    { 1.02f, 1.04f, 1.10f, 1.00f, 0.78f, 0.97f },   /* chubby */
};

static void relpt(const Geo *g, float u, float v, float *x, float *y) { *x = g->hcx + u * g->hw; *y = g->hcy + v * g->hh; }
static void relcr(Path *P, const Geo *g, const float *rc, int n, int closed, int sub)
{
    float t[96];
    if (n > 48) n = 48;
    for (int i = 0; i < n; i++) relpt(g, rc[2 * i], rc[2 * i + 1], &t[2 * i], &t[2 * i + 1]);
    path_cr(P, t, n, closed, sub);
}
static void relpoly(Path *P, const Geo *g, const float *rc, int n)
{
    for (int i = 0; i < n; i++) { float x, y; relpt(g, rc[2 * i], rc[2 * i + 1], &x, &y); path_add(P, x, y); }
}
static void W_(const Geo *g, float lx, float ly, float *x, float *y) { *x = g->ox + lx * g->sx; *y = g->oy + ly * g->sy; }
static void line_l(Img *im, const Geo *g, float x0, float y0, float x1, float y1, float w, uint32_t c)
{
    float ax, ay, bx, by;
    W_(g, x0, y0, &ax, &ay); W_(g, x1, y1, &bx, &by);
    p_cap(im, ax, ay, bx, by, w * g->s, 0, c);
}
static void rline(Img *im, const Geo *g, float u0, float v0, float u1, float v1, float w, uint32_t c)
{
    float a, b, c2, d;
    relpt(g, u0, v0, &a, &b); relpt(g, u1, v1, &c2, &d);
    line_l(im, g, a, b, c2, d, w, c);
}
static void rell(Img *im, const Geo *g, float u, float v, float ru, float rv, uint32_t col, uint32_t ol, float lit)
{
    Shd sh; shd_flat(&sh, col, lit);
    float x, y; relpt(g, u, v, &x, &y);
    pbegin(&HQ, g); path_ell(&HQ, x, y, ru * g->hw, rv * g->hh, 12);
    shape_(im, &HQ, ol, g->olw * 0.8f, &sh);
}

static uint32_t hair_color(const Person *p) { return hair_col(p->hair_c); }

/* ------------------------------------------------------------------ hair */
static const float OUT[] = { -1.07f, -0.12f, -1.12f, -0.55f, -0.92f, -0.98f, -0.5f, -1.22f, 0.0f, -1.28f, 0.5f, -1.22f, 0.92f, -0.98f, 1.12f, -0.55f, 1.07f, -0.12f };
static const float L_CROP[] = { 0.92f, -0.15f, 0.86f, -0.5f, 0.5f, -0.72f, 0.0f, -0.66f, -0.5f, -0.72f, -0.86f, -0.5f, -0.92f, -0.15f };
static const float L_FRINGE[] = { 0.95f, -0.1f, 0.9f, -0.42f, 0.5f, -0.44f, 0.0f, -0.4f, -0.5f, -0.44f, -0.9f, -0.42f, -0.95f, -0.1f };
static const float L_SIDE[] = { 0.95f, -0.1f, 0.9f, -0.3f, 0.55f, -0.44f, 0.1f, -0.62f, -0.35f, -0.9f, -0.8f, -0.6f, -0.92f, -0.15f };
static const float L_TUFT[] = { 0.92f, -0.15f, 0.84f, -0.46f, 0.55f, -0.7f, 0.3f, -0.6f, 0.0f, -0.78f, -0.4f, -0.62f, -0.86f, -0.5f, -0.92f, -0.15f };

static void hair_cap(Img *im, const Geo *g, const float *line, int nl, uint32_t hc, bool outline, float alpha)
{
    float c[64];
    memcpy(c, OUT, sizeof OUT);
    memcpy(c + 18, line, sizeof(float) * 2 * (size_t)nl);
    Shd sh; shd_flat(&sh, with_alpha(hc, (int)(255 * alpha)), 0.2f);
    pbegin(&HP, g); relcr(&HP, g, c, 9 + nl, 1, 2);
    shape_(im, &HP, outline ? p_olc(hc) : 0, g->olw * 0.85f, &sh);
}

static void hair_shine(Img *im, const Geo *g, uint32_t hc)
{
    rline(im, g, -0.72f, -0.95f, -0.2f, -1.17f, 0.9f, with_alpha(mix(hc, 0xFFFFFFFFu, 0.45f), 150));
}

static void tail(Img *im, const Geo *g, float side, uint32_t hc)
{
    float q[10], r[5] = { 1.5f, 2.1f, 2.0f, 1.4f, 0.4f };
    float u[5] = { 0.98f, 1.45f, 1.6f, 1.45f, 1.25f }, v[5] = { -0.55f, -0.2f, 0.55f, 1.3f, 1.85f };
    for (int i = 0; i < 5; i++) relpt(g, side * u[i], v[i], &q[2 * i], &q[2 * i + 1]);
    Shd sh; shd_flat(&sh, hc, 0.2f);
    pbegin(&HP, g); path_limb(&HP, q, r, 5, 3);
    shape_(im, &HP, p_olc(hc), g->olw * 0.85f, &sh);
}

void face_back(Img *im, const Geo *g)
{
    const Person *p = g->p;
    uint32_t hc = hair_color(p);
    Shd sh; shd_flat(&sh, hc, 0.2f);
    switch (p->hair) {
    case HAIR_LONG: {
        float ts[] = { -1.2f, -0.6f, -1.3f, 0.0f, -1.36f, 0.6f };
        float c[40]; int n = 0;
        c[n++] = -0.9f; c[n++] = -1.1f; c[n++] = 0.0f; c[n++] = -1.26f; c[n++] = 0.9f; c[n++] = -1.1f;
        c[n++] = 1.2f; c[n++] = -0.6f; c[n++] = 1.3f; c[n++] = 0.0f; c[n++] = 1.36f; c[n++] = 0.6f;
        (void)ts;
        pbegin(&HP, g);
        float pts[40]; int m = 0;
        for (int i = 0; i < 6; i++) { relpt(g, c[2 * i], c[2 * i + 1], &pts[m], &pts[m + 1]); m += 2; }
        float low = g->ys + 8.5f;
        pts[m++] = g->hcx + g->hw * 1.45f; pts[m++] = low - 4.0f;
        pts[m++] = g->hcx + g->hw * 1.15f; pts[m++] = low;
        pts[m++] = g->hcx; pts[m++] = low + 1.2f;
        pts[m++] = g->hcx - g->hw * 1.15f; pts[m++] = low;
        pts[m++] = g->hcx - g->hw * 1.45f; pts[m++] = low - 4.0f;
        float lx, ly;
        relpt(g, -1.36f, 0.6f, &lx, &ly); pts[m++] = lx; pts[m++] = ly;
        relpt(g, -1.3f, 0.0f, &lx, &ly); pts[m++] = lx; pts[m++] = ly;
        relpt(g, -1.2f, -0.6f, &lx, &ly); pts[m++] = lx; pts[m++] = ly;
        path_cr(&HP, pts, m / 2, 1, 2);
        shape_(im, &HP, p_olc(hc), g->olw, &sh);
        break; }
    case HAIR_BOB: case HAIR_CENTER: {
        float bot = p->hair == HAIR_BOB ? 0.95f : 1.25f;
        float c[] = { -0.95f, -1.1f, 0.0f, -1.27f, 0.95f, -1.1f, 1.22f, -0.6f, 1.3f, 0.0f, 1.34f, bot * 0.5f, 1.15f, bot, 0.6f, bot + 0.1f, -0.6f, bot + 0.1f, -1.15f, bot, -1.34f, bot * 0.5f, -1.3f, 0.0f, -1.22f, -0.6f };
        pbegin(&HP, g); relcr(&HP, g, c, 13, 1, 2);
        shape_(im, &HP, p_olc(hc), g->olw, &sh);
        break; }
    case HAIR_PONY: tail(im, g, -1.0f, hc); break;
    case HAIR_PIGS: tail(im, g, 1.0f, hc); tail(im, g, -1.0f, hc); break;
    case HAIR_BUN: {
        float x, y; relpt(g, -0.18f, -1.34f, &x, &y);
        pbegin(&HP, g); path_bumpy(&HP, x, y, g->hw * 0.46f, g->hh * 0.36f, 9, 0.12f, 0.4f, 22);
        shape_(im, &HP, p_olc(hc), g->olw * 0.85f, &sh);
        break; }
    case HAIR_AFRO: {
        float x, y; relpt(g, 0.0f, -0.3f, &x, &y);
        pbegin(&HP, g); path_bumpy(&HP, x, y, g->hw * 1.62f, g->hh * 1.52f, 11, 0.1f, 0.3f, 44);
        shape_(im, &HP, p_olc(hc), g->olw, &sh);
        hair_shine(im, g, hc);
        break; }
    case HAIR_CURLS: {
        float x, y; relpt(g, 0.0f, -0.12f, &x, &y);
        pbegin(&HP, g); path_bumpy(&HP, x, y, g->hw * 1.3f, g->hh * 1.28f, 9, 0.13f, 1.1f, 36);
        shape_(im, &HP, p_olc(hc), g->olw * 0.9f, &sh);
        break; }
    default: break;
    }
}

void face_locks(Img *im, const Geo *g)
{
    const Person *p = g->p;
    uint32_t hc = hair_color(p);
    Shd sh; shd_flat(&sh, hc, 0.2f);
    if (p->hat == HAT_BUBBLE) {      /* the suit's neck ring goes on before the head, so it never covers the chin */
        uint32_t c1 = pal(p->hat_c);
        Shd sc; shd_flat(&sc, c1, 0.2f);
        pbegin(&HP, g); path_ell(&HP, g->neckx + 0.2f, g->ys - 0.2f, g->b->sh * 0.86f + 0.8f, 2.6f, 18);
        shape_(im, &HP, p_olc(c1), g->olw, &sc);
    }
    if (p->hair == HAIR_LONG || p->hair == HAIR_CENTER) {
        float bot = p->hair == HAIR_LONG ? (g->ys + 9.0f - g->hcy) / g->hh : 1.15f;
        for (int s = -1; s <= 1; s += 2) {
            float q[6], r[3] = { 1.7f, 2.5f, 2.2f };
            relpt(g, (float)s * 1.0f, -0.35f, &q[0], &q[1]); relpt(g, (float)s * 1.2f, 0.45f, &q[2], &q[3]); relpt(g, (float)s * 1.12f, bot, &q[4], &q[5]);
            pbegin(&HP, g); path_limb(&HP, q, r, 3, 3);
            shape_(im, &HP, p_olc(hc), g->olw * 0.9f, &sh);
        }
    } else if (p->hair == HAIR_BRAIDS) {
        uint32_t band = pal(p->c3);
        for (int s = -1; s <= 1; s += 2) {
            float x0, y0; relpt(g, (float)s * 0.98f, -0.1f, &x0, &y0);
            float x1 = x0 + (float)s * 1.6f, y1 = g->ys + 9.5f;
            for (int k = 0; k < 7; k++) {
                float t = (float)k / 6.0f, x = x0 + (x1 - x0) * t + sinf(t * 3.0f) * 0.7f, y = y0 + (y1 - y0) * t;
                float w = 2.0f - t * 0.5f;
                Shd s2; shd_flat(&s2, k & 1 ? shade(hc, 0.82f) : hc, 0.2f);
                pbegin(&HP, g); path_ell(&HP, x + ((k & 1) ? 0.6f : -0.6f), y, w, 1.6f, 10);
                shape_(im, &HP, p_olc(hc), g->olw * 0.8f, &s2);
            }
            Shd s3; shd_flat(&s3, band, 0.15f);
            pbegin(&HP, g); path_ell(&HP, x1, y1 + 1.0f, 1.9f, 1.2f, 10);
            shape_(im, &HP, p_olc(band), g->olw * 0.8f, &s3);
        }
    }
}

/* ------------------------------------------------------------------ face parts */
static void eye(Img *im, const Geo *g, float u, float v, float sc, int style, int expr, bool far_eye, uint32_t iris)
{
    const Person *p = g->p;
    float x, y; relpt(g, u, v, &x, &y);
    float rx = g->b->hr * 0.215f * sc, ry = g->b->hr * 0.235f * sc;
    bool closed = expr == EX_LAUGH || (expr == EX_WINK && far_eye);
    if (closed) {
        float w = rx * 1.15f;
        line_l(im, g, x - w, y + ry * 0.4f, x, y - ry * 0.7f, 0.9f, 0xFF241B24u);
        line_l(im, g, x, y - ry * 0.7f, x + w, y + ry * 0.4f, 0.9f, 0xFF241B24u);
        return;
    }
    if (expr == EX_SURPRISE) { rx *= 1.2f; ry *= 1.25f; }
    if (style == EYES_DOT) {
        Shd sh; shd_flat(&sh, 0xFF241B24u, 0);
        pbegin(&HQ, g); path_ell(&HQ, x, y, rx * 0.78f, ry * 0.9f, 10); shape_(im, &HQ, 0, 1, &sh);
        Shd sw; shd_flat(&sw, 0xFFFFFFFFu, 0);
        pbegin(&HQ, g); path_ell(&HQ, x - rx * 0.15f, y - ry * 0.3f, rx * 0.22f, ry * 0.22f, 6); shape_(im, &HQ, 0, 1, &sw);
        return;
    }
    if (style == EYES_ALMOND) ry *= 0.72f;
    Shd sh; shd_flat(&sh, 0xFFF8F4EEu, 0);
    pbegin(&HQ, g); path_ell(&HQ, x, y, rx, ry, 12);
    shape_(im, &HQ, with_alpha(p_olc(skin_col(p->skin)), 200), g->olw * 0.45f, &sh);
    float ix = x + (expr == EX_SURPRISE ? 0 : 0.2f * rx) * (1.0f), iy = y + (g->tilt > 0 ? -0.22f * ry : 0.0f);
    Shd si; shd_flat(&si, iris, 0);
    pbegin(&HQ, g); path_ell(&HQ, ix, iy, rx * 0.66f, ry * 0.74f, 10); shape_(im, &HQ, 0, 1, &si);
    Shd sp; shd_flat(&sp, 0xFF120E14u, 0);
    pbegin(&HQ, g); path_ell(&HQ, ix + 0.05f, iy, rx * 0.34f, ry * 0.4f, 8); shape_(im, &HQ, 0, 1, &sp);
    Shd sg; shd_flat(&sg, 0xFFFFFFFFu, 0);
    pbegin(&HQ, g); path_ell(&HQ, ix - rx * 0.22f, iy - ry * 0.3f, rx * 0.2f, ry * 0.2f, 6); shape_(im, &HQ, 0, 1, &sg);
    if (expr == EX_SLEEPY) {      /* heavy lid */
        Shd sl; shd_flat(&sl, shade(skin_col(p->skin), 0.92f), 0.1f);
        pbegin(&HQ, g); path_add(&HQ, x - rx * 1.2f, y - ry * 1.3f); path_add(&HQ, x + rx * 1.2f, y - ry * 1.3f); path_add(&HQ, x + rx * 1.2f, y - ry * 0.05f); path_add(&HQ, x, y + ry * 0.12f); path_add(&HQ, x - rx * 1.2f, y - ry * 0.05f);
        shape_(im, &HQ, 0, 1, &sl);
        line_l(im, g, x - rx * 1.1f, y - ry * 0.05f, x + rx * 1.1f, y - ry * 0.05f, 0.7f, 0xFF3A2430u);
    }
    if (style == EYES_LASH) {
        line_l(im, g, x + rx * 0.9f, y - ry * 0.5f, x + rx * 1.8f, y - ry * 1.2f, 0.6f, 0xFF241B24u);
        line_l(im, g, x + rx * 0.4f, y - ry * 0.9f, x + rx * 1.0f, y - ry * 1.7f, 0.6f, 0xFF241B24u);
        line_l(im, g, x - rx * 1.0f, y - ry * 0.55f, x + rx * 1.0f, y - ry * 0.85f, 0.55f, 0xC0241B24u);
    }
}

static void brow(Img *im, const Geo *g, float u, float v, float len, int style, int expr, bool far_eye, uint32_t hc)
{
    float x, y; relpt(g, u, v, &x, &y);
    float hl = g->hw * len * 0.5f, th = style == BROW_THICK ? 1.15f : 0.7f;
    float inner = u > g->hcx ? 0 : 0;   /* silence */
    (void)inner;
    float side = (u >= 0.16f) ? 1.0f : -1.0f;    /* the facing offset makes both eyes sit around +0.16 */
    side = far_eye ? -1.0f : 1.0f;
    /* inner end is toward the centre of the face */
    float in_dy = 0, out_dy = 0;
    switch (expr) {
    case EX_GRUMPY: in_dy = 0.9f; out_dy = -0.4f; break;
    case EX_SURPRISE: in_dy = -1.3f; out_dy = -1.5f; break;
    case EX_HAPPY: case EX_LAUGH: in_dy = -0.5f; out_dy = -0.7f; break;
    case EX_SLEEPY: in_dy = 0.3f; out_dy = 0.6f; break;
    case EX_CHEEKY: if (!far_eye) { in_dy = -1.2f; out_dy = -1.0f; } break;
    default: break;
    }
    uint32_t c = shade(hc, 0.9f);
    float ix = x - side * hl * (far_eye ? -1 : -1) * 0.0f;
    (void)ix;
    float xin = far_eye ? x + hl : x - hl, xout = far_eye ? x - hl : x + hl;
    if (style == BROW_ARCH) {
        line_l(im, g, xin, y + in_dy, (xin + xout) * 0.5f, y - 0.7f + (in_dy + out_dy) * 0.5f, th, c);
        line_l(im, g, (xin + xout) * 0.5f, y - 0.7f + (in_dy + out_dy) * 0.5f, xout, y + out_dy + 0.4f, th, c);
    } else line_l(im, g, xin, y + in_dy, xout, y + out_dy, th, c);
}

static void mouth(Img *im, const Geo *g, float u, float v)
{
    const Person *p = g->p;
    float x, y; relpt(g, u, v, &x, &y);
    float w = g->hw * (0.3f + 0.04f * (float)p->mouth), lip = (p->mouth == 2 && p->eyes == EYES_LASH) ? 0xFFC8283Cu : 0xFF9A4448u;
    uint32_t lc = (uint32_t)lip;
    switch (p->expr) {
    case EX_HAPPY: case EX_WINK:
        line_l(im, g, x - w, y - 0.5f, x - w * 0.4f, y + 0.5f, 0.85f, lc); line_l(im, g, x - w * 0.4f, y + 0.5f, x + w * 0.5f, y + 0.5f, 0.85f, lc); line_l(im, g, x + w * 0.5f, y + 0.5f, x + w * 1.05f, y - (p->expr == EX_WINK ? 0.9f : 0.5f), 0.85f, lc);
        break;
    case EX_LAUGH: case EX_CHEEKY: {
        Shd sh; shd_flat(&sh, 0xFF6A1E2Eu, 0);
        pbegin(&HQ, g); path_add(&HQ, x - w * 1.05f, y - 0.6f); path_add(&HQ, x + w * 1.05f, y - 0.6f); path_add(&HQ, x + w * 0.6f, y + 1.7f); path_add(&HQ, x, y + 2.2f); path_add(&HQ, x - w * 0.6f, y + 1.7f);
        shape_(im, &HQ, 0, 1, &sh);
        Shd st; shd_flat(&st, 0xFFFFFFFFu, 0);
        pbegin(&HQ, g); path_add(&HQ, x - w * 0.95f, y - 0.5f); path_add(&HQ, x + w * 0.95f, y - 0.5f); path_add(&HQ, x + w * 0.8f, y + 0.3f); path_add(&HQ, x - w * 0.8f, y + 0.3f);
        shape_(im, &HQ, 0, 1, &st);
        if (p->expr == EX_CHEEKY) { Shd sp; shd_flat(&sp, 0xFFE8708Au, 0.1f); pbegin(&HQ, g); path_ell(&HQ, x + w * 0.1f, y + 1.9f, w * 0.5f, 1.0f, 8); shape_(im, &HQ, 0, 1, &sp); }
        break; }
    case EX_SURPRISE: {
        Shd sh; shd_flat(&sh, 0xFF5A1E2Au, 0);
        pbegin(&HQ, g); path_ell(&HQ, x, y + 0.6f, w * 0.38f, 1.2f, 10); shape_(im, &HQ, with_alpha(lc, 200), 0.7f, &sh);
        break; }
    case EX_GRUMPY:
        line_l(im, g, x - w, y + 0.8f, x - w * 0.3f, y - 0.1f, 0.85f, lc); line_l(im, g, x - w * 0.3f, y - 0.1f, x + w * 0.5f, y - 0.1f, 0.85f, lc); line_l(im, g, x + w * 0.5f, y - 0.1f, x + w * 0.95f, y + 0.8f, 0.85f, lc);
        break;
    case EX_SLEEPY:
        line_l(im, g, x - w * 0.6f, y + 0.3f, x + w * 0.6f, y + 0.3f, 0.85f, lc);
        break;
    default:
        line_l(im, g, x - w * 0.8f, y, x + w * 0.8f, y + 0.1f, 0.85f, lc);
        line_l(im, g, x - w * 0.5f, y + 0.9f, x + w * 0.5f, y + 0.9f, 0.5f, with_alpha(shade(skin_col(p->skin), 0.8f), 120));
        break;
    }
}

static void nose(Img *im, const Geo *g, float u, float v)
{
    const Person *p = g->p;
    float x, y; relpt(g, u, v, &x, &y);
    uint32_t sk = skin_col(p->skin), dk = shade(sk, 0.74f);
    Shd sh; shd_flat(&sh, mix(sk, 0xFFFFFFFFu, 0.1f), 0);
    switch (p->nose) {
    case NOSE_BUTTON:
        pbegin(&HQ, g); path_ell(&HQ, x, y, g->hw * 0.14f, g->hh * 0.1f, 10); shape_(im, &HQ, with_alpha(dk, 220), g->olw * 0.5f, &sh);
        break;
    case NOSE_POINTY:
        pbegin(&HQ, g); path_add(&HQ, x - 0.2f, y - 2.0f); path_add(&HQ, x + 2.0f, y + 0.7f); path_add(&HQ, x + 0.4f, y + 1.3f); path_add(&HQ, x - 0.9f, y + 0.9f);
        shape_(im, &HQ, with_alpha(dk, 230), g->olw * 0.5f, &sh);
        break;
    case NOSE_WIDE:
        pbegin(&HQ, g); path_ell(&HQ, x, y + 0.2f, g->hw * 0.2f, g->hh * 0.1f, 10); shape_(im, &HQ, with_alpha(dk, 220), g->olw * 0.5f, &sh);
        { Shd sn; shd_flat(&sn, 0xFF5A3830u, 0); pbegin(&HQ, g); path_ell(&HQ, x - 0.9f, y + 0.7f, 0.35f, 0.3f, 6); shape_(im, &HQ, 0, 1, &sn); pbegin(&HQ, g); path_ell(&HQ, x + 0.9f, y + 0.7f, 0.35f, 0.3f, 6); shape_(im, &HQ, 0, 1, &sn); }
        break;
    default:
        line_l(im, g, x - 0.4f, y - 2.6f, x + 0.1f, y + 1.0f, 0.8f, with_alpha(dk, 160));
        pbegin(&HQ, g); path_ell(&HQ, x + 0.4f, y + 1.1f, g->hw * 0.16f, g->hh * 0.09f, 10); shape_(im, &HQ, with_alpha(dk, 230), g->olw * 0.5f, &sh);
        break;
    }
}

static void head_path(Path *P, const Geo *g, float grow)
{
    const HeadDef *d = &HEADS[g->p->head];
    float c[24] = { 0, -1.0f, 0.62f * d->T, -0.93f, d->W, -0.52f, d->cheek, 0.05f, d->jaw, 0.64f, d->chinw, 0.95f, 0, d->chiny,
                    -d->chinw, 0.95f, -d->jaw, 0.64f, -d->cheek, 0.05f, -d->W, -0.52f, -0.62f * d->T, -0.93f };
    for (int i = 0; i < 12; i++) { if (i != 6 && i != 0) c[2 * i] *= 1.0f; c[2 * i] *= (1.0f + grow / g->hw); c[2 * i + 1] *= (1.0f + grow / g->hh); }
    pbegin(P, g); relcr(P, g, c, 12, 1, 3);
}

static void glasses(Img *im, const Geo *g, float eyeu[2], float ev)
{
    const Person *p = g->p;
    static const uint32_t GC[6] = { 0xFF2A2A33, 0xFF6A3A1E, 0xFFC03A3A, 0xFF2B3F8F, 0xFF14606B, 0xFFC9A227 };
    uint32_t c = GC[p->glass_c % 6];
    float r = g->hw * 0.33f;
    float x0, y0, x1, y1; relpt(g, eyeu[0], ev, &x0, &y0); relpt(g, eyeu[1], ev, &x1, &y1);
    if (p->glasses == GL_SHADES) {
        Shd sh; shd_flat(&sh, 0xFF1C1A24u, 0.1f);
        for (int k = 0; k < 2; k++) {
            float x = k ? x1 : x0, y = k ? y1 : y0;
            pbegin(&HQ, g);
            path_add(&HQ, x - r * 1.05f, y - r * 0.72f); path_add(&HQ, x + r * 1.05f, y - r * 0.72f); path_add(&HQ, x + r * 0.95f, y + r * 0.45f); path_add(&HQ, x + r * 0.3f, y + r * 0.85f); path_add(&HQ, x - r * 0.6f, y + r * 0.8f); path_add(&HQ, x - r * 1.0f, y + r * 0.3f);
            shape_(im, &HQ, 0xFF0C0A12u, g->olw * 0.5f, &sh);
            line_l(im, g, x - r * 0.6f, y - r * 0.4f, x - r * 0.1f, y - r * 0.45f, 0.6f, 0x90FFFFFFu);
        }
        line_l(im, g, x0 + r, y0 - r * 0.5f, x1 - r, y1 - r * 0.5f, 0.8f, 0xFF0C0A12u);
        return;
    }
    for (int k = 0; k < 2; k++) {
        float x = k ? x1 : x0, y = k ? y1 : y0;
        pbegin(&HQ, g);
        if (p->glasses == GL_SQUARE) { float hw = r * 1.0f, hh = r * 0.8f; path_add(&HQ, x - hw, y - hh); path_add(&HQ, x + hw, y - hh); path_add(&HQ, x + hw, y + hh); path_add(&HQ, x - hw, y + hh); }
        else path_ell(&HQ, x, y, r, r * 0.95f, 14);
        if (p->glasses == GL_HALF) {
            float a = 0; (void)a;
            line_l(im, g, x - r, y - r * 0.2f, x + r, y - r * 0.2f, 0.9f, c);
            line_l(im, g, x - r, y - r * 0.2f, x - r * 0.7f, y + r * 0.7f, 0.7f, c);
            line_l(im, g, x + r, y - r * 0.2f, x + r * 0.7f, y + r * 0.7f, 0.7f, c);
            line_l(im, g, x - r * 0.7f, y + r * 0.7f, x + r * 0.7f, y + r * 0.7f, 0.5f, with_alpha(c, 120));
        } else {
            Shd sl; shd_flat(&sl, 0x30CFE9FFu, 0);
            p_fill(im, &HQ, &sl);
            p_stroke(im, &HQ, 0.95f * g->s, c);
        }
    }
    line_l(im, g, x0 + r, y0 - r * 0.2f, x1 - r, y1 - r * 0.2f, 0.8f, c);
    line_l(im, g, x0 - r, y0 - r * 0.2f, x0 - r * 1.9f, y0 + 0.2f, 0.7f, c);
}

/* ------------------------------------------------------------------ hats */
static void hat_shd(Shd *sh, const Geo *g, uint32_t c1, uint32_t c2)
{
    const Person *p = g->p;
    static const uint8_t PM[4] = { PAT_SOLID, PAT_HSTRIPE, PAT_DOTS, PAT_ZIGZAG };
    float ox, oy; relpt(g, 0, -1.5f, &ox, &oy);
    float wx, wy, wx2, wy2; W_(g, ox, oy, &wx, &wy); W_(g, ox, oy + 1.0f, &wx2, &wy2);
    shd_pat(sh, PM[p->hat_pat & 3], c1, c2, c2, 3.6f * g->s, 0.2f);
    shd_frame(sh, wx, wy, wx2 - wx, wy2 - wy);
    sh->frac = 0.5f;
}

static void hat_draw(Img *im, const Geo *g)
{
    const Person *p = g->p;
    uint32_t c1 = pal(p->hat_c), c2 = pal(p->hat_c2);
    Shd sh;
    switch (p->hat) {
    case HAT_BEANIE: case HAT_BOBBLE: {
        float d[] = { -1.14f, -0.5f, -1.2f, -0.95f, -0.85f, -1.38f, 0.0f, -1.58f, 0.85f, -1.38f, 1.2f, -0.95f, 1.14f, -0.5f };
        if (p->hat == HAT_BOBBLE) { float x, y; relpt(g, 0.05f, -1.72f, &x, &y); pbegin(&HQ, g); path_bumpy(&HQ, x, y, g->hw * 0.36f, g->hw * 0.36f, 8, 0.14f, 0.5f, 22); shd_flat(&sh, c2, 0.2f); shape_(im, &HQ, p_olc(c2), g->olw * 0.85f, &sh); }
        hat_shd(&sh, g, c1, c2);
        pbegin(&HP, g); relcr(&HP, g, d, 7, 1, 3);
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        for (int k = -2; k <= 2; k++) rline(im, g, (float)k * 0.38f, -0.75f, (float)k * 0.34f * 0.9f, -1.38f + (float)(k * k) * 0.05f, 0.5f, with_alpha(shade(c1, 0.6f), 70));
        rline(im, g, -0.75f, -1.2f, -0.35f, -1.45f, 1.0f, 0x50FFFFFFu);
        /* the folded cuff */
        shd_flat(&sh, c2, 0.2f);
        pbegin(&HQ, g);
        { float cf[] = { -1.22f, -0.7f, 0.0f, -0.78f, 1.22f, -0.7f, 1.24f, -0.34f, 0.0f, -0.28f, -1.24f, -0.34f }; relcr(&HQ, g, cf, 6, 1, 2); }
        shape_(im, &HQ, p_olc(c2), g->olw, &sh);
        for (int k = -4; k <= 4; k++) rline(im, g, (float)k * 0.27f, -0.66f, (float)k * 0.27f, -0.36f, 0.5f, with_alpha(shade(c2, 0.55f), 90));
        break; }
    case HAT_CAP: {
        float d[] = { -1.1f, -0.52f, -1.12f, -0.95f, -0.6f, -1.38f, 0.0f, -1.46f, 0.6f, -1.38f, 1.12f, -0.95f, 1.1f, -0.52f };
        hat_shd(&sh, g, c1, c2);
        pbegin(&HP, g); relcr(&HP, g, d, 7, 1, 3);
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        rline(im, g, 0.0f, -1.44f, 0.05f, -0.55f, 0.55f, with_alpha(shade(c1, 0.6f), 110));
        rline(im, g, -0.55f, -1.34f, -0.45f, -0.55f, 0.5f, with_alpha(shade(c1, 0.6f), 80));
        rell(im, g, 0.0f, -1.46f, 0.12f, 0.1f, shade(c1, 0.8f), 0, 0);
        { float b[] = { 0.1f, -0.56f, 1.0f, -0.66f, 1.85f, -0.4f, 1.9f, -0.2f, 1.0f, -0.3f, 0.1f, -0.38f };
          Shd sb; shd_flat(&sb, c2, 0.2f); pbegin(&HQ, g); relcr(&HQ, g, b, 6, 1, 2);
          shape_(im, &HQ, p_olc(c2), g->olw, &sb); }
        break; }
    case HAT_SUN: {
        uint32_t straw = p->hat_pat == 0 ? mix(c1, 0xFFF0D890u, 0.55f) : c1;
        hat_shd(&sh, g, straw, c2);
        pbegin(&HP, g); { float x, y; relpt(g, 0, -0.52f, &x, &y); path_ell(&HP, x, y, g->hw * 2.2f, g->hh * 0.5f, 24); }
        shape_(im, &HP, p_olc(straw), g->olw, &sh);
        float d[] = { -0.98f, -0.52f, -0.98f, -0.98f, -0.55f, -1.3f, 0.0f, -1.38f, 0.55f, -1.3f, 0.98f, -0.98f, 0.98f, -0.52f };
        pbegin(&HQ, g); relcr(&HQ, g, d, 7, 1, 3);
        hat_shd(&sh, g, straw, c2);
        shape_(im, &HQ, p_olc(straw), g->olw, &sh);
        rline(im, g, -0.98f, -0.66f, 0.98f, -0.66f, g->hh * 0.28f, c2);
        rline(im, g, -0.7f, -1.18f, -0.2f, -1.3f, 0.9f, 0x60FFFFFFu);
        break; }
    case HAT_TOP: {
        shd_flat(&sh, c1, 0.2f);
        pbegin(&HP, g); { float x, y; relpt(g, 0, -0.58f, &x, &y); path_ell(&HP, x, y, g->hw * 1.55f, g->hh * 0.3f, 20); }
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        pbegin(&HQ, g); { float d[] = { -0.95f, -0.6f, -0.95f, -2.0f, 0.95f, -2.0f, 0.95f, -0.6f }; relpoly(&HQ, g, d, 4); }
        shape_(im, &HQ, p_olc(c1), g->olw, &sh);
        rline(im, g, -0.95f, -0.86f, 0.95f, -0.86f, g->hh * 0.34f, c2);
        rline(im, g, -0.7f, -1.9f, -0.7f, -1.1f, 0.9f, 0x40FFFFFFu);
        break; }
    case HAT_CONE: {
        float d[] = { -1.02f, -0.55f, 1.02f, -0.55f, 0.28f, -2.5f };
        hat_shd(&sh, g, c1, c2);
        pbegin(&HP, g); relpoly(&HP, g, d, 3);
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        rell(im, g, 0.28f, -2.55f, 0.3f, 0.2f, c2, p_olc(c2), 0.2f);
        rline(im, g, -1.0f, -0.4f, -0.9f, 0.5f, 0.4f, 0xA0FFFFFFu);
        break; }
    case HAT_SKIHELM: {
        float d[] = { -1.17f, -0.4f, -1.2f, -0.92f, -0.85f, -1.4f, 0.0f, -1.6f, 0.85f, -1.4f, 1.2f, -0.92f, 1.17f, -0.4f };
        shd_flat(&sh, c1, 0.22f);
        pbegin(&HP, g); relcr(&HP, g, d, 7, 1, 3);
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        rline(im, g, -0.7f, -1.25f, -0.2f, -1.5f, 1.0f, 0x70FFFFFFu);
        rline(im, g, 0.0f, -1.55f, 0.0f, -0.9f, 0.6f, with_alpha(shade(c1, 0.55f), 120));
        rline(im, g, -1.18f, -0.62f, 1.18f, -0.62f, 1.5f, 0xFF2A2A33u);
        { float l[] = { 0.1f, -0.9f, 1.15f, -0.9f, 1.2f, -0.45f, 0.1f, -0.42f };
          Shd sl; shd_flat(&sl, (p->c3 & 1) ? 0xFF3A6FC0u : 0xFFE08A3Cu, 0.2f); pbegin(&HQ, g); relpoly(&HQ, g, l, 4);
          shape_(im, &HQ, 0xFF2A2A33u, g->olw * 0.8f, &sl); rline(im, g, 0.3f, -0.8f, 0.7f, -0.82f, 0.7f, 0xA0FFFFFFu); }
        rell(im, g, -1.18f, 0.0f, 0.2f, 0.36f, shade(c1, 0.8f), p_olc(c1), 0.1f);
        rell(im, g, 1.18f, 0.0f, 0.2f, 0.36f, shade(c1, 0.8f), p_olc(c1), 0.1f);
        break; }
    case HAT_CHEF: {
        float x, y; relpt(g, 0, -1.4f, &x, &y);
        shd_flat(&sh, 0xFFF8F6EEu, 0.2f);
        pbegin(&HP, g); path_bumpy(&HP, x, y, g->hw * 1.18f, g->hh * 0.82f, 7, 0.14f, 0.6f, 28);
        shape_(im, &HP, p_olc(0xFFF8F6EEu), g->olw, &sh);
        pbegin(&HQ, g); { float d[] = { -1.05f, -0.9f, 1.05f, -0.9f, 1.1f, -0.5f, -1.1f, -0.5f }; relpoly(&HQ, g, d, 4); }
        shape_(im, &HQ, p_olc(0xFFF8F6EEu), g->olw, &sh);
        rline(im, g, -0.6f, -1.55f, -0.6f, -1.0f, 0.5f, 0x30506088u); rline(im, g, 0.5f, -1.6f, 0.55f, -1.0f, 0.5f, 0x30506088u);
        break; }
    case HAT_HARD: {
        float d[] = { -1.1f, -0.5f, -1.12f, -0.95f, -0.65f, -1.4f, 0.0f, -1.5f, 0.65f, -1.4f, 1.12f, -0.95f, 1.1f, -0.5f };
        shd_flat(&sh, c1, 0.22f);
        pbegin(&HP, g); { float x, y; relpt(g, 0, -0.5f, &x, &y); path_ell(&HP, x, y, g->hw * 1.5f, g->hh * 0.2f, 18); }
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        pbegin(&HQ, g); relcr(&HQ, g, d, 7, 1, 3);
        shape_(im, &HQ, p_olc(c1), g->olw, &sh);
        rline(im, g, 0.0f, -1.5f, 0.0f, -0.55f, 1.6f, shade(c1, 0.8f));
        rline(im, g, -0.7f, -1.25f, -0.25f, -1.42f, 0.9f, 0x70FFFFFFu);
        break; }
    case HAT_BERET: {
        float x, y; relpt(g, 0.15f, -1.0f, &x, &y);
        hat_shd(&sh, g, c1, c2);
        pbegin(&HP, g);
        for (int i = 0; i < 20; i++) { float a = PG_TAU * (float)i / 20.0f, px = cosf(a) * g->hw * 1.45f, py = sinf(a) * g->hh * 0.55f; path_add(&HP, x + px * 0.95f - py * 0.25f, y + py * 0.95f + px * 0.2f * 0.35f); }
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        rell(im, g, 0.2f, -1.62f, 0.07f, 0.1f, shade(c1, 0.7f), p_olc(c1), 0);
        break; }
    case HAT_BAND: {
        float q[10], r[5];
        float u[5] = { -1.1f, -0.6f, 0.0f, 0.6f, 1.1f }, v[5] = { -0.3f, -0.62f, -0.7f, -0.62f, -0.3f };
        for (int i = 0; i < 5; i++) { relpt(g, u[i], v[i], &q[2 * i], &q[2 * i + 1]); r[i] = 1.5f; }
        shd_flat(&sh, c1, 0.2f);
        pbegin(&HP, g); path_limb(&HP, q, r, 5, 3);
        shape_(im, &HP, p_olc(c1), g->olw * 0.9f, &sh);
        break; }
    case HAT_BUCKET: {
        float d[] = { -1.05f, -0.58f, -1.02f, -1.0f, -0.8f, -1.32f, 0.8f, -1.32f, 1.02f, -1.0f, 1.05f, -0.58f };
        hat_shd(&sh, g, c1, c2);
        pbegin(&HP, g); { float b[] = { -1.0f, -0.62f, 1.0f, -0.62f, 1.7f, -0.34f, 1.4f, -0.18f, -1.4f, -0.18f, -1.7f, -0.34f }; relcr(&HP, g, b, 6, 1, 2); }
        shape_(im, &HP, p_olc(c1), g->olw, &sh);
        pbegin(&HQ, g); relcr(&HQ, g, d, 6, 1, 3);
        shape_(im, &HQ, p_olc(c1), g->olw, &sh);
        rline(im, g, -1.0f, -0.72f, 1.0f, -0.72f, 1.3f, shade(c1, 0.75f));
        break; }
    case HAT_MUFFS: {
        float d[] = { -1.2f, 0.0f, -1.15f, -0.8f, -0.6f, -1.32f, 0.0f, -1.4f, 0.6f, -1.32f, 1.15f, -0.8f, 1.2f, 0.0f };
        float t[14];
        for (int i = 0; i < 7; i++) relpt(g, d[2 * i], d[2 * i + 1], &t[2 * i], &t[2 * i + 1]);
        float r[7] = { 0.7f, 0.7f, 0.7f, 0.7f, 0.7f, 0.7f, 0.7f };
        shd_flat(&sh, 0xFF2A2A33u, 0.2f);
        pbegin(&HP, g); path_limb(&HP, t, r, 6, 3);
        shape_(im, &HP, 0xFF16141Cu, g->olw * 0.6f, &sh);
        rell(im, g, -1.2f, 0.02f, 0.4f, 0.46f, c1, p_olc(c1), 0.2f);
        rell(im, g, 1.2f, 0.02f, 0.4f, 0.46f, c1, p_olc(c1), 0.2f);
        break; }
    case HAT_BUBBLE: {
        float x, y; relpt(g, 0, -0.1f, &x, &y);
        shd_flat(&sh, 0x34CFE9FFu, 0);
        pbegin(&HQ, g); path_ell(&HQ, x, y, g->hw * 1.6f, g->hh * 1.52f, 30);
        p_fill(im, &HQ, &sh);
        p_stroke(im, &HQ, 1.3f * g->s, 0xE8D9ECFFu);
        p_stroke(im, &HQ, 0.5f * g->s, 0x80FFFFFFu);
        rline(im, g, -1.1f, -1.0f, -0.35f, -1.5f, 1.3f, 0xB0FFFFFFu);
        rline(im, g, -1.45f, -0.1f, -1.4f, 0.45f, 0.9f, 0x80FFFFFFu);
        break; }
    default: break;
    }
}

/* ------------------------------------------------------------------ the head */
void face_front(Img *im, const Geo *g)
{
    const Person *p = g->p;
    uint32_t sk = skin_col(p->skin), hc = hair_color(p);
    Shd sh;
    /* ears */
    for (int s = -1; s <= 1; s += 2) {
        float x, y; relpt(g, (float)s * 0.99f, 0.1f, &x, &y);
        shd_flat(&sh, shade(sk, 0.95f), 0.1f);
        pbegin(&HQ, g); path_ell(&HQ, x, y, g->hw * 0.2f + 0.4f, g->hh * 0.28f, 10);
        shape_(im, &HQ, p_olc(sk), g->olw * 0.85f, &sh);
        shd_flat(&sh, shade(sk, 0.78f), 0);
        pbegin(&HQ, g); path_ell(&HQ, x + (float)s * 0.2f, y, g->hw * 0.07f, g->hh * 0.13f, 6); shape_(im, &HQ, 0, 1, &sh);
    }
    /* the head */
    shd_flat(&sh, sk, 0.14f);
    head_path(&HP, g, 0);
    shape_(im, &HP, p_olc(sk), g->olw, &sh);
    /* cheeks, freckles, chin shade */
    if (p->body == BODY_CHILD || p->body == BODY_TODDLER || p->freckles == 0) {
        float bu = 0.62f;
        rell(im, g, bu * 0.7f + 0.15f, 0.42f, 0.2f, 0.12f, with_alpha(0xFFE8707Au, p->body == BODY_CHILD || p->body == BODY_TODDLER ? 70 : 0), 0, 0);
    }
    float eu[2] = { -0.38f + 0.18f, 0.38f + 0.18f };
    float ev = 0.02f - g->tilt * 0.04f;
    if (p->freckles) {
        static const float fx[6] = { 0.08f, 0.26f, 0.44f, 0.52f, 0.36f, 0.66f }, fy[6] = { 0.34f, 0.4f, 0.32f, 0.44f, 0.5f, 0.38f };
        for (int k = 0; k < 6; k++) rell(im, g, fx[k] + 0.1f, fy[k], 0.05f, 0.04f, with_alpha(shade(sk, 0.62f), 200), 0, 0);
        for (int k = 0; k < 3; k++) rell(im, g, -0.35f - fx[k] * 0.5f + 0.3f, fy[k] + 0.02f, 0.05f, 0.04f, with_alpha(shade(sk, 0.62f), 170), 0, 0);
    }
    /* beard */
    if (p->beard != BEARD_NONE) {
        uint32_t bc = hc;
        float full[] = { -0.97f, 0.12f, -0.92f, 0.7f, -0.55f, 1.1f, 0.0f, 1.2f, 0.55f, 1.1f, 0.92f, 0.7f, 0.97f, 0.12f, 0.8f, 0.5f, 0.45f, 0.5f, 0.0f, 0.55f, -0.45f, 0.5f, -0.8f, 0.5f };
        float goat[] = { -0.34f, 0.78f, 0.34f, 0.78f, 0.3f, 1.12f, 0.0f, 1.24f, -0.3f, 1.12f };
        if (p->beard == BEARD_GOATEE) { shd_flat(&sh, bc, 0.2f); pbegin(&HQ, g); relcr(&HQ, g, goat, 5, 1, 2); shape_(im, &HQ, p_olc(bc), g->olw * 0.8f, &sh); }
        else {
            shd_flat(&sh, with_alpha(bc, p->beard == BEARD_STUBBLE ? 90 : 255), p->beard == BEARD_STUBBLE ? 0 : 0.2f);
            pbegin(&HQ, g); relcr(&HQ, g, full, 12, 1, 2);
            shape_(im, &HQ, p->beard == BEARD_STUBBLE ? 0 : p_olc(bc), g->olw * 0.85f, &sh);
        }
    }
    /* features, nudged toward the way the face looks */
    float fu = 0.18f;
    nose(im, g, fu + 0.14f, 0.36f);
    mouth(im, g, fu + 0.1f, 0.62f);
    eye(im, g, eu[0], ev, 0.9f, p->eyes, p->expr, true, eye_col(p->eyec));
    eye(im, g, eu[1], ev, 1.0f, p->eyes, p->expr, false, eye_col(p->eyec));
    if (p->glasses != GL_SHADES) {
        brow(im, g, eu[0], ev - 0.27f, 0.36f, p->brows, p->expr, true, hc);
        brow(im, g, eu[1], ev - 0.27f, 0.4f, p->brows, p->expr, false, hc);
    }
    if (p->stache != STACHE_NONE) {
        Shd ss; shd_flat(&ss, hc, 0.2f);
        float cx = fu + 0.1f;
        if (p->stache == STACHE_THIN) rline(im, g, cx - 0.4f, 0.5f, cx + 0.4f, 0.5f, 0.7f, shade(hc, 0.9f));
        else if (p->stache == STACHE_THICK) { pbegin(&HQ, g); float d[] = { cx - 0.5f, 0.48f, cx, 0.44f, cx + 0.5f, 0.48f, cx + 0.42f, 0.62f, cx, 0.58f, cx - 0.42f, 0.62f }; relcr(&HQ, g, d, 6, 1, 2); shape_(im, &HQ, p_olc(hc), g->olw * 0.7f, &ss); }
        else { pbegin(&HQ, g); float d[] = { cx - 0.8f, 0.4f, cx - 0.5f, 0.52f, cx, 0.46f, cx + 0.5f, 0.52f, cx + 0.8f, 0.4f, cx + 0.5f, 0.64f, cx, 0.58f, cx - 0.5f, 0.64f }; relcr(&HQ, g, d, 8, 1, 2); shape_(im, &HQ, p_olc(hc), g->olw * 0.7f, &ss); }
    }
    if (p->glasses != GL_NONE) glasses(im, g, eu, ev);
    /* front hair */
    uint32_t hcol = hc;
    switch (p->hair) {
    case HAIR_CROP: case HAIR_PONY: case HAIR_PIGS: case HAIR_BUN: case HAIR_LONG: case HAIR_BRAIDS: hair_cap(im, g, L_CROP, 7, hcol, true, 1.0f); hair_shine(im, g, hcol); break;
    case HAIR_FRINGE: case HAIR_BOB: hair_cap(im, g, L_FRINGE, 7, hcol, true, 1.0f); hair_shine(im, g, hcol); break;
    case HAIR_SIDEPART: hair_cap(im, g, L_SIDE, 7, hcol, true, 1.0f); rline(im, g, -0.4f, -1.22f, -0.38f, -0.88f, 0.6f, with_alpha(shade(hcol, 0.5f), 150)); hair_shine(im, g, hcol); break;
    case HAIR_CENTER: {
        float c[64];
        memcpy(c, OUT, sizeof OUT);
        float tail_[] = { 1.14f, 0.2f, 1.1f, 0.68f, 0.86f, 0.62f, 0.8f, 0.1f, 0.5f, -0.4f, 0.0f, -0.86f, -0.5f, -0.4f, -0.8f, 0.1f, -0.86f, 0.62f, -1.1f, 0.68f, -1.14f, 0.2f };
        memcpy(c + 18, tail_, sizeof tail_);
        Shd sc; shd_flat(&sc, hcol, 0.2f);
        pbegin(&HP, g); relcr(&HP, g, c, 20, 1, 2);
        shape_(im, &HP, p_olc(hcol), g->olw * 0.85f, &sc);
        hair_shine(im, g, hcol);
        break; }
    case HAIR_TUFTS: {
        hair_cap(im, g, L_TUFT, 8, hcol, true, 1.0f);
        Shd st; shd_flat(&st, hcol, 0.2f);
        { float f1[] = { 0.0f, -0.74f, 0.52f, -0.06f, 0.4f, -0.74f }; pbegin(&HQ, g); relpoly(&HQ, g, f1, 3); shape_(im, &HQ, p_olc(hcol), g->olw * 0.8f, &st); }
        for (int s = -1; s <= 1; s += 2) { float f2[] = { (float)s * 0.92f, -0.5f, (float)s * 1.42f, -0.12f, (float)s * 0.98f, 0.04f }; pbegin(&HQ, g); relpoly(&HQ, g, f2, 3); shape_(im, &HQ, p_olc(hcol), g->olw * 0.8f, &st); }
        { float f3[] = { -0.5f, -1.15f, -0.8f, -1.62f, -0.2f, -1.3f }; pbegin(&HQ, g); relpoly(&HQ, g, f3, 3); shape_(im, &HQ, p_olc(hcol), g->olw * 0.8f, &st); }
        hair_shine(im, g, hcol);
        break; }
    case HAIR_SPIKY:
        hair_cap(im, g, L_CROP, 7, hcol, true, 1.0f);
        for (int k = -2; k <= 2; k++) {
            float ux = (float)k * 0.38f, tipv = -1.75f - (float)((k + 2) % 3) * 0.12f;
            float sp[] = { ux - 0.24f, -1.2f, ux + 0.24f, -1.2f, ux + (float)k * 0.1f, tipv };
            Shd st; shd_flat(&st, hcol, 0.2f); pbegin(&HQ, g); relpoly(&HQ, g, sp, 3); shape_(im, &HQ, p_olc(hcol), g->olw * 0.8f, &st);
        }
        break;
    case HAIR_MOHAWK: {
        hair_cap(im, g, L_CROP, 7, hcol, false, 0.38f);
        float m[] = { -0.3f, -1.0f, -0.34f, -1.7f, -0.12f, -1.5f, 0.06f, -1.95f, 0.22f, -1.5f, 0.4f, -1.72f, 0.34f, -1.0f };
        Shd sm_; shd_flat(&sm_, hcol, 0.2f); pbegin(&HQ, g); relpoly(&HQ, g, m, 7);
        shape_(im, &HQ, p_olc(hcol), g->olw * 0.85f, &sm_);
        break; }
    case HAIR_CURLS: {
        hair_cap(im, g, L_FRINGE, 7, hcol, false, 1.0f);
        for (int k = 0; k < 5; k++) { float u = -0.8f + (float)k * 0.4f; rell(im, g, u, -0.52f + 0.06f * (float)(k & 1), 0.26f, 0.18f, hcol, p_olc(hcol), 0.2f); }
        break; }
    case HAIR_AFRO: {
        hair_cap(im, g, L_FRINGE, 7, hcol, false, 1.0f);
        for (int k = 0; k < 6; k++) { float u = -0.85f + (float)k * 0.34f; rell(im, g, u, -0.5f + 0.05f * (float)(k & 1), 0.2f, 0.13f, hcol, p_olc(hcol), 0.2f); }
        break; }
    case HAIR_BUZZ: hair_cap(im, g, L_CROP, 7, hcol, false, 0.55f); break;
    case HAIR_BALD:
        if (p->body == BODY_ELDER) { for (int s = -1; s <= 1; s += 2) rell(im, g, (float)s * 1.0f, -0.2f, 0.22f, 0.42f, hcol, p_olc(hcol), 0.2f); }
        break;
    default: break;
    }
    /* hair bands on tails, pigtails */
    if (p->hair == HAIR_PONY || p->hair == HAIR_PIGS) {
        uint32_t band = pal(p->c3);
        for (int s = (p->hair == HAIR_PONY ? 1 : -1); s <= 1; s += 2) {
            float x, y; relpt(g, -(float)s * 1.0f, -0.6f, &x, &y);
            if (p->hair == HAIR_PIGS) relpt(g, -(float)s * 1.12f, -0.5f, &x, &y);
            Shd sb; shd_flat(&sb, band, 0.15f);
            pbegin(&HQ, g); path_ell(&HQ, x, y, 1.3f, 1.9f, 10); shape_(im, &HQ, p_olc(band), g->olw * 0.8f, &sb);
        }
    }
    hat_draw(im, g);
    if (p->earring) { float x, y; relpt(g, 0.99f, 0.38f, &x, &y); Shd se; shd_flat(&se, 0xFFE8C860u, 0); pbegin(&HQ, g); path_ell(&HQ, x, y, 0.6f, 0.7f, 6); shape_(im, &HQ, 0, 1, &se); }
}

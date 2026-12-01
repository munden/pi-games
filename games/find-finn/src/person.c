#include "person.h"
#include <math.h>
#include <string.h>

#define EYE 0xFF241B24u

void person_finn(Person *p)
{
    memset(p, 0, sizeof *p);
    p->skin = 0xFFF0BE96u; p->hair = 0xFF5A3A22u;
    p->shirt = C_TEAL; p->shirt2 = 0; p->pants = 0xFF2C3E66u; p->shoe = 0xFFF4F4F4u;
    p->scarf = C_YEL; p->hatc = C_ORG; p->hatc2 = C_ORG2; p->hatc3 = C_CREAM;
    p->hat = HAT_BEANIE; p->hair_style = HAIR_SHORT; p->hood = 1; p->face = 1; p->pose = POSE_STAND;
}

static void arm(Img *im, float sx, float sy, float hx, float hy, float s, const Person *p)
{
    p_cap_o(im, sx, sy, hx, hy, 3.5f * s, p->shirt);
    p_ell_o(im, hx, hy, 2.15f * s, 2.15f * s, p->skin);
}

static void prop_draw(Img *im, float hx, float hy, float s, const Person *p)
{
    float f = (float)p->face;
    switch (p->prop) {
    case PROP_BALLOON:
        p_cap(im, hx, hy, hx + f * 1.5f * s, hy - 17 * s, 0.7f * s, 0, 0xFFE8E8E8u);
        p_ell_o(im, hx + f * 1.5f * s, hy - 24 * s, 5.4f * s, 6.4f * s, p->propc);
        p_ell(im, hx + f * 0.2f * s, hy - 26 * s, 1.5f * s, 2.2f * s, 0, 0x99FFFFFFu);
        break;
    case PROP_ICE:
        p_tri_o(im, hx - 2.2f * s, hy - 3 * s, hx + 2.2f * s, hy - 3 * s, hx, hy + 3.5f * s, 0xFFD9A25Au);
        p_ell_o(im, hx, hy - 5.2f * s, 3.4f * s, 3.2f * s, p->propc);
        break;
    case PROP_FLAG: {
        p_cap_o(im, hx, hy + 3 * s, hx, hy - 20 * s, 1.5f * s, 0xFFD8C9A8u);
        float v[8] = { hx, hy - 20 * s, hx + f * 11 * s, hy - 18 * s, hx + f * 9 * s, hy - 14 * s, hx, hy - 12 * s };
        p_poly_o(im, v, 4, p->propc);
        break; }
    case PROP_BAG:
        p_cap(im, hx, hy, hx - f * 1.5f * s, hy + 3 * s, 1.0f * s, 0, p_ol);
        p_rrect_o(im, hx - f * 1.5f * s, hy + 7.5f * s, 7.5f * s, 8.5f * s, 1.8f * s, p->propc);
        break;
    case PROP_POLES:
        p_cap(im, hx, hy, hx + f * 4 * s, hy + 17 * s, 1.2f * s, 1.0f, p_ol);
        p_cap(im, hx, hy, hx + f * 4 * s, hy + 17 * s, 1.2f * s, 0, 0xFFC9CED6u);
        break;
    default: break;
    }
}

static void hat_draw(Img *im, float x, float y, float s, const Person *p)
{
    float f = (float)p->face;
    switch (p->hat) {
    case HAT_BEANIE:
        p_ell_o(im, x, y - 42.0f * s, 7.2f * s, 5.7f * s, p->hatc);
        for (int k = -1; k <= 1; k++) p_cap(im, x + k * 2.5f * s, y - 46.6f * s, x + k * 3.0f * s, y - 41.6f * s, 0.8f * s, 0, shade(p->hatc, 0.82f));
        p_ell(im, x - 2.4f * s, y - 45.2f * s, 2.0f * s, 1.1f * s, 0, with_alpha(0xFFFFFFFFu, 70));
        p_ell_o(im, x, y - 39.4f * s, 14.8f * s * 0.5f, 1.9f * s, p->hatc2);
        p_rrect_o(im, x, y - 39.4f * s, 14.8f * s, 3.4f * s, 1.5f * s, p->hatc2);
        p_ell_o(im, x, y - 48.4f * s, 2.6f * s, 2.6f * s, p->hatc3);
        break;
    case HAT_CAP:
        p_ell_o(im, x, y - 42.0f * s, 6.9f * s, 5.2f * s, p->hatc);
        p_ell_o(im, x + f * 5.6f * s, y - 39.2f * s, 5.2f * s, 1.7f * s, p->hatc2);
        p_ell(im, x, y - 47.0f * s, 1.1f * s, 1.1f * s, 0, p->hatc2);
        break;
    case HAT_TOP:
        p_ell_o(im, x, y - 43.4f * s, 9.4f * s, 2.3f * s, p->hatc);
        p_rrect_o(im, x, y - 50.0f * s, 9.4f * s, 12.0f * s, 1.6f * s, p->hatc);
        p_rrect(im, x, y - 45.6f * s, 9.4f * s, 2.4f * s, 0, 0, p->hatc2);
        break;
    case HAT_SUN:
        p_ell_o(im, x, y - 42.4f * s, 14.5f * s, 4.0f * s, p->hatc);
        p_ell_o(im, x, y - 45.0f * s, 6.4f * s, 4.8f * s, p->hatc);
        p_rrect(im, x, y - 43.0f * s, 12.6f * s, 2.0f * s, 0, 0, p->hatc2);
        break;
    case HAT_CONE: {
        float v[6] = { x - 5.8f * s, y - 41.5f * s, x + 5.8f * s, y - 41.5f * s, x + f * 0.8f * s, y - 58 * s };
        p_poly_o(im, v, 3, p->hatc);
        p_cap(im, x - 3.2f * s, y - 46 * s, x + 3.4f * s, y - 48.6f * s, 1.5f * s, 0, p->hatc2);
        p_ell_o(im, x + f * 0.8f * s, y - 58 * s, 2.2f * s, 2.2f * s, p->hatc3);
        break; }
    case HAT_HELMET:
        p_ell_o(im, x, y - 40.6f * s, 7.8f * s, 7.0f * s, p->hatc);
        p_rrect(im, x + f * 1.4f * s, y - 37.9f * s, 10.4f * s, 3.0f * s, 1.3f * s, 0, p->hatc2);
        p_ell(im, x - 2.5f * s, y - 44.5f * s, 2.6f * s, 1.5f * s, 0, with_alpha(0xFFFFFFFFu, 110));
        break;
    case HAT_CHEF:
        p_ell_o(im, x - 3.8f * s, y - 47.0f * s, 3.9f * s, 3.5f * s, p->hatc);
        p_ell_o(im, x + 3.8f * s, y - 47.0f * s, 3.9f * s, 3.5f * s, p->hatc);
        p_ell_o(im, x, y - 49.4f * s, 4.2f * s, 3.9f * s, p->hatc);
        p_rrect_o(im, x, y - 42.6f * s, 11.6f * s, 4.8f * s, 1.5f * s, p->hatc);
        break;
    case HAT_HARD:
        p_ell_o(im, x, y - 42.2f * s, 7.4f * s, 5.6f * s, p->hatc);
        p_rrect_o(im, x, y - 39.4f * s, 15.6f * s, 2.4f * s, 1.1f * s, p->hatc);
        p_cap(im, x, y - 47.0f * s, x, y - 41.0f * s, 1.6f * s, 0, p->hatc2);
        break;
    case HAT_BERET:
        p_ell_o(im, x - f * 1.0f * s, y - 42.4f * s, 8.6f * s, 3.4f * s, p->hatc);
        p_ell_o(im, x - f * 1.0f * s, y - 45.6f * s, 1.3f * s, 1.3f * s, p->hatc);
        break;
    case HAT_BAND:
        p_cap_o(im, x - 6.2f * s, y - 40.4f * s, x + 6.2f * s, y - 40.4f * s, 2.3f * s, p->hatc);
        p_ell_o(im, x - f * 6.4f * s, y - 40.0f * s, 2.0f * s, 2.4f * s, p->hatc);
        break;
    case HAT_BUBBLE:
        p_ell(im, x, y - 37.8f * s, 9.0f * s, 9.0f * s, 0, 0x30CFE9FFu);
        p_ell(im, x, y - 37.8f * s, 9.0f * s, 9.0f * s, 0.5f, 0x00000000u);
        pg_img_ring(im, x, y - 37.8f * s, 9.0f * s, 1.5f * s, 0xE0D9ECFFu);
        pg_img_ring(im, x, y - 37.8f * s, 9.9f * s, 0.8f * s, p_ol);
        p_ell(im, x - 4.4f * s, y - 42.6f * s, 2.4f * s, 1.2f * s, 0, 0xB0FFFFFFu);
        break;
    default: break;
    }
}

void person_draw(Img *im, float x, float y, float s, const Person *p)
{
    const float f = (float)p->face;
    const float swing = p->pose == POSE_WALK ? sinf(p->ph * PG_TAU) * 3.4f : 0.0f;
    p_ell(im, x, y + 0.6f * s, 8.6f * s, 2.7f * s, 0, 0x55201830u);

    /* skis */
    if (p->skis) {
        p_cap_o(im, x - 14 * s, y + 0.8f * s, x + 17 * s, y + 0.8f * s, 2.0f * s, p->propc ? p->propc : 0xFFD33F3Fu);
        p_cap_o(im, x + 16 * s, y + 0.8f * s, x + 19 * s, y - 0.8f * s, 2.0f * s, p->propc ? p->propc : 0xFFD33F3Fu);
    }
    /* legs and shoes */
    float lx = x - 3.1f * s, rx = x + 3.1f * s, ly0 = y - 13.5f * s, fy = y - 1.8f * s;
    float flx = lx + swing * s, frx = rx - swing * s;
    if (p->shorts) {
        p_cap_o(im, lx, ly0, flx, fy, 3.3f * s, p->skin);
        p_cap_o(im, rx, ly0, frx, fy, 3.3f * s, p->skin);
        p_cap(im, lx, ly0, lx + (flx - lx) * 0.3f, ly0 + (fy - ly0) * 0.3f, 4.4f * s, 0, p->pants);
        p_cap(im, rx, ly0, rx + (frx - rx) * 0.3f, ly0 + (fy - ly0) * 0.3f, 4.4f * s, 0, p->pants);
    } else {
        p_cap_o(im, lx, ly0, flx, fy, 3.9f * s, p->pants);
        p_cap_o(im, rx, ly0, frx, fy, 3.9f * s, p->pants);
    }
    if (!p->skis) {
        p_ell_o(im, flx + f * 1.3f * s, y - 1.5f * s, 3.9f * s, 2.3f * s, p->shoe);
        p_ell_o(im, frx + f * 1.3f * s, y - 1.5f * s, 3.9f * s, 2.3f * s, p->shoe);
    }
    /* backpack, hood */
    if (p->pack) p_rrect_o(im, x - f * 7.4f * s, y - 24.0f * s, 6.4f * s, 12.5f * s, 2.4f * s, p->propc ? shade(p->propc, 0.9f) : 0xFF7A4A28u);
    if (p->hood) p_ell_o(im, x, y - 30.2f * s, 8.2f * s, 4.4f * s, shade(p->shirt, 0.82f));
    /* torso */
    p_rrect_o(im, x, y - 23.0f * s, 14.4f * s, 17.0f * s, 5.4f * s, p->shirt);
    if (p->pattern == 1) {
        for (int k = -2; k <= 2; k++) p_cap(im, x - 4.6f * s, y - 23.0f * s + k * 3.4f * s, x + 4.6f * s, y - 23.0f * s + k * 3.4f * s, 1.7f * s, 0, p->shirt2);
    } else if (p->pattern == 2) {
        for (int k = 0; k < 6; k++) p_ell(im, x + ((k % 3) - 1) * 4.0f * s, y - 26.5f * s + (k / 3) * 6.6f * s + ((k % 3) & 1) * 1.6f * s, 1.25f * s, 1.25f * s, 0, p->shirt2);
    } else if (p->pattern == 3) {
        p_cap(im, x - 3.4f * s, y - 29.0f * s, x - 3.4f * s, y - 17.0f * s, 1.7f * s, 0, p->shirt2);
        p_cap(im, x + 3.4f * s, y - 29.0f * s, x + 3.4f * s, y - 17.0f * s, 1.7f * s, 0, p->shirt2);
    } else if (p->pattern == 4) {
        p_ell(im, x + f * 1.5f * s, y - 23.5f * s, 3.0f * s, 3.0f * s, 0, p->shirt2);
    }
    if (p->hood) {
        p_rrect_o(im, x, y - 18.6f * s, 8.4f * s, 4.2f * s, 1.6f * s, shade(p->shirt, 0.82f));
        p_cap(im, x - 1.9f * s, y - 29.0f * s, x - 2.1f * s, y - 23.5f * s, 0.9f * s, 0, C_CREAM);
        p_cap(im, x + 1.9f * s, y - 29.0f * s, x + 2.1f * s, y - 23.5f * s, 0.9f * s, 0, C_CREAM);
    }
    /* arms */
    float sxl = x - 7.4f * s, sxr = x + 7.4f * s, sy = y - 29.3f * s;
    float lhx = sxl - 1.4f * s - swing * 0.4f * s, lhy = y - 16.0f * s, rhx = sxr + 1.4f * s + swing * 0.4f * s, rhy = y - 16.0f * s;
    switch (p->pose) {
    case POSE_WAVE: rhx = x + f * 10.0f * s; rhy = y - 46.0f * s; if (f < 0) { lhx = rhx; lhy = rhy; rhx = sxr + 1.4f * s; rhy = y - 16.0f * s; } else { } break;
    case POSE_UP: lhx = x - 10.0f * s; lhy = y - 46.0f * s; rhx = x + 10.0f * s; rhy = y - 46.0f * s; break;
    case POSE_HOLD: if (f > 0) { rhx = x + 9.6f * s; rhy = y - 26.0f * s; } else { lhx = x - 9.6f * s; lhy = y - 26.0f * s; } break;
    case POSE_POINT: if (f > 0) { rhx = x + 15.0f * s; rhy = y - 33.5f * s; } else { lhx = x - 15.0f * s; lhy = y - 33.5f * s; } break;
    default: break;
    }
    arm(im, sxl, sy, lhx, lhy, s, p);
    arm(im, sxr, sy, rhx, rhy, s, p);
    if (p->prop) {
        bool right = (p->pose == POSE_HOLD || p->pose == POSE_POINT) ? f > 0 : f > 0;
        float hx = right ? rhx : lhx, hy = right ? rhy : lhy;
        if (p->pose != POSE_HOLD) { hx = right ? rhx : lhx; hy = right ? rhy : lhy; }
        prop_draw(im, hx, hy, s, p);
    }
    /* scarf */
    if (p->scarf) {
        p_cap_o(im, x + f * 3.4f * s, y - 29.0f * s, x + f * 4.4f * s, y - 20.0f * s, 3.4f * s, p->scarf);
        p_cap(im, x + f * 4.3f * s, y - 22.6f * s, x + f * 4.4f * s, y - 21.2f * s, 3.4f * s, 0, shade(p->scarf, 0.8f));
        p_rrect_o(im, x, y - 30.8f * s, 12.8f * s, 4.4f * s, 2.0f * s, p->scarf);
        p_cap(im, x - 4.2f * s, y - 30.8f * s, x - 3.8f * s, y - 30.8f * s, 1.0f * s, 0, shade(p->scarf, 0.85f));
    }
    /* head */
    const float hy = y - 37.8f * s;
    if (p->hair_style == HAIR_LONG) p_ell_o(im, x, y - 36.0f * s, 7.5f * s, 8.2f * s, p->hair);
    if (p->hair_style == HAIR_PONY) { p_ell_o(im, x - f * 7.4f * s, y - 36.0f * s, 2.6f * s, 4.2f * s, p->hair); }
    p_ell_o(im, x, hy, 6.4f * s, 6.6f * s, p->skin);
    if (p->hair_style == HAIR_CURLY) {
        for (int k = 0; k < 7; k++) {
            float a = -PG_PI + PG_PI * ((float)k + 0.5f) / 7.0f;
            p_ell_o(im, x + cosf(a) * 6.0f * s, hy + sinf(a) * 6.2f * s, 2.9f * s, 2.9f * s, p->hair);
        }
    }
    if (p->hair_style == HAIR_SPIKY) {
        for (int k = -2; k <= 2; k++) p_tri_o(im, x + k * 2.9f * s - 2.2f * s, hy - 4.5f * s, x + k * 2.9f * s + 2.2f * s, hy - 4.5f * s, x + k * 3.3f * s, hy - 10.8f * s + (float)(k * k) * 0.5f * s, p->hair);
    }
    if (p->hair_style != HAIR_BALD) p_ell_o(im, x, y - 41.8f * s, 6.9f * s, 4.0f * s, p->hair);
    /* face */
    const float ey = y - 35.4f * s, ex = f * 0.9f * s;
    p_ell(im, x + f * 1.9f * s, y - 34.4f * s, 1.0f * s, 0.9f * s, 0, shade(p->skin, 0.82f));
    p_ell(im, x + ex - 2.3f * s, ey, 0.95f * s, 1.05f * s, 0, EYE);
    p_ell(im, x + ex + 2.3f * s, ey, 0.95f * s, 1.05f * s, 0, EYE);
    if (p->beard) {
        p_ell_o(im, x, y - 32.0f * s, 5.4f * s, 3.8f * s, p->hair);
        p_ell(im, x + f * 0.6f * s, y - 33.2f * s, 1.5f * s, 0.7f * s, 0, 0xFFB86060u);
    } else {
        p_cap(im, x + f * 0.6f * s - 1.3f * s, y - 32.6f * s, x + f * 0.6f * s + 1.3f * s, y - 32.4f * s, 0.9f * s, 0, 0xFF9A4040u);
    }
    if (p->glasses) {
        pg_img_ring(im, x + ex - 2.4f * s, ey, 2.2f * s, 0.9f * s, EYE);
        pg_img_ring(im, x + ex + 2.4f * s, ey, 2.2f * s, 0.9f * s, EYE);
        p_cap(im, x + ex - 0.3f * s, ey, x + ex + 0.3f * s, ey, 0.8f * s, 0, EYE);
    }
    if (p->sunglasses) p_rrect(im, x + ex, ey, 11.2f * s, 3.2f * s, 1.4f * s, 0, 0xFF1A1620u);
    hat_draw(im, x, y, s, p);
}

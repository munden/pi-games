/* menu_map_art.c - procedural art of the tour map: the backdrop of each region, the landmark pictogram of each of the fifteen locations
 * and the outline of a location's road.  Everything is drawn with the gx_* kit (no assets); polygons are convex fans.  Nothing here flashes:
 * the only motion is a slow drift of waves, smoke and the northern lights (well below 3 Hz). */
#include "flow.h"

#include <math.h>
#include <string.h>

#define PI_F 3.14159265f

/* ---------------------------------------------------------------------------------------------- region backdrops */
void mapart_region_backdrop(SDL_Renderer *r, int region, float x, float y, float w, float h, float t, float dim)
{
    if (region == 0) {                              /* SUNWARD COAST: warm sky, sun, sea, sand */
        gx_rect_grad(r, x, y, w, h * 0.55f, GXC(255, 150, 70), GXC(255, 214, 130));
        gx_circle(r, x + w * 0.72f, y + h * 0.40f, 34, GXC(255, 250, 200), GXC(255, 200, 90));
        gx_glow(r, x + w * 0.72f, y + h * 0.40f, 90, GXA(255, 190, 90, 60));
        gx_rect_grad(r, x, y + h * 0.55f, w, h * 0.45f, GXC(24, 150, 190), GXC(10, 70, 130));
        for (int i = 0; i < 9; i++) {
            float yy = y + h * 0.58f + (float)i * h * 0.045f, ph = t * 0.45f + (float)i * 1.9f;
            for (int k = 0; k < 4; k++) {
                float xx = x + 14 + (float)k * (w / 4.0f) + sinf(ph) * 8.0f + (float)(i % 2) * 20.0f;
                gx_line(r, xx, yy, xx + 26, yy, 2.0f, GXA(220, 245, 255, 70));
            }
        }
        float sand[] = { x, y + h * 0.80f, x + w * 0.55f, y + h * 0.70f, x + w, y + h * 0.86f, x + w, y + h, x, y + h };
        gx_poly(r, sand, 5, GXC(214, 170, 100));
        float hills[] = { x, y + h * 0.58f, x + w * 0.30f, y + h * 0.46f, x + w * 0.62f, y + h * 0.58f, x + w * 0.62f, y + h * 0.60f, x, y + h * 0.60f };
        gx_poly(r, hills, 5, GXC(188, 96, 60));
    } else if (region == 1) {                       /* IRON BASIN: dusk city and industry */
        gx_rect_grad(r, x, y, w, h * 0.7f, GXC(40, 34, 96), GXC(214, 100, 110));
        gx_glow(r, x + w * 0.5f, y + h * 0.62f, 130, GXA(255, 150, 90, 46));
        gx_rect_grad(r, x, y + h * 0.7f, w, h * 0.3f, GXC(30, 30, 62), GXC(14, 14, 34));
        for (int i = 0; i < 14; i++) {
            float bw = 16 + (float)((i * 7) % 4) * 5, bh = 40 + (float)((i * 13) % 6) * 14;
            float bx = x + 6 + (float)i * (w - 20) / 14.0f, by = y + h * 0.78f - bh;
            gx_rect_grad(r, bx, by, bw, bh + 10, GXC(54, 58, 104), GXC(28, 30, 66));
            for (int k = 0; k < 4; k++) if (((i + k) % 3) != 0) gx_rect(r, bx + 3 + (float)(k % 2) * 7, by + 6 + (float)(k / 2) * 12, 3, 4, GXC(255, 214, 120));
        }
        /* two stacks with slow smoke */
        for (int s = 0; s < 2; s++) {
            float sx = x + w * (0.22f + 0.5f * (float)s), sy = y + h * 0.78f - 74;
            gx_rect_grad(r, sx, sy, 10, 80, GXC(120, 70, 70), GXC(70, 40, 50));
            for (int k = 0; k < 4; k++) {
                float ph = fmodf(t * 0.12f + (float)k * 0.25f + (float)s * 0.4f, 1.0f);
                gx_circle(r, sx + 5 + ph * 26, sy - ph * 60, 8 + ph * 12, GXA(200, 190, 200, (uint8_t)(70 * (1.0f - ph))), GXA(160, 150, 170, 0));
            }
        }
    } else {                                        /* FROST AND WILD: ice, peaks and soft aurora */
        gx_rect_grad(r, x, y, w, h * 0.75f, GXC(8, 22, 70), GXC(70, 150, 190));
        for (int i = 0; i < 3; i++) {
            float ph = t * 0.15f + (float)i * 2.1f, yy = y + h * (0.12f + 0.10f * (float)i) + sinf(ph) * 10.0f;
            gx_add_rect(r, x, yy, w, 26, GXA(40, 220, 160, 38), GXA(120, 120, 255, 30));
        }
        for (int i = 0; i < 18; i++) gx_rect(r, x + (float)((i * 53) % (int)w), y + (float)((i * 29) % (int)(h * 0.4f)), 2, 2, GXA(255, 255, 255, 170));
        float far_[] = { x, y + h * 0.70f, x + w * 0.22f, y + h * 0.38f, x + w * 0.46f, y + h * 0.70f };
        gx_poly(r, far_, 3, GXC(70, 100, 150));
        float far2[] = { x + w * 0.40f, y + h * 0.70f, x + w * 0.70f, y + h * 0.30f, x + w, y + h * 0.70f };
        gx_poly(r, far2, 3, GXC(84, 118, 170));
        float cap[] = { x + w * 0.70f - 18, y + h * 0.30f + 36, x + w * 0.70f, y + h * 0.30f, x + w * 0.70f + 18, y + h * 0.30f + 36 };
        gx_poly(r, cap, 3, GXC(240, 248, 255));
        float cap1[] = { x + w * 0.22f - 14, y + h * 0.38f + 28, x + w * 0.22f, y + h * 0.38f, x + w * 0.22f + 14, y + h * 0.38f + 28 };
        gx_poly(r, cap1, 3, GXC(240, 248, 255));
        gx_rect_grad(r, x, y + h * 0.70f, w, h * 0.30f, GXC(210, 232, 250), GXC(120, 160, 205));
        /* a red mesa and a dark cone hint at the wild side */
        float mesa[] = { x + w * 0.04f, y + h * 0.86f, x + w * 0.08f, y + h * 0.74f, x + w * 0.20f, y + h * 0.74f, x + w * 0.26f, y + h * 0.86f };
        gx_poly(r, mesa, 4, GXC(170, 70, 50));
    }
    if (dim > 0) gx_rect(r, x, y, w, h, GXA(4, 6, 20, (uint8_t)(dim * 255)));
}

/* ---------------------------------------------------------------------------------------------- pictograms (unit box -1..1) */
static SDL_Renderer *PR;
static float PX, PY, PK;
static int PLIT;
/* a unit-box polygon (convex) and rectangle, tinted by the lit flag (locked places are drawn in steel grey) */
static PG_Color tone(PG_Color c) { if (PLIT) return c; int g = (c.r + c.g + c.b) / 3; return GXC(g * 0.55f + 28, g * 0.55f + 30, g * 0.6f + 40); }
static void upoly(const float *u, int n, PG_Color c)
{
    float v[32];
    for (int i = 0; i < n && i < 16; i++) { v[2 * i] = PX + u[2 * i] * PK; v[2 * i + 1] = PY + u[2 * i + 1] * PK; }
    gx_poly(PR, v, n, tone(c));
}
static void urect(float x, float y, float w, float h, PG_Color top, PG_Color bot)
{
    gx_rect_grad(PR, PX + x * PK, PY + y * PK, w * PK, h * PK, tone(top), tone(bot));
}
static void uline(float x0, float y0, float x1, float y1, float th, PG_Color c)
{
    gx_line(PR, PX + x0 * PK, PY + y0 * PK, PX + x1 * PK, PY + y1 * PK, th * PK, tone(c));
}
static void udisc(float x, float y, float rad, PG_Color a, PG_Color b)
{
    gx_circle(PR, PX + x * PK, PY + y * PK, rad * PK, tone(a), tone(b));
}

void mapart_pictogram(SDL_Renderer *r, int loc, float cx, float cy, float size, float t, int lit)
{
    PR = r; PX = cx; PY = cy; PK = size * 0.5f; PLIT = lit;
    const PG_Color WH = GXC(255, 255, 255), RED = GXC(236, 70, 70), YEL = GXC(255, 214, 80), SKY = GXC(120, 200, 255), DK = GXC(40, 50, 100);
    switch (loc) {
    case 0: {   /* GULL HEAD: a lighthouse on a headland */
        float cliff[] = { -1, 0.55f, -0.5f, 0.2f, 0.7f, 0.2f, 1, 0.55f, 1, 1, -1, 1 };
        upoly(cliff, 6, GXC(150, 120, 90));
        float tower[] = { -0.2f, -0.35f, 0.2f, -0.35f, 0.3f, 0.22f, -0.3f, 0.22f };
        upoly(tower, 4, WH);
        urect(-0.26f, -0.08f, 0.52f, 0.14f, RED, RED);
        urect(-0.2f, -0.55f, 0.4f, 0.2f, DK, DK);
        float roof[] = { -0.26f, -0.55f, 0, -0.78f, 0.26f, -0.55f };
        upoly(roof, 3, RED);
        urect(-0.12f, -0.5f, 0.24f, 0.1f, YEL, YEL);
        float beam[] = { 0.2f, -0.46f, 0.95f, -0.7f, 0.95f, -0.2f };
        if (lit) gx_poly(r, (float[]){ cx + 0.2f * PK, cy - 0.46f * PK, cx + 0.95f * PK, cy - 0.7f * PK, cx + 0.95f * PK, cy - 0.2f * PK }, 3, GXA(255, 240, 160, 90));
        (void)beam;
        break;
    }
    case 1: {   /* TERRACOTTA HILLS: rounded red hills and a sun */
        udisc(0.45f, -0.5f, 0.28f, YEL, GXC(255, 170, 60));
        float h1[] = { -1, 0.9f, -0.7f, 0.1f, -0.3f, -0.15f, 0.1f, 0.1f, 0.4f, 0.9f };
        upoly(h1, 5, GXC(196, 92, 56));
        float h2[] = { -0.1f, 0.9f, 0.3f, 0.2f, 0.65f, 0.0f, 1, 0.3f, 1, 0.9f };
        upoly(h2, 5, GXC(226, 130, 70));
        uline(-0.7f, 0.45f, -0.2f, 0.35f, 0.07f, GXC(130, 60, 40));
        uline(0.3f, 0.6f, 0.8f, 0.5f, 0.07f, GXC(150, 70, 40));
        break;
    }
    case 2: {   /* MARINA MILE: a sailboat */
        float sea[] = { -1, 0.45f, 1, 0.45f, 1, 0.95f, -1, 0.95f };
        upoly(sea, 4, GXC(30, 150, 200));
        float hull[] = { -0.7f, 0.25f, 0.7f, 0.25f, 0.45f, 0.58f, -0.45f, 0.58f };
        upoly(hull, 4, GXC(240, 240, 250));
        uline(0.0f, 0.25f, 0.0f, -0.85f, 0.07f, GXC(110, 80, 60));
        float s1[] = { 0.06f, -0.85f, 0.06f, 0.15f, 0.7f, 0.15f };
        upoly(s1, 3, WH);
        float s2[] = { -0.06f, -0.6f, -0.06f, 0.15f, -0.55f, 0.15f };
        upoly(s2, 3, RED);
        break;
    }
    case 3: {   /* QUARRY RUN: stepped pit walls and a crane */
        float pit[] = { -1, -0.2f, -0.55f, -0.2f, -0.55f, 0.1f, -0.2f, 0.1f, -0.2f, 0.4f, 0.2f, 0.4f, 0.2f, 0.7f, 1, 0.7f, 1, 1, -1, 1 };
        (void)pit;
        float a[] = { -1, -0.1f, -0.45f, -0.1f, -0.45f, 1, -1, 1 };
        upoly(a, 4, GXC(170, 150, 120));
        float b[] = { -0.45f, 0.2f, 0.0f, 0.2f, 0.0f, 1, -0.45f, 1 };
        upoly(b, 4, GXC(140, 120, 96));
        float c[] = { 0.0f, 0.5f, 0.45f, 0.5f, 0.45f, 1, 0.0f, 1 };
        upoly(c, 4, GXC(112, 96, 80));
        urect(0.45f, 0.78f, 0.55f, 0.22f, GXC(86, 74, 64), GXC(66, 56, 50));
        uline(0.55f, 0.5f, 0.55f, -0.7f, 0.09f, YEL);
        uline(0.55f, -0.7f, -0.35f, -0.35f, 0.08f, YEL);
        uline(-0.35f, -0.35f, -0.35f, 0.0f, 0.04f, GXC(60, 60, 70));
        urect(-0.46f, 0.0f, 0.22f, 0.18f, GXC(255, 150, 50), GXC(220, 100, 30));
        break;
    }
    case 4: {   /* OLD CANAL TOWN: a stone arch bridge over water */
        float water[] = { -1, 0.35f, 1, 0.35f, 1, 1, -1, 1 };
        upoly(water, 4, GXC(40, 120, 170));
        float deck[] = { -1, -0.05f, 1, -0.05f, 1, 0.35f, -1, 0.35f };
        upoly(deck, 4, GXC(176, 120, 90));
        udisc(0.0f, 0.38f, 0.5f, GXC(40, 120, 170), GXC(24, 80, 130));
        urect(-1, -0.18f, 2, 0.13f, GXC(220, 190, 150), GXC(190, 150, 110));
        float hse[] = { -0.85f, -0.18f, -0.85f, -0.62f, -0.55f, -0.8f, -0.25f, -0.62f, -0.25f, -0.18f };
        upoly(hse, 5, GXC(240, 200, 120));
        urect(-0.7f, -0.5f, 0.15f, 0.15f, DK, DK);
        float hse2[] = { 0.25f, -0.18f, 0.25f, -0.5f, 0.55f, -0.5f, 0.55f, -0.18f };
        upoly(hse2, 4, GXC(210, 110, 90));
        break;
    }
    case 5: {   /* SKYLINE LOOP: towers */
        urect(-0.95f, -0.2f, 0.4f, 1.2f, GXC(70, 90, 190), GXC(30, 40, 110));
        urect(-0.5f, -0.75f, 0.5f, 1.75f, GXC(100, 120, 230), GXC(40, 52, 130));
        urect(0.05f, -0.4f, 0.4f, 1.4f, GXC(80, 100, 200), GXC(34, 44, 120));
        urect(0.5f, 0.1f, 0.45f, 0.9f, GXC(66, 84, 176), GXC(28, 36, 100));
        uline(-0.25f, -0.75f, -0.25f, -1.0f, 0.05f, WH);
        for (int i = 0; i < 6; i++) urect(-0.4f + (float)(i % 2) * 0.25f, -0.55f + (float)(i / 2) * 0.35f, 0.12f, 0.12f, YEL, YEL);
        break;
    }
    case 6: {   /* STACK INTERCHANGE: crossing ramps */
        float r1[] = { -1, 0.55f, -1, 0.25f, 1, 0.25f, 1, 0.55f };
        upoly(r1, 4, GXC(90, 98, 130));
        float r2[] = { -0.55f, -1, -0.25f, -1, 0.55f, 1, 0.25f, 1 };
        upoly(r2, 4, GXC(120, 128, 164));
        uline(-0.95f, 0.4f, 0.95f, 0.4f, 0.04f, YEL);
        uline(-0.4f, -0.95f, 0.4f, 0.95f, 0.04f, YEL);
        urect(-0.12f, 0.55f, 0.24f, 0.45f, GXC(70, 76, 108), GXC(50, 56, 84));
        break;
    }
    case 7: {   /* REFINERY MILE: a tank, a stack and a flame */
        urect(-0.95f, 0.0f, 0.95f, 1.0f, GXC(190, 196, 215), GXC(110, 118, 150));
        float dome[] = { -0.95f, 0.0f, -0.75f, -0.2f, -0.2f, -0.2f, 0.0f, 0.0f };
        upoly(dome, 4, GXC(220, 226, 240));
        urect(0.35f, -0.55f, 0.28f, 1.55f, GXC(160, 90, 80), GXC(100, 56, 60));
        urect(0.35f, -0.4f, 0.28f, 0.14f, WH, WH);
        float fl[] = { 0.49f, -1.0f, 0.68f, -0.6f, 0.49f, -0.52f, 0.30f, -0.6f };
        float wob = 0.06f * sinf(t * 3.0f);
        fl[0] += wob;
        upoly(fl, 4, GXC(255, 150, 50));
        float fl2[] = { 0.49f, -0.8f, 0.58f, -0.6f, 0.49f, -0.54f, 0.4f, -0.6f };
        upoly(fl2, 4, YEL);
        break;
    }
    case 8: {   /* AIRFIELD RUN: a runway and a plane */
        float rw[] = { -1, 0.75f, 1, 0.75f, 1, 1, -1, 1 };
        upoly(rw, 4, GXC(70, 76, 96));
        for (int i = 0; i < 4; i++) urect(-0.85f + (float)i * 0.5f, 0.84f, 0.3f, 0.06f, WH, WH);
        float body[] = { -0.7f, 0.1f, 0.7f, -0.12f, 0.9f, -0.04f, 0.7f, 0.06f, -0.7f, 0.2f };
        upoly(body, 5, WH);
        float wing[] = { -0.1f, 0.05f, 0.3f, -0.62f, 0.5f, -0.62f, 0.3f, 0.02f };
        upoly(wing, 4, GXC(210, 220, 240));
        float wing2[] = { -0.1f, 0.12f, 0.35f, 0.62f, 0.55f, 0.62f, 0.3f, 0.08f };
        upoly(wing2, 4, GXC(180, 192, 220));
        float tail[] = { -0.7f, 0.1f, -0.9f, -0.35f, -0.65f, -0.3f, -0.45f, 0.1f };
        upoly(tail, 4, RED);
        break;
    }
    case 9: {   /* SILO PLAINS: grain silos on open fields */
        urect(-1, 0.5f, 2, 0.5f, GXC(214, 190, 90), GXC(170, 140, 60));
        for (int i = 0; i < 2; i++) {
            float sx = -0.55f + (float)i * 0.8f, sh = i ? 0.9f : 1.15f;
            urect(sx - 0.28f, 0.7f - sh, 0.56f, sh, GXC(220, 226, 240), GXC(130, 140, 170));
            float cap[] = { sx - 0.3f, 0.7f - sh, sx, 0.7f - sh - 0.3f, sx + 0.3f, 0.7f - sh };
            upoly(cap, 3, RED);
            uline(sx - 0.28f, 0.05f - (sh - 1.0f), sx + 0.28f, 0.05f - (sh - 1.0f), 0.04f, GXC(110, 120, 150));
        }
        break;
    }
    case 10: {  /* GLACIER PASS: an ice peak with a notch */
        float p1[] = { -1, 1, -0.35f, -0.8f, 0.2f, 1 };
        upoly(p1, 3, GXC(150, 200, 240));
        float p2[] = { -0.1f, 1, 0.5f, -0.35f, 1, 1 };
        upoly(p2, 3, GXC(110, 160, 220));
        float cap[] = { -0.5f, -0.4f, -0.35f, -0.8f, -0.2f, -0.4f };
        upoly(cap, 3, WH);
        float cap2[] = { 0.35f, 0.05f, 0.5f, -0.35f, 0.65f, 0.05f };
        upoly(cap2, 3, WH);
        uline(-0.9f, 0.85f, 0.9f, 0.85f, 0.06f, SKY);
        break;
    }
    case 11: {  /* FJORD SHELF: cliffs either side of a water inlet */
        float l[] = { -1, -0.8f, -0.35f, -0.4f, -0.5f, 1, -1, 1 };
        upoly(l, 4, GXC(96, 112, 140));
        float rr[] = { 1, -0.6f, 0.4f, -0.2f, 0.55f, 1, 1, 1 };
        upoly(rr, 4, GXC(120, 140, 170));
        float wat[] = { -0.35f, -0.4f, 0.4f, -0.2f, 0.55f, 1, -0.5f, 1 };
        upoly(wat, 4, GXC(40, 130, 190));
        for (int i = 0; i < 3; i++) uline(-0.3f + (float)i * 0.04f, 0.1f + (float)i * 0.25f, 0.3f + (float)i * 0.04f, 0.15f + (float)i * 0.25f, 0.05f, GXA(220, 245, 255, 255));
        break;
    }
    case 12: {  /* REDROCK CANYON: flat-topped mesas */
        float m1[] = { -1, 1, -0.9f, -0.2f, -0.35f, -0.2f, -0.2f, 1 };
        upoly(m1, 4, GXC(196, 80, 50));
        float m2[] = { -0.1f, 1, 0.0f, -0.65f, 0.7f, -0.65f, 0.85f, 1 };
        upoly(m2, 4, GXC(226, 110, 64));
        float m3[] = { 0.7f, 1, 0.75f, 0.1f, 1, 0.1f, 1, 1 };
        upoly(m3, 4, GXC(170, 70, 46));
        uline(-0.85f, 0.1f, -0.3f, 0.1f, 0.06f, GXC(140, 56, 40));
        uline(0.05f, -0.2f, 0.75f, -0.2f, 0.06f, GXC(170, 76, 48));
        uline(0.05f, 0.35f, 0.8f, 0.35f, 0.06f, GXC(170, 76, 48));
        break;
    }
    case 13: {  /* RAINFOREST SPUR: a broad tree */
        urect(-0.1f, 0.1f, 0.2f, 0.9f, GXC(130, 90, 56), GXC(90, 60, 40));
        udisc(-0.4f, -0.1f, 0.5f, GXC(60, 190, 90), GXC(26, 120, 60));
        udisc(0.4f, -0.1f, 0.5f, GXC(50, 170, 80), GXC(22, 110, 56));
        udisc(0.0f, -0.5f, 0.55f, GXC(80, 214, 110), GXC(34, 140, 70));
        udisc(0.55f, 0.55f, 0.18f, GXC(255, 90, 120), GXC(210, 40, 80));
        break;
    }
    default: {  /* CINDER RIM: a volcano with glowing crater */
        float cone[] = { -1, 1, -0.3f, -0.45f, 0.3f, -0.45f, 1, 1 };
        upoly(cone, 4, GXC(96, 70, 70));
        float side[] = { 0.3f, -0.45f, 1, 1, 0.2f, 1 };
        upoly(side, 3, GXC(66, 48, 52));
        float cr[] = { -0.3f, -0.45f, 0.3f, -0.45f, 0.2f, -0.3f, -0.2f, -0.3f };
        upoly(cr, 4, GXC(255, 130, 40));
        if (lit) gx_glow(r, cx, cy - 0.5f * PK, 0.8f * PK, GXA(255, 130, 40, (uint8_t)(50 + 20 * sinf(t * 1.4f))));
        for (int i = 0; i < 3; i++) {
            float ph = fmodf(t * 0.2f + (float)i * 0.33f, 1.0f);
            if (lit) gx_circle(r, cx + (0.1f + 0.2f * (float)i) * PK, cy + (-0.55f - ph * 0.4f) * PK, (0.1f + ph * 0.15f) * PK, GXA(120, 110, 120, (uint8_t)(110 * (1.0f - ph))), GXA(90, 80, 90, 0));
        }
        break;
    }
    }
}

/* ---------------------------------------------------------------------------------------------- the outline of a location's road */
#define SHAPE_PTS 96
static float SHP[BR_NLOC][SHAPE_PTS * 2];
static int SHP_N[BR_NLOC] = { 0 }, SHP_TRIED[BR_NLOC] = { 0 };

void mapart_route_shape(SDL_Renderer *r, int loc, float x, float y, float w, float h, PG_Color col, float thick)
{
    if (loc < 0 || loc >= BR_NLOC) return;
    if (!SHP_TRIED[loc]) { SHP_TRIED[loc] = 1; SHP_N[loc] = br_loc_built(loc) ? br_loc_map(loc, SHP[loc], SHAPE_PTS) : 0; }
    float pts[SHAPE_PTS * 2];
    int n = SHP_N[loc];
    if (n >= 3) {
        float mnx = 1e9f, mny = 1e9f, mxx = -1e9f, mxy = -1e9f;
        for (int i = 0; i < n; i++) { float px = SHP[loc][2 * i], py = SHP[loc][2 * i + 1]; if (px < mnx) mnx = px; if (px > mxx) mxx = px; if (py < mny) mny = py; if (py > mxy) mxy = py; }
        float sw = mxx - mnx, sh = mxy - mny;
        if (sw < 1.0f) sw = 1.0f;
        if (sh < 1.0f) sh = 1.0f;
        float sc = fminf(w / sw, h / sh);
        float ox = x + (w - sw * sc) * 0.5f, oy = y + (h - sh * sc) * 0.5f;
        for (int i = 0; i < n; i++) { pts[2 * i] = ox + (SHP[loc][2 * i] - mnx) * sc; pts[2 * i + 1] = oy + (mxy - SHP[loc][2 * i + 1]) * sc; }   /* north is up */
    } else {
        /* not built yet: a dotted generic loop (no road to show) */
        n = 40;
        for (int i = 0; i < n; i++) {
            float a = (float)i / (float)n * 2.0f * PI_F;
            pts[2 * i] = x + w * 0.5f + cosf(a) * w * 0.42f * (1.0f + 0.2f * sinf(a * 3.0f + (float)loc));
            pts[2 * i + 1] = y + h * 0.5f + sinf(a) * h * 0.38f;
        }
        for (int i = 0; i < n; i += 2) gx_circle(r, pts[2 * i], pts[2 * i + 1], thick * 0.8f, col, col);
        return;
    }
    gx_ring(r, pts[0], pts[1], thick * 2.2f, thick * 0.8f, GXA(col.r, col.g, col.b, 200));   /* the start */
    for (int i = 0; i + 1 < n; i++) gx_line(r, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], thick, col);
}

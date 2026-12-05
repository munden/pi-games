/* art_dmg.c - the damage overlay drawn over a wrecked vehicle (alpha on the same UVs as the paint sheet).
 * Directional, not speckle: long scrapes along the body (bright bare metal over a soft dark shadow), crumples that are a dark
 * torn core with creases running with the body and a pale lip, a few big soft soot smudges, rare chips, and star cracks on glass.
 * Layout-agnostic: it only uses the island rectangles.  Init only.
 */
#include "art.h"
#include "art_priv.h"

static inline float fr(uint32_t *s) { return art_hf((*s)++); }

PG_Image *art_veh_damage_overlay(const ALayout *L)
{
    PG_Image *im = pg_img_new(L->w, L->h, 0x00000000u);
    ARect rs[5] = { L->side[0], L->side[1], L->top, L->front, L->rear };
    uint32_t seed = 4242u;
    for (int k = 0; k < 5; k++) {
        ARect r = rs[k];
        int area = r.w * r.h;
        int flank = k <= 1;
        int nsoot = area / 500 + 1, nscr = (flank ? r.h / 6 : r.h / 9) + 1, nchip = area / 900, ncr = area / 800 + 1;
        for (int i = 0; i < nsoot; i++) {                                           /* soot: a few large soft smudges, heavier low on the flanks */
            float x = (float)r.x + fr(&seed) * (float)r.w, y = (float)r.y + fr(&seed) * (float)r.h;
            float low = flank ? 0.4f + 0.6f * ((y - (float)r.y) / (float)r.h) : 0.6f;
            float rad = 0.08f * (float)(r.w > r.h ? r.w : r.h) + 3.0f * fr(&seed);
            for (int j = 0; j < 3; j++) pg_img_disc(im, x, y, rad * (1.0f - 0.28f * (float)j), PG_ARGB((uint32_t)(16.0f * low + 6.0f), 26, 20, 16));
        }
        for (int i = 0; i < nscr; i++) {                                            /* scrapes along the body: bare metal over a dark shadow */
            float x = (float)r.x + fr(&seed) * (float)r.w * 0.7f, y = (float)r.y + 1.0f + fr(&seed) * (float)(r.h - 2);
            float l = (0.18f + 0.40f * fr(&seed)) * (float)r.w, sl = (fr(&seed) - 0.5f) * 0.10f;
            if (!flank) { l *= 0.7f; sl *= 2.0f; }
            pg_img_line(im, x, y + 1.2f, x + l, y + 1.2f + l * sl, 1.8f, PG_ARGB(70, 14, 10, 8));
            pg_img_line(im, x, y, x + l, y + l * sl, 1.0f, PG_ARGB(175, 200, 203, 208));
            pg_img_line(im, x + l * 0.15f, y + 0.8f, x + l * 0.85f, y + 0.8f + l * 0.70f * sl, 0.6f, PG_ARGB(120, 120, 70, 40));
        }
        for (int i = 0; i < ncr; i++) {                                             /* crumple: dark torn core, creases with the body, pale lip */
            float x = (float)r.x + (0.15f + 0.7f * fr(&seed)) * (float)r.w, y = (float)r.y + (0.2f + 0.6f * fr(&seed)) * (float)r.h;
            float rw = (flank ? 0.07f : 0.12f) * (float)r.w + 2.0f * fr(&seed), rh = rw * (flank ? 0.55f : 0.7f);
            for (int e = 0; e < 5; e++) {
                float t = (float)e / 4.0f - 0.5f;
                pg_img_disc(im, x + t * rw * 1.4f, y + t * rh * 0.3f, rh * (1.0f - 0.5f * fabsf(t) * 2.0f * 0.6f), PG_ARGB(215, 26, 24, 28));
            }
            pg_img_disc(im, x - 0.5f, y - 0.5f, rh * 0.45f, PG_ARGB(190, 62, 56, 54));
            for (int c = 0; c < 4; c++) {
                float a = (fr(&seed) - 0.5f) * 0.9f + (c & 1 ? 3.14159f : 0.0f), l = rw * (1.2f + 1.4f * fr(&seed));
                float ex = x + cosf(a) * l, ey = y + sinf(a) * l * 0.5f;
                pg_img_line(im, x + cosf(a) * rw * 0.7f, y + sinf(a) * rw * 0.35f, ex, ey, 0.9f, PG_ARGB(190, 14, 14, 16));
                pg_img_line(im, x + cosf(a) * rw * 0.7f, y + sinf(a) * rw * 0.35f - 1.0f, ex, ey - 1.0f, 0.7f, PG_ARGB(130, 232, 235, 240));
            }
            pg_img_line(im, x - rw * 1.2f, y - rh - 0.8f, x + rw * 1.2f, y - rh * 0.8f - 0.8f, 0.8f, PG_ARGB(150, 240, 240, 244));   /* pale lip above */
        }
        for (int i = 0; i < nchip; i++) {                                           /* rare chips down to bare metal */
            float x = (float)r.x + fr(&seed) * (float)(r.w - 4), y = (float)r.y + fr(&seed) * (float)(r.h - 3);
            pg_img_rect(im, (int)x, (int)y, 2, 1, PG_ARGB(220, 176, 180, 188));
        }
        if (k == 2 || k == 3 || k == 4) {                                           /* cracked glass: white star cracks */
            int nc = 1 + area / 1100;
            for (int i = 0; i < nc; i++) {
                float x = (float)r.x + (0.25f + 0.5f * fr(&seed)) * (float)r.w, y = (float)r.y + (0.25f + 0.5f * fr(&seed)) * (float)r.h;
                for (int s = 0; s < 6; s++) {
                    float a = fr(&seed) * PG_TAU, l = 3.0f + 5.0f * fr(&seed);
                    pg_img_line(im, x, y, x + cosf(a) * l, y + sinf(a) * l, 0.7f, PG_ARGB(190, 226, 234, 240));
                }
            }
        }
    }
    return im;
}

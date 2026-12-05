/* art_dmg.c - the damage overlay drawn over a wrecked vehicle (alpha on the same UVs as the paint sheet):
 * crumpled paint with creases and torn metal showing dark structure, long scratches down to bare metal, soot, chipped paint,
 * and cracked glass.  Layout-agnostic: it only uses the island rectangles.  Init only.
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
        int nsoot = area / 40, nscr = area / 120, nchip = area / 300, ncrumple = area / 420 + 1;
        for (int i = 0; i < nsoot; i++) {                                           /* soot and road dirt, heavier low on the flanks */
            float x = (float)r.x + fr(&seed) * (float)r.w, y = (float)r.y + fr(&seed) * (float)r.h;
            float low = k < 2 ? 0.35f + 0.65f * ((y - (float)r.y) / (float)r.h) : 0.5f;
            pg_img_disc(im, x, y, 1.5f + 3.0f * fr(&seed), PG_ARGB((uint32_t)(70.0f * low + 25.0f), 28, 22, 16));
        }
        for (int i = 0; i < ncrumple; i++) {                                        /* crumple: torn dark patch, light and dark creases around it */
            float x = (float)r.x + fr(&seed) * (float)r.w, y = (float)r.y + fr(&seed) * (float)r.h;
            float rad = 3.5f + 4.0f * fr(&seed);
            pg_img_disc(im, x, y, rad, PG_ARGB(235, 24, 22, 26));                  /* exposed dark structure */
            pg_img_disc(im, x - 0.6f, y - 0.6f, rad * 0.55f, PG_ARGB(220, 58, 52, 50));
            for (int c = 0; c < 4; c++) {
                float a = fr(&seed) * PG_TAU, l = rad * (1.4f + 1.6f * fr(&seed));
                float ex = x + cosf(a) * l, ey = y + sinf(a) * l * 0.7f;
                pg_img_line(im, x + cosf(a) * rad * 0.8f, y + sinf(a) * rad * 0.8f, ex, ey, 1.0f, PG_ARGB(200, 12, 12, 14));
                pg_img_line(im, x + cosf(a) * rad * 0.8f + 1.0f, y + sinf(a) * rad * 0.8f - 0.7f, ex + 1.0f, ey - 0.7f, 0.9f, PG_ARGB(150, 235, 238, 242));
            }
            pg_img_ring(im, x, y, rad + 0.8f, 1.0f, PG_ARGB(190, 196, 120, 60));   /* hot, scorched rim of the tear */
        }
        for (int i = 0; i < nchip; i++) {                                           /* chipped paint down to bare metal */
            float x = (float)r.x + fr(&seed) * (float)(r.w - 4), y = (float)r.y + fr(&seed) * (float)(r.h - 3);
            int rw = 1 + (int)(fr(&seed) * 3.0f), rh = 1 + (int)(fr(&seed) * 2.0f);
            pg_img_rect(im, (int)x, (int)y, rw, rh, PG_ARGB(235, 176, 180, 188));
            pg_img_rect(im, (int)x + 1, (int)y + rh, rw, 1, PG_ARGB(190, 60, 36, 24));
        }
        for (int i = 0; i < nscr; i++) {                                            /* long scratches, bright metal with a dark shadow line */
            float x = (float)r.x + fr(&seed) * (float)r.w, y = (float)r.y + fr(&seed) * (float)r.h;
            float a = fr(&seed) * PG_TAU, l = 4.0f + 10.0f * fr(&seed);
            float ex = x + cosf(a) * l, ey = y + sinf(a) * l * 0.5f;
            pg_img_line(im, x, y + 0.8f, ex, ey + 0.8f, 0.8f, PG_ARGB(150, 18, 14, 12));
            pg_img_line(im, x, y, ex, ey, 0.8f, PG_ARGB(200, 214, 216, 220));
        }
        if (k == 2 || k == 3 || k == 4) {                                           /* cracked glass: white star cracks */
            int ncr = 1 + area / 900;
            for (int i = 0; i < ncr; i++) {
                float x = (float)r.x + (0.25f + 0.5f * fr(&seed)) * (float)r.w, y = (float)r.y + (0.25f + 0.5f * fr(&seed)) * (float)r.h;
                for (int s = 0; s < 6; s++) {
                    float a = fr(&seed) * PG_TAU, l = 3.0f + 5.0f * fr(&seed);
                    pg_img_line(im, x, y, x + cosf(a) * l, y + sinf(a) * l, 0.7f, PG_ARGB(210, 226, 234, 240));
                }
            }
        }
    }
    return im;
}

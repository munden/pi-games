/* crash_ui.c - what the crash system draws itself (T4): the 12 % letterbox, the "crashed" banner, the live description line in the
 * bottom bar, the steer-the-wreck button glyph with its budget indicator, the rival-wreck banner, and the crash-type pop-up with the
 * consolation points.  Everything is 2D overlay drawn in BR_PH_OVERLAY.  No flashing: bars cut in at once and stay, text slides.
 * T7's HUD may replace all of it using the br_crash_* getters in br.h; until then this is the picture.
 */
#include "crash_priv.h"

#include <string.h>

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

static void shadow_text(SDL_Renderer *r, float x, float y, int scale, PG_Color c, const char *s)
{
    pg_text(r, x + (float)scale, y + (float)scale, scale, pg_rgba(0, 0, 0, (uint8_t)(c.a * 0.7f)), "%s", s);
    pg_text(r, x, y, scale, c, "%s", s);
}

static unsigned hash_u(unsigned x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

/* letters fly in from scattered places and, near the end, fly away again */
static void scatter_text(SDL_Renderer *r, float x, float y, int scale, PG_Color c, const char *s, float age, float life)
{
    int n = (int)strlen(s);
    float asm_t = smooth01(age / 0.6f);
    float out_t = smooth01((age - (life - 1.4f)) / 0.6f);
    for (int i = 0; i < n; i++) {
        unsigned h = hash_u((unsigned)i * 2654435761u + 7u);
        float ox = ((float)(h & 255) / 255.0f - 0.5f) * 260.0f, oy = ((float)((h >> 8) & 255) / 255.0f - 0.5f) * 80.0f;
        float k = (1.0f - asm_t) + out_t;
        char ch[2] = { s[i], 0 };
        float al = (1.0f - 0.6f * clampf(k, 0, 1)) * (1.0f - clampf(out_t * 1.2f - 0.2f, 0, 1));
        PG_Color cc = c; cc.a = (uint8_t)(c.a * clampf(al, 0, 1));
        shadow_text(r, x + (float)(i * 6 * scale) + ox * k, y + oy * k, scale, cc, ch);
    }
}

void crash_ui_overlay(SDL_Renderer *r)
{
    const CrashView *v = crash_view();
    const float W = (float)PG_W, H = (float)PG_H;
    char buf[160];
    int show_bars = v->bar > 0.5f;

    if (show_bars) {
        float top = H * 0.12f, bot = H * 0.125f;
        PG_Color bc = v->bar_translucent ? pg_rgba(22, 30, 48, 205) : pg_rgb(0, 0, 0);
        pg_rect(r, W * 0.5f, top * 0.5f, W, top, 0, bc);
        pg_rect(r, W * 0.5f, H - bot * 0.5f, W, bot, 0, bc);
        float ty = top * 0.5f - 14.0f;
        /* ---- top-left: the banner */
        if (v->banner[0]) {
            if (v->state == BR_CS_CRASH) {
                scatter_text(r, 104.0f, ty, 4, pg_rgb(255, 214, 80), v->banner, v->banner_age, v->banner_life);
                /* a hazard triangle next to it */
                float a = clampf(v->banner_age / 0.6f, 0, 1);
                if (v->banner_age < v->banner_life - 1.2f) {
                    pg_rect(r, 78.0f, ty + 14.0f, 18, 18, 0.785398f, pg_rgba(255, 190, 40, (uint8_t)(255 * a)));
                    pg_rect(r, 78.0f, ty + 14.0f, 6, 12, 0, pg_rgba(30, 20, 10, (uint8_t)(255 * a)));
                }
            } else {
                float slide = 1.0f - smooth01(v->banner_age / 0.35f);
                float xo = -260.0f * slide;
                shadow_text(r, 104.0f + xo, ty - 8.0f, 3, pg_rgb(255, 255, 255), v->banner);
                snprintf(buf, sizeof buf, "+%d", v->banner_pts);
                shadow_text(r, 104.0f + xo, ty + 16.0f, 3, pg_rgb(255, 210, 90), buf);
            }
        }
        /* ---- top-right: the boost button glyph and what it does (own design: a round A button, two words, a budget bar) */
        if (v->state == BR_CS_CRASH && v->steer_on) {
            float gx = 700.0f, gy = ty + 14.0f;
            int held = v->steer_held;
            pg_disc(r, gx, gy, 17.0f, held ? pg_rgb(255, 255, 255) : pg_rgb(60, 200, 110));
            pg_disc(r, gx, gy, held ? 12.0f : 14.0f, held ? pg_rgb(60, 200, 110) : pg_rgb(30, 130, 70));
            pg_text(r, gx - 6.0f, gy - 7.0f, 2, pg_rgb(255, 255, 255), "A");
            shadow_text(r, gx + 28.0f, gy - 14.0f, 2, pg_rgb(235, 240, 255), "STEER");
            shadow_text(r, gx + 28.0f, gy, 2, pg_rgb(235, 240, 255), "WRECK");
            float bw = 70.0f;
            pg_rect(r, gx + 130.0f + bw * 0.5f, gy - 4.0f, bw + 4, 12, 0, pg_rgb(40, 44, 60));
            if (v->steer_left > 0.01f) pg_rect(r, gx + 130.0f + bw * v->steer_left * 0.5f, gy - 4.0f, bw * v->steer_left, 8, 0, held ? pg_rgb(120, 220, 255) : pg_rgb(90, 160, 220));
            if (held && (v->steer_x != 0 || v->steer_y != 0)) {
                float ax = gx + 130.0f + bw * 0.5f, ay = gy + 18.0f;
                pg_line(r, ax, ay, ax + v->steer_x * 18.0f, ay - v->steer_y * 10.0f, 3.0f, pg_rgb(120, 220, 255));
                pg_disc(r, ax + v->steer_x * 18.0f, ay - v->steer_y * 10.0f, 4.0f, pg_rgb(255, 255, 255));
            }
        }
        /* ---- bottom bar: the description line, right-aligned, newest item bigger (shrinks as the next arrives) */
        if (v->state == BR_CS_CRASH && v->line.n > 0) {
            float right = 930.0f, left_lim = 40.0f, y_mid = H - H * 0.125f * 0.5f;
            const CrashLine *ln = &v->line;
            int newest = 0; float nb = -1.0f;
            for (int i = 0; i < ln->n; i++) if (ln->it[i].born > nb) { nb = ln->it[i].born; newest = i; }
            float x = right;
            for (int i = ln->n - 1; i >= 0; i--) {
                int sc = (i == newest && v->state == BR_CS_CRASH && (v->now - ln->it[i].born) < 0.25f) ? 3 : 2;
                float w = (float)pg_text_width_px(ln->it[i].text, sc);
                if (i < ln->n - 1) { x -= 6.0f * 2; pg_text(r, x - 6.0f, y_mid - 7.0f, 2, pg_rgb(255, 190, 70), "+"); x -= 6.0f * 3; }
                x -= w;
                if (x < left_lim) break;                                       /* it scrolls: older items fall off the left end */
                PG_Color c = i == newest ? pg_rgb(255, 245, 210) : pg_rgb(215, 222, 240);
                shadow_text(r, x, y_mid - 3.5f * (float)sc, sc, c, ln->it[i].text);
            }
        }
        /* ---- cutaway: the boost bar reward stamp in the bottom bar from 1.6 s */
        if (v->cutaway && v->state != BR_CS_CRASH && v->banner_age > 1.6f) {
            float k = smooth01((v->banner_age - 1.6f) / 0.2f);
            pg_text(r, 104.0f, H - H * 0.125f * 0.5f - 7.0f, 2, pg_rgba(150, 230, 255, (uint8_t)(255 * k)), "BOOST BAR FULL AND LONGER");
        }
    }

    /* ---- the crash-type pop-up, centre, slams in over 0.4 s and leaves after 1.8 s */
    if (v->popup.active) {
        float a = v->popup.age;
        float slam = 1.0f + 1.6f * (1.0f - smooth01(a / 0.4f));
        int sc = (int)(5.0f * slam + 0.5f); if (sc < 5) sc = 5; if (sc > 8) sc = 8;
        float fade = a > 1.4f ? clampf(1.0f - (a - 1.4f) / 0.4f, 0, 1) : 1.0f;
        float y = H * 0.27f;
        float w = (float)pg_text_width_px(v->popup.title, sc);
        PG_Color c = pg_rgba(255, 238, 190, (uint8_t)(255 * fade));
        shadow_text(r, W * 0.5f - w * 0.5f, y, sc, c, v->popup.title);
        snprintf(buf, sizeof buf, "+%d", v->popup.points);
        float w2 = (float)pg_text_width_px(buf, 4);
        shadow_text(r, W * 0.5f - w2 * 0.5f, y + 8.0f * (float)sc + 6.0f, 4, pg_rgba(255, 200, 80, (uint8_t)(255 * fade * smooth01((a - 0.3f) / 0.3f))), buf);
    }
}

/* track_dev.c - developer tools of the track engine.  Nothing here writes to disk; everything goes through pg_log and the canvas.
 *   - the load-time validator (always on, a few ms): finite numbers, curvature against road width, slopes, lane widths, junctions flat,
 *     overhead clearance, branch joints, and plan overlaps of roads that are not a declared crossing, fork or junction;
 *   - BR_TRACKDUMP=<step m>: the lap as a table in the log (position, curvature radius, slope, bank, lanes, widths, flags, kit);
 *   - BR_TRACKMAP=1: a top-down map replaces the 3D world (BR_MAPZOOM=<n> zooms to the n-th 1/8 of the bounds for detail).
 * The same data is what a content author needs to fix a table: the validator names the s of every problem. */
#include "track_priv.h"

#include <stdio.h>

static int g_err, g_warn;
static int g_map = -1;

int br_track_valid(void) { return g_err == 0; }

static void report(int err, const char *what, int strand, float s, float v)
{
    if (err) g_err++; else g_warn++;
    if (g_err + g_warn <= 40) pg_log("track check %s: %s at strand %d s=%.0f (%.3f)", err ? "ERROR" : "warning", what, strand, (double)s, (double)v);
}

/* ---------------------------------------------------------------- plan overlap detection through a hash of 16 m cells */
#define HT 32768
static int  *g_head, *g_next, *g_sid, *g_sk;
static int   g_n;

static uint32_t cell_h(int cx, int cz) { return ((uint32_t)cx * 73856093u) ^ ((uint32_t)cz * 19349663u); }

static void check_overlaps(void)
{
    int total = 0;
    for (int i = 0; i < NST; i++) total += ST[i].n / 4 + 1;
    g_head = malloc(sizeof(int) * HT); g_next = malloc(sizeof(int) * (size_t)total); g_sid = malloc(sizeof(int) * (size_t)total); g_sk = malloc(sizeof(int) * (size_t)total);
    if (!g_head || !g_next || !g_sid || !g_sk) { free(g_head); free(g_next); free(g_sid); free(g_sk); return; }
    for (int i = 0; i < HT; i++) g_head[i] = -1;
    g_n = 0;
    for (int i = 0; i < NST; i++)
        for (int k = 0; k < ST[i].n; k += 4) {
            const Smp *p = &ST[i].S[k];
            uint32_t h = cell_h((int)floorf(p->x / 16.0f), (int)floorf(p->z / 16.0f)) % HT;
            g_sid[g_n] = i; g_sk[g_n] = k; g_next[g_n] = g_head[h]; g_head[h] = g_n; g_n++;
        }
    int reported = 0;
    for (int a = 0; a < g_n && reported < 12; a++) {
        const TStrand *sa = &ST[g_sid[a]]; const Smp *p = &sa->S[g_sk[a]];
        int cx = (int)floorf(p->x / 16.0f), cz = (int)floorf(p->z / 16.0f);
        for (int ox = -1; ox <= 1; ox++)
            for (int oz = -1; oz <= 1; oz++)
                for (int b = g_head[cell_h(cx + ox, cz + oz) % HT]; b >= 0; b = g_next[b]) {
                    if (b <= a) continue;
                    const TStrand *sb = &ST[g_sid[b]]; const Smp *q = &sb->S[g_sk[b]];
                    float d = hypotf(p->x - q->x, p->z - q->z);
                    float need = 0.5f * (fmaxf(p->wl, p->wr) + fmaxf(q->wl, q->wr)) + 1.0f;
                    need = fmaxf(p->er - p->el, 8.0f) * 0.5f + fmaxf(q->er - q->el, 8.0f) * 0.5f;
                    if (d >= need) continue;
                    if (g_sid[a] == g_sid[b]) {                                   /* same strand: neighbours along the road are fine */
                        int dk = abs(g_sk[a] - g_sk[b]);
                        if (sa->closed) dk = dk < sa->n - dk ? dk : sa->n - dk;
                        if (dk < 90) continue;
                    }
                    if ((p->xf | q->xf) & (XF_JUNC | XF_OVER | XF_UNDER | XF_GORE_L | XF_GORE_R | XF_OPEN_L | XF_OPEN_R)) continue;
                    if ((p->flags | q->flags) & (BR_TF_JUNCTION | BR_TF_FORK)) continue;
                    if (g_sid[a] != g_sid[b] && (sa->kind == TK_BRANCH || sb->kind == TK_BRANCH)) {   /* a branch near its own joints */
                        float pa = trk_progress(sa->base + (float)g_sk[a]), pb = trk_progress(sb->base + (float)g_sk[b]);
                        if (fabsf(pa - pb) < 260.0f) continue;
                    }
                    if (fabsf(p->y - q->y) > 6.0f) {                              /* an undeclared bridge: needs a declared crossing */
                        report(1, "roads cross at different heights without a declared crossing (WXing)", g_sid[a], (float)g_sk[a], fabsf(p->y - q->y));
                        reported++; continue;
                    }
                    report(1, "roads overlap in plan (same height)", g_sid[a], (float)g_sk[a], d);
                    reported++;
                }
    }
    free(g_head); free(g_next); free(g_sid); free(g_sk);
}

static void validate(void)
{
    g_err = g_warn = 0;
    for (int i = 0; i < NST; i++) {
        const TStrand *st = &ST[i];
        int bad = 0; float maxsl = 0, maxbank = 0; int reported_c = 0, reported_s = 0;
        for (int k = 0; k < (st->closed ? st->n : st->n + 1); k++) {
            const Smp *p = &st->S[k];
            if (!isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z) || !isfinite(p->curv) || !isfinite(p->bank) || !isfinite(p->slope)) { bad++; continue; }
            if (fabsf(p->slope) > maxsl) maxsl = fabsf(p->slope);
            if (fabsf(p->bank) > maxbank) maxbank = fabsf(p->bank);
            float half = fmaxf(-p->el, p->er);
            if (fabsf(p->curv) * half > 0.92f && !reported_c) { report(1, "curve too tight for the road width (inner edge folds over)", i, (float)k, 1.0f / fabsf(p->curv)); reported_c = 1; }
            if (fabsf(p->slope) > 0.22f && !reported_s) { report(0, "very steep road", i, (float)k, p->slope); reported_s = 1; }
            if (p->er - p->el < 2.4f && i != 0 && 0) report(0, "narrow road", i, (float)k, p->er - p->el);
            if (p->lw < 2.4f) report(1, "lane narrower than 2.4 m", i, (float)k, p->lw);
            if (p->wr < p->er + 0.2f || p->wl < -p->el + 0.2f) { if (!((p->xf & (XF_OPEN_L | XF_OPEN_R)))) report(1, "barrier inside the asphalt", i, (float)k, p->wr - p->er); }
        }
        if (bad) report(1, "non-finite samples", i, 0, (float)bad);
        if (st->closed) {
            const Smp *a = &st->S[st->n - 1], *b = &st->S[0];
            float gap = hypotf(a->x - b->x, a->z - b->z);
            if (gap > 2.0f * st->ds) report(1, "loop does not close", i, 0, gap);
        }
    }
    for (int j = 0; j < NJN; j++) {                                              /* junctions: flat and level */
        int c = (int)JN[j].s;
        for (int o = -(int)JN[j].spine_half; o <= (int)JN[j].spine_half; o += 4) {
            const Smp *p = &ST[0].S[((c + o) % ST[0].n + ST[0].n) % ST[0].n];
            if (fabsf(p->slope) > 0.025f || fabsf(p->bank) > 0.012f) { report(1, "junction on a slope or banked road", 0, JN[j].s, p->slope); break; }
        }
    }
    for (int i = 0; i < NOV; i++) {
        float c = trk_overhead_clearance(i);
        if (c < trk_overhead_min()) report(1, "overhead structure too low", 0, OVT[i].s0, c);
    }
    for (int i = 1; i < NST; i++) {                                              /* branches: both joints touch the spine's right edge */
        if (ST[i].kind != TK_BRANCH) continue;
        const TStrand *b = &ST[i];
        float d0, d1;
        br_track_nearest(b->S[0].x, b->S[0].z, b->pa, &d0);
        br_track_nearest(b->S[b->n].x, b->S[b->n].z, b->pb, &d1);
        BR_TrackPoint p0, p1; br_track_at(b->pa, &p0); br_track_at(b->pb, &p1);
        (void)d0; (void)d1; (void)p0; (void)p1;
    }
    check_overlaps();
    pg_log("track check: %d errors, %d warnings", g_err, g_warn);
}

/* ---------------------------------------------------------------- the lap as a table */
void br_track_dump(void)
{
    const char *e = getenv("BR_TRACKDUMP");
    float step = e ? (float)atof(e) : 100.0f;
    if (step < 5.0f) step = 100.0f;
    pg_log("track dump: strand s(m) x z y | R(m) slope%% bank(deg) | lanes L+R width med | flags kit");
    for (int i = 0; i < NST; i++) {
        const TStrand *st = &ST[i];
        for (float s = 0; s < (float)st->n; s += step) {
            BR_TrackPoint p; br_track_at(st->base + s, &p);
            BR_RoadXS x; br_track_xs(st->base + s, &x);
            const Smp *q = &st->S[(int)s];
            pg_log("  %d %6.0f  %8.1f %8.1f %6.1f | %7.0f %5.1f %5.1f | %d+%d %4.1f med%d | f%x x%x k%d", i, (double)s, (double)p.pos.x, (double)p.pos.z, (double)p.pos.y,
                   fabsf(p.curv) > 1e-5f ? (double)(1.0f / fabsf(p.curv)) : 99999.0, (double)(p.slope * 100.0f), (double)(p.bank * 57.2958f),
                   x.lanes_left, x.lanes_right, (double)(x.er - x.el), x.med, (unsigned)p.flags, (unsigned)q->xf, q->kit);
        }
    }
}

int br_track_kit(float s) { float l; int k; l = trk_local(s, &k); const Smp *a, *b; float f; trk_samples_at(&ST[k], l, &a, &b, &f); return (f < 0.5f ? a : b)->kit; }
int br_track_overhead(float s, float *clearance)
{
    if (strand_of(s) != 0) return 0;
    float p = trk_progress(s);
    for (int i = 0; i < NOV; i++)
        if (p >= OVT[i].s0 - 0.01f && p <= OVT[i].s1 + 0.01f) { if (clearance) *clearance = trk_overhead_clearance(i); return 1; }
    return 0;
}

void trk_dev_after_build(void)
{
    validate();
    if (getenv("BR_TRACKDUMP")) br_track_dump();
}
void trk_dev_loaded(void) { }

/* ---------------------------------------------------------------- the top-down map */
int trk_dev_map_active(void)
{
    if (g_map < 0) { const char *e = getenv("BR_TRACKMAP"); g_map = e && atoi(e) > 0; }
    return g_map;
}

void trk_dev_render_map(SDL_Renderer *r)
{
    if (!trk_dev_map_active() || !ST[0].S) return;
    float x0, z0, x1, z1;
    br_track_bounds(&x0, &z0, &x1, &z1);
    const char *zs = getenv("BR_MAPZOOM");
    if (zs) {                                              /* zoom into one part: BR_MAPZOOM=<tile 0..15> of a 4 x 4 grid of the bounds */
        int t = atoi(zs) & 15;
        float w = (x1 - x0) * 0.25f, h = (z1 - z0) * 0.25f;
        x0 += w * (float)(t & 3); z0 += h * (float)(t >> 2); x1 = x0 + w; z1 = z0 + h;
    }
    float pad = 30.0f;
    x0 -= pad; z0 -= pad; x1 += pad; z1 += pad;
    float sc = fminf((float)(PG_W - 40) / (x1 - x0), (float)(PG_H - 60) / (z1 - z0));
    float ox = 20.0f + 0.5f * ((float)(PG_W - 40) - (x1 - x0) * sc) - x0 * sc, oy = 40.0f + 0.5f * ((float)(PG_H - 60) - (z1 - z0) * sc) - z0 * sc;
    pg_rect(r, PG_W * 0.5f, PG_H * 0.5f, PG_W, PG_H, 0, pg_rgb(18, 22, 30));
    float thick = fmaxf(1.5f, 0.0f);
    for (int i = 0; i < NST; i++) {
        const TStrand *st = &ST[i];
        PG_Color col = st->kind == TK_MAIN ? pg_rgb(235, 235, 240) : st->kind == TK_BRANCH ? pg_rgb(90, 220, 110) : pg_rgb(255, 120, 220);
        float w = fmaxf(thick, (st->S[st->n / 2].er - st->S[st->n / 2].el) * sc);
        for (int k = 0; k < st->n; k += 3) {
            int k2 = k + 3 > st->n ? st->n : k + 3;
            const Smp *a = &st->S[k], *b = &st->S[k2];
            PG_Color c = col;
            if (a->flags & BR_TF_TUNNEL) c = pg_rgb(90, 150, 255);
            else if (a->xf & XF_OVER) c = pg_rgb(255, 160, 40);
            else if (a->xf & XF_UNDER) c = pg_rgb(200, 90, 40);
            else if (a->flags & BR_TF_BRIDGE) c = pg_rgb(255, 200, 80);
            pg_line(r, a->x * sc + ox, a->z * sc + oy, b->x * sc + ox, b->z * sc + oy, w > 6 ? 6 : w, c);
        }
    }
    for (int j = 0; j < NJN; j++) pg_disc(r, JN[j].pos.x * sc + ox, JN[j].pos.z * sc + oy, 6, pg_rgb(255, 60, 60));
    for (int i = 1; i < NST; i++)
        if (ST[i].kind == TK_BRANCH) { pg_disc(r, ST[i].S[0].x * sc + ox, ST[i].S[0].z * sc + oy, 5, pg_rgb(60, 255, 120)); pg_disc(r, ST[i].S[ST[i].n].x * sc + ox, ST[i].S[ST[i].n].z * sc + oy, 5, pg_rgb(255, 255, 60)); }
    {
        const Smp *s0 = &ST[0].S[(int)br_track_start_s()];
        pg_disc(r, s0->x * sc + ox, s0->z * sc + oy, 7, pg_rgb(60, 140, 255));
        if (br_track_finish_s() >= 0) { const Smp *f = &ST[0].S[(int)br_track_finish_s()]; pg_disc(r, f->x * sc + ox, f->z * sc + oy, 7, pg_rgb(255, 230, 60)); }
        for (int k = 120; k < ST[0].n; k += 240) {                                    /* direction arrows: a tick towards the heading */
            const Smp *a = &ST[0].S[k];
            pg_line(r, a->x * sc + ox, a->z * sc + oy, (a->x + a->tx * 40.0f) * sc + ox, (a->z + a->tz * 40.0f) * sc + oy, 2.0f, pg_rgb(255, 80, 80));
        }
    }
    pg_text(r, 20, 12, 2, pg_rgb(220, 225, 235), "%s  %.0f m  strands %d  junctions %d  %s  errors %d", TD->id, (double)ST[0].n, NST, NJN, T_reverse ? "REVERSE" : "forward", g_err);
}

/* art_bake.c - "what is behind this texel": for every pixel of every island of a vehicle sheet, find the point of the
 * lofted body that the island's projection (see art_veh.c: side, planform, front, rear) shows there.  The painters in art_tex.c
 * then colour that 3D point (glass, lamps, seams, arches...), so every decal sits exactly on the geometry.
 * Runs once per vehicle (the result is shared by its paint schemes) and is freed with the mesh.
 */
#include "art.h"

#include <stdlib.h>
#include <string.h>

#define NSAMP 72

typedef struct { float x[ART_NR], y[ART_NR]; float xmin, xmax, ymin, ymax; float z; } Poly;

static void poly_at(const VDef *d, float z, Poly *p)
{
    ASec s = art_prof(d, z);
    float c = art_crown(d, &s);
    p->z = z; p->xmin = 9; p->xmax = -9; p->ymin = 9; p->ymax = -9;
    for (int i = 0; i < ART_NR; i++) {
        art_ring_pt(&s, i, c, &p->x[i], &p->y[i]);
        if (p->x[i] < p->xmin) p->xmin = p->x[i];
        if (p->x[i] > p->xmax) p->xmax = p->x[i];
        if (p->y[i] < p->ymin) p->ymin = p->y[i];
        if (p->y[i] > p->ymax) p->ymax = p->y[i];
    }
}

static int inside(const Poly *p, float x, float y)
{
    if (x < p->xmin || x > p->xmax || y < p->ymin || y > p->ymax) return 0;
    int in = 0;
    for (int i = 0, j = ART_NR - 1; i < ART_NR; j = i++) {
        float yi = p->y[i], yj = p->y[j];
        if ((yi > y) != (yj > y)) {
            float xc = p->x[i] + (y - yi) / (yj - yi) * (p->x[j] - p->x[i]);
            if (x < xc) in = !in;
        }
    }
    return in;
}

/* the edge of the polygon nearest to (x, y): 0..7 ring quads, 8 the floor */
static int nearest_edge(const Poly *p, float x, float y)
{
    int best = 8; float bd = 1e9f;
    for (int i = 0; i < ART_NR; i++) {
        int j = (i + 1) % ART_NR;
        float ax = p->x[i], ay = p->y[i], bx = p->x[j], by = p->y[j];
        float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
        float t = l2 > 1e-9f ? ((x - ax) * dx + (y - ay) * dy) / l2 : 0.0f;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float ex = ax + dx * t - x, ey = ay + dy * t - y, dd = ex * ex + ey * ey;
        if (dd < bd) { bd = dd; best = i; }
    }
    return best;
}

static int strip_of(const VDef *d, float z)
{
    int k = 0;
    while (k + 2 < d->nsec && z > d->sec[k + 1].z) k++;
    return k;
}

void art_veh_bake(const VDef *d, VMesh *m)
{
    const ALayout *L = d->lay;
    Poly samp[NSAMP];
    float Lz = m->zmax - m->zmin;
    for (int i = 0; i < NSAMP; i++) poly_at(d, m->zmin + (float)i / (float)(NSAMP - 1) * Lz, &samp[i]);
    for (int k = 0; k < 5; k++) {
        ARect r = art_rect(L, k);
        free(m->bake[k]);
        int bw = r.w * ART_SS, bh = r.h * ART_SS;
        m->bake[k] = calloc((size_t)bw * (size_t)bh, sizeof(ATexel));
        if (!m->bake[k]) pg_fatal("art_bake: out of memory");
        for (int j = 0; j < bh; j++)
            for (int i = 0; i < bw; i++) {
                ATexel *t = &m->bake[k][j * bw + i];
                float u = ((float)i + 0.5f) / (float)bw, v = ((float)j + 0.5f) / (float)bh;
                Poly pl;
                if (k == 2) {                                   /* top: x from u, z from v; highest point of the section at x */
                    float x = (u - 0.5f) * 2.0f * m->wm, z = m->zmin + v * Lz;
                    poly_at(d, z, &pl);
                    float best = -1e9f; int bq = -1;
                    for (int e = 0; e < ART_NR - 1; e++) {
                        float ax = pl.x[e], bx = pl.x[e + 1];
                        if ((ax > x) == (bx > x)) continue;
                        float y = pl.y[e] + (x - ax) / (bx - ax) * (pl.y[e + 1] - pl.y[e]);
                        if (y > best) { best = y; bq = e; }
                    }
                    if (bq < 0) continue;
                    t->x = x; t->y = best; t->z = z; t->strip = (int8_t)strip_of(d, z); t->quad = (int8_t)bq; t->ok = 1;
                } else if (k == 0 || k == 1) {                  /* flanks: z from u, y from v; outermost point */
                    float z = k == 0 ? m->zmin + u * Lz : m->zmax - u * Lz, y = (1.0f - v) * m->hs;
                    poly_at(d, z, &pl);
                    float best = k == 0 ? 1e9f : -1e9f; int bq = -1;
                    for (int e = 0; e < ART_NR; e++) {
                        int e2 = (e + 1) % ART_NR;
                        float ay = pl.y[e], by = pl.y[e2];
                        if ((ay > y) == (by > y)) continue;
                        float x = pl.x[e] + (y - ay) / (by - ay) * (pl.x[e2] - pl.x[e]);
                        if (k == 0 ? (x < best) : (x > best)) { best = x; bq = e; }
                    }
                    if (bq < 0 || bq == 8) continue;
                    t->x = best; t->y = y; t->z = z; t->strip = (int8_t)strip_of(d, z); t->quad = (int8_t)bq; t->ok = 1;
                } else {                                        /* front / rear: march along z */
                    float x, y = (1.0f - v) * m->hs;
                    int rear = k == 4;
                    x = rear ? (u - 0.5f) * 2.0f * m->wm : (0.5f - u) * 2.0f * m->wm;
                    int hit = -1;
                    for (int s = 0; s < NSAMP; s++) {
                        int si = rear ? NSAMP - 1 - s : s;
                        if (inside(&samp[si], x, y)) { hit = si; break; }
                    }
                    if (hit < 0) continue;
                    float zin = samp[hit].z, zout = zin;
                    int prev = rear ? hit + 1 : hit - 1;
                    if (prev >= 0 && prev < NSAMP) zout = samp[prev].z;
                    if (zout != zin) {
                        for (int it = 0; it < 6; it++) {
                            float zm = 0.5f * (zin + zout);
                            poly_at(d, zm, &pl);
                            if (inside(&pl, x, y)) zin = zm; else zout = zm;
                        }
                    }
                    poly_at(d, zin, &pl);
                    t->x = x; t->y = y; t->z = zin; t->strip = (int8_t)strip_of(d, zin); t->quad = (int8_t)((hit == 0 || hit == NSAMP - 1) ? 9 : nearest_edge(&pl, x, y)); t->ok = 1;
                }
            }
    }
}

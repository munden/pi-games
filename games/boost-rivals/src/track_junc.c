/* track_junc.c - the strands that hang off the spine: branches (a fork that leaves on the right and rejoins), junction cross streets,
 * declared over / under crossings, and the bookkeeping that goes with them (reversal, painter-order pairs, junction queries).
 *
 * BRANCH.  Where the branch leaves (the gore, spine s = a) the spine's road is widened by an exit lane over 80 m before it (a lane
 * that appears: `nr` goes up by the branch's lane count), at the gore that lane becomes the branch's own road, whose reference line
 * (its left edge) is the spine's right edge plus an offset curve (the authored knots, smooth, zero at both ends).  The roads touch
 * edge to edge at the gore and drift apart; while they are less than GORE_W apart no barrier stands between them and a paved wedge fills
 * the gap (the wedge is drawn by the branch).  The merge is the mirror image: the branch ends touching the spine's right edge and the
 * spine gets an entry lane that tapers away over 80 m.  A car is always judged by the strand it is nearest to (br_track_nearest), so it
 * can cross the open edge in the gore zones without a wall in the way.
 *
 * JUNCTION.  A cross street is a straight strand through the spine at its own angle, flat (the spine is flattened and unbanked around
 * it).  The spine keeps its surface through the box; the cross street's asphalt is cut away over the spine's road (track.c) so the two
 * never overlap; kerbs and barriers of both roads are opened where they meet.
 */
#include "track_priv.h"

#define GORE_W   14.0f
#define FORK_TAPER 80.0f

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float trk_route_off(void);
float trk_route_rel(float s);
float trk_route_len(void);
static float rel(float s) { return trk_route_rel(s); }
static int ranged(void) { return trk_route_len() > 0.0f; }

static float knots_eval(const WKnotF *k, int n, float t)
{
    if (n <= 0) return 0.0f;
    if (t <= k[0].t) return k[0].v * smooth01(t / (k[0].t > 0.001f ? k[0].t : 1.0f));
    for (int i = 0; i + 1 < n; i++)
        if (t <= k[i + 1].t) { float f = (t - k[i].t) / (k[i + 1].t - k[i].t); return lerpf(k[i].v, k[i + 1].v, smooth01(f)); }
    float last = k[n - 1].t;
    return k[n - 1].v * (1.0f - smooth01((t - last) / (1.0f - last > 0.001f ? 1.0f - last : 1.0f)));
}

/* ---------------------------------------------------------------- spine flattening around junctions */
static void flatten_spine(const WTrackDef *T)
{
    TStrand *sp = &ST[0];
    for (int j = 0; j < T->njn; j++) {
        float sj = rel(T->jn[j].s);
        if (sj < 20.0f || sj > (float)sp->n - 20.0f) { if (!sp->closed || ranged()) continue; }
        int c = (int)sj;
        float y0 = sp->S[(c % sp->n + sp->n) % sp->n].y;
        for (int o = -80; o <= 80; o++) {
            int k = sp->closed ? ((c + o) % sp->n + sp->n) % sp->n : c + o;
            if (k < 0 || k > sp->n) continue;
            float w = fabsf((float)o) < 26.0f ? 1.0f : 1.0f - smooth01((fabsf((float)o) - 26.0f) / 54.0f);
            sp->S[k].y = lerpf(sp->S[k].y, y0, w);
            sp->S[k].bank *= (1.0f - w);
        }
        for (int o = -81; o <= 81; o++) {
            int k = sp->closed ? ((c + o) % sp->n + sp->n) % sp->n : c + o;
            if (k < 1 || k >= sp->n) continue;
            int a = sp->closed ? (k - 1 + sp->n) % sp->n : k - 1, b = sp->closed ? (k + 1) % sp->n : k + 1;
            sp->S[k].slope = (sp->S[b].y - sp->S[a].y) / (2.0f * sp->ds);
        }
    }
}

/* ---------------------------------------------------------------- branches */
static void branch_geom(const WTrackDef *T, const WBranch *B, TStrand *br, float a, float b, const float *er0)
{
    TStrand *sp = &ST[0];
    int n = br->n;
    for (int k = 0; k <= n; k++) {
        float t = (float)k / (float)n, sm = a + t * (b - a);
        BR_TrackPoint p; trk_point(sp, sm, &p);
        PG_V3 h = pg_v3_norm(pg_v3(-p.tan.z, 0, p.tan.x));
        float e0 = lerpf(er0[(int)floorf(sm) < 0 ? 0 : (int)floorf(sm)], er0[(int)floorf(sm) + 1 > sp->n ? sp->n : (int)floorf(sm) + 1], sm - floorf(sm));
        float off = e0 + knots_eval(B->offs, B->noffs, t);
        br->S[k].x = p.pos.x + h.x * off; br->S[k].z = p.pos.z + h.z * off;
    }
    float d = 0;
    for (int k = 1; k <= n; k++) d += hypotf(br->S[k].x - br->S[k - 1].x, br->S[k].z - br->S[k - 1].z);
    br->ds = d / (float)n;
}

static void build_one_branch(const WTrackDef *T, int bi, const float *er0)
{
    const WBranch *B = &T->br[bi];
    TStrand *sp = &ST[0];
    float a = rel(B->s_from), b = a + (B->s_to - B->s_from);
    if (a < 4.0f || b > (float)sp->n - 4.0f || b - a < 120.0f || NST >= TS_MAX) return;
    int pi = B->prof >= 0 && B->prof < NPROF ? B->prof : 0;
    const WProfile *P = &PROFS[pi];
    int ext = P->nr;
    if (ext < 1) ext = 1;
    int nseg = (int)floorf((b - a) * sp->ds / BR_SEG_LEN + 0.5f);
    if (nseg < 3) nseg = 3;
    TStrand *br = &ST[NST];
    memset(br, 0, sizeof *br);
    br->kind = TK_BRANCH; br->closed = 0; br->nseg = nseg; br->n = nseg * (int)BR_SEG_LEN;
    br->S = calloc((size_t)br->n + 2, sizeof(Smp));
    if (!br->S) pg_fatal("track: out of memory (branch)");
    br->base = (float)NST * STRIDE;
    br->pa = a; br->pb = b; br->def = bi; br->side = 1.0f;
    br->open_traffic = B->open_traffic; br->closed_race = B->closed_race;
    branch_geom(T, B, br, a, b, er0);
    /* tangent, curvature */
    {
        int n = br->n;
        for (int k = 0; k <= n; k++) {
            const Smp *p0 = &br->S[k > 0 ? k - 1 : 0], *p1 = &br->S[k < n ? k + 1 : n];
            float tx = p1->x - p0->x, tz = p1->z - p0->z, l = hypotf(tx, tz); if (l < 1e-6f) { tx = 0; tz = -1; l = 1; }
            br->S[k].tx = tx / l; br->S[k].tz = tz / l;
        }
        float *cv = malloc(sizeof(float) * (size_t)(n + 1));
        if (!cv) pg_fatal("track: out of memory (branch curv)");
        for (int k = 0; k <= n; k++) {
            int i0 = k > 0 ? k - 1 : 0, i1 = k < n ? k + 1 : n;
            float a0 = atan2f(br->S[i0].tx, -br->S[i0].tz), a1 = atan2f(br->S[i1].tx, -br->S[i1].tz), d = a1 - a0;
            while (d > PG_PI) d -= PG_TAU;
            while (d < -PG_PI) d += PG_TAU;
            cv[k] = d / ((float)(i1 - i0) * br->ds);
        }
        for (int k = 0; k <= n; k++) {
            float sum = 0;
            for (int o = -6; o <= 6; o++) { int i = k + o; if (i < 0) i = 0; if (i > n) i = n; sum += cv[i]; }
            br->S[k].curv = sum / 13.0f;
        }
        free(cv);
    }
    /* elevation: blend between the heights of the two joints plus the authored offsets */
    BR_TrackPoint pa_, pb_; trk_point(sp, a, &pa_); trk_point(sp, b, &pb_);
    float ya = pa_.pos.y - er0[(int)a] * sinf(pa_.bank), yb = pb_.pos.y - er0[(int)b] * sinf(pb_.bank);
    for (int k = 0; k <= br->n; k++) {
        float t = (float)k / (float)br->n;
        br->S[k].y = lerpf(ya, yb, smooth01(t)) + knots_eval(B->dy, B->ndy, t) * 1.0f;
    }
    for (int k = 0; k <= br->n; k++) {
        int i0 = k > 0 ? k - 1 : 0, i1 = k < br->n ? k + 1 : br->n;
        br->S[k].slope = (br->S[i1].y - br->S[i0].y) / ((float)(i1 - i0) * br->ds);
    }
    /* bank: from its own curvature, blended to the spine's bank near the joints */
    for (int k = 0; k <= br->n; k++) {
        float own = br->S[k].curv * 2.5f; own = own < -0.07f ? -0.07f : own > 0.07f ? 0.07f : own;
        float t = (float)k / (float)br->n, sm = a + t * (b - a);
        BR_TrackPoint q; trk_point(sp, sm, &q);
        float dist = fminf((float)k * br->ds, (float)(br->n - k) * br->ds);
        float w = 1.0f - smooth01(dist / 60.0f);
        br->S[k].bank = lerpf(own, q.bank, w);
    }
    /* attributes */
    int region = T->region;
    for (int k = 0; k <= br->n; k++) {
        Smp *s = &br->S[k];
        s->flags = B->flags; s->xf = 0;
        s->sl = (uint8_t)(B->side_l ? B->side_l : T->side_l); s->sr = (uint8_t)(B->side_r ? B->side_r : T->side_r);
        if (B->side_l == 0 && B->side_r == 0) { s->sl = (uint8_t)T->side_l; s->sr = (uint8_t)T->side_r; }
        s->prof = (uint8_t)pi; s->kit = ST[0].S[0].kit;
        s->nl = (float)P->nl; s->nr = (float)P->nr; s->lw = P->lane_w; s->mh = 0; s->med = BR_MED_NONE;
        s->pkl = P->park_l; s->pkr = P->park_r; s->pf = P->flags | PF_KEEPDIR;
        s->dl = 1; s->dr = 1;
        s->el = 0; s->er = s->nr * s->lw + s->pkr;
        s->wl = 0 + P->sh_l; s->wr = s->er + P->sh_r;
        int el = P->edge_l, er = P->edge_r;
        if (el == EDGE_AUTO) el = (region == BR_REGION_CITY) ? EDGE_JERSEY : EDGE_BEAM;
        if (er == EDGE_AUTO) er = (region == BR_REGION_CITY) ? EDGE_JERSEY : EDGE_BEAM;
        s->ed_l = (uint8_t)el; s->ed_r = (uint8_t)er;
    }
    /* gore: the left side faces the spine while the roads are less than GORE_W apart */
    for (int k = 0; k <= br->n; k++) {
        float t = (float)k / (float)br->n;
        float sep = knots_eval(B->offs, B->noffs, t);
        if (sep < GORE_W) { br->S[k].xf |= XF_GORE_L | XF_OPEN_L; br->S[k].wl = 40.0f; br->S[k].flags |= BR_TF_FORK; }
    }
    NST++;
    /* the spine side: exit lane before the gore, open edge along the wedge, entry lane after the merge */
    int ia = (int)a, ib = (int)b;
    float wlane = (float)ext * PROFS[ST[0].S[ia].prof].lane_w;
    for (int k = (int)(a - FORK_TAPER); k <= ia + 200; k++) {
        if (k < 0 || k >= sp->n) continue;
        Smp *s = &sp->S[k];
        if (k < ia) {
            float w = smooth01(((float)k - (a - FORK_TAPER)) / FORK_TAPER);
            s->nr += (float)ext * w; s->er += wlane * w;
            s->xf |= XF_TAPER_R; s->flags |= BR_TF_FORK;
            s->wr += wlane * w;
        } else {
            float t = (float)(k - ia) / (b - a), tt = t * (float)br->n / (float)br->n;
            if (knots_eval(B->offs, B->noffs, tt) < GORE_W && k < ia + 200) { s->xf |= XF_OPEN_R | XF_GORE_R; s->wr = s->er + 30.0f; s->flags |= BR_TF_FORK; }
        }
    }
    for (int k = ib - 200; k <= (int)(b + FORK_TAPER); k++) {
        if (k < 0 || k >= sp->n) continue;
        Smp *s = &sp->S[k];
        if (k < ib) {
            float t = (float)(k - ia) / (b - a);
            if (knots_eval(B->offs, B->noffs, t) < GORE_W && k > ib - 200) { s->xf |= XF_OPEN_R | XF_GORE_R; s->wr = s->er + 30.0f; s->flags |= BR_TF_FORK; }
        } else {
            float w = 1.0f - smooth01(((float)k - b) / FORK_TAPER);
            s->nr += (float)ext * w; s->er += wlane * w;
            s->xf |= XF_TAPER_R; s->flags |= BR_TF_FORK;
            s->wr += wlane * w;
        }
    }
    for (int k = ia; k <= ib; k++)                                  /* the whole fork zone is flagged: track.c lays the ground between and beside the two roads */
        if (k >= 0 && k < sp->n) sp->S[k].flags |= BR_TF_FORK;
}

void trk_build_branches(const WTrackDef *T)
{
    TStrand *sp = &ST[0];
    flatten_spine(T);
    float *er0 = malloc(sizeof(float) * (size_t)(sp->n + 2));
    if (!er0) pg_fatal("track: out of memory (er0)");
    for (int k = 0; k <= sp->n; k++) er0[k] = sp->S[k < sp->n || !sp->closed ? k : 0].er;
    for (int i = 0; i < T->nbr; i++) build_one_branch(T, i, er0);
    free(er0);
}

/* ---------------------------------------------------------------- junctions */
void trk_build_junctions(const WTrackDef *T)
{
    TStrand *sp = &ST[0];
    NJN = 0;
    for (int j = 0; j < T->njn && NJN < 4 && NST < TS_MAX; j++) {
        const WJunc *J = &T->jn[j];
        float sj = rel(J->s);
        if (sj < 60.0f || sj > (float)sp->n - 60.0f) { if (!sp->closed || ranged()) continue; }
        BR_TrackPoint c; trk_point(sp, sj, &c);
        float half = J->half_len > 0 ? J->half_len : 240.0f;
        int pi = J->prof >= 0 && J->prof < NPROF ? J->prof : 0;
        const WProfile *P = &PROFS[pi];
        int nseg = (int)ceilf(2.0f * half / BR_SEG_LEN);
        TStrand *cs = &ST[NST];
        memset(cs, 0, sizeof *cs);
        cs->kind = TK_CROSS; cs->closed = 0; cs->nseg = nseg; cs->n = nseg * (int)BR_SEG_LEN;
        cs->S = calloc((size_t)cs->n + 2, sizeof(Smp));
        if (!cs->S) pg_fatal("track: out of memory (cross street)");
        cs->base = (float)NST * STRIDE;
        cs->ds = 2.0f * half / (float)cs->n;
        cs->junction = NJN;
        float ang = (J->angle > 20.0f ? J->angle : 90.0f) * PG_PI / 180.0f;
        float h0 = atan2f(c.tan.x, -c.tan.z), hc = h0 + ang;
        float dx = sinf(hc), dz = -cosf(hc);
        float tn = (float)cs->n * 0.5f * cs->ds;
        int region = T->region;
        for (int k = 0; k <= cs->n; k++) {
            Smp *s = &cs->S[k];
            float u = (float)k * cs->ds - tn;
            s->x = c.pos.x + dx * u; s->z = c.pos.z + dz * u; s->y = c.pos.y; s->tx = dx; s->tz = dz;
            s->curv = 0; s->slope = 0; s->bank = 0;
            s->flags = BR_TF_JUNCTION; s->xf = 0;
            s->sl = s->sr = (uint8_t)(region == BR_REGION_CITY ? BR_SIDE_CITY : T->side_l);
            s->prof = (uint8_t)pi; s->kit = sp->S[(int)sj].kit;
            s->nl = (float)P->nl; s->nr = (float)P->nr; s->lw = P->lane_w; s->mh = 0.5f * P->med_w; s->med = P->med;
            s->pkl = P->park_l; s->pkr = P->park_r; s->pf = P->flags | PF_KEEPDIR; s->dl = -1; s->dr = 1;
            if (P->nl == 0) s->dl = 1;
            s->el = -(s->mh + s->nl * s->lw + s->pkl); s->er = s->mh + s->nr * s->lw + s->pkr;
            if (P->nl == 0) { s->el = 0; s->mh = 0; }
            s->wl = -s->el + (P->sh_l > 0 ? P->sh_l : trk_edge_default_sh(P->edge_l)); s->wr = s->er + (P->sh_r > 0 ? P->sh_r : trk_edge_default_sh(P->edge_r));
            int el = P->edge_l, er = P->edge_r;
            if (el == EDGE_AUTO) el = EDGE_KERB;
            if (er == EDGE_AUTO) er = EDGE_KERB;
            s->ed_l = (uint8_t)el; s->ed_r = (uint8_t)er;
        }
        TJunc *jn = &JN[NJN];
        memset(jn, 0, sizeof *jn);
        jn->strand = NST; jn->s = sj; jn->angle = J->angle > 20.0f ? J->angle : 90.0f; jn->half_len = half;
        jn->cycle = J->cycle > 0 ? J->cycle : 20.0f; jn->cross_green = J->cross_green > 0 ? J->cross_green : 6.0f;
        jn->cs0 = (float)cs->n * 0.5f; jn->prof = pi; jn->pos = c.pos;
        float sn = sinf(ang);
        if (sn < 0.3f) sn = 0.3f;
        jn->foot_l = c.el / sn / cs->ds; jn->foot_r = c.er / sn / cs->ds;
        float cwid = fmaxf(fabsf(cs->S[0].el), cs->S[0].er);
        jn->spine_half = cwid / sn + 0.5f;
        /* open the route's kerbs and barriers over the cross street (+ corner), mark the box */
        float open_h = jn->spine_half + 7.0f;
        for (int o = -(int)open_h - 2; o <= (int)open_h + 2; o++) {
            int k = (int)sj + o;
            if (k < 0 || k >= sp->n) continue;
            Smp *s = &sp->S[k];
            if (fabsf((float)o) <= open_h) { s->xf |= XF_OPEN_L | XF_OPEN_R; s->wl = -s->el + 30.0f; s->wr = s->er + 30.0f; s->flags |= BR_TF_JUNCTION; }
            if (fabsf((float)o) <= jn->spine_half) s->xf |= XF_JUNC;
        }
        /* open the cross street's own edges where it enters the route's area */
        float wide = fmaxf(c.wall_l, c.wall_r) + 7.0f;
        for (int k = 0; k <= cs->n; k++) {
            float u = fabsf((float)k - jn->cs0) * cs->ds;
            Smp *s = &cs->S[k];
            if (u * sn <= wide) { s->xf |= XF_OPEN_L | XF_OPEN_R; s->wl = -s->el + 30.0f; s->wr = s->er + 30.0f; }
            if (u * sn <= fmaxf(-c.el, c.er) + 0.2f) s->xf |= XF_JUNC;
        }
        NST++; NJN++;
    }
}

/* ---------------------------------------------------------------- crossings */
void trk_build_crossings(const WTrackDef *T)
{
    for (int i = 0; i < T->nxg; i++) {
        float so = rel(T->xg[i].s_over), su = rel(T->xg[i].s_under);
        TStrand *sp = &ST[0];
        if (so < 10 || so > (float)sp->n - 10 || su < 10 || su > (float)sp->n - 10) continue;
        BR_TrackPoint po, pu; trk_point(sp, so, &po); trk_point(sp, su, &pu);
        float sn = fabsf(po.tan.x * pu.tan.z - po.tan.z * pu.tan.x);
        if (sn < 0.3f) sn = 0.3f;
        float hl = (fmaxf(pu.wall_l, pu.wall_r) + 9.0f) / sn + 6.0f;
        for (int o = -(int)hl; o <= (int)hl; o++) {
            int k = (int)so + o;
            if (k >= 0 && k < sp->n) { Smp *s = &sp->S[k]; s->flags |= BR_TF_BRIDGE | BR_TF_OVER; s->xf |= XF_OVER; s->sl = s->sr = BR_SIDE_NONE; if (T->nprof) s->wl = -s->el + 1.2f, s->wr = s->er + 1.2f; }
        }
        float hu = (fmaxf(po.wall_l, po.wall_r) + 9.0f) / sn + 10.0f;
        for (int o = -(int)hu; o <= (int)hu; o++) {
            int k = (int)su + o;
            if (k >= 0 && k < sp->n) { sp->S[k].flags |= BR_TF_UNDER; sp->S[k].xf |= XF_UNDER; }
        }
    }
}

/* ---------------------------------------------------------------- reversal bookkeeping */
void trk_reverse_extras(float L)
{
    for (int i = 1; i < NST; i++) {
        TStrand *st = &ST[i];
        if (st->kind == TK_BRANCH) { float a = L - st->pb, b = L - st->pa; st->pa = a; st->pb = b; st->side = -st->side; }
    }
    for (int j = 0; j < NJN; j++) {
        JN[j].s = L - JN[j].s;
        float n = (float)ST[JN[j].strand].n;
        JN[j].cs0 = n - JN[j].cs0;
        float fl = JN[j].foot_l, fr = JN[j].foot_r;
        JN[j].foot_l = -fr; JN[j].foot_r = -fl;
        JN[j].angle = 180.0f - JN[j].angle;
    }
    for (int i = 0; i < NOV; i++) { float a = L - OVT[i].s1, b = L - OVT[i].s0; OVT[i].s0 = a; OVT[i].s1 = b; }
}

int trk_in_junction(int strand, float local, float margin)
{
    for (int j = 0; j < NJN; j++) {
        const TJunc *J = &JN[j];
        if (strand == 0 && fabsf(local - J->s) <= J->spine_half + margin) return j + 1;
        if (strand == J->strand) {
            float sn = sinf(J->angle * PG_PI / 180.0f); if (sn < 0.3f) sn = 0.3f;
            float u = (local - J->cs0) * ST[J->strand].ds * sn;
            if (u >= JN[j].foot_l * ST[J->strand].ds * sn - margin && u <= JN[j].foot_r * ST[J->strand].ds * sn + margin) return j + 1;
        }
    }
    return 0;
}

/* ---------------------------------------------------------------- queries */
int br_junction_count(void) { return NJN; }

int br_junction(int i, BR_Junction *o)
{
    if (i < 0 || i >= NJN) return 0;
    const TJunc *J = &JN[i];
    const TStrand *cs = &ST[J->strand];
    memset(o, 0, sizeof *o);
    o->index = i; o->strand = J->strand; o->s = J->s; o->pos = J->pos; o->angle = J->angle;
    o->cross_s = cs->base + J->cs0; o->cross_s0 = cs->base; o->cross_s1 = cs->base + (float)cs->n;
    o->conflict_a = cs->base + J->cs0 + J->foot_l; o->conflict_b = cs->base + J->cs0 + J->foot_r;
    float sn = sinf(J->angle * PG_PI / 180.0f); if (sn < 0.3f) sn = 0.3f;
    float stop = (fmaxf(-ST[0].S[(int)J->s].el, ST[0].S[(int)J->s].er) + 3.0f) / sn / cs->ds;
    o->stop_a = cs->base + J->cs0 - stop; o->stop_b = cs->base + J->cs0 + stop;
    const Smp *m = &cs->S[(int)J->cs0];
    o->lanes_a = (int)(m->nr + 0.001f); o->lanes_b = (int)(m->nl + 0.001f);
    o->cycle = J->cycle; o->cross_green = J->cross_green;
    o->half_width = 0.5f * (m->er - m->el);
    return 1;
}

int br_junction_ahead(float s, float max_dist)
{
    float p = br_track_progress(s);
    int best = -1; float bd = max_dist;
    for (int j = 0; j < NJN; j++) {
        float d = JN[j].s - p;
        if (d < 0) d += (float)ST[0].n;
        if (d <= bd) { bd = d; best = j; }
    }
    return best;
}

int br_junction_signal(int i, float t)
{
    if (i < 0 || i >= NJN) return 0;
    const TJunc *J = &JN[i];
    float ph = fmodf(t, J->cycle); if (ph < 0) ph += J->cycle;
    float g = J->cross_green, am = 1.5f, rg = J->cycle - 2.0f * am - g;
    if (ph < rg) return 0;
    if (ph < rg + am) return 1;
    if (ph < rg + am + g) return 2;
    return 3;
}

int br_junction_paths(int i, BR_XPath *out, int max)
{
    if (i < 0 || i >= NJN) return 0;
    const TJunc *J = &JN[i];
    const TStrand *cs = &ST[J->strand];
    const Smp *m = &cs->S[(int)J->cs0];
    int n = 0;
    float lw = m->lw;
    for (int k = 0; k < (int)(m->nr + 0.001f) && n < max; k++) {
        out[n].d = m->mh + (k + 0.5f) * lw; out[n].dir = 1;
        out[n].s_enter = cs->base + 2.0f; out[n].s_exit = cs->base + (float)cs->n - 2.0f; out[n].width = lw; out[n].strand = J->strand; n++;
    }
    for (int k = 0; k < (int)(m->nl + 0.001f) && n < max; k++) {
        out[n].d = -(m->mh + (k + 0.5f) * lw); out[n].dir = -1;
        out[n].s_enter = cs->base + (float)cs->n - 2.0f; out[n].s_exit = cs->base + 2.0f; out[n].width = lw; out[n].strand = J->strand; n++;
    }
    return n;
}

int br_track_branch_count(void) { int c = 0; for (int i = 1; i < NST; i++) if (ST[i].kind == TK_BRANCH) c++; return c; }

/* a one-way branch whose lanes all run against the direction of play (a right fork driven in reverse is a left road that flows towards the player) */
static int branch_wrong_way(const TStrand *st)
{
    const Smp *m = &st->S[st->n / 2];
    return !((m->nr > 0.5f && m->dr > 0) || (m->nl > 0.5f && m->dl > 0));
}

int br_track_branch(int i, BR_Branch *o)
{
    int c = 0;
    for (int k = 1; k < NST; k++) {
        if (ST[k].kind != TK_BRANCH) continue;
        if (c++ != i) continue;
        const TStrand *st = &ST[k];
        memset(o, 0, sizeof *o);
        o->strand = k; o->s_from = st->pa; o->s_to = st->pb; o->len = (float)st->n * st->ds; o->side = st->side > 0 ? 1 : -1;
        o->lanes = (int)(st->S[st->n / 2].nr + st->S[st->n / 2].nl + 0.001f);
        o->open_traffic = st->open_traffic && !branch_wrong_way(st); o->closed_race = st->closed_race || branch_wrong_way(st);
        o->s_enter = st->base; o->s_exit = st->base + (float)st->n;
        o->d_enter = st->S[0].er > 0 ? 0.0f : 0.0f;
        BR_TrackPoint p; trk_point(&ST[0], st->pa, &p);
        PG_V3 h = pg_v3_norm(pg_v3(-p.tan.z, 0, p.tan.x));
        float dx = st->S[0].x - p.pos.x, dz = st->S[0].z - p.pos.z;
        float lat = dx * h.x + dz * h.z;
        o->d_enter = lat + 0.5f * st->S[0].lw;
        if (st->side < 0) o->d_enter = lat - 0.5f * st->S[0].lw;
        return 1;
    }
    return 0;
}

int br_track_fork_ahead(float s, float max_dist, BR_Branch *out)
{
    float p = br_track_progress(s);
    int best = -1; float bd = max_dist; BR_Branch tmp, bb;
    for (int i = 0; br_track_branch(i, &tmp); i++) {
        float d = tmp.s_from - p;
        if (ST[0].closed && d < 0) d += (float)ST[0].n;
        if (d >= 0 && d <= bd) { bd = d; best = i; bb = tmp; }
    }
    if (best < 0) return 0;
    if (out) *out = bb;
    return 1;
}

/* Which branches a lookahead follows is part of the QUERY, not of the world: a BR_RoutePref mask (bit k = take the branch of strand k) travels with
 * br_track_at_pref / br_track_norm_pref.  The old br_track_route_prefer() only edits the default mask that plain queries use (the BR_TAKEFORK
 * dev switch); nothing in the race code depends on it, so two planners can look down different sides of the same fork in one tick. */
static BR_RoutePref g_default_pref, g_query_pref;
static int g_query_on;
void br_track_route_prefer(int k, int take) { if (k > 0 && k < TS_MAX) g_default_pref = take ? (g_default_pref | (1u << k)) : (g_default_pref & ~(1u << k)); }
int  br_track_route_taken(int k) { return trk_route_prefer(k); }
int  trk_route_prefer(int k)
{
    BR_RoutePref m = g_query_on ? g_query_pref : g_default_pref;
    return k > 0 && k < NST && ((m >> k) & 1u) && ST[k].kind == TK_BRANCH && !branch_wrong_way(&ST[k]);
}
void trk_route_prefer_clear(void) { g_default_pref = 0; g_query_on = 0; }
/* run one query under a preference mask (no threads: a scoped override of the default) */
static BR_RoutePref pref_push(BR_RoutePref m, int *was) { BR_RoutePref old = g_query_pref; *was = g_query_on; g_query_pref = m; g_query_on = 1; return old; }
static void pref_pop(BR_RoutePref old, int was) { g_query_pref = old; g_query_on = was; }
void br_track_at_pref(float s, BR_RoutePref m, BR_TrackPoint *out)
{
    int was; BR_RoutePref old = pref_push(m, &was);
    br_track_at(s, out);
    pref_pop(old, was);
}
float br_track_norm_pref(float s, BR_RoutePref m)
{
    int was; BR_RoutePref old = pref_push(m, &was);
    float r = trk_norm(s);
    pref_pop(old, was);
    return r;
}
BR_RoutePref br_track_route_mask(void) { return g_default_pref; }
/* may a race car be on this strand: the spine, or a branch that is open to the race and not a wrong-way one (never a cross street) */
int trk_strand_race_ok(int k)
{
    if (k < 0 || k >= NST) return 0;
    if (ST[k].kind == TK_MAIN) return 1;
    return ST[k].kind == TK_BRANCH && !ST[k].closed_race && !branch_wrong_way(&ST[k]);
}

/* ---------------------------------------------------------------- over / under painter order */
static struct { int over, under; } XP[64];
static int NXP;

int trk_junction_of_seg(int seg)
{
    int k = SEG_STR[seg];
    for (int j = 0; j < NJN; j++) {
        if (k == JN[j].strand) return j;
        if (k == 0) { float sm = (float)SEG_K0[seg] + 12.0f; if (fabsf(sm - JN[j].s) < 12.0f + JN[j].spine_half) return j; }
    }
    return -1;
}

/* pairs of dense segments (upper road, lower road) whose footprints overlap in plan */
void trk_xing_pairs_build(void)
{
    NXP = 0;
    for (int i = 0; i < NSEGS; i++) {
        const Smp *a = &ST[SEG_STR[i]].S[SEG_K0[i] + 12];
        if (!(a->xf & XF_OVER)) continue;
        for (int j = 0; j < NSEGS; j++) {
            const Smp *b = &ST[SEG_STR[j]].S[SEG_K0[j] + 12];
            if (!(b->xf & XF_UNDER) || j == i) continue;
            if (hypotf(a->x - b->x, a->z - b->z) < 40.0f && fabsf(a->y - b->y) > 2.0f && NXP < 64) { XP[NXP].over = i; XP[NXP].under = j; NXP++; }
        }
    }
}

/* the list is far to near.  For every pair on screen the road the eye is above is drawn last (it is the nearer one to the eye) */
int trk_xing_adjust(int n, int *seg, float *dist, float eye_y)
{
    int fixed = 0;
    for (int p = 0; p < NXP; p++) {
        int io = -1, iu = -1;
        for (int i = 0; i < n; i++) { if (seg[i] == XP[p].over) io = i; if (seg[i] == XP[p].under) iu = i; }
        if (io < 0 || iu < 0) continue;
        float yo = ST[SEG_STR[XP[p].over]].S[SEG_K0[XP[p].over] + 12].y;
        int want_over_first = eye_y < yo - 1.0f;            /* eye below the deck: the lower road is nearer to the eye, so draw the deck first */
        int over_first = io < iu;
        if (over_first != want_over_first) {
            int t = seg[io]; seg[io] = seg[iu]; seg[iu] = t;
            float d = dist[io]; dist[io] = dist[iu]; dist[iu] = d; fixed++;
        }
    }
    return fixed;
}

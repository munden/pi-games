/* cars.c - vehicle models and drawing (T5).  Sixteen vehicles: eight race cars (models 0..7) and eight traffic vehicles (8..15),
 * built from section tables (art_car.c, art_traffic.c) by the loft builder (art_veh.c) and painted by art_tex.c.
 * Each vehicle has a full mesh, separate detachable panels, a dark inner filler, spinning/steering wheels and a cheap second LOD.
 * Everything is built once in br_paint_init (the atlas is filled there) and freed in br_cars_shutdown.
 */
#include "art.h"

#include <stdlib.h>
#include <string.h>

#define NMODEL BR_NUM_MODELS_ALL
#define LOD1_DIST 48.0f

static VMesh vm[NMODEL];
static const VDef *vd[NMODEL];
static PG_Tex vtex[NMODEL][4];
static PG_Tex dtex[2];
static PG_Tex shadow_tex;
static int atlas_px, n_tex;
static float dmg[BR_MAX_CARS];
static unsigned miss[BR_MAX_CARS];
static float night_level = 0.25f;
static int tris_frame, cars_frame;
static int showroom[16], n_show;

/* ---------------------------------------------------------------- init */
static PG_Tex add_tex(PG_Image *im)
{
    PG_Tex t = pg3d_texture(im);
    atlas_px += (im->w + 2) * (im->h + 2);
    n_tex++;
    return t;
}

void art_cars_paint(void)
{
    atlas_px = 0; n_tex = 0;
    for (int i = 0; i < NMODEL; i++) {
        vd[i] = i < BR_NUM_RACE_MODELS ? art_car_def(i) : art_traffic_def(i - BR_NUM_RACE_MODELS);
        art_veh_build(vd[i], &vm[i]);
        for (int v = 0; v < vd[i]->nvar; v++) {
            PG_Image *im = art_veh_paint(vd[i], &vm[i], v);
            pg_img_ps1(im);
            vtex[i][v] = add_tex(im);
            pg_img_free(im);
        }
    }
    PG_Image *o = art_veh_damage_overlay(&ART_LAY_CAR);
    dtex[0] = add_tex(o); pg_img_free(o);
    o = art_veh_damage_overlay(&ART_LAY_SMALL);
    dtex[1] = add_tex(o); pg_img_free(o);
    /* soft rounded shadow */
    PG_Image *s = pg_img_new(32, 64, 0x00000000u);
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 32; i++) {
            float x = ((float)i + 0.5f - 16.0f) / 16.0f, y = ((float)j + 0.5f - 32.0f) / 32.0f;
            float dx = fmaxf(fabsf(x) - 0.45f, 0.0f), dy = fmaxf(fabsf(y) - 0.60f, 0.0f);
            float d = sqrtf(dx * dx * 4.0f + dy * dy * 1.6f);
            float a = 1.0f - d * 1.55f;
            a = a < 0 ? 0 : a > 1 ? 1 : a;
            a = a * a * (3.0f - 2.0f * a);
            s->px[j * 32 + i] = PG_ARGB((uint32_t)(a * 255.0f), 0, 0, 0);
        }
    shadow_tex = add_tex(s); pg_img_free(s);
    pg_log("art: %d vehicle textures, atlas px used %d (%.1f%% of 1024x1024)", n_tex, atlas_px, 100.0f * (float)atlas_px / (1024.0f * 1024.0f));
}

void art_cars_free(void)
{
    for (int i = 0; i < NMODEL; i++) art_veh_free(&vm[i]);
}

const VMesh *art_vmesh(int model) { return &vm[model < 0 || model >= NMODEL ? 0 : model]; }
const VDef *art_vdef(int model) { return vd[model < 0 || model >= NMODEL ? 0 : model]; }
PG_Tex art_vtex(int model, int paint)
{
    model = model < 0 || model >= NMODEL ? 0 : model;
    int n = vd[model]->nvar > 0 ? vd[model]->nvar : 1;
    paint = ((paint % n) + n) % n;
    return vtex[model][paint];
}
PG_Tex art_damage_tex(int model) { return dtex[vd[model < 0 || model >= NMODEL ? 0 : model]->lay == &ART_LAY_CAR ? 0 : 1]; }

/* ---------------------------------------------------------------- queries */
int br_cars_model_count(void) { return NMODEL; }
const char *br_cars_model_name(int model) { return art_vdef(model)->name; }
int br_cars_model_class(int model)
{
    model = model < 0 || model >= NMODEL ? 0 : model;
    return model < BR_NUM_RACE_MODELS ? vd[model]->cls : -1;
}
int br_cars_paints(int model) { return art_vdef(model)->nvar; }
void br_cars_dims(int model, float *half_len, float *half_wid, float *height)
{
    const VMesh *m = art_vmesh(model);
    if (half_len) *half_len = 0.5f * (m->zmax - m->zmin);
    if (half_wid) *half_wid = m->wm;
    if (height) *height = m->hs - 0.06f;
}
int br_cars_lod_tris(int model, int lod) { const VMesh *m = art_vmesh(model); return lod ? m->tris_total1 : m->tris_total; }

void br_cars_set_damage(int car, float damage, unsigned missing)
{
    if (car < 0 || car >= BR_MAX_CARS) return;
    dmg[car] = damage < 0 ? 0 : damage > 1 ? 1 : damage;
    miss[car] = missing;
}
float br_cars_damage(int car) { return car >= 0 && car < BR_MAX_CARS ? dmg[car] : 0.0f; }
unsigned br_cars_missing(int car) { return car >= 0 && car < BR_MAX_CARS ? miss[car] : 0u; }
void br_cars_set_night(float n) { night_level = n < 0 ? 0 : n > 1 ? 1 : n; }
float br_cars_night(void) { return night_level; }
int br_cars_tris_frame(void) { return tris_frame; }
int br_cars_drawn_frame(void) { return cars_frame; }

int br_cars_panel(int model, int paint, int part, BR_Panel *out)
{
    const VMesh *m = art_vmesh(model);
    const VDef *d = art_vdef(model);
    if (!out || part < 0 || part >= 10) return 0;
    out->tex = art_vtex(model, paint);
    out->tris = 0;
    if (part < AP_PANELS) {
        if (!m->panel[part]) return 0;
        out->mesh = m->panel[part]; out->centre = m->pcentre[part];
    } else {
        int w = part - AP_PANELS;                      /* 0 FL 1 FR 2 RL 3 RR */
        int ax = w < 2 ? 0 : d->nax - 1;
        out->mesh = m->wheel[w & 1];
        out->centre = pg_v3((w & 1) ? d->axx[ax] : -d->axx[ax], d->wheel_r, d->axz[ax]);
    }
    float r2 = 0;
    for (int i = 0; i < out->mesh->nv; i++) {
        const PG_Vertex *v = &out->mesh->v[i];
        float q = v->x * v->x + v->y * v->y + v->z * v->z;
        if (q > r2) r2 = q;
    }
    out->radius = sqrtf(r2);
    out->tris = out->mesh->ni / 3;
    return 1;
}

PG_V3 br_cars_point(const BR_Car *c, float lx, float ly, float lz)
{
    PG_M4 m;
    br_car_matrix(c, &m);
    return pg_m4_apply(&m, pg_v3(lx, ly, lz));
}
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static int model_of(const BR_Car *c) { return c->model < 0 || c->model >= NMODEL ? 0 : c->model; }
void br_cars_exhaust(const BR_Car *c, PG_V3 out[2])
{
    const VDef *d = art_vdef(model_of(c));
    const ASec *t = &d->sec[d->nsec - 1];
    float x = d->exh_x > 0 ? d->exh_x : 0.4f;
    out[0] = br_cars_point(c, -x, t->ys + 0.12f, t->z + 0.05f);
    out[1] = br_cars_point(c, x, t->ys + 0.12f, t->z + 0.05f);
}
void br_cars_wheel(const BR_Car *c, int wheel, PG_V3 *pos)
{
    const VDef *d = art_vdef(model_of(c));
    int w = wheel & 3, ax = w < 2 ? 0 : d->nax - 1;
    *pos = br_cars_point(c, (w & 1) ? d->axx[ax] : -d->axx[ax], 0.0f, d->axz[ax]);
}
int br_cars_tris(void) { return art_vmesh(0)->tris_total; }

/* ---------------------------------------------------------------- drawing */
static void draw_body(const VMesh *m, PG_Tex tex, const PG_M4 *M, PG_Color tint, unsigned missing, int lod, unsigned flags)
{
    if (lod) { pg3d_mesh(m->lod1, tex, M, tint, flags); tris_frame += m->tris_lod1; return; }
    if (!(missing & 63u)) { pg3d_mesh(m->full, tex, M, tint, flags); tris_frame += m->tris_full; return; }
    pg3d_mesh(m->hull, tex, M, tint, flags);
    tris_frame += m->hull->ni / 3;
    for (int p = 0; p < AP_PANELS; p++) {
        if ((missing & (1u << p)) || !m->panel[p]) continue;
        PG_M4 mp = pg_m4_mul(*M, pg_m4_translate(m->pcentre[p].x, m->pcentre[p].y, m->pcentre[p].z));
        pg3d_mesh(m->panel[p], tex, &mp, tint, flags);
        tris_frame += m->panel[p]->ni / 3;
    }
    if (m->inner) { pg3d_mesh(m->inner, tex, M, tint, flags); tris_frame += m->inner->ni / 3; }
}

void br_cars_draw_init(BR_CarDraw *cd, const BR_Car *c, const PG_M4 *m)
{
    memset(cd, 0, sizeof *cd);
    cd->model = model_of(c);
    cd->paint = c->paint;
    cd->damage = dmg[c->index & (BR_MAX_CARS - 1)];
    cd->missing = miss[c->index & (BR_MAX_CARS - 1)];
    cd->brake = (c->flags & BR_CF_BRAKING) ? 1.0f : 0.0f;
    cd->reverse = (c->flags & BR_CF_REVERSE) ? 1.0f : 0.0f;
    cd->headlight = night_level;
    cd->boost_fx = c->boost_fx;
    cd->wheel_rot = c->wheel_rot;
    cd->steer = c->steer_vis;
    cd->lod = -1;
    cd->tint = pg_rgb(255, 255, 255);
    cd->matrix = m;
    cd->signal = br_traffic_signal(c->index);                /* a traffic car about to change lane shows its indicator (traffic.c owns the state) */
}

void br_cars_draw_ex(const BR_CarDraw *cd)
{
    int model = cd->model < 0 || cd->model >= NMODEL ? 0 : cd->model;
    const VMesh *m = &vm[model];
    const VDef *d = vd[model];
    const PG_M4 *M = cd->matrix;
    PG_V3 org = pg_v3(M->m[12], M->m[13], M->m[14]);
    const BR_View *v = br_view();
    PG_V3 dv = pg_v3_sub(org, v->eye);
    float dist = pg_v3_len(dv);
    if (dist > BR_DRAW_DIST + 30.0f) return;
    int lod = cd->lod >= 0 ? cd->lod : (dist > LOD1_DIST ? 1 : 0);
    int big = d->cls >= 4 && model >= BR_NUM_RACE_MODELS;
    if (big && cd->lod < 0 && dist < 70.0f) lod = 0;
    PG_Tex tex = art_vtex(model, cd->paint);
    float dm = cd->damage < 0 ? 0 : cd->damage > 1 ? 1 : cd->damage;
    float k = 1.0f - 0.38f * dm;
    PG_Color tint = pg_rgba((uint8_t)(cd->tint.r * k), (uint8_t)(cd->tint.g * (1.0f - 0.42f * dm)), (uint8_t)(cd->tint.b * (1.0f - 0.46f * dm)), cd->tint.a);
    cars_frame++;
    draw_body(m, tex, M, tint, cd->missing, lod, 0);
    if (dm > 0.04f && !lod) {
        PG_Color ot = pg_rgba(255, 255, 255, (uint8_t)(255.0f * fminf(1.0f, dm * 1.25f)));
        draw_body(m, art_damage_tex(model), M, ot, cd->missing, 0, 0);
    }
    /* wheels */
    int fl = lod ? 1 : 0;
    PG_Mesh *wl = fl ? m->wheel1[0] : m->wheel[0], *wr = fl ? m->wheel1[1] : m->wheel[1];
    int wt = fl ? m->tris_wheel1 : m->tris_wheel;
    PG_M4 spin = pg_m4_rot_x(-cd->wheel_rot);
    for (int a = 0; a < d->nax; a++)
        for (int s = 0; s < 2; s++) {
            int idx = a == 0 ? s : (a == d->nax - 1 ? 2 + s : -1);
            if (idx >= 0 && (cd->missing & (64u << idx))) continue;
            PG_M4 w = pg_m4_translate(s ? d->axx[a] : -d->axx[a], d->wheel_r, d->axz[a]);
            if (a == 0) w = pg_m4_mul(w, pg_m4_rot_y(-cd->steer));
            w = pg_m4_mul(*M, pg_m4_mul(w, spin));
            pg3d_mesh(s ? wr : wl, tex, &w, tint, 0);
            tris_frame += wt;
        }
    /* lights.  Tail lamps are always faintly lit, bright on the brakes; head lamps scale with the night level. */
    if (dist < 330.0f) {
        float hl = cd->headlight, br = 0.18f + 0.82f * cd->brake;
        /* additive glows are not hidden by the body: a lamp only shines toward the side it faces (head lamps forward, tail lamps backward),
         * so the camera behind a car sees its tail lamps and never the head lamps through the roof */
        PG_V3 fwd3 = pg_v3_norm(pg_v3_sub(pg_m4_apply(M, pg_v3(0, 0, -1)), org));
        float lsz = (0.75f + 0.45f * hl) * fmaxf(d->lamp_w, d->lamp_h);        /* a glow no bigger than the painted lamp (the halo grows with distance in fx.c) */
        if (hl > 0.25f && dist < 85.0f) {         /* night: head lamps throw a pool on the road ahead, the tail lamps a red wash behind */
            PG_V3 gf = pg_v3(fwd3.x, 0, fwd3.z);
            float gl = sqrtf(gf.x * gf.x + gf.z * gf.z);
            if (gl > 0.2f) {
                gf = pg_v3_scale(gf, 1.0f / gl);
                float fade = clamp01((85.0f - dist) / 35.0f);
                PG_V3 hp = pg_m4_apply(M, pg_v3(0, d->hl.y, d->hl.z)), tp = pg_m4_apply(M, pg_v3(0, d->tl.y, d->tl.z));
                if (model < BR_NUM_RACE_MODELS || !big) br_fx_roadglow(hp, gf, 24.0f, 3.4f, pg_rgb(255, 236, 180), 0.95f * hl * fade);
                br_fx_roadglow(tp, pg_v3_scale(gf, -1.0f), 7.0f, 2.2f, pg_rgb(255, 30, 20), (0.60f + 0.40f * cd->brake) * hl * fade);
            }
        }
        for (int s = -1; s <= 1; s += 2) {
            PG_V3 t = pg_m4_apply(M, pg_v3(s * d->tl.x, d->tl.y, d->tl.z));
            float tv = clamp01(-pg_v3_dot(pg_v3_norm(pg_v3_sub(v->eye, t)), fwd3) * 2.4f - 0.35f);       /* 1 seen from behind, 0 from the front */
            br_fx_light(t, lsz * (0.8f + 0.7f * cd->brake), pg_rgb(255, 28, 22), tv * br * (0.55f + 0.45f * (hl + cd->brake > 1 ? 1 : hl + cd->brake)));
            if (cd->reverse > 0.5f) {
                PG_V3 rv = pg_m4_apply(M, pg_v3(s * d->tl.x * 0.55f, d->tl.y - 0.02f, d->tl.z));
                br_fx_light(rv, lsz * 0.6f, pg_rgb(255, 255, 240), 0.95f * tv);
            }
            static int sig_hold = -9;                                                           /* dev: BR_SIGNALHOLD=-1/1 holds that indicator lit on every car (stills) */
            if (sig_hold == -9) sig_hold = getenv("BR_SIGNALHOLD") ? atoi(getenv("BR_SIGNALHOLD")) : 0;
            if ((sig_hold ? sig_hold == s : (cd->signal == s && fmodf(pg_time() * 2.0f, 1.0f) < 0.5f))) {                     /* the indicator: an amber lamp on the side it turns to, flashing at 2 Hz */
                PG_V3 ia = pg_m4_apply(M, pg_v3(s * (d->tl.x + 0.08f), d->tl.y + 0.1f, d->tl.z)), ih = pg_m4_apply(M, pg_v3(s * (d->hl.x + 0.05f), d->hl.y + 0.02f, d->hl.z));
                float iv = clamp01(-pg_v3_dot(pg_v3_norm(pg_v3_sub(v->eye, ia)), fwd3) * 2.4f - 0.35f);
                float fv = clamp01(pg_v3_dot(pg_v3_norm(pg_v3_sub(v->eye, ih)), fwd3) * 2.4f - 0.35f);
                br_fx_light(ia, lsz * 3.0f, pg_rgb(255, 170, 20), 1.0f * iv);
                br_fx_light(ia, lsz * 6.0f, pg_rgb(255, 130, 0), 0.6f * iv);
                br_fx_light(ih, lsz * 1.9f, pg_rgb(255, 160, 10), 1.0f * fv);
                br_fx_light(ih, lsz * 3.2f, pg_rgb(255, 120, 0), 0.4f * fv);
            }
            PG_V3 h = pg_m4_apply(M, pg_v3(s * d->hl.x, d->hl.y, d->hl.z));
            float hv = clamp01(pg_v3_dot(pg_v3_norm(pg_v3_sub(v->eye, h)), fwd3) * 2.4f - 0.35f);        /* 1 seen from the front */
            br_fx_light(h, lsz * (0.8f + 0.5f * hl), pg_rgb(255, 242, 205), hv * (0.30f + 0.70f * hl));
        }
    }
    if (cd->boost_fx > 0.02f && model < BR_NUM_RACE_MODELS && dist < 200.0f) {
        const ASec *t = &d->sec[d->nsec - 1];
        float x = d->exh_x > 0 ? d->exh_x : 0.4f;
        PG_V3 ex[2] = { pg_v3(-x, t->ys + 0.12f, t->z + 0.05f), pg_v3(x, t->ys + 0.12f, t->z + 0.05f) };
        br_fx_flames(M, ex, 2, cd->boost_fx);
    }
}

void br_cars_draw(const BR_Car *c)
{
    if (c->role == BR_ROLE_NONE) return;
    PG_M4 m;
    if (!br_crash_matrix(c, &m)) br_car_matrix(c, &m);                  /* a wreck: T4's exact rotation and squash; everything else: the car's own pose */
    BR_CarDraw cd;
    br_cars_draw_init(&cd, c, &m);
    {   /* the respawn ghost: see-through (T4's curve for the player, a steady half for ghosted rivals) */
        float ga = c->index == BR_PLAYER ? br_crash_ghost_alpha(c->index) : ((c->flags & BR_CF_GHOST) ? 0.55f : 1.0f);
        if (ga < 0.999f) cd.tint.a = (uint8_t)(255.0f * ga);
    }
    br_cars_draw_ex(&cd);
}

/* a quad lying on the road plane through `base` (normal n), centred at c + R*ox + F*oz, half sizes hw (right) and hl (forward), rotated with the car */
static void road_quad(PG_Tex tex, const BR_Car *c, PG_V3 n, float base_y, float ox, float oz, float hw, float hl, float lift, PG_Color col, unsigned fl, PG_V3 F, PG_V3 R)
{
    static const float qx[4] = { -1, 1, 1, -1 }, qz[4] = { 1, 1, -1, -1 }, qu[4] = { 0, 1, 1, 0 }, qv[4] = { 1, 1, 0, 0 };
    PG_Vertex vv[4];
    for (int i = 0; i < 4; i++) {
        float lx = ox + qx[i] * hw, lz = oz + qz[i] * hl;
        float dx = R.x * lx + F.x * lz, dz = R.z * lx + F.z * lz;
        float y = base_y - (n.x * dx + n.z * dz) / n.y + lift;
        vv[i] = (PG_Vertex){ c->pos.x + dx, y, c->pos.z + dz, 0, 1, 0, qu[i], qv[i], col };
    }
    pg3d_tri(tex, &vv[0], &vv[1], &vv[2], fl);
    pg3d_tri(tex, &vv[0], &vv[2], &vv[3], fl);
}

void br_cars_shadow(const BR_Car *c)
{
    if (c->role == BR_ROLE_NONE) return;
    const BR_View *view = br_view();
    float dx0 = c->pos.x - view->eye.x, dz0 = c->pos.z - view->eye.z;
    float d2 = dx0 * dx0 + dz0 * dz0;
    if (d2 > (BR_DRAW_DIST + 30.0f) * (BR_DRAW_DIST + 30.0f)) return;
    int model = model_of(c);
    const VMesh *m = &vm[model];
    const VDef *d = vd[model];
    BR_TrackPoint tp;
    br_track_at(c->s, &tp);
    PG_V3 n = tp.up;
    if (n.y < 0.5f) n = pg_v3(0, 1, 0);
    float hl = 0.5f * (m->zmax - m->zmin) * 1.04f + 0.10f, hw = m->wm * 1.02f + 0.10f;
    float gy = br_crash_ground_y(c);                                    /* a tumbling wreck: the shadow lies on the road, not under the hull */
    int wreck = (c->flags & BR_CF_WRECKED) != 0;
    float height = wreck ? fmaxf(0.0f, c->pos.y - gy) : 0.0f;
    if (wreck) { n = pg_v3(0, 1, 0); hl *= 1.0f + 0.05f * height; hw *= 1.0f + 0.05f * height; }
    float sy = sinf(c->yaw), cy = cosf(c->yaw);
    PG_V3 F = pg_v3(sy, 0, -cy), R = pg_v3(cy, 0, sy);
    float air = c->air_time > 0.05f ? 1.0f : 0.0f;
    float a = 0.74f - 0.28f * air;
    if (wreck) a = fmaxf(0.16f, 0.52f - 0.10f * height);
    float base_y = wreck ? gy : c->pos.y;
    float zc = 0.5f * (m->zmax + m->zmin);                              /* the mesh runs from zmin (nose, -z) to zmax; the footprint centre is its middle */
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    float fade = d2 > 250.0f * 250.0f ? 0.0f : d2 > 150.0f * 150.0f ? 1.0f - (sqrtf(d2) - 150.0f) / 100.0f : 1.0f;
    if (fade > 0.0f) {
        /* three layers: a wide soft penumbra, the footprint, and a dark core under the body; the tyres add four contact spots */
        PG_Color c1 = pg_rgba(255, 255, 255, (uint8_t)(255.0f * a * 0.55f * fade)), c2 = pg_rgba(255, 255, 255, (uint8_t)(255.0f * a * 0.80f * fade)), c3 = pg_rgba(255, 255, 255, (uint8_t)(255.0f * a * 0.70f * fade));
        road_quad(shadow_tex, c, n, base_y, 0, -zc, hw * 1.55f + 0.15f, hl * 1.30f + 0.2f, 0.032f, c1, fl, F, R);
        road_quad(shadow_tex, c, n, base_y, 0, -zc, hw * 1.22f, hl * 1.12f, 0.036f, c2, fl, F, R);
        road_quad(shadow_tex, c, n, base_y, 0, -zc, hw * 0.92f, hl * 0.92f, 0.040f, c3, fl, F, R);
        if (!wreck && !air && d2 < 90.0f * 90.0f) {
            PG_Color cw = pg_rgba(255, 255, 255, (uint8_t)(255.0f * 0.55f * fade));
            for (int w = 0; w < 4; w++) {
                int ax = w < 2 ? 0 : d->nax - 1;
                float lx = (w & 1) ? d->axx[ax] : -d->axx[ax];
                road_quad(shadow_tex, c, n, base_y, lx, -d->axz[ax], 0.17f, 0.36f, 0.044f, cw, fl, F, R);
            }
        }
    }
    /* head lamp pools on the road at night: soft warm ovals, alpha-blended under everything (BG), for every car that is lit */
    float hlv = night_level;
    if (!wreck && hlv > 0.35f && d2 < 160.0f * 160.0f && c->role != BR_ROLE_NONE) {
        float k = (hlv - 0.35f) / 0.65f;
        float zf = d->sec[0].z;
        PG_Color pc = pg_rgba(255, 238, 192, (uint8_t)(120.0f * k * (d2 > 100.0f * 100.0f ? 1.0f - (sqrtf(d2) - 100.0f) / 60.0f : 1.0f)));
        for (int s2 = -1; s2 <= 1; s2 += 2)
            road_quad(pg3d_builtin(PG3D_TEX_GLOW), c, n, base_y, s2 * (d->hl.x + 0.15f), -zf + 6.5f, 1.9f, 6.8f, 0.030f, pc, fl, F, R);
    }
}

/* ---------------------------------------------------------------- module hooks */
static void parse_showroom(void)
{
    const char *s = getenv("BR_SHOWROOM");
    n_show = 0;
    if (!s || !*s) return;
    while (*s && n_show < 16) {
        int v = atoi(s);
        showroom[n_show++] = v < 0 ? 0 : v >= NMODEL ? NMODEL - 1 : v;
        while (*s && *s != ',') s++;
        if (*s == ',') s++;
    }
}

int br_cars_init(void)
{
    const char *n = getenv("BR_NIGHT");
    if (n) br_cars_set_night((float)atof(n));
    parse_showroom();
    pg_log("cars: race model %d: %d triangles (lod1 %d); traffic: %d..%d", 0, vm[0].tris_total, vm[0].tris_total1, vm[BR_NUM_RACE_MODELS].tris_total, vm[NMODEL - 1].tris_total);
    if (getenv("BR_ART_LIST"))
        for (int i = 0; i < NMODEL; i++)
            pg_log("cars: model %2d %-8s body %3d + 4 wheels x %2d = %3d tris (lod1 %3d + 4 x %d = %3d)", i, br_cars_model_name(i), vm[i].tris_full, vm[i].tris_wheel,
                   vm[i].tris_total, vm[i].tris_lod1, vm[i].tris_wheel1, vm[i].tris_total1);
    return 0;
}
void br_cars_update(void) {}

static void showroom_draw(void)
{
    const char *sy = getenv("BR_ART_YAW"), *sp = getenv("BR_ART_PAINT"), *sl = getenv("BR_ART_LOD"), *sd = getenv("BR_ART_DAMAGE"), *sm = getenv("BR_ART_MISSING");
    float yaw = sy ? (float)atof(sy) * PG_PI / 180.0f : 0.0f;
    int paint = sp ? atoi(sp) : 0, lod = sl ? atoi(sl) : -1;
    float damage = sd ? (float)atof(sd) : 0.0f;
    unsigned missing = sm ? (unsigned)atoi(sm) : 0u;
    const BR_Car *p = br_player();
    float tot = 0;
    for (int i = 0; i < n_show; i++) tot += (vm[showroom[i]].zmax - vm[showroom[i]].zmin) + 1.2f;
    float x = -0.5f * tot;
    for (int i = 0; i < n_show; i++) {
        const VMesh *m = &vm[showroom[i]];
        float len = m->zmax - m->zmin;
        PG_M4 mat = pg_m4_mul(pg_m4_translate(p->pos.x + (x + len * 0.5f) * cosf(p->yaw), p->pos.y, p->pos.z + (x + len * 0.5f) * sinf(p->yaw)), pg_m4_rot_y(-(p->yaw + yaw)));
        BR_CarDraw cd;
        memset(&cd, 0, sizeof cd);
        cd.model = showroom[i]; cd.paint = paint; cd.damage = damage; cd.missing = missing;
        cd.headlight = night_level; cd.boost_fx = getenv("BR_ART_BOOST") ? (float)atof(getenv("BR_ART_BOOST")) : 0.0f; cd.lod = lod; cd.tint = pg_rgb(255, 255, 255); cd.matrix = &mat; cd.brake = (float)(i & 1);
        if (getenv("BR_ART_SIGNAL")) cd.signal = atoi(getenv("BR_ART_SIGNAL"));      /* dev: show the indicator lamps */
        br_cars_draw_ex(&cd);
        x += len + 1.2f;
    }
}

/* dev: BR_SHOWROOM models get the same shadow as race cars, so the footprint fit of every model can be checked on a screenshot */
static void showroom_shadow(void)
{
    const char *sy = getenv("BR_ART_YAW");
    float yaw = sy ? (float)atof(sy) * PG_PI / 180.0f : 0.0f;
    const BR_Car *p = br_player();
    float tot = 0;
    for (int i = 0; i < n_show; i++) tot += (vm[showroom[i]].zmax - vm[showroom[i]].zmin) + 1.2f;
    float x = -0.5f * tot;
    for (int i = 0; i < n_show; i++) {
        float len = vm[showroom[i]].zmax - vm[showroom[i]].zmin;
        BR_Car fake = *p;
        fake.model = showroom[i]; fake.yaw = p->yaw + yaw; fake.flags &= ~(BR_CF_WRECKED | BR_CF_AIRBORNE); fake.air_time = 0;
        fake.pos = pg_v3(p->pos.x + (x + len * 0.5f) * cosf(p->yaw), p->pos.y, p->pos.z + (x + len * 0.5f) * sinf(p->yaw));
        if (getenv("FXDBG")) pg_log("showroom shadow %d at %.1f %.1f %.1f", showroom[i], fake.pos.x, fake.pos.y, fake.pos.z);
        br_cars_shadow(&fake);
        x += len + 1.2f;
    }
}

void br_cars_render(SDL_Renderer *r, int phase)
{
    (void)r;
    BR_Car *cs = br_cars();
    if (phase == BR_PH_BACKDROP) { tris_frame = 0; cars_frame = 0; }
    if (phase == BR_PH_OBJECTS && n_show > 0) showroom_draw();
    if (phase == BR_PH_SHADOW && n_show > 0) showroom_shadow();
    if (phase == BR_PH_BACKDROP)                                       /* T4's damage per car, every tick (0 and nothing missing once the wreck is gone) */
        for (int i = 0; i < BR_MAX_CARS; i++) {
            BR_Damage dd; br_crash_damage(i, &dd);
            br_cars_set_damage(i, dd.level, (unsigned)br_crash_part_mask(i));
        }
    for (int i = 0; i < BR_MAX_CARS; i++) {
        if (cs[i].role == BR_ROLE_NONE) continue;
        if (n_show > 0 && i == BR_PLAYER) continue;
        if (phase == BR_PH_SHADOW) br_cars_shadow(&cs[i]);
        else if (phase == BR_PH_OBJECTS) br_cars_draw(&cs[i]);
    }
}

void br_cars_shutdown(void)
{
    art_cars_free();
}

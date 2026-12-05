/* areas.c - the twelve places. Each area is a short script of builder calls (walls with door/window openings, gable roofs,
 * shelves with items, ...) that emits Pieces (physical convex bodies, with their material, size and world pose) and Props
 * (static scenery). Positions are written in a local frame that can be pushed/rotated, so a building is described once and
 * placed anywhere. No physics here: main.c turns pieces into bodies and works out what rests on what. */
#include "ws.h"
#include <string.h>

#define WHITE pg_rgb(255, 255, 255)
#define C3(r, g, b) pg_rgb(r, g, b)

/* ------------------------------------------------------------------ area table */
static const AreaInfo AREAS[12] = {
    /* 1 cottage: meadow morning */
    { "woodcutter's cottage", { 70, 140, 225, 255 }, { 255, 232, 190, 255 }, { 205, 224, 236, 255 }, 800, 2600, { 0.5f, 0.8f, 0.45f },
      { 255, 238, 206, 255 }, { 150, 168, 210, 255 }, { 112, 100, 78, 255 }, { 0, 150, 390 }, { 0, 92, -120 }, 44, { E_GRASS, E_GRASS, E_DIRT }, GP_SPLOTCH, { 255, 255, 255, 255 }, 0, -150 },
    /* 2 market street: noon */
    { "market street", { 60, 134, 232, 255 }, { 196, 230, 255, 255 }, { 200, 226, 246, 255 }, 900, 2800, { 0.35f, 0.9f, 0.3f },
      { 255, 244, 224, 255 }, { 160, 176, 214, 255 }, { 120, 108, 92, 255 }, { 0, 156, 390 }, { 0, 90, -120 }, 44, { E_COBBLE, E_COBBLE, E_FLAG }, GP_SPLOTCH, { 255, 255, 255, 255 }, 0, -140 },
    /* 3 windmill: golden afternoon */
    { "windmill", { 74, 120, 216, 255 }, { 255, 214, 138, 255 }, { 232, 214, 180, 255 }, 800, 2800, { 0.65f, 0.7f, 0.4f },
      { 255, 226, 176, 255 }, { 158, 164, 206, 255 }, { 118, 100, 70, 255 }, { 0, 190, 410 }, { 0, 150, -120 }, 44, { E_WHEAT, E_WHEAT, E_DIRT }, GP_SPLOTCH, { 255, 255, 255, 255 }, 0, -150 },
    /* 4 watchtower: overcast */
    { "stone watchtower", { 92, 106, 140, 255 }, { 204, 198, 196, 255 }, { 176, 182, 198, 255 }, 700, 2400, { 0.3f, 0.85f, 0.4f },
      { 226, 224, 230, 255 }, { 150, 160, 190, 255 }, { 100, 96, 92, 255 }, { 0, 190, 410 }, { 0, 140, -130 }, 44, { E_GRASS, E_ROCK, E_DIRT }, GP_SPLOTCH, { 220, 230, 235, 255 }, 0, -140 },
    /* 5 barn: sunset */
    { "farm barn", { 58, 74, 154, 255 }, { 255, 160, 96, 255 }, { 226, 168, 150, 255 }, 800, 2600, { 0.75f, 0.45f, 0.5f },
      { 255, 200, 150, 255 }, { 150, 140, 190, 255 }, { 112, 92, 76, 255 }, { 0, 170, 410 }, { 0, 110, -120 }, 44, { E_GRASS, E_DIRT, E_WHEAT }, GP_PATH, { 255, 255, 255, 255 }, 0, -120 },
    /* 6 forge: firelit dusk */
    { "blacksmith's forge", { 28, 36, 88, 255 }, { 216, 112, 74, 255 }, { 120, 84, 100, 255 }, 600, 2200, { 0.6f, 0.4f, 0.55f },
      { 255, 178, 120, 255 }, { 120, 120, 170, 255 }, { 100, 70, 60, 255 }, { 0, 160, 400 }, { 0, 100, -120 }, 44, { E_DIRT, E_FLAG, E_ROCK }, GP_PATH, { 255, 255, 255, 255 }, 0, -130 },
    /* 7 library tower: starry night */
    { "wizard's library", { 14, 14, 62, 255 }, { 92, 62, 140, 255 }, { 50, 40, 98, 255 }, 600, 2400, { -0.4f, 0.8f, 0.55f },
      { 184, 176, 238, 255 }, { 110, 104, 170, 255 }, { 70, 62, 104, 255 }, { 0, 215, 500 }, { 0, 200, -130 }, 50, { E_GRASS, E_FLAG, E_GRASS }, GP_PATH, { 130, 140, 200, 255 }, 0, -140 },
    /* 8 harbour boathouse: sunset over water */
    { "harbour boathouse", { 44, 58, 138, 255 }, { 255, 142, 96, 255 }, { 218, 160, 150, 255 }, 700, 2600, { -0.5f, 0.45f, 0.6f },
      { 255, 190, 140, 255 }, { 150, 140, 190, 255 }, { 110, 86, 80, 255 }, { 0, 215, 510 }, { 0, 205, -130 }, 50, { E_DIRT, E_WATER, E_DOCK }, GP_BANDZ, { 255, 255, 255, 255 }, 0, -250 },
    /* 9 greenhouse garden: bright morning */
    { "greenhouse garden", { 122, 192, 255, 255 }, { 234, 255, 240, 255 }, { 220, 240, 234, 255 }, 900, 2800, { 0.4f, 0.9f, 0.3f },
      { 255, 250, 236, 255 }, { 170, 190, 224, 255 }, { 120, 120, 100, 255 }, { 0, 160, 390 }, { 0, 100, -120 }, 44, { E_GRASS, E_DIRT, E_GRASS }, GP_SPLOTCH, { 255, 255, 255, 255 }, 0, -140 },
    /* 10 snowy cabin: snowy dusk */
    { "snowy cabin", { 42, 58, 122, 255 }, { 240, 168, 184, 255 }, { 200, 196, 226, 255 }, 600, 2400, { 0.45f, 0.65f, 0.55f },
      { 255, 212, 214, 255 }, { 150, 164, 218, 255 }, { 120, 130, 170, 255 }, { 0, 150, 390 }, { 0, 95, -120 }, 44, { E_SNOW, E_SNOW, E_SNOW }, GP_SPLOTCH, { 255, 255, 255, 255 }, 0, -140 },
    /* 11 stone bridge: misty afternoon */
    { "old stone bridge", { 90, 138, 216, 255 }, { 232, 228, 240, 255 }, { 210, 214, 232, 255 }, 700, 2600, { 0.4f, 0.8f, 0.4f },
      { 255, 244, 226, 255 }, { 160, 176, 214, 255 }, { 110, 104, 96, 255 }, { 0, 190, 460 }, { 0, 100, -130 }, 50, { E_GRASS, E_WATER, E_FLAG }, GP_BANDX, { 255, 255, 255, 255 }, 0, 150 },
    /* 12 castle gatehouse: moonlit */
    { "castle gatehouse", { 10, 16, 56, 255 }, { 74, 74, 150, 255 }, { 46, 46, 98, 255 }, 600, 2400, { -0.35f, 0.8f, 0.5f },
      { 176, 188, 255, 255 }, { 104, 110, 176, 255 }, { 66, 62, 96, 255 }, { 0, 190, 420 }, { 0, 150, -130 }, 44, { E_COBBLE, E_FLAG, E_COBBLE }, GP_PATH, { 150, 160, 220, 255 }, 0, -130 },
};
int area_count(void) { return 12; }
const AreaInfo *area_info(int n) { return &AREAS[((n % 12) + 12) % 12]; }

/* ------------------------------------------------------------------ builder state */
static Piece *PC; static int npc, maxpc;
static Prop *PR; static int *pnpr, maxpr;
typedef struct { float x, z, yaw; } Frm;
static Frm FS[8]; static int nfs;
typedef struct { PG_V3 c[3]; } M3;
static float S_bev = 2.5f, N_glow; static int S_uv, S_mount, N_spin; static PG_Color S_tint = { 255, 255, 255, 255 }, N_gcol; static PG_V3 N_sc, N_sax;

static inline PG_V3 v3(float x, float y, float z) { return pg_v3(x, y, z); }
static M3 m3_ry(float a) { float c = cosf(a), s = sinf(a); return (M3){ { v3(c, 0, -s), v3(0, 1, 0), v3(s, 0, c) } }; }
static M3 m3_rx(float a) { float c = cosf(a), s = sinf(a); return (M3){ { v3(1, 0, 0), v3(0, c, s), v3(0, -s, c) } }; }
static M3 m3_rz(float a) { float c = cosf(a), s = sinf(a); return (M3){ { v3(c, s, 0), v3(-s, c, 0), v3(0, 0, 1) } }; }
static PG_V3 m3v(M3 m, PG_V3 v) { return pg_v3_add(pg_v3_add(pg_v3_scale(m.c[0], v.x), pg_v3_scale(m.c[1], v.y)), pg_v3_scale(m.c[2], v.z)); }
static M3 m3m(M3 a, M3 b) { M3 r; for (int k = 0; k < 3; k++) r.c[k] = m3v(a, b.c[k]); return r; }

static void fpush(float lx, float lz, float dyaw)
{
    Frm f = FS[nfs - 1]; float c = cosf(f.yaw), s = sinf(f.yaw);
    if (nfs < 8) { FS[nfs] = (Frm){ f.x + c * lx + s * lz, f.z - s * lx + c * lz, f.yaw + dyaw }; nfs++; }
}
static void fpop(void) { if (nfs > 1) nfs--; }
static PG_V3 l2w(float lx, float ly, float lz) { Frm f = FS[nfs - 1]; float c = cosf(f.yaw), s = sinf(f.yaw); return v3(f.x + c * lx + s * lz, ly, f.z - s * lx + c * lz); }

static void st_tint(PG_Color c) { S_tint = c; }
static void st_uv(int m) { S_uv = m; }
static void st_bev(float b) { S_bev = b; }
static void st_mount(int m) { S_mount = m; }
static void next_glow(float size, PG_Color c) { N_glow = size; N_gcol = c; }

static Piece *put(int kind, int mat, float lx, float ly, float lz, float rx, float ry, float rz)
{
    if (npc >= maxpc) return NULL;
    Frm f = FS[nfs - 1];
    Piece *p = &PC[npc++]; memset(p, 0, sizeof *p);
    p->kind = (uint8_t)kind; p->mat = (uint8_t)mat; p->uvmode = (uint8_t)S_uv; p->bev = S_bev; p->mount = (uint8_t)S_mount;
    M3 R = m3m(m3_ry(f.yaw + ry), m3m(m3_rx(rx), m3_rz(rz)));
    p->ax = R.c[0]; p->ay = R.c[1]; p->az = R.c[2];
    p->p = l2w(lx, ly, lz);
    float j = 1.0f + (pg_randf() - 0.5f) * 0.14f;
    p->tint = pg_rgb((uint8_t)fminf(255, (float)S_tint.r * j), (uint8_t)fminf(255, (float)S_tint.g * j), (uint8_t)fminf(255, (float)S_tint.b * j));
    p->glow = N_glow; p->gcol = N_gcol; N_glow = 0;
    if (N_spin) { p->spin = 1; p->sc = N_sc; p->sax = N_sax; }
    return p;
}

/* boxes: bxb = base-y based, bxc = centre based; bxr adds rotation (radians about x, y, z) */
static Piece *bxr(int mat, float x, float y, float z, float hx, float hy, float hz, float rx, float ry, float rz)
{
    Piece *p = put(K_BOX, mat, x, y, z, rx, ry, rz);
    if (p) { p->a = hx; p->b = hy; p->c = hz; }
    return p;
}
static Piece *bxc(int mat, float x, float y, float z, float hx, float hy, float hz) { return bxr(mat, x, y, z, hx, hy, hz, 0, 0, 0); }
static Piece *bxb(int mat, float x, float y0, float z, float hx, float hy, float hz) { return bxr(mat, x, y0 + hy, z, hx, hy, hz, 0, 0, 0); }
/* lathe solids with the axis up; base at y0. r = radius, h = full height, top = top radius (frustum/cone) */
static Piece *lath(int mat, int lv, float x, float y0, float z, float r, float h, float top, int ns)
{
    Piece *p = put(K_LATHE, mat, x, y0 + h * 0.5f, z, 0, 0, 0);
    if (p) { p->lv = (uint8_t)lv; p->a = r; p->b = h * 0.5f; p->d = top; p->nside = (uint8_t)ns; }
    return p;
}
static Piece *lathr(int mat, int lv, float x, float y, float z, float r, float h, float top, int ns, float rx, float ry, float rz)
{
    Piece *p = put(K_LATHE, mat, x, y, z, rx, ry, rz);
    if (p) { p->lv = (uint8_t)lv; p->a = r; p->b = h * 0.5f; p->d = top; p->nside = (uint8_t)ns; p->rsv = 1; }   /* half-step: a flat face, not a corner, rests down */
    return p;
}
static Piece *prism(int mat, float x, float y, float z, const float (*pts)[2], int n, float hz, float rx, float ry, float rz)
{
    Piece *p = put(K_PRISM, mat, x, y, z, rx, ry, rz);
    if (p) { p->c = hz; p->npt = n; for (int i = 0; i < n && i < 6; i++) { p->pt[i][0] = pts[i][0]; p->pt[i][1] = pts[i][1]; } }
    return p;
}
static void spin_on(PG_V3 c, PG_V3 axis) { N_spin = 1; N_sc = c; N_sax = axis; }
static void spin_off(void) { N_spin = 0; }

/* ------------------------------------------------------------------ props (scenery) */
static void prop(int kind, int tex, float x, float y, float z, float sx, float sy, float sz, PG_Color col, int flags, float ry)
{
    if (*pnpr >= maxpr) return;
    Frm f = FS[nfs - 1]; PG_V3 w = l2w(x, y, z);
    Prop *p = &PR[(*pnpr)++];
    *p = (Prop){ (uint8_t)kind, (uint8_t)tex, (uint8_t)flags, col, w.x, w.y, w.z, sx, sy, sz, f.yaw + ry };
}
static void decal(int tex, float cx, float cz, float hx, float hz, float cell, float y, PG_Color col)
{
    if (*pnpr >= maxpr) return;
    Frm f = FS[nfs - 1]; PG_V3 w = l2w(cx, y, cz);
    PR[(*pnpr)++] = (Prop){ PR_DECAL, (uint8_t)tex, 0, col, w.x, w.y, w.z, hx, cell, hz, f.yaw };
}
static void tree(float x, float z, float s, PG_Color leaf)
{
    prop(PR_CYL, M_LOG, x, 0, z, 9 * s, 34 * s, 9 * s, WHITE, 0, 0);
    prop(PR_SPHERE, M_LEAF, x, 62 * s, z, 40 * s, 36 * s, 40 * s, leaf, 0, 0.3f);
    prop(PR_SPHERE, M_LEAF, x + 14 * s, 92 * s, z - 6 * s, 30 * s, 28 * s, 30 * s, leaf, 0, 1.1f);
}
static void pine(float x, float z, float s)
{
    prop(PR_CYL, M_LOG, x, 0, z, 6 * s, 14 * s, 6 * s, WHITE, 0, 0);
    for (int k = 0; k < 3; k++) prop(PR_CONE, E_PINE, x, (22 + 40 * (float)k) * s, z, (46 - 11 * (float)k) * s, 30 * s, (46 - 11 * (float)k) * s, WHITE, 0, (float)k);
}
static void hill(float x, float z, float sx, float sy, float sz, int tex, PG_Color col) { prop(PR_SPHERE, tex, x * 1.8f, -sy * 0.45f, z * 1.9f - 300, sx * 1.8f, sy * 1.2f, sz * 1.2f, col, 0, 0.5f); }
static void mount(float x, float z, float s, PG_Color col)
{
    const float H = 520 * s, R = 330 * s;
    prop(PR_CONE, E_ROCK, x, 0, z, R, H * 0.5f, R, col, 0, 0.4f);
    prop(PR_CONE, E_SNOW, x, H * 0.62f, z, R * 0.39f, H * 0.19f, R * 0.39f, WHITE, 0, 0.4f);
}
static void stars(int n, float ymax, PG_Color col)
{
    for (int i = 0; i < n && *pnpr < maxpr; i++) {
        uint32_t h = (uint32_t)(i + 1) * 2654435761u;
        float sx = (float)((h >> 8) % 960), sy = 4 + (float)((h >> 20) % (uint32_t)ymax);
        PR[(*pnpr)++] = (Prop){ PR_STAR, 0, PRF_TWINK, col, sx, sy, (float)(i % 7), (float)(14 + (h % 12)), 0, 0, 0 };
    }
}
static void far_house(float x, float z, float w, float h, float d, int wmat, PG_Color wcol, int rmat, PG_Color rcol, float yaw, int windows)
{
    prop(PR_BOX, wmat, x, 0, z, w, h * 0.5f, d, wcol, 0, yaw);
    prop(PR_GABLE, rmat, x, h, z, w + 8, w * 0.45f, d + 8, rcol, 0, yaw);
    for (int i = 0; i < windows; i++) {
        float wx = (-w * 0.6f) + (w * 1.2f) * ((float)i + 0.5f) / (float)windows;
        prop(PR_BOX, E_WIN, x + wx, h * 0.45f, z + d + 1, 8, 9, 1, pg_rgb(255, 214, 140), PRF_UNLIT, 0);
    }
}
static void cloud(float x, float y, float z, float w, PG_Color col) { prop(PR_SPRITE, 0, x, y, z, w, w * 0.4f, 0, col, PRF_UNLIT | PRF_NOFOG, 0); }

/* ------------------------------------------------------------------ builders */
typedef struct { uint8_t c, r, w, h, kind, dh; } Op;          /* opening: cell c,r size w x h; kind 0 hole, 1 door, 2 window */
enum { OP_HOLE, OP_DOOR, OP_WIN };
#define EPS 0.4f

/* a wall along local x, centred at cx, in the plane z = zc: ncol x nrow panels, openings, and a top-plate beam that bridges them */
static void wall(int mat, float cx, float zc, int ncol, int nrow, float cw, float ch, float th, const Op *op, int nop, int bmat, float bh)
{
    float x0 = cx - (float)ncol * cw * 0.5f;
    int uv0 = S_uv;
    for (int r = 0; r < nrow; r++)
        for (int c = 0; c < ncol; c++) {
            bool in = false;
            for (int o = 0; o < nop; o++) if (c >= op[o].c && c < op[o].c + op[o].w && r >= op[o].r && r < op[o].r + op[o].h) in = true;
            if (in) continue;
            st_uv(UV_WALL);
            bxc(mat, x0 + ((float)c + 0.5f) * cw, (float)r * ch + ch * 0.5f, zc, cw * 0.5f - EPS, ch * 0.5f - EPS, th * 0.5f);
        }
    for (int o = 0; o < nop; o++) {
        if (op[o].kind == OP_HOLE) continue;
        float ox = x0 + ((float)op[o].c + (float)op[o].w * 0.5f) * cw, y0 = (float)op[o].r * ch, hh = (float)op[o].h * ch;
        PG_Color keep = S_tint; st_tint(WHITE);
        if (op[o].kind == OP_DOOR) { float dhh = op[o].dh ? (float)op[o].dh * ch : hh; st_uv(UV_FIT_HALF); bxb(M_DOOR, ox, y0 + EPS, zc, (float)op[o].w * cw * 0.5f - 3, dhh * 0.5f - 1.5f, 3.5f); }
        else { st_uv(UV_FIT_Q); st_bev(0); bxb(M_WINDOW, ox, y0 + 2 * EPS, zc, (float)op[o].w * cw * 0.5f - 2, hh * 0.5f - 2, 2.6f); st_bev(2.5f); }
        st_tint(keep);
    }
    float len = (float)ncol * cw; int nseg = (int)ceilf(len / 420.0f); float sl = len / (float)nseg;
    st_uv(UV_LONGV);
    if (bh > 0) for (int k = 0; k < nseg; k++) bxb(bmat, x0 + ((float)k + 0.5f) * sl, (float)nrow * ch, zc, sl * 0.5f - EPS, bh * 0.5f, th * 0.5f + 1.5f);
    st_uv(uv0);
}

/* gable roof, ridge along local z. Front/back gable prisms sit on the wall plates at z = zf / zb (thickness tw); slope strips
 * rest on the gable edges. ye = plate top, hw = half width of the walls, oh* = eave overhang left/right. */
static void gable_roof(int rmat, int gmat, float cx, float zf, float zb, float tw, float ye, float hw, float rise, float th, float ohl, float ohr, int nstrip)
{
    float ang = atanf(rise / hw), ca = cosf(ang), sa = sinf(ang);
    float zspan = (zf - zb) + tw + 5.0f, zmid = (zf + zb) * 0.5f;
    float tri[3][2] = { { -hw, 0 }, { hw, 0 }, { 0, rise } };
    st_uv(UV_WALL); st_bev(0);
    for (int k = 0; k < 2; k++) prism(gmat, cx, ye, k ? zb : zf, tri, 3, tw * 0.5f, 0, 0, 0);
    st_bev(2.0f);
    float yr = ye + rise;
    for (int side = 0; side < 2; side++) {
        float oh = side ? ohr : ohl, Lfull = (hw + oh) / ca, sg = side ? 1.0f : -1.0f;
        for (int k = 0; k < nstrip; k++) {
            float t0 = Lfull * (float)k / (float)nstrip + (k ? 0.5f : 0.0f), t1 = Lfull * (float)(k + 1) / (float)nstrip - 0.5f;
            float tm = (t0 + t1) * 0.5f;
            float bx = cx + sg * ca * tm, by = yr - sa * tm;               /* bottom surface midpoint */
            float nx = -sg * sa, ny = ca;                                  /* slab normal (up) */
            st_uv(UV_LONGU);
            bxr(rmat, bx + nx * th * 0.5f, by + ny * th * 0.5f, zmid, (t1 - t0) * 0.5f, th * 0.5f, zspan * 0.5f, 0, 0, side ? -ang : ang);
        }
    }
    st_uv(UV_LONGV);
    bxr(M_TIMBER, cx, yr + th * ca * 0.55f, zmid, th * 1.0f, th * 1.0f, zspan * 0.5f, 0, 0, PG_PI * 0.25f);
}

/* the same roof with the ridge running along local x (the long way): eaves face the camera and the shingles show.
 * len_half = half length between the gable walls' centre lines, hzo = half depth of the walls' outer faces */
static void gable_roof_x(int rmat, int gmat, float len_half, float tw, float ye, float hzo, float rise, float th, float oh, int nstrip)
{
    fpush(0, 0, PG_PI * 0.5f);
    gable_roof(rmat, gmat, 0, len_half, -len_half, tw, ye, hzo, rise, th, oh, oh, nstrip);
    fpop();
}

/* a shelf board with a few items on top: kind per item picks a prop */
enum { IT_POT, IT_JAR, IT_BOTTLE, IT_BOOK, IT_CRATE, IT_BOWL, IT_PUMP, IT_SACK, IT_BALL };
static void item(int kind, float x, float y0, float z, float s, PG_Color tint)
{
    PG_Color keep = S_tint; st_tint(tint);
    switch (kind) {
    case IT_POT:    lath(M_URN, LV_URN, x, y0, z, 9 * s, 20 * s, 0, 12); break;
    case IT_JAR:    lath(M_URN, LV_POT, x, y0, z, 7 * s, 15 * s, 0, 10); break;
    case IT_BOTTLE: lath(M_CRYSTAL, LV_BOTTLE, x, y0, z, 6 * s, 24 * s, 0, 8); break;
    case IT_BOOK:   st_uv(UV_FIT_Q); bxb(M_BOOKS, x, y0, z, 4.5f * s, 13 * s, 10 * s); st_uv(UV_WALL); break;
    case IT_CRATE:  bxb(M_CRATE, x, y0, z, 12 * s, 12 * s, 12 * s); break;
    case IT_BOWL:   lath(M_URN, LV_BOWL, x, y0, z, 11 * s, 9 * s, 0, 12); break;
    case IT_PUMP:   lath(M_PUMPKIN, LV_PUMPKIN, x, y0, z, 13 * s, 20 * s, 0, 12); break;
    case IT_SACK:   lath(M_SACK, LV_URN, x, y0, z, 15 * s, 26 * s, 0, 10); break;
    default:        lath(M_URN, LV_BALL, x, y0, z, 9 * s, 18 * s, 0, 10); break;
    }
    st_tint(keep);
}
static void shelf(int mat, float x, float y0, float z, float hw, float hd, const int *kinds, const PG_Color *tints, int n, float s)
{
    st_uv(UV_LONGV); st_bev(1.5f);
    bxb(mat, x, y0, z, hw, 3, hd);
    st_bev(2.5f);
    for (int i = 0; i < n; i++) item(kinds[i], x - hw + 12 + (2 * hw - 24) * (n > 1 ? (float)i / (float)(n - 1) : 0.5f), y0 + 6, z, s, tints[i]);
}

/* chimney-free helpers */
static void log_pile(float x, float z, int base, float r, float len, int mat, float yaw)
{
    fpush(x, z, yaw);
    float d = r * 2.02f; int row = base;
    for (int lay = 0; lay < base && lay < 4; lay++, row--)
        for (int k = 0; k < row; k++) lathr(mat, LV_CYL, ((float)k - (float)(row - 1) * 0.5f) * d, r + EPS + (float)lay * d * 0.87f, 0, r, len, 0, 8, PG_PI * 0.5f, 0, 0);
    fpop();
}
static void chair(float x, float z, float yaw, int mat)
{
    fpush(x, z, yaw);
    st_uv(UV_LONGV);
    bxb(M_TIMBER, 0, 0, 0, 8, 8.5f, 8);
    bxb(mat, 0, 17, 0, 14, 2.5f, 14);
    bxb(mat, 0, 19.5f, -11.5f, 14, 17, 2.4f);
    fpop();
}
static void table(float x, float z, float yaw, float hx, float hz, float h, int mat)
{
    fpush(x, z, yaw);
    st_uv(UV_LONGV);
    bxb(mat, 0, h, 0, hx, 4, hz);
    bxb(M_TIMBER, -hx * 0.78f, 0, 0, 4, h * 0.5f, hz - 4); bxb(M_TIMBER, hx * 0.78f, 0, 0, 4, h * 0.5f, hz - 4);
    fpop();
}

/* ------------------------------------------------------------------ 1  woodcutter's cottage */
static void a_cottage(void)
{
    fpush(-14, -150, -0.30f);
    const float hw = 190, tw = 16, zf = 92, zb = -92, ch = 62, cw = 95; const int nrow = 2;
    const float ye = nrow * ch + 14;
    decal(E_FLAG, 0, 0, hw + 14, zf + 18, 70, 0.3f, C3(190, 190, 200));
    decal(E_FLOORW, 0, 0, hw - tw, zf - tw * 0.5f, 90, 0.6f, WHITE);
    st_bev(2.5f);
    static const Op front[] = { { 1, 0, 1, 2, OP_DOOR }, { 3, 1, 1, 1, OP_WIN } };
    static const Op back[] = { { 0, 1, 1, 1, OP_WIN }, { 3, 1, 1, 1, OP_WIN } };
    static const Op left[] = { { 0, 1, 1, 1, OP_WIN } };
    wall(M_LOGWALL, 0, zf, 4, nrow, cw, ch, tw, front, 2, M_TIMBER, 14);
    wall(M_LOGWALL, 0, zb, 4, nrow, cw, ch, tw, back, 2, M_TIMBER, 14);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_LOGWALL, 0, 0, 2, nrow, 84, ch, tw, left, 1, M_TIMBER, 14); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_LOGWALL, 0, 0, 2, nrow, 84, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    gable_roof_x(M_SHINGLE, M_LOGWALL, hw - tw * 0.5f, tw, ye, zf + tw * 0.5f, 62, 8, 22, 3);
    /* stone chimney against the right wall */
    st_uv(UV_WALL);
    for (int k = 0; k < 4; k++) bxb(M_BRICK, hw + 23, (float)k * 58.0f, 0, 19.5f, 29, 28);
    bxb(M_BRICK, hw + 23, 232, 0, 23, 6, 32);
    /* inside */
    st_uv(UV_LONGV);
    st_tint(WHITE);
    table(-30, 14, 0, 44, 26, 34, M_PLANK);
    item(IT_PUMP, -30, 38, 14, 1.0f, WHITE); item(IT_BOWL, -52, 38, 22, 0.9f, WHITE);
    chair(-100, 24, 0.5f, M_PLANK); chair(42, 40, -2.4f, M_PLANK);
    lath(M_LOG, LV_CYL, 84, 0, 50, 12, 20, 0, 8);
    bxb(M_PLANK, -118, 0, -54, 52, 11, 26); bxb(M_SACK, -118, 22, -54, 49, 6, 24);
    st_tint(C3(150, 190, 250)); bxb(M_SACK, -100, 28, -54, 32, 4, 23); st_tint(WHITE);
    bxb(M_SACK, -156, 28, -54, 12, 5, 17);
    st_mount(1);
    { int k[4] = { IT_POT, IT_JAR, IT_POT, IT_JAR }; PG_Color t[4] = { WHITE, C3(200, 230, 255), C3(255, 220, 190), WHITE }; shelf(M_PLANK, 60, 58, -73, 54, 9, k, t, 4, 1.0f); }
    { int k[3] = { IT_BOTTLE, IT_BOOK, IT_BOTTLE }; PG_Color t[3] = { C3(255, 140, 220), C3(120, 160, 255), C3(140, 255, 170) }; shelf(M_PLANK, 60, 98, -73, 50, 9, k, t, 3, 1.0f); }
    st_mount(0);
    bxb(M_BRICK, hw - tw * 0.5f - 21, 0, -18, 20, 28, 38);
    st_tint(C3(255, 120, 70));
    lathr(M_LOG, LV_CYL, hw - tw * 0.5f - 21, 28 + 8, -30, 8, 36, 0, 8, PG_PI * 0.5f, 0, 0);
    lathr(M_LOG, LV_CYL, hw - tw * 0.5f - 21, 28 + 8, -8, 8, 36, 0, 8, PG_PI * 0.5f, 0, 0);
    st_tint(WHITE);
    lath(M_BARREL, LV_BARREL, 138, 0, 62, 17, 46, 0, 12);
    bxb(M_CRATE, 100, 0, 62, 18, 18, 18); bxb(M_CRATE, 100, 36, 62, 11, 11, 11);
    fpop();
    /* outside */
    log_pile(-250, -120, 3, 10, 70, M_LOG, 0.45f);
    lath(M_LOG, LV_CYL, -170, 0, 160, 24, 30, 0, 9);
    bxb(M_TIMBER, 205, 0, 170, 4, 55, 4);
    next_glow(110, C3(255, 190, 90)); bxb(M_GOLD, 205, 108, 170, 8, 9, 8);
    /* scenery */
    hill(-380, -520, 520, 150, 260, E_GRASS, C3(190, 230, 170)); hill(420, -560, 560, 190, 280, E_GRASS, C3(170, 215, 160));
    mount(-760, -1500, 1.6f, C3(190, 200, 230)); mount(180, -1700, 2.0f, C3(180, 190, 225));
    tree(-420, -330, 1.2f, WHITE); tree(-330, -430, 1.5f, C3(220, 255, 210)); tree(410, -400, 1.3f, WHITE); tree(500, -300, 1.0f, C3(230, 255, 200));
    pine(-560, -420, 1.4f); pine(560, -450, 1.5f);
    cloud(-500, 440, -1800, 600, C3(255, 255, 255)); cloud(300, 520, -1900, 700, C3(255, 245, 235)); cloud(780, 400, -1800, 420, C3(255, 255, 255));
    prop(PR_SPRITE, 1, 700, 360, -1950, 260, 260, 0, C3(255, 245, 200), PRF_UNLIT | PRF_NOFOG, 0);
}

/* ------------------------------------------------------------------ shared set pieces */
static void barrel(float x, float y0, float z) { lath(M_BARREL, LV_BARREL, x, y0, z, 17, 46, 0, 12); }
static void crate(float x, float y0, float z, float h) { bxb(M_CRATE, x, y0, z, h, h, h); }
static void bale(float x, float y0, float z, float yaw) { fpush(x, z, yaw); st_uv(UV_LONGU); bxb(M_HAY, 0, y0, 0, 26, 16, 17); fpop(); }
static void cart(float x, float z, float yaw, PG_Color tint)
{
    fpush(x, z, yaw);
    st_tint(tint); st_uv(UV_LONGV);
    lathr(M_PLANK, LV_CYL, -30, 18, 0, 18, 6, 0, 10, 0, 0, PG_PI * 0.5f); lathr(M_PLANK, LV_CYL, 30, 18, 0, 18, 6, 0, 10, 0, 0, PG_PI * 0.5f);
    bxb(M_PLANK, 0, 36, 0, 46, 4, 26);
    bxb(M_PLANK, 0, 40, 24, 46, 7, 2); bxb(M_PLANK, 0, 40, -24, 46, 7, 2); bxb(M_PLANK, 44, 40, 0, 2, 7, 22); bxb(M_PLANK, -44, 40, 0, 2, 7, 22);
    st_tint(WHITE);
    fpop();
}
static void sack(float x, float y0, float z, float s, PG_Color t) { PG_Color k = S_tint; st_tint(t); lath(M_SACK, LV_URN, x, y0, z, 15 * s, 26 * s, 0, 10); st_tint(k); }
static void fence(float x0, float z0, float x1, float z1, int n)
{
    float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz), yaw = atan2f(-dz, dx);
    st_uv(UV_LONGV);
    for (int i = 0; i <= n; i++) bxb(M_TIMBER, x0 + dx * (float)i / (float)n, 0, z0 + dz * (float)i / (float)n, 4, 25, 4);
    fpush(x0 + dx * 0.5f, z0 + dz * 0.5f, yaw);
    bxb(M_PLANK, 0, 12, 5.5f, len * 0.5f - 6, 3, 1.6f); bxb(M_PLANK, 0, 34, 5.5f, len * 0.5f - 6, 3, 1.6f);
    fpop();
}
/* an eight-sided tower level: segments are trapezoid prisms so the corners meet exactly. skip = bit mask of omitted segments (j=2 faces the camera) */
static void oct_level(int mat, float y0, float h, float R, float t, int skip, PG_Color tint)
{
    const float tn = 0.41421356f;                              /* tan(22.5 deg) */
    float wi = 2 * (R - t * 0.5f) * tn - 0.9f, wo = 2 * (R + t * 0.5f) * tn - 0.9f;
    float pts[4][2] = { { -wi * 0.5f, -t * 0.5f }, { wi * 0.5f, -t * 0.5f }, { wo * 0.5f, t * 0.5f }, { -wo * 0.5f, t * 0.5f } };
    PG_Color keep = S_tint; st_tint(tint); st_uv(UV_WALL); st_bev(0);
    for (int j = 0; j < 8; j++) {
        if (skip & (1 << j)) continue;
        float a = (float)j * PG_PI * 0.25f;
        prism(mat, R * cosf(a), y0 + h * 0.5f + EPS, R * sinf(a), pts, 4, h * 0.5f - EPS, PG_PI * 0.5f, PG_PI * 0.5f - a, 0);
    }
    st_bev(2.5f); st_tint(keep);
}
static void oct_slab(int mat, float y0, float th, float R)       /* flush with an oct_level of apothem R + t/2 */
{
    st_uv(UV_WALL); st_bev(0);
    lathr(mat, LV_CYL, 0, y0 + th * 0.5f + EPS, 0, R / 0.92388f, th, 0, 8, 0, 0, 0)->rsv = 1;
    st_bev(2.5f);
}

/* ------------------------------------------------------------------ 2  market street */
static void stall(float x, float z, float yaw, PG_Color awn, int goods)
{
    fpush(x, z, yaw);
    st_uv(UV_LONGV);
    float hw = 78, dp = 42;
    bxb(M_TIMBER, -hw, 0, dp, 4.5f, 52, 4.5f); bxb(M_TIMBER, hw, 0, dp, 4.5f, 52, 4.5f);
    bxb(M_TIMBER, -hw, 0, -dp, 4.5f, 64, 4.5f); bxb(M_TIMBER, hw, 0, -dp, 4.5f, 64, 4.5f);
    float ang = atanf(24.0f / (2 * dp)), ym = 114.0f;
    st_uv(UV_LONGU); st_tint(awn); st_bev(1.5f);
    for (int k = 0; k < 2; k++) bxr(M_AWNING, (k ? 1 : -1) * (hw * 0.5f), ym + 3 / cosf(ang) + 0.2f, 0, hw * 0.5f + 5, 3, dp + 14, ang, 0, 0);
    st_tint(WHITE); st_bev(2.5f);
    st_uv(UV_LONGV);
    bxb(M_PLANK, 0, 0, 22, 68, 17, 14); bxb(M_PLANK, 0, 34, 22, 72, 2.5f, 18);
    if (goods == 0) { for (int i = 0; i < 6; i++) { PG_Color t = i % 2 ? pg_rgb(255, 80, 60) : pg_rgb(255, 200, 70); lath(M_PUMPKIN, LV_BALL, -50 + 20.0f * (float)i, 36.5f, 22 + (float)((i & 1) * 4 - 2), 9, 16, 0, 10); PC[npc - 1].tint = t; } }
    else { for (int i = 0; i < 4; i++) { item(i & 1 ? IT_JAR : IT_POT, -45 + 30.0f * (float)i, 36.5f, 22, 1.1f, i & 1 ? pg_rgb(200, 230, 255) : WHITE); } }
    st_mount(1);
    { int k[4] = { goods ? IT_POT : IT_JAR, IT_BOTTLE, goods ? IT_JAR : IT_BOTTLE, IT_POT }; PG_Color t[4] = { WHITE, pg_rgb(255, 150, 200), pg_rgb(200, 255, 190), pg_rgb(255, 215, 170) }; shelf(M_PLANK, 0, 62, -34, 68, 8, k, t, 4, 1.0f); }
    st_mount(0);
    crate(-hw - 26, 0, 6, 15); crate(hw + 26, 0, 8, 15);
    if (goods == 0) { lath(M_PUMPKIN, LV_BALL, hw + 26, 30, 8, 10, 18, 0, 10); PC[npc - 1].tint = pg_rgb(255, 90, 60); }
    fpop();
}
static void a_market(void)
{
    stall(-250, -120, 0.18f, WHITE, 0);
    stall(240, -140, -0.22f, pg_rgb(110, 150, 255), 1);
    /* well */
    fpush(0, -230, 0);
    st_uv(UV_WALL);
    for (int lay = 0; lay < 2; lay++) for (int k = 0; k < 6; k++) {
        float a = ((float)k + 0.5f * (float)lay) / 6.0f * PG_TAU;
        bxr(M_BRICK, cosf(a) * 42, 14 + lay * 28.5f, sinf(a) * 42, 25, 14, 8.5f, 0, PG_PI * 0.5f - a, 0);
    }
    st_uv(UV_LONGV);
    bxb(M_TIMBER, -46, 57, 0, 5, 36, 5); bxb(M_TIMBER, 46, 57, 0, 5, 36, 5);
    bxb(M_TIMBER, 0, 93, 0, 56, 4, 5);
    lathr(M_SHINGLE, LV_CONE, 0, 99 + 20, 0, 70, 40, 0, 4, 0, PG_PI * 0.25f, 0);
    lath(M_BARREL, LV_POT, 70, 0, 38, 11, 18, 0, 10);
    fpop();
    cart(110, -20, -0.5f, WHITE);
    sack(100, 44, -20, 0.9f, WHITE); sack(128, 44, -30, 0.9f, pg_rgb(220, 200, 170)); crate(90, 44, -36, 11);
    /* fruit crates and barrels at the front left */
    crate(-380, 0, 20, 20); crate(-336, 0, 14, 20); crate(-358, 40, 18, 16);
    for (int i = 0; i < 3; i++) { lath(M_PUMPKIN, LV_BALL, -366 + 14.0f * (float)i, 56, 18, 8, 15, 0, 10); PC[npc - 1].tint = pg_rgb(255, 90, 60); }
    barrel(-300, 0, 100); barrel(-268, 0, 120); barrel(390, 0, 40);
    next_glow(100, pg_rgb(255, 200, 110)); bxb(M_TIMBER, 330, 0, 90, 4, 70, 4); next_glow(100, pg_rgb(255, 200, 110)); bxb(M_GOLD, 330, 138, 90, 7, 8, 7);
    /* the street: town facades behind */
    float xs[7] = { -640, -430, -220, 0, 220, 430, 640 }, hs[7] = { 150, 190, 160, 210, 170, 200, 150 }, ws_[7] = { 90, 100, 95, 105, 95, 100, 90 };
    for (int i = 0; i < 7; i++) {
        PG_Color wc = i & 1 ? pg_rgb(240, 214, 170) : pg_rgb(236, 226, 206);
        far_house(xs[i], -520 - (float)((i * 37) % 60), ws_[i], hs[i], 60, M_PLASTER, wc, M_TILE, i % 3 == 0 ? pg_rgb(200, 230, 255) : WHITE, 0, 2);
    }
    prop(PR_CYL, M_STONE, 0, 0, -690, 40, 260, 40, WHITE, 0, 0); prop(PR_CONE, M_TILE, 0, 520, -690, 56, 70, 56, WHITE, 0, 0);
    hill(-900, -900, 700, 200, 300, E_GRASS, pg_rgb(180, 220, 170)); hill(900, -950, 700, 220, 300, E_GRASS, pg_rgb(170, 215, 160));
    cloud(-300, 460, -1800, 600, WHITE); cloud(400, 520, -1900, 700, WHITE);
}

/* ------------------------------------------------------------------ 3  windmill */
static void sack_cluster(float x, float y0, float z)
{
    sack(x, y0, z, 1.0f, WHITE); sack(x + 30, y0, z + 6, 0.9f, pg_rgb(225, 205, 170)); sack(x + 14, y0 + 24, z - 4, 0.9f, WHITE);
}
static void a_windmill(void)
{
    fpush(40, -160, 0);
    const float R = 100, t = 16, H0 = 70, SL = 8;
    float y = 0;
    oct_level(M_BRICK, y, H0, R, t, 1 << 2, pg_rgb(210, 205, 215));
    st_uv(UV_FIT_HALF); bxb(M_DOOR, 0, y + EPS, R, 36, H0 * 0.5f - 2, 3.5f);
    y += H0; oct_slab(M_TIMBER, y, SL, R + t * 0.5f); y += SL;
    oct_level(M_PLASTER, y, H0, R, t, (1 << 1) | (1 << 3), pg_rgb(255, 250, 240));
    for (int s = 0; s < 2; s++) {                 /* windows in segments 1 and 3: flat panels on the segment planes */
        float a = (s ? 3 : 1) * PG_PI * 0.25f;
        st_uv(UV_FIT_Q); st_bev(0);
        bxr(M_WINDOW, R * cosf(a), y + H0 * 0.5f + EPS, R * sinf(a), 34, H0 * 0.5f - 2, 2.6f, 0, PG_PI * 0.5f - a, 0);
        st_bev(2.5f);
    }
    float yl1 = y;
    y += H0; oct_slab(M_TIMBER, y, SL, R + t * 0.5f); y += SL;
    oct_level(M_PLASTER, y, H0 - 6, R, t, 0, pg_rgb(255, 246, 232));
    float yl2 = y; y += H0 - 6;
    st_tint(pg_rgb(255, 240, 200)); st_uv(UV_WALL);
    lathr(M_THATCH, LV_CONE, 0, y + 40 + EPS, 0, 130, 80, 0, 8, 0, 0, 0)->rsv = 1;
    st_tint(WHITE);
    /* sails: a hub with four arms that turn while the mill sleeps */
    {
        float hz_ = R + t * 0.5f + 12, hy_ = yl2 + 34;
        PG_V3 hub = l2w(0, hy_, hz_), ax = l2w(0, 0, 1);
        PG_V3 org = l2w(0, 0, 0); ax = pg_v3_norm(pg_v3_sub(ax, org)); ax.y = 0;
        spin_on(hub, ax);
        lathr(M_TIMBER, LV_CYL, 0, hy_, hz_, 12, 24, 0, 8, PG_PI * 0.5f, 0, 0);
        for (int k = 0; k < 4; k++) {
            float al = (float)k * PG_PI * 0.5f + 0.35f, ca = cosf(al), sa = sinf(al);
            st_uv(UV_LONGV);
            bxr(M_TIMBER, ca * 84, hy_ + sa * 84, hz_, 72, 3.2f, 3.4f, 0, 0, al);
            PG_Color keep = S_tint; st_tint(pg_rgb(245, 235, 205)); st_uv(UV_LONGU);
            bxr(M_SACK, ca * 90 - sa * 16, hy_ + sa * 90 + ca * 16, hz_ + 5.8f, 60, 14, 2, 0, 0, al);
            st_tint(keep);
        }
        spin_off();
    }
    /* inside */
    sack_cluster(-38, 0, -18); sack(30, 0, 30, 1.0f, WHITE); barrel(30, 0, -30);
    sack_cluster(-34, yl1 + SL * 0 + 8, -24); barrel(30, yl1 + 8, -20); crate(0, yl1 + 8, 20, 16);
    lath(M_STONE, LV_CYL, -10, yl2 + 8, -10, 36, 14, 0, 12); lath(M_STONE, LV_CYL, 18, yl2 + 22 + 8 - 14, -4, 26, 12, 0, 12);
    sack(-46, yl2 + 8, 24, 0.9f, WHITE);
    fpop();
    /* outside: wheat sheaves, a cart, a fence */
    cart(-250, -40, 0.4f, WHITE);
    sack(-246, 44, -36, 0.9f, WHITE); sack(-270, 44, -30, 0.9f, pg_rgb(225, 205, 170));
    bale(230, 0, -40, 0.3f); bale(290, 0, -10, -0.2f); bale(260, 32, -30, 0.1f);
    fence(-420, 40, -300, 70, 4); fence(330, 80, 440, 40, 3);
    lath(M_HAY, LV_CONE, 400, 0, -150, 52, 90, 0, 10);
    /* scenery */
    hill(-500, -560, 560, 150, 280, E_WHEAT, pg_rgb(255, 235, 190)); hill(480, -600, 600, 170, 280, E_WHEAT, pg_rgb(255, 225, 170));
    far_house(-520, -480, 80, 90, 55, M_PLASTER, pg_rgb(245, 225, 190), M_THATCH, WHITE, 0.2f, 2);
    tree(-380, -330, 1.3f, pg_rgb(210, 235, 150)); tree(520, -300, 1.2f, pg_rgb(230, 230, 140)); pine(580, -420, 1.3f);
    mount(-900, -1600, 1.7f, pg_rgb(200, 190, 215)); mount(300, -1800, 2.0f, pg_rgb(195, 185, 215));
    cloud(-300, 470, -1800, 640, pg_rgb(255, 235, 205)); cloud(500, 400, -1900, 540, pg_rgb(255, 225, 190));
    prop(PR_SPRITE, 1, -520, 250, -1950, 300, 300, 0, pg_rgb(255, 214, 140), PRF_UNLIT | PRF_NOFOG, 0);
}

/* ------------------------------------------------------------------ 4  stone watchtower */
static void a_tower(void)
{
    fpush(-10, -160, -0.28f);
    const float tw = 20, cwf = 84, chh = 62; const int rows = 3;
    const float hwid = 3 * cwf * 0.5f, ye = rows * chh + 12, zf = hwid - tw * 0.5f, zb = -zf;
    const float cws_ = 2.0f * (zf - tw * 0.5f) / 3.0f;
    decal(E_FLAG, 0, 0, 125, 125, 70, 0.3f, pg_rgb(190, 195, 200));
    st_tint(pg_rgb(215, 220, 232));
    static const Op frontop[] = { { 1, 0, 1, 3, OP_DOOR, 2 }, { 2, 2, 1, 1, OP_WIN } };
    static const Op sideop[] = { { 1, 2, 1, 1, OP_WIN } };
    wall(M_BRICK, 0, zf, 3, rows, cwf, chh, tw, frontop, 2, M_STONE, 12);
    wall(M_BRICK, 0, zb, 3, rows, cwf, chh, tw, NULL, 0, M_STONE, 12);
    fpush(-(hwid - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_BRICK, 0, 0, 3, rows, cws_, chh, tw, sideop, 1, M_STONE, 12); fpop();
    fpush((hwid - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_BRICK, 0, 0, 3, rows, cws_, chh, tw, NULL, 0, M_STONE, 12); fpop();
    st_tint(WHITE);
    st_uv(UV_WALL); st_tint(pg_rgb(205, 210, 225));
    bxb(M_STONE, 0, ye, 0, hwid + 4, 5, hwid + 4);
    for (int i = 0; i < 4; i++) { float x = -hwid + 16 + (2 * hwid - 32) * (float)i / 3.0f; bxb(M_STONE, x, ye + 10, zf + 4, 19, 17, 11); bxb(M_STONE, x, ye + 10, zb - 4, 19, 17, 11); }
    st_tint(WHITE);
    /* flag */
    st_uv(UV_LONGV); bxb(M_TIMBER, hwid - 10, ye + 10, 0, 3, 32, 3);
    st_mount(1); st_uv(UV_FIT_HALF); st_bev(0); bxb(M_BANNER, hwid - 10 - 21.5f, ye + 30, 0, 20, 14, 1.4f); st_bev(2.5f); st_mount(0);
    /* stairs inside along the left wall up to a landing */
    st_uv(UV_WALL);
    for (int k = 0; k < 7; k++) bxb(M_STONE, -hwid + 50, 0, zb + 34 + 20.0f * (float)k, 26, 11.0f * (float)(k + 1), 10);
    bxb(M_STONE, -hwid + 50, 77, zf - 56, 28, 5, 32);
    barrel(hwid - 44, 0, zb + 42); barrel(hwid - 74, 0, zb + 60); barrel(hwid - 44, 0, zb + 82); crate(hwid - 60, 0, 6, 17); crate(hwid - 60, 34, 6, 12);
    barrel(-hwid + 50, 82, zf - 56);
    fpop();
    /* outside */
    barrel(-250, 0, 60); barrel(-220, 0, 80); barrel(260, 0, 40); crate(300, 0, 70, 20);
    next_glow(90, pg_rgb(255, 210, 120)); bxb(M_TIMBER, 190, 0, 120, 4, 60, 4); next_glow(90, pg_rgb(255, 210, 120)); bxb(M_GOLD, 190, 118, 120, 7, 8, 7);
    /* scenery */
    hill(-560, -600, 620, 190, 300, E_GRASS, pg_rgb(190, 215, 200)); hill(520, -640, 640, 220, 300, E_ROCK, pg_rgb(210, 210, 225));
    prop(PR_BOX, M_BRICK, -420, 0, -540, 150, 40, 14, pg_rgb(200, 205, 220), 0, 0.1f);
    mount(-700, -1500, 1.8f, pg_rgb(170, 180, 210)); mount(420, -1700, 2.2f, pg_rgb(165, 175, 205));
    pine(-420, -330, 1.5f); pine(-480, -260, 1.2f); pine(520, -330, 1.6f); pine(440, -260, 1.3f);
    for (int i = 0; i < 6; i++) cloud(-700 + 280.0f * (float)i, 430 + (float)((i * 53) % 120), -1800, 520, pg_rgb(215, 220, 232));
}

/* ------------------------------------------------------------------ 5  farm barn */
static void a_barn(void)
{
    fpush(0, -160, -0.24f);
    const float hw = 170, tw = 16, zf = 104, zb = -104, ch = 70, cw = 85; const int nrow = 2;
    const float ye = nrow * ch + 14;
    decal(E_DIRT, 0, 0, hw + 40, zf + 50, 90, 0.3f, pg_rgb(200, 190, 175));
    decal(E_FLOORW, 0, 0, hw - tw, zf - tw * 0.5f, 85, 0.6f, pg_rgb(210, 190, 160));
    st_tint(pg_rgb(215, 90, 70));
    static const Op front[] = { { 1, 0, 2, 2, OP_DOOR } };
    wall(M_PLANK, 0, zf, 4, nrow, cw, ch, tw, front, 1, M_TIMBER, 14);
    wall(M_PLANK, 0, zb, 4, nrow, cw, ch, tw, NULL, 0, M_TIMBER, 14);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_PLANK, 0, 0, 3, nrow, 64, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_PLANK, 0, 0, 3, nrow, 64, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    st_tint(pg_rgb(220, 150, 130));
    gable_roof_x(M_SHINGLE, M_PLANK, hw - tw * 0.5f, tw, ye, zf + tw * 0.5f, 70, 8, 24, 3);
    st_tint(WHITE);
    /* inside: hay, a wagon, tools */
    bale(-110, 0, -60, 0.1f); bale(-110, 0, -20, -0.05f); bale(-60, 0, -70, 0.05f); bale(-110, 32, -40, 0.0f); bale(-60, 32, -70, 0.0f); bale(-110, 64, -40, 0.1f);
    cart(70, -30, 0.2f, pg_rgb(200, 170, 130));
    bale(60, 44, -34, 0.3f);
    barrel(130, 0, -70); barrel(130, 0, -30); crate(-20, 0, 60, 18); crate(20, 0, 70, 15);
    st_mount(1);
    { int k[3] = { IT_POT, IT_BOTTLE, IT_JAR }; PG_Color t[3] = { WHITE, pg_rgb(255, 230, 150), pg_rgb(230, 210, 190) }; shelf(M_PLANK, 40, 70, zb + tw * 0.5f + 9, 56, 9, k, t, 3, 1.0f); }
    st_mount(0);
    lath(M_BARREL, LV_POT, 20, 0, -80, 10, 20, 0, 10); lath(M_IRON, LV_POT, -10, 0, -70, 9, 24, 0, 10);
    fpop();
    /* outside */
    lath(M_HAY, LV_CONE, 330, 0, -120, 60, 100, 0, 10); lath(M_HAY, LV_CONE, 410, 0, -60, 46, 80, 0, 10);
    bale(-330, 0, 20, 0.3f); bale(-300, 0, -40, -0.1f); bale(-318, 32, -10, 0.2f);
    fence(-440, 110, -240, 130, 5); fence(300, 130, 460, 100, 4);
    crate(-260, 0, 100, 16); barrel(-224, 0, 112);
    /* scenery */
    hill(-560, -560, 640, 170, 300, E_WHEAT, pg_rgb(255, 225, 175)); hill(520, -620, 640, 190, 300, E_GRASS, pg_rgb(210, 220, 160));
    far_house(-600, -480, 70, 80, 50, M_PLASTER, pg_rgb(240, 220, 190), M_TILE, WHITE, 0.2f, 2);
    prop(PR_CYL, M_PLASTER, 560, 0, -440, 30, 120, 30, pg_rgb(235, 230, 225), 0, 0); prop(PR_CONE, M_SLATE, 560, 240, -440, 36, 36, 36, WHITE, 0, 0);
    tree(-440, -330, 1.3f, pg_rgb(235, 215, 140)); tree(440, -300, 1.2f, pg_rgb(240, 200, 130)); tree(-520, -240, 1.0f, pg_rgb(225, 205, 140));
    mount(-800, -1600, 1.7f, pg_rgb(205, 175, 195)); mount(400, -1800, 2.0f, pg_rgb(200, 170, 190));
    cloud(-300, 450, -1800, 700, pg_rgb(255, 205, 170)); cloud(450, 380, -1900, 600, pg_rgb(255, 190, 160));
    prop(PR_SPRITE, 1, 560, 160, -1950, 340, 340, 0, pg_rgb(255, 190, 120), PRF_UNLIT | PRF_NOFOG, 0);
}

/* ------------------------------------------------------------------ 6  blacksmith's forge */
static void a_forge(void)
{
    fpush(-10, -150, -0.26f);
    const float hw = 190, tw = 16, zf = 92, zb = -92, ch = 62, cw = 95; const int nrow = 2;
    const float ye = nrow * ch + 14;
    decal(E_FLAG, 0, 0, hw + 14, zf + 16, 70, 0.3f, pg_rgb(150, 140, 150));
    decal(E_FLAG, 0, 0, hw - tw, zf - tw * 0.5f, 70, 0.6f, pg_rgb(110, 100, 110));
    st_tint(pg_rgb(205, 190, 200));
    static const Op front[] = { { 1, 0, 2, 2, OP_HOLE } };
    wall(M_BRICK, 0, zf, 4, nrow, cw, ch, tw, front, 1, M_TIMBER, 14);
    wall(M_BRICK, 0, zb, 4, nrow, cw, ch, tw, NULL, 0, M_TIMBER, 14);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_BRICK, 0, 0, 2, nrow, 84, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_BRICK, 0, 0, 2, nrow, 84, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    st_tint(pg_rgb(180, 190, 215));
    gable_roof_x(M_SLATE, M_BRICK, hw - tw * 0.5f, tw, ye, zf + tw * 0.5f, 60, 8, 22, 3);
    st_tint(pg_rgb(205, 190, 200));
    st_uv(UV_WALL);
    for (int k = 0; k < 4; k++) bxb(M_BRICK, hw + 23, (float)k * 58.0f, -10, 19.5f, 29, 28);
    bxb(M_BRICK, hw + 23, 232, -10, 23, 6, 32);
    st_tint(WHITE);
    /* hearth with a hood, an anvil on a stump, bellows, racks */
    bxb(M_BRICK, hw - tw * 0.5f - 46, 0, -30, 44, 30, 38);
    lathr(M_BRICK, LV_FRUSTUM, hw - tw * 0.5f - 46, 60 + 40, -30, 50, 80, 20, 4, 0, PG_PI * 0.25f, 0)->rsv = 0;
    st_tint(pg_rgb(255, 130, 70)); bxb(M_LOG, hw - tw * 0.5f - 46, 60, -30, 20, 3.5f, 12); st_tint(WHITE);
    next_glow(160, pg_rgb(255, 150, 70)); bxb(M_IRON, hw - tw * 0.5f - 46, 63.5f, -30, 12, 3, 6);
    lath(M_LOG, LV_CYL, -40, 0, 10, 26, 36, 0, 9);
    bxb(M_IRON, -40, 36, 10, 22, 6, 14); bxb(M_IRON, -40, 48, 10, 10, 6, 10); bxb(M_IRON, -40, 60, 10, 34, 7, 13);
    st_tint(pg_rgb(190, 130, 90)); bxb(M_SACK, 60, 0, 30, 24, 14, 17); bxb(M_SACK, 60, 28, 30, 18, 8, 14); st_tint(WHITE);
    st_mount(1);
    st_uv(UV_LONGV); bxb(M_PLANK, -70, 80, -74, 56, 3, 9);
    for (int i = 0; i < 5; i++) { st_uv(UV_LONGV); bxb(M_IRON, -112 + 20.0f * (float)i, 83, -74, 8.5f, 1.8f, 8); }
    { int k[3] = { IT_POT, IT_JAR, IT_POT }; PG_Color t[3] = { pg_rgb(150, 150, 160), WHITE, pg_rgb(170, 160, 150) }; shelf(M_PLANK, 40, 110, -74, 46, 9, k, t, 3, 1.0f); }
    st_mount(0);
    barrel(-130, 0, 60); lath(M_IRON, LV_POT, 110, 0, 50, 13, 22, 0, 10); lath(M_STONE, LV_CONE, 0, 0, -50, 30, 22, 0, 8); PC[npc - 1].tint = pg_rgb(60, 60, 70);
    for (int i = 0; i < 4; i++) { st_uv(UV_LONGV); bxb(M_IRON, -110, 6.0f * (float)i, -40 + 3.0f * (float)i, 24, 3, 3.2f); }
    crate(-140, 0, -50, 17); crate(130, 0, -70, 14);
    fpop();
    /* outside */
    log_pile(-250, -100, 3, 10, 70, M_LOG, 0.4f);
    lath(M_LOG, LV_CYL, -170, 0, 150, 18, 28, 0, 9); lath(M_STONE, LV_CYL, -170, 28, 150, 26, 8, 0, 12);
    st_uv(UV_LONGV); bxb(M_PLANK, 150, 14, 160, 40, 3, 16); bxb(M_TIMBER, 120, 0, 160, 4, 14, 14); bxb(M_TIMBER, 180, 0, 160, 4, 14, 14);
    next_glow(100, pg_rgb(255, 190, 100)); bxb(M_TIMBER, 230, 0, 160, 4, 60, 4); next_glow(100, pg_rgb(255, 190, 100)); bxb(M_GOLD, 230, 118, 160, 7, 8, 7);
    /* scenery */
    hill(-560, -560, 600, 160, 280, E_ROCK, pg_rgb(160, 150, 190)); hill(520, -600, 640, 190, 280, E_ROCK, pg_rgb(150, 140, 180));
    far_house(-620, -470, 80, 100, 55, M_PLASTER, pg_rgb(200, 180, 190), M_SLATE, WHITE, 0.2f, 2);
    far_house(560, -470, 90, 90, 55, M_BRICK, pg_rgb(180, 170, 190), M_TILE, pg_rgb(210, 190, 200), -0.2f, 2);
    pine(-460, -330, 1.4f); pine(480, -330, 1.5f); pine(-560, -270, 1.2f);
    mount(-800, -1600, 1.8f, pg_rgb(130, 130, 190)); mount(400, -1800, 2.2f, pg_rgb(125, 125, 185));
    stars(30, 130, pg_rgba(255, 240, 220, 200));
    cloud(-200, 430, -1800, 600, pg_rgb(255, 150, 120)); cloud(500, 380, -1900, 600, pg_rgb(255, 130, 110));
}

/* ------------------------------------------------------------------ dispatch */
/* ------------------------------------------------------------------ 7  wizard's library tower */
static void book_row(float x0, float y0, float z, int n, const PG_Color *cols)
{
    PG_Color keep = S_tint;
    for (int i = 0; i < n; i++) { st_tint(cols[i % 5]); float h = 13 + (float)((i * 5) % 4); st_uv(UV_FIT_Q); bxb(M_BOOKS, x0 + 11.0f * (float)i, y0, z, 4.8f, h, 10); }
    st_tint(keep); st_uv(UV_WALL);
}
static void a_library(void)
{
    static const PG_Color bk[5] = { { 200, 60, 60, 255 }, { 70, 110, 220, 255 }, { 70, 170, 100, 255 }, { 220, 170, 60, 255 }, { 150, 80, 200, 255 } };
    fpush(0, -170, -0.2f);
    const float hw = 105, tw = 16, zf = hw - tw * 0.5f, zb = -zf, ch = 78, SL = 8; const int ncol = 3;
    decal(E_FLAG, 0, 0, hw + 12, hw + 14, 70, 0.3f, pg_rgb(150, 150, 190));
    decal(E_FLOORW, 0, 0, hw - tw, hw - tw, 90, 0.6f, pg_rgb(190, 170, 200));
    float y = 0;
    for (int lev = 0; lev < 3; lev++) {
        Op fr[1] = { { 1, 0, 1, 1, lev == 0 ? OP_DOOR : OP_WIN } };
        st_tint(pg_rgb(225, 215, 245));
        /* walls of one level: panels rest on the slab below */
        for (int w = 0; w < 4; w++) {
            if (w == 0) { fpush(0, 0, 0); }
            else if (w == 1) { fpush(0, 0, PG_PI); }
            else if (w == 2) { fpush(0, 0, -PG_PI * 0.5f); }
            else { fpush(0, 0, PG_PI * 0.5f); }
            float zc = (w < 2) ? zf : (hw - tw * 0.5f), cw = (w < 2) ? 70.0f : 59.3f;
            const Op *ops = (w == 0) ? fr : NULL; int nops = (w == 0) ? 1 : 0;
            float cx0 = 0;
            /* build the wall at height y by lifting the frame: wall() builds from y=0, so lift via a y offset on the pieces */
            int first = npc;
            wall(M_PLASTER, cx0, zc, ncol, 1, cw, ch, tw, ops, nops, M_TIMBER, 0);
            for (int i = first; i < npc; i++) PC[i].p.y += y;
            fpop();
        }
        st_tint(WHITE);
        y += ch;
        st_uv(UV_WALL); st_bev(0); st_tint(pg_rgb(200, 150, 110));
        bxb(M_TIMBER, 0, y, 0, hw, SL * 0.5f, hw);
        st_bev(2.5f); st_tint(WHITE);
        y += SL;
    }
    st_tint(pg_rgb(70, 80, 130)); st_uv(UV_WALL);
    lathr(M_SLATE, LV_CONE, 0, y + 70 + EPS, 0, 163, 140, 0, 4, 0, 0, 0)->rsv = 1;
    lathr(M_GOLD, LV_CONE, 0, y + 140 + 12, 0, 9, 24, 0, 6, 0, 0, 0);
    st_tint(WHITE);
    PC[npc - 1].glow = 120; PC[npc - 1].gcol = pg_rgb(200, 180, 255);
    /* ground floor: a bookcase on the back wall, a desk */
    float yb = 0;
    st_uv(UV_LONGV);
    bxb(M_TIMBER, -62, 0, zb + tw * 0.5f + 11, 4, 60, 11); bxb(M_TIMBER, 62, 0, zb + tw * 0.5f + 11, 4, 60, 11);
    st_mount(1);
    for (int s = 0; s < 3; s++) bxb(M_PLANK, 0, 22 + 40.0f * (float)s, zb + tw * 0.5f + 11, 58, 2.5f, 11);
    st_mount(0);
    book_row(-46, yb + 24.5f, zb + tw * 0.5f + 11, 7, bk); book_row(-40, yb + 64.5f, zb + tw * 0.5f + 11, 6, bk + 0);
    table(-20, 30, 0.3f, 40, 22, 30, M_PLANK); item(IT_BOOK, -30, 34, 30, 1, bk[0]); item(IT_BOTTLE, 0, 34, 28, 1, pg_rgb(255, 160, 220));
    /* potion floor */
    float f1 = ch + SL, f2 = 2 * (ch + SL);
    table(-30, -10, 0.1f, 46, 22, 32, M_PLANK);
    for (int i = 0; i < 3; i++) item(IT_BOTTLE, -62 + 26.0f * (float)i, f1 + 36, -10, 1.0f, bk[(i + 1) % 5]);
    lath(M_IRON, LV_BOWL, 50, f1, 20, 26, 26, 0, 12);
    barrel(60, f1, -50); crate(-60, f1, 50, 15);
    /* observatory floor */
    lath(M_TIMBER, LV_CYL, 50, f2, -30, 5, 40, 0, 8);
    lath(M_CRYSTAL, LV_BALL, 50, f2 + 40, -30, 17, 32, 0, 12); PC[npc - 1].tint = pg_rgb(90, 170, 255);
    bxb(M_GOLD, -50, f2, 30, 12, 7, 12);
    lathr(M_GOLD, LV_CYL, -50, f2 + 14 + 36, 30, 6, 80, 0, 8, 0.9f, 0, 0);
    table(-40, -40, 0, 34, 20, 28, M_PLANK); item(IT_BOOK, -52, f2 + 32, -40, 1, bk[3]); item(IT_BOOK, -34, f2 + 32, -38, 1, bk[1]);
    fpop();
    /* outside: glowing crystals and lanterns */
    lath(M_CRYSTAL, LV_CRYSTAL, -200, 0, 70, 14, 78, 0, 6); PC[npc - 1].tint = pg_rgb(120, 220, 255);
    lath(M_CRYSTAL, LV_CRYSTAL, -170, 0, 100, 11, 60, 0, 6); PC[npc - 1].tint = pg_rgb(255, 130, 220);
    lath(M_CRYSTAL, LV_CRYSTAL, 230, 0, 80, 13, 70, 0, 6); PC[npc - 1].tint = pg_rgb(160, 255, 170);
    next_glow(110, pg_rgb(255, 200, 120)); bxb(M_TIMBER, 190, 0, 130, 4, 60, 4); next_glow(110, pg_rgb(255, 200, 120)); bxb(M_GOLD, 190, 118, 130, 7, 8, 7);
    /* scenery */
    hill(-560, -520, 620, 170, 280, E_GRASS, pg_rgb(90, 110, 150)); hill(520, -560, 660, 200, 280, E_GRASS, pg_rgb(80, 100, 145));
    pine(-480, -330, 1.6f); pine(-390, -260, 1.3f); pine(500, -330, 1.7f); pine(420, -260, 1.4f);
    mount(-760, -1500, 1.8f, pg_rgb(110, 110, 170)); mount(420, -1700, 2.2f, pg_rgb(100, 100, 165));
    stars(70, 200, pg_rgba(255, 250, 235, 230));
    prop(PR_SPRITE, 2, 640, 380, -2200, 700, 700, 0, pg_rgba(255, 255, 255, 120), PRF_UNLIT | PRF_NOFOG, 0);
    prop(PR_SPRITE, 1, 640, 380, -2190, 230, 230, 0, pg_rgb(255, 246, 220), PRF_UNLIT | PRF_NOFOG, 0);
}

/* ------------------------------------------------------------------ 8  harbour boathouse */
static void a_harbour(void)
{
    fpush(-110, -110, -0.18f);
    const float hw = 150, tw = 14, zf = 84, zb = -84, ch = 64, cw = 100; const int nrow = 2;
    const float ye = nrow * ch + 14;
    decal(E_DOCK, 0, 40, hw + 30, 150, 80, 0.3f, pg_rgb(210, 200, 200));
    st_tint(pg_rgb(170, 195, 215));
    static const Op front[] = { { 1, 0, 1, 2, OP_HOLE } };
    wall(M_PLANK, 0, zf, 3, nrow, cw, ch, tw, front, 1, M_TIMBER, 14);
    wall(M_PLANK, 0, zb, 3, nrow, cw, ch, tw, NULL, 0, M_TIMBER, 14);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_PLANK, 0, 0, 2, nrow, 84, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_PLANK, 0, 0, 2, nrow, 84, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    st_tint(pg_rgb(150, 170, 200));
    gable_roof_x(M_SHINGLE, M_PLANK, hw - tw * 0.5f, tw, ye, zf + tw * 0.5f, 56, 8, 20, 3);
    st_tint(WHITE);
    /* the rowboat on its cradle */
    st_uv(UV_LONGV);
    bxb(M_TIMBER, -30, 0, -6, 6, 9, 22); bxb(M_TIMBER, 34, 0, -6, 6, 9, 22);
    { static const float hull[4][2] = { { -54, 0 }, { 48, 0 }, { 62, 18 }, { -62, 20 } };
      st_tint(pg_rgb(60, 120, 190)); st_uv(UV_LONGV); prism(M_PLANK, 0, 18, -6, hull, 4, 17, 0, 0, 0); st_tint(WHITE); }
    bxb(M_PLANK, -22, 29, -6, 4, 2, 19); bxb(M_PLANK, 22, 29, -6, 4, 2, 19);
    bxb(M_PLANK, 0, 30, 16, 60, 1.6f, 2); bxb(M_PLANK, 0, 30, -28, 60, 1.6f, 2);
    /* nets, crates, barrels, traps, rope on the boathouse floor */
    st_tint(pg_rgb(150, 190, 200)); lath(M_SACK, LV_BALL, -100, 0, 40, 26, 22, 0, 10); lath(M_SACK, LV_BALL, 100, 0, 50, 22, 18, 0, 10); st_tint(WHITE);
    crate(-110, 0, -40, 18); crate(-110, 36, -40, 12); crate(-70, 0, -50, 16); crate(105, 0, -40, 16); crate(105, 32, -40, 13);
    barrel(130, 0, 10); barrel(-132, 0, 10); barrel(-132, 0, -30);
    st_tint(pg_rgb(200, 160, 100)); lath(M_SACK, LV_CYL, 60, 0, -30, 14, 10, 0, 10); lath(M_SACK, LV_CYL, -50, 0, 50, 12, 9, 0, 10); st_tint(WHITE);
    st_mount(1);
    { int k[4] = { IT_JAR, IT_POT, IT_JAR, IT_BOTTLE }; PG_Color t[4] = { WHITE, pg_rgb(220, 240, 255), pg_rgb(255, 230, 190), pg_rgb(150, 220, 255) }; shelf(M_PLANK, 70, 70, zb + tw * 0.5f + 9, 56, 9, k, t, 4, 1.0f); }
    st_mount(0);
    fpop();
    /* the pier going out into the water on the right: posts, planks, lamp */
    fpush(190, -300, 0);
    st_uv(UV_LONGV);
    for (int r = 0; r < 4; r++) for (int s = -1; s <= 1; s += 2) lath(M_LOG, LV_CYL, 38.0f * (float)s, 0, 50 - 70.0f * (float)r, 8, 46, 0, 8);
    for (int r = 0; r < 3; r++) bxb(M_PLANK, 0, 46, 28 - 70.0f * (float)r, 44, 4, 32);
    crate(-20, 50, 30, 14); barrel(24, 50, -40);
    bxb(M_TIMBER, -36, 50, -150, 3.5f, 28, 3.5f); bxb(M_TIMBER, 36, 50, -150, 3.5f, 28, 3.5f); bxb(M_PLANK, 0, 66, -150, 38, 2.5f, 2.5f);
    next_glow(100, pg_rgb(255, 190, 110)); bxb(M_TIMBER, 36, 50, 60, 3.5f, 50, 3.5f); next_glow(100, pg_rgb(255, 190, 110)); bxb(M_GOLD, 36, 108, 60, 7, 8, 7);
    fpop();
    /* a little lighthouse on a rock out in the bay */
    fpush(-470, -300, 0);
    st_uv(UV_WALL);
    lath(M_BRICK, LV_FRUSTUM, 0, 0, 0, 56, 14, 52, 10);
    for (int i = 0; i < 3; i++) { st_tint(i & 1 ? pg_rgb(255, 250, 245) : pg_rgb(240, 70, 60)); lath(M_PLASTER, LV_FRUSTUM, 0, 14 + 58.0f * (float)i, 0, 36 - 4.0f * (float)i, 58, 32 - 4.0f * (float)i, 10); }
    st_tint(WHITE);
    lath(M_IRON, LV_CYL, 0, 188, 0, 36, 6, 0, 10);
    next_glow(240, pg_rgb(255, 235, 150)); lath(M_GOLD, LV_BALL, 0, 194, 0, 14, 26, 0, 10);
    st_tint(pg_rgb(60, 160, 170)); lath(M_TILE, LV_CONE, 0, 220, 0, 30, 36, 0, 10); st_tint(WHITE);
    fpop();
    /* scenery: sea shimmer, cliffs, gulls-free sky */
    prop(PR_DECAL, E_WATER, 0, 0.2f, -1500, 2800, 400, 1000, WHITE, 0, 0);
    for (int i = 0; i < 40; i++) prop(PR_SHIMMER, 0, -800 + (float)((i * 97) % 1600), 0, -300 - (float)((i * 61) % 900), 18, 0, 0, pg_rgba(255, 190, 130, 200), 0, 0);
    hill(-760, -900, 520, 180, 260, E_ROCK, pg_rgb(150, 130, 160)); hill(760, -1100, 620, 220, 260, E_ROCK, pg_rgb(140, 120, 155));
    mount(-300, -2300, 2.2f, pg_rgb(150, 130, 180));
    cloud(-300, 400, -1800, 700, pg_rgb(255, 170, 130)); cloud(400, 340, -1900, 800, pg_rgb(255, 150, 120)); cloud(0, 220, -2000, 500, pg_rgb(255, 200, 140));
    prop(PR_SPRITE, 2, 100, 150, -2100, 900, 900, 0, pg_rgba(255, 200, 140, 180), PRF_UNLIT | PRF_NOFOG, 0);
    prop(PR_SPRITE, 1, 100, 150, -2090, 300, 300, 0, pg_rgb(255, 214, 150), PRF_UNLIT | PRF_NOFOG, 0);
    far_house(-640, -420, 70, 70, 50, M_PLASTER, pg_rgb(235, 215, 200), M_TILE, WHITE, 0.2f, 2);
}

/* ------------------------------------------------------------------ 9  greenhouse garden */
static void glass_wall(float cx, float zc, int ncol, int nrow, float cw, float ch, float th)
{
    Op ops[16]; int n = 0;
    for (int r = 0; r < nrow; r++) for (int c = 0; c < ncol && n < 16; c++) ops[n++] = (Op){ (uint8_t)c, (uint8_t)r, 1, 1, OP_WIN };
    wall(M_PLASTER, cx, zc, ncol, nrow, cw, ch, th, ops, n, M_TIMBER, 10);
}
static void plant(float x, float y0, float z, int kind, PG_Color leaf)
{
    st_tint(pg_rgb(235, 150, 110)); lath(M_URN, LV_POT, x, y0, z, 11, 20, 0, 10); st_tint(leaf);
    if (kind == 0) lath(M_LEAF, LV_BALL, x, y0 + 20, z, 15, 28, 0, 9);
    else lath(M_LEAF, LV_CONE, x, y0 + 20, z, 14, 40, 0, 8);
    st_tint(WHITE);
}
static void a_greenhouse(void)
{
    static const PG_Color lv[3] = { { 150, 255, 150, 255 }, { 190, 255, 120, 255 }, { 120, 230, 160, 255 } };
    fpush(-10, -150, -0.28f);
    const float hw = 190, tw = 8, zf = 92, zb = -92, ch = 60, cw = 95; const int nrow = 2;
    const float ye = nrow * ch + 10;
    decal(E_FLAG, 0, 0, hw + 12, zf + 16, 70, 0.3f, pg_rgb(200, 205, 195));
    decal(E_DIRT, 0, 10, hw - 20, zf - 30, 90, 0.6f, pg_rgb(150, 130, 110));
    st_tint(pg_rgb(235, 245, 235));
    glass_wall(0, zf, 4, nrow, cw, ch, tw);
    glass_wall(0, zb, 4, nrow, cw, ch, tw);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); glass_wall(0, 0, 2, nrow, 88, ch, tw); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); glass_wall(0, 0, 2, nrow, 88, ch, tw); fpop();
    st_tint(pg_rgb(235, 245, 240));
    /* glass gable roof, ridge along x */
    {
        float L = hw - tw * 0.5f, W = zf + tw * 0.5f, rise = 52, ang = atanf(rise / W), ca = cosf(ang), sa = sinf(ang), yr = ye + rise, zs = 2 * L + 5;
        float tri[3][2] = { { -W, 0 }, { W, 0 }, { 0, rise } };
        fpush(0, 0, PG_PI * 0.5f);
        st_uv(UV_FIT_Q); st_bev(0);
        prism(M_WINDOW, 0, ye, L, tri, 3, 3, 0, 0, 0); prism(M_WINDOW, 0, ye, -L, tri, 3, 3, 0, 0, 0);
        for (int side = 0; side < 2; side++) {
            float sg = side ? 1.0f : -1.0f, Lfull = (W + 14) / ca;
            for (int k = 0; k < 3; k++) {
                float t0 = Lfull * (float)k / 3.0f + (k ? 0.5f : 0), t1 = Lfull * (float)(k + 1) / 3.0f - 0.5f, tm = (t0 + t1) * 0.5f;
                bxr(M_WINDOW, sg * ca * tm - sg * sa * 1.5f, yr - sa * tm + ca * 1.5f, 0, (t1 - t0) * 0.5f, 1.5f, zs * 0.5f, 0, 0, side ? -ang : ang);
            }
        }
        st_uv(UV_LONGV); st_tint(pg_rgb(235, 245, 240)); bxr(M_TIMBER, 0, yr + 2.5f, 0, 3.5f, 3.5f, zs * 0.5f, 0, 0, PG_PI * 0.25f); st_bev(2.5f);
        fpop();
    }
    st_tint(WHITE);
    /* inside: benches with pots, big plants */
    table(-95, -40, 0, 70, 22, 34, M_PLANK);
    for (int i = 0; i < 4; i++) plant(-140 + 32.0f * (float)i, 38, -40, i & 1, lv[i % 3]);
    table(100, 20, 0.05f, 60, 22, 34, M_PLANK);
    for (int i = 0; i < 3; i++) plant(62 + 38.0f * (float)i, 38, 20, (i + 1) & 1, lv[(i + 1) % 3]);
    plant(-150, 0, 40, 0, lv[0]); plant(150, 0, -60, 1, lv[1]);
    for (int i = 0; i < 3; i++) { lath(M_PUMPKIN, LV_PUMPKIN, -40 + 36.0f * (float)i, 0, 50, 15, 22, 0, 12); }
    lath(M_URN, LV_POT, 0, 0, -50, 13, 24, 0, 10); lath(M_URN, LV_POT, 0, 24, -50, 11, 22, 0, 10);
    fpop();
    /* garden outside */
    for (int i = 0; i < 4; i++) lath(M_PUMPKIN, LV_PUMPKIN, -300 + 34.0f * (float)i, 0, 60 + 20.0f * (float)(i & 1), 17, 24, 0, 12);
    fpush(280, 40, -0.4f);
    st_uv(UV_LONGV);
    lathr(M_PLANK, LV_CYL, 0, 14, 22, 14, 5, 0, 10, 0, 0, PG_PI * 0.5f);
    bxb(M_IRON, 0, 22, -4, 22, 5, 20); bxb(M_PLANK, 0, 30, -18, 22, 6, 2); bxb(M_PLANK, 0, 30, 14, 22, 6, 2);
    bxr(M_PLANK, 18, 27, -34, 2, 2, 22, 0, 0, 0); bxr(M_PLANK, -18, 27, -34, 2, 2, 22, 0, 0, 0);
    fpop();
    lath(M_URN, LV_POT, 360, 0, -40, 11, 20, 0, 10); lath(M_URN, LV_POT, 360, 20, -40, 10, 18, 0, 10); lath(M_URN, LV_POT, 385, 0, -30, 11, 20, 0, 10);
    lath(M_IRON, LV_POT, -250, 0, 130, 12, 22, 0, 10);
    fence(-440, 140, -260, 170, 5);
    /* scenery */
    hill(-560, -560, 640, 150, 280, E_GRASS, pg_rgb(200, 235, 190)); hill(520, -600, 640, 180, 280, E_GRASS, pg_rgb(185, 225, 175));
    far_house(-600, -470, 90, 90, 55, M_PLASTER, pg_rgb(245, 235, 210), M_TILE, WHITE, 0.2f, 2);
    tree(-440, -330, 1.4f, WHITE); tree(440, -330, 1.3f, pg_rgb(220, 255, 200)); tree(560, -260, 1.0f, WHITE); tree(-520, -250, 1.0f, pg_rgb(230, 255, 210));
    mount(-800, -1600, 1.7f, pg_rgb(200, 215, 240)); mount(420, -1800, 2.0f, pg_rgb(195, 210, 240));
    cloud(-300, 470, -1800, 650, WHITE); cloud(450, 400, -1900, 600, WHITE);
    prop(PR_SPRITE, 1, 500, 330, -1950, 240, 240, 0, pg_rgb(255, 250, 220), PRF_UNLIT | PRF_NOFOG, 0);
}

/* ------------------------------------------------------------------ 10  snowy mountain cabin */
static void a_cabin(void)
{
    fpush(-30, -150, 0.3f);
    const float hw = 170, tw = 18, zf = 92, zb = -92, ch = 60, cw = 85; const int nrow = 2;
    const float ye = nrow * ch + 14;
    decal(E_FLOORW, 0, 0, hw - tw, zf - tw * 0.5f, 85, 0.6f, pg_rgb(200, 180, 160));
    st_tint(pg_rgb(200, 150, 120));
    static const Op front[] = { { 2, 0, 1, 2, OP_DOOR }, { 0, 1, 1, 1, OP_WIN } };
    static const Op back[] = { { 1, 1, 1, 1, OP_WIN } };
    wall(M_LOGWALL, 0, zf, 4, nrow, cw, ch, tw, front, 2, M_TIMBER, 14);
    wall(M_LOGWALL, 0, zb, 4, nrow, cw, ch, tw, back, 1, M_TIMBER, 14);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_LOGWALL, 0, 0, 2, nrow, 78, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_LOGWALL, 0, 0, 2, nrow, 78, ch, tw, NULL, 0, M_TIMBER, 14); fpop();
    st_tint(WHITE);
    st_tint(pg_rgb(240, 245, 255)); st_bev(3.5f);
    gable_roof_x(M_SNOW, M_LOGWALL, hw - tw * 0.5f, tw, ye, zf + tw * 0.5f, 62, 12, 24, 3);
    st_bev(2.5f); st_tint(WHITE);
    /* icicles under the front eave */
    st_mount(1);
    for (int i = 0; i < 5; i++) {
        float x = -hw - 14 + 56.0f * (float)i + (float)(i & 1) * 10;
        if (x > hw + 16) break;
        st_tint(pg_rgb(200, 235, 255));
        lathr(M_ICE, LV_CONE, 0, 0, 0, 4, 20, 0, 6, 0, 0, 0);
        PC[npc - 1].p = l2w(i % 2 ? -hw - 20 : hw + 20, ye - 10 - 6.0f * (float)(i & 1), -30.0f + 30.0f * (float)i);
        PC[npc - 1].ay = v3(0, -1, 0); PC[npc - 1].az = v3(0, 0, 1);
        PC[npc - 1].ax = v3(-1, 0, 0);
    }
    st_mount(0); st_tint(WHITE);
    /* stone chimney on the left */
    st_uv(UV_WALL);
    for (int k = 0; k < 4; k++) bxb(M_BRICK, -hw - 23, (float)k * 58.0f, 0, 19.5f, 29, 28);
    bxb(M_BRICK, -hw - 23, 232, 0, 23, 6, 32);
    /* inside: iron stove, bunk, table, chair, shelves */
    lath(M_IRON, LV_BARREL, -110, 0, -40, 20, 52, 0, 10); lath(M_IRON, LV_CYL, -110, 52, -40, 5, 56, 0, 8);
    bxb(M_PLANK, 90, 0, -50, 52, 10, 24); st_tint(pg_rgb(220, 90, 80)); bxb(M_SACK, 90, 20, -50, 49, 6, 22); st_tint(WHITE);
    bxb(M_PLANK, 90, 36, -50, 52, 6, 24); bxb(M_TIMBER, 40, 0, -50, 3, 42, 3); bxb(M_TIMBER, 140, 0, -50, 3, 42, 3);
    table(-20, 24, 0.2f, 38, 22, 30, M_PLANK); item(IT_BOWL, -20, 34, 24, 1.0f, WHITE); item(IT_JAR, -34, 34, 28, 1, WHITE);
    chair(-70, 40, 0.8f, M_PLANK);
    log_pile(-80, -20, 2, 9, 40, M_LOG, 0.0f);
    st_mount(1);
    { int k[3] = { IT_POT, IT_JAR, IT_POT }; PG_Color t[3] = { WHITE, pg_rgb(255, 220, 190), WHITE }; shelf(M_PLANK, 60, 70, zb + tw * 0.5f + 9, 50, 9, k, t, 3, 1.0f); }
    st_mount(0);
    fpop();
    /* outside: woodpile, ski rack, sled, snowman */
    log_pile(-290, -90, 3, 10, 70, M_LOG, 0.35f);
    fpush(250, 70, -0.5f);
    st_uv(UV_LONGV);
    bxb(M_TIMBER, -26, 0, 0, 3.5f, 38, 3.5f); bxb(M_TIMBER, 26, 0, 0, 3.5f, 38, 3.5f);
    bxb(M_TIMBER, 0, 54, 0, 30, 2.5f, 2.5f); bxb(M_TIMBER, 0, 30, 0, 30, 2.5f, 2.5f);
    for (int i = 0; i < 3; i++) { st_tint(i == 1 ? pg_rgb(220, 60, 60) : pg_rgb(60, 110, 220)); bxb(M_PLANK, 0, 56.5f, -9 + 9.0f * (float)i, 40, 1.5f, 3.4f); st_tint(WHITE); }
    fpop();
    st_uv(UV_LONGV);
    bxb(M_PLANK, 180, 5, 150, 36, 2, 14); bxb(M_TIMBER, 180, 0, 140, 36, 2.5f, 2); bxb(M_TIMBER, 180, 0, 160, 36, 2.5f, 2);
    st_tint(pg_rgb(245, 250, 255));
    lath(M_SNOW, LV_BALL, -190, 0, 160, 28, 52, 0, 10); lath(M_SNOW, LV_BALL, -190, 50, 160, 21, 40, 0, 10); lath(M_SNOW, LV_BALL, -190, 88, 160, 15, 28, 0, 10);
    st_tint(WHITE);
    lathr(M_PUMPKIN, LV_CONE, -190, 96, 178, 4, 22, 0, 6, PG_PI * 0.5f, 0, 0);
    st_tint(pg_rgb(60, 50, 70)); lath(M_IRON, LV_CYL, -190, 112, 160, 16, 4, 0, 10); lath(M_IRON, LV_CYL, -190, 116, 160, 10, 16, 0, 10); st_tint(WHITE);
    next_glow(100, pg_rgb(255, 200, 120)); bxb(M_TIMBER, 20, 0, 170, 4, 55, 4); next_glow(100, pg_rgb(255, 200, 120)); bxb(M_GOLD, 20, 108, 170, 7, 8, 7);
    /* scenery */
    hill(-560, -540, 640, 170, 280, E_SNOW, pg_rgb(230, 235, 255)); hill(520, -600, 640, 200, 280, E_SNOW, pg_rgb(220, 228, 255));
    pine(-440, -320, 1.7f); pine(-360, -250, 1.4f); pine(480, -320, 1.8f); pine(400, -250, 1.5f); pine(-540, -220, 1.3f); pine(560, -240, 1.4f);
    mount(-760, -1500, 1.9f, pg_rgb(210, 215, 240)); mount(420, -1700, 2.3f, pg_rgb(205, 212, 240)); mount(-100, -2000, 2.6f, pg_rgb(200, 208, 238));
    cloud(-300, 430, -1800, 700, pg_rgb(255, 210, 220)); cloud(450, 380, -1900, 600, pg_rgb(255, 200, 215));
    stars(25, 90, pg_rgba(255, 245, 240, 160));
}

/* ------------------------------------------------------------------ 11  old stone bridge with a toll hut */
static void a_bridge(void)
{
    fpush(0, -120, 0);
    decal(E_FLAG, -440, 0, 210, 60, 70, 0.3f, pg_rgb(200, 205, 205)); decal(E_FLAG, 440, 0, 210, 60, 70, 0.3f, pg_rgb(200, 205, 205));
    const float Ri = 96, Ro = 118;
    st_uv(UV_WALL); st_tint(pg_rgb(215, 215, 225));
    for (int k = 0; k < 9; k++) {
        float a0 = PG_PI * (float)k / 9.0f, a1 = PG_PI * (float)(k + 1) / 9.0f;
        float pts[4][2] = { { Ri * cosf(a0), Ri * sinf(a0) }, { Ro * cosf(a0), Ro * sinf(a0) }, { Ro * cosf(a1), Ro * sinf(a1) }, { Ri * cosf(a1), Ri * sinf(a1) } };
        prism(M_STONE, 0, 0, 0, pts, 4, 58, 0, 0, 0);
    }
    bxb(M_BRICK, -(Ro + 58), 0, 0, 58, 59, 60); bxb(M_BRICK, (Ro + 58), 0, 0, 58, 59, 60);
    st_uv(UV_WALL); st_bev(1.5f);
    bxb(M_STONE, -146, 118, 0, 88, 7, 60); bxb(M_STONE, 146, 118, 0, 88, 7, 60); bxb(M_STONE, 0, 117, 0, 58, 7.5f, 60);
    st_bev(2.5f);
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) bxb(M_BRICK, -208.0f + 104.0f * (float)i, 132, 52.0f * (float)s, 51, 14, 7);
    st_tint(WHITE);
    next_glow(100, pg_rgb(255, 210, 120)); bxb(M_TIMBER, -240, 132, 46, 4, 40, 4); next_glow(100, pg_rgb(255, 210, 120)); bxb(M_GOLD, -240, 172, 46, 7, 8, 7);
    fpop();
    /* the toll hut on the right bank */
    fpush(335, -150, -0.35f);
    const float hw = 80, tw = 14, zf = 55, zb = -55, ch = 52, cw = 80; const int nrow = 2;
    const float ye = nrow * ch + 12;
    decal(E_FLOORW, 0, 0, hw - tw, zf - tw * 0.5f, 60, 0.6f, WHITE);
    st_tint(pg_rgb(210, 170, 130));
    static const Op front[] = { { 0, 0, 1, 2, OP_DOOR } };
    static const Op sideop[] = { { 0, 1, 1, 1, OP_WIN } };
    wall(M_LOGWALL, 0, zf, 2, nrow, cw, ch, tw, front, 1, M_TIMBER, 12);
    wall(M_LOGWALL, 0, zb, 2, nrow, cw, ch, tw, NULL, 0, M_TIMBER, 12);
    fpush(-(hw - tw * 0.5f), 0, -PG_PI * 0.5f); wall(M_LOGWALL, 0, 0, 2, nrow, 48, ch, tw, sideop, 1, M_TIMBER, 12); fpop();
    fpush((hw - tw * 0.5f), 0, PG_PI * 0.5f); wall(M_LOGWALL, 0, 0, 2, nrow, 48, ch, tw, sideop, 1, M_TIMBER, 12); fpop();
    st_tint(pg_rgb(190, 120, 90));
    gable_roof_x(M_SHINGLE, M_LOGWALL, hw - tw * 0.5f, tw, ye, zf + tw * 0.5f, 38, 7, 16, 2);
    st_tint(WHITE);
    crate(-30, 0, -20, 16); barrel(40, 0, -25); sack(-34, 32, -20, 0.8f, WHITE);
    st_tint(pg_rgb(220, 200, 150)); item(IT_BOWL, 36, 46, -25, 0.9f, WHITE); st_tint(WHITE);
    fpop();
    /* the toll barrier across the road, a bell post */
    fpush(270, -10, 0);
    st_uv(UV_LONGV);
    bxb(M_TIMBER, 0, 0, -56, 5, 38, 5); bxb(M_TIMBER, 0, 0, 56, 5, 38, 5);
    st_tint(pg_rgb(240, 70, 60)); bxb(M_PLANK, 0, 76, 0, 4, 3.5f, 66); st_tint(WHITE);
    fpop();
    bxb(M_TIMBER, 330, 0, 60, 4, 50, 4); lath(M_GOLD, LV_BOWL, 330, 100, 60, 12, 13, 0, 10);
    /* river and banks */
    prop(PR_DECAL, E_WATER, 0, 0.25f, -800, 150, 400, 680, WHITE, 0, 0);
    for (int i = 0; i < 30; i++) prop(PR_SHIMMER, 0, -130 + (float)((i * 53) % 260), 0, -500 - (float)((i * 71) % 700), 16, 0, 0, pg_rgba(255, 255, 255, 190), 0, 0);
    hill(-600, -620, 560, 190, 300, E_GRASS, pg_rgb(185, 220, 180)); hill(620, -640, 560, 220, 300, E_GRASS, pg_rgb(175, 215, 170));
    tree(-470, -330, 1.4f, WHITE); tree(-540, -240, 1.1f, pg_rgb(220, 255, 205)); pine(520, -330, 1.5f); tree(470, -440, 1.2f, WHITE);
    mount(-700, -1500, 1.9f, pg_rgb(190, 200, 235)); mount(380, -1800, 2.3f, pg_rgb(185, 195, 232));
    cloud(-300, 450, -1800, 700, WHITE); cloud(450, 400, -1900, 600, WHITE);
}

/* ------------------------------------------------------------------ 12  castle gatehouse */
static void merlons(float x0, float x1, float y0, float z, int n, int mat)
{
    st_uv(UV_WALL);
    for (int i = 0; i < n; i++) bxb(mat, x0 + (x1 - x0) * (n > 1 ? (float)i / (float)(n - 1) : 0.5f), y0, z, 14, 13, 8);
}
static void a_castle(void)
{
    fpush(0, -150, 0);
    decal(E_FLAG, 0, 20, 118, 200, 80, 0.3f, pg_rgb(130, 135, 170));
    const float tw = 16, ch = 46, cw = 60;
    st_tint(pg_rgb(185, 190, 225));
    static const Op gate[] = { { 1, 0, 2, 3, OP_HOLE } };
    wall(M_BRICK, 0, 0, 4, 3, cw, ch, tw, gate, 1, M_STONE, 40);
    wall(M_BRICK, 0, -120, 4, 3, cw, ch, tw, NULL, 0, M_STONE, 40);
    merlons(-100, 100, 178, 0, 5, M_STONE);
    st_uv(UV_WALL); st_bev(0); bxb(M_STONE, 0, 178, -60, 120, 5, 66); st_bev(2.5f);
    merlons(-100, 100, 188, -120, 5, M_STONE);
    st_mount(1); st_uv(UV_FIT_HALF); st_bev(0); bxb(M_GRATE, 0, 60, 0, 57, 39, 3); st_bev(2.5f); st_mount(0);
    /* flanking towers: stacked blocks, a parapet and merlons */
    for (int s = -1; s <= 1; s += 2) {
        float cx = 180.0f * (float)s;
        st_uv(UV_WALL); st_tint(pg_rgb(175, 180, 220));
        for (int k = 0; k < 5; k++) bxb(M_BRICK, cx, 44.0f * (float)k, -60, 60, 22, 68);
        bxb(M_STONE, cx, 220, -60, 68, 5, 76);
        for (int i = 0; i < 3; i++) { float x = cx - 40 + 40.0f * (float)i; bxb(M_STONE, x, 230, 10, 14, 13, 8); bxb(M_STONE, x, 230, -130, 14, 13, 8); }
        bxb(M_STONE, cx - 56, 230, -60, 8, 13, 14); bxb(M_STONE, cx + 56, 230, -60, 8, 13, 14);
        st_tint(WHITE);
        st_mount(1); st_uv(UV_FIT_HALF); st_bev(0); bxb(M_BANNER, cx, 96, 9.8f, 22, 44, 1.4f); st_bev(2.5f); st_mount(0);
    }
    st_mount(1);
    next_glow(120, pg_rgb(255, 170, 80)); bxb(M_GOLD, -90, 70, 9, 5, 9, 5);
    next_glow(120, pg_rgb(255, 170, 80)); bxb(M_GOLD, 90, 70, 9, 5, 9, 5);
    st_mount(0);
    /* the guard room behind the gate */
    st_uv(UV_LONGV);
    bxb(M_TIMBER, 0, 0, -70, 36, 14, 18); table(0, -60, 0.1f, 38, 18, 30, M_PLANK);
    for (int s = -1; s <= 1; s += 2) { lath(M_LOG, LV_CYL, 34.0f * (float)s, 0, -30, 11, 20, 0, 8); }
    for (int i = 0; i < 2; i++) {
        float x = -80.0f + 160.0f * (float)i;
        st_tint(pg_rgb(130, 85, 55)); bxb(M_CRATE, x, 0, -100, 22, 12, 13); st_tint(pg_rgb(90, 90, 110)); bxb(M_IRON, x, 24, -100, 22, 4, 13); st_tint(WHITE);
        st_tint(pg_rgb(255, 225, 130)); for (int k = 0; k < 2; k++) bxb(M_GOLD, x - 8 + 16.0f * (float)k, 28, -100, 7, 3, 4); st_tint(WHITE);
    }
    barrel(-110, 0, -50); barrel(110, 0, -50); barrel(-80, 0, -20); crate(90, 0, -20, 14);
    fpop();
    /* scenery: curtain walls, hills, moon, stars */
    prop(PR_BOX, M_BRICK, -620, 0, -520, 240, 70, 16, pg_rgb(120, 125, 170), 0, 0.15f); prop(PR_BOX, M_BRICK, 640, 0, -520, 240, 70, 16, pg_rgb(120, 125, 170), 0, -0.15f);
    prop(PR_CYL, M_BRICK, -380, 0, -560, 40, 100, 40, pg_rgb(130, 135, 180), 0, 0); prop(PR_CONE, M_SLATE, -380, 200, -560, 52, 40, 52, pg_rgb(80, 90, 150), 0, 0);
    prop(PR_CYL, M_BRICK, 420, 0, -560, 40, 90, 40, pg_rgb(130, 135, 180), 0, 0); prop(PR_CONE, M_SLATE, 420, 180, -560, 52, 40, 52, pg_rgb(80, 90, 150), 0, 0);
    hill(-760, -900, 620, 190, 300, E_GRASS, pg_rgb(70, 90, 130)); hill(760, -950, 620, 210, 300, E_GRASS, pg_rgb(65, 85, 125));
    pine(-480, -330, 1.6f); pine(520, -330, 1.7f); pine(-560, -260, 1.3f); pine(580, -250, 1.4f);
    mount(-760, -1500, 1.9f, pg_rgb(100, 105, 170)); mount(420, -1800, 2.3f, pg_rgb(95, 100, 165));
    stars(70, 200, pg_rgba(255, 252, 240, 235));
    prop(PR_SPRITE, 2, -520, 360, -2200, 800, 800, 0, pg_rgba(255, 255, 255, 130), PRF_UNLIT | PRF_NOFOG, 0);
    prop(PR_SPRITE, 1, -520, 360, -2190, 260, 260, 0, pg_rgb(255, 248, 224), PRF_UNLIT | PRF_NOFOG, 0);
}

/* ------------------------------------------------------------------ dispatch */
int area_make(int n, Piece *pc, int maxp, Prop *pr, int *npr, int maxpr_)
{
    PC = pc; npc = 0; maxpc = maxp; PR = pr; pnpr = npr; *npr = 0; maxpr = maxpr_;
    nfs = 1; FS[0] = (Frm){ 0, 0, 0 };
    S_bev = 2.5f; S_uv = UV_WALL; S_mount = 0; N_glow = 0; N_spin = 0; S_tint = WHITE;
    switch (((n % 12) + 12) % 12) {
    case 0: a_cottage(); break;
    case 1: a_market(); break;
    case 2: a_windmill(); break;
    case 3: a_tower(); break;
    case 4: a_barn(); break;
    case 5: a_forge(); break;
    case 6: a_library(); break;
    case 7: a_harbour(); break;
    case 8: a_greenhouse(); break;
    case 9: a_cabin(); break;
    case 10: a_bridge(); break;
    default: a_castle(); break;
    }
    return npc;
}

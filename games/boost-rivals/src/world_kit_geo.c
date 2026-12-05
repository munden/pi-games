/* world_kit_geo.c - geometry helpers of the prop kit: walls tiled with a facade texture, boxes, roofs, prisms, crossed cards.
 * All of it builds into the shared per-segment mesh builders; nothing allocates here. */
#include "world_kit.h"

PG_V3 kp(const KCtx *c, float x, float y, float z)
{
    return pg_v3(c->o.x + c->U.x * x + c->W.x * z, c->o.y + y, c->o.z + c->U.z * x + c->W.z * z);
}
float kr(const KCtx *c, int k) { return w_hf(c->seed * 2654435761u + (uint32_t)k * 7919u + 13u); }
PG_Color kcol(const KCtx *c, float mul)
{
    float r = (float)c->base.r * mul, g = (float)c->base.g * mul, b = (float)c->base.b * mul;
    return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b));
}
BR_MB *kmb(const KCtx *c, int role) { return c->mb[lt_cat(role)]; }

static PG_V3 vsub(PG_V3 a, PG_V3 b) { return pg_v3_sub(a, b); }
static PG_V3 vlerp(PG_V3 a, PG_V3 b, float t) { return pg_v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }

void kquad(KCtx *c, int role, PG_V3 a, PG_V3 b, PG_V3 cc, PG_V3 d, float mul, PG_V3 hint, int two)
{
    PG_V3 p[4] = { a, b, cc, d };
    PG_Color col = kcol(c, mul), c4[4] = { col, col, col, col };
    br_mb_quad_uv(kmb(c, role), p, KU(role), c4, &hint, two);
}
void kquad_crop(KCtx *c, int role, PG_V3 a, PG_V3 b, PG_V3 cc, PG_V3 d, float fu, float fv, float mul, PG_V3 hint, int two)
{
    BR_UV u = KU(role);
    BR_UV cr = { u.u0, u.v1 - (u.v1 - u.v0) * fv, u.u0 + (u.u1 - u.u0) * fu, u.v1 };
    PG_V3 p[4] = { a, b, cc, d };
    PG_Color col = kcol(c, mul), c4[4] = { col, col, col, col };
    br_mb_quad_uv(kmb(c, role), p, cr, c4, &hint, two);
}

/* outward normal convention for walls: for a wall from local (x0,z0) to (x1,z1) it is (dz, -dx) in local plan */
void kwall(KCtx *c, int role, float x0, float z0, float x1, float z1, float y0, float y1, float tw, float th, float mul, int two)
{
    float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
    if (len < 0.05f || y1 <= y0) return;
    PG_V3 hint = vsub(kp(c, dz, 0, -dx), kp(c, 0, 0, 0));
    PG_V3 A = kp(c, x0, y0, z0), B = kp(c, x1, y0, z1), H = pg_v3(0, y1 - y0, 0);
    if (tw <= 0 || th <= 0) { kquad(c, role, A, B, pg_v3_add(B, H), pg_v3_add(A, H), mul, hint, two); return; }
    int nu = (int)ceilf(len / tw - 0.001f), nv = (int)ceilf((y1 - y0) / th - 0.001f);
    if (nu < 1) nu = 1;
    if (nv < 1) nv = 1;
    for (int j = 0; j < nv; j++) {
        float v0 = (float)j * th, v1 = fminf((float)(j + 1) * th, y1 - y0), fv = (v1 - v0) / th;
        for (int i = 0; i < nu; i++) {
            float u0 = (float)i * tw, u1 = fminf((float)(i + 1) * tw, len), fu = (u1 - u0) / tw;
            PG_V3 a = vlerp(A, B, u0 / len), b = vlerp(A, B, u1 / len);
            a.y += v0; b.y += v0;
            PG_V3 d = a, cc = b; d.y += v1 - v0; cc.y += v1 - v0;
            kquad_crop(c, role, a, b, cc, d, fu, fv, mul, hint, two);
        }
    }
}

/* mask: 1 road face (x = cx - hx), 2 back face, 4 face at z = +hz, 8 face at z = -hz, 16 top */
void kbox(KCtx *c, int role_side, int role_top, float cx, float cz, float hx, float hz, float y0, float y1, float tw, float th, float mul, int mask)
{
    if (mask & 1) kwall(c, role_side, cx - hx, cz + hz, cx - hx, cz - hz, y0, y1, tw, th, mul, 0);
    if (mask & 2) kwall(c, role_side, cx + hx, cz - hz, cx + hx, cz + hz, y0, y1, tw, th, mul * 0.78f, 0);
    if (mask & 4) kwall(c, role_side, cx - hx, cz + hz, cx + hx, cz + hz, y0, y1, tw, th, mul * 0.88f, 0);
    if (mask & 8) kwall(c, role_side, cx + hx, cz - hz, cx - hx, cz - hz, y0, y1, tw, th, mul * 0.84f, 0);
    if ((mask & 16) && role_top >= 0) kroof_flat(c, role_top, cx, cz, hx, hz, y1, mul * 1.08f);
}

void kroof_flat(KCtx *c, int role, float cx, float cz, float hx, float hz, float y, float mul)
{
    PG_V3 up = pg_v3(0, 1, 0);
    kquad(c, role, kp(c, cx - hx, y, cz - hz), kp(c, cx - hx, y, cz + hz), kp(c, cx + hx, y, cz + hz), kp(c, cx + hx, y, cz - hz), mul, up, 0);
}

void kroof_hip(KCtx *c, int role, float cx, float cz, float hx, float hz, float y, float h, float ridge, float mul)
{
    float rz = hz * ridge;                              /* half length of the ridge along z */
    PG_V3 e00 = kp(c, cx - hx, y, cz - hz), e01 = kp(c, cx - hx, y, cz + hz), e11 = kp(c, cx + hx, y, cz + hz), e10 = kp(c, cx + hx, y, cz - hz);
    PG_V3 r0 = kp(c, cx, y + h, cz - rz), r1 = kp(c, cx, y + h, cz + rz);
    PG_V3 hint;
    hint = vsub(kp(c, -h, hx, 0), kp(c, 0, 0, 0));      /* road side slope */
    kquad(c, role, e00, e01, r1, r0, mul * 1.0f, hint, 0);
    hint = vsub(kp(c, h, hx, 0), kp(c, 0, 0, 0));
    kquad(c, role, e11, e10, r0, r1, mul * 0.82f, hint, 0);
    BR_UV u = KU(role);
    float t0[6] = { u.u0, u.v1, u.u1, u.v1, 0.5f * (u.u0 + u.u1), u.v0 };
    PG_Color col = kcol(c, mul * 0.9f);
    hint = vsub(kp(c, 0, hx, hz + h), kp(c, 0, 0, 0));
    br_mb_tri(kmb(c, role), e01, e11, r1, t0, col, &hint, 0);
    hint = vsub(kp(c, 0, hx, -hz - h), kp(c, 0, 0, 0));
    br_mb_tri(kmb(c, role), e10, e00, r0, t0, col, &hint, 0);
}

void kroof_gable(KCtx *c, int role, int wall_role, float cx, float cz, float hx, float hz, float y, float h, float mul)
{
    PG_V3 e00 = kp(c, cx - hx, y, cz - hz), e01 = kp(c, cx - hx, y, cz + hz), e11 = kp(c, cx + hx, y, cz + hz), e10 = kp(c, cx + hx, y, cz - hz);
    PG_V3 r0 = kp(c, cx, y + h, cz - hz), r1 = kp(c, cx, y + h, cz + hz);
    PG_V3 hint = vsub(kp(c, -h, hx, 0), kp(c, 0, 0, 0));
    kquad(c, role, e00, e01, r1, r0, mul, hint, 0);
    hint = vsub(kp(c, h, hx, 0), kp(c, 0, 0, 0));
    kquad(c, role, e11, e10, r0, r1, mul * 0.82f, hint, 0);
    BR_UV u = KU(wall_role);
    float t0[6] = { u.u0, u.v1, u.u1, u.v1, 0.5f * (u.u0 + u.u1), u.v0 };
    PG_Color col = kcol(c, mul * 0.88f);
    hint = vsub(kp(c, 0, 0, 1), kp(c, 0, 0, 0));
    br_mb_tri(kmb(c, wall_role), e01, e11, r1, t0, col, &hint, 0);
    hint = vsub(kp(c, 0, 0, -1), kp(c, 0, 0, 0));
    br_mb_tri(kmb(c, wall_role), e10, e00, r0, t0, col, &hint, 0);
}

void kprism_a(KCtx *c, int role, PG_V3 a, PG_V3 b, float ra, float rb, int n, float mul, int cap)
{
    br_mb_prism(kmb(c, role), a, b, ra, rb, n, KU(role), kcol(c, mul), cap);
}
void kprismv(KCtx *c, int role, float x, float z, float y0, float y1, float ra, float rb, int n, float mul, int cap)
{
    kprism_a(c, role, kp(c, x, y0, z), kp(c, x, y1, z), ra, rb, n, mul, cap);
}

/* n crossed double-sided cards centred on (cx, cz): trees, bushes, reeds */
void kcards(KCtx *c, int role, float cx, float cz, float y0, float w, float h, float yaw, float mul, int n)
{
    for (int k = 0; k < n; k++) {
        float a = yaw + PG_PI * (float)k / (float)n, dx = cosf(a) * w * 0.5f, dz = sinf(a) * w * 0.5f;
        PG_V3 p0 = kp(c, cx - dx, y0, cz - dz), p1 = kp(c, cx + dx, y0, cz + dz);
        PG_V3 p2 = p1, p3 = p0;
        p2.y += h; p3.y += h;
        PG_V3 hint = vsub(kp(c, dz, 0, -dx), kp(c, 0, 0, 0));
        kquad(c, role, p0, p1, p2, p3, mul, hint, 1);
    }
}

void kskirt(KCtx *c, float cx, float cz, float hx, float hz, float y_top)
{
    float lo = c->ylo - 0.8f - c->o.y;
    if (lo > -0.3f) lo = -0.3f;
    if (y_top <= lo + 0.05f) return;
    kbox(c, KR_CONC, -1, cx, cz, hx, hz, lo, y_top, 4.0f, 4.0f, 0.85f, 1 | 2 | 4 | 8);
}

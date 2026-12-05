/* world_kit_nat.c - nature, water and parasol builders of the kit: tree species as crossed cards (LOD 2 = one card), bushes, rocks,
 * cliff faces, reeds, boats, piers.  p0 is a size multiplier (0 = 1).  Local frame as in world_kit_props.c. */
#include "world_kit.h"

static float sz(const KCtx *c) { return c->p0 > 0.05f ? c->p0 : 1.0f; }
static int ncards(const KCtx *c) { return c->lod == 0 ? 2 : c->lod == 1 ? 2 : 1; }

void kn_palm(KCtx *c)
{
    float s = sz(c), h = (7.0f + 2.5f * kr(c, 1)) * s;
    kcards(c, KR_T_PALM, 0, 0, 0, h * 1.25f, h * 1.12f, kr(c, 2) * PG_PI, 1.0f + 0.1f * kr(c, 3), ncards(c));
}
void kn_broad(KCtx *c)
{
    float s = sz(c), h = (8.0f + 3.0f * kr(c, 1)) * s;
    kcards(c, KR_T_BROAD, 0, 0, 0, h * 0.95f, h, kr(c, 2) * PG_PI, 0.9f + 0.2f * kr(c, 3), ncards(c));
}
void kn_pine(KCtx *c)
{
    float s = sz(c), h = (9.0f + 4.0f * kr(c, 1)) * s;
    kcards(c, KR_T_PINE, 0, 0, 0, h * 0.62f, h, kr(c, 2) * PG_PI, 0.9f + 0.2f * kr(c, 3), ncards(c));
}
void kn_cypress(KCtx *c)
{
    float s = sz(c), h = (8.0f + 3.0f * kr(c, 1)) * s;
    kcards(c, KR_T_CYPRESS, 0, 0, 0, h * 0.4f, h, kr(c, 2) * PG_PI, 0.9f + 0.2f * kr(c, 3), ncards(c));
}
void kn_bush(KCtx *c)
{
    float s = sz(c), w = (2.2f + 1.4f * kr(c, 1)) * s;
    if (c->lod == 2) return;
    kcards(c, KR_BUSH, 0, 0, 0, w, w * 0.8f, kr(c, 2) * PG_PI, 1.0f, 2);
}
void kn_reeds(KCtx *c)
{
    float s = sz(c);
    if (c->lod == 2) return;
    for (int i = 0; i < 3; i++) kcards(c, KR_REED, (kr(c, 5 + i) - 0.5f) * 3.0f, (kr(c, 9 + i) - 0.5f) * 4.0f, 0, 2.4f * s, 2.2f * s, kr(c, 2 + i) * PG_PI, 1.0f, 1);
}
void kn_rock(KCtx *c)
{
    float s = sz(c), r = (1.1f + 1.2f * kr(c, 1)) * s;
    int n = c->lod == 0 ? 6 : 4;
    PG_V3 base = kp(c, 0, -0.3f, 0), top = kp(c, 0.2f * r, r * 1.2f, 0.1f * r);
    kprism_a(c, KR_ROCK, base, top, r * 1.3f, r * 0.55f, n, 0.95f, 1);
    if (c->lod == 0) kprism_a(c, KR_ROCK, kp(c, r * 1.4f, -0.3f, r * 0.6f), kp(c, r * 1.3f, r * 0.7f, r * 0.5f), r * 0.7f, r * 0.3f, 5, 0.85f, 1);
}
void kn_rockface(KCtx *c)
{
    float s = sz(c), w = 14.0f * s, h = (5.0f + 4.0f * kr(c, 1)) * s;
    kwall(c, KR_CLIFF, 0, w * 0.5f, 0, -w * 0.5f, -1.0f, h, 0, 0, 1.0f, 0);
    kwall(c, KR_CLIFF, 0, -w * 0.5f, h * 0.8f, -w * 0.25f, -1.0f, h * 0.7f, 0, 0, 0.8f, 0);
    kroof_flat(c, KR_ROCK, h * 0.4f, 0, h * 0.4f, w * 0.5f, h, 1.0f);
}

/* a small moored boat: hull as a tapered box with a cabin; sits on the water level o.y */
void kn_boat(KCtx *c)
{
    float s = sz(c), L = 7.0f * s, W = 2.4f * s;
    float hl = L * 0.5f, hw = W * 0.5f;
    int hull = KR_CARBODY;
    PG_V3 hint;
    kwall(c, hull, 0, hl, 0, -hl, -0.3f, 0.9f * s, 0, 0, 1.0f, 0);
    kwall(c, hull, W, -hl, W, hl, -0.3f, 0.9f * s, 0, 0, 0.9f, 0);
    kroof_flat(c, KR_PLANK, W * 0.5f, 0, hw, hl * 0.9f, 0.9f * s, 1.0f);
    PG_V3 bow = kp(c, W * 0.5f, 0.9f * s, hl + 1.4f * s);
    PG_V3 a = kp(c, 0, 0.9f * s, hl), b = kp(c, W, 0.9f * s, hl);
    float uv[6] = { 0.1f, 0.9f, 0.9f, 0.9f, 0.5f, 0.1f };
    hint = pg_v3(0, 1, 0);
    br_mb_tri(kmb(c, KR_PLANK), a, b, bow, uv, kcol(c, 1.0f), &hint, 1);
    if (c->lod <= 1) {
        kbox(c, KR_FAC2, KR_ROOF_FLAT, W * 0.5f, -0.5f * s, hw * 0.7f, 1.2f * s, 0.9f * s, 2.0f * s, 4, 4, 1.0f, 1 | 2 | 4 | 8 | 16);
        kprismv(c, KR_POLE, W * 0.5f, 0.6f * s, 2.0f * s, 4.8f * s, 0.05f, 0.04f, 3, 1.0f, 0);
    }
}
void kn_pier(KCtx *c)
{
    float L = c->p0 > 4.0f ? c->p0 : 22.0f;
    int posts = (int)(L / 4.0f);
    kbox(c, KR_PLANK, KR_PLANK, L * 0.5f, 0, L * 0.5f, 1.4f, 0.0f, 0.3f, 3, 3, 1.0f, 1 | 2 | 4 | 8 | 16);
    for (int i = 0; i <= posts && c->lod <= 1; i++)
        for (int k = 0; k < 2; k++) kprismv(c, KR_BARK, (float)i * 4.0f + 0.4f, (k ? 1.2f : -1.2f), -1.8f, 0.9f, 0.16f, 0.14f, 4, 0.9f, 0);
    if (c->lod == 0) for (int i = 0; i < 3; i++) kprismv(c, KR_POLE, L * (0.2f + 0.3f * (float)i), 1.2f, 0.3f, 4.0f, 0.06f, 0.05f, 3, 1.0f, 0);
}
void kn_buoy(KCtx *c)
{
    float s = sz(c);
    kprismv(c, KR_HAZARD, 0, 0, -0.2f, 0.7f * s, 0.5f * s, 0.35f * s, 6, 1.0f, 0);
    kprismv(c, KR_POLE, 0, 0, 0.7f * s, 2.0f * s, 0.06f, 0.05f, 3, 1.0f, 0);
}
void kn_umbrellas(KCtx *c)
{
    int n = c->lod == 0 ? 3 : 2;
    for (int i = 0; i < n; i++) {
        float z = ((float)i - 0.5f * (float)(n - 1)) * 4.0f;
        kprismv(c, KR_POLE, 0, z, 0, 2.4f, 0.04f, 0.04f, 3, 1.0f, 0);
        kprismv(c, KR_AWN0 + ((c->var + i) & 3), 0, z, 2.2f, 2.7f, 1.7f, 0.1f, c->lod == 0 ? 8 : 5, 1.0f, 0);
        if (c->lod == 0) kprismv(c, KR_PLANK, 0, z, 0.72f, 0.78f, 0.55f, 0.55f, 6, 1.0f, 1);
    }
}

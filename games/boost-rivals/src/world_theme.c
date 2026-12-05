/* world_theme.c - the six looks (time of day, sky, fog, light) and the baked lamp pools.
 *
 * The world is lit by the pg3d key/ambient light of the theme PLUS a baked brightness in the vertex colours: base away from the
 * lamps, rising to the lamp colour inside each pool of light.  That is what makes the roadside lights read at night without
 * any per-frame work. */
#include "world.h"

static WTheme TH;
static int th_index = -1;
static uint8_t lamp_on[1024];
static int nlamps;
static float lamp_sp;

static PG_Color hx(uint32_t c) { return pg_rgb((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c); }

const WTheme *w_theme(void) { return &TH; }

void w_theme_set(int index)
{
    WTheme t;
    memset(&t, 0, sizeof t);
    t.tun_key = hx(0x463E30); t.tun_up = hx(0x967D5A); t.tun_dn = hx(0x6E5A3E); t.tun_fog = hx(0x281E14);
    t.floor_tint = hx(0xFFFFFF);
    switch (index) {
    default:
    case 0:   /* coast A: golden sunset over the sea, lamps coming on */
        t.sky_zen = hx(0x2A4E8E); t.sky_mid = hx(0xD0866E); t.sky_hor = hx(0xF8B676);
        t.fog = hx(0xE2A87C); t.fog0 = 140; t.fog1 = 470;
        t.key_dir = pg_v3_norm(pg_v3(-0.80f, 0.24f, 0.50f)); t.key = hx(0xFFBE86); t.amb_up = hx(0x8C9CC8); t.amb_dn = hx(0x705A50);
        t.base = 0.80f; t.base_tint = hx(0xFFEBD7); t.lamp_col = hx(0xFFC882); t.lamp_mode = 1; t.lamp_sp = 48;
        t.stars = 0; t.orb_dir = t.key_dir; t.orb_col = hx(0xFFEEC2); t.orb_glow = hx(0xFFAA64); t.orb_size = 380;
        t.backdrop = 0; t.ridge_tint = hx(0x7A5A74); t.ridge_h = 90;
        break;
    case 1:   /* coast B: moonlit night, lamps on */
        t.sky_zen = hx(0x040818); t.sky_mid = hx(0x0E1F46); t.sky_hor = hx(0x2E4270);
        t.fog = hx(0x1A2848); t.fog0 = 120; t.fog1 = 440;
        t.key_dir = pg_v3_norm(pg_v3(0.45f, 0.55f, -0.70f)); t.key = hx(0x6078B8); t.amb_up = hx(0x46589A); t.amb_dn = hx(0x283050);
        t.base = 0.38f; t.base_tint = hx(0xB4C6FF); t.lamp_col = hx(0xFFCD82); t.lamp_mode = 1; t.lamp_sp = 40;
        t.stars = 1; t.orb_dir = t.key_dir; t.orb_col = hx(0xEAF0FF); t.orb_glow = hx(0x96B4EC); t.orb_size = 110;
        t.backdrop = 0; t.ridge_tint = hx(0x1C2644); t.ridge_h = 80;
        break;
    case 2:   /* city A: night, magenta haze, neon */
        t.sky_zen = hx(0x080620); t.sky_mid = hx(0x2A1650); t.sky_hor = hx(0x703070);
        t.fog = hx(0x3E2054); t.fog0 = 110; t.fog1 = 420;
        t.key_dir = pg_v3_norm(pg_v3(0.30f, 0.60f, 0.60f)); t.key = hx(0x6C6CB4); t.amb_up = hx(0x6E5CB0); t.amb_dn = hx(0x3C2C58);
        t.base = 0.44f; t.base_tint = hx(0xDACCF4); t.lamp_col = hx(0xFFBE78); t.lamp_mode = 1; t.lamp_sp = 32;
        t.stars = 1; t.orb_size = 0;
        t.backdrop = 1; t.ridge_tint = hx(0xA070C0); t.ridge_h = 150;
        break;
    case 3:   /* city B: violet dusk over the harbour */
        t.sky_zen = hx(0x1A2264); t.sky_mid = hx(0x7C4C8C); t.sky_hor = hx(0xF48E6C);
        t.fog = hx(0xB46C7C); t.fog0 = 130; t.fog1 = 450;
        t.key_dir = pg_v3_norm(pg_v3(-0.70f, 0.25f, -0.55f)); t.key = hx(0xFFA078); t.amb_up = hx(0x7A6CAA); t.amb_dn = hx(0x584048);
        t.base = 0.55f; t.base_tint = hx(0xFFD8D0); t.lamp_col = hx(0xFFC080); t.lamp_mode = 1; t.lamp_sp = 36;
        t.stars = 0; t.orb_dir = t.key_dir; t.orb_col = hx(0xFFC890); t.orb_glow = hx(0xFF8A5A); t.orb_size = 300;
        t.backdrop = 1; t.ridge_tint = hx(0x8A5A7C); t.ridge_h = 130;
        break;
    case 4:   /* mountain A: blue hour, snow, a few stars */
        t.sky_zen = hx(0x0C1E50); t.sky_mid = hx(0x4C6CA4); t.sky_hor = hx(0xEAAA94);
        t.fog = hx(0x9AA2BC); t.fog0 = 140; t.fog1 = 480;
        t.key_dir = pg_v3_norm(pg_v3(-0.60f, 0.30f, 0.60f)); t.key = hx(0xC8A89C); t.amb_up = hx(0x7890C0); t.amb_dn = hx(0x505262);
        t.base = 0.58f; t.base_tint = hx(0xE6EBFF); t.lamp_col = hx(0xFFD290); t.lamp_mode = 2; t.lamp_sp = 36;
        t.stars = 0; t.orb_dir = pg_v3_norm(pg_v3(0.5f, 0.5f, -0.7f)); t.orb_col = hx(0xF0F4FF); t.orb_glow = hx(0xA0B8E8); t.orb_size = 90;
        t.backdrop = 2; t.ridge_tint = hx(0x7A88B0); t.ridge_h = 300;
        break;
    case 5:   /* mountain B: orange sunset behind the ranges */
        t.sky_zen = hx(0x1C3070); t.sky_mid = hx(0xC4667C); t.sky_hor = hx(0xFFB460);
        t.fog = hx(0xD49474); t.fog0 = 140; t.fog1 = 470;
        t.key_dir = pg_v3_norm(pg_v3(0.70f, 0.22f, -0.50f)); t.key = hx(0xFFAA66); t.amb_up = hx(0x8C82AA); t.amb_dn = hx(0x645046);
        t.base = 0.66f; t.base_tint = hx(0xFFE2CE); t.lamp_col = hx(0xFFC882); t.lamp_mode = 2; t.lamp_sp = 36;
        t.stars = 0; t.orb_dir = t.key_dir; t.orb_col = hx(0xFFE2B0); t.orb_glow = hx(0xFF9A50); t.orb_size = 360;
        t.backdrop = 2; t.ridge_tint = hx(0x8A5A6E); t.ridge_h = 280;
        break;
    }
    TH = t;
    th_index = index;
}

void w_theme_use(const WTheme *t)
{
    TH = *t;
    th_index = -1000;
    if (TH.tun_key.a == 0 && TH.tun_key.r == 0 && TH.tun_key.g == 0 && TH.tun_key.b == 0) {      /* tunnel light defaults when the location leaves them out */
        TH.tun_key = hx(0x463E30); TH.tun_up = hx(0x967D5A); TH.tun_dn = hx(0x6E5A3E); TH.tun_fog = hx(0x281E14);
    }
    if (TH.floor_tint.r == 0 && TH.floor_tint.g == 0 && TH.floor_tint.b == 0) TH.floor_tint = hx(0xFFFFFF);
}

/* ---------------------------------------------------------------- lamp table */
void w_world_prepare(void)
{
    float L = br_track_length();
    float sp0 = TH.lamp_sp > 8 ? TH.lamp_sp : 40.0f;
    nlamps = (int)floorf(L / sp0 + 0.5f);
    if (nlamps > (int)sizeof lamp_on) nlamps = (int)sizeof lamp_on;
    if (nlamps < 1) nlamps = 1;
    lamp_sp = L / (float)nlamps;
    for (int k = 0; k < nlamps; k++) {
        BR_TrackPoint p; br_track_at(w_lamp_s(k), &p);
        int on = 0;
        if (TH.lamp_mode == 1) on = !(p.flags & (BR_TF_TUNNEL | BR_TF_UNDERPASS));
        else if (TH.lamp_mode == 2) on = (p.flags & (BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS | BR_TF_VIADUCT)) != 0;
        lamp_on[k] = (uint8_t)on;
    }
}
int   w_lamp_count(void) { return nlamps; }
float w_lamp_s(int k) { return ((float)k + 0.5f) * lamp_sp; }
int   w_lamp_on(int k) { k = ((k % nlamps) + nlamps) % nlamps; return lamp_on[k]; }

float w_pool(float s, float d)
{
    if (TH.lamp_mode == 0 || nlamps < 1) return 0.0f;
    int k0 = (int)floorf(s / lamp_sp - 0.5f);
    float sum = 0;
    for (int k = k0 - 1; k <= k0 + 2; k++) {
        if (!w_lamp_on(k)) continue;
        float ds = br_track_delta(s, w_lamp_s(((k % nlamps) + nlamps) % nlamps));
        for (int sd = -1; sd <= 1; sd += 2) {
            float dd = d - (float)sd * 8.0f;
            float x = (ds * ds + dd * dd + 30.0f) / 130.0f;
            sum += 1.0f / ((1.0f + x) * (1.0f + x));
        }
    }
    sum *= 1.4f;
    return sum > 1.0f ? 1.0f : sum;
}

PG_Color w_shade(float s, float d, float mul)
{
    float p = w_pool(s, d), b = TH.base;
    float r = ((float)TH.base_tint.r * b + (float)TH.lamp_col.r * p * (1.0f - b) * 1.0f) * mul;
    float g = ((float)TH.base_tint.g * b + (float)TH.lamp_col.g * p * (1.0f - b)) * mul;
    float bl = ((float)TH.base_tint.b * b + (float)TH.lamp_col.b * p * (1.0f - b)) * mul;
    /* the pool also lifts the overall level: a lit patch is brighter than the unlit world even where the tints agree */
    float lift = 1.0f + 0.55f * p;
    r *= lift; g *= lift; bl *= lift;
    return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(bl > 255 ? 255 : bl));
}

/* paint: lit by the theme level and the lamp pools but not dyed by the theme tint (near-neutral, slightly warm white) */
PG_Color w_shade_paint(float s, float d, float mul)
{
    float p = w_pool(s, d), b = TH.base;
    float tr = (float)TH.base_tint.r * 0.2f + 255.0f * 0.8f, tg = (float)TH.base_tint.g * 0.2f + 244.0f * 0.8f, tb = (float)TH.base_tint.b * 0.2f + 226.0f * 0.8f;
    float lift = (1.0f + 0.18f * p) * mul;
    float r = (tr * b + (float)TH.lamp_col.r * p * (1.0f - b)) * lift;
    float g = (tg * b + (float)TH.lamp_col.g * p * (1.0f - b)) * lift;
    float bl = (tb * b + (float)TH.lamp_col.b * p * (1.0f - b)) * lift;
    return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(bl > 255 ? 255 : bl));
}

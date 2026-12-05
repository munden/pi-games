/* art_priv.h - shared between the vehicle painters (art_tex.c, art_dmg.c) */
#ifndef ART_PRIV_H
#define ART_PRIV_H
#include "art.h"

typedef struct {
    const VDef *d; const VMesh *m; const APaint *p;
    float Lz, zc, zrf, zrr, zbt, zd0, zd1;
    float tx[5], ty[5], tz[5];                  /* world size of one texel per island */
    uint32_t body, stripe, accent, roof, floorc;
} PC;

uint32_t art_rgb(uint32_t c);
uint32_t art_shade(uint32_t c, float k);
uint32_t art_mix(uint32_t a, uint32_t b, float t);
float    art_hf(uint32_t x);
uint32_t art_car_col(const PC *c, const ATexel *t, int kind);
uint32_t art_util_col(const PC *c, const ATexel *t, int kind);
#endif

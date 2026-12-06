/* core.h - private glue between the files of the Midway core (main, ball, art, fx, prize).
 * Booth files never include this: they only see midway.h. Everything here is prefixed mwi_. */
#ifndef MW_CORE_H
#define MW_CORE_H

#include "midway.h"

#define MWI_MAX_BOOTHS 32

/* ---- the camera (main.c): the eye the child sees from, and a ray through a canvas pixel, both in WORLD space */
#define MWI_FOV      50.0f
void mwi_cam_ray(float sx, float sy, PG_V3 *ro, PG_V3 *rd);

/* ---- small mesh builder shared by art.c and prize.c: fills caller-owned scratch, then copies into an exact mesh */
typedef struct MwiMB {
    PG_Vertex *v; uint16_t *i;
    int nv, ni, capv, capi;
} MwiMB;
void     mwi_mb_begin(MwiMB *b, PG_Vertex *vbuf, int capv, uint16_t *ibuf, int capi);
int      mwi_mb_vert(MwiMB *b, PG_V3 p, PG_V3 n, float u, float v, PG_Color c);
void     mwi_mb_tri(MwiMB *b, int a, int c, int d);                 /* winding fixed up to agree with the vertex normals */
PG_Mesh *mwi_mb_finish(MwiMB *b);

/* ---- art.c */
void  mwi_art_init(void);
void  mwi_art_shutdown(void);
void  mwi_art_theme(int idx, const MwTheme *th);       /* bake one booth's shell */
void  mwi_set_offset(float world_x);                    /* the booth that the mw_* wrappers draw for */
float mwi_offset(void);
void  mwi_set_eye(PG_V3 eye_world);
PG_V3 mwi_eye_booth(void);                              /* the eye in the space of the current booth */
void  mwi_look(void);                                   /* light, fog, sky for this frame */
void  mwi_backdrop(const PG_Camera *cam, float t);      /* sky, ground, ferris wheel, tents ... (PG3D_BG) */
void  mwi_shell(int idx, bool detailed, float t);       /* counter, posts, awning, walls, floor of booth idx at the current offset */
void  mwi_sign(PG_V3 pos, PG_V3 cam_right, PG_V3 cam_up, float yaw, float roll, float scale, bool right);
PG_Tex mwi_tex_ring(void);
PG_Tex mwi_tex_flat(void);                              /* white for vertex-coloured geometry */
PG_Mesh *mwi_ball_lo(void);                             /* 10x7 ball for distant balls */
void  mwi_ghost_ball(PG_V3 p, float r, PG_Color tint);                 /* translucent ball for the idle cue */

/* ---- ball.c */
void mwi_balls_clear(void);
void mwi_balls_throw(PG_V3 ro_booth, PG_V3 rd, const MwBooth *booth);   /* a touch DOWN: solve and launch */
void mwi_balls_step(const MwBooth *active);                             /* one 60 Hz tick (4 substeps inside) */
void mwi_balls_draw(const MwBooth *active);
/* ballistic arc from p0 to target; returns velocity and time of flight */
void mwi_arc(PG_V3 p0, PG_V3 target, PG_V3 *v, float *T);
PG_V3 mwi_arc_at(PG_V3 p0, PG_V3 v, float t);
PG_V3 mwi_shell_target(PG_V3 ro, PG_V3 rd);                              /* where a ray lands on the shell */

/* ---- fx.c */
void mwi_fx_init(void);
void mwi_fx_clear(void);
void mwi_fx_update(void);
void mwi_fx_draw(void);
void mwi_snd_ball(float speed, int surface);        /* 0 floor/wall wood, 1 counter, 2 ceiling canvas */
void mwi_snd_whoosh(void);
void mwi_snd_after(int ticks, int kind, int step, float vol);   /* kind 0 chime, 1 sparkle, 2 soft thump, 3 bell */

/* ---- prize.c */
void mwi_prize_init(void);
void mwi_prize_shutdown(void);
void mwi_prize_clear(void);                         /* a walk begins: flying prizes land at once */
void mwi_prize_update(void);
void mwi_prize_draw_row(void);                      /* rail + hanging prizes, in the space of the booth being drawn */
void mwi_prize_draw_flying(void);                   /* the prize of the ceremony, in the space of the booth the child stands at */

#endif

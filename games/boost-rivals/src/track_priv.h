/* track_priv.h - internals shared by the track engine files (track.c, track_build.c, track_query.c, track_junc.c, track_dev.c).
 * Not part of the contract: the public API is the T8 block of br.h. */
#ifndef TRACK_PRIV_H
#define TRACK_PRIV_H

#include "world.h"

#define TS_MAX      8                 /* strands: spine + branches + cross streets */
#define STRIDE      32768.0f          /* extended s of strand k starts at k * STRIDE (the spine is 0..L, L < STRIDE) */
#define TK_MAIN     0
#define TK_BRANCH   1
#define TK_CROSS    2

/* per-sample flags beyond BR_TF_* (kept in Smp.xf) */
enum { XF_OPEN_L = 1, XF_OPEN_R = 2,        /* barrier / kerb removed on that side (fork and merge zones, junction openings) */
       XF_JUNC = 4,                          /* inside a junction box (no lane marks, no decals)                              */
       XF_GORE_L = 8, XF_GORE_R = 16,        /* paved gore wedge beside this road                                             */
       XF_CROSSWALK = 32, XF_STOP = 64,      /* markings placed by the junction builder                                       */
       XF_TAPER_L = 128, XF_TAPER_R = 256,   /* a lane is appearing / vanishing on that side                                  */
       XF_WORKS = 512,                       /* lane closed by roadworks                                                      */
       XF_UNDER = 1024,                      /* another road passes over this one                                             */
       XF_OVER = 2048 };

typedef struct {
    float x, y, z;                /* centre (reference) line, y = surface at d = 0                                  */
    float tx, tz;                 /* unit plan tangent                                                              */
    float curv, slope, bank;
    uint32_t flags;               /* BR_TF_*                                                                        */
    uint32_t xf;                  /* XF_*                                                                           */
    uint8_t sl, sr;               /* BR_SIDE_*                                                                      */
    uint8_t prof;                 /* profile index this sample is mostly in (discrete attributes)                    */
    uint8_t kit;                  /* KIT_* scenery kit                                                               */
    uint8_t med, ed_l, ed_r;      /* MED_*, EDGE_* (resolved: never EDGE_AUTO)                                       */
    int8_t  dl, dr;               /* direction of the left / right lanes relative to the route                       */
    uint16_t pf;                  /* PF_* flags                                                                     */
    float   nl, nr;               /* fractional lane counts left / right of the median                               */
    float   lw;                   /* lane width                                                                      */
    float   mh;                   /* median half width                                                               */
    float   pkl, pkr;             /* parking lane widths (outside the lanes)                                         */
    float   el, er;               /* drivable (asphalt) edges: el < 0 < er unless one-way                            */
    float   wl, wr;               /* distance from d = 0 to the barrier / wall inner face, both positive            */
} Smp;

typedef struct {
    int   kind;                   /* TK_*                                                                           */
    int   n;                      /* samples = nseg * 24 (an open strand has one more sample at index n)             */
    int   closed;
    float ds;                     /* metres per sample                                                               */
    float base;                   /* extended s of sample 0 = strand * STRIDE                                        */
    int   seg0, nseg;             /* dense segment index range                                                       */
    Smp  *S;
    /* branches: where they hang off the spine (spine s) and how s maps to progress */
    float pa, pb;                 /* progress at the start and at the end of the strand                              */
    int   open_traffic, closed_race;
    int   junction;               /* cross street: junction index                                                    */
    int   def;                    /* index into the def's branch / junction table                                    */
    float side;                   /* branch side in the forward definition (+1 right)                                */
} TStrand;

typedef struct {
    int   strand;                 /* cross strand index                                                              */
    float s;                      /* spine s of the centre                                                           */
    float angle, half_len, cycle, cross_green;
    float cs0;                    /* cross strand local s of the crossing point                                      */
    float foot_l, foot_r;         /* cross strand local offsets (from cs0) bounding the route's asphalt              */
    float spine_half;             /* distance along the spine covered by the cross street's width                    */
    int   prof;
    PG_V3 pos;
} TJunc;

extern TStrand ST[TS_MAX];
extern int NST;
extern const WTrackDef *TD;           /* the loaded definition                                                      */
extern int T_reverse;
extern int NSEGS;                     /* dense segment count over all strands                                       */
extern int *SEG_STR, *SEG_K0;         /* dense segment -> strand, first sample index                                 */
extern TJunc JN[4];
extern int NJN;
extern WProfile *PROFS; extern int NPROF;       /* resolved profiles (defaults filled)                                */

typedef struct { int flag; float s0, s1; } Feat;
extern Feat feats[64];
extern int nfeats;
extern BR_TrackRules rules;
typedef struct { float s0, s1; int kind; } OvT;
extern OvT OVT[48];
extern int NOV;
extern float g_start_s, g_finish_s;

/* sample access (raw, strand-local) */
static inline int strand_of(float s) { int k = (int)(s / STRIDE); if (s < 0.0f) k = 0; return k >= NST ? NST - 1 : k; }
const TStrand *trk_strand(int i);
void  trk_samples_at(const TStrand *st, float local, const Smp **a, const Smp **b, float *f);
void  trk_point(const TStrand *st, float local, BR_TrackPoint *out);
float trk_local(float s, int *strand_out);           /* extended -> (strand, local), clamped to the strand           */
float trk_norm(float s);                              /* normalise within the strand                                  */
float trk_progress(float s);
PG_V3 trk_world(const TStrand *st, float local, float d);

/* build (track_build.c) */
void  trk_build_all(const WTrackDef *def, int reverse, int route);
void  trk_free_all(void);
void  trk_build_grid(void);

/* junction / branch helpers (track_junc.c) */
int   trk_in_junction(int strand, float local, float margin);   /* 1 if the strand sample is within the junction box (+margin) of any junction */
int   trk_junction_of_seg(int seg);                                 /* junction index whose box touches the dense segment or -1 */
void  trk_xing_pairs_build(void);
int   trk_xing_adjust(int n, int *seg, float *dist, float eye_y);   /* painter-order fix for over / under pairs */

/* meshes shared between track.c and world_road.c */
float trk_edge_default_sh(int edge);

/* the dev tools (track_dev.c) */
void  trk_dev_after_build(void);
void  trk_dev_render_map(SDL_Renderer *r);
int   trk_dev_map_active(void);

/* overhead structures (track_over.c), routing helpers (track_junc.c), loading */
void  trk_overhead_cell(BR_MB *mb, float s_a, float cell);
float trk_overhead_clearance(int i);
float trk_overhead_min(void);
int   trk_route_prefer(int k);
int   trk_strand_race_ok(int k);                                   /* spine, or an open right-way branch; never a cross street */
void  trk_route_prefer_clear(void);
float trk_route_off(void);
const WTrackDef *trk_def_of(int index);
void  trk_dev_loaded(void);

/* test / synthetic tracks (track_data.c) */
extern const WTrackDef W_TEST_TRACK;
void  trk_make_long(WTrackDef *out, float km);
const WTrackDef *trk_compose(const WLeg *legs, int n, float lead, float run);
const WTrackDef *trk_chain_test(void);
int  trk_cp_to_path(const WTrackDef *T, float s0, float s1, TCmd *out, int max);   /* legacy control polygon as turtle commands (link routes) */
int  trk_chain_leg(int l, float *route_s0, float *src_a, float *src_b);   /* where leg l of the last composed route lies */

int trk_fork_band(float s, int side, float *near_o, float *far_o);   /* the branch's band beside the spine (prop kit), 0 when no fork is beside s */

#endif

/* camera.c - the chase camera (T4).  Tuned to docs/plans/boost-rivals-reference.md section 3:
 *   - the car fills 25..30 % of the screen width, centred at about 66 % of the height, the horizon sits at 40..45 %;
 *   - its size does NOT change with speed: the field of view moves a couple of degrees at most (speed is sold by edge blur,
 *     streaks and flames: see br_camera_edge_blur / br_camera_streaks);
 *   - corners: the camera follows the direction of travel with a short lag, so the car slides 3..5 % off centre while it turns and
 *     is back in the middle about half a second after the bend (the body yaw shows in the picture because the camera follows the
 *     heading, not the nose);
 *   - look back is an instant cut, never a pan;
 *   - shake only comes from br_camera_shake() (contacts, landings), never from speed;
 *   - near plane 1.0 m (0.5 m lost triangles at the bottom corners of the software rasteriser).
 * crash.c takes the camera over for crash shots and rival cutaways through br_camera_override(): a pose that is valid for ONE
 * tick, optionally blended from the chase pose (the whip pan into and out of a rival wreck cutaway).
 */
#include "br.h"

/* ---------------------------------------------------------------- tuning table (all chase numbers live here) */
static const struct {
    float dist, height;          /* metres behind / above the car origin                                              */
    float fov, fov_speed, fov_boost;   /* degrees: base, extra at top speed, extra on boost (a few degrees at most)   */
    float aim_dist, aim_drop;    /* the look-at point: metres ahead of the car, metres below the eye                  */
    float follow_rate;           /* 1/s: how fast the camera yaw follows the heading (corner lag)                     */
    float slip_lead;             /* share of the slip angle the camera follows (0 = car shows full body yaw)           */
    float roll_per_g, roll_max;  /* camera lean with lateral g                                                         */
    float blur_start;            /* edge blur begins at this share of the boosted top speed (reference: ~100 of 160)  */
} CAM = { 5.35f, 1.80f, 60.0f, 1.6f, 1.4f, 12.0f, 1.10f, 9.0f, 0.0f, 0.012f, 0.035f, 0.60f };

static BR_View view;
static float cam_yaw, dist_s, h_s, fov_s, roll_s, boost_s, shake_amp, y_s, blur_v, streak_v, whip_v;
static int snapped, want_look;

/* override channel (crash.c) */
static struct { int active; PG_V3 eye, target; float fov, roll, blend; } ov;

const BR_View *br_view(void) { return &view; }
void br_camera_shake(float a) { if (a > shake_amp) shake_amp = a > 1.0f ? 1.0f : a; }
void br_camera_snap(void) { snapped = 0; }
void br_camera_look_back(int on) { want_look = on; }
float br_camera_edge_blur(void) { return blur_v; }
float br_camera_streaks(void) { return streak_v; }
float br_camera_whip(void) { return whip_v; }
void br_camera_override(PG_V3 eye, PG_V3 target, float fov_deg, float roll, float blend)
{
    ov.active = 1; ov.eye = eye; ov.target = target; ov.fov = fov_deg; ov.roll = roll;
    ov.blend = blend < 0 ? 0 : blend > 1 ? 1 : blend;
}

static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }
static float approach(float v, float t, float rate, float dt) { return v + (t - v) * (1.0f - expf(-rate * dt)); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

int br_camera_init(void)
{
    snapped = 0; ov.active = 0; blur_v = streak_v = whip_v = 0; shake_amp = 0;
    view.cam = pg3d_camera_2d();
    return 0;
}

void br_camera_update(void)
{
    BR_Car *p = br_player();
    float dt = PG_DT;                                  /* the camera runs in real time, slow motion must not slow its smoothing */
    const BR_Handling *hd = p->hd;
    float vtop = hd ? hd->top_speed : 70.0f, vtopb = vtop * (hd ? hd->boost_speed : 1.25f);
    float au = fabsf(p->speed);
    int wrecked = (p->flags & BR_CF_WRECKED) != 0;
    float speed01 = wrecked ? 0.0f : clampf(au / vtop, 0, 1);
    float boost01 = wrecked ? 0.0f : p->boost_fx;
    int look_back = want_look && !ov.active && !wrecked;

    float target_yaw = p->heading + CAM.slip_lead * p->slip;
    if (wrecked) target_yaw = cam_yaw;                  /* keep the chase pose where it was while the wreck tumbles */
    if (!snapped) { cam_yaw = p->heading; dist_s = CAM.dist; h_s = CAM.height; fov_s = CAM.fov; roll_s = 0; boost_s = 0; y_s = p->pos.y; snapped = 1; }
    cam_yaw += wrap_pi(target_yaw - cam_yaw) * (1.0f - expf(-CAM.follow_rate * dt));
    boost_s = approach(boost_s, boost01, 5.0f, dt);

    dist_s = approach(dist_s, CAM.dist + 0.10f * boost_s, 4.0f, dt);
    h_s = approach(h_s, CAM.height - 0.04f * smooth01(speed01), 4.0f, dt);
    if (!wrecked) y_s = approach(y_s, p->pos.y, p->flags & BR_CF_AIRBORNE ? 3.0f : 9.0f, dt);
    else y_s = approach(y_s, p->pos.y, 3.0f, dt);
    float fov_t = CAM.fov + CAM.fov_speed * smooth01(speed01) + CAM.fov_boost * boost_s;
    fov_s = approach(fov_s, fov_t, 4.0f, dt);
    float roll_t = clampf(p->lat_g * CAM.roll_per_g, -CAM.roll_max, CAM.roll_max);
    roll_s = approach(roll_s, wrecked ? 0.0f : roll_t, 5.0f, dt);

    float yaw_eff = cam_yaw + (look_back ? PG_PI : 0.0f);            /* instant cut, no pan */
    float aim_yaw = yaw_eff;

    /* shake: contacts and landings only (br_camera_shake); it decays by itself */
    float t = pg_time();
    float amp = 0.30f * shake_amp;
    float sx = (sinf(t * 37.0f) + 0.6f * sinf(t * 61.0f + 1.0f)) * amp, sy = (sinf(t * 43.0f + 2.0f) + 0.5f * sinf(t * 71.0f)) * amp, sz = sinf(t * 29.0f + 4.0f) * amp * 0.5f;
    shake_amp = approach(shake_amp, 0, 2.4f, dt);

    PG_V3 fwd = pg_v3(sinf(yaw_eff), 0, -cosf(yaw_eff));
    PG_V3 eye = pg_v3(p->pos.x - fwd.x * dist_s, y_s + h_s, p->pos.z - fwd.z * dist_s);
    PG_V3 aimf = pg_v3(sinf(aim_yaw), 0, -cosf(aim_yaw));
    PG_V3 target = pg_v3(p->pos.x + aimf.x * CAM.aim_dist, y_s + h_s - CAM.aim_drop, p->pos.z + aimf.z * CAM.aim_dist);
    {   /* the eye must not end up inside the road (the crest behind the car, a steep climb) or through a roof (a tunnel, a deck over the road) */
        float se = br_track_norm(p->s + (look_back ? dist_s : -dist_s));
        float ground = br_track_height(se, p->d), clr = 0;
        float lo = ground + 0.9f;
        if (eye.y < lo) eye.y = lo;
        if (br_track_overhead(se, &clr) && clr > 1.5f) { float hi = ground + clr - 0.6f; if (hi < lo) hi = lo; if (eye.y > hi) eye.y = hi; }
    }
    eye.x += sx; eye.y += sy; eye.z += sz;
    float ang, dd, hh;
    float fov_out = fov_s, rr = roll_s + sz * 0.01f;
    if (br_dev_camera(&ang, &dd, &hh)) {            /* developer orbit camera around the car for screenshots */
        float a = p->yaw + ang * PG_PI / 180.0f;
        eye = pg_v3(p->pos.x + sinf(a) * dd, p->pos.y + hh, p->pos.z - cosf(a) * dd);
        target = pg_v3(p->pos.x, p->pos.y + 0.6f, p->pos.z);
        fov_out = 45.0f; rr = 0;
    }

    /* crash shots: replace (blend = 1) or whip towards (0 < blend < 1) the override pose */
    whip_v = 0;
    if (ov.active) {
        float b = smooth01(ov.blend);
        eye = pg_v3_lerp(eye, ov.eye, b);
        target = pg_v3_lerp(target, ov.target, b);
        fov_out = fov_out + (ov.fov - fov_out) * b;
        rr = rr + (ov.roll - rr) * b;
        if (b > 0.0f && b < 1.0f) whip_v = sinf(b * PG_PI);              /* peaks in the middle of the whip */
        ov.active = 0;
        speed01 = 0; boost01 = 0;
        if (b >= 1.0f) { blur_v = approach(blur_v, 0, 20.0f, dt); streak_v = approach(streak_v, 0, 20.0f, dt); }
    }

    PG_V3 f = pg_v3_norm(pg_v3_sub(target, eye));
    PG_V3 right = pg_v3_norm(pg_v3_cross(f, pg_v3(0, 1, 0)));
    PG_V3 up0 = pg_v3_cross(right, f);
    PG_V3 up = pg_v3_add(pg_v3_scale(up0, cosf(rr)), pg_v3_scale(right, sinf(rr)));

    view.cam.eye = eye; view.cam.target = target; view.cam.up = up;
    view.cam.fov_deg = fov_out; view.cam.near = 1.0f; view.cam.far = 1200.0f;
    view.eye = eye; view.fwd = f; view.yaw = atan2f(f.x, -f.z); view.fov = fov_out; view.roll = rr;

    /* effect strengths: edge blur from ~60 % of the boosted top speed, more on boost; a whip pan smears the whole frame */
    float rel = clampf(au / vtopb, 0, 1.2f);
    float blur_t = (0.70f * smooth01((rel - CAM.blur_start) / 0.40f) + 0.30f * boost_s) * (wrecked ? 0.0f : 1.0f);
    float streak_t = (0.45f * smooth01((rel - 0.45f) / 0.45f) + 0.55f * boost_s) * (wrecked ? 0.0f : 1.0f);
    blur_v = clampf(approach(blur_v, blur_t, 6.0f, dt), 0, 1);
    streak_v = clampf(approach(streak_v, streak_t, 6.0f, dt), 0, 1);
    if (whip_v > 0) { blur_v = fmaxf(blur_v, whip_v); streak_v = fmaxf(streak_v, whip_v); speed01 = fmaxf(speed01, whip_v); boost01 = fmaxf(boost01, 0.8f * whip_v); }
    view.speed01 = clampf(speed01, 0, 1); view.boost01 = clampf(boost01 > 0 ? boost_s : 0, 0, 1);
    if (whip_v > 0) view.boost01 = clampf(boost01, 0, 1);
    view.look_back = look_back;
}
void br_camera_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_camera_shutdown(void) {}

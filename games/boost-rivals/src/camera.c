/* camera.c - the chase camera.  Low behind the car, it follows the direction of TRAVEL with a lag (so corners show the car
 * turning inside the frame and drifts show the body sliding), leans its aim into bends, widens the field of view with speed and
 * boost, pulls back on boost, rolls a little with lateral g, shakes subtly at top speed and flips around on X (look back).
 */
#include "br.h"

static BR_View view;
static float cam_yaw, dist_s, h_s, fov_s, roll_s, look_s, boost_s, shake_amp, y_s;
static int snapped, want_look;

const BR_View *br_view(void) { return &view; }
void br_camera_shake(float a) { if (a > shake_amp) shake_amp = a > 1.0f ? 1.0f : a; }
void br_camera_snap(void) { snapped = 0; }
void br_camera_look_back(int on) { want_look = on; }

static float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }
static float approach(float v, float t, float rate, float dt) { return v + (t - v) * (1.0f - expf(-rate * dt)); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

int br_camera_init(void)
{
    snapped = 0;
    view.cam = pg3d_camera_2d();
    return 0;
}

void br_camera_update(void)
{
    const BR_Game *g = br_game();
    BR_Car *p = br_player();
    float dt = PG_DT;
    if (g->mode == BR_MODE_PAUSED) { /* hold the picture */ }
    float au = fabsf(p->speed);
    float speed01 = clampf(au / (BR_VTOP * 1.0f), 0, 1.25f);
    float boost01 = p->boost_fx;
    int look_back = want_look;

    float target_yaw = p->heading + 0.25f * p->slip;
    if (!snapped) { cam_yaw = target_yaw; dist_s = 5.3f; h_s = 1.45f; fov_s = 60.0f; roll_s = 0; look_s = 0; boost_s = 0; y_s = p->pos.y; snapped = 1; }
    float rate = 6.5f + 3.0f * (1.0f - smooth01(speed01));
    cam_yaw += wrap_pi(target_yaw - cam_yaw) * (1.0f - expf(-rate * dt));
    boost_s = approach(boost_s, boost01, 5.0f, dt);
    look_s = approach(look_s, look_back ? 1.0f : 0.0f, 12.0f, dt);

    float dist_t = 5.3f + 0.7f * boost_s + 0.3f * smooth01(speed01);
    float h_t = 1.45f - 0.10f * smooth01(speed01) - 0.15f * boost_s;
    dist_s = approach(dist_s, dist_t, 4.0f, dt);
    h_s = approach(h_s, h_t, 4.0f, dt);
    y_s = approach(y_s, p->pos.y, p->flags & BR_CF_AIRBORNE ? 3.0f : 9.0f, dt);
    float fov_t = 60.0f + 14.0f * powf(clampf(speed01, 0, 1), 1.2f) + 6.0f * boost_s;
    fov_s = approach(fov_s, fov_t, 4.0f, dt);
    float roll_t = clampf(p->lat_g * 0.016f, -0.045f, 0.045f);
    roll_s = approach(roll_s, roll_t, 5.0f, dt);

    float yaw_eff = cam_yaw + PG_PI * smooth01(look_s);
    float lead = clampf(p->yaw_rate * 0.16f, -0.20f, 0.20f) * (1.0f - look_s);
    float aim_yaw = yaw_eff + lead;

    /* shake: fast, small, never a flash.  Impacts (shake_amp) decay by themselves. */
    float t = pg_time();
    float amp = 0.022f * smooth01((speed01 - 0.70f) / 0.30f) + 0.030f * boost_s + 0.30f * shake_amp;
    float sx = (sinf(t * 37.0f) + 0.6f * sinf(t * 61.0f + 1.0f)) * amp, sy = (sinf(t * 43.0f + 2.0f) + 0.5f * sinf(t * 71.0f)) * amp, sz = sinf(t * 29.0f + 4.0f) * amp * 0.5f;
    shake_amp = approach(shake_amp, 0, 2.4f, dt);

    PG_V3 fwd = pg_v3(sinf(yaw_eff), 0, -cosf(yaw_eff));
    PG_V3 eye = pg_v3(p->pos.x - fwd.x * dist_s, y_s + h_s, p->pos.z - fwd.z * dist_s);
    PG_V3 aimf = pg_v3(sinf(aim_yaw), 0, -cosf(aim_yaw));
    PG_V3 target = pg_v3(p->pos.x + aimf.x * 12.0f, y_s + h_s - 0.84f, p->pos.z + aimf.z * 12.0f);
    eye.x += sx; eye.y += sy; eye.z += sz;
    float ang, dd, hh;
    if (br_dev_camera(&ang, &dd, &hh)) {            /* developer orbit camera around the car for screenshots */
        float a = p->yaw + ang * PG_PI / 180.0f;
        eye = pg_v3(p->pos.x + sinf(a) * dd, p->pos.y + hh, p->pos.z - cosf(a) * dd);
        target = pg_v3(p->pos.x, p->pos.y + 0.6f, p->pos.z);
        fov_s = 45.0f; roll_s = 0;
    }
    float rr = roll_s + sz * 0.01f;
    PG_V3 f = pg_v3_norm(pg_v3_sub(target, eye));
    PG_V3 right = pg_v3_norm(pg_v3_cross(f, pg_v3(0, 1, 0)));
    PG_V3 up0 = pg_v3_cross(right, f);
    PG_V3 up = pg_v3_add(pg_v3_scale(up0, cosf(rr)), pg_v3_scale(right, sinf(rr)));

    view.cam.eye = eye; view.cam.target = target; view.cam.up = up;
    view.cam.fov_deg = fov_s; view.cam.near = 1.0f;       /* 0.5 m lost triangles at the bottom corners in the software rasteriser (huge clipped coordinates) */ view.cam.far = 1200.0f;
    view.eye = eye; view.fwd = f; view.yaw = atan2f(f.x, -f.z); view.fov = fov_s; view.roll = rr;
    view.speed01 = clampf(speed01, 0, 1); view.boost01 = boost_s; view.look_back = look_s > 0.5f;
}
void br_camera_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_camera_shutdown(void) {}

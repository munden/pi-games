/* world_dev.c - developer sweep of a location (never active without its env var, no allocation, nothing written to disk).
 *   BR_SWEEP=<step m>   teleports the player car along the lap every 4 frames and logs one line per stop:
 *                       s, triangles drawn, smoothed cpu ms.  Ends with the max/avg.  Combine with BR_AUTO=1 BR_TRAFFIC=0 for the world alone.
 *   For single screenshots use BR_START=<s> (see README "Dev screenshots"). */
#include "br.h"
#include "loc.h"

#include <stdlib.h>
#include <sys/resource.h>

void w_dev_frame(void)
{
    static int step_m = -1, frame, stop, tmax, tsum, n;
    if (step_m < 0) { const char *e = getenv("BR_SWEEP"); step_m = e ? atoi(e) : 0; if (e && step_m < 20) step_m = 100; }
    if (step_m <= 0) return;
    float L = br_track_length();
    frame++;
    if (frame % 4 == 1) {
        BR_Car *p = br_player();
        float s = (float)stop * (float)step_m;
        if (s >= L) {
            if (n) pg_log("sweep done: %d stops, tris max %d avg %d", n, tmax, tsum / n);
            step_m = 0;
            return;
        }
        br_car_place(p, s, br_lane_centre(1), 30.0f, 1);
        br_camera_snap();
        stop++;
    } else if (frame % 4 == 0 && stop > 0) {
        int t = pg3d_last_tris();
        pg_log("sweep s=%5.0f tris=%d cpu=%.2fms", (double)((stop - 1) * step_m), t, (double)pg_frame_ms());
        if (t > tmax) tmax = t;
        tsum += t; n++;
    }
}

/* BR_TRACKSWAP=n cycles the layouts every n frames; this logs the peak resident set and the atlas level after every load */
void w_dev_loaded(const char *id)
{
    if (!getenv("BR_TRACKSWAP")) return;
    struct rusage ru;
    long kb = getrusage(RUSAGE_SELF, &ru) == 0 ? ru.ru_maxrss : -1;
    pg_log("load cycle: %s, peak RSS %ld KB, atlas used %d, painted-by-kit %d texels", id, kb, pg3d_atlas_used(), lt_texels());
}

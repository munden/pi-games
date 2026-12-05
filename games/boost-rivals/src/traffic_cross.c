/* traffic_cross.c - the boundary for cross traffic at junctions.  The track engine has no junctions yet (br_track_rules()->junction_free is
 * always 1), so nothing spawns and nothing moves here.  When junctions exist, this file will:
 *   traffic_cross_spawn(s_player)  place a vehicle on a crossing road a safe distance before a junction the racers are approaching
 *   traffic_cross_step(c, dt)      drive a vehicle that is on a crossing road (its own path, not lane coordinates)
 * and the racers' planner will see them as ordinary obstacles through ai_gather (a car whose lane is not on the main carriageway is a
 * crossing obstacle with a time window).  Keeping the calls in place now means traffic.c does not change when they arrive. */
#include "ai_priv.h"

int traffic_cross_spawn(float s_player)
{
    (void)s_player;
    if (br_track_rules()->junction_free) return -1;
    return -1;
}

void traffic_cross_step(BR_Car *c, float dt)
{
    (void)c; (void)dt;
}

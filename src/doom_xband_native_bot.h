#pragma once
#include "doom_xband_command.h"
#include "doom_xband_level.h"
#include "doom_xband_navigation.h"
typedef struct DoomXbandNativeBot {
    uint32_t seed;
    unsigned ticks,memory,stuck,avoid,goal,visible,fired;
    unsigned enemy_target,following_ticks,target_scan;
    unsigned weapon_goal,weapon_skip,weapon_retry,weapon_ticks,weapon_seeking_ticks;
    unsigned use_line,use_retry,use_count;
    int escort_x,escort_y,escort_anchor_x,escort_anchor_y;
    unsigned escort_valid,escort_ticks,yield_ticks;
    int scout_x,scout_y;
    unsigned scout_remaining,scout_ticks,hazard_stops,hazard_streak,abandoned_goals;
    int seen_x,seen_y,last_x,last_y,moving;
    DoomXbandNavigation navigation;
    DoomXbandWaypoint waypoint;
    uint32_t navigation_identity;
    unsigned navigation_ready,route_valid,route_destination,routed_ticks;
    int route_goal_x,route_goal_y;
    uint64_t visited_goals;
} DoomXbandNativeBot;
void DoomXbandNativeBotReset(DoomXbandNativeBot *,uint32_t seed);
/* Offline input generation only. Reads the completed native world and uses
 * native portal sight; never moves objects or changes authoritative RAM. */
int DoomXbandNativeBotThink(DoomXbandNativeBot *,const struct SuperFx *,
    const DoomXbandEngineState *,const DoomXbandLevel *,const DoomXbandPickups *,unsigned actor,DoomXbandCommand *);

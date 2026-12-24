#pragma once
#include "doom_xband_navigation.h"
/* Static wall-clearance grid plus current native sector heights. Produces
 * steering targets only; all movement/collision stays in the native engine. */
int DoomXbandGridNext(const struct SuperFx *,const DoomXbandNavigation *,
    int x,int y,int goal_x,int goal_y,DoomXbandWaypoint *);

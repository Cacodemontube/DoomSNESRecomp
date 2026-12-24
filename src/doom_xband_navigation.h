#pragma once
#include <stdint.h>
struct SuperFx;
enum { DOOM_XBAND_NAV_SECTORS=205,DOOM_XBAND_NAV_PORTALS=1118 };
typedef struct DoomXbandPortal {
    int16_t x1,y1,x2,y2;
    uint16_t flags,line;
    uint8_t sector[2];
} DoomXbandPortal;
typedef struct DoomXbandNavigation {
    uint32_t identity;
    unsigned sectors,count;
    uint8_t door[DOOM_XBAND_NAV_SECTORS];
    DoomXbandPortal portals[DOOM_XBAND_NAV_PORTALS];
} DoomXbandNavigation;
typedef struct DoomXbandWaypoint {
    int16_t x,y;
    unsigned from,to,line,use;
} DoomXbandWaypoint;
/* Read-only native geometry/height queries. No path ever moves an object;
 * the offline bot still submits ordinary native movement and Use input. */
int DoomXbandNavigationBuild(const struct SuperFx *,DoomXbandNavigation *);
int DoomXbandNavigationNext(const struct SuperFx *,const DoomXbandNavigation *,
    unsigned from,unsigned destination,DoomXbandWaypoint *);
/* Native 48-unit Use reach, facing a usable linedef; ordinary walls block
 * the query. Returns the nearest usable line without operating anything. */
int DoomXbandNavigationUseLine(const struct SuperFx *,int x,int y,unsigned angle,unsigned *line);

/* Read-only bot look-ahead: reject damaging new sectors, low headroom and
 * drops larger than a reversible native step. Does not alter player physics. */
int DoomXbandNavigationSafeStep(const struct SuperFx *,int x,int y,int tx,int ty);

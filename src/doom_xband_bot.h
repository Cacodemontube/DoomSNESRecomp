#pragma once
#include "doom_xband_protocol.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { DOOM_BOT_MAX_CELLS=1024 };
typedef enum DoomBotMode { DoomBotPatrol,DoomBotHunt,DoomBotAttack,DoomBotRetreat,DoomBotBlocked,DoomBotDead } DoomBotMode;
typedef struct DoomBotObservation {
    const uint8_t *walls; /* 0=walkable; row-major, max 32x32 */
    unsigned width,height;
    int x,y,enemy_x,enemy_y;
    unsigned heading; /* 0=east, 16384=south, 32768=west, 49152=north */
    int health,ammo,enemy_visible,enemy_alive;
    uint16_t target_object,sync;
} DoomBotObservation;
typedef struct DoomBotState {
    uint32_t seed,tick;
    int seen_x,seen_y,memory,goal_x,goal_y,last_x,last_y,stuck;
    DoomBotMode mode;
} DoomBotState;
typedef struct DoomBotDecision {
    DoomXbandPacket packet;
    int next_x,next_y,fire,path_length;
    DoomBotMode mode;
} DoomBotDecision;
void DoomBotReset(DoomBotState *state,uint32_t seed);
int DoomBotCanSee(const DoomBotObservation *o);
DoomBotDecision DoomBotThink(DoomBotState *state,const DoomBotObservation *observation);
const char *DoomBotModeName(DoomBotMode mode);
#ifdef __cplusplus
}
#endif

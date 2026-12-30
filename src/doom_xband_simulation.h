#pragma once
#include "doom_xband_engine.h"
#include "doom_xband_level.h"
#include "doom_xband_command.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DoomXbandSimulation DoomXbandSimulation;
/* A private, non-rendering native world. Source RAM/context must describe one
 * completed shared state, with both players already allocated. ROM is borrowed
 * and must outlive the simulation. fresh is the original alive, 100-health
 * level/match template for player zero, not its current damaged inventory.
 * Never inherits CPU/title/render callbacks. */
DoomXbandSimulation *DoomXbandSimulationCreate(const struct SuperFx *,const DoomXbandEngineState *,
                                              const DoomXbandPlayerContext *fresh);
void DoomXbandSimulationDestroy(DoomXbandSimulation *);
/* Advance the entire native update, including timers, object states/movement,
 * both players/weapons, and sectors. Duration is agreed SNES fields (1..15,
 * matching the original packet's timing nibble). No host clock or rendering.
 * On an execution fault the simulation is unusable; callers must restore/reseed.
 * Invalid arguments are rejected before mutation. A completed native level
 * exit also returns zero without advancing or changing the finished world. */
int DoomXbandSimulationStep(DoomXbandSimulation *,const DoomXbandTickInput input[2],unsigned fields);
int DoomXbandSimulationCommands(DoomXbandSimulation *,const DoomXbandCommand input[2],unsigned fields);
const struct SuperFx *DoomXbandSimulationCore(const DoomXbandSimulation *);
const DoomXbandEngineState *DoomXbandSimulationState(const DoomXbandSimulation *);
const DoomXbandPickups *DoomXbandSimulationPickups(const DoomXbandSimulation *);
uint64_t DoomXbandSimulationFields(const DoomXbandSimulation *);
/* Private native BSP-entry snapshot for one player's presentation. Cosmetic
 * poses are applied here, never to shared simulation. Borrowed until the next
 * request for this view or Destroy. Feed to the existing private replay path;
 * never schedule it on the real S-CPU or destroy it separately. */
const struct SuperFx *DoomXbandSimulationView(DoomXbandSimulation *,unsigned view,int animated_marines);
enum {
    DOOM_XBAND_SIMULATION_PICKUPS=512+65536,
    DOOM_XBAND_SIMULATION_CRC=DOOM_XBAND_SIMULATION_PICKUPS+4*DOOM_XBAND_PICKUP_SLOTS,
    DOOM_XBAND_SIMULATION_WIRE_SIZE=DOOM_XBAND_SIMULATION_CRC+4
};
/* Complete portable between-step world snapshot: shared RAM, both contexts,
 * simulation time and the original respawn template. ROM fingerprint and CRC
 * reject incompatible/corrupt data. This is a world snapshot, not a native
 * CPU/audio/render save state. Restore owns a new simulation or returns NULL. */
int DoomXbandSimulationSave(const DoomXbandSimulation *,uint8_t *,size_t);
DoomXbandSimulation *DoomXbandSimulationRestore(const struct SuperFx *rom_source,const uint8_t *,size_t);
#ifdef __cplusplus
}
#endif

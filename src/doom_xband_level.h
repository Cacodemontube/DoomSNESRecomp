#pragma once
#include "doom_xband_engine.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { DOOM_XBAND_MAX_STARTS=64 };
/* Private to one shared level. Native movable slots (including enemy drops)
 * come first, followed by fixed map objects. Claims are per object and actor. */
enum {
    DOOM_XBAND_MOVABLE_SLOTS=100, DOOM_XBAND_FIXED_SLOTS=180,
    DOOM_XBAND_PICKUP_SLOTS=DOOM_XBAND_MOVABLE_SLOTS+DOOM_XBAND_FIXED_SLOTS,
    DOOM_XBAND_PICKUP_FIELDS=30*60
};
typedef struct DoomXbandPickupSlot {
    uint16_t remaining;
    uint8_t sector,claims;
} DoomXbandPickupSlot;
typedef struct DoomXbandPickups {
    DoomXbandPickupSlot slots[DOOM_XBAND_PICKUP_SLOTS];
} DoomXbandPickups;
int DoomXbandPickupClaimed(const DoomXbandPickups *,unsigned object,unsigned actor);
/* Called after native inventory acceptance. A true result keeps the object
 * available to the other player instead of running the native removal. */
int DoomXbandPickupTaken(const struct SuperFx *,DoomXbandPickups *,unsigned rules,
                         unsigned object,unsigned actor,unsigned sector_head);
void DoomXbandPickupsNewLife(DoomXbandPickups *,unsigned actor);
int DoomXbandPickupsAdvance(struct SuperFx *,DoomXbandPickups *,unsigned fields);
int DoomXbandPickupsValid(const struct SuperFx *,const DoomXbandPickups *,unsigned rules);
typedef struct DoomXbandStart {
    int16_t x,y;
    uint16_t angle;
} DoomXbandStart;
typedef struct DoomXbandLevel {
    DoomXbandStart players[4],deathmatch[DOOM_XBAND_MAX_STARTS];
    unsigned player_mask,deathmatch_count,object_count;
} DoomXbandLevel;
/* Reads the active retail level's ROM object list. No ROM/RAM modification.
 * Invalid/truncated lists leave the destination unchanged. */
int DoomXbandLevelRead(const struct SuperFx *fx,DoomXbandLevel *level);
/* Native loader policy: co-op admits multiplayer-only game objects;
 * deathmatch admits non-monster objects, including weapons and ammo.
 * Native skill bits remain intact. Start markers (types0..5) stay excluded. */
uint16_t DoomXbandLevelObjectFlags(unsigned mode,uint16_t flags);
/* At fresh setup, compare eligible MP ROM records with allocated native
 * fixed objects by record pointer and movable objects by exact initial
 * type/coordinates (movables reuse the record-pointer field for X fraction). */
int DoomXbandLevelMultiplayerAudit(const struct SuperFx *,unsigned skill_mask,unsigned mode,unsigned *expected,unsigned *allocated);
/* USA campaign routing, including absent maps and original secret returns.
 * Returns 1 with next native level, 2 after Dis, or 0 for an invalid request.
 * Co-op continues across episode boundaries at every difficulty. */
int DoomXbandLevelCoopNext(unsigned current,unsigned exit_code,unsigned *next);
/* Fresh next-map setup only. Carry each survivor's health/armor, owned arms,
 * backpack and ammunition; dead players retain the fresh spawn inventory.
 * Keys, powers, movement and weapon animation remain fresh. Keeps the new
 * objects/positions and queues the old weapon through native WeaponNext.
 * The separate fresh respawn template must not be replaced with this state. */
int DoomXbandLevelCarryCoopInventory(struct SuperFx *,DoomXbandEngineState *next,const DoomXbandEngineState *previous);
/* Native _RLInitPlayer initializes body health but leaves HUD PlayerHealth
 * for the first player update. At fresh setup only, synchronize that cached
 * HUD field before capturing the 100HP respawn template. Reject live/damaged
 * bodies rather than healing them. */
int DoomXbandLevelFreshCoopPlayer(struct SuperFx *,DoomXbandPlayerContext *);
/* Same fixed-point BSP side rule as native _RLGetXYSector, including 16-bit
 * coordinate subtraction and 32-bit cross-product wrap. */
int DoomXbandLevelSector(const struct SuperFx *fx,int16_t x,int16_t y,unsigned *sector);
/* At fresh level setup (stopped GSU or the validated _RLPlayer entry hook),
 * unlink native monsters and remove their native AI
 * processing entries for deathmatch. Validates all lists before mutation.
 * Leaves items/geometry intact; this does not load skipped multiplayer items. */
int DoomXbandLevelDeathmatch(struct SuperFx *fx,unsigned *removed);
/* Original XBAND gives both players all door keys. Apply at fresh setup and
 * update the respawn template too; weapon ownership and ammo are untouched. */
int DoomXbandLevelDeathmatchKeys(struct SuperFx *fx,DoomXbandPlayerContext *fresh);
/* Retail leaves the player-draw extension pointer empty. Supply its native
 * unflipped continuation so both live and private rendering can draw marines. */
int DoomXbandLevelEnablePlayerDrawing(struct SuperFx *fx);
/* Add a player to an actually free movable slot and its sector list.
 * Requires a stopped GSU or _RLPlayer entry hook, with no pending RAM store,
 * and a fresh valid player template.
 * Does not add the player to the enemy animation/AI processing list.
 * Returns a context with independent inputs; preserves the selected actor. */
int DoomXbandLevelAddPlayer(struct SuperFx *fx,const DoomXbandStart *start,
                            DoomXbandPlayerContext *player);
/* Cooperative setup preserves native monsters, P1 position and inventory.
 * Uses the map's authored P2 start; no deathmatch key/spawn grants. */
int DoomXbandLevelAddCoopPlayer(struct SuperFx *,const DoomXbandLevel *,DoomXbandPlayerContext *);
/* Place the existing fresh actor at a deathmatch start before adding actor2.
 * Preserves its native slot, inventory and HUD. Single-player never calls it. */
int DoomXbandLevelPlacePlayer(struct SuperFx *fx,const DoomXbandStart *start,
                            const DoomXbandPlayerContext *fresh);
/* Restore a dead player's fresh inventory/body at a clear start, preserving
 * its score and the currently selected actor. fresh is a captured initial
 * level context, not the victim's current (dead) inventory. Between ticks only. */
/* Shared-state shuffled deathmatch starts; retries every candidate using the
 * normal occupancy/headroom checks. No wall clock or process-local RNG. */
int DoomXbandLevelRespawnDeathmatch(struct SuperFx *,DoomXbandEngineState *,unsigned actor,
                                  const DoomXbandLevel *,const DoomXbandPlayerContext *fresh);
int DoomXbandLevelRespawn(struct SuperFx *fx,DoomXbandEngineState *state,unsigned actor,
                          const DoomXbandStart *start,const DoomXbandPlayerContext *fresh);
#ifdef __cplusplus
}
#endif

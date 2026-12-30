#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
struct SuperFx;
/* Retail USA layout corresponding to xbpatches.a _XBGetPlayer/_XBSetPlayer.
 * Object coordinates and sector links stay in the shared world, never here. */
typedef struct DoomXbandPlayerContext {
    uint16_t object,frags;
    uint8_t messages[8];       /* $001a..$0021 */
    uint8_t player_weapon[62]; /* $002a..$0067 */
    uint8_t hud[28];           /* $01d0..$01eb */
    uint8_t input[8];          /* $01f0..$01f7 */
} DoomXbandPlayerContext;
enum { DOOM_XBAND_DEATHMATCH=0,DOOM_XBAND_COOPERATIVE=1 };
typedef struct DoomXbandEngineState {
    DoomXbandPlayerContext players[2];
    uint64_t ticks;
    unsigned active,local_view,mode;
    unsigned frag_limit; /* 0 (unlimited), 5, 10 or 20; shared round rule. */
    unsigned pickup_rules; /* Host's item respawn and weapon stay flags. */
    unsigned damage_open,damage_owner;
    unsigned scored_dead; /* Two-bit death latch, matching XBAND's once-per-life score. */
    unsigned tick_open;
} DoomXbandEngineState;
enum { DOOM_XBAND_ENGINE_WIRE_SIZE=240 };
int DoomXbandEngineSupported(const struct SuperFx *fx);
int DoomXbandPlayerCapture(const struct SuperFx *fx,DoomXbandPlayerContext *out);
int DoomXbandPlayerApply(struct SuperFx *fx,const DoomXbandPlayerContext *player);
/* Both player objects must already be allocated by the level adapter.
 * These operations do not allocate objects or implement the level adapter. */
int DoomXbandEngineInit(DoomXbandEngineState *state,const DoomXbandPlayerContext *p0,
                        const DoomXbandPlayerContext *p1,unsigned local_view);
int DoomXbandEngineSwitch(struct SuperFx *fx,DoomXbandEngineState *state,unsigned player);
int DoomXbandEngineFinishTick(struct SuperFx *fx,DoomXbandEngineState *state);
/* Capture/score deaths between ticks, including damage from the preceding
 * shared world pass. Does not advance time or change the selected actor. */
int DoomXbandEngineScoreDeaths(struct SuperFx *fx,DoomXbandEngineState *state);
/* Match the CPU's 8-bit ExitLevel test independently for each actor. Any
 * positive low byte ends the round, including while the other actor is dead;
 * negative death/restart bytes and high-byte linedef tags are not exits. */
int DoomXbandEngineRoundEnded(const DoomXbandEngineState *state);
/* Select an inactive victim before entering native object damage, then
 * restore the attacker after native damage returns. No nested transactions.
 * Save/finish-tick refuse an unfinished damage transaction. */
int DoomXbandEngineBeginDamage(struct SuperFx *fx,DoomXbandEngineState *state,unsigned victim_object);
int DoomXbandEngineEndDamage(struct SuperFx *fx,DoomXbandEngineState *state);
/* Save at a completed stage after the active context has been captured
 * (for example by FinishTick). This is an extra state block, not a complete
 * replacement for the native CPU/GSU/world snapshot. */
int DoomXbandEngineSave(const DoomXbandEngineState *state,uint8_t *bytes,size_t capacity);
int DoomXbandEngineLoad(DoomXbandEngineState *state,const uint8_t *bytes,size_t size);
typedef struct DoomXbandTickInput {
    uint16_t joy,mouse_x,mouse_y,weapon_built;
} DoomXbandTickInput;
/* Native task boundary adapter. Begin just before _RLPlayer; call Next at
 * _RLDoSectors before any sector/world update. A return of 1 requests the
 * second player's _RLPlayer; 2 permits one shared sector pass; 0 is failure.
 * Never serialize midway through this adapter's open tick. */
typedef struct DoomXbandTick { unsigned open,actor; } DoomXbandTick;
int DoomXbandTickBegin(struct SuperFx *fx,DoomXbandEngineState *state,
                       DoomXbandTick *tick,const DoomXbandTickInput input[2]);
int DoomXbandTickNext(struct SuperFx *fx,DoomXbandEngineState *state,DoomXbandTick *tick);
#ifdef __cplusplus
}
#endif

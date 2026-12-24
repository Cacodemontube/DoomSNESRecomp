#pragma once
#include "doom_xband_session.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DoomXbandLink DoomXbandLink;
enum { DOOM_XBAND_LINK_PACKET_MAX=1076,DOOM_XBAND_LINK_KEY_SIZE=32 };
typedef struct DoomXbandLinkIO {
    void *context;
    int (*send)(void *,const uint8_t *,size_t); /* 0 queued/sent, -1 hard error */
    int (*receive)(void *,uint8_t *,size_t); /* bytes, 0 empty, -1 hard error */
} DoomXbandLinkIO;
typedef enum DoomXbandLinkState {
    DOOM_XBAND_LINK_SEED=0,DOOM_XBAND_LINK_READY=1,DOOM_XBAND_LINK_PLAYING=2,
    DOOM_XBAND_LINK_CLOSED=3,DOOM_XBAND_LINK_FAILED=4
} DoomXbandLinkState;
typedef enum DoomXbandLinkError {
    DOOM_XBAND_LINK_OK=0,DOOM_XBAND_LINK_IO=1,DOOM_XBAND_LINK_TIMEOUT=2,
    DOOM_XBAND_LINK_ROM=3,DOOM_XBAND_LINK_WORLD=4,DOOM_XBAND_LINK_PROTOCOL=5,
    DOOM_XBAND_LINK_SIMULATION=6
} DoomXbandLinkError;
/* Caller supplies an already pinned peer transport and a fresh nonzero match
 * ID plus a shared random 32-byte match key. HMAC authenticates these datagrams;
 * it does not encrypt game state or authenticate a Discord/account identity.
 * Callbacks and all APIs run on one game thread. Input delay must agree (0..8).
 * Host takes simulation ownership only on success. Guest borrows ROM until
 * destruction, but makes its own copy of the source RAM/task metadata. */
DoomXbandLink *DoomXbandLinkHost(DoomXbandSimulation *,uint64_t id,const uint8_t key[32],
    const DoomXbandLinkIO *,unsigned input_delay,uint64_t now_ms);
DoomXbandLink *DoomXbandLinkGuest(const struct SuperFx *,uint64_t id,const uint8_t key[32],
    const DoomXbandLinkIO *,unsigned input_delay,uint64_t now_ms);
/* The default Guest API expects deathmatch. Explicit cooperative bootstrap
 * rejects a mode mismatch before accepting the shared snapshot. */
DoomXbandLink *DoomXbandLinkGuestMode(const struct SuperFx *,uint64_t id,const uint8_t key[32],
    const DoomXbandLinkIO *,unsigned input_delay,uint64_t now_ms,unsigned mode);
void DoomXbandLinkDestroy(DoomXbandLink *);
/* Set once before pumping (15..120 seconds). Bounds initial menu/bootstrap
 * wait only; playing peer/progress timeouts remain 15 seconds. Finished rounds
 * no longer require world progress, but still require the peer heartbeat. */
int DoomXbandLinkStartupTimeout(DoomXbandLink *,unsigned milliseconds);
/* Bounded nonblocking receive, bootstrap/retry/heartbeat and 15s timeout.
 * Does not advance a world or sample input. Never sleep in these callbacks. */
void DoomXbandLinkPump(DoomXbandLink *,uint64_t now_ms);
/* Sample once per three emulated fields. Queues next+delay, retaining an
 * already queued input unchanged while stalled. First delay ticks are neutral.
 * Return 1 queued/retried, 0 not playing, -1 error. */
int DoomXbandLinkInput(DoomXbandLink *,const DoomXbandTickInput *);
/* 2=new command queued, 1=already queued/retried, 0=waiting, -1=error. */
int DoomXbandLinkCommand(DoomXbandLink *,const DoomXbandCommand *);
int DoomXbandLinkAdvance(DoomXbandLink *); /* 1 advanced, 0 waiting, -1 failed */
DoomXbandLinkState DoomXbandLinkStatus(const DoomXbandLink *);
DoomXbandLinkError DoomXbandLinkFailure(const DoomXbandLink *);
const DoomXbandEngineState *DoomXbandLinkWorld(const DoomXbandLink *);
const struct SuperFx *DoomXbandLinkCore(const DoomXbandLink *);
uint64_t DoomXbandLinkFields(const DoomXbandLink *);
const struct SuperFx *DoomXbandLinkView(DoomXbandLink *,int animated);
uint32_t DoomXbandLinkWorldCrc(const DoomXbandLink *);
int DoomXbandLinkSave(const DoomXbandLink *,uint8_t *,size_t);
int DoomXbandLinkRoundConfirmed(const DoomXbandLink *);
/* Same-map rematch after both peers confirm the final result and request it.
 * Restores the initial world, with independent per-round input identity. */
int DoomXbandLinkRequestRematch(DoomXbandLink *);
unsigned DoomXbandLinkRematchReady(const DoomXbandLink *); /* bit0 local, bit1 peer */
uint64_t DoomXbandLinkRound(const DoomXbandLink *);
/* Fresh authenticated ballot over the existing transport after a confirmed
 * deathmatch result. Does not consume native packets or reopen a socket. */
int DoomXbandLinkRoundBallot(DoomXbandLink *,DoomXbandLinkIO *,uint64_t *id,uint8_t key[32]);
/* Co-op level-change agreement, after a checksum-confirmed level exit.
 * Keep pumping this link while preparing the next native map; readiness alone
 * does not transfer transport ownership or replace the old world. Both peers
 * must request the same next native level. The derived nonzero identity binds
 * that level to this exact finished world, separating delayed old datagrams. */
int DoomXbandLinkRequestLevelChange(DoomXbandLink *,unsigned native_level);
int DoomXbandLinkLevelChangeReady(const DoomXbandLink *,unsigned *native_level,uint64_t *next_identity);
/* After agreement, stage the freshly loaded native world on the existing
 * transport. The old link keeps heartbeats/agreement alive while the other
 * CPU loads. Host takes simulation ownership only on success. Pump switches
 * to the new world only after its authenticated bootstrap reaches Playing.
 * No sockets/ICE agents are reopened; old-identity datagrams are then ignored. */
int DoomXbandLinkStageHostLevel(DoomXbandLink *,DoomXbandSimulation *);
int DoomXbandLinkStageGuestLevel(DoomXbandLink *,const struct SuperFx *);
uint64_t DoomXbandLinkIdentity(const DoomXbandLink *);
/* Public for portable packet validation tests and transport adapters. */
void DoomXbandLinkMac(const uint8_t key[32],const uint8_t *,size_t,uint8_t out[32]);
/* Transport discovery: authenticate an initial guest Hello before pinning its
 * source endpoint. ROM/map/delay compatibility remains the link's job. */
int DoomXbandLinkGuestHello(uint64_t id,const uint8_t key[32],const uint8_t *,size_t);
#ifdef __cplusplus
}
#endif

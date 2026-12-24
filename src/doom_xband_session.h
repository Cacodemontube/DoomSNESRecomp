#pragma once
#include "doom_xband_simulation.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DoomXbandSession DoomXbandSession;
enum { DOOM_XBAND_INPUT_WIRE_SIZE=60,DOOM_XBAND_INPUT_WINDOW=32 };
typedef enum DoomXbandInputResult {
    DOOM_XBAND_INPUT_INVALID=-1,
    DOOM_XBAND_INPUT_CONFLICT=-2,
    DOOM_XBAND_INPUT_WINDOW_FULL=-3,
    DOOM_XBAND_INPUT_DESYNC=-4,
    DOOM_XBAND_INPUT_STALE=0,
    DOOM_XBAND_INPUT_ACCEPTED=1,
    DOOM_XBAND_INPUT_DUPLICATE=2
} DoomXbandInputResult;
/* Single-threaded game-side lockstep. A successful Create takes ownership of
 * simulation; failure leaves it with the caller. Peers must start from the
 * same world snapshot and agree a fresh nonzero session_id. This layer has no
 * sockets, wall clock, Discord access or authentication; the transport binds
 * the remote connection to the other player and handles delivery/timeouts. */
DoomXbandSession *DoomXbandSessionCreate(DoomXbandSimulation *,unsigned local_player,uint64_t session_id);
void DoomXbandSessionDestroy(DoomXbandSession *);
/* Queue local input for an absolute simulation tick and make its datagram.
 * Inputs cannot change after submission. Both the future queue and unacked
 * history are bounded. WINDOW_FULL asks the caller to wait/retransmit. */
DoomXbandInputResult DoomXbandSessionSubmit(DoomXbandSession *,uint64_t tick,
    const DoomXbandTickInput *,unsigned fields,uint8_t out[DOOM_XBAND_INPUT_WIRE_SIZE]);
DoomXbandInputResult DoomXbandSessionCommand(DoomXbandSession *,uint64_t tick,
    const DoomXbandCommand *,unsigned fields,uint8_t out[DOOM_XBAND_INPUT_WIRE_SIZE]);
/* Rebuild a queued/recent local datagram with current cumulative input ack
 * and world digest. Use for retransmission, including lost final acks. */
int DoomXbandSessionResend(const DoomXbandSession *,uint64_t tick,uint8_t out[DOOM_XBAND_INPUT_WIRE_SIZE]);
DoomXbandInputResult DoomXbandSessionReceive(DoomXbandSession *,const uint8_t *,size_t);
/* 1=one agreed update completed; 0=waiting for either input; -1=fault/desync.
 * Duration is max(player0,player1), matching XBAND's agreement rule. */
int DoomXbandSessionAdvance(DoomXbandSession *);
uint64_t DoomXbandSessionNextTick(const DoomXbandSession *);
uint64_t DoomXbandSessionAckedLocal(const DoomXbandSession *);
uint64_t DoomXbandSessionRemoteNext(const DoomXbandSession *);
uint32_t DoomXbandSessionWorldCrc(const DoomXbandSession *);
const DoomXbandEngineState *DoomXbandSessionState(const DoomXbandSession *);
const struct SuperFx *DoomXbandSessionCore(const DoomXbandSession *);
uint64_t DoomXbandSessionFields(const DoomXbandSession *);
const struct SuperFx *DoomXbandSessionView(DoomXbandSession *,int animated_marines);
int DoomXbandSessionSaveWorld(const DoomXbandSession *,uint8_t *,size_t);
/* Recovery uses a shared world snapshot and a NEW session_id; pending old
 * inputs/acks are discarded. Both peers must agree before resuming. */
DoomXbandSession *DoomXbandSessionRestore(const struct SuperFx *,const uint8_t *,size_t,
    unsigned local_player,uint64_t new_session_id);
#ifdef __cplusplus
}
#endif

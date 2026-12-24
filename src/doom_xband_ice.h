#pragma once
#include "doom_xband_link.h"
#include "recomp_net/ice.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DoomXbandIce DoomXbandIce;
typedef void DoomXbandIceSignal(const RNetSignal *,void *);
/* One title-owned ICE agent for ballot AND gameplay. Signal callbacks and
 * Pump run on the owner thread; SDP/candidates belong to the seated peer.
 * This transport does not exchange the native match ID/key or prove account
 * identity. The authenticated ballot/link still validate every game packet. */
DoomXbandIce *DoomXbandIceOpen(const RNetIceConfig *,DoomXbandIceSignal *,void *);
void DoomXbandIceClose(DoomXbandIce *);
void DoomXbandIcePump(DoomXbandIce *);
int DoomXbandIcePushSignal(DoomXbandIce *,const RNetSignal *);
RNetIceState DoomXbandIceState(const DoomXbandIce *);
void DoomXbandIcePath(const DoomXbandIce *,char *,size_t);
/* Derive native match credentials from the seated peers' negotiated ICE
 * username/password pairs and the lobby's launch ID. No secret is published
 * in room caps or sent as plaintext gameplay. Requires a connected pair. */
int DoomXbandIceMatch(const DoomXbandIce *,uint32_t lobby_session,uint64_t *,uint8_t key[32]);
DoomXbandLinkIO DoomXbandIceIO(DoomXbandIce *);
#ifdef __cplusplus
}
#endif

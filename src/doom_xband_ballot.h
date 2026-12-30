#pragma once
#include "doom_xband_vote.h"
#include "doom_xband_link.h"
typedef struct DoomXbandBallot DoomXbandBallot;
/* Authenticated pre-game vote on the SAME UDP connection as native play.
 * The transport remains alive through menu boot; its IO wrapper consumes
 * delayed vote packets while forwarding native link packets unchanged. */
DoomXbandBallot *DoomXbandBallotCreate(unsigned role,uint64_t id,const uint8_t key[32],
                                     const DoomXbandLinkIO *,uint64_t now_ms);
void DoomXbandBallotDestroy(DoomXbandBallot *);
void DoomXbandBallotReturn(DoomXbandBallot *);
void DoomXbandBallotPollReturn(DoomXbandBallot *);
int DoomXbandBallotPeerReturned(const DoomXbandBallot *);
/* Host selects before sending the first vote; authenticated vote packets
 * convey it to the guest before either native level loader is released. */
int DoomXbandBallotSetDifficulty(DoomXbandBallot *,unsigned difficulty);
int DoomXbandBallotSetFragLimit(DoomXbandBallot *,unsigned limit);
unsigned DoomXbandBallotFragLimit(const DoomXbandBallot *);
int DoomXbandBallotSetPickupRules(DoomXbandBallot *,unsigned rules);
unsigned DoomXbandBallotPickupRules(const DoomXbandBallot *);
unsigned DoomXbandBallotDifficulty(const DoomXbandBallot *);
int DoomXbandBallotGuestPacket(uint64_t id,const uint8_t key[32],const uint8_t *,size_t);
void DoomXbandBallotPump(DoomXbandBallot *,uint64_t now_ms);
int DoomXbandBallotChoose(DoomXbandBallot *,unsigned choice,int confirm);
const DoomXbandVote *DoomXbandBallotVote(const DoomXbandBallot *);
int DoomXbandBallotComplete(const DoomXbandBallot *);
int DoomXbandBallotFailed(const DoomXbandBallot *);
int DoomXbandBallotConnected(const DoomXbandBallot *);
unsigned DoomXbandBallotSeconds(const DoomXbandBallot *);
/* Called once the native link is ready to own receiving. Continue calling
 * Pump during boot/play: after transfer it sends retries without stealing
 * any incoming native packets. Keep the ballot alive as long as this IO. */
DoomXbandLinkIO DoomXbandBallotTransfer(DoomXbandBallot *);
void DoomXbandBallotPlaying(DoomXbandBallot *);

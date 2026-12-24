#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { DOOM_XBAND_LEVEL_COUNT=22,DOOM_XBAND_VOTE_PACKET_SIZE=96 };
typedef struct DoomXbandMapChoice {const char *name;unsigned episode,map,native_level;} DoomXbandMapChoice;
typedef struct DoomXbandLottery {unsigned choices[2],start,steps,selected,duration_ms;} DoomXbandLottery;
const DoomXbandMapChoice *DoomXbandVoteMap(unsigned index);
/* xbmenus.a: equal choices skip lottery; otherwise midpoint-1, 44..59
 * increments around the 22-map list, with slowing 2/4/8/16-field ticks. */
int DoomXbandVoteResolve(unsigned first,unsigned second,uint32_t random,DoomXbandLottery *);
unsigned DoomXbandVoteLotteryFrame(const DoomXbandLottery *,uint64_t elapsed_ms,int *complete);
typedef struct DoomXbandVote {
    uint64_t nonce,began;
    uint32_t random;
    unsigned role,choices[2],locked,local_choice,local_locked,local_done,remote_done,animating;
    DoomXbandLottery lottery;
} DoomXbandVote;
void DoomXbandVoteReset(DoomXbandVote *,unsigned role);
int DoomXbandVoteBegin(DoomXbandVote *,uint64_t nonce,uint32_t random);
int DoomXbandVoteChoose(DoomXbandVote *,unsigned choice,int confirm);
/* Compact title messages. Transport must bind the sender to the lobby peer.
 * Retries, reversed snapshots and old unlocked offers are harmless. */
int DoomXbandVotePacket(const DoomXbandVote *,char *,size_t);
int DoomXbandVoteReceive(DoomXbandVote *,const char *);
void DoomXbandVoteAdvance(DoomXbandVote *,uint64_t now_ms);
int DoomXbandVoteReady(const DoomXbandVote *);
#ifdef __cplusplus
}
#endif

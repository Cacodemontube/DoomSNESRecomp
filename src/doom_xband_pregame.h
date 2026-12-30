#pragma once
#ifdef __cplusplus
extern "C" {
#endif
unsigned DoomXbandPregameDifficulty(void);
unsigned DoomXbandPregameFragLimit(void);
unsigned DoomXbandPregamePickupRules(void);
#include "doom_xband_link.h"
const char *DoomXbandPregameStartup(void);
void DoomXbandPregameShutdown(void);
void DoomXbandPregameNotifyReturn(void);
int DoomXbandPregamePeerReturned(void);
void DoomXbandPregameBeforeFrame(void);
uint32_t DoomXbandPregameInput(uint32_t inputs);
int DoomXbandPregameHold(void);
int DoomXbandPregameGuestHold(void);
int DoomXbandPregameDraw(uint8_t *,size_t,unsigned,unsigned);
int DoomXbandPregameActive(void);
int DoomXbandPregameVisible(void);
int DoomXbandPregameTransfer(DoomXbandLinkIO *);
void DoomXbandPregamePlaying(void);
/* Reenter the native intermission driver after the retail level-exit fade.
 * Keep the original transport ballot alive: native link IO still borrows it. */
int DoomXbandPregameRoundVote(DoomXbandLink *link,unsigned local_view,unsigned frag_limit);
int DoomXbandPregameRoundSelection(unsigned *native_level);
void DoomXbandPregameRoundRelease(void);
#ifdef __cplusplus
}
#endif

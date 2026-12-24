#pragma once
#include "recomp_launcher.h"
#include "doom_xband_settings.h"
#include "doom_xband_vote.h"
#ifdef __cplusplus
extern "C" {
#endif
int DoomXbandLobbyCreate(char *out,size_t capacity);
int DoomXbandLobbyCreateMode(char *out,size_t capacity,unsigned cooperative);
/* Validate a LAN-specific native launch. Never accepts an old/online launch
 * without the agreed native payload. Does not activate controller netplay. */
int DoomXbandLobbyValidate(const RecompLauncherCNetplayLaunch *,char *error,size_t capacity);
int DoomXbandLobbyApply(const RecompLauncherCNetplayLaunch *,char *error,size_t capacity);
const char *DoomXbandLobbyStartupScript(void);
int DoomXbandLobbyOwnsLaunch(void);
void DoomXbandLobbyShutdown(void);
const DoomXbandRoomRule *DoomXbandLobbyRule(void);
int DoomXbandLobbyBeginVote(DoomXbandVote *);
int DoomXbandLobbySetLevel(unsigned level);
int DoomXbandLobbyOffline(unsigned level,char *error,size_t capacity);
int DoomXbandLobbyOfflineMode(unsigned level,unsigned mode,char *error,size_t capacity);
/* One-shot native offline boot; returns the selected retail CPU level. */
int DoomXbandLobbyTakeOfflineDirect(unsigned *native_level);
#ifdef __cplusplus
}
#endif

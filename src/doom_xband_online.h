#pragma once
#include "recomp_launcher.h"
#include "doom_xband_settings.h"
#include "doom_xband_link.h"
#ifdef __cplusplus
extern "C" {
#endif
int DoomXbandOnlineValidate(const RecompLauncherCNetplayLaunch *,char *,size_t);
int DoomXbandOnlineBegin(const RecompLauncherCNetplayLaunch *,char *,size_t);
void DoomXbandOnlineShutdown(void);
const DoomXbandRoomRule *DoomXbandOnlineRule(void);
void DoomXbandOnlinePump(void);
int DoomXbandOnlineActive(void);
unsigned DoomXbandOnlineRole(void);
const char *DoomXbandOnlineError(void);
int DoomXbandOnlineCredentials(uint64_t *,uint8_t key[32]);
DoomXbandLinkIO DoomXbandOnlineIO(void);
#ifdef __cplusplus
}
#endif

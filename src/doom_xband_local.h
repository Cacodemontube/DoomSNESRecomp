#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* 0=continue, 1=handled helper command, -1=error. */
int DoomXbandLocalConfigure(int *argc,char **argv);
/* The quick shortcut starts voting automatically. In a waiting room the
 * local host has the same rule controls and Play button as a LAN host. */
int DoomXbandLaunchTwo(const char *rom,int wait_in_lobby,char *error,size_t capacity);
/* Main-thread checks. Child handles stay valid even if the OS reuses a PID. */
int DoomXbandLocalPairRunning(void);
int DoomXbandReturningToLauncher(void);
void DoomXbandMarkLobbyReturn(void);
int DoomXbandHoldLauncherMusic(int in_session);
void DoomXbandLocalShutdown(void);
#ifdef __cplusplus
}
#endif

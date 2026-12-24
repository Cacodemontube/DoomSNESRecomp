#pragma once
#include "doom_xband_link.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DoomXbandUdp DoomXbandUdp;
DoomXbandUdp *DoomXbandUdpOpen(const char *bind_endpoint,const char *peer_endpoint);
/* Host waiting for a guest whose source port is chosen by its OS. Only an
 * authenticated guest Hello for this match pins the peer; it stays pinned.
 * Bind port zero is allowed in both modes for ephemeral local sockets. */
DoomXbandUdp *DoomXbandUdpListen(const char *bind_endpoint,uint64_t id,const uint8_t key[32]);
typedef int DoomXbandUdpAuthenticate(uint64_t id,const uint8_t key[32],const uint8_t *,size_t);
/* Optional title phase before the native Hello. Authentication is required
 * before pinning; normal gameplay listeners retain their existing validator. */
DoomXbandUdp *DoomXbandUdpListenAuthenticated(const char *bind_endpoint,uint64_t id,
    const uint8_t key[32],DoomXbandUdpAuthenticate *authenticate);
unsigned DoomXbandUdpPort(const DoomXbandUdp *);
int DoomXbandUdpConnected(const DoomXbandUdp *);
void DoomXbandUdpClose(DoomXbandUdp *);
DoomXbandLinkIO DoomXbandUdpIO(DoomXbandUdp *);
uint64_t DoomXbandUdpNow(void);
/* Runs only when argv[1] is --xband-link-test, before desktop/profile startup.
 * Returns -1 when not requested, otherwise a process exit code. */
int DoomXbandLinkTestMain(int argc,char **argv);
/* Loopback-only developer test of lobby handoff followed by real desktop
 * startup. Strips its own flags; 0=absent, 1=configured, -1=failed. */
int DoomXbandLobbyPlayTestConfigure(int *argc,char **argv);
#ifdef __cplusplus
}
#endif

#pragma once
#include "doom_xband_hud.h"
#include "doom_xband_settings.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Native XBAND simulation, presentation and session lifecycle. */
void DoomXbandRuntimeBeforeFrame(void);
void DoomXbandRuntimeReset(void);
void DoomXbandRuntimeShutdown(void);
int DoomXbandRuntimeHud(DoomXbandHud *out);
int DoomXbandRuntimeMirror(void);
typedef struct DoomXbandFaceSample {
    uint32_t level;
    unsigned object,health,arms,invulnerable,firing;
} DoomXbandFaceSample;
int DoomXbandRuntimeFace(DoomXbandFaceSample *out);
int DoomXbandRuntimeMultiplayer(void);
int DoomXbandRuntimeGameplayActive(void);
uint32_t DoomXbandRuntimeFilterInput(uint32_t inputs);
int DoomXbandRuntimeCampaignComplete(void);
int DoomXbandRuntimeLinkEnded(void);
int DoomXbandRuntimePeerLeft(void);
#ifdef __cplusplus
}
#endif

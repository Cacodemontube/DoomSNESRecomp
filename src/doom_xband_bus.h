#pragma once
#include "doom_xband_engine.h"
/* CPU-converted local controls are a mailbox, separate from either actor's
 * live GSU context. Sample once at the two-actor tick boundary. */
typedef struct DoomXbandBus {
    struct SuperFx *fx;
    const DoomXbandEngineState *state;
    uint8_t input[8];
    uint64_t writes;
} DoomXbandBus;
int DoomXbandBusAttach(DoomXbandBus *,struct SuperFx *,const DoomXbandEngineState *);
void DoomXbandBusDetach(DoomXbandBus *);
/* Merge a completed world into the local display core without disturbing DMA. */
void DoomXbandPublishView(struct SuperFx *display,const struct SuperFx *view);
int DoomXbandBusSample(const DoomXbandBus *,DoomXbandTickInput *);

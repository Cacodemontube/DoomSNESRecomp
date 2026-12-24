#pragma once
#include "snes/superfx.h"
/* Same private-task pipeline initialization used by the presentation renderer.
 * Do not issue a fake CPU R15 write: private utility/simulation jobs must not
 * replace the real machine's diagnostic job owner/history. */
static inline void DoomXbandPrivateStart(SuperFx *fx,uint16_t address) {
    fx->r[15].data=address;fx->r[15].modified=false;
    fx->pipeline=1;fx->pipeline_pc=UINT32_MAX;fx->sfr|=0x20;
}

#pragma once
#include "doom_xband_engine.h"
enum { DOOM_XBAND_COMMAND_MODERN=1 };
typedef struct DoomXbandCommand {
    DoomXbandTickInput native;
    int16_t yaw;              /* Relative SNES angle, independent of strafe. */
    uint8_t weapon;           /* 0=no request; 1..7=number-key slots 1..7. */
    uint8_t flags;
} DoomXbandCommand;
static inline int DoomXbandCommandValid(const DoomXbandCommand *p) {
    return p && !(p->flags&~DOOM_XBAND_COMMAND_MODERN) && p->weapon<=7 &&
        ((p->flags&DOOM_XBAND_COMMAND_MODERN) || (!p->yaw && !p->weapon));
}

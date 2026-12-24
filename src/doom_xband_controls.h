#pragma once
#include "doom_xband_engine.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Runner pad order B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R to
 * the original SNES JOY register order. */
uint16_t DoomXbandPadRaw(uint16_t runner);
/* Joystick branch of retail ConvertJOY, with acceleration owned by this
 * actor's previous converted input. No shared host controller state. */
DoomXbandTickInput DoomXbandPadConvert(uint16_t raw,const DoomXbandTickInput *previous,uint16_t built);
#ifdef __cplusplus
}
#endif

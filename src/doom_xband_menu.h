#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct DoomXbandMenuArt {
    uint32_t palette[256];
    uint8_t font[58*64],skulls[256],digits[1280];
} DoomXbandMenuArt;
typedef struct DoomXbandMenuView {
    unsigned choices[2],seconds,waiting,failed;
    uint64_t milliseconds;
    unsigned loading;
    /* Original xbmenus.a Mode7 D; A=D+6. Zero selects settled D=$da.
     * Only the level-name BG transforms; native OBJ cursors/timer stay put. */
    unsigned matrix;
    unsigned blank,completed;
} DoomXbandMenuView;
typedef struct DoomXbandMenuControls {
    unsigned choice,armed,direction;
    uint16_t previous;
    uint64_t repeat_at;
} DoomXbandMenuControls;
/* Original comp.a RLC/Eclipse formats, bounded and failure-atomic. */
int DoomXbandMenuDecode(const uint8_t *,size_t,uint8_t *,size_t,size_t *written);
/* Font, base palette, skulls and timer digits all come from the user's ROM. */
int DoomXbandMenuLoad(const uint8_t *rom,size_t size,DoomXbandMenuArt *);
int DoomXbandMenuDraw(const DoomXbandMenuArt *,const DoomXbandMenuView *,
                     uint8_t *dst,size_t pitch,unsigned width,unsigned height);
/* Local controller-1 runner bits. Release to arm, edge confirmation and
 * original up/down selection with bounded key repeat. Returns a change. */
int DoomXbandMenuInput(DoomXbandMenuControls *,uint16_t runner,uint64_t now,int *confirm);
/* Native 60 Hz field sequence: entrance D=32..218; exit holds the
 * selected map for20 fields, then D=218..34. done means loading may begin. */
unsigned DoomXbandMenuTransition(uint64_t elapsed_ms,int exiting,int *done);

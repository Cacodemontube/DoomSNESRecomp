#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct DoomXbandHud {unsigned local_view;uint16_t frags[2];unsigned round_ended,rematch_ready;} DoomXbandHud;
typedef struct DoomXbandHudArt {
    uint32_t panel[40*32];
    uint32_t digits[10][16*16]; /* zero pixels are transparent */
} DoomXbandHudArt;
/* Presentation only. Neither API receives nor mutates native world memory. */
int DoomXbandHudCaptureArt(const uint16_t *vram,const uint16_t *cgram,
                         const uint8_t *brightness,DoomXbandHudArt *out);
/* Recover the HUD raster's brightness, rather than end-of-field forced blank. */
int DoomXbandHudBrightness(const uint16_t *vram,const uint16_t *cgram,
                          const uint8_t *native_field,uint8_t out[32]);
int DoomXbandHudText(const DoomXbandHud *,char *,size_t);
int DoomXbandHudResultText(const DoomXbandHud *,char *,size_t);
int DoomXbandHudRematchText(const DoomXbandHud *,char *,size_t);
void DoomXbandHudDraw(const DoomXbandHud *,const DoomXbandHudArt *,uint8_t *dst,size_t pitch,unsigned width,unsigned height);

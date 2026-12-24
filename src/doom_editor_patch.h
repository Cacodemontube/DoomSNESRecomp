#pragma once
#include <stddef.h>
#include <stdint.h>
/* target must hold DoomEditorPatchTargetSize bytes and must not alias source. */
size_t DoomEditorPatchTargetSize(const uint8_t *patch,size_t patch_size);
int DoomEditorRomCompatible(const uint8_t *rom,size_t size);
/* Validated native overlay mode:0 off,1 map-button toggle,2 always visible. */
int DoomEditorRomAutomapOverlay(const uint8_t *rom,size_t size);
int DoomEditorRomAutomapSettings(const uint8_t *rom,size_t size,int *background,int *rotates);
int DoomEditorPatchApply(const uint8_t *source,size_t source_size,
    const uint8_t *patch,size_t patch_size,uint8_t *target,char *error,size_t cap);

#ifndef DOOM_LAUNCHER_XM_H
#define DOOM_LAUNCHER_XM_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DoomLauncherXm DoomLauncherXm;
DoomLauncherXm *DoomLauncherXmCreate(const void *data,size_t bytes,unsigned rate);
void DoomLauncherXmFree(DoomLauncherXm *player);
/* Interleaved float stereo;does not allocate or access files. */
void DoomLauncherXmRender(DoomLauncherXm *player,float *stereo,unsigned frames);
void DoomLauncherXmPosition(DoomLauncherXm *player,unsigned *order,unsigned *row,uint64_t *frames);
#ifdef __cplusplus
}
#endif
#endif

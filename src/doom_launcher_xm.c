#include "doom_launcher_xm.h"
#include <stdbool.h>
#include <stdlib.h>
#define JAR_XM_IMPLEMENTATION
#include "../recomp-ui/src/third_party/jar_xm.h"
struct DoomLauncherXm {jar_xm_context_t *context;};
DoomLauncherXm *DoomLauncherXmCreate(const void *data,size_t bytes,unsigned rate) {
    if(!data || bytes<80 || bytes>8*1024*1024 || rate<8000 || rate>192000)return NULL;
    DoomLauncherXm *player=calloc(1,sizeof(*player));
    if(!player)return NULL;
    if(jar_xm_create_context_safe(&player->context,(const char*)data,bytes,rate)!=0) {
        free(player);return NULL;
    }
    jar_xm_set_max_loop_count(player->context,0);
    return player;
}
void DoomLauncherXmFree(DoomLauncherXm *player) {
    if(!player)return;
    jar_xm_free_context(player->context);free(player);
}
void DoomLauncherXmRender(DoomLauncherXm *player,float *stereo,unsigned frames) {
    if(!stereo)return;
    if(player)jar_xm_generate_samples(player->context,stereo,frames);
    else memset(stereo,0,(size_t)frames*2*sizeof(float));
}
void DoomLauncherXmPosition(DoomLauncherXm *player,unsigned *order,unsigned *row,uint64_t *frames) {
    uint8_t o=0,r=0;
    if(player)jar_xm_get_position(player->context,&o,NULL,&r,frames);
    if(order)*order=o;if(row)*row=r;
}

#include "doom_resolution.h"
#include "doom_xband_settings.h"
#include <stdio.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void Put(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
int main(int argc,char **argv) {
    CHECK(argc==4);char error[512];
    uint8_t *rom=malloc(0x200000),*ram=calloc(65536,1);CHECK(rom && ram);
    FILE *f=fopen(argv[1],"rb");CHECK(f && fread(rom,1,0x200000,f)==0x200000);fclose(f);
    CHECK(DoomRotationsImport(argv[2],argv[3],error,sizeof(error)) || (fprintf(stderr,"%s\n",error),0));
    const unsigned frames[]={0,3,6,9,12,15,18,21,22,23,24,25};
    const int camera[8][2]={{64,0},{64,64},{0,64},{-64,64},{-64,0},{-64,-64},{0,-64},{64,-64}};
    for(unsigned n=0;n<sizeof(frames)/sizeof(*frames);n++)for(unsigned direction=0;direction<8;direction++) {
        unsigned frame=frames[n],image=0x81d0+DoomResolutionWord(rom+0x1a8000+frame*2),object=0x5ab4;
        Put(ram+0x22,(uint16_t)camera[direction][0]);Put(ram+0x24,(uint16_t)camera[direction][1]);
        ram[object+5]=0;ram[object+23]=(uint8_t)frame;
        DoomResolutionSprite sprite={0};sprite.identity=(uint16_t)object;sprite.image=(uint16_t)image;
        sprite.height=rom[0x1a0000+image];sprite.width=rom[0x1a0001+image];sprite.depth=64;sprite.screen_left=108;
        DoomResolutionRotateSprite(&sprite,ram,65536,rom,0x200000);
        CHECK(sprite.rotation==DoomRotationsPatch(frame,direction));
    }
    DoomRotationsClear();
    for(unsigned animated=0;animated<2;animated++) {
        unsigned frame=DoomXbandMarineFrame(animated,0,0,0,1,4),image=0x81d0+DoomResolutionWord(rom+0x1a8000+frame*2);
        ram[0x5ab4+23]=(uint8_t)frame;
        DoomResolutionSprite sprite={0};sprite.identity=0x5ab4;sprite.image=(uint16_t)image;
        sprite.height=rom[0x1a0000+image];sprite.width=rom[0x1a0001+image];sprite.depth=64;
        DoomResolutionRotateSprite(&sprite,ram,65536,rom,0x200000);CHECK(!sprite.rotation);
        CHECK(frame==(animated?3u:15u));
    }
    free(ram);free(rom);
    puts("Marine capture: real retail image headers, 12 poses x 8 directions through the sprite renderer, native-only fallback and animation-off firing pose passed");
    return 0;
}

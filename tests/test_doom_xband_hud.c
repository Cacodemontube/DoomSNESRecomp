#include "doom_xband_hud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static DoomXbandHudArt art;
static void Canvas(unsigned width,unsigned height,unsigned ended) {
    size_t stride=width+8,count=stride*height+32;
    uint32_t *allocation=malloc(count*4);CHECK(allocation);
    for(size_t i=0;i<count;i++)allocation[i]=0x12345678;
    uint32_t *pixels=allocation+16;DoomXbandHud hud={0,{32767,12},ended,0},saved=hud;
    DoomXbandHudDraw(&hud,&art,(uint8_t *)pixels,stride*4,width,height);
    CHECK(!memcmp(&hud,&saved,sizeof(hud)));
    unsigned changed=0;
    for(size_t i=0;i<count;i++) {
        if(i<16 || i>=count-16){CHECK(allocation[i]==0x12345678);continue;}
        size_t y=(i-16)/stride,x=(i-16)%stride;
        unsigned scale=height/224,center=(width/scale-256)/2;
        int status=x>=(center+148)*scale && x<(center+188)*scale && y>=167*scale && y<199*scale;
        int result=ended && y>=height/2-14*scale && y<height/2+14*scale;
        if(x>=width || (!status && !result))CHECK(allocation[i]==0x12345678);
        changed+=allocation[i]!=0x12345678;
    }
    CHECK(changed);
    unsigned scale=height/224,center=(width/scale-256)/2;
    CHECK(pixels[172*scale*stride+(center+154)*scale]==0xff000009u);
    hud.local_view=1;DoomXbandHudDraw(&hud,&art,(uint8_t *)pixels,stride*4,width,height);
    CHECK(pixels[172*scale*stride+(center+154)*scale]==0xff000001u);
    CHECK(pixels[172*scale*stride+(center+169)*scale]==0xff000002u);
    uint32_t *copy=malloc(count*4);CHECK(copy);memcpy(copy,allocation,count*4);
    DoomXbandHudDraw(NULL,&art,(uint8_t *)pixels,stride*4,width,height);CHECK(!memcmp(copy,allocation,count*4));
    free(copy);free(allocation);
}
static void Put(uint8_t *p,unsigned n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static void SaveBmp(const char *path,const uint32_t *pixels,unsigned W,unsigned H) {
    uint8_t header[54]={0};header[0]='B';header[1]='M';Put(header+2,54+W*H*4);Put(header+10,54);Put(header+14,40);
    Put(header+18,W);Put(header+22,H);header[26]=1;header[28]=32;
    FILE *f=fopen(path,"wb");CHECK(f && fwrite(header,1,sizeof(header),f)==sizeof(header));
    for(unsigned y=H;y>0;y--)CHECK(fwrite(pixels+(y-1)*W,4,W,f)==W);
    CHECK(!fclose(f));
}
static void Preview(const char *path) {
    enum {W=398,H=224};uint32_t pixels[W*H];
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)pixels[y*W+x]=0xff28323cu;
    DoomXbandHud hud={1,{0,1},1,0};DoomXbandHudDraw(&hud,&art,(uint8_t *)pixels,W*4,W,H);
    SaveBmp(path,pixels,W,H);
}
static void Load(const char *prefix,const char *suffix,void *out,size_t size) {
    char path[1024];CHECK(snprintf(path,sizeof(path),"%s%s",prefix,suffix)>0);
    FILE *f=fopen(path,"rb");CHECK(f && fread(out,1,size,f)==size);CHECK(!fclose(f));
}
static void NativePreview(const char *prefix,const char *digit_path,const char *path) {
    uint16_t vram[32768],cgram[256];uint8_t brightness[32],digits[1280];
    uint32_t pixels[256*224];
    Load(prefix,".vram.bin",vram,sizeof(vram));Load(prefix,".cgram.bin",cgram,sizeof(cgram));
    Load(prefix,".fb.bgrx",pixels,sizeof(pixels));Load(digit_path,"",digits,sizeof(digits));
    for(unsigned i=0;i<32;i++)brightness[i]=(uint8_t)((i<<3)|(i>>2));
    uint8_t detected[32];uint32_t faded[256*224];
    for(unsigned level=0;level<=15;level++) {
        for(unsigned i=0;i<256*224;i++) {
            unsigned pixel=pixels[i];faded[i]=0;
            for(unsigned shift=0;shift<24;shift+=8)faded[i]|=(((pixel>>shift)&255)*level/15)<<shift;
        }
        CHECK(DoomXbandHudBrightness(vram,cgram,(const uint8_t *)faded,detected));
        for(unsigned i=0;i<32;i++)CHECK(detected[i]==brightness[i]*level/15);
    }
    CHECK(DoomXbandHudCaptureArt(vram,cgram,brightness,&art));
    /* Compare ALL ten loaded digit images to the original source's row-major
     * SNES tiles, independently of retail VRAM's scattered tile layout. */
    for(unsigned d=0;d<10;d++)for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++) {
        unsigned a=((y/8)*20+d*2+x/8)*32+(y%8)*2,index=0;
        for(unsigned p=0;p<4;p++)index|=((digits[a+(p/2)*16+p%2]>>(7-x%8))&1)<<p;
        unsigned rgb=cgram[224+index];
        uint32_t expected=index?0xff000000u|(uint32_t)brightness[rgb&31]<<16|
            (uint32_t)brightness[(rgb>>5)&31]<<8|brightness[(rgb>>10)&31]:0;
        if(art.digits[d][y*16+x]!=expected)fprintf(stderr,"digit=%u x=%u y=%u expected=%08x actual=%08x\n",d,x,y,expected,art.digits[d][y*16+x]);
        CHECK(art.digits[d][y*16+x]==expected);
    }
    DoomXbandHud hud={0,{2,17},0,0};
    DoomXbandHudDraw(&hud,&art,(uint8_t *)pixels,256*4,256,224);SaveBmp(path,pixels,256,224);
    puts("Native ROM digit tiles: all 2560 pixels match the original StatNum artwork; frag 02 preview saved");
}
int main(int argc,char **argv) {
    uint16_t vram[32768]={0},cgram[256]={0};uint8_t brightness[32];
    for(unsigned i=0;i<32;i++)brightness[i]=(uint8_t)((i<<3)|(i>>2));
    for(unsigned i=0;i<256;i++)cgram[i]=(uint16_t)(i&31);
    CHECK(!DoomXbandHudCaptureArt(NULL,cgram,brightness,&art));
    CHECK(DoomXbandHudCaptureArt(vram,cgram,brightness,&art));
    for(unsigned d=0;d<10;d++)for(unsigned i=0;i<256;i++)art.digits[d][i]=0xff000000u|d;
    char text[48];DoomXbandHud hud={0,{2,17},0,0};
    CHECK(DoomXbandHudText(&hud,text,sizeof(text)) && !strcmp(text,"FRAGS YOU 2 : 17 FOE"));
    hud.local_view=1;CHECK(DoomXbandHudText(&hud,text,sizeof(text)) && !strcmp(text,"FRAGS YOU 17 : 2 FOE"));
    CHECK(!DoomXbandHudText(&hud,text,2));hud.local_view=2;CHECK(!DoomXbandHudText(&hud,text,sizeof(text)));
    hud=(DoomXbandHud){0,{65535,1},0,0};CHECK(!DoomXbandHudText(&hud,text,sizeof(text)));
    hud=(DoomXbandHud){0,{2,17},1,0};CHECK(DoomXbandHudResultText(&hud,text,sizeof(text)) && !strcmp(text,"ROUND OVER - YOU LOSE"));
    hud.local_view=1;CHECK(DoomXbandHudResultText(&hud,text,sizeof(text)) && !strcmp(text,"ROUND OVER - YOU WIN"));
    hud.frags[0]=17;CHECK(DoomXbandHudResultText(&hud,text,sizeof(text)) && !strcmp(text,"ROUND OVER - DRAW"));
    CHECK(DoomXbandHudRematchText(&hud,text,sizeof(text)) && !strcmp(text,"FIRE: SAME-MAP REMATCH"));
    hud.rematch_ready=1;CHECK(DoomXbandHudRematchText(&hud,text,sizeof(text)) && !strcmp(text,"WAITING FOR OPPONENT"));
    hud.rematch_ready=2;CHECK(DoomXbandHudRematchText(&hud,text,sizeof(text)) && !strcmp(text,"FOE READY - FIRE"));
    hud.rematch_ready=3;CHECK(DoomXbandHudRematchText(&hud,text,sizeof(text)) && !strcmp(text,"STARTING REMATCH"));
    hud.rematch_ready=4;CHECK(!DoomXbandHudRematchText(&hud,text,sizeof(text)));hud.rematch_ready=0;
    hud.round_ended=0;CHECK(!DoomXbandHudResultText(&hud,text,sizeof(text)));
    hud.round_ended=2;CHECK(!DoomXbandHudText(&hud,text,sizeof(text)));
    for(unsigned ended=0;ended<2;ended++){Canvas(256,224,ended);Canvas(398,224,ended);Canvas(512,448,ended);Canvas(1368,896,ended);}
    uint32_t tiny[16];memset(tiny,0x55,sizeof(tiny));uint32_t copy[16];memcpy(copy,tiny,sizeof(tiny));hud=(DoomXbandHud){0,{1,2},0,0};
    DoomXbandHudDraw(&hud,&art,(uint8_t *)tiny,16,4,4);CHECK(!memcmp(tiny,copy,sizeof(tiny)));
    DoomXbandHudDraw(&hud,&art,(uint8_t *)tiny+1,16,4,4);CHECK(!memcmp(tiny,copy,sizeof(tiny)));
    if(argc==2)Preview(argv[1]);
    if(argc==5 && !strcmp(argv[1],"--native"))NativePreview(argv[2],argv[3],argv[4]);
    puts("Score HUD: original status region, local perspective, bounded labels, guarded/padded canvases and four native/wide/HD dimensions passed");return 0;
}

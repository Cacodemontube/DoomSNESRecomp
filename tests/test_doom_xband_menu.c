#include "doom_xband_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void Read(const char *path,void *out,size_t size) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(out,1,size,f)==size && fgetc(f)==EOF);CHECK(!fclose(f));
}
static void Golden(const char *directory,const char *name,const uint8_t *actual,size_t size) {
    char path[1024];snprintf(path,sizeof(path),"%s/%s.def0",directory,name);
    uint8_t bytes[4096];CHECK(size<=sizeof(bytes));Read(path,bytes,size);CHECK(!memcmp(bytes,actual,size));
}
static void W32(uint8_t *p,unsigned n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void Preview(const char *path,const DoomXbandMenuArt *art) {
    uint32_t pixels[256*224];DoomXbandMenuView view={{0,3},15,0,0,100};
    CHECK(DoomXbandMenuDraw(art,&view,(uint8_t *)pixels,256*4,256,224));
    uint8_t header[54]={0};header[0]='B';header[1]='M';W32(header+2,54+sizeof(pixels));W32(header+10,54);W32(header+14,40);
    W32(header+18,256);W32(header+22,224);header[26]=1;header[28]=32;
    FILE *f=fopen(path,"wb");CHECK(f && fwrite(header,1,54,f)==54);
    for(unsigned y=224;y;y--)CHECK(fwrite(pixels+(y-1)*256,4,256,f)==256);CHECK(!fclose(f));
}
static void Canvas(const DoomXbandMenuArt *art,unsigned w,unsigned h) {
    size_t stride=w+7,count=stride*h+32;uint32_t *memory=malloc(count*4);CHECK(memory);
    for(size_t i=0;i<count;i++)memory[i]=0x12345678;
    DoomXbandMenuView view={{2,15},9,0,0,650};
    CHECK(DoomXbandMenuDraw(art,&view,(uint8_t *)(memory+16),stride*4,w,h));
    unsigned changed=0;
    for(size_t i=0;i<count;i++) {
        if(i<16 || i>=count-16 || (i-16)%stride>=w)CHECK(memory[i]==0x12345678);
        else changed+=memory[i]!=0x12345678;
    }
    CHECK(changed==w*h);view.choices[0]=22;
    CHECK(!DoomXbandMenuDraw(art,&view,(uint8_t *)(memory+16),stride*4,w,h));free(memory);
}
static void Controls(void) {
    DoomXbandMenuControls c={0};int confirm=0;
    CHECK(!DoomXbandMenuInput(&c,8,0,&confirm) && !confirm);
    CHECK(!DoomXbandMenuInput(&c,0,1,&confirm));
    CHECK(DoomXbandMenuInput(&c,16,2,&confirm) && c.choice==21 && !confirm);
    CHECK(!DoomXbandMenuInput(&c,16,301,&confirm));
    CHECK(DoomXbandMenuInput(&c,16,302,&confirm) && c.choice==20);
    CHECK(!DoomXbandMenuInput(&c,0,303,&confirm));
    CHECK(DoomXbandMenuInput(&c,32,304,&confirm) && c.choice==21);
    CHECK(DoomXbandMenuInput(&c,32,604,&confirm) && c.choice==0);
    CHECK(DoomXbandMenuInput(&c,32,704,&confirm) && c.choice==1);
    CHECK(DoomXbandMenuInput(&c,8,705,&confirm) && confirm);
    CHECK(!DoomXbandMenuInput(&c,8,706,&confirm) && !confirm);
    CHECK(!DoomXbandMenuInput(&c,0,707,&confirm));
    CHECK(DoomXbandMenuInput(&c,2,708,&confirm) && confirm);
    CHECK(!DoomXbandMenuInput(&c,0,709,&confirm));
    CHECK(DoomXbandMenuInput(&c,512,710,&confirm) && confirm);
}
static void Malformed(const uint8_t *rom) {
    uint32_t random=0x5842414e;uint8_t source[980],guard[1282];
    for(unsigned iteration=0;iteration<5000;iteration++) {
        unsigned original=iteration&1?980:164;
        memcpy(source,rom+(iteration&1?1702877:2074711),original);
        for(unsigned n=0;n<1+iteration%4;n++) {
            random=random*1664525u+1013904223u;unsigned at=random%original;
            random=random*1664525u+1013904223u;source[at]^=(uint8_t)(random>>24);
        }
        random=random*1664525u+1013904223u;size_t size=1+random%original,written=7777;
        memset(guard,0xa5,sizeof(guard));int ok=DoomXbandMenuDecode(source,size,guard+1,1280,&written);
        CHECK(guard[0]==0xa5 && guard[1281]==0xa5);
        if(ok){CHECK(written<=1280);for(size_t i=written+1;i<sizeof(guard);i++)CHECK(guard[i]==0xa5);}
        else {CHECK(written==7777);for(unsigned i=0;i<sizeof(guard);i++)CHECK(guard[i]==0xa5);}
    }
}
static void Mode7(const DoomXbandMenuArt *art) {
    int done;
    for(unsigned field=0;field<120;field++) {
        uint64_t ms=((uint64_t)field*1000+59)/60;
        unsigned matrix=DoomXbandMenuTransition(ms,0,&done);
        CHECK(matrix==(field>=93?218:32+2*field));CHECK(done==(field>=94));
        matrix=DoomXbandMenuTransition(ms,1,&done);
        CHECK(matrix==(field<20?218:field>=113?34:218-2*(field-20)));
        CHECK(done==(field>=113));
    }
    CHECK(DoomXbandMenuTransition(UINT64_MAX,0,&done)==218 && done);
    CHECK(DoomXbandMenuTransition(UINT64_MAX,1,&done)==34 && done);
    uint32_t settled[256*224],zoom[256*224];
    DoomXbandMenuView view={{0,3},15,0,0,100,0,218};
    CHECK(DoomXbandMenuDraw(art,&view,(uint8_t *)settled,256*4,256,224));
    view.blank=1;
    CHECK(DoomXbandMenuDraw(art,&view,(uint8_t *)zoom,256*4,256,224));
    for(unsigned i=0;i<256*224;i++)CHECK(zoom[i]==0xff000000u);
    view.blank=0;view.completed=1;
    CHECK(DoomXbandMenuDraw(art,&view,(uint8_t *)zoom,256*4,256,224));
    unsigned completion_pixels=0;for(unsigned i=0;i<256*224;i++)completion_pixels+=zoom[i]!=0xff000000u;
    CHECK(completion_pixels>100 && memcmp(zoom,settled,sizeof(zoom)));
    view.completed=0;
    for(unsigned matrix=32;matrix<=218;matrix+=2) {
        view.matrix=matrix;CHECK(DoomXbandMenuDraw(art,&view,(uint8_t *)zoom,256*4,256,224));
        /* The native OAM skull columns and left-hand highlight band do not
         * scale with the BG. This catches a whole-screen zoom substitute. */
        for(unsigned y=0;y<224;y++)for(unsigned x=0;x<64;x++)CHECK(zoom[y*256+x]==settled[y*256+x]);
        if(matrix==32)CHECK(memcmp(zoom,settled,sizeof(zoom)));
        if(matrix==218)CHECK(!memcmp(zoom,settled,sizeof(zoom)));
    }
    puts("Original Mode7 menu: all94 entrance matrix steps, exact settled frame and stationary cursor/highlight layer passed");
}
int main(int argc,char **argv) {
    CHECK(argc==2 || argc==4);uint8_t *rom=malloc(0x200000);CHECK(rom);Read(argv[1],rom,0x200000);
    DoomXbandMenuArt art;CHECK(DoomXbandMenuLoad(rom,0x200000,&art));
    DoomXbandMenuArt saved=art;CHECK(!DoomXbandMenuLoad(rom,1024,&art) && !memcmp(&saved,&art,sizeof(art)));
    if(argc==4){Golden(argv[3],"MenuSkulls",art.skulls,sizeof(art.skulls));Golden(argv[3],"StatNum",art.digits,sizeof(art.digits));}
    uint8_t guard[1282];memset(guard,0x55,sizeof(guard));size_t decoded=999;
    CHECK(!DoomXbandMenuDecode(rom+1702877,979,guard+1,1280,&decoded));
    CHECK(decoded==999);for(unsigned i=0;i<sizeof(guard);i++)CHECK(guard[i]==0x55);
    CHECK(DoomXbandMenuDecode(rom+1702877,980,guard+1,1280,&decoded) && decoded==1280);
    CHECK(guard[0]==0x55 && guard[1281]==0x55);
    CHECK(!DoomXbandMenuDecode(rom+2074711,164,guard+1,255,&decoded));
    Controls();Malformed(rom);Mode7(&art);Canvas(&art,256,224);Canvas(&art,398,224);Canvas(&art,512,448);Canvas(&art,1368,896);
    if(argc==4)Preview(argv[2],&art);
    puts("Original voting art: ROM RLC digits/Eclipse skulls, red font/base palette, guarded normal/wide/HD screens and keyboard/controller selection passed");
    free(rom);return 0;
}

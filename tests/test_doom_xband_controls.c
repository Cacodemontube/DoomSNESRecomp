#include "doom_xband_controls.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void) {
    CHECK(DoomXbandPadRaw(1)==0x8000 && DoomXbandPadRaw(2)==0x4000);
    CHECK(DoomXbandPadRaw(16)==0x800 && DoomXbandPadRaw(128)==0x100);
    CHECK(DoomXbandPadRaw(4095)==0xfff0 && DoomXbandPadRaw(0xf000)==0);
    DoomXbandTickInput a=DoomXbandPadConvert(0x0800,NULL,7);
    CHECK(a.joy==0 && a.mouse_x==0 && a.mouse_y==1920 && a.weapon_built==7);
    a=DoomXbandPadConvert(0x8400,&a,0);CHECK((int16_t)a.mouse_y==-2880);
    a=DoomXbandPadConvert(0x0100,NULL,0);CHECK((int16_t)a.mouse_x==-320);
    a=DoomXbandPadConvert(0x0100,&a,0);CHECK((int16_t)a.mouse_x==-640);
    a=DoomXbandPadConvert(0x0100,&a,0);CHECK((int16_t)a.mouse_x==-960);
    a=DoomXbandPadConvert(0x0100,&a,0);CHECK((int16_t)a.mouse_x==-1024);
    a=DoomXbandPadConvert(0x0200,&a,0);CHECK(a.mouse_x==320); /* Reversal restarts acceleration. */
    a=DoomXbandPadConvert(0,&a,0);CHECK(a.mouse_x==0 && a.mouse_y==0);
    for(unsigned i=0;i<5;i++)a=DoomXbandPadConvert(0x8200,&a,0);
    CHECK(a.mouse_x==1280);
    a=DoomXbandPadConvert(0x8020,&a,0);CHECK(a.mouse_x==2880 && a.joy==0x8020);
    a=DoomXbandPadConvert(0x0200,&a,0);CHECK(a.mouse_x==320);
    a=DoomXbandPadConvert(0x0f00,NULL,0);CHECK(a.mouse_x==320 && a.mouse_y==1920);
    DoomXbandTickInput b={0};
    for(unsigned i=0;i<1000;i++) {
        a=DoomXbandPadConvert(0x0100,&a,0);b=DoomXbandPadConvert(0x0200,&b,0);
        CHECK((int16_t)a.mouse_x<0 && (int16_t)b.mouse_x>0);
    }
    puts("Pad controls: SNES bit order, native movement speeds, turn acceleration/reversal/clamps, strafe transition and independent actor history passed");
    return 0;
}

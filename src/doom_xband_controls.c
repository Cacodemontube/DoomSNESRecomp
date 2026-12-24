#include "doom_xband_controls.h"
uint16_t DoomXbandPadRaw(uint16_t runner) {
    unsigned raw=0;for(unsigned i=0;i<12;i++)if(runner&(1u<<i))raw|=1u<<(15-i);
    return (uint16_t)raw;
}
static int Half(int value){return value>=0?value/2:-((-value+1)/2);}
DoomXbandTickInput DoomXbandPadConvert(uint16_t raw,const DoomXbandTickInput *previous,uint16_t built) {
    int old=previous?(int16_t)previous->mouse_x:0;
    unsigned oldjoy=previous?previous->joy:0;
    int x=0,y=0,limit=0;
    if(raw&0x30){x=1920;limit=1920;old=0;}
    else {
        if(oldjoy&0x30)old=0;
        if(raw&0x100){x=-320;limit=-1024;}
        if(raw&0x200){x=320;limit=1024;}
    }
    if(raw&0x400)y=-1920;
    if(raw&0x800)y=1920;
    if(raw&0x8000) {
        y+=Half(y);
        if(raw&0x30)x+=Half(x);
        else {x+=Half(Half(x));limit=x<0?-1280:1280;}
    }
    if(x && !((raw&0x8000) && (raw&0x30)) && (x<0)==(old<0)) {
        x+=old;
        if(limit<0 && x<limit)x=limit;
        if(limit>0 && x>limit)x=limit;
    }
    DoomXbandTickInput result={(uint16_t)(raw&~0x0f00u),(uint16_t)x,(uint16_t)y,built};
    return result;
}

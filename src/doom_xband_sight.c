#include "doom_xband_sight.h"
#include "doom_xband_engine.h"
#include "doom_xband_private.h"
#include "snes/superfx.h"
#include <stdlib.h>
#include <string.h>
static unsigned BytesWord(const unsigned char *p){return p[0]|(unsigned)p[1]<<8;}
static unsigned Word(const SuperFx *fx,unsigned p){return superfx_ram_peek(fx,(uint16_t)p)|(unsigned)superfx_ram_peek(fx,(uint16_t)(p+1))<<8;}
static int Object(unsigned p){return p>=0x5a8e && p<0x6966 && (p-0x5a8e)%38==0;}
static int Fixed(unsigned p){return p>=0x6966 && p<0x6f06 && (p-0x6966)%8==0;}
static int Link(unsigned p){return Object(p)||Fixed(p);}
static void Put(uint8_t *ram,unsigned p,unsigned v){ram[p]=(uint8_t)v;ram[p+1]=(uint8_t)(v>>8);}
static void Complete(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;*(int *)context=1;
    /* Stop this private utility before targeting stage 3 can advance the
     * world. Redirect prevents executing that stage's first instruction. */
    fx->sfr&=(uint16_t)~0x20u;superfx_hook_redirect(fx,(uint16_t)pc);
}
static int FixedSector(const SuperFx *fx,unsigned target,unsigned *out) {
    unsigned count=Word(fx,0x9a);if(!count || count>205)return 0;
    for(unsigned sector=0;sector<count;sector++) {
        unsigned p=Word(fx,0x3080+sector*14+12);
        for(unsigned n=0;p && n<280;n++) {
            if(!Link(p))return 0;
            if(p==target){*out=sector;return 1;}
            p=Word(fx,p);
        }
        if(p)return 0;
    }
    return 0;
}
static const uint8_t *FixedCoordinates(const SuperFx *fx,unsigned target) {
    unsigned bank=superfx_ram_peek(fx,0x98),address=Word(fx,target+6);
    if(bank<0x40 || bank>=0x60 || address>65532)return NULL;
    unsigned offset=((bank-0x40)<<16)|address;
    return offset+4<=fx->rom_size?fx->rom+offset:NULL;
}
typedef struct SightBounds { int eye,z,height; } SightBounds;
static void Bounds(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;const SightBounds *b=context;
    const unsigned address[3]={0x184,0x188,0x186};
    const int value[3]={b->eye,2*(b->z-b->eye),2*(b->z+b->height-b->eye)};
    for(unsigned n=0;n<3;n++)for(unsigned i=0;i<2;i++) {
        unsigned p=address[n]+i;uint8_t byte=(uint8_t)((unsigned)value[n]>>(i*8));
        fx->ram[p]=byte;if(fx->ramcl && fx->ramar==p)fx->ramdr=byte;
    }
}
static int Sight(const SuperFx *fx,unsigned source,unsigned target,int *out,int height) {
    static const uint8_t entry[]={0xa0,0x7e,0x3d,0x40,0x3f,0xdf,0xf0,0x7f,0x17,0x3e,0xa0,0xbc};
    static const uint8_t end[]={0xfb,0x7f,0x17,0x02,0xa1,0x22,0xdb,0x4b};
    if(!out || !DoomXbandEngineSupported(fx) || !Object(source) || !Link(target) || source==target ||
       Word(fx,source)==65535 || Word(fx,target)==65535 ||
       memcmp(fx->rom+0x145c,entry,sizeof(entry)) || memcmp(fx->rom+0x16ec,end,sizeof(end)))return 0;
    if((Object(target) && (int16_t)Word(fx,target+32)<=0) || !(superfx_ram_peek(fx,target+4)&0x20)){*out=0;return 1;}
    uint8_t *ram=malloc(65536);if(!ram)return 0;
    for(unsigned i=0;i<65536;i++)ram[i]=superfx_ram_peek(fx,(uint16_t)i);
    /* Native sight uses per-line generation stamps. Begin its private pass
     * with a clean generation, independent of either view's prior work. */
    memset(ram+0x51d2,0,1118*2);Put(ram,0x18,0);
    if(Fixed(target)) {
        unsigned sector,proxy=source==0x6940?0x691a:0x6940;
        const uint8_t *xy=FixedCoordinates(fx,target);
        if(!xy || !FixedSector(fx,target,&sector)){free(ram);return 0;}
        /* Native sight expects a movable target layout. This private proxy
         * carries the fixed prop's actual ROM coordinates and current floor;
         * no live slot is allocated or changed. */
        memset(ram+proxy,0,38);memcpy(ram+proxy+8,xy,2);memcpy(ram+proxy+12,xy+2,2);
        Put(ram,proxy+14,Word(fx,0x3080+sector*14+2));Put(ram,proxy+32,100);
        target=proxy;
    }
    Put(ram,0x1780,source);Put(ram,0x1782,0);Put(ram,source+34,target);
    SuperFx *copy=superfx_create(fx->rom,fx->rom_size,ram,65536);if(!copy){free(ram);return 0;}
    int completed=0,ok=superfx_set_pc_hook(copy,0x96ec,Complete,&completed);
    SightBounds bounds={(int16_t)Word(fx,source+14)+(int16_t)Word(fx,0x30),(int16_t)BytesWord(ram+target+14),height};
    if(ok && height) {
        static const uint8_t boundary[]={0xf9,0x82,0x71,0x3d,0xac,0x3e};
        ok=!memcmp(fx->rom+0x14b2,boundary,sizeof(boundary)) && superfx_set_pc_hook(copy,0x94b2,Bounds,&bounds);
    }
    if(ok) {
        DoomXbandPrivateStart(copy,0x945c);
        superfx_sync(copy,1000000);
        ok=completed && !superfx_is_running(copy);
        if(ok)*out=Word(copy,source+34)==target;
    }
    superfx_destroy(copy);free(ram);return ok;
}
int DoomXbandSight(const SuperFx *fx,unsigned source,unsigned target,int *out){return Sight(fx,source,target,out,0);}
static int Run(SuperFx *fx,unsigned entry,int *completed) {
    superfx_reset(fx);*completed=0;superfx_set_reg(fx,11,0xc5fc);
    DoomXbandPrivateStart(fx,(uint16_t)entry);
    superfx_sync(fx,1000000);return *completed && !superfx_is_running(fx);
}
int DoomXbandTargetBuild(const SuperFx *fx,unsigned source,unsigned target,DoomXbandTarget *out) {
    static const uint8_t builder[]={0x3d,0xa2,0x11,0x3d,0xa3,0x12,0x3d,0xac,0x07,0x3d,0xad,0x08};
    static const uint8_t gun[]={0xfd,0xa0,0x00,0xf9,0xd9,0x00,0xfa,0x80,0x71};
    static const uint8_t sine[]={0,0,0xc9,0,0x92,1,0x5b,2};
    if(!out || !DoomXbandEngineSupported(fx) || Word(fx,0x18c)!=source ||
       memcmp(fx->rom+0x4604,builder,sizeof(builder)) || memcmp(fx->rom+0x929,gun,sizeof(gun)) ||
       memcmp(fx->rom+0xae4d1,sine,sizeof(sine)))return 0;
    if(!Link(target) || target==source)return 0;
    DoomXbandTarget result={0};
    if((Object(target) && ((int16_t)Word(fx,target+32)<=0 || Word(fx,target)==65535)) ||
       (superfx_ram_peek(fx,target+4)&0xa0)!=0xa0){*out=result;return 1;}
    unsigned sector=0;
    if(Object(target))sector=superfx_ram_peek(fx,target+22);
    else if(!Fixed(target) || !FixedSector(fx,target,&sector))return 0;
    if(sector>=Word(fx,0x9a) || sector>=205)return 0;
    uint8_t *ram=malloc(65536);if(!ram)return 0;
    for(unsigned i=0;i<65536;i++)ram[i]=superfx_ram_peek(fx,(uint16_t)i);
    /* Cosmetic marine poses must never alter native aiming spans. */
    if(Object(target) && ram[target+5]==0)ram[target+23]=15;
    memset(ram+0x9a30,0,28*26);
    unsigned index=(0x200-((Word(fx,source+20)>>5)&~1u))&0x7fe;
    Put(ram,0x0e,fx->rom[0xae4d1+index]|(unsigned)fx->rom[0xae4d2+index]<<8);
    Put(ram,0x10,fx->rom[0xae6d1+index]|(unsigned)fx->rom[0xae6d2+index]<<8);
    Put(ram,0x22,Word(fx,source+8));Put(ram,0x24,Word(fx,source+12));
    Put(ram,0x26,Word(fx,source+14)+Word(fx,0x30));Put(ram,0x28,Word(fx,source+20));
    Put(ram,0xd80,0x3080+sector*14);Put(ram,0xd82,0x8000);
    Put(ram,0x3080+sector*14+12,target);Put(ram,target,0);
    SuperFx *copy=superfx_create(fx->rom,fx->rom_size,ram,65536);if(!copy){free(ram);return 0;}
    int completed=0,ok=superfx_set_pc_hook(copy,0xc5fc,Complete,&completed) && Run(copy,0xc604,&completed);
    if(ok && Word(copy,0xda)) {
        unsigned vobj=Word(copy,0xda);
        if(vobj!=0x9a30 || Word(copy,vobj+4)!=target)ok=0;
        else {
            int visible=0;
            ok=Sight(fx,source,target,&visible,superfx_ram_peek(copy,(uint16_t)(vobj+14)));
            if(!ok || !visible){superfx_destroy(copy);free(ram);if(ok)*out=result;return ok;}
            /* BSP/portal visibility was checked above; this private object
             * needs no pixel rasterization to set its drawn flag. */
            ram[vobj+20]=1;
            ok=Run(copy,0x8929,&completed);
            if(ok && Word(copy,0x7180)==vobj) {
                result.present=1;
                for(unsigned i=0;i<sizeof(result.object);i++)result.object[i]=superfx_ram_peek(copy,(uint16_t)(vobj+i));
                for(unsigned i=0;i<sizeof(result.list);i++)result.list[i]=superfx_ram_peek(copy,(uint16_t)(0x7180+i));
            } else if(ok)ok=0;
        }
    }
    superfx_destroy(copy);free(ram);if(ok)*out=result;return ok;
}
static int NearForward(const SuperFx *fx,unsigned source,unsigned target) {
    int16_t x,y;
    if(Object(target)){x=(int16_t)Word(fx,target+8);y=(int16_t)Word(fx,target+12);}
    else {
        const uint8_t *xy=FixedCoordinates(fx,target);if(!xy)return 1;
        x=(int16_t)BytesWord(xy);y=(int16_t)BytesWord(xy+2);
    }
    int16_t dx=(int16_t)((uint16_t)x-Word(fx,source+8)),dy=(int16_t)((uint16_t)y-Word(fx,source+12));
    unsigned index=(0x200-((Word(fx,source+20)>>5)&~1u))&0x7fe;
    int16_t sin=(int16_t)BytesWord(fx->rom+0xae4d1+index),cos=(int16_t)BytesWord(fx->rom+0xae6d1+index);
    int16_t depth=(int16_t)((uint16_t)((uint32_t)((int32_t)dx*sin)>>15)+
                             (uint16_t)((uint32_t)((int32_t)dy*cos)>>15));
    return depth>=4 && depth<7168;
}
int DoomXbandTargetsBuild(const SuperFx *fx,unsigned source,unsigned flags,DoomXbandTargets *out) {
    static const uint8_t sine[]={0,0,0xc9,0,0x92,1,0x5b,2};
    if(!out || !DoomXbandEngineSupported(fx) || !Object(source) || Word(fx,0x18c)!=source ||
       (flags!=0xa0 && flags!=0xe0) || memcmp(fx->rom+0xae4d1,sine,sizeof(sine)))return 0;
    DoomXbandTarget selected[DOOM_XBAND_TARGET_CAPACITY];unsigned count=0;
    for(unsigned p=0x5a8e;p<0x6f06;p+=p<0x6966?38:8) {
        if(p==source || (Object(p) && Word(fx,p)==65535) ||
           (superfx_ram_peek(fx,p+4)&flags)!=flags || !NearForward(fx,source,p))continue;
        DoomXbandTarget candidate;if(!DoomXbandTargetBuild(fx,source,p,&candidate))return 0;
        if(!candidate.present)continue;
        unsigned at=0,distance=BytesWord(candidate.list+4);
        while(at<count && BytesWord(selected[at].list+4)<=distance)at++;
        if(at>=DOOM_XBAND_TARGET_CAPACITY)continue;
        unsigned end=count<DOOM_XBAND_TARGET_CAPACITY?count:DOOM_XBAND_TARGET_CAPACITY-1;
        while(end>at){selected[end]=selected[end-1];end--;}
        selected[at]=candidate;if(count<DOOM_XBAND_TARGET_CAPACITY)count++;
    }
    DoomXbandTargets result={0};result.count=count;
    for(unsigned i=0;i<count;i++) {
        memcpy(result.objects+i*26,selected[i].object,26);
        Put(result.objects+i*26,2,i+1<count?0x9a30+(i+1)*26:0);
        memcpy(result.list+i*6,selected[i].list,6);Put(result.list,i*6,0x9a30+i*26);
    }
    *out=result;return 1;
}

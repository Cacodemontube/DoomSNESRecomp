#include "doom_xband_bus.h"
#include "doom_projection.h"
#include "snes/superfx.h"
#include <string.h>

/* The GSU renders a third of the 216x144 view at a time. At _RLMisc the
 * last third is still waiting for the SNES to transfer it to VRAM. A private
 * simulation doesn't draw, so its tile bytes are still from level setup.
 * Retain just the nine visible 8x144 columns in the display core. The two
 * unused tile rows at each 160-line stride contain unrelated game data. */
void DoomXbandPublishView(SuperFx *display,const SuperFx *view) {
    enum { Base=0x400, Columns=DOOM_VIEW_WIDTH/(3*8), Stride=20*64, Visible=DOOM_VIEW_HEIGHT*8 };
    unsigned start=0;
    for(unsigned col=0;col<Columns;col++) {
        unsigned tile=Base+col*Stride;
        memcpy(display->ram+start,view->ram+start,tile-start);
        start=tile+Visible;
    }
    memcpy(display->ram+start,view->ram+start,65536-start);
    if(display->ramcl) {
        unsigned a=display->ramar;
        if(a<Base || a>=start || (a-Base)%Stride>=Visible)display->ramdr=display->ram[a];
    }
}

static uint8_t Read(SuperFx *fx,uint32_t a,uint8_t value,void *context) {
    (void)fx;DoomXbandBus *b=context;const DoomXbandEngineState *s=b->state;
    if(a>=0x1f0 && a<0x1f8)return b->input[a-0x1f0];
    if(s->active==s->local_view)return value;
    const DoomXbandPlayerContext *p=&s->players[s->local_view];
    if(a>=0x1a && a<0x22)return p->messages[a-0x1a];
    if(a>=0x2a && a<0x68)return p->player_weapon[a-0x2a];
    if(a>=0x1d0 && a<0x1ec)return p->hud[a-0x1d0];
    if(a==0x18c)return (uint8_t)p->object;
    if(a==0x18d)return (uint8_t)(p->object>>8);
    return value;
}
static bool Write(SuperFx *fx,uint32_t a,uint8_t value,void *context) {
    (void)fx;DoomXbandBus *b=context;
    if(a<0x1f0 || a>=0x1f8)return false;
    b->input[a-0x1f0]=value;b->writes++;return true;
}
int DoomXbandBusAttach(DoomXbandBus *b,SuperFx *fx,const DoomXbandEngineState *s) {
    if(!b || !s || s->active>1 || s->local_view>1 || !DoomXbandEngineSupported(fx) ||
       fx->cpu_ram_read || fx->cpu_ram_write)return 0;
    memset(b,0,sizeof(*b));b->fx=fx;b->state=s;
    for(unsigned i=0;i<8;i++)b->input[i]=superfx_ram_peek(fx,(uint16_t)(0x1f0+i));
    superfx_set_cpu_ram_adapter(fx,Read,Write,b);return 1;
}
void DoomXbandBusDetach(DoomXbandBus *b) {
    if(!b)return;
    if(b->fx && b->fx->cpu_ram_context==b) {
        superfx_set_cpu_ram_adapter(b->fx,NULL,NULL,NULL);
        /* Hand the newest CPU input back to native single-player ownership. */
        for(unsigned i=0;i<8;i++) {
            unsigned a=0x1f0+i;b->fx->ram[a]=b->input[i];
            if(b->fx->ramcl && b->fx->ramar==a)b->fx->ramdr=b->input[i];
        }
    }
    memset(b,0,sizeof(*b));
}
int DoomXbandBusSample(const DoomXbandBus *b,DoomXbandTickInput *out) {
    if(!b || !b->fx || !out)return 0;
    const uint8_t *p=b->input;
    *out=(DoomXbandTickInput){(uint16_t)(p[0]|(unsigned)p[1]<<8),
        (uint16_t)(p[2]|(unsigned)p[3]<<8),(uint16_t)(p[4]|(unsigned)p[5]<<8),
        (uint16_t)(p[6]|(unsigned)p[7]<<8)};
    return 1;
}

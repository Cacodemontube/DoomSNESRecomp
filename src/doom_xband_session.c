#include "doom_xband_session.h"
#include "crc32.h"
#include <stdlib.h>
#include <string.h>
typedef struct Input {
    uint64_t tick;
    DoomXbandCommand value;
    unsigned fields,valid;
} Input;
typedef struct Digest { uint64_t tick;uint32_t crc;unsigned valid; } Digest;
enum { History=DOOM_XBAND_INPUT_WINDOW+1 };
struct DoomXbandSession {
    DoomXbandSimulation *simulation;
    uint64_t id,base,next,sent_next,remote_next,acked;
    unsigned local,fault;
    Input input[2][DOOM_XBAND_INPUT_WINDOW];
    Digest world[History],remote_world[History];
    uint8_t scratch[DOOM_XBAND_SIMULATION_WIRE_SIZE];
};
static void Write16(uint8_t *p,uint16_t v) {p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static uint16_t Read16(const uint8_t *p) {return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static void Write32(uint8_t *p,uint32_t v) {for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t Read32(const uint8_t *p) {return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void Write64(uint8_t *p,uint64_t v) {for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t Read64(const uint8_t *p) {uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static Input *Slot(DoomXbandSession *s,unsigned player,uint64_t tick) {return &s->input[player][tick%DOOM_XBAND_INPUT_WINDOW];}
static const Input *Find(const DoomXbandSession *s,unsigned player,uint64_t tick) {
    const Input *p=&s->input[player][tick%DOOM_XBAND_INPUT_WINDOW];
    return p->valid && p->tick==tick?p:NULL;
}
static int Same(const Input *p,const DoomXbandCommand *v,unsigned fields) {
    return p->fields==fields && p->value.native.joy==v->native.joy && p->value.native.mouse_x==v->native.mouse_x &&
        p->value.native.mouse_y==v->native.mouse_y && p->value.native.weapon_built==v->native.weapon_built &&
        p->value.yaw==v->yaw && p->value.weapon==v->weapon && p->value.flags==v->flags;
}
static DoomXbandInputResult Classify(const DoomXbandSession *s,unsigned player,uint64_t tick,
                                     const DoomXbandCommand *value,unsigned fields) {
    if(tick==UINT64_MAX || tick<s->base || !fields || fields>15)return DOOM_XBAND_INPUT_INVALID;
    if(tick>=s->next && tick-s->next>=DOOM_XBAND_INPUT_WINDOW)return DOOM_XBAND_INPUT_WINDOW_FULL;
    const Input *previous=Find(s,player,tick);
    if(previous)return Same(previous,value,fields)?DOOM_XBAND_INPUT_DUPLICATE:DOOM_XBAND_INPUT_CONFLICT;
    return tick<s->next?DOOM_XBAND_INPUT_STALE:DOOM_XBAND_INPUT_ACCEPTED;
}
static uint64_t Contiguous(const DoomXbandSession *s,unsigned player,uint64_t from) {
    while(from!=UINT64_MAX && Find(s,player,from))from++;
    return from;
}
static int RecordWorld(DoomXbandSession *s) {
    if(!DoomXbandSimulationSave(s->simulation,s->scratch,sizeof(s->scratch)))return 0;
    Digest *d=&s->world[s->next%History];
    *d=(Digest){s->next,Read32(s->scratch+DOOM_XBAND_SIMULATION_WIRE_SIZE-4),1};
    const Digest *remote=&s->remote_world[s->next%History];
    return !remote->valid || remote->tick!=s->next || remote->crc==d->crc;
}
DoomXbandSession *DoomXbandSessionCreate(DoomXbandSimulation *simulation,unsigned local,uint64_t id) {
    const DoomXbandEngineState *state=DoomXbandSimulationState(simulation);
    if(!state || local>1 || !id || state->ticks==UINT64_MAX)return NULL;
    DoomXbandSession *s=calloc(1,sizeof(*s));if(!s)return NULL;
    s->simulation=simulation;s->local=local;s->id=id;
    s->base=s->next=s->sent_next=s->remote_next=s->acked=state->ticks;
    if(!RecordWorld(s)){free(s);return NULL;}return s;
}
void DoomXbandSessionDestroy(DoomXbandSession *s) {
    if(s){DoomXbandSimulationDestroy(s->simulation);free(s);}
}
static void Encode(const DoomXbandSession *s,const Input *input,uint8_t *out) {
    memset(out,0,DOOM_XBAND_INPUT_WIRE_SIZE);memcpy(out,"DXI2",4);
    Write64(out+4,s->id);Write64(out+12,input->tick);Write64(out+20,s->remote_next);
    out[28]=(uint8_t)s->local;out[29]=(uint8_t)input->fields;
    out[30]=input->value.flags;out[31]=input->value.weapon;
    Write16(out+32,input->value.native.joy);Write16(out+34,input->value.native.mouse_x);
    Write16(out+36,input->value.native.mouse_y);Write16(out+38,input->value.native.weapon_built);
    Write16(out+40,(uint16_t)input->value.yaw);
    Write64(out+44,s->next);Write32(out+52,s->world[s->next%History].crc);
    Write32(out+56,crc32_compute(out,56));
}
DoomXbandInputResult DoomXbandSessionCommand(DoomXbandSession *s,uint64_t tick,
    const DoomXbandCommand *value,unsigned fields,uint8_t out[DOOM_XBAND_INPUT_WIRE_SIZE]) {
    if(!s || s->fault || !DoomXbandCommandValid(value) || !out)return DOOM_XBAND_INPUT_INVALID;
    DoomXbandInputResult result=Classify(s,s->local,tick,value,fields);
    if(result<=0)return result;
    if(tick>=s->acked && tick-s->acked>=DOOM_XBAND_INPUT_WINDOW)return DOOM_XBAND_INPUT_WINDOW_FULL;
    Input *p=Slot(s,s->local,tick);
    if(result==DOOM_XBAND_INPUT_ACCEPTED)*p=(Input){tick,*value,fields,1};
    s->sent_next=Contiguous(s,s->local,s->sent_next);Encode(s,p,out);return result;
}
DoomXbandInputResult DoomXbandSessionSubmit(DoomXbandSession *s,uint64_t tick,
    const DoomXbandTickInput *value,unsigned fields,uint8_t out[DOOM_XBAND_INPUT_WIRE_SIZE]) {
    if(!value)return DOOM_XBAND_INPUT_INVALID;
    DoomXbandCommand command={0};command.native=*value;
    return DoomXbandSessionCommand(s,tick,&command,fields,out);
}
int DoomXbandSessionResend(const DoomXbandSession *s,uint64_t tick,uint8_t out[DOOM_XBAND_INPUT_WIRE_SIZE]) {
    if(!s || s->fault || !out)return 0;
    const Input *p=Find(s,s->local,tick);if(!p)return 0;Encode(s,p,out);return 1;
}
DoomXbandInputResult DoomXbandSessionReceive(DoomXbandSession *s,const uint8_t *in,size_t size) {
    if(!s || s->fault || !in || size!=DOOM_XBAND_INPUT_WIRE_SIZE || memcmp(in,"DXI2",4) ||
       Read64(in+4)!=s->id || in[28]!=(s->local^1) || in[42] || in[43] ||
       Read32(in+56)!=crc32_compute(in,56))return DOOM_XBAND_INPUT_INVALID;
    uint64_t tick=Read64(in+12),ack=Read64(in+20),world_tick=Read64(in+44);
    DoomXbandCommand value={{Read16(in+32),Read16(in+34),Read16(in+36),Read16(in+38)},
        (int16_t)Read16(in+40),in[31],in[30]};
    if(!DoomXbandCommandValid(&value))return DOOM_XBAND_INPUT_INVALID;
    DoomXbandInputResult result=Classify(s,s->local^1,tick,&value,in[29]);
    if(result<0)return result;
    if(ack<s->base || ack>s->sent_next || world_tick<s->base)return DOOM_XBAND_INPUT_INVALID;
    if(world_tick>s->next && world_tick-s->next>DOOM_XBAND_INPUT_WINDOW)return DOOM_XBAND_INPUT_WINDOW_FULL;
    uint32_t crc=Read32(in+52);
    const Digest *ours=&s->world[world_tick%History],*previous=&s->remote_world[world_tick%History];
    if((ours->valid && ours->tick==world_tick && ours->crc!=crc) ||
       (previous->valid && previous->tick==world_tick && previous->crc!=crc)) {
        s->fault=1;return DOOM_XBAND_INPUT_DESYNC;
    }
    if(result==DOOM_XBAND_INPUT_ACCEPTED)*Slot(s,s->local^1,tick)=(Input){tick,value,in[29],1};
    /* Older digests cannot evict a newer deferred comparison in the ring. */
    Digest *d=&s->remote_world[world_tick%History];
    if(!d->valid || d->tick<=world_tick)*d=(Digest){world_tick,crc,1};
    if(ack>s->acked)s->acked=ack;
    s->remote_next=Contiguous(s,s->local^1,s->remote_next);return result;
}
int DoomXbandSessionAdvance(DoomXbandSession *s) {
    if(!s || s->fault || s->next==UINT64_MAX)return -1;
    if(DoomXbandEngineRoundEnded(DoomXbandSimulationState(s->simulation)))return 0;
    const Input *a=Find(s,0,s->next),*b=Find(s,1,s->next);if(!a || !b)return 0;
    DoomXbandCommand input[2]={a->value,b->value};unsigned fields=a->fields>b->fields?a->fields:b->fields;
    if(!DoomXbandSimulationCommands(s->simulation,input,fields)){s->fault=1;return -1;}
    s->next++;
    if(!RecordWorld(s)){s->fault=1;return -1;}return 1;
}
uint64_t DoomXbandSessionNextTick(const DoomXbandSession *s) {return s?s->next:0;}
uint64_t DoomXbandSessionAckedLocal(const DoomXbandSession *s) {return s?s->acked:0;}
uint64_t DoomXbandSessionRemoteNext(const DoomXbandSession *s) {return s?s->remote_next:0;}
uint32_t DoomXbandSessionWorldCrc(const DoomXbandSession *s) {return s?s->world[s->next%History].crc:0;}
const DoomXbandEngineState *DoomXbandSessionState(const DoomXbandSession *s) {return s?DoomXbandSimulationState(s->simulation):NULL;}
const struct SuperFx *DoomXbandSessionCore(const DoomXbandSession *s) {return s?DoomXbandSimulationCore(s->simulation):NULL;}
uint64_t DoomXbandSessionFields(const DoomXbandSession *s) {return s?DoomXbandSimulationFields(s->simulation):0;}
const struct SuperFx *DoomXbandSessionView(DoomXbandSession *s,int animated) {
    return s && !s->fault?DoomXbandSimulationView(s->simulation,s->local,animated):NULL;
}
int DoomXbandSessionSaveWorld(const DoomXbandSession *s,uint8_t *out,size_t capacity) {
    return s && !s->fault?DoomXbandSimulationSave(s->simulation,out,capacity):0;
}
DoomXbandSession *DoomXbandSessionRestore(const struct SuperFx *source,const uint8_t *wire,size_t size,
    unsigned local,uint64_t id) {
    if(local>1 || !id)return NULL;
    DoomXbandSimulation *simulation=DoomXbandSimulationRestore(source,wire,size);if(!simulation)return NULL;
    DoomXbandSession *s=DoomXbandSessionCreate(simulation,local,id);
    if(!s)DoomXbandSimulationDestroy(simulation);
    return s;
}

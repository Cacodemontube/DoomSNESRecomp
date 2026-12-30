#include "doom_xband_link.h"
#include "snes/superfx.h"
#include "auth/rnet_sha256.h"
#include "crc32.h"
#include <stdlib.h>
#include <string.h>
enum { Chunk=1024,Chunks=(DOOM_XBAND_SIMULATION_WIRE_SIZE+Chunk-1)/Chunk,AckBytes=(Chunks+7)/8 };
/* V1.1 adds per-item timers and weapon claims to the synchronized world.
 * Refuse older peers before exchanging differently sized snapshots. */
enum { SimulationRevision=0xd4,CooperativeRevision=0xd3 };
enum { Hello=1,Seed=2,SeedAck=3,Ready=4,Start=5,Input=6,Ping=7,Bye=8,Reject=9,Finish=10,
    RematchReady=11,RematchStart=12,RematchAck=13,LevelReady=14,RoundVote=15 };
struct DoomXbandLink {
    struct DoomXbandLink *continuation;
    DoomXbandSession *session;
    SuperFx *source;
    DoomXbandLinkIO io;
    uint8_t key[32],seed[DOOM_XBAND_SIMULATION_WIRE_SIZE],ack[AckBytes];
    uint64_t id,now,last_rx,last_tx,last_progress,began;
    uint32_t rom_crc,level;
    unsigned role,delay,hello,chunk,startup_ms,pumped,mode;
    DoomXbandLinkState state;
    DoomXbandLinkError error;
    uint64_t finish_tick;
    uint32_t finish_crc;
    unsigned finish_seen;
    uint64_t round;
    unsigned rematch_local,rematch_remote,rematch_starting;
    unsigned next_local,next_remote,next_level,peer_level;
    unsigned vote_head,vote_count,round_vote_open;
    struct {unsigned size;uint8_t data[256];} vote_queue[16];
};
static uint16_t R16(const uint8_t *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t R32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t R64(const uint8_t *p){uint64_t n=0;for(unsigned i=0;i<8;i++)n|=(uint64_t)p[i]<<(i*8);return n;}
static void W16(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void W32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static void W64(uint8_t *p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(n>>(i*8));}
void DoomXbandLinkMac(const uint8_t key[32],const uint8_t *data,size_t size,uint8_t out[32]) {
    uint8_t pad[64],inner[32];rnet_sha256_ctx h;
    memset(pad,0x36,sizeof(pad));for(unsigned i=0;i<32;i++)pad[i]^=key[i];
    rnet_sha256_init(&h);rnet_sha256_update(&h,pad,64);rnet_sha256_update(&h,data,size);rnet_sha256_final(&h,inner);
    memset(pad,0x5c,sizeof(pad));for(unsigned i=0;i<32;i++)pad[i]^=key[i];
    rnet_sha256_init(&h);rnet_sha256_update(&h,pad,64);rnet_sha256_update(&h,inner,32);rnet_sha256_final(&h,out);
    memset(pad,0,sizeof(pad));memset(inner,0,sizeof(inner));
}
int DoomXbandLinkGuestHello(uint64_t id,const uint8_t key[32],const uint8_t *p,size_t size) {
    if(!id || !key || !p || size!=58 || memcmp(p,"DXL2",4) || R64(p+4)!=id ||
       p[12]!=1 || p[13]!=Hello || R16(p+14)!=10)return 0;
    uint8_t mac[32];DoomXbandLinkMac(key,p,size-32,mac);
    unsigned different=0;for(unsigned i=0;i<32;i++)different|=mac[i]^p[size-32+i];
    return !different;
}
static void Fail(DoomXbandLink *l,DoomXbandLinkError error){l->error=error;l->state=DOOM_XBAND_LINK_FAILED;}
static int Send(DoomXbandLink *l,unsigned type,const uint8_t *data,unsigned size) {
    uint8_t packet[DOOM_XBAND_LINK_PACKET_MAX];if(size>sizeof(packet)-48)return 0;
    memcpy(packet,"DXL2",4);W64(packet+4,l->id);packet[12]=(uint8_t)l->role;packet[13]=(uint8_t)type;W16(packet+14,size);
    if(size)memcpy(packet+16,data,size);
    DoomXbandLinkMac(l->key,packet,16+size,packet+16+size);
    if(l->io.send(l->io.context,packet,size+48)){Fail(l,DOOM_XBAND_LINK_IO);return 0;}return 1;
}
static DoomXbandLink *Create(uint64_t id,const uint8_t *key,const DoomXbandLinkIO *io,unsigned delay,uint64_t now) {
    if(!id || !key || !io || !io->send || !io->receive || delay>8)return NULL;
    unsigned nonzero=0;for(unsigned i=0;i<32;i++)nonzero|=key[i];if(!nonzero)return NULL;
    DoomXbandLink *l=calloc(1,sizeof(*l));if(!l)return NULL;
    l->id=id;l->io=*io;l->delay=delay;l->startup_ms=15000;l->now=l->last_rx=l->last_tx=l->last_progress=l->began=now;memcpy(l->key,key,32);return l;
}
int DoomXbandLinkStartupTimeout(DoomXbandLink *l,unsigned milliseconds) {
    if(!l || l->pumped || milliseconds<15000 || milliseconds>120000)return 0;
    l->startup_ms=milliseconds;return 1;
}
DoomXbandLink *DoomXbandLinkHost(DoomXbandSimulation *sim,uint64_t id,const uint8_t key[32],
    const DoomXbandLinkIO *io,unsigned delay,uint64_t now) {
    DoomXbandLink *l=Create(id,key,io,delay,now);if(!l)return NULL;
    if(!DoomXbandSimulationSave(sim,l->seed,sizeof(l->seed))){free(l);return NULL;}
    l->mode=DoomXbandSimulationState(sim)->mode;
    l->session=DoomXbandSessionCreate(sim,0,id);if(!l->session){free(l);return NULL;}return l;
}
DoomXbandLink *DoomXbandLinkGuest(const SuperFx *source,uint64_t id,const uint8_t key[32],
    const DoomXbandLinkIO *io,unsigned delay,uint64_t now) {
    return DoomXbandLinkGuestMode(source,id,key,io,delay,now,DOOM_XBAND_DEATHMATCH);
}
DoomXbandLink *DoomXbandLinkGuestMode(const SuperFx *source,uint64_t id,const uint8_t key[32],
    const DoomXbandLinkIO *io,unsigned delay,uint64_t now,unsigned mode) {
    if(mode>DOOM_XBAND_COOPERATIVE || !DoomXbandEngineSupported(source))return NULL;
    DoomXbandLink *l=Create(id,key,io,delay,now);if(!l)return NULL;l->role=1;
    uint8_t *ram=malloc(65536);if(!ram){free(l);return NULL;}
    for(unsigned i=0;i<65536;i++)ram[i]=superfx_ram_peek(source,(uint16_t)i);
    l->source=superfx_create(source->rom,source->rom_size,ram,65536);
    if(!l->source){free(ram);free(l);return NULL;}
    l->mode=mode;l->rom_crc=crc32_compute(source->rom,source->rom_size);l->level=R32(ram+0x7c);return l;
}
void DoomXbandLinkDestroy(DoomXbandLink *l) {
    if(!l)return;
    DoomXbandLinkDestroy(l->continuation);
    if(l->state!=DOOM_XBAND_LINK_CLOSED && l->state!=DOOM_XBAND_LINK_FAILED)Send(l,Bye,NULL,0);
    DoomXbandSessionDestroy(l->session);
    if(l->source){uint8_t *ram=l->source->ram;superfx_destroy(l->source);free(ram);}
    memset(l->key,0,32);free(l);
}
static int Running(DoomXbandLink *l) {
    l->state=DOOM_XBAND_LINK_PLAYING;l->last_progress=l->now;
    uint64_t base=DoomXbandSessionNextTick(l->session);
    const DoomXbandEngineState *world=DoomXbandSessionState(l->session);
    const uint8_t *hud=world->players[l->role].hud;
    DoomXbandTickInput neutral={0,0,0,(uint16_t)(hud[12]|(unsigned)hud[13]<<8)};
    uint8_t wire[DOOM_XBAND_INPUT_WIRE_SIZE];
    for(unsigned i=0;i<l->delay;i++) {
        if(base>UINT64_MAX-i || DoomXbandSessionSubmit(l->session,base+i,&neutral,3,wire)!=DOOM_XBAND_INPUT_ACCEPTED ||
           !Send(l,Input,wire,sizeof(wire))){Fail(l,DOOM_XBAND_LINK_SIMULATION);return 0;}
    }
    return 1;
}
static int CheckFinish(DoomXbandLink *l) {
    if(!l->finish_seen)return 1;
    uint64_t tick=DoomXbandSessionNextTick(l->session);
    int ended=DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session));
    if(!ended && tick<l->finish_tick)return 1;
    if(!ended || tick!=l->finish_tick || DoomXbandSessionWorldCrc(l->session)!=l->finish_crc) {
        Fail(l,DOOM_XBAND_LINK_SIMULATION);return 0;
    }
    return 1;
}
static int Restart(DoomXbandLink *l,uint64_t round) {
    if(l->round==UINT64_MAX || round!=l->round+1 || round>UINT64_MAX-l->id)return 0;
    DoomXbandSession *next=DoomXbandSessionRestore(DoomXbandSessionCore(l->session),l->seed,sizeof(l->seed),l->role,l->id+round);
    if(!next)return 0;
    DoomXbandSessionDestroy(l->session);l->session=next;l->round=round;
    l->finish_seen=0;l->finish_tick=0;l->finish_crc=0;
    l->rematch_local=l->rematch_remote=l->rematch_starting=0;
    l->next_local=l->next_remote=0;
    return Running(l);
}
static int Handle(DoomXbandLink *l,unsigned type,const uint8_t *p,unsigned size) {
    if(type==RoundVote && size>=48 && size<=256 && l->mode==DOOM_XBAND_DEATHMATCH &&
       l->state==DOOM_XBAND_LINK_PLAYING && DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session))) {
        /* The nested ballot MAC/id rejects stale prior-round or altered votes.
         * Bound buffering while the slower peer finishes its native fade. */
        if(l->vote_count<16) {
            unsigned slot=(l->vote_head+l->vote_count++)%16;
            l->vote_queue[slot].size=size;memcpy(l->vote_queue[slot].data,p,size);
        }
        return 1;
    }
    if(type==LevelReady && size==13 && (l->mode==DOOM_XBAND_COOPERATIVE || l->round_vote_open) && l->state==DOOM_XBAND_LINK_PLAYING) {
        if(R64(p)!=l->round || !DoomXbandLinkRoundConfirmed(l))return 1;
        if(R32(p+8)!=DoomXbandSessionWorldCrc(l->session) || p[12]>=27 || l->rematch_local || l->rematch_remote ||
           (l->next_local && l->next_level!=p[12]) || (l->next_remote && l->peer_level!=p[12])) {
            Fail(l,DOOM_XBAND_LINK_WORLD);return 1;
        }
        l->peer_level=p[12];l->next_remote=1;return 1;
    }
    if(type==Bye && !size){l->state=DOOM_XBAND_LINK_CLOSED;return 1;}
    if(type==Ping && !size)return 1;
    if(type==Reject && size==1 && p[0]>=DOOM_XBAND_LINK_ROM && p[0]<=DOOM_XBAND_LINK_PROTOCOL) {
        Fail(l,(DoomXbandLinkError)p[0]);return 1;
    }
    if(!l->role && type==Hello && size==10) {
        if(R32(p)!=R32(l->seed+8) || p[4]!=l->delay || p[5]!=(l->mode?CooperativeRevision:SimulationRevision) || R32(p+6)!=R32(l->seed+512+0x7c)) {
            uint8_t error=R32(p)!=R32(l->seed+8)?DOOM_XBAND_LINK_ROM:
                R32(p+6)!=R32(l->seed+512+0x7c)?DOOM_XBAND_LINK_WORLD:DOOM_XBAND_LINK_PROTOCOL;
            Send(l,Reject,&error,1);Fail(l,(DoomXbandLinkError)error);return 1;
        }
        l->hello=1;return 1;
    }
    if(!l->role && type==SeedAck && size==AckBytes && !(p[AckBytes-1]&0xfe)) {
        for(unsigned i=0;i<AckBytes;i++)l->ack[i]|=p[i];
        return 1;
    }
    if(l->role && type==Seed && size>=4 && R16(p)<Chunks && R16(p+2)==Chunks) {
        if(l->state!=DOOM_XBAND_LINK_SEED)return 1;
        unsigned chunk=R16(p),offset=chunk*Chunk,bytes=DOOM_XBAND_SIMULATION_WIRE_SIZE-offset;
        if(bytes>Chunk)bytes=Chunk;
        if(size!=bytes+4)return 0;
        if(l->ack[chunk/8]&(1u<<(chunk%8))) {
            if(memcmp(l->seed+offset,p+4,bytes))Fail(l,DOOM_XBAND_LINK_WORLD);
        } else {memcpy(l->seed+offset,p+4,bytes);l->ack[chunk/8]|=(uint8_t)(1u<<(chunk%8));}
        unsigned count=0;for(unsigned i=0;i<Chunks;i++)count+=(l->ack[i/8]>>(i%8))&1;
        if(count==Chunks) {
            l->session=DoomXbandSessionRestore(l->source,l->seed,sizeof(l->seed),1,l->id);
            if(!l->session)Fail(l,DOOM_XBAND_LINK_WORLD);
            else if(DoomXbandSessionState(l->session)->mode!=l->mode) {
                DoomXbandSessionDestroy(l->session);l->session=NULL;Fail(l,DOOM_XBAND_LINK_PROTOCOL);
            } else l->state=DOOM_XBAND_LINK_READY;
        }
        return 1;
    }
    if(!l->role && type==Ready && size==12) {
        if(R32(p)!=R32(l->seed+sizeof(l->seed)-4) || R64(p+4)!=R64(l->seed+32+8)) {
            Fail(l,DOOM_XBAND_LINK_WORLD);return 1;
        }
        if(l->state!=DOOM_XBAND_LINK_PLAYING && !Running(l))return 1;
        Send(l,Start,p,size);return 1;
    }
    if(l->role && type==Start && size==12 && l->state>=DOOM_XBAND_LINK_READY) {
        if(R32(p)!=R32(l->seed+sizeof(l->seed)-4) || R64(p+4)!=R64(l->seed+32+8)) {
            Fail(l,DOOM_XBAND_LINK_WORLD);return 1;
        }
        if(l->state==DOOM_XBAND_LINK_READY)Running(l);
        return 1;
    }
    if(type==Input && size==DOOM_XBAND_INPUT_WIRE_SIZE) {
        if(l->state!=DOOM_XBAND_LINK_PLAYING)return 1; /* Retransmitted after Start. */
        if(R64(p+4)!=l->id+l->round)return 1; /* Late input from another round. */
        DoomXbandInputResult r=DoomXbandSessionReceive(l->session,p,size);
        if(r==DOOM_XBAND_INPUT_CONFLICT || r==DOOM_XBAND_INPUT_DESYNC || r==DOOM_XBAND_INPUT_INVALID)
            Fail(l,DOOM_XBAND_LINK_SIMULATION);
        return 1;
    }
    if(type==Finish && size==20 && l->state==DOOM_XBAND_LINK_PLAYING) {
        if(R64(p)!=l->round)return 1;
        uint64_t tick=R64(p+8),next=DoomXbandSessionNextTick(l->session);uint32_t crc=R32(p+16);
        if(tick<next || tick-next>DOOM_XBAND_INPUT_WINDOW ||
           (l->finish_seen && (l->finish_tick!=tick || l->finish_crc!=crc))) {
            Fail(l,DOOM_XBAND_LINK_SIMULATION);return 1;
        }
        l->finish_seen=1;l->finish_tick=tick;l->finish_crc=crc;CheckFinish(l);return 1;
    }
    if(type==RematchReady && size==8 && l->state==DOOM_XBAND_LINK_PLAYING) {
        if(R64(p)==l->round && DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session)))l->rematch_remote=1;
        return 1;
    }
    if(type==RematchStart && size==12 && l->role && l->state==DOOM_XBAND_LINK_PLAYING) {
        uint64_t round=R64(p);if(round<l->round)return 1;
        if(R32(p+8)!=R32(l->seed+sizeof(l->seed)-4)){Fail(l,DOOM_XBAND_LINK_WORLD);return 1;}
        if(round!=l->round) {
            if(!l->rematch_local || !DoomXbandLinkRoundConfirmed(l) || !Restart(l,round)){Fail(l,DOOM_XBAND_LINK_PROTOCOL);return 1;}
        } else if(!round)return 1;
        Send(l,RematchAck,p,size);return 1;
    }
    if(type==RematchAck && size==12 && !l->role && l->state==DOOM_XBAND_LINK_PLAYING) {
        uint64_t round=R64(p);if(round<=l->round)return 1;
        if(!l->rematch_starting || R32(p+8)!=R32(l->seed+sizeof(l->seed)-4) || !Restart(l,round))Fail(l,DOOM_XBAND_LINK_PROTOCOL);
        return 1;
    }
    return 0;
}
void DoomXbandLinkPump(DoomXbandLink *l,uint64_t now) {
    if(l)l->pumped=1;
    if(!l || l->state>=DOOM_XBAND_LINK_CLOSED)return;
    if(now<l->now)now=l->now;
    l->now=now;
    uint8_t packet[DOOM_XBAND_LINK_PACKET_MAX];
    for(unsigned n=0;n<128 && l->state<DOOM_XBAND_LINK_CLOSED;n++) {
        int bytes=l->io.receive(l->io.context,packet,sizeof(packet));
        if(bytes<0){Fail(l,DOOM_XBAND_LINK_IO);return;}if(!bytes)break;
        if(bytes<48 || bytes>(int)sizeof(packet) || memcmp(packet,"DXL2",4) || R16(packet+14)!=(unsigned)bytes-48)continue;
        DoomXbandLink *destination=l;
        if(R64(packet+4)!=l->id) {
            if(!l->continuation || R64(packet+4)!=l->continuation->id)continue;
            destination=l->continuation;
        }
        if(packet[12]!=(destination->role^1))continue;
        uint8_t mac[32];DoomXbandLinkMac(destination->key,packet,(size_t)bytes-32,mac);
        unsigned different=0;for(unsigned i=0;i<32;i++)different|=mac[i]^packet[bytes-32+(int)i];
        if(different)continue;
        destination->now=now;
        if(Handle(destination,packet[13],packet+16,(unsigned)bytes-48))destination->last_rx=now;
    }
    if(l->state>=DOOM_XBAND_LINK_CLOSED)return;
    if(l->continuation) {
        DoomXbandLink *next=l->continuation;
        DoomXbandLinkPump(next,now); /* Its receive callback is intentionally empty. */
        if(next->state>=DOOM_XBAND_LINK_CLOSED) {Fail(l,next->error?next->error:DOOM_XBAND_LINK_IO);return;}
        if(next->state==DOOM_XBAND_LINK_PLAYING) {
            DoomXbandLinkIO physical=l->io;
            DoomXbandSessionDestroy(l->session);
            if(l->source){uint8_t *ram=l->source->ram;superfx_destroy(l->source);free(ram);}
            /* Retire the old generation without sending Bye: the same pinned
             * transport now carries the next generation, including retries. */
            *l=*next;l->io=physical;free(next);return;
        }
    }
    if((l->state==DOOM_XBAND_LINK_PLAYING && (now-l->last_rx>=15000 ||
        (!DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session)) && now-l->last_progress>=15000))) ||
       (l->state!=DOOM_XBAND_LINK_PLAYING && now-l->began>=l->startup_ms)) {
        Fail(l,DOOM_XBAND_LINK_TIMEOUT);return;
    }
    if(now-l->last_tx<100)return;
    l->last_tx=now;
    if(l->state==DOOM_XBAND_LINK_PLAYING) {
        Send(l,Ping,NULL,0);
        if(DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session))) {
            uint8_t finish[20];W64(finish,l->round);W64(finish+8,DoomXbandSessionNextTick(l->session));W32(finish+16,DoomXbandSessionWorldCrc(l->session));Send(l,Finish,finish,sizeof(finish));
            if(l->next_local) {
                uint8_t ready[13];W64(ready,l->round);W32(ready+8,DoomXbandSessionWorldCrc(l->session));ready[12]=(uint8_t)l->next_level;
                Send(l,LevelReady,ready,sizeof(ready));
            }
            if(l->rematch_local){uint8_t ready[8];W64(ready,l->round);Send(l,RematchReady,ready,sizeof(ready));}
            if(!l->role && l->rematch_local && l->rematch_remote && DoomXbandLinkRoundConfirmed(l)) {
                if(l->round==UINT64_MAX || l->round+1>UINT64_MAX-l->id){Fail(l,DOOM_XBAND_LINK_PROTOCOL);return;}
                l->rematch_starting=1;uint8_t start[12];W64(start,l->round+1);W32(start+8,R32(l->seed+sizeof(l->seed)-4));Send(l,RematchStart,start,sizeof(start));
            }
        }
        uint64_t first=DoomXbandSessionAckedLocal(l->session),last=DoomXbandSessionNextTick(l->session);
        if(last<=UINT64_MAX-l->delay)last+=l->delay;
        for(unsigned i=0;i<DOOM_XBAND_INPUT_WINDOW && first<=last;i++,first++) {
            uint8_t wire[DOOM_XBAND_INPUT_WIRE_SIZE];
            if(DoomXbandSessionResend(l->session,first,wire))Send(l,Input,wire,sizeof(wire));
            if(first==UINT64_MAX)break;
        }
    } else if(l->role) {
        if(l->state==DOOM_XBAND_LINK_READY) {
            uint8_t ready[12];W32(ready,R32(l->seed+sizeof(l->seed)-4));W64(ready+4,R64(l->seed+32+8));Send(l,Ready,ready,12);
        } else {
            uint8_t hello[10];W32(hello,l->rom_crc);hello[4]=(uint8_t)l->delay;hello[5]=l->mode?CooperativeRevision:SimulationRevision;W32(hello+6,l->level);
            Send(l,Hello,hello,10);Send(l,SeedAck,l->ack,AckBytes);
        }
    } else if(l->hello) {
        unsigned sent=0;
        for(unsigned i=0;i<Chunks && sent<8;i++) {
            unsigned c=l->chunk++%Chunks;if(l->ack[c/8]&(1u<<(c%8)))continue;
            unsigned offset=c*Chunk,bytes=DOOM_XBAND_SIMULATION_WIRE_SIZE-offset;if(bytes>Chunk)bytes=Chunk;
            uint8_t chunk[4+Chunk];W16(chunk,c);W16(chunk+2,Chunks);memcpy(chunk+4,l->seed+offset,bytes);
            Send(l,Seed,chunk,bytes+4);sent++;
        }
    }
}
int DoomXbandLinkCommand(DoomXbandLink *l,const DoomXbandCommand *input) {
    if(!l || !DoomXbandCommandValid(input) || l->state>=DOOM_XBAND_LINK_CLOSED)return -1;
    if(l->state!=DOOM_XBAND_LINK_PLAYING)return 0;
    if(DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session)))return 0;
    uint64_t tick=DoomXbandSessionNextTick(l->session);if(tick>UINT64_MAX-l->delay)return -1;tick+=l->delay;
    uint8_t wire[DOOM_XBAND_INPUT_WIRE_SIZE];
    int queued=0;
    if(!DoomXbandSessionResend(l->session,tick,wire)) {
        DoomXbandInputResult result=DoomXbandSessionCommand(l->session,tick,input,3,wire);
        if(result==DOOM_XBAND_INPUT_WINDOW_FULL)return 0;
        if(result<=0)return -1;
        queued=1;
    }
    return Send(l,Input,wire,sizeof(wire))?(queued?2:1):-1;
}
int DoomXbandLinkInput(DoomXbandLink *l,const DoomXbandTickInput *input) {
    if(!input)return -1;
    DoomXbandCommand command={0};command.native=*input;
    int result=DoomXbandLinkCommand(l,&command);return result>0?1:result;
}
int DoomXbandLinkAdvance(DoomXbandLink *l) {
    if(!l || l->state>=DOOM_XBAND_LINK_CLOSED)return -1;
    if(l->state!=DOOM_XBAND_LINK_PLAYING)return 0;
    int n=DoomXbandSessionAdvance(l->session);
    if(n<0)Fail(l,DOOM_XBAND_LINK_SIMULATION);else if(n)l->last_progress=l->now;
    if(n>=0 && !CheckFinish(l))return -1;
    return n;
}
DoomXbandLinkState DoomXbandLinkStatus(const DoomXbandLink *l){return l?l->state:DOOM_XBAND_LINK_FAILED;}
DoomXbandLinkError DoomXbandLinkFailure(const DoomXbandLink *l){return l?l->error:DOOM_XBAND_LINK_PROTOCOL;}
const DoomXbandEngineState *DoomXbandLinkWorld(const DoomXbandLink *l){return l?DoomXbandSessionState(l->session):NULL;}
const SuperFx *DoomXbandLinkCore(const DoomXbandLink *l){return l?DoomXbandSessionCore(l->session):NULL;}
uint64_t DoomXbandLinkFields(const DoomXbandLink *l){return l?DoomXbandSessionFields(l->session):0;}
const SuperFx *DoomXbandLinkView(DoomXbandLink *l,int animated){return l?DoomXbandSessionView(l->session,animated):NULL;}
uint32_t DoomXbandLinkWorldCrc(const DoomXbandLink *l){return l?DoomXbandSessionWorldCrc(l->session):0;}
int DoomXbandLinkSave(const DoomXbandLink *l,uint8_t *out,size_t size){return l?DoomXbandSessionSaveWorld(l->session,out,size):0;}
int DoomXbandLinkRoundConfirmed(const DoomXbandLink *l){return l && l->state!=DOOM_XBAND_LINK_FAILED && l->finish_seen && DoomXbandEngineRoundEnded(DoomXbandSessionState(l->session)) && l->finish_tick==DoomXbandSessionNextTick(l->session) && l->finish_crc==DoomXbandSessionWorldCrc(l->session);}
int DoomXbandLinkRequestRematch(DoomXbandLink *l) {
    if(!l || l->next_local || l->next_remote || l->state!=DOOM_XBAND_LINK_PLAYING || !DoomXbandLinkRoundConfirmed(l))return 0;
    l->rematch_local=1;return 1;
}
unsigned DoomXbandLinkRematchReady(const DoomXbandLink *l){return l?(l->rematch_local|l->rematch_remote<<1):0;}
uint64_t DoomXbandLinkRound(const DoomXbandLink *l){return l?l->round:0;}
static int VoteSend(void *context,const uint8_t *data,size_t size) {
    DoomXbandLink *l=context;
    if(!l || size>256 || !DoomXbandLinkRoundConfirmed(l))return -1;
    return Send(l,RoundVote,data,(unsigned)size)?0:-1;
}
static int VoteReceive(void *context,uint8_t *data,size_t capacity) {
    DoomXbandLink *l=context;if(!l || !data)return -1;
    if(!l->vote_count)return 0;
    unsigned slot=l->vote_head,size=l->vote_queue[slot].size;
    if(size>capacity)return -1;
    memcpy(data,l->vote_queue[slot].data,size);l->vote_head=(slot+1)%16;l->vote_count--;return (int)size;
}
int DoomXbandLinkRoundBallot(DoomXbandLink *l,DoomXbandLinkIO *io,uint64_t *id,uint8_t key[32]) {
    if(!l || !io || !id || !key || l->mode!=DOOM_XBAND_DEATHMATCH || !DoomXbandLinkRoundConfirmed(l))return 0;
    uint8_t input[32]={0},digest[32];memcpy(input,"DXB-REVOTE",10);
    W64(input+12,l->id);W64(input+20,l->finish_tick);W32(input+28,l->finish_crc);
    DoomXbandLinkMac(l->key,input,sizeof(input),digest);*id=R64(digest);
    if(!*id || *id==l->id)return 0;
    l->round_vote_open=1;memcpy(key,l->key,32);*io=(DoomXbandLinkIO){l,VoteSend,VoteReceive};return 1;
}
int DoomXbandLinkRequestLevelChange(DoomXbandLink *l,unsigned level) {
    if(!l || (l->mode==DOOM_XBAND_DEATHMATCH && !l->round_vote_open) || level>=27 || l->state!=DOOM_XBAND_LINK_PLAYING ||
       !DoomXbandLinkRoundConfirmed(l) || l->rematch_local || l->rematch_remote ||
       (l->next_local && l->next_level!=level) || (l->next_remote && l->peer_level!=level))return 0;
    l->next_level=level;l->next_local=1;return 1;
}
int DoomXbandLinkLevelChangeReady(const DoomXbandLink *l,unsigned *level,uint64_t *identity) {
    if(!l || !level || !identity || !l->next_local || !l->next_remote || l->next_level!=l->peer_level ||
       l->state!=DOOM_XBAND_LINK_PLAYING || !DoomXbandLinkRoundConfirmed(l))return 0;
    uint8_t data[41],digest[32];memcpy(data,"DXC-NEXT1",9);
    W64(data+9,l->id);W64(data+17,l->round);W64(data+25,l->finish_tick);
    W32(data+33,l->finish_crc);W32(data+37,l->next_level);
    DoomXbandLinkMac(l->key,data,sizeof(data),digest);
    uint64_t id=R64(digest);if(!id || id==l->id)id=R64(digest+8);
    if(!id || id==l->id)return 0;
    *identity=id;*level=l->next_level;return 1;
}
static int EmptyReceive(void *context,uint8_t *packet,size_t capacity) {
    (void)context;(void)packet;(void)capacity;return 0;
}
int DoomXbandLinkStageHostLevel(DoomXbandLink *l,DoomXbandSimulation *sim) {
    unsigned level;uint64_t id;
    if(!l || l->role || l->continuation || !sim || !DoomXbandLinkLevelChangeReady(l,&level,&id) ||
       DoomXbandSimulationState(sim)->mode!=l->mode || DoomXbandSimulationState(sim)->ticks ||
       crc32_compute(DoomXbandSimulationCore(sim)->rom,DoomXbandSimulationCore(sim)->rom_size)!=R32(l->seed+8))return 0;
    DoomXbandLinkIO io=l->io;io.receive=EmptyReceive;
    l->continuation=DoomXbandLinkHost(sim,id,l->key,&io,l->delay,l->now);
    return l->continuation!=NULL;
}
int DoomXbandLinkStageGuestLevel(DoomXbandLink *l,const SuperFx *source) {
    unsigned level;uint64_t id;
    if(!l || !l->role || l->continuation || !DoomXbandLinkLevelChangeReady(l,&level,&id) ||
       !DoomXbandEngineSupported(source) || crc32_compute(source->rom,source->rom_size)!=l->rom_crc)return 0;
    DoomXbandLinkIO io=l->io;io.receive=EmptyReceive;
    l->continuation=DoomXbandLinkGuestMode(source,id,l->key,&io,l->delay,l->now,l->mode);
    return l->continuation!=NULL;
}
uint64_t DoomXbandLinkIdentity(const DoomXbandLink *l){return l?l->id:0;}

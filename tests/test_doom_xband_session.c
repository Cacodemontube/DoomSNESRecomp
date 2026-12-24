#include "doom_xband_session.h"
#include "doom_xband_level.h"
#include "snes/superfx.h"
#include "crc32.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint16_t Word(const uint8_t *p,unsigned a) {return (uint16_t)(p[a]|(unsigned)p[a+1]<<8);}
static void Put(uint8_t *p,unsigned a,unsigned v) {p[a]=(uint8_t)v;p[a+1]=(uint8_t)(v>>8);}
static void Rechecksum(uint8_t *p) {uint32_t c=crc32_compute(p,56);for(unsigned i=0;i<4;i++)p[56+i]=(uint8_t)(c>>(8*i));}
static int Good(DoomXbandInputResult r) {return r==DOOM_XBAND_INPUT_ACCEPTED || r==DOOM_XBAND_INPUT_DUPLICATE;}
static DoomXbandSimulation *Seed(SuperFx *fx,const char *path,uint64_t tick) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536 && fgetc(f)==EOF);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,second;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
    DoomXbandStart close={(int16_t)(Word(fx->ram,fresh.object+8)+8),
        (int16_t)(Word(fx->ram,fresh.object+12)+56),0xc000};
    CHECK(DoomXbandLevelAddPlayer(fx,&close,&second));
    Put(fx->ram,fresh.object+20,0x4000);
    DoomXbandEngineState state;CHECK(DoomXbandEngineInit(&state,&fresh,&second,0));state.ticks=tick;
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&state,&fresh);CHECK(sim);return sim;
}
static DoomXbandTickInput Controls(unsigned player,unsigned tick) {
    return (DoomXbandTickInput){tick<90?0x4000:0,tick>90?(uint16_t)(player?64:-32):0,0,0};
}
static void Equal(DoomXbandSession *a,DoomXbandSession *b,DoomXbandSimulation *reference) {
    uint8_t x[DOOM_XBAND_SIMULATION_WIRE_SIZE],y[DOOM_XBAND_SIMULATION_WIRE_SIZE];
    CHECK(DoomXbandSessionSaveWorld(a,x,sizeof(x)) && DoomXbandSessionSaveWorld(b,y,sizeof(y)));
    CHECK(!memcmp(x,y,sizeof(x)) && DoomXbandSessionWorldCrc(a)==DoomXbandSessionWorldCrc(b));
    if(reference) {CHECK(DoomXbandSimulationSave(reference,y,sizeof(y)));CHECK(!memcmp(x,y,sizeof(x)));}
}
static void NoisyPeers(SuperFx *fx,const char *path) {
    const uint64_t id=UINT64_C(0x0102030405060708);
    DoomXbandSession *a=DoomXbandSessionCreate(Seed(fx,path,0),0,id);
    DoomXbandSession *b=DoomXbandSessionCreate(Seed(fx,path,0),1,id);
    DoomXbandSimulation *reference=Seed(fx,path,0);CHECK(a && b);
    uint8_t packet[2][8][DOOM_XBAND_INPUT_WIRE_SIZE],retry[DOOM_XBAND_INPUT_WIRE_SIZE];
    unsigned deaths=0;
    for(unsigned base=0;base<128;base+=8) {
        for(int n=7;n>=0;n--)for(unsigned player=0;player<2;player++) {
            unsigned tick=base+(unsigned)n;DoomXbandTickInput input=Controls(player,tick);
            CHECK(DoomXbandSessionSubmit(player?b:a,tick,&input,1+(tick+player)%3,packet[player][n])==DOOM_XBAND_INPUT_ACCEPTED);
        }
        CHECK(DoomXbandSessionAdvance(a)==0 && DoomXbandSessionAdvance(b)==0);
        /* Drop selected datagrams, deliver the others backwards and twice. */
        for(int n=7;n>=0;n--)if((base+(unsigned)n)%3) {
            CHECK(Good(DoomXbandSessionReceive(b,packet[0][n],sizeof(retry))));
            CHECK(DoomXbandSessionReceive(b,packet[0][n],sizeof(retry))==DOOM_XBAND_INPUT_DUPLICATE);
            CHECK(Good(DoomXbandSessionReceive(a,packet[1][n],sizeof(retry))));
        }
        while(DoomXbandSessionAdvance(a)==1){}
        while(DoomXbandSessionAdvance(b)==1){}
        CHECK(DoomXbandSessionNextTick(a)<base+8 && DoomXbandSessionNextTick(b)<base+8);
        /* Retry with fresh acks/digests while the peers advance at different
         * times. A newer digest can arrive before that receiver's world tick. */
        for(unsigned n=0;n<8;n++) {
            CHECK(DoomXbandSessionResend(a,base+n,retry));CHECK(Good(DoomXbandSessionReceive(b,retry,sizeof(retry))));
            while(DoomXbandSessionAdvance(b)==1){}
            CHECK(DoomXbandSessionResend(b,base+n,retry));CHECK(Good(DoomXbandSessionReceive(a,retry,sizeof(retry))));
            while(DoomXbandSessionAdvance(a)==1){}
        }
        CHECK(DoomXbandSessionNextTick(a)==base+8 && DoomXbandSessionNextTick(b)==base+8);
        for(unsigned n=0;n<8;n++) {
            unsigned tick=base+n;DoomXbandTickInput input[2]={Controls(0,tick),Controls(1,tick)};
            unsigned f0=1+tick%3,f1=1+(tick+1)%3;
            CHECK(DoomXbandSimulationStep(reference,input,f0>f1?f0:f1));
        }
        Equal(a,b,reference);
        const DoomXbandEngineState *state=DoomXbandSessionState(a);deaths=state->players[0].frags+state->players[1].frags;
        uint32_t before=DoomXbandSessionWorldCrc(a);
        const SuperFx *v0=DoomXbandSessionView(a,0),*v1=DoomXbandSessionView(b,1);CHECK(v0 && v1);
        CHECK(Word(v0->ram,0x18c)==state->players[0].object && Word(v1->ram,0x18c)==state->players[1].object);
        CHECK(DoomXbandSessionWorldCrc(a)==before);Equal(a,b,reference);
        CHECK(DoomXbandSessionResend(a,base+7,retry));CHECK(Good(DoomXbandSessionReceive(b,retry,sizeof(retry))));
        CHECK(DoomXbandSessionResend(b,base+7,retry));CHECK(Good(DoomXbandSessionReceive(a,retry,sizeof(retry))));
        CHECK(DoomXbandSessionAckedLocal(a)==base+8 && DoomXbandSessionAckedLocal(b)==base+8);
    }
    CHECK(deaths>0);
    uint8_t world[DOOM_XBAND_SIMULATION_WIRE_SIZE];CHECK(DoomXbandSessionSaveWorld(a,world,sizeof(world)));
    DoomXbandSession *restored=DoomXbandSessionRestore(fx,world,sizeof(world),0,id+1);CHECK(restored);
    CHECK(DoomXbandSessionNextTick(restored)==128 && DoomXbandSessionAckedLocal(restored)==128);
    CHECK(DoomXbandSessionReceive(restored,retry,sizeof(retry))==DOOM_XBAND_INPUT_INVALID);
    Equal(a,restored,NULL);
    DoomXbandSessionDestroy(restored);DoomXbandSessionDestroy(a);DoomXbandSessionDestroy(b);DoomXbandSimulationDestroy(reference);
    puts("Two native peers: 128 lockstep updates with reversed/dropped/duplicate datagrams and retries, cumulative acknowledgements, deferred world digests, independent views, actual death/respawn and fresh-session snapshot recovery match a third uninterrupted world");
}
static void Window(SuperFx *fx,const char *path) {
    DoomXbandSession *a=DoomXbandSessionCreate(Seed(fx,path,0),0,77),*b=DoomXbandSessionCreate(Seed(fx,path,0),1,77);CHECK(a && b);
    uint8_t packets[2][DOOM_XBAND_INPUT_WINDOW][DOOM_XBAND_INPUT_WIRE_SIZE],retry[DOOM_XBAND_INPUT_WIRE_SIZE];
    DoomXbandTickInput input={0};
    for(unsigned i=0;i<DOOM_XBAND_INPUT_WINDOW;i++) {
        CHECK(DoomXbandSessionSubmit(a,i,&input,3,packets[0][i])==DOOM_XBAND_INPUT_ACCEPTED);
        CHECK(DoomXbandSessionSubmit(b,i,&input,3,packets[1][i])==DOOM_XBAND_INPUT_ACCEPTED);
    }
    CHECK(DoomXbandSessionSubmit(a,32,&input,3,retry)==DOOM_XBAND_INPUT_WINDOW_FULL);
    for(unsigned i=0;i<DOOM_XBAND_INPUT_WINDOW;i++) {
        CHECK(Good(DoomXbandSessionReceive(a,packets[1][i],sizeof(retry))));
        CHECK(Good(DoomXbandSessionReceive(b,packets[0][i],sizeof(retry))));
        CHECK(DoomXbandSessionAdvance(a)==1 && DoomXbandSessionAdvance(b)==1);
    }
    CHECK(!DoomXbandSessionAckedLocal(a));
    CHECK(DoomXbandSessionSubmit(a,32,&input,3,retry)==DOOM_XBAND_INPUT_WINDOW_FULL);
    CHECK(DoomXbandSessionResend(a,0,retry));CHECK(Good(DoomXbandSessionReceive(b,retry,sizeof(retry))));
    CHECK(DoomXbandSessionAckedLocal(b)==32);
    CHECK(DoomXbandSessionSubmit(b,32,&input,3,retry)==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(DoomXbandSessionReceive(a,retry,sizeof(retry))==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(DoomXbandSessionSubmit(a,32,&input,3,retry)==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(!DoomXbandSessionResend(a,0,packets[0][0]));
    CHECK(DoomXbandSessionReceive(b,retry,sizeof(retry))==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(DoomXbandSessionAdvance(a)==1 && DoomXbandSessionAdvance(b)==1);Equal(a,b,NULL);
    DoomXbandSessionDestroy(a);DoomXbandSessionDestroy(b);
    puts("Input window: all 32 unacknowledged inputs remain retransmittable under lost acks; refreshed cumulative ack releases space without overwriting missing history");
}
static void InvalidAndDesync(SuperFx *fx,const char *path) {
    DoomXbandSession *a=DoomXbandSessionCreate(Seed(fx,path,0),0,9),*b=DoomXbandSessionCreate(Seed(fx,path,0),1,9);CHECK(a && b);
    uint8_t p[60],q[60],bad[60];DoomXbandTickInput input={0};
    CHECK(DoomXbandSessionSubmit(a,0,&input,3,p)==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(DoomXbandSessionSubmit(b,0,&input,3,q)==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(!memcmp(p,"DXI2\x09\0\0\0\0\0\0\0",12));
    CHECK(DoomXbandSessionReceive(a,p,60)==DOOM_XBAND_INPUT_INVALID);
    CHECK(DoomXbandSessionReceive(a,q,59)==DOOM_XBAND_INPUT_INVALID);
    const unsigned malformed[]={0,4,28,29,42,56};
    for(unsigned i=0;i<sizeof(malformed)/sizeof(malformed[0]);i++) {
        memcpy(bad,q,60);bad[malformed[i]]^=malformed[i]==29?3:1;
        if(malformed[i]!=56)Rechecksum(bad);
        CHECK(DoomXbandSessionReceive(a,bad,60)==DOOM_XBAND_INPUT_INVALID);
    }
    memcpy(bad,q,60);bad[20]=2;Rechecksum(bad);
    CHECK(DoomXbandSessionReceive(a,bad,60)==DOOM_XBAND_INPUT_INVALID);
    CHECK(DoomXbandSessionAdvance(a)==0);
    CHECK(DoomXbandSessionReceive(a,q,60)==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(DoomXbandSessionReceive(a,q,60)==DOOM_XBAND_INPUT_DUPLICATE);
    memcpy(bad,q,60);bad[32]^=0x40;Rechecksum(bad);
    CHECK(DoomXbandSessionReceive(a,bad,60)==DOOM_XBAND_INPUT_CONFLICT);
    DoomXbandTickInput changed=input;changed.joy=1;
    CHECK(DoomXbandSessionSubmit(a,0,&changed,3,bad)==DOOM_XBAND_INPUT_CONFLICT);
    CHECK(DoomXbandSessionAdvance(a)==1 && DoomXbandSessionAdvance(a)==0);
    /* A world hash for update1 arrives at b while it still waits at update0. */
    CHECK(DoomXbandSessionResend(a,0,bad));bad[52]^=1;Rechecksum(bad);
    CHECK(DoomXbandSessionReceive(b,bad,60)==DOOM_XBAND_INPUT_ACCEPTED);
    CHECK(DoomXbandSessionAdvance(b)==-1 && DoomXbandSessionAdvance(b)==-1);
    CHECK(!DoomXbandSessionView(b,0));
    DoomXbandSessionDestroy(a);DoomXbandSessionDestroy(b);
    a=DoomXbandSessionCreate(Seed(fx,path,0),0,10);b=DoomXbandSessionCreate(Seed(fx,path,0),1,10);CHECK(a && b);
    CHECK(DoomXbandSessionSubmit(b,0,&input,3,q)==DOOM_XBAND_INPUT_ACCEPTED);
    q[52]^=1;Rechecksum(q);
    CHECK(DoomXbandSessionReceive(a,q,60)==DOOM_XBAND_INPUT_DESYNC && DoomXbandSessionAdvance(a)==-1);
    DoomXbandSessionDestroy(a);DoomXbandSessionDestroy(b);
    puts("Packet validation: fixed endian format, role/session binding, CRC/reserved/length/timing/ack checks and immutable inputs; present and deferred world mismatches stop the session");
}
static void EndOfSequence(SuperFx *fx,const char *path) {
    uint64_t start=UINT64_MAX-2;DoomXbandTickInput input={0};uint8_t p[60],q[60];
    DoomXbandSession *a=DoomXbandSessionCreate(Seed(fx,path,start),0,11),*b=DoomXbandSessionCreate(Seed(fx,path,start),1,11);CHECK(a && b);
    CHECK(DoomXbandSessionSubmit(a,UINT64_MAX,&input,3,p)==DOOM_XBAND_INPUT_INVALID);
    for(unsigned i=0;i<2;i++) {
        CHECK(DoomXbandSessionSubmit(a,start+i,&input,3,p)==DOOM_XBAND_INPUT_ACCEPTED);
        CHECK(DoomXbandSessionSubmit(b,start+i,&input,3,q)==DOOM_XBAND_INPUT_ACCEPTED);
        CHECK(Good(DoomXbandSessionReceive(a,q,60)) && Good(DoomXbandSessionReceive(b,p,60)));
        CHECK(DoomXbandSessionAdvance(a)==1 && DoomXbandSessionAdvance(b)==1);Equal(a,b,NULL);
    }
    CHECK(DoomXbandSessionNextTick(a)==UINT64_MAX && DoomXbandSessionAdvance(a)==-1);
    DoomXbandSessionDestroy(a);DoomXbandSessionDestroy(b);
    puts("Sequence exhaustion: final two uint64 ticks complete identically and stop without wrapping");
}
int main(int argc,char **argv) {
    CHECK(argc==3);FILE *f=fopen(argv[1],"rb");CHECK(f);
    uint8_t *rom=malloc(0x200000),*ram=malloc(65536);CHECK(rom && ram);
    CHECK(fread(rom,1,0x200000,f)==0x200000 && fgetc(f)==EOF);fclose(f);
    SuperFx *fx=superfx_create(rom,0x200000,ram,65536);CHECK(fx);
    NoisyPeers(fx,argv[2]);Window(fx,argv[2]);InvalidAndDesync(fx,argv[2]);EndOfSequence(fx,argv[2]);
    superfx_destroy(fx);free(rom);free(ram);return 0;
}

#include "doom_xband_link.h"
#include "doom_xband_level.h"
#include "doom_xband_settings.h"
#include "doom_xband_ballot.h"
#include "doom_xband_udp.h"
#include "platform/rnet_platform.h"
#include "snes/superfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct Packet {unsigned size;uint8_t bytes[DOOM_XBAND_LINK_PACKET_MAX];} Packet;
typedef struct Queue {unsigned count;Packet packet[256];} Queue;
typedef struct Endpoint {Queue *own,*peer;unsigned sent,loss,duplicates;int noisy;Packet last,last_input;} Endpoint;
static void Push(Queue *q,const uint8_t *p,size_t n) {CHECK(q->count<256 && n<=DOOM_XBAND_LINK_PACKET_MAX);Packet *s=&q->packet[q->count++];s->size=(unsigned)n;memcpy(s->bytes,p,n);}
static int Send(void *context,const uint8_t *p,size_t n) {
    Endpoint *e=context;e->sent++;e->last.size=(unsigned)n;memcpy(e->last.bytes,p,n);
    if(p[13]==6)e->last_input=e->last;
    if(e->noisy && e->sent%7==0){e->loss++;return 0;}
    Push(e->peer,p,n);
    if(e->noisy && e->sent%11==0){Push(e->peer,p,n);e->duplicates++;}return 0;
}
static int Receive(void *context,uint8_t *p,size_t capacity) {
    Endpoint *e=context;if(!e->own->count)return 0;
    /* Last-in-first-out deliberately reverses each burst. */
    Packet *s=&e->own->packet[--e->own->count];CHECK(s->size<=capacity);memcpy(p,s->bytes,s->size);return (int)s->size;
}
static void Put(uint8_t *p,unsigned a,unsigned n){p[a]=(uint8_t)n;p[a+1]=(uint8_t)(n>>8);}
static unsigned Word(const uint8_t *p,unsigned a){return p[a]|(unsigned)p[a+1]<<8;}
static DoomXbandSimulation *Seed(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536 && fgetc(f)==EOF);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
    DoomXbandStart close={(int16_t)(Word(fx->ram,fresh.object+8)+8),(int16_t)(Word(fx->ram,fresh.object+12)+56),0xc000};
    CHECK(DoomXbandLevelAddPlayer(fx,&close,&other));Put(fx->ram,fresh.object+20,0x4000);
    DoomXbandEngineState state;CHECK(DoomXbandEngineInit(&state,&fresh,&other,0));
    DoomXbandSimulation *s=DoomXbandSimulationCreate(fx,&state,&fresh);CHECK(s);return s;
}
static void MacTest(void) {
    uint8_t key[32]={0},out[32];memset(key,0x0b,20);
    static const uint8_t expected[]={0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,
        0x88,0x1d,0xc2,0x00,0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7};
    DoomXbandLinkMac(key,(const uint8_t *)"Hi There",8,out);CHECK(!memcmp(out,expected,32));
    puts("Link MAC: HMAC-SHA256 matches the RFC4231 public test vector");
}
static DoomXbandCommand Controls(unsigned tick,unsigned player) {
    DoomXbandCommand command={{tick<90?0x4000:0,tick>110?(uint16_t)(player?64:-32):0,0,
        tick<130 || tick>=160?2:0},tick>110?(player?192:-256):0,
        tick==130?1:tick==160?2:0,DOOM_XBAND_COMMAND_MODERN};
    return command;
}
static void Transfer(SuperFx *fx,const char *path) {
    Queue *qa=calloc(1,sizeof(*qa)),*qb=calloc(1,sizeof(*qb));CHECK(qa && qb);
    Endpoint a={qa,qb,0,0,0,1,{0},{0}},b={qb,qa,0,0,0,1,{0},{0}};
    DoomXbandLinkIO ia={&a,Send,Receive},ib={&b,Send,Receive};uint8_t key[32];for(unsigned i=0;i<32;i++)key[i]=(uint8_t)i;
    DoomXbandSimulation *original=Seed(fx,path),*reference=Seed(fx,path);
    DoomXbandLink *host=DoomXbandLinkHost(original,123,key,&ia,2,0),*guest=DoomXbandLinkGuest(fx,123,key,&ib,2,0);CHECK(host && guest);
    CHECK(!DoomXbandLinkWorld(guest));
    unsigned finished=0;uint64_t finished_at=0;
    for(uint64_t now=0;now<30000;now+=5) {
        DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
        CHECK(DoomXbandLinkStatus(host)<DOOM_XBAND_LINK_CLOSED && DoomXbandLinkStatus(guest)<DOOM_XBAND_LINK_CLOSED);
        if(now%50==0)for(unsigned role=0;role<2;role++) {
            DoomXbandLink *l=role?guest:host;const DoomXbandEngineState *s=DoomXbandLinkWorld(l);
            if(DoomXbandLinkStatus(l)==DOOM_XBAND_LINK_PLAYING && s->ticks<180) {
                DoomXbandCommand input=Controls((unsigned)s->ticks,role);CHECK(DoomXbandLinkCommand(l,&input)>0);
                CHECK(DoomXbandLinkAdvance(l)>=0);
            }
        }
        const DoomXbandEngineState *x=DoomXbandLinkWorld(host),*y=DoomXbandLinkWorld(guest);
        if(x && y && x->ticks==180 && y->ticks==180){finished=1;finished_at=now;break;}
    }
    CHECK(finished && a.loss && b.loss && a.duplicates && b.duplicates);
    uint8_t *x=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*y=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(x && y);
    CHECK(DoomXbandLinkSave(host,x,DOOM_XBAND_SIMULATION_WIRE_SIZE) && DoomXbandLinkSave(guest,y,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    CHECK(!memcmp(x,y,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    for(unsigned tick=0;tick<180;tick++) {
        DoomXbandCommand input[2]={{0}};
        if(tick>=2){input[0]=Controls(tick-2,0);input[1]=Controls(tick-2,1);}
        else input[0].native.weapon_built=input[1].native.weapon_built=2;
        CHECK(DoomXbandSimulationCommands(reference,input,3));
    }
    CHECK(DoomXbandSimulationSave(reference,y,DOOM_XBAND_SIMULATION_WIRE_SIZE));CHECK(!memcmp(x,y,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    const DoomXbandEngineState *world=DoomXbandLinkWorld(host);CHECK(world->players[0].frags+world->players[1].frags>0);
    CHECK(DoomXbandLinkView(host,0) && DoomXbandLinkView(guest,1));
    /* Tampering fails before touching the session or refreshing liveness. */
    Packet bad=b.last_input;CHECK(bad.size==108);bad.bytes[16+52]^=1;Push(qa,bad.bytes,bad.size);
    DoomXbandLinkPump(host,finished_at+1);
    CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkFailure(host)==DOOM_XBAND_LINK_OK);
    free(x);free(y);a.noisy=0;DoomXbandLinkDestroy(host);DoomXbandLinkPump(guest,finished_at+2);
    CHECK(DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_CLOSED && DoomXbandLinkAdvance(guest)==-1);
    DoomXbandLinkDestroy(guest);DoomXbandSimulationDestroy(reference);free(qa);free(qb);
    printf("Link bootstrap/play: 65 snapshot chunks, lost/reversed/duplicate packets, two-field input delay, 180 native updates, death/respawn and distinct views match an uninterrupted world (drops %u/%u)\n",a.loss,b.loss);
}
static void AuthenticationTimeout(SuperFx *fx,const char *path) {
    Queue *qa=calloc(1,sizeof(*qa)),*qb=calloc(1,sizeof(*qb));CHECK(qa && qb);
    Endpoint a={qa,qb,0,0,0,0,{0},{0}},b={qb,qa,0,0,0,0,{0},{0}};
    DoomXbandLinkIO ia={&a,Send,Receive},ib={&b,Send,Receive};uint8_t ka[32],kb[32];memset(ka,1,32);memset(kb,2,32);
    DoomXbandLink *host=DoomXbandLinkHost(Seed(fx,path),456,ka,&ia,2,0),*guest=DoomXbandLinkGuest(fx,456,kb,&ib,2,0);CHECK(host && guest);
    for(unsigned now=0;now<=15100;now+=100){DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);}
    CHECK(DoomXbandLinkFailure(host)==DOOM_XBAND_LINK_TIMEOUT && DoomXbandLinkFailure(guest)==DOOM_XBAND_LINK_TIMEOUT);
    CHECK(!DoomXbandLinkWorld(guest) && DoomXbandLinkWorld(host)->ticks==0);
    DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(qa);free(qb);
    puts("Link authentication/timeout: mismatched keys never restore a guest world or advance the host, then time out");
}
static void FinishedRound(SuperFx *fx,const char *path,int rematch) {
    FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
    DoomXbandStart exit_start={2944,-4768,0x8000};CHECK(DoomXbandLevelAddPlayer(fx,&exit_start,&other));
    DoomXbandEngineState state;CHECK(DoomXbandEngineInit(&state,&fresh,&other,0));
    state.players[0].frags=2;state.players[1].frags=1;
    if(rematch==2)state.mode=DOOM_XBAND_COOPERATIVE;
    DoomXbandSimulation *ended=DoomXbandSimulationCreate(fx,&state,&fresh);CHECK(ended);
    uint8_t initial[DOOM_XBAND_SIMULATION_WIRE_SIZE];CHECK(DoomXbandSimulationSave(ended,initial,sizeof(initial)));
    Queue *qa=calloc(1,sizeof(*qa)),*qb=calloc(1,sizeof(*qb));CHECK(qa && qb);
    Endpoint a={qa,qb,0,0,0,1,{0},{0}},b={qb,qa,0,0,0,1,{0},{0}};
    DoomXbandLinkIO ia={&a,Send,Receive},ib={&b,Send,Receive};uint8_t key[32];memset(key,3,sizeof(key));
    DoomXbandLink *host=DoomXbandLinkHost(ended,321,key,&ia,2,0),*guest=DoomXbandLinkGuestMode(fx,321,key,&ib,2,0,state.mode);CHECK(host && guest);
    CHECK(!DoomXbandLinkRequestLevelChange(host,1) && !DoomXbandLinkRequestLevelChange(guest,1));
    for(unsigned now=0;now<=20000;now+=10) {
        DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
        CHECK(DoomXbandLinkStatus(host)<DOOM_XBAND_LINK_CLOSED && DoomXbandLinkStatus(guest)<DOOM_XBAND_LINK_CLOSED);
        for(unsigned role=0;role<2;role++) {
            DoomXbandLink *l=role?guest:host;
            if(DoomXbandLinkStatus(l)==DOOM_XBAND_LINK_PLAYING) {
                DoomXbandCommand command={{role?0x80:0,0,0,0},0,0,0};
                if(DoomXbandEngineRoundEnded(DoomXbandLinkWorld(l)))CHECK(!DoomXbandLinkCommand(l,&command) && !DoomXbandLinkAdvance(l));
                else CHECK(DoomXbandLinkCommand(l,&command)>0 && DoomXbandLinkAdvance(l)>=0);
            }
        }
    }
    CHECK(DoomXbandLinkRoundConfirmed(host) && DoomXbandLinkRoundConfirmed(guest));
    uint8_t x[DOOM_XBAND_SIMULATION_WIRE_SIZE],y[DOOM_XBAND_SIMULATION_WIRE_SIZE];
    CHECK(DoomXbandLinkSave(host,x,sizeof(x)) && DoomXbandLinkSave(guest,y,sizeof(y)) && !memcmp(x,y,sizeof(x)));
    CHECK(DoomXbandLinkWorld(host)->ticks==3 && DoomXbandLinkWorld(host)->players[0].frags==2 && DoomXbandLinkWorld(host)->players[1].frags==1);
    if(rematch==3) {
        DoomXbandLinkIO va,vb;uint64_t ida,idb;uint8_t ka[32],kb[32];
        CHECK(DoomXbandLinkRoundBallot(host,&va,&ida,ka) && DoomXbandLinkRoundBallot(guest,&vb,&idb,kb));
        CHECK(ida==idb && ida!=321 && !memcmp(ka,kb,32));
        DoomXbandBallot *votes[2]={DoomXbandBallotCreate(0,ida,ka,&va,20000),DoomXbandBallotCreate(1,idb,kb,&vb,20000)};
        CHECK(votes[0] && votes[1] && DoomXbandBallotSetFragLimit(votes[0],20));
        unsigned done=0,ballot_end=20000;
        for(unsigned now=20010;now<45000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkRoundConfirmed(host) && DoomXbandLinkRoundConfirmed(guest));
            for(unsigned role=0;role<2;role++) {
                DoomXbandBallotPump(votes[role],now);CHECK(!DoomXbandBallotFailed(votes[role]));
                if(DoomXbandBallotConnected(votes[role]))DoomXbandBallotChoose(votes[role],role?9:3,1);
            }
            if(DoomXbandBallotComplete(votes[0]) && DoomXbandBallotComplete(votes[1])){done=1;ballot_end=now;break;}
        }
        CHECK(done && DoomXbandBallotFragLimit(votes[1])==20);
        CHECK(DoomXbandBallotVote(votes[0])->lottery.selected==DoomXbandBallotVote(votes[1])->lottery.selected);
        CHECK(DoomXbandLinkSave(host,y,sizeof(y)) && !memcmp(x,y,sizeof(x)));
        DoomXbandBallotDestroy(votes[0]);DoomXbandBallotDestroy(votes[1]);
        CHECK(DoomXbandLinkRequestLevelChange(host,0) && DoomXbandLinkRequestLevelChange(guest,0));
        unsigned ready=0,target;uint64_t hid,gid,at=ballot_end;
        for(unsigned now=ballot_end+10;now<ballot_end+3000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            if(DoomXbandLinkLevelChangeReady(host,&target,&hid) && DoomXbandLinkLevelChangeReady(guest,&target,&gid)){CHECK(target==0 && hid==gid);ready=1;at=now;break;}
        }
        CHECK(ready);
        DoomXbandSimulation *base=Seed(fx,path);DoomXbandEngineState rule=*DoomXbandSimulationState(base);rule.frag_limit=20;
        DoomXbandSimulation *next=DoomXbandSimulationCreate(DoomXbandSimulationCore(base),&rule,&rule.players[0]);CHECK(next);
        DoomXbandSimulationDestroy(base);
        CHECK(DoomXbandLinkStageHostLevel(host,next) && DoomXbandLinkStageGuestLevel(guest,fx));
        ready=0;
        for(uint64_t now=at+10;now<at+10000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING);
            if(DoomXbandLinkIdentity(host)==hid && DoomXbandLinkIdentity(guest)==gid){ready=1;break;}
        }
        CHECK(ready && DoomXbandLinkWorld(host)->frag_limit==20 && DoomXbandLinkWorld(guest)->frag_limit==20);
        CHECK(!DoomXbandLinkWorld(host)->ticks && !DoomXbandLinkWorld(guest)->ticks && !DoomXbandEngineRoundEnded(DoomXbandLinkWorld(host)));
        CHECK(DoomXbandLinkWorldCrc(host)==DoomXbandLinkWorldCrc(guest));
        DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(qa);free(qb);
        puts("Round voting: noisy retained transport authenticates a fresh two-player lottery and host frag limit without changing the finished world");return;
    }
    if(rematch==2) {
        uint64_t host_id=0,guest_id=0;unsigned target=99;
        CHECK(!DoomXbandLinkLevelChangeReady(host,&target,&host_id));
        CHECK(DoomXbandLinkRequestLevelChange(host,1) && !DoomXbandLinkRequestRematch(host));
        CHECK(!DoomXbandLinkRequestLevelChange(host,2));
        for(unsigned now=20010;now<20500;now+=10){DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);}
        CHECK(!DoomXbandLinkLevelChangeReady(host,&target,&host_id) && !DoomXbandLinkLevelChangeReady(guest,&target,&guest_id));
        CHECK(!DoomXbandLinkRequestLevelChange(guest,2));
        CHECK(DoomXbandLinkRequestLevelChange(guest,1));
        unsigned agreed=0;uint64_t agreed_at=0;
        for(unsigned now=20500;now<25000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING);
            if(DoomXbandLinkLevelChangeReady(host,&target,&host_id) && DoomXbandLinkLevelChangeReady(guest,&target,&guest_id)) {
                CHECK(target==1 && host_id && host_id==guest_id && host_id!=321);agreed=1;agreed_at=now;break;
            }
        }
        CHECK(agreed && DoomXbandLinkWorld(host)->ticks==3 && DoomXbandLinkWorld(guest)->ticks==3);
        CHECK(DoomXbandLinkSave(host,y,sizeof(y)) && !memcmp(x,y,sizeof(x)));
        Packet old_a=a.last_input,old_b=b.last_input;
        DoomXbandSimulation *base=Seed(fx,path);DoomXbandEngineState next=*DoomXbandSimulationState(base);next.mode=DOOM_XBAND_COOPERATIVE;
        DoomXbandSimulation *replacement=DoomXbandSimulationCreate(DoomXbandSimulationCore(base),&next,&next.players[0]);CHECK(replacement);
        DoomXbandSimulationDestroy(base);
        CHECK(!DoomXbandLinkStageHostLevel(guest,replacement));
        CHECK(DoomXbandLinkStageHostLevel(host,replacement));
        CHECK(!DoomXbandLinkStageGuestLevel(host,fx));
        /* One CPU can spend time loading the next map while the existing
         * connection still exchanges final-world agreement and heartbeats. */
        for(uint64_t now=agreed_at+10;now<agreed_at+500;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkIdentity(host)==321 && DoomXbandLinkWorld(host)->ticks==3);
        }
        CHECK(DoomXbandLinkStageGuestLevel(guest,fx));
        Push(qa,old_b.bytes,old_b.size);Push(qb,old_a.bytes,old_a.size);
        unsigned started=0;uint64_t adopted_at=0;
        for(uint64_t now=agreed_at+500;now<agreed_at+10000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)<DOOM_XBAND_LINK_CLOSED && DoomXbandLinkStatus(guest)<DOOM_XBAND_LINK_CLOSED);
            if(DoomXbandLinkIdentity(host)==host_id && DoomXbandLinkIdentity(guest)==guest_id){started=1;adopted_at=now;break;}
        }
        CHECK(started && !DoomXbandLinkWorld(host)->ticks && !DoomXbandLinkWorld(guest)->ticks);
        CHECK(DoomXbandLinkWorldCrc(host)==DoomXbandLinkWorldCrc(guest));
        Push(qa,old_b.bytes,old_b.size);Push(qb,old_a.bytes,old_a.size);
        uint8_t old_bye[48]={0};memcpy(old_bye,"DXL2",4);Put(old_bye,4,321);old_bye[12]=1;old_bye[13]=8;
        DoomXbandLinkMac(key,old_bye,16,old_bye+16);Push(qa,old_bye,sizeof(old_bye));
        unsigned advanced=0;
        for(uint64_t now=adopted_at+10;now<adopted_at+10000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING);
            for(unsigned role=0;role<2;role++) {
                DoomXbandLink *link=role?guest:host;
                if(DoomXbandLinkWorld(link)->ticks<20) {
                    DoomXbandTickInput input={0,0,0,2};
                    CHECK(DoomXbandLinkInput(link,&input)>0 && DoomXbandLinkAdvance(link)>=0);
                }
            }
            if(DoomXbandLinkWorld(host)->ticks==20 && DoomXbandLinkWorld(guest)->ticks==20){advanced=1;break;}
        }
        CHECK(advanced && DoomXbandLinkWorldCrc(host)==DoomXbandLinkWorldCrc(guest));
        DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(qa);free(qb);
        puts("Cooperative staged transition: confirmed finish required, one-sided request waits, target mismatch refused, noisy peers retain old world during staggered loading, bootstrap the new identity on the same transport and reject old packets");return;
    }
    CHECK(!DoomXbandLinkRequestLevelChange(host,1));
    if(rematch==1) {
        Packet old_a=a.last_input,old_b=b.last_input;
        uint8_t late_finish[68]={0};memcpy(late_finish,"DXL2",4);Put(late_finish,4,321);late_finish[12]=1;late_finish[13]=10;Put(late_finish,14,20);late_finish[24]=3;
        uint32_t old_crc=DoomXbandLinkWorldCrc(host);for(unsigned i=0;i<4;i++)late_finish[32+i]=(uint8_t)(old_crc>>(8*i));
        DoomXbandLinkMac(key,late_finish,36,late_finish+36);
        CHECK(DoomXbandLinkRequestRematch(host) && DoomXbandLinkRematchReady(host)==1);
        for(unsigned now=20010;now<20500;now+=10){DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);}
        CHECK(!DoomXbandLinkRound(host) && !DoomXbandLinkRound(guest)); /* One player alone cannot restart. */
        CHECK(DoomXbandLinkRequestRematch(guest));
        unsigned restarted=0;uint64_t stopped=0;
        for(unsigned now=20500;now<30000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING);
            if(DoomXbandLinkRound(host)==1 && DoomXbandLinkRound(guest)==1){restarted=1;stopped=now;break;}
        }
        CHECK(restarted && !DoomXbandLinkRoundConfirmed(host) && !DoomXbandLinkRoundConfirmed(guest));
        CHECK(!DoomXbandLinkRematchReady(host) && !DoomXbandLinkRematchReady(guest));
        CHECK(DoomXbandLinkWorld(host)->ticks==0 && DoomXbandLinkWorld(guest)->ticks==0);
        CHECK(!DoomXbandEngineRoundEnded(DoomXbandLinkWorld(host)) && !DoomXbandEngineRoundEnded(DoomXbandLinkWorld(guest)));
        Push(qa,old_b.bytes,old_b.size);Push(qb,old_a.bytes,old_a.size);Push(qa,late_finish,sizeof(late_finish));
        unsigned advanced=0;
        for(unsigned now=(unsigned)stopped+10;now<stopped+10000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING);
            for(unsigned role=0;role<2;role++) {
                DoomXbandLink *l=role?guest:host;
                if(DoomXbandLinkWorld(l)->ticks<40) {
                    DoomXbandCommand input={{0,0,0,2},0,0,0};
                    CHECK(DoomXbandLinkCommand(l,&input)>0 && DoomXbandLinkAdvance(l)>=0);
                }
            }
            if(DoomXbandLinkWorld(host)->ticks==40 && DoomXbandLinkWorld(guest)->ticks==40){advanced=1;stopped=now;break;}
        }
        CHECK(advanced && !DoomXbandEngineRoundEnded(DoomXbandLinkWorld(host)));
        CHECK(DoomXbandLinkSave(host,x,sizeof(x)) && DoomXbandLinkSave(guest,y,sizeof(y)) && !memcmp(x,y,sizeof(x)));
        uint8_t duplicate_start[60]={0};memcpy(duplicate_start,"DXL2",4);Put(duplicate_start,4,321);duplicate_start[13]=12;Put(duplicate_start,14,12);duplicate_start[16]=1;
        memcpy(duplicate_start+24,initial+sizeof(initial)-4,4);DoomXbandLinkMac(key,duplicate_start,28,duplicate_start+28);Push(qb,duplicate_start,sizeof(duplicate_start));
        DoomXbandLinkPump(guest,stopped+1);DoomXbandLinkPump(host,stopped+1);
        CHECK(DoomXbandLinkWorld(host)->ticks==40 && DoomXbandLinkWorld(guest)->ticks==40);
        unsigned twice=0;
        for(unsigned now=(unsigned)stopped+10;now<stopped+10000;now+=10) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING);
            for(unsigned role=0;role<2;role++) {
                DoomXbandLink *l=role?guest:host;if(DoomXbandLinkRound(l)!=1)continue;
                if(DoomXbandLinkRoundConfirmed(l)){CHECK(DoomXbandLinkRequestRematch(l));continue;}
                if(!DoomXbandEngineRoundEnded(DoomXbandLinkWorld(l))) {
                    DoomXbandCommand input={{role?0x80:0,0,0,2},0,0,0};
                    CHECK(DoomXbandLinkCommand(l,&input)>0 && DoomXbandLinkAdvance(l)>=0);
                }
            }
            if(DoomXbandLinkRound(host)==2 && DoomXbandLinkRound(guest)==2){twice=1;break;}
        }
        CHECK(twice && !DoomXbandLinkWorld(host)->ticks && !DoomXbandLinkWorld(guest)->ticks);
        CHECK(DoomXbandLinkSave(host,x,sizeof(x)) && !memcmp(initial,x,sizeof(x)));
        CHECK(DoomXbandLinkSave(guest,y,sizeof(y)) && !memcmp(x,y,sizeof(x)));
        DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(qa);free(qb);
        puts("Rematch: one-sided request waits; noisy peers restart twice, discard prior-round inputs/results and duplicate Start; 40 new updates match and the original world restores exactly");return;
    }
    DoomXbandLinkPump(guest,35001);CHECK(DoomXbandLinkFailure(guest)==DOOM_XBAND_LINK_TIMEOUT);
    uint8_t wrong[68]={0};memcpy(wrong,"DXL2",4);Put(wrong,4,321);wrong[12]=1;wrong[13]=10;Put(wrong,14,20);wrong[24]=3;
    uint32_t crc=DoomXbandLinkWorldCrc(host)^1;for(unsigned i=0;i<4;i++)wrong[32+i]=(uint8_t)(crc>>(i*8));
    DoomXbandLinkMac(key,wrong,36,wrong+36);Push(qa,wrong,sizeof(wrong));DoomXbandLinkPump(host,20001);
    CHECK(DoomXbandLinkFailure(host)==DOOM_XBAND_LINK_SIMULATION);
    DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(qa);free(qb);
    puts("Round completion: noisy peers confirm identical final tick/CRC/scores, reject further gameplay, survive 20s without world progress and reject an authenticated conflicting result");
}
static void BootstrapFailures(SuperFx *fx,const char *path) {
    for(unsigned mode=0;mode<5;mode++) {
        Queue *qa=calloc(1,sizeof(*qa)),*qb=calloc(1,sizeof(*qb));CHECK(qa && qb);
        Endpoint a={qa,qb,0,0,0,0,{0},{0}},b={qb,qa,0,0,0,0,{0},{0}};
        DoomXbandLinkIO ia={&a,Send,Receive},ib={&b,Send,Receive};uint8_t key[32];memset(key,3,32);
        DoomXbandSimulation *sim=Seed(fx,path);
        uint8_t *rom=malloc(fx->rom_size),*ram=malloc(65536);CHECK(rom && ram);
        memcpy(rom,fx->rom,fx->rom_size);memcpy(ram,fx->ram,65536);
        SuperFx source=*fx;source.rom=rom;source.ram=ram;
        if(mode==0)rom[0x100000]^=1;
        if(mode==1)ram[0x7c]^=1;
        DoomXbandLink *host=DoomXbandLinkHost(sim,789+mode,key,&ia,2,0);
        DoomXbandLink *guest=DoomXbandLinkGuest(&source,789+mode,key,&ib,mode==2?3:2,0);CHECK(host && guest);
        for(unsigned now=0;now<=20000;now+=100){
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            if(mode==4)for(unsigned i=0;i<qa->count;i++) {
                Packet *p=&qa->packet[i];if(p->size!=58 || p->bytes[13]!=1)continue;
                p->bytes[21]=0xd0; /* Authenticated previous deathmatch physics revision. */
                DoomXbandLinkMac(key,p->bytes,p->size-32,p->bytes+p->size-32);
            }
        }
        DoomXbandLinkError expected=mode==0?DOOM_XBAND_LINK_ROM:mode==1?DOOM_XBAND_LINK_WORLD:
            mode==2 || mode==4?DOOM_XBAND_LINK_PROTOCOL:DOOM_XBAND_LINK_TIMEOUT;
        CHECK(DoomXbandLinkFailure(host)==expected && DoomXbandLinkFailure(guest)==expected);
        CHECK(DoomXbandLinkWorld(host)->ticks==0);
        if(mode!=3)CHECK(!DoomXbandLinkWorld(guest));else CHECK(DoomXbandLinkWorld(guest)->ticks==0);
        DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(rom);free(ram);free(qa);free(qb);
    }
    puts("Link startup/liveness: ROM, level and input-delay mismatch fail before guest restore; heartbeats cannot keep a stalled world alive indefinitely");
}
static void DelayedStartup(SuperFx *fx,const char *path) {
    Queue *qa=calloc(1,sizeof(*qa)),*qb=calloc(1,sizeof(*qb));CHECK(qa && qb);
    Endpoint a={qa,qb,0,0,0,0,{0},{0}},b={qb,qa,0,0,0,0,{0},{0}};
    DoomXbandLinkIO ia={&a,Send,Receive},ib={&b,Send,Receive};uint8_t key[32];memset(key,9,32);
    DoomXbandLink *host=DoomXbandLinkHost(Seed(fx,path),999,key,&ia,2,0),*guest=NULL;CHECK(host);
    CHECK(!DoomXbandLinkStartupTimeout(host,14999) && !DoomXbandLinkStartupTimeout(host,120001));
    CHECK(DoomXbandLinkStartupTimeout(host,120000));
    for(unsigned now=0;now<20000;now+=100) {
        DoomXbandLinkPump(host,now);CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_SEED);
    }
    CHECK(!DoomXbandLinkStartupTimeout(host,120000));
    guest=DoomXbandLinkGuest(fx,999,key,&ib,2,20000);CHECK(guest && DoomXbandLinkStartupTimeout(guest,120000));
    unsigned connected=0;uint64_t stopped=0;
    for(unsigned now=20000;now<30000;now+=5) {
        DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
        if(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING){connected=1;stopped=now;break;}
    }
    CHECK(connected);
    DoomXbandLinkPump(host,stopped+15001);CHECK(DoomXbandLinkFailure(host)==DOOM_XBAND_LINK_TIMEOUT);
    DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);qa->count=qb->count=0;
    host=DoomXbandLinkHost(Seed(fx,path),1000,key,&ia,2,0);CHECK(host && DoomXbandLinkStartupTimeout(host,120000));
    DoomXbandLinkPump(host,119999);CHECK(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_SEED);
    DoomXbandLinkPump(host,120000);CHECK(DoomXbandLinkFailure(host)==DOOM_XBAND_LINK_TIMEOUT);
    DoomXbandLinkDestroy(host);free(qa);free(qb);
    puts("Startup wait: guest arriving after 20 seconds connects; 120-second startup bound and unchanged 15-second playing timeout enforced");
}
static void BallotTest(int confirm,int same,unsigned difficulty) {
    Queue *q=calloc(2,sizeof(*q));CHECK(q);
    Endpoint host={.own=q,.peer=q+1,.sent=6,.noisy=1},guest={.own=q+1,.peer=q,.sent=10,.noisy=1};
    DoomXbandLinkIO host_io={&host,Send,Receive},guest_io={&guest,Send,Receive};
    uint8_t key[32]={11};uint64_t id=42;
    DoomXbandBallot *a=DoomXbandBallotCreate(0,id,key,&host_io,1000),
                    *b=DoomXbandBallotCreate(1,id,key,&guest_io,1000);CHECK(a && b);
    CHECK(DoomXbandBallotSetDifficulty(a,difficulty));
    unsigned limit=difficulty==0?0:difficulty==1?5:difficulty==2?10:20;
    CHECK(DoomXbandBallotSetFragLimit(a,limit));
    unsigned rules=difficulty&3;
    CHECK(!DoomXbandBallotSetPickupRules(b,1) && !DoomXbandBallotSetPickupRules(a,4));
    CHECK(DoomXbandBallotSetPickupRules(a,rules));
    CHECK(!DoomXbandBallotSetFragLimit(b,5) && !DoomXbandBallotSetFragLimit(a,7));
    CHECK(!DoomXbandBallotSetDifficulty(b,4) && !DoomXbandBallotSetDifficulty(a,5));
    DoomXbandBallotPump(a,60000);CHECK(!DoomXbandBallotFailed(a) && DoomXbandBallotSeconds(a)==15);
    DoomXbandBallotPump(b,60000);
    CHECK(DoomXbandBallotGuestPacket(id,key,guest.last.bytes,guest.last.size));
    CHECK(!DoomXbandBallotGuestPacket(id+1,key,guest.last.bytes,guest.last.size));
    guest.last.bytes[guest.last.size-1]^=1;
    CHECK(!DoomXbandBallotGuestPacket(id,key,guest.last.bytes,guest.last.size));
    guest.last.bytes[guest.last.size-1]^=1;
    CHECK(!DoomXbandBallotGuestPacket(id,key,guest.last.bytes,guest.last.size-1));
    DoomXbandLinkIO transferred[2]={{0}};unsigned chosen=0;Packet stale={0};
    for(uint64_t now=60025;now<95000;now+=25) {
        DoomXbandBallotPump(a,now);DoomXbandBallotPump(b,now);
        if(!chosen && DoomXbandBallotChoose(b,0,0)) {
            CHECK(DoomXbandBallotChoose(a,0,0));stale=host.last;
            if(confirm){CHECK(DoomXbandBallotChoose(a,3,1));CHECK(DoomXbandBallotChoose(b,same?3:9,1));}
            chosen=1;
        }
        DoomXbandBallot *pair[2]={a,b};
        for(unsigned role=0;role<2;role++) {
            if(!transferred[role].receive && DoomXbandBallotComplete(pair[role]))transferred[role]=DoomXbandBallotTransfer(pair[role]);
            if(transferred[role].receive) {
                uint8_t packet[DOOM_XBAND_LINK_PACKET_MAX];CHECK(transferred[role].receive(transferred[role].context,packet,sizeof(packet))==0);
            }
        }
        CHECK(!DoomXbandBallotFailed(a) && !DoomXbandBallotFailed(b));
        if(DoomXbandBallotComplete(a) && DoomXbandBallotComplete(b))break;
    }
    CHECK(chosen && DoomXbandBallotComplete(a) && DoomXbandBallotComplete(b));
    CHECK(DoomXbandBallotDifficulty(a)==difficulty && DoomXbandBallotDifficulty(b)==difficulty);
    CHECK(DoomXbandBallotFragLimit(a)==limit && DoomXbandBallotFragLimit(b)==limit);
    CHECK(!DoomXbandBallotSetFragLimit(a,0));
    CHECK(DoomXbandBallotPickupRules(a)==rules && DoomXbandBallotPickupRules(b)==rules);
    CHECK(!DoomXbandBallotSetPickupRules(a,0));
    CHECK(!DoomXbandBallotSetDifficulty(a,(difficulty+1)%5));
    const DoomXbandVote *v0=DoomXbandBallotVote(a),*v1=DoomXbandBallotVote(b);
    CHECK(v0->lottery.selected==v1->lottery.selected && v0->locked==3 && v1->locked==3);
    CHECK(v0->lottery.choices[0]==(confirm?3:0) && v0->lottery.choices[1]==(confirm?(same?3:9):0));
    CHECK(!DoomXbandBallotChoose(a,12,1) && !DoomXbandBallotChoose(b,12,1));
    /* Old vote snapshots and bad MACs are consumed after native takeover;
     * a native datagram is returned byte-for-byte, without a second socket. */
    q[1].count=0;uint8_t native[12]="native-data";Push(q+1,native,sizeof(native));
    Push(q+1,stale.bytes,stale.size);stale.bytes[stale.size-1]^=1;Push(q+1,stale.bytes,stale.size);
    uint8_t out[DOOM_XBAND_LINK_PACKET_MAX];CHECK(transferred[1].receive(transferred[1].context,out,sizeof(out))==sizeof(native));
    CHECK(!memcmp(out,native,sizeof(native)) && v1->lottery.selected==v0->lottery.selected);
    unsigned sent=host.sent;DoomXbandBallotPlaying(a);DoomXbandBallotPump(a,100000);CHECK(host.sent==sent);
    CHECK(host.loss+guest.loss>0 && host.duplicates+guest.duplicates>0);
    DoomXbandBallotDestroy(a);DoomXbandBallotDestroy(b);free(q);
}
static void BallotReturn(void) {
    Queue *q=calloc(2,sizeof(*q));CHECK(q);
    Endpoint host={.own=q,.peer=q+1,.sent=5,.noisy=1},guest={.own=q+1,.peer=q};
    DoomXbandLinkIO hi={&host,Send,Receive},gi={&guest,Send,Receive};
    uint8_t key[32]={9};
    DoomXbandBallot *a=DoomXbandBallotCreate(0,42,key,&hi,1000),
                    *b=DoomXbandBallotCreate(1,42,key,&gi,1000);CHECK(a && b);
    DoomXbandBallotPump(a,1020);
    DoomXbandBallotPollReturn(b);
    CHECK(!DoomXbandBallotConnected(b) && !DoomXbandBallotPeerReturned(b));
    CHECK(host.sent==6 && q[1].count==0);
    DoomXbandBallotReturn(a);
    CHECK(host.loss==1 && q[1].count>0);
    DoomXbandBallotPollReturn(b);
    CHECK(DoomXbandBallotPeerReturned(b) && !DoomXbandBallotFailed(b));
    DoomXbandBallotDestroy(b);
    // Delayed notifications from the previous room must not close a rematch.
    b=DoomXbandBallotCreate(1,43,key,&gi,1200);CHECK(b);
    Push(q+1,host.last.bytes,host.last.size);
    DoomXbandBallotPump(b,1300);
    CHECK(!DoomXbandBallotPeerReturned(b));
    DoomXbandBallotDestroy(a);DoomXbandBallotDestroy(b);free(q);
}
static void BallotTimeout(void) {
    Queue *q=calloc(2,sizeof(*q));CHECK(q);Endpoint host={.own=q,.peer=q+1};
    DoomXbandLinkIO io={&host,Send,Receive};uint8_t key[32]={1};
    DoomXbandBallot *b=DoomXbandBallotCreate(0,42,key,&io,1000);CHECK(b);
    CHECK(!DoomXbandBallotTransfer(b).receive);
    DoomXbandBallotPump(b,121001);CHECK(DoomXbandBallotFailed(b));
    DoomXbandBallotDestroy(b);free(q);
}
static void BallotUdp(SuperFx *fx,const char *fixture) {
    uint8_t key[32]={4},wrong[32]={5};uint64_t id=73,now=DoomXbandUdpNow();
    DoomXbandUdp *host=DoomXbandUdpListenAuthenticated("127.0.0.1:0",id,key,DoomXbandBallotGuestPacket);CHECK(host);
    char endpoint[64];snprintf(endpoint,sizeof(endpoint),"127.0.0.1:%u",DoomXbandUdpPort(host));
    DoomXbandUdp *guest=DoomXbandUdpOpen("127.0.0.1:0",endpoint),*stranger=DoomXbandUdpOpen("127.0.0.1:0",endpoint);CHECK(guest && stranger);
    DoomXbandLinkIO hi=DoomXbandUdpIO(host),gi=DoomXbandUdpIO(guest),si=DoomXbandUdpIO(stranger);
    DoomXbandBallot *a=DoomXbandBallotCreate(0,id,key,&hi,now),*b=DoomXbandBallotCreate(1,id,key,&gi,now),
                    *bad=DoomXbandBallotCreate(1,id,wrong,&si,now);CHECK(a && b && bad);
    CHECK(DoomXbandBallotSetPickupRules(a,DOOM_XBAND_PICKUP_MASK));
    DoomXbandBallotPump(bad,now);
    for(unsigned i=0;i<10;i++){rnet_os_sleep_micros(1000);DoomXbandBallotPump(a,DoomXbandUdpNow());}
    CHECK(!DoomXbandUdpConnected(host));DoomXbandBallotDestroy(bad);
    unsigned chosen=0;uint64_t voting_began=DoomXbandUdpNow();
    do {
        now=DoomXbandUdpNow();DoomXbandBallotPump(a,now);DoomXbandBallotPump(b,now);
        if(!chosen && DoomXbandBallotChoose(b,4,1)){CHECK(DoomXbandBallotChoose(a,4,1));chosen=1;}
        CHECK(!DoomXbandBallotFailed(a) && !DoomXbandBallotFailed(b));rnet_os_sleep_micros(1000);
    } while(!(DoomXbandBallotComplete(a) && DoomXbandBallotComplete(b)) && now-voting_began<5000);
    CHECK(chosen && DoomXbandBallotComplete(a) && DoomXbandBallotComplete(b));
    CHECK(DoomXbandUdpConnected(host) && DoomXbandBallotVote(a)->lottery.selected==4);
    hi=DoomXbandBallotTransfer(a);gi=DoomXbandBallotTransfer(b);
    /* No close/rebind: actual native seed transfer, input and world updates
     * continue through the same pinned sockets and ballot IO wrappers. */
    CHECK(DoomXbandBallotPickupRules(b)==DOOM_XBAND_PICKUP_MASK);
    DoomXbandSimulation *base=Seed(fx,fixture);
    DoomXbandEngineState seed=*DoomXbandSimulationState(base);
    memcpy(fx->ram,DoomXbandSimulationCore(base)->ram,65536);DoomXbandSimulationDestroy(base);
    seed.pickup_rules=DoomXbandBallotPickupRules(a);
    DoomXbandStart shotgun={3264,-3872,0};
    CHECK(DoomXbandLevelPlacePlayer(fx,&shotgun,&seed.players[0]));
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&seed,&seed.players[0]);CHECK(sim);
    now=DoomXbandUdpNow();DoomXbandLink *left=DoomXbandLinkHost(sim,id,key,&hi,2,now),
        *right=DoomXbandLinkGuest(fx,id,key,&gi,2,now);CHECK(left && right);
    uint64_t began=now;unsigned playing=0;
    for(;;) {
        now=DoomXbandUdpNow();DoomXbandBallotPump(a,now);DoomXbandBallotPump(b,now);
        DoomXbandLinkPump(left,now);DoomXbandLinkPump(right,now);
        CHECK(DoomXbandLinkStatus(left)!=DOOM_XBAND_LINK_FAILED && DoomXbandLinkStatus(right)!=DOOM_XBAND_LINK_FAILED);
        if(DoomXbandLinkStatus(left)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(right)==DOOM_XBAND_LINK_PLAYING) {
            playing=1;DoomXbandBallotPlaying(a);DoomXbandBallotPlaying(b);
            DoomXbandTickInput neutral={0},strafe={0x10,1920,0,2};
            if(DoomXbandLinkWorld(left)->ticks<30){CHECK(DoomXbandLinkInput(left,&strafe)>=0);CHECK(DoomXbandLinkAdvance(left)>=0);}
            if(DoomXbandLinkWorld(right)->ticks<30){CHECK(DoomXbandLinkInput(right,&neutral)>=0);CHECK(DoomXbandLinkAdvance(right)>=0);}
            if(DoomXbandLinkWorld(left)->ticks==30 && DoomXbandLinkWorld(right)->ticks==30)break;
        }
        CHECK(now-began<5000);rnet_os_sleep_micros(1000);
    }
    CHECK(playing && DoomXbandLinkWorldCrc(left)==DoomXbandLinkWorldCrc(right));
    CHECK(DoomXbandLinkWorld(left)->pickup_rules==DOOM_XBAND_PICKUP_MASK &&
          DoomXbandLinkWorld(right)->pickup_rules==DOOM_XBAND_PICKUP_MASK);
    CHECK((DoomXbandLinkWorld(right)->players[0].hud[9]&4) && !(DoomXbandLinkWorld(right)->players[1].hud[9]&4));
    uint8_t *saved=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(saved);
    CHECK(DoomXbandLinkSave(right,saved,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    DoomXbandSimulation *received=DoomXbandSimulationRestore(fx,saved,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(received);
    CHECK(DoomXbandPickupClaimed(DoomXbandSimulationPickups(received),0x6966,0));
    CHECK(!DoomXbandPickupClaimed(DoomXbandSimulationPickups(received),0x6966,1));
    DoomXbandSimulationDestroy(received);free(saved);
    DoomXbandLinkDestroy(left);DoomXbandLinkDestroy(right);DoomXbandBallotDestroy(a);DoomXbandBallotDestroy(b);
    DoomXbandUdpClose(host);DoomXbandUdpClose(guest);DoomXbandUdpClose(stranger);
    puts("In-game ballot UDP: authenticated vote, shared pickup rules and a persistent shotgun claim agree after 30 updates");
}
static void ModeHandshakeTests(SuperFx *fx,const char *path) {
    for(unsigned host_mode=0;host_mode<2;host_mode++)for(unsigned guest_mode=0;guest_mode<2;guest_mode++) {
        Queue *qa=calloc(1,sizeof(*qa)),*qb=calloc(1,sizeof(*qb));CHECK(qa && qb);
        Endpoint a={qa,qb,0,0,0,0,{0},{0}},b={qb,qa,0,0,0,0,{0},{0}};
        DoomXbandLinkIO ia={&a,Send,Receive},ib={&b,Send,Receive};uint8_t key[32]={1};
        DoomXbandSimulation *base=Seed(fx,path);DoomXbandEngineState state=*DoomXbandSimulationState(base);state.mode=host_mode;
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(DoomXbandSimulationCore(base),&state,&state.players[0]);CHECK(sim);
        DoomXbandSimulationDestroy(base);
        DoomXbandLink *host=DoomXbandLinkHost(sim,987,key,&ia,2,0),*guest=DoomXbandLinkGuestMode(fx,987,key,&ib,2,0,guest_mode);CHECK(host && guest);
        CHECK(!DoomXbandLinkGuestMode(fx,987,key,&ib,2,0,2));
        unsigned complete=0;
        for(uint64_t now=0;now<10000;now+=5) {
            DoomXbandLinkPump(host,now);DoomXbandLinkPump(guest,now);
            if(host_mode!=guest_mode) {
                if(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_FAILED && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_FAILED) {
                    CHECK(DoomXbandLinkFailure(host)==DOOM_XBAND_LINK_PROTOCOL && DoomXbandLinkFailure(guest)==DOOM_XBAND_LINK_PROTOCOL);
                    CHECK(!DoomXbandLinkWorld(guest));complete=1;break;
                }
            } else if(DoomXbandLinkStatus(host)==DOOM_XBAND_LINK_PLAYING && DoomXbandLinkStatus(guest)==DOOM_XBAND_LINK_PLAYING) {
                CHECK(DoomXbandLinkWorld(host)->mode==host_mode && DoomXbandLinkWorld(guest)->mode==guest_mode);
                CHECK(DoomXbandLinkWorldCrc(host)==DoomXbandLinkWorldCrc(guest));complete=1;break;
            }
        }
        CHECK(complete);DoomXbandLinkDestroy(host);DoomXbandLinkDestroy(guest);free(qa);free(qb);
    }
    puts("Mode handshake: deathmatch/co-op bootstrap agree and preserve mode; both mismatch directions reject before guest world creation");
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--ballot")) {
        BallotTest(1,0,2);BallotTest(1,1,2);BallotTimeout();BallotReturn();
        return 0;
    }
    CHECK(argc==3);FILE *f=fopen(argv[1],"rb");CHECK(f);
    uint8_t *rom=malloc(0x200000),*ram=malloc(65536);CHECK(rom && ram);
    CHECK(fread(rom,1,0x200000,f)==0x200000 && fgetc(f)==EOF);fclose(f);
    SuperFx *fx=superfx_create(rom,0x200000,ram,65536);CHECK(fx);
    MacTest();for(unsigned difficulty=0;difficulty<5;difficulty++)BallotTest(1,0,difficulty);
    BallotTest(1,1,2);BallotTest(0,1,2);BallotTimeout();
    puts("In-game ballot: authenticated greetings, late join, equal/different votes, timeout, loss/duplicate/reversed packets and native IO takeover passed");
    BallotUdp(fx,argv[2]);
    ModeHandshakeTests(fx,argv[2]);
    Transfer(fx,argv[2]);AuthenticationTimeout(fx,argv[2]);BootstrapFailures(fx,argv[2]);DelayedStartup(fx,argv[2]);FinishedRound(fx,argv[2],0);FinishedRound(fx,argv[2],1);
    FinishedRound(fx,argv[2],2);FinishedRound(fx,argv[2],3);
    superfx_destroy(fx);free(rom);free(ram);return 0;
}

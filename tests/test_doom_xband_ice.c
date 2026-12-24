#include "doom_xband_ice.h"
#include "doom_xband_ballot.h"
#include "doom_xband_level.h"
#include "snes/superfx.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DOOM_XBAND_TEST_TURN
#include "juice/juice.h"
#endif
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct Peer {DoomXbandIce *ice;RNetSignal queued[128];unsigned count;} Peer;
static Peer peers[2];
static void Emit(const RNetSignal *signal,void *context) {
    Peer *destination=context;CHECK(destination->count<128);
    RNetSignal next=*signal;
    if(next.type==RNET_SIGNAL_LOCAL_SDP)next.type=RNET_SIGNAL_REMOTE_SDP;
    if(next.type==RNET_SIGNAL_LOCAL_CANDIDATE)next.type=RNET_SIGNAL_REMOTE_CANDIDATE;
    destination->queued[destination->count++]=next;
}
#ifdef RNET_ENABLE_ICE
static int Connected(DoomXbandIce *ice) {
    RNetIceState state=DoomXbandIceState(ice);
    CHECK(state!=RNET_ICE_STATE_FAILED);
    return state==RNET_ICE_STATE_CONNECTED || state==RNET_ICE_STATE_COMPLETED;
}
static void Pump(void) {
    for(unsigned i=0;i<2;i++) {
        DoomXbandIcePump(peers[i].ice);
        for(unsigned j=0;j<peers[i].count;j++)CHECK(DoomXbandIcePushSignal(peers[i].ice,&peers[i].queued[j]));
        peers[i].count=0;
    }
    rnet_os_sleep_micros(1000);
}
static void Put(uint8_t *p,unsigned a,unsigned n){p[a]=(uint8_t)n;p[a+1]=(uint8_t)(n>>8);}
static unsigned Word(const uint8_t *p,unsigned a){return p[a]|(unsigned)p[a+1]<<8;}
static void NativeMatch(DoomXbandLinkIO io[2],const char *rom_path,const char *sram_path) {
    uint8_t key[32],other_key[32];uint64_t id,other_id;
    CHECK(DoomXbandIceMatch(peers[0].ice,123,&id,key) && DoomXbandIceMatch(peers[1].ice,123,&other_id,other_key));
    CHECK(id==other_id && !memcmp(key,other_key,sizeof(key)));
    uint8_t wrong_key[32];memcpy(wrong_key,key,sizeof(key));wrong_key[0]^=1;
    DoomXbandBallot *wrong[2]={DoomXbandBallotCreate(0,999,key,&io[0],0),DoomXbandBallotCreate(1,999,wrong_key,&io[1],0)};
    CHECK(wrong[0] && wrong[1]);
    for(unsigned now=0;now<1000;now+=10) {
        Pump();for(unsigned i=0;i<2;i++)DoomXbandBallotPump(wrong[i],now);
    }
    CHECK(!DoomXbandBallotConnected(wrong[0]) && !DoomXbandBallotConnected(wrong[1]));
    for(unsigned i=0;i<2;i++)DoomXbandBallotDestroy(wrong[i]);
    DoomXbandBallot *ballot[2]={DoomXbandBallotCreate(0,id,key,&io[0],0),DoomXbandBallotCreate(1,id,key,&io[1],0)};
    CHECK(ballot[0] && ballot[1]);uint64_t now=0;
    for(;now<20000;now+=10) {
        Pump();
        for(unsigned i=0;i<2;i++) {
            DoomXbandBallotPump(ballot[i],now);CHECK(!DoomXbandBallotFailed(ballot[i]));
            if(DoomXbandBallotConnected(ballot[i]) && !DoomXbandBallotVote(ballot[i])->local_locked)
                CHECK(DoomXbandBallotChoose(ballot[i],0,1));
        }
        if(DoomXbandBallotComplete(ballot[0]) && DoomXbandBallotComplete(ballot[1]))break;
    }
    CHECK(now<20000 && DoomXbandBallotVote(ballot[0])->lottery.selected==0 && DoomXbandBallotVote(ballot[1])->lottery.selected==0);
    FILE *file=fopen(rom_path,"rb");CHECK(file);uint8_t *rom=malloc(0x200000),*ram=malloc(65536);CHECK(rom && ram);
    CHECK(fread(rom,1,0x200000,file)==0x200000 && fgetc(file)==EOF);fclose(file);
    file=fopen(sram_path,"rb");CHECK(file && fread(ram,1,65536,file)==65536 && fgetc(file)==EOF);fclose(file);
    SuperFx *core=superfx_create(rom,0x200000,ram,65536);CHECK(core);
    DoomXbandPlayerContext fresh,other;unsigned removed;
    CHECK(DoomXbandPlayerCapture(core,&fresh) && DoomXbandLevelDeathmatch(core,&removed));
    DoomXbandStart spawn={(int16_t)(Word(ram,fresh.object+8)+8),(int16_t)(Word(ram,fresh.object+12)+56),0xc000};
    CHECK(DoomXbandLevelAddPlayer(core,&spawn,&other));Put(ram,fresh.object+20,0x4000);
    DoomXbandEngineState state;CHECK(DoomXbandEngineInit(&state,&fresh,&other,0));
    DoomXbandSimulation *simulation=DoomXbandSimulationCreate(core,&state,&fresh);CHECK(simulation);
    DoomXbandLinkIO native[2]={DoomXbandBallotTransfer(ballot[0]),DoomXbandBallotTransfer(ballot[1])};
    DoomXbandLink *link[2]={DoomXbandLinkHost(simulation,id,key,&native[0],2,now),DoomXbandLinkGuest(core,id,key,&native[1],2,now)};
    CHECK(link[0] && link[1]);uint64_t deadline=now+20000;unsigned matched=0;
    for(;now<deadline;now+=5) {
        Pump();
        for(unsigned i=0;i<2;i++) {
            DoomXbandBallotPump(ballot[i],now);DoomXbandLinkPump(link[i],now);
            CHECK(DoomXbandLinkStatus(link[i])!=DOOM_XBAND_LINK_FAILED);
            if(DoomXbandLinkStatus(link[i])==DOOM_XBAND_LINK_PLAYING) {
                DoomXbandBallotPlaying(ballot[i]);
                DoomXbandCommand command={{0,0,0,0},i?64:-64,0,DOOM_XBAND_COMMAND_MODERN};
                const DoomXbandEngineState *world=DoomXbandLinkWorld(link[i]);
                if(world->ticks<120)CHECK(DoomXbandLinkCommand(link[i],&command)>=0 && DoomXbandLinkAdvance(link[i])>=0);
            }
        }
        const DoomXbandEngineState *a=DoomXbandLinkWorld(link[0]),*b=DoomXbandLinkWorld(link[1]);
        if(a && b && a->ticks==b->ticks && a->ticks>=120) {
            CHECK(DoomXbandLinkWorldCrc(link[0])==DoomXbandLinkWorldCrc(link[1]));matched=1;break;
        }
    }
    if(!matched)fprintf(stderr,"ICE native terminal: states=%d,%d ticks=%llu,%llu\n",DoomXbandLinkStatus(link[0]),DoomXbandLinkStatus(link[1]),
        (unsigned long long)(DoomXbandLinkWorld(link[0])?DoomXbandLinkWorld(link[0])->ticks:0),
        (unsigned long long)(DoomXbandLinkWorld(link[1])?DoomXbandLinkWorld(link[1])->ticks:0));
    CHECK(matched);
    for(unsigned i=0;i<2;i++){DoomXbandLinkDestroy(link[i]);DoomXbandBallotDestroy(ballot[i]);}
    superfx_destroy(core);free(rom);free(ram);
    puts("Native ICE: wrong-key ballot rejection, authenticated in-game ballot, same-agent bootstrap and 120 matching native world updates passed");
}
#endif
int main(int argc,char **argv) {
    CHECK(argc==1 || argc==3 || argc==4);
#ifndef RNET_ENABLE_ICE
    (void)argv;
#endif
    rnet_os_startup();RNetIceConfig config;rnet_ice_config_init_defaults(&config);
    config.stun_host=NULL;config.stun_port=0;config.bind_address="127.0.0.1";
    CHECK(!DoomXbandIceOpen(NULL,Emit,&peers[1]));
    CHECK(!DoomXbandIceOpen(&config,NULL,NULL));
    config.force_relay=1;CHECK(!DoomXbandIceOpen(&config,Emit,&peers[1]));config.force_relay=0;
#ifdef DOOM_XBAND_TEST_TURN
#ifdef JUICE_HAS_RELAY_ONLY
    CHECK(juice_set_relay_only(NULL,1)==JUICE_ERR_INVALID);
    juice_config_t policy_config={0};policy_config.bind_address="127.0.0.1";
    juice_agent_t *policy_agent=juice_create(&policy_config);CHECK(policy_agent);
    CHECK(juice_set_relay_only(policy_agent,0)==JUICE_ERR_SUCCESS);
    CHECK(juice_set_relay_only(policy_agent,1)==JUICE_ERR_SUCCESS);
    CHECK(juice_gather_candidates(policy_agent)==JUICE_ERR_SUCCESS);
    CHECK(juice_set_relay_only(policy_agent,0)==JUICE_ERR_FAILED);
    juice_destroy(policy_agent);
#endif
    juice_server_t *relay=NULL;
    if(argc==4) {
        CHECK(!strcmp(argv[3],"relay") || !strcmp(argv[3],"relay-any"));
        if(!strcmp(argv[3],"relay-any"))config.bind_address=NULL;
        juice_server_credentials_t credentials={"xband-loopback","local-test-only",0};
        juice_server_config_t server_config={0};server_config.bind_address="127.0.0.1";
        server_config.external_address="127.0.0.1";server_config.credentials=&credentials;server_config.credentials_count=1;
        server_config.max_allocations=8;server_config.realm="XBAND local relay test";
        relay=juice_server_create(&server_config);CHECK(relay && juice_server_get_port(relay));
        config.force_relay=1;config.turn_host="127.0.0.1";config.turn_port=juice_server_get_port(relay);
        config.turn_user=credentials.username;config.turn_pass=credentials.password;
    }
#endif
#ifndef RNET_ENABLE_ICE
    CHECK(!DoomXbandIceOpen(&config,Emit,&peers[1]));
    puts("XBAND ICE: disabled build refuses unsupported transport");return 0;
#else
    for(unsigned cycle=0;cycle<2;cycle++) {
        memset(peers,0,sizeof(peers));config.controlling=1;
        peers[0].ice=DoomXbandIceOpen(&config,Emit,&peers[1]);CHECK(peers[0].ice);
        config.controlling=0;peers[1].ice=DoomXbandIceOpen(&config,Emit,&peers[0]);CHECK(peers[1].ice);
        RNetSignal bad={0};bad.type=RNET_SIGNAL_SET_CONTROLLING;CHECK(!DoomXbandIcePushSignal(peers[0].ice,&bad));
        bad.type=RNET_SIGNAL_REMOTE_SDP;memset(bad.text,'a',sizeof(bad.text));CHECK(!DoomXbandIcePushSignal(peers[0].ice,&bad));
        uint64_t deadline=rnet_os_monotonic_ms()+15000;
        while(!Connected(peers[0].ice) || !Connected(peers[1].ice)){CHECK(rnet_os_monotonic_ms()<deadline);Pump();}
        uint8_t first_key[32],second_key[32];uint64_t first_id,second_id;
        CHECK(!DoomXbandIceMatch(peers[0].ice,0,&first_id,first_key));
        CHECK(DoomXbandIceMatch(peers[0].ice,456,&first_id,first_key) && DoomXbandIceMatch(peers[1].ice,456,&second_id,second_key));
        CHECK(first_id==second_id && !memcmp(first_key,second_key,32));
        CHECK(DoomXbandIceMatch(peers[1].ice,457,&second_id,second_key));
        CHECK(first_id!=second_id && memcmp(first_key,second_key,32));
        if(argc==4)for(unsigned i=0;i<2;i++) {
            for(unsigned settle=0;settle<100;settle++)Pump();
            char path[32];DoomXbandIcePath(peers[i].ice,path,sizeof(path));
            if(strcmp(path,"relay"))fprintf(stderr,"Required relay final path: peer=%u state=%d path=%s\n",i,DoomXbandIceState(peers[i].ice),path);
            CHECK(!strcmp(path,"relay"));
        }
        DoomXbandLinkIO io[2]={DoomXbandIceIO(peers[0].ice),DoomXbandIceIO(peers[1].ice)};
        uint8_t packet[DOOM_XBAND_LINK_PACKET_MAX+1],received[DOOM_XBAND_LINK_PACKET_MAX];
        for(unsigned i=0;i<sizeof(packet);i++)packet[i]=(uint8_t)(i*37+cycle);
        CHECK(io[0].send(io[0].context,packet,sizeof(packet))==-1);
        CHECK(io[0].send(io[0].context,packet,0)==-1);
        const unsigned sizes[]={4,96,DOOM_XBAND_LINK_PACKET_MAX};
        for(unsigned test=0;test<3;test++)for(unsigned sender=0;sender<2;sender++) {
            unsigned size=sizes[test],got=0;deadline=rnet_os_monotonic_ms()+3000;
            while(!got) {
                CHECK(rnet_os_monotonic_ms()<deadline);
                CHECK(!io[sender].send(io[sender].context,packet,size));Pump();
                int n=io[sender^1].receive(io[sender^1].context,received,sizeof(received));CHECK(n>=0);
                if(n){CHECK((unsigned)n==size && !memcmp(packet,received,size));got=1;}
            }
        }
        CHECK(!io[0].send(io[0].context,packet,16));
        for(unsigned i=0;i<20;i++) {Pump();CHECK(!io[1].receive(io[1].context,received,8));}
        CHECK(!io[0].send(io[0].context,packet,4));
        deadline=rnet_os_monotonic_ms()+3000;int small=0;
        while(!small){CHECK(rnet_os_monotonic_ms()<deadline);Pump();small=io[1].receive(io[1].context,received,8);}
        CHECK(small==4 && !memcmp(packet,received,4));
        if(argc>=3 && cycle==1)NativeMatch(io,argv[1],argv[2]);
        if(argc==4 && cycle==1) {
            unsigned received_count[2]={0};uint8_t ping[4]={0x58,0x42,0x41,0x4e};
            uint64_t until=rnet_os_monotonic_ms()+20000;
            while(rnet_os_monotonic_ms()<until) {
                for(unsigned i=0;i<2;i++)CHECK(!io[i].send(io[i].context,ping,sizeof(ping)));
                Pump();
                for(unsigned i=0;i<2;i++) {
                    char path[32];DoomXbandIcePath(peers[i].ice,path,sizeof(path));
                    CHECK(Connected(peers[i].ice) && !strcmp(path,"relay"));
                    for(unsigned n=0;n<16;n++) {
                        int got=io[i].receive(io[i].context,received,sizeof(received));CHECK(got>=0);
                        if(!got)break;
                        if(got==4 && !memcmp(received,ping,4))received_count[i]++;
                    }
                }
                rnet_os_sleep_micros(9000);
            }
            CHECK(received_count[0]>50 && received_count[1]>50);
            printf("Sustained TURN:20seconds, relay path checked continuously, datagrams=%u,%u\n",received_count[0],received_count[1]);
        }
        for(unsigned i=0;i<2;i++)DoomXbandIceClose(peers[i].ice);
    }
#ifdef DOOM_XBAND_TEST_TURN
    juice_server_destroy(relay);
#endif
    puts("XBAND ICE: two real loopback peers, offer/answer signaling, bidirectional byte-exact datagrams through native LinkIO, packet bounds and reopen passed");
    return 0;
#endif
}

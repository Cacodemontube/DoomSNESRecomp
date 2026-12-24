#include "doom_xband_online.h"
#include "doom_xband_ice.h"
#include "recomp_net/lobby_client.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Fake only the lobby service boundary. ICE sockets, signal conversion,
 * credentials, timeout clocks and native transport adapter are real. */
static RNetLobbyJoinInfo join;
static RNetLobbyTurnCredentials turn;
static RNetSignal to_online[128],to_peer[128];
static unsigned incoming,outgoing,host=1,connected=1;
static DoomXbandIce *peer;
int rnet_lobby_connected(void){return (int)connected;}
int rnet_lobby_in_lobby(void){return (int)connected;}
int rnet_lobby_is_host(void){return (int)host;}
const char *rnet_lobby_player_id(void){return host?"host":"guest";}
const RNetLobbyJoinInfo *rnet_lobby_join_info(void){return &join;}
int rnet_lobby_member_count(void){return 2;}
int rnet_lobby_member_get(int index,RNetLobbyMember *out){if(index<0 || index>1)return 0;memset(out,0,sizeof(*out));out->slot=index;strcpy(out->player_id,index?"guest":"host");return 1;}
int rnet_lobby_request_turn_credentials(void){return 0;}
const RNetLobbyTurnCredentials *rnet_lobby_turn_credentials(void){return &turn;}
void DoomXbandLobbyShutdown(void){}
int rnet_lobby_send_signal_to(const char *to,int type,int flag,const char *text) {
    CHECK(!strcmp(to,host?"guest":"host") && outgoing<128);
    RNetSignal *signal=&to_peer[outgoing++];memset(signal,0,sizeof(*signal));signal->type=(RNetSignalType)type;signal->flag=(rnet_u8)flag;
    snprintf(signal->text,sizeof(signal->text),"%s",text);return 0;
}
int rnet_lobby_poll_signal(int *type,int *flag,char *text,size_t capacity) {
    if(!incoming)return 0;
    RNetSignal signal=to_online[0];memmove(to_online,to_online+1,(--incoming)*sizeof(*to_online));
    *type=signal.type;*flag=signal.flag;snprintf(text,capacity,"%s",signal.text);return 1;
}
static void Emit(const RNetSignal *signal,void *context) {
    (void)context;CHECK(incoming<128);to_online[incoming++]=*signal;
}
void rnet_lobby_pump(void) {
    if(!peer)return;
    for(unsigned i=0;i<outgoing;i++) {
        RNetSignal signal=to_peer[i];
        if(signal.type==RNET_SIGNAL_LOCAL_SDP)signal.type=RNET_SIGNAL_REMOTE_SDP;
        else if(signal.type==RNET_SIGNAL_LOCAL_CANDIDATE)signal.type=RNET_SIGNAL_REMOTE_CANDIDATE;
        CHECK(DoomXbandIcePushSignal(peer,&signal));
    }
    outgoing=0;DoomXbandIcePump(peer);
}
int main(void) {
    RecompLauncherCNetplayLaunch launch={0};char error[256];
    launch.enabled=1;launch.session_id=123;launch.player_count=launch.max_slots=2;
    join.ok=1;join.session_id=123;
#ifndef RNET_ENABLE_ICE
    CHECK(!DoomXbandOnlineBegin(&launch,error,sizeof(error)) && error[0] && !DoomXbandOnlineActive());
    puts("Online launch: disabled build refuses before configuring a session");return 0;
#else
    for(int id=0;id<DOOM_XBAND_RULE_COUNT;id++) {
        launch.session_variant=id;
        CHECK(DoomXbandOnlineBegin(&launch,error,sizeof(error)));
        const DoomXbandRoomRule *rule=DoomXbandRuleForVariant(id);
        CHECK(DoomXbandOnlineRule()==rule);
        CHECK(!strcmp(getenv("DOOM_XBAND_MODE"),rule->cooperative?"coop":"deathmatch"));
        DoomXbandOnlineShutdown();CHECK(!DoomXbandOnlineRule());
    }
    for(unsigned mode=0;mode<2;mode++)for(unsigned role=0;role<2;role++) {
        launch.session_variant=(int)mode;
        host=!role;launch.local_slot=join.local_slot=(int)role;launch.session_id++;
        CHECK(!DoomXbandOnlineValidate(&launch,error,sizeof(error)) && !DoomXbandOnlineActive());launch.session_id--;
        launch.is_spectator=1;CHECK(!DoomXbandOnlineBegin(&launch,error,sizeof(error)));launch.is_spectator=0;
        join.spectator_count=1;CHECK(!DoomXbandOnlineBegin(&launch,error,sizeof(error)));join.spectator_count=0;
        CHECK(DoomXbandOnlineBegin(&launch,error,sizeof(error)) && DoomXbandOnlineRole()==role);
        CHECK(!strcmp(getenv("DOOM_XBAND_MODE"),mode?"coop":"deathmatch"));
        RNetIceConfig config;rnet_ice_config_init_defaults(&config);config.stun_host=NULL;config.stun_port=0;config.controlling=role!=0;
        peer=DoomXbandIceOpen(&config,Emit,NULL);CHECK(peer);
        uint64_t id,other_id;uint8_t key[32],other_key[32];uint64_t deadline=rnet_os_monotonic_ms()+15000;
        while(!DoomXbandOnlineCredentials(&id,key)) {
            CHECK(rnet_os_monotonic_ms()<deadline);DoomXbandOnlinePump();CHECK(!DoomXbandOnlineError());rnet_os_sleep_micros(1000);
        }
        while(!DoomXbandIceMatch(peer,123,&other_id,other_key)){CHECK(rnet_os_monotonic_ms()<deadline);DoomXbandOnlinePump();rnet_os_sleep_micros(1000);}
        CHECK(id==other_id && !memcmp(key,other_key,32));
        DoomXbandLinkIO a=DoomXbandOnlineIO(),b=DoomXbandIceIO(peer);uint8_t message[]={1,2,3,4},received[4];int got=0;
        while(!got){CHECK(rnet_os_monotonic_ms()<deadline);CHECK(!a.send(a.context,message,sizeof(message)));DoomXbandOnlinePump();got=b.receive(b.context,received,sizeof(received));}
        CHECK(got==4 && !memcmp(message,received,4));
        DoomXbandOnlineShutdown();DoomXbandIceClose(peer);peer=NULL;incoming=outgoing=0;
        CHECK(!DoomXbandOnlineActive() && (!getenv("DOOM_XBAND_UDP_ROLE") || !*getenv("DOOM_XBAND_UDP_ROLE")));
    }
    launch.session_variant=DOOM_XBAND_RULE_COUNT;CHECK(!DoomXbandOnlineBegin(&launch,error,sizeof(error)));
    launch.session_variant=-1;CHECK(!DoomXbandOnlineBegin(&launch,error,sizeof(error)));launch.session_variant=0;
    connected=0;CHECK(!DoomXbandOnlineBegin(&launch,error,sizeof(error)));connected=1;
    CHECK(DoomXbandOnlineBegin(&launch,error,sizeof(error)));join.session_id++;
    DoomXbandOnlinePump();CHECK(DoomXbandOnlineError() && strstr(DoomXbandOnlineError(),"room changed"));
    join.session_id--;DoomXbandOnlineShutdown();
    launch.force_turn=1;CHECK(DoomXbandOnlineBegin(&launch,error,sizeof(error)));
    uint64_t deadline=rnet_os_monotonic_ms()+5000;
    while(!DoomXbandOnlineError()){CHECK(rnet_os_monotonic_ms()<deadline);DoomXbandOnlinePump();rnet_os_sleep_micros(1000);}
    CHECK(strstr(DoomXbandOnlineError(),"relay credentials"));DoomXbandOnlineShutdown();
    puts("Online handoff: live ICE for host/guest via lobby signal boundary, matching derived keys, role/room rejection, missing TURN failure and cleanup passed");return 0;
#endif
}

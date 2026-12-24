#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "doom_xband_online.h"
#include "doom_xband_ice.h"
#include "doom_xband_lobby.h"
#include "recomp_net/lobby_client.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct {
    DoomXbandIce *ice;
    const DoomXbandRoomRule *rule;
    unsigned active,role,force_turn,requested,failed,path_logged;
    RNetIceState path_state;
    char path[32];
    uint32_t session;
    uint64_t began;
    char peer[RNET_LOBBY_ID_LEN],error[192];
} online;
const DoomXbandRoomRule *DoomXbandOnlineRule(void) {return online.rule;}
static void LogPath(int final) {
    if(!online.ice)return;
    RNetIceState state=DoomXbandIceState(online.ice);
    if(state!=RNET_ICE_STATE_CONNECTED && state!=RNET_ICE_STATE_COMPLETED)return;
    char path[32];DoomXbandIcePath(online.ice,path,sizeof(path));
    if(!path[0] || !strcmp(path,"unknown"))return;
    if(final || !online.path_logged || strcmp(path,online.path) || state!=online.path_state) {
        FILE *log=fopen("xband-online.log","a");
        if(log){fprintf(log,"online-connected role=%u path=%s required_turn=%u state=%u final=%d\n",online.role,path,online.force_turn,(unsigned)state,final);fclose(log);}
        snprintf(online.path,sizeof(online.path),"%s",path);online.path_state=state;online.path_logged=1;
    }
}
static int Refuse(char *out,size_t capacity,const char *message){if(out && capacity)snprintf(out,capacity,"%s",message);return 0;}
static void Fail(const char *message){online.failed=1;snprintf(online.error,sizeof(online.error),"%s",message);}
static int Set(const char *name,const char *value) {
#ifdef _WIN32
    return !_putenv_s(name,value);
#else
    return !setenv(name,value,1);
#endif
}
static int Peer(char *out,size_t capacity) {
    const char *self=rnet_lobby_player_id();unsigned count=0,own=0,other=0;out[0]=0;
    for(int i=0;i<rnet_lobby_member_count();i++) {
        RNetLobbyMember member;
        if(!rnet_lobby_member_get(i,&member) || member.is_spectator || !member.player_id[0])continue;
        count++;
        if(strcmp(member.player_id,self)){other++;snprintf(out,capacity,"%s",member.player_id);}else own++;
    }
    return count==2 && own==1 && other==1 && out[0];
}
int DoomXbandOnlineValidate(const RecompLauncherCNetplayLaunch *launch,char *error,size_t capacity) {
#ifndef RNET_ENABLE_ICE
    (void)launch;return Refuse(error,capacity,"This build does not include the XBAND online ICE transport.");
#else
    if(!launch || !launch->enabled || !launch->session_id || launch->is_spectator || launch->host_spectates ||
       launch->lobby_kind || launch->player_count!=2 || launch->max_slots!=2 || launch->local_slot<0 || launch->local_slot>1 ||
       (launch->occupied_mask && launch->occupied_mask!=3) || !DoomXbandRuleForVariant(launch->session_variant))
        return Refuse(error,capacity,"Native online multiplayer requires two seated players and a supported game mode.");
    const RNetLobbyJoinInfo *join=rnet_lobby_join_info();char peer[RNET_LOBBY_ID_LEN];
    if(!rnet_lobby_connected() || !rnet_lobby_in_lobby() || !join || !join->ok || join->session_id!=launch->session_id ||
       join->local_slot!=launch->local_slot || join->spectator_count || !Peer(peer,sizeof(peer)))
        return Refuse(error,capacity,"The online room changed. Return to the waiting room and start again.");
    if(error && capacity)error[0]=0;
    return 1;
#endif
}
static void Emit(const RNetSignal *signal,void *context) {
    (void)context;
    if(rnet_lobby_send_signal_to(online.peer,signal->type,signal->flag,signal->text))Fail("Could not send XBAND connection signaling to the other player.");
}
int DoomXbandOnlineBegin(const RecompLauncherCNetplayLaunch *launch,char *error,size_t capacity) {
    if(!DoomXbandOnlineValidate(launch,error,capacity))return 0;
    DoomXbandOnlineShutdown();DoomXbandLobbyShutdown();
    online.rule=DoomXbandRuleForVariant(launch->session_variant);
    online.active=1;online.role=rnet_lobby_is_host()?0:1;online.session=launch->session_id;online.force_turn=launch->force_turn!=0;
    if(!Peer(online.peer,sizeof(online.peer)) || !Set("DOOM_XBAND_OFFLINE_BOT","0") || !Set("DOOM_XBAND_INGAME_VOTE","1") ||
       !Set("DOOM_XBAND_MODE",online.rule->cooperative?"coop":"deathmatch") ||
       !Set("DOOM_XBAND_FIXED_PROBE","1") || !Set("DOOM_XBAND_ENGINE_PROBE","1") || !Set("DOOM_XBAND_PROBE_START","1") ||
       !Set("DOOM_XBAND_PROBE_RETURN_FIRE","0") || !Set("DOOM_XBAND_VOTED_LEVEL","0") || !Set("DOOM_XBAND_LAN_SESSION","0") ||
       !Set("DOOM_XBAND_UDP_ROLE",online.role?"guest":"host") || !Set("DOOM_XBAND_PROBE_VIEW",online.role?"1":"0") ||
       !Set("DOOM_XBAND_UDP_ID","") || !Set("DOOM_XBAND_UDP_KEY","") || !Set("DOOM_XBAND_UDP_BIND","") || !Set("DOOM_XBAND_UDP_PEER","")) {
        DoomXbandOnlineShutdown();return Refuse(error,capacity,"Could not configure the XBAND online match.");
    }
    return 1;
}
void DoomXbandOnlineShutdown(void) {
    LogPath(1);
    DoomXbandIceClose(online.ice);
    if(online.active) {
        const char *names[]={"DOOM_XBAND_OFFLINE_BOT","DOOM_XBAND_INGAME_VOTE","DOOM_XBAND_FIXED_PROBE","DOOM_XBAND_ENGINE_PROBE",
            "DOOM_XBAND_PROBE_START","DOOM_XBAND_PROBE_RETURN_FIRE","DOOM_XBAND_VOTED_LEVEL","DOOM_XBAND_LAN_SESSION",
            "DOOM_XBAND_UDP_ROLE","DOOM_XBAND_PROBE_VIEW","DOOM_XBAND_UDP_ID","DOOM_XBAND_UDP_KEY","DOOM_XBAND_UDP_BIND","DOOM_XBAND_UDP_PEER"};
        for(unsigned i=0;i<sizeof(names)/sizeof(*names);i++)Set(names[i],"");
    }
    memset(&online,0,sizeof(online));
}
void DoomXbandOnlinePump(void) {
    if(!online.active || online.failed)return;
    uint64_t now=rnet_os_monotonic_ms();if(!online.began)online.began=now;
    rnet_lobby_pump();
    if(!online.ice) {
        if(!rnet_lobby_connected() || !rnet_lobby_in_lobby()){Fail("The lobby connection closed before XBAND could connect.");return;}
        const RNetLobbyJoinInfo *join=rnet_lobby_join_info();char peer[RNET_LOBBY_ID_LEN];
        if(!join || join->session_id!=online.session || !Peer(peer,sizeof(peer)) || strcmp(peer,online.peer)) {
            Fail("The online room changed before XBAND could connect. Start a new match.");return;
        }
        if(!online.requested){online.requested=1;(void)rnet_lobby_request_turn_credentials();}
        const RNetLobbyTurnCredentials *turn=rnet_lobby_turn_credentials();
        if((!turn || !turn->valid) && now-online.began<3000)return;
        RNetIceConfig config;rnet_ice_config_init_defaults(&config);config.controlling=!online.role;
        if(turn && turn->valid) {
            config.turn_host=turn->turn_host;config.turn_port=(rnet_u16)turn->turn_port;
            config.turn_user=turn->username;config.turn_pass=turn->password;
            if(turn->stun_host[0]){config.stun_host=turn->stun_host;config.stun_port=(rnet_u16)turn->stun_port;}
        } else if(online.force_turn){Fail("A TURN relay was requested, but the lobby supplied no relay credentials.");return;}
        config.force_relay=online.force_turn;
        online.ice=DoomXbandIceOpen(&config,Emit,NULL);
        if(!online.ice){Fail("Could not start the XBAND online connection.");return;}
    }
    for(unsigned i=0;i<32;i++) {
        int type,flag;RNetSignal signal={0};
        if(!rnet_lobby_poll_signal(&type,&flag,signal.text,sizeof(signal.text)))break;
        if(type==RNET_SIGNAL_LOCAL_SDP)signal.type=RNET_SIGNAL_REMOTE_SDP;
        else if(type==RNET_SIGNAL_LOCAL_CANDIDATE)signal.type=RNET_SIGNAL_REMOTE_CANDIDATE;
        else if(type==RNET_SIGNAL_GATHERING_DONE)signal.type=RNET_SIGNAL_GATHERING_DONE;
        else continue;
        signal.flag=(rnet_u8)flag;
        if(!DoomXbandIcePushSignal(online.ice,&signal)){Fail("The other player's XBAND connection offer was invalid.");return;}
    }
    DoomXbandIcePump(online.ice);RNetIceState state=DoomXbandIceState(online.ice);
    LogPath(0);
    if(state==RNET_ICE_STATE_FAILED)Fail("The XBAND online connection failed. Check the lobby's TURN relay settings.");
    else if(state!=RNET_ICE_STATE_CONNECTED && state!=RNET_ICE_STATE_COMPLETED && now-online.began>30000)
        Fail("The other player did not establish an XBAND online connection in time.");
}
int DoomXbandOnlineActive(void){return online.active!=0;}
unsigned DoomXbandOnlineRole(void){return online.role;}
const char *DoomXbandOnlineError(void){return online.failed?online.error:NULL;}
int DoomXbandOnlineCredentials(uint64_t *id,uint8_t key[32]) {
    return online.active && !online.failed && DoomXbandIceMatch(online.ice,online.session,id,key);
}
DoomXbandLinkIO DoomXbandOnlineIO(void){return DoomXbandIceIO(online.ice);}
